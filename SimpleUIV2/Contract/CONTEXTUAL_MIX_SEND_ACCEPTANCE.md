# Contextual MIX / WET acceptance

## Scope

This contract applies to the global dry/wet macro in ECHO-TR, DISP-TR, FREQ-TR,
GRA-TR and STRE-TR, and to the global console macro in CAB-TR and SAT-TR.
Loader-local MIX controls are outside this rule because they blend an individual
loader into the loader network rather than controlling the final INSERT/SEND mix.

## Behaviour

- INSERT presents `MIX` and binds the macro to the existing `mix` parameter.
- SEND presents `WET` in the same position and binds it to `wet_level`.
- Switching mode never copies, resets or rewrites either value. Returning to a
  mode restores the value already stored in its parameter.
- Parameter IDs, host automation and serialized state remain unchanged.
- SEND presents `DRY` in I/O/global routing. It does not present a second WET
  control because the contextual macro is the direct WET route.
- The label, value, attachment and accessible title update in the same UI refresh.
- Focus remains on the same macro component across the substitution.

## Acceptance journeys

1. Set MIX and WET to visibly different values.
2. In INSERT, verify label `MIX`, binding `mix` and the stored MIX value.
3. Select SEND and verify label `WET`, binding `wet_level`, stored WET value and
   visible DRY row.
4. Return to INSERT and verify the original MIX value is restored.
5. Verify no `wet-level-control` row is present and no loader-local MIX changed
   semantic meaning.
