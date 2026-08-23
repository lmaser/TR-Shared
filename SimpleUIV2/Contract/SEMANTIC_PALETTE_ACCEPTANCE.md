# TR Simple UI V2 semantic palette acceptance

Status: accepted and deployed across ECHO, DISP, FREQ, GRA, STRE, CAB and SAT
on 2026-07-29. RES remains outside the current implementation scope.

## Palette tokens

| Role | LIGHT (Freezer) | DARK (Cell) |
| --- | --- | --- |
| `background` | `#F2F1EB` | `#080B08` |
| `surface` | `#E4E3DD` | `#101510` |
| `text` | `#1A1D1B` | `#BDF95B` |
| `secondaryText` | `#626861` | `#739B55` |
| `divider` | `#A8ADA7` | `#2E4A2E` |
| `accent` / `focus` | `#E54835` | `#D7FF45` |
| `processedSignal` | `#7859C7` | `#56D6A0` |
| `endpointAResponse` | `#1D64B7` | `#4D8EFF` |
| `endpointBResponse` | `#9C3475` | `#FF70A6` |
| `effectiveResponse` | `#202522` | `#EAF4E2` |
| `meterSignal` | `#748078` | `#6B936D` |
| `meterPeak` | `#333A35` | `#BDF95B` |
| `error` | `#C42C23` | `#FF6B62` |

## Semantic rules

1. LIGHT is the default: a technical paper treatment inspired by Freezer,
   with controlled violet processed telemetry.
2. DARK is a green-terminal environment inspired by Cell. Green is its primary text language,
   not a hard-coded decoration or a state inherited by another palette.
3. LIGHT retains the technical paper treatment. Its violet belongs only to
   measured processed-output telemetry.
4. `accent` communicates interaction, selection and parameter geometry.
   `processedSignal` must never be used as a generic accent, focus ring or
   input meter colour.
5. Small informational text uses `text` or `secondaryText`. LIGHT accent red
   is not valid for small labels because it does not reach AA contrast for
   that use against the approved background.
6. No component may select colours from `VisualStyle` directly. Components
   request a semantic role from `SimpleV2LookAndFeel`.
7. Appearance changes preview live. Cancel restores the previous global style;
   Apply persists the previewed style.
8. Snapshot A, snapshot B and Effective response use their dedicated semantic
   roles. They may not reuse any band identity colour; consumers reinforce the
   distinction with dash pattern or stroke weight whenever traces can overlap.

## Family acceptance

- All seven in-scope products render LIGHT and DARK from the same complete
  semantic palette tables, without product-local colour overrides.
- Palette roles are asserted by ARGB value and full-editor captures are checked
  at canonical size.
- `processedSignal` is used only by the accepted real-telemetry pilot in ECHO
  and FREQ. It remains reserved in DISP, GRA, STRE, CAB and SAT and must never be
  synthesized from parameter values or substituted for transfer/IR signatures.
