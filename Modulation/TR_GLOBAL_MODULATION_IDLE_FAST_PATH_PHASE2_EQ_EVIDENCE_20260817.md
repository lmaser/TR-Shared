# TR global modulation idle fast-path - Phase 2 EQ evidence

Date: 2026-08-17

## Result

Phase 2 is complete. EQ-TR now calls the modulation resolver once per host/native-MIDI segment when
the Matrix has no enabled, available route. With a route present, the existing 32-sample resolver
and EQ coefficient-control quantum remains unchanged.

No parameter, state, automation, MIDI, sidechain, UI, PDC, latency, or preset contract changed.
No VST3 was built, installed, or deployed.

## Scheduling and publication

- `EqModulationBridge::hasActiveRoutes()` exposes the compiled graph's configured active-route
  aggregate through an acquire/release atomic.
- Disabled or unavailable routes do not force the expensive path.
- Empty Matrix: one resolver call per host/native-MIDI segment; EQ audio still runs in 32-sample
  slices.
- Active Matrix: the previous resolver call per 32-sample slice is retained.
- Route-free base smoothing is advanced in the same 32-sample substeps, preserving the state used
  by the first subsequently inserted route.
- A short publication guard prevents a graph from becoming active during the single route-free
  resolver call. Publication may continue immediately afterwards, while an atomic segment flag
  keeps the current audio segment unmodulated. The new route begins at the next segment.
- Last-route removal publishes the empty graph and clears route telemetry on the next route-free
  service.

## Realtime allocation correction

The new full-processor allocation guard initially exposed a pre-existing source: every structural
snapshot field converted `juce::StringRef` to `juce::String` on the audio thread. There are 66
fields per snapshot read. Replacing those conversions with direct `StringRef` comparisons retains
the same field matching and values while eliminating the allocations.

Final warmed block result:

`EQ_PHASE2_ALLOCATIONS optimized=0 legacy=0`

## Behavioural evidence

The dedicated Release fixture uses a 257-sample host block and verifies:

- empty Matrix: 1 resolver call;
- one active route: 9 resolver calls (`ceil(257 / 32)`);
- last-route removal: 1 resolver call and zero configured active routes;
- disabled route: 1 resolver call;
- native MIDI event at sample 100: 2 route-free services, one for each segment;
- optimized and legacy scheduling from idle through first-route insertion;
- warmed heap allocation for both schedules.

Audio comparison against the test-only legacy scheduler is exact:

`EQ_PHASE2_SCHEDULING idle_max_error=0 first_route_max_error=0`

The legacy switch exists only under `EQTR_REAL_UI_TEST`; it is absent from production builds.

## CPU evidence

Release benchmark: full EQ processor with 32 active filter voices, 48/96/192 kHz and host blocks
64/256/2048. Each point compares optimized and legacy scheduling in the same executable.

Final matrix improvement range: **1.053x to 1.169x**.

At 192 kHz / 2048 samples:

- optimized empty Matrix: 3.267x realtime;
- legacy empty Matrix: 2.833x realtime;
- improvement: 1.153x.

The independent 192 kHz / 2048 fixture measured 3.311x versus 2.870x, also 1.154x. Active-route
and maximum-route matrices remain comfortably realtime; the final maximum-route 192 kHz / 2048
point measured 2.592x.

Raw evidence:

- `EQ-TR/Tests/Builds/phase2-eq-closeout-final.csv`
- `EQ-TR/Tests/Builds/phase2-eq-closeout.csv`
- `EQ-TR/Tests/Builds/phase2-eq-closeout-repeat.csv`
- `EQ-TR/Tests/Builds/phase2-suite-final-repeat.stdout.txt`

## Qualification

- `TR Modulation MX2 runtime checks passed`.
- `EQ-TR Modulation MX4 integration checks passed`.
- `Host block-size equivalence max/RMS: 0 / 0`.
- `EQ-TR DSP checks passed`.
- Production `EQ-TR_SharedCode.vcxproj` Release build passed without the test-only legacy switch.

One complete-suite run observed the existing wall-clock Auto Gain retention benchmark at 94.10%
against its 95% threshold. The immediately repeated clean run passed at 95.79%; earlier runs in this
phase measured 95.44% and 104.25%. All deterministic audio checks passed in every run. This is
recorded as benchmark timing variance, not a functional failure caused by the scheduling change.

Pluginval and installed-binary qualification remain Phase 4 work because this phase deliberately
did not produce or deploy a VST3 candidate.

## Phase 3 gate

Phase 3 may proceed with the shared bridge families B and C. EQ's specialized implementation is now
the reference for conservative first/last-route handling, exact route-free smoothing, allocation
guards, and same-binary optimized-versus-legacy CPU measurement.
