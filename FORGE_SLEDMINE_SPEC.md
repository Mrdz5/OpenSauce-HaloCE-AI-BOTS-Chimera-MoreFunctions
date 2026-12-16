# FORGE_SLEDMINE_SPEC.md — Auditoría de `forge-master` y hoja de ruta §158

> **Solo documentación.** Este ciclo **no** modifica `.cpp`/`.hpp`, no compila y no ejecuta el juego.
> Fuentes: `forge-master/` (Sledmine, Forge CE / Forge Island), `INVESTIGACION_MASTER.md`,
> `AGENTS.md` §1–§157, `opence_lua_bridge.hpp/.cpp`, `bots/scripts/auto_nav_forge.lua` y
> `opence_bots_menu.cpp/.hpp` (menús F6/F8 actuales).
>
> Convención: **"verificado"** = leído literalmente del fuente o del disassembly registrado en
> `AGENTS.md`; **"pendiente"** = no existe hoy ni en `forge-master` (se propone diseñar).

---

## 0. Resumen ejecutivo

`forge-master` es un Forge **cliente/servidor** para Halo CE escrito en Lua sobre **Chimera Lua
(cliente)** + **SAPP Lua (servidor)**, con una arquitectura tipo REST sobre mensajes RCON y un
store centralizado inspirado en Redux. Su mapa se guarda como **JSON `.fmap` sin campo de versión**;
la compresión binaria (`string.pack`/`string.unpack`) **no** es del `.fmap`, sino del canal RCON.

Nuestro Forge actual (§156–§157) es **local, de un solo proceso**, con API C++ `opence.*`, panel GDI
F6 y persistencia `.fmap` de **líneas `path|x|y|z`** — un formato distinto e incompatible con el de
Sledmine. Tenemos ya el 60 % de las primitivas (spawn/borrado/lectura de entidades/raycast/nav),
pero nos faltan el store, la rotación por matriz en C++, la reflexión de spawns, el undo/redo, el
grid/angle snap y la lectura del `.fmap` JSON.

**Conclusión:** no portar el código Lua de Sledmine tal cual (depende de Chimera/SAPP/RCON y de un
mapa `forge_island` con tags propios). Portar **el diseño** —matemáticas, store, reflector, formato
de archivo— y **traducir cada llamada** a nuestras funciones C++ ya verificadas. Todo detrás de un
props separado y sin tocar `opence_bots_donor.cpp`, `opence_bots_net.cpp` ni
`opence_bots_ballistics.hpp`.

---

## 1. Auditoría completa de `forge-master` (Sledmine)

### 1.1 Estructura y dependencias

| Archivo | KB | Rol |
|---|---:|---|
| `lua/forge/core.lua` | 52 | Núcleo: rotación, requests, `.fmap`, reflexión de spawns, selección por rayo |
| `lua/forge/features.lua` | 26 | HUD, crosshair, swap de biped/monitor, colores, menús, ocultar reflectores |
| `lua/forge/commands.lua` | 13 | Comandos de consola `f*` |
| `lua/forge/constants.lua` | 12 | Presupuesto, formatos de request, tags, colores, canales de teletransporte |
| `lua/forge/reducers/{events,forge,player,voting,generalMenu}Reducer.lua` | — | Store (ciclo de vida y estado de UI) |
| `lua/forge/reflectors/{forge,voting,generalMenu}Reflector.lua` | — | Reflejo del store en widgets de Halo |
| `lua/forge/redux/actions.lua`, `lua/lua-redux.lua` | 1+1 | Store mínimo (`createStore`/`dispatch`/`subscribe`) |
| `lua/maethrillian.lua` | 4 | Compresión `string.pack`/`unpack` de los campos del request |
| `lua/struct.lua`, `lua/compat53/` | 6+39 | Backport de `string.pack/unpack` para Lua 5.1 (SAPP) |
| `lua/blam.lua` | 74 | lua-blam: acceso tipado a memoria (equivalente a nuestro BlamLib) |
| `lua/client/forge_island.lua` | 30 | Cliente Chimera: `OnPreFrame`/`OnTick`, input, menús |
| `lua/server/forge_island_server.lua` | 15 | Servidor SAPP: `OnRcon`, eventos, sincronización |
| `hsc/{globals,scripts,triggers}.hsc` | 10 | Triggers de todos los widgets; pulsaciones de botones → store |
| `bundle.json` / `serverBundle.json` | — | Empaquetan módulos con `target: lua53` → `dist/forge_island*.lua` |
| `package/manifest.json`, `build.yaml` | — | Paquete Mercury (`forgeisland`, categoría `map`) |

Nota verificada: `dist/forge_island_server.lua` es el bundle de **323 KB** generado por
`mercury luabundle`; los `.lua` sueltos son la fuente legible.

### 1.2 Store centralizado (`lua-redux`)

