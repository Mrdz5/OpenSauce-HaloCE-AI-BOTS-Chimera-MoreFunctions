# PLAN_MAESTRO_IA_NAV_COMBATE.md — Diagnóstico y plan (nav vacía, armas sin efecto, atascos, firing positions)

> Ciclo de **auditoría y diseño**. No se modifica `dinput8.dll` ni scripts en este ciclo.
> Fuentes verificadas: `AGENTS.md` §145–§158O(2), `INVESTIGACION_MASTER.md`, `AUDITORIA_LUA_MASTER.md`,
> `C:\HALOCE\bots\nav_cache\c20.lua`, `C:\HALOCE\bots\scripts\auto_nav_forge.lua`,
> `opence_bots_module.cpp` (9112 líneas: `CampaignControlTick` 5191, `InjectActions` 6893,
> `ComputeActionsOncePerTick` 8194), `opence_lua_bridge.cpp`, `opence_bots_lua.cpp`,
> `opence_bots_bridge.cpp`, BlamLib (`ai_scenario_definitions.hpp`, `actor_structures.hpp`,
> `encounters.hpp`, `scenario_definitions.hpp`).
> DLL actual: §158O(2) `6F6391C1FEFC767F1123496DE2D97630A6D3F1CD5EE2D77F5D600D73F4FB3158`
> (fix `lua_resume(nresults=nullptr)` — era el crash al activar la guardia, que usa `bots.spawn`).

---

## 1. Diagnóstico verificado

### 1.1 `nav_cache\c20.lua` vacía — causa raíz confirmada (dos bugs encadenados)

El archivo existe con `nodes={}, edges={}, next_id=1`. Lo escribió el botón **Save Nav** de F8
(`Lua::OnTick` consume la acción y llama a la global `opence_nav_save` directamente, sin pasar por
`on_tick`), de modo que el guardado funciona; lo que nunca corrió es el **aprendizaje**:

1. **La guardia roba `on_tick` a `auto_nav_forge.lua` (§158O, mi parche anterior).** Carga alfabética:
   `0_forge_guard_master.lua` < `auto_nav_forge.lua`. La guardia define `on_tick` primero; auto_nav
   lo define después (correcto hasta ahí); pero la coroutine de re-assert de la guardia despierta a
   los +30 ticks y **restaura `_G.on_tick = GuardTick`** (`[master] on_tick reclaimed from another
   script`), matando para siempre el `sample_entities()`/`steer_bots()` de auto_nav. Resultado:
   cero nodos aprendidos. El diseño de "re-assert" era correcto contra scripts muertos, pero es
   destructivo con scripts vivos que también definen `on_tick`.
2. **Aunque el sampler corriera, sus metas no llegarían al bot correcto en campaña.** `steer_bots`
   fija `opence.set_bot_nav_goal(slot, …)` con `slot = e.slot`, y `L_GetEntities` asigna como slot el
   **índice de objeto** para bípedos sin `player_datum` (los bots de campaña son unidades puras, §75).
   Pero `LuaBridge::ApplyNavGoal` se invoca desde `CampaignControlTick` con el **slot de campaña
   0..15**. Desalineación de identidad de slots → la meta se guarda en una cola que nadie consume.
   Lo mismo afecta al snapshot de la guardia (`M.snapshot.bots[slot]`, `MAX_SLOTS=32`): un bot de
   campaña con índice de objeto ≥32 se descarta, y `GuardThink(bot_index=slot_de_campaña)` no
   encontraría su entrada.

### 1.2 Armas: por qué no se ve alternancia ni recogida en c20 (verificado en C++)

