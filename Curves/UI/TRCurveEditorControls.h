#pragma once

#include "../../SimpleUIV2/Interaction/SimpleFocusVisibility.h"
#include "../../SimpleUIV2/Interaction/SimpleTextEditContract.h"
#include "../../SimpleUIV2/Style/SimpleV2LookAndFeel.h"

#include <JuceHeader.h>

namespace TR::Curves::UI
{
class CurveEditorButton : public juce::TextButton
{
public:
    using juce::TextButton::TextButton;

    void paintButton(juce::Graphics& g, bool highlighted, bool down) override
    {
        getLookAndFeel().drawButtonBackground(g, *this, findColour(buttonColourId),
                                              highlighted, down);
        getLookAndFeel().drawButtonText(g, *this, highlighted, down);
        SimpleUIV2::drawHorizontalFocus(g, *this);
    }

    void focusGained(FocusChangeType cause) override
    {
        SimpleUIV2::noteFocusCause(*this, cause);
        repaint();
    }

    void focusLost(FocusChangeType) override
    {
        SimpleUIV2::clearKeyboardFocusVisible(*this);
        repaint();
    }

    void mouseDown(const juce::MouseEvent& event) override
    {
        SimpleUIV2::clearKeyboardFocusVisible(*this);
        juce::TextButton::mouseDown(event);
    }
};

class CurveEditorSlider : public juce::Slider
{
public:
    using juce::Slider::Slider;

    void setTrackVisible(bool visible) noexcept
    {
        trackVisible = visible;
        repaint();
    }

    bool isTrackVisible() const noexcept { return trackVisible; }

    void paint(juce::Graphics& g) override
    {
        if (trackVisible && (getSliderStyle() == juce::Slider::LinearHorizontal
                             || getSliderStyle() == juce::Slider::LinearBar))
        {
            auto track = getLocalBounds().toFloat().reduced(4.0f, 0.0f);
            g.setColour(SimpleUIV2::simpleColour(
                SimpleUIV2::SimpleColourRole::divider, this)
                            .withAlpha(isEnabled() ? 1.0f : 0.52f));
            g.drawHorizontalLine(juce::roundToInt(track.getCentreY()),
                                 track.getX(), track.getRight());
        }
        juce::Slider::paint(g);
        SimpleUIV2::drawHorizontalFocus(g, *this);
    }

    void focusGained(FocusChangeType cause) override
    {
        SimpleUIV2::noteFocusCause(*this, cause);
        repaint();
    }

    void focusLost(FocusChangeType) override
    {
        SimpleUIV2::clearKeyboardFocusVisible(*this);
        repaint();
    }

    void mouseDown(const juce::MouseEvent& event) override
    {
        SimpleUIV2::clearKeyboardFocusVisible(*this);
        juce::Slider::mouseDown(event);
    }

private:
    bool trackVisible = false;
};

inline juce::Range<int> numericTokenRange(const juce::String& text)
{
    return SimpleUIV2::simpleNumericTokenRange(text);
}

class CurveNumericField final : public juce::Label
{
public:
    CurveNumericField()
    {
        setBorderSize({});
        setJustificationType(juce::Justification::centred);
        setEditable(true, true, false);
        setWantsKeyboardFocus(true);
        setInterceptsMouseClicks(true, false);
        setColour(juce::Label::backgroundColourId, juce::Colours::transparentBlack);
        setColour(juce::Label::outlineColourId, juce::Colours::transparentBlack);
        setColour(juce::Label::outlineWhenEditingColourId,
                  juce::Colours::transparentBlack);
        lookAndFeelChanged();
    }

    void configure(const juce::String& title, const juce::String& tooltip)
    {
        setTitle(title);
        setTooltip(tooltip);
    }

    void lookAndFeelChanged() override
    {
        setFont(SimpleUIV2::simpleTechnicalFont(
            SimpleUIV2::defaultTokens().type.auxiliary));
        setColour(juce::Label::textColourId,
                  SimpleUIV2::simpleColour(
                      SimpleUIV2::SimpleColourRole::secondaryText, this));
    }

protected:
    void editorShown(juce::TextEditor* textEditor) override
    {
        if (textEditor != nullptr)
        {
            SimpleUIV2::configureStableInlineEditor(*this, *textEditor);
            textEditor->setHighlightedRegion(
                SimpleUIV2::simpleNumericTokenRange(textEditor->getText()));
        }
        juce::Label::editorShown(textEditor);
    }
};

inline void configureNumericLabel(CurveNumericField& label,
                                  const juce::String& title,
                                  const juce::String& tooltip)
{
    label.configure(title, tooltip);
}

inline void paintNumericField(juce::Graphics& g, const juce::Component& owner,
                              const juce::Label& label)
{
    if (!label.isVisible() || label.getBounds().isEmpty()) return;
    const auto alpha = label.isEnabled() ? 1.0f : 0.38f;
    g.setColour(SimpleUIV2::simpleColour(
        SimpleUIV2::SimpleColourRole::surface, &owner).withAlpha(0.28f * alpha));
    g.fillRect(label.getBounds());
    g.setColour(SimpleUIV2::simpleColour(
        SimpleUIV2::SimpleColourRole::divider, &owner).withAlpha(alpha));
    g.drawRect(label.getBounds(), 1);
}
}
