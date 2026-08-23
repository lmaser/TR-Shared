#!/usr/bin/env python3
"""Generate deterministic parameter and capability baselines for TR simple plugins."""

from __future__ import annotations

import argparse
import json
import re
import subprocess
import sys
from dataclasses import dataclass
from pathlib import Path


ROOT = Path(__file__).resolve().parents[3]
OUTPUT_DIR = ROOT / "TR-Shared" / "SimpleUIV2" / "Baseline"
MANIFEST_PATH = OUTPUT_DIR / "simple_parameter_manifest.json"
CAPABILITIES_PATH = OUTPUT_DIR / "simple_capability_matrix.json"
SUMMARY_PATH = OUTPUT_DIR / "SIMPLE_V2_BASELINE.md"


@dataclass(frozen=True)
class PluginSpec:
    name: str
    expected_sidechain: bool
    expected_mod_harm: bool


PLUGINS = (
    PluginSpec("FREQ-TR", True, True),
    PluginSpec("DISP-TR", True, True),
    PluginSpec("ECHO-TR", True, True),
    PluginSpec("GRA-TR", False, True),
    PluginSpec("STRE-TR", True, False),
)

V2_DEFINITION_STEMS = {
    "FREQ-TR": "Freq",
    "DISP-TR": "Disp",
    "ECHO-TR": "Echo",
    "GRA-TR": "Gra",
    "STRE-TR": "Stre",
}


def read(path: Path) -> str:
    try:
        return path.read_text(encoding="utf-8", errors="replace")
    except OSError as exc:
        raise RuntimeError(f"Cannot read {path}: {exc}") from exc


def normalize_cpp(text: str) -> str:
    return re.sub(r"\s+", " ", text).strip()


def v2_definition_paths(plugin_dir: Path, plugin_name: str) -> tuple[Path, Path] | None:
    stem = V2_DEFINITION_STEMS.get(plugin_name)
    if stem is None:
        return None
    source = plugin_dir / "Source" / "UIV2" / f"{stem}UiDefinition.cpp"
    header = plugin_dir / "Source" / "UIV2" / f"{stem}UiDefinition.h"
    return (source, header) if source.exists() and header.exists() else None


def retired_ui_ids(definition: str) -> list[str]:
    block = definition.partition("retiredUiParameterIds")[2]
    if not block:
        return []
    block = block.partition("};")[0]
    return sorted(set(re.findall(r'"(ui_[a-z0-9_]+)"', block)))


def extract_push_back_statements(text: str) -> list[str]:
    marker = "params.push_back"
    statements: list[str] = []
    search_from = 0
    while True:
        start = text.find(marker, search_from)
        if start < 0:
            return statements

        depth = 0
        seen_paren = False
        state = "code"
        i = start
        while i < len(text):
            c = text[i]
            nxt = text[i + 1] if i + 1 < len(text) else ""
            if state == "code":
                if c == "/" and nxt == "/":
                    state = "line_comment"
                    i += 2
                    continue
                if c == "/" and nxt == "*":
                    state = "block_comment"
                    i += 2
                    continue
                if c == '"':
                    state = "string"
                elif c == "'":
                    state = "char"
                elif c == "(":
                    depth += 1
                    seen_paren = True
                elif c == ")":
                    depth -= 1
                elif c == ";" and seen_paren and depth == 0:
                    statements.append(text[start : i + 1])
                    search_from = i + 1
                    break
            elif state == "line_comment":
                if c == "\n":
                    state = "code"
            elif state == "block_comment":
                if c == "*" and nxt == "/":
                    state = "code"
                    i += 2
                    continue
            elif state in ("string", "char"):
                quote = '"' if state == "string" else "'"
                if c == "\\":
                    i += 2
                    continue
                if c == quote:
                    state = "code"
            i += 1
        else:
            raise RuntimeError("Unterminated params.push_back statement")


def parameter_group(param_id: str) -> str:
    if param_id.startswith("ui_"):
        return "ui_legacy"
    if param_id.startswith("sidechain"):
        return "sidechain"
    if param_id.startswith("filter_") or param_id == "filter_pos":
        return "filter"
    if param_id.startswith("chaos"):
        return "chaos"
    if param_id.startswith("grain") or param_id in ("reverse", "reverse_smooth"):
        return "grain"
    if param_id.startswith("auto_fbk"):
        return "envelope"
    if param_id in ("input", "output", "tilt", "pan"):
        return "io"
    if param_id in ("mode_in", "mode_out", "sum_bus", "inv_pol", "inv_str"):
        return "routing"
    if param_id in ("mix", "mix_mode", "dry_level", "wet_level"):
        return "mix"
    if param_id.startswith("lim_"):
        return "limiter"
    if param_id in ("sync", "midi", "time_sync"):
        return "control"
    return "core_or_plugin"


