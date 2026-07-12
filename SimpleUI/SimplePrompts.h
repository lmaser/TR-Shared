#pragma once
// Shared prompt components and prompt-opening helpers for TR simple plugins.

namespace TR
{

template<class E, class LNF, class Fn>
inline void presentSimplePrompt(E* editor, LNF& lnf, juce::AlertWindow* aw, Fn&& fn)
{
    finalizePromptButtons(*aw, lnf);
    fitAlertWindowToEditor(*aw, editor, [] (juce::AlertWindow& w) { layoutAlertWindowButtons(w); });
    presentEditorOwnedPrompt(editor, aw, std::forward<Fn>(fn));
}


// Input filter for numeric entry: only digits, one dot, optional leading minus, max 3 decimals
class NumericEntryInputFilter : public juce::TextEditor::InputFilter
{
public:
    explicit NumericEntryInputFilter (int maxDecimalsIn = 3)
        : maxDecimals (juce::jmax (0, maxDecimalsIn)) {}

    juce::String filterNewText (juce::TextEditor&, const juce::String& newInput) override
    {
        juce::String result;
        bool hasDot = false;
        int decimalsAfterDot = 0;
        for (int i = 0; i < newInput.length(); ++i)
        {
            const auto c = newInput[i];
            if ((c == '-' || c == '+') && i == 0 && result.isEmpty())
                { result += c; continue; }
            if (c == '.' && !hasDot)
                { hasDot = true; result += c; continue; }
            if (c >= '0' && c <= '9')
            {
                if (hasDot && decimalsAfterDot >= maxDecimals) continue;
                if (hasDot) ++decimalsAfterDot;
                result += c; continue;
            }
            if (c == ',')
                { if (!hasDot) { hasDot = true; result += '.'; continue; } continue; }
        }
        return result;
    }

private:
    int maxDecimals = 3;
};

inline juce::Font makeScrollPromptTitleFont();
inline juce::Font makeScrollPromptValueFont();

inline constexpr int kScrollPromptRowH = 92;
inline constexpr int kScrollPromptBarH = 28;
inline constexpr int kScrollPromptContentWidth = kPromptWidth - 184;
inline constexpr int kScrollPromptViewportInset = 18;
inline constexpr int kScrollPromptScrollBarThickness = 10;
inline juce::Font makeScrollPromptTitleFont(){ return juce::Font(juce::FontOptions(34.0f).withStyle("Bold")); }
inline juce::Font makeScrollPromptValueFont(){ return juce::Font(juce::FontOptions(32.0f).withStyle("Bold")); }

inline float getPromptTextWidth (const juce::Font& font, const juce::String& text)
{
    juce::GlyphArrangement glyphs;
    glyphs.addLineOfText (font, text, 0.0f, 0.0f);
    return glyphs.getBoundingBox (0, glyphs.getNumGlyphs(), true).getWidth();
}

inline juce::Rectangle<float> getPromptTextInkBounds (const juce::Font& font, const juce::String& text)
{
    juce::GlyphArrangement glyphs;
    glyphs.addLineOfText (font, text, 0.0f, 0.0f);
    return glyphs.getBoundingBox (0, glyphs.getNumGlyphs(), true);
}

inline juce::Font fitPromptTextToWidth (juce::Font font, const juce::String& text, int width)
{
    const float minHeight = 20.0f;
    const float maxTextW = (float) juce::jmax (24, width - 4);
    while (font.getHeight() > minHeight && getPromptTextWidth (font, text) > maxTextW)
        font.setHeight (font.getHeight() - 1.0f);
    return font;
}

class SimplePromptTitleComponent : public juce::Component
{
public:
    void setScheme (TRScheme sc)
    {
        scheme = sc;
        repaint();
    }

    void setText (juce::String newText)
    {
        text = std::move (newText);
        repaint();
    }

    const juce::String& getText() const noexcept { return text; }

    void paint (juce::Graphics& g) override
    {
        if (text.isEmpty())
            return;

        auto font = fitPromptTextToWidth (makeScrollPromptTitleFont(), text, getWidth());
        g.setColour (scheme.text);
        g.setFont (font);
        g.drawFittedText (text, getLocalBounds(), juce::Justification::centred, 1, 1.0f);
    }

private:
    TRScheme scheme {};
    juce::String text;
};

class SimpleNumericValueCell : public juce::Component
{
public:
    SimpleNumericValueCell()
    {
        valueLabel.setJustificationType (juce::Justification::centredRight);
        valueLabel.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (valueLabel);
    }

    void configure (TRScheme sc, juce::String prefixIn, juce::String unitIn, juce::String initialText, int maxDecimals)
    {
        scheme = sc;
        prefix = std::move (prefixIn);
        unit = std::move (unitIn);
        decimals = maxDecimals;

        numberText = std::move (initialText);
        valueLabel.setFont (makeScrollPromptValueFont());
        valueLabel.setColour (juce::Label::textColourId, scheme.text);
        valueLabel.setText (numberText, juce::dontSendNotification);
        resized();
        repaint();
    }

    juce::String getNumberText() const
    {
        return inlineEditor != nullptr ? inlineEditor->getText() : numberText;
    }

    void setOnCommit (std::function<void(const juce::String&)> fn)
    {
        onCommit = std::move (fn);
    }

    void resized() override
    {
        calculateLayout (makeScrollPromptValueFont());
        valueLabel.setBounds (numberBounds);
        if (inlineEditor != nullptr)
            inlineEditor->setBounds (numberBounds);
    }

    void paint (juce::Graphics& g) override
    {
        auto font = makeScrollPromptValueFont();
        auto layout = calculateLayout (font);

        g.setColour (scheme.text);

        auto drawTextAt = [&] (const juce::String& textToDraw, float x, float maxW, bool draw)
        {
            if (! draw || textToDraw.isEmpty() || maxW <= 0.0f)
                return;
            auto drawFont = fitPromptTextToWidth (font, textToDraw, juce::roundToInt (maxW));
            juce::GlyphArrangement glyphs;
            const auto ink = getPromptTextInkBounds (drawFont, textToDraw);
            const float y = ((float) getHeight() - ink.getHeight()) * 0.5f - ink.getY();
            glyphs.addLineOfText (drawFont, textToDraw, x - ink.getX(), y);
            glyphs.draw (g);
        };

        drawTextAt (prefix, layout.prefixX, layout.prefixW, true);
        drawTextAt (unit, layout.unitX, layout.unitW, true);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (numberBounds.contains (e.getPosition()))
            beginEditing();
    }

private:
    struct TextLayout
    {
        float blockX = 0.0f;
        float prefixX = 0.0f;
        float numberX = 0.0f;
        float unitX = 0.0f;
        float prefixW = 0.0f;
        float numberW = 0.0f;
        float unitW = 0.0f;
    };

    juce::String makeDisplayText() const
    {
        juce::String out;
        if (prefix.isNotEmpty())
            out << prefix;
        out << numberText;
        if (unit.isNotEmpty())
            out << " " << unit;
        return out.trim();
    }

    TextLayout calculateLayout (const juce::Font& font)
    {
        const float prefixW = prefix.isNotEmpty() ? getPromptTextInkBounds (font, prefix).getWidth() : 0.0f;
        const float unitGap = unit.isNotEmpty() ? 8.0f : 0.0f;
        const float unitW = unit.isNotEmpty() ? getPromptTextInkBounds (font, unit).getWidth() : 0.0f;
        const float availableW = (float) juce::jmax (64, getWidth() - 4);
        const float maxNumberW = juce::jmax (48.0f, availableW - prefixW - unitGap - unitW);
        const float numberW = maxNumberW;
        const float blockW = prefixW + numberW + unitGap + unitW;
        const float blockX = ((float) getWidth() - blockW) * 0.5f;

        TextLayout layout;
        layout.blockX = blockX;
        layout.prefixX = blockX;
        layout.numberX = blockX + prefixW;
        layout.unitX = layout.numberX + numberW + unitGap;
        layout.prefixW = prefixW;
        layout.numberW = numberW;
        layout.unitW = unitW;
        numberBounds = { juce::roundToInt (layout.numberX), 4, juce::roundToInt (numberW), juce::jmax (28, getHeight() - 8) };
        return layout;
    }

    void beginEditing()
    {
        if (inlineEditor != nullptr)
        {
            inlineEditor->grabKeyboardFocus();
            return;
        }

        auto editor = std::make_unique<juce::TextEditor>();
        editor->setFont (makeScrollPromptValueFont());
        editor->applyFontToAllText (makeScrollPromptValueFont());
        editor->setJustification (juce::Justification::centredRight);
        editor->setIndents (0, 0);
        editor->setSelectAllWhenFocused (true);
        editor->setColour (juce::TextEditor::backgroundColourId, scheme.bg);
        editor->setColour (juce::TextEditor::textColourId, scheme.text);
        editor->setColour (juce::TextEditor::outlineColourId, scheme.fg);
        editor->setColour (juce::TextEditor::focusedOutlineColourId, scheme.fg);
        editor->setColour (juce::TextEditor::highlightColourId, scheme.fg.withAlpha (0.35f));
        editor->setColour (juce::TextEditor::highlightedTextColourId, scheme.text);
        editor->setInputFilter (new NumericEntryInputFilter (decimals), true);
        editor->setText (numberText, false);
        editor->setBounds (numberBounds);
        editor->onReturnKey = [this]
        {
            finishEditing();
            if (auto* aw = findParentComponentOfClass<juce::AlertWindow>())
                aw->exitModalState (1);
        };
        editor->onEscapeKey = [this]
        {
            cancelEditing();
            if (auto* aw = findParentComponentOfClass<juce::AlertWindow>())
                aw->exitModalState (0);
        };
        editor->onFocusLost = [this] { finishEditing(); };

        addAndMakeVisible (*editor);
        valueLabel.setVisible (false);
        inlineEditor = std::move (editor);
        inlineEditor->grabKeyboardFocus();
    }

    void finishEditing()
    {
        if (inlineEditor != nullptr)
        {
            numberText = inlineEditor->getText();
            inlineEditor.reset();
            valueLabel.setText (numberText, juce::dontSendNotification);
            valueLabel.setVisible (true);
        }
        if (onCommit)
            onCommit (numberText);
        repaint();
    }

    void cancelEditing()
    {
        inlineEditor.reset();
        valueLabel.setVisible (true);
        repaint();
    }

    TRScheme scheme {};
    juce::String prefix, unit;
    juce::String numberText;
    int decimals = 3;
    std::function<void(const juce::String&)> onCommit;
    juce::Label valueLabel;
    std::unique_ptr<juce::TextEditor> inlineEditor;
    juce::Rectangle<int> numberBounds;
};

class SimpleNumericPromptContent : public juce::Component
{
public:
    SimpleNumericPromptContent (TRScheme sc, NumericEntryPromptSpec promptSpec, juce::String initialText)
        : scheme (sc), spec (std::move (promptSpec))
    {
        titleText = spec.title.isNotEmpty() ? spec.title : spec.label;

        valueCell.configure (scheme, spec.prefix, spec.unit, makeEditableText (std::move (initialText)), spec.maxDecimals);
        addAndMakeVisible (valueCell);
    }

    juce::String getNumberText() const { return valueCell.getNumberText(); }

    void paint (juce::Graphics& g) override
    {
        if (titleText.isEmpty())
            return;

        auto titleArea = getLocalBounds().removeFromTop (42).toFloat();
        auto font = fitPromptTextToWidth (makeScrollPromptTitleFont(), titleText, juce::roundToInt (titleArea.getWidth()));
        const auto ink = getPromptTextInkBounds (font, titleText);
        const float x = titleArea.getX() + (titleArea.getWidth() - ink.getWidth()) * 0.5f - ink.getX();
        const float y = titleArea.getY() + (titleArea.getHeight() - ink.getHeight()) * 0.5f - ink.getY();

        g.setColour (scheme.text);
        juce::GlyphArrangement glyphs;
        glyphs.addLineOfText (font, titleText, x, y);
        glyphs.draw (g);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (14, 0);
        area.removeFromTop (42);
        area.removeFromTop (10);
        const int rowH = 58;
        auto row = area.removeFromTop (rowH);

        const int availableW = row.getWidth();
        const int prefixW = spec.prefix.isNotEmpty() ? stringWidth (makeScrollPromptValueFont(), spec.prefix) : 0;
        const int unitW = spec.unit.isNotEmpty() ? stringWidth (makeScrollPromptValueFont(), spec.unit) : 0;
        const int fixedNumberW = 164;
        const int wantedW = juce::jlimit (96, availableW,
                                          juce::jmax (fixedNumberW + prefixW + unitW + 16,
                                                      stringWidth (makeScrollPromptValueFont(), spec.prefix + makeWorstCaseText() + " " + spec.unit) + 32));
        row = row.withSizeKeepingCentre (wantedW, rowH);

        valueCell.setBounds (row);
    }

private:
    juce::String makeEditableText (juce::String text) const
    {
        text = text.trim();
        if (spec.prefix.isNotEmpty() && text.startsWithIgnoreCase (spec.prefix))
            text = text.substring (spec.prefix.length()).trimStart();
        if (spec.unit.isNotEmpty() && text.endsWithIgnoreCase (spec.unit))
            text = text.dropLastCharacters (spec.unit.length()).trimEnd();
        return text;
    }

    juce::String makeWorstCaseText() const
    {
        if (spec.worstCaseText.isNotEmpty())
            return spec.worstCaseText;
        if (spec.currentDisplay.isNotEmpty())
            return spec.currentDisplay;
        return juce::String (spec.maxValue, juce::jmax (0, spec.maxDecimals));
    }

