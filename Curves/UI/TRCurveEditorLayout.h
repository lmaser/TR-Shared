#pragma once

#include <juce_graphics/juce_graphics.h>

namespace TR::Curves::UI
{
struct CurveEditorLayout
{
    static constexpr int canonicalWidth = 1040;
    static constexpr int canonicalHostHeight = 680;
    static constexpr int hostHeaderHeight = 52;
    static constexpr int workspaceHeight = canonicalHostHeight - hostHeaderHeight;
    static constexpr int horizontalInset = 20;
    static constexpr int verticalInset = 6;
    static constexpr int titleHeight = 52;
    static constexpr int titleGap = 0;
    static constexpr int toolbarHeight = 44;
    static constexpr int bodyHeight = 480;
    static constexpr int statusHeight = 28;
    static constexpr int canvasWidth = 760;
    static constexpr int inspectorWidth = 240;
    static constexpr int plotSafeInset = 12;
    static constexpr int controlGap = 8;
    static constexpr int controlHeight = 34;

    juce::Rectangle<int> content;
    juce::Rectangle<int> title;
    juce::Rectangle<int> toolbar;
    juce::Rectangle<int> toolbarCanvas;
    juce::Rectangle<int> toolbarInspector;
    juce::Rectangle<int> body;
    juce::Rectangle<int> canvas;
    juce::Rectangle<int> plot;
    juce::Rectangle<int> inspector;
    juce::Rectangle<int> status;

    static CurveEditorLayout calculate(juce::Rectangle<int> workspaceBounds) noexcept
    {
        CurveEditorLayout result;
        result.content = workspaceBounds.reduced(horizontalInset, verticalInset);
        auto area = result.content;
        result.title = area.removeFromTop(titleHeight);
        area.removeFromTop(titleGap);
        result.toolbar = area.removeFromTop(toolbarHeight);
        auto toolbarSplit = result.toolbar;
        result.toolbarCanvas = toolbarSplit.removeFromLeft(canvasWidth);
        result.toolbarInspector = toolbarSplit;
        result.body = area.removeFromTop(bodyHeight);
        auto bodySplit = result.body;
        result.canvas = bodySplit.removeFromLeft(canvasWidth);
        result.inspector = bodySplit;
        result.plot = result.canvas.reduced(plotSafeInset);
        result.status = area.removeFromTop(statusHeight);
        return result;
    }

    bool exact() const noexcept
    {
        return content.getWidth() == canvasWidth + inspectorWidth
            && title == juce::Rectangle<int>(horizontalInset, verticalInset,
                                             canvasWidth + inspectorWidth, titleHeight)
            && toolbar == juce::Rectangle<int>(horizontalInset,
                                               verticalInset + titleHeight + titleGap,
                                               canvasWidth + inspectorWidth, toolbarHeight)
            && body.getY() == toolbar.getBottom()
            && status.getY() == body.getBottom()
            && toolbarCanvas.getWidth() == canvasWidth
            && toolbarInspector.getWidth() == inspectorWidth
            && body.getWidth() == canvasWidth + inspectorWidth
            && canvas.getWidth() == canvasWidth
            && inspector.getWidth() == inspectorWidth
            && body.getHeight() == bodyHeight
            && plot == canvas.reduced(plotSafeInset)
            && canvas.getRight() == inspector.getX()
            && toolbarCanvas.getRight() == toolbarInspector.getX();
    }
};
}
