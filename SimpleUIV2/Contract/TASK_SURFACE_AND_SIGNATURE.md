# Simple UI V2 task surface and visual signature contract

## Task ownership

- Every direct control belongs to exactly one task and one named group.
- MAIN owns the complete product-specific sound-design sequence. I/O owns only
  the shared signal-flow surface; legacy CORE/SHAPE/CTRL subdivisions are invalid.
- The main surface has no persistent footer and no implicit fallback controls.
- Common source/session controls close the MAIN viewport in the stable relative
  order SYNC, RETRIG, MIDI, SIDECHAIN. Missing capabilities leave no placeholder.
- A prompt or inspector route remains beside its owning control. It does not create
  a second toggle or parameter binding elsewhere.
- Product definitions may add groups and controls without changing the host layout.

## Semantic ordering

- Groups follow the user's processing path or decision sequence, not declaration
  history. I/O places shared FILTER OPTIONS and ROUTING utilities in a fixed band,
  then the scrollable paired input/output controls, image, mix/send and dynamics.
- Controls with the same semantic role keep the same relative order across
  products whenever the signal path permits it.
- Within a group, the primary continuous adjustment precedes its enable/detail
  controls. Secondary texture, modulation and chaos stages follow the primary
  shaping stage.
- When an enable control gates dependent values, the enable control precedes those
  disabled/enabled values. Filter and sidechain HP/LP bands compress that sequence
  into one shared row: inline ON, frequency rail and inline slope. Split ON or slope
  rows are prohibited across the simple family.
- A macro may declare parameter alternatives for mutually exclusive representations
  of one gesture. ECHO TIME binds to milliseconds while free and to host subdivisions
  while synchronized; switching representation never overwrites either stored value.
- Spectral controls have one ownership surface. When FILTER OPTIONS exists, HP,
  LP, TILT and filter position live there in that order and no direct FILTER group
  repeats them. Spatial controls such as PAN belong to IMAGE.
- Limiter controls have one stable I/O sequence: `LIMIT MODE`, `LIMIT QUALITY`,
  `THRESHOLD`. Quality is the direct `FAST / CLEAN / TRUE PEAK` rail; quality
  and threshold remain visible but disabled with a reason while mode is `NONE`.

## Scalable viewport

- The canonical simple shell is `448 x 560`. Header, signature, macro geometry,
  typography and hit targets do not shrink to achieve this height.
- Header, task tabs, visual signature and role macros remain fixed.
- The signature-to-macro gap is at least 12 logical pixels and the macro-to-task
  gap is at least 20 logical pixels.
- Named groups and direct controls live in one vertical task viewport.
- Direct-page group labels are silent by default. `visible` is an explicit,
  reviewed exception; `automatic` remains visible in inspectors but silent on a
  direct page.
- Page-level fixed actions live above the viewport, share one equal-width row and
  never scroll with parameters. They are navigation utilities, never parameter
  duplicates.
- The viewport has no horizontal scrolling.
- At canonical height, a five-row direct page closes on the 20-pixel bottom margin.
  I/O keeps INPUT and OUTPUT visible together before scrolling to later controls.
- All rows reserve the same value and route columns, whether or not a route exists.
- Every row rail uses the shell's visual axis. In the canonical 448-pixel shell
  that axis is `x=224`; the task viewport's scrollbar reservation must be
  compensated rather than allowed to pull rails left.
- Label, rail, value and route are one shared row grid. Adding or removing a `+`
  never changes rail bounds, value bounds or their centres.
- At a rail maximum, the gesture centre remains at least 19 logical pixels before
  the value column. With the largest shared 7-pixel thumb radius this leaves at
  least 12 pixels between visible gesture edge and value ink.
- The scrollbar is visible only when content overflows and occupies a stable,
  pre-reserved right lane so rows do not resize when it appears.
- Focus auto-scroll, per-task transient position and wheel behaviour follow
  `FOCUS_AND_VALUE_EDITING.md`.
- Contract fixtures must cover at least 4, 8 and 12 direct controls.

## Nesting

- Direct controls are the first level.
- A `+` route or right-click may open one prompt or inspector level.
- A detail surface may contain named groups but must not open a second nested detail
  surface.
- Parameters owned by a prompt do not reappear as editable direct controls. A
  duplicated summary is allowed only when read-only and explicitly justified by
  the product contract.
- A detail route must expose a coherent advanced operation, not compensate for a
  presentation that could fit in the owning group. A binary mode with at most two
  dependent continuous values expands inline and does not open an inspector.
- A discrete choice placed among parameter rails uses the same rail presentation,
  including binary choices. A segmented selector is reserved for a deliberately
  button-based group and must not interrupt a vertical sequence of rails.
- A compact segmented selector uses the family token width. A deliberately wide
  specialist row may request `segmentedFillAvailable`; every complete option label
  must then fit without ellipsis at the product's minimum supported width. The
  shared validator accepts two through five segments; a sixth option requires a
  different interaction pattern instead of compressing the row further.
- An editable control that opens a detail surface is not repeated inside that
  surface unless it navigates three or more genuinely different detail groups.

## Integrated level meters

- INPUT and OUTPUT are one semantic pair. They share a LEVELS group, remain
  consecutive in that order and are visible together before scrolling.
- A gain control with metering uses one rail. The signal fill, peak-hold mark and
  gain thumb are layers of that rail; a second meter rail is prohibited.
