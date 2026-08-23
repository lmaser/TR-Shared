# Signature family geometry and activation contract

Status: phase 1 baseline, 2026-08-08.

Scope: ECHO-TR, DISP-TR, FREQ-TR, GRA-TR, STRE-TR, CAB-TR and SAT-TR.
RES-TR is intentionally excluded.

This contract separates three things that must not be conflated:

1. The product signature: the visual representation of the algorithm.
2. The INPUT/OUTPUT edge meters: real level telemetry with local peak reset.
3. The activation controls: the small number of controls that determine whether
   the effect is running, capturing or producing a wet result.

## Shared signature geometry

`SimpleVisualSignature` and `LoaderSignatureView` must consume the same logical
geometry policy. The policy owns:

- signature content bounds;
- input and output meter lane bounds;
- meter lane width and hit area;
- the protected gutter between a meter and the product drawing;
- the reset target for the left and right meter;
- the vertical header band used by activation controls.

The painter may remain shared, but bounds and hit-testing must not be independently
reconstructed in the Simple and Loader hosts.

### Meter rules

- INPUT is the left lane and OUTPUT is the right lane.
- The release target is two times the current visible lane width, subject to the
  minimum visual size and the protected gutter.
- The product drawing may become 8-12% narrower to make room; it must remain
  horizontally centred with the macro/parameter surface.
- Meters use the existing real backend signal, peak and clip state.
- Clicking a lane resets only that lane's peak/clip state.
- Meter interaction must never grab parameter focus, alter gain, change MIX/WET,
  or prevent viewport scrolling outside the lane.
- Simple and Loader signatures use the same tooltip, accessibility description,
  colour roles and hit area.

## Focus roles

Every interactive signature child declares one role:

| Role | Visual focus | Ownership |
| --- | --- | --- |
| `parameterRail` | top rail plus side rail | descriptor control |
| `valueEdit` | keeps the parameter rail; selects numeric token only | inline text editor |
| `toggle` | circular state and circular focus ring | toggle control |
| `headerActivation` | compact circular state next to signature title | signature host |
| `selector` | complete selector keyline | choice selector |
| `prompt` | complete prompt/container keyline | overlay |

Only the last selected control is visibly focused. A value editor must not resize
the row, move the value text, or block scrolling. A prompt focus must not leave a
second parameter focus visible underneath it.

## Cross-layout alignment rules

These rules apply to every product, every task, every prompt and every supported
state. A specialist layout such as EQ is allowed to own its geometry, but it is
not exempt from the family guides.

- Each surface declares one useful horizontal frame. Graphs, tabs, rails, rows,
  macro decks and control cells align to that frame unless a documented overlay
  deliberately escapes it.
- Ordinary scrolling parameter lists are packed without decorative empty rows.
  Paired, conditional and contextual controls instead use declared semantic
  slots, so hiding one member cannot move another control into a misleading
  position. Every reserved slot must have a functional state rationale.
- Equivalent controls use the same ordering, cell rhythm, vertical centre and
  label/value relationship in every state. HP, LP, LS, Bell and HS are variants
  of one control surface, not separate compositions.
- A layout is rejected when its largest unexplained side gutter is visually larger
  than one normal inter-cell gap, or when equivalent cells differ in width by more
  than one residual logical pixel after deterministic rounding.
- Automated probes must render the minimum, canonical and maximum sizes, all
  palettes, and every state that changes the visible control set. A bounds-only
  pass is insufficient: the evidence must include guide overlays or measured
  cell rectangles.
- The final review checks balance at a glance: no accidental white/empty block,
  orphaned control cluster, or alignment drift may remain even when every child
  technically fits inside its parent.

## Activation rules

An activation control is placed in the signature header when it is a frequent
performance gesture or when it gates the audible wet effect. It is not relegated
to a footer action strip merely because its APVTS type is a toggle.

### STRE-TR

`trigger` is a primary activation/capture state. It participates in capture and
engine event handling across STRETCH, GRAIN, FFT1 and FFT2. It is therefore shown
as `TRIGGER` in the signature header, next to the product signature state.

`triggerDelayMs` remains in the trigger prompt. The prompt is secondary setup,
not the primary route to activating the effect. There must be one visible trigger
toggle, not a header copy and a footer copy.

### GRA-TR

`auto_grain` and `trigger` are primary activation modes. When neither is active,
the DSP intentionally drives the effective wet mix to zero and passes the dry
signal. They therefore form one compact activation cluster in the signature
header: `AUTO` and `TRIGGER`, each with its own state.

`autoDelayMs` and `triggerDelayMs` remain in their respective prompts. MIDI is a
source/mode option and must not be silently substituted for either activation
state.

### CAB-TR and SAT-TR

The existing loader pattern remains the reference: `A / algorithm` and `ENABLE`
share the signature header. When disabled, the signature uses disabled ink and
does not pretend that the algorithm is active.

### Other products

No new activation control is invented for ECHO, DISP or FREQ. Their existing
signature and control semantics remain unchanged; they inherit the shared meter
and focus geometry only.

## Phase gates

1. Contract and geometry policy reviewed.
2. STRE/GRA header activation implemented without deleting or renaming parameters.
3. Meter geometry propagated to all seven products.
4. Focus, scroll, text-entry, DPI and disabled-state render journeys pass.

Required evidence for phase 4: BASE/DARK/LIGHT renders at 100%, 125% and 150%,
last-focus-only checks, scroll with focus, numeric-token editing, meter reset and
STRE/GRA activation journeys.
