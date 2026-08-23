#pragma once

#include <array>
#include <vector>

namespace TR::SimpleUIV2
{
enum class GrainDirection { forward, reverse, backAndForth };

struct GrainRibbonReadHeadGeometry
{
    float cursor = 0.0f;
    float opacity = 1.0f;
};

struct GrainRibbonGeometry
{
    float baseline = 0.5f;
    float start = 0.0f;
    float end = 0.0f;
    float sourceStart = 0.0f;
    float sourceEnd = 0.0f;
    float taper = 0.0f;
    float pitchTilt = 0.0f;
    GrainDirection direction = GrainDirection::forward;
    std::vector<GrainRibbonReadHeadGeometry> readHeads;
};

// Roles: lifetime, source span, phases A/B/C, voice count, taper, direction, pitch.
GrainRibbonGeometry computeGrainRibbonGeometry(const std::array<float, 9>& semanticValues);

// Interpolates only causally continuous grain values. Voice count, direction,
// relaunches and wrapped phases always adopt the observed DSP snapshot directly.
std::array<float, 9> updateGrainRibbonDisplayValues(
    const std::array<float, 9>& current,
    const std::array<float, 9>& target,
    bool interpolationEnabled) noexcept;

struct PhaseContourPoint
{
    float x = 0.0f;
    float density = 0.0f;
    float morph = 0.0f;
};

struct PhaseContourGeometry
{
    static constexpr std::size_t sampleCount = 128;
    float baseline = 0.5f;
    float amplitude = 0.0f;
    float stagePresence = 0.0f;
    int contourCount = 0;
    std::array<PhaseContourPoint, sampleCount> profile {};
};

// Roles: centre, stages, series, shape, feedback magnitude/polarity, ALT,
// stereo topology and activity. The pure pinch geometry uses the first four roles.
PhaseContourGeometry computePhaseContourGeometry(const std::array<float, 9>& semanticValues);

}
