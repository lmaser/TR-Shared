# TR Loader UI V2

Shared declarative UI family for `CAB-TR` and `SAT-TR`.

- `Contract/LoaderPluginDefinition.h`: product-independent definition model.
- `Contract/LOADER_UI_V2_CONTRACT.md`: layout, state and interaction rules.
- `Contract/SAT_UI_V2_PARITY_ACCEPTANCE.md`: SAT access and state migration gate.
- `Contract/LOADER_SEMANTIC_PALETTE_ACCEPTANCE.md`: phases A+B for shared colour
  adoption and real SAT/CAB editor verification.
- `Tools/generate_loader_parameter_manifest.py`: deterministic source baseline.
- `Tools/audit_loader_ui_v2_contract.py`: contract and manifest gate.
- `Runtime/LoaderEditorHost.*`: shared JUCE shell with MAIN/I-O local modes and the aggregated GLOBAL console.
- `Runtime/LoaderEditorHost.*`: accessible circular A/B/C selector in the signature header.
- `Baseline/`: generated parameter/state inventories; do not edit by hand.

LoaderUIV2 composes SimpleUIV2 primitives. It does not add loader branches to
`SimpleEditorHost` and does not replace DSP or parameter IDs.

The canonical shell is `480 x 560`: task tabs remain horizontal and the
loader-specific signature spans the exact `20..460` inner guide. Two solid
triangles around `A/B/C / SOURCE` select the previous or next loader circularly;
neither endpoint is disabled. `LoaderSignatureView` paints immutable backend snapshots and never
reads live DSP buffers.

CAB-TR publishes a bounded min/max summary of the final prepared convolution
kernel. GLOBAL publishes routing topology. SAT-TR reserves the same host API for
its separately accepted dynamic-transfer projection.