`lua-redux.lua` tiene **46 líneas**: `createStore(reducer, preloadedState)` expone `subscribe`,
`dispatch`, `getState`, `replaceReducer`; `dispatch` ejecuta
`self.state = self.reducer(self.state, action)` y notifica a los suscriptores. No hay middleware,
ni inmutabilidad forzada (los reducers mutan el estado en sitio y lo devuelven).

Stores instanciados: `forgeStore`, `eventsStore`, `playerStore`, `votingStore`, `generalMenuStore`.

- **`eventsStore`** es la fuente de verdad de los objetos: `state.forgeObjects[objectIndex]` y
  `state.cachedResponses[objectIndex]`. Los reducers atienden
  `SPAWN_FORGE_OBJECT` / `UPDATE_FORGE_OBJECT` / `DELETE_FORGE_OBJECT` / `FLUSH_FORGE` y los
  eventos de votación y biped.
- **`forgeStore`** guarda metadatos del mapa (`name`, `author`, `version`, `description`), listas
  paginadas de mapas (`glue.chunks(..., 8)`) y de objetos (`glue.chunks(..., 6)`), el presupuesto y
  la barra de carga.
- **`playerStore`** guarda el estado de manipulación: `attachedObjectId`, `distance` (default 5),
  `lockDistance` (default `true`), `rotationStep` (default 5°), `currentAngle` (`yaw`→`pitch`→`roll`),
  `xOffset/yOffset/zOffset`, `yaw/pitch/roll`, posición guardada del jugador.
- **Reflectors**: cada frame, `forgeReflector` vuelca el estado en `unicodeStringList`,
  `uiWidgetDefinition` (ancho de barras, paginación, scroll) y textos del menú de pausa. Es el
  equivalente conceptual a nuestro `Draw()` GDI: **estado → presentación**, sin lógica en la vista.

### 1.3 Ciclo de vida: `create`, `update`, `delete`, `clone`

Verificado en `eventsReducer.lua`:

1. **`SPAWN_FORGE_OBJECT`** (`core.spawnObject`):
   - `spawn_object(tagClasses.scenery, tagPath, x, y, z)`; valida que el objeto exista (`core.spawnObject`
   - comments: "prevent phantom spawning").
   - Fuerza sombras (`forceShadowCasting`: `boundingRadius *= 1.2` si `<= 7` y `z > -14.12`).
   - Si `z < -18.69` (`minimumZSpawnPoint`) y el objeto está "fuera del mapa", lo borra y lo
     reaparece en `z = -18.69`, restaurando luego la `z` original.
   - Aplica rotación con `core.rotateObject`, color (`const.colorsNumber[color]` → `redA/greenA/blueA`),
     y **reflexión** si el path contiene `spawning` / `objectives` / `teleporters`.
   - Guarda `forgeObjects[objectIndex]`, actualiza presupuesto y, en SAPP, emits response y cachea
     la request para jugadores que entren después (`cachedResponses`).
2. **`UPDATE_FORGE_OBJECT`**: resuelve `objectId` → `objectIndex` por `remoteId`, actualiza
   posición/rotación/color/equipo en el store **y en el objeto**, re-refleja spawns si tiene
   `reflectionId`, y re-emite/actualiza la cache en SAPP.
3. **`DELETE_FORGE_OBJECT`**: si refleja un spawn, lo desactiva primero (`disable = true`), borra
   el objeto con `delete_object`, limpia el store y la cache, y actualiza presupuesto.
4. **`FLUSH_FORGE`**: borra todos los objetos y vacía store/cache.

**Clonado rápido** (verificado en `FORGE.md` y `forge_island.lua`): con un objeto en la mano,
**E (Action key)** → `CREATE_AND_ATTACH_OBJECT` copiando los datos del objeto apuntado. No es un
botón de menú: es un atajo de teclado. **Undo** existe solo en forma limitada: `Left Click + Space`
→ `DETACH_OBJECT` con `undo = true`, que restituye posición/rotación del objeto **en la mano** al
valor guardado en el store. **No hay historial tipo pila** (ver §1.5).

### 1.4 Serialización binaria y formato `.fmap`

**Dos capas distintas, no confundirlas:**

**(a) Canal RCON** — `maethrillian.lua` + `struct.lua`/`compat53`:

- Cada request tiene un `requestFormat` declarado en `constants.lua`, p. ej.
  `#s` (spawn): `{requestType, tagId "I4", x "f", y "f", z "f", yaw, pitch, roll, color,
  teamIndex, remoteId "I4"}`; `#u` (update) y `#d` (delete) análogos.
- `encodeTable` aplica `string.pack(formato, valor)` a los campos con formato y convierte el binario
  a hexadecimal (`glue.tohex`); los campos sin formato pasan como texto.
- `tableToRequest` concatena los valores en el orden del formato con separador `&`.
- Recepción: `requestToTable` parte por `&`, `decodeTable` aplica `string.unpack` sobre
  `glue.fromhex(...)`.