    TRScheme scheme;
    NumericEntryPromptSpec spec;
    juce::String titleText;
    SimpleNumericValueCell valueCell;
};

template<class E, class LNF> inline void openNumericEntryPopupShared(E* editor,LNF& lnf,const TRScheme& s,NumericEntryPromptSpec spec)
{
    lnf.setScheme(s);
    const auto initial=spec.currentDisplay.isNotEmpty()?spec.currentDisplay:(spec.formatValue?spec.formatValue(spec.currentValue):juce::String(spec.currentValue,spec.maxDecimals));
    auto* content = new SimpleNumericPromptContent (s, spec, initial);
    const int editorW = editor != nullptr ? editor->getWidth() : kPromptWidth;
    const int editorH = editor != nullptr ? editor->getHeight() : kPromptHeight;
    constexpr int kSimpleNumericPromptMaxW = 380;
    const int promptW = juce::jlimit (320, kSimpleNumericPromptMaxW, juce::jmax (320, editorW - 24));
    const int maxPromptH = juce::jmax (240, editorH - 24);
    content->setSize (promptCustomContentWidth (promptW), 124);

    auto* aw=createPromptAlertWindow(lnf);
    aw->setTitle(juce::String());
    aw->addCustomComponent(content);
    aw->addButton("OK",1,juce::KeyPress(juce::KeyPress::returnKey));
    aw->addButton("CANCEL",0,juce::KeyPress(juce::KeyPress::escapeKey));
    aw->setSize (promptW, juce::jlimit (220, maxPromptH, 254));

    auto layoutNumericContent = [content] (juce::AlertWindow& w)
    {
        if (content == nullptr)
            return;

        const int x = juce::jmax (0, (w.getWidth() - content->getWidth()) / 2);
        const int y = kPromptBodyTopPad + 18;
        content->setBounds (x, y, content->getWidth(), content->getHeight());
    };

    finalizePromptButtons (*aw, lnf);
    layoutNumericContent (*aw);
    fitAlertWindowToEditor (*aw, editor, [&] (juce::AlertWindow& w)
    {
        layoutAlertWindowButtons (w);
        layoutNumericContent (w);
    });
    layoutNumericContent (*aw);

    auto* rawContent = content;
    if (editor == nullptr)
    {
        delete aw;
        return;
    }

    auto forceNumericPromptBounds = [editor, aw, promptW, layoutNumericContent] () mutable
    {
        const int x = juce::jmax (0, (editor->getWidth() - promptW) / 2);
        const int y = juce::jmax (0, (editor->getHeight() - aw->getHeight()) / 2);
        aw->setBounds (x, y, promptW, aw->getHeight());
        layoutAlertWindowButtons (*aw);
        layoutNumericContent (*aw);
    };

    PromptHostBridge::setPromptOverlayActive (editor, true);
    aw->setInterceptsMouseClicks (false, true);
    forceNumericPromptBounds();
    PromptHostBridge::overlay (editor).addChildComponent (*aw);
    aw->setVisible (true);
    forceNumericPromptBounds();
    aw->toFront (false);
    aw->repaint();

    aw->enterModalState (true,
        juce::ModalCallbackFunction::create (
            [safeEditor = juce::Component::SafePointer<E> (editor),
             aw,
             rawContent,
             spec] (int result) mutable
            {
                std::unique_ptr<juce::AlertWindow> killer (aw);
                if (result != 1)
                {
                    if (spec.restoreValue)
                        spec.restoreValue();
                }
                else
                {
                    const juce::String text = rawContent != nullptr ? rawContent->getNumberText() : spec.currentDisplay;
                    if (spec.onAccept)
                        spec.onAccept (text);
                    else
                    {
                        const double parsed = spec.parseValue ? spec.parseValue (text) : text.replaceCharacter (',', '.').getDoubleValue();
                        const double value = juce::jlimit (spec.minValue, spec.maxValue, parsed);
                        if (spec.applyValue)
                            spec.applyValue (value);
                        else if (spec.slider)
                            spec.slider->setValue (value, juce::sendNotificationSync);
                    }
                }
                if (safeEditor != nullptr)
                    PromptHostBridge::setPromptOverlayActive (safeEditor.getComponent(), false);
            }),
        false);
}

struct PercentPromptRow{
    juce::String id;
    juce::String label;
    float value=0.0f;
    float defaultValue=0.0f;
    std::function<void(float)> apply;
    PercentPromptRow()=default;
    PercentPromptRow(juce::String i, juce::String l, float v, float d, std::function<void(float)> a)
        : id(std::move(i)), label(std::move(l)), value(v), defaultValue(d), apply(std::move(a)) {}
};

enum class SimpleRowKind { slider, toggle2, toggle3, toggle4, checkbox, checkboxWithToggle };

class SimpleRowsPromptContent : public juce::Component
{
public:
    struct Row { juce::String label,suffix; float min=0,max=100,value=0,def=0; int decimals=0; std::function<void(float)> apply; float initial=0; SimpleRowKind kind=SimpleRowKind::slider; std::vector<juce::String> choices; float toggleValue=0; std::function<void(float)> applyToggle; };
    explicit SimpleRowsPromptContent(TRScheme sc):scheme(sc){ setInterceptsMouseClicks(true,true); }
    void addRow(Row row)
    {
        const bool isToggle = (row.kind != SimpleRowKind::slider);
        const bool isCheckbox = (row.kind == SimpleRowKind::checkbox);
        const bool isCbToggle = (row.kind == SimpleRowKind::checkboxWithToggle);
        rows.push_back(std::move(row));
        auto& r=rows.back();
        r.initial = r.value;
        auto lab=std::make_unique<juce::Label>();
        lab->setText(isCheckbox ? (r.choices.empty() ? r.label : r.choices[(size_t)juce::jlimit(0,(int)r.choices.size()-1,0)])
                     : isCbToggle ? (r.choices.empty() ? "" : r.choices[0])
                     : r.label, juce::dontSendNotification);
        lab->setColour(juce::Label::textColourId,scheme.text); lab->setFont(makeScrollPromptTitleFont());
        lab->setJustificationType(juce::Justification::centredLeft); lab->setMinimumHorizontalScale(0.55f);
        lab->setInterceptsMouseClicks(isToggle?false:true,isToggle?false:true); addAndMakeVisible(*lab); labels.push_back(std::move(lab));
        auto val=std::make_unique<juce::Label>(); val->setColour(juce::Label::textColourId,scheme.text); val->setFont(makeScrollPromptValueFont());
        val->setJustificationType(isToggle ? juce::Justification::centred : juce::Justification::centredRight);
        val->setMinimumHorizontalScale(0.50f); val->setInterceptsMouseClicks(false,false); addAndMakeVisible(*val); values.push_back(std::move(val));
        if (isCheckbox || isCbToggle)
        {
            auto cb=std::make_unique<juce::ToggleButton>(); cb->setToggleState(r.value>=0.5f,juce::dontSendNotification);
            addAndMakeVisible(*cb); checkboxes.push_back(std::move(cb)); sliders.push_back(nullptr);
        }
        else if (!isToggle)
        {
            checkboxes.push_back(nullptr);
            auto sl=std::make_unique<juce::Slider>(); sl->setSliderStyle(juce::Slider::LinearBar); sl->setTextBoxStyle(juce::Slider::NoTextBox,false,0,0); sl->setRange(r.min,r.max,0.0); sl->setValue(r.value,juce::dontSendNotification); sl->setColour(juce::Slider::trackColourId,scheme.text); sl->setColour(juce::Slider::backgroundColourId,scheme.bg); sl->setColour(juce::Slider::thumbColourId,scheme.text); addAndMakeVisible(*sl); const int idx=(int)sliders.size(); sl->onValueChange=[this,idx]{ const float v=(float)sliders[(size_t)idx]->getValue(); rows[(size_t)idx].value=v; updateValueLabel(idx); if(rows[(size_t)idx].apply) rows[(size_t)idx].apply(v); }; sliders.push_back(std::move(sl));
        }
        else
        {
            checkboxes.push_back(nullptr);
            sliders.push_back(nullptr);
        }
        updateValueLabel((int)rows.size()-1);
    }
    void restore(){ for(auto& r:rows) if(r.apply) r.apply(r.initial); }
    void mouseDown(const juce::MouseEvent& e) override
    {
        // Dismiss inline editor if clicking outside
        if (inlineEditor != nullptr && !inlineEditor->getBounds().toFloat().contains(e.position.toFloat()))
        {
            commitInlineEditor();
        }

        for (size_t i = 0; i < rows.size(); ++i)
        {
            if (!labels[i])
                continue;

            // Slider rows: click on value label opens inline editor
            if (rows[i].kind == SimpleRowKind::slider && values[i] && values[i]->getBounds().contains (e.getPosition()))
            {
                openInlineValueEditor ((int) i);
                return;
            }

            if (rows[i].kind == SimpleRowKind::slider)
                continue;
            auto area = i < checkboxes.size() && checkboxes[i]
                ? (rows[i].kind == SimpleRowKind::checkboxWithToggle
                    ? checkboxes[i]->getBounds().getUnion(labels[i]->getBounds()).getUnion(values[i]->getBounds())
                    : checkboxes[i]->getBounds().getUnion(labels[i]->getBounds()))
                : labels[i]->getBounds().getUnion (values[i]->getBounds());
            if (area.contains (e.getPosition()))
            {
                if (rows[i].kind == SimpleRowKind::checkbox || rows[i].kind == SimpleRowKind::checkboxWithToggle)
                {
                    // Check if clicking on value area (slope toggle) for checkboxWithToggle
                    if (rows[i].kind == SimpleRowKind::checkboxWithToggle
                        && values[i]->getBounds().contains (e.getPosition()))
                    {
                        const int maxChoices = (int) rows[i].choices.size() - 1;
                        if (maxChoices <= 0) return;
                        const int curIdx = (int) std::lround (rows[i].toggleValue);
                        const int next = (curIdx + 1) % maxChoices;
                        rows[i].toggleValue = (float) next;
                        updateValueLabel ((int) i);
                        if (rows[i].applyToggle) rows[i].applyToggle ((float) next);
                        return;
                    }
                    // Toggle checkbox
                    const bool newState = ! (rows[i].value >= 0.5f);
                    rows[i].value = newState ? 1.0f : 0.0f;
                    if (i < checkboxes.size() && checkboxes[i])
                        checkboxes[i]->setToggleState (newState, juce::dontSendNotification);
                    updateValueLabel ((int) i);
                    if (rows[i].apply) rows[i].apply (newState ? 1.0f : 0.0f);
                    return;
                }
                const int maxChoices = (int) rows[i].choices.size();
                if (maxChoices <= 1) return;
                const int curIdx = (int) std::lround (rows[i].value);
                const int next = (curIdx + 1) % maxChoices;
                rows[i].value = (float) next;
                updateValueLabel ((int) i);
                if (rows[i].apply) rows[i].apply ((float) next);
                return;
            }
        }
    }
    void resized() override
    {
        const int x = 14;
        const int w = juce::jmax (200, getWidth() - 28);
        int y = 12;
        const int valueW = juce::jlimit (118, 164, w / 2 + 18);
        const int labelW = juce::jmax (72, w - valueW - 12);
        const int valueX = x + w - valueW;
        for (size_t i = 0; i < rows.size(); ++i)
        {
            const bool isToggle = (rows[i].kind != SimpleRowKind::slider);
            const bool isCheckbox = (rows[i].kind == SimpleRowKind::checkbox);
            if (isCheckbox || rows[i].kind == SimpleRowKind::checkboxWithToggle)
            {
                const int cbW = 34;
                if (i < checkboxes.size() && checkboxes[i])
                    checkboxes[i]->setBounds (x, y + 2, cbW, 34);
                int labelX = x + cbW + 3;
                if (rows[i].kind == SimpleRowKind::checkboxWithToggle)
                {
                    // Label (filter name) + value (slope) layout
                    const int lblW = juce::jmax(24, stringWidth(makeScrollPromptTitleFont(), labels[i]->getText()) + 8);
                    labels[i]->setBounds (labelX, y, lblW, 38);
                    labels[i]->setFont (fitPromptTextToWidth (makeScrollPromptTitleFont(), labels[i]->getText(), lblW));
                    const int valX = labelX + lblW + 4;
                    const int valW = w - (valX - x);
                    values[i]->setBounds (valX, y, valW, 38);
                    values[i]->setFont (fitPromptTextToWidth (makeScrollPromptValueFont(), values[i]->getText(), valW));
                }
                else
                {
                    labels[i]->setBounds (labelX, y, w - cbW - 14, 38);
                    labels[i]->setFont (fitPromptTextToWidth (makeScrollPromptTitleFont(), labels[i]->getText(), w - cbW - 14));
                }
                values[i]->setVisible (rows[i].kind == SimpleRowKind::checkboxWithToggle);
                y += kScrollPromptRowH - kScrollPromptBarH;
            }
            else if (isToggle)
            {
                const int toggleLabelW = juce::jmax(72, w - valueW);
                labels[i]->setBounds (x, y, toggleLabelW, 38);
                values[i]->setBounds (x + toggleLabelW + 8, y, w - toggleLabelW - 8, 38);
                labels[i]->setFont (fitPromptTextToWidth (makeScrollPromptTitleFont(), labels[i]->getText(), toggleLabelW));
                values[i]->setFont (fitPromptTextToWidth (makeScrollPromptValueFont(), values[i]->getText(), w - toggleLabelW - 8));
                y += kScrollPromptRowH;
            }
            else
            {
                labels[i]->setBounds (x, y, labelW, 38);
                values[i]->setBounds (valueX, y, valueW, 38);
                labels[i]->setFont (fitPromptTextToWidth (makeScrollPromptTitleFont(), labels[i]->getText(), labelW));
                values[i]->setFont (fitPromptTextToWidth (makeScrollPromptValueFont(), values[i]->getText(), valueW));
                y += 42;
                if (i < sliders.size() && sliders[i])
                    sliders[i]->setBounds (x, y, w, kScrollPromptBarH);
                y += kScrollPromptRowH - 42;
            }
        }
        if (inlineEditor != nullptr && inlineEditorRow >= 0 && inlineEditorRow < (int) values.size())
            inlineEditor->setBounds (values[(size_t)inlineEditorRow]->getBounds());
    }
    int preferredHeight() const
    {
        int h = 24;
        for (auto& r : rows)
            h += (r.kind != SimpleRowKind::slider) ? (kScrollPromptRowH - kScrollPromptBarH) : kScrollPromptRowH;
        return h;
    }
private:
    static float getPromptTextWidth (const juce::Font& font, const juce::String& text)
    {
        juce::GlyphArrangement glyphs;
        glyphs.addLineOfText (font, text, 0.0f, 0.0f);
        return glyphs.getBoundingBox (0, glyphs.getNumGlyphs(), true).getWidth();
    }

