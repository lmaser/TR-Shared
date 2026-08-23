#include "../TRTemporalDSP.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <random>
#include <stdexcept>

namespace
{
void require (bool condition, const char* message)
{
    if (! condition)
        throw std::runtime_error (message);
}

float legacyHermite (float previous, float current, float next,
                     float following, float fraction) noexcept
{
    const float c0 = current;
    const float c1 = 0.5f * (next - previous);
    const float c2 = previous - 2.5f * current + 2.0f * next - 0.5f * following;
    const float c3 = 0.5f * (following - previous) + 1.5f * (current - next);
    return ((c3 * fraction + c2) * fraction + c1) * fraction + c0;
}

double residualAfterMilliseconds (double sampleRate, double milliseconds,
                                  float retain)
{
    const auto sampleCount = static_cast<int> (std::lround (sampleRate * milliseconds * 0.001));
    return std::pow (static_cast<double> (retain), sampleCount);
}
} // namespace

int main()
{
    try
    {
        std::mt19937 random (750);
        std::uniform_real_distribution<float> samples (-4.0f, 4.0f);
        std::uniform_real_distribution<float> fractions (0.0f, 1.0f);
        for (int i = 0; i < 100000; ++i)
        {
            const float previous = samples (random);
            const float current = samples (random);
            const float next = samples (random);
            const float following = samples (random);
            const float fraction = fractions (random);
            require (TR::DSP::cubicHermite4Point (previous, current, next, following, fraction)
                         == legacyHermite (previous, current, next, following, fraction),
                     "Shared Hermite changed the legacy arithmetic");
        }

        constexpr float smoothingTauSeconds = 0.005f;
        const double referenceResidual = residualAfterMilliseconds (
            48000.0, 5.0, TR::DSP::onePoleRetainFromTau (48000.0, smoothingTauSeconds));
        for (const double sampleRate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        {
            const float retain = TR::DSP::onePoleRetainFromTau (sampleRate, smoothingTauSeconds);
            const float step = TR::DSP::onePoleStepFromTau (sampleRate, smoothingTauSeconds);
            const double residual = residualAfterMilliseconds (sampleRate, 5.0, retain);
            require (std::abs ((retain + step) - 1.0f) < 1.0e-7f,
                     "Retain and step coefficients are inconsistent");
            require (std::abs (residual - referenceResidual) < 0.0015,
                     "Five millisecond smoothing changed with sample rate");
            std::cout << "smoothing_sr=" << sampleRate
                      << " residual_5ms=" << residual
                      << " legacy_residual_5ms="
                      << residualAfterMilliseconds (sampleRate, 5.0, 0.9955f) << '\n';
        }

        const std::array<int, 6> allStages { 3, 1, 2, 2, 2, 2 };
        for (int route = 0; route < 6; ++route)
        {
            require (TR::DSP::maximumSerialStagesForThreeNodeRoute (route, true, true, true)
                         == allStages[static_cast<size_t> (route)],
                     "Three-node route depth is incorrect");
            require (TR::DSP::maximumSerialStagesForThreeNodeRoute (route, false, false, false) == 0,
                     "Inactive route must have zero depth");
        }
        require (TR::DSP::maximumSerialStagesForThreeNodeRoute (2, true, true, false) == 2,
                 "A->B branch depth is incorrect");
        require (TR::DSP::maximumSerialStagesForThreeNodeRoute (3, false, true, true) == 2,
                 "B->C branch depth is incorrect");
        require (TR::DSP::maximumSerialStagesForThreeNodeRoute (4, true, false, true) == 2,
                 "(A|B)->C branch depth is incorrect");
        require (TR::DSP::maximumSerialStagesForThreeNodeRoute (5, true, false, true) == 2,
                 "A->(B|C) branch depth is incorrect");

        const std::array<float, 6> expectedPathDelays { 6.75f, 3.25f, 3.5f, 5.25f, 5.25f, 4.75f };
        for (int route = 0; route < 6; ++route)
            require (TR::DSP::maximumPathDelayForThreeNodeRoute (route, 1.5f, 2.0f, 3.25f)
                         == expectedPathDelays[static_cast<size_t> (route)],
                     "Three-node route path delay is incorrect");

        std::cout << "PASS: exact Hermite extraction, sample-rate-invariant smoothing, route depth\n";
        return 0;
    }
    catch (const std::exception& exception)
    {
        std::cerr << "FAIL: " << exception.what() << '\n';
        return 1;
    }
}
