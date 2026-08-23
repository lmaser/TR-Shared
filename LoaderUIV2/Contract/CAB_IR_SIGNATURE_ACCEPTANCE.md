# CAB-TR IR signature acceptance contract

## Scope

This gate covers the CAB loader signature and shared scope navigation. It does
not alter CAB audio behaviour, parameter ranges, task ownership or preset state.

## Source fidelity

- The trace is derived from the final `IRLoaderState::impulseResponse` prepared
  for convolution, never reconstructed from parameter values in the editor.
- START/END, SIZE, RESO, INVERT, NORMALIZE, REVERSE and ENV must produce a new
  preview after the existing debounced IR rebuild completes.
- FRED/ANGLE, POS/DISTANCE, VARIATION, filters, offset, pan, mix, routing and I/O
  must not alter waveform geometry.
- Preview publication is bounded and thread-safe. Paint never accesses the live
  IR buffer and the audio thread performs no preview work.

## Geometry

- Canonical loader shell: `480 x 560` logical pixels.
- Circular A/B/C selector: two solid triangles flank the current signature label
  inside the full-width signature. GLOBAL occupies the separate fixed 44 px footer dock.
- Signature band: 140 px high, using the loader-family hierarchy.
- The waveform is display-trimmed at -80 dB relative to peak with 2% context.
- Each horizontal pixel bucket preserves minimum and maximum sample extrema.
- Baseline, waveform and text remain clipped to the signature bounds.

## States and interaction

- IR: scope, duration and file name are readable; the prepared waveform is shown.
- CLEAN: a unit-impulse identity mark is shown; no fabricated IR tail appears.
- EMPTY/MISSING/BYPASSED: state appears once in the heading above a stable
  baseline; the graph body contains no duplicate status text or fake waveform.
- An IR scope without a file is EMPTY even when its enable parameter is off.
- GLOBAL: the selected routing topology and A/B/C availability are shown.
- A signature or body drop targets the selected loader.
- Scope selection preserves task and per-task scroll position.
- Keyboard left/right traverses A/B/C circularly; focus follows only the active button.
- The one-page GLOBAL console exposes `LOADER AUTO ALIGN` and `ALIGN + DI`
  without task navigation. Loader auto-alignment is not host compensation.

## Accessibility and performance

- Main trace is at least 2 logical pixels at 1x.
- State is conveyed by geometry/text as well as colour.
- Reduced Motion removes live activity only; the static kernel remains visible.
- Validate Base/Dark/Light at 100%, 125% and 150% scale.
- UI polling copies at most a fixed 192-point preview snapshot, performs no
  periodic heap allocation and causes no IR rebuild.
