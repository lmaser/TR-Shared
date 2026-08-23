#include "../TRFastLimiter.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

namespace
{
class ReferenceLimiter
{
public:
    static constexpr float floor = 1.0e-12f;

    void prepare (double sampleRate)
    {
        const float sr = static_cast<float> (sampleRate);
        env1_[0] = env1_[1] = floor;
        env2_[0] = env2_[1] = floor;
        att1_ = std::exp (-1.0f / (sr * 0.002f));
        rel1_ = std::exp (-1.0f / (sr * 0.010f));
        rel2_ = std::exp (-1.0f / (sr * 0.100f));
    }

    void stereo (float& left, float& right, float threshold)
    {
        const float peaks[2] { std::abs (left), std::abs (right) };
        for (int ch = 0; ch < 2; ++ch)
        {
            const float peak = peaks[ch];
            if (peak > env1_[ch]) env1_[ch] = att1_ * env1_[ch] + (1.0f - att1_) * peak;
            else                  env1_[ch] = rel1_ * env1_[ch] + (1.0f - rel1_) * peak;
            if (env1_[ch] < floor) env1_[ch] = floor;
        }
        for (int ch = 0; ch < 2; ++ch)
        {
            const float peak = peaks[ch];
            if (peak > env2_[ch]) env2_[ch] = peak;
            else                  env2_[ch] = rel2_ * env2_[ch] + (1.0f - rel2_) * peak;
            if (env2_[ch] < floor) env2_[ch] = floor;
        }
        applyLinkedGain (left, right, threshold);
    }

    void monoAndMirror (float& sample, float threshold)
    {
        const float peak = std::abs (sample);
        if (peak > env1_[0]) env1_[0] = att1_ * env1_[0] + (1.0f - att1_) * peak;
        else                 env1_[0] = rel1_ * env1_[0] + (1.0f - rel1_) * peak;
        if (env1_[0] < floor) env1_[0] = floor;
        if (peak > env2_[0]) env2_[0] = peak;
        else                 env2_[0] = rel2_ * env2_[0] + (1.0f - rel2_) * peak;
        if (env2_[0] < floor) env2_[0] = floor;

        float gain = 1.0f;
        if (env1_[0] > threshold) gain = std::min (gain, threshold / env1_[0]);
        if (env2_[0] > threshold) gain = std::min (gain, threshold / env2_[0]);
        sample *= gain;
        env1_[1] = env1_[0];
        env2_[1] = env2_[0];
    }

    void monoDualLane (float& sample, float threshold)
    {
        const float peak = std::abs (sample);
        for (int ch = 0; ch < 2; ++ch)
        {
            if (peak > env1_[ch]) env1_[ch] = att1_ * env1_[ch] + (1.0f - att1_) * peak;
            else                 env1_[ch] = rel1_ * env1_[ch] + (1.0f - rel1_) * peak;
            if (env1_[ch] < floor) env1_[ch] = floor;
        }
        for (int ch = 0; ch < 2; ++ch)
        {
            if (peak > env2_[ch]) env2_[ch] = peak;
            else                 env2_[ch] = rel2_ * env2_[ch] + (1.0f - rel2_) * peak;
            if (env2_[ch] < floor) env2_[ch] = floor;
        }
        float right = sample;
        applyLinkedGain (sample, right, threshold);
    }

private:
    void applyLinkedGain (float& left, float& right, float threshold)
    {
        float gain = 1.0f;
        const float max1 = std::max (env1_[0], env1_[1]);
        const float max2 = std::max (env2_[0], env2_[1]);
        if (max1 > threshold) gain = std::min (gain, threshold / max1);
        if (max2 > threshold) gain = std::min (gain, threshold / max2);
        left *= gain;
        right *= gain;
    }

