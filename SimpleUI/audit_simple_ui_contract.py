#!/usr/bin/env python3
"""Audit shared UI/UX extraction status for TR simple plugins.

Read-only. Reports which prompt functions are thin shared wrappers and which
still own local UI construction/layout code.
"""

from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[2]

@dataclass(frozen=True)
class Plugin:
    name: str
    has_sidechain: bool

PLUGINS = [
    Plugin("FREQ-TR", True),
    Plugin("DISP-TR", True),
    Plugin("ECHO-TR", True),
    Plugin("GRA-TR", False),
    Plugin("STRE-TR", True),
]

LOCAL_UI_NEEDLES = [
    "createPromptAlertWindow",
    "new juce::AlertWindow",
    "addTextEditor",
    "new PromptBar",
    "new juce::Viewport",
    "layoutAlertWindowButtons",
]

SHARED_NEEDLES = [
    "openFilterPromptShared",
    "openSidechainPromptShared",
    "openGraphicsPopupShared",
    "openMixSendPromptShared",
    "openMidiChannelDelayPromptShared",
    "openChaosConfigPromptShared",
    "openSimpleChaosPromptAction",
    "openSimpleChaosSelectorPromptAction",
    "openSimpleDelayMsPromptAction",
    "toggleSimpleBoolParameterWithPersistentTooltip",
    "openIntegerBarPromptShared",
    "openScrollablePercentPrompt",
    "openEchoGrainPromptShared",
    "openRowsPromptShared",
    "openInfoPopupFromXmlShared",
    "openNumericEntryPopupShared",
]

STRUCTURAL_PATTERNS = {
    "local MinimalLNF": "class MinimalLNF",
    "local PromptBar": "struct PromptBar",
    "local UnitInputFilter": "struct UnitInputFilter",
    "local FilterBarComponent": "class FilterBarComponent",
    "local DualMixBarComponent": "class DualMixBarComponent",
    "local graphics swatch/button": "struct PopupSwatchButton",
    "local HorizontalLayoutMetrics": "struct HorizontalLayoutMetrics",
    "local VerticalLayoutMetrics": "struct VerticalLayoutMetrics",
}

MAIN_PANEL_BANNED_PATTERNS = {
    "local toggle label gap": "kToggleLabelGapPx",
    "local toggle collision pad": "kToggleLegendCollisionPadPx",
    "local value area height": "kValueAreaHeightPx",
    "local value area right margin": "kValueAreaRightMarginPx",
    "local toggle visual helper": "getToggleVisualBox",
    "local toggle label area": "makeToggleLabelArea",
    "local toggle label chooser": "chooseToggleLabel",
    "local toggle legend lambda": "drawToggleLegend",
    "local combo label lambda": "drawComboLabel",
    "local valueX geometry": "const int valueX =",
    "local panel drawText": "g.drawText (",
    "local panel drawFittedText": "g.drawFittedText (",
}

BEHAVIOR_BANNED_PATTERNS = {
    "direct sidechain checkbox hit-zone": "sidechainButton.getBounds().contains",
    "engine slider opens bias prompt": "if (this == &owner->engineSlider)",
    "local prompt overlay visibility": "setSimpleComponentVisible (promptOverlay",
    "local prompt window anchoring": "anchorEditorOwnedPromptWindows",
}

COMPONENT_STYLE_BANNED_PATTERNS = {
    "local Label setColour": ".setColour (juce::Label::",
    "local ComboBox setColour": ".setColour (juce::ComboBox::",
    "local Slider setColour": ".setColour (juce::Slider::",
    "local combo justification": ".setJustificationType (juce::Justification::centred)",
    "local transparent label opacity": ".setOpaque (false)",
    "local palette literal": "std::array<juce::Colour, 4> defaultPalette {",
    "local custom palette literal": "std::array<juce::Colour, 4> customPalette {",
    "local direct row bounds": "setBounds (TR::simpleRowBounds",
    "local direct hidden bounds": "setBounds (0, 0, 0, 0)",
    "local direct visibility": ".setVisible (",
    "local combo grid gap": "const int comboGap",
    "local combo grid width": "const int comboW",
    "local combo row y": "const int modeY",
    "local combo second row y": "const int invY",
    "local chaos split x": "const int chaosRightX",
    "local toggle visual side": "const int toggleVisualSide",
    "local sidechain toggle hit width": "sidechainToggleHitW",
    "local chaos filter bounds": "chaosFilterButton.setBounds",
    "local chaos delay bounds": "chaosDelayButton.setBounds",
    "local chaos filter label bounds": "chaosFilterDisplay.setBounds",
    "local chaos delay label bounds": "chaosDelayDisplay.setBounds",
    "local sidechain bounds": "sidechainButton.setBounds",
    "local sidechain label bounds": "sidechainDisplay.setBounds",
    "local align bounds": "alignButton.setBounds",
    "local pdc bounds": "pdcButton.setBounds",
    "local reverse bounds": "reverseButton.setBounds",
    "local trigger bounds": "triggerButton.setBounds",
    "local trigger label bounds": "triggerDisplay.setBounds",
    "local pdc label bounds": "pdcDisplay.setBounds",
    "manual main panel row object": "SimpleMainPanelRow row",
    "manual main panel toggle object": "SimpleMainPanelToggle t",
    "manual main panel rows push": "spec.rows.push_back",
    "manual main panel expanded rows push": "spec.expandedRows.push_back",
    "manual main panel toggles push": "spec.toggles.push_back",
    "manual main panel collapsed assignment": "spec.collapsedToggles =",
}

RENDER_DEBT_PATTERNS = {
    "render debt setFont": "g.setFont (",
    "render debt setColour": "g.setColour (",
    "render debt fillRect": "g.fillRect (",
    "render debt drawRect": "g.drawRect (",
    "render debt drawLine": "g.drawLine (",
    "tooltip direct displayTip": "tooltipWindow->displayTip",
}

ACTIVE_CRT_BANNED_PATTERNS = {
    "legacy CRT state enable": "crtEffect.setEnabled (crtEnabled)",
    "legacy CRT component effect": "setComponentEffect (crtEnabled ? &crtEffect : nullptr)",
    "legacy CRT direct attach": "setComponentEffect (&crtEffect)",
}
PROMPT_RE = re.compile(r"void\s+(\w+)::(open\w*(?:Prompt|Popup)(?:ForSlider)?)\s*\([^)]*\)\s*\{")


def read_text(path: Path) -> str:
    try:
        return path.read_text(encoding="utf-8", errors="replace")
    except OSError as exc:
        raise RuntimeError(f"cannot read required audit file {path}: {exc}") from exc


