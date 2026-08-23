#include "TRModulationWorkspace.h"
#include "../../SimpleUIV2/Components/SimpleInlineValueReadout.h"
#include "../../SimpleUIV2/Components/SimpleRailValueControl.h"
#include "../../SimpleUIV2/Components/SimpleChoiceSelector.h"
#include "../../SimpleUIV2/Interaction/SimpleTextEditContract.h"
#include "../../Curves/State/TRCurveEditHistory.h"
#include "../../Curves/UI/TRCurveEditorLayout.h"
#include "../../Curves/UI/TRCurveViewport.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace TR::Modulation::UI
{
using Runtime::randomHoldSourceIndex;
using Runtime::midiSourceFirstIndex;
using Runtime::runtimeSourceCount;
constexpr int visibleSourceProfileCount = analysisSourceCount + 1 + midiSourceCount;

RouteColumns calculateRouteColumns(juce::Rectangle<int> bounds) noexcept
{
    constexpr int gap = RouteLayout::columnGap;
    constexpr int numberWidth = RouteLayout::indexWidth;
    constexpr int polarityWidth = 54;
    constexpr int enabledWidth = 52;
    constexpr int removeWidth = 42;
    const auto verticalPadding = bounds.getHeight() >= RouteLayout::wideRowHeight
        ? RouteLayout::wideRowVerticalPadding : 2;
    bounds = bounds.reduced(0, verticalPadding);
    bounds.removeFromLeft(juce::jmin(RouteLayout::selectionGutterWidth,
                                     bounds.getWidth()));
    const auto contentWidth = juce::jmax(0, bounds.getWidth() - gap * 8);
    const auto flexibleWidth = juce::jmax(
        0, contentWidth - numberWidth - polarityWidth - enabledWidth - removeWidth);
    constexpr int totalWeight = 95;
    const auto sourceWidth = flexibleWidth * 21 / totalWeight;
    const auto curveWidth = flexibleWidth * 9 / totalWeight;
    const auto amountWidth = flexibleWidth * 19 / totalWeight;
    const auto destinationWidth = flexibleWidth * 25 / totalWeight;
    const auto auxiliaryWidth = flexibleWidth - sourceWidth - curveWidth
                              - amountWidth - destinationWidth;
    RouteColumns result;
    const auto take = [&bounds, gap](int width)
    {
        auto cell = bounds.removeFromLeft(juce::jmin(juce::jmax(0, width),
                                                     bounds.getWidth()));
        bounds.removeFromLeft(juce::jmin(gap, bounds.getWidth()));
        return cell;
    };
    result.number = take(numberWidth);
    result.source = take(sourceWidth);
    result.curve = take(curveWidth);
    result.amount = take(amountWidth);
    result.polarity = take(polarityWidth);
    result.destination = take(destinationWidth);
    result.auxiliary = take(auxiliaryWidth);
    result.enabled = take(enabledWidth);
    result.remove = bounds;
    return result;
}

juce::Rectangle<int> routeTelemetryBounds(const RouteColumns&) noexcept
{
    // Amount already communicates route magnitude. A second activity rail in
    // the same cell is a duplicate visual encoding, so the contract is empty.
    return {};
}

namespace
{
using namespace TR::SimpleUIV2;

constexpr int titleHeight = 42;
constexpr int statusHeight = 25;
constexpr int wideRouteHeight = RouteLayout::wideRowHeight;
constexpr int compactRouteHeight = 34;
constexpr int canonicalActionWidth = 112;
constexpr int canonicalGap = 8;

juce::Colour colour(SimpleColourRole role, const juce::Component* component)
{
    return simpleColour(role, component);
}

juce::String amountText(float value)
{
    return juce::String(value * 100.0f, 1).paddedLeft(' ', 5) + " %";
}

juce::String featureLabel(AnalysisFeature feature)
{
    switch (feature)
    {
        case AnalysisFeature::peakEnvelope: return "PEAK";
        case AnalysisFeature::rmsEnvelope: return "RMS";
        case AnalysisFeature::hybridEnvelope: return "HYBRID";
        case AnalysisFeature::spectralBandEnergy: return "SPECTRAL";
        case AnalysisFeature::motionRmsEnvelope: return "MOTION RMS";
    }
    return "PEAK";
}

juce::String analysisSourceLabel(const AnalysisSourceState& source)
{
    return source.detector.response == DetectorResponse::carrierTracking
        ? juce::String("DIRECT") : featureLabel(source.feature);
}

void drawTelemetryMeter(juce::Graphics& g, juce::Rectangle<int> bounds,
                        float value, bool available, bool clipped,
                        const juce::Component& component, float alpha = 1.0f)
{
    auto rail = bounds.reduced(5, 0).removeFromBottom(3).toFloat();
    if (rail.getWidth() <= 0.0f) return;
    g.setColour(colour(SimpleColourRole::divider, &component).withAlpha(0.65f * alpha));
    g.fillRect(rail.withHeight(1.0f));
    if (!available) return;
    const auto fill = rail.withWidth(rail.getWidth() * juce::jlimit(0.0f, 1.0f, value));
    g.setColour(colour(SimpleColourRole::accent, &component).withAlpha(0.9f * alpha));
    g.fillRect(fill);
    if (clipped)
        g.fillRect(rail.getRight() - 2.0f, rail.getY() - 1.0f, 2.0f, 3.0f);
}

std::pair<int, int> gridDimensions(CurveGrid grid)
{
    switch (grid)
    {
        case CurveGrid::fourByFour: return { 4, 4 };
        case CurveGrid::eightByFour: return { 8, 4 };
        case CurveGrid::eightByEight: return { 8, 8 };
        case CurveGrid::sixteenByEight: return { 16, 8 };
        case CurveGrid::sixteenBySixteen: return { 16, 16 };
        case CurveGrid::thirtyTwoBySixteen: return { 32, 16 };
        case CurveGrid::thirtyTwoByThirtyTwo: return { 32, 32 };
    }
    return { 8, 4 };
}

constexpr std::array<CurveGrid, 7> curveGridOptions {
    CurveGrid::fourByFour,
    CurveGrid::eightByFour,
    CurveGrid::eightByEight,
    CurveGrid::sixteenByEight,
    CurveGrid::sixteenBySixteen,
    CurveGrid::thirtyTwoBySixteen,
    CurveGrid::thirtyTwoByThirtyTwo
};

juce::String gridText(CurveGrid grid)
{
    const auto [columns, rows] = gridDimensions(grid);
    return "GRID " + juce::String(columns) + "x" + juce::String(rows);
}

}

class ModulationWorkspace::MacroCard final : public juce::Component
{
public:
    MacroCard(ModulationWorkspace& ownerIn, int indexIn)
        : owner(ownerIn), index(indexIn)
    {
        setComponentID("macro-card-" + juce::String(index + 1));
        setTitle("Macro " + juce::String(index + 1));
        setDescription("Automatable modulation Macro " + juce::String(index + 1));
        setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);

        slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setComponentID("macro-value-" + juce::String(index + 1));
        slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        slider.setRange(0.0, 1.0, 0.0001);
        slider.setDoubleClickReturnValue(true, 0.0);
        slider.setTitle("Macro " + juce::String(index + 1) + " value");
        slider.setDescription("Macro value from zero to one");
        slider.setTooltip("Drag to set Macro " + juce::String(index + 1)
                          + "; double click resets to zero");
        slider.setExplicitFocusOrder(10 + index * 2);
        slider.onValueChange = [this]
        {
            if (refreshing) return;
            owner.macros[static_cast<std::size_t>(index)] =
                static_cast<float>(slider.getValue());
            value.setText(amountText(static_cast<float>(slider.getValue())),
                          juce::dontSendNotification);
            if (owner.callbacks.macroValueChanged)
                owner.callbacks.macroValueChanged(index,
                    static_cast<float>(slider.getValue()));
        };

        name.setEditable(true, true, false);
        name.setComponentID("macro-name-" + juce::String(index + 1));
        // The label is only an editor host. Its own focus state must never
        // paint a container-sized ring; the transient TextEditor owns focus.
        name.setWantsKeyboardFocus(false);
        name.setMouseClickGrabsKeyboardFocus(true);
        name.setInterceptsMouseClicks(true, true);
        name.setJustificationType(juce::Justification::centredLeft);
        name.setBorderSize({});
        name.setColour(juce::Label::outlineColourId, juce::Colours::transparentBlack);
        name.setFont(simpleTechnicalFont(defaultTokens().type.functional, true));
        name.setTooltip("Click to rename this Macro");
        name.setTitle("Macro " + juce::String(index + 1) + " name");
        name.setExplicitFocusOrder(11 + index * 2);
        // Explicit ordering must not promote the resting label to a focus
        // target; only the transient editor participates in keyboard focus.
        name.setWantsKeyboardFocus(false);
        name.onEditorShow = [this]
        {
            nameEdit.begin(name.getText());
            if (auto* editor = name.getCurrentTextEditor())
            {
                configureStableInlineEditor(name, *editor);
                editor->setInputRestrictions(static_cast<int>(maxMacroNameLength), {});
                editor->onTextChange = [this, editor]
                {
                    nameEdit.update(editor->getText());
                };
                editor->onReturnKey = [this] { commitNameEdit(); };
                editor->onEscapeKey = [this] { cancelNameEdit(); };
                editor->onFocusLost = [this] { commitNameEdit(); };
            }
        };
        name.onTextChange = [this]
        {
            nameEdit.update(name.getText());
        };
        name.onEditorHide = [this]
        {
            if (nameEdit.isActive()) commitNameEdit();
        };

        value.setJustificationType(juce::Justification::centredLeft);
        value.setComponentID("macro-readout-" + juce::String(index + 1));
        value.setBorderSize({});
        value.setFont(simpleTechnicalFont(defaultTokens().type.contextualChip));
        value.setColour(juce::Label::textColourId,
                        colour(SimpleColourRole::secondaryText, this));
        value.setInterceptsMouseClicks(false, false);

        addAndMakeVisible(slider);
        addAndMakeVisible(name);
        addAndMakeVisible(value);
    }

    void setData(const juce::String& nextName, float nextValue)
    {
        refreshing = true;
        // Backend refreshes arrive while the native editor is open. Do not
        // replace its text or make JUCE close it during that edit gesture.
        if (!name.isBeingEdited())
            name.setText(nextName, juce::dontSendNotification);
        slider.setValue(nextValue, juce::dontSendNotification);
        value.setText(amountText(nextValue), juce::dontSendNotification);
        refreshing = false;
    }

    juce::Slider& valueControl() noexcept { return slider; }
    juce::Label& nameControl() noexcept { return name; }

    void paint(juce::Graphics& g) override
    {
        g.setColour(colour(SimpleColourRole::surface, this).withAlpha(0.34f));
        g.fillRect(getLocalBounds());
        drawTelemetryMeter(g, getLocalBounds(), owner.macroMeterValue(index), true,
                           false, *this);
    }

    void focusOfChildComponentChanged(FocusChangeType) override
    {
        repaint();
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(6, 4);
        const auto knob = juce::jmin(42, area.getHeight());
        slider.setBounds(area.removeFromLeft(knob).withSizeKeepingCentre(knob, knob));
        area.removeFromLeft(5);
        name.setBounds(area.removeFromTop(area.getHeight() / 2));
        value.setBounds(area);
    }

private:
    void commitNameEdit()
    {
        if (!nameEdit.isActive()) return;
        auto text = nameEdit.pendingValue().trim().substring(0, maxMacroNameLength);
        if (text.isEmpty()) text = "MACRO " + juce::String(index + 1);
        owner.musicalState.macros[static_cast<std::size_t>(index)].name = text;
        owner.stateDidChange();
        nameEdit.confirm({}, [](const juce::String&) { return true; });
        name.setText(text, juce::dontSendNotification);
        name.hideEditor(true);
    }

    void cancelNameEdit()
    {
        if (!nameEdit.isActive()) return;
        const auto original = nameEdit.cancel();
        name.setText(original, juce::dontSendNotification);
        name.hideEditor(false);
    }

    ModulationWorkspace& owner;
    int index = 0;
    bool refreshing = false;
    ModulationSlider slider;
    juce::Label name;
    juce::Label value;
    SimpleUIV2::SimpleTextEditContract nameEdit;
};

class ModulationWorkspace::RouteRowComponent final : public juce::Component
{
public:
    explicit RouteRowComponent(ModulationWorkspace& ownerIn) : owner(ownerIn)
    {
        setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);
        const auto configure = [this](ModulationTextButton& button,
                                      const juce::String& description)
        {
            button.setDescription(description);
            button.setTooltip(description);
            addAndMakeVisible(button);
        };
        configure(source, "Choose this route source");
        configure(curve, "Edit this route transfer curve");
        configure(polarity, "Switch this route polarity");
        configure(destination, "Choose this route destination");
        configure(auxiliary, "Choose this route auxiliary source");
        configure(enabled, "Enable or bypass this route");
        configure(remove, "Delete this route");
        amount.setSliderStyle(juce::Slider::LinearHorizontal);
        amount.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        amount.setRange(-1.0, 1.0, 0.001);
        amount.setDoubleClickReturnValue(true, 0.0);
        amount.setDescription("Signed amount for this modulation route");
        amount.setTooltip("Drag route amount; double click resets to zero");
        addAndMakeVisible(amount);
        amountValue.setBorderSize({});
        amountValue.setJustificationType(juce::Justification::centredRight);
        amountValue.setFont(simpleTechnicalFont(defaultTokens().type.contextualChip));
        amountValue.setInterceptsMouseClicks(false, false);
        addAndMakeVisible(amountValue);

        source.onClick = [this] { select(); owner.openSourceSelector(false); };
        curve.onClick = [this] { select(); owner.openCurveEditor(); };
        polarity.onClick = [this]
        {
            select();
            if (const auto* route = owner.selectedRoute())
                owner.setSelectedRoutePolarity(route->polarity == Polarity::unipolar
                    ? Polarity::bipolar : Polarity::unipolar);
        };
        destination.onClick = [this] { select(); owner.openDestinationSelector(); };
        auxiliary.onClick = [this] { select(); owner.openSourceSelector(true); };
        enabled.onClick = [this]
        {
            select();
            if (const auto* route = owner.selectedRoute())
                owner.setSelectedRouteEnabled(!route->enabled);
        };
        remove.onClick = [this]
        {
            const auto routeToRemove = routeId;
            juce::Component::SafePointer<ModulationWorkspace> safeOwner(&owner);
            juce::MessageManager::callAsync([safeOwner, routeToRemove]
            {
                if (safeOwner != nullptr && safeOwner->selectRoute(routeToRemove))
                    safeOwner->removeSelectedRoute();
            });
        };
        amount.onValueChange = [this]
        {
            if (refreshing) return;
            select();
            owner.setSelectedRouteAmount(static_cast<float>(amount.getValue()));
        };
    }

    void setRoute(int nextRow, const Route& route, bool nextSelected,
                  bool nextWide)
    {
        rowNumber = nextRow;
        routeId = route.id;
        selected = nextSelected;
        wide = nextWide;
        refreshing = true;
        const auto number = juce::String(rowNumber + 1);
        setTitle("Macro route " + number);
        const auto sourceText = owner.sourceLabel(route.source, route.polarity);
        source.setButtonText(sourceText + "  >");
        source.setDescription("Current route source: " + sourceText
                              + ". Activate to change it.");
        source.setTooltip(source.getDescription());
        curve.setButtonText(route.curve == makeLinearCurve() ? "LINEAR" : "CUSTOM");
        amount.setValue(route.amount, juce::dontSendNotification);
        amountValue.setText(amountText(route.amount), juce::dontSendNotification);
        polarity.setButtonText(route.polarity == Polarity::bipolar ? "BI" : "UNI");
        const auto destinationText = owner.destinationLabel(route.destinationId);
        destination.setButtonText(destinationText + "  >");
        destination.setDescription("Current route destination: " + destinationText
                                   + ". Activate to change it.");
        destination.setTooltip(destination.getDescription());
        auxiliary.setButtonText(route.auxSource.isNone()
            ? "NONE  >"
            : owner.sourceLabel(route.auxSource, route.auxPolarity) + "  >");
        const auto auxiliaryText = route.auxSource.isNone()
            ? juce::String("NONE")
            : owner.sourceLabel(route.auxSource, route.auxPolarity);
        auxiliary.setDescription("Current auxiliary source: " + auxiliaryText
                                  + ". Activate to change it.");
        auxiliary.setTooltip(auxiliary.getDescription());
        enabled.setButtonText(route.enabled ? "ON" : "OFF");
        remove.setButtonText("X");
        compactFirst = number.paddedLeft('0', 2) + "  "
                     + owner.sourceLabel(route.source, route.polarity) + "  ->  "
                     + owner.destinationLabel(route.destinationId);
        compactSecond = amountText(route.amount) + "  /  "
                      + (route.polarity == Polarity::bipolar ? "BI" : "UNI")
                      + "  /  AUX "
                      + (route.auxSource.isNone() ? "NONE"
                           : owner.sourceLabel(route.auxSource, route.auxPolarity));
        const auto routeNumber = "Route " + number + " ";
        source.setTitle(routeNumber + "source");
        curve.setTitle(routeNumber + "curve");
        amount.setTitle(routeNumber + "amount");
        polarity.setTitle(routeNumber + "polarity");
        destination.setTitle(routeNumber + "destination");
        auxiliary.setTitle(routeNumber + "auxiliary source");
        enabled.setTitle(routeNumber + "enabled");
        remove.setTitle(routeNumber + "delete");
        for (auto* component : controls()) component->setVisible(wide);
        amountValue.setVisible(wide);
        refreshing = false;
        resized();
        repaint();
    }

    std::vector<juce::Component*> focusOrder()
    {
        return wide ? controls() : std::vector<juce::Component*> {};
    }

    void mouseDown(const juce::MouseEvent&) override { select(); }

    void paint(juce::Graphics& g) override
    {
        if (selected)
        {
            g.setColour(colour(SimpleColourRole::accent, this).withAlpha(0.10f));
            g.fillRect(getLocalBounds());
            g.setColour(colour(SimpleColourRole::accent, this));
            g.fillRect(0, RouteLayout::wideRowVerticalPadding,
                       RouteLayout::selectionAccentWidth,
                       juce::jmax(0, getHeight()
                           - RouteLayout::wideRowVerticalPadding * 2));
        }
        g.setColour(colour(SimpleColourRole::divider, this));
        g.drawHorizontalLine(getHeight() - 1, 0.0f,
                             static_cast<float>(getWidth()));
        if (wide)
        {
            const auto columns = calculateRouteColumns(getLocalBounds());
            g.setColour(colour(SimpleColourRole::text, this));
            g.setFont(simpleTechnicalFont(defaultTokens().type.functional));
            g.drawFittedText(juce::String(rowNumber + 1).paddedLeft('0', 2),
                             columns.number,
                             juce::Justification::centredLeft, 1);
        }
        else
        {
            auto area = getLocalBounds().reduced(8, 3);
            g.setColour(colour(SimpleColourRole::text, this));
            g.setFont(simpleTechnicalFont(defaultTokens().type.functional));
            g.drawFittedText(compactFirst, area, juce::Justification::centredLeft, 1);
        }
    }

    void paintOverChildren(juce::Graphics&) override
    {
        if (!wide) return;
        const auto found = std::find_if(owner.musicalState.routes.begin(),
            owner.musicalState.routes.end(), [this](const Route& candidate)
            {
                return candidate.id == routeId;
            });
        if (found == owner.musicalState.routes.end()) return;
        juce::ignoreUnused(found);
    }

    void resized() override
    {
        if (!wide) return;
        const auto columns = calculateRouteColumns(getLocalBounds());
        source.setBounds(columns.source);
        curve.setBounds(columns.curve);
        auto amountCell = columns.amount;
        const auto valueWidth = juce::jmin(50, amountCell.getWidth() / 3);
        amountValue.setBounds(amountCell.removeFromRight(valueWidth));
        amount.setBounds(amountCell);
        polarity.setBounds(columns.polarity);
        destination.setBounds(columns.destination);
        auxiliary.setBounds(columns.auxiliary);
        enabled.setBounds(columns.enabled);
        remove.setBounds(columns.remove);
    }

private:
    void select()
    {
        if (routeId != 0) owner.selectRoute(routeId);
    }

    std::vector<juce::Component*> controls()
    {
        return { &source, &curve, &amount, &polarity, &destination,
                 &auxiliary, &enabled, &remove };
    }

    ModulationWorkspace& owner;
    std::uint32_t routeId = 0;
    int rowNumber = 0;
    bool selected = false;
    bool wide = true;
    bool refreshing = false;
    juce::String compactFirst, compactSecond;
    ModulationTextButton source, curve, polarity, destination, auxiliary, enabled, remove;
    ModulationSlider amount;
    juce::Label amountValue;
};

