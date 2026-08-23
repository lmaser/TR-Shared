#include <JuceHeader.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <numeric>
#include <vector>

namespace
{
using Clock = std::chrono::steady_clock;

struct Result
{
    double nullMax = 0.0;
    double nullRms = 0.0;
    double silencePeak = 0.0;
    double stateMax = 0.0;
    double automationMaxDelta = 0.0;
    double cpuP50Us = 0.0;
    double cpuP99Us = 0.0;
    double renderPeak = 0.0;
    double renderRms = 0.0;
    double renderDc = 0.0;
    bool finite = true;
};

juce::AudioProcessorParameter* findParameter (juce::AudioProcessor& processor, const juce::String& name)
{
    for (auto* parameter : processor.getParameters())
        if (parameter != nullptr && parameter->getName (128).equalsIgnoreCase (name))
            return parameter;
    return nullptr;
}

bool setNormalisedIfPresent (juce::AudioProcessor& processor, const juce::String& name, float value)
{
    if (auto* parameter = findParameter (processor, name))
    {
        parameter->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, value));
        return true;
    }
    return false;
}

bool setTextIfPresent (juce::AudioProcessor& processor, const juce::String& name,
                       const juce::String& value)
{
    if (auto* parameter = findParameter (processor, name))
    {
        parameter->setValueNotifyingHost (parameter->getValueForText (value));
        return true;
    }
    return false;
}

void setDeterministicCommonState (juce::AudioProcessor& processor, float mix)
{
    setNormalisedIfPresent (processor, "Mix", mix);
    setTextIfPresent (processor, "Input", "0");
    setTextIfPresent (processor, "Output", "0");
    setNormalisedIfPresent (processor, "Lim Mode", 0.0f);
    setNormalisedIfPresent (processor, "Lim Quality", 0.0f);
    setNormalisedIfPresent (processor, "Chaos Filter", 0.0f);
    setNormalisedIfPresent (processor, "Chaos Delay", 0.0f);
    setTextIfPresent (processor, "Jitter", "0");
    setNormalisedIfPresent (processor, "Sidechain", 0.0f);
}

std::unique_ptr<juce::AudioPluginInstance> loadPlugin (juce::AudioPluginFormatManager& manager,
                                                       const juce::String& path,
                                                       double sampleRate, int blockSize,
                                                       juce::String& name)
{
    juce::VST3PluginFormat scanner;
    juce::OwnedArray<juce::PluginDescription> descriptions;
    scanner.findAllTypesForFile (descriptions, path);
    if (descriptions.isEmpty())
        return {};
    name = descriptions[0]->name;
    juce::String error;
    auto plugin = manager.createPluginInstance (*descriptions[0], sampleRate, blockSize, error);
    if (plugin == nullptr)
        std::cerr << "LOAD_ERROR path=" << path << " error=" << error << '\n';
    return plugin;
}

float canonicalSample (int channel, int sample, double sampleRate) noexcept
{
    const double time = (double) sample / sampleRate;
    const double chirpPhase = juce::MathConstants<double>::twoPi
                            * (45.0 * time + 0.5 * 4200.0 * time * time);
    const double tonePhase = juce::MathConstants<double>::twoPi
                           * (channel == 0 ? 997.0 : 1499.0) * time;
    const float impulse = (sample % juce::jmax (1, (int) (sampleRate * 0.5)) == 0)
                        ? (channel == 0 ? 0.35f : -0.28f) : 0.0f;
    const juce::uint32 hash = (juce::uint32) sample * 1664525u
                            + (juce::uint32) channel * 1013904223u + 0x9e3779b9u;
    const float noise = ((float) ((hash >> 8) & 0xffffu) / 32767.5f - 1.0f) * 0.002f;
    return impulse + 0.12f * (float) std::sin (tonePhase)
                   + 0.04f * (float) std::sin (chirpPhase) + noise;
}

