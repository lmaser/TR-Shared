# Simple UI V2 contextual rotary workbench contract

## Purpose

`ControlPresentation::contextualRotary` exposes the established Simple UI V2
rotary grammar inside a specialist workbench without reclassifying the control as
a product macro. It is a presentation decision only. Parameter identity, APVTS
range, automation, preset state and the declared `ControlRole` remain unchanged.

## Geometry and hierarchy

- The rotary uses the shared LookAndFeel, diameter token, centred technical label
  and centred 20-pixel value box.
- The complete descriptor remains the keyboard target. Focus is the same circular
  two-pixel ring used by a macro; products must not add another halo or local
  focus shape.
- `setRotaryDiameter()` may adapt the knob to a responsive workbench but never
  below `minimumHitTarget`. `setMacroDiameter()` remains a compatibility alias.
- A contextual rotary does not draw the row divider or linear rail.
- A workbench owns grouping, gaps and responsive placement. The descriptor owns
  only knob, label, value, focus and exact entry.

## Input and exact value

- Drag and keyboard adjustment use the same policy/range as a row presentation.
- The wheel never edits a value. It is forwarded to a containing viewport or is
  inert when no viewport exists.
- Exact entry uses the existing semantic `formatControlValue()` and
  `parseControlValue()` backend hooks. Entering edit mode must not change value or
  move resting text; Return/focus loss commits once and Escape discards.
- Formatter/parser behaviour must round-trip in the product's semantic domain
  without changing the persisted parameter contract.

## Scope boundary

The shared component does not define EQ bands, Array, Motion, routing, visibility
conditions or workbench columns. Those belong to the product composition layer.
The shared API therefore contains no EQ-specific label, parameter ID or state.

## Required verification

1. Instantiate a `ControlRole::knob` as `contextualRotary` and prove that its JUCE
   slider is rotary while the declared role remains `knob`.
2. Render focused BASE, DARK and LIGHT fixtures and compare focus, label and value
   geometry with the established family macro.
3. Assert the configured diameter and minimum hit target.
4. Round-trip at least frequency, signed gain and unitless Q through semantic
   format/parse hooks, including a `kHz` input.
5. Assert that opening exact entry does not write musical or parameter state.
6. Compile existing family SharedCode targets and run the SimpleUIV2 contract audit.
