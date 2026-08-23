#include "TRSimpleModulationWorkspace.h"

namespace TR::Modulation::UI
{
SimpleModulationWorkspace::SimpleModulationWorkspace(
    SimpleWorkspaceCallbacks nextCallbacks,
    std::vector<DestinationOption> destinations,
    SidechainWorkspaceCallbacks nextSidechainCallbacks)
    : callbacks(std::move(nextCallbacks)),
      sidechainCallbacks(std::move(nextSidechainCallbacks)),
      destinationOptions(std::move(destinations)),
      workspace({
          [this]
          {
              if (onCloseRequested) onCloseRequested();
          },
          [this](int macro, float value)
          {
              if (callbacks.writeMacroValue) callbacks.writeMacroValue(macro, value);
          },
          [this](const State& state)
          {
              if (callbacks.writeState && callbacks.writeState(state)
                  && callbacks.readGeneration)
                  displayedGeneration = callbacks.readGeneration();
          },
          [this](const juce::String& recipeId, int macroOneBased)
          {
              if (!callbacks.installMotionRecipe
                  || !callbacks.installMotionRecipe(recipeId, macroOneBased))
                  return false;
              if (callbacks.readState)
              {
                  const auto state = callbacks.readState();
                  workspace.setState(state);
                  for (int i = 0; i < macroCount; ++i)
                      cachedMacroNames[static_cast<std::size_t>(i)] =
                          state.macros[static_cast<std::size_t>(i)].name;
              }
              if (callbacks.readGeneration)
                  displayedGeneration = callbacks.readGeneration();
              return true;
          } })
{
    sidechainButton.setComponentID("macros-sidechain-toggle");
    sidechainButton.setClickingTogglesState(false);
    sidechainButton.setTooltip(sidechainCallbacks.tooltip.isEmpty()
                                   ? "Enable the plugin sidechain"
                                   : sidechainCallbacks.tooltip);
    sidechainButton.onClick = [this]
    {
        if (sidechainCallbacks.readEnabledForContext
            && sidechainCallbacks.writeEnabledForContext)
        {
            const bool enabled = sidechainCallbacks.readEnabledForContext(displayedContextIndex);
            sidechainCallbacks.writeEnabledForContext(displayedContextIndex, !enabled);
        }
        else if (sidechainCallbacks.readEnabled && sidechainCallbacks.writeEnabled)
            sidechainCallbacks.writeEnabled(!sidechainCallbacks.readEnabled());
    };
    sidechainOptionsButton.setComponentID("macros-sidechain-options");
    sidechainOptionsButton.setTooltip("Open plugin-specific sidechain options");
    sidechainOptionsButton.onClick = [this]
    {
        if (onPromptRequested)
        {
            const auto promptId = sidechainCallbacks.optionsPromptIdForContext
                                      ? sidechainCallbacks.optionsPromptIdForContext(displayedContextIndex)
                                      : sidechainCallbacks.optionsPromptId;
            if (!promptId.empty()) onPromptRequested(promptId);
        }
    };
    for (std::size_t index = 0; index < sidechainCallbacks.contextLabels.size(); ++index)
    {
        auto button = std::make_unique<ModulationTextButton>(
            sidechainCallbacks.contextLabels[index]);
        button->setComponentID("macros-sidechain-context-" + juce::String(static_cast<int>(index)));
        button->setTooltip("Select sidechain context " +
                           juce::String(sidechainCallbacks.contextLabels[index]));
        button->onClick = [this, index]
        {
            displayedContextIndex = static_cast<int>(index);
            if (sidechainCallbacks.writeContextIndex)
                sidechainCallbacks.writeContextIndex(displayedContextIndex);
            refreshWorkspace();
        };
        addAndMakeVisible(*button);
        sidechainContextButtons.push_back(std::move(button));
    }
    addAndMakeVisible(sidechainButton);
    addAndMakeVisible(sidechainOptionsButton);
    addAndMakeVisible(workspace);
    workspace.setDestinationOptions(destinationOptions);
    if (callbacks.readMotionRecipeOptions)
        workspace.setMotionRecipeOptions(callbacks.readMotionRecipeOptions());
    sidechainButton.setVisible(sidechainCallbacks.supported);
    sidechainOptionsButton.setVisible(sidechainCallbacks.supported
                                      && (!sidechainCallbacks.optionsPromptId.empty()
                                          || static_cast<bool>(sidechainCallbacks.optionsPromptIdForContext)));
    for (auto& button : sidechainContextButtons)
        button->setVisible(sidechainCallbacks.supported);
    refreshWorkspace();
}

void SimpleModulationWorkspace::refreshWorkspace()
{
    if (callbacks.refreshDestinationOptions
        && callbacks.refreshDestinationOptions(destinationOptions))
        workspace.setDestinationOptions(destinationOptions);
    if (callbacks.readGeneration && callbacks.readState)
    {
        const auto generation = callbacks.readGeneration();
        if (generation != displayedGeneration)
        {
            const auto state = callbacks.readState();
            workspace.setState(state);
            for (int i = 0; i < macroCount; ++i)
                cachedMacroNames[static_cast<size_t>(i)] = state.macros[static_cast<size_t>(i)].name;
            displayedGeneration = generation;
        }
    }
    if (callbacks.readMacroValues)
    {
        cachedMacroValues = callbacks.readMacroValues();
        workspace.setMacroValues(cachedMacroValues);
    }
    if (callbacks.readSourceCapabilities)
        workspace.setSourceCapabilities(callbacks.readSourceCapabilities());
    if (callbacks.readMotionRecipeOptions)
        workspace.setMotionRecipeOptions(callbacks.readMotionRecipeOptions());
    if (callbacks.readTelemetry)
        workspace.setTelemetry(callbacks.readTelemetry());
    if (sidechainCallbacks.readContextIndex)
        displayedContextIndex = juce::jlimit(0,
                                             static_cast<int>(sidechainContextButtons.size()) - 1,
                                             sidechainCallbacks.readContextIndex());
    if (sidechainCallbacks.supported)
    {
        const bool enabled = sidechainCallbacks.readEnabledForContext
                                 ? sidechainCallbacks.readEnabledForContext(displayedContextIndex)
                                 : (sidechainCallbacks.readEnabled ? sidechainCallbacks.readEnabled() : false);
        sidechainButton.setToggleState(enabled, juce::dontSendNotification);
    }
    for (std::size_t index = 0; index < sidechainContextButtons.size(); ++index)
        sidechainContextButtons[index]->setToggleState(
            static_cast<int>(index) == displayedContextIndex,
            juce::dontSendNotification);
}

void SimpleModulationWorkspace::focusMacro(int index)
{
    workspace.focusMacro(index);
}

std::array<float, 8> SimpleModulationWorkspace::macroValues() const { return cachedMacroValues; }
std::array<juce::String, 8> SimpleModulationWorkspace::macroNames() const { return cachedMacroNames; }

void SimpleModulationWorkspace::resized()
{
    auto bounds = getLocalBounds();
    const bool showContextHeader = sidechainCallbacks.supported
                                && !workspace.curveEditorVisible();
    const int headerHeight = showContextHeader ? 52 : 0;
    sidechainButton.setVisible(showContextHeader);
    sidechainOptionsButton.setVisible(showContextHeader);
    for (auto& button : sidechainContextButtons)
        button->setVisible(showContextHeader);
    if (headerHeight > 0)
    {
        const int horizontalInset = sidechainContextButtons.empty() ? 20 : 16;
        auto header = bounds.removeFromTop(headerHeight).reduced(horizontalInset, 8);
        for (auto& button : sidechainContextButtons)
        {
            button->setBounds(header.removeFromLeft(48));
            header.removeFromLeft(4);
        }
        sidechainButton.setBounds(header.removeFromLeft(180));
        header.removeFromLeft(8);
        sidechainOptionsButton.setBounds(header.removeFromLeft(120));
    }
    workspace.setBounds(bounds);
}
}