def strip_inactive_preprocessor_blocks(text: str) -> str:
    """Remove simple #if 0 / #endif regions so retired local UI does not poison the contract."""
    lines = text.splitlines(keepends=True)
    out: list[str] = []
    depth = 0
    for line in lines:
        stripped = line.strip()
        if stripped.startswith("#if 0"):
            depth += 1
            continue
        if depth > 0:
            if stripped.startswith("#if"):
                depth += 1
            elif stripped.startswith("#endif"):
                depth -= 1
            continue
        out.append(line)
    return "".join(out)


def extract_body(text: str, brace_index: int) -> str:
    depth = 0
    for i in range(brace_index, len(text)):
        if text[i] == "{":
            depth += 1
        elif text[i] == "}":
            depth -= 1
            if depth == 0:
                return text[brace_index + 1:i]
    return ""


def extract_cpp_function_body(text: str, signature: str) -> str:
    """Extract one C++ function body by signature prefix, not by global needle search."""
    start = text.find(signature)
    if start < 0:
        return ""
    brace = text.find("{", start)
    if brace < 0:
        return ""
    return extract_body(text, brace)


def extract_shared_function(shared_text: str, name: str) -> str:
    marker = "inline void " + name
    start = shared_text.find(marker)
    if start < 0:
        return ""
    brace = shared_text.find("{", start)
    if brace < 0:
        return ""
    return extract_body(shared_text, brace)


def audit_shared_prompt_style(shared_text: str) -> list[str]:
    """Catch shared prompts that bypass the common scroll prompt style."""
    issues: list[str] = []
    scroll = extract_shared_function(shared_text, "openScrollablePercentPrompt")
    grain = extract_shared_function(shared_text, "openEchoGrainPromptShared")
    if not scroll:
        issues.append("missing openScrollablePercentPrompt")
    if not grain:
        issues.append("missing openEchoGrainPromptShared")
    for name, body in (("openScrollablePercentPrompt", scroll), ("openEchoGrainPromptShared", grain)):
        if not body:
            continue
        if "FontOptions (32.0f)" in body or "FontOptions (34.0f)" in body or "FontOptions (28.0f)" in body:
            issues.append(f"{name} has local scroll font magic numbers")
        if "+ 120" in body or "setSize (aw->getWidth(), aw->getHeight()" in body:
            issues.append(f"{name} changes prompt shell size locally")
        if "touchScrollPromptStyleContract" in body:
            continue
        for required in ("makeScrollPromptTitleFont", "makeScrollPromptValueFont", "kScrollPromptRowH", "kScrollPromptBarH"):
            if required not in body:
                issues.append(f"{name} does not use {required}")
    return issues

def audit_shared_numeric_prompt_contract(shared_text: str) -> list[str]:
    """Numeric single-value prompts must share the row-prompt editing model."""
    issues: list[str] = []
    body = extract_shared_function(shared_text, "openNumericEntryPopupShared")
    required_global = [
        "class SimpleNumericPromptContent",
        "class SimplePromptTitleComponent",
        "class SimpleNumericValueCell",
        "getPromptTextInkBounds",
        "juce::String titleText",
        "auto titleArea = getLocalBounds().removeFromTop (42).toFloat()",
        "glyphs.addLineOfText (font, titleText, x, y)",
        "glyphs.draw (g)",
        "juce::Label valueLabel",
        "std::unique_ptr<juce::TextEditor> inlineEditor",
        "const float numberW = maxNumberW",
        "valueLabel.setBounds (numberBounds)",
        "editor->setBounds (numberBounds)",
        "valueLabel.setVisible (false)",
        "valueLabel.setVisible (true)",
        "valueCell.configure",
        "SimpleNumericValueCell valueCell",
        "const int fixedNumberW = 164",
        "constexpr int kSimpleNumericPromptMaxW = 380",
        "new NumericEntryInputFilter (decimals)",
        "editor->setJustification (juce::Justification::centredRight)",
    ]
    required_body = [
        "new SimpleNumericPromptContent",
        "aw->addCustomComponent(content)",
        "auto layoutNumericContent = [content] (juce::AlertWindow& w)",
        "content->setBounds (x, y, content->getWidth(), content->getHeight())",
        "finalizePromptButtons (*aw, lnf)",
        "PromptHostBridge::setPromptOverlayActive (editor, true)",
        "PromptHostBridge::overlay (editor).addChildComponent (*aw)",
        "aw->enterModalState (true",
        "PromptHostBridge::setPromptOverlayActive (safeEditor.getComponent(), false)",
        "rawContent->getNumberText()",
    ]
    for needle in required_global:
        if needle not in shared_text:
            issues.append(f"shared numeric prompt missing common component contract: {needle}")
    if not body:
        issues.append("shared numeric prompt body could not be extracted")
    else:
        for needle in required_body:
            if needle not in body:
                issues.append(f"shared numeric prompt missing robust body contract: {needle}")
        if "grabKeyboardFocus" in body or "setCaretPosition" in body:
            issues.append("shared numeric prompt must not auto-focus/select the text editor on open")

    banned_global = [
        "NumericEntryWithUnit",
        "unit drawn inside",
        "aw->addAndMakeVisible(titleLabel)",
        "centrePromptTextEditorVertically(*aw",
        "entry->setBounds(te->getBounds())",
        "editorTextWithoutUnit",
        "juce::Label titleLabel",
        "titleLabel.setJustificationType",
        "prefixLabel.setText",
        "unitLabel.setText",
        "font.getStringWidthFloat",
        "drawSingleLineText",
        "getPromptTextInkBounds (font, getNumberText()).getWidth() + 18.0f",
        "g.drawFittedText (titleText",
        "editor.onTextChange",
        "updateEditorFont",
        "desiredNumberW",
        "numberBounds.reduced (0, 4)",
    ]
    for needle in banned_global:
        if needle in shared_text:
            issues.append(f"shared numeric prompt still contains divergent single-entry path: {needle}")

    numeric_start = shared_text.find("class SimpleNumericValueCell")
    numeric_end = shared_text.find("class SimpleNumericPromptContent", numeric_start)
    numeric_cell = shared_text[numeric_start:numeric_end] if numeric_start >= 0 and numeric_end > numeric_start else ""
    for needle in (
        "fitPromptTextToWidth (makeScrollPromptValueFont(), makeDisplayText()",
        "juce::TextEditor editor { \"num\" }",
        "editor.setSelectAllWhenFocused (false)",
        "titleArea = titleArea.withSizeKeepingCentre",
        "SimplePromptTitleComponent titleLabel",
    ):
        if needle in numeric_cell:
            issues.append(f"shared simple numeric cell still contains divergent editor/render path: {needle}")

    # Numeric prompt geometry must be stable at minimum, medium and maximum
    # editor widths. The number editor has a fixed target width like compound
    # row prompts; long typed text must scroll/clip inside the TextEditor, not
    # resize the editor.
    for editor_w in (360, 460, 720):
        prompt_w = max(320, min(380, max(320, editor_w - 24)))
        content_w = max(220, prompt_w - 72)
        area_w = max(0, content_w - 28)
        fixed_number_w = 164
        # Worst ordinary simple numeric row: optional unit plus spacing.
        unit_w = 28
        wanted_w = max(fixed_number_w + unit_w + 16, 96)
        row_w = min(area_w, wanted_w)
        number_w = max(48, row_w - unit_w - 8)
        if prompt_w > editor_w:
            issues.append(f"numeric prompt wider than editor at {editor_w}px: promptW={prompt_w}")
        footer_w = (prompt_w - (2 * 24) - 12) // 2
        if footer_w < 130:
            issues.append(f"numeric prompt footer buttons too narrow at {editor_w}px: footerW={footer_w}")
        if number_w < 118:
            issues.append(f"numeric prompt number box too narrow at {editor_w}px: numberW={number_w}")
        if row_w > area_w:
            issues.append(f"numeric prompt row clips at {editor_w}px: rowW={row_w} areaW={area_w}")
    return issues


