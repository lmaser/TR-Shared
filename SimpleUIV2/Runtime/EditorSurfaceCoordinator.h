#pragma once

#include "SimpleUiRuntime.h"

#include <JuceHeader.h>

namespace TR::SimpleUIV2
{
class EditorSurfaceCoordinator
{
public:
    struct CloseResult
    {
        juce::Point<int> restoreSize;
        bool reopenMacros = false;
    };

    bool showMacros(juce::Point<int> currentSize)
    {
        if (macros || auxiliary) return false;
        base = currentSize;
        macros = true;
        return true;
    }

    juce::Point<int> hideMacros(juce::Point<int> fallbackSize)
    {
        if (!macros) return {};
        macros = false;
        return valid(base) ? base : fallbackSize;
    }

    bool openAuxiliary(juce::Point<int> currentSize)
    {
        if (auxiliary) return false;
        restoreMacros = macros;
        restore = restoreMacros && valid(base) ? base : currentSize;
        macros = false;
        auxiliary = true;
        return true;
    }

    CloseResult closeAuxiliary(bool restorePreviousSurface,
                               juce::Point<int> fallbackSize)
    {
        if (!auxiliary) return {};
        CloseResult result { valid(restore) ? restore : fallbackSize,
                             restorePreviousSurface && restoreMacros };
        auxiliary = false;
        macros = false;
        restoreMacros = false;
        restore = {};
        return result;
    }

    bool macrosVisible() const noexcept { return macros; }
    bool auxiliaryVisible() const noexcept { return auxiliary; }
    juce::Point<int> baseSize() const noexcept { return base; }
    juce::Point<int> auxiliaryRestoreSize() const noexcept { return restore; }
    UiSurface currentSurface() const noexcept
    {
        return auxiliary ? UiSurface::matrix
                         : macros ? UiSurface::mainWithMacros : UiSurface::main;
    }

    void updateBaseSize(juce::Point<int> size) noexcept
    {
        if (valid(size)) base = size;
    }

private:
    static bool valid(juce::Point<int> size) noexcept
    {
        return size.x > 0 && size.y > 0;
    }

    juce::Point<int> base;
    juce::Point<int> restore;
    bool macros = false;
    bool auxiliary = false;
    bool restoreMacros = false;
};
}
