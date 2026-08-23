#pragma once

#include "../State/TRModulationState.h"
#include "../Runtime/TRModulationRuntime.h"
#include "../../SimpleUIV2/Style/SimpleV2LookAndFeel.h"
#include "../../SimpleUIV2/Interaction/SimpleFocusVisibility.h"
#include "../../Curves/UI/TRCurveEditorControls.h"

#include <JuceHeader.h>

#include <array>
#include <functional>
#include <memory>
#include <vector>

namespace TR::Modulation::UI
{
enum class WorkspaceLayoutMode
{
    wide,
    medium,
    compact
};

enum class CurveGrid
{
    fourByFour,
    eightByFour,
    eightByEight,
    sixteenByEight,
    sixteenBySixteen,
    thirtyTwoBySixteen,
    thirtyTwoByThirtyTwo
};

struct DestinationOption
{
    juce::String id;
    juce::String group;
    juce::String label;
    bool available = true;
    juce::String unavailableReason;
    int telemetryIndex = -1;
    Runtime::ModulationDomain domain = Runtime::ModulationDomain::blockControl;
};

struct SourceCapabilities
{
    bool externalSidechainSupported = true;
};

enum class SourceAvailability
{
    available,
    noBus,
    unsupported
};

struct SourcePresentation
{
    SourceAvailability availability = SourceAvailability::available;
    float value = 0.0f;
    bool clipped = false;
    int analysisDelaySamples = 0;
};

struct MotionRecipeOption
{
    juce::String id;
    juce::String label;
    bool available = true;
    juce::String unavailableReason;
};

struct RouteColumns
{
    juce::Rectangle<int> number;
    juce::Rectangle<int> source;
    juce::Rectangle<int> curve;
    juce::Rectangle<int> amount;
    juce::Rectangle<int> polarity;
    juce::Rectangle<int> destination;
    juce::Rectangle<int> auxiliary;
    juce::Rectangle<int> enabled;
    juce::Rectangle<int> remove;

    std::array<juce::Rectangle<int>, 9> all() const noexcept
    {
        return { number, source, curve, amount, polarity, destination,
                 auxiliary, enabled, remove };
    }
};

namespace RouteLayout
{
inline constexpr int selectionAccentWidth = 2;
inline constexpr int selectionGutterWidth = 12;
inline constexpr int indexWidth = 32;
inline constexpr int wideRowHeight = 54;
inline constexpr int wideRowVerticalPadding = 8;
inline constexpr int columnGap = 8;
}

RouteColumns calculateRouteColumns(juce::Rectangle<int>) noexcept;
juce::Rectangle<int> routeTelemetryBounds(const RouteColumns&) noexcept;

struct WorkspaceCallbacks
{
    std::function<void()> returnToProduct;
    std::function<void(int macroIndex, float value)> macroValueChanged;
    std::function<void(const State&)> stateChanged;
    std::function<bool(const juce::String& recipeId, int macroOneBased)> recipeRequested;
};

struct LayoutAudit
{
    WorkspaceLayoutMode mode = WorkspaceLayoutMode::compact;
    juce::Rectangle<int> titleBounds;
    juce::Rectangle<int> macroBounds;
    juce::Rectangle<int> matrixBounds;
    juce::Rectangle<int> inspectorBounds;
    juce::Rectangle<int> statusBounds;
    int visibleMacroCards = 0;
    int smallestInteractiveWidth = 0;
    int smallestInteractiveHeight = 0;
    int leftInset = 0;
    int rightInset = 0;
    bool horizontalInsetsExact = false;
    bool horizontalOverflow = false;
    bool verticalOverflow = false;
};

using ModulationTextButton = TR::Curves::UI::CurveEditorButton;
using ModulationSlider = TR::Curves::UI::CurveEditorSlider;

class ModulationHeaderButton final : public juce::TextButton
{
public:
    enum class Action
    {
        macros,
        matrix
    };

