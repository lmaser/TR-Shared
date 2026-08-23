#!/usr/bin/env python3
"""Read-only DSP contract audit for TR simple plugins."""

from __future__ import annotations

import argparse
from dataclasses import dataclass
from pathlib import Path
import sys


ROOT = Path(__file__).resolve().parents[3]


@dataclass(frozen=True)
class Plugin:
    name: str
    has_sidechain: bool
    has_mod_harm: bool


PLUGINS = [
    Plugin("FREQ-TR", True, True),
    Plugin("DISP-TR", True, True),
    Plugin("ECHO-TR", True, True),
    Plugin("GRA-TR", False, True),
    Plugin("STRE-TR", True, False),
]


PARAM_PATTERNS = {
    "input": "kParamInput",
    "output": "kParamOutput",
    "modeIn": "kParamModeIn",
    "modeOut": "kParamModeOut",
    "sumBus": "kParamSumBus",
    "mixMode": "kParamMixMode",
    "filterPos": "kParamFilterPos",
    "filterHP": "kParamFilterHpFreq",
    "filterLP": "kParamFilterLpFreq",
    "chaosF": "kParamChaos",
    "chaosD": "kParamChaosD",
    "sidechain": "kParamSidechain",
    "modHarm": "kParamModHarm",
}


FUNCTION_PATTERNS = {
    "filterWetSample": "filterWetSample",
    "applyChaosDelay": "applyChaosDelay",
    "advanceChaosF": "advanceChaosF",
    "advanceChaosD": "advanceChaosD",
    "applyLimiterSample": "applyLimiterSample",
    "inputMeterPeak": "inputMeterPeak_",
    "outputMeterPeak": "outputMeterPeak_",
    "smoothedInputGain": "smoothedInputGain",
    "smoothedOutputGain": "smoothedOutputGain",
}

SHARED_DSP_HEADER = ROOT / "TR-Shared" / "SimpleDSP" / "TRSimpleDSP.h"

SHARED_DSP_PATTERNS = {
    "shared DSP include": "TRSimpleDSP.h",
    "shared gain namespace": "TR::DSP::",
}

RT_FORBIDDEN_PATTERNS = {
    "dynamic vector resize in processBlock": ".resize (",
    "dynamic vector resize in processBlock compact": ".resize(",
    "audio buffer setSize in processBlock": ".setSize (",
    "audio buffer setSize in processBlock compact": ".setSize(",
    "parameter lookup in processBlock": "getRawParameterValue",
    "spinlock in processBlock": "SpinLock",
    "scoped lock in processBlock": "ScopedLock",
    "mutex lock in processBlock": "std::lock_guard",
}

RT_ALLOWED_PATTERNS = {
    # No simple-plugin allow-list by default. Add a narrow entry here only with a
    # comment explaining why the operation is provably non-allocating/non-blocking.
}


ORDER_TERMS = [
    "filterPre_",
    "advanceChaosF",
    "advanceChaosD",
    "filterWetSample",
    "applyChaosDelay",
    "modeInVal",
    "modeOutVal",
    "sumBusVal",
    "inputMeterPeak",
    "outputMeterPeak",
]


def read(path: Path) -> str:
    try:
        return path.read_text(encoding="utf-8", errors="replace")
    except OSError as exc:
        return f"__READ_ERROR__ {exc}"


def line_of(text: str, needle: str) -> str:
    index = text.find(needle)
    if index < 0:
        return "-"
    return str(text[:index].count("\n") + 1)


# This is intentionally conservative: it strips comments/strings enough for
# contract scanning, then extracts the first processBlock body by brace balance.
def strip_comments_and_strings(text: str) -> str:
    out: list[str] = []
    i = 0
    n = len(text)
    state = "code"
    while i < n:
        c = text[i]
        nxt = text[i + 1] if i + 1 < n else ""
        if state == "code":
            if c == "/" and nxt == "/":
                state = "line_comment"
                out.append(" ")
                i += 2
                continue
            if c == "/" and nxt == "*":
                state = "block_comment"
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
        elif state == "line_comment":
            if c == "\n":
                state = "code"
                out.append(c)
            else:
                out.append(" ")
        elif state == "block_comment":
            if c == "*" and nxt == "/":
                state = "code"
                out.append(" ")
                i += 2
                continue
            out.append("\n" if c == "\n" else " ")
        elif state == "string":
            if c == "\\":
                out.append(" ")
                if i + 1 < n:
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
                if i + 1 < n:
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


