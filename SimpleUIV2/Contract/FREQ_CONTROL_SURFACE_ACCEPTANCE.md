# FREQ-TR control surface acceptance

Status: implementation contract, 2026-07-28.

## Coverage

- The source manifest contains 60 musical APVTS parameters and 2 persistent musical-state values.
- Route coverage must remain 62 / 62 after every layout change.
- The 9 retired UI parameters are appearance and geometry legacy state, not missing musical controls.
- No musical parameter may disappear to simplify a page. Every value is direct, conditional, an inline accessory, or owned by a visibly launched prompt.

## Composition

- MOD + HARM form one row. HARM changes the value law of MOD and remains a separately automated parameter.
- Two independent continuous parameters do not share a 448 px row.
- INPUT and OUTPUT remain consecutive and share the same in-rail meter grammar.
- FILTER and SIDECHAIN bands may compose enable, frequency and slope when each value remains legible and editable.

## Fixed routes

- MAIN exposes SYNC, RETRIG, MIDI and SIDECHAIN without scrolling.
- I/O exposes FILTER OPTIONS, ROUTING and ALIGNMENT without scrolling.
- ALIGNMENT leads with `LIVE / COMPENSATED`; mixed legacy pairs show derived
  `CUSTOM` without mutation. `DRY/WET ALIGN`, `HOST COMP` and `MAX WINDOW`
  remain directly editable below it and are always preconfigurable.
- MIDI and SIDECHAIN keep one-click enablement; their multi-parameter details use prompts.
- Every prompt route uses `+`. The `>` glyph is reserved for real navigation and must not open an overlay.

## Validation

- Unknown, duplicated or unrepresented inline parameters are contract errors.
- A prompt-owned parameter cannot also be an editable surface control.
- Build verification must run the Shared probe, FREQ definition probe, manifest check and FREQ audit.
