#pragma once
// Shared interaction helpers for TR simple plugins.

namespace TR
{

inline void scheduleSimplePersistentTooltipAutoHide(juce::Component&, std::function<void()> clearFn)
{
    juce::Timer::callAfterDelay(1200, [clearFn] { if (clearFn) clearFn(); });
}

inline void toggleSimpleBoolParameterWithPersistentTooltip(juce::AudioProcessorValueTreeState& vts,
                                                           const char* id,
                                                           juce::Component& anchor,
                                                           juce::TooltipWindow* tw,
                                                           std::function<juce::String(bool)> textFn)
{
    bool next = true;
    if (auto* p = vts.getParameter(id))
    {
        next = p->getValue() < 0.5f;
        p->setValueNotifyingHost(next ? 1.0f : 0.0f);
    }
    if (tw)
        tw->displayTip(anchor.getScreenBounds().getCentre(), textFn ? textFn(next) : juce::String());
}

inline void toggleSimpleBoolParameterWithPersistentTooltip(juce::AudioProcessorValueTreeState& vts,
                                                           const char* id,
                                                           juce::Component& anchor,
                                                           std::unique_ptr<juce::TooltipWindow>& tw,
                                                           std::function<juce::String(bool)> textFn)
{
    toggleSimpleBoolParameterWithPersistentTooltip(vts, id, anchor, tw.get(), textFn);
}

inline bool routeSimpleTogglePromptHit(const juce::MouseEvent& e, juce::Point<int> p, juce::Button& b,
                                       juce::Rectangle<int> labelArea, juce::Component* display,
                                       std::function<void()> openFn = {}, std::function<void()> toggleFn = {},
                                       bool popupOnly = false, bool allowLeftToggle = false)
{
    if (! b.isVisible()) return false;
    const bool hit = b.getBounds().contains(p) || labelArea.contains(p) || (display != nullptr && display->isVisible() && display->getBounds().contains(p));
    if (! hit) return false;
    if (e.mods.isPopupMenu() || popupOnly)
    {
        if (openFn) openFn();
        return true;
    }
    if (allowLeftToggle)
    {
        b.setToggleState(! b.getToggleState(), juce::sendNotificationSync);
        if (toggleFn) toggleFn();
        return true;
    }
    return false;
}

inline bool routeSimpleHoverTooltip(juce::Component& owner, juce::TooltipWindow* tw, juce::Point<int> p,
                                    std::initializer_list<SimpleTooltipHit> hits)
{
    for (const auto& h : hits)
        if (h.area.contains(p))
        {
            if (tw != nullptr)
                tw->displayTip(owner.localPointToGlobal(p), h.text ? h.text() : juce::String());
            return true;
        }
    if (tw != nullptr)
        tw->hideTip();
    return false;
}

inline void clearSimpleHoverTooltip(juce::Component&, juce::TooltipWindow* tw)
{
    if (tw != nullptr)
        tw->hideTip();
}

} // namespace TR
