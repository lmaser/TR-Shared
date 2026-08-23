#!/usr/bin/env python3
"""Analyse C2Q renders and build deterministic level-matched listening packs."""

from __future__ import annotations

import argparse
import csv
import hashlib
import math
import re
import shutil
import sys
from pathlib import Path


def load_dependencies(root: Path) -> None:
    sys.path.insert(0, str(root / "python-deps"))


def db(value: float) -> float:
    return 20.0 * math.log10(max(value, 1.0e-20))


def spectral_metrics(path: Path) -> dict[str, float | str]:
    import numpy as np
    import soundfile as sf

    audio, sample_rate = sf.read(path, always_2d=True, dtype="float64")
    mono = audio.mean(axis=1)
    start = int(1.25 * sample_rate)
    count = sample_rate
    signal = mono[start : start + count]
    if len(signal) != count:
        raise RuntimeError(f"Insufficient steady-state audio: {path}")

    expected = 997.0
    match = re.search(r"gra-pitch(\d+)-997", path.stem)
    if match:
        expected *= 2.0 ** (float(match.group(1)) / 12.0)

    window = np.hanning(len(signal))
    spectrum = np.fft.rfft(signal * window)
    power = np.abs(spectrum) ** 2
    frequencies = np.fft.rfftfreq(len(signal), 1.0 / sample_rate)

    def band_power(frequency: float, radius: int = 2) -> float:
        index = int(np.argmin(np.abs(frequencies - frequency)))
        lo = max(0, index - radius)
        hi = min(len(power), index + radius + 1)
        return float(power[lo:hi].sum())

    fundamental = band_power(expected)
    harmonic_power = 0.0
    harmonic = 2
    while harmonic * expected < sample_rate * 0.5:
        harmonic_power += band_power(harmonic * expected)
        harmonic += 1

    t = np.arange(len(signal), dtype=np.float64) / sample_rate
    design = np.column_stack((np.sin(2.0 * np.pi * expected * t),
                              np.cos(2.0 * np.pi * expected * t),
                              np.ones_like(t)))
    fitted = design @ np.linalg.lstsq(design, signal, rcond=None)[0]
    residual = signal - fitted
    fundamental_rms = math.sqrt(2.0) * math.sqrt(fundamental) / max(window.sum(), 1.0e-20)
    thdn = float(np.sqrt(np.mean(residual * residual))) / max(fundamental_rms, 1.0e-20)

    alias_residual = float("nan")
    if "-10k" in path.stem:
        fundamental = band_power(10000.0)
        keep = np.zeros_like(power, dtype=bool)
        for frequency in (10000.0, 20000.0):
            index = int(np.argmin(np.abs(frequencies - frequency)))
            keep[max(0, index - 3) : min(len(keep), index + 4)] = True
        valid = frequencies >= 20.0
        alias_power = float(power[valid & ~keep].sum())
        alias_residual = db(math.sqrt(alias_power / max(fundamental, 1.0e-20)))

    return {
        "file": path.name,
        "sample_rate": sample_rate,
        "expected_hz": expected,
        "thd_db": db(math.sqrt(harmonic_power / max(fundamental, 1.0e-20))),
        "thdn_db": db(thdn),
        "alias_residual_dbc": alias_residual,
    }


CPU_PATTERN = re.compile(
    r"^C2Q_CPU plugin=(\S+) config=(\S+) sr=(\d+) block=(\d+) "
    r"p50_us=([\d.]+) p95_us=([\d.]+) p99_us=([\d.]+) "
    r"max_us=([\d.]+) misses=(\d+)/(\d+)"
)


def cpu_metrics(log_path: Path) -> list[dict[str, float | int | str]]:
    rows: list[dict[str, float | int | str]] = []
    for line in log_path.read_text(encoding="utf-16" if log_path.read_bytes()[:2] == b"\xff\xfe" else "utf-8",
                                   errors="replace").splitlines():
        match = CPU_PATTERN.match(line.strip())
        if not match:
            continue
        plugin, config, sr, block, p50, p95, p99, maximum, misses, total = match.groups()
        sr_i, block_i, misses_i, total_i = int(sr), int(block), int(misses), int(total)
        deadline = 1.0e6 * block_i / sr_i
        p99_f = float(p99)
        miss_rate = misses_i / total_i
        if p99_f <= 0.8 * deadline and misses_i == 0:
            status = "PASS"
        elif p99_f <= deadline and miss_rate < 0.01:
            status = "RISK"
        else:
            status = "FAIL"
        rows.append({
            "plugin": plugin, "config": config, "sample_rate": sr_i, "block": block_i,
            "deadline_us": deadline, "p50_us": float(p50), "p95_us": float(p95),
            "p99_us": p99_f, "max_us": float(maximum), "misses": misses_i,
            "total": total_i, "miss_rate": miss_rate, "p99_deadline_ratio": p99_f / deadline,
            "status": status,
        })
    return rows


