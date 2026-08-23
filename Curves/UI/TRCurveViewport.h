#pragma once

#include "../State/TRCurveState.h"

#include <JuceHeader.h>

#include <cmath>

namespace TR::Curves::UI
{
class CurveViewport
{
public:
    CurveViewport(juce::Rectangle<int> boundsToUse,
                  float minimumToUse = 0.0f,
                  float maximumToUse = 1.0f) noexcept
        : bounds(boundsToUse), minimum(minimumToUse), maximum(maximumToUse)
    {
        jassert(maximum > minimum);
    }

    float normalisedX(float screenX) const noexcept
    {
        return juce::jlimit(0.0f, 1.0f,
            (screenX - static_cast<float>(bounds.getX()))
                / juce::jmax(1.0f, static_cast<float>(bounds.getWidth())));
    }

    float normalisedY(float screenY) const noexcept
    {
        return juce::jlimit(0.0f, 1.0f,
            (static_cast<float>(bounds.getBottom()) - screenY)
                / juce::jmax(1.0f, static_cast<float>(bounds.getHeight())));
    }

    Point fromScreen(juce::Point<float> position, bool snap,
                     int horizontalDivisions, int verticalDivisions) const noexcept
    {
        auto x01 = normalisedX(position.x);
        auto y01 = normalisedY(position.y);
        if (snap)
        {
            x01 = snap01(x01, horizontalDivisions);
            y01 = snap01(y01, verticalDivisions);
        }
        return { juce::jmap(x01, minimum, maximum),
                 juce::jmap(y01, minimum, maximum), 0.0f };
    }

    juce::Point<float> toScreen(const Point& point) const noexcept
    {
        const auto x01 = juce::jmap(point.x, minimum, maximum, 0.0f, 1.0f);
        const auto y01 = juce::jmap(point.y, minimum, maximum, 0.0f, 1.0f);
        return { static_cast<float>(bounds.getX()) + x01 * bounds.getWidth(),
                 static_cast<float>(bounds.getBottom()) - y01 * bounds.getHeight() };
    }

    int nearestPoint(const Curve& curve, juce::Point<float> position,
                     float radius) const noexcept
    {
        auto found = -1;
        auto bestDistance = radius * radius;
        for (int index = 0; index < static_cast<int>(curve.points.size()); ++index)
        {
            const auto screen = toScreen(curve.points[static_cast<std::size_t>(index)]);
            const auto dx = screen.x - position.x;
            const auto dy = screen.y - position.y;
            const auto distance = dx * dx + dy * dy;
            if (distance < bestDistance)
            {
                bestDistance = distance;
                found = index;
            }
        }
        return found;
    }

    static int segmentAt(const Curve& curve, float domainX) noexcept
    {
        for (int index = 0; index + 1 < static_cast<int>(curve.points.size()); ++index)
            if (domainX >= curve.points[static_cast<std::size_t>(index)].x
                && domainX <= curve.points[static_cast<std::size_t>(index + 1)].x)
                return index;
        return -1;
    }

private:
    static float snap01(float value, int divisions) noexcept
    {
        divisions = juce::jmax(1, divisions);
        return std::round(value * divisions) / static_cast<float>(divisions);
    }

    juce::Rectangle<int> bounds;
    float minimum = 0.0f;
    float maximum = 1.0f;
};
}
