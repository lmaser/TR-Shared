# LoaderUIV2 semantic palette acceptance

Status: implementation gate for SAT-TR and CAB-TR, 2026-07-29.

LoaderUIV2 consumes the complete colour tables and semantic roles defined by
`SimpleUIV2/Contract/SEMANTIC_PALETTE_ACCEPTANCE.md`. It does not define a
loader-specific palette or select colours from `VisualStyle` in product code.

## Phase A: shared palette adoption

- BASE, DARK and LIGHT use the exact shared role values.
- Loader navigation, signature heading, macro deck, rows, GLOBAL dock and
  GLOBAL console request semantic roles from `SimpleV2LookAndFeel`.
- Disabled signatures retain text identity and use disabled hierarchy; colour
  is never their only state indication.
- Small labels use `text` or `secondaryText`, never LIGHT accent red.
- Palette preview, Cancel and Apply retain the shared settings behaviour.

## Phase B: meters and loader integration gate

- SAT-TR and CAB-TR each render a full canonical editor capture in all three
  palettes from their real processor/editor integration.
- Both signatures render the shared 4 px persistent INPUT/OUTPUT edge meters
  from real global peaks, with peak hold, clip latch and click reset. Loader
  selection changes signature semantics, never the global meter source.
- All eleven shared colour roles are asserted by exact ARGB value.
- Existing MAIN, I/O, circular A/B/C selector, signature, ENABLE, GLOBAL console, scrolling,
  drag/drop and product-specific access contracts remain unchanged.
- SAT transfer and CAB kernel signatures keep their causal DSP representation;
  palette propagation must not alter signature geometry or parameter mapping.
- `processedSignal` remains reserved. It is not substituted for transfer curves,
  IR kernels, generic accent or meters.

Wet waveform remains outside this gate. Its family rollout is still blocked by
the professional-polish telemetry pilot; edge meters are required here.
