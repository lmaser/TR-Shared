#include "SimpleDescriptorControl.h"
#include "SimpleCompactSelectorGeometry.h"

#include "../Interaction/SimpleFocusPaint.h"
#include "../Style/SimpleTokens.h"
#include "../Style/SimpleV2LookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace TR::SimpleUIV2
{
namespace
{
class CompactValueToggle final : public juce::ToggleButton
{
public:
    explicit CompactValueToggle(const juce::String& stableLabel)
        : juce::ToggleButton(stableLabel), label(stableLabel) {}

    void paintButton(juce::Graphics& g, bool, bool) override
    {
        const auto geometry = calculateCompactSelectorGeometry(getLocalBounds(), true);
        auto display = getButtonText();
        if (display.startsWithIgnoreCase(label))
            display = display.substring(label.length()).trimStart();
        if (display.isEmpty()) display = getToggleState() ? "ON" : "OFF";

        g.setColour(simpleColour(SimpleColourRole::text, this));
        g.setFont(simpleTechnicalFont(defaultTokens().type.selectorMetadata, true));
        g.drawText(label, geometry.label, juce::Justification::centredLeft, false);
        g.setFont(simpleTechnicalFont(defaultTokens().type.functional, true));
        g.drawText(display, geometry.value, juce::Justification::centred, false);
    }

private:
    juce::String label;
};
}
namespace
{
class InlineRouteButton final : public juce::TextButton
{
public:
    InlineRouteButton() : juce::TextButton("+") {}

    void paintButton(juce::Graphics& g, bool highlighted, bool down) override
    {
        auto colour = simpleColour(SimpleColourRole::text, this);
        if (!isEnabled()) colour = colour.withMultipliedAlpha(0.42f);
        else if (down) colour = simpleColour(SimpleColourRole::accent, this);
        else if (highlighted) colour = colour.brighter(0.18f);
        g.setColour(colour);
        g.setFont(simpleTechnicalFont(defaultTokens().type.functional, true));
        g.drawText("+", getLocalBounds(), juce::Justification::centred, false);
    }
};

bool isRotaryPresentation(ControlPresentation presentation) noexcept
{
    return presentation == ControlPresentation::macro
           || presentation == ControlPresentation::contextualRotary;
}

struct GlobalRailGeometry
{
    juce::Rectangle<int> label;
    juce::Rectangle<int> rail;
    juce::Rectangle<int> value;
    juce::Rectangle<int> trailing;
};

GlobalRailGeometry calculateGlobalRailGeometry(juce::Rectangle<int> bounds,
                                               bool hasTrailingControl) noexcept
{
    constexpr int labelWidth = 41;
    constexpr int itemGap = 6;
    constexpr int valueWidth = 48;
    constexpr int trailingWidth = 54;

    const auto trailingX = hasTrailingControl
        ? bounds.getRight() - trailingWidth : bounds.getRight();
    const auto valueX = trailingX - (hasTrailingControl ? itemGap : 0) - valueWidth;
    const auto railX = bounds.getX() + labelWidth + itemGap;
    const auto railRight = valueX - itemGap;

    return {
        { bounds.getX(), bounds.getY(), labelWidth, bounds.getHeight() },
        { railX, bounds.getCentreY() - 15, juce::jmax(1, railRight - railX), 30 },
        { valueX, bounds.getCentreY() - 10, valueWidth, 20 },
        hasTrailingControl
            ? juce::Rectangle<int>{ trailingX, bounds.getCentreY() - 15, trailingWidth, 30 }
            : juce::Rectangle<int>{}
    };
}

class PolicySlider final : public juce::Slider
{
public:
    using juce::Slider::Slider;
    std::function<double(double)> constrain;

    double snapValue(double attemptedValue, DragMode dragMode) override
    {
        const auto regular = juce::Slider::snapValue(attemptedValue, dragMode);
        return constrain ? constrain(regular) : regular;
    }

    void mouseWheelMove(const juce::MouseEvent& event,
                        const juce::MouseWheelDetails& wheel) override
    {
        if (auto* viewport = findParentComponentOfClass<juce::Viewport>())
        {
            viewport->mouseWheelMove(event.getEventRelativeTo(viewport), wheel);
            return;
        }

        // Rotary controls outside a viewport leave the wheel inert so navigation
        // can never edit a parameter accidentally.
    }
};

juce::Range<int> editableTokenRange(const juce::String& text)
{
    const auto isDigit = [](juce::juce_wchar character)
    {
        return character >= '0' && character <= '9';
    };
    int start = -1;
    for (int index = 0; index < text.length(); ++index)
    {
        const auto character = text[index];
        const bool signedNumber = (character == '-' || character == '+')
                                  && index + 1 < text.length()
                                  && (isDigit(text[index + 1]) || text[index + 1] == '.' || text[index + 1] == ',');
        const bool fractionalNumber = (character == '.' || character == ',')
                                      && index + 1 < text.length() && isDigit(text[index + 1]);
        if (isDigit(character) || signedNumber || fractionalNumber)
        {
            start = index;
            break;
        }
    }
    if (start < 0)
    {
        const int tokenEnd = juce::jmax(0, text.indexOfChar(' '));
        return { 0, tokenEnd > 0 ? tokenEnd : text.length() };
    }

    int end = start;
    if (text[end] == '-' || text[end] == '+') ++end;
    bool hasSeparator = false;
    while (end < text.length())
    {
        const auto character = text[end];
        if (isDigit(character))
        {
            ++end;
            continue;
        }
        if (!hasSeparator && (character == '.' || character == ','))
        {
            hasSeparator = true;
            ++end;
            continue;
        }
        break;
    }
    return { start, end };
}

bool containsNumericToken(const juce::String& text)
{
    for (const auto character : text)
        if (character >= '0' && character <= '9') return true;
    return false;
}

int measuredTextWidth(const juce::Font& font, const juce::String& text)
{
    juce::GlyphArrangement glyphs;
    glyphs.addLineOfText(font, text, 0.0f, 0.0f);
    return static_cast<int>(std::ceil(
        glyphs.getBoundingBox(0, -1, true).getWidth()));
}
}

SimpleDescriptorControl::SimpleDescriptorControl(const SimpleControlSpec& source,
                                                   SimpleJuceBackend& backendToUse,
                                                   ControlPresentation mode,
                                                   SimpleControlCallbacks routes)
    : spec(source), backend(backendToUse), presentation(mode), callbacks(std::move(routes))
{
    rotaryDiameter = defaultTokens().layout.macroDiameter;
    setComponentID(spec.controlId);
    setTitle(spec.label);
    setWantsKeyboardFocus(true);
    addMouseListener(this, true);
    boundParameterId = resolveAllowedControlParameter(
        spec, backend.resolveControlParameter(spec.controlId, spec.parameterId));
    parameter = boundParameterId.empty() ? nullptr : backend.parameters().getParameter(boundParameterId);

    if (spec.role == ControlRole::action)
    {
        commandButton = std::make_unique<juce::TextButton>(spec.label);
        commandButton->setWantsKeyboardFocus(false);
        commandButton->onClick = [this]
        {
            if (!spec.contextualActionId.empty()) invokeContextualAction();
            else openDetail();
        };
        addAndMakeVisible(*commandButton);
        updateTooltips();
        return;
    }

    name.setText(backend.resolveControlLabel(spec.controlId, spec.label, boundParameterId),
                 juce::dontSendNotification);
    name.setComponentID(juce::String(spec.controlId) + "-label");
    name.setWantsKeyboardFocus(false);
    name.setBorderSize({});
    name.setFont(simpleTechnicalFont(defaultTokens().type.functional, true));
    name.setJustificationType(isRotaryPresentation(presentation) ? juce::Justification::centred
                                                                  : juce::Justification::centredLeft);
    addAndMakeVisible(name);

    if (presentation == ControlPresentation::macro && callbacks.setMacroName)
    {
        name.setColour(juce::Label::outlineColourId, juce::Colours::transparentBlack);
        name.setEditable(false, true, false);
        // setEditable may promote the Label to a focus target. Only its
        // transient native TextEditor may receive focus during this edit.
        name.setWantsKeyboardFocus(false);
        name.setMouseClickGrabsKeyboardFocus(true);
        name.setInterceptsMouseClicks(true, true);
        name.setTooltip("Double-click to rename this Macro");
        name.onEditorShow = [this]
        {
            macroNameEdit.begin(name.getText());
            if (auto* editor = name.getCurrentTextEditor())
            {
                configureStableInlineEditor(name, *editor);
                editor->setInputRestrictions(32, {});
                editor->onTextChange = [this, editor]
                {
                    macroNameEdit.update(editor->getText());
                };
                editor->onReturnKey = [this] { commitMacroNameEdit(); };
                editor->onEscapeKey = [this] { cancelMacroNameEdit(); };
                editor->onFocusLost = [this] { commitMacroNameEdit(); };
            }
        };
        name.onTextChange = [this]
        {
            macroNameEdit.update(name.getText());
        };
        name.onEditorHide = [this]
        {
            if (macroNameEdit.isActive()) commitMacroNameEdit();
        };
        if (callbacks.openPrompt)
        {
            action = std::make_unique<InlineRouteButton>();
            action->setTooltip("Edit modulation routes for this Macro");
            action->onClick = [this] { callbacks.openPrompt("macro-routes"); };
            addAndMakeVisible(*action);
        }
    }

    // JUCE TextEditor reserves two pixels at the right edge for its caret.
    // Give the resting Label the same text area so edit mode cannot shift the glyphs.
    value.setBorderSize({ 0, 0, 0, 2 });
    value.setComponentID(juce::String(spec.controlId) + "-value");
    value.setColour(juce::Label::outlineWhenEditingColourId, juce::Colours::transparentBlack);
    value.setFont(simpleTechnicalFont(isRotaryPresentation(presentation)
                                          ? defaultTokens().type.macroValue
                                          : defaultTokens().type.functional));
    value.setJustificationType(isRotaryPresentation(presentation) ? juce::Justification::centred
                                                                   : juce::Justification::centredRight);

    if (spec.role == ControlRole::meter)
    {
        addAndMakeVisible(value);
        updateTooltips();
        refresh();
        return;
    }

    if (spec.role == ControlRole::filterBand)
    {
        toggle = std::make_unique<juce::ToggleButton>("HP");
        secondaryToggle = std::make_unique<juce::ToggleButton>("LP");
        toggle->setWantsKeyboardFocus(false);
        secondaryToggle->setWantsKeyboardFocus(false);
        toggle->setTooltip("Enable high-pass filter");
        secondaryToggle->setTooltip("Enable low-pass filter");
        addAndMakeVisible(*toggle);
        addAndMakeVisible(*secondaryToggle);
        if (parameter != nullptr)
            buttonAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
                backend.parameters(), boundParameterId, *toggle);
        if (!spec.secondaryParameterId.empty())
            secondaryButtonAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
                backend.parameters(), spec.secondaryParameterId, *secondaryToggle);
        createRouteButton();
        updateTooltips();
        return;
    }

    if (spec.role == ControlRole::toggle)
    {
        toggle = presentation == ControlPresentation::compact && !spec.promptId.empty()
            ? std::unique_ptr<juce::ToggleButton>(new CompactValueToggle(spec.label))
            : std::make_unique<juce::ToggleButton>(spec.label);
        toggle->setWantsKeyboardFocus(false);
        toggle->setTooltip(spec.tooltip);
        addAndMakeVisible(*toggle);
        name.setVisible(false);
        configureToggleBinding();
        createRouteButton();
        updateTooltips();
        refresh();
        return;
    }

    if (spec.role == ControlRole::choice
        && spec.choicePresentation == ChoicePresentation::segmented)
    {
        if (spec.compositePair.has_value())
        {
            compositeFirstParameter = backend.parameters().getParameter(
                spec.compositePair->firstParameterId);
            compositeSecondParameter = backend.parameters().getParameter(
                spec.compositePair->secondParameterId);
        }
        for (std::size_t index = 0; index < spec.choiceLabels.size(); ++index)
        {
            auto button = std::make_unique<juce::TextButton>(spec.choiceLabels[index]);
            button->setWantsKeyboardFocus(false);
            button->setComponentID(spec.controlId + "-segment-" + std::to_string(index));
            button->setTooltip(spec.tooltip);
            button->onClick = [this, index]
            {
                if (usesContextualChoices())
                {
                    writeChoiceSelection(static_cast<int>(index));
                }
                else if (spec.compositePair.has_value())
                {
                    writeCompositePairChoice(static_cast<int>(index));
                }
                else if (parameter != nullptr)
                {
                    const auto rawValue = choiceRawValueForDisplayIndex(spec, static_cast<int>(index));
                    parameter->beginChangeGesture();
                    parameter->setValueNotifyingHost(
                        parameter->convertTo0to1(static_cast<float>(rawValue)));
                    parameter->endChangeGesture();
                }
                else if (spec.domain == StateDomain::musicalState)
                {
                    writeMusicalState(choiceRawValueForDisplayIndex(spec, static_cast<int>(index)));
                }
                refresh();
            };
            addAndMakeVisible(*button);
            segmentButtons.push_back(std::move(button));
        }
        updateTooltips();
        refresh();
        return;
    }

    if (spec.role == ControlRole::choice
        && spec.choicePresentation == ChoicePresentation::menu)
    {
        choiceMenuButton = std::make_unique<juce::TextButton>();
        choiceMenuButton->setComponentID(juce::String(spec.controlId) + "-menu");
        choiceMenuButton->setWantsKeyboardFocus(false);
        choiceMenuButton->setTitle("Choose " + juce::String(spec.label).toLowerCase());
        choiceMenuButton->setTooltip(spec.tooltip);
        choiceMenuButton->onClick = [this] { showChoiceMenu(); };
        addAndMakeVisible(*choiceMenuButton);
        updateTooltips();
        refresh();
        return;
    }

    slider = std::make_unique<PolicySlider>(isRotaryPresentation(presentation)
                                               ? juce::Slider::RotaryHorizontalVerticalDrag
                                               : juce::Slider::LinearHorizontal,
                                           juce::Slider::NoTextBox);
    slider->setComponentID(juce::String(spec.controlId) + "-slider");
    // The descriptor owns keyboard interaction and the visible label, while
    // the native slider remains exposed for assistive RangeValue clients and
    // DAW/UI automation.  Give that child an explicit semantic name instead
    // of leaving an unnamed focusable node in the accessibility tree.
    slider->setTitle(juce::String(spec.label) + " value");
    slider->setDescription(spec.tooltip);
    slider->setWantsKeyboardFocus(false);
    static_cast<PolicySlider*>(slider.get())->constrain = [this](double attempted)
    {
        if (const auto policy = backend.controlValuePolicy(spec.controlId, boundParameterId))
            return constrainControlValue(*policy, attempted);
        return attempted;
    };
    slider->setRotaryParameters(juce::MathConstants<float>::pi * 1.25f,
                                juce::MathConstants<float>::pi * 2.75f, true);
    slider->setScrollWheelEnabled(false);
    slider->setTooltip(spec.tooltip);
    updateValuePolicy();
    if (parameter != nullptr && !hasChoiceValueRemap(spec) && !usesContextualChoices())
    {
        sliderAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
            backend.parameters(), boundParameterId, *slider);
    }
    slider->onDragStart = [this]
    {
        userIsInteracting = true;
        if (parameter != nullptr && hasChoiceValueRemap(spec) && !usesContextualChoices())
            parameter->beginChangeGesture();
        updateValue();
    };
    slider->onDragEnd = [this]
    {
        if (parameter != nullptr && hasChoiceValueRemap(spec) && !usesContextualChoices())
            parameter->endChangeGesture();
        userIsInteracting = false;
        refresh();
    };
    slider->onValueChange = [this]
    {
        if (!updatingValue && usesContextualChoices())
        {
            writeChoiceSelection(static_cast<int>(std::lround(slider->getValue())));
        }
        else if (!updatingValue && hasChoiceValueRemap(spec))
        {
            const auto rawValue = choiceRawValueForDisplayIndex(
                spec, static_cast<int>(std::lround(slider->getValue())));
            if (parameter != nullptr)
            {
                const bool atomicGesture = !userIsInteracting;
                if (atomicGesture) parameter->beginChangeGesture();
                parameter->setValueNotifyingHost(parameter->convertTo0to1(static_cast<float>(rawValue)));
                if (atomicGesture) parameter->endChangeGesture();
            }
            else if (spec.domain == StateDomain::musicalState)
            {
                writeMusicalState(rawValue);
            }
        }
        else if (parameter == nullptr && spec.domain == StateDomain::musicalState && !updatingValue)
        {
            writeMusicalState(slider->getValue());
        }
        updateValue();
    };
    addAndMakeVisible(*slider);

    if (spec.inlineToggle.has_value())
    {
        const auto& inlineSpec = *spec.inlineToggle;
        inlineToggle = std::make_unique<juce::ToggleButton>(inlineSpec.label);
        inlineToggle->setWantsKeyboardFocus(false);
        inlineToggle->setComponentID(spec.controlId + "-inline-toggle");
        inlineToggle->setTitle(inlineSpec.label);
        inlineToggle->setTooltip(inlineSpec.tooltip);
        addAndMakeVisible(*inlineToggle);
        if (inlineSpec.domain == StateDomain::musicalParameter)
        {
            inlineToggleAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
                backend.parameters(), inlineSpec.parameterId, *inlineToggle);
        }
        else if (inlineSpec.domain == StateDomain::musicalState)
        {
            inlineToggle->onClick = [this]
            {
                writeInlineToggleMusicalState(inlineToggle->getToggleState());
            };
        }
    }
    if (spec.inlineChoice.has_value())
    {
        const auto& inlineSpec = *spec.inlineChoice;
        if (inlineSpec.domain == StateDomain::musicalParameter)
            inlineChoiceParameter = backend.parameters().getParameter(inlineSpec.parameterId);
        for (std::size_t index = 0; index < inlineSpec.labels.size(); ++index)
        {
            auto button = std::make_unique<juce::TextButton>(inlineSpec.labels[index]);
            button->setWantsKeyboardFocus(false);
            button->setComponentID(spec.controlId + "-inline-choice-" + std::to_string(index));
            button->setTooltip(inlineSpec.tooltip);
            button->onClick = [this, index]
            {
                const int denominator = juce::jmax(1, static_cast<int>(inlineChoiceButtons.size()) - 1);
                if (inlineChoiceParameter != nullptr)
                {
                    inlineChoiceParameter->beginChangeGesture();
                    inlineChoiceParameter->setValueNotifyingHost(
                        static_cast<float>(index) / static_cast<float>(denominator));
                    inlineChoiceParameter->endChangeGesture();
                }
                else if (spec.inlineChoice.has_value()
                         && spec.inlineChoice->domain == StateDomain::musicalState)
                {
                    writeInlineChoiceMusicalState(static_cast<int>(index));
                }
                refresh();
            };
            addAndMakeVisible(*button);
            inlineChoiceButtons.push_back(std::move(button));
        }
    }

    value.setEditable(spec.role != ControlRole::choice, true, false);
    value.setWantsKeyboardFocus(false);
    if (spec.role != ControlRole::choice)
        value.setTooltip("Click to enter exact value");
    value.onEditorShow = [this]
    {
        valueEdit.begin(value.getText());
        if (auto* editor = value.getCurrentTextEditor())
        {
            configureStableInlineEditor(value, *editor);
            // Track the editor itself. Label::onTextChange is not guaranteed
            // to observe the final editor contents before onEditorHide.
            editor->onTextChange = [this, editor]
            {
                valueEdit.update(editor->getText());
            };
            if (dynamic_cast<juce::AudioParameterChoice*>(parameter) != nullptr)
                editor->selectAll();
            else
                editor->setHighlightedRegion(editableTokenRange(editor->getText()));
            editor->onReturnKey = [this] { commitValueEdit(); };
            editor->onEscapeKey = [this] { cancelValueEdit(); };
            editor->onFocusLost = [this] { commitValueEdit(); };
        }
        repaintFocusIndicator();
    };
    value.onEditorHide = [this]
    {
        repaintFocusIndicator();
        // JUCE calls onEditorHide before it commits the outgoing TextEditor text.
        // Confirming here would therefore write the previous display value.
        // The following Label text callback performs the synchronous commit
        // after JUCE has copied the final editor contents.
        if (!valueEdit.isActive()) refresh();
        // Label can still report isBeingEdited() while its hide callbacks and
        // final text notification are being dispatched. Re-evaluate contextual
        // parameter alternatives once JUCE has fully retired the editor so a
        // mode change made during exact entry becomes visible immediately.
        juce::Component::SafePointer<SimpleDescriptorControl> safeThis(this);
        juce::MessageManager::callAsync([safeThis]
        {
            if (safeThis == nullptr) return;
            if (safeThis->valueEdit.isActive())
                safeThis->commitValueEdit();
            else
                safeThis->refresh();
        });
    };
    value.onTextChange = [this]
    {
        valueEdit.update(value.getText());
        if (valueEdit.isActive() && !value.isBeingEdited())
            commitValueEdit();
    };
    addAndMakeVisible(value);
    createRouteButton();
    updateTooltips();
    refresh();
}

