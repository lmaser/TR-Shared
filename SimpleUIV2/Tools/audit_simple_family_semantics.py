#!/usr/bin/env python3
"""Audit visible order and plugin-specific contracts across the five simple UIs."""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path


EXPECTED_MACROS = {
    "ECHO": ["macro-time", "macro-feedback", "macro-replicate", "macro-mix"],
    "GRA": ["macro-time", "macro-pitch", "macro-scan", "macro-mix"],
    "DISP": ["macro-frequency", "macro-stages", "macro-feedback", "macro-mix"],
    "FREQ": ["macro-frequency", "macro-engine", "macro-feedback", "macro-mix"],
    "STRE": ["macro-amount", "macro-pitch", "macro-window", "macro-mix"],
}

EXPECTED_MAIN_PREFIX = {
    "ECHO": ["engine-control", "mod-control", "jitter-control", "duck-control", "mode-control"],
    "GRA": ["mod-control", "smooth-control", "jitter-control", "style-control", "reverse-control"],
    "DISP": ["series-control", "shape-control", "mod-control", "jitter-control", "alternate-control"],
    "FREQ": ["mod-control", "harm-control", "engine-bias-control", "engine-focus-control", "comb-control"],
    "STRE": ["engine-control", "jitter-control", "style-control", "reverse-control"],
}

COMMON_IO = [
    "input-control", "output-control", "pan-control", "mix-mode-control",
    "lim-mode-control", "lim-quality-control", "lim-threshold-control",
]


def visible(payload: dict) -> dict[str, dict]:
    return {str(item["id"]): item for item in payload.get("regions", [])
            if item.get("visible", True)}


def ordered(ids: list[str], regions: dict[str, dict]) -> list[str]:
    return sorted((ident for ident in ids if ident in regions),
                  key=lambda ident: (int(regions[ident]["y"]), int(regions[ident]["x"])))


def one(directory: Path, pattern: str) -> dict:
    found = list(directory.glob(pattern))
    if len(found) != 1:
        raise ValueError(f"{directory}: expected one {pattern}, found {len(found)}")
    return json.loads(found[0].read_text(encoding="utf-8"))


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("evidence", type=Path)
    parser.add_argument("--report", type=Path)
    args = parser.parse_args()
    errors: list[str] = []
    result: dict[str, dict] = {}

    for plugin in EXPECTED_MACROS:
        directory = args.evidence / plugin
        main_payload = one(directory, "*-light-main-100.geometry.json")
        io_payload = one(directory, "*-light-io-100.geometry.json")
        main_regions, io_regions = visible(main_payload), visible(io_payload)

        macros = ordered(EXPECTED_MACROS[plugin], main_regions)
        if macros != EXPECTED_MACROS[plugin]:
            errors.append(f"{plugin}: macro order {macros}")

        main_prefix = ordered(EXPECTED_MAIN_PREFIX[plugin], main_regions)
        if main_prefix != EXPECTED_MAIN_PREFIX[plugin]:
            errors.append(f"{plugin}: MAIN prefix order {main_prefix}")

        io_order = ordered(COMMON_IO, io_regions)
        if io_order != COMMON_IO:
            errors.append(f"{plugin}: common I/O order {io_order}")

        actions = ordered(["filter-options-action", "routing-options-action",
                           "latency-options-action"], io_regions)
        expected_actions = ["filter-options-action", "routing-options-action"]
        if plugin in {"FREQ", "STRE"}:
            expected_actions.append("latency-options-action")
        if actions != expected_actions:
            errors.append(f"{plugin}: fixed I/O actions {actions}")

        result[plugin] = {
            "macros": macros,
            "main_prefix": main_prefix,
            "io": io_order,
            "fixed_actions": actions,
        }

    gra = visible(one(args.evidence / "GRA", "*-light-main-100.geometry.json"))
    if not all(ident in gra for ident in ("auto-control", "trigger-control")):
        errors.append("GRA: AUTO/TRIGGER signature pair incomplete")
    disp = visible(one(args.evidence / "DISP", "*-light-main-100.geometry.json"))
    if "reverse-control" in disp:
        errors.append("DISP: retired Reverse control is visible")
    freq = visible(one(args.evidence / "FREQ", "*-light-main-100.geometry.json"))
    if "mod-control-inline-toggle" not in freq:
        errors.append("FREQ: HARM inline toggle is missing from MOD")

    report = {"evidence": str(args.evidence), "passed": not errors,
              "plugins": result, "errors": errors}
    if args.report:
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(json.dumps(report, indent=2), encoding="utf-8")
    print(json.dumps(report, indent=2))
    return 0 if not errors else 1


if __name__ == "__main__":
    sys.exit(main())
