#!/usr/bin/env python3
"""Run the complete read-only baseline audit for TR simple plugins."""

from __future__ import annotations

import argparse
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parents[3]
V2_DEFINITION_STEMS = {
    "FREQ-TR": "Freq", "DISP-TR": "Disp", "ECHO-TR": "Echo",
    "GRA-TR": "Gra", "STRE-TR": "Stre",
}


def uses_v2(plugin: str) -> bool:
    stem = V2_DEFINITION_STEMS[plugin]
    return (ROOT / plugin / "Source" / "UIV2" / f"{stem}UiDefinition.cpp").exists()


def run(label: str, command: list[str]) -> bool:
    print(f"\n== {label} ==")
    result = subprocess.run(command, cwd=ROOT)
    if result.returncode != 0:
        print(f"FAILED: {label}")
        return False
    print(f"OK: {label}")
    return True


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--plugin",
        action="append",
        choices=("FREQ-TR", "DISP-TR", "ECHO-TR", "GRA-TR", "STRE-TR"),
        help="Run the baseline audit for one plugin; repeat as needed",
    )
    args = parser.parse_args()
    python = sys.executable
    all_plugins = ("FREQ-TR", "DISP-TR", "ECHO-TR", "GRA-TR", "STRE-TR")
    selected = tuple(args.plugin or all_plugins)
    plugin_args = [item for plugin in selected for item in ("--plugin", plugin)]
    legacy = tuple(
        plugin for plugin in selected
        if not uses_v2(plugin) and (ROOT / plugin / "Source" / "PluginEditor.cpp").exists()
    )
    legacy_args = [item for plugin in legacy for item in ("--plugin", plugin)]
    checks = [
        (
            "generated parameter/capability baseline",
            [python, str(Path(__file__).with_name("generate_simple_parameter_manifest.py")), "--check", *plugin_args],
        ),
        (
            "simple DSP contract",
            [python, str(ROOT / "TR-Shared" / "SimpleDSP" / "Tools" /
                         "audit_simple_dsp_contract.py"), *plugin_args],
        ),
        (
            "SimpleUIV2 shared contract",
            [python, str(Path(__file__).with_name("audit_simple_ui_v2_contract.py"))],
        ),
    ]
    if legacy:
        checks.insert(1, (
            "simple UI 1.4c contract",
            [python, str(ROOT / "TR-Shared" / "SimpleUI" / "audit_simple_ui_contract.py"), *legacy_args],
        ))
    return 0 if all(run(label, command) for label, command in checks) else 1


if __name__ == "__main__":
    raise SystemExit(main())
