#pragma once

#include "../Contract/SimplePluginDefinition.h"
#include "../Style/SimpleTokens.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace TR::SimpleUIV2
{
using ParameterSnapshot = std::unordered_map<std::string, double>;

enum class CompositePairState { firstChoice, secondChoice, mixed, unavailable };

CompositePairState resolveCompositePairState(
    const SimpleControlSpec::CompositePairSpec&, double firstValue, double secondValue) noexcept;

struct ControlValuePolicy
{
    double minimum = 0.0;
    double maximum = 1.0;
    double interval = 0.0;
    double defaultValue = 0.0;
    std::vector<double> snapValues;
};

double constrainControlValue(const ControlValuePolicy& policy, double attemptedValue) noexcept;
std::string resolveAllowedControlParameter(const SimpleControlSpec& control,
                                           std::string_view requestedParameter);
bool hasChoiceValueRemap(const SimpleControlSpec& control) noexcept;
int choiceDisplayIndexForValue(const SimpleControlSpec& control, double rawValue) noexcept;
double choiceRawValueForDisplayIndex(const SimpleControlSpec& control, int displayIndex) noexcept;
std::vector<SimpleGroupSpec> makeCommonIoGroups(SimpleControlSpec input,
                                                 SimpleControlSpec output);
SimpleControlSpec makeCompensatedAlignmentControl();

struct FilterStageParameterIds
{
    std::string hpOn;
    std::string hpFrequency;
    std::string hpSlope;
    std::string lpOn;
    std::string lpFrequency;
    std::string lpSlope;
    std::string tilt;
};

std::vector<SimpleControlSpec> makeCanonicalFilterStageControls(
    const std::string& controlIdPrefix,
    const FilterStageParameterIds& parameters,
    const std::string& visibleLabelPrefix = {});

SimpleControlSpec makeCanonicalRoutingAction();
SimplePromptSpec makeCanonicalRoutingPrompt();
SimplePromptSpec makeCanonicalMidiSessionPrompt();

struct ResolvedControl
{
    std::string controlId;
    bool visible = true;
    bool enabled = true;
    std::string substitutedBy;
};

bool evaluateCondition(const Condition& condition, const ParameterSnapshot& values) noexcept;
std::vector<ResolvedControl> resolvePage(const SimplePluginDefinition& definition,
                                         TaskId task,
                                         const ParameterSnapshot& values);

class ParameterBinding
{
public:
    virtual ~ParameterBinding() = default;
};

using BindingFactory = std::function<std::unique_ptr<ParameterBinding>(const std::string& parameterId,
                                                                       const std::string& controlId)>;

class SimpleBindingStore
{
public:
    void bind(const SimplePluginDefinition& definition, const BindingFactory& factory);
    void clear() noexcept;
    std::size_t size() const noexcept;

private:
    std::vector<std::unique_ptr<ParameterBinding>> bindings;
};

enum class VisualStyle { light, dark };
enum class MotionIntensity { off, subtle, full };
enum class UiSurface { main = 0, mainWithMacros = 1, matrix = 2 };

struct GlobalSettings
{
    VisualStyle style = VisualStyle::light;
    bool showInputSpectrum = true;
    bool showOutputSpectrum = true;
};

struct UiInstanceState
{
    TaskId selectedTask = TaskId::core;
    bool arrayExpanded = false;
    bool motionExpanded = false;
    int editorBaseWidth = 0;
    int editorBaseHeight = 0;
    UiSurface surface = UiSurface::main;
    int selectedContextIndex = 0;
    int selectedEndpoint = 0;
};

struct MusicalState
{
    std::unordered_map<std::string, double> values;
    std::unordered_map<std::string, std::string> textValues;
};

struct EffectiveAppearance
{
    VisualStyle style = VisualStyle::light;
    MotionIntensity motion = MotionIntensity::full;
    std::string paletteId;
    bool visualResponse = true;
};

struct PresetPayload
{
    std::unordered_map<std::string, double> parameters;
    std::unordered_map<std::string, double> musicalState;
    std::unordered_map<std::string, std::string> musicalTextState;
};

class SimpleUiStateStore
{
public:
    GlobalSettings& global() noexcept;
    const GlobalSettings& global() const noexcept;
    UiInstanceState& instance() noexcept;
    const UiInstanceState& instance() const noexcept;
    MusicalState& musical() noexcept;
    const MusicalState& musical() const noexcept;
    EffectiveAppearance effectiveAppearance(bool systemReducedMotion) const;

private:
    GlobalSettings globalSettings;
    UiInstanceState instanceState;
    MusicalState musicalState;
};

PresetPayload makePresetPayload(const SimplePluginDefinition& definition,
                                const ParameterSnapshot& parameters,
                                const MusicalState& musicalState);
PresetPayload makePresetPayload(const PresetSpec& preset,
                                const ParameterSnapshot& parameters,
                                const MusicalState& musicalState);

struct Bounds
{
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;

    int right() const noexcept { return x + width; }
    int bottom() const noexcept { return y + height; }
    bool empty() const noexcept { return width <= 0 || height <= 0; }
    bool contains(const Bounds& other) const noexcept;
    bool intersects(const Bounds& other) const noexcept;
};

struct LayoutItem
{
    std::string id;
    Bounds bounds;
};

struct SimpleLayoutPlan
{
    Bounds canvas;
    Bounds header;
    Bounds tabs;
    Bounds macroDeck;
    Bounds content;
    std::vector<LayoutItem> macros;
    std::vector<LayoutItem> groups;
};

SimpleLayoutPlan computeLayout(const SimplePluginDefinition& definition,
                               TaskId task,
                               int width,
                               int height,
                               const SimpleTokens& tokens = defaultTokens());
}
