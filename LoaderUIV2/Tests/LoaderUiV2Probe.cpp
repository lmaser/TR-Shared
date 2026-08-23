#include "../Contract/LoaderPluginDefinition.h"
#include "../Runtime/LoaderUiRuntime.h"
#include "../Style/LoaderTokens.h"
#include "../../SimpleUIV2/Runtime/SurfaceGrid.h"

#include <algorithm>
#include <iostream>
#include <stdexcept>

namespace Loader = TR::LoaderUIV2;
namespace Simple = TR::SimpleUIV2;

namespace
{
void require(bool value, const std::string& message)
{
    if (!value) throw std::runtime_error(message);
}

Simple::SimpleControlSpec control(std::string id, std::string parameter)
{
    Simple::SimpleControlSpec item;
    item.controlId = std::move(id);
    item.parameterId = std::move(parameter);
    item.label = item.controlId;
    item.tooltip = item.label;
    return item;
}

Loader::LoaderPluginDefinition fixture()
{
    Loader::LoaderPluginDefinition definition;
    definition.product = { "loader-fixture", "LOADER", "1.0.0", "https://example.com" };
    definition.parameters = {
        { "enable_a" }, { "enable_b" }, { "enable_c" },
        { "mix_a" }, { "mix_b" }, { "mix_c" }, { "route" }, { "mix" },
        { "asset_a", Simple::StateDomain::musicalState },
        { "asset_b", Simple::StateDomain::musicalState },
        { "asset_c", Simple::StateDomain::musicalState },
    };
    definition.parameters[6].access = Simple::ParameterAccess::prompt;
    definition.parameters[6].accessTargetId = "global-route";
    Simple::SimplePromptSpec routePrompt;
    routePrompt.promptId = "global-route";
    routePrompt.title = "GLOBAL ROUTING";
    routePrompt.parameterIds = { "route" };
    definition.prompts.push_back(routePrompt);
    for (std::size_t index = 0; index < 4; ++index)
    {
        const auto scopeId = Loader::scopeAt(index);
        const bool global = scopeId == Loader::ScopeId::global;
        const std::string suffix(1, static_cast<char>('a' + static_cast<int>(index)));
        Loader::ScopeSpec scope;
        scope.scopeId = scopeId;
        scope.kind = global ? Loader::ScopeKind::global : Loader::ScopeKind::loader;
        scope.label = Loader::scopeName(scopeId);
        if (!global)
        {
            scope.enableParameterId = "enable_" + suffix;
            scope.macros = { control("mix-" + suffix, "mix_" + suffix) };
            scope.asset = { Loader::AssetKind::impulseResponse, "asset_" + suffix,
                            ".wav", "browse-" + suffix, "clear-" + suffix, true };
        }
        else
        {
            scope.macros = { control("global-mix", "mix") };
        }
        for (const auto task : { Simple::TaskId::core, Simple::TaskId::shape,
                                 Simple::TaskId::control, Simple::TaskId::io })
        {
            Simple::SimplePageSpec page;
            page.taskId = task;
            page.label = Simple::taskName(task);
            if (!global && task == Simple::TaskId::core)
            {
                Simple::SimpleGroupSpec group;
                group.groupId = "source-" + std::to_string(index);
                group.controls = {};
                page.groups.push_back(std::move(group));
            }
            if (global && task == Simple::TaskId::io)
            {
                auto launch = control("global-route-action", "");
                launch.role = Simple::ControlRole::action;
                launch.promptId = "global-route";
                page.fixedActions.push_back(std::move(launch));
            }
            scope.pages.push_back(std::move(page));
        }
        definition.scopes.push_back(std::move(scope));
    }
    definition.routing.globalRouteParameterId = "route";
    definition.routing.topologyLabels = {
        "A>B>C", "A|B|C", "A>B|C", "A|B>C", "(A|B)>C", "A>(B|C)"
    };
    definition.routing.localParameterIds = { "mode_in", "mode_out", "sum_bus", "filter_pos" };
    return definition;
}
}

