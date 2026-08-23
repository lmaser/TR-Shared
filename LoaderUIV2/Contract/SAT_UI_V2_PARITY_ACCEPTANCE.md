# SAT-TR UI V2 parity acceptance

SAT-TR adopts the shared LoaderUIV2 shell without changing its DSP, active parameter
semantics, presets, or musical state. The pre-launch `reso_a/b/c` placeholders are
the sole retired IDs because they had no DSP consumer. The migration is accepted only
when every remaining route below is visible or has an explicit visible nested launcher.

## Shared frame

- Fixed editor target: `480 x 560`.
- Scope navigation: left `A / B / C` rail plus the fixed full-width GLOBAL footer launcher,
  preserving MAIN or I/O while switching loader.
- Local modes: `MAIN / I/O`; MAIN aggregates CORE, SHAPE and CTRL declarations.
- Active saturation-model macros: `DRIVE / CHARACTER / TYPE / MIX`. CLEAN exposes
  only MIX; NAM substitutes `NAM SIZE / MIX`. Hidden macros do not reserve slots.
- Reserved signature band: `140 px`, one horizontal band, with dynamic transfer rendering
  added only after shell parity is verified.
- Per-loader pages may scroll. Fixed actions never scroll away.

## Loader access

- `CORE`: model selector and visible NAM load/clear routes. NAM size
  substitutes into the macro deck when the NAM model is selected.
- Signature header: RAW immediately left of ENABLE. Both states are direct, persistent
  for the selected loader and never duplicated in MAIN.
- `SHAPE`: bias, dynamics, detail, series, instability, frequency, position,
  and alignment offset. The four macro parameters are not duplicated here.
- `CTRL`: invert, sidechain, expander, chaos filter, and chaos delay. Every compound
  control has a visible inspector launcher containing all subordinate parameters.
- `I/O`: fixed `FILTER OPTIONS` and `ROUTING`, then consecutive input/output meter rows
  and pan. Filter options include HP, LP, slopes, and tilt.

## Global access

- Global macros remain input, mix, and output.
- Oversampling, spectral match, normalization, polarity/stereo inversion, mix/send,
  dry/wet levels, limiter mode/quality/threshold, and routing remain reachable.
- Limiter quality is a direct `FAST / CLEAN / TRUE PEAK` rail between mode and
  threshold. Quality and threshold stay visible but disabled while mode is `NONE`.
- `LOADER AUTO ALIGN` and `ALIGN + DI` are separate, fixed, visible controls.
  Loader auto-alignment is not host compensation.
- `SAFE CLIP` is a visible musical-state control. It must not depend on right-clicking
  the product title.

## State and assets

- All `204` musical APVTS parameters are preset-whitelisted. The pre-launch
  `reso_a/b/c` placeholders are retired because they had no DSP consumer.
- NAM paths A/B/C, dry-align mode and anchors A/B/C, and safe-clip mode are musical state.
- NAM load accepts `.nam`; browse, clear, and drag/drop must address the active loader.
- Legacy UI geometry, palette, and visual-effect parameters are not presented in V2.
- Legacy loader expansion and first-visible-loader keys are migration-only UI state.

## Semantic values and editing

- Every continuous control uses its musical unit instead of exposing normalized storage:
  `%`, `dB`, `Hz/kHz`, `ms/s`, `dB/oct`, ratio, series count, or pan position.
- Macro percentages accept a numeric edit without requiring the `%` suffix and map back
  to their normalized parameter value. Frequency edits accept either `Hz` or `kHz`.
- Entering an editable value must preserve the row geometry and the focused parameter;
  the unit is presentation, not part of the selected numeric token.
- Choice controls retain the processor's canonical labels and are never formatted as
  arbitrary numeric values. MODEL is shown as CLEAN, TAPE, TUBE, TRANSISTOR, DIODE,
  OVERDRIVE A, OVERDRIVE B, CLIPPER, NAM while preserving raw values
  `0,1,2,3,4,5,8,6,7` for automation and presets.

## Gates

1. The SAT definition validator reports no errors.
2. The definition probe reports `231` classified states, `210` APVTS preset parameters,
   `9` external musical states, and symmetric A/B/C scopes.
3. Backend and editor integration are forbidden until gates 1 and 2 pass.
4. Dynamic transfer rendering follows `SAT_TRANSFER_SIGNATURE_ACCEPTANCE.md` and cannot
   block access to any control.
5. Runtime smoke tests must cover a model-dependent macro deck, GLOBAL console units, and
   numeric round-trip editing before the transfer signature is implemented.
6. The semantic route manifest classifies RAW as `scope-header`, rejects any duplicate
   RAW row, and classifies every other direct parameter exactly once.