- `core.sendRequest` enruta: `server_type == "local"` → llama directo a `OnRcon(request)`;
  `"dedicated"` → `rcon forge '<request>'`; `"sapp"` → `grprint` (broadcast) o `rprint` (jugador).
- SAPP corre Lua 5.1, por eso incluye `compat53` para backportear `string.pack/unpack`.
  **Nuestro Lua 5.4.6 los trae nativamente**: no hace falta backport.

**(b) Archivo `.fmap`** — `core.saveForgeMap` / `core.loadForgeMap`:

Es **JSON plano, sin versión** (`version = ""`). Verificado:

```json
{
  "name": "mi_mapa", "author": "…", "description": "…",
  "version": "", "map": "forge_island_dev",
  "objects": [
    {"tagPath":"[shm]\\…\\warthog spawn","x":1.0,"y":2.0,"z":3.0,
     "yaw":0,"pitch":0,"roll":0,"teamIndex":0,"color":1}
  ]
}
```

- Se guarda en `Documents\My Games\Halo CE\chimera\lua\data\map\forge_island\fmaps\<snake_name>.fmap`.
- El nombre del objeto se guarda como **path del tag**, no como id, para supervivir a cambios de
  versión: "un fmap sin versión funciona en casi cualquier versión del mapa; los objetos que ya no
  existen se ignoran" (README). Hay una tabla `objectsMigration` para dos paths de Warthog cambiados.
- `loadForgeMap` valida `core.isForgeMap` (`map`, `map_dev`, `map_beta`), llama a
  `resetSpawnPoints()`, `flushForge()` en local, y dispara un `SPAWN_FORGE_OBJECT` por objeto;
  los tags no encontrados se ignoran con warning.
- `resetSpawnPoints()`: `spawnLocationList[i].type = 0`; `vehicleLocationList[i].type = 65535` desde
  `i=2` con `object_destroy v<nameIndex>`; `netgameFlagsList[i].type = vegasBank` desde `i=4`
  (reserva 3 ranuras para banderas roja/azul y oddball).

### 1.5 Matemáticas exactas de rotación (Egor Skriptunoff)

**Literal de `core.lua:149-182`** (crédito en `README.md`: Egor Skriptunoff, StackOverflow
"yaw pitch and roll rotations to six float variables"):

```lua
--- Covert euler into game rotation array, optional rotation matrix
-- Based on https://www.mecademic.com/en/how-is-orientation-in-space-represented-with-euler-angles
function core.eulerToRotation(yaw, pitch, roll)
    local yaw = math.rad(yaw)
    local pitch = math.rad(-pitch) -- Negative pitch due to Sapien handling anticlockwise pitch
    local roll = math.rad(roll)
    local matrix = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}

    -- Roll, Pitch, Yaw = a, b, y
    local cosA = math.cos(roll)
    local sinA = math.sin(roll)
    local cosB = math.cos(pitch)
    local sinB = math.sin(pitch)
    local cosY = math.cos(yaw)
    local sinY = math.sin(yaw)

    matrix[1][1] = cosB * cosY
    matrix[1][2] = -cosB * sinY
    matrix[1][3] = sinB
    matrix[2][1] = cosA * sinY + sinA * sinB * cosY
    matrix[2][2] = cosA * cosY - sinA * sinB * sinY
    matrix[2][3] = -sinA * cosB
    matrix[3][1] = sinA * sinY - cosA * sinB * cosY
    matrix[3][2] = sinA * cosY + cosA * sinB * sinY
    matrix[3][3] = cosA * cosB

    local rollVector = {x = matrix[1][1], y = matrix[2][1], z = matrix[3][1]}
    local yawVector = {x = matrix[1][3], y = matrix[2][3], z = matrix[3][3]}
    return rollVector, yawVector, matrix
end
```

`core.rotateObject` (líneas 189-243) aplica:

```lua
object.vX, object.vY, object.vZ = rollVector.x, rollVector.y, rollVector.z  -- columna 1
object.v2X, object.v2Y, object.v2Z = yawVector.x, yawVector.y, yawVector.z  -- columna 3
```

**Traducción a CE 1.10 verificada** (`INVESTIGACION_MASTER.md` §3):
`lua-blam.vX/vY/vZ` = `s_object_data.forward` **+0x74**; `v2X/v2Y/v2Z` = `s_object_data.up`
**+0x80**. La columna 2 de la matriz es el eje de pitch "imaginario" y no se escribe.

- No hay gimbal lock **en la conversión matriz→vectores**: se extraen columnas ortonormales, sin
  interpolación de Euler. La única singularidad es la parametrización Euler en `pitch = ±90°`;
  en la práctica Sapien limita el rango y el drag incremental (§158-B) nunca cruza ese punto.
- El `pitch` se **niega** porque Sapien maneja el pitch antihorario.
- Los vectores resultantes son unitarios por construcción (combinación de cos/sen de una matriz de
  rotación); no normalizar de nuevo evita deformaciones.

### 1.6 Herramientas de edición avanzadas — estado real