    static juce::Font fitPromptTextToWidth (juce::Font font, const juce::String& text, int width)
    {
        const float minHeight = 20.0f;
        const float maxTextW = (float) juce::jmax (24, width - 4);
        while (font.getHeight() > minHeight && getPromptTextWidth (font, text) > maxTextW)
            font.setHeight (font.getHeight() - 1.0f);
        return font;
    }

    void updateValueLabel (int i)
    {
        if (i < 0 || i >= (int) rows.size())
            return;

        const auto& r = rows[(size_t) i];
        auto& label = *values[(size_t) i];

        if (r.kind != SimpleRowKind::slider && !r.choices.empty())
        {
            if (r.kind == SimpleRowKind::checkboxWithToggle)
            {
                // choices[0] = filter name, choices[1..] = slope values
                const int idx = juce::jlimit (0, (int) r.choices.size() - 2, (int) std::lround (r.toggleValue));
                label.setText (r.choices[(size_t)(idx + 1)], juce::dontSendNotification);
            }
            else
            {
                const int idx = juce::jlimit (0, (int) r.choices.size() - 1, (int) std::lround (r.value));
                label.setText (r.choices[(size_t) idx], juce::dontSendNotification);
            }
        }
        else
        {
            label.setText (juce::String (r.value, r.decimals) + r.suffix, juce::dontSendNotification);
        }
        if (label.getWidth() > 0)
            label.setFont (fitPromptTextToWidth (makeScrollPromptValueFont(), label.getText(), label.getWidth()));
    }

    TRScheme scheme;
    std::vector<Row> rows;
    std::vector<std::unique_ptr<juce::Label>> labels, values;
    std::vector<std::unique_ptr<juce::Slider>> sliders;
    std::vector<std::unique_ptr<juce::ToggleButton>> checkboxes;

    std::unique_ptr<juce::TextEditor> inlineEditor;
    int inlineEditorRow = -1;

    void openInlineValueEditor (int i)
    {
        if (i < 0 || i >= (int) rows.size() || rows[(size_t)i].kind != SimpleRowKind::slider)
            return;
        commitInlineEditor();
        inlineEditorRow = i;
        auto& r = rows[(size_t)i];
        auto te = std::make_unique<juce::TextEditor>();
        te->setFont (makeScrollPromptValueFont());
        te->setColour (juce::TextEditor::backgroundColourId, scheme.bg);
        te->setColour (juce::TextEditor::textColourId, scheme.text);
        te->setColour (juce::TextEditor::outlineColourId, scheme.fg);
        te->setColour (juce::TextEditor::focusedOutlineColourId, scheme.fg);
        te->setColour (juce::TextEditor::highlightColourId, scheme.fg.withAlpha (0.35f));
        te->setColour (juce::TextEditor::highlightedTextColourId, scheme.text);
        te->setJustification (juce::Justification::centredRight);
        te->setText (juce::String (r.value, juce::jmax (0, r.decimals)), false);
        te->setSelectAllWhenFocused (true);
        te->setInputFilter (new NumericEntryInputFilter(), true);
        te->setBounds (values[(size_t)i]->getBounds());
        te->onReturnKey = [this] { commitInlineEditor(); };
        te->onEscapeKey = [this] { dismissInlineEditor(); };
        te->onFocusLost   = [this] { commitInlineEditor(); };
        addAndMakeVisible (*te);
        values[(size_t)i]->setVisible (false);
        inlineEditor = std::move (te);
        inlineEditor->grabKeyboardFocus();
    }

    void commitInlineEditor()
    {
        if (inlineEditor == nullptr || inlineEditorRow < 0)
            return;
        const int i = inlineEditorRow;
        auto& r = rows[(size_t)i];
        const juce::String text = inlineEditor->getText();
        const double parsed = text.replaceCharacter (',', '.').getDoubleValue();
        const float v = (float) juce::jlimit ((double) r.min, (double) r.max, parsed);
        r.value = v;
        if (i < (int) sliders.size() && sliders[(size_t)i])
            sliders[(size_t)i]->setValue (v, juce::sendNotificationSync);
        updateValueLabel (i);
        dismissInlineEditor();
    }

    void dismissInlineEditor()
    {
        if (inlineEditorRow >= 0 && inlineEditorRow < (int) values.size() && values[(size_t)inlineEditorRow])
            values[(size_t)inlineEditorRow]->setVisible (true);
        inlineEditor.reset();
        inlineEditorRow = -1;
    }
};
class SimpleRowsPromptViewportContent : public juce::Component
{
public:
    SimpleRowsPromptViewportContent(TRScheme sc, std::vector<SimpleRowsPromptContent::Row> rowsIn)
        : content(sc)
    {
        for (auto& r : rowsIn)
            content.addRow(std::move(r));
        viewport.setViewedComponent(&content, false);
        viewport.setScrollBarsShown(true, false);
        viewport.setScrollBarThickness(kScrollPromptScrollBarThickness);
        addAndMakeVisible(viewport);
    }

    void restore() { content.restore(); }
    int preferredHeight() const { return content.preferredHeight(); }

