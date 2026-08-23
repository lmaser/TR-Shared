# Compensated alignment presentation

Status: approved UI/UX contract on 2026-07-31.

Backend source:
`../../../DesignReference/TR-DSP-UIUX-HANDOFF-20260730.md`, section
`PDC/alignment follow-up for UI/UX`.

This is a presentation contract. It must not add parameter IDs, change DSP
latency equations, reorder choices or migrate stored values.

## Product scope

FREQ-TR and STRE-TR retain the existing `align` and `pdc` parameters:

- `align` is `DRY/WET ALIGN`. It delays internal dry or reference paths.
- `pdc` is `HOST COMP`. It reports engine latency to the host and does not delay
  audio by itself.

CAB-TR and SAT-TR alignment is a different operation. Their action is named
`LOADER AUTO ALIGN`; it performs loader/DI correlation and must never be labelled
as host compensation.

## Primary mode

FREQ-TR and STRE-TR expose one primary alignment mode with two destinations:

| Visible mode | `align` | `pdc` | Meaning |
| --- | ---: | ---: | --- |
| `LIVE` | 0 | 0 | Uncompensated creative/live operation |
| `COMPENSATED` | 1 | 1 | Recommended production alignment |

The two legacy mixed combinations are represented without mutation:

| Stored state | Visible status |
| --- | --- |
| Align on, PDC off | `CUSTOM` |
| Align off, PDC on | `CUSTOM` |

`CUSTOM` is derived and not directly selectable. While it is active, neither
primary destination is shown as selected. The exact two switches remain visible
in Advanced. Selecting `LIVE` or `COMPENSATED` writes both existing parameters
as one user gesture. Opening the panel, refreshing it or loading state never
writes either parameter.

Fresh instances visibly resolve to `COMPENSATED`. Old states resolve from their
stored pair, including `LIVE` and both `CUSTOM` combinations.

## Advanced controls

The alignment panel order is stable:

1. Primary `LIVE / COMPENSATED` mode and derived `CUSTOM` status.
2. `DRY/WET ALIGN`.
3. `HOST COMP`.
4. `MAX WINDOW`.

Advanced controls bind directly to the existing APVTS parameters. The primary
mode is a composite UI control, not a new musical parameter and not serialized.

For STRE-TR, the copy explains that engine compensation applies to FFT1/FFT2.
The primary mode remains readable regardless of the selected engine so a fresh
instance and restored state are never visually ambiguous.

## Automation and persistence

The following values persist in processor state but are non-automatable:

- All seven release plugins: `lim_mode`, `lim_quality`.
- FREQ-TR and STRE-TR: `align`, `pdc`, `max_window`.
- SAT-TR: `oversample`, `align`.
- CAB-TR: `align`.

SAT-TR `route` remains automatable as an explicit creative exception. The UI
must not invent automation for the composite alignment control.

## Interaction and accessibility

- `LIVE` and `COMPENSATED` are keyboard reachable and announce their complete
  effect, not only a visual label.
- `CUSTOM` announces the exact stored pair through accessible description and
  tooltip.
- Disabled or contextually inactive controls retain their stored values.
- No fixed sample count or fixed-rate latency is displayed. A future latency
  readout must query current processor latency and host sample rate.

## Acceptance

1. A fresh FREQ/STRE instance displays `COMPENSATED` without a UI write.
2. `LIVE` writes Align off and PDC off exactly once each.
3. `COMPENSATED` writes Align on and PDC on exactly once each.
4. Both mixed legacy pairs display `CUSTOM` and remain unchanged on open/refresh.
5. Advanced edits update the primary display immediately.
6. Preset and state recall preserve all four combinations.
7. CAB/SAT use loader-alignment terminology and never mention host PDC.
8. Parameter metadata probes confirm the non-automatable policy above.
