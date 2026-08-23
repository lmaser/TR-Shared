# DISP-TR / GRA-TR state migration

Status: complete. DISP-TR and GRA-TR use the SimpleUIV2 editor host and their
plugin-specific visual signatures are implemented and verified.

## Musical parameter boundary

- DISP-TR exposes 50 APVTS musical parameters. `s0` and `s100` were undocumented
  debug overrides of SHAPE and are retired before release.
- GRA-TR exposes 44 APVTS musical parameters.
- Existing musical IDs, ranges and defaults are otherwise unchanged.
- DISP-TR owns `midiPort` and `midiDelayMs` as non-APVTS musical state.
- GRA-TR owns `midiPort`, `midiDelayMs`, `autoDelayMs` and `triggerDelayMs` as
  non-APVTS musical state. Presets and backend state must include all four.

## Retired host parameters

The following visual IDs are no longer APVTS parameters in either product:

`ui_width`, `ui_height`, `ui_palette`, `ui_fx_tail`, `ui_io_fx`, `ui_color0`,
`ui_color1`, `ui_color2`, `ui_color3`.

They must not appear in host automation, SimpleUIV2 definitions or preset payloads.
Old session data containing them is tolerated as unknown legacy state.

## Transitional state

The legacy editors temporarily retain ValueTree-backed size, palette and effect
properties so they remain operable until their editor classes are replaced. These
properties are not host parameters. The V2 adapters must not read or write them:

- editor geometry is fixed by the shared 448 x 560 shell;
- appearance is suite-wide BASE, DARK or LIGHT state;
- selected task is the only product-instance UI state;
- presets contain musical state only.

The transitional getters, setters and legacy editor code are deleted with each
product's V2 editor migration, not moved into the product adapter.

## DISP-TR V2 surface

- DISP-TR now uses the shared `SimpleEditorHost`; its legacy editor, CRT component
  and processor-level visual state API are removed.
- Persistent macros are `FREQ`, `STAGES`, `FEEDBACK`, `MIX`.
- CORE owns `SERIES`, `SHAPE`, `MOD`, `JITTER`, `STYLE`.
- SHAPE owns `ALT`, `CHAOS FILTER`, `CHAOS DELAY`; chaos detail is split into
  filter and delay inspectors at nesting depth one.
- CTRL owns `MIDI` and `SIDECHAIN`; I/O follows the common simple-plugin contract.
- The shared signature band remains reserved and blank until DISP's dedicated
  visual-signature phase. It must not borrow ECHO's delay timeline.

## GRA-TR V2 surface

- Persistent macros are `TIME`, `PITCH`, `SCAN`, `MIX`.
- CORE owns `MOD`, `SMOOTH`, `JITTER`, `STYLE`.
- SHAPE owns `AUTO`, `TRIGGER`, `REVERSE`, `BACK / FORTH`, `CHAOS FILTER`,
  `CHAOS DELAY`; the six-row surface scrolls instead of reducing row height.
- CTRL owns `SYNC` and `MIDI`. TIME substitutes `time_sync` while SYNC is active
  and retains the manual `time_ms` value for restoration.
- `midiPort`, `midiDelayMs`, `autoDelayMs`, and `triggerDelayMs` are preset-safe
  musical state exposed only through their relevant prompts.
- GRA uses the common simple-plugin I/O structure and reserves a blank signature
  band until the granular renderer is implemented in phase 4.
- The legacy editor, CRT implementation and processor visual-state API are removed.

## Verification gate

- The generated manifest reports DISP-TR `49 / 49 / 0` and GRA-TR `43 / 43 / 0`
  for APVTS total, musical APVTS and legacy UI APVTS.
- Selective baseline, SimpleUI 1.4c and DSP realtime audits pass for both products.
- Both Release VST3 targets compile before the first SimpleUIV2 editor change.
