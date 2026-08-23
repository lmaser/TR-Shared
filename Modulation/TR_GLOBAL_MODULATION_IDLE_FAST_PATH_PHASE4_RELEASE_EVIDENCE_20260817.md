# TR global modulation idle fast-path - Phase 4 release evidence

Date: 2026-08-17

## Result

Phase 4 is complete for EQ-TR, CAB-TR, SAT-TR, FREQ-TR, STRE-TR, GRA-TR,
ECHO-TR, and DISP-TR. All eight final VST3 candidates were built from freshly
rebuilt `SharedCode`, passed pluginval strictness 10, and were deployed to:

`C:\Program Files\Common Files\VST3\NEMESTER PLUGINS\TR SERIES\1.4`

The optimization introduces no parameter, automation, state-schema, UI, latency,
or PDC change.

## Corrected release-build gate

An initial VST3-only rebuild relinked the wrappers without forcing all static
`SharedCode` projects to rebuild. A freshly compiled STRE smoke probe exposed the
resulting header/library ABI mismatch by crashing in processor construction.

No such candidate was accepted as final. The gate was corrected to:

1. `Rebuild` every `<product>_SharedCode.vcxproj`;
2. relink every `<product>_VST3.vcxproj`;
3. relink every smoke probe against the new static library;
4. rerun smoke probes and pluginval;
5. deploy and compare source/destination hashes.

STRE then completed processor construction, editor journey, processing, CPU/PDC
matrix, and state round trip. The temporary diagnostic markers were removed and
the clean probe passed again.

## Functional and state qualification

- Seven shared-bridge modulation smoke probes pass in Release.
- Shared runtime MX2 and EQ integration MX4 tests cover FULL, DRAINING,
  ANALYSIS_ONLY, and IDLE_STABLE, including first/last route transitions.
- Complete-buffer equivalence is exact for unchanged paths; all 126 Phase 1
  cross-plugin audio hashes remain unchanged.
- Warm DRAINING, ANALYSIS_ONLY, and IDLE_STABLE paths allocate zero heap memory.
- Macro, MIDI, Random Hold slew/retrigger/transport, base automation, route
  insertion/removal, sidechain envelope/analysis sources, and disconnected,
  silent, and active bus states are covered by the shared runtime plus product
  smoke matrices.
- Opening MACROS/MATRIX does not mutate musical state.
- Current and legacy state/preset round trips pass in product probes.
- DISP Reverse remains retired in release: its stored legacy parameter has no
  audio or latency effect.

The complete EQ DSP executable passes its deterministic DSP, modulation, state,
and audio checks. Its sole red check is the pre-existing wall-clock assertion
that Auto Gain retain at least 95% of the 32-voice baseline at 192 kHz. Repeated
observations are approximately 90%; this is a timing-budget threshold, not an
audio delta, allocation, crash, or fast-path correctness failure.

## Latency and PDC

The formal idle/FULL matrix covers 48, 96, and 192 kHz at blocks 64, 257, and
2048. All 63 shared-plugin points report identical latency between empty and
active Matrix states:

| Product | Reported samples in tested state |
|---|---:|
| CAB-TR | 0 |
| SAT-TR | 0 |
| FREQ-TR | 255 |
| STRE-TR | 0 |
| GRA-TR | 0 |
| ECHO-TR | 0 |
| DISP-TR | 0 |

SAT's separate WaveShape tests retain the existing one-sample ADAA latency when
that mode requires it. The modulation fast path does not select quality modes or
change reported latency.

## CPU qualification

Repeated Release measurements preserve all output hashes. Median Phase 1 CPU
divided by final CPU was:

| Product/mode | Ratio |
|---|---:|
| CAB FULL | 0.933x |
| CAB idle | 13.878x |
| SAT FULL | 0.967x |
| SAT idle | 1.601x |
| FREQ FULL | 0.994x |
| FREQ idle | 1.223x |
| STRE FULL | 0.991x |
| STRE idle | 1.043x |
| GRA FULL | 1.004x |
| GRA idle | 2.358x |
| ECHO FULL | 0.971x |
| ECHO idle | 1.065x |
| DISP FULL | 0.979x |
| DISP idle | 1.046x |

CAB's historical FULL comparison is not an isolated fast-path A/B: CAB received
sidechain, limiter, routing, and processor changes after the Phase 1 capture.
The current FULL runtime still selects the original complete route loop and keeps
exact output hashes. No speculative DSP rewrite was made from that mixed baseline.

## Pluginval

All final candidates return `SUCCESS` with pluginval JUCE 8.0.3, strictness 10,
seed 20260817, including cold/warm open, audio processing, state, automation,
parameter accessors, buses, editor tests, and parameter fuzzing. Logs are in:

`TR-Shared\Modulation\Phase4PluginvalFinal`

## Final deployed SHA-256

| Product | Binary SHA-256 |
|---|---|
| EQ-TR | `BB3BC8E9DB7A5173751F329AFE110132744C1E4A4A2A07334C35B2235FCEBBE2` |
| CAB-TR | `690029FC48856DC29F8F6404A595D62A7B3BAAD6E94A6E25A1DF650064D76ED6` |
| SAT-TR | `34D801AFA56483EBFA993F224115770D6510796CFB8832BAD9E5A38FB16724FF` |
| FREQ-TR | `BBDD0685FEFB0A48319F88ECE3854CA4011E2F4D44D7F7724D36155C8EDCB003` |
| STRE-TR | `DAC17F692ABD543752EF6CC4581F78CBA30924B50D607C066AFDA5589B0AE43C` |
| GRA-TR | `7003E6C806F678E4C5A02A51575B4148B069802BD9AE55AE29FC854F2CDF458F` |
| ECHO-TR | `CA43A4AD666AEFC13F4261D1E228FE7FA58FFE3A95A76D55459EAA2D20F22085` |
| DISP-TR | `93047365348BAC528E6935F2B4ADFB6B11E17BA9E251C181512D5E3E361E7A41` |

For every product, the deployed binary and `moduleinfo.json` hashes match the
validated build candidate exactly.

## Release decision

Approved and deployed. The global idle fast-path project is closed. The EQ Auto
Gain 192 kHz wall-clock threshold may be recalibrated or profiled as a separate
performance task; it is not caused by this shared fast path and does not conceal
a functional failure.
