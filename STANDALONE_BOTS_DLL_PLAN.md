# STANDALONE_BOTS_DLL_PLAN.md — Auditoría de red OpenCE ↔ CE 1.10 y plano de la DLL universal

> Sesión dic 2026 (SOLO lectura de código; ningún `.cpp/.hpp/.c/.h/.props` modificado).
> Fuentes auditadas: `Opence-nuevo\OpenCE` (raíz del port: `source\*`, `port\linux\game\*`, `port\linux\NETCODE.md`),
> `halo-content-evolved-main\source\`, `mimic-main\`, `coop-evolved-main\`, `Halo_CE-master\` (aLTis),
> `AGENTS.md` §18–§73, y el estado real de `OpenSauce\shared\Include\OpenCE\bots\*`.

---

## 1. Auditoría: cómo replica la red cada proyecto (Host / Cliente / Dedicado)

### 1.1 Tres modelos de sincronización (comparación)

| | **CE 1.10 retail (nuestro `opence_bots_net.cpp` actual)** | **OpenCE port (`Opence-nuevo\OpenCE\port\linux\game\*`)** | **SAPP/Lua (`mimic`, `ai_sync.lua` de aLTis)** |
|---|---|---|---|
| Modelo | Lockstep parcial: cada máquina simula; el host retransmite **acciones de jugador** por tick (`server_game_update` msg 20; cola `s_player_action` en `+0x64`, copiada por `0x475900`). Los bots viajan **como jugadores del roster** (alta msg 23 vía `0x4E4FC0`; alta cliente `0x4DD270→0x4E1930→0x4E1CC0→player_new`). | **"Actors driven"** (sustituye el lockstep): solo el host corre la AI; engancha `unit_control` y envía por tick el **`s_unit_control_data` que cada actor dio a su unidad + estado** (posición, asiento, escudos/salud, camo, huida en pánico). Cerca de los jugadores del cliente = cada tick, lejos = menos; **acción de un tick** (salto, granada) = a todos ese tick. El cliente alimenta el control más reciente al **mismo camino `unit_control` con que mueve a un jugador remoto**; el estado corrige el drift; sin novedad en 2 s la unidad se congela (`network_actors.c`). | Servidor SAPP hace **mirror de objetos**: crea los bipeds de la AI en el cliente por tag y envía posición cada 4 ticks, estado de animación cada 5, proyectiles cada 3, con límites (`synced_ai_limit=30`, `veh_spawn_max=4` por tick para no tumbar el cliente), teleport si desvía >0.2 u, borrado por distancia (>50 wu) y salud dinámica por nº de jugadores. `mimic` = lo mismo con paquetes delta `@u/@o/@b` + culling 80 wu/look-at. |
| Animaciones | Las animaciones de los bots replican porque el motor de cada máquina anima al "jugador remoto" desde la acción; no hay canal de `animation_tag/index/frame` propio. | Los impulsos que la AI inicia fuera del control (zambullidas, saltos, melee, leap, habla, custom anims) van **numerados** para aplicarse una vez exacta; co-op lleva las custom anims por los eventos de `network_coop.c`. | El cliente aplica el estado → nombre de anim (`move-front`, `melee`, `kill-back`…) por rate; con rate bajo aparecen T-poses (config en `ai_sync.lua`). |
| Objetos/armas | La replicación retail de objetos (creación/borrado codificados en el update) cubre lo que el motor crea en el host; los ítems que los bots cogen se ven por `object_new`/`player_action`. | **`network_objects.c`**: sistema propio de objetos seguidos (`MAXIMUM_TRACKED_OBJECTS`, `objects_host_told`, checkpoints de cliente, `objects_client_new_objects`, **`distributed_own_vehicle`, `distributed_own_inventory`, `picked_up_weapon`, `retried_inventory`**, pregunta/reintento del cliente). | Mirror manual de armas (syncedIndex, `isInInventory`) — `mimic` §`@b`. |
| Vehículos | Solo driver por acción; pasajeros/estado especial ~asunciones del motor (§coop README: "pelicans shake"). | `network_game_port_vehicle_riding*` + `distributed_own_vehicle` + objetos seguidos; **`network_coop_vehicle_dropped`** para drops de Pelican. | Sync de biped-en-vehículo por desvío (teleport si >0.2 u). |
| Co-op de campaña | **No existe en retail**: un mapa de campaña no arranca motor de juego de red (nuestros bots de campaña, §64–§73, son locales). | **`network_coop.c`** completo: juego en campaña = co-op. Solo el host ejecuta los scripts: presentación por tick (cinemática, letterbox, cámara, fade, HUD/misión, vitalidad máxima, **voto de skip**), **eventos una vez, numerados, enviados 3 ticks** (sonidos de script, títulos, textos, nav points, screen shake, anims custom), **grupos de dispositivos** (valor 3 ticks al cambiar + rotación; el uso del cliente se retransmite al host), **superficies rompibles**, **objetos con nombre que existen** (2 Hz, diferencia estable 2 muestras), **resend cada 2 s y en join** (transforms, looks/permutaciones+escala, attaches, looping sounds con ms de desfase `coop_sound_sync.c`, nav points), cámara del host (dedicado: un observer "director" filma; cliente sin espectador ve **desde atrás del host**, suavizado), **friendly fire por jugador** (elección propia; host decide daño; AFK >70 s dañable por todos), **mayoría de BSP** para el cambio de nivel (`network_coop_bsp_switch_majority`, cooldown), **checkpoints/reverts** (revert de cutscene/fallo de misión con el reloj del host siempre adelante). | `coop-evolved` replica vía HSC transpilado + paquetes mimic; votos/ready de arranque. |
| Dedicado | `haloceded.exe`: rutas y direcciones **distintas** de `haloce.exe` (riesgo; no soportado hoy). | Tiene rama dedicada real (`coop_host_dedicated`, observer-cámara `director_unattended_scripted_camera`). | Nativo de SAPP (servidor dedicado). |

### 1.2 Qué nos falta para "sync perfecto" entre dos `haloce.exe` 1.10 (conclusión de la auditoría)

1. **Cerebro→control → ya lo tenemos**: nuestros bots reciben `s_player_action` y el retail lo retransmite; la parte que falta es el canal de **estado de la unidad** (drift de posición/vida/camo/asiento) y los **impulsos de animación** — exactamente el hueco que `network_actors.c` cubre con control+estado cada tick y eventos numerados.
2. **Campaña co-op entre 2 instancias**: imposible con retail; para replicar el flujo de `network_coop.c` sobre CE 1.10 haría falta: (a) host ejecuta scripts (ya cierto en local), (b) canal custom de presentación/eventos/dispositivos/objetos-nombrados (los mensajes 20/23/24/25 retail no lo llevan; habría que registrar una clase de mensaje propia en la tabla `0x6349C0` o cifrarlo dentro del update de campo que ya usamos con `0x4ED510`), (c) cámara del host en el cliente (ya tenemos `RenderGlobals()->camera` del overlay §54).
3. **Vehículos con bots**: hoy el conductor replica (es un jugador); artillero/pasajero bot no viaja — `distributed_own_inventory/vehicle` de OpenCE es el patrón a portar si se quiere en retail CE.

---

## 2. Plano técnico: `opence_bots.dll` universal (independiente de OpenSauce)

### 2.1 Inventario de dependencias actuales (grep real sobre `bots\*.cpp/.hpp`) y dirección directa

**Ya son direcciones directas de `haloce.exe` 1.10.0.621** (verificadas, §9/§38.2/§39–§41 — nada que hacer):
`0x45C0F0` tick; hooks `0x477127`/`0x47755B`; `unit_control 0x566EB0`; consola `0x4C9A63`/`0x4C9DC0`;
`network_game_add_player 0x4E1930`; `update_server_add_player 0x475870`; `0x4E4FC0` broadcast 23;
`0x4E1CC0`/`0x4DD270`/`0x4DF690`/`0x4DF730`/`0x4DF7F0`/`0x4DC740` (msg23-25 + out-of-sync);
`0x4798E0`/`0x47CB30`/`0x47998E`/`0x4799A0` (colas de acción); `0x4E4DA0`/`0x4E4E30`/`0x4E4EF0` (envío);
`0x4E30F0`/`0x4E5CD4`/`0x4E41C0` (máquinas); `0x461AD0`/`0x461D10` (respawn/spawn); `0x4D3830`
`datum_new_at_index`; `0x476340` `player_new`; tablas `0x6349C0` (mensajes), `0x622AC0`/`0x622A90` (def 23),
`0x68CD88/0x68CD90` (update_server_globals); `0x6B47B0` game_connection; `0x815EB0` estado; `0x68CD24` game_engine;
`0x4F1EF0`/`0x4F238A` + `0x457660` (guardas de daño/HUD); `0x4C5D75` (borrado atómico); `0x4E6CC0`/`0x4E6D61`
(puntuación).

**Envueltas por OpenSauce/BlamLib que hay que resolver** (contadas por grep; sustituir por punteros
resueltos en runtime — *no inventar direcciones: verificar con dumpbin/Ghidra antes de usarlas*):

| Símbolo usado (usos) | Qué hace | Estrategia para `opence_bots.dll` |
|---|---|---|
| `Yelo::Objects::ObjectHeader()` / `s_object_header_datum` | Tabla de objetos (base 0x6C69F0 candidata según `offsets.lua` de aLTis) | Sig-scan del patrón del header + verificación con conteo de objetos |
| `blam::object_get_and_verify_type` (32), `object_try_and_get*` | Getters de datum por tipo | Función `object_try_and_get_and_verify_type` del motor: resolver por firma (ya conocemos su semántica por el reverse) |
| `blam::object_new` (3) + `object_placement_data_new` (3) | Crear biped/arma (campaña §66, ítems 4B) | Resolvers: `object_new` y `object_placement_data_new` del motor (existe en OS `EngineFunctions.cpp` como wrapper) |
| `blam::object_delete` (5) | Borrado atómico (§71) | Igual |
| `blam::object_set_position` (1) | Reubicar bots campaña | Igual |
| `blam::object_iterator_new/next` (2/2) | Barridos de tabla | Estructura `s_object_iterator` del motor |
| `blam::datum_new` (1), `datum_new_at_index` (3, ya 0x4D3830), `datum_delete` (3), `datum_try_and_get` (1) | Tablas de jugadores | `datum_new`/`datum_delete`: resolver (mismas tablas `datum` del motor) |
| `Yelo::Players::Players()` / `s_player_datum` / `MachineToPlayerTable()` (64) | Array de jugadores (0x6E1480 candidato), machine_to_player (0x476340 ya resuelta) | Puntero de header de players: resolver por firma; structs ya son copias de BlamLib |
| `Yelo::Networking::NetworkGameClient/Server()` (44) | server/client structs (`client_machines` +0x3F8 etc. ya documentados) | Punteros globales: resolver (los offsets internos ya están verificados en §21–§41) |
| `UpdateServerGlobals()`/`UpdateClientGlobals()` | `0x68CD88`/`0x68CD90` (ya direcciones) | Directo |
| `blam::unit_control` → ya `0x566EB0` | Control | Directo |
| `blam::game_time_get` (18), `game_in_progress` (17), `game_connection` (12), `game_team_is_enemy` (2) | Estado de juego | Resolver por firma (pequeñas; `game_connection` = word 0x6B47B0 ya conocida) |
| `blam::collision_test_vector` (1) | Spawn sin muros (§71) | Resolver (colisiones BSP) |
| `blam::tag_loaded` (3), `tag_get`/`tag_get_name`/`tag_try_get_name` (7), `tag_iterator_new/next` (2) | Tags/iteradores | Resolver (iterador de tags del motor) |
| `Yelo::Scenario::Scenario()`/`CollisionBsp()` (10) | Escenario/BSP para pathfinder | Punteros de la estructura global de tags de escenario: resolver |
| `blam::console_response_printf` (24), `console_printf` (1) | Trazas | Directo vía nuestro hook `0x4C9A63` o `0x4C9DC0` |
| `Yelo::GameState::IsLocal/IsServer` (6) | Modo | Leer `0x6B47B0` directamente |
| `Yelo::Memory::s_datum_base` (3) | Saltos de datum | Constante del motor (resolver/verificar) |
| **Sistema de Settings** (`opence_bots_settings.*`) | XML OpenSauce `<OpenCE><Bots>` | **Sustituir**: INI propio (`GetPrivateProfileString`) o persistencia propia en `%LOCALAPPDATA%`/ junto al EXE |
| **Registro como componente** (`GameSystemComponents.OpenCEBots.inl`, `GameSystems.cpp`) | Ticks de Update/Dispose | **Sustituir**: hooks propios en `0x45C0F0` (ya los tenemos en asm) + `DllMain`/thread propio; nada de GameSystems |
| **`Game/Console.cpp` hook** (`0x4C9A63`) | Comandos `bot_*` | Autónomo (ya usa dirección directa) |
| **`Rasterizer/GBuffer.cpp`** (fix §69) | Colores por equipo en G-Buffer | Desactivar en standalone (cosmético) o re-implementar la guarda dentro de la DLL |
| **`Halo1_CE.vcxproj` imports** (`OpenCE_Bots.props`, `OpenCE_Net.props`) | Build | Sustituido por solución propia (§2.3) |
| Lua 5.4.6 stock (32 `.c`), menú/overlay GDI, `Movement`, pathfinder core | Autónomos | **Ya no dependen de OpenSauce** (port tal cual) |

Direcciones candidatas de `Halo_CE-master\offsets.lua` (aLTis, **verificar contra 1.10.0.621**: algunas
son de PC 1.0): players `0x6E1480`, objetos `0x6C69F0`, `network_server_globals 0x61FB64`, cámara `0x647498`,
ticks/s `0x612190`, gametype `0x5F5498`, `game_state` cabecera de mapa `0x400002E8` (estilo file-offset),
`hash_table_base 0x5AFB34`. Útiles como **pistas de partida** para el sig-scan, no como verdad.

### 2.2 Arquitectura de la DLL universal

- **Capa motor** (`src/engine/halo_api.c/.h`): una única tabla de punteros `s_halo_api` (structs copiados
  de BlamLib ya en `opence_bots_types.h` + resoluciones) poblada por `halo_resolve()` al arrancar:
  1) verificación de build (string de versión `0x565104`/PE timestamp) → tabla fija 1.10.0.621;
  2) fallback por **sig-scan** (patrones tipo los de `mimic_server.lua`: `sig_scan("…")`) para builds
  parcheadas (HAC2/CheApe/carátulas modificadas);
  3) fallo = modo degradado (sin red, solo campaña local) con log claro.
- **Núcleo intacto**: `bots.c`/`bots_combat.c`, pathfinder (`*_core.hpp`), `opence_bots_runtime/bridge/
  tags/map/weapons/vehicles/movement/module/net`, Lua 5.4.6, menú/overlay GDI (ventana layered, §56).
- **Carga universal — PROXY `version.dll` (o `dsound.dll`) LIGERO, mecanismo principal** (dic 2026):
  el proxy `dinput8.dll` ya **no es viable como universal**: cuando OpenSauce está instalado,
  `dinput8.dll` **está ocupado por OS** (nuestro modo actual compite con él), y las versiones nuevas
  de **Chimera (`strings.dll` / `mods\`) chocan con OpenSauce**. El cargador será pues una DLL proxy
  diminuta de **`version.dll`** (o `dsound.dll` si `version` estuviera tomada) que: (1) reenvía
  **todas** las exportaciones estándar de `System32\version.dll` (forwarders o `GetProcAddress` +
  trampolín — con `#pragma comment(linker, "/export:...")`) para no romper a otros módulos que la
  pidan; (2) en `DllMain(DLL_PROCESS_ATTACH)` comprueba que el proceso sea `haloce.exe` (o
  `haloceded.exe`) y hace `LoadLibrary("opence_bots.dll")` + `opence_bots_bootstrap(hModule)`;
  (3) es tolerante a que OpenSauce (`dinput8.dll`), Chimera o Balltze estén presentes — convive con
  cualquiera y solo se desactiva a sí misma si detecta una `version.dll` no-System32 ya cargada
  (evitar doble proxy). Esto funciona igual en `haloce.exe` 1.10 **vanilla o modificado**, sin
  tocar OpenSauce ni Chimera.
  Resto de mecanismos secundarios: (a) proxy `dinput8.dll` (modo actual, solo sin OS), (b) import
  desde OpenSauce, (c) API de tick de Chimera/Balltze, (d) inyector propio
  (`CreateRemoteThread`+`LoadLibrary`), (e) **punto de lanzamiento/inyección opcional en HXE**,
  (f) `haloceded.exe` (tabla de direcciones propia — fase aparte).
