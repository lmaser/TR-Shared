# Simple UI/UX Shared Contract

Scope: FREQ-TR, DISP-TR, ECHO-TR, GRA-TR, STRE-TR. SAT-TR and CAB-TR stay separate until explicitly migrated.

## Current Shared Components

| Family | Shared API | Local status |
|---|---|---|
| LookAndFeel | `TR::SimpleLookAndFeel` | Local `MinimalLNF` removed. |
| Main bar slider / I/O meter | `TR::SimpleBarSlider`, shared helpers | Thin wrappers may remain for processor binding. |
| Filter prompt | `TR::openFilterPromptShared` | Local functions are wrappers only. |
| Sidechain prompt | `TR::openSidechainPromptShared` | Local functions are wrappers only in plugins that support sidechain. |
| Palette / I/O FX popup | `TR::openGraphicsPopupShared` | Local functions are wrappers only. |
| DRY/WET Mix Send prompt | `TR::openMixSendPromptShared` | Local functions are wrappers only. |
| MIDI channel + delay prompt | `TR::openMidiChannelDelayPromptShared` | Local functions are wrappers only. |
| Chaos amount/speed prompt | `TR::openChaosConfigPromptShared` | Local functions are wrappers only. |
| Single integer bar prompt | `TR::openIntegerBarPromptShared` | Local functions are wrappers only where applicable. |
| Info popup shell | `TR::openInfoPopupFromXmlShared` | Local functions are wrappers only. |
| Multi-row percent prompt | `TR::openScrollablePercentPrompt` | Used by ECHO engine and auto-feedback. |
| ECHO grain prompt | `TR::openEchoGrainPromptShared` | Local function is wrapper only. |
| Numeric entry prompt | `TR::openNumericEntryPopupShared` | Local functions provide semantic specs/callbacks only. |
| Main layout metrics | `TR::SimpleHorizontalLayoutMetrics`, `TR::SimpleVerticalLayoutMetrics` | Plugins alias the shared structs; no local metric structs. |
| Main value/toggle placement | `TR::makeSimpleValueArea`, `TR::makeSimpleToggleBarArea` | Plugins call shared geometry helpers for bar value areas and expanded toggle strip. |
| Main toggle/combo legends | `TR::makeSimpleToggleLabelArea`, `TR::chooseSimpleToggleLabel`, `TR::drawSimpleToggleLegend`, `TR::drawSimpleComboLabel` | Plugins call shared text/label helpers; no local font, collision or label-area math. |

## Remaining UI/UX Extraction Debt

Runtime prompt shells, main layout metrics, value hit-zones, toggle legends and combo labels are shared in the simple-plugin scope. Any future local prompt body that owns layout/widgets should be treated as a contract regression.

The remaining deliberate debt is the full main-panel renderer and mouse-routing extraction. Current plugin-local code may still own plugin-specific paint/routing flow while calling shared geometry/text helpers. The next structural phase is a declarative `SimpleMainLayoutSpec` plus shared mouse router so plugin code only declares rows, semantic labels, visibility and callbacks.

## Rules

- New prompts must be built from shared prompt primitives in `TRSharedUI.h`.
- Plugin-local code should only declare parameter IDs, ranges/defaults, labels and callbacks.
- No plugin-local copy of prompt sizing, row geometry, `PromptBar` placement, overlay embedding, button styling or scroll viewport logic should remain unless documented here as a temporary exception.
- No plugin-local copy of simple horizontal/vertical layout metric structs or main value/toggle area geometry should remain.
- No plugin-local copy of toggle/combo label placement, collision checks, value-area dimensions or equivalent hit-zone math should remain.
- The audit script must fail if a `PluginEditor.cpp` is missing, unreadable, or a prompt owns local UI widgets.
- After each extraction: run `audit_simple_ui_contract.py` and compile all five SharedCode projects when the build volume is healthy.