int main()
{
    try
    {
        static_assert(Loader::TR_LOADER_UI_V2_API_VERSION == 0x00020407u);
        const auto& tokens = Loader::defaultLoaderTokens();
        const auto loaderGrid = Simple::loaderSurfaceGrid();
        require(loaderGrid.horizontalInset == tokens.layout.pagePadding
                    && loaderGrid.conditionalSlotPolicy == Simple::SlotPolicy::semantic,
                "Loader surface-grid profile drifted");
        const auto loaderFrame = Simple::surfaceContentFrame({ 0, 0, 480, 42 }, loaderGrid);
        const auto loaderCells = Simple::calculateSurfaceCells(loaderFrame, 4, loaderGrid.cellGap);
        require(loaderCells.size() == 4
                    && Simple::cellsConsumeFrameExactly(loaderCells, loaderFrame,
                                                        loaderGrid.cellGap),
                "Loader semantic cells do not consume the shared frame exactly");
        require(tokens.layout.canonicalWidth == 480 && tokens.layout.canonicalHeight == 560,
                "Canonical shell changed");
        require(tokens.type.functional >= 12.0f && tokens.type.auxiliary >= 10.0f,
                "Typography below loader contract");
        require(tokens.layout.signatureHeight == 140,
                "Loader signature token changed");
        require(tokens.layout.globalConsoleInset == 20,
                "GLOBAL console no longer has symmetric 20 px margins");

        const auto layout = Loader::computeLoaderLayout(480, 560);
        require(layout.canvas.contains(layout.header)
                    && layout.canvas.contains(layout.taskTabs)
                    && layout.canvas.contains(layout.globalDock)
                    && layout.canvas.contains(layout.signature)
                    && layout.canvas.contains(layout.macroDeck)
                    && layout.canvas.contains(layout.content),
                "Loader shell escaped the canvas");
        require(layout.scopeNavigator.width == 0 && layout.scopeNavigator.height == 0
                    && std::all_of(layout.scopeSegments.begin(), layout.scopeSegments.end(),
                                   [](const auto& segment)
                                   {
                                       return segment.width == 0 && segment.height == 0;
                                   }),
                "Legacy scope-spine geometry still reserves product space");
        require(layout.globalDock.height == tokens.layout.globalDockHeight
                    && layout.globalDock.width == 440
                    && layout.globalDock.y == 508,
                "GLOBAL is not a fixed full-width footer dock");
        require(layout.content.y + layout.content.height
                    <= layout.globalDock.y - tokens.layout.globalDockGap,
                "GLOBAL dock overlaps scrollable content");
        require(layout.signature.x == 20 && layout.signature.y == 110
                    && layout.signature.width == 440 && layout.signature.height == 140,
                "Signature does not consume the complete bilateral guide");
        require(layout.macroDeck.x == 20 && layout.macroDeck.width == 440
                    && layout.macroDeck.y == 264
                    && layout.content.x == 20 && layout.content.width == 440
                    && layout.content.y == 370,
                "Loader functional surfaces do not share the 20/20 px guide");

        auto definition = fixture();
        require(!Loader::hasValidationErrors(Loader::validateDefinition(definition)),
                "Valid loader definition rejected");
        auto headerToggle = control("raw-a", "raw_a");
        headerToggle.role = Simple::ControlRole::toggle;
        definition.parameters.push_back({ "raw_a" });
        definition.scopes.front().headerAccessories.push_back(headerToggle);
        require(!Loader::hasValidationErrors(Loader::validateDefinition(definition)),
                "Valid scope-header accessory rejected");
        const auto routes = Loader::semanticRoutes(definition);
        require(std::any_of(routes.begin(), routes.end(), [](const auto& route)
                {
                    return route.role == Loader::PresentationRole::scopeHeader
                           && route.parameterId == "raw_a";
                }), "Header accessory is absent from the semantic route manifest");

        definition.scopes.front().pages.front().groups.front().controls.push_back(headerToggle);
        require(Loader::hasValidationErrors(Loader::validateDefinition(definition)),
                "Duplicate direct parameter route accepted");

        definition = fixture();
        auto invalidHeader = control("invalid-header", "mix_a");
        invalidHeader.role = Simple::ControlRole::knob;
        definition.scopes.front().headerAccessories.push_back(invalidHeader);
        require(Loader::hasValidationErrors(Loader::validateDefinition(definition)),
                "Continuous header accessory accepted");

        definition = fixture();
        definition.scopes.pop_back();
        require(Loader::hasValidationErrors(Loader::validateDefinition(definition)),
                "Missing GLOBAL scope accepted");

        definition = fixture();
        definition.routing.topologyLabels.pop_back();
        require(Loader::hasValidationErrors(Loader::validateDefinition(definition)),
                "Five routing topologies accepted");

        definition = fixture();
        definition.scopes.front().pages.pop_back();
        require(Loader::hasValidationErrors(Loader::validateDefinition(definition)),
                "Incomplete task surface accepted");

        definition = fixture();
        definition.parameters.push_back({ "orphan" });
        require(Loader::hasValidationErrors(Loader::validateDefinition(definition)),
                "Unrepresented direct parameter accepted");

        definition = fixture();
        definition.parameters.push_back({ "backend-state", Simple::StateDomain::musicalState,
                                          Simple::ParameterAccess::backendOnly });
        require(Loader::hasValidationErrors(Loader::validateDefinition(definition)),
                "Unjustified backend-only state accepted");
        definition.parameters.back().backendJustification =
            "Fixture backend consumes this state outside the visible surface";
        require(!Loader::hasValidationErrors(Loader::validateDefinition(definition)),
                "Justified backend-only state rejected");

        definition = fixture();
        definition.scopes.back().pages.back().fixedActions.clear();
        require(Loader::hasValidationErrors(Loader::validateDefinition(definition)),
                "Prompt without a visible launch route accepted");

        std::cout << "LoaderUIV2 probe passed: MAIN/I-O shell, circular loader selector, GLOBAL console, signature, definition and routing.\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "LoaderUIV2 probe failed: " << error.what() << '\n';
        return 1;
    }
}
