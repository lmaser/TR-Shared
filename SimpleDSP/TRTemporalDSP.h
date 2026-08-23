#pragma once

#include <algorithm>
#include <cmath>

namespace TR::DSP
{
inline float cubicHermite4Point (float previous, float current, float next,
                                 float following, float fraction) noexcept
{
    const float c0 = current;
    const float c1 = 0.5f * (next - previous);
    const float c2 = previous - 2.5f * current + 2.0f * next - 0.5f * following;
    const float c3 = 0.5f * (following - previous) + 1.5f * (current - next);
    return ((c3 * fraction + c2) * fraction + c1) * fraction + c0;
}

inline float onePoleRetainFromTau (double sampleRate, float tauSeconds) noexcept
{
    const double safeRate = std::max (1.0, sampleRate);
    const double safeTau = std::max (1.0e-9, static_cast<double> (tauSeconds));
    return static_cast<float> (std::exp (-1.0 / (safeRate * safeTau)));
}

inline float onePoleStepFromTau (double sampleRate, float tauSeconds) noexcept
{
    return 1.0f - onePoleRetainFromTau (sampleRate, tauSeconds);
}

inline int maximumSerialStagesForThreeNodeRoute (int route,
                                                  bool stageA,
                                                  bool stageB,
                                                  bool stageC) noexcept
{
    const int a = stageA ? 1 : 0;
    const int b = stageB ? 1 : 0;
    const int c = stageC ? 1 : 0;

    switch (route)
    {
        case 0:  return a + b + c;                 // A -> B -> C
        case 1:  return std::max ({ a, b, c });    // A | B | C
        case 2:  return std::max (a + b, c);       // A -> B | C
        case 3:  return std::max (a, b + c);       // A | B -> C
        case 4:  return std::max (a, b) + c;       // (A | B) -> C
        case 5:  return a + std::max (b, c);       // A -> (B | C)
        default: return a + b + c;
    }
}

inline float maximumPathDelayForThreeNodeRoute (int route,
                                                 float stageA,
                                                 float stageB,
                                                 float stageC) noexcept
{
    switch (route)
    {
        case 0:  return stageA + stageB + stageC;
        case 1:  return std::max ({ stageA, stageB, stageC });
        case 2:  return std::max (stageA + stageB, stageC);
        case 3:  return std::max (stageA, stageB + stageC);
        case 4:  return std::max (stageA, stageB) + stageC;
        case 5:  return stageA + std::max (stageB, stageC);
        default: return stageA + stageB + stageC;
    }
}
} // namespace TR::DSP
