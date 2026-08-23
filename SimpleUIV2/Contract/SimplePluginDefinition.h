#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace TR::SimpleUIV2
{
constexpr std::uint32_t TR_SHARED_UI_V2_API_VERSION = 0x00020024u;
inline constexpr std::string_view TR_SHARED_UI_V2_REVISION = "simple-ui-v2-family-equivalence-20260816";

enum class TaskId { core, shape, control, io };
enum class ControlRole { macro, knob, fader, toggle, choice, filterBand, meter, action, visualization };
enum class StateDomain { musicalParameter, musicalState, uiInstance, globalPreference, runtimeDerived };
enum class ParameterAccess { direct, inspector, prompt, backendOnly, notPresented };
enum class Comparison { always, equal, notEqual, greater, greaterOrEqual, less, lessOrEqual, truthy, falsy };
enum class CapabilityTag { none, sidechain, highPass, lowPass, modeSubstitution };
enum class IssueSeverity { warning, error };
enum class MeterSource { none, input, output };
enum class ValueStyle { fixed, frequency };
enum class SignatureModel { afterimage, delayTimeline, grainRibbon, phaseContour, carrierTopology,
                            temporalMaterial };
enum class ChoicePresentation { rail, segmented, menu };
enum class GroupLabelVisibility { automatic, hidden, visible };
enum class FixedActionPlacement { top, bottom };
enum class TaskSurfaceModel { mainAndIo, specialistTasks };

struct ProductSpec
{
    std::string productId;
    std::string displayName;
    std::string version;
    std::string supportUrl;
};

struct SimpleCapabilities
{
    bool hasSidechain = false;
    bool hasIndependentHighLowPass = false;
    bool hasModeSubstitution = false;
    bool hasMusicalStateOutsideParameters = false;
};

struct Condition
{
    std::string parameterId;
    Comparison comparison = Comparison::always;
    double value = 0.0;
};

struct ParameterSpec
{
    std::string parameterId;
    StateDomain domain = StateDomain::musicalParameter;
    ParameterAccess access = ParameterAccess::direct;
    std::string accessTargetId;
    std::string backendJustification;
};

struct SimpleControlSpec
{
    struct InlineToggleSpec
    {
        std::string parameterId;
        std::string label;
        std::string tooltip;
        StateDomain domain = StateDomain::musicalParameter;
        bool mutesOwnerWhenOff = false;
    };

    struct InlineChoiceSpec
    {
        std::string parameterId;
        std::vector<std::string> labels;
        std::string tooltip;
        StateDomain domain = StateDomain::musicalParameter;
    };

    struct CompositePairSpec
    {
        std::string firstParameterId;
        std::string secondParameterId;
        std::string firstLabel;
        std::string secondLabel;
        std::string mixedLabel = "CUSTOM";
        double firstChoiceFirstValue = 0.0;
        double firstChoiceSecondValue = 0.0;
        double secondChoiceFirstValue = 1.0;
        double secondChoiceSecondValue = 1.0;
    };

    struct ValueFormat
    {
        bool enabled = false;
        int decimalPlaces = 2;
        double scale = 1.0;
        std::string suffix;
        double offset = 0.0;
        ValueStyle style = ValueStyle::fixed;
    };

    struct ManualRange
    {
        bool enabled = false;
        double minimum = 0.0;
        double maximum = 1.0;
        double interval = 0.0;
        double defaultValue = 0.0;
    };

    std::string controlId;
    std::string parameterId;
    std::string secondaryParameterId;
    std::optional<InlineToggleSpec> inlineToggle;
    std::optional<InlineChoiceSpec> inlineChoice;
    std::string label;
    std::string compactLabel;
    ControlRole role = ControlRole::knob;
    std::vector<std::string> choiceLabels;
    ValueFormat valueFormat;
    StateDomain domain = StateDomain::musicalParameter;
    CapabilityTag capability = CapabilityTag::none;
    std::vector<Condition> visibleWhen;
    std::vector<Condition> enabledWhen;
    std::string substituteWith;
    std::string inspectorId;
    std::string promptId;
    std::string tooltip;
    std::string unavailableReason;
    std::string contextualActionId;
    std::string visibleAlternativeControlId;
    ManualRange manualRange;
    MeterSource meterSource = MeterSource::none;
    ChoicePresentation choicePresentation = ChoicePresentation::rail;
    // Optional value-column width for narrow panel/workbench presentation.
    int panelValueWidth = 58;
    std::vector<std::string> parameterAlternatives;
    // Optional display-index -> persisted raw-value map. This changes presentation only;
    // parameter values, automation and presets retain their original numeric contract.
    std::vector<double> choiceValues;
    // Kept at the tail so existing aggregate initializers retain their field mapping.
    std::optional<CompositePairSpec> compositePair;
    // Wide specialist rows may let a segmented selector use the complete
    // available rail instead of the compact family token width.
    bool segmentedFillAvailable = false;
    // Optional visible anchors for continuous panel rails. They explain the
    // parameter topology without converting it into a discrete choice.
    std::vector<std::string> railAnchorLabels;
    // Optional action-backed choices for effective/composed UI state that must
    // not be represented by, or inserted into, a legacy host parameter.
    std::vector<std::string> choiceActionIds;
};

struct SimpleGroupSpec
{
    std::string groupId;
    std::string label;
    std::vector<SimpleControlSpec> controls;
    std::string inspectorId;
    unsigned nestingDepth = 0;
    GroupLabelVisibility labelVisibility = GroupLabelVisibility::automatic;
};

struct SimplePageSpec
{
    TaskId taskId = TaskId::core;
    std::string label;
    std::vector<SimpleGroupSpec> groups;
    std::vector<SimpleControlSpec> fixedActions;
    FixedActionPlacement fixedActionPlacement = FixedActionPlacement::top;
    std::vector<SimpleControlSpec> actionStrip;
    // Frequent activation gestures that belong beside the product signature.
    // Kept at the tail so existing aggregate initializers remain compatible.
    std::vector<SimpleControlSpec> signatureActions;
};

struct SimplePromptSpec
{
    std::string promptId;
    std::string title;
    std::vector<std::string> parameterIds;
    std::vector<SimpleControlSpec> controls;
};

struct SimpleInspectorSpec
{
    std::string inspectorId;
    std::string title;
    std::vector<SimpleGroupSpec> groups;
};

struct PresetSpec
{
    struct MissingParameterDefault
    {
        std::string parameterId;
        double value = 0.0;
    };

    std::vector<std::string> parameterWhitelist;
    std::vector<std::string> musicalStateWhitelist;
    std::vector<MissingParameterDefault> missingParameterDefaults;
    std::vector<MissingParameterDefault> missingMusicalStateDefaults;
};

struct SignatureMapping
{
    std::string semanticRole;
    std::string parameterId;
};

struct SimplePluginDefinition
{
    ProductSpec product;
    SimpleCapabilities capabilities;
    std::vector<ParameterSpec> parameters;
    std::vector<SimpleControlSpec> macros;
    // Controls rendered by a shared auxiliary workspace, not by MAIN/I-O.
    std::vector<SimpleControlSpec> auxiliaryControls;
    std::vector<SimplePageSpec> pages;
    std::vector<SimplePromptSpec> prompts;
    std::vector<SimpleInspectorSpec> inspectors;
    PresetSpec preset;
    TaskSurfaceModel taskSurfaceModel = TaskSurfaceModel::mainAndIo;
    SignatureModel signatureModel = SignatureModel::afterimage;
    std::vector<SignatureMapping> signature;
    bool processedSignalOverlay = false;
    std::vector<std::string> hiddenCompatibilityInputs;
};

struct ValidationIssue
{
    IssueSeverity severity = IssueSeverity::error;
    std::string code;
    std::string path;
    std::string message;
};

std::vector<ValidationIssue> validateDefinition(const SimplePluginDefinition& definition);
bool hasValidationErrors(const std::vector<ValidationIssue>& issues) noexcept;
const char* taskName(TaskId task) noexcept;
}