def true_peak(audio, factor: int = 8) -> float:
    import numpy as np
    from scipy.signal import resample_poly

    peak = 0.0
    for channel in range(audio.shape[1]):
        upsampled = resample_poly(audio[:, channel], factor, 1)
        peak = max(peak, float(np.max(np.abs(upsampled))))
    return peak


def stable_labels(group_id: str, names: list[str]) -> dict[str, str]:
    ranked = sorted(names, key=lambda name: hashlib.sha256(f"TR-C2Q|{group_id}|{name}".encode()).digest())
    return {name: chr(ord("A") + index) for index, name in enumerate(ranked)}


def build_listening_packs(root: Path, analysis_dir: Path) -> list[dict[str, float | str]]:
    import numpy as np
    import pyloudnorm as pyln
    import soundfile as sf

    raw_dir = root / "dq25-real" / "raw"
    blind_dir = root / "dq25-real" / "blind-level-matched"
    if blind_dir.exists():
        shutil.rmtree(blind_dir)
    blind_dir.mkdir(parents=True)

    materials = ("speech-female", "side-drum", "orchestra", "pop")
    groups = {
        "STRE": ("stretch-0.5x", "stretch-2x", "grain-0.5x", "grain-2x"),
        "ECHO": ("echo-clean", "echo-sat1"),
        "GRA": ("gra-pitch7", "gra-pitch12-jitter35"),
        "SAT": ("sat-tape-x1", "sat-tape-x4", "sat-clipper-x1", "sat-clipper-x4"),
    }
    key_lines = ["TR release qualification blind key", "Do not open before completing LISTENING_FORM.md.", ""]
    form_lines = ["# Blind listening form", "", "Monitor level: ____  Playback chain: ____  Date: ____", ""]
    metric_rows: list[dict[str, float | str]] = []

    for material in materials:
        source_path = raw_dir / f"{material}__source.wav"
        source, sample_rate = sf.read(source_path, always_2d=True, dtype="float64")
        start = int(sample_rate)
        count = int(8.0 * sample_rate)
        source = source[start : start + count]
        meter = pyln.Meter(sample_rate)
        source_lufs = float(meter.integrated_loudness(source))

        for group, variants in groups.items():
            group_id = f"{material}__{group.lower()}"
            candidates: dict[str, np.ndarray] = {}
            for variant in variants:
                audio, sr = sf.read(raw_dir / f"{material}__{variant}.wav", always_2d=True, dtype="float64")
                if sr != sample_rate:
                    raise RuntimeError(f"Sample-rate mismatch in {material} {variant}")
                audio = audio[start : start + count]
                measured_lufs = float(meter.integrated_loudness(audio))
                gain_db = source_lufs - measured_lufs
                candidates[variant] = audio * (10.0 ** (gain_db / 20.0))
                metric_rows.append({
                    "material": material, "group": group, "variant": variant,
                    "raw_lufs": measured_lufs, "match_gain_db": gain_db,
                })

            maximum = max([true_peak(source)] + [true_peak(audio) for audio in candidates.values()])
            common_gain_db = min(0.0, -1.0 - db(maximum))
            common_gain = 10.0 ** (common_gain_db / 20.0)
            target_dir = blind_dir / group_id
            target_dir.mkdir(parents=True)
            sf.write(target_dir / "REF.wav", source * common_gain, sample_rate, subtype="PCM_24")
            labels = stable_labels(group_id, list(variants))
            for variant, audio in candidates.items():
                sf.write(target_dir / f"{labels[variant]}.wav", audio * common_gain,
                         sample_rate, subtype="PCM_24")
            key_lines.append(f"[{group_id}] " + ", ".join(f"{labels[name]}={name}" for name in variants))
            form_lines.extend((f"## {group_id}", "Rank/preference: ____", "Artifacts and comments: ____", ""))
            for row in metric_rows[-len(variants):]:
                row["common_headroom_gain_db"] = common_gain_db
                row["matched_lufs"] = float(meter.integrated_loudness(candidates[str(row["variant"])] * common_gain))
                row["true_peak_dbtp"] = db(true_peak(candidates[str(row["variant"])] * common_gain))

    (blind_dir / "LISTENING_FORM.md").write_text("\n".join(form_lines), encoding="utf-8")
    (root / "dq25-real" / "BLIND_KEY.txt").write_text("\n".join(key_lines), encoding="utf-8")
    return metric_rows


