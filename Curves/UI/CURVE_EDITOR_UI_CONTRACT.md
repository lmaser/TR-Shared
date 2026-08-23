# TR Curve Editor UI Contract

## Shared owner

`TR-Shared/Curves/UI` owns the fixed `1040 x 680` host geometry, the `760 / 240`
canvas-inspector split, control height/gaps, horizontal keyboard-focus keylines,
button behaviour, rail behaviour, exact numeric-field styling and numeric-token
selection. MATRIX and SAT WaveShape consume these controls directly.

## Required common behaviour

- The canvas, inspector, toolbar and status row use `TRCurveEditorLayout.h`.
- X, Y and CURVE are stable inline fields: opening the editor cannot move text or
  bounds; Return commits; Escape restores; focus loss commits.
- NODES, DRAW, GRID, SNAP, UNDO, REDO and reset actions use
  `TRCurveEditorControls.h`; direct JUCE ComboBox/TextBox dialects are forbidden.
- Every rendered curve editor must emit a geometry snapshot with declared rules.
- Keyboard focus is shown only by the shared horizontal keylines.

## Justified WaveShape extensions

WaveShape may add A/B draft tabs, BIPOLAR, Apply and Cancel because it edits two
processor-owned drafts transactionally. These controls may occupy the title and
left toolbar extension cells, but cannot alter the shared body grid or inspector.
Opening the editor never changes audio; only Apply commits backend state.
