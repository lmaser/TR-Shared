# TR Loader UI V2 contract

## Family boundary

`CAB-TR` and `SAT-TR` reuse the visual language and interaction primitives of
SimpleUIV2, but they use a separate loader-family host. Product code declares
parameters, conditions, assets and routing; shared code owns geometry, focus,
numeric editing, prompts, scrolling, presets, settings and navigation.

The canonical editor is `480 x 560`. The editor displays one loader at a time
and does not shrink typography to expose several loaders simultaneously.

## Fixed hierarchy

The vertical order is:

1. Product header, preset library and settings.
2. Local mode tabs: `MAIN`, `I/O`.
3. Circular previous/current/next loader selector in the signature header.
4. A 140 px product signature for the selected scope.
5. Role macros for the selected scope and model.
6. Fixed mode actions followed by one vertically scrollable parameter surface.

Mode tabs and loader navigation must not share the same visual treatment. MAIN
and I/O are full command tabs. A/B/C use two solid triangle buttons around the
current signature label. GLOBAL is a separate fixed dock spanning the inner footer because it owns
processing and routing across loaders rather than another loader instance. Full
status is exposed by tooltip/accessibility description and by the signature
heading. Scope status is never communicated by colour alone.

The signature and parameter body use the exact 20 px bilateral guide. The
previous and next triangle buttons are always enabled and wrap `A <- C` and
`C -> A`; there is no disabled endpoint and no literal arrow glyph. Keyboard
left/right and the signature mouse wheel follow the same circular order.
Dropping on the signature or functional body targets the selected loader.

The GLOBAL dock is 44 px high, spans the 440 px inner width, and is anchored 8 px
from the bottom edge. It shows `GLOBAL` plus the current routing summary, remains
outside scrolling, and never accepts asset drops. Activating it opens one modal
GLOBAL console; it does not select a fourth visual scope. The console uses editor
bounds reduced by exactly 20 logical pixels on every side (`20,20,440,520` at the
canonical size). Its 50 px header and 46 px footer remain fixed; only its body may
scroll. The modal backdrop covers the editor, focus is trapped inside the console,
Escape and DONE close it, and no DPI or host scale may make one exterior margin
differ from another.

Switching loader preserves MAIN or I/O. Loader and mode selection are UI instance
state, never automatable musical state and never part of a preset. Console open
state is transient and is never persisted.

## Scope rules

- Definitions retain four logical scopes for backend compatibility: `A/B/C/GLOBAL`.
  Only A/B/C are selectable visual scopes; GLOBAL is rendered through its console.
- Loader scopes are structurally symmetric. A/B/C may differ only by stable
  parameter suffix, value and external asset state.
- Loader enable and missing-asset states remain visible from both local modes.
- Loader enable is owned by the signature heading: the heading shows `A/B/C / algorithm`
  with one circular toggle at its right edge. It is never duplicated as a MAIN row.
  A disabled loader keeps its identity visible while its signature uses the disabled
  colour role instead of the product accent.
- A loader may declare at most one secondary signature-header accessory beside ENABLE.
  It must be a direct boolean or two-state scope-level control, cannot open a prompt or
  own subordinate controls, and is never duplicated in MAIN. SAT uses this role for RAW.
- An unavailable model control is hidden or substituted with an explanation;
  its parameter value and automation are preserved.
- Model changes must not create duplicate controls or move stable controls to a
  different semantic position without a declared substitution.
- Choice order may differ visually from persisted APVTS order only through the
  shared `choiceValues` mapping. The mapping is presentational: raw values,
  automation and presets remain unchanged, and every visible label owns one unique
  raw value.
- A scope may declare conditional macro alternatives, but at most four macros
  are visible in any resolved model state. Hidden alternatives reserve no space.

## Signature rules

- Every selected loader owns a 140 px signature band. This loader-family exception
  gives transfer curves and IR kernels visual priority over macro controls. A
  signature is causal product feedback, not an output analyser.
- The loader heading exposes a labelled `ENABLE` toggle at its right edge. A pointer
  click changes only the toggle state and must not leave a focus ring. Keyboard
  navigation retains a complete, unclipped focus ring for accessibility.
- Signature macro knobs use a 50 px diameter. Their hierarchy is deliberately
  subordinate to the graph and they must not compete with its visual area.
- CAB loader scopes render the final prepared convolution kernel. The snapshot
  is generated after START/END, SIZE, RESO, INVERT, NORMALIZE, REVERSE and ENV.
- CAB downstream controls (ANGLE/FRED, DISTANCE/POS, VARIATION, filters, pan,
  mix, routing and I/O) do not deform the kernel signature.
- CAB display trimming uses a peak-relative -80 dB threshold plus context;
  min/max decimation must preserve narrow transients.
- CLEAN, empty, missing and bypassed loaders have explicit non-fictional states.
  Empty/missing asset classification precedes bypass state. State appears once in
  the signature heading and is not repeated over the graph body.
- The closed GLOBAL dock summarizes routing and loader availability. The open
  console does not add a second product signature.
- Signature snapshots are immutable and bounded. Paint never reads mutable DSP
  buffers, and preview generation never allocates or runs on the audio thread.
- SAT's dynamic-transfer rules are reserved by the shared API but require their
  own acceptance gate before product implementation.

## Surface ownership

Every direct route has exactly one semantic presentation role: macro, row, inline
accessory, scope header, fixed task, inspector launcher, or GLOBAL console. The
definition validator emits a deterministic semantic route manifest and rejects two
direct routes to the same parameter. A control is placed by its declared role, not by
whether it happens to be boolean or by the order in which product code was written.

