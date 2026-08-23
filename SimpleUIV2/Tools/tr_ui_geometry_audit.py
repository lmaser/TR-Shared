#!/usr/bin/env python3
"""Executable geometry gate for every TR UI surface and prompt.

The input is a JSON snapshot emitted from the live JUCE component tree.  The
gate checks exact shared guides, internal centring, packing, containment and
prompt margins.  Optional overlays are drawn from the measured rectangles,
never from manually maintained screenshot crops.
"""

from __future__ import annotations

import argparse
import json
import sys
from dataclasses import dataclass
from pathlib import Path


@dataclass(frozen=True)
class Box:
    x: int
    y: int
    width: int
    height: int

    @property
    def right(self) -> int:
        return self.x + self.width

    @property
    def bottom(self) -> int:
        return self.y + self.height

    @property
    def centre_x2(self) -> int:
        return self.x * 2 + self.width

    @property
    def centre_y2(self) -> int:
        return self.y * 2 + self.height


class Audit:
    def __init__(self, payload: dict):
        self.payload = payload
        self.profile = payload.get("profile", "")
        self.root = Box(0, 0, int(payload.get("width", 0)), int(payload.get("height", 0)))
        self.regions: dict[str, Box] = {}
        self.errors: list[str] = []
        for raw in payload.get("regions", []):
            if not raw.get("visible", True):
                continue
            ident = str(raw.get("id", ""))
            if not ident:
                self.errors.append("visible region has no id")
                continue
            if ident in self.regions:
                self.errors.append(f"duplicate visible id: {ident}")
                continue
            self.regions[ident] = Box(*(int(raw[key]) for key in ("x", "y", "width", "height")))

    def require(self, ident: str) -> Box | None:
        box = self.regions.get(ident)
        if box is None:
            self.errors.append(f"missing region: {ident}")
        return box

    def exact(self, ident: str, expected: Box) -> None:
        box = self.require(ident)
        if box is not None and box != expected:
            self.errors.append(f"{ident}: expected {expected}, measured {box}")

    def same(self, ids: list[str], attribute: str) -> None:
        boxes = [self.require(ident) for ident in ids]
        if any(box is None for box in boxes):
            return
        values = [getattr(box, attribute) for box in boxes if box is not None]
        if len(set(values)) != 1:
            self.errors.append(f"{ids}: unequal {attribute}: {values}")

    def aligned_edges(self, ids: list[str]) -> None:
        self.same(ids, "x")
        self.same(ids, "right")

    def centred_in(self, child_id: str, parent_id: str) -> None:
        child, parent = self.require(child_id), self.require(parent_id)
        if child is not None and parent is not None:
            if child.centre_x2 != parent.centre_x2 or child.centre_y2 != parent.centre_y2:
                self.errors.append(
                    f"{child_id}: centre ({child.centre_x2}/2,{child.centre_y2}/2) "
                    f"does not match {parent_id} ({parent.centre_x2}/2,{parent.centre_y2}/2)"
                )

    def contained(self, child_id: str, parent_id: str = "root") -> None:
        child, parent = self.require(child_id), self.require(parent_id)
        if child is not None and parent is not None:
            if child.x < parent.x or child.y < parent.y or child.right > parent.right or child.bottom > parent.bottom:
                self.errors.append(f"{child_id} is outside {parent_id}")

    def audit_common(self) -> None:
        if self.payload.get("schema") != 1:
            self.errors.append("unsupported or missing schema")
        if self.root.width <= 0 or self.root.height <= 0:
            self.errors.append("invalid root dimensions")
        for ident, box in self.regions.items():
            if box.width <= 0 or box.height <= 0:
                self.errors.append(f"{ident}: non-positive visible bounds {box}")
        self.audit_declared_rules()

    def audit_declared_rules(self) -> None:
        for index, raw in enumerate(self.payload.get("rules", [])):
            kind = str(raw.get("kind", ""))
            ids = [str(ident) for ident in raw.get("ids", [])]
            value = int(raw.get("value", 0))
            boxes = [self.require(ident) for ident in ids]
            if any(box is None for box in boxes):
                continue
            resolved = [box for box in boxes if box is not None]
            label = f"rule[{index}] {kind} {ids}"

            attributes = {
                "same-left": "x", "same-right": "right", "same-top": "y",
                "same-bottom": "bottom", "same-width": "width",
                "same-height": "height", "same-centre-x": "centre_x2",
                "same-centre-y": "centre_y2",
            }
            if kind in attributes:
                values = [getattr(box, attributes[kind]) for box in resolved]
                if len(set(values)) != 1:
                    self.errors.append(f"{label}: measured {values}")
            elif kind == "centred-in" and len(resolved) == 2:
                if (resolved[0].centre_x2, resolved[0].centre_y2) != (
                        resolved[1].centre_x2, resolved[1].centre_y2):
                    self.errors.append(f"{label}: child is not mathematically centred")
            elif kind == "contained-in" and len(resolved) == 2:
                child, parent = resolved
                if (child.x < parent.x or child.y < parent.y
                        or child.right > parent.right or child.bottom > parent.bottom):
                    self.errors.append(f"{label}: child escapes parent")
            elif kind == "no-overlap":
                for left_index, left in enumerate(resolved):
                    for right in resolved[left_index + 1:]:
                        if (left.x < right.right and left.right > right.x
                                and left.y < right.bottom and left.bottom > right.y):
                            self.errors.append(f"{label}: regions overlap")
            elif kind == "equal-horizontal-gaps" and len(resolved) >= 3:
                ordered = sorted(resolved, key=lambda box: box.x)
                gaps = [ordered[i + 1].x - ordered[i].right
                        for i in range(len(ordered) - 1)]
                # Integer layout may leave one residual pixel.  A larger spread
                # is an arbitrary offset and must fail the family grid.
                if max(gaps) - min(gaps) > 1:
                    self.errors.append(f"{label}: gap spread exceeds one pixel {gaps}")
            elif kind == "exact-horizontal-inset" and len(resolved) == 2:
                child, parent = resolved
                if child.x - parent.x != value or parent.right - child.right != value:
                    self.errors.append(
                        f"{label}: expected symmetric inset {value}, measured "
                        f"{child.x - parent.x}/{parent.right - child.right}")
            elif kind == "single-horizontal-separator":
                if len(resolved) != 1 or resolved[0].height != 1:
                    self.errors.append(f"{label}: separator must be exactly one logical pixel")
            elif kind == "focus-keylines" and len(resolved) == 2:
                focus, owner = resolved
                if (focus.x != owner.x or focus.right != owner.right
                        or focus.y != owner.y or focus.bottom != owner.bottom
                        or focus.height != owner.height):
                    self.errors.append(f"{label}: focus does not follow owner keylines")
                if value != 2:
                    self.errors.append(f"{label}: focus must declare exactly two horizontal keylines")
            elif kind == "stable-text-origin" and len(resolved) == 2:
                resting, editing = resolved
                if (resting.x, resting.y, resting.width, resting.height) != (
                        editing.x, editing.y, editing.width, editing.height):
                    self.errors.append(f"{label}: text geometry moves during editing")
            else:
                known = set(attributes) | {
                    "centred-in", "contained-in", "no-overlap",
                    "equal-horizontal-gaps", "exact-horizontal-inset",
                    "single-horizontal-separator", "focus-keylines",
                    "stable-text-origin",
                }
                if kind not in known:
                    self.errors.append(f"{label}: unknown declared rule")

    def audit_simple(self) -> None:
        if (self.root.width, self.root.height) != (448, 560):
            self.errors.append(f"simple root must be 448x560, got {self.root.width}x{self.root.height}")
        self.exact("task-tab-main", Box(20, 68, 202, 36))
        self.exact("task-tab-i-o", Box(226, 68, 202, 36))
        self.exact("visual-signature", Box(20, 110, 408, 72))
        self.same(["task-tab-main", "task-tab-i-o"], "y")
        self.same(["task-tab-main", "task-tab-i-o"], "height")
        self.same(["task-tab-main", "task-tab-i-o"], "width")
        self.aligned_edges(["visual-signature", "task-viewport"])

    def audit_loader(self) -> None:
        if (self.root.width, self.root.height) != (480, 560):
            self.errors.append(f"loader root must be 480x560, got {self.root.width}x{self.root.height}")
        self.exact("task-tab-main", Box(20, 68, 218, 36))
        self.exact("task-tab-i-o", Box(242, 68, 218, 36))
        self.exact("loader-visual-signature", Box(20, 110, 440, 140))
        self.exact("loader-scope-previous", Box(20, 110, 28, 18))
        self.exact("loader-scope-next", Box(164, 110, 28, 18))
        self.aligned_edges(["loader-visual-signature", "loader-task-viewport"])
        self.exact("loader-global-scope-dock", Box(20, 508, 440, 44))

    def audit_prompt(self, prefix: str) -> None:
        panel = self.require(f"{prefix}-panel-frame")
        close = self.require(f"{prefix}-close")
        if panel is None:
            return
        if panel.centre_x2 != self.root.centre_x2 or panel.centre_y2 != self.root.centre_y2:
            self.errors.append(f"{prefix} panel is not centred in the host")
        if close is not None and panel.right - close.right != 20:
            self.errors.append(f"{prefix} close right margin must be 20, got {panel.right - close.right}")

    def audit_preset(self) -> None:
        self.audit_prompt("preset")
        self.same(["preset-search", "preset-list"], "right")
        panel = self.require("preset-panel-frame")
        search = self.require("preset-search")
        if panel is not None and search is not None and panel.right - search.right != 28:
            self.errors.append("preset search must stop before the 8 px scrollbar lane")
        self.same(["preset-save-as", "preset-rename", "preset-delete"], "y")
        self.same(["preset-import", "preset-export", "preset-folder"], "y")

    def audit_settings(self) -> None:
        self.audit_prompt("settings")
        self.same(["settings-github", "settings-kofi"], "x")
        self.same(["settings-github", "settings-kofi"], "width")
        github, kofi = self.require("settings-github"), self.require("settings-kofi")
        if github is not None and kofi is not None and kofi.y - github.bottom != 6:
            self.errors.append("settings support actions must use a 6 px vertical gap")

    def audit_detail(self) -> None:
        self.audit_prompt("detail")
        panel = self.require("detail-panel-frame")
        viewport = self.require("detail-viewport")
        done = self.require("detail-done")
        if panel is not None and viewport is not None:
            if viewport.x - panel.x != 20 or panel.right - viewport.right != 20:
                self.errors.append("detail viewport must use exact 20 px body margins")
        if panel is not None and done is not None and panel.right - done.right != 20:
            self.errors.append("detail DONE must use the 20 px right guide")

    def audit_matrix(self) -> None:
        if self.root != Box(0, 0, 1040, 680):
            self.errors.append(
                f"Matrix root must be exactly 1040x680, measured {self.root}")
        standalone = self.profile.startswith("matrix-") and "root" in self.regions
        if ("modulation-workspace" not in self.regions
                and "auxiliary-workspace" not in self.regions
                and not standalone):
            self.errors.append("missing Matrix workspace root")
        for ident in ("macro-card-1", "macro-card-2", "matrix-route-list"):
            self.require(ident)
        workspace = self.regions.get("auxiliary-workspace", self.root)
        expected_left = workspace.x + 20
        expected_right = workspace.right - 20
        inset_ids = [
            "matrix-title", "matrix-route-list", "matrix-status-left",
        ]
        for ident in inset_ids:
            box = self.require(ident)
            if box is not None and box.x != expected_left:
                self.errors.append(f"{ident}: left edge must use the exact 20 px Matrix guide")
        right_ids = ["matrix-return", "matrix-route-list", "matrix-status-right"]
        for ident in right_ids:
            box = self.require(ident)
            if box is not None and box.right != expected_right:
                self.errors.append(f"{ident}: right edge must use the exact 20 px Matrix guide")
        preset = self.regions.get("preset-button")
        add_route = self.regions.get("matrix-add-route")
        if preset is not None and add_route is not None and preset.x != add_route.x:
            self.errors.append(
                "embedded Matrix header guide mismatch: "
                f"preset.left={preset.x}, add-route.left={add_route.x}")
        forbidden_base = {
            "task-tab-main", "task-tab-i-o", "visual-signature", "task-viewport",
            "loader-scope-previous", "loader-scope-next", "loader-visual-signature",
            "loader-global-scope-dock", "loader-task-viewport", "eq-response-graph",
            "eq-control-dock",
        }
        leaked = sorted(forbidden_base.intersection(self.regions))
        if leaked:
            self.errors.append(f"Matrix leaks base product components: {leaked}")
        cards = sorted((ident for ident in self.regions if ident.startswith("macro-card-")))
        if cards:
            self.same(cards, "height")
            self.same(cards, "width")
            rows: dict[int, list[Box]] = {}
            for ident in cards:
                rows.setdefault(self.regions[ident].y, []).append(self.regions[ident])
            for y, boxes in rows.items():
                boxes.sort(key=lambda box: box.x)
                gaps = [boxes[index + 1].x - boxes[index].right
                        for index in range(len(boxes) - 1)]
                if gaps and len(set(gaps)) != 1:
                    self.errors.append(f"macro-card row y={y} uses unequal gaps: {gaps}")

    def audit_sources(self) -> None:
        if self.root != Box(0, 0, 1040, 680):
            self.errors.append(
                f"Sources root must be exactly 1040x680, measured {self.root}")
        editor = self.require("matrix-source-editor")
        profile = self.require("source-profile")
        if editor is None or profile is None:
            return
        workspace = self.regions.get("modulation-workspace", self.root)
        if editor.x != workspace.x + 20 or editor.right != workspace.right - 20:
            self.errors.append("Sources editor must use the exact 20 px workspace guides")
        self.contained("source-profile", "matrix-source-editor")
        if self.profile == "sources-analysis":
            pairs = [
                ("source-profile", "source-detector-type"),
                ("source-gain", "source-smooth"),
                ("source-hp-enabled", "source-lp-enabled"),
                ("source-hp-frequency", "source-lp-frequency"),
                ("source-hp-slope", "source-lp-slope"),
            ]
            required = [ident for pair in pairs for ident in pair]
            required.append("source-bipolar-center")
        elif self.profile == "sources-random":
            pairs = [("source-rate-mode", "source-rate"),
                     ("source-seed", "source-retrigger")]
            required = [ident for pair in pairs for ident in pair] + ["source-slew"]
        else:
            pairs = [("source-midi-channel", "source-midi-controller")]
            required = ["source-profile", "source-midi-channel",
                        "source-midi-controller", "source-midi-smoothing"]
        for ident in required:
            self.require(ident)
            self.contained(ident, "matrix-source-editor")
        for left, right in pairs:
            self.same([left, right], "y")
            self.same([left, right], "width")

    def audit_curve_editor(self) -> None:
        expected_height = 680
        if self.root != Box(0, 0, 1040, expected_height):
            self.errors.append(
                f"curve editor root must be exactly 1040x{expected_height}, measured {self.root}")
        if self.profile == "curve-editor-waveshape":
            self.exact("waveshape-curve-canvas", Box(20, 154, 760, 480))
            self.exact("waveshape-selection", Box(792, 166, 216, 34))
            self.exact("waveshape-undo", Box(780, 115, 116, 34))
            self.exact("waveshape-redo", Box(904, 115, 116, 34))

    def audit_eq(self) -> None:
        expected_sizes = {
            "eq-minimum": Box(0, 0, 865, 560),
            "eq-base": Box(0, 0, 1040, 680),
            "eq-maximum": Box(0, 0, 1518, 900),
        }
        expected = expected_sizes.get(self.profile)
        if expected is not None and self.root != expected:
            self.errors.append(
                f"{self.profile} root must be exactly {expected.width}x{expected.height}, "
                f"measured {self.root}")
        for ident in ("eq-response-graph", "eq-control-dock", "product-name", "preset-button"):
            self.require(ident)
        graph, dock = self.require("eq-response-graph"), self.require("eq-control-dock")
        if graph is not None and dock is not None and (graph.x != dock.x or graph.right != dock.right):
            self.errors.append("EQ graph and dock do not share the same horizontal guide")
        gain = self.require("eq-gain-dock")
        if gain is not None:
            if gain.width != 78 or gain.x != self.root.right - 78:
                self.errors.append("EQ GAIN dock must occupy the exact 78 px right rail")
            if gain.y != 0 or gain.bottom != self.root.bottom:
                self.errors.append("EQ GAIN dock must span the complete editor height")
        morph, shift = self.require("macro-morph"), self.require("macro-shift")
        if morph is not None and shift is not None:
            if morph.y != shift.y or morph.width != shift.width or morph.height != shift.height:
                self.errors.append("EQ MORPH and SHIFT must use equal peer cells")

    def audit_macro_panel(self) -> None:
        panel = self.require("macro-panel")
        if panel is None:
            return
        expected_top = 0
        gain_dock = self.regions.get("eq-gain-dock")
        expected_right = gain_dock.x if gain_dock is not None else self.root.width
        if panel != Box(expected_right - 200, expected_top, 200, self.root.height):
            self.errors.append(
                f"macro-panel: expected exact right dock at y={expected_top}, measured {panel}")
        controls = [f"panel-macro-{index}" for index in range(8)]
        for ident in controls:
            self.contained(ident, "macro-panel")
        self.same(controls, "width")
        self.same(controls, "height")
        for column in (controls[:4], controls[4:]):
            self.same(column, "x")
        for row in range(4):
            self.same([controls[row], controls[row + 4]], "y")

    def run(self) -> list[str]:
        self.audit_common()
        if self.profile.startswith("macro-panel-"):
            self.audit_macro_panel()
        elif self.profile.startswith("simple-"):
            self.audit_simple()
        elif self.profile.startswith("loader-"):
            self.audit_loader()
        elif self.profile == "preset":
            self.audit_preset()
        elif self.profile == "settings":
            self.audit_settings()
        elif self.profile == "detail":
            self.audit_detail()
        elif self.profile.startswith("matrix-"):
            self.audit_matrix()
        elif self.profile.startswith("sources-"):
            self.audit_sources()
        elif self.profile.startswith("curve-editor-"):
            self.audit_curve_editor()
        elif self.profile.startswith("eq-"):
            self.audit_eq()
        else:
            self.errors.append(f"unknown geometry profile: {self.profile}")
        return self.errors


