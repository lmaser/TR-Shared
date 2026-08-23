#pragma once

#include "../Contract/SimplePluginDefinition.h"
#include "../Runtime/SimpleJuceBackend.h"
#include "../Interaction/SimpleFocusVisibility.h"
#include "../Interaction/SimpleTextEditContract.h"

#include <JuceHeader.h>
#include <functional>
#include <vector>

namespace TR::SimpleUIV2
{
enum class ControlPresentation { macro, contextualRotary, row, globalRail, detail, compact, panel };

struct SimpleControlCallbacks
{
    std::function<void(const std::string&)> openInspector;
    std::function<void(const std::string&)> openPrompt;
    std::function<void(const std::string&)> invokeContextualAction;
    std::function<void(juce::Component&)> revealFocusedControl;
    std::function<void(const juce::String&)> setMacroName;
};

class SimpleDescriptorControl final : public juce::Component
{
public:
    SimpleDescriptorControl(const SimpleControlSpec&, SimpleJuceBackend&, ControlPresentation,
                            SimpleControlCallbacks = {});
    ~SimpleDescriptorControl() override = default;

    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    bool keyPressed(const juce::KeyPress&) override;
    void focusGained(FocusChangeType) override;
    void focusLost(FocusChangeType) override;
    void focusOfChildComponentChanged(FocusChangeType) override;
    void enablementChanged() override;
    void refresh();
    void setDisplayLabelOverride(const juce::String& label);
    void setRotaryDiameter(int diameter);
    void setRotaryTextOnRight(bool enabled);
    void setRowDividerVisible(bool visible);
    void setSemanticAvailable(bool available);
    void setModulationFeedback(bool assigned, float baseNormalised,
                               float effectiveNormalised);
    bool isSemanticallyAvailable() const noexcept { return semanticAvailable; }
    bool usesRowDivider() const noexcept;
    // Backward-compatible macro API. New workbenches use setRotaryDiameter().
    void setMacroDiameter(int diameter);
    void setPresentation(ControlPresentation);
    const std::string& activeParameterId() const noexcept { return boundParameterId; }
    juce::String displayLabel() const { return name.getText(); }
    juce::String displayValue() const;
    int preferredRotarySideCaptionWidth() const;

    static float meterPositionForGain(float gain) noexcept;
    juce::Rectangle<int> meterRailBounds() const noexcept;

    const SimpleControlSpec spec;

private:
    void createRouteButton();
    void openDetail();
    void invokeContextualAction();
    void updateTooltips();
    void updateValue();
    void updateValuePolicy();
    void updateResolvedLabel();
    void rebindParameterIfNeeded();
    void configureToggleBinding();
    void repaintFocusIndicator();
    bool adjustFromKeyboard(const juce::KeyPress&);
    void writeMusicalState(double);
    void showChoiceMenu();
    void writeChoiceSelection(int);
    int selectedChoiceIndex() const noexcept;
    bool usesContextualChoices() const noexcept;
    void writeInlineToggleMusicalState(bool);
    void writeInlineChoiceMusicalState(int);
    void writeCompositePairChoice(int);
    void commitMacroNameEdit();
    void cancelMacroNameEdit();
    void commitValueEdit(bool refreshAfterCommit = true);
    void cancelValueEdit();
    CompositePairState compositePairState() const noexcept;
    float meterLevel() const noexcept;
    juce::Rectangle<int> rowSliderBounds() const noexcept;
    int modulationStepCount() const noexcept;
    void paintLinearModulationFeedback(juce::Graphics&) const;
    void paintRotaryModulationFeedback(juce::Graphics&) const;

    SimpleJuceBackend& backend;
    ControlPresentation presentation;
    SimpleControlCallbacks callbacks;
    std::string boundParameterId;
    juce::RangedAudioParameter* parameter = nullptr;
    juce::RangedAudioParameter* compositeFirstParameter = nullptr;
    juce::RangedAudioParameter* compositeSecondParameter = nullptr;
    juce::RangedAudioParameter* inlineChoiceParameter = nullptr;
    juce::Label name;
    juce::String displayLabelOverride;
    SimpleTextEditContract macroNameEdit;
    juce::Label value;
    SimpleTextEditContract valueEdit;
    std::unique_ptr<juce::Slider> slider;
    std::unique_ptr<juce::ToggleButton> toggle;
    std::unique_ptr<juce::ToggleButton> secondaryToggle;
    std::unique_ptr<juce::ToggleButton> inlineToggle;
    std::vector<std::unique_ptr<juce::TextButton>> inlineChoiceButtons;
    std::vector<std::unique_ptr<juce::TextButton>> segmentButtons;
    std::unique_ptr<juce::TextButton> choiceMenuButton;
    std::unique_ptr<juce::TextButton> action;
    std::unique_ptr<juce::TextButton> commandButton;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sliderAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> buttonAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> secondaryButtonAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> inlineToggleAttachment;
    bool updatingValue = false;
    bool userIsInteracting = false;
    float displayedMeter = 0.0f;
    float heldMeter = 0.0f;
    int meterHoldFrames = 0;
    int clipHoldFrames = 0;
    int rotaryDiameter = 0;
    bool rotaryTextOnRight = false;
    bool rowDividerVisible = true;
    bool semanticAvailable = true;
    bool modulationAssigned = false;
    float modulationBase = 0.0f;
    float modulationEffective = 0.0f;
};
}