    void resized() override
    {
        viewport.setBounds(getLocalBounds());
        const int visibleW = juce::jmax(180, viewport.getLocalBounds().getWidth() - kScrollPromptScrollBarThickness - kScrollPromptViewportInset);
        content.setSize(visibleW, content.preferredHeight());
    }

private:
    SimpleRowsPromptContent content;
    juce::Viewport viewport;
};
template<class E, class LNF> inline void openRowsPromptShared(E* editor,LNF& lnf,const TRScheme& s,const juce::String& title,std::vector<SimpleRowsPromptContent::Row> rows)
{
    lnf.setScheme(s);
    auto* content=new SimpleRowsPromptViewportContent(s, std::move(rows));
    const int editorW = editor != nullptr ? editor->getWidth() : kPromptWidth;
    const int editorH = editor != nullptr ? editor->getHeight() : kPromptHeight;
    const int promptW = juce::jlimit(320, kPromptWidth, juce::jmax(320, editorW - 8));
    const int maxPromptH = juce::jmax(240, editorH - 24);
    const int visibleContentH = juce::jlimit(160, juce::jmin(430, maxPromptH - 118), content->preferredHeight());
    content->setSize(juce::jmax(260, promptW - 48), visibleContentH);
    auto* aw=createPromptAlertWindow(lnf);
    aw->setTitle(title);
    aw->addCustomComponent(content);
    aw->addButton("OK",1,juce::KeyPress(juce::KeyPress::returnKey));
    aw->addButton("CANCEL",0,juce::KeyPress(juce::KeyPress::escapeKey));
    aw->setSize(promptW, juce::jlimit(220, maxPromptH, visibleContentH+130));
    presentSimplePrompt(editor,lnf,aw,[content](int result){ if(result!=1 && content!=nullptr) content->restore(); });
}

inline void touchScrollPromptStyleContract()
{
    juce::ignoreUnused (makeScrollPromptTitleFont(), makeScrollPromptValueFont(),
                        kScrollPromptRowH, kScrollPromptBarH);
}

template<class E, class LNF> inline void openScrollablePercentPrompt(E* editor,LNF& lnf,const TRScheme& s,const juce::String& title,std::initializer_list<PercentPromptRow> rows)
{
    touchScrollPromptStyleContract();
    std::vector<SimpleRowsPromptContent::Row> out;
    for(auto& r:rows) out.push_back({r.label,"%",0.0f,100.0f,r.value,r.defaultValue,1,r.apply});
    openRowsPromptShared(editor,lnf,s,title,out);
}

template<class E, class LNF> inline void openFilterPromptShared(E* editor,LNF& lnf,const TRScheme& s,juce::AudioProcessorValueTreeState& vts,const FilterPromptSpec& spec)
{
    std::vector<SimpleRowsPromptContent::Row> rows;
    // HP  → checkboxWithToggle
    {
        SimpleRowsPromptContent::Row r;
        r.label=""; r.min=0; r.max=1;
        r.value=getParameterPlain(vts,spec.hpOnParam,0); r.def=0;
        r.kind=SimpleRowKind::checkboxWithToggle; r.choices={"HP","6dB/oct","12dB/oct","24dB/oct"};
        r.toggleValue=getParameterPlain(vts,spec.hpSlopeParam,(float)spec.slopeMin);
        r.apply=[&vts,spec](float v){ setParameterPlain(vts,spec.hpOnParam,v>=0.5f?1.0f:0.0f); };
        r.applyToggle=[&vts,spec](float v){ setParameterPlain(vts,spec.hpSlopeParam,(float) juce::jlimit (spec.slopeMin, spec.slopeMax, juce::roundToInt (v))); };
        rows.push_back(std::move(r));
    }
    rows.push_back({"HP FREQ","Hz",spec.freqMin,spec.freqMax,getParameterPlain(vts,spec.hpParam,spec.hpDefault),spec.hpDefault,0,[&vts,spec](float v){ setParameterPlain(vts,spec.hpParam,v); }});
    // LP  → checkboxWithToggle
    {
        SimpleRowsPromptContent::Row r;
        r.label=""; r.min=0; r.max=1;
        r.value=getParameterPlain(vts,spec.lpOnParam,0); r.def=0;
        r.kind=SimpleRowKind::checkboxWithToggle; r.choices={"LP","6dB/oct","12dB/oct","24dB/oct"};
        r.toggleValue=getParameterPlain(vts,spec.lpSlopeParam,(float)spec.slopeMin);
        r.apply=[&vts,spec](float v){ setParameterPlain(vts,spec.lpOnParam,v>=0.5f?1.0f:0.0f); };
        r.applyToggle=[&vts,spec](float v){ setParameterPlain(vts,spec.lpSlopeParam,(float) juce::jlimit (spec.slopeMin, spec.slopeMax, juce::roundToInt (v))); };
        rows.push_back(std::move(r));
    }
    rows.push_back({"LP FREQ","Hz",spec.freqMin,spec.freqMax,getParameterPlain(vts,spec.lpParam,spec.lpDefault),spec.lpDefault,0,[&vts,spec](float v){ setParameterPlain(vts,spec.lpParam,v); }});
    openRowsPromptShared(editor,lnf,s,"FILTER",rows);
    if(spec.refreshFilterDisplay) spec.refreshFilterDisplay();
}

template<class E, class LNF> inline void openSidechainPromptShared(E* editor,LNF& lnf,const TRScheme& s,juce::AudioProcessorValueTreeState& vts,const SidechainPromptSpec& spec)
{
    std::vector<SimpleRowsPromptContent::Row> rows;
    rows.push_back({"GAIN","dB",spec.gainMin,spec.gainMax,getParameterPlain(vts,spec.gainParam,spec.gainDefault),spec.gainDefault,0,[&vts,spec](float v){ setParameterPlain(vts,spec.gainParam,v); }});
    rows.push_back({"SMTH","%",spec.smoothMin,spec.smoothMax,getParameterPlain(vts,spec.smoothParam,spec.smoothDefault),spec.smoothDefault,1,[&vts,spec](float v){ setParameterPlain(vts,spec.smoothParam,v); }});
    if (spec.polParam != nullptr)
        rows.push_back({"POL","",spec.polMin,spec.polMax,getParameterPlain(vts,spec.polParam,spec.polDefault),spec.polDefault,2,[&vts,spec](float v){ setParameterPlain(vts,spec.polParam,v); }});
    // HP → checkboxWithToggle
    {
        SimpleRowsPromptContent::Row r;
        r.label=""; r.min=0; r.max=1;
        r.value=getParameterPlain(vts,spec.hpOnParam,0); r.def=0;
        r.kind=SimpleRowKind::checkboxWithToggle; r.choices={"HP","6dB/oct","12dB/oct","24dB/oct"};
        r.toggleValue=getParameterPlain(vts,spec.hpSlopeParam,(float)spec.slopeMin);
        r.apply=[&vts,spec](float v){ setParameterPlain(vts,spec.hpOnParam,v>=0.5f?1.0f:0.0f); };
        r.applyToggle=[&vts,spec](float v){ setParameterPlain(vts,spec.hpSlopeParam,(float) juce::jlimit (spec.slopeMin, spec.slopeMax, juce::roundToInt (v))); };
        rows.push_back(std::move(r));
    }
    rows.push_back({"HP FREQ","Hz",spec.freqMin,spec.freqMax,getParameterPlain(vts,spec.hpParam,spec.hpDefault),spec.hpDefault,0,[&vts,spec](float v){ setParameterPlain(vts,spec.hpParam,v); }});
    // LP → checkboxWithToggle
    {
        SimpleRowsPromptContent::Row r;
        r.label=""; r.min=0; r.max=1;
        r.value=getParameterPlain(vts,spec.lpOnParam,0); r.def=0;
        r.kind=SimpleRowKind::checkboxWithToggle; r.choices={"LP","6dB/oct","12dB/oct","24dB/oct"};
        r.toggleValue=getParameterPlain(vts,spec.lpSlopeParam,(float)spec.slopeMin);
        r.apply=[&vts,spec](float v){ setParameterPlain(vts,spec.lpOnParam,v>=0.5f?1.0f:0.0f); };
        r.applyToggle=[&vts,spec](float v){ setParameterPlain(vts,spec.lpSlopeParam,(float) juce::jlimit (spec.slopeMin, spec.slopeMax, juce::roundToInt (v))); };
        rows.push_back(std::move(r));
    }
    rows.push_back({"LP FREQ","Hz",spec.freqMin,spec.freqMax,getParameterPlain(vts,spec.lpParam,spec.lpDefault),spec.lpDefault,0,[&vts,spec](float v){ setParameterPlain(vts,spec.lpParam,v); }});
    openRowsPromptShared(editor,lnf,s,"SIDECHAIN",rows);
    if(spec.refreshTooltip) spec.refreshTooltip();
}

template<class E, class LNF> inline void openMixSendPromptShared(E* editor,LNF& lnf,const TRScheme& s,juce::AudioProcessorValueTreeState&,const char*,const char*,float,float,std::function<void()> refresh){ lnf.setScheme(s); auto* aw=createPromptAlertWindow(lnf); aw->setMessage("MIX/SEND"); aw->addButton("OK",1); preparePromptShell(*aw,lnf); presentEditorOwnedPrompt(editor,aw,[refresh](int){ if(refresh) refresh(); }); }
template<class E, class LNF> inline void openMidiChannelDelayPromptShared(E* editor,LNF& lnf,const TRScheme& s,std::function<int()> getCh,std::function<void(int)> setCh,std::function<int()> getD,std::function<void(int)> setD,std::function<void(int,int)> refresh){ int ch=getCh?getCh():1,d=getD?getD():0; std::vector<SimpleRowsPromptContent::Row> rows; rows.push_back({"CH","",1,16,(float)ch,1,0,[setCh](float v){ if(setCh)setCh(juce::roundToInt(v)); }}); rows.push_back({"DELAY","ms",0,250,(float)d,0,0,[setD](float v){ if(setD)setD(juce::roundToInt(v)); }}); openRowsPromptShared(editor,lnf,s,"MIDI",rows); if(refresh) refresh(ch,d); }

template<class E, class LNF, class... Args>
inline void openIntegerBarPromptShared(E* editor, LNF& lnf, const TRScheme& s, Args&&...){ lnf.setScheme(s); auto* aw=createPromptAlertWindow(lnf); aw->setMessage("VALUE"); aw->addButton("OK",1); preparePromptShell(*aw,lnf); presentEditorOwnedPrompt(editor,aw,[](int){}); }

template<class E,class LNF,class ToBar,class FromBar,class Canon,class Restore,class Apply> inline void openIntegerBarPromptShared(E* editor,LNF& lnf,const TRScheme& s,const juce::String& title,const juce::String& label,juce::String,int cur,int minV,int maxV,int,int,ToBar,FromBar,Canon,Restore restore,Apply apply){ std::vector<SimpleRowsPromptContent::Row> rows; rows.push_back({label,"",(float)minV,(float)maxV,(float)cur,(float)cur,0,[apply](float v){ apply(juce::roundToInt(v)); }}); openRowsPromptShared(editor,lnf,s,title,rows); juce::ignoreUnused(restore); }
template<class E, class LNF, class ToBar, class FromBar, class Canon, class Apply, class Restore, class Commit>
inline void openIntegerBarPromptShared(E* editor, LNF& lnf, const TRScheme& s,
                                       const juce::String& title, const juce::String& label, std::initializer_list<int>,
                                       int current, int defaultValue, int minV, int maxV, int decimals,
                                       ToBar, FromBar, Canon canonical, Apply applyValue, Restore restore, Commit commit)
{
    std::vector<SimpleRowsPromptContent::Row> rows;
    rows.push_back({label, "", (float) minV, (float) maxV, (float) current, (float) defaultValue, decimals,
                    [applyValue, canonical] (float v)
                    {
                        const int rounded = juce::roundToInt (v);
                        applyValue (canonical (rounded));
                    }});
    openRowsPromptShared (editor, lnf, s, title, rows);
    juce::ignoreUnused (restore, commit);
}
class SimpleInfoBodyContent : public juce::Component
{
public:
    SimpleInfoBodyContent (TRScheme sc, juce::String xmlText)
        : scheme (sc)
    {
        parseXml (std::move (xmlText));
    }

