# Contextual control values

## Purpose

Some simple plugins expose one stable parameter through several DSP contexts. The
shared UI must preserve the parameter ID while adapting its usable range, discrete
values or idle display to the active context.

## Contract

- `ControlValuePolicy` may restrict a control's current range and provide either a
  uniform interval or a non-uniform list of snap values.
- The backend derives that policy from effective product state. Shared components
  never inspect product IDs or parameter IDs.
- Mouse and exact-text entry use the same `constrainControlValue()` function.
- Host automation remains authoritative. A policy only constrains user gestures;
  product DSP must still validate externally supplied values.
- `prepareForUiRefresh()` runs on the message thread before snapshots and may
  coordinate mode-dependent state owned by the product. It must not allocate audio
  resources or alter DSP buffers.
- Context-aware formatting receives `userIsInteracting`. Effective MIDI or sync
  values may be shown while idle, but the directly edited value must be shown during
  the gesture.

## Initial consumers

- STRE-TR `WINDOW`: continuous STRETCH, capped GRAIN and power-of-two FFT policies.
- FREQ-TR `FREQ`: effective MIDI display while idle and direct base value while
  editing; sync continues to use parameter substitution.
- FREQ-TR `WINDOW`: canonical Hilbert values capped by `MAX WINDOW`.
