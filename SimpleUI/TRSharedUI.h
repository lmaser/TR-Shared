#pragma once
//======================================================================
//  TRSharedUI.h ÃƒÂ¢Ã¢â€šÂ¬Ã¢â‚¬Â Shared GUI utilities for the TR plugin family
//  (ECHO-TR, DISP-TR, FREQ-TR, ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â¦)
//
//  Header-only.  All symbols live in namespace TR.
//  Include from each plugin's PluginEditor.h or PluginEditor.cpp
//  and add  `using namespace TR;`  for convenience.
//======================================================================

#include <JuceHeader.h>
#include <unordered_map>
#include <functional>
#include <cmath>
#include "SimpleUIStateKeys.h"

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
 #undef near
 #undef far
#endif

namespace TR
{

//======================================================================
//  Colour scheme
//======================================================================
struct TRScheme
{
    juce::Colour bg;
    juce::Colour fg;
    juce::Colour outline;
    juce::Colour text;
};

//======================================================================
//  String-width measurement with FNV-1a cache
//======================================================================
inline std::unordered_map<std::size_t, int>& getStringWidthCache()
{
    static thread_local std::unordered_map<std::size_t, int> cache;
    return cache;
}

inline int stringWidth (const juce::Font& font, const juce::String& s)
{
    if (s.isEmpty())
        return 0;

    auto& cache = getStringWidthCache();

    if (cache.size() > 8192)
        cache.clear();

    // FNV-1a 64-bit hash ÃƒÂ¢Ã¢â€šÂ¬Ã¢â‚¬Â avoids string allocation for cache key
    std::size_t h = 14695981039346656037ull;
    auto mix = [&] (std::size_t v) { h ^= v; h *= 1099511628211ull; };

    mix (static_cast<std::size_t> ((int) (font.getHeight() * 100.0f)));
    mix (static_cast<std::size_t> ((int) (font.getHorizontalScale() * 100.0f)));
    mix (static_cast<std::size_t> (font.isBold()   ? 1u : 0u));
    mix (static_cast<std::size_t> (font.isItalic()  ? 1u : 0u));

    const auto& typefaceName = font.getTypefaceName();
    for (int i = 0; i < typefaceName.length(); ++i)
        mix (static_cast<std::size_t> (typefaceName[i]));

    for (int i = 0; i < s.length(); ++i)
        mix (static_cast<std::size_t> (s[i]));

    if (const auto it = cache.find (h); it != cache.end())
        return it->second;

    juce::GlyphArrangement ga;
    ga.addLineOfText (font, s, 0.0f, 0.0f);
    const int width = (int) std::ceil (ga.getBoundingBox (0, -1, true).getWidth());
    cache.emplace (h, width);
    return width;
}

//======================================================================
//  Font factories
//======================================================================
inline const juce::Font& kBoldFont40()
{
    static const juce::Font f (juce::FontOptions (40.0f).withStyle ("Bold"));
    return f;
}

inline juce::Font makeOverlayDisplayFont()
{
    return juce::Font (juce::FontOptions (36.0f).withStyle ("Bold"));
}

//======================================================================
//  UI metrics ÃƒÂ¢Ã¢â€šÂ¬Ã¢â‚¬Â tick boxes, tooltips, version label
//======================================================================
namespace UiMetrics
{
    inline constexpr float tickBoxOuterScale            = 2.0f;
    inline constexpr float tickBoxHorizontalBiasRatio   = 0.1171875f;
    inline constexpr float tickBoxInnerInsetRatio       = 0.25f;

    inline constexpr int   tooltipMinWidth              = 120;
    inline constexpr int   tooltipMinHeight             = 38;
    inline constexpr float tooltipHeightScale           = 1.3f;
    inline constexpr float tooltipAnchorXRatio          = 0.42f;
    inline constexpr float tooltipAnchorYRatio          = 0.58f;
    inline constexpr float tooltipParentMarginRatio     = 0.11f;
    inline constexpr float tooltipWidthPadFontRatio     = 0.8f;
    inline constexpr float tooltipTextInsetXRatio       = 0.21f;
    inline constexpr float tooltipTextInsetYRatio       = 0.05f;

    inline constexpr float versionFontRatio             = 0.42f;
    inline constexpr float versionHeightRatio           = 0.62f;
    inline constexpr float versionDesiredWidthRatio     = 1.9f;
}

//======================================================================
//  Graphics-popup layout constants
//======================================================================
struct GraphicsPromptLayout
{
    static constexpr int toggleBox          = 34;
    static constexpr int toggleGap          = 10;
    static constexpr int swatchSize         = 40;
    static constexpr int swatchGap          = 8;
    static constexpr int columnGap          = 28;
    static constexpr int titleHeight        = 24;
    static constexpr int titleToModeGap     = 14;
    static constexpr int modeToSwatchesGap  = 14;
};

//======================================================================
//  Prompt / AlertWindow constants
//======================================================================
inline constexpr int   kPromptWidth                 = 460;
inline constexpr int   kPromptHeight                = 336;
inline constexpr int   kPromptInnerMargin           = 24;
inline constexpr int   kPromptFooterBottomPad       = 24;
inline constexpr int   kPromptFooterGap             = 12;
inline constexpr int   kPromptBodyTopPad            = 24;
inline constexpr int   kPromptBodyBottomPad         = 18;
inline constexpr const char* kPromptSuffixLabelId   = "promptSuffixLabel";

inline constexpr float kPromptEditorHeightScale     = 1.4f;
inline constexpr int   kPromptEditorHeightPadPx     = 6;
inline constexpr int   kPromptEditorRaiseYPx        = 8;
inline constexpr int   kPromptEditorMinTopPx        = 6;
inline constexpr int   kPromptEditorMinWidthPx      = 180;
inline constexpr int   kPromptEditorMaxWidthPx      = 330;
inline constexpr int   kPromptEditorHostPadPx       = 48;

inline constexpr int   kPromptInlineContentPadPx    = 8;

inline int promptCustomContentWidth (int promptW)
{
    // JUCE AlertWindow reserves its own internal margins around custom
    // components. Keep shared prompt bodies narrower than the shell so the
    // visual margins stay symmetric after AlertWindow lays them out.
    return juce::jmax (220, promptW - 72);
}


//======================================================================
//  Small utilities
//======================================================================
inline double roundToDecimals (double value, int decimals)
{
    const int safe = juce::jlimit (0, 9, decimals);
    const double scale = std::pow (10.0, (double) safe);
    return std::round (value * scale) / scale;
}

//======================================================================
//  Drawing helpers
//======================================================================
inline void drawOverlayPanel (juce::Graphics& g,
                              juce::Rectangle<int> bounds,
                              juce::Colour background,
                              juce::Colour outline,
                              int thickness = 2)
{
    g.setColour (background);
    g.fillRect (bounds);

    g.setColour (outline);
    g.drawRect (bounds, thickness);
}

inline bool fits (juce::Graphics& g, const juce::String& s, int w)
{
    if (w <= 0) return false;
    return stringWidth (g.getCurrentFont(), s) <= w;
}

inline bool drawIfFitsWithOptionalShrink (juce::Graphics& g,
                                          const juce::Rectangle<int>& area,
                                          const juce::String& text,
                                          float baseFontPx,
                                          float shrinkFloorPx)
{
    auto font = g.getCurrentFont();
    font.setHeight (baseFontPx);
    font.setHorizontalScale (1.0f);
    g.setFont (font);

    if (fits (g, text, area.getWidth()))
    {
        g.drawText (text, area, juce::Justification::left, false);
        return true;
    }

    // Compress horizontally instead of shrinking font height so that
    // vertical size stays constant during horizontal resize.
    const float minScale = juce::jlimit (0.4f, 1.0f, shrinkFloorPx / baseFontPx);
    for (float s = 1.0f - 0.025f; s >= minScale; s -= 0.025f)
    {
        font.setHorizontalScale (s);
        g.setFont (font);
        if (fits (g, text, area.getWidth()))
        {
            g.drawText (text, area, juce::Justification::left, false);
            return true;
        }
    }

    return false;
}

inline void drawValueNoEllipsis (juce::Graphics& g,
                                 const juce::Rectangle<int>& area,
                                 const juce::String& fullText,
                                 const juce::String& noUnitText,
                                 const juce::String& intOnlyText,
                                 float baseFontPx,
                                 float minFontPx)
{
    if (area.getWidth() <= 2 || area.getHeight() <= 2)
        return;

    const float softShrinkFloor = minFontPx;

    if (drawIfFitsWithOptionalShrink (g, area, fullText, baseFontPx, softShrinkFloor))
        return;

    if (noUnitText.isNotEmpty() && drawIfFitsWithOptionalShrink (g, area, noUnitText, baseFontPx, softShrinkFloor))
        return;

    {
        auto font = g.getCurrentFont();
        font.setHeight (baseFontPx);
        font.setHorizontalScale (1.0f);
        g.setFont (font);

        if (intOnlyText.isNotEmpty() && fits (g, intOnlyText, area.getWidth()))
        {
            g.drawText (intOnlyText, area, juce::Justification::left, false);
            return;
        }

        const float minScale = juce::jlimit (0.4f, 1.0f, minFontPx / baseFontPx);
        for (float s = 1.0f - 0.025f; s >= minScale; s -= 0.025f)
        {
            font.setHorizontalScale (s);
            g.setFont (font);
            if (intOnlyText.isNotEmpty() && fits (g, intOnlyText, area.getWidth()))
            {
                g.drawText (intOnlyText, area, juce::Justification::left, false);
                return;
            }
        }
    }
}

inline bool drawValueWithRightAlignedSuffix (juce::Graphics& g,
                                             const juce::Rectangle<int>& area,
                                             const juce::String& valueText,
                                             const juce::String& suffixText,
                                             bool enableAutoMargin,
                                             float baseFontPx,
                                             float minFontPx)
{
    constexpr int kAutoMarginThresholdPx = 24;

    if (area.getWidth() <= 2 || area.getHeight() <= 2)
        return false;

    auto font = g.getCurrentFont();
    font.setHeight (baseFontPx);

    const float minScale = juce::jlimit (0.4f, 1.0f, minFontPx / baseFontPx);
    for (float s = 1.0f; s >= minScale; s -= 0.025f)
    {
        font.setHorizontalScale (s);
        g.setFont (font);

        const int suffixW = stringWidth (font, suffixText);
        const int valueW  = stringWidth (font, valueText);
        const int gapW    = juce::jmax (2, stringWidth (font, " "));

        const int totalW = valueW + (suffixText.isNotEmpty() ? gapW : 0) + suffixW;
        if (totalW > area.getWidth())
            continue;

        const int suffixX = area.getRight() - suffixW;
        const int valueRight = suffixX - (suffixText.isNotEmpty() ? gapW : 0);
        const int fullValueAreaW = juce::jmax (1, valueRight - area.getX());
        const int freeSpace = juce::jmax (0, fullValueAreaW - valueW);

        int valueX = area.getX();
        if (enableAutoMargin && freeSpace > kAutoMarginThresholdPx)
            valueX += freeSpace / 2;

        const int valueAreaW = juce::jmax (1, valueRight - valueX);

        g.drawText (valueText, valueX, area.getY(), valueAreaW, area.getHeight(), juce::Justification::left, false);
        g.drawText (suffixText, suffixX, area.getY(), suffixW, area.getHeight(), juce::Justification::left, false);

        return true;
    }

    return false;
}

//======================================================================
//  Prompt shell & button layout
//======================================================================
inline juce::AlertWindow* createPromptAlertWindow (juce::LookAndFeel& lnf)
{
    auto* aw = new juce::AlertWindow ("", "", juce::AlertWindow::NoIcon);
    aw->setLookAndFeel (&lnf);
    return aw;
}
inline void applyPromptShellSize (juce::AlertWindow& aw)
{
    aw.setSize (kPromptWidth, kPromptHeight);
}

inline int getAlertButtonsTop (const juce::AlertWindow& aw)
{
    int buttonsTop = aw.getHeight() - (kPromptFooterBottomPad + 36);
    for (int i = 0; i < aw.getNumButtons(); ++i)
        if (auto* btn = aw.getButton (i))
            buttonsTop = juce::jmin (buttonsTop, btn->getY());
    return buttonsTop;
}

inline void styleAlertButtons (juce::AlertWindow& aw, juce::LookAndFeel& lnf)
{
    for (int i = 0; i < aw.getNumButtons(); ++i)
    {
        if (auto* btn = dynamic_cast<juce::TextButton*> (aw.getButton (i)))
        {
            btn->setColour (juce::TextButton::buttonColourId,   lnf.findColour (juce::TextButton::buttonColourId));
            btn->setColour (juce::TextButton::buttonOnColourId, lnf.findColour (juce::TextButton::buttonOnColourId));
            btn->setColour (juce::TextButton::textColourOffId,  lnf.findColour (juce::TextButton::textColourOffId));
            btn->setColour (juce::TextButton::textColourOnId,   lnf.findColour (juce::TextButton::textColourOnId));
        }
    }
}

inline void layoutAlertWindowButtons (juce::AlertWindow& aw)
{
    const int btnCount = aw.getNumButtons();
    if (btnCount <= 0)
        return;

    const int footerY    = aw.getHeight() - kPromptFooterBottomPad;
    const int sideMargin = kPromptInnerMargin;
    const int buttonGap  = kPromptFooterGap;

    if (btnCount == 1)
    {
        if (auto* btn = aw.getButton (0))
        {
            auto r = btn->getBounds();
            r.setWidth (juce::jmax (80, r.getWidth()));
            r.setX ((aw.getWidth() - r.getWidth()) / 2);
            r.setY (footerY - r.getHeight());
            btn->setBounds (r);
        }
        return;
    }

    const int totalW   = aw.getWidth();
    const int totalGap = (btnCount - 1) * buttonGap;
    const int btnWidth = juce::jmax (20, (totalW - (2 * sideMargin) - totalGap) / btnCount);

    int x = sideMargin;
    for (int i = 0; i < btnCount; ++i)
    {
        if (auto* btn = aw.getButton (i))
        {
            auto r = btn->getBounds();
            r.setWidth (btnWidth);
            r.setY (footerY - r.getHeight());
            r.setX (x);
            btn->setBounds (r);
        }
        x += btnWidth + buttonGap;
    }
}

inline void finalizePromptButtons (juce::AlertWindow& aw, juce::LookAndFeel& lnf,
                                   std::function<void (juce::AlertWindow&)> preSizeFn = nullptr)
{
    styleAlertButtons (aw, lnf);
    if (preSizeFn)
        preSizeFn (aw);
    layoutAlertWindowButtons (aw);
    aw.setEscapeKeyCancels (true);
}

inline void preparePromptShell (juce::AlertWindow& aw, juce::LookAndFeel& lnf)
{
    applyPromptShellSize (aw);
    layoutAlertWindowButtons (aw);
    styleAlertButtons (aw, lnf);
}

//======================================================================
//  Modal / overlay helpers
//======================================================================
inline void dismissEditorOwnedModalPrompts (juce::LookAndFeel& editorLookAndFeel)
{
    for (int i = juce::Component::getNumCurrentlyModalComponents() - 1; i >= 0; --i)
    {
        auto* modal = juce::Component::getCurrentlyModalComponent (i);
        auto* alertWindow = dynamic_cast<juce::AlertWindow*> (modal);

        if (alertWindow == nullptr)
            continue;

        if (&alertWindow->getLookAndFeel() != &editorLookAndFeel)
            continue;

        alertWindow->exitModalState (0);
    }
}

inline void bringPromptWindowToFront (juce::AlertWindow& aw)
{
    aw.setAlwaysOnTop (true);
    aw.toFront (true);
}

struct PromptHostBridge
{
    template<class E> static void setPromptOverlayActive(E* e,bool b){ if(e) e->setPromptOverlayActive(b); }
    template<class E> static juce::Component& overlay(E* e){ return e->promptOverlay; }
    template<class E> static std::unique_ptr<juce::TooltipWindow>& tooltip(E* e){ return e->tooltipWindow; }
};
/// Embed an AlertWindow in the editor's overlay and centre it.
/// EditorT must expose:
///   - void setPromptOverlayActive (bool)
///   - Component promptOverlay       (public member)
///   - unique_ptr<TooltipWindow> tooltipWindow  (public member)
template <typename EditorT>
inline void embedAlertWindowInOverlay (EditorT* editor,
                                       juce::AlertWindow* aw,
                                       bool bringTooltip = false)
{
    if (editor == nullptr || aw == nullptr)
        return;

    PromptHostBridge::setPromptOverlayActive (editor, true);
    aw->setInterceptsMouseClicks (false, true);

    // Position BEFORE making visible to avoid a one-frame flash at (0,0)
    const int bx = juce::jmax (0, (editor->getWidth() - aw->getWidth()) / 2);
    const int by = juce::jmax (0, (editor->getHeight() - aw->getHeight()) / 2);
    aw->setBounds (bx, by, aw->getWidth(), aw->getHeight());
    PromptHostBridge::overlay (editor).addChildComponent (*aw);
    aw->setVisible (true);
    aw->toFront (false);
    if (bringTooltip && PromptHostBridge::tooltip (editor))
        PromptHostBridge::tooltip (editor)->toFront (true);
    aw->repaint();
}

template <typename EditorT, typename Callback>
inline void presentEditorOwnedPrompt (EditorT* editor,
                                      juce::AlertWindow* aw,
                                      Callback&& callback,
                                      bool bringTooltip = false)
{
    if (editor == nullptr || aw == nullptr)
    {
        delete aw;
        return;
    }

    embedAlertWindowInOverlay (editor, aw, bringTooltip);

    aw->enterModalState (true,
        juce::ModalCallbackFunction::create (
            [safeEditor = juce::Component::SafePointer<EditorT> (editor),
             aw,
             cb = std::forward<Callback> (callback)] (int result) mutable
            {
                std::unique_ptr<juce::AlertWindow> killer (aw);
                cb (result);
                if (safeEditor != nullptr)
                    PromptHostBridge::setPromptOverlayActive (safeEditor.getComponent(), false);
            }),
        false);
}

/// Ensure an AlertWindow fits the editor width when embedded.
template <typename EditorT>
inline void fitAlertWindowToEditor (juce::AlertWindow& aw,
                                    EditorT* editor,
                                    std::function<void(juce::AlertWindow&)> layoutCb = {})
{
    if (editor == nullptr)
        return;

    const int overlayPad = 12;
    const int availW = juce::jmax (120, editor->getWidth() - (overlayPad * 2));
    if (aw.getWidth() > availW)
    {
        aw.setSize (availW, juce::jmin (aw.getHeight(), editor->getHeight() - (overlayPad * 2)));
        if (layoutCb)
            layoutCb (aw);
    }
}

/// Re-centre all modal prompts owned by the editor LookAndFeel.
template <typename EditorT>
inline void anchorEditorOwnedPromptWindows (EditorT& editor,
                                            juce::LookAndFeel& editorLookAndFeel)
{
    for (int i = juce::Component::getNumCurrentlyModalComponents() - 1; i >= 0; --i)
    {
        auto* modal = juce::Component::getCurrentlyModalComponent (i);
        auto* alertWindow = dynamic_cast<juce::AlertWindow*> (modal);

        if (alertWindow == nullptr)
            continue;

        if (&alertWindow->getLookAndFeel() != &editorLookAndFeel)
            continue;

        alertWindow->centreAroundComponent (&editor, alertWindow->getWidth(), alertWindow->getHeight());
        bringPromptWindowToFront (*alertWindow);
    }
}

//======================================================================
//  Prompt text editor styling
//======================================================================
inline void stylePromptTextEditor (juce::TextEditor& te,
                                   juce::Colour bg,
                                   juce::Colour text,
                                   juce::Colour accent,
                                   const juce::Font& baseFont,
                                   int hostWidth,
                                   bool widenAndCenter)
{
    te.setFont (baseFont);
    te.applyFontToAllText (baseFont);
    te.setJustification (juce::Justification::centred);
    te.setIndents (0, 0);

    te.setColour (juce::TextEditor::backgroundColourId,      bg);
    te.setColour (juce::TextEditor::textColourId,            text);
    te.setColour (juce::TextEditor::outlineColourId,         bg);
    te.setColour (juce::TextEditor::focusedOutlineColourId,  bg);
    te.setColour (juce::TextEditor::highlightColourId,       accent.withAlpha (0.35f));
    te.setColour (juce::TextEditor::highlightedTextColourId, text);

    auto r = te.getBounds();
    r.setHeight ((int) (baseFont.getHeight() * kPromptEditorHeightScale) + kPromptEditorHeightPadPx);
    r.setY (juce::jmax (kPromptEditorMinTopPx, r.getY() - kPromptEditorRaiseYPx));

    if (widenAndCenter)
    {
        const int editorW = juce::jlimit (kPromptEditorMinWidthPx,
                                          kPromptEditorMaxWidthPx,
                                          hostWidth - kPromptEditorHostPadPx);
        r.setWidth (editorW);
        r.setX ((hostWidth - r.getWidth()) / 2);
    }

    te.setBounds (r);
    te.selectAll();
}

inline void centrePromptTextEditorVertically (juce::AlertWindow& aw,
                                              juce::TextEditor& te,
                                              int minTop = kPromptEditorMinTopPx)
{
    int buttonsTop = aw.getHeight();
    for (int i = 0; i < aw.getNumButtons(); ++i)
        if (auto* btn = aw.getButton (i))
            buttonsTop = juce::jmin (buttonsTop, btn->getY());

    auto r = te.getBounds();
    const int centeredY = (buttonsTop - r.getHeight()) / 2;
    r.setY (juce::jmax (minTop, centeredY));
    te.setBounds (r);
}

inline void focusAndSelectPromptTextEditor (juce::AlertWindow& aw, const juce::String& editorId)
{
    juce::Component::SafePointer<juce::AlertWindow> safeAw (&aw);
    juce::MessageManager::callAsync ([safeAw, editorId]()
    {
        if (safeAw == nullptr)
            return;

        auto* te = safeAw->getTextEditor (editorId);
        if (te == nullptr)
            return;

        if (te->isShowing() && te->isEnabled() && te->getPeer() != nullptr)
            te->grabKeyboardFocus();

        te->selectAll();
    });
}

inline void preparePromptTextEditor (juce::AlertWindow& aw,
                                     const juce::String& editorId,
                                     juce::Colour bg,
                                     juce::Colour text,
                                     juce::Colour accent,
                                     juce::Font baseFont,
                                     bool widenAndCenter,
                                     int minTop = kPromptEditorMinTopPx)
{
    if (auto* te = aw.getTextEditor (editorId))
    {
        stylePromptTextEditor (*te, bg, text, accent, baseFont, aw.getWidth(), widenAndCenter);
        centrePromptTextEditorVertically (aw, *te, minTop);
        focusAndSelectPromptTextEditor (aw, editorId);
    }
}

//======================================================================
//  Colour helpers
//======================================================================
inline juce::String colourToHexRgb (juce::Colour c)
{
    auto h2 = [] (juce::uint8 v)
    {
        return juce::String::toHexString ((int) v).paddedLeft ('0', 2).toUpperCase();
    };

    return "#" + h2 (c.getRed()) + h2 (c.getGreen()) + h2 (c.getBlue());
}

inline bool tryParseHexColour (juce::String text, juce::Colour& out)
{
    auto isHexDigitAscii = [] (juce::juce_wchar ch)
    {
        return (ch >= '0' && ch <= '9')
            || (ch >= 'A' && ch <= 'F')
            || (ch >= 'a' && ch <= 'f');
    };

    text = text.trim();
    if (text.startsWithChar ('#'))
        text = text.substring (1);

    if (text.length() != 6 && text.length() != 8)
        return false;

    for (int i = 0; i < text.length(); ++i)
        if (! isHexDigitAscii (text[i]))
            return false;

    if (text.length() == 6)
    {
        const auto r = (juce::uint8) text.substring (0, 2).getHexValue32();
        const auto g = (juce::uint8) text.substring (2, 4).getHexValue32();
        const auto b = (juce::uint8) text.substring (4, 6).getHexValue32();
        out = juce::Colour (r, g, b);
        return true;
    }

    const auto a = (juce::uint8) text.substring (0, 2).getHexValue32();
    const auto r = (juce::uint8) text.substring (2, 4).getHexValue32();
    const auto g = (juce::uint8) text.substring (4, 6).getHexValue32();
    const auto b = (juce::uint8) text.substring (6, 8).getHexValue32();
    out = juce::Colour (r, g, b).withAlpha ((float) a / 255.0f);
    return true;
}

inline void setPaletteSwatchColour (juce::TextButton& b, juce::Colour colour)
{
    b.setButtonText ("");
    b.setColour (juce::TextButton::buttonColourId, colour);
    b.setColour (juce::TextButton::buttonOnColourId, colour);
}

//======================================================================
//  Apply scheme colours to a LookAndFeel (calls setColour for all
//  standard widget colour IDs used by TR plugins).
//======================================================================
inline void applySchemeToLookAndFeel (juce::LookAndFeel_V4& lnf, const TRScheme& scheme)
{
    lnf.setColour (juce::TooltipWindow::backgroundColourId, scheme.bg);
    lnf.setColour (juce::TooltipWindow::textColourId,       scheme.text);
    lnf.setColour (juce::TooltipWindow::outlineColourId,    scheme.outline);

    lnf.setColour (juce::BubbleComponent::backgroundColourId, scheme.bg);
    lnf.setColour (juce::BubbleComponent::outlineColourId,    scheme.outline);

    lnf.setColour (juce::AlertWindow::backgroundColourId, scheme.bg);
    lnf.setColour (juce::AlertWindow::textColourId,       scheme.text);
    lnf.setColour (juce::AlertWindow::outlineColourId,    scheme.outline);

    lnf.setColour (juce::TextButton::buttonColourId,   scheme.bg);
    lnf.setColour (juce::TextButton::buttonOnColourId,  scheme.fg);
    lnf.setColour (juce::TextButton::textColourOffId,   scheme.text);
    lnf.setColour (juce::TextButton::textColourOnId,    scheme.bg);

    lnf.setColour (juce::ComboBox::backgroundColourId, scheme.bg);
    lnf.setColour (juce::ComboBox::textColourId,       scheme.text);
    lnf.setColour (juce::ComboBox::outlineColourId,    scheme.outline);

    lnf.setColour (juce::PopupMenu::backgroundColourId,            scheme.bg);
    lnf.setColour (juce::PopupMenu::textColourId,                  scheme.text);
    lnf.setColour (juce::PopupMenu::highlightedBackgroundColourId, scheme.fg);
    lnf.setColour (juce::PopupMenu::highlightedTextColourId,       scheme.bg);

    lnf.setColour (juce::ToggleButton::tickColourId,         scheme.text);
    lnf.setColour (juce::ToggleButton::tickDisabledColourId, scheme.text.withAlpha (0.35f));
}

//======================================================================
//  PromptOverlay ÃƒÂ¢Ã¢â€šÂ¬Ã¢â‚¬Â translucent backdrop for modal prompts
//======================================================================
class PromptOverlay : public juce::Component
{
public:
    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black.withAlpha (0.5f));
    }
};

//======================================================================
//  Input filters
//======================================================================

/// General-purpose numeric input filter with range, length, decimals,
/// sign control, and leading-zero rejection.
struct NumericInputFilter : juce::TextEditor::InputFilter
{
    double minVal, maxVal;
    int maxLen, maxDecimals;

    NumericInputFilter (double minV, double maxV, int maxLength, int maxDecs)
        : minVal (minV), maxVal (maxV), maxLen (maxLength), maxDecimals (maxDecs) {}

    juce::String filterNewText (juce::TextEditor& editor,
                                const juce::String& newText) override
    {
        const bool existingHasDot = editor.getText().containsChar ('.');
        bool seenDot = false;
        int decimals = 0;
        juce::String result;

        for (auto c : newText)
        {
            if (c == '.')
            {
                if (seenDot || existingHasDot || maxDecimals == 0)
                    continue;
                seenDot = true;
                result += c;
            }
            else if (juce::CharacterFunctions::isDigit (c))
            {
                if (seenDot) ++decimals;
                if (decimals > maxDecimals)
                    break;
                result += c;
            }
            else if ((c == '+' || c == '-') && result.isEmpty())
            {
                if (minVal >= 0.0)
                    continue;
                result += c;
            }

            if (maxLen > 0 && result.length() >= maxLen)
                break;
        }

        juce::String proposed = editor.getText();
        int insertPos = editor.getCaretPosition();
        proposed = proposed.substring (0, insertPos) + result
                 + proposed.substring (insertPos + editor.getHighlightedText().length());

        if (maxLen > 0 && proposed.length() > maxLen)
            return juce::String();

        // Reject leading zeros (e.g. "007" ÃƒÂ¢Ã¢â€šÂ¬Ã¢â‚¬Â only "0" or "0.x" are valid)
        juce::String stripped = proposed.trimStart();
        if (stripped.startsWithChar ('-') || stripped.startsWithChar ('+'))
            stripped = stripped.substring (1);
        if (stripped.length() > 1
            && stripped[0] == '0'
            && stripped[1] != '.')
            return juce::String();

        double val = proposed.replaceCharacter(',', '.').getDoubleValue();
        if (val > maxVal || val < minVal)
            return juce::String();

        return result;
    }
};

/// Hex colour input filter: optional '#' prefix + up to 6 hex digits.
struct HexInputFilter : juce::TextEditor::InputFilter
{
    juce::String filterNewText (juce::TextEditor& editor, const juce::String& newText) override
    {
        juce::String result;
        for (auto c : newText)
        {
            if (c == '#' && result.isEmpty())
            {
                result += c;
                continue;
            }
            if ((c >= '0' && c <= '9')
                || (c >= 'A' && c <= 'F')
                || (c >= 'a' && c <= 'f'))
            {
                result += c;
            }
        }

        juce::String proposed = editor.getText();
        int insertPos = editor.getCaretPosition();
        proposed = proposed.substring (0, insertPos) + result
                 + proposed.substring (insertPos + editor.getHighlightedText().length());

        juce::String hex = proposed;
        if (hex.startsWithChar ('#'))
            hex = hex.substring (1);
        if (hex.length() > 6)
            return juce::String();

        return result;
    }
};

/// Integer percentage filter: 0ÃƒÂ¢Ã¢â€šÂ¬Ã¢â‚¬Å“100, no decimals, no leading zeros.
struct PctInputFilter : juce::TextEditor::InputFilter
{
    juce::String filterNewText (juce::TextEditor& editor, const juce::String& newText) override
    {
        juce::String result;
        for (auto c : newText)
        {
            if (juce::CharacterFunctions::isDigit (c))
                result += c;
            if (result.length() >= 3)
                break;
        }

        juce::String proposed = editor.getText();
        int insertPos = editor.getCaretPosition();
        proposed = proposed.substring (0, insertPos) + result
                 + proposed.substring (insertPos + editor.getHighlightedText().length());
        if (proposed.length() > 3 || proposed.getIntValue() > 100)
            return juce::String();

        if (proposed.length() > 1 && proposed[0] == '0')
            return juce::String();

        return result;
    }
};


struct SyncDivision { const char* label=""; double value=0.0; };
struct SignedText { juce::String positivePrefix="+", negativePrefix="", suffix=""; };
enum class HarmonicStep { off, on };
inline constexpr int kSimpleToggleLegendCollisionPadPx = 6;
inline int getSimpleToggleVisualSidePx (int buttonSidePx)
{
    return juce::jlimit (14, juce::jmax (14, buttonSidePx - 2),
                         (int) std::round ((float) buttonSidePx * 0.75f));
}

inline std::array<juce::Colour,4> defaultSimplePalette(){ return { juce::Colours::white, juce::Colours::black, juce::Colour(0xff00ff66), juce::Colours::red }; }
inline std::array<juce::Colour,4> defaultSimpleCustomPalette(){ return { juce::Colour(0xff00ff66), juce::Colours::black, juce::Colours::blue, juce::Colours::red }; }
inline TRScheme makeSimpleSchemeFromPalette(const std::array<juce::Colour,4>& p){ return { p[1], p[0], p[0], p[0] }; }

inline juce::String truncateTooltipParams(const juce::String& text, int maxParams=2);

class SimpleLookAndFeel : public juce::LookAndFeel_V4
{
public:
    void setScheme (const TRScheme& s) { scheme = s; applySchemeToLookAndFeel (*this, scheme); }
    const TRScheme& getScheme() const noexcept { return scheme; }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& button,
                           bool /*shouldDrawButtonAsHighlighted*/,
                           bool /*shouldDrawButtonAsDown*/) override
    {
        const auto local = button.getLocalBounds().toFloat().reduced (1.0f);
        const float side = juce::jlimit (14.0f, juce::jmax (14.0f, local.getHeight() - 2.0f),
                                          std::round (local.getHeight() * 0.75f));

        auto box = juce::Rectangle<float> (local.getX() + 2.0f,
                                            local.getCentreY() - (side * 0.5f),
                                            side, side).getIntersection (local);

        if (button.getToggleState())
        {
            g.setColour (scheme.text);
            g.fillRect (box);
        }
        else
        {
            g.setColour (scheme.text);
            g.drawRect (box, 3.0f);
            g.setColour (scheme.bg);
            g.fillRect (box.reduced (juce::jmax (1.0f, side * 0.20f)));
        }
    }

    void drawScrollbar (juce::Graphics& g, juce::ScrollBar&,
                        int x, int y, int width, int height,
                        bool isScrollbarVertical, int thumbStart, int thumbSize,
                        bool isMouseOver, bool isMouseDown) override
    {
        juce::ignoreUnused (x, y, width, height);

        const auto thumbColour = scheme.text.withAlpha (isMouseDown ? 0.7f
                                                      : isMouseOver ? 0.5f
                                                                    : 0.3f);
        constexpr float barThickness = 7.0f;
        constexpr float cornerRadius = 3.5f;

        if (isScrollbarVertical)
        {
            const float bx = (float) (x + width) - barThickness - 1.0f;
            g.setColour (thumbColour);
            g.fillRoundedRectangle (bx, (float) thumbStart, barThickness, (float) thumbSize, cornerRadius);
        }
        else
        {
            const float by = (float) (y + height) - barThickness - 1.0f;
            g.setColour (thumbColour);
            g.fillRoundedRectangle ((float) thumbStart, by, (float) thumbSize, barThickness, cornerRadius);
        }
    }

    juce::Rectangle<int> getTooltipBounds (const juce::String& tipText,
                                            juce::Point<int> screenPos,
                                            juce::Rectangle<int> parentArea) override
    {
        const auto f = makeOverlayDisplayFont();
        const auto displayText = truncateTooltipParams (tipText);
        const int h = juce::jmax (UiMetrics::tooltipMinHeight,
                                  (int) std::ceil (f.getHeight() * UiMetrics::tooltipHeightScale));
        const int anchorOffsetX = juce::jmax (8, (int) std::round ((double) h * UiMetrics::tooltipAnchorXRatio));
        const int anchorOffsetY = juce::jmax (10, (int) std::round ((double) h * UiMetrics::tooltipAnchorYRatio));
        const int parentMargin = juce::jmax (2, (int) std::round ((double) h * UiMetrics::tooltipParentMarginRatio));
        const int widthPad = juce::jmax (16, (int) std::round (f.getHeight() * UiMetrics::tooltipWidthPadFontRatio));
        const int w = juce::jmax (UiMetrics::tooltipMinWidth, stringWidth (f, displayText) + widthPad);
        auto r = juce::Rectangle<int> (screenPos.x + anchorOffsetX, screenPos.y + anchorOffsetY, w, h);
        return r.constrainedWithin (parentArea.reduced (parentMargin));
    }

    void drawTooltip (juce::Graphics& g, const juce::String& text, int width, int height) override
    {
        const auto truncated = truncateTooltipParams (text);
        const auto cornerSize = 5.0f;
        auto bounds = juce::Rectangle<int> (width, height).toFloat();

        g.setColour (findColour (juce::TooltipWindow::backgroundColourId));
        g.fillRoundedRectangle (bounds, cornerSize);

        g.setColour (findColour (juce::TooltipWindow::outlineColourId));
        g.drawRoundedRectangle (bounds.reduced (0.5f, 0.5f), cornerSize, 1.0f);

        g.setColour (findColour (juce::TooltipWindow::textColourId));
        g.setFont (makeOverlayDisplayFont());
        g.drawFittedText (truncated, bounds.reduced (6.0f, 2.0f).getSmallestIntegerContainer(),
                          juce::Justification::centred, 1);
    }

private:
    TRScheme scheme { juce::Colours::black, juce::Colours::white, juce::Colours::white, juce::Colours::white };
};
class PromptBar : public juce::Component
{
public:
    PromptBar (const TRScheme& s, float initial01In)
        : PromptBar (s, initial01In, initial01In) {}

    PromptBar (const TRScheme& s, float initial01In, float def01In)
        : colours (s),
          value (juce::jlimit (0.0f, 1.0f, initial01In)),
          defaultVal (juce::jlimit (0.0f, 1.0f, def01In)),
          value01 (value),
          default01 (defaultVal) {}

    void paint (juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat();
        g.setColour (colours.outline);
        g.drawRect (bounds, 4.0f);
        auto inner = bounds.reduced (7.0f, 7.0f);
        g.setColour (colours.bg);
        g.fillRect (inner);
        g.setColour (colours.fg);
        g.fillRect (inner.withWidth (inner.getWidth() * juce::jlimit (0.0f, 1.0f, value)));
    }

    void mouseDown (const juce::MouseEvent& e) override { updateFromMouse (e); }
    void mouseDrag (const juce::MouseEvent& e) override { updateFromMouse (e); }
    void mouseDoubleClick (const juce::MouseEvent&) override { setValue (defaultVal); }

    void setValue (float v)
    {
        value = juce::jlimit (0.0f, 1.0f, v);
        repaint();
        if (onValueChanged)
            onValueChanged (value);
    }

    void setValueSilently (float v)
    {
        value = juce::jlimit (0.0f, 1.0f, v);
        repaint();
    }

    std::function<void (float)> onValueChanged;
    TRScheme colours;
    float value = 0.5f;
    float defaultVal = 0.5f;
    float& value01;
    float& default01;

private:
    void updateFromMouse (const juce::MouseEvent& e)
    {
        auto bounds = getLocalBounds().toFloat().reduced (7.0f, 7.0f);
        setValue ((float) (e.position.x - bounds.getX()) / juce::jmax (1.0f, bounds.getWidth()));
    }
};
class SimpleBarSliderBase : public juce::Slider
{
public:
    explicit SimpleBarSliderBase (const juce::String& n = {}) : juce::Slider (n)
    {
        setSliderStyle (juce::Slider::LinearBar);
        setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    }

    void setMeterEnabled (bool b) { meterEnabled = b; repaint(); }
    void setMeterPeak (float p) { meterPeak = p; repaint(); }
    void setMeterColours (juce::Colour ok, juce::Colour over) { meterOk = ok; meterOver = over; repaint(); }
    void setScheme (const TRScheme& s)
    {
        scheme = s;
        setColour (juce::Slider::trackColourId, s.text);
        setColour (juce::Slider::backgroundColourId, s.bg);
        setColour (juce::Slider::thumbColourId, s.text);
        repaint();
    }
    void setIoMeter (bool enabled, float peak, juce::Colour ok, juce::Colour over)
    {
        meterEnabled = enabled;
        meterPeak = peak;
        meterOk = ok;
        meterOver = over;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        const auto bg = scheme.bg;
        const auto fg = scheme.text;
        g.setColour (bg);
        g.fillRect (r);
        g.setColour (fg);
        g.drawRect (r, 3.0f);
        auto f = r.reduced (5.0f);
        f.setWidth (f.getWidth() * (float) valueToProportionOfLength (getValue()));
        g.fillRect (f);
        if (meterEnabled && meterPeak > 0.00001f)
        {
            auto m = r.reduced (2.0f);
            m.setWidth (m.getWidth() * juce::jlimit (0.0f, 1.0f, meterPeak));
            g.setColour ((meterPeak >= 1.0f ? meterOver : meterOk).withAlpha (0.35f));
            g.fillRect (m);
        }
    }

private:
    TRScheme scheme = makeSimpleSchemeFromPalette (defaultSimplePalette());
    bool meterEnabled = false;
    float meterPeak = 0.0f;
    juce::Colour meterOk = defaultSimplePalette()[2], meterOver = defaultSimplePalette()[3];
};

//======================================================================
//  SimpleBarSliderDecl ÃƒÂ¢Ã¢â€šÂ¬Ã¢â‚¬Â shared bar slider for simple plugins
//  Replaces the per-plugin BarSlider subclass. Plugins wire callbacks
//  and a format instead of overriding mouseDown / getTextFromValue.
//======================================================================
enum class SliderValueFormat
{
    plain,
    percent,
    gainDb,
    frequency,
    milliseconds,
    pan,
    semitones,
    custom
};

class SimpleBarSliderDecl : public SimpleBarSliderBase
{
public:
    using SimpleBarSliderBase::SimpleBarSliderBase;

    std::function<void (juce::Slider&)> onPopup;
    std::function<bool (const juce::MouseEvent&)> onMouseDown;

    void setFormat (SliderValueFormat fmt, int dec = 0, int maxLen = 12)
    {
        valueFormat  = fmt;
        decimals     = dec;
        maxLength    = maxLen;
    }

    void setCustomFormat (std::function<juce::String (double)> fn)
    {
        valueFormat = SliderValueFormat::custom;
        customFn    = std::move (fn);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
        {
            if (onPopup)
            {
                onPopup (*this);
                return;
            }
        }

        if (onMouseDown && onMouseDown (e))
            return;

        juce::Slider::mouseDown (e);
    }

    juce::String getTextFromValue (double v) override
    {
        switch (valueFormat)
        {
            case SliderValueFormat::plain:
                return formatPlain (v);
            case SliderValueFormat::percent:
                return formatPercent (v);
            case SliderValueFormat::gainDb:
                return formatGainDb (v);
            case SliderValueFormat::frequency:
                return formatHz (v);
            case SliderValueFormat::milliseconds:
                return formatMs (v);
            case SliderValueFormat::pan:
                return formatPan (v);
            case SliderValueFormat::semitones:
                return formatSemitones (v);
            case SliderValueFormat::custom:
                if (customFn) return customFn (v);
                break;
        }
        return juce::Slider::getTextFromValue (v);
    }

private:
    SliderValueFormat valueFormat = SliderValueFormat::plain;
    int decimals = 0;
    int maxLength = 12;
    std::function<juce::String (double)> customFn;

    juce::String formatPlain (double v) const
    {
        juce::String t (v, decimals);
        if (maxLength > 0 && t.length() > maxLength)
            t = t.substring (0, maxLength);
        return t;
    }

    juce::String formatPercent (double v) const
    {
        double pct = v * 100.0;
        juce::String t (pct, decimals);
        if (maxLength > 0 && t.length() > maxLength)
            t = t.substring (0, maxLength);
        return t;
    }

    juce::String formatGainDb (double v) const
    {
        if (v <= -80.0)
            return "-INF";
        const double r = std::round (v * 10.0) / 10.0;
        return juce::String (r, 1);
    }

    juce::String formatHz (double v) const
    {
        const double safeHz = juce::jmax (0.0, v);
        if (safeHz < 0.05)
            return juce::String ("0Hz");
        const double disp = std::round (safeHz * 100.0) / 100.0;
        if (disp >= 1000.0)
            return juce::String (disp / 1000.0, 2) + "kHz";
        return juce::String (disp, 2) + "Hz";
    }

    juce::String formatMs (double v) const
    {
        if (v >= 1000.0)
            return juce::String (v / 1000.0, 2) + "s";
        if (v >= 100.0)
            return juce::String (v, 1) + "ms";
        if (v >= 1.0)
            return juce::String (v, 2) + "ms";
        return juce::String (v, 3) + "ms";
    }

    juce::String formatPan (double v) const
    {
        double pct = v * 100.0;
        if (std::abs (pct - 50.0) < 1.0)
            return "C";
        if (pct < 50.0)
            return "L" + juce::String (50.0 - pct, 0);
        return "R" + juce::String (pct - 50.0, 0);
    }

    juce::String formatSemitones (double v) const
    {
        double st = (juce::jlimit (0.0, 1.0, v) - 0.5) * 48.0;
        if (std::abs (st) < 0.005)
            st = 0.0;
        return juce::String (st, decimals);
    }
};

class MainGuiPromptToggleButton : public juce::ToggleButton { public: explicit MainGuiPromptToggleButton(const juce::String& n={}) : juce::ToggleButton(n){} };
class PopupSwatchButton : public juce::TextButton
{
public:
    using juce::TextButton::TextButton;
    std::function<void()> onLeftClick;
    std::function<void()> onRightClick;

    void clicked() override
    {
        if (onLeftClick)
            onLeftClick();
        else
            juce::TextButton::clicked();
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
        {
            if (onRightClick)
                onRightClick();
            return;
        }

        juce::TextButton::mouseUp (e);
    }
};
class PopupClickableLabel : public juce::Label { public: using juce::Label::Label; std::function<void()> onClick; };
class TextLayoutLabel : public juce::Label { public: using juce::Label::Label; };

inline constexpr int kSimpleComboLabelReservePx = 24;
inline constexpr int kSimpleIoComboRowGapPx = 28;
inline constexpr int kSimpleIoComboMinButtonH = 28;
inline constexpr int kSimpleIoComboGridMinHeightPx = kSimpleIoComboMinButtonH * 2 + kSimpleIoComboRowGapPx;
struct SimpleHorizontalLayoutMetrics {
    int margin=24, leftX=24, barX=24, barW=200, valuePad=12, valueX=236, valueW=180, contentW=392;
};
struct SimpleVerticalLayoutConfig { int headerH=132, rowH=56, gap=0, mainRows=10, collapsedButtonRows=2, collapsedSliderBottomRow=1; bool expandedHasSidechainRow=false; };
struct SimpleVerticalLayoutMetrics {
    int rhythm=56, firstRowY=150, rowH=56, gap=0, gapY=10;
    int titleH=60, titleTopPad=34, titleAreaH=70, topMargin=0, betweenSlidersAndButtons=0, bottomMargin=0;
    int box=40, btnRowGap=16, chaosRowY=680, sidechainRowY=900, btnY=860;
    int btnRow1Y=760, btnRow2Y=840, btnRow3Y=920;
    int availableForSliders=0, barH=34, firstGapY=0, topY=150, toggleBarH=24, toggleBarY=108;
    int getRowY(int row) const noexcept { return firstRowY + row*(rowH+gap); }
};
inline SimpleHorizontalLayoutMetrics buildSimpleHorizontalLayout(int editorW,int valueColW){
    SimpleHorizontalLayoutMetrics m;
    m.margin=24; m.leftX=m.margin; m.barX=m.leftX;
    m.barW=juce::jmax(120, editorW/2-24);
    m.valuePad=12; m.valueX=m.barX+m.barW+m.valuePad;
    const int rightEdge = juce::jmax (m.valueX + 90, editorW - m.margin);
    const int availableValueW = juce::jmax (90, rightEdge - m.valueX);
    juce::ignoreUnused (valueColW);
    m.valueW=availableValueW;
    m.contentW=juce::jmax(m.barW, m.valueX + m.valueW - m.leftX);
    return m;
}
inline SimpleVerticalLayoutMetrics buildSimpleVerticalLayout(int editorH, int biasY, bool ioExpanded, const SimpleVerticalLayoutConfig& c){
    SimpleVerticalLayoutMetrics m;
    m.rhythm=c.rowH; m.rowH=c.rowH; m.gap=c.gap; m.gapY=kSimpleComboLabelReservePx + 10;
    m.titleH=50; m.titleTopPad=20; m.titleAreaH=54;

    // Compact shared header: title, collapse bar, and first row use fixed
    // anchors. The variable part is the row pitch, not the checkbox block.
    const int baseFirstRowY = 126;
    const int minFirstRowY = m.titleTopPad + m.titleAreaH + 42;
    m.firstRowY = juce::jmax(baseFirstRowY + biasY, minFirstRowY);
    m.topY=m.firstRowY;
    m.topMargin=juce::jmax(0, m.firstRowY - c.headerH);
    m.box=40; m.btnRowGap=16; m.barH=34; m.toggleBarH=24; m.toggleBarY=m.firstRowY-40;
    m.firstGapY=m.toggleBarY + m.toggleBarH;
    m.betweenSlidersAndButtons=juce::jmax(26, editorH / 28);
    if (ioExpanded) { m.rowH = juce::jmin(m.rowH, 48); m.rhythm = m.rowH; }

    const int rowPitch = 64;
    const int bottomSafeY = editorH - m.box - 24;

    if (! ioExpanded)
    {
        const int collapsedRows = juce::jmax(1, c.collapsedButtonRows);
        const int firstUtilityY = bottomSafeY - (collapsedRows - 1) * rowPitch;
        const int rowsToFit = juce::jmax(1, c.mainRows);
        if (rowsToFit > 1)
        {
            const int availableForRowPitch = firstUtilityY - m.betweenSlidersAndButtons - m.firstRowY - m.barH;
            const int fittedPitch = availableForRowPitch / (rowsToFit - 1);
            m.rowH = juce::jlimit(40, c.rowH, fittedPitch);
            m.rhythm = m.rowH;
        }
        m.btnRow3Y = bottomSafeY;
        m.btnRow2Y = m.btnRow3Y - rowPitch;
        m.btnRow1Y = m.btnRow2Y - rowPitch;
        m.chaosRowY = m.btnRow1Y;
        m.sidechainRowY = m.btnRow3Y;
        m.btnY = (collapsedRows >= 2) ? m.btnRow2Y : m.btnRow3Y;
    }
    else
    {
        const int sidechainRows = c.expandedHasSidechainRow ? 2 : 1;
        m.sidechainRowY = c.expandedHasSidechainRow ? bottomSafeY : (bottomSafeY + rowPitch);
        m.chaosRowY = c.expandedHasSidechainRow ? (m.sidechainRowY - rowPitch) : bottomSafeY;
        m.btnRow3Y = bottomSafeY;
        m.btnRow2Y = m.btnRow3Y - rowPitch;
        m.btnRow1Y = m.btnRow2Y - rowPitch;
        m.btnY = m.btnRow1Y;
        juce::ignoreUnused(sidechainRows);
    }

    const int sliderRows = ioExpanded ? juce::jmax(7, juce::jmin(c.mainRows, 7)) : c.mainRows;
    const int lastSliderBottom = m.getRowY(sliderRows - 1) + m.barH;
    m.bottomMargin=juce::jmax(0, editorH - ((ioExpanded && c.expandedHasSidechainRow ? m.sidechainRowY : m.btnRow3Y) + m.box));
    m.availableForSliders=juce::jmax(0, lastSliderBottom - m.firstRowY);
    return m;
}
inline SimpleVerticalLayoutMetrics buildSimpleVerticalLayout(int editorH, int biasY, bool ioExpanded){ SimpleVerticalLayoutConfig c; return buildSimpleVerticalLayout(editorH,biasY,ioExpanded,c); }
inline juce::Rectangle<int> makeSimpleValueArea(const juce::Rectangle<int>& b,int W){ return {b.getRight()+10,b.getY()-6,juce::jmax(40,W-b.getRight()-18),b.getHeight()+16}; }
inline juce::Rectangle<int> makeSimpleValueArea(const juce::Rectangle<int>& b,const SimpleHorizontalLayoutMetrics&,int W){ return makeSimpleValueArea(b,W); }
inline int simpleRightColumnX(const SimpleHorizontalLayoutMetrics& h) noexcept { return h.valueX; }
inline juce::Rectangle<int> makeSimpleToggleBarArea(int W){ return {24,108,juce::jmax(40,W-48),24}; }
inline juce::Rectangle<int> makeSimpleToggleBarArea(const SimpleHorizontalLayoutMetrics& h,const SimpleVerticalLayoutMetrics& v){ return {h.barX, v.toggleBarY, juce::jmax(40, h.valueX+h.valueW-h.barX), v.toggleBarH}; }
inline int makeSimpleToggleHitWidth(int W) noexcept { return juce::jmax(120,W/2-24); }
inline int makeSimpleToggleHitWidth(const SimpleVerticalLayoutMetrics&) noexcept { return 140; }
inline juce::Rectangle<int> makeSimpleToggleLabelArea(const juce::Component& c,int cr,const juce::String&,const juce::String&){ return {c.getRight()+6,c.getY()-6,juce::jmax(20,cr-c.getRight()-6),c.getHeight()+14}; }
inline juce::String chooseSimpleToggleLabel(const juce::Component& c,int cr,const juce::String& full,const juce::String& shortText){ return (cr-c.getRight()>(int)full.length()*22)?full:shortText; }
inline void setSimplePaintColour(juce::Graphics& g,juce::Colour c){ g.setColour(c); }
inline void setSimpleComponentVisible(juce::Component& c,bool v){ c.setVisible(v); c.setEnabled(v); }
inline void hideSimpleComponent(juce::Component& c){ c.setBounds(0,0,0,0); c.setVisible(false); }
inline void applySimpleComboScheme(juce::ComboBox& c,const TRScheme& s){ c.setColour(juce::ComboBox::backgroundColourId,s.bg); c.setColour(juce::ComboBox::outlineColourId,s.outline); c.setColour(juce::ComboBox::textColourId,s.text); c.setColour(juce::ComboBox::arrowColourId,s.text); }
inline void applySimpleComboScheme(juce::ComboBox& c,const TRScheme& s,bool){ applySimpleComboScheme(c,s); }
inline void applySimpleLabelTextColour(juce::Label& l,juce::Colour c){ l.setColour(juce::Label::textColourId,c); }
inline void applySimpleTransparentSliderColours(juce::Slider& s,const TRScheme& sc){ s.setColour(juce::Slider::trackColourId,sc.text); s.setColour(juce::Slider::backgroundColourId,sc.bg); s.setColour(juce::Slider::thumbColourId,sc.text); }
inline void configureSimpleTransparentLabel(juce::Label& l,juce::Colour c){ l.setColour(juce::Label::backgroundColourId,juce::Colours::transparentBlack); l.setColour(juce::Label::textColourId,c); }
inline void configureSimpleTransparentLabel(juce::Label& l,const TRScheme& s){ configureSimpleTransparentLabel(l, s.text); }
inline void configureSimpleTransparentDisplayLabel(juce::Label& l,const TRScheme& s){ configureSimpleTransparentLabel(l,s); l.setColour(juce::Label::outlineColourId,juce::Colours::transparentBlack); l.setOpaque(false); }
inline void centreSimpleCombo(juce::ComboBox& c){ c.setJustificationType(juce::Justification::centred); }

//======================================================================
//  applySimplePalette ÃƒÂ¢Ã¢â€šÂ¬Ã¢â‚¬Â one-call colour application for the whole editor
//======================================================================
inline TRScheme applySimplePalette (const std::array<juce::Colour,4>& palette,
                                     SimpleLookAndFeel& lnf,
                                     std::initializer_list<juce::Label*> labels,
                                     std::initializer_list<juce::Slider*> sliders,
                                     std::initializer_list<juce::ComboBox*> combos)
{
    TRScheme scheme = makeSimpleSchemeFromPalette (palette);
    lnf.setScheme (scheme);

    for (auto* l : labels)
        configureSimpleTransparentLabel (*l, scheme);

    for (auto* s : sliders)
        if (auto* b = dynamic_cast<SimpleBarSliderBase*> (s))
            b->setScheme (scheme);

    for (auto* c : combos)
        applySimpleComboScheme (*c, scheme, false);

    return scheme;
}

//======================================================================
//  SimpleUIController ÃƒÂ¢Ã¢â€šÂ¬Ã¢â‚¬Â CRT, I/O meters, overlay, lifecycle helpers
//======================================================================
namespace SimpleUIController
{

template <typename CrtT>
inline void applyCrt (bool enabled,
                       juce::Timer& timer,
                       juce::Component& editor,
                       CrtT& crtEffect,
                       float& /*crtTime*/,
                       int crtHz = 10, int idleHz = 4, int meterHz = 24)
{
    // `ui_fx_tail` is a legacy persisted key from the old Graphic FX era.
    // Current simple-plugin UI uses I/O FX only; never let old standalone
    // settings resurrect the CRT post-process during validation or runtime.
    juce::ignoreUnused (enabled, idleHz, crtHz);
    crtEffect.setEnabled (false);
    editor.setComponentEffect (nullptr);
    timer.stopTimer();
    timer.startTimerHz (meterHz);
}

inline void updateIoMeters (const std::array<juce::Colour,4>& defaultPalette,
                              const std::array<juce::Colour,4>& customPalette,
                              bool useCustomPalette,
                              SimpleBarSliderBase& inputSlider,
                              SimpleBarSliderBase& outputSlider,
                              bool ioFxEnabled,
                              double& lastInputSignalMs,
                              double& lastOutputSignalMs,
                              float inputPeak, float outputPeak)
{
    const auto& palette = useCustomPalette ? customPalette : defaultPalette;
    const auto ok   = palette[2];
    const auto over = palette[3];
    const double now = juce::Time::getMillisecondCounterHiRes();
    constexpr double holdMs = 5000.0;
    constexpr float  activeThreshold = 0.0001f;

    if (inputPeak  > activeThreshold) lastInputSignalMs  = now;
    if (outputPeak > activeThreshold) lastOutputSignalMs = now;

    const bool inActive  = ioFxEnabled && ((now - lastInputSignalMs)  <= holdMs);
    const bool outActive = ioFxEnabled && ((now - lastOutputSignalMs) <= holdMs);

    inputSlider.setIoMeter  (inActive,  inputPeak,  ok, over);
    outputSlider.setIoMeter (outActive, outputPeak, ok, over);
}

inline void setOverlayActive (juce::Component& editor,
                               PromptOverlay& overlay,
                               bool& overlayActive,
                               bool shouldBeActive,
                               SimpleLookAndFeel& lnf)
{
    if (overlayActive == shouldBeActive)
        return;

    overlayActive = shouldBeActive;
    overlay.setBounds (editor.getLocalBounds());
    setSimpleComponentVisible (overlay, shouldBeActive);

    if (shouldBeActive)
        overlay.toFront (false);

    editor.repaint();

    if (overlayActive)
        overlay.toFront (false);

    anchorEditorOwnedPromptWindows (editor, lnf);
}

inline void anchorPromptsOnMove (juce::Component& editor,
                                  bool overlayActive,
                                  PromptOverlay& overlay,
                                  SimpleLookAndFeel& lnf)
{
    if (overlayActive)
        overlay.toFront (false);
    anchorEditorOwnedPromptWindows (editor, lnf);
}

    inline void darkenWindowBackground_Hwnd (juce::Component& editor)
    {
       #if JUCE_WINDOWS
        if (auto* peer = editor.getPeer())
            if (auto nativeHandle = peer->getNativeHandle())
            {
                static HBRUSH blackBrush = CreateSolidBrush (RGB (0, 0, 0));
                SetClassLongPtr (static_cast<HWND> (nativeHandle),
                                 GCLP_HBRBACKGROUND,
                                 reinterpret_cast<LONG_PTR> (blackBrush));
            }
       #endif
    }

} // namespace SimpleUIController

// Forward declarations needed for two-phase lookup in C++20
template<class OpenFn, class ToggleFn> inline bool routeSimpleTogglePromptHit(const juce::MouseEvent& e, juce::Point<int> p, juce::Button& b, juce::Rectangle<int> labelArea, juce::Component* display, OpenFn openFn, ToggleFn toggleFn, bool popupOnly, bool allowLeftToggle);
template<class OpenFn> inline bool routeSimpleFilterPromptHit(const juce::MouseEvent& e, juce::Point<int> p, const juce::Component& filterBar, juce::Rectangle<int> valueArea, OpenFn openFn);
template<class Fn> inline bool routeSimpleTogglePromptHit(juce::Point<int> p, const juce::Component& t, Fn&& fn, const juce::Component* d);
inline juce::Font makeScrollPromptValueFont();

//======================================================================
//  SimpleMouseRouter — shared mouse-event routing for simple plugins
//======================================================================
struct SimpleMouseRouter
{
    struct ToggleBinding
    {
        juce::Button*      button      = nullptr;
        juce::Rectangle<int> labelArea;
        juce::Component*   display     = nullptr;
        std::function<void()> onRightClick;
        bool               allowLeftToggle = false;
    };

    struct DefaultBinding
    {
        juce::Slider* slider = nullptr;
        double        defaultValue = 0.0;
    };

    // Returns true if the event was fully handled.
    template <typename EditorT>
    static bool routeMouseDown (EditorT& editor,
                                 const juce::MouseEvent& e,
                                 juce::Point<int> p,
                                 const juce::Rectangle<int>& toggleBarArea,
                                 bool& ioExpanded,
                                 juce::Slider& modSlider,
                                 const juce::Rectangle<int>& modValueArea,
                                 std::function<bool()> isModHarmEnabledFn,
                                 std::function<void(bool)> setModHarmEnabledFn,
                                 std::function<juce::String(bool)> modHarmTooltipFn,
                                 std::function<void()> refreshLegendFn,
                                 juce::Component& filterBar,
                                 const juce::Rectangle<int>& filterValueArea,
                                 std::function<void()> openFilterPromptFn,
                                 std::function<juce::Slider*(juce::Point<int>)> getSliderForValueAreaFn,
                                 std::function<void(juce::Slider&)> openNumericFn,
                                 const juce::Rectangle<int>& infoIconArea,
                                 bool crtEnabled,
                                 std::function<void()> openInfoPopupFn,
                                 std::initializer_list<ToggleBinding> toggles)
    {
        juce::ignoreUnused (modSlider, modValueArea, isModHarmEnabledFn, setModHarmEnabledFn, modHarmTooltipFn, refreshLegendFn);

        // IO toggle bar
        if (toggleBarArea.contains (p))
        {
            ioExpanded = ! ioExpanded;
            editor.resized();
            editor.repaint();
            return true;
        }

        // MOD HARM interaction area (right-click)
        if (modValueArea.contains (p) && e.mods.isPopupMenu()
            && isModHarmEnabledFn)
        {
            const bool newState = ! isModHarmEnabledFn();
            setModHarmEnabledFn (newState);
            if (refreshLegendFn) refreshLegendFn();
            editor.repaint (modValueArea.expanded (4));
            if (modHarmTooltipFn)
            {
                const auto tip = modHarmTooltipFn (newState);
                showSimplePersistentTooltip (editor, PromptHostBridge::tooltip (&editor).get(), modValueArea, tip);
            }
            return true;
        }

        // Filter bar
        if (routeSimpleFilterPromptHit (e, p, filterBar, filterValueArea, openFilterPromptFn))
            return true;

        // Right-click on value area -> numeric popup
        if (e.mods.isPopupMenu() && getSliderForValueAreaFn && openNumericFn)
        {
            if (auto* slider = getSliderForValueAreaFn (p))
            {
                openNumericFn (*slider);
                return true;
            }
        }

        // Info gear
        {
            auto area = infoIconArea;
            if (crtEnabled)
                area = area.expanded (4, 0);
            if (area.contains (p))
            {
                openInfoPopupFn();
                return true;
            }
        }

        // Toggle prompt hits
        for (auto& tb : toggles)
            if (routeSimpleTogglePromptHit (e, p, *tb.button, tb.labelArea,
                                             tb.display, tb.onRightClick,
                                             nullptr, false, tb.allowLeftToggle))
                return true;

        return false;
    }

    template <typename EditorT>
    static bool routeMouseDoubleClick (EditorT& editor,
                                        juce::Point<int> p,
                                        std::function<juce::Slider*(juce::Point<int>)> getSliderFn,
                                        std::initializer_list<DefaultBinding> defaults)
    {
        juce::ignoreUnused (editor);
        if (auto* slider = getSliderFn (p))
        {
            for (auto& d : defaults)
                if (d.slider == slider)
                {
                    slider->setValue (d.defaultValue, juce::sendNotificationSync);
                    return true;
                }
        }
        return false;
    }

    static void checkSliderBarDoubleClick (juce::Point<int> p,
                                            std::initializer_list<juce::Slider*> sliders)
    {
        for (auto* s : sliders)
            if (s != nullptr && s->getBounds().contains (p) && s->isDoubleClickReturnEnabled())
            {
                s->setValue (s->getDoubleClickReturnValue(), juce::sendNotificationSync);
                return;
            }
    }
};


} // namespace TR

#include "SimpleMainPanel.h"

namespace TR
{
struct SimpleSliderValueAreaHit{ int index=0; juce::Slider* slider=nullptr; bool requireVisible=true; bool requireEnabled=true; juce::Rectangle<int> area; SimpleSliderValueAreaHit()=default; SimpleSliderValueAreaHit(int i, juce::Slider* s, bool v=true, bool e=true):index(i),slider(s),requireVisible(v),requireEnabled(e){} SimpleSliderValueAreaHit(juce::Slider* s, juce::Rectangle<int> r):slider(s),area(r){} };
inline juce::Slider* findSimpleSliderForValueAreaPoint(juce::Point<int> p,std::initializer_list<SimpleSliderValueAreaHit> hs){ for(auto& h:hs) if(h.slider&&h.area.contains(p)) return h.slider; return nullptr; }
template<size_t N> inline juce::Slider* findSimpleSliderForValueAreaPoint(juce::Point<int> p,const std::array<juce::Rectangle<int>,N>& areas,std::initializer_list<SimpleSliderValueAreaHit> hs){ for(auto& h:hs){ if(h.slider==nullptr) continue; if(h.requireVisible && !h.slider->isVisible()) continue; if(h.requireEnabled && !h.slider->isEnabled()) continue; if(h.index>=0 && (size_t)h.index<N && areas[(size_t)h.index].contains(p)) return h.slider; } return nullptr; }
inline bool simpleToggleOrDisplayHit(juce::Point<int> p,const juce::Component& t,const juce::Component* d=nullptr){ if(!t.isVisible()) return false; return t.getBounds().contains(p)||(d&&d->isVisible()&&d->getBounds().contains(p)); }
template<class Fn> inline bool routeSimpleTogglePromptHit(juce::Point<int> p,const juce::Component& t,Fn&& fn,const juce::Component* d=nullptr){ if(!simpleToggleOrDisplayHit(p,t,d)) return false; fn(); return true; }
template<class OpenFn, class ToggleFn> inline bool routeSimpleTogglePromptHit(const juce::MouseEvent& e, juce::Point<int> p, juce::Button& b, juce::Rectangle<int> labelArea, juce::Component* display, OpenFn openFn, ToggleFn toggleFn, bool popupOnly=false, bool allowLeftToggle=false){ if(!b.isVisible()) return false; const bool hit=b.getBounds().contains(p)||labelArea.contains(p)||(display&&display->isVisible()&&display->getBounds().contains(p)); if(!hit) return false; if(e.mods.isPopupMenu() || popupOnly){ if constexpr(!std::is_same_v<std::decay_t<OpenFn>, std::nullptr_t>) openFn(); return true; } if(allowLeftToggle){ b.setToggleState(!b.getToggleState(), juce::sendNotificationSync); if constexpr(!std::is_same_v<std::decay_t<ToggleFn>, std::nullptr_t>) toggleFn(); return true; } return false; }
template<class OpenFn> inline bool routeSimpleFilterPromptHit(const juce::MouseEvent& e, juce::Point<int> p, const juce::Component& filterBar, juce::Rectangle<int> valueArea, OpenFn openFn){ if(!e.mods.isPopupMenu()) return false; if(!filterBar.isVisible()) return false; if(filterBar.getBounds().contains(p) || valueArea.contains(p)){ openFn(); return true; } return false; }
struct SimpleTooltipHit{ juce::Rectangle<int> area; std::function<juce::String()> text; SimpleTooltipHit()=default; SimpleTooltipHit(juce::Rectangle<int> a, std::function<juce::String()> t):area(a),text(std::move(t)){} SimpleTooltipHit(juce::Rectangle<int> a, juce::String t):area(a),text([t]{ return t; }){} };
inline juce::Rectangle<int> makeSimpleSliderHoverArea(const juce::Slider& s){ return s.getBounds().expanded(0,8); }
inline juce::Rectangle<int> makeSimpleSliderHoverArea(const juce::Slider& s, juce::Rectangle<int> valueArea){ return s.getBounds().getUnion(valueArea).expanded(0,8); }
inline juce::Rectangle<int> makeSimpleTitleHitArea(int W){ return {20,28,juce::jmax(80,W-130),70}; }
inline juce::Rectangle<int> makeSimpleTitleHitArea(const SimpleHorizontalLayoutMetrics&, const SimpleVerticalLayoutMetrics& v, int W, juce::Rectangle<int> info, const juce::String&, const juce::String&, const juce::Font&){ return {20,v.titleTopPad,juce::jmax(80,juce::jmin(W-44, info.getX()-24)),v.titleAreaH}; }
inline void clearSimpleHoverTooltip(std::unique_ptr<juce::TooltipWindow>& tw){ if(tw) tw->hideTip(); }
inline void clearSimpleHoverTooltip(juce::TooltipWindow* tw, juce::Point<int> p={-10000,-10000}){ juce::ignoreUnused(p); if(tw) tw->hideTip(); }
template<class T> inline bool routeSimpleHoverTooltip(juce::Point<int> p,T& tw,std::initializer_list<SimpleTooltipHit> hs){ for(auto& h:hs) if(h.area.contains(p)){ if(tw) tw->displayTip(p,truncateTooltipParams(h.text?h.text():juce::String())); return true;} if(tw) tw->hideTip(); return false; }
template<class T> inline bool routeSimpleHoverTooltip(T& tw, juce::Point<int> p, std::initializer_list<SimpleTooltipHit> hs){ return routeSimpleHoverTooltip(p, tw, hs); }
template<class T> inline void showSimplePersistentTooltip(T& tw,juce::Point<int> p,const juce::String& text){ if(tw) tw->displayTip(p,truncateTooltipParams(text)); }
inline void showSimplePersistentTooltip(juce::Component& owner, juce::TooltipWindow* tw, juce::Rectangle<int> area, const juce::String& text){ if(tw) tw->displayTip(owner.localPointToGlobal(area.getCentre()), truncateTooltipParams(text)); }
inline juce::String formatGainFaderDbShared(float db){ return db<=-143.5f?"-INF dB":juce::String(db,1)+" dB"; } inline juce::String formatGainFaderDbCompactShared(float db){ return formatGainFaderDbShared(db); } inline bool isGainFaderFloorShared(float db) noexcept { return db<=-143.5f; }
inline juce::String formatInlineFrequencyShared(float hz){ return hz>=1000.0f?juce::String(hz/1000.0f,2)+"kHz":juce::String(hz,0)+"Hz"; } inline juce::String formatDelayMsTooltipShared(float ms){ return juce::String(ms,1)+" ms"; } inline juce::String formatDelayMsTooltipShared(float ms,bool spaced){ return juce::String(ms,0)+(spaced?" ms":"ms"); } inline juce::String formatDelayMsTooltipShared(int ms,bool spaced){ return juce::String(ms)+(spaced?" ms":"ms"); } inline juce::String formatMidiChannelTooltipShared(int ch,int d){ return "CH "+juce::String(ch)+" / "+juce::String(d)+"ms"; } inline juce::String formatChaosTooltipShared(float a,float s){ return "AMT "+juce::String(a,1)+"% / SPD "+juce::String(s,1)+"%"; } inline juce::String formatModHarmTextShared(int st){ return st==0?"H0":juce::String(st>0?"H+":"H")+juce::String(st); } inline juce::String truncateTooltipParams(const juce::String& text, int maxParams){ int count=0; for(int i=1;i<text.length()-1;++i){ if((text[i]=='/'||text[i]=='|')&&text[i-1]==' '&&text[i+1]==' '){ if(++count>=maxParams)return text.substring(0,i-1); } } return text; }
inline juce::String formatModHarmTooltipShared(bool on){ return on?"HARM: ON":"HARM: OFF"; }
inline juce::String formatSidechainTooltipShared(float g,float sm,bool hpOn,float hp,int hpS,bool lpOn,float lp,int lpS){ return "GAIN "+formatGainFaderDbShared(g)+" / SMTH "+juce::String(sm,1)+"% / HP "+(hpOn?formatInlineFrequencyShared(hp)+" "+juce::String(hpS)+"dB":"OFF")+" / LP "+(lpOn?formatInlineFrequencyShared(lp)+" "+juce::String(lpS)+"dB":"OFF"); }
inline juce::String formatSidechainTooltipShared(float g,float sm,float pol,bool hpOn,float hp,int hpS,bool lpOn,float lp,int lpS){ return "GAIN "+formatGainFaderDbShared(g)+" / SMTH "+juce::String(sm,1)+"% / POL "+juce::String(pol,2)+" / HP "+(hpOn?formatInlineFrequencyShared(hp)+" "+juce::String(hpS)+"dB":"OFF")+" / LP "+(lpOn?formatInlineFrequencyShared(lp)+" "+juce::String(lpS)+"dB":"OFF"); }

inline juce::String formatGainFaderDbShared(float db, float){ return formatGainFaderDbShared(db); }
inline juce::String formatGainFaderDbCompactShared(float db, float){ return formatGainFaderDbCompactShared(db); }
inline bool isGainFaderFloorShared(float db, float floorDb) noexcept { return db <= floorDb + 0.5f; }
inline juce::String formatModHarmTextShared(double value, bool harmonicMode){ return harmonicMode ? formatModHarmTextShared((int)std::lround(value)) : juce::String(value, 2); }
inline juce::String formatMidiChannelTooltipShared(int ch,int delayMs,bool){ return formatMidiChannelTooltipShared(ch, delayMs); }
inline juce::String formatChaosTooltipShared(float amount,float speed,float,float){ return formatChaosTooltipShared(amount, speed); }
template<class... Args> inline juce::String formatSidechainTooltipShared(float gain,float smooth, Args&&...){ return "GAIN "+formatGainFaderDbShared(gain)+" / SMTH "+juce::String(smooth,1)+"%"; }
struct FilterPromptSpec{ const char *hpParam=nullptr,*lpParam=nullptr,*hpOnParam=nullptr,*lpOnParam=nullptr,*hpSlopeParam=nullptr,*lpSlopeParam=nullptr; float freqMin=20,freqMax=20000,hpDefault=20,lpDefault=20000; int slopeMin=0,slopeMax=2; std::function<void()> refreshFilterDisplay; };
struct SidechainPromptSpec:FilterPromptSpec{ const char *gainParam=nullptr,*smoothParam=nullptr,*polParam=nullptr; float gainMin=-144,gainMax=24,gainDefault=0,gainSkew=1,smoothMin=0,smoothMax=100,smoothDefault=0,polMin=-1,polMax=1,polDefault=1; std::function<void()> refreshTooltip; };
enum class NumericEntryPromptInputKind { decimal, integer, frequency, time, percent, text, SignedText, SyncDivision, HarmonicStep };
struct NumericEntryPromptSpec{ juce::Slider* slider=nullptr; juce::String title,label,prefix,suffix,suffixShort,unit,currentDisplay,worstCaseText; double currentValue=0,defaultValue=0,minValue=0,maxValue=1; int decimals=1,maxDecimals=1,maxLength=12; bool clampDecimalsOnTextChange=true; NumericEntryPromptInputKind inputKind=NumericEntryPromptInputKind::decimal; std::function<juce::String(double)> formatValue; std::function<double(const juce::String&)> parseValue; std::function<void(double)> applyValue; std::function<void(const juce::String&)> onAccept; std::function<void()> restoreValue; };
struct SimpleChaosPromptBinding{ const char* amountParamId=nullptr; const char* speedParamId=nullptr; float currentAmount=0,currentSpeed=0; };
struct EchoGrainPromptSpec{ const char *modeParam=nullptr,*smoothParam=nullptr,*sizeParam=nullptr,*pitchParam=nullptr; int modeDefault=0; float smoothMin=0,smoothMax=1,smoothDefault=1,sizeMinMs=1,sizeMaxMs=1000,sizeDefaultMs=130,pitchMinSt=-24,pitchMaxSt=24,pitchDefaultSt=0; std::function<void(int,float,float,float)> refreshTooltip; };
inline float getParameterPlain(juce::AudioProcessorValueTreeState& vts,const char* id,float fallback);
inline void setParameterPlain(juce::AudioProcessorValueTreeState& vts,const char* id,float val);
inline float logFreqToNorm(float hz,float minHz,float maxHz);
inline float normToLogFreq(float n,float minHz,float maxHz);
template<class E,class P,class S>
class SimpleFilterBarComponent : public juce::Component
{
public:
    enum LastTouched { HP, LP };

    void setOwner(E* e) { owner = e; }
    void setScheme(const S& s) { scheme = s; repaint(); }
    void updateFromProcessor() { repaint(); }
    LastTouched getLastTouched() const noexcept { return last; }

    void paint(juce::Graphics& g) override
    {
        auto r = getLocalBounds();
        g.setColour(scheme.text);
        g.drawRect(r, 3);

        if (owner == nullptr)
            return;

        const auto hp = currentHpHz();
        const auto lp = currentLpHz();
        drawMarker(g, hp, isHpOn());
        drawMarker(g, lp, isLpOn());
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (owner == nullptr)
            return;

        if (e.mods.isPopupMenu())
        {
            owner->openFilterPrompt();
            return;
        }

        last = nearestMarker(e.position.toInt());
        applyFromPoint(e.position.toInt());
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        applyFromPoint(e.position.toInt());
    }

    void mouseMove(const juce::MouseEvent& e) override
    {
        showFrequencyTooltip(e.position.toInt(), nearestMarker(e.position.toInt()));
    }

    void mouseExit(const juce::MouseEvent&) override
    {
        if (owner != nullptr)
            clearSimpleHoverTooltip(PromptHostBridge::tooltip(owner).get());
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (owner == nullptr) return;
        const auto target = nearestMarker (e.position.toInt());
        if (target == HP)
            setParameterPlain (owner->audioProcessor.apvts, P::kParamFilterHpOn, isHpOn() ? 0.0f : 1.0f);
        else
            setParameterPlain (owner->audioProcessor.apvts, P::kParamFilterLpOn, isLpOn() ? 0.0f : 1.0f);
        repaint();
        owner->repaint();
    }

private:
    float currentHpHz() const
    {
        return currentHz(P::kParamFilterHpFreq, P::kFilterHpFreqDefault);
    }

    float currentLpHz() const
    {
        return currentHz(P::kParamFilterLpFreq, P::kFilterLpFreqDefault);
    }

    float currentHz(const char* id, float fallback) const
    {
        if (owner == nullptr)
            return fallback;

        return juce::jlimit(P::kFilterFreqMin, P::kFilterFreqMax,
                            getParameterPlain(owner->audioProcessor.apvts, id, fallback));
    }

    bool isHpOn() const
    {
        return owner != nullptr && getParameterPlain(owner->audioProcessor.apvts, P::kParamFilterHpOn, 0.0f) > 0.5f;
    }

    bool isLpOn() const
    {
        return owner != nullptr && getParameterPlain(owner->audioProcessor.apvts, P::kParamFilterLpOn, 0.0f) > 0.5f;
    }

    int markerX(float hz) const
    {
        const auto r = getLocalBounds();
        const float n = logFreqToNorm(hz, P::kFilterFreqMin, P::kFilterFreqMax);
        return r.getX() + juce::roundToInt(n * (float) juce::jmax(1, r.getWidth() - 1));
    }

    void drawMarker(juce::Graphics& g, float hz, bool enabled)
    {
        const auto r = getLocalBounds();
        const int x = markerX(hz);
        g.setColour(scheme.text.withAlpha(enabled ? 0.95f : 0.32f));
        g.fillRect(x - 2, r.getY() + 4, 4, juce::jmax(1, r.getHeight() - 8));
    }

    LastTouched nearestMarker(juce::Point<int> p) const
    {
        const int hpDx = std::abs(p.x - markerX(currentHpHz()));
        const int lpDx = std::abs(p.x - markerX(currentLpHz()));
        return hpDx <= lpDx ? HP : LP;
    }

    float hzFromPoint(juce::Point<int> p) const
    {
        const auto r = getLocalBounds();
        const float n = (float) (p.x - r.getX()) / (float) juce::jmax(1, r.getWidth() - 1);
        return normToLogFreq(juce::jlimit(0.0f, 1.0f, n), P::kFilterFreqMin, P::kFilterFreqMax);
    }

    void applyFromPoint(juce::Point<int> p)
    {
        if (owner == nullptr)
            return;

        auto& vts = owner->audioProcessor.apvts;
        const float hz = hzFromPoint(p);

        if (last == HP)
        {
            setParameterPlain(vts, P::kParamFilterHpFreq, hz);
            setParameterPlain(vts, P::kParamFilterHpOn, 1.0f);
        }
        else
        {
            setParameterPlain(vts, P::kParamFilterLpFreq, hz);
            setParameterPlain(vts, P::kParamFilterLpOn, 1.0f);
        }

        repaint();
        owner->repaint();
        showFrequencyTooltip(p, last);
    }

    void showFrequencyTooltip(juce::Point<int> p, LastTouched touched)
    {
        if (owner == nullptr)
            return;

        if (auto* tw = PromptHostBridge::tooltip(owner).get())
        {
            const auto hz = touched == HP ? currentHpHz() : currentLpHz();
            const auto prefix = touched == HP ? juce::String("HP ") : juce::String("LP ");
            tw->displayTip(localPointToGlobal(p), prefix + formatInlineFrequencyShared(hz));
        }
    }

    E* owner = nullptr;
    S scheme{};
    LastTouched last = HP;
};
template<class E,class P,class S> class SimpleDualMixBarComponent:public juce::Component{ public: enum LastTouched{DRY,WET}; void setOwner(E* e){owner=e;} void setScheme(const S& s){scheme=s; repaint();} void updateFromProcessor(){repaint();} float getDryLevel() const noexcept{return dry;} float getWetLevel() const noexcept{return wet;} LastTouched getLastTouched() const noexcept{return last;} void paint(juce::Graphics& g) override{g.setColour(scheme.text); g.drawRect(getLocalBounds(),3);} private:E* owner=nullptr; S scheme{}; float dry=0,wet=0; LastTouched last=WET; };
inline float getParameterPlain(juce::AudioProcessorValueTreeState& vts,const char* id,float fallback=0.0f){ if(id) if(auto* r=vts.getRawParameterValue(id)) return r->load(); return fallback; }
inline void setParameterPlain(juce::AudioProcessorValueTreeState& vts,const char* id,float val){ if(id) if(auto* p=vts.getParameter(id)) p->setValueNotifyingHost(p->convertTo0to1(val)); }
inline float logFreqToNorm(float hz,float minHz,float maxHz){ minHz=juce::jmax(1.0f,minHz); maxHz=juce::jmax(minHz+1.0f,maxHz); return juce::jlimit(0.0f,1.0f,std::log(juce::jlimit(minHz,maxHz,hz)/minHz)/std::log(maxHz/minHz)); }
inline float normToLogFreq(float n,float minHz,float maxHz){ minHz=juce::jmax(1.0f,minHz); maxHz=juce::jmax(minHz+1.0f,maxHz); return minHz*std::pow(maxHz/minHz,juce::jlimit(0.0f,1.0f,n)); }

} // namespace TR

#include "SimplePrompts.h"
#include "SimpleInteraction.h"
#include "SimpleEditorLifecycle.h"

namespace TR
{

//======================================================================
//  LoaderLookAndFeel — shared L&F for SAT-TR / CAB-TR loader plugins
//======================================================================
class LoaderLookAndFeel : public juce::LookAndFeel_V4
{
public:
    void setScheme (const TRScheme& s)
    {
        scheme = s;
        applySchemeToLookAndFeel (*this, scheme);
    }

    const TRScheme& getScheme() const noexcept { return scheme; }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos, float, float,
                           const juce::Slider::SliderStyle, juce::Slider&) override
    {
        const juce::Rectangle<float> r ((float) x, (float) y, (float) width, (float) height);
        g.setColour (scheme.outline);
        g.drawRect (r, 4.0f);

        const float pad = 7.0f;
        auto inner = r.reduced (pad);
        g.setColour (scheme.bg);
        g.fillRect (inner);

        const float fillW = juce::jlimit (0.0f, inner.getWidth(), sliderPos - inner.getX());
        g.setColour (scheme.fg);
        g.fillRect (inner.withWidth (fillW));
    }

    void drawTickBox (juce::Graphics& g, juce::Component& button,
                      float x, float y, float w, float h,
                      bool ticked, bool, bool, bool) override
    {
        juce::ignoreUnused (x, y, w, h);

        const auto local = button.getLocalBounds().toFloat().reduced (1.0f);
        const float side = juce::jlimit (14.0f,
                                         juce::jmax (14.0f, local.getHeight() - 2.0f),
                                         std::round (local.getHeight() * 0.65f));

        auto r = juce::Rectangle<float> (local.getX() + 2.0f,
                                          local.getCentreY() - (side * 0.5f),
                                          side,
                                          side).getIntersection (local);

        if (ticked)
        {
            g.setColour (scheme.outline);
            g.fillRect (r);
        }
        else
        {
            g.setColour (scheme.outline);
            g.drawRect (r, 4.0f);

            const float innerInset = juce::jlimit (1.0f, side * 0.45f, side * UiMetrics::tickBoxInnerInsetRatio);
            g.setColour (scheme.bg);
            g.fillRect (r.reduced (innerInset));
        }
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& button,
                           bool shouldDrawButtonAsHighlighted,
                           bool shouldDrawButtonAsDown) override
    {
        const auto local = button.getLocalBounds().toFloat().reduced (1.0f);
        const float side = juce::jlimit (14.0f,
                                         juce::jmax (14.0f, local.getHeight() - 2.0f),
                                         std::round (local.getHeight() * 0.65f));

        drawTickBox (g, button, 0, 0, 0, 0,
                     button.getToggleState(), button.isEnabled(),
                     shouldDrawButtonAsHighlighted, shouldDrawButtonAsDown);

        const float textX = local.getX() + 2.0f + side + 2.0f;
        auto textArea = button.getLocalBounds().toFloat();
        textArea.removeFromLeft (textX);

        g.setColour (button.findColour (juce::ToggleButton::textColourId));

        float fontSize = juce::jlimit (12.0f, 40.0f, (float) button.getHeight() - 6.0f);
        const auto text = button.getButtonText();
        const float availW = textArea.getWidth();
        if (availW > 0)
        {
            juce::Font testFont (juce::FontOptions (fontSize).withStyle ("Bold"));
            juce::GlyphArrangement ga;
            ga.addLineOfText (testFont, text, 0.0f, 0.0f);
            const float neededW = ga.getBoundingBox (0, -1, false).getWidth();
            if (neededW > availW)
                fontSize = juce::jmax (8.0f, fontSize * (availW / neededW));
        }

        g.setFont (juce::Font (juce::FontOptions (fontSize).withStyle ("Bold")));
        g.drawText (text, textArea, juce::Justification::centredLeft, false);
    }

    void drawButtonBackground (juce::Graphics& g,
                               juce::Button& button,
                               const juce::Colour& backgroundColour,
                               bool shouldDrawButtonAsHighlighted,
                               bool shouldDrawButtonAsDown) override
    {
        auto fill = backgroundColour;
        if (shouldDrawButtonAsDown)
            fill = fill.brighter (0.12f);
        else if (shouldDrawButtonAsHighlighted)
            fill = fill.brighter (0.06f);

        g.setColour (fill);
        g.fillRect (button.getLocalBounds());
        g.setColour (scheme.outline);
        g.drawRect (button.getLocalBounds().reduced (1), 3);
    }

    void drawAlertBox (juce::Graphics& g,
                       juce::AlertWindow& alert,
                       const juce::Rectangle<int>& textArea,
                       juce::TextLayout& textLayout) override
    {
        auto bounds = alert.getLocalBounds();
        g.setColour (scheme.bg);
        g.fillRect (bounds);
        g.setColour (scheme.outline);
        g.drawRect (bounds.reduced (1), 3);
        g.setColour (scheme.text);
        textLayout.draw (g, textArea.toFloat());
    }

    void drawBubble (juce::Graphics& g,
                     juce::BubbleComponent&,
                     const juce::Point<float>&,
                     const juce::Rectangle<float>& body) override
    {
        drawOverlayPanel (g,
                          body.getSmallestIntegerContainer(),
                          findColour (juce::TooltipWindow::backgroundColourId),
                          findColour (juce::TooltipWindow::outlineColourId));
    }

    void drawScrollbar (juce::Graphics& g, juce::ScrollBar&,
                        int x, int y, int width, int height,
                        bool isScrollbarVertical, int thumbStart, int thumbSize,
                        bool isMouseOver, bool isMouseDown) override
    {
        juce::ignoreUnused (x, y, width, height);

        const auto thumbColour = scheme.text.withAlpha (isMouseDown ? 0.7f
                                                      : isMouseOver ? 0.5f
                                                                    : 0.3f);
        constexpr float barThickness = 7.0f;
        constexpr float cornerRadius = 3.5f;

        if (isScrollbarVertical)
        {
            const float bx = (float) (x + width) - barThickness - 1.0f;
            g.setColour (thumbColour);
            g.fillRoundedRectangle (bx, (float) thumbStart, barThickness, (float) thumbSize, cornerRadius);
        }
        else
        {
            const float by = (float) (y + height) - barThickness - 1.0f;
            g.setColour (thumbColour);
            g.fillRoundedRectangle ((float) thumbStart, by, (float) thumbSize, barThickness, cornerRadius);
        }
    }

    void drawComboBox (juce::Graphics& g, int width, int height,
                       bool, int, int, int, int, juce::ComboBox&) override
    {
        const juce::Rectangle<int> r (0, 0, width, height);
        g.setColour (scheme.bg);
        g.fillRect (r);
        g.setColour (scheme.outline);
        g.drawRect (r, 3);
    }

    void drawPopupMenuBackground (juce::Graphics& g, int width, int height) override
    {
        g.fillAll (scheme.bg);
        g.setColour (scheme.outline);
        g.drawRect (0, 0, width, height, 2);
    }

    juce::Font getComboBoxFont (juce::ComboBox& box) override
    {
        const float h = juce::jlimit (12.0f, 24.0f, box.getHeight() * 0.59f);
        return juce::Font (juce::FontOptions (h).withStyle ("Bold"));
    }

    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setFont (getComboBoxFont (box));
        label.setBounds (1, 1, box.getWidth() - 2, box.getHeight() - 2);
        label.setJustificationType (juce::Justification::centred);
    }

    int getMinimumScrollbarThumbSize (juce::ScrollBar&) override { return 16; }
    int getScrollbarButtonSize (juce::ScrollBar&) override { return 0; }

    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override
    {
        const float h = juce::jlimit (12.0f, 26.0f, buttonHeight * 0.48f);
        return juce::Font (juce::FontOptions (h).withStyle ("Bold"));
    }

    juce::Font getAlertWindowMessageFont() override
    {
        auto f = juce::LookAndFeel_V4::getAlertWindowMessageFont();
        f.setBold (true);
        return f;
    }

    juce::Font getLabelFont (juce::Label& label) override
    {
        auto f = label.getFont();
        if (f.getHeight() <= 0.0f)
        {
            const float h = juce::jlimit (12.0f, 40.0f, (float) juce::jmax (12, label.getHeight() - 6));
            f = juce::Font (juce::FontOptions (h).withStyle ("Bold"));
        }
        else
        {
            f.setBold (true);
        }
        return f;
    }

    juce::Font getSliderPopupFont (juce::Slider&) override
    {
        return makeOverlayDisplayFont();
    }

    juce::Rectangle<int> getTooltipBounds (const juce::String& tipText,
                                            juce::Point<int> screenPos,
                                            juce::Rectangle<int> parentArea) override
    {
        const auto f = makeOverlayDisplayFont();
        const auto displayText = truncateTooltipParams (tipText);
        const int h = juce::jmax (UiMetrics::tooltipMinHeight,
                                  (int) std::ceil (f.getHeight() * UiMetrics::tooltipHeightScale));

        const int anchorOffsetX = juce::jmax (8, (int) std::round ((double) h * UiMetrics::tooltipAnchorXRatio));
        const int anchorOffsetY = juce::jmax (10, (int) std::round ((double) h * UiMetrics::tooltipAnchorYRatio));
        const int parentMargin = juce::jmax (2, (int) std::round ((double) h * UiMetrics::tooltipParentMarginRatio));
        const int widthPad = juce::jmax (16, (int) std::round (f.getHeight() * UiMetrics::tooltipWidthPadFontRatio));

        const int w = juce::jmax (UiMetrics::tooltipMinWidth, stringWidth (f, displayText) + widthPad);
        auto r = juce::Rectangle<int> (screenPos.x + anchorOffsetX, screenPos.y + anchorOffsetY, w, h);
        return r.constrainedWithin (parentArea.reduced (parentMargin));
    }

    void drawTooltip (juce::Graphics& g, const juce::String& text, int width, int height) override
    {
        const auto truncated = truncateTooltipParams (text);
        const auto cornerSize = 5.0f;
        auto bounds = juce::Rectangle<int> (width, height).toFloat();

        g.setColour (findColour (juce::TooltipWindow::backgroundColourId));
        g.fillRoundedRectangle (bounds, cornerSize);

        g.setColour (findColour (juce::TooltipWindow::outlineColourId));
        g.drawRoundedRectangle (bounds.reduced (0.5f, 0.5f), cornerSize, 1.0f);

        g.setColour (findColour (juce::TooltipWindow::textColourId));
        g.setFont (makeOverlayDisplayFont());
        g.drawFittedText (truncated, bounds.reduced (6.0f, 2.0f).getSmallestIntegerContainer(),
                          juce::Justification::centred, 1);
    }

private:
    TRScheme scheme { juce::Colours::black, juce::Colours::white, juce::Colours::white, juce::Colours::white };
};

} // namespace TR

