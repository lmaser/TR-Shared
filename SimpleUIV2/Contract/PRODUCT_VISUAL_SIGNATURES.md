# Product visual signature contract

## Shared frame

- Every simple plugin owns the same signature band between task
  tabs and role macros.
- Product identity comes from causal geometry inside that band, not from a different
  frame, height, padding, typography or control layout.
- Shared appearance settings select BASE, DARK or LIGHT. These palettes
  alter marks, segmentation and emphasis while preserving the model's event
  positions and semantic ordering.
- Motion is FULL by default. System reduced motion produces a stable trace and
  disables bounded meter-driven alpha or pulse response.

## Product declaration

- Each definition selects a `SignatureModel` and maps product parameters to the
  semantic roles required by that model.
- The shared renderer switches only on `SignatureModel`. Product IDs and parameter
  IDs are prohibited in shared drawing code.
- A backend may return a normalized semantic override when the effective DSP value
  depends on routing, sync, MIDI, transport or several parameters. The override is
  read-only UI telemetry and cannot alter DSP or automation.
- New models require a written role contract, rendering in all three visual styles
  and minimal, representative and extreme-state pixel tests.

## ECHO delay timeline

- Model: `delayTimeline`.
- Roles:
  - `eventSpacing`: effective delay time after MIDI and tempo-sync priority.
  - `recurrence`: absolute feedback magnitude.
  - `satelliteDensity`: REPLICATE amount.
  - `feedbackPolarity`: positive or alternating inverted generations.
- The field contains one baseline. It does not split into stereo lanes.
- REPLICATE places one main event, a near pair and a far pair according to the
  processor tap plan. Feedback repeats that cluster without recursively branching
  the auxiliary taps.
- Event energy is represented by height and alpha. Events within 2 pixels merge,
  but the main event keeps its temporal coordinate when a satellite joins it and
  the merged cluster retains contributor presence through bounded mark width.
- Visibility stops below -36 dB or at viewport capacity, up to 28 generations. At
  unity feedback the field fills toward its trailing edge. Events beyond the field
  are clipped without an ellipsis or continuation indicator.
- TIME, FEEDBACK, REPLICATE and MIX are persistent role macros. REPLICATE does not
  remain as a duplicate direct CORE row.

## GRA grain ribbon

- Model: `grainRibbon`.
- The field contains exactly one horizontal baseline. Envelopes, source spans and
  cursors share that baseline; stereo topology never creates another lane.
- Required normalized roles, in renderer order:
  - `grainLifetime`: effective grain lifetime after MIDI, SYNC and MOD priority.
  - `sourceSpan`: effective captured-source extent after SCAN and pitch-span rules.
  - `phaseA`, `phaseB`, `phaseC`: representative effective read phases. Inactive
    phases remain stable and do not drive decorative motion.
  - `voiceCount`: exact representative voice count encoded as 0, 1/3, 2/3 or 1.
  - `taper`: effective envelope taper after short-grain and transition floors.
  - `direction`: 0 forward, 0.5 reverse, 1 back-and-forth.
  - `pitch`: effective smoothed read pitch, normalized from -24 to +24 semitones.
- `voiceCount == 0` renders the baseline and no envelope, cursor, source span or
  activity mark.
- Any active state renders exactly one closed tapered master envelope. AUTO/OLA
  renders its real one-to-three voices as read heads inside that envelope; it never
  duplicates the envelope.
- `sourceSpan` is a continuous accent segment with visible endpoint caps on the
  same baseline. It may exceed the master envelope when the effective capture span
  does, but remains inside the 5% horizontal safety guard.
- PITCH changes read progression and read-head inclination inside a grain, not
  envelope lifetime. Its perceptual mapping is continuous, signed and monotonic;
  it deliberately amplifies small non-zero slopes because the signature is not a
  calibrated value display. REVERSE changes traversal direction. BNF uses one
  restrained folded path inside the same envelope.
- Geometry is stable across BASE, DARK and LIGHT. Styles may alter stroke grammar,
  dash pattern and emphasis, but not baseline, envelope endpoints or cursor positions.
- Audio-thread telemetry is limited to normalized scalar atomics. The UI never reads
  grain buffers, coefficient arrays or `GrainVoice` objects.
- Meaningful SCAN and PITCH marks use both shape and palette contrast. Their primary
  strokes target at least 2.5 logical pixels and 3:1 contrast against the background.

## DISP phase contour

- Model: `phaseContour`.
- The field contains one continuous 2.6 px master fibre. Its flat zero-stage state
  is the baseline; no second baseline primitive is introduced.
- Required normalized roles, in renderer order:
  - `phaseCentre`: effective logarithmic centre frequency after MIDI, MOD,
    sidechain and safety clamping.
  - `stageDepth`: effective stage count from 0 through 128.
  - `seriesDepth`: active complete cascade count from 1 through 4.
  - `phaseShape`: effective spread/warp control. Zero is broad and one is narrow,
    matching `updateCoefficientsInto()`.
  - `feedbackMagnitude`: effective absolute feedback after mapping and jitter.
  - `feedbackPolarity`: negative below 0.5 and positive at or above 0.5.
  - `alternatePolarity`: coefficient alternation off below 0.5 and on above it.
  - `stereoTopology`: MONO, STEREO, WIDE and DUAL encoded in four equal states.
  - `activity`: bounded wet/output activity used only to gate temporal response.
