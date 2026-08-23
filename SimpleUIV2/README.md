# TR Simple UI V2

This directory contains the baseline and compiled contract introduced by WP0 and WP1 of the TR UI V2 execution plan.

## Family geometry gate

`Runtime/SurfaceGrid.h` defines the pure shared frames and deterministic cell
allocation used by Simple, Loader and Matrix surfaces. It does not depend on a
product layout or JUCE rendering.

`Runtime/SurfaceGeometrySnapshot.h` can attach executable rules to measured
component bounds. `Tools/tr_ui_geometry_audit.py` validates those rules, while
`Tools/audit_geometry_tree.py` audits an evidence directory and reports both
passes and declared-rule coverage. During migration, use
`--require-declared-rules`; a legacy snapshot passing profile checks is not
equivalent to complete rule coverage.

Bounds cannot prove the raster shape of focus. Focus keylines and non-moving
text editing therefore also require the render/journey probes in
`Modulation/Tests/TRModulationJourneyAssertions.h`.

WP0 is closed. See [`Baseline/WP0_REPORT.md`](Baseline/WP0_REPORT.md) for the verified parameter, capability, audit and build results.

## Baseline commands

Generate deterministic parameter and capability manifests:

```powershell
python TR-Shared/SimpleUIV2/Tools/generate_simple_parameter_manifest.py
```

Verify committed manifests and the existing Simple UI/DSP contracts:

```powershell
python TR-Shared/SimpleUIV2/Tools/audit_simple_v2_baseline.py
```

For a partial workspace, select one or more products. Unselected baseline entries
are preserved byte-for-byte at the JSON entry level:

```powershell
python TR-Shared/SimpleUIV2/Tools/generate_simple_parameter_manifest.py --plugin DISP-TR --plugin GRA-TR
python TR-Shared/SimpleUIV2/Tools/audit_simple_v2_baseline.py --plugin DISP-TR --plugin GRA-TR
```

Build a plugin without deploying it:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File TR-Shared/SimpleUIV2/Tools/Build-Verify-SimplePlugin.ps1 -Plugin ECHO-TR -Configuration Release
```

The build verifier compiles SharedCode before the VST3 wrapper, writes diagnostic logs under the plugin build tree and terminates the complete process tree on timeout.

## WP1 contract and probe

`TRSimpleUIV2.h/.cpp` define the product-neutral descriptor, validation, conditions, binding lifetime, state domains, preset filtering, accessible tokens and logical layout. Synthetic fixtures cover one to four macros, sidechain variants, independent HP/LP, mode substitution, inspector growth and contextual actions with a visible route.

```powershell
python TR-Shared/SimpleUIV2/Tools/audit_simple_ui_v2_contract.py
powershell -NoProfile -ExecutionPolicy Bypass -File TR-Shared/SimpleUIV2/Tools/Build-Verify-SimpleUIV2.ps1 -Configuration Release
```

See [`WP1_REPORT.md`](WP1_REPORT.md). The descriptor and validation layer remains JUCE-independent.

## JUCE visual runtime

The WP3 shell is split by responsibility:

- `Style/SimpleTokens.h`: canonical 448 x 560 geometry, accessible type scale, targets and palette.
- `Style/SimpleV2LookAndFeel.*`: shared drawing, Arial display text, Consolas technical text and tooltip rendering.
- `Components/SimpleDescriptorControl.*`: descriptor-driven macro, product-neutral
  contextual rotary, compact row and footer control with APVTS attachments.
- INSERT/SEND uses one contextual global macro: `MIX` binds `mix` in INSERT and
  `WET` binds `wet_level` in SEND. Their independent values and automation IDs
  are preserved; SEND-only `DRY` remains in I/O and WET is not duplicated there.
- `Components/SimpleDetailPanel.*`: the single depth-one inspector/prompt surface with conditional groups and scrolling.
- `Runtime/SimpleEditorHost.*`: product-neutral header, task navigation and component composition.
- `Runtime/SimpleJuceBackend.h`: the narrow interface implemented by each plugin adapter.

Plugins declare their controls and provide a backend adapter. They do not copy layout constants, drawing code or component behavior.

Pages that exceed six direct controls collapse to one representative per semantic group. The representative gains a visible detail route; more than six groups use a final `MORE +` route. The same callback serves the visible `+` and right-click accelerator. Input/output meters, dual HP/LP state and non-APVTS musical state are component capabilities rather than product branches.

## Presets and appearance

WP5 adds compiled shared ownership for the remaining shell workflows:

- `Preset/TRPresetManager.*`: immutable compiled Default, exact musical whitelist, dirty comparison, transactional load, atomic writes, user library, navigation and Save/Rename/Delete/Import/Export.
- `Runtime/SimpleGlobalSettings.*`: series-wide LIGHT or DARK appearance selection in JUCE user settings.
- `Components/SimplePresetBrowser.*`: one-depth searchable library with an honest empty-user state.
- `Components/SimpleSettingsPanel.*`: suite-wide LIGHT and DARK selection, the single `by NMSTR` ownership mark, and confirmed GitHub/report and Ko-fi support actions. There is no per-instance appearance scope, and the shell header does not duplicate maker identity. Motion is FULL unless system reduced-motion applies.
- `Components/SimpleVisualSignature.*`: descriptor-driven signature models with a
  shared 72-pixel frame; products select semantic models and may expose bounded
  effective telemetry without product-ID branches in shared drawing code.
- `Contract/PRODUCT_VISUAL_SIGNATURES.md`: shared geometry, per-product identity,
  motion, reduced-motion and model acceptance rules.
- `Contract/SEMANTIC_PALETTE_ACCEPTANCE.md`: complete LIGHT and DARK
  tables, semantic colour ownership and the ECHO-first rollout gate.
- `Contract/SIGNATURE_EDGE_METERS_ACCEPTANCE.md`: persistent real IN/OUT activity,
  peak/clip behaviour and non-editable edge interaction shared by both families.

Preset payloads contain only the descriptor whitelist plus validated non-APVTS musical state. Task, open panel and every global preference are excluded.
# Release geometry gates

Run the full runtime geometry matrix without deployment:

```powershell
python TR-Shared/SimpleUIV2/Tools/run_global_geometry_matrix.py --build
```

The production UIV2 release entry point builds into staging, runs the geometry
matrix and atlas, validates every product with pluginval level 8, then promotes
only accepted bundles:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Release-Deploy-TR-UIV2.ps1
```
