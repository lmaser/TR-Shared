#!/usr/bin/env python3
"""Audit every geometry snapshot below a directory and report rule coverage."""

from __future__ import annotations

import argparse
import json
import subprocess
import sys
from pathlib import Path


HERE = Path(__file__).resolve().parent
AUDITOR = HERE / "tr_ui_geometry_audit.py"


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("directory", type=Path)
    parser.add_argument("--report", type=Path)
    parser.add_argument("--require-declared-rules", action="store_true")
    args = parser.parse_args()

    snapshots = sorted(args.directory.rglob("*.geometry.json"))
    failures: list[dict[str, object]] = []
    profiles: dict[str, int] = {}
    declared = 0
    for snapshot in snapshots:
        payload = json.loads(snapshot.read_text(encoding="utf-8"))
        profile = str(payload.get("profile", ""))
        profiles[profile] = profiles.get(profile, 0) + 1
        rules = payload.get("rules", [])
        if rules:
            declared += 1
        elif args.require_declared_rules:
            failures.append({"snapshot": str(snapshot),
                             "errors": ["snapshot declares no geometry rules"]})
            continue
        result = subprocess.run([sys.executable, str(AUDITOR), str(snapshot)],
                                capture_output=True, text=True)
        if result.returncode:
            failures.append({"snapshot": str(snapshot),
                             "errors": json.loads(result.stdout).get("errors", [])})

    report = {
        "directory": str(args.directory),
        "snapshots": len(snapshots),
        "passed": len(snapshots) - len(failures),
        "failed": len(failures),
        "declared_rule_snapshots": declared,
        "legacy_profile_snapshots": len(snapshots) - declared,
        "profiles": profiles,
        "failures": failures,
    }
    if args.report:
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(json.dumps(report, indent=2), encoding="utf-8")
    print(json.dumps(report, indent=2))
    return 0 if not failures and snapshots else 1


if __name__ == "__main__":
    sys.exit(main())