class ModulationWorkspace::ChoiceOverlay final : public juce::Component,
                                                  private juce::ListBoxModel
{
public:
    ChoiceOverlay() : list("Modulation choices", this)
    {
        setTitle("Searchable modulation selector");
        setDescription("Search and choose a modulation source or destination");
        setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);
        title.setBorderSize({});
        title.setFont(simpleTechnicalFont(defaultTokens().type.functional, true));
        search.setTextToShowWhenEmpty("SEARCH", colour(SimpleColourRole::secondaryText, this));
        search.setTitle("Search choices");
        search.setDescription("Type to filter choices");
        search.setTooltip("Type to filter this selector");
        search.onTextChange = [this] { rebuildFilter(); };
        close.setTooltip("Close selector");
        close.setTitle("Close selector");
        close.onClick = [this] { setVisible(false); };
        list.setRowHeight(34);
        list.setMultipleSelectionEnabled(false);
        list.setTitle("Filtered choices");
        list.setDescription("Available and unavailable modulation choices");
        list.setColour(juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        list.setColour(juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
        addAndMakeVisible(title);
        addAndMakeVisible(search);
        addAndMakeVisible(close);
        addAndMakeVisible(list);
        setVisible(false);
    }

    void show(juce::String heading, std::vector<DestinationOption> next,
              std::function<void(const DestinationOption&)> chosen)
    {
        title.setText(std::move(heading), juce::dontSendNotification);
        choices = std::move(next);
        onChosen = std::move(chosen);
        search.clear();
        rebuildFilter();
        setVisible(true);
        toFront(true);
        search.grabKeyboardFocus();
    }

    void setSearch(const juce::String& text)
    {
        search.setText(text, false);
        rebuildFilter();
    }

    int visibleCount() const noexcept { return static_cast<int>(filtered.size()); }

    bool chooseVisible(int visibleIndex)
    {
        if (!juce::isPositiveAndBelow(visibleIndex, static_cast<int>(filtered.size())))
            return false;
        const auto& choice = choices[static_cast<std::size_t>(filtered[visibleIndex])];
        if (!choice.available) return false;
        if (onChosen) onChosen(choice);
        setVisible(false);
        return true;
    }

    std::vector<juce::Component*> focusOrder()
    {
        return { &search, &list, &close };
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(colour(SimpleColourRole::background, this));
        g.setColour(colour(SimpleColourRole::divider, this));
        g.drawRect(getLocalBounds().reduced(1), 1);
    }

    void paintOverChildren(juce::Graphics& g) override
    {
        if (!list.hasKeyboardFocus(true)) return;
        auto bounds = list.getBounds().toFloat().reduced(2.0f);
        g.setColour(colour(SimpleColourRole::focus, this));
        const auto thickness = static_cast<float>(defaultTokens().interaction.focusRingWidth);
        g.drawLine(bounds.getX(), bounds.getY(), bounds.getRight(), bounds.getY(), thickness);
        g.drawLine(bounds.getX(), bounds.getBottom(), bounds.getRight(), bounds.getBottom(), thickness);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(12);
        auto header = area.removeFromTop(30);
        title.setBounds(header.removeFromLeft(juce::jmax(80, header.getWidth() / 2)));
        close.setBounds(header.removeFromRight(70));
        area.removeFromTop(6);
        search.setBounds(area.removeFromTop(32));
        area.removeFromTop(6);
        list.setBounds(area);
    }

    bool keyPressed(const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::escapeKey)
        {
            setVisible(false);
            return true;
        }
        return false;
    }

private:
    class ChoiceRow final : public juce::Button
    {
    public:
        ChoiceRow() : juce::Button("Modulation choice")
        {
            setWantsKeyboardFocus(false);
        }

        void setChoice(const DestinationOption& choice, bool isSelected,
                       std::function<void()> choose)
        {
            group = choice.group;
            label = choice.label;
            reason = choice.unavailableReason;
            selected = isSelected;
            setEnabled(choice.available);
            setTitle("Choose " + group + " / " + label);
            setDescription(choice.available
                ? "Choose modulation option " + group + " / " + label
                : group + " / " + label + " is unavailable. " + reason);
            setTooltip(getDescription());
            onClick = std::move(choose);
            repaint();
        }

        void paintButton(juce::Graphics& g, bool highlighted, bool down) override
        {
            g.fillAll(colour(SimpleColourRole::background, this));
            if (selected || highlighted || down)
            {
                const auto alpha = down ? 0.24f : highlighted ? 0.18f : 0.13f;
                g.setColour(colour(SimpleColourRole::accent, this).withAlpha(alpha));
                g.fillRect(getLocalBounds());
            }

            const auto available = isEnabled();
            g.setColour(colour(available ? SimpleColourRole::text
                                         : SimpleColourRole::secondaryText, this)
                            .withAlpha(available ? 1.0f : 0.55f));
            g.setFont(simpleTechnicalFont(defaultTokens().type.functional, available));
            auto area = getLocalBounds().reduced(10, 2);
            const auto groupArea = area.removeFromLeft(juce::jmin(154, area.getWidth() / 3));
            g.drawFittedText(group, groupArea, juce::Justification::centredLeft, 1);
            auto displayLabel = label;
            if (!available && reason.isNotEmpty()) displayLabel += "  /  " + reason;
            g.drawFittedText(displayLabel, area, juce::Justification::centredLeft, 1);
            g.setColour(colour(SimpleColourRole::divider, this));
            g.drawHorizontalLine(getHeight() - 1, 8.0f,
                                 static_cast<float>(getWidth() - 8));
        }

    private:
        juce::String group, label, reason;
        bool selected = false;
    };

    int getNumRows() override { return static_cast<int>(filtered.size()); }

    juce::String getNameForRow(int row) override
    {
        if (!juce::isPositiveAndBelow(row, static_cast<int>(filtered.size()))) return {};
        const auto& choice = choices[static_cast<std::size_t>(filtered[row])];
        auto name = choice.group + " / " + choice.label;
        if (!choice.available && choice.unavailableReason.isNotEmpty())
            name += " / UNAVAILABLE / " + choice.unavailableReason;
        return name;
    }

    juce::Component* refreshComponentForRow(int row, bool selected,
                                            juce::Component* existing) override
    {
        auto* component = dynamic_cast<ChoiceRow*>(existing);
        if (component == nullptr) component = new ChoiceRow();
        if (juce::isPositiveAndBelow(row, static_cast<int>(filtered.size())))
        {
            const auto visibleRow = row;
            const auto& choice = choices[static_cast<std::size_t>(filtered[row])];
            component->setChoice(choice, selected,
                                 [this, visibleRow] { chooseVisible(visibleRow); });
        }
        return component;
    }

    void paintListBoxItem(int row, juce::Graphics& g, int width, int height,
                          bool selected) override
    {
        if (!juce::isPositiveAndBelow(row, static_cast<int>(filtered.size()))) return;
        const auto& choice = choices[static_cast<std::size_t>(filtered[row])];
        if (selected)
        {
            g.setColour(colour(SimpleColourRole::accent, this).withAlpha(0.13f));
            g.fillRect(0, 0, width, height);
        }
        const auto textColour = choice.available ? SimpleColourRole::text
                                                  : SimpleColourRole::secondaryText;
        g.setColour(colour(textColour, this).withAlpha(choice.available ? 1.0f : 0.55f));
        g.setFont(simpleTechnicalFont(defaultTokens().type.functional,
                                      choice.available));
        auto area = juce::Rectangle<int>(0, 0, width, height).reduced(10, 2);
        const auto groupArea = area.removeFromLeft(juce::jmin(130, area.getWidth() / 3));
        g.drawFittedText(choice.group, groupArea, juce::Justification::centredLeft, 1);
        auto label = choice.label;
        if (!choice.available && choice.unavailableReason.isNotEmpty())
            label += "  /  " + choice.unavailableReason;
        g.drawFittedText(label, area, juce::Justification::centredLeft, 1);
        g.setColour(colour(SimpleColourRole::divider, this));
        g.drawHorizontalLine(height - 1, 8.0f, static_cast<float>(width - 8));
    }

    void listBoxItemClicked(int row, const juce::MouseEvent&) override
    {
        chooseVisible(row);
    }

    void returnKeyPressed(int row) override { chooseVisible(row); }

    void rebuildFilter()
    {
        filtered.clear();
        const auto needle = search.getText().trim().toLowerCase();
        for (int index = 0; index < static_cast<int>(choices.size()); ++index)
        {
            const auto& choice = choices[static_cast<std::size_t>(index)];
            const auto haystack = (choice.group + " " + choice.label + " "
                                   + choice.unavailableReason).toLowerCase();
            if (needle.isEmpty() || haystack.contains(needle)) filtered.push_back(index);
        }
        list.updateContent();
        if (!filtered.empty())
        {
            list.selectRow(0);
            list.scrollToEnsureRowIsOnscreen(0);
        }
        repaint();
    }

    juce::Label title;
    SimpleUIV2::SimpleFieldTextEditor search;
    ModulationTextButton close { "CLOSE" };
    juce::ListBox list;
    std::vector<DestinationOption> choices;
    std::vector<int> filtered;
    std::function<void(const DestinationOption&)> onChosen;
};

class ModulationWorkspace::CurveEditor final : public juce::Component
{
public:
    CurveEditor()
    {
        setTitle("Transfer curve editor");
        setDescription("Edit the selected modulation route transfer curve. Double-click empty space to add a point; double-click an interior point to delete it.");
        setWantsKeyboardFocus(true);
        setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);
        configureButton(nodeModeButton, "NODES", "Edit curve points and segment tension");
        configureButton(drawModeButton, "DRAW", "Draw a complete transfer curve freehand");
        configureButton(gridButton, "GRID 16x16", "Choose curve grid resolution");
        configureButton(snapButton, "SNAP ON", "Toggle curve point snapping");
        configureButton(resetSegmentButton, "RESET SEGMENT", "Reset the selected segment to linear");
        configureButton(resetPointButton, "RESET POINT", "Reset the selected point");
        configureButton(resetLinearButton, "RESET LINEAR", "Reset the complete curve");
        configureButton(undoButton, "UNDO", "Undo the previous curve gesture");
        configureButton(redoButton, "REDO", "Redo the next curve gesture");
        configureButton(deletePointButton, "DELETE POINT", "Delete the selected non-endpoint");
        nodeModeButton.setComponentID("curve-mode-nodes");
        drawModeButton.setComponentID("curve-mode-draw");
        gridButton.setComponentID("curve-grid");
        snapButton.setComponentID("curve-snap");
        undoButton.setComponentID("curve-undo");
        redoButton.setComponentID("curve-redo");
        selectionLabel.setComponentID("curve-selection");
        xLabel.setComponentID("curve-point-x");
        yLabel.setComponentID("curve-point-y");
        curveLabel.setComponentID("curve-value");
        curvatureSlider.setComponentID("curve-rail");
        resetSegmentButton.setComponentID("curve-reset-segment");
        resetPointButton.setComponentID("curve-reset-point");
        deletePointButton.setComponentID("curve-delete-point");
        resetLinearButton.setComponentID("curve-reset-linear");
        gridButton.onClick = [this]
        {
            juce::PopupMenu menu;
            for (std::size_t index = 0; index < curveGridOptions.size(); ++index)
            {
                const auto option = curveGridOptions[index];
                menu.addItem(static_cast<int>(index) + 1, gridText(option), true,
                             option == grid);
            }
            const juce::Component::SafePointer<CurveEditor> safeThis(this);
            showSimplePopupMenuAsync(menu, gridButton, juce::PopupMenu::Options(),
                [safeThis](int result)
                {
                    if (safeThis == nullptr || result <= 0) return;
                    safeThis->setGrid(curveGridOptions[static_cast<std::size_t>(result - 1)]);
                });
        };
        snapButton.onClick = [this] { setSnap(!snap); };
        nodeModeButton.onClick = [this] { setDrawMode(false); };
        drawModeButton.onClick = [this] { setDrawMode(true); };
        resetSegmentButton.onClick = [this] { resetSegment(); };
        resetPointButton.onClick = [this] { resetPoint(); };
        resetLinearButton.onClick = [this]
        {
            if (curve.points.size() > 2 && !linearResetArmed)
            {
                linearResetArmed = true;
                resetLinearButton.setButtonText("CONFIRM RESET");
                return;
            }
            resetLinear();
        };
        undoButton.onClick = [this] { undo(); };
        redoButton.onClick = [this] { redo(); };
        deletePointButton.onClick = [this] { deletePoint(); };
        curvatureSlider.setSliderStyle(juce::Slider::LinearHorizontal);
        curvatureSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        curvatureSlider.setRange(-1.0, 1.0, 0.001);
        curvatureSlider.setDoubleClickReturnValue(true, 0.0);
        curvatureSlider.setTitle("Selected segment curve");
        curvatureSlider.setDescription("Curvature of the selected segment from minus one to plus one");
        curvatureSlider.setTooltip("Selected segment curvature; double click resets to linear");
        curvatureSlider.onDragStart = [this]
        {
            sliderGesture = true;
            sliderGestureStart = curve;
        };
        curvatureSlider.onValueChange = [this]
        {
            if (updatingInspector || selectedSegment < 0) return;
            setSegmentCurvature(static_cast<float>(curvatureSlider.getValue()),
                                !sliderGesture);
        };
        curvatureSlider.onDragEnd = [this]
        {
            if (!sliderGesture) return;
            sliderGesture = false;
            if (!(curve == sliderGestureStart)) pushCurrentHistory();
            updateButtons();
        };
        selectionLabel.setBorderSize({});
        selectionLabel.setInterceptsMouseClicks(false, false);
        addAndMakeVisible(selectionLabel);
        for (auto* field : { &xLabel, &yLabel, &curveLabel })
            addAndMakeVisible(field);
        selectionLabel.setFont(simpleTechnicalFont(defaultTokens().type.functional, true));
        selectionLabel.setColour(juce::Label::textColourId,
                                 colour(SimpleColourRole::text, this));
        TR::Curves::UI::configureNumericLabel(
            xLabel, "Selected point X value", "Type an exact X position from 0 to 1");
        TR::Curves::UI::configureNumericLabel(
            yLabel, "Selected point Y value", "Type an exact Y position from 0 to 1");
        TR::Curves::UI::configureNumericLabel(
            curveLabel, "Selected segment curvature value",
            "Type an exact curvature from -1 to +1");