void fillCanonical (juce::AudioBuffer<float>& buffer, int absoluteStart, double sampleRate)
{
    for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
        for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
            buffer.setSample (channel, sample,
                              canonicalSample (channel, absoluteStart + sample, sampleRate));
}

void fillAutomationTone (juce::AudioBuffer<float>& buffer, int absoluteStart, double sampleRate)
{
    for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
    {
        const double frequency = channel == 0 ? 997.0 : 1499.0;
        for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
        {
            const double time = (double) (absoluteStart + sample) / sampleRate;
            buffer.setSample (channel, sample, 0.12f * (float) std::sin (
                juce::MathConstants<double>::twoPi * frequency * time));
        }
    }
}

bool bufferIsFinite (const juce::AudioBuffer<float>& buffer)
{
    for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
        for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
            if (! std::isfinite (buffer.getSample (channel, sample)))
                return false;
    return true;
}

std::vector<float> render (juce::AudioProcessor& processor, double sampleRate,
                           int blockSize, int totalSamples, bool silence,
                           bool automateMix, Result* result)
{
    std::vector<float> output ((size_t) totalSamples * 2u, 0.0f);
    juce::MidiBuffer midi;
    float previous[2] {};
    bool havePrevious[2] {};
    for (int start = 0, blockIndex = 0; start < totalSamples; start += blockSize, ++blockIndex)
    {
        const int count = juce::jmin (blockSize, totalSamples - start);
        juce::AudioBuffer<float> block (2, count);
        if (silence)
            block.clear();
        else if (automateMix)
            fillAutomationTone (block, start, sampleRate);
        else
            fillCanonical (block, start, sampleRate);
        if (automateMix && blockIndex % 8 == 0)
            setNormalisedIfPresent (processor, "Mix", ((blockIndex / 8) & 1) == 0 ? 0.0f : 1.0f);
        processor.processBlock (block, midi);
        if (result != nullptr)
            result->finite = bufferIsFinite (block) && result->finite;
        for (int channel = 0; channel < 2; ++channel)
        {
            for (int sample = 0; sample < count; ++sample)
            {
                const float value = block.getSample (channel, sample);
                output[(size_t) (start + sample) * 2u + (size_t) channel] = value;
                const bool automationBoundary = automateMix && blockIndex > 0
                                             && blockIndex % 8 == 0 && sample == 0;
                if (result != nullptr && automationBoundary && havePrevious[channel])
                    result->automationMaxDelta = juce::jmax (
                        result->automationMaxDelta, (double) std::abs (value - previous[channel]));
                previous[channel] = value;
                havePrevious[channel] = true;
            }
        }
    }
    return output;
}

void measureSignal (const std::vector<float>& signal, Result& result)
{
    double sumSquares = 0.0;
    double sum = 0.0;
    double peak = 0.0;
    for (const float sample : signal)
    {
        peak = juce::jmax (peak, (double) std::abs (sample));
        sumSquares += (double) sample * (double) sample;
        sum += sample;
    }
    result.renderPeak = peak;
    result.renderRms = std::sqrt (sumSquares / (double) juce::jmax ((size_t) 1, signal.size()));
    result.renderDc = sum / (double) juce::jmax ((size_t) 1, signal.size());
}

void measureNull (const std::vector<float>& output, double sampleRate, Result& result)
{
    double sumSquares = 0.0;
    double peak = 0.0;
    for (size_t frame = 0; frame < output.size() / 2u; ++frame)
        for (int channel = 0; channel < 2; ++channel)
        {
            const double error = (double) output[frame * 2u + (size_t) channel]
                               - canonicalSample (channel, (int) frame, sampleRate);
            peak = juce::jmax (peak, std::abs (error));
            sumSquares += error * error;
        }
    result.nullMax = peak;
    result.nullRms = std::sqrt (sumSquares / (double) juce::jmax ((size_t) 1, output.size()));
}

