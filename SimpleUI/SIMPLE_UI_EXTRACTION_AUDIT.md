# Simple Plugins UI/DSP Extraction Audit

Scope: `FREQ-TR`, `DISP-TR`, `ECHO-TR`, `GRA-TR`, `STRE-TR`.

This document records what is genuinely shared now, what remains local, and which local differences are justified product differences instead of UI drift.

## Phase 1A Completed

- Added shared `TR::PromptBar` and `TR::UnitInputFilter` in `TR-Shared/SimpleUI/TRSharedUI.h`.
- Added shared prompt creation/shell helpers: `createPromptAlertWindow`, `preparePromptShell`, and `presentEditorOwnedPrompt`.
- Migrated filter prompts in `FREQ-TR`, `DISP-TR`, `ECHO-TR`, `GRA-TR`, and `STRE-TR` away from local bar/input-filter copies.
- Migrated simple-plugin prompt creation away from direct `new juce::AlertWindow` + `setLookAndFeel` repetition.
- Built and deployed all five simple plugins successfully after the extraction.
- Migrated simple prompt families to shared wrappers: numeric, filter, sidechain, graphics palette/I/O FX, info, mix/send, MIDI/channel-delay, chaos config, scrollable percent, integer-bar and ECHO grain.
- Migrated SAT-TR/CAB-TR loader prompt ownership to shared modal helpers: no local `enterModalState`, no local `new juce::AlertWindow`, no nested local colour modal remains.


## Current Shared Pieces

| Area | Status | Notes |
| --- | --- | --- |
| LookAndFeel | Shared | Plugins use `TR::SimpleLookAndFeel`; local `MinimalLNF` implementations are gone. |
| Bar base + I/O meter painting | Mostly shared | Plugins derive bars from `TR::SimpleBarSliderBase`; per-plugin wrappers remain only to expose owner-specific prompts/value text. |
| Horizontal layout metrics | Shared | `TR::buildSimpleHorizontalLayout`; wrappers are acceptable thin adapters. |
| Vertical layout rhythm | Shared | `TR::buildSimpleVerticalLayout`; plugin-specific values must be limited to row counts and feature presence. |
| Basic numeric/hex/pct/unit filters | Shared | `TR::NumericInputFilter`, hex/pct filters and filter-prompt `TR::UnitInputFilter` are shared. |

## Current Local Pieces That Still Can Drift

| Area | Risk | Recommendation |
| --- | --- | --- |
| Prompt shell | Shared | Creation, shell helpers and modal presentation wrappers are shared for simple plugins; SAT/CAB now use shared modal ownership too. |
| Prompt bar/input primitives | Shared | `TR::PromptBar` and `TR::UnitInputFilter` are shared. |
| Prompt rows | Mostly shared | Major prompt families delegate to shared wrappers; keep new rows declarative rather than local geometry. |
| Toggle label areas and button grid | Shared for simple layout | ECHO overlap was fixed by moving layout rhythm to shared helpers; future row-count differences must be declarative. |
| Palette popup | Shared | `openGraphicsPopupShared` owns four-color palette and I/O FX layout for simple plugins. |
| I/O FX state bridge | Mostly shared | Paint is shared; plugin wrappers should remain thin around parameter binding. |
| Value formatters | Medium | Continue extracting Hz/kHz, ms/s, dB, percent, mod X/H-step formatting when touched. |
| FilterBar/DualMixBar wrappers | Medium | Paint/interaction should be shared; plugin only supplies parameter IDs/callbacks. |
| DSP gain/routing/meters | Medium | Safe to extract after UI prompts: `SimpleGain`, `SimpleRouting`, `SimpleMeters`. |
| DSP wet filter/chaos | Higher | Extract only with placement policy. DISP/ECHO have in-core placement and should not be forced into a global shell. |

## Plugin-Specific Layout Contract

Only these differences should remain in simple plugins:

| Plugin | Main rows | Collapsed utility rows | Sidechain row | Product reason |
| --- | ---: | ---: | --- | --- |
| FREQ-TR | 10 | 3 | Yes | Most dense modulation/frequency UI. Reference for compact/menu spacing. |
| DISP-TR | 8 | 1 | Yes | Fewer main controls, sidechain-capable. |
| ECHO-TR | 9 | 2 | Yes | Echo controls plus `REPL/OFF`, sidechain-capable. |
| GRA-TR | 7 | 3 | No | Grain/audio-trigger utility rows, no sidechain. |
| STRE-TR | 7 | 2 | No | Stretch utility rows, no sidechain. |

If a plugin needs different row counts, it must declare that in `SimpleVerticalLayoutConfig`; it must not invent local offsets, ad-hoc gaps, or local button-row math.

## Best Next Extraction Order

1. **Keep audits mandatory**: `audit_simple_ui_contract.py`, `audit_simple_dsp_contract.py`, and `audit_loader_ui_contract.py` are the source of truth before/after UI extraction work.
2. **Reduce remaining thin wrappers**: simple-plugin `BarSlider` wrappers and value text callbacks can shrink further, but only if behavior stays declarative.
3. **Shared value formatters and unit validators**: frequency/time/gain/H-step display should become a shared utility layer.
4. **DSP `SimpleGain`, `SimpleRouting`, `SimpleMeters`**: continue behavior-preserving extraction.
5. **DSP wet filter/chaos with placement policies**: only after the safe infrastructure is proven.
6. **SAT/CAB convergence**: loader-family prompt content can later reuse simple prompt row specs, but modal ownership is already shared.

## What Not To Generalize Yet

| Area | Reason |
| --- | --- |
| Whole `processBlock` shell | Too risky: ECHO/DISP/STRE/GRA have different in-core hook points. |
| ECHO grain DSP | Product-specific and still evolving. Keep local. |
| DISP/ECHO chaos placement | Not equivalent to FREQ/GRA/STRE post-core placement. Needs policy first. |
| Full prompt behavior by copying one plugin | Wrong abstraction. Build rows declaratively instead. |

## Acceptance Rule

A change is not complete just because it compiles. For shared UI work, the audit must answer:

- Are the same primitives used?
- Are only declared row counts different?
- Are prompt rows using the same shell, bar height, unit gap and validators?
- Are palette and I/O meter behaviors driven by one helper?
- Did all five simple plugins compile after the shared change?
