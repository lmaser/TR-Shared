# Simple UI V2 professional freeze audit

PDC/alignment presentation and current automation metadata are superseded by
`COMPENSATED_ALIGNMENT.md` and `DSP_EFFECTIVE_CONTROL_STATES.md`.

Status: the shared standard and ECHO-TR reference implementation are ready for
verification and deployment. Remaining products may adopt the shell without adding
product branches to shared layout, editing, preset or appearance code.

## Closed decisions

### Appearance

- BASE is the default and BASE/DARK/LIGHT are suite-wide preferences.
- Appearance has no plugin-instance scope and is excluded from sessions and presets.
- Preview is immediate and transactional. Cancel, Escape and outside dismissal
  restore the opening style; Apply commits globally.
- Motion is FULL, visual response is bounded, and system reduced-motion disables both.
- Appearance identifies the maker once as `by NMSTR`; the header does not duplicate ownership.

### Runtime efficiency

- One reusable parameter snapshot feeds conditions, visible controls, signature and
  the throttled preset-dirty check.
- The 20 Hz visual tick does not relayout unless structural visibility changes.
- Task, resize and overlay transitions remain explicit layout events.
- Preset dirty comparison follows the descriptor whitelist without constructing a
  temporary preset payload.

### Interaction contract

- Exact entry preserves row geometry and selects only the editable numeric token.
- A role macro may bind one declared alternative parameter when two parameters are
  mutually exclusive representations of the same gesture. Switching the binding
  never copies or overwrites either value. ECHO TIME therefore restores its prior
  millisecond value after leaving SYNC.
- Disabled controls expose `unavailableReason` through tooltip and accessibility
  description.
- Typed contextual actions route through the product backend. Every right-click
  accelerator requires a visible action invoking the same typed action.
- Route controls say `Open <name> options`; product controls provide semantic
  tooltips rather than repeating labels.
- Prompts apply immediately. Unused apply-policy variants and persisted overlay
  identity were removed.

### Visual signatures

- The host owns semantic sampling, smoothing, reduced-motion and response bounds.
- Drawing dispatches by `SignatureModel`, never product ID or parameter ID.
- Delay timeline and generic afterimage are isolated render strategies behind one
  immutable paint-state boundary.
- Every future model must declare semantic roles and add minimal, representative and
  bounded-extreme captures in BASE, DARK and LIGHT.
- Signature geometry cannot resize tabs, macros or task content.

### Vertical rhythm

- The canonical simple shell is `448 x 560`.
- The signature-to-macro gap is 12 logical pixels; the macro-to-task gap is 20.
- Typography, the 76-pixel macro diameter and 42-pixel rows are unchanged.
- Short pages close on the bottom margin; overflowing pages retain the shared
  vertical viewport and reserved scrollbar lane.

## Deliberate exclusions

- No permanent UI control is added. The product signature is the artistic surface.
- Preset identity is not persisted in session state while only compiled Default is
  guaranteed. This can be added later only with payload validation.
- Context menus are accelerators, never the sole route to an operation.

## Freeze gate

The reference is releasable when contract, hardening, exact-entry, focus, preset,
timeline, DPI and visual audits pass against the same rebuilt SharedCode artifact,
and the deployed VST3 hash matches the build output.