- `MAIN`: concatenates the existing local CORE, SHAPE and CTRL declarations in
  semantic order. It is one scroll surface, not three hidden sub-pages.
- `I/O`: filter options, local routing, input/output, pan and local mix.
- The GLOBAL console concatenates the existing GLOBAL CORE, SHAPE, CTRL and I/O
  declarations into one ordered body. Input/Mix/Output and quality come first;
  colour and matching follow; routing, limiter/export and alignment complete the
  surface. There are no GLOBAL sub-tabs.
- `LOADER AUTO ALIGN`, `ALIGN + DI` and product-critical fixed actions remain reachable without
  horizontal navigation or contextual shortcuts.
- Loader auto-alignment is correlation of loader/DI material. It is not host PDC
  and must not use FREQ/STRE compensation terminology.

SAT loader macros are `DRIVE`, `CHARACTER`, `TYPE` and `MIX`. NAM browse,
clear and size remain explicit MAIN routes when NAM is selected. SAT MAIN owns
visible launchers for Sidechain, Expander, Chaos Filter and Chaos Delay; every
subordinate parameter is reachable inside its corresponding inspector.

SAT `RAW` is a selected-loader model-wrapper state and therefore occupies the
signature-header accessory immediately left of ENABLE. It is not a SHAPE row. SAT
`INVERT` remains a downstream polarity control in the parameter surface and is not
folded into the model-core transfer signature.

SAT `reso_a/b/c` was retired before launch because neither the processor nor
`SaturationEngine` consumed it. It must not return as an APVTS parameter or visible
control unless a future DSP implementation provides a tested, documented signal
path. Backend-only state now requires an explicit consumer justification in every
definition.

SAT `SAFE CLIP` is visible in the GLOBAL console and persisted as musical state. The
legacy right-click on the product title may remain only as an optional shortcut.
SAT has no export action. CAB-only Export must never leak into SAT.

`FILTER OPTIONS` groups HP, LP and Tilt for both products. Local routing owns
Mode In, Mode Out, Sum Bus and Filter Position. The six A/B/C topologies belong
only to GLOBAL. Neither routing layer may duplicate controls from the other.

Input and Output are consecutive and share the established in-rail meter
rendering. Fixed Filter and Routing actions remain visible while I/O rows
scroll.

## Assets and presets

CAB IR paths and SAT NAM paths are musical state outside APVTS. Presets include
those paths and must report a missing file without deleting the stored path.
Browse, replace, drag/drop and clear are visible actions on MAIN; a scope tab is
selection only and never doubles as an asset button.

Asset actions keep stable geometry. `CLEAR` remains visible in asset mode but is
disabled while no path is stored. A stored path whose file is currently missing
keeps `CLEAR` enabled so the user can remove the stale reference. Availability is
queried through the shared backend and is not represented by a fake APVTS parameter.

Asset loaders expose both a visible browse command and drag-and-drop. Dropping
onto A/B/C targets that loader explicitly; dropping elsewhere targets the
selected loader. GLOBAL and unsupported file types reject the drop without
changing musical state. The receiving scope is highlighted before the drop and
is selected after a successful cross-scope load.

Every plugin starts with the factory preset `Default`. The shared header has no
author credit. Settings contains one `by NMSTR` mark and the repository/report
action.

## Interaction and accessibility

- Functional text is at least 12 px; 10 px is reserved for auxiliary status.
- Scope segments have at least a 44 px hit height and support keyboard focus.
- Numeric editing follows the SimpleUIV2 focus/value contract.
- Right-click may be a shortcut, never the sole route to SAFE CLIP, Dry Align,
  EXP, ENV, Sidechain, Chaos or numeric entry.
- No modal opens another modal. Inspectors may use local tabs in one overlay.
- Disabled controls expose a textual reason and are not represented only by
  reduced alpha.
- Palette changes preview live and Cancel restores the opening state.

The global console follows the shared contextual MIX/SEND contract: global MIX
becomes WET in SEND, while DRY remains in routing/safety. Loader-local MIX
macros keep their loader-blend meaning and never participate in this substitution.

## Functional gates

- Every APVTS parameter is classified exactly once.
- Every direct visible parameter has exactly one semantic route; duplicate routes and
  unclassified scope-header states fail validation.
- A/B/C parameter sets are suffix-symmetric.
- Musical state outside APVTS has an explicit preset/state policy.
- CAB Export and MIX/SEND are either implemented or absent; empty commands are
  forbidden.
- Hidden parameters preserve automation and return unchanged when applicable.
- Screenshots and interaction probes cover Base/Dark/Light at 100/125/150%,
  all scopes, every SAT model, empty/missing assets, scrolling and focus.
- CAB screenshots additionally cover a transient IR, a long decaying IR,
  reverse, envelope, CLEAN, empty, missing and all six GLOBAL topologies.
- The GLOBAL I/O order is `LIMIT MODE`, `LIMIT QUALITY`, `THRESHOLD` (followed
  by product-specific safety state where applicable). Quality is the direct
  `FAST / CLEAN / TRUE PEAK` rail; quality and threshold remain visible but
  disabled with a textual reason while mode is `NONE`. There is no prompt route.
- SAT integration is blocked until its parity probe reports 231 classified
  states, 210 musical APVTS parameters, 9 external musical states, symmetric
  A/B/C scopes, visible NAM routes, visible alignment and visible SAFE CLIP.
