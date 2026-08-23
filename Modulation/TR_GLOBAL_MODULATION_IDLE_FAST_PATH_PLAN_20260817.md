# TR global modulation idle fast-path plan

Date: 2026-08-17

## Objective

Reduce the fixed CPU cost of the shared MACROS infrastructure when no modulation route is
active, without changing audio, parameter smoothing, source semantics, telemetry, preset state,
automation, MIDI behaviour, sidechain behaviour, latency, or UI contracts.

Scope: EQ-TR, CAB-TR, SAT-TR, FREQ-TR, STRE-TR, GRA-TR, ECHO-TR, and DISP-TR. RES-TR is excluded.

This is a performance change only. It must not introduce parameters, alter state schemas, or
require UI work.

## Current architecture

The shared `ParameterModulationBridge::process()` always:

1. reads four macro parameters;
2. reads and converts every destination base value;
3. builds the complete destination output table;
4. calls `Resolver::processBlock()`;
5. reads back every effective destination value.

`Resolver::processBlock()` then iterates every sample, smooths macros, processes requested
sources, executes the route schedule, smooths every destination, fills destination buffers, and
publishes telemetry. Most of this still happens with an empty route graph.

EQ-TR has a custom bridge and additionally calls it every 32 samples. The other plugins call the
shared bridge once per host block.

## Plugin matrix

| Plugin | Bridge | Destinations | Calls | Forced internal analysis with no MACROS route | Family |
|---|---|---:|---|---|---|
| EQ-TR | Custom `EqModulationBridge` | 194 | Every 32 samples | No | A |
| CAB-TR | Shared parameter bridge | 16 | Once per host block | No | B |
| GRA-TR | Shared parameter bridge | 8 | Once per host block | No | B |
| SAT-TR | Shared parameter bridge | 19 | Once per host block | Up to three loader sidechain sources | C |
| FREQ-TR | Shared parameter bridge | 8 | Once per host block | Source 1; control, activity, and conditioned audio | C |
| STRE-TR | Shared parameter bridge | 5 | Once per host block | Source 1; control signal | C |
| ECHO-TR | Shared parameter bridge | 13 | Once per host block | Source 1; control signal | C |
| DISP-TR | Shared parameter bridge | 6 | Once per host block | Source 1; control signal | C |

The table describes forced legacy/internal analysis. A configured MACROS route may activate main,
sidechain, Random Hold, or MIDI sources in every compatible plugin and always requires the full
route path.

## Required execution modes

A binary `hasRoutes` bypass is insufficient. The runtime needs four conservative modes:

### FULL

Used whenever the compiled graph contains an enabled and available route. Preserve the existing
implementation exactly, including disconnected sidechain and unavailable MIDI route semantics.
A configured route must not enter an idle mode merely because its source is temporarily silent or
disconnected.

### DRAINING

Used with no active routes while destination state is returning from a previously modulated value,
or while an unmodulated base parameter changes. Preserve the current per-sample destination
smoothing and output samples exactly. Remove only route evaluation work that is provably empty.

This mode is necessary because all seven shared-bridge plugins currently consume
`effectiveNativeAtSample()` even with no active route. Removing the last route must not create a
jump, and host automation must retain the current smoothing law.

### ANALYSIS_ONLY

Used with no MACROS routes when a plugin forces one or more internal analysis sources. Preserve the
complete requested analysis stream and its conditioned-audio/control/activity views. Destination
processing follows the same stable/draining rules, but no empty route evaluation schedule is run.

This is the required idle mode for SAT, FREQ, STRE, ECHO, and DISP while their native sidechain
consumer is enabled.

### IDLE_STABLE

Used only when there are no configured active routes, no forced analysis sources, destination bases
are unchanged, and destination smoothing state is stable. Maintain graph revision, macro state, and
coherent telemetry, but skip source DSP, route evaluation, and redundant destination-buffer work.

