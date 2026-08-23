#include "TRCurveState.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace TR::Curves
{
namespace
{
constexpr float endpointTolerance = 1.0e-6f;

bool finiteInRange(float value, float minimum, float maximum) noexcept
{
    return std::isfinite(value) && value >= minimum && value <= maximum;
}
}

void ValidationReport::add(std::string path, std::string message)
{
    issues.push_back({ std::move(path), std::move(message) });
}

Curve makeIdentity(Domain domain)
{
    if (domain == Domain::bipolar)
        return { { { -1.0f, -1.0f, 0.0f }, { 0.0f, 0.0f, 0.0f },
                   { 1.0f, 1.0f, 0.0f } } };
    return { { { 0.0f, 0.0f, 0.0f }, { 1.0f, 1.0f, 0.0f } } };
}

Curve mirrorXY(const Curve& unipolar)
{
    Curve result;
    if (unipolar.points.empty())
        return result;

    result.points.reserve(unipolar.points.size() * 2 - 1);
    for (std::size_t index = unipolar.points.size(); index-- > 1;)
    {
        const auto& point = unipolar.points[index];
        const auto mirroredCurvature = -unipolar.points[index - 1].curvature;
        result.points.push_back({ -point.x, -point.y, mirroredCurvature });
    }
    result.points.insert(result.points.end(), unipolar.points.begin(), unipolar.points.end());
    return result;
}

ValidationReport validate(const Curve& curve, Domain domain, std::size_t maximumPointCount,
                          bool requireEndpointCoverage)
{
    ValidationReport report;
    const auto minimumPointCount = domain == Domain::bipolar ? std::size_t { 3 } : std::size_t { 2 };
    if (curve.points.size() < minimumPointCount || curve.points.size() > maximumPointCount)
        report.add("points", "point count is outside the supported range");
    if (curve.points.empty())
        return report;

    const float minimum = domain == Domain::bipolar ? -1.0f : 0.0f;
    constexpr float maximum = 1.0f;
    float previousX = curve.points.front().x;
    for (std::size_t index = 0; index < curve.points.size(); ++index)
    {
        const auto& point = curve.points[index];
        const auto path = "points[" + std::to_string(index) + "]";
        if (! finiteInRange(point.x, minimum, maximum))
            report.add(path + ".x", "x must be finite and inside the curve domain");
        if (! finiteInRange(point.y, minimum, maximum))
            report.add(path + ".y", "y must be finite and inside the curve domain");
        if (! finiteInRange(point.curvature, -1.0f, 1.0f))
            report.add(path + ".curvature", "curvature must be finite and inside [-1, 1]");
        if (index > 0 && point.x <= previousX)
            report.add(path + ".x", "x coordinates must be strictly increasing");
        previousX = point.x;
    }

    if (requireEndpointCoverage)
    {
        if (std::abs(curve.points.front().x - minimum) > endpointTolerance)
            report.add("points[0].x", "curve must start at the domain minimum");
        if (std::abs(curve.points.back().x - maximum) > endpointTolerance)
            report.add("points[last].x", "curve must end at the domain maximum");
    }
    return report;
}
}