    int getRequiredHeight() const
    {
        int h = 16;
        for (const auto& item : items)
            h += heightFor (item.kind);
        return juce::jmax (96, h + 16);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (scheme.bg);
        auto bodyArea = getLocalBounds().reduced (8, 8);
        int y = bodyArea.getY();

        for (const auto& item : items)
        {
            const int h = heightFor (item.kind);
            const auto row = juce::Rectangle<int> (bodyArea.getX(), y, bodyArea.getWidth(), h);

            if (item.kind == Kind::spacer || item.kind == Kind::link)
            {
                y += h;
                continue;
            }

            g.setColour (scheme.text);
            if (item.kind == Kind::separator)
            {
                const int cy = row.getCentreY();
                g.drawLine ((float) row.getX() + 28.0f, (float) cy,
                            (float) row.getRight() - 28.0f, (float) cy, 2.0f);
                y += h;
                continue;
            }

            const bool heading = item.kind == Kind::heading;
            auto font = juce::Font (juce::FontOptions (heading ? 22.0f : 18.0f).withStyle ("Bold"));
            g.setFont (fitInfoTextToWidth (font, item.text, row.getWidth()));
            g.drawFittedText (item.text, row, juce::Justification::centred, 1, 0.55f);
            y += h;
        }
    }

    void resized() override
    {
        auto bodyArea = getLocalBounds().reduced (8, 8);
        int y = bodyArea.getY();
        int linkIndex = 0;

        for (const auto& item : items)
        {
            const int h = heightFor (item.kind);
            if (item.kind == Kind::link && linkIndex < (int) linkButtons.size())
            {
                auto* button = linkButtons[(size_t) linkIndex].get();
                button->setBounds (bodyArea.getX() + 18, y, bodyArea.getWidth() - 36, h);
                ++linkIndex;
            }
            y += h;
        }
    }

private:
    enum class Kind { heading, text, link, separator, spacer };
    struct Item
    {
        Kind kind = Kind::text;
        juce::String text;
        juce::URL url;
    };

    static int heightFor (Kind kind)
    {
        switch (kind)
        {
            case Kind::heading:   return 34;
            case Kind::link:      return 32;
            case Kind::separator: return 20;
            case Kind::spacer:    return 12;
            case Kind::text:      return 26;
        }
        return 26;
    }

    static float infoTextWidth (const juce::Font& font, const juce::String& text)
    {
        juce::GlyphArrangement glyphs;
        glyphs.addLineOfText (font, text, 0.0f, 0.0f);
        return glyphs.getBoundingBox (0, glyphs.getNumGlyphs(), true).getWidth();
    }

    static juce::Font fitInfoTextToWidth (juce::Font font, const juce::String& text, int width)
    {
        const float minHeight = 14.0f;
        const float maxTextW = (float) juce::jmax (24, width - 8);
        while (font.getHeight() > minHeight && infoTextWidth (font, text) > maxTextW)
            font.setHeight (font.getHeight() - 1.0f);
        return font;
    }

    void addItem (Kind kind, juce::String text = {}, juce::String urlText = {})
    {
        Item item;
        item.kind = kind;
        item.text = text.trim();
        if (urlText.isNotEmpty())
            item.url = juce::URL (urlText.trim());

        if (kind == Kind::link)
        {
            auto button = std::make_unique<juce::HyperlinkButton> (item.text, item.url);
            button->setColour (juce::HyperlinkButton::textColourId, scheme.text);
            addAndMakeVisible (*button);
            linkButtons.push_back (std::move (button));
        }

        items.push_back (std::move (item));
    }

    void parseXml (juce::String xmlText)
    {
        std::unique_ptr<juce::XmlElement> root (juce::XmlDocument::parse (xmlText));
        const juce::XmlElement* content = nullptr;

        if (root != nullptr)
        {
            content = root->getChildByName ("content");
            if (content == nullptr && root->hasTagName ("content"))
                content = root.get();
        }

        if (content != nullptr)
        {
            for (auto* child : content->getChildIterator())
            {
                const auto tag = child->getTagName().toLowerCase();
                if (tag == "heading")      addItem (Kind::heading, child->getAllSubText());
                else if (tag == "text")    addItem (Kind::text, child->getAllSubText());
                else if (tag == "link")    addItem (Kind::link, child->getAllSubText(), child->getStringAttribute ("url"));
                else if (tag == "separator") addItem (Kind::separator);
                else if (tag == "spacer")  addItem (Kind::spacer);
            }
        }

        if (items.empty())
            addItem (Kind::text, "INFO UNAVAILABLE");
    }

    TRScheme scheme;
    std::vector<Item> items;
    std::vector<std::unique_ptr<juce::HyperlinkButton>> linkButtons;
};

class SimpleInfoContent : public juce::Component
{
public:
    SimpleInfoContent (TRScheme sc, juce::String xmlText)
        : scheme (sc), body (std::make_unique<SimpleInfoBodyContent> (scheme, std::move (xmlText)))
    {
        viewport.setScrollBarsShown (true, false);
        viewport.setScrollBarThickness (kScrollPromptScrollBarThickness);
        viewport.setViewedComponent (body.get(), false);
        addAndMakeVisible (viewport);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (scheme.bg);
        g.setColour (scheme.text);
        g.setFont (makeScrollPromptTitleFont());
        g.drawText ("INFO", 20, 14, getWidth() - 40, 42, juce::Justification::centred, false);
    }

    void resized() override
    {
        auto area = getLocalBounds().withTrimmedTop (66).reduced (12, 0);
        viewport.setBounds (area);
        const int bodyW = juce::jmax (80, viewport.getWidth() - viewport.getScrollBarThickness() - 4);
        const int bodyH = juce::jmax (viewport.getHeight(), body->getRequiredHeight());
        body->setSize (bodyW, bodyH);
    }

private:
    TRScheme scheme;
    juce::Viewport viewport;
    std::unique_ptr<SimpleInfoBodyContent> body;
};
class SimpleGraphicsContent : public juce::Component
{
public:
    using Palette = std::array<juce::Colour, 4>;

