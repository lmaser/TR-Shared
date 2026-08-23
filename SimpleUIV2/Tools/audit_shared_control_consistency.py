#!/usr/bin/env python3
"""Reject new visual-control dialects in active UIV2 product surfaces."""

from __future__ import annotations

import argparse
import pathlib
import re
import sys


ROOT = pathlib.Path(__file__).resolve().parents[3]

ALLOWED_DEBT = {
    "combo": set(),
    "direct_popup": set(),
    "textbox": set(),
    "local_text_editor": set(),
    "local_editable_label": set(),
    "native_alert": set(),
    "ambiguous_telemetry": set(),
}

EDITABLE_LABEL_OWNERS = {
    "TR-Shared/Curves/UI/TRCurveEditorControls.h",
    "TR-Shared/Modulation/UI/TRModulationWorkspace.cpp",
    "TR-Shared/SimpleUIV2/Components/SimpleDescriptorControl.cpp",
    "TR-Shared/SimpleUIV2/Components/SimpleInlineValueReadout.h",
}

ACTIVE_ROOTS = (
    "TR-Shared/Modulation/UI",
    "TR-Shared/Curves/UI",
    "TR-Shared/SimpleUIV2",
    "TR-Shared/LoaderUIV2/Runtime",
    "EQ-TR/Source",
    "ECHO-TR/Source/UIV2",
    "GRA-TR/Source/UIV2",
    "DISP-TR/Source/UIV2",
    "FREQ-TR/Source/UIV2",
    "STRE-TR/Source/UIV2",
    "CAB-TR/Source/UIV2",
    "SAT-TR/Source/UIV2",
)

PATTERNS = {
    "combo": re.compile(r"\bjuce::ComboBox\b"),
    "textbox": re.compile(r"\bTextBox(?:Left|Right|Above|Below)\b"),
    "direct_popup": re.compile(r"\.showMenuAsync\s*\("),
    "local_text_editor": re.compile(
        r"\bjuce::TextEditor\s+[A-Za-z_]\w*\s*(?:[;{=])"),
    "local_editable_label": re.compile(r"\.setEditable\s*\("),
    "native_alert": re.compile(r"\bjuce::AlertWindow\b|\bNativeMessageBox\b"),
}


def source_files() -> list[pathlib.Path]:
    result: list[pathlib.Path] = []
    for relative in ACTIVE_ROOTS:
        root = ROOT / relative
        result.extend(path for path in root.rglob("*")
                      if path.suffix in {".h", ".cpp"}
                      and "Style" not in path.relative_to(root).parts)
    return result


def scan() -> dict[str, set[tuple[str, str]]]:
    found = {key: set() for key in ALLOWED_DEBT}
    for path in source_files():
        relative = path.relative_to(ROOT).as_posix()
        for line in path.read_text(encoding="utf-8").splitlines():
            stripped = line.strip()
            for kind, pattern in PATTERNS.items():
                if pattern.search(stripped):
                    if (kind == "direct_popup"
                            and relative == "TR-Shared/SimpleUIV2/Style/SimpleV2LookAndFeel.h"):
                        continue
                    if (kind == "local_editable_label"
                            and relative in EDITABLE_LABEL_OWNERS):
                        continue
                    found[kind].add((relative, stripped))
    workspace = ROOT / "TR-Shared/Modulation/UI/TRModulationWorkspace.cpp"
    text = workspace.read_text(encoding="utf-8")
    if re.search(r"routeTelemetryBounds\([^)]*\).*?return\s+columns\.amount\s*;",
                 text, re.DOTALL):
        found["ambiguous_telemetry"].add(
            (workspace.relative_to(ROOT).as_posix(), "return columns.amount;"))
    return found


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--require-clean", action="store_true",
                        help="phase-two/release mode: no known debt is allowed")
    args = parser.parse_args()
    found = scan()
    expected = {key: set() if args.require_clean else value
                for key, value in ALLOWED_DEBT.items()}
    failures: list[str] = []
    for kind in sorted(found):
        unexpected = found[kind] - expected[kind]
        missing = expected[kind] - found[kind]
        for path, line in sorted(unexpected):
            failures.append(f"NEW {kind}: {path}: {line}")
        for path, line in sorted(missing):
            failures.append(f"BASELINE DRIFT {kind}: {path}: {line}")
    if failures:
        print("SHARED CONTROL CONSISTENCY: FAIL")
        print("\n".join(f"  {failure}" for failure in failures))
        return 1
    mode = "clean" if args.require_clean else "phase-one baseline"
    print(f"SHARED CONTROL CONSISTENCY: PASS ({mode})")
    for kind in sorted(found):
        print(f"  {kind}: {len(found[kind])} declared debt occurrence(s)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
