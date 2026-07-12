# TR-Shared

Shared UI, layout, audit, and DSP helper code for the TR plugin suite.

This repository is intended to contain reusable source-only components used by
the individual TR plugins. Plugin-specific DSP engines and build artifacts
should stay in their own plugin repositories.

## Contents

- `SimpleUI/`: shared UI contracts, prompt helpers, simple plugin layout logic,
  and audit scripts.
- `LoaderUI/`: shared SAT/CAB loader layout helpers.
- `SimpleDSP/`: shared lightweight DSP helpers for simple plugins.

## Repository Rules

- Keep this repo source-only.
- Do not commit build outputs, rendered audio, cache files, or analysis dumps.
- UI/UX behavior that should be consistent across plugins belongs here, not in
  each plugin.
