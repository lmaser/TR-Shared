#!/usr/bin/env python3
"""Generate deterministic parameter/state baselines for TR loader plugins."""

from __future__ import annotations

import argparse

import json
import re
import subprocess
from dataclasses import dataclass
from pathlib import Path


ROOT = Path(__file__).resolve().parents[3]
OUTPUT = ROOT / "TR-Shared" / "LoaderUIV2" / "Baseline"


@dataclass(frozen=True)
class PluginSpec:
    name: str
    expected_total: int
    expected_ui: int
    musical_state: tuple[str, ...]
    ui_instance_state: tuple[str, ...]
    migration_state: tuple[str, ...] = ()


PLUGINS = (
    PluginSpec(
        "CAB-TR", 176, 0,
        ("irPathA", "irPathB", "irPathC", "variationInstanceSeed", "uiDryAlignMode"),
        (),
    ),
    PluginSpec(
        "SAT-TR", 210, 0,
        ("namPathA", "namPathB", "namPathC", "uiDryAlignMode",
         "uiDryAlignAnchorA", "uiDryAlignAnchorB", "uiDryAlignAnchorC", "uiSafeClipMode"),
        (),
        ("uiTruePeakMode",),
    ),
)

# Loader processors append the shared modulation macro parameters through
# TRParameterModulationBridge rather than spelling eight layout.add calls in
# each processor. Keep the manifest parser aware of that shared contract.
MODULATION_MACRO_COUNT = 8


def read(path: Path) -> str:
    return path.read_text(encoding="utf-8", errors="replace")


def git_value(repo: Path, args: list[str]) -> str:
    try:
        return subprocess.run(
            ["git", "-C", str(repo), *args], check=True, capture_output=True,
            text=True, timeout=10,
        ).stdout.strip()
    except (OSError, subprocess.SubprocessError):
        return "unknown"


def statements(text: str, marker: str) -> list[str]:
    result: list[str] = []
    offset = 0
    while True:
        start = text.find(marker, offset)
        if start < 0:
            return result
        depth = 0
        quote = ""
        escaped = False
        seen = False
        for index in range(start, len(text)):
            char = text[index]
            if quote:
                if escaped:
                    escaped = False
                elif char == "\\":
                    escaped = True
                elif char == quote:
                    quote = ""
                continue
            if char in ('"', "'"):
                quote = char
            elif char == "(":
                depth += 1
                seen = True
            elif char == ")":
                depth -= 1
            elif char == ";" and seen and depth == 0:
                result.append(text[start:index + 1])
                offset = index + 1
                break
        else:
            raise RuntimeError(f"Unterminated statement after {marker}")


def group_hint(param_id: str) -> str:
    base = re.sub(r"_[abc]$", "", param_id)
    if base.startswith("ui_"):
        return "ui_legacy"
    if base.startswith(("hp_", "lp_", "filter_")) or base in {
        "in", "out", "input", "output", "tilt", "pan", "mode_in",
        "mode_out", "sum_bus", "route", "mix_mode", "dry_level", "wet_level",
        "lim_threshold", "lim_mode", "inv_pol", "inv_str",
    }:
        return "io"
    if base.startswith(("env", "exp", "chaos", "sidechain")) or base in {"align", "inv"}:
        return "control"
    if base in {
        "start", "end", "size", "offset", "fred", "pos", "variation", "reso",
        "norm", "rvs", "series", "detail", "instability", "sat_mod", "sat_bias",
        "sat_raw", "match", "trim",
    }:
        return "shape"
    return "core"