juce::String SimpleDescriptorControl::displayValue() const
{
    for (const auto& button : segmentButtons)
        if (button->getToggleState()) return button->getButtonText();
    if (choiceMenuButton != nullptr)
    {
        const auto selected = selectedChoiceIndex();
        if (selected >= 0 && selected < static_cast<int>(spec.choiceLabels.size()))
            return spec.choiceLabels[static_cast<std::size_t>(selected)];
    }
    return value.getText();
}

void SimpleDescriptorControl::setMacroDiameter(int diameter)
{
    setRotaryDiameter(diameter);
}

void SimpleDescriptorControl::setRotaryDiameter(int diameter)
{
    // Compact controls are self-contained chips/actions. Row dividers belong
    // to actual parameter rows, never to a compact toggle such as band ON.
    if (!isRotaryPresentation(presentation)
        && presentation != ControlPresentation::compact)
    {
        jassertfalse;
        return;
    }
    rotaryDiameter = juce::jmax(defaultTokens().interaction.minimumHitTarget, diameter);
    resized();
    repaint();
}

void SimpleDescriptorControl::setRotaryTextOnRight(bool enabled)
{
    rotaryTextOnRight = enabled;
    // A side-caption rotary is deliberately used in narrow, horizontal docks.
    // Fit the complete label/value before resorting to an ellipsis; this keeps
    // units and short semantic names readable at the 760 px editor minimum.
    name.setMinimumHorizontalScale(enabled ? 0.82f : 0.82f);
    value.setMinimumHorizontalScale(enabled ? 0.82f : 0.82f);
    name.setJustificationType(enabled ? juce::Justification::centredLeft
                                      : juce::Justification::centred);
    value.setJustificationType(enabled ? juce::Justification::centredLeft
                                       : juce::Justification::centred);
    resized();
    repaint();
}

