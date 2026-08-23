#!/usr/bin/env python3
"""Generate a measured visual atlas from an accepted geometry evidence run."""

from __future__ import annotations

import argparse
import html
import importlib.util
import json
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parents[3]
AUDITOR = ROOT / "TR-Shared/SimpleUIV2/Tools/tr_ui_geometry_audit.py"


def load_draw_overlay():
    spec = importlib.util.spec_from_file_location("tr_ui_geometry_audit", AUDITOR)
    if spec is None or spec.loader is None:
        raise RuntimeError("Could not load geometry overlay renderer")
    module = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = module
    spec.loader.exec_module(module)
    return module.draw_overlay


def matching_capture(snapshot: Path) -> Path | None:
    stem = snapshot.name
    if stem.endswith(".geometry.json"):
        stem = stem[:-len(".geometry.json")]
    elif stem.endswith(".json"):
        stem = stem[:-len(".json")]
    candidates = [snapshot.with_name(stem + ".png"),
                  snapshot.with_name(stem + "-100.png")]
    if stem.endswith("-prompt"):
        candidates.insert(0, snapshot.with_name(stem + "-100.png"))
    if stem.endswith("-io") and snapshot.parent.name in {"CAB", "SAT"}:
        candidates.insert(0, snapshot.with_name(stem + "-100.png"))
    if stem.endswith("-global") and snapshot.parent.name in {"CAB", "SAT"}:
        candidates.insert(0, snapshot.with_name(stem.replace("-global", "-global-top") + ".png"))
    if snapshot.parent.name == "EQ-Matrix":
        candidates.insert(0, snapshot.with_name(stem + "-matrix.png"))
    if snapshot.parent.name == "ECHO-Editor" and stem == "settings-live-preview":
        candidates.insert(0, snapshot.with_name("settings-live-preview-dark.png"))
    for candidate in candidates:
        if candidate.exists():
            return candidate
    return None


def relative_uri(path: Path, document: Path) -> str:
    return path.resolve().relative_to(ROOT).as_posix() if document.parent == ROOT else \
        Path("..").joinpath(path.resolve().relative_to(ROOT)).as_posix()


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--evidence", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--overlays", type=Path)
    args = parser.parse_args()
    evidence = args.evidence.resolve()
    output = args.output.resolve()
    overlays = (args.overlays or evidence / "AtlasOverlays").resolve()
    overlays.mkdir(parents=True, exist_ok=True)
    draw_overlay = load_draw_overlay()

    cards: list[dict] = []
    missing: list[str] = []
    for snapshot in sorted(evidence.rglob("*.json")):
        try:
            payload = json.loads(snapshot.read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError):
            continue
        if payload.get("schema") != 1 or "regions" not in payload:
            continue
        capture = matching_capture(snapshot)
        if capture is None:
            missing.append(str(snapshot.relative_to(evidence)))
            continue
        overlay = overlays / snapshot.parent.name / (snapshot.stem.replace(".geometry", "") + "-grid.png")
        draw_overlay(payload, capture, overlay)
        cards.append({"family": snapshot.parent.name, "profile": payload.get("profile", ""),
                      "width": payload.get("width"), "height": payload.get("height"),
                      "capture": capture, "overlay": overlay,
                      "snapshot": snapshot, "regions": len(payload.get("regions", []))})

    grouped: dict[str, list[dict]] = {}
    for card in cards:
        grouped.setdefault(card["family"], []).append(card)

    sections = []
    for family, family_cards in grouped.items():
        content = []
        for card in family_cards:
            content.append(f"""
            <article class="card" data-profile="{html.escape(card['profile'])}">
              <header><strong>{html.escape(card['profile'])}</strong>
                <span>{card['width']}x{card['height']} / {card['regions']} regions</span></header>
              <div class="pair">
                <figure><img src="{html.escape(relative_uri(card['capture'], output))}"><figcaption>RENDER</figcaption></figure>
                <figure><img src="{html.escape(relative_uri(card['overlay'], output))}"><figcaption>MEASURED GRID</figcaption></figure>
              </div>
              <code>{html.escape(str(card['snapshot'].relative_to(evidence)))}</code>
            </article>""")
        sections.append(f"<section><h2>{html.escape(family)}</h2>{''.join(content)}</section>")

    document = f"""<!doctype html><html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>TR Geometry Acceptance Atlas</title>
<style>
:root{{--bg:#0a0d0a;--surface:#111711;--line:#315231;--text:#d7ff45;--muted:#88a47e;--paper:#f2f1eb}}
*{{box-sizing:border-box}} body{{margin:0;background:var(--bg);color:var(--text);font:14px Consolas,monospace;letter-spacing:0}}
main{{max-width:1480px;margin:auto;padding:28px}} h1{{font:700 30px Arial,sans-serif;margin:0 0 8px}} .summary{{color:var(--muted);margin-bottom:28px}}
h2{{border-bottom:1px solid var(--line);padding:12px 0;margin:28px 0 14px}} .card{{border:1px solid var(--line);margin:0 0 18px;background:var(--surface);padding:12px}}
.card header{{display:flex;justify-content:space-between;margin-bottom:10px}} .card header span,figcaption,code{{color:var(--muted);font-size:12px}}
.pair{{display:grid;grid-template-columns:1fr 1fr;gap:12px;align-items:start}} figure{{margin:0}} img{{display:block;max-width:100%;height:auto;background:var(--paper);border:1px solid var(--line)}}
figcaption{{margin-top:5px}} code{{display:block;margin-top:10px;overflow-wrap:anywhere}} .warning{{color:#ff857c}}
@media(max-width:820px){{main{{padding:14px}}.pair{{grid-template-columns:1fr}}.card header{{display:block}}}}
</style></head><body><main><h1>TR GLOBAL GEOMETRY ACCEPTANCE</h1>
<p class="summary">{len(cards)} measured render pairs from {html.escape(str(evidence))}. Generated overlays use live JUCE rectangles, not hand-authored guides.</p>
{''.join(sections)}
<p class="warning">Unpaired geometry snapshots: {len(missing)}{(': ' + html.escape(', '.join(missing))) if missing else ''}</p>
</main></body></html>"""
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(document, encoding="utf-8")
    print(f"Geometry atlas written: {output} ({len(cards)} pairs, {len(missing)} unpaired)")
    return 0 if not missing else 1


if __name__ == "__main__":
    raise SystemExit(main())
