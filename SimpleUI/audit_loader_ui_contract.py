#!/usr/bin/env python3
from __future__ import annotations

from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[2]
PLUGINS = ("SAT-TR", "CAB-TR")
SHARED_SIMPLE_HEADER = ROOT / "TR-Shared" / "SimpleUI" / "TRSharedUI.h"
SHARED_LOADER_HEADER = ROOT / "TR-Shared" / "LoaderUI" / "TRLoaderUI.h"

LOCAL_STYLE_PATTERNS = (
    "class MinimalLNF",
    "struct MinimalLNF",
    "MinimalLNF::",
)
SHARED_ALIAS = "using MinimalLNF = TR::LoaderLookAndFeel"

LOCAL_UI_DEBT_PATTERNS = (
    ("local prompt factory calls", "TR::createPromptAlertWindow"),
    ("local JUCE async message boxes", "juce::AlertWindow::showAsync"),
    ("local palette applier", "void applyActivePalette()"),
    ("local default palette storage", "defaultPalette"),
    ("local custom palette storage", "customPalette"),
    ("local paint font selection", ".setFont ("),
    ("local paint text drawing", ".drawText ("),
)

LOCAL_EMPTY_PROMPT_PATTERNS = (
    "juce::ignoreUnused (loaderIndex, isFilter);",
    "juce::ignoreUnused (loaderIndex);",
)

ACTIVE_CRT_BANNED_PATTERNS = (
    ("legacy CRT state enable", "crtEffect.setEnabled (crtEnabled)"),
    ("legacy CRT component effect", "setComponentEffect (crtEnabled ? &crtEffect : nullptr)"),
    ("legacy CRT direct attach", "setComponentEffect (&crtEffect)"),
)

REQUIRED_LOADER_VISUAL_HELPERS = (
    "struct LoaderPaletteState",
    "applyLoaderPalette",
    "drawLoaderHeaderAndVersion",
    "drawLoaderInfoGear",
    "drawLoaderFooterTitle",
    "drawLoaderComboTopLabel",
    "drawLoaderValueLegend",
    "drawLoaderSmallTopLabel",
    "drawLoaderCompactValue",
    "drawLoaderModeRoutingLabels",
    "drawLoaderFilterLegend",
    "configureLoaderFileLabel",
    "drawLoaderBrowserListItem",
)

REQUIRED_LOADER_PANEL_SPEC_HELPERS = (
    "enum class LoaderPanelKind",
    "enum class LoaderPanelView",
    "enum class LoaderPanelRowKind",
    "enum class LoaderPanelComponentRole",
    "struct LoaderPanelComponentSpec",
    "struct LoaderPanelRowSpec",
    "struct LoaderPanelSpec",
    "loaderPanelComponent",
    "loaderPanelRow",
    "validateLoaderPanelSpec",
    "layoutCabLoaderPanel",
    "layoutSatExpandedIoPanel",
    "layoutSatCollapsedMainPanel",
    "layoutSatFooterControls",
    "layoutCabFooterControls",
    "setFooterMixBoundsShared",
    "layoutHeaderAlignButtonShared",
    "layoutSatLoaderChrome",
)


def count(text: str, pattern: str) -> int:
    return text.count(pattern)

def get_int_constant(text: str, name: str) -> int | None:
    m = re.search(rf"\b{name}\s*=\s*(-?\d+)\s*;", text)
    if m:
        return int(m.group(1))
    m = re.search(rf"\b{name}\s*=\s*(-?\d+)\s*,", text)
    if m:
        return int(m.group(1))
    return None

def has_empty_method_body(text: str, signature: str, sentinel: str) -> bool:
    start = text.find(signature)
    if start < 0:
        return False
    body_start = text.find("{", start)
    if body_start < 0:
        return False
    depth = 0
    for i in range(body_start, len(text)):
        ch = text[i]
        if ch == "{":
            depth += 1
        elif ch == "}":
            depth -= 1
            if depth == 0:
                return sentinel in text[body_start:i]
    return False