| Feature | Estado en `forge-master` | Implementación verificada |
|---|---|---|
| **Grid snapping** | Parcial | `config.forge.snapMode` → `glue.round()` en `playerReducer.UPDATE_OFFSETS` y `UPDATE_DISTANCE` (redondeo a **1 unidad**, no cuadrícula configurable). Toggle: `fsnap` / menú Settings. |
| **Angle snap** | Parcial | `fstep <grados>` (default 3°); menú de propiedades ofrece `rotate 45`, `rotate 90`, `reset rotation`. `STEP_ROTATION_DEGREE` acumula y normaliza 0..360. Rueda del ratón = ±`rotationStep`. |
| **Magnetismo entre piezas** | **No implementado** | README lo lista en "Help needed". Solo existe un prototipo comentado de "melee magnetism" en `features.lua:658-681`. |
| **Undo / Redo** | **No implementado como pila** | Solo `undo = true` al soltar el objeto en mano (`Left Click + Space`), que restaura su transform guardada. No hay `Redo`. |
| **Clonado rápido** | Sí | Tecla **E** con objeto en mano → `CREATE_AND_ATTACH_OBJECT` desde el objeto apuntado. |
| **Bloqueo de objetos** | **No implementado** | No aparece en el store ni en el menú de propiedades. |
| **Presupuesto (budget)** | Sí | `const.maximumObjectsBudget = 1024`; `UPDATE_BUDGET` calcula `currentObjects * 171 / 1024` para la barra (`maximumProgressBarSize = 171`) y `currentBudget` como texto. |
| **Límites de mapa** | Sí | `minimumZMapLimit = -69.9`: si el biped cae por debajo, `delete_object` en local / `kill` en SAPP. |
| **Movimiento push/pull** | Sí | Tecla **F** alterna `lockDistance`: `true` = empujar/jalar (distancia fija), `false` = acercar/alejar (`UPDATE_DISTANCE` recalcula distancia al objeto). `fdis <n>` la fija en consola. |
| **Selección por colisión** | Sí (beta.5) | Proyectil selector `forge` lanzado desde la cámara; `projectile.attachedToObjectId` identifica el objeto mirado; `playerIsAimingAt` es el fallback por ángulo (0.012 de sensibilidad base). |

Referencia de controles (verificada en `FORGE.md` y `forge_island.lua`):
**Q** entra/sale de monitor, **Q** en monitor abre menú de propiedades, **Click izq.** toma el objeto,
**E** clona, **F** invierte push/pull, **E** cambia eje de rotación, **rueda** rota, **Click der.**
suelta, **Espacio** borra, **Click izq.+Espacio** deshace, **Ctrl** vuelve a spartan.

### 1.7 Spawn Reflection System

Verificado en `core.lua:375-412` y `740-1100`, disparado desde `eventsReducer` según el **path del tag**:

| Path contiene | Función | Destino (`scenario` de BlamLib) | Detalle |
|---|---|---|---|
| `spawning` + `gametypes` | `updatePlayerSpawn` | `spawnLocationList` | Busca primer `type == 0`; escribe `x/y/z`, `rotation = rad(yaw)`, `teamIndex` (red=0, blue=1), `type` = CTF 1 / Slayer 2 / Oddball 3 / KOTH 4 / Race 5. Guarda `reflectionId` = índice. |
| `spawning` + `vehicles`/`objects` | `updateVehicleSpawn` | `vehicleLocationList` | Busca desde índice 2 con `type == 65535`; escribe `x/y/z`, `yaw/pitch/roll` en radianes, `type` = banshee 0 / warthog 1 / ghost 2 / scorpion 3 / turret 4 / rocket warthog 5 / civ warthog 6; ejecuta `object_create_anew v<nameIndex>`. |
| `spawning` + `weapons` | `updateNetgameEquipmentSpawn` | `netgameEquipmentList` | Busca `type1 == 0`; deriva el nombre del `itemCollection` del último componente del path (`"… spawn"` → tag); escribe `x/y/z+0.2`, `facing = rad(yaw)`, `type1 = 12`, `levitate = true`, `itemCollection`. |
| `objectives` / `teleporters` | `updateNetgameFlagSpawn` | `netgameFlagsList` | `flag stand` → `ctfFlag` (red/blue), `oddball` → `ballSpawn`, `receiver` → `teleportTo`, `sender` → `teleportFrom`. `z + 0.15` para evitar caída en BSP inferior. Teleports usan `vegasBank` como estado "desactivado" y el `teamIndex` del objeto como canal. |

- Al borrar un objeto reflejado se llama a la misma función con `disable = true`: `type = 0`,
  `type = 65535` o `vegasBank` según el bloque, más `object_destroy v<nameIndex>` para vehículos.
- `features.hideReflectionObjects()` oculta los objetos de reflexión cuando el jugador **no** es
  monitor (`isGhost = true`, `z = -18.69*4`), con excepciones `{"stand","teleporters"}` (`hideObjectsExceptions`).
  El propio mapa `forge_island` trae tags de spawn sin colisión para que esto funcione.
