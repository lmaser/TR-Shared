#pragma once

#include <JuceHeader.h>
#include <juce_cryptography/juce_cryptography.h>

#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace TR::Modulation::Tests
{
struct NativeBaselinePartition
{
    const char* name;
    std::vector<int> sizes;
};

inline const std::array<double, 5>& nativeBaselineSampleRates()
{
    static const std::array<double, 5> rates { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 };
    return rates;
}

inline const std::array<const char*, 10>& nativeBaselineStimuli()
{
    static const std::array<const char*, 10> names {
        "silence", "step", "impulse", "early-burst", "late-burst",
        "sine", "sweep", "white-noise", "pink-noise", "stereo-asymmetric"
    };
    return names;
}

inline const std::array<NativeBaselinePartition, 7>& nativeBaselinePartitions()
{
    static const std::array<NativeBaselinePartition, 7> partitions {{
        { "1", { 1 } }, { "16", { 16 } }, { "64", { 64 } },
        { "256", { 256 } }, { "512", { 512 } }, { "1024", { 1024 } },
        { "irregular", { 1, 17, 63, 5, 256, 31, 1024, 7, 511, 129 } }
    }};
    return partitions;
}

inline float deterministicNoise(std::uint32_t& state) noexcept
{
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return static_cast<float>(state) * (2.0f / 4294967295.0f) - 1.0f;
}

inline std::array<std::vector<float>, 2> makeNativeBaselineStimulus(
    int stimulusIndex, double sampleRate, int sampleCount)
{
    std::array<std::vector<float>, 2> result {
        std::vector<float>(static_cast<std::size_t>(sampleCount)),
        std::vector<float>(static_cast<std::size_t>(sampleCount))
    };
    std::uint32_t whiteState = 0x51de1234u + static_cast<std::uint32_t>(stimulusIndex);
    std::array<float, 2> pink {};
    constexpr double twoPi = juce::MathConstants<double>::twoPi;
    for (int sample = 0; sample < sampleCount; ++sample)
    {
        const auto time = static_cast<double>(sample) / sampleRate;
        for (int channel = 0; channel < 2; ++channel)
        {
            float value = 0.0f;
            switch (stimulusIndex)
            {
                case 1: value = time >= 0.020 ? 0.5f : 0.0f; break;
                case 2: value = sample == static_cast<int>(0.020 * sampleRate) ? 0.8f : 0.0f; break;
                case 3: value = time >= 0.005 && time < 0.012 ? 0.65f : 0.0f; break;
                case 4: value = time >= 0.075 && time < 0.085 ? 0.65f : 0.0f; break;
                case 5:
                    value = 0.5f * static_cast<float>(std::sin(twoPi * 997.0 * time
                        + channel * 0.37));
                    break;
                case 6:
                {
                    const auto duration = static_cast<double>(sampleCount) / sampleRate;
                    const auto sweepRate = std::log(18000.0 / 40.0) / duration;
                    const auto phase = twoPi * 40.0 * (std::exp(sweepRate * time) - 1.0) / sweepRate;
                    value = 0.45f * static_cast<float>(std::sin(phase + channel * 0.19));
                    break;
                }
                case 7: value = 0.4f * deterministicNoise(whiteState); break;
                case 8:
                {
                    const auto white = deterministicNoise(whiteState);
                    pink[static_cast<std::size_t>(channel)] = 0.985f * pink[static_cast<std::size_t>(channel)]
                        + 0.15f * white;
                    value = 0.22f * pink[static_cast<std::size_t>(channel)];
                    break;
                }
                case 9:
                    value = channel == 0
                        ? 0.55f * static_cast<float>(std::sin(twoPi * 113.0 * time))
                        : ((time >= 0.035 && time < 0.050)
                            ? 0.3f * static_cast<float>(std::sin(twoPi * 4103.0 * time)) : 0.0f);
                    break;
                default: break;
            }
            result[static_cast<std::size_t>(channel)][static_cast<std::size_t>(sample)] = value;
        }
    }
    return result;
}

inline bool setNativeBaselineParameter(juce::AudioProcessorValueTreeState& state,
                                       juce::StringRef id, float nativeValue)
{
    auto* parameter = dynamic_cast<juce::RangedAudioParameter*>(state.getParameter(id));
    if (parameter == nullptr) return false;
    parameter->setValueNotifyingHost(parameter->convertTo0to1(nativeValue));
    return true;
}

inline bool writeNativeBaselineWav(const juce::File& file, double sampleRate,
                                   const juce::AudioBuffer<float>& audio)
{
    if (file.existsAsFile() && !file.deleteFile()) return false;
    auto stream = file.createOutputStream();
    if (stream == nullptr) return false;
    juce::WavAudioFormat format;
    std::unique_ptr<juce::AudioFormatWriter> writer(format.createWriterFor(
        stream.release(), sampleRate, 2, 24, {}, 0));
    return writer != nullptr && writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples());
}

