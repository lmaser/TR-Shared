#pragma once

#include "../Interaction/SimpleFocusVisibility.h"
#include "../Style/SimpleTokens.h"
#include "../Style/SimpleV2LookAndFeel.h"

#include <JuceHeader.h>
#include <functional>

namespace TR::SimpleUIV2
{
// Shared state tab contract. Selection, processing state and keyboard focus
// are deliberately orthogonal. Processing state changes the complete surface,
// border and content contrast; it must never add local glyphs or marker bars
// that can be mistaken for clipping, separators or keyboard focus.
class SimpleStateTab : public juce::Button
{
public:
    explicit SimpleStateTab(juce::String accessibleName)
        : juce::Button(std::move(accessibleName))
    {
        setClickingTogglesState(true);
        setWantsKeyboardFocus(true);
        setAccessible(true);
    }

    void setContent(juce::String visibleLabel, juce::String semanticName)
    {
        label = std::move(visibleLabel);
        descriptionName = std::move(semanticName);
        updateSemantics();
        repaint();
    }

    void setIdentityColour(juce::Colour colour) { identity = colour; repaint(); }
    void setProcessingEnabled(bool enabled)
    {
        if (processingEnabled == enabled) return;
        processingEnabled = enabled;
        updateSemantics();
        repaint();
    }
    bool isProcessingEnabled() const noexcept { return processingEnabled; }
    std::function<void()> onToggleProcessing;

    void paintButton(juce::Graphics& g, bool highlighted, bool down) override
    {
        const auto bounds = getLocalBounds().toFloat().reduced(0.5f);
        const auto selected = getToggleState();
        const auto background = simpleColour(SimpleColourRole::background, this);
        const auto surface = simpleColour(SimpleColourRole::surface, this);
        const auto foreground = simpleColour(SimpleColourRole::text, this);
        const auto secondary = simpleColour(SimpleColourRole::secondaryText, this);
        const auto divider = simpleColour(SimpleColourRole::divider, this);

        const auto disabledSelection = foreground.interpolatedWith(surface, 0.58f);
        auto fill = selected ? (processingEnabled ? foreground : disabledSelection)
                             : ((highlighted || down) ? surface : background);
        if (down && selected) fill = fill.interpolatedWith(surface, 0.14f);
        g.setColour(fill);
        g.fillRect(bounds);
        const auto border = selected ? fill
            : (processingEnabled ? identity : divider.withAlpha(0.58f));
        g.setColour(border);
        g.drawRect(bounds, 1.0f);

        const auto labelColour = selected
            ? background.withAlpha(processingEnabled ? 1.0f : 0.76f)
            : (processingEnabled ? foreground : secondary.withAlpha(0.68f));
        g.setColour(labelColour);
        g.setFont(simpleTechnicalFont(defaultTokens().type.functional, true));
        g.drawFittedText(label, getLocalBounds().reduced(6, 3),
                         juce::Justification::centred, 1, 0.78f);

        if (shouldPaintKeyboardFocus(*this))
        {
            g.setColour(simpleColour(SimpleColourRole::focus, this));
            const auto focus = getLocalBounds().reduced(3, 3).toFloat();
            const auto thickness = static_cast<float>(defaultTokens().interaction.focusRingWidth);
            g.drawLine(focus.getX(), focus.getY(), focus.getRight(), focus.getY(), thickness);
            g.drawLine(focus.getX(), focus.getBottom(), focus.getRight(), focus.getBottom(), thickness);
        }
    }

    void focusGained(FocusChangeType cause) override { noteFocusCause(*this, cause); }
    void focusLost(FocusChangeType) override { clearKeyboardFocusVisible(*this); }

    void mouseDown(const juce::MouseEvent& event) override
    {
        clearKeyboardFocusVisible(*this);
        if (event.mods.isPopupMenu())
        {
            popupInteraction = true;
            if (onToggleProcessing) onToggleProcessing();
            return;
        }
        popupInteraction = false;
        juce::Button::mouseDown(event);
    }

    void mouseUp(const juce::MouseEvent& event) override
    {
        if (popupInteraction || event.mods.isPopupMenu())
        {
            popupInteraction = false;
            return;
        }
        juce::Button::mouseUp(event);
    }

    bool keyPressed(const juce::KeyPress& key) override
    {
        noteKeyboardInteraction(*this);
        if (key.getTextCharacter() == 'e' || key.getTextCharacter() == 'E')
        {
            if (onToggleProcessing) onToggleProcessing();
            return true;
        }
        return juce::Button::keyPressed(key);
    }

private:
    void updateSemantics()
    {
        const auto state = processingEnabled ? "enabled" : "disabled";
        const auto semanticText = descriptionName + ", " + state
                                + ". Click to select; right click or press E to toggle processing.";
        setTitle("Select " + descriptionName);
        setDescription(semanticText);
        setTooltip(semanticText);
    }

    juce::String label;
    juce::String descriptionName;
    juce::Colour identity { juce::Colours::transparentBlack };
    bool processingEnabled = false;
    bool popupInteraction = false;
};
}
