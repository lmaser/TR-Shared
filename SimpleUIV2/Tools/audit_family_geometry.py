"""Executable gate for the shared cross-layout geometry contract."""

import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parents[3]
CONTRACT = ROOT / "TR-Shared" / "SimpleUIV2" / "Contract" / "SIGNATURE_FAMILY_GEOMETRY_AND_ACTIVATION.md"
RUNTIME_GATE = ROOT / "TR-Shared" / "SimpleUIV2" / "Tools" / "tr_ui_geometry_audit.py"
FIXTURES = ROOT / "TR-Shared" / "SimpleUIV2" / "Fixtures" / "GeometryAudit"


def main() -> None:
    contract = CONTRACT.read_text(encoding="utf-8")
    required = (
        "Cross-layout alignment rules",
        "Ordinary scrolling parameter lists are packed",
        "declared semantic\n  slots",
        "HP, LP, LS, Bell and HS",
        "guide overlays",
        "measured\n  cell rectangles",
    )
    for fragment in required:
        assert fragment in contract, f"alignment contract missing: {fragment}"

    for name in ("simple-main-pass.json", "declared-rules-pass.json",
                 "declared-rules-pass-residual-gap.json", "loader-rules-pass.json"):
        subprocess.run([sys.executable, str(RUNTIME_GATE), str(FIXTURES / name)], check=True)

    negative = {
        "simple-main-fail-centre.json": "visual-signature",
        "matrix-fail-base-leak.json": "Matrix leaks base product components",
        "declared-rules-fail-baseline.json": "same-centre-y",
        "declared-rules-fail-focus.json": "focus-keylines",
        "declared-rules-fail-edit.json": "stable-text-origin",
        "declared-rules-fail-separator.json": "single-horizontal-separator",
        "declared-rules-fail-gap-spread.json": "gap spread exceeds one pixel",
        "prompt-rules-fail-containment.json": "contained-in",
    }
    for name, expected in negative.items():
        failed = subprocess.run([sys.executable, str(RUNTIME_GATE), str(FIXTURES / name)],
                                capture_output=True, text=True)
        assert failed.returncode != 0, f"negative geometry fixture accepted: {name}"
        assert expected in failed.stdout, f"{name} failed for an unrelated reason"

    print("Family geometry audit passed: shared contract plus positive/negative declared-rule gates.")


if __name__ == "__main__":
    main()