int SimpleDescriptorControl::preferredRotarySideCaptionWidth() const
{
    if (!isRotaryPresentation(presentation) || !rotaryTextOnRight)
        return getWidth();

    auto widestText = juce::jmax(measuredTextWidth(name.getFont(), name.getText()),
                                 measuredTextWidth(value.getFont(), value.getText()));
    if (parameter != nullptr)
    {
        // Sample the complete normalised range so the footprint cannot move
        // horizontally while the user edits the parameter.
        for (int step = 0; step <= 16; ++step)
        {
            const auto candidate = parameter->getText(static_cast<float>(step) / 16.0f, 64);
            widestText = juce::jmax(widestText,
                                    measuredTextWidth(value.getFont(), candidate));
        }
    }
    for (const auto& choice : spec.choiceLabels)
        widestText = juce::jmax(widestText,
                                measuredTextWidth(value.getFont(), juce::String(choice)));

    constexpr int knobX = 2;
    constexpr int captionGap = 9;
    constexpr int rightInset = 2;
    const auto captionWidth = juce::jlimit(42, 108, widestText + 4);
    return knobX + rotaryDiameter + captionGap + captionWidth + rightInset;
}

void SimpleDescriptorControl::setRowDividerVisible(bool visible)
{
    if (rowDividerVisible == visible) return;
    rowDividerVisible = visible;
    repaint();
}

void SimpleDescriptorControl::setSemanticAvailable(bool available)
{
    if (semanticAvailable == available) return;
    semanticAvailable = available;
    setWantsKeyboardFocus(available);
    setAlpha(available ? 1.0f : 0.42f);
    if (slider != nullptr) slider->setEnabled(available);
    if (toggle != nullptr) toggle->setEnabled(available);
    if (secondaryToggle != nullptr) secondaryToggle->setEnabled(available);
    if (inlineToggle != nullptr) inlineToggle->setEnabled(available);
    for (auto& button : inlineChoiceButtons) button->setEnabled(available);
    for (auto& button : segmentButtons) button->setEnabled(available);
    if (action != nullptr) action->setEnabled(available);
    if (commandButton != nullptr) commandButton->setEnabled(available);
    updateTooltips();
    repaint();
}

void SimpleDescriptorControl::setPresentation(ControlPresentation nextPresentation)
{
    if (presentation == nextPresentation) return;
    if (isRotaryPresentation(presentation) || isRotaryPresentation(nextPresentation))
    {
        // Rotary and linear JUCE slider styles are fixed at construction. Refuse
        // a release-build transition that would leave presentation and input
        // geometry inconsistent.
        jassertfalse;
        return;
    }
    presentation = nextPresentation;
    resized();
    repaint();
}

void SimpleDescriptorControl::createRouteButton()
{
    if (spec.inspectorId.empty() && spec.promptId.empty()) return;
    action = std::make_unique<InlineRouteButton>();
    action->setWantsKeyboardFocus(false);
    action->setComponentID(juce::String(spec.controlId) + "-route");
    action->setTitle("Open " + juce::String(spec.label).toLowerCase() + " options");
    action->setAlwaysOnTop(true);
    action->setTooltip("Open " + juce::String(spec.label).toLowerCase() + " options");
    action->onClick = [this] { openDetail(); };
    addAndMakeVisible(*action);
}

void SimpleDescriptorControl::openDetail()
{
    if (!spec.inspectorId.empty() && callbacks.openInspector) callbacks.openInspector(spec.inspectorId);
    else if (!spec.promptId.empty() && callbacks.openPrompt) callbacks.openPrompt(spec.promptId);
}

void SimpleDescriptorControl::invokeContextualAction()
{
    if (!spec.contextualActionId.empty() && callbacks.invokeContextualAction)
        callbacks.invokeContextualAction(spec.contextualActionId);
}

void SimpleDescriptorControl::mouseDown(const juce::MouseEvent& event)
{
    clearKeyboardFocusVisible(*this);
    if (isEnabled() && semanticAvailable && !event.mods.isPopupMenu()) grabKeyboardFocus();
}

void SimpleDescriptorControl::mouseUp(const juce::MouseEvent& event)
{
    if (!event.mods.isPopupMenu()) return;
    if (!spec.contextualActionId.empty()) invokeContextualAction();
    else if (!spec.inspectorId.empty() || !spec.promptId.empty()) openDetail();
}

bool SimpleDescriptorControl::keyPressed(const juce::KeyPress& key)
{
    if (!isEnabled() || !semanticAvailable) return false;
    noteKeyboardInteraction(*this);

    if (key == juce::KeyPress::returnKey)
    {
        if (choiceMenuButton != nullptr) { showChoiceMenu(); return true; }
        if (slider != nullptr && spec.role != ControlRole::choice)
        {
            value.showEditor();
            return true;
        }
        if (commandButton != nullptr) { if (commandButton->onClick) commandButton->onClick(); return true; }
        if (toggle != nullptr)
        {
            toggle->setToggleState(!toggle->getToggleState(), juce::sendNotificationSync);
            return true;
        }
        return adjustFromKeyboard(juce::KeyPress(juce::KeyPress::rightKey));
    }

    if (key == juce::KeyPress::spaceKey)
    {
        if (choiceMenuButton != nullptr) { showChoiceMenu(); return true; }
        if (commandButton != nullptr) { if (commandButton->onClick) commandButton->onClick(); return true; }
        if (toggle != nullptr)
        {
            toggle->setToggleState(!toggle->getToggleState(), juce::sendNotificationSync);
            return true;
        }
        return adjustFromKeyboard(juce::KeyPress(juce::KeyPress::rightKey));
    }

    if (key == juce::KeyPress::homeKey && slider != nullptr)
    {
        const auto target = slider->getMinimum();
        if (parameter != nullptr) parameter->beginChangeGesture();
        {
            const juce::ScopedValueSetter<bool> interaction(userIsInteracting, true);
            slider->setValue(target, juce::sendNotificationSync);
        }
        if (parameter != nullptr) parameter->endChangeGesture();
        refresh();
        return true;
    }
    if (key == juce::KeyPress::endKey && slider != nullptr)
    {
        const auto target = slider->getMaximum();
        if (parameter != nullptr) parameter->beginChangeGesture();
        {
            const juce::ScopedValueSetter<bool> interaction(userIsInteracting, true);
            slider->setValue(target, juce::sendNotificationSync);
        }
        if (parameter != nullptr) parameter->endChangeGesture();
        refresh();
        return true;
    }

    return adjustFromKeyboard(key);
}

bool SimpleDescriptorControl::adjustFromKeyboard(const juce::KeyPress& key)
{
    const bool increase = key.getKeyCode() == juce::KeyPress::rightKey
                          || key.getKeyCode() == juce::KeyPress::upKey;
    const bool decrease = key.getKeyCode() == juce::KeyPress::leftKey
                          || key.getKeyCode() == juce::KeyPress::downKey;
    if (!increase && !decrease) return false;

    if (choiceMenuButton != nullptr)
    {
        const auto selected = selectedChoiceIndex();
        writeChoiceSelection(juce::jlimit(0, static_cast<int>(spec.choiceLabels.size()) - 1,
                                          selected + (increase ? 1 : -1)));
        return true;
    }

    if (!segmentButtons.empty())
    {
        int selected = 0;
        for (std::size_t index = 0; index < segmentButtons.size(); ++index)
            if (segmentButtons[index]->getToggleState()) selected = static_cast<int>(index);
        selected = juce::jlimit(0, static_cast<int>(segmentButtons.size()) - 1,
                                selected + (increase ? 1 : -1));
        auto& selectedButton = *segmentButtons[static_cast<std::size_t>(selected)];
        if (selectedButton.onClick) selectedButton.onClick();
        return true;
    }

    if (slider == nullptr) return false;
    const auto direction = increase ? 1.0 : -1.0;
    double target = slider->getValue();
    if (slider->getInterval() > 0.0)
    {
        target += direction * slider->getInterval();
    }
    else
    {
        const auto fine = key.getModifiers().isShiftDown();
        const auto proportion = slider->valueToProportionOfLength(slider->getValue());
        target = slider->proportionOfLengthToValue(
            juce::jlimit(0.0, 1.0, proportion + direction * (fine ? 0.001 : 0.01)));
    }

    if (parameter != nullptr) parameter->beginChangeGesture();
    {
        const juce::ScopedValueSetter<bool> interaction(userIsInteracting, true);
        slider->setValue(target, juce::sendNotificationSync);
    }
    if (parameter != nullptr) parameter->endChangeGesture();
    refresh();
    return true;
}

