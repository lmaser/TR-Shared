#pragma once

#include "../Audio/SimpleSpectrumStyle.h"
#include "SimpleChoiceSelector.h"
#include "SimpleRailValueControl.h"

#include <JuceHeader.h>

#include <functional>
#include <vector>

namespace TR::SimpleUIV2
{
class SimpleSpectrumSettingsPopover final : public juce::Component
{
public:
    SimpleSpectrumSettingsPopover();

    void setState(const SpectrumDisplayState&);
    const SpectrumDisplayState& state() const noexcept { return current; }
    std::vector<juce::Component*> keyboardFocusOrder();

    std::function<void(const SpectrumDisplayState&)> onStateChanged;
    std::function<void()> onDismiss;

    void paint(juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;

private:
    void controlChanged();

    SpectrumDisplayState current;
    bool suppressCallbacks = false;
    juce::Label title, context, viewLabel, paletteLabel, tiltLabel;
    SimpleChoiceSelector view { "VIEW" }, palette { "PALETTE" };
    SimpleRailValueControl tilt;
    juce::TextButton close;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SimpleSpectrumSettingsPopover)
};
}
