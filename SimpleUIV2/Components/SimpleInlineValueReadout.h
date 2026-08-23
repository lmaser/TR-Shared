#pragma once

#include "../Interaction/SimpleFocusPaint.h"
#include "../Interaction/SimpleFocusVisibility.h"
#include "../Interaction/SimpleTextEditContract.h"
#include "../Style/SimpleV2LookAndFeel.h"

#include <JuceHeader.h>

#include <functional>

namespace TR::SimpleUIV2
{
// Canonical inline value used beside a continuous rail. The resting value and
// its transient editor share exactly the same text box; no native field shell
// is painted around the readout.
class SimpleInlineValueReadout final : public juce::Component
{
public:
    using Commit = std::function<bool(const juce::String&)>;
    using Normalise = std::function<juce::String(const juce::String&)>;

    SimpleInlineValueReadout()
    {
        setWantsKeyboardFocus(true);
        setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);

        value.setBorderSize({ 0, 0, 0, 2 });
        value.setEditable(true, true, false);
        value.setWantsKeyboardFocus(false);
        value.setMouseClickGrabsKeyboardFocus(false);
        value.setJustificationType(juce::Justification::centredRight);
        value.setColour(juce::Label::backgroundColourId, juce::Colours::transparentBlack);
        value.setColour(juce::Label::outlineColourId, juce::Colours::transparentBlack);
        value.setColour(juce::Label::outlineWhenEditingColourId,
                        juce::Colours::transparentBlack);
        addAndMakeVisible(value);

        value.onEditorShow = [this]
        {
            edit.begin(value.getText());
            if (auto* editor = value.getCurrentTextEditor())
            {
                configureStableInlineEditor(value, *editor);
                editor->setHighlightedRegion(simpleNumericTokenRange(editor->getText()));
                editor->onTextChange = [this, editor] { edit.update(editor->getText()); };
                editor->onReturnKey = [this] { commitEdit(); };
                editor->onEscapeKey = [this] { cancelEdit(); };
                editor->onFocusLost = [this] { commitEdit(); };
            }
            repaint();
        };
        value.onEditorHide = [this]
        {
            repaint();
            juce::Component::SafePointer<SimpleInlineValueReadout> safe(this);
            juce::MessageManager::callAsync([safe]
            {
                if (safe != nullptr && safe->edit.isActive()) safe->commitEdit();
            });
        };
        value.onTextChange = [this]
        {
            edit.update(value.getText());
            if (edit.isActive() && !value.isBeingEdited()) commitEdit();
        };
        lookAndFeelChanged();
    }

    void setText(const juce::String& text)
    {
        if (!value.isBeingEdited()) value.setText(text, juce::dontSendNotification);
    }

    juce::String getText() const { return value.getText(); }

    void setEditable(bool shouldBeEditable)
    {
        editable = shouldBeEditable;
        value.setEditable(shouldBeEditable, shouldBeEditable, false);
        value.setTooltip(shouldBeEditable ? tooltip : juce::String());
    }

    void setValueTooltip(juce::String nextTooltip)
    {
        tooltip = std::move(nextTooltip);
        value.setTooltip(editable ? tooltip : juce::String());
    }

    void setValueJustification(juce::Justification justification)
    {
        value.setJustificationType(justification);
    }

    void setCommitContract(Commit nextCommit, Normalise nextNormalise = {})
    {
        commit = std::move(nextCommit);
        normalise = std::move(nextNormalise);
    }

    bool keyPressed(const juce::KeyPress& key) override
    {
        noteKeyboardInteraction(*this);
        if (editable && key == juce::KeyPress::returnKey)
        {
            value.showEditor();
            return true;
        }
        if (key == juce::KeyPress::escapeKey && edit.isActive())
        {
            cancelEdit();
            return true;
        }
        return juce::Component::keyPressed(key);
    }

    void focusGained(FocusChangeType cause) override
    {
        noteFocusCause(*this, cause);
        repaint();
    }

    void focusLost(FocusChangeType) override
    {
        clearKeyboardFocusVisible(*this);
        repaint();
    }

    void lookAndFeelChanged() override
    {
        value.setFont(simpleTechnicalFont(defaultTokens().type.functional));
        value.setColour(juce::Label::textColourId,
                        simpleColour(isEnabled() ? SimpleColourRole::text
                                                 : SimpleColourRole::secondaryText,
                                     this));
        repaint();
    }

    void enablementChanged() override { lookAndFeelChanged(); }

    void paintOverChildren(juce::Graphics& graphics) override
    {
        if (value.isBeingEdited() || shouldPaintKeyboardFocus(*this))
            paintHorizontalFocusKeylines(
                graphics, getLocalBounds().toFloat(),
                simpleColour(SimpleColourRole::focus, this),
                static_cast<float>(defaultTokens().interaction.focusRingWidth));
    }

    void resized() override { value.setBounds(getLocalBounds()); }

private:
    void commitEdit()
    {
        if (!edit.isActive()) return;
        const auto pending = value.getCurrentTextEditor() != nullptr
            ? value.getCurrentTextEditor()->getText() : edit.pendingValue();
        edit.update(pending);
        const auto accepted = edit.confirm(normalise, commit);
        if (!accepted)
        {
            cancelEdit();
            return;
        }
        value.setText(normalise ? normalise(pending) : pending,
                      juce::dontSendNotification);
        value.hideEditor(false);
        repaint();
    }

    void cancelEdit()
    {
        if (!edit.isActive()) return;
        value.setText(edit.cancel(), juce::dontSendNotification);
        value.hideEditor(false);
        repaint();
    }

    bool editable = true;
    juce::String tooltip;
    juce::Label value;
    SimpleTextEditContract edit;
    Commit commit;
    Normalise normalise;
};
}
