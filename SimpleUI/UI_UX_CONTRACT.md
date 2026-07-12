# TR Simple Plugins UI/UX Contract

Scope: `FREQ-TR`, `DISP-TR`, `ECHO-TR`, `GRA-TR`, `STRE-TR`.

Out of scope for this extraction phase: `SAT-TR` and `CAB-TR`. They can reuse the same ideas later, but their loader/global layouts are a different family.

## Non-Negotiable Rule

No visual or behavioral inconsistency is allowed unless it is explicitly documented here as a product difference.

If a behavior appears in more than one simple plugin, it must move to `TR-Shared/SimpleUI` or be represented by a shared declarative spec. Plugin code should declare parameters and DSP bindings, not reimplement layout math, prompt geometry, validators, palette logic, or meter rendering.

## Current Extraction Status

| Area | Status | Shared Location | Remaining Problem |
| --- | --- | --- | --- |
| Horizontal bar/value layout | Extracted | `TRSharedUI.h::buildSimpleHorizontalLayout` | Plugin wrappers still exist, but they delegate to shared code. |
| Vertical compact/expanded layout | Extracted | `TRSharedUI.h::buildSimpleVerticalLayout` | Plugin wrappers still exist, but row counts are now the only intended difference. |
| LookAndFeel | Extracted | `TRSharedUI.h::SimpleLookAndFeel` | Local `MinimalLNF` implementations are removed from simple plugins. |
| BarSlider and I/O meter paint | Mostly extracted | `TRSharedUI.h::SimpleBarSliderBase` | Plugin wrappers remain for owner-specific callbacks/value text; keep them thin. |
| Toggle/combo labels and value hit-zones | Extracted | `makeSimpleValueArea`, `makeSimpleToggleLabelArea`, `chooseSimpleToggleLabel`, `drawSimpleToggleLegend`, `drawSimpleComboLabel` | Plugin code may choose semantic label strings only; no local pixel math. |
| Prompt shell | Extracted | `createPromptAlertWindow`, `preparePromptShell`, shared prompt wrappers | Normal prompt creation, overlay shell, scrolling and OK/CANCEL rhythm are centralized for simple plugins. |
| Prompt rows | Mostly extracted | `PromptBar` plus shared prompt wrappers | Remaining plugin code should only pass labels/ranges/callbacks; avoid local row geometry. |
| Validators/InputFilters | Mostly shared | `NumericInputFilter`, `HexInputFilter`, `PctInputFilter`, `UnitInputFilter` | Any new unit validator must be added in shared UI first. |
| Value formatters | Partially shared | Shared prompt wrappers and display helpers | Keep moving Hz/kHz, ms/s, dB, percent, H-step and x-mod formatting into shared helpers when touched. |
| Palette popup | Extracted | `openGraphicsPopupShared` | Four-color palette and I/O FX toggle are centralized for simple plugins. |
| Sidechain prompt | Extracted | `openSidechainPromptShared` | Present in FREQ/DISP/ECHO only; absent by product design in GRA/STRE. |
| Filter prompt | Extracted | `openFilterPromptShared` | Reference HP/LP prompt for simple plugins. |
| MOD harmonic UI | Mostly extracted | Shared layout/tooltips plus local parameter binding | FREQ/DISP/ECHO/GRA expose the same semantics; STRE has no harmonic mode. |
| Main panel renderer/mouse routing | Pending structural extraction | Planned `SimpleMainLayoutSpec` + shared mouse router | Local code still owns paint/routing flow but must use shared geometry/text helpers. |
| ECHO grain prompt | Extracted shell, product-specific DSP | `openEchoGrainPromptShared` | ECHO-only parameters, but the prompt shell/rows are shared. |

## Plugin Feature Matrix

