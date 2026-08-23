#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace TR::DSP
{

// Band-limited inter-sample peak estimator. At 44.1/48 kHz it evaluates four
// uniformly spaced phases, matching the minimum oversampling ratio in
// ITU-R BS.1770 Annex 2. The FIR is built in prepare(); processing allocates
// no memory and reports a stereo-linked peak.
class TruePeakDetector
{
public:
    static constexpr int maxOversamplingFactor = 4;
    static constexpr int tapCount = 63;
    static constexpr int filterDelaySamples = (tapCount - 1) / 2;

    void prepare (double sampleRate)
    {
        const double safeRate = std::max (1.0, sampleRate);
        oversamplingFactor_ = safeRate <= 50000.0 ? 4
                            : safeRate <= 100000.0 ? 2
                                                  : 1;
        buildCoefficients();
        reset();
    }

    void reset() noexcept
    {
        historyLeft_.fill (0.0f);
        historyRight_.fill (0.0f);
        writePosition_ = 0;
    }

    int getOversamplingFactor() const noexcept { return oversamplingFactor_; }
    int getFilterDelaySamples() const noexcept
    {
        return oversamplingFactor_ > 1 ? filterDelaySamples : 0;
    }

    float processStereo (float left, float right) noexcept
    {
        if (oversamplingFactor_ == 1)
            return std::max (std::abs (left), std::abs (right));

        historyLeft_[static_cast<size_t> (writePosition_)] = left;
        historyRight_[static_cast<size_t> (writePosition_)] = right;
        if (++writePosition_ == tapCount)
            writePosition_ = 0;

        float peak = 0.0f;
        for (int phase = 0; phase < oversamplingFactor_; ++phase)
        {
            float interpolatedLeft = 0.0f;
            float interpolatedRight = 0.0f;
            int historyPosition = writePosition_ - 1;
            if (historyPosition < 0)
                historyPosition = tapCount - 1;

            const auto& phaseCoefficients = coefficients_[static_cast<size_t> (phase)];
            for (int tap = 0; tap < tapCount; ++tap)
            {
                const float coefficient = phaseCoefficients[static_cast<size_t> (tap)];
                interpolatedLeft += historyLeft_[static_cast<size_t> (historyPosition)] * coefficient;
                interpolatedRight += historyRight_[static_cast<size_t> (historyPosition)] * coefficient;
                if (--historyPosition < 0)
                    historyPosition = tapCount - 1;
            }

            peak = std::max (peak, std::max (std::abs (interpolatedLeft),
                                             std::abs (interpolatedRight)));
        }
        return peak;
    }

private:
    static double sinc (double value) noexcept
    {
        constexpr double pi = 3.1415926535897932384626433832795;
        if (std::abs (value) < 1.0e-12)
            return 1.0;
        return std::sin (pi * value) / (pi * value);
    }

    void buildCoefficients()
    {
        constexpr double radius = static_cast<double> (filterDelaySamples + 1);
        for (int phase = 0; phase < maxOversamplingFactor; ++phase)
        {
            auto& phaseCoefficients = coefficients_[static_cast<size_t> (phase)];
            phaseCoefficients.fill (0.0f);
            if (phase >= oversamplingFactor_)
                continue;

            const double fraction = static_cast<double> (phase)
                                  / static_cast<double> (oversamplingFactor_);
            double sum = 0.0;
            for (int tap = 0; tap < tapCount; ++tap)
            {
                const double distance = static_cast<double> (tap - filterDelaySamples) + fraction;
                const double lanczos = sinc (distance / radius);
                const double coefficient = sinc (distance) * lanczos * lanczos;
                phaseCoefficients[static_cast<size_t> (tap)] = static_cast<float> (coefficient);
                sum += coefficient;
            }

            const float inverseSum = static_cast<float> (1.0 / sum);
            for (auto& coefficient : phaseCoefficients)
                coefficient *= inverseSum;
        }
    }

    std::array<std::array<float, tapCount>, maxOversamplingFactor> coefficients_ {};
    std::array<float, tapCount> historyLeft_ {};
    std::array<float, tapCount> historyRight_ {};
    int oversamplingFactor_ = 4;
    int writePosition_ = 0;
};

} // namespace TR::DSP