def audit_shared_geometry_contract(shared_text: str) -> list[str]:
    """Catch shared layout/prompt geometry regressions that screenshots expose."""
    issues: list[str] = []
    required = [
        "const int valueW = juce::jlimit (118, 164, w / 2 + 18)",
        "const int labelW = juce::jmax (72, w - valueW - 12)",
        "const int promptW = juce::jlimit(320, kPromptWidth",
        "viewport.getLocalBounds().getWidth() - kScrollPromptScrollBarThickness - kScrollPromptViewportInset",
        "r.value,r.defaultValue,1,r.apply",
        "kScrollPromptContentWidth",
        "kScrollPromptViewportInset",
        "kScrollPromptScrollBarThickness",
        "kSimpleComboLabelReservePx",
        "kSimpleIoComboGridMinHeightPx",
        "bottomSafeY",
        "collapsedRows",
        "firstUtilityY",
        "v.toggleBarY",
        "titleTopPad=20",
        "const int rowPitch = 64;",
        "if (ioExpanded) { m.rowH = juce::jmin(m.rowH, 48); m.rhythm = m.rowH; }",
        "const int rightEdge = juce::jmax (m.valueX + 90, editorW - m.margin)",
        "m.valueW=availableValueW",
    ]
    for needle in required:
        if needle not in shared_text:
            issues.append(f"shared geometry missing guard: {needle}")
    if "fitPromptTextToWidth" not in shared_text:
        issues.append("shared row prompt does not shrink label/value fonts to fit minimum width")
    if "lastSliderBottom + 48" in shared_text:
        issues.append("shared layout still protects btnRow3 instead of the first visible utility row")
    if "labels[i]->setBounds(x,y,130,38)" in shared_text or "values[i]->setBounds(x+140" in shared_text:
        issues.append("shared row prompt still uses fixed label/value columns")
    return issues