    explicit ModulationHeaderButton(Action = Action::macros);
    Action action() const noexcept { return buttonAction; }
    void paintButton(juce::Graphics&, bool highlighted, bool down) override;
    void focusGained(FocusChangeType) override;
    void focusLost(FocusChangeType) override;
    void mouseDown(const juce::MouseEvent&) override;

private:
    Action buttonAction = Action::macros;
};

class ModulationWorkspace final : public juce::Component,
                                  private juce::ListBoxModel
{
public:
    static constexpr juce::Point<int> preferredEditorSize() noexcept
    {
        return { 1040, 680 };
    }

    explicit ModulationWorkspace(WorkspaceCallbacks = {});
    ~ModulationWorkspace() override;

    bool setState(State);
    const State& state() const noexcept { return musicalState; }
    void setDestinationOptions(std::vector<DestinationOption>);
    void setMacroValues(const std::array<float, macroCount>&);
    void setSourceCapabilities(SourceCapabilities);
    void setMotionRecipeOptions(std::vector<MotionRecipeOption>);
    void setTelemetry(const Runtime::TelemetrySnapshot&);
    const std::array<float, macroCount>& macroValues() const noexcept { return macros; }
    SourcePresentation sourcePresentation(const SourceId&) const noexcept;

    WorkspaceLayoutMode layoutMode() const noexcept { return currentLayout; }
    int primaryHeaderActionGuideX() const noexcept { return addRouteButton.getX(); }
    LayoutAudit auditLayout() const;
    std::vector<juce::Component*> keyboardFocusOrder();

    std::uint32_t selectedRouteId() const noexcept { return selectedId; }
    bool selectRoute(std::uint32_t);
    void focusMacro(int zeroBasedIndex);
    bool addRoute();
    bool removeSelectedRoute();
    bool setSelectedRouteAmount(float);
    bool setSelectedRoutePolarity(Polarity);
    bool setSelectedRouteEnabled(bool);

    void openSourceSelector(bool auxiliary = false);
    void openMotionRecipeSelector();
    void openDestinationSelector();
    bool selectorVisible() const noexcept;
    void setSelectorSearchText(const juce::String&);
    int visibleSelectorChoiceCount() const noexcept;
    bool chooseVisibleSelectorItem(int index);
    void closeSelector();

    bool openSourceEditor(int sourceIndex = 0);
    void closeSourceEditor();
    bool sourceEditorVisible() const noexcept;
    bool setAnalysisSourceDetector(int sourceIndex, DetectorState);
    bool setAnalysisSourceFeature(int sourceIndex, AnalysisFeature);
    bool setRandomHoldSettings(RandomHoldState);
    bool setMidiSourceSettings(int sourceIndex, MidiSourceState);

    bool openCurveEditor();
    void closeCurveEditor();
    bool curveEditorVisible() const noexcept;
    bool addCurvePoint(float x, float y);
    bool doubleClickCurveAt(float x, float y);
    bool moveSelectedCurvePoint(float x, float y);
    bool setSelectedCurvePointExact(float x, float y);
    bool selectCurveSegment(int segmentIndex);
    bool setSelectedCurveSegmentCurvature(float curvature);
    bool resetSelectedCurveSegment();
    bool deleteSelectedCurvePoint();
    bool resetSelectedCurvePoint();
    void resetCurveLinear();
    bool undoCurveEdit();
    bool redoCurveEdit();
    void setCurveSnap(bool);
    bool curveSnapEnabled() const noexcept;
    void setCurveGrid(CurveGrid);
    CurveGrid curveGrid() const noexcept;

    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress&) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    class MacroCard;
    class ChoiceOverlay;
    class CurveEditor;
    class SourceEditor;
    class RouteRowComponent;

    int getNumRows() override;
    juce::Component* refreshComponentForRow(int rowNumber, bool rowIsSelected,
                                            juce::Component* existing) override;
    void paintListBoxItem(int rowNumber, juce::Graphics&, int width, int height,
                          bool rowIsSelected) override;
    void listBoxItemClicked(int row, const juce::MouseEvent&) override;
    void listBoxItemDoubleClicked(int row, const juce::MouseEvent&) override;
    void selectedRowsChanged(int lastRowSelected) override;
    void returnKeyPressed(int row) override;
    void deleteKeyPressed(int row) override;

    Route* selectedRoute() noexcept;
    const Route* selectedRoute() const noexcept;
    void stateDidChange();
    void refreshRouteControls();
    void configureControls();
    void layoutMacroCards(juce::Rectangle<int>);
    void layoutInspector(juce::Rectangle<int>);
    void showChoices(juce::String title, std::vector<DestinationOption>,
                     std::function<void(const DestinationOption&)>);
    juce::String sourceLabel(const SourceId&, Polarity) const;
    juce::String motionSourceLabel(int motionSourceIndex) const;
    juce::String destinationLabel(const juce::String&) const;
    float destinationMeterValue(const juce::String&, bool& available,
                                bool& clipped) const noexcept;
    float macroMeterValue(int) const noexcept;
    void updateTitle();
    void repaintMatrix();

    WorkspaceCallbacks callbacks;
    State musicalState;
    std::array<float, macroCount> macros {};
    SourceCapabilities sourceCapabilities;
    Runtime::TelemetrySnapshot telemetry;
    bool hasTelemetry = false;
    std::vector<DestinationOption> destinations;
    std::vector<MotionRecipeOption> motionRecipes;
    std::array<std::unique_ptr<MacroCard>, macroCount> macroCards;
    std::unique_ptr<ChoiceOverlay> choiceOverlay;
    std::unique_ptr<CurveEditor> curveEditor;
    std::unique_ptr<SourceEditor> sourceEditor;

    juce::Label titleLabel;
    juce::Label metadataLabel;
    ModulationTextButton returnButton { "RETURN" };
    juce::ListBox routeList { "Modulation routes", this };
    ModulationTextButton addRouteButton { "+ ADD ROUTE" };
    ModulationTextButton recipeButton { "RECIPES" };
    ModulationTextButton sourceSettingsButton { "SOURCES" };
    ModulationTextButton sourceButton { "SOURCE" };
    ModulationTextButton curveButton { "CURVE" };
    ModulationSlider amountSlider;
    ModulationTextButton polarityButton { "UNI" };
    ModulationTextButton destinationButton { "DESTINATION" };
    ModulationTextButton auxiliaryButton { "AUX: NONE" };
    ModulationTextButton enabledButton { "ON" };
    ModulationTextButton deleteButton { "DELETE" };
    juce::Label amountValue;
    juce::Label matrixHeader;
    std::array<juce::Label, 7> routeHeaders;
    juce::Label statusLeft;
    juce::Label statusRight;

    WorkspaceLayoutMode currentLayout = WorkspaceLayoutMode::wide;
    std::uint32_t selectedId = 0;
    int preferredMacroSource = 0;
    bool refreshingControls = false;
    juce::Rectangle<int> titleArea;
    juce::Rectangle<int> macroArea;
    juce::Rectangle<int> matrixArea;
    juce::Rectangle<int> inspectorArea;
    juce::Rectangle<int> statusArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ModulationWorkspace)
};
}
