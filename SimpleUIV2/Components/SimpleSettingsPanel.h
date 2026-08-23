#pragma once

#include "../Runtime/SimpleUiRuntime.h"
#include "SimpleConfirmationPanel.h"

#include <JuceHeader.h>
#include <functional>
#include <memory>

namespace TR::SimpleUIV2
{
class SimpleSettingsPanel final : public juce::Component
{
public:
    using Apply = std::function<void(const GlobalSettings&)>;

    SimpleSettingsPanel(GlobalSettings global,
                        juce::String supportUrl,
                        Apply preview,
                        Apply apply,
                        std::function<void()> cancel,
                        std::function<void()> close,
                        bool showSpectrumControls = false);

    void paint(juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;
    void mouseDown(const juce::MouseEvent&) override;
    bool keyPressed(const juce::KeyPress&) override;
    juce::Rectangle<int> contentPanelBounds() const noexcept { return panelBounds; }

private:
    void chooseStyle(VisualStyle style);
    void updateStyleButtons();
    void previewChanges();
    void dismiss();
    void openSupport();
    void openKoFi();
    void openExternalConfirmation(juce::String title, juce::String message,
                                  juce::String url);

    GlobalSettings global;
    juce::String supportUrl;
    Apply preview;
    Apply apply;
    std::function<void()> cancelAction;
    std::function<void()> close;
    bool committed = false;
    bool spectrumControlsVisible = false;
    juce::Rectangle<int> panelBounds;
    juce::Label title;
    juce::Label context;
    juce::Label styleLabel;
    juce::Label spectrumLabel;
    juce::TextButton closeButton { "X" };
    juce::TextButton light { "LIGHT" };
    juce::TextButton dark { "DARK" };
    juce::ToggleButton inputSpectrum { "INPUT SPECTRUM" };
    juce::ToggleButton outputSpectrum { "OUTPUT SPECTRUM" };
    juce::TextButton report { "GITHUB / REPORT ISSUE" };
    juce::TextButton koFi { "KO-FI / SUPPORT" };
    juce::TextButton cancel { "CANCEL" };
    juce::TextButton applyButton { "APPLY" };
    std::unique_ptr<SimpleConfirmationPanel> confirmation;
};
}