    SimpleGraphicsContent (TRScheme sc, Palette def, Palette custom, bool useCustom, bool ioFx,
                           std::function<void(bool)> setCustom,
                           std::function<void(int, juce::Colour)> setColour,
                           std::function<void(bool)> setIoFx,
                           std::function<void(int, juce::Colour)> editColour,
                           std::function<void()> refresh)
        : scheme (sc), defaultPalette (def), customPalette (custom),
          targetUseCustom (useCustom), targetIoFx (ioFx),
          onSetCustom (std::move (setCustom)), onSetColour (std::move (setColour)),
          onSetIoFx (std::move (setIoFx)), onEditColour (std::move (editColour)), onRefresh (std::move (refresh)) {}

    void paint (juce::Graphics& g) override
    {
        g.fillAll (findColour (juce::AlertWindow::backgroundColourId));
        g.setColour (findColour (juce::AlertWindow::textColourId));
        g.setFont (makeScrollPromptTitleFont());
        g.drawFittedText ("I/O FX", 18, 10, getWidth() - 36, 40, juce::Justification::centred, 1, 0.65f);
    }

    void resized() override
    {
        const int pad = 24;
        const int rowW = getWidth() - pad * 2;
        const int defaultButtonY = 58;
        const int defaultSwatchesY = 104;
        const int customButtonY = 156;
        const int customSwatchesY = 202;

        useDefaultButton.setBounds (pad, defaultButtonY, rowW, 36);
        useCustomButton.setBounds  (pad, customButtonY, rowW, 36);

        const int swGap = 8;
        const int sw = juce::jlimit (30, 46, (rowW - swGap * 3) / 4);
        const int swTotal = sw * 4 + swGap * 3;
        const int swX = pad + juce::jmax (0, (rowW - swTotal) / 2);
        for (int i = 0; i < 4; ++i)
        {
            const int x = swX + i * (sw + swGap);
            defaultSwatches[(size_t) i]->setBounds (x, defaultSwatchesY, sw, 34);
            customSwatches[(size_t) i]->setBounds  (x, customSwatchesY, sw, 34);
        }

        const int footerY = 286;
        const int footerGap = 12;
        const int footerW = (rowW - footerGap) / 2;
        ioFxButton.setBounds (pad, footerY, footerW, 40);
        okButton.setBounds (pad + footerW + footerGap, footerY, footerW, 40);
    }

    void initialise()
    {
        useDefaultButton.setButtonText ("DEFAULT");
        useCustomButton.setButtonText ("CUSTOM");
        ioFxButton.setButtonText (targetIoFx ? "I/O FX ON" : "I/O FX OFF");
        okButton.setButtonText ("OK");
        for (auto* b : { &useDefaultButton, &useCustomButton, &ioFxButton, &okButton })
        {
            addAndMakeVisible (*b);
        }

        useDefaultButton.onClick = [this] { targetUseCustom = false; updateToggleButtons(); apply(); };
        useCustomButton.onClick = [this] { targetUseCustom = true; updateToggleButtons(); apply(); };
        ioFxButton.onClick = [this] { targetIoFx = ! targetIoFx; updateToggleButtons(); apply(); };
        okButton.onClick = [this] { if (auto* aw = findParentComponentOfClass<juce::AlertWindow>()) aw->exitModalState (1); };

        for (int i = 0; i < 4; ++i)
        {
            defaultSwatches[(size_t) i] = std::make_unique<PopupSwatchButton>();
            customSwatches[(size_t) i] = std::make_unique<PopupSwatchButton>();
            setPaletteSwatchColour (*defaultSwatches[(size_t) i], defaultPalette[(size_t) i]);
            setPaletteSwatchColour (*customSwatches[(size_t) i], customPalette[(size_t) i]);
            customSwatches[(size_t) i]->setTooltip (colourToHexRgb (customPalette[(size_t) i]));
            addAndMakeVisible (*defaultSwatches[(size_t) i]);
            addAndMakeVisible (*customSwatches[(size_t) i]);
            customSwatches[(size_t) i]->onLeftClick = [this, i]
            {
                auto& rng = juce::Random::getSystemRandom();
                const auto next = juce::Colour::fromRGB ((juce::uint8) rng.nextInt (256),
                                                         (juce::uint8) rng.nextInt (256),
                                                         (juce::uint8) rng.nextInt (256));
                setCustomPaletteColour (i, next);
            };
            customSwatches[(size_t) i]->onRightClick = [this, i]
            {
                const auto current = customPalette[(size_t) i];
                auto edit = onEditColour;
                if (auto* aw = findParentComponentOfClass<juce::AlertWindow>())
                    aw->exitModalState (0);
                if (edit)
                    juce::MessageManager::callAsync ([edit, i, current] () mutable { edit (i, current); });
            };
        }
        updateToggleButtons();
    }

    void apply()
    {
        if (onSetCustom) onSetCustom (targetUseCustom);
        if (onSetIoFx) onSetIoFx (targetIoFx);
        if (onRefresh) onRefresh();
        repaint();
    }

private:
    void updateToggleButtons()
    {
        useDefaultButton.setToggleState (! targetUseCustom, juce::dontSendNotification);
        useCustomButton.setToggleState (targetUseCustom, juce::dontSendNotification);
        ioFxButton.setToggleState (targetIoFx, juce::dontSendNotification);
        ioFxButton.setButtonText (targetIoFx ? "I/O FX ON" : "I/O FX OFF");
        for (auto* b : { &useDefaultButton, &useCustomButton, &ioFxButton, &okButton })
            b->repaint();
    }

    void setCustomPaletteColour (int index, juce::Colour colour)
    {
        if (! juce::isPositiveAndBelow (index, 4))
            return;

        customPalette[(size_t) index] = colour;
        if (auto* swatch = customSwatches[(size_t) index].get())
        {
            setPaletteSwatchColour (*swatch, colour);
            swatch->setTooltip (colourToHexRgb (colour));
        }
        if (onSetColour) onSetColour (index, colour);
        apply();
    }

