#include "TRSimpleUIV2.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <set>
#include <unordered_set>

namespace TR::SimpleUIV2
{
PhaseContourGeometry computePhaseContourGeometry(const std::array<float, 9>& input)
{
    const auto clamp01 = [](float value) { return std::max(0.0f, std::min(1.0f, value)); };
    PhaseContourGeometry geometry;
    const auto centre = clamp01(input[0]);
    const auto stageDepth = clamp01(input[1]);
    const auto seriesDepth = clamp01(input[2]);
    const auto shape = clamp01(input[3]);
    const int stages = std::max(0, std::min(128, static_cast<int>(std::lround(stageDepth * 128.0f))));
    geometry.contourCount = stages == 0 ? 0
                                        : std::max(1, std::min(4, static_cast<int>(std::lround(seriesDepth * 3.0f)) + 1));
    for (std::size_t index = 0; index < geometry.profile.size(); ++index)
        geometry.profile[index].x = 0.05f + 0.90f * static_cast<float>(index)
                                             / static_cast<float>(geometry.profile.size() - 1);
    const auto lowComp = std::pow(std::max(0.0f, 1.0f - centre), 1.15f);
    const auto shapeStrength = 1.0f + 0.95f * lowComp;
    const auto shapeComp = clamp01(0.5f + (shape - 0.5f) * shapeStrength);
    const auto spreadMax = 4.0f + 1.1f * lowComp;
    const auto spreadOctaves = spreadMax + (0.12f - spreadMax) * shapeComp;
    const auto width = 0.019f + 0.245f * (spreadOctaves / spreadMax);
    const auto pinch = std::pow(shapeComp, 0.82f);
    for (auto& point : geometry.profile)
    {
        const auto normalizedFrequency = (point.x - 0.05f) / 0.90f;
        const auto delta = (normalizedFrequency - centre) / width;
        point.density = std::exp(-0.5f * delta * delta);
        const auto transition = -std::tanh((normalizedFrequency - centre) / (width * 1.08f));
        point.morph = (1.0f - pinch) * transition + pinch * point.density;
    }
    geometry.stagePresence = std::pow(stageDepth, 0.34f);
    geometry.amplitude = 0.29f * geometry.stagePresence;
    return geometry;
}

GrainRibbonGeometry computeGrainRibbonGeometry(const std::array<float, 9>& input)
{
    const auto clamp01 = [](float value) { return std::max(0.0f, std::min(1.0f, value)); };
    GrainRibbonGeometry geometry;
    geometry.taper = clamp01(input[6]);
    const auto direction = clamp01(input[7]);
    geometry.direction = direction < 0.25f ? GrainDirection::forward
                                           : direction < 0.75f ? GrainDirection::reverse
                                                               : GrainDirection::backAndForth;

    const int voiceCount = std::max(0, std::min(3, static_cast<int>(std::lround(clamp01(input[5]) * 3.0f))));
    if (voiceCount == 0) return geometry;

    const auto lifetimeWidth = 0.22f + clamp01(input[0]) * 0.52f;
    const auto sourceRatio = std::pow(2.0f, clamp01(input[1]) * 2.0f - 1.0f);
    const auto sourceWidth = std::min(0.90f, lifetimeWidth * sourceRatio);
    geometry.start = 0.5f - lifetimeWidth * 0.5f;
    geometry.end = 0.5f + lifetimeWidth * 0.5f;
    geometry.sourceStart = 0.5f - sourceWidth * 0.5f;
    geometry.sourceEnd = 0.5f + sourceWidth * 0.5f;

    const auto linearPitch = clamp01(input[8]) * 2.0f - 1.0f;
    if (std::abs(linearPitch) > std::numeric_limits<float>::epsilon())
        geometry.pitchTilt = std::copysign(
            std::pow(std::abs(linearPitch), 0.45f), linearPitch);

    geometry.readHeads.reserve(static_cast<std::size_t>(voiceCount));
    for (int index = 0; index < voiceCount; ++index)
    {
        const auto phase = clamp01(input[2 + index]);
        geometry.readHeads.push_back({ geometry.start + phase * lifetimeWidth,
                                       index == 0 ? 1.0f : 0.68f });
    }
    return geometry;
}

std::array<float, 9> updateGrainRibbonDisplayValues(
    const std::array<float, 9>& current,
    const std::array<float, 9>& target,
    bool interpolationEnabled) noexcept
{
    if (!interpolationEnabled) return target;

    auto result = target;
    constexpr float geometryBlend = 0.55f;
    constexpr float phaseBlend = 0.62f;
    for (const auto index : { std::size_t { 0 }, std::size_t { 1 }, std::size_t { 6 }, std::size_t { 8 } })
        result[index] = current[index] + (target[index] - current[index]) * geometryBlend;

    const auto voiceCount = [](float normalized)
    {
        const auto clamped = std::max(0.0f, std::min(1.0f, normalized));
        return std::max(0, std::min(3, static_cast<int>(std::lround(clamped * 3.0f))));
    };
    const auto currentCount = voiceCount(current[5]);
    const auto targetCount = voiceCount(target[5]);
    const auto directionChanged = std::abs(target[7] - current[7]) > 0.01f;
    if (currentCount != targetCount || directionChanged)
        return result;

    for (int voice = 0; voice < targetCount; ++voice)
    {
        const auto index = static_cast<std::size_t>(voice + 2);
        const auto delta = target[index] - current[index];
        const auto smallStep = std::abs(delta) <= 0.35f;
        const auto forwardStep = target[7] < 0.25f && delta >= 0.0f;
        const auto reverseStep = target[7] >= 0.25f && target[7] < 0.75f && delta <= 0.0f;
        const auto foldedStep = target[7] >= 0.75f;
        if (smallStep && (forwardStep || reverseStep || foldedStep))
            result[index] = current[index] + delta * phaseBlend;
    }
    return result;
}

namespace
{
void error(std::vector<ValidationIssue>& out, std::string code, std::string path, std::string message)
{
    out.push_back({ IssueSeverity::error, std::move(code), std::move(path), std::move(message) });
}

std::vector<const SimpleControlSpec*> controlsOf(const SimplePluginDefinition& definition)
{
    std::vector<const SimpleControlSpec*> out;
    for (const auto& item : definition.macros) out.push_back(&item);
    for (const auto& item : definition.auxiliaryControls) out.push_back(&item);
    for (const auto& page : definition.pages)
    {
        for (const auto& item : page.fixedActions) out.push_back(&item);
        for (const auto& item : page.actionStrip) out.push_back(&item);
        for (const auto& item : page.signatureActions) out.push_back(&item);
        for (const auto& group : page.groups)
            for (const auto& item : group.controls) out.push_back(&item);
    }
    for (const auto& inspector : definition.inspectors)
        for (const auto& group : inspector.groups)
            for (const auto& item : group.controls) out.push_back(&item);
    for (const auto& prompt : definition.prompts)
        for (const auto& item : prompt.controls) out.push_back(&item);
    return out;
}

std::vector<const SimpleControlSpec*> surfaceControlsOf(const SimplePluginDefinition& definition)
{
    std::vector<const SimpleControlSpec*> out;
    for (const auto& item : definition.macros) out.push_back(&item);
    for (const auto& item : definition.auxiliaryControls) out.push_back(&item);
    for (const auto& page : definition.pages)
    {
        for (const auto& item : page.fixedActions) out.push_back(&item);
        for (const auto& item : page.actionStrip) out.push_back(&item);
        for (const auto& item : page.signatureActions) out.push_back(&item);
        for (const auto& group : page.groups)
            for (const auto& item : group.controls) out.push_back(&item);
    }
    return out;
}

bool pass(const std::vector<Condition>& conditions, const ParameterSnapshot& values)
{
    return std::all_of(conditions.begin(), conditions.end(), [&](const auto& item) { return evaluateCondition(item, values); });
}

SimpleControlSpec control(std::string id, std::string parameter, std::string label, ControlRole role = ControlRole::knob)
{
    SimpleControlSpec result;
    result.controlId = std::move(id);
    result.parameterId = std::move(parameter);
    result.label = std::move(label);
    result.role = role;
    result.tooltip = result.label;
    return result;
}

void parameter(SimplePluginDefinition& definition, const std::string& id,
               ParameterAccess access = ParameterAccess::direct, const std::string& target = {})
{
    definition.parameters.push_back({ id, StateDomain::musicalParameter, access, target });
    definition.preset.parameterWhitelist.push_back(id);
}
}

double constrainControlValue(const ControlValuePolicy& policy, double attemptedValue) noexcept
{
    const auto lower = std::min(policy.minimum, policy.maximum);
    const auto upper = std::max(policy.minimum, policy.maximum);
    if (!std::isfinite(attemptedValue)) attemptedValue = policy.defaultValue;
    auto constrained = std::clamp(attemptedValue, lower, upper);

    if (!policy.snapValues.empty())
    {
        double nearest = constrained;
        double nearestDistance = std::numeric_limits<double>::max();
        for (const auto candidate : policy.snapValues)
        {
            if (!std::isfinite(candidate) || candidate < lower || candidate > upper) continue;
            const auto distance = std::abs(candidate - constrained);
            if (distance < nearestDistance)
            {
                nearest = candidate;
                nearestDistance = distance;
            }
        }
        if (nearestDistance < std::numeric_limits<double>::max()) constrained = nearest;
    }
    else if (policy.interval > 0.0 && std::isfinite(policy.interval))
    {
        constrained = lower + std::round((constrained - lower) / policy.interval) * policy.interval;
    }
    return std::clamp(constrained, lower, upper);
}

std::string resolveAllowedControlParameter(const SimpleControlSpec& control,
                                           std::string_view requestedParameter)
{
    if (control.parameterId.empty()) return {};
    if (requestedParameter == control.parameterId) return control.parameterId;
    const auto alternative = std::find(control.parameterAlternatives.begin(),
                                       control.parameterAlternatives.end(), requestedParameter);
    return alternative != control.parameterAlternatives.end() ? *alternative : control.parameterId;
}

bool hasChoiceValueRemap(const SimpleControlSpec& control) noexcept
{
    return !control.choiceValues.empty()
           && control.choiceValues.size() == control.choiceLabels.size();
}

int choiceDisplayIndexForValue(const SimpleControlSpec& control, double rawValue) noexcept
{
    if (!hasChoiceValueRemap(control))
        return std::clamp(static_cast<int>(std::lround(rawValue)), 0,
                          std::max(0, static_cast<int>(control.choiceLabels.size()) - 1));

    int nearest = 0;
    double nearestDistance = std::numeric_limits<double>::max();
    for (std::size_t index = 0; index < control.choiceValues.size(); ++index)
    {
        const auto distance = std::abs(control.choiceValues[index] - rawValue);
        if (distance < nearestDistance)
        {
            nearest = static_cast<int>(index);
            nearestDistance = distance;
        }
    }
    return nearest;
}

double choiceRawValueForDisplayIndex(const SimpleControlSpec& control, int displayIndex) noexcept
{
    const auto maximum = std::max(0, static_cast<int>(control.choiceLabels.size()) - 1);
    const auto clamped = std::clamp(displayIndex, 0, maximum);
    return hasChoiceValueRemap(control) ? control.choiceValues[static_cast<std::size_t>(clamped)]
                                        : static_cast<double>(clamped);
}

std::vector<SimpleGroupSpec> makeCommonIoGroups(SimpleControlSpec input,
                                                 SimpleControlSpec output)
{
    auto pan = control("pan-control", "pan", "PAN", ControlRole::fader);
    pan.valueFormat = { true, 2, 1.0, "", 0.0, ValueStyle::fixed };

    auto mixMode = control("mix-mode-control", "mix_mode", "MIX MODE", ControlRole::choice);
    mixMode.choiceLabels = { "INSERT", "SEND" };
    auto dry = control("dry-level-control", "dry_level", "DRY", ControlRole::fader);
    dry.valueFormat = { true, 0, 100.0, "%", 0.0, ValueStyle::fixed };
    dry.visibleWhen = { { "mix_mode", Comparison::equal, 1.0 } };

    auto limitMode = control("lim-mode-control", "lim_mode", "LIMIT MODE", ControlRole::choice);
    limitMode.choiceLabels = { "NONE", "WET", "GLOBAL" };
    auto limitQuality = control("lim-quality-control", "lim_quality", "LIMIT QUALITY", ControlRole::choice);
    limitQuality.choiceLabels = { "FAST", "CLEAN", "TRUE PEAK" };
    limitQuality.enabledWhen = { { "lim_mode", Comparison::equal, 2.0 } };
    limitQuality.unavailableReason = "Wet always uses Fast; select Global for Clean or True Peak";
    auto threshold = control("lim-threshold-control", "lim_threshold", "THRESHOLD", ControlRole::fader);
    threshold.valueFormat = { true, 1, 1.0, " dB", 0.0, ValueStyle::fixed };
    threshold.enabledWhen = { { "lim_mode", Comparison::notEqual, 0.0 } };
    threshold.unavailableReason = "Choose WET or GLOBAL limiter mode first";

    const auto hiddenGroup = [](std::string id, std::string label,
                                std::vector<SimpleControlSpec> controls)
    {
        SimpleGroupSpec group;
        group.groupId = std::move(id);
        group.label = std::move(label);
        group.controls = std::move(controls);
        group.labelVisibility = GroupLabelVisibility::hidden;
        return group;
    };
    return {
        hiddenGroup("io-levels", "LEVELS", { std::move(input), std::move(output) }),
        hiddenGroup("io-image", "IMAGE", { std::move(pan) }),
        hiddenGroup("io-mix", "MIX / SEND", { std::move(mixMode), std::move(dry) }),
        hiddenGroup("io-limiter", "LIMITER", { std::move(limitMode), std::move(limitQuality),
                                                  std::move(threshold) })
    };
}

std::vector<SimpleControlSpec> makeCanonicalFilterStageControls(
    const std::string& controlIdPrefix,
    const FilterStageParameterIds& parameters,
    const std::string& visibleLabelPrefix)
{
    const auto make = [&](const char* idSuffix, const std::string& parameterId,
                          const char* label, ControlRole role)
    {
        SimpleControlSpec control;
        control.controlId = controlIdPrefix + "-" + idSuffix;
        control.parameterId = parameterId;
        control.label = visibleLabelPrefix + label;
        control.tooltip = control.label;
        control.role = role;
        if (role == ControlRole::choice)
            control.choiceLabels = { "6 dB/oct", "12 dB/oct", "24 dB/oct" };
        return control;
    };

    auto hpFrequency = make("hp", parameters.hpFrequency, "HP", ControlRole::fader);
    hpFrequency.capability = CapabilityTag::highPass;
    hpFrequency.valueFormat = { true, 1, 1.0, "", 0.0, ValueStyle::frequency };
    hpFrequency.inlineToggle = SimpleControlSpec::InlineToggleSpec {
        parameters.hpOn, "ON", "Enable high-pass filter", StateDomain::musicalParameter, true
    };
    hpFrequency.inlineChoice = SimpleControlSpec::InlineChoiceSpec {
        parameters.hpSlope, { "6", "12", "24" }, "High-pass slope in dB per octave",
        StateDomain::musicalParameter
    };

    auto lpFrequency = make("lp", parameters.lpFrequency, "LP", ControlRole::fader);
    lpFrequency.capability = CapabilityTag::lowPass;
    lpFrequency.valueFormat = { true, 1, 1.0, "", 0.0, ValueStyle::frequency };
    lpFrequency.inlineToggle = SimpleControlSpec::InlineToggleSpec {
        parameters.lpOn, "ON", "Enable low-pass filter", StateDomain::musicalParameter, true
    };
    lpFrequency.inlineChoice = SimpleControlSpec::InlineChoiceSpec {
        parameters.lpSlope, { "6", "12", "24" }, "Low-pass slope in dB per octave",
        StateDomain::musicalParameter
    };

    std::vector<SimpleControlSpec> result {
        std::move(hpFrequency),
        std::move(lpFrequency)
    };
    if (!parameters.tilt.empty())
    {
        auto tilt = make("tilt", parameters.tilt, "TILT", ControlRole::fader);
        tilt.valueFormat = { true, 2, 1.0, " dB" };
        result.push_back(std::move(tilt));
    }
    return result;
}

SimpleControlSpec makeCanonicalRoutingAction()
{
    SimpleControlSpec result;
    result.controlId = "routing-options-action";
    result.label = "ROUTING";
    result.role = ControlRole::action;
    result.domain = StateDomain::uiInstance;
    result.promptId = "routing-options";
    result.tooltip = "Open input, output and polarity routing";
    return result;
}

SimplePromptSpec makeCanonicalRoutingPrompt()
{
    const auto choice = [](std::string id, std::string parameter, std::string label)
    {
        SimpleControlSpec result;
        result.controlId = std::move(id);
        result.parameterId = std::move(parameter);
        result.label = std::move(label);
        result.tooltip = result.label;
        result.role = ControlRole::choice;
        return result;
    };

    SimplePromptSpec result;
    result.promptId = "routing-options";
    result.title = "Routing";
    result.parameterIds = { "mode_in", "mode_out", "sum_bus", "inv_pol", "inv_str" };
    result.controls = {
        choice("routing-input-control", "mode_in", "INPUT MODE"),
        choice("routing-output-control", "mode_out", "OUTPUT MODE"),
        choice("routing-sum-control", "sum_bus", "SUM BUS"),
        choice("routing-polarity-control", "inv_pol", "INVERT POL"),
        choice("routing-stereo-control", "inv_str", "INVERT STEREO")
    };
    return result;
}

SimplePromptSpec makeCanonicalMidiSessionPrompt()
{
    SimpleControlSpec channel;
    channel.controlId = "midi-channel-control";
    channel.parameterId = "midiPort";
    channel.label = "CHANNEL";
    channel.tooltip = "MIDI input channel";
    channel.role = ControlRole::choice;
    channel.domain = StateDomain::musicalState;
    channel.choiceLabels = { "OMNI", "CH 1", "CH 2", "CH 3", "CH 4", "CH 5", "CH 6",
                             "CH 7", "CH 8", "CH 9", "CH 10", "CH 11", "CH 12", "CH 13",
                             "CH 14", "CH 15", "CH 16" };
    channel.manualRange = { true, 0.0, 16.0, 1.0, 0.0 };

    SimpleControlSpec delay;
    delay.controlId = "midi-delay-control";
    delay.parameterId = "midiDelayMs";
    delay.label = "DELAY";
    delay.tooltip = "Delay MIDI control by 0-100 ms";
    delay.role = ControlRole::fader;
    delay.domain = StateDomain::musicalState;
    delay.valueFormat = { true, 0, 1.0, " ms" };
    delay.manualRange = { true, 0.0, 100.0, 1.0, 0.0 };

    SimplePromptSpec result;
    result.promptId = "midi-options";
    result.title = "MIDI / Session";
    result.parameterIds = { "midiPort", "midiDelayMs" };
    result.controls = { std::move(channel), std::move(delay) };
    return result;
}

SimpleControlSpec makeCompensatedAlignmentControl()
{
    SimpleControlSpec result;
    result.controlId = "compensated-alignment-control";
    result.label = "ALIGNMENT";
    result.role = ControlRole::choice;
    result.choiceLabels = { "LIVE", "COMPENSATED" };
    result.choicePresentation = ChoicePresentation::segmented;
    result.tooltip = "LIVE disables dry/wet alignment and host compensation; "
                     "COMPENSATED enables both";
    SimpleControlSpec::CompositePairSpec pair;
    pair.firstParameterId = "align";
    pair.secondParameterId = "pdc";
    pair.firstLabel = "DRY/WET ALIGN";
    pair.secondLabel = "HOST COMP";
    result.compositePair = std::move(pair);
    return result;
}

const char* taskName(TaskId task) noexcept
{
    switch (task)
    {
        case TaskId::core: return "CORE";
        case TaskId::shape: return "SHAPE";
        case TaskId::control: return "CTRL";
        case TaskId::io: return "I/O";
    }
    return "";
}

bool hasValidationErrors(const std::vector<ValidationIssue>& issues) noexcept
{
    return std::any_of(issues.begin(), issues.end(), [](const auto& item) { return item.severity == IssueSeverity::error; });
}

std::vector<ValidationIssue> validateDefinition(const SimplePluginDefinition& definition)
{
    std::vector<ValidationIssue> issues;
    if (definition.product.productId.empty()) error(issues, "product.id.empty", "product", "Stable product ID required.");
    if (definition.product.displayName.empty()) error(issues, "product.name.empty", "product", "Display name required.");
    if (definition.macros.empty() || definition.macros.size() > 4)
        error(issues, "macros.count", "macros", "Simple definitions require one to four macros.");

    std::set<TaskId> tasks;
    for (const auto& page : definition.pages)
        if (!tasks.insert(page.taskId).second) error(issues, "page.duplicate", page.label, "Task declared twice.");
    if (definition.taskSurfaceModel == TaskSurfaceModel::mainAndIo)
    {
        const bool humanMainModel = definition.pages.size() == 2
                                    && definition.pages[0].taskId == TaskId::core
                                    && definition.pages[0].label == "MAIN"
                                    && definition.pages[1].taskId == TaskId::io
                                    && definition.pages[1].label == "I/O";
        if (!humanMainModel)
            error(issues, "page.coverage", "pages",
                  "Main/I-O definitions require exactly MAIN then I/O.");
        else if (!definition.pages.front().fixedActions.empty())
            error(issues, "main.fixed-actions", "MAIN",
                  "MAIN parameters require one scrollable reading flow; persistent musical footers are prohibited.");
    }
    else
    {
        if (definition.pages.empty() || definition.pages.size() > 4
            || definition.pages.front().taskId != TaskId::core)
            error(issues, "page.specialist.coverage", "pages",
                  "Specialist task surfaces require one to four pages beginning with the core task.");
        for (const auto& page : definition.pages)
            if (page.label.empty())
                error(issues, "page.specialist.label", "pages",
                      "Specialist task pages require explicit user-facing labels.");
    }

    std::unordered_set<std::string> parameters, prompts, inspectors;
    std::unordered_map<std::string, const SimplePromptSpec*> promptById;
    std::unordered_map<std::string, const SimpleInspectorSpec*> inspectorById;
    for (const auto& item : definition.parameters)
    {
        if (item.parameterId.empty() || !parameters.insert(item.parameterId).second)
            error(issues, "parameter.id", item.parameterId, "Parameter IDs must be non-empty and unique.");
        if ((item.access == ParameterAccess::prompt || item.access == ParameterAccess::inspector) && item.accessTargetId.empty())
            error(issues, "parameter.target", item.parameterId, "Prompt/inspector access requires a target.");
        if (item.access == ParameterAccess::backendOnly && item.backendJustification.empty())
            error(issues, "parameter.backend-justification", item.parameterId,
                  "Backend-only state requires an explicit consumer justification.");
    }
    for (const auto& item : definition.prompts)
    {
        if (item.promptId.empty() || !prompts.insert(item.promptId).second)
            error(issues, "prompt.id", item.promptId, "Prompt IDs must be non-empty and unique.");
        else
            promptById.emplace(item.promptId, &item);
        for (const auto& id : item.parameterIds)
            if (parameters.count(id) == 0) error(issues, "prompt.parameter", item.promptId, "Unknown prompt parameter: " + id);

        const auto requireInlineFilterBand = [&](const std::string& prefix)
        {
            const auto onId = prefix + "_on";
            const auto frequencyId = prefix + "_freq";
            const auto slopeId = prefix + "_slope";
            const auto owns = [&](const std::string& id)
            {
                return std::find(item.parameterIds.begin(), item.parameterIds.end(), id) != item.parameterIds.end();
            };
            if (!owns(onId) || !owns(frequencyId) || !owns(slopeId))
                return;

            const auto owner = std::find_if(item.controls.begin(), item.controls.end(), [&](const auto& control)
            {
                return control.parameterId == frequencyId;
            });
            const bool composed = owner != item.controls.end()
                                  && owner->inlineToggle.has_value()
                                  && owner->inlineToggle->parameterId == onId
                                  && owner->inlineChoice.has_value()
                                  && owner->inlineChoice->parameterId == slopeId;
            const bool hasSplitRows = std::any_of(item.controls.begin(), item.controls.end(), [&](const auto& control)
            {
                return control.parameterId == onId || control.parameterId == slopeId;
            });
            if (!composed || hasSplitRows)
                error(issues, "prompt.filter-band.composition", item.promptId,
                      prefix + " must be one row: inline ON, frequency rail and inline slope.");
        };
        requireInlineFilterBand("filter_hp");
        requireInlineFilterBand("filter_lp");
        requireInlineFilterBand("sidechain_hp");
        requireInlineFilterBand("sidechain_lp");
    }
    for (const auto& item : definition.inspectors)
    {
        if (item.inspectorId.empty() || !inspectors.insert(item.inspectorId).second)
            error(issues, "inspector.id", item.inspectorId, "Inspector IDs must be non-empty and unique.");
        else
            inspectorById.emplace(item.inspectorId, &item);
        for (const auto& group : item.groups)
            if (group.nestingDepth > 1) error(issues, "nesting.depth", group.groupId, "Maximum nesting depth is one.");
    }
    for (const auto& item : definition.parameters)
    {
        if (item.access == ParameterAccess::prompt && prompts.count(item.accessTargetId) == 0)
            error(issues, "parameter.prompt", item.parameterId, "Unknown prompt target.");
        else if (item.access == ParameterAccess::prompt)
        {
            const auto* target = promptById.at(item.accessTargetId);
            if (std::find(target->parameterIds.begin(), target->parameterIds.end(), item.parameterId) == target->parameterIds.end())
                error(issues, "parameter.prompt.binding", item.parameterId, "Parameter is absent from its declared prompt.");
        }
        if (item.access == ParameterAccess::inspector && inspectors.count(item.accessTargetId) == 0)
            error(issues, "parameter.inspector", item.parameterId, "Unknown inspector target.");
        else if (item.access == ParameterAccess::inspector)
        {
            bool found = false;
            for (const auto& group : inspectorById.at(item.accessTargetId)->groups)
                for (const auto& candidate : group.controls)
                    found = found || candidate.parameterId == item.parameterId;
            if (!found) error(issues, "parameter.inspector.binding", item.parameterId, "Parameter is absent from its declared inspector.");
        }
    }

    const auto allControls = controlsOf(definition);
    std::unordered_set<std::string> controlIds, represented;
    bool sidechain = false, substitution = false;
    unsigned hp = 0, lp = 0;
    for (const auto* item : allControls)
    {
        if (item->controlId.empty() || !controlIds.insert(item->controlId).second)
            error(issues, "control.id", item->controlId, "Control IDs must be non-empty and unique.");
        if (!item->parameterId.empty())
        {
            if (parameters.count(item->parameterId) == 0) error(issues, "control.parameter", item->controlId, "Unknown parameter.");
            represented.insert(item->parameterId);
        }
        std::unordered_set<std::string> alternatives;
        for (const auto& alternative : item->parameterAlternatives)
        {
            if (parameters.count(alternative) == 0)
                error(issues, "control.parameter-alternative", item->controlId,
                      "Unknown alternative parameter: " + alternative);
            if (alternative == item->parameterId || !alternatives.insert(alternative).second)
                error(issues, "control.parameter-alternative.duplicate", item->controlId,
                      "Alternative parameters must be unique and distinct from the declared parameter.");
            represented.insert(alternative);
        }
        if (!item->parameterAlternatives.empty()
            && item->domain != StateDomain::musicalParameter
            && item->domain != StateDomain::musicalState)
            error(issues, "control.parameter-alternative.domain", item->controlId,
                  "Contextual alternatives require a musical parameter or musical state domain.");
        if (!item->secondaryParameterId.empty())
        {
            if (parameters.count(item->secondaryParameterId) == 0)
                error(issues, "control.secondary-parameter", item->controlId, "Unknown secondary parameter.");
            represented.insert(item->secondaryParameterId);
        }
        if (item->compositePair.has_value())
        {
            const auto& pair = *item->compositePair;
            const bool knownFirst = !pair.firstParameterId.empty()
                                    && parameters.count(pair.firstParameterId) != 0;
            const bool knownSecond = !pair.secondParameterId.empty()
                                     && parameters.count(pair.secondParameterId) != 0;
            if (!knownFirst || !knownSecond)
                error(issues, "control.composite-pair.parameter", item->controlId,
                      "Composite pair requires two declared parameters.");
            else
            {
                represented.insert(pair.firstParameterId);
                represented.insert(pair.secondParameterId);
            }
            if (pair.firstParameterId == pair.secondParameterId)
                error(issues, "control.composite-pair.duplicate", item->controlId,
                      "Composite pair parameters must be distinct.");
            if (item->role != ControlRole::choice
                || item->choicePresentation != ChoicePresentation::segmented
                || item->choiceLabels.size() != 2)
                error(issues, "control.composite-pair.presentation", item->controlId,
                      "Composite pair requires one two-destination segmented choice.");
            if (!item->parameterId.empty() || !item->secondaryParameterId.empty()
                || !item->choiceValues.empty())
                error(issues, "control.composite-pair.binding", item->controlId,
                      "Composite pair owns its bindings and cannot declare a direct parameter or choice remap.");
            if (pair.firstLabel.empty() || pair.secondLabel.empty() || pair.mixedLabel.empty())
                error(issues, "control.composite-pair.labels", item->controlId,
                      "Composite pair requires accessible labels for both parameters and mixed state.");
            const std::array values {
                pair.firstChoiceFirstValue, pair.firstChoiceSecondValue,
                pair.secondChoiceFirstValue, pair.secondChoiceSecondValue
            };
            if (std::any_of(values.begin(), values.end(),
                            [](double value) { return !std::isfinite(value); }))
                error(issues, "control.composite-pair.values", item->controlId,
                      "Composite pair destination values must be finite.");
        }
        if (item->inlineToggle.has_value())
        {
            const auto& inlineToggle = *item->inlineToggle;
            if (inlineToggle.parameterId.empty() || parameters.count(inlineToggle.parameterId) == 0)
                error(issues, "control.inline-toggle.parameter", item->controlId,
                      "Inline toggle requires a declared parameter.");
            else
                represented.insert(inlineToggle.parameterId);
            if (inlineToggle.label.empty())
                error(issues, "control.inline-toggle.label", item->controlId,
                      "Inline toggle requires a visible label.");
            if (inlineToggle.parameterId == item->parameterId
                || inlineToggle.parameterId == item->secondaryParameterId)
                error(issues, "control.inline-toggle.duplicate", item->controlId,
                      "Inline toggle must own a distinct parameter.");
            if (item->role != ControlRole::knob && item->role != ControlRole::fader
                && item->role != ControlRole::choice && item->role != ControlRole::macro)
                error(issues, "control.inline-toggle.role", item->controlId,
                      "Inline toggles require a row-like knob, fader, choice or macro owner.");
        }
        if (item->inlineChoice.has_value())
        {
            const auto& inlineChoice = *item->inlineChoice;
            if (inlineChoice.parameterId.empty() || parameters.count(inlineChoice.parameterId) == 0)
                error(issues, "control.inline-choice.parameter", item->controlId,
                      "Inline choice requires a declared parameter.");
            else
                represented.insert(inlineChoice.parameterId);
            if (inlineChoice.labels.size() < 2 || inlineChoice.labels.size() > 4)
                error(issues, "control.inline-choice.labels", item->controlId,
                      "Inline choice requires two to four labels.");
            if (inlineChoice.parameterId == item->parameterId
                || inlineChoice.parameterId == item->secondaryParameterId
                || (item->inlineToggle.has_value()
                    && inlineChoice.parameterId == item->inlineToggle->parameterId))
                error(issues, "control.inline-choice.duplicate", item->controlId,
                      "Inline choice must own a distinct parameter.");
            if (item->role != ControlRole::knob && item->role != ControlRole::fader
                && item->role != ControlRole::choice)
                error(issues, "control.inline-choice.role", item->controlId,
                      "Inline choices require a row-like knob, fader or choice owner.");
            if (item->role == ControlRole::choice
                && item->choicePresentation == ChoicePresentation::segmented)
                error(issues, "control.inline-choice.segmented-owner", item->controlId,
                      "Segmented owner cannot also contain an inline choice.");
        }
        const auto checkConditions = [&](const std::vector<Condition>& conditions)
        {
            for (const auto& condition : conditions)
                if (condition.comparison != Comparison::always && parameters.count(condition.parameterId) == 0)
                    error(issues, "condition.parameter", item->controlId, "Unknown condition parameter.");
        };
        checkConditions(item->visibleWhen);
        checkConditions(item->enabledWhen);
        sidechain = sidechain || item->capability == CapabilityTag::sidechain;
        hp += item->capability == CapabilityTag::highPass ? 1u : 0u;
        lp += item->capability == CapabilityTag::lowPass ? 1u : 0u;
        substitution = substitution || !item->substituteWith.empty()
                       || !item->parameterAlternatives.empty();
    }
    // Auxiliary controls are rendered by MACROS rather than a product page,
    // but still participate in capability validation explicitly.
    sidechain = sidechain || std::any_of(definition.auxiliaryControls.begin(),
                                         definition.auxiliaryControls.end(),
                                         [](const auto& item)
                                         {
                                             return item.capability == CapabilityTag::sidechain;
                                         });
    for (const auto& macro : definition.macros)
        if (macro.role != ControlRole::macro) error(issues, "macro.role", macro.controlId, "Macro deck controls must use the macro role.");
    for (const auto& page : definition.pages)
        for (const auto& action : page.fixedActions)
        {
            if (action.role != ControlRole::action && action.role != ControlRole::toggle)
                error(issues, "page.fixed-action.role", action.controlId,
                      "Fixed page utilities must use the action or toggle role.");
            if (action.role == ControlRole::action
                && action.promptId.empty() && action.inspectorId.empty())
                error(issues, "page.fixed-action.route", action.controlId,
                      "Fixed action utilities require a prompt or inspector route.");
        }

    const auto validateChoicePresentation = [&](const SimpleControlSpec& control)
    {
        if (!control.choiceActionIds.empty())
        {
            if (control.role != ControlRole::choice)
                error(issues, "choice.actions.role", control.controlId,
                      "Action-backed choices require the choice role.");
            if (control.choiceActionIds.size() != control.choiceLabels.size()
                || control.choiceActionIds.size() < 2)
                error(issues, "choice.actions.count", control.controlId,
                      "Action-backed choices require one action per visible label.");
            if (std::any_of(control.choiceActionIds.begin(), control.choiceActionIds.end(),
                            [](const auto& id) { return id.empty(); }))
                error(issues, "choice.actions.empty", control.controlId,
                      "Action-backed choice ids cannot be empty.");
            if (!control.choiceValues.empty() || control.compositePair.has_value())
                error(issues, "choice.actions.exclusive", control.controlId,
                      "Action-backed choices cannot also remap a parameter or composite pair.");
        }
        if (!control.choiceValues.empty())
        {
            if (control.role != ControlRole::choice)
                error(issues, "choice.values.role", control.controlId,
                      "Choice value remapping requires the choice role.");
            if (control.choiceValues.size() != control.choiceLabels.size()
                || control.choiceValues.size() < 2)
                error(issues, "choice.values.count", control.controlId,
                      "Choice value remapping requires one raw value per visible label.");
            std::set<double> uniqueValues(control.choiceValues.begin(), control.choiceValues.end());
            if (uniqueValues.size() != control.choiceValues.size())
                error(issues, "choice.values.unique", control.controlId,
                      "Choice value remapping cannot contain duplicate raw values.");
            if (std::any_of(control.choiceValues.begin(), control.choiceValues.end(),
                            [](double value) { return !std::isfinite(value); }))
                error(issues, "choice.values.finite", control.controlId,
                      "Choice value remapping requires finite raw values.");
        }
        if (control.choicePresentation == ChoicePresentation::menu)
        {
            if (control.role != ControlRole::choice)
                error(issues, "choice.menu.role", control.controlId,
                      "Menu presentation requires the choice role.");
            if (control.choiceLabels.size() < 2)
                error(issues, "choice.menu.labels", control.controlId,
                      "Menu presentation requires at least two explicit labels.");
            return;
        }
        if (control.choicePresentation != ChoicePresentation::segmented) return;
        if (control.role != ControlRole::choice)
            error(issues, "choice.segmented.role", control.controlId,
                  "Segmented presentation requires the choice role.");
        if (control.choiceLabels.size() < 2 || control.choiceLabels.size() > 5)
            error(issues, "choice.segmented.labels", control.controlId,
                  "Segmented presentation requires two to five explicit labels.");
        if (!control.promptId.empty() || !control.inspectorId.empty())
            error(issues, "choice.segmented.route", control.controlId,
                  "Segmented direct choices expand dependent values inline and do not open details.");
    };
    for (const auto& macro : definition.macros) validateChoicePresentation(macro);
    for (const auto& page : definition.pages)
    {
        for (const auto& control : page.fixedActions)
            validateChoicePresentation(control);
        for (const auto& control : page.signatureActions)
            validateChoicePresentation(control);
        for (const auto& group : page.groups)
            for (const auto& control : group.controls)
                validateChoicePresentation(control);
    }
    for (const auto* item : allControls)
    {
        if (!item->substituteWith.empty() && controlIds.count(item->substituteWith) == 0)
            error(issues, "control.substitute", item->controlId, "Unknown substitution target.");
        if (!item->contextualActionId.empty() && item->role != ControlRole::action
            && (item->visibleAlternativeControlId.empty() || controlIds.count(item->visibleAlternativeControlId) == 0))
            error(issues, "action.visible-route", item->controlId, "Contextual action needs a visible route.");
        if (!item->contextualActionId.empty() && item->role != ControlRole::action
            && !item->visibleAlternativeControlId.empty())
        {
            const auto alternative = std::find_if(
                allControls.begin(), allControls.end(),
                [&](const auto* candidate) { return candidate->controlId == item->visibleAlternativeControlId; });
            if (alternative == allControls.end() || (*alternative)->role != ControlRole::action
                || (*alternative)->contextualActionId != item->contextualActionId)
                error(issues, "action.visible-route.behaviour", item->controlId,
                      "Visible contextual route must invoke the same typed action.");
        }
        if (!item->promptId.empty() && prompts.count(item->promptId) == 0)
            error(issues, "control.prompt", item->controlId, "Unknown prompt.");
        if (!item->inspectorId.empty() && inspectors.count(item->inspectorId) == 0)
            error(issues, "control.inspector", item->controlId, "Unknown inspector.");
    }
    std::unordered_set<std::string> launchedPrompts, launchedInspectors;
    for (const auto* item : surfaceControlsOf(definition))
    {
        if (!item->promptId.empty()) launchedPrompts.insert(item->promptId);
        if (!item->inspectorId.empty()) launchedInspectors.insert(item->inspectorId);
    }
    for (const auto& item : definition.prompts)
        if (launchedPrompts.count(item.promptId) == 0)
            error(issues, "prompt.route", item.promptId, "Prompt has no visible launch route.");
    for (const auto& item : definition.inspectors)
        if (launchedInspectors.count(item.inspectorId) == 0)
            error(issues, "inspector.route", item.inspectorId, "Inspector has no visible launch route.");
    for (const auto& page : definition.pages)
    {
        if (page.groups.size() > 8)
            error(issues, "page.capacity", page.label, "More than eight direct groups require an inspector at 540x752.");
        for (const auto& group : page.groups)
            if (group.nestingDepth > 1) error(issues, "nesting.depth", group.groupId, "Maximum nesting depth is one.");
    }
    for (const auto& item : definition.parameters)
        if (item.access == ParameterAccess::direct && represented.count(item.parameterId) == 0)
        {
            const auto hidden = std::find(definition.hiddenCompatibilityInputs.begin(),
                                          definition.hiddenCompatibilityInputs.end(),
                                          item.parameterId);
            if (hidden == definition.hiddenCompatibilityInputs.end())
                error(issues, "parameter.unrepresented", item.parameterId, "Direct parameter has no control.");
        }
    for (const auto& item : definition.parameters)
    {
        if (item.access != ParameterAccess::prompt) continue;
        for (const auto* control : surfaceControlsOf(definition))
            if (control->parameterId == item.parameterId
                || control->secondaryParameterId == item.parameterId
                || (control->inlineToggle.has_value()
                    && control->inlineToggle->parameterId == item.parameterId)
                || (control->inlineChoice.has_value()
                    && control->inlineChoice->parameterId == item.parameterId))
                error(issues, "parameter.prompt.surface-duplicate", item.parameterId,
                      "Prompt-owned parameter must not be repeated as an editable surface control.");
    }
    const SimpleGroupSpec* inputMeterGroup = nullptr;
    const SimpleGroupSpec* outputMeterGroup = nullptr;
    std::size_t inputMeterIndex = 0;
    std::size_t outputMeterIndex = 0;
    for (const auto& page : definition.pages)
        for (const auto& group : page.groups)
            for (std::size_t index = 0; index < group.controls.size(); ++index)
            {
                if (group.controls[index].meterSource == MeterSource::input)
                {
                    inputMeterGroup = &group;
                    inputMeterIndex = index;
                }
                if (group.controls[index].meterSource == MeterSource::output)
                {
                    outputMeterGroup = &group;
                    outputMeterIndex = index;
                }
            }
    if (inputMeterGroup != nullptr && outputMeterGroup != nullptr
        && (inputMeterGroup != outputMeterGroup
            || inputMeterGroup->label != "LEVELS"
            || outputMeterIndex != inputMeterIndex + 1))
        error(issues, "meter.io.pair", "I/O/LEVELS",
              "INPUT and OUTPUT meters must be consecutive in one LEVELS group.");

    if (definition.capabilities.hasSidechain != sidechain) error(issues, "capability.sidechain", "capabilities", "Sidechain mismatch.");
    if (definition.capabilities.hasIndependentHighLowPass != (hp > 0 && lp > 0))
        error(issues, "capability.filters", "capabilities", "HP/LP capability mismatch.");
    if (definition.capabilities.hasModeSubstitution != substitution)
        error(issues, "capability.substitution", "capabilities", "Substitution capability mismatch.");

    std::unordered_set<std::string> whitelist;
    for (const auto& id : definition.preset.parameterWhitelist)
    {
        if (parameters.count(id) == 0) error(issues, "preset.parameter", "preset", "Unknown preset parameter: " + id);
        if (!whitelist.insert(id).second) error(issues, "preset.duplicate", "preset", "Duplicate preset parameter: " + id);
    }
    std::unordered_set<std::string> signatureRoles;
    for (const auto& item : definition.signature)
    {
        if (parameters.count(item.parameterId) == 0)
            error(issues, "signature.parameter", item.semanticRole, "Unknown signature parameter.");
        if (!signatureRoles.insert(item.semanticRole).second)
            error(issues, "signature.role.duplicate", item.semanticRole, "Duplicate signature semantic role.");
    }
    if (definition.signatureModel == SignatureModel::delayTimeline)
        for (const auto* role : { "eventSpacing", "recurrence", "satelliteDensity" })
            if (signatureRoles.count(role) == 0)
                error(issues, "signature.role.required", role,
                      "Delay timeline requires eventSpacing, recurrence and satelliteDensity.");
    if (definition.signatureModel == SignatureModel::grainRibbon)
        for (const auto* role : { "grainLifetime", "sourceSpan", "phaseA", "phaseB", "phaseC",
                                  "voiceCount", "taper", "direction", "pitch" })
            if (signatureRoles.count(role) == 0)
                error(issues, "signature.role.required", role,
                      "Grain ribbon requires lifetime, source span, three phases, voice count, taper, direction and pitch.");
    if (definition.signatureModel == SignatureModel::carrierTopology)
        for (const auto* role : { "carrierFrequency", "enginePosition", "harmonicAmount", "harmonicCapacity",
                                  "feedbackMagnitude", "feedbackPolarity", "feedbackSpacing",
                                  "engineBias", "engineRectify", "stereoTopology" })
            if (signatureRoles.count(role) == 0)
                error(issues, "signature.role.required", role,
                      "Carrier topology requires all ten causal FREQ roles.");
    if (definition.signatureModel == SignatureModel::temporalMaterial
        && !signatureRoles.empty())
        error(issues, "signature.role.prohibited", "temporalMaterial",
              "Real-telemetry signatures must not declare parameter-driven geometry.");
    return issues;
}

const SimpleTokens& defaultTokens() noexcept
{
    static const SimpleTokens tokens;
    return tokens;
}

bool evaluateCondition(const Condition& condition, const ParameterSnapshot& values) noexcept
{
    if (condition.comparison == Comparison::always) return true;
    const auto found = values.find(condition.parameterId);
    if (found == values.end()) return false;
    const auto actual = found->second;
    constexpr double e = 1.0e-9;
    switch (condition.comparison)
    {
        case Comparison::equal: return std::abs(actual - condition.value) <= e;
        case Comparison::notEqual: return std::abs(actual - condition.value) > e;
        case Comparison::greater: return actual > condition.value;
        case Comparison::greaterOrEqual: return actual >= condition.value;
        case Comparison::less: return actual < condition.value;
        case Comparison::lessOrEqual: return actual <= condition.value;
        case Comparison::truthy: return std::abs(actual) > e;
        case Comparison::falsy: return std::abs(actual) <= e;
        case Comparison::always: return true;
    }
    return false;
}

CompositePairState resolveCompositePairState(
    const SimpleControlSpec::CompositePairSpec& pair,
    double firstValue, double secondValue) noexcept
{
    if (!std::isfinite(firstValue) || !std::isfinite(secondValue))
        return CompositePairState::unavailable;
    constexpr double epsilon = 1.0e-6;
    const auto matches = [=](double actual, double expected)
    {
        return std::abs(actual - expected) <= epsilon;
    };
    if (matches(firstValue, pair.firstChoiceFirstValue)
        && matches(secondValue, pair.firstChoiceSecondValue))
        return CompositePairState::firstChoice;
    if (matches(firstValue, pair.secondChoiceFirstValue)
        && matches(secondValue, pair.secondChoiceSecondValue))
        return CompositePairState::secondChoice;
    return CompositePairState::mixed;
}

std::vector<ResolvedControl> resolvePage(const SimplePluginDefinition& definition, TaskId task, const ParameterSnapshot& values)
{
    std::vector<const SimpleControlSpec*> source;
    for (const auto& item : definition.macros) source.push_back(&item);
    const auto page = std::find_if(definition.pages.begin(), definition.pages.end(),
                                   [task](const auto& item) { return item.taskId == task; });
    if (page != definition.pages.end())
    {
        for (const auto& item : page->fixedActions) source.push_back(&item);
        for (const auto& group : page->groups)
            for (const auto& item : group.controls) source.push_back(&item);
    }
    std::vector<ResolvedControl> out;
    std::unordered_map<std::string, std::size_t> index;
    for (const auto* item : source)
    {
        index.emplace(item->controlId, out.size());
        out.push_back({ item->controlId, pass(item->visibleWhen, values), pass(item->enabledWhen, values), {} });
    }
    for (const auto* item : source)
    {
        auto current = index.find(item->controlId);
        if (current == index.end() || out[current->second].visible || item->substituteWith.empty()) continue;
        auto replacement = index.find(item->substituteWith);
        if (replacement != index.end())
        {
            out[replacement->second].visible = true;
            out[current->second].substitutedBy = item->substituteWith;
        }
    }
    return out;
}

void SimpleBindingStore::bind(const SimplePluginDefinition& definition, const BindingFactory& factory)
{
    clear();
    if (!factory) return;
    for (const auto* item : controlsOf(definition))
        if (!item->parameterId.empty())
            if (auto binding = factory(item->parameterId, item->controlId)) bindings.push_back(std::move(binding));
}
void SimpleBindingStore::clear() noexcept { bindings.clear(); }
std::size_t SimpleBindingStore::size() const noexcept { return bindings.size(); }

GlobalSettings& SimpleUiStateStore::global() noexcept { return globalSettings; }
const GlobalSettings& SimpleUiStateStore::global() const noexcept { return globalSettings; }
UiInstanceState& SimpleUiStateStore::instance() noexcept { return instanceState; }
const UiInstanceState& SimpleUiStateStore::instance() const noexcept { return instanceState; }
MusicalState& SimpleUiStateStore::musical() noexcept { return musicalState; }
const MusicalState& SimpleUiStateStore::musical() const noexcept { return musicalState; }
EffectiveAppearance SimpleUiStateStore::effectiveAppearance(bool reducedMotion) const
{
    EffectiveAppearance out;
    out.style = globalSettings.style;
    out.motion = reducedMotion ? MotionIntensity::off : MotionIntensity::full;
    out.paletteId = "light";
    out.visualResponse = !reducedMotion;
    return out;
}

PresetPayload makePresetPayload(const SimplePluginDefinition& definition, const ParameterSnapshot& parameters,
                                const MusicalState& musicalState)
{
    return makePresetPayload(definition.preset, parameters, musicalState);
}

PresetPayload makePresetPayload(const PresetSpec& preset, const ParameterSnapshot& parameters,
                                const MusicalState& musicalState)
{
    PresetPayload out;
    for (const auto& id : preset.parameterWhitelist)
        if (const auto item = parameters.find(id); item != parameters.end()) out.parameters.insert(*item);
    for (const auto& id : preset.musicalStateWhitelist)
    {
        if (const auto item = musicalState.values.find(id); item != musicalState.values.end())
            out.musicalState.insert(*item);
        else if (const auto text = musicalState.textValues.find(id); text != musicalState.textValues.end())
            out.musicalTextState.insert(*text);
    }
    return out;
}

bool Bounds::contains(const Bounds& other) const noexcept
{
    return other.x >= x && other.y >= y && other.right() <= right() && other.bottom() <= bottom();
}
bool Bounds::intersects(const Bounds& other) const noexcept
{
    return !empty() && !other.empty() && x < other.right() && right() > other.x && y < other.bottom() && bottom() > other.y;
}

SimpleLayoutPlan computeLayout(const SimplePluginDefinition& definition, TaskId task, int width, int height,
                               const SimpleTokens& tokens)
{
    width = std::max(width, tokens.layout.minimumWidth);
    height = std::max(height, tokens.layout.canonicalHeight);
    SimpleLayoutPlan out;
    out.canvas = { 0, 0, width, height };
    out.header = { 0, 0, width, tokens.layout.headerHeight };
    out.tabs = { 0, out.header.bottom(), width, tokens.layout.tabsHeight };
    out.macroDeck = { 0, out.tabs.bottom(), width, tokens.layout.macroDeckHeight };
    out.content = { tokens.layout.pagePadding, out.macroDeck.bottom(), width - tokens.layout.pagePadding * 2,
                    height - tokens.layout.pagePadding - out.macroDeck.bottom() };
    const auto count = static_cast<int>(definition.macros.size());
    if (count > 0)
    {
        const auto itemWidth = (width - tokens.layout.pagePadding * 2 - tokens.layout.itemGap * (count - 1)) / count;
        auto x = tokens.layout.pagePadding;
        for (const auto& item : definition.macros)
        {
            out.macros.push_back({ item.controlId, { x, out.macroDeck.y + tokens.layout.itemGap, itemWidth,
                                                     out.macroDeck.height - tokens.layout.itemGap * 2 } });
            x += itemWidth + tokens.layout.itemGap;
        }
    }
    const auto page = std::find_if(definition.pages.begin(), definition.pages.end(),
                                   [task](const auto& item) { return item.taskId == task; });
    if (page == definition.pages.end() || page->groups.empty()) return out;
    const int columns = out.content.width >= 480 ? 2 : 1;
    const int rows = (static_cast<int>(page->groups.size()) + columns - 1) / columns;
    const int cellWidth = (out.content.width - tokens.layout.itemGap * (columns - 1)) / columns;
    const int cellHeight = (out.content.height - tokens.layout.itemGap * (rows - 1)) / rows;
    for (std::size_t i = 0; i < page->groups.size(); ++i)
    {
        const int column = static_cast<int>(i) % columns;
        const int row = static_cast<int>(i) / columns;
        const bool finalOddItem = columns == 2 && page->groups.size() > 1
                                  && (page->groups.size() % 2) == 1 && i == page->groups.size() - 1;
        out.groups.push_back({ page->groups[i].groupId,
                               { out.content.x + column * (cellWidth + tokens.layout.itemGap),
                                 out.content.y + row * (cellHeight + tokens.layout.itemGap),
                                 finalOddItem ? out.content.width : cellWidth, cellHeight } });
    }
    return out;
}

SimplePluginDefinition makeFixtureDefinition(const FixtureOptions& options)
{
    SimplePluginDefinition d;
    d.product = { "fixture.simple", "Simple Fixture", "2.0", "https://example.invalid/support" };
    d.capabilities = { options.sidechain, options.independentFilters, options.modeSubstitution, false };
    const auto count = std::clamp(options.macroCount, 1u, 4u);
    for (unsigned i = 1; i <= count; ++i)
    {
        const auto suffix = std::to_string(i);
        parameter(d, "macro_" + suffix);
        d.macros.push_back(control("macro-control-" + suffix, "macro_" + suffix, "MACRO " + suffix, ControlRole::macro));
    }
    if (options.macroRoute)
    {
        parameter(d, "macro_detail", ParameterAccess::prompt, "macro-options");
        d.macros.front().promptId = "macro-options";
        d.prompts.push_back({ "macro-options", "Macro options", { "macro_detail" }, {} });
    }
    parameter(d, "mode");
    parameter(d, "detail_a");
    SimpleGroupSpec engine { "core-engine", "ENGINE",
                             { control("mode-control", "mode", "MODE", ControlRole::choice),
                               control("detail-a-control", "detail_a", "DETAIL A") }, {}, 0 };
    if (options.modeSubstitution)
    {
        parameter(d, "detail_b");
        engine.controls[1].visibleWhen.push_back({ "mode", Comparison::equal, 0.0 });
        engine.controls[1].substituteWith = "detail-b-control";
        engine.controls[1].capability = CapabilityTag::modeSubstitution;
        auto b = control("detail-b-control", "detail_b", "DETAIL B");
        b.visibleWhen.push_back({ "mode", Comparison::equal, 1.0 });
        engine.controls.push_back(std::move(b));
    }
    for (unsigned i = static_cast<unsigned>(engine.controls.size());
         i < options.directControlCount; ++i)
    {
        const auto suffix = std::to_string(i + 1);
        parameter(d, "direct_" + suffix);
        engine.controls.push_back(
            control("direct-control-" + suffix, "direct_" + suffix, "DIRECT " + suffix));
    }
    SimplePageSpec core { TaskId::core, "MAIN", { engine } };
    parameter(d, "shape_amount");
    core.groups.push_back({ "shape-main", "SHAPE", { control("shape-control", "shape_amount", "AMOUNT") }, {}, 0 });
    parameter(d, "control_amount");
    core.groups.push_back({ "control-main", "CONTROL", { control("control-control", "control_amount", "AMOUNT") }, {}, 0 });
    parameter(d, "input_gain");
    SimplePageSpec io { TaskId::io, "I/O",
                        { { "io-main", "INPUT / OUTPUT", { control("input-control", "input_gain", "INPUT", ControlRole::fader) }, {}, 0 } } };
    if (options.independentFilters)
    {
        parameter(d, "hp_cutoff"); parameter(d, "lp_cutoff");
        auto hp = control("hp-control", "hp_cutoff", "HP", ControlRole::filterBand);
        auto lp = control("lp-control", "lp_cutoff", "LP", ControlRole::filterBand);
        hp.capability = CapabilityTag::highPass; lp.capability = CapabilityTag::lowPass;
        io.groups.push_back({ "io-filter", "FILTER", { hp, lp }, {}, 0 });
    }
    if (options.sidechain)
    {
        parameter(d, "sidechain_amount"); parameter(d, "sidechain_source", ParameterAccess::prompt, "sidechain-options");
        auto sc = control("sidechain-control", "sidechain_amount", "SIDECHAIN", ControlRole::toggle);
        sc.capability = CapabilityTag::sidechain; sc.promptId = "sidechain-options";
        core.groups.front().controls.push_back(std::move(sc));
        d.prompts.push_back({ "sidechain-options", "Sidechain options", { "sidechain_source" }, {} });
    }
    if (options.inspector)
    {
        parameter(d, "advanced_amount", ParameterAccess::inspector, "advanced-inspector");
        auto open = control("advanced-action", {}, "ADVANCED", ControlRole::action);
        open.domain = StateDomain::uiInstance; open.inspectorId = "advanced-inspector";
        core.groups.push_back({ "core-advanced", "ADVANCED", { std::move(open) }, {}, 0 });
        d.inspectors.push_back({ "advanced-inspector", "Advanced",
                                 { { "advanced-group", "ADVANCED", { control("advanced-control", "advanced_amount", "AMOUNT") }, {}, 1 } } });
    }
    if (options.contextualAction)
    {
        auto visible = control("linear-action", {}, "LINEAR MODE", ControlRole::action);
        visible.domain = StateDomain::uiInstance;
        visible.contextualActionId = "toggle-linear";
        io.groups.push_back({ "io-context", "OPTIONS", { std::move(visible) }, {}, 0 });
        auto& target = options.independentFilters ? io.groups.back().controls.front() : io.groups.front().controls.front();
        target.contextualActionId = "toggle-linear"; target.visibleAlternativeControlId = "linear-action";
    }
    d.pages = { std::move(core), std::move(io) };
    d.signature.push_back({ "primary", d.macros.front().parameterId });
    return d;
}

std::vector<NamedFixture> makeContractFixtures()
{
    std::vector<NamedFixture> out;
    for (unsigned count = 1; count <= 4; ++count)
    {
        FixtureOptions options; options.macroCount = count;
        out.push_back({ "macros-" + std::to_string(count), makeFixtureDefinition(options) });
    }
    FixtureOptions full; full.sidechain = true; full.independentFilters = true; full.modeSubstitution = true;
    full.inspector = true; full.contextualAction = true;
    out.push_back({ "full-capabilities", makeFixtureDefinition(full) });
    FixtureOptions filters; filters.macroCount = 2; filters.independentFilters = true;
    out.push_back({ "filters-without-sidechain", makeFixtureDefinition(filters) });
    FixtureOptions macroRoute; macroRoute.macroRoute = true;
    out.push_back({ "macro-route", makeFixtureDefinition(macroRoute) });
    for (const auto count : { 4u, 8u, 12u })
    {
        FixtureOptions stress;
        stress.directControlCount = count;
        out.push_back({ "direct-rows-" + std::to_string(count), makeFixtureDefinition(stress) });
    }
    return out;
}
}