CAB and GRA can normally reach this state directly. The shared plugins in family C reach it only
when their internal sidechain consumer is disabled. EQ uses a specialized scheduling variant because
its audio DSP already bypasses modulation values when `hasActiveRoutes` is false.

## Non-negotiable invariants

- No change to the 32-sample EQ coefficient-control quantum.
- No change to source detectors, Random Hold phase, MIDI event timing, curves, polarity, route
  summing, clamping, or destination smoothing coefficients.
- No allocation, lock, graph compilation, APVTS lookup by identifier, or state copy on the audio
  thread.
- No loss of graph publication when adding or removing the first/last route.
- No stale effective value after base automation or route deletion.
- Telemetry must continue to distinguish unsupported, disconnected, silent, and active sidechain.
- Opening or closing MACROS must not change audio or select a more expensive DSP mode.
- No change to PDC, reported latency, preset schema, parameter IDs, or automation flags.

## Four implementation phases

### Phase 1 - Contract, observability, and baseline

No audio-path optimization yet.

Status (2026-08-17): COMPLETE. The execution-mode oracle, lock-free status publication,
cross-plugin Release benchmark, allocation guard, and deterministic audio hashes are in place.
Evidence: `TR_GLOBAL_MODULATION_IDLE_FAST_PATH_PHASE1_EVIDENCE_20260817.md`.

1. Add aggregate, lock-free runtime metadata for: configured active routes, active source mask,
   forced analysis mask, graph revision, and selected execution mode.
2. Add counters for samples/blocks processed in `FULL`, `DRAINING`, `ANALYSIS_ONLY`, and
   `IDLE_STABLE`. Counters are test/debug observability and must not feed UI behaviour.
3. Add a shared benchmark/probe covering 0, 1, 8, 32, and maximum routes; base automation; first
   route insertion; last route removal; disconnected/silent/active sidechain; Random Hold; MIDI;
   and telemetry.
4. Capture per-plugin Release baselines at 48/96/192 kHz and blocks 64/257/2048, including an
   allocation guard and output hashes/fixtures.

Acceptance: production audio code remains behaviourally unchanged; all existing tests and
pluginval pass; the mode oracle correctly classifies every fixture.

### Phase 2 - EQ-TR specialized idle scheduling

Status (2026-08-17): COMPLETE. EQ preserves its 32-sample route-active path and services an empty
Matrix once per host/native-MIDI segment. Audio equivalence, route transitions, telemetry,
allocation and Release CPU evidence pass. Evidence:
`TR_GLOBAL_MODULATION_IDLE_FAST_PATH_PHASE2_EQ_EVIDENCE_20260817.md`.

1. Expose a realtime-safe `EqModulationBridge::hasActiveRoutes()` query.
2. Keep EQ processing, automation, MIDI segmentation, and coefficient updates at 32 samples.
3. With no routes, service the custom modulation bridge once per host/MIDI segment rather than
   once per 32-sample quantum. A newly published first route returns to the full path before its
   first audio segment.
4. Preserve final macro/base/effective telemetry and clear stale route telemetry after deleting
   the last route.

Acceptance: bit-exact audio against the Phase 1 EQ baseline at all rates/blocks; exact first/last
route transitions; MACROS telemetry probe; pluginval; and a measured improvement for an empty
matrix. The 32-sample EQ control law must remain unchanged whenever a route exists.

### Phase 3 - Shared bridge modes for families B and C

Status (2026-08-17): COMPLETE. The shared resolver now has exact route-free `DRAINING`,
`ANALYSIS_ONLY`, and `IDLE_STABLE` paths. CAB/GRA and SAT/FREQ/STRE/ECHO/DISP compile and pass
their Release smoke matrices with all 126 Phase 1 audio hashes unchanged. Forced analysis views
remain sample-exact and all three paths allocate zero heap memory after warm-up. Evidence:
`TR_GLOBAL_MODULATION_IDLE_FAST_PATH_PHASE3_SHARED_EVIDENCE_20260817.md`.

Implement the optimization in `TRParameterModulationBridge`/`Resolver`, not as seven local forks.

1. Add a route-free destination path that preserves the exact existing per-sample recurrence for
   `DRAINING`, while omitting empty evaluation schedules.
2. Add `ANALYSIS_ONLY`: run only forced internal source DSP plus the required destination
   stable/draining path. Keep conditioned audio and control/activity buffers sample-accurate.
3. Add `IDLE_STABLE`: skip source and destination sample loops only after bases and destination
   state are demonstrably stable. Macro smoothing/telemetry must retain its current end-of-block
   result; use an equivalent closed-form update only if bit-equivalence is proven, otherwise retain
   the small macro loop. `effectiveNativeAtSample()` must return the stable current value explicitly;
   it must never expose stale samples left in the scratch buffer from an earlier block.
4. Integrate family B first (CAB/GRA), then family C (SAT/FREQ/STRE/ECHO/DISP). A forced mask always
   takes precedence over idle.

Acceptance: bit-exact destination buffers and plugin audio for stable idle, parameter automation,
route removal, and reconnection cases. Internal sidechain outputs for family C must be sample-exact,
not merely epsilon-close. No plugin-local semantic branches beyond supplying forced masks already
present in production.

### Phase 4 - Global qualification and release

Status (2026-08-17): COMPLETE. All eight products were rebuilt from fresh
`SharedCode`, their final VST3 candidates passed pluginval strictness 10, the
shared-plugin smoke/PDC/state matrices passed, source and deployed hashes match,
and the binaries are installed in the TR SERIES 1.4 directory. Evidence:
`TR_GLOBAL_MODULATION_IDLE_FAST_PATH_PHASE4_RELEASE_EVIDENCE_20260817.md`.

1. Run every plugin's complete DSP suite, modulation workspace/render probes, state compatibility,
   allocation probes, latency/PDC regression, and pluginval strictness 10.
2. Run a cross-plugin matrix for macro, unipolar/bipolar sidechain, FFT source where supported,
   Random Hold with slew/retrigger/transport, MIDI sources, base automation, first/last route, and
   bus disconnected/silent/active states.
3. Compare Release CPU with Phase 1. Report both empty-matrix savings and full-route retention;
   reject any optimization that regresses the full path materially.
4. Deploy only plugins whose binary hash, pluginval, audio fixtures, telemetry fixtures, and CPU
   evidence are complete. Deployment remains per-plugin, so one failed family-C qualification does
   not block already qualified plugins.

Acceptance: zero functional deltas, no new latency, all old states load identically, and measurable
idle CPU reduction. Document exact deployed hashes and destinations.

## Test oracle details

The comparison oracle must cover complete buffers, not only their last sample. Exact comparison is
required for unchanged arithmetic paths. Epsilon comparison is allowed only for a deliberately
equivalent closed-form smoothing calculation and must additionally prove identical endpoint,
monotonicity, settling time, and absence of discontinuities.

Special transition fixtures:

- empty state from `prepare()`;
- automate a destination with no routes;
- add the first route at a host-block boundary;
- remove the last route while modulation is away from base;
- disconnect/reconnect sidechain without editing the route;
- enable/disable native sidechain consumers in family C;
- change sample rate and block size after state restore;
- stop/start/seek transport with Random Hold configured;
- open MACROS and poll telemetry without modifying state.

## Risk and rollback

Highest risk is incorrectly treating route-free processing as stateless. The current bridge owns
macro and destination smoothing state, so bypassing it can create jumps or stale values. The second
risk is suppressing forced analysis consumed directly by family-C DSP.

Each phase must be independently revertible. Phase 2 is isolated to EQ. Phase 3 is guarded by the
shared execution-mode decision and can retain the old full path as the reference implementation
during qualification. No state migration or UI dependency is introduced, so rollback does not
affect sessions or presets.

## Start decision

Proceed with Phase 1 first. Do not implement the EQ or shared fast path until baseline fixtures and
the execution-mode oracle pass. This is the minimum evidence needed to guarantee that the later CPU
work does not alter functionality.