- Canales de teletransporte: 11 fijos (`alpha`..`kilo`), expuestos en el menú de propiedades.

**Candado relevante para nosotros:** §64 de `AGENTS.md` advierte que incluir `scenario.hpp`/
`scenario_definitions.hpp` en la unidad de compilación del módulo rompe la resolución de
`blam::game_time_get`. El reflector debe vivir en **otra TU** (la capa de mapa ya lo hace) o usar
accesos tipados indirectos.

---

## 2. Comparativa directa: `forge-master` vs. nuestro Forge (F6 + `opence` §156–§157)

| Capacidad | `forge-master` (Sledmine) | Nuestro sistema actual | Veredicto |
|---|---|---|---|
| Motor de ejecución | Chimera Lua (cli) + SAPP Lua (srv), RCON | C++ en `dinput8.dll` + Lua 5.4.6 embebido, un solo proceso | **Mejor el nuestro**: sin RCON, sin latencia, sin dos VM |
| Store centralizado | `lua-redux` + 5 stores + reflectors | Estado distribuido en `g_campaign_bot_units`, `g_forge_*`, globals Lua | **Falta**: portar el patrón store→vista |
| Spawn de objeto | `spawn_object(clase, path, x,y,z)` (lua-blam) | `opence.forge_spawn(path,x,y,z,yaw,pitch,roll)` → `tag_loaded`+`object_placement_data_new`+`object_new` (0x4F8CB0/0x4F8D70) | **Equivalente** |
| Borrado | `delete_object` | `blam::object_delete` (0x4F94E0), atómico con hijos | **Equivalente** (§71: nunca borrar armas por separado) |
| Listado | `blam.getObjects()` + filter | `opence.forge_list()` (path, x,y,z) | **Parcial**: nos falta `yaw/pitch/roll/team/color/handle` |
| Rotación 3 ejes | `core.eulerToRotation` → `vX..v2Z` | F6 `Grab/Move` mantiene la orientación del objeto; `forge_spawn` acepta ángulos pero el import los pone a 0 | **Falta**: función C++ exacta §1.5 |
| Selección por mira | Proyectil selector + `attachedToObjectId`; beta.5 "selection by collision" | `opence.raycast_solid` (máscara `0x3`) + `GetEntities`; F6 *Grab/Move Aimed* | **Equivalente**, con mejor máscara (sin portales/media) |
| Grid snap | `glue.round` a 1 u (`snapMode`) | No | **Falta** |
| Angle snap | `fstep` (3°), menú 45/90/reset | No | **Falta** |
| Undo/Redo | Solo "restaurar en mano" | No | **Falta** |
| Clonar | Tecla E | F6 *Duplicate Local AI ×2* (clona IA nativa, no objetos Forge) | **Falta** clonar piezas Forge |
| Bloqueo de piezas | No | No | **Falta en ambos** (oportunidad) |
| Budget | 1024 objetos + barra UI | Sin límite (F6 spawnea libre) | **Falta** |
| Reflexión de spawns | Completa (jugador/vehículo/equipo/bandera/teleport) | No | **Falta** (mayor hueco funcional) |
| `.fmap` | JSON sin versión, campos completos | Texto `path|x|y|z` en `bots\forge_maps\<mapa>.fmap` (§156) | **Incompatible**: necesitamos lector dual |
| Persistencia de grafo nav | No existe | `bots\nav_cache\<mapa>.lua` sobrevive a checkpoints (§157) | **Ya mejor** |
| Sensor 3D / anti-barrancos | No | Abanico ±32° cada 3 ticks, rayos con normal `z>=0.62`, hard gate anti-humano (§156-§157) | **Ya mejor** |
| Menú | Widgets del mapa (`uiWidgetDefinition`) manipulados vía lua-blam | Panel GDI F6 (Forge) + F8 (bots/Lua/loadout), doble búfer, opaco | **Mejor el nuestro**: no depende de tags de UI |
| Sincronización red | RCON + `cachedResponses` para join tardío | `opence_bots_net.cpp` (retail 1.10, mensajes 20/23/24/25) | **No mezclar**: Forge actual es local; ver candados §3.4 |
| Idioma / versión VM | Lua 5.1+compat53 (SAPP), Lua 5.3 (cliente) | Lua 5.4.6 stock, 32 `.c`, `string.pack` nativo | **Mejor el nuestro** |

### 2.1 Traducción de llamadas (sin Chimera, sin Balltze, sin lua-blam)

