#!/usr/bin/env python3
"""Read-only DSP contract audit for SAT-TR/CAB-TR complex processors.

This audit is intentionally different from the simple-plugin audit. SAT/CAB
use JUCE AudioBuffer::setSize in processBlock to set the logical block length
so downstream loader code does not process stale tail samples. The contract is
therefore: preallocate generously in prepareToPlay and route all per-block
logical resizing through a narrow ensureWorkBuffer helper.
"""

from __future__ import annotations

from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[2]
PLUGINS = ["SAT-TR", "CAB-TR"]


def read(path: Path) -> str:
    return path.read_text(encoding="utf-8", errors="replace")


def strip_comments_and_strings(text: str) -> str:
    out: list[str] = []
    i = 0
    state = "code"
    while i < len(text):
        c = text[i]
        nxt = text[i + 1] if i + 1 < len(text) else ""
        if state == "code":
            if c == "/" and nxt == "/":
                state = "line"
                out.append(" ")
                i += 2
                continue
            if c == "/" and nxt == "*":
                state = "block"
                out.append(" ")
                i += 2
                continue
            if c == '"':
                state = "string"
                out.append('"')
                i += 1
                continue
            if c == "'":
                state = "char"
                out.append("'")
                i += 1
                continue
            out.append(c)
        elif state == "line":
            if c == "\n":
                state = "code"
                out.append(c)
            else:
                out.append(" ")
        elif state == "block":
            if c == "*" and nxt == "/":
                state = "code"
                out.append(" ")
                i += 2
                continue
            out.append("\n" if c == "\n" else " ")
        elif state == "string":
            if c == "\\":
                out.append(" ")
                if i + 1 < len(text):
                    out.append(" ")
                    i += 2
                    continue
            elif c == '"':
                state = "code"
                out.append('"')
            else:
                out.append("\n" if c == "\n" else " ")
        elif state == "char":
            if c == "\\":
                out.append(" ")
                if i + 1 < len(text):
                    out.append(" ")
                    i += 2
                    continue
            elif c == "'":
                state = "code"
                out.append("'")
            else:
                out.append("\n" if c == "\n" else " ")
        i += 1
    return "".join(out)


def extract_function(text: str, marker: str) -> tuple[str, int]:
    start = text.find(marker)
    if start < 0:
        return "", 0
    brace = text.find("{", start)
    if brace < 0:
        return "", 0
    depth = 0
    for idx in range(brace, len(text)):
        if text[idx] == "{":
            depth += 1
        elif text[idx] == "}":
            depth -= 1
            if depth == 0:
                return text[brace + 1:idx], text[:brace].count("\n") + 1
    return text[brace + 1:], text[:brace].count("\n") + 1


def line_of(text: str, needle: str) -> int:
    idx = text.find(needle)
    return 0 if idx < 0 else text[:idx].count("\n") + 1


def main() -> int:
    print(f"TR complex DSP audit root: {ROOT}")
    failures: list[str] = []

    for plugin in PLUGINS:
        src = ROOT / plugin / "Source" / "PluginProcessor.cpp"
        if not src.exists():
            failures.append(f"{plugin}: missing {src}")
            continue

        text = read(src)
        stripped = strip_comments_and_strings(text)
        prepare, _ = extract_function(stripped, "prepareToPlay")
        process, process_line = extract_function(stripped, "processBlock")

        print(f"\n== {plugin} ==")

        checks = {
            "work buffer max constant": "kRtWorkBufferMaxSamples = 65536" in stripped,
            "prepare prealloc uses constant": "juce::jmax (samplesPerBlock, kRtWorkBufferMaxSamples)" in prepare,
            "process helper exists": "ensureWorkBuffer" in process,
            "helper keeps logical setSize": "work.setSize (channels, numSamples, false, false, true)" in process,
        }
        for label, ok in checks.items():
            print(f"  {label:34} {'OK' if ok else 'BAD'}")
            if not ok:
                failures.append(f"{plugin}: {label} missing")

        # Any direct setSize on these known work buffers outside the helper body is suspicious.
        suspicious = []
        for match in re.finditer(r"(tempBuffer[ABC]|globalDryBuffer|loaderDryBuffer|state[ABC]\.distanceDryBuffer)\.setSize\s*\(", process):
            line = process_line + process[:match.start()].count("\n")
            suspicious.append(line)
        if suspicious:
            failures.append(f"{plugin}: direct work-buffer setSize in processBlock at lines {suspicious}")
            print(f"  direct work-buffer setSize          BAD lines={suspicious}")
        else:
            print("  direct work-buffer setSize          OK")

        if "SpinLock" in process or "ScopedLock" in process or "std::lock_guard" in process:
            failures.append(f"{plugin}: blocking lock token found in processBlock")
            print("  blocking lock in processBlock       BAD")
        else:
            print("  blocking lock in processBlock       OK")

    if failures:
        print("\nFAIL")
        for failure in failures:
            print(f"  - {failure}")
        return 1

    print("\nOK complex DSP contract holds")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