        xLabel.onEditorShow = [this]
        {
            xEdit.begin(xLabel.getText());
            if (auto* editor = xLabel.getCurrentTextEditor())
            {
                editor->onTextChange = [this, editor] { xEdit.update(editor->getText()); };
                editor->onReturnKey = [this] { commitPointEdit(true); };
                editor->onEscapeKey = [this] { cancelPointEdit(xLabel, xEdit); };
                editor->onFocusLost = [this] { commitPointEdit(true); };
            }
        };
        xLabel.onEditorHide = [this]
        {
            if (xEdit.isActive()) commitPointEdit(true);
        };
        yLabel.onEditorShow = [this]
        {
            yEdit.begin(yLabel.getText());
            if (auto* editor = yLabel.getCurrentTextEditor())
            {
                editor->onTextChange = [this, editor] { yEdit.update(editor->getText()); };
                editor->onReturnKey = [this] { commitPointEdit(false); };
                editor->onEscapeKey = [this] { cancelPointEdit(yLabel, yEdit); };
                editor->onFocusLost = [this] { commitPointEdit(false); };
            }
        };
        yLabel.onEditorHide = [this]
        {
            if (yEdit.isActive()) commitPointEdit(false);
        };
        curveLabel.setTitle("Selected segment curvature value");
        curveLabel.setTooltip("Click or press Enter to type a curvature from -1 to +1");
        curveLabel.onEditorShow = [this]
        {
            curveEdit.begin(curveLabel.getText());
            if (auto* editor = curveLabel.getCurrentTextEditor())
            {
                editor->onTextChange = [this, editor]
                {
                    curveEdit.update(editor->getText());
                };
                editor->onReturnKey = [this] { commitCurveEdit(); };
                editor->onEscapeKey = [this] { cancelCurveEdit(); };
                editor->onFocusLost = [this] { commitCurveEdit(); };
            }
        };
        curveLabel.onEditorHide = [this]
        {
            if (curveEdit.isActive()) commitCurveEdit();
        };
        for (auto* button : { &nodeModeButton, &drawModeButton,
                              &gridButton, &snapButton, &resetSegmentButton,
                              &resetPointButton,
                              &resetLinearButton, &undoButton, &redoButton,
                              &deletePointButton })
            addAndMakeVisible(button);
        addAndMakeVisible(curvatureSlider);
        rebuildLut();
    }

    void begin(const Curve& next, juce::String context)
    {
        curve = next;
        routeContext = std::move(context);
        selectedPoint = curve.points.empty() ? -1 : 0;
        selectedSegment = curve.points.size() > 1 ? 0 : -1;
        hoveredSegment = -1;
        editHistory.reset(curve);
        linearResetArmed = false;
        resetLinearButton.setButtonText("RESET LINEAR");
        rebuildLut();
        updateInspector();
        updateButtons();
    }

    bool addPoint(float x, float y)
    {
        if (curve.points.size() >= maxCurvePointCount) return false;
        x = snapValue(x, true);
        y = snapValue(y, false);
        if (x <= 0.0f || x >= 1.0f) return false;
        const auto found = std::lower_bound(curve.points.begin(), curve.points.end(), x,
            [](const CurvePoint& point, float value) { return point.x < value; });
        if (found != curve.points.end() && std::abs(found->x - x) < 1.0e-5f) return false;
        if (found != curve.points.begin() && std::abs((found - 1)->x - x) < 1.0e-5f) return false;
        selectedPoint = static_cast<int>(std::distance(curve.points.begin(), found));
        auto next = curve;
        next.points.insert(next.points.begin() + selectedPoint, { x, y, 0.0f });
        selectedSegment = juce::jlimit(0, static_cast<int>(next.points.size()) - 2,
                                       selectedPoint);
        commit(next, true);
        return true;
    }

    bool movePoint(float x, float y, bool applySnap = true)
    {
        if (!juce::isPositiveAndBelow(selectedPoint,
                                      static_cast<int>(curve.points.size()))) return false;
        auto next = curve;
        auto& point = next.points[static_cast<std::size_t>(selectedPoint)];
        if (applySnap) y = snapValue(y, false);
        else y = juce::jlimit(0.0f, 1.0f, y);
        if (selectedPoint == 0) x = 0.0f;
        else if (selectedPoint == static_cast<int>(next.points.size()) - 1) x = 1.0f;
        else
        {
            if (applySnap) x = snapValue(x, true);
            else x = juce::jlimit(0.0f, 1.0f, x);
            x = juce::jlimit(next.points[static_cast<std::size_t>(selectedPoint - 1)].x + 1.0e-4f,
                             next.points[static_cast<std::size_t>(selectedPoint + 1)].x - 1.0e-4f,
                             x);
        }
        point.x = x;
        point.y = juce::jlimit(0.0f, 1.0f, y);
        commit(next, true);
        return true;
    }

    bool setPointExact(float x, float y)
    {
        return movePoint(x, y, false);
    }

    bool deletePoint()
    {
        if (selectedPoint <= 0
            || selectedPoint >= static_cast<int>(curve.points.size()) - 1) return false;
        auto next = curve;
        next.points.erase(next.points.begin() + selectedPoint);
        selectedPoint = juce::jlimit(0, static_cast<int>(next.points.size()) - 1,
                                     selectedPoint - 1);
        selectedSegment = juce::jlimit(0, static_cast<int>(next.points.size()) - 2,
                                       selectedPoint);
        commit(next, true);
        return true;
    }

    bool doubleClickAt(float x01, float y01)
    {
        if (canvas.isEmpty()) return false;
        const auto x = static_cast<float>(canvas.getX())
                     + juce::jlimit(0.0f, 1.0f, x01) * canvas.getWidth();
        const auto y = static_cast<float>(canvas.getBottom())
                     - juce::jlimit(0.0f, 1.0f, y01) * canvas.getHeight();
        return handleDoubleClick(x, y);
    }

    bool selectSegment(int index)
    {
        if (!juce::isPositiveAndBelow(index,
                                      static_cast<int>(curve.points.size()) - 1)) return false;
        selectedSegment = index;
        selectedPoint = -1;
        rebuildDisplayPaths();
        updateInspector();
        updateButtons();
        repaint(canvas.expanded(10));
        return true;
    }

    void commitCurveEdit()
    {
        if (!curveEdit.isActive() || selectedSegment < 0) return;
        const auto token = curveEdit.pendingValue().retainCharacters("-0123456789.");
        if (!token.containsAnyOf("0123456789"))
        {
            cancelCurveEdit();
            return;
        }
        setSegmentCurvature(static_cast<float>(token.getDoubleValue()), true);
        curveEdit.confirm({}, [](const juce::String&) { return true; });
        curveLabel.setText(token, juce::dontSendNotification);
        curveLabel.hideEditor(true);
    }

    void commitPointEdit(bool horizontal)
    {
        auto& edit = horizontal ? xEdit : yEdit;
        auto& label = horizontal ? xLabel : yLabel;
        if (!edit.isActive()
            || !juce::isPositiveAndBelow(selectedPoint,
                                          static_cast<int>(curve.points.size()))) return;
        if (horizontal && (selectedPoint == 0
            || selectedPoint == static_cast<int>(curve.points.size()) - 1))
        {
            cancelPointEdit(label, edit);
            return;
        }

        auto token = edit.pendingValue().retainCharacters("-+0123456789.,").replace(",", ".");
        const auto value = static_cast<float>(token.getDoubleValue());
        if (!token.containsAnyOf("0123456789") || !std::isfinite(value)
            || value < 0.0f || value > 1.0f)
        {
            cancelPointEdit(label, edit);
            return;
        }

        const auto point = curve.points[static_cast<std::size_t>(selectedPoint)];
        setPointExact(horizontal ? value : point.x, horizontal ? point.y : value);
        edit.confirm({}, [](const juce::String&) { return true; });
        label.hideEditor(true);
        updateInspector();
    }

    void cancelPointEdit(juce::Label& label, SimpleUIV2::SimpleTextEditContract& edit)
    {
        if (!edit.isActive()) return;
        label.setText(edit.cancel(), juce::dontSendNotification);
        label.hideEditor(false);
        updateInspector();
    }

    void cancelCurveEdit()
    {
        if (!curveEdit.isActive()) return;
        const auto original = curveEdit.cancel();
        curveLabel.setText(original, juce::dontSendNotification);
        curveLabel.hideEditor(false);
    }

    bool setSegmentCurvature(float value, bool addHistory = true)
    {
        if (!juce::isPositiveAndBelow(selectedSegment,
                                      static_cast<int>(curve.points.size()) - 1)) return false;
        auto next = curve;
        next.points[static_cast<std::size_t>(selectedSegment)].curvature =
            juce::jlimit(-1.0f, 1.0f, value);
        if (next == curve) return false;
        curve = std::move(next);
        if (addHistory) pushCurrentHistory();
        publish();
        return true;
    }

    bool resetSegment()
    {
        return setSegmentCurvature(0.0f, true);
    }

    bool resetPoint()
    {
        if (!juce::isPositiveAndBelow(selectedPoint,
                                      static_cast<int>(curve.points.size()))) return false;
        auto next = curve;
        auto& point = next.points[static_cast<std::size_t>(selectedPoint)];
        if (selectedPoint == 0) point.y = 0.0f;
        else if (selectedPoint == static_cast<int>(next.points.size()) - 1) point.y = 1.0f;
        else
        {
            const auto& left = next.points[static_cast<std::size_t>(selectedPoint - 1)];
            const auto& right = next.points[static_cast<std::size_t>(selectedPoint + 1)];
            const auto amount = (point.x - left.x) / (right.x - left.x);
            point.y = left.y + amount * (right.y - left.y);
        }
        commit(next, true);
        return true;
    }

    void resetLinear()
    {
        linearResetArmed = false;
        resetLinearButton.setButtonText("RESET LINEAR");
        commit(makeLinearCurve(), true);
    }

    bool undo()
    {
        const auto* restored = editHistory.undo();
        if (restored == nullptr) return false;
        curve = *restored;
        if (selectedPoint >= 0)
            selectedPoint = juce::jlimit(0, static_cast<int>(curve.points.size()) - 1,
                                         selectedPoint);
        selectedSegment = juce::jlimit(0, static_cast<int>(curve.points.size()) - 2,
                                       selectedSegment);
        publish();
        return true;
    }

    bool redo()
    {
        const auto* restored = editHistory.redo();
        if (restored == nullptr) return false;
        curve = *restored;
        if (selectedPoint >= 0)
            selectedPoint = juce::jlimit(0, static_cast<int>(curve.points.size()) - 1,
                                         selectedPoint);
        selectedSegment = juce::jlimit(0, static_cast<int>(curve.points.size()) - 2,
                                       selectedSegment);
        publish();
        return true;
    }

    void setSnap(bool enabled)
    {
        snap = enabled;
        snapButton.setButtonText(snap ? "SNAP ON" : "SNAP OFF");
    }

    bool snapEnabled() const noexcept { return snap; }

    void setGrid(CurveGrid next)
    {
        grid = next;
        gridButton.setButtonText(gridText(grid));
        repaint(canvas);
    }

    CurveGrid currentGrid() const noexcept { return grid; }

    std::vector<juce::Component*> focusOrder()
    {
        return { this, &gridButton, &snapButton, &xLabel, &yLabel, &curveLabel,
                 &curvatureSlider,
                 &resetSegmentButton, &resetPointButton,
                 &deletePointButton, &resetLinearButton,
                 &undoButton, &redoButton };
    }

    std::function<void(const Curve&)> onCurveChanged;
    std::function<void()> onDone;

    void lookAndFeelChanged() override
    {
        for (auto* label : { &xLabel, &yLabel, &curveLabel })
            label->setColour(juce::Label::textColourId,
                             colour(SimpleColourRole::secondaryText, this));
        selectionLabel.setColour(juce::Label::textColourId,
                                 colour(SimpleColourRole::text, this));
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(colour(SimpleColourRole::background, this));
        TR::Curves::UI::paintNumericField(g, *this, xLabel);
        TR::Curves::UI::paintNumericField(g, *this, yLabel);
        TR::Curves::UI::paintNumericField(g, *this, curveLabel);
        g.setColour(colour(SimpleColourRole::divider, this));
        g.drawRect(bodyArea, 1);
        g.drawVerticalLine(inspectorArea.getX(), static_cast<float>(bodyArea.getY()),
                           static_cast<float>(bodyArea.getBottom()));
        const auto [columns, rows] = gridDimensions(grid);
        for (int x = 1; x < columns; ++x)
        {
            const auto major = columns <= 8 || x % 8 == 0;
            const auto px = static_cast<float>(canvas.getX())
                          + static_cast<float>(canvas.getWidth() * x)
                            / static_cast<float>(columns);
            g.setColour(colour(SimpleColourRole::divider, this)
                            .withAlpha(major ? 0.52f : 0.20f));
            g.drawLine(px, static_cast<float>(canvas.getY()), px,
                       static_cast<float>(canvas.getBottom()), 1.0f);
        }
        for (int y = 1; y < rows; ++y)
        {
            const auto major = rows <= 8 || y % 8 == 0;
            const auto py = static_cast<float>(canvas.getY())
                          + static_cast<float>(canvas.getHeight() * y)
                            / static_cast<float>(rows);
            g.setColour(colour(SimpleColourRole::divider, this)
                            .withAlpha(major ? 0.52f : 0.20f));
            g.drawLine(static_cast<float>(canvas.getX()), py,
                       static_cast<float>(canvas.getRight()), py, 1.0f);
        }

        const auto curveRail = curvatureSlider.getBounds().toFloat().reduced(8.0f, 0.0f);
        g.setColour(colour(SimpleColourRole::divider, this));
        g.drawHorizontalLine(juce::roundToInt(curveRail.getCentreY()),
                             curveRail.getX(), curveRail.getRight());
        g.setColour(colour(SimpleColourRole::secondaryText, this).withAlpha(0.55f));
        g.drawVerticalLine(juce::roundToInt(curveRail.getCentreX()),
                           curveRail.getY() + 5.0f, curveRail.getBottom() - 5.0f);

        g.setColour(colour(SimpleColourRole::accent, this));
        g.strokePath(curvePath, juce::PathStrokeType(2.0f));

        if (!selectedSegmentPath.isEmpty())
        {
            g.setColour(colour(SimpleColourRole::focus, this));
            g.strokePath(selectedSegmentPath, juce::PathStrokeType(3.0f));
        }

        const auto drawHandle = [this, &g](const juce::Path& handle, bool selected)
        {
            if (handle.isEmpty()) return;
            g.setColour(colour(selected ? SimpleColourRole::focus
                                        : SimpleColourRole::accent, this));
            g.fillPath(handle);
            g.setColour(colour(SimpleColourRole::background, this));
            g.strokePath(handle, juce::PathStrokeType(1.0f));
        };
        if (hoveredSegment >= 0 && hoveredSegment != selectedSegment)
            drawHandle(hoveredHandlePath, false);
        if (selectedSegment >= 0) drawHandle(selectedHandlePath, true);

        for (int index = 0; index < static_cast<int>(curve.points.size()); ++index)
        {
            const auto& point = curve.points[static_cast<std::size_t>(index)];
            const auto x = static_cast<float>(canvas.getX()) + point.x * canvas.getWidth();
            const auto y = static_cast<float>(canvas.getBottom()) - point.y * canvas.getHeight();
            const auto selected = index == selectedPoint;
            g.setColour(selected ? colour(SimpleColourRole::focus, this)
                                 : colour(SimpleColourRole::text, this));
            g.fillEllipse(x - (selected ? 6.0f : 4.0f), y - (selected ? 6.0f : 4.0f),
                          selected ? 12.0f : 8.0f, selected ? 12.0f : 8.0f);
            g.setColour(colour(SimpleColourRole::background, this));
            g.drawEllipse(x - (selected ? 6.0f : 4.0f), y - (selected ? 6.0f : 4.0f),
                          selected ? 12.0f : 8.0f, selected ? 12.0f : 8.0f, 1.0f);
        }

        drawHorizontalFocus(g, *this);
    }

    void resized() override
    {
        using SharedLayout = TR::Curves::UI::CurveEditorLayout;
        auto area = getLocalBounds();
        auto toolbar = area.removeFromTop(SharedLayout::toolbarHeight);
        layoutToolbar(toolbar);
        bodyArea = area.removeFromTop(SharedLayout::bodyHeight);
        auto canvasCell = bodyArea.removeFromLeft(SharedLayout::canvasWidth);
        inspectorArea = bodyArea;
        bodyArea = canvasCell.getUnion(inspectorArea);
        canvas = canvasCell.reduced(SharedLayout::plotSafeInset);
        layoutInspector(inspectorArea.reduced(12), false);
        contextArea = {};
        rebuildDisplayPaths();
    }

    void mouseDoubleClick(const juce::MouseEvent& event) override
    {
        if (!canvas.contains(event.getPosition())) return;
        handleDoubleClick(event.position.x, event.position.y);
    }

    bool handleDoubleClick(float x, float y)
    {
        const auto point = nearestPoint(x, y);
        if (point >= 0)
        {
            selectedPoint = point;
            selectedSegment = juce::jlimit(0, static_cast<int>(curve.points.size()) - 2,
                                           point);
            rebuildDisplayPaths();
            updateInspector();
            updateButtons();
            repaint(canvas.expanded(10));
            if (point == 0 || point == static_cast<int>(curve.points.size()) - 1)
                return false;
            return deletePoint();
        }

        const auto handle = nearestSegmentHandle(x, y);
        if (handle >= 0)
        {
            selectSegment(handle);
            return resetSegment();
        }
        return addPoint(normalisedX(x), normalisedY(y));
    }

    void mouseMove(const juce::MouseEvent& event) override
    {
        const auto next = canvas.contains(event.getPosition())
                        ? nearestSegment(event.position.x, event.position.y) : -1;
        if (next == hoveredSegment) return;
        hoveredSegment = next;
        rebuildHandlePaths();
        setMouseCursor(next >= 0 ? juce::MouseCursor::DraggingHandCursor
                                 : juce::MouseCursor::NormalCursor);
        repaint(canvas.expanded(10));
    }

    void mouseExit(const juce::MouseEvent&) override
    {
        if (hoveredSegment < 0) return;
        hoveredSegment = -1;
        rebuildHandlePaths();
        repaint(canvas.expanded(10));
    }

    void mouseDown(const juce::MouseEvent& event) override
    {
        if (!canvas.contains(event.getPosition())) return;
        grabKeyboardFocus();
        if (drawMode)
        {
            drawing.clear();
            drawing.push_back({ 0.0f, snapValue(normalisedY(event.position.y), false), 0.0f });
            appendDrawPoint(event.position);
            drawingGesture = true;
            return;
        }
        const auto x = event.position.x;
        const auto y = event.position.y;
        auto handle = nearestSegmentHandle(x, y);
        selectedPoint = nearestPoint(x, y);
        if (handle < 0 && event.mods.isAltDown() && selectedPoint < 0)
            handle = segmentAt(normalisedX(x));
        curvatureDrag = handle >= 0;
        if (curvatureDrag)
        {
            selectedSegment = handle;
            selectedPoint = -1;
            rebuildDisplayPaths();
        }
        else if (selectedPoint < 0)
        {
            const auto segment = nearestSegment(x, y);
            if (segment >= 0)
            {
                selectSegment(segment);
                return;
            }
            return;
        }
        else
        {
            selectedSegment = selectedPoint < static_cast<int>(curve.points.size()) - 1
                            ? selectedPoint : selectedPoint - 1;
        }
        rebuildDisplayPaths();
        dragStart = event.position;
        gestureStart = curve;
        startCurvature = curve.points[static_cast<std::size_t>(selectedSegment)].curvature;
        dragging = true;
        updateInspector();
        updateButtons();
        repaint(canvas.expanded(10));
    }

    void mouseDrag(const juce::MouseEvent& event) override
    {
        if (drawMode && drawingGesture)
        {
            appendDrawPoint(event.position);
            repaint(canvas.expanded(10));
            return;
        }
        if (!dragging || (selectedPoint < 0 && !curvatureDrag)) return;
        auto next = curve;
        if (curvatureDrag)
        {
            auto& segment = next.points[static_cast<std::size_t>(selectedSegment)];
            const auto scale = event.mods.isShiftDown() ? 400.0f : 110.0f;
            segment.curvature = juce::jlimit(-1.0f, 1.0f,
                startCurvature + (dragStart.y - event.position.y) / scale);
        }
        else
        {
            auto& point = next.points[static_cast<std::size_t>(selectedPoint)];
            auto x = normalisedX(event.position.x);
            auto y = normalisedY(event.position.y);
            const auto useSnap = snap != event.mods.isShiftDown();
            if (useSnap)
            {
                const auto [columns, rows] = gridDimensions(grid);
                x = std::round(x * columns) / static_cast<float>(columns);
                y = std::round(y * rows) / static_cast<float>(rows);
            }
            if (selectedPoint == 0) x = 0.0f;
            else if (selectedPoint == static_cast<int>(next.points.size()) - 1) x = 1.0f;
            else x = juce::jlimit(next.points[static_cast<std::size_t>(selectedPoint - 1)].x + 1.0e-4f,
                                  next.points[static_cast<std::size_t>(selectedPoint + 1)].x - 1.0e-4f,
                                  x);
            point.x = x;
            point.y = y;
        }
        curve = std::move(next);
        rebuildLut();
        updateInspector();
        if (onCurveChanged) onCurveChanged(curve);
        repaint(canvas.expanded(10));
    }

    void mouseUp(const juce::MouseEvent&) override
    {
        if (drawMode && drawingGesture)
        {
            drawingGesture = false;
            if (!drawing.empty())
            {
                const auto finalY = drawing.back().y;
                if (drawing.back().x < 1.0f)
                    drawing.push_back({ 1.0f, finalY, 0.0f });
                Curve next;
                next.points = drawing;
                selectedPoint = static_cast<int>(next.points.size()) - 1;
                selectedSegment = juce::jmax(0, selectedPoint - 1);
                commit(std::move(next), true);
            }
            drawing.clear();
            return;
        }
        if (!dragging) return;
        dragging = false;
        if (!(curve == gestureStart)) pushCurrentHistory();
        updateInspector();
        updateButtons();
    }

    bool keyPressed(const juce::KeyPress& key) override
    {
        if (key.getKeyCode() == juce::KeyPress::tabKey)
        {
            if (selectedPoint >= 0 && !key.getModifiers().isShiftDown())
            {
                selectedSegment = juce::jlimit(0, static_cast<int>(curve.points.size()) - 2,
                                               selectedPoint);
                selectedPoint = -1;
                rebuildDisplayPaths();
                updateInspector();
                repaint(canvas.expanded(10));
                return true;
            }
            if (selectedPoint < 0 && key.getModifiers().isShiftDown())
            {
                selectedPoint = juce::jlimit(0, static_cast<int>(curve.points.size()) - 1,
                                             selectedSegment);
                updateInspector();
                repaint(canvas.expanded(10));
                return true;
            }
            return false;
        }
        if (key.getModifiers().isCommandDown() && key.getKeyCode() == 'Z')
            return key.getModifiers().isShiftDown() ? redo() : undo();
        if (key.getModifiers().isCommandDown() && key.getKeyCode() == 'Y')
            return redo();
        if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)
            return deletePoint();
        if (key == juce::KeyPress::escapeKey)
        {
            if (onDone) onDone();
            return true;
        }
        const auto delta = key.getModifiers().isShiftDown() ? 0.002f : 0.01f;
        if (selectedPoint < 0
            && juce::isPositiveAndBelow(selectedSegment,
                                        static_cast<int>(curve.points.size()) - 1))
        {
            const auto curvature = curve.points[static_cast<std::size_t>(selectedSegment)].curvature;
            if (key.getKeyCode() == juce::KeyPress::upKey)
                return setSegmentCurvature(curvature + delta, true);
            if (key.getKeyCode() == juce::KeyPress::downKey)
                return setSegmentCurvature(curvature - delta, true);
            if (key.getKeyCode() == juce::KeyPress::leftKey)
                return selectSegment(juce::jmax(0, selectedSegment - 1));
            if (key.getKeyCode() == juce::KeyPress::rightKey)
                return selectSegment(juce::jmin(static_cast<int>(curve.points.size()) - 2,
                                                selectedSegment + 1));
            if (key == juce::KeyPress::returnKey)
            {
                curveLabel.showEditor();
                return true;
            }
            return false;
        }
        if (!juce::isPositiveAndBelow(selectedPoint, static_cast<int>(curve.points.size())))
            return false;
        auto point = curve.points[static_cast<std::size_t>(selectedPoint)];
        if (key == juce::KeyPress::returnKey)
        {
            (xLabel.isEnabled() ? xLabel : yLabel).showEditor();
            return true;
        }
        if (key.getKeyCode() == juce::KeyPress::leftKey) return movePoint(point.x - delta, point.y);
        if (key.getKeyCode() == juce::KeyPress::rightKey) return movePoint(point.x + delta, point.y);
        if (key.getKeyCode() == juce::KeyPress::upKey) return movePoint(point.x, point.y + delta);
        if (key.getKeyCode() == juce::KeyPress::downKey) return movePoint(point.x, point.y - delta);
        return false;
    }

