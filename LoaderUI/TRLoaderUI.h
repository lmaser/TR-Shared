#pragma once
//======================================================================
//  TRLoaderUI.h — Shared loader UI for SAT-TR / CAB-TR
//  Includes SimpleUI base + adds loader-specific components.
//======================================================================

#include "../SimpleUI/TRSharedUI.h"

namespace TR
{

//======================================================================
//  PromptToggleButton — right-click opens a prompt, left-click toggles
//======================================================================
class PromptToggleButton : public juce::ToggleButton
{
public:
    using juce::ToggleButton::ToggleButton;

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu())
            juce::ToggleButton::mouseDown (e);
        else if (onRightClick != nullptr && (! rightClickTextOnly || isPointInTextArea (e.position)))
            onRightClick();
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu())
            juce::ToggleButton::mouseUp (e);
    }

    void setRightClickTextOnly (bool shouldUseTextOnly) noexcept { rightClickTextOnly = shouldUseTextOnly; }

    std::function<void()> onRightClick;

private:
    bool rightClickTextOnly = false;

    bool isPointInTextArea (juce::Point<float> p) const noexcept
    {
        const auto local = getLocalBounds().toFloat().reduced (1.0f);
        const float side = juce::jlimit (14.0f,
                                         juce::jmax (14.0f, local.getHeight() - 2.0f),
                                         std::round (local.getHeight() * 0.65f));
        const float textX = local.getX() + 2.0f + side + 2.0f;
        return p.x >= textX;
    }
};

//======================================================================
//  LoaderClearButton — "X" button to clear a loaded file (NAM or IR)
//======================================================================
class LoaderClearButton : public juce::Button
{
public:
    LoaderClearButton (const juce::String& tooltip = {}) : juce::Button (tooltip) {}

    void setScheme (const TRScheme& s) { scheme = s; repaint(); }

    bool hitTest (int x, int y) override
    {
        return getBoxArea().contains (juce::Point<float> ((float) x, (float) y));
    }

    void paintButton (juce::Graphics& g,
                      bool shouldDrawButtonAsHighlighted,
                      bool shouldDrawButtonAsDown) override
    {
        juce::ignoreUnused (shouldDrawButtonAsHighlighted);

        const auto box = getBoxArea();
        const float side = box.getHeight();

        const bool active = shouldDrawButtonAsDown && isEnabled();
        g.setColour (scheme.outline);
        if (active)
            g.fillRect (box);
        else
            g.drawRect (box, 4.0f);

        if (! active)
        {
            const float innerInset = juce::jlimit (1.0f, side * 0.45f, side * 0.22f);
            g.setColour (scheme.bg);
            g.fillRect (box.reduced (innerInset));
        }

        const auto xArea = box.reduced (juce::jmax (2.0f, side * 0.22f));
        const float stroke = juce::jmax (2.0f, side * 0.12f);
        g.setColour (active ? scheme.bg : scheme.text);
        g.drawLine (xArea.getX(), xArea.getY(), xArea.getRight(), xArea.getBottom(), stroke);
        g.drawLine (xArea.getRight(), xArea.getY(), xArea.getX(), xArea.getBottom(), stroke);
    }

    juce::Rectangle<float> getBoxArea() const noexcept
    {
        const auto local = getLocalBounds().toFloat().reduced (1.0f);
        const float side = juce::jlimit (14.0f,
                                         juce::jmax (14.0f, local.getHeight() - 2.0f),
                                         std::round (local.getHeight() * 0.65f));
        return { local.getX() + 2.0f, local.getCentreY() - (side * 0.5f), side, side };
    }

private:
    TRScheme scheme { juce::Colours::black, juce::Colours::white, juce::Colours::white, juce::Colours::white };
};

//======================================================================
//  LoaderBarSlider<EditorT>
//  Slider with per-type text formatting, optional I/O meter, and
//  right-click numeric popup.  Formatting is injected via a callback
//  so that each plugin provides its own switch(type){} logic.
//======================================================================
template <typename EditorT>
class LoaderBarSlider : public juce::Slider
{
public:
    using FormatFn = std::function<juce::String(int, double)>;

    void setOwner (EditorT* o) noexcept                 { owner = o; }
    void setType  (int t) noexcept                      { type_ = t; }
    int  getType  () const noexcept                     { return type_; }
    void setAllowNumericPopup (bool allow) noexcept     { allowNumericPopup = allow; }
    void setFormatFn (FormatFn fn)                      { formatFn = std::move (fn); }

    void setIoMeter (bool enabled, float peak, juce::Colour okColour, juce::Colour overColour)
    {
        meterEnabled_ = enabled;
        meterPeak_    = juce::jmax (0.0f, peak);
        meterOkColour_   = okColour;
        meterOverColour_ = overColour;
        repaint();
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() && allowNumericPopup)
        {
            if (owner != nullptr)
                owner->openNumericEntryPopupForSlider (*this);
            return;
        }
        juce::Slider::mouseDown (e);
    }

    juce::String getTextFromValue (double v) override
    {
        if (formatFn)
            return formatFn (type_, v);
        return juce::Slider::getTextFromValue (v);
    }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        if (r.isEmpty()) return;

        const TRScheme scheme = owner != nullptr
            ? owner->activeScheme
            : TRScheme { juce::Colours::black, juce::Colours::white, juce::Colours::white, juce::Colours::white };
        const auto bg = scheme.bg;
        const auto fg = scheme.fg;

        g.setColour (bg);
        g.fillRect (r);
        g.setColour (fg);
        g.drawRect (r, 3.0f);

        auto f = r.reduced (5.0f);
        f.setWidth (f.getWidth() * (float) valueToProportionOfLength (getValue()));
        g.fillRect (f);

        if (meterEnabled_ && meterPeak_ > 0.00001f)
        {
            auto m = r.reduced (2.0f);
            m.setWidth (m.getWidth() * juce::jlimit (0.0f, 1.0f, meterPeak_));
            g.setColour ((meterPeak_ >= 1.0f ? meterOverColour_ : meterOkColour_).withAlpha (0.35f));
            g.fillRect (m);
        }
    }

private:
    EditorT* owner = nullptr;
    int type_ = 0;
    bool allowNumericPopup = true;
    bool meterEnabled_ = false;
    float meterPeak_ = 0.0f;
    juce::Colour meterOkColour_   { juce::Colour (0xff00ff00) };
    juce::Colour meterOverColour_ { juce::Colours::red };
    FormatFn formatFn;
};

//======================================================================
//  LoaderBrowseButton<EditorT>
//  File-browse button with drag-and-drop support.
//  File filtering, load callback, and folder access are injected
//  via callbacks so that SAT-TR (.nam) and CAB-TR (.wav/.ir) can
//  share the same component.
//======================================================================
template <typename EditorT>
class LoaderBrowseButton : public juce::TextButton,
                           public juce::FileDragAndDropTarget
{
public:
    using ExtCheckFn = std::function<bool(const juce::String&)>;
    using LoadFn     = std::function<void(int, const juce::String&)>;
    using GetFolderFn = std::function<juce::File&(int)>;

    LoaderBrowseButton() : juce::TextButton ("...") {}

    void setOwner   (EditorT* o, int idx) noexcept    { owner = o; loaderIndex = idx; }
    void setExtCheckFn (ExtCheckFn fn)                { extCheckFn = std::move (fn); }
    void setLoadFn     (LoadFn fn)                    { loadFn = std::move (fn); }
    void setGetFolderFn(GetFolderFn fn)               { getFolderFn = std::move (fn); }

    bool isInterestedInFileDrag (const juce::StringArray& files) override
    {
        if (! extCheckFn) return false;
        for (const auto& f : files)
            if (extCheckFn (f))
                return true;
        return false;
    }

    void filesDropped (const juce::StringArray& files, int, int) override
    {
        if (owner == nullptr || files.isEmpty() || ! loadFn || ! getFolderFn)
            return;

        for (const auto& f : files)
        {
            if (! extCheckFn || extCheckFn (f))
            {
                loadFn (loaderIndex, f);
                juce::File droppedFile (f);
                if (droppedFile.existsAsFile())
                    getFolderFn (loaderIndex) = droppedFile.getParentDirectory();
                return;
            }
        }
    }

private:
    EditorT* owner = nullptr;
    int loaderIndex = 0;
    ExtCheckFn extCheckFn;
    LoadFn loadFn;
    GetFolderFn getFolderFn;
};

//======================================================================
//  LoaderFileLabel<EditorT>
//  File-path display label with drag-and-drop support and optional
//  double-click handler (used by SAT-TR for file chooser).
//======================================================================
template <typename EditorT>
class LoaderFileLabel : public juce::Label,
                        public juce::FileDragAndDropTarget
{
public:
    using ExtCheckFn   = std::function<bool(const juce::String&)>;
    using LoadFn       = std::function<void(int, const juce::String&)>;
    using GetFolderFn  = std::function<juce::File&(int)>;
    using DblClickFn   = std::function<void(int)>;

    void setOwner       (EditorT* o, int idx) noexcept { owner = o; loaderIndex = idx; }
    void setExtCheckFn  (ExtCheckFn fn)                { extCheckFn = std::move (fn); }
    void setLoadFn      (LoadFn fn)                    { loadFn = std::move (fn); }
    void setGetFolderFn (GetFolderFn fn)               { getFolderFn = std::move (fn); }
    void setDblClickFn  (DblClickFn fn)                { dblClickFn = std::move (fn); }

    bool isInterestedInFileDrag (const juce::StringArray& files) override
    {
        if (! extCheckFn) return false;
        for (const auto& f : files)
            if (extCheckFn (f))
                return true;
        return false;
    }

    void filesDropped (const juce::StringArray& files, int, int) override
    {
        if (owner == nullptr || files.isEmpty() || ! loadFn || ! getFolderFn)
            return;

        for (const auto& f : files)
        {
            if (! extCheckFn || extCheckFn (f))
            {
                loadFn (loaderIndex, f);
                juce::File droppedFile (f);
                if (droppedFile.existsAsFile())
                    getFolderFn (loaderIndex) = droppedFile.getParentDirectory();
                return;
            }
        }
    }

    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        if (dblClickFn && owner != nullptr)
            dblClickFn (loaderIndex);
    }

private:
    EditorT* owner = nullptr;
    int loaderIndex = 0;
    ExtCheckFn extCheckFn;
    LoadFn loadFn;
    GetFolderFn getFolderFn;
    DblClickFn dblClickFn;
};

//======================================================================
//  Shared loader-editor helpers
//======================================================================

inline void setupLoaderBar (juce::Slider& s)
{
    s.setSliderStyle (juce::Slider::LinearBar);
    s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    s.setPopupDisplayEnabled (false, false, nullptr);
    s.setTooltip ({});
    s.setPopupMenuEnabled (false);
    s.setColour (juce::Slider::trackColourId, juce::Colours::transparentBlack);
    s.setColour (juce::Slider::backgroundColourId, juce::Colours::transparentBlack);
    s.setColour (juce::Slider::thumbColourId, juce::Colours::transparentBlack);
}

template <typename LoaderRefsArray, typename ClearButtonArray>
inline void hideOneLoaderSection (int loaderIndex,
                                   const LoaderRefsArray& loaderRefsArr,
                                   ClearButtonArray& clearButtons)
{
    auto& refs = loaderRefsArr[loaderIndex >= 0 && loaderIndex < 3 ? (size_t) loaderIndex : (size_t) 0];
    auto* clear = &clearButtons[(size_t) juce::jlimit (0, 2, loaderIndex)];

    juce::Component* components[] = {
        &refs.enableBtn,
        &refs.hp, &refs.lp, &refs.in, &refs.out, &refs.tilt,
        &refs.series, &refs.pan, &refs.fred, &refs.pos,
        &refs.inv, &refs.chaos, &refs.chaosFilter, &refs.sidechain, &refs.chaosDisp, &refs.chaosFilterDisp, &refs.sidechainDisp,
        &refs.exp, &refs.expDisp,
        &refs.modeIn, &refs.modeOut, &refs.sumBus, &refs.filterPos,
        &refs.filterBar, &refs.mix,
        &refs.satType, &refs.raw, &refs.namBrowse, &refs.namDisplay, clear,
        &refs.satDrive, &refs.namSlim, &refs.satChar, &refs.satTypeCtrl, &refs.satBias, &refs.satSag,
        &refs.detail, &refs.instability, &refs.offset
    };

    for (auto* c : components)
    {
        c->setVisible (false);
        c->setBounds (0, 0, 0, 0);
    }
}

template <typename ComboArray, typename BarArray>
inline void hideFooterControlsCommon (ComboArray& combos, BarArray& bars)
{
    for (auto* combo : combos) { combo->setVisible (false); combo->setBounds (0, 0, 0, 0); }
    for (auto* bar : bars)     { bar->setVisible (false); bar->setBounds (0, 0, 0, 0); }
}

//======================================================================
//  LoaderLayoutSpec + LoaderLayoutEngine
//  Declarative compaction/layout state shared by SAT-TR and CAB-TR.
//  Plugin owns the spec, engine functions operate on it.
//======================================================================

struct LoaderLayoutSpec
{
    int  visibleLoaderCount      = 3;
    int  firstVisibleLoaderIndex = 0;
    bool footerExpanded          = false;
    bool singleLoaderIoExpanded  = false;
    bool ioExpandedA             = false;
    bool ioExpandedB             = false;
    bool ioExpandedC             = false;
    bool applyingCompactResize   = false;

    std::array<juce::Rectangle<int>, 3> cachedLoaderTabAreas;
    std::array<int, 3>                  cachedLoaderTabStartIndices = {};
    int                                 cachedLoaderTabCount       = 0;
    juce::Rectangle<int>                cachedFooterRailArea;
    juce::Rectangle<int>                cachedFooterPanelArea;
    juce::Rectangle<int>                cachedFooterTitleArea;

    // Per-column layout (set by performLayout)
    std::array<juce::Rectangle<int>, 3> columnAreas;
    std::array<int, 3>                  columnLeft  = {};
    std::array<int, 3>                  columnRight = {};
    int headerTitleX = 16;

    static constexpr int kColumnWidthPx            = 360;
    static constexpr int kFixedHeightPx            = 752;
    static constexpr int kMinLoaders               = 1;
    static constexpr int kMaxLoaders               = 3;
    static constexpr int kEdgeReserveWidthPx       = 18;
    static constexpr int kEdgeReserveSlotPx        = 32;
    static constexpr int kEdgeContentGapPx         = 2;
    static constexpr int kLoaderTabYInsetPx        = 86;
    static constexpr int kLoaderTabWidthPx         = 34;
    static constexpr int kLoaderTabHeightPx        = 52;
    static constexpr int kLoaderTabGapPx           = 10;
    static constexpr int kLoaderTabSafeInsetRightPx = 10;
    static constexpr int kFooterRailSlotHeightPx   = 34;
    static constexpr int kFooterRailHeightPx       = 28;
    static constexpr int kFooterRailWidthPx        = 132;
    static constexpr int kFooterRailXInsetPx       = 18;
    static constexpr int kFooterPanelWidthPx       = 500;

    static constexpr int getContentSideInsetPx() noexcept
    {
        return ((kEdgeReserveSlotPx + kEdgeReserveWidthPx) / 2) + kEdgeContentGapPx;
    }
};

//======================================================================
//  LoaderPanelSpec
//  Passive declarative contract for SAT-TR / CAB-TR loader panels.
//  Phase 1 only describes ownership and row intent; later phases can use
//  this spec to place components and remove plugin-local setBounds calls.
//======================================================================

enum class LoaderPanelKind
{
    Sat,
    Cab
};

enum class LoaderPanelView
{
    collapsedMain,
    expandedIo,
    footer
};

enum class LoaderPanelRowKind
{
    header,
    file,
    buttonStrip,
    toggleBar,
    sliderSingle,
    sliderPair,
    filterBar,
    comboGrid,
    toggleRow,
    footerComboRow,
    footerSliderRow,
    footerDualMixRow,
    footerLimiterRow
};

enum class LoaderPanelComponentRole
{
    enable,
    type,
    fileBrowse,
    fileDisplay,
    clear,
    raw,
    hp,
    lp,
    in,
    out,
    tilt,
    start,
    end,
    size,
    offset,
    pan,
    fred,
    pos,
    reso,
    variation,
    series,
    detail,
    instability,
    drive,
    namSlim,
    character,
    topology,
    bias,
    sag,
    filter,
    mix,
    inv,
    norm,
    env,
    reverse,
    exp,
    chaos,
    chaosFilter,
    sidechain,
    chaosLabel,
    chaosFilterLabel,
    sidechainLabel,
    envLabel,
    expLabel,
    modeIn,
    modeOut,
    sumBus,
    filterPos,
    route,
    align,
    match,
    trim,
    mixMode,
    globalMix,
    dualMix,
    globalOutput,
    limiterThreshold,
    limiterMode,
    invPol,
    invStr
};

inline const char* toString (LoaderPanelKind kind) noexcept
{
    switch (kind)
    {
        case LoaderPanelKind::Sat: return "SAT";
        case LoaderPanelKind::Cab: return "CAB";
    }
    return "UNKNOWN";
}

inline const char* toString (LoaderPanelView view) noexcept
{
    switch (view)
    {
        case LoaderPanelView::collapsedMain: return "collapsedMain";
        case LoaderPanelView::expandedIo:    return "expandedIo";
        case LoaderPanelView::footer:        return "footer";
    }
    return "unknown";
}

struct LoaderPanelComponentSpec
{
    LoaderPanelComponentRole role;
    juce::Component* component = nullptr;
    const char* debugName = "";
    bool required = true;

    bool isValid() const noexcept { return component != nullptr || ! required; }
};

struct LoaderPanelRowSpec
{
    LoaderPanelView view = LoaderPanelView::collapsedMain;
    LoaderPanelRowKind kind = LoaderPanelRowKind::sliderSingle;
    const char* debugName = "";
    std::vector<LoaderPanelComponentSpec> components;

    bool isValid() const noexcept
    {
        if (components.empty())
            return false;
        for (const auto& c : components)
            if (! c.isValid())
                return false;
        return true;
    }
};

struct LoaderPanelSpec
{
    LoaderPanelKind kind = LoaderPanelKind::Sat;
    int loaderIndex = 0;
    std::vector<LoaderPanelRowSpec> rows;

    bool isValid() const noexcept
    {
        if (! juce::isPositiveAndBelow (loaderIndex, 3))
            return false;
        if (rows.empty())
            return false;
        for (const auto& row : rows)
            if (! row.isValid())
                return false;
        return true;
    }

    int rowCountForView (LoaderPanelView view) const noexcept
    {
        int count = 0;
        for (const auto& row : rows)
            if (row.view == view)
                ++count;
        return count;
    }
};

inline LoaderPanelComponentSpec loaderPanelComponent (LoaderPanelComponentRole role,
                                                      juce::Component& component,
                                                      const char* debugName)
{
    return { role, &component, debugName, true };
}

inline LoaderPanelRowSpec loaderPanelRow (LoaderPanelView view,
                                          LoaderPanelRowKind kind,
                                          const char* debugName,
                                          std::initializer_list<LoaderPanelComponentSpec> components)
{
    LoaderPanelRowSpec row;
    row.view = view;
    row.kind = kind;
    row.debugName = debugName;
    row.components.assign (components.begin(), components.end());
    return row;
}

inline bool validateLoaderPanelSpec (const LoaderPanelSpec& spec,
                                     juce::String* error = nullptr)
{
    auto fail = [error] (const juce::String& message)
    {
        if (error != nullptr)
            *error = message;
        return false;
    };

    if (! juce::isPositiveAndBelow (spec.loaderIndex, 3))
        return fail ("loaderIndex out of range");
    if (spec.rows.empty())
        return fail ("no rows declared");

    const int collapsedRows = spec.rowCountForView (LoaderPanelView::collapsedMain);
    const int expandedRows = spec.rowCountForView (LoaderPanelView::expandedIo);
    if (collapsedRows <= 0)
        return fail ("no collapsed rows declared");
    if (expandedRows <= 0)
        return fail ("no expanded I/O rows declared");

    for (const auto& row : spec.rows)
    {
        if (row.components.empty())
            return fail ("row has no components: " + juce::String (row.debugName));
        for (const auto& component : row.components)
            if (! component.isValid())
                return fail ("missing component: " + juce::String (component.debugName));
    }

    return true;
}

namespace LoaderLayoutEngine
{

inline int getCompactTargetWidthForLoaderCount (const LoaderLayoutSpec& spec, int loaderCount) noexcept
{
    const int safe = juce::jlimit (spec.kMinLoaders, spec.kMaxLoaders, loaderCount);
    return safe * spec.kColumnWidthPx;
}

inline int getMaxVisibleLoaderCountForWidth (const LoaderLayoutSpec& spec, int width) noexcept
{
    const int one = getCompactTargetWidthForLoaderCount (spec, 1);
    const int two = getCompactTargetWidthForLoaderCount (spec, 2);
    const int thr = getCompactTargetWidthForLoaderCount (spec, 3);
    if (width >= (two + thr) / 2)  return 3;
    if (width >= (one + two) / 2)  return 2;
    return 1;
}

inline void clearCompactRailAreas (LoaderLayoutSpec& spec) noexcept
{
    spec.cachedLoaderTabCount = 0;
    for (int i = 0; i < 3; ++i)
    {
        spec.cachedLoaderTabAreas[i]       = {};
        spec.cachedLoaderTabStartIndices[i] = 0;
    }
    spec.cachedFooterRailArea  = {};
    spec.cachedFooterPanelArea = {};
    spec.cachedFooterTitleArea = {};
    spec.columnAreas[0] = spec.columnAreas[1] = spec.columnAreas[2] = {};
    spec.columnLeft[0]  = spec.columnLeft[1]  = spec.columnLeft[2]  = 0;
    spec.columnRight[0] = spec.columnRight[1] = spec.columnRight[2] = 0;
}

inline void syncSingleLoaderIoExpandedState (LoaderLayoutSpec& spec, bool expanded,
                                              std::function<void(int,bool)> setProcessorIoExpanded)
{
    spec.singleLoaderIoExpanded = expanded;
    spec.ioExpandedA = spec.ioExpandedB = spec.ioExpandedC = expanded;
    if (setProcessorIoExpanded)
    {
        setProcessorIoExpanded (0, expanded);
        setProcessorIoExpanded (1, expanded);
        setProcessorIoExpanded (2, expanded);
    }
}

// Performs shared layout calculation: tabs, footer rail, column areas.
// Writes results into spec so syncLayoutSpecToMembers() stays consistent.
inline void performLayout (LoaderLayoutSpec& spec,
                           const juce::Rectangle<int>& editorBounds)
{
    spec.headerTitleX = spec.getContentSideInsetPx();

    // Footer rail tab — anchored to the BOTTOM of the editor, not offset by header
    spec.cachedFooterRailArea = {};
    {
        const int slotH = spec.kFooterRailSlotHeightPx;
        const int fullW = editorBounds.getWidth();
        const int slotY = editorBounds.getBottom() - slotH;
        const int tabW  = juce::jmin (spec.kFooterRailWidthPx,
                                      juce::jmax (0, fullW - (spec.kFooterRailXInsetPx * 2)));
        const int tabH  = juce::jmin (spec.kFooterRailHeightPx, slotH);
        spec.cachedFooterRailArea = juce::Rectangle<int> (
            (fullW - tabW) / 2,
            slotY + (slotH - tabH) / 2,
            tabW, tabH);
    }

    auto bounds = editorBounds;
    bounds.removeFromTop (40); // header

    if (spec.footerExpanded)
    {
        spec.cachedLoaderTabCount = 0;
        for (int i = 0; i < 3; ++i)
        {
            spec.cachedLoaderTabAreas[i]       = {};
            spec.cachedLoaderTabStartIndices[i] = 0;
        }
        return; // caller handles footer layout
    }

    // Compute visible loader count and first index
    const int previousVisibleLoaderCount = spec.visibleLoaderCount;
    spec.visibleLoaderCount = getMaxVisibleLoaderCountForWidth (spec, bounds.getWidth());
    spec.firstVisibleLoaderIndex = juce::jlimit (0, spec.kMaxLoaders - spec.visibleLoaderCount,
                                                  spec.firstVisibleLoaderIndex);

    if (spec.visibleLoaderCount == 1)
    {
        const bool selectedExpanded = previousVisibleLoaderCount == 1 ? spec.singleLoaderIoExpanded
                                   : spec.firstVisibleLoaderIndex == 0 ? spec.ioExpandedA
                                   : spec.firstVisibleLoaderIndex == 1 ? spec.ioExpandedB
                                   :                                    spec.ioExpandedC;
        syncSingleLoaderIoExpandedState (spec, selectedExpanded, nullptr);
    }

    // Calculate loader tabs (when < 3 loaders visible)
    if (spec.visibleLoaderCount < spec.kMaxLoaders)
    {
        spec.cachedLoaderTabCount = spec.kMaxLoaders - spec.visibleLoaderCount + 1;
        const int totalTabsH = spec.cachedLoaderTabCount * spec.kLoaderTabHeightPx
                             + (spec.cachedLoaderTabCount - 1) * spec.kLoaderTabGapPx;
        const int railTop = bounds.getY() + spec.kLoaderTabYInsetPx;
        const int railH = juce::jmax (0, bounds.getHeight() - (spec.kLoaderTabYInsetPx * 2));
        const int firstY = railTop + juce::jmax (0, (railH - totalTabsH) / 2);
        const int x = editorBounds.getRight() - spec.kLoaderTabWidthPx;

        for (int i = 0; i < spec.cachedLoaderTabCount; ++i)
        {
            spec.cachedLoaderTabStartIndices[i] = i;
            spec.cachedLoaderTabAreas[i] = { x,
                                             firstY + i * (spec.kLoaderTabHeightPx + spec.kLoaderTabGapPx),
                                             spec.kLoaderTabWidthPx,
                                             spec.kLoaderTabHeightPx };
        }
    }
    else
    {
        spec.cachedLoaderTabCount = 0;
        for (int i = 0; i < 3; ++i)
            spec.cachedLoaderTabAreas[i] = {};
    }

    // Split into columns (using loader area = area between header and footer rail)
    const int loaderAreaBottom = editorBounds.getBottom() - spec.kFooterRailSlotHeightPx;
    auto loaderArea = juce::Rectangle<int> (0, bounds.getY(), editorBounds.getWidth(),
                                            juce::jmax (0, loaderAreaBottom - bounds.getY()));

    const int fixedLoadersW = juce::jmin (loaderArea.getWidth(),
                                          spec.visibleLoaderCount * spec.kColumnWidthPx);
    auto fixedLoaderBounds = loaderArea.withWidth (fixedLoadersW);
    for (int viewSlot = 0; viewSlot < spec.visibleLoaderCount; ++viewSlot)
    {
        const int loader = spec.firstVisibleLoaderIndex + viewSlot;
        spec.columnAreas[loader] = (viewSlot == spec.visibleLoaderCount - 1)
            ? fixedLoaderBounds
            : fixedLoaderBounds.removeFromLeft (spec.kColumnWidthPx);
        spec.columnLeft[loader]  = spec.columnAreas[loader].getX() + spec.getContentSideInsetPx();
        spec.columnRight[loader] = spec.columnAreas[loader].getRight() - spec.getContentSideInsetPx()
                                 - spec.kLoaderTabSafeInsetRightPx;
    }
}

inline void setVisibleLoaderCount (LoaderLayoutSpec& spec,
                                    int loaderCount, bool requestResize,
                                    std::function<int()>          getEditorWidth,
                                    std::function<int()>          getEditorHeight,
                                    std::function<void(int,int)>  setEditorSize,
                                    std::function<void()>         triggerResized,
                                    std::function<void()>         triggerRepaint,
                                    std::function<void(int)>      setProcessorLoaderCount)
{
    const int safe  = juce::jlimit (spec.kMinLoaders, spec.kMaxLoaders, loaderCount);
    const int prev  = spec.visibleLoaderCount;
    const bool changed = prev != safe;
    spec.visibleLoaderCount = safe;
    spec.firstVisibleLoaderIndex = juce::jlimit (0, spec.kMaxLoaders - spec.visibleLoaderCount,
                                                  spec.firstVisibleLoaderIndex);

    if (spec.visibleLoaderCount == 1)
    {
        const bool selectedExpanded = prev == 1 ? spec.singleLoaderIoExpanded
                                     : spec.firstVisibleLoaderIndex == 0 ? spec.ioExpandedA
                                     : spec.firstVisibleLoaderIndex == 1 ? spec.ioExpandedB
                                     :                                    spec.ioExpandedC;
        syncSingleLoaderIoExpandedState (spec, selectedExpanded, nullptr);
    }

    if (setProcessorLoaderCount) setProcessorLoaderCount (safe);

    if (requestResize)
    {
        const int targetW = getCompactTargetWidthForLoaderCount (spec, safe);
        if (getEditorWidth() != targetW || getEditorHeight() != spec.kFixedHeightPx)
            setEditorSize (targetW, spec.kFixedHeightPx);
    }
    else if (changed)
    {
        triggerResized();
    }

    if (changed || requestResize)
        triggerRepaint();
}

inline void setFirstVisibleLoaderIndex (LoaderLayoutSpec& spec,
                                         int loaderIndex,
                                         std::function<void()>        triggerResized,
                                         std::function<void()>        triggerRepaint,
                                         std::function<void(int)>     setProcessorFirstLoader)
{
    const int maxFirst = spec.kMaxLoaders - spec.visibleLoaderCount;
    const int safe = juce::jlimit (0, juce::jmax (0, maxFirst), loaderIndex);
    if (spec.firstVisibleLoaderIndex == safe)
    {
        if (spec.visibleLoaderCount == 1)
            syncSingleLoaderIoExpandedState (spec, spec.singleLoaderIoExpanded, nullptr);
        return;
    }

    spec.firstVisibleLoaderIndex = safe;
    if (spec.visibleLoaderCount == 1)
        syncSingleLoaderIoExpandedState (spec, spec.singleLoaderIoExpanded, nullptr);
    if (setProcessorFirstLoader) setProcessorFirstLoader (safe);
    triggerResized();
    triggerRepaint();
}

inline void setFooterExpanded (LoaderLayoutSpec& spec,
                                bool expanded,
                                std::function<void()> triggerResized,
                                std::function<void()> triggerRepaint)
{
    if (spec.footerExpanded == expanded) return;
    spec.footerExpanded = expanded;
    triggerResized();
    triggerRepaint();
}

} // namespace LoaderLayoutEngine

