#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace TR::DSP
{

// Schedules overlapping linear attacks over a fixed lookahead horizon and
// releases exponentially between reservations. Storage is allocated in
// prepare(); nextGain() is deterministic and allocation-free.
class LookaheadGainScheduler
{
public:
    void prepare (int lookaheadSamples, double sampleRate, float releaseMs,
                  int postAttackHoldSamples = 0)
    {
        lookaheadSamples_ = std::max (1, lookaheadSamples);
        postAttackHoldSamples_ = std::max (0, postAttackHoldSamples);
        scheduledGain_.assign (static_cast<size_t> (lookaheadSamples_ + postAttackHoldSamples_ + 1),
                               1.0f);
        const float releaseSeconds = std::max (0.001f, releaseMs * 0.001f);
        releaseCoefficient_ = std::exp (-1.0f / (static_cast<float> (std::max (1.0, sampleRate))
                                                  * releaseSeconds));
        reset();
    }

    void reset() noexcept
    {
        std::fill (scheduledGain_.begin(), scheduledGain_.end(), 1.0f);
        schedulePosition_ = 0;
        currentGain_ = 1.0f;
    }

    float nextGain (float requiredFutureGain) noexcept
    {
        if (scheduledGain_.empty())
            return 1.0f;

        const size_t currentPosition = static_cast<size_t> (schedulePosition_);
        const float releaseCandidate = releaseCoefficient_ * currentGain_
                                     + (1.0f - releaseCoefficient_);
        currentGain_ = std::min (releaseCandidate, scheduledGain_[currentPosition]);
        scheduledGain_[currentPosition] = 1.0f;

        requiredFutureGain = std::clamp (requiredFutureGain, 0.0f, 1.0f);
        if (requiredFutureGain < 1.0f)
        {
            const float inverseLookahead = 1.0f / static_cast<float> (lookaheadSamples_);
            for (int offset = 1; offset <= lookaheadSamples_; ++offset)
            {
                const float fraction = static_cast<float> (offset) * inverseLookahead;
                const float candidate = currentGain_ + (requiredFutureGain - currentGain_) * fraction;
                int position = schedulePosition_ + offset;
                if (position >= static_cast<int> (scheduledGain_.size()))
                    position %= static_cast<int> (scheduledGain_.size());
                auto& slot = scheduledGain_[static_cast<size_t> (position)];
                slot = std::min (slot, candidate);
            }

            // Interpolated true peaks can lie between the due native sample
            // and its successor, so that mode reserves one extra gain slot.
            for (int hold = 1; hold <= postAttackHoldSamples_; ++hold)
            {
                int position = schedulePosition_ + lookaheadSamples_ + hold;
                if (position >= static_cast<int> (scheduledGain_.size()))
                    position %= static_cast<int> (scheduledGain_.size());
                auto& slot = scheduledGain_[static_cast<size_t> (position)];
                slot = std::min (slot, requiredFutureGain);
            }
        }

        if (++schedulePosition_ == static_cast<int> (scheduledGain_.size()))
            schedulePosition_ = 0;
        return currentGain_;
    }

    float getCurrentGain() const noexcept { return currentGain_; }

private:
    std::vector<float> scheduledGain_;
    int lookaheadSamples_ = 1;
    int postAttackHoldSamples_ = 0;
    int schedulePosition_ = 0;
    float currentGain_ = 1.0f;
    float releaseCoefficient_ = 0.0f;
};

} // namespace TR::DSP
