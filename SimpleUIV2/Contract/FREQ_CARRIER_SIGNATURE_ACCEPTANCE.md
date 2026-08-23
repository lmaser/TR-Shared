# FREQ-TR carrier signature acceptance contract

Status: revision 06 implementation contract, approved on 2026-07-28.

Implementation uses the shared `carrierTopology` renderer and ten normalized
scalar atomics published by `FREQTRAudioProcessor`. The GUI never reads audio
buffers or oscillator state.

Primary visual reference:
[FREQ carrier signature revision 06](../../../DesignReference/freq-signature-uiux-correction-06.html).

## Represented quantity

- The signature is a causal carrier/topology display. It is not an output
  oscilloscope, spectrum analyser, transfer function or calibrated value plot.
- The field contains exactly one horizontal baseline in the shared 72-pixel band.
- AM and RM use the same effective bipolar modulator published by the processor.
  Their distinction is encoded by a continuous AM carrier versus an RM
  attenuation-region segmentation, not baseline thickness or a second oscillator.
- Frequency shift adds the quadrature relationship actually used by the Hilbert
  path. Accent colour identifies the selected directional component only.

## Required semantic roles

- `carrierFrequency`: signed effective carrier frequency after manual, SYNC, MIDI,
  MOD, POLARITY, sidechain and safety limiting.
- `enginePosition`: continuous AM to RM to frequency-shift position, normalized as
  AM `0`, RM `0.5` and frequency shift `1`.
- `harmonicAmount`: requested harmonic oscillator contour amount.
- `harmonicCapacity`: independent Nyquist-limited partial capacity.
- `feedbackMagnitude`: effective absolute recursive feedback.
- `feedbackPolarity`: effective feedback sign.
- `feedbackSpacing`: effective COMB delay mapped to the bounded aftertrace spacing.
- `engineBias`: signed effective engine bias after jitter and sidechain depth.
- `engineFocus`: effective bias focus. Its DSP and visual effect is exactly zero
  while BIAS is zero; it never behaves as an independent shape control.
- `stereoTopology`: MONO, STEREO, WIDE or DUAL.

## Engine grammar

### AM

- At zero bias, render one centred, continuous bipolar carrier geometry.
- Baseline weight and alpha remain identical in every engine.
- BIAS/FOCUS may warp duty, tension and symmetry because the DSP warps the carrier
  and adds bounded carrier leak. They must not turn AM into an envelope plot.

### RM

- Keep the same bipolar modulator and progressively segment its negative region as
  ENGINE approaches `0.5`. Segments are drawn independently and may never connect
  separate lobes with diagonal closure artefacts.
- Do not add a mirrored strand. The processor has one AM/RM carrier; a mirrored
  pair would falsely imply another oscillator and would also misattribute
  sum/difference sidebands that AM produces as well.
- BIAS/FOCUS may deform the curve to represent carrier leak, dry leak, diode
  imbalance and compaction. They do not alter the baseline, create a second
  carrier or claim to be a calibrated distortion curve.

### Frequency shift

- From `0.5` to `1`, restore the continuous primary carrier and introduce one
  accent quadrature strand continuously.
- Directional bridges and arbitrary cross-lines are prohibited. Direction is
  expressed only through static phase orientation.
- Signed BIAS may add one faint opposite-sideband/RM trace, matching the processor's
  `oppositeFs` and `ringOut` blend. It remains subordinate to the selected strand.

## POLARITY and identity

- Absolute POLARITY scales effective frequency, not normal carrier amplitude.
- Its sign reverses static orientation in AM and RM and bridge direction in
  frequency shift.
- Geometry retains normal amplitude while effective frequency remains outside the
  DSP identity transition.
- At exactly `0 Hz`, render a continuous black identity line using the primary
  `2.7 px` stroke, not an empty or faint signature. Between `0` and `0.25 Hz`,
  crossfade that identity line into one complete cycle; above the transition,
  preserve normal waveform amplitude and the thin reference baseline.
- Outside identity, effective frequency maps monotonically from one to seven
  visible cycles using perceptual compression. Density is bounded at seven.
- Sidechain-specific depth reduction may be represented only from effective
  telemetry. It must not be inferred from raw POLARITY in internal-carrier mode.

## Feedback and harmonics

- Feedback may render up to three bounded aftertraces of the current engine shape.
  Their energy follows feedback magnitude and their spacing follows effective COMB.
- Aftertraces do not claim to show audio samples or the complete recursive state.
- HARM increases bounded contour complexity monotonically. Requested amount and
  Nyquist capacity remain separate so high frequency reduces available partials
  without pretending that the user's HARM setting changed.

## Exclusions

- Hilbert WINDOW and LINEAR/ALLPASS quality affect implementation quality and
  latency, not the central carrier grammar. They remain visible controls but do not
  add decorative signature geometry.
- MIX, filters, I/O gain, limiter and routing are excluded from signature geometry.
- No second baseline, stereo lane, ellipsis, spectral bins or autonomous playhead.
- Product IDs and FREQ parameter IDs remain prohibited in shared drawing code.

## Accessibility and motion

- The primary stroke is at least `2.6` logical pixels; quadrature and topology
  strokes are at least `1.9` logical pixels.
- Meaningful marks target at least `3:1` contrast and remain distinguishable in a
  static monochrome capture through structure, not colour alone.
- The carrier, quadrature strand and aftertraces are static. Parameter changes may
  interpolate, but there is no autonomous phase, playhead, drift or flicker.
- Motion preferences do not change geometry; they only govern shared parameter
  interpolation outside this renderer.

## Acceptance states

- AM, BIAS `0`: one centred continuous bipolar stroke.
- RM, BIAS `0`: the same geometry with a segmented negative region.
- RM, BIAS `-65%`: asymmetric continuous strand; baseline remains unchanged.
- FS positive and negative: equal density with opposite static bridge slope.
- POLARITY `+1`, `+0.5`, `-0.5`, `-1`: stable amplitude, monotonic density and
  correct direction outside the identity transition.
- Effective frequency `0`, `0.125` and `0.25 Hz`: baseline, partially faded single
  cycle and full-amplitude single cycle respectively.
- Minimum and maximum effective frequencies outside identity render one and seven
  cycles respectively without changing phase over time.
- Minimal, representative and extreme feedback/HARM states remain inside the band.
- BASE, DARK and LIGHT preserve every geometric coordinate and semantic ordering.
