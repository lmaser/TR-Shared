#pragma once

#include "../../SimpleUIV2/Contract/SimplePluginDefinition.h"

#include <string>
#include <vector>

namespace TR::LoaderUIV2
{
constexpr std::uint32_t TR_LOADER_UI_V2_API_VERSION = 0x00020407u;
inline constexpr std::string_view TR_LOADER_UI_V2_REVISION = "loader-ui-v2-semantic-routes-20260804";

enum class ScopeId { loaderA, loaderB, loaderC, global };
enum class ScopeKind { loader, global };
enum class AssetKind { none, impulseResponse, namModel };
enum class ScopeState { ready, bypassed, empty, unavailable, error };
enum class SignatureKind { none, impulseKernel, dynamicTransfer, routingTopology };
enum class PresentationRole
{
    macro,
    row,
    inlineAccessory,
    scopeHeader,
    fixedTask,
    inspectorLauncher,
    globalConsole
};

struct AssetSpec
{
    AssetKind kind = AssetKind::none;
    std::string stateId;
    std::string acceptedExtension;
    std::string browseActionId;
    std::string clearActionId;
    bool requiredWhenSelected = false;
};

struct ModelSpec
{
    std::string modelId;
    std::string label;
    std::vector<SimpleUIV2::Condition> activeWhen;
    std::vector<std::string> supportedControlIds;
    std::vector<std::string> macroControlIds;
};

struct ScopeSpec
{
    ScopeId scopeId = ScopeId::loaderA;
    ScopeKind kind = ScopeKind::loader;
    std::string label;
    std::string enableParameterId;
    std::string typeParameterId;
    AssetSpec asset;
    std::vector<SimpleUIV2::SimpleControlSpec> macros;
    // At most one compact scope-level state may accompany ENABLE in a loader
    // signature heading. Runtime rendering is introduced separately from this
    // declarative contract so product definitions never need host hard-coding.
    std::vector<SimpleUIV2::SimpleControlSpec> headerAccessories;
    std::vector<SimpleUIV2::SimplePageSpec> pages;
    std::vector<ModelSpec> models;
    SignatureKind signatureKind = SignatureKind::none;
};

struct RoutingSpec
{
    std::string globalRouteParameterId;
    std::vector<std::string> topologyLabels;
    std::vector<std::string> localParameterIds;
    std::string globalInspectorId;
    std::string localInspectorId;
};

struct LoaderCapabilities
{
    bool hasExternalAssets = false;
    bool hasModelSubstitution = false;
    bool hasExport = false;
    bool hasSidechain = false;
    bool hasDryAlign = false;
    bool hasSafeClip = false;
    bool hasMusicalStateOutsideParameters = false;
};

struct LoaderPluginDefinition
{
    SimpleUIV2::ProductSpec product;
    LoaderCapabilities capabilities;
    std::vector<SimpleUIV2::ParameterSpec> parameters;
    std::vector<ScopeSpec> scopes;
    std::vector<SimpleUIV2::SimplePromptSpec> prompts;
    std::vector<SimpleUIV2::SimpleInspectorSpec> inspectors;
    // Controls owned by the shared auxiliary workspace (for example the
    // contextual loader sidechain launcher). They are semantic routes, not
    // duplicated controls rendered on a loader page.
    std::vector<SimpleUIV2::SimpleControlSpec> auxiliaryControls;
    SimpleUIV2::PresetSpec preset;
    RoutingSpec routing;
    std::vector<std::string> hiddenCompatibilityInputs;
};

struct ValidationIssue
{
    SimpleUIV2::IssueSeverity severity = SimpleUIV2::IssueSeverity::error;
    std::string code;
    std::string path;
    std::string message;
};

struct SemanticRoute
{
    ScopeId scopeId = ScopeId::loaderA;
    PresentationRole role = PresentationRole::row;
    std::string controlId;
    std::string parameterId;
    std::vector<SimpleUIV2::Condition> visibleWhen;
};

std::vector<ValidationIssue> validateDefinition(const LoaderPluginDefinition& definition);
std::vector<SemanticRoute> semanticRoutes(const LoaderPluginDefinition& definition);
bool hasValidationErrors(const std::vector<ValidationIssue>& issues) noexcept;
const char* scopeName(ScopeId scope) noexcept;
const char* presentationRoleName(PresentationRole role) noexcept;
}