void SimpleDescriptorControl::enablementChanged() { updateTooltips(); }

void SimpleDescriptorControl::updateTooltips()
{
    auto text = juce::String(spec.tooltip).trim();
    if (text.isEmpty()) text = spec.label;
    if ((!isEnabled() || !semanticAvailable) && !spec.unavailableReason.empty())
        text += ". " + juce::String(spec.unavailableReason);
    if (!spec.contextualActionId.empty())
        text += ". Right-click for alternate action";
    auto accessibleText = text;
    if (spec.compositePair.has_value()
        && compositeFirstParameter != nullptr && compositeSecondParameter != nullptr)
    {
        const auto& pair = *spec.compositePair;
        const auto firstValue = compositeFirstParameter->convertFrom0to1(
            compositeFirstParameter->getValue());
        const auto secondValue = compositeSecondParameter->convertFrom0to1(
            compositeSecondParameter->getValue());
        const auto state = compositePairState();
        if (state == CompositePairState::firstChoice)
            accessibleText += ". Current state " + juce::String(spec.choiceLabels[0]);
        else if (state == CompositePairState::secondChoice)
            accessibleText += ". Current state " + juce::String(spec.choiceLabels[1]);
        else if (state == CompositePairState::mixed)
            accessibleText += ". Current state " + juce::String(pair.mixedLabel)
                              + ": " + juce::String(pair.firstLabel) + " "
                              + (firstValue >= 0.5f ? "ON" : "OFF") + ", "
                              + juce::String(pair.secondLabel) + " "
                              + (secondValue >= 0.5f ? "ON" : "OFF");
    }
    if (!spec.compositePair.has_value() && value.isVisible() && value.getText().isNotEmpty())
        accessibleText += ". Current value " + value.getText();
    if (choiceMenuButton != nullptr)
    {
        const auto selected = selectedChoiceIndex();
        if (selected >= 0 && selected < static_cast<int>(spec.choiceLabels.size()))
            accessibleText += ". Current value "
                              + juce::String(spec.choiceLabels[static_cast<std::size_t>(selected)]);
    }
    if (getDescription() != accessibleText) setDescription(accessibleText);
    if (slider != nullptr) slider->setTooltip(text);
    if (toggle != nullptr) toggle->setTooltip(text);
    if (secondaryToggle != nullptr) secondaryToggle->setTooltip(text);
    if (inlineToggle != nullptr && spec.inlineToggle.has_value())
    {
        auto inlineText = juce::String(spec.inlineToggle->tooltip).trim();
        if (inlineText.isEmpty()) inlineText = spec.inlineToggle->label;
        inlineToggle->setTooltip(inlineText);
    }
    if (spec.inlineChoice.has_value())
    {
        auto inlineText = juce::String(spec.inlineChoice->tooltip).trim();
        if (inlineText.isEmpty()) inlineText = spec.label;
        for (auto& button : inlineChoiceButtons) button->setTooltip(inlineText);
    }
    if (commandButton != nullptr) commandButton->setTooltip(text);
    if (choiceMenuButton != nullptr) choiceMenuButton->setTooltip(accessibleText);
    value.setTooltip(accessibleText);
    for (auto& button : segmentButtons) button->setTooltip(accessibleText);
}

void SimpleDescriptorControl::focusGained(FocusChangeType cause)
{
    noteFocusCause(*this, cause);
    repaintFocusIndicator();
    if (callbacks.revealFocusedControl) callbacks.revealFocusedControl(*this);
}
void SimpleDescriptorControl::focusLost(FocusChangeType)
{
    clearKeyboardFocusVisible(*this);
    repaintFocusIndicator();
}
void SimpleDescriptorControl::focusOfChildComponentChanged(FocusChangeType cause)
{
    noteFocusCause(*this, cause);
    repaintFocusIndicator();
    if (hasKeyboardFocus(true) && callbacks.revealFocusedControl)
        callbacks.revealFocusedControl(*this);
}

void SimpleDescriptorControl::repaintFocusIndicator()
{
    repaint();
}

bool SimpleDescriptorControl::usesRowDivider() const noexcept
{
    return rowDividerVisible && !isRotaryPresentation(presentation)
        && presentation != ControlPresentation::compact;
}

void SimpleDescriptorControl::paint(juce::Graphics& g)
{
    // Compact controls are self-contained chips/actions. Row dividers belong
    // to parameter rows, never to a compact toggle such as band ON.
    if (usesRowDivider())
    {
        g.setColour(simpleColour(SimpleColourRole::divider, this));
        g.drawLine(0.0f, static_cast<float>(getHeight() - 1), static_cast<float>(getWidth()),
                   static_cast<float>(getHeight() - 1), 1.0f);
    }

    // A compact task with a route action (for example MIDI +) is one grouped
    // control.  The shell belongs to that compound task, never to standalone
    // toggles such as ON.
    if (presentation == ControlPresentation::compact
        && toggle != nullptr && action != nullptr)
    {
        g.setColour(simpleColour(SimpleColourRole::divider, this));
        g.drawRect(getLocalBounds().toFloat().reduced(0.5f), 1.0f);
    }

    if ((slider != nullptr && !isRotaryPresentation(presentation))
        || spec.role == ControlRole::meter)
    {
        const auto rail = meterRailBounds();
        const auto railY = rail.getCentreY();
        g.setColour(simpleColour(SimpleColourRole::divider, this));
        g.fillRect(rail.getX(), railY - 1, rail.getWidth(), 2);
        if (spec.meterSource != MeterSource::none)
        {
            const auto level = juce::jlimit(0.0f, 1.0f, displayedMeter);
            g.setColour(simpleColour(SimpleColourRole::meterSignal, this));
            g.fillRect(rail.getX(), railY - 2,
                       static_cast<int>(std::lround(rail.getWidth() * level)), 4);
            if (heldMeter > 0.0f)
            {
                const auto holdX = rail.getX() + static_cast<int>(
                    std::lround(rail.getWidth() * juce::jlimit(0.0f, 1.0f, heldMeter)));
                g.setColour(simpleColour(clipHoldFrames > 0 ? SimpleColourRole::error
                                                           : SimpleColourRole::meterPeak, this));
                g.fillRect(juce::jlimit(rail.getX(), rail.getRight() - 1, holdX),
                           railY - 4, 1, 8);
            }
        }
    }

    // The modulation span belongs behind the native thumb. The base value
    // therefore remains the primary editable state while the filled rail
    // communicates the live aggregate displacement.
    if (modulationAssigned && slider != nullptr
        && !isRotaryPresentation(presentation))
        paintLinearModulationFeedback(g);

    if (shouldPaintKeyboardFocus(*this))
    {
        g.setColour(simpleColour(SimpleColourRole::focus, this));
        const auto thickness = static_cast<float>(defaultTokens().interaction.focusRingWidth);
        if (isRotaryPresentation(presentation) && slider != nullptr)
        {
            if (action == nullptr || !action->hasKeyboardFocus(false))
                g.drawEllipse(slider->getBounds().toFloat().reduced(2.0f), thickness);
        }
        else if (presentation == ControlPresentation::compact)
        {
            const auto focus = getLocalBounds().toFloat().reduced(2.0f);
            g.drawLine(focus.getX(), focus.getY(), focus.getRight(), focus.getY(), thickness);
            g.drawLine(focus.getX(), focus.getBottom() - 1.0f,
                       focus.getRight(), focus.getBottom() - 1.0f, thickness);
        }
        else if (segmentButtons.empty() && presentation != ControlPresentation::panel)
        {
            // Shared row/detail focus contract: two complete horizontal
            // keylines, inset two pixels from the component edges. Layouts
            // provide the surrounding air; products do not alter this geometry.
            paintHorizontalFocusKeylines(g, getLocalBounds().toFloat(),
                                         simpleColour(SimpleColourRole::focus, this),
                                         thickness);
        }
    }

    if (presentation == ControlPresentation::panel && slider != nullptr
        && !spec.railAnchorLabels.empty())
    {
        const auto anchorArea = getLocalBounds().removeFromBottom(17).reduced(2, 0);
        const auto count = static_cast<int>(spec.railAnchorLabels.size());
        g.setFont(simpleTechnicalFont(defaultTokens().type.auxiliary * 0.82f));
        g.setColour(simpleColour(isEnabled() ? SimpleColourRole::secondaryText
                                              : SimpleColourRole::divider, this));
        for (int index = 0; index < count; ++index)
        {
            const auto left = anchorArea.getX()
                + juce::roundToInt(static_cast<float>(anchorArea.getWidth())
                                   * static_cast<float>(index) / static_cast<float>(count));
            const auto right = anchorArea.getX()
                + juce::roundToInt(static_cast<float>(anchorArea.getWidth())
                                   * static_cast<float>(index + 1) / static_cast<float>(count));
            g.drawFittedText(spec.railAnchorLabels[static_cast<std::size_t>(index)],
                             { left, anchorArea.getY(), juce::jmax(1, right - left),
                               anchorArea.getHeight() },
                             juce::Justification::centred, 1, 0.62f);
        }
    }
}

