#include <JuceHeader.h>
#include "../../../CAB-TR/Source/ThreadedConvolver.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <iostream>
#include <thread>
#include <vector>

namespace
{
using Clock = std::chrono::steady_clock;

struct TimingSummary
{
    double p50Us = 0.0;
    double p95Us = 0.0;
    double p99Us = 0.0;
    double maxUs = 0.0;
    int deadlineMisses = 0;
};

TimingSummary summarise (std::vector<double> values, double deadlineUs)
{
    std::sort (values.begin(), values.end());
    const auto at = [&] (double percentile)
    {
        const auto index = (size_t) std::lround (percentile * (double) (values.size() - 1));
        return values[index];
    };

    TimingSummary result;
    result.p50Us = at (0.50);
    result.p95Us = at (0.95);
    result.p99Us = at (0.99);
    result.maxUs = values.back();
    result.deadlineMisses = (int) std::count_if (values.begin(), values.end(),
                                                  [deadlineUs] (double value) { return value > deadlineUs; });
    return result;
}

void printSummary (const char* family, double sampleRate, int blockSize, int instances,
                   const char* mode, const TimingSummary& timing, int blocks)
{
    const double deadlineUs = 1.0e6 * (double) blockSize / sampleRate;
    std::cout << family
              << " sr=" << (int) sampleRate
              << " block=" << blockSize
              << " instances=" << instances
              << " mode=" << mode
              << " p50_us=" << timing.p50Us
              << " p95_us=" << timing.p95Us
              << " p99_us=" << timing.p99Us
              << " max_us=" << timing.maxUs
              << " p99_budget_pct=" << (100.0 * timing.p99Us / deadlineUs)
              << " misses=" << timing.deadlineMisses << '/' << blocks << '\n';
}

juce::AudioBuffer<float> makeIr (double sampleRate, double seconds, float polarity = 1.0f)
{
    const int length = juce::jmax (1, (int) std::ceil (sampleRate * seconds));
    juce::AudioBuffer<float> ir (2, length);
    juce::Random random (0x43414251);
    for (int sample = 0; sample < length; ++sample)
    {
        const float envelope = std::exp (-6.0f * (float) sample / (float) length);
        const float value = polarity * envelope * (0.65f * random.nextFloat() - 0.325f);
        ir.setSample (0, sample, value);
        ir.setSample (1, sample, value * 0.91f);
    }
    ir.setSample (0, 0, polarity);
    ir.setSample (1, 0, polarity);
    return ir;
}

void fillSignal (juce::AudioBuffer<float>& buffer, double sampleRate, double& phase)
{
    const double phaseStep = juce::MathConstants<double>::twoPi * 997.0 / sampleRate;
    for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
    {
        const float value = 0.15f * (float) std::sin (phase);
        phase += phaseStep;
        if (phase >= juce::MathConstants<double>::twoPi)
            phase -= juce::MathConstants<double>::twoPi;
        buffer.setSample (0, sample, value);
        buffer.setSample (1, sample, value * 0.73f);
    }
}

bool allFinite (const juce::AudioBuffer<float>& buffer)
{
    for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
        for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
            if (! std::isfinite (buffer.getSample (channel, sample)))
                return false;
    return true;
}

bool runCabCase (double sampleRate, int blockSize, double irSeconds, int instances,
                 int measuredBlocks, bool concurrentReload)
{
    std::cout << "BEGIN CAB sr=" << (int) sampleRate << " block=" << blockSize
              << " ir_s=" << irSeconds << " instances=" << instances
              << " reload=" << (concurrentReload ? 1 : 0) << '\n';
    auto irPositive = makeIr (sampleRate, irSeconds, 1.0f);
    auto irNegative = makeIr (sampleRate, irSeconds, -1.0f);
    std::vector<std::unique_ptr<StereoThreadedConvolver>> convolvers;
    std::vector<juce::AudioBuffer<float>> buffers;
    for (int instance = 0; instance < instances; ++instance)
    {
        auto convolver = std::make_unique<StereoThreadedConvolver>();
        convolver->prepare (sampleRate, blockSize);
        convolver->loadIR (irPositive, sampleRate);
        buffers.emplace_back (2, blockSize);
        convolvers.push_back (std::move (convolver));
    }

    double phase = 0.0;
    for (int warmup = 0; warmup < 32; ++warmup)
        for (int instance = 0; instance < instances; ++instance)
        {
            fillSignal (buffers[(size_t) instance], sampleRate, phase);
            convolvers[(size_t) instance]->process (buffers[(size_t) instance]);
        }

    std::atomic<bool> startReload { false };
    std::thread reloadThread;
    if (concurrentReload)
    {
        reloadThread = std::thread ([&]
        {
            while (! startReload.load (std::memory_order_acquire))
                std::this_thread::yield();
            for (int reload = 0; reload < 8; ++reload)
            {
                convolvers[0]->loadIR ((reload & 1) == 0 ? irNegative : irPositive, sampleRate);
                std::this_thread::sleep_for (std::chrono::milliseconds (12));
            }
        });
    }

    const double deadlineUs = 1.0e6 * (double) blockSize / sampleRate;
    const auto blockDuration = std::chrono::duration<double> ((double) blockSize / sampleRate);
    std::vector<double> timings;
    timings.reserve ((size_t) measuredBlocks);
    auto nextBlock = Clock::now();
    startReload.store (true, std::memory_order_release);
    bool finite = true;
    for (int block = 0; block < measuredBlocks; ++block)
    {
        for (int instance = 0; instance < instances; ++instance)
            fillSignal (buffers[(size_t) instance], sampleRate, phase);
        const auto begin = Clock::now();
        for (int instance = 0; instance < instances; ++instance)
            convolvers[(size_t) instance]->process (buffers[(size_t) instance]);
        const auto end = Clock::now();
        for (int instance = 0; instance < instances; ++instance)
            finite = allFinite (buffers[(size_t) instance]) && finite;
        timings.push_back (std::chrono::duration<double, std::micro> (end - begin).count());
        nextBlock += std::chrono::duration_cast<Clock::duration> (blockDuration);
        if (end < nextBlock)
            std::this_thread::sleep_until (nextBlock);
        else
            nextBlock = end;
    }
    if (reloadThread.joinable())
        reloadThread.join();

    const auto summary = summarise (timings, deadlineUs);
    printSummary ("CAB", sampleRate, blockSize, instances,
                  concurrentReload ? "reload" : "steady", summary, measuredBlocks);
    return finite;
}

juce::AudioProcessorParameter* findParameter (juce::AudioProcessor& processor, const juce::String& name)
{
    for (auto* parameter : processor.getParameters())
        if (parameter != nullptr && parameter->getName (128).equalsIgnoreCase (name))
            return parameter;
    return nullptr;
}

bool setNormalised (juce::AudioProcessor& processor, const juce::String& name, float value)
{
    auto* parameter = findParameter (processor, name);
    if (parameter == nullptr)
        return false;
    parameter->setValueNotifyingHost (value);
    return true;
}

bool setText (juce::AudioProcessor& processor, const juce::String& name, const juce::String& value)
{
    auto* parameter = findParameter (processor, name);
    if (parameter == nullptr)
        return false;
    parameter->setValueNotifyingHost (parameter->getValueForText (value));
    return true;
}

std::unique_ptr<juce::AudioPluginInstance> loadPlugin (juce::AudioPluginFormatManager& manager,
                                                       const juce::String& path,
                                                       double sampleRate, int blockSize)
{
    juce::VST3PluginFormat scanner;
    juce::OwnedArray<juce::PluginDescription> descriptions;
    scanner.findAllTypesForFile (descriptions, path);
    if (descriptions.isEmpty())
        return {};
    juce::String error;
    return manager.createPluginInstance (*descriptions[0], sampleRate, blockSize, error);
}

bool runStreCase (juce::AudioPluginFormatManager& manager, const juce::String& path,
                   double sampleRate, int blockSize, int engine, bool automate)
{
    std::cout << "BEGIN STRE sr=" << (int) sampleRate << " block=" << blockSize
              << " engine=" << engine << " automate=" << (automate ? 1 : 0) << '\n';
    auto plugin = loadPlugin (manager, path, sampleRate, blockSize);
    if (plugin == nullptr)
        return false;
    plugin->prepareToPlay (sampleRate, blockSize);
    bool ok = setNormalised (*plugin, "Engine", (float) engine / 3.0f);
    ok = setNormalised (*plugin, "Arm", 1.0f) && ok;
    ok = setNormalised (*plugin, "PDC", 1.0f) && ok;
    ok = setText (*plugin, "Max Window", "8192") && ok;
    ok = setText (*plugin, "Window", automate ? "64" : "8192") && ok;

    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    double phase = 0.0;
    for (int warmup = 0; warmup < 64; ++warmup)
    {
        fillSignal (buffer, sampleRate, phase);
        plugin->processBlock (buffer, midi);
    }

    constexpr int measuredBlocks = 320;
    const double deadlineUs = 1.0e6 * (double) blockSize / sampleRate;
    const auto blockDuration = std::chrono::duration<double> ((double) blockSize / sampleRate);
    std::vector<double> timings;
    timings.reserve (measuredBlocks);
    auto nextBlock = Clock::now();
    for (int block = 0; block < measuredBlocks; ++block)
    {
        if (automate && block % 12 == 0)
            ok = setText (*plugin, "Window", ((block / 12) & 1) == 0 ? "8192" : "64") && ok;
        fillSignal (buffer, sampleRate, phase);
        const auto begin = Clock::now();
        plugin->processBlock (buffer, midi);
        const auto end = Clock::now();
        timings.push_back (std::chrono::duration<double, std::micro> (end - begin).count());
        ok = allFinite (buffer) && ok;
        nextBlock += std::chrono::duration_cast<Clock::duration> (blockDuration);
        if (end < nextBlock)
            std::this_thread::sleep_until (nextBlock);
        else
            nextBlock = end;
    }

    const auto summary = summarise (timings, deadlineUs);
    printSummary (engine == 2 ? "STRE-FFT1" : "STRE-FFT2", sampleRate, blockSize, 1,
                  automate ? "automate-64-8192" : "steady-8192", summary, measuredBlocks);
    plugin->releaseResources();
    return ok;
}

bool runStreStretchCase (juce::AudioPluginFormatManager& manager, const juce::String& path,
                         double sampleRate, int blockSize, float pitchControl, int window)
{
    auto plugin = loadPlugin (manager, path, sampleRate, blockSize);
    if (plugin == nullptr)
        return false;

    bool ok = setText (*plugin, "Engine", "0");
    ok = setText (*plugin, "Amount", "70") && ok;
    ok = setText (*plugin, "Pitch", juce::String (pitchControl, 4)) && ok;
    ok = setText (*plugin, "Jitter", "0") && ok;
    ok = setText (*plugin, "Window", juce::String (window)) && ok;
    ok = setText (*plugin, "Max Window", "8192") && ok;
    ok = setNormalised (*plugin, "Arm", 1.0f) && ok;
    ok = setNormalised (*plugin, "PDC", 1.0f) && ok;
    plugin->prepareToPlay (sampleRate, blockSize);

    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    double phase = 0.0;
    for (int warmup = 0; warmup < 256; ++warmup)
    {
        fillSignal (buffer, sampleRate, phase);
        plugin->processBlock (buffer, midi);
    }

    constexpr int measuredBlocks = 2048;
    const double deadlineUs = 1.0e6 * (double) blockSize / sampleRate;
    std::vector<double> timings;
    timings.reserve (measuredBlocks);
    for (int block = 0; block < measuredBlocks; ++block)
    {
        fillSignal (buffer, sampleRate, phase);
        const auto begin = Clock::now();
        plugin->processBlock (buffer, midi);
        const auto end = Clock::now();
        timings.push_back (std::chrono::duration<double, std::micro> (end - begin).count());
        ok = allFinite (buffer) && ok;
    }

    const auto summary = summarise (timings, deadlineUs);
    const auto mode = juce::String (pitchControl <= 0.001f ? "pitch-0.25x" : "pitch-2x")
        + "-window-" + juce::String (window);
    printSummary ("STRE-STRETCH", sampleRate, blockSize, 1, mode.toRawUTF8(),
                  summary, measuredBlocks);
    plugin->releaseResources();
    return ok;
}

bool runStreGrainCase (juce::AudioPluginFormatManager& manager, const juce::String& path,
                       double sampleRate, int blockSize, float jitter, int window)
{
    auto plugin = loadPlugin (manager, path, sampleRate, blockSize);
    if (plugin == nullptr)
        return false;

    bool ok = setText (*plugin, "Engine", "1");
    ok = setText (*plugin, "Amount", "70") && ok;
    ok = setText (*plugin, "Pitch", "0.75") && ok;
    ok = setText (*plugin, "Grain", "20") && ok;
    ok = setText (*plugin, "Jitter", juce::String (jitter, 1)) && ok;
    ok = setText (*plugin, "Window", juce::String (window)) && ok;
    ok = setText (*plugin, "Max Window", "8192") && ok;
    ok = setNormalised (*plugin, "Arm", 1.0f) && ok;
    ok = setNormalised (*plugin, "PDC", 1.0f) && ok;
    plugin->prepareToPlay (sampleRate, blockSize);

    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    double phase = 0.0;
    for (int warmup = 0; warmup < 256; ++warmup)
    {
        fillSignal (buffer, sampleRate, phase);
        plugin->processBlock (buffer, midi);
    }

    constexpr int measuredBlocks = 2048;
    const double deadlineUs = 1.0e6 * (double) blockSize / sampleRate;
    std::vector<double> timings;
    timings.reserve (measuredBlocks);
    for (int block = 0; block < measuredBlocks; ++block)
    {
        fillSignal (buffer, sampleRate, phase);
        const auto begin = Clock::now();
        plugin->processBlock (buffer, midi);
        const auto end = Clock::now();
        timings.push_back (std::chrono::duration<double, std::micro> (end - begin).count());
        ok = allFinite (buffer) && ok;
    }

    const auto summary = summarise (timings, deadlineUs);
    const auto mode = juce::String (jitter > 0.0f ? "jitter-35" : "jitter-0")
        + "-grain-20-window-" + juce::String (window);
    printSummary ("STRE-GRAIN", sampleRate, blockSize, 1, mode.toRawUTF8(),
                  summary, measuredBlocks);
    plugin->releaseResources();
    return ok;
}

bool runStreMultiInstanceCase (juce::AudioPluginFormatManager& manager,
                               const juce::String& path, double sampleRate,
                               int blockSize, int engine, int instances, int window)
{
    std::vector<std::unique_ptr<juce::AudioPluginInstance>> plugins;
    std::vector<juce::AudioBuffer<float>> buffers;
    std::vector<double> phases ((size_t) instances, 0.0);
    bool ok = true;
    for (int instance = 0; instance < instances; ++instance)
    {
        auto plugin = loadPlugin (manager, path, sampleRate, blockSize);
        if (plugin == nullptr)
            return false;
        ok = setText (*plugin, "Engine", engine == 0 ? "0" : "1") && ok;
        ok = setText (*plugin, "Amount", "70") && ok;
        ok = setText (*plugin, "Pitch", engine == 0 ? "0" : "0.75") && ok;
        ok = setText (*plugin, "Grain", "20") && ok;
        ok = setText (*plugin, "Jitter", engine == 0 ? "0" : "35") && ok;
        ok = setText (*plugin, "Window", juce::String (window)) && ok;
        ok = setText (*plugin, "Max Window", "8192") && ok;
        ok = setNormalised (*plugin, "Arm", 1.0f) && ok;
        ok = setNormalised (*plugin, "PDC", 1.0f) && ok;
        plugin->prepareToPlay (sampleRate, blockSize);
        buffers.emplace_back (2, blockSize);
        phases[(size_t) instance] = 0.17 * (double) instance;
        plugins.push_back (std::move (plugin));
    }

    juce::MidiBuffer midi;
    const auto fillAll = [&]()
    {
        for (int instance = 0; instance < instances; ++instance)
            fillSignal (buffers[(size_t) instance], sampleRate, phases[(size_t) instance]);
    };
    for (int warmup = 0; warmup < 256; ++warmup)
    {
        fillAll();
        for (int instance = 0; instance < instances; ++instance)
            plugins[(size_t) instance]->processBlock (buffers[(size_t) instance], midi);
    }

    constexpr int measuredBlocks = 2048;
    const double deadlineUs = 1.0e6 * (double) blockSize / sampleRate;
    std::vector<double> timings;
    timings.reserve (measuredBlocks);
    for (int block = 0; block < measuredBlocks; ++block)
    {
        fillAll();
        const auto begin = Clock::now();
        for (int instance = 0; instance < instances; ++instance)
            plugins[(size_t) instance]->processBlock (buffers[(size_t) instance], midi);
        const auto end = Clock::now();
        timings.push_back (std::chrono::duration<double, std::micro> (end - begin).count());
        for (const auto& buffer : buffers)
            ok = allFinite (buffer) && ok;
    }

    const auto summary = summarise (timings, deadlineUs);
    printSummary (engine == 0 ? "STRE-STRETCH-MULTI" : "STRE-GRAIN-MULTI",
                  sampleRate, blockSize, instances,
                  engine == 0 ? "pitch-0.25x" : "pitch-2x-jitter-35-grain-20",
                  summary, measuredBlocks);
    for (auto& plugin : plugins)
        plugin->releaseResources();
    return ok;
}

bool runExtremeBlock (juce::AudioPluginFormatManager& manager, const juce::String& path,
                      const char* name)
{
    constexpr double sampleRate = 48000.0;
    const int extremeBlock = juce::jmax (1, juce::SystemStats::getEnvironmentVariable (
        "TR_EXTREME_BLOCK", "70000").getIntValue());
    std::cout << "BEGIN EXTREME plugin=" << name << " samples=" << extremeBlock << '\n';
    auto plugin = loadPlugin (manager, path, sampleRate, extremeBlock);
    if (plugin == nullptr)
        return false;
    plugin->prepareToPlay (sampleRate, extremeBlock);
    juce::AudioBuffer<float> buffer (2, extremeBlock);
    juce::MidiBuffer midi;
    double phase = 0.0;
    fillSignal (buffer, sampleRate, phase);
    const auto begin = Clock::now();
    plugin->processBlock (buffer, midi);
    const auto elapsedUs = std::chrono::duration<double, std::micro> (Clock::now() - begin).count();
    const bool ok = allFinite (buffer);
    std::cout << "EXTREME plugin=" << name << " samples=" << extremeBlock
              << " elapsed_us=" << elapsedUs << " finite=" << (ok ? 1 : 0) << '\n';
    plugin->releaseResources();
    return ok;
}
} // namespace

