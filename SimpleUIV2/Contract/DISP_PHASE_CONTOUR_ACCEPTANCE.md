# DISP-TR phase contour acceptance

## Scope

This contract covers the shared 408 x 72 logical-pixel signature band. It does not
change plugin dimensions, macro order, DSP output or parameter ownership.

## Required states

1. Zero stages: the same 2.6 px master stroke is flat; it is not replaced by a
   separate baseline primitive.
2. Single stage: the master remains visibly displaced from its flat state.
3. Pinch morph: low SHAPE is a broad bipolar transition and high SHAPE is one
   concentrated positive crest around the effective centre.
4. Deep cascade: SERIES 1 through 4 adds exact parallel fibres without changing
   the master depth.
5. Bipolar feedback: equal positive and negative magnitudes preserve centre and
   spread while reversing the phase of a bounded static tension wave.
6. ALT: at most four oblique incisions remain legible at 100%, 125% and 150% scale.
7. DUAL: one subordinate profile is centred one octave below the primary profile
   without creating another baseline.

## Geometry assertions

- Baseline is always at normalized y = 0.5.
- Every contour remains inside the 5%..95% horizontal safety guard.
- Increasing effective centre frequency moves the contour right on a logarithmic
  axis without changing its semantic ordering.
- At fixed centre, stages and series, SHAPE morphs continuously from transition
  through shoulder and crest to delta.
- STAGES 0 produces zero contour amplitude without changing master stroke weight.
- SERIES line count is exact from one through four and does not alter master depth.
- Feedback, ALT and MIX do not alter centre or spread.

## Motion assertions

- Only effective processor telemetry may move the contour.
- Feedback is readable as static geometric tension; it does not require animation.
- Reduced Motion adopts a stable snapshot and retains all non-temporal distinctions.
- Output activity may alter bounded alpha but cannot alter topology, stage count or
  frequency geometry.

## DSP telemetry contract

- The processor publishes one normalized scalar snapshot after each completed
  audio block.
- The snapshot contains effective centre, stages, series, shape, feedback magnitude,
  feedback polarity, ALT, topology and activity.
- Frequency and shape represent the effective runtime values after MIDI, MOD,
  sidechain, jitter and safety clamping rather than raw APVTS values.
- Telemetry is read-only UI state. It is not automatable and is excluded from presets.
