#pragma once

#include "LoaderJuceBackend.h"

#include <JuceHeader.h>
#include <memory>

namespace TR::SimpleUIV2
{
class SimpleAuxiliaryWorkspace;
}

namespace TR::LoaderUIV2
{
class LoaderEditorHost final : public juce::AudioProcessorEditor,
                               public juce::FileDragAndDropTarget,
                               private juce::Timer
{
public:
    LoaderEditorHost(juce::AudioProcessor& processor,
                     const LoaderPluginDefinition& definition,
                     std::unique_ptr<LoaderJuceBackend> backend,
                     std::unique_ptr<SimpleUIV2::SimpleAuxiliaryWorkspace> auxiliaryWorkspace = {},
                     std::unique_ptr<SimpleUIV2::SimpleAuxiliaryWorkspace> signatureWorkspace = {});
    ~LoaderEditorHost() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragEnter(const juce::StringArray& files, int x, int y) override;
    void fileDragMove(const juce::StringArray& files, int x, int y) override;
    void fileDragExit(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

private:
    class Impl;
    std::unique_ptr<Impl> impl;
    void timerCallback() override;
};
}
