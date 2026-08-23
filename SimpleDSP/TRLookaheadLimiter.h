#pragma once

#include "TRLookaheadGainScheduler.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace TR::DSP
{

// Stereo-linked sample-peak limiter with a fixed lookahead delay. Memory is
// allocated only in prepare(); processStereo() is suitable for the audio thread.
class LookaheadLimiter
{
public:
    static constexpr float numericalHeadroom = 1.0e-5f;

    void prepare (double sampleRate, float lookaheadMs = 1.0f, float releaseMs = 100.0f)
    {
        const double safeRate = std::max (1.0, sampleRate);
        latencySamples_ = std::max (1, static_cast<int> (std::ceil (safeRate * lookaheadMs * 0.001)));
        delayLeft_.assign (static_cast<size_t> (latencySamples_), 0.0f);
        delayRight_.assign (static_cast<size_t> (latencySamples_), 0.0f);
        delayThreshold_.assign (static_cast<size_t> (latencySamples_), 1.0f);
        gainScheduler_.prepare (latencySamples_, safeRate, releaseMs);
        reset();
    }

    void reset() noexcept
    {
        std::fill (delayLeft_.begin(), delayLeft_.end(), 0.0f);
        std::fill (delayRight_.begin(), delayRight_.end(), 0.0f);
        std::fill (delayThreshold_.begin(), delayThreshold_.end(), 1.0f);
        writePosition_ = 0;
        gainScheduler_.reset();
        safetyClampCount_ = 0;
        maxSafetyOvershoot_ = 0.0f;
    }

    int getLatencySamples() const noexcept { return latencySamples_; }
    int getSafetyClampCount() const noexcept { return safetyClampCount_; }
    float getMaxSafetyOvershoot() const noexcept { return maxSafetyOvershoot_; }
    float getCurrentGain() const noexcept { return gainScheduler_.getCurrentGain(); }

    void processStereo (float& left, float& right, float thresholdGain) noexcept
    {
        if (delayLeft_.empty())
            return;

        thresholdGain = std::max (1.0e-12f, thresholdGain);
        const float detectorPeak = std::max (std::abs (left), std::abs (right));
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
            maxSafetyOvershoot_ = std::max (maxSafetyOvershoot_,
                                            delayedPeak * appliedGain / delayedThreshold - 1.0f);
            appliedGain = delayedThreshold / delayedPeak;
            ++safetyClampCount_;
        }

        left = delayedLeft * appliedGain;
        right = delayedRight * appliedGain;
    }

private:
    LookaheadGainScheduler gainScheduler_;
    std::vector<float> delayLeft_;
    std::vector<float> delayRight_;
    std::vector<float> delayThreshold_;
    int latencySamples_ = 1;
    int writePosition_ = 0;
    int safetyClampCount_ = 0;
    float maxSafetyOvershoot_ = 0.0f;
};

} // namespace TR::DSP
