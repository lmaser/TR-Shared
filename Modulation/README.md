# TR Shared Modulation

Reusable modulation infrastructure for TR audio plug-ins. This directory is product-neutral: EQ-TR is the first adopter, but product destinations and UI belong in their own integration layers.

## Current scope

MX1 provides the persisted model:

- eight named macro slots;
- up to 64 ordered routes;
- main and auxiliary sources, polarity, signed amount and destination identifier;
- editable main and auxiliary curves with up to 16 control points;
- shared INPUT and SIDECHAIN detector settings;
- deterministic JUCE `ValueTree` serialization under `MODULATION`;
- validation, missing-state migration and atomic replacement;
- monotonic route IDs plus append, remove and reorder helpers.

MX2 adds the product-neutral runtime in `Runtime/TRModulationRuntime.h`:

- bounded 1024-sample curve LUT compilation outside the audio thread;
- a fixed-capacity compiled graph with deduplicated source/curve evaluations;
- shared INPUT and external SIDECHAIN envelope detectors;
- exact Source → Curve → Polarity → Aux → Amount evaluation;
- destination accumulation, headroom mapping, clamp and audio-rate smoothing;
- three-slot, single-writer graph publication with lock-free audio readers;
- coherent atomic telemetry for later DSP/graph/UI parity;
- zero-allocation, zero-lock `processBlock`.

MX3 adds the shared workspace in `UI/TRModulationWorkspace.h`:

- a reusable `MOD` header entry and embedded returnable workspace;
- eight always-visible Macro cards and a virtualised 64-route matrix;
- searchable in-surface Source, Aux and Destination selectors;
- explicit unavailable destinations with reasons instead of silent degradation;
- a responsive route inspector for wide, medium and compact surfaces;
- an inline 16-point curve editor using the exact MX2 runtime compiler;
- keyboard order, accessible naming, tooltips and shared two-keyline focus;
- deterministic visual fixtures at 448/760/1040/1600 px and 100/125/150%.

SCJ-1 adds the schema-2 source foundation without exposing new product controls:

- four fixed analysis profiles with stable IDs and explicit tap/feature metadata;
- one fixed `random:hold:1` descriptor with validated rate, sync, slew, seed and
  retrigger persistence, kept runtime-unavailable until SCJ-2;
- lossless schema-1 detector migration to canonical schema 2;
- a compiled active-source mask, so Macro-only graphs perform no detector work;
- a fixed-capacity `AnalysisSourceBank`;
- separated conditioner, Peak extractor and control smoother stages;
- sample-equivalent Peak behavior against the frozen MX2 detector oracle;
- reserved RMS and Spectral Energy profiles for staged SCJ-2/SCJ-3 qualification.

SCJ-2 makes the first reserved sources executable in EQ-TR:

- causal exponentially weighted RMS with a 10 ms, sample-rate-derived power
  integration and stereo power averaging;
- deterministic `random:hold:1` using a fixed TR hash, Free Hz or tempo-sync
  timing, transport or Free Run retrigger, and optional end-of-step slew;
- optional host sample/PPQ/BPM context with a block-invariant internal fallback;
- per-source value, availability and clipping telemetry;
- a persisted source editor for Peak/RMS detector conditioning and Random Hold;
- Source/Aux choices for SC 2 RMS and Random Hold in UNI or BI form;
- no host-automatable source settings and no PDC.

SCJ-3 makes the final reserved analysis source executable in EQ-TR:

- preallocated Hann-windowed Spectral Band Energy with a 20 ms target window,
  75% overlap and FFT size derived from the host sample rate;
- Parseval/window-power calibration and HP/LP bin selection;
- zero FFT work when no Spectral route is active;
- control-delay telemetry without audio delay or PDC;
- Source/Aux and persisted editor support for SC 3 Spectral;
- qualified audio behavior at 44.1/48/88.2/96/192 kHz and Release CPU gates.

