# FREQ-TR human MAIN migration contract

Status: implemented and accepted; retained as migration history.

The migration changes presentation only. All 59 musical APVTS parameters, three
musical states, automation IDs, presets, DSP and the carrier signature are kept.

## Workspaces

FREQ exposes exactly `MAIN` and `I/O`. The former CORE/SHAPE/CTRL classification
is retired. The four persistent macros remain FREQ, ENGINE, FEEDBACK and MIX.
ENGINE no longer opens a duplicate prompt.

## MAIN

Direct order:

1. MOD, with its HARMONIC configuration prompt.
2. HARM, substituted in place by SHADOW while Sidechain is active.
3. BIAS.
4. FOCUS.
5. COMB.
6. WINDOW, ALIGN, PDC and HILBERT MODE while ENGINE is in Frequency Shifter.
7. MAX WINDOW while PDC is active in Frequency Shifter.
8. POLARITY.
9. JITTER.
10. STYLE.
11. CHAOS FILTER followed in place by FILTER AMOUNT and FILTER SPEED when active.
12. CHAOS DELAY followed in place by DELAY AMOUNT and DELAY SPEED when active.

The MAIN flow closes with SYNC, RETRIG, MIDI and SIDECHAIN as ordinary scrollable
rows. RETRIG remains disabled until SYNC is active. MIDI and SIDECHAIN keep visible
routes for their source/session prompts; they do not create a second footer surface.

## I/O

Fixed actions remain FILTER OPTIONS then ROUTING. The scroll order remains paired
INPUT/OUTPUT meters, PAN, MIX MODE, conditional DRY/WET, LIMIT MODE, LIMIT QUALITY
and THRESHOLD.

## Acceptance

- Definition validation reports no missing, duplicate or orphaned parameter.
- AM/RM does not show Frequency-Shifter-only rows; entering FS inserts them in
  MAIN and retains their prior values.
- BIAS and FOCUS are direct rows and ENGINE has no route button.
- The terminal source rows scroll normally and no label or route clips at 448 px.
- MAIN, FS-context MAIN and I/O render probes pass.
- Shared probe, Release VST3 build and deploy hash verification pass.
