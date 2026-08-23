#!/usr/bin/env python3
"""Gate dependency direction between TR product DSP, adapters and shared UI."""

from __future__ import annotations

import argparse
import hashlib
import json
import pathlib
import re
import sys


ROOT = pathlib.Path(__file__).resolve().parents[3]
DEFAULT_BASELINE = (
    ROOT / "TR-Shared/SimpleUIV2/Baseline/ui_architecture_debt.json"
)

PRODUCT_UI_ROOTS = (
    "ECHO-TR/Source/UIV2",
    "DISP-TR/Source/UIV2",
    "FREQ-TR/Source/UIV2",
    "GRA-TR/Source/UIV2",
    "STRE-TR/Source/UIV2",
    "SAT-TR/Source/UIV2",
    "CAB-TR/Source/UIV2",
    "EQ-TR/Source/UI",
)
EQ_EDITOR_FILES = (
    "EQ-TR/Source/PluginEditor.h",
    "EQ-TR/Source/PluginEditor.cpp",
)
PROCESSOR_FILES = tuple(
    f"{product}/Source/PluginProcessor.{suffix}"
    for product in (
        "ECHO-TR", "DISP-TR", "FREQ-TR", "GRA-TR", "STRE-TR",
        "SAT-TR", "CAB-TR", "EQ-TR",
    )
    for suffix in ("h", "cpp")
)
SHARED_PRODUCTION_ROOTS = (
    "TR-Shared/SimpleUIV2",
    "TR-Shared/LoaderUIV2",
    "TR-Shared/SpecialistUIV2",
    "TR-Shared/Modulation",
    "TR-Shared/Curves",
)

PROCESSOR_MEMBER = re.compile(r"\bprocessor\s*\.\s*([A-Za-z_]\w*)")
APVTS_ACCESS = re.compile(r"\bprocessor\s*\.\s*(?:apvts|parameters)\b|getValueTreeState\s*\(")
PROCESSOR_INCLUDE = re.compile(r"^\s*#\s*include\s*[\"<][^\">]*PluginProcessor\.h[\">]")
UI_DEPENDENCY = re.compile(
    r"TR-Shared[\\/](?:SimpleUIV2|LoaderUIV2|SpecialistUIV2)[\\/]"
    r"|TR::(?:SimpleUIV2|LoaderUIV2|SpecialistUIV2)::"
)
PRODUCT_INCLUDE = re.compile(
    r"^\s*#\s*include\s*[\"<][^\">]*(?:ECHO-TR|DISP-TR|FREQ-TR|GRA-TR|"
    r"STRE-TR|SAT-TR|CAB-TR|EQ-TR)[^\">]*[\">]"
)
LOCAL_LOOK_AND_FEEL = re.compile(
    r"\bclass\s+\w*LookAndFeel\w*\b|\bLookAndFeel_V[1-9]\b|"
    r"\bdraw(?:Rotary|Linear)Slider\s*\(|\bdrawButtonBackground\s*\("
)
DUPLICATE_PRESET_CODEC = re.compile(
    r"\b(?:modulationFromMusicalState|writeModulationText)\s*\("
)
DUPLICATE_SURFACE_STATE = re.compile(
    r"\b(?:macroPanelVisible|modulationWorkspaceOpen|auxiliaryOpen|"
    r"restoreMacroPanelAfter(?:Matrix|Workspace)|prePanelSize|modulationRestoreSize)\b"
)
DUPLICATE_CURVE_HISTORY = re.compile(r"\bhistoryIndex\b")
HEADER_CHROME_BYPASS = re.compile(
    r"setComponentID\s*\(\s*\"(?:preset-button|macros-panel-button|"
    r"matrix-workspace-button|settings-button)\""
)
LEGACY_UI_LINKAGE = re.compile(
    r"TR-Shared[\\/](?:SimpleUI|LoaderUI)[\\/]"
)