MIDI-MACRO advances the persisted model to schema 3 and adds:

- eight fixed MIDI sources: Note, Velocity, Gate, Mod Wheel, Pitch Bend,
  Channel Pressure and two configurable CC slots;
- per-source Omni/1..16 channel filtering, CC assignment and smoothing;
- sample-offset-aware MIDI event consumption from a fixed 512-event buffer;
- two-stage Source -> Macro -> product-destination evaluation;
- explicit rejection of Macro -> Macro routes, so the graph remains acyclic;
- separate base/effective Macro telemetry without writing host parameters from
  the audio thread;
- schema-1 and schema-2 migration to deterministic schema-3 MIDI defaults;
- no new host-automatable source settings and no PDC.

UNIFIED-SC-1 advances the persisted model to schema 4 without changing product
sound:

- independent Attack/Release with an exact linked-Smooth compatibility mode;
- explicit channel-link, activity-gate and Hybrid detector state;
- strict schema-1/2/3 migration to canonical schema 4;
- `blockControl`, `sampleControl` and typed `audioSignal` destination domains;
- bounded `ConditionedAudioView` and routed-audio contracts;
- `audioSignal` routes accept analysis sources and automatically capture their
  conditioned audio; scalar-only Macro, MIDI and Random Hold sources are rejected.

SIGNAL-PARITY-1 advances the model to schema 5. Detector profiles now persist a
`CONTROL` or `CARRIER` response. `CARRIER` is a shared, sample-rate-aware conditioning
law for audio-rate consumers; it is not a FREQ-only source. FREQ is the first product
to register a `SIGNAL / CARRIER` destination and migrate its old sidechain workflow.

The first multi-product adoption adds `Integration/TRParameterModulationBridge`
and `UI/TRSimpleModulationWorkspace`. DISP-TR and STRE-TR use these adapters with
product-owned continuous destination registries; details and qualification are
recorded in [TR-MODULATION-DISP-STRE-ADOPTION-REPORT-20260804.md](../../DesignReference/TR-MODULATION-DISP-STRE-ADOPTION-REPORT-20260804.md).

It deliberately contains no product parameter mutation or destination registry implementation. Those enter in MX4.

## Limits fixed by the V1 contract

| Item | Limit |
|---|---:|
| Macros | 8 |
| Routes | 64 |
| Points per curve | 16 |
| Runtime LUT size | 1024 |
| Macro name | 32 characters |
| MIDI source profiles | 8 |
| MIDI events per host block | 512 |

The frozen V1 semantics remain in [TR_MODULATION_V1_CONTRACT.md](../../DesignReference/TR_MODULATION_V1_CONTRACT.md). The source extension and implementation status are recorded in [TR-MODULATION-SIDECHAIN-JITTER-ABSTRACTION-AUDIT-20260804.md](../../DesignReference/TR-MODULATION-SIDECHAIN-JITTER-ABSTRACTION-AUDIT-20260804.md), [TR-MODULATION-SCJ1-IMPLEMENTATION-REPORT-20260804.md](../../DesignReference/TR-MODULATION-SCJ1-IMPLEMENTATION-REPORT-20260804.md), [TR-MODULATION-SCJ2-IMPLEMENTATION-REPORT-20260804.md](../../DesignReference/TR-MODULATION-SCJ2-IMPLEMENTATION-REPORT-20260804.md), [TR-MODULATION-SCJ3-IMPLEMENTATION-REPORT-20260804.md](../../DesignReference/TR-MODULATION-SCJ3-IMPLEMENTATION-REPORT-20260804.md) and [TR-MODULATION-MIDI-MACRO-DESTINATION-IMPLEMENTATION-REPORT-20260804.md](../../DesignReference/TR-MODULATION-MIDI-MACRO-DESTINATION-IMPLEMENTATION-REPORT-20260804.md).

## State API