| Feature | FREQ | DISP | ECHO | GRA | STRE | Contract |
| --- | --- | --- | --- | --- | --- | --- |
| Simple layout family | Yes | Yes | Yes | Yes | Yes | Same title/toggle/first-gap/bar metrics, different row counts only. |
| Compact I/O panel | Yes | Yes | Yes | Yes | Yes | Same button grid dimensions, gaps, fonts and meter behavior. |
| I/O FX meter | Yes | Yes | Yes | Yes | Yes | Same fill behavior, same timeout, same palette colors. |
| Palette popup | Yes | Yes | Yes | Yes | Yes | Same 4 swatches, same custom/default semantics, same hex validator. |
| Filter prompt | Yes | Yes | Yes | Yes | Yes | Same HP/LP row geometry, unit gaps, slope text, toggles and validation. |
| Sidechain prompt | Yes | Yes | Yes | No | No | Same shell and rows as filter prompt; absent where there is no sidechain. |
| MIDI prompt | Yes | Yes | Yes | Yes | No | Same prompt shell and validator when present. |
| MOD harmonic mode | Yes | Yes | Yes | Yes | No | Same tooltip persistence, same H-8..H+8 semantic display. |
| Grain prompt | No | No | Yes | No | No | ECHO-specific rows, shared prompt shell. |

## Value And Validation Contract

| Value Type | Display | Validation | Notes |
| --- | --- | --- | --- |
| Percent | Integer percent unless a plugin-specific row explicitly needs decimals | Clamp to parameter range | Prompt rows must not use decimals if the UI label cannot fit them. |
| Gain dB | Main rows may use one decimal if the existing compact UI does; prompt rows prefer integer dB where space is constrained | Allow `-INF` only for gain parameters that support it | Sidechain gain follows the compact prompt-safe integer display. |
| Frequency | Hz below 1000, kHz above or equal 1000, fixed shared unit gap | Clamp to parameter range; HP must not exceed LP where paired | Filter and sidechain prompts must use the same row geometry. |
| Time | ms/s according to range and existing product meaning | Clamp to parameter range | Delay/offset rows must use smoothing where the audio path changes delay time. |
| Mod multiplier | `Xn` in normal mode | Clamp to multiplier range | When harmonic mode is ON, display semantic `H-8..H+8` instead. |
| Slope | `6dB`, `12dB`, `24dB` etc. | Cycle through allowed values | Same font/position in filter and sidechain prompts. |
| Hex color | `RRGGBB` or `#RRGGBB` | Six hex digits after optional `#` | Used only by shared palette popup. |
| MIDI channel | `OMNI` or `1..16` | Clamp/parse according to MIDI mode | Same prompt shell if present. |

## Prompt Taxonomy

Every prompt must be built from these concepts:

| Layer | Responsibility | Must Be Shared |
| --- | --- | --- |
| PromptShell | Overlay dimming, border, scroll area, OK/CANCEL buttons, focus, close/cancel behavior | Yes |
| PromptRow | Label, value text/editor, optional unit, optional toggle, optional slope, optional slider bar | Yes |
| PromptBar | Bar height, border, fill, mouse interaction, drag mapping | Yes |
| PromptValidator | Text input filtering and final value clamp | Yes |
| PromptSpec | Declarative list of rows and callbacks to read/write parameters | Yes |

Plugin-specific code may only provide row labels, ranges, current values, and callbacks.

## Extraction Plan

1. Keep `TRSharedUI.h` as the single include for simple UI contracts.
2. Keep `SimpleLookAndFeel` in shared code; local `MinimalLNF` copies must stay removed.
3. Keep `PromptBar`, prompt shell, filter prompt, sidechain prompt, grain prompt, graphics popup, mix/send, MIDI, chaos config and numeric prompts in shared code.
4. Continue reducing `BarSlider` wrappers now that paint/I/O meter behavior lives in `SimpleBarSliderBase`.
5. Continue moving value formatters and unit validators into shared helpers whenever a prompt is touched.
6. Keep plugin-local code limited to parameter IDs, row labels, ranges, current values and callbacks.
7. Add/maintain local audit checks so future plugin-specific drift is visible immediately.
8. SAT-TR/CAB-TR are a loader/global layout family: they now share modal ownership and loader LookAndFeel primitives, but their prompt content/layout should converge with this file in a later dedicated pass.

## Acceptance Checklist

For each phase:

- No plugin keeps a local duplicate of a shared component unless this document says it is still pending.
- Compact and expanded simple layouts keep the same first-gap, bar width, bar height, label gap and button grid contract.
- Prompts with HP/LP rows match filter prompt geometry exactly.
- Sidechain prompt uses the same shell, row height, value/unit gap and validation as filter prompt.
- I/O FX meter uses the same fill, timeout and palette colors in every simple plugin.
- A targeted audit script reports remaining duplicates before and after each phase.

