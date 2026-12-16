# PLAN_MAESTRO_IA_NATIVA_HSC.md — Arquitectura verificada: IA nativa y HSC en caliente (Build 160a)

> Documento de **diseño**. No modifica código, no compila y no ejecuta el juego.
> Fuentes: `AGENTS.md` §38.2, §149-§160A; `INVESTIGACION_MASTER.md`; `PLAN_MAESTRO_IA_NAV_COMBATE.md`;
> auditoría en lectura de `OpenSauce\shared\Include\OpenCE\bots\opence_lua_bridge.cpp`,
> `opence_bots_lua.cpp`, `opence_bots_module.cpp`, `C:\HALOCE\bots\scripts\0_forge_guard_master.lua`,
> BlamLib (`Halo1\hs\`, `Halo1\ai\`, `Halo1\units\unit_structures.hpp`, `Halo1\objects\object_structures.hpp`),
> `Memory\1.10\Pointers\HaloCE_110_Runtime.Game.HS.inl` y `dumpbin /disasm:nobytes` sobre `C:\HALOCE\haloce.exe`.
> Baseline: `dinput8.dll` §160a, SHA-256 `FCD9BDB286E33A617A434C09E85217D160055DDFF214577B749943B81BC08B14` (1 617 920 bytes), `haloce.exe` 1.0.10.621.

---

## 0. Reglas de oro (no negociables)

- `opence_bots_donor.cpp`, `opence_bots_net.cpp` y `opence_bots_ballistics.hpp` **intactos**; solo se añaden binding/accessors nuevos y un módulo Lua.
- Todo acceso al mundo exige `Map::IsMapLoaded() && Yelo::OpenCE::Bots::WorldReady() && !MapIsStillLoading() && !InMapGraceWindow()`. `WorldReady()` = `game_in_progress()` y `game_time_get() >= g_world_ready_tick` (warmup de 45 ticks en cada `in_progress 0→1` y en cada revert, `opence_bots_module.cpp:9615-9629`).
- Nunca escribir `parent_object_index`, `first_object_index` ni `next_object_index` a mano; nunca `object_delete` de un objeto enlazado. Baja segura: `object_detach` → `object_delete` en tick lógico, o `unit_kill` + `QueuePendingDestroy` a +2 ticks + GC (§159C/§159Y/§159Z).
- El jugador local (`local_player_index >= 0`) jamás es destinatario de control, meta, equipo, borrado ni HSC que lo afecte. La IA nativa (`actor_index != NONE`) jamás entra en `g_campaign_bot_units` ni en los barridos de zombis (§160A).

---

## 1. Filtro estricto `IsOurBotUnit(handle)` y setters seguros

### 1.1 Verificado en el puente y el módulo

- `opence.get_entities()` (`opence_lua_bridge.cpp:829-905`) recorre `ObjectHeader()` de `0..max_datum` (tope 256), exige `GetHeader()!=0 && address!=nullptr`, filtra `type>2` (biped 0 / vehicle 1 / weapon 2) y publica `slot, id, handle, kind, parent, definition, x/y/z, vx/vy/vz, yaw, team, in_combat, stuck`. Para bípedos sin `player_datum` usa `SlotForUnitHandle(handle)`, publicado por `CampaignControlTick` mediante `LuaBridge::SetBotSlotForUnit` (§158P).
- No publica `actor_index`, `controlling_player_index`, camuflaje, vida/escudo ni inventario; esos campos viven en `bots.get_unit_data` / `get_inventory` / `get_weapon_info`.
- El módulo tiene registros **explícitos**, no heurísticos: `g_campaign_bot_units[16]` (bots de campaña, unidades puras), `g_bot_machine_slots[]` y `g_bot_player_slots[]` (bots MP). `IsBotPlayer()` (`opence_bots_module.cpp:886-909`) exige rango de máquina **y** `g_bot_machine_slots[machine]` **y** `g_bot_player_slots[list]` **y** `!MachineIsRemote(machine)`.
- El puente solo tiene la heurística `IsBotUnit()` (`:132-151`): handle 0 y `LocalUnitHandle()` → falso; con `player_index` → falso si el player es local; sin datum → solo bit `_unit_controllable_bit` (1<<6). **No consulta los registros del módulo**, por lo que no basta para exclusión estricta.

### 1.2 `IsOurBotUnit(handle)` (diseño; requiere accessor nuevo en `opence_bots_module.hpp/.cpp`)

Orden de comprobación, con corte en el primer fallo:
1. handle no nulo; validar índice `< max_datum`, `GetHeader()!=0`, `address!=nullptr` y salt comparado como `unsigned short` (patrón `ObjectOf`, `opence_lua_bridge.cpp:153-168`; evita el bug de sal con signo del §12).
2. `handle == LocalUnitHandle()` → falso.
3. Si `object.player_index` no es nulo → `IsBotPlayer(players.Datums()[index])` (registro MP).
4. Si no tiene `player_datum` → comparar handle **exacto** con `g_campaign_bot_units[0..15]`.
5. Si `unit.actor_index != NONE` → falso (IA nativa).
6. Exponer al puente como binding (por ejemplo `opence.is_our_bot(handle)`) y usarlo como guarda en **todos** los setters y en el módulo 4.

### 1.3 `actor_index` en `get_entities` y campos útiles (offsets BlamLib verificados)

- `s_object_data`: `definition_index` 0xCC, `owner_team` 0xB8, `player_index` 0xC0, `damage.health` 0xE0 / `shield` 0xE4, `next_object_index` 0x114, `first_object_index` 0x118, `parent_object_index` 0x11C.
- `s_unit_data`: `actor_index` 0x1F4, `flags` 0x204, `control_flags` 0x208, `controlling_player_index` 0x218, `throttle` 0x278, `primary_trigger` 0x284, `vehicle_seat_index` 0x2F0, `current_weapon_index` 0x2F2, `weapon_object_indices[4]` 0x2F8, `encounter_index` 0x334, `squad_index` 0x336, `camo_power` 0x37C, `camo_regrowth` 0x422.
- Añadir a cada entidad de `get_entities`: `actor` (handle de `actor_index`), `hp`, `shield`, `controlling_player`, `camo`, además de `parent`/`definition` ya presentes. Con `actor != 0` el módulo 4 sabe que es IA nativa y debe gobernarla por HSC/API de actor, no por `unit_control`.

### 1.4 Setters seguros (qué existe y qué falta)

| API hoy | Limitación verificada | Ampliación segura |
|---|---|---|
| `bots.equip_weapon` (`opence_bots_lua.cpp:806-837`) | Solo cambia `current_weapon_index` entre armas **ya llevadas**; rechaza el resto con `[HUNT] equip: refused`. | `assign_weapon_to_unit`: clonar `GiveWeaponToUnit` del módulo (`object_placement_data_new` + `object_new`, flags de inventario, `parent_object_index`, ranura libre de `weapon_object_indices`, `current_weapon_index`), con guarda `IsOurBotUnit` o, para IA nativa, solo si el motor lo permite; **nunca** `object_delete` de arma enlazada. |
| `bots.drop_weapon` (`:839-881`) | Anula la ranura y limpia `parent_object_index`/`parent_node_index`; no borra. | Mantener; añadir log y rechazo de unidades nativas si no hay dueño de inventario claro. |
| `bots.set_bot_team` (`:883+`) | Escribe player/network/unit; `-1` restaura el equipo guardado (§158M). | `set_unit_team(handle, team)` debe escribir `object.owner_team` **y** `player.team_index`/`network_player.team_index` si hay datum, para no romper `game_team_is_enemy`; en FFA respetar equipo = slot del jugador (§49/§63). |
| No existe | Camuflaje | `set_camouflage(handle, power)` escribe `unit.camo_power` (0x37C) sin tocar `flags`/`control_flags` ni `animation`. |
| `bots.set_unit_pos` / `set_unit_health` (`:505-544`) | Escritura directa de `object.position` y `damage`, sin suelo ni `object_set_position`. | Restringir a bots propios; validar handle; para nativas usar `object_set_position` del motor solo en tick lógico. |
| `bots.read/write_*` (`:378-453`) | Memoria cruda con `IsBadReadPtr`/`IsBadWritePtr`. | No ampliar; son diagnóstico, no mecanismo de IA. |

---

## 2. Inyector HaloScript en caliente

### 2.1 Dirección y convención (verificado)

| Elemento | Valor | Fuente |
|---|---|---|
| `hs_compile_and_evaluate` (retail) | **`0x487030`** | `HaloCE_110_Runtime.Game.HS.inl:19`; `FUNC_PTR(HS_COMPILE_AND_EVALUATE, DUO_PTR(...))` en `_EngineLayout.Game.HS.inl:44` con comment `// currently unused` |
| Dedicado / v1.09 / v1.08 | 0x47E8D0 / 0x487150 / 0x487140 | ficheros `Pointers` y `_EngineLayout` |
| Prototipo | `boolean hs_compile_and_evaluate(char const *expression)` | OpenCE `source/hs/hs.h:227`, impl. `hs.c:16630` |
| Convención | **__cdecl**, un argumento `char*` en pila, resultado en **AL**, llamador limpia (`ret` sin inmediato en `0x487225`; `add esp,4` en el call de `0x4CA9A0`) | `dumpbin` sobre `haloce.exe` |
| Call sites retail | `0x4C9F19` (dentro de `console_process_command` 0x4C9DC0) y `0x4CA9A5` | `dumpbin` |
| Globals relacionados | `K_HS_SYNTAX 0x815914`, `K_HS_GLOBALS 0x81590C`, `K_HS_THREADS 0x815910`, `K_HS_UPDATE_HOOK 0x48CE78`, `K_HS_FUNCTION_TABLE 0x624118`, `K_HS_VALID_ACCESS_FLAGS 0x486220`, `K_HS_MACRO_FUNCTION_PARSE 0x48A070` | mismo fichero |
| Efectos secundarios | escribe globals de compilación `0x64C3E8` (byte "command running"), `0x64C3EC/0x64C3F0`, `0x64C400/0x64C404`, `0x64C50D`; crea un hilo `_hs_thread_type_runtime_evaluate` | `dumpbin`, `hs_threads.hpp:17,27`, `hs_runtime.hpp:29-31` |

### 2.2 Desde dónde invocarlo (verificado en el tick `0x45C0F0`)

Orden real: `0x45C144 → 0x476C30` (`players_update_before_game`, hook propio `0x477127`) → `0x45C169 → 0x451410` (`units_update`) → `0x45C18E → 0x48CDD0` (HS update, hook OpenSauce en `0x48CE78`) → `0x45C198 → 0x4F87A0` (`objects_update`; el `Update()` del componente corre **dentro**) → `0x45C19D → 0x477560`.

- **Único punto seguro:** drenar la cola al inicio de `UpdateForServer()`, antes del HS update y del bucle de objetos, con todas las guardas de §0 y solo en host/servidor (`game_connection` 0/2; nunca `network_client`).
- **Prohibido:** invocar desde `Update()` (dentro de `objects_update`): `ai_place` crea actores/unidades/objetos durante la iteración → familia `0x4F9F7A` / `0x4FBD24`. Prohibido también desde `Scripting::Update()` en `0x48CE78` (reentrada en la iteración de threads y en el compilador). Prohibido en carga/savegame/revert (warmup 45 ticks).
- **Límite:** 256 threads HSC, stack de hilo 0x200; drenar **una expresión por tick**, con cola acotada y dedupe. La llamada directa no aplica los `access_flags` de `console_process_command(flags, command)` (`console.hpp:42-46`; `hs_function_definition::access`, `hs_structures.hpp:65`): si se exige respeto de permisos, envolver con `console_process_command` en vez de llamar a `0x487030`.

### 2.3 Cola Lua → C++

`bots.hsc_execute(expresion)` **solo encola** (sin tocar el motor); el drenaje lo hace el C++ en `UpdateForServer()` con las guardas anteriores. Registrar cada expresión en `opence_crash_hunt.log` (flush por línea) y en `opence_bots_campaign.log`; límite de longitud de expresión y de profundidad de cola; nunca ejecutar dos expresiones dependientes en el mismo tick. Si la expresión falla (AL=0), descartar y no reintentar en bucle.

---

## 3. Spawns nativos: encounters, squads y `ai_place`

### 3.1 Verificado

- `s_encounter_definition` (0xB0) en `ai_scenario_definitions.hpp:73-88`: `name`, `flags`, `team_index`, `search_behavior`, `respawn_delay`, `TAG_BLOCK(squads)`, `platoons`, `firing_positions`, `starting_locations`; `s_firing_position` 0x18 con `runtime_surface_index` postprocesado; `k_maximum_actor_starting_locations = 32`.
- **`s_squad_definition` es un stub vacío** (`:54-57`, `BOOST_STATIC_ASSERT(0x18)` comentado) y `s_scenario` de BlamLib padea la sección AI (`scenario_definitions.hpp:308-316`): no hay `scenario->encounters` tipado. Editar encounters/squads a mano es inviable e inseguro.
- Runtime: `actor_data_t = DataArray<s_actor_datum,256>` (`actor_structures.hpp:447`), encounters 128 (`encounters.hpp:20`), `unit.actor_index` 0x1F4 / `encounter_index` 0x334 / `squad_index` 0x336.
- OpenCE de referencia: `ai_scripting_place()` (`source/ai/ai_script.c:4242-4261`) → `encounter_create(encounter, platoon, squad)`; `encounters_create_for_new_map()` (`encounters.c:1730-1751`) omite los encounters con `_encounter_not_initially_created_bit` (`:394`, `:1742`). Por tanto `(ai_place "squad")` es el mecanismo exacto para materializar escuadras marcadas "not initially created" en Sapien, usando sus `starting_locations`/`firing_positions` y respetando el tope de actores.

### 3.2 Decisión

Sí: `(ai_place "nombre_squad")` y `(ai_erase …)` a través del evaluador, con `MapReady() && WorldReady()` y en el punto seguro de §2.2, es el método más seguro para spawnear bipeds SPV3 colocados en Sapien. No crearlos con `object_new` ni registrarlos en `g_campaign_bot_units`: son **IA nativa** (`actor_index != NONE`), ya protegida por `SweepZombieBotBipeds` (§160A). Gobernarlos con HSC (`ai_*`) o con la API de actores de BlamLib (`actor_set_active`, `actor_freeze`, `actor_braindead`, `actor_delete`, `ai/actors.hpp:74-103`), nunca escribiéndoles `s_unit_control_data` desde Lua: eso pelearía con su cerebro.

---

## 4. Enganche Lua: `4_native_ai_director.lua`

- La guardia (`0_forge_guard_master.lua`) es dueña de `_G.on_map_load`, `_G.on_tick`, `_G.on_bot_think` y `_G.on_disable` (`:279-378`). Expone `FORGE_MASTER = M` y `FORGE_MASTER_RegisterCombat/Squad/Tactics(module)` (`:37-49`) que insertan `{tick, think, reset}` en `M.modules.*`.
- `GuardDispatch(tick)` ejecuta primero `M.chained.tick` con `pcall` y luego el ciclo de la guardia; los módulos se despachan `combat → squad → tactics`, cada uno con `pcall` (`:320-340`). La coroutine de re-assert **adopta** un `on_tick` ajeno en `M.chained.tick` (`:386-393`) y recupera los demás callbacks; las coroutines siguen corriendo aunque otro script pise `on_tick`.
- **Enganche correcto:** el módulo 4 debe ser una tabla local con `tick`/`think`/`reset` registrada con `FORGE_MASTER_RegisterTactics` (patrón de `3_forge_tactics_master.lua:185-186`). `tactics` corre al final y solo rellena huecos (`Merge(out, tactics)` sin override), por lo que no pisará armas ni metas de combate/escuadra. **No definir `_G.on_*`**: sería adoptado/recuperado por la guardia y podría clobberizar la cadena.
- Periodos largos con `bots.spawn(fn)` + `bots.wait_ticks(n)` (el `lua_resume` ya pasa `&nresults`, fix §158O); los callbacks están gateados por `OPENCE.map_ready()` y por un humano válido (`p.human`, `ResolveHuman`).
- **Riesgo de orden:** `LoadScripts()` usa `FindFirstFileA/FindNextFileA` **sin ordenar** (`opence_bots_lua.cpp:1039-1096`), así que el módulo 4 puede cargarse antes que la guardia y encontrar `FORGE_MASTER_RegisterTactics == nil`. Registrar con `if type(...) == "function"` y reintentar desde `tick` hasta que esté disponible. Los scripts nuevos arrancan `[OFF]` (§46) y se activan en F8 → Lua Scripts.
- El módulo 4 debe operar en `tick` sobre `opence.get_entities()` con el nuevo campo `actor`, y emitir altas/bajas/enemigos por `bots.hsc_execute` encolado. `on_bot_think` no se llama para IA nativa, así que el control de esta va por HSC/API de actor; el firegate existente (`FORGE_COMBAT_CanFire`, §159D) sigue vigente para los bots propios.

---

## 5. Orden de ejecución propuesto y validación

1. **Fase 1 (C++ aditivo, un build):** accessor `IsOurBotUnit` en el módulo + binding `opence.is_our_bot`; campo `actor`/`hp`/`shield`/`camo` en `get_entities`; `assign_weapon_to_unit`, `set_unit_team`, `set_camouflage` con guardas; binding `bots.hsc_execute` (solo encola).
2. **Fase 2 (C++, mismo build):** cola HSC drenada 1/tick al inicio de `UpdateForServer()` con las guardas de §0 y §2.2; logs en caja negra; sin tocar donor/net/ballistics.
3. **Fase 3 (Lua, sin rebuild):** `4_native_ai_director.lua` registrado como táctica; sintaxis con `lua_check.exe`; deploy a `C:\HALOCE\bots\scripts\`, arranca `[OFF]`.
4. **Validación del usuario (no ejecuta el agente):** en c20/b40 con squads "not initially created", `(ai_place …)` debe materializar los bipeds con `actor_index != NONE`, sin crashes en `0x4F9F7A`/`0x4FBD24`, sin que aparezcan en `g_campaign_bot_units` ni sean barridos; en la caja negra debe verse una expresión por tick y ninguna reentrada; el humano conserva el control y los maestros siguen con la cadena cooperativa (`on_tick chained from another script`).

---

## 6. Riesgos registrados / no-go

- Mezclar actores nativos con los registros de bots propios → `unit_control` pelea con el cerebro, o el barrido de zombis borra IA (crash `0x4F9F7A`).
- HSC dentro de `objects_update` o del HS update → creación de datums/threads durante la iteración (crash `0x4F9F7A`/`0x4FBD24`, desbordamiento dethreads HSC).
- Escrituras directas de `parent_object_index` o `object_delete` de armas enlazadas → `0x4FA442`, `0x4FAB52`, `0x4C5527`, `0x4F49AE`.
- Editar `s_squad_definition` o el bloque de encounters del `scenario` desde BlamLib → stub/PAD, sin sentido y con riesgo de corromper índices postprocesados; usar HSC.
- Llamada directa a `0x487030` sin `access_flags` → funciones HSC restringidas ejecutables sin control; solo en host, con cola acotada y expresiones validadas.
- Todo lo anterior es **diseño**: no se ha compilado ni probado en runtime; requiere el ciclo de build y la prueba del usuario antes de considerarlo seguro.
