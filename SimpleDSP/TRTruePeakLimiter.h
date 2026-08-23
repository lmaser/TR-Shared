#pragma once

#include "TRLookaheadGainScheduler.h"
#include "TRTruePeakDetector.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace TR::DSP
{

// Experimental true-peak lookahead limiter. The detector FIR delay and gain
// lookahead are both included in getLatencySamples(). Keep this processor out
// of production parameter layouts until the compliance and CPU probes pass.
class TruePeakLimiter
{
public:
    static constexpr float numericalHeadroom = 1.0e-5f;

    void prepare (double sampleRate, float lookaheadMs = 1.0f, float releaseMs = 100.0f)
    {
        const double safeRate = std::max (1.0, sampleRate);
        detector_.prepare (safeRate);
        lookaheadSamples_ = std::max (1, static_cast<int> (std::ceil (safeRate * lookaheadMs * 0.001)));
        latencySamples_ = lookaheadSamples_ + detector_.getFilterDelaySamples();
        delayLeft_.assign (static_cast<size_t> (latencySamples_), 0.0f);
        delayRight_.assign (static_cast<size_t> (latencySamples_), 0.0f);
        delayThreshold_.assign (static_cast<size_t> (latencySamples_), 1.0f);
        gainScheduler_.prepare (lookaheadSamples_, safeRate, releaseMs,
                                detector_.getOversamplingFactor());
        reset();
    }

    void reset() noexcept
    {
        detector_.reset();
        std::fill (delayLeft_.begin(), delayLeft_.end(), 0.0f);
        std::fill (delayRight_.begin(), delayRight_.end(), 0.0f);
        std::fill (delayThreshold_.begin(), delayThreshold_.end(), 1.0f);
        writePosition_ = 0;
        gainScheduler_.reset();
        sampleSafetyClampCount_ = 0;
    }

    int getLatencySamples() const noexcept { return latencySamples_; }
    int getOversamplingFactor() const noexcept { return detector_.getOversamplingFactor(); }
    int getSampleSafetyClampCount() const noexcept { return sampleSafetyClampCount_; }
    float getCurrentGain() const noexcept { return gainScheduler_.getCurrentGain(); }

    void processStereo (float& left, float& right, float thresholdGain) noexcept
    {
        if (delayLeft_.empty())
            return;

        thresholdGain = std::max (1.0e-12f, thresholdGain);
        const float detectorPeak = detector_.processStereo (left, right);
        const float requiredGain = detectorPeak > thresholdGain
            ? std::nextafter ((thresholdGain / detectorPeak) * (1.0f - numericalHeadroom), 0.0f)
            : 1.0f;
        const float scheduledGain = gainScheduler_.nextGain (requiredGain);

        const size_t position = static_cast<size_t> (writePosition_);
        const float delayedLeft = delayLeft_[position];
        const float delayedRight = delayRight_[position];
        const float delayedThreshold = delayThreshold_[position];
        delayLeft_[position] = left;
        delayRight_[position] = right;
        delayThreshold_[position] = thresholdGain;
        if (++writePosition_ == latencySamples_)
            writePosition_ = 0;

        float appliedGain = scheduledGain;
        const float delayedPeak = std::max (std::abs (delayedLeft), std::abs (delayedRight));
        if (delayedPeak * appliedGain > delayedThreshold)
        {
            appliedGain = delayedThreshold / delayedPeak;
            ++sampleSafetyClampCount_;
        }

        left = delayedLeft * appliedGain;
        right = delayedRight * appliedGain;
    }

private:
    TruePeakDetector detector_;
    LookaheadGainScheduler gainScheduler_;
    std::vector<float> delayLeft_;
    std::vector<float> delayRight_;
    std::vector<float> delayThreshold_;
    int lookaheadSamples_ = 1;
    int latencySamples_ = 1;
    int writePosition_ = 0;
    int sampleSafetyClampCount_ = 0;
};

} // namespace TR::DSP
