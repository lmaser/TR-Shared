#pragma once

namespace TR
{
namespace SimpleEditorLifecycle
{

template <typename EditorT, typename ProcessorT>
inline void initCommon (EditorT& editor,
                         ProcessorT& processor,
                         SimpleLookAndFeel& lnf,
                         std::unique_ptr<juce::TooltipWindow>& tooltipWindow,
                         PromptOverlay& promptOverlay,
                         juce::ComponentBoundsConstrainer& resizeConstrainer,
                         std::unique_ptr<juce::ResizableCornerComponent>& resizerCorner,
                         int minW, int minH, int maxW, int maxH)
{
    editor.setOpaque (true);
    editor.setBufferedToImage (true);
    editor.setLookAndFeel (&lnf);

    tooltipWindow = std::make_unique<juce::TooltipWindow> (&editor, 250);
    tooltipWindow->setLookAndFeel (&lnf);
    tooltipWindow->setAlwaysOnTop (true);
    tooltipWindow->setInterceptsMouseClicks (false, false);

    editor.setResizable (true, true);
    editor.setResizeLimits (minW, minH, maxW, maxH);

    resizeConstrainer.setMinimumSize (minW, minH);
    resizeConstrainer.setMaximumSize (maxW, maxH);

    resizerCorner = std::make_unique<juce::ResizableCornerComponent> (&editor, &resizeConstrainer);
    editor.addAndMakeVisible (*resizerCorner);
    resizerCorner->addMouseListener (&editor, true);

    editor.addAndMakeVisible (promptOverlay);
    promptOverlay.setInterceptsMouseClicks (true, true);
    setSimpleComponentVisible (promptOverlay, false);

    const int restoredW = juce::jlimit (minW, maxW, processor.getUiEditorWidth());
    const int restoredH = juce::jlimit (minH, maxH, processor.getUiEditorHeight());
    editor.setSize (restoredW, restoredH);
}

template <typename EditorT>
inline void scheduleUiRestore (EditorT& editor)
{
    juce::Component::SafePointer<EditorT> safeThis (&editor);
    juce::MessageManager::callAsync ([safeThis]()
    {
        if (safeThis == nullptr) return;
        safeThis->triggerUiRestore();
    });
    juce::Timer::callAfterDelay (250, [safeThis]()
    {
        if (safeThis == nullptr) return;
        safeThis->triggerUiRestore();
    });
    juce::Timer::callAfterDelay (750, [safeThis]()
    {
        if (safeThis == nullptr) return;
        safeThis->triggerUiRestore();
    });
}

} // namespace SimpleEditorLifecycle
} // namespace TR