| # | Hallazgo | Evidencia |
|---|---|---|
| 1 | **El think override y las metas Lua SOLO se consumen en el pipeline MP.** `Lua::OnBotThink` (7350) y `Lua::GetBotGoal` (7111/7269/7388) están dentro de `InjectActions` (6893), que itera la tabla de **jugadores**. En campaña los bots no tienen `player_datum` (§75) → el bucle solo ve al humano → todo lo que deciden los maestros vía `bots.set_goal`/`on_bot_think` es **inerte en c20**. | grep + lectura 7095–7420 |
| 2 | **`CampaignControlTick` (campaña) solo consume C++**: `LuaBridge::SensorTick` + `ApplyNavGoal` (6760–6761) y nada más de Lua. | 5191, 6760, 7527, 8381 |
| 3 | **Inventario de 1 arma**: `ChooseCampaignWeapon` (§91) da **una sola arma** por bot de campaña → `bots.equip_weapon` (que solo cambia el arma activa entre las **ya llevadas**, §158N) no tiene nada que alternar. En MP los bots llevan 2 armas (rifle+pistola) → ahí sí podría verse. | §91, §158N |
| 4 | **La recogida exige el bit `action`** (bit 6 del control, entregado por think override) → no llega en campaña → imposible recoger aunque hubiera meta. Además la meta `pickup` vía `bots.set_goal` tampoco se consume (punto 1). | 7350, §158N |
| 5 | **Sensor y nav goals no existen en MP**: `SensorTick`/`ApplyNavGoal` solo se llaman desde `CampaignControlTick` (6760). En MP los bots no tienen anti-atasco de sensor ni grafo. | grep SensorTick |

### 1.3 Firing positions / move positions — qué existe de verdad

| Dato | Estado | Detalle |
|---|---|---|
| **Tag `s_firing_position`** (0x18) | **Tipado y utilizable** | `ai_scenario_definitions.hpp:64`: `real_point3d position` + `group_index` (enum 2B) + `runtime_cluster_index` (int16) + PAD32 + `runtime_surface_index` (int32). Posiciones donde el AI nativo se planta a disparar (cobertura real del nivel). |
| **Tag `s_encounter_definition`** (0xB0) | Tipado, **pero inalcanzable** | Tiene `TAG_BLOCK(firing_positions, …)` (elementos 0x18 = s_firing_position), pero el `s_scenario` de OpenSauce **padea toda la sección AI** (`scenario_definitions.hpp:308–316`: un solo `TAG_PAD(tag_block, 6)` que cubre actor_palette+encounters+command lists+refs+conversations). No hay `scenario->encounters` tipado. |
| **Restricción de includes (§64)** | Vigente | Incluir `ai_scenario_definitions.hpp`/`scenario.hpp` en el TU del **módulo** rompe la resolución de `blam::game_time_get`; el TU del **mapa** (`opence_bots_map.cpp`) ya incluye `scenario_definitions.hpp` sin romper nada (§65). |
| **Runtime actor** | **No utilizable** | `s_actor_datum.firing_positions` (`s_actor_firing_position_data`, 0x30, `actor_structures.hpp:221/442`) es **todo PADs** (layout desconocido en BlamLib). Los encounters runtime (`s_encounter_datum`, DataArray 128, `encounters.hpp:52`) no tienen accesor público (`Encounters()` no existe). |
| **"Move positions"** | **No existe en CE 1.10** | Es concepto de H2/H3 (design tools). El equivalente CE: firing positions de encounters + starting_locations + nuestro pathfinder BSP propio (`Map::PathStepForBot`, usado en 5719/7129/7287). |
| **Raycasts desde los ojos** | **Ya existe en C++, falta exponer** | `opence_bots_segment_clear(from,to,ignore,accept1,accept2)` usa los flags LOS `0xC2AD` (§155, acepta objetivo y su vehículo, corta en estructura/aliado). `opence.raycast_solid` (Lua) usa máscara sólida `0x3` sin ignorar/aceptar índices: sirve para suelo/paredes, **no** para LOS de disparo. |

### 1.4 Atascos en c20 — contribución de cada capa

El C++ ya tiene path BSP por bot (5719), anti-stuck con strafe e invalidación de camino (§79/§80) y
sensor volumétrico (6760, cada 3 ticks). Los atascos persisten porque: (a) el grafo Lua está vacío
→ `steer_bots` no aporta rutas alrededor de obstáculos; (b) las metas de los maestros no llegan
(§1.2.1); (c) el sensor no corre en MP (§1.2.5). No es un fallo del BSP: es la falta de las capas
Lua que debían alimentarlo.

---

## 2. Plan de implementación (paso a paso, listo para ejecutar)

### Fase 1 — C++ mínimo (un solo build; aditivo, sin tocar §149–§157 ni donor/net/ballistics)