//======================================================================
//  Shared paint helpers for loader plugins
//======================================================================

inline void drawLoaderToggleBar (juce::Graphics& g,
                                  const juce::Rectangle<int>& area,
                                  bool expanded,
                                  const TRScheme& scheme)
{
    if (area.isEmpty()) return;
    const float barRadius = (float) area.getHeight() * 0.3f;
    g.setColour (scheme.fg.withAlpha (0.25f));
    g.fillRoundedRectangle (area.toFloat(), barRadius);

    const float triH = (float) area.getHeight() * 0.8f;
    const float triW = triH * 1.125f;
    const float cx = (float) area.getCentreX();
    const float cy = (float) area.getCentreY();

    juce::Path tri;
    if (expanded)
        tri.addTriangle (cx - triW * 0.5f, cy + triH * 0.35f,
                         cx + triW * 0.5f, cy + triH * 0.35f,
                         cx,               cy - triH * 0.35f);
    else
        tri.addTriangle (cx - triW * 0.5f, cy - triH * 0.35f,
                         cx + triW * 0.5f, cy - triH * 0.35f,
                         cx,               cy + triH * 0.35f);
    g.setColour (scheme.text);
    g.fillPath (tri);
}

inline juce::String makeLoaderTabLabel (int startIndex, int visibleCount)
{
    static constexpr const char* single[] = { "A", "B", "C" };
    if (visibleCount <= 1)
        return juce::String (single[juce::jlimit (0, 2, startIndex)]);
    if (visibleCount == 2)
        return startIndex <= 0 ? juce::String ("AB") : juce::String ("BC");
    return {};
}

inline void paintLoaderTab (juce::Graphics& g,
                             const juce::Rectangle<int>& area,
                             bool selected,
                             const TRScheme& scheme,
                             const juce::String& label)
{
    const auto tabBounds = area.toFloat();
    const float radius = 8.0f;
    g.setColour (selected ? scheme.text : scheme.bg);
    g.fillRoundedRectangle (tabBounds, radius);
    g.setColour (scheme.text);
    g.drawRoundedRectangle (tabBounds.reduced (1.0f), radius, 2.0f);
    g.setColour (selected ? scheme.bg : scheme.text);
    g.setFont (juce::Font (juce::FontOptions (16.0f).withStyle ("Bold")));
    g.drawFittedText (label, area.reduced (3, 0), juce::Justification::centred, 1);
}

inline void paintLoaderFooterRailTab (juce::Graphics& g,
                                       const juce::Rectangle<int>& area,
                                       bool expanded,
                                       const TRScheme& scheme)
{
    if (area.isEmpty()) return;
    const auto tabBounds = area.toFloat();
    const float radius = (float) area.getHeight() * 0.28f;
    g.setColour (expanded ? scheme.text : scheme.bg);
    g.fillRoundedRectangle (tabBounds, radius);
    g.setColour (scheme.text);
    g.drawRoundedRectangle (tabBounds.reduced (1.0f), radius, 2.0f);
    g.setColour (expanded ? scheme.bg : scheme.text);
    g.setFont (juce::Font (juce::FontOptions (17.0f).withStyle ("Bold")));
    g.drawFittedText ("GLOBAL", area.reduced (8, 0), juce::Justification::centred, 1);
}

//======================================================================
//  applyLoaderPalette — shared palette application for loader plugins
//======================================================================

struct LoaderPaletteState
{
    static constexpr int colourCount = 4;

    bool useCustom = false;
    std::array<juce::Colour, colourCount> defaultColours {
        juce::Colours::white, juce::Colours::black, juce::Colour (0xff00ff00), juce::Colours::red
    };
    std::array<juce::Colour, colourCount> customColours {
        juce::Colour (0xff00ff00), juce::Colours::black, juce::Colours::blue, juce::Colours::red
    };

    const std::array<juce::Colour, colourCount>& activeColours() const noexcept
    {
        return useCustom ? customColours : defaultColours;
    }
};

template <typename EditorT>
inline void applyLoaderPalette (EditorT& editor,
                                 const std::array<juce::Colour,4>& palette,
                                 TR::LoaderLookAndFeel& lnf,
                                 TRScheme& activeScheme,
                                 bool useCustomPalette,
                                 const std::array<juce::Colour,4>& customPalette,
                                 const std::array<juce::Colour,4>& defaultPalette,
                                 std::initializer_list<juce::ComboBox*> combos,
                                 std::initializer_list<juce::Component*> filterBars,
                                 std::initializer_list<juce::Button*> clearButtons)
{
    const auto& p = useCustomPalette ? customPalette : defaultPalette;
    const TRScheme scheme = makeSimpleSchemeFromPalette (p);
    activeScheme = scheme;
    lnf.setScheme (scheme);

    for (auto* combo : combos)
        applySimpleComboScheme (*combo, scheme, false);

    for (auto* fb : filterBars)
        if (fb) fb->repaint();

    for (auto* cb : clearButtons)
        if (cb) cb->repaint();

    juce::ignoreUnused (editor); // plugin-specific extras (meters, browse) remain local
}

template <typename EditorT, typename ExtraFn>
inline void applyLoaderPalette (EditorT& editor,
                                LoaderPaletteState& paletteState,
                                TR::LoaderLookAndFeel& lnf,
                                TRScheme& activeScheme,
                                std::initializer_list<juce::ComboBox*> combos,
                                std::initializer_list<juce::Component*> filterBars,
                                std::initializer_list<juce::Button*> clearButtons,
                                ExtraFn&& applyPluginExtras)
{
    const TRScheme scheme = makeSimpleSchemeFromPalette (paletteState.activeColours());
    activeScheme = scheme;
    lnf.setScheme (scheme);

    for (auto* combo : combos)
        applySimpleComboScheme (*combo, scheme, false);

    for (auto* fb : filterBars)
        if (fb != nullptr)
            fb->repaint();

    for (auto* cb : clearButtons)
        if (cb != nullptr)
            cb->repaint();

    applyPluginExtras (scheme);
    juce::ignoreUnused (editor);
}

//======================================================================
//  Loader prompt overlay lifecycle
//======================================================================

template <typename EditorT, typename OnDeactivate>
inline void setLoaderPromptOverlayActive (EditorT& editor,
                                          PromptOverlay& overlay,
                                          bool& overlayActive,
                                          bool shouldBeActive,
                                          juce::LookAndFeel& lnf,
                                          OnDeactivate&& onDeactivate)
{
    if (overlayActive == shouldBeActive)
        return;

    overlayActive = shouldBeActive;
    overlay.setBounds (editor.getLocalBounds());
    setSimpleComponentVisible (overlay, shouldBeActive);

    if (shouldBeActive)
        overlay.toFront (false);
    else
        onDeactivate();

    editor.repaint();

    if (overlayActive)
        overlay.toFront (false);

    anchorEditorOwnedPromptWindows (editor, lnf);
}

template <typename EditorT>
inline void anchorLoaderPromptsOnMove (EditorT& editor,
                                       bool overlayActive,
                                       PromptOverlay& overlay,
                                       juce::LookAndFeel& lnf)
{
    if (overlayActive)
        overlay.toFront (false);

    anchorEditorOwnedPromptWindows (editor, lnf);
}

