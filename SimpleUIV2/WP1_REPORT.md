# WP1 - General SimpleUIV2 core

**Status:** closed in isolated recovery workspace
**Date:** 2026-07-22
**Working copy:** `C:\temp\TR-SimpleUIV2-WP1-20260722`
**Target after storage recovery:** `TR-Shared/SimpleUIV2`

## Delivered contract

- Compiled C++17 API `TR::SimpleUIV2`, version `0x00020003`.
- Product-neutral plugin, page, group, control, prompt, inspector, preset and visual-signature descriptors.
- Definition validation for unique classification, four generic tasks, one-to-four macros, visible contextual-action routes and one nesting level.
- Conditions, visibility, enabled state and mode substitution without destroying hidden bindings.
- Binding store with explicit ownership and deterministic destruction through an adapter factory.
- Separate global preferences, UI instance state and musical state; reduced motion has final authority.
- Preset payload filtering that excludes UI state and unknown values.
- Accessibility and layout tokens for the approved `540x752` canvas.
- Logical layout for one-to-four macros and one/two-column task groups.

## Fixtures and gates

Six synthetic definitions cover:

- One, two, three and four macros without filler controls.
- With and without sidechain.
- Independent HP and LP controls.
- Mode-dependent substitution.
- Advanced controls in a one-level inspector.
- Contextual action with a visible equivalent.

The probe verifies definition validation, condition resolution, binding lifetime, state separation, preset filtering, tokens and non-overlapping layouts at `420x752` and `540x752`.

## Verification

- Contract audit: passed, six production source/header files.
- MSVC Release x64: passed with `/W4 /WX`.
- MSVC Debug x64: passed with `/W4 /WX`.
- Probe: passed in both configurations.
- WP0 parameter manifest SHA-256: `FF8EDD920D7CAD08452D95BAC03FFE91FF890123E504964D9DFD5BABB7CC08F8`.
- WP0 capability manifest SHA-256: `830A8D6483D497BF5F03F0C6DAFA2BBCCE8620FECED97475453FF26693D0D9C1`.

## Boundary

WP1 intentionally contains no JUCE components and no concrete plugin definition. `ParameterBinding` is the lifetime boundary consumed by the future JUCE/APVTS factory. ECHO integration, widgets, real attachments, prompts and rendering remain WP2/WP3 work.

No files from this isolated workspace have been copied back to `E:`. The target volume still reports `Warning / Spot Fix Needed` and must be repaired or remounted before migration.
