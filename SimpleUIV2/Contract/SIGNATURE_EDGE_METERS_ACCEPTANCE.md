# Signature edge meters acceptance

Status: required family behaviour, 2026-07-29.

Every SimpleUIV2 and LoaderUIV2 editor displays real INPUT and OUTPUT activity
inside the left and right edges of its existing signature band.

- Width is 4 logical pixels per edge; meters do not resize the editor or move macros.
- Signature geometry reserves a 9 px horizontal gutter and never paints over a meter.
- Level uses `meterSignal`; peak hold uses `meterPeak`; clipping uses `error`.
- A logarithmic -60 to 0 dB display mapping is shared by both UI families.
- Attack follows the current backend peak; release and peak hold are UI-only and bounded.
- A peak at or above unity latches clip until that edge is clicked.
- Clicking an edge resets only its local peak and clip state. It never changes gain,
  MIX/WET, automation or DSP metering.
- The control exposes a tooltip and remains distinguishable by position and geometry,
  not colour alone.
- Silence leaves a quiet divider rail and decays without frozen activity artefacts.

These meters consume the existing real backend peaks. They are independent from the
future `processedSignal` waveform snapshot and must not synthesize that waveform.