| Paso | Cambio | Archivo | Efecto |
|---|---|---|---|
| **1.1** | **Unificación de slots (crítico)**: `LuaBridge::SetBotSlotForUnit(handle, slot)` (16 entradas; llamado desde `CampaignControlTick` por cada `g_campaign_bot_units[slot]` cada tick; limpiado en `LuaBridge::OnMapLoad`). `L_GetEntities` usa ese registro para bípedos sin `player_datum` → `e.slot` = slot de campaña 0..15. | `opence_lua_bridge.cpp/.hpp` + llamada en `CampaignControlTick` | Arregla de golpe: snapshot de la guardia, `bots.set_goal`, `set_bot_nav_goal` desde Lua, y `GuardThink(bot_index=slot)`. |
| **1.2** | **Entrega de think overrides en campaña**: en `CampaignControlTick`, tras `ApplyNavGoal` (6761) y **antes** del freeze `g_forge_active` y de `DeliverControl` (6768): `if(Lua::AnyScriptEnabled() && Lua::OnBotThink(slot, slot, unit_index.handle, &ov) && ov.has)` → fusionar `ov` en `control` (throttle i/j; yaw/pitch → facing/aiming/looking; `fire`→bit trigger; `jump`→bit jump; `action`→bit 6). El freeze de Forge se aplica después → Forge sigue ganando. El humano nunca llega aquí (no está en `g_campaign_bot_units`). | `opence_bots_module.cpp` (6761–6768) | Sprint/evasión/recogida (`action`) y metas de los maestros **funcionan en c20**. |
| **1.3** | **Segunda arma por bot de campaña**: en `SpawnCampaignBotUnit`/re-arm (§91/§105), dar sidearm en la ranura libre (pistol humano / plasma pistol Covenant). | `opence_bots_module.cpp` | `equip_weapon` pasa a tener con qué alternar; el pickup llena huecos por sí solo. |
| **1.4** | **`opence.los_clear(from,to, ignore_handle, accept1, accept2)`**: expone `opence_bots_segment_clear` (flags LOS `0xC2AD`, §155) con validación de handles y `MapReady()`. | `opence_lua_bridge.cpp/.hpp` | Lua puede hacer LOS desde los ojos (cobertura/firing) sin tocar el motor. |
| **1.5** | **Sensor + nav en MP**: llamar `LuaBridge::SensorTick` + `ApplyNavGoal` también desde `InjectActions` (por bot registrado, con el `best_distance` que ya calcula el pipeline MP), con las mismas guardas (inerte en combate, rechazo del humano). | `opence_bots_module.cpp` (dentro de `InjectActions`) | MP gana anti-atasco de sensor y grafo de navegación. |

### Fase 2 — Lua (sin rebuild; mismo ciclo o el siguiente)

| Paso | Cambio | Archivo |
|---|---|---|
| **2.1** | **Guard chain (crítico)**: sustituir el robo por **encadenado cooperativo**. Al detectar `_G.on_tick ~= GuardTick`: registrar la función ajena en `M.foreign.tick` (lista con dedupe), restaurar `_G.on_tick = GuardTick`, y al final de `GuardTick` despachar las ajenas con `pcall(fn, tick)`. Igual para `on_map_load` (ajenas tras nuestro reset), `on_disable` (ajenas **antes** de nuestro `ResetAll`) y `on_bot_think` (fusionar con `Merge`). | `0_forge_guard_master.lua` |
| **2.2** | **Módulo de firing positions dinámico** (`3_forge_tactics_master.lua`, registrado con `FORGE_MASTER_RegisterCombat`): (a) *aprendizaje*: cuando el bot dispara y `opence.los_clear(ojo, objetivo)` es true ≥15 ticks sin recibir daño → guardar el punto como firing spot (máx 64, por mapa); (b) *cobertura*: con `health+shield < 50 %` o arma recargando, fijar meta `combat` al firing spot propio más cercano; (c) *anti-atasco añadido*: salto táctico solo con rayo bajo bloqueado + rayo alto libre + suelo detrás (`raycast_solid`, regla §156) vía think `jump=true`, cooldown 45; (d) *leash de escuadra*: si el humano avanza >20 u del centroide, re-centrar las metas de formación. | nuevo + registro en guard |
| **2.3** | **Combat**: log `nothing to switch (1 weapon)` cuando el inventario tenga 1 arma (diagnóstico del §1.2.3); el resto ya funciona cuando 1.2/1.3 aterricen. | `1_forge_combat_master.lua` |
| **2.4** | **auto_nav_forge**: **sin cambios** (el chain de 2.1 reactiva su `on_tick`). Opcional a futuro: registrar como módulo si `FORGE_MASTER` existe. | — |