    TRScheme scheme;
    Palette defaultPalette, customPalette;
    bool targetUseCustom = false, targetIoFx = true;
    std::function<void(bool)> onSetCustom;
    std::function<void(int, juce::Colour)> onSetColour;
    std::function<void(bool)> onSetIoFx;
    std::function<void(int, juce::Colour)> onEditColour;
    std::function<void()> onRefresh;
    juce::TextButton useDefaultButton, useCustomButton, ioFxButton, okButton;
    std::array<std::unique_ptr<PopupSwatchButton>, 4> defaultSwatches, customSwatches;
};

template<class E, class LNF, class Palette, class SetCustom, class SetColour, class SetIoFx, class Refresh>
inline void openGraphicsPopupShared(E* editor, LNF& lnf, const TRScheme& s,
                                    const Palette& defaultPalette, Palette& customPalette,
                                    bool useCustomPalette, bool ioFxEnabled,
                                    SetCustom setCustom, SetColour setColour,
                                    SetIoFx setIoFx, Refresh refresh)
{
    auto safeEditor = juce::Component::SafePointer<E> (editor);
    auto safeSetCustom = [safeEditor, setCustom = std::function<void(bool)> (setCustom)] (bool enabled) mutable
    {
        if (safeEditor != nullptr && setCustom)
            juce::MessageManager::callAsync ([safeEditor, setCustom, enabled] () mutable
            {
                if (safeEditor != nullptr && setCustom)
                    setCustom (enabled);
            });
    };
    auto safeSetColour = [safeEditor, setColour = std::function<void(int, juce::Colour)> (setColour)] (int index, juce::Colour colour) mutable
    {
        if (safeEditor != nullptr && setColour)
            juce::MessageManager::callAsync ([safeEditor, setColour, index, colour] () mutable
            {
                if (safeEditor != nullptr && setColour)
                    setColour (index, colour);
            });
    };
    auto safeSetIoFx = [safeEditor, setIoFx = std::function<void(bool)> (setIoFx)] (bool enabled) mutable
    {
        if (safeEditor != nullptr && setIoFx)
            juce::MessageManager::callAsync ([safeEditor, setIoFx, enabled] () mutable
            {
                if (safeEditor != nullptr && setIoFx)
                    setIoFx (enabled);
            });
    };
    auto safeRefresh = [safeEditor, refresh = std::function<void()> (refresh)] () mutable
    {
        if (safeEditor != nullptr && refresh)
            juce::MessageManager::callAsync ([safeEditor, refresh] () mutable
            {
                if (safeEditor != nullptr && refresh)
                    refresh();
            });
    };
    auto openHexColourPrompt = [safeEditor, &lnf, s, safeSetColour] (int index, juce::Colour current) mutable
    {
        if (safeEditor == nullptr)
            return;

        lnf.setScheme (s);
        auto* colorAw = createPromptAlertWindow (lnf);
        colorAw->addTextEditor ("hex", colourToHexRgb (current), juce::String());
        if (auto* te = colorAw->getTextEditor ("hex"))
            te->setInputFilter (new HexInputFilter(), true);
        colorAw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
        colorAw->addButton ("CANCEL", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        finalizePromptButtons (*colorAw, lnf, [] (juce::AlertWindow& a) { applyPromptShellSize (a); });
        const auto font = kBoldFont40();
        preparePromptTextEditor (*colorAw, "hex", s.bg, s.text, s.fg, font, true, 6);
        fitAlertWindowToEditor (*colorAw, safeEditor.getComponent(), [&] (juce::AlertWindow& a)
        {
            layoutAlertWindowButtons (a);
            preparePromptTextEditor (a, "hex", s.bg, s.text, s.fg, font, true, 6);
        });
        preparePromptTextEditor (*colorAw, "hex", s.bg, s.text, s.fg, font, true, 6);

        auto* rawAw = colorAw;
        presentEditorOwnedPrompt (safeEditor.getComponent(), colorAw,
            [rawAw, index, safeSetColour] (int result) mutable
            {
                if (result != 1 || rawAw == nullptr)
                    return;
                juce::Colour parsed;
                if (tryParseHexColour (rawAw->getTextEditorContents ("hex"), parsed))
                    safeSetColour (index, parsed);
            },
            true);
    };

    lnf.setScheme(s);
    using Content = SimpleGraphicsContent;
    auto* content = new Content (s, Content::Palette { defaultPalette[0], defaultPalette[1], defaultPalette[2], defaultPalette[3] },
                                 Content::Palette { customPalette[0], customPalette[1], customPalette[2], customPalette[3] },
                                 useCustomPalette, ioFxEnabled,
                                 std::function<void(bool)> (safeSetCustom),
                                 std::function<void(int, juce::Colour)> (safeSetColour),
                                 std::function<void(bool)> (safeSetIoFx),
                                 std::function<void(int, juce::Colour)> (openHexColourPrompt),
                                 std::function<void()> (safeRefresh));
    const int editorW = editor != nullptr ? editor->getWidth() : kPromptWidth;
    const int editorH = editor != nullptr ? editor->getHeight() : kPromptHeight;
    const int promptW = juce::jlimit (320, kPromptWidth, juce::jmax (320, editorW - 24));
    const int promptH = juce::jlimit (380, juce::jmax (380, editorH - 24), 440);
    content->initialise();
    content->setSize (promptCustomContentWidth (promptW), juce::jmax (336, promptH - 58));
    auto* aw = createPromptAlertWindow (lnf);
    aw->addCustomComponent (content);
    aw->setSize (promptW, promptH);
    presentSimplePrompt (editor, lnf, aw, [] (int) {});
}
template<class E, class LNF, class OpenGraphics>
inline void openInfoPopupFromXmlShared(E* editor, LNF& lnf, const TRScheme& s,
                                       const char* xml, OpenGraphics openGraphics)
{
    lnf.setScheme(s);
    const int editorW = editor != nullptr ? editor->getWidth() : kPromptWidth;
    const int editorH = editor != nullptr ? editor->getHeight() : kPromptHeight;
    const int promptW = juce::jlimit (320, kPromptWidth, juce::jmax (320, editorW - 24));
    const int promptH = juce::jlimit (360, juce::jmax (360, editorH - 24), 500);
    auto* content = new SimpleInfoContent (s, xml != nullptr ? juce::String (xml) : juce::String());
    content->setSize (promptCustomContentWidth (promptW), juce::jmax (260, promptH - 118));
    auto* aw = createPromptAlertWindow (lnf);
    aw->addCustomComponent (content);
    aw->addButton ("GRAPHICS", 2);
    aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->setSize (promptW, promptH);
    presentSimplePrompt (editor, lnf, aw,
        [safeEditor = juce::Component::SafePointer<E> (editor),
         open = std::function<void()> (openGraphics)] (int result) mutable
        {
            if (result == 2 && safeEditor != nullptr && open)
            {
                juce::MessageManager::callAsync ([safeEditor, open = std::move (open)] () mutable
                {
                    if (safeEditor != nullptr && open)
                        open();
                });
            }
        });
}
template<class E, class LNF> inline void openSimpleChaosPromptAction(E* editor,LNF& lnf,const TRScheme& s,juce::AudioProcessorValueTreeState& vts,const SimpleChaosPromptBinding& b,std::function<void()> refresh){ std::vector<SimpleRowsPromptContent::Row> rows; rows.push_back({"AMT","%",0,100,getParameterPlain(vts,b.amountParamId,0),0,1,[&vts,b](float v){ setParameterPlain(vts,b.amountParamId,v); }}); rows.push_back({"SPD","%",0,100,getParameterPlain(vts,b.speedParamId,0),0,1,[&vts,b](float v){ setParameterPlain(vts,b.speedParamId,v); }}); openRowsPromptShared(editor,lnf,s,"CHAOS",rows); if(refresh)refresh(); }
template<class Fn> inline void openSimpleChaosSelectorPromptAction(Fn&& fn,const char* a,const char* sp,bool filter){ fn(a,sp,filter?juce::String("CHSF"):juce::String("CHSD")); }
template<class E, class LNF> inline void openSimpleDelayMsPromptAction(E* editor,LNF& lnf,const TRScheme& s,juce::AudioProcessorValueTreeState& vts,const char* id,float cur,float minV,float maxV,float,std::function<void(float)> refresh){ std::vector<SimpleRowsPromptContent::Row> rows; rows.push_back({"DELAY","ms",minV,maxV,cur,cur,0,[&vts,id](float v){ setParameterPlain(vts,id,v); }}); openRowsPromptShared(editor,lnf,s,"DELAY",rows); if(refresh)refresh(cur); }
template<class E,class LNF,class Apply,class Restore,class Commit> inline void openSimpleDelayMsPromptAction(E* editor,LNF& lnf,const TRScheme& s,int currentMs,int maxMs,Apply apply,Restore restore,Commit commit){ std::vector<SimpleRowsPromptContent::Row> rows; rows.push_back({"DELAY","ms",0,(float)maxMs,(float)currentMs,(float)currentMs,0,[apply](float v){ apply(juce::roundToInt(v)); }}); openRowsPromptShared(editor,lnf,s,"DELAY",rows); juce::ignoreUnused(restore,commit); }
template<class E, class LNF> inline void openEchoGrainPromptShared(E* editor,LNF& lnf,const TRScheme& s,juce::AudioProcessorValueTreeState& vts,const EchoGrainPromptSpec& spec){ touchScrollPromptStyleContract(); int mode=spec.modeDefault; if(auto* r=vts.getRawParameterValue(spec.modeParam)) mode=(int)r->load(); std::vector<SimpleRowsPromptContent::Row> rows; { SimpleRowsPromptContent::Row m; m.label="MODE"; m.min=0; m.max=1; m.value=(float)mode; m.def=(float)spec.modeDefault; m.kind=SimpleRowKind::toggle2; m.choices={"DIRECT","RVS"}; m.apply=[&vts,spec](float v){ setParameterPlain(vts,spec.modeParam,(float)juce::roundToInt(v)); }; rows.push_back(std::move(m)); } rows.push_back({"SMTH","x",spec.smoothMin,spec.smoothMax,getParameterPlain(vts,spec.smoothParam,spec.smoothDefault),spec.smoothDefault,2,[&vts,spec](float v){ setParameterPlain(vts,spec.smoothParam,v); }}); rows.push_back({"SIZE","ms",spec.sizeMinMs,spec.sizeMaxMs,getParameterPlain(vts,spec.sizeParam,spec.sizeDefaultMs),spec.sizeDefaultMs,0,[&vts,spec](float v){ setParameterPlain(vts,spec.sizeParam,v); }}); rows.push_back({"PITCH","st",spec.pitchMinSt,spec.pitchMaxSt,getParameterPlain(vts,spec.pitchParam,spec.pitchDefaultSt),spec.pitchDefaultSt,1,[&vts,spec](float v){ setParameterPlain(vts,spec.pitchParam,v); }}); openRowsPromptShared(editor,lnf,s,"GRN",rows); if(spec.refreshTooltip) spec.refreshTooltip(mode,spec.smoothDefault,spec.sizeDefaultMs,spec.pitchDefaultSt); }

} // namespace TR

