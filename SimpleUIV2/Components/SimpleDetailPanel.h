#pragma once

#include "SimpleDescriptorControl.h"

#include <JuceHeader.h>
#include <functional>

namespace TR::SimpleUIV2
{
enum class SimpleDetailPanelLayout
{
    contentSized,
    editorInset
};

class SimpleDetailPanel final : public juce::Component
{
public:
    SimpleDetailPanel(SimpleJuceBackend&, juce::String title, std::vector<SimpleGroupSpec>,
                      SimpleControlCallbacks, std::function<void()> closeAction,
                      SimpleDetailPanelLayout = SimpleDetailPanelLayout::contentSized,
                      int editorInset = 20);
    ~SimpleDetailPanel() override = default;

    void paint(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress&) override;
    void refresh(const ParameterSnapshot&);
    juce::Rectangle<int> contentPanelBounds() const noexcept { return panelBounds; }

private:
    struct GroupView
    {
        std::unique_ptr<juce::Label> label;
        std::vector<std::unique_ptr<SimpleDescriptorControl>> controls;
        bool showLabel = true;
    };

    void close();
    void layoutContent();

    SimpleJuceBackend& backend;
    juce::String panelTitle;
    std::vector<SimpleGroupSpec> specs;
    SimpleControlCallbacks callbacks;
    std::function<void()> closeAction;
    juce::Label title;
    juce::TextButton closeButton { "X" };
    juce::TextButton doneButton { "DONE" };
    juce::Viewport viewport;
    juce::Component content;
    std::vector<GroupView> groups;
    juce::Rectangle<int> panelBounds;
    SimpleDetailPanelLayout panelLayout = SimpleDetailPanelLayout::contentSized;
    int panelInset = 20;
};
}
