# WP0 - Baseline report

**Status:** closed
**Date:** 2026-07-22
**Scope:** FREQ-TR, DISP-TR, ECHO-TR, GRA-TR, STRE-TR

## Outputs

- `simple_parameter_manifest.json`: every APVTS parameter constructor, stable ID, type, classification and constructor expression.
- `simple_capability_matrix.json`: source metrics and capabilities needed by the V2 API.
- `SIMPLE_V2_BASELINE.md`: generated human-readable summary.
- `simple_build_baseline.json`: verified Release artifact sizes.
- `Tools/audit_simple_v2_baseline.py`: deterministic manifest + UI 1.4c + DSP aggregate audit.
- `Tools/Build-Verify-SimplePlugin.ps1`: no-deploy SharedCode/ManifestHelper/VST3 verifier.

## Parameter baseline

| Plugin | APVTS total | Musical APVTS | UI legacy | Non-APVTS musical |
|---|---:|---:|---:|---:|
| FREQ-TR | 67 | 58 | 9 | 2 |
| DISP-TR | 60 | 51 | 9 | 2 |
| ECHO-TR | 80 | 71 | 9 | 2 |
| GRA-TR | 52 | 43 | 9 | 2 |
| STRE-TR | 59 | 50 | 9 | 0 |

Capability differences confirmed:

- GRA-TR has no sidechain.
- STRE-TR has no Mod Harm and no detected MIDI channel/delay state.
- ECHO-TR is the only simple with Grain.
- All five have dual HP/LP filter, Mix/Send, Chaos Filter/Delay and limiter surfaces.
- Current editors contain 27-33 local attachments and use a 360×752 minimum.

## Audit result

The aggregate baseline audit passes:

1. Generated files are deterministic and current.
2. Existing Simple UI 1.4c contract passes for all five plugins.
3. Existing realtime/DSP contract passes for all five plugins.

Manifest SHA-256 at closure:

- Parameters: `FF8EDD920D7CAD08452D95BAC03FFE91FF890123E504964D9DFD5BABB7CC08F8`
- Capabilities: `830A8D6483D497BF5F03F0C6DAFA2BBCCE8620FECED97475453FF26693D0D9C1`

## Build result

All five plugins build in Release x64 without deployment:

| Plugin | VST3 bytes |
|---|---:|
| ECHO-TR | 5,618,176 |
| FREQ-TR | 5,592,064 |
| DISP-TR | 5,535,232 |
| GRA-TR | 5,534,208 |
| STRE-TR | 6,697,472 |

The verifier explicitly builds:

1. `<Plugin>_SharedCode.vcxproj`
2. `<Plugin>_VST3ManifestHelper.vcxproj`
3. `<Plugin>_VST3.vcxproj`

It prepares only generated VST3 bundle directories, captures diagnostic logs, applies a per-step timeout, stops descendants on timeout and disables MSBuild node reuse.

## Build issues discovered and contained

- Building only the VST3 wrapper can fail because the shared static library does not exist yet.
- Some generated projects require the VST3 Manifest Helper to be built explicitly.
- Some JUCE pre/post-build commands assume the VST3 bundle directories already exist.
- System PowerShell policy blocks direct local script execution; the documented invocation uses process-local `-ExecutionPolicy Bypass` and does not change machine policy.

These are baseline tooling concerns. No plugin source, DSP, parameter or editor code was modified.

## Gate G0

- [x] Every stable APVTS parameter is represented exactly once.
- [x] Capability differences are recorded for all five simples.
- [x] Existing UI and DSP audits pass.
- [x] Release VST3 builds are reproducible without deploy.
- [x] Plugin repositories remain free of source changes.
- [x] No verification process remains running.

WP1 may now design the compiled `SimpleUIV2` contract and fixtures against this baseline.