template <typename Processor, typename StateAccessor, typename Configure, typename Extract>
bool exportNativeSidechainBaseline(const juce::File& root, juce::String product,
                                   juce::String columns, int valueCount,
                                   StateAccessor&& stateAccessor, Configure&& configure,
                                   Extract&& extract)
{
    auto directory = root.getChildFile(product);
    if (!directory.createDirectory()) return false;
    auto manifestFile = directory.getChildFile("manifest.csv");
    if (manifestFile.existsAsFile() && !manifestFile.deleteFile()) return false;
    auto manifest = manifestFile.createOutputStream();
    if (manifest == nullptr) return false;
    manifest->writeText("stimulus,sample_rate,partition,samples,columns,trace_file,sha256,max_delta_vs_block1,realtime_x,wav_file\n",
                        false, false, nullptr);

    constexpr double durationSeconds = 0.12;
    for (const auto sampleRate : nativeBaselineSampleRates())
    {
        const auto totalSamples = static_cast<int>(std::ceil(durationSeconds * sampleRate));
        for (int stimulusIndex = 0; stimulusIndex < static_cast<int>(nativeBaselineStimuli().size()); ++stimulusIndex)
        {
            const auto stimulus = makeNativeBaselineStimulus(stimulusIndex, sampleRate, totalSamples);
            std::vector<float> reference;
            for (const auto& partition : nativeBaselinePartitions())
            {
                auto processor = std::make_unique<Processor>();
                juce::AudioProcessor::BusesLayout layout;
                layout.inputBuses.add(juce::AudioChannelSet::stereo());
                layout.inputBuses.add(juce::AudioChannelSet::stereo());
                layout.outputBuses.add(juce::AudioChannelSet::stereo());
                if (!processor->isBusesLayoutSupported(layout) || !processor->setBusesLayout(layout)) return false;
                processor->prepareToPlay(sampleRate, 1024);
                if (!configure(*processor, stateAccessor(*processor))) return false;

                std::vector<float> trace(static_cast<std::size_t>(totalSamples * valueCount));
                const bool captureWav = sampleRate == 48000.0 && juce::String(partition.name) == "256";
                juce::AudioBuffer<float> rendered(2, captureWav ? totalSamples : 1);
                if (captureWav) rendered.clear();
                const auto started = std::chrono::steady_clock::now();
                int offset = 0;
                int partitionIndex = 0;
                while (offset < totalSamples)
                {
                    const auto requested = partition.sizes[static_cast<std::size_t>(
                        partitionIndex++ % static_cast<int>(partition.sizes.size()))];
                    const auto count = juce::jmin(requested, totalSamples - offset);
                    juce::AudioBuffer<float> block(4, count);
                    for (int sample = 0; sample < count; ++sample)
                    {
                        const auto absolute = offset + sample;
                        const auto time = static_cast<double>(absolute) / sampleRate;
                        block.setSample(0, sample, 0.05f * static_cast<float>(std::sin(
                            juce::MathConstants<double>::twoPi * 223.0 * time)));
                        block.setSample(1, sample, 0.05f * static_cast<float>(std::sin(
                            juce::MathConstants<double>::twoPi * 337.0 * time)));
                        block.setSample(2, sample, stimulus[0][static_cast<std::size_t>(absolute)]);
                        block.setSample(3, sample, stimulus[1][static_cast<std::size_t>(absolute)]);
                    }
                    juce::MidiBuffer midi;
                    processor->processBlock(block, midi);
                    for (int sample = 0; sample < count; ++sample)
                        extract(*processor, sample, count,
                                trace.data() + static_cast<std::size_t>((offset + sample) * valueCount));
                    if (captureWav)
                        for (int channel = 0; channel < 2; ++channel)
                            rendered.copyFrom(channel, offset, block, channel, 0, count);
                    offset += count;
                }
                const auto elapsed = std::chrono::duration<double>(
                    std::chrono::steady_clock::now() - started).count();
                processor->releaseResources();

                const auto stem = juce::String(nativeBaselineStimuli()[static_cast<std::size_t>(stimulusIndex)])
                    + "-" + juce::String(static_cast<int>(sampleRate)) + "-b" + partition.name;
                const auto traceFile = directory.getChildFile(stem + ".f32");
                if (traceFile.existsAsFile() && !traceFile.deleteFile()) return false;
                auto output = traceFile.createOutputStream();
                if (output == nullptr
                    || !output->write(trace.data(), trace.size() * sizeof(float))) return false;
                output.reset();

                float maximumDelta = 0.0f;
                if (reference.empty()) reference = trace;
                else
                    for (std::size_t index = 0; index < trace.size(); ++index)
                        maximumDelta = juce::jmax(maximumDelta, std::abs(trace[index] - reference[index]));

                juce::String wavName;
                if (captureWav)
                {
                    const auto wav = directory.getChildFile(stem + ".wav");
                    if (!writeNativeBaselineWav(wav, sampleRate, rendered)) return false;
                    wavName = wav.getFileName();
                }
                const auto realtime = durationSeconds / juce::jmax(1.0e-9, elapsed);
                manifest->writeText(
                    juce::String(nativeBaselineStimuli()[static_cast<std::size_t>(stimulusIndex)]) + ","
                    + juce::String(static_cast<int>(sampleRate)) + "," + partition.name + ","
                    + juce::String(totalSamples) + ",\"" + columns + "\"," + traceFile.getFileName()
                    + ",,"
                    + juce::String(maximumDelta, 9) + "," + juce::String(realtime, 3) + ","
                    + wavName + "\n", false, false, nullptr);
            }
        }
    }
    return true;
}
}
