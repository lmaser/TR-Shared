#!/usr/bin/env python3
"""Capture or verify a reproducible TR UIV2 source/binary/visual baseline."""

from __future__ import annotations

import argparse
import hashlib
import json
import pathlib
import sys
from datetime import datetime, timezone


ROOT = pathlib.Path(__file__).resolve().parents[3]
SOURCE_ROOTS = (
    "TR-Shared/SimpleUIV2",
    "TR-Shared/LoaderUIV2",
    "TR-Shared/SpecialistUIV2",
    "TR-Shared/Modulation/UI",
    "TR-Shared/Curves/UI",
    "ECHO-TR/Source/UIV2",
    "DISP-TR/Source/UIV2",
    "FREQ-TR/Source/UIV2",
    "GRA-TR/Source/UIV2",
    "STRE-TR/Source/UIV2",
    "SAT-TR/Source/UIV2",
    "CAB-TR/Source/UIV2",
    "EQ-TR/Source/UI",
)
EXTRA_SOURCES = (
    "EQ-TR/Source/PluginEditor.h",
    "EQ-TR/Source/PluginEditor.cpp",
)
EXCLUDED_PARTS = {"Tests", "Tools", "Baseline", "build", "Build", "Builds", "__pycache__"}


def digest(path: pathlib.Path) -> str:
    value = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            value.update(block)
    return value.hexdigest().upper()


def source_files() -> list[pathlib.Path]:
    result: set[pathlib.Path] = set()
    for item in SOURCE_ROOTS:
        root = ROOT / item
        if not root.exists():
            continue
        for path in root.rglob("*"):
            if path.suffix not in {".h", ".cpp"}:
                continue
            if any(part in EXCLUDED_PARTS for part in path.relative_to(root).parts):
                continue
            result.add(path)
    result.update(ROOT / item for item in EXTRA_SOURCES if (ROOT / item).exists())
    return sorted(result)


def relative_or_absolute(path: pathlib.Path) -> str:
    try:
        return path.resolve().relative_to(ROOT.resolve()).as_posix()
    except ValueError:
        return str(path.resolve())


def capture(release_manifest: pathlib.Path, evidence: pathlib.Path,
            atlas: pathlib.Path) -> dict:
    sources = {
        relative_or_absolute(path): {"bytes": path.stat().st_size, "sha256": digest(path)}
        for path in source_files()
    }
    aggregate = hashlib.sha256()
    for path, item in sources.items():
        aggregate.update(path.encode("utf-8"))
        aggregate.update(item["sha256"].encode("ascii"))

    release = json.loads(release_manifest.read_text(encoding="utf-8-sig"))
    binaries: dict[str, dict] = {}
    for item in release:
        binary = pathlib.Path(item["stagedBinary"])
        binary_sha = digest(binary)
        declared_sha = str(item["sha256"]).upper()
        if binary_sha != declared_sha:
            raise ValueError(
                f"binary hash mismatch for {item['plugin']}: {binary_sha} != {declared_sha}"
            )
        binaries[item["plugin"]] = {
            "path": relative_or_absolute(binary),
            "bytes": binary.stat().st_size,
            "sha256": binary_sha,
            "releaseManifestSha256": declared_sha,
        }

    qualification = evidence / "tr7-uiux-qualification.json"
    if not qualification.exists():
        raise FileNotFoundError(f"missing qualification summary: {qualification}")
    qualification_payload = json.loads(qualification.read_text(encoding="utf-8"))
    if not qualification_payload.get("passed"):
        raise ValueError(f"qualification did not pass: {qualification}")
    geometry = sorted(evidence.rglob("*.geometry.json"))
    images = sorted(path for pattern in ("*.png", "*.jpg", "*.jpeg")
                    for path in evidence.rglob(pattern))

    return {
        "schema": 1,
        "capturedUtc": datetime.now(timezone.utc).isoformat(),
        "workspace": str(ROOT),
        "sources": {
            "count": len(sources),
            "aggregateSha256": aggregate.hexdigest().upper(),
            "files": sources,
        },
        "release": {
            "manifest": relative_or_absolute(release_manifest),
            "manifestSha256": digest(release_manifest),
            "binaries": binaries,
        },
        "visualEvidence": {
            "directory": relative_or_absolute(evidence),
            "qualificationPassed": bool(qualification_payload.get("passed")),
            "qualificationSha256": digest(qualification),
            "geometrySnapshots": len(geometry),
            "images": len(images),
            "atlas": relative_or_absolute(atlas),
            "atlasSha256": digest(atlas),
        },
    }


def comparable(payload: dict) -> dict:
    value = json.loads(json.dumps(payload))
    value.pop("capturedUtc", None)
    return value


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--release-manifest", type=pathlib.Path, required=True)
    parser.add_argument("--evidence", type=pathlib.Path, required=True)
    parser.add_argument("--atlas", type=pathlib.Path, required=True)
    parser.add_argument("--output", type=pathlib.Path, required=True)
    parser.add_argument("--verify", action="store_true")
    args = parser.parse_args()
    actual = capture(args.release_manifest, args.evidence, args.atlas)
    if args.verify:
        if not args.output.exists():
            print(f"UI BASELINE: FAIL\n  missing baseline: {args.output}")
            return 1
        expected = json.loads(args.output.read_text(encoding="utf-8"))
        if comparable(actual) != comparable(expected):
            print("UI BASELINE: FAIL (source/binary/visual drift)")
            return 1
        print("UI BASELINE: PASS (verified)")
        return 0
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(actual, indent=2) + "\n", encoding="utf-8")
    print("UI BASELINE: CAPTURED")
    print(f"  sources: {actual['sources']['count']}")
    print(f"  binaries: {len(actual['release']['binaries'])}")
    print(f"  geometry: {actual['visualEvidence']['geometrySnapshots']}")
    print(f"  images: {actual['visualEvidence']['images']}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
