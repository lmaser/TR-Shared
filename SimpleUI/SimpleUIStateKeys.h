#pragma once

#include <array>

namespace TR
{
namespace SimpleUiStateKeys
{
    inline constexpr const char* editorWidth      = "uiEditorWidth";
    inline constexpr const char* editorHeight     = "uiEditorHeight";
    inline constexpr const char* useCustomPalette = "uiUseCustomPalette";
    inline constexpr const char* crtEnabled       = "uiFxTailEnabled";
    inline constexpr const char* fxTailEnabled    = "uiFxTailEnabled";
    inline constexpr const char* ioFxEnabled      = "uiIoFxEnabled";

    inline constexpr std::array<const char*, 4> customPalette {
        "uiCustomPalette0",
        "uiCustomPalette1",
        "uiCustomPalette2",
        "uiCustomPalette3"
    };
}
}
