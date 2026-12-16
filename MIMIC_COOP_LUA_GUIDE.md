# MIMIC_COOP_LUA_GUIDE.md — Guía técnica: portar técnicas de `mimic` y `coop-evolved` a OpenSauce Bots

> Sesión dic 2026. Auditoría de solo lectura de:
> - `mimic-main\` (Sledmine/mimic) — Events and AI Synchronization for Halo CE (SAPP/Balltze + Lua).
> - `coop-evolved-main\` (Sledmine/coop-evolved) — Adaptación co-op 16 jugadores de las 10 campañas SP.
>
> Regla de aislamiento: este documento no toca ningún `.cpp/.hpp/.c/.h/.props` (DeepSeek compila
> `opence_bots_lua.*` y `opence_bots_vehicles.*` en paralelo). Solo lectura + este `.md`.

---

## 1. Qué es cada repositorio (resumen de arquitectura)

### 1.1 Mimic (sincronización AI/objetos/eventos)
Modelo **servidor autoritativo → clientes puppets** sobre el canal de mensajes de texto de SAPP
(`rprint` = canal rcon reutilizado). Todo viaja como **paquetes de texto CSV con prefijo `@`**:

| Paquete | Contenido | Fuente (`mimic\core.lua`) |
|---|---|---|
| `@u` | syncedIndex, x,y,z (floats `string.pack("f")` → hex), **animationTagIndex, animationIndex, animationFrame**, yaw, pitch, roll | `updateObjectPacket` |
| `@o` | syncedIndex, 8 × regionPermutation, camo, **parentObjectSyncedIndex + parentSeatIndex**, team, nameIndex | `unitPropertiesPacket` |
| `@b` | syncedIndex, **firstWeaponObjectSyncedIndex**, secondWeapon, flashlight, isApparentlyDead | `bipedPropertiesPacket` |
| `@c` | syncedIndex, 4 colores A-D (upper) + shaderPermutationIndex | `objectColorPacket` |
| `@i` | syncedIndex, nameIndex (ítems con nombre) | `updateItemPacket` |
| `@<hash>` | llamada HSC transpilada: hash de función + args normalizados (nombre de objeto → índice, ruta de tag → handle) | `hscPacket` |
| `sync_<hsc>` | comandos forzados (`sync_switch_bsp N`, `sync_camera_set ...`, `sync_device_set_power ...`) | `mimic_server.lua` |

Ciclo servidor (`mimic_server.lua`):
1. `OnMapLoad`: si el scenario tiene `encounterPaletteCount > 0` → activa sync de AI + proyectiles
   server-side (`allowClientSideWeaponProjectiles = 0`) + sistema de ítems override.
   Desactiva **feign death** en todos los biped tags (`disableBipedsFeignDeathChance`).
2. `OnPlayerJoin`: 3 timers diferidos (`startSyncingAfterMillisecs = 2500`): core state (BSP +
   `disable_biped_collision`), estado de device machines y registro del **timer de sync por jugador**.
3. **Intervalo por jugador con compensación de ping**: `interval = ping + 16`; clamp
   `[syncEveryMillisecs=33 .. maximumSyncInterval=167]` ms. Cada tick del timer corre `SyncUpdate`.
4. `SyncUpdate` (2 pasadas sobre los objetos de la tabla de red, `getObjectIdBySyncedIndex`):
   - Pasada A (delta-driven): compara con `lastObjectStatePerPlayer[playerIndex][syncedIndex]`
     y **solo envía lo que cambió** (permutaciones de región, arma, camo, color, nombre de ítem).
   - Pasada B (posición): para cada unidad sincronizable, culling por
     **distancia (`syncDistance = 80` wu)** + test **"el jugador lo está mirando"**
     (`objectIsLookingAt`, radios 0.75/15) → si pasa, manda `@u`. Durante **cinemáticas se fuerza
     el sync** (objetos lejos del jugador pero cerca de la cámara). Si el jugador está en vehículo
     se culea contra el vehículo, no contra el biped.
5. `OnTick`: detecta **cambio de BSP** (byte en `0x40002CD8` del server) → broadcast
   `sync_switch_bsp`; compara power/position de **device machines con nombre**
   (`device_set_power/position`) → broadcast; respawnea jugadores stuck fuera del mapa
   (`delete_object` del biped).

Ciclo cliente (`mimic\main.lua`):
- `OnPacket` (hook de `balltze.event.rconMessage`) parsea y aplica los paquetes:
  - `@u` → **`ai_erase_all` la primera vez** (borra la copia local de la AI), luego
    `core.virtualizeObject` (`isGhost=false`, `isNotDamageable=true`) y `core.updateObject`:
    escribe x/y/z, `zVel = 0`, rotación, y **para bipeds reescribe `animationTagId`, `animation`,
    `animationFrame`** → así el biped puppet se anima idéntico al del servidor.
  - `@o` → permutaciones, camo (+`camoScale=1`), team, nameIndex + re-registro en
    `scenario.objectNames`, y `unitEnterVehicle(objectId, parentObjectId, seat)` si viene parented.
  - `@b` → arma(s): resuelve el objeto por syncedIndex, exige `isNull(weapon.playerId)`, escribe
    `firstWeaponObjectId` + `weapon.isOutSideMap=false`, `isInInventory=true`.
  - `@c`/`@i` → colores y nombre de ítem.
  - `@<hash>` / `sync_*` → `engine.hsc.executeScript(comando)` (incluye desbloqueo de cámara
    cinemática con `object_pvs_set_camera <punto>` tras cada `camera_set`).
- `script.continuous` cada 30 ticks: `eraseNotServerControlledObjects()` — borra del cliente los
  objetos **localOnly no player-owned** que nunca fueron networked (evita duplicados de AI y de
  cinemáticas). Lleva un set `previouslyNetworkedObjects` para no borrar puppets legítimos.
- Items: `dynamicallyControlNetworkItems` (keep-alive vía `lastUpdateTick` = tick count; los
  **objetos con nombre nunca despawnean**; si se supera `maximumNetworkItems = 180` solo se
  mantienen los ítems a `< 10` wu de un jugador; armas vacías (`age >= 1`) se retiran) y
  `dynamicallySpawnScenarioItems` (re-crea los ítems del scenario sin nombre cuando un jugador se
  acerca, leyendo `scenario.weapons/equipment` + paletas + `engine.gameState.createObject`).
- Patch server: `itemCollectionThresholdAddress 0x45adb1` → 15 s (evita que el motor despawnee
  ítems de red antes de tiempo).

### 1.2 Coop-evolved (campaña SP → multiplayer 16 jugadores)
- **Escenario retipado a `multiplayer`** (script offline `fixMultiplayerIssues.lua` / tag editor):
  recalcula el **team de cada encounter** a partir de la paleta de actores → `default_by_unit`
  para equipos aliados (human/sentinel/player) y teams de unidad para covenant/flood.
- **Sistema de spawn reescrito** (`coop.lua`): los `spawnLocationList` del scenario se
  **reposicionan en runtime** sobre un jugador vivo candidato (`isRespawnCandidate`: on ground,
  dentro del mapa, a más de 1 wu de cualquier vehículo); `findNewSpawn` se llama en muerte de
  jugador, salida de jugador y **cambio de BSP** (continuous thread). `enableSpawn` pone
  `type = 12` en los spawns; `updateSpawn` escribe x/y (+0.3/+0.6 de z) en **todas** las entradas.
- **Votos/ready**: cuenta atrás de `remainingVotes` por join/leave, evento rcon `Ready`,
  `getRequiredVotes` (todos si ≤5, mitad si más).
- **Biped por jugador**: `OnObjectSpawn` del servidor devuelve `(true, customTagId)` para
  sustituir el tag del biped del jugador al spawnear (`CustomPlayerBipeds`); armas iniciales por
  mapa (`starterWeapons`, con `(true, weaponTagId)` o `false` para spawnear sin arma).
- **Script de nivel transpilado**: `hscToLua.lua` (transpilador HSC→Lua con LPEG) genera
  `modules\levels\a10.lua` etc. (globals → locals Lua, scripts → threads con `sleep`);
  `StartCoop` hace `require "levels." .. levelName`; `hsc.addMiddleWare` intercepta **cada llamada
  HSC marcada `isSynchronizable`** en `hscDoc` y la convierte en paquete broadcast (solo si el
  primer arg no es un biped de jugador — evita duplicar objetos).
- **Coop start**: cámara de intro forzada (`camera_control 1` + `camera_set <map>_start 0`),
  quita fade-in, `st <player> red` para alinear teams con la AI, bloqueo de cambio de team
  (`block_tc 1`), `mostRecentDamagerPlayer = null` en cada biped de jugador (fuerza atribución de
  daño a "guardians"/AI y evita kills fantasma del equipo).
- **HUD swap** (`swapHUDElements`): rebind de `newHudInterfaces` del biped tag del jugador,
  grenade HUDs frag/plasma, weapon HUDs y hud digits desde rutas convencionales
  `<dir_biped>\unit|frag|plasma|weapons\<nombre>|digits`; `swapFirstPerson` rebind de
  `globals.firstPersonInterface` con `<biped>_fp`.
- **Scheduler de scripts** (`script.lua`): coroutines propias con `sleep(ticks)`,
  `sleep(condFn)` (hasta que una condición sea cierta), `script.continuous`, `script.poll()`,
  `wake`, cleanup por mapa. Es **Lua puro** — portadle directo.

---

## 2. Técnicas portables a nuestros scripts `C:\HALOCE\bots\scripts\*.lua`

> Nota: esa carpeta aún no existe; los scripts de bots vivirán ahí sobre el motor Lua embebido
> `opence_bots_lua.*` (en compilación por DeepSeek). Lo siguiente es el backlog de técnicas con
> su origen exacto.

1. **Paquetes delta con prefijo + CSV** (`@u,@o,@b,@c,@i`): copiar el formato y la disciplina
   "64 bytes máximo por paquete" (`assert(#packet <= 64)`). En nuestro netcode C++ los mandamos
   por un canal binario propio (ver §4), pero el *set de campos* es el que hay que replicar:
   posición+rotación+**animación (tag,index,frame)** / propiedades de unidad / armas / colores.
2. **Sync dirigido por cambio (dirty flags)**: `unitPropertiesShouldBeSynced` compara una lista
   cerrada de propiedades (`regionPermutation1..8`, `parentObjectId`, `parentSeatIndex`;
   `isCamoActive`, `firstWeaponObjectId`, `secondWeaponObjectId`, `flashlight`) contra el último
   estado por jugador. Es la diferencia entre 500 paquetes/s y ~20. Estado por
   `[playerIndex][syncedIndex]`, reseteado en join y cambio de mapa.
3. **Culling de sync**: distancia 80 wu + test look-at (producto vectorial cámara→objetivo con
   magnetismo escalado por distancia, `core.objectIsLookingAt`) + override total durante
   cinemáticas + culeo contra el vehículo del jugador. Para nuestros bots: sincronizar el bot
   al jugador humano más cercano **o** al que lo tiene en mira, y siempre durante cinemáticas.
4. **Intervalo por jugador con ping**: `interval = clamp(ping + 16, 33, 167)`. Nuestros bots ya
   se inyectan por tick de servidor; si añadimos canales de estado a clientes, esto es el
   presupuesto por cliente.
5. **Virtualización del puppet** (`virtualizeObject`/`updateObject`): en cliente, el biped puppet
   recibe `isGhost=false`, `isNotDamageable=true`, `zVel=0` y **nunca** se actualiza si
   `isOutSideMap` o `isApparentlyDead` (evita lag y cadáveres que se levantan).
6. **Animación perfecta** = `animationTagIndex + animationIndex + animationFrame + yaw/pitch/roll`
   del objeto servidor. Es la técnica nº1 que nos falta: nuestro `s_player_action` retail mueve
   al bot, pero no garantiza la misma animación en el cliente si el bot no es jugador real allí.
7. **Limpieza del lado cliente**: `eraseNotServerControlledObjects` + `ai_erase_all` inicial.
   En nuestro caso: los bots solo existen en el servidor (listen/integrado o dedicado); los
   clientes reciben el datum vía msg 23 — cualquier biped AI local sobrante debe borrarse.
8. **Presupuesto de ítems para Firefight/campaña**: `maximumNetworkItems=180`, keep-alive por
   `lastUpdateTick`, ítems con nombre protegidos, respawn por proximidad (10 wu) desde las
   paletas del scenario, umbral de despawn del motor a 15 s. Directamente aplicable al hito 4B
   (ya guardamos `item_collection` en `opence_bots_map.*`).
9. **Vehículos**: coordenadas **absolutas** (`getAbsoluteObjectCoordinates`) para el paquete,
   y entrada en vehículo por `unitEnterVehicle(unit, vehicle, seat)` + sync de
   `parentObjectId/parentSeatIndex` solo para no-vehículos (los vehículos no se parentean).
   Conecta con el hito 4C (vehículos/artilleros).
10. **Device machines con nombre**: detectar spawn (evento object spawn, clase `mach`), y en
    `OnTick` comparar `device.powerGroupIndex/positionGroupIndex` → `device_set_power/position`.
11. **Eventos HSC transpilados**: para mapas de campaña, portar el middleware: cualquier función
    HSC `isSynchronizable` invocada desde el script del servidor se serializa (nombre→índice de
    objeto, ruta→handle de tag, `@hash` + args) y se ejecuta en clientes con `hsc_execute`.
    Nuestros scripts de campaña/Firefight pueden usar el mismo contrato.
12. **Spawn dinámico de campaña** (`coop.lua`): `findNewSpawn` en muerte/salida/cambio de BSP,
    candidatos (on ground, in-map, lejos de vehículos 1 wu), reescritura completa de
    `spawnLocationList` con z+0.3. Para mapas de campaña con bots: los bots pueden usar el mismo
    punto de respawn que los humanos.
13. **Equipos y atribución de daño**: en co-op forzar `st <p> red` y
    `mostRecentDamagerPlayer = null` (evita "traiciones"/créditos fantasma). Es el espejo de
    nuestro fix §2I/§2K (`team_index = NONE` en FFA) — en co-op el patrón correcto es el de
    coop-evolved: players y AI en el mismo lado (default_by_unit = red = 0), enemigos covenant.
14. **Disable feign death + player collision** al cargar el mapa (edit de tags de bipeds,
    `feignDeathChance=0`) y `disable_biped_collision` a clientes — coherente con bots puppets.
15. **Votos/ready + cámara de intro** para empezar la partida de campaña cuando todos están listos.

---

## 3. Bindings extra recomendados para la tabla `bots` (`opence_bots_lua.cpp`)

Mapeados 1:1 con lo que los scripts de mimic/coop-evolved necesitan (todo ya es accesible desde
nuestro puente BlamLib/`opence_bots_runtime.cpp`/`opence_bots_tags.cpp`):

**Objetos / mundo**
- `bots.object_get(datum) -> table` (x/y/z, yaw/pitch/roll, class, flags: `isOutSideMap`,
  `isApparentlyDead`, `isGhost`, health, parent/seat, playerId, nameIndex, team, animation
  tag/index/frame, regionPermutation1..8, camo) — equivale a `blam.object/unit/biped/weapon`.
- `bots.object_set_transform(datum, x, y, z, yaw, pitch, roll)` (+ `zVel = 0` interno).
- `bots.object_set_animation(datum, animTagIndex, animIndex, animFrame)` — pieza clave del sync.
- `bots.object_set_flags(datum, {ghost=, notDamageable=, outsideMap=, camo=, flashlight=})`.
- `bots.object_set_parent(datum, parentDatum, seatIndex)` / `bots.object_get_parent(datum)`.
- `bots.object_set_weapon(datum, weaponDatum)` (+ flags de arma `isInInventory/isOutSideMap`).
- `bots.object_set_colors(datum, {a,b,c,d}, shaderPermutationIndex)` y `region_permutations`.
- `bots.object_set_name_index(datum, nameIndex)` (+ registro en `scenario.objectNames`).
- `bots.get_absolute_coordinates(datum) -> x,y,z` (padres anidados).
- `bots.object_delete(datum)` y `bots.spawn_object(tagClass4CC, tagPath, x, y, z, yaw?, pitch?)`
  → `engine.gameState.createObject` (route a `object_new` del motor que ya usamos en 4B).
- `bots.object_exists(datum)` / `bots.iterate_objects(mask) -> iterator de datums`.

**Tabla de red / índices sincronizados**
- `bots.synced_index_from_datum(datum) -> index?` y `bots.datum_from_synced_index(index)` —
  equivalente a `blam.getObjectIdBySyncedIndex` / `getSyncedIndexByObjectId` (loop 0..maximum).
- `bots.network_objects_count()`, `bipeds_max = blam.MAXIMUM_OBJECTS`.

**Tags / scenario**
- `bots.tag_find(path, class4CC) -> handle?` / `bots.tag_path(handle) -> path, class`.
- `bots.scenario_object_names() -> {name...}` y `bots.object_name_index_by_name(name)`.
- `bots.spawn_locations() -> table` + `bots.spawn_locations_write(table)` (lectura/escritura del
  bloque `spawnLocationList`, z+0.3, `type = 12`) — base del port del sistema de spawn.
- `bots.scenario_weapons()/equipment()/palettes()` (ya tenemos `item_collection` en 4B) para el
  respawn dinámico de ítems.
- `bots.device_get_groups(datum) -> power, position` / `bots.device_set_power/position(name, v)`.

**Jugadores / partida**
- `bots.player_count()`, `bots.player_present(i)`, `bots.player_ping(i)`, `bots.player_unit(i)`.
- `bots.game_difficulty()`, `bots.game_safe_to_save()`, `bots.game_is_cooperative()`.
- `bots.cinematic_in_progress()` (para el override de culling).
- `bots.bsp_index()` (lectura del índice de BSP actual; detectar cambio → evento Lua).

**Red / eventos**
- `bots.net_send(playerIndexOrNil, message)` → nuestro canal (ver §4); `nil` = broadcast.
- `bots.hsc_execute(scriptString)` → ejecuta comando HSC/consola en el motor
  (`console_process_command 0x4C9DC0` o la ruta HSC del motor) — para `camera_set`,
  `ai_erase_all`, `device_set_*`, `object_create*`, `switch_bsp`...
- `bots.on_tick(fn)`, `bots.on_map_load(fn)`, `bots.on_player_join/leave/death(fn)`,
  `bots.on_object_spawn(fn)`, `bots.on_packet(fn)` — registro de callbacks desde Lua.
- **Scheduler de coroutines**: portar el patrón de `script.lua` (`sleep(ticks)`, `sleep(condFn)`,
  `continuous`, `poll`, `cleanup`); se puede hacer 100 % en Lua dentro del estado embebido,
  con `bots.on_tick` llamando `script.poll()`.

---

## 4. Qué añadir al netcode C++ (`opence_bots_net.cpp`) para sync perfecto

1. **Canal de estado bot→clientes tipo mimic.** Hoy los bots viajan como jugadores del roster
   (`s_player_action` retail por tick). Eso sincroniza *control*, no *estado*. Añadir un mensaje
   binario propio (mismo mecanismo de definición que `BroadcastPlayerAdded` 0x4E4FC0 usa, o una
   nueva clase en la tabla de mensajes `0x6349C0`) con el payload `@u + @o + @b` compactado:
   `{datum, x, y, z, yaw, pitch, roll, animTagIndex, animIndex, animFrame, weaponSyncedIndex,
   flags(camo/flashlight/apparentlyDead), team, regionPerms...}`. Envío **delta** (dirty flags)
   + posición a `33..167 ms` según ping del destino, con culling 80 wu/look-at/cinemática.
2. **Aplicación en cliente**: extender `UpdateForClient`/`opence_bots_runtime.cpp` para escribir
   transform+animación en el mirror del bot (mismo camino campo a campo que ya usamos; nunca
   casts crudos), y **borrar bipeds AI locales sobrantes** (equivalente a
   `eraseNotServerControlledObjects`).
3. **Ítems (Firefight 4B)**: portar el gestor de presupuesto (180 ítems de red, keep-alive,
   protegidos por nombre, respawn por proximidad 10 wu, umbral 15 s). Todo esto puede vivir en
   el módulo C++ y exponerse a Lua vía `bots.*`.
4. **BSP**: detectar cambio de índice de BSP por tick en el host → evento a los scripts
   (`bots.on_bsp_change`) + broadcast a clientes (spawn reevaluation, `switch_bsp` HSC).
5. **Altas tardías**: al re-anunciar bots a una máquina que carga (§23-§31), enviar también el
   **estado inicial** (transform+animación+arma) de cada bot en el mismo paquete o justo después,
   para que el bot no aparezca en T-pose/congelado hasta el siguiente delta.
6. **Multicliente (limitación conocida §38)**: si se pasa a envío dirigido
   (`create_network_game_message` + `0x4E4DA0`), reutilizar la misma cola para los paquetes de
   estado por máquina — el culling por jugador se evalúa una vez por máquina destino.

**Prioridad sugerida**: (1) bindings §3 de objetos/animación, (2) mensaje de estado delta,
(3) gestor de ítems, (4) spawn system de campaña, (5) transpilador HSC→Lua para scripts de nivel.

---

## 5. Referencias rápidas (archivos fuente auditados)

- `mimic-main\lua\modules\mimic\core.lua` — formato de paquetes, culling, virtualización, ítems.
- `mimic-main\lua\server\mimic_server.lua` — orquestación servidor (timers por jugador, BSP,
  device machines, patches de memoria SAPP).
- `mimic-main\lua\modules\mimic\main.lua` — aplicación de paquetes en cliente, limpieza local.
- `mimic-main\lua\modules\mimic\constants.lua` — presupuestos (80 wu, 33 ms, 180 ítems...).
- `mimic-main\lua\modules\script.lua` — scheduler de coroutines (portable tal cual).
- `mimic-main\lua\scripts\hscToLua.lua` — transpilador HSC→Lua (LPEG).
- `coop-evolved-main\lua\modules\coop\coop.lua` — sistema de spawn/votos/biped swap/HUD.
- `coop-evolved-main\lua\server\coop_evolved_server.lua` — middleware HSC sync, teams, daño.
- `coop-evolved-main\lua\modules\coop\network\events.lua` — eventos rcon custom (Ready/ChangeBiped).
- `coop-evolved-main\lua\modules\levels\*.lua` — scripts de nivel transpilados (ejemplo real).
- `coop-evolved-main\lua\scripts\fixMultiplayerIssues.lua` — conversión de teams del scenario.
