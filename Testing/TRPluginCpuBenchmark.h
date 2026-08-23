#pragma once

#include <JuceHeader.h>

#include <chrono>
#include <cmath>
#include <array>
#include <cstdint>
#include <ostream>
#include <memory>
#include <string>

namespace TR::Testing
{
template <typename Processor>
double benchmarkPluginRealtimePercent (Processor& processor, double sampleRate,
                                       int blockSize, int blockCount = 4000,
                                       std::uint64_t* outputHash = nullptr,
                                       void (*afterPrepare) (Processor&) = nullptr)
{
    processor.prepareToPlay (sampleRate, blockSize);
    if (afterPrepare != nullptr) afterPrepare (processor);
    juce::AudioBuffer<float> audio (juce::jmax (2, processor.getTotalNumInputChannels()),
                                    blockSize);
    juce::MidiBuffer midi;
    for (int channel = 0; channel < audio.getNumChannels(); ++channel)
        for (int sample = 0; sample < blockSize; ++sample)
            audio.setSample (channel, sample,
                             0.1f * std::sin (0.013f * static_cast<float> (sample)
                                              + 0.17f * static_cast<float> (channel)));

    for (int block = 0; block < 16; ++block)
        processor.processBlock (audio, midi);

    const auto start = std::chrono::steady_clock::now();
    for (int block = 0; block < blockCount; ++block)
    {
        processor.processBlock (audio, midi);
        for (int channel = 0; channel < audio.getNumChannels(); ++channel)
            for (int sample = 0; sample < blockSize; ++sample)
                if (! std::isfinite (audio.getSample (channel, sample)))
                    return 1000000.0;
    }
    const auto elapsed = std::chrono::duration<double> (
        std::chrono::steady_clock::now() - start).count();
    if (outputHash != nullptr)
    {
        auto hash = std::uint64_t { 1469598103934665603ull };
        for (int channel = 0; channel < audio.getNumChannels(); ++channel)
        {
            const auto* bytes = reinterpret_cast<const std::uint8_t*> (
                audio.getReadPointer (channel));
            const auto byteCount = static_cast<std::size_t> (blockSize) * sizeof (float);
            for (std::size_t index = 0; index < byteCount; ++index)
            {
                hash ^= bytes[index];
                hash *= 1099511628211ull;
            }
        }
        *outputHash = hash;
    }
    const auto audioSeconds = static_cast<double> (blockCount * blockSize) / sampleRate;
    return audioSeconds > 0.0 ? (elapsed / audioSeconds) * 100.0 : 1000000.0;
}

template <typename Processor>
bool writePluginCpuMatrixFromState (std::ostream& output, const char* product,
                                    const Processor& prototype,
                                    const juce::MemoryBlock& state,
                                    void (*afterPrepare) (Processor&) = nullptr)
{
    struct Point { double sampleRate; int blockSize; };
    constexpr std::array<Point, 9> points {{
        { 48000.0, 64 }, { 48000.0, 257 }, { 48000.0, 2048 },
        { 96000.0, 64 }, { 96000.0, 257 }, { 96000.0, 2048 },
        { 192000.0, 64 }, { 192000.0, 257 }, { 192000.0, 2048 }
    }};

    output << product << " cpu_matrix";
    for (const auto point : points)
    {
        auto processor = std::make_unique<Processor>();
        const auto layout = prototype.getBusesLayout();
        if (! processor->isBusesLayoutSupported (layout)
            || ! processor->setBusesLayout (layout))
            return false;
        processor->setStateInformation (state.getData(), static_cast<int> (state.getSize()));
        const auto blocks = juce::jmax (
            64, static_cast<int> (std::ceil (2.0 * point.sampleRate
                                             / point.blockSize)));
        std::uint64_t hash = 0;
        const auto cpu = benchmarkPluginRealtimePercent (
            *processor, point.sampleRate, point.blockSize, blocks, &hash, afterPrepare);
        output << " rt_percent_" << static_cast<int> (point.sampleRate)
               << "_b" << point.blockSize << '=' << cpu
               << " hash_" << static_cast<int> (point.sampleRate)
               << "_b" << point.blockSize << '=' << std::hex << hash << std::dec;
    }
    output << '\n';
    return true;
}

template <typename Processor>
bool writePluginCpuComparison (std::ostream& output, const char* product,
                               Processor& processor,
                               void (*afterPrepare) (Processor&) = nullptr)
{
    const auto fullState = processor.modulationState();
    juce::MemoryBlock fullPluginState;
    processor.getStateInformation (fullPluginState);
    auto idleState = fullState;
    idleState.routes.clear();
    if (! processor.setModulationState (idleState)) return false;
    juce::MemoryBlock idlePluginState;
    processor.getStateInformation (idlePluginState);
    if (! writePluginCpuMatrixFromState (
            output, (std::string (product) + "_IDLE").c_str(), processor,
            idlePluginState, afterPrepare))
        return false;
    if (! processor.setModulationState (fullState)) return false;
    if (! writePluginCpuMatrixFromState (
        output, (std::string (product) + "_FULL").c_str(), processor,
        fullPluginState, afterPrepare))
        return false;

    struct Point { double sampleRate; int blockSize; };
    constexpr std::array<Point, 9> points {{
        { 48000.0, 64 }, { 48000.0, 257 }, { 48000.0, 2048 },
        { 96000.0, 64 }, { 96000.0, 257 }, { 96000.0, 2048 },
        { 192000.0, 64 }, { 192000.0, 257 }, { 192000.0, 2048 }
    }};
    const auto latencyFor = [&] (const juce::MemoryBlock& state,
                                  const Point point)
    {
        auto candidate = std::make_unique<Processor>();
        const auto layout = processor.getBusesLayout();
        if (! candidate->isBusesLayoutSupported (layout)
            || ! candidate->setBusesLayout (layout))
            return -1;
        candidate->setStateInformation (state.getData(), static_cast<int> (state.getSize()));
        candidate->prepareToPlay (point.sampleRate, point.blockSize);
        if (afterPrepare != nullptr) afterPrepare (*candidate);
        juce::AudioBuffer<float> audio (
            juce::jmax (2, candidate->getTotalNumInputChannels()), point.blockSize);
        audio.clear();
        juce::MidiBuffer midi;
        candidate->processBlock (audio, midi);
        return candidate->getLatencySamples();
    };

    output << product << "_PDC latency_matrix";
    for (const auto point : points)
    {
        const auto idleLatency = latencyFor (idlePluginState, point);
        const auto fullLatency = latencyFor (fullPluginState, point);
        output << " idle_" << static_cast<int> (point.sampleRate)
               << "_b" << point.blockSize << '=' << idleLatency
               << " full_" << static_cast<int> (point.sampleRate)
               << "_b" << point.blockSize << '=' << fullLatency;
        if (idleLatency < 0 || idleLatency != fullLatency) return false;
    }
    output << '\n';
    return true;
}
}