double maxDifference (const std::vector<float>& a, const std::vector<float>& b)
{
    double result = 0.0;
    for (size_t index = 0; index < juce::jmin (a.size(), b.size()); ++index)
        result = juce::jmax (result, (double) std::abs (a[index] - b[index]));
    return result;
}

void writeWav (const juce::File& file, const std::vector<float>& interleaved,
               double sampleRate)
{
    file.deleteFile();
    std::unique_ptr<juce::FileOutputStream> stream (file.createOutputStream());
    if (stream == nullptr)
        return;
    juce::WavAudioFormat format;
    std::unique_ptr<juce::AudioFormatWriter> writer (
        format.createWriterFor (stream.get(), sampleRate, 2, 24, {}, 0));
    if (writer == nullptr)
        return;
    stream.release();
    const int frames = (int) (interleaved.size() / 2u);
    juce::AudioBuffer<float> buffer (2, frames);
    for (int frame = 0; frame < frames; ++frame)
        for (int channel = 0; channel < 2; ++channel)
            buffer.setSample (channel, frame, interleaved[(size_t) frame * 2u + (size_t) channel]);
    writer->writeFromAudioSampleBuffer (buffer, 0, frames);
}

std::pair<double, double> benchmark (juce::AudioProcessor& processor,
                                     double sampleRate, int blockSize)
{
    juce::AudioBuffer<float> block (2, blockSize);
    juce::MidiBuffer midi;
    fillCanonical (block, 0, sampleRate);
    for (int warmup = 0; warmup < 64; ++warmup)
        processor.processBlock (block, midi);
    std::vector<double> timings;
    timings.reserve (512);
    for (int iteration = 0; iteration < 512; ++iteration)
    {
        fillCanonical (block, iteration * blockSize, sampleRate);
        const auto begin = Clock::now();
        processor.processBlock (block, midi);
        const auto end = Clock::now();
        timings.push_back (std::chrono::duration<double, std::micro> (end - begin).count());
    }
    std::sort (timings.begin(), timings.end());
    return { timings[timings.size() / 2], timings[(timings.size() * 99) / 100] };
}

void writeParameterInventory (juce::AudioProcessor& processor, const juce::File& file)
{
    juce::String text;
    int index = 0;
    for (auto* parameter : processor.getParameters())
    {
        if (parameter == nullptr)
            continue;
        text << index++ << "\t" << parameter->getName (128) << "\t"
             << parameter->getCurrentValueAsText() << "\tsteps=" << parameter->getNumSteps() << "\n";
    }
    file.replaceWithText (text);
}

