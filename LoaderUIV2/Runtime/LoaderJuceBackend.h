#pragma once

#include "LoaderUiRuntime.h"
#include "../../SimpleUIV2/Runtime/SimpleJuceBackend.h"

#include <array>

namespace TR::LoaderUIV2
{
class LoaderJuceBackend : public SimpleUIV2::SimpleJuceBackend
{
public:
    ~LoaderJuceBackend() override = default;

    virtual LoaderUiInstanceState readLoaderUiInstanceState() const = 0;
    virtual void writeLoaderUiInstanceState(const LoaderUiInstanceState& state) = 0;
    virtual std::array<ScopeStatus, 4> scopeStatuses() const = 0;
    virtual LoaderSignatureSnapshot signatureSnapshot(ScopeId) const { return {}; }
    virtual bool canAcceptAssetDrop(ScopeId, const juce::StringArray&) const { return false; }
    virtual bool loadDroppedAsset(ScopeId, const juce::StringArray&) { return false; }

    SimpleUIV2::UiInstanceState readUiInstanceState() const final
    {
        const auto loaderState = readLoaderUiInstanceState();
        SimpleUIV2::UiInstanceState state;
        state.selectedTask = loaderState.selectedTask;
        state.surface = loaderState.surface;
        return state;
    }

    void writeUiInstanceState(const SimpleUIV2::UiInstanceState& state) final
    {
        auto loaderState = readLoaderUiInstanceState();
        loaderState.selectedTask = state.selectedTask;
        loaderState.surface = state.surface;
        writeLoaderUiInstanceState(loaderState);
    }
};
}
