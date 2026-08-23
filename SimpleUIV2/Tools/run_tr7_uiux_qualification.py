#!/usr/bin/env python3
"""Reproducible UI/UX qualification for the eight TR UIV2 plugins."""

from __future__ import annotations

import argparse
import json
import os
import subprocess
import sys
import time
from datetime import datetime
from pathlib import Path


ROOT = Path(__file__).resolve().parents[3]
TOOLS = ROOT / "TR-Shared/SimpleUIV2/Tools"

PRODUCTS = {
    "ECHO": {
        "definition": ROOT / "ECHO-TR/Tests/Builds/Release/EchoUiDefinitionProbe.exe",
        "render": ROOT / "ECHO-TR/Tests/Builds/Release/EchoFamilyRenderProbe.exe",
        "smoke": ROOT / "ECHO-TR/Tests/Builds/Release/EchoModulationSmokeProbe.exe",
        "profile": "simple",
    },
    "GRA": {
        "definition": ROOT / "GRA-TR/Tests/Builds/Release/GraUiDefinitionProbe.exe",
        "render": ROOT / "GRA-TR/Tests/Builds/Release/GraFamilyRenderProbe.exe",
        "smoke": ROOT / "GRA-TR/Tests/Builds/Release/GraModulationSmokeProbe.exe",
        "profile": "simple",
    },
    "DISP": {
        "definition": ROOT / "DISP-TR/Tests/Builds/Release/DispUiDefinitionProbe.exe",
        "render": ROOT / "DISP-TR/Tests/Builds/Release/DispFamilyRenderProbe.exe",
        "smoke": ROOT / "DISP-TR/Tests/Builds/Release/DispModulationSmokeProbe.exe",
        "profile": "simple",
    },
    "FREQ": {
        "definition": ROOT / "FREQ-TR/Tests/Builds/Release/FreqUiDefinitionProbe.exe",
        "render": ROOT / "FREQ-TR/Tests/Builds/Release/FreqFamilyRenderProbe.exe",
        "smoke": ROOT / "FREQ-TR/Tests/Builds/Release/FreqModulationSmokeProbe.exe",
        "profile": "simple",
    },
    "STRE": {
        "definition": ROOT / "STRE-TR/Tests/Builds/Release/StreUiDefinitionProbe.exe",
        "render": ROOT / "STRE-TR/Tests/Builds/Release/StreFamilyRenderProbe.exe",
        "smoke": ROOT / "STRE-TR/Tests/Builds/Release/StreModulationSmokeProbe.exe",
        "profile": "simple",
    },
    "CAB": {
        "definition": ROOT / "CAB-TR/Builds/Contract/CabUiV2DefinitionProbe.exe",
        "render": ROOT / "CAB-TR/Tools/Builds/Release/CabEditorRenderProbe.exe",
        "smoke": ROOT / "CAB-TR/Tests/Builds/Release/CabModulationSmokeProbe.exe",
        "profile": "loader",
    },
    "SAT": {
        "definition": ROOT / "SAT-TR/Builds/Contract/SatUiV2DefinitionProbe.exe",
        "render": ROOT / "SAT-TR/tools/Builds/Release/SatEditorRenderProbe.exe",
        "smoke": ROOT / "SAT-TR/Tests/Builds/Release/SatModulationSmokeProbe.exe",
        "profile": "loader",
    },
    "EQ": {
        "definition": ROOT / "EQ-TR/Tests/Builds/VisualStudio2022/x64/Release/ConsoleApp/EQ-TR-DSP-Tests.exe",
        "definition_args": ["--mx3-modulation-only"],
        "render": ROOT / "EQ-TR/Tests/Builds/VisualStudio2022/x64/Release/ConsoleApp/EQ-TR-DSP-Tests.exe",
        "render_args": ["--render-mx3-ui"],
        "smoke": ROOT / "EQ-TR/Tests/Builds/VisualStudio2022/x64/Release/ConsoleApp/EQ-TR-DSP-Tests.exe",
        "smoke_args": ["--mx3-modulation-only"],
        "profile": "eq",
    },
}

STATIC_GATES = {
    "family-geometry-fixtures": TOOLS / "audit_family_geometry.py",
    "simple-baseline": TOOLS / "audit_simple_v2_baseline.py",
    "loader-contract": ROOT / "TR-Shared/LoaderUIV2/Tools/audit_loader_ui_v2_contract.py",
    "shared-control-consistency": TOOLS / "audit_shared_control_consistency.py",
    "family-control-equivalence": TOOLS / "audit_family_control_equivalence.py",
    "ui-architecture-boundaries": TOOLS / "audit_ui_architecture_boundaries.py",
}

REQUIRED_PROFILES = {
    "simple": {"simple-main", "simple-io", "macro-panel-simple", "matrix-wide", "detail"},
    "loader": {"loader-main", "loader-io", "macro-panel-loader", "matrix-wide", "detail"},
    "eq": {"eq-minimum", "eq-base", "eq-maximum", "macro-panel-eq",
           "matrix-1040x680", "sources-analysis", "sources-random", "sources-midi"},
}


