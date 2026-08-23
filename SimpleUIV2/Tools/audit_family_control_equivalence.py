#!/usr/bin/env python3
"""Gate shared ownership and live equivalence of common family controls."""

from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parents[3]
SIMPLE_DEFINITIONS = {
    "ECHO": ROOT / "ECHO-TR/Source/UIV2/EchoUiDefinition.cpp",
    "GRA": ROOT / "GRA-TR/Source/UIV2/GraUiDefinition.cpp",
    "DISP": ROOT / "DISP-TR/Source/UIV2/DispUiDefinition.cpp",
    "FREQ": ROOT / "FREQ-TR/Source/UIV2/FreqUiDefinition.cpp",
    "STRE": ROOT / "STRE-TR/Source/UIV2/StreUiDefinition.cpp",
}
MIDI_PRODUCTS = {"ECHO", "GRA", "DISP", "FREQ"}
ROUTING_IDS = [
    "routing-input-control", "routing-output-control", "routing-sum-control",
    "routing-polarity-control", "routing-stereo-control",
]
MIDI_IDS = ["midi-channel-control", "midi-delay-control"]
ACTIVE_TEXT_ROOTS = [
    ROOT / "TR-Shared/SimpleUIV2/Components",
    ROOT / "TR-Shared/SimpleUIV2/Runtime",
    ROOT / "TR-Shared/LoaderUIV2/Runtime",
    ROOT / "TR-Shared/Modulation/UI",
    ROOT / "EQ-TR/Source/UI",
    *(path.parent for path in SIMPLE_DEFINITIONS.values()),
    ROOT / "CAB-TR/Source/UIV2", ROOT / "SAT-TR/Source/UIV2",
]


def source_contract(errors: list[str]) -> None:
    for product, path in SIMPLE_DEFINITIONS.items():
        text = path.read_text(encoding="utf-8")
        if text.count("makeCanonicalRoutingAction()") != 1:
            errors.append(f"{product}: routing action is not owned exactly once by shared factory")
        if text.count("makeCanonicalRoutingPrompt()") != 1:
            errors.append(f"{product}: routing prompt is not owned exactly once by shared factory")
        expected_midi = 1 if product in MIDI_PRODUCTS else 0
        if text.count("makeCanonicalMidiSessionPrompt()") != expected_midi:
            errors.append(f"{product}: unexpected MIDI shared-factory count")
        for ident in ROUTING_IDS + MIDI_IDS:
            if ident in text:
                errors.append(f"{product}: locally reconstructs shared control {ident}")

    literal_ellipsis = re.compile(r'"[^"\r\n]*(?:\.\.\.|…)[^"\r\n]*"')
    for root in ACTIVE_TEXT_ROOTS:
        for path in root.rglob("*"):
            if path.suffix not in {".h", ".cpp"} or "Testing" in path.parts:
                continue
            for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
                if literal_ellipsis.search(line):
                    errors.append(
                        f"{path.relative_to(ROOT).as_posix()}:{number}: visible string contains ellipsis")


def one(directory: Path, pattern: str) -> dict:
    found = list(directory.glob(pattern))
    if len(found) != 1:
        raise ValueError(f"{directory}: expected one {pattern}, found {len(found)}")
    return json.loads(found[0].read_text(encoding="utf-8"))


def visible_geometry(payload: dict, ids: list[str]) -> list[tuple[str, int, int, int, int]]:
    regions = {str(item.get("id")): item for item in payload.get("regions", [])
               if item.get("visible", True)}
    result: list[tuple[str, int, int, int, int]] = []
    for ident in ids:
        item = regions.get(ident)
        if item is None:
            raise ValueError(f"{payload.get('profile')}: missing {ident}")
        result.append((ident, *(int(item[key]) for key in ("x", "y", "width", "height"))))
    return result


def evidence_contract(evidence: Path, errors: list[str]) -> dict:
    measured: dict[str, dict] = {}
    routing_reference = None
    midi_reference = None
    for product in SIMPLE_DEFINITIONS:
        directory = evidence / product
        try:
            routing = visible_geometry(one(directory, "*-light-routing-prompt.geometry.json"),
                                       ROUTING_IDS)
            measured.setdefault(product, {})["routing"] = routing
            if routing_reference is None:
                routing_reference = routing
            elif routing != routing_reference:
                errors.append(f"{product}: ROUTING live geometry diverges from family reference")
            if product in MIDI_PRODUCTS:
                midi = visible_geometry(
                    one(directory, "*-light-main-midi-control-prompt.geometry.json"), MIDI_IDS)
                measured[product]["midi"] = midi
                if midi_reference is None:
                    midi_reference = midi
                elif midi != midi_reference:
                    errors.append(f"{product}: MIDI live geometry diverges from family reference")
        except (OSError, json.JSONDecodeError, ValueError) as error:
            errors.append(str(error))
    return measured


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("evidence", type=Path, nargs="?")
    parser.add_argument("--report", type=Path)
    parser.add_argument(
        "--require-evidence", action="store_true",
        help="release mode: fail unless live geometry evidence is supplied")
    args = parser.parse_args()
    errors: list[str] = []
    source_contract(errors)
    if args.require_evidence and args.evidence is None:
        errors.append("live geometry evidence is required in release mode")
    measured = evidence_contract(args.evidence, errors) if args.evidence else {}
    report = {"schema": 1,
              "mode": "live-equivalence" if args.evidence else "source-ownership-only",
              "evidenceRequired": args.require_evidence,
              "evidence": str(args.evidence) if args.evidence else None,
              "passed": not errors, "measured": measured, "errors": errors}
    if args.report:
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(json.dumps(report, indent=2), encoding="utf-8")
    print(json.dumps(report, indent=2))
    return 0 if not errors else 1


if __name__ == "__main__":
    sys.exit(main())