void SimpleDescriptorControl::paintOverChildren(juce::Graphics& g)
{
    if (modulationAssigned && slider != nullptr)
    {
        if (isRotaryPresentation(presentation))
            paintRotaryModulationFeedback(g);
        else
        {
            const auto rail = meterRailBounds().toFloat();
            if (std::abs(modulationEffective - modulationBase) < 1.0e-5f)
            {
                const auto x = rail.getX() + rail.getWidth() * modulationBase;
                g.setColour(simpleColour(SimpleColourRole::accent, this));
                g.fillRect(x - 1.0f, rail.getCentreY() - 7.0f, 2.0f, 14.0f);
            }
        }
    }

    if (presentation == ControlPresentation::row && slider != nullptr
        && spec.railAnchorLabels.size() == 2)
    {
        // Endpoint labels belong to the rail rather than to a new layout row.
        // Draw them after the Slider so they remain legible at either extreme.
        const auto rail = rowSliderBounds().reduced(defaultTokens().layout.linearTrackInset, 0);
        const auto y = juce::jmax(0, getHeight() - 10);
        const auto colour = simpleColour(isEnabled() ? SimpleColourRole::secondaryText
                                                      : SimpleColourRole::divider, this);
        g.setFont(simpleTechnicalFont(defaultTokens().type.auxiliary * 0.78f, true));
        g.setColour(colour);
        const juce::Rectangle<int> left { rail.getX() - 7, y, 14, 9 };
        const juce::Rectangle<int> right { rail.getRight() - 7, y, 14, 9 };
        g.drawFittedText(spec.railAnchorLabels.front(), left,
                         juce::Justification::centred, 1, 0.75f);
        g.drawFittedText(spec.railAnchorLabels.back(), right,
                         juce::Justification::centred, 1, 0.75f);
    }

    if (!shouldPaintKeyboardFocus(*this)) return;

    const auto thickness = static_cast<float>(defaultTokens().interaction.focusRingWidth);
    g.setColour(simpleColour(SimpleColourRole::focus, this));
    if (!segmentButtons.empty())
    {
        auto focusBounds = segmentButtons.front()->getBounds();
        for (std::size_t index = 1; index < segmentButtons.size(); ++index)
            focusBounds = focusBounds.getUnion(segmentButtons[index]->getBounds());
        focusBounds = focusBounds.expanded(3).getIntersection(getLocalBounds().reduced(2));
        g.drawRect(focusBounds.toFloat(), thickness);
        return;
    }
    if (presentation == ControlPresentation::panel && slider != nullptr)
    {
        const auto focusBounds = slider->getBounds().expanded(3)
            .getIntersection(getLocalBounds().reduced(2));
        g.drawRect(focusBounds.toFloat(), thickness);
        return;
    }
    if (isRotaryPresentation(presentation) && action != nullptr
        && action->hasKeyboardFocus(false))
        g.drawRect(action->getBounds().toFloat().reduced(1.0f), thickness);
}

void SimpleDescriptorControl::setModulationFeedback(bool assigned, float baseNormalised,
                                                      float effectiveNormalised)
{
    baseNormalised = juce::jlimit(0.0f, 1.0f, baseNormalised);
    effectiveNormalised = juce::jlimit(0.0f, 1.0f, effectiveNormalised);
    if (modulationAssigned == assigned
        && std::abs(modulationBase - baseNormalised) < 1.0e-5f
        && std::abs(modulationEffective - effectiveNormalised) < 1.0e-5f)
        return;
    modulationAssigned = assigned;
    modulationBase = baseNormalised;
    modulationEffective = effectiveNormalised;
    repaint();
}

int SimpleDescriptorControl::modulationStepCount() const noexcept
{
    if (spec.choiceLabels.size() > 1)
        return static_cast<int>(spec.choiceLabels.size());

    if (parameter != nullptr && parameter->isDiscrete())
    {
        const auto steps = parameter->getNumSteps();
        if (steps > 1 && steps <= 64) return steps;
    }

    if (spec.manualRange.enabled && spec.manualRange.interval > 0.0)
    {
        const auto steps = 1 + juce::roundToInt(
            (spec.manualRange.maximum - spec.manualRange.minimum)
            / spec.manualRange.interval);
        if (steps > 1 && steps <= 64) return steps;
    }
    return 0;
}

void SimpleDescriptorControl::paintLinearModulationFeedback(juce::Graphics& g) const
{
    const auto rail = meterRailBounds().toFloat();
    if (rail.isEmpty()) return;

    const auto accent = simpleColour(SimpleColourRole::accent, this);
    const auto baseX = rail.getX() + rail.getWidth() * modulationBase;
    const auto effectiveX = rail.getX() + rail.getWidth() * modulationEffective;
    const auto delta = std::abs(modulationEffective - modulationBase);
    if (delta < 1.0e-5f) return;

    const auto fillY = rail.getCentreY() - 4.0f;
    constexpr float fillHeight = 8.0f;
    const auto steps = modulationStepCount();
    g.setColour(accent.withAlpha(isEnabled() ? 0.28f : 0.14f));
    if (steps > 1)
    {
        const auto baseIndex = juce::roundToInt(modulationBase * static_cast<float>(steps - 1));
        const auto effectiveIndex = juce::roundToInt(
            modulationEffective * static_cast<float>(steps - 1));
        const auto first = juce::jmin(baseIndex, effectiveIndex);
        const auto last = juce::jmax(baseIndex, effectiveIndex);
        const auto denominator = static_cast<float>(steps - 1);
        for (int index = first; index <= last; ++index)
        {
            const auto centre = rail.getX() + rail.getWidth()
                * static_cast<float>(index) / denominator;
            const auto left = index == 0 ? rail.getX()
                : centre - 0.5f * rail.getWidth() / denominator;
            const auto right = index == steps - 1 ? rail.getRight()
                : centre + 0.5f * rail.getWidth() / denominator;
            const auto cell = juce::Rectangle<float>(left, fillY,
                                                       juce::jmax(1.0f, right - left),
                                                       fillHeight).reduced(1.0f, 0.0f);
            g.fillRect(cell);
        }
    }
    else
    {
        const auto left = juce::jmin(baseX, effectiveX);
        const auto right = juce::jmax(baseX, effectiveX);
        g.fillRect(left, fillY, juce::jmax(1.0f, right - left), fillHeight);
    }

    g.setColour(accent.withAlpha(isEnabled() ? 1.0f : 0.48f));
    g.fillRect(effectiveX - 1.0f, fillY - 1.0f, 2.0f, fillHeight + 2.0f);
}

void SimpleDescriptorControl::paintRotaryModulationFeedback(juce::Graphics& g) const
{
    const auto sliderBounds = slider->getBounds().toFloat();
    const auto radius = 0.5f * juce::jmin(sliderBounds.getWidth(), sliderBounds.getHeight()) - 4.5f;
    if (radius <= 0.0f) return;

    const auto centre = sliderBounds.getCentre();
    constexpr float startAngle = juce::MathConstants<float>::pi * 1.25f;
    constexpr float span = juce::MathConstants<float>::pi * 1.5f;
    const auto baseAngle = startAngle + span * modulationBase;
    const auto effectiveAngle = startAngle + span * modulationEffective;
    const auto accent = simpleColour(SimpleColourRole::accent, this);

    if (std::abs(modulationEffective - modulationBase) >= 1.0e-5f)
    {
        juce::Path range;
        range.addCentredArc(centre.x, centre.y, radius, radius, 0.0f,
                            juce::jmin(baseAngle, effectiveAngle),
                            juce::jmax(baseAngle, effectiveAngle), true);
        g.setColour(accent.withAlpha(isEnabled() ? 0.30f : 0.15f));
        g.strokePath(range, juce::PathStrokeType(5.0f,
                                                 juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::butt));
    }

    const auto radialPoint = [centre, effectiveAngle](float distance)
    {
        return centre + juce::Point<float>(std::sin(effectiveAngle),
                                            -std::cos(effectiveAngle)) * distance;
    };
    g.setColour(accent.withAlpha(isEnabled() ? 1.0f : 0.48f));
    g.drawLine({ radialPoint(radius - 3.5f), radialPoint(radius + 3.5f) }, 2.0f);
}

