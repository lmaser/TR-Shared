# Processed signal pilot acceptance

Status: ECHO-TR and FREQ-TR pilot accepted, 2026-07-29.

- `processedSignal` is visible only where `processedSignalOverlay` is explicitly enabled.
- ECHO-TR and FREQ-TR publish real post-effect, pre-mix samples from the audio thread.
- Capture is lock-free, allocation-free in `processBlock`, and inactive without a UI consumer.
- The trace is phase-stabilised, non-scrolling and subordinate to the DSP signature.
- Trace colour is `processedSignal`; it never substitutes for accent, focus or meters.
- MIX/WET does not fabricate trace activity because the snapshot is taken before dry/wet mix.
- Silence draws no trace. The signature model and quiet meter rails remain visible.
- Render probes verify the real trace and silence extinction at 100%, 125% and
  150%. The shared publisher is benchmarked in both inactive and active states;
  the 2026-07-29 reference run measured 0.51 and 0.76 ns/sample respectively.
- STRE-TR keeps wet telemetry as its primary DSP view and does not receive this overlay.
- DISP-TR and GRA-TR remain excluded until a separate real-telemetry rollout is approved.
- SAT-TR and CAB-TR remain excluded because transfer/kernel plots are not waveforms.