def source_files(root: pathlib.Path) -> list[pathlib.Path]:
    if not root.exists():
        return []
    return sorted(
        path for path in root.rglob("*")
        if path.suffix in {".h", ".cpp"}
        and not any(part in {"Tests", "Tools", "Baseline", "build", "Build"}
                    for part in path.relative_to(root).parts)
    )


def relative(path: pathlib.Path) -> str:
    return path.relative_to(ROOT).as_posix()


def is_binding(path: pathlib.Path) -> bool:
    return "BackendBindings" in path.name or path.name == "EqUiBackend.cpp" \
        or path.name == "EqUiBackend.h"


def is_factory(path: pathlib.Path) -> bool:
    return "EditorFactory" in path.name


def normalise(line: str) -> str:
    return re.sub(r"\s+", " ", line.strip())


def add(found: dict[str, dict[str, list[str]]], kind: str,
        path: pathlib.Path, line: str) -> None:
    found.setdefault(kind, {}).setdefault(relative(path), []).append(normalise(line))


def scan() -> dict[str, dict[str, list[str]]]:
    found: dict[str, dict[str, list[str]]] = {
        kind: {} for kind in (
            "duplicate_curve_history",
            "duplicate_modulation_preset_codec",
            "duplicate_surface_state_machine",
            "factory_calls_processor",
            "header_chrome_bypass",
            "legacy_ui_linkage",
            "processor_depends_on_ui_module",
            "product_owns_common_style",
            "shared_includes_product",
            "ui_direct_parameter_store",
            "view_calls_processor",
            "view_includes_processor",
        )
    }
    ui_files: list[pathlib.Path] = []
    for item in PRODUCT_UI_ROOTS:
        ui_files.extend(source_files(ROOT / item))
    ui_files.extend(ROOT / item for item in EQ_EDITOR_FILES)

    for path in sorted(set(ui_files)):
        lines = path.read_text(encoding="utf-8").splitlines()
        for line in lines:
            if PROCESSOR_INCLUDE.search(line) and not (
                is_binding(path) or is_factory(path)
                or path.name in {"PluginEditor.h", "PluginEditor.cpp"}
            ):
                add(found, "view_includes_processor", path, line)
            if is_binding(path):
                continue
            if APVTS_ACCESS.search(line):
                add(found, "ui_direct_parameter_store", path, line)
            if PROCESSOR_MEMBER.search(line):
                kind = "factory_calls_processor" if is_factory(path) \
                    else "view_calls_processor"
                add(found, kind, path, line)
            if LOCAL_LOOK_AND_FEEL.search(line):
                add(found, "product_owns_common_style", path, line)

    for item in PROCESSOR_FILES:
        path = ROOT / item
        if not path.exists():
            continue
        for line in path.read_text(encoding="utf-8").splitlines():
            if UI_DEPENDENCY.search(line):
                add(found, "processor_depends_on_ui_module", path, line)

    for item in SHARED_PRODUCTION_ROOTS:
        for path in source_files(ROOT / item):
            for line in path.read_text(encoding="utf-8").splitlines():
                if PRODUCT_INCLUDE.search(line):
                    add(found, "shared_includes_product", path, line)

    repetition_roots = tuple(PRODUCT_UI_ROOTS) + SHARED_PRODUCTION_ROOTS
    repetition_files: set[pathlib.Path] = set()
    for item in repetition_roots:
        repetition_files.update(source_files(ROOT / item))
    repetition_files.update(ROOT / item for item in EQ_EDITOR_FILES)
    for path in sorted(repetition_files):
        for line in path.read_text(encoding="utf-8").splitlines():
            if DUPLICATE_PRESET_CODEC.search(line):
                add(found, "duplicate_modulation_preset_codec", path, line)
            if DUPLICATE_SURFACE_STATE.search(line):
                add(found, "duplicate_surface_state_machine", path, line)
            if DUPLICATE_CURVE_HISTORY.search(line):
                add(found, "duplicate_curve_history", path, line)
            if path.name != "EditorChrome.h" and HEADER_CHROME_BYPASS.search(line):
                add(found, "header_chrome_bypass", path, line)

    for product in (
        "ECHO-TR", "DISP-TR", "FREQ-TR", "GRA-TR", "STRE-TR",
        "SAT-TR", "CAB-TR", "EQ-TR",
    ):
        product_root = ROOT / product
        candidates = source_files(product_root / "Source")
        candidates.extend(product_root.glob("*.jucer"))
        for path in sorted(candidates):
            for line in path.read_text(encoding="utf-8").splitlines():
                if LEGACY_UI_LINKAGE.search(line):
                    add(found, "legacy_ui_linkage", path, line)

    for paths in found.values():
        for lines in paths.values():
            lines.sort()
    return found