def main() -> int:
    print(f"TR loader UI audit root: {ROOT}")
    failed = False

    if not SHARED_SIMPLE_HEADER.exists() or not SHARED_LOADER_HEADER.exists():
        print("FAIL shared LoaderUI/SimpleUI headers missing")
        return 1

    sh = SHARED_SIMPLE_HEADER.read_text(encoding="utf-8", errors="ignore")
    lh = SHARED_LOADER_HEADER.read_text(encoding="utf-8", errors="ignore")

    shared_class_ok = "class LoaderLookAndFeel : public juce::LookAndFeel_V4" in sh
    print(f"{'OK' if shared_class_ok else 'FAIL'} shared LoaderLookAndFeel class")
    failed = failed or not shared_class_ok

    loader_includes_simple = '../SimpleUI/TRSharedUI.h' in lh or "../SimpleUI/TRSharedUI.h" in lh
    print(f"{'OK' if loader_includes_simple else 'FAIL'} LoaderUI includes shared SimpleUI")
    failed = failed or not loader_includes_simple

    shared_prompt_bar_ok = "class PromptBar : public juce::Component" in sh
    print(f"{'OK' if shared_prompt_bar_ok else 'FAIL'} shared PromptBar class")
    failed = failed or not shared_prompt_bar_ok

    prompt_factory_ok = "createPromptAlertWindow" in sh
    print(f"{'OK' if prompt_factory_ok else 'FAIL'} shared prompt AlertWindow factory")
    failed = failed or not prompt_factory_ok

    prompt_shell_ok = "preparePromptShell" in sh
    print(f"{'OK' if prompt_shell_ok else 'FAIL'} shared prompt shell helper")
    failed = failed or not prompt_shell_ok

    prompt_present_ok = "presentEditorOwnedPrompt" in sh and "struct PromptHostBridge" in sh
    print(f"{'OK' if prompt_present_ok else 'FAIL'} shared prompt presenter")
    failed = failed or not prompt_present_ok

    print("\n[shared visual helpers]")
    for helper in REQUIRED_LOADER_VISUAL_HELPERS:
        ok = helper in lh
        print(f"  {'OK' if ok else 'FAIL'} {helper}")
        failed = failed or not ok

    print("\n[shared loader panel spec]")
    for helper in REQUIRED_LOADER_PANEL_SPEC_HELPERS:
        ok = helper in lh
        print(f"  {'OK' if ok else 'FAIL'} {helper}")
        failed = failed or not ok

    print("\n[shared visual geometry]")
    prompt_w = get_int_constant(sh, "kPromptWidth")
    inner_margin = get_int_constant(sh, "kPromptInnerMargin")
    swatch_size = get_int_constant(sh, "swatchSize")
    swatch_gap = get_int_constant(sh, "swatchGap")
    toggle_box = get_int_constant(sh, "toggleBox")
    toggle_gap = get_int_constant(sh, "toggleGap")
    title_h = get_int_constant(sh, "titleHeight")
    required_constants = {
        "kPromptWidth": prompt_w,
        "kPromptInnerMargin": inner_margin,
        "GraphicsPromptLayout::swatchSize": swatch_size,
        "GraphicsPromptLayout::swatchGap": swatch_gap,
        "GraphicsPromptLayout::toggleBox": toggle_box,
        "GraphicsPromptLayout::toggleGap": toggle_gap,
        "GraphicsPromptLayout::titleHeight": title_h,
    }
    for name, value in required_constants.items():
        ok = value is not None and value > 0
        print(f"  {'OK' if ok else 'FAIL'} {name}: {value}")
        failed = failed or not ok

    if all(v is not None for v in (prompt_w, inner_margin, swatch_size, swatch_gap, toggle_box, toggle_gap, title_h)):
        body_w = prompt_w - (2 * inner_margin)
        four_swatch_w = (4 * swatch_size) + (3 * swatch_gap)
        mode_pair_w = (2 * toggle_box) + toggle_gap
        visual_ok = body_w >= four_swatch_w and body_w >= mode_pair_w and title_h >= 20
        print(f"  {'OK' if visual_ok else 'FAIL'} prompt minimum fit: body={body_w}, swatches={four_swatch_w}, toggles={mode_pair_w}, titleH={title_h}")
        failed = failed or not visual_ok

    for plugin in PLUGINS:
        header = ROOT / plugin / "Source" / "PluginEditor.h"
        cpp = ROOT / plugin / "Source" / "PluginEditor.cpp"
        print(f"\n[{plugin}]")
        if not header.exists() or not cpp.exists():
            print("  FAIL PluginEditor files missing")
            failed = True
            continue
        h = header.read_text(encoding="utf-8", errors="ignore")
        c = cpp.read_text(encoding="utf-8", errors="ignore")
        combined = h + "\n" + c

        include_ok = "../../TR-Shared/LoaderUI/TRLoaderUI.h" in h
        print(f"  {'OK' if include_ok else 'FAIL'} shared LoaderUI include")
        failed = failed or not include_ok

        include_count = count(h, "../../TR-Shared/LoaderUI/TRLoaderUI.h")
        print(f"  LoaderUI include count: {include_count}")
        if include_count != 1:
            failed = True

        alias_ok = SHARED_ALIAS in h
        print(f"  {'OK' if alias_ok else 'FAIL'} shared loader LookAndFeel alias")
        failed = failed or not alias_ok

        for pattern in LOCAL_STYLE_PATTERNS:
            n = count(combined, pattern)
            print(f"  local {pattern:<18}: {n}")
            if n:
                failed = True

        prompt_bars = count(c, "struct PromptBar")
        print(f"  local PromptBar structs: {prompt_bars}")
        if prompt_bars:
            failed = True

        alert_windows = count(c, "new juce::AlertWindow")
        print(f"  local AlertWindow allocs: {alert_windows}")
        if alert_windows:
            failed = True

        shared_modal_entries = count(c, "TR::enterEditorOwnedPrompt")
        local_modal_entries = count(c, "aw->enterModalState")
        nested_colour_entries = count(c, "colorAw->enterModalState")
        print(f"  shared modal entries : {shared_modal_entries}")
        print(f"  local modal entries  : {local_modal_entries}")
        print(f"  nested colour modals : {nested_colour_entries}")

        editor_type = "SATTRAudioProcessorEditor" if plugin == "SAT-TR" else "CABTRAudioProcessorEditor"
        for label, pattern in LOCAL_UI_DEBT_PATTERNS:
            concrete = pattern.replace("{editor}", editor_type)
            n = count(combined, concrete)
            print(f"  {label:<30}: {n}")
            if n:
                failed = True

        overlay_signature = f"void {editor_type}::setPromptOverlayActive"
        overlay_uses_shared = overlay_signature in c and "TR::setLoaderPromptOverlayActive" in c[c.find(overlay_signature):c.find(overlay_signature) + 600]
        print(f"  {'OK' if overlay_uses_shared else 'FAIL'} shared overlay lifecycle wrapper")
        failed = failed or not overlay_uses_shared

        spec_decl_ok = "TR::LoaderPanelSpec describeLoaderPanelSpec (int index);" in h
        spec_impl_ok = f"TR::LoaderPanelSpec {editor_type}::describeLoaderPanelSpec (int index)" in c
        spec_kind = "TR::LoaderPanelKind::Sat" if plugin == "SAT-TR" else "TR::LoaderPanelKind::Cab"
        spec_kind_ok = spec_kind in c
        collapsed_ok = "TR::LoaderPanelView::collapsedMain" in c
        expanded_ok = "TR::LoaderPanelView::expandedIo" in c
        print(f"  {'OK' if spec_decl_ok else 'FAIL'} loader panel spec declaration")
        print(f"  {'OK' if spec_impl_ok else 'FAIL'} loader panel spec implementation")
        print(f"  {'OK' if spec_kind_ok else 'FAIL'} loader panel kind")
        print(f"  {'OK' if collapsed_ok else 'FAIL'} collapsed rows declared")
        print(f"  {'OK' if expanded_ok else 'FAIL'} expanded rows declared")
        failed = failed or not (spec_decl_ok and spec_impl_ok and spec_kind_ok and collapsed_ok and expanded_ok)

        if plugin == "CAB-TR":
            cab_layout_shared = "TR::layoutCabLoaderPanel" in c
            cab_footer_shared = "TR::layoutCabFooterControls" in c
            align_shared = "TR::layoutHeaderAlignButtonShared" in c
            local_ir_body_markers = (
                "auto row1 = area.removeFromTop (52)",
                "const int btnW = 46, btnH = 24",
                "const int comboW = (row.getWidth() - 24) / 4 + 2",
                "const int comboW = (row.getWidth() - 36) / 4",
                "limThresholdSlider.setBounds (row.removeFromLeft (row.getWidth() - 100)",
                "const int alignX = titleX + titleW + 8",
            )
            local_markers = [m for m in local_ir_body_markers if m in c]
            print(f"  {'OK' if cab_layout_shared else 'FAIL'} shared CAB loader layout")
            print(f"  {'OK' if cab_footer_shared else 'FAIL'} shared CAB footer layout")
            print(f"  {'OK' if align_shared else 'FAIL'} shared header ALIGN layout")
            print(f"  {'OK' if not local_markers else 'FAIL'} no local CAB layout body markers")
            if local_markers:
                for marker in local_markers:
                    print(f"    local marker: {marker}")
            failed = failed or not cab_layout_shared or not cab_footer_shared or not align_shared or bool(local_markers)

        if plugin == "SAT-TR":
            sat_expanded_shared = "TR::layoutSatExpandedIoPanel" in c
            sat_collapsed_shared = "TR::layoutSatCollapsedMainPanel" in c
            sat_footer_shared = "TR::layoutSatFooterControls" in c
            sat_chrome_shared = "TR::layoutSatLoaderChrome" in c
            align_shared = "TR::layoutHeaderAlignButtonShared" in c
            local_sat_expanded_markers = (
                "enableBtn.setBounds (area.removeFromTop (buttonH))",
                "auto modeRow1 = juce::Rectangle<int> (modeX, modeY, sliderW, comboSlotH)",
                "const int modeComboBlockH = modeComboLabelOffset + comboSlotH",
                "const int chsdX = chaosRow.getX() + sliderW + valuePadPx",
                "const auto driveBounds = fitControlHeight",
                "auto& satChar = pick (satCharSliderA",
                "const int expX = checkArea.getX() + sliderW + valuePadPx2",
                "const int sliderW = juce::jmin (260, juce::jmax (180",
                "setMixBarBounds (fitControlHeight",
                "const int alignX = titleX + titleW + 8",
            )
            local_markers = [m for m in local_sat_expanded_markers if m in c]
            print(f"  {'OK' if sat_expanded_shared else 'FAIL'} shared SAT expanded IO layout")
            print(f"  {'OK' if sat_collapsed_shared else 'FAIL'} shared SAT collapsed main layout")
            print(f"  {'OK' if sat_footer_shared else 'FAIL'} shared SAT footer layout")
            print(f"  {'OK' if sat_chrome_shared else 'FAIL'} shared SAT loader chrome")
            print(f"  {'OK' if align_shared else 'FAIL'} shared header ALIGN layout")
            print(f"  {'OK' if not local_markers else 'FAIL'} no local SAT expanded IO markers")
            if local_markers:
                for marker in local_markers:
                    print(f"    local marker: {marker}")
            failed = failed or not sat_expanded_shared or not sat_collapsed_shared or not sat_footer_shared or not sat_chrome_shared or not align_shared or bool(local_markers)

        for label, pattern in ACTIVE_CRT_BANNED_PATTERNS:
            n = count(c, pattern)
            print(f"  {label:<30}: {n}")
            if n:
                failed = True

        prompt_sigs = (
            f"void {editor_type}::openChaosPrompt",
            f"void {editor_type}::openExpPrompt",
            f"void {editor_type}::openEnvPrompt",
            f"void {editor_type}::openFilterPrompt",
            f"void {editor_type}::openExportPrompt",
            f"void {editor_type}::openMixSendPrompt",
        )
        for sig in prompt_sigs:
            for sentinel in LOCAL_EMPTY_PROMPT_PATTERNS:
                if has_empty_method_body(c, sig, sentinel):
                    print(f"  FAIL empty/stub prompt body: {sig}")
                    failed = True

    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
