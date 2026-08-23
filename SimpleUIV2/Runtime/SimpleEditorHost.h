#pragma once

#include "SimpleJuceBackend.h"

#include <functional>
#include <memory>

namespace TR::SimpleUIV2
{
class SimpleAuxiliaryWorkspace : public juce::Component
{
public:
    ~SimpleAuxiliaryWorkspace() override = default;
    std::function<void()> onCloseRequested;
    std::function<void(const std::string&)> onPromptRequested;
    virtual juce::String headerButtonText() const = 0;
    virtual juce::Point<int> preferredEditorSize() const { return {}; }
    virtual int primaryHeaderActionGuideX() const { return -1; }
    virtual void refreshWorkspace() = 0;
    virtual bool canOpenContext(int) const { return false; }
    virtual bool beginContext(int) { return false; }
    virtual void focusMacro(int) {}
    virtual std::array<float, 8> macroValues() const { return {}; }
    virtual std::array<juce::String, 8> macroNames() const { return {}; }
};

class SimpleEditorHost final : public juce::AudioProcessorEditor,
                               private juce::Timer
{
public:
    SimpleEditorHost(juce::AudioProcessor& processor,
                     const SimplePluginDefinition& definition,
                     std::unique_ptr<SimpleJuceBackend> backend,
                     std::unique_ptr<SimpleAuxiliaryWorkspace> auxiliaryWorkspace = {});
    ~SimpleEditorHost() override;

    void paint(juce::Graphics& graphics) override;
    void resized() override;

private:
    class Impl;
    std::unique_ptr<Impl> impl;
    void timerCallback() override;
};
}