int main (int argc, char** argv)
{
    std::cout.setf (std::ios::unitbuf);
    juce::ScopedJuceInitialiser_GUI juceInitialiser;
    if (argc != 4)
    {
        std::cerr << "Usage: TRC3QualificationProbe <CAB-TR.vst3> <SAT-TR.vst3> <STRE-TR.vst3>\n";
        return 2;
    }

    juce::AudioPluginFormatManager manager;
    manager.addDefaultFormats();
    const juce::String cabPath = juce::String::fromUTF8 (argv[1]);
    const juce::String satPath = juce::String::fromUTF8 (argv[2]);
    const juce::String strePath = juce::String::fromUTF8 (argv[3]);
    const auto only = juce::SystemStats::getEnvironmentVariable ("TR_C3_ONLY", {});
    if (only == "extreme-cab")
        return runExtremeBlock (manager, cabPath, "CAB-TR") ? 0 : 1;
    if (only == "extreme-sat")
        return runExtremeBlock (manager, satPath, "SAT-TR") ? 0 : 1;
    if (only == "cab-192k-4x")
        return runCabCase (192000.0, 256, 1.0, 4, 240, false) ? 0 : 1;
    if (only == "stre-stretch")
    {
        bool stretchOk = true;
        for (const double sampleRate : { 48000.0, 96000.0, 192000.0 })
        {
            const int window = (int) std::lround (512.0 * sampleRate / 48000.0);
            for (const int blockSize : { 64, 256 })
            {
                stretchOk = runStreStretchCase (manager, strePath, sampleRate, blockSize,
                                                 0.0f, window) && stretchOk;
                stretchOk = runStreStretchCase (manager, strePath, sampleRate, blockSize,
                                                 0.75f, window) && stretchOk;
            }
        }
        return stretchOk ? 0 : 1;
    }
    if (only == "stre-grain")
    {
        bool grainOk = true;
        for (const double sampleRate : { 48000.0, 96000.0, 192000.0 })
        {
            const int window = (int) std::lround (512.0 * sampleRate / 48000.0);
            for (const int blockSize : { 64, 256 })
                for (const float jitter : { 0.0f, 35.0f })
                    grainOk = runStreGrainCase (manager, strePath, sampleRate, blockSize,
                                                jitter, window) && grainOk;
        }
        return grainOk ? 0 : 1;
    }
    if (only == "stre-multi")
    {
        bool multiOk = true;
        for (const double sampleRate : { 48000.0, 96000.0, 192000.0 })
        {
            const int window = (int) std::lround (512.0 * sampleRate / 48000.0);
            for (const int blockSize : { 64, 256 })
                for (const int engine : { 0, 1 })
                    for (const int instances : { 1, 2, 4 })
                        multiOk = runStreMultiInstanceCase (manager, strePath, sampleRate,
                                                            blockSize, engine, instances,
                                                            window) && multiOk;
        }
        return multiOk ? 0 : 1;
    }

    bool ok = true;
    for (const double sampleRate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        ok = runCabCase (sampleRate, 256, 1.0, 1, 240, false) && ok;
        ok = runCabCase (sampleRate, 256, 1.0, 4, 240, false) && ok;
    }
    ok = runCabCase (48000.0, 64, 5.0, 4, 320, false) && ok;
    ok = runCabCase (48000.0, 256, 2.0, 1, 320, true) && ok;

    for (const double sampleRate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        ok = runStreCase (manager, strePath, sampleRate, 256, 2, false) && ok;
        ok = runStreCase (manager, strePath, sampleRate, 256, 2, true) && ok;
        ok = runStreCase (manager, strePath, sampleRate, 256, 3, true) && ok;
    }
    ok = runExtremeBlock (manager, cabPath, "CAB-TR") && ok;
    ok = runExtremeBlock (manager, satPath, "SAT-TR") && ok;

    if (! ok)
    {
        std::cerr << "FAIL: C3 qualification contract\n";
        return 1;
    }
    std::cout << "PASS: C3 qualification output is finite\n";
    return 0;
}