void SimpleDescriptorControl::resized()
{
    updateResolvedLabel();
    if (commandButton != nullptr) { commandButton->setBounds(getLocalBounds().reduced(0, 4)); return; }

    const bool compact = presentation == ControlPresentation::compact;
    const bool panel = presentation == ControlPresentation::panel;
    const bool rowLike = presentation == ControlPresentation::row
                         || presentation == ControlPresentation::globalRail
                         || presentation == ControlPresentation::detail || compact || panel;
    const int routeWidth = compact ? (action != nullptr ? 34 : 0)
                                   : panel ? (action != nullptr ? 28 : 0)
                                           : (rowLike || action != nullptr ? 28 : 0);
    const int routeX = getWidth() - routeWidth;
    if (toggle != nullptr)
    {
        if (secondaryToggle != nullptr)
        {
            name.setBounds(0, 0, 88, getHeight());
            toggle->setBounds(94, 0, 92, getHeight());
            secondaryToggle->setBounds(192, 0, 92, getHeight());
            if (action != nullptr) action->setBounds(routeX, (getHeight() - 28) / 2, 28, 28);
            return;
        }
        toggle->setBounds(0, 0, compact ? getWidth()
                                       : juce::jmax(80, routeX - 6), getHeight());
        if (action != nullptr)
        {
            const int actionSide = compact ? 34 : 28;
            action->setBounds(routeX, (getHeight() - actionSide) / 2,
                              actionSide, actionSide);
        }
        return;
    }
    if (isRotaryPresentation(presentation))
    {
        const auto diameter = rotaryDiameter;
        if (rotaryTextOnRight)
        {
            const auto knobX = 2;
            const auto knobY = juce::jmax(0, (getHeight() - diameter) / 2);
            slider->setBounds(knobX, knobY, diameter, diameter);
            const auto textX = knobX + diameter + 9;
            const auto textWidth = juce::jmax(0, getWidth() - textX - 2);
            const auto textTop = juce::jmax(0, getHeight() / 2 - 20);
            name.setBounds(textX, textTop, textWidth, 18);
            value.setBounds(textX, textTop + 19, textWidth, 20);
            if (action != nullptr)
                action->setBounds(getWidth() - 24, (getHeight() - 24) / 2, 24, 24);
            return;
        }
        slider->setBounds((getWidth() - diameter) / 2, 0, diameter, diameter);
        name.setBounds(0, diameter + 4, getWidth(), 18);
        value.setBounds(0, diameter + 22, getWidth(), 20);
        if (action != nullptr) action->setBounds(getWidth() - 24, diameter + 1, 24, 24);
        return;
    }

    const int labelWidth = presentation == ControlPresentation::detail ? 100
                         : panel ? 58 : compact ? 62 : 82;
    if (choiceMenuButton != nullptr)
    {
        const auto menuLabelWidth = compact ? juce::jmin(36, getWidth() / 3) : labelWidth;
        name.setBounds(0, 0, menuLabelWidth, getHeight());
        choiceMenuButton->setBounds(menuLabelWidth + 4, 3,
                                    juce::jmax(0, getWidth() - menuLabelWidth - 4),
                                    juce::jmax(24, getHeight() - 6));
        return;
    }
    if (!segmentButtons.empty())
    {
        if (panel)
        {
            name.setBounds(0, 0, getWidth(), 20);
            const auto& layout = defaultTokens().layout;
            const int x = layout.segmentedOuterInset;
            const int available = juce::jmax(0, getWidth() - 2 * x);
            const int gap = layout.segmentedItemGap;
            const int buttonWidth = juce::jmax(0,
                available - gap * (static_cast<int>(segmentButtons.size()) - 1))
                / static_cast<int>(segmentButtons.size());
            const int buttonY = juce::jmax(24, (getHeight() - 28) / 2 + 6);
            int buttonX = x;
            for (auto& button : segmentButtons)
            {
                button->setBounds(buttonX, buttonY, buttonWidth, 28);
                buttonX += buttonWidth + gap;
            }
            return;
        }
        name.setBounds(0, 0, labelWidth, getHeight());
        const auto& layout = defaultTokens().layout;
        const int preferredX = compact
            ? labelWidth + 6
            : juce::jmax(layout.segmentedRailX,
                         labelWidth + layout.segmentedLabelClearance);
        const int minimumGroupWidth = juce::jmin(
            80, juce::jmax(0, getWidth() - labelWidth
                                - layout.segmentedLabelClearance
                                - layout.segmentedOuterInset));
        const int maximumX = juce::jmax(labelWidth, getWidth()
                                                    - minimumGroupWidth
                                                    - layout.segmentedOuterInset);
        const int x = juce::jmin(preferredX, maximumX);
        const int available = juce::jmax(0, getWidth() - x - layout.segmentedOuterInset);
        const int segmentWidth = spec.segmentedFillAvailable
                                     ? available
                                     : juce::jmin(layout.segmentedRailWidth, available);
        const int gap = layout.segmentedItemGap;
        const int buttonWidth = juce::jmax(0,
            segmentWidth - gap * (static_cast<int>(segmentButtons.size()) - 1))
            / static_cast<int>(segmentButtons.size());
        int buttonX = x;
        for (auto& button : segmentButtons)
        {
            button->setBounds(buttonX, 7, buttonWidth, juce::jmax(24, getHeight() - 14));
            buttonX += buttonWidth + gap;
        }
        return;
    }
    if (panel && slider != nullptr && inlineToggle == nullptr && inlineChoiceButtons.empty())
    {
        // Compact inspector columns keep the complete semantic label instead of
        // replacing its tail with an ellipsis. Scaling is limited to the header
        // line; rails, values, accessibility names and interaction geometry are
        // unchanged.
        const auto compactHeaderScale = 0.82f;
        name.setMinimumHorizontalScale(compactHeaderScale);
        value.setMinimumHorizontalScale(compactHeaderScale);
        const int valueWidth = juce::jmin(getWidth() / 2,
                                          juce::jlimit(48, 104, spec.panelValueWidth));
        name.setBounds(0, 0, juce::jmax(0, getWidth() - valueWidth - 6), 20);
        value.setBounds(getWidth() - valueWidth, 0, valueWidth, 20);
        slider->setBounds(rowSliderBounds());
        if (action != nullptr) action->setBounds(routeX, 14, 28, 28);
        return;
    }
    if (presentation == ControlPresentation::globalRail && slider != nullptr)
    {
        const auto geometry = calculateGlobalRailGeometry(getLocalBounds(),
                                                          inlineToggle != nullptr);
        name.setBounds(geometry.label);
        value.setBounds(geometry.value);
        if (inlineToggle != nullptr)
            inlineToggle->setBounds(geometry.trailing);
        slider->setBounds(geometry.rail);
        return;
    }

    const int valueWidth = panel ? juce::jlimit(48, 104, spec.panelValueWidth) : 64;
    const int inlineChoiceGap = inlineChoiceButtons.empty() ? 0 : 6;
    const int inlineChoiceWidth = inlineChoiceButtons.empty()
                                      ? 0
                                      : juce::jmin(96, 31 * static_cast<int>(inlineChoiceButtons.size()));
    const int right = getWidth() - routeWidth - 8 - inlineChoiceWidth - inlineChoiceGap;
    const int valueX = right - valueWidth;
    if (inlineToggle != nullptr && spec.inlineToggle.has_value())
    {
        const auto technicalCharacterWidth = name.getFont().getHeight() * 0.62f;
        const int measuredLabelWidth = static_cast<int>(std::ceil(
            technicalCharacterWidth * static_cast<float>(name.getText().length()))) + 8;
        const int inlineWidth = juce::jlimit(54, 82, static_cast<int>(std::ceil(
            technicalCharacterWidth * static_cast<float>(spec.inlineToggle->label.length()))) + 30);
        const int labelRightLimit = rowSliderBounds().getX() - 8;
        const int desiredInlineX = juce::jlimit(36, labelWidth, measuredLabelWidth) + 6;
        const int inlineX = juce::jlimit(36, juce::jmax(36, labelRightLimit - inlineWidth),
                                         desiredInlineX);
        name.setBounds(0, 0, inlineX - 6, getHeight());
        inlineToggle->setBounds(inlineX, (getHeight() - 30) / 2, inlineWidth, 30);
    }
    else
    {
        name.setBounds(0, 0, labelWidth, getHeight());
    }
    value.setBounds(valueX, (getHeight() - 20) / 2, valueWidth, 20);
    if (!inlineChoiceButtons.empty())
    {
        const int choiceX = right + inlineChoiceGap;
        const int gap = 3;
        const int buttonWidth = (inlineChoiceWidth
                                 - gap * (static_cast<int>(inlineChoiceButtons.size()) - 1))
                                / static_cast<int>(inlineChoiceButtons.size());
        int buttonX = choiceX;
        for (auto& button : inlineChoiceButtons)
        {
            button->setBounds(buttonX, 7, buttonWidth, juce::jmax(24, getHeight() - 14));
            buttonX += buttonWidth + gap;
        }
    }
    if (slider != nullptr)
        slider->setBounds(rowSliderBounds());
    if (action != nullptr) action->setBounds(routeX, (getHeight() - 28) / 2, 28, 28);
}

juce::Rectangle<int> SimpleDescriptorControl::rowSliderBounds() const noexcept
{
    if (presentation == ControlPresentation::globalRail)
        return calculateGlobalRailGeometry(getLocalBounds(), inlineToggle != nullptr).rail;

    if (presentation == ControlPresentation::panel && inlineChoiceButtons.empty())
    {
        const int routeWidth = action != nullptr ? 28 : 0;
        const int anchorHeight = spec.railAnchorLabels.empty() ? 0 : 18;
        return { 4, 20, juce::jmax(24, getWidth() - routeWidth - 8),
                 juce::jmax(1, getHeight() - 22 - anchorHeight) };
    }
    const int centreCompensation = presentation == ControlPresentation::row
                                       ? defaultTokens().layout.taskRailCentreCompensation : 0;
    const int railCentre = getWidth() / 2 + centreCompensation;
    const int routeWidth = 28;
    const int inlineChoiceGap = inlineChoiceButtons.empty() ? 0 : 6;
    const int inlineChoiceWidth = inlineChoiceButtons.empty()
                                      ? 0
                                      : juce::jmin(96, 31 * static_cast<int>(inlineChoiceButtons.size()));
    const int valueX = getWidth() - routeWidth - 8 - inlineChoiceWidth - inlineChoiceGap - 64;
    const int railRight = valueX - defaultTokens().layout.thumbToValueClearance
                          + defaultTokens().layout.linearTrackInset;
    if (!inlineChoiceButtons.empty())
    {
        const int railX = presentation == ControlPresentation::detail ? 106 : 98;
        return { railX, 7, juce::jmax(40, railRight - railX),
                 juce::jmax(1, getHeight() - 14) };
    }
    const int railX = railCentre * 2 - railRight;
    return { railX, 7, juce::jmax(40, railRight - railX),
             juce::jmax(1, getHeight() - 14) };
}

float SimpleDescriptorControl::meterPositionForGain(float gain) noexcept
{
    const auto db = juce::Decibels::gainToDecibels(juce::jmax(0.0f, gain), -60.0f);
    return juce::jlimit(0.0f, 1.0f, (db + 60.0f) / 60.0f);
}

juce::Rectangle<int> SimpleDescriptorControl::meterRailBounds() const noexcept
{
    auto rail = rowSliderBounds().reduced(defaultTokens().layout.linearTrackInset, 0);
    return { rail.getX(), rail.getCentreY() - 2, rail.getWidth(), 4 };
}

void SimpleDescriptorControl::writeMusicalState(double newValue)
{
    backend.writeMusicalStateValue(boundParameterId.empty() ? spec.parameterId
                                                             : boundParameterId,
                                    newValue);
}

int SimpleDescriptorControl::selectedChoiceIndex() const noexcept
{
    if (spec.choiceLabels.empty()) return -1;
    if (usesContextualChoices())
    {
        if (const auto selected = backend.contextualChoiceIndex(spec.controlId))
            return juce::jlimit(0, static_cast<int>(spec.choiceLabels.size()) - 1, *selected);
        return 0;
    }
    if (spec.compositePair.has_value())
    {
        const auto state = compositePairState();
        if (state == CompositePairState::firstChoice) return 0;
        if (state == CompositePairState::secondChoice) return 1;
        return 0;
    }
    if (parameter != nullptr)
        return choiceDisplayIndexForValue(
            spec, parameter->convertFrom0to1(parameter->getValue()));
    if (spec.domain == StateDomain::musicalState)
    {
        const auto state = backend.readMusicalState();
        const auto stateId = boundParameterId.empty() ? spec.parameterId : boundParameterId;
        if (const auto found = state.values.find(stateId); found != state.values.end())
            return choiceDisplayIndexForValue(spec, found->second);
    }
    return 0;
}

