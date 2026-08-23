#pragma once

#include "../Contract/LoaderPluginDefinition.h"
#include "../Style/LoaderTokens.h"
#include "../../SimpleUIV2/Runtime/SimpleUiRuntime.h"

#include <array>
#include <string>
#include <vector>

namespace TR::LoaderUIV2
{
struct ScopeStatus
{
    ScopeId scope = ScopeId::loaderA;
    ScopeState state = ScopeState::empty;
    std::string primary;
    std::string secondary;
};

struct LoaderUiInstanceState
{
    SimpleUIV2::TaskId selectedTask = SimpleUIV2::TaskId::core;
    ScopeId selectedScope = ScopeId::loaderA;
    SimpleUIV2::UiSurface surface = SimpleUIV2::UiSurface::main;
};

struct SignaturePoint
{
    float x = 0.0f;
    float y = 0.0f;
};

inline constexpr std::size_t loaderSignatureMaxPoints = 192;

struct LoaderSignatureSnapshot
{
    SignatureKind kind = SignatureKind::none;
    ScopeId scope = ScopeId::loaderA;
    ScopeState state = ScopeState::empty;
    std::string primary;
    std::string secondary;
    std::array<SignaturePoint, loaderSignatureMaxPoints> primaryTrace {};
    std::array<SignaturePoint, loaderSignatureMaxPoints> secondaryTrace {};
    std::array<SignaturePoint, loaderSignatureMaxPoints> referenceTraceA {};
    std::array<SignaturePoint, loaderSignatureMaxPoints> referenceTraceB {};
    std::size_t primaryTraceSize = 0;
    std::size_t secondaryTraceSize = 0;
    std::size_t referenceTraceASize = 0;
    std::size_t referenceTraceBSize = 0;
    std::array<bool, 3> loaderActive {};
    int topologyIndex = 0;
    float activity = 0.0f;
    std::uint64_t revision = 0;
};

struct LoaderLayoutPlan
{
    SimpleUIV2::Bounds canvas;
    SimpleUIV2::Bounds header;
    SimpleUIV2::Bounds taskTabs;
    SimpleUIV2::Bounds scopeNavigator;
    SimpleUIV2::Bounds globalDock;
    SimpleUIV2::Bounds signature;
    SimpleUIV2::Bounds macroDeck;
    SimpleUIV2::Bounds content;
    std::array<SimpleUIV2::Bounds, 3> scopeSegments;
};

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

LoaderLayoutPlan computeLoaderLayout(int width,
                                     int height,
                                     const LoaderTokens& tokens = defaultLoaderTokens());
std::size_t scopeIndex(ScopeId scope) noexcept;
ScopeId scopeAt(std::size_t index) noexcept;
const char* scopeName(ScopeId scope) noexcept;
const char* scopeStateName(ScopeState state) noexcept;
std::vector<SimpleUIV2::SimpleControlSpec> makeFilterStageControls(
    const std::string& controlIdPrefix,
    const FilterStageParameterIds& parameters,
    const std::string& visibleLabelPrefix = {});
SimpleUIV2::SimpleControlSpec makePrePostPositionControl(
    std::string controlId, std::string parameterId);
}
