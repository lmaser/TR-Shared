#!/usr/bin/env python3
"""Static gate for the LoaderUIV2 contract and generated baseline."""

from __future__ import annotations

import json
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parents[3]
FAMILY = ROOT / "TR-Shared" / "LoaderUIV2"


def require(text: str, fragments: tuple[str, ...], label: str) -> None:
    for fragment in fragments:
        assert fragment in text, f"{label}: missing {fragment}"


def main() -> None:
    subprocess.run([sys.executable,
                    str(FAMILY / "Tools" / "generate_loader_parameter_manifest.py"),
                    "--check"], cwd=ROOT, check=True)
    definition = (FAMILY / "Contract" / "LoaderPluginDefinition.h").read_text(encoding="utf-8")
    contract = (FAMILY / "Contract" / "LOADER_UI_V2_CONTRACT.md").read_text(encoding="utf-8")
    require(definition, (
        "TR_LOADER_UI_V2_API_VERSION", "LoaderPluginDefinition", "ScopeSpec",
        "ModelSpec", "AssetSpec", "RoutingSpec", "validateDefinition",
    ), "definition")
    require(contract, (
        "480 x 560", "A/B/C/GLOBAL", "Switching loader preserves MAIN or I/O",
        "FILTER OPTIONS", "colour alone", "Right-click", "CAB Export and MIX/SEND",
        "final prepared convolution kernel", "exact 20 px bilateral guide", "140 px", "SAT `SAFE CLIP`",
        "231 classified", "GLOBAL dock is 44 px high", "20 logical pixels",
        "There are no GLOBAL sub-tabs",
    ), "contract")

    manifest_path = FAMILY / "Baseline" / "loader_parameter_manifest.json"
    data = json.loads(manifest_path.read_text(encoding="utf-8"))
    plugins = {item["plugin"]: item for item in data["plugins"]}
    assert set(plugins) == {"CAB-TR", "SAT-TR"}
    assert plugins["CAB-TR"]["counts"] == {
        "apvtsTotal": 176, "musicalApvts": 176, "uiLegacy": 0,
        "loaderMusicalPerScope": 51, "globalMusical": 23,
    }
    assert plugins["SAT-TR"]["counts"] == {
        "apvtsTotal": 210, "musicalApvts": 210, "uiLegacy": 0,
        "loaderMusicalPerScope": 62, "globalMusical": 24,
    }
    for item in plugins.values():
        assert item["symmetry"]["valid"]
        ids = [parameter["id"] for parameter in item["parameters"]]
        assert len(ids) == len(set(ids)) == item["counts"]["apvtsTotal"]
        assert item["state"]["musical"]
        assert not item["state"]["uiInstance"]

    runtime = (FAMILY / "Runtime" / "LoaderUiRuntime.cpp").read_text(encoding="utf-8")
    validator = (FAMILY / "TRLoaderUIV2.cpp").read_text(encoding="utf-8")
    host = (FAMILY / "Runtime" / "LoaderEditorHost.cpp").read_text(encoding="utf-8")
    require(runtime, ("computeLoaderLayout", "scopeNavigator = {}", "signature", "globalDock"), "runtime")
    require(validator, ("control->parameterAlternatives", "control.parameter-alternative",
                        "parameter.backend-justification"),
            "contextual macro validation")
    runtime_header = (FAMILY / "Runtime" / "LoaderUiRuntime.h").read_text(encoding="utf-8")
    require(runtime_header, ("loaderSignatureMaxPoints = 192", "primaryTraceSize"),
            "bounded signature snapshot")
    require(host, (
        "LoaderSignatureView", "signatureSnapshot", "SignatureKind::impulseKernel",
        "SignatureKind::routingTopology", "PathStrokeType(1.7f)", "globalScopeDock",
        'modeLabels { "MAIN", "I/O" }', "globalConsoleGroups",
        "SimpleDetailPanelLayout::editorInset", 'setComponentID("loader-header-enable")',
        "ScopeState::bypassed", "setMacroDiameter", "setMouseClickGrabsKeyboardFocus(false)",
        'HeaderToggleButton enableButton { "Loader enable", "ENABLE" }',
        'setComponentID("loader-scope-previous")',
        'setComponentID("loader-scope-next")',
        "moveLoaderScope", "(current + (delta < 0 ? -1 : 1) + loaderCount) % loaderCount",
    ), "signature host")
    assert 'addAndMakeVisible(scopeNavigator)' not in host, \
        "host: legacy A/B/C rail was reintroduced"
    assert "for (int index = 0; index < 4; ++index)" not in host, \
        "host: four visual task tabs were reintroduced"

    cab_acceptance = (FAMILY / "Contract" / "CAB_IR_SIGNATURE_ACCEPTANCE.md").read_text(encoding="utf-8")
    require(cab_acceptance, (
        "IRLoaderState::impulseResponse", "-80 dB", "minimum and maximum", "audio thread",
        "480 x 560", "GLOBAL", "ALIGN + DI", "without a file is EMPTY",
    ), "CAB signature acceptance")

    cab_processor = (ROOT / "CAB-TR" / "Source" / "PluginProcessor.cpp").read_text(encoding="utf-8")
    cab_backend = (ROOT / "CAB-TR" / "Source" / "UIV2" / "CabBackendBindings.cpp").read_text(encoding="utf-8")
    require(cab_processor, (
        "publishIrPreview", "state.impulseResponse", "peak * 0.0001f",
        "kIrPreviewColumns", "irPreviewLock",
    ), "CAB preview publisher")
    require(cab_backend, (
        "signatureSnapshot", "getIrPreview", "SignatureKind::impulseKernel",
        "SignatureKind::routingTopology", "irMode && path.isEmpty()",
        "formatControlValue", "parseControlValue", ' + " dB"', ' + "%"',
    ), "CAB signature backend")

    cab_definition = (ROOT / "CAB-TR" / "Source" / "UIV2" / "CabUiDefinition.cpp").read_text(encoding="utf-8")
    require(cab_definition, (
        '"ALIGN + DI"', '"trigger-align"', 'alignAction.parameterId = "align"',
        "page(S::TaskId::control, {}, { alignAction, dryAlign })",
        'control("limit-quality", "lim_quality", "LIMIT QUALITY"',
        'limitQuality.choiceLabels = { "FAST", "CLEAN", "TRUE PEAK" }',
        '{ mixMode, dry, limitMode, limitQuality, threshold }',
    ), "CAB fixed alignment controls")
    assert 'control("enabled-"' not in cab_definition, \
        "CAB declarative surface: ENABLE is duplicated outside the signature heading"

    sat_acceptance = (FAMILY / "Contract" / "SAT_UI_V2_PARITY_ACCEPTANCE.md").read_text(encoding="utf-8")
    require(sat_acceptance, (
        "480 x 560", "DRIVE / CHARACTER / TYPE / MIX", "NAM load/clear",
        "sidechain", "SAFE CLIP", "210", "231", "9", "drag/drop",
        "Semantic values and editing", "Hz/kHz", "numeric round-trip editing",
    ), "SAT parity acceptance")

    sat_definition = (ROOT / "SAT-TR" / "Source" / "UIV2" / "SatUiDefinition.cpp").read_text(encoding="utf-8")
    require(sat_definition, (
        'AssetKind::namModel', 'SignatureKind::dynamicTransfer', '"LOAD NAM"',
        'hiddenCompatibilityInputs', '"EXPANDER"', '"SAFE CLIP"', '"ALIGN + DI"',
        'alignAction.parameterId = "align"', '"uiSafeClipMode"',
        '"uiDryAlignAnchorA"', 'S::ParameterAccess::backendOnly',
        '"Processor-owned per-loader alignment anchor consumed by SAT dry alignment"',
        'control("limit-quality", "lim_quality", "LIMIT QUALITY"',
        'limitQuality.choiceLabels = { "FAST", "CLEAN", "TRUE PEAK" }',
        '{ mixMode, dry, limitMode, limitQuality, threshold, safeClip }',
    ), "SAT declarative surface")
    assert 'control("resonance-"' not in sat_definition, \
        "SAT declarative surface: dead RESONANCE control is visible"
    assert 'control("enabled-"' not in sat_definition, \
        "SAT declarative surface: ENABLE is duplicated outside the signature heading"

    sat_backend = (ROOT / "SAT-TR" / "Source" / "UIV2" / "SatBackendBindings.cpp").read_text(encoding="utf-8")
    require(sat_backend, (
        "formatControlValue", "parseControlValue", ' + " dB"', ' + "%"',
        ' + " kHz"', ' + " ms"', ' + " dB/oct"', "updateTransferCache",
        "SatEngine::processBlock", "warmupCycles", "visualGain",
    ), "SAT semantic values")

    sat_signature = (FAMILY / "Contract" / "SAT_TRANSFER_SIGNATURE_ACCEPTANCE.md").read_text(encoding="utf-8")
    require(sat_signature, (
        "140 px", "no second diagonal reference", "2.4 px", "SatEngine::processBlock",
        "audio thread", "6x", "NAM is an external black box", "192",
        "one single-valued transfer curve", "Hysteresis loops are not shown",
    ), "SAT transfer acceptance")

    require(host, (
        "SignatureKind::dynamicTransfer", "paintDynamicTransfer",
        "PathStrokeType(2.4f",
    ), "SAT transfer renderer")

    sat_probe = (ROOT / "SAT-TR" / "Tools" / "SatUiV2DefinitionProbe.cpp").read_text(encoding="utf-8")
    require(sat_probe, (
        "definition.parameters.size() == 231",
        "definition.preset.parameterWhitelist.size() == 210",
        "definition.preset.musicalStateWhitelist.size() == 9",
        'item.parameterId == "uiSafeClipMode"',
    ), "SAT definition probe")

    print("LoaderUIV2 contract audit passed (CAB 176, SAT 210, A/B/C symmetric).")


if __name__ == "__main__":
    main()
