# TR global modulation idle fast-path - Phase 3 shared evidence

Date: 2026-08-17

## Result

Phase 3 is complete for CAB-TR, SAT-TR, FREQ-TR, STRE-TR, GRA-TR, ECHO-TR, and DISP-TR.
The implementation is shared by `TRParameterModulationBridge` and `Resolver`; no plugin-local
fast-path fork, parameter, state migration, UI change, latency, or PDC change was introduced.
No VST3 was built, installed, or deployed.

## Implementation

- `FULL` retains the existing route evaluation loop.
- `DRAINING` preserves the original per-sample macro and destination recurrences while omitting
  route evaluations that are provably absent.
- `ANALYSIS_ONLY` preserves forced source DSP plus conditioned-audio, control, and activity views,
  while using the exact route-free destination recurrence.
- `IDLE_STABLE` skips runtime source, macro, route, and destination sample loops only after the
  route-free state oracle proves that no state would advance.
- The bridge keeps `effectiveNativeAtSample()` compatible by filling stable destination scratch
  buffers with `FloatVectorOperations::fill`. This prevents stale reads while leaving the active
  sample-read path unchanged.
- A test-only `forceLegacyRouteFreePath` block flag keeps the original loop available as the
  same-binary comparison oracle. Production callers leave it false.

## Exact runtime oracle

The Release MX2 runtime test compares optimized and legacy resolvers with identical initial state:

- `DRAINING`: complete destination buffers and final telemetry are bit-exact.
- `ANALYSIS_ONLY`: destination buffers, control signal, and every conditioned-audio channel are
  bit-exact.
- `IDLE_STABLE`: the runtime leaves destination scratch untouched and retains the exact published
  effective destination; the shared bridge then materialises the stable value safely.
- `FULL`: existing route math, schedules, source processing, and destination smoothing remain on
  the original loop.
- Warmed `DRAINING`, `ANALYSIS_ONLY`, and `IDLE_STABLE` each report zero realtime heap allocations.

`TR Modulation MX2 runtime checks passed` and `EQ-TR Modulation MX4 integration checks passed`.
The complete EQ executable still has a separate wall-clock Auto Gain retention threshold that may
fluctuate below 95%; all deterministic EQ and modulation checks pass. This benchmark is unrelated
to the shared Phase 3 bridge.

## Cross-plugin audio and source qualification

Every shared plugin's production `SharedCode` Release library and modulation smoke probe was rebuilt
after the final common-source change. The probes cover 48/96/192 kHz and blocks 64/257/2048 for
empty and active Matrix states.

Automated comparison against `phase1-plugin-cpu-baseline-repeat.txt`:

`HASH_EQUIVALENCE checks=126 mismatches=0`

The smoke probes also retain their existing checks for MIDI-to-Macro routing, destination delivery,
sidechain source availability/activity, Matrix opening without state mutation, and preset/state
round trips. Family C additionally exercises the forced internal analysis consumed by its DSP:

- SAT: loader sidechain analysis profiles.
- FREQ: conditioned stereo audio and control signal.
- STRE, ECHO, and DISP: control signal and native sidechain consumer state.

## CPU evidence

Median Phase 1 CPU divided by final Phase 3 CPU across each nine-point matrix:

| Plugin/mode | Ratio | Interpretation |
|---|---:|---|
| CAB idle | 13.88x | Large saving; no forced native analysis |
| GRA idle | 2.29x | Clear saving; no forced native analysis |
| SAT idle | 1.64x | Saving while preserving loader analysis |
| FREQ idle | 1.23x | Saving while preserving conditioned audio/control |
| STRE idle | 1.02x | Analysis DSP dominates; small positive saving |
| ECHO Bands idle | 1.07x | Analysis/delay DSP dominates; positive saving |
| DISP idle | 1.03x | Analysis/disperser DSP dominates; small positive saving |

Observed `FULL` median retention ratios (Phase 1 CPU / Phase 3 CPU) were CAB 0.93x, SAT 0.96x,
FREQ 1.03x, STRE 0.97x, GRA 0.99x, ECHO 0.97x, and DISP 0.98x. Output is bit-exact and the active
sample-read path is unchanged; these wall-clock differences are small in absolute plugin CPU but
the CAB/SAT points must be remeasured with repeated profiler runs in Phase 4 before release.

## Phase 4 gate

Phase 4 may proceed. Remaining work is global qualification rather than Phase 3 implementation:
complete plugin suites, cross-source transition matrices, state/latency/pluginval checks, repeated
CPU profiling, candidate VST3 builds, and deployment only after each plugin passes its release gate.