//======================================================================
//  LoaderFilterBarComponent — shared HP/LP filter bar with drag interaction
//======================================================================
template <typename EditorT, typename ProcessorT>
class LoaderFilterBarComponent : public juce::Component,
                                  public juce::SettableTooltipClient
{
public:
    void setOwner (EditorT* o, int loaderIdx) { owner = o; loaderIndex_ = loaderIdx; }
    void setScheme (const TRScheme& s) { scheme = s; repaint(); }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        g.setColour (scheme.outline);
        g.drawRect (r, 4.0f);
        const auto inner = getInnerArea();
        g.setColour (scheme.bg);
        g.fillRect (inner);
        if (hpOn_ || lpOn_)
        {
            const float hpX = hpOn_ ? getMarkerScreenX (hpFreq_) : inner.getX();
            const float lpX = lpOn_ ? getMarkerScreenX (lpFreq_) : inner.getRight();
            if (lpX > hpX)
            {
                const auto band = juce::Rectangle<float> (hpX, inner.getY(), lpX - hpX, inner.getHeight());
                g.setColour (scheme.fg.withAlpha (0.12f));
                g.fillRect (band.getIntersection (inner));
            }
        }
        {
            const float mx = getMarkerScreenX (hpFreq_);
            if (mx >= inner.getX() && mx <= inner.getRight())
            {
                const float alpha = hpOn_ ? 1.0f : 0.25f;
                g.setColour (scheme.fg.withAlpha (alpha));
                const float hw = 2.5f;
                const float overshoot = 3.0f;
                g.fillRoundedRectangle (mx - hw, inner.getY() - overshoot, hw * 2.0f,
                                        inner.getHeight() + overshoot * 2.0f, 2.0f);
            }
        }
        {
            const float mx = getMarkerScreenX (lpFreq_);
            if (mx >= inner.getX() && mx <= inner.getRight())
            {
                const float alpha = lpOn_ ? 1.0f : 0.25f;
                g.setColour (scheme.fg.withAlpha (alpha));
                const float hw = 2.5f;
                const float overshoot = 3.0f;
                g.fillRoundedRectangle (mx - hw, inner.getY() - overshoot, hw * 2.0f,
                                        inner.getHeight() + overshoot * 2.0f, 2.0f);
            }
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
        {
            if (owner != nullptr)
                owner->openFilterPrompt (loaderIndex_);
            return;
        }
        currentDrag_ = hitTestMarker (e.position);
        if (currentDrag_ != None)
        {
            setFreqFromMouseX (e.position.x, currentDrag_);
            updateFromProcessor();
            updateTooltipForTarget (currentDrag_);
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (currentDrag_ != None)
        {
            setFreqFromMouseX (e.position.x, currentDrag_);
            updateFromProcessor();
            updateTooltipForTarget (currentDrag_);
        }
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        currentDrag_ = None;
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        updateTooltipForTarget (hitTestMarker (e.position));
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (owner == nullptr) return;
        auto& proc = owner->audioProcessor;
        auto pick = [this] (const char* a, const char* b, const char* c) { return loaderIndex_ == 0 ? a : (loaderIndex_ == 1 ? b : c); };
        const auto target = hitTestMarker (e.position);
        if (target == HP)
        {
            const char* paramId = pick (ProcessorT::kParamHpOnA, ProcessorT::kParamHpOnB, ProcessorT::kParamHpOnC);
            if (auto* param = proc.getValueTreeState().getParameter (paramId))
            {
                const bool current = param->getValue() > 0.5f;
                param->setValueNotifyingHost (current ? 0.0f : 1.0f);
            }
        }
        else if (target == LP)
        {
            const char* paramId = pick (ProcessorT::kParamLpOnA, ProcessorT::kParamLpOnB, ProcessorT::kParamLpOnC);
            if (auto* param = proc.getValueTreeState().getParameter (paramId))
            {
                const bool current = param->getValue() > 0.5f;
                param->setValueNotifyingHost (current ? 0.0f : 1.0f);
            }
        }
        else
        {
            owner->openFilterPrompt (loaderIndex_);
        }
    }

    void updateFromProcessor()
    {
        if (owner == nullptr) return;
        auto& proc = owner->audioProcessor;
        auto pick = [this] (const char* a, const char* b, const char* c) { return loaderIndex_ == 0 ? a : (loaderIndex_ == 1 ? b : c); };
        const char* hpId   = pick (ProcessorT::kParamHpFreqA, ProcessorT::kParamHpFreqB, ProcessorT::kParamHpFreqC);
        const char* lpId   = pick (ProcessorT::kParamLpFreqA, ProcessorT::kParamLpFreqB, ProcessorT::kParamLpFreqC);
        const char* hpOnId = pick (ProcessorT::kParamHpOnA,   ProcessorT::kParamHpOnB,   ProcessorT::kParamHpOnC);
        const char* lpOnId = pick (ProcessorT::kParamLpOnA,   ProcessorT::kParamLpOnB,   ProcessorT::kParamLpOnC);
        const float newHpFreq = proc.getValueTreeState().getRawParameterValue (hpId)->load();
        const float newLpFreq = proc.getValueTreeState().getRawParameterValue (lpId)->load();
        const bool  newHpOn   = proc.getValueTreeState().getRawParameterValue (hpOnId)->load() > 0.5f;
        const bool  newLpOn   = proc.getValueTreeState().getRawParameterValue (lpOnId)->load() > 0.5f;
        if (newHpFreq == hpFreq_ && newLpFreq == lpFreq_ && newHpOn == hpOn_ && newLpOn == lpOn_)
            return;
        hpFreq_ = newHpFreq;
        lpFreq_ = newLpFreq;
        hpOn_   = newHpOn;
        lpOn_   = newLpOn;
        repaint();
    }

private:
    EditorT* owner = nullptr;
    int loaderIndex_ = 0;
    TRScheme scheme {};

    float hpFreq_ = 80.0f;
    float lpFreq_ = 12000.0f;
    bool  hpOn_   = true;
    bool  lpOn_   = true;

    enum DragTarget { None, HP, LP };
    DragTarget currentDrag_ = None;

    static constexpr float kMinFreq = 20.0f;
    static constexpr float kMaxFreq = 20000.0f;
    static constexpr float kPad     = 7.0f;
    static constexpr int   kMarkerHitPx = 10;

    juce::Rectangle<float> getInnerArea() const
    {
        return getLocalBounds().toFloat().reduced (kPad);
    }

    float freqToNormX (float freq) const
    {
        const float clamped = juce::jlimit (kMinFreq, kMaxFreq, freq);
        return std::log2 (clamped / kMinFreq) / std::log2 (kMaxFreq / kMinFreq);
    }

    float normXToFreq (float normX) const
    {
        const float n = juce::jlimit (0.0f, 1.0f, normX);
        return kMinFreq * std::pow (2.0f, n * std::log2 (kMaxFreq / kMinFreq));
    }

    float getMarkerScreenX (float freq) const
    {
        const auto inner = getInnerArea();
        return inner.getX() + freqToNormX (freq) * inner.getWidth();
    }

    DragTarget hitTestMarker (juce::Point<float> p) const
    {
        const float hpX = getMarkerScreenX (hpFreq_);
        const float lpX = getMarkerScreenX (lpFreq_);
        const float distHp = std::abs (p.x - hpX);
        const float distLp = std::abs (p.x - lpX);
        if (distHp <= kMarkerHitPx && distHp <= distLp)
            return HP;
        if (distLp <= kMarkerHitPx)
            return LP;
        if (distHp <= kMarkerHitPx)
            return HP;
        return None;
    }

    void setFreqFromMouseX (float mouseX, DragTarget target)
    {
        if (owner == nullptr || target == None)
            return;
        const auto inner = getInnerArea();
        const float normX = (inner.getWidth() > 0.0f) ? (mouseX - inner.getX()) / inner.getWidth() : 0.0f;
        float freq = normXToFreq (normX);
        auto& proc = owner->audioProcessor;
        auto pick = [this] (const char* a, const char* b, const char* c) { return loaderIndex_ == 0 ? a : (loaderIndex_ == 1 ? b : c); };
        const char* hpId = pick (ProcessorT::kParamHpFreqA, ProcessorT::kParamHpFreqB, ProcessorT::kParamHpFreqC);
        const char* lpId = pick (ProcessorT::kParamLpFreqA, ProcessorT::kParamLpFreqB, ProcessorT::kParamLpFreqC);
        if (target == HP)
        {
            const float otherFreq = proc.getValueTreeState().getRawParameterValue (lpId)->load();
            freq = juce::jmin (freq, otherFreq);
        }
        else
        {
            const float otherFreq = proc.getValueTreeState().getRawParameterValue (hpId)->load();
            freq = juce::jmax (freq, otherFreq);
        }
        const char* paramId = (target == HP) ? hpId : lpId;
        if (auto* param = proc.getValueTreeState().getParameter (paramId))
            param->setValueNotifyingHost (param->convertTo0to1 (freq));
    }

    void updateTooltipForTarget (DragTarget target)
    {
        if (target == HP)
        {
            const int hz = juce::roundToInt (hpFreq_);
            setTooltip ("HP " + juce::String (hz) + " Hz");
        }
        else if (target == LP)
        {
            const int hz = juce::roundToInt (lpFreq_);
            setTooltip ("LP " + juce::String (hz) + " Hz");
        }
        else
        {
            setTooltip ({});
        }
    }
};

//======================================================================
//  LoaderDualMixBarComponent — shared DRY/WET level bar
//======================================================================
template <typename EditorT, typename ProcessorT>
class LoaderDualMixBarComponent : public juce::Component,
                                   public juce::SettableTooltipClient
{
public:
    LoaderDualMixBarComponent() = default;
    void setOwner (EditorT* o) { owner = o; }
    void setScheme (const TRScheme& s) { scheme = s; repaint(); }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        g.setColour (scheme.outline);
        g.drawRect (r, 4.0f);
        const auto inner = getInnerArea();
        g.setColour (scheme.bg);
        g.fillRect (inner);
        const float halfW = inner.getWidth() * 0.5f;
        const float divX  = inner.getX() + halfW;
        g.setColour (scheme.fg.withAlpha (0.25f));
        g.drawVerticalLine ((int) divX, inner.getY(), inner.getBottom());
        {
            const float fillW = dryLevel_ * halfW;
            g.setColour (scheme.fg.withAlpha (0.18f));
            g.fillRect (juce::Rectangle<float> (inner.getX(), inner.getY(), fillW, inner.getHeight())
                         .getIntersection (inner));
        }
        {
            const float fillW = wetLevel_ * halfW;
            g.setColour (scheme.fg.withAlpha (0.35f));
            g.fillRect (juce::Rectangle<float> (divX, inner.getY(), fillW, inner.getHeight())
                         .getIntersection (inner));
        }
        {
            const float mx = inner.getX() + dryLevel_ * halfW;
            if (mx >= inner.getX() && mx <= divX)
            {
                const float hw = 2.5f;
                const float overshoot = 3.0f;
                g.setColour (scheme.fg.withAlpha (0.7f));
                g.fillRoundedRectangle (mx - hw, inner.getY() - overshoot, hw * 2.0f,
                                        inner.getHeight() + overshoot * 2.0f, 2.0f);
            }
        }
        {
            const float mx = divX + wetLevel_ * halfW;
            if (mx >= divX && mx <= inner.getRight())
            {
                const float hw = 2.5f;
                const float overshoot = 3.0f;
                g.setColour (scheme.fg);
                g.fillRoundedRectangle (mx - hw, inner.getY() - overshoot, hw * 2.0f,
                                        inner.getHeight() + overshoot * 2.0f, 2.0f);
            }
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
        {
            if (owner != nullptr)
                owner->openMixSendPrompt();
            return;
        }
        currentDrag_ = hitTestMarker (e.position);
        if (currentDrag_ != None)
        {
            lastTouched_ = currentDrag_;
            setLevelFromMouseX (e.position.x, currentDrag_);
            updateFromProcessor();
            updateTooltipForTarget (currentDrag_);
            if (owner != nullptr)
            {
                owner->legendDirty = true;
                owner->repaint();
            }
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (currentDrag_ != None)
        {
            setLevelFromMouseX (e.position.x, currentDrag_);
            updateFromProcessor();
            updateTooltipForTarget (currentDrag_);
            if (owner != nullptr)
            {
                owner->legendDirty = true;
                owner->repaint();
            }
        }
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        currentDrag_ = None;
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        updateTooltipForTarget (hitTestMarker (e.position));
    }

    void updateFromProcessor()
    {
        if (owner == nullptr) return;
        auto& proc = owner->audioProcessor;
        const float newDry = proc.getValueTreeState().getRawParameterValue (ProcessorT::kParamDryLevel)->load();
        const float newWet = proc.getValueTreeState().getRawParameterValue (ProcessorT::kParamWetLevel)->load();
        if (newDry == dryLevel_ && newWet == wetLevel_)
            return;
        dryLevel_ = newDry;
        wetLevel_ = newWet;
        repaint();
    }

    float getDryLevel() const { return dryLevel_; }
    float getWetLevel() const { return wetLevel_; }

    enum DragTarget { None, DRY, WET };
    DragTarget getLastTouched() const { return lastTouched_; }

private:
    EditorT* owner = nullptr;
    TRScheme scheme {};

    float dryLevel_ = 0.0f;
    float wetLevel_ = 1.0f;

    DragTarget currentDrag_ = None;
    DragTarget lastTouched_ = WET;

    static constexpr float kPad = 7.0f;
    static constexpr int   kMarkerHitPx = 14;

    juce::Rectangle<float> getInnerArea() const
    {
        return getLocalBounds().toFloat().reduced (kPad);
    }

    DragTarget hitTestMarker (juce::Point<float> p) const
    {
        const auto inner = getInnerArea();
        const float halfW = inner.getWidth() * 0.5f;
        const float midX  = inner.getX() + halfW;
        return (p.x < midX) ? DRY : WET;
    }

    void setLevelFromMouseX (float mouseX, DragTarget target)
    {
        if (owner == nullptr || target == None)
            return;
        const auto inner = getInnerArea();
        const float halfW = inner.getWidth() * 0.5f;
        float level;
        if (target == DRY)
            level = (halfW > 0.0f) ? juce::jlimit (0.0f, 1.0f, (mouseX - inner.getX()) / halfW) : 0.0f;
        else
            level = (halfW > 0.0f) ? juce::jlimit (0.0f, 1.0f, (mouseX - (inner.getX() + halfW)) / halfW) : 0.0f;
        const char* paramId = (target == DRY) ? ProcessorT::kParamDryLevel
                                              : ProcessorT::kParamWetLevel;
        auto& proc = owner->audioProcessor;
        if (auto* param = proc.getValueTreeState().getParameter (paramId))
            param->setValueNotifyingHost (level);
    }

    void updateTooltipForTarget (DragTarget target)
    {
        if (target == None)
        {
            setTooltip ({});
            return;
        }
        const float level = (target == DRY) ? dryLevel_ : wetLevel_;
        const float dB = (level <= 0.0001f) ? -100.0f : 20.0f * std::log10 (level);
        const juce::String label = (target == DRY) ? "DRY" : "WET";
        if (dB <= -100.0f)
            setTooltip (label + " -INF dB");
        else if (std::abs (dB) < 0.05f)
            setTooltip (label + " 0.0 dB");
        else
            setTooltip (label + " " + juce::String (dB, 1) + " dB");
    }
};

//======================================================================
//  Shared utility functions for loader plugins
//  (eliminates duplication between SAT-TR, CAB-TR, etc.)
//======================================================================

// --- getMixText helpers ---

// --- getValueAreaFor ---
inline juce::Rectangle<int> getLoaderValueAreaFor (const juce::Rectangle<int>& barBounds,
                                                    int columnRight,
                                                    int valuePadPx = 8,
                                                    int valueHeightPx = 24,
                                                    int rightMarginPx = 6)
{
    const int valueX = barBounds.getRight() + valuePadPx;
    const int maxW   = juce::jmax (0, columnRight - valueX - rightMarginPx);
    const int y      = barBounds.getCentreY() - (valueHeightPx / 2);
    return { valueX, y, maxW, valueHeightPx };
}

// --- getInfoIconArea ---
inline juce::Rectangle<int> getLoaderInfoIconArea (int editorWidth,
                                                    int size = 28,
                                                    int margin = 14)
{
    return { editorWidth - size - margin, margin, size, size };
}

// --- updateInfoIconCache ---
inline void updateLoaderInfoIconCache (juce::Path& cachedPath,
                                        juce::Rectangle<float>& cachedHole,
                                        int editorWidth,
                                        int size = 28,
                                        int margin = 14)
{
    const auto area = juce::Rectangle<float> ((float)(editorWidth - size - margin),
                                               (float) margin,
                                               (float) size, (float) size);
    const float outerR = area.getWidth() * 0.48f;
    const float innerR = area.getWidth() * 0.35f;
    cachedPath.clear();
    cachedPath.addStar (area.getCentre(), 8, innerR, outerR, 0.0f);
    cachedHole = { area.getCentreX() - area.getWidth() * 0.22f,
                   area.getCentreY() - area.getWidth() * 0.22f,
                   area.getWidth() * 0.44f,
                   area.getWidth() * 0.44f };
}

inline void drawLoaderHeaderAndVersion (juce::Graphics& g,
                                         const TRScheme& scheme,
                                         const juce::String& title,
                                         const juce::String& version,
                                         int titleX,
                                         juce::Rectangle<int> iconArea,
                                         int titleY = 12,
                                         int titleH = 32,
                                         int titleW = 200,
                                         int versionGapPx = 8)
{
    g.setColour (scheme.text);
    g.setFont (juce::Font (juce::FontOptions (28.0f).withStyle ("Bold")));
    g.drawText (title, titleX, titleY, titleW, titleH, juce::Justification::left);

    auto versionFont = juce::Font (juce::FontOptions (
        juce::jmax (10.0f, (float) titleH * UiMetrics::versionFontRatio)).withStyle ("Bold"));
    g.setFont (versionFont);

    const int versionH = juce::jlimit (10, iconArea.getHeight(),
        (int) std::round ((double) iconArea.getHeight() * UiMetrics::versionHeightRatio));
    const int versionY = iconArea.getBottom() - versionH;
    const int desiredVersionW = juce::jlimit (28, 64,
        (int) std::round ((double) iconArea.getWidth() * UiMetrics::versionDesiredWidthRatio));
    const int versionRight = iconArea.getX() - versionGapPx;
    const int versionX = juce::jmax (titleX, versionRight - desiredVersionW);
    const int versionW = juce::jmax (0, versionRight - versionX);

    if (versionW > 0)
        g.drawText (juce::String ("v") + version, versionX, versionY, versionW, versionH,
                    juce::Justification::bottomRight, false);
}

inline void drawLoaderInfoGear (juce::Graphics& g,
                                const TRScheme& scheme,
                                const juce::Path& gearPath,
                                juce::Rectangle<float> gearHole)
{
    g.setColour (scheme.text);
    g.fillPath (gearPath);
    g.strokePath (gearPath, juce::PathStrokeType (1.0f));

    g.setColour (scheme.bg);
    g.fillEllipse (gearHole);
}

inline void drawLoaderFooterTitle (juce::Graphics& g,
                                   const TRScheme& scheme,
                                   juce::Rectangle<int> area,
                                   const juce::String& title = "GLOBAL")
{
    if (area.isEmpty())
        return;

    g.setColour (scheme.text);
    g.setFont (juce::Font (juce::FontOptions (28.0f).withStyle ("Bold")));
    g.drawText (title, area, juce::Justification::centred);
}

inline void drawLoaderComboTopLabel (juce::Graphics& g,
                                     const TRScheme& scheme,
                                     const juce::ComboBox& combo,
                                     const juce::String& text,
                                     juce::Font font)
{
    if (! combo.isVisible())
        return;

    g.setColour (scheme.text);
    g.setFont (font);
    const auto labelArea = combo.getBounds().withHeight (22).translated (0, -24);
    g.drawText (text, labelArea, juce::Justification::centred);
}

inline bool drawLoaderValueLegend (juce::Graphics& g,
                                   const TRScheme& scheme,
                                   juce::Rectangle<int> area,
                                   const juce::String& fullText,
                                   const juce::String& shortText,
                                   const juce::String& intText,
                                   float alpha = 1.0f,
                                   float baseFontPx = 32.0f,
                                   float minFontPx = 14.0f)
{
    if (area.isEmpty())
        return false;

    g.setColour (scheme.text.withAlpha (juce::jlimit (0.0f, 1.0f, alpha)));
    g.setFont (kBoldFont40());

    const float shrinkFloor = baseFontPx * 0.75f;
    if (drawIfFitsWithOptionalShrink (g, area, fullText, baseFontPx, shrinkFloor))
        return true;

    if (drawIfFitsWithOptionalShrink (g, area, shortText, baseFontPx, minFontPx))
        return true;

    drawValueNoEllipsis (g, area, intText, juce::String(), intText, baseFontPx, minFontPx);
    return true;
}

inline void drawLoaderSmallTopLabel (juce::Graphics& g,
                                     const TRScheme& scheme,
                                     juce::Rectangle<int> area,
                                     const juce::String& text,
                                     float alpha = 1.0f)
{
    if (area.isEmpty())
        return;

    g.setColour (scheme.text.withAlpha (juce::jlimit (0.0f, 1.0f, alpha)));
    g.setFont (juce::Font (juce::FontOptions (17.0f).withStyle ("Bold")));
    g.drawText (text, area, juce::Justification::centred);
}

inline void drawLoaderCompactValue (juce::Graphics& g,
                                    const TRScheme& scheme,
                                    juce::Rectangle<int> area,
                                    const juce::String& text,
                                    float alpha = 1.0f)
{
    if (area.isEmpty())
        return;

    g.setColour (scheme.text.withAlpha (juce::jlimit (0.0f, 1.0f, alpha)));
    g.setFont (juce::Font (juce::FontOptions (17.0f).withStyle ("Bold")));
    g.drawText (text, area, juce::Justification::centredLeft);
}

inline void drawLoaderModeRoutingLabels (juce::Graphics& g,
                                         const TRScheme& scheme,
                                         juce::ComboBox& modeIn,
                                         juce::ComboBox& modeOut,
                                         juce::ComboBox& sumBus,
                                         juce::ComboBox& filterPos,
                                         float alpha = 1.0f)
{
    if (! modeIn.isVisible())
        return;

    g.setColour (scheme.text.withAlpha (juce::jlimit (0.0f, 1.0f, alpha)));
    const auto font = juce::Font (juce::FontOptions (17.0f).withStyle ("Bold"));
    g.setFont (font);

    const auto miArea = modeIn.getBounds().withHeight (20).translated (0, -21);
    const auto moArea = modeOut.getBounds().withHeight (20).translated (0, -21);
    const auto sbArea = sumBus.getBounds().withHeight (20).translated (0, -21);
    const auto fpArea = filterPos.getBounds().withHeight (20).translated (0, -21);
    const float comboW = (float) modeIn.getWidth();
    juce::GlyphArrangement ga;
    ga.addLineOfText (font, "MODE OUT", 0.0f, 0.0f);
    const bool useShort = ga.getBoundingBox (0, -1, false).getWidth() > comboW;

    g.drawText (useShort ? "IN"  : "MODE IN",  miArea, juce::Justification::centred);
    g.drawText (useShort ? "OUT" : "MODE OUT", moArea, juce::Justification::centred);
    g.drawText (useShort ? "SUM" : "SUM BUS",  sbArea, juce::Justification::centred);
    g.drawText (useShort ? "F/T" : "F / T",    fpArea, juce::Justification::centred);
}

inline void drawLoaderFilterLegend (juce::Graphics& g,
                                    const TRScheme& scheme,
                                    juce::Rectangle<int> area,
                                    float alpha = 1.0f)
{
    if (area.isEmpty())
        return;

    g.setColour (scheme.text.withAlpha (juce::jlimit (0.0f, 1.0f, alpha)));
    g.setFont (juce::Font (juce::FontOptions (32.0f).withStyle ("Bold")));
    g.drawText ("FILTER", area, juce::Justification::centredLeft);
}

inline void configureLoaderFileLabel (juce::Label& label,
                                      const TRScheme& scheme,
                                      const juce::String& emptyText,
                                      const juce::String& tooltip)
{
    label.setJustificationType (juce::Justification::centred);
    label.setFont (juce::Font (juce::FontOptions (16.0f).withStyle ("Bold")));
    label.setMinimumHorizontalScale (0.55f);
    label.setText (emptyText, juce::dontSendNotification);
    label.setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    label.setColour (juce::Label::outlineColourId, scheme.outline);
    label.setColour (juce::Label::textColourId, scheme.text);
    label.setTooltip (tooltip);
}

inline void drawLoaderBrowserListItem (juce::Graphics& g,
                                       const TRScheme& scheme,
                                       const juce::String& displayText,
                                       int width,
                                       int height,
                                       bool rowIsSelected)
{
    g.fillAll (rowIsSelected ? scheme.fg.withAlpha (0.3f) : scheme.bg);
    g.setColour (rowIsSelected ? scheme.fg : scheme.text);
    g.setFont (juce::Font (juce::FontOptions (15.0f)));
    g.drawText (displayText, 8, 0, width - 16, height, juce::Justification::centredLeft, true);
}

// --- getExportIconArea ---
inline juce::Rectangle<int> getLoaderExportIconArea (int editorWidth,
                                                      int size = 28,
                                                      int margin = 14)
{
    return { editorWidth - size * 2 - margin - 8, margin, size, size };
}

// --- updateExportIconCache ---
inline void updateLoaderExportIconCache (juce::Path& cachedPath,
                                          int editorWidth,
                                          int size = 28,
                                          int margin = 14)
{
    const auto area = juce::Rectangle<float> (
        (float)(editorWidth - size * 2 - margin - 8),
        (float) margin,
        (float) size, (float) size).reduced (1.0f);
    cachedPath.clear();
    juce::Line<float> line ({ area.getCentreX(), area.getBottom() },
                            { area.getCentreX(), area.getY() + area.getHeight() * 0.25f });
    cachedPath.addArrow (line, area.getWidth() * 0.35f, area.getWidth() * 0.35f, area.getWidth() * 0.18f);
}

// --- getMixText helpers ---
template <typename EditorT, typename DualMixT>
inline juce::String getLoaderMixText (const EditorT& editor,
                                       const DualMixT& dualMixBar,
                                       const juce::Slider& globalMixSlider,
                                       const juce::ComboBox& mixModeCombo)
{
    juce::ignoreUnused (editor);

    if (mixModeCombo.getSelectedId() == 2)
    {
        const bool isDry = (dualMixBar.getLastTouched() != DualMixT::WET);
        const float level = isDry ? dualMixBar.getDryLevel() : dualMixBar.getWetLevel();
        const float dB = (level <= 0.0001f) ? -100.0f : 20.0f * std::log10 (level);
        if (dB <= -100.0f) return "-INF dB";
        if (std::abs (dB) < 0.05f) return "0.0 dB";
        return juce::String (dB, 1) + " dB";
    }
    const int pct = juce::roundToInt (globalMixSlider.getValue() * 100.0);
    return juce::String (pct) + "% MIX";
}

template <typename EditorT, typename DualMixT>
inline juce::String getLoaderMixTextShort (const EditorT& editor,
                                            const DualMixT& dualMixBar,
                                            const juce::Slider& globalMixSlider,
                                            const juce::ComboBox& mixModeCombo)
{
    juce::ignoreUnused (editor);

    if (mixModeCombo.getSelectedId() == 2)
    {
        const bool isDry = (dualMixBar.getLastTouched() != DualMixT::WET);
        const float level = isDry ? dualMixBar.getDryLevel() : dualMixBar.getWetLevel();
        const float dB = (level <= 0.0001f) ? -100.0f : 20.0f * std::log10 (level);
        if (dB <= -100.0f) return "-INF";
        if (std::abs (dB) < 0.05f) return "0.0";
        return juce::String (dB, 1) + " dB";
    }
    const int pct = juce::roundToInt (globalMixSlider.getValue() * 100.0);
    return juce::String (pct) + "%";
}

// --- hideFooterControls shared ---
inline void hideFooterControlsShared (const std::initializer_list<juce::Component*>& components)
{
    for (auto* c : components)
    {
        c->setVisible (false);
        c->setBounds (0, 0, 0, 0);
    }
}

inline constexpr int kLoaderFooterMixValueWidthPx = 56;
inline constexpr int kLoaderFooterDbValueWidthPx  = 66;

inline juce::Rectangle<int> makeLoaderFooterValueArea (const juce::Rectangle<int>& barBounds,
                                                       int valueWidthPx)
{
    return { barBounds.getRight() + 4, barBounds.getY(), valueWidthPx, barBounds.getHeight() };
}

inline juce::Rectangle<int> makeExpandedLoaderFooterValueArea (int panelRight,
                                                               const juce::Rectangle<int>& barBounds)
{
    return { barBounds.getRight() + 10, barBounds.getY() - 2,
             juce::jmax (0, panelRight - barBounds.getRight() - 10),
             barBounds.getHeight() + 4 };
}

template <typename DualMixBar, typename ComboFontFn, typename DbFormatFn, typename LimFormatFn>
inline void paintLoaderFooterGlobalControls (juce::Graphics& g,
                                             const TRScheme& scheme,
                                             bool footerExpanded,
                                             juce::Rectangle<int> footerPanelArea,
                                             juce::Rectangle<int> footerTitleArea,
                                             juce::ComboBox& routeCombo,
                                             juce::ComboBox& matchCombo,
                                             juce::ComboBox& mixModeCombo,
                                             juce::ComboBox& limModeCombo,
                                             juce::ComboBox& invPolCombo,
                                             juce::ComboBox& invStrCombo,
                                             juce::Slider& globalMixSlider,
                                             DualMixBar& dualMixBar,
                                             juce::Slider& globalOutputSlider,
                                             juce::Slider& limThresholdSlider,
                                             const juce::String& matchLabel,
                                             const juce::String& cachedMixTextFull,
                                             const juce::String& cachedMixTextShort,
                                             const juce::String& cachedMixIntOnly,
                                             ComboFontFn&& getComboFont,
                                             DbFormatFn&& formatDb,
                                             LimFormatFn&& formatLim)
{
    if (footerExpanded && ! footerTitleArea.isEmpty())
        drawLoaderFooterTitle (g, scheme, footerTitleArea);

    auto drawFooterComboLabel = [&] (juce::ComboBox& combo, const juce::String& text)
    {
        drawLoaderComboTopLabel (g, scheme, combo, text, getComboFont (combo));
    };

    drawFooterComboLabel (routeCombo, "ROUTE");
    drawFooterComboLabel (matchCombo, matchLabel);
    drawFooterComboLabel (mixModeCombo, "MIX");

    if (globalMixSlider.isVisible())
    {
        const auto mixBounds = globalMixSlider.getBounds();
        if (! footerExpanded)
            drawLoaderSmallTopLabel (g, scheme, mixBounds.withHeight (16).translated (0, -18), "MIX");

        const auto txt = juce::String (juce::roundToInt (globalMixSlider.getValue() * 100.0)) + "%";
        if (footerExpanded)
            drawLoaderValueLegend (g, scheme,
                                   makeExpandedLoaderFooterValueArea (footerPanelArea.getRight(), mixBounds),
                                   txt + " MIX", txt + " MIX", txt);
        else
            drawLoaderCompactValue (g, scheme,
                                    makeLoaderFooterValueArea (mixBounds, kLoaderFooterMixValueWidthPx),
                                    txt);
    }
    else if (dualMixBar.isVisible())
    {
        const auto mixBounds = dualMixBar.getBounds();
        if (! footerExpanded)
            drawLoaderSmallTopLabel (g, scheme, mixBounds.withHeight (16).translated (0, -18), "MIX");

        if (footerExpanded)
            drawLoaderValueLegend (g, scheme,
                                   makeExpandedLoaderFooterValueArea (footerPanelArea.getRight(), mixBounds),
                                   cachedMixTextFull + " MIX", cachedMixTextShort + " MIX", cachedMixIntOnly);
        else
            drawLoaderCompactValue (g, scheme,
                                    makeLoaderFooterValueArea (mixBounds, kLoaderFooterMixValueWidthPx),
                                    cachedMixIntOnly);
    }

    if (globalOutputSlider.isVisible())
    {
        const auto outBounds = globalOutputSlider.getBounds();
        if (! footerExpanded)
            drawLoaderSmallTopLabel (g, scheme, outBounds.withHeight (16).translated (0, -18), "OUTPUT");

        const auto outTxt = formatDb ((float) globalOutputSlider.getValue());
        if (footerExpanded)
            drawLoaderValueLegend (g, scheme,
                                   makeExpandedLoaderFooterValueArea (footerPanelArea.getRight(), outBounds),
                                   outTxt + " OUT", outTxt + " OUT", outTxt);
        else
            drawLoaderCompactValue (g, scheme,
                                    makeLoaderFooterValueArea (outBounds, kLoaderFooterDbValueWidthPx),
                                    outTxt);
    }

    if (limThresholdSlider.isVisible())
    {
        const auto limBounds = limThresholdSlider.getBounds();
        if (! footerExpanded)
            drawLoaderSmallTopLabel (g, scheme, limBounds.withHeight (16).translated (0, -18), "LIM");

        const auto limTxt = formatLim ((float) limThresholdSlider.getValue());
        if (footerExpanded)
            drawLoaderValueLegend (g, scheme,
                                   makeExpandedLoaderFooterValueArea (footerPanelArea.getRight(), limBounds),
                                   limTxt + " LIM", limTxt + " LIM", limTxt);
        else
            drawLoaderCompactValue (g, scheme,
                                    makeLoaderFooterValueArea (limBounds, kLoaderFooterDbValueWidthPx),
                                    limTxt);
    }

    drawFooterComboLabel (limModeCombo, "LIMIT");
    drawFooterComboLabel (invPolCombo, "INV POL");
    drawFooterComboLabel (invStrCombo, "INV STR");
}

inline void layoutHeaderAlignButtonShared (juce::Component& alignButton,
                                           int titleX,
                                           int titleWidth)
{
    constexpr int titleY = 12;
    constexpr int titleH = 32;
    constexpr int alignW = 80;
    constexpr int alignH = 24;
    const int alignX = titleX + titleWidth + 8;
    const int alignY = titleY + (titleH - alignH) / 2;
    alignButton.setBounds (alignX, alignY, alignW, alignH);
}

template <typename DualMixBar>
inline void setFooterMixBoundsShared (juce::Rectangle<int> barArea,
                                      bool isSendMode,
                                      juce::Component& globalMixSlider,
                                      DualMixBar& dualMixBar)
{
    if (isSendMode)
    {
        globalMixSlider.setVisible (false);
        globalMixSlider.setBounds (0, 0, 0, 0);
        dualMixBar.setBounds (barArea);
        dualMixBar.setVisible (true);
    }
    else
    {
        globalMixSlider.setBounds (barArea);
        globalMixSlider.setVisible (true);
        dualMixBar.setBounds (0, 0, 0, 0);
        dualMixBar.setVisible (false);
    }
}

template <typename DualMixBar>
inline void layoutSatFooterControls (juce::Rectangle<int> area,
                                     int headerTitleX,
                                     int compactFooterPanelWidth,
                                     juce::Rectangle<int>& cachedFooterPanelArea,
                                     juce::Rectangle<int>& cachedFooterTitleArea,
                                     juce::ComboBox& trimCombo,
                                     juce::ComboBox& matchCombo,
                                     juce::ComboBox& routeCombo,
                                     juce::ComboBox& mixModeCombo,
                                     juce::ComboBox& limModeCombo,
                                     juce::ComboBox& invPolCombo,
                                     juce::ComboBox& invStrCombo,
                                     juce::Component& globalMixSlider,
                                     DualMixBar& dualMixBar,
                                     juce::Component& globalOutputSlider,
                                     juce::Component& limThresholdSlider)
{
    trimCombo.setVisible (false);
    trimCombo.setBounds (0, 0, 0, 0);

    const int contentX = juce::jmax (0, headerTitleX);
    const int availableW = juce::jmax (1, area.getWidth() - contentX * 2);
    const int panelW = juce::jmin (compactFooterPanelWidth, availableW);
    const int panelX = area.getX() + (area.getWidth() - panelW) / 2;
    auto panel = area.withX (panelX).withWidth (panelW).reduced (0, 28);
    cachedFooterPanelArea = panel;

    constexpr int barH = 30;
    constexpr int comboH = 34;
    constexpr int labelReserve = 24;
    constexpr int barGap = 18;
    constexpr int comboGap = 8;
    const int sliderW = juce::jmin (260, juce::jmax (180, (int) std::round ((double) panelW * 0.52)));

    auto fitControlHeight = [] (juce::Rectangle<int> bounds, int height)
    {
        return bounds.withSizeKeepingCentre (bounds.getWidth(), juce::jmin (height, bounds.getHeight()));
    };

    auto placeBar = [&] (juce::Component& component)
    {
        auto row = panel.removeFromTop (barH);
        component.setBounds (fitControlHeight (row.removeFromLeft (sliderW), 28));
        component.setVisible (true);
        panel.removeFromTop (barGap);
    };

    cachedFooterTitleArea = panel.removeFromTop (30);
    panel.removeFromTop (22);

    auto mixRow = panel.removeFromTop (barH);
    setFooterMixBoundsShared (fitControlHeight (mixRow.removeFromLeft (sliderW), 28),
                              mixModeCombo.getSelectedId() == 2,
                              globalMixSlider,
                              dualMixBar);
    panel.removeFromTop (barGap);

    placeBar (globalOutputSlider);
    placeBar (limThresholdSlider);

    panel.removeFromTop (12);

    juce::ComboBox* combos[] = { &matchCombo, &routeCombo, &mixModeCombo, &limModeCombo, &invPolCombo, &invStrCombo };
    for (auto* combo : combos)
    {
        panel.removeFromTop (labelReserve);
        combo->setBounds (panel.removeFromTop (comboH));
        combo->setVisible (true);
        panel.removeFromTop (comboGap);
    }
}

template <typename DualMixBar>
inline void layoutCabFooterControls (juce::Rectangle<int> area,
                                     juce::Rectangle<int>& cachedFooterPanelArea,
                                     juce::Rectangle<int>& cachedFooterTitleArea,
                                     juce::ComboBox& routeCombo,
                                     juce::ComboBox& matchCombo,
                                     juce::ComboBox& trimCombo,
                                     juce::ComboBox& mixModeCombo,
                                     juce::ComboBox& limModeCombo,
                                     juce::ComboBox& invPolCombo,
                                     juce::ComboBox& invStrCombo,
                                     juce::Component& globalMixSlider,
                                     DualMixBar& dualMixBar,
                                     juce::Component& globalOutputSlider,
                                     juce::Component& limThresholdSlider)
{
    area.removeFromTop (12);
    cachedFooterPanelArea = area;

    cachedFooterTitleArea = area.removeFromTop (32);

    {
        auto row = area.removeFromTop (44);
        const int comboW = (row.getWidth() - 36) / 4;
        routeCombo.setBounds (row.removeFromLeft (comboW));
        row.removeFromLeft (8);
        matchCombo.setBounds (row.removeFromLeft (comboW));
        row.removeFromLeft (8);
        trimCombo.setBounds (row.removeFromLeft (comboW));
        row.removeFromLeft (8);
        mixModeCombo.setBounds (row.removeFromLeft (comboW));
        routeCombo.setVisible (true);
        matchCombo.setVisible (true);
        trimCombo.setVisible (true);
        mixModeCombo.setVisible (true);
    }

    {
        auto row = area.removeFromTop (34);
        setFooterMixBoundsShared (row.reduced (8, 0),
                                  mixModeCombo.getSelectedId() == 2,
                                  globalMixSlider,
                                  dualMixBar);
    }

    {
        auto row = area.removeFromTop (34);
        globalOutputSlider.setBounds (row.reduced (8, 0));
        globalOutputSlider.setVisible (true);
    }

    {
        auto row = area.removeFromTop (34);
        limThresholdSlider.setBounds (row.removeFromLeft (row.getWidth() - 100).reduced (0, 0));
        limModeCombo.setBounds (row.reduced (0, 0));
        limThresholdSlider.setVisible (true);
        limModeCombo.setVisible (true);
    }

    {
        auto row = area.removeFromTop (40);
        const int comboW = (row.getWidth() - 8) / 2;
        invPolCombo.setBounds (row.removeFromLeft (comboW));
        row.removeFromLeft (8);
        invStrCombo.setBounds (row);
        invPolCombo.setVisible (true);
        invStrCombo.setVisible (true);
    }
}

template <typename LoaderRefs, typename SetToggleAreaFn>
inline void layoutSatLoaderChrome (juce::Rectangle<int>& area,
                                   int loaderIndex,
                                   int buttonH,
                                   int gap,
                                   int toggleBarH,
                                   int toggleToFirstControlGapPx,
                                   LoaderRefs r,
                                   SetToggleAreaFn setToggleArea)
{
    r.enableBtn.setBounds (area.removeFromTop (buttonH));
    r.enableBtn.setVisible (true);
    area.removeFromTop (gap);

    auto toggleBarArea = area.removeFromTop (toggleBarH);
    setToggleArea (loaderIndex, toggleBarArea);
    area.removeFromTop (toggleToFirstControlGapPx);
}

template <typename LoaderRefs, typename ClearButtonFn, typename HasLoadedFn, typename SetToggleAreaFn>
inline void layoutCabLoaderPanel (juce::Rectangle<int> area,
                                  int loaderIndex,
                                  LoaderRefs r,
                                  bool ioExpanded,
                                  ClearButtonFn getClearButton,
                                  HasLoadedFn loaderHasLoaded,
                                  SetToggleAreaFn setToggleArea)
{
    r.enableBtn.setVisible (true);
    r.filterBar.setVisible (true);
    r.mix.setVisible (true);

    area.removeFromTop (18);

    {
        auto row1 = area.removeFromTop (52);
        auto topRow = row1.reduced (4, 0);
        r.enableBtn.setBounds (topRow.removeFromLeft (90));
        topRow.removeFromLeft (8);
        r.loaderType.setBounds (topRow.removeFromLeft (90));
        r.loaderType.setVisible (true);
    }

    {
        auto row2 = area.removeFromTop (30);
        r.fileDisp.setBounds (row2.reduced (4, 2));
        r.fileDisp.setVisible (true);

        auto clearR = row2.reduced (4, 2);
        clearR.setX (clearR.getRight() - 40);
        clearR.setWidth (40);
        if (auto* clearButton = getClearButton (loaderIndex))
        {
            clearButton->setBounds (clearR);
            clearButton->setVisible (loaderHasLoaded (loaderIndex));
        }
    }

    {
        auto row3 = area.removeFromTop (36);
        auto browseR = row3.reduced (4, 0).withWidth (80);
        r.browseBtn.setBounds (browseR);
        r.browseBtn.setVisible (true);

        auto btnRow = row3.reduced (4, 0).withLeft (browseR.getRight() + 8);
        const int btnW = 46;
        const int btnH = 24;
        r.inv.setBounds (btnRow.removeFromLeft (btnW).withHeight (btnH).withY (btnRow.getY() + 4));
        r.norm.setBounds (btnRow.removeFromLeft (btnW).withHeight (btnH).withY (btnRow.getY() + 4));
        r.env.setBounds (btnRow.removeFromLeft (btnW).withHeight (btnH).withY (btnRow.getY() + 4));
        r.rvs.setBounds (btnRow.removeFromLeft (btnW).withHeight (btnH).withY (btnRow.getY() + 4));
        r.exp.setBounds (btnRow.removeFromLeft (btnW).withHeight (btnH).withY (btnRow.getY() + 4));
        r.chaos.setBounds (btnRow.removeFromLeft (btnW).withHeight (btnH).withY (btnRow.getY() + 4));
        r.chaosFilter.setBounds (btnRow.removeFromLeft (btnW).withHeight (btnH).withY (btnRow.getY() + 4));
        r.inv.setVisible (true);
        r.norm.setVisible (true);
        r.env.setVisible (true);
        r.rvs.setVisible (true);
        r.exp.setVisible (true);
        r.chaos.setVisible (true);
        r.chaosFilter.setVisible (true);
    }

    {
        constexpr int toggleBarH = 18;
        constexpr int toggleBarPad = 6;
        auto toggleSlot = area.removeFromTop (toggleBarH + toggleBarPad);
        const int toggleBarY = toggleSlot.getY() + toggleBarPad / 2;
        setToggleArea (loaderIndex, juce::Rectangle<int> (toggleSlot.getX() + 40,
                                                          toggleBarY,
                                                          toggleSlot.getWidth() - 80,
                                                          toggleBarH));
    }

    if (ioExpanded)
    {
        const int barH = 20;
        const int barPad = 6;

        auto placePair = [&area, barH, barPad] (juce::Component& left, juce::Component& right)
        {
            auto row = area.removeFromTop (barH + barPad);
            left.setBounds (row.removeFromLeft ((row.getWidth() - 8) / 2).withHeight (barH));
            row.removeFromLeft (8);
            right.setBounds (row.withHeight (barH));
            left.setVisible (true);
            right.setVisible (true);
        };

        auto placeFull = [&area, barH, barPad] (juce::Component& component)
        {
            auto row = area.removeFromTop (barH + barPad);
            component.setBounds (row.withHeight (barH));
            component.setVisible (true);
        };

        placePair (r.hp, r.lp);
        placePair (r.in, r.out);
        placeFull (r.tilt);
        placePair (r.start, r.end);
        placePair (r.size, r.offset);
        placePair (r.pan, r.fred);
        placePair (r.pos, r.reso);
        placeFull (r.variation);

        {
            auto row = area.removeFromTop (18);
            const int lblW = (row.getWidth() - 24) / 4;
            r.chaosDisp.setBounds (row.removeFromLeft (lblW));
            row.removeFromLeft (4);
            r.chaosFilterDisp.setBounds (row.removeFromLeft (lblW));
            row.removeFromLeft (4);
            r.envDisp.setBounds (row.removeFromLeft (lblW));
            row.removeFromLeft (4);
            r.expDisp.setBounds (row.removeFromLeft (lblW));
            r.chaosDisp.setVisible (true);
            r.chaosFilterDisp.setVisible (true);
            r.envDisp.setVisible (true);
            r.expDisp.setVisible (true);
        }

        {
            auto row = area.removeFromTop (30);
            const int comboW = (row.getWidth() - 24) / 4 + 2;
            r.modeIn.setBounds (row.removeFromLeft (comboW));
            row.removeFromLeft (2);
            r.modeOut.setBounds (row.removeFromLeft (comboW));
            row.removeFromLeft (2);
            r.sumBus.setBounds (row.removeFromLeft (comboW));
            row.removeFromLeft (2);
            r.filterPos.setBounds (row.removeFromLeft (comboW));
            r.modeIn.setVisible (true);
            r.modeOut.setVisible (true);
            r.sumBus.setVisible (true);
            r.filterPos.setVisible (true);
        }

        {
            auto row = area.removeFromTop (28);
            r.filterBar.setBounds (row);
            r.filterBar.setVisible (true);
        }
    }

    {
        auto row = area.removeFromTop (24);
        r.mix.setBounds (row.reduced (8, 0).withHeight (20));
        r.mix.setVisible (true);
    }
}

template <typename LoaderRefs, typename NamClearButton>
inline void layoutSatExpandedIoPanel (juce::Rectangle<int> contentArea,
                                      juce::Rectangle<int> checkArea,
                                      int sliderW,
                                      int buttonH,
                                      int gap,
                                      int sliderH,
                                      int visualSliderH,
                                      int visualComboH,
                                      int visualAlgorithmH,
                                      int loaderHeaderBlockH,
                                      LoaderRefs r,
                                      NamClearButton& namClear,
                                      bool showRaw,
                                      bool isNamModel)
{
    auto fitControlHeight = [] (juce::Rectangle<int> bounds, int height)
    {
        return bounds.withSizeKeepingCentre (bounds.getWidth(), juce::jmin (height, bounds.getHeight()));
    };

    auto labelAreaForToggle = [] (const juce::ToggleButton& button)
    {
        if (button.getWidth() <= 0 || button.getHeight() <= 0)
            return juce::Rectangle<int>();

        const int boxSide = juce::jlimit (14,
                                          juce::jmax (14, button.getHeight() - 2),
                                          (int) std::lround (button.getHeight() * 0.65));
        const int labelX = button.getX() + boxSide + 6;
        return juce::Rectangle<int> (labelX, button.getY(), juce::jmax (0, button.getRight() - labelX), button.getHeight());
    };

    auto headerBlock = contentArea.removeFromTop (loaderHeaderBlockH);
    auto comboRow = headerBlock.removeFromTop (sliderH);
    r.satType.setBounds (fitControlHeight (comboRow.removeFromLeft (sliderW), visualAlgorithmH));
    r.satType.setVisible (true);

    constexpr int rawGap = 6;
    const auto rawSlot = fitControlHeight ({ comboRow.getX() + rawGap,
                                             comboRow.getY(),
                                             comboRow.getWidth() - rawGap,
                                             sliderH },
                                           visualSliderH);
    r.raw.setBounds (rawSlot);
    r.raw.setVisible (showRaw);
    namClear.setBounds (rawSlot);
    namClear.setVisible (isNamModel);

    constexpr int namFileNameGapY = 2;
    auto namFileArea = headerBlock.withWidth (sliderW);
    r.namBrowse.setBounds (fitControlHeight (namFileArea.removeFromTop (buttonH), visualSliderH));
    r.namBrowse.setVisible (isNamModel);
    namFileArea.removeFromTop (namFileNameGapY);
    r.namDisplay.setBounds (namFileArea);
    r.namDisplay.setVisible (isNamModel);

    auto sliderRow = contentArea.removeFromTop (sliderH);
    r.in.setBounds (fitControlHeight (sliderRow.removeFromLeft (sliderW), visualSliderH));
    r.in.setVisible (true);
    contentArea.removeFromTop (gap);

    sliderRow = contentArea.removeFromTop (sliderH);
    r.out.setBounds (fitControlHeight (sliderRow.removeFromLeft (sliderW), visualSliderH));
    r.out.setVisible (true);
    contentArea.removeFromTop (gap);

    sliderRow = contentArea.removeFromTop (sliderH);
    r.tilt.setBounds (fitControlHeight (sliderRow.removeFromLeft (sliderW), visualSliderH));
    r.tilt.setVisible (true);
    contentArea.removeFromTop (gap);

    sliderRow = contentArea.removeFromTop (sliderH);
    r.filterBar.setBounds (fitControlHeight (sliderRow.removeFromLeft (sliderW), visualSliderH));
    r.filterBar.setVisible (true);
    contentArea.removeFromTop (gap);

    sliderRow = contentArea.removeFromTop (sliderH);
    r.pan.setBounds (fitControlHeight (sliderRow.removeFromLeft (sliderW), visualSliderH));
    r.pan.setVisible (true);
    contentArea.removeFromTop (gap);

    sliderRow = contentArea.removeFromTop (sliderH);
    r.mix.setBounds (fitControlHeight (sliderRow.removeFromLeft (sliderW), visualSliderH));
    r.mix.setVisible (true);
    contentArea.removeFromTop (gap);

    constexpr int modeComboLabelOffset = 21;
    constexpr int modeComboGapY = 8;
    const int modeComboW = (sliderW - gap) / 2;
    const int comboSlotH = visualComboH;
    const int modeComboBlockH = modeComboLabelOffset + comboSlotH
                              + modeComboGapY + modeComboLabelOffset + comboSlotH;
    const int modeBlockTopLimit = r.mix.getBottom() + gap;
    const int modeBlockBottomLimit = checkArea.getY() - gap;
    const int availableModeBlockH = juce::jmax (modeComboBlockH, modeBlockBottomLimit - modeBlockTopLimit);
    const int modeVisualTop = modeBlockTopLimit + juce::jmax (0, (availableModeBlockH - modeComboBlockH) / 2);
    const int modeY = modeVisualTop + modeComboLabelOffset;
    const int modeX = contentArea.getX();

    auto modeRow1 = juce::Rectangle<int> (modeX, modeY, sliderW, comboSlotH);
    r.modeIn.setBounds  (fitControlHeight ({ modeRow1.getX(), modeRow1.getY(), modeComboW, comboSlotH }, visualComboH));
    r.modeOut.setBounds (fitControlHeight ({ modeRow1.getX() + modeComboW + gap, modeRow1.getY(), modeComboW, comboSlotH }, visualComboH));
    r.modeIn.setVisible (true);
    r.modeOut.setVisible (true);

    auto modeRow2 = juce::Rectangle<int> (modeX, modeY + comboSlotH + modeComboGapY + modeComboLabelOffset, sliderW, comboSlotH);
    r.filterPos.setBounds (fitControlHeight ({ modeRow2.getX(), modeRow2.getY(), modeComboW, comboSlotH }, visualComboH));
    r.sumBus.setBounds    (fitControlHeight ({ modeRow2.getX() + modeComboW + gap, modeRow2.getY(), modeComboW, comboSlotH }, visualComboH));
    r.filterPos.setVisible (true);
    r.sumBus.setVisible (true);

    constexpr int checkRowH = 42;
    constexpr int valuePadPx = 8;
    auto chaosRow = checkArea.removeFromTop (checkRowH);
    checkArea.removeFromTop (gap);
    auto sidechainRow = checkArea.removeFromTop (checkRowH);
    const int chsfW = sliderW;
    const int chsdX = chaosRow.getX() + sliderW + valuePadPx;
    const int chsdW = chaosRow.getRight() - chsdX;
    r.chaosFilter.setBounds (chaosRow.getX(), chaosRow.getY(), chsfW, checkRowH);
    r.chaos.setBounds (chsdX, chaosRow.getY(), chsdW, checkRowH);
    r.chaosFilter.setVisible (true);
    r.chaos.setVisible (true);
    r.chaosFilterDisp.setBounds (labelAreaForToggle (r.chaosFilter));
    r.chaosFilterDisp.setVisible (true);
    r.chaosDisp.setBounds (labelAreaForToggle (r.chaos));
    r.chaosDisp.setVisible (true);
    r.sidechain.setBounds (sidechainRow.getX(), sidechainRow.getY(), sidechainRow.getWidth(), checkRowH);
    r.sidechain.setVisible (true);
    r.sidechainDisp.setBounds (labelAreaForToggle (r.sidechain));
    r.sidechainDisp.setVisible (true);

    r.hp.setVisible (false);
    r.lp.setVisible (false);
    r.series.setVisible (false);
    r.fred.setVisible (false);
    r.pos.setVisible (false);
    r.inv.setVisible (false);
    r.exp.setVisible (false);
    r.expDisp.setVisible (false);

    r.satDrive.setVisible (false);
    r.namSlim.setVisible (false);
    r.satChar.setVisible (false);
    r.satTypeCtrl.setVisible (false);
    r.satBias.setVisible (false);
    r.satSag.setVisible (false);
    r.detail.setVisible (false);
    r.instability.setVisible (false);
    r.offset.setVisible (false);
}

template <typename LoaderRefs, typename NamClearButton>
inline void layoutSatCollapsedMainPanel (juce::Rectangle<int> contentArea,
                                         juce::Rectangle<int> checkArea,
                                         int sliderW,
                                         int buttonH,
                                         int gap,
                                         int sliderH,
                                         int checkH,
                                         int visualSliderH,
                                         int visualAlgorithmH,
                                         int loaderHeaderBlockH,
                                         LoaderRefs r,
                                         NamClearButton& namClear,
                                         bool showRaw,
                                         bool isNamModel)
{
    auto fitControlHeight = [] (juce::Rectangle<int> bounds, int height)
    {
        return bounds.withSizeKeepingCentre (bounds.getWidth(), juce::jmin (height, bounds.getHeight()));
    };

    auto labelAreaForToggle = [] (const juce::ToggleButton& button)
    {
        if (button.getWidth() <= 0 || button.getHeight() <= 0)
            return juce::Rectangle<int>();

        const int boxSide = juce::jlimit (14,
                                          juce::jmax (14, button.getHeight() - 2),
                                          (int) std::lround (button.getHeight() * 0.65));
        const int labelX = button.getX() + boxSide + 6;
        return juce::Rectangle<int> (labelX, button.getY(), juce::jmax (0, button.getRight() - labelX), button.getHeight());
    };

    auto headerBlock = contentArea.removeFromTop (loaderHeaderBlockH);
    auto comboRow = headerBlock.removeFromTop (sliderH);
    r.satType.setBounds (fitControlHeight (comboRow.removeFromLeft (sliderW), visualAlgorithmH));
    r.satType.setVisible (true);

    constexpr int rawGap = 6;
    const auto rawSlot = fitControlHeight ({ comboRow.getX() + rawGap,
                                             comboRow.getY(),
                                             comboRow.getWidth() - rawGap,
                                             sliderH },
                                           visualSliderH);
    r.raw.setBounds (rawSlot);
    r.raw.setVisible (showRaw);
    namClear.setBounds (rawSlot);
    namClear.setVisible (isNamModel);

    constexpr int namFileNameGapY = 2;
    auto namFileArea = headerBlock.withWidth (sliderW);
    r.namBrowse.setBounds (fitControlHeight (namFileArea.removeFromTop (buttonH), visualSliderH));
    r.namBrowse.setVisible (isNamModel);
    namFileArea.removeFromTop (namFileNameGapY);
    r.namDisplay.setBounds (namFileArea);
    r.namDisplay.setVisible (isNamModel);

    auto sliderRow = contentArea.removeFromTop (sliderH);
    const auto driveBounds = fitControlHeight (sliderRow.removeFromLeft (sliderW), visualSliderH);
    r.satDrive.setBounds (driveBounds);
    r.namSlim.setBounds (driveBounds);
    r.satDrive.setVisible (! isNamModel);
    r.namSlim.setVisible (isNamModel);
    contentArea.removeFromTop (gap);

    sliderRow = contentArea.removeFromTop (sliderH);
    r.satChar.setBounds (fitControlHeight (sliderRow.removeFromLeft (sliderW), visualSliderH));
    r.satChar.setVisible (true);
    contentArea.removeFromTop (gap);

    sliderRow = contentArea.removeFromTop (sliderH);
    r.satTypeCtrl.setBounds (fitControlHeight (sliderRow.removeFromLeft (sliderW), visualSliderH));
    r.satTypeCtrl.setVisible (true);
    contentArea.removeFromTop (gap);

    sliderRow = contentArea.removeFromTop (sliderH);
    r.satBias.setBounds (fitControlHeight (sliderRow.removeFromLeft (sliderW), visualSliderH));
    r.satBias.setVisible (true);
    contentArea.removeFromTop (gap);

    sliderRow = contentArea.removeFromTop (sliderH);
    r.satSag.setBounds (fitControlHeight (sliderRow.removeFromLeft (sliderW), visualSliderH));
    r.satSag.setVisible (true);
    contentArea.removeFromTop (gap);

    sliderRow = contentArea.removeFromTop (sliderH);
    r.series.setBounds (fitControlHeight (sliderRow.removeFromLeft (sliderW), visualSliderH));
    r.series.setVisible (true);
    contentArea.removeFromTop (gap);

    sliderRow = contentArea.removeFromTop (sliderH);
    r.detail.setBounds (fitControlHeight (sliderRow.removeFromLeft (sliderW), visualSliderH));
    r.detail.setVisible (true);
    contentArea.removeFromTop (gap);

    sliderRow = contentArea.removeFromTop (sliderH);
    r.instability.setBounds (fitControlHeight (sliderRow.removeFromLeft (sliderW), visualSliderH));
    r.instability.setVisible (true);
    contentArea.removeFromTop (gap);

    sliderRow = contentArea.removeFromTop (sliderH);
    r.offset.setBounds (fitControlHeight (sliderRow.removeFromLeft (sliderW), visualSliderH));
    r.offset.setVisible (true);

    constexpr int valuePadPx = 8;
    const int invW = sliderW;
    const int expX = checkArea.getX() + sliderW + valuePadPx;
    const int expW = checkArea.getRight() - expX;
    r.inv.setBounds (checkArea.getX(), checkArea.getY(), invW, checkH);
    r.inv.setVisible (true);
    r.exp.setBounds (expX, checkArea.getY(), expW, checkH);
    r.exp.setVisible (true);
    r.expDisp.setBounds (labelAreaForToggle (r.exp));
    r.expDisp.setVisible (true);

    r.in.setVisible (false);
    r.out.setVisible (false);
    r.tilt.setVisible (false);
    r.filterBar.setVisible (false);
    r.pan.setVisible (false);
    r.mix.setVisible (false);
    r.modeIn.setVisible (false);
    r.modeOut.setVisible (false);
    r.sumBus.setVisible (false);
    r.filterPos.setVisible (false);
    r.chaos.setVisible (false);
    r.chaosFilter.setVisible (false);
    r.chaosDisp.setVisible (false);
    r.chaosFilterDisp.setVisible (false);
    r.sidechain.setVisible (false);
    r.sidechainDisp.setVisible (false);
    r.hp.setVisible (false);
    r.lp.setVisible (false);
    r.fred.setVisible (false);
    r.pos.setVisible (false);
}

// --- updateIoFxMeterSliders shared (callback-based, no private member access) ---
template <typename GetLoaderRefsFn, typename GetInMeterFn, typename GetOutMeterFn, typename GetGlobalMeterFn, typename SliderT>
inline void updateIoFxMeterSlidersShared (
    bool ioFxEnabled,
    bool useCustomPalette,
    const std::array<juce::Colour, 4>& defaultPalette,
    const std::array<juce::Colour, 4>& customPalette,
    GetLoaderRefsFn getLoaderRefs,
    GetInMeterFn   getInPeak,
    GetOutMeterFn  getOutPeak,
    GetGlobalMeterFn getGlobalPeak,
    SliderT& globalOutputSlider)
{
    static std::array<double, 3> lastInMs {};
    static std::array<double, 3> lastOutMs {};
    static double lastGlobalMs = 0.0;
    constexpr double kHoldMs = 5000.0;
    constexpr float kThresh = 0.0001f;

    const auto nowMs = juce::Time::getMillisecondCounterHiRes();
    const auto& palette = useCustomPalette ? customPalette : defaultPalette;
    const auto ok = palette[2];
    const auto over = palette[3];

    auto meterActive = [nowMs, kThresh, kHoldMs] (float peak, double& lastMs) {
        if (peak > kThresh) lastMs = nowMs;
        return (nowMs - lastMs) <= kHoldMs;
    };

    for (int i = 0; i < 3; ++i)
    {
        auto r = getLoaderRefs (i);
        const float inPeak  = getInPeak (i);
        const float outPeak = getOutPeak (i);
        r.in.setIoMeter  (ioFxEnabled && meterActive (inPeak,  lastInMs[(size_t)i]),  inPeak,  ok, over);
        r.out.setIoMeter (ioFxEnabled && meterActive (outPeak, lastOutMs[(size_t)i]), outPeak, ok, over);
    }

    const float globalOut = getGlobalPeak();
    globalOutputSlider.setIoMeter (ioFxEnabled && meterActive (globalOut, lastGlobalMs), globalOut, ok, over);
}

// --- sliderValueChanged shared (parameterized slider array) ---
template <typename GetLoaderSliderArrayFn>
inline bool matchLoaderSliderInValueChanged (juce::Slider* slider,
                                              int visibleLoaderCount,
                                              GetLoaderSliderArrayFn getSlidersForLoader,
                                              const std::function<juce::Rectangle<int>(juce::Slider&,int)>& getValueAreaFn,
                                              const std::array<int, 3>& columnRight,
                                              std::function<void(juce::Rectangle<int>)> repaintArea)
{
    for (int loader = 0; loader < visibleLoaderCount; ++loader)
    {
        const int colR = columnRight[(size_t)loader];
        if (colR <= 0) continue;

        auto sliders = getSlidersForLoader (loader);
        for (auto* s : sliders)
        {
            if (slider == s)
            {
                repaintArea (s->getBounds().getUnion (getValueAreaFn (*s, colR)));
                return true;
            }
        }
    }
    return false;
}

} // namespace TR