def git_value(repo: Path, args: list[str]) -> str:
    try:
        result = subprocess.run(
            ["git", "-C", str(repo), *args],
            check=True,
            capture_output=True,
            text=True,
            timeout=10,
        )
        return result.stdout.strip()
    except (OSError, subprocess.SubprocessError):
        return "unknown"


def parse_plugin(spec: PluginSpec) -> tuple[dict, dict]:
    plugin_dir = ROOT / spec.name
    header_path = plugin_dir / "Source" / "PluginProcessor.h"
    processor_path = plugin_dir / "Source" / "PluginProcessor.cpp"
    legacy_editor_header_path = plugin_dir / "Source" / "PluginEditor.h"
    legacy_editor_path = plugin_dir / "Source" / "PluginEditor.cpp"

    header = read(header_path)
    processor = read(processor_path)
    definition_paths = v2_definition_paths(plugin_dir, spec.name)
    uses_v2 = definition_paths is not None
    if uses_v2:
        editor_path, editor_header_path = definition_paths
    else:
        editor_path = legacy_editor_path
        editor_header_path = legacy_editor_header_path
    editor_header = read(editor_header_path)
    editor = read(editor_path)

    id_map = dict(
        re.findall(
            r"static\s+constexpr\s+const\s+char\s*\*\s*(kParam\w+)\s*=\s*\"([^\"]+)\"",
            header,
        )
    )
    statements = extract_push_back_statements(processor)
    parameters: list[dict] = []
    seen_symbols: set[str] = set()
    for order, statement in enumerate(statements):
        match = re.search(
            r"make_unique<juce::(AudioParameter\w+)>\s*\(\s*(kParam\w+)\s*,\s*\"([^\"]+)\"",
            statement,
            flags=re.S,
        )
        if not match:
            raise RuntimeError(f"{spec.name}: cannot parse parameter statement: {normalize_cpp(statement)[:180]}")
        param_type, symbol, display_name = match.groups()
        if symbol in seen_symbols:
            raise RuntimeError(f"{spec.name}: duplicate parameter symbol {symbol}")
        if symbol not in id_map:
            raise RuntimeError(f"{spec.name}: {symbol} is not declared as a stable parameter ID")
        seen_symbols.add(symbol)
        param_id = id_map[symbol]
        classification = "ui_legacy" if param_id.startswith("ui_") else "musical_apvts"
        parameters.append(
            {
                "order": order,
                "symbol": symbol,
                "id": param_id,
                "name": display_name,
                "type": param_type.removeprefix("AudioParameter"),
                "classification": classification,
                "groupHint": parameter_group(param_id),
                "constructor": normalize_cpp(statement),
            }
        )

    retired_ids = retired_ui_ids(editor) if uses_v2 else []
    declared_not_constructed = sorted(set(id_map) - seen_symbols)
    unexpected_not_constructed = [
        symbol for symbol in declared_not_constructed
        if id_map[symbol] not in retired_ids
    ]
    if unexpected_not_constructed:
        raise RuntimeError(
            f"{spec.name}: declared parameter IDs not constructed: {unexpected_not_constructed}"
        )

    ids = {parameter["id"] for parameter in parameters}
    ui_legacy = sorted(parameter["id"] for parameter in parameters if parameter["classification"] == "ui_legacy")
    ui_state_block = re.search(r"struct\s+UiStateKeys\s*\{(?P<body>.*?)\};", header, flags=re.S)
    non_apvts_state = sorted(
        set(re.findall(
            r"static\s+constexpr\s+const\s+char\s*\*\s*\w+\s*=\s*\"((?!ui)[A-Za-z][A-Za-z0-9]*)\"",
            ui_state_block.group("body") if ui_state_block else "",
        ))
    )
    if uses_v2:
        non_apvts_state = [item for item in non_apvts_state if f'"{item}"' in editor]
    if uses_v2:
        prompt_block = editor.partition("d.prompts = {")[2].partition("d.inspectors = {")[0]
        prompt_functions = sorted(set(re.findall(r'\{\s*"([a-z0-9-]+)"\s*,\s*"', prompt_block)))
    else:
        prompt_functions = sorted(
            set(re.findall(r"\bvoid\s+\w+AudioProcessorEditor::(open\w*Prompt)\s*\(", editor))
        )

    min_w = re.search(r"kMinW\s*=\s*(\d+)", editor_header)
    min_h = re.search(r"kMinH\s*=\s*(\d+)", editor_header)
    max_w_expr = re.search(r"kMaxW\s*=\s*([^;]+)", editor_header)
    max_h_expr = re.search(r"kMaxH\s*=\s*([^;]+)", editor_header)

    capabilities = {
        "sidechain": any(param_id == "sidechain" or param_id.startswith("sidechain_") for param_id in ids),
        "modHarm": "mod_harm" in ids,
        "dualFilter": {"filter_hp_freq", "filter_lp_freq", "filter_hp_on", "filter_lp_on"}.issubset(ids),
        "mixSend": {"mix_mode", "dry_level", "wet_level"}.issubset(ids),
        "chaosFilter": {"chaos", "chaos_amt_filter", "chaos_spd_filter"}.issubset(ids),
        "chaosDelay": {"chaos_d", "chaos_amt", "chaos_spd"}.issubset(ids),
        "limiter": "lim_mode" in ids,
        "midiControl": "midi" in ids,
        "grain": any(param_id.startswith("grain_") for param_id in ids),
        "nonApvtsMusicalState": non_apvts_state,
        "promptFunctions": prompt_functions,
    }
    if capabilities["sidechain"] != spec.expected_sidechain:
        raise RuntimeError(f"{spec.name}: sidechain capability changed")
    if capabilities["modHarm"] != spec.expected_mod_harm:
        raise RuntimeError(f"{spec.name}: mod_harm capability changed")

    manifest = {
        "plugin": spec.name,
        "source": {
            "branch": git_value(plugin_dir, ["branch", "--show-current"]),
            "processorHeader": str(header_path.relative_to(ROOT)).replace("\\", "/"),
            "processorSource": str(processor_path.relative_to(ROOT)).replace("\\", "/"),
        },
        "counts": {
            "apvtsTotal": len(parameters),
            "musicalApvts": len(parameters) - len(ui_legacy),
            "uiLegacy": len(ui_legacy),
            "retiredUi": len(retired_ids),
            "nonApvtsMusicalState": len(non_apvts_state),
        },
        "uiLegacyIds": ui_legacy,
        "retiredUiIds": retired_ids,
        "nonApvtsMusicalState": non_apvts_state,
        "parameters": parameters,
    }
    matrix_entry = {
        "plugin": spec.name,
        "editor": {
            "architecture": "simple-ui-v2" if uses_v2 else "legacy",
            "cppLines": editor.count("\n") + 1,
            "headerLines": editor_header.count("\n") + 1,
            "attachmentMembers": len(re.findall(r"unique_ptr<(?:Slider|Button|ComboBox)Attachment>", editor_header)),
            "minWidth": 448 if uses_v2 else (int(min_w.group(1)) if min_w else None),
            "minHeight": 560 if uses_v2 else (int(min_h.group(1)) if min_h else None),
            "maxWidthExpression": "448" if uses_v2 else (normalize_cpp(max_w_expr.group(1)) if max_w_expr else None),
            "maxHeightExpression": "560" if uses_v2 else (normalize_cpp(max_h_expr.group(1)) if max_h_expr else None),
        },
        "parameterCounts": manifest["counts"],
        "capabilities": capabilities,
    }
    return manifest, matrix_entry


