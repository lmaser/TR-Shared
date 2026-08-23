# DSP-effective control states

Status: release contract approved on 2026-07-30.

Source handoff: `../../../DesignReference/TR-DSP-UIUX-HANDOFF-20260730.md`.

This contract changes presentation and interaction only. Parameter IDs, APVTS
choice indexes, serialized values, presets and DSP equations remain unchanged.
Automation metadata follows the release policy below.

## Limiter family rule

The seven release plugins expose `LIMIT MODE`, `LIMIT QUALITY` and `THRESHOLD`.

| LIMIT MODE | LIMIT QUALITY | THRESHOLD |
| --- | --- | --- |
| NONE | disabled | disabled |
| WET | disabled | enabled |
| GLOBAL | enabled | enabled |

Disabling `LIMIT QUALITY` never overwrites `lim_quality`. WET always processes
with Fast internally. The disabled-state explanation names that fact and directs
the user to GLOBAL for Clean or True Peak.

## Engine-specific controls

- STRE Grain keeps the `WINDOW` macro visible but disabled. Grain duration is
  controlled by `GRAIN`; per-engine Window state remains stored and restorable.
- FREQ Allpass keeps `WINDOW` visible but disabled. `WINDOW` controls only the
  Linear FIR path. `MAX WINDOW` remains available through the latency/PDC route.

## Qualified presentation

- SAT retains oversampling indexes `x1, x2, x4, x8, x16`. Index 4 is displayed
  as `x16 EXP.` and described as experimental/offline. It remains loadable and
  selectable for deterministic legacy preset and automation behavior.
- FREQ Window values remain numeric. A compact tooltip describes 128/256 as
  legacy, 512 as fast, 1024 as production/recommended and 2048 as high quality.
- STRE Amount and Pitch tooltips disclose the real-time capture limit at extreme
  4x combinations without claiming independent behavior or adding a UI clamp.

No latency number is displayed by this revision. Any future latency display must
read current processor latency and host sample rate instead of using fixed 48 kHz
evidence.

## Alignment and automation follow-up

The compensated alignment presentation is defined in
`COMPENSATED_ALIGNMENT.md`.

Configuration values that can rebuild latency persist but are no longer exposed
as host automation: all seven `lim_mode` and `lim_quality`; FREQ/STRE `align`,
`pdc` and `max_window`; SAT `oversample` and `align`; CAB `align`. SAT `route`
remains automatable as a documented creative exception.

Limiter latency reporting is automatic and independent of any visible PDC
switch. UI copy must not imply otherwise.
