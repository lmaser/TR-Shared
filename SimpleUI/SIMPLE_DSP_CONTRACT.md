# TR Simple Plugins DSP Contract

Scope: `FREQ-TR`, `DISP-TR`, `ECHO-TR`, `GRA-TR`, `STRE-TR`.

Goal: reduce duplicated DSP infrastructure without flattening the creative core of each plugin. Each plugin should keep its black-box DSP engine, but shared routing, gain, filter, chaos, sidechain helper code, meters and utility smoothing should move to a common layer when behavior is intentionally identical.

## Principle

Do not extract by copying one plugin processBlock into the others.

The correct abstraction is a shared chain shell with explicit insertion points:

1. Input stage: input gain, input meter tap, input routing.
2. Pre-core utilities: optional filter/tilt and chaos when configured before the black box.
3. Plugin core: the unique DSP algorithm.
4. In-core hooks: plugin-specific places where chaos or modulation must happen inside the algorithm.
5. Post-core utilities: optional filter/tilt, chaos delay/filter, output routing, output gain, limit, output meter.

If a block has different musical meaning in different plugins, the shared code must expose a policy, not force one global order.

## I/O Contract

This contract is shared by all simple plugins. It is intentionally explicit because `IN/OUT`
were historically implemented with small per-plugin differences.

| Control | Meaning | Meter Tap |
| --- | --- | --- |
| `IN` | FX input / drive gain. It is applied to the signal that enters the plugin core or wet engine. It must not silently become a dry-path global gain in only one plugin. | `Meter IN` reports the signal after `IN` and after `MODE IN`, before the creative core. |
| `OUT` | Final audible output gain. It is applied after wet processing, dry/wet mix, sum-bus routing and final safety stages unless a plugin explicitly documents a legacy wet-output exception. | `Meter OUT` reports the final audible output after `OUT`. |
| `MIX INSERT` | Crossfade between dry reference and wet engine output. `IN` changes the wet engine drive; dry remains the dry reference. | Same output meter contract. |
| `MIX SEND` | Independent dry/wet levels. `IN` changes the wet engine drive; dry level is controlled by send dry level. | Same output meter contract. |

If a plugin cannot follow this exactly because its core needs a special delay-line insertion point,
that difference must be represented as a placement policy and documented here. It must not be hidden
inside local ad-hoc mix code.

## Common DSP Feature Matrix

| Feature | FREQ | DISP | ECHO | GRA | STRE | Extraction Recommendation |
| --- | --- | --- | --- | --- | --- | --- |
| Input gain range and skew | Yes | Yes | Yes | Yes | Yes | Extract shared gain range, dB conversion, smoothing helper. |
| Output gain range and skew | Yes | Yes | Yes | Yes | Yes | Extract shared gain range, dB conversion, smoothing helper. |
| Mode In routing | Yes | Yes | Yes | Yes | Yes | Extract shared M/S/L/R routing helper. |
| Mode Out routing | Yes | Yes | Yes | Yes | Yes | Extract shared M/S/L/R routing helper. |
| Sum Bus routing | Yes | Yes | Yes | Yes | Yes | Extract shared dry/wet bus helper. |
| Mix/send behavior | Yes | Yes | Yes | Yes | Yes | Extract only after documenting exact SEND/INSERT semantics. |
| Wet HP/LP filter | Yes | Yes | Yes | Yes | Yes | Extract shared biquad coefficient/state helper and policy-driven placement. |
| Filter PRE/POST position | Yes | Yes | Yes | Yes | Yes | Extract enum/policy; do not hardcode one order. |
| Chaos Filter | Yes | Yes | Yes | Yes | Yes | Extract modulation generator and coefficient modulation, keep insertion policy per plugin. |
| Chaos Delay | Yes | Yes | Yes | Yes | Yes | Extract delay line/modulator where semantics match, keep placement policy per plugin. |
| Sidechain detector | Yes | Yes | Yes | No | No | Extract shared detector only for sidechain-capable plugins. |
| I/O meters | Yes | Yes | Yes | Yes | Yes | Extract atomic peak hold/timeout helper and UI meter bridge. |
| Limiter/safe output | Partial | No/limited | No/limited | Yes | Yes | Audit before extraction; behavior is not yet identical. |
| MOD harmonic mode | Yes | Yes | Yes | Yes | No | Extract control mapping helper, not audio core. |

