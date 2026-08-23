#pragma once

#include "../Preset/TRPresetManager.h"
#include "../Interaction/SimpleTextEditContract.h"
#include "SimpleConfirmationPanel.h"

#include <JuceHeader.h>
#include <functional>
#include <memory>
#include <vector>

namespace TR::SimpleUIV2
{
class SimplePresetBrowser final : public juce::Component
{
public:
    SimplePresetBrowser(TRPresetManager& manager,
                        std::function<void()> onChanged,
                        std::function<void()> onClose);

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    bool keyPressed(const juce::KeyPress&) override;
    juce::Rectangle<int> contentPanelBounds() const noexcept { return panelBounds; }

private:
    void rebuild();
    void run(const juce::Result& result, const juce::String& success);
    void runWithReplaceOffer(const juce::Result& result, const juce::String& success,
                             std::function<juce::Result()> replaceAction);
    void chooseImport();
    void chooseExport();
    void commitPresetNameEdit();
    void cancelPresetNameEdit();

    TRPresetManager& manager;
    std::function<void()> changed;
    std::function<void()> close;
    juce::Rectangle<int> panelBounds;
    juce::Label title;
    juce::Label factoryLabel;
    juce::Label userLabel;
    juce::Label status;
    SimpleFieldTextEditor search;
    SimpleFocusTextEditor name;
    SimpleTextEditContract presetNameEdit;
    juce::TextButton closeButton { "X" };
    juce::TextButton previous;
    juce::TextButton next;
    juce::TextButton save { "SAVE AS" };
    juce::TextButton rename { "RENAME" };
    juce::TextButton remove { "DELETE" };
    juce::TextButton importButton { "IMPORT" };
    juce::TextButton exportButton { "EXPORT" };
    juce::TextButton reveal { "FOLDER" };
    juce::Viewport viewport;
    juce::Component list;
    std::vector<std::unique_ptr<juce::TextButton>> presetButtons;
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<SimpleConfirmationPanel> confirmation;
};
}
