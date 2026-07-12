#pragma once

namespace TR
{

inline void drawSimpleHeader(juce::Graphics& g,const TRScheme& s,const SimpleHorizontalLayoutMetrics&,const SimpleVerticalLayoutMetrics& v,int W,juce::Rectangle<int> info,const juce::String& title,const juce::String& version,const juce::Font& font){ g.setColour(s.text); g.setFont(font); const int titleY=juce::jmax(4,v.titleTopPad-2); const int titleH=juce::jmin(v.titleH,46); g.drawText(title,24,titleY,W-136,titleH,juce::Justification::centredLeft,false); juce::Font verFont(juce::FontOptions(20.0f).withStyle("Bold")); g.setFont(verFont); const int verW=stringWidth(verFont,version)+8; const int baselineY=titleY+juce::jmax(0,(titleH-20)/2)+16; g.drawText(version,info.getX()-verW-8,baselineY-16,verW,20,juce::Justification::centred,false); g.drawEllipse(info.toFloat(),4.0f); }
inline void drawSimpleToggleLegend(juce::Graphics& g,juce::Rectangle<int> a,const juce::String& t,int,const TRScheme& s,bool en=true){ g.setColour(en ? s.text : s.text.withAlpha(0.42f)); g.setFont(juce::Font(juce::FontOptions(34.0f).withStyle("Bold"))); g.drawText(t,a,juce::Justification::centredLeft,false); }
struct SimpleMainPanelComboLabelSpec { juce::ComboBox* combo=nullptr; juce::String full, shortText; };
inline void drawSimpleMainPanelComboLabels(juce::Graphics& g,const std::vector<SimpleMainPanelComboLabelSpec>& labels,juce::Colour text,float fontPx){ for(auto& it:labels) if(it.combo&&it.combo->isVisible()){ g.setColour(text); g.setFont(juce::Font(juce::FontOptions(fontPx).withStyle("Bold"))); g.drawText(it.full,it.combo->getX(),it.combo->getY()-kSimpleComboLabelReservePx,it.combo->getWidth(),20,juce::Justification::centred,false); } }
inline void drawSimpleMainPanelComboLabels(juce::Graphics& g,std::initializer_list<SimpleMainPanelComboLabelSpec> labels,juce::Colour text,float fontPx){ g.setColour(text); g.setFont(juce::Font(juce::FontOptions(fontPx).withStyle("Bold"))); for(auto& it:labels) if(it.combo&&it.combo->isVisible()) g.drawText(it.full,it.combo->getX(),it.combo->getY()-kSimpleComboLabelReservePx,it.combo->getWidth(),20,juce::Justification::centred,false); }

//======================================================================
//  SimpleMainPanelSpec - declarative panel description for shared renderer
//======================================================================
struct SimpleMainPanelRow
{
    juce::String              rowId;
    const juce::String*       cachedFull    = nullptr;
    const juce::String*       cachedShort   = nullptr;
    const juce::String*       cachedIntOnly = nullptr;
    juce::Rectangle<int>      valueArea;
    bool                      visible = true;
};

struct SimpleMainPanelToggle
{
    juce::String       labelFull;
    juce::String       labelShort;
    juce::Button*      button    = nullptr;
    juce::Rectangle<int> labelArea;
    int                rightCollisionBound = 0;
    bool               visible   = true;
    bool               enabled   = true;
};

struct SimpleMainPanelSpec
{
    juce::String title;
    juce::String version;

    std::vector<SimpleMainPanelRow>    rows;
    std::vector<SimpleMainPanelRow>    expandedRows;     // only when IO expanded
    std::vector<SimpleMainPanelToggle> toggles;
    std::vector<SimpleMainPanelToggle> collapsedToggles; // only when IO collapsed

    std::vector<SimpleMainPanelComboLabelSpec> comboLabels;
    bool               combosVisible = false;

    bool               ioExpanded = false;
    juce::Rectangle<int> toggleBarArea;

    juce::Component*   filterBar  = nullptr;
    juce::Rectangle<int> filterValueArea;
    const juce::String* filterTextFull  = nullptr;
    const juce::String* filterTextShort = nullptr;