## Observed Chain Placement

This is the current audit snapshot. It must be updated when behavior changes.

| Plugin | Filter Placement | ChaosD Placement | Notes |
| --- | --- | --- | --- |
| FREQ | Filter can run PRE or POST around the frequency core | Applied near wet output | Candidate for shared pre/post utility shell. |
| DISP | Filter can run PRE or POST, with source-path-specific sections | Applied in several source paths | Needs in-core hook policy, not simple post utility. |
| ECHO | Filter can run PRE or POST inside multiple delay/style branches | Applied inside multiple engine branches | Needs in-core hook policy because delay taps/replicate/grain paths alter semantics. |
| GRA | Filter can run before grain capture or after grain output | Applied after post filter | Good candidate for shared shell plus grain core callback. |
| STRE | Filter can run before stretch capture or after stretch output | Applied after post filter | Good candidate for shared shell plus stretch core callback. |

## Proposed Shared DSP Modules

| Module | Responsibility | Safe Phase |
| --- | --- | --- |
| `TR-Shared/SimpleDSP/TRSimpleDSP.h::SimpleGain` | dB range, `-INF`, smoothing, linear gain conversion | Phase 1 |
| `TR-Shared/SimpleDSP/TRSimpleDSP.h::SimpleRouting` | mode-in/mode-out encode/decode, M/S/L/R transforms, sum bus | Phase 1 |
| `TR-Shared/SimpleDSP/TRSimpleDSP.h::SimpleMeters` | peak capture and atomic publish | Phase 1 |
| `SimpleWetFilter` | HP/LP coeffs, slope sections, state reset, process stereo sample | Phase 2 |
| `SimpleChaosMod` | chaos speed/amount smoothing, random modulation source | Phase 2 |
| `SimpleChaosDelay` | shared modulated delay line where placement is post-core | Phase 3 |
| `SimpleSidechainDetector` | DC block, gain, HP/LP, peak/RMS, smoothing | Phase 3 |
| `SimpleChainShell` | declarative ordering with pre/in-core/post insertion points | Phase 4 |

## Placement Policy

Each plugin must declare:

```text
filterPlacement: preCore | postCore | userSwitch
chaosFilterPlacement: preCore | postCore | followsFilter | inCore
chaosDelayPlacement: preCore | postCore | inCore
meterInputTap: postInputGainPreCore
meterOutputTap: finalOutputPostGain
inputSemantics: fxDrive
outputSemantics: finalAudibleOutput
```

Current likely defaults:

| Plugin | filterPlacement | chaosFilterPlacement | chaosDelayPlacement |
| --- | --- | --- | --- |
| FREQ | userSwitch | followsFilter | postCore |
| DISP | userSwitch | followsFilter/inCore | inCore |
| ECHO | userSwitch | followsFilter/inCore | inCore |
| GRA | userSwitch | followsFilter | postCore |
| STRE | userSwitch | followsFilter | postCore |

## Acceptance Rules

- Phase 1 must be behavior-preserving: null tests should be effectively identical apart from floating-point noise.
- No plugin should lose its current routing, filter, chaos or meter behavior during extraction.
- If a block is shared but has plugin-specific placement, placement must be declared explicitly.
- `processBlock` should become shorter, but the plugin core must stay readable and local.
- UI and DSP shared modules must stay independent: UI may display meters, but DSP owns meter values.

## Next Safe Extraction Order

1. UI: extract shared LookAndFeel.
2. UI: extract shared BarSlider/I/O meter painting.
3. DSP: extract `SimpleGain`, `SimpleRouting`, and `SimpleMeters`.
4. DSP: extract wet HP/LP filter coefficient/state helper without changing placement.
5. DSP: extract chaos modulation generator, but keep per-plugin placement.
6. DSP: extract sidechain detector for FREQ/DISP/ECHO.
7. Only then consider a declarative `SimpleChainShell`.

