#include <JuceHeader.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numeric>
#include <vector>

namespace
{
constexpr int kChannels = 2;
constexpr int kBlockSize = 256;

struct AudioData
{
    juce::AudioBuffer<float> samples;
    double sampleRate = 0.0;
};

struct SignalStats
{
    double rms = 0.0;
    double peak = 0.0;
    double dc = 0.0;
    double maxDelta = 0.0;
    bool finite = true;
};

juce::AudioProcessorParameter* findParameterByName (juce::AudioProcessor& processor,
                                                     const juce::String& name)
{
    for (auto* parameter : processor.getParameters())
        if (parameter != nullptr && parameter->getName (128).equalsIgnoreCase (name))
            return parameter;
    return nullptr;
}

juce::AudioProcessorParameter* findParameterById (juce::AudioProcessor& processor,
                                                   const juce::String& id)
{
    for (auto* parameter : processor.getParameters())
    {
        if (auto* hosted = dynamic_cast<juce::HostedAudioProcessorParameter*> (parameter))
            if (hosted->getParameterID().equalsIgnoreCase (id))
                return parameter;
        if (auto* identified = dynamic_cast<juce::AudioProcessorParameterWithID*> (parameter))
            if (identified->paramID.equalsIgnoreCase (id))
                return parameter;
    }
    return nullptr;
}

bool setParameter (juce::AudioProcessor& processor, const juce::String& name,
                   const juce::String& text)
{
    if (auto* parameter = findParameterByName (processor, name))
    {
        parameter->setValueNotifyingHost (parameter->getValueForText (text));
        return true;
    }
    std::cerr << "MISSING_PARAMETER name=" << name << '\n';
    return false;
}

bool setParameterId (juce::AudioProcessor& processor, const juce::String& id,
                     const juce::String& text)
{
    if (auto* parameter = findParameterById (processor, id))
    {
        parameter->setValueNotifyingHost (parameter->getValueForText (text));
        return true;
    }
    std::cerr << "MISSING_PARAMETER id=" << id << '\n';
    return false;
}

std::unique_ptr<juce::AudioPluginInstance> loadPlugin (
    juce::AudioPluginFormatManager& manager, const juce::String& path,
    double sampleRate, int blockSize, juce::String& name)
{
    juce::VST3PluginFormat scanner;
    juce::OwnedArray<juce::PluginDescription> descriptions;
    scanner.findAllTypesForFile (descriptions, path);
    if (descriptions.isEmpty())
    {
        std::cerr << "NO_PLUGIN_DESCRIPTION path=" << path << '\n';
        return {};
    }

    juce::String error;
    auto plugin = manager.createPluginInstance (*descriptions[0], sampleRate, blockSize, error);
    if (plugin == nullptr)
        std::cerr << "LOAD_ERROR path=" << path << " error=" << error << '\n';
    else
        name = descriptions[0]->name;
    return plugin;
}

AudioData readAudio (juce::AudioFormatManager& formats, const juce::File& file,
                     double maximumSeconds = 0.0)
{
    AudioData result;
    auto reader = std::unique_ptr<juce::AudioFormatReader> (formats.createReaderFor (file));
    if (reader == nullptr)
    {
        std::cerr << "AUDIO_READ_ERROR file=" << file.getFullPathName() << '\n';
        return result;
    }

    result.sampleRate = reader->sampleRate;
    auto frames = (int64) reader->lengthInSamples;
    if (maximumSeconds > 0.0)
        frames = juce::jmin (frames, (int64) std::llround (maximumSeconds * result.sampleRate));
    const int frameCount = (int) juce::jlimit ((int64) 0, (int64) std::numeric_limits<int>::max(), frames);
    result.samples.setSize (kChannels, frameCount);
    juce::AudioBuffer<float> source ((int) juce::jmax ((unsigned int) 1, reader->numChannels), frameCount);
    reader->read (&source, 0, frameCount, 0, true, true);
    for (int channel = 0; channel < kChannels; ++channel)
        result.samples.copyFrom (channel, 0, source,
                                 juce::jmin (channel, source.getNumChannels() - 1), 0, frameCount);
    return result;
}

void writeWav (const juce::File& file, const AudioData& audio)
{
    file.getParentDirectory().createDirectory();
    file.deleteFile();
    auto stream = std::unique_ptr<juce::FileOutputStream> (file.createOutputStream());
    if (stream == nullptr)
        return;
    juce::WavAudioFormat format;
    auto writer = std::unique_ptr<juce::AudioFormatWriter> (
        format.createWriterFor (stream.release(), audio.sampleRate, kChannels, 24, {}, 0));
    if (writer != nullptr)
        writer->writeFromAudioSampleBuffer (audio.samples, 0, audio.samples.getNumSamples());
}

SignalStats analyse (const juce::AudioBuffer<float>& audio, int startFrame = 0)
{
    SignalStats stats;
    startFrame = juce::jlimit (0, audio.getNumSamples(), startFrame);
    double sum = 0.0;
    double sumSquares = 0.0;
    size_t count = 0;
    for (int channel = 0; channel < juce::jmin (kChannels, audio.getNumChannels()); ++channel)
    {
        const auto* data = audio.getReadPointer (channel);
        for (int frame = startFrame; frame < audio.getNumSamples(); ++frame)
        {
            const double value = data[frame];
            stats.finite = stats.finite && std::isfinite (value);
            stats.peak = juce::jmax (stats.peak, std::abs (value));
            sum += value;
            sumSquares += value * value;
            ++count;
            if (frame > startFrame)
                stats.maxDelta = juce::jmax (stats.maxDelta,
                                              std::abs (value - (double) data[frame - 1]));
        }
    }
    if (count > 0)
    {
        stats.rms = std::sqrt (sumSquares / (double) count);
        stats.dc = sum / (double) count;
    }
    return stats;
}

double toDb (double gain)
{
    return 20.0 * std::log10 (juce::jmax (1.0e-20, gain));
}

double independentTruePeak (const juce::AudioBuffer<float>& audio)
{
    if (audio.getNumSamples() == 0)
        return 0.0;
    constexpr int maximumBlock = 4096;
    juce::dsp::Oversampling<float> oversampler (
        kChannels, 4, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
    oversampler.initProcessing (maximumBlock);
    oversampler.reset();
    double peak = 0.0;
    for (int start = 0; start < audio.getNumSamples(); start += maximumBlock)
    {
        const int count = juce::jmin (maximumBlock, audio.getNumSamples() - start);
        juce::AudioBuffer<float> block (kChannels, count);
        for (int channel = 0; channel < kChannels; ++channel)
            block.copyFrom (channel, 0, audio, channel, start, count);
        juce::dsp::AudioBlock<float> inputBlock (block);
        auto upsampled = oversampler.processSamplesUp (inputBlock);
        for (size_t channel = 0; channel < upsampled.getNumChannels(); ++channel)
        {
            const auto* data = upsampled.getChannelPointer (channel);
            for (size_t sample = 0; sample < upsampled.getNumSamples(); ++sample)
                peak = juce::jmax (peak, std::abs ((double) data[sample]));
        }
    }
    return peak;
}

AudioData render (juce::AudioProcessor& processor, const AudioData& input,
                  double tailSeconds = 0.0, double preGainDb = 0.0)
{
    const int tail = (int) std::llround (tailSeconds * input.sampleRate);
    AudioData output;
    output.sampleRate = input.sampleRate;
    output.samples.setSize (kChannels, input.samples.getNumSamples() + tail);
    output.samples.clear();
    processor.prepareToPlay (input.sampleRate, kBlockSize);
    const float preGain = juce::Decibels::decibelsToGain ((float) preGainDb);
    juce::MidiBuffer midi;
    for (int start = 0; start < output.samples.getNumSamples(); start += kBlockSize)
    {
        const int count = juce::jmin (kBlockSize, output.samples.getNumSamples() - start);
        juce::AudioBuffer<float> block (kChannels, count);
        block.clear();
        if (start < input.samples.getNumSamples())
        {
            const int inputCount = juce::jmin (count, input.samples.getNumSamples() - start);
            for (int channel = 0; channel < kChannels; ++channel)
            {
                block.copyFrom (channel, 0, input.samples, channel, start, inputCount);
                block.applyGain (channel, 0, inputCount, preGain);
            }
        }
        processor.processBlock (block, midi);
        for (int channel = 0; channel < kChannels; ++channel)
            output.samples.copyFrom (channel, start, block, channel, 0, count);
    }
    processor.releaseResources();
    return output;
}

AudioData makeSine (double sampleRate, double frequency, double seconds, float amplitude)
{
    AudioData audio;
    audio.sampleRate = sampleRate;
    const int frames = (int) std::llround (sampleRate * seconds);
    audio.samples.setSize (kChannels, frames);
    for (int frame = 0; frame < frames; ++frame)
    {
        const float value = amplitude * std::sin ((float) (juce::MathConstants<double>::twoPi
            * frequency * (double) frame / sampleRate));
        for (int channel = 0; channel < kChannels; ++channel)
            audio.samples.setSample (channel, frame, value);
    }
    return audio;
}

bool configureLimiterOnly (juce::AudioProcessor& plugin, const juce::String& quality)
{
    bool ok = true;
    ok = setParameter (plugin, "Input", "0") && ok;
    ok = setParameter (plugin, "Output", "0") && ok;
    ok = setParameter (plugin, "Mix", "0") && ok;
    ok = setParameter (plugin, "Lim Threshold", "-1") && ok;
    ok = setParameter (plugin, "Lim Mode", "GLOBAL") && ok;
    ok = setParameter (plugin, "Lim Quality", quality) && ok;
    return ok;
}

bool configureStre (juce::AudioProcessor& plugin, int engine, double ratio, float amount)
{
    const float pitch = (float) (0.5 + std::log2 (ratio) * 0.25);
    const int window = juce::jlimit (64, 8192,
        (int) std::llround (512.0 * plugin.getSampleRate() / 48000.0));
    bool ok = true;
    ok = setParameter (plugin, "Input", "0") && ok;
    ok = setParameter (plugin, "Output", "0") && ok;
    ok = setParameter (plugin, "Mix", "1") && ok;
    ok = setParameter (plugin, "Lim Mode", "NONE") && ok;
    ok = setParameter (plugin, "Engine", juce::String (engine)) && ok;
    ok = setParameter (plugin, "Amount", juce::String (amount, 2)) && ok;
    ok = setParameter (plugin, "Pitch", juce::String (pitch, 4)) && ok;
    ok = setParameter (plugin, "Grain", "80") && ok;
    ok = setParameter (plugin, "Window", juce::String (window)) && ok;
    ok = setParameter (plugin, "Max Window", "8192") && ok;
    ok = setParameter (plugin, "Jitter", "0") && ok;
    ok = setParameter (plugin, "Align", "1") && ok;
    ok = setParameter (plugin, "PDC", "1") && ok;
    ok = setParameter (plugin, "Arm", "1") && ok;
    return ok;
}

bool configureEcho (juce::AudioProcessor& plugin, int model)
{
    bool ok = true;
    ok = setParameter (plugin, "Input", "0") && ok;
    ok = setParameter (plugin, "Output", "0") && ok;
    ok = setParameter (plugin, "Mix", "1") && ok;
    ok = setParameter (plugin, "Time", "20") && ok;
    ok = setParameter (plugin, "Feedback", "0") && ok;
    ok = setParameter (plugin, "Mod", "0") && ok;
    ok = setParameter (plugin, "Jitter", "0") && ok;
    ok = setParameter (plugin, "Model", juce::String (model)) && ok;
    ok = setParameter (plugin, "Sat1 Drive", "70") && ok;
    ok = setParameter (plugin, "Sat2 Drive", "70") && ok;
    // BAND controls use the current host-facing semantic names. The former
    // Band Disp label was removed when the BAND contract converged on the
    // shared Diffusion/Size/Decay vocabulary.
    ok = setParameter (plugin, "Diffusion", "70") && ok;
    ok = setParameter (plugin, "Duck", "0") && ok;
    ok = setParameter (plugin, "Grain", "0") && ok;
    ok = setParameter (plugin, "Lim Mode", "NONE") && ok;
    return ok;
}

bool configureGra (juce::AudioProcessor& plugin, float pitch, float jitter)
{
    bool ok = true;
    ok = setParameter (plugin, "Input", "0") && ok;
    ok = setParameter (plugin, "Output", "0") && ok;
    ok = setParameter (plugin, "Mix", "1") && ok;
    ok = setParameter (plugin, "Time", "100") && ok;
    ok = setParameter (plugin, "Mod", "0") && ok;
    ok = setParameter (plugin, "Pitch", juce::String (pitch, 2)) && ok;
    ok = setParameter (plugin, "Scan", "20") && ok;
    ok = setParameter (plugin, "Smooth", "70") && ok;
    ok = setParameter (plugin, "Jitter", juce::String (jitter, 2)) && ok;
    ok = setParameter (plugin, "Auto", "1") && ok;
    ok = setParameter (plugin, "Trigger", "0") && ok;
    ok = setParameter (plugin, "Lim Mode", "NONE") && ok;
    return ok;
}

bool configureSat (juce::AudioProcessor& plugin, int model, int oversampling,
                   float drive = 0.7f)
{
    const juce::StringArray modelNames {
        "CLEAN", "TAPE", "TUBE", "TRANSISTOR", "DIODE",
        "OVERDRIVE A", "CLIPPER", "NAM", "OVERDRIVE B"
    };
    const juce::StringArray oversamplingNames { "x1", "x2", "x4", "x8", "x16" };
    if (! juce::isPositiveAndBelow (model, modelNames.size())
        || ! juce::isPositiveAndBelow (oversampling, oversamplingNames.size()))
        return false;

    bool ok = true;
    ok = setParameter (plugin, "Enable A", "1") && ok;
    ok = setParameter (plugin, "Enable B", "0") && ok;
    ok = setParameter (plugin, "Enable C", "0") && ok;
    ok = setParameter (plugin, "HP On A", "0") && ok;
    ok = setParameter (plugin, "LP On A", "0") && ok;
    ok = setParameter (plugin, "In A", "0") && ok;
    ok = setParameter (plugin, "Out A", "0") && ok;
    ok = setParameter (plugin, "Series A", "1") && ok;
    ok = setParameter (plugin, "Instability A", "0") && ok;
    ok = setParameter (plugin, "Mix A", "1") && ok;
    ok = setParameter (plugin, "Sat Type A", modelNames[model]) && ok;
    ok = setParameter (plugin, "Sat Drive A", juce::String (drive, 4)) && ok;
    ok = setParameter (plugin, "Sat Raw A", "0") && ok;
    ok = setParameter (plugin, "Input", "0") && ok;
    ok = setParameter (plugin, "Output", "0") && ok;
    ok = setParameter (plugin, "Route", "A>B>C") && ok;
    ok = setParameter (plugin, "Mix", "1") && ok;
    ok = setParameter (plugin, "Match", "None") && ok;
    ok = setParameter (plugin, "Norm", "Off") && ok;
    ok = setParameter (plugin, "Lim Mode", "NONE") && ok;
    ok = setParameter (plugin, "Oversampling", oversamplingNames[oversampling]) && ok;
    return ok;
}

void printRenderMetric (const juce::String& kind, const juce::String& material,
                        const juce::String& config, const AudioData& audio)
{
    const auto stats = analyse (audio.samples, (int) std::llround (audio.sampleRate * 0.25));
    std::cout << kind << " material=" << material << " config=" << config
              << " sr=" << (int) audio.sampleRate
              << " rms=" << stats.rms << " peak=" << stats.peak
              << " dc=" << stats.dc << " max_delta=" << stats.maxDelta
              << " finite=" << (stats.finite ? 1 : 0) << '\n';
}

bool runRealQualification (juce::AudioPluginFormatManager& plugins,
                           juce::AudioFormatManager& formats,
                           const juce::File& outputDir, const juce::File& sqamDir,
                           const juce::String& strePath, const juce::String& echoPath,
                           const juce::String& graPath, const juce::String& satPath)
{
    struct Material { const char* id; const char* file; };
    const Material materials[] {
        { "speech-female", "49.flac" }, { "side-drum", "28.flac" },
        { "orchestra", "65.flac" }, { "pop", "69.flac" }
    };
    struct StreConfig { const char* id; int engine; double ratio; };
    const StreConfig streConfigs[] {
        { "stretch-0.5x", 0, 0.5 }, { "stretch-2x", 0, 2.0 },
        { "grain-0.5x", 1, 0.5 }, { "grain-2x", 1, 2.0 }
    };

    bool ok = true;
    const auto rawDir = outputDir.getChildFile ("raw");
    rawDir.createDirectory();
    for (const auto& material : materials)
    {
        const auto source = readAudio (formats, sqamDir.getChildFile (material.file), 12.0);
        if (source.sampleRate <= 0.0) { ok = false; continue; }
        writeWav (rawDir.getChildFile (juce::String (material.id) + "__source.wav"), source);
        printRenderMetric ("REAL_RENDER", material.id, "source", source);
        for (const auto& config : streConfigs)
        {
            juce::String name;
            auto plugin = loadPlugin (plugins, strePath, source.sampleRate, kBlockSize, name);
            if (plugin == nullptr) { ok = false; continue; }
            plugin->prepareToPlay (source.sampleRate, kBlockSize);
            ok = configureStre (*plugin, config.engine, config.ratio, 70.0f) && ok;
            plugin->releaseResources();
            const auto output = render (*plugin, source, 1.0);
            const auto file = rawDir.getChildFile (juce::String (material.id) + "__" + config.id + ".wav");
            writeWav (file, output);
            printRenderMetric ("REAL_RENDER", material.id, config.id, output);
        }

        struct OtherConfig { const char* id; const juce::String* path; int kind; int a; int b; };
        const OtherConfig others[] {
            { "echo-clean", &echoPath, 0, 0, 0 }, { "echo-sat1", &echoPath, 0, 2, 0 },
            { "gra-pitch7", &graPath, 1, 7, 0 }, { "gra-pitch12-jitter35", &graPath, 1, 12, 35 },
            { "sat-tape-x1", &satPath, 2, 1, 0 }, { "sat-tape-x4", &satPath, 2, 1, 2 },
            { "sat-clipper-x1", &satPath, 2, 6, 0 }, { "sat-clipper-x4", &satPath, 2, 6, 2 }
        };
        for (const auto& config : others)
        {
            juce::String name;
            auto plugin = loadPlugin (plugins, *config.path, source.sampleRate, kBlockSize, name);
            if (plugin == nullptr) { ok = false; continue; }
            bool configured = config.kind == 0 ? configureEcho (*plugin, config.a)
                              : config.kind == 1 ? configureGra (*plugin, (float) config.a, (float) config.b)
                                                 : configureSat (*plugin, config.a, config.b);
            ok = configured && ok;
            const auto output = render (*plugin, source, config.kind == 0 ? 2.0 : 1.0);
            writeWav (rawDir.getChildFile (juce::String (material.id) + "__" + config.id + ".wav"), output);
            printRenderMetric ("REAL_RENDER", material.id, config.id, output);
        }
    }
    return ok;
}

bool runBq (juce::AudioPluginFormatManager& plugins, juce::AudioFormatManager& formats,
            const juce::File& outputDir, const juce::File& ebuDir,
            const std::vector<juce::String>& pluginPaths)
{
    struct EbuCase { int number; double expectedDbtp; };
    const EbuCase cases[] {
        { 15, -6.0 }, { 16, -6.0 }, { 17, -6.0 }, { 18, -6.0 }, { 19, 3.0 },
        { 20, 0.0 }, { 21, 0.0 }, { 22, 0.0 }, { 23, 0.0 }
    };
    bool ok = true;
    outputDir.createDirectory();
    for (const auto& test : cases)
    {
        const auto filename = juce::String ("seq-3341-") + juce::String (test.number) + "-24bit.wav.wav";
        const auto source = readAudio (formats, ebuDir.getChildFile (filename));
        if (source.sampleRate <= 0.0) { ok = false; continue; }
        const double inputDbtp = toDb (independentTruePeak (source.samples));
        const double inputError = inputDbtp - test.expectedDbtp;
        const bool inputPass = inputError >= -0.4 && inputError <= 0.2;
        std::cout << "BQ_EBU_INPUT case=" << test.number << " measured_dbtp=" << inputDbtp
                  << " expected_dbtp=" << test.expectedDbtp << " error_db=" << inputError
                  << " pass=" << (inputPass ? 1 : 0) << '\n';
        ok = inputPass && ok;

        for (const auto& path : pluginPaths)
        {
            juce::String name;
            auto plugin = loadPlugin (plugins, path, source.sampleRate, kBlockSize, name);
            if (plugin == nullptr) { ok = false; continue; }
            ok = configureLimiterOnly (*plugin, "TRUE PEAK (GLOBAL)") && ok;
            const auto output = render (*plugin, source, 0.1);
            const auto stats = analyse (output.samples);
            const double outputDbtp = toDb (independentTruePeak (output.samples));
            const bool ceilingPass = stats.finite && outputDbtp <= -0.80;
            const bool transparentPass = test.expectedDbtp > -1.0 || std::abs (outputDbtp - inputDbtp) <= 0.15;
            std::cout << "BQ_EBU_LIMITER plugin=" << name << " case=" << test.number
                      << " input_dbtp=" << inputDbtp << " output_dbtp=" << outputDbtp
                      << " latency=" << plugin->getLatencySamples()
                      << " finite=" << (stats.finite ? 1 : 0)
                      << " ceiling_pass=" << (ceilingPass ? 1 : 0)
                      << " transparent_pass=" << (transparentPass ? 1 : 0) << '\n';
            ok = ceilingPass && transparentPass && ok;
            if (test.number == 19)
                writeWav (outputDir.getChildFile (name + "__ebu19-truepeak.wav"), output);
        }
    }
    return ok;
}

struct CpuStats
{
    double p50 = 0.0, p95 = 0.0, p99 = 0.0, maximum = 0.0;
    int misses = 0;
};

CpuStats benchmark (juce::AudioProcessor& plugin, double sampleRate, int blockSize)
{
    plugin.prepareToPlay (sampleRate, blockSize);
    juce::AudioBuffer<float> block (kChannels, blockSize);
    juce::MidiBuffer midi;
    double phase = 0.0;
    const double increment = juce::MathConstants<double>::twoPi * 997.0 / sampleRate;
    auto fill = [&]()
    {
        for (int sample = 0; sample < blockSize; ++sample)
        {
            const float value = 0.35f * (float) std::sin (phase);
            phase += increment;
            for (int channel = 0; channel < kChannels; ++channel)
                block.setSample (channel, sample, value);
        }
    };
    for (int warmup = 0; warmup < 256; ++warmup) { fill(); plugin.processBlock (block, midi); }
    std::vector<double> timings;
    timings.reserve (2048);
    const double deadline = 1.0e6 * (double) blockSize / sampleRate;
    CpuStats stats;
    for (int iteration = 0; iteration < 2048; ++iteration)
    {
        fill();
        const auto start = std::chrono::steady_clock::now();
        plugin.processBlock (block, midi);
        const auto end = std::chrono::steady_clock::now();
        const double us = std::chrono::duration<double, std::micro> (end - start).count();
        timings.push_back (us);
        stats.maximum = juce::jmax (stats.maximum, us);
        if (us > deadline) ++stats.misses;
    }
    plugin.releaseResources();
    std::sort (timings.begin(), timings.end());
    auto percentile = [&] (double p)
    {
        return timings[(size_t) juce::jlimit (0, (int) timings.size() - 1,
            (int) std::floor (p * (double) (timings.size() - 1)))];
    };
    stats.p50 = percentile (0.50); stats.p95 = percentile (0.95); stats.p99 = percentile (0.99);
    return stats;
}

bool runC2q (juce::AudioPluginFormatManager& plugins, juce::AudioFormatManager& formats,
             const juce::File& outputDir, const juce::File& sqamDir,
             const juce::String& echoPath, const juce::String& graPath,
             const juce::String& satPath)
{
    juce::ignoreUnused (formats, sqamDir);
    bool ok = true;
    const auto toneDir = outputDir.getChildFile ("tones");
    toneDir.createDirectory();
    const auto lowTone = makeSine (48000.0, 997.0, 3.0, 0.22f);
    const auto highTone = makeSine (48000.0, 10000.0, 3.0, 0.22f);

    for (int model = 0; model < 4; ++model)
        for (const auto& tone : { std::pair<const char*, const AudioData*> { "997", &lowTone },
                                  { "10k", &highTone } })
        {
            juce::String name;
            auto plugin = loadPlugin (plugins, echoPath, 48000.0, kBlockSize, name);
            if (plugin == nullptr) { ok = false; continue; }
            ok = configureEcho (*plugin, model) && ok;
            const auto output = render (*plugin, *tone.second, 0.5);
            writeWav (toneDir.getChildFile ("echo-model" + juce::String (model)
                + "-" + tone.first + ".wav"), output);
            printRenderMetric ("C2Q_TONE", "echo", "model" + juce::String (model)
                + "-" + tone.first, output);
        }

    for (const int pitch : { 0, 12, 24 })
    {
        juce::String name;
        auto plugin = loadPlugin (plugins, graPath, 48000.0, kBlockSize, name);
        if (plugin == nullptr) { ok = false; continue; }
        ok = configureGra (*plugin, (float) pitch, pitch == 24 ? 35.0f : 0.0f) && ok;
        const auto output = render (*plugin, lowTone, 1.0);
        writeWav (toneDir.getChildFile ("gra-pitch" + juce::String (pitch) + "-997.wav"), output);
        printRenderMetric ("C2Q_TONE", "gra", "pitch" + juce::String (pitch), output);
    }

    const int satModels[] { 1, 2, 3, 4, 5, 6, 8 };
    const int oversamplingValues[] { 0, 2, 3, 4 };
    for (const int model : satModels)
        for (const int oversampling : oversamplingValues)
            for (const auto& tone : { std::pair<const char*, const AudioData*> { "997", &lowTone },
                                      { "10k", &highTone } })
            {
                juce::String name;
                auto plugin = loadPlugin (plugins, satPath, 48000.0, kBlockSize, name);
                if (plugin == nullptr) { ok = false; continue; }
                ok = configureSat (*plugin, model, oversampling) && ok;
                const auto output = render (*plugin, *tone.second, 0.2);
                const auto config = "model" + juce::String (model) + "-os" + juce::String (oversampling)
                    + "-" + tone.first;
                writeWav (toneDir.getChildFile ("sat-" + config + ".wav"), output);
                printRenderMetric ("C2Q_TONE", "sat", config, output);
            }

    for (const double sampleRate : { 48000.0, 96000.0, 192000.0 })
        for (const int blockSize : { 64, 256 })
        {
            for (int model = 0; model < 4; ++model)
            {
                juce::String name;
                auto plugin = loadPlugin (plugins, echoPath, sampleRate, blockSize, name);
                if (plugin == nullptr) { ok = false; continue; }
                ok = configureEcho (*plugin, model) && ok;
                const auto cpu = benchmark (*plugin, sampleRate, blockSize);
                std::cout << "C2Q_CPU plugin=echo config=model" << model
                          << " sr=" << (int) sampleRate << " block=" << blockSize
                          << " p50_us=" << cpu.p50 << " p95_us=" << cpu.p95
                          << " p99_us=" << cpu.p99 << " max_us=" << cpu.maximum
                          << " misses=" << cpu.misses << "/2048\n";
            }
            for (const auto& config : { std::pair<int, int> { 0, 0 }, { 12, 0 }, { 24, 35 } })
            {
                juce::String name;
                auto plugin = loadPlugin (plugins, graPath, sampleRate, blockSize, name);
                if (plugin == nullptr) { ok = false; continue; }
                ok = configureGra (*plugin, (float) config.first, (float) config.second) && ok;
                const auto cpu = benchmark (*plugin, sampleRate, blockSize);
                std::cout << "C2Q_CPU plugin=gra config=pitch" << config.first
                          << "-jitter" << config.second << " sr=" << (int) sampleRate
                          << " block=" << blockSize << " p50_us=" << cpu.p50
                          << " p95_us=" << cpu.p95 << " p99_us=" << cpu.p99
                          << " max_us=" << cpu.maximum << " misses=" << cpu.misses << "/2048\n";
            }
            for (const int model : satModels)
                for (const int oversampling : oversamplingValues)
                {
                    juce::String name;
                    auto plugin = loadPlugin (plugins, satPath, sampleRate, blockSize, name);
                    if (plugin == nullptr) { ok = false; continue; }
                    ok = configureSat (*plugin, model, oversampling) && ok;
                    const auto cpu = benchmark (*plugin, sampleRate, blockSize);
                    std::cout << "C2Q_CPU plugin=sat config=model" << model << "-os" << oversampling
                              << " sr=" << (int) sampleRate << " block=" << blockSize
                              << " p50_us=" << cpu.p50 << " p95_us=" << cpu.p95
                              << " p99_us=" << cpu.p99 << " max_us=" << cpu.maximum
                              << " misses=" << cpu.misses << "/2048\n";
                }
        }
    return ok;
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI initialiser;
    std::cout << std::setprecision (9) << std::unitbuf;
    juce::AudioPluginFormatManager plugins;
    plugins.addDefaultFormats();
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();

    const auto argument = [&] (int index) { return juce::String::fromUTF8 (argv[index]); };
    if (argc == 8 && argument (1) == "--real")
    {
        const bool ok = runRealQualification (plugins, formats, juce::File (argument (2)),
            juce::File (argument (3)), argument (4), argument (5), argument (6), argument (7));
        std::cout << (ok ? "PASS" : "FAIL") << ": DQ2.5/C2Q real material renders\n";
        return ok ? 0 : 1;
    }
    if (argc == 11 && argument (1) == "--bq")
    {
        std::vector<juce::String> paths;
        for (int index = 4; index < argc; ++index) paths.push_back (argument (index));
        const bool ok = runBq (plugins, formats, juce::File (argument (2)),
                               juce::File (argument (3)), paths);
        std::cout << (ok ? "PASS" : "FAIL") << ": BQ official true-peak qualification\n";
        return ok ? 0 : 1;
    }
    if (argc == 7 && argument (1) == "--c2q")
    {
        const bool ok = runC2q (plugins, formats, juce::File (argument (2)),
            juce::File (argument (3)), argument (4), argument (5), argument (6));
        std::cout << (ok ? "PASS" : "FAIL") << ": C2Q qualification\n";
        return ok ? 0 : 1;
    }

    std::cerr << "Usage:\n"
              << "  --real <out> <sqam-dir> <stre> <echo> <gra> <sat>\n"
              << "  --bq <out> <ebu-dir> <cab> <disp> <echo> <freq> <gra> <sat> <stre>\n"
              << "  --c2q <out> <sqam-dir> <echo> <gra> <sat>\n";
    return 2;
}