void SimpleDescriptorControl::writeChoiceSelection(int index)
{
    if (spec.choiceLabels.empty()) return;
    index = juce::jlimit(0, static_cast<int>(spec.choiceLabels.size()) - 1, index);
    if (usesContextualChoices())
    {
        if (backend.invokeContextualAction(spec.choiceActionIds[static_cast<std::size_t>(index)]))
            refresh();
        return;
    }
    if (spec.compositePair.has_value())
    {
        writeCompositePairChoice(index);
        return;
    }
    const auto rawValue = choiceRawValueForDisplayIndex(spec, index);
    if (parameter != nullptr)
    {
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(
            parameter->convertTo0to1(static_cast<float>(rawValue)));
        parameter->endChangeGesture();
    }
    else if (spec.domain == StateDomain::musicalState)
    {
        writeMusicalState(rawValue);
    }
    refresh();
}

bool SimpleDescriptorControl::usesContextualChoices() const noexcept
{
    return !spec.choiceActionIds.empty()
           && spec.choiceActionIds.size() == spec.choiceLabels.size();
}

void SimpleDescriptorControl::showChoiceMenu()
{
    if (choiceMenuButton == nullptr || spec.choiceLabels.empty()
        || !isEnabled() || !semanticAvailable)
        return;

    juce::PopupMenu menu;
    const auto selected = selectedChoiceIndex();
    for (std::size_t index = 0; index < spec.choiceLabels.size(); ++index)
        menu.addItem(static_cast<int>(index) + 1, spec.choiceLabels[index], true,
                     static_cast<int>(index) == selected);

    juce::Component::SafePointer<SimpleDescriptorControl> safe(this);
    const auto target = choiceMenuButton->getScreenBounds();
    showSimplePopupMenuAsync(menu, *choiceMenuButton,
                             juce::PopupMenu::Options()
                                 .withTargetScreenArea(target)
                                 .withMinimumWidth(juce::jmax(120, target.getWidth())),
                             [safe](int result)
                             {
                                 if (safe != nullptr && result > 0)
                                     safe->writeChoiceSelection(result - 1);
                             });
}

void SimpleDescriptorControl::writeInlineToggleMusicalState(bool enabled)
{
    if (!spec.inlineToggle.has_value()) return;
    auto state = backend.readMusicalState();
    state.values[spec.inlineToggle->parameterId] = enabled ? 1.0 : 0.0;
    backend.writeMusicalState(state);
}

void SimpleDescriptorControl::writeInlineChoiceMusicalState(int index)
{
    if (!spec.inlineChoice.has_value()) return;
    auto state = backend.readMusicalState();
    state.values[spec.inlineChoice->parameterId] = static_cast<double>(index);
    backend.writeMusicalState(state);
}

float SimpleDescriptorControl::meterLevel() const noexcept
{
    if (spec.meterSource == MeterSource::input)
        return backend.inputMeterPeak();
    if (spec.meterSource == MeterSource::output)
        return backend.outputMeterPeak();
    return 0.0f;
}

void SimpleDescriptorControl::refresh()
{
    rebindParameterIfNeeded();
    updateResolvedLabel();
    updateValuePolicy();
    if (spec.meterSource != MeterSource::none || spec.role == ControlRole::meter)
    {
        const auto gain = meterLevel();
        const auto target = meterPositionForGain(gain);
        displayedMeter = juce::jmax(target, displayedMeter * 0.86f);
        if (gain > 1.0f)
            clipHoldFrames = 30;
        else if (clipHoldFrames > 0)
            --clipHoldFrames;
        if (target >= heldMeter)
        {
            heldMeter = target;
            meterHoldFrames = 18;
        }
        else if (meterHoldFrames > 0)
        {
            --meterHoldFrames;
        }
        else
        {
            heldMeter *= 0.94f;
        }
    }
    if (spec.role == ControlRole::meter)
    {
        const auto level = meterLevel();
        const auto db = juce::Decibels::gainToDecibels(level, -60.0f);
        value.setText(juce::String(db, 1) + " dB", juce::dontSendNotification);
        repaint();
        return;
    }
    if (spec.domain == StateDomain::musicalState)
    {
        const auto state = backend.readMusicalState();
        const auto stateId = boundParameterId.empty() ? spec.parameterId : boundParameterId;
        if (const auto found = state.values.find(stateId); found != state.values.end())
        {
            const juce::ScopedValueSetter<bool> guard(updatingValue, true);
            if (slider != nullptr)
                slider->setValue(hasChoiceValueRemap(spec)
                                     ? choiceDisplayIndexForValue(spec, found->second)
                                     : found->second,
                                 juce::dontSendNotification);
            if (toggle != nullptr) toggle->setToggleState(found->second != 0.0, juce::dontSendNotification);
        }
    }
    if (inlineToggle != nullptr && spec.inlineToggle.has_value()
        && spec.inlineToggle->domain == StateDomain::musicalState)
    {
        const auto state = backend.readMusicalState();
        if (const auto found = state.values.find(spec.inlineToggle->parameterId);
            found != state.values.end())
            inlineToggle->setToggleState(found->second != 0.0, juce::dontSendNotification);
    }
    if (!inlineChoiceButtons.empty() && spec.inlineChoice.has_value())
    {
        int selected = 0;
        if (inlineChoiceParameter != nullptr)
        {
            selected = static_cast<int>(std::lround(
                inlineChoiceParameter->getValue()
                * static_cast<float>(juce::jmax(1, static_cast<int>(inlineChoiceButtons.size()) - 1))));
        }
        else if (spec.inlineChoice->domain == StateDomain::musicalState)
        {
            const auto state = backend.readMusicalState();
            if (const auto found = state.values.find(spec.inlineChoice->parameterId);
                found != state.values.end())
                selected = static_cast<int>(std::lround(found->second));
        }
        selected = juce::jlimit(0, static_cast<int>(inlineChoiceButtons.size()) - 1, selected);
        for (std::size_t index = 0; index < inlineChoiceButtons.size(); ++index)
            inlineChoiceButtons[index]->setToggleState(static_cast<int>(index) == selected,
                                                        juce::dontSendNotification);
    }
    if (inlineToggle != nullptr && spec.inlineToggle.has_value()
        && spec.inlineToggle->mutesOwnerWhenOff)
    {
        const float alpha = inlineToggle->getToggleState() ? 1.0f : 0.48f;
        if (slider != nullptr) slider->setAlpha(alpha);
        value.setAlpha(alpha);
        for (auto& button : inlineChoiceButtons) button->setAlpha(alpha);
    }
    if (!segmentButtons.empty())
    {
        int selected = -1;
        if (usesContextualChoices())
            selected = selectedChoiceIndex();
        else if (spec.compositePair.has_value())
        {
            const auto state = compositePairState();
            if (state == CompositePairState::firstChoice) selected = 0;
            if (state == CompositePairState::secondChoice) selected = 1;
            if (!name.isBeingEdited())
                name.setText(state == CompositePairState::mixed
                                 ? juce::String(spec.compositePair->mixedLabel)
                                 : juce::String(spec.label),
                             juce::dontSendNotification);
        }
        else if (parameter != nullptr)
            selected = choiceDisplayIndexForValue(
                spec, parameter->convertFrom0to1(parameter->getValue()));
        else if (spec.domain == StateDomain::musicalState)
        {
            const auto state = backend.readMusicalState();
            const auto stateId = boundParameterId.empty() ? spec.parameterId : boundParameterId;
            if (const auto found = state.values.find(stateId); found != state.values.end())
                selected = static_cast<int>(std::lround(found->second));
        }
        for (std::size_t index = 0; index < segmentButtons.size(); ++index)
            segmentButtons[index]->setToggleState(static_cast<int>(index) == selected,
                                                   juce::dontSendNotification);
    }
    if (choiceMenuButton != nullptr)
    {
        const auto selected = selectedChoiceIndex();
        const auto label = selected >= 0 && selected < static_cast<int>(spec.choiceLabels.size())
                               ? juce::String(spec.choiceLabels[static_cast<std::size_t>(selected)])
                               : juce::String("-");
        choiceMenuButton->setButtonText(label + "  " + juce::String::fromUTF8("\xe2\x96\xbe"));
        choiceMenuButton->setDescription(juce::String(spec.label) + ", current value " + label);
        updateTooltips();
    }
    if (slider != nullptr && usesContextualChoices() && !userIsInteracting)
    {
        const juce::ScopedValueSetter<bool> guard(updatingValue, true);
        slider->setValue(selectedChoiceIndex(), juce::dontSendNotification);
    }
    else if (slider != nullptr && parameter != nullptr && hasChoiceValueRemap(spec)
             && !userIsInteracting)
    {
        const auto rawValue = parameter->convertFrom0to1(parameter->getValue());
        const juce::ScopedValueSetter<bool> guard(updatingValue, true);
        slider->setValue(choiceDisplayIndexForValue(spec, rawValue), juce::dontSendNotification);
    }
    updateValue();
    if (spec.compositePair.has_value()) updateTooltips();
    if (spec.meterSource != MeterSource::none) repaint();
}

void SimpleDescriptorControl::setDisplayLabelOverride(const juce::String& label)
{
    displayLabelOverride = label;
    updateResolvedLabel();
}

CompositePairState SimpleDescriptorControl::compositePairState() const noexcept
{
    if (!spec.compositePair.has_value()
        || compositeFirstParameter == nullptr || compositeSecondParameter == nullptr)
        return CompositePairState::unavailable;
    return resolveCompositePairState(
        *spec.compositePair,
        compositeFirstParameter->convertFrom0to1(compositeFirstParameter->getValue()),
        compositeSecondParameter->convertFrom0to1(compositeSecondParameter->getValue()));
}

