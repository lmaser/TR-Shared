# TR global modulation idle fast-path - Phase 1 evidence

Date: 2026-08-17

## Result

Phase 1 is complete and Phase 2 may begin.

This phase adds observability and deterministic qualification infrastructure only. It does not
bypass any DSP loop, change source or destination arithmetic, alter parameter/state contracts,
change PDC, or deploy a VST3. The measured values below are the pre-optimization baseline.

## Runtime contract implemented

The shared runtime now publishes a coherent, lock-free `RuntimeStatusSnapshot` containing graph
revision, configured route count, configured/effective/forced source masks, selected execution
mode, and cumulative block/sample counters.

The conservative mode oracle is:

- `FULL`: a configured active route exists, including a route whose sidechain is disconnected or
  silent, or the compiled graph still requests a source.
- `ANALYSIS_ONLY`: no route is configured and a plugin forces an internal analysis source.
- `DRAINING`: no route/forced analysis is active, but macro or destination smoothing state would
  advance under the existing recurrence.
- `IDLE_STABLE`: no route, no forced analysis, and no route-free state would advance.

The oracle is informational in Phase 1. `Resolver::processBlock()` still executes the existing
audio path in every mode.

## Code surface

- `TR-Shared/Modulation/Runtime/TRModulationRuntime.h`
- `TR-Shared/Modulation/Runtime/TRModulationRuntime.cpp`
- `TR-Shared/Modulation/Integration/TRParameterModulationBridge.h`
- `TR-Shared/Testing/TRPluginCpuBenchmark.h`
- `EQ-TR/Source/Modulation/EqModulationBridge.h`
- `EQ-TR/Tests/ModulationRuntimeTests.cpp`
- CAB, SAT, FREQ, STRE, GRA, ECHO, and DISP modulation smoke probes

The benchmark creates a fresh processor for every sample-rate/block-size point, restores the same
state and buses layout, runs about two seconds of audio, guards the warmed audio path against heap
allocation, and hashes the complete rendered output with FNV-1a. ECHO additionally receives a
test-only deterministic seed after each `prepareToPlay()`.

## Shared oracle coverage

The EQ/shared Release test covers fresh route-free state, convergence to stable idle, base
automation, first route insertion, last route removal, configured but disconnected sidechain,
forced analysis, disconnected/silent/active sidechain telemetry, Random Hold, MIDI, graph
publication, counters, and warmed allocation behaviour.

Result: `TR Modulation MX2 runtime checks passed` and `EQ-TR DSP checks passed`.

## Cross-plugin baseline

Matrix: 48/96/192 kHz x blocks 64/257/2048, for IDLE and FULL states in all seven plugins.

Two complete sequential runs passed all seven smoke probes. All 14 state entries and all 126
render hashes were identical between runs:

`HASH_STABILITY_PASS entries=14 points=126`

Representative realtime CPU percentages at block 64:

| State | 48 kHz | 192 kHz |
|---|---:|---:|
| CAB IDLE / FULL | 0.441 / 1.276 | 1.868 / 4.990 |
| SAT IDLE / FULL | 3.191 / 4.030 | 13.068 / 16.297 |
| FREQ IDLE / FULL | 1.381 / 2.543 | 5.545 / 10.386 |
| STRE IDLE / FULL | 1.033 / 2.043 | 4.184 / 8.367 |
| GRA IDLE / FULL | 0.441 / 0.858 | 1.873 / 3.477 |
| ECHO BANDS IDLE / FULL | 2.195 / 3.058 | 8.645 / 12.867 |
| DISP IDLE / FULL | 1.173 / 1.398 | 4.740 / 5.867 |

Raw evidence:

- `phase1-plugin-cpu-baseline.txt`
- `phase1-plugin-cpu-baseline-repeat.txt`

CPU percentages are diagnostic baselines, not pass/fail thresholds. Hash identity and functional
probe results are the behavioural gates.

## Build and release boundary

Production Shared Code libraries and every smoke probe were rebuilt in Release so the probes link
the instrumented runtime. The only observed build warnings were pre-existing JUCE Ogg/Vorbis
warnings and existing NAM conversion warnings in SAT.

No VST3 target was built or copied to the system plugin directory. Consequently pluginval against
an installed binary would test the previous deployment, not this Phase 1 candidate. Pluginval,
latency/PDC regression, deployed binary hashes, and installation are intentionally deferred to
Phase 4 after the fast path exists; this is not an unresolved Phase 1 audio-contract issue.

## Phase 2 gate

Phase 2 may specialize EQ's empty-matrix scheduling. It must compare against these hashes and retain
the full 32-sample control law whenever a route exists. Any audio-hash delta, missed first/last route
transition, stale telemetry, allocation, or PDC change rejects the optimization.
