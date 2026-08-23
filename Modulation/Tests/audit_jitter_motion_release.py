#!/usr/bin/env python3
"""Fail-closed release audit for native Jitter/Variation MATRIX parity."""

from __future__ import annotations

import argparse
import csv
import hashlib
import json
from dataclasses import asdict, dataclass
from pathlib import Path


PRODUCTS = {
    "CAB-TR": ("Variation", "CabModulationConfig.cpp"),
    "SAT-TR": ("Instability", "SatModulationConfig.cpp"),
    "FREQ-TR": ("Jitter", "FreqModulationConfig.cpp"),
    "STRE-TR": ("Jitter", "StreModulationConfig.cpp"),
    "GRA-TR": ("Jitter", "GraModulationConfig.cpp"),
    "ECHO-TR": ("Jitter", "EchoMacroModulationConfig.cpp"),
    "DISP-TR": ("Jitter", "DispModulationConfig.cpp"),
}


@dataclass
class Result:
    product: str
    native_control: str
    status: str
    recipe: bool
    preset_round_trip: bool
    statistical: bool
    host_matrix: bool
    automation: bool
    sustained: bool
    pluginval: bool
    preset_sha256: str
    reason: str


def read_rows(path: Path) -> list[dict[str, str]]:
    if not path.is_file() or path.stat().st_size == 0:
        return []
    with path.open(newline="", encoding="utf-8-sig") as stream:
        return list(csv.DictReader(stream))


def all_one(rows: list[dict[str, str]], columns: list[str]) -> bool:
    if not rows:
        return False
    if any(column not in rows[0] for column in columns):
        return False
    for row in rows:
        for column in columns:
            if row[column] not in {"1", "1.0"}:
                return False
    return True


def audit(root: Path, evidence: Path, product: str, control: str,
          recipe_file: str | None) -> Result:
    product_evidence = evidence / product
    recipe = False
    if recipe_file:
        matches = list((root / product / "Source" / "Modulation").glob(recipe_file))
        recipe_text = matches[0].read_text(encoding="utf-8", errors="replace") if matches else ""
        recipe = any(name in recipe_text for name in (
            "makeJitterParityRecipe", "makeVariationParityRecipe",
            "makeInstabilityParityRecipe"))

    verification = read_rows(product_evidence / "preset-verification.csv")
    preset_files = list(product_evidence.glob("*.trpreset"))
    preset_round_trip = (
        len(verification) == 1
        and any(verification[0].get(column) == "0" for column in (
            "native_jitter", "native_instability"))
        and verification[0].get("macro_1") == "1"
        and verification[0].get("round_trip") == "1"
        and int(verification[0].get("route_count", "0")) > 0
        and len(preset_files) == 1
    )

    if product in {"CAB-TR", "STRE-TR", "GRA-TR"}:
        host = read_rows(product_evidence / "host-matrix.csv")
        automation_rows = read_rows(product_evidence / "automation-matrix.csv")
        expected = 12 if product == "CAB-TR" else 48
        statistical = len(host) == expected and all_one(host, ["passed"])
        host_matrix = statistical
        automation = len(automation_rows) == expected and all_one(automation_rows, ["passed"])
    elif product == "SAT-TR":
        host = read_rows(product_evidence / "instability-host-matrix.csv")
        automation_rows = read_rows(product_evidence / "instability-automation.csv")
        models = read_rows(product_evidence / "instability-model-matrix.csv")
        cpu = read_rows(product_evidence / "cpu-pdc.csv")
        statistical = (len(host) == 12 and all_one(host, ["passed"])
                       and len(models) == 21 and all_one(models, ["finite", "passed"])
                       and len(cpu) == 9 and all_one(cpu, ["hash_equal", "passed"]))
        host_matrix = statistical
        automation = len(automation_rows) == 12 and all_one(automation_rows, ["passed"])
    else:
        qualification = read_rows(product_evidence / "qualification.csv")
        statistical = all_one(qualification, ["rms_gate", "correlation_gate", "psd_gate", "gate2_statistical"])
        host = read_rows(product_evidence / "host-matrix.csv")
        host_matrix = all_one(host, ["feedback_invariant"])
        automation_rows = read_rows(product_evidence / "automation.csv")
        automation = all_one(automation_rows, ["feedback_invariant"])

    sustained_required = product == "DISP-TR"
    sustained_rows = read_rows(product_evidence / "long-run.csv")
    sustained = (not sustained_required) or all_one(sustained_rows, ["feedback_invariant"])

    pluginval_rows = read_rows(evidence / "Pluginval" / "pluginval-summary.csv")
    pluginval = any(row.get("product") == product and row.get("result") == "PASS"
                    and (evidence / "Pluginval" / row.get("log", "")).is_file()
                    and "SUCCESS" in (evidence / "Pluginval" / row.get("log", ""))
                        .read_text(encoding="utf-8", errors="replace")
                    for row in pluginval_rows)

    digest = ""
    if len(preset_files) == 1:
        digest = hashlib.sha256(preset_files[0].read_bytes()).hexdigest()

    checks = [recipe, preset_round_trip, statistical, host_matrix, automation,
              sustained, pluginval]
    status = "PASS" if all(checks) else "NO-GO"
    missing = []
    labels = ["parity recipe", "preset round-trip", "statistical parity",
              "host matrix", "automation", "sustained run", "pluginval"]
    for label, ok in zip(labels, checks):
        if not ok:
            missing.append(label)
    reason = "all release gates passed" if not missing else "missing: " + ", ".join(missing)
    return Result(product, control, status, recipe, preset_round_trip, statistical,
                  host_matrix, automation, sustained, pluginval, digest, reason)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", type=Path, required=True)
    parser.add_argument("--evidence", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()

    results = [audit(args.root, args.evidence, product, control, recipe)
               for product, (control, recipe) in PRODUCTS.items()]
    args.output.mkdir(parents=True, exist_ok=True)

    csv_path = args.output / "release-gate.csv"
    with csv_path.open("w", newline="", encoding="utf-8") as stream:
        writer = csv.DictWriter(stream, fieldnames=list(asdict(results[0]).keys()))
        writer.writeheader()
        writer.writerows(asdict(result) for result in results)
    (args.output / "release-gate.json").write_text(
        json.dumps([asdict(result) for result in results], indent=2) + "\n",
        encoding="utf-8")

    for result in results:
        print(f"{result.product}: {result.status} - {result.reason}")
    return 0 if all(result.status == "PASS" for result in results) else 1


if __name__ == "__main__":
    raise SystemExit(main())
