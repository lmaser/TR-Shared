#include "../TRFastLimiter.h"
#include "../TRLookaheadLimiter.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

namespace
{
bool check (bool condition, const std::string& message)
{
    if (! condition)
        std::cerr << "FAIL: " << message << '\n';
    return condition;
}

bool latencyProbe()
{
    TR::DSP::LookaheadLimiter limiter;
    limiter.prepare (48000.0, 1.0f, 100.0f);
    const int latency = limiter.getLatencySamples();
    bool ok = check (latency == 48, "1 ms latency at 48 kHz");
    int firstNonZero = -1;
    for (int i = 0; i < latency + 8; ++i)
    {
        float left = i == 0 ? 0.5f : 0.0f;
        float right = 0.0f;
        limiter.processStereo (left, right, 1.0f);
        if (firstNonZero < 0 && left != 0.0f)
            firstNonZero = i;
    }
    return check (firstNonZero == latency, "impulse appears at reported latency") && ok;
}

bool ceilingAndLinkProbe (double sampleRate)
{
    TR::DSP::LookaheadLimiter limiter;
    limiter.prepare (sampleRate, 1.0f, 100.0f);
    uint32_t state = 0x91e10da5u;
    float maxPeak = 0.0f;
    float maxLinkError = 0.0f;
    constexpr float ceiling = 0.891250938f; // -1 dBFS

    for (int i = 0; i < static_cast<int> (sampleRate * 2.0); ++i)
    {
        state = state * 1664525u + 1013904223u;
        const float unit = static_cast<float> ((state >> 8) & 0x00ffffffu) / 8388608.0f - 1.0f;
        const float drive = (i % 997 == 0) ? 251.18864315f : 4.0f;
        float left = unit * drive;
        float right = left * 0.25f;
        limiter.processStereo (left, right, ceiling);
        maxPeak = std::max (maxPeak, std::max (std::abs (left), std::abs (right)));
        if (std::abs (left) > 1.0e-20f)
            maxLinkError = std::max (maxLinkError, std::abs (right / left - 0.25f));
    }

    bool ok = check (maxPeak <= ceiling * 1.000001f, "sample-peak ceiling at " + std::to_string (sampleRate));
    ok = check (maxLinkError < 1.0e-6f, "stereo image is linked") && ok;
    ok = check (limiter.getSafetyClampCount() == 0,
                "scheduled lookahead handles +48 dB peaks without safety clamp") && ok;
    return ok;
}

bool transientSmoothnessProbe()
{
    constexpr double sampleRate = 48000.0;
    constexpr int total = 24000;
    constexpr int transient = 12000;
    TR::DSP::FastLimiter fast;
    TR::DSP::LookaheadLimiter clean;
    fast.prepare (sampleRate);
    clean.prepare (sampleRate, 1.0f, 100.0f);

    const int latency = clean.getLatencySamples();
    std::vector<float> background (total, 0.0f);
    std::vector<float> fastOutput (total, 0.0f);
    std::vector<float> cleanOutputAligned (total, 0.0f);
    for (int i = 0; i < total; ++i)
    {
        background[i] = 0.1f * std::sin (6.283185307179586f * 997.0f * static_cast<float> (i) / 48000.0f);
        float fastLeft = background[i] + (i == transient ? 15.8489319f : 0.0f);
        float fastRight = fastLeft;
        float cleanLeft = fastLeft;
        float cleanRight = fastRight;
        fast.processStereo (fastLeft, fastRight, 1.0f);
        clean.processStereo (cleanLeft, cleanRight, 1.0f);
		fastOutput[i] = fastLeft;
		if (i >= latency)
			cleanOutputAligned[i - latency] = cleanLeft;
    }

    const float fastGainBefore = fastOutput[transient - 1] / background[transient - 1];
    const float fastGainAfter = fastOutput[transient + 1] / background[transient + 1];
    const float cleanGainBefore = cleanOutputAligned[transient - 1] / background[transient - 1];
    const float cleanGainAfter = cleanOutputAligned[transient + 1] / background[transient + 1];
    const float fastGainJump = std::abs (fastGainAfter - fastGainBefore);
    const float cleanGainJump = std::abs (cleanGainAfter - cleanGainBefore);

    std::cout << "METRIC fast_gain_jump_around_transient=" << fastGainJump << '\n';
    std::cout << "METRIC clean_gain_jump_around_transient=" << cleanGainJump << '\n';
    return check (cleanGainJump < fastGainJump * 0.1f,
                  "lookahead reduces the gain discontinuity around a transient");
}

bool sustainedRecoveryProbe()
{
    constexpr double sampleRate = 48000.0;
    TR::DSP::LookaheadLimiter limiter;
    limiter.prepare (sampleRate, 1.0f, 100.0f);

    float maximumOutput = 0.0f;
    for (int i = 0; i < static_cast<int> (sampleRate * 0.75); ++i)
    {
        const float input = i == 1000 ? 100.0f : (i > 1000 ? 2.0f : 0.0f);
        float left = input;
        float right = input;
        limiter.processStereo (left, right, 1.0f);
        maximumOutput = std::max (maximumOutput, std::abs (left));
    }

    std::cout << "METRIC clean_gain_after_sustained_signal=" << limiter.getCurrentGain() << '\n';
    bool ok = check (limiter.getCurrentGain() > 0.45f,
                     "gain recovers after a transient while signal remains above threshold");
    ok = check (maximumOutput <= 1.000001f, "recovery remains below the sample ceiling") && ok;
    ok = check (limiter.getSafetyClampCount() == 0, "recovery needs no safety clamps") && ok;
    return ok;
}
} // namespace

int main()
{
    bool ok = latencyProbe();
    for (double sampleRate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        ok = ceilingAndLinkProbe (sampleRate) && ok;
    ok = transientSmoothnessProbe() && ok;
    ok = sustainedRecoveryProbe() && ok;
    if (! ok)
        return 1;

    std::cout << "PASS: Clean lookahead latency, ceiling, stereo linking and transient probes\n";
    return 0;
}