def write_csv(path: Path, rows: list[dict]) -> None:
    if not rows:
        return
    with path.open("w", newline="", encoding="utf-8") as stream:
        writer = csv.DictWriter(stream, fieldnames=list(rows[0].keys()))
        writer.writeheader()
        writer.writerows(rows)


def write_summary(path: Path, spectral: list[dict], cpu: list[dict], listening: list[dict]) -> None:
    sat_alias = [row for row in spectral if str(row["file"]).startswith("sat-") and "-10k" in str(row["file"])]
    cpu_counts = {status: sum(row["status"] == status for row in cpu) for status in ("PASS", "RISK", "FAIL")}
    worst_cpu = sorted(cpu, key=lambda row: float(row["p99_deadline_ratio"]), reverse=True)[:12]
    lines = [
        "# Release qualification analysis",
        "",
        f"- Spectral renders analysed: {len(spectral)}",
        f"- CPU cases: {len(cpu)} (PASS {cpu_counts['PASS']}, RISK {cpu_counts['RISK']}, FAIL {cpu_counts['FAIL']})",
        f"- Level-matched blind candidates: {len(listening)}",
        "",
        "## SAT 10 kHz alias residual by oversampling",
        "",
        "Lower (more negative) is better. The metric excludes the fundamental and valid 20 kHz harmonic.",
        "",
    ]
    for row in sorted(sat_alias, key=lambda item: str(item["file"])):
        lines.append(f"- `{row['file']}`: {float(row['alias_residual_dbc']):.2f} dBc")
    lines.extend(("", "## Worst CPU p99/deadline ratios", ""))
    for row in worst_cpu:
        lines.append(
            f"- {row['status']} {row['plugin']} {row['config']} {row['sample_rate']} Hz/"
            f"{row['block']}: p99 {float(row['p99_us']):.1f} us, "
            f"{float(row['p99_deadline_ratio']):.2f}x deadline, misses {row['misses']}/{row['total']}"
        )
    lines.extend((
        "", "## Listening package", "",
        "Use `dq25-real/blind-level-matched/LISTENING_FORM.md` before opening `dq25-real/BLIND_KEY.txt`.",
        "All excerpts use the same 8-second source region, source-matched integrated loudness, and a common group attenuation for -1 dBTP headroom.",
    ))
    path.write_text("\n".join(lines), encoding="utf-8")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("root", type=Path, help="phase-release-qualification output directory")
    args = parser.parse_args()
    root = args.root.resolve()
    load_dependencies(root)
    analysis_dir = root / "analysis"
    analysis_dir.mkdir(parents=True, exist_ok=True)

    spectral = [spectral_metrics(path) for path in sorted((root / "c2q" / "tones").glob("*.wav"))]
    cpu_logs = (root / "c2q-console-final2.txt", root / "c2q-console-final.txt",
                root / "c2q-console.txt")
    cpu = cpu_metrics(next(path for path in cpu_logs if path.exists()))
    listening = build_listening_packs(root, analysis_dir)
    write_csv(analysis_dir / "c2q-spectral.csv", spectral)
    write_csv(analysis_dir / "c2q-cpu.csv", cpu)
    write_csv(analysis_dir / "dq25-level-matching.csv", listening)
    write_summary(analysis_dir / "release-qualification-summary.md", spectral, cpu, listening)
    print(f"PASS: analysed {len(spectral)} spectra, {len(cpu)} CPU cases, {len(listening)} blind candidates")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
