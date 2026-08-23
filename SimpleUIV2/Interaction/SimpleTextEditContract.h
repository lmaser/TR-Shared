#pragma once

#include <JuceHeader.h>
#include "SimpleFocusPaint.h"
#include "SimpleFocusVisibility.h"
#include "../Style/SimpleV2LookAndFeel.h"

#include <functional>

namespace TR::SimpleUIV2
{
inline juce::Range<int> simpleNumericTokenRange(const juce::String& text)
{
    const auto isNumeric = [](juce::juce_wchar character)
    {
        return (character >= '0' && character <= '9') || character == '-'
            || character == '+' || character == '.' || character == ',';
    };
    auto start = 0;
    while (start < text.length() && !isNumeric(text[start])) ++start;
    auto end = start;
    while (end < text.length() && isNumeric(text[end])) ++end;
    return { start, end };
}

inline void configureStableInlineEditor(juce::Label& label,
                                        juce::TextEditor& editor)
{
    editor.setBorder({});
    editor.setIndents(0, 0);
    editor.setMultiLine(false, false);
    editor.setScrollbarsShown(false);
    editor.setJustification(label.getJustificationType());
    editor.setColour(juce::TextEditor::backgroundColourId,
                     juce::Colours::transparentBlack);
    const auto textColour = simpleColour(SimpleColourRole::text, &label);
    editor.setColour(juce::TextEditor::textColourId, textColour);
    editor.setColour(juce::TextEditor::highlightColourId,
                     simpleColour(SimpleColourRole::accent, &label).withAlpha(0.34f));
    editor.setColour(juce::TextEditor::highlightedTextColourId,
                     simpleColour(SimpleColourRole::text, &label));
    editor.setColour(juce::CaretComponent::caretColourId,
                     simpleColour(SimpleColourRole::focus, &label));
    // TextEditor stores colour in its attributed text runs. Apply the font
    // only after the semantic text colour is installed, otherwise JUCE keeps
    // the colour inherited when Label created the editor (white in Light).
    editor.applyFontToAllText(label.getFont());
    editor.applyColourToAllText(textColour, true);
    editor.setColour(juce::TextEditor::textColourId, textColour);
    editor.setColour(juce::TextEditor::outlineColourId,
                     juce::Colours::transparentBlack);
    editor.setColour(juce::TextEditor::focusedOutlineColourId,
                     juce::Colours::transparentBlack);
}

class SimpleFieldTextEditor : public juce::TextEditor
{
public:
    std::function<void()> focusGainedCallback;

    SimpleFieldTextEditor()
    {
        setColour(juce::TextEditor::focusedOutlineColourId,
                  juce::Colours::transparentBlack);
    }

    void paint(juce::Graphics& graphics) override
    {
        juce::TextEditor::paint(graphics);
        drawHorizontalFocus(graphics, *this);
    }

    void focusGained(FocusChangeType cause) override
    {
        juce::TextEditor::focusGained(cause);
        noteFocusCause(*this, cause);
        if (focusGainedCallback && !dispatchingFocusCallback)
        {
            const juce::ScopedValueSetter<bool> guard(dispatchingFocusCallback, true);
            focusGainedCallback();
        }
        repaint();
    }

    void focusLost(FocusChangeType cause) override
    {
        juce::TextEditor::focusLost(cause);
        clearKeyboardFocusVisible(*this);
        repaint();
    }

    void mouseDown(const juce::MouseEvent& event) override
    {
        clearKeyboardFocusVisible(*this);
        juce::TextEditor::mouseDown(event);
    }

private:
    bool dispatchingFocusCallback = false;
};

using SimpleFocusTextEditor = SimpleFieldTextEditor;

// Shared lifecycle state for fields edited through an inline JUCE editor.
// Product code owns the field-specific validation and commit operation.
class SimpleTextEditContract
{
public:
    using Normalise = std::function<juce::String(const juce::String&)>;
    using Commit = std::function<bool(const juce::String&)>;

    void begin(const juce::String& value)
    {
        original = value;
        pending = value;
        active = true;
    }

    void update(const juce::String& value)
    {
        if (active) pending = value;
    }

    bool confirm(const Normalise& normalise, const Commit& commit)
    {
        if (!active) return true;
        const auto value = normalise ? normalise(pending) : pending;
        if (commit && !commit(value)) return false;
        pending = value;
        original = value;
        active = false;
        return true;
    }

    juce::String cancel()
    {
        active = false;
        pending = original;
        return original;
    }

    bool isActive() const noexcept { return active; }
    const juce::String& originalValue() const noexcept { return original; }
    const juce::String& pendingValue() const noexcept { return pending; }

private:
    juce::String original;
    juce::String pending;
    bool active = false;
};
}