void SimpleDescriptorControl::writeCompositePairChoice(int index)
{
    if (!spec.compositePair.has_value()
        || compositeFirstParameter == nullptr || compositeSecondParameter == nullptr)
        return;
    const auto desired = index == 0 ? CompositePairState::firstChoice
                                    : CompositePairState::secondChoice;
    if (compositePairState() == desired) return;

    const auto& pair = *spec.compositePair;
    const auto firstValue = index == 0 ? pair.firstChoiceFirstValue
                                       : pair.secondChoiceFirstValue;
    const auto secondValue = index == 0 ? pair.firstChoiceSecondValue
                                        : pair.secondChoiceSecondValue;
    compositeFirstParameter->beginChangeGesture();
    compositeSecondParameter->beginChangeGesture();
    compositeFirstParameter->setValueNotifyingHost(
        compositeFirstParameter->convertTo0to1(static_cast<float>(firstValue)));
    compositeSecondParameter->setValueNotifyingHost(
        compositeSecondParameter->convertTo0to1(static_cast<float>(secondValue)));
    compositeSecondParameter->endChangeGesture();
    compositeFirstParameter->endChangeGesture();
    refresh();
}

void SimpleDescriptorControl::updateResolvedLabel()
{
    const auto resolved = displayLabelOverride.isNotEmpty()
        ? displayLabelOverride
        : juce::String(backend.resolveControlLabel(spec.controlId, spec.label, boundParameterId));
    const auto compactResolved = toggle != nullptr && secondaryToggle == nullptr
                              && !spec.compactLabel.empty() && getWidth() < 120
        ? juce::String(spec.compactLabel) : resolved;
    const auto nameChanged = name.getText() != resolved;
    const auto toggleChanged = toggle != nullptr && secondaryToggle == nullptr
                            && toggle->getButtonText() != compactResolved;
    if (!nameChanged && !toggleChanged) return;
    if (nameChanged && !name.isBeingEdited())
        name.setText(resolved, juce::dontSendNotification);
    if (toggleChanged)
    {
        toggle->setButtonText(compactResolved);
        // The visible toggle may expose useful live context (for example
        // "MIDI  OMNI  0 ms"), while its accessible identity must remain
        // stable for keyboard journeys, automation and screen readers.
        toggle->setTitle(spec.label);
        toggle->setDescription(juce::String(spec.label) + ", current state " + resolved);
    }
    setTitle(toggle != nullptr && secondaryToggle == nullptr ? juce::String(spec.label)
                                                              : resolved);
    repaint();
}

void SimpleDescriptorControl::rebindParameterIfNeeded()
{
    if ((spec.domain != StateDomain::musicalParameter
         && spec.domain != StateDomain::musicalState)
        || spec.parameterId.empty()) return;
    const auto desired = resolveAllowedControlParameter(
        spec, backend.resolveControlParameter(spec.controlId, spec.parameterId));
    if (desired == boundParameterId) return;
    if (userIsInteracting) return;

    // Exact entry owns the parameter domain in which it started. A refresh may
    // observe a contextual change (for example free TIME -> host subdivision),
    // but must not close or move that editor. Its normal commit/cancel path
    // finishes against the original attachment and refreshes again, at which
    // point rebinding is safe and deterministic.
    if (valueEdit.isActive() || value.isBeingEdited()) return;

    auto* next = desired.empty() ? nullptr : backend.parameters().getParameter(desired);
    if (next == nullptr && spec.domain != StateDomain::musicalState) return;
    sliderAttachment.reset();
    buttonAttachment.reset();
    boundParameterId = desired;
    parameter = next;
    updateValuePolicy();
    if (slider != nullptr && !hasChoiceValueRemap(spec))
        sliderAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
            backend.parameters(), boundParameterId, *slider);
    if (toggle != nullptr
        && (spec.role == ControlRole::toggle || spec.role == ControlRole::filterBand))
        configureToggleBinding();
    updateValue();
}

void SimpleDescriptorControl::configureToggleBinding()
{
    if (toggle == nullptr) return;
    buttonAttachment.reset();
    toggle->onClick = nullptr;
    if (parameter != nullptr)
        buttonAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            backend.parameters(), boundParameterId, *toggle);
    else if (spec.domain == StateDomain::musicalState)
        toggle->onClick = [this]
        {
            writeMusicalState(toggle->getToggleState() ? 1.0 : 0.0);
            refresh();
        };
}

void SimpleDescriptorControl::updateValuePolicy()
{
    if (slider == nullptr) return;
    if (usesContextualChoices())
    {
        slider->setRange(0.0, static_cast<double>(spec.choiceLabels.size() - 1), 1.0);
        slider->setDoubleClickReturnValue(true, selectedChoiceIndex());
        return;
    }
    if (hasChoiceValueRemap(spec))
    {
        slider->setRange(0.0, static_cast<double>(spec.choiceLabels.size() - 1), 1.0);
        const auto rawDefault = parameter != nullptr
                                    ? parameter->convertFrom0to1(parameter->getDefaultValue())
                                    : spec.manualRange.defaultValue;
        slider->setDoubleClickReturnValue(true, choiceDisplayIndexForValue(spec, rawDefault));
        return;
    }
    if (const auto policy = backend.controlValuePolicy(spec.controlId, boundParameterId))
    {
        const auto minimum = juce::jmin(policy->minimum, policy->maximum);
        const auto maximum = juce::jmax(policy->minimum, policy->maximum);
        slider->setRange(minimum, maximum, policy->snapValues.empty() ? policy->interval : 0.0);
        slider->setDoubleClickReturnValue(true, constrainControlValue(*policy, policy->defaultValue));
        return;
    }
    if (parameter != nullptr)
    {
        const auto range = parameter->getNormalisableRange();
        slider->setRange(range.start, range.end, range.interval);
        slider->setSkewFactor(range.skew, range.symmetricSkew);
        slider->setDoubleClickReturnValue(true, parameter->convertFrom0to1(parameter->getDefaultValue()));
    }
    else if (spec.manualRange.enabled)
    {
        slider->setRange(spec.manualRange.minimum, spec.manualRange.maximum, spec.manualRange.interval);
        slider->setDoubleClickReturnValue(true, spec.manualRange.defaultValue);
    }
}

void SimpleDescriptorControl::commitMacroNameEdit()
{
    if (!macroNameEdit.isActive() || !callbacks.setMacroName) return;
    auto text = macroNameEdit.pendingValue().trim().substring(0, 32);
    if (text.isEmpty()) text = juce::String(spec.label).toUpperCase();
    callbacks.setMacroName(text);
    displayLabelOverride = text;
    macroNameEdit.confirm({}, [](const juce::String&) { return true; });
    name.setText(text, juce::dontSendNotification);
}

void SimpleDescriptorControl::cancelMacroNameEdit()
{
    if (!macroNameEdit.isActive()) return;
    const auto original = macroNameEdit.cancel();
    name.setText(original, juce::dontSendNotification);
}

void SimpleDescriptorControl::commitValueEdit(bool refreshAfterCommit)
{
    if (!valueEdit.isActive() || slider == nullptr) return;
    // Label::onEditorHide may run before Label::onTextChange has copied the
    // outgoing TextEditor contents into the Label.  Read the live editor when
    // it still exists so an exact edit cannot commit the previous display
    // value merely because of message-loop ordering.
    const auto currentEditorText = value.getCurrentTextEditor() != nullptr
        ? value.getCurrentTextEditor()->getText()
        : valueEdit.pendingValue();
    if (currentEditorText == valueEdit.originalValue())
    {
        valueEdit.confirm({}, [](const juce::String&) { return true; });
        if (refreshAfterCommit) refresh();
        return;
    }
    const auto editableText = currentEditorText.replaceCharacter(',', '.');
    if (!containsNumericToken(editableText))
    {
        cancelValueEdit();
        return;
    }

    double parsed = editableText.getDoubleValue();
    if (const auto semantic = backend.parseControlValue(spec.controlId, editableText))
        parsed = *semantic;
    else if (spec.valueFormat.enabled && spec.valueFormat.scale != 0.0)
    {
        if (spec.valueFormat.style == ValueStyle::frequency && editableText.containsIgnoreCase("k"))
            parsed *= 1000.0;
        parsed = (parsed - spec.valueFormat.offset) / spec.valueFormat.scale;
    }
    else if (parameter != nullptr)
        parsed = parameter->convertFrom0to1(parameter->getValueForText(editableText));
    if (const auto policy = backend.controlValuePolicy(spec.controlId, boundParameterId))
        parsed = constrainControlValue(*policy, parsed);

    valueEdit.confirm({}, [](const juce::String&) { return true; });
    slider->setValue(parsed, juce::sendNotificationSync);
    if (refreshAfterCommit) refresh();
}

void SimpleDescriptorControl::cancelValueEdit()
{
    if (!valueEdit.isActive()) return;
    const auto original = valueEdit.cancel();
    value.setText(original, juce::dontSendNotification);
}

void SimpleDescriptorControl::updateValue()
{
    if (slider == nullptr) return;
    if (value.isBeingEdited()) return;
    const juce::ScopedValueSetter<bool> guard(updatingValue, true);
    juce::String display;
    if (const auto semantic = backend.formatControlValue(spec.controlId, slider->getValue(),
                                                          userIsInteracting))
    {
        display = *semantic;
    }
    else if (!spec.choiceLabels.empty())
    {
        const auto index = juce::jlimit(0, static_cast<int>(spec.choiceLabels.size()) - 1,
                                        static_cast<int>(std::lround(slider->getValue())));
        display = spec.choiceLabels[static_cast<std::size_t>(index)];
    }
    else if (spec.valueFormat.enabled)
    {
        auto formattedValue = slider->getValue() * spec.valueFormat.scale + spec.valueFormat.offset;
        const auto zeroThreshold = 0.5 * std::pow(10.0, -spec.valueFormat.decimalPlaces);
        if (std::abs(formattedValue) < zeroThreshold) formattedValue = 0.0;
        if (spec.valueFormat.style == ValueStyle::frequency && std::abs(formattedValue) >= 1000.0)
            display = juce::String(formattedValue / 1000.0, 1) + " kHz";
        else if (spec.valueFormat.style == ValueStyle::frequency)
            display = juce::String(formattedValue, formattedValue >= 100.0 ? 0 : 1) + " Hz";
        else
            display = juce::String(formattedValue, spec.valueFormat.decimalPlaces) + spec.valueFormat.suffix;
    }
    else if (parameter != nullptr)
    {
        display = parameter->getText(parameter->convertTo0to1(static_cast<float>(slider->getValue())), 12);
    }
    else
    {
        display = juce::String(slider->getValue(), spec.manualRange.interval >= 1.0 ? 0 : 2);
    }
    if (value.getText() != display)
    {
        value.setText(display, juce::dontSendNotification);
        updateTooltips();
    }
}
}