def parse(spec: PluginSpec) -> dict:
    repo = ROOT / spec.name
    header_path = repo / "Source" / "PluginProcessor.h"
    source_path = repo / "Source" / "PluginProcessor.cpp"
    header = read(header_path)
    source = read(source_path)
    id_map = dict(re.findall(
        r"static\s+constexpr\s+const\s+char\s*\*\s*(kParam\w+)\s*=\s*\"([^\"]+)\"",
        header,
    ))

    parameters: list[dict] = []
    seen_symbols: set[str] = set()
    dynamic_waveshape = False
    for order, statement in enumerate(statements(source, "layout.add")):
        # Shared modulation macros are appended through a temporary vector;
        # their concrete entries are added below from the shared contract.
        if re.search(r"std::move\s*\(\s*parameter\s*\)", statement):
            continue
        # SAT appends the WaveShape controls in an A/B/C loop after every
        # historical APVTS parameter. Expand that explicit contract below so
        # the manifest preserves the real host order instead of guessing from
        # the two loop-body statements.
        if re.search(r'"waveshape_(?:morph|bias)_"\s*\+\s*lower', statement):
            dynamic_waveshape = True
            continue
        type_match = re.search(r"make_unique<juce::(AudioParameter\w+)>", statement)
        symbol_match = re.search(r"\b(kParam\w+)\b", statement)
        if not type_match or not symbol_match:
            raise RuntimeError(f"{spec.name}: cannot parse layout statement #{order}")
        symbol = symbol_match.group(1)
        if symbol not in id_map:
            raise RuntimeError(f"{spec.name}: undeclared stable ID symbol {symbol}")
        if symbol in seen_symbols:
            raise RuntimeError(f"{spec.name}: duplicate parameter symbol {symbol}")
        seen_symbols.add(symbol)
        param_id = id_map[symbol]
        scope_match = re.search(r"_([abc])$", param_id)
        scope = scope_match.group(1).upper() if scope_match else "GLOBAL"
        classification = "ui_legacy" if param_id.startswith("ui_") else "musical_apvts"
        parameters.append({
            "order": order,
            "symbol": symbol,
            "id": param_id,
            "type": type_match.group(1).removeprefix("AudioParameter"),
            "classification": classification,
            "scope": scope,
            "groupHint": group_hint(param_id),
        })

    if "appendMacroParameters" in source:
        first_macro_order = len(parameters)
        for index in range(MODULATION_MACRO_COUNT):
            macro_id = f"mod_macro_{index + 1}"
            parameters.append({
                "order": first_macro_order + index,
                "symbol": macro_id,
                "id": macro_id,
                "type": "Float",
                "classification": "musical_apvts",
                "scope": "GLOBAL",
                "groupHint": "core",
            })

    if dynamic_waveshape:
        inverse_ids = {param_id: symbol for symbol, param_id in id_map.items()}
        for scope in "abc":
            for base in ("waveshape_morph", "waveshape_bias"):
                param_id = f"{base}_{scope}"
                symbol = inverse_ids.get(param_id)
                if symbol is None:
                    raise RuntimeError(
                        f"{spec.name}: dynamic WaveShape ID {param_id} has no stable symbol")
                parameters.append({
                    "order": len(parameters),
                    "symbol": symbol,
                    "id": param_id,
                    "type": "Float",
                    "classification": "musical_apvts",
                    "scope": scope.upper(),
                    "groupHint": "core",
                })
                seen_symbols.add(symbol)

    if len(parameters) != spec.expected_total:
        raise RuntimeError(f"{spec.name}: expected {spec.expected_total} APVTS parameters, found {len(parameters)}")
    ui_count = sum(item["classification"] == "ui_legacy" for item in parameters)
    if ui_count != spec.expected_ui:
        raise RuntimeError(f"{spec.name}: expected {spec.expected_ui} legacy UI parameters, found {ui_count}")

    musical_sets: dict[str, set[str]] = {}
    for scope in "ABC":
        musical_sets[scope] = {
            re.sub(r"_[abc]$", "", item["id"])
            for item in parameters
            if item["scope"] == scope and item["classification"] == "musical_apvts"
        }
    if not (musical_sets["A"] == musical_sets["B"] == musical_sets["C"]):
        raise RuntimeError(f"{spec.name}: A/B/C musical parameter sets are not symmetric")

    declared_not_apvts = [
        {"symbol": symbol, "id": param_id}
        for symbol, param_id in sorted(id_map.items())
        if symbol not in seen_symbols
    ]
    ui_keys_match = re.search(r"struct\s+UiStateKeys\s*\{(.*?)\};", header, flags=re.S)
    ui_keys = sorted(set(re.findall(
        r"static\s+constexpr\s+const\s+char\s*\*\s*\w+\s*=\s*\"([^\"]+)\"",
        ui_keys_match.group(1) if ui_keys_match else "",
    )))

    return {
        "plugin": spec.name,
        "source": {
            "commit": git_value(repo, ["rev-parse", "HEAD"]),
            "dirty": bool(git_value(repo, ["status", "--porcelain"])),
            "processorHeader": str(header_path.relative_to(ROOT)).replace("\\", "/"),
            "processorSource": str(source_path.relative_to(ROOT)).replace("\\", "/"),
        },
        "counts": {
            "apvtsTotal": len(parameters),
            "musicalApvts": len(parameters) - ui_count,
            "uiLegacy": ui_count,
            "loaderMusicalPerScope": len(musical_sets["A"]),
            "globalMusical": sum(
                item["scope"] == "GLOBAL" and item["classification"] == "musical_apvts"
                for item in parameters
            ),
        },
        "parameters": parameters,
        "declaredStableIdsOutsideApvts": declared_not_apvts,
        "state": {
            "musical": list(spec.musical_state),
            "uiInstance": list(spec.ui_instance_state),
            "migrationOnly": list(spec.migration_state),
            "declaredUiStateKeys": ui_keys,
        },
        "symmetry": {
            "valid": True,
            "baseIds": sorted(musical_sets["A"]),
        },
    }


