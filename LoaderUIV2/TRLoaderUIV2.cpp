#include "Contract/LoaderPluginDefinition.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <unordered_map>
#include <unordered_set>

namespace TR::LoaderUIV2
{
namespace
{
bool controlBindsParameter(const SimpleUIV2::SimpleControlSpec& control,
                           const std::string& parameterId)
{
    return control.parameterId == parameterId
        || (control.inlineToggle.has_value()
            && control.inlineToggle->parameterId == parameterId)
        || (control.inlineChoice.has_value()
            && control.inlineChoice->parameterId == parameterId);
}
}
namespace
{
void error(std::vector<ValidationIssue>& issues,
           std::string code,
           std::string path,
           std::string message)
{
    issues.push_back({ SimpleUIV2::IssueSeverity::error, std::move(code),
                       std::move(path), std::move(message) });
}

std::vector<const SimpleUIV2::SimpleControlSpec*> controlsOf(const ScopeSpec& scope)
{
    std::vector<const SimpleUIV2::SimpleControlSpec*> controls;
    for (const auto& item : scope.macros) controls.push_back(&item);
    for (const auto& item : scope.headerAccessories) controls.push_back(&item);
    for (const auto& page : scope.pages)
    {
        for (const auto& item : page.fixedActions) controls.push_back(&item);
        for (const auto& group : page.groups)
            for (const auto& item : group.controls) controls.push_back(&item);
    }
    return controls;
}

void appendRoute(std::vector<SemanticRoute>& routes,
                 ScopeId scopeId,
                 PresentationRole role,
                 const SimpleUIV2::SimpleControlSpec& control)
{
    routes.push_back({ scopeId, role, control.controlId, control.parameterId,
                       control.visibleWhen });
    if (control.inlineToggle.has_value())
        routes.push_back({ scopeId, PresentationRole::inlineAccessory,
                           control.controlId + ".inline-toggle",
                           control.inlineToggle->parameterId, control.visibleWhen });
    if (control.inlineChoice.has_value())
        routes.push_back({ scopeId, PresentationRole::inlineAccessory,
                           control.controlId + ".inline-choice",
                           control.inlineChoice->parameterId, control.visibleWhen });
}

bool conditionsAreMutuallyExclusive(const std::vector<SimpleUIV2::Condition>& first,
                                    const std::vector<SimpleUIV2::Condition>& second)
{
    using SimpleUIV2::Comparison;
    for (const auto& left : first)
        for (const auto& right : second)
        {
            if (left.parameterId != right.parameterId) continue;
            if (left.comparison == Comparison::equal && right.comparison == Comparison::equal
                && left.value != right.value)
                return true;
            if (left.value == right.value
                && ((left.comparison == Comparison::equal
                     && right.comparison == Comparison::notEqual)
                    || (left.comparison == Comparison::notEqual
                        && right.comparison == Comparison::equal)))
                return true;
        }
    return false;
}

void validateChoiceValueMap(const SimpleUIV2::SimpleControlSpec& control,
                            const std::string& path,
                            std::vector<ValidationIssue>& issues)
{
    if (control.choiceValues.empty()) return;
    if (control.role != SimpleUIV2::ControlRole::choice)
        error(issues, "choice.values.role", path,
              "Choice value remapping requires the choice role.");
    if (control.choiceValues.size() != control.choiceLabels.size()
        || control.choiceValues.size() < 2)
        error(issues, "choice.values.count", path,
              "Choice value remapping requires one raw value per visible label.");
    std::set<double> uniqueValues(control.choiceValues.begin(), control.choiceValues.end());
    if (uniqueValues.size() != control.choiceValues.size())
        error(issues, "choice.values.unique", path,
              "Choice value remapping cannot contain duplicate raw values.");
    if (std::any_of(control.choiceValues.begin(), control.choiceValues.end(),
                    [](double value) { return !std::isfinite(value); }))
        error(issues, "choice.values.finite", path,
              "Choice value remapping requires finite raw values.");
}
}

bool hasValidationErrors(const std::vector<ValidationIssue>& issues) noexcept
{
    return std::any_of(issues.begin(), issues.end(), [](const auto& issue)
    {
        return issue.severity == SimpleUIV2::IssueSeverity::error;
    });
}

const char* presentationRoleName(PresentationRole role) noexcept
{
    switch (role)
    {
        case PresentationRole::macro: return "macro";
        case PresentationRole::row: return "row";
        case PresentationRole::inlineAccessory: return "inline-accessory";
        case PresentationRole::scopeHeader: return "scope-header";
        case PresentationRole::fixedTask: return "fixed-task";
        case PresentationRole::inspectorLauncher: return "inspector-launcher";
        case PresentationRole::globalConsole: return "global-console";
    }
    return "row";
}

std::vector<SemanticRoute> semanticRoutes(const LoaderPluginDefinition& definition)
{
    std::vector<SemanticRoute> routes;
    for (const auto& scope : definition.scopes)
    {
        if (scope.kind == ScopeKind::loader && !scope.enableParameterId.empty())
            routes.push_back({ scope.scopeId, PresentationRole::scopeHeader,
                               "enable", scope.enableParameterId, {} });
        for (const auto& control : scope.headerAccessories)
            appendRoute(routes, scope.scopeId, PresentationRole::scopeHeader, control);
        for (const auto& control : scope.macros)
            appendRoute(routes, scope.scopeId, PresentationRole::macro, control);
        for (const auto& page : scope.pages)
        {
            for (const auto& control : page.fixedActions)
                appendRoute(routes, scope.scopeId, PresentationRole::fixedTask, control);
            for (const auto& group : page.groups)
                for (const auto& control : group.controls)
                {
                    const auto role = scope.kind == ScopeKind::global
                                          ? PresentationRole::globalConsole
                                          : (!control.inspectorId.empty() || !control.promptId.empty()
                                                 ? PresentationRole::inspectorLauncher
                                                 : PresentationRole::row);
                    appendRoute(routes, scope.scopeId, role, control);
                }
        }
    }

    for (const auto& control : definition.auxiliaryControls)
        appendRoute(routes, ScopeId::global, PresentationRole::globalConsole, control);
    return routes;
}

std::vector<ValidationIssue> validateDefinition(const LoaderPluginDefinition& definition)
{
    std::vector<ValidationIssue> issues;
    if (definition.product.productId.empty())
        error(issues, "product.id.empty", "product", "Stable product ID required.");
    if (definition.product.displayName.empty())
        error(issues, "product.name.empty", "product", "Display name required.");

    std::set<std::string> parameterIds;
    for (const auto& parameter : definition.parameters)
    {
        if (parameter.parameterId.empty() || !parameterIds.insert(parameter.parameterId).second)
            error(issues, "parameter.id.invalid", "parameters", "Parameter IDs must be non-empty and unique.");
        if (parameter.access == SimpleUIV2::ParameterAccess::backendOnly
            && parameter.backendJustification.empty())
            error(issues, "parameter.backend-justification", parameter.parameterId,
                  "Backend-only state requires an explicit consumer justification.");
    }

    std::unordered_map<std::string, const SimpleUIV2::SimplePromptSpec*> prompts;
    std::unordered_map<std::string, const SimpleUIV2::SimpleInspectorSpec*> inspectors;
    for (const auto& prompt : definition.prompts)
    {
        if (prompt.promptId.empty() || !prompts.emplace(prompt.promptId, &prompt).second)
            error(issues, "prompt.id.invalid", "prompts", "Prompt IDs must be non-empty and unique.");
        for (const auto& parameter : prompt.parameterIds)
            if (!parameterIds.count(parameter))
                error(issues, "prompt.parameter.unknown", prompt.promptId,
                      "Prompt references an undeclared parameter: " + parameter);
        for (const auto& control : prompt.controls)
        {
            if (!control.parameterId.empty() && !parameterIds.count(control.parameterId))
                error(issues, "prompt.control.unknown", prompt.promptId,
                      "Prompt control references an undeclared parameter.");
            validateChoiceValueMap(control, "prompt." + prompt.promptId + "." + control.controlId,
                                   issues);
        }
    }
    for (const auto& inspector : definition.inspectors)
    {
        if (inspector.inspectorId.empty() || !inspectors.emplace(inspector.inspectorId, &inspector).second)
            error(issues, "inspector.id.invalid", "inspectors",
                  "Inspector IDs must be non-empty and unique.");
        for (const auto& group : inspector.groups)
            for (const auto& control : group.controls)
            {
                if (!control.parameterId.empty() && !parameterIds.count(control.parameterId))
                    error(issues, "inspector.control.unknown", inspector.inspectorId,
                          "Inspector control references an undeclared parameter.");
                validateChoiceValueMap(control,
                                       "inspector." + inspector.inspectorId + "." + control.controlId,
                                       issues);
            }
    }

    std::unordered_set<std::string> representedParameters;
    std::unordered_set<std::string> launchedPrompts;
    std::unordered_set<std::string> launchedInspectors;

    if (definition.scopes.size() != 4)
        error(issues, "scope.count", "scopes", "Loader definitions require A, B, C and GLOBAL.");
    std::set<ScopeId> scopeIds;
    for (const auto& scope : definition.scopes)
    {
        const auto path = std::string("scope.") + scopeName(scope.scopeId);
        if (!scopeIds.insert(scope.scopeId).second)
            error(issues, "scope.duplicate", path, "Scope declared twice.");
        if (scope.label.empty())
            error(issues, "scope.label.empty", path, "Visible scope label required.");
        if (scope.macros.empty() || scope.macros.size() > 8)
            error(issues, "scope.macros.count", path,
                  "Each scope requires one to four visible macros and at most eight conditional descriptors.");

        std::set<SimpleUIV2::TaskId> tasks;
        for (const auto& page : scope.pages)
            if (!tasks.insert(page.taskId).second)
                error(issues, "scope.task.duplicate", path, "Task declared twice in scope.");
        if (tasks.size() != 4)
            error(issues, "scope.task.count", path, "Every scope requires CORE, SHAPE, CTRL and I/O.");

        if (scope.kind == ScopeKind::loader)
        {
            if (scope.enableParameterId.empty())
                error(issues, "scope.enable.empty", path, "Loader enable parameter required.");
            else if (!parameterIds.count(scope.enableParameterId))
                error(issues, "scope.enable.unknown", path, "Loader enable parameter is undeclared.");
            else
                representedParameters.insert(scope.enableParameterId);
            if (scope.asset.kind != AssetKind::none && scope.asset.stateId.empty())
                error(issues, "scope.asset.state.empty", path, "External assets require a musical state ID.");
            if (!scope.asset.stateId.empty()) representedParameters.insert(scope.asset.stateId);
            if (scope.headerAccessories.size() > 1)
                error(issues, "scope.header-accessory.count", path,
                      "A loader signature supports at most one accessory beside ENABLE.");
            for (const auto& accessory : scope.headerAccessories)
            {
                const auto accessoryPath = path + ".header." + accessory.controlId;
                if (accessory.parameterId.empty())
                    error(issues, "scope.header-accessory.parameter", accessoryPath,
                          "A signature-header accessory requires a direct parameter.");
                if (accessory.role != SimpleUIV2::ControlRole::toggle
                    && accessory.role != SimpleUIV2::ControlRole::choice)
                    error(issues, "scope.header-accessory.role", accessoryPath,
                          "A signature-header accessory must be a toggle or compact choice.");
                if (accessory.role == SimpleUIV2::ControlRole::choice
                    && (accessory.choiceLabels.size() < 2 || accessory.choiceLabels.size() > 2))
                    error(issues, "scope.header-accessory.choice", accessoryPath,
                          "A compact header choice requires exactly two labels.");
                if (!accessory.promptId.empty() || !accessory.inspectorId.empty()
                    || !accessory.contextualActionId.empty()
                    || accessory.inlineToggle.has_value() || accessory.inlineChoice.has_value()
                    || !accessory.secondaryParameterId.empty())
                    error(issues, "scope.header-accessory.nested", accessoryPath,
                          "A signature-header accessory cannot launch or own subordinate controls.");
            }
        }
        else if (scope.scopeId != ScopeId::global)
        {
            error(issues, "scope.kind.invalid", path, "Only GLOBAL may use global scope kind.");
        }

        std::set<std::string> controlIds;
        for (const auto* control : controlsOf(scope))
        {
            if (control->controlId.empty() || !controlIds.insert(control->controlId).second)
                error(issues, "control.id.invalid", path, "Control IDs must be non-empty and unique per scope.");
            if (!control->parameterId.empty() && !parameterIds.count(control->parameterId)
                && control->domain == SimpleUIV2::StateDomain::musicalParameter)
                error(issues, "control.parameter.unknown", path + "." + control->controlId,
                      "Control references an undeclared musical parameter.");
            if (!control->parameterId.empty()) representedParameters.insert(control->parameterId);
            for (const auto& alternative : control->parameterAlternatives)
            {
                if (!parameterIds.count(alternative))
                    error(issues, "control.parameter-alternative", path + "." + control->controlId,
                          "Control references an undeclared alternative parameter: " + alternative);
                representedParameters.insert(alternative);
            }
            if (!control->secondaryParameterId.empty()) representedParameters.insert(control->secondaryParameterId);
            if (!control->promptId.empty()) launchedPrompts.insert(control->promptId);
            if (!control->inspectorId.empty()) launchedInspectors.insert(control->inspectorId);
            if (!control->contextualActionId.empty() && control->visibleAlternativeControlId.empty())
                error(issues, "control.action.hidden", path + "." + control->controlId,
                      "Contextual actions require a visible alternative route.");
            validateChoiceValueMap(*control, path + "." + control->controlId, issues);
        }
    }

    for (const auto& control : definition.auxiliaryControls)
    {
        const auto path = std::string("auxiliary.") + control.controlId;
        if (control.controlId.empty())
            error(issues, "control.id.invalid", "auxiliary", "Auxiliary control ID is required.");
        if (!control.promptId.empty()) launchedPrompts.insert(control.promptId);
        if (!control.inspectorId.empty()) launchedInspectors.insert(control.inspectorId);
        if (!control.parameterId.empty()) representedParameters.insert(control.parameterId);
        validateChoiceValueMap(control, path, issues);
    }

    struct RegisteredRoute
    {
        std::string path;
        std::vector<SimpleUIV2::Condition> visibleWhen;
    };
    std::unordered_map<std::string, std::vector<RegisteredRoute>> directRoutes;
    for (const auto& route : semanticRoutes(definition))
    {
        if (route.parameterId.empty()) continue;
        const auto routePath = std::string("scope.") + scopeName(route.scopeId) + "."
                               + presentationRoleName(route.role) + "." + route.controlId;
        auto& registered = directRoutes[route.parameterId];
        const auto conflict = std::find_if(registered.begin(), registered.end(),
            [&route](const auto& existing)
            {
                return !conditionsAreMutuallyExclusive(existing.visibleWhen, route.visibleWhen);
            });
        if (conflict != registered.end())
            error(issues, "parameter.route.duplicate", routePath,
                  "Parameter already has a simultaneously visible direct presentation route at "
                      + conflict->path + ".");
        registered.push_back({ routePath, route.visibleWhen });
    }

    for (const auto& parameter : definition.parameters)
    {
        using Access = SimpleUIV2::ParameterAccess;
        if (parameter.access == Access::direct
            && !representedParameters.count(parameter.parameterId))
        {
            const auto hidden = std::find(definition.hiddenCompatibilityInputs.begin(),
                                          definition.hiddenCompatibilityInputs.end(),
                                          parameter.parameterId);
            if (hidden == definition.hiddenCompatibilityInputs.end())
                error(issues, "parameter.unrepresented", parameter.parameterId,
                      "Direct state has no visible control or asset route.");
        }
        if ((parameter.domain == SimpleUIV2::StateDomain::musicalParameter
             || parameter.domain == SimpleUIV2::StateDomain::musicalState)
            && parameter.access == Access::notPresented)
            error(issues, "parameter.musical.hidden", parameter.parameterId,
                  "Musical state may not be classified as not presented.");

        if (parameter.access == Access::prompt)
        {
            const auto target = prompts.find(parameter.accessTargetId);
            if (parameter.accessTargetId.empty() || target == prompts.end())
            {
                error(issues, "parameter.prompt.missing", parameter.parameterId,
                      "Prompt-owned parameter has no valid target.");
            }
            else
            {
                const auto& prompt = *target->second;
                const bool boundById = std::find(prompt.parameterIds.begin(), prompt.parameterIds.end(),
                                                 parameter.parameterId) != prompt.parameterIds.end();
                const bool boundByControl = std::any_of(prompt.controls.begin(), prompt.controls.end(),
                    [&](const auto& control)
                    {
                        return controlBindsParameter(control, parameter.parameterId);
                    });
                if (!boundById && !boundByControl)
                    error(issues, "parameter.prompt.binding", parameter.parameterId,
                          "Parameter is absent from its declared prompt.");
            }
        }
        else if (parameter.access == Access::inspector)
        {
            const auto target = inspectors.find(parameter.accessTargetId);
            if (parameter.accessTargetId.empty() || target == inspectors.end())
            {
                error(issues, "parameter.inspector.missing", parameter.parameterId,
                      "Inspector-owned parameter has no valid target.");
            }
            else
            {
                bool bound = false;
                for (const auto& group : target->second->groups)
                    for (const auto& control : group.controls)
                        bound = bound || controlBindsParameter(control, parameter.parameterId);
                if (!bound)
                    error(issues, "parameter.inspector.binding", parameter.parameterId,
                          "Parameter is absent from its declared inspector.");
            }
        }
    }

    for (const auto& prompt : definition.prompts)
        if (!launchedPrompts.count(prompt.promptId))
            error(issues, "prompt.route.missing", prompt.promptId,
                  "Prompt has no visible launch route.");
    for (const auto& inspector : definition.inspectors)
        if (!launchedInspectors.count(inspector.inspectorId))
            error(issues, "inspector.route.missing", inspector.inspectorId,
                  "Inspector has no visible launch route.");
    for (const auto required : { ScopeId::loaderA, ScopeId::loaderB, ScopeId::loaderC, ScopeId::global })
        if (!scopeIds.count(required))
            error(issues, "scope.missing", scopeName(required), "Required scope missing.");

    if (definition.routing.topologyLabels.size() != 6)
        error(issues, "routing.topology.count", "routing", "Exactly six global topologies are required.");
    if (definition.routing.globalRouteParameterId.empty())
        error(issues, "routing.global.empty", "routing", "Global route parameter required.");
    if (definition.routing.localParameterIds.empty())
        error(issues, "routing.local.empty", "routing", "Local routing parameters required.");
    return issues;
}
}
