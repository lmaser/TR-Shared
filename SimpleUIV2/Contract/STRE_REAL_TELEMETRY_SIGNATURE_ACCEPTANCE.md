# STRE-TR real-telemetry signature acceptance

## Scope

This contract covers the 408 x 72 logical-pixel STRE signature band and the
audio-to-UI transport that feeds it. It does not change STRE DSP, parameters,
automation, presets, latency or audio routing.

## Capture point

- Capture mono `0.5 * (wetL + wetR)` immediately after the selected engine.
- The tap precedes STYLE, wet filters, tilt, chaos, MODE OUT, DC blocking,
  output gain, limiter, polarity/stereo inversion and dry/wet mixing.
- When TRIGGER is inactive, publish zero rather than dry or stale material.
- Capture is dormant while no editor/backend consumer exists.

## Concurrency

- The audio thread performs no allocation, lock, FFT or UI call.
- Samples use a fixed power-of-two ring with lock-free atomic writes.
- The UI reads a bounded latest snapshot in chronological order.
- Opening an editor starts a fresh sequence. Closing the final editor disables
  capture.

## Temporal engines

- STRETCH and GRAIN share one continuous waveform renderer.
- The latest measured snapshot is resampled into one path; synthetic bars,
  lenses, grains, windows and per-parameter overlays are prohibited.
- A measured peak below `1e-4` renders only the baseline.
- Above the silence threshold, peak normalization is allowed because this is a
  shape display, not an amplitude meter.

## Spectral engines

- FFT analysis runs on the message thread at the editor refresh rate.
- Use a 512-sample Hann window and one 64-point smoothed log-frequency profile.
- FFT1 draws one current measured profile.
- FFT2 may draw two prior profiles only when they were measured in FFT2.
- Clear spectral history on engine change, inactive TRIGGER or silence.
- Spectral profiles are peak-normalized and have no frequency/value axes.

## Prohibited behavior

- No seeded or unseeded randomness.
- No synthetic phase, oscillator, lattice, dither or autonomous animation.
- No direct geometry mapping from AMOUNT, PITCH, WINDOW, GRAIN, JITTER,
  REVERSE or STYLE.
- No history inherited from another engine.
- No non-baseline content without measured wet samples.

## Verification

- Transport tests cover dormant capture, stereo-to-mono conversion, inactive
  trigger, metadata, bounded snapshots and ring wrap order.
- Render tests process known audio through all four engines.
- Silence differs from no active engine by zero geometry.
- Every active engine must produce a visible measured signature.
- FFT1 and FFT2 must remain distinguishable; FFT2 history must come from
  consecutive measured FFT2 snapshots.
- Save full-editor captures for STRETCH, GRAIN, FFT1 and FFT2.
- Validate Base, Dark and Light at 100%, 125% and 150% before release.
