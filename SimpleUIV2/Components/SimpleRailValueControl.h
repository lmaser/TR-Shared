#pragma once

#include "SimpleInlineValueReadout.h"

#include <JuceHeader.h>

#include <cmath>
#include <functional>

namespace TR::SimpleUIV2
{
// Canonical continuous control for specialist workspaces: one rail and one
// stable, unboxed value readout. The native JUCE text-box dialect is never
// exposed.
class SimpleRailValueControl final : public juce::Component
{
public:
    SimpleRailValueControl()
    {
        setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);
        slider.setSliderStyle(juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        slider.setWantsKeyboardFocus(true);
        slider.onValueChange = [this]
        {
            syncReadout();
            if (onValueChange) onValueChange();
        };
        addAndMakeVisible(slider);

        readout.setValueJustification(juce::Justification::centredRight);
        readout.setCommitContract(
            [this](const juce::String& text)
            {
                const auto value = slider.getValueFromText(text);
                if (!std::isfinite(value)) return false;
                slider.setValue(value, juce::sendNotificationSync);
                return true;
            },
            [this](const juce::String& text)
            {
                return slider.getTextFromValue(slider.getValueFromText(text));
            });
        addAndMakeVisible(readout);
    }

    void setRange(double minimum, double maximum, double interval = 0.0)
    {
        slider.setRange(minimum, maximum, interval);
        syncReadout();
    }

    void setValue(double value, juce::NotificationType notification)
    {
        slider.setValue(value, notification);
        syncReadout();
    }

    double getValue() const noexcept { return slider.getValue(); }
    void setSkewFactorFromMidPoint(double value) { slider.setSkewFactorFromMidPoint(value); }
    void setNumDecimalPlacesToDisplay(int places)
    {
        slider.setNumDecimalPlacesToDisplay(places);
        syncReadout();
    }
    void setTextValueSuffix(const juce::String& suffix)
    {
        slider.setTextValueSuffix(suffix);
        syncReadout();
    }
    void setControlTitle(const juce::String& title)
    {
        setTitle(title);
        slider.setTitle(title);
        readout.setTitle(title + " value");
        readout.setValueTooltip("Enter " + title.toLowerCase());
    }

    void setReadoutWidth(int width)
    {
        readoutWidth = juce::jmax(48, width);
        resized();
    }

    void enablementChanged() override
    {
        slider.setEnabled(isEnabled());
        readout.setEnabled(isEnabled());
    }

    void paint(juce::Graphics& graphics) override
    {
        auto rail = slider.getBounds().toFloat().reduced(4.0f, 0.0f);
        graphics.setColour(simpleColour(SimpleColourRole::divider, this)
                               .withAlpha(isEnabled() ? 1.0f : 0.52f));
        graphics.drawHorizontalLine(juce::roundToInt(rail.getCentreY()),
                                    rail.getX(), rail.getRight());
    }

    void resized() override
    {
        auto area = getLocalBounds();
        readout.setBounds(area.removeFromRight(juce::jmin(readoutWidth, area.getWidth() / 2)));
        area.removeFromRight(8);
        slider.setBounds(area);
    }

    std::function<void()> onValueChange;

private:
    void syncReadout() { readout.setText(slider.getTextFromValue(slider.getValue())); }

    juce::Slider slider;
    SimpleInlineValueReadout readout;
    int readoutWidth = 74;
};
}