def extract_process_block(text: str) -> tuple[str, int]:
    marker = "processBlock"
    start = text.find(marker)
    if start < 0:
        return "", 0
    brace = text.find("{", start)
    if brace < 0:
        return "", 0
    depth = 0
    for i in range(brace, len(text)):
        if text[i] == "{":
            depth += 1
        elif text[i] == "}":
            depth -= 1
            if depth == 0:
                return text[brace + 1:i], text[:brace].count("\n") + 1
    return text[brace + 1:], text[:brace].count("\n") + 1


def line_offsets(text: str, needle: str) -> list[int]:
    offsets: list[int] = []
    start = 0
    while True:
        idx = text.find(needle, start)
        if idx < 0:
            return offsets
        offsets.append(text[:idx].count("\n") + 1)
        start = idx + len(needle)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--plugin", action="append", choices=[plugin.name for plugin in PLUGINS])
    args = parser.parse_args()
    selected_names = set(args.plugin or (plugin.name for plugin in PLUGINS))
    selected_plugins = [plugin for plugin in PLUGINS if plugin.name in selected_names]
    print(f"TR simple DSP audit root: {ROOT}")
    print()
    if SHARED_DSP_HEADER.exists():
        print(f"Shared DSP header: OK  {SHARED_DSP_HEADER.relative_to(ROOT)}")
    else:
        print(f"Shared DSP header: BAD {SHARED_DSP_HEADER.relative_to(ROOT)}")
        return 1
    print()
    failures = 0
    for plugin in selected_plugins:
        header = ROOT / plugin.name / "Source" / "PluginProcessor.h"
        cpp = ROOT / plugin.name / "Source" / "PluginProcessor.cpp"
        text_h = read(header)
        text_c = read(cpp)
        text = text_h + "\n" + text_c

        print(f"[{plugin.name}]")
        for label, needle in PARAM_PATTERNS.items():
            occurrences = text.count(needle)
            expected_missing = (
                (label == "sidechain" and not plugin.has_sidechain)
                or (label == "modHarm" and not plugin.has_mod_harm)
            )
            flag = "OK "
            if occurrences == 0 and not expected_missing:
                flag = "BAD"
                failures += 1
            if occurrences > 0 and expected_missing:
                flag = "BAD"
                failures += 1
            print(f"  {flag} param {label:10s}: {occurrences}")

        print("  functions/state:")
        for label, needle in FUNCTION_PATTERNS.items():
            print(f"      {label:20s}: {text.count(needle)}")

        print("  shared DSP adoption:")
        for label, needle in SHARED_DSP_PATTERNS.items():
            occurrences = text.count(needle)
            flag = "OK " if occurrences > 0 else "TODO"
            print(f"      {flag} {label:22s}: {occurrences}")

        print("  first occurrence order hints:")
        for term in ORDER_TERMS:
            print(f"      {term:20s}: line {line_of(text_c, term)}")

        print("  realtime processBlock contract:")
        stripped_cpp = strip_comments_and_strings(text_c)
        process_body, process_start_line = extract_process_block(stripped_cpp)
        if not process_body:
            print("      BAD processBlock not found")
            failures += 1
        else:
            rt_hits = []
            for label, needle in RT_FORBIDDEN_PATTERNS.items():
                for rel_line in line_offsets(process_body, needle):
                    absolute_line = process_start_line + rel_line
                    allow_key = (plugin.name, label, absolute_line)
                    if allow_key not in RT_ALLOWED_PATTERNS:
                        rt_hits.append((label, absolute_line, needle))
            if rt_hits:
                failures += len(rt_hits)
                for label, absolute_line, needle in rt_hits:
                    print(f"      BAD {label:42s}: line {absolute_line} ({needle})")
            else:
                print("      OK  no dynamic allocation/locks/parameter lookup detected")
        print()

    print("Interpretation:")
    print("  BAD means the plugin violates the current feature matrix.")
    print("  TODO under shared DSP adoption is expected until a plugin is migrated.")
    print("  Line order is a hint only; in-core branches can appear before processBlock or in helper methods.")
    print("  Use SIMPLE_DSP_CONTRACT.md before moving any DSP block.")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())

