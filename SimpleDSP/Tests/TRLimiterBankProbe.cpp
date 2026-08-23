#include "../TRLimiterBank.h"

#include <algorithm>
#include <cmath>
#include <iostream>

namespace
{
bool check (bool condition, const char* message)
{
    if (! condition)
        std::cerr << "FAIL: " << message << '\n';
    return condition;
}

float runPeak (TR::DSP::LimiterBank& bank, int quality)
{
    bank.setGlobalQuality (2, quality);
    float peak = 0.0f;
    for (int i = 0; i < 48000; ++i)
    {
        float left = (i % 997 == 0) ? 251.18864315f : 0.25f;
        float right = left * 0.5f;
        bank.processGlobalStereo (left, right, 0.891250938f);
        peak = std::max (peak, std::max (std::abs (left), std::abs (right)));
    }
    return peak;
}
} // namespace

int main()
{
    TR::DSP::LimiterBank bank;
    bank.prepare (48000.0);
    bool ok = check (bank.getAdditionalLatencySamples() == 0, "Fast latency is zero");

    bank.setGlobalQuality (2, TR::DSP::LimiterBank::clean);
    ok = check (bank.getAdditionalLatencySamples() == 48, "Clean latency is 48 samples") && ok;
    bank.setGlobalQuality (2, TR::DSP::LimiterBank::truePeak);
    ok = check (bank.getAdditionalLatencySamples() == 79, "True Peak latency is 79 samples") && ok;
    bank.setGlobalQuality (1, TR::DSP::LimiterBank::truePeak);
    ok = check (bank.getAdditionalLatencySamples() == 0, "WET always uses Fast") && ok;

    bank.prepare (48000.0);
    ok = check (runPeak (bank, TR::DSP::LimiterBank::clean) <= 0.8912519f,
                "Clean contains +48 dB sample peaks") && ok;
    bank.prepare (48000.0);
    ok = check (runPeak (bank, TR::DSP::LimiterBank::truePeak) <= 0.8912519f,
                "True Peak contains +48 dB sample peaks") && ok;

    bank.prepare (48000.0);
    bank.setGlobalQuality (2, TR::DSP::LimiterBank::clean);
    float left[64] {};
    float right[64] {};
    left[0] = right[0] = 16.0f;
    bank.processGlobalStereoBuffer (left, right, 64, 1.0f, 0.5f,
        TR::DSP::LimiterBank::ThresholdRamp::exclusiveEndDivision);
    ok = check (bank.getAdditionalLatencySamples() == 48, "Buffer path keeps Clean active") && ok;

    bank.prepare (48000.0);
    TR::DSP::FastLimiter streReference;
    streReference.prepare (48000.0);
    float bankMono[64] {};
    float referenceMono[64] {};
    for (int i = 0; i < 64; ++i)
        bankMono[i] = referenceMono[i] = i % 11 == 0 ? 8.0f : 0.125f;
    float streThreshold = 1.0f;
    const float streThresholdStep = (0.5f - 1.0f) / 63.0f;
    for (int i = 0; i < 64; ++i)
    {
        float silentLane = 0.0f;
        streReference.processStereo (referenceMono[i], silentLane, streThreshold);
        streThreshold += streThresholdStep;
    }
    bank.processGlobalMonoBuffer (bankMono, 64, 1.0f, 0.5f,
        TR::DSP::LimiterBank::ThresholdRamp::inclusiveEnd,
        TR::DSP::LimiterBank::FastMonoMode::zeroLane);
    ok = check (std::equal (std::begin (bankMono), std::end (bankMono), std::begin (referenceMono)),
                "STRE zero-lane Fast path is bit-identical") && ok;

    if (! ok)
        return 1;
    std::cout << "PASS: Limiter bank quality, latency, ceiling and buffer contracts\n";
    return 0;
}
