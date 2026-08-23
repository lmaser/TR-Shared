#!/usr/bin/env python3
"""Build, exercise and audit the complete TR UI geometry matrix."""

from __future__ import annotations

import argparse
import importlib.util
import json
import os
import struct
import subprocess
import sys
from datetime import datetime
from pathlib import Path


ROOT = Path(__file__).resolve().parents[3]
TOOLS = ROOT / "TR-Shared" / "SimpleUIV2" / "Tools"

SIMPLE_PROBES = {
    "ECHO": ROOT / "ECHO-TR/Tests/Builds/Release/EchoFamilyRenderProbe.exe",
    "DISP": ROOT / "DISP-TR/Tests/Builds/Release/DispFamilyRenderProbe.exe",
    "FREQ": ROOT / "FREQ-TR/Tests/Builds/Release/FreqFamilyRenderProbe.exe",
    "GRA": ROOT / "GRA-TR/Tests/Builds/Release/GraFamilyRenderProbe.exe",
    "STRE": ROOT / "STRE-TR/Tests/Builds/Release/StreFamilyRenderProbe.exe",
}
LOADER_PROBES = {
    "CAB": ROOT / "CAB-TR/Tools/Builds/Release/CabEditorRenderProbe.exe",
    "SAT": ROOT / "SAT-TR/tools/Builds/Release/SatEditorRenderProbe.exe",
}
ECHO_EDITOR = ROOT / "ECHO-TR/Tests/Builds/Release/EchoEditorRenderProbe.exe"
EQ_TESTS = ROOT / "EQ-TR/Tests/Builds/VisualStudio2022/x64/Release/ConsoleApp/EQ-TR-DSP-Tests.exe"

PRODUCT_SHARED_CODE = [
    ROOT / "ECHO-TR/Builds/VisualStudio2022/ECHO-TR_SharedCode.vcxproj",
    ROOT / "DISP-TR/Builds/VisualStudio2022/DISP-TR_SharedCode.vcxproj",
    ROOT / "FREQ-TR/Builds/VisualStudio2022/FREQ-TR_SharedCode.vcxproj",
    ROOT / "GRA-TR/Builds/VisualStudio2022/GRA-TR_SharedCode.vcxproj",
    ROOT / "STRE-TR/Builds/VisualStudio2022/STRE-TR_SharedCode.vcxproj",
    ROOT / "CAB-TR/Builds/VisualStudio2022/CAB-TR_SharedCode.vcxproj",
    ROOT / "SAT-TR/Builds/VisualStudio2022/SAT-TR_SharedCode.vcxproj",
    ROOT / "EQ-TR/Builds/VisualStudio2022/EQ-TR_SharedCode.vcxproj",
]

BUILD_PROJECTS = PRODUCT_SHARED_CODE + [
    ROOT / "ECHO-TR/Tests/EchoFamilyRenderProbe.vcxproj",
    ROOT / "DISP-TR/Tests/DispFamilyRenderProbe.vcxproj",
    ROOT / "FREQ-TR/Tests/FreqFamilyRenderProbe.vcxproj",
    ROOT / "GRA-TR/Tests/GraFamilyRenderProbe.vcxproj",
    ROOT / "STRE-TR/Tests/StreFamilyRenderProbe.vcxproj",
    ROOT / "CAB-TR/Tools/CabEditorRenderProbe.vcxproj",
    ROOT / "SAT-TR/tools/SatEditorRenderProbe.vcxproj",
    ROOT / "ECHO-TR/Tests/EchoEditorRenderProbe.vcxproj",
    ROOT / "EQ-TR/Tests/Builds/VisualStudio2022/EQ-TR-DSP-Tests.sln",
]


def run(command: list[str], *, env: dict[str, str] | None = None) -> None:
    print("+", subprocess.list2cmdline(command), flush=True)
    subprocess.run(command, cwd=ROOT, env=env, check=True)