bool qualifyPlugin (juce::AudioPluginFormatManager& manager, const juce::String& path,
                    const juce::File& outputDir, double sampleRate, int blockSize)
{
    juce::String name;
    auto nullPlugin = loadPlugin (manager, path, sampleRate, blockSize, name);
    if (nullPlugin == nullptr)
        return false;
    if ((int) sampleRate == 48000)
        writeParameterInventory (*nullPlugin, outputDir.getChildFile (name + "-parameters.txt"));

    Result result;
    setDeterministicCommonState (*nullPlugin, 0.0f);
    nullPlugin->prepareToPlay (sampleRate, blockSize);
    const int oneSecond = (int) sampleRate;
    const auto nullOutput = render (*nullPlugin, sampleRate, blockSize, oneSecond, false, false, &result);
    measureNull (nullOutput, sampleRate, result);
    nullPlugin->releaseResources();

    juce::String ignoredName;
    auto silencePlugin = loadPlugin (manager, path, sampleRate, blockSize, ignoredName);
    setDeterministicCommonState (*silencePlugin, 1.0f);
    silencePlugin->prepareToPlay (sampleRate, blockSize);
    const auto silence = render (*silencePlugin, sampleRate, blockSize, oneSecond, true, false, &result);
    for (const float sample : silence)
        result.silencePeak = juce::jmax (result.silencePeak, (double) std::abs (sample));
    silencePlugin->releaseResources();

    auto stateA = loadPlugin (manager, path, sampleRate, blockSize, ignoredName);
    auto stateB = loadPlugin (manager, path, sampleRate, blockSize, ignoredName);
    setDeterministicCommonState (*stateA, 0.37f);
    setTextIfPresent (*stateA, "Input", "-3");
    setTextIfPresent (*stateA, "Output", "-2");
    juce::MemoryBlock state;
    stateA->getStateInformation (state);
    stateB->setStateInformation (state.getData(), (int) state.getSize());
    stateA->prepareToPlay (sampleRate, blockSize);
    stateB->prepareToPlay (sampleRate, blockSize);
    const auto stateOutA = render (*stateA, sampleRate, blockSize, oneSecond, false, false, &result);
    const auto stateOutB = render (*stateB, sampleRate, blockSize, oneSecond, false, false, &result);
    result.stateMax = maxDifference (stateOutA, stateOutB);
    stateA->releaseResources();
    stateB->releaseResources();

    auto automationPlugin = loadPlugin (manager, path, sampleRate, blockSize, ignoredName);
    setDeterministicCommonState (*automationPlugin, 0.0f);
    automationPlugin->prepareToPlay (sampleRate, blockSize);
    render (*automationPlugin, sampleRate, blockSize, oneSecond * 2, false, true, &result);
    automationPlugin->releaseResources();

    auto renderPlugin = loadPlugin (manager, path, sampleRate, blockSize, ignoredName);
    setDeterministicCommonState (*renderPlugin, 1.0f);
    renderPlugin->prepareToPlay (sampleRate, blockSize);
    const auto rendered = render (*renderPlugin, sampleRate, blockSize, oneSecond * 2, false, false, &result);
    measureSignal (rendered, result);
    const auto cpu = benchmark (*renderPlugin, sampleRate, blockSize);
    result.cpuP50Us = cpu.first;
    result.cpuP99Us = cpu.second;
    if ((int) sampleRate == 48000)
        writeWav (outputDir.getChildFile (name + "-default-48k.wav"), rendered, sampleRate);
    renderPlugin->releaseResources();

    std::cout << "DQ plugin=" << name
              << " sr=" << (int) sampleRate
              << " null_max=" << result.nullMax
              << " null_rms=" << result.nullRms
              << " silence_peak=" << result.silencePeak
              << " state_max=" << result.stateMax
              << " automation_delta=" << result.automationMaxDelta
              << " cpu_p50_us=" << result.cpuP50Us
              << " cpu_p99_us=" << result.cpuP99Us
              << " render_peak=" << result.renderPeak
              << " render_rms=" << result.renderRms
              << " render_dc=" << result.renderDc
              << " finite=" << (result.finite ? 1 : 0) << '\n';
    return result.finite;
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;
    std::cout.setf (std::ios::unitbuf);
    if (argc != 9)
    {
        std::cerr << "Usage: TRDQCommonProbe <output-dir> <seven plugin.vst3 paths>\n";
        return 2;
    }

    const juce::File outputDir (juce::String::fromUTF8 (argv[1]));
    outputDir.createDirectory();
    juce::AudioPluginFormatManager manager;
    manager.addDefaultFormats();
    bool ok = true;
    constexpr int blockSize = 256;
    for (int pluginIndex = 0; pluginIndex < 7; ++pluginIndex)
        for (const double sampleRate : { 44100.0, 48000.0, 96000.0, 192000.0 })
            ok = qualifyPlugin (manager, juce::String::fromUTF8 (argv[pluginIndex + 2]),
                                outputDir, sampleRate, blockSize) && ok;

    if (! ok)
    {
        std::cerr << "FAIL: DQ common signal contract\n";
        return 1;
    }
    std::cout << "PASS: DQ common signal outputs are finite\n";
    return 0;
}
