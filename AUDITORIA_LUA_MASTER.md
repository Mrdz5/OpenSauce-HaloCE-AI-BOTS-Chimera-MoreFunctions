# AUDITORIA_LUA_MASTER.md — Auditoría de `Halo_CE-master` y diseño de scripts maestros

> Solo auditoría/diseño. Este ciclo **no** modifica `dinput8.dll`, no compila y no ejecuta el juego.
> Fuentes: `Halo_CE-master/` (raíz, `Old Scripts/`), `INVESTIGACION_MASTER.md`, `AGENTS.md`
> §149–§158H, `opence_bots_lua.cpp` (tabla `bots`), `opence_lua_bridge.cpp` (tabla `opence`) y los
> `.lua` actuales de `C:\HALOCE\bots\scripts\`.
>
> Regla de oro: **el VM Lua actual no es SAPP ni Chimera**. Cualquier `execute_command`,
> `register_callback`, `sig_scan`, `read_dword(object_address)`, `assign_weapon`, `drop_weapon`,
> `exit_vehicle`, `timer(...)` o `GetName(...)` de esos scripts **no existe** aquí. Solo existen las
> dos tablas `bots.*` / `opence.*` y tres callbacks globales (`on_map_load`, `on_tick`,
> `on_bot_think`) más `on_disable` y los puentes `opence_nav_save` / `opence_forge_export` /
> `opence_forge_import`.

---

## 0. Conclusión ejecutiva

1. **`Halo_CE-master` es un excelente catálogo de *patrones*, no de código portable**: aporta la
   semántica de intervalos, timers, estados de animación/asiento, inventario y limpieza; prácticamente
   todo lo demás (IAT, callbacks SAPP, sig-scans, HSC) es inutilizable en nuestro VM.
2. Nuestro VM expone **30 funciones en `bots` y 15 en `opence`**. Faltan tres consultas mínimas para
   cubrir los requisitos 1–3: **info de arma/munción**, **inventario/equipar** y **`parent` en
   `get_entities` + `map_ready()`**. Sin esas tres, Lua puede *decidir* pero no *ejecutar* el cambio
   de arma ni identificar un arma caída.
3. **Riesgo crítico detectado en nuestros propios scripts**: `on_tick`, `on_map_load` y
   `on_bot_think` son **funciones globales únicas**. Varios scripts activos las redefinen
   (`zombie_horde_hunt.lua` y `example_tactics.lua` lo hacen incluso dos veces en el mismo archivo),
   así que **la última carga sobrescribe a las anteriores**. Es la causa estructural de los
   "choques de lógica". La solución es un **despachador único** y scripts que registren manejadores
   en una tabla, no que definan callbacks globales.
4. Separación recomendada: **3 scripts maestros** con un único núcleo de despacho:
   `forge_combat_master.lua` (armas/munción), `forge_squad_master.lua` (vehículos/escuadra/pickup)
   y `forge_guard_master.lua` (ciclo de vida, guardas y limpieza). El guard se carga primero y es el
   único que define los callbacks globales.

---

## 1. Inventario de `Halo_CE-master`

Raíz: 33 scripts `.lua` + `Old Scripts/` con 30 más. `README.md` dice literalmente: *"all of the
SAPP Lua scripts I have… some may not work at all"*. No hay módulos compartidos: cada archivo es
autónomo, con configuración global y callbacks SAPP.

### 1.1 Scripts relevantes (raíz)

| Script | KB | Patrón útil | Riesgo / por qué NO copiar tal cual |
|---|---:|---|---|
| `aa.lua` (aLTis) | 48 | `weapon_object_indices` en `unit+0x2F8+j*4` (coincide con nuestro §3); `SyncCooldowns`/`SyncAmmo` escriben munición en `weapon+0x2C2` para sincronizar la barra; `OnDamage(i, causer, tagID)`; selección de objetivo con cono y LOS por `get_object_memory` | Masa de `read_*`, `execute_command`, `api_version`, `OnScriptLoad`; es un aimbot de jugador, no de bots |
| `armors.lua` | 80 | `assign_weapon(id, player)`; cambio de bípedo; `OnObjectSpawn` para reaccionar al spawn; `OnVehicleExit` como confirmación; limpieza en `OnScriptUnload` | Todo vía SAPP API + `write_bit`, `get_var`, `execute_command` |
| `squads.lua` (aLTis) | 16 | `OnGameStart` → `Initialize()` reinicia líderes/votos/timers; `OnGameEnd` → estado a `false`; `DeletePlayer` = `drop_weapon` + `destroy_object`; `timer(delay, fn)` para votaciones y reintentos | `sig_scan("741F8B482085C9750C")` + `safe_write` para colores (parche de memoria prohibido aquí) |
| `fake_forge.lua` | 49 | `OnObjectSpawn`, `OnGameStart`/`OnGameEnd`, `OnDamage`, `OnCommand`; `SpawnVehicle(tag,x,y,z,rot)`; `RemoveVehicles()`; `netgame_flags_cleared` como guard de idempotencia | 110 KB de lógica de Forge en SAPP; duplica nuestro `forge_core.lua` |
| `sprinting.lua` | 11 | **Patrón de cambio de arma con estado**: `SpawnSprintWeap` crea un `weap`, `assign_weapon`, guarda handle por jugador; `DestroySprintWeapon` lo borra; `OnSprint` comprueba `unit+0x118` (arma en mano), `+0x11C` (padre) y `+0x18` bit 0; `SyncEnergyBar` busca el slot en `+0x2F8` | `assign_weapon`/`destroy_object`/`execute_command("ammo …")`; el cambio lo hace el motor, no Lua puro |
| `vehicle_health.lua` | 13 | Lee el arma del vehículo con `read_dword(vehicle_object+0x2F8)` | Requiere dirección de memoria del objeto |
| `rider_ejection.lua` (aLTis) | 1.8 | **Contador por jugador con histeresis**: `TIMERS[i]` sube si vuelco+velocidad baja, baja si no; al llegar a `ejection_delay` ejecuta `exit_vehicle(i)` y resetea. Patrón directo para "temporizador de reintento" | `exit_vehicle`, `get_object_memory`, `read_bit(object+0x8B,7)` |
| `Old Scripts/ai_sync.lua` (aLTis) | 35 | **El más valioso**: `ai_position_rate = 4` (actualización cada 4 ticks), `desync_distance = 0.2`, `veh_spawn_max = 4` por tick con `timer(rand(33,500), "SpawnVehicle", …)`; `unit_states` 26=enter / 27=exit; `weapons` por bipedo con `default_weapon`; `GetWeapon(ID)` lee `object+0x118` y mapea nombre→tipo; `WeaponReplacement` usa `timer(33, …)`; `RemoveBiped` limpia vehículo, fake vehicle, armas y `AI[ID]=nil`; `ai_deletion_distance` dinámico | `sig_scan`, `read_dword`, `execute_command("disable_object")`, crea "fake vehicles" con tags `ai\vehicles\...` que no existen en nuestros mapas |
| `Old Scripts/veh_weapon.lua` | 7 | Tabla `VEHICLES` por tag y `OnObjectSpawn` que devuelve `{true, nuevo_proyectil}`; `PROJECTILE_IDS` por nombre | Mecánica de `EVENT_OBJECT_SPAWN` de SAPP, inexistente aquí |
| `zombie_mode*.lua`, `monster.lua`, `drone_fight.lua`, `prophunt_server.lua` | 15–38 | `OnDamage` para transformar víctimas, `OnTick` con limitación por `ai_max`, limpieza en `OnScriptUnload`, timers de muerte | Dependen de eventos y `get_var`/`player_alive` de SAPP |
| `offsets.lua` | 172 | **Tabla de verify**: `unit_next_weap_obj_id = readident(m_unit+0x2F8 + slot*4)`, `unit_primary_weap_obj_id`, `weap_struct+0x2C2` (chambering), `exchange_weapon = read_bit(local_player+172,14)` | Es solo referencia de offsets; confirmados por `INVESTIGACION_MASTER.md` §3 |
| `mapcycle.lua`, `next_game.lua`, `halo_ring.lua`, `forkball.lua`, `headhunter.lua`, `hideandseek.lua`, `oddball.lua`, `ctf_ffa.lua`, `best_lap.lua`, `dialog.lua`, `boost.lua`, `dynamic_sun.lua`, `forklift.lua`, `walk_on_vehicles.lua`, `vehicle_destroy.lua`, `mine_removal.lua`, `armors.lua`, `drop_weapon.lua`, `strafing.lua`, `teabag.lua`, `recall.lua`, `race_desync_fix.lua`, `map_download.lua` | 0.5–34 | Patrones de reset y de detección de vehículo; poco especifico para bots | Todos SAPP/Chimera |

### 1.2 Lo que realmente se puede rescatar

1. `weapon_object_indices` en `+0x2F8` y `current_weapon_index`: **ya lo tenemos** en
   `bots.get_unit_data().weapon` y `bots.get_anim_state().weapon_index`.
2. Inventario por slot y "cambiar de arma" = escribir `current_weapon_index` o el next-weapon
   handle; **`bots.*` no lo expone** (ver §2.3).
3. Asiento del unit: `unit_states` 26/27 y `vehicle_seat_index`: **ya lo tenemos** como
   `bots.get_unit_data().seat_index`.
4. vehículo padre: `object.parent_object_index` (`+0x11C`): **ya lo tenemos** como
   `bots.get_unit_data().vehicle`, pero **no** en `opence.get_entities()`.
5. Histeresis con contador (`TIMERS[i]`) y cooldown de reintento: patrón puro Lua, portable.
6. Limpieza de estado en `OnGameEnd` / `OnScriptUnload`: portable como `on_disable()` y
   `on_map_load()`.

---

## 2. API real del VM actual

### 2.1 Tabla `bots` (30 funciones, `opence_bots_lua.cpp:772-806`)

| Función | Devuelve | Uso para los masters |
|---|---|---|
| `count()`, `set_count(n)`, `spawn()`, `start_coroutine(fn)`, `wait_ticks(n)` | número / — | control de población y scheduler (ya probado, §58) |
| `get_pos(handle)` | `x,y,z` o `nil` | seguimiento y distancias |
| `set_goal(bot_index,x,y,z,override_combat)` | — | **expira en 300 ticks (10 s)**: hay que re-enviarla al menos cada ~5 s; el 5.º argumento `true` la hace prioritaria sobre el combate (§48) |
| `get_players()` | array `{index, machine, team, unit, human}` | `human == true` identifica al jugador local; `index` es el datum, no garantiza slot 0 en campaña |
| `spawn_object(type,name,x,y,z)` | handle o `nil` | crea objetos; **no equipa** |
| `say(msg)`, `log(msg)` | — | consola / DebugView |
| `read_u8/u16/u32/f32(addr)`, `write_u8/...` | valor | requiere **dirección**, no handle; inútil sin `get_unit_data`地址 |
| `get_unit_data(handle)` | `{x,y,z,vx,vy,vz,health,shield,team,vehicle,weapon,seat_index,anim_state}` | base de los tres masters; `vehicle`/`seat_index` detectan embarque |
| `set_unit_pos(handle,x,y,z)`, `set_unit_health(handle,shield,health)` | — | rescate y reagrupación (§73/§79) |
| `get_anim_state(handle)` | `{anim, weapon_index}` | detectar transición enter/exit (26/27 en la tabla de aLTis) |
| `set_anim_state(handle,anim)` | — | forzar animación (usar con mucho cuidado) |
| `get_scenario_info()` | `{type="sp"|"mp", campaign=bool}` | **sin guarda de mapa cargado**: no llamar durante la carga (§158B) |
| `set_bot_team(slot,team)` | — | `team = -1` **restaura el equipo previo guardado** (§158M), no "balancear" |

### 2.2 Tabla `opence` (15 funciones, `opence_lua_bridge.cpp:957-971`)

| Función | Devuelve | Guarda actual |
|---|---|---|
| `raycast_solid(x1,y1,z1,x2,y2,z2)` | `hit,hx,hy,hz,nx,ny,nz,dist` (máscara `0x3`, solo sólidos) | `MapReady()` → sin impacto |
| `get_map_name()` | nombre corto del mapa (`c20`, `bloodgulch`) o `""` | cache header válido |
| `get_entities()` | array `{slot,id,handle,kind,x,y,z,vx,vy,vz,yaw,team,in_combat,stuck}`, `kind` 0 biped / 1 vehicle / 2 weapon, máx. 256 | `MapReady()` → tabla vacía |
| `set_bot_nav_goal`, `clear_bot_nav_goal`, `get_nav_version`, `get_collisions` | — | `MapReady()` |
| `forge_list/forge_spawn/forge_delete/forge_set_transform/forge_get_tags/forge_touch/forge_paths/forge_clear` | — | `MapReady()` (§158B) |

Callbacks disponibles: `on_map_load(map_name)` (diferido a un tick real, §158D), `on_tick(tick)`
(y `on_tick_coroutines` en `example_tactics.lua`), `on_bot_think(bot_index, player_slot, unit_handle)`
(puede devolver tabla `{move_x,move_y,yaw,pitch,fire,jump,action}`), `on_disable()` al apagar un
script desde F8 (§61), y los botones F8 `opence_nav_save` / `opence_forge_export` /
`opence_forge_import`.

### 2.3 Lo que los scripts de `Halo_CE-master` asumen y NO existe aquí

| API asumida | Alternativa real |
|---|---|
| `register_callback(cb["EVENT_TICK"], "OnTick")` | Definir global `on_tick(tick)`; **una sola** por VM |
| `api_version`, `OnScriptLoad/Unload` | `on_map_load` / `on_disable` |
| `execute_command("ammo …")`, `assign_weapon`, `drop_weapon` | **No existe**. C++ `GiveWeaponToUnit` / `object_delete`; Lua solo `spawn_object` |
| `exit_vehicle(i)` | **No existe**. C++ `unit_control` + `vehicle_seat_index` |
| `timer(ms, fn, ...)` | `bots.spawn(fn)` + `bots.wait_ticks(n)` (n en ticks, 30/s) |
| `get_object_memory(handle)`, `read_dword(addr)`, `write_bit` | `bots.get_unit_data(handle)` / `bots.read_*` **solo con dirección**; no hay `handle → address` |
| `sig_scan`, `safe_write`, `get_var`, `player_alive` | Prohibido / inexistente |
| `GetName(object)`, `lookup_tag(group,path)` | `opence.forge_get_tags(group)` (solo paths del mapa) |
| `OnObjectSpawn`, `OnDamage`, `OnVehicleExit` | Solo `on_bot_think` + polling en `on_tick` |

### 2.4 Consultas mínimas que faltan (documentar, NO implementar en esta fase)

Para cubrir los requisitos 1–3 con scripts Lua se necesitan **cuatro** additions pequeñas en C++:

1. `opence.map_ready()` → `Map::IsMapLoaded()` (la guarda exacta de §158B). Evita depender de
   `get_map_name() ~= ""` como proxy.
2. `bots.get_weapon_info(weapon_handle)` → `{definition, tag_path, rounds_loaded,
   rounds_loaded_maximum, heat, overheated}` (offsets verificados en §3: `weap+0x2B0` magazines,
   `+0x23C` heat, flags `+0x22C`).
3. `bots.get_inventory(unit_handle)` → array de los 4 handles de `unit+0x2F8`, `current_index`,
   `grenade_counts`, y `bots.equip_weapon(unit_handle, weapon_handle, slot)` /
   `bots.drop_weapon(unit_handle, slot)` usando el mismo camino seguro de `GiveWeaponToUnit`.
4. Extender `opence.get_entities()` con `parent` (handle del `parent_object_index`) y `definition`
   (handle/path del tag), para identificar armas sueltas y contar ocupantes de un vehículo.

Con esas cuatro, el 100 % de la lógica decisoria puede vivir en Lua y C++ sigue siendo dueño de
escribir el datum. **Sin ellas**, los scripts maestros solo pueden implementar formación,
cobertura, timers y limpieza; el cambio de arma y el pickup reales deben delegarse a los botones F8
existentes (`Apply Loadout Now`, §157).

---

## 3. Decisión de arquitectura: 3 scripts maestros + dispatcher

### 3.1 Por qué 3 y no 2

Un solo script sería frágil (un error en cualquier dominio tumba todo); dos mezclan vehículos con
combate, que tienen **cooldowns y objetivos distintos** y son la fuente más común de bucles
(vehículo lleno → el bot sigue corriendo hacia él). Tres dominios con un guard común dan:
aislamiento de fallos, un único punto de limpieza y orden determinista.

### 3.2 Orden de carga y responsabilidades

Los archivos se descubren por `FindFirstFileA` en orden alfabético (`LoadScripts()`), y las
funciones globales se sobrescriben en ese orden. Por eso el **guard** (prefijo `0_`) se carga
primero y es el único que define los callbacks:

| Orden | Archivo | Responsabilidad | Define callbacks globales |
|---|---|---|---|
| 1 | `0_forge_guard_master.lua` | Registro de módulos, `map_ready()` gate, `human` resolution, tabla de cooldowns/blacklists por slot, limpieza en `on_disable`, **despacho** a los otros dos | **Sí**: `on_map_load`, `on_tick`, `on_bot_think`, `on_disable` |
| 2 | `1_forge_combat_master.lua` | Selección de arma según distancia, munición/calor, ráfagas, granadas, fuego amigo; expone `RegisterCombat(fn)` | No |
| 3 | `2_forge_squad_master.lua` | Embarque/plazas/liberación, recogida de armas del suelo con blacklist, formación/cobertura, rescate anti-stuck; expone `RegisterSquad(fn)` | No |

El guard llama, dentro de `on_tick`, a `for _,fn in ipairs(modules.combat.tick) do fn(tick) end` y
lo mismo para `squad`, y en `on_bot_think` a los manejadores registrados. Así **no hay dos scripts
escribiendo la misma meta ni el mismo `on_tick`**. Regla adicional: *los dos dominios no pueden
llamar a `bots.set_goal` para el mismo slot en el mismo tick*: el guard arbitra prioridad
(vehículo/pickup > formación > combate, salvo `override_combat`).

### 3.3 Mapa de requisitos → guiones

| Requisito | Dueño | Datos usados | Acción |
|---|---|---|---|
| 1. Alternancia de armas al spawn/en combate | `1_forge_combat_master` | `bots.get_inventory`, `get_weapon_info`, `get_anim_state`, distancia al enemigo | elegir índice; `bots.equip_weapon` (nueva API) con **cooldown por slot ≥ 60 ticks** y **histeresis** (no cambiar si el arma elegida lleva < 30 ticks equipada) |
| 2. Embarque y liberación sin bucles | `2_forge_squad_master` | `bots.get_unit_data(v).vehicle/.seat_index`, `opence.get_entities()` filtrando `kind==1` y bipeds con `parent==vehículo` | asignar plaza libre por orden de slot; marcar vehículo `claimed` con `busy_until = tick + 90`; cuando no queden plazas o el vehículo desaparece/aleja > 25 u, `bots.clear_goal(slot)` y **bloquear ese vehículo para ese bot 300 ticks** (blacklist) |
| 3. Pickup sin atascos | `2_forge_squad_master` | `opence.get_entities()` `kind==2`, posición, `definition`, `bots.get_weapon_info` | distancia máx. 30 u, valor de arma vs. mejor inventario, munición < 25 % ⇒ aceptar; a < 3 u fijar `action` en `on_bot_think` 3 ticks; si en 75 ticks no se equipa ⇒ blacklist `handle → tick+300`, liberar meta |
| 4. Mejoras de bajo riesgo | ambos | `opence.get_collisions`, `get_nav_version`, `raycast_solid` | coyuntura: strafe corto con `move_x/move_y` cuando `stuck`; cobertura: waypoint de `opence.set_bot_nav_goal`; limpieza: `on_disable` + `on_map_load` resetean tablas |
| 5. Arranque seguro | `0_forge_guard_master` | `opence.map_ready()`, `get_map_name()~=""`, `bots.get_players()`, `get_unit_data(unit)` | ver §4 |

---

## 4. Puntos exactos de guarda de seguridad

**Todas las funciones de los masters deben pasar por estas compuertas, en este orden:**

1. **Mapa cargado**: `if not opence.map_ready() or opence.get_map_name() == "" then return end`.
   Es la lección de §158B/§158C: el mod corre *dentro* del bucle de objetos del motor y cualquier
   lectura de pools/entidades durante la carga puede tumbar el juego en `0x4FBD24`.
   Hoy, sin `map_ready()`, usar `get_map_name() ~= ""` **y** no llamar a `bots.get_scenario_info()`.
2. **Humano válido**: resolver `human` por `p.human == true` en `bots.get_players()` (§158L),
   nunca por equipo ni por `machine == 0`. Validar `human.unit ~= 0` y
   `bots.get_unit_data(human.unit) ~= nil`. Si no hay humano, no hay meta.
3. **Bots válidos**: para cada slot, `bots.get_unit_data(unit)` debe devolver tabla con
   `health > 0` y `shield/health` finitos; si `nil`, limpiar cooldowns/blacklist de ese slot y
   seguir. En campaña los bots pueden ser unidades puras (§70/§75): usar `opence.get_entities()`
   `kind==0` con `slot` como respaldo.
4. **Exclusión del humano**: jamás escribir `bots.set_goal`, `set_bot_team`, `set_unit_pos`,
   `set_unit_health`, `set_anim_state` ni `opence.set_bot_nav_goal` sobre `human.unit` ni sobre el
   `unit` de un jugador con `p.human`. El sensor C++ ya tiene el *hard gate* (§157); Lua debe
   replicarlo.
5. **Cooldowns**: por slot y por dominio, con tick de juego (`on_tick(tick)`), nunca `os.clock()`.
   Valores propuestos: cambio de arma 60 t, granada 180 t, equipar intento 75 t,
   blacklist de vehículo/arma 300 t, re-evaluación de formación 15 t (igual que la caché de path
   del §49), rescate 90 t.
6. **Limpieza**: en `on_disable()` y en `on_map_load()` el guard vacía
   `goals/claims/cooldowns/blacklists/version`, cancela coroutines propias y desactiva metas
   (`bots.set_goal(..., false)` o `set_bot_team(slot, -1)` para devolver equipos, §158M). Un bot
   muerto o fuera de rango no debe dejar `claimed` ni meta pendiente.
7. **No escribir lo que ya escribe el motor**: los scripts no tocan `primary_trigger`,
   `control_flags`, `throttle`, `weapon_object_indices` directamente; el cerebro `bots.c` y
   `CampaignControlTick` (§149–§157) siguen siendo dueños del control. Lua solo entrega
   `set_goal`, banderas de `on_bot_think` y nav goals.
8. **Persistencia `[ON]` segura**: los scripts arrancan `OFF` (§46); el guard guarda el estado en
   una tabla local y solo se activa cuando `map_ready()`. Un `Reload()` (F9) recarga el VM y
   dispara `on_map_load` diferido (§158D); la tabla de módulos se reconstruye ahí, no antes.
9. **Stack de Lua**: cualquier全局 auxiliar que se llame desde C++ debe restaurar la pila
   (`lua_settop`, lección §47); en Lua puro, evitar definir dos veces la misma global.

---

## 5. Riesgos observados en los scripts actuales de `C:\HALOCE\bots\scripts\`

| Hallazgo | Evidencia | Consecuencia |
|---|---|---|
| Redefinición de callbacks | `zombie_horde_hunt.lua` define `on_tick` en línea 33 y otra vez en 95; `example_tactics.lua` en 33 y 77 | La segunda definición gana; la primera lógica muere silenciosamente |
| Múltiples scripts con el mismo global | 9 scripts definen `on_tick`/`on_map_load`/`on_bot_think` | Solo el último cargado (alfabético) ejecuta; el resto parece "no hacer nada" |
| `bots.set_bot_team(slot, -1)` | `infection_alpha.lua`, `squad_hold_position.lua`, `vip_escort.lua`, `zombie_horde_hunt.lua` | Antes de §158M balanceaba; ahora restaura equipo guardado: **verificar que es lo que quieren esos scripts** |
| Metas que expiran | `bots.set_goal` fija `until_tick = tick+300` | Los scripts que solo fijan la meta en `on_map_load` dejan de guiar a los bots a los 10 s |
| `bots.get_scenario_info()` sin guarda | `opence_bots_lua.cpp:589` lee `Scenario()` directo | No llamar durante carga; §158B demostró que el escenario puede ser el del mapa anterior |
| Correlación slot vs. datum | `bots.get_players()` devuelve `index` (datum), no slot garantizado en campaña | Usar `bot_index` del `on_bot_think` para las metas, no `p.index` |

---

## 6. Candados de preservación (para la futura implementación)

- No tocar `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp`,
  `bots\donor_maps\`, ni la física/combate/sensor/loadouts de §149–§157.
- No desactivar `forge_core.lua` ni `auto_nav_forge.lua`: el guard debe convivir con
  `opence_nav_save` / `opence_forge_export` / `opence_forge_import` de F8.
- No ejecutar el juego ni tomar capturas desde el agente; solo compile/deploy con backup.
- Las cuatro consultas mínimas de §2.4 son **aditivas** y deben ir en `opence_lua_bridge.cpp` /
  `opence_bots_lua.cpp` con `MapReady()` y validación de handle/salt, sin tocar los offsets del
  motor.

---

## 7. Plan listo para construir (uno por uno)

1. **Paso 0 (API mínima, otro ciclo):** añadir `opence.map_ready()` y los tres getters de
   §2.4; compilar Release|Win32 y verificar 0 errores.
2. **Paso 1:** `0_forge_guard_master.lua` — dispatcher, gate de mapa, humano, tablas de estado,
   `on_disable`, limpieza. Probar con un solo script hijo vacío.
3. **Paso 2:** `1_forge_combat_master.lua` — selección de arma por distancia/munción/calor con cooldown;
   registrar `RegisterCombat`.
4. **Paso 3:** `2_forge_squad_master.lua` — asientos con `claimed`/blacklist, pickup con
   timer/timeout, formación y rescate; registrar `RegisterSquad`.
5. **Paso 4:** migración de los scripts actuales (`bodyguard_follow_me`, `zombie_horde_hunt`,
   `vehicle_gunner_magnet`, `squad_ai_sync`, `squad_hold_position`, `vip_escort`,
   `infection_alpha`) a manejadores registrados, dejando los antiguos `[OFF]` por si acaso.
6. **Paso 5:** prueba del usuario (host LAN + Multiclient), con `opence_crash_hunt.log` y
   `opence_bots_campaign.log`; el agente no ejecuta el juego.

---

## 8. Fuentes

- `Halo_CE-master/README.md`, raíz y `Old Scripts/`: `aa.lua`, `squads.lua`, `sprinting.lua`,
  `rider_ejection.lua`, `vehicle_health.lua`, `fake_forge.lua`, `drop_weapon.lua`, `offsets.lua`,
  `Old Scripts/ai_sync.lua`, `Old Scripts/veh_weapon.lua`, `Old Scripts/zombie_mode*.lua`.
- `INVESTIGACION_MASTER.md` §1–§6; `AGENTS.md` §46, §48, §58, §61, §70–§75, §149–§158H.
- `opence_bots_lua.cpp` (`RegisterApi`, `OnTick`, `OnBotThink`, `ProcessPendingMapLoad`,
  `SetScriptEnabled`, `BotSetGoal`, `BotGetPlayers`, `BotGetUnitData`).
- `opence_lua_bridge.cpp` (`RegisterApi`, `MapReady`).
- `C:\HALOCE\bots\scripts\*.lua` (inventario de callbacks y colisiones).