- `phaseShape` is a Pinch Morph: low values form a broad bipolar transition and
  high values concentrate into one positive delta around the effective centre.
- `stageDepth == 0` flattens the same master fibre. Increasing stages continuously
  increases its vertical excursion.
- `seriesDepth` renders one through four parallel fibres following the complete
  morph. It never changes master depth or creates another baseline.
- Feedback adds bounded static tension to the existing fibres. Magnitude changes
  cycle count and depth; polarity reverses phase. It never changes centre, spread
  or stage count and does not require autonomous motion.
- ALT uses a maximum of seven alternating incisions. It never visualizes
  all 128 coefficient signs individually.
- WIDE may reflect lower-edge emphasis and DUAL may add one subordinate contour
  centred one octave lower. Both remain inside the single signature band.
- Jitter moves geometry only through processor-published effective telemetry.
  Parameter changes may interpolate, but no autonomous decorative drift is allowed.
- Primary contour strokes target 2.6 logical pixels, subordinate strokes 1.5
  logical pixels and meaningful non-text marks at least 3:1 contrast.
- Audio-thread telemetry is normalized scalar atomics. The UI does not read stage
  coefficients, all-pass state arrays or audio buffers.

## FREQ carrier topology

- Model: `carrierTopology`.
- The field contains exactly one horizontal baseline and one primary bipolar
  carrier strand. It represents engine topology, not output audio or a spectrum.
- Required normalized roles, in renderer order:
  - `carrierFrequency`: signed effective frequency after manual/SYNC/MIDI priority,
    MOD, POLARITY, sidechain and safety limiting.
  - `enginePosition`: AM `0`, RM `0.5`, frequency shift `1`.
  - `harmonicAmount`: requested harmonic contour amount.
  - `harmonicCapacity`: independently published Nyquist-limited partial capacity.
  - `feedbackMagnitude`, `feedbackPolarity` and `feedbackSpacing`.
  - `engineBias` and `engineFocus` after effective DSP modulation.
  - `stereoTopology`.
- AM and RM share the same bipolar carrier geometry. AM remains continuous while
  RM uses a subordinate segmented negative region. Baseline thickness
  is fixed and never identifies the engine. A mirrored carrier or second RM
  strand is prohibited.
- Between RM and frequency shift, one accent quadrature strand appears continuously;
  directional bridges and arbitrary cross-lines are prohibited. Signed BIAS may add one subordinate
  opposite-sideband/RM trace because those signals exist in the processor.
- Absolute POLARITY changes effective frequency and its sign reverses static
  orientation. It does not scale normal visual amplitude. Collapse occurs only
  through the DSP identity fade below `0.25 Hz` effective frequency.
- The carrier is static. Effective frequency compresses it monotonically from one
  visible cycle to a maximum of seven; no phase timer or autonomous drift exists.
- WINDOW, Hilbert quality, MIX, filters, routing and I/O remain outside signature
  geometry. Feedback uses at most three bounded aftertraces spaced by effective
  COMB.
- Full acceptance states and exclusions live in
  `FREQ_CARRIER_SIGNATURE_ACCEPTANCE.md`.

## STRE temporal material

- Model: `temporalMaterial`.
- This is an audio-only signature. Its definition declares no parameter-driven
  semantic roles.
- A lock-free mono snapshot is captured immediately after the selected STRE
  engine and before STYLE, filters, chaos, routing, output gain and dry/wet mix.
- STRETCH and GRAIN use the same continuous waveform renderer. FFT1 and FFT2 use
  the same 512-point FFT and 64-band display derived from that snapshot.
- FFT1 draws the current measured spectrum only. FFT2 may add at most two
  previous measured spectra from FFT2 itself. History is cleared on engine
  changes, inactive trigger and silence.
- Silence and inactive TRIGGER render one baseline. The UI generates no samples,
  phases, bars, windows, grains, noise, dither or autonomous motion.
- Parameters are represented only through their audible effect on the captured
  wet signal. The renderer must never translate a parameter directly into
  decorative geometry.
- Full acceptance states and concurrency requirements live in
  `STRE_REAL_TELEMETRY_SIGNATURE_ACCEPTANCE.md`.

## Acceptance

- Changing each declared role changes signature pixels.
- Changing visual style changes mark grammar but not event positions.
- Manual, synchronized and MIDI time use the effective delay role rather than
  assuming the manual time parameter is active.
- Feedback zero renders one cluster. High feedback remains bounded and readable.
- REPLICATE changes auxiliary marks without moving base-generation coordinates,
  including around its convergence threshold at short TIME.
- The signature remains non-empty at 100%, 125% and 150% scale.
- FREQ AM/RM use one carrier strand, carrier suppression is continuous, FS
  direction reverses with signed frequency, and POLARITY magnitude does not reduce
  amplitude outside the identity fade.
