#pragma once

#include <JuceHeader.h>

namespace TR::SimpleUIV2
{
// The family focus contract is two horizontal keylines. Specialist controls
// can use the same geometry without depending on SimpleDescriptorControl.
inline void paintHorizontalFocusKeylines(juce::Graphics& graphics,
                                         juce::Rectangle<float> bounds,
                                         juce::Colour colour,
                                         float thickness,
                                         float inset = 2.0f)
{
    const auto focus = bounds.reduced(inset, inset);
    graphics.setColour(colour);
    graphics.drawLine(focus.getX(), focus.getY(), focus.getRight(), focus.getY(), thickness);
    graphics.drawLine(focus.getX(), focus.getBottom() - 1.0f,
                      focus.getRight(), focus.getBottom() - 1.0f, thickness);
}
}
