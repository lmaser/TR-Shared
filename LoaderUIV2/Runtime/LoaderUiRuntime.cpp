#include "LoaderUiRuntime.h"

#include <algorithm>

namespace TR::LoaderUIV2
{
const LoaderTokens& defaultLoaderTokens() noexcept
{
    static const LoaderTokens tokens = []
    {
        LoaderTokens value;
        value.type = SimpleUIV2::defaultTokens().type;
        value.interaction = SimpleUIV2::defaultTokens().interaction;
        return value;
    }();
    return tokens;
}

std::size_t scopeIndex(ScopeId scope) noexcept
{
    switch (scope)
    {
        case ScopeId::loaderA: return 0;
        case ScopeId::loaderB: return 1;
        case ScopeId::loaderC: return 2;
        case ScopeId::global: return 3;
    }
    return 0;
}

ScopeId scopeAt(std::size_t index) noexcept
{
    constexpr ScopeId scopes[] { ScopeId::loaderA, ScopeId::loaderB,
                                 ScopeId::loaderC, ScopeId::global };
    return scopes[std::min(index, std::size(scopes) - 1)];
}

const char* scopeName(ScopeId scope) noexcept
{
    switch (scope)
    {
        case ScopeId::loaderA: return "A";
        case ScopeId::loaderB: return "B";
        case ScopeId::loaderC: return "C";
        case ScopeId::global: return "GLOBAL";
    }
    return "";
}

const char* scopeStateName(ScopeState state) noexcept
{
    switch (state)
    {
        case ScopeState::ready: return "READY";
        case ScopeState::bypassed: return "BYPASSED";
        case ScopeState::empty: return "EMPTY";
        case ScopeState::unavailable: return "UNAVAILABLE";
        case ScopeState::error: return "ERROR";
    }
    return "";
}

std::vector<SimpleUIV2::SimpleControlSpec> makeFilterStageControls(
    const std::string& controlIdPrefix,
    const FilterStageParameterIds& parameters,
    const std::string& visibleLabelPrefix)
{
    return SimpleUIV2::makeCanonicalFilterStageControls(controlIdPrefix,
        { parameters.hpOn, parameters.hpFrequency, parameters.hpSlope,
          parameters.lpOn, parameters.lpFrequency, parameters.lpSlope, parameters.tilt },
        visibleLabelPrefix);
}

SimpleUIV2::SimpleControlSpec makePrePostPositionControl(
    std::string controlId, std::string parameterId)
{
    SimpleUIV2::SimpleControlSpec control;
    control.controlId = std::move(controlId);
    control.parameterId = std::move(parameterId);
    control.label = "POSITION";
    control.tooltip = "Process before or after the loader core";
    control.role = SimpleUIV2::ControlRole::choice;
    control.choiceLabels = { "PRE", "POST" };
    control.choiceValues = { 0.0, 1.0 };
    return control;
}

LoaderLayoutPlan computeLoaderLayout(int width, int height, const LoaderTokens& tokens)
{
    LoaderLayoutPlan plan;
    plan.canvas = { 0, 0, width, height };
    plan.header = { 0, 0, width, tokens.layout.headerHeight };
    plan.taskTabs = { tokens.layout.pagePadding, tokens.layout.taskTabsY,
                      width - tokens.layout.pagePadding * 2, tokens.layout.taskTabsHeight };
    plan.globalDock = { tokens.layout.pagePadding,
                        height - tokens.layout.globalDockBottomMargin
                            - tokens.layout.globalDockHeight,
                        width - tokens.layout.pagePadding * 2,
                        tokens.layout.globalDockHeight };
    // Loader selection lives in the signature header. Keep the legacy plan fields
    // empty so older geometry consumers compile without reserving a hidden spine.
    plan.scopeNavigator = {};
    const int functionalX = tokens.layout.pagePadding;
    const int functionalWidth = width - functionalX - tokens.layout.pagePadding;
    plan.signature = { functionalX, tokens.layout.scopeY,
                       functionalWidth, tokens.layout.signatureHeight };
    plan.macroDeck = { functionalX, tokens.layout.macroY, functionalWidth,
                       tokens.layout.rowsY - tokens.layout.macroY };
    plan.content = { functionalX, tokens.layout.rowsY,
                     functionalWidth,
                     std::max(0, plan.globalDock.y - tokens.layout.globalDockGap
                                     - tokens.layout.rowsY) };

    plan.scopeSegments = {};
    return plan;
}
}