def make_summary(manifests: list[dict], matrix: list[dict]) -> str:
    rows = []
    for manifest, capability in zip(manifests, matrix):
        caps = capability["capabilities"]
        rows.append(
            "| {plugin} | {total} | {musical} | {ui} | {retired} | {state} | {sidechain} | {mod_harm} | {grain} |".format(
                plugin=manifest["plugin"],
                total=manifest["counts"]["apvtsTotal"],
                musical=manifest["counts"]["musicalApvts"],
                ui=manifest["counts"]["uiLegacy"],
                retired=manifest["counts"]["retiredUi"],
                state=manifest["counts"]["nonApvtsMusicalState"],
                sidechain="yes" if caps["sidechain"] else "no",
                mod_harm="yes" if caps["modHarm"] else "no",
                grain="yes" if caps["grain"] else "no",
            )
        )

    return "\n".join(
        [
            "# TR Simple UI V2 - Generated baseline",
            "",
            "This file is generated by `Tools/generate_simple_parameter_manifest.py`. Do not edit it manually.",
            "",
            "| Plugin | APVTS | Musical | UI legacy APVTS | Retired UI IDs | Non-APVTS musical | Sidechain | Mod Harm | Grain |",
            "|---|---:|---:|---:|---:|---:|:---:|:---:|:---:|",
            *rows,
            "",
            "## Contract",
            "",
            "- Every musical parameter ID declared in `PluginProcessor.h` must be constructed exactly once.",
            "- Every `ui_*` ID excluded by V2 must be declared as retired UI state, whether its host parameter is retained for compatibility or no longer constructed.",
            "- Constructed `ui_*` AudioParameters are classified as legacy host state and excluded from presets.",
            "- Capability changes must update the V2 contract before this generated baseline is refreshed.",
            "- The JSON manifest preserves constructor expressions so ranges/defaults can be audited without guessing.",
            "",
        ]
    )


