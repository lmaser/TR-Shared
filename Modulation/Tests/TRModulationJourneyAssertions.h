#pragma once

#include "../UI/TRModulationWorkspace.h"

namespace TR::Modulation::Tests
{
inline juce::Rectangle<int> alphaBounds(const juce::Image& image)
{
    auto result = juce::Rectangle<int>();
    for (int y = 0; y < image.getHeight(); ++y)
        for (int x = 0; x < image.getWidth(); ++x)
            if (image.getPixelAt(x, y).getAlpha() > 24)
                result = result.isEmpty() ? juce::Rectangle<int>(x, y, 1, 1)
                                          : result.getUnion({ x, y, 1, 1 });
    return result;
}

inline juce::Rectangle<int> renderedTextBounds(juce::Label& label, float scale)
{
    juce::Image image(juce::Image::ARGB,
                      juce::jmax(1, juce::roundToInt(label.getWidth() * scale)),
                      juce::jmax(1, juce::roundToInt(label.getHeight() * scale)), true);
    juce::Graphics graphics(image);
    graphics.addTransform(juce::AffineTransform::scale(scale));
    label.paintEntireComponent(graphics, true);
    return alphaBounds(image);
}

inline bool auditStableInlineEditorVisualContract(juce::Label& label)
{
    const std::array resting {
        renderedTextBounds(label, 1.0f), renderedTextBounds(label, 1.25f),
        renderedTextBounds(label, 1.5f)
    };
    label.showEditor();
    juce::Timer::callPendingTimersSynchronously();
    auto* editor = label.getCurrentTextEditor();
    if (editor == nullptr) return false;
    const auto geometryStable = editor->getBounds() == label.getLocalBounds()
        && editor->getBorder() == juce::BorderSize<int>()
        && editor->getLeftIndent() == 0 && editor->getTopIndent() == 0
        && editor->getJustificationType() == label.getJustificationType()
        && editor->getFont() == label.getFont()
        && editor->findColour(juce::TextEditor::outlineColourId).isTransparent()
        && editor->findColour(juce::TextEditor::focusedOutlineColourId).isTransparent();
    const auto semanticColours =
        editor->findColour(juce::TextEditor::textColourId)
            == SimpleUIV2::simpleColour(SimpleUIV2::SimpleColourRole::text, &label)
        && editor->findColour(juce::TextEditor::highlightColourId)
            == SimpleUIV2::simpleColour(SimpleUIV2::SimpleColourRole::accent, &label)
                .withAlpha(0.34f)
        && editor->findColour(juce::TextEditor::highlightedTextColourId)
            == SimpleUIV2::simpleColour(SimpleUIV2::SimpleColourRole::text, &label)
        && editor->findColour(juce::CaretComponent::caretColourId)
            == SimpleUIV2::simpleColour(SimpleUIV2::SimpleColourRole::focus, &label);
    editor->setHighlightedRegion({});
    editor->setColour(juce::TextEditor::highlightColourId,
                      juce::Colours::transparentBlack);
    editor->setColour(juce::CaretComponent::caretColourId,
                      juce::Colours::transparentBlack);
    const std::array editing {
        renderedTextBounds(label, 1.0f), renderedTextBounds(label, 1.25f),
        renderedTextBounds(label, 1.5f)
    };
    label.hideEditor(false);
    juce::Timer::callPendingTimersSynchronously();
    return geometryStable && semanticColours && resting == editing;
}

inline bool auditSingleMacroTelemetryBaseline(juce::Component& card)
{
    const auto image = card.createComponentSnapshot(card.getLocalBounds(), true, 1.0f);
    if (image.getWidth() <= 12 || image.getHeight() <= 5) return false;
    const auto referenceY = image.getHeight() - 5;
    auto fullWidthRows = 0;
    for (int y = referenceY + 1; y < image.getHeight(); ++y)
    {
        auto changedPixels = 0;
        for (int x = 5; x < image.getWidth() - 5; ++x)
            if (image.getPixelAt(x, y).getARGB()
                != image.getPixelAt(x, referenceY).getARGB())
                ++changedPixels;
        if (changedPixels >= image.getWidth() - 12)
            ++fullWidthRows;
    }
    return fullWidthRows == 1;
}

inline void clickButton(juce::Component& button)
{
    const auto source = juce::Desktop::getInstance().getMainMouseSource();
    const auto point = button.getLocalBounds().getCentre().toFloat();
    const juce::MouseEvent event(source, point, {}, 1.0f, 0.0f, 0.0f, 0.0f,
                                 0.0f, &button, &button,
                                 juce::Time::getCurrentTime(), point,
                                 juce::Time::getCurrentTime(), 1, false);
    button.mouseDown(event);
    button.mouseUp(event);
    juce::Timer::callPendingTimersSynchronously();
}


struct MacroJourneyAudit
{
    bool workspaceFound = false;
    bool visible = false;
    bool hasAllMacroCards = false;
    bool hasFocusTargets = false;
    bool containerHasNoFocusRing = false;
    bool nameEditingContract = false;
};

struct MatrixSizeJourneyAudit
{
    bool preferredSizeCanonical = false;
    bool openSizeCanonical = false;
    bool returnRestoresExactSize = false;
};

// Hosts call these two transitions around the shared workspace. Keeping the
// arithmetic here gives every product one executable size/restoration contract
// without requiring a specialist editor fixture.
inline MatrixSizeJourneyAudit auditMatrixSizeJourney(juce::Point<int> initialSize,
                                                      juce::Point<int> openSize,
                                                      juce::Point<int> restoredSize)
{
    const auto preferred = UI::ModulationWorkspace::preferredEditorSize();
    return {
        preferred == juce::Point<int>(1040, 680),
        openSize == preferred,
        restoredSize == initialSize
    };
}

inline bool auditMacroNameEditingContract(juce::Component& root)
{
    int count = 0;
    bool valid = true;
    bool lifecycleChecked = false;
    auto* workspace = dynamic_cast<UI::ModulationWorkspace*>(&root);
    std::function<void(juce::Component&)> visit;
    visit = [&visit, &count, &valid, &lifecycleChecked, workspace](juce::Component& component)
    {
        if (auto* label = dynamic_cast<juce::Label*>(&component))
        {
            if (label->isEditable() && label->getTitle().startsWith("Macro "))
            {
                ++count;
                valid = valid && static_cast<bool>(label->onEditorShow)
                    && static_cast<bool>(label->onTextChange)
                    && static_cast<bool>(label->onEditorHide);
                const auto labelContract = !label->getWantsKeyboardFocus()
                    && label->findColour(juce::Label::outlineColourId).isTransparent()
                    && static_cast<bool>(label->onEditorShow)
                    && static_cast<bool>(label->onEditorHide);
                valid = valid && labelContract;
                valid = valid && auditStableInlineEditorVisualContract(*label);

                // This is the regression that the old audit missed: a real
                // editor must survive a backend/UI refresh while it is open.
                if (!lifecycleChecked && workspace != nullptr)
                {
                    lifecycleChecked = true;
                    const auto original = label->getText();
                    label->showEditor();
                    juce::Timer::callPendingTimersSynchronously();
                    auto* editor = label->getCurrentTextEditor();
                    valid = valid && editor != nullptr && label->isBeingEdited();
                    if (editor != nullptr)
                    {
                        editor->setText(original + " X", true);
                        if (editor->onTextChange) editor->onTextChange();
                        workspace->setState(workspace->state());
                        juce::Timer::callPendingTimersSynchronously();
                        valid = valid && label->isBeingEdited()
                            && label->getCurrentTextEditor() != nullptr;

                        // Exercise the shared cancellation path after a real
                        // refresh, then reopen and exercise confirmation.
                        if (editor->onEscapeKey)
                            editor->onEscapeKey();
                        juce::Timer::callPendingTimersSynchronously();
                        valid = valid && !label->isBeingEdited()
                            && label->getText() == original;

                        label->showEditor();
                        juce::Timer::callPendingTimersSynchronously();
                        editor = label->getCurrentTextEditor();
                        valid = valid && editor != nullptr && label->isBeingEdited();
                        if (editor != nullptr)
                        {
                            editor->setText(original + " Y", true);
                            if (editor->onTextChange) editor->onTextChange();
                            if (editor->onReturnKey)
                                editor->onReturnKey();
                            juce::Timer::callPendingTimersSynchronously();
                            valid = valid && !label->isBeingEdited()
                                && label->getText() == original + " Y";
                        }
                    }
                    if (label->isBeingEdited()) label->hideEditor(true);
                    label->setText(original, juce::dontSendNotification);
                    juce::Timer::callPendingTimersSynchronously();
                }
            }
        }
        for (int index = 0; index < component.getNumChildComponents(); ++index)
            visit(*component.getChildComponent(index));
    };
    visit(root);
    return valid && count == macroCount && lifecycleChecked;
}

inline MacroJourneyAudit auditMacroJourney(juce::Component* component)
{
    MacroJourneyAudit result;
    std::function<UI::ModulationWorkspace*(juce::Component&)> findWorkspace;
    findWorkspace = [&findWorkspace](juce::Component& root) -> UI::ModulationWorkspace*
    {
        if (auto* workspace = dynamic_cast<UI::ModulationWorkspace*>(&root))
            return workspace;
        for (int index = 0; index < root.getNumChildComponents(); ++index)
            if (auto* found = findWorkspace(*root.getChildComponent(index))) return found;
        return nullptr;
    };
    auto* workspace = component != nullptr ? findWorkspace(*component) : nullptr;
    if (workspace == nullptr) return result;

    result.workspaceFound = true;
    result.visible = workspace->isVisible();
    const auto layout = workspace->auditLayout();
    result.hasAllMacroCards = layout.visibleMacroCards == macroCount;

    const auto focusOrder = workspace->keyboardFocusOrder();
    result.hasFocusTargets = focusOrder.size() >= 3 + macroCount * 2;
    if (result.hasFocusTargets)
    {
        auto* value = focusOrder[3];
        SimpleUIV2::clearKeyboardFocusVisible(*value);
        result.containerHasNoFocusRing = value->getParentComponent() != nullptr
            && !SimpleUIV2::shouldPaintKeyboardFocus(*value->getParentComponent());
    }
    result.nameEditingContract = auditMacroNameEditingContract(*workspace);
    return result;
}
}
