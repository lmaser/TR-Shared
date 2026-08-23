#pragma once

#include <JuceHeader.h>

#include <functional>

namespace TR::SimpleUIV2
{
enum class HeaderAction
{
    presets,
    macros,
    matrix,
    settings
};

class EditorChrome
{
public:
    static void configure(juce::Button& button, HeaderAction action,
                          std::function<void()> onClick,
                          int explicitFocusOrder = 0)
    {
        const auto identity = details(action);
        button.setComponentID(identity.componentId);
        button.setTooltip(identity.tooltip);
        if (explicitFocusOrder > 0)
            button.setExplicitFocusOrder(explicitFocusOrder);
        button.onClick = std::move(onClick);
    }

private:
    struct Details
    {
        juce::String componentId;
        juce::String tooltip;
    };

    static Details details(HeaderAction action)
    {
        switch (action)
        {
            case HeaderAction::presets:  return { "preset-button", "Preset library" };
            case HeaderAction::macros:   return { "macros-panel-button", "Show or hide macros" };
            case HeaderAction::matrix:   return { "matrix-workspace-button", "Open modulation matrix" };
            case HeaderAction::settings: return { "settings-button", "Settings" };
        }
        jassertfalse;
        return {};
    }
};
}
