#pragma once

#include <JuceHeader.h>

#include <cmath>

namespace TR::Modulation::Runtime
{
struct DualSineSmoothRandomState
{
    float driftPhaseA = 0.0f;
    float driftPhaseB = 0.0f;
    float driftRateHzA = 0.0f;
    float driftRateHzB = 0.0f;
    float shCurr = 0.0f;
    float shNext = 0.0f;
    float shPhase = 0.0f;
    juce::Random rng;

    void reset(juce::int64 seed, float rateA, float rateB) noexcept
    {
        rng = juce::Random(seed);
        driftPhaseA = rng.nextFloat();
        driftPhaseB = rng.nextFloat();
        driftRateHzA = rateA * (0.85f + rng.nextFloat() * 0.30f);
        driftRateHzB = rateB * (0.85f + rng.nextFloat() * 0.30f);
        shCurr = rng.nextFloat() * 2.0f - 1.0f;
        shNext = rng.nextFloat() * 2.0f - 1.0f;
        shPhase = rng.nextFloat();
    }

    float advance(float sampleRate, float slowRateAHz, float slowRateBHz,
                  float fastRateHz, float fastBlend,
                  float maximumFastRateHz, float maximumBlend) noexcept
    {
        constexpr float twoPi = juce::MathConstants<float>::twoPi;
        const auto sr = juce::jmax(1.0f, sampleRate);
        const auto wrapPhase = [](float phase) noexcept
        {
            return phase >= 1.0f ? phase - std::floor(phase) : phase;
        };
        const auto smootherStep = [](float value) noexcept
        {
            const auto t = juce::jlimit(0.0f, 1.0f, value);
            return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
        };

        driftPhaseA = wrapPhase(driftPhaseA + slowRateAHz / sr);
        driftPhaseB = wrapPhase(driftPhaseB + slowRateBHz / sr);
        const auto slow = std::sin(driftPhaseA * twoPi) * 0.68f
                        + std::sin(driftPhaseB * twoPi) * 0.32f;

        const auto safeFastRateHz = juce::jlimit(
            0.1f, juce::jmax(0.1f, maximumFastRateHz), fastRateHz);
        shPhase += safeFastRateHz / sr;
        if (shPhase >= 1.0f)
        {
            shPhase -= std::floor(shPhase);
            shCurr = shNext;
            shNext = rng.nextFloat() * 2.0f - 1.0f;
        }

        const auto random = shCurr + (shNext - shCurr) * smootherStep(shPhase);
        const auto blend = juce::jlimit(
            0.0f, juce::jmax(0.0f, maximumBlend), fastBlend);
        return juce::jlimit(-1.0f, 1.0f, slow * (1.0f - blend) + random * blend);
    }
};
}