| `forge-master` (Chimera/SAPP/lua-blam) | Nuestro equivalente C++ verificado |
|---|---|
| `blam.object(get_object(id))` | `Yelo::blam::object_try_and_get_and_verify_type<s_object_data>(handle)` / `Yelo::Objects::ObjectHeader()` |
| `blam.biped(get_dynamic_player())` | `Yelo::Players::LocalPlayer()` → `slave_unit_index` → datum de unidad (validar `nullptr`, §69) |
| `blam.getTag(path, class)` / `core.findTag` | `tag_loaded(name, group_tag)` + `tag_iterator_new/next`; ya usado en `ChooseCampaignWeapon` |
| `spawn_object(type, path, x,y,z)` | `object_placement_data_new` (0x4F8CB0) + escribir `position/forward/up` + `object_new` (0x4F8D70) |
| `delete_object(id)` | `Yelo::blam::object_delete(handle)` (0x4F94E0) — atómico, borra hijos |
| `object.x/y/z`, `.vX/.v2X` | `s_object_data.position` +0x5C, `forward` +0x74, `up` +0x80 (tipado, sin `write_float` crudo) |
| `blam.scenario(0)` | `Yelo::Scenario()` en TU separada (§64); bloques `spawn_location_list`, `vehicle_location_list`, `netgame_flags`, `netgame_equipment` |
| `core.isObjectOutOfBounds` (proyectil) | `opence_bots_raycast_surface` / `opence_bots_segment_clear` (máscara `0x3`, normal `z>=0.62`) |
| `read_char(mouseInputAddress+8)` | Mensajes `WM_*` de la ventana GDI (`GetAsyncKeyState` para F6/F8) — sin dirección fija |
| `interface.triggers(widget, n)` | `OverlayWndProc`/`Menu::Tick` del panel GDI (§105-§106) |
| `draw_text` / `features.printHUD` | `console_response_printf` + panel GDI (sin tocar D3D9) |
| `execute_script("object_create_anew v…")` | Escritura directa del bloque `vehicle_location_list` + `object_new` (sin HSC) |
| `rcon forge '…'` / `rprint` | Llamada C++ directa al store (mismo proceso); sin serialización de red |
| `string.pack/unpack` + `compat53` | `string.pack/unpack` nativos de Lua 5.4.6 (para el `.fmap` binario opcional) |
| `json.encode` (.fmap) | Ya tenemos `json.lua` en `forge-master/lua/`; portarlo como módulo o usar `luaL_Buffer` en C++ |

**Regla de oro:** cada traducción es **campo a campo** sobre tipos de BlamLib; nunca copias crudas
de memoria entre layouts (lección §2B: ABI OpenCE ≠ CE 1.10).

---

## 3. Diseño de la implementación (§158)

### 3.1 Estructura de carpetas bajo `C:\HALOCE\bots\`

```
bots\
  scripts\               (ya existe — VM Lua 5.4.6)
    auto_nav_forge.lua   (ya existe, §156-§157; arranca [OFF])
    forge_core.lua       NUEVO — store + reducers en Lua (espejo de lua-redux)
    forge_math.lua       NUEVO — eulerToRotation/quantize/steering (§1.5)
    forge_fmap.lua       NUEVO — lector dual JSON-Sledmine / líneas-nuestro
  forge_scripts\         NUEVO — minoristas por categoría (scen.lua, vehi.lua, …) opcional
  forge_maps\            (ya existe) — .fmap de ambos formatos, con sufijo para distinguir
  forge_presets\         NUEVO — plantillas JSON de conjuntos de piezas (loadout de mapa)
  nav_cache\             (ya existe) — grafos learn-on-walk por nombre corto de mapa
  donor_maps\            (ya existe) — **NO TOCAR** (§101-§141, inyección desactivada)
```

El descubrimiento de scripts ya es relativo al EXE (`GetModuleFileNameA`, §90/§156). Las rutas
`forge_maps`/`nav_cache` ya usan nombre corto real (`levels\c20\c20` → `c20`, §157) — conservarlo.

### 3.2 Menú Forge F6 dedicado (separado de F8)

El panel F6 actual (`opence_bots_menu.cpp`, §143-§144) se reorganiza en **tres submenús**, manteniendo
el dibujo GDI double-buffered y la ventana popup opaca (§105-§106). F8 sigue siendo bots/Lua/loadout
y sus entradas *Save Nav* / *Export-Import .fmap* pasan a **delegar** en el mismo núcleo (una sola
implementación).

**Submenú 1 — Paleta / Spawn**
- Categorías dinámicas leídas del tag index cargado: `scen`, `vehi`, `weap`, `eqip`, `bipd`
  (mismo `tag_iterator` que `ChooseCampaignWeapon`, filtrando por nombre legible).
- Entradas: *Spawn Item*, *Grab / Move Aimed*, *Delete Aimed*, *Clone*, *Duplicate Local AI ×2*,
  *Clear Local AI*, *Restore Local AI*, *Native Biped*, *Faction (Ally/Enemy)*, *Spawn Native Biped*.
- *Forge Mode* (congela IA nativa mediante `ai_enable 0` y control a cero, §143) se mantiene como
  primera fila y es **independiente** del store.

