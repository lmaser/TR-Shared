#pragma once

#include <algorithm>
#include <cmath>

namespace TR::DSP
{

// Zero-latency limiter used by the original TR plugins. This class preserves
// that sound and its detector timing; higher-quality lookahead modes live in
// separate processors so they cannot silently alter existing presets.
class FastLimiter
{
public:
    static constexpr float floor = 1.0e-12f;

    void prepare (double sampleRate) noexcept
    {
        const float sr = static_cast<float> (sampleRate);
        attack1_  = std::exp (-1.0f / (sr * 0.002f));
        release1_ = std::exp (-1.0f / (sr * 0.010f));
        release2_ = std::exp (-1.0f / (sr * 0.100f));
        reset();
    }

    void reset() noexcept
    {
        envelope1_[0] = envelope1_[1] = floor;
        envelope2_[0] = envelope2_[1] = floor;
    }

    void processStereo (float& left, float& right, float thresholdGain) noexcept
    {
        updateLane (0, std::abs (left));
        updateLane (1, std::abs (right));
        const float gain = gainForThreshold (thresholdGain);
        left  *= gain;
        right *= gain;
    }

    // Matches DISP-TR's mono path: lane 0 is processed and then mirrored.
    void processMonoAndMirror (float& sample, float thresholdGain) noexcept
    {
        updateLane (0, std::abs (sample));
        float gain = 1.0f;
        if (envelope1_[0] > thresholdGain)
            gain = std::min (gain, thresholdGain / envelope1_[0]);
        if (envelope2_[0] > thresholdGain)
            gain = std::min (gain, thresholdGain / envelope2_[0]);

        sample *= gain;
        envelope1_[1] = envelope1_[0];
        envelope2_[1] = envelope2_[0];
    }

    // Matches CAB-TR/SAT-TR's mono path: both existing detector lanes advance.
    void processMonoDualLane (float& sample, float thresholdGain) noexcept
    {
        const float peak = std::abs (sample);
        updateLane (0, peak);
        updateLane (1, peak);
        sample *= gainForThreshold (thresholdGain);
    }

    void processStereoBufferExclusiveEnd (float* left, float* right, int numSamples,
                                          float thresholdStart, float thresholdEnd) noexcept
    {
        if (numSamples <= 0)
            return;

        float threshold = thresholdStart;
        const float step = (thresholdEnd - thresholdStart) / static_cast<float> (numSamples);
        for (int i = 0; i < numSamples; ++i)
        {
            processStereo (left[i], right[i], threshold);
            threshold += step;
        }
    }

    void processMonoBufferExclusiveEnd (float* data, int numSamples,
                                        float thresholdStart, float thresholdEnd) noexcept
    {
        if (numSamples <= 0)
            return;

        float threshold = thresholdStart;
        const float step = (thresholdEnd - thresholdStart) / static_cast<float> (numSamples);
        for (int i = 0; i < numSamples; ++i)
        {
            processMonoDualLane (data[i], threshold);
            threshold += step;
        }
    }

    // SAT-TR historically forms the same N-sample ramp through a reciprocal.
    // Keep it separate because multiplication and division can differ by one ULP.
    void processStereoBufferExclusiveEndReciprocal (float* left, float* right, int numSamples,
                                                    float thresholdStart, float thresholdEnd) noexcept
    {
        if (numSamples <= 0)
            return;

        const float inverseSamples = 1.0f / static_cast<float> (numSamples);
        float threshold = thresholdStart;
        const float step = (thresholdEnd - thresholdStart) * inverseSamples;
        for (int i = 0; i < numSamples; ++i)
        {
            processStereo (left[i], right[i], threshold);
            threshold += step;
        }
    }

    void processMonoBufferExclusiveEndReciprocal (float* data, int numSamples,
                                                  float thresholdStart, float thresholdEnd) noexcept
    {
        if (numSamples <= 0)
            return;

        const float inverseSamples = 1.0f / static_cast<float> (numSamples);
        float threshold = thresholdStart;
        const float step = (thresholdEnd - thresholdStart) * inverseSamples;
        for (int i = 0; i < numSamples; ++i)
        {
            processMonoDualLane (data[i], threshold);
            threshold += step;
        }
    }

    void processStereoBufferInclusiveEnd (float* left, float* right, int numSamples,
                                          float thresholdStart, float thresholdEnd) noexcept
    {
        const float step = numSamples > 1
            ? (thresholdEnd - thresholdStart) / static_cast<float> (numSamples - 1)
            : 0.0f;
        float threshold = thresholdStart;
        for (int i = 0; i < numSamples; ++i)
        {
            processStereo (left[i], right[i], threshold);
            threshold += step;
        }
    }

private:
    void updateLane (int lane, float peak) noexcept
    {
        if (peak > envelope1_[lane])
            envelope1_[lane] = attack1_ * envelope1_[lane] + (1.0f - attack1_) * peak;
        else
            envelope1_[lane] = release1_ * envelope1_[lane] + (1.0f - release1_) * peak;
        if (envelope1_[lane] < floor)
            envelope1_[lane] = floor;

        if (peak > envelope2_[lane])
            envelope2_[lane] = peak;
        else
            envelope2_[lane] = release2_ * envelope2_[lane] + (1.0f - release2_) * peak;
        if (envelope2_[lane] < floor)
            envelope2_[lane] = floor;
    }

    float gainForThreshold (float thresholdGain) const noexcept
    {
        float gain = 1.0f;
        const float maxEnvelope1 = std::max (envelope1_[0], envelope1_[1]);
        const float maxEnvelope2 = std::max (envelope2_[0], envelope2_[1]);
        if (maxEnvelope1 > thresholdGain)
            gain = std::min (gain, thresholdGain / maxEnvelope1);
        if (maxEnvelope2 > thresholdGain)
            gain = std::min (gain, thresholdGain / maxEnvelope2);
        return gain;
    }

    float envelope1_[2] { floor, floor };
    float envelope2_[2] { floor, floor };
    float attack1_ = 0.0f;
    float release1_ = 0.0f;
    float release2_ = 0.0f;
};

} // namespace TR::DSP
