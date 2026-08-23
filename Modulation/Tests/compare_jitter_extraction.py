#!/usr/bin/env python3
"""Compare native lanes before and after extracting the shared Jitter kernel."""

from __future__ import annotations

import argparse
import csv
from pathlib import Path

import numpy as np


def compare(reference_root: Path, candidate_root: Path, output_file: Path) -> int:
    fields = ["product", "file", "lane", "samples", "different_samples",
              "max_abs_delta", "bit_exact", "epsilon_2e-6"]
    failures = 0
    with output_file.open("w", newline="", encoding="utf-8") as handle:
        writer = csv.DictWriter(handle, fieldnames=fields)
        writer.writeheader()
        for product in ("FREQ-TR", "ECHO-TR", "DISP-TR"):
            reference_dir = reference_root / product
            candidate_dir = candidate_root / product
            with (reference_dir / "control-manifest.csv").open(
                    newline="", encoding="utf-8") as manifest:
                rows = list(csv.DictReader(manifest))
            for row in rows:
                name = row["file"]
                reference = np.fromfile(reference_dir / name, dtype="<f4")
                candidate = np.fromfile(candidate_dir / name, dtype="<f4")
                if reference.shape != candidate.shape or len(reference) % 4:
                    raise RuntimeError(f"Trace shape mismatch: {product}/{name}")
                reference = reference.reshape((-1, 4))
                candidate = candidate.reshape((-1, 4))
                for lane in range(2):
                    reference_lane = reference[:, lane]
                    candidate_lane = candidate[:, lane]
                    different = int(np.count_nonzero(
                        reference_lane.view("<u4") != candidate_lane.view("<u4")))
                    delta = np.abs(reference_lane.astype(np.float64)
                                   - candidate_lane.astype(np.float64))
                    max_abs = float(np.max(delta)) if len(delta) else 0.0
                    bit_exact = different == 0
                    epsilon_gate = max_abs <= 2.0e-6
                    failures += 0 if epsilon_gate else 1
                    writer.writerow({
                        "product": product,
                        "file": name,
                        "lane": lane + 1,
                        "samples": len(reference_lane),
                        "different_samples": different,
                        "max_abs_delta": f"{max_abs:.9g}",
                        "bit_exact": int(bit_exact),
                        "epsilon_2e-6": "PASS" if epsilon_gate else "FAIL",
                    })
    return failures


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("reference_root", type=Path)
    parser.add_argument("candidate_root", type=Path)
    parser.add_argument("output_csv", type=Path)
    args = parser.parse_args()
    failures = compare(args.reference_root, args.candidate_root, args.output_csv)
    print(f"Jitter extraction comparison: {failures} epsilon failures; "
          f"report={args.output_csv}")
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