**Submenú 2 — Transformación y Precisión**
- `Grid Snap [OFF/0.5/1.0/2.0]` — redondeo de `x/y/zOffset` al paso elegido (mejora del
  `glue.round` fijo de Sledmine).
- `Angle Snap [3°/5°/15°/45°/90°]` — réplica de `fstep`, con `Reset Rotation`.
- `Move Step [fine 0.25 / coarse 1.0]` y `Camera/Drag Speed` — incrementos finos/gruesos.
- `Clone`, `Undo`, `Redo`, `Lock/Unlock` — ver §3.3.
- `Reflection [ON/OFF]` — activa la reflexión de spawns por pieza (§1.7).

**Submenú 3 — Mapas `.fmap` y Red**
- `Save .fmap` / `Load .fmap` — lector dual (escribe JSON-compatible con Sledmine + cabecera de
  nombre real; lee también el formato de líneas actual). Botón *Export/Import* de F8 delega aquí.
- `Spawn Reflection` — conmutador global y vista de `reflectionId` por objeto.
- `Rebuild Nav Graph` — fuerza re-escaneo de `auto_nav_forge.lua` en radio 10 u alrededor de las
  piezas movidas (usa `get_nav_version()`, §156); invalida la caché de path por bot
  (`Map::InvalidatePathForBot`, §60/§79).
- `Budget 0/1024` — barra y bloqueo de spawn al superar el límite (`maximumObjectsBudget`).

Navegación: ↑/↓ selecciona, ←/→ cambia, Enter ejecuta, Esc/F6 cierra; F9 recarga Lua. Sin D3D,
sin `MessageBox` (ya interceptado, §96-§98).

### 3.3 Estado y feature gaps a implementar

- **Store C++ espejo**: `std::array<ForgeObject, 1024>` con `{handle, tagPath, position, forward,
  up, yaw, pitch, roll, team, color, reflectionId, locked}` + mapa `handle→índice`, espejo en Lua
  vía `opence.forge_list()` extendido. Un solo `dispatch` por tick; presentación en el reflector GDI.
- **Store Lua** (`forge_core.lua`): `createStore/reducer/dispatch` copiado de `lua-redux` (46 líneas),
  con reducers `SPAWN/UPDATE/DELETE/FLUSH` que llaman a las primitivas C++ del puente.
- **Matemáticas** (`forge_math.lua` + `EulerToVectors` C++): trasladar §1.5 literal; escribir
  `s_object_data.forward`/`up` con la columna 1 y 3. Pitch negado. Sin normalizar de nuevo.
  Clamp `pitch ∈ [-85°, 85°]` para alejarse de la singularidad.
- **Grid/Angle snap**: `Snap(pasos, valor)` en el reducer de offsets; los ángulos se acumulan en
  `yaw/pitch/roll` y se normalizan a `[0,360)` como en `STEP_ROTATION_DEGREE`.
- **Undo/Redo**: ring buffer de 64 transformaciones `(handle, pos, yaw, pitch, roll)` por slot de
  edición; `Undo` restaura y `Redo` reaplica. Es la extensión natural del `undo=true` de Sledmine.
- **Magnetismo (nuevo, no existe upstream)**: al soltar, buscar vértices/caras de otras piezas a
  <0.5 u y ajustar; desactivable. Usar `opence.raycast_solid` para no pegar contra geometría del BSP.
- **Bloqueo (nuevo)**: flag `locked` que excluye la pieza de *Grab/Delete/Clone* y del strafe del
  sensor; útil para no mover spawns reflejados por accidente.
- **Budget**: rechazar spawn con mensaje cuando `count >= 1024`; reflejar en la barra del submenú 3.
- **Reflector de spawns**: TU separada (§64) que escribe los cuatro bloques del `scenario` con los
  valores exactos de §1.7 (`type` 65535 / `vegasBank`, `z+0.15`/`+0.2`, `rad(yaw)`), respetando el
  `reflectionId` por objeto. **No** ejecutar HSC: escribir datos y crear el objeto con `object_new`.

### 3.4 Candados de seguridad (obligatorios)

1. **No tocar** `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp`.
   El Forge es local; la reflexión de spawns **no** debe generar mensajes de red ni tocar el roster.
2. **No modificar** lógica del motor ni offsets existentes: solo escribir campos de datos vía
   BlamLib (`position` +0x5C, `forward` +0x74, `up` +0x80), y bloques del scenario en la TU aislada.
3. **Sensor §156-§157 intacto**: `SensorTick`/`ApplyNavGoal` siguen siendo las únicas llamadas
   aditivas en `CampaignControlTick`; inertes con enemigo <25 u o `Forge Mode = ON`. El *hard gate*
   anti-jugador-local (handle vs. `LocalUnitHandle()`) se conserva sin excepciones.
4. **Combate/loadouts §149-§155 intactos**: el Forge no escribe `primary_trigger`, flags de disparo,
   `throttle` de bots ni `weapon_object_indices`. *Apply Loadout Now* y *Bot Respawn Time* siguen en F8.