Include `State/TRModulationState.h`. Callers build or edit a `TR::Modulation::State`, then call `validateAndNormalise` before use. `encodeState` refuses invalid input. `decodeState` never returns a usable state when validation fails. `replaceStateInParent` constructs and validates the complete replacement first, so an invalid candidate cannot partially change the owning preset tree.

`readStateFromParent` treats a missing `MODULATION` child as a legacy preset and returns the default current state with `migratedFromMissingState=true`; it does not mutate the source tree. Schema-1, schema-2 and schema-3 children are decoded by their frozen layouts and converted to schema 4 with `migratedFromPreviousSchema=true`.

Unknown well-formed source and destination identifiers are retained during round-trip. This permits forward-compatible preset transport while the product registry decides whether a route is currently executable.

## Verification

EQ-TR owns the first conformance suite in `EQ-TR/Tests/ModulationStateTests.cpp`.

```powershell
EQ-TR-DSP-Tests.exe --mx1-modulation-only
EQ-TR-DSP-Tests.exe --mx2-modulation-only
EQ-TR-DSP-Tests.exe --mx3-modulation-only
EQ-TR-DSP-Tests.exe --render-mx3-ui <output-directory>
```

Run the gate in both Debug and Release. The full legacy EQ-TR DSP suite remains a separate Release gate because its realtime thresholds are intentionally unsuitable for an unoptimised Debug binary.

## Runtime semantics fixed in MX2

- Curve curvature uses a monotonic cubic Bézier segment. Positive values bend upward, negative values downward, and all control values remain inside the endpoint interval. Runtime evaluation linearly interpolates the compiled LUT.
- In linked mode, detector `SMOOTH=s` maps to `attack = 0.5 + 49.5·s² ms` and `release = 20 + 980·s² ms`. Independent mode uses persisted Attack and Release directly.
- Detector HP/LP use one, two or four cascaded one-pole sections for 6, 12 or 24 dB/oct respectively. The detector takes the maximum rectified value across at most two channels after filtering and detector gain.
- For a bipolar envelope route, `CENTER` is mapped to the 0.5 point before Curve and Polarity. It never reads raw bipolar audio.
- Positive accumulated depth uses the headroom from base to 1; negative depth uses base to 0. The route sum is clamped once, after all routes.
- The default Macro source smoothing is 5 ms. Destination smoothing is supplied by the product descriptor and compiled to a per-sample coefficient when a graph revision becomes active.
- A missing external sidechain bypasses any route that needs it. INPUT is never substituted.
- Analysis profiles expose Peak, RMS, Hybrid and Spectral features. Channel Link
  is explicit (`Default`, `Maximum`, `Mean Energy`, `Mid` or `Side`); Default
  preserves maximum linking for Peak and mean energy for RMS.
- Detector conditioning is calculated once per active profile and feeds both the
  scalar control signal and its bounded `ConditionedAudioView`.
- Profiles with an Activity Gate may also expose a bounded per-sample activity
  signal for audio consumers. Profiles without a gate do not write this signal.
- A persisted `CARRIER` response selects the qualified Butterworth/DC conditioner,
  distinct pre-follower audio view and Smooth-linked carrier/control followers.
  Any product with a compatible typed signal port may consume it.
- Activity Gate threshold, hysteresis and hold are causal. Compiled compatibility
  profiles may additionally request non-persisted attack/release fades and a
  peak trigger; normal saved-state behavior remains unchanged.
- Source telemetry distinguishes unsupported, disconnected, silent and active
  signals. Non-finite detector input is sanitised before filtering.
- MIDI events retain their sample offsets inside the host block. Unsupported
  messages are ignored and overflow is counted instead of allocating.
- A route may target a Macro only when its main and auxiliary sources are not
  Macros. Effective Macros are calculated first and may then feed product
  destinations; recursive or chained Macro destinations are rejected.
- `publishGraph` is a single-writer API for the non-audio thread. A publication can be retried if all inactive fixed slots are temporarily held by readers.