private:
    void configureButton(ModulationTextButton& button, const juce::String& text,
                         const juce::String& tooltip)
    {
        button.setButtonText(text);
        button.setTitle(text);
        button.setDescription(tooltip);
        button.setTooltip(tooltip);
    }

    void layoutToolbar(juce::Rectangle<int> area)
    {
        using SharedLayout = TR::Curves::UI::CurveEditorLayout;
        auto canvasTools = area.removeFromLeft(SharedLayout::canvasWidth);
        auto history = area;
        auto centred = [](juce::Rectangle<int> bounds)
        {
            return bounds.withSizeKeepingCentre(bounds.getWidth(),
                                                SharedLayout::controlHeight);
        };
        constexpr int gridWidth = 104;
        constexpr int snapWidth = 94;
        nodeModeButton.setBounds(centred(canvasTools.removeFromLeft(82)));
        canvasTools.removeFromLeft(6);
        drawModeButton.setBounds(centred(canvasTools.removeFromLeft(82)));
        snapButton.setBounds(centred(canvasTools.removeFromRight(snapWidth)));
        canvasTools.removeFromRight(SharedLayout::controlGap);
        gridButton.setBounds(centred(canvasTools.removeFromRight(gridWidth)));
        const auto historyWidth = (history.getWidth() - SharedLayout::controlGap) / 2;
        undoButton.setBounds(centred(history.removeFromLeft(historyWidth)));
        history.removeFromLeft(SharedLayout::controlGap);
        redoButton.setBounds(centred(history));
    }

    void layoutInspector(juce::Rectangle<int> area, bool compact)
    {
        constexpr int gap = TR::Curves::UI::CurveEditorLayout::controlGap;
        if (!compact)
        {
            selectionLabel.setBounds(area.removeFromTop(34));
            area.removeFromTop(10);
            auto coordinates = area.removeFromTop(34);
            xLabel.setBounds(coordinates.removeFromLeft((coordinates.getWidth() - gap) / 2));
            coordinates.removeFromLeft(gap);
            yLabel.setBounds(coordinates);
            area.removeFromTop(gap);
            auto curveRow = area.removeFromTop(34);
            curveLabel.setBounds(curveRow.removeFromRight(88));
            curvatureSlider.setBounds(curveRow);
            constexpr int actionHeight = 34;
            constexpr int actionCount = 4;
            auto actions = area.removeFromBottom(actionHeight * actionCount
                                                  + gap * (actionCount - 1));
            for (auto* button : { &resetSegmentButton, &resetPointButton,
                                  &deletePointButton, &resetLinearButton })
            {
                button->setBounds(actions.removeFromTop(actionHeight));
                actions.removeFromTop(juce::jmin(gap, actions.getHeight()));
            }
            return;
        }

        selectionLabel.setBounds(area.removeFromTop(22));
        auto coordinates = area.removeFromTop(28);
        xLabel.setBounds(coordinates.removeFromLeft((coordinates.getWidth() - gap) / 2));
        coordinates.removeFromLeft(gap);
        yLabel.setBounds(coordinates);
        area.removeFromTop(gap);
        auto curveRow = area.removeFromTop(30);
        curveLabel.setBounds(curveRow.removeFromRight(82));
        curvatureSlider.setBounds(curveRow);
        area.removeFromTop(gap);
        const auto buttonWidth = (area.getWidth() - gap * 3) / 4;
        for (auto* button : { &resetSegmentButton, &resetPointButton,
                              &deletePointButton, &resetLinearButton })
        {
            button->setBounds(area.removeFromLeft(buttonWidth));
            area.removeFromLeft(juce::jmin(gap, area.getWidth()));
        }
    }

    float snapValue(float value, bool horizontal) const
    {
        value = juce::jlimit(0.0f, 1.0f, value);
        if (!snap) return value;
        const auto [columns, rows] = gridDimensions(grid);
        const auto divisions = horizontal ? columns : rows;
        return std::round(value * divisions) / static_cast<float>(divisions);
    }

    void setDrawMode(bool enabled)
    {
        drawMode = enabled;
        drawingGesture = false;
        drawing.clear();
        nodeModeButton.setToggleState(!drawMode, juce::dontSendNotification);
        drawModeButton.setToggleState(drawMode, juce::dontSendNotification);
        setMouseCursor(drawMode ? juce::MouseCursor::CrosshairCursor
                                : juce::MouseCursor::NormalCursor);
        repaint(canvas.expanded(10));
    }

    void appendDrawPoint(juce::Point<float> position)
    {
        auto x = snapValue(normalisedX(position.x), true);
        const auto y = snapValue(normalisedY(position.y), false);
        if (!drawing.empty())
        {
            if (x <= drawing.back().x + 1.0e-4f) return;
            if (drawing.size() >= maxCurvePointCount - 1) return;
        }
        x = juce::jlimit(0.0f, 1.0f, x);
        drawing.push_back({ x, y, 0.0f });
    }

    float normalisedX(float x) const
    {
        return curveViewport().normalisedX(x);
    }

    float normalisedY(float y) const
    {
        return curveViewport().normalisedY(y);
    }

    juce::Point<float> segmentHandlePosition(int segment) const
    {
        if (!juce::isPositiveAndBelow(segment,
                                      static_cast<int>(curve.points.size()) - 1)) return {};
        const auto& left = curve.points[static_cast<std::size_t>(segment)];
        const auto& right = curve.points[static_cast<std::size_t>(segment + 1)];
        const auto x01 = 0.5f * (left.x + right.x);
        return { static_cast<float>(canvas.getX()) + x01 * canvas.getWidth(),
                 static_cast<float>(canvas.getBottom())
                     - lut.evaluate(x01) * canvas.getHeight() };
    }

    int nearestSegmentHandle(float x, float y) const
    {
        auto best = -1;
        auto bestDistance = 12.0f * 12.0f;
        for (int segment = 0; segment + 1 < static_cast<int>(curve.points.size()); ++segment)
        {
            const auto handle = segmentHandlePosition(segment);
            const auto distance = (x - handle.x) * (x - handle.x)
                                + (y - handle.y) * (y - handle.y);
            if (distance < bestDistance)
            {
                bestDistance = distance;
                best = segment;
            }
        }
        return best;
    }

    int nearestSegment(float x, float y) const
    {
        if (!canvas.contains(juce::roundToInt(x), juce::roundToInt(y))) return -1;
        const auto x01 = normalisedX(x);
        const auto segment = segmentAt(x01);
        if (segment < 0) return -1;
        const auto curveY = static_cast<float>(canvas.getBottom())
                          - lut.evaluate(x01) * canvas.getHeight();
        return std::abs(curveY - y) <= 12.0f ? segment : -1;
    }

    int nearestPoint(float x, float y) const
    {
        return curveViewport().nearestPoint(curve, { x, y }, 12.0f);
    }

    int segmentAt(float x) const
    {
        return TR::Curves::UI::CurveViewport::segmentAt(curve, x);
    }

    TR::Curves::UI::CurveViewport curveViewport() const noexcept
    {
        return { canvas };
    }

    void updateInspector()
    {
        updatingInspector = true;
        const auto pointAvailable = juce::isPositiveAndBelow(
            selectedPoint, static_cast<int>(curve.points.size()));
        const auto segmentAvailable = juce::isPositiveAndBelow(
            selectedSegment, static_cast<int>(curve.points.size()) - 1);
        if (juce::isPositiveAndBelow(selectedSegment,
                                     static_cast<int>(curve.points.size()) - 1))
        {
            const auto& point = curve.points[static_cast<std::size_t>(selectedSegment)];
            curvatureSlider.setValue(point.curvature, juce::dontSendNotification);
            if (!curveLabel.isBeingEdited())
                curveLabel.setText("CURVE " + juce::String(point.curvature, 3),
                                   juce::dontSendNotification);
        }
        else
        {
            selectionLabel.setText("SEGMENT --", juce::dontSendNotification);
            curvatureSlider.setValue(0.0, juce::dontSendNotification);
            if (!curveLabel.isBeingEdited())
                curveLabel.setText("CURVE --", juce::dontSendNotification);
        }

        if (pointAvailable)
        {
            const auto& point = curve.points[static_cast<std::size_t>(selectedPoint)];
            const auto outgoing = selectedPoint < static_cast<int>(curve.points.size()) - 1
                ? "   OUT " + juce::String(selectedPoint + 1) + " -> "
                    + juce::String(selectedPoint + 2)
                : juce::String("   ENDPOINT");
            selectionLabel.setText("POINT " + juce::String(selectedPoint + 1) + " / "
                                       + juce::String(curve.points.size()) + outgoing,
                                   juce::dontSendNotification);
            if (!xLabel.isBeingEdited())
                xLabel.setText("X " + juce::String(point.x, 3),
                               juce::dontSendNotification);
            if (!yLabel.isBeingEdited())
                yLabel.setText("Y " + juce::String(point.y, 3),
                               juce::dontSendNotification);
        }
        else
        {
            selectionLabel.setText(segmentAvailable
                ? "OUT SEGMENT " + juce::String(selectedSegment + 1) + " -> "
                    + juce::String(selectedSegment + 2)
                : "NO SELECTION", juce::dontSendNotification);
            if (!xLabel.isBeingEdited())
                xLabel.setText("X --", juce::dontSendNotification);
            if (!yLabel.isBeingEdited())
                yLabel.setText("Y --", juce::dontSendNotification);
        }

        const auto endpoint = pointAvailable
            && (selectedPoint == 0
                || selectedPoint == static_cast<int>(curve.points.size()) - 1);
        xLabel.setEnabled(pointAvailable && !endpoint);
        yLabel.setEnabled(pointAvailable);
        curveLabel.setEnabled(segmentAvailable);
        curvatureSlider.setEnabled(segmentAvailable);
        updatingInspector = false;
        setDescription(selectionLabel.getText() + ". " + curveLabel.getText()
                       + ". Double click adds a point; drag the diamond to curve the segment.");
    }

    void commit(Curve next, bool addHistory)
    {
        if (next == curve) return;
        curve = std::move(next);
        if (addHistory) pushCurrentHistory();
        publish();
    }

    void pushCurrentHistory()
    {
        editHistory.push(curve);
    }

    void publish()
    {
        linearResetArmed = false;
        resetLinearButton.setButtonText("RESET LINEAR");
        rebuildLut();
        updateInspector();
        updateButtons();
        if (onCurveChanged) onCurveChanged(curve);
        repaint();
    }

    void rebuildLut()
    {
        ValidationReport report;
        if (!Runtime::compileCurve(curve, lut, &report))
            Runtime::compileCurve(makeLinearCurve(), lut);
        rebuildDisplayPaths();
    }

    void rebuildHandlePaths()
    {
        const auto rebuildHandle = [this](juce::Path& path, int segment, float radius)
        {
            path.clear();
            if (!juce::isPositiveAndBelow(segment,
                                          static_cast<int>(curve.points.size()) - 1)) return;
            const auto centre = segmentHandlePosition(segment);
            path.startNewSubPath(centre.x, centre.y - radius);
            path.lineTo(centre.x + radius, centre.y);
            path.lineTo(centre.x, centre.y + radius);
            path.lineTo(centre.x - radius, centre.y);
            path.closeSubPath();
        };
        rebuildHandle(selectedHandlePath, selectedSegment, 7.0f);
        rebuildHandle(hoveredHandlePath, hoveredSegment, 5.5f);
    }

    void rebuildDisplayPaths()
    {
        curvePath.clear();
        selectedSegmentPath.clear();
        if (canvas.isEmpty())
        {
            rebuildHandlePaths();
            return;
        }

        const auto samples = juce::jmax(2, juce::jmin(512, canvas.getWidth()));
        for (int index = 0; index < samples; ++index)
        {
            const auto x01 = static_cast<float>(index) / static_cast<float>(samples - 1);
            const auto x = static_cast<float>(canvas.getX()) + x01 * canvas.getWidth();
            const auto y = static_cast<float>(canvas.getBottom())
                         - lut.evaluate(x01) * canvas.getHeight();
            if (index == 0) curvePath.startNewSubPath(x, y);
            else curvePath.lineTo(x, y);
        }

        if (juce::isPositiveAndBelow(selectedSegment,
                                     static_cast<int>(curve.points.size()) - 1))
        {
            const auto& left = curve.points[static_cast<std::size_t>(selectedSegment)];
            const auto& right = curve.points[static_cast<std::size_t>(selectedSegment + 1)];
            constexpr int selectedSamples = 64;
            for (int sample = 0; sample < selectedSamples; ++sample)
            {
                const auto amount = static_cast<float>(sample)
                                  / static_cast<float>(selectedSamples - 1);
                const auto x01 = left.x + amount * (right.x - left.x);
                const auto x = static_cast<float>(canvas.getX()) + x01 * canvas.getWidth();
                const auto y = static_cast<float>(canvas.getBottom())
                             - lut.evaluate(x01) * canvas.getHeight();
                if (sample == 0) selectedSegmentPath.startNewSubPath(x, y);
                else selectedSegmentPath.lineTo(x, y);
            }
        }
        rebuildHandlePaths();
    }

    void updateButtons()
    {
        undoButton.setEnabled(editHistory.canUndo());
        redoButton.setEnabled(editHistory.canRedo());
        const auto removable = selectedPoint > 0
            && selectedPoint < static_cast<int>(curve.points.size()) - 1;
        deletePointButton.setEnabled(removable);
        resetPointButton.setEnabled(selectedPoint >= 0);
        resetSegmentButton.setEnabled(selectedSegment >= 0);
    }

    Curve curve = makeLinearCurve();
    Runtime::CurveLut lut;
    juce::Path curvePath, selectedSegmentPath, selectedHandlePath, hoveredHandlePath;
    TR::Curves::EditHistory<Curve> editHistory;
    int selectedPoint = 0;
    int selectedSegment = 0;
    int hoveredSegment = -1;
    bool snap = true;
    CurveGrid grid = CurveGrid::sixteenBySixteen;
    bool dragging = false;
    bool drawMode = false;
    bool drawingGesture = false;
    bool curvatureDrag = false;
    bool sliderGesture = false;
    bool updatingInspector = false;
    bool linearResetArmed = false;
    float startCurvature = 0.0f;
    juce::Point<float> dragStart;
    Curve gestureStart;
    Curve sliderGestureStart;
    std::vector<CurvePoint> drawing;
    juce::String routeContext;
    juce::Rectangle<int> canvas, contextArea, bodyArea, inspectorArea;
    juce::Label selectionLabel;
    TR::Curves::UI::CurveNumericField xLabel, yLabel, curveLabel;
    SimpleUIV2::SimpleTextEditContract xEdit, yEdit, curveEdit;
    ModulationSlider curvatureSlider;
    ModulationTextButton nodeModeButton, drawModeButton, gridButton, snapButton,
                         resetSegmentButton, resetPointButton,
                         resetLinearButton, undoButton, redoButton, deletePointButton;
};

class ModulationWorkspace::SourceEditor final : public juce::Component
{
public:
    SourceEditor()
    {
        profile.setComponentID("source-profile");
        feature.setComponentID("source-detector-type");
        gain.setComponentID("source-gain");
        smooth.setComponentID("source-smooth");
        hpEnabled.setComponentID("source-hp-enabled");
        hpFrequency.setComponentID("source-hp-frequency");
        hpSlope.setComponentID("source-hp-slope");
        lpEnabled.setComponentID("source-lp-enabled");
        lpFrequency.setComponentID("source-lp-frequency");
        lpSlope.setComponentID("source-lp-slope");
        center.setComponentID("source-bipolar-center");
        rateMode.setComponentID("source-rate-mode");
        rate.setComponentID("source-rate");
        division.setComponentID("source-division");
        slew.setComponentID("source-slew");
        seed.setComponentID("source-seed");
        retrigger.setComponentID("source-retrigger");
        midiChannel.setComponentID("source-midi-channel");
        midiController.setComponentID("source-midi-controller");
        midiSmoothing.setComponentID("source-midi-smoothing");
        const auto configureLabel = [this](juce::Label& label, const juce::String& text)
        {
            label.setText(text, juce::dontSendNotification);
            label.setBorderSize({});
            label.setFont(simpleTechnicalFont(defaultTokens().type.auxiliary, true));
            label.setColour(juce::Label::textColourId,
                            colour(SimpleColourRole::secondaryText, this));
            label.setInterceptsMouseClicks(false, false);
            addAndMakeVisible(label);
        };
        const auto configureSlider = [this](SimpleUIV2::SimpleRailValueControl& slider, double minimum,
                                            double maximum, double interval,
                                            const juce::String& title)
        {
            slider.setRange(minimum, maximum, interval);
            slider.setControlTitle(title);
            addAndMakeVisible(slider);
        };
        const auto configureChoice = [this](SimpleUIV2::SimpleChoiceSelector& choice,
                                            const juce::String& title)
        {
            choice.setTitle(title);
            choice.setWantsKeyboardFocus(true);
            addAndMakeVisible(choice);
        };

        configureLabel(profileLabel, "SOURCE PROFILE");
        configureLabel(featureLabel, "DETECTOR TYPE");
        configureLabel(gainLabel, "GAIN (DB)");
        configureLabel(smoothLabel, "SMOOTH");
        configureLabel(hpLabel, "HIGH PASS");
        configureLabel(hpFrequencyLabel, "HP FREQUENCY");
        configureLabel(hpSlopeLabel, "HP SLOPE");
        configureLabel(lpLabel, "LOW PASS");
        configureLabel(lpFrequencyLabel, "LP FREQUENCY");
        configureLabel(lpSlopeLabel, "LP SLOPE");
        configureLabel(centerLabel, "BIPOLAR CENTER");
        configureLabel(rateModeLabel, "RATE MODE");
        configureLabel(rateLabel, "RATE (HZ)");
        configureLabel(divisionLabel, "SYNC DIVISION");
        configureLabel(slewLabel, "SLEW");
        configureLabel(seedLabel, "SEED");
        configureLabel(retriggerLabel, "RETRIGGER");
        configureLabel(midiChannelLabel, "MIDI CHANNEL");
        configureLabel(midiControllerLabel, "CC NUMBER");
        configureLabel(midiSmoothingLabel, "SMOOTHING (MS)");

        configureChoice(profile, "Source profile");
        profile.addItem("INPUT / PEAK", 1);
        profile.addItem("SIDECHAIN / PEAK", 2);
        profile.addItem("SIDECHAIN 2 / RMS", 3);
        profile.addItem("SC3 / SPECTRAL", 4);
        profile.addItem("SIDECHAIN / DIRECT", 5);
        profile.addItem("RANDOM HOLD", 6);
        profile.addItem("MIDI / NOTE", 7);
        profile.addItem("MIDI / VELOCITY", 8);
        profile.addItem("MIDI / GATE", 9);
        profile.addItem("MIDI / MOD WHEEL", 10);
        profile.addItem("MIDI / PITCH BEND", 11);
        profile.addItem("MIDI / PRESSURE", 12);
        profile.addItem("MIDI / CC A", 13);
        profile.addItem("MIDI / CC B", 14);
        profile.onChange = [this]
        {
            if (refreshing) return;
            const auto selected = profile.getSelectedId();
            sourceIndex = selected - 1;
            refresh();
        };

        configureChoice(feature, "Detector type");
        feature.addItem("PEAK", 1);
        feature.addItem("RMS", 2);
        feature.addItem("HYBRID", 3);
        feature.addItem("SPECTRAL ENERGY", 4);
        feature.addItem("MOTION RMS", 5);
        feature.addItem("DIRECT", 6);
        feature.onChange = [this] { emitAnalysis(); };

        configureSlider(gain, -100.0, 24.0, 0.1, "Detector gain");
        configureSlider(smooth, 0.0, 1.0, 0.001, "Detector smooth");
        configureSlider(hpFrequency, 20.0, 20000.0, 0.1, "High-pass frequency");
        configureSlider(lpFrequency, 20.0, 20000.0, 0.1, "Low-pass frequency");
        configureSlider(center, 0.0, 1.0, 0.001, "Bipolar center");
        hpFrequency.setSkewFactorFromMidPoint(800.0);
        lpFrequency.setSkewFactorFromMidPoint(3000.0);

        for (auto* toggle : { &hpEnabled, &lpEnabled })
        {
            toggle->setClickingTogglesState(true);
            toggle->setWantsKeyboardFocus(true);
            addAndMakeVisible(toggle);
        }
        hpEnabled.setTitle("High-pass enabled");
        hpEnabled.setButtonText("ENABLED");
        lpEnabled.setTitle("Low-pass enabled");
        lpEnabled.setButtonText("ENABLED");
        configureChoice(hpSlope, "High-pass slope");
        configureChoice(lpSlope, "Low-pass slope");
        for (auto* slope : { &hpSlope, &lpSlope })
        {
            slope->addItem("6 DB/OCT", 6);
            slope->addItem("12 DB/OCT", 12);
            slope->addItem("24 DB/OCT", 24);
        }

        for (auto* slider : { &gain, &smooth, &hpFrequency, &lpFrequency, &center })
            slider->onValueChange = [this] { emitAnalysis(); };
        hpEnabled.onClick = [this] { updateAnalysisEnabled(); emitAnalysis(); };
        lpEnabled.onClick = [this] { updateAnalysisEnabled(); emitAnalysis(); };
        hpSlope.onChange = [this] { emitAnalysis(); };
        lpSlope.onChange = [this] { emitAnalysis(); };

        configureChoice(rateMode, "Random Hold rate mode");
        rateMode.addItem("FREE HZ", 1);
        rateMode.addItem("TEMPO SYNC", 2);
        rateMode.onChange = [this] { updateRandomVisibility(); emitRandom(); };
        configureSlider(rate, 0.01, 40.0, 0.01, "Random Hold rate");
        rate.setSkewFactorFromMidPoint(1.0);
        configureChoice(division, "Random Hold sync division");
        for (int index = 0; index < syncDivisionCount; ++index)
            division.addItem(syncDivisionLabel(index), index + 1);
        configureSlider(slew, 0.0, 1.0, 0.001,
                        "Random Hold transition: percentage of each hold period");
        configureChoice(retrigger, "Random Hold retrigger");
        retrigger.addItem("TRANSPORT", 1);
        retrigger.addItem("FREE RUN", 2);
        seed.setTitle("Random Hold seed");
        seed.setInputRestrictions(16, "0123456789");
        seed.setWantsKeyboardFocus(true);
        addAndMakeVisible(seed);
        rate.onValueChange = [this] { emitRandom(); };
        division.onChange = [this] { emitRandom(); };
        slew.onValueChange = [this] { emitRandom(); };
        retrigger.onChange = [this] { emitRandom(); };
        seed.focusGainedCallback = [this] { seedEdit.begin(seed.getText()); };
        seed.onTextChange = [this] { seedEdit.update(seed.getText()); };
        seed.onReturnKey = [this] { commitSeedEdit(); };
        seed.onEscapeKey = [this] { cancelSeedEdit(); };
        seed.onFocusLost = [this] { commitSeedEdit(); };

        configureChoice(midiChannel, "MIDI source channel");
        midiChannel.addItem("OMNI", 1);
        for (int channel = 1; channel <= 16; ++channel)
            midiChannel.addItem(juce::String(channel), channel + 1);
        configureSlider(midiController, 0.0, 127.0, 1.0, "MIDI controller number");
        configureSlider(midiSmoothing, 0.0, 2000.0, 0.1, "MIDI source smoothing");
        midiChannel.onChange = [this] { emitMidi(); };
        midiController.onValueChange = [this] { emitMidi(); };
        midiSmoothing.onValueChange = [this] { emitMidi(); };
    }