def encode_json(value: object) -> str:
    return json.dumps(value, indent=2, ensure_ascii=False, sort_keys=False) + "\n"


def existing_entries(path: Path) -> dict[str, dict]:
    if not path.exists():
        return {}
    data = json.loads(path.read_text(encoding="utf-8", errors="replace"))
    return {entry["plugin"]: entry for entry in data.get("plugins", [])}


def expected_outputs(selected: tuple[PluginSpec, ...]) -> dict[Path, str]:
    manifests_by_name = existing_entries(MANIFEST_PATH)
    matrix_by_name = existing_entries(CAPABILITIES_PATH)

    for spec in selected:
        manifest, matrix_entry = parse_plugin(spec)
        previous = manifests_by_name.get(spec.name)
        if manifest["source"]["branch"] == "unknown" and previous is not None:
            manifest["source"]["branch"] = previous.get("source", {}).get("branch", "unknown")
        manifests_by_name[spec.name] = manifest
        matrix_by_name[spec.name] = matrix_entry

    missing = [spec.name for spec in PLUGINS
               if spec.name not in manifests_by_name or spec.name not in matrix_by_name]
    if missing:
        raise RuntimeError(f"Baseline has no preserved entries for: {missing}")

    manifests = [manifests_by_name[spec.name] for spec in PLUGINS]
    matrix = [matrix_by_name[spec.name] for spec in PLUGINS]
    return {
        MANIFEST_PATH: encode_json({"schemaVersion": 2, "plugins": manifests}),
        CAPABILITIES_PATH: encode_json({"schemaVersion": 2, "plugins": matrix}),
        SUMMARY_PATH: make_summary(manifests, matrix),
    }


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true", help="Fail when committed outputs are stale")
    parser.add_argument(
        "--plugin",
        action="append",
        choices=[plugin.name for plugin in PLUGINS],
        help="Audit or refresh only this plugin while preserving other baseline entries; repeat as needed",
    )
    args = parser.parse_args()
    selected_names = set(args.plugin or (plugin.name for plugin in PLUGINS))
    selected = tuple(plugin for plugin in PLUGINS if plugin.name in selected_names)

    try:
        outputs = expected_outputs(selected)
    except (OSError, ValueError, json.JSONDecodeError, RuntimeError) as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 1

    stale: list[Path] = []
    for path, content in outputs.items():
        current = path.read_text(encoding="utf-8", errors="replace") if path.exists() else None
        if current != content:
            stale.append(path)
            if not args.check:
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(content, encoding="utf-8", newline="\n")

    if stale and args.check:
        for path in stale:
            print(f"STALE: {path.relative_to(ROOT)}")
        print("Run generate_simple_parameter_manifest.py to refresh the baseline.")
        return 1

    action = "verified" if args.check else "generated"
    print(f"TR Simple UI V2 baseline {action}: {len(selected)} selected plugin(s)")
    print("  " + ", ".join(plugin.name for plugin in selected))
    for path in outputs:
        print(f"  {path.relative_to(ROOT)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
