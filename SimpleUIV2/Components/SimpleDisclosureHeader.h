#pragma once

#include "../Style/SimpleTokens.h"
#include "../Style/SimpleV2LookAndFeel.h"
#include "../Interaction/SimpleFocusVisibility.h"

#include <JuceHeader.h>

namespace TR::SimpleUIV2
{
// Shared compound-task header for narrow editors.  While a client presents an
// unavailable section, its constraint is announced in the accessibility tree
// and the action remains inert.  Contextual clients may instead hide the whole
// module (and explicitly remove it from accessibility), as EQ-TR does outside
// Bell filters.
class SimpleDisclosureHeader final : public juce::TextButton
{
public:
    SimpleDisclosureHeader()
        : juce::TextButton("Compact section")
    {
        setClickingTogglesState(true);
        setAccessible(true);
        setWantsKeyboardFocus(true);
    }

    void setContent(const juce::String& title, const juce::String& summary,
                    bool available, bool expanded, bool active = false)
    {
        sectionTitle = title;
        sectionSummary = summary;
        sectionAvailable = available;
        sectionActive = active;
        setEnabled(true);
        setToggleState(available && expanded, juce::dontSendNotification);
        setButtonText(title + "  " + summary);
        setTitle("Toggle " + title.toLowerCase() + " controls");
        const auto state = available ? (expanded ? "expanded" : "collapsed") : "unavailable";
        setDescription(title + " controls, " + summary + ", " + state);
        setTooltip(getDescription());
        repaint();
    }

    void paintButton(juce::Graphics& g, bool highlighted, bool down) override
    {
        const auto bounds = getLocalBounds().toFloat().reduced(0.5f);
        const auto divider = simpleColour(SimpleColourRole::divider, this);
        const auto surface = simpleColour(SimpleColourRole::surface, this);
        const auto textColour = simpleColour(
            sectionAvailable ? (sectionActive ? SimpleColourRole::accent
                                              : SimpleColourRole::text)
                             : SimpleColourRole::secondaryText, this);
        if (getToggleState() || highlighted || down)
        {
            g.setColour(surface.withAlpha(getToggleState() ? 0.72f : 0.42f));
            g.fillRect(bounds);
        }
        g.setColour(divider);
        g.drawRect(bounds, 1.0f);

        auto textArea = getLocalBounds().reduced(10, 0);
        auto disclosure = textArea.removeFromRight(18);
        const auto titleWidth = juce::jlimit(58, 132, 18 + sectionTitle.length() * 7);
        auto titleArea = textArea.removeFromLeft(titleWidth);
        g.setFont(simpleTechnicalFont(defaultTokens().type.selectorMetadata, true));
        g.setColour(textColour);
        g.drawFittedText(sectionTitle, titleArea, juce::Justification::centredLeft, 1, 0.78f);
        g.setFont(simpleTechnicalFont(defaultTokens().type.auxiliary));
        g.setColour(textColour.withAlpha(sectionAvailable ? 0.82f : 0.58f));
        g.drawFittedText(sectionSummary, textArea, juce::Justification::centredRight, 1, 0.66f);
        g.setFont(simpleTechnicalFont(defaultTokens().type.functional, true));
        g.drawText(sectionAvailable ? (getToggleState() ? juce::String::fromUTF8("\xe2\x96\xb4")
                                                        : juce::String::fromUTF8("\xe2\x96\xbe"))
                                    : juce::String::fromUTF8("\xe2\x80\x94"),
                   disclosure, juce::Justification::centred);

        if (shouldPaintKeyboardFocus(*this))
        {
            g.setColour(simpleColour(SimpleColourRole::focus, this));
            auto focusBounds = getLocalBounds().reduced(4, 3);
            focusBounds.setWidth(juce::jmin(focusBounds.getWidth(), titleWidth + 18));
            const auto thickness = static_cast<float>(
                defaultTokens().interaction.focusRingWidth);
            const auto left = static_cast<float>(focusBounds.getX());
            const auto right = static_cast<float>(focusBounds.getRight());
            g.drawLine(left, static_cast<float>(focusBounds.getY()), right,
                       static_cast<float>(focusBounds.getY()), thickness);
            g.drawLine(left, static_cast<float>(focusBounds.getBottom()), right,
                       static_cast<float>(focusBounds.getBottom()), thickness);
        }
    }

    void focusGained(FocusChangeType cause) override { noteFocusCause(*this, cause); }
    void focusLost(FocusChangeType) override { clearKeyboardFocusVisible(*this); }
    void mouseDown(const juce::MouseEvent& event) override
    {
        clearKeyboardFocusVisible(*this);
        juce::TextButton::mouseDown(event);
    }
    bool keyPressed(const juce::KeyPress& key) override
    {
        noteKeyboardInteraction(*this);
        return juce::TextButton::keyPressed(key);
    }

private:
    juce::String sectionTitle;
    juce::String sectionSummary;
    bool sectionAvailable = true;
    bool sectionActive = false;
};
}