    void setData(const State& state, int nextSourceIndex)
    {
        data = state;
        sourceIndex = juce::jlimit(0, runtimeSourceCount - 1, nextSourceIndex);
        refresh();
    }

    int selectedSourceIndex() const noexcept { return sourceIndex; }

    void lookAndFeelChanged() override
    {
        const auto secondary = colour(SimpleColourRole::secondaryText, this);
        for (auto* label : { &profileLabel, &featureLabel, &gainLabel, &smoothLabel,
                             &hpLabel, &hpFrequencyLabel, &hpSlopeLabel, &lpLabel,
                             &lpFrequencyLabel, &lpSlopeLabel, &centerLabel,
                             &rateModeLabel, &rateLabel, &divisionLabel, &slewLabel,
                             &seedLabel, &retriggerLabel, &midiChannelLabel,
                             &midiControllerLabel, &midiSmoothingLabel })
            label->setColour(juce::Label::textColourId, secondary);
    }

    std::vector<juce::Component*> focusOrder()
    {
        std::vector<juce::Component*> result { &profile };
        if (sourceIndex == randomHoldSourceIndex)
        {
            result.push_back(&rateMode);
            result.push_back(rateMode.getSelectedId() == 2
                ? static_cast<juce::Component*>(&division)
                : static_cast<juce::Component*>(&rate));
            result.insert(result.end(), { &slew, &seed, &retrigger });
        }
        else if (sourceIndex >= midiSourceFirstIndex)
        {
            result.push_back(&midiChannel);
            const auto type = data.midiSources[static_cast<std::size_t>(
                sourceIndex - midiSourceFirstIndex)].type;
            if (type == MidiSourceType::controllerA || type == MidiSourceType::controllerB)
                result.push_back(&midiController);
            result.push_back(&midiSmoothing);
        }
        else
        {
            result.insert(result.end(), { &feature, &gain, &smooth, &hpEnabled,
                &hpFrequency, &hpSlope, &lpEnabled, &lpFrequency, &lpSlope });
            if (sourceIndex != 4) result.push_back(&center);
        }
        return result;
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(8);
        if (getWidth() >= 420)
        {
            auto profileRow = area.removeFromTop(48);
            layoutField(profileLabel, profile,
                        profileRow.removeFromLeft(profileRow.getWidth() / 2 - 4));
            if (sourceIndex < analysisSourceCount)
            {
                profileRow.removeFromLeft(8);
                layoutField(featureLabel, feature, profileRow);
            }
        }
        else
        {
            layoutField(profileLabel, profile, area.removeFromTop(48));
            if (sourceIndex < analysisSourceCount)
            {
                area.removeFromTop(8);
                layoutField(featureLabel, feature, area.removeFromTop(48));
            }
        }
        area.removeFromTop(10);

        if (sourceIndex < analysisSourceCount)
        {
            constexpr int fieldHeight = 48;
            constexpr int gap = canonicalGap;
            const auto columnWidth = (area.getWidth() - gap) / 2;
            const auto pair = [&](juce::Label& leftLabel, juce::Component& left,
                                  juce::Label& rightLabel, juce::Component& right)
            {
                auto row = area.removeFromTop(fieldHeight);
                auto leftBounds = row.removeFromLeft(columnWidth);
                row.removeFromLeft(gap);
                layoutField(leftLabel, left, leftBounds);
                layoutField(rightLabel, right, row);
                area.removeFromTop(gap);
            };
            pair(gainLabel, gain, smoothLabel, smooth);
            pair(hpLabel, hpEnabled, lpLabel, lpEnabled);
            pair(hpFrequencyLabel, hpFrequency, lpFrequencyLabel, lpFrequency);
            pair(hpSlopeLabel, hpSlope, lpSlopeLabel, lpSlope);
            if (sourceIndex != 4)
            {
                auto row = area.removeFromTop(fieldHeight);
                layoutField(centerLabel, center, row.removeFromLeft(columnWidth));
            }
            return;
        }

        std::vector<std::pair<juce::Label*, juce::Component*>> fields;
        if (sourceIndex == randomHoldSourceIndex)
            fields = { { &rateModeLabel, &rateMode }, { &rateLabel, &rate },
                { &divisionLabel, &division }, { &slewLabel, &slew },
                { &seedLabel, &seed }, { &retriggerLabel, &retrigger } };
        else if (sourceIndex >= midiSourceFirstIndex)
            fields = { { &midiChannelLabel, &midiChannel },
                { &midiControllerLabel, &midiController },
                { &midiSmoothingLabel, &midiSmoothing } };
        const auto columns = getWidth() >= 420 ? 2 : 1;
        const auto gap = 8;
        const auto fieldWidth = (area.getWidth() - gap * (columns - 1)) / columns;
        constexpr int fieldHeight = 48;
        for (std::size_t index = 0; index < fields.size(); ++index)
        {
            const auto column = static_cast<int>(index) % columns;
            const auto row = static_cast<int>(index) / columns;
            juce::Rectangle<int> bounds(area.getX() + column * (fieldWidth + gap),
                                        area.getY() + row * (fieldHeight + gap),
                                        fieldWidth, fieldHeight);
            layoutField(*fields[index].first, *fields[index].second, bounds);
        }
    }

    std::function<void(int, AnalysisFeature, const DetectorState&)> onAnalysisChanged;
    std::function<void(const RandomHoldState&)> onRandomChanged;
    std::function<void(int, const MidiSourceState&)> onMidiChanged;

private:
    void commitSeedEdit()
    {
        if (!seedEdit.isActive()) return;
        const auto text = seedEdit.pendingValue().trim();
        const auto value = text.getLargeIntValue();
        if (text.isEmpty() || value <= 0 || !text.containsOnly("0123456789"))
        {
            cancelSeedEdit();
            return;
        }
        seedEdit.confirm({}, [](const juce::String&) { return true; });
        seed.setText(text, false);
        emitRandom();
    }

    void cancelSeedEdit()
    {
        if (!seedEdit.isActive()) return;
        seed.setText(seedEdit.cancel(), false);
    }

    static void layoutField(juce::Label& label, juce::Component& control,
                            juce::Rectangle<int> bounds)
    {
        label.setBounds(bounds.removeFromTop(17));
        control.setBounds(bounds);
    }

    void refresh()
    {
        refreshing = true;
        const auto featureName = [](const AnalysisSourceState& source)
        {
            if (source.detector.response == DetectorResponse::carrierTracking)
                return juce::String("DIRECT");
            const auto value = source.feature;
            if (value == AnalysisFeature::rmsEnvelope) return juce::String("RMS");
            if (value == AnalysisFeature::hybridEnvelope) return juce::String("HYBRID");
            if (value == AnalysisFeature::spectralBandEnergy)
                return juce::String("SPECTRAL");
            if (value == AnalysisFeature::motionRmsEnvelope)
                return juce::String("MOTION RMS");
            return juce::String("PEAK");
        };
        profile.changeItemText(1, "INPUT / " + featureName(data.analysisSources[0]));
        profile.changeItemText(2, "SC1 / " + featureName(data.analysisSources[1]));
        profile.changeItemText(3, "SC2 / " + featureName(data.analysisSources[2]));
        profile.changeItemText(4, "SC3 / " + featureName(data.analysisSources[3]));
        profile.changeItemText(5, "SIDECHAIN / DIRECT");
        profile.setSelectedId(sourceIndex + 1, juce::dontSendNotification);
        if (sourceIndex == randomHoldSourceIndex)
        {
            const auto& random = data.randomHold;
            rateMode.setSelectedId(random.rateMode == RateMode::tempoSync ? 2 : 1,
                                   juce::dontSendNotification);
            rate.setValue(random.rateHz, juce::dontSendNotification);
            division.setSelectedId(random.syncDivision + 1, juce::dontSendNotification);
            slew.setValue(random.slew, juce::dontSendNotification);
            if (!seedEdit.isActive())
                seed.setText(juce::String(static_cast<juce::int64>(random.seed)), false);
            retrigger.setSelectedId(random.retrigger == RetriggerMode::freeRun ? 2 : 1,
                                    juce::dontSendNotification);
        }
        else if (sourceIndex >= midiSourceFirstIndex)
        {
            const auto midiIndex = sourceIndex - midiSourceFirstIndex;
            const auto& midi = data.midiSources[static_cast<std::size_t>(midiIndex)];
            midiChannel.setSelectedId(midi.channel + 1, juce::dontSendNotification);
            midiController.setValue(midi.controller, juce::dontSendNotification);
            midiSmoothing.setValue(1000.0 * midi.smoothingSeconds,
                                   juce::dontSendNotification);
        }
        else
        {
            const auto& source = data.analysisSources[static_cast<std::size_t>(sourceIndex)];
            const auto& detector = source.detector;
            const auto carrier = sourceIndex == 4;
            feature.setSelectedId(carrier ? 6 : source.feature == AnalysisFeature::rmsEnvelope ? 2
                : source.feature == AnalysisFeature::hybridEnvelope ? 3
                : source.feature == AnalysisFeature::spectralBandEnergy ? 4
                : source.feature == AnalysisFeature::motionRmsEnvelope ? 5 : 1,
                                  juce::dontSendNotification);
            feature.setSemanticAvailable(!carrier,
                carrier ? "DIRECT preserves the sidechain waveform at audio rate" : juce::String());
            gain.setValue(detector.gainDb, juce::dontSendNotification);
            smooth.setValue(detector.smooth, juce::dontSendNotification);
            hpEnabled.setToggleState(detector.highPassEnabled, juce::dontSendNotification);
            hpFrequency.setValue(detector.highPassHz, juce::dontSendNotification);
            hpSlope.setSelectedId(detector.highPassSlope, juce::dontSendNotification);
            lpEnabled.setToggleState(detector.lowPassEnabled, juce::dontSendNotification);
            lpFrequency.setValue(detector.lowPassHz, juce::dontSendNotification);
            lpSlope.setSelectedId(detector.lowPassSlope, juce::dontSendNotification);
            center.setValue(detector.bipolarCenter, juce::dontSendNotification);
        }
        refreshing = false;
        updateVisibility();
        updateAnalysisEnabled();
        resized();
        repaint();
    }

    void updateVisibility()
    {
        const auto random = sourceIndex == randomHoldSourceIndex;
        const auto midi = sourceIndex >= midiSourceFirstIndex;
        const std::array<juce::Component*, 20> analysisComponents {
            &featureLabel, &feature,
            &gainLabel, &gain, &smoothLabel, &smooth,
            &hpLabel, &hpEnabled, &hpFrequencyLabel, &hpFrequency,
            &hpSlopeLabel, &hpSlope, &lpLabel, &lpEnabled, &lpFrequencyLabel,
            &lpFrequency, &lpSlopeLabel, &lpSlope, &centerLabel, &center
        };
        for (auto* component : analysisComponents)
            component->setVisible(!random && !midi);
        centerLabel.setVisible(!random && !midi && sourceIndex != 4);
        center.setVisible(!random && !midi && sourceIndex != 4);
        const std::array<juce::Component*, 12> randomComponents {
            &rateModeLabel, &rateMode, &rateLabel, &rate, &divisionLabel, &division,
            &slewLabel, &slew, &seedLabel, &seed, &retriggerLabel, &retrigger
        };
        for (auto* component : randomComponents)
            component->setVisible(random);
        const std::array<juce::Component*, 6> midiComponents {
            &midiChannelLabel, &midiChannel, &midiControllerLabel, &midiController,
            &midiSmoothingLabel, &midiSmoothing
        };
        for (auto* component : midiComponents) component->setVisible(midi);
        if (midi)
        {
            const auto type = data.midiSources[static_cast<std::size_t>(
                sourceIndex - midiSourceFirstIndex)].type;
            const auto configurable = type == MidiSourceType::controllerA
                                   || type == MidiSourceType::controllerB;
            midiControllerLabel.setVisible(configurable);
            midiController.setVisible(configurable);
        }
        updateRandomVisibility();
    }

    void updateRandomVisibility()
    {
        if (sourceIndex != randomHoldSourceIndex) return;
        const auto sync = rateMode.getSelectedId() == 2;
        rateLabel.setVisible(!sync);
        rate.setVisible(!sync);
        divisionLabel.setVisible(sync);
        division.setVisible(sync);
    }

    void updateAnalysisEnabled()
    {
        if (sourceIndex < 0 || sourceIndex >= analysisSourceCount) return;
        const auto hpOn = hpEnabled.getToggleState();
        const auto lpOn = lpEnabled.getToggleState();
        hpFrequency.setEnabled(hpOn);
        hpSlope.setEnabled(hpOn);
        lpFrequency.setEnabled(lpOn);
        lpSlope.setEnabled(lpOn);
        lookAndFeelChanged();
    }

    void emitAnalysis()
    {
        if (refreshing || sourceIndex < 0 || sourceIndex >= analysisSourceCount) return;
        auto detector = data.analysisSources[static_cast<std::size_t>(sourceIndex)].detector;
        const auto carrier = sourceIndex == 4;
        detector.response = carrier ? DetectorResponse::carrierTracking
                                    : DetectorResponse::control;
        detector.gainDb = static_cast<float>(gain.getValue());
        setLinkedSmooth(detector, static_cast<float>(smooth.getValue()));
        detector.highPassEnabled = hpEnabled.getToggleState();
        detector.highPassHz = static_cast<float>(hpFrequency.getValue());
        detector.highPassSlope = hpSlope.getSelectedId();
        detector.lowPassEnabled = lpEnabled.getToggleState();
        detector.lowPassHz = static_cast<float>(lpFrequency.getValue());
        detector.lowPassSlope = lpSlope.getSelectedId();
        detector.bipolarCenter = static_cast<float>(center.getValue());
        if (detector.highPassEnabled && detector.lowPassEnabled
            && detector.highPassHz >= detector.lowPassHz)
            return refresh();
        const auto selectedFeature = feature.getSelectedId();
        const auto nextFeature = carrier ? AnalysisFeature::rmsEnvelope
            : selectedFeature == 2 ? AnalysisFeature::rmsEnvelope
            : selectedFeature == 3 ? AnalysisFeature::hybridEnvelope
            : selectedFeature == 4 ? AnalysisFeature::spectralBandEnergy
            : selectedFeature == 5 ? AnalysisFeature::motionRmsEnvelope
                                   : AnalysisFeature::peakEnvelope;
        if (nextFeature == AnalysisFeature::hybridEnvelope)
        {
            auto smoothValue = juce::jlimit(0.0f, 1.0f, detector.smooth);
            if (smoothValue <= 0.25f)
            {
                const auto t = smoothValue / 0.25f;
                smoothValue = 0.25f * (2.0f * t * t - t * t * t);
            }
            const auto legacy = juce::jmin(1.0f, smoothValue * 2.0f);
            const auto extended = juce::jlimit(0.0f, 1.0f, (smoothValue - 0.5f) * 2.0f);
            const auto shape = smoothValue <= 0.5f ? legacy : 1.0f + 0.5f * extended;
            const auto tauMs = smoothValue <= 1.0e-6f
                ? 0.0f : shape + shape * shape * 40.0f;
            detector.timingMode = EnvelopeTimingMode::independent;
            detector.attackMs = tauMs;
            detector.releaseMs = tauMs;
            detector.hybrid.rmsWeight = 4.0f;
            detector.hybrid.peakWeight = 0.75f;
        }
        if (onAnalysisChanged) onAnalysisChanged(sourceIndex, nextFeature, detector);
    }

    void emitRandom()
    {
        if (refreshing || sourceIndex != randomHoldSourceIndex) return;
        auto random = data.randomHold;
        random.rateMode = rateMode.getSelectedId() == 2
            ? RateMode::tempoSync : RateMode::freeHz;
        random.rateHz = static_cast<float>(rate.getValue());
        random.syncDivision = juce::jlimit(0, syncDivisionCount - 1,
                                           division.getSelectedId() - 1);
        random.slew = static_cast<float>(slew.getValue());
        const auto parsedSeed = seed.getText().getLargeIntValue();
        if (parsedSeed <= 0) return refresh();
        random.seed = static_cast<std::uint64_t>(parsedSeed);
        random.retrigger = retrigger.getSelectedId() == 2
            ? RetriggerMode::freeRun : RetriggerMode::transport;
        if (onRandomChanged) onRandomChanged(random);
    }

    void emitMidi()
    {
        if (refreshing || sourceIndex < midiSourceFirstIndex
            || sourceIndex >= runtimeSourceCount) return;
        const auto midiIndex = sourceIndex - midiSourceFirstIndex;
        auto midi = data.midiSources[static_cast<std::size_t>(midiIndex)];
        midi.channel = juce::jlimit(0, 16, midiChannel.getSelectedId() - 1);
        midi.controller = juce::jlimit(0, 127,
            juce::roundToInt(midiController.getValue()));
        midi.smoothingSeconds = static_cast<float>(midiSmoothing.getValue() * 0.001);
        if (onMidiChanged) onMidiChanged(midiIndex, midi);
    }

    State data = makeDefaultState();
    int sourceIndex = 0;
    bool refreshing = false;
    SimpleUIV2::SimpleChoiceSelector profile { "SOURCE" }, feature { "TYPE" },
        hpSlope { "SLOPE" }, lpSlope { "SLOPE" }, rateMode { "MODE" },
        division { "DIV" }, retrigger { "RETRIG" }, midiChannel { "CHANNEL" };
    SimpleUIV2::SimpleRailValueControl gain, smooth, hpFrequency, lpFrequency,
        center, rate, slew, midiController, midiSmoothing;
    juce::ToggleButton hpEnabled, lpEnabled;
    SimpleUIV2::SimpleFocusTextEditor seed;
    SimpleUIV2::SimpleTextEditContract seedEdit;
    juce::Label profileLabel, featureLabel, gainLabel, smoothLabel, hpLabel,
        hpFrequencyLabel, hpSlopeLabel, lpLabel, lpFrequencyLabel, lpSlopeLabel,
        centerLabel, rateModeLabel, rateLabel, divisionLabel, slewLabel, seedLabel,
        retriggerLabel, midiChannelLabel, midiControllerLabel, midiSmoothingLabel;
};

ModulationHeaderButton::ModulationHeaderButton(Action actionIn)
    : juce::TextButton(), buttonAction(actionIn)
{
    // This entry is deliberately icon-only.  Accessibility and automation use
    // the stable title/description below; keeping the TextButton caption empty
    // also prevents platform LookAndFeels from leaking a second visual label.
    setButtonText({});
    if (buttonAction == Action::macros)
    {
        setTitle("Show Macros panel");
        setDescription("Show or hide the shared Macros panel");
        setTooltip("Macros");
    }
    else
    {
        setTitle("Open modulation Matrix");
        setDescription("Open or close the shared modulation Matrix workspace");
        setTooltip("Matrix");
    }
    setWantsKeyboardFocus(true);
}

void ModulationHeaderButton::paintButton(juce::Graphics& g, bool highlighted, bool down)
{
    const auto active = getToggleState();
    const auto baseColour = colour(active || highlighted || down
                                       ? SimpleColourRole::accent
                                       : SimpleColourRole::text,
                                   this)
                                .withMultipliedAlpha(isEnabled() ? 1.0f : 0.55f);
    g.setColour(baseColour);
    const auto stroke = down ? 2.0f : 1.6f;
    if (buttonAction == Action::macros)
    {
        const auto icon = getLocalBounds().toFloat().withSizeKeepingCentre(18.0f, 18.0f);
        g.drawEllipse(icon, stroke);
        const auto centre = icon.getCentre();
        const auto pointer = centre + juce::Point<float>(-3.6f, -4.7f);
        g.drawLine(centre.x, centre.y, pointer.x, pointer.y, stroke);
    }
    else
    {
        constexpr float cell = 6.0f;
        constexpr float gap = 3.0f;
        constexpr float glyph = cell * 2.0f + gap;
        const auto origin = getLocalBounds().toFloat().getCentre()
                          - juce::Point<float>(glyph * 0.5f, glyph * 0.5f);
        for (int row = 0; row < 2; ++row)
            for (int column = 0; column < 2; ++column)
                g.drawRect(juce::Rectangle<float>(origin.x + column * (cell + gap),
                                                  origin.y + row * (cell + gap),
                                                  cell, cell),
                           stroke);
    }

    if (active)
    {
        const auto badge = juce::Rectangle<float>(getWidth() - 7.0f, 4.0f, 4.0f, 4.0f);
        g.setColour(colour(SimpleColourRole::accent, this));
        g.fillEllipse(badge);
    }

    drawHorizontalFocus(g, *this);
}

