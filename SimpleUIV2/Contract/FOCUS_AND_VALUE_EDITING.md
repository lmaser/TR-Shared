# Simple UI V2 focus and exact-value contract

## State model

Keyboard focus, parameter value, parameter recency and open detail are independent
states. Focus must never be persisted, automated or inferred from the last parameter
whose value changed.

Only the component containing JUCE's current keyboard focus may draw a focus
indicator. Moving focus outside that component must repaint the complete previous
indicator immediately; no retained fragments are allowed.

## Focus geometry

- Rotary presentation: a two-pixel circular ring replaces the knob's outer
  neutral ring. This applies both to top-level macros and to product-neutral
  contextual rotaries inside a specialist workbench.
- Row and detail control: two complete horizontal lines, inset two pixels from the
  control's upper and lower edges. Vertical sides are never drawn.
- Focus uses the active style's focus colour.
- Opening a prompt transfers focus into the prompt. The source row must not remain
  visually focused behind it.
- Hover, active/toggled state and dirty preset state must not use focus geometry.

## Pointer and keyboard behaviour

- Clicking or dragging a slider focuses only that slider's descriptor control.
- The vertical wheel belongs to the nearest task/detail viewport, including while
  the pointer is over a focused slider or its rail.
- Sliders never consume the wheel to edit a parameter. Values are changed by drag,
  keyboard adjustment or numeric editing.
- Forwarding the wheel preserves parameter focus and never begins an automation
  gesture. A role macro outside a scrollable viewport leaves the wheel inert.
- Tab traversal moves one focus target at a time.
- Focusing a control outside the visible task viewport scrolls the shortest distance
  required to reveal the complete descriptor.
- Each task remembers its transient vertical position while the editor remains open.
  Scroll position is not preset, session or automation state.
- The mouse wheel over a row slider scrolls the task viewport and never changes the
  parameter value.
- Right-click actions may open detail without changing the parameter value.
- Closing a prompt returns to normal traversal; focus is not stored as UI state.

## Exact-value editing

- A single click on an editable value opens its text editor and selects only the
  first editable numeric token, including its sign and decimal separator. Prefixes
  and units such as `x`, `ms`, `%`, `dB`, `Hz` and `kHz` remain visible and
  unselected. A semantic token such as `-INF` is selected as a whole when no number
  exists. Exact-value editing has no separate symbol button.
- A product backend may provide a semantic formatter/parser for a control. This
  semantic domain takes precedence over generic descriptor formatting and must
  round-trip without changing the stored parameter range or session compatibility.
- Row value labels and their text editors use the same 20 logical-pixel box,
  vertically centred in the descriptor and right-justified. Entering edit mode must
  not move the text on either axis or resize the row.
- Resting labels reserve the same two-pixel right caret allowance used internally
  by JUCE's TextEditor. Render verification requires zero-pixel horizontal movement
  between resting and editing ink bounds.
- While editing, the text editor has no independent outline. The descriptor retains
  its normal row or macro focus geometry, exactly as if its slider had focus.
- Opening the editor must not change the parameter.
- Runtime refreshes and host automation must not overwrite text while the editor is
  active.
- Return or focus loss commits once through the parameter's formatter/range.
- Escape discards the pending text and preserves the current parameter.
- Choice labels are not free-text editable.

## Shared editable fields and confirmations

- Persistent full-field text entry uses `SimpleFieldTextEditor`. Numeric curve and
  parameter entry uses `CurveNumericField` or the descriptor exact-value path.
  Product-local editable `Label`/`TextEditor` variants are not permitted without a
  documented semantic exception.
- Resting and editing ink bounds must remain identical on both axes. The render
  gate requires `x = 0 px` and `y = 0 px`; a tolerance is not accepted.
- Confirmation flows owned by UIV2 use `SimpleConfirmationPanel`, attached to the
  editor that opened them. The panel uses the active palette, shared margins and
  deterministic focus traversal; Escape is equivalent to Cancel.
- `juce::AlertWindow` and `NativeMessageBox` are prohibited in active UIV2 paths.
  A native file chooser remains an allowed platform integration because it selects
  files rather than presenting a product-styled confirmation.

## Required verification

- Move focus across at least two macros and two rows; assert that the previous
  descriptor no longer contains keyboard focus.
- Render macro, contextual-rotary and row focus geometry.
- Open an exact-value editor without typing and assert no value change.
- Keep edited text through multiple runtime refresh cycles, then commit and assert
  the parsed parameter value.
- Open every shared confirmation through its real owner, verify centred geometry,
  palette inheritance, Cancel/Escape and the return path to the originating view.
- Run the global geometry matrix and the shared-control consistency gate before
  accepting changes to selectors, editable fields or confirmations.