- Signal fill is mapped from -60 dB to 0 dB before ballistics are applied. Meter
  activity never changes gain, focus, value geometry or layout.
- Meter signal, peak hold, clipping and keyboard focus use distinct semantic colour
  roles. Clipping changes the hold mark only.
- Detail title, close and footer actions align to the same inner edge. The body may
  stop short only by the shared 6 px scrollbar lane plus its 2 px separation.
- Overflow alone never converts groups into prompts or hides them behind `MORE`.

## Preset browser

- Search, list rows and footer fields share one right content edge; only the
  pre-reserved scrollbar lane may stop list rows short.
- Previous/next are icon controls beside search. File operations and preset
  mutation actions remain separate.
- Mutation and file actions are anchored to a divided footer. Empty library space
  expands the list viewport rather than creating an ungrounded action block.
- Escape clears a non-empty search first; Escape with an empty search closes the
  browser.

## Visual signature

- The fixed signature band is at least 44 logical pixels high; the canonical simple
  shell uses 72 pixels.
- Every product declares one semantic signature model. Shared rendering may branch
  on that model, never on product ID, display name or parameter ID.
- The 72-pixel band, clipping, padding, contrast, reduced-motion behaviour and
  response envelope are common across products. A product-specific signature must
  not move or resize tabs, macros or the task viewport.
- A model receives semantic roles rather than product-specific parameter IDs. A
  backend may override a role with normalized effective telemetry when the audible
  value is derived from several parameters or host state. Raw DSP buffers and
  sample-level data never cross into the message thread.
- Every declared role must change pixels in every visual style. Parameters that do
  not affect audible structure must not be added merely to make the trace busier.
- LIGHT and DARK change drawing grammar, not the causal geometry
  supplied by the model. Style selection must not move an event in time or invent
  additional processing stages.
- `afterimage` is the generic model and consumes the established
  `afterimageDistance`, `afterimageDensity`, `asymmetry` and `stereoTopology` roles
  when they are declared.
- `delayTimeline` is a single horizontal temporal field. It consumes
  `eventSpacing`, `recurrence`, `satelliteDensity` and optional
  `feedbackPolarity`. Event position expresses time, height and alpha express
  relative energy, and marks closer than 2 logical pixels are merged. A main event
  always owns the merged coordinate so changing auxiliary density cannot move the
  underlying generation.
- `delayTimeline` renders one generation at zero recurrence and uses an audibility
  threshold of -36 dB. Visible generation capacity is derived from effective event
  spacing and the drawable width, with a defensive maximum of 28. Unity feedback
  fills the available field. Additional or clipped generations are omitted; no
  continuation glyph or decorative trailing artifact is rendered.
- Auxiliary delay taps repeat as one fixed cluster around each recursive
  generation. They do not branch recursively unless the product DSP actually feeds
  those taps back and its model contract explicitly says so.
- Motion uses the single FULL interpolation policy and must not run an unrelated
  perpetual phase. System reduced-motion disables interpolation and audio response.
- Bounded output peak may modulate only alpha or pulse.
- Continuous event illumination is allowed only when driven by effective timing and
  gated by real signal telemetry. A free-running decorative playhead is prohibited.
- A plugin may promote a parameter represented by its signature to a role macro
  when it is a primary continuous performance gesture. The parameter then has one
  editable surface: it must be removed from direct task rows.

## Appearance settings

- The settings panel exposes the two suite-wide appearance styles LIGHT and DARK.
  The selected style previews immediately while the panel is open.
- Motion intensity, secondary palette and visual-response controls are not exposed:
  motion is FULL and visual response is enabled unless system reduced-motion applies.
- The shell header contains only product identity and version. Maker identity appears once as
  `by NMSTR` inside the settings panel, alongside the GitHub/report action and the Ko-fi support action.
- Semantic label colours are recomputed from the active LookAndFeel during preview;
  labels never retain the previous style's accent.
- An overlay computes semantic colours only after it inherits the editor
  LookAndFeel. Opening or reopening directly in LIGHT or DARK must produce
  the same colours as a live preview of that palette.
- The settings glyph is one solid eight-tooth silhouette with flat tooth caps,
  defined shoulders, regular valleys and a concentric hole. Additive bars,
  saw-tooth stars and platform-font glyphs are prohibited.
- Preview must not write global state. Appearance has no per-instance state.
- Cancel, Escape, close and outside dismissal restore the appearance active when
  the panel opened.
- Apply commits the currently previewed suite-wide style, then closes.
- GitHub/report opens the configured issue URL. Ko-fi support opens
  `https://ko-fi.com/nemester`; both actions use an explicit confirmation step.

## Verification

- Validate definition and route coverage.
- Render MAIN and I/O at 100%, 125% and 150%.
- Assert overflow, focus auto-scroll, per-task restoration and disabled slider wheel.
- Assert every direct rail shares the canonical shell axis, including rows with
  and without a detail route.
- Render all three visual styles and fail if any semantic role does not change pixels.
- For model-specific signatures, render a silent/minimal state, a representative
  musical state and a bounded extreme state. Assert the fixed signature geometry,
  event merging, stable main-event anchors, viewport-derived density and clean
  trailing-edge clipping.
- Assert immediate settings preview, reversible Cancel and persistent Apply.
- Apply each palette, close and reopen Appearance, then assert all semantic label,
  toggle and focus colours against the active LookAndFeel.