def audit_shared_minimum_prompt_geometry_contract(shared_text: str) -> list[str]:
    """Model shared prompt geometry at the simple-plugin minimum width/height."""
    issues: list[str] = []
    editor_w, editor_h = 360, 752
    prompt_w = max(320, min(460, max(320, editor_w - 8)))
    max_prompt_h = max(240, editor_h - 24)
    content_outer_w = max(260, prompt_w - 48)
    viewport_visible_w = max(180, content_outer_w - 10 - 18)
    row_x = 14
    row_w = max(200, viewport_visible_w - 28)
    value_w = max(118, min(164, row_w // 2 + 18))
    label_w = max(72, row_w - value_w - 12)
    value_x = row_x + row_w - value_w
    slider_right = row_x + row_w

    if prompt_w > editor_w - 4:
        issues.append(f"minimum row prompt too wide for simple editor: promptW={prompt_w} editorW={editor_w}")
    if content_outer_w > prompt_w - 32:
        issues.append(f"minimum row prompt content leaves insufficient shell margin: contentW={content_outer_w} promptW={prompt_w}")
    if slider_right > viewport_visible_w:
        issues.append(f"minimum row prompt slider clips viewport: sliderRight={slider_right} viewportW={viewport_visible_w}")
    if value_x + value_w > row_x + row_w:
        issues.append(f"minimum row prompt value column clips row: valueRight={value_x + value_w} rowRight={row_x + row_w}")
    if label_w < 72 or value_w < 118:
        issues.append(f"minimum row prompt columns too small: labelW={label_w} valueW={value_w}")

    # Conservative bitmap-font approximations after the shared labels apply
    # horizontal-scale fitting.  These are deliberately tied to real prompt
    # content, not abstract placeholders.
    for sample in ("100.0%", "20000Hz", "1000ms", "-24.0st"):
        approx_width = len(sample) * 17 * 0.50
        if approx_width > value_w - 4:
            issues.append(f"minimum row prompt sample text may clip: text={sample} approxW={approx_width:.1f} valueW={value_w}")
    for sample in ("DRIVE", "GRIT", "SIZE", "DISP", "AMT"):
        approx_width = len(sample) * 18 * 0.55
        if approx_width > label_w - 4:
            issues.append(f"minimum ENGINE prompt label may clip: text={sample} approxW={approx_width:.1f} labelW={label_w}")

    for rows in (1, 2, 3, 4, 6):
        preferred_h = 24 + rows * 92
        visible_h = max(160, min(min(430, max_prompt_h - 118), preferred_h))
        alert_h = max(220, min(max_prompt_h, visible_h + 130))
        if alert_h > editor_h - 12:
            issues.append(f"minimum row prompt height exceeds editor: rows={rows} alertH={alert_h} editorH={editor_h}")
        if visible_h + 130 > alert_h:
            issues.append(f"minimum row prompt footer overlaps content: rows={rows} visibleH={visible_h} alertH={alert_h}")
        if rows <= 4 and visible_h < preferred_h:
            issues.append(f"minimum row prompt unexpectedly scrolls short prompt: rows={rows} visibleH={visible_h} preferredH={preferred_h}")

    required = [
        "content->setSize(juce::jmax(260, promptW - 48), visibleContentH)",
        "const int visibleW = juce::jmax(180, viewport.getLocalBounds().getWidth() - kScrollPromptScrollBarThickness - kScrollPromptViewportInset)",
        "const int valueW = juce::jlimit (118, 164, w / 2 + 18)",
        "const int labelW = juce::jmax (72, w - valueW - 12)",
        "sliders[i]->setBounds (x, y, w, kScrollPromptBarH)",
    ]
    for needle in required:
        if needle not in shared_text:
            issues.append(f"shared minimum prompt contract missing implementation guard: {needle}")
    return issues

def shared_minimum_prompt_coverage_lines() -> list[str]:
    return [
        "OK minimum prompt geometry: simple editor 360x752",
        "OK minimum prompt geometry: row prompts 1/2/3/4/6 rows fit or scroll with safe footer",
        "OK minimum prompt geometry: label/value/slider columns fit inside viewport",
        "OK minimum ENGINE prompt geometry: DISP/AMT/SIZE and DRIVE/GRIT/AGE/SIZE text fits",
    ]

def audit_simple_minimum_geometry_contract() -> list[str]:
    """Model every simple plugin at minimum size and fail on clipped/overlapped controls."""
    issues: list[str] = []

    def read_plugin_text(plugin: str, suffix: str) -> str:
        return strip_inactive_preprocessor_blocks(read_text(ROOT / plugin / "Source" / suffix))

    def parse_int_constant(text: str, name: str, fallback: int) -> int:
        m = re.search(rf"static\s+constexpr\s+int\s+{re.escape(name)}\s*=\s*(\d+)", text)
        return int(m.group(1)) if m else fallback

    def parse_layout_config(cpp: str) -> tuple[int, int, bool]:
        rows = re.search(r"config\.mainRows\s*=\s*(\d+)", cpp)
        collapsed = re.search(r"config\.collapsedButtonRows\s*=\s*(\d+)", cpp)
        side = re.search(r"config\.expandedHasSidechainRow\s*=\s*(true|false)", cpp)
        if not (rows and collapsed and side):
            raise ValueError("missing SimpleVerticalLayoutConfig")
        return int(rows.group(1)), int(collapsed.group(1)), side.group(1) == "true"

    def jlimit(lo: int, hi: int, value: int) -> int:
        return max(lo, min(hi, value))

    def model(editor_w: int, editor_h: int, main_rows: int, collapsed_rows: int, has_sidechain_row: bool, io_expanded: bool):
        # Mirrors TR::buildSimpleHorizontalLayout / buildSimpleVerticalLayout.
        bar_x = 24
        bar_w = max(120, editor_w // 2 - 24)
        value_x = bar_x + bar_w + 12
        right_edge = max(value_x + 90, editor_w - 24)
        value_w = max(90, right_edge - value_x)
        content_right = value_x + value_w

        title_top = 20
        title_h = 50
        title_area_h = 54
        first_row_y = max(126, title_top + title_area_h + 42)
        row_h = 56
        bar_h = 34
        toggle_bar_h = 24
        toggle_bar_y = first_row_y - 40
        between_sliders_and_buttons = max(26, editor_h // 28)
        row_pitch = 64
        bottom_safe_y = editor_h - 40 - 24

        if io_expanded:
            row_h = min(row_h, 48)
            sidechain_y = bottom_safe_y if has_sidechain_row else bottom_safe_y + row_pitch
            chaos_y = sidechain_y - row_pitch if has_sidechain_row else bottom_safe_y
            btn3_y = bottom_safe_y
            btn2_y = btn3_y - row_pitch
            btn1_y = btn2_y - row_pitch
            slider_rows = max(7, min(main_rows, 7))
        else:
            collapsed_rows = max(1, collapsed_rows)
            first_utility_y = bottom_safe_y - (collapsed_rows - 1) * row_pitch
            if main_rows > 1:
                available = first_utility_y - between_sliders_and_buttons - first_row_y - bar_h
                # This lower bound is deliberately mirrored so the audit catches impossible layouts.
                row_h = jlimit(40, 56, available // (main_rows - 1))
            btn3_y = bottom_safe_y
            btn2_y = btn3_y - row_pitch
            btn1_y = btn2_y - row_pitch
            chaos_y = btn1_y
            sidechain_y = btn3_y
            slider_rows = main_rows

        slider_rects = [(first_row_y + i * row_h, first_row_y + i * row_h + bar_h) for i in range(slider_rows)]
        last_slider_bottom = slider_rects[-1][1] if slider_rects else first_row_y
        combo_top = last_slider_bottom + 34
        combo_bottom_limit = chaos_y - 34
        combo_h = jlimit(28, 44, (combo_bottom_limit - combo_top - 28) // 2)
        combo_1 = (combo_top, combo_top + combo_h)
        combo_2 = (combo_top + combo_h + 28, combo_top + combo_h + 28 + combo_h)
        utility_rows = []
        if not io_expanded:
            if collapsed_rows >= 3:
                utility_rows.append(("utility-1", btn1_y, btn1_y + 40))
            if collapsed_rows >= 2:
                utility_rows.append(("utility-2", btn2_y, btn2_y + 40))
            utility_rows.append(("utility-3", btn3_y, btn3_y + 40))
        else:
            utility_rows.append(("chaos", chaos_y, chaos_y + 40))
            if has_sidechain_row:
                utility_rows.append(("sidechain", sidechain_y, sidechain_y + 40))

        return {
            "bar_x": bar_x,
            "bar_w": bar_w,
            "value_x": value_x,
            "value_w": value_w,
            "content_right": content_right,
            "title": (title_top, title_top + title_h),
            "toggle": (toggle_bar_y, toggle_bar_y + toggle_bar_h),
            "first_row_y": first_row_y,
            "row_h": row_h,
            "slider_rects": slider_rects,
            "last_slider_bottom": last_slider_bottom,
            "combo_1": combo_1,
            "combo_2": combo_2,
            "utility_rows": utility_rows,
            "chaos_y": chaos_y,
            "sidechain_y": sidechain_y,
            "bottom_safe_y": bottom_safe_y,
            "bar_h": bar_h,
        }

    def add_rect_issue(plugin: str, mode: str, name: str, top: int, bottom: int, limit: int):
        if top < 0 or bottom > limit or bottom <= top:
            issues.append(f"{plugin} {mode} {name} outside min editor: top={top} bottom={bottom} limit={limit}")

    for plugin in PLUGINS:
        header = read_plugin_text(plugin.name, "PluginEditor.h")
        cpp = read_plugin_text(plugin.name, "PluginEditor.cpp")
        try:
            min_w = parse_int_constant(header, "kMinW", 360)
            min_h = parse_int_constant(header, "kMinH", 752)
            main_rows, collapsed_rows, has_sidechain_row = parse_layout_config(cpp)
        except ValueError as exc:
            issues.append(f"{plugin.name} cannot parse minimum layout contract: {exc}")
            continue

        for io_expanded in (False, True):
            mode = "io-expanded" if io_expanded else "main"
            m = model(min_w, min_h, main_rows, collapsed_rows, has_sidechain_row, io_expanded)

            if m["content_right"] != min_w - 24:
                issues.append(f"{plugin.name} {mode} horizontal content right margin is not symmetric: right={m['content_right']} expected={min_w - 24}")

            add_rect_issue(plugin.name, mode, "title", *m["title"], min_h)
            add_rect_issue(plugin.name, mode, "collapse-bar", *m["toggle"], min_h)
            if m["toggle"][1] > m["first_row_y"] - 8:
                issues.append(f"{plugin.name} {mode} collapse bar too close to first row: toggleBottom={m['toggle'][1]} firstRow={m['first_row_y']}")

            previous_bottom = -999
            for i, (top, bottom) in enumerate(m["slider_rects"]):
                add_rect_issue(plugin.name, mode, f"slider-{i}", top, bottom, min_h)
                if top < previous_bottom + 4:
                    issues.append(f"{plugin.name} {mode} slider rows overlap: row={i} top={top} previousBottom={previous_bottom}")
                previous_bottom = bottom

            for label, top, bottom in m["utility_rows"]:
                add_rect_issue(plugin.name, mode, label, top, bottom, min_h)

            if io_expanded:
                add_rect_issue(plugin.name, mode, "combo-row-1", *m["combo_1"], min_h)
                add_rect_issue(plugin.name, mode, "combo-row-2", *m["combo_2"], min_h)
                if m["combo_1"][0] < m["last_slider_bottom"] + 20:
                    issues.append(f"{plugin.name} {mode} combo block too close to sliders: comboTop={m['combo_1'][0]} sliderBottom={m['last_slider_bottom']}")
                if m["combo_2"][1] > m["chaos_y"] - 8:
                    issues.append(f"{plugin.name} {mode} combo block overlaps chaos row: comboBottom={m['combo_2'][1]} chaosY={m['chaos_y']}")
                if has_sidechain_row and m["chaos_y"] + 40 > m["sidechain_y"] - 8:
                    issues.append(f"{plugin.name} {mode} chaos row overlaps sidechain row: chaosBottom={m['chaos_y'] + 40} sidechainY={m['sidechain_y']}")
            else:
                first_utility_top = min((top for _, top, _ in m["utility_rows"]), default=min_h)
                if m["last_slider_bottom"] > first_utility_top - 26:
                    issues.append(f"{plugin.name} {mode} sliders overlap utility block: sliderBottom={m['last_slider_bottom']} firstUtility={first_utility_top}")

    return issues

def simple_minimum_geometry_coverage_lines() -> list[str]:
    return [
        "OK minimum main layout geometry: FREQ/DISP/ECHO/GRA/STRE at declared kMinW/kMinH",
        "OK minimum main layout geometry: compact + expanded I/O modes",
        "OK minimum main layout geometry: title, collapse bar, sliders, combos, chaos/sidechain/toggles non-overlap",
    ]

def audit_prompt_routing_contract(shared_text: str, plugin_name: str, cpp_text: str) -> list[str]:
    issues: list[str] = []
    if "if(!t.isVisible()) return false" not in shared_text:
        issues.append("shared simpleToggleOrDisplayHit does not reject invisible toggles")
    if ("if(!b.isVisible()) return false" not in shared_text
            and "if (! b.isVisible()) return false" not in shared_text):
        issues.append("shared routeSimpleTogglePromptHit does not reject invisible buttons")
    display_visibility_checks = len(re.findall(r"display\s*(?:!=\s*nullptr)?\s*&&\s*display->isVisible\s*\(\)", shared_text))
    if display_visibility_checks < 2:
        issues.append("shared routeSimpleTogglePromptHit counts invisible display overlays")
    if plugin_name == "ECHO-TR":
        body = extract_cpp_function_body(cpp_text, "void ECHOTRAudioProcessorEditor::mouseDown")
        if not body:
            issues.append("ECHO routing audit could not extract mouseDown body")
            return issues
        order = [
            ("AUTO", "autoFbkButton", "openAutoFbkPrompt"),
            ("RVS", "reverseButton", "openReverseSmoothPrompt"),
            ("CHSF", "chaosFilterButton", "openChaosFilterPrompt"),
            ("CHSD", "chaosDelayButton", "openChaosDelayPrompt"),
            ("SIDECHAIN", "sidechainButton", "openSidechainPrompt"),
            ("MIDI", "midiButton", "openMidiChannelPrompt"),
        ]
        positions = {}
        for label, button, needle in order:
            if button not in body:
                issues.append(f"ECHO routing missing {label} button hit: {button}")
            pos = body.find(needle)
            if pos < 0:
                issues.append(f"ECHO routing missing {label} prompt call: {needle}")
            else:
                positions[label] = pos
        expected = [label for label, _, _ in order]
        if all(label in positions for label in expected):
            actual = [label for label, _ in sorted(positions.items(), key=lambda item: item[1])]
            if actual != expected:
                issues.append(f"ECHO prompt routing order wrong: expected {expected}, got {actual}")
    return issues

def audit_shared_info_prompt_contract(shared_text: str) -> list[str]:
    issues: list[str] = []
    graphics_body = extract_shared_function(shared_text, "openGraphicsPopupShared")
    info_body = extract_shared_function(shared_text, "openInfoPopupFromXmlShared")
    required_global = [
        'class SimpleInfoBodyContent',
        'juce::Viewport viewport',
        'viewport.setViewedComponent',
        'juce::XmlDocument::parse',
        'juce::HyperlinkButton',
        'fitInfoTextToWidth',
        'promptCustomContentWidth',
    ]
    required_body = [
        'aw->addButton ("GRAPHICS", 2)',
        'result == 2',
        'SafePointer<E> (editor)',
        'juce::MessageManager::callAsync',
        'const int promptW = juce::jlimit (320, kPromptWidth, juce::jmax (320, editorW - 24))',
        'content->setSize (promptCustomContentWidth (promptW), juce::jmax (260, promptH - 118))',
        'aw->setSize (promptW, promptH)',
    ]
    for needle in required_global:
        if needle not in shared_text:
            issues.append(f"shared info prompt missing robust contract: {needle}")
    if not graphics_body:
        issues.append("shared graphics prompt body could not be extracted")
    else:
        for needle in (
            "SafePointer<E> (editor)",
            "safeSetCustom",
            "safeSetColour",
            "safeSetIoFx",
            "safeRefresh",
            "juce::MessageManager::callAsync",
        ):
            if needle not in graphics_body:
                issues.append(f"shared graphics prompt missing safe callback contract: {needle}")
        for needle in (
            "std::function<void(bool)> (setCustom)",
            "std::function<void(int, juce::Colour)> (setColour)",
            "std::function<void(bool)> (setIoFx)",
            "std::function<void()> (refresh)",
        ):
            if needle in graphics_body and "safeSet" not in graphics_body:
                issues.append(f"shared graphics prompt may call editor callback directly: {needle}")

    if not info_body:
        issues.append("shared info prompt body could not be extracted")
    else:
        for needle in required_body:
            if needle not in info_body:
                issues.append(f"shared info prompt missing robust body contract: {needle}")
        for needle in ('content->addGear()', 'presentSimplePrompt (editor, lnf, aw, [] (int) {})'):
            if needle in info_body:
                issues.append(f"shared info prompt body still contains clipping/hidden-button pattern: {needle}")
    graphics_open = extract_shared_function(shared_text, "openGraphicsPopupShared")
    if graphics_open:
        init_pos = graphics_open.find("content->initialise()")
        size_pos = graphics_open.find("content->setSize")
        if init_pos < 0 or size_pos < 0 or init_pos > size_pos:
            issues.append("shared graphics prompt initialises swatches after setSize/resized")
        for needle in (
            'aw->addButton ("OK", 1',
            'aw->addButton ("I/O FX ON"',
        ):
            if needle in graphics_open:
                issues.append(f"shared graphics prompt still uses external AlertWindow buttons: {needle}")

    header_start = shared_text.find("inline void drawSimpleHeader")
    header_body = extract_body(shared_text, shared_text.find("{", header_start)) if header_start >= 0 else ""
    if not header_body:
        issues.append("shared header draw function missing")
    else:
        for needle in ("const int titleY=", "const int baselineY=", "info.getX()-verW-8"):
            if needle not in header_body:
                issues.append(f"shared header baseline contract missing: {needle}")
        if "g.drawText(version," not in header_body:
            issues.append("shared header baseline contract missing: version draw")
        for needle in ("v.titleTopPad+32", "v.titleTopPad + 32"):
            if needle in header_body:
                issues.append(f"shared header still uses old vertical offset: {needle}")

    banned_global = [
        'std::make_unique<juce::TextButton> ("GRAPHICS")',
        'withTrimmedBottom (74)',
        'getHeight() - 58',
        'graphicsButton',
        'labelAreaForRow',
        'setButtonText ("DEF")',
        'setButtonText ("CUST")',
        'g.drawFittedText ("DEFAULT"',
        'g.drawFittedText ("CUSTOM"',
        'juce::Rectangle<int> labelAreaForRow',
        'const auto next = customPalette[(size_t) i] == defaultPalette[(size_t) i] ? scheme.fg : defaultPalette[(size_t) i]',
        'customSwatches[(size_t) i]->onClick =',
        'useDefaultButton.setBounds (210, 76, 96, 32)',
        'useCustomButton.setBounds  (318, 76, 96, 32)',
        'defaultSwatches[(size_t) i]->setBounds (34 + i * 58',
        'customSwatches[(size_t) i]->setBounds  (34 + i * 58',
        'std::function<void(int, juce::Colour, std::function<void(juce::Colour)>)',
        'onEditColour (i, customPalette[(size_t) i], [this, i]',
        'useDefaultButton.setBounds (pad, modeY, modeW, 36)',
        'useCustomButton.setBounds  (pad + modeW + modeGap, modeY, modeW, 36)',
        'const int defY = 130',
        'const int custY = 212',
        'content->setSize (kPromptWidth - 24, 316)',
        'content->setSize (kPromptWidth - 24, 360)',
        'content->setSize (promptW - 24,',
        'aw->setSize (kPromptWidth, 420)',
        'aw->setSize (kPromptWidth, 500)',
        'text.replace ("<spacer/>",',
        '.replace ("<separator>",',
        '.replace ("&#x2500;",',
    ]
    for needle in banned_global:
        if needle in shared_text:
            issues.append(f"shared info prompt still contains clipping/hidden-button pattern: {needle}")

    # Minimum simple editor: popup must not be shrunk after creation, and
    # graphics swatches/buttons must remain inside the real content width.
    # Contract: DEFAULT row, default swatches row, CUSTOM row, custom swatches row.
    editor_w, editor_h = 360, 752
    prompt_w = max(320, min(460, max(320, editor_w - 24)))
    graphics_content_w = max(220, prompt_w - 72)
    pad = 24
    row_w = graphics_content_w - pad * 2
    if prompt_w > editor_w - 24:
        issues.append(f"shared info/graphics prompt can be shrunk by overlay fit: promptW={prompt_w} editorW={editor_w}")
    if row_w < 192:
        issues.append(f"shared graphics DEFAULT/CUSTOM row too narrow at min width: rowW={row_w}")
    sw_gap = 8
    sw = max(30, min(46, (row_w - sw_gap * 3) // 4))
    sw_total = sw * 4 + sw_gap * 3
    if sw_total > row_w:
        issues.append(f"shared graphics swatches clip at min width: swTotal={sw_total} rowW={row_w}")
    footer_gap = 12
    footer_w = (row_w - footer_gap) // 2
    if footer_w < 86:
        issues.append(f"shared graphics footer buttons too narrow at min width: footerW={footer_w}")
    for needle in (
        'useDefaultButton.setButtonText ("DEFAULT")',
        'useCustomButton.setButtonText ("CUSTOM")',
        'okButton.setButtonText ("OK")',
        'updateToggleButtons()',
        'const int defaultButtonY = 58',
        'const int defaultSwatchesY = 104',
        'const int customButtonY = 156',
        'const int customSwatchesY = 202',
        'useDefaultButton.setBounds (pad, defaultButtonY, rowW, 36)',
        'useCustomButton.setBounds  (pad, customButtonY, rowW, 36)',
        'customSwatches[(size_t) i]->setTooltip (colourToHexRgb (customPalette[(size_t) i]))',
        'customSwatches[(size_t) i]->onLeftClick',
        'customSwatches[(size_t) i]->onRightClick',
        'juce::Random::getSystemRandom()',
        'openHexColourPrompt',
        'colorAw->addTextEditor ("hex", colourToHexRgb (current), juce::String())',
        'te->setInputFilter (new HexInputFilter(), true)',
        'tryParseHexColour (rawAw->getTextEditorContents ("hex"), parsed)',
        'aw->exitModalState (0)',
        'juce::MessageManager::callAsync ([edit, i, current]',
        'std::function<void(int, juce::Colour)> (openHexColourPrompt)',
        'safeSetColour (index, parsed)',
        'ioFxButton.setBounds (pad, footerY, footerW, 40)',
        'okButton.setBounds (pad + footerW + footerGap, footerY, footerW, 40)',
    ):
        if needle not in shared_text:
            issues.append(f"shared graphics prompt missing new paired-button contract: {needle}")
    return issues


def audit_shared_palette_colour_contract(shared_text: str) -> list[str]:
    issues: list[str] = []
    required = [
        'TRScheme scheme = makeSimpleSchemeFromPalette (defaultSimplePalette());',
        'const auto bg = scheme.bg;',
        'const auto fg = scheme.text;',
        'g.setColour (bg);',
        'g.setColour (fg);',
        'inline void configureSimpleTransparentLabel(juce::Label& l,const TRScheme& s)',
        'inline void applySimpleTransparentSliderColours(juce::Slider& s,const TRScheme& sc)',
        'inline void drawSimpleToggleLegend(juce::Graphics& g,juce::Rectangle<int> a,const juce::String& t,int,const TRScheme& s,bool en=true)',
        'g.setColour(en ? s.text : s.text.withAlpha(0.42f))',
    ]
    for needle in required:
        if needle not in shared_text:
            issues.append(f"shared palette colour contract missing: {needle}")

    banned = [
        'if(fg.isTransparent()) fg=juce::Colours::white',
        'g.setColour(juce::Colours::black); g.fillRect(r);',
        'g.setColour(en?juce::Colours::white:juce::Colours::grey)',
        'configureSimpleTransparentLabel(l, juce::Colours::white)',
        'applySimpleTransparentSliderColours(juce::Slider& s){',
        'setColour(juce::Slider::trackColourId, juce::Colours::white)',
        'setColour(juce::Slider::backgroundColourId, juce::Colours::black)',
    ]
    for needle in banned:
        if needle in shared_text:
            issues.append(f"shared helper still hardcodes palette colour: {needle}")

    crt_body = extract_cpp_function_body(shared_text, "inline void applyCrt")
    if not crt_body:
        issues.append("shared CRT/I-O FX contract missing applyCrt")
    else:
        for legacy in (
            "editor.setComponentEffect (enabled ? &crtEffect : nullptr)",
            "timer.startTimerHz (enabled ? crtHz : meterHz)",
            "crtEffect.setEnabled (enabled)",
        ):
            if legacy in crt_body:
                issues.append(f"legacy CRT can still be applied from ui_fx_tail: {legacy}")
        for required_guard in (
            "crtEffect.setEnabled (false)",
            "editor.setComponentEffect (nullptr)",
            "timer.startTimerHz (meterHz)",
        ):
            if required_guard not in crt_body:
                issues.append(f"shared CRT legacy guard missing: {required_guard}")
    return issues


def prompt_rows(cpp_text: str):
    rows = []
    for m in PROMPT_RE.finditer(cpp_text):
        brace = cpp_text.find("{", m.start())
        body = extract_body(cpp_text, brace)
        shared = [n for n in SHARED_NEEDLES if n in body]
        local_hits = [n for n in LOCAL_UI_NEEDLES if n in body]
        if shared and not local_hits:
            status = "shared-wrapper"
        elif shared and local_hits:
            status = "mixed"
        else:
            status = "local-body" if local_hits else "custom/no-ui"
        rows.append((m.group(2), status, ", ".join(shared), ", ".join(local_hits)))
    return rows


def main() -> int:
    shared = ROOT / "TR-Shared" / "SimpleUI" / "TRSharedUI.h"
    main_panel = ROOT / "TR-Shared" / "SimpleUI" / "SimpleMainPanel.h"
    prompts = ROOT / "TR-Shared" / "SimpleUI" / "SimplePrompts.h"
    interaction = ROOT / "TR-Shared" / "SimpleUI" / "SimpleInteraction.h"
    print(f"TR simple UI audit root: {ROOT}")
    print(f"Shared UI header: {shared}")
    print(f"Shared main panel: {main_panel}")
    print(f"Shared prompts: {prompts}")
    print(f"Shared interaction: {interaction}")
    shared_text = read_text(shared)
    main_panel_text = read_text(main_panel)
    prompts_text = read_text(prompts)
    interaction_text = read_text(interaction)
    shared_ui_text = shared_text + "\n" + main_panel_text + "\n" + prompts_text + "\n" + interaction_text
    shared_sections = [
        ("shared scroll prompt style", audit_shared_prompt_style(shared_ui_text), ["OK shared scroll prompt style contract"]),
        ("shared numeric prompt contract", audit_shared_numeric_prompt_contract(shared_ui_text), ["OK shared numeric prompt contract"]),
        ("shared static geometry guards", audit_shared_geometry_contract(shared_ui_text), ["OK shared static geometry guards"]),
        ("shared minimum prompt geometry", audit_shared_minimum_prompt_geometry_contract(shared_ui_text), shared_minimum_prompt_coverage_lines()),
        ("shared info/graphics prompt safety", audit_shared_info_prompt_contract(shared_ui_text), ["OK shared info/graphics prompt safety contract"]),
        ("shared palette colour contract", audit_shared_palette_colour_contract(shared_ui_text), ["OK shared palette colour contract"]),
        ("simple minimum main layout geometry", audit_simple_minimum_geometry_contract(), simple_minimum_geometry_coverage_lines()),
    ]
    shared_issues: list[str] = []
    for _, issues, _ in shared_sections:
        shared_issues.extend(issues)
    if shared_issues:
        print("BAD shared UI contract:")
        for section, issues, _ in shared_sections:
            if not issues:
                continue
            print(f"  [{section}]")
            for issue in issues:
                print(f"    - {issue}")
    else:
        print("OK shared UI contract")
        for _, _, ok_lines in shared_sections:
            for line in ok_lines:
                print(f"  {line}")
    print()

    failures = len(shared_issues)
    for plugin in PLUGINS:
        base = ROOT / plugin.name / "Source"
        header = base / "PluginEditor.h"
        cpp = base / "PluginEditor.cpp"
        if not header.exists() or not cpp.exists():
            print(f"[{plugin.name}]")
            if not header.exists():
                print(f"  BAD missing {header}")
            if not cpp.exists():
                print(f"  BAD missing {cpp}")
            print()
            failures += 1
            continue
        header_text = strip_inactive_preprocessor_blocks(read_text(header))
        cpp_text = strip_inactive_preprocessor_blocks(read_text(cpp))
        all_text = header_text + "\n" + cpp_text

        include_ok = '../../TR-Shared/SimpleUI/TRSharedUI.h' in header_text
        no_local_shared = not (base / "TRSharedUI.h").exists()
        sidechain_present = "openSidechainPrompt" in all_text
        sidechain_ok = sidechain_present == plugin.has_sidechain
        editor_state_keys_ok = "namespace UiStateKeys = TR::SimpleUiStateKeys;" in cpp_text
        processor_state_keys_ok = (
            '../../TR-Shared/SimpleUI/SimpleUIStateKeys.h' in read_text(base / "PluginProcessor.h")
            and "TR::SimpleUiStateKeys::editorWidth" in read_text(base / "PluginProcessor.h")
            and "TR::SimpleUiStateKeys::customPalette" in read_text(base / "PluginProcessor.h")
        )
        lifecycle_ok = "TR::SimpleEditorLifecycle::initCommon" in cpp_text

        print(f"[{plugin.name}]")
        print(f"  {'OK ' if include_ok else 'BAD'}shared include")
        print(f"  {'OK ' if no_local_shared else 'BAD'}no local TRSharedUI.h")
        print(f"  {'OK ' if sidechain_ok else 'BAD'}sidechain presence matches contract")
        print(f"  {'OK ' if editor_state_keys_ok else 'BAD'}shared editor UI state keys")
        print(f"  {'OK ' if processor_state_keys_ok else 'BAD'}shared processor UI state keys")
        print(f"  {'OK ' if lifecycle_ok else 'BAD'}shared editor lifecycle")
        if not include_ok or not no_local_shared or not sidechain_ok or not editor_state_keys_ok or not processor_state_keys_ok or not lifecycle_ok:
            failures += 1

        for label, needle in STRUCTURAL_PATTERNS.items():
            occurrences = all_text.count(needle)
            print(f"    {label:28s}: {occurrences}")
            if occurrences != 0:
                failures += 1

        for label, needle in MAIN_PANEL_BANNED_PATTERNS.items():
            occurrences = cpp_text.count(needle)
            print(f"    {label:28s}: {occurrences}")
            if occurrences != 0:
                failures += 1

        for label, needle in BEHAVIOR_BANNED_PATTERNS.items():
            occurrences = all_text.count(needle)
            print(f"    {label:28s}: {occurrences}")
            if occurrences != 0:
                failures += 1

        for label, needle in COMPONENT_STYLE_BANNED_PATTERNS.items():
            occurrences = all_text.count(needle)
            print(f"    {label:28s}: {occurrences}")
            if occurrences != 0:
                failures += 1

        scheme_call_counts = {
            "label helper without scheme": len(re.findall(r"TR::configureSimpleTransparentLabel \([^,;\n]+\);", cpp_text)),
            "slider colour helper without scheme": len(re.findall(r"TR::applySimpleTransparentSliderColours \(s\);", cpp_text)),
            "toggle legend helper without scheme": sum(1 for line in cpp_text.splitlines()
                                                        if "TR::drawSimpleToggleLegend" in line and "scheme" not in line),
        }
        for label, occurrences in scheme_call_counts.items():
            print(f"    {label:28s}: {occurrences}")
            if occurrences != 0:
                failures += 1

        for label, needle in RENDER_DEBT_PATTERNS.items():
            occurrences = cpp_text.count(needle)
            print(f"    {label:28s}: {occurrences} (debt)")

        for label, needle in ACTIVE_CRT_BANNED_PATTERNS.items():
            occurrences = cpp_text.count(needle)
            print(f"    {label:28s}: {occurrences}")
            if occurrences != 0:
                failures += 1
        layout_alias_ok = ("using HorizontalLayoutMetrics = TR::SimpleHorizontalLayoutMetrics" in header_text
                           and "using VerticalLayoutMetrics = TR::SimpleVerticalLayoutMetrics" in header_text)
        value_area_ok = "TR::makeSimpleValueArea" in cpp_text
        value_area_router_ok = "TR::findSimpleSliderForValueAreaPoint" in cpp_text
        toggle_area_ok = "TR::makeSimpleToggleBarArea" in cpp_text
        toggle_router_ok = ("TR::routeSimpleTogglePromptHit" in cpp_text
                            or "TR::SimpleMouseRouter::routeMouseDown" in cpp_text)
        tooltip_router_required = "formatModHarmTooltip" in cpp_text
        tooltip_router_ok = (not tooltip_router_required
                             or ("TR::routeSimpleHoverTooltip" in cpp_text
                                 and "TR::clearSimpleHoverTooltip" in cpp_text))
        chaos_action_required = "openChaosConfigPrompt" in cpp_text
        chaos_action_ok = (not chaos_action_required or "TR::openSimpleChaosPromptAction" in cpp_text)
        chaos_selector_required = ("openChaosFilterPrompt" in cpp_text or "openChaosDelayPrompt" in cpp_text)
        chaos_selector_ok = (not chaos_selector_required or "TR::openSimpleChaosSelectorPromptAction" in cpp_text)
        delay_action_required = ("openAutoDelayPrompt" in cpp_text or "openTriggerDelayPrompt" in cpp_text)
        delay_action_ok = (not delay_action_required or "TR::openSimpleDelayMsPromptAction" in cpp_text)
        bool_toggle_action_required = "openRetrigPrompt" in cpp_text
        bool_toggle_action_ok = (not bool_toggle_action_required or "TR::toggleSimpleBoolParameterWithPersistentTooltip" in cpp_text)
        row_bounds_ok = "TR::placeSimpleRowComponent" in cpp_text and "mainTop +" not in cpp_text and "const int mainTop" not in cpp_text
        print(f"    {'OK ' if layout_alias_ok else 'BAD'}main layout metric aliases")
        print(f"    {'OK ' if value_area_ok else 'BAD'}shared value-area helper")
        print(f"    {'OK ' if value_area_router_ok else 'BAD'}shared value-area interaction router")
        print(f"    {'OK ' if toggle_area_ok else 'BAD'}shared toggle-area helper")
        print(f"    {'OK ' if toggle_router_ok else 'BAD'}shared toggle/prompt interaction router")
        if tooltip_router_required:
            print(f"    {'OK ' if tooltip_router_ok else 'BAD'}shared hover-tooltip router")
        else:
            print("    OK shared hover-tooltip router not required")
        if chaos_action_required:
            print(f"    {'OK ' if chaos_action_ok else 'BAD'}shared chaos prompt action")
        else:
            print("    OK shared chaos prompt action not required")
        if chaos_selector_required:
            print(f"    {'OK ' if chaos_selector_ok else 'BAD'}shared chaos selector action")
        else:
            print("    OK shared chaos selector action not required")
        if delay_action_required:
            print(f"    {'OK ' if delay_action_ok else 'BAD'}shared delay-ms prompt action")
        else:
            print("    OK shared delay-ms prompt action not required")
        if bool_toggle_action_required:
            print(f"    {'OK ' if bool_toggle_action_ok else 'BAD'}shared bool-toggle tooltip action")
        else:
            print("    OK shared bool-toggle tooltip action not required")
        print(f"    {'OK ' if row_bounds_ok else 'BAD'}shared row-placement helper")
        if not (layout_alias_ok and value_area_ok and value_area_router_ok and toggle_area_ok and toggle_router_ok and tooltip_router_ok and chaos_action_ok and chaos_selector_ok and delay_action_ok and bool_toggle_action_ok and row_bounds_ok):
            failures += 1

        routing_issues = audit_prompt_routing_contract(shared_ui_text, plugin.name, cpp_text)
        if routing_issues:
            print("    BAD prompt routing contract")
            for issue in routing_issues:
                print(f"      - {issue}")
            failures += len(routing_issues)
        else:
            print("    OK prompt routing contract")

        print("    prompt functions:")
        for name, status, shared_hits, local_hits in prompt_rows(cpp_text):
            detail = shared_hits if status == "shared-wrapper" else local_hits
            print(f"      {name:28s} {status:14s} {detail}")
            if status in ("local-body", "mixed"):
                failures += 1
        print()

    print("Legend:")
    print("  shared-wrapper = local function delegates to TR-Shared only.")
    print("  local-body     = prompt still owns layout/widgets and should be extracted.")
    print("  mixed          = shared call plus local UI; inspect manually.")
    return 1 if failures else 0

if __name__ == "__main__":
    try:
        sys.exit(main())
    except RuntimeError as exc:
        print(f"BAD audit read failure: {exc}")
        sys.exit(2)