- **Integración HXE (opcional)**: el usuario lanza el juego con **`HXE.exe`** (código en
  `C:\Users\CrMar\Desktop\OpenSauce-master\HXE-main`, loader C# de SPV3/HCE; arranque de proceso en
  `HXE-main\src\Process.cs` / `src\Common\ExtProcess.cs`, opciones de HCE en `src\HCE\`). Además del
  proxy, HXE puede servir como **punto de inyección/lanzamiento**: tras crear el proceso de
  `haloce.exe` (suspended), inyectar `opence_bots.dll` (`CreateRemoteThread`+`LoadLibrary`) y
  reanudar; así el bot funciona incluso si algún otro módulo ocupa también `version.dll`.
- **Sin colisiones**: detección de `OpenSauce` (`GetModuleHandle` de sus firmas) y de otras DLLs conocidas
  para no re-instalar JMPs duplicados; todas nuestras escrituras (guards/probes) quedan con
  save/restore como ya hacemos en `Initialize`/`Dispose`.

### 2.3 Estructura de proyecto (Visual Studio)

```
opence_bots\                         (solución VS2013 v120_xp, Win32)
├─ opence_bots.sln
├─ src\core\            bots.c/.h, bots_combat.c/.h, opence_bots_types.h, opence_bots_compat.h,
│                       opence_bots_layout_audit.c, opence_bots_path_api.c, opence_bots_path.h
├─ src\engine\          halo_api.h/.c (tabla de punteros), halo_structs.h (copias de BlamLib),
│                       halo_resolve.cpp (version check + sig-scan), halo_hooks.cpp (JMPs/guards asm)
├─ src\bridge\          opence_bots_bridge.cpp, opence_bots_runtime.cpp, opence_bots_tags.cpp,
│                       opence_bots_pathfinder.cpp (+_core.hpp), opence_bots_map/weapons/vehicles/
│                       movement (hpp+cpp)
├─ src\module\          opence_bots_module.cpp/.hpp, opence_bots_settings.cpp/.hpp (INI nuevo),
│                       opence_bots_lua.cpp/.hpp, opence_bots_menu.cpp/.hpp, opence_bots_net.cpp/.hpp
├─ src\loader\          dllmain.cpp (proxy dinput8 + bootstrap export), loader_inject\ (inyector exe opcional)
├─ third_party\lua54\   (32 .c ya vendorizados)
└─ props\               opence_bots.props (reemplaza OpenCE_Bots.props + OpenCE_Net.props;
                        `CL=/D_CRTIMP=__declspec(dllimport)`, /Zp8 en C de OpenCE, static CRT, /Gz)
```
Regla de packing (lección §7): los `.c` de OpenCE a `/Zp8` con `#pragma pack(push,8)` en los espejos;
el resto del DLL no depende del `/Zp1` de `YeloLib.props` (esa dependencia desaparece con `halo_structs.h`).

### 2.4 Hoja de ruta por fases (sin romper lo logrado)

- **F0 — Congelar y blindar**: tag de build actual (`8460DC6F…`, §73); suite de pruebas manual
  (listen 8 bots + cliente, campaña 15 bots, Firefight) como "contrato de no-regresión".
- **F1 — `halo_api` detrás de los `blam::*`**: introducir la tabla de punteros en el árbol actual
  (una fase de refactor mecánico por archivo, con builds verdes entre pasos). Cero cambios de conducta.
- **F2 — Resolver direcciones**: dumpbin/Ghidra para `object_new`, `object_placement_data_new`,
  `object_delete`, `datum_new`, `datum_delete`, `object_iterator*`, `tag_*`, `Scenario()/CollisionBsp()`,
  `game_time_get`, `game_in_progress`, `game_team_is_enemy`, `collision_test_vector`, headers de
  players/objetos; verificación cruzada con `offsets.lua` (pistas) y con los offsets internos ya
  probados en runtime (§21–§41). Documentar cada una con bytes y cómo se obtuvo.
- **F3 — Settings propias** (INI + hot-reload con F8 existente) y **fuera** el backend XML de OS.
- **F4 — Separar del GameSystems**: registrar `Initialize/Dispose/Update` desde `DllMain` + hooks
  propios en `0x45C0F0`; eliminar el import del `.inl`/`GameSystems.cpp` (dejarlos intactos en el repo
  de OpenSauce; nuestra DLL no los necesita). El fix §69 del G-Buffer se convierte en guarda opcional
  dentro de la DLL (hook propio o desactivado).
- **F5 — Loader universal**: **proxy `version.dll`/`dsound.dll` (principal)** + export
  `opence_bots_bootstrap` + detección de OpenSauce/Chimera/Balltze (coexistencia: `dinput8` ocupado
  por OS; Chimera `strings.dll`/`mods\` choca con OS) + punto de inyección opcional en HXE
  (`HXE-main\src\Process.cs`) + `haloceded.exe` con su propia tabla de direcciones (fase aparte).
- **F6 — Validación cruzada**: misma DLL en vanilla 1.10, 1.10+HAC2, con OpenSauce cargado y en
  dedicado; matriz de humo de F0 en cada una.
- **F7 — (Post) netcode de la auditoría §1.2**: canal control+estado tipo `network_actors.c` para
  bots en clientes, impulses numerados, y — si se decide co-op de campaña retail — el subset de
  `network_coop.c` (presentación/eventos numerados×3/dispositivos/objetos-nombrados) como clase de
  mensaje propia registrada en `0x6349C0`.

**Riesgos**: (1) `haloceded.exe` = binario distinto (todo el mapa de direcciones cambia); (2) builds
modificadas (HAC2) — mitigado con sig-scan + degradación; (3) órdenes de inicialización del motor
si no usamos GameSystems (mitigado: nuestros hooks ya esperan a `game_in_progress`); (4) concurrentes
con OpenSauce cargado (mitigado con detección F5).

---

## 3. Referencias de esta auditoría

- `Opence-nuevo\OpenCE\port\linux\NETCODE.md` (modelo "distributed"), `network_actors.c` (spec AI sync),
  `network_objects.c` (objetos seguidos/vehículos/inventario), `network_coop.c` (co-op completo),
  `network_distributed.c`, `source\networking\network_server_manager.c:1650` (`network_game_server_port_bots`).
- `Halo_CE-master\Old Scripts\ai_sync.lua` (rates/limites aLTis), `Halo_CE-master\offsets.lua` (direcciones).
- `HXE-main\` (HXE.exe, loader C# de SPV3/HCE — `src\Process.cs`, `src\Common\ExtProcess.cs`, `src\HCE\`):
  punto de lanzamiento/inyección opcional del usuario.
- `AGENTS.md` §18–§41 (nuestro netcode retail), `MIMIC_COOP_LUA_GUIDE.md` (mimic/coop-evolved).
- Superficie de dependencias medida por grep sobre `OpenSauce\shared\Include\OpenCE\bots\*.cpp/.hpp` (§2.1).