def draw_overlay(payload: dict, capture: Path, output: Path) -> None:
    from PIL import Image, ImageDraw

    image = Image.open(capture).convert("RGBA")
    root_width = int(payload["width"])
    root_height = int(payload["height"])
    if image.width % root_width or image.height % root_height:
        raise ValueError("capture dimensions are not an integral scale of the geometry snapshot")
    scale_x, scale_y = image.width // root_width, image.height // root_height
    if scale_x != scale_y:
        raise ValueError("capture uses unequal horizontal and vertical scale")
    scale = scale_x
    draw = ImageDraw.Draw(image, "RGBA")
    colours = [(255, 50, 50, 220), (0, 170, 255, 220), (50, 210, 110, 220), (165, 80, 255, 220)]
    profile = str(payload.get("profile", ""))

    def include_region(ident: str) -> bool:
        if profile == "preset":
            return ident.startswith("preset-") and ident not in {"preset-browser", "preset-list"}
        if profile == "settings":
            return ident.startswith("settings-") and ident != "settings-panel"
        if profile == "detail":
            return ident.startswith("detail-")
        if profile.startswith("macro-panel-"):
            return ident == "macro-panel" or ident.startswith("panel-macro-")
        if profile.startswith("matrix-"):
            return (ident in {"auxiliary-workspace", "modulation-workspace", "matrix-title",
                              "matrix-return", "matrix-route-list", "matrix-add-route",
                              "matrix-sources", "matrix-compact-header"}
                    or ident.startswith("macro-card-"))
        if profile.startswith("sources-"):
            return ident in {"root", "modulation-workspace", "matrix-source-editor"} \
                or ident.startswith("source-")
        common = {"root", "product-name", "product-version", "preset-button",
                  "settings-button", "macros-panel-button", "matrix-workspace-button", "task-tab-main",
                  "task-tab-i-o", "visual-signature", "loader-scope-navigator",
                  "loader-visual-signature", "loader-global-scope-dock",
                  "task-viewport", "loader-task-viewport", "eq-response-graph",
                  "eq-control-dock"}
        if ident in common:
            return True
        excluded_suffixes = ("-label", "-slider", "-value", "-route", "-menu")
        return ident.endswith("-control") and not ident.endswith(excluded_suffixes)

    visible = [raw for raw in payload.get("regions", [])
               if raw.get("visible", True) and include_region(str(raw.get("id", "")))]
    for index, raw in enumerate(visible):
        x0, y0 = raw["x"] * scale, raw["y"] * scale
        x1 = (raw["x"] + raw["width"]) * scale - 1
        y1 = (raw["y"] + raw["height"]) * scale - 1
        colour = colours[index % len(colours)]
        draw.rectangle((x0, y0, x1, y1), outline=colour, width=max(1, scale))
        draw.line((x0, (y0 + y1) // 2, x1, (y0 + y1) // 2), fill=(*colour[:3], 100), width=1)
        draw.text((x0 + 2, y0 + 1), str(raw["id"]), fill=colour)
    output.parent.mkdir(parents=True, exist_ok=True)
    image.save(output)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("snapshot", type=Path)
    parser.add_argument("--report", type=Path)
    parser.add_argument("--capture", type=Path)
    parser.add_argument("--overlay", type=Path)
    args = parser.parse_args()
    payload = json.loads(args.snapshot.read_text(encoding="utf-8"))
    errors = Audit(payload).run()
    report = {"snapshot": str(args.snapshot), "profile": payload.get("profile"),
              "passed": not errors, "errors": errors}
    if args.report:
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(json.dumps(report, indent=2), encoding="utf-8")
    if args.capture or args.overlay:
        if not args.capture or not args.overlay:
            parser.error("--capture and --overlay must be supplied together")
        draw_overlay(payload, args.capture, args.overlay)
    print(json.dumps(report, indent=2))
    return 0 if not errors else 1


if __name__ == "__main__":
    sys.exit(main())