    const juce::Path*          infoGearPath = nullptr;
    const juce::Rectangle<float>* infoGearHole = nullptr;
};

inline SimpleMainPanelRow makeSimpleMainPanelRow (const juce::String* full,
                                                  const juce::String* shortText,
                                                  const juce::String* intOnly,
                                                  juce::Rectangle<int> valueArea,
                                                  bool visible = true)
{
    SimpleMainPanelRow row;
    row.cachedFull    = full;
    row.cachedShort   = shortText;
    row.cachedIntOnly = intOnly;
    row.valueArea     = valueArea;
    row.visible       = visible && full != nullptr && shortText != nullptr && valueArea.getWidth() > 0;
    return row;
}

inline void addSimpleMainPanelRow (std::vector<SimpleMainPanelRow>& rows,
                                   const juce::String* full,
                                   const juce::String* shortText,
                                   const juce::String* intOnly,
                                   juce::Rectangle<int> valueArea,
                                   bool visible = true)
{
    auto row = makeSimpleMainPanelRow (full, shortText, intOnly, valueArea, visible);
    if (row.visible)
        rows.push_back (row);
}

inline void addSimpleMainPanelRow (SimpleMainPanelSpec& spec,
                                   bool expandedOnly,
                                   const juce::String* full,
                                   const juce::String* shortText,
                                   const juce::String* intOnly,
                                   juce::Rectangle<int> valueArea,
                                   bool visible = true)
{
    addSimpleMainPanelRow (expandedOnly ? spec.expandedRows : spec.rows,
                           full, shortText, intOnly, valueArea, visible);
}

inline SimpleMainPanelToggle makeSimpleMainPanelToggle (juce::Button& button,
                                                        juce::Rectangle<int> labelArea,
                                                        juce::String labelFull,
                                                        juce::String labelShort,
                                                        int rightCollisionBound,
                                                        bool visible = true,
                                                        bool enabled = true)
{
    SimpleMainPanelToggle toggle;
    toggle.button = &button;
    toggle.labelArea = labelArea;
    toggle.labelFull = std::move (labelFull);
    toggle.labelShort = std::move (labelShort);
    toggle.rightCollisionBound = rightCollisionBound;
    toggle.visible = visible && button.isVisible() && labelArea.getWidth() > 0;
    toggle.enabled = enabled && button.isEnabled();
    return toggle;
}

inline void addSimpleMainPanelToggle (std::vector<SimpleMainPanelToggle>& toggles,
                                      juce::Button& button,
                                      juce::Rectangle<int> labelArea,
                                      juce::String labelFull,
                                      juce::String labelShort,
                                      int rightCollisionBound,
                                      bool visible = true,
                                      bool enabled = true)
{
    auto toggle = makeSimpleMainPanelToggle (button, labelArea, std::move (labelFull),
                                             std::move (labelShort), rightCollisionBound,
                                             visible, enabled);
    if (toggle.visible)
        toggles.push_back (toggle);
}

inline void addSimpleMainPanelToggle (SimpleMainPanelSpec& spec,
                                      bool collapsedOnly,
                                      juce::Button& button,
                                      juce::Rectangle<int> labelArea,
                                      juce::String labelFull,
                                      juce::String labelShort,
                                      int rightCollisionBound,
                                      bool visible = true,
                                      bool enabled = true)
{
    addSimpleMainPanelToggle (collapsedOnly ? spec.collapsedToggles : spec.toggles,
                              button, labelArea, std::move (labelFull), std::move (labelShort),
                              rightCollisionBound, visible, enabled);
}

inline int makeSimpleMainPanelRightBound (int editorWidth)
{
    return editorWidth - kSimpleToggleLegendCollisionPadPx;
}

inline int makeSimpleMainPanelRightBoundBefore (const juce::Component& nextComponent,
                                                int fallbackEditorWidth)
{
    return nextComponent.isVisible() ? nextComponent.getX() - kSimpleToggleLegendCollisionPadPx
                                     : makeSimpleMainPanelRightBound (fallbackEditorWidth);
}

inline void setSimpleMainPanelInfoGear (SimpleMainPanelSpec& spec,
                                        const juce::Path& path,
                                        const juce::Rectangle<float>& hole)
{
    if (! path.isEmpty())
    {
        spec.infoGearPath = &path;
        spec.infoGearHole = &hole;
    }
}

struct SimpleMainPanelRenderer {
    static void drawToggleBar(juce::Graphics& g,juce::Rectangle<int> r,bool ex,juce::Colour bg,juce::Colour fg){ g.setColour(bg); g.fillRoundedRectangle(r.toFloat(),6.0f); juce::Path p; auto cx=(float)r.getCentreX(), cy=(float)r.getCentreY(); if(ex) p.addTriangle(cx-10,cy+5,cx+10,cy+5,cx,cy-8); else p.addTriangle(cx-10,cy-5,cx+10,cy-5,cx,cy+8); g.setColour(fg); g.fillPath(p);}
    static void drawInfoGear(juce::Graphics& g,const juce::Path& p,juce::Rectangle<float> h,juce::Colour fg,juce::Colour bg){ g.setColour(fg); g.fillPath(p); g.setColour(bg); g.fillEllipse(h);}
    static void drawInfoGear(juce::Graphics& g,const juce::Path& p,juce::Rectangle<float> h,juce::Colour fg,juce::Colour bg,bool,juce::Point<int>){ drawInfoGear(g,p,h,fg,bg); }