def find_msbuild() -> Path:
    vswhere = Path(os.environ.get("ProgramFiles(x86)", "C:/Program Files (x86)")) / \
        "Microsoft Visual Studio/Installer/vswhere.exe"
    result = subprocess.run(
        [str(vswhere), "-latest", "-products", "*", "-requires",
         "Microsoft.Component.MSBuild", "-find", "MSBuild\\**\\Bin\\MSBuild.exe"],
        check=True, capture_output=True, text=True)
    candidates = [Path(line.strip()) for line in result.stdout.splitlines() if line.strip()]
    if not candidates:
        raise RuntimeError("MSBuild was not found")
    return candidates[0]


def build_probes() -> None:
    msbuild = find_msbuild()
    for project in BUILD_PROJECTS:
        run([str(msbuild), str(project), "/m:1", "/p:Configuration=Release",
             "/p:Platform=x64", "/v:minimal"])


def exercise(evidence: Path) -> None:
    run([sys.executable, str(TOOLS / "audit_family_geometry.py")])
    for name, executable in SIMPLE_PROBES.items():
        run([str(executable), str(evidence / name)])
    for name, executable in LOADER_PROBES.items():
        run([str(executable), str(evidence / name)])
    run([str(ECHO_EDITOR), str(evidence / "ECHO-Editor")])
    eq_env = os.environ.copy()
    eq_env["TR_UI_GEOMETRY_OUTPUT"] = str(evidence / "EQ")
    run([str(EQ_TESTS), "--mx3-modulation-only"], env=eq_env)
    run([str(EQ_TESTS), "--render-mx3-ui", str(evidence / "EQ-Matrix")])


def load_auditor():
    path = TOOLS / "tr_ui_geometry_audit.py"
    spec = importlib.util.spec_from_file_location("tr_ui_geometry_audit", path)
    if spec is None or spec.loader is None:
        raise RuntimeError("Could not load the runtime geometry auditor")
    module = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = module
    spec.loader.exec_module(module)
    return module.Audit


def png_dimensions(path: Path) -> tuple[int, int]:
    with path.open("rb") as stream:
        if stream.read(8) != b"\x89PNG\r\n\x1a\n":
            raise ValueError(f"not a PNG: {path}")
        length = struct.unpack(">I", stream.read(4))[0]
        if stream.read(4) != b"IHDR" or length < 8:
            raise ValueError(f"missing PNG IHDR: {path}")
        return struct.unpack(">II", stream.read(8))


def require_png(path: Path, dimensions: tuple[int, int], errors: list[str]) -> None:
    if not path.exists():
        errors.append(f"missing capture: {path}")
        return
    measured = png_dimensions(path)
    if measured != dimensions:
        errors.append(f"{path}: expected {dimensions}, measured {measured}")