### Fase 3 — Firing positions del escenario (opcional, solo si el aprendizaje de 2.2 no basta)

En el TU del mapa (`opence_bots_map.cpp`, que ya compila `scenario_definitions.hpp`): overlay local
de `s_scenario` que sustituya el `TAG_PAD(tag_block, 6)` de la sección AI por los 6 bloques
nombrados (actor_palette, **encounters**, ai_command_lists, ai_animation_refs, ai_script_refs,
ai_conversations), con `static_assert(sizeof(overlay) == sizeof(TagGroups::scenario))`; exponer
`opence.firing_positions(x,y,z,radio)` que devuelva hasta N `position` de
`encounters[i].firing_positions[j]` (stride 0x18) filtradas por distancia y suelo. **Riesgo
controlado**: el overlay replica el layout campo a campo (misma técnica que §2B/§64) y queda
acotado al TU del mapa. Recomendación: ejecutar Fase 2 primero; Fase 3 solo si hace falta
cobertura "de diseño" además de la aprendida.

### Orden y validación

1. **F1 (build)** → `Release|Win32` 0 errores, deploy con backup, verificar bytes (`SetBotSlotForUnit`, `los_clear`).
2. **F2 (scripts)** → sintaxis con `lua_check.exe` (ya construido), deploy a `C:\HALOCE\bots\scripts\`.
3. **Prueba c20 (usuario)**: (a) *nav real*: activar auto_nav + guard → caminar 30 s → *Save Nav* → `c20.lua` con `(N nodos, M aristas)`, N>0; (b) *pickups*: soltar arma junto a un bot → `[combat] bot N -> weapon 0x…` y recogida ≤75 ticks; (c) *alternancia*: bot con 2 armas a >18 u → `switched to slot… (precision…)` + `[HUNT] equip:`; (d) *atascos*: menos empujes contra paredes (sensor en MP también) y strafe/salto del módulo de táctica; (e) *firing spots*: en combate, `[tactics] firing spot recorded` y uso como cobertura al bajar de vida.
4. **Candados**: no tocar `opence_bots_donor.cpp`/`opence_bots_net.cpp`/`opence_bots_ballistics.hpp`; humano excluido (el slot de campaña nunca es el del humano; la guardia ya lo filtra y `DeliverControl` solo recorre `g_campaign_bot_units`); sensor §156–§157 intacto (1.2 es aditivo y anterior al freeze de Forge); todo reversible por Diseño (hooks aditivos, scripts `[OFF]`).

---

## 3. Resumen "existe vs. falta"

| Capacidad | Existe | Falta |
|---|---|---|
| Path BSP por bot (C++) | ✔ `Map::PathStepForBot` (5719/7129/7287) | — |
| Sensor volumétrico | ✔ campaña (6760) | ✔ correr también en MP (1.5) |
| Nav goals Lua→motor | ✔ `ApplyNavGoal` (solo campaña) | ✔ unificación de slots (1.1) + chain (2.1) |
| Think overrides Lua→motor | ✔ MP (7350) | ✔ entrega en campaña (1.2) |
| Info de armas | ✔ `get_weapon_info/get_inventory/equip/drop` (§158N) | ✔ 2ª arma en campaña (1.3) |
| LOS de disparo desde Lua | ✘ (solo `raycast_solid` 0x3) | ✔ `opence.los_clear` (1.4) |
| Firing positions del escenario | Tag tipado pero inalcanzable (PAD) | Overlay en TU mapa (F3) **o** aprendizaje dinámico (2.2, recomendado) |
| "Move positions" | No existen en CE 1.10 | Equivalente: firing spots aprendidos + formación + pathfinder BSP |
| Grafo de navegación aprendido | Script completo (auto_nav) | Chain de la guardia (2.1) + slots (1.1) |