    static void paint (juce::Graphics& g,
                       const SimpleMainPanelSpec& spec,
                       const TRScheme& scheme,
                       const juce::Font& headerFont,
                       int editorW)
    {
        static constexpr float baseFontPx      = 40.0f;
        static constexpr float minFontPx       = 18.0f;
        static constexpr float fullShrinkFloor = baseFontPx * 0.75f;

        g.fillAll (scheme.bg);

        auto tryDrawLegend = [&](const juce::Rectangle<int>& area,
                                  const juce::String& text,
                                  float shrinkFloor) -> bool
        {
            auto t = text.trim();
            if (t.isEmpty() || area.getWidth() <= 2 || area.getHeight() <= 2) return false;

            const int split = t.lastIndexOfChar (' ');
            if (split <= 0 || split >= t.length() - 1)
                return drawIfFitsWithOptionalShrink (g, area, t, baseFontPx, shrinkFloor);

            const auto value  = t.substring (0, split).trimEnd();
            const auto suffix = t.substring (split + 1).trimStart();
            return drawValueWithRightAlignedSuffix (g, area, value, suffix, false, baseFontPx, shrinkFloor);
        };

        auto drawLegendForMode = [&](const juce::Rectangle<int>& area,
                                      const juce::String& fullLegend,
                                      const juce::String& shortLegend,
                                      const juce::String& intOnlyLegend)
        {
            if (tryDrawLegend (area, fullLegend, fullShrinkFloor)) return;
            if (tryDrawLegend (area, shortLegend, minFontPx))     return;
            drawValueNoEllipsis (g, area, intOnlyLegend, juce::String(), intOnlyLegend, baseFontPx, minFontPx);
            g.setColour (scheme.text);
        };

        // Header
        {
            juce::Rectangle<int> infoArea;
            if (spec.infoGearHole)
                infoArea = spec.infoGearHole->toNearestInt();
            drawSimpleHeader (g, scheme, SimpleHorizontalLayoutMetrics{}, SimpleVerticalLayoutMetrics{}, editorW,
                              infoArea, spec.title, spec.version, headerFont);
        }

        // Toggle bar
        drawToggleBar (g, spec.toggleBarArea, spec.ioExpanded,
                       scheme.fg.withAlpha (0.25f), scheme.text);

        g.setColour (scheme.text);

        // Main rows
        for (auto& row : spec.rows)
            if (row.visible && row.cachedFull && row.cachedShort && row.cachedIntOnly)
                drawLegendForMode (row.valueArea, *row.cachedFull, *row.cachedShort, *row.cachedIntOnly);

        // Expanded-only rows
        for (auto& row : spec.expandedRows)
            if (row.visible && row.cachedFull && row.cachedShort)
                drawLegendForMode (row.valueArea, *row.cachedFull, *row.cachedShort,
                                   row.cachedIntOnly ? *row.cachedIntOnly : *row.cachedShort);

        // Combo labels
        if (spec.combosVisible)
            drawSimpleMainPanelComboLabels (g, spec.comboLabels, scheme.text, 15.0f);

        // Toggles
        for (auto& t : spec.toggles)
        {
            if (! t.visible || ! t.button) continue;
            juce::String label = chooseSimpleToggleLabel (*t.button, t.rightCollisionBound, t.labelFull, t.labelShort);
            drawSimpleToggleLegend (g, t.labelArea, label, t.rightCollisionBound, scheme, t.enabled);
        }

        // Collapsed-only toggles
        if (! spec.ioExpanded)
            for (auto& t : spec.collapsedToggles)
            {
                if (! t.visible || ! t.button) continue;
                juce::String label = chooseSimpleToggleLabel (*t.button, t.rightCollisionBound, t.labelFull, t.labelShort);
                drawSimpleToggleLegend (g, t.labelArea, label, t.rightCollisionBound, scheme, t.enabled);
            }

        g.setColour (scheme.text);

        // Info gear
        if (spec.infoGearPath && ! spec.infoGearPath->isEmpty() && spec.infoGearHole)
            drawInfoGear (g, *spec.infoGearPath, *spec.infoGearHole, scheme.text, scheme.bg);
    }
};

inline void placeSimpleRowComponent(juce::Component& c,const SimpleHorizontalLayoutMetrics& h,const SimpleVerticalLayoutMetrics& v,int row){ c.setBounds(h.barX,v.getRowY(row),h.barW,34); }
inline void placeSimpleToggleAt(juce::Button& b,int x,int y,int s=40){ b.setBounds(x,y,s,s); }
inline void placeSimpleToggleAt(juce::Button& b,const SimpleHorizontalLayoutMetrics& h,const SimpleVerticalLayoutMetrics&,bool right,int y){ const int s=40; b.setBounds(right ? h.valueX : h.barX, y, s, s); }
inline void placeSimpleWideTogglePair(juce::Button& a,juce::Button& b,int x,int y,int w,int s=40){ a.setBounds(x,y,s,s); b.setBounds(x+w/2,y,s,s); }
inline void placeSimpleWideTogglePair(juce::Button& a,juce::Button& b,const SimpleHorizontalLayoutMetrics& h,const SimpleVerticalLayoutMetrics&,int y){ placeSimpleWideTogglePair(a,b,h.barX,y,h.valueX+h.valueW-h.barX); }
inline void placeSimpleDisplayLabel(juce::Component& c, juce::Rectangle<int> r){ c.setBounds(r); }
inline void placeSimpleIoComboGrid(juce::ComboBox& a,juce::ComboBox& b,juce::ComboBox& c,juce::ComboBox& d,juce::ComboBox& e,juce::ComboBox& f,juce::ComboBox& g,juce::ComboBox& h,int x,int y,int w,int bh){ int gap=6,cw=(w-gap*3)/4; a.setBounds(x,y,cw,bh); b.setBounds(x+cw+gap,y,cw,bh); c.setBounds(x+(cw+gap)*2,y,cw,bh); d.setBounds(x+(cw+gap)*3,y,cw,bh); e.setBounds(x,y+bh+kSimpleIoComboRowGapPx,cw,bh); f.setBounds(x+cw+gap,y+bh+kSimpleIoComboRowGapPx,cw,bh); g.setBounds(x+(cw+gap)*2,y+bh+kSimpleIoComboRowGapPx,cw,bh); h.setBounds(x+(cw+gap)*3,y+bh+kSimpleIoComboRowGapPx,cw,bh); }
inline void placeSimpleIoComboGrid(const SimpleHorizontalLayoutMetrics& h,const SimpleVerticalLayoutMetrics&,int top,int bottom,juce::ComboBox& a,juce::ComboBox& b,juce::ComboBox& c,juce::ComboBox& d,juce::ComboBox& e,juce::ComboBox& f,juce::ComboBox& g,juce::ComboBox& i){ const int y=top; const int bh=juce::jlimit(kSimpleIoComboMinButtonH,44,(bottom-top-kSimpleIoComboRowGapPx)/2); placeSimpleIoComboGrid(a,b,c,d,e,f,g,i,h.barX,y,h.valueX+h.valueW-h.barX,bh); }

} // namespace TR