void ModulationHeaderButton::focusGained(FocusChangeType cause)
{
    noteFocusCause(*this, cause);
    repaint();
}

void ModulationHeaderButton::focusLost(FocusChangeType)
{
    clearKeyboardFocusVisible(*this);
    repaint();
}

void ModulationHeaderButton::mouseDown(const juce::MouseEvent& event)
{
    clearKeyboardFocusVisible(*this);
    juce::TextButton::mouseDown(event);
}

ModulationWorkspace::ModulationWorkspace(WorkspaceCallbacks nextCallbacks)
    : callbacks(std::move(nextCallbacks)), musicalState(makeDefaultState())
{
    setComponentID("modulation-workspace");
    setTitle("Macros workspace");
    setDescription("Eight Macros, route matrix and transfer curve editor");
    setWantsKeyboardFocus(true);
    setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);
    setOpaque(true);

    titleLabel.setText("MACROS / MATRIX", juce::dontSendNotification);
    titleLabel.setComponentID("matrix-title");
    titleLabel.setBorderSize({});
    titleLabel.setFont(simpleTechnicalFont(defaultTokens().type.functional, true));
    titleLabel.setInterceptsMouseClicks(false, false);
    metadataLabel.setBorderSize({});
    metadataLabel.setComponentID("matrix-metadata");
    metadataLabel.setFont(simpleTechnicalFont(defaultTokens().type.contextualChip));
    metadataLabel.setColour(juce::Label::textColourId,
                            colour(SimpleColourRole::secondaryText, this));
    metadataLabel.setInterceptsMouseClicks(false, false);
    returnButton.setTitle("Return to product");
    returnButton.setComponentID("matrix-return");
    returnButton.setDescription("Return to the previous product surface");
    returnButton.setTooltip("Return to product");
    returnButton.onClick = [this]
    {
        if (curveEditorVisible()) closeCurveEditor();
        else if (sourceEditorVisible()) closeSourceEditor();
        else if (callbacks.returnToProduct) callbacks.returnToProduct();
    };

    for (int index = 0; index < macroCount; ++index)
    {
        macroCards[static_cast<std::size_t>(index)] = std::make_unique<MacroCard>(*this, index);
        addAndMakeVisible(*macroCards[static_cast<std::size_t>(index)]);
    }

    configureControls();
    choiceOverlay = std::make_unique<ChoiceOverlay>();
    curveEditor = std::make_unique<CurveEditor>();
    sourceEditor = std::make_unique<SourceEditor>();
    choiceOverlay->setComponentID("matrix-choice-overlay");
    curveEditor->setComponentID("matrix-curve-editor");
    sourceEditor->setComponentID("matrix-source-editor");
    curveEditor->onCurveChanged = [this](const Curve& curve)
    {
        if (auto* route = selectedRoute())
        {
            route->curve = curve;
            stateDidChange();
        }
    };
    curveEditor->onDone = [this] { closeCurveEditor(); };
    sourceEditor->onAnalysisChanged = [this](int index, AnalysisFeature feature,
                                             const DetectorState& detector)
    {
        auto candidate = musicalState;
        candidate.analysisSources[static_cast<std::size_t>(index)].feature = feature;
        candidate.analysisSources[static_cast<std::size_t>(index)].detector = detector;
        if (validateAndNormalise(candidate).ok())
        {
            musicalState = std::move(candidate);
            stateDidChange();
        }
        sourceEditor->setData(musicalState, index);
    };
    sourceEditor->onRandomChanged = [this](const RandomHoldState& random)
    {
        auto candidate = musicalState;
        candidate.randomHold = random;
        if (validateAndNormalise(candidate).ok())
        {
            musicalState = std::move(candidate);
            stateDidChange();
        }
        sourceEditor->setData(musicalState, randomHoldSourceIndex);
    };
    sourceEditor->onMidiChanged = [this](int index, const MidiSourceState& midi)
    {
        auto candidate = musicalState;
        candidate.midiSources[static_cast<std::size_t>(index)] = midi;
        if (validateAndNormalise(candidate).ok())
        {
            musicalState = std::move(candidate);
            stateDidChange();
        }
        sourceEditor->setData(musicalState, midiSourceFirstIndex + index);
    };
    addChildComponent(*choiceOverlay);
    addChildComponent(*curveEditor);
    addChildComponent(*sourceEditor);
    setState(musicalState);
}

ModulationWorkspace::~ModulationWorkspace() = default;

