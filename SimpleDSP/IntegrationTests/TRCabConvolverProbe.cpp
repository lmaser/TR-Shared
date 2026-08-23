#include <JuceHeader.h>
#include "../../../CAB-TR/Source/ThreadedConvolver.h"

#include <atomic>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace
{
juce::AudioBuffer<float> makeImpulseResponse (float polarity, int length)
{
    juce::AudioBuffer<float> ir (2, length);
    ir.clear();
    ir.setSample (0, 0, polarity);
    ir.setSample (1, 0, polarity);
    for (int sample = 1; sample < length; ++sample)
    {
        const float tail = polarity * 0.05f * std::exp (-static_cast<float> (sample) / 700.0f);
        ir.setSample (0, sample, tail);
        ir.setSample (1, sample, tail * 0.97f);
    }
    return ir;
}

void requireFinite (const juce::AudioBuffer<float>& buffer)
{
    for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
        for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
            if (! std::isfinite (buffer.getSample (channel, sample)))
                throw std::runtime_error ("Convolver produced a non-finite sample");
}
} // namespace

int main()
{
    try
    {
        constexpr double sampleRate = 48000.0;
        constexpr int blockSize = 256;
        StereoThreadedConvolver convolver;
        convolver.prepare (sampleRate, blockSize);

        auto positive = makeImpulseResponse (1.0f, 8192);
        auto negative = makeImpulseResponse (-1.0f, 8192);
        convolver.loadIR (positive, sampleRate);

        juce::AudioBuffer<float> block (2, blockSize);
        block.clear();
        convolver.process (block); // Adopt the first pending engine.

        std::atomic<bool> loaderFinished { false };
        std::thread loader ([&]
        {
            for (int iteration = 0; iteration < 12; ++iteration)
                convolver.loadIR ((iteration & 1) == 0 ? negative : positive, sampleRate);
            loaderFinished.store (true, std::memory_order_release);
        });

        for (int iteration = 0; iteration < 180; ++iteration)
        {
            for (int channel = 0; channel < 2; ++channel)
                for (int sample = 0; sample < blockSize; ++sample)
                    block.setSample (channel, sample, std::sin (0.013f * static_cast<float> (sample + iteration * blockSize)));
            convolver.process (block);
            requireFinite (block);
        }
        loader.join();
        if (! loaderFinished.load (std::memory_order_acquire))
            throw std::runtime_error ("Concurrent IR publication did not finish");

        juce::AudioBuffer<float> oversized (2, 70000);
        oversized.clear();
        oversized.setSample (0, 0, 1.0f);
        oversized.setSample (1, 0, 1.0f);
        convolver.process (oversized);
        requireFinite (oversized);

        convolver.reset();
        std::cout << "PASS: CAB pending IR publication, concurrent reload and oversized RT block\n";
        return 0;
    }
    catch (const std::exception& exception)
    {
        std::cerr << "FAIL: " << exception.what() << '\n';
        return 1;
    }
}
