#pragma once

#include <JuceHeader.h>

namespace TR::SimpleUIV2
{
struct CompactSelectorGeometry
{
    juce::Rectangle<int> content;
    juce::Rectangle<int> label;
    juce::Rectangle<int> value;
    juce::Rectangle<int> action;
};

inline CompactSelectorGeometry calculateCompactSelectorGeometry(
    juce::Rectangle<int> bounds, bool hasAction) noexcept
{
    CompactSelectorGeometry result;
    result.content = bounds.reduced(8, 0);
    const auto actionWidth = hasAction ? 34 : 0;
    if (hasAction) result.action = result.content.removeFromRight(actionWidth);
    result.label = result.content.removeFromLeft(
        juce::jmin(64, juce::jmax(0, result.content.getWidth() / 2)));
    result.value = result.content;
    return result;
}
}