5. **Checkpoints**: no resetear scripts ni grafo (`Lua::OnMapLoad` con mismo nombre de mapa, §157);
   el store Forge se reconstruye desde el `.fmap` o desde el grafo, no desde memoria muerta.
6. **Borrado atómico**: usar solo `blam::object_delete(biped)`; nunca borrar armas hijas por separado
   (§71, crash `0x4C5D75`).
7. **Aislamiento de build**: nuevo `OpenCE_Forge.props` con una línea de import en `Halo1_CE.vcxproj`;
   `StructMemberAlignment=Default` para fuentes C/Lua, `/Zp1` del motor sin cambios; Win32/v120.
8. **Reversibilidad**: desactivar el Forge = quitar esa línea de import y no llamar a
   `Forge::Initialize/Tick`; la base §157 debe seguir compilando a 0 errores.
9. **Sin capturas ni ejecución del juego** por parte del agente (regla `AGENTS.md` §3): solo
   compilar/desplegar y entregar instrucciones de prueba al usuario.

### 3.5 Hoja de ruta propuesta

| Hito | Entregable | Depende de |
|---|---|---|
| **158A** | `forge_math.lua` + `EulerToVectors` C++; `forge_list` extendido con rotación/equipo/color/handle | — |
| **158B** | Store C++/Lua (SPAWN/UPDATE/DELETE/FLUSH), budget 1024, reflector GDI | 158A |
| **158C** | Submenú 2: Grid/Angle snap, move step, Clone, Undo/Redo, Lock | 158B |
| **158D** | Submenú 3: lector `.fmap` dual (JSON Sledmine + líneas), Save/Load, presets | 158B |
| **158E** | Spawn Reflection (4 bloques del scenario) + conmutador + `Rebuild Nav Graph` | 158B, 158D |
| **158F** | Submenú 1 completo (paleta dinámica por tag) + magnetismo + validación en runtime por el usuario | 158C–158E |

**Criterio de aceptación de cada hito:** `Release|Win32` con 0 errores (`build_158x_release.log`),
DLL desplegada con backup con fecha, y —sin ejecutar el juego aquí— entregar al usuario la lista de
líneas de `opence_bots_campaign.log` / `opence_boot.log` y del panel F6 que debe ver.

---

## 4. Riesgos conocidos y decisiones

- **El `.fmap` de Sledmine no contiene tags de `forge_island`** en instalaciones retail: su
  `objectsMigration` solo cubre dos paths de Warthog. Nuestro lector debe **ignorar** paths no
  cargados (como hace `loadForgeMap`) y avisar por consola, nunca fallar.
- **Los tags de UI de Sledmine no existen en c20/b30**: por eso el puerto usa GDI, no
  `uiWidgetDefinition`. El reflector solo escribe en nuestro panel.
- **El store de Sledmine asume dos procesos** (cliente y SAPP); aquí todo es un proceso, así que
  `sendRequest` se convierte en `dispatch` directo y `cachedResponses` desaparece. No portar RCON.
- **Lua 5.4.6 + `string.pack` nativo** nos permite leer el `.fmap` JSON sin `compat53`; pero el JSON
  es texto, así que conviene un `json.lua` embebido o un parser mínimo en C++.
- **Reflexión y bots**: un `player spawn` reflejado cambia dónde aparecen los humanos; los bots de
  campaña usan su propio spawn detrás del jugador (§70-§75). No mezclar: la reflexión solo opera en
  mapas multiplayer, con `IsCampaignMap() == false` y sin clientes remotos unidos.
- **Presupuesto**: 1024 es el valor retail de Sledmine; en SPV3 `.yelo` con tags inyectados puede
  no haber hueco. El límite real debe ser `min(1024, tag_index->count + margen)` y registrarse.

---

## 5. Fuentes citadas (todas de solo lectura)

- `forge-master/FORGE.md`, `README.md`, `CHANGELOG.md`
- `forge-master/lua/forge/core.lua` (rotación §1.5, `.fmap`, requests, reflexión §1.7)
- `forge-master/lua/forge/features.lua`, `commands.lua`, `constants.lua`
- `forge-master/lua/forge/reducers/{events,forge,player}Reducer.lua`
- `forge-master/lua/forge/reflectors/forgeReflector.lua`
- `forge-master/lua/{lua-redux,maethrillian,struct}.lua`
- `forge-master/lua/client/forge_island.lua`, `lua/server/forge_island_server.lua`
- `forge-master/{bundle.json,serverBundle.json,build.yaml,package/manifest.json}`
- `INVESTIGACION_MASTER.md` §1-§6 y `AGENTS.md` §38, §143-§157
- `OpenSauce/shared/Include/OpenCE/bots/opence_lua_bridge.cpp` (tabla `RegisterApi`)
- `bots/scripts/auto_nav_forge.lua` (export/import `.fmap` actual)
- `OpenSauce/shared/Include/OpenCE/bots/opence_bots_menu.cpp` (filas F6/F8)
