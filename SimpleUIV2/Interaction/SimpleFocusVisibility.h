#pragma once

#include "../Style/SimpleV2LookAndFeel.h"

#include <JuceHeader.h>

namespace TR::SimpleUIV2
{
// Focus is a navigation aid, not a persistent selection state.  Components
// store the input modality locally so a mouse click never leaves the shared
// focus keylines behind.
inline const juce::Identifier keyboardFocusVisibleProperty { "trKeyboardFocusVisible" };

inline void noteFocusCause(juce::Component& component,
                           juce::Component::FocusChangeType cause)
{
    component.getProperties().set(keyboardFocusVisibleProperty,
                                  cause == juce::Component::focusChangedByTabKey);
    component.repaint();
}

inline void noteKeyboardInteraction(juce::Component& component)
{
    component.getProperties().set(keyboardFocusVisibleProperty, true);
    component.repaint();
}

inline void clearKeyboardFocusVisible(juce::Component& component)
{
    component.getProperties().set(keyboardFocusVisibleProperty, false);
    component.repaint();
}

inline bool shouldPaintKeyboardFocus(const juce::Component& component)
{
    return component.hasKeyboardFocus(true)
        && static_cast<bool>(component.getProperties()
                                 .getWithDefault(keyboardFocusVisibleProperty, false));
}

inline void drawHorizontalFocus(juce::Graphics& g, const juce::Component& component)
{
    if (!shouldPaintKeyboardFocus(component)) return;
    g.setColour(simpleColour(SimpleColourRole::focus, &component));
    const auto thickness = static_cast<float>(
        defaultTokens().interaction.focusRingWidth);
    const auto bounds = component.getLocalBounds().toFloat().reduced(2.0f);
    g.drawLine(bounds.getX(), bounds.getY(), bounds.getRight(), bounds.getY(), thickness);
    g.drawLine(bounds.getX(), bounds.getBottom(), bounds.getRight(), bounds.getBottom(), thickness);
}
}
