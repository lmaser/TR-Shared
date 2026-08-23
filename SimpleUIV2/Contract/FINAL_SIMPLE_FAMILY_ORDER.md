# TR Simple UI V2 human layout order

Status: mandatory family standard; implemented for all simple plugins.

Illustrated decision source:
`DesignReference/simple-family-human-layout-reset-01.html`.

## Family anatomy

- The canonical simple shell remains `448 x 560` with exactly `MAIN` and `I/O`.
- The signature band remains 72 px high and role macros remain 76 px in diameter.
- MAIN is one plugin-owned, vertically scrollable surface. It must not be divided
  into generic conceptual pages.
- I/O is the only shared second workspace.
- MAIN has no persistent parameter footer. Processing, source and session controls
  share one scrollable reading flow; the signature and macros remain fixed.
- Musical controls used during normal sound design are direct MAIN rows. A prompt
  is reserved for source/session configuration or genuinely rare routing detail.
- Conditional controls appear beside their causal owner and retain their value
  while unavailable.

## MAIN sequence

Shared names preserve their relative order whenever the DSP permits it: MOD before
JITTER, STYLE after deterministic shaping, CHAOS FILTER before CHAOS DELAY. Common
source/session rows close MAIN in the stable order SYNC, RETRIG, MIDI, SIDECHAIN.

| Product | Macros | MAIN scroll order |
|---|---|---|
| ECHO-TR | TIME, FEEDBACK, REPLICATE, MIX | MODEL, MOD, JITTER, DUCK, STYLE, OFFSET, ENV FBK, GRAIN, CHAOS FILTER, CHAOS DELAY, SYNC, MIDI, SIDECHAIN |
| DISP-TR | FREQ, STAGES, FEEDBACK, MIX | SERIES, SHAPE, MOD, JITTER, ALTERNATE, STYLE, CHAOS FILTER, CHAOS DELAY, MIDI, SIDECHAIN |
| GRA-TR | TIME, PITCH, SCAN, MIX | MOD, SMOOTH, JITTER, STYLE, AUTO, TRIGGER, REVERSE, BACK / FORTH, CHAOS FILTER, CHAOS DELAY, SYNC, MIDI |
| STRE-TR | AMOUNT, PITCH, WINDOW, MIX | ENGINE, conditional GRAIN, JITTER, STYLE, TRIGGER, REVERSE, CHAOS FILTER, CHAOS DELAY, SIDECHAIN |
| FREQ-TR | FREQ, ENGINE, FEEDBACK, MIX | MOD, HARMONIC MOD, HARM/SHADOW, BIAS, FOCUS, COMB, conditional WINDOW/HILBERT MODE, POLARITY, JITTER, STYLE, CHAOS FILTER detail, CHAOS DELAY detail, SYNC, RETRIG, MIDI, SIDECHAIN |

HARM and SHADOW are mutually exclusive presentations of one slot. FREQ's
frequency-shifter processing controls enter MAIN only in the applicable engine
range. BIAS and FOCUS are direct rows; ENGINE has no duplicate route. DRY/WET
ALIGN, HOST COMP and MAX WINDOW belong to the shared alignment route, not the
plugin core.

## Shared I/O sequence

1. Fixed `FILTER OPTIONS` and `ROUTING` actions. Plugins with host-latency
   compensation add a fixed `ALIGNMENT` action beside them.
2. Consecutive `INPUT` and `OUTPUT` integrated-meter rails.
3. `PAN`.
4. `MIX MODE`, followed by conditional `DRY` and `WET` in SEND mode.
5. `LIMIT MODE`, followed by conditional `LIMIT QUALITY` and `THRESHOLD`.

The four scroll groups (`io-levels`, `io-image`, `io-mix`, `io-limiter`) are
created only by shared `makeCommonIoGroups()`. Product definitions provide their
meter-enabled INPUT and OUTPUT controls and may add fixed actions, but must not
redeclare or reorder the common PAN, MIX/SEND or limiter rows locally.

`LIMIT QUALITY` is a direct rail with `FAST / CLEAN / TRUE PEAK`. It is never
hidden in a prompt and, like `THRESHOLD`, remains visible but disabled with an
explanation while `LIMIT MODE` is `NONE`.

FILTER OPTIONS owns `HP ON`, `HP`, `HP SLOPE`, `LP ON`, `LP`, `LP SLOPE`,
`TILT` and `F / T POSITION`. Each HP/LP band is exactly one row: inline `ON`,
frequency rail and inline `6/12/24` slope. Sidechain HP/LP uses the identical
composition. Separate enable or slope rows are invalid. No direct FILTER surface
duplicates these controls.

ALIGNMENT leads with the shared `LIVE / COMPENSATED` composite mode and exposes
`DRY/WET ALIGN`, `HOST COMP` and `MAX WINDOW` below it. Mixed stored pairs show
`CUSTOM` without mutation. The route stays above the I/O scroll surface; none of
its controls may be hidden by ENGINE, scroll position or current host-comp state.
MAX WINDOW remains available while host compensation is off so latency can be
calibrated first. This grouping is shared by FREQ-TR and STRE-TR wherever the
three capabilities exist.

## Compatibility and verification

- Parameter IDs, ranges, serialized values, presets and DSP are unchanged.
  Automation metadata follows `COMPENSATED_ALIGNMENT.md` and
  `DSP_EFFECTIVE_CONTROL_STATES.md` for latency/configuration controls.
- Every simple definition exposes exactly `MAIN` followed by `I/O`. The legacy
  CORE/SHAPE/CTRL model is invalid and must fail definition validation.
- Every definition probe asserts macro order, complete MAIN order, absence of a
  persistent MAIN footer and
  complete parameter representation.
- Render MAIN and I/O, test contextual engine changes, terminal source rows,
  exact-value editing, focus, scrolling and every remaining prompt route.
- Deployment requires matching build/deploy hashes.
