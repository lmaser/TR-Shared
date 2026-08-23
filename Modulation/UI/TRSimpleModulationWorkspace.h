#pragma once

#include "TRModulationWorkspace.h"
#include "../../SimpleUIV2/Runtime/SimpleEditorHost.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <vector>

namespace TR::Modulation::UI
{
struct SimpleWorkspaceCallbacks
{
    std::function<State()> readState;
    std::function<std::uint64_t()> readGeneration;
    std::function<std::array<float, macroCount>()> readMacroValues;
    std::function<void(int, float)> writeMacroValue;
    std::function<bool(const State&)> writeState;
    std::function<SourceCapabilities()> readSourceCapabilities;
    std::function<Runtime::TelemetrySnapshot()> readTelemetry;
    // Mutates only presentation availability. Returning true refreshes the
    // destination catalogue without changing serialized routes.
    std::function<bool(std::vector<DestinationOption>&)> refreshDestinationOptions;
    std::function<std::vector<MotionRecipeOption>()> readMotionRecipeOptions;
    std::function<bool(const juce::String&, int)> installMotionRecipe;
};

struct SidechainWorkspaceCallbacks
{
    bool supported = false;
    std::function<bool()> readEnabled;
    std::function<void(bool)> writeEnabled;
    std::string optionsPromptId;
    juce::String tooltip;
    std::vector<std::string> contextLabels;
    std::function<int()> readContextIndex;
    std::function<void(int)> writeContextIndex;
    std::function<bool(int)> readEnabledForContext;
    std::function<void(int, bool)> writeEnabledForContext;
    std::function<std::string(int)> optionsPromptIdForContext;
};

class ModulationUiBackend
{
public:
    virtual ~ModulationUiBackend() = default;
    virtual State modulationState() const = 0;
    virtual std::uint64_t modulationStateGeneration() const noexcept = 0;
    virtual std::array<float, macroCount> modulationMacroValues() const noexcept = 0;
    virtual void setModulationMacroValue(int macro, float value) = 0;
    virtual bool setModulationState(const State&) = 0;
    virtual SourceCapabilities modulationSourceCapabilities() const noexcept = 0;
    virtual Runtime::TelemetrySnapshot modulationTelemetry() const noexcept = 0;
    virtual bool refreshModulationDestinationOptions(std::vector<DestinationOption>&)
    {
        return false;
    }
    virtual std::vector<MotionRecipeOption> modulationRecipeOptions() const { return {}; }
    virtual bool installModulationRecipe(const juce::String&, int) { return false; }
    virtual SidechainWorkspaceCallbacks sidechainWorkspaceCallbacks() { return {}; }
};

inline SimpleWorkspaceCallbacks workspaceCallbacks(ModulationUiBackend& backend)
{
    return {
        [&backend] { return backend.modulationState(); },
        [&backend] { return backend.modulationStateGeneration(); },
        [&backend] { return backend.modulationMacroValues(); },
        [&backend](int macro, float value) { backend.setModulationMacroValue(macro, value); },
        [&backend](const State& state) { return backend.setModulationState(state); },
        [&backend] { return backend.modulationSourceCapabilities(); },
        [&backend] { return backend.modulationTelemetry(); },
        [&backend](std::vector<DestinationOption>& options)
        {
            return backend.refreshModulationDestinationOptions(options);
        },
        [&backend] { return backend.modulationRecipeOptions(); },
        [&backend](const juce::String& id, int macro)
        {
            return backend.installModulationRecipe(id, macro);
        }
    };
}

inline SidechainWorkspaceCallbacks singleSidechainCallbacks(
    juce::AudioProcessorValueTreeState& parameters,
    const juce::String& parameterId,
    std::string optionsPromptId,
    juce::String tooltip)
{
    return {
        true,
        [&parameters, parameterId]
        {
            const auto* value = parameters.getRawParameterValue(parameterId);
            return value != nullptr && value->load(std::memory_order_relaxed) > 0.5f;
        },
        [&parameters, parameterId](bool enabled)
        {
            if (auto* parameter = parameters.getParameter(parameterId))
                parameter->setValueNotifyingHost(enabled ? 1.0f : 0.0f);
        },
        std::move(optionsPromptId),
        std::move(tooltip)
    };
}

class SimpleModulationWorkspace final
    : public SimpleUIV2::SimpleAuxiliaryWorkspace
{
public:
    SimpleModulationWorkspace(SimpleWorkspaceCallbacks,
                              std::vector<DestinationOption>,
                              SidechainWorkspaceCallbacks = {});

    juce::String headerButtonText() const override { return "MACROS"; }
    juce::Point<int> preferredEditorSize() const override
    {
        return ModulationWorkspace::preferredEditorSize();
    }
    int primaryHeaderActionGuideX() const override
    {
        return workspace.getX() + workspace.primaryHeaderActionGuideX();
    }
    void refreshWorkspace() override;
    void focusMacro(int) override;
    void resized() override;
    std::array<float, 8> macroValues() const override;
    std::array<juce::String, 8> macroNames() const override;
    void openMotionRecipeSelector() { workspace.openMotionRecipeSelector(); }
    void setSelectorSearchText(const juce::String& text) { workspace.setSelectorSearchText(text); }
    int visibleSelectorChoiceCount() const noexcept { return workspace.visibleSelectorChoiceCount(); }
    bool chooseVisibleSelectorItem(int index) { return workspace.chooseVisibleSelectorItem(index); }

private:
    SimpleWorkspaceCallbacks callbacks;
    SidechainWorkspaceCallbacks sidechainCallbacks;
    std::vector<DestinationOption> destinationOptions;
    ModulationWorkspace workspace;
    ModulationTextButton sidechainButton { "SIDECHAIN" };
    ModulationTextButton sidechainOptionsButton { "OPTIONS" };
    std::vector<std::unique_ptr<ModulationTextButton>> sidechainContextButtons;
    int displayedContextIndex = 0;
    std::uint64_t displayedGeneration = 0;
    mutable std::array<float, 8> cachedMacroValues {};
    mutable std::array<juce::String, 8> cachedMacroNames {};
};
}