def fingerprints(found: dict[str, dict[str, list[str]]]) -> dict[str, dict[str, dict]]:
    result: dict[str, dict[str, dict]] = {}
    for kind, paths in sorted(found.items()):
        result[kind] = {}
        for path, lines in sorted(paths.items()):
            payload = "\n".join(lines).encode("utf-8")
            result.setdefault(kind, {})[path] = {
                "count": len(lines),
                "sha256": hashlib.sha256(payload).hexdigest(),
            }
    return result


def flatten(value: dict[str, dict[str, dict]]) -> dict[tuple[str, str], dict]:
    return {
        (kind, path): fingerprint
        for kind, paths in value.items()
        for path, fingerprint in paths.items()
    }


def compare(actual: dict[str, dict[str, dict]], expected: dict[str, dict[str, dict]]) -> list[str]:
    failures: list[str] = []
    actual_flat, expected_flat = flatten(actual), flatten(expected)
    for key in sorted(actual_flat.keys() | expected_flat.keys()):
        kind, path = key
        if key not in expected_flat:
            failures.append(f"NEW {kind}: {path}: {actual_flat[key]}")
        elif key not in actual_flat:
            failures.append(f"BASELINE REMOVED {kind}: {path}; refresh baseline after review")
        elif actual_flat[key] != expected_flat[key]:
            failures.append(
                f"DRIFT {kind}: {path}: expected {expected_flat[key]}, got {actual_flat[key]}"
            )
    return failures


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--baseline", type=pathlib.Path, default=DEFAULT_BASELINE)
    parser.add_argument("--write-baseline", action="store_true")
    parser.add_argument("--require-clean", action="store_true")
    parser.add_argument("--report", type=pathlib.Path)
    args = parser.parse_args()

    found = scan()
    actual = fingerprints(found)
    if args.write_baseline:
        args.baseline.parent.mkdir(parents=True, exist_ok=True)
        args.baseline.write_text(json.dumps({"schema": 1, "debt": actual}, indent=2)
                                 + "\n", encoding="utf-8")

    if args.require_clean:
        expected: dict[str, dict[str, dict]] = {}
    else:
        if not args.baseline.exists():
            print(f"UI ARCHITECTURE: FAIL\n  missing baseline: {args.baseline}")
            return 1
        expected = json.loads(args.baseline.read_text(encoding="utf-8")).get("debt", {})

    failures = compare(actual, expected)
    report = {
        "schema": 1,
        "mode": "clean" if args.require_clean else "baseline",
        "baseline": str(args.baseline),
        "passed": not failures,
        "debt": actual,
        "errors": failures,
    }
    if args.report:
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")

    print(f"UI ARCHITECTURE: {'PASS' if not failures else 'FAIL'} ({report['mode']})")
    for kind, paths in actual.items():
        print(f"  {kind}: {sum(item['count'] for item in paths.values())} occurrence(s)"
              f" in {len(paths)} file(s)")
    for failure in failures:
        print(f"  {failure}")
    return 0 if not failures else 1


if __name__ == "__main__":
    sys.exit(main())
