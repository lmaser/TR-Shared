#pragma once

#include "../UI/TRSimpleModulationWorkspace.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <set>

namespace TR::Modulation::Tests
{
struct MotionRecipeBackendAudit
{
    bool optionPublished = false;
    bool installed = false;
    bool macroTransferred = false;
    bool nativeCleared = false;
    bool unrelatedPreserved = false;
    bool expectedTopology = false;
    bool reinstallStable = false;

    bool passed() const noexcept
    {
        return optionPublished && installed && macroTransferred && nativeCleared && unrelatedPreserved
            && expectedTopology && reinstallStable;
    }
};

inline MotionRecipeBackendAudit auditMotionRecipeBackend(
    UI::ModulationUiBackend& backend,
    juce::AudioProcessorValueTreeState& parameters,
    const juce::String& nativeParameterId,
    const juce::String& recipeId,
    int macroOneBased,
    int expectedRecipeRoutes,
    int expectedOptionCount)
{
    MotionRecipeBackendAudit result;
    const auto options = backend.modulationRecipeOptions();
    result.optionPublished = static_cast<int>(options.size()) == expectedOptionCount
        && std::any_of(options.begin(), options.end(), [&](const UI::MotionRecipeOption& option)
        {
            return option.id == recipeId && option.available;
        });

    auto initial = makeDefaultState();
    Route unrelated;
    unrelated.source = SourceId::macro(macroCount);
    unrelated.destinationId = "audit:unrelated";
    unrelated.amount = 0.137f;
    unrelated.curve = makeLinearCurve();
    unrelated.auxCurve = makeLinearCurve();
    if (!appendRoute(initial, unrelated) || !backend.setModulationState(initial)) return result;
    const auto unrelatedId = backend.modulationState().routes.front().id;

    auto* native = parameters.getParameter(nativeParameterId);
    if (native == nullptr) return result;
    native->setValueNotifyingHost(0.73f);
    result.installed = backend.installModulationRecipe(recipeId, macroOneBased);
    if (!result.installed) return result;

    const auto first = backend.modulationState();
    const auto* macroRaw = parameters.getRawParameterValue(
        Integration::macroParameterId(macroOneBased - 1));
    result.macroTransferred = macroRaw != nullptr
        && std::abs(macroRaw->load(std::memory_order_relaxed) - 0.73f) <= 1.0e-7f;
    const auto* raw = parameters.getRawParameterValue(nativeParameterId);
    result.nativeCleared = raw != nullptr
        && std::abs(raw->load(std::memory_order_relaxed)) <= 1.0e-7f;
    result.unrelatedPreserved = std::any_of(first.routes.begin(), first.routes.end(),
        [&](const Route& route)
        {
            return route.id == unrelatedId && route.destinationId == "audit:unrelated"
                && std::abs(route.amount - 0.137f) <= 1.0e-7f;
        });
    std::set<juce::String> recipeDestinations;
    for (const auto& route : first.routes)
        if (route.destinationId != "audit:unrelated")
            recipeDestinations.insert(route.destinationId);
    result.expectedTopology = static_cast<int>(first.routes.size()) == expectedRecipeRoutes + 1
        && static_cast<int>(recipeDestinations.size()) == expectedRecipeRoutes
        && first.macros[static_cast<std::size_t>(macroOneBased - 1)].name.isNotEmpty();

    if (!backend.installModulationRecipe(recipeId, macroOneBased)) return result;
    const auto second = backend.modulationState();
    std::set<juce::String> secondDestinations;
    for (const auto& route : second.routes)
        if (route.destinationId != "audit:unrelated")
            secondDestinations.insert(route.destinationId);
    result.reinstallStable = second.routes.size() == first.routes.size()
        && secondDestinations == recipeDestinations
        && std::count_if(second.routes.begin(), second.routes.end(),
            [&](const Route& route) { return route.destinationId == "audit:unrelated"; }) == 1;
    return result;
}
}