def execute(name: str, command: list[str], logs: Path, cwd: Path = ROOT,
            env: dict[str, str] | None = None) -> dict:
    started = datetime.now()
    result = None
    for attempt in range(12):
        try:
            result = subprocess.run(command, cwd=cwd, text=True,
                                    capture_output=True, env=env)
            break
        except PermissionError as error:
            if getattr(error, "winerror", None) != 32 or attempt == 11:
                raise
            time.sleep(0.25 * (attempt + 1))
    assert result is not None
    output = (result.stdout or "") + (result.stderr or "")
    log = logs / f"{name}.log"
    log.write_text(output, encoding="utf-8")
    return {
        "name": name,
        "command": subprocess.list2cmdline(command),
        "passed": result.returncode == 0,
        "exitCode": result.returncode,
        "seconds": round((datetime.now() - started).total_seconds(), 3),
        "log": str(log),
        "tail": output.strip().splitlines()[-1] if output.strip() else "",
    }


def visible_profiles(directory: Path) -> tuple[int, set[str], list[str]]:
    profiles: set[str] = set()
    errors: list[str] = []
    snapshots = 0
    for path in directory.rglob("*.geometry.json"):
        try:
            payload = json.loads(path.read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError) as error:
            errors.append(f"{path}: {error}")
            continue
        if payload.get("schema") != 1 or "regions" not in payload:
            continue
        snapshots += 1
        profiles.add(str(payload.get("profile", "")))
        if not payload.get("rules"):
            errors.append(f"{path}: no declared geometry rules")
    return snapshots, profiles, errors


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--evidence", type=Path, default=ROOT / "TestEvidence" /
                        ("TR7-UIUX-Qualification-" + datetime.now().strftime("%Y%m%d-%H%M%S")))
    parser.add_argument("--skip-renders", action="store_true")
    args = parser.parse_args()
    evidence = args.evidence.resolve()
    logs = evidence / "logs"
    logs.mkdir(parents=True, exist_ok=True)

    results: list[dict] = []
    errors: list[str] = []
    for name, script in STATIC_GATES.items():
        results.append(execute(name, [sys.executable, str(script)], logs))

    for product, spec in PRODUCTS.items():
        for kind in ("definition", "render", "smoke"):
            executable = Path(spec[kind])
            if not executable.exists():
                errors.append(f"{product} {kind}: missing executable {executable}")
                continue
            if kind == "render" and args.skip_renders:
                continue
            command = [str(executable), *spec.get(f"{kind}_args", [])]
            if kind == "render":
                command.append(str(evidence / product))
            environment = None
            if product == "EQ" and kind == "definition":
                environment = os.environ.copy()
                environment["TR_UI_GEOMETRY_OUTPUT"] = str(evidence / product)
            results.append(execute(f"{product.lower()}-{kind}", command, logs,
                                   env=environment))

    if not args.skip_renders:
        for product, spec in PRODUCTS.items():
            directory = evidence / product
            snapshots, profiles, geometry_errors = visible_profiles(directory)
            errors.extend(geometry_errors)
            missing = REQUIRED_PROFILES[str(spec["profile"])] - profiles
            if product == "SAT" and "curve-editor-waveshape" not in profiles:
                missing = set(missing)
                missing.add("curve-editor-waveshape")
            if missing:
                errors.append(f"{product}: missing profiles {sorted(missing)}")
            report = directory / "strict-geometry-report.json"
            results.append(execute(
                f"{product.lower()}-strict-geometry",
                [sys.executable, str(TOOLS / "audit_geometry_tree.py"), str(directory),
                 "--require-declared-rules", "--report", str(report)], logs))
            if snapshots == 0:
                errors.append(f"{product}: no live geometry snapshots")

        semantics = evidence / "simple-family-semantics.json"
        results.append(execute(
            "simple-family-semantics",
            [sys.executable, str(TOOLS / "audit_simple_family_semantics.py"),
             str(evidence), "--report", str(semantics)], logs))
        equivalence = evidence / "family-control-equivalence.json"
        results.append(execute(
            "family-control-equivalence-live",
            [sys.executable, str(TOOLS / "audit_family_control_equivalence.py"),
             str(evidence), "--require-evidence",
             "--report", str(equivalence)], logs))

    for result in results:
        if not result["passed"]:
            errors.append(f"{result['name']}: exit {result['exitCode']} ({result['log']})")

    summary = {
        "schema": 1,
        "workspace": str(ROOT),
        "evidence": str(evidence),
        "passed": not errors,
        "products": list(PRODUCTS),
        "results": results,
        "errors": errors,
    }
    (evidence / "tr7-uiux-qualification.json").write_text(
        json.dumps(summary, indent=2), encoding="utf-8")
    print(json.dumps({"passed": summary["passed"], "checks": len(results),
                      "errors": errors, "evidence": str(evidence)}, indent=2))
    return 0 if summary["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