def summary(manifests: list[dict]) -> str:
    rows = [
        "| Plugin | APVTS | Musical | UI legacy | Per loader | Global | External musical state |",
        "|---|---:|---:|---:|---:|---:|---:|",
    ]
    for item in manifests:
        counts = item["counts"]
        rows.append(
            f"| {item['plugin']} | {counts['apvtsTotal']} | {counts['musicalApvts']} | "
            f"{counts['uiLegacy']} | {counts['loaderMusicalPerScope']} | "
            f"{counts['globalMusical']} | {len(item['state']['musical'])} |"
        )
    return "\n".join([
        "# TR Loader UI V2 - Generated baseline", "",
        "Generated by `Tools/generate_loader_parameter_manifest.py`. Do not edit manually.", "",
        *rows, "",
        "A/B/C symmetry is validated after removing the scope suffix. Retired visual",
        "parameters are excluded from both APVTS and the persisted state contract.", "",
    ])


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true",
                        help="Fail when generated loader baselines are stale")
    args = parser.parse_args()
    manifests = [parse(spec) for spec in PLUGINS]
    outputs = {
        OUTPUT / "loader_parameter_manifest.json":
            json.dumps({"schemaVersion": 1, "plugins": manifests}, indent=2) + "\n",
        OUTPUT / "LOADER_V2_BASELINE.md": summary(manifests),
    }
    stale = [path for path, expected in outputs.items()
             if not path.exists() or path.read_text(encoding="utf-8", errors="replace") != expected]
    if args.check:
        for path in stale:
            print(f"STALE: {path.relative_to(ROOT)}")
        if stale:
            print("Run generate_loader_parameter_manifest.py to refresh the baseline.")
            return 1
    else:
        OUTPUT.mkdir(parents=True, exist_ok=True)
        for path, content in outputs.items():
            path.write_text(content, encoding="utf-8", newline="\n")
    for item in manifests:
        print(f"{item['plugin']}: {item['counts']['apvtsTotal']} APVTS, "
              f"{item['counts']['loaderMusicalPerScope']} musical parameters per loader")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