def audit_evidence(evidence: Path) -> dict:
    Audit = load_auditor()
    errors: list[str] = []
    reports: list[dict] = []
    profiles_by_dir: dict[str, list[str]] = {}
    for path in evidence.rglob("*.json"):
        try:
            payload = json.loads(path.read_text(encoding="utf-8"))
        except (json.JSONDecodeError, OSError):
            continue
        if payload.get("schema") != 1 or "regions" not in payload:
            continue
        if not payload.get("rules"):
            errors.append(f"{path}: no declared geometry rules")
        audit_errors = Audit(payload).run()
        reports.append({"path": str(path), "profile": payload.get("profile"),
                        "passed": not audit_errors, "errors": audit_errors})
        profiles_by_dir.setdefault(path.parent.name, []).append(str(payload.get("profile", "")))
        errors.extend(f"{path}: {error}" for error in audit_errors)

    required_profiles = {
        **{name: {"simple-main", "simple-io", "macro-panel-simple", "matrix-wide", "detail"}
           for name in SIMPLE_PROBES},
        **{name: {"loader-main", "loader-io", "macro-panel-loader", "matrix-wide", "detail"}
           for name in LOADER_PROBES},
        "EQ": {"eq-minimum", "eq-base", "eq-maximum", "macro-panel-eq", "matrix-wide"},
        "EQ-Matrix": {"matrix-1040x680", "sources-analysis", "sources-random",
                      "sources-midi", "curve-editor-matrix"},
        "ECHO-Editor": {"preset", "settings"},
    }
    required_profiles["SAT"].add("curve-editor-waveshape")
    for directory, required in required_profiles.items():
        measured = set(profiles_by_dir.get(directory, []))
        missing = sorted(required - measured)
        if missing:
            errors.append(f"{directory}: missing geometry profiles {missing}")

    simple_sizes = {"100": (448, 560), "125": (560, 700), "150": (672, 840)}
    for name in SIMPLE_PROBES:
        prefix = name.lower() + "-tr-light"
        for page in ("main", "io"):
            for scale, dimensions in simple_sizes.items():
                require_png(evidence / name / f"{prefix}-{page}-{scale}.png", dimensions, errors)
        routed = list((evidence / name).glob("*-control-prompt.geometry.json"))
        if not routed:
            errors.append(f"{name}: no visible routed prompt was exercised")
        for scale, dimensions in {"100": (648, 560), "125": (810, 700),
                                  "150": (972, 840)}.items():
            require_png(evidence / name / f"{prefix}-macros-{scale}.png", dimensions, errors)

    loader_sizes = {"100": (480, 560), "125": (600, 700), "150": (720, 840)}
    for name in LOADER_PROBES:
        for scale, dimensions in loader_sizes.items():
            main_name = f"{name}-TR-main.png" if scale == "100" else f"{name}-TR-main-{scale}.png"
            require_png(evidence / name / main_name, dimensions, errors)
            require_png(evidence / name / f"{name}-TR-io-{scale}.png", dimensions, errors)
        for scale, dimensions in {"100": (680, 560), "125": (850, 700),
                                  "150": (1020, 840)}.items():
            require_png(evidence / name / f"{name}-TR-macros-{scale}.png", dimensions, errors)
        for scale, dimensions in {"100": (1040, 680), "125": (1300, 850),
                                  "150": (1560, 1020)}.items():
            require_png(evidence / name / f"{name}-TR-matrix-{scale}.png", dimensions, errors)

    require_png(evidence / "SAT" / "SAT-TR-waveshape-editor-100.png",
                (1040, 680), errors)
    require_png(evidence / "SAT" / "SAT-TR-waveshape-editor-150.png",
                (1560, 1020), errors)
    wave_geometry = list((evidence / "SAT").glob("*waveshape-editor*.geometry.json"))
    if not wave_geometry:
        errors.append("SAT: WAVE SHAPE editor has no executable geometry snapshot")

    for name, dimensions in (("minimum", (865, 560)), ("base", (1040, 680)),
                             ("maximum", (1518, 900))):
        require_png(evidence / "EQ" / f"eq-{name}.png", dimensions, errors)
    # EQ opens at its minimum base size (865x560); the shared macro dock adds
    # 200 px without mutating that persisted base viewport.
    require_png(evidence / "EQ" / "eq-macros.png", (1065, 560), errors)

    summary = {"schema": 1, "evidence": str(evidence), "passed": not errors,
               "snapshots": len(reports), "reports": reports, "errors": errors}
    (evidence / "global-geometry-summary.json").write_text(
        json.dumps(summary, indent=2), encoding="utf-8")
    return summary


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--build", action="store_true", help="rebuild every probe first")
    parser.add_argument("--reuse-evidence", action="store_true",
                        help="audit an existing evidence directory without rerunning probes")
    parser.add_argument("--evidence", type=Path,
                        default=ROOT / "TestEvidence" /
                            ("GlobalGeometry-" + datetime.now().strftime("%Y%m%d-%H%M%S")))
    args = parser.parse_args()
    evidence = args.evidence.resolve()
    evidence.mkdir(parents=True, exist_ok=True)
    try:
        if args.build:
            build_probes()
        if not args.reuse_evidence:
            exercise(evidence)
        summary = audit_evidence(evidence)
    except (OSError, RuntimeError, subprocess.CalledProcessError) as error:
        print(f"Global geometry matrix failed before audit: {error}", file=sys.stderr)
        return 1
    if not summary["passed"]:
        print(json.dumps(summary["errors"], indent=2), file=sys.stderr)
        return 1
    print(f"Global geometry matrix passed: {summary['snapshots']} live snapshots; {evidence}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
