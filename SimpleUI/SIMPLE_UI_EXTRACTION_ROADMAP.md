# Simple UI Extraction Roadmap

## Objetivo

Los plugins simples (`FREQ-TR`, `DISP-TR`, `ECHO-TR`, `GRA-TR`, `STRE-TR`) deben dejar de ser monolitos UI/DSP. Cada plugin debe declarar una API minima:

- Parametros visibles y orden de filas.
- Labels semanticas largas/cortas.
- Callbacks semanticos: prompt, toggle, menu, tooltip.
- Estado DSP y binding APVTS.

Todo lo visual debe vivir en `TR-Shared/SimpleUI`: layout, render, hit-testing, prompts, tooltips, barras, toggles, combos, meters y comportamiento modal.

## Estado actual

Ya esta compartido:

- `MinimalLNF` externo.
- Prompt shell y prompts principales compartidos.
- Bar sliders base.
- I/O meters y paletas.
- Sidechain prompt compartido en plugins que lo usan.
- Toggle/combo label helpers.
- Value areas y metricas base.
- Auditoria contra helpers locales y `drawText` local.

No esta cerrado todavia:

- `paint()` principal sigue en cada plugin.
- Hay `setFont`, `setColour`, `drawLine`, `fillRect`, `drawRect` locales.
- El mouse routing sigue parcialmente local.
- La lista de filas existe como logica local, no como `SimpleMainPanelSpec` completo.
- El renderer principal no esta totalmente declarativo.

## Fase 1 - SimpleMainPanelSpec

Crear `TR::SimpleMainPanelSpec` y `TR::SimpleMainPanelRenderer`.

El plugin declara datos:

- `rowId`
- tipo: `slider`, `filter`, `dualMix`, `comboStrip`, `toggleRow`, `displayOnly`
- slider asociado
- label larga/corta
- value formatter
- visible/enabled predicate
- prompt action

El renderer compartido dibuja:

- barras
- valores
- labels
- combos
- toggles
- disabled state
- I/O meters

Criterio de cierre: ningun `paint()` simple debe dibujar filas manualmente.

## Fase 2 - Hit Testing Declarativo

Crear `TR::SimpleHitRouter`.

El plugin solo registra acciones semanticas:

- `openNumericPrompt(rowId)`
- `toggle(toggleId)`
- `openSidechainPrompt()`
- `openFilterPrompt()`
- `toggleModHarm()`
- `openChaosPrompt(kind)`

Criterio de cierre: no debe haber `getBounds().contains()` local para controles principales salvo wrappers semanticos permitidos.

## Fase 3 - Tooltip Contract

Centralizar tooltips con funciones compartidas:

- Tooltip normal hover.
- Tooltip persistente tras click derecho.
- Tooltip de modo alternativo (`HARM`, `LINEAR`, etc.).

Criterio de cierre: ningun plugin llama directamente a `tooltipWindow->displayTip` salvo helper compartido.

## Fase 4 - Prompt Registry

Crear `TR::SimplePromptRegistry`.

El plugin registra:

- prompt numerico por parametro
- prompt scroll multi-parametro
- prompt MIDI
- prompt chaos
- prompt sidechain
- prompt grain/reverse

Criterio de cierre: ningun `openXPrompt()` local contiene layout; solo delega a registry/shared.

## Fase 5 - Auditoria Estricta

La auditoria debe fallar con:

- `g.drawText`, `g.drawFittedText` local.
- `g.setFont` local dentro del panel principal.
- `g.setColour` local dentro del panel principal.
- constantes locales de layout/render.
- `tooltipWindow->displayTip` local.
- `getBounds().contains` local en controles declarativos.

Criterio de cierre: cambiar la GUI se hace en `TR-Shared/SimpleUI`, no en cada plugin.

## Fase 6 - DSP Comun Seguro

Despues de cerrar UI:

- `SimpleGain`
- `SimpleRouting`
- `SimpleMeters`
- `SimpleFilter`
- `SimpleChaos`, con placement declarativo por plugin

Criterio de cierre: cada plugin conserva solo su core DSP diferencial.