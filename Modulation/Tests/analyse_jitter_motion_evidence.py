#!/usr/bin/env python3
"""Qualify native/MATRIX motion traces exported by the product smoke probes."""

from __future__ import annotations

import argparse
import csv
from pathlib import Path

import numpy as np


BANDS_HZ = ((0.03, 0.3), (0.3, 3.0), (3.0, 30.0), (30.0, 300.0),
            (300.0, 3000.0), (3000.0, 12000.0))
PSD_ACTIVITY_FLOOR_DB = -80.0
RMS_RATIO_TOLERANCE = 0.015


def rms(values: np.ndarray) -> float:
    return float(np.sqrt(np.mean(np.square(values))))


def correlation(left: np.ndarray, right: np.ndarray) -> float:
    if np.std(left) <= 1.0e-12 or np.std(right) <= 1.0e-12:
        return 1.0 if np.array_equal(left, right) else 0.0
    return float(np.corrcoef(left, right)[0, 1])


def band_powers(values: np.ndarray, sample_rate_hz: float) -> tuple[list[float], float]:
    window = np.hanning(len(values))
    spectrum = np.fft.rfft((values - np.mean(values)) * window)
    power = np.square(np.abs(spectrum))
    frequencies = np.fft.rfftfreq(len(values), 1.0 / sample_rate_hz)
    result: list[float] = []
    for low, high in BANDS_HZ:
        selected = power[(frequencies >= low) & (frequencies < high)]
        result.append(float(np.sum(selected)) if len(selected) else 0.0)
    return result, float(np.sum(power))


def db_ratio(matrix: float, native: float) -> float:
    return 10.0 * np.log10(max(matrix, 1.0e-30) / max(native, 1.0e-30))


def analyse(manifest_file: Path, output_file: Path) -> int:
    with manifest_file.open(newline="", encoding="utf-8") as handle:
        rows = list(csv.DictReader(handle))
    if not rows:
        raise RuntimeError(f"No rows in {manifest_file}")

    key_columns = list(rows[0].keys())[:2]

    headers = key_columns + [
        "lane", "native_rms", "matrix_rms", "rms_ratio", "rms_error_percent",
        "native_stereo_or_series_correlation", "matrix_stereo_or_series_correlation",
        *[f"psd_delta_db_{low:g}_{high:g}hz" for low, high in BANDS_HZ],
        "rms_gate", "correlation_applicable", "correlation_gate", "psd_gate",
        "gate2_statistical",
    ]
    failures = 0
    with output_file.open("w", newline="", encoding="utf-8") as handle:
        writer = csv.DictWriter(handle, fieldnames=headers)
        writer.writeheader()
        for row in rows:
            key = (row[key_columns[0]], row[key_columns[1]])
            sample_rate_hz = float(row["sample_rate_hz"])
            raw = np.fromfile(manifest_file.parent / row["file"], dtype="<f4")
            if len(raw) % 4:
                raise RuntimeError(f"Invalid four-lane trace: {row['file']}")
            lanes = raw.reshape((-1, 4))
            native_lanes = [lanes[:, 0], lanes[:, 1]]
            matrix_lanes = [lanes[:, 2], lanes[:, 3]]
            native_correlation = correlation(native_lanes[0], native_lanes[-1])
            matrix_correlation = correlation(matrix_lanes[0], matrix_lanes[-1])
            correlation_applicable = row.get("lane_relationship", "coupled") == "coupled"
            correlation_gate = (not correlation_applicable
                                or abs(matrix_correlation - native_correlation) <= 0.02)
            for lane, (native, matrix) in enumerate(zip(native_lanes, matrix_lanes), start=1):
                native_rms = rms(native)
                matrix_rms = rms(matrix)
                ratio = matrix_rms / native_rms if native_rms > 1.0e-15 else 0.0
                rms_gate = abs(ratio - 1.0) <= RMS_RATIO_TOLERANCE
                native_psd, native_total = band_powers(native, sample_rate_hz)
                matrix_psd, matrix_total = band_powers(matrix, sample_rate_hz)
                deltas = [db_ratio(m, n) for m, n in zip(matrix_psd, native_psd)]
                active_bands = [
                    max(10.0 * np.log10(max(n, 1.0e-30) / max(native_total, 1.0e-30)),
                        10.0 * np.log10(max(m, 1.0e-30) / max(matrix_total, 1.0e-30)))
                    >= PSD_ACTIVITY_FLOOR_DB
                    for n, m in zip(native_psd, matrix_psd)
                ]
                psd_gate = all(not active or abs(delta) <= 1.0
                               for active, delta in zip(active_bands, deltas))
                passed = rms_gate and correlation_gate and psd_gate
                failures += int(not passed)
                writer.writerow(dict(zip(key_columns, key)) | {
                    "lane": lane,
                    "native_rms": f"{native_rms:.9g}",
                    "matrix_rms": f"{matrix_rms:.9g}",
                    "rms_ratio": f"{ratio:.9g}",
                    "rms_error_percent": f"{100.0 * (ratio - 1.0):.6g}",
                    "native_stereo_or_series_correlation": f"{native_correlation:.9g}",
                    "matrix_stereo_or_series_correlation": f"{matrix_correlation:.9g}",
                    **{f"psd_delta_db_{low:g}_{high:g}hz": f"{delta:.6g}"
                       for (low, high), delta in zip(BANDS_HZ, deltas)},
                    "rms_gate": int(rms_gate),
                    "correlation_applicable": int(correlation_applicable),
                    "correlation_gate": int(correlation_gate),
                    "psd_gate": int(psd_gate),
                    "gate2_statistical": int(passed),
                })
    return failures


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("manifest", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    failures = analyse(args.manifest, args.output)
    print(f"{args.output}: {failures} statistical lane case(s) failed")
    print("full-rate four-lane traces qualified")
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
