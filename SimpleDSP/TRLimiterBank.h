#pragma once

#include "TRFastLimiter.h"
#include "TRLookaheadLimiter.h"
#include "TRTruePeakLimiter.h"

#include <algorithm>

namespace TR::DSP
{

class LimiterBank
{
public:
    enum Quality
    {
        fast = 0,
        clean = 1,
        truePeak = 2
    };

    enum class ThresholdRamp
    {
        exclusiveEndDivision,
        exclusiveEndReciprocal,
        inclusiveEnd
    };

    enum class FastMonoMode
    {
        mirrorLane,
        dualLane,
        zeroLane
    };

    void prepare (double sampleRate)
    {
        fastLimiter_.prepare (sampleRate);
        cleanLimiter_.prepare (sampleRate, 1.0f, 100.0f);
        truePeakLimiter_.prepare (sampleRate, 1.0f, 100.0f);
        activeGlobalQuality_ = fast;
    }

    bool setGlobalQuality (int limiterMode, int quality) noexcept
    {
        const int requestedQuality = limiterMode == 2
            ? std::clamp (quality, static_cast<int> (fast), static_cast<int> (truePeak))
            : static_cast<int> (fast);
        if (requestedQuality == activeGlobalQuality_)
            return false;

        activeGlobalQuality_ = requestedQuality;
        if (activeGlobalQuality_ == clean)
            cleanLimiter_.reset();
        else if (activeGlobalQuality_ == truePeak)
            truePeakLimiter_.reset();
        else
            fastLimiter_.reset();
        return true;
    }

    int getActiveGlobalQuality() const noexcept { return activeGlobalQuality_; }

    int getAdditionalLatencySamples() const noexcept
    {
        if (activeGlobalQuality_ == clean)
            return cleanLimiter_.getLatencySamples();
        if (activeGlobalQuality_ == truePeak)
            return truePeakLimiter_.getLatencySamples();
        return 0;
    }

    FastLimiter& fastProcessor() noexcept { return fastLimiter_; }

    void processGlobalStereo (float& left, float& right, float thresholdGain) noexcept
    {
        if (activeGlobalQuality_ == clean)
            cleanLimiter_.processStereo (left, right, thresholdGain);
        else if (activeGlobalQuality_ == truePeak)
            truePeakLimiter_.processStereo (left, right, thresholdGain);
        else
            fastLimiter_.processStereo (left, right, thresholdGain);
    }

    void processGlobalMono (float& sample, float thresholdGain, FastMonoMode fastMonoMode) noexcept
    {
        if (activeGlobalQuality_ == fast)
        {
            if (fastMonoMode == FastMonoMode::mirrorLane)
                fastLimiter_.processMonoAndMirror (sample, thresholdGain);
            else if (fastMonoMode == FastMonoMode::zeroLane)
            {
                float silentLane = 0.0f;
                fastLimiter_.processStereo (sample, silentLane, thresholdGain);
            }
            else
                fastLimiter_.processMonoDualLane (sample, thresholdGain);
            return;
        }

        float linkedMono = fastMonoMode == FastMonoMode::zeroLane ? 0.0f : sample;
        if (activeGlobalQuality_ == clean)
            cleanLimiter_.processStereo (sample, linkedMono, thresholdGain);
        else
            truePeakLimiter_.processStereo (sample, linkedMono, thresholdGain);
    }

    void processGlobalStereoBuffer (float* left, float* right, int numSamples,
                                    float thresholdStart, float thresholdEnd,
                                    ThresholdRamp ramp) noexcept
    {
        if (activeGlobalQuality_ == fast)
        {
            if (ramp == ThresholdRamp::exclusiveEndDivision)
                fastLimiter_.processStereoBufferExclusiveEnd (left, right, numSamples,
                                                               thresholdStart, thresholdEnd);
            else if (ramp == ThresholdRamp::exclusiveEndReciprocal)
                fastLimiter_.processStereoBufferExclusiveEndReciprocal (left, right, numSamples,
                                                                         thresholdStart, thresholdEnd);
            else
                fastLimiter_.processStereoBufferInclusiveEnd (left, right, numSamples,
                                                              thresholdStart, thresholdEnd);
            return;
        }

        float threshold = thresholdStart;
        const float step = thresholdStep (numSamples, thresholdStart, thresholdEnd, ramp);
        for (int i = 0; i < numSamples; ++i)
        {
            processGlobalStereo (left[i], right[i], threshold);
            threshold += step;
        }
    }

    void processGlobalMonoBuffer (float* data, int numSamples,
                                  float thresholdStart, float thresholdEnd,
                                  ThresholdRamp ramp, FastMonoMode fastMonoMode) noexcept
    {
        if (activeGlobalQuality_ == fast)
        {
            if (fastMonoMode == FastMonoMode::dualLane)
            {
                if (ramp == ThresholdRamp::exclusiveEndDivision)
                    fastLimiter_.processMonoBufferExclusiveEnd (data, numSamples,
                                                                thresholdStart, thresholdEnd);
                else if (ramp == ThresholdRamp::exclusiveEndReciprocal)
                    fastLimiter_.processMonoBufferExclusiveEndReciprocal (data, numSamples,
                                                                          thresholdStart, thresholdEnd);
                else
                {
                    float threshold = thresholdStart;
                    const float step = thresholdStep (numSamples, thresholdStart, thresholdEnd, ramp);
                    for (int i = 0; i < numSamples; ++i)
                    {
                        fastLimiter_.processMonoDualLane (data[i], threshold);
                        threshold += step;
                    }
                }
            }
            else
            {
                float threshold = thresholdStart;
                const float step = thresholdStep (numSamples, thresholdStart, thresholdEnd, ramp);
                for (int i = 0; i < numSamples; ++i)
                {
                    if (fastMonoMode == FastMonoMode::mirrorLane)
                        fastLimiter_.processMonoAndMirror (data[i], threshold);
                    else
                    {
                        float silentLane = 0.0f;
                        fastLimiter_.processStereo (data[i], silentLane, threshold);
                    }
                    threshold += step;
                }
            }
            return;
        }

        float threshold = thresholdStart;
        const float step = thresholdStep (numSamples, thresholdStart, thresholdEnd, ramp);
        for (int i = 0; i < numSamples; ++i)
        {
            processGlobalMono (data[i], threshold, fastMonoMode);
            threshold += step;
        }
    }

private:
    static float thresholdStep (int numSamples, float start, float end,
                                ThresholdRamp ramp) noexcept
    {
        if (numSamples <= 0)
            return 0.0f;
        if (ramp == ThresholdRamp::inclusiveEnd)
            return numSamples > 1 ? (end - start) / static_cast<float> (numSamples - 1) : 0.0f;
        if (ramp == ThresholdRamp::exclusiveEndReciprocal)
            return (end - start) * (1.0f / static_cast<float> (numSamples));
        return (end - start) / static_cast<float> (numSamples);
    }

    FastLimiter fastLimiter_;
    LookaheadLimiter cleanLimiter_;
    TruePeakLimiter truePeakLimiter_;
    int activeGlobalQuality_ = fast;
};

} // namespace TR::DSP
