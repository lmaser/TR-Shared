#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace TR::Curves
{
enum class Domain
{
    unipolar,
    bipolar
};

struct Point
{
    float x = 0.0f;
    float y = 0.0f;
    float curvature = 0.0f;

    bool operator==(const Point& other) const noexcept
    {
        return x == other.x && y == other.y && curvature == other.curvature;
    }
};

struct Curve
{
    std::vector<Point> points;

    bool operator==(const Curve& other) const noexcept { return points == other.points; }
};

struct ValidationIssue
{
    std::string path;
    std::string message;
};

struct ValidationReport
{
    std::vector<ValidationIssue> issues;

    bool ok() const noexcept { return issues.empty(); }
    explicit operator bool() const noexcept { return ok(); }
    void add(std::string path, std::string message);
};

Curve makeIdentity(Domain);
Curve mirrorXY(const Curve& unipolar);

ValidationReport validate(const Curve&, Domain, std::size_t maximumPointCount,
                          bool requireEndpointCoverage = true);
}