void ModulationWorkspace::configureControls()
{
    matrixHeader.setComponentID("matrix-compact-header");
    matrixHeader.setBorderSize({});
    matrixHeader.setFont(simpleTechnicalFont(defaultTokens().type.contextualChip, true));
    matrixHeader.setColour(juce::Label::textColourId,
                           colour(SimpleColourRole::secondaryText, this));
    matrixHeader.setInterceptsMouseClicks(false, false);
    const std::array<juce::String, 7> headerText {
        "#", "SOURCE", "CURVE", "AMOUNT", "POL", "DESTINATION", "AUX"
    };
    for (std::size_t index = 0; index < routeHeaders.size(); ++index)
    {
        auto& header = routeHeaders[index];
        header.setComponentID("matrix-column-" + juce::String(static_cast<int>(index)));
        header.setText(headerText[index], juce::dontSendNotification);
        header.setBorderSize({});
        header.setFont(simpleTechnicalFont(defaultTokens().type.contextualChip, true));
        header.setColour(juce::Label::textColourId,
                         colour(SimpleColourRole::secondaryText, this));
        header.setInterceptsMouseClicks(false, false);
        addAndMakeVisible(header);
    }
    routeList.setRowHeight(wideRouteHeight);
    routeList.setComponentID("matrix-route-list");
    routeList.setMultipleSelectionEnabled(false);
    routeList.setWantsKeyboardFocus(true);
    routeList.setTitle("Modulation route matrix");
    routeList.setDescription("Virtualised list of modulation routes");
    routeList.setColour(juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    routeList.setColour(juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
    addRouteButton.setTitle("Add modulation route");
    addRouteButton.setComponentID("matrix-add-route");
    addRouteButton.setDescription("Add a new neutral modulation route");
    addRouteButton.setTooltip("Add route; maximum 64");
    addRouteButton.onClick = [this] { addRoute(); };
    recipeButton.setTitle("Install motion recipe");
    recipeButton.setComponentID("matrix-motion-recipes");
    recipeButton.setDescription("Install a product motion recipe into the selected Macro");
    recipeButton.setTooltip("Install motion recipe for the selected Macro");
    recipeButton.onClick = [this] { openMotionRecipeSelector(); };
    sourceSettingsButton.setTitle("Source settings");
    sourceSettingsButton.setComponentID("matrix-sources");
    sourceSettingsButton.setDescription("Edit detector, Random Hold and MIDI source profiles");
    sourceSettingsButton.setTooltip("Edit source profiles");
    sourceSettingsButton.onClick = [this]
    {
        auto index = 0;
        if (const auto* route = selectedRoute())
        {
            const auto analysis = route->source.analysisSourceIndex();
            if (analysis >= 0) index = analysis;
            else if (route->source == SourceId::randomHold()) index = randomHoldSourceIndex;
            else if (const auto midi = route->source.midiSourceIndex(); midi >= 0)
                index = midiSourceFirstIndex + midi;
        }
        openSourceEditor(index);
    };

    sourceButton.setTooltip("Choose the source for this route");
    sourceButton.setComponentID("matrix-inspector-source");
    sourceButton.setTitle("Route source");
    sourceButton.onClick = [this] { openSourceSelector(false); };
    curveButton.setTooltip("Edit this route transfer curve");
    curveButton.setComponentID("matrix-inspector-curve");
    curveButton.setTitle("Transfer curve");
    curveButton.onClick = [this] { openCurveEditor(); };
    destinationButton.setTooltip("Choose the destination for this route");
    destinationButton.setComponentID("matrix-inspector-destination");
    destinationButton.setTitle("Route destination");
    destinationButton.onClick = [this] { openDestinationSelector(); };
    auxiliaryButton.setTooltip("Choose an optional Aux Source for this route");
    auxiliaryButton.setComponentID("matrix-inspector-auxiliary");
    auxiliaryButton.setTitle("Auxiliary source");
    auxiliaryButton.onClick = [this] { openSourceSelector(true); };
    polarityButton.setTooltip("Switch this route between unipolar and bipolar");
    polarityButton.setComponentID("matrix-inspector-polarity");
    polarityButton.setTitle("Route polarity");
    polarityButton.onClick = [this]
    {
        if (const auto* route = selectedRoute())
            setSelectedRoutePolarity(route->polarity == Polarity::unipolar
                                   ? Polarity::bipolar : Polarity::unipolar);
    };
    enabledButton.setTooltip("Bypass or enable this route");
    enabledButton.setComponentID("matrix-inspector-enabled");
    enabledButton.setTitle("Route enabled");
    enabledButton.onClick = [this]
    {
        if (const auto* route = selectedRoute()) setSelectedRouteEnabled(!route->enabled);
    };
    deleteButton.setTooltip("Delete this route");
    deleteButton.setComponentID("matrix-inspector-delete");
    deleteButton.setTitle("Delete route");
    deleteButton.onClick = [this] { removeSelectedRoute(); };

    amountSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    amountSlider.setComponentID("matrix-inspector-amount");
    amountSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    amountSlider.setRange(-1.0, 1.0, 0.001);
    amountSlider.setDoubleClickReturnValue(true, 0.0);
    amountSlider.setTitle("Route amount");
    amountSlider.setDescription("Signed modulation depth from minus one to plus one");
    amountSlider.setTooltip("Signed route amount; double click resets to zero");
    amountSlider.onValueChange = [this]
    {
        if (!refreshingControls)
            setSelectedRouteAmount(static_cast<float>(amountSlider.getValue()));
    };
    amountValue.setBorderSize({});
    amountValue.setComponentID("matrix-inspector-amount-value");
    amountValue.setJustificationType(juce::Justification::centred);
    amountValue.setFont(simpleTechnicalFont(defaultTokens().type.contextualChip));
    amountValue.setInterceptsMouseClicks(false, false);

    statusLeft.setBorderSize({});
    statusLeft.setComponentID("matrix-status-left");
    statusRight.setComponentID("matrix-status-right");
    statusRight.setBorderSize({});
    statusLeft.setFont(simpleTechnicalFont(defaultTokens().type.auxiliary));
    statusRight.setFont(simpleTechnicalFont(defaultTokens().type.auxiliary));
    statusRight.setJustificationType(juce::Justification::centredRight);
    statusLeft.setColour(juce::Label::textColourId,
                         colour(SimpleColourRole::secondaryText, this));
    statusRight.setColour(juce::Label::textColourId,
                          colour(SimpleColourRole::secondaryText, this));

    for (auto* component : { static_cast<juce::Component*>(&titleLabel),
                             static_cast<juce::Component*>(&metadataLabel),
                             static_cast<juce::Component*>(&returnButton),
                             static_cast<juce::Component*>(&matrixHeader),
                             static_cast<juce::Component*>(&routeList),
                             static_cast<juce::Component*>(&addRouteButton),
                             static_cast<juce::Component*>(&recipeButton),
                             static_cast<juce::Component*>(&sourceSettingsButton),
                             static_cast<juce::Component*>(&sourceButton),
                             static_cast<juce::Component*>(&curveButton),
                             static_cast<juce::Component*>(&amountSlider),
                             static_cast<juce::Component*>(&amountValue),
                             static_cast<juce::Component*>(&polarityButton),
                             static_cast<juce::Component*>(&destinationButton),
                             static_cast<juce::Component*>(&auxiliaryButton),
                             static_cast<juce::Component*>(&enabledButton),
                             static_cast<juce::Component*>(&deleteButton),
                             static_cast<juce::Component*>(&statusLeft),
                             static_cast<juce::Component*>(&statusRight) })
        addAndMakeVisible(component);
}

bool ModulationWorkspace::setState(State next)
{
    const auto report = validateAndNormalise(next);
    if (!report.ok()) return false;
    musicalState = std::move(next);
    if (selectedId != 0)
    {
        const auto found = std::find_if(musicalState.routes.begin(), musicalState.routes.end(),
            [this](const Route& route) { return route.id == selectedId; });
        if (found == musicalState.routes.end()) selectedId = 0;
    }
    if (selectedId == 0 && !musicalState.routes.empty())
        selectedId = musicalState.routes.front().id;
    for (int index = 0; index < macroCount; ++index)
        macroCards[static_cast<std::size_t>(index)]->setData(
            musicalState.macros[static_cast<std::size_t>(index)].name,
            macros[static_cast<std::size_t>(index)]);
    routeList.updateContent();
    refreshRouteControls();
    if (sourceEditorVisible())
        sourceEditor->setData(musicalState, sourceEditor->selectedSourceIndex());
    updateTitle();
    repaint();
    return true;
}

void ModulationWorkspace::setDestinationOptions(std::vector<DestinationOption> next)
{
    destinations = std::move(next);
    refreshRouteControls();
    repaintMatrix();
}

void ModulationWorkspace::setMacroValues(const std::array<float, macroCount>& next)
{
    for (int index = 0; index < macroCount; ++index)
    {
        macros[static_cast<std::size_t>(index)] = juce::jlimit(0.0f, 1.0f,
            next[static_cast<std::size_t>(index)]);
        macroCards[static_cast<std::size_t>(index)]->setData(
            musicalState.macros[static_cast<std::size_t>(index)].name,
            macros[static_cast<std::size_t>(index)]);
    }
}

void ModulationWorkspace::setSourceCapabilities(SourceCapabilities next)
{
    sourceCapabilities = next;
    routeList.updateContent();
    refreshRouteControls();
    repaintMatrix();
}

void ModulationWorkspace::setMotionRecipeOptions(std::vector<MotionRecipeOption> next)
{
    motionRecipes = std::move(next);
    recipeButton.setVisible(!motionRecipes.empty() && !curveEditorVisible()
                            && !sourceEditorVisible());
    resized();
}

void ModulationWorkspace::setTelemetry(const Runtime::TelemetrySnapshot& next)
{
    telemetry = next;
    hasTelemetry = true;
    for (auto& card : macroCards)
        if (card != nullptr) card->repaint();
    routeList.repaint();
    repaintMatrix();
}

SourcePresentation ModulationWorkspace::sourcePresentation(
    const SourceId& source) const noexcept
{
    SourcePresentation result;
    if (source.isMacro())
    {
        const auto index = source.macroIndex() - 1;
        if (juce::isPositiveAndBelow(index, macroCount))
            result.value = hasTelemetry
                ? telemetry.sourceMacros[static_cast<std::size_t>(index)]
                : macros[static_cast<std::size_t>(index)];
        return result;
    }

    const auto analysisIndex = source.analysisSourceIndex();
    const auto midiIndex = source.midiSourceIndex();
    int runtimeIndex = analysisIndex;
    if (source == SourceId::randomHold()) runtimeIndex = randomHoldSourceIndex;
    else if (midiIndex >= 0) runtimeIndex = midiSourceFirstIndex + midiIndex;

    const auto externalSidechain = analysisIndex > 0;
    if (externalSidechain && !sourceCapabilities.externalSidechainSupported)
    {
        result.availability = SourceAvailability::unsupported;
        return result;
    }

    if (juce::isPositiveAndBelow(runtimeIndex, runtimeSourceCount) && hasTelemetry)
    {
        const auto& live = telemetry.sources[static_cast<std::size_t>(runtimeIndex)];
        result.value = live.value;
        result.clipped = live.clipped;
        result.analysisDelaySamples = live.analysisDelaySamples;
        if (externalSidechain && !live.available)
            result.availability = SourceAvailability::noBus;
    }
    else if (externalSidechain)
    {
        result.availability = SourceAvailability::noBus;
    }
    return result;
}

float ModulationWorkspace::macroMeterValue(int index) const noexcept
{
    if (!juce::isPositiveAndBelow(index, macroCount)) return 0.0f;
    return juce::jlimit(0.0f, 1.0f, hasTelemetry
        ? telemetry.sourceMacros[static_cast<std::size_t>(index)]
        : macros[static_cast<std::size_t>(index)]);
}

float ModulationWorkspace::destinationMeterValue(const juce::String& id,
                                                  bool& available,
                                                  bool& clipped) const noexcept
{
    available = false;
    clipped = false;
    const SourceId macro { id };
    const auto macroIndex = macro.macroIndex() - 1;
    if (juce::isPositiveAndBelow(macroIndex, macroCount))
    {
        available = true;
        return macroMeterValue(macroIndex);
    }
    if (!hasTelemetry) return 0.0f;
    const auto found = std::find_if(destinations.begin(), destinations.end(),
        [&id](const DestinationOption& option) { return option.id == id; });
    if (found == destinations.end()
        || !juce::isPositiveAndBelow(found->telemetryIndex,
                                     Runtime::maxDestinationCount)
        || found->telemetryIndex >= telemetry.destinationCount)
        return 0.0f;
    const auto& live = telemetry.destinations[
        static_cast<std::size_t>(found->telemetryIndex)];
    available = true;
    clipped = live.clamped;
    return juce::jlimit(0.0f, 1.0f, live.effective);
}

int ModulationWorkspace::getNumRows()
{
    return static_cast<int>(musicalState.routes.size());
}

juce::Component* ModulationWorkspace::refreshComponentForRow(
    int rowNumber, bool rowIsSelected, juce::Component* existing)
{
    auto* row = dynamic_cast<RouteRowComponent*>(existing);
    if (row == nullptr)
    {
        delete existing;
        row = new RouteRowComponent(*this);
    }
    if (juce::isPositiveAndBelow(rowNumber, static_cast<int>(musicalState.routes.size())))
        row->setRoute(rowNumber, musicalState.routes[static_cast<std::size_t>(rowNumber)],
                      rowIsSelected, currentLayout == WorkspaceLayoutMode::wide);
    return row;
}

void ModulationWorkspace::paintListBoxItem(int rowNumber, juce::Graphics& g,
                                           int width, int height, bool selected)
{
    juce::ignoreUnused(rowNumber, g, width, height, selected);
}

void ModulationWorkspace::listBoxItemClicked(int row, const juce::MouseEvent& event)
{
    if (!juce::isPositiveAndBelow(row, static_cast<int>(musicalState.routes.size()))) return;
    selectRoute(musicalState.routes[static_cast<std::size_t>(row)].id);
    juce::ignoreUnused(event);
}

void ModulationWorkspace::listBoxItemDoubleClicked(int row, const juce::MouseEvent&)
{
    if (juce::isPositiveAndBelow(row, static_cast<int>(musicalState.routes.size())))
    {
        selectRoute(musicalState.routes[static_cast<std::size_t>(row)].id);
        openCurveEditor();
    }
}

void ModulationWorkspace::selectedRowsChanged(int row)
{
    if (juce::isPositiveAndBelow(row, static_cast<int>(musicalState.routes.size())))
    {
        selectedId = musicalState.routes[static_cast<std::size_t>(row)].id;
        refreshRouteControls();
    }
}

Route* ModulationWorkspace::selectedRoute() noexcept
{
    const auto found = std::find_if(musicalState.routes.begin(), musicalState.routes.end(),
        [this](const Route& route) { return route.id == selectedId; });
    return found == musicalState.routes.end() ? nullptr : &*found;
}

const Route* ModulationWorkspace::selectedRoute() const noexcept
{
    const auto found = std::find_if(musicalState.routes.begin(), musicalState.routes.end(),
        [this](const Route& route) { return route.id == selectedId; });
    return found == musicalState.routes.end() ? nullptr : &*found;
}

bool ModulationWorkspace::selectRoute(std::uint32_t id)
{
    const auto found = std::find_if(musicalState.routes.begin(), musicalState.routes.end(),
        [id](const Route& route) { return route.id == id; });
    if (found == musicalState.routes.end()) return false;
    selectedId = id;
    routeList.selectRow(static_cast<int>(std::distance(musicalState.routes.begin(), found)));
    refreshRouteControls();
    repaintMatrix();
    return true;
}

void ModulationWorkspace::focusMacro(int zeroBasedIndex)
{
    preferredMacroSource = juce::jlimit(0, macroCount - 1, zeroBasedIndex);
    const auto oneBased = preferredMacroSource + 1;
    const auto found = std::find_if(musicalState.routes.begin(), musicalState.routes.end(),
        [oneBased](const Route& route) { return route.source.macroIndex() == oneBased; });
    if (found != musicalState.routes.end())
        selectRoute(found->id);
    else
    {
        selectedId = 0;
        routeList.deselectAllRows();
        refreshRouteControls();
        repaintMatrix();
    }
    routeList.grabKeyboardFocus();
}

bool ModulationWorkspace::addRoute()
{
    if (musicalState.routes.size() >= maxRouteCount) return false;
    Route route;
    route.source = SourceId::macro(preferredMacroSource + 1);
    route.destinationId = !destinations.empty() ? destinations.front().id : "unassigned";
    route.amount = 0.0f;
    route.curve = makeLinearCurve();
    route.auxCurve = makeLinearCurve();
    if (!appendRoute(musicalState, route)) return false;
    selectedId = musicalState.routes.back().id;
    stateDidChange();
    routeList.selectRow(static_cast<int>(musicalState.routes.size()) - 1);
    return true;
}

bool ModulationWorkspace::removeSelectedRoute()
{
    if (selectedId == 0) return false;
    const auto oldIndex = routeList.getSelectedRow();
    if (!removeRoute(musicalState, selectedId)) return false;
    if (musicalState.routes.empty()) selectedId = 0;
    else
    {
        const auto next = juce::jlimit(0, static_cast<int>(musicalState.routes.size()) - 1,
                                       oldIndex);
        selectedId = musicalState.routes[static_cast<std::size_t>(next)].id;
    }
    stateDidChange();
    if (selectedId != 0) selectRoute(selectedId);
    return true;
}

bool ModulationWorkspace::setSelectedRouteAmount(float amount)
{
    auto* route = selectedRoute();
    if (route == nullptr || !std::isfinite(amount)) return false;
    route->amount = juce::jlimit(-1.0f, 1.0f, amount);
    stateDidChange();
    return true;
}

bool ModulationWorkspace::setSelectedRoutePolarity(Polarity polarity)
{
    auto* route = selectedRoute();
    if (route == nullptr) return false;
    route->polarity = polarity;
    stateDidChange();
    return true;
}

bool ModulationWorkspace::setSelectedRouteEnabled(bool enabled)
{
    auto* route = selectedRoute();
    if (route == nullptr) return false;
    route->enabled = enabled;
    stateDidChange();
    return true;
}

void ModulationWorkspace::stateDidChange()
{
    auto candidate = musicalState;
    const auto report = validateAndNormalise(candidate);
    if (report.ok()) musicalState = std::move(candidate);
    routeList.updateContent();
    refreshRouteControls();
    updateTitle();
    repaintMatrix();
    if (callbacks.stateChanged) callbacks.stateChanged(musicalState);
}

void ModulationWorkspace::refreshRouteControls()
{
    refreshingControls = true;
    const auto* route = selectedRoute();
    const auto available = route != nullptr;
    for (auto* control : { static_cast<juce::Component*>(&sourceButton),
                           static_cast<juce::Component*>(&curveButton),
                           static_cast<juce::Component*>(&amountSlider),
                           static_cast<juce::Component*>(&polarityButton),
                           static_cast<juce::Component*>(&destinationButton),
                           static_cast<juce::Component*>(&auxiliaryButton),
                           static_cast<juce::Component*>(&enabledButton),
                           static_cast<juce::Component*>(&deleteButton) })
        control->setEnabled(available);
    if (route != nullptr)
    {
        sourceButton.setButtonText(sourceLabel(route->source, route->polarity));
        curveButton.setButtonText(route->curve == makeLinearCurve() ? "CURVE LINEAR"
                                                                    : "CURVE CUSTOM");
        amountSlider.setValue(route->amount, juce::dontSendNotification);
        amountValue.setText(amountText(route->amount), juce::dontSendNotification);
        polarityButton.setButtonText(route->polarity == Polarity::bipolar ? "BI" : "UNI");
        const auto currentDestination = destinationLabel(route->destinationId);
        destinationButton.setButtonText(currentDestination);
        const auto destinationDescription = "Current route destination: " + currentDestination
                                          + ". Activate to change it.";
        destinationButton.setDescription(destinationDescription);
        destinationButton.setTooltip(destinationDescription);
        auxiliaryButton.setButtonText(route->auxSource.isNone() ? "AUX NONE"
            : "AUX " + sourceLabel(route->auxSource, route->auxPolarity));
        enabledButton.setButtonText(route->enabled ? "ON" : "BYPASS");
    }
    else
    {
        sourceButton.setButtonText("SOURCE");
        curveButton.setButtonText("CURVE");
        amountValue.setText("--", juce::dontSendNotification);
        destinationButton.setButtonText("DESTINATION");
        destinationButton.setDescription("No route is selected");
        destinationButton.setTooltip("No route is selected");
        auxiliaryButton.setButtonText("AUX NONE");
        enabledButton.setButtonText("ON");
    }
    refreshingControls = false;
}

void ModulationWorkspace::openSourceSelector(bool auxiliary)
{
    if (selectedRoute() == nullptr) return;
    std::vector<DestinationOption> options;
    if (auxiliary) options.push_back({ "none", "AUX", "NONE", true, {} });
    const auto destination = std::find_if(destinations.begin(), destinations.end(),
        [this](const DestinationOption& option)
        {
            return option.id == selectedRoute()->destinationId;
        });
    const auto audioDestination = destination != destinations.end()
        && destination->domain == Runtime::ModulationDomain::audioSignal;
    if (auxiliary && audioDestination)
    {
        showChoices("SELECT AUX SOURCE", std::move(options),
            [this](const DestinationOption&)
            {
                if (auto* route = selectedRoute())
                {
                    route->auxSource = SourceId::none();
                    stateDidChange();
                }
            });
        return;
    }
    const auto macroSourceAllowed = !audioDestination
        && SourceId { selectedRoute()->destinationId }.macroIndex() == 0;
    for (int index = 1; index <= macroCount; ++index)
        options.push_back({ "macro:" + juce::String(index), "MACROS",
                            musicalState.macros[static_cast<std::size_t>(index - 1)].name,
                            macroSourceAllowed, macroSourceAllowed ? juce::String {}
                                : juce::String("Macro destinations cannot depend on Macros") });
    const auto addAudioSource = [this, &options, audioDestination](const SourceId& id,
                                                                   const juce::String& label)
    {
        const auto status = sourcePresentation(id).availability;
        auto visibleLabel = label;
        const auto carrier = id.analysisSourceIndex() == 4;
        auto selectable = audioDestination ? carrier : !carrier;
        juce::String reason;
        if (!selectable)
            reason = audioDestination ? "AUDIO DESTINATION REQUIRES SIDECHAIN / DIRECT"
                                      : "SIDECHAIN / DIRECT REQUIRES AN AUDIO DESTINATION";
        if (status == SourceAvailability::noBus)
            visibleLabel += " / NO BUS";
        else if (status == SourceAvailability::unsupported)
        {
            selectable = false;
            reason = "NOT SUPPORTED BY PRODUCT";
        }
        options.push_back({ id.value, "AUDIO", visibleLabel, selectable, reason });
    };
    addAudioSource(SourceId::inputEnvelope(),
        "INPUT / " + analysisSourceLabel(musicalState.analysisSources[0]));
    addAudioSource(SourceId::sidechainEnvelope(),
        "SC1 / " + analysisSourceLabel(musicalState.analysisSources[1]));
    addAudioSource(SourceId::sidechainAnalysis(2),
        "SC2 / " + analysisSourceLabel(musicalState.analysisSources[2]));
    addAudioSource(SourceId::sidechainAnalysis(3),
        "SC3 / " + analysisSourceLabel(musicalState.analysisSources[3]));
    addAudioSource(SourceId::sidechainAnalysis(4), "SIDECHAIN / DIRECT");
    options.push_back({ SourceId::randomHold().value, "RANDOM", "RANDOM HOLD",
                        !audioDestination,
                        audioDestination ? "AUDIO DESTINATION REQUIRES SIDECHAIN / DIRECT"
                                         : juce::String() });
    for (int oneBased = 2; oneBased <= motionSourceCount; ++oneBased)
    {
        const auto source = SourceId::motion(oneBased);
        options.push_back({ source.value, "MOTION",
                            motionSourceLabel(source.motionSourceIndex()),
                            !audioDestination,
                            audioDestination ? "AUDIO DESTINATION REQUIRES SIDECHAIN / DIRECT"
                                             : juce::String() });
    }
    const std::array<std::pair<MidiSourceType, const char*>, midiSourceCount> midiOptions {{
        { MidiSourceType::note, "NOTE" },
        { MidiSourceType::velocity, "VELOCITY" },
        { MidiSourceType::gate, "GATE" },
        { MidiSourceType::modWheel, "MOD WHEEL" },
        { MidiSourceType::pitchBend, "PITCH BEND" },
        { MidiSourceType::channelPressure, "PRESSURE" },
        { MidiSourceType::controllerA, "CC A" },
        { MidiSourceType::controllerB, "CC B" }
    }};
    for (const auto& [type, label] : midiOptions)
    {
        const auto id = SourceId::midi(type).value;
        options.push_back({ id, "MIDI", label, !audioDestination,
                            audioDestination ? "AUDIO DESTINATION REQUIRES SIDECHAIN / DIRECT"
                                             : juce::String() });
    }
    showChoices(auxiliary ? "SELECT AUX SOURCE" : "SELECT SOURCE", std::move(options),
        [this, auxiliary](const DestinationOption& choice)
        {
            auto* route = selectedRoute();
            if (route == nullptr) return;
            SourceId source { choice.id };
            if (auxiliary)
            {
                route->auxSource = source;
            }
            else
            {
                route->source = source;
            }
            stateDidChange();
        });
}

void ModulationWorkspace::openMotionRecipeSelector()
{
    if (motionRecipes.empty() || !callbacks.recipeRequested) return;
    std::vector<DestinationOption> choices;
    choices.reserve(motionRecipes.size());
    for (const auto& recipe : motionRecipes)
        choices.push_back({ recipe.id, "MOTION RECIPE", recipe.label,
                            recipe.available, recipe.unavailableReason });
    showChoices("INSTALL RECIPE / MACRO " + juce::String(preferredMacroSource + 1),
                std::move(choices),
                [this](const DestinationOption& choice)
                {
                    if (callbacks.recipeRequested(choice.id, preferredMacroSource + 1))
                    {
                        closeSelector();
                        routeList.updateContent();
                        refreshRouteControls();
                        repaintMatrix();
                    }
                });
}

void ModulationWorkspace::openDestinationSelector()
{
    const auto* route = selectedRoute();
    if (route == nullptr) return;
    auto choices = destinations;
    const auto macrosAllowed = !route->source.isMacro() && !route->auxSource.isMacro();
    for (int index = 1; index <= macroCount; ++index)
        choices.push_back({ "macro:" + juce::String(index), "MACROS",
                            musicalState.macros[static_cast<std::size_t>(index - 1)].name,
                            macrosAllowed, macrosAllowed ? juce::String {}
                                : juce::String("Macro destinations require a non-Macro source") });
    showChoices("SELECT DESTINATION", std::move(choices),
        [this](const DestinationOption& choice)
        {
            if (auto* route = selectedRoute())
            {
                route->destinationId = choice.id;
                if (choice.domain == Runtime::ModulationDomain::audioSignal)
                {
                    route->source = SourceId::sidechainAnalysis(4);
                    route->auxSource = SourceId::none();
                }
                else if (route->source.analysisSourceIndex() == 4)
                    route->source = SourceId::inputEnvelope();
                stateDidChange();
            }
        });
}

void ModulationWorkspace::showChoices(juce::String title,
                                      std::vector<DestinationOption> choices,
                                      std::function<void(const DestinationOption&)> onChosen)
{
    closeCurveEditor();
    closeSourceEditor();
    choiceOverlay->show(std::move(title), std::move(choices), std::move(onChosen));
    resized();
}

bool ModulationWorkspace::selectorVisible() const noexcept
{
    return choiceOverlay != nullptr && choiceOverlay->isVisible();
}

void ModulationWorkspace::setSelectorSearchText(const juce::String& text)
{
    if (choiceOverlay != nullptr) choiceOverlay->setSearch(text);
}

int ModulationWorkspace::visibleSelectorChoiceCount() const noexcept
{
    return choiceOverlay != nullptr ? choiceOverlay->visibleCount() : 0;
}

bool ModulationWorkspace::chooseVisibleSelectorItem(int index)
{
    return choiceOverlay != nullptr && choiceOverlay->chooseVisible(index);
}

void ModulationWorkspace::closeSelector()
{
    if (choiceOverlay != nullptr) choiceOverlay->setVisible(false);
}

bool ModulationWorkspace::openSourceEditor(int sourceIndex)
{
    if (sourceEditor == nullptr) return false;
    closeSelector();
    closeCurveEditor();
    sourceEditor->setData(musicalState, sourceIndex);
    sourceEditor->setVisible(true);
    updateTitle();
    resized();
    sourceEditor->grabKeyboardFocus();
    return true;
}

void ModulationWorkspace::closeSourceEditor()
{
    if (sourceEditor == nullptr || !sourceEditor->isVisible()) return;
    sourceEditor->setVisible(false);
    updateTitle();
    resized();
}

bool ModulationWorkspace::sourceEditorVisible() const noexcept
{
    return sourceEditor != nullptr && sourceEditor->isVisible();
}

bool ModulationWorkspace::setAnalysisSourceDetector(int sourceIndex,
                                                    DetectorState detector)
{
    if (!juce::isPositiveAndBelow(sourceIndex, analysisSourceCount)) return false;
    auto candidate = musicalState;
    candidate.analysisSources[static_cast<std::size_t>(sourceIndex)].detector = detector;
    if (!validateAndNormalise(candidate).ok()) return false;
    musicalState = std::move(candidate);
    stateDidChange();
    if (sourceEditorVisible()) sourceEditor->setData(musicalState, sourceIndex);
    return true;
}

bool ModulationWorkspace::setAnalysisSourceFeature(int sourceIndex,
                                                   AnalysisFeature feature)
{
    if (!juce::isPositiveAndBelow(sourceIndex, analysisSourceCount))
        return false;
    auto candidate = musicalState;
    candidate.analysisSources[static_cast<std::size_t>(sourceIndex)].feature = feature;
    if (!validateAndNormalise(candidate).ok()) return false;
    musicalState = std::move(candidate);
    stateDidChange();
    if (sourceEditorVisible()) sourceEditor->setData(musicalState, sourceIndex);
    return true;
}

bool ModulationWorkspace::setRandomHoldSettings(RandomHoldState random)
{
    auto candidate = musicalState;
    candidate.randomHold = std::move(random);
    if (!validateAndNormalise(candidate).ok()) return false;
    musicalState = std::move(candidate);
    stateDidChange();
    if (sourceEditorVisible())
        sourceEditor->setData(musicalState, randomHoldSourceIndex);
    return true;
}

bool ModulationWorkspace::setMidiSourceSettings(int sourceIndex, MidiSourceState midi)
{
    if (!juce::isPositiveAndBelow(sourceIndex, midiSourceCount)) return false;
    auto candidate = musicalState;
    candidate.midiSources[static_cast<std::size_t>(sourceIndex)] = std::move(midi);
    if (!validateAndNormalise(candidate).ok()) return false;
    musicalState = std::move(candidate);
    stateDidChange();
    if (sourceEditorVisible())
        sourceEditor->setData(musicalState, midiSourceFirstIndex + sourceIndex);
    return true;
}

bool ModulationWorkspace::openCurveEditor()
{
    const auto* route = selectedRoute();
    if (route == nullptr) return false;
    closeSelector();
    closeSourceEditor();
    curveEditor->begin(route->curve,
        sourceLabel(route->source, route->polarity) + "  ->  "
        + destinationLabel(route->destinationId));
    curveEditor->setVisible(true);
    curveEditor->toFront(true);
    updateTitle();
    if (auto* parent = getParentComponent()) parent->resized();
    resized();
    curveEditor->grabKeyboardFocus();
    return true;
}

void ModulationWorkspace::closeCurveEditor()
{
    if (curveEditor == nullptr || !curveEditor->isVisible()) return;
    curveEditor->setVisible(false);
    updateTitle();
    if (auto* parent = getParentComponent()) parent->resized();
    resized();
    routeList.grabKeyboardFocus();
}

bool ModulationWorkspace::curveEditorVisible() const noexcept
{
    return curveEditor != nullptr && curveEditor->isVisible();
}

bool ModulationWorkspace::addCurvePoint(float x, float y)
{
    return curveEditorVisible() && curveEditor->addPoint(x, y);
}

bool ModulationWorkspace::doubleClickCurveAt(float x, float y)
{
    return curveEditorVisible() && curveEditor->doubleClickAt(x, y);
}

bool ModulationWorkspace::moveSelectedCurvePoint(float x, float y)
{
    return curveEditorVisible() && curveEditor->movePoint(x, y);
}

bool ModulationWorkspace::setSelectedCurvePointExact(float x, float y)
{
    return curveEditorVisible() && curveEditor->setPointExact(x, y);
}

bool ModulationWorkspace::selectCurveSegment(int segmentIndex)
{
    return curveEditorVisible() && curveEditor->selectSegment(segmentIndex);
}

bool ModulationWorkspace::setSelectedCurveSegmentCurvature(float curvature)
{
    return curveEditorVisible() && curveEditor->setSegmentCurvature(curvature);
}

bool ModulationWorkspace::resetSelectedCurveSegment()
{
    return curveEditorVisible() && curveEditor->resetSegment();
}

bool ModulationWorkspace::deleteSelectedCurvePoint()
{
    return curveEditorVisible() && curveEditor->deletePoint();
}

bool ModulationWorkspace::resetSelectedCurvePoint()
{
    return curveEditorVisible() && curveEditor->resetPoint();
}

void ModulationWorkspace::resetCurveLinear()
{
    if (curveEditorVisible()) curveEditor->resetLinear();
}

bool ModulationWorkspace::undoCurveEdit()
{
    return curveEditorVisible() && curveEditor->undo();
}

bool ModulationWorkspace::redoCurveEdit()
{
    return curveEditorVisible() && curveEditor->redo();
}

void ModulationWorkspace::setCurveSnap(bool enabled)
{
    if (curveEditor != nullptr) curveEditor->setSnap(enabled);
}

bool ModulationWorkspace::curveSnapEnabled() const noexcept
{
    return curveEditor != nullptr && curveEditor->snapEnabled();
}

void ModulationWorkspace::setCurveGrid(CurveGrid grid)
{
    if (curveEditor != nullptr) curveEditor->setGrid(grid);
}

CurveGrid ModulationWorkspace::curveGrid() const noexcept
{
    return curveEditor != nullptr ? curveEditor->currentGrid() : CurveGrid::eightByFour;
}

juce::String ModulationWorkspace::sourceLabel(const SourceId& source,
                                              Polarity polarity) const
{
    juce::ignoreUnused(polarity);
    if (source.isMacro())
    {
        const auto index = source.macroIndex() - 1;
        if (juce::isPositiveAndBelow(index, macroCount))
            return musicalState.macros[static_cast<std::size_t>(index)].name;
    }
    const auto withStatus = [this, &source](juce::String label)
    {
        const auto status = sourcePresentation(source).availability;
        if (status == SourceAvailability::noBus) label += " / NO BUS";
        else if (status == SourceAvailability::unsupported) label += " / UNSUPPORTED";
        return label;
    };
    if (source == SourceId::inputEnvelope())
        return "INPUT / " + analysisSourceLabel(musicalState.analysisSources[0]);
    if (source == SourceId::sidechainEnvelope())
        return withStatus("SC1 / " + analysisSourceLabel(musicalState.analysisSources[1]));
    if (source == SourceId::sidechainAnalysis(2))
        return withStatus("SC2 / " + analysisSourceLabel(musicalState.analysisSources[2]));
    if (source == SourceId::sidechainAnalysis(3))
        return withStatus("SC3 / " + analysisSourceLabel(musicalState.analysisSources[3]));
    if (source == SourceId::sidechainAnalysis(4))
        return withStatus("SIDECHAIN / DIRECT");
    if (source == SourceId::randomHold()) return "RANDOM HOLD";
    if (const auto motion = source.motionSourceIndex(); motion > 0)
        return motionSourceLabel(motion);
    const auto midiIndex = source.midiSourceIndex();
    if (midiIndex >= 0)
    {
        constexpr std::array<const char*, midiSourceCount> labels {
            "NOTE", "VELOCITY", "GATE", "MOD WHEEL", "PITCH BEND",
            "PRESSURE", "CC A", "CC B"
        };
        return labels[static_cast<std::size_t>(midiIndex)];
    }
    if (source.isNone()) return "NONE";
    return source.value;
}

juce::String ModulationWorkspace::motionSourceLabel(int motionSourceIndex) const
{
    if (motionSourceIndex <= 0 || motionSourceIndex >= motionSourceCount)
        return "MOTION";
    const auto algorithm = musicalState.motionSources[
        static_cast<std::size_t>(motionSourceIndex - 1)].algorithm;
    juce::String name;
    switch (algorithm)
    {
        case MotionAlgorithm::smoothRandom: name = "SMOOTH RANDOM"; break;
        case MotionAlgorithm::drift: name = "DRIFT"; break;
        case MotionAlgorithm::harmonic: name = "HARMONIC"; break;
        case MotionAlgorithm::staticRandom: name = "STATIC RANDOM"; break;
        case MotionAlgorithm::organicRandom: name = "ORGANIC RANDOM"; break;
        case MotionAlgorithm::adaptiveChaos: name = "ADAPTIVE CHAOS"; break;
        case MotionAlgorithm::adaptiveTonal: name = "ADAPTIVE TONAL"; break;
        case MotionAlgorithm::correlatedVariation: name = "CORRELATED VARIATION"; break;
        case MotionAlgorithm::componentInstability: name = "COMPONENT INSTABILITY"; break;
    }
    return "MOTION " + juce::String(motionSourceIndex + 1) + " / " + name;
}

juce::String ModulationWorkspace::destinationLabel(const juce::String& id) const
{
    const SourceId macro { id };
    const auto macroIndex = macro.macroIndex() - 1;
    if (juce::isPositiveAndBelow(macroIndex, macroCount))
        return "MACROS / " + musicalState.macros[static_cast<std::size_t>(macroIndex)].name;
    const auto found = std::find_if(destinations.begin(), destinations.end(),
        [&id](const DestinationOption& item) { return item.id == id; });
    if (found == destinations.end()) return id;
    auto label = found->group + " / " + found->label;
    if (!found->available && found->unavailableReason.isNotEmpty())
        label += " / " + found->unavailableReason;
    return label;
}

void ModulationWorkspace::updateTitle()
{
    const auto curveVisible = curveEditor != nullptr && curveEditor->isVisible();
    const auto sourcesVisible = sourceEditorVisible();
    const auto editorVisible = curveVisible || sourcesVisible;
    returnButton.setTitle(editorVisible ? "Return to Macros matrix" : "Return to product");
    returnButton.setDescription(editorVisible
        ? "Close the editor and return to the route matrix"
        : "Return to the previous product surface");
    returnButton.setTooltip(returnButton.getDescription());
    titleLabel.setText(curveVisible ? "ROUTE / TRANSFER CURVE"
        : sourcesVisible ? "MACROS / SOURCES" : "MACROS / MATRIX",
                       juce::dontSendNotification);
    juce::String curveContext;
    if (curveVisible)
        if (const auto* route = selectedRoute(); route != nullptr)
            curveContext = sourceLabel(route->source, route->polarity) + "  ->  "
                         + destinationLabel(route->destinationId);
    metadataLabel.setText(curveVisible ? curveContext
        : sourcesVisible ? juce::String(visibleSourceProfileCount) + " SOURCE PROFILES"
        : juce::String(musicalState.routes.size()) + " / "
              + juce::String(maxRouteCount) + " ROUTES",
        juce::dontSendNotification);
    statusLeft.setText("ROUTES " + juce::String(musicalState.routes.size())
                       + " / 64  /  SOURCE PROFILES " + juce::String(visibleSourceProfileCount),
                       juce::dontSendNotification);
    statusRight.setText(sourcesVisible ? "AUDIO + RANDOM + MIDI"
        : curveVisible
        ? (currentLayout == WorkspaceLayoutMode::compact
               ? "DRAG DIAMOND: CURVE  /  SHIFT: FINE"
               : "DOUBLE CLICK: ADD / DELETE  /  DRAG DIAMOND: CURVE  /  SHIFT: FINE")
        : "ENTER: EDIT  /  DEL: REMOVE  /  TAB: NEXT FIELD",
        juce::dontSendNotification);
    addRouteButton.setEnabled(musicalState.routes.size() < maxRouteCount);
}

void ModulationWorkspace::paint(juce::Graphics& g)
{
    g.fillAll(colour(SimpleColourRole::background, this));
    g.setColour(colour(SimpleColourRole::divider, this));
    const auto left = static_cast<float>(SharedSurfaceLayout::workspaceHorizontalInset);
    const auto right = static_cast<float>(getWidth()
        - SharedSurfaceLayout::workspaceHorizontalInset);
    g.drawHorizontalLine(titleArea.getBottom(), left, right);
        if (!curveEditorVisible() && !sourceEditorVisible())
    {
        if (!inspectorArea.isEmpty())
            g.drawHorizontalLine(inspectorArea.getY(), left, right);
    }
    if (!curveEditorVisible())
        g.drawHorizontalLine(statusArea.getY(), left, right);
}

void ModulationWorkspace::paintOverChildren(juce::Graphics& g)
{
    if (!routeList.isVisible() || !shouldPaintKeyboardFocus(routeList)) return;
    auto bounds = routeList.getBounds().toFloat().reduced(2.0f);
    g.setColour(colour(SimpleColourRole::focus, this));
    const auto thickness = static_cast<float>(defaultTokens().interaction.focusRingWidth);
    g.drawLine(bounds.getX(), bounds.getY(), bounds.getRight(), bounds.getY(), thickness);
    g.drawLine(bounds.getX(), bounds.getBottom(), bounds.getRight(), bounds.getBottom(), thickness);
}

void ModulationWorkspace::resized()
{
    // The full modulation workspace is a canonical product surface. Host
    // editors must open it at preferredEditorSize(); responsive fallbacks made
    // the same workflow change structure depending on the originating editor.
    currentLayout = WorkspaceLayoutMode::wide;
    auto area = getLocalBounds().reduced(
        SharedSurfaceLayout::workspaceHorizontalInset, 0);
    titleArea = area.removeFromTop(titleHeight);
    auto title = titleArea.withSizeKeepingCentre(titleArea.getWidth(), 34);
    returnButton.setBounds(title.removeFromRight(canonicalActionWidth));
    title.removeFromRight(canonicalGap);
    addRouteButton.setBounds(title.removeFromRight(canonicalActionWidth));
    title.removeFromRight(canonicalGap);
    recipeButton.setBounds(title.removeFromRight(canonicalActionWidth));
    title.removeFromRight(canonicalGap);
    sourceSettingsButton.setBounds(title.removeFromRight(canonicalActionWidth));
    title.removeFromRight(canonicalGap);
    const auto metadataWidth = currentLayout == WorkspaceLayoutMode::compact ? 0 : 160;
    metadataLabel.setVisible(metadataWidth > 0);
    metadataLabel.setBounds(title.removeFromRight(metadataWidth));
    titleLabel.setBounds(title);
    area.removeFromTop(canonicalGap);
    statusArea = area.removeFromBottom(statusHeight);
    auto statusColumns = statusArea;
    constexpr int statusGap = 8;
    const auto statusColumnWidth = (statusColumns.getWidth() - statusGap) / 2;
    statusLeft.setBounds(statusColumns.removeFromLeft(statusColumnWidth));
    statusColumns.removeFromLeft(statusGap);
    statusRight.setBounds(statusColumns);

    const auto curveVisible = curveEditorVisible();
    const auto sourcesVisible = sourceEditorVisible();
    const auto editorVisible = curveVisible || sourcesVisible;
    sourceSettingsButton.setVisible(!editorVisible);
    recipeButton.setVisible(!editorVisible && !motionRecipes.empty());
    for (auto& card : macroCards) card->setVisible(!editorVisible);
    for (auto* component : { static_cast<juce::Component*>(&matrixHeader),
                             static_cast<juce::Component*>(&routeList),
                             static_cast<juce::Component*>(&addRouteButton),
                             static_cast<juce::Component*>(&recipeButton),
                             static_cast<juce::Component*>(&sourceButton),
                             static_cast<juce::Component*>(&curveButton),
                             static_cast<juce::Component*>(&amountSlider),
                             static_cast<juce::Component*>(&amountValue),
                             static_cast<juce::Component*>(&polarityButton),
                             static_cast<juce::Component*>(&destinationButton),
                             static_cast<juce::Component*>(&auxiliaryButton),
                             static_cast<juce::Component*>(&enabledButton),
                             static_cast<juce::Component*>(&deleteButton) })
        component->setVisible(!editorVisible);
    for (auto& header : routeHeaders)
        header.setVisible(!editorVisible && currentLayout == WorkspaceLayoutMode::wide);
    matrixHeader.setVisible(!editorVisible && currentLayout != WorkspaceLayoutMode::wide);
    const auto inspectorVisible = !editorVisible
                               && currentLayout != WorkspaceLayoutMode::wide;
    for (auto* component : { static_cast<juce::Component*>(&sourceButton),
                             static_cast<juce::Component*>(&curveButton),
                             static_cast<juce::Component*>(&amountSlider),
                             static_cast<juce::Component*>(&amountValue),
                             static_cast<juce::Component*>(&polarityButton),
                             static_cast<juce::Component*>(&destinationButton),
                             static_cast<juce::Component*>(&auxiliaryButton),
                             static_cast<juce::Component*>(&enabledButton),
                             static_cast<juce::Component*>(&deleteButton) })
        component->setVisible(inspectorVisible);

    if (curveVisible)
    {
        const auto shared = TR::Curves::UI::CurveEditorLayout::calculate(getLocalBounds());
        titleArea = shared.title;
        auto curveTitle = titleArea;
        auto titleInspector = curveTitle.removeFromRight(
            TR::Curves::UI::CurveEditorLayout::inspectorWidth);
        returnButton.setBounds(titleInspector.removeFromRight(canonicalActionWidth)
            .withSizeKeepingCentre(canonicalActionWidth,
                                   TR::Curves::UI::CurveEditorLayout::controlHeight));
        metadataLabel.setVisible(true);
        metadataLabel.setBounds(curveTitle.removeFromRight(260));
        titleLabel.setBounds(curveTitle);
        statusArea = shared.status;
        auto curveStatusColumns = statusArea;
        const auto curveStatusColumnWidth =
            (curveStatusColumns.getWidth() - canonicalGap) / 2;
        statusLeft.setBounds(curveStatusColumns.removeFromLeft(curveStatusColumnWidth));
        curveStatusColumns.removeFromLeft(canonicalGap);
        statusRight.setBounds(curveStatusColumns);
        macroArea = {};
        matrixArea = shared.body;
        inspectorArea = {};
        curveEditor->setBounds(shared.toolbar.getUnion(shared.body));
        if (choiceOverlay != nullptr) choiceOverlay->setBounds(shared.body);
        return;
    }
    if (sourcesVisible)
    {
        macroArea = {};
        matrixArea = area;
        inspectorArea = {};
        sourceEditor->setBounds(area);
        if (choiceOverlay != nullptr) choiceOverlay->setBounds(area);
        return;
    }

    const auto macroHeight = currentLayout == WorkspaceLayoutMode::wide ? 72 : 126;
    macroArea = area.removeFromTop(macroHeight);
    layoutMacroCards(macroArea);
    area.removeFromTop(canonicalGap);
    inspectorArea = {};
    auto matrixHeaderArea = area.removeFromTop(34);
    if (currentLayout == WorkspaceLayoutMode::wide)
    {
        const auto columns = calculateRouteColumns(matrixHeaderArea);
        const std::array headerBounds { columns.number, columns.source, columns.curve,
            columns.amount, columns.polarity, columns.destination, columns.auxiliary };
        for (std::size_t index = 0; index < routeHeaders.size(); ++index)
            routeHeaders[index].setBounds(headerBounds[index]);
    }
    else
    {
        matrixHeader.setBounds(matrixHeaderArea);
        matrixHeader.setText("ROUTES  /  SOURCE -> DESTINATION  /  AMOUNT + AUX",
                             juce::dontSendNotification);
    }
    if (currentLayout == WorkspaceLayoutMode::wide)
    {
        matrixArea = area;
    }
    else
    {
        constexpr int inspectorHeight = 76;
        constexpr int inspectorGap = canonicalGap;
        const auto availableListHeight = juce::jmax(
            compactRouteHeight, area.getHeight() - inspectorHeight - inspectorGap);
        matrixArea = area.removeFromTop(availableListHeight);
        area.removeFromTop(juce::jmin(inspectorGap, area.getHeight()));
        inspectorArea = area.removeFromTop(
            juce::jmin(inspectorHeight, area.getHeight()));
    }
    routeList.setBounds(matrixArea);
    routeList.setRowHeight(currentLayout == WorkspaceLayoutMode::wide
                           ? wideRouteHeight : compactRouteHeight);
    routeList.updateContent();
    if (!inspectorArea.isEmpty()) layoutInspector(inspectorArea);
    if (choiceOverlay != nullptr)
        choiceOverlay->setBounds(matrixArea.getUnion(inspectorArea));
}

void ModulationWorkspace::layoutMacroCards(juce::Rectangle<int> bounds)
{
    const auto columns = currentLayout == WorkspaceLayoutMode::wide ? 8 : 4;
    const auto rows = currentLayout == WorkspaceLayoutMode::wide ? 1 : 2;
    const auto gap = canonicalGap;
    const auto usableWidth = bounds.getWidth() - gap * (columns - 1);
    const auto usableHeight = bounds.getHeight() - gap * (rows - 1);
    const auto width = usableWidth / columns;
    const auto widthRemainder = usableWidth % columns;
    const auto height = usableHeight / rows;
    const auto heightRemainder = usableHeight % rows;
    for (int index = 0; index < macroCount; ++index)
    {
        const auto column = index % columns;
        const auto row = index / columns;
        const auto x = bounds.getX() + column * (width + gap)
                     + juce::jmin(column, widthRemainder);
        const auto y = bounds.getY() + row * (height + gap)
                     + juce::jmin(row, heightRemainder);
        macroCards[static_cast<std::size_t>(index)]->setBounds(
            x, y, width + (column < widthRemainder ? 1 : 0),
            height + (row < heightRemainder ? 1 : 0));
    }
}

void ModulationWorkspace::layoutInspector(juce::Rectangle<int> bounds)
{
    const auto gap = canonicalGap;
    auto top = bounds.removeFromTop((bounds.getHeight() - gap) / 2);
    bounds.removeFromTop(gap);
    auto bottom = bounds;
    const auto equalCells = [gap](juce::Rectangle<int> row)
    {
        std::array<juce::Rectangle<int>, 4> result;
        const auto usable = row.getWidth() - gap * 3;
        const auto base = usable / 4;
        const auto remainder = usable % 4;
        for (int index = 0; index < 4; ++index)
        {
            const auto width = base + (index < remainder ? 1 : 0);
            result[static_cast<std::size_t>(index)] = row.removeFromLeft(width);
            if (index < 3) row.removeFromLeft(gap);
        }
        return result;
    };
    const auto topCells = equalCells(top);
    const auto bottomCells = equalCells(bottom);
    sourceButton.setBounds(topCells[0]);
    curveButton.setBounds(topCells[1]);
    polarityButton.setBounds(topCells[2]);
    destinationButton.setBounds(topCells[3]);
    auto amountCell = bottomCells[0];
    const auto valueWidth = juce::jmin(58, amountCell.getWidth() / 3);
    amountValue.setBounds(amountCell.removeFromRight(valueWidth));
    amountSlider.setBounds(amountCell);
    auxiliaryButton.setBounds(bottomCells[1]);
    enabledButton.setBounds(bottomCells[2]);
    deleteButton.setBounds(bottomCells[3]);
}

void ModulationWorkspace::repaintMatrix()
{
    routeList.repaint();
    repaint(inspectorArea);
}

bool ModulationWorkspace::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        if (selectorVisible()) { closeSelector(); return true; }
        if (curveEditorVisible()) { closeCurveEditor(); return true; }
        if (callbacks.returnToProduct) callbacks.returnToProduct();
        return true;
    }
    return false;
}

