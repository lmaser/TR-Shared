#pragma once

#include "../Runtime/TRDualSineSmoothRandom.h"

#include <cmath>
#include <stdexcept>

namespace TR::Modulation::Tests
{
inline void assertDualSineSmoothRandomExtraction()
{
    struct Reference
    {
        float driftPhaseA = 0.0f;
        float driftPhaseB = 0.0f;
        float driftRateHzA = 0.0f;
        float driftRateHzB = 0.0f;
        float shCurr = 0.0f;
        float shNext = 0.0f;
        float shPhase = 0.0f;
        juce::Random rng;

        void reset(juce::int64 seed, float rateA, float rateB)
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

        float advance(float sampleRate, float slowA, float slowB,
                      float fastRate, float fastBlend,
                      float maximumFastRate, float maximumBlend)
        {
            auto wrap = [](float phase)
            {
                return phase >= 1.0f ? phase - std::floor(phase) : phase;
            };
            auto smooth = [](float value)
            {
                const auto t = juce::jlimit(0.0f, 1.0f, value);
                return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
            };
            const auto sr = juce::jmax(1.0f, sampleRate);
            driftPhaseA = wrap(driftPhaseA + slowA / sr);
            driftPhaseB = wrap(driftPhaseB + slowB / sr);
            const auto slow = std::sin(driftPhaseA * juce::MathConstants<float>::twoPi) * 0.68f
                            + std::sin(driftPhaseB * juce::MathConstants<float>::twoPi) * 0.32f;
            const auto safeRate = juce::jlimit(
                0.1f, juce::jmax(0.1f, maximumFastRate), fastRate);
            shPhase += safeRate / sr;
            if (shPhase >= 1.0f)
            {
                shPhase -= std::floor(shPhase);
                shCurr = shNext;
                shNext = rng.nextFloat() * 2.0f - 1.0f;
            }
            const auto random = shCurr + (shNext - shCurr) * smooth(shPhase);
            const auto blend = juce::jlimit(
                0.0f, juce::jmax(0.0f, maximumBlend), fastBlend);
            return juce::jlimit(-1.0f, 1.0f,
                slow * (1.0f - blend) + random * blend);
        }
    };

    constexpr float sampleRates[] { 44100.0f, 48000.0f, 96000.0f, 192000.0f };
    for (const auto sampleRate : sampleRates)
    {
        Reference reference;
        Runtime::DualSineSmoothRandomState extracted;
        reference.reset(0x5354524a49543048ll, 0.113f, 0.181f);
        extracted.reset(0x5354524a49543048ll, 0.113f, 0.181f);
        for (int sample = 0; sample < 200000; ++sample)
        {
            const auto section = sample / 25000;
            const auto slowScale = 0.75f + 0.125f * static_cast<float>(section);
            const auto fastRate = 0.1f + 219.9f * static_cast<float>(section) / 7.0f;
            const auto blend = 0.8f * static_cast<float>(section) / 7.0f;
            const auto slowA = reference.driftRateHzA * slowScale;
            const auto slowB = reference.driftRateHzB * slowScale;
            const auto expected = reference.advance(
                sampleRate, slowA, slowB, fastRate, blend, 220.0f, 0.8f);
            const auto actual = extracted.advance(
                sampleRate, extracted.driftRateHzA * slowScale,
                extracted.driftRateHzB * slowScale,
                fastRate, blend, 220.0f, 0.8f);
            if (actual != expected)
                throw std::runtime_error("Dual-sine smooth-random extraction changed output");
        }
        if (extracted.rng.getSeed() != reference.rng.getSeed()
            || extracted.driftPhaseA != reference.driftPhaseA
            || extracted.driftPhaseB != reference.driftPhaseB
            || extracted.shPhase != reference.shPhase
            || extracted.shCurr != reference.shCurr
            || extracted.shNext != reference.shNext)
            throw std::runtime_error("Dual-sine smooth-random extraction changed state");
    }
}
}
