#pragma once

#include <JuceHeader.h>

#include <array>

namespace TR::StateCanonicalization
{
inline constexpr std::array<const char*, 9> retiredVisualParameterIds {
    "ui_width", "ui_height", "ui_palette", "ui_fx_tail", "ui_io_fx",
    "ui_color0", "ui_color1", "ui_color2", "ui_color3"
};

inline constexpr std::array<const char*, 15> retiredVisualProperties {
    "uiEditorWidth", "uiEditorHeight", "uiUseCustomPalette", "uiFxTailEnabled",
    "uiIoFxEnabled", "uiCustomPalette0", "uiCustomPalette1", "uiCustomPalette2",
    "uiCustomPalette3", "uiIoExpanded", "uiIoExpandedA", "uiIoExpandedB",
    "uiIoExpandedC", "uiFirstVisibleLoader", "uiPalette"
};

inline void removeRetiredVisualState (juce::ValueTree& state)
{
    for (const auto* property : retiredVisualProperties)
        state.removeProperty (property, nullptr);

    for (int index = state.getNumChildren(); --index >= 0;)
    {
        const auto child = state.getChild (index);
        const auto id = child.getProperty ("id").toString();
        for (const auto* retiredId : retiredVisualParameterIds)
        {
            if (id == retiredId)
            {
                state.removeChild (index, nullptr);
                break;
            }
        }
    }
}
} // namespace TR::StateCanonicalization