    float env1_[2] { floor, floor };
    float env2_[2] { floor, floor };
    float att1_ = 0.0f;
    float rel1_ = 0.0f;
    float rel2_ = 0.0f;
};

uint32_t randomState = 0x6d2b79f5u;

float randomSignal()
{
    randomState = randomState * 1664525u + 1013904223u;
    const float unit = static_cast<float> ((randomState >> 8) & 0x00ffffffu) / 8388608.0f - 1.0f;
    randomState = randomState * 1664525u + 1013904223u;
    const float driveDb = static_cast<float> ((randomState >> 24) % 73u) - 24.0f;
    return unit * std::exp2 (driveDb / 6.0f);
}

bool sameBits (float a, float b)
{
    uint32_t aa = 0, bb = 0;
    std::memcpy (&aa, &a, sizeof (a));
    std::memcpy (&bb, &b, sizeof (b));
    return aa == bb;
}

bool check (bool condition, const std::string& message)
{
    if (! condition)
        std::cerr << "FAIL: " << message << '\n';
    return condition;
}

bool runSampleParity (double sampleRate)
{
    ReferenceLimiter reference;
    TR::DSP::FastLimiter candidate;
    reference.prepare (sampleRate);
    candidate.prepare (sampleRate);

    for (int i = 0; i < 24000; ++i)
    {
        float refL = randomSignal();
        float refR = randomSignal();
        float outL = refL;
        float outR = refR;
        const float threshold = std::exp2 ((-36.0f + static_cast<float> (i % 361) * 0.1f) / 6.0f);
        reference.stereo (refL, refR, threshold);
        candidate.processStereo (outL, outR, threshold);
        if (! sameBits (refL, outL) || ! sameBits (refR, outR))
            return check (false, "stereo sample parity at index " + std::to_string (i));
    }

    for (int i = 0; i < 4096; ++i)
    {
        float ref = randomSignal();
        float out = ref;
        const float threshold = std::exp2 (-12.0f / 6.0f);
        reference.monoAndMirror (ref, threshold);
        candidate.processMonoAndMirror (out, threshold);
        if (! sameBits (ref, out))
            return check (false, "mono mirror parity at index " + std::to_string (i));
    }
    return true;
}

bool runDualLaneAndBufferParity (double sampleRate)
{
    constexpr int size = 1024;
    ReferenceLimiter reference;
    TR::DSP::FastLimiter candidate;
    reference.prepare (sampleRate);
    candidate.prepare (sampleRate);

    float seedL = 8.0f, seedR = 0.25f;
    float candidateL = seedL, candidateR = seedR;
    reference.stereo (seedL, seedR, 0.5f);
    candidate.processStereo (candidateL, candidateR, 0.5f);

    for (int i = 0; i < size; ++i)
    {
        float ref = randomSignal();
        float out = ref;
        const float threshold = 0.25f + static_cast<float> (i) / static_cast<float> (size) * 0.75f;
        reference.monoDualLane (ref, threshold);
        candidate.processMonoDualLane (out, threshold);
        if (! sameBits (ref, out))
            return check (false, "dual-lane mono parity at index " + std::to_string (i));
    }

    std::vector<float> left (size), right (size), refLeft (size), refRight (size);
    for (int i = 0; i < size; ++i)
    {
        left[i] = refLeft[i] = randomSignal();
        right[i] = refRight[i] = randomSignal();
    }

    reference.prepare (sampleRate);
    candidate.prepare (sampleRate);
    float threshold = 0.125f;
    const float step = (1.0f - threshold) / static_cast<float> (size);
    for (int i = 0; i < size; ++i)
    {
        reference.stereo (refLeft[i], refRight[i], threshold);
        threshold += step;
    }
    candidate.processStereoBufferExclusiveEnd (left.data(), right.data(), size, 0.125f, 1.0f);
    for (int i = 0; i < size; ++i)
        if (! sameBits (refLeft[i], left[i]) || ! sameBits (refRight[i], right[i]))
            return check (false, "exclusive buffer parity at index " + std::to_string (i));

    reference.prepare (sampleRate);
    candidate.prepare (sampleRate);
    for (int i = 0; i < size; ++i)
    {
        left[i] = refLeft[i] = randomSignal();
        right[i] = refRight[i] = randomSignal();
    }
    threshold = 0.125f;
    const float inclusiveStep = (1.0f - threshold) / static_cast<float> (size - 1);
    for (int i = 0; i < size; ++i)
    {
        reference.stereo (refLeft[i], refRight[i], threshold);
        threshold += inclusiveStep;
    }
    candidate.processStereoBufferInclusiveEnd (left.data(), right.data(), size, 0.125f, 1.0f);
    for (int i = 0; i < size; ++i)
        if (! sameBits (refLeft[i], left[i]) || ! sameBits (refRight[i], right[i]))
            return check (false, "inclusive buffer parity at index " + std::to_string (i));

    reference.prepare (sampleRate);
    candidate.prepare (sampleRate);
    for (int i = 0; i < size; ++i)
    {
        left[i] = refLeft[i] = randomSignal();
        right[i] = refRight[i] = randomSignal();
    }
    threshold = 0.125f;
    const float reciprocalStep = (1.0f - threshold) * (1.0f / static_cast<float> (size));
    for (int i = 0; i < size; ++i)
    {
        reference.stereo (refLeft[i], refRight[i], threshold);
        threshold += reciprocalStep;
    }
    candidate.processStereoBufferExclusiveEndReciprocal (left.data(), right.data(), size, 0.125f, 1.0f);
    for (int i = 0; i < size; ++i)
        if (! sameBits (refLeft[i], left[i]) || ! sameBits (refRight[i], right[i]))
            return check (false, "reciprocal stereo buffer parity at index " + std::to_string (i));

    reference.prepare (sampleRate);
    candidate.prepare (sampleRate);
    for (int i = 0; i < size; ++i)
        left[i] = refLeft[i] = randomSignal();
    threshold = 0.125f;
    for (int i = 0; i < size; ++i)
    {
        reference.monoDualLane (refLeft[i], threshold);
        threshold += reciprocalStep;
    }
    candidate.processMonoBufferExclusiveEndReciprocal (left.data(), size, 0.125f, 1.0f);
    for (int i = 0; i < size; ++i)
        if (! sameBits (refLeft[i], left[i]))
            return check (false, "reciprocal mono buffer parity at index " + std::to_string (i));

    return true;
}

bool runCeilingProbe()
{
    TR::DSP::FastLimiter limiter;
    limiter.prepare (48000.0);
    constexpr float plus48Db = 251.18864315f;
    float left = plus48Db;
    float right = -plus48Db * 0.5f;
    limiter.processStereo (left, right, 1.0f);
    return check (std::abs (left) <= 1.000001f && std::abs (right) <= 1.000001f,
                  "+48 dB sample ceiling");
}
} // namespace

int main()
{
    bool ok = true;
    for (double sampleRate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        ok = runSampleParity (sampleRate) && ok;
        ok = runDualLaneAndBufferParity (sampleRate) && ok;
    }
    ok = runCeilingProbe() && ok;

    if (! ok)
        return 1;

    std::cout << "PASS: TRFastLimiter is bit-identical to all legacy limiter variants\n";
    std::cout << "PASS: sample rates 44.1/48/96/192 kHz, mono/stereo, N and N-1 ramps\n";
    std::cout << "PASS: +48 dB input remains below the configured sample-peak ceiling\n";
    return 0;
}