void ModulationWorkspace::returnKeyPressed(int row)
{
    if (juce::isPositiveAndBelow(row, static_cast<int>(musicalState.routes.size())))
    {
        selectRoute(musicalState.routes[static_cast<std::size_t>(row)].id);
        openCurveEditor();
    }
}

void ModulationWorkspace::deleteKeyPressed(int)
{
    removeSelectedRoute();
}

std::vector<juce::Component*> ModulationWorkspace::keyboardFocusOrder()
{
    if (selectorVisible())
    {
        auto result = std::vector<juce::Component*> { &returnButton };
        const auto overlay = choiceOverlay->focusOrder();
        result.insert(result.end(), overlay.begin(), overlay.end());
        return result;
    }
    if (curveEditorVisible())
    {
        auto result = std::vector<juce::Component*> { &returnButton };
        const auto curveOrder = curveEditor->focusOrder();
        result.insert(result.end(), curveOrder.begin(), curveOrder.end());
        return result;
    }
    if (sourceEditorVisible())
    {
        auto result = std::vector<juce::Component*> { &returnButton };
        const auto sourceOrder = sourceEditor->focusOrder();
        result.insert(result.end(), sourceOrder.begin(), sourceOrder.end());
        return result;
    }
    std::vector<juce::Component*> result {
        &sourceSettingsButton, &addRouteButton, &returnButton
    };
    for (auto& card : macroCards)
    {
        result.push_back(&card->valueControl());
        result.push_back(&card->nameControl());
    }
    result.push_back(&routeList);
    if (currentLayout == WorkspaceLayoutMode::wide)
    {
        const auto collectRouteControls = [&result](auto&& self, juce::Component& parent) -> void
        {
            for (int index = 0; index < parent.getNumChildComponents(); ++index)
            {
                auto* child = parent.getChildComponent(index);
                if (child == nullptr) continue;
                if (child->isVisible() && child->getTitle().startsWith("Route ")
                    && (dynamic_cast<juce::Button*>(child) != nullptr
                        || dynamic_cast<juce::Slider*>(child) != nullptr))
                    result.push_back(child);
                self(self, *child);
            }
        };
        collectRouteControls(collectRouteControls, routeList);
    }
    else
    {
        for (auto* component : { static_cast<juce::Component*>(&sourceButton),
                                 static_cast<juce::Component*>(&curveButton),
                                 static_cast<juce::Component*>(&amountSlider),
                                 static_cast<juce::Component*>(&polarityButton),
                                 static_cast<juce::Component*>(&destinationButton),
                                 static_cast<juce::Component*>(&auxiliaryButton),
                                 static_cast<juce::Component*>(&enabledButton),
                                 static_cast<juce::Component*>(&deleteButton) })
            result.push_back(component);
    }
    return result;
}

LayoutAudit ModulationWorkspace::auditLayout() const
{
    LayoutAudit audit;
    audit.mode = currentLayout;
    audit.titleBounds = titleArea;
    audit.macroBounds = macroArea;
    audit.matrixBounds = matrixArea;
    audit.inspectorBounds = inspectorArea;
    audit.statusBounds = statusArea;
    audit.leftInset = titleArea.getX();
    audit.rightInset = getWidth() - titleArea.getRight();
    audit.visibleMacroCards = 0;
    audit.smallestInteractiveWidth = std::numeric_limits<int>::max();
    audit.smallestInteractiveHeight = std::numeric_limits<int>::max();
    const auto local = getLocalBounds();
    for (const auto& card : macroCards)
        if (card->isVisible()) ++audit.visibleMacroCards;
    const auto focusable = const_cast<ModulationWorkspace*>(this)->keyboardFocusOrder();
    for (const auto* component : focusable)
    {
        if (component == nullptr || !component->isVisible() || !component->isEnabled()) continue;
        audit.smallestInteractiveWidth = std::min(audit.smallestInteractiveWidth,
                                                  component->getWidth());
        audit.smallestInteractiveHeight = std::min(audit.smallestInteractiveHeight,
                                                   component->getHeight());
    }
    if (audit.smallestInteractiveWidth == std::numeric_limits<int>::max())
        audit.smallestInteractiveWidth = audit.smallestInteractiveHeight = 0;
    for (const auto bounds : { titleArea, macroArea, matrixArea, inspectorArea, statusArea })
    {
        if (bounds.isEmpty()) continue;
        audit.horizontalOverflow |= bounds.getX() < local.getX()
                                 || bounds.getRight() > local.getRight();
        audit.verticalOverflow |= bounds.getY() < local.getY()
                               || bounds.getBottom() > local.getBottom();
    }
    audit.horizontalInsetsExact = true;
    for (const auto bounds : { titleArea, macroArea, matrixArea, inspectorArea, statusArea })
    {
        if (bounds.isEmpty()) continue;
        audit.horizontalInsetsExact &= bounds.getX()
                == SharedSurfaceLayout::workspaceHorizontalInset
            && bounds.getRight() == getWidth()
                - SharedSurfaceLayout::workspaceHorizontalInset;
    }
    return audit;
}

std::unique_ptr<juce::AccessibilityHandler>
ModulationWorkspace::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler>(
        *this, juce::AccessibilityRole::group, juce::AccessibilityActions {});
}
}
