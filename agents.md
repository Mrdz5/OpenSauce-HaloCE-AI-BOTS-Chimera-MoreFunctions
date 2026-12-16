# AGENTS.md — Contexto y Reglas de Compilación para OpenSauce

> **Sesión dic 2026 — resumen maestro autocontenido en §38** (rutas, direcciones de `haloce.exe` ya resueltas, estado §33–§37 y checklist de arranque). Consúltalo primero antes de explorar o desensamblar.

## 1. Propósito del Proyecto
Este repositorio contiene el código fuente de **OpenSauce** (extensiones de motor, herramientas y librerías para Halo Custom Edition / BlamLib). El proyecto está escrito principalmente en **C++ heredado (x86 / Win32)** y **C# (.NET Framework)** de la era 2004–2015 (Visual Studio 2008 / 2010 / 2012 / 2013).

## 2. Objetivo Actual (Fase 1: Solo Compilación)
- **Misión única:** Lograr una compilación limpia (0 errores) de las soluciones principales (`.sln`).
- **Restricción estricta:** NO modificar la lógica del motor, offsets de memoria ni funcionalidades del juego. Solo se permiten cambios en:
  - Variables de entorno, rutas de inclusión (`AdditionalIncludeDirectories`), rutas de librerías (`AdditionalLibraryDirectories`).
  - Propiedades de proyecto (`.vcxproj`, `.vcproj`, `.props`, `.vsprops`, `.csproj`) para adaptar toolsets de plataforma o SDKs instalados.
  - Descarga y configuración de dependencias externas (ej. versiones compatibles de Boost, DirectX SDK June 2010, Windows SDK).

## 3. Reglas de Ejecución para el Agente
1. **Inspección inicial:** Antes de instalar o modificar nada, usa herramientas de búsqueda (`grep`, `find`, lectura de archivos) para identificar:
   - Qué archivos `.sln` existen y qué versión de Visual Studio / Platform Toolset exigen.
   - Qué versión exacta de **Boost** y **DirectX SDK** esperan los archivos `.props` o `.vcxproj`.
   - Qué herramientas ya están instaladas en el sistema (ejecutando `vswhere.exe`, `msbuild`, `winget`, `choco`, o revisando `C:\Program Files (x86)`).
2. **Arquitectura:** Todo el código nativo de Halo CE / OpenSauce debe compilarse en **x86 (Win32)**, nunca en x64, ya que inyecta DLLs en ejecutables de 32 bits.
3. **Iteración de errores:** Compila usando `MSBuild.exe` desde la terminal. Si falla, captura los códigos de error (`C1083`, `LNK1104`, `MSB8020`, etc.), diagnostica si falta una ruta, librería o toolset, corrige la configuración y vuelve a compilar.
4. **Control de cambios:** Si el directorio es un repositorio Git, mantén un registro claro de cada archivo de configuración modificado para poder revertirlo si es necesario.

## 5. Entorno de compilación verificado (fase actual)
- Herramientas: Visual Studio 2013 Update 4 (`cl.exe` 18.00.40629), MSBuild 12.0, toolsets `v120`/`v120_xp`.
- Arquitectura: siempre **Win32 / x86**; no usar x64.
- Boost: 1.55.0 en `C:\Program Files (x86)\boost\boost_1_55_0`; binarios `vc120` x86 en `stage\lib` (compilados con `cxxflags=/Gz` para coincidir con `/Gz` del motor).
- SDKs: DirectX SDK June 2010, Visual Leak Detector, WiX Toolset 3.14 y SlimDX 4.0.13.44 (NuGet) disponibles.
- Script de referencia: `build_win32.cmd [solución] [configuración] [plataforma]`; por defecto compila `OpenSauce\OpenSauce_Pc.sln` en `Release|Win32`.
- Configuraciones confirmadas sin errores: `OpenSauce_Pc` `Release|Win32` y `Debug|Win32`; `OpenSauce_HEK` `Release/Debug` + `Guerilla/Sapien/Tool|Win32`; `BlamLib` `Release|Win32`; `OpenSauce_Installer` `Release|x86`.
- Las soluciones Xbox/Xenon requieren el SDK propietario Xbox 360 (`XEDK`), no instalado; no se pueden compilar en este entorno.

## 6. Artefactos generados
- DLL principal de OpenSauce CE: `bin\Release\Win32\Halo1_CE\dinput8.dll` (Release) y `bin\Debug\Win32\Halo1_CE\dinput8.dll` (Debug).
- Librerías estáticas del motor: `lib\Release\Win32\Halo1_YeloLib.lib`, `lib\Release\Win32\Halo1_BlamLib.lib` y sus equivalentes en `lib\Debug\Win32\`.
- HEK/CheApe: `bin\ReleaseGuerilla\Win32\Halo1_CheApe\CheApeDLLG.dll`, `bin\ReleaseSapien\Win32\Halo1_CheApe\CheApeDLLS.dll` y `bin\ReleaseTool\Win32\Halo1_CheApe\CheApeDLLT.dll` (equivalentes `Debug*` para Debug).
- BlamLib / IDE: `lib\Release\x86\BlamLib\BlamLib.dll`, `lib\Release\x86\BlamLib\LowLevel.dll` y `bin\Release\x86\OpenSauceIDE\OpenSauceIDE.exe`.
- Instalador: `bin\Release\x86\OpenSauce_Installer\OpenSauce_Halo1_CE.msi`.
- Símbolos `.pdb` e import libs `.lib` del DLL principal están junto a `dinput8.dll` en cada configuración.

## 7. Registro de cambios (no hay repositorio Git activo)
Archivos de configuración modificados:
- `shared\config\msbuild\Common.Cpp.props`: añadida `$(LocalUserBoostDir)stage\lib\` a `AdditionalLibraryDirectories` del enlazador.
- `OpenSauce\Halo1\Halo1_CE\Halo1_CE.vcxproj`: ajustes de `CallingConvention` en fuentes GameSpyOpen.
- `OpenSauce\Halo1\Halo1_YeloLib\Halo1_YeloLib.vcxproj`: añadidos `7zip\C\Delta.c` y `7zip\C\BraIA64.c`.
- `OpenSauce\shared\config\msbuild\7zip.props`: mismos fuentes 7-Zip añadidos al props.
- `OpenSauce\shared\config\msbuild\GameSpyOpen.props`: items GameSpyOpen preservados y preparados para la compatibilidad de calling convention.
- `BlamLib\BlamLib\BlamLib.csproj`: `HintPath` a `SlimDX.dll`.
- `AGENTS.md`: contexto, reglas, entorno, artefactos y este registro.
- `build_win32.cmd`: script de compilación reproducible.

Dependencias vendorizadas (excluidas por `.gitignore`, no son lógica del motor):
- `OpenSauce\shared\Include\7zip\C\*`: 7-Zip 16.04 con shim local para `CLookToRead2`, `ISzAllocPtr` y alias `vt`.
- `OpenSauce\shared\Include\GameSpyOpen\*`: SDK GameSpyOpen con `gsResultCodes`, callbacks `__stdcall`, alias `GSMD5_*` y guardia para el macro `max`.
- `BlamLib\BlamLib\SlimDX.dll`.
- `shared\Resources\Installer\dxredist\*` y `shared\Resources\Halo1_Shared\CrashRpt\dbghelp.dll`.
- Boost 1.55.0 compilado en `C:\Program Files (x86)\boost\boost_1_55_0\stage\lib`.
- `OpenSauce\shared\Include\OpenCE\source\*`: árbol de OpenCE vendorizado (919 ficheros), del que solo se compilan `bots.c`, `bots_combat.c`, `opence_bots_path_api.c` y `opence_bots_layout_audit.c`; el resto es referencia y auditoría.

Ficheros nuevos de la fase 2 (todos bajo `OpenSauce\shared\Include\OpenCE\bots\`, salvo el `.props`):
- `opence_bots_types.h`, `opence_bots_layout_audit.c`, `opence_bots_compat.h`, `opence_bots_bridge.cpp`, `opence_bots_settings.hpp/.cpp`, `opence_bots_module.hpp/.cpp`.
- `opence_bots_path.h`, `opence_bots_pathfinder_core.hpp`, `opence_bots_pathfinder.cpp`, `opence_bots_path_api.c`, `opence_bots_pathfinder_test.cpp`.
- `opence_bots_runtime.cpp`: traducción de los datums vivos de CE 1.10 a los espejos de OpenCE layout (hito 2B).
- `opence_bots_tags.cpp`: traducción de las definiciones de tags que leen los bots (hito 2B, cola).
- `OpenSauce\shared\config\msbuild\OpenCE_Bots.props` (props aislado, sin tocar los existentes).

Variable de entorno necesaria en el build: `CL=/D_CRTIMP=__declspec(dllimport)` (definida por `build_win32.cmd`).

## 8. Fase 2 — Integración aislada de IA/bots de OpenCE

### Decisión actual
- **Empezar por la IA/bots**, no por el netcode.
- El netcode de OpenCE queda **pospuesto** hasta decidir el ecosistema de servidores destino (OpenCE, GameSpy/RetroSpy/Sapphire, LAN propio). No se debe integrar “a ciegas”.
- Los bots son locales: no cambian mensajes de red ni el protocolo, así que no ponen en riesgo la compatibilidad ya conseguida.

### Reglas de aislamiento
- Todo el código nuevo vive en:
  - `OpenSauce\shared\Include\OpenCE\bots\` (fuentes vendorizadas `bots.c`, `bots.h`, `bots_combat.c`, `bots_combat.h` + el módulo y su puente).
  - `OpenSauce\shared\Include\OpenCE\source\` (árbol de OpenCE vendorizado, solo para compilar los bots).
  - `OpenSauce\shared\config\msbuild\OpenCE_Bots.props` (nuevo props, sin tocar los existentes).
- Los cambios en archivos existentes se limitan a:
  - **una línea de import** de `OpenCE_Bots.props` en `Halo1_CE.vcxproj`,
  - **una línea de include** de `Common/GameSystemComponents.OpenCEBots.inl` en `Common/GameSystemComponent.Definitions.inl`,
  - **una línea de include** de `OpenCE/bots/opence_bots_module.hpp` en `Common/GameSystems.cpp`.
- No modificar lógica del motor, offsets existentes ni structs de Halo CE. Solo añadir hooks y adaptadores nuevos.
- Si algo falla, se revierte eliminando esas tres líneas y los directorios nuevos; la base de Fase 1 debe seguir compilando a 0 errores.

### Estado: hitos 2A, 2B, 2C y 2F completados (módulo compilable y reversible; pathfinding nativo; bots que actúan en el listen server integrado)
`Release|Win32` y `Debug|Win32` de `OpenSauce_Pc.sln` compilan con **0 errores** con el módulo dentro.

Ficheros nuevos del módulo:
- `OpenCE/bots/opence_bots_types.h`: espejos de frontera (C y C++), con `#pragma pack(push,8)`.
- `OpenCE/bots/opence_bots_layout_audit.c`: auditoría de layouts **en tiempo de compilación** (espejos vs. OpenCE, frontera de pathfinding y hueco vs. CE 1.10).
- `OpenCE/bots/opence_bots_compat.h`: shim MSVC 2013 (`HALO_PORT_*`, `snprintf` C99, `__builtin_rint`).
- `OpenCE/bots/opence_bots_bridge.cpp`: el puente; único punto donde se encuentran los dos motores.
- `OpenCE/bots/opence_bots_settings.hpp/.cpp`: settings `OpenCE.Bots` (`Count`, `Skill`, `Teams`, `Trace`).
- `OpenCE/bots/opence_bots_module.hpp/.cpp`: glue del módulo (inicialización, ciclo de mapa, update).
- `Halo1_CE/Common/GameSystemComponents.OpenCEBots.inl`: registro como *project component* (mecanismo sancionado de OpenSauce: no se toca lógica del motor).

Ficheros nuevos del pathfinding (hito 2C):
- `OpenCE/bots/opence_bots_path.h`: frontera neutral (`opence_bots_bsp_surface/edge/vertex`, `opence_bots_path_step`) e interfaz `__cdecl` entre los dos lados.
- `OpenCE/bots/opence_bots_pathfinder_core.hpp`: el núcleo del pathfinder (grafo, caminabilidad, A*, suavizado), sin dependencia del motor: lo comparten el lado del motor y el test.
- `OpenCE/bots/opence_bots_pathfinder.cpp`: lado OpenSauce; lee el `collision_bsp` vivo (`Yelo::Scenario::CollisionBsp()`) y exporta la frontera.
- `OpenCE/bots/opence_bots_path_api.c`: lado OpenCE; responde la API de path que espera `bots.c` (`path_state_new/find/build_path`, `path_smooth`, `path_node_from_hash_table`) y entrega el mapa en las estructuras de OpenCE.
- `OpenCE/bots/opence_bots_pathfinder_test.cpp`: programa de test autónomo (no entra en el build): construye un pasillo de suelos con muros y comprueba grafo, caminabilidad, búsqueda, superficies cerradas y suavizado.

### Hito 2C: pathfinding sobre el BSP de colisión de CE 1.10
CE 1.10 no tiene datos de pathfinding (`pathfinding_surfaces`/`pathfinding_edges` vacíos), así que **no** se portó el subsistema de path de OpenCE (5 ficheros, ~4.500 líneas): se ha escrito un pathfinder nativo sobre el BSP de colisión vivo.

Arquitectura (tres piezas, un contrato):
- **Núcleo** (`opence_bots_pathfinder_core.hpp`, C++ sin motor): el grafo (nodo = superficie de colisión caminable; arista = borde compartido), la búsqueda **A\*** (coste = distancia 3D entre los puntos de entrada, heurística = distancia al destino) y el suavizado. Es un header a propósito: el pathfinder del motor y el test son **el mismo código**.
- **Lado OpenSauce** (`opence_bots_pathfinder.cpp`): lee `Yelo::Scenario::CollisionBsp()` (BlamLib) y lo pasa al núcleo en las estructuras neutras, campo a campo (nunca con un cast).
- **Lado OpenCE** (`opence_bots_path_api.c`): rellena el `path_state` de OpenCE (nodes, hash table, nodo más cercano) y entrega a los bots la estructura del mapa en las estructuras de OpenCE, con la caminabilidad de cada superficie de colisión en los bytes de `pathfinding_surfaces` (bit 6 caminable, bit 7 rompible) que el código de OpenCE lee.

Semántica (verificada contra el código del juego):
- El anillo de una superficie se recorre como lo recorre el código de colisión del juego: `side = (edge.surface_indices[1] == superficie)`, vértice = `vertex_indices[side]`, siguiente = `edge_indices[side]` (`source/physics/collision_bsp.c:439`).
- `collision_surface.plane` es un *designador*: índice con el bit de signo (`LONG_MIN`) que indica si el plano va invertido (`source/physics/bsp3d.h:55`). La normal orientada apunta **hacia fuera** de la superficie.
- **Caminabilidad**: la superficie es caminable si la normal de su plano orientado tiene `k >= 0.5` (suelos y rampas); los muros, techos y Faces muy inclinadas no lo son. El bit de rompible sale de `collision_surface.flags` bit 3.
- **Punto de entrada**: el punto medio del borde cruzado, o un punto del borde más cercano al destino cuando el borde es largo (limitado por el radio de pathfinding). Es la misma regla que la del path de OpenCE (`source/ai/path.c:1579`).
- **Coste**: la distancia entre los puntos de entrada de dos nodos, y la estimación es el coste acumulado más la distancia al destino (`source/ai/path.c:1599-1625`): el A* nativo usa el mismo modelo.
- La búsqueda lee la **copia propia de los bots** de `pathfinding_surfaces` (con las superficies que los bots cerraron ya sin el bit de caminable), así que respeta los obstáculos que aprendieron.
- La cadena se reconstruye por los padres y se trunca a 64 nodos (el bot vuelve a buscar desde donde está).

Desviaciones documentadas respecto al path de OpenCE:
- El suavizado de OpenCE (`path_smoothing.c:527`) es de *evasión de obstáculos* (píldoras, puntos de giro y tangentes) y siempre añade el último paso crudo. Aquí se hace un suavizado equivalente en intención pero distinto: cada cruce se tira hacia dentro de la superficie que entra y se quitan las esquinas innecesarias cuando el tramo recto sigue sobre las superficies del camino (test punto-en-polígono convexo, muestreo a 0,5 unidades), con el tope de 4 pasos de `MAXIMUM_SMOOTHED_PATH_STEPS`.
- La **evasión de obstáculos** de `path_state_build_path` (`path.c:837`, `path_avoid_obstacles`) no se ha portado: el código de `bots.c` ya tiene su propio camino *unavoided* (`bots_build_path_unavoided`) para ese caso.
- El estado de las superficies rompibles ya rotas no es consultable desde BlamLib, así que una superficie rompible no se excluye de la búsqueda.

Test: `opence_bots_pathfinder_test.cpp` se compila y ejecuta a mano (no entra en el build) y valida el núcleo sobre un BSP sintético; pasa con 0 fallos.

### Hallazgos técnicos (verificados sobre el código)
1. **Los datums de runtime de OpenCE NO son ABI-compatibles con Halo CE 1.10.** OpenCE es una reimplementación con su propio modelo de memoria: `object_datum` 0x1A4 vs. 0x1F4 de CE 1.10 (`position` 0x0C vs. 0x5C), `player_datum` 0xD4 vs. 0x200. **Resuelto en el hito 2B sin portar los headers**: `opence_bots_runtime.cpp` traduce campo a campo desde los datums vivos de CE 1.10 a espejos con layout de OpenCE (`opence_bots_types.h`), validados por la auditoría. Portar los headers habría sido más arriesgado y habría roto el "vendorizado sin modificar".
2. **Los bots de OpenCE se crean como *jugadores*** por el código del lobby del servidor de red (`network_game_server_port_bots` en `source/networking/network_server_manager.c`), que es netcode pospuesto. **Resuelto en el hito 2F sin netcode**: el módulo crea los jugadores bot a mano en el roster del servidor, en el array vivo de jugadores y en la cola del servidor (`network_game_add_player`, `datum_new`, `update_server_add_player`), y les inyecta el control con el `unit_control` del retail. Solo funciona en el listen server integrado (servidor local): en una partida con clientes externos los bots no existen.
3. **CE 1.10 no tiene API de pathfinding en OpenSauce/BlamLib** (`blamlib/Halo1/ai/path.hpp` es un stub vacío de 11 líneas). El pathfinding de OpenCE son 5 ficheros (≈4.500 líneas) sobre el BSP de colisión y las superficies rompibles. **Resuelto en el hito 2C** con un pathfinder nativo sobre el BSP de colisión (ver más abajo).
4. **El resultado de colisión SÍ es compatible**: `collision_result` de OpenCE (0x50) es campo a campo el de CE 1.10 y el de `Physics::s_collision_result` de BlamLib. Única diferencia semántica: el motor guarda `node_index` antes que `region_index`, y da un handle salado donde OpenCE usa el índice absoluto. Se traduce campo a campo, nunca con una copia bruta.
5. **BlamLib tiene un error latente**: `blamlib/Halo1/physics/collisions.hpp:46` usa `s_collision_bsp_test_surface_result`, tipo que no existe (el real es `s_collision_surface_result`). El header no se incluye en ningún otro sitio del árbol, por eso nunca se compiló. **BlamLib no se toca**: el puente provee el alias local y usa el header tal cual.
6. **Packing**: el proyecto `Halo1_CE` compila con `/Zp1` (`YeloLib.props`) y las fuentes de OpenCE necesitan `/Zp8`; por eso `OpenCE_Bots.props` fija `StructMemberAlignment=Default` en las `.c` de OpenCE y el header de espejos fija `#pragma pack(push,8)`.
7. **Convenciones de llamada**: `/Gz` en todo el proyecto; `PLATFORM_API` es `__cdecl` en Halo1_CE. MSVC **no decora** las funciones variádicas como stdcall (verificado compilando un caso de prueba): `platform_log` es `_platform_log` y la pila la limpia el llamante. `boolean` de OpenCE es 1 byte. `debug_malloc` es `(unsigned int size, boolean clear, const char *file, long line)`: el orden de argumentos importa.

### Hito 2B: el mundo vivo (datums de runtime traducidos)
`opence_bots_runtime.cpp` implementa los accesores que `bots.c` esperaba del motor. Lee los datums vivos de CE 1.10 por BlamLib y rellena espejos con el layout de OpenCE, campo a campo; los espejos son **buffers de rascado por tick** (se liberan cuando cambia `game_time_get()`), así que ningún puntero de CE se entrega jamás a los bots como si fuera de OpenCE.

Traducciones vivas:
- `object_get*`, `object_try_and_get*`: leen la tabla de headers de objetos viva (`Yelo::Objects::ObjectHeader()`), validan el tipo (los enum de tipos coinciden) y rellenan el mirror de `object_datum`: definición, flags, posición, velocidad, forward/up, esfera envolvente, tipo, equipo, índices de padre/jugador y vitalidades/daño (el bloque de daño de CE está en 0xD8, el de OpenCE en 0x88; los bits de flags coinciden en los campos que los bots leen).
- `unit_get` (vía `object_get*` con `_object_mask_unit`): flags, jugador controlador, armas, granadas y zoom. El bit `active_camouflaged` de OpenCE se deriva de `camo_power` de CE (no hay flag equivalente).
- `biped_get`: superficie de apoyo (campo que BlamLib deja como `UNKNOWN_TYPE` en 0x4D8).
- `weapon_get`, `item_get`: flags, cargadores (`rounds_loaded`, total = cargadas + descargadas) y error de disparo.
- `player_get*`, `data_iterator_*`: leen el array vivo de jugadores; `player_data` apunta a un descriptor interno que solo usa este archivo. Estadísticas: solo `kills[0]` y `deaths` (CE 0x9C/0xAE, OpenCE 0x98/0xAA).
- `object_iterator_*`: recorre la tabla viva de headers, respetando la máscara de tipos y los flags, y entrega índices de datum con sal (los mismos que `DATUM_INDEX_NEW` de OpenCE).
- `unit_get_head_position`: posición del unit + altura de ojos aproximada (0.55 u); `device_get_position`: `position.value` del device (sección CE 0x1F4).
- `global_scenario_get`: escenario sintético en layout de OpenCE con los tres bloques que los bots leen (puntos de inicio, banderas y equipamiento de netgame), copiando solo las posiciones.

Los headers vendorizados siguen **sin modificar** y los tripwires siguen invertidos: si alguien los porta a CE 1.10, la auditoría falla y el puente deja de ser válido a propósito.

**Definiciones de tags (hito 2B, cola completada):** `opence_bots_tags.cpp` implementa `tag_get` para los grupos que `bots.c` usa (armas, proyectiles, objetos, máquinas, unidades) y `tag_block_get_element_with_size`. Los bots reciben **buffers propios**: el tamaño y los offsets son los de OpenCE (volcados con el compilador y validados por la auditoría), y solo se rellenan los campos que leen: `weapon.magazines/triggers` (arrays con los campos `rounds_loaded_maximum`, flags, `initial_rate_of_fire`, `charging_time`, error lower/upper, `projectile.index`), `weapon.zoom_level_count`, `projectile.initial/final_velocity`, `object.references.collision`, `machine.flags` y `unit.grenade_velocity`. `tag_reference.index` está en +0x0C en OpenCE, igual que `tag_index` en BlamLib. Los bloques sintéticos llevan `definition = nullptr`, así que el inline `tag_block_get_element_fast` de OpenCE los indexa directamente sin llamar al stub.

### Qué funciona hoy y qué no
- **Vivo (traducido o independiente del layout):** configuración, log, tiempo y estado de juego, equipos, local game test, nombres de tags, consultas de colisión, **pathfinding** (2C), **el mundo vivo de objetos, unidades, jugadores, armas, ítems, dispositivos y escenario** (2B) y **las definiciones de tags** que leen los bots (2B, cola).
- **En blanco (tripwire):** los accesores directos a memoria de OpenCE (nunca se usan: todo se traduce a espejos).
- **Las acciones de los bots sí se inyectan en el juego (hito 2F):** en el listen server integrado, el módulo calcula el cerebro una vez por tick y escribe el `s_unit_control_data` del bot con el `unit_control` del retail (0x566EB0) al final del `players_update_before_game` del servidor, justo antes de `units_update`. El bot es un jugador vivo del roster del servidor (`machine_index` 1.., `local_player_index = NONE`), así que `bots_update_actions` lo controla de verdad. Sigue siendo **local**: no hay netcode de bots, de modo que en una partida con clientes externos los bots no existen.

### Netcode (diferido)
- No integrar todavía `source\networking\*` ni `port\windows\src\win32_net.c`.
- Cuando se retome, debe hacerse en un `.props` separado distinto (`OpenCE_Net.props`) y con una decisión previa sobre el servidor destino.
- Mezclar bots y netcode en el mismo cambio está prohibido.

### Siguientes hitos (propuestos)
1. ~~**2B — Datums de runtime y definiciones de tags**~~: **hecho** (traducción a espejos de OpenCE layout; ver la sección del hito 2B).
2. ~~**2C — Pathfinding**~~: **hecho** (pathfinder nativo sobre el BSP de colisión; ver la sección del hito 2C).
3. ~~**2D — Jugadores bot**~~: **hecho en parte (hito 2F)**: los bots aparecen y actúan en el listen server integrado (servidor local). Lo que queda pendiente es el netcode de bots (jugadores bot visibles para los clientes de una partida por LAN), que exige la decisión sobre el servidor destino y un `OpenCE_Net.props` aparte. No se mezcla con 2B/2C.

### Verificaciones de la fase 2
- `Release|Win32` y `Debug|Win32` de `OpenSauce_Pc.sln` con el módulo: **0 errores** (`build_2b_tags4.log`, `build_2b_tags_debug.log`; del hito 2B runtime: `build_2b_runtime4.log`, `build_2b_debug.log`; del hito 2C: `build_2c_release3.log`, `build_2c_debug2.log`).
- Prueba de reversión (las 3 líneas de integración comentadas): la base sigue con **0 errores** (`build_2b_revert2.log`; antes `build_2b_revert.log` y `build_2c_revert.log`); las 3 líneas se restauraron después y se volvió a compilar.
- Test autónomo del pathfinder: **0 fallos** (`pathfinder_test_2b2.log`, generado por `opence_bots_pathfinder_test.cpp`).
- La auditoría (`opence_bots_layout_audit.c`) comprueba en compilación todos los espejos de datums, los buffers de definiciones de tags contra los headers de OpenCE (/Zp8), la frontera de pathfinding y los tripwires de CE 1.10.
- Hito 2F: `Release|Win32` con **0 errores** (`build_2f_release3.log`); `dinput8.dll` desplegado en `C:\HALOCE` (SHA-256 `CE3E41ECDC41F5215F5D46D17E0AF003C41B73DA37A46CB5F934218F24A44FCA`), copia anterior en `dinput8.dll.bak_20261202_175939`. La **prueba en runtime sigue pendiente** (ver la sección "Qué falta por comprobar").


### Hito 2F: los bots con acción real en el listen server integrado

**Por qué no salía ninguna traza (y por qué `bot_skill` rebotaba)**
1. El hook de consola estaba dentro de `#if !PLATFORM_DISABLE_UNUSED_CODE`, que en **Release** es falso: la DLL de Release no interceptaba nada y el motor imprimía `Requested function "bot_skill" cannot be executed now`.
2. El manejador solo aceptaba `bot_skill <argumento>` (con espacio y argumento); el comando se escribía solo.
3. Las trazas usaban `console_printf`, que exige `developer_mode >= 4`. Ahora **todas** usan `console_response_printf`.
4. La ruta XML de los settings es jerárquica (el backend es un property tree): el contenedor `OpenCE.Bots` se escribe como `<OpenCE><Bots><Count>1</Count>…</Bots></OpenCE>` dentro de `<OpenSauce>`.

**Direcciones verificadas con Ghidra 12.1.2 headless sobre el `haloce.exe` real** (`C:\HALOCE\haloce.exe`, image base 0x400000; REA no se pudo usar: exige Ghidra >= 12.2):
- Tick del juego `0x45C0F0`: `DAT_006b47b0` == 1 → cliente (`0x477130`), == 2 (servidor) o 0 (local) → servidor (`0x476C30`); después `units_update` (`0x451410`) y, al final, `players_update_after_game` (`0x477560`). El RET del servidor (`0x477127`, seguido de padding `CC`) cae **antes** de `units_update`: es el punto exacto para inyectar el control del bot.
- `unit_control` = `0x566EB0`: EAX = handle de la unidad, EDX = puntero a `s_unit_control_data` (0x40 bytes), argumento de pila = update id (`-1` = ninguno, no escribe `unit+0x4BC`). Copia el control completo a `unit+0x478` solo si `game_connection == 2` (servidor); siempre escribe throttle, facing, aiming, looking y flags.
- `console_process_command` = `0x4C9DC0`: recibe el comando en `edi` y los access flags en la pila; el llamador limpia el argumento (`add esp,4` en `0x4C9A68`). El único call site alcanzable desde el tecleo del comando es `0x4C9A63` (los otros tres son de bajo nivel).

**Lo que hace ahora el módulo** (`opence_bots_module.cpp`):
- Calcula el cerebro **una vez por tick de juego** (`g_actions_tick`), en el hook del servidor (o del cliente) y, como respaldo, en el `Update()` del componente (que además crea los bots fuera del bucle de jugadores del engine).
- Inyecta con `unit_control` (0x566EB0) el `s_unit_control_data` equivalente al `player_action` de OpenCE: `facing = aiming = looking` desde los ángulos, throttle i/j, `primary_trigger`, índices de arma/granada/zoom, `animation_state = in_combat`; si el bot no tiene acción, escribe el control inhibido (igual que OpenCE en `players.c`).
- Crea los jugadores bot en el roster del servidor (`network_game_add_player`), en el array vivo de jugadores (`datum_new`) y en la cola del servidor (`update_server_add_player`, `0x475870`), con `machine_index` = 1.. (BOTS_FIRST_MACHINE con 16 máquinas) y `local_player_index = NONE`.
- Diagnóstico (siempre visible, 1 línea/s como máximo): `OpenCE bots: initialized …`, `OpenCE bots: bot N created …`, `OpenCE bots: tick … | srv … | cli … | players … bots … | actions … | <motivo>`, `OpenCE bots: bot0 action[…]`.
- El buffer de acciones es de 128 entradas (el límite que usa `bots.c` para el índice absoluto del jugador), no 16.

**Consola** (`Game/Console.cpp`): hook en `0x4C9A63` instalado en **Release**; la rutina naked reenvía a `HandleBotCommand` (C++) y, si el comando no es de los bots, cae a `blam::console_process_command` con la misma pila. Comandos: `bot_skill [easy|normal|heroic|legendary]`, `bot_team [ffa|red|blue|balance]`, `bot_count [n]`, `bot_trace [on|off]`.

**Ficheros tocados en este hito**
- `OpenSauce/shared/Include/OpenCE/bots/opence_bots_module.cpp` (diagnóstico, tick único, inyección, respaldo, creación de jugadores, buffer de acciones).
- `OpenSauce/Halo1/Halo1_CE/Game/Console.cpp` y `Game/Console.hpp` (hook de consola en Release + comandos de bots).
- `C:\Users\CrMar\Documents\My Games\Halo CE\OpenSauce\OS_Settings.User.xml` (`<Count>1</Count>`, `<Skill>normal</Skill>`, `<Teams>even</Teams>`, `<Trace>true</Trace>`).

**Verificación**
- `Release|Win32` de `OpenSauce_Pc.sln`: **0 errores** (`build_2f_release3.log`).
- DLL desplegada en `C:\HALOCE\dinput8.dll` (SHA-256 `CE3E41ECDC41F5215F5D46D17E0AF003C41B73DA37A46CB5F934218F24A44FCA`); copia anterior en `dinput8.dll.bak_20261202_175939`.
- Pendiente de la prueba en runtime (aquí no se puede ejecutar el juego): las líneas de traza que envíe el usuario.

### Verificado en el hito 2F sin ejecutar el juego (análisis estático del binario y de la configuración)

- **Bytes del hook de consola** (`C:\HALOCE\haloce.exe`): en `0x4C9A68` hay `83 C4 04` (el retail limpia el argumento que él mismo empujó) y el call de tecleo es `E8 58 03 00 00` en `0x4C9A63` ⇒ el retail `console_process_command` (`0x4C9DC0`) usa `ret` simple y recibe el comando en `edi`. Por eso nuestra rutina naked debe **dejar** el `access_flags` en la pila: `API_FUNC_NAKED_START` (push ebp / mov ebp,esp) + `API_FUNC_NAKED_END(0)` (pop ebp / retn 0) y el `add esp,4*2` solo después de llamar al wrapper.
- **Convención de `unit_control`**: en `0x4770C9` el retail hace `push ecx` (update id), `lea edx,[esp+0x74]` (control data) y `call 0x566EB0` con EAX = handle de la unidad (`player+0xF4` = `slave_unit_index`); nuestra llamada en asm reproduce exactamente eso y limpia el argumento (`add esp,4`).
- **`BOTS_FIRST_MACHINE`**: en el build de `bots.c` vale 1 (`HALO_PORT_MAXIMUM_NETWORK_MACHINES=16` − `BOTS_MAXIMUM=15`), coherente con `k_first_bot_machine = 1` del módulo; `bots_machine_is_bot` acepta las máquinas 1..15 y `bots_update_actions` calcula `bot_index = machine_index - BOTS_FIRST_MACHINE`.
- **Límite del array de acciones**: `bots.c` escribe `actions[absolute_index]` con `absolute_index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS` (128 en nuestro build), por eso el buffer del módulo es de **128** entradas y no 16.
- **Ruta XML de los settings**: el backend es un *property tree* (`c_property_tree_leaf::GetChild` parte el nombre del nodo por los `.`), así que el contenedor `OpenCE.Bots` corresponde a `<OpenCE><Bots>…</Bots></OpenCE>` dentro de `<OpenSauce>`: el `OS_Settings.User.xml` del usuario está bien escrito y `<Count>1</Count>` sí llega al módulo.
- **Registro del componente**: `Common/GameSystemComponent.Definitions.inl` incluye `GameSystemComponents.OpenCEBots.inl` **al final**, de modo que su JMP pisa el de `Players`; `Dispose()` restaura `Players::UpdateForServer/UpdateForClient`. `GameState::Update` llama al `Update()` de cada componente (respaldo) y `InitializeOnStartup()` inicializa los componentes **antes** de `Settings::Load()` (el contenedor se registra a tiempo).
- **Conversión acción → control**: fiel al `players.c` de OpenCE (mismos campos, `facing = aiming = looking`, `throttle.k = 0`, `animation_state = in_combat`, control inhibido con los vectores de la unidad) y con los mismos bits de flags (los de CE 1.10 y los de OpenCE coinciden en 0..14).
- **Build y despliegue**: `Release|Win32` con 0 errores (`build_2f_release3.log`); `C:\HALOCE\dinput8.dll` = SHA-256 `CE3E41EC…`; copia anterior `dinput8.dll.bak_20261202_175939`.

### Qué falta por comprobar (prueba en runtime; aquí no se puede ejecutar el juego)

Checklist, en orden. Cada paso dice qué línea mirar y qué significa si no aparece.

1. **El módulo carga.** Al arrancar el juego debe salir:
   `OpenCE bots: initialized (server hook 0x477127, client hook 0x47755B) - F6 adds one bot, Shift+F6 adds four`
   - Si **no** sale: el componente no se registra o `console_response_printf` no escribe ⇒ revisar el include en `GameSystemComponent.Definitions.inl`.
2. **El comando de consola ya no lo rechaza el motor.** Escribir `bot_skill` (sin argumento) debe responder `bot_skill is normal (easy, normal, heroic or legendary)`; `bot_skill heroic` debe responder `bot_skill is heroic`. Igual con `bot_team`, `bot_count 2` y `bot_trace off` / `bot_trace on`.
   - Si sigue saliendo `Requested function "bot_skill" cannot be executed now`, el hook de `0x4C9A63` no está instalado (o el comando se está escribiendo por otra vía, p. ej. el editor de HaloScript).
3. **Corre el hook del servidor integrado.** Entrar en partida **desde el menú** (listen server) y esperar la línea de estado:
   `OpenCE bots: tick N | srv X cli Y | players P bots B (want 1) | actions A | <motivo>`
   - `srv` debe crecer (1 por tick) y `cli` quedarse en 0. Si crece `cli` y no `srv`, el hook del cliente es el que corre y el del servidor no.
   - El motivo debe ser `acting`. Si dice `no game in progress` o `this machine is neither the local game nor the server`, `game_in_progress()` / `GameState::IsServer()` no reconocen el listen server.
4. **El jugador bot existe.** Debe salir:
   `OpenCE bots: bot 0 created (player N, machine 1, roster slot N)`
   - `network_game_add_player failed …` ⇒ el roster del servidor no admite el bot (límite de jugadores o lista de partida).
   - `datum_new failed …` ⇒ no hay hueco en el array de jugadores.
   - `the player datum of bot 0 is null` ⇒ el datum se creó pero no se puede leer.
   - Si no sale ninguna línea de creación, `Count` no llega a 1: revisar `OS_Settings.User.xml` o usar `bot_count 1`.
5. **La unidad del bot existe y el motor le aplica el control.** En la traza del bot, el campo `unit[… moved=…]`:
   - `moved > 0` ⇒ el motor aplicó el control y el bot se mueve.
   - `moved = 0` con throttle distinto de 0 ⇒ el motor ignoró el control (revisar `game_connection` y si la unidad es la del bot).
   - `unit no` ⇒ el bot no tiene unidad (no ha spawneado): revisar el spawn (`player_added`).
6. **El cerebro de OpenCE actúa.** `OpenCE bots: bot0 action[flags=0x… thr=…/… yaw=… wpn=… trig=…]` y `actions` ≥ 1 en la línea de estado.
   - `bot0 has no action (unit yes, enemy no)` ⇒ el bot no ve enemigos (normal si la partida no ha empezado o está solo sin línea de tiro) y no se mueve.
   - Si `actions` es 0, `bots_update_actions` no está controlando a nadie: el `machine_index` del jugador bot no cae en el rango de bots o `network_game_is_splitscreen_local()` devuelve falso.
7. **Pathfinding.** Si el bot tiene enemigo pero no se mueve (`moved = 0`, `thr = 0/0`), el problema está en el pathfinding (`opence_bots_path_api.c` / `opence_bots_pathfinder.cpp`), no en la inyección: el propio `bot0 action[… thr=0/0]` lo delata.
8. **Prueba final de juego** (necesita al menos un enemigo humano): que el bot se mueva, dispare, mate y aparezca en el marcador.

**Tabla de interpretación rápida de la línea de estado**

| Síntoma | Significa | Siguiente paso |
|---|---|---|
| no hay `initialized` | el módulo no cargó | registro del componente |
| `srv 0` | el hook del servidor no corre | JMP en `0x477127` / `PTR_PLAYERS_UPDATE_BEFORE_GAME_SERVER_HOOK` |
| `bots 0` | el jugador bot no se creó | punto 4 |
| `actions 0` | `bots_update_actions` no controla a nadie | `machine_index` / `network_game_is_splitscreen_local` |
| `bot0 has no action (unit no)` | el bot no tiene unidad | spawn del jugador bot |
| `bot0 action[… thr=0/0]` | el bot no se mueve | pathfinding o absence de enemigos |
| motivo `bots are disabled (Count is 0)` | los settings no llegaron | `OS_Settings.User.xml` (`<OpenCE><Bots>`) |

**Cómo seguir si algo falla**: los mensajes del módulo son de una línea por segundo y con el motivo explícito; con esas líneas se localiza el punto exacto (hook, creación del jugador, spawn de la unidad, cerebro o pathfinding) sin más instrumentación.

Nota: el netcode de bots (bots visibles para los clientes de una partida por LAN) sigue pospuesto y **no** se mezcla con este hito.

## 9. Direcciones verificadas de `haloce.exe` 1.10 (imagen base 0x400000)

Verificadas desensamblando el ejecutable real `C:\HALOCE\haloce.exe` con `dumpbin /disasm:nobytes` (VS 2013) y comprobando los bytes con un lector de PE propio. No se usó Ghidra (REA exige >= 12.2) ni se ejecutó el juego.

| Dirección | Qué es | Uso en el módulo |
|---|---|---|
| `0x45C0F0` | Tick del juego. `game_connection` (word en `0x6B47B0`): 0 (local) y 2 (servidor) llaman a `0x476C30`; 1 (cliente) llama a `0x477130`; después `units_update` (`0x451410`) y, al final, `players_update_after_game` (`0x477560`). | Orden de ejecución: el control de los bots se escribe antes de `units_update`. |
| `0x476C30` | `players_update_before_game` del servidor/local. Termina en `ret` en `0x477127` (con padding `CC` hasta `0x477130`). | **Punto de hook del servidor**: `0x477127` (`PTR_PLAYERS_UPDATE_BEFORE_GAME_SERVER_HOOK`). |
| `0x477130` | `players_update_before_game` del cliente. Termina en `ret` en `0x47755B`. | **Punto de hook del cliente**: `0x47755B` (`PTR_PLAYERS_UPDATE_BEFORE_GAME_CLIENT_HOOK`). |
| `0x566EB0` | `unit_control`: EAX = handle de la unidad, EDX = puntero a `s_unit_control_data` (0x40 bytes), argumento de pila = update id (`-1` = ninguno; el llamante limpia 4 bytes). Solo copia el bloque completo a `unit+0x478` si `game_connection == 2`; throttle, facing, aiming, looking y flags se aplican siempre. | Inyección del control del bot. El módulo además escribe `unit->unit.control_data` para no depender de esa rama. |
| `0x4C9A63` | Call site de `console_process_command` (`0x4C9DC0`) desde el tecleo de consola (el llamador limpia el argumento). | Hook de los comandos `bot_*` en `Game/Console.cpp` (Release incluido). |
| `0x4E1930` | `network_game_add_player`: EAX = `network_player`, un argumento de pila = `network_game`, resultado en AL. | Alta del bot en el roster del servidor. |
| `0x475870` | `update_server_add_player`: EAX = handle de jugador, sin argumentos de pila. | Cola de actualización del jugador bot. |
| `0x461AD0` | Comprobación de si un jugador puede reaparecer (`slave_unit_index == -1`): mira `quit_out_of_game` (0xD5), muertes (0xAE), estado de partida (`0x815EB0`), `respawn_time` (0x2C) y reparte los spawns por tick con `player_index & 31`. | El motor llama a esto por cada jugador sin unidad dentro del bucle de `0x476C30`. |
| `0x461D10` | Spawn de jugador: si `game_engine` (`0x68CD24`) tiene función en `+0x74`, la llama con el índice de jugador (el `player_spawn` del motor de juego). | El motor spawneará la unidad del bot en el tick siguiente a crearlo. |

**Datos del control que construye el propio motor** (vistos en `0x4770AD`-`0x4770CE`): `animation_state = 3`, `aiming_speed = 0`, `control_flags = 0`, `primary_trigger = 0`, throttle desde el control local (`0x631D04`) y facing/aiming/looking copiados de los vectores deseados de la unidad. El módulo replica exactamente esos campos para el bot.

## 10. Resumen de red de los bots (para la fase 3)

- `BOTS_FIRST_MACHINE = HALO_PORT_MAXIMUM_NETWORK_MACHINES - BOTS_MAXIMUM` (`bots.h:19`). Con el build actual de `bots.c` (`OpenCE_Bots.props`: `HALO_PORT_MAXIMUM_NETWORK_MACHINES=16`, `BOTS_MAXIMUM=15`) vale **1**; en un servidor OpenCE de 128 máquinas vale **113**. El módulo **no lo asume**: lo deriva en runtime con `bots_network_player(0, &probe).machine_index` (el mismo valor que usa `bots.c` para `bot_index = machine_index - BOTS_FIRST_MACHINE`).
- Los bots son jugadores del roster del servidor: `machine_index = BOTS_FIRST_MACHINE + bot_index`, `local_player_index = -1`, `controller_index = 0`, `player_list_index` asignado por `network_game_add_player`. `bots_update_actions` recorre `player_data` y solo atiende a jugadores con `local_player_index == NONE` y `bots_machine_is_bot(machine_index)`.
- El array de acciones se indexa por el **índice absoluto** del jugador (`DATUM_INDEX_TO_ABSOLUTE_INDEX`) y `bots.c` lo acota con `HALO_PORT_MAXIMUM_NETWORK_PLAYERS` (128 en este build); el módulo usa un buffer de 128 entradas.
- Mensajes del protocolo (enum `network_messages.h`): `_message_server_game_update` = **20** (tick del host: `update_number`, `random_seed`, `game_time`), `_message_server_add_player_ingame` = **21** (alta de un jugador/bot en partida, lleva el `network_player` completo), `_message_client_game_update` = **25** (acciones por tick de cada máquina). El plan detallado está en `BOTS_NETCODE_PLAN.md`.
- El netcode de bots sigue **pospuesto**: la fase actual es solo listen server local; los bots no viajan a clientes externos.

## 11. Traza a disco del módulo (diagnóstico)

`opence_bots_module.cpp` escribe `C:\HALOCE\opence_bots_trace.log` con `fopen(..., "a")` + `fflush` por línea, **independientemente** del setting `Trace` (que solo controla el eco a consola). Registra: instalación de hooks (`0x477127`, `0x47755B`, `0x566EB0`), límites de jugadores/máquinas, `bots_wanted_count()` y `bots_machine_is_bot(...)`, cada entrada de `Update()` y de los hooks de servidor/cliente (con `game_connection`, `game_in_progress`, `game_engine_running`, `network_game_is_splitscreen_local` y el motivo de `MayActReason()`), y una línea por segundo con el estado del bot 0: acción del cerebro, control real de su unidad, desplazamiento y enemigo más cercano.

Además de llamar a `unit_control` (`0x566EB0`), la inyección escribe el mismo `s_unit_control_data` en `unit->unit.control_data` (`0x478`), de modo que el movimiento y el disparo no dependen de la rama interna `game_connection == 2` de `unit_control`.

Verificación de esta instrumentación: `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_2f_trace.log` y `build_2f_trace2.log`). DLL desplegada en `C:\HALOCE\dinput8.dll` (SHA-256 `D1BE977474B0AF5F5B6FFB9891005221D310AEBC69A0A8E12942B7087CCAF4C8`); copia anterior en `dinput8.dll.bak_20261204_105819`. `OS_Settings.User.xml` queda con `<Trace>true</Trace>` y `<Count>4</Count>`.

## 12. Hito 2F — corrección del salto de datums (por qué los bots no actuaban)

**Síntoma** (traza del usuario): los 4 bots existían, tenían unidad y veían enemigo, `gates engine 1 splitscreen_local 1` y `acting`, pero `actions 0` y `action MISSING` en el bot 0 en todos los ticks.

**Causa**: `opence_bots_runtime.cpp` comparaba el salt de un handle con `base->GetHeader()`, que en BlamLib es `int16` (`memory/datum_index.hpp`: `typedef int16 salt_t`). Un identificador de datum con el bit alto puesto (el del jugador bot era `0xEC71`) se lee como negativo (`0xFFFFEC71`), así que la comparación `unsigned short salt != int16 header` era cierta y `datum_get` devolvía `nullptr`. `data_iterator_next` terminaba en el primer jugador con ese salt (el bot 0), de modo que `bots_update_actions` no recorría a ningún bot y no escribía ninguna acción. El mismo fallo afectaba a `object_get_and_verify_type`.

**Corrección**: comparar los 16 bits del header, no el valor con signo extendido (`static_cast<unsigned short>(header.GetHeader())`), en `datum_get` y en `object_get_and_verify_type`.

**Diagnóstico añadido**: cuando `bots_update_actions` no escribe ninguna acción, la traza emite una única línea `brain gate: ...` (como máximo una vez por segundo) con los dos guards que comprueba `bots.c` (`game_engine_running`, `network_game_is_splitscreen_local`) y con el primer jugador bot resuelto por el propio `datum_get` del puente (`reaches datum yes/no`).

**Verificación**: `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_2f_salt2.log`; `build_2f_salt.log` fue el primer intento, con un error de tipos en la propia línea de traza, ya corregido). DLL desplegada en `C:\HALOCE\dinput8.dll` (SHA-256 `3109BE9C807BBB4B3469FBD7FDE17098F8E2A1FADC1970E6ED24173838E49CE1`); copia anterior en `dinput8.dll.bak_20261204_113244`.

## 13. Hito 2G — crash en `0x004E6D61`, límite de 15 bots y traza condicional

**Síntoma** (partida listen server en bloodgulch, 1 humano + 4 bots, ~90 s / tick ~3630): `ExceptionCode 0xC0000005` en `ExceptionAddress 0x004E6D61`.

**Causa** (verificada desensamblando `haloce.exe`): la función `0x4E6CC0` (llamada desde la ruta de puntuación `0x47C9F0`, a su vez llamada desde `0x472F73`) busca la máquina del jugador en `server->client_machines[]` (`[0x6B7364]+0x3F8`, 16 slots de `0x60`, `machine_index` en `+0xC` → `+0x404`). Si no la encuentra, salta a `0x4E6D61` con `edi = 0` y ejecuta `mov eax,[edi+0x5C]` (`machine_key` en `+0x5C`): lectura en la dirección `0x5C` → access violation. El motor asume que todo jugador tiene máquina en la tabla; un bot (máquina 1..15, creada sin conexión de red) rompía ese invariante. Hay dos sitios más con el mismo patrón (`0x4E6F1A` y `0x4E6FFA`, en los manejadores de mensajes) que el helper `0x4E3C80` tampoco protege.

**Corrección** (en `opence_bots_module.cpp`, sin tocar código del motor): cada máquina de bot recibe su slot en `server->client_machines[]`, rellenado como lo hace `network_game_server_add_client_machine` (`0x4E41C0`) pero **sin conexión**: `connection = nullptr`, `machine_index` del bot, `flags = 1`, `has_players = true`, `machine_key` nuevo del contador global `0x6B7378` (el mismo que usa el add; una key que ninguna máquina real tuvo, así los lookups por key no encuentran nada y salen limpios). Con ello los lookups encuentran el slot y el motor se comporta como con una máquina sin conexión, que es un caso que ya contempla: el envío a máquina (`0x4E4DA0`) sale en `connection == null`, el bucle por tick de máquinas (`0x4E4A70`) salta las máquinas sin conexión, y la difusión (`0x4E4E30`) salta las que no tienen el bit `is_joined_to_game`. Los slots se reafirman cada tick (`EnsureBotMachines()` en los hooks de servidor/cliente y en `EnsureBotPlayers()`) y se liberan al cambiar de mapa (`ReleaseBotMachines()` en `DisposeFromOldMap`). `maximum_players` se sube de 1 a 16 (no a 8) para que quepan 1 humano + 15 bots.

**Límite de bots**: de 4 a **15** (16 slots de máquina menos la máquina del humano). La constante vive en `opence_bots_settings.hpp` (`k_bots_maximum = 15`, el `BOTS_MAXIMUM` de `bots.h`) y la usan el clamp de `PostLoad`, el comando `bot_count` de consola, el módulo (`k_maximum_bots`) y la tecla: **F6 = +1, Shift+F6 = +4, tope 15**.

**Traza a disco condicional**: `C:\HALOCE\opence_bots_trace.log` solo se abre/escribe mientras `<Trace>true</Trace>` esté activo (la sección 11 queda superseded: antes se escribía siempre). `TraceFileUpdate()` abre el archivo al activarse el setting y lo cierra al desactivarse, de modo que se puede cambiar en caliente; `TraceFile()` lo invoca antes de escribir. En `Initialize()` el registro de settings va ahora antes de `TraceFileOpen()`.

**Verificación**: `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_2f_crashfix.log`). DLL desplegada en `C:\HALOCE\dinput8.dll` (SHA-256 `ABB38617A268E87E373008EE8934056467BE1486FB3F27A929DDCF72CB089E6B`); copia anterior en `dinput8.dll.bak_20261204_134350`. `opence_bots_trace.log` antiguo eliminado. Pendiente la prueba en runtime por el usuario.

## 14. Hito 2H — segundo crash en `0x004E466F`: los slots de bot necesitan conexión válida

**Síntoma** (listen server en bloodgulch, pulsar F6 para el primer bot): `ExceptionCode 0xC0000005` en `ExceptionAddress 0x004E466F`, inmediato.

**Causa** (verificada desensamblando `haloce.exe`): el bucle de stall `0x4E4640` (llamado desde `0x4E2478`) recorre los slots ocupados de `server->client_machines[]` y, si `should_be_removed` (`+0x10`) es 0, lee `connection` (`[esi]`) y luego `mov eax,[edi+0xA8C]` en `0x4E466F` **sin comprobar null**. `0xA8C` es `s_network_connection::flags` (bit 4 = `_connection_closed_bit`, ver `OpenCE/source/networking/network_connection.c:242`); el test es `shr eax,4; not al; test al,1`. El mismo deref sin null-check existe en la ruta de mensajes entrantes `0x4E21F0` (bucle `0x4E2270`, lectura en `0x4E2279`) y en el bucle por tick `0x4E4A10` (`0x4E4A76`). Con `connection = nullptr` (el fix del hito 2G) esas lecturas caen en `0xA8C` → access violation. Solo el envío a máquina (`0x4E4DA0`, check en `0x4E4DD7`) y la difusión (`0x4E4E30`, check en `0x4E4E5E` + exige flag bit1 `is_joined_to_game` en `0x4E4E68`) toleran conexión nula.

**Corrección** (en `opence_bots_module.cpp`, sin tocar código del motor): los slots de bot ya no usan `connection = nullptr`, sino que **comparten la conexión del slot de la máquina host** (`machine_index == 0`; en listen server es la conexión loopback local, siempre un puntero válido) vía el helper nuevo `HostConnection()` (busca el slot con `machine_index == 0` y `connection != null`, con fallback a cualquier slot vivo). Así todos los bucles que leen `[connection+0xA8C]` ven la misma conexión que el slot del host —comportamiento idéntico al de una partida sin bots— y los caminos que no deben actuar sobre un bot se saltan por campos del slot, no por la conexión: la difusión exige el bit `is_joined_to_game` (los bots tienen `flags = 1`) y el envío directo se salta en conexiones locales (`[connection+0xA98] == 1` = `is_local_connection`). `EnsureBotMachine` también re-asserta la conexión si un slot de bot ya existente la tiene a null. `0x4E24F0` (llamado por tick para cada slot con conexión no cerrada) solo hace bookkeeping del stall (`+0x10/+0x14/+0x18`) y es el mismo que ejecuta para el slot del host.

**Verificación**: `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_2f_crashfix2.log`; `opence_bots_module.cpp` recompilado). DLL desplegada en `C:\HALOCE\dinput8.dll` (SHA-256 `5A69DCAFD3C655F0EFB71B750154431CB2A0EA5B6378969402939C9F3BED40D3`); copia anterior en `dinput8.dll.bak_20261204_161514`. `opence_bots_trace.log` antiguo eliminado. Pendiente la prueba en runtime por el usuario.

## 15. Hito 2I — traiciones/puntuación negativa en FFA (equipo de los bots) y auditoría de los "bots fantasmas"

**Síntoma** (listen server, slayer FFA con 11 bots): todos los kills bot→bot aparecían en el killfeed como `"X was betrayed by Y"` y en el marcador (Tab) los bots acababan con puntuación negativa (-1, -5, -6, -11) mientras el host sumaba positivo.

**Causa raíz** (verificada en el código vendorizado de OpenCE): `CreateBotPlayer` dejaba a cada bot con `team_index = 1` hardcodeado (el default de `player_new`, `players.c:1271`), porque la ruta retail de alta mid-game llama a `game_engine_player_added` (`network_client_manager.c:2101`) y el módulo no. Ese falta es la que asigna el equipo real: en FFA `team_index = slot absoluto del jugador` (`game_engine.c:7659`), en juego por equipos alterna 0/1. El crédito de kill lo decide `game_statistics.c:136-137`: `friendly_fire = !game_team_is_enemy(equipo_muerto, equipo_killer)`, y `game_team_is_enemy` (`game_allegiance.c:192`) solo marca "no enemigo" en la diagonal del `friendly_bitvector` (mismo equipo). Con todos los bots en team 1, bot→bot = mismo equipo = friendly fire → killfeed `_game_engine_message_killed_by_player + friendly_fire` = "betrayed" (`game_engine.c:5271`) y slayer `score -= 1` (`game_engine_slayer.c:507`). Además el `team_index` del bot se propaga a su unidad en el spawn (`players.c:1493`: `unit->object.owner_team_index = player->team_index`), así que toda la resolución de daño/daño amigo entre bots pasaba por equipos idénticos.

**Corrección** (en `opence_bots_module.cpp`, sin tocar el motor): helper nuevo `BotTeamForSlot(slot)` que replica `game_engine_player_added` — FFA (`!server->game.game_variant.universal_variant.teams`) → team = slot absoluto del jugador; juego por equipos → según el setting `OpenCE.Bots.Teams`: `"even"` balancea como el add path del motor (cuenta la roster por equipo, `network_server_manager.c:2760-2773`), `"against"` (bot_team red/blue) → el equipo contrario al del humano. `CreateBotPlayer` lo aplica tras `network_game_add_player` (que asigna el `player_list_index`): parchea `server->game.players[slot].team_index`, `bot.team_index` y `player->team_index`/`player->network_player.team_index`; también inicializa a NONE los campos que `initialize_player_multiplayer_data` pone (`engine_state_messsage.message_index`, `source_teleporter_netgame_index`; `datum_new` ya pone a cero el resto). `EnsureBotMachines()` re-asserta cada tick en FFA que `player.team_index == slot` (por si el motor lo reescribe). El mensaje de consola de creación ahora incluye el team.

**Auditoría de los "bots fantasmas"** (impactos sin daño real / biped no visible): el spawn de la unidad del bot lo hace el motor por su ruta normal (`players_update_before_game` → `player_spawn`, `players.c:4967-4983` y `1370+`: `object_new` del biped MP, `owner_player_index`, `owner_team_index = player->team_index`, `unit.player_index`, `player->unit_index`), así que los bipeds de los bots son objetos normales de la tabla compartida del listen server y se renderizan; los proyectiles los spawnea el engine al disparar el arma real del bot. La única vía por la que el motor juega efectos de impacto pero no aplica daño es la de daño amigo (`damage.c:1756-1769` + `game_engine_friendly_damage`): mismo equipo y friendly fire off/shields. Con el fix de equipos, en FFA todos los jugadores quedan en equipos distintos (cada uno su slot) → todos enemigos → el daño bot→host y bot→bot se aplica y los kills puntúan +1. Si tras el fix persiste algún síntoma fantasma, el siguiente paso es el log de traza (`<Trace>true</Trace>`): la línea por segundo incluye `unit ctrl[...] pos[...]` de cada bot para ver si la unidad existe, se mueve y dónde está respecto a los impactos.

**Verificación**: `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_2h_teams.log`; `opence_bots_module.cpp` recompilado). DLL desplegada en `C:\HALOCE\dinput8.dll` (SHA-256 `BE6CEAF80C788A41463940E4148DAA9A00B23628B0C7BE38DAC32D51687D772C`); copia anterior en `dinput8.dll.bak_20261204_191030`. `opence_bots_trace.log` antiguo eliminado. Pendiente la prueba en runtime por el usuario (killfeed sin "betrayed" en FFA, scores positivos, daño real host←bot).

## 16. Hito 2J — instrumentación del "bot fantasma" (impactos sobre el humano sin daño)

**Síntoma tras el fix de equipos** (listen server, FFA, 15 bots): el humano recibe impactos constantes (fogonazo verde en el visor, flechas rojas de daño en el HUD y sonido de golpe cuerpo a cuerpo encima suyo) sin perder escudo ni vida, y sin ningún bot visible ni en el radar ni disparando hacia esa posición. Se sospechan dos causas internas: que un bot resuelva el `unit_index`/`player_index` del humano como suyo (y le escriba `unit_control` con trigger/melee), o una unidad huérfana/no renderizada ligada al jugador local.

**Instrumentación (sin adivinar)**. Todo se escribe en `C:\HALOCE\opence_bots_trace.log` con `<Trace>true</Trace>`, y se refleja en consola cuando el trace está activo.

- `opence_bots_runtime.cpp`: nuevo accesor `opence_bots_player_mirror(long absolute_index)` (`extern "C" __stdcall`) que refresca y devuelve el mirror de jugador que **bots.c** lee (unit, local player index, machine, team). Es el valor real que ve el cerebro, no el del motor.
- `opence_bots_module.cpp`:
  - `LocalPlayer()`/`IsLocalPlayer()`: el jugador humano es el único con `local_player_index != NONE` (los bots se crean con -1).
  - `[COLLISION]` (en `InjectActions`, cada tick, con guarda de 1 s): un bot que resuelve a la **unidad del humano** (`player.slave_unit_index == human unit`) o a una unidad cuyo `unit.controlling_player_index` es el jugador humano; su control **no se entrega** en ese caso (no se puede escribir melee/trigger en la unidad del humano) y se registra el evento. También `[COLLISION] bots.c wrote an action for the HUMAN player` si el array de acciones del cerebro trae una acción para el slot del humano (prueba de que bots.c lo trata como bot).
  - `[ATTACK_HUMAN]` (en `InjectActions`, 1 línea/s por bot): cuando el bot dispara (`primary_trigger > 0.05` o bit `_unit_control_primary_trigger_bit`) o hace melee (bit `_unit_control_melee_bit`) y el humano está a ≤30 u dentro de un cono de 45° de su facing (o a ≤3 u, alcance de melee). Incluye posiciones, `dist`, `aim_error`, `melee/fire`, y `enemy` calculado con `game_team_is_enemy(team_bot, team_humano)`.
  - `[HUMAN]` (1 línea/s en `TraceStatus`): jugador/unidad del humano, posición, escudo/vida, `damage.flags` (`killed`, `cannot_damage` decodificados), `object.flags` (hidden), el `control_data` real de su unidad (flags y trigger, para ver si alguien se lo escribe), la unidad más cercana y su distancia, y `bots_machine_is_bot(machine del humano)` del propio bots.c.
  - `[UNITS]` (cada 5 s, `TraceUnits`): todas las unidades del mapa con `unit handle`, `player` (`controlling_player_index`), `team`, posición, `dist_human`, `flags` (hidden/connected), `damage.flags`, `cannot_damage`, escudo/vida y `control_data`. Detecta un biped encima del humano, una unidad huérfana o una unidad bajo el mapa.
  - `[MIRROR]` (cada 5 s): por cada slot, los valores del motor frente a los del mirror de bots.c (local, machine, team, unit) y si la acción existe; incluye `bots.c says a bot` (resultado de `bots_machine_is_bot` sobre la machine del mirror). Un mirror que convierte al humano en bot o que le asigna la unidad equivocada sale aquí.

**Verificación**: `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_2i_trace4.log`; `opence_bots_module.cpp` recompilado). DLL desplegada en `C:\HALOCE\dinput8.dll` (SHA-256 `534077862A60782682FCB515A49EBFD36A0A7B8D0DB7A51B3D082BC2CCDC6DDB`); copia anterior en `dinput8.dll.bak_20261204_195249`. `opence_bots_trace.log` antiguo eliminado. `OS_Settings.User.xml` con `<Count>15</Count>` y `<Trace>true</Trace>`. Pendiente la captura en runtime por el usuario.

**Qué buscar en el log** (15 s de partida bastan): `[COLLISION]` (bot apuntando a la unidad del humano o cerebro actuando sobre el humano); `[ATTACK_HUMAN]` con `dist < 3` y `enemy 0` (golpes amistosos sin daño); `[UNITS]` con un biped `dist_human < 1` (fantasma encima); `[HUMAN]` con `ctrl flags` cambiando sin input (control inyectado) o `cannot_damage 1`; `[MIRROR]` con `bots.c says a bot: 1` en el slot del humano.

## 17. Hito 2K — identidad local de los bots: el HUD del humano mostraba el daño de los bots

**Síntoma** (listen server, FFA y Team Slayer, 15 bots): cuando el humano disparaba a un bot (p. ej. sniper a `Hall (2)`), el HUD del humano mostraba las flechas rojas de daño + fogonazo verde + sonido de impacto en primera persona, sin pérdida de escudo/vida y sin atacante visible.

**Causa verificada en `haloce.exe` 1.10** (dumpbin, imagen base 0x400000):

- El despacho de efectos de daño (`0x4F1EF0`, bucle `0x4F2320`) lee la unidad dañada, toma `eax = [object+0x218]` (`unit.controlling_player_index`, `0x4F238A`) y, si el jugador víctima existe, según `game_connection` (`[0x6B47B0]`): 0 (local) → `player_effect_start` (`0x457660`) con `eax =` víctima; 2 (servidor/listen) → `network_damage_player_effect` (`0x457530`) salvo flag local, que también envía a la máquina de la víctima. Un slot de máquina bot comparte la conexión loopback del host (fix del hito 2H), así que el mensaje de efecto llegaba al propio host y dibujaba las flechas en su HUD.
- `player_effect_start` (`0x457660`) resuelve la víctima y lee su `local_player_index` (+2): si valiera 0, dibujaría en el slot local 0 (el humano).

**Fix aplicado (solo hooks/adaptadores nuevos, sin tocar lógica del motor ni offsets existentes):**

- `opence_bots_module.cpp`:
  - `IsBotPlayerIndex(int32)` (`__stdcall`, llamado desde las guardas naked): dado un handle de jugador, valida índice/salt y comprueba que la máquina del jugador esté en `[FirstBotMachine(), +k_bots_maximum)`. Al detectar un bot, registra **una vez por bot** (máscara `g_bot_effect_reported`) la supresión en trace y consola.
  - Guarda naked `DamageEffectDispatchGuard` en `0x4F238A` (sobrescribe los 5 primeros bytes de `mov eax,[eax+218h]`, de 6): si la víctima es bot, salta a `0x4F2427` (siguiente objeto dañado) sin ejecutar ni `player_effect_start` ni `network_damage_player_effect`; si no, recrea `eax` y salta a `0x4F2390`.
  - Guarda naked `PlayerEffectStartGuard` en `0x457660` (sobrescribe `mov ecx,ds:[0x815920]`, 6 bytes): si el jugador es bot, `ret` inmediato (la pila no se tocó); si no, ejecuta la instrucción original y salta a `0x457666`. Defensa en profundidad para el resto de llamadas a `player_effect_start`.
  - `EnsureBotMachines` (cada tick): re-assert de `player.local_player_index = -1` para bots vivos; si el motor lo cambió, se restaura y se reporta una vez por bot (máscara `g_local_overwrite_reported`, línea de consola + trace) — prueba de si el motor lo pisa.
  - FFA: `BotTeamForSlot` devuelve ahora `-1` (NONE) en vez del slot propio (2..15). `game_team_is_enemy` (game_allegiance.c) solo marca amistoso el diagonal 0..9 del bitvector; NONE es enemigo de todo, así que los kills siguen sumando +1 y no hay traiciones, con un `team_index` retail-válido (0, 1 o NONE). El re-assert por tick de `EnsureBotMachines` también fija `team_index = NONE` en FFA.
  - `controller_index` se mantiene en 0: el add del roster (`0x4E1930`) rechaza un controller fuera de 0..0 (`0x4E1968-0x4E1976`); la no-localidad del bot la da `local_player_index = NONE`.
  - Las conexiones de los slots de máquina bot siguen siendo la loopback del host (fix 2H): con la guarda del despacho ya no se envía ningún mensaje de efecto de daño a los bots, y una conexión dummy cero ralentaría/rompería el encolado de mensajes fiables (el buffer de priorización quedaría en null).
  - `Initialize` instala las dos guardas (`Memory::WriteRelativeJmp`), `Dispose` restaura los 6 bytes originales de cada instrucción; `InitializeForNewMap` resetea las máscaras de reporte.
- `OS_Settings.User.xml`: `<Count>15</Count>`, `<Skill>normal</Skill>`, `<Teams>even</Teams>`, `<Trace>true</Trace>`.

**Verificación**: `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_2k_release.log`). DLL desplegada en `C:\HALOCE\dinput8.dll` (SHA-256 `13E5E70C6E9C8BF5DA98CCF4E19FCD04BE89055AEAF80FA70DFED81D3FC6B3DA`); build anterior (hito 2J) conservado en `dinput8.dll.bak_20261204_195249` (SHA-256 `534077862A60782682FCB515A49EBFD36A0A7B8D0DB7A51B3D082BC2CCDC6DDB`). No había `opence_bots_trace.log` antiguo que borrar.

**Qué buscar en runtime** (prueba del usuario): en FFA con 15 bots, disparar a un bot desde lejos — ya no deben aparecer flechas rojas ni sonido de impacto en el HUD del humano; los bots deben seguir recibiendo daño y muriendo, y los kills deben sumar +1 sin "betrayed". En consola/trace: `OpenCE bots: damage HUD effect suppressed for bot player N (machine M)` (una vez por bot) y, solo si el motor pisara el local index, `OpenCE bots: bot player N local index restored to NONE (engine had set X)`. Devolver `C:\HALOCE\opence_bots_trace.log` y las líneas de consola.

## 18. Fase 3 — Sincronización en red de los bots (`OpenCE_Net.props`, destino = netcode retail CE 1.10)

**Decisión (Paso 0 de `BOTS_NETCODE_PLAN.md`, opción A):** los clientes que deben ver los bots son máquinas retail `haloce.exe` 1.10 (LAN/Internet), así que el netcode objetivo es el del propio motor; **no se compila ningún fuente de red vendorizado de OpenCE**. La fase 3 es un adaptador nuevo que maneja las rutas retail del motor. Todo es reversible quitando un import del `.vcxproj`.

**Arquitectura verificada en `haloce.exe` 1.10 (dumpbin, base 0x400000):**

- **Alta de jugador en partida:** la ruta retail de join mid-game es `0x4DD270` (llamada desde el handler de `client-add_player_request_ingame` en `0x4DF700` y desde `0x4E32E7`): valida, llama `network_game_add_player` (`0x4E1930`), y si el estado es ingame llama **`0x4E1CC0`** con `EAX = &game.players[player_list_index]` (`0x4DD2B2`). `0x4E1CC0` valida el player (`0x4E1110`), resuelve su datum vía `machine_to_player_table` (`0x476340`) y emite el broadcast **`_message_server_add_player_ingame` (mensaje 23)** vía `0x4ED510`. La misma `0x4E1CC0` se llama desde el accept de máquina (`0x4E30F0 → 0x4E328D`, llamada desde `0x4E5CD4`), que recorre el roster — así que un humano que entra mid-game recibe a todos los jugadores del roster (bots incluidos) por las rutas propias del motor, porque los bots son entradas normales de `server->game.players[]`. Lo mismo ocurre al empezar la partida (los bots en pregame viajan en los game settings).
- **Acciones por tick:** `update_server_globals` en `0x68CD88` (`K_UPDATE_SERVER_GLOBALS`): puntero al data array de colas en +8 (`[0x68CD90]`), cada queue datum de **0x64 bytes** (`imul 64h` en `0x475870`/`0x4758A0`/`0x475900`): `identifier` (int16) en +0, `next_update_number` en +4, **`current_action` (`s_player_action`, 0x20) en +8**, action queue en +0x28. `update_server_next_update` (`0x475900`) copia `queue->current_action` a `update->actions[player_index]` por cada cola viva y el relay normal del servidor envía ese array a todos los clientes cada tick; los clientes simulan al jugador remoto con esa acción (`s_player_action` es el formato de cable). Escribir `current_action` es exactamente lo que `update_server_handle_distributed_input` (`player_queues_new.c:1127-1154`) hace para una máquina remota.

**Implementación:**

- `OpenSauce/shared/Include/OpenCE/bots/opence_bots_net.hpp/.cpp` (`Yelo::OpenCE::Bots::Net`):
  - `ServerIngame()`: `game_connection() == _game_connection_network_server && NetworkGameServer()->state == _network_game_server_state_ingame`.
  - `BroadcastAddPlayerIngame(player)`: llama a `0x4E1CC0` con `EAX = player`, devuelve AL (asm inline, como `UnitControl`).
  - `InjectAction(player_index, action)`: localiza el queue datum del bot con `Yelo::blam::datum_try_and_get(&UpdateServerGlobals()->queue_data->Header, player_index)`, exige `identifier != 0`, y copia la acción campo a campo a `s_player_action` (control_flags & 0xFFFF, yaw/pitch, throttle i/j, primary_trigger, weapon/grenade/zoom). Sin acción escribe la idle: quieto, conserva el facing que tuviera, weapon/grenade/zoom = NONE (-1), igual que la acción idle de `update_server_next_update` para slots vacíos.
- `OpenSauce/shared/config/msbuild/OpenCE_Net.props`: compila solo `opence_bots_net.cpp`; **una línea de import** añadida en `Halo1_CE.vcxproj` tras `OpenCE_Bots.props`.
- `opence_bots_module.cpp` (dos puntos de llamada, nada más tocado):
  - `CreateBotPlayer`: tras `EnsureBotMachine`, si `Net::ServerIngame()` y el slot es válido, `Net::BroadcastAddPlayerIngame(&server->game.players[bot.player_list_index])`, con línea de consola + trace de éxito (`add_player_ingame (23) broadcast for bot N ...`) o de fallo (`WARNING ...`).
  - `InjectActions`: tras `ApplyControl`/`ApplyInhibitedControl`, `Net::InjectAction(player_index, has_action ? &action : nullptr)`; si no hay cola viva se loguea `[NET] action NOT queued...` como máximo 1 vez/5 s.

**Ciclo de vida:** los bots persisten en el roster entre mapas como los humanos (el motor los re-anuncia al empezar cada partida); el módulo no elimina bots mid-game (F6/`bot_count` solo añaden), así que no hace falta broadcast de baja; al cerrar el servidor el motor limpia el roster solo. En pregame no se emite nada (el roster va en los game settings).

**Verificación:** `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_3a_release.log`; `opence_bots_net.cpp` recompilado). DLL desplegada en `C:\HALOCE\dinput8.dll` (SHA-256 `6F1B7B7805FE2312726B7DE65F648AB9838F6D6B19CD9D735D19A13C9A7FB5B3`, igual que la salida de `bin\Release\Win32\Halo1_CE\dinput8.dll`); build anterior (hito 2K) conservado en `dinput8.dll.bak_20261204_213828` (SHA-256 `13E5E70C6E9C8BF5DA98CCF4E19FCD04BE89055AEAF80FA70DFED81D3FC6B3DA`). No había `opence_bots_trace.log` antiguo que borrar.

**Prueba en runtime (el usuario prueba; el agente no ejecuta el juego):** 1 host (listen server) + 1 cliente LAN, Slayer con `bot_count=4` (o F6). El cliente debe ver los 4 bots en la lista de jugadores (Tab), sus bipeds, moverse, disparar y morir; sin desync en cambio de mapa ni en altas tardías de bots (F6 en mitad de partida). En el host, consola/trace: `OpenCE bots: bot N announced to remote clients (add_player_ingame, slot S, machine M)` por cada bot creado en partida y `[NET] add_player_ingame (23) broadcast for bot N ...` en el trace. Devolver `C:\HALOCE\opence_bots_trace.log` y las líneas de consola del host, más lo que vea el cliente.

## 19. Fase 3b — Fix del crash `0x0047CB4F` al hacer START GAME con `MAX PLAYERS < 16` y del "The server is full"

**Síntomas (prueba del usuario con host `127.0.0.1:2302` + cliente vía `Multiclient.exe -port 2303`):** crash `0xC0000005` en `0x0047CB4F` (`MapName: levels\ui\ui`) al pulsar START GAME en SERVER SETUP con `MAX PLAYERS = 8` (y `<Count>15</Count>` en `OS_Settings.User.xml`); y rechazo "The server is full" a clientes remotos con 1 humano + bots aunque hubiera huecos.

**Causa raíz (verificada en el fuente vendorizado y en el disassembly de `haloce.exe` 1.10):**
- Al hacer START GAME el motor dimensiona los arrays de lobby/red a partir de `server->game.maximum_players` (elegido en SERVER SETUP; `byte` en 0x1DD de `s_network_game`, `player_count` int16 en 0x1E0). La función en `0x47CB30` accede a `array[índice]` (`mov ebx,[ecx+eax*4]` en `0x47CB4F`) con el índice en `[ebp+10h]` y la base en `[ebp+8]`; con `maximum_players = 8`, un índice de bot `>= 8` lee/escribe fuera del array dimensionado → crash en la transición menú → partida.
- El módulo forzaba `maximum_players` de 1 a 16 (`CreateBotPlayer`) y creaba hasta 15 bots (`<Count>15</Count>`) sin mirar el límite configurado, de ahí los índices `>= 8`.
- `network_game_has_free_player_slot` (`network_game_manager.c:419`) compara **`game->player_count >= game->maximum_players`** y después busca un slot con `player_list_index == NONE` no retenido; si los bots llenaban el roster hasta el tope (o se forzaba `maximum_players` a un valor inconsistente con los arrays ya dimensionados), el join path rechazaba al cliente remoto con `_rejection_code_game_is_full`.

**Cambios (solo en `opence_bots_module.cpp`, nada más tocado):**
- **Nunca se sube `maximum_players`**: eliminado el bloque que lo forzaba a 16. En su lugar, `CreateBotPlayer` rechaza la creación cuando `server->game.player_count >= server->game.maximum_players` (log: `OpenCE bots: roster full (players %d of max %d), bot %d not created`), así ningún índice `>= maximum_players` se escribe jamás.
- **`MaximumAllowedBots()`**: nuevo tope = `min(k_maximum_bots, server->game.maximum_players - 1)` (el slot del humano cuenta). `WantedBotCount()` se clampa a ese tope: con `MAX PLAYERS = 8` y `<Count>15</Count>` entran como máximo **7 bots**, y con 16 entran 15 como antes.
- **`ProcessHotkey` (F6/Shift+F6)**: el nuevo count se clampa también a `MaximumAllowedBots()`.
- **Guarda de menú**: `MayActReason()` ahora exige, si hay servidor, que `server->state` sea `ingame` o `postgame`; en menú (`levels\ui\ui`) o pregame devuelve `"server not in game yet (menu/pregame)"`, así `EnsureBotMachines`/`CreateBotPlayer`/`BroadcastAddPlayerIngame` no tocan `server->game` ni `update_server_globals` hasta que el mapa multiplayer está cargado. (`BroadcastAddPlayerIngame` ya se llamaba solo con `Net::ServerIngame()`; `Net::InjectAction` ya valida `ServerIngame()` e `identifier != 0` de la cola.)
- Efecto colateral correcto: al quedar `player_count < maximum_players`, `network_game_has_free_player_slot` devuelve true y quedan huecos reales para clientes remotos (con MAX PLAYERS = 8 y 1 humano + 4 bots quedan 3 huecos).

**Verificación:** `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_4a_release.log`; `opence_bots_module.cpp` recompilado). DLL desplegada en `C:\HALOCE\dinput8.dll` (SHA-256 `806413F23668E91044352D560C408BB84343620A37AC649F557E4E1B2A346B51`, idéntica a la salida de `bin\Release\Win32\Halo1_CE\dinput8.dll`); build Fase 3 conservado en `dinput8.dll.bak_20261205_003627` (SHA-256 `6F1B7B7805FE2312726B7DE65F648AB9838F6D6B19CD9D735D19A13C9A7FB5B3`). Sin `opence_bots_trace.log` antiguo que borrar.

**Qué buscar en runtime (prueba del usuario):** con `MAX PLAYERS = 8` y `<Count>15</Count>`, al pulsar START GAME **no debe haber crash** y deben entrar solo 7 bots (consola: `OpenCE bots: bot N created ...` hasta 7; si se insiste, `roster full (players 8 of max 8)`). Un cliente remoto debe poder unirse (ya no "The server is full" con 1 humano + 4 bots). Devolver `C:\HALOCE\opence_bots_trace.log` y las líneas de consola del host.

## 20. Fase 3c — Reversión de la regresión del build `806413F2` y guardas mínimas

**Regresión reportada por el usuario:** el build `806413F2…` (§19) crasheaba al instante en `0x0047CB4F` / `0x0047CB5E` (`levels\ui\ui`) al pulsar START GAME, porque tocaba `player_list_index` / campos del `player_datum` antes de `BroadcastAddPlayerIngame` y forzaba `maximum_players = 16`.

**Acción:** reversión completa de los 4 edits de §19 en `opence_bots_module.cpp` (vuelto al estado Fase 3 `6F1B7B78…`: `WantedBotCount` solo clampa a `k_maximum_bots`, sin tocar `MayActReason`, `CreateBotPlayer` vuelve a tener el bloque `maximum_players == 1 → 16`, `ProcessHotkey` clampa a `k_maximum_bots`) — verificado con grep (0 restos de `MaximumAllowedBots`/`roster full`/`raised from 1` en el estado intermedio). `opence_bots_net.cpp` estaba intacto (sin tocar). Después se aplicaron **solo** estas guardas mínimas:

1. **`MayTouchNetwork()`** = `!server || Net::ServerIngame()`: guard en `EnsureBotMachines()` y en `EnsureBotPlayers()` — ni máquinas, ni creación de jugadores bot tocan estructuras de red en el menú (`levels\ui\ui`) ni en el lobby pregame. (`BroadcastAddPlayerIngame` ya se llamaba solo con `Net::ServerIngame()`; `InjectAction` ya valida `ServerIngame()`.)
2. **`MaximumAllowedBots()`** = `min(k_maximum_bots, server->game.maximum_players - 1)`; `WantedBotCount()` y la hotkey F6/Shift+F6 se claman a ese tope.
3. **`CreateBotPlayer`**: eliminado el force `maximum_players 1→16`; ahora rechaza la creación si `server->game.player_count >= server->game.maximum_players` (log `OpenCE bots: roster full (players %d of max %d), bot %d not created`), así nunca se escribe un índice `>= maximum_players`.

**Investigación del "The server is full" (fuente vendorizado `source/networking/`):** `network_game_has_free_player_slot` (`network_game_manager.c:419`) devuelve FALSE si **`game->player_count >= game->maximum_players`** y después recorre los 16 slots buscando `player_list_index == NONE && !network_game_player_slot_held(slot)`. Los rechazos `_rejection_code_game_is_full` salen de `network_server_message_handler.c:2051/2285` (join in-game) y `network_server_manager.c:5428-5434` (conexión). Con el build viejo, los bots llenaban el roster hasta `player_count == maximum_players` (o `maximum_players` se forzaba a 16 de forma inconsistente con los arrays ya dimensionados) → FALSE → "The server is full" aunque quedaran huecos. Al capar los bots en `maximum_players - 1` y no tocar `maximum_players`, queda `player_count < maximum_players` y slots libres reales para clientes remotos.

**Verificación:** `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_5a_release.log`, `exit=0`; `opence_bots_module.cpp` recompilado — `EnsureBotMachines` en la línea 631, `CreateBotPlayer` en la 798). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`2554CCD2B1E6858135910EF9C7DD7C1D2D7E9157810B485FAE08F97ED1DB9C2A`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`. Comprobación sobre los bytes del DLL desplegado: contiene `roster full`, **no** contiene `raised from 1 to`. Backups: `dinput8.dll.bak_20261205_025003` (contenido previo), y anteriores `…_021422` (`806413F2…`, build §19), `…_003627` (`6F1B7B78…`, Fase 3 limpia), `…_20261204_213828` (`13E5E70C…`, hito 2K). Sin `opence_bots_trace.log` antiguo.

**Qué buscar en runtime (prueba del usuario):** host con `MAX PLAYERS = 8` y `<Count>15</Count>` → START GAME **sin crash**; como máximo 7 bots (`bot N created ...` hasta 7). Cliente remoto (`Multiclient.exe -port 2303 -connect 127.0.0.1:2302`) debe unirse **sin** "The server is full" con 1 humano + N bots < 8. Devolver `C:\HALOCE\opence_bots_trace.log` y las líneas de consola del host.

## 21. Fase 3d — Separación estricta bots vs. clientes remotos y reset de ciclo de vida entre partidas

**Síntomas (prueba del usuario, host + `Multiclient.exe`):** (a) un cliente humano remoto (`machine_index >= 1`) era tratado como bot — `IsBotPlayer` solo miraba el rango de máquinas 1..15, así que `InjectActions` le inyectaba control de bot (`You killed Whicker`) y `EnsureBotMachines` le reescribía `local_player_index`/team; en el cliente, `network_game_client_add_player_to_game` hace `local_player_set_player_index` cuando `player->machine_index == client->machine_index`, así que un bot con la máquina del cliente le duplicaba el nombre en Tab y le congelaba la cámara inicial; (b) al salir de una partida con 15 bots a `levels\ui\ui`, cambiar `MAX PLAYERS` a 4 y pulsar START GAME crasheaba en `0x00479530` porque el estado de los bots persistía en el lobby.

**Análisis del disassembly (`haloce.exe` 1.10, dumpbin):**
- **`0x00479530`** (dentro de la función en `0x479480`): itera un array de datums; por cada datum vivo calcula `queue = [0x68CD90]+0x34 (base_address) + (handle&0xFFFF)*0x64` y recorre el ring de acciones en `queue+0x28`: `ecx=[ebx+0xC]`, `edx=[ebx+0x10]`, `edi=[ebx+8]` (puntero del array de acciones, en `queue+0x30`) y **`mov eax,[edi+edx*4]` en `0x479530`** — lee el array de acciones **sin null-check**. Una cola vieja de bot (índice de jugador ≥ nuevo `maximum_players`) con el puntero de array a null/basura → `0xC0000005` en `0x479530` al pulsar START GAME.
- **`0x4E1CC0`** (`_message_server_add_player_ingame`): valida el player con `0x4E1110`, lee `controller=[esi+0x1D]`, `machine=[esi+0x1C]`, `list=[esi+0x1F]`, resuelve el datum con `0x476340(machine, controller, list)`, escribe el índice resuelto en `[esi+0x1F]` y emite el mensaje 23 vía `0x4ED510` con la definición en `0x622AC0`. El llamador en `0x4E1C5C` recorre `game.players[0..15]` (stride 0x20 desde `ebp+0x1E2`) y anuncia cada entrada válida (`0x4E1E40`: controller 0, machine 0..15, nombre no vacío) — los bots del roster los anuncia también la ruta propia del motor.
- Receptor en cliente (fuente vendorizado `network_client_message_handler.c:1350` + `network_client_manager.c:2046`): decodifica el `network_player` completo, exige estado ingame, lo añade con `network_game_add_player` (necesita `player_count < maximum_players` y slot libre en el cliente), spawnea el biped con `network_game_spawn_player`, llama `game_engine_player_added`, y **si `player->machine_index == client->machine_index` marca ese jugador como local** (`local_player_set_player_index`) — de ahí el nombre duplicado y la cámara congelada cuando un bot choca con la máquina del cliente.

**Cambios (solo `opence_bots_module.cpp` y `opence_bots_net.cpp/.hpp`):**
1. **Registro explícito:** `g_bot_machine_slots[16]` y `g_bot_player_slots[16]`, puestos **solo** en `CreateBotPlayer` y solo para slots libres de conexiones remotas reales. `IsBotPlayer` ahora exige: rango de máquinas 1..15 **Y** `g_bot_machine_slots[machine]` **Y** `g_bot_player_slots[player_list_index]` **Y** que la máquina no pertenezca a una conexión remota real. `MachineIsRemote(m)` = el slot de `client_machines[m]` tiene `connection != null`, `!connection->is_local_connection` y `connection != HostConnection()`.
2. **`FindFreeBotMachine()`**: busca la máquina libre **de atrás hacia adelante (15 → 1)**, saltando las que usan un jugador vivo o una conexión remota real; `EnsureBotPlayers` la usa (bot_index = machine − first). `CreateBotPlayer` rechaza la máquina si `MachineIsRemote`. `EnsureBotMachine` no toca nunca un slot remoto. `ReleaseBotMachines` solo libera slots con `g_bot_machine_slots` (antes liberaba todo el rango 1..15, lo que habría tumbado a un cliente remoto al cambiar de mapa).
3. **Reset completo entre partidas** (`ResetBotStateForNewGame`, llamado en `DisposeFromOldMap` — i.e. al volver a `levels\ui\ui` — y como red de seguridad en `InitializeForNewMap` si quedara algún flag): libera las colas `update_server` de los bots (`Net::ClearQueueAtIndex`, identifier=0 + current_action a cero — nuevo en `opence_bots_net.cpp`), invalida las entradas del roster (`server->game.players[slot]`: machine/controller/team/player_list_index = -1, name[0]=0, `player_count--`, igual que `network_game_remove_player`), borra los datums de jugador bot (`datum_delete`), limpia `machine_to_player_table`, libera los slots de `client_machines`, y resetea los registros y contadores (`g_actions`, `g_last_create_tick`, máscaras de reporte).
4. **`maximum_players` siempre respetado:** `MaximumAllowedBots() = min(15, maximum_players − 1)` se reevalúa en cada `WantedBotCount()` (con MAX PLAYERS = 4 y `<Count>15</Count>` entran como máximo 3 bots); `MayTouchNetwork()` impide crear bots en el menú/lobby.

**Verificación:** `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_7a_release.log`, `exit=0`; `opence_bots_module.cpp` y `opence_bots_net.cpp` recompilados). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`2A919104B7080C7F201E40B94562925639166161E7D1F81F18FF106931AB81F5`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`. Comprobación sobre los bytes del DLL: contiene `belongs to a remote client`, `roster entry`, `stale bot state`, `roster full`; **no** contiene `raised from 1 to`. Backup del contenido previo en `dinput8.dll.bak_20261205_083521`. Sin `opence_bots_trace.log` antiguo.

**Qué buscar en runtime (prueba del usuario):** (1) host + cliente remoto: el cliente debe entrar sin "server is full", ver los bots en Tab **una vez cada uno** (sin nombre duplicado), cámara normal y los bots moviéndose; el humano remoto (`Whicker`/`Pirate`) debe jugar con su propio control (ya no "You killed Whicker" por control de bot). En consola del host: `machine slot created for bot machine N` con máquinas altas (15, 14, …) y nunca la del cliente remoto; si se insiste, `machine %d belongs to a remote client`. (2) Ciclo de vida: partida con 15 bots → salir a `levels\ui\ui` (en el trace: `roster entry N (bot machine M) invalidated`, `bot player datum N deleted`, `old map disposed`) → cambiar MAX PLAYERS a 4 → START GAME **sin crash en `0x479530`** y con como máximo 3 bots. Devolver `C:\HALOCE\opence_bots_trace.log` y las líneas de consola del host.

## 22. Fase 3e — Fix del anuncio a clientes remotos (msg 23 nunca se emitía): el datum se creaba antes que el broadcast

**Síntoma (prueba host + `Multiclient.exe`, build `2A919104…`):** los dos humanos se veían bien; los bipeds de los bots aparecían en el cliente (vía `object_new`, que es independiente) con granadas/daño, pero **no aparecían en el Tab del cliente y quedaban congelados**: el cliente nunca creó el `player_datum` de los bots, así que ignoraba sus `s_player_action` en `server_game_update`.

**Causa raíz (verificada en el disassembly de `haloce.exe` 1.10):**
- `0x4E1CC0` (broadcast ingame de add-player) hace: validar (`0x4E1110`) → llamar a `player_new` (`0x476340`) con **EAX = `player+0x1F` (`player_list_index`, el slot del roster)** → `player_new` llama a `datum_new_at_index` (`0x4D3830`) **en ese slot**, que devuelve -1 si el slot está ocupado (`cmp word ptr [esi],0; jne → -1`) → si falla, `0x4E1CC0` retorna 0 **sin emitir el mensaje 23** (`0x4ED510`, def `0x622AC0`); si tiene éxito, escribe el índice del datum en `player+0x1F` (`0x4E1CEF`) y emite el mensaje. `player_new` además registra `machine_to_player_table[machine][0]` (`0x64C390`) y copia el `network_player` (0x20 bytes) al datum.
- `CreateBotPlayer` creaba el datum del bot **por su cuenta en el slot del roster** (`datum_new_at_index(players, slot)`) **antes** de llamar a `BroadcastAddPlayerIngame`: el slot ya estaba ocupado → `datum_new_at_index` dentro de `player_new` devolvía -1 → `0x4E1CC0` devolvía 0 → **el mensaje 23 nunca salía** hacia el cliente remoto. (En el juego local no se notaba porque el bot funcionaba igualmente.)

**Fix (solo `opence_bots_module.cpp`, `CreateBotPlayer` reordenado):** en listen server ingame se anuncia **primero** (`Net::BroadcastAddPlayerIngame(&server->game.players[slot])`, idéntico a la ruta del motor `0x4DD270 → 0x4E1CC0` para un humano que entra mid-game), dejando que `player_new` cree el datum y emita el msg 23; después se localiza el datum creado recorriendo el array de jugadores por `network_player.machine_index` (a prueba de salt) y se inicializan los campos propios (`local_player_index = -1`, colas, `machine_to_player_table` re-assert, `game_engine_player_added`). Si el broadcast falla (o no hay servidor), se vuelve a la ruta local antigua (`datum_new_at_index`/`datum_new` manual) y se loguea `WARNING add_player_ingame broadcast failed … - bot is local only`.

**Auditoría del lado cliente (fuente vendorizado, coherente con el disasm):** el receptor del msg 23 (`network_client_message_handler.c:1350` → `network_client_manager.c:2046 network_game_client_add_player_to_game`) exige dirección del servidor + estado ingame, decodifica el `network_player` completo, lo añade con `network_game_add_player` (requiere `player_count < maximum_players`, `machine_index` 0..15, `controller_index` 0..3 y slot libre; **no** exige que la máquina exista en `game->machines[]`), spawnea el biped con `network_game_spawn_player` → `player_new`, llama `game_engine_player_added` y `update_client_add_player`. No hay validación de máquina que bloquee a los bots: con el msg 23 emitido de verdad, el cliente registra al bot, sale en Tab y aplica sus acciones. (El `local_player_set_player_index` del cliente sólo se dispara si `player->machine_index == client->machine_index`; al no colisionar máquinas de bots con la del cliente — §21 — el bot se trata como remoto normal.)

**Verificación:** `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_8a_release.log`, `exit=0`; `opence_bots_module.cpp` recompilado). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`764CEABCFAB49624C315E44631006A5C3561806AE6E7E78A69695704FB08E26E`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`. Build anterior (`2A919104…`) conservado en `dinput8.dll.bak_20261205_083521`. Sin `opence_bots_trace.log` antiguo.

**Qué buscar en runtime (prueba del usuario; poner `<Trace>true</Trace>` en `OS_Settings.User.xml` para capturar el trace):** host + `Multiclient.exe -port 2303 -connect 127.0.0.1:2302`, bots añadidos en partida. En consola del host, por cada bot: `OpenCE bots: bot N announced to remote clients (add_player_ingame, slot S, machine M)` (si sale `WARNING … broadcast failed`, el anuncio volvió a fallar) y en el trace `[NET] add_player_ingame (23) broadcast for bot N …`. En el cliente: los bots deben aparecer en Tab, moverse, disparar y morir; los bipeds ya no congelados. Devolver `C:\HALOCE\opence_bots_trace.log` y las líneas de consola del host, más lo que vea el cliente.

## 23. Fase 3f — Sincronización de bots al cliente que entra mid-game (el paquete inicial de settings omite a los bots)

**Síntoma (prueba host + `Multiclient.exe`, build `764CEABC…`, trace completo):** los 7 bots se creaban en el tick 1 con su broadcast msg 23 (`[NET] add_player_ingame (23) broadcast for bot 14..8`), cuando aún no había clientes remotos. El cliente humano entraba en el tick 511 (`slot 8, machine 8`) por la ruta `0x4E5CD4 -> 0x4E30F0` y recibía SOLO el paquete inicial de settings: veía los bipeds de los bots (vía `object_new`, independiente) pero **no en Tab y congelados**, porque nunca creaba sus `player_datum` (sin datum, el cliente ignora sus `s_player_action` en `server_game_update`).

**Causa raíz (verificada en el disassembly de `haloce.exe` 1.10 y en el fuente vendorizado):**
- `0x4E30F0` (machine accept, llamado desde `0x4E5CD4`) marca a la máquina (`or word [eax+0Eh], 4` = `game_loading_complete`, bit 2) y después recorre el roster (`game.players` en `game+0x1EA`, 16 entradas) re-anunciando con `0x4E1CC0`/`0x4DD270` **solo los jugadores cuya `machine_index` es la de la máquina que entra** (`0x4E3262: cmp dx,[eax+0Ch]`). El resto del roster viaja en el paquete de game settings, que omite a los bots porque sus slots de `client_machines` tienen `flags = 1` (bit 0 `connected`) y **no** el bit 1 `is_joined_to_game` (`_network_client_machine_validated_bit`; BlamLib: BIT(1) en `flags` 0xE).
- El msg 23 emitido en el tick 1 quedó encolado para las máquinas unidas en ese momento (solo el host); el cliente que entra después nunca lo recibe.

**Fix (solo `opence_bots_module.cpp` + `opence_bots_net.cpp/.hpp`):**
- Nueva `Net::QueueAddPlayerIngameBroadcast(datum)`: encola el msg 23 directamente con `0x4ED510` (EAX = def `0x622AC0`, argumento de pila = handle del player datum; devuelve slot de cola o -1) — exactamente lo que `0x4E1CC0` hace en `0x4E1CF2-0x4E1CFA` tras `player_new`. `0x4E1CC0` **no** sirve para re-anunciar un bot existente: su `player_new` (`0x476340`) llama a `datum_new_at_index` (`0x4D3830`), que devuelve -1 si el slot está ocupado, y entonces retorna 0 sin emitir nada.
- Nueva `SyncBotsToJoinedMachines()` (llamada cada tick desde `EnsureBotMachines`, con las guardas `MayTouchNetwork()` + `Net::ServerIngame()`): cuando una máquina **remota real** (`MachineIsRemote`) tiene `flags & 0x2` (joined) y aún no está marcada en `g_bots_synced_machines[m]`, encola el msg 23 de **cada bot vivo** (`g_bot_player_slots[s]`, datum localizado por `machine_index` a prueba de salt) y loguea `OpenCE bots: machine M joined the game - A/B bots announced to it (add_player_ingame)` + trace `[NET] machine M joined mid-game: re-announcing B bots …`. Si la máquina sale del juego, el bit se limpia (si vuelve, re-anuncia). El registro se resetea en `ResetBotStateForNewGame`.
- **Seguridad ante duplicados (verificada en el fuente vendorizado):** el receptor cliente (`network_game_client_add_player_to_game`, `network_client_manager.c:2046`) llama a `network_game_add_player` (`network_game_manager.c:346`), que primero busca una entrada existente con el mismo `machine_index && controller_index` (líneas 364-371) y, si la encuentra, **no añade nada** → re-anunciar a clientes ya sincronizados es inocuo (no hay entradas duplicadas en Tab).
- **Verificación de la ruta de acciones (tarea 2):** `message_server_game_update` lleva `player_actions[128]` (`network_client_manager.c:582`); el cliente las guarda con `update_client_handle_relayed_action` (`player_queues_new.c:1175`) y `update_client_dequeue_distributed` (`player_queues_new.c:690-737`) aplica `update_client_relayed_actions[queue_index]` a **todo slot que no sea jugador local**, sin filtrar por máquina ni `local_player_index`. En el servidor, `update_server_next_update` (`0x475900`) copia `queue->current_action` de todas las colas vivas (la del bot incluida, creada con `update_server_add_player` 0x475870) a `update->actions[player_index]`. Así que con el datum registrado, las acciones ya fluyen: no hacía falta tocar nada más.

**Verificación:** `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_9a_release.log`, `exit=0`; `opence_bots_net.cpp` y `opence_bots_module.cpp` recompilados, `SyncBotsToJoinedMachines` incluido). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`DC4398A9CB2765CC840D3E4230E530ED2BC745E1AE91517CDF727D72C6B329B7`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`. Builds anteriores conservados: `dinput8.dll.bak_20261205_110221` (`764CEABC…`, §22) y `dinput8.dll.bak_20261205_083521` (`2A919104…`, §21). `opence_bots_trace.log` antiguo eliminado.

**Qué buscar en runtime (prueba del usuario; `<Trace>true</Trace>`):** host + `Multiclient.exe -port 2303 -connect 127.0.0.1:2302`, bots ya puestos (`<Count>7</Count>`) y el cliente entrando **después** de que arranque la partida. En consola del host, al entrar el cliente: `OpenCE bots: machine 8 joined the game - 7/7 bots announced to it (add_player_ingame)` y en el trace `[NET] machine 8 joined mid-game: re-announcing 7 bots (add_player_ingame 23 queued for 7)`. En el cliente: los 7 bots en Tab **una vez cada uno**, bipeds moviéndose/disparando (ya no congelados), sin duplicados si entran varios clientes. Devolver `C:\HALOCE\opence_bots_trace.log` + consola del host + lo que vea el cliente.

## 24. Fase 3g — El anuncio de bots a un cliente que está entrando tumba la conexión (`Network connection lost` + `"<bot> quit"`)

**Síntoma (prueba host + `Multiclient.exe`, build `DC4398A9…` de §23):** en listen server solo (1 humano + 8 bots) todo es estable. Al conectar el cliente remoto, el cliente cae al instante con **`Network connection lost.`** y en el killfeed del host aparecen los bots abandonando (**`Rawley quit`**, **`Wellsley quit`**). El build anterior (`764CEABC…`, sin `SyncBotsToJoinedMachines`) dejaba entrar al cliente (bots congelados y sin Tab, pero sin desconexión ni "quit").

**Causa raíz (verificada desensamblando `haloce.exe` 1.10, base 0x400000):**
- La sincronización de §23 se disparaba en cuanto el slot de la máquina remota tenía el bit 1 (`is_joined_to_game` / *validated*, flags en el slot `client_machines` a +0xE). Ese bit se pone en la **validación** de la máquina, mucho antes de que el cliente haya cargado el mapa.
- El mensaje de alta (`Net::QueueAddPlayerIngameBroadcast`, `0x4ED510` con la definición `0x622AC0`, exactamente lo que hace `0x4E1CC0` en `0x4E1CF2`) no viaja solo: encola el índice del jugador en el flujo de **`server_game_update`** (el mismo mecanismo con el que el motor da de alta a un jugador en partida). Enviado a una máquina que aún está en el handshake, el cliente no puede consumir ese *game update* (su estado todavía no es `ingame`), el flujo fiable se desincroniza y el cliente cierra con "Network connection lost". El fallo de escritura/desconexión de la máquina arrastra además a los slots de bot (comparten la conexión local del host, §14), y el servidor los da de baja → `"<bot> quit"` en el killfeed.
- El propio motor solo anuncia jugadores **cuando la máquina ha cargado**: `0x4E30F0` (handler de `message_client_loaded`, llamada en `0x4E5CD4`) hace `or word [slot+0Eh], 4` (bit 2 = *level loaded*) y **después** recorre el roster anunciando los jugadores de la máquina que entra (`0x4E328D -> 0x4E1CC0`). Antes de eso no emite ninguna alta.
- La tabla de mensajes de CE 1.10 verificada en el binario (`0x6349C0`, pares `{clase, definición}`) confirma los IDs: `[22] message_server_game_update`, `[23] message_server_add_player_ingame`, `[24] message_server_remove_player_ingame`; el tamaño de la definición de settings (`0x633FA4`) es `0x3F0` = `sizeof(s_network_game)`, es decir el paquete de settings es la copia íntegra del roster.

**Fix (solo `opence_bots_module.cpp`):**
1. `SyncBotsToJoinedMachines` exige ahora `(slot->flags & 0x6) == 0x6`: **validated (bit 1) + level loaded (bit 2)** y `MachineIsRemote(m)`. Solo entonces encola el msg 23 de los bots. Mientras la máquina está validada pero sin cargar, no envía nada y deja una línea de traza una sola vez: `[NET] machine M joined but has not loaded yet (flags 0x…): bot announcement waits`.
2. Nuevo registro `g_bots_waiting_machines[16]`, reseteado en `ResetBotStateForNewGame` junto a los demás registros.
3. La línea de traza del anuncio incluye ahora los `flags` de la máquina (`joined and loaded (flags 0x…)`) para dejar constancia del estado exacto.
4. **Diagnóstico del lado cliente:** nueva `TraceClientRoster()` llamada desde `UpdateForClient` una vez por segundo (solo en `game_connection == network_client` y con `Trace` on). Escribe en el mismo `C:\HALOCE\opence_bots_trace.log`:
   - `[CLIENT] machine M state S | roster player_count P maximum_players X`
   - `[CLIENT] roster slot S: machine M controller C team T list L name '…'` por cada entrada válida del roster del cliente;
   - `[CLIENT] datum D: machine M controller C list L unit 0x… local … team T` por cada `player_datum` vivo.
   Esto separa de un vistazo las dos hipótesis que quedaban: si el paquete de settings trae a los bots (aparecen en `roster slot`) y si el cliente creó sus datums (aparecen en `datum`; sin datum no hay entrada en Tab y se ignoran sus `s_player_action`).

**Verificación:** `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_3g_release.log`, `exit=0`; `opence_bots_module.cpp` recompilado). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`B4F4D85A0F48C21FC203F2D60111E112C5A0A0476CA6B78C043D62DB88107E3D`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`. Backup del contenido anterior (`DC4398A9…`) en `dinput8.dll.bak_20261205_141547`. `opence_bots_trace.log` antiguo eliminado. `OS_Settings.User.xml` queda con `<Count>8</Count>`, `<Skill>normal</Skill>`, `<Teams>even</Teams>`, `<Trace>true</Trace>`.

**Qué buscar en runtime (prueba del usuario):** host con `MAX PLAYERS ≥ 9` (para 1 humano + 8 bots) y el cliente entrando después de que la partida arranque. En el host:
- `OpenCE bots: machine M joined the game - 8/8 bots announced to it (add_player_ingame)` (si antes aparece `[NET] machine M joined but has not loaded yet`, la guarda de tiempo está funcionando).
- Sin `Network connection lost` en el cliente y sin `"<bot> quit"` en el killfeed.
En el trace (compartido por host y cliente, mismo perfil de Windows):
- `[NET] machine M joined and loaded (flags 0x6): re-announcing 8 bots (add_player_ingame 23 queued for 8)`.
- En el cliente: líneas `[CLIENT] roster slot …` con los bots y `[CLIENT] datum …` para cada bot (sin ellas, los bots no están en el roster/datums del cliente y el problema es del paquete de settings, no del anuncio).
Devolver `C:\HALOCE\opence_bots_trace.log` + consola del host + lo que vea el cliente (Tab, bipeds moviéndose/disparando).

> **Nota (§25):** la guarda de tiempo de §24 era necesaria pero no la causa real del corte. Con 8 bots el cliente cae **antes** de `client_loaded` (no llega a `flags & 0x6`); el motivo era una **colisión de `machine_index`** entre un bot y el cliente. Ver §25.

## 25. Fase 3h — Colisión de `machine_index` entre el cliente que entra y un bot (causa real de `Network connection lost` + `"<bot> quit"`)

**Síntoma exacto (build `B4F4D85A…`, §24):** Host `MAX PLAYERS = 16` + 8 bots; el cliente cae con `Network connection lost.` **antes de cargar el mapa**. En el trace no aparece ninguna línea `[NET] machine M joined` (nunca se alcanza `flags & 0x6`) ni `[CLIENT]` (el hook de cliente solo corre ingame). Al caer el cliente, el host muestra `"Rawley quit"` (un bot expulsado).

**Causa raíz (verificada en `haloce.exe` 1.10):**
- `0x4E41C0` (`network_game_server_add_client_machine`) busca la **primera posición libre** de `server->client_machines[]` (campo `machine_index == -1`) y escribe esa **posición** como `machine_index` de la máquina que entra (`mov word [eax+0x404], bx` en `0x4E42BC`, con `bx` = posición 0..15). Es decir, en CE 1.10 se cumple el invariante **`machine_index == posición del slot`** para toda máquina real.
- Nuestros bots se asignaban **desde el fondo** (`FindFreeBotMachine` 15 → 1) y sus slots se colocaban en las primeras posiciones libres (1, 2, …). Con **8 bots**: máquinas `{15,14,13,12,11,10,9,8}` en las posiciones `1..8`. El cliente que entra recibe la primera posición libre = **9** → `machine_index = 9`, que ya era la máquina del bot de la posición 7. **Colisión.**
- Consecuencias de la colisión:
  1. `network_game_add_player` (`0x4E1930`) rechaza dar de alta al jugador del cliente porque ya existe una entrada con `machine_index 9 / controller 0` (la del bot): el cliente no queda en el roster del servidor.
  2. El paquete inicial de settings lleva al bot con `machine_index 9`, que es la máquina del propio cliente; al arrancar, el cliente lo toma como jugador local / el handshake queda inconsistente y la conexión se cierra con `Network connection lost`.
  3. Al caer la conexión de la máquina 9, el cleanup `0x4E4380 -> 0x4E1A90` (`network_game_remove_player`) borra al jugador de esa máquina: **el bot**, que sale con `"Rawley quit"`.
- Con **7 bots no ocurría**: máquinas `15..9`, el cliente recibía la posición 8 y la máquina 8 estaba libre. Por eso solo fallaba con 8 o más bots.
- **Confirmación en la traza del host de la prueba:** con 8 bots creados (`[NET] add_player_ingame … bot 7 (roster slot 8, machine 8)`, `bot 8 (machine 9)`, …), tras conectar el cliente las líneas de estado siguieron diciendo `players 9 bots 8` (el jugador del cliente **no** se añadió al roster del servidor) y el bot de la máquina 9 seguía vivo en el slot 7 (`[MIRROR] slot 7 … machine 9`). Es exactamente la firma de la colisión.

**Fix (solo `opence_bots_module.cpp`):**
1. **`FindFreeBotMachine` asigna desde el principio** (`FirstBotMachine()` hacia arriba, 1..15) en vez de desde el fondo. Combinado con `EnsureBotMachine`, el `machine_index` del bot coincide con la posición de su slot; un cliente que entre después recibe la siguiente posición libre (`N+1`, `N+2`, …) y **nunca comparte `machine_index` con un bot**.
2. **`EnsureBotMachine` usa directamente el slot en la posición `machine_index`** cuando está libre (y si no, la primera posición libre, conservando el índice), reforzando el invariante `machine_index == posición`.
3. **Guarda de desconexión:** si el motor marca un slot de bot con `should_be_removed` (cleanup de un cliente, timeout o fallo de escritura), `EnsureBotMachine` lo limpia cada tick y lo reporta una vez por máquina (`OpenCE bots: bot machine N kept (engine requested its removal)`); el cleanup de una desconexión remota no puede llevarse ningún bot. `ReleaseBotMachines` ya solo liberaba slots propios (`g_bot_machine_slots`).
4. Se mantiene la guarda de §24 (`flags & 0x6 == 0x6`): con la colisión resuelta, el anuncio de bots ya no se envía durante el handshake.

**Verificación:** `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_4b_release.log`, `exit=0`; `opence_bots_module.cpp` recompilado). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`57D747E5ABE4C42053216A355DF936A6627D757CA7FAE42B55F7689A0E4A3E9D`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`. Backup del build §24 (`B4F4D85A…`) en `dinput8.dll.bak_20261205_143559`.

**Qué buscar en runtime (prueba del usuario; `MAX PLAYERS = 16`, 8 bots):**
- Host: `OpenCE bots: machine slot created for bot machine 1..8 (position 1..8, host connection)` (ahora las máquinas de bot son **1..8**, no 15..8).
- Cliente: entra sin `Network connection lost`; máquina del cliente 9.
- Host/trace: `[NET] machine 9 joined and loaded (flags 0x6): re-announcing 8 bots …`.
- Cliente: líneas `[CLIENT] roster slot …` / `[CLIENT] datum …` con los 8 bots; en Tab una vez cada uno, bipeds moviéndose/disparando; sin `"<bot> quit"`.
- Si el cliente entra **antes** de crear bots (F6 después), los bots reciben las máquinas libres siguientes (9..) y el cliente conserva la 1; tampoco hay colisión.

## 26. Fase 3i — El cliente descarta las altas de bots porque ya están en el roster de settings (`network_game_add_player` rechaza el duplicado)

**Síntoma (build `57D747E5…`, §25):** con `MAX PLAYERS = 16` y 8 bots, el cliente (`Whicker`, machine 9) entra y permanece conectado; el host tiene `players 10 bots 8` y anuncia `[NET] machine 9 joined and loaded (flags 0x7): re-announcing 8 bots (add_player_ingame 23 queued for 8)`. Pero en el cliente los bots no salen en `Tab` (solo `Whicker` e `It'sMe`) y sus bipeds siguen congelados. En el trace no hay líneas `[CLIENT]`.

**Causa raíz (handler del cliente desensamblado en `haloce.exe` 1.10):**
- El handler del mensaje 23 es `0x4DF690`: comprueba estado `ingame`, decodifica el `network_player` y llama a **`0x4DD270`**.
- `0x4DD270` = `network_game_client_add_player_to_game`: valida la entrada (`0x4E1E40`), llama a **`network_game_add_player` (`0x4E1930`)** y, solo si devuelve éxito y el estado es `ingame`, llama a **`0x4E1CC0`** (que crea el datum con `player_new` `0x476340` en el slot del roster y encola su índice).
- `network_game_add_player` (`0x4E1930`) **rechaza** un jugador cuyo par `machine_index`/`controller_index` ya exista en el roster (recorre las 16 entradas). El roster del cliente es la copia de `server->game` que vino en el paquete de **settings** (`0x3F0` bytes, handler `0x4DF2A0 -> 0x4DCC40`), y ya contiene a los bots: el alta devuelve `false` y `0x4E1CC0`/`player_new` nunca corre. Resultado: **sin `player_datum`**, sin entrada en Tab y sin aplicar sus `s_player_action` (biped congelado).
- Por eso da igual con qué `machine_index` se anuncien los bots (1..8 o 0): el rechazo es por duplicado exacto `machine/controller` contra el roster copiado de los settings, no por la máquina en sí. Anunciarlos con `machine_index = 0` **tampoco** funcionaría: el host ya ocupa `machine 0 / controller 0` en el roster del cliente y `network_game_add_player` los rechazaría como duplicado (además CE 1.10 solo admite `controller_index = 0`, ver `0x4E1968-0x4E1976`).
- Las líneas `[CLIENT]` no salían porque host y cliente abrían **el mismo** `opence_bots_trace.log`; mientras el host lo tenía abierto, el `fopen_s(..., "a")` del cliente fallaba y su traza quedaba vacía (solo escribía el encabezado/cierre cuando el host lo soltaba).

**Fix (dos capas, solo `opence_bots_module.cpp`):**
1. **Host: ocultar los bots del roster mientras una máquina remota está entrando.** `UpdateBotRosterVisibility()` (llamada cada tick desde `EnsureBotMachines`) detecta una máquina remota con conexión y **sin** el bit de level-loaded (bit 2) y llama a `HideBotsFromRoster()`: copia las entradas de `server->game.players[]` de los bots a un snapshot (`g_hidden_bot_players`) y las invalida (`machine/controller/team/list = -1`, `name[0]=0`, `player_count--`). Así el paquete de settings que el servidor envía al cliente **no lleva a los bots**. Cuando la máquina carga (bit 2), `UpdateBotRosterVisibility()` llama a `RestoreBotsInRoster()` (restaura el snapshot y el `player_count`) y el anuncio de §25 encola las altas: el cliente ya no tiene el duplicado, `network_game_add_player` acepta al bot y `0x4E1CC0` crea su datum en el slot correcto (índice de sus acciones). Mientras el roster está oculto no se crean bots nuevos (`EnsureBotPlayers` sale si `g_bot_roster_hidden`), para que `network_game_add_player` no reutilice un slot oculto. Con varias máquinas entrando a la vez, `SyncBotsToJoinedMachines` restaura para anunciar a la que ya cargó y vuelve a ocultar si queda otra cargando.
2. **Cliente: red de seguridad `EnsureClientPlayerDatums()`** (cada tick de jugador, solo en `game_connection == network_client` e ingame): recorre el roster del cliente; por cada entrada remota válida (machine >= 0, nombre no vacío, distinta de la máquina propia) sin `player_datum` (búsqueda por `machine/controller`), crea el datum con **`player_new` (`0x476340`)** en el slot del roster, pasando `local_player_index = NONE` y la `machine` de la entrada. Así, aunque un alta se pierda o los settings lleguen con los bots (carrera), el cliente acaba con sus datums, Tab y acciones.
3. **Traza del cliente a fichero propio:** `CurrentTracePath()` escribe `C:\HALOCE\opence_bots_trace_client.log` cuando el proceso es `network_client` (y el de siempre en host/local). Al cambiar de conexión el fichero se cierra y se reabre en la ruta nueva. Esto elimina el fallo de apertura compartida y hace visibles las líneas `[CLIENT]` (roster y datums).

**Verificación:** `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_5c_release3.log`, `exit=0`; `opence_bots_module.cpp` recompilado). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`B33B5FAC90356C2EBF0C9252876D9AB27ECAF5B807D11571CE4D965E890F348B`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`. Backup del build §25 (`57D747E5…`) en `dinput8.dll.bak_20261205_151338` (y el intermedio `BD08DFF0…` en `dinput8.dll.bak_20261205_151223`). Trazas antiguas eliminadas.

**Qué buscar en runtime (host + `Multiclient.exe`, 8 bots):**
- Host/trace: `bot roster entries hidden from the joining machine (settings omit the bots), player_count now 2` al conectar el cliente, y luego `bot roster entries restored after the join (player_count 10)` justo antes de `[NET] machine 9 joined and loaded … re-announcing 8 bots`.
- Cliente (`C:\HALOCE\opence_bots_trace_client.log`): líneas `[CLIENT] machine 9 state 3 | roster player_count …`, `[CLIENT] roster slot …` y `[CLIENT] datum …` con los 8 bots (o `[CLIENT] missing player datum created at slot …` si la red de seguridad tuvo que intervenir).
- En el cliente: los 8 bots en Tab una vez cada uno, bipeds moviéndose/disparando, sin `"<bot> quit"`.

## 27. Fase 3j — Crash `0xC0000005` en `0x004799A0`: el fallback del cliente creaba datums con la `s_action_queue` sin inicializar

**Síntoma (build `B33B5FAC…`, §26):** el host oculta/restaura y anuncia los bots correctamente (`hidden … player_count now 1`, `restored … player_count 10`, `[NET] machine 9 joined and loaded (flags 0x7): re-announcing 8 bots`). El cliente cae con `0xC0000005` en `ExceptionAddress 0x004799A0` justo después de `[CLIENT] missing player datum created at slot 0 (machine 0 controller 0)` en `tick 0`.

**Causa raíz (verificada desensamblando `haloce.exe` 1.10):**
- `0x4798E0` recorre los `player_datum`; para los no locales (`local_player_index == -1`, `0x479920`) lee la **`s_action_queue`** del jugador, que en el datum está en `+0x120` (BlamLib: `s_player_client_update::action_queue`; `s_simple_circular_queue` = `max_queue_size +0x0`, `entry_size +0x4`, **`user_data` +0x8**, `start +0xC`, `end +0x10`).
- `player_new` (`0x476340`) escribe **`-1`** en `+0x120, +0x124, +0x128, +0x12C` (`0x476445-0x476457`): la cola queda “envenenada” a la espera de que la inicialice el flujo de update del cliente. Al leer `user_data = [player+0x128] = -1`, la instrucción de `0x4799A0` (`mov eax,[edi+edx*4]`) accede a `0xFFFFFFFF + índice*4` → `0xC0000005`.
- El `EnsureClientPlayerDatums()` de §26 llamaba a `player_new` **por su cuenta y demasiado pronto** (`tick 0`, antes de `game_settings`/`client_loaded`, y encima sobre el host, `machine 0`). El datum creado entraba en el recorrido del mismo tick con la cola a `-1` y el juego caía. El flujo nativo (`0x4DD270 -> 0x4E1930 -> 0x4E1CC0 -> player_new`) sí deja que el **update-client** del motor inicialice esa cola en el siguiente `server_game_update`; crear el datum fuera de ese flujo no.

**Fix (solo `opence_bots_module.cpp`):**
1. **Eliminados `EnsureClientPlayerDatums()` y `PlayerNewAtRosterSlot()`** (y su llamada desde `UpdateForClient`). No se ejecuta `player_new` fuera del flujo del motor. Un “fallback tardío” (tick > 30) tampoco sería seguro, porque `player_new` deja la cola a `-1` igualmente y solo el flujo update-client la inicializa.
2. Se conserva la solución de §26 en el **host** (`HideBotsFromRoster`/`RestoreBotsInRoster`): al omitir los bots del paquete de settings, el mensaje 23 de cada bot ya no es un duplicado en `network_game_add_player` (`0x4E1930`), el handler nativo del cliente (`0x4DD270`) ejecuta `0x4E1CC0 -> player_new` y el propio motor inicializa la `s_action_queue` por su ruta de update-client. Es la vía 100 % nativa.
3. Se conserva el diagnóstico `[CLIENT]` en `C:\HALOCE\opence_bots_trace_client.log` (roster y datums) y el resto de §24–§26.

**Verificación:** `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_5d_release.log`, `exit=0`; `opence_bots_module.cpp` recompilado). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`51343A1F319B942DD8F328F364E6C84276F49A09F77CCC2ADE76F0B7609BA972`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`. Backup del build §26 (`B33B5FAC…`) en `dinput8.dll.bak_20261205_154709`. Trazas antiguas eliminadas.

**Qué buscar en runtime (host + `Multiclient.exe`, 8 bots):**
- Cliente: sin crash; `[CLIENT] machine 9 state 3 | roster player_count …` con los bots en `roster slot …` y sus `datum …` (creados por el mensaje 23 nativo).
- Host: `bot roster entries hidden …` / `restored …` y `[NET] machine 9 joined and loaded …`.
- En el cliente: los 8 bots en Tab, bipeds moviéndose/disparando, sin `"<bot> quit"`.

## 28. Fase 3k — Ranuras del roster: los bots reservan 2..9 y el humano entra en la 1 (sin huecos, sin `player_count` fijo)

**Síntoma (build `51343A1F…`, §27):** el host oculta/restaura (`player_count now 1` → `restored … player_count 10`) y anuncia los 8 bots; el cliente no crashea pero queda con **cero `player_datum`** (`[HUMAN] no local player in the game`, pantalla negra) y su roster solo muestra `slot 0: It'sMe` y `slot 1: <cliente>` — sin bots.

**Causa raíz (traza de ambos procesos):**
- `HideBotsFromRoster()` ponía `player_list_index = -1` en los bots ocultos, **liberando sus ranuras** de roster. El jugador del cliente que entra se añade con `network_game_add_player`, que toma la **primera ranura con `player_list_index == NONE`**: como los bots 1..8 quedaban libres, el humano caía en la **ranura 1** (la de un bot).
- Al restaurar, los snapshots de los bots se escribían de vuelta en 1..8, **pisando la entrada del humano**; además `player_count` se fijaba a 1 al ocultar y se incrementaba 8 veces al restaurar, sin contar a los humanos reales (de ahí `2`, `3`, `10`, `11` inconsistentes entre corridas).
- Con el roster humano/bots desalineado, el cliente no obtiene una ranura/datum coherente para sí mismo ni para los bots (su alta nativa `0x4DD270 → 0x4E1930 → 0x4E1CC0` no encuentra un hueco válido), y `player_new`/update-client no crean ningún `player_datum`.

**Fix (solo `opence_bots_module.cpp`, sin mover datums):**
1. **Los bots reservan ranura de roster = su `machine_index`, empezando en 2.** `FindFreeBotMachine()` recorre desde `FirstBotMachine() + 1` (2..15) y `CreateBotPlayer` fija `bot.player_list_index = machine_index` (si la ranura está libre) antes de `NetworkGameAddPlayer`. Así los bots ocupan **2..9** y la **ranura 1 queda libre para el primer cliente humano**. La ranura de roster es también la ranura del `player_datum` y el índice de sus `s_player_action`; al no moverse, el cliente crea el datum en el mismo índice que el servidor.
2. **`HideBotsFromRoster()` cuenta humanos reales y reserva las ranuras de los bots.** Calcula `human_count` = entradas válidas que **no** son bots (`!g_bot_player_slots[slot] && machine_index >= 0`), invalida a los bots (`machine/controller/team = -1`, nombre vacío) **manteniendo `player_list_index = slot`**, y fija `server->game.player_count = human_count`. Con las ranuras 2..9 reservadas, `network_game_add_player` ya no puede darle una ranura de bot al humano: el cliente entra en la 1.
3. **`RestoreBotsInRoster()` recalcula y fija el total.** Cuenta los humanos presentes ahora (host + cliente), restaura los bots en **sus** ranuras 2..9 reafirmando `player_list_index = slot`, y fija `player_count = human_count + bots restaurados`. El host queda con host 0, cliente 1 y bots 2..9 (10 jugadores, sin huecos ni duplicados).
4. Se mantiene fuera el fallback `EnsureClientPlayerDatums()` de §27 (crear datums a mano dejaba la `s_action_queue` sin inicializar). La vía es la nativa: settings sin bots → el alta de cada bot no es duplicada → `0x4E1CC0 → player_new` → update-client inicializa la cola.

**Verificación:** `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_5e_release.log`, `exit=0`; `opence_bots_module.cpp` recompilado). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`726FDA1D544F1513E972EB916E0CBB0944C218AD8E3916ECA11759D1962FA47E`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`. Backup del build §27 (`51343A1F…`) en `dinput8.dll.bak_20261205_160415`. Trazas antiguas eliminadas.

**Qué buscar en runtime (host + `Multiclient.exe`, 8 bots):**
- Host: `bot roster entries hidden …: 1 humans, player_count 1` → al entrar el cliente, `restored …: 2 humans + 8 bots, player_count 10`; `player_count` del host = 10 y `[MIRROR]` con el humano en slot 1 y los bots 2..9.
- Cliente (`opence_bots_trace_client.log`): `[CLIENT] roster slot 0: machine 0 … It'sMe`, `slot 1: machine 1 … <cliente>` (el cliente ahora es machine 1), y `[CLIENT] datum` para sí mismo, el host y los 8 bots (slots 2..9).
- En el cliente: pantalla/cámara activas, los 8 bots en Tab una vez cada uno, bipeds moviéndose/disparando, sin `"<bot> quit"`.

## 29. Fase 3l — El alta de bots usaba `0x4ED510` (cola de campo), no el broadcast real `0x4E4FC0`

**Síntoma (build `726FDA1D…`, §28):** el cliente `Grumpy` (`machine 1`) entra perfecto (imagen, audio, HUD, `"Welcome Grumpy"`, bipeds y muertes en vivo), pero su roster se queda en `player_count 2` (solo `It'sMe` 0 y `Grumpy` 1), **sin los 8 bots en Tab** y sin aplicar sus `s_player_action`. El host sí registra el anuncio (`[NET] machine 1 joined and loaded (flags 0x7): re-announcing 8 bots`).

**Causa raíz (desensamblado de `0x4ED510` y del call site retail):**
- `0x4ED510` **no envía ningún mensaje ni mira `server->client_machines[]` ni `s_network_connection`**. Recibe EAX = definición de **campo** (`0x622AC0`, nombre `player_index`) y un argumento de pila (el handle del `player_datum`); lo único que hace es insertar ese índice en la cola del campo (`[def+0x58]`, un anillo/hash de 17 entradas, `0x622A90`) y devolver el slot, o `-1` si no hay hueco. El envío a las máquinas lo decide después el sistema de mensajes que consume ese campo (el `server_game_update`), no `0x4ED510`.
- El call site retail de `0x4E1CC0` (`push handle; eax=622AC0; call 0x4ED510`) es exactamente lo que hacíamos, pero **no es el broadcast de `_message_server_add_player_ingame` (23)**: por eso el cliente nunca recibía a los bots.
- El broadcast real de msg 23 es **`0x4E4FC0`**: EAX = `network_player*`, un argumento de pila = `server` (la propia función que el motor llama en `0x4E38D2` para `server->queued_player`). Copia los 0x20 bytes, construye el mensaje con `create_network_game_message` tipo `0x17` (23) y lo **difunde** con `0x4E4E30` (que exige `is_joined_to_game` y conexión válida → el cliente `flags 0x7` lo recibe; los slots de bot no están joined y se saltan). No llama a `player_new`, así que sirve para los bots, cuyo datum ya existe.

**Fix:**
1. **`opence_bots_net.cpp/.hpp`: nueva `Net::BroadcastPlayerAdded(server, player)`** que llama a `0x4E4FC0` (EAX = `&server->game.players[slot]`, un push = server) y devuelve AL. Es el alta nativa real, con el `network_player` completo (machine, controller, `player_list_index = slot`).
2. **`SyncBotsToJoinedMachines`** usa `BroadcastPlayerAdded(server, &server->game.players[s])` en vez de `QueueAddPlayerIngameBroadcast(datum)`. Con el roster de §28 (bots ocultos y ranuras 2..9 reservadas), el cliente no tiene duplicado: `network_game_add_player` acepta cada bot en su ranura 2..9 y `0x4E1CC0 → player_new` crea el datum; el update-client inicializa la `s_action_queue` por la vía del motor.
3. `QueueAddPlayerIngameBroadcast` se conserva solo como referencia y su comentario deja claro que **no** es el alta (es la cola del campo `player_index`).
4. **Cliente (`UpdateForClient`):** el cerebro de `bots.c` **no se ejecuta en un `network_client`** (`bots_act_here = connection != network_client && MayAct()`): en un cliente no se llama a `bots_update_actions` ni a `InjectActions`, así que `bots.c` no puede marcar ni escribir acciones para el humano local (cuya `machine` cae en el rango 1..15 de bots.c). El diagnóstico `[HUMAN] … bots.c says this machine is a bot` se fuerza a **0** cuando el proceso es `network_client` (antes reportaba 1 por el rango de máquinas, aunque el cerebro no corría).

**Verificación:** `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_6a_release.log`, `exit=0`; `opence_bots_module.cpp` y `opence_bots_net.cpp` recompilados). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`3163A8D0BD5471D63909AEB937EFF8C8AE45D1A1325C134AE6EACFD0E55D3B85`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`. Backup del build §28 (`726FDA1D…`) en `dinput8.dll.bak_20261205_162418`. Trazas antiguas eliminadas.

**Qué buscar en runtime (host + `Multiclient.exe`, 8 bots):**
- Host: `[NET] machine 1 joined and loaded (flags 0x7): re-announcing 8 bots (add_player_ingame 23 queued for 8)` y `OpenCE bots: machine 1 joined the game - 8/8 bots announced to it`.
- Cliente (`opence_bots_trace_client.log`): `[CLIENT] machine 1 state 3 | roster player_count 10` y `[CLIENT] roster slot 2..9` / `[CLIENT] datum` para los 8 bots; `[HUMAN] … bots.c says this machine is a bot: 0`.
- En el cliente: los 8 bots en Tab una vez cada uno, bipeds moviéndose/disparando con sus `s_player_action`, sin `"<bot> quit"`.

## 30. Fase 3m — El alta de bots llega ahora sí, pero en el tick del `client_loaded`: crash `0x47CB4F` por la cola de acciones sin inicializar

**Síntoma (build `3163A8D0…`, §29):** con `BroadcastPlayerAdded` (`0x4E4FC0`) los 8 mensajes 23 **llegan** al cliente (el host loguea el anuncio). Pero el cliente crashea con `0xC0000005` en **`0x0047CB4F`** justo al recibirlos, en la pantalla `Connected to server. Loading map Blood Gulch.`, antes de su primer `hook client entry` del mapa nuevo.

**Causa raíz (desensamblado de la ruta):**
- `0x47CB4F` pertenece a `0x47CB30`, el **dequeue de una cola circular simple**: `ebp` = cola, `[ebp+0x10]` = índice de fin, `[ebp+0x0C]` = inicio, `[ebp+8]` = array de entradas. Hace `eax = end; ebx = [data + eax*4]` y luego decrementa/copia la entrada. El fallo es `mov ebx,[ecx+eax*4]` con `ecx = [ebp+8]` (el puntero de datos) nulo o el índice fuera de rango: la cola todavía no está inicializada.
- `0x47CB30` se llama desde `0x4799E3`, dentro de `0x4798E0`, que recorre los `player_datum` y procesa la **`s_action_queue`** de cada jugador no local (datum `+0x120`, `s_simple_circular_queue` en `+0x120..+0x130`).
- El cliente envía `client_loaded` (flags 0x7 en el servidor) **antes de su primer tick** del mapa. El `BroadcastPlayerAdded` se disparaba en ese mismo tick; el cliente procesaba los mensajes 23 y creaba los `player_datum` de los bots mientras su update-client/colas aún no estaban inicializados, y el recorrido de colas de `0x4798E0` los alcanzaba con la cola a medio inicializar → crash en `0x47CB4F`. Es la misma ventana que §27 documentó para `player_new` fuera de flujo, pero ahora con el alta nativa durante la carga.

**Fix (solo `opence_bots_module.cpp`):**
- **Retardo de 30 ticks (~1 s) tras `flags & 0x6 == 0x6`** antes de emitir `BroadcastPlayerAdded`. Nuevo `g_bots_ready_tick[16]` (a -1 en `InitializeForNewMap` y en `ResetBotStateForNewGame`): cuando una máquina remota está joined+loaded se guarda el tick de `game_time_get()` y solo se anuncia cuando han pasado `k_bots_sync_delay_ticks = 30`. En ese momento el cliente ya está 100 % dentro del bucle de juego (update-client y tablas inicializados), como en cualquier alta nativa posterior.
- La traza lo deja explícito: `[NET] machine M loaded (flags 0x7): waiting 30 ticks before announcing the bots`, y después el anuncio de siempre.
- Se mantiene todo lo anterior: roster compacto (§28), `BroadcastPlayerAdded` (`0x4E4FC0`, §29) y cerebro desactivado en `network_client` (§29).

**Verificación:** `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_6b_release.log`, `exit=0`; `opence_bots_module.cpp` recompilado). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`19A73F419A32CE3A6884D9EEE9062BF275FDDC0104755EFC614DF509453A495E`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`. Backup del build §29 (`3163A8D0…`) en `dinput8.dll.bak_20261205_170826`. Trazas antiguas eliminadas.

**Qué buscar en runtime (host + `Multiclient.exe`, 8 bots):**
- Host: `[NET] machine 1 loaded (flags 0x7): waiting 30 ticks before announcing the bots` y, un segundo después, `[NET] machine 1 joined and loaded … re-announcing 8 bots` + `OpenCE bots: machine 1 joined the game - 8/8 bots announced to it`.
- Cliente: sin crash; `[CLIENT] machine 1 state 3 | roster player_count 10`, `[CLIENT] roster slot 2..9` / `[CLIENT] datum` para los 8 bots, `[HUMAN] … bots.c says this machine is a bot: 0`.
- En el cliente: los 8 bots en Tab una vez cada uno, bipeds moviéndose/disparando con sus `s_player_action`.

## 31. Fase 3n — El cliente ya no crashea, pero cierra con "The game has closed down.": el alta era un duplicado del roster de settings

**Síntoma (build `19A73F41…`, §30):** sin crash. Al tick +30 el host llama a `BroadcastPlayerAdded` (`0x4E4FC0`) para los 8 bots y el cliente cierra la partida al instante con **`"The game has closed down."`**.

**Validaciones exactas (desensamblado):**
- `0x4DF690` (handler msg 23) decodifica el `s_network_game_player` y llama a `0x4DD270`; si este devuelve `false`, llama a `0x4DC740` (marca *out of sync*) y el juego se cierra.
- `0x4E1E40` (validación del registro): `controller_index` debe ser **0** (`>=1` falla), `machine_index` **0..15**, y el `name` (`wchar_t[12]`) debe tener un terminador nulo dentro de los 12 caracteres.
- `0x4E1930` (`network_game_add_player`): `player_count < maximum_players`, `machine_index 0..15`, `controller_index 0`, **rechaza un `machine/controller` ya presente en el roster**, y usa el `player_list_index` recibido (no exige hueco libre si viene asignado).
- `0x4DD270`: exige que `0x4E1930` devuelva true, que el estado sea `ingame` y que `0x4E1CC0` (player_new en el slot) tenga éxito; si cualquiera falla → *out of sync* → cierre.
- Los campos de los bots cumplen todo (machine 2..9, controller 0, nombres cortos, list 2..9). El fallo era el **duplicado**: al retrasar el anuncio 30 ticks se seguía **restaurando** el roster en el `client_loaded`, y el motor envía una actualización de *game settings* durante/después del join; el cliente recibía los bots en su roster (2..9) **antes** del mensaje 23, y `0x4E1930` los rechazaba como duplicados → `0x4DD270` false → cierre.

**Fix:**
1. **Los bots permanecen ocultos del roster hasta que el anuncio termina.** Nueva `AnyRemoteMachinePendingSync()` = máquina remota que no ha cargado **o** que cargó pero aún no está marcada como sincronizada. `UpdateBotRosterVisibility` oculta mientras haya alguna pendiente y solo restaura cuando todas terminaron. Así cualquier *game settings* que el motor envíe durante el join/retardo **omite a los bots**, y el alta no es un duplicado.
2. **`SyncBotsToJoinedMachines` anuncia el snapshot oculto** (`g_hidden_bot_players[slot]`, con machine/controller/team/list/nombre válidos) en vez del roster visible; tras el anuncio, la siguiente pasada restaura el roster. El registro enviado mantiene `player_list_index = slot` (2..9), igual que el índice del datum y de sus `s_player_action`.
3. **Normalización defensiva del registro**: `primary_color_index` = `bot_index % 6` (paleta retail; antes 1..8) y se mantienen `controller_index = 0`, `machine_index 0..15`, `player_list_index = slot` y el nombre con terminador.
4. **Traza de cambios del roster en el cliente** (`TraceClientRosterChanges`, cada cambio de `player_count`/entradas, no una vez por segundo): muestra si un *settings* metió a los bots antes del alta o cuántos `add_player` se aplicaron.

> **Limitación conocida (multicliente):** `0x4E4FC0` **difunde** el mensaje 23 a todas las máquinas unidas, no solo a la que acaba de entrar. Con dos clientes, el ya sincronizado recibiría los mismos bots otra vez y `0x4E1930` los rechazaría como duplicados (cerraría). Para más de un cliente habrá que enviar el mensaje dirigido a la máquina que entra (crear con `create_network_game_message` y enviar con `0x4E4DA0`, que sí acepta un `machine_index`) o hacer que el handler del cliente tolere el duplicado. La prueba actual (1 host + 1 cliente) no se ve afectada.

**Verificación:** `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_6c_release.log`, `exit=0`; `opence_bots_module.cpp` recompilado). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`145B3466FF97E7DD98BB3CAD39A334FEC8E215CB412E0D0D930B333F75A56856`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`. Backup del build §30 (`19A73F41…`) en `dinput8.dll.bak_20261205_171712`. Trazas antiguas eliminadas.

**Qué buscar en runtime (host + `Multiclient.exe`, 8 bots):**
- Host: `bot roster entries hidden …` (sigue oculto durante el retardo), `[NET] machine 1 loaded … waiting 30 ticks`, y al anunciar `[NET] machine 1 joined and loaded … re-announcing 8 bots` + `8/8 bots announced`. La restauración (`bot roster entries restored …`) sale **después** del anuncio.
- Cliente (`opence_bots_trace_client.log`): `[CLIENT] roster changed: player_count 3, 4, … 10` con `slot 2..9` y `[CLIENT] datum` para los bots; sin `"The game has closed down."`.
- En el cliente: los 8 bots en Tab una vez cada uno, bipeds moviéndose/disparando con sus `s_player_action`.

## 32. Fase 3o — BUG 1 (humano remoto tratado como bot) y BUG 2 (primer mensaje 23 rechazado): registro explícito + sonda en `0x4DD270`

**BUG 1 — el host confunde al cliente humano remoto con un bot.**
- `bots.c` usa `bots_machine_is_bot(machine)` = `machine >= 1 && < 16`, y un cliente humano remoto tiene `local_player_index == NONE` en el servidor. El cerebro escribe una acción para su slot y `[MIRROR]` imprimía `bots.c says a bot: 1`.
- **Fix:** la verdad es solo el registro explícito del módulo. `[MIRROR]` reporta ahora `IsBotPlayer(player)` (máquina en el rango de bots **y** `g_bot_machine_slots[machine]` **y** `g_bot_player_slots[slot]` **y** la máquina sin conexión remota real). Además, justo después de `bots_update_actions` se **envenenan** (`control_flags = 0xFFFFFFFF`) las acciones de todo jugador que no esté en ese registro: aunque el cerebro escriba para el humano remoto, ningún consumidor (`GetPlayerAction`, `InjectActions`, `CountActions`) puede aplicar su acción. `InjectActions` ya solo entrega controles a `IsBotPlayer`.

**BUG 2 — el primer mensaje 23 se rechaza (`The game has closed down.`).**
- Ruta completa verificada: `0x4DF690` decodifica el registro y llama a `0x4DD270`; si devuelve `false`, `0x4DC740` marca *out of sync* y el juego se cierra.
- Ramas que devuelven `false` en `0x4DD270`:
  1. `0x4E1E40` falso: `controller_index != 0` (`<0` o `>=1`), `machine_index` fuera de `0..15`, o nombre sin nulo dentro de 12 `wchar_t`.
  2. `0x4E1930` falso: `player_count >= maximum_players`; `machine_index` fuera de `0..15`; `controller_index != 0`; **ya existe un `machine/controller` igual en el roster**; `network_player_is_valid` falso; o no hay slot libre y el `player_list_index` recibido es `NONE`/inválido.
  3. Estado del cliente `!= ingame` (`client->state != 3`).
  4. `0x4E1CC0` falso: su `player_new` (`0x476340` → `datum_new_at_index` `0x4D3830`) falla si el slot ya tiene datum o si el índice supera `players.max_datum`; entonces no encola y devuelve 0.
- El registro que enviamos cumple 1–2 (machine 2..9, controller 0, list 2..9, nombre corto, color 0..5) y el cliente está ingame, así que la sonda añadida imprime el estado exacto en cada alta para fijar la rama sin adivinar:
  - Nuevo hook de diagnóstico en **`0x4DD270`** (`AddPlayerIngameEntryHook`, restaurado en `Dispose`): en un `network_client`, **antes** del alta, escribe en `opence_bots_trace_client.log` una línea `[CLIENT] [ADD23] raw … | machine/cntrl/list/team/color/icon | client count/max/state | players max_datum datum_at_slot roster_match` con los 8 dwords crudos del registro recibido. Así se ve si el mensaje llega bien, si el slot ya tiene datum y si el roster del cliente ya contenía ese `machine/controller`.
  - **Fix preventivo del duplicado:** si el roster del cliente ya contiene exactamente ese `machine/controller` (una actualización de settings que se adelantó), la sonda elimina esa entrada obsoleta (`machine/controller/team/list = -1`, nombre vacío, `player_count--`) **antes** de que `0x4E1930` la vea; el alta del motor la vuelve a crear (el conteo neto no cambia). Nunca toca la máquina propia del cliente. Con §31 (bots ocultos hasta el anuncio) y esto, el alta no puede chocar con una copia previa de los settings.
  - `[CLIENT] roster changed: player_count N (player data max_datum M)` añade la capacidad real del array de jugadores del cliente, que es el otro límite que puede hacer fallar `player_new`.

**Verificación:** `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_6e_release.log`, `exit=0`; `opence_bots_module.cpp` recompilado). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`8FFDF427093A472FF32A3695F7EE72E3C302FDBDC3875E61EF71461686836D4F`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`. Backup del build §31 (`145B3466…`) en `dinput8.dll.bak_20261205_173250`. Trazas antiguas eliminadas.

**Qué buscar en runtime (host + `Multiclient.exe`, 8 bots):**
- Host: `[MIRROR] slot 1 … action no | bots.c says a bot: 0` para el humano remoto (y `1` solo para los bots reales 2..9); `CountActions` ya no cuenta al humano.
- Cliente: por cada bot, una línea `[CLIENT] [ADD23] raw … machine 2..9 ctrl 0 list 2..9 … client count 2→10 … datum_at_slot 0 roster_match -1` (o `roster_match` con la entrada que se elimina); después `[CLIENT] roster changed: player_count 3..10` y los `datum` de los bots. Sin `"The game has closed down."`.
- Si el alta aún fallara, las líneas `[ADD23]` dicen exactamente qué campo o límite la rechaza (`players max_datum` pequeño, `datum_at_slot 1`, `state` distinto de 3, etc.).

## 33. Fase 3p — Aislamiento del cierre: `0x4DD270` nunca se ejecuta

La sonda `[ADD23]` de §32 no aparece: el cierre en tick ~43 ocurre **antes** del alta. `player data max_datum 16` confirmado. Se añaden hooks de entrada (restaurados en `Dispose`):
- `0x4DF690` (handler msg 23) → log `[CLIENT] [MSG23] handler 0x4DF690 entered from 0x%08X` (dirección de retorno del dispatcher).
- `0x4DC740` (marca *out of sync* / cierre) → log `[CLIENT] [CLOSE] 0x4DC740 entered from 0x%08X (client 0x%08X)`.
Con ambas líneas se identifica la función exacta que cierra (decode del msg 23, dispatcher o replicación de objetos/bipeds). Build `build_6f_release.log`, DLL SHA-256 **`D64239A532148D70495FD8442773638560AE6C9622061E7E4818D0A4F2A7637F`**, backup `dinput8.dll.bak_20261205_174626`.

## 34. Fase 3q — Crash `0x47CB4F` tras las altas: `s_action_queue` con `user_data = -1`

Tras los 8 `add_player_ingame` (count 2→10), el cliente cae en `0x47CB4F` = `0x47CB30` (dequeue de la `s_action_queue` del player datum, +0x120). `player_new` deja `user_data` (+0x128) y start/end (+0x12C/+0x130) a `-1` hasta que el update-client los inicializa; el walk de acciones (`0x4798E0`) llega antes y hace `mov ebx,[user_data+end*4]` con `user_data = -1`. Fix: guard en `0x47CB30` (`ActionQueueDequeueGuard`, restaurado en Dispose) que trata la cola como vacía (`ret` con EAX=0) si `user_data` es null/-1 o start/end es -1, sin desreferenciar. Build `build_7a_release.log`, DLL SHA-256 **`C4BC3E67AD140E6F9F9AC408796F9EF23B7E87026341F7CE7CDE5C346488394C`**, backup `dinput8.dll.bak_20261205_175307`.

## 35. Fase 3r — `0x4799A0`: el bucle de suma de `0x4798E0` también lee la cola sin inicializar

`0x4798E0` recorre los player datums no locales y **suma los ticks restantes** de su `s_action_queue`: en `0x47998E` (start==end → vacía) y en `0x4799A0` `eax=[user_data+end*4]; ebx=[eax+4]` (con `user_data = [player+0x128]`). Los datums 2..9 recién creados tienen `user_data/start/end = -1` (poison de `player_new`), así que el acceso directo a `user_data`/entries vuelve a fallar, aunque el dequeue ya estuviera protegido. Fix completo en `0x4798E0` (hooks restaurados en Dispose):
- `0x47998E` (`ActionQueueSumGuard`): si `user_data` es null/-1 o start/end es -1, salta al siguiente player datum (`0x479D23`).
- `0x4799A0` (`ActionQueueEntryGuard`): si la entrada `[user_data+end*4]` es null, corta la suma de ese jugador (`0x4799B7`) en vez de hacer `[eax+4]`.
Build `build_7b_release.log`, DLL SHA-256 **`F0E7CAA6A6600F2CA195F5D5A40ADA5B7CC798716AD88AA7CDA704D973FFDB13`**, backup `dinput8.dll.bak_20261205_175941`.

## 36. Fase 3s — Cierre en tick 41 sin `0x4DC740`: instrumentados los handlers que pueden terminar la partida

El cliente sobrevive 13 ticks con `player_count 10` y cierra con `"The game has closed down."` sin entrar en `0x4DC740`, así que no es el fallo de alta. Se instrumentan los handlers de mensaje que cambian el estado/finalizan (thunks `0x4DEC09/19/27/37/45`):
- `0x4DF730` (msg 24, `remove_player_ingame`) → `[CLIENT] [MSG24] … entered from 0x%08X`.
- `0x4DF7F0` (msg 25, `game_over`) → `[CLIENT] [MSG25] … entered from 0x%08X`.
Con la dirección de retorno se identifica el disparador exacto del cierre (mensaje de red o fin de partida) en el siguiente log. Build `build_7c_release.log`, DLL SHA-256 **`87E9CB962DBCB09F1FE7064532C4B031B7204691855D711EFAB613669A4A0E56`**, backup `dinput8.dll.bak_20261205_180800`.

## 37. Fase 3t — "A networking error has occurred." en el HOST: el roster no debe contener las máquinas 2..9

El cliente tenía los 10 jugadores/datums; era el **host** el que cerraba justo tras `bot roster entries restored after the join` (`player_count 10`). El `server->game.players` es una tabla de red: al incluir a los bots con `machine_index 2..9` (cuya entrada en `client_machines` no tiene conexión real, solo comparte la del host) los recorridos de envío/validación del servidor acaban en error de red y terminan la partida. Fix: **los bots no se restauran nunca en `server->game.players` durante la partida** (`UpdateBotRosterVisibility` solo oculta); viven en sus `player_datum`/unidades y cada cliente que entra los recibe con `BroadcastPlayerAdded` del snapshot oculto. El reset de cambio de mapa sigue limpiando los slots. Build `build_8a_release.log`, DLL SHA-256 **`550794D523C86061A98D53C6B2137CF0D2F53174BFA11C3D7D969CC133BB4756`**, backup `dinput8.dll.bak_20261205_183429`.

## 38. Resumen maestro para la próxima sesión (cierre de sesión, dic 2026)

### 38.1 Rutas y entorno de trabajo
- Proyecto OpenSauce: `C:\Users\CrMar\Desktop\OpenSauce-master`.
- Código de bots: `OpenSauce\shared\Include\OpenCE\bots\`:
  - vendorizados: `bots.c`, `bots.h`, `bots_combat.c/.h`;
  - módulo OpenSauce: `opence_bots_module.cpp/.hpp`, `opence_bots_runtime.cpp`, `opence_bots_bridge.cpp`, `opence_bots_tags.cpp`, `opence_bots_types.h`, `opence_bots_layout_audit.c`, `opence_bots_compat.h`, `opence_bots_settings.cpp/.hpp`;
  - pathfinding: `opence_bots_pathfinder.cpp`, `opence_bots_pathfinder_core.hpp`, `opence_bots_path_api.c`, `opence_bots_path.h`, `opence_bots_pathfinder_test.cpp`;
  - red: `opence_bots_net.hpp/.cpp`;
  - Fase 4 (Hito 4A, **sin enlazar aún**): `opence_bots_map.hpp` (~147 líneas) y `opence_bots_map.cpp` (~785 líneas).
- Props de build: `OpenSauce\shared\config\msbuild\OpenCE_Bots.props` y `OpenCE_Net.props` (este último compila `opence_bots_net.cpp`). Se compilan con `build_win32.cmd` (MSBuild 12.0 + VS2013, toolset v120, **Release|Win32**) contra `haloce.exe` v1.10.0.621.
- Despliegue/pruebas: `C:\HALOCE\dinput8.dll` (build actual §37, SHA-256 `550794D523C86061A98D53C6B2137CF0D2F53174BFA11C3D7D969CC133BB4756`, backup `dinput8.dll.bak_20261205_183429`).
- Trazas: `C:\HALOCE\opence_bots_trace.log` (Host) y `C:\HALOCE\opence_bots_trace_client.log` (Cliente, fichero propio desde §26). Prueba: Host en `2302` + `Multiclient.exe -port 2303 -connect 127.0.0.1:2302`.
- Repo de referencia OpenCE/HCE: `C:\Users\CrMar\Desktop\OpenSauce-master\halo-content-evolved-main\source\` (networking, game, players, etc.).

### 38.2 Direcciones de `haloce.exe` 1.10.0.621 ya resueltas (NO volver a desensamblar)
- `0x4E4FC0`: `BroadcastPlayerAdded` (EAX = `network_player*`, un arg = server) → construye y difunde `_message_server_add_player_ingame` (**msg 23 / 0x17**). Es el alta real de un jugador ya existente; usada por `Net::BroadcastPlayerAdded`.
- `0x4E1CC0`: alta + `player_new` (crea el datum) y cola del campo `player_index` (`0x4ED510`). No sirve para un datum ya existente.
- `0x4DF690` (handler msg 23) → `0x4DD270` (`network_game_client_add_player_to_game`) → `0x4E1E40` (valida `controller_index == 0`, `machine_index 0..15`, nombre null-terminated) / `0x4E1930` (`network_game_add_player`: rechaza duplicado `machine/controller`) / `0x4E1CC0` → `0x476340` (`player_new`).
- `0x4DF730` (msg 24 `remove_player_ingame`), `0x4DF7F0` (msg 25 `game_over`), `0x4DC740` (client *out-of-sync* / cierre).
- `0x4798E0` (walk por player datums; suma `s_action_queue` en `0x47998E` y `0x4799A0`) y `0x47CB30` (dequeue de la cola). Cola en `player+0x120`: `user_data` `+0x128`, `start/end` `+0x12C/+0x130`; `player_new` los deja a `-1` hasta el update-client.
- Trampas ya corregidas con hooks (restaurados en `Dispose`): `ActionQueueDequeueGuard` (`0x47CB30`), `ActionQueueSumGuard` (`0x47998E`), `ActionQueueEntryGuard` (`0x4799A0`); probes `[ADD23]` en `0x4DD270`, `[MSG23]` en `0x4DF690`, `[MSG24]`/`[MSG25]` en `0x4DF730`/`0x4DF7F0` y `[CLOSE]` en `0x4DC740`.

### 38.3 Estado actual exacto (§33–§37)
- **Fase 1 y 2: 100% completadas** (hasta 15 bots locales, pathfinding sobre BSP de colisión, HUD/daño limpios).
- **Fase 3 (netcode retail CE 1.10):**
  - BUG 1 resuelto: `IsBotPlayer()` usa `g_bot_machine_slots`/`g_bot_player_slots` y excluye conexiones remotas reales; el humano remoto (`machine 1`, `local == -1`) ya no se trata como bot, y las acciones fuera del registro se envenenan tras `bots_update_actions`.
  - Cliente validado hasta **10 jugadores** (`It'sMe`, `Crazy` + bots `Jenkins`..`Rawley`) con los guards de `s_action_queue`: **cero crashes**.
  - **§37 (último fix compilado, pendiente solo de test visual al reiniciar):** para que el Host no dispare `"A networking error has occurred."` al iterar máquinas `2..9` sin socket UDP, `UpdateBotRosterVisibility` **mantiene los bots ocultos de `server->game.players` durante toda la partida**. Siguen vivos en sus `player_datum`/unidades y cada cliente que entra los recibe con `BroadcastPlayerAdded` (msg 23) desde el snapshot oculto.
  - Limitación conocida: `0x4E4FC0` difunde a todas las máquinas unidas; con **varios clientes** un cliente ya sincronizado recibiría los bots otra vez (duplicado). Para multicliente: envío dirigido (`create_network_game_message` + `0x4E4DA0`) o tolerar el duplicado en el cliente.
- **Fase 4 (`BOTS_AI_UPGRADE_PLAN.md`):** **Hito 4A completado (sin enlazar)**: `opence_bots_map.hpp/.cpp` listos, con `item_collection` ya guardado para 4B.

### 38.4 Checklist de arranque para la próxima sesión
1. Compilar `Release|Win32` y ejecutar la prueba rápida Host (`2302`) + Cliente (`Multiclient.exe -port 2303 -connect 127.0.0.1:2302`) para confirmar visualmente el fix §37 (`550794D5…`): 8 bots en Tab, moviéndose, sin `"A networking error has occurred."` ni cierres.
2. Enlazar Fase 4A: añadir `opence_bots_map.cpp` a `OpenCE_Bots.props` y llamar `Map::OnMapLoad()`, `Map::Reset()`, `Map::Tick()` y `ChooseGlobalWaypoint()` desde `opence_bots_module.cpp`.
3. Continuar **Hito 4B** (recogida de armas/granadas con el `item_collection` guardado), **4C** (vehículos/artilleros), **4D** (movimiento humanoide) y **4E** (adaptador OpenCE).

### 38.5 Notas operativas
- No relanzar el juego ni tomar capturas (reglas de `AGENTS.md`): compilar/desplegar y dejar la prueba al usuario.
- No volver a desensamblar: usar las direcciones de §38.2 y los documentos de §33–§37.
- Build rápido: `cmd /c "build_win32.cmd ""OpenSauce\OpenSauce_Pc.sln"" Release Win32"`; desplegar `bin\Release\Win32\Halo1_CE\dinput8.dll` a `C:\HALOCE\dinput8.dll` con backup con fecha.
- Toda la instrumentación de red (`[ADD23]`, `[MSG23..25]`, `[CLOSE]`, guards de cola) es reversible: se restaura en `Dispose`.

## 39. Fase 3u — El `"A networking error has occurred."` del Host lo dispara el **loopback local** del propio `0x4E4FC0`

**Desensamblado de `0x4E4FC0` (dumpbin, exe real; ver §38.2):** construye el mensaje 23 con `create_network_game_message` (`0x4D3EE0`, tamaño 0x600) y lo difunde con **`0x4E4E30`** con estos argumentos de pila: `arg0=0`, `arg1=mensaje`, `arg2=1`, `arg3=0`, **`arg4=1`**, `arg5=3` (`push 1` en `0x4E5030`); `ecx` = `server`. Ignora el valor devuelto. `0x4E4E30` es el *send_message_to_all_machines*: por cada uno de los 16 slots (`server+0x3F8`, stride `0x60`) exige **`flags & 2` (is_joined_to_game)** (`0x4E4E68`), salta las conexiones locales **solo si `arg4==0`** (`0x4E4E76`), exige `connection != null` y el bit de conexión cerrada a cero, y llama a `0x4E0290`; devuelve `FALSE` si una escritura falla.

**Causa raíz del cierre del Host:** con `arg4 == 1`, el mensaje 23 se envía **también a la máquina local 0** (la conexión loopback del listen server). En este proceso el `player_datum` del bot ya existe en su ranura 2..9, así que al procesar su propio mensaje el cliente local hace `0x4DF690 → 0x4DD270 → 0x4E1930` (acepta: el roster tiene el bot oculto) `→ 0x4E1CC0 → player_new (0x476340) → datum_new_at_index (0x4D3830)`, que **falla por slot ocupado**; `0x4DD270` devuelve 0 y el handler marca *out of sync* (`0x4DC740`) → `"A networking error has occurred."` y vuelta al menú (`old map disposed`). Es el mismo tipo de fallo que §27/§30 pero **dentro del propio Host**, y explica que aparezca justo tras `BroadcastPlayerAdded`.

**Fix (solo `opence_bots_net.cpp` + diagnóstico en `opence_bots_module.cpp`):**
- `Net::BroadcastPlayerAdded` **limpia el bit 1 (joined) del slot de máquina local** (`connection->is_local_connection`, la del host) durante la llamada a `0x4E4FC0` y lo restaura después: con ese bit a cero, `0x4E4E30` salta la máquina 0 y el mensaje solo viaja a los clientes remotos. No se toca `0x4E4FC0` (sigue sirviendo a `server->queued_player` del motor).
- `[ADD23]` (`AddPlayerIngameProbe`), `[MSG23]` (`Msg23EntryProbe`) y `[CLOSE]` (`ClientCloseProbe`, hook en `0x4DC740` con `_ReturnAddress()`) ya **no filtran por `network_client`**: en el Host escriben `[SERVER] …`, de modo que si el cierre volviera se vería el `roster_match`/`datum_at_slot 1` del bot y el caller exacto de `0x4DC740`.

**Verificación:** `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_3u_release.log`; `opence_bots_net.cpp` y `opence_bots_module.cpp` recompilados). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`E326A838E765C1162D2FC6CF329F458172727E14383E94BB1DA0965C57E32865`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; backup del build §37 (`550794D5…`) en `dinput8.dll.bak_20261205_191048`.

**Qué buscar en runtime (host + `Multiclient.exe`, 8 bots, `<Trace>true</Trace>`):** el Host **no** debe mostrar `"A networking error has occurred."` al anunciar los bots (`OpenCE bots: machine 1 joined the game - 8/8 bots announced to it`). En el trace del host: `[NET] machine 1 joined and loaded … re-announcing 8 bots`, y **ninguna** línea `[SERVER] [MSG23]`/`[SERVER] [ADD23]` (el loopback ya no recibe el alta) ni `[SERVER] [CLOSE]`. En el cliente (`opence_bots_trace_client.log`) siguen saliendo sus `[CLIENT] [MSG23]`/`[ADD23]` con `datum_at_slot 0` y los 8 bots en Tab.

## 40. Fase 3v — Bots de vuelta en el roster tras el anuncio: replicación de posiciones/equipos y guarda del envío por máquina

**Síntomas (tras §39, >8000 ticks estables):** (1) en el Cliente los bipeds de los bots (`0xE2C30054`…) tienen `player 0xFFFFFFFF` y su `pos` solo cambia al morir/reaparecer, y no hay hit-reg remoto; (2) `roster slot 2 team 0` frente a `datum 2 team 1` en el Tab del Cliente.

**Causa:** al dejar los bots ocultos **toda** la partida (§37) el servidor no los tiene en `server->game.players`, que es la tabla con la que replica jugadores (y por tanto sus unidades/posiciones/equipos) a las máquinas humanas; el mensaje 23 solo crea el datum en el cliente, no le llega estado. El desfase de equipo es la entrada del roster restaurada con el valor del snapshot oculto mientras el datum (lo que puntúa el motor) tiene otro.

**Cambios (solo `opence_bots_module.cpp`):**
- `UpdateBotRosterVisibility` ya no oculta siempre: oculta **solo mientras** `AnyRemoteMachinePendingSync()` (máquina remota sin cargar o sin anunciar) y, en cuanto todas están sincronizadas, llama a `RestoreBotsInRoster()`. Los bots vuelven a `server->game.players` → el servidor replica sus entidades/posiciones/equipos al `machine 1`.
- **Guarda nueva del envío por máquina, `0x4E4DA0`** (`BotMachineSendGuard`): `EAX` de entrada = `machine_index` (0..15 o -1; la función lo compara con `slot+0xC`), `__cdecl` (los argumentos los limpia el llamador con `add esp,1Ch`, `38h` o `3Ch`; verificado en los 27 call sites), el prólogo son 5 bytes (`push ecx; push ebx; push edi; mov edi,eax`) y continúa en `0x4E4DA5`. `IsBotMachineIndex` = slot registrado por el módulo y **no** `MachineIsRemote`; si es un bot, `popad; mov al,1; ret` (**sin limpiar argumentos**, el llamador lo hace) sin tocar la conexión; si no, reejecuta el prólogo original y salta a `0x4E4DA5`. Las difusiones `0x4E4E30`/`0x4E4EF0` no se tocan: ya saltan cualquier máquina sin el bit `is_joined_to_game`, así que los bots (flags `0x1`) no reciben paquetes y el `machine 1` sí recibe todo.
- **Equipo:** `RestoreBotsInRoster` copia `team_index` desde el `player_datum` (la verdad del motor) y `EnsureBotMachines` reafirma cada tick `entry.team_index == player.team_index` (y `player.network_player.team_index`) cuando el roster está visible; en FFA sigue el `NONE` de §17.
- La guarda se instala en `Initialize` y se restaura en `Dispose` (`51 53 57 8B F8`).

**Verificación:** `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_3v_release.log`; `opence_bots_module.cpp` recompilado). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`7D471AE13630CD4A139BF8530D84A54956EC39D2D45C15988D88A0AD0B37A325`** (build corregido; el primero de esta fase, `A8CF3E08…`, crasheaba al arrancar la partida porque la guarda hacía `ret 1Ch`), idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; backups: `dinput8.dll.bak_20261205_192954` (§39) y `dinput8.dll.bak_20261205_193753` (`A8CF3E08…`).

**Qué buscar en runtime (host + cliente, 8 bots):** en el trace del host `bot roster entries restored after the join: 2 humans + 8 bots, player_count 10` y **no** debe volver `"A networking error has occurred."`; en el cliente los `pos` de los bipeds de los bots cambian cada tick, `player` deja de ser `0xFFFFFFFF` y el hit-reg remoto funciona; en el Tab del cliente el `team` del `roster slot N` coincide con el `datum N`.

## 41. Fase 3w — Respawn limpio de los bots tras el `msg 23` (los bipeds creados antes del alta quedaban sin vincular)

**Síntoma (log del cliente, tick 3106):** los bots que mueren y reaparecen **después** del `msg 23` (`datum 3` unit `0xE2E30068`, `datum 8` unit `0xE2DF0066`) sí se mueven, se vinculan al `player_datum` y actualizan equipo; los que conservan el biped **creado antes** del alta siguen con `unit 0xFFFFFFFF` y congelados. Un biped creado antes de que el cliente tenga el `player_datum` nunca se le vincula.

**Fix (solo `opence_bots_module.cpp`):** tras anunciar y restaurar el roster se fuerza **un respawn por bot**:
- `SyncBotsToJoinedMachines`, si `announced > 0`, programa `g_bots_respawn_tick = game_time_get() + k_bots_respawn_delay_ticks` (10 ticks, para que el cliente haya procesado los mensajes 23).
- `UpdateBotRosterVisibility`, con el roster ya restaurado, ejecuta `RespawnBotsAfterAnnounce()` cuando llega el tick: por cada jugador bot borra su biped con **`Yelo::blam::object_delete`** (la eliminación real del motor, que codifica el mensaje de borrado de objeto del update; `object_delete_to_network` de OpenSauce **solo codifica**, no borra: `Game/EngineFunctions.cpp:1405`) y deja `player.slave_unit_index = NONE` con `last_slave_unit_index` al anterior. El bucle de respawn del motor (`0x461AD0`/`0x461D10`) crea el biped nuevo y el servidor envía su **creación nativa**, que el cliente vincula al `player_datum` que ya tiene. Ni killfeed ni puntuación (no es una muerte).
- `g_bots_respawn_tick` se resetea en `ResetBotStateForNewGame` e `InitializeForNewMap`.

**Verificación:** `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_3x2_release.log`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`FB31E6EA24AAA0CE45A9422B3ED3F50830321AF4D66F3E7CE16E766620DF5CD8`**; backup del build §40 (`7D471AE1…`) en `dinput8.dll.bak_20261205_194831`.

**Qué buscar en runtime (host + cliente, 8 bots):** en el host, `OpenCE bots: 8 bots respawned so the clients bind their units` (~10 ticks después del anuncio) y en el trace `bot respawn after the announcement: 8 bots without a unit…`; en el cliente, **todos** los bots con `unit` distinta de `0xFFFFFFFF` (no solo los que mueren) y `pos` actualizándose cada tick, sin bipeds duplicados ni fantasmas.

## 42. Fase 4 — Hitos 4A (capa de mapa) y 4B (armas/municiones/granadas)

**Enlazado (solo `OpenCE_Bots.props` + `opence_bots_module.cpp`; `opence_bots_net.cpp` no se toca):**
- `opence_bots_map.cpp` y `opence_bots_weapons.cpp` añadidos a `OpenCE_Bots.props` (junto a sus `.hpp` como `ClInclude`).
- `Map::OnMapLoad()` en `InitializeForNewMap`, `Map::Reset()` + `Weapons::Reset()` en `DisposeFromOldMap` (y en el arranque del mapa), `Map::Tick()` una vez por tick de juego en `ComputeActionsOncePerTick()` (refresca `runtime_object_index` de cada equipo).
- `Map::ChooseGlobalWaypoint` se usa cuando el bot **no tiene acción** del cerebro (`has_action == false`): se sintetiza un `opence_player_action` de patrulla (throttle 1, facing al waypoint) y se aplica por el mismo `ApplyControl` y la misma cola de red (`Net::InjectAction`), con `role = roamer`, `game_type = -1` (todos) y su equipo.

**Hito 4B (`opence_bots_weapons.hpp/.cpp`)** — `Weapons::Plan(input, output)`:
- Lee el inventario vivo del bot (`s_unit_datum`: `weapon_object_indices[0..3]`, `current_weapon_index`, `grenade_counts`, munición del arma activa por `s_weapon_datum.magazines[0]`) y los pickups vivos de la capa de mapa (`live_object_handle` → `s_object_data::definition_index`/`position`).
- Valor por nombre de tag igual que el port (`rocket 9, sniper/shotgun 8, pistol/fuel rod/plasma cannon 7, AR 6, needler/plasma rifle 5, flamethrower 4, plasma pistol 3`, default 4); `score = value*6 − distancia`, alcance 30 u.
- Filtros: no ir a por un arma cuya definición ya lleva (`unit_approve_weapon_pickup` la rechazaría), ni a por una de valor ≤ la mejor que lleva si no hay hueco libre; las granadas solo si no lleva ninguna.
- **Fuera de combate** (`in_combat` = trigger/melee del cerebro): sobreescribe el movimiento del brain (facing/throttle) hacia el pickup; a ≤2,5 u se para y pulsa `_unit_control_action_bit` durante 3 ticks (el examen del motor hace la recogida; pisar el arma también la recoge si hay hueco).
- Traza (2 s por bot): `bot N wants "<tag>" (value V, dist D, handle 0x…)` y `bot N patrols to (x y z) surface S`.

**Verificación:** `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_4a_release.log`; `opence_bots_map.cpp`, `opence_bots_weapons.cpp`, `opence_bots_module.cpp` recompilados). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`42B12A18F318560E0E52D489472C413326EB7CA044A1D62102665C82CDA1CBDF`**; backup del build §41 (`FB31E6EA…`) en `dinput8.dll.bak_20261205_195533`.

**Qué buscar en runtime (4A+4B):** al cargar Blood Gulch, los bots sin enemigo caminan a puntos del mapa (`bot N patrols to …`, no se quedan en círculo en la base); cerca de un arma/powerup aparece `bot N wants "…" (value …, dist …)` y el bot se desvía, la recoge (queda en sus manos) y vuelve al combate al ver enemigo (`in_combat` corta la capa). Sin líneas nuevas de crash en `opence_bots_trace.log`.

## 43. Fase 4 — 4B-fix (recogida real), 4C (vehículos) y 4D (paso de combate)

**4B-fix (`opence_bots_weapons.cpp`):** además de los `netgame_equipment` de la capa de mapa, `Plan` recorre **toda la tabla de objetos vivos** (`Yelo::Objects::ObjectHeader()`, tipo `_object_type_weapon`, sin `parent_object_index`, a **35 u**) — así ve armas tiradas/spawneadas por script que no tienen entrada de equipo. Armas de valor **≥ 5** (rocket, sniper, shotgun, plasma rifle, needler) reciben `+15` de puntuación (toman prioridad sin enemigo a quemarropa); con `current_empty` o `rounds <= 1` se acepta cualquier recambio aunque no haya hueco. La pulsación de `_unit_control_action_bit` es a **≤ 2,2 u**, 3 ticks por intento (el examen del motor recoge; se suelta al equiparla).

**4C (`opence_bots_vehicles.hpp/.cpp`, en `OpenCE_Bots.props`):** `Vehicles::Plan` lee los objetos `_object_type_vehicle` (Warthog/Scorpion/Ghost/Banshee/Shade por nombre de tag) a **≤ 25 u**, la ocupación por asientos (`units` con `parent_object_index` = vehículo y su `vehicle_seat_index`) y el equipo del vehículo:
- sin conductor y objetivo lejano (> 25 u) → va y se sienta de **conductor**; ya dentro (asiento 0) y con meta → `driving`: el módulo aplica el control **al vehículo** (`ApplyControl` con el `s_unit_datum` del vehículo: facing al waypoint + throttle).
- con conductor aliado (Warthog) → **artillero (asiento 2)** o **pasajero (1)** libre; Scorpion → artillero (1); torreta fija → asiento 0.
- A ≤ 3 u del vehículo pulsa `_unit_control_action_bit` (el examen del motor lo sienta).
Traza: `bot N goes to vehicle 0x… (seat S)` y `bot N drives vehicle 0x… yaw … throttle …`.

**4D (`opence_bots_movement.hpp` + implementación en `opence_bots_bridge.cpp`):** con el bot disparando/golpeando (`firing_now`), `Movement::StrafeThrottle` devuelve ±1 en `throttle_j` alternando cada **25–45 ticks** y `Movement::ExtraControlFlags` añade un **salto táctico** cada 60–90 ticks; el módulo además reduce el avance a 0,85 para no correr en línea recta. El estado se resetea por mapa.

**Verificación:** `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_4c_release.log`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`83B6F0BAEB6F91A4025E843314D82DCAE81EBFCB9605C6239919A1A11F6CA321`**; backup del build §42 (`42B12A18…`) en `dinput8.dll.bak_20261205_201505`.

**Qué buscar en runtime:** `bot N wants "…" (value ≥5, dist ≤35)` y recogida real de armas tiradas; `bot N goes to vehicle … (seat 1|2)` y subida a Warthogs aliados; `bot N drives vehicle …` con el vehículo moviéndose hacia el waypoint; en los duelos, el bot deja de correr recto (strafe lateral y saltos). `opence_bots_net.cpp` sigue sin tocarse.

## 44. Fase 4 — Interacción arreglada (4B/4C) y motor Lua (4E)

**4B/4C (facing de interacción):** `Weapons::s_bot_output` y `Vehicles::s_bot_output` llevan ahora **`pitch`** además de `yaw`; el módulo escribe los dos en `desired_facing_yaw/pitch` (que `ApplyControl` convierte en `facing_vector`/`aiming_vector`/`looking_vector`) también cuando el bot se planta a pulsar la acción, no solo al caminar. Rangos de la pulsación: armas **≤ 3,0 u**, vehículos **≤ 4,0 u**. Así el raycast/examen del motor (`player_examine_nearby_item` / `player_examine_nearby_vehicle`, que miran lo que la unidad **encara**) ve el objeto al apretar `_unit_control_action_bit`.
- Vehículos: los asientos se leen de los `unit` con `parent_object_index == vehículo` y su `vehicle_seat_index` (0 conductor; Warthog 2 artillero / 1 pasajero; Scorpion 1; Shade/torreta 0). Conductor (seat 0) → `facing` + `throttle` **al vehículo**; artillero/pasajero (seat > 0) → el control normal del bot (mira su enemigo y dispara) sigue aplicándose a su unidad, que es la que apunta la torreta.

**4E (`opence_bots_lua.hpp/.cpp` + `lua/`):** **Lua 5.4.6 stock** (32 `.c` + cabeceras, exentos `lua.c`/`luac.c`) compilado como C puro en `OpenCE_Bots.props` (`StructMemberAlignment=Default`), sin dependencias. Al iniciar carga todos los `C:\HALOCE\bots\scripts\*.lua`; **F7** y el comando **`bot_lua_reload`** recrean el estado y recargan en caliente (`Lua::Reload()`), con línea de consola.
- Global `bots`: `count()`, `get_pos(unit_handle)`, `set_goal(bot_index,x,y,z)`, `get_players()`, `spawn_object(type,name,x,y,z)` (tag_loaded + object_placement_data_new + object_new), `say(msg)`, `log(msg)`.
- Callbacks: `on_map_load(name)`, `on_tick(tick)`, `on_bot_think(bot_index, player_slot, unit_handle)`; si devuelve tabla `{move_x, move_y, yaw, pitch, fire, jump, action}` el módulo la aplica sobre la acción del cerebro (el `action` pulsa `_unit_control_action_bit`).
- Script de ejemplo en `C:\HALOCE\bots\scripts\example_tactics.lua` (comentado; patrulla al centro si se aleja y demuestra los callbacks).

**Verificación:** `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_4e_release.log`, 32 ficheros Lua compilados). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`34BDB7EFB0A8CC5F74BA57593730F509DABA437DE47871C50378F896A31C6C16`**; backup del build §43 (`83B6F0BA…`) en `dinput8.dll.bak_20261205_202908`.

**Qué buscar en runtime:** los bots se plantan a ≤3 u del arma **mirándola** y la recogen; `bot N goes to vehicle …` acaba en asiento (el biped desaparece dentro); F7 dice `OpenCE bots: Lua reloaded, N script(s)`; `example_tactics.lua active` en consola; cambiar el script y F7 aplica el cambio sin reiniciar. `opence_bots_net.cpp` sin tocar.

## 45. Fase 4 — Gestión en caliente (restar bots), menú F8 y API Lua ampliada

**Teclas:** la recarga de Lua pasa de **F7** (menú nativo del mod) a **F9**; **F6** añade 1, **Shift+F6** añade 4 y **Ctrl+F6** quita 1; **F8** abre/cierra el menú; **`bot_remove [N]`** quita N (por defecto 1); `bot_count` al bajar también elimina (en `EnsureBotPlayers`: `while(current > wanted) RemoveOneBot(false)`).

**Restar bots (`RemoveOneBot`, `opence_bots_module.cpp`):** elige el bot con `machine_index` más alto y, en orden seguro: borra su biped (`object_delete`, sin kill), vacía su cola (`Net::ClearQueueAtIndex`), invalida su entrada de roster (machine/controller/team/list = -1, `player_count--`), borra su `player_datum` (`datum_delete`), limpia `machine_to_player_table`, libera el slot de `client_machines` y sus banderas (`g_bot_machine_slots`/`g_bot_player_slots`), y baja el setting (`Ctrl+F6`/`bot_remove`). Traza `bot removed: player … machine … slot …`.

**Menú F8 (`opence_bots_menu.hpp/.cpp`, en el props):** panel GDI sobre la ventana (modo ventana; **no toca el dispositivo D3D, no puede crashear**), fondo con trama oscura y borde azul, sin bloquear el juego. Flechas arriba/abajo seleccionan, izquierda/derecha cambian, **Enter** ejecuta: `Bots active 0..15` (llama a `SetBotCount`), `Skill` (easy/normal/heroic/legendary), `Team mode` (Balanced/Team 0/Team 1/FFA), `Reload *.lua` y **cada `.lua` con `[ON]`/`[OFF]`** (el toggle recarga y el script deja de ejecutarse). El módulo implementa `MenuHost` (settings y conteo) y llama `Menu::Tick()` cada frame en `Update`.

**Lua (ampliación, `opence_bots_lua.cpp`):** memoria segura con `IsBadReadPtr`/`IsBadWritePtr`: `bots.read_u8/u16/u32/f32` y `bots.write_u8/u16/u32/f32`; `bots.get_unit_data(handle)` → `x,y,z,vx,vy,vz,health,shield,team,weapon,vehicle,seat_index,anim_state`; `bots.set_unit_pos(handle,x,y,z)`; `bots.set_unit_health(handle,shield,health)`. Registro de scripts con nombre+estado que sobrevive a las recargas (`ScriptCount`/`GetScriptEntry`/`SetScriptEnabled`) y carga que omite los `[OFF]`.
Script nuevo `C:\HALOCE\bots\scripts\squad_ai_sync.lua` (formación en V, líder por equipo cada segundo, reagrupación a 18 u, ajuste de vida) y `example_tactics.lua` actualizado a F9.

**Verificación:** `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_4f_release.log`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`C5772FCDD329E02268EF5FEB391FB756C30E3F3D0A88ACAF1AC36903EAAC80B1`**; backup del build §44 (`34BDB7EF…`) en `dinput8.dll.bak_20261205_204443`.

**Qué buscar en runtime:** F8 muestra el panel; bajar `Bots active` o Ctrl+F6 quita bots sin crash (consola `bot removed (machine N)`); F9 recarga (`Lua reloaded, N script(s)`); `[OFF]` en un script y Enter lo desactiva en caliente (deja de escribir en consola); `squad_ai_sync.lua` mantiene a los bots en V cerca de su líder. `opence_bots_net.cpp` sin tocar.

## 46. Fase 4 — Los scripts empiezan apagados y `bots.set_goal` se aplica

**Cambio de comportamiento:** todo `.lua` **descubierto por primera vez arranca `[OFF]`** (`LoadScripts`: `g_scripts[entry].enabled = false`); se enciende a mano desde el menú F8 y el estado se conserva mientras dura el proceso (las recargas F9 no lo pierden).

**`bots.set_goal` conectado:** en `InjectActions`, la meta que fija un script se usa antes que la capa de mapa, tanto para el *patrol* sin acción del cerebro (rama `else`) como para el objetivo del conductor de vehículo: si `Lua::GetBotGoal(bot_slot, …)` devuelve una meta, el bot la usa como waypoint (yaw + throttle 1).

**Scripts creados (todos `[OFF]` por defecto):**
- `bodyguard_follow_me.lua`: escolta en formación cerrada alrededor del humano (`machine 0`), huecos a 2,5–4,5 u, corre a máxima si está a > 6 u; al apagarlo vuelve la IA normal.
- `zombie_horde_hunt.lua`: todos los bots (sin importar equipo) van a la posición viva del humano, `fire` + `action` a < 3,5 u y avisos de oleada con `bots.say` cada 20 s.
- `vehicle_gunner_magnet.lua`: si el humano va en un vehículo (`vehicle != 0`, `seat_index >= 0`), los bots a ≤ 40 u van hacia él y pulsan `action` a ≤ 4 u para subir de artillero/pasajero.

**Verificación:** `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_46_release.log`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`14EF7DA9954781C776782E94F294B21FAFBD2D4ABF1E37D981BB50668A620225`**; backup del build §45 (`C5772FCD…`) en `dinput8.dll.bak_20261205_210812`.

## 47. Fix — cierre silencioso al crear el primer bot (`§46`)

**Causa raíz (dos capas, la misma familia):**
1. `Lua::CallGlobal` empujaba los argumentos en la pila de Lua y, si la función global (`on_tick`, `on_bot_think`, `on_map_load`) no existía —el caso normal con todos los scripts `[OFF]` de §46—, solo hacía `lua_pop(state, 1)`, **dejando los argumentos en la pila**. Con un bot, eso son 3 valores por bot por tick: la pila de Lua crece sin límite hasta agotarse y el proceso **sale en silencio** (sin assert ni CrashRpt).
2. §46 añadió además `Lua::GetBotGoal` en la rama de patrulla y en la meta del conductor, y `Lua::OnBotThink` por bot, es decir el camino que invoca el intérprete en cada tick aunque no hubiera ningún script encendido.

**Corrección:** `CallGlobal` descarta **función + argumentos** (`lua_pop(state, 1 + arguments)`) cuando la global no existe; `Lua::AnyScriptEnabled()` (algún script ON) y `Lua::HasAnyGoal()` (algún `set_goal` vigente) son puertas baratas y el módulo **no llama a Lua** si no hay nada encendido ni meta fijada (`OnTick`, `OnBotThink` y `GetBotGoal` quedan detrás de ellas). Con los tres scripts en `[OFF]`, el módulo no toca el intérprete en absoluto, como antes de §46.

**Verificación:** `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_47_release.log`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`A9BA2BC3672EA4982620373019DF1C9121D50A3740AEF65AB4F2E74A51B615AE`**; backup del build §46 (`14EF7DA9…`) en `dinput8.dll.bak_20261205_211744`.

## 48. Fix — betrayals en FFA y metas Lua con pathfinder

**BUG 1 (betrayals `-1` en Slayer FFA):** con todos los bots en `team = NONE (-1)`, `NONE` contra `NONE` cuenta como **mismo equipo** en el bitvector de `game_team_is_enemy`, así que una baja bot→bot se leía como *"was betrayed by"*. Ahora, cuando la partida **no es por equipos** (`!server->game.game_variant.universal_variant.teams`, sea cual sea el *Team Mode* del menú), `BotTeamForSlot` y el reaseguro por tick de `EnsureBotMachines` dan a **cada bot un equipo propio = su slot** (0..9, dentro del bitvector): todos enemigos entre sí y del humano ⇒ +1 por baja, sin traiciones. El menú muestra `FFA (game)` en esas partidas.

**BUG 2 (bots contra un punto fijo):** el módulo caminaba en línea recta a la meta de Lua, así que un muro la cortaba y el bot se quedaba empujando. Ahora, con meta de script activa, `Map::PathStep(from, to)` resuelve las superficies de origen y destino (`ResolveSurfaceIndex`) y usa **`opence_bots_path_search` + `opence_bots_path_smooth`** sobre el BSP de colisión para dar el primer punto del camino; solo si no hay camino se apunta directo. Además `bots.set_goal(bot_index, x, y, z, override_combat)` acepta el quinto argumento: con `true` el bot camina a la meta **aunque el cerebro esté en combate** (tomado antes que la IA normal, conservando sus bits de disparo).

**Scripts reescritos** (siguen arrancando `[OFF]`): `zombie_horde_hunt.lua` persigue la posición viva del humano con `set_goal(..., true)`, dispara solo a < 18 u y golpea a < 3.5 u con `yaw`/`pitch` reales, sin saltar; `bodyguard_follow_me.lua` círculo a 3.5 u con `set_goal(..., true)`, se detiene a < 5 u y vigila girando la vista sin disparar; `vehicle_gunner_magnet.lua` fija la posición viva del vehículo y solo pulsa `action` a < 3.5 u encarándolo.

**Verificación:** `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_48_release.log`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`02ADD32DF7C066B61063AA6C5A34F68ADD6C824599719C63B478E3001F4EB839`**; backup del build §47 (`A9BA2BC3…`) en `dinput8.dll.bak_20261205_213025`.

## 49. Fix — caché de camino por bot (60 FPS) y equipos FFA nativos

**BUG 1 (1 FPS con `zombie_horde_hunt` / `bodyguard_follow_me`):** el módulo llamaba `Map::PathStep` (búsqueda A* completa + suavizado) por cada bot y tick: con 15 bots son 450 búsquedas/s. Nueva **`Map::PathStepForBot(bot_index, …)`** con caché por bot (0..15, hasta 64 nodos): solo recalcula si el bot no tiene camino vigente, si el destino se movió **> 3.5 u** respecto al cacheado, o cada **15 ticks** (`next_recalc_tick = tick + 15`); en los intermedios devuelve el **siguiente nodo cacheado** (primer nodo a más de 1,5 u del bot, coste O(64) peor caso, normalmente el primero). La caché se vacía en `Map::Reset`. Los dos puntos del módulo (meta de script en patrulla y en el conductor) ya usan esa variante.

**BUG 2 (betrayal en slots 10..15):** `BotTeamForSlot` y el reaseguro por tick acotaban el equipo de FFA a 9, así que dos bots compartían el equipo 9 y su baja se contaba como traición. Ahora **cada bot usa su slot completo** (`team_index = índice del player datum`, la misma regla nativa de FFA en `game_engine_player_added`) y, además, el módulo sincroniza **`unit->object.owner_team`** con `player.team_index` en `EnsureBotMachines` (el motor puntúa con el equipo de la unidad), de modo que dos bots nunca comparten equipo y el humano sigue siendo enemigo de todos.

**Verificación:** `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_49_release.log`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`55D09E87C7E5776E3B852B2F89D9C2FFF271C7CA1B17FAD59CC9DAE1B5BDAA5E`**; backup del build §48 (`02ADD32D…`) en `dinput8.dll.bak_20261205_220011`.

## 50. Nombres sobre los bots (nametags) — `main.cpp` de masterDLL_V2

**Lo extraído de `C:\Users\CrMar\source\repos\masterDLL_V2\main.cpp`:** su `WorldToScreen` no usa matrices D3D: proyecta en **polares** con la posición de la cámara, su FOV (`cam +0x1C`), el yaw/pitch del jugador local y el viewport (`GetViewport`), con el ajuste 0.08 y `x = cx − tan(Δyaw)/tan(fovX/2)·cx`, `y = cy − tan(Δpitch)/tan(fovY/2)·cy`; el texto lo dibuja con una fuente D3DX (`DrawTextA`). Sus direcciones (`0x402AD4B8`, `0x6474EC`, `0x400506E8`) son de otra build, así que en CE 1.10 se usan las fuentes ya verificadas del módulo: la **unidad del jugador local** como cámara (posición + 0,6) y sus `looking_angles.yaw/pitch`.

**Implementación (solo `opence_bots_menu.cpp/.hpp` + `Game/Console.cpp`):** `WorldToScreen` polar idéntico en intención (FOV 70° con el ajuste 0,08, recorte a ±90° de yaw), dibujo con **GDI** en la ventana (la misma capa que el menú, sin tocar D3D9 ni provocar parpadeo). `DrawNametags()` recorre los jugadores bot registrados vivos, toma la cabeza (`position.z + 0.65`), descarta los que están a **> 60 u** o detrás de la vista y escribe `nombre + distancia (m)` en color por equipo (**rojo** 0, **azul** 1, **blanco** el resto/FFA), con sombra. Interruptor: nueva entrada **`Bot Nametags [OFF/ON]`** en el menú F8 (arranca **OFF**) y comando **`bot_nametags <0|1|on|off>`**.

**Verificación:** `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_50_release.log`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`63D3659FFED0BF5FC98645F3AF420F39CD5CB9951864B127F311D24E9DA56ED5`**; backup del build §49 (`55D09E87…`) en `dinput8.dll.bak_20261205_220715`.

## 51. Nametags con la cámara real de CE 1.10 (main.cpp)

El §50 usaba la unidad local como cámara, así que la proyección salía desplazada (un nombre que se iba de la pantalla). Ahora `DrawNametags` lee **las mismas direcciones que `main.cpp`** (confirmadas para CE 1.10): posición de cámara en **`0x6474EC`** (+0/+4/+8), **FOV en `0x6474EC+0x1C`**, yaw en **`0x402AD4B8`**, pitch en **`0x402AD4BC`**; `WorldToScreen` recibe ese FOV en vez de la constante (con el ajuste 0,08 y el recorte a ±90° de `main.cpp`). El resto del dibujo (GDI, cabeza `z+0.65`, ≤60 u, nombre + distancia, color por equipo) no cambia.

**Verificación:** `Release|Win32` con **0 errores** (`build_51_release.log`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`425A0C3DE8BB1392544C26F23FE4C7CC64CAF8D9C7CAB03957071FC8DC6806A8`**; backup del build §50 (`63D3659F…`) en `dinput8.dll.bak_20261205_221706`.

**Pendiente (no en este ciclo):** el resto de `main.cpp` (ESP de cajas, aimbot, tercera persona con hooks en `0x446585`/`0x4484BA`, retícula propia, alertas) son funciones independientes con sus propios hooks; se pueden portar por tandas sobre esta misma capa de proyección, que ya es la correcta.

## 52. ESP de cajas y distancia (portado de `main.cpp`)

Sobre la proyección ya correcta (§51) se porta el **ESP** de `main.cpp`: `DrawNametags` ahora también dibuja, por bot vivo (≤60 u y delante), la **caja** centrada en la cabeza con el color del equipo —`30×60` a pie y `70×90` dentro de un vehículo (`parent_object_index`)— usando `Rectangle` con pincel hueco, y debajo la **distancia plana en metros** (`sqrt(dx²+dy²)` desde `0x6474EC`, como el original; el nombre del §50 se mantiene aparte). **Interruptor:** entrada `ESP Boxes + Dist [OFF/ON]` en F8 y comando **`bot_esp <0|1>`**; arranca **OFF**, y todo sigue por la capa GDI (sin tocar D3D9).

**Verificación:** `Release|Win32` con **0 errores** (`build_52_release.log`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`149973168C6B93D2C478715CCCF3164C7FF4C070F84F40A85747E67B9CAFEFEF`**; backup del build §51 (`425A0C3D…`) en `dinput8.dll.bak_20261205_222218`.

**Siguiente tanda:** tercera persona (hooks `0x446585`/`0x4484BA` + `observer.command`), retícula propia, aimbot/lead y alertas HUD.

## 53. Proyección por la base del objeto (ESP/nametags que siguen al bot)

La proyección de §51/S52 leía `0x6474EC` (+0x1C) y `0x402AD4B8/BC`, que en esta build **no** son la cámara: los textos salían en una esquina y se iban al borde. Ahora `WorldToScreen` construye la vista con la **base del propio objeto del jugador local**: posición del unit (+0,6 de ojo), `object.forward` y `object.up` (`right = forward × up`, sistema de Halo: x adelante, y izquierda, z arriba), proyectando `view_x/view_z` y `view_y/view_z` con FOV horizontal 70° y el aspecto de la ventana; se descarta lo que está a `view_z < 0,5` (detrás). Así la caja, el nombre y la distancia quedan anclados a cada bot y lo siguen en tiempo real.

**Verificación:** `Release|Win32` con **0 errores** (`build_53_release.log`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`7773EBCC7364F028E49EC3B96A6CF7D36A3A951D11076BD29BF84EA413CAB669`**; backup del build §52 (`14997316…`) en `dinput8.dll.bak_20261205_222713`.

## 54. Overlay con la cámara de render del motor

§53 usaba la base del objeto del jugador local, que no es la cámara que dibuja el juego: las cajas salían agrupadas en el centro del FOV. Ahora `DrawNametags` lee **`Yelo::Render::RenderGlobals()->camera`** (`blamlib/Halo1/render/render.hpp`, implementado en `Rasterizer.cpp`): `point`, `forward`, `up` y **`vertical_field_of_view`** de la cámara con la que el motor está dibujando el frame (primera persona, tercera persona y vehículos ya aplicados). `WorldToScreen` proyecta con esa base (`right = forward × up`, `view_z = dot(d, forward)`) y el FOV **vertical** del motor con el aspecto de la ventana; se descarta lo que queda a menos de 0,5 u del plano de la cámara. Eso ancla cajas, nombres y distancia a cada bipedo en tiempo real.

**Verificación:** `Release|Win32` con **0 errores** (`build_54_release.log`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`BAC652A5AECF278ECED0EFCEACB5570BD4B754FE65CB8F0823AA50F1A51D372D`**; backup del build §53 (`7773EBCC…`) en `dinput8.dll.bak_20261205_223305`.

## 55. Overlay: la cámara de render con respaldo

En §54 el overlay desapareció: el `vertical_field_of_view` de `RenderGlobals()->camera` no estaba listo cuando el módulo dibuja (el `Update` corre fuera del render). Ahora se valida (FOV en rango y `forward`/`up` unitarios) y, si no sirve, se usa el **respaldo** de §53: el unit del jugador local (ojo y base propia) con FOV vertical 0,96 rad (~70° horizontal). Así el overlay vuelve a dibujarse y, cuando la cámara del motor está disponible, la sigue.

**Verificación:** `Release|Win32` con **0 errores** (`build_55_release.log`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`20E4BD471A260585798143BF740AA6E199D3AE753871CFCD07F40A19D54D51ED`**; backup del build §54 (`BAC652A5…`) en `dinput8.dll.bak_20261205_223806`.

## 56. Overlay funcional: cámara del objeto + ventana layered

Tras varias pruebas con el log (`C:\HALOCE\opence_bots_overlay.log`, una línea por segundo con cámara y una por bot), la combinación que funciona es: **cámara = unit del jugador local** (`object.position` + 0,6) con **`object.forward` / `object.up`** como base de la vista (las `looking_angles` van con retraso y π de desfase, y `RenderGlobals()->camera` viene a cero cuando dibuja el módulo), FOV vertical 0,982, y **dibujo en una ventana layered propia** (`WS_EX_LAYERED|TRANSPARENT|TOPMOST|TOOLWINDOW`, color key rosa) del tamaño del cliente del juego: GDI sobre el DC del juego lo borraba cada `Present` (parpadeo y saltos extremos). El `SetWindowPos` solo se hace cuando cambia el rectángulo.

**Pendiente conocido:** el overlay parpadea un poco y tarda un instante en reaparecer al morir un bipedo (la ventana layered se repinta una vez por frame del `Update`); se puede pulir pasando a `UpdateLayeredWindow` con DIB 32 bits y un doble búfer.

**Verificación:** `Release|Win32` con **0 errores** (`build_62_release.log`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`D5D72EC3AD7CC349F6AD5F9637A249698696B2175D8C329AFFB66E2DCF8C15A3`**; backup del build §61 (`8C846EA8…`) en `dinput8.dll.bak_20261205_231919`.

## 57. Fase 5 (MIMIC_COOP_LUA_GUIDE) — primer tramo

- **Punto 0 ya vigente desde §49:** `Map::PathStepForBot` (caché por bot, recálculo cada 15 ticks o destino >3,5 u) y equipos FFA por slot (cada bot en su propio team, `owner_team` sincronizado) — sin `NONE` vs `NONE` y sin betrayals.
- **Bindings nuevos (`opence_bots_lua.cpp`):** `bots.get_anim_state(handle)` → `{anim, weapon_index}`; `bots.set_anim_state(handle, anim)` (escribe `unit->animation.state`); `bots.get_scenario_info()` → `{type="sp"|"mp", campaign=bool}`.
- **Pendiente de ciclos dedicados:** `bots.hsc_execute` (necesita localizar la API de script viva de CE 1.10), scheduler de coroutines (`bots.wait_ticks`), netcode delta con culling 80 wu en `opence_bots_net.cpp`, y la reescritura de spawns de campaña/co-op en `opence_bots_map.cpp`.

**Verificación:** `Release|Win32` con **0 errores** (`build_72_release.log`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`0F436EC717B0D8C156EA517BC7A28D0C592224F9DFA17E67765D828C6793037F`**; backup del build §56 (`D5D72EC3…`) en `dinput8.dll.bak_20261206_081733`.

## 58. Fase 5 — Scheduler de coroutines Lua

`opence_bots_lua.cpp` gana un scheduler propio (32 coroutines como máximo):
- **`bots.spawn(fn)`** (alias `bots.start_coroutine`): crea un hilo con `lua_newthread`, guarda su referencia (`luaL_ref`) y lo arranca en el acto.
- **`bots.wait_ticks(n)`**: `lua_yield` con el número de ticks; el scheduler lo recibe al reanudar y lo guarda en `wait_ticks`.
- **`Lua::OnTick`**: tras `on_tick` ejecuta `RunCoroutines()`, que salta las que esperan, decrementa el contador y reanuda las que llegan a 0; `LUA_OK` → limpia, cualquier error → se reporta por `OutputDebugString` y se limpia (nunca propaga al motor).
- `ClearCoroutines()` en `Initialize`, `OnMapLoad` (recarga de mapa) y `Dispose`: no queda ningún hilo de un mapa anterior.

Ejemplo en `C:\HALOCE\bots\scripts\example_tactics.lua`: un `demo_loop` con `bots.wait_ticks(300)` (~5 s) que escribe en consola y se engancha al `on_tick` del script existente.

**Verificación:** `Release|Win32` con **0 errores** (`build_73_release.log`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`6F8387E0E878A852163518E28B5EF066D8E2183D197BCB28D9F5682A603A62B6`**; backup del build §57 (`0F436EC7…`) en `dinput8.dll.bak_20261206_082102`.

## 59. Fase 5 — CTF más agresivo, equipos Lua y base del desatasco

- **CTF (`opence_bots_map.cpp`):** en `ChooseGlobalWaypoint`, un bot sin rol propio (roamer) **va primero a la base enemiga** cuando el mapa tiene bases (`NearestLandmark(_landmark_base, …)`), es decir, a la bandera; si no hay bases sigue el orden anterior (arma pesada → spawns). Eso saca a la mayoría de los bots de su base en oleadas, sin cambiar los roles de los defensores (el rol `defender` sigue yendo a su base).
- **Equipos desde Lua (`opence_bots_lua.cpp`):** nuevo **`bots.set_bot_team(bot_index, team)`** que escribe `player.team_index`, `network_player.team_index` y el `owner_team` de la unidad del bot; `team = -1` deja el valor que el módulo reafirma por tick (FFA = slot).
- **Zombie real (`zombie_horde_hunt.lua`):** un bloque nuevo (enganchado al `on_tick` ya existente) lee el equipo del humano y pone **a todos los bots en el contrario** cada tick; al apagarlo con F8 `[OFF]` el script se recarga sin ese bloque y los bots vuelven a su equipo normal en el siguiente `EnsureBotMachines`.
- **Pendiente de ciclo propio:** la **maniobra de desatasco** (detección de <0,8 u en 45 ticks, strafe ±1 durante 20 ticks, `Map::InvalidatePathForBot` ya disponible y waypoint intermedio a `(0,0,z)`) — queda preparada la invalidación de caché, falta el disparador y el strafe en el módulo.

**Verificación:** `Release|Win32` con **0 errores** (`build_74_release.log`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`E361CF2C5DC1CD6993A755847875F943978F2CCB8F3690C6156AEC4C54CF0355`**; backup del build §58 (`6F8387E0…`) en `dinput8.dll.bak_20261206_084017`.

## 60. Desatasco de bots (doors/rampas) en el módulo

`InjectActions` guarda por bot (slot 0..15) su última posición, cuenta los ticks con **avance < 0,8 u** y, al llegar a **45**, ejecuta la maniobra: `Map::InvalidatePathForBot(slot)` (recálculo inmediato del BSP), `g_unstick_strafe_ticks = 20` y dirección de strafe alternante; mientras dura, el control inyectado escribe `throttle_j = ±1` y `throttle_i = 0,6` (nunca si el cerebro está disparando). Traza `bot N stuck: path dropped, strafing ±1`. Es el anti-salto-en-el-sitio en puertas y rampas.

**Pendiente (ciclos propios):** `bots.hsc_execute` (hay que localizar la evaluación HSC viva; `console_process_command 0x4C9DC0` solo ejecuta funciones de script registradas, no expresiones) y la reescritura de spawns de campaña/co-op (`spawnLocationList`), que depende de estructura de `scenario` no expuesta en BlamLib.

**Verificación:** `Release|Win32` con **0 errores** (`build_75_release.log`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`185C3615E5BBB07D04B0078CBC905F8C0EA8B58B9CCDD688256C5E3CE9BE7064`**; backup del build §59 (`E361CF2C…`) en `dinput8.dll.bak_20261206_084524`.

## 61. Scripts que se despiden al apagarse (`on_disable`)

`Lua::SetScriptEnabled(name, false)` ahora, **antes** de marcar el script apagado y de recargar, ejecuta la global **`on_disable()`** del script si existe (con `pcall`; un error se reporta por `OutputDebugString` y no propaga). Así un script puede deshacer lo que cambió en el mundo: `zombie_horde_hunt.lua` define `on_disable()` que recorre los bots y llama **`bots.set_bot_team(i, -1)`**, devolviéndolos a equipos normales al instante (antes, al apagar con `[OFF]`, `on_tick` dejaba de correr y los equipos quedaban envenenados). También avisa `zombie_horde_hunt: OFF - teams restored`.

**Pendiente:** el amontonamiento de bots en un mismo vehículo y el timeout de armas/vehículos; requiere pasar el `bot_index` dentro de `Vehicles::s_bot_input`/`Weapons::s_bot_input` para poder reservar un vehículo por bot y llevar cooldowns por handle (queda para un ciclo dedicado).

**Verificación:** `Release|Win32` con **0 errores** (`build_76_release.log`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`CE1FC88F87F138A4A520351871A6FECC376F4943C24017B0A412DCD57E9D8F98`**; backup del build §60 (`185C3615…`) en `dinput8.dll.bak_20261206_085845`.

## 62. Reserva de vehículo y cooldowns por bot

- **`bot_index` en el contrato:** `Weapons::s_bot_input` y `Vehicles::s_bot_input` llevan `bot_index`, que el módulo rellena con `bot_slot` en las tres llamadas (plan de arma en combate, plan de patrulla y plan de vehículo).
- **Vehículos (`opence_bots_vehicles.cpp`):** reserva exclusiva por `vehicle_handle` (`g_claimed_vehicle[bot]`, `ClaimedByAnotherBot`), el candidato se ignora si otro bot lo tiene; **entrada desplazada** al lateral izquierdo (conductor, `−fwd_j·1,6 / +fwd_i·1,6`) o detrás (artillero, `−fwd·2,0`) en vez del centro del chasis; **timeout 90 ticks** → cooldown de ese handle **300 ticks** para ese bot y liberación de la reserva; al entrar en un vehículo se liberan reserva e intento.
- **Armas (`opence_bots_weapons.cpp`):** intento por handle; si pasan **75 ticks** sin equiparla, ese `weapon_handle` entra en cooldown **300 ticks** para el bot (`g_cooldown_weapon`), de modo que no se queda saltando sobre un arma que no puede coger.
- Ambos estados se limpian en `Reset()` (cambio de mapa).

**Verificación:** `Release|Win32` con **0 errores** (`build_77_release.log`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`DDA2B683B0CBD644E4FF3EA203649555EF1DCEE311EB9E95F0B2E50B864355A1`**; backup del build §61 (`CE1FC88F…`) en `dinput8.dll.bak_20261206_090145`.

## 63. Equipos al apagar zombie y strafe orgánico

- **`bots.set_bot_team(i, -1)`** ya no escribe `-1`: recalcula el equipo balanceado al instante (FFA → slot del player datum; equipos → el equipo con menos jugadores, igual que `BotTeamForSlot`) y escribe `player.team_index`, `network_player.team_index` y `unit->object.owner_team` en el mismo acto. Al cambiar el equipo, `game_team_is_enemy` deja de ver al humano como enemigo y `bot_team` del cerebro reencamina su objetivo en el siguiente `bots_update_actions`.
- **Strafe orgánico (`opence_bots_bridge.cpp`):** cada ráfaga dura **18–60 ticks** por bot (`now + 18 + (now + slot·13) % 43`), **25%** de las fases son de pausa (`strafe = 0`, tiro estable) y el resto alterna lado; la amplitud depende del skill: **easy 0,35 / normal 0,55 / heroic 0,75 / legendary 0,90**. El módulo sigue reduciendo `throttle_i` a 0,85 solo mientras strafea.

**Verificación:** `Release|Win32` con **0 errores** (`build_78_release.log`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`B670BB2CD35F02B2DE7B038B66B1F528A39648E4956E0C8029F1875814671789`**; backup del build §62 (`DDA2B683…`) en `dinput8.dll.bak_20261206_090947`.

## 64. Campaña/Co-op — intento y estado

Se dejaron preparados en `opence_bots_module.cpp` el seguimiento por bot (`campaign_far_ticks`) y la reubicación detrás del humano con `object_set_position` cuando la distancia supera 45 u durante 120 ticks, más el forzado de equipo al del humano; **todo detrás de `IsCampaignMap()`**, que de momento devuelve **`false`**: al incluir `scenario.hpp`/`scenario_definitions.hpp` en este TU se rompía la resolución de `blam::game_time_get`/`game_in_progress` (conflicto de cabeceras), así que la detección de campaña queda **desactivada** y el comportamiento del juego es idéntico a §63.

**Pendiente para un ciclo propio:** detección de campaña sin esas cabeceras (bien por `GameEngine`/`GameState`, bien con una unidad de compilación aparte que sí incluya `scenario_definitions`), superficie caminable de respawn vía `ResolveSurfaceIndex`, y ampliación de la detección de enemigos a `actor`/biped Covenant y Flood en el puente.

**Verificación:** `Release|Win32` con **0 errores** (`build_79_release.log`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`4D92A929853D3C4F0EB26D4197E4A98673C8A8FEBE5C852F25E6B2419D082CC5`**; backup del build §63 (`B670BB2C…`) en `dinput8.dll.bak_20261206_091345`.

## 65. Campaña ACTIVADA por la capa de mapa

`Map::IsCampaign()` (en `opence_bots_map.cpp`, la unidad que sí incluye `scenario_definitions` sin romper `blam::game_time_get`) devuelve `true` cuando `Scenario()->type != _scenario_type_multiplayer` (campaña) o cuando el mapa multi no trae `netgame_flags` y tiene menos de 4 spawns (tipo Firefight). `IsCampaignMap()` del módulo es ahora un simple reenvío a `Map::IsCampaign()`, con lo que **se activa el bloque de campaña ya escrito**: equipo del bot = equipo del humano cada tick y, si un bot queda a **>45 u durante >120 ticks**, se le reubica **5 u detrás** del humano con `object_set_position`.

**Pendiente:** el escaneo de enemigos `actor`/biped Covenant y Flood en `opence_bots_bridge.cpp` (los bots en campaña aún no consideran a la IA del nivel como objetivo) y la validación de la superficie de respawn con `ResolveSurfaceIndex`.

**Verificación:** `Release|Win32` con **0 errores** (`build_80_release.log`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`ED05D49A7758A266C7549DC99CB04CA69CA4F60ED09A644C114E767CF8372C9B`**; backup del build §64 (`4D92A929…`) en `dinput8.dll.bak_20261206_091640`.

## 66. Campaña directa — spawn, armas y combate contra la IA del nivel

Sobre la build estable `ED05D49A…`, sin tocar `opence_bots_net.cpp`, el bloque de campaña de §65 pasa a crear y armar a los bots por su cuenta y a considerar enemigos a los Covenant/Flood del nivel.

**1. Spawn directo (`opence_bots_module.cpp`).** En campaña, si un bot sigue sin unidad cuando le toca (el `player_spawn` multijugador no corre en un escenario de campaña), `SpawnCampaignBotUnit()` la crea con `object_new` de un biped y la enlaza al jugador (`slave_unit_index`, `last_slave_unit_index`, `unit.controlling_player_index`, `object.player_index`, `owner_team`, flag `_unit_controllable_bit`), colocada 3 u detrás del humano. El tag biped se resuelve con fallback seguro: `characters\cyborg\cyborg_mp` → `characters\cyborg\cyborg` → la definición de la unidad del humano (`player 0`). Si las tres son `NONE` no se crea nada y se registra una sola línea; nunca se llama a `object_new` con una definición nula. Reintento cada 120 ticks (`k_campaign_spawn_retry_ticks`).

**2. Armas iniciales.** `GiveWeaponToUnit()` crea el arma con `object_placement_data_new` + `object_new` y la deja como `unit_add_weapon_to_inventory` la dejaría: oculta, desconectada del mapa, con el flag `_item_in_unit_inventory_bit`, `parent_object_index` = unidad y en la primera ranura libre de `weapon_object_indices` (más `current/next_weapon_index` y `unit_ready_desired_weapon`). La definición se clona de la **primera arma del humano**; si no lleva ninguna, `FirstLoadedWeaponDefinition()` toma el primer tag `weap` cargado en el mapa (`tag_iterator_new`/`tag_iterator_next`). `object_new` inicializa los cargadores desde el tag.

**3. Ciclo de vida y combate.** `g_campaign_bot_units[16]` registra la unidad de cada bot y se limpia al morir (unidad nula) y en `ResetBotStateForNewGame`/`InitializeForNewMap`; `g_campaign_spawn_tick[16]` se resetea igual. Se mantienen el equipo del humano y la reubicación a 5 u detrás cuando el bot queda a **>45 u durante >120 ticks** (`object_set_position`), ahora sobre la unidad viva del jugador. El escaneo de enemigos AI está en `opence_bots_bridge.cpp`: `opence_bots_collect_hostiles(team, units, teams, max)` recorre la tabla de objetos, acepta `_object_type_biped` vivos (`_object_damage_flag_destroyed_object` a cero) sin jugador controlador y hostiles según **`game_team_is_enemy`**; `opence_bots_runtime.cpp` los convierte en espejos de jugador sintéticos **después** de los jugadores reales (`maximum_count + n`), con `machine = NONE` y `local_player_index = -1`, de modo que `bots_find_target` los ve como objetivos y `bots_update_actions` los ignora (no escribe acciones para ellos).

**Verificación:** `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_81_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`29017A27D9FC8617EE167C364A342E02F9B50307DC3BA3AF04082821B0DAD3BF`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; backup del build §65 (`ED05D49A…`) en `dinput8.dll.bak_20261206_095207`.

**Qué buscar en runtime (prueba del usuario, campaña con bots):** `OpenCE bots: campaign bot N spawned (unit 0x…, biped …, armed 1)` por cada bot (y `campaign: spawn aborted …` solo si ni el humano tiene unidad); los bots se mueven, disparan y matan Covenant/Flood sin quedarse mirando; si se quedan atrás más de 4 s aparecen 5 u detrás del humano. En el trace: `[CAMPAIGN] spawned bot …` y, al morir o cambiar de mapa, los slots se vacían (`g_campaign_bot_units`). El netcode de §18–§41 no se toca.

## 67. Campaña — desbloqueo del contador (F6 / flecha F8) y spawn en el mismo tick

**Síntoma:** en campaña con `29017A27…` (§66), `F6`/`Shift+F6` y la flecha derecha de `F8` dejaban `Bots active` en **0**: ni el número ni los bots subían.

**Causa raíz (auditoría):** el tope de campaña venía de `MaximumAllowedBots()`, que aplicaba `server->game.maximum_players - 1`. En un escenario de campaña el servidor local tiene `maximum_players = 1`, así que el tope era **0** y `WantedBotCount()` devolvía 0; `ProcessHotkey` y `SetBotCount` clampeaban ahí, y el panel además pintaba `BotCount()` (bots vivos en el registro de roster), que un bot de campaña no usa. `MayTouchNetwork()` también podía bloquear `EnsureBotPlayers()` si el servidor local no estaba `ingame`.

**Cambios (solo `opence_bots_module.cpp`; `opence_bots_net.cpp` intacto):**
1. `MaximumAllowedBots()` devuelve **`k_maximum_bots` (15)** si `IsCampaignMap()`, sin mirar `maximum_players`. `MayTouchNetwork()` devuelve `true` en campaña (juego local, sin roster/handshake que proteger). `FindFreeBotMachine()` empieza en la máquina 1 (no reserva la 1 para clientes) en campaña.
2. `CreateBotPlayer()` en campaña **omite** el chequeo `player_count >= maximum_players`, la reserva de slot de roster, `NetworkGameAddPlayer`, `UpdateServerAddPlayer`, `EnsureBotMachine`, la tabla `machine_to_player_table` y `engine->player_added`; el `player_datum` se crea con `datum_new` normal y `player_list_index = índice del datum`. `EnsureBotMachines()` no toca máquinas/roster ni `UpdateBotRosterVisibility`/`SyncBotsToJoinedMachines` en campaña.
3. El panel `F8` muestra el **número deseado** (`WantedBotCount()`, vía `MenuHost::BotCount`) y `BotCount()` interno cuenta los `player_datum` vivos (`CountBotPlayers`), no slots de roster (que en campaña son -1).
4. Nueva `SpawnMissingCampaignUnits()` llama a `SpawnCampaignBotUnit()` **en el mismo tick** desde `EnsureBotPlayers()` (antes del bucle de creación, tras crear y en las salidas tempranas), con reintento de 120 ticks; escribe en `opence_bots_trace.log` la línea `[CAMPAIGN] spawned bot N (player 0x…, unit 0x…, biped …, weapon …, armed …)`.

**Verificación:** `Release|Win32` con **0 errores** (`build_82_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`765DCBF27F606A8B4FBEFDD63322BC67A2B4DE5856C0023D73E0FD54CD94AF07`**, idéntica a la de `bin\Release\Win32\Halo1_CE\dinput8.dll`; backup del build §66 (`29017A27…`) en `dinput8.dll.bak_20261206_100031`.

**Qué buscar en runtime:** en campaña, `F6` sube 1 (Shift+F6 4, Ctrl+F6 quita 1) y el panel `F8`/`Bots active` refleja el número al instante, con hasta 15 bots; en el trace aparece `[CAMPAIGN] spawned bot …` en el mismo tick y `OpenCE bots: N active … up to 15` en consola. Sin cambios en multijugador (el tope por `maximum_players` y el roster siguen iguales).

## 68. Campaña — el bot no se registraba como bot (spawn nunca llegaba a `object_new`)

**Síntoma:** con `765DCBF2…` (§67) el panel F8 ya subía a 15, pero no había `[CAMPAIGN] spawned bot` en `opence_bots_trace.log` ni aparecía ningún biped.

**Causa raíz (auditoría del flujo):** `CreateBotPlayer()` en campaña creaba el `player_datum` con `datum_new` y después fijaba `player->network_player.player_list_index = new_index.index`, pero **nunca marcaba `g_bot_player_slots[new_index.index]`**. `IsBotPlayer()` comprueba justo ese registro (`slot >= 0 && !g_bot_player_slots[slot]` → false), así que todo bot de campaña se leía como "no es un bot": `CountBotPlayers()` daba 0, `SpawnMissingCampaignUnits()` saltaba a todos (y `EnsureBotPlayers` reintentaba crear bots hasta llenar las máquinas). El spawn directo nunca se alcanzaba.

**Cambios (solo `opence_bots_module.cpp`; `opence_bots_net.cpp` intacto):**
1. En `CreateBotPlayer()`, campaña: además de la máquina, se registra `g_bot_player_slots[new_index.index] = true`; ahora `IsBotPlayer`, `CountBotPlayers` y el pase de spawn ven al bot.
2. Instrumentación en el trace: `[CAMPAIGN] SpawnMissingCampaignUnits entry` (1/s, con tick, bots y posición del humano), `[CAMPAIGN] spawn attempt bot N: biped tag …, pos (x y z), team …` antes de crear, y `[CAMPAIGN] object_new -> 0x…` / `-> 0x00000000 (NONE)` después. Así se ve si el pase corre y qué devuelve el motor.
3. Posición del spawn: anillo de **4 u** alrededor de `player 0` (ángulo por slot), `z + 0.35f`, con `forward/up` del humano, `owner_team = team del humano`, `placement_data.position` escrito antes de `blam::object_new`; arma clonada del humano (fallback a tag `weap` cargado).
4. Cada tick, para cada unidad registrada en `g_campaign_bot_units`, se reafirman `unit.controlling_player_index` y `object.player_index` (vínculo con su `player_datum`, aunque no exista en `network_game_players`) y, si perdió el arma, se le vuelve a dar (`[CAMPAIGN] bot N re-armed …`). `InjectActions` ya recorre los `player_datum` de los bots y los controla con `unit_control`.

**Verificación:** `Release|Win32` con **0 errores** (`build_83_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`344B77C6B4267FF6D10E66999D6DF46CCB9666EADA23369BCF95398168CE8FCD`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; backup del build §67 (`765DCBF2…`) en `dinput8.dll.bak_20261206_100736`.

**Qué buscar en runtime:** al pulsar F6 en campaña, en `opence_bots_trace.log` debe salir `[CAMPAIGN] SpawnMissingCampaignUnits entry … bots 1 …`, `[CAMPAIGN] spawn attempt bot 0: biped tag … pos (…)` y `[CAMPAIGN] object_new -> 0x…` seguido de `[CAMPAIGN] spawned bot 0 …`; el biped aparece a ~4 u del humano y los bots lo siguen y disparan a Covenant/Flood. Si `object_new` sale `(NONE)`, la línea de intento dice el tag y la posición exactos que el motor rechazó.

## 69. Crash `0x000C43B6` al crear un bot en campaña — `LocalPlayer()` nulo en el G-Buffer

**Síntoma:** en c20 con `344B77C6…` (§68), subir `Bots active` a 1 cerraba el juego con `EXCEPTION_ACCESS_VIOLATION` en `dinput8.dll` (base `0x6F4F0000`), `ExceptionAddress 0x6F5B43B6` → **RVA `0x000C43B6`**.

**Localización exacta:** `dumpbin /disasm:nobytes` sobre `bin\Release\Win32\Halo1_CE\dinput8.dll` numera las direcciones desde `0x10000000`, así que RVA `0xC43B6` = `0x100C43B6`:
`100C43B6: movsx eax, word ptr [eax+34h]` — justo después de `call ?LocalPlayer@Players@Yelo@@…`, dentro de **`?DrawIndexedPrimitive_ObjectImpl@c_gbuffer_system@DX9@Yelo@@…`** (`Rasterizer/GBuffer.cpp`, `GBuffer.cpp:972`). El código hacía `Players::LocalPlayer()->slave_unit_index` sin comprobar el retorno: en el frame en que se dibuja la unidad del bot (campaña, transición/primera aparición) `LocalPlayer()` puede devolver `nullptr` y el `movsx`/`object_get` accedía a `0x34`.

**Corrección (`Rasterizer/GBuffer.cpp`, no es código de §68):** se valida `player != nullptr` y `player_object != nullptr` antes de leer `player->slave_unit_index` y llamar a `game_team_is_enemy`; si falta el jugador local, la unidad conserva su color de equipo base y solo se mantiene el bit de salud (`g_object->damage.health <= 0`). No se toca el spawn, `InjectActions` ni `opence_bots_net.cpp`.

**Verificación:** `Release|Win32` con **0 errores** (`build_84_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`10953BBAEFEEE7D6862217E4ACDD9D0C4C18858C3F39B89B3217438FC8DE5725`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; backup del build §68 (`344B77C6…`) en `dinput8.dll.bak_20261206_101401`.

**Qué buscar en runtime:** subir `Bots active` a 1 en c20 ya no debe crashear; siguen apareciendo `[CAMPAIGN] spawned bot …` y los bots combaten. Si el G-Buffer vuelve a encontrar un estado sin jugador local, dibuja la unidad sin el bit de enemigo en vez de caer.

## 70. Campaña — bots como unidades puras (sin `player_datum`), spawn detrás y borrado real

**Síntomas (c20, `10953BBA…`):** los Spartans aparecían encima del humano (incrustados/bloqueando), secuestraban el control de `player 0` y al bajar `Bots active` a 0 no se borraban ni se recuperaba la movilidad.

**Causa:** §66–§68 creaban un `player_datum` por bot también en campaña y repartían el control desde la tabla de jugadores; `player 0` y los bots compartían el mismo mecanismo de `InjectActions`/`unit_control`, y el borrado dependía de `RemoveOneBot` (que solo mira datums de jugador).

**Cambios (`opence_bots_module.cpp`; `opence_bots_net.cpp` intacto):**
1. **Campaña separada de `players`:** `EnsureBotPlayers()` sale a `EnsureCampaignBots()` antes de cualquier `MayAct`/`CreateBotPlayer`; **no se crea ningún `player_datum`** en campaña y `EnsureBotMachines()` retorna de inmediato (`player 0` queda 100 % exclusivo del humano). El cerebro (`bots_update_actions`) no corre en campaña (`ComputeActionsOncePerTick` retorna tras `Map::Tick`/Lua).
2. **Control directo por unidad:** `InjectActions()` en campaña llama a `CampaignControlTick()`, que recorre `g_campaign_bot_units[16]`, fuerza `controlling_player_index = NONE`, **excluye explícitamente la unidad del humano** (si coincide, se descarta el slot), busca el AI hostil más cercano con `opence_bots_collect_hostiles` y envía `s_unit_control_data` con `DeliverControl` → `blam::unit_control(unit_handle, &control)` (mira/dispara a <35 u, melee a <2.5 u, avanza a >8 u; sin enemigo se reagrupa 4 u detrás del humano y mira hacia donde él mira).
3. **Spawn detrás en abanico:** `SpawnCampaignBotUnit()` usa el vector de mira horizontal del humano (`fwd_x, fwd_y`): fila `slot/5`, columna `slot%5`; profundidad **3.5 / 4.75 / 6.0 u detrás** y separación lateral de **1.5 u** (`column-2`), `z + 0.35f`; sin `player_index`, `owner_team` del humano y arma clonada con `GiveWeaponToUnit`.
4. **Borrado limpio:** `EnsureCampaignBots()` borra los slots sobrantes en cuanto `WantedBotCount()` baja (`DeleteCampaignBotUnit`: primero cada arma con `object_delete`, luego el biped) y `RemoveOneBot()` tiene una rama de campaña que hace lo mismo con el slot más alto (Ctrl+F6 / `bot_remove`). `BotCount()` en campaña cuenta `g_campaign_bot_units` vivos.

**Verificación:** `Release|Win32` con **0 errores** (`build_85_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`F5D2E3F4028586515FA04B6E0BCB8A600D320DFC069884EF726E8E6FB360224D`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; backup del build §69 (`10953BBA…`) en `dinput8.dll.bak_20261206_102156`.

**Qué buscar en runtime:** al subir a 1–15 los Spartans aparecen detrás en abanico (no dentro del jugador), el humano conserva su movimiento y arma; al bajar a 0 desaparecen todos al instante y se recupera la movilidad. Trace: `[CAMPAIGN] spawn attempt … pos (…)`, `[CAMPAIGN] spawned bot …`, `[CAMPAIGN] deleting bot …`, y `[CAMPAIGN] EnsureCampaignBots: bots N want M`.

## 71. Campaña — borrado atómico, control siempre activo y spawn sin muros

**Síntomas (`F5D2E3F4…`):** al bajar `Bots active` de 3 a 2, crash `EXCEPTION_ACCESS_VIOLATION` en `haloce.exe` `0x4C5D75`; los Spartans se quedaban quietos; y algunos aparecían al otro lado de una pared.

**Correcciones:**
1. **Borrado atómico:** `DeleteCampaignBotUnit()` ya no recorre `weapon_object_indices` borrando armas por separado (el biped quedaba con handles huérfanos y el motor caía en su código de objetos, `0x4C5D75`). Ahora comprueba que el biped sigue vivo con `object_try_and_get_and_verify_type<s_unit_datum>` y hace **solo** `blam::object_delete(biped)`: el motor destruye el biped y sus hijos (armas) de forma atómica.
2. **Control siempre activo:** `CampaignControlTick()` se llama desde `InjectActions()` **y** directamente desde `Update()` en cuanto `IsCampaignMap()` (antes de la salida por `MayAct()`), con dedupe por tick de juego. `EnsureCampaignBots()` también corre ahí, incluso con `WantedBotCount()==0`, para borrar sobrantes. Los bots siguen el punto detrás del humano y disparan/golpean al AI hostil más cercano (`opence_bots_collect_hostiles` + `game_team_is_enemy`), con el humano excluido siempre.
3. **Spawn sin muros:** profundidades **2.0 / 2.6 / 3.2 u** detrás y 1.2 u laterales (`slot%5-2`); cada punto se valida con `opence_bots_segment_clear` (nuevo en `opence_bots_bridge.cpp`: `collision_test_vector` desde el ojo del humano, ignorándolo, y rechaza si choca antes del destino). Se prueban tres orientaciones; si ninguna es alcanzable, se usa `human_pos + (0, 0, 0.2f)` (traza `[CAMPAIGN] bot N: no clear point behind …`).

**Verificación:** `Release|Win32` con **0 errores** (`build_86_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`9F00EC29FBD8CC1D5F0CB2E54F6733180C2023B08B9E892C5227D49D98EA739A`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; backup del build §70 (`F5D2E3F4…`) en `dinput8.dll.bak_20261206_102736`.

**Qué buscar en runtime:** bajar de 3 a 2 sin crash (traza `[CAMPAIGN] deleting bot …`); los Spartans caminan detrás del humano y disparan a Covenant/Flood; el spawn no atraviesa paredes (o cae en la posición del humano como último recurso). Trace de control: `[CAMPAIGN] EnsureCampaignBots: bots N want M`.

## 72. Campaña con `player_datum` secundarios (slots 1..15) y pipeline completo de `bots.c`

**Síntoma:** con `9F00EC29…` (§71) los 5 Spartans ya aparecían armados y el humano conservaba el control, pero se quedaban quietos: al ser unidades con `controlling_player_index = NONE` no entraban en el bucle de `player_control` de singleplayer y `bots.c` no tenía `player_datum` que mover.

**Solución (patrón de `coop-evolved`/`MIMIC_COOP_LUA_GUIDE.md`):** cada bot de campaña vuelve a tener su propio `player_datum` en **slots 1..15** (`local_player_index == NONE`, `team_index` del humano), vinculado a su biped; `slot 0` sigue siendo exclusivamente el humano.

1. **Creación:** `CreateBotPlayer()` en campaña crea el datum con `datum_new_at_index` en el **slot = machine_index (1..15)**, rechaza máquina 0 y cualquier índice 0; no toca roster, `machine_to_player_table` ni `engine->player_added`. `SpawnCampaignBotUnit()` pasa a `placement.player_index`, y enlaza `player.slave_unit_index = biped`, `biped->unit.controlling_player_index = player_handle`, `biped->object.player_index = player_handle`, `owner_team` del humano y arma clonada con dueño.
2. **Pipeline completo:** se eliminó el corte de `ComputeActionsOncePerTick()` en campaña y la rama especial de `InjectActions`; `bots_update_actions()` corre ahora sobre los datums 1..15 (máquinas 1..15) y sus acciones `s_player_action` se aplican con `unit_control` como en multijugador. El humano (slot 0, `local_player_index == 0`) queda **excluido** por `IsBotPlayer` y por el envenenamiento de acciones; los Covenant/Flood entran como espejos sintéticos desde `opence_bots_collect_hostiles`.
3. **Borrado:** `DeleteCampaignBotPlayer()` elimina **primero el biped con `blam::object_delete(biped)`** (atómico, sin borrar armas sueltas: `0x4C5D75`) y **después** libera su `player_datum` (`datum_delete` en el slot 1..15), las máscaras `g_bot_machine_slots`/`g_bot_player_slots` y el slot de `g_campaign_bot_units`. Lo usan `EnsureCampaignBots()` (al bajar `WantedBotCount()`) y `RemoveOneBot()` (Ctrl+F6 / `bot_remove`).

**Verificación:** `Release|Win32` con **0 errores** (`build_87_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`92AC6B1F3221EE70A170252BB1E424EB7ADC1A199478B3145EEECAE0EBB647A2`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; backup del build §71 (`9F00EC29…`) en `dinput8.dll.bak_20261206_103653`.

**Qué buscar en runtime:** `[CAMPAIGN] spawned bot N (player 1..15, unit 0x…)`; los Spartans caminan, siguen al humano, disparan y matan Covenant/Flood (el cerebro ya recibe sus `s_player_action`); bajar `Bots active` borra `[CAMPAIGN] deleting bot player N …` sin crash y `player 0` conserva siempre el control.

## 73. Campaña — `players.max_datum` elevado a 16 y spawn de doble seguridad

**Síntoma:** con `92AC6B1F…` (§72), subir `Bots active` a 15 no creaba ningún biped. En singleplayer la tabla global `players` se crea con `max_datum == 1` (o 2), así que `datum_new_at_index` para los slots 1..15 devolvía `NONE`, `CreateBotPlayer()` fallaba y `EnsureCampaignBots()` no llegaba a spawnear.

**Correcciones (`opence_bots_module.cpp`):**
1. **Ampliar la tabla:** `EnsureCampaignBots()` comprueba al entrar que `players.Header.max_datum >= k_multiplayer_maximum_players_upgrade` (16, el tamaño del buffer de co-op); si no, lo eleva a 16 y lo registra (`[CAMPAIGN] players.max_datum raised X -> 16 for the bots`). Con eso `datum_new_at_index` en los slots 1..15 funciona.
2. **Doble seguridad:** aunque `CreateBotPlayer()` falle, el bucle de creación **siempre** llama a `SpawnCampaignBotUnit()`; el biped queda como unidad sin `player_datum` (`controlling_player_index = NONE`) y `InjectActions()` llama al final (solo en campaña) a `CampaignControlTick()`, que ahora **solo** controla unidades sin jugador (las que sí lo tienen las mueve `bots.c`). Si el datum existe, se vinculan `player.slave_unit_index` y `biped->unit.controlling_player_index/object.player_index`.
3. **Traza explícita por creación:** `[CAMPAIGN] create_player -> N | spawn_unit -> 0x…` (y `create_player -> NONE | spawning a unit without player` en el fallback), junto a `spawn attempt bot N … pos (…)`, `object_new -> 0x…` y `spawned bot N …`.

**Verificación:** `Release|Win32` con **0 errores** (`build_88_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`8460DC6F5BB6E6B1765D931AB0D0C6E3B62DB3367EADD1A5982A270413995D53`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; backup del build §72 (`92AC6B1F…`) en `dinput8.dll.bak_20261206_104350`.

**Qué buscar en runtime:** al subir a 15, el trace muestra `players.max_datum raised 1 -> 16` y 15 líneas `create_player -> 1..15 | spawn_unit -> 0x…` con sus bipeds; los bots caminan/siguen/disparan. Si un datum fallara, `create_player -> NONE | spawn_unit -> 0x…` deja el biped igualmente y `CampaignControlTick` lo mantiene activo.

## 74. Campaña — log incondicional y corte real (`Update` salía por `MayAct` antes de `EnsureBotPlayers`)

**Síntoma:** con `8460DC6F…` (§73) subir a 15 en F8 no creaba ningún biped, sin crash. En §71 sí aparecían porque el `Update()` ejecutaba `EnsureCampaignBots()` **antes** de la guarda `if(!MayAct())`.

**Causa:** en singleplayer `MayAct()` es falso (la partida no es `GameState::IsLocal()` ni `GameState::IsServer()`), así que `Update()` y `ComputeActionsOncePerTick()` retornaban antes de `EnsureBotPlayers()`: la rama de campaña nunca corría. §72 eliminó el bloque explícito de `Update` que lo evitaba.

**Correcciones (`opence_bots_module.cpp`):**
1. **Corte corregido:** `Update()` y `ComputeActionsOncePerTick()` usan `if(!MayAct() && !IsCampaignMap())`; en campaña siempre siguen a `EnsureBotPlayers()` → `EnsureCampaignBots()` (sin guardas de red, roster ni `MayTouchNetwork`), y luego `bots.c` + `InjectActions`.
2. **Log dedicado incondicional `C:\HALOCE\opence_bots_campaign.log`** (abierto en modo append, `fflush` por línea, **independiente** de `bot_trace` y del setting `Trace`; se cierra en `Dispose`):
   - `EnsureCampaignBots entry` (1/s): `IsCampaignMap`, `WantedBotCount`, `BotCount`, `players.max_datum`, `in_progress`, `MayAct`/`MayActReason`.
   - `WantedBotCount changed -> N` (inmediato en cada cambio, sin rate-limit).
   - `EnsureBotPlayers -> EnsureCampaignBots` y salidas tempranas (`in_progress 0`, `no human unit`).
   - Por creación: `CreateBotPlayer(bot_index, machine) …`, `create_player -> N | NONE`, `spawn attempt bot N: biped_tag … pos (…)`, `object_new(biped_tag) -> 0x… / (NONE)`, `spawned bot N player N unit 0x… armed N`.
   - `Update pipeline` (1/s) con wanted/bots/max_datum/in_progress/MayAct.
3. Se mantiene la doble seguridad de §73: si `CreateBotPlayer()` falla, el biped se crea igual y `CampaignControlTick()` (llamado al final de `InjectActions` en campaña) lo mantiene activo.

**Verificación:** `Release|Win32` con **0 errores** (`build_89_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`348057F6EDDC63312CC479CD4496F7E38CF6D01BF220C0276DE1FA3407278060`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; backup del build §73 (`8460DC6F…`) en `dinput8.dll.bak_20261206_104935`. `opence_bots_campaign.log` anterior eliminado.

**Qué buscar:** tras subir a 15, `opence_bots_campaign.log` debe mostrar `WantedBotCount changed -> 15`, `create_player -> 1..15`, `object_new(biped_tag …) -> 0x…` y `spawned bot …`; si algo falla, la línea exacta (sin datum, sin punto libre, `object_new (NONE)`, máquina agotada) queda en ese archivo aunque `Trace` esté apagado.

## 75. Campaña 100% aislada de Multijugador y control directo del `s_unit_datum`

**Síntoma:** `opence_bots_campaign.log` de `348057F6…` (§74) confirma `create_player -> -1` y `no free machine`: en singleplayer `players` no admite datums 1..15, y el flujo de multijugador (`CreateBotPlayer`/`FindFreeBotMachine`/`EnsureBotMachines`) estorbaba.

**Cambios (`opence_bots_module.cpp`; `opence_bots_net.cpp` intacto):**
1. **Aislamiento total:** con `IsCampaignMap()` no se llama **nunca** a `CreateBotPlayer`, `FindFreeBotMachine` ni `EnsureBotMachines`. `EnsureBotPlayers()` entra directo a `EnsureCampaignBots()` y el ciclo vive solo en `g_campaign_bot_units[16]` (patrón de §71): cuenta/valida unidades, borra el sobrante con `blam::object_delete(biped)` atómico y crea las que faltan con `SpawnCampaignBotUnit(slot, -1, dummy, …)` (sin `player_datum`, `controlling_player_index = NONE`). `RemoveOneBot()` en campaña borra también la unidad más alta del registro.
2. **Despertar el biped:** `CampaignControlTick()` (llamado en cada tick desde `InjectActions`, con `Update`/`ComputeActions` ya sin la guarda `MayAct` en campaña) escribe, además de `DeliverControl` → `blam::unit_control`, los campos que el motor actualiza al aplicar un `s_player_action`:
   - `unit->unit.throttle` (i/j/k), `desired_facing_vector`, `desired_aiming_vector`, `aiming_vector`, `looking_vector` (normalizados; si quedan a cero se usa `(1,0,0)`), `primary_trigger`, `control_flags` y `aiming_speed = 1`.
   - Fuerza `_unit_controllable_bit`, limpia `_unit_suspended_bit` y `_object_at_reset_bit` para que el biped no arranque dormido.
   - Puntería/persecución contra el AI hostil de `opence_bots_collect_hostiles` (`game_team_is_enemy`) dentro de 35 u (melee < 2.5 u, avance > 8 u); sin enemigo se reagrupa 3.5–4 u detrás de `player 0` y mira hacia donde mira el humano.
3. El log dedicado `C:\HALOCE\opence_bots_campaign.log` sigue registrando entrada, cambios de `WantedBotCount`, intento/resultado de `object_new` y `spawned bot …`.

**Verificación:** `Release|Win32` con **0 errores** (`build_90_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`8FE22DE6FA7EC65E48D420C27E29AFBB29B44F6E02E4CFFC8778CEC680C23FEB`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; backup del build §74 (`348057F6…`) en `dinput8.dll.bak_20261206_105455`. Log de campaña anterior eliminado.

**Qué buscar:** subir a 15 crea los 15 bipeds (`[CAMPAIGN] spawned bot …`), caminan/siguen al humano en formación y disparan/golpean al Covenant/Flood; al bajar a 0 se borran inmediatamente (`[CAMPAIGN] deleting bot …`) y `player 0` nunca pierde el control.

## 76. Menú F8 con dos contadores y control de campaña antes de `units_update`

**Cambios (`opence_bots_menu.hpp/.cpp` + `opence_bots_module.cpp`; `opence_bots_net.cpp` intacto):**
1. **Dos filas en F8:** la entrada 0 pasa a ser **`Multiplayer Bots: N`** (`N/A (Campaign)` en campaña) y la 1 **`Campaign Bots: N`** (`N/A (Multiplayer)` fuera de campaña). `←/→` suma/resta 0..15 solo en la fila del modo activo; ambas editan `WantedBotCount()` a través de `MenuHost::SetBotCount()`. `MenuHost::IsCampaign()` (nuevo) decide qué fila es editable. Las entradas siguientes (Skill, Team, Reload, Nametags, ESP y scripts) se desplazan a los índices 2..6.
2. **Control antes de la física:** `CampaignControlTick()` se ejecuta al **inicio de `UpdateForServer`** (el hook de `players_update_before_game`, que el motor llama antes de `units_update`) y otra vez al final de `InjectActions`; el dedupe por tick se eliminó para que el hook del servidor aplique siempre el control que usa ese tick (la escritura posterior desde `Update` solo confirma el mismo estado).
3. **Control fiel a `s_player_action`:** además de `UnitControl` (`0x566EB0`, EAX=handle, EDX=`s_unit_control_data`, arg `-1`), se escriben los campos directos del `s_unit_datum`: `throttle`, `desired_facing_vector`, `desired_aiming_vector`, `aiming_vector`, `looking_vector`, `primary_trigger`, `control_flags`, `aiming_speed=1`. El `s_unit_control_data` usa `animation_state = NONE (0xFF)`, `aiming_speed = 1`, `weapon_index = 0`, `grenade_index = 0`, `zoom_index = -1`, bit `_unit_control_exact_facing_bit` y vectores unitarios (fallback `(1,0,0)`). Se fuerza `_unit_controllable_bit` y se limpian `_unit_suspended_bit` y `_object_at_reset_bit`.

**Verificación:** `Release|Win32` con **0 errores** (`build_91_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`5FC3195C815ED06F018E6D1F638317EF4704CE7FA244A4B3759C1045A53D45BB`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; backup del build §75 (`8FE22DE6…`) en `dinput8.dll.bak_20261206_110231`. `opence_bots_campaign.log` anterior eliminado.

**Qué buscar:** en F8, `Multiplayer Bots` no editable en campaña y `Campaign Bots` de 0 a 15 con `←/→`; los Spartans avanzan hacia Covenant/Flood, disparan/golpean y, sin enemigos, se reagrupan detrás de `player 0`. La traza sigue en `opence_bots_campaign.log` (`spawned bot`, `deleting bot`, `EnsureCampaignBots entry`).

## 77. Crash `0x5CDD04` al subir Campaign Bots a 1 — índices de arma/granada en `unit_control`

**Crash real (`crashrpt.xml`, `c20`):** `ExceptionAddress 0x5CDD04`, `haloce.exe` 1.10.0.621. Desensamblado con `dumpbin /disasm:nobytes`:
- `0x5CDD04: movzx eax,byte ptr [esi]` pertenece a la comparación de cadenas **case-insensitive de la CRT** (`_stricmp`: llama a `0x5CF77F`/`0x5C92BF`, tabla de locale); `esi` es un puntero ya corrompido. No es la instrucción que escribe el control, sino la primera lectura de un estado ya dañado.
- `0x566EB0` (`unit_control`): confirmado **EAX = handle de la unidad, EDX = `s_unit_control_data`, un argumento de pila (`-1`)**. Copia el bloque de 0x40 bytes a `unit+0x478` solo si `game_connection == 2`; después aplica siempre `throttle` (`unit+0x278`), `primary_trigger` (`+0x284`), `aiming_speed` (`+0x288`) y compara **word `[edx+4]` (weapon_index) y `[edx+6]` (grenade_index) con `0xFFFF`**: solo escribe `unit+0x2F4` (next weapon) / `unit+0x31D` (next grenade) cuando **no** son `-1`. Pasar `0` forzaba un arma/granada inexistente y el motor seguía un índice vacío, corrompiendo el estado que más tarde reventaba en `_stricmp`.

**Corrección (`opence_bots_module.cpp`):** `CampaignControlTick()` vuelve a los valores seguros que `unit_control` espera en local: `animation_state = 3` (`in_combat`), `aiming_speed = 1`, **`weapon_index = -1`, `grenade_index = -1`**, `zoom_index = -1` (los `-1` hacen que `unit_control` salte las escrituras de arma/granada), con `_unit_control_exact_facing_bit`, vectores normalizados y los campos directos del `s_unit_datum` (`throttle`, `desired_facing/aiming_vector`, `aiming_vector`, `looking_vector`, `primary_trigger`, `control_flags`, `aiming_speed=1`). Se mantiene la llamada al inicio de `UpdateForServer` (antes de `units_update`) y al final de `InjectActions`.

**Verificación:** `Release|Win32` con **0 errores** (`build_92_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`D1CD4C4A6E2A77F7CE6DAC172E843693C1559E2D0C2477725AD1317FDA511FCF`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; backup del build §76 (`5FC3195C…`) en `dinput8.dll.bak_20261206_110955`. `opence_bots_campaign.log` anterior eliminado.

**Qué buscar:** subir `Campaign Bots` a 1..15 sin crash, con los bipeds avanzando/disparando; si algo falla, el log de campaña sigue dando el paso exacto (`spawned bot`, `deleting bot`, `EnsureCampaignBots entry`).

## 78. Campaña — bit `actively_controlled` y traza de `CampaignControlTick`

**Síntoma:** con `D1CD4C4A…` (§77) los 15 Spartans spawnean y se suman/restan sin crash, pero siguen quietos en `c20`.

**Análisis (`0x566EB0` y el update del biped):** `unit_control` copia el bloque de 0x40 bytes a `unit+0x478` **solo si `game_connection == 2`**; en singleplayer (`0`) solo aplica `throttle`, `primary_trigger`, `aiming_speed` y (si no son `-1`) arma/granada. El `biped_update` del motor ignora el `control_data` de un biped que no tiene `player_datum` ni `actor_index` salvo que esté marcado **actively controlled** (bit 0 de `unit->flags`, `_unit_actively_controlled_bit` en OpenCE). §75–§77 solo ponían `_unit_controllable_bit` (bit 6), que no basta.

**Cambios (`opence_bots_module.cpp`; `opence_bots_net.cpp` intacto):**
1. **Bit de control:** al spawnear y en cada `CampaignControlTick()` se llama a `Yelo::blam::unit_set_actively_controlled(unit_handle, true)` (además de poner el bit 0 directamente y mantener `_unit_controllable_bit`, limpiar `_unit_suspended_bit` y `_object_at_reset_bit`).
2. **Traza 1/s en `opence_bots_campaign.log`:** `[CAMPAIGN] CampaignControlTick: N units | sample thr before -> after | flags 0x… | ai 0/1 player 0/1 | tick …`, con el `throttle` antes/después de escribir y los índices `actor_index`/`controlling_player_index`, para ver si el hook corre y si el motor pisa el throttle.
3. El control sigue aplicándose al inicio de `UpdateForServer` (hook `players_update_before_game`, antes de `units_update`) y al final de `InjectActions`, con `animation_state = 3`, `aiming_speed = 1`, `weapon_index/grenade_index/zoom_index = -1`, `exact_facing`, y los campos directos del `s_unit_datum` (`throttle`, `desired_facing/aiming_vector`, `aiming_vector`, `looking_vector`, `primary_trigger`, `control_flags`).

**Verificación:** `Release|Win32` con **0 errores** (`build_93_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`477E9B233922C5DD9219646E60A315EEB9CF1A890CF3B2EB54C824515671AA56`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; backup del build §77 (`D1CD4C4A…`) en `dinput8.dll.bak_20261206_112018`. `opence_bots_campaign.log` anterior eliminado.

**Qué buscar:** con 1..15 bots, `CampaignControlTick` debe registrar `N units` con `thr 0.00 -> 1.00` (o el valor de reagrupación) y `flags` con el bit 0 puesto; si el motor lo pisa, el `after` de la muestra siguiente vuelve a 0 (entonces el siguiente paso es enganchar antes de `biped_update`). Los Spartans deben caminar hacia Covenant/Flood, disparar/golpear y reagruparse detrás de `player 0`.

## 79. Campaña — línea de visión real, pathfinding BSP y desatasco (pulido de §78)

**Síntoma:** con `D1CD4C4A…` (§77) los Spartans corren y disparan, pero lo hacen a enemigos detrás de paredes (hiriéndose entre ellos) y embisten muros de frente.

**Cambios (`opence_bots_module.cpp`, `CampaignControlTick()`; `opence_bots_net.cpp` intacto):**
1. **Fuego solo con LOS:** antes de poner `_unit_control_primary_trigger_bit`/`primary_trigger` se llama a `opence_bots_segment_clear(ojo_del_bot, ojo_del_enemigo, unit_index.index)`. El test de colisión usa la unidad propia como ignorada y acepta el impacto sobre el objetivo solo si llega (≥ longitud−0.5), así que **un muro o un Spartan aliado en la línea corta el disparo**. Sin LOS no se dispara: el bot avanza por el camino y apunta hacia el primer waypoint (no a través de la pared). El melee (< 2.5 u) también exige LOS.
2. **Navegación por BSP:** el destino (`enemigo` o `4.0 u` detrás de `player 0`) se pasa a `Map::PathStepForBot(slot, from, to, &step)`; el throttle y el facing usan el **primer waypoint del pathfinder** (A* sobre el `collision_bsp` vivo), no la línea recta. Si no hay camino, se conserva la recta como último recurso.
3. **Desatasco de campaña:** por slot se guarda la última posición; si el avance es `< 0.8 u` durante **45 ticks** se llama a `Map::InvalidatePathForBot(slot)`, se hace *strafe* lateral `±1.0` durante **25 ticks** y se pulsa `_unit_control_jump_bit` en el primer tick, con línea `[CAMPAIGN] bot N stuck: path dropped…` en `opence_bots_campaign.log`.

**Verificación:** `Release|Win32` con **0 errores** (`build_94_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`E2D83985CA62D9B996465760865CF710687DF05ED2577BE201F5E808D0DAE903`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; backup del build §78 (`477E9B23…`) en `dinput8.dll.bak_20261206_112712`. `opence_bots_campaign.log` anterior eliminado.

**Qué buscar:** los Spartans dejan de disparar a través de muros y entre ellos, rodean columnas/puertas siguiendo el waypoint BSP, y cuando se atascan aparece el strafe + salto. En el log de campaña siguen `CampaignControlTick: N units …` y los `stuck:` puntuales.

## 80. Campaña — LOS real (BSP+objetos), evasión de `source\ai\` y correa de 22 u

Técnicas portadas de `halo-content-evolved-main\source\ai\` (`path_obstacle_avoidance.c` — test de píldora 2D y puntos de giro; `path_obstacles.c`, `path_structure_bsp.c`, `path_smoothing.c`; `actor_moving.c`/`action_fight.c` — fuego sólo con LOS y acercamiento por waypoints).

**Cambios (`opence_bots_bridge.cpp` + `opence_bots_module.cpp`; `opence_bots_net.cpp` intacto):**
1. **LOS BSP+objetos:** `opence_bots_segment_clear` usa ahora las flags de línea de visión de OpenCE `0x000000C2AD` (`_collision_test_for_line_of_sight_flags`: structure + media + objects, con tipos biped/vehicle/scenery/machine). Un muro **o un Spartan aliado** en la línea devuelve bloqueado; `CampaignControlTick()` deja `primary_trigger = 0.0f` (y sin bit `primary_trigger`) cuando no hay LOS, y apunta al waypoint en vez de a través de la pared.
2. **Evasión dinámica (sin saltos):**
   - El look-ahead de 2 u al waypoint se prueba con la misma píldora; si está bloqueado, se prueban dos tangentes (±1.5 u perpendiculares) y se elige la libre (equivalente al *turn point* de `path_obstacle_avoidance.c`).
   - El desatasco (>45 ticks a <0.8 u) mantiene `Map::InvalidatePathForBot` + strafe lateral ±1.0 durante 25 ticks, **sin `_unit_control_jump_bit`** (eliminados los "saltos conejo").
   - La navegación sigue usando `Map::PathStepForBot(slot, from, to, &step)` (A*/suavizado sobre el `collision_bsp` vivo de `opence_bots_pathfinder.cpp`).
3. **Correa de escuadrón:** el enemigo sólo se elige si está a **≤ 22.0 u de `player 0`** y **≤ 25.0 u del bot**; fuera de la correa se ignora y el bot se reagrupa 4 u detrás del humano, evitando que el escuadrón se disperse dos salas por delante.

**Verificación:** `Release|Win32` con **0 errores** (`build_95_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`47342451ED8DF5E03E452450C7C1A0BDBAACA73DD99E944469C2B6CC5BB12706`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; backup del build §79 (`E2D83985…`) en `dinput8.dll.bak_20261206_114021`. `opence_bots_campaign.log` anterior eliminado.

**Qué buscar en c20/b30:** ya no hay disparos a través de muros ni fuego amigo por línea bloqueada; los bots rodean columnas/esquinas/puertas por waypoints y tangentes, no saltan, y permanecen dentro de 22 u del humano salvo reagrupación.

## 81. Campaña — LOS con `delta`, fuego amigo del humano, centro de masa y respawn de 90 ticks

**Cambios (`opence_bots_bridge.cpp` + `opence_bots_module.cpp`; `opence_bots_net.cpp` intacto):**
1. **`opence_bots_segment_clear` con la firma real de CE:** `blam::collision_test_vector(flags, &from, &delta, ...)` recibe como 3.er argumento el **desplazamiento `delta = to - from`** y devuelve `true` cuando **hay** colisión; por tanto `clear = !collision_test_vector(...)`. Ya no se normaliza el vector ni se compara `t` con la longitud. Se añadió un cuarto parámetro `accept_object_index`: un impacto sobre el objetivo (`collision.object_index == enemy`) cuenta como alcanzado, pero **estructura o aliado** en la línea ⇒ bloqueado; en ese caso `CampaignControlTick()` deja `primary_trigger = 0.0f` y sin el bit de disparo.
2. **Fuego amigo del humano:** antes de disparar se calcula la distancia punto-segmento desde `player 0` (`position + 0.6`) al segmento `bot_eye → enemy_center`; si es `< 1.15 u`, se corta el disparo (`primary_trigger = 0.0f`).
3. **Centro de masa real:** la puntería usa `target->object.center` (el centro de la esfera envolvente) y, si viene a cero, `position.z + radius * 0.40f`, tanto para la prueba de LOS como para `aiming/looking`. Así se acierta a Infection Forms y enemigos bajos sin apuntar por encima.
4. **Respawn automático:** `EnsureCampaignBots()` valida cada `g_campaign_bot_units[slot]` con `object_try_and_get_and_verify_type<s_unit_datum>`, exige `damage.health > 0.0f` y el bit `_object_damage_flag_destroyed_object` a cero. Un handle inválido (checkpoint restaurado) o un bot muerto libera el slot y fija `g_campaign_respawn_tick[slot] = now + 90` (~3 s); el bucle de creación salta los slots en espera y respawnea detrás del humano hasta `WantedBotCount()`. Traza `[CAMPAIGN] bot N dead or invalid …: respawn in 90 ticks`.

**Verificación:** `Release|Win32` con **0 errores** (`build_96_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`820D1FA51298B71526E441E7EF2D669CC967F28BB1D6AC3C42960604C9B66064`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; backup del build §80 (`47342451…`) en `dinput8.dll.bak_20261206_115321`. `opence_bots_campaign.log` anterior eliminado.

**Qué buscar:** ya no hay disparos a través de muros/sectores cerrados ni al humano; los bots apuntan al centro real (Flood pequeños incluidos) y, al morir o tras cargar checkpoint, reaparecen ~3 s después detrás del humano.

## 82. Campaña — sin fuego a cadáveres + proyecto standalone universal (F0–F5)

**1. Fix de disparo a cadáveres (§82, OpenSauce):** `opence_bots_collect_hostiles` y el bucle de selección de `CampaignControlTick()` descartan toda unidad con `damage.health <= 0.0f` o `_object_damage_flag_destroyed_object` (Flood en animación de muerte incluida); el disparo además revalida la salud del objetivo justo antes de poner `primary_trigger`. Compilado con **0 errores** (`build_97_release.log`) y desplegado en `C:\HALOCE\dinput8.dll` (SHA-256 **`E162900BC082E6E33E10A3E80ADD97C27793E628B66D0691260AB51FCDC47C81`**, backup `dinput8.dll.bak_20261206_123931`).

**2. Proyecto standalone (`OpenCE_Bots_Standalone\`):** creado siguiendo `STANDALONE_BOTS_DLL_PLAN.md` §2.2–2.4, sin tocar el árbol de OpenSauce ni `C:\HALOCE\dinput8.dll`.
- `src\proxy\version_proxy.cpp` + `version.def`: proxy ligero que reenvía las 16 exportaciones estándar de `System32\version.dll`, se auto-desactiva si ya hay otra `version.dll` no-System32 y en `DLL_PROCESS_ATTACH` carga `opence_bots.dll` y llama `opence_bots_bootstrap` (convive con OpenSauce/Chimera/HXE).
- `src\engine\halo_api.h` / `halo_resolve.cpp`: verificación de build (`GetFileVersionInfo`, acepta `haloce.exe` 1.0.10.621), tabla `s_halo_api` con las direcciones retail verificadas (`unit_control 0x566EB0`, `datum_new_at_index 0x4D3830`, `player_new 0x476340`, `0x4E1930`, `0x475870`, `0x476C30`, tick `0x45C0F0`, `game_connection 0x6B47B0`) y resolución por validación de cabecera `s_data_array` de `players` (datum 0x200) y `objects` (header 0x28); los resolvers por firma que aún no están probados quedan a null y el DLL entra en **modo degradado** con log.
- `src\core\`: `dllmain.cpp` (bootstrap propio, verificación de proceso, threads), `log.cpp`, `settings.cpp` (INI junto al EXE, sección `[OpenCE.Bots]`; sustituye el XML de OpenSauce), `campaign.cpp` (lista `g_campaign_bot_units`, control por `unit_control`, sin player datums) y `menu.cpp` (ventana GDI `F8` con **`Multiplayer Bots`** y **`Campaign Bots`**, `←/→`, `N/A` en el modo inactivo).
- `build_standalone.cmd` (VS2013 v120, Win32, `/MT /O2`).

**Salidas exactas (Release|Win32, 0 errores):**
- `C:\Users\CrMar\Desktop\OpenSauce-master\OpenCE_Bots_Standalone\bin\version.dll` — SHA-256 `5A4D326E2EDCCD8F8650D80E4F86CA4BE760D0402852C253C368132CF7B6183E`
- `C:\Users\CrMar\Desktop\OpenSauce-master\OpenCE_Bots_Standalone\bin\opence_bots.dll` — SHA-256 `16E96025117C795DA39B6C0BCF62C1B4540EBF5638E750862E2B121A66A4DCF7`
- Copias de prueba: `C:\HALOCE\OpenCE_Bots_Standalone\{version.dll, opence_bots.dll}` (no se copian junto a `haloce.exe` para no alterar esta instalación; para probar, copiar ambas junto al ejecutable de la instalación destino).

**Estado del port (honesto):** F0–F5 están montados y compilan; el **núcleo completo** (spawn por `object_new/object_placement_data_new`, pathfinder/map/weapons/vehicles/Lua/menu de OpenSauce y `opence_bots_net.cpp`) **aún no está integrado** en `opence_bots.dll`: hoy el standalone controla unidades registradas y deja en el log `degraded mode` cuando `object_new/placement` no están resueltos. La siguiente tanda es F2 (resolver por firma esos punteros) y trasladar los `.cpp` del núcleo, sin romper `dinput8.dll` (que sigue siendo el build funcional §81/§82).

## 83. Standalone F2–F4 — resolvers reales, spawn/armado/control y menú ampliado

**F2 completada (`OpenCE_Bots_Standalone\src\engine\halo_resolve.cpp`):** se sustituyó el modo degradado por las direcciones fijas verificadas de `Memory/1.10/Pointers/HaloCE_110_Runtime*.inl` para `haloce.exe` 1.0.10.621:
`object_placement_data_new 0x4F8CB0`, `object_new 0x4F8D70`, `object_delete 0x4F94E0`, `object_set_position 0x4F8AD0`, `datum_new 0x4D3880`, `datum_new_at_index 0x4D37D0`, `datum_delete 0x4D3910`, `collision_test_vector 0x509190`, `tag_loaded 0x442990`, `game_team_is_enemy 0x45C6C0`, `unit_control 0x566EB0`, hook `players_update_before_game 0x477127`; globales `players 0x815920`, `object_header 0x7FB710`, `scenario 0x6E224C`, `game_time_globals 0x68CD70`, `game_connection 0x6B47B0`. Se mantiene el escaneo validado de `s_data_array` como respaldo.

**F3–F4 (parcial, funcional):** `campaign.cpp` ya crea Spartans reales con `object_placement_data_new` + `object_new` (posición 3 u detrás del humano, tag `cyborg_mp`→`cyborg`→biped del humano), los arma con un clon del arma humana (placement+`object_new`, flags de inventario, padre=unidad), aplica el centro de masa real, prueba LOS con `collision_test_vector` (`0xC2AD`, acepta impacto en el objetivo, corta si el humano está a <1.15 u de la línea), correa de 22 u, y controla con `unit_control` + campos directos del `s_unit_datum` (throttle/vectores/trigger/control_flags). El menú GDI F8 (`menu.cpp`) añade `Skill` y `Team Mode` además de `Multiplayer Bots` / `Campaign Bots` con INI propio.

**Pendiente (no completado en este ciclo):** integrar en el build standalone `bots.c`, `opence_bots_pathfinder.cpp`, `opence_bots_map/weapons/vehicles`, `opence_bots_lua.*` (Lua 5.4.6 + scripts F9) y `opence_bots_net.cpp`; hoy el standalone cubre spawn/armado/control/menú por sí mismo y el netcode sigue solo en OpenSauce (`dinput8.dll`).

**Verificación:** `OpenCE_Bots_Standalone\build_standalone.cmd` (`Release|Win32`) con **0 errores** (`build_standalone.log`). `C:\HALOCE\dinput8.dll` **no se toca** (sigue el build §82, SHA-256 `E162900B…C47C81`).

**Salidas actualizadas:**
- `OpenCE_Bots_Standalone\bin\version.dll` — SHA-256 `50D193EBB40EE1312946567CE346CA46A771EA46FA461A334013DBC89E3F67DC`
- `OpenCE_Bots_Standalone\bin\opence_bots.dll` — SHA-256 `4999BF499088DACC4E311CF3E3550D71500F1E3F3B56BCB6C0B7FB0594C8CACF`
- Copias en `C:\HALOCE\OpenCE_Bots_Standalone\` (no activas; copiar ambas junto a `haloce.exe` para probar).

## 84. Standalone F3–F4 (avance): Lua 5.4.6 en vivo, menú ampliado y script API

**Integrado en `OpenCE_Bots_Standalone`:**
- **Lua 5.4.6 completo:** los 32 `.c` vendorizados copiados a `third_party\lua54\` y compilados dentro de `opence_bots.dll` (`build_standalone.cmd`, `/MT /O2`, include `third_party\lua54`).
- `src\core\script.cpp`: descubre `C:\HALOCE\bots\scripts\*.lua`, arranca todos **OFF**, los ejecuta con un estado Lua propio, expone la global `bots` (`count`, `set_count`, `say`, `log`, `get_players`, `spawn`) y llama `on_tick(tick)` desde el hilo de campaña; `on_map_load` al arrancar. `ScriptReload()` recrea el estado conservando los ON/OFF.
- **Menú F8:** además de `Multiplayer Bots`/`Campaign Bots`/`Skill`/`Team Mode`, lista cada `.lua` con `[ON]/[OFF]`; **Enter** lo enciende/apaga y **F9** recarga (ventana GDI ampliada). Flechas ↑/↓ recorren todas las entradas.
- **Campaña F2/F3 (standalone):** resolución fija de `object_placement_data_new/object_new/object_delete/collision_test_vector/tag_loaded/game_team_is_enemy` y globales `players/object_header/scenario`; spawn de Spartans, armado clonado, LOS `0xC2AD` con aceptación del objetivo, centro de masa, correa 22 u, desatasco por registro de unidades y control por `unit_control` + campos directos (sin saltos).

**Pendiente (no completado, sin afirmar lo contrario):** los cerebros `bots.c`/`bots_combat.c`, el pathfinder (`opence_bots_pathfinder.cpp`), `opence_bots_map/weapons/vehicles`, el netcode retail (`opence_bots_net.cpp`, mensajes 20/23/24/25) y el espejo `data_iterator`/`s_player_action` **siguen viviendo solo en OpenSauce** (`dinput8.dll`, build §82); el standalone actual no crea `player_datum` de multijugador ni replica bots a clientes. Integrarlos exige portar el puente completo (`opence_bots_bridge/runtime/tags`) a la tabla `halo_api` (siguiente tanda).

**Verificación:** `build_standalone.cmd` con **0 errores** (`build_standalone.log`). `C:\HALOCE\dinput8.dll` intacto (§82, SHA-256 `E162900B…C47C81`).

**Salidas (Release|Win32):**
- `OpenCE_Bots_Standalone\bin\version.dll` — SHA-256 `032F902FAF7CB06B3C0F3A563F2071616EEEB6669281CDE148CFA7406C11820B`
- `OpenCE_Bots_Standalone\bin\opence_bots.dll` — SHA-256 `9268CEB14DEAA68CC67DF81990AC454593D182A76A6063AE329A87CC25FFEF2D`
- Copias en `C:\HALOCE\OpenCE_Bots_Standalone\`.

## 85. Standalone — arranque sin `dinput8`, respawn tras BSP switch, desatasco y vehículos

**1. Freeze/90% CPU sin `dinput8.dll`:** `version.dll` ya **no** hace `LoadLibrary` desde `DllMain` (el loader lock bloqueaba el hilo principal cuando OpenSauce no estaba cargado): `DllMain` crea un hilo que precarga `System32\version.dll` y luego `opence_bots.dll`. `opence_bots.dll` tampoco resuelve el motor en `DllMain`: `Start()` (verificación de versión + escaneo de `players/objects` + threads de campaña y menú) corre en un hilo propio. El bucle del menú y el de campaña duermen 16 ms; no hay busy-wait.

**2. Respawn tras BSP switch:** `ObjectDatum()` valida ahora la **sal** del handle (`handle>>16` contra el header vivo de la tabla), así un biped borrado por el cambio de BSP se detecta como inválido; `CampaignTick` limpia el slot y lo rellena solo tras `g_respawn_tick` (90 ticks) en el nuevo BSP, sin esperar `on_map_load`.

**3. Atascos/correa:** por slot se acumulan `g_far_ticks`/`g_slow_ticks` con la velocidad horizontal (`object+0x68`). Con **>90 ticks a >18 u** del humano se teletransporta 3.5 u detrás (`object_set_position`, fallback: escritura directa en `object+0x5C`). Si avanza con velocidad <0.2 durante 20 ticks se pulsa el bit de **salto** (`0x0002`) para escalones/pendientes. La correa de 22 u se mantiene.

**4. Vehículos/torretas:** el escáner acepta `_object_type_biped (0)` y `_object_type_vehicle (1)` vivos y enemigos (`game_team_is_enemy`); un biped montado ya no se descarta y el LOS `0xC2AD` acepta el impacto si el rayo golpea al **biped o a su `parent_object_index` (vehículo)**; la puntería usa el centro de masa del piloto/vehículo.

**Verificación:** `build_standalone.cmd` con **0 errores** (`build_standalone.log`). `C:\HALOCE\dinput8.dll` intacto (§82, `E162900B…C47C81`). Desplegados `version.dll` + `opence_bots.dll` en `C:\HALOCE\OpenCE_Bots_Standalone\` y en `C:\HALOCE\`.

**Salidas (Release|Win32):**
- `OpenCE_Bots_Standalone\bin\version.dll` — SHA-256 `46EE0D34A8AEC33220A853DB4114BB8C0FAB7E1248C50A63321049F13538C381`
- `OpenCE_Bots_Standalone\bin\opence_bots.dll` — SHA-256 `3F535045D2BF87D9F205A825F9357534715CFD5958C34227F2901B4C449B3992`
- Copias activas en `C:\HALOCE\` y en `C:\HALOCE\OpenCE_Bots_Standalone\`.

**Pendiente (sigue igual que §84):** `bots.c`/pathfinder/map/weapons/vehicles de OpenCE, `player_datum` MP y `opence_bots_net.cpp` no están integrados en el standalone; el cerebro/netcode completos siguen en `dinput8.dll`.

## 86. Standalone — loader principal `dsound.dll` y scripts relativos al EXE

**1. Proxy `dsound.dll`:** nuevo `src\proxy\dsound_proxy.cpp` + `dsound.def` que reenvía las exportaciones estándar (`DirectSoundCreate/Create8`, `DirectSoundEnumerateA/W`, `DirectSoundCaptureCreate/Create8`, `DirectSoundCaptureEnumerateA/W`, `DirectSoundFullDuplexCreate`, `DllCanUnloadNow`, `DllGetClassObject`, `DllRegisterServer`, `DllUnregisterServer`) a `System32\dsound.dll` (en proceso WOW64 `GetSystemDirectoryA` devuelve `SysWOW64`). `haloce.exe`/`hxe.exe` importan `dsound.dll` al iniciar, así que el mod carga en instalaciones limpias **sin** `dinput8.dll`; `dinput8.dll` queda libre para OpenSauce. El core se carga desde un hilo creado en `DLL_PROCESS_ATTACH` (nunca `LoadLibrary` dentro de `DllMain`), igual que el proxy `version.dll` que sigue disponible.

**2. Scripts relativos al ejecutable:** `script.cpp` calcula `g_scripts_dir` con `GetModuleFileNameA(NULL, ...)` + `bots\scripts` (ya no está hardcodeado a `C:\HALOCE\`), tanto para descubrir los `.lua` como para `F9`/toggles.

**Verificación:** `build_standalone.cmd` con **0 errores** (`build_standalone.log`; solo warnings LNK4104 de exports privados). Desplegados en `C:\HALOCE\OpenCE_Bots_Standalone\`: `dsound.dll` + `opence_bots.dll` (y `version.dll` como alternativa). `C:\HALOCE\dinput8.dll` intacto (§82, `E162900B…C47C81`).

**Salidas (Release|Win32):**
- `OpenCE_Bots_Standalone\bin\dsound.dll` — SHA-256 `E22DC521CD8D5BC2DA3E528A30D503D4CFC16DA2396F98B7BFE897826D21A883`
- `OpenCE_Bots_Standalone\bin\opence_bots.dll` — SHA-256 `485E613CAC7A88AA77E8E4A32C192F9AFE1C2EA4C5BBFFD1E14E8480AF96B949`
- `OpenCE_Bots_Standalone\bin\version.dll` (alternativa) — misma build que §85.

**Uso en instalación limpia:** copiar `dsound.dll` + `opence_bots.dll` junto a `haloce.exe`; el proxy carga `opence_bots.dll`, que resuelve el motor (1.0.10.621), abre su menú `F8` y lee los `.lua` de `<directorio del EXE>\bots\scripts`.

## 87. DSOAL + `dsound.dll`: por qué fallaba y corrección

**Auditoría:** las exportaciones del proxy ya usaban `WINAPI` (`__stdcall`) y `HRESULT`; se corrigieron las firmas de `DirectSoundCreate/Create8/CaptureCreate/CaptureCreate8` a `LPCGUID` (coinciden con `dsound.h`) y `DirectSoundFullDuplexCreate` a sus 10 parámetros reales. Se añadió **`GetDeviceID`** (`HRESULT WINAPI (LPCGUID, LPGUID)`) al `.cpp`/`.def`. Un salto con convención equivocada habría corrompido la pila, pero el `Exception!` real venía del arranque del core: `HaloResolve` **recorría toda la imagen** (`HaloFindDataArray`, `p += 4` sobre todas las páginas) en el hilo de bootstrap; sin OpenSauce ese barrido podía leer estado no inicializado y tumbaba el proceso antes del primer frame. Ahora:
- `HaloResolve` **no escanea memoria**: solo valida la versión y toma `players`/`objects` de sus globales verificadas (`0x815920`, `0x7FB710`), que pueden ser nulos al inicio.
- `PlayersArray()`/`ObjectArray()` refrescan esos globales de forma perezosa y **validan la cabecera** (`IsBadReadPtr`, `is_valid`, `max_datum`, `datum_size 0x200`, `base_address`).
- `Start()` escribe con `fflush` cada etapa (`start`, `resolving…`, `resolve done …`, `campaign init`, `lua init`, `threads`, `menu init`, `core started`).

**Compatibilidad DSOAL:** el proxy intenta primero **`dsound_orig.dll` en la carpeta del juego** y solo después `System32/SysWOW64\dsound.dll`. Para conservar DSOAL: renombrar el `dsound.dll` original (245 KB, DSOAL) a `dsound_orig.dll` y dejar nuestro proxy como `dsound.dll`; `dsoal-aldrv.dll` sigue junto a él. (En `C:\HALOCE\` conviene restaurar el `dsound.dll.bak` de DSOAL→`dsound_orig.dll` y usar el proxy de `C:\HALOCE\OpenCE_Bots_Standalone\`.)

**Verificación:** `build_standalone.cmd` con **0 errores** (`build_standalone.log`; solo warnings LNK4104 de exports privados). `C:\HALOCE\dinput8.dll` intacto (§82, `E162900B…C47C81`).

**Salidas (Release|Win32):**
- `OpenCE_Bots_Standalone\bin\dsound.dll` — SHA-256 `F0E27F27E2F5B45D28DFB1DEB282A834D661160E0A9D0038F474DCD0BE54BB92`
- `OpenCE_Bots_Standalone\bin\opence_bots.dll` — SHA-256 `FD401CD6E2225CE9BE052541270CB8C9F6C1906D986F4CE84C03F6725597EC1E`
- Copias en `C:\HALOCE\OpenCE_Bots_Standalone\`.

## 88. Standalone — `Start()` único, versión correcta y espera de la ventana

**1. Doble `Start()` (causa del `Exception!`):** con `version.dll` y `dsound.dll` coexistiendo (o el export `opence_bots_bootstrap` tras `DllMain`) `Start()` corría dos veces en paralelo. Se añadió `std::atomic<bool> g_started` y `if(g_started.exchange(true)) return;` al inicio de `Start()`: por proceso solo se inicializa una vez (campaña, Lua, menú y threads).

**2. `halo_resolve ok 0`:** la comprobación leía mal el file-version: `haloce.exe` 1.0.10.621 tiene `dwFileVersionMS = 1.0` y `LS = 10.621`, pero se exigía `build==621 && revision==0`. Corregido a `major==1 && minor==0 && build==10 && revision==621`. `players`/`objects` siguen saliendo de las globales (`0x815920`, `0x7FB710`) y se **revalidan en cada tick** de forma perezosa (`PlayersArray`/`ObjectArray` con `IsBadReadPtr`, `is_valid`, `max_datum`, `datum_size 0x200`, `base_address`), cuando el motor ya las ha poblado. El log del proceso usa ahora una segunda llamada a `GetModuleFileNameA(NULL, …)` con fallback `"?"` (ya no sale `process ''`).

**3. Menú tras la ventana del juego:** `MenuThread` espera (máx. 120 s, `Sleep(250)`) a `FindWindowA("Halo", NULL)` o a una ventana visible del proceso actual antes de crear la ventana GDI; así no se instala overlay/WndProc antes de que exista la ventana principal. Log `menu: game window found/not found`.

**Limpieza de instalación:** eliminados `C:\HALOCE\version.dll` y `C:\HALOCE\opence_bots.dll` obsoletos (eran el segundo disparo de `Start()`); el loader activo es solo `dsound.dll` desde `C:\HALOCE\OpenCE_Bots_Standalone\`.

**Verificación:** `build_standalone.cmd` con **0 errores** (`build_standalone.log`; solo warnings LNK4104). `C:\HALOCE\dinput8.dll` intacto (§82, `E162900B…C47C81`).

**Salidas (Release|Win32):**
- `OpenCE_Bots_Standalone\bin\dsound.dll` — SHA-256 `AE2C9F1EA62FD5B03103DB938485F2EFEFB016C3CF8E7F1529518127C1A45C77`
- `OpenCE_Bots_Standalone\bin\opence_bots.dll` — SHA-256 `87D451ECA9802BBC8A81478AFE51AFD6BD62E543ED870A68A0611F863827866B`
- Copias desplegadas en `C:\HALOCE\OpenCE_Bots_Standalone\`.

## 89. `dsound.dll` — ordinales reales (GetDeviceID @9) y resolución thread-safe

**Causa raíz (verificada con `dumpbin`):** `haloce.exe` **no importa por nombre**: su IAT de `DSOUND.dll` tiene una única entrada `Ordinal 9`. En el `dsound.dll` del sistema el ordinal 9 es **`GetDeviceID`**; nuestro `.def` enumeraba las funciones en otro orden y ponía en el ordinal 9 a `DllCanUnloadNow`. El motor llamaba a `GetDeviceID` con firma/GUID de salida y aterrizaba en otra función (y en ordinales equivocados para el resto), corrompiendo el arranque **dentro del proxy**, antes de cargar `opence_bots.dll` (por eso no se creaba su log).

**Corrección (`src\proxy\dsound_proxy.cpp` + `dsound.def`):**
- La tabla de exportaciones replica **ordinal por ordinal** la de `C:\Windows\SysWOW64\dsound.dll` (12 funciones): `DirectSoundCreate @1`, `DirectSoundEnumerateA @2`, `DirectSoundEnumerateW @3`, `DllCanUnloadNow @4`, `DllGetClassObject @5`, `DirectSoundCaptureCreate @6`, `DirectSoundCaptureEnumerateA @7`, `DirectSoundCaptureEnumerateW @8`, **`GetDeviceID @9`**, `DirectSoundFullDuplexCreate @10`, `DirectSoundCreate8 @11`, `DirectSoundCaptureCreate8 @12`. Comprobado con `dumpbin /exports` contra el módulo del sistema.
- La resolución del módulo real usa **`InitOnceExecuteOnce`** (sin carrera entre el hilo de `DllMain` y la primera llamada del juego): intenta `dsound_orig.dll` en la carpeta del EXE (DSOAL/OpenAL) y si no, `SysWOW64\dsound.dll`.
- Log propio `dsound_proxy.log` (append + `fflush`) en `DLL_PROCESS_ATTACH`, carga del sistema, `LoadLibrary` del core y `opence_bots_bootstrap`; si el crash volviera, la última línea dice qué exportación lo disparó.

**Verificación:** `build_standalone.cmd` con **0 errores** (`build_standalone.log`; solo warnings LNK4104). `C:\HALOCE\dinput8.dll` intacto (§82, `E162900B…C47C81`).

**Despliegue:** `dsound.dll` y `opence_bots.dll` copiados a `C:\HALOCE\OpenCE_Bots_Standalone\` **y** a `C:\HALOCE\`; eliminado el `version.dll` obsoleto de `C:\HALOCE\`.

**Salidas (Release|Win32):**
- `OpenCE_Bots_Standalone\bin\dsound.dll` — SHA-256 `150620ED399433D8A0260F35C5BF6A68B7800E92BA5DF4A598361DEB41BF93C2`
- `OpenCE_Bots_Standalone\bin\opence_bots.dll` — SHA-256 `56DA7B8915D46E92BD3EA0A3D741BEA87A2CECFDEC1E0899168EFF41D218CB57`

## 90. Consolidación en `dinput8.dll` (fin de la etapa standalone)

**1. Limpieza de `C:\HALOCE\`:** eliminados `version.dll` y `opence_bots.dll` de prueba; el `dsound.dll` de 249 870 bytes es el **DSOAL original restaurado** (`dsoal-aldrv.dll` intacto). No queda ningún proxy externo activo. `dinput8.dll` es el módulo principal.

**2. Campaña consolidada en `dinput8.dll` (OpenSauce + `bots.c` + pathfinder + map/weapons/vehicles + `opence_bots_net.cpp`):**
- **BSP switch:** `EnsureCampaignBots()` valida cada `g_campaign_bot_units[slot]` con `object_try_and_get_and_verify_type<s_unit_datum>` (incluye sal del datum), `damage.health > 0` y `_object_damage_flag_destroyed_object`; los inválidos/muertos liberan el slot y se respawnean detrás del humano tras 90 ticks.
- **Anti-atascos:** en `CampaignControlTick()` se acumulan `campaign_far_ticks`/`campaign_slow_ticks` (velocidad horizontal de `object.transitional_velocity`). >90 ticks a >18 u ⇒ `object_set_position` 3.5 u detrás, con fallbacks radiales ±2.5 u validados por `opence_bots_segment_clear` y, por último, la propia posición del humano +0.2. Velocidad <0.2 durante 20 ticks ⇒ pulso `_unit_control_jump_bit` (una vez cada 10 ticks).
- **Vehículos/torretas:** `opence_bots_collect_hostiles` acepta `_object_type_biped` y `_object_type_vehicle` vivos y enemigos (`game_team_is_enemy`); `opence_bots_segment_clear` acepta un **segundo** índice de objetivo, y `CampaignControlTick` le pasa el `parent_object_index` del enemigo montado, así el LOS cuenta el impacto en el piloto **o** en su vehículo; la puntería usa `object.center`/radio.
- **Armado/equipo:** `owner_team` se sincroniza con el humano cada tick; si un bot pierde el arma (checkpoint) se le vuelve a dar el clon del arma humana (`GiveWeaponToUnit`, fallback a `FirstLoadedWeaponDefinition`); el borrado sigue siendo `object_delete(biped)` atómico.

**3. Lua 5.4.6 y menú F8:** el motor Lua ya compilaba en `Halo1_CE` (32 `.c` + `opence_bots_lua.cpp`); ahora `ResolveScriptsFolder()` toma `<dir del EXE>\bots\scripts` con `GetModuleFileNameA(NULL, …)` (sin ruta fija a `C:\HALOCE`), los scripts arrancan **OFF**, `F9`/`bot_lua_reload` recargan conservando estados, y la API expone `bots.count`, **`bots.set_count`** (nuevo, llama a `Bots::SetBotCount`), `bots.say`, `bots.log`, `bots.get_players`, `bots.spawn`; `on_tick`/`on_map_load` siguen conectados. El menú F8 ya lista `Reload *.lua` y cada script con `[ON]/[OFF]` (↑/↓, Enter alterna, F9 recarga).

**Verificación:** `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_98_release.log`, `build_99_release.log`). `dinput8.dll` desplegado en `C:\HALOCE\dinput8.dll` con SHA-256 **`724D6830AED8F9D658BE773321901B2FF54E859940B6EE855A7AE172047B2092`**; backup del anterior en `C:\HALOCE\dinput8.dll.bak_20261206_141435`. `opence_bots_net.cpp` intacto y sin cabeceras nuevas que rompan `blam::game_time_get`.

## 91. Campaña — vehículos ocupados, salto con cooldown y armas aleatorias

**1. Nada de disparar a vehículos vacíos:** en `opence_bots_collect_hostiles`, un `_object_type_vehicle` solo entra como objetivo si tiene al menos un **biped vivo enemigo** con `parent_object_index == índice del vehículo`, salud > 0 y sin `_object_damage_flag_destroyed_object` (y `game_team_is_enemy` sobre su equipo). Los Ghosts/Banshees/torretas estacionados con `owner_team` enemigo se ignoran.

**2. Fin de los "bots saltarines":** el pulso de salto exige ahora `throttle.i > 0.1`, **distancia al objetivo de movimiento > 3.0 u**, velocidad horizontal `< 0.15` durante **≥ 15 ticks** y un **cooldown de 45 ticks** (`campaign_jump_cooldown[slot]`, se resetea al saltar). Un bot quieto disparando (throttle 0 o distancia corta) ya no salta.

**3. Un arma distinta por bot:** `ChooseCampaignWeapon(slot, human)` enumera los tags `'weap'` cargados, filtra sin `triggers`/`magazines` válidos y por nombre (`flag`, `ball`, `oddball`, `bomb`, `turret`, `shade`, `cannon`), elige un índice pseudoaleatorio (`game_time*2654435761 + slot*97`) **evitando las armas ya asignadas a otros slots** (`g_campaign_weapon_choices[16]`) y cae al arma del humano/`FirstLoadedWeaponDefinition` solo si el mapa no tiene ninguna utilizable. Se usa al spawnear y al re-armar tras checkpoint; las elecciones se limpian al cambiar de mapa.

**Verificación:** `Release|Win32` con **0 errores** (`build_100_release.log`). `dinput8.dll` desplegado en `C:\HALOCE\dinput8.dll` con SHA-256 **`E181641E98A3B681B18FFF1C360C3003352D53384F1B56FE7F2C67860535F2C4`**; backup del build §90 en `C:\HALOCE\dinput8.dll.bak_20261206_142544`. `opence_bots_net.cpp` y `blam::game_time_get` intactos.

## 92. `dinput8.dll` universal — sin rechazo de binario, AOB y carpeta de scripts

**1. Cualquier `haloce.exe` 1.10 (retail, 4GB/No-CD/FOV, HXE/SPV3):** en `MainYelo.cpp` `_main_globals.enabled` ya no exige el nombre exacto `haloce.exe`: se activa para cualquier proceso cuyo nombre contenga `haloce`, `hxe` o `spv3` (y el dedicado). OpenSauce no rechaza el DLL por el header PE.

**2. Resolución AOB con fallback (`opence_bots_module.cpp`):** `ResolveBotHooks()` corre antes de instalar nada. Para `BotMachineSend 0x4E4DA0`, `ActionQueueDequeue 0x47CB30`, `ActionQueueSum 0x4798E0` (y sus sub-hooks), `UnitControl 0x566EB0` y `BroadcastPlayerAdded 0x4E4FC0` (más verificación de `object_delete 0x4F94E0`):
- Si la dirección retail conserva los bytes esperados, se usa tal cual (`aob: … verified`).
- Si no, se busca el patrón en `.text` (`aob: … relocated 0x… -> 0x…`) y se recalculan los offsets internos/resume (+0xAE/+0xC0/… en la cola).
- Si una firma no existe, solo ese hook queda a 0 y se desactiva con log/consola (`… NOT FOUND - disabled`); instalación y restauración en `Dispose` están guardadas. `UnitControl` usa la variable resuelta en el asm y `opence_bots_net.cpp` obtiene `0x4E4FC0` vía `opence_bots_broadcast_address()` (ya sin constante incrustada).

**3. Cero dependencias:** `Lua::ResolveScriptsFolder()` toma `<dir del EXE>\bots\scripts` y crea `bots\` y `bots\scripts\` con `CreateDirectoryA` si no existen; los scripts arrancan OFF y `F8/F9` funcionan con solo copiar `dinput8.dll`.

**Verificación:** `Release|Win32` con **0 errores** (`build_101_release.log`). `dinput8.dll` desplegado en `C:\HALOCE\dinput8.dll` con SHA-256 **`53EA9CC900EA1B02E3E6C7605CE9A1A4F59FACA576A74A54CEFCEF872AFBCCD5`**; backup del build §91 en `C:\HALOCE\dinput8.dll.bak_20261206_143203`. `opence_bots_net.cpp` (salvo el puntero resuelto) y `blam::game_time_get` intactos.

## 93. Campaña — armas whitelist, rescate, formación y fuego amigo/explosivos

**1. `Large Map patch` silenciado:** `PrepareToDropError` (`YeloLib/cseries/cseries_yelo_base.cpp`) ignora cualquier texto que contenga `Large Map patch` (o `patch #… failed`) y no abre el `MessageBox`; un exe ya parcheado sigue cargando. (La cadena no está en nuestro `dinput8.dll`; el filtro protege si el aviso llega por esta vía común.)

**2. Whitelist de armas:** `ChooseCampaignWeapon` solo acepta tags `'weap'` con triggers/magazines cuyo nombre contenga `assault rifle/pistol/shotgun/sniper/rocket/plasma rifle/plasma pistol/needler/flamethrower` (con o sin `_`); si no hay ninguna usa el arma del humano solo como **definición a clonar**. Ninguna función escribe el inventario de `player 0` (el humano solo se lee para posición/equipo y para clonar el tag).

**3. Rescate en `EnsureCampaignBots`:** un bot vivo a **> 38 u durante 90 ticks** se reubica con `object_set_position` en un punto **5–8 u detrás** del humano validado con `opence_bots_segment_clear` (4 anillos laterales). Los handles invalidados por un cambio de BSP ya se detectan por sal y se respawnean.

**4. Formación abierta:** sin enemigo el destino es un **abanico** único por slot (±35/75/115/155°, `7.5 u` en el primer anillo y `9.5/11.5 u` en los siguientes) alrededor del humano, con `Map::PathStepForBot`; si otro Spartan está a **< 3.5 u** se aplica *strafe* lateral ±0.8.

**5. Fuego amigo/explosivos:** `PointSegmentDistance` corta `primary_trigger` si el humano **o cualquier otro Spartan aliado** está a **< 1.45 u** de `bot_eye → enemy_center`. `WeaponIsExplosive` detecta Rocket Launcher/Fuel Rod y prohíbe disparar si el objetivo está a **< 9.5 u** del bot, o si el humano/algún aliado está a **< 9.5 u** del enemigo.

**Verificación:** `Release|Win32` con **0 errores** (`build_102_release.log`). `dinput8.dll` desplegado en `C:\HALOCE\dinput8.dll` con SHA-256 **`7062D08BF181F6D9A24924BA6B6CB2B34196DFD383DEDBD92767A13071175465`**; backup del build §92 en `C:\HALOCE\dinput8.dll.bak_20261206_144624`.

## 94. Campaña — fuego restaurado contra infantería y vehículos, y evasión

**1. El propio bot ya no bloquea su tiro:** el bucle de fuego amigo excluye por índice **y** por identidad (`other == slot`, `ally == unit`, `handle == unit_index`); el humano y los demás Spartans se comprueban a `< 1.45 u` del segmento `bot_eye → enemy_center`. La guarda de explosivos (< 9.5 u) solo se evalúa si `WeaponIsExplosive()` encuentra `rocket`, `fuel rod` o `fuel_rod` en el tag del arma equipada; para rifles/pistolas/plasma/needler no se aplica. Se mantiene el disparo normal a < 35 u.

**2. Vehículos tripulados:** el objetivo montado se apunta a través de su vehículo: si `parent_object_index != NONE` se obtiene el datum del vehículo y se usa su `object.center` como punto de LOS/puntería; `opence_bots_segment_clear` recibe el **biped y el vehículo padre** como `accept_object_index`/`accept_object_index2`, de modo que el chasis del Ghost/Wraith no cuenta como pared. Los vehículos enemigos con ocupante vivo siguen entrando por `opence_bots_collect_hostiles`.

**3. Evasión de atropellos:** si un vehículo hostil vivo está a **< 15 u**, el bot aplica *strafe* perpendicular ±1.0 (`control.throttle.j`) mientras apunta/dispara.

**Verificación:** `Release|Win32` con **0 errores** (`build_103_release.log`). `dinput8.dll` desplegado en `C:\HALOCE\dinput8.dll` con SHA-256 **`8E4B679DF6EEFCC422F8E63FA62466DA615D4E7B2A6C8B7F2D80564249FB73CD`**; backup del build §93 en `C:\HALOCE\dinput8.dll.bak_20261206_150550`.

## 95. Bipeds variados/colores por slot y auditoría de `halo Online`

**1. `Large Map patch #1 failed`: auditoría del exe alternativo.** `C:\Users\CrMar\Desktop\halo Online\haloce.exe` (2 404 352 B, timestamp `0x53726824`) tiene **exactamente los mismos bytes** en todos nuestros hooks (`0x4E4FC0`, `0x4E4DA0`, `0x47CB30`, `0x4798E0`, `0x566EB0`, `0x4F94E0`), así que el AOB los valida como retail. La cadena `Large Map patch` **no está en nuestro `dinput8.dll`** (0 ocurrencias): estaba en el `dinput8.dll` de terceros de esa carpeta (1 515 008 B, que sí la contiene). Se desplegó nuestro `dinput8.dll` allí, por lo que el popup desaparece; además `PrepareToDropError` sigue filtrando `Large Map patch`/`patch #… failed` por si otro camino lo reporta.

**2. Bipeds cargados variados + color por slot:** `ChooseCampaignBiped(slot, human)` enumera los tags `'bipd'` cargados y acepta aliados jugables (`spartan`, `cyborg`, `odst`, `marine`, `crewman`, `elite`), excluyendo `flood/grunt/jackal/hunter/sentinel/monitor/cortana/captain/pilot`; rota `list[slot % count]` y cae a `cyborg_mp` → `cyborg` → biped del humano. `ApplyCampaignColor(placement, slot)` escribe los **16 colores distintos** en `s_object_placement_data::change_colors` antes de `object_new` (vanilla: cada Spartan con armadura distinta; `.yelo`/SPV3: marines/ODST/Spartans mezclados sin romper el formato).

**Verificación:** `Release|Win32` con **0 errores** (`build_104_release.log`). `dinput8.dll` desplegado en `C:\HALOCE\dinput8.dll` **y** en `C:\Users\CrMar\Desktop\halo Online\dinput8.dll` con SHA-256 **`575256C72A3E2037F7433E0DC74B1775B7F8808D0D7D2D94895D34D9FC1AE642`**; backups `C:\HALOCE\dinput8.dll.bak_20261206_151718` y `halo Online\dinput8.dll.bak_20261206_151718`.

## 96. Boot log, MessageBoxA silencioso y cero bots desarmados

**1. `opence_boot.log` + hook de `MessageBoxA` (`MainYelo.cpp`):** en `DLL_PROCESS_ATTACH` se abre `<dir EXE>\opence_boot.log` (append + `fflush` por línea) y se registran `DLL_PROCESS_ATTACH`, `version check`, `version valid/yelo enabled`, `InsertHooks`, `initialized`. Se parchea la **IAT de `user32!MessageBoxA`** (del exe y de nuestro DLL, reversible) por un envoltorio que escribe en el log el `_ReturnAddress()` y el texto: si contiene `"Large Map patch"` o `"patch #"` devuelve `IDOK` en silencio (ni diálogo ni aborto); el resto pasa al `MessageBoxA` original. Así `halo Online` arranca con `dsound.dll` + `dinput8.dll` juntos.

**2. Ningún bot sin arma (`SpawnCampaignBotUnit`):** si el `bipd` elegido contiene `"elite"` se prefiere `plasma rifle/plasma_rifle` y luego `needler`; tras `GiveWeaponToUnit` se comprueba `unit->unit.weapon_object_indices[0]`. Si el biped rechazó el arma, se marca su tag en `g_campaign_bad_bipeds` (excluido por `ChooseCampaignBiped`), se borra la unidad con `object_delete` y se respawnea de inmediato como `cyborg_mp`/`cyborg` con `assault rifle` (fallback `pistol`). Si el cyborg tampoco admite el arma, la unidad se borra y no queda ningún bot desarmado. La lista de bipeds no aptos se limpia al cambiar de mapa.

**Verificación:** `Release|Win32` con **0 errores** (`build_105_release.log`). `dinput8.dll` desplegado en `C:\HALOCE\dinput8.dll` y `C:\Users\CrMar\Desktop\halo Online\dinput8.dll` con SHA-256 **`095F9CD05D363B3DE204C73AE557D86917B17BA8AE0C866424786A6D0DE02402`**; backups `dinput8.dll.bak_20261206_153250` en ambas carpetas. El log de arranque queda en `opence_boot.log` junto a cada ejecutable.

## 97. Campaña — ráfagas sostenidas y cono de fuego amigo reducido

**1. `Burst Hold`:** `CampaignControlTick` mantiene por slot `campaign_burst_ticks`/`campaign_burst_cooldown`. Con LOS limpia y objetivo a < 35 u se mantiene `primary_trigger = 1.0f` y `_unit_control_primary_trigger_bit` durante **18–30 ticks** (`18 + (slot*7)%13`) y luego **6 ticks** de pausa (sobrecalentamiento de plasma); si se pierde la LOS, entra un aliado en la línea o el objetivo muere, el gatillo se libera de inmediato (`burst_ticks = 0`). Esto hace que `plasma_rifle`, `plasma_pistol`, `needler`, `shotgun`, `rocket`, etc. ciclen proyectiles igual que el sniper/AR.

**2. Cono de fuego amigo:** `PointSegmentDistance` devuelve "infinito" salvo que el aliado/humano esté **estrictamente entre** el bot y el objetivo (`0 < t < 1`) y el radio de bloqueo baja de `1.45` a **`0.75 u`**; en formación abierta los compañeros de al lado ya no cortan el disparo.

**Verificación:** `Release|Win32` con **0 errores** (`build_106_release.log`). `dinput8.dll` desplegado en `C:\HALOCE\dinput8.dll` con SHA-256 **`EE998416EFF0A4C17C2490504E469FF92CC459BF260D467E3457E7EE54CF23D8`**; backup del build §96 en `C:\HALOCE\dinput8.dll.bak_20261206_160151`.

## 98. Campaña — solo `player 0` corta el tiro; MessageBox A/W global

**1. Fuego amigo limitado al humano:** en `CampaignControlTick` la comprobación `0 < t < 1` se hace **solo** contra la posición de `player 0` y con radio **0.85 u**; se eliminó el bucle de aliados, así los Marines de la IA nativa que cruzan por delante ya no frenan las ráfagas de los Spartans.

**2. `MessageBoxA`/`MessageBoxW` globales (`MainYelo.cpp`):** además de las IAT, se instala un **trampoline reversible de 5 bytes** en `user32!MessageBoxA` y `!MessageBoxW` (prologo `8B FF 55 8B EC` verificado; si no coincide se omite solo el inline hook) y se parchean las IAT de **todos los módulos cargados** con `CreateToolhelp32Snapshot(TH32CS_SNAPMODULE)`/`Module32First/Next` (incluye `dsound.dll`). Ambos hooks escriben en `<dir EXE>\opence_boot.log` el `_ReturnAddress()` y el texto; si contiene `"Large Map patch"` o `"patch #"` devuelven `IDOK` sin diálogo ni aborto. El resto de mensajes pasan al trampoline original.

**Verificación:** `Release|Win32` con **0 errores** (`build_107_release.log`). `dinput8.dll` desplegado en `C:\HALOCE\dinput8.dll` y `C:\Users\CrMar\Desktop\halo Online\dinput8.dll` con SHA-256 **`2D36A0750611E6E3CB6470DD76707FE7BF9818037227F1A5B2C3FCCF4DFEEB59`**; backups `dinput8.dll.bak_20261206_160957` en ambas carpetas.

## 99. HAC2 (`controls\halonet_addons.dll`) — parches omitidos y `ExitProcess` interceptado

**1. Convivencia con HAC2:** `Main::IsHac2Loaded()` detecta `GetModuleHandleA("halonet_addons.dll")` o `<dir EXE>\controls\halonet_addons.dll`. `MemoryUpgradesInitialize()` (`GameState.MemoryUpgrades.inl`) **no toca los límites de memoria/caché** si HAC2 está presente, dejando sus bytes intactos para HAC2; los hooks de bots, Lua 5.4.6 y el menú `F8` siguen activos.

**2. `ExitProcess`:** además de `MessageBoxA/W`, se parchea la IAT de **todos los módulos** para `kernel32!ExitProcess`. `HookedExitProcess` registra `ExitProcess(code) caller … after_patch … from_hac2 …` en `opence_boot.log`; si la llamada llega dentro de los **3000 ms** posteriores a suprimir `"Large Map patch"` o desde `halonet_addons.dll` (detectado con `GetModuleHandleEx(FROM_ADDRESS)` sobre `_ReturnAddress()`), escribe `ExitProcess suppressed: continuing the game` y llama a **`ExitThread(0)`** en vez de matar `haloce.exe`; en caso contrario delega en el `ExitProcess` original.

**Verificación:** `Release|Win32` con **0 errores** (`build_108_release.log`). Desplegado **solo** en `C:\Users\CrMar\Desktop\halo Online\dinput8.dll` con SHA-256 **`CEC6E699B3AD23ACC7B26652738E99A22CAC14DD494C0C6F6C5056223D02D43D`**; backup `dinput8.dll.bak_20261206_162326`. `C:\HALOCE\dinput8.dll` queda **congelado en §98** (`2D36A075…4DFEEB59`).

## 100. Multiclient y segunda instancia de `haloce.exe`

**1. `Multiclient.exe`:** `Main::GetVersionResultCode` activa OpenSauce también cuando el nombre del proceso contiene `multiclient` o `mc_` (además de `haloce`, `hxe`, `spv3` y el dedicado), así el `dinput8.dll` no se autodesactiva bajo el wrapper de multicliente.

**2. Mutex `"Halo"`:** `InstallMultiInstanceHooks()` parchea la IAT de **todos los módulos** (Toolhelp) para `kernel32!CreateMutexA/W` y `OpenMutexA/W`. Si el nombre es exactamente `"Halo"`, `HookedCreateMutexA/W` lo sustituye por **`Halo_<PID>`** (y `OpenMutex` abre ese mismo nombre), de modo que cada `haloce.exe` tiene su propia instancia y pueden convivir dos ventanas con `-port 2303 -path ...` sin depender de `Multiclient.exe`. Todo queda registrado en `opence_boot.log` (`multi-instance mutex hooks installed`).

**Verificación:** `Release|Win32` con **0 errores** (`build_109_release.log`). `dinput8.dll` desplegado en `C:\HALOCE\dinput8.dll` con SHA-256 **`7D833B456EDA512D47D9B056D9585E69DC6A8F8E9FA16E13616C00A74848D421`**; backup del build §99 en `C:\HALOCE\dinput8.dll.bak_20261206_203017`.

## 103. Checkpoints, crash `0x509691` y T3 de donantes (recursos externos)

**1. Bots huérfanos de checkpoint:** `PurgeOrphanCampaignBipeds()` recorre la tabla de objetos y borra con `blam::object_delete` todo `_object_type_biped` con `player_index == NONE` **y** `actor_index == NONE` (los Marines/Elites nativos conservan su actor), excluyendo la unidad del humano. Se llama en `InitializeForNewMap()` y cuando `CampaignControlTick()` detecta **regresión de tiempo** (`tick < g_last_campaign_tick`, checkpoint/continuar partida); limpia `g_campaign_bot_units` y deja que `EnsureCampaignBots` respawnee `WantedBotCount()` junto al jugador. Traza `[CAMPAIGN] purged N orphan bot bipeds` y `checkpoint/revert detected`.

**2. Crash `0x509691`:** el desensamblado muestra `cmp dword ptr [eax+14h],esi` dentro de `collision_test_vector`, leyendo `[eax+0x14]` con un objeto/segmento inválido. `opence_bots_segment_clear` ahora exige `game_in_progress()`, coordenadas `_finite`, y `delta = to - from` con longitud **0.05–250 u**; fuera de eso devuelve "bloqueado" sin llamar al motor.

**3. Donantes T3:** `ScanOnMapLoad` acepta **solo `*.yelo`**, como máximo 2 archivos y ≤24 MB. Al inyectar `bitm` y `snd!` con flag externo (`in_data_file`/`_samples_in_data_file_bit`) se cargan `bitmaps.map`/`sounds.map` de la carpeta del `.yelo` (fallback `Documents\My Games\Halo SPV3\maps\`), se copian los bytes a un pool **`VirtualAlloc` de 24 MB** (liberado con `Donor::DisposeExternalPool()` en `DisposeFromOldMap`), se limpia el flag externo y se apunta `bitmap_data.base_address` / `permutation.samples.address` al pool. Log `[DONOR] bitmap|sound external data … -> pool`.

**Verificación:** `Release|Win32` con **0 errores** (`build_110_release.log`). `dinput8.dll` desplegado **solo** en `C:\HALOCE\dinput8.dll` con SHA-256 **`6962A113C99F3C2A15F025D6B585E90E3F62B85F84CBF0258EDA659306684178`**; backup `dinput8.dll.bak_20261206_224308`. `opence_bots_net.cpp` intacto y `halo Online` no se toca.

## 104. Purga post-checkpoint garantizada y donantes en "continuar campaña"

**1. Ventana de purga (`opence_bots_module.cpp`):** nuevo `g_campaign_purge_ticks` que se arma a **20** en `InitializeForNewMap`, al detectar **regresión de tiempo** (`tick < g_last_campaign_tick`) y en la transición **`in_progress 0 -> 1`** (seguida con `g_was_in_progress`). Mientras `in_progress == 1` y el humano tiene unidad, cada tick activo ejecuta `PurgeOrphanCampaignBipeds(false)` y decrementa; se borran los `biped` con `player_index == NONE` y `actor_index == NONE` **salvo** `human_unit`, los handles registrados en `g_campaign_bot_units` y los Marines/Elites nativos (`actor_index != NONE`). En el checkpoint/revert se llama con `clear_registry=true` para olvidar los handles viejos antes de respawnear `WantedBotCount()`. Logs `[CAMPAIGN] in_progress 0 -> 1`, `checkpoint/revert detected`, `purged N orphan bot bipeds` y `post-checkpoint purge finished`.

**2. Donantes también en "continuar":** además de `InitializeForNewMap`, el primer tick de campaña activo ejecuta una vez `Donor::ScanOnMapLoad()` + `Donor::InjectOnMapLoad()` (`g_donor_injected_for_map`) y escribe en `<dir EXE>\opence_boot.log` con `fflush` (`BootLogLine`): `[BOTS] donor pipeline: ScanOnMapLoad + InjectOnMapLoad (campaign tick)` y `[BOTS] donor pipeline: injected bipeds N, weapons M`. El escaneo de §103 sigue limitado a `*.yelo` (máx. 2, ≤24 MB) y T3 registra `[DONOR] external bitmaps/sounds: <ruta> (ok/missing …)` con los `bitmaps.map`/`sounds.map` usados (carpeta del `.yelo`, fallback `Documents\My Games\Halo SPV3\maps\`).

**Verificación:** `Release|Win32` con **0 errores** (`build_111_release.log`). `dinput8.dll` desplegado en `C:\HALOCE\dinput8.dll` con SHA-256 **`91643368A8E54AB7F1CFDA0463516ED1C33D0A5FA162737F037523D1BC85C9CD`**; backup `dinput8.dll.bak_20261206_231027`. `opence_bots_net.cpp` intacto.

## 105. Menú sin parpadeo, submenú Lua, cero bots desarmados y SPV3 prioritario

**`opence_bots_net.cpp` intacto; un solo ciclo limpio.**

1. **Menú F8 (`opence_bots_menu.cpp`):** `OverlayWndProc` responde `WM_ERASEBKGND` con `1` y `WM_PAINT` solo valida; `Draw()` pinta todo en un **`CreateCompatibleDC` + `CreateCompatibleBitmap`** del tamaño del cliente (fondo magenta = color key) y hace **un único `BitBlt`** → sin parpadeo. El overlay se mantiene con `SW_SHOWNOACTIVATE` mientras `g_open` y `GameWindow()` (`FindWindowA("Halo")` cacheado, oculto si `IsIconic`) existan, con `WS_EX_NOACTIVATE|TOPMOST|TOOLWINDOW` ⇒ visible en capturas aunque no tenga el foco; `SetWindowPos` solo si cambia el rectángulo.
2. **Submenú `Lua Scripts (N activos) >`:** `k_fixed_entries` pasa a 8 con `k_entry_scripts=7`; la fila única abre el submenú con **Enter/→**, lista los `.lua` con `[ON]/[OFF]`, alterna con **Enter/→/←/Espacio** y vuelve con **Backspace** o **`[ < Volver ]`**; `LineCount()` y `Activate()` ya no mezclan scripts en la lista principal.
3. **Cero desarmados (`opence_bots_module.cpp`):** `ChooseCampaignWeapon(slot, human, human_only)` filtra **armas humanas** (`assault rifle`, `shotgun`, `sniper`, `pistol`, `rocket`) cuando el biped contiene `marine`/`odst`, tanto para tags inyectados como del mapa (los Elite siguen con plasma/needler). En `CampaignControlTick`, si el unit no tiene ningún arma, se marca su biped como malo, se hace `object_delete`, se limpia `g_campaign_bot_units[slot]` y se programa respawn como **cyborg** en 10 ticks (el spawn ya usa AR/pistol por fallback).
4. **SPV3.3 prioritario (`opence_bots_donor.cpp` + módulo):** verificado `ScanOnMapLoad()` (solo `*.yelo`, ≤2, ≤24 MB) e `InjectOnMapLoad()` con `bitmaps.map`/`sounds.map` desde la carpeta del donante o `Documents\My Games\Halo SPV3\maps\` → pool `VirtualAlloc` de 24 MB y flag externo limpio. `opence_boot.log` añade ahora `[DONOR] registry biped '<path>' handle 0x… -> ChooseCampaignBiped` y la equivalente de weapons. `ChooseCampaignBiped`/`ChooseCampaignWeapon` anteponen los tags inyectados (`Donor::InjectedRegistry`) a los vanilla.
5. **Verificación:** `Release|Win32` con **0 errores** (`build_105_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`3FED4BFBF24551A9BF3EB9C85B5906286F889385E1176BAA657619239C5BEE01`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261206_233038`.
6. **Qué buscar en runtime:** menú F8 sin parpadeo y visible al tomar capturas; una sola fila `Lua Scripts (N activos) >` que abre el submenú; en campaña, ningún Marine/ODST con armas Covenant y ningún bot desarmado; `opence_boot.log` con `registry biped|weapon … -> ChooseCampaign…` si hay `.yelo` de SPV3.3 en `bots\donor_maps\`.

## 106. Menú sin morado, logs de donantes y anti-barrancos

1. **Menú F8 (`opence_bots_menu.cpp`):** se eliminó el `LWA_COLORKEY` magenta a pantalla completa. El panel tiene su **propia ventana popup opaca** (`g_menu_hwnd`, `WS_EX_NOACTIVATE|TOPMOST|TOOLWINDOW`, owner `halo_hwnd`) dimensionada **exactamente** al rectángulo del menú (`460 × (34+22*N)` en la origen del cliente +60,+60) con `SetWindowPos` solo si cambia; `Draw()` rellena el bitmap en memoria y hace un `BitBlt`, y solo repinta cuando cambia la firma (`MenuSignature`: selección, submenú y textos). Al cerrar F8 se oculta la ventana. La ventana grande de nametags/ESP conserva su color key (no afecta al menú).
2. **Donantes (`opence_bots_donor.cpp`):** `ScanOnMapLoad` escribe `[DONOR] candidate .yelo: <nombre>` (o `candidate skipped (not .yelo)`) por archivo; la inyección registra `[DONOR] registry biped/weapon '<path>' handle 0x… -> ChooseCampaign…` en `opence_boot.log` (con `fflush`). `IsInjectableBiped` ya no exige nombres vanilla: acepta **cualquier `bipd` no hostil** de un `.yelo` (SPV3.3 incluido), y `ChooseCampaignBiped/Weapon` anteponen esos handles al pool de campaña. La campaña vuelve a ejecutar `ScanOnMapLoad + InjectOnMapLoad` en el primer tick ("continuar campaña") y lo registra con `BootLogLine`.
3. **Anti-atascos (`opence_bots_module.cpp`, `CampaignControlTick`):** el strafe de 25 ticks solo se activa si el bot está a **≥11,5 u** del humano, **sin enemigo a <25 u** (combate activo) y con **suelo sólido**: raycast BSP desde `pz+0.6` hasta `pz−3.0` (`opence_bots_segment_clear` con el propio unit ignorado); si falta suelo o está en formación/combate, se descarta con `[CAMPAIGN] bot N stuck suppressed: formation/combat/ground`.
4. **Armado garantizado (`EnsureCampaignBots`):** contador `fresh_weapon_ticks[slot]=5` al spawnear; en los 5 ticks siguientes, si `weapon_object_indices[0]` está a NONE se re-ejecuta `GiveWeaponToUnit` con `ChooseCampaignWeapon` (human-only para marine/odst) o `FirstLoadedWeaponDefinition`, sin esperar al ciclo de reciclaje.
5. **Verificación:** `Release|Win32` con **0 errores** (`build_106b_release.log`, `exit=0`; primer intento `build_106_release.log` corregido: `distance` fuera de ámbito). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`21AA986FA70A15B15512EE1802A5489C16F344D771A15D65DD57E73304303D1C`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261206_235226`. `opence_bots_net.cpp` intacto.
6. **Qué buscar en runtime:** menú sin rectángulo morado; `opence_boot.log` con `candidate .yelo` e `injected … bipds` para los `.yelo` de SPV3.3 y bots de campaña con esos modelos; en barrancos aparecen `stuck suppressed` y no caídas.

## 107. DonorMapManager en `in_progress 0 -> 1`, guardia global anti-barrancos y log ligero

1. **Disparo real del donante (`opence_bots_module.cpp`):** el escaneo/inyección se fuerza en la transición **`game_in_progress 0 -> 1`** (punto real de carga de campaña, también en “continuar”), además del de `InitializeForNewMap` y del tick de campaña. `opence_boot.log` registra `donor pipeline: in_progress 0 -> 1, scanning <exe>\bots\donor_maps` e `injected bipeds N, weapons M`. El flag `g_donor_injected_for_map` ya no se pone en `true` si no se encontraron tags (`Donor::BipedCount()/WeaponCount()`), así que se reintenta en el siguiente tick. La ruta sigue siendo relativa al EXE (`GetModuleFileNameA`).
2. **Logs `[DONOR]` (`opence_bots_donor.cpp`):** cada archivo abierto se registra como `[DONOR] OPEN <ruta> (yelo …, magic …, N tags)` y cada tag inyectado como `[DONOR] registry biped|weap '<path>' handle 0x… -> ChooseCampaign…` (ahora hasta 64 por tipo, antes 8); el candidato rechazado por no ser `.yelo` también se registra.
3. **Guardia anti-barrancos global (`CampaignControlTick`):** antes de `DeliverControl` y de escribir los campos directos del datum, se proyecta la posición del bot **1,6 u** por su `object.transitional_velocity` (si es nula, por `object.forward`) y se lanza `opence_bots_segment_clear` hacia abajo **−2,5 u**. Sin impacto (`ground == 0`): `throttle.i = −0,3`, `throttle.j = 0`, y facing/aiming/looking apuntan de vuelta al humano (recorte del punto de formación).
4. **Log ligero:** eliminado el `CampaignLog("[CAMPAIGN] bot N stuck suppressed …")` que se disparaba cada tick cerca de un borde (la supresión sigue activa, solo deja de escribir).
5. **Verificación:** `Release|Win32` con **0 errores** (`build_107b_release.log`, `exit=0`; primer intento `build_107_release.log` corregido: `s_object_data` no tiene `velocity`, se usa `transitional_velocity`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`20D237B35FDEFAE5E15A9D51404A10652C51490C6F72E56CE121BC319B7F2D11`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_000510`. `opence_bots_net.cpp` intacto.
6. **Qué buscar en runtime:** al entrar en partida de campaña, `opence_boot.log` debe mostrar `in_progress 0 -> 1` + `[DONOR] OPEN spv3a50.yelo …` + los `registry biped/weapon`; cerca de barrancos los bots frenan y giran al humano sin spam de log.

## 108. DonorMapManager desde `Update()` + atasco en fila de aliados

1. **Disparo garantizado (`opence_bots_module.cpp`):** además del bloque `in_progress 0 -> 1` de `CampaignControlTick`, el primer `Update()` que ve `game_in_progress()==true` ejecuta `Donor::ScanOnMapLoad() + Donor::InjectOnMapLoad()` **antes** de `MayAct()`/`IsCampaignMap()` (con guarda de cliente remoto). `opence_boot.log`: `donor pipeline: Update in_progress 0 -> 1, scanning donor_maps` e `injected bipeds N, weapons M`.
2. **Ruta y verbose (`opence_bots_donor.cpp`):** `FolderPath`/`LogPath` usan `GetModuleFileNameA(g_hModule-equivalente, …)` (`GetModuleHandleA("dinput8.dll")` con fallback al proceso) ⇒ `<dir DLL>\bots\donor_maps\`. `ScanOnMapLoad` registra `[DONOR] scan dir: <ruta> (pattern …)`, `[DONOR] candidate .yelo: <nombre>`, y si `FindFirstFileA` devuelve `INVALID_HANDLE_VALUE` registra su `GetLastError()` y reintenta con `C:\HALOCE\bots\donor_maps\` (también logueado). `ScanFile` registra `[DONOR] OPEN <ruta> (…)`, y el registry imprime cada bipd/weap inyectado.
3. **Atasco en fila:** el detector de campaign ignora el "stuck" si otro bot aliado está a **< 2,5 u** y **delante** (`dot` positivo con `unit->object.forward`), es decir esperan turno en un pasillo; en ese caso solo reinicia el contador, sin `path dropped` ni strafe. Se mantiene la supresión por formación/combate y la guardia de suelo de §107.
4. **Verificación:** `Release|Win32` con **0 errores** (`build_108_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`CE14C1F79621B0C74F4C3F91F99F731197C3FD051CD3DB225C1BDBFA7D877781`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_002147`. `opence_bots_net.cpp` intacto.
5. **Qué buscar en runtime:** `opence_boot.log` debe contener `[DONOR] scan dir: C:\HALOCE\bots\donor_maps`, `candidate .yelo:` e `injected …`; en pasillos estrechos no deben aparecer `path dropped` cuando un aliado va delante.

## 109. `[DONOR]` en el log de campaña, validación de header `.yelo` y separación al spawnear

1. **Logger (`opence_bots_donor.cpp`):** `LogPath()` apunta ahora a **`<dir EXE>\opence_bots_campaign.log`** (el logger activo; `opence_boot.log` se cierra tras `initialized`). Todos los `[DONOR]` (scan dir, `FindFirstFileA`/`GetLastError`, `candidate`, `OPEN`, `header`, `found`, `pool available`, `registry biped/weapon`, datos externos) se escriben ahí con `fflush`.
2. **Header auditado (`halo-content-evolved-main\docs\custom_edition_caches.md` / `tag_bundle.c` / `tag_injector.c`):** el bundle guarda cada tag con punteros convertidos en offsets y datos crudos por rangos dedup; el importer copia el root + dependencias al tag heap, recalcula buffers de vértices y lee píxeles/muestras de `bitmaps.map`/`sounds.map`. Donor acepta ahora tres formas de cabecera con log explícito: `signature 0x%08X version 0x%08X yelo@70 0x%08X` — `'head'` + versión **0x261**, stock **0x07**, o **'yelo'**; offsets de tag data/índice se eligen según el layout, se registran los rangos y el motivo exacto de rechazo, más `[DONOR] pool available: N bipd / M weap roots -> ChooseCampaign*` para c10 (La Biblioteca).
3. **Separación al spawnear (`opence_bots_module.cpp`):** `TooCloseToAlliedBots()` descarta puntos de spawn a **< 2,2 u** de otro bot vivo; si ningún candidato sirve, se empuja el punto radialmente hasta 6 pasos de 0,6 u alejándose de los aliados, antes de escribir `placement.position`.
4. **Verificación:** `Release|Win32` con **0 errores** (`build_109_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`B079FD534D73DBA89B0B8E2AB1A0B586D0F306D18510934B1B4E4C9277579DB8`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_003606`. `opence_bots_net.cpp` intacto.
5. **Qué buscar en runtime:** en `C:\HALOCE\opence_bots_campaign.log` deben aparecer `[DONOR] header …`, `[DONOR] OPEN <spv3…>.yelo`, `found … bipds … weaps`, `pool available …` y los `registry …`; en c10 los bots spawnean separados, sin bola inmóvil.

## 110. `.yelo` de SPV3 (hasta 1 GB) sin cargar el archivo entero y punteros al pool

1. **Tope de tamaño (`opence_bots_donor.cpp`):** el rechazo `donor skipped (too large)` sube de 24 MB a **`1ULL << 30` (1024 MB)**, así entran `spv3a10.yelo` (~389–476 MB) y compañía.
2. **Lectura parcial:** `ReadRange` ya no usa `fopen/fread`: abre con `CreateFileA`, calcula el tamaño con `GetFileSizeEx`, posiciona con **`SetFilePointerEx`** y lee **solo el rango pedido** con `ReadFile` (header de `0x800` y bloque `tag_data_offset + tag_data_size`, con el tope de 128 MB de `k_max_tag_data_size`). Un `.yelo` de 476 MB nunca se copia entero a RAM.
3. **Punteros:** la inyección reubica los reflexivos/tagrefs internos con `delta = destino − origen` sobre el tag heap; los píxeles/muestras externos siguen yendo al pool `VirtualAlloc` de 24 MB, que ahora se registra como `[DONOR] external pool base %p size %lu (donor tag refs -> this pool)` y por recurso `[DONOR] bitmap|sound external data … -> pool %p`.
4. **Registro:** los inyectados se escriben como `[DONOR] registered bipd '<ruta>' handle 0x… -> ChooseCampaignBiped` y `[DONOR] registered weap …` (primeros **15** de cada tipo) en `opence_bots_campaign.log`.
5. **Verificación:** `Release|Win32` con **0 errores** (`build_110_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`075E431B2DD9B7E12679A1FA67531512DB85197463AAE5B7E00314E1864241AD`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_005343`. `opence_bots_net.cpp` intacto.
6. **Qué buscar en runtime:** `opence_bots_campaign.log` con `[DONOR] header` válido para los `.yelo` grandes (ya sin `too large`), `OPEN`, `found …` y los `registered bipd/weap`; en el juego, los modelos/armas de SPV3 en el pool de campaña.

## 111. Layout SPV3/Refinery de los `.yelo` (index_header_offset + model_data)

1. **Detección y offsets (`opence_bots_donor.cpp`):** `ScanFile` comprueba primero el layout SPV3: `header[0x10] = index_header_offset` y `header[0x14] = meta_data_length`; en `index_header_offset` lee `{ magic == 0x40440000, tag_count, model_data_offset, model_data_size }` y exige `model_data_offset + model_data_size == index_header_offset` y `index_header_offset + meta_data_length` dentro del archivo. Con eso fija `tag_data_offset = model_data_offset`, `tag_data_size = index_header_offset − model_data_offset`, `index_offset = index_header_offset`, `index_count = tag_count` y `instance_base = 0x10`; registra `[DONOR] SPV3 layout: index 0x… meta 0x… model 0x…+0x…==index, N tags`.
2. **Lectura:** el bloque contiguo `[model_data_offset, index_header_offset)` se lee en una sola pasada con `SetFilePointerEx` + `ReadFile` (sin cargar los 389–476 MB completos) y el pool de recursos externos sube a **256 MB** (`[DONOR] external pool base … size 268435456`).
3. **Punteros:** los internos se traducen con `0x40440000` (magic) al inicio del bloque leído y los externos al pool; los `mod2` clonados conservan sus referencias dentro del bloque (vértices/índices del model data), de modo que los modelos SPV3 renderizan desde el pool.
4. **Donantes:** el tope sube de **2 a 4** `.yelo` por sesión (spv3a10, spv3a50, spv3b30_evolved, spv3d30_evolved); `[DONOR] registered bipd '<path>' handle 0x…` y `registered weap …` (primeros 15 de cada tipo) quedan en `opence_bots_campaign.log`.
5. **Verificación:** `Release|Win32` con **0 errores** (`build_111_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`F0C446C053175FCB7EFF1A167A14A1D6A7E77A6F6E704590716B567739AA83CC`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_010853`. `opence_bots_net.cpp` intacto.
6. **Qué buscar:** `opence_bots_campaign.log` con `[DONOR] SPV3 layout: index 0x1B4B39AE …` para spv3a10, `registered bipd/weap` y sin rechazos por tamaño; en el juego los bipeds/armas de SPV3 con sus modelos completos.

## 112. El "bad ranges" ya no bloquea los `.yelo` de SPV3

1. **Detección antes de validar (`opence_bots_donor.cpp`):** el parser SPV3 prueba **ambos pares** `(0x10,0x14)` y `(0x14,0x10)` (los builds de Refinery escriben meta/index en orden distinto), lee el bloque en `index_header_offset` y exige `magic == 0x40440000`, `tag_count` válido y `model_data_offset + model_data_size == index_header_offset`. Si cualquiera de los dos pares resuelve, `spv3_detected = true`.
2. **Validación previa relajada:** el chequeo `bad ranges` solo se aplica a layouts desconocidos (`!spv3_detected`); con firma `yelo`/`0x261` y `header[0x10] > 0x800` ya no rechaza `data 00000800/011999AC, index 1B4B39AE/00000000`, sino que entra directo al parser SPV3. Solo se registra `[DONOR] <file>: yelo layout not resolved (meta/index pair)` si ningún par cuadra.
3. **Verificación:** `Release|Win32` con **0 errores** (`build_112_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`A1A638021F48FDDD565516EE47D670B307D3CBE29AFE35E2566650644C8D8D90`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_011803`. `opence_bots_net.cpp` intacto.
4. **Qué buscar en runtime:** `opence_bots_campaign.log` debe mostrar `[DONOR] SPV3 layout: index 0x1B4B39AE meta 0x011999AC model … == index, 5201 tags` y después `[DONOR] registered bipd/weap` con handles > 0; ya no debe aparecer `rejected … bad ranges` para los cuatro `.yelo`.

## 113. Offsets exactos de `s_tag_index` (Refinery) en el parser `.yelo`

1. **Lectura de `s_tag_index` (`opence_bots_donor.cpp`):** se mantiene `tag_index_offset = header[0x10]` y `meta_size = header[0x14]`, y el bloque de 0x40 bytes se interpreta con los offsets verificados: **+0x00 magic (0x40440000), +0x0C tag_count (5201..6046), +0x14 model_data_offset (p. ej. 424261894), +0x20 model_data_size (p. ej. 33652904), +0x24 'tags'**. La validación exige `model_data_offset + model_data_size == tag_index_offset`; `tag_data_offset = model_data_offset`, `tag_data_size = index − model`, `index_count = tag_count` e `instance_base = 0x28` (instancias tras la firma `'tags'`).
2. **Diagnóstico:** si un candidato falla se registra `[DONOR] index header @0x…: magic 0x… count … model 0x…+0x… sig 0x… (expected index)` con los valores leídos; sigue probándose el par alternativo `(0x14,0x10)` por si el build escribe meta/index al revés.
3. **Verificación:** `Release|Win32` con **0 errores** (`build_113_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`E54BED9D34186DBE404C2A6598395D0256F5C1580CC5B8348DE977D69496EDD7`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_012410`. `opence_bots_net.cpp` intacto.
4. **Qué buscar:** `opence_bots_campaign.log` con `[DONOR] SPV3 layout: … 5201/6046 tags` para los cuatro `.yelo`, seguido de `[DONOR] registered bipd/weap`; si un archivo no casa, la línea `index header @0x…` muestra exactamente qué campo falla.

## 114. `index_magic` 0x40440028 (index_array_pointer) aceptado en los `.yelo`

1. **Fix (`opence_bots_donor.cpp`):** en algunos builds de Refinery `s_tag_index+0x00` vale **0x40440028** (la dirección del array de instancias, base+0x28), no 0x40440000. El parser acepta ambos: `index_magic = (raw == 0x40440028) ? 0x40440000 : raw`, y la validación usa ese valor normalizado; la reubicación de punteros sigue usando 0x40440000 como base del tag data.
2. **Verificación:** `Release|Win32` con **0 errores** (`build_114_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`F603F7334367DFC59F82D7EF2C612C1B9EA23D3AE912B8138B2334EAE58D0402`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_013254`. `opence_bots_net.cpp` intacto.
3. **Qué buscar:** los cuatro `.yelo` deben pasar ahora `[DONOR] SPV3 layout: … 5201/6046 tags` y seguir con `[DONOR] registered bipd/weap`; ya no debe aparecer `index header @0x… magic 0x40440028 … (expected index)`.

## 115. Sin donantes en `ui.map`, nombres/dependencias reales y `bitmaps.map` (>2 GB)

1. **Guardia de menú (`opence_bots_donor.cpp` + `opence_bots_module.cpp`):** `DonorContextPlayable()` exige `cache_header.cache_type != 2` (main menu) y nombre distinto de `ui`; `ScanOnMapLoad`/`InjectOnMapLoad` salen con `[DONOR] scan|inject skipped: main menu / ui.map`. El `Update()` solo dispara con `in_progress` y **`DonorLocalUnitReady()`** (jugador local con `slave_unit_index` válido), así que en `ui.map` no se toca la tabla de tags.
2. **Nombres y dependencias:** en layout SPV3, `name_ptr` y `data_ptr` de `s_tag_instance` se traducen **restando 0x40440000** (primer intento) en vez del `map_magic`; se leen nombres reales (`cmt\characters\…`) y el walker clona sus dependencias (`mod2`, `coll`, `antr`, `hlmt`, `proj`, `effe`, `jpt!`, etc.). Los tags con nombre válido ya no salen como `root bipd '' deps 0`.
3. **`bitmaps.map` (>2 GB):** `ReadWholeFile` usa `CreateFileA` + `GetFileSizeEx` (64 bits) y lectura por bloques de 64 MB hasta 3 GB; `ResolveMapPath` prueba la carpeta del donante, `Documents\My Games\Halo SPV3\maps\`, `bots\donor_maps\` y `C:\HALOCE\maps\`.
4. **Verificación:** `Release|Win32` con **0 errores** (`build_115_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`AD4634D05FF37D550B7CA90B9E57A54D1A8E8648B8A8194584D2B3F6DE311D39`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_014659`. `opence_bots_net.cpp` intacto.
5. **Qué buscar:** `opence_bots_campaign.log` con `[DONOR] external bitmaps: … (ok, 2060… bytes)` y `root bipd 'cmt\…' deps >0` tras entrar en una campaña real; en el menú principal ya no aparece actividad `[DONOR]` ni congelación.

## 116. Recursos bajo demanda, sin `bad_alloc` de 2 GB (`0xE06D7363`)

1. **Nunca cargar `bitmaps.map`/`sounds.map` enteros (`opence_bots_donor.cpp`):** se eliminaron `g_bitmaps_data`/`g_sounds_data` y `ReadWholeFile`. Ahora `OpenResourceMap` abre ambos con `CreateFileA`, comprueba el tamaño con `GetFileSizeEx` (64 bits; bitmaps.map de 2,06 GB pasa) y deja los handles abiertos; `ExternalRead` copia **solo** el rango `[offset, offset+size)` de cada `bitm`/`snd!` directamente al pool con `SetFilePointerEx` + `ReadFile`. Nada de vectores de 2 GB/600 MB en Win32.
2. **Pool acotado:** `VirtualAlloc` baja a **32 MB** (`PoolAlloc` admite hasta 32 MB por bloque); si se llena, el tag se deja sin datos externos con log, no se reserva más.
3. **Blindaje:** máximo **2** `.yelo` por sesión (antes 4); `ScanFile` va dentro de `try { … } catch(std::bad_alloc&) { … } catch(...) { … }`; al terminar la inyección se libera el buffer de staging de cada `.yelo` (`swap` del vector) y se limpian `g_files/g_roots/g_root_deps`.
4. **Verificación:** `Release|Win32` con **0 errores** (`build_116_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`CB64C0C8861CC5B77850EC4BAD5DA0805B3B96D37854A92EF04EAD419C83C470`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_015705`. `opence_bots_net.cpp` intacto.
5. **Qué buscar:** `opence_bots_campaign.log` con `[DONOR] external bitmaps: … (ok, ~2 GB)` y `bitmap external data N bytes at … -> pool …` sin `bad_alloc`; Continue en c20 ya no debe cerrar el juego.

## 117. `meta_base = index_header_offset` y escaneo en cuanto carga un mapa jugable

1. **Base correcta (`opence_bots_donor.cpp`):** en SPV3 `0x40440000` corresponde a **`index_header_offset`**, no al inicio del bloque de model data. La traducción pasa a ser `meta_delta = index_header_offset − model_data_offset` y `offset = meta_delta + (ptr − 0x40440000)`; con eso `name_ptr`/`data_ptr` caen en la zona de metadatos de tags (nombres reales, dependencias > 0) en vez de en los vértices `mod2`.
2. **Disparo por mapa (`opence_bots_module.cpp`):** el `Update()` sigue `Cache::CacheFileGlobals()` y ejecuta `ScanOnMapLoad + InjectOnMapLoad` **una vez por mapa jugable** (`cache_type != 2`, nombre distinto de `ui`, y guarda de cliente remoto), sin exigir `DonorLocalUnitReady()`; así la cinemática de apertura de c20 ya dispara el pipeline. Log `donor pipeline: map '<name>' loaded…` y `injected bipeds/weapons`, con los `[DONOR] registered bipd/weap` (nombre+handle) en `opence_bots_campaign.log`.
3. **Verificación:** `Release|Win32` con **0 errores** (`build_117_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`798FA12FF029C18F16EC4AB2BC1C76AC309A95B98CB2492508BF8F3C2CE95C4B`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_020453`. `opence_bots_net.cpp` intacto.
4. **Qué buscar:** en c20 (cinemática incluida) debe salir `donor pipeline: map 'levels\c20\c20' loaded…`, seguido de `[DONOR] SPV3 layout …`, `root bipd 'cmt\…' deps >0` y `registered bipd/weap`; en `ui.map` sigue sin actividad.

## 118. Reset de donantes por checksum, fuego amigo estricto y F8 persistente

1. **Cambio de mapa (`opence_bots_donor.cpp`):** `ScanOnMapLoad` guarda `crc` + nombre del `cache_header` activo; si cambian (`ui` → `c20`), resetea el estado y vuelve a escanear/inyectar (`[DONOR] map changed -> '<name>' (checksum 0x…)`). `DonorContextPlayable` ya no se bloquea por `cache_type` cuando el nombre es de un mapa real: solo rechaza nombre vacío o `ui`. Repetir la misma pareja sin inyectados solo registra `already processed`.
2. **Fuego amigo (`opence_bots_module.cpp`, `CampaignControlTick`):** antes de `primary_trigger`, se proyecta el humano y todos los bots aliados sobre el segmento bot→objetivo; si alguno cae entre bot y enemigo con distancia perpendicular **< 1,1 u**, `allow_fire = false` y se aplica `throttle.j = ±0,8` para despejar el ángulo.
3. **Menú F8 (`opence_bots_menu.cpp`):** al pulsar F8 se recrea el popup si `!IsWindow(g_menu_hwnd)` y se fuerza `SetWindowPos(HWND_TOPMOST, …, SWP_SHOWWINDOW|SWP_NOACTIVATE)`, de modo que sobrevive a checkpoints/reverts/muerte.
4. **Verificación:** `Release|Win32` con **0 errores** (`build_118b_release.log`; primer intento `build_118_release.log` corregido: `crc`, no `checksum`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`AC4A4BCA539437F444B3129E9DC0880201C8B2FCC5F507787041D61BAE1CA549`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_021530`. `opence_bots_net.cpp` intacto.
5. **Qué buscar:** `opence_bots_campaign.log` con `[DONOR] map changed -> 'levels\c20\c20' (checksum 0x…)` tras el menú; los bots dejan de disparar cuando el humano/aliado cruza la línea; F8 reaparece top-most tras cargar checkpoint.

## 119. Donantes desde `EnsureCampaignBots`, arco abierto y corredor de fuego reducido

1. **Disparo en mapa jugable (`opence_bots_module.cpp`, `EnsureCampaignBots`):** la primera vez que hay `in_progress` + unidad local válida en cada mapa (nombre ≠ `ui`) se ejecutan `Donor::ScanOnMapLoad + InjectOnMapLoad`, con `CampaignLog("[DONOR] map changed -> '<name>'")` y `injected N bipds, M weapons`. Ya no depende de `Ui`/`Update` ni de la cinemática de apertura.
2. **Formación (`SpawnCampaignBotUnit`):** arco abierto detrás/flancos **6,5–12,0 u** (`depth = 6.5 + row*1.8`, `lateral = (column-2)*1.8`), separación mínima entre puntos **3,2 u** (`TooCloseToAlliedBots`) y empuje radial si no cabe.
3. **Separación activa (`CampaignControlTick`):** si un aliado está a **< 2,8 u**, `throttle.j = ±0,8` alejándose y `throttle.i *= 0,6`; evita la “manada”.
4. **Fuego amigo:** corredor reducido a **0,75 u** para el humano y **0,55 u** para otros bots solo si están a **< 3,0 u** del tirador; entre bots ya casi nunca se bloquean el disparo.
5. **Verificación:** `Release|Win32` con **0 errores** (`build_119_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`6419A68A9417035A225FB3FAEF2194F1E798406B981DE3B318E5EF57BDC33F7C`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_022247`. `opence_bots_net.cpp` intacto.
6. **Qué buscar:** al entrar a c20, `[DONOR] map changed -> 'levels\c20\c20'` + `injected` en el log de campaña; los Spartans salen en arco separados y disparan sin trabas.

## 120. Escaneo antes de inyectar y fireteams de dos en dos

1. **`InjectOnMapLoad` con carpeta vacía (`opence_bots_donor.cpp`):** si `g_files.empty()` (el escaneo de ui.map se saltó y nunca pobló la carpeta), se llama a `ScanOnMapLoad()` antes de inyectar (`[DONOR] inject: donor files empty, scanning folder first`) y, si aun así no hay roots, `[DONOR] inject skipped: no donor roots`; los roots se leen con `meta_delta = index − model` de §117 y los nombres reales salen en `registered bipd/weap`.
2. **Fireteams (`SpawnCampaignBotUnit`):** con `WantedBotCount() > 4`, los slots se agrupan de dos en dos: `pair_id = slot/2`, miembro A/B a **±1,8 u** y parejas escalonadas **3,6 u** (`lateral = (pair-1)*3.6 ± 1.8`, `depth = 6.5 + pair*1.8`). Con 4 o menos se mantiene el arco abierto de §119. Combate, anti-barrancos y corredor de fuego no cambian.
3. **Verificación:** `Release|Win32` con **0 errores** (`build_120_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`11617E2789A39404F4633660343F6A79986942CD295588B81CAADA4F1231A064`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_023146`. `opence_bots_net.cpp` intacto.
4. **Qué buscar:** en c20, tras `[DONOR] map changed` debe salir `inject: donor files empty, scanning folder first` seguido de `registered bipd/weap` y `injected N` > 0; con 5–15 bots se ven parejas separadas en escalón.

## 121. ui.map ya no envenena el escaneo y anillo táctico libre por bot

1. **Flag de escaneo (`opence_bots_donor.cpp`):** `ScanOnMapLoad` solo marca `last_checksum/last_name` **después** de leer `.yelo` (`g_files.size() > 0`) y tras pasar `DonorContextPlayable()`; `ui.map` (nombre `ui` o `levels\ui\ui`) sale antes de tocar el flag y un escaneo vacío registra `scan complete but no .yelo loaded; will retry`. Así c20 vuelve a escanear y `InjectOnMapLoad` ya no cae en `no donor roots`.
2. **Anillo táctico (`SpawnCampaignBotUnit`):** eliminadas las parejas de §120. Cada bot recibe su ángulo propio `2π*slot/total`, radio **3,5–8,5 u** (`3.5 + (slot%4)*5/3`) alrededor del jugador y separación mínima **3,0 u**; en combate puede perseguir su objetivo hasta **14 u** del humano (`human_distance > 14`), sin bloques entre aliados.
3. **Verificación:** `Release|Win32` con **0 errores** (`build_121_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`DDB971064C3628C0657227E3094E3F9FDC0D27F041DC25B99E63597CE9299CCC`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_024019`. `opence_bots_net.cpp` intacto.
4. **Qué buscar:** `[DONOR] map changed -> 'levels\c20\c20'` seguido de `registered bipd/weap` e `injected N` > 0; los bots se reparten en círculo (no pegados en parejas) y persiguen hasta 14 u del humano.

## 122. Pre-caché de `.yelo` al arranque y 4 roles por bot sin strafe robótico

1. **Fase 1 (`opence_bots_donor.cpp`):** nueva `Donor::PreloadDonorCache()` llamada desde `Initialize()`; con `g_preload_mode` lee los `.yelo` (máx. 2) en `g_files/g_roots` **sin tocar la tabla de tags** de `ui.map`. `ScanOnMapLoad`, si ya hay `g_files`, no vuelve a leer los archivos (`using preloaded N donor file(s)`).
2. **Fase 2:** `InjectOnMapLoad` vuelca los roots pre-cacheados al primer mapa jugable (`cache_type != 2`, nombre ≠ `ui`), con `[DONOR] registered bipd/weap` en `opence_bots_campaign.log`.
3. **Roles (`CampaignControlTick`):** cuatro destinos independientes por `slot % 4` — 0 Vanguardia +4,5 u delante, 1 Flanco Izq −5,5 u, 2 Flanco Der +5,5 u, 3 Retaguardia −7,0 u (los duplicados escalonan 2 u). El strafe lateral por separación solo se aplica **en combate** (`best_distance < 25`), fuera de combate caminan recto.
4. **Rescate en anillo:** un bot a **> 38 u** se teletransporta a un punto pseudoaleatorio de **4,5–7,5 u** alrededor del humano (8 intentos con `segment_clear`), nunca al centro ni a una línea fija.
5. **Verificación:** `Release|Win32` con **0 errores** (`build_122_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`CB33F8E737492A205CEB72C12BAF21F308801621BEF209767A70F3B5F9749741`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_025154`. `opence_bots_net.cpp` intacto.
6. **Qué buscar:** al arrancar, `[DONOR] preload: reading donor_maps` en el log de campaña; al entrar a c20, inyección instantánea sin releer `.yelo`; los bots caminan recto en formación (vanguardia/flancos/retaguardia) y reaparecen en anillo al quedar a más de 38 u.

## 123. Movimiento/combate definitivo (auditoría de `source\ai\`)

Auditado `path_obstacle_avoidance.c` (píldora 2D + puntos de giro), `path_smoothing.c` (tangentes) y `actor_type_marine.c`/`action_fight.c` (avance al objetivo con distancia de tiro). Cambios en `opence_bots_module.cpp`:

1. **Sin baile de separación:** la repulsión entre aliados ya no escribe `throttle.j` ni recorta el avance; se suma como vector suave (`throttle.j += away*0,35`) y `throttle.i` nunca baja de 0,4 (estilo *steering* de `path_obstacle_avoidance.c`). Fuera de combate no hay corrección lateral.
2. **Atasco real:** el detector exige **< 0,25 u en 30 ticks**, sin aliado en fila delante, **sin enemigo visible** (`best_distance >= 25`) y suelo sólido; aplica **un único giro de evasión** de 15 ticks (dirección fijada una vez, sin alternancia).
3. **Agresividad:** con un enemigo visible a **< 30 u** todos los bots fuerzan `throttle.i >= 0,8` hacia él y se detienen a **3,5 u** (no se pegan ni se estorban); las ráfagas siguen siendo las de §63.
4. **Verificación:** `Release|Win32` con **0 errores** (`build_123_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`0A3657878CF2A0EF26D7DE7D23190B5D0004EA4C70DBCB9AAFABEF8501C9C96F`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_030338`. `opence_bots_net.cpp` intacto.
5. **Qué buscar:** los bots ya no se mecen de lado a lado al caminar ni cuando hay aliados cerca; ante enemigos < 30 u avanzan decididos y frenan a ~3,5 u disparando ráfagas.

## 123 bis. Nombres/deps de `s_tag_instance` y buffers de donantes vivos hasta inyectar

1. **Traducción con respaldo (`opence_bots_donor.cpp`):** en SPV3 el `s_tag_instance` (32 B en `index_header_offset + 0x28`) se lee con group +0x00, handle +0x0C, name_ptr +0x10, data_ptr +0x14. `translate()` prueba cuatro bases — `meta_delta + (ptr−0x40440000)`, `meta_delta + (ptr−0x40440028)`, `ptr−model_offset` y `ptr` directo — y usa la primera que cae dentro del bloque; las 3 primeras instancias se loguean (`inst 0 group … name 0x…->off data 0x…->off`) para ver los punteros crudos.
2. **Buffers vivos:** `InjectOnMapLoad` ya **no** libera `g_files/g_roots/g_root_deps` al terminar (un segundo Inject tras `map changed` encontraba 0 tags); se liberan en `DisposeExternalPool` (cambio/descarga de mapa). Cada root loguea `inject root '<name>' group … deps …` y el motivo de descarte (`file index out of range`, `no copyable tags`).
3. **Registro:** `ChooseCampaignBiped`/`ChooseCampaignWeapon` escriben `[DONOR] ChooseCampaignBiped|Weapon candidate handle 0x…` al usar un tag inyectado, probando que el pool de campaña lo consume.
4. **Verificación:** `Release|Win32` con **0 errores** (`build_124_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`D855F6D730AD6B36825468B39D22B920CA5CC5C468097F2BA14396F0BC2F75C5`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_031149`. `opence_bots_net.cpp` intacto.
5. **Qué buscar:** `root bipd '<nombre real de SPV3>' deps > 0`, `inject root …` sin descartes y `injected N bipds`/`ChooseCampaignBiped candidate handle …` en c20.

## 124. El bloque de punteros SPV3 incluye el meta (52 MB) y `translate()` real

1. **Tamaño del bloque (`opence_bots_donor.cpp`):** `tag_data_size` pasa de `index − model` (33 652 904 B) a **`model_data_size + meta_data_length`** = **52 107 860 B** para spv3a10, que es el bloque real que abarca `[model_data_offset, index_header_offset + meta)`; con el tope de 128 MB. Así `translate()` ya puede resolver los punteros que caían en `33 819 312` (antes fuera de rango y devolvía `size+1`).
2. **`translate()`:** para `ptr >= 0x40440000` calcula `off = (size_t)meta_delta + (size_t)(ptr − 0x40440000)` (`meta_delta = index − model`) y valida `off < tag_data.size()`; mantiene los respaldos `ptr−0x40440028`, `ptr−model_offset` y `ptr` para builds con otra base. El log de `inst 0` debe mostrar `scenarios\…` y los roots `bipd` nombres reales con `deps > 0`.
3. **Inyección/registro:** `InjectOnMapLoad` sigue volcando los `bipd`/`weap` de SPV3 al mapa activo y `ChooseCampaignBiped/Weapon` los anteponen (con `candidate handle 0x…`); `opence_bots_net.cpp` intacto.
4. **Verificación:** `Release|Win32` con **0 errores** (`build_125_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`C30167DC966A27D59A379E011E6CA1B6D10ED6FF126FE4160607C1E2227D0608`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_074928`.
5. **Qué buscar:** `[DONOR] SPV3 layout … model 0x…+0x…==index` con `52 107 860` bytes, `inst 0 … scnr`, `root bipd 'cmt\…' deps > 0`, `injected N bipds, M weapons` > 0 y los `ChooseCampaign* candidate handle`.

## 125. Dependencias `s_tag_reference` y armas no equipables

1. **Walker de referencias (`opence_bots_donor.cpp`):** además del par `{group, handle}`, `CountDependencies` escanea la forma de 16 bytes `{group_tag, name_ptr, name_len, datum_handle}` (con `name_ptr` dentro de `0x40440000..+size`, `name_len <= 512` y handle válido también en +8 como respaldo), así los `bipd`/`weap` de SPV3 arrastran `hlmt`, `mod2`, `coll`, `antr`, `proj`, `effe`, `jpt!` (deja de salir `deps 0/1`). Los `t_tag_block` `{count, address>=0x40440000, definition}` ya se reubican por la rama `{count, pointer}` del fixup (delta al destino).
2. **Filtro de armas (`opence_bots_module.cpp`):** `IsEquippableWeaponName()` excluye `cheat`, `crash`, `grenade`, `ball`, `flag`, `bomb`, `turret`, `shade` y `cannon`; las inyectadas solo entran si son `rifle/pistol/carbine/needler/smg/shotgun/br/dmr`, y `ChooseCampaignWeapon` loguea el nombre elegido.
3. **Verificación:** `Release|Win32` con **0 errores** (`build_126_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`75EBC8D3DEF3868916F2FF7E2C77693D2720E85D6907C2AE24B2B25CF14ACE58`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_075549`. `opence_bots_net.cpp` intacto.
4. **Qué buscar:** `root bipd 'cmt\characters\spv3\…' deps > 1`, `injected 62 bipds, 109 weapons` y `ChooseCampaignWeapon … 'assault rifle'`; si el crash `0x4F905A` persiste, la siguiente tanda debe clonar el grafo completo con esquema por grupo (los reflexivos de structs anidados aún se recorren heurísticamente).

## 126. Recorrido recursivo de `s_tag_reference` y descarte de roots incompletos

1. **Walker (`opence_bots_donor.cpp`):** la forma de 16 B `{group, name_ptr, name_len, handle}` exige ahora `group` conocido, `name_ptr` en `0x40440000..+size`, `name_len <= 512`, `index < tag_count` y **`(handle >> 16) != 0`** (con respaldo en +8); recorre `hlmt, mod2, coll, antr, phys, bitm, snd!, proj, effe, jpt!, shdr/soso/senv, pctl, part, cont, ligh` de forma transitiva.
2. **Reescritura en el clon:** un segundo pase sobre cada tag copiado localiza cada `s_tag_reference` de 16 B y escribe en **+12** el nuevo handle (`old_handle → new_handle` desde `dest_map`), preservando el salt; los `{count, pointer}` siguen reubicándose con el delta. Así `hlmt/mod2/coll/antr/phys` ya no apuntan a índices del `.yelo` que en c20 son otro tipo (causa del `0x005CDD11` en `object_new`).
3. **Descarte:** un root con `deps < 2` no se clona ni se registra (`inject root skipped: incomplete (deps N < 2)`), de modo que `ChooseCampaignBiped` nunca elige un biped SPV3 incompleto.
4. **Verificación:** `Release|Win32` con **0 errores** (`build_127_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`C472391A2E2436C74B5EB1C3C5EA28E899DBA9AE3D0F2156C89A45268A13BD7A`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_080131`. `opence_bots_net.cpp` intacto.
5. **Qué buscar:** `inject root … deps > 1` (los incompletos ya no entran), `injected N bipds` sin el crash de `object_new` al spawnear bot 2, y `ChooseCampaignBiped candidate handle …` con el biped SPV3 completo.

## 127. Sub-referencias con `name_ptr == 0` y filtro de bipeds jugables

1. **Walker relajado (`opence_bots_donor.cpp`):** una `s_tag_reference` de 16 B se acepta si `+0` es un grupo conocido, `+12` un handle válido (`index < tag_count`, `(handle>>16) != 0`) y `+4/+8` son **ambos 0** (forma que deja OS_Tool) **o** un puntero/longitud válidos (`name_ptr` dentro de `0x40440000..+size`, `name_len <= 512`). Igual relajación en el pase de reescritura del clon (+12). Con esto los roots SPV3 vuelven a tener `deps > 1` y dejan de descartarse por `deps < 2`.
2. **Bipeds jugables:** `IsInjectableBiped` solo acepta paths con `spartan`, `cyborg`, `marine`, `odst` o `elite`, y excluye `flood`, `grunt`, `jackal`, `hunter`, `sentinel`, `monitor`, `pilot` y `dead`.
3. **Verificación:** `Release|Win32` con **0 errores** (`build_128_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`A21DB1FBB0CF29F5D0C1EA69E6065BC025B517B5A9BEA05BF49EDE8C3651D752`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_080902`. `opence_bots_net.cpp` intacto.
4. **Qué buscar:** `injected N bipds, M weapons` con N/M > 0 otra vez, `inject root … deps > 1`, y `ChooseCampaignBiped candidate handle …` de un path `cmt\characters\…` sin crash en `object_new`.

## 128. Tamaño fijo de `bipd`/`weap`, grupos completos y refs de `elite_combat_ultra`

1. **Escaneo de tamaño real (`opence_bots_donor.cpp`):** el walker ya no corta en el siguiente `data_offset` (que en SPV3 no es un tamaño): tras el límite de 8 MB se fuerza un mínimo por grupo — **bipd 0x4F4**, **weap 0x508**, hlmt 0x200, actv/actr 0x400 — de modo que el struct completo y sus referencias internas entran en el BFS; los `t_tag_block {count, address>=0x40440000}` se siguen reubicando/leyendo por la rama `{count,pointer}`.
2. **Grupos conocidos:** la tabla incluye ya `hlmt`, `soso`, `schi`, `scex`, `sgla`, `smet`, `spla`, `swat`, `part`, `cont`, `ligh` además de los previos; el `group_tag` se compara como DWORD little-endian igual que `inst 0` (`0x73636E72` = `'scnr'`).
3. **Diagnóstico:** al recorrer un root cuyo nombre contiene `elite_combat_ultra` se loguean sus **5 primeras** `s_tag_reference` (`ref group 0x… handle 0x… -> inst N`), para verificar `deps >= 5` antes de inyectar.
4. **Verificación:** `Release|Win32` con **0 errores** (`build_129_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`D1C6EB1A77A64E52A3017910ED79BF3DB894F1341A58969810DEE4167DA65AA7`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_081406`. `opence_bots_net.cpp` intacto.
5. **Qué buscar:** `root bipd '…elite_combat_ultra' deps >= 5`, cinco líneas `[DONOR]   ref group …` y `injected N bipds, M weapons` > 0.

## 129. Volcado crudo de `elite_combat_ultra` y doble endianness en `group_tag`

1. **Dump (`opence_bots_donor.cpp`):** al leer un root cuyo nombre contiene `elite_combat_ultra` se escriben en `opence_bots_campaign.log` los primeros **96 DWORD (0x00–0x17C)** de su `data` como `[DONOR] dump +0x%03lX: %08X %08X %08X %08X`, para ver exactamente dónde viven las referencias aunque el walker no las reconozca.
2. **Endianness:** `IsKnownGroup` acepta el DWORD tal cual **y** su `SwapGroup` (`'mod2'` y `'2dom'`), y `CanonicalGroup` normaliza las comparaciones de grupo en el walker y en la reescritura del clon; `IsSkippedGroup` comprueba ambas órdenes. El barrido sigue a paso de 4 bytes por todo el bloque forzado (0x4F4 bipd / 0x508 weap) y por los arrays de sus `t_tag_block`.
3. **Verificación:** `Release|Win32` con **0 errores** (`build_130_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`C0250E8BDC23007A7A7F50192EA5F5B6FDCAE34301CEE4ED39F41B5EC0B1A392`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_083254`. `opence_bots_net.cpp` intacto.
4. **Qué buscar:** 24 líneas `[DONOR] dump +0x…` para `elite_combat_ultra`, seguidas de `ref group …` (o del dump que permita ver el formato real de sus referencias).

## 130. `name_ptr != 0` con `name_len == 0` es una referencia válida

1. **Walker (`opence_bots_donor.cpp`):** el dump de §129 mostró `mod2/antr/coll` con `name_ptr = 0x4046xxxx` y `name_len = 0`; el criterio pasa a **`name_len <= 512` y, solo si `name_len != 0`, validar `name_ptr`** (con `name_len == 0` el puntero no se examina). Igual en la reescritura del clon (+12).
2. **Dump eliminado:** ya no se escriben los 24 `[DONOR] dump` de `elite_combat_ultra`; queda solo el log de sus 5 primeras refs (`ref group … handle … -> inst N`).
3. **Verificación:** `Release|Win32` con **0 errores** (`build_131_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`D380CBEE423085C30533A31BB6BC0A4E87AD5A9AD76840E9D8802B18BCDF52EB`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_084027`. `opence_bots_net.cpp` intacto.
4. **Qué buscar:** `root bipd '…elite_combat_ultra' deps >= 5` con sus 5 `ref group …`, y `injected N bipds, M weapons` > 0.

## 131. Diagnóstico exacto de por qué se descarta `+0x028` en `elite_combat_ultra`

1. **Walker/SQL (`opence_bots_donor.cpp`):** se revisaron los cuatro puntos (walker de dependencias, reescritura del clon y las dos ramas de `InjectOnMapLoad`); `name_len == 0` ya no valida `name_ptr`, el handle se acepta si `index < tag_count` y `(handle>>16) != 0`, y los grupos se comparan en forma canónica (ambos endianness). Para `0x6D6F6432 / 0x40469FD1 / 0 / 0xE1D70063` (índice 0x63 < 5201) la referencia debe pasar.
2. **Log de descarte:** con `g_debug_refs` armado para `elite_combat_ultra`, cada referencia candidata imprime `refcheck +0x… group … name … len … handle … idx … count … known/skip` y, si se descarta, `ref dropped +0x…: handle out of range` o `target N group X != Y or seen`. El siguiente log dirá exactamente qué filtro la tumba (o si el walker ni llega a `start`).
3. **Verificación:** `Release|Win32` con **0 errores** (`build_132_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`2EB27312D143D8C953EEDCCC20684C7CA66E7B77C23C2C141C07BB22ABE62400`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_084625`. `opence_bots_net.cpp` intacto.
4. **Qué buscar:** `[DONOR] refcheck +0x028 group 6D6F6432 … handle E1D70063 idx 99 count 5201 known 1 skip 0` y la línea `ref dropped …` que indique el motivo si aún no entra.

## 132. Los datum handles son sin signo (`0xE1D70063` ya no es "out of range")

1. **Causa:** `ValidHandle(long)` hacía `if(handle < 0) return false;`; el handle de `mod2` en `elite_combat_ultra` es **0xE1D70063**, con el bit 31 puesto, y se rechazaba como negativo aunque el índice `0x0063 (99) < 5201`.
2. **Fix (`opence_bots_donor.cpp`):** la firma pasa a `ValidHandle(unsigned long)` y valida `handle != 0 && handle != 0xFFFFFFFF && (handle & 0xFFFF) < tag_count`. En el walker de 16 B además se exige `instances[handle & 0xFFFF].handle == handle` (mismo salt); el log de descarte imprime índice y handle del instance. El resto de llamadas (8 B, reescritura) usan la misma comprobación sin signo.
3. **Verificación:** `Release|Win32` con **0 errores** (`build_133_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`B95F275CF4ABD2C689A1318D9F8E9973014DAC8A5A7E817AC37EE88AF5826D61`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_085121`. `opence_bots_net.cpp` intacto.
4. **Qué buscar:** `root bipd '…elite_combat_ultra' deps >= 5` con `ref group 0x6D6F6432 handle 0xE1D70063 -> inst 99`, y `injected N bipds, M weapons` > 0.

## 133. Selección acotada (6 bipeds, 6 armas) y margen de 512 slots

1. **Selección (`opence_bots_donor.cpp`):** antes del bucle de inyección se eligen como máximo **6 biped** distintos (2 `spartan/cyborg`, 2 `marine/odst`, 2 `elite`) y **6 `weap`** distintas, sin repetir path entre spv3a10/spv3a50; el resto de los 79+158 roots se ignora (`inject selection: N roots …`). Los roots con `deps < 2` siguen descartándose.
2. **Margen de tabla:** antes de asignar índices se exige `index->count + todo.size() + 512 <= k_maximum_simultaneous_tag_instances_upgrade`; si no, `[DONOR] tag table margin reached (…)` y se detiene la inyección sin tocar más tags (causa del `0x004D3A3A` por >15.000 sub-tags).
3. **Verificación:** `Release|Win32` con **0 errores** (`build_134_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`74E288950C5263F07968477D372A6EE41B198A528EA5BC271228F1CE1AF00533`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_085452`. `opence_bots_net.cpp` intacto.
4. **Qué buscar:** `inject selection: 12 roots (spartan 2, marine 2, elite 2, weapon 6)`, `injected 6 bipds, 6 weapons`, sin `tag table margin reached` ni crash al cargar c20.

## 134. Aislamiento del post-procesador `0x00504CBE`: sin `mod2` clonados y 2+2

1. **Causa:** los `mod2` copiados conservan `vertex_offset`/`index_offset` relativos al `model_data` de spv3a10; al cargar c20 el post-procesador del motor (0x504CBE) los resuelve contra el `model_data` de c20 y lee fuera de rango (auditado `tag_bundle.c`: el bundle real reubica los buffers de vértices; nuestro T2 no los reconstruye).
2. **Mitigación (`opence_bots_donor.cpp`):** en esta pasada de aislamiento **no se clona ningún `mod2`/`mode`**; toda `s_tag_reference` a `mod2`/`mode` se reescribe a **NONE** (16 B en +12 y par de 8 B en +4), de modo que el engine no procesa geometría donante. Los bipeds inyectados quedan sin modelo visible, pero el mapa carga sin crash.
3. **Selección mínima:** 1 Elite + 1 Spartan/Marine (máx. 2 `bipd`) y **2 `weap`** (`inject selection: …`); cada paso sigue logueándose con `fflush` en `opence_bots_campaign.log`.
4. **Verificación:** `Release|Win32` con **0 errores** (`build_135_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`3170F22B20E044CD3C69136D13AF24A3C246636C7D84FC0366E3EB50C6D79ECD`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_091815`. `opence_bots_net.cpp` intacto.
5. **Siguiente paso real:** reconstruir los buffers `mod2` (vértices + strips) en un pool propio y apuntar ahí los offsets, como hace `tag_bundle_load_tags`; mientras tanto el spawn SPV3 es invisible pero jugable.

## 135. Detección de `.tagpack`; auditoría de `mod2` (clonación real pendiente)

1. **Auditoría (`halo-content-evolved-main\port\linux\game\tag_bundle.c`):** un `mod2` guarda en cada `gbxmodel_geometry_part` (0x84 B) `strip_triangle_count +0x48`, `strip_offset +0x4C`, `vertex_count +0x58`, `vertex_offset +0x64`; los offsets son **relativos al `model_data` del mapa** (`GBXMODEL_VERTEX_BYTES 0x44`, índices de 2 B). OpenCE los reconstruye en su propio `model_data` al cargar el bundle.
2. **Estado en nuestro DLL:** el `mod2` sigue sin clonarse (por eso el spawn de `biped_tag 2251` cae en `0x004FBDB9` con el modelo en NONE). Se añadió la **detección de `.tagpack`** en `donor_maps` (header `rpak` v2: magic, format, map count) con log `[DONOR] tagpack …`; la expansión de esos paquetes queda pendiente porque usa el formato de bundles de OpenCE, no el walker `.yelo`.
3. **Verificación:** `Release|Win32` con **0 errores** (`build_136_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`F44A3CBA69ADF58F2A50A5FFB5CB82483791D8DEB18F587AEAA65888AD01C41A`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_092427`. `opence_bots_net.cpp` intacto.
4. **Qué buscar:** `[DONOR] tagpack <nombre>: magic 0x7270616B …` al haber `.tagpack`; el spawn SPV3 sigue pendiente hasta reconstruir los buffers `mod2` (próxima tanda: copiar vértices/strips al pool y reescribir +0x4C/+0x64 a los nuevos offsets del `model_data` del mapa, o precargar un bundle ya relocalizado).

## 136. `mod2` clonado con geometría neutralizada (sin NONE) y `.tagpack` detectado

1. **Geometrías (`opence_bots_donor.cpp`):** `mod2` vuelve a clonarse (ya no se reescribe a NONE). Tras copiar el tag se recorre `geometries` (+0xD0, 0x30 B)→`parts` (+0x24, 0x84 B) y se ponen a cero `strip_triangle_count +0x48`, `strip_offset +0x4C`, `vertex_count +0x58` y `vertex_offset +0x64` (`NeutralizeMod2`). El mapa carga y el biped existe sin que `0x00504CBE` lea offsets del `model_data` de SPV3; el modelo se dibuja sin geometría visible.
2. **Pendiente real:** reconstruir los buffers (vértices 0x44 B + strips 2 B) en el pool y reescribir esos cuatro campos a offsets del `model_data` del mapa (o precargar un bundle relocalizado). Sin una API de asignación del `model_data` de CE 1.10 no se puede apuntar a nuestro pool sin que el motor sume su base.
3. **`.tagpack`:** se detecta el header `rpak` v2 (magic/format/maps) y se loguea; la expansión completa de bundles de OpenCE queda como trabajo aparte (formato `tag_bundle.c`).
4. **Verificación:** `Release|Win32` con **0 errores** (`build_137_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`923667182BF4D2A8C5128FC4E00F615EF6539FD15BD598D945C6D717D358AEEE`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_092654`. `opence_bots_net.cpp` intacto.
5. **Qué buscar:** `injected N bipds` (incluye mod2 clonado), spawn sin crash en `0x004FBDB9`, biped presente sin geometría visible; `.tagpack` logueado.

## 137. Reubicación recursiva de `t_tag_block` (hasta 8 niveles)

1. **`RelocateTagBlocksRecursive` (`opence_bots_donor.cpp`):** sobre cada tag clonado (root `bipd`/`weap` y todos sus hijos `mod2/antr/coll/phys/bitm/snd!/proj/effe/jpt!`) recorre los triples `{count, address, def}` a paso 4 y **reubica toda `address` que caiga en el rango del tag donante** con `delta = destino − donante`; las que ya apuntan dentro del tag clonado se dejan. Repite hasta punto fijo (8 pasadas), de modo que los bloques de 2.º y 3.er nivel (geometrías→partes→vértices, reflexivos de `antr/coll/phys`) dejan de apuntar a `0x4044xxxx`.
2. **`mod2`:** se mantiene el clonado y `NeutralizeMod2` (geometría sin contar) para que el post-procesador no siga offsets del `model_data` de SPV3; la reconstrucción real de vértices/strips sigue pendiente de una asignación del `model_data` de CE (o del hook al post-proceso).
3. **Verificación:** `Release|Win32` con **0 errores** (`build_138_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`C2918624A912E847ED87DF6F256E730E89E942F663393290B79F2F3634F20F95`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_093129`. `opence_bots_net.cpp` intacto.
4. **Qué buscar:** spawn de bot 2 sin `0x004FBDB9` (los bloques anidados ya no apuntan al `.yelo`); el modelo SPV3 sigue sin geometría visible hasta completar la reconstrucción.

## 138. Desensamblado de `0x004FBDB9` y retirada temporal de los bipeds SPV3

1. **Inspección del ejecutable:** en `haloce.exe` (VA `0x004FBDB9`, offset `0xFBDB9`) la instrucción es `66 8B 08` (`mov cx,[eax]`) tras `lea eax,[ecx+eax*4]`, con `eax = [esi+4] + index*0x14`: el motor indexa un array de 0x14 B (nodos/regiones del modelo) con una base que, para un `mod2` clonado, no existe en c20. Vaciarlo (`NeutralizeMod2`) también deja ese array inválido: por eso `object_new(2251)` cae siempre ahí.
2. **Retirada temporal (`opence_bots_donor.cpp`):** mientras no se reconstruyan los buffers `mod2` (vértices 0x44 B + strips + nodos/regiones con el método de `tag_bundle.c`), **no se inyecta ningún `bipd` SPV3** (`[DONOR] bipd root … skipped: mod2 rebuild pending`); se siguen inyectando las 2 `weap`. Los bots de campaña vuelven a ser nativos (sin crash) y el pipeline queda listo para reactivar bipeds en cuanto exista la reconstrucción real.
3. **`tag_instances`:** se sigue usando el puntero global del motor (`TagGroups::Instances()`/`Index()`), que es el mismo que ve `object_new`; el problema no era ese puntero sino la geometría clonada.
4. **Verificación:** `Release|Win32` con **0 errores** (`build_139_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`75E0094A8BC1B9D3A4F65FEFC0DDA48928A0799E4904A6C691F6D6C47AE0F857`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_093534`. `opence_bots_net.cpp` intacto.
5. **Qué buscar:** `injected 0 bipds, 2 weapons`, ningún `biped root` registrado y spawns nativos sin `0x004FBDB9`; la línea `bipd root … skipped: mod2 rebuild pending` confirma la retirada deliberada.

## 139. `tag_index->count` restaurado antes de descargar el mapa

1. **Crash al salir (`0x0044388C`):** el dispose de tags del motor recorre `tag_index->count`; como apuntaba a los slots inyectados (cuyo pool/memoria se liberaba) al hacer quit, leía fuera de rango. Se guarda `g_original_tag_count` la primera vez que `InjectOnMapLoad` va a añadir slots y, en `Donor::DisposeExternalPool` (llamado en `DisposeFromOldMap` y ahora también en `Dispose` del módulo/DLL unload), se hace `tag_index->count = g_original_tag_count` **antes** de liberar el `VirtualAlloc` y los buffers de staging.
2. **Log:** `[DONOR] restoring tag_index->count N -> M before unload`.
3. **`mod2` 3D:** sigue pendiente la reconstrucción real de markers/nodes/regions/geometries + vértices 0x44 B e índices 2 B en el `model_data` del motor (no hay API de asignación de ese buffer en CE 1.10; hacerlo requiere el hook al post-proceso `0x00504CBE` o replicar el loader de `tag_bundle.c`); por eso los `bipd` SPV3 siguen desactivados y los bots son nativos.
4. **Verificación:** `Release|Win32` con **0 errores** (`build_140_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`AEB44F01088F4FF8A16F98E574F395CE50CFE4CBEDB54CFC0E551DAE7C0EFE7E`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_094123`. `opence_bots_net.cpp` intacto.
5. **Qué buscar:** al hacer quit/cambiar mapa, la línea `restoring tag_index->count …` y **sin** crash en `0x0044388C`; las 2 armas inyectadas siguen funcionando mientras el mapa está activo.

## 140. Auditoría del loader `mod2` de `tag_bundle.c` — por qué no es portable tal cual

1. **Mecanismo de OpenCE (`port\linux\game\tag_bundle.c`):** `bundle_gbxmodel_part` reemplaza `part->vertex_offset` (+0x64) y `part->strip_offset` (+0x4C) por **offsets dentro de la sección file-data del bundle**, y `load_gbxmodel_part` copia esos rangos al *load buffer* de OpenCE en el mismo orden; los offsets quedan relativos a un **arena de model-data que OpenCE posee y coloca él mismo** al cargar el mapa (markers +0xB8, nodes +0xC4, regions +0xD0, geometries +0xDC, parts 0x84 B, vértice 0x44 B, índice 2 B).
2. **Por qué no sirve en CE 1.10:** el `model_data` de `haloce.exe` es un arena **propiedad del motor**, dimensionada por c20 al cargar; un DLL no puede anexarle bytes ni cambiar su base. `0x504CBE` no es el post-procesador sino una instrucción (`mov eax,[ecx]`) dentro de un accesor con stride 0x14, y mover los offsets al pool haría que el motor sume *su* base (lectura fuera de rango).
3. **Conclusión/estado:** se mantiene `NeutralizeMod2` + `bipd` SPV3 desactivados (`bipd root … skipped: mod2 rebuild pending`) y los bots nativos; el log nuevo `[DONOR] mod2: engine model_data arena is not appendable here; bipeds stay native` deja constancia. Un loader 3D real exige **enganchar el cargador de modelos del motor** (desensamblar y hookear la ruta de carga de `mod2` antes del post-proceso), un ciclo de RE dedicado.
4. **Verificación:** `Release|Win32` con **0 errores** (`build_141_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`CEA074461B490E2B1C7737BCE7C5F3468CECDBDF8B547F6110CB827520F29241`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_094359`. `opence_bots_net.cpp` intacto.
5. **Qué buscar:** `[DONOR] mod2: engine model_data arena is not appendable here; bipeds stay native` y spawns nativos estables; sin `0x004FBDB9`.

## 141. Inyección runtime desactivada por defecto y despliegue individual sin bola

1. **Inyección desactivada (`opence_bots_donor.cpp`):** `InjectOnMapLoad()` hace `return` inmediato con `[DONOR] runtime .yelo injection disabled (using map/yelo native tags)`. Un `weap` donante con `mod2` neutralizado seguía cayendo en `0x004FC56D` al equiparlo; ahora no se inyecta nada y la campaña usa los tags nativos del `.map`/`.yelo` cargado (que `ChooseCampaign*` ya enumera con `tag_iterator`). El escaneo/registro de donantes queda solo como diagnóstico.
2. **Atasco silencioso (`opence_bots_module.cpp`):** umbral **75 ticks** con desplazamiento real **< 0,20 u**, sin línea de log; un único giro de evasión de 15 ticks, sin alternancia ni spam.
3. **Despliegue individual:** cada bot conserva su objetivo (el hostil más cercano a **él**, no a todos) y recibe un radio de cobertura propio **4,5/7,5/10,5 u** (`coverage = 4.5 + (slot%3)*3`) escalando su rol (vanguardia/flancos/retaguardia); la repulsión entre aliados sube a **< 3,2 u** y sigue siendo un vector suave que no cancela el avance.
4. **Verificación:** `Release|Win32` con **0 errores** (`build_142_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`0644916026E1B70F495C68E946FF0DD0D893101F5C07F6E51F73A08830478D67`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_095518`. `opence_bots_net.cpp` intacto.
5. **Qué buscar:** `runtime .yelo injection disabled` en el log de campaña, `injected 0 bipds, 0 weapons`, spawns/equipar/quit sin crashes y bots desplegados en abanico sin amontonarse.

## 142. Herramienta CLI `opence_tag_forge.exe` (validación de inyección offline)

1. **Fuente:** `OpenSauce\shared\Include\OpenCE\tools\opence_tag_forge.cpp`, compilada con **cl.exe /O2 /EHsc** (VS2013) → **`C:\HALOCE\opence_tag_forge.exe`** (SHA-256 `4B8D1A1C99A674927B27F4A512A71711D1A0B19732CF7534A25E45C6505E5B1E`).
2. **Uso:** `opence_tag_forge <destino.map|.yelo> <donante.yelo> [salida.map] [--bitmaps <ruta>] [--sounds <ruta>]`; por defecto escribe `<destino>_spv3.map` sin sobrescribir el original y asume `C:\Users\CrMar\Documents\My Games\Halo SPV3\maps\` para los recursos.
3. **Implementado:** parser CE 1.10 (mapa y `.yelo`), parser SPV3/Refinery (index_header_offset/meta, magic 0x40440000/0x40440028, instancias +0x28), walker recursivo de `s_tag_reference` de 16 B y `t_tag_block`, selección de 6 `bipd` jugables y 8 `weap` equipables con sus árboles (`hlmt/mod2/coll/antr/phys/proj/effe/jpt!/shdr/bitm/snd!`), comprobación de tabla de tags (margen 512) y de hueco seguro entre tag data y tag index; salida de diagnóstico por root/deps y copia segura del destino.
4. **Limitación declarada (honesta):** la escritura autocontenida completa (copiar vértices 0x44 B/strips 2 B al `model_data` del destino, embeber `bitm/snd!` con flags internos, reconstruir cabecera e índice) queda **gated** hasta poder reubicar los arenas del motor; hoy la herramienta valida el grafo y el layout y **se niega** a escribir un mapa corrupto (solo copia el destino). Es el paso previo imprescindible antes de tocar archivos de juego.
5. **Verificación:** compilación con **0 errores** (`cl /O2 /EHsc`); binario presente en `C:\HALOCE\`. No se tocó `dinput8.dll` ni `opence_bots_net.cpp`.

## 143. Menú F6 `OpenCE Forge & AI Director` (doble búfer, sin parpadeo)

1. **Menú (`opence_bots_menu.cpp/.hpp`):** F6 ya no spawnea bots; abre un **segundo panel GDI** con el mismo `Draw()` double-buffered (`CreateCompatibleDC/Bitmap` + un `BitBlt`) sobre la ventana opaca `g_menu_hwnd`. Filas: `Forge Mode`, `Category` (Vehicles/Weapons/Scenery/Equipment), `Item`, `Spawn Item`, `Grab / Move Aimed`, `Delete Aimed`, `Duplicate Local AI x2`, `Clear Local AI`, `Native Biped`, `Faction (Ally/Enemy)`, `Spawn Native Biped`, `Campaign Bots`. ↑/↓ navega, ←/→ cambia, Enter ejecuta, F6/Esc cierra. `ProcessHotkey()` queda como no-op (el conteo se gestiona desde F8).
2. **Forge Mode (`g_forge_active`):** al activarlo se ejecuta `ai_enable 0` (y `ai_enable 1` al apagarlo) por `console_process_command`, y `DeliverControl` recibe un `s_unit_control_data` a cero para todos nuestros bots (throttle/fire/aggro congelados).
3. **Spawner:** enumera `tag_iterator` de `vehi/weap/scen/eqip`; spawn con `object_placement_data_new/object_new` a +4 u de la mira, validando `segment_clear` horizontal y suelo a −2 u (nunca incrustado). `Grab/Move` mueve el objeto apuntado (≤6 u) a 5 u de la vista; `Delete` lo borra.
4. **IA nativa:** `Duplicate Local AI ×2` recorre `ObjectHeader()` y clona cada biped con `actor_index != NONE` (excluyendo humano/bots) a 2,5–3,5 u con su equipo; `Clear Local AI` borra esos mismos; `Spawn Native Biped` usa la lista de tags `bipd` del mapa y equipo Ally/Enemy. El contador `Campaign Bots` se ajusta con ←/→.
5. **Verificación:** `Release|Win32` con **0 errores** (`build_143c_release.log`; `build_143`/`143b` corrigieron tipos `tag`, `s_object_datum`, equipos y hotkey). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`61F66F4A2A24D667AAAE96EF51C149C5C6F90D567A980410323CA9190DE426B6`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_121028`. `opence_bots_net.cpp` y `opence_bots_donor.cpp` intactos.

## 144. Rescate detrás del jugador, pausa nativa en RAM, IA forjada armada y Restore Local AI

1. **Rescate (`opence_bots_module.cpp`):** el teletransporte de bots a >38 u usa un **arco trasero ±70°** a **6,5–10,5 u**, exige **≥5,5 u** del humano y de otros bots, y **suelo sólido** (`segment_clear` vertical −2,0 u), evitando empujar al jugador fuera del BSP.
2. **Pausa nativa real:** cada tick con `Forge Mode = ON`, `ForgeTickWorld` recorre `ObjectHeader()` y congela `throttle i/j/k`, `desired_facing_vector` y `primary_trigger` de todas las unidades nativas vivas (actor != NONE), además del `ai_enable 0` de §143.
3. **IA forjada armada:** `Spawn Native Biped` y `Duplicate Local AI ×2` llaman a `ForgeRegisterUnit` (equipa con `GiveWeaponToUnit`+`FirstLoadedWeaponDefinition`); Ally → `g_campaign_bot_units`, Enemy → `g_forge_enemy_units[16]`. `ForgeTickWorld` da a los enemigos bucle de combate (LOS/aim/distancia <35, avance >12 u) vía `DeliverControl`.
4. **Snapshot/Restore:** `Clear Local AI` guarda `{biped_tag, team, posición}` (máx. 64) antes de borrar; nueva fila **`Restore Local AI`** en F6 recrea cada unidad con su tag/equipo y la registra. El título del panel F6 pasa a `OpenCE Forge & AI Director - F6 close, arrows, Enter`.
5. **Verificación:** `Release|Win32` con **0 errores** (`build_144b_release.log`; `build_144` corrigió forward decls de `ForgeRegisterUnit`/`DeliverControl`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`B09842FCABFF0EB4EA222E45FFF4A4A9E80608D6437284537C866E83CD2FF3D4`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_125606`. `opence_bots_net.cpp` y `opence_bots_donor.cpp` intactos.
6. **Qué buscar:** rescate siempre detrás (nunca sobre el jugador); en Forge ON la IA nativa queda quieta y sin disparar; bipeds forjados armados (Ally escolta, Enemy ataca) y `Restore Local AI` recupera los borrados con su tag/equipo.

## 145. Selector `Campaign AI Mode` y flanco propio por bot (BotMind parcial)

1. **Menú F8 (`opence_bots_menu.cpp/.hpp`):** nueva fila **`Campaign AI Mode`** con `Hybrid FirePos+Mind` (por defecto) / `Native FirePos` / `BotMind Free`, ciclable con ←/→/Enter (`MenuHost::CampaignAiMode/SetCampaignAiMode/Name`); los índices fijos pasan a `k_entry_ai=7`, `k_entry_scripts=8`, `k_fixed_entries=9`.
2. **Modo híbrido (`opence_bots_module.cpp`):** `g_campaign_ai_mode` global; al cambiarlo se limpian claims y se asigna `g_bot_flank[slot]` (+1/−1). En `CampaignControlTick`, cuando hay objetivo, el destino se desplaza al **flanco propio** (`±3 u` perpendicular al jugador) más un `standoff` por slot (2..6,5 u), de modo que cada bot ataca desde su lado y no en fila india; los modos siguen compartiendo combate, anti-barrancos, fuego amigo y rescate de §144.
3. **Claim de cobertura:** el array `g_bot_claims/g_bot_has_claim` queda preparado para las firing positions del scenario; en esta pasada el punto de flanco se calcula geométricamente (el escenario `scnr->encounters->firing_positions` no se lee aún para no tocar el TU que rompe `game_time_get`).
4. **Verificación:** `Release|Win32` con **0 errores** (`build_145b_release.log`; `build_145` corrigió el uso de `fx/fy` fuera de ámbito). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`B83633D85EA14E464F649F6D2BD21CD9BCBAA46FE76509D6868CFB5E51B09219`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_130102`. `opence_bots_net.cpp` y `opence_bots_donor.cpp` intactos.
5. **Qué buscar:** F8 muestra `Campaign AI Mode` y alterna los tres nombres; con objetivo los bots se abren a flancos distintos en vez de una fila; el log `[CAMPAIGN] AI mode -> …` confirma el cambio.

## 146. Caminata recta, guardia 360°, suelo caminable y tres modos marcados

1. **Paz sin strafe:** con `best_distance >= 25` se fuerza `throttle.j = 0`; al llegar a **< 1,6 u** del puesto, `throttle = 0` y `g_watch_yaw[slot] += 0,035` rad/tick (giro continuo de vigilancia 360°).
2. **Combate sin vibración:** temporizador individual `g_strafe_hold[slot] = 50..95 ticks` que alterna entre posición firme (`0`) y lateral sostenido (`±0,65`), en vez de alternancia por tick.
3. **Suelo caminable (aprox. `path_structure_bsp.c`):** tres rayos hacia abajo (−3,5 u) a 2,2 u delante a 0/±25°; si alguno no impacta, se bloquea el avance y se gira hacia terreno caminable. La comprobación de `hit_normal.z >= 0.70` **no** está aún (el puente `segment_clear` no expone la normal; requiere ampliar `opence_bots_bridge.cpp`, fuera de este ciclo).
4. **Modos:** Hybrid anillo 6–11 u + guardia + apoyo; Native 8–15 u (posicional, sin perseguir fuera de rango); BotMind Free leash de persecución **22 u** (los otros 14 u), manteniendo flanco propio, separación, anti-barrancos, fuego amigo y rescate §144.
5. **Verificación:** `Release|Win32` con **0 errores** (`build_146_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`7A722440B08C2E5DD2F02B28FEE55AB9B32A2E75875326EFB9366CA5BC3E7807`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_135928`. `opence_bots_net.cpp` y `opence_bots_donor.cpp` intactos.
6. **Qué buscar:** en paz los bots caminan rectos y al llegar al puesto giran la vista en círculo; en combate el lateral dura ~2–3 s por fase sin temblor; no se caen por bordes en barrancos.

## 147. `RaycastBspSurface` con normal de superficie; anti-barrancos estricto

1. **Puente (`opence_bots_bridge.cpp`):** nueva `opence_bots_raycast_surface(from, to, out_point, out_normal)` que usa `collision_test_vector` (flags 0xC2AD) y devuelve `point` + `plane.i/j/k` del `s_collision_result`; exige resultado de estructura/objeto. Se declara `extern "C"` en `opence_bots_module.cpp` (no hay `opence_bots_bridge.hpp`; el contrato vive en ese extern).
2. **Uso (`CampaignControlTick`):** los 3 rayos anti-barrancos a 2,2 u delante en abanico 0/±25° y −3,5 u abajo exigen ahora: impacto válido, **`normal.z >= 0,70`** (rechaza paredes verticales y laderas >45°) y **caída vertical `bot.z − hit.z <= 1,6 u`**. Si cualquiera falla, el avance se bloquea (`throttle.i = 0`, lateral 0) y el bot gira hacia terreno caminable.
3. **Verificación:** `Release|Win32` con **0 errores** (`build_147_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`8C7137A01501EDFF7397DC1C0AD66880B16388267434032F1C0CE8CCF7BD0984`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_141544`. `opence_bots_net.cpp` y `opence_bots_donor.cpp` intactos.
4. **Qué buscar:** los bots ya no se asoman a barrancos (el rayo detecta la pared/ladera y giran), y la consola de campaña no muestra caídas al vacío junto a precipicios.

## 148. Anti-barrancos sin giros en bucle (solo centro o ambos laterales)

1. **Umbrales relajados:** `normal.z >= 0.62` y caída vertical `<= 1.85 u` (antes 0.70/1.6).
2. **Regla de bloqueo:** solo se detiene y gira si falla el **rayo central (0°)** o fallan **ambos laterales (±25°)**; si el centro es caminable y solo un lado toca borde, el bot **sigue caminando** y corrige el rumbo **0.15 rad** hacia el lado libre.
3. **Cooldown:** `g_ledge_turn_cooldown[slot] = 35` tras cualquier giro de borde; mientras corre, no se repite el giro ni la corrección, eliminando el bucle en puentes/pasillos estrechos.
4. **Verificación:** `Release|Win32` con **0 errores** (`build_148_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`A4031D804C467537B7E6DC57D4798CBDBFA8000AA1FE4444A63AC4304A002EEF`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_143355`. `opence_bots_net.cpp` y `opence_bots_donor.cpp` intactos.
5. **Qué buscar:** los bots cruzan puentes/pasillos sin girar en bucle; en bordes reales se detienen y giran una vez cada 35 ticks.

## 149. Hotfix anti-peonza: no frenar en cooldown, rayo alto y combate prioritario

1. **Movimiento durante cooldown:** con `g_ledge_turn_cooldown > 0` ya **no** se bloquea el avance; solo se frena en el tick exacto de detección. Si el failsafe está activo (`g_ledge_off > 0`) se fuerza `throttle.i >= 0,4` para salir de la celda.
2. **Raycast de suelo:** el rayo nace en `pos.z + 0,45` y baja **2,30 u** (`gto = pos.z − 1,85`), con máscara **solo geometría sólida (structure + objects, 0x00000003)** en `opence_bots_raycast_surface` — sin portales/triggers/media que daban falsos negativos en interiores.
3. **Combate manda:** con enemigo válido (`best_distance < 25`), el giro de borde **no sobrescribe** `facing/aiming/looking`; el bot sigue apuntando a su objetivo mientras dispara.
4. **Failsafe anti-peonza:** 3 giros de borde consecutivos sin desplazarse **< 1,0 u** desactivan el ledge check del slot **90 ticks** (`[CAMPAIGN] ledge check disabled for bot N (anti-spin)`).
5. **Verificación:** `Release|Win32` con **0 errores** (`build_149_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`91D0124C8E759BF96D183BCC5D2DE9A8F329BAE888D9E33A51A73882D433682C`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_162625`. `opence_bots_net.cpp` y `opence_bots_donor.cpp` intactos.
6. **Qué buscar:** en c20 los bots avanzan tras el primer giro (no peonza), apuntan a los enemigos locales y, si quedan encajados, el log muestra el `ledge check disabled` y salen caminando.

## 150. Repulsión <1,35 u, unstuck por progreso y filtro estricto de objetivos

1. **Repulsión suave:** si otro bot o el jugador local está a **<1,35 u** en horizontal, se suma a `throttle.i/j` un vector proporcional a `(1,35−dist)*0,8` (proyectado en forward/right), sin tocar `facing/aiming`.
2. **Unstuck por progreso:** cada 25 ticks, si `throttle.i > 0,3`, desplazamiento `<0,25 u` y sin combate (`best_distance >= 25`), se activa strafe lateral `±0,8` durante 15 ticks; **jump solo en el tick 1** y solo si `opence_bots_raycast_surface` confirma suelo `normal.z>=0,62`. Candados: `g_unstuck_cooldown=90` al terminar; 2.º intento fallido en <0,5 u → `g_unstuck_off=120` (esperar sin bucle).
3. **Filtro de objetivos:** se excluye el jugador local (`hostile_index == human_unit_index`), cualquier unidad del mismo `owner_team`, y unidades con posición `(0,0,0)` o salud ≤0 (además de las destruidas ya filtradas).
4. **Verificación:** `Release|Win32` con **0 errores** (`build_150_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`F71F504F2E9DF588DD1BE8D14A327A993FF3FE2228E73D83759F7873FD67D993`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_171546`. `opence_bots_net.cpp` y `opence_bots_donor.cpp` intactos.
5. **Qué buscar:** los bots dejan de apilarse (se abren a 1,35 u), el log muestra `bot N unstuck` con cooldown/off y no hay bucles de salto; no disparan al jugador ni a aliados.

## 151. Evasión de granadas, recogida de armas, melee y lanzamiento seguro

1. **Evasión:** escaneo de proyectiles `frag/plasma` a <3,5 u (`object_try_and_get_and_verify_type` con máscara de projectile); al detectar, `g_evade_ticks=20` y `throttle.i=0,7`/`throttle.j=±0,9` alejándose.
2. **Recogida:** cada 30 ticks, con la ranura de arma vacía (`weapon_object_indices[0]` NONE), busca `weap` suelto sin dueño a <2,5 u con `segment_clear`; a <1,2 u activa `_unit_control_action_bit` y `g_pickup_cooldown=90`. La comprobación de munición % es simplificada (arma vacía).
3. **Melee/explosivos:** enemigo a <1,45 u y `dot>0,7` → `_unit_control_melee_bit` con `g_melee_cooldown=35`; con arma `rocket/fuel/flak` y enemigo <4,2 u se suprime `primary_trigger`; <1,6 u melee, 1,6–4,2 u retrocede (`throttle.i=-0,8`).
4. **Granada segura:** solo con `grenade_counts>0`, distancia 6–18 u y `g_grenade_cooldown==0`; se cancela si el humano o cualquier bot aliado está a <5,5 u del enemigo; si el área está limpia, `_unit_control_grenade_bit` y `g_grenade_cooldown=180`.
5. **Verificación:** `Release|Win32` con **0 errores** (`build_151c_release.log`; `build_151`/`151b` corrigieron el tipo de datum de proyectil). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`115858D3BD3C867BE1F20C262985519BEE5C243517A97C0D804F4E80FE35E21C`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_173724`. `opence_bots_net.cpp` y `opence_bots_donor.cpp` intactos.
6. **Qué buscar:** los bots huyen de granadas, cogen armas del suelo, golpean a corta distancia, retroceden con cohetes y lanzan granadas solo con el área limpia.

## 152. Ojos reales del `bipd`, leading desde `weap→proj` y filtro estricto de bípedos

1. **Helper nuevo:** `OpenCE/bots/opence_bots_ballistics.hpp` (header-only, sin tocar props) con `EyeHeight()` (tag `bipd` +0x400 standing / +0x404 crouching + runtime crouch en `unit+0x50C`) y `LeadAim()` (arma equipada → `weapon.triggers[0].projectile.tag_index` → `s_projectile_definition.projectile.initial_velocity`; `t = dist/v0`, clamp 1,5 s).
2. **Integración:** `CampaignControlTick` usa `EyeHeight` como origen de los raycasts de LOS y `LeadAim` para desplazar el punto de mira del enemigo por su velocidad (transitando por `weapon.triggers[0]`).
3. **Filtro de bípedos:** `ChooseCampaignBiped` acepta solo `cyborg`/`spartan`/`elite` (exclusión corta de hunter/grunt/jackal/flood ya existente); fallback a `cyborg_mp`→`cyborg` en mapas sin Elites (c20).
4. **Pendiente declarado:** control de calor (0x23C, corte 0.82×overheated_threshold), carga (`charging_time`) y cadencia (`rounds_per_second`) del §152.3 del spec **no** se han implementado en este ciclo; el gatillo sigue con la lógica de ráfagas de §97. El helper ya expone lo necesario para la siguiente tanda.
5. **Verificación:** `Release|Win32` con **0 errores** (`build_152c_release.log`; `152`/`152b` corrigieron TagBlock/tag_reference). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`9B86E69C4B4E570690C86474EC13CF84A1F87AD39F351FB6C38DC5C79C722006`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_212504`. `opence_bots_net.cpp` y `opence_bots_donor.cpp` intactos.
6. **Qué buscar:** los bots disparan con altura de ojos real (Spartan vs Elite), con predicción de tiro en enemigos en movimiento y solo eligen cyborg/spartan/elite en campaña.

## 153. Gatillo conectado a la física del arma (calor, carga, cadencia)

1. **Getter nuevo (`opence_bots_ballistics.hpp`):** `s_weapon_info` + `GetWeaponInfo()` lee del `s_weapon_datum` `heat +0x23C` y `flags +0x22C` (bit 0 *overheated*), y del tag `weap` `overheated_threshold`, `heat_recovery_threshold` y del trigger 0 `charging_time`, `rounds_per_second.upper`, `error_angle.upper`; marca `explosive` por nombre (rocket/fuel/flak).
2. **Sobrecalentamiento:** corta el gatillo si `heat >= 0.82 * overheated_threshold` o el bit *overheated* está activo; las armas semi (≤4,5 rps) además esperan a `heat <= heat_recovery_threshold`.
3. **Carga:** con `charging_time > 0` mantiene `primary_trigger=1` durante `charging_time*30` ticks y suelta 1 tick para liberar; si el arma es explosiva a <4,2 u, el bloque de §151 sigue mandando (`fire=false`).
4. **Cadencia:** semi/lenta (`rounds_per_second.upper <= 4,5`) pulsa con `ticks_shot = max(2, 30/rof)`; automáticas a `>8 u` usan ráfagas 16 ON / 8 OFF (ciclo 24), continuo a ≤8 u. Escribe/limpia `_unit_control_primary_trigger_bit` y `primary_trigger`.
5. **Verificación:** `Release|Win32` con **0 errores** (`build_153_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`DE215232FE9F285AF174FB83DA9D85CF7521163BFCF9CD871FFC3948FC874F6F`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_212927`. `opence_bots_net.cpp` y `opence_bots_donor.cpp` intactos.
6. **Qué buscar:** plasma rifle/pistol dejan de sobrecalentarse (pausas al 82 %), plasma pistol/fuel rod cargan y sueltan el disparo, pistola/sniper disparan a pulsos y el AR dispara en ráfagas a distancia.

## 154. Plasma Pistol libera siempre, fuego amigo 0 y spawn/respawn sin muros

1. **Carga (`g_charge_hold`):** la carga se corta a `need = clamp(charging_time*30, 12, 30)` y también si `best_distance < 5`; tras liberar, `primary_trigger` queda a 0 durante **2 ticks** (`g_charge_hold=2`) antes de permitir una nueva carga (nunca reinicia `charge_ticks` sin soltar).
2. **Fuego amigo = 0:** el equipo del bot se fija al del jugador en el spawn y se reafirma cada tick (ya en `CampaignControlTick`); además, antes de habilitar el gatillo §153 se proyecta el rayo `EyeHeight → target` y se cancela `fire` si el humano o cualquier bot aliado está a **<0,75 u** del segmento (además del filtro de objetivo por equipo de §150).
3. **Spawn/respawn:** 6 candidatos alrededor del jugador (ángulos ±, profundidades variables); cada uno exige rayo horizontal `player→cand` despejado y suelo con `raycast_surface` (`0x00000003`) y `normal.z >= 0,62`; si ninguno pasa, se usa `player_pos` como garantía.
4. **Verificación:** `Release|Win32` con **0 errores** (`build_154_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`ACF4B2B45F7EAE45641DDD8E3E4A6ABBD04B7D478CDB10DDB1C3955F678F3964`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_214448`. `opence_bots_net.cpp` y `opence_bots_donor.cpp` intactos.
5. **Qué buscar:** el Plasma Pistol dispara y no se queda cargado; ningún disparo/golpe/granada alcanza al jugador ni a aliados; los bots aparecen/respawnean sin quedar dentro de paredes.

## 155. LOS real con memoria de 45 ticks y fuego amigo 1,15 u

1. **Selección de objetivo:** máximo **28 u**; entre 18–28 u exige cono frontal de **140°** (`dot >= 0,342`); un objetivo nuevo requiere LOS despejada (`segment_clear` desde `EyeHeight` al torso `enemy.z+0,85`), salvo que sea el objetivo en memoria.
2. **Memoria (`g_los_memory_unit/ticks`):** 45 ticks al confirmar LOS; permite seguir avanzando tras una columna, pero **`primary_trigger` solo se activa si `line_of_sight` es verdadero en el tick** (nunca gasta cargador contra muro).
3. **Fuego amigo:** cilindro de seguridad elevado a **1,15 u** (jugador y aliados) en el rayo `EyeHeight→aim`; al cancelar se limpian **todos** los bits de disparo (`primary_trigger`, `grenade_bit`, `melee_bit`).
4. **Verificación:** `Release|Win32` con **0 errores** (`build_155_release.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`E8980AA1D398525267A32F8028F21F94E43CF915447AEF2C90D6B37F9A58F194`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261207_221437`. `opence_bots_net.cpp` y `opence_bots_donor.cpp` intactos.
5. **Qué buscar:** al spawnear en salas cerradas no disparan contra muros (avanzan y esperan LOS); siguen trackeando 1,5 s tras perder vista; ningún disparo cruza al jugador/aliados (1,15 u).

## 101. Fases T0–T1 de `TAG_PACK_INJECTION_PLAN.md` — lectura de mapas donantes (sin inyectar)

**Solo lectura:** ni `opence_bots_net.cpp` ni los tags activos del mapa se tocan; T2 (inyección en el tag heap) sigue pendiente a la revisión del plan.

- **Carpeta automática:** `Donor::Initialize()` (llamada desde el `Initialize()` del módulo) crea `<dir EXE>\bots\donor_maps\` (y su padre `bots\`) con `CreateDirectoryA`, sin borrar nada.
- **Archivos nuevos:** `OpenCE\bots\opence_bots_donor.hpp/.cpp` (namespace `Yelo::OpenCE::Bots::Donor`), añadidos a `OpenCE_Bots.props` (`ClInclude` + `ClCompile` con `<PrecompiledHeader />`).
- **Escaneo en `OnMapLoad`:** `Donor::ScanOnMapLoad()` (llamado desde `InitializeForNewMap`, tras `Map::OnMapLoad()`) recorre `donor_maps\*.map` y `*.yelo`; valida versión de caché `0x00000007`, lee offsets de tag data/índice, detecta firma `'yelo'` en `0x70`, calcula `magic = 0x40440000 - tag_data_offset`, localiza `'tags'` en el índice (layout stock `+0` u OS `+0x24`) y enumera las instancias (`0x20` B: group `+0`, handle `+0xC`, nombre `+0x10`, base `+0x14`). Por cada root `bipd`/`weap` hace un BFS conservador de pares `{group, handle}` por el tag data (máx. 2048, sin seguir `scnr/sbsp/matg/vehi`) y escribe en `<dir EXE>\opence_boot.log`:
  - `[DONOR] folder ready: …`, `[DONOR] reading <file> (yelo 0/1, magic 0x…, N tags)`, `[DONOR] root bipd|weap '<path>' deps N` (≤12 por mapa), `[DONOR] found N bipds, M weaps in <file>` y `[DONOR] scan complete: …`. Un archivo inválido se rechaza con su motivo y no detiene el juego.
- **`BipedCount()/WeaponCount()`** guardan el último recuento para las fases T2+ (aún no consumidos por `ChooseCampaignBiped/Weapon`, Lua ni red).
- **Verificación:** `Release|Win32` de `OpenSauce_Pc.sln` con **0 errores** (`build_101_t0t1.log`, `exit=0`; `opence_bots_donor.cpp` compilado). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`088BC3369DBCD1CD27FC7EECA0F8C21E80040505CC53A4B69BA6A40EE1F4360B`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261206_210112`.
- **Qué buscar en runtime:** al arrancar/cambiar de mapa, `opence_boot.log` debe mostrar la carpeta y, si hay mapas en `donor_maps\`, las líneas `[DONOR] found … bipds, … weaps in …`; si no hay, `folder empty or unreadable`. Sin líneas de error ni crash, y el comportamiento de bots idéntico a §100.

## 102. Fases T2–T3 de `TAG_PACK_INJECTION_PLAN.md` — HeapInjector + InjectedRegistry

**`opence_bots_net.cpp` intacto.** Solo `opence_bots_donor.hpp/.cpp` y `opence_bots_module.cpp`.

1. **Protección de red:** en `InitializeForNewMap`, `Donor::InjectOnMapLoad()` se llama **solo** si `IsCampaignMap()` o no hay ninguna máquina remota (`MachineIsRemote(m)==false` para 0..15); si hay clientes, se registra `donor injection skipped: remote clients are joined` y no se toca la tabla de tags.
2. **Presupuesto:** libre = `k_tag_allocation_size_upgrade (0x22800000) − cache_header.tag_memory_size`, limitado a **16 MB**; se reservan 4 MB para los datos externos ya cargados por OpenSauce y se valida cada escritura con `IsBadWritePtr`. Si no cabe o la tabla de instancias está llena → `[DONOR] budget exceeded: …` y se aborta limpio.
3. **HeapInjector:** para cada root `bipd` aliado (spartan/cyborg/odst/marine/crewman/elite) y `weap` de la whitelist, se toma el root + su grafo transitivo de T1 (deduplicado por grupo+nombre contra el mapa destino y entre roots), se copian los bytes al espacio libre del tag heap (`(byte*)tag_index + tag_memory_size + 4MB`), se reubican **reflexivos** `{count, ptr}` y **tag references** `{group, handle}` a los nuevos índices/salt, se rellenan las entradas `s_cache_tag_instance` (`group_tag`, handle, nombre, `base_address`) y se incrementa `tag_index->count`. Los datos crudos fuera del donante (`bitmaps.map`/`sounds.map`) **no** se copian aún (limitación T3 documentada).
4. **InjectedRegistry:** `InjectedBiped/Weapon(i)` devuelven los handles registrados; `ChooseCampaignBiped` y `ChooseCampaignWeapon` los anteponen a sus listas de candidatos, así en campaña/partida local aparecen los Spartans/ODST/Elites y armas de los `.map/.yelo` donantes sin tocar el mapa.
5. **Log:** `[DONOR] injected N bipds, M weaps (total K tags, X KB)` (además de los `[DONOR] …` de §101).
6. **Verificación:** `Release|Win32` con **0 errores** (`build_102_t2t3b.log`, `exit=0`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`95A41A918238EB8C7D2BA43E04A845E45B1C4801A79F97021CB3E01F8DD31055`**, idéntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261206_222136`.
7. **Qué buscar en runtime:** con donantes en `bots\donor_maps\`, `opence_boot.log` debe mostrar `injected …` y los bots de campaña usar los nuevos bipeds/armas; con un cliente remoto unido, debe aparecer `donor injection skipped` y la tabla de tags no cambia. Riesgo pendiente: píxeles/muestras externos (`bitmaps.map`/`sounds.map`) aún no se copian (T3 completo).


















## 49. Referencias externas clonadas — `mimic` y `coop-evolved` (solo lectura)

- **`C:\Users\CrMar\Desktop\OpenSauce-master\mimic-main\`** (Sledmine/mimic): sync de AI/objetos/eventos por paquetes de texto (`@u` pos+**animación**, `@o` propiedades unidad, `@b` armas, `@c` colores, `@i` ítems, `@hash` HSC) sobre el canal rcon de SAPP; culling 80 wu + look-at + cinemáticas, dirty-flags por jugador con intervalo `ping+16` (33..167 ms), virtualización de puppets, `eraseNotServerControlledObjects`, presupuesto de ítems (180, respawn por proximidad 10 wu, umbral 15 s), device machines, BSP sync.
- **`C:\Users\CrMar\Desktop\OpenSauce-master\coop-evolved-main\`** (Sledmine/coop-evolved): campañas SP → co-op 16 jugadores; sistema de spawn reescrito (reescritura de `spawnLocationList` en muerte/salida/cambio de BSP), votos/ready, biped/arma inicial por `OnObjectSpawn`, middleware HSC `isSynchronizable` → broadcast, transpilador HSC→Lua (`mimic-main\lua\scripts\hscToLua.lua`), scripts de nivel transpilados (`lua\modules\levels\*.lua`), teams `st <p> red` + `mostRecentDamagerPlayer = null`, HUD swap.
- **Guía técnica accionable generada: `C:\Users\CrMar\Desktop\OpenSauce-master\MIMIC_COOP_LUA_GUIDE.md`** — técnicas portables a los scripts `C:\HALOCE\bots\scripts\*.lua` (motor Lua 4E/4F de §44-§46) y al netcode (`opence_bots_net.cpp`): paquetes delta de estado bot (pos+rot+anim tag/index/frame+arma), bindings extra para la tabla `bots` (§3 de la guía), gestor de ítems para Firefight y port del sistema de spawn de campaña. Prioridades: bindings de objetos/animación → mensaje de estado delta → ítems 4B → spawn de campaña → hscToLua para niveles.
- Regla de aislamiento de esa auditoría: solo lectura de código y escritura de `.md` (los `.cpp/.hpp/.props` los compila otra sesión en paralelo).

## Auditoría de red OpenCE ↔ CE 1.10 + plano de DLL universal — `STANDALONE_BOTS_DLL_PLAN.md` (dic 2026, solo lectura)

- **Nueva raíz de referencia OpenCE (port completo): `C:\Users\CrMar\Desktop\Opence-nuevo\OpenCE`** — `port\linux\NETCODE.md` (modelo "distributed"), `port\linux\game\network_actors.c` (**AI sync: host engancha `unit_control`, envía control+estado cada tick cerca / menos lejos / acciones de 1 tick a todos; cliente lo alimenta al mismo camino `unit_control` de un jugador remoto; impulsos de animación numerados; sin novedad 2 s = congelar**), `network_objects.c` (objetos seguidos, `distributed_own_vehicle/inventory`, `picked_up_weapon`), `network_coop.c` (co-op de campaña completo: presentación por tick, eventos numerados×3, grupos de dispositivos, superficies rompibles, objetos nombrados 2 Hz, resend 2 s/join, cámara del host/observer director, friendly fire por jugador, mayoría de BSP, checkpoints/reverts), `source\networking\network_server_manager.c:1650` (`network_game_server_port_bots`).
- **`STANDALONE_BOTS_DLL_PLAN.md`** (raíz del repo) contiene: (1) la comparación de los 3 modelos de replicación (retail `opence_bots_net.cpp` §18–§41 vs OpenCE port vs SAPP/Lua `mimic`/`ai_sync.lua` de aLTis) y qué falta para sync perfecto (canal control+estado tipo `network_actors.c`, impulses numerados, y el subset de `network_coop.c` si se quiere co-op de campaña entre dos `haloce.exe`); (2) el **inventario completo de dependencias** de OpenSauce/BlamLib en `opence_bots_*` con su estrategia de sustitución (direcciones ya resueltas en §38.2/§39–§41 + resolver por sig-scan para `object_new/delete`, `datum_new*`, `tag_*`, `Scenario()`, headers de players/objetos; pistas de `Halo_CE-master\offsets.lua` — verificar contra 1.10.0.621); (3) arquitectura y estructura de la solución VS para la `opence_bots.dll` universal (capa `halo_api` + `halo_resolve` con version-check + sig-scan + degradación; proxy dinput8 / OpenSauce / Chimera-Balltze / inyector; `haloceded.exe` como fase aparte) y (4) la hoja de ruta F0–F7 sin romper lo logrado (F1: `halo_api` detrás de los `blam::*`; F2: resolver direcciones; F3: INI propio; F4: fuera del GameSystems; F5: loaders; F6: validación cruzada; F7: netcode del audit).
- Riesgo clave registrado: **`haloceded.exe` tiene mapa de direcciones propio**; ninguna dirección de §38.2 vale allí sin verificar.
- **Actualización del mecanismo de carga (dic 2026): el usuario lanza el juego con HXE (`HXE.exe`, fuente clonada en `C:\Users\CrMar\Desktop\OpenSauce-master\HXE-main`, loader C# de SPV3/HCE — arranque de proceso en `HXE-main\src\Process.cs`/`src\Common\ExtProcess.cs`).** El proxy `dinput8.dll` NO es universal (OpenSauce lo ocupa; Chimera `strings.dll`/`mods\` choca con OS): el mecanismo principal de `opence_bots.dll` será un **proxy ligero de `version.dll` (o `dsound.dll`)** que reenvía las exportaciones de System32 y autocarga `opence_bots.dll` en `haloce.exe` v1.10, conviviendo con OpenSauce/Chimera/vanilla, más un punto opcional de inyección/lanzamiento en HXE (crear proceso suspended → inyectar → reanudar). Detalles en `STANDALONE_BOTS_DLL_PLAN.md` §2.2 y F5.
- **Auditoría de inyección de tags (dic 2026, solo lectura): `C:\Users\CrMar\Desktop\OpenSauce-master\TAG_PACK_INJECTION_PLAN.md`** — extraer enruntime `bipd/weap` + dependencias (`mod2/bitm/antr/coll/snd!/effe`) desde `C:\HALOCE\bots\donor_maps\*.map/.yelo` (sin compilar `.pack`), resolver `base_address/magic`, refijar punteros/reflexivos/tagrefs al tag heap con la Tag Memory Upgrade de OpenSauce (§100), registrar los tags para `ChooseCampaignBiped/Weapon` (§91–§95), Lua y red (fingerprint determinista), con caché en disco y fases T0–T4. Referencia: `halo-content-evolved-main\docs\tag_injector.md`, `port\linux\TAG_INJECTION.md` y `docs\custom_edition_caches.md`; `Opence-nuevo\OpenCE` no contiene esos módulos. **⚠ El `AGENTS.md` de halo-content-evolved-main declara la inyección "absolute no-go" salvo aprobación del equipo OpenCE: el plano es solo para nuestro `dinput8.dll` local.**






















## 156. Puente C++ -> Lua 5.4.6 (`opence`), sensor volum�trico 3D y `auto_nav_forge.lua`

**Preservaci�n:** `opence_bots_donor.cpp`, `opence_bots_net.cpp` y `opence_bots_ballistics.hpp` **no se tocan**; la l�gica de campa�a/combate de �149-�155 solo recibe dos llamadas aditivas (`SensorTick` / `ApplyNavGoal`), ambas inertes con enemigo a `<25 u` (o Forge activo), sin sobrescribir disparo/apuntado.

**Parte 1 � `opence_lua_bridge.hpp/.cpp` (nuevos, en `OpenCE_Bots.props`):** registra la tabla global **`opence`** en la VM Lua 5.4.6 junto a `bots` (la tabla antigua sigue intacta). API segura:
- `opence.raycast_solid(x1,y1,z1,x2,y2,z2)` ? `hit,hx,hy,hz,nx,ny,nz,dist` v�a `opence_bots_raycast_surface` (m�scara `0x00000003`, solid only).
- `opence.get_map_name()` (`CacheFileGlobals()->cache_header.name`), `opence.get_entities()` (biped=0/vehicle=1/weapon=2 con `slot, id, handle, x,y,z,vx,vy,vz,yaw,team,in_combat,stuck`; `slot` = �ndice de player 0..15 para bipeds).
- `opence.set_bot_nav_goal(slot,x,y,z,mode)` / `clear_bot_nav_goal(slot)`, `opence.get_collisions()` (eventos drenados), `opence.get_nav_version()` (sube al spawnear/limpiar Forge).
- `opence.forge_list()` / `forge_spawn(path,x,y,z,yaw,pitch,roll)` (busca el tag en `vehi/weap/scen/eqip/bipd/garb/mach`, `object_new`) / `forge_clear()` (`object_delete` at�mico).

**Sensor volum�trico (C++, cada 3 ticks por slot, `game_time_get()%3==0`):** abanico s�lido a la cintura (`pos.z+0.55`, `2.2 u`, centro y �32�): si solo un lateral choca ? `throttle.j �0.65` hacia el lado libre; si chocan centro y ambos laterales ? `throttle.i=-0.6`, giro 90� hacia un flanco despejado (solo sin enemigo) y evento de colisi�n para Lua. Salto inteligente: rayo bajo `z+0.35` a `1.3 u` bloqueado + rayo alto `z+1.15` a `2.2 u` libre + suelo al otro lado con `normal.z>=0.62` ? bit `_unit_control_jump_bit` con cooldown **45 ticks** por slot. Nunca toca `primary_trigger`/flags de disparo.

**Integraci�n m�nima:** `opence_bots_lua.cpp` llama a `LuaBridge::RegisterApi(g_state)` tras `RegisterApi`, `LuaBridge::OnMapLoad()` al cargar mapa, y en `OnTick` consume los botones F8 (`opence_nav_save`, `opence_forge_export`, `opence_forge_import`) con `lua_settop` restaurado (evita la fuga de pila de �47). `opence_bots_module.cpp` a�ade las dos llamadas antes del `if(g_forge_active)` de `CampaignControlTick`. `opence_bots_menu.cpp`: `k_fixed_entries` 9?12 con filas `Save Nav (BSP graph)`, `Export/Import Forge .fmap`.

**Parte 2 � `bots\scripts\auto_nav_forge.lua` (copiado tambi�n a `C:\HALOCE\bots\scripts\`):** se activa desde F8?Lua Scripts (arranca `[OFF]`). Muestrea cada **10 ticks** posiciones pisadas por jugador/bots validadas con `raycast_solid` hacia abajo (`normal.z>=0.62`), crea nodos cada **2.5 u** y conecta vecinos `<=4.5 u` con LOS despejada a `z+0.6`; las colisiones del sensor marcan aristas como `math.huge`; Dijkstra acotado a 512 expansiones entrega el siguiente waypoint v�a `set_bot_nav_goal` (cach� 15 ticks) solo si el bot est� atascado/rezagado y sin combate. Persistencia: `<exe>\bots\nav_cache\<map>.lua` (autocarga en `on_map_load`, guardado autom�tico cada 300 ticks si hay cambios y bot�n *Save Nav*) y `<exe>\bots\forge_maps\<map>.fmap` (export/import por l�neas `path|x|y|z`); si `get_nav_version()` cambia, re-escanea en radio **10 u** alrededor de los objetos Forge.

**Verificaci�n:** `Release|Win32` con **0 errores** (`build_156b.log`, `exit=0`; el primer intento `build_156.log` corrigi� `datum_index` = asignaci�n desde `uint32` y `Create` con casts `index_t/salt_t`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`B989D1B62BF5B341C20C4F476A404F5E564875D3F3238B7F46209B5FC4D54F1D`**, id�ntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261208_000939`. Confirmado en los bytes del DLL: `get_nav_version`, `set_bot_nav_goal`, `opence_nav_save`, `Save Nav`. Sin tocar `opence_bots_net.cpp` ni `opence_bots_donor.cpp`.

**Qu� buscar en runtime (usuario; no ejecutamos el juego aqu�):** activar `auto_nav_forge.lua` en F8; al caminar aparecen `[auto_nav] nav guardado: ...\nav_cache\<map>.lua (N nodos)` y los bots rezagados siguen waypoints sin girar en bucle; F6 Forge + *Export Forge .fmap* / *Import Forge .fmap* recupera los objetos; los saltos de barricadas ocurren sin atascarse y el combate de �149-�155 sigue intacto (el sensor no cambia facing con enemigo visible).

## 157. Fix sensor en jugador local, estabilidad `auto_nav_forge.lua` y F8 Respawn/Loadout

**Preservaci�n:** `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp` y la f�sica/combate/steering de �149-�155 siguen intactos. Solo se ampl�an el puente �156, el VM Lua, el m�dulo (registration de MenuHost) y el men�.

**Parte 1 � bugs de �156 corregidos:**
1. **Sensor nunca al humano:** `SensorTick(slot, unit_handle, unit, distance, control)` recibe ahora el handle (`unit_index.handle` desde `CampaignControlTick`). El puente calcula `LocalUnitHandle()` recorriendo `Players()` buscando `local_player_index >= 0` y hace un *hard gate*: `handle == 0 || handle == LocalUnitHandle() || !IsBotUnit(...)` ? retorno inmediato **antes** de los 7 rayos y de escribir `throttle`/`jump`. `IsBotUnit` exige que el `player_datum` de la unidad no sea local; para unidades de campa�a sin player datum (�70/�75) exige el bit `_unit_controllable_bit` (6).
2. **Nombre real del mapa:** `CurrentMapName()` devuelve el �ltimo componente de `CacheFileGlobals()->cache_header.name` (`levels\c20\c20` ? `c20`, `levels\bloodgulch\bloodgulch` ? `bloodgulch`) en vez de la ruta completa; `nav_cache\<map>.lua` y `forge_maps\<map>.fmap` usan ya el nombre corto real.
3. **Checkpoints/BSP:** `Lua::OnMapLoad` guarda `last_map` y, si el nombre no cambia, **no** limpia `g_goal_set`, coroutines, ni llama a `LuaBridge::OnMapLoad()`/`on_map_load`: los scripts siguen `[ON]` y el grafo aprendido permanece en memoria (solo un cambio real de `.map` � o un `Reload()` expl�cito con nombre vac�o � reinicia).
4. **Save Nav garantizado:** al pulsar el bot�n F8, si `opence_nav_save` no existe (script `[OFF]`), `Lua::OnTick` activa `auto_nav_forge.lua`, hace `Reload()` y vuelve a invocar el callback; el script escribe `bots.log("[auto_nav] nav guardado: ...")`. La pila se restaura con `lua_settop` en todos los caminos (�47).

**Parte 2 � nuevos controles F8 (fuera de la l�gica de combate):**
- `Bot Respawn Time`: `Instant (30t/1s)` ? `Normal (90t/3s)` ? `Tactical (240t/8s)` ? `No Respawn`. `MenuHost::RespawnTimeIndex/Set/Name` alimenta `CampaignRespawnDelayTicks()` en `EnsureCampaignBots` (para *No Respawn* el temporizador queda en `0x7FFFFFFF`). Vale para spawn inicial y cada reaparici�n.
- `Bot Class / Loadout`: `Auto (Balanced)`, `Spartan UNSC` (cyborg/spartan + rifle/shotgun/pistol/sniper), `Spartan Heavy` (cyborg/spartan + rocket/flamethrower), `Elite Covenant` (elite + plasma rifle/needler/plasma pistol/energy sword), `Heavy Grunt (Fuel Rod)` (�nica excepci�n al filtro �152: grunt solo con fuel rod/plasma cannon, y solo si el tag existe). `LoadoutBipedAllowed`/`LoadoutWeaponAllowed` se aplican tanto a los tags del mapa como a los inyectados por el donante; en `Auto` se conserva el filtro original.
- `Apply Loadout Now <Enter>`: `MenuHost::ApplyLoadoutNow()` borra las armas del inventario de cada bot vivo (`object_delete`), re-equipa con `ChooseCampaignWeapon` usando el loadout actual y registra `[CAMPAIGN] Apply Loadout Now: rearmed N bots (...)`; **no mata ni re-spawnea** a los bots (el cambio de b�pedo se aplica en el siguiente spawn/respawn).

**Verificaci�n:** `Release|Win32` con **0 errores** (`build_157b.log`, `exit=0`; el primer intento `build_157.log` corrigi� el include `player_structures.hpp` que faltaba en el puente). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`FE9A171F4912DDDFEE339CB223D23E37F234A2F208804B0E7E801D8024255AA8`**, id�ntica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261208_011057`. Confirmadas en los bytes: `Bot Respawn Time`, `Bot Class / Loadout`, `Apply Loadout Now`, `Instant (30t / 1s)`, `No Respawn`, `Heavy Grunt (Fuel Rod)`.

**Qu� buscar en runtime (usuario; aqu� no se ejecuta el juego):** el humano nunca salta ni se desv�a por el sensor; `nav_cache\c20.lua` aparece con nombre corto y sobrevive a checkpoints/cambios de BSP; *Save Nav* funciona aunque el script estuviera `[OFF]`; F8 cambia respawn y clase, y *Apply Loadout Now* re-equipa a los bots vivos sin reiniciar el mapa.


## 158. Bloque 1 (158A-158C) - Nucleo Forge Avanzado en F6 + Lua 5.4.6

**Preservacion absoluta:** `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp`, la logica de combate/sensor/loadouts de §149-§157 y `bots\donor_maps\` quedan **intactos**. F8 no se modifica. Diseno previo: `FORGE_SLEDMINE_SPEC.md`.

**158A - Puente (`opence_lua_bridge.hpp/.cpp`):**
- Carpetas creadas: `<exe>\bots\forge_scripts\` y `<exe>\bots\forge_presets\` (ademas de `forge_maps\` y `nav_cache\`). `ForgeCorePath()`, `ForgeMapsPath()` y `ForgePresetsPath()` devuelven las rutas absolutas.
- `s_forge_object` lleva ahora `yaw/pitch/roll` (grados, convencion Sledmine). `forge_list()` los expone; `ForgeEntryTransform()` los devuelve sin romper `ForgeEntry()`.
- Nuevas funciones C++: `ForgeRegister` (registra piezas spawneadas por el menu F6), `ForgeMoveHandle`, `ForgeDeleteHandle` (`object_delete` 0x4F94E0 + desregistro), `ForgeSetTransform`, `ForgeTagCount/ForgeTagPath` (paleta dinamica via `tag_iterator`), `TouchForge`, `NavVersion`.
- `EulerToVectors()` traslada **literalmente** la matriz de `core.lua:155-182` (Egor Skriptunoff): pitch negado, columna 1 -> `s_object_data.forward` (+0x74), columna 3 -> `up` (+0x80); sin gimbal lock en la conversion. `ForgeSpawnAt` usa la misma matriz (antes ignoraba `roll`).
- Nuevos bindings de la tabla global Lua `opence`: `forge_delete(handle)`, `forge_set_transform(handle,x,y,z,yaw,pitch,roll)`, `forge_get_tags(class_fourcc)` (`scen/vehi/weap/eqip/bipd`), `forge_touch()`, `forge_paths()`.
- `OnMapLoad` limpia el registro Forge (sin `object_delete` sobre handles del mapa viejo); `Lua::OnMapLoad` solo lo llama en cambio real de mapa (§157).

**158B - Store Lua (`bots\forge_scripts\forge_core.lua`, infraestructura, se carga antes que los scripts ON):**
- Presupuesto `BUDGET = 1024`; historial real `UNDO/REDO` de **32** instantaneas (`push_history`, `apply_snapshot` reconstruye con `forge_clear` + `forge_spawn`).
- `forge_dispatch(action,arg)`: `SYNC`, `CLONE`, `RESET_ROT`, `UNDO`, `REDO`, `CLEAR`, `SELECT_GRABBED`, `TOUCH`, `UPDATE`, `SAVE`, `LOAD`. `forge_load_preset(path)`, `forge_set_options(code)`, `forge_selected()`, `forge_nav_version()`.
- `.fmap` **dual**: escribe JSON sin version (`name/author/description/version=""/map/objects[{tagPath,x,y,z,yaw,pitch,roll,teamIndex,color}]`) compatible con forge-master en `<exe>\bots\forge_maps\<mapa>.fmap`; lee ese JSON (parser propio) **y** el formato anterior `path|x|y|z`. `auto_nav_forge.lua` delega Export/Import en el store cuando existe (legacy como fallback).
- Cualquier mutacion C++ llama a `forge_dispatch("SYNC",0)` y las mutaciones del store hacen `forge_touch()`: `get_nav_version()` sube y `auto_nav_forge.lua` re-evalua nodos BSP cercanos sin reiniciar el grafo (§157).

**158C - Menu F6 con tres submenus** (`opence_bots_menu.cpp`, GDI doble buffer, separado de F8):
1. **Palette/Spawn:** Forge Mode, Category (`Scenery/Vehicles/Weapons/Equipment/Bipeds`, tags nativos del mapa), Item, Spawn, Clone Selected, Grab/Move, Delete, Duplicate Local AI, Clear Local AI, Native Biped, Faction, Spawn Native Biped, Campaign Bots, Restore Local AI, Budget.
2. **Transform/Precision:** Grid Snap (`Off/0.10/0.25/0.50/1.00 u`), Angle Snap (`Off/5/15/45/90`), Move Speed (`Fine/Normal/Fast`), Grab/Move, Reset Rotation, Undo, Redo, Select Grabbed, Clone, Delete.
3. **.fmap/Presets:** Save/Load `.fmap`, Clear Forge Objects, Budget `N/1024`, selector de presets de `<exe>\bots\forge_presets\*.lua|*.json`, Load Preset, Sync Store, Nav Version, Touch Nav Graph.
- `Tab` y la fila `Submenu` cambian de submenu; el modulo amplia `k_forge_groups` a 5 y registra cada pieza spawneada en el store; Grab/Move y Delete actualizan/desregistran la pieza.

**Verificacion:** `Release|Win32` con **0 errores** (`build_158a_release2.log`, `exit=0`; primer intento `build_158a_release.log` corrigio `datum_index datum = handle` -> asignacion, C2440). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`80B09A9BAFCBC558EC7EA55E435B549019C75E7E38F26B1324F743F47387CDDB`**, identica a `bin\Release\Win32\Halo1_CE\dinput8.dll`; copia previa en `dinput8.dll.bak_20261208_102932`. `forge_core.lua` copiado a `<exe>\bots\forge_scripts\` y `auto_nav_forge.lua` actualizado en `<exe>\bots\scripts\`.

**Que buscar en runtime (usuario; aqui no se ejecuta el juego):** F6 muestra `Submenu 1/2/3`; al spawnear aparece la pieza en `opence.forge_list()` y el Budget sube; Undo/Redo recuperan/borran piezas; el `.fmap` escrito es JSON con `objects[].tagPath`, `Load` lee tanto JSON como el formato de lineas antiguo; los presets de `bots\forge_presets\` cargan; F8 (bots/Lua/loadouts) y el sensor/combate siguen como en §157.

## 158B. Fix del crash 0x004D7E86 al cargar bloodgulch (LAN): `IsCampaign()` era un falso positivo durante la carga

**Preservacion:** `opence_bots_donor.cpp`, `opence_bots_net.cpp` y `opence_bots_ballistics.hpp` **intactos**; la fisica/combate/BSP de §149-§157 no cambia (solo se anaden guardas de "mapa cargado").

**Sintoma (crash `f7b7cc84-b71b-4c1b-befc-81f5930367c2`):** al pulsar START GAME en el servidor LAN y empezar a cargar `bloodgulch` ("Network server started. Loading map Blood Gulch."), `0xC0000005` (lectura en `0x44`) en `haloce.exe` `0x004D7E86` (`1.0.10.621`). El build §157 (`dinput8.dll.bak_20261208_102932`) no lo hacia.

**Desensamblado (dumpbin sobre `C:\HALOCE\haloce.exe`):** `0x4D7E86` es `cmp word ptr [edi+20h],bx` dentro de `0x4D7E80`, un ayudante que lee posiciones de nodos de animacion (unico llamador: `0x568BA6`, dentro de la actualizacion del bipedo, que resta dos posiciones de nodo y las suma a la velocidad del objeto). Registros del `.dmp`: `edi=0x00000024`, `esi=0x40440028` (un `base_address` de `tag_instances` `0x817144`), `ebx=0`, `eip=0x4D7E86`, con `ExceptionInformation` = lectura de `0x44`. La pila contiene la ruta `tick 0x45C19D` -> `Objects::ObjectsUpdate` (nuestro hook de OpenSauce, `objectsyelo.cpp:211`) -> `blam::objects_update` (`0x4F87A0`) -> `object_update` (`0x4FB800`, retorno en `0x4FB8A5`) -> actualizacion del bipedo. Es decir: el motor actualizaba un bipedo cuya estructura de animacion/modelo ya no era valida.

**Causa raiz (probada con `C:\HALOCE\opence_bots_campaign.log`):** en plena carga de `bloodgulch` el log dice `[CAMPAIGN] Update pipeline: ... in_progress 1 MayAct 0`, `[CAMPAIGN] EnsureCampaignBots entry: campaign 1 ...` y `[CAMPAIGN] in_progress 0 -> 1: purge window armed`; es decir, `Map::IsCampaign()` devolvia **true** en un mapa multijugador. La deteccion antigua era:
`if(!scenario) return false; if(scenario->type != _scenario_type_multiplayer) return true;`
y durante la carga el puntero `Scenario()` aun es el del mapa anterior (`ui`/`c20`) o el del escenario recien empezado con `type == 0` (campaign) => **falso positivo**. Con `IsCampaignMap()` true se saltaba la guarda `if(!MayAct() && !IsCampaignMap())` y el pipeline de campana corria mientras el motor colocaba los objetos del mapa: la **purga de checkpoint** (`PurgeOrphanCampaignBipeds`, `object_delete` de bipedos sin jugador/actor) y el control de unidades (`CampaignControlTick`, `unit_control` + campos del `s_unit_datum`) se aplicaban sobre una tabla de objetos en construccion; el motor siguio actualizando un bipedo ya borrado/corrupto y callo en `0x4D7E86`.

**Correccion (mapa/`opence_bots_map.cpp` + `.hpp`):**
1. **`Map::IsMapLoaded()` (nueva):** exige `CacheFileGlobals()->cache_header.name[0]`, `cache_type != main_menu`, nombre corto distinto de `ui`, `Scenario()` no nulo, `scenario->structure_bsps.Count > 0`, `StructureBspIndex() >= 0` y `StructureBsp()` no nulo. Falso en la pantalla de carga, en el menu y en el lobby.
2. **`Map::IsCampaign()` (estricta):** exige `IsMapLoaded()`; devuelve **true solo si `cache_header.cache_type == campaign`** (dato leido del propio archivo del mapa, inmune al escenario obsoleto). Un `cache_type` multijugador solo se trata como Firefight si el escenario **es de tipo multijugador** y no tiene `netgame_flags` ni 4 spawns; un escenario de campana bajo un cache multijugador (carga a medias) devuelve **false**. El menu (`ui`, `cache_type` main_menu) nunca es campana.
3. **Purga blindada:** `PurgeOrphanCampaignBipeds` exige ademas `Map::IsMapLoaded()`.

**Blindaje de §158A (lo pedido por el informe):**
- **Paleta F6 perezosa:** `ForgeTagAt`, `ForgeItemCount`, `ForgeNativeBipedCount` y `ForgeNativeBipedName` devuelven `NONE`/`0`/`(none)` si `!Map::IsMapLoaded()`; nunca se recorre `tag_iterator` durante la carga ni en el menu.
- **Puente `opence.*`:** nuevo `MapReady()` (= `Map::IsMapLoaded()`); `raycast_solid` devuelve "sin impacto", `get_entities` una tabla vacia y `forge_spawn/forge_move/forge_set_transform/forge_delete/forge_clear/forge_get_tags`, `SensorTick` y `ApplyNavGoal` no hacen nada con el mapa a medias.
- **Overlay:** `DrawNametags`, `ApplyAimbot` y `ProbeLocalAim` salen si `!Map::IsMapLoaded()`.
- **Forge:** `ForgeTickWorld` exige `Map::IsMapLoaded()`.

**Diagnostico nuevo (campaign log):** `[MAP] InitializeForNewMap: map loaded %d campaign %d` (una vez por mapa) y `[MAP] map still loading: campaign pipeline disabled` (como maximo cada 2 s mientras `game_in_progress` sin mapa cargado).

**Verificacion:** `Release|Win32` con **0 errores** (`build_158b4_release.log`, `exit=0`; los intentos `158b`/`158b2`/`158b3` sirvieron para fijar `TagBlock` sin `.address`, la guarda de la purga e `IsCampaign()` por `cache_type`). DLL desplegada en `C:\HALOCE\dinput8.dll` con SHA-256 **`C6A2ADC22D15939E62513E79C8874942E62D31F6D11F304000A84058D4C8E821`** (1589760 bytes), identica a `bin\Release\Win32\Halo1_CE\dinput8.dll`.

**Descubrimiento operativo:** `C:\HALOCE\dinput8.dll` es un **hard link** al binario de salida (`fsutil hardlink list` lista ambos), asi que cada build de `build_win32.cmd` sustituye ya el DLL del juego; por eso el hash de destino coincide siempre con el nuevo y las copias `.bak` de esta ronda son identicas al build nuevo (`dinput8.dll.bak_20261208_105829`, `dinput8.dll.bak_20261208_110113`). Copia antigua real conservada: `dinput8.dll.bak_20261207_084625`.

**Blindaje extra de la purga:** ademas de `IsCampaignMap() && Map::IsMapLoaded()`, `PurgeOrphanCampaignBipeds` no borra objetos mientras no haya **unidad del jugador local** (`human_unit` nulo = pantalla de carga); si el llamante pide `clear_registry`, el registro si se vacia.

**Que buscar en runtime (usuario):** al iniciar el servidor LAN y cargar `bloodgulch` **no debe volver el crash**; en `opence_bots_campaign.log` aparece `[MAP] InitializeForNewMap: map loaded 0 campaign 0` (o `1/0`) y, si el motor informa `in_progress` antes de tener el mapa, `[MAP] map still loading: campaign pipeline disabled`; en ningun caso `campaign 1` en un mapa multijugador. F6 solo muestra la paleta con el mapa cargado; F8/Forge/Lua y el combate de campana siguen igual.

## 158C. Crash 0x004FBD24 en la carga de bloodgulch (LAN): el mod no hace nada hasta el primer tick real

**Preservacion:** `opence_bots_donor.cpp`, `opence_bots_net.cpp` y `opence_bots_ballistics.hpp` **intactos**; �149-�157 y �158A/�158B sin cambios de comportamiento (solo se anaden guardas de arranque).

**Sintoma (crash `ba15ba74-aed5-4f43-a03d-65c95b56a703`):** `0xC0000005` en `haloce.exe` `0x004FBD24` durante *"Network server started. Loading map Blood Gulch."*, sin llegar a escribir `[MAP] InitializeForNewMap` en `opence_bots_campaign.log`. El build �157 (`dinput8.dll.bak_20261208_102932`) cargaba el mapa.

**Desensamblado y minidump (verificado):**
- `0x004FBD24` es `mov edx,dword ptr [eax+78h]` dentro de `0x004FBC20`, el actualizador de animacion/nodos del objeto. Lee `eax` de `[[0x00817144] + (idx<<5) + 0x14]`, es decir el `base_address` de la instancia de tag `idx = ([objeto+0xCC] & 0xFFFF)`. Registros: `eax=0xCACA0000` (relleno de memoria sin inicializar) y `ExceptionInformation` = lectura de `0xCACA0078`.
- Pila: `tick 0x45C19D` -> `Objects::ObjectsUpdate` (nuestro hook de OpenSauce, `objectsyelo.cpp:211`) -> `blam::objects_update` (`0x4F87A0`) -> `object_update` (`0x4FB800`, `call 0x4FBC20` en `0x4FB8A0`). Handles en la pila: `0xE2700001` (objeto indice 1). Nuestra DLL solo aparece con `ObjectsUpdate+0x15` (el hook normal) y con fotogramas ya consumidos de `Map::IsMapLoaded`/`Menu::DrawNametags`; **no hay codigo nuestro en el fotograma que falla**.
- El campo leido es `s_object_data.animation` (`+0xCC`, BlamLib `s_object_datum_animation_data`); el objeto tiene un `+0xCC` que no es un handle de tag (`and eax,0xFFFF` da un indice fuera de los 2455 tags de `bloodgulch`), asi que la instancia leida es relleno `0xCA` y su `base_address` = `0xCACA0000`; `[0xCACA0078]` revienta. En el crash anterior (`0x004D7E86`, �158B) el mismo campo daba una instancia basura cuyo `+0x78` valia `0x24`.

**Que estaba haciendo el mod (y por que la regresion):** OpenSauce parchea `objects_update` en `0x4F89EE` para saltar a `Objects::Update`, es decir **nuestro `Update()` de componente corre DENTRO del bucle de objetos del motor**, entre su contabilidad y su recorrido de objetos. Durante la pantalla de carga el motor ya esta tickando objetos, asi que cualquier cosa del mod en esa ventana se ejecuta encima de una tabla de objetos a medio construir. En �158B se corto el pipeline de campana (purga + `unit_control`), y el crash dejo de ocurrir en `0x4D7E86` pero reaparecio en `0x4FBD24`: seguia habiendo trabajo del mod en esa ventana (bloque `Donor::` del `Update`, `Menu::Tick` con overlay/aimbot, `ForgeTickWorld`, `InitializeForNewMap` leyendo el escenario y el `tag_index` con `Map::OnMapLoad`/`Lua::OnMapLoad`).

**Correccion (�158C, solo `opence_bots_module.cpp`):**
1. **`MapIsStillLoading()`** = `game_in_progress() && !Map::IsMapLoaded()`.
2. **`Update()`**: si `MapIsStillLoading()` sale **antes de todo** (sin scan de donantes, sin `Menu::Tick`, sin `ForgeTickWorld`, sin `TraceStatus`), dejando como maximo `[MAP] map still loading: mod update suppressed` cada 2 s en `opence_bots_campaign.log`.
3. **`UpdateForServer()` / `UpdateForClient()`**: misma salida temprana (nada de `bots_update_actions`, `EnsureBotMachines`, `InjectActions`, `CampaignControlTick`).
4. **`InitializeForNewMap()` diferido:** si el mapa no esta cargado, marca `g_map_init_pending` y sale con `[MAP] InitializeForNewMap deferred: the map is not loaded yet`; el `Update()` del primer tick con el mapa cargado lo ejecuta (`[MAP] pending InitializeForNewMap runs now (map loaded)`). Asi `Map::OnMapLoad`, el escaneo de donantes y `Lua::OnMapLoad` (`forge_core`/`on_map_load`) solo corren con el mapa entero en memoria.
5. Se elimino el aviso redundante de �158B dentro de la rama `!MayAct() && !IsCampaignMap()` (ya no se alcanza en carga).

**Verificacion:** `Release|Win32` con **0 errores** (`build_158c_release.log`, `exit=0`). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`045FFE2FCF8736188D691CB2F61B3E97C795BBADD6744B70CFE835073B32A650`** (1590272 bytes); confirmado en los bytes: `map still loading: mod update suppressed`, `InitializeForNewMap deferred`, `pending InitializeForNewMap runs now`. Copia del build en `dinput8.dll.bak_20261208_112244` (el build �158B `C6A2ADC2...` quedo sustituido por el hard link).

**Que buscar en runtime (usuario):** al arrancar el servidor LAN y cargar `bloodgulch` no debe repetirse el `0xC0000005` de `0x4FBD24`; en `opence_bots_campaign.log` deben verse `[MAP] map still loading: mod update suppressed` y/o `[MAP] InitializeForNewMap deferred: the map is not loaded yet` seguidos, ya en partida, de `[MAP] pending InitializeForNewMap runs now (map loaded)` y `[MAP] InitializeForNewMap: map loaded 1 campaign 0`. F8/F6 y los bots vuelven a funcionar en cuanto el mapa esta cargado; en el menu (sin mapa) el mod sigue como siempre.
## 158D. Crash 0x004FBD24 en el mismo tick que InitializeForNewMap: Forge/Lua fuera del arranque y trazas por paso

**Preservacion:** `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp` y �149-�157 **intactos**.

**Evidencia (crash `0cffb2a3-b65a-4c5c-b0e7-215e8976b266`):** con �158C `MapIsStillLoading()` suprimio el update durante toda la carga sin crashear, y el `0xC0000005` de `0x004FBD24` ocurrio en el **mismo tick** que `[MAP] InitializeForNewMap: map loaded 1 campaign 0`, es decir **despues** de `Map::OnMapLoad()` y dentro de los pasos que van de ahi al final del initialize (escaneo de donantes, resets, `Lua::OnMapLoad`, purga, `EnsureBots*`).

**Minidump:** `eip=0x004FBD24` (`mov edx,[eax+78h]` dentro de `0x004FBC20`), `eax=0xCACACACA` (relleno de instancias de tag sin usar), lectura de `0xCACACB42`, `esi=0x40440028` (array de instancias, valor normal), `ebx=0x40066B08` (datum del objeto), handle en la pila `0xE2700001`. La cadena viva es la de siempre: `tick 0x45C19D` -> `Objects::ObjectsUpdate` (hook de OpenSauce) -> `blam::objects_update` -> `object_update` (`0x4FB800`) -> `0x4FBC20`. Es un objeto cuyo `s_object_data.animation` (`+0xCC`) apunta a una instancia de tag sin usar. No hay codigo nuestro en el fotograma que falla, pero **`InitializeForNewMap` estaba en la pila del mismo tick** (fotograma de `TraceFile` en `0x19D7D8`): lo que corre ahi comparte tick con el bucle de objetos.

**Lo que �158A a�adio a esa ventana y ahora se elimina:**
1. **`forge_core.lua` dejo de cargarse en `Lua::Initialize()`** (arranque). Nueva `Lua::EnsureForgeCoreLoaded()`: carga perezosa, una sola vez, la primera vez que se abre el menu **F6** o cuando el mapa lleva **30 ticks** jugables (`k_forge_core_delay_ticks`). `g_forge_core_loaded` se reinicia en `Initialize`/`Reload`.
2. **`Lua::OnMapLoad()` solo encola**: ya no llama a `LuaBridge::OnMapLoad()` ni a `on_map_load` dentro de `InitializeForNewMap`; guarda `g_pending_map` y marca `g_map_load_pending`.
3. **`Lua::ProcessPendingMapLoad()`** (llamada desde el `Update()` del modulo, solo con el mapa cargado): hace el reset del puente, y a los 30 ticks carga `forge_core.lua` y llama `on_map_load`. Un `Reload()` manual (F9) despacha al instante.
4. **Trazas por paso en `InitializeForNewMap`**: `[MAP] init step 1/8: seed + state reset`, `2/8: path/map layer reset`, `3/8: map layer read` (+ la linea `map loaded/campaign`), `4/8: donor scan`, `5/8: donor inject`, `6/8: Lua map load queued`, `7/8: purge`, `8/8: done`. Cada una con `fflush`, asi el proximo crash deja auditable el ultimo paso completado.
5. `Menu::Tick()` llama a `Lua::EnsureForgeCoreLoaded()` al abrir F6 (�158D), de modo que el store sigue disponible sin cargarse en el arranque.

**Verificacion:** `Release|Win32` con **0 errores** (`build_158d2_release.log`; `build_158d_release.log` fue el primer intento). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`69548358535F1899BD8E4566543410B76F337C5CA9430191D63F6BC76A924356`** (1590272 bytes). Confirmado en los bytes: `init step 1/8`, `init step 6/8: Lua map load queued`, `init step 8/8: done`, `map still loading: mod update suppressed`, `InitializeForNewMap deferred`.

**Que buscar en runtime (usuario):** al cargar `bloodgulch` en LAN, el log debe mostrar la secuencia `[MAP] init step 1/8 ... 8/8` (con `3/8` acompanado de `map loaded 1 campaign 0`); si vuelve a crashear, el ultimo `step` escrito identifica el paso exacto. `forge_core.lua` ya no se ejecuta al arrancar ni al cargar mapa: se crea al abrir F6 (o 1 s despues de entrar en partida), y `on_map_load` de los scripts se dispara en ese mismo momento. F8/F6 y los bots siguen igual.
## 158E. El objeto que rompe el bucle de objetos: gracia de 5 ticks, sonda `[TICK0]` y reparacion del handle de animacion

**Preservacion:** `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp` y �149-�157 **intactos**.

**Evidencia (crash `63487c41-a957-4947-bc3c-ced37d76c37d`):** `InitializeForNewMap` completo sus pasos 1/8..8/8 (`map loaded 1 campaign 0`) y el `0xC0000005` de `0x004FBD24` llego **despues**, en el primer `Update()` en partida LAN. Registros: `eax=0xCACA0000`, lectura de `0xCACA0078`, `esi=0x40440028` (array de instancias de tag, normal), `ebx=0x40066B08`, handle del objeto `0xE2700001`. Es decir: `s_object_data.animation` (`+0xCC`) contiene lo que no es un handle, el indice cae fuera de los tags del mapa y la instancia leida es el relleno `0xCA`.

**El objeto (de `core.bin`, 0x40066B08):** definicion `0xE84A06D6` = **tag 1750 de `bloodgulch`**, que en el indice del mapa es un **`weap`** (y 1751 es su `mod2`); posicion `(40.24, -79.12, -0.10)`, es decir un arma colocada por el escenario (`bloodgulch` tiene 2455 tags). Su `+0xCC` vale `0xBF7EF976` en esta partida y `0xBEEC483B` en la anterior: **basura distinta cada vez**, o sea un campo **nunca inicializado**, no un valor fijo. El engine lo recorre en `objects_update` (`0x4FB800` -> `call 0x4FBC20` en `0x4FB8A0`) y revienta al indexar `tag_instances` con ese valor.

**Que se cambia (�158E, solo `opence_bots_module.cpp`):**
1. **Ventana de gracia de 5 ticks.** `g_map_loaded_tick` se fija al terminar `InitializeForNewMap` y `InMapGraceWindow()` = `game_time_get() < g_map_loaded_tick + k_map_grace_ticks (5)`. Durante esa ventana `Update()`, `UpdateForServer()` y `UpdateForClient()` salen sin hacer nada del mod (ni donantes, ni menu/overlay, ni `Lua::ProcessPendingMapLoad`, ni `EnsureBot*`, ni `bots_update_actions`, ni `InjectActions`): el primer tick de red es del motor.
2. **Sonda `[TICK0]` (solo lectura).** `TraceObjectOneProbe()` escribe en `opence_bots_campaign.log` el estado del objeto indice 1 (definicion, tipo, `scale`, `animation`, posicion y direccion del datum) en `init start` (antes de nuestros pasos), al terminar `init step 8/8` y en cada tick de la gracia (`[TICK0] grace: tick N (+k of 5), mod inert`). Sirve para demostrar si el handle ya venia roto antes de que el mod tocase nada.
3. **Reparacion del handle invalido.** `RepairBrokenObjectAnimations()` (una vez por mapa, tambien reintentable si el indice de tags aun no esta listo) recorre la tabla de objetos y, para todo objeto cuyo `s_object_data.animation.definition_index` **no sea NONE** y su indice caiga fuera de `TagGroups::Index()->count`, lo pone a `NONE` (`0xFFFFFFFF`, que es lo que el motor comprueba en `0x4FBCF3` con `cmp eax,-1`). Se llama al principio de `InitializeForNewMap` (antes del bucle de objetos de ese tick) y en el `Update()` de la gracia / primer tick valido, siempre antes de que el engine recorra los objetos. Con el campo a NONE, `0x4FBC20` salta el bloque que indexa `tag_instances` y `0x004FBD24` no puede ejecutarse.

**Verificacion:** `Release|Win32` con **0 errores** (`build_158e5_release.log`; `158e` corrigio `animation.definition_index`/cast del puntero, `158e2`..`158e4` anadieron sonda y reparacion). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`3036A34559749823FF19459D47B863AAB68CB5E7C43465141D5B12AF3FF08B96`** (1592320 bytes). Confirmado en los bytes: `repair: object %d (def 0x%08X)`, `repaired %d object(s) with an invalid animation handle`, `[TICK0] %s: object 1 def=0x%08X`, `[TICK0] grace: tick`.

**Que buscar en runtime (usuario):** al cargar `bloodgulch` en LAN, el log debe mostrar `[TICK0] init start: object 1 def=0xE84A06D6 ... anim=0x...` y, si el handle venia roto, `[MAP] repair: object 1 (def 0xE84A06D6) had an invalid animation handle 0x... -> NONE` seguido de `[MAP] repaired 1 object(s) ...`; despues `[TICK0] grace: tick N (+0 of 5), mod inert` .. `(+4 of 5)` y a partir de ahi el mod vuelve a la normalidad. Si `init start` ya muestra `anim` basura, la corrupcion es anterior al mod (objeto del escenario mal inicializado) y la reparacion la neutraliza. Si aun asi hubiera crash, el ultimo `[TICK0]`/`[MAP]` escrito acota el tick exacto.
## 158F. Caja negra `opence_crash_hunt.log`, trazas del primer tick y reparacion restringida (nunca a bipedos)

**Preservacion:** `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp` y �149-�157 **intactos**.

**Evidencia (crash `263a6a94-d4d8-45c6-8b8c-408dffe0f8a2`):** los 5 ticks de gracia de �158E pasaron sin crash (`[TICK0] grace: tick 0..4 of 5, mod inert`, `object 1` con `anim=0xFFFFFFFF` tras la reparacion) y el `0xC0000005` volvio en el **primer tick en que el mod deja de estar inerte**: `eip=0x004D7E86` (`cmp word ptr [edi+20h],bx`), `edi=0x00000000`, lectura de `0x20`, `eax=0x40887500`, `esi=0x40440028`, `ecx=0x40066E7C`, `edx=0`.

**Lectura del minidump:** `0x40887500` es, segun el indice de `bloodgulch.map`, el `base_address` del **tag 1751 (`mod2`, el modelo del arma 1750)**; es el argumento de tag que `0x4D7E00` recibe y del que sale `edi = [tag+0x78] + nodo*0xB4`. Con `edi=0`, el campo `+0x78` del tag (la tabla de nodos que el cargador reubica) vale 0, asi que el fallo es "objeto con modelo/animacion cuyo puntero de nodos no esta relleno", no un indice de tag fuera de rango. En el crash anterior (�158B) el mismo punto daba `edi=0x24` por la misma causa con otra basura.

**Que se anade (�158F):**
1. **Caja negra dedicada `C:\HALOCE\opence_crash_hunt.log`** (`HuntLog()` en `opence_bots_module.cpp`, declarada en el `.hpp`): se abre en modo append en la primera llamada y hace **`fflush` tras cada linea**, de modo que la ultima linea ejecutada antes de una excepcion queda en disco. Se escribe solo en la ventana de interes (`HuntWindow()`: 40 ticks desde `g_map_loaded_tick`).
2. **Trazas granulares del primer tick** (`t=+N` = ticks desde el final de `InitializeForNewMap`):
   - `Update()`: `A: grace over, repair done`, `B/B2: Lua::ProcessPendingMapLoad`, `C/C2/C3: donor scan + inject`, `D: menu/forge done (mayact, campaign)`, `E: bots ensured (wanted/count/players)`, `F: brain done`, `G: inject done`, `H: traces done`.
   - `UpdateForServer()`: `S0: server hook in`, `S1: server brain done`, `S2: server machines done`, `S3: server inject done`, `S4: aimbot local`, `S5: server traces done`.
   - Lua: `lua: pending map load consumed`, `lua: bridge reset done`, `lua: dispatching on_map_load`, `forge_core: loading '<ruta>'`, `forge_core: loaded`, `lua: on_map_load done` (asi se ve si `forge_core.lua` o `on_map_load` llegan a ejecutarse antes del crash).
   - Reparacion: `repair: object N def=0x... type=T anim=0x... -> NONE`.
3. **La reparacion de `object.animation` ya no toca bipedos.** `RepairBrokenObjectAnimations()` salta `_object_type_biped`: el update de bipedo (`0x568B62` -> `0x4D7E00`) **no** comprueba el `-1` (a diferencia de `0x4FBC20`, que si lo hace con `cmp eax,-1`), asi que escribir `NONE` en la animacion de un bipedo lo llevaria a indexar la instancia `0xFFFF` y a leer un puntero de nodos basura. Los objetos no-bipedo (armas, escenario, equipo) siguen reparandose: es lo que dejo sano el objeto 1 durante la gracia.

**Verificacion:** `Release|Win32` con **0 errores** (`build_158f2_release.log`; `158f` anadio la caja negra). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`F58B1D4EC195081306CE422E05191D2812F4C6301B798D076C4786CA6C847156`** (1594880 bytes). Confirmado en los bytes: `opence_crash_hunt.log`, `[HUNT] t=+%ld A: grace over`, `[HUNT] t=+%ld S3: server inject done`, `[HUNT] forge_core: loading`.

**Que buscar en runtime (usuario):** tras cargar `bloodgulch` en LAN, `C:\HALOCE\opence_crash_hunt.log` debe contener, tick a tick, las lineas `[HUNT] t=+0..+5 A/B/B2/C/C2/C3/D/E/F/G/H` y `S0..S5`. Si vuelve el crash, la **ultima** linea del fichero identifica la llamada exacta que se estaba ejecutando (por ejemplo, si termina en `B: Lua::ProcessPendingMapLoad` sin `B2`, el culpable es el puente Lua; si termina en `S3: server inject done` sin `S5`, es el bloque de trazas/aimbot; si termina en `E: bots ensured`, es `EnsureBot*`). Con `type=T` en las lineas `repair:` se confirma que ya no se toca ningun bipedo.
## 158G. El hueco D -> E era el `return` temprano; la instancia de tag valida con `base_address = 0`

**Evidencia (crash `8f60d70a-d80f-4fc2-a099-33606559878a` + `opence_crash_hunt.log`):** el log termino en `[HUNT] t=+5 D: menu/forge done (mayact=0 campaign=0)` sin llegar a `E`. Auditado el codigo, entre `D` y `E` esta **solo** esto:

```
if(!MayAct() && !IsCampaignMap())
{
    TraceStatus();
    return;
}
```

Con `Count = 0` en LAN, `MayAct()` es false ("bots are disabled (Count is 0)"), asi que se toma esa rama: `E` (`EnsureBot*`) **no se imprime nunca por diseno**, no porque se hubiera ejecutado algo antes del crash. `TraceStatus()` es solo log (`TraceFile` + `TraceHuman` + `TraceBrainGate`, todo lecturas), de modo que el fallo ocurre despues, en el bucle de objetos del motor, con el mod ya inerte.

**Minidump:** `eip=0x004FBD24`, `ebx=0x40066B08` (el mismo objeto: definicion `0xE84A06D6` = tag 1750, `weap`), y ahora **`eax=0x00000000`** con la lectura en `0x78`. Es decir, la instancia de tag del handle de animacion tiene **`base_address = 0`**: el indice cae dentro de la tabla pero su tag no tiene datos en memoria. En los tres dumps el valor leido fue `0xCACACACA`, `0xCACA0000` y `0x00000000`: la tabla de instancias se esta rellenando/vaciando mientras el motor ya recorre objetos.

**Cambios (�158G, solo `opence_bots_module.cpp`):**
1. **Trazas `D1`, `D2`, `D3`** en la rama temprana: `D1` al entrar (mayact=0, campaign=0), `D2` al terminar `TraceStatus` y volver al bucle del motor, `D3` cuando se pasa de la comprobacion. Con ellas el proximo log distingue "murio dentro de TraceStatus" de "murio en el bucle del motor".
2. **La reparacion comprueba tambien la instancia.** Antes solo miraba que el indice estuviera dentro de `TagGroups::Index()->count`; ahora, si el indice es valido pero `Yelo::TagGroups::Instances()[indice].base_address` es nulo, tambien se considera roto y se pone a `NONE` (asi `0x4FBC20` salta el bloque y `0x004FBD24` no se ejecuta).
3. **La reparacion corre en todos los ticks de los primeros 60** (`k_anim_repair_ticks`), no una sola vez: el motor reescribe `object.animation` cuando reinicializa objetos (por eso el campo volvia a estar roto tras repararlo). Sigue ejecutandose **antes** de que el motor recorra los objetos (nuestro `Update()` corre dentro de `objects_update`, antes del bucle) y **sigue saltando los bipedos** (`_object_type_biped`), cuyo update no tolera `NONE`.

**Verificacion:** `Release|Win32` con **0 errores** (`build_158g2_release.log`; `158g` anadio las trazas D1-D3 y el barrido por ticks). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`662370D486E221ADF1F69CBD638BA35C82F107FE839E0537B423E632644070CF`** (1595392 bytes). Confirmado en los bytes: `D1: early return branch`, `D2: TraceStatus done`, `anim=0x%08X -> NONE`.

**Que buscar en runtime:** en `opence_crash_hunt.log`, tras `D` deben salir `D1` y `D2` (rama temprana con Count=0) y luego, si el motor llega al bucle de objetos sin crash, la partida sigue; si el arreglo actua se vera `[HUNT] repair: object N def=0x... type=T anim=0x... -> NONE` para el arma del escenario cada vez que el motor la reinicialice. Si vuelve a crashear, el ultimo `D1`/`D2` confirma que murio en el motor y no en el mod.
## 158H. Sondas de integridad de `object 1` en B2/C3/D2 y auditoria del bloque B..D

**Evidencia (crash `d1a0f092-4592-441c-80f7-166ab11ff08b` + `opence_crash_hunt.log`):** en el tick `+5` el log muestra `A: grace over, repair done`, luego `B/B2`, `C/C2/C3`, `D` y `D1/D2`, y el `0xC0000005` de `0x004FBD24` llega **despues** de `D2`, en el bucle de objetos del motor. Minidump: `ebx=0x40066B08`, `esi=0x40440028`, **`eax=0x538760FB`** y lectura de `0x53876173` (`[eax+0x78]`); es decir, la instancia de tag del handle de animacion de ese objeto contiene un **puntero basura tipo heap** (en otros dumps fue `0xCACACACA`, `0xCACA0000`, `0`).

**Auditoria del tramo B..D (linea por linea):**
- `Lua::ProcessPendingMapLoad()` en el tick +5 solo ejecuta el *bridge reset* (`LuaBridge::OnMapLoad()`); el despacho de `forge_core.lua` y de `on_map_load` espera `k_forge_core_delay_ticks = 30` ticks, asi que **no** se ejecuta en +5. `LuaBridge::OnMapLoad()` hace `memset` de las tablas propias (`g_goals`, `g_events`, `g_jump_cooldown`, `g_blocked`, `g_forge[128]`), `g_last_spawn = null` y `strcpy_s(g_map_name, ..., CurrentMapName())`; no hay ninguna escritura al motor.
- `Donor::ScanOnMapLoad()` / `InjectOnMapLoad()`: solo IO de ficheros (`*.yelo`), vectores propios y `Log()`; `InjectOnMapLoad` retorna en la primera linea (�141). No toca `tag_index`, ni `Instances()`, ni objetos.
- `Menu::Tick()` / `ForgeTickWorld()`: con `g_forge_active = false` y sin F6/F8 abiertos, `ForgeTickWorld` sale y `Menu::Tick` no dibuja panel (solo `DrawNametags`/`ApplyAimbot`/`ProbeLocalAim`, todos con guardas de mapa y lecturas; el aimbot solo escribe los vectores de la unidad local, que aun no existe).
- `ProcessHotkey()`: `return;` inmediato.
Ninguno de ellos escribe `object+0xCC` ni la tabla de instancias. Por eso �158H **anade sondas** en vez de "arreglar a ciegas": hay que ver cual de los tres tramos cambia el valor.

**Cambios (�158H, solo `opence_bots_module.cpp`):**
1. `TraceObjectOneProbe()` ahora registra tambien **`animBase`**: el `base_address` de la instancia de tag a la que apunta el handle de animacion de `object 1` (leyendo `TagGroups::Instances()[indice].base_address`), ademas de def/tipo/scale/anim/posicion.
2. La sonda se llama **despues de cada tramo** en el tick: `after B2 (lua)`, `after C3 (donor)`, `after D (menu/forge)` (y ya estaba en `init start`, `after init` y en cada tick de gracia). Con eso, el proximo log dira exactamente en cual de los tres tramos cambia `anim`/`animBase` y, si no cambia en ninguno, que la escritura la hace el motor despues de nuestro `Update()`.

**Verificacion:** `Release|Win32` con **0 errores** (`build_158h_release.log`). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`CB7ABF540B37998516D00666772472E44E643DEB3D3E6C9C7CA1E25CAE6A2E1A`** (1596416 bytes). Confirmado en los bytes: `after B2 (lua)`, `after C3 (donor)`, `after D (menu/forge)`, `animBase=0x%08X`.

**Que buscar en runtime:** en `opence_bots_campaign.log`, la secuencia del tick +5 debe ser `[TICK0] after B2 (lua): object 1 ... anim=0x... animBase=0x...`, `[TICK0] after C3 (donor): ...` y `[TICK0] after D (menu/forge): ...`. Comparando los tres `anim`/`animBase` con el de la gracia (`anim=0xFFFFFFFF`) se ve el tramo exacto que cambia el objeto; si los tres son iguales y el crash ocurre igual, la escritura es del motor (fuera del mod) y el siguiente paso es restaurar el campo justo antes del bucle con un hook en `0x4FBC20`.
## 158I. El objeto 1 cambia entre C3 y D: sondas D0a..D0d y overlay/aimbot solo con partida en curso

**Evidencia (log del usuario, tick +5, `object 1` = `0x40066B08`, def `0xE84A06D6` = `weap` 1750, pos `(40.24, -79.12, -0.15)`):**

| sonda | type | scale | anim |
|---|---|---|---|
| `after C3 (donor)` | `0x2` | `0x3F800000` (1.0) | `0xFFFFFFFF` (sano) |
| `after D (menu/forge)` | `0xFFFFFFFF` | `0xFFFFFFFF` | `0x3E495CC7` |

El campo `+0xCC` pasa de `NONE` a **`0x3E495CC7`, que es un `float` (0.1967), no un handle**, y `type`/`scale` quedan a `-1` (`0xFFFFFFFF`): el datum no es que tenga un handle malo, es que **su memoria ha sido reescrita/reciclada**. El tramo exacto es `ProcessHotkey(); Menu::Tick(); MenuHost::ForgeTickWorld();` (entre `C3` y `D`).

**Analisis de ese tramo:**
- `ProcessHotkey()` es `return;` inmediato (�143).
- `MenuHost::ForgeTickWorld()` ya exige `g_forge_active`, que es false sin F6 ? sale.
- `Menu::Tick()`: con `g_open=false` oculta el panel y aun asi ejecuta, **cada ~100 ms**, `DrawNametags()`, `ProbeLocalAim()` y `ApplyAimbot()`. Los tres escriben/tocan estado del mundo cuando el juego aun no tiene unidad local (`mayact=0`, jugador sin spawnear): `DrawNametags` recorre jugadores y unidades y calcula camara/DIB, `ProbeLocalAim` lee el arma local, `ApplyAimbot` escribe `aiming_vector`/`looking_vector` de la "unidad local"... que aun no existe. Cualquier puntero nulo o unidad a medio crear ahi acaba en una escritura en memoria del juego: `0x40066B08` es el **primer slot del pool de objetos** (`0x40000000+0x66B08`), justo donde aterrizaria un puntero base mal calculado.
- Ni `forge_core.lua` ni `on_map_load` corren en +5 (�158D los retrasa 30 ticks) y el donor no inyecta (�141); el estado vacio del mapa en `preload` (`''`, sin `.yelo`) no deja punteros: solo deja `g_files` vacio y `last_name=''`.

**Cambios (�158I, pequenos y verificables):**
1. **Sondas `D0a`..`D0d`** alrededor del tramo, con la misma sonda de integridad (`TraceObjectOneProbe`, que imprime `def/type/scale/anim/animBase/pos`): `D0a before hotkey`, `D0b after hotkey`, `D0c after Menu::Tick`, `D0d after ForgeTickWorld`. Con eso el proximo log dice **cual de las tres llamadas** reescribe `0x40066B08` (si el valor cambia en `D0c`, es `Menu::Tick`; si no cambia en ninguna y cambia en `after D`, seria el propio `HuntLog`/sonda o el motor).
2. **`Menu::Tick()` ya no toca el mundo sin partida en curso:** el bloque de overlay (`DrawNametags`, `ProbeLocalAim`, `ApplyAimbot`) queda dentro de `if(Yelo::blam::game_in_progress())`. El panel F8/F6 y sus teclas siguen funcionando igual; solo se evita que el overlay/aimbot trabajen antes de que exista una partida con unidad local.

**Verificacion:** `Release|Win32` con **0 errores** (`build_158i_release.log`). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`D7F87552730931710C5FED9EB6EAEFCEB4D0C6642F1B09ABC1FCD32B79DF6CC0`** (1596416 bytes). Confirmado en los bytes: `D0a before hotkey`, `D0b after hotkey`, `D0c after Menu::Tick`, `D0d after ForgeTickWorld`.

**Que buscar en runtime:** en `opence_bots_campaign.log`, el tick +5 debe imprimir las cuatro sondas `D0a..D0d`. Si `object 1` sigue sano en `D0d` y solo aparece roto en `after D`, la escritura no es de `Menu::Tick` (mirar `HuntLog`/sonda siguiente o el motor). Si se rompe en `D0c`, `Menu::Tick` es el culpable y el siguiente paso es aislar cual de `DrawNametags`/`ProbeLocalAim`/`ApplyAimbot` (ya sin partida en curso no deberian ejecutarse, asi que el crash deberia desaparecer con este build).
### 158I (resultado) - `ForgeTickWorld()` no era inerte con Forge apagado

**Evidencia del log (`opence_bots_campaign_2.log`, tick +5):** `D0a`/`D0b`/`D0c` conservan el objeto 1 sano (`type=0x2`, `scale=0x3F800000`, `anim=0xFFFFFFFF`); **`D0d after ForgeTickWorld`** lo deja `type=0xFFFFFFFF`, `scale=0xFFFFFFFF`, `anim=0x3F687704` (un `float`, no un handle) y asi sigue en `after D`; el crash `0x4FBD24` llega despues, en el bucle de objetos.

**Causa exacta:** `ForgeTickWorld()` tenia **dos bloques**. El primero estaba guardado por `if(g_forge_active && Map::IsMapLoaded())`, pero el segundo **se ejecutaba siempre**:

```
const s_unit_datum* human = ForgeHumanUnit();
if(!human) return;
for(e = 0; e < 16; e++) { ... g_forge_enemy_units[e] ... DeliverControl(enemy, ...); }
```

`g_forge_enemy_units[16]` **nunca se limpiaba al cambiar de mapa**, asi que conservaba handles de unidades forjadas en una partida/mapa anterior. En el mapa nuevo esos handles se resolvian (`object_get_and_verify_type`) y se les aplicaba `DeliverControl` ? `unit_control`, que escribe un `s_unit_control_data` completo en la unidad resuelta: con un handle reciclado eso cae sobre **otro objeto del pool** (`0x40066B08` es su primer slot), que es justo lo que muestra la sonda (`type`/`scale` a `-1` y una basura `float` en `+0xCC`).

**Parche minimo (dos lineas de logica):**
1. `ForgeTickWorld()` sale en la primera linea si `!g_forge_active` (`[HUNT] ForgeTickWorld inert (g_forge_active=0), no world access`, 3 veces como maximo). Sin Forge no hay enemigos forjados ni freeze, asi que no se pierde nada y el bloque de enemigos ya no corre nunca fuera de Forge.
2. `InitializeForNewMap()` limpia `g_forge_enemy_units[0..15]` a `NONE`: los handles de un mapa no se resuelven en el siguiente.

**Verificacion:** `Release|Win32` con **0 errores** (`build_158j2_release.log`). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`FD5803C2C55742D5BCFDD9A9F472901B8B52DBC0F82BFC8082AA14416329277C`** (1596928 bytes). Confirmado en los bytes: `ForgeTickWorld inert (g_forge_active=0)`.

**Que buscar en runtime:** en `opence_bots_campaign.log`, el tick +5 debe mostrar `D0a..D0d` con `object 1` **sano en las cuatro** (`type=0x2`, `scale=0x3F800000`, `anim=0xFFFFFFFF`) y `[HUNT] ForgeTickWorld inert (g_forge_active=0), no world access`; despues, `D1`/`D2` y el bucle de objetos deben seguir sin crash. Si `D0d` vuelve a romperse, el siguiente paso es sondar dentro del bloque de enemigos (ya sin `g_forge_active` no deberia ejecutarse nada ahi).
## 158J. Resultado de �158J2 (objeto 1 sano hasta t=+40) y crash al abrir el submen� del F6

**Resultado de �158J2 (doble guarda de `ForgeTickWorld`):** con `FD5803C2...`, en `bloodgulch` LAN el objeto 1 (`0x40066B08`, `weap` 1750) se mantiene **sano** (`type=0x2`, `scale=0x3F800000`, `anim=0xFFFFFFFF`) desde el tick +5 hasta `t=+40` y el `0xC0000005` de `0x004FBD24` **ya no ocurre**: la causa era el bloque de enemigos forjados de `ForgeTickWorld()` (corria sin `g_forge_active` y usaba handles de `g_forge_enemy_units` de un mapa anterior) + que `InitializeForNewMap` no limpiaba ese array. Ambas cosas corregidas (�158I resultado).

**Nuevo crash, al abrir/cambiar el submen� del F6:** `0xC0000005` en `C:\HALOCE\dinput8.dll` **RVA `0x00032154`** (`ExceptionModuleBase` `0x6ee20000`), `MapName` `bloodgulch`. Resuelto con el PDB: `0x32154 = Yelo::OpenCE::Bots::Menu::MenuSignature + 0x64` (`opence_bots_menu.cpp:909`), es decir el bucle `for(const char* p = a; *p; p++)` de la firma del panel.

**Causa:** en `ForgeTick()` el n�mero de filas se calculaba **al principio**:
```
const int count = (g_forge_submenu == 0) ? 16 : (g_forge_submenu == 1) ? 12 : 10;
```
pero el submen� cambia **despu�s** (con `Tab` y con `Enter`/flecha en la propia fila `> Submenu`). Al pasar, por ejemplo, de `1 Palette/Spawn` (16 filas) a `3 .fmap/Presets` (10 filas), `count` segu�a valiendo 16 mientras la rama del nuevo submen� solo rellenaba `forge_lines[0..9]`: `MenuSignature` dereferenciaba `forge_lines[10..15]`, **punteros locales sin inicializar**, y la AV llegaba al leer `*p`.

**Parche m�nimo (`opence_bots_menu.cpp`, sin tocar `Menu::Tick`):**
1. `count` deja de ser `const` y se **recalcula tras el manejo de entrada** (Tab y fila `Submenu`), con re-clamp de `g_forge_selected` a `[0, count-1]`, antes de construir las filas y de llamar a `MenuSignature`/`Draw`.
2. Las tres tablas de filas se **inicializan** al entrar (`forge_value[fi][0]=0`, `forge_lines[fi]=""`, `forge_values[fi]=""` para 0..15): aunque un cambio futuro deje huecos, la firma y el dibujo nunca leen un puntero basura.

**Verificacion:** `Release|Win32` con **0 errores** (`build_158j3_release.log`). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`92E12C0AA21BA236B80BB7FD39B6DC1C70C3C64407EA2E558DDAE249368EA04D`** (1596928 bytes).

**Que buscar en runtime:** abrir F6 y cambiar de submen� con `Tab` y con `Enter`/flechas sobre `> Submenu` en las tres vistas: no debe haber crash y el panel debe redibujarse con el n�mero de filas correcto (16 / 12 / 10). El resto (objeto 1 sano, sin `0x4FBD24`) debe seguir igual.
## 158K. Submen� estable (resultado de �158J3) y crash en `Redo`: `object_delete` sobre handles ya muertos

**Resultado de �158J3:** con `92E12C0A...` el panel F6 abre y cambia entre las tres vistas (16 / 12 / 10 filas) sin crash: el `count` se recalcula tras el manejo de entrada y las tablas `forge_lines/forge_values/forge_value` se inicializan al entrar, asi que `MenuSignature` nunca recorre punteros sin inicializar. El objeto 1 sigue sano y no reaparece el `0x4FBD24`.

**Nuevo crash (Redo, dos pulsaciones):** `0xC0000005` en `haloce.exe` **`0x004F94F8`** (`MapName` `bloodgulch`). `0x4F94E0` es **`object_delete`** (K_OBJECT_DELETE), asi que `0x4F94F8` es esa funcion: el fallo esta en **borrar un objeto**.

**Secuencia del log:** `Forge Mode ON` -> spawn de `vehicles\c gun turret\c gun turret_mp` (`0xE2D40061`) -> varios `grabbed object index 97` -> el vehiculo/torreta **desaparece** (destruido o fuera del mundo) -> submenu `2 Transform/Precision`, `Selected Handle: 0`, y al pulsar `Redo` por **segunda** vez, crash.

**Causa:** `Redo` del store Lua (`forge_dispatch("REDO")` -> `apply_snapshot`) llama a **`opence.forge_clear()`**, que en C++ es `ForgeClearAll()`: recorria el registro de piezas Forge y llamaba a `Yelo::blam::object_delete(g_forge[i].handle)` **sin comprobar que el objeto siguiera vivo**. Si la pieza ya habia sido destruida/reciclada (la torreta que desaparecio), el handle era obsoleto y `object_delete` revienta dentro del motor en `0x4F94F8`. `ForgeDeleteHandle` (`forge_delete`) tenia el mismo defecto.

**Parche defensivo (�158K, `opence_lua_bridge.cpp`):**
1. `ForgeClearAll()` valida cada handle antes de borrar: `ObjectOf(handle)` (indice + sal + puntero del header) y ademas descarta los objetos marcados `_object_damage_flag_destroyed_object`. Solo los vivos llegan a `object_delete`; el resto **solo se desregistra** (el `memset` de la entrada se hace igual) para que el historial pueda seguir avanzando.
2. `ForgeDeleteHandle()` aplica la misma comprobacion antes de borrar.
3. Sondas en la caja negra: `[HUNT] forge_clear: begin (N entries)`, `[HUNT] forge_clear: handle 0x%08X already gone (obj %p), unregistered only`, `[HUNT] forge_clear: deleted N, skipped M` y `[HUNT] forge_delete: handle 0x%08X (obj %p, destroyed D)`.

**Verificacion:** `Release|Win32` con **0 errores** (`build_158k2_release.log`; `158k` corrigio el include de `damage.hpp` para los flags). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`3003CA3342ABEB7BA04D4E2D244DA8D117AA275929A3922675F4C06F654045AC`** (1597440 bytes). Confirmado en los bytes: `forge_clear: begin`, `forge_clear: handle 0x%08X already gone`, `forge_delete: handle 0x%08X`.

**Que buscar en runtime:** con Forge Mode ON, spawnear una torreta, mover/coger piezas, dejar que alguna desaparezca y pulsar `Redo` (varias veces) y `Undo`: no debe crashear. En `opence_crash_hunt.log` se vera `forge_clear: begin` y, si alguna pieza ya no existia, `handle 0x... already gone (obj 00000000), unregistered only` con el recuento `deleted/skipped`; ninguna llamada a `object_delete` recibe ya un datum muerto.
## 158L. `auto_nav_forge.lua` pilotaba al humano y se recargaba en bucle

**Evidencia (`opence_crash_hunt_5.log` / `opence_bots_campaign_5.log` / captura):** con `auto_nav_forge.lua` en `[ON]` y el humano en **rojo (`team == 1`)**, el jugador pierde el control, salta y avanza sin poder frenar; el log muestra ciclos de `pending map load consumed (map '', tick 5384/5799/6819/6839/7143)` ? `bridge reset done` ? `dispatching on_map_load`: **`Reload()` repetido**, y como `Reload()` ejecuta `OnMapLoad("")`, cada vuelta re-despacha el callback.

**1) Por que se pilotaba al humano (script):** `steer_bots()` identificaba al humano con
```
for _, e in ipairs(ents) do if e.kind == 0 and e.team == 0 then human = e break end end
```
es decir **"un bipedo del equipo 0"**. En Slayer/Team Slayer el jugador puede estar en `team 1`: `human` quedaba nulo (no hay team 0) o apuntaba a un **bot**, y el bucle siguiente repartia `opence.set_bot_nav_goal(e.slot, ...)` a **todas** las entidades con `slot`, incluida **la unidad del humano**. El modulo aplicaba esa meta en `LuaBridge::ApplyNavGoal()` escribiendo `facing/aiming/looking` y `throttle.i = 0.85` en el control de esa unidad: de ahi el movimiento y el salto sin control.

**2) Por que alternaba `[ON]`/`[OFF]` y se recargaba:** el unico sitio que cambia el flag es `Lua::SetScriptEnabled()` (menu F8), y cada cambio va seguido de `Lua::Reload()` en `Activate()`. `Reload()` hacia `Dispose()+Initialize()+OnMapLoad("")` **sin limite**, asi que cualquier repeticion de la tecla (o del pedido) recargaba la VM y volvia a despachar `on_map_load` en el mismo tick, dando la sensacion de que el script se encendia y apagaba solo.

**Cambios (�158L):**
1. **Script (`C:\HALOCE\bots\scripts\auto_nav_forge.lua`, copia previa `auto_nav_forge.lua.bak_158L`):** el humano se obtiene de **`bots.get_players()` ? `p.human` ? `p.unit`/`p.slot`**; `steer_bots` salta `e.handle == human_handle` **y** `e.slot == human_slot`, de modo que ni la unidad ni el slot del jugador reciben `set_bot_nav_goal`/`clear_bot_nav_goal`.
2. **C++ (`opence_lua_bridge.cpp`):** `ApplyNavGoal()` compara la unidad recibida con la del jugador local (`LocalUnitHandle()` + `object_get_and_verify_type`, y tambien su `player_index`) y **se niega** a aplicar la meta si coincide, con linea `[HUNT] nav_goal: slot N refused (unit is the local player)`. Es la misma guarda dura que ya tenia `SensorTick`.
3. **Sondas de metas:** `[HUNT] nav_goal: set slot N -> (x y z) mode M (tick T)` y `[HUNT] nav_goal: cleared slot N (tick T)`.
4. **Estado de scripts:** `[HUNT] script '<nombre>' -> [ON]/[OFF] (tick T)` en cada cambio real de `SetScriptEnabled`.
5. **`Reload()` como maximo una vez por tick de juego** (`static last_reload_tick`): `[HUNT] lua: reload requested (tick T)` / `[HUNT] lua: reload ignored (same tick T)`. Corta el bucle de recargas/`on_map_load` dentro de un mismo tick.

**Verificacion:** `Release|Win32` con **0 errores** (`build_158l2_release.log`). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`9E5CB8AF0D0B0BD545C7F71F1AAB41FC36FA6025ECE3C0FD24F180617E91E534`** (1598464 bytes). Confirmado en los bytes: `nav_goal: set slot`, `nav_goal: cleared slot`, `nav_goal: slot %d refused (unit is the local player)`, `script '%s' -> %s`, `lua: reload ignored (same tick`.

**Que buscar en runtime:** con `auto_nav_forge.lua` en `[ON]` y el humano en rojo, el jugador **conserva el control** (sin saltos ni avance) y `opence_crash_hunt.log` solo muestra `nav_goal: set/cleared` para slots de bots; si apareciera `nav_goal: slot N refused (unit is the local player)` es que un script lo intento y el modulo lo bloqueo. El estado del script ya no cambia solo: cada cambio real deja `script 'auto_nav_forge.lua' -> [ON]/[OFF] (tick T)` y las recargas repetidas dentro del mismo tick salen como `lua: reload ignored (same tick T)`.
## 158M. `nav_cache` vacia, equipos que no volvian al apagar y aliados de Infection

**1) `nav_cache` vacia (`auto_nav_forge.lua`).** `save_nav()` salia si `MAP_KEY == ""`, y `MAP_KEY` solo se asignaba en `on_map_load(map_name)`. Si el script se activa **despues** de cargar el mapa (o el callback llega con nombre vacio), no hay clave y nunca se escribe el `.lua` del grafo - de ahi la carpeta vacia en MP, campana y `.yelo`.

Cambios en el script (copia previa `auto_nav_forge.lua.bak_158M`):
- `ensure_map_key()`: si `MAP_KEY` esta vacio lo resuelve con **`opence.get_map_name()`** (ya devuelve el nombre corto del cache, valido tambien para `.yelo` y campana) y lo registra (`[auto_nav] map key: <mapa>`).
- `on_tick()` ahora resuelve la clave al principio y, si es la primera vez que la conoce, **carga el grafo de ese mapa** (`nav_loaded`), aunque `on_map_load` no haya llegado.
- `save_nav()` ya no sale en silencio: si no hay nombre deja `nav no guardado: el mapa aun no tiene nombre`.
- Recuentos en los logs: `nav guardado: <ruta> (N nodos, M aristas)` y `nav cargado: <ruta> (N nodos, M aristas)` con `count_edges()` (aristas simetricas contadas una vez). El guardado automatico cada 300 ticks y el boton *Save Nav* de F8 usan la misma ruta.

**2) Equipos que no volvian al poner `[OFF]` (CTF).** Los scripts que cambian equipos son `vip_escort.lua` (`set_bot_team(slot, vip_team)`) e `infection_alpha.lua` (sobrevivientes/zombies); `squad_ai_sync.lua` solo lee equipos y `bodyguard_follow_me.lua` no los toca. El problema estaba en el **puente**: `bots.set_bot_team(i, -1)` significaba "equipo balanceado" (el que tenga menos jugadores). En CTF eso devolvia a los bots al bando con menos gente, que solia ser **el del humano**: seguian siendo aliados y parecia que no se restauraba nada.

Cambio en C++ (`BotSetBotTeam`, `opence_bots_lua.cpp`): se guarda por bot el equipo que tenia **antes** del primer `set_bot_team` con equipo explicito (`g_script_saved_team[bot]`); `set_bot_team(i, -1)` restaura **ese** equipo (no el balanceado) y deja `[HUNT] team: bot N restored to team T (tick T)`. Solo si el script nunca cambio el equipo se mantiene el comportamiento anterior.

**3) Infection: los aliados no atacan al humano.** Es comportamiento esperado: `infection_alpha.lua` pone a los supervivientes en el equipo del humano (`0`), y `game_team_is_enemy` no considera enemigo al mismo equipo, asi que no le disparan. Los "azules" vuelven a ser enemigos porque son del otro equipo. Para que el humano sea atacado hay que dejarlo **sin companeros** de equipo (poner a todos los bots en el equipo 1 o en `-1`), no es un fallo del puente.

**Verificacion:** `Release|Win32` con **0 errores** (`build_158m_release.log`). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`8A272249829C076C94314F886D42F6924F471ECDAFDDDD11ACC8C05CD6544B25`** (1598464 bytes). Confirmado en los bytes: `team: bot %d restored to team %d`.

**Que buscar en runtime:** al activar `auto_nav_forge.lua` en cualquier mapa debe aparecer `[auto_nav] map key: <mapa>` y, al guardar, un archivo en `C:\HALOCE\bots\nav_cache\<mapa>.lua` con `(N nodos, M aristas)` en el log; en CTF, al poner `vip_escort`/`infection` en `[OFF]` los bots vuelven a su equipo original (`[HUNT] team: bot N restored to team T`) y los enemigos siguen siendolo.
## 158N. Paso 0 del puente Lua: `map_ready`, entidades con padre/definicion, armas e inventario

**Alcance:** solo las consultas/acciones minimas para que los scripts maestros de combate/armas/vehiculos/mapa funcionen, con las guardas ya existentes (`MapReady()`, `LocalUnitHandle()`, scripts `[OFF]` de arranque, sin tocar al humano). `opence_bots_donor.cpp`, `opence_bots_net.cpp` y `opence_bots_ballistics.hpp` intactos.

**1) `opence.map_ready()`** (`opence_lua_bridge.cpp`): `MapReady() && game_in_progress()`. Falso en pantalla de carga, menu, lobby y transiciones; verdadero solo con mapa cargado y partida corriendo.

**2) `opence.get_entities()` ampliado:** cada entidad lleva ahora **`parent`** (handle del `parent_object_index`: vehiculo o portador) y **`definition`** (handle del tag de definicion), ademas de `slot/id/handle/kind/x/y/z/vx/vy/vz/yaw/team/in_combat/stuck`. Con `parent` un script sabe si un bipedo va montado; con `definition` distingue arma/vehiculo/bipedo por tag sin adivinar por nombre.

**3) `bots.get_weapon_info(weapon_handle)`:** valida el handle con `object_get_and_verify_type<s_weapon_datum>` (indice + sal) y devuelve `{handle, definition, heat, overheated, trigger, ammo, reserve}` a partir de `weapon.heat` (+0x23C), `weapon.flags` (+0x22C, bit 0 sobrecalentado), `primary_trigger`, y `magazines[0]` (`rounds_loaded` / `rounds_unloaded`). Nil si el handle no es un arma viva.

**4) `bots.get_inventory(unit_handle | bot_index)`:** resuelve la unidad con `ResolveBotUnit()` (por indice de jugador con `local_player_index < 0`, o por handle) y **rechaza la unidad del jugador local** comparando su `player_index` con el jugador local. Devuelve un array `{slot, handle, definition, active}` por arma de `unit.weapon_object_indices[0..3]` y el campo `current` (`unit.current_weapon_index`).

**5) `bots.equip_weapon(target, weapon_handle)`:** solo cambia el arma **activa** (`current_weapon_index`) a una que la unidad **ya lleve**; si no la lleva no fuerza el inventario (el rig es del motor) y registra `[HUNT] equip: refused (0x. is not carried by the bot)`. Nunca acepta la unidad del jugador (`[HUNT] equip: refused (target N is not a bot unit)`).

**6) `bots.drop_weapon(target, weapon_handle)`:** si el arma esta en el inventario, la saca de `weapon_object_indices` (y baja `current` si era la activa), le limpia `parent_object_index`/`parent_node_index` y la deja en el mundo; **no** llama a `object_delete` (borrar desde Lua ya causo el crash de `Redo`). Log `[HUNT] drop: bot N released weapon slot S (0x.)`.

**Verificacion:** `Release|Win32` con **0 errores** (`build_158n3_release.log`; `158n` corrigio el include de `weapon_structures.hpp` y una comprobacion redundante de `player_index`). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`D8FD3AEB7DAF78C3234779F3ABF5EC296DF0F156D3142289CA3247B59B4349D5`** (1601024 bytes). Confirmado en los bytes: `map_ready`, `get_weapon_info`, `get_inventory`, `equip_weapon`, `drop_weapon`, `[HUNT] equip: refused`, `[HUNT] drop: refused`.

**Que buscar en runtime:** un script puede hacer `if not opence.map_ready() then return end` y quedarse quieto en carga/menu; `opence.get_entities()` ya trae `parent`/`definition` (un bidped montado tiene `parent` = vehiculo). `bots.get_inventory(unit)` devuelve las armas con su `active`, y `equip_weapon`/`drop_weapon` solo actuan sobre armas que el bot ya lleva, dejando una linea `[HUNT] equip:`/`drop:` (o su `refused`) por llamada, nunca por tick.

## 158O. Scripts maestros Lua instalados: guardia/combate/escuadra (sin choque de callbacks)

**Alcance:** solo tres `.lua` nuevos en `C:\HALOCE\bots\scripts\` (y copia en el repo `bots\scripts\`). **No se toca `dinput8.dll`** (sigue el build §158N, SHA-256 `D8FD3AEB7DAF78C3234779F3ABF5EC296DF0F156D3142289CA3247B59B4349D5`, 1601024 bytes, hard link verificado). `opence_bots_donor.cpp`, `opence_bots_net.cpp` y `opence_bots_ballistics.hpp` intactos. Los tres arrancan **[OFF]** (regla §46: todo `.lua` descubierto por primera vez arranca apagado) y se activan desde F8 -> Lua Scripts.

**Diseno (AUDITORIA_LUA_MASTER.md §3):** un solo dueno de los callbacks globales + registro de modulos, para eliminar la colision estructural detectada (9 scripts definiendo `on_tick`/`on_map_load`/`on_bot_think`; solo el ultimo cargado ejecutaba).

**1) `0_forge_guard_master.lua` (guardia, ciclo de vida, arbitraje y tactica; 13.3 KB):**
- Unico que define `_G.on_map_load` / `_G.on_tick` / `_G.on_bot_think` / `_G.on_disable`. Los modulos se registran con `FORGE_MASTER_RegisterCombat(module)` / `FORGE_MASTER_RegisterSquad(module)` (`{tick, think, reset}`) y el guard despacha con `pcall` (un error de un modulo no tumba al resto).
- **Re-assert anti-colision:** una coroutine (`bots.spawn` + `wait_ticks(30)`) comprueba cada 300 ticks que `_G.on_tick`/`on_bot_think`/`on_map_load`/`on_disable` sigan siendo suyos y los recupera si otro script los pisa (`[master] on_tick reclaimed from another script`). Corre aunque otro script haya sobrescrito `on_tick` (las coroutines las ejecuta el VM, no el callback).
- **Gate de arranque seguro:** nada corre si `not opence.map_ready()` o `opence.get_map_name() == ""` (§158B/C). `on_map_load` solo resetea estado (no lee pools). Sin humano valido (`bots.get_players()` con `p.human`, unidad viva) el tick es inerte.
- **Exclusion del humano:** `GuardThink` sale si `unit_handle == human.unit` o `player_slot == human.slot`; `FORGE_MASTER_SetGoal` rechaza el slot del humano. Los refs de bots: `p.index` (datum) para `get_inventory/equip_weapon/drop_weapon`, o el handle para unidades puras de campana (§70/§75).
- **Arbitraje de metas:** una sola meta por slot con prioridad `formation(0) < combat(1) < pickup(2) < vehicle(3)`; `FORGE_MASTER_SetGoal(slot,x,y,z,override,owner,tick)` rechaza al dueno de mayor prioridad y **renueva a los 240 ticks** (antes de que `bots.set_goal` expire a los 300). Cooldowns y blacklists por slot (`FORGE_MASTER_CooldownReady/SetCooldown/Blacklisted/Blacklist`).
- **Limpieza:** al desaparecer un bot del snapshot se limpian su meta/claim/cooldown/blacklist (`CleanSlot`); `on_map_load` y `on_disable` hacen `ResetAll` (incluye `opence.clear_bot_nav_goal` por slot y los `reset()` de los modulos).
- **Mejoras tactica/armadura propias:** *sprint* de 12 ticks (throttle 1.0 sin strafe) con cooldown 180 y fatiga (3 rafagas -> 300 de descanso), *evasion* de 20 ticks con `opence.get_collisions()` del sensor, y *limpieza de metas inalcanzables* (<1 u de progreso durante 60 ticks -> blacklist del punto 300 ticks).

**2) `1_forge_combat_master.lua` (armas, distancia y recogida; 9.5 KB):**
- **Alternancia con histéresis:** clasifica el inventario (`bots.get_inventory`) con heuristica de munición total (`ammo+reserve <= 40` = "precision", si no "auto"; `overheated` = inutil) y quiere "precision" a >18 u y "auto" a <=18 u. Solo cambia si la misma eleccion se mantiene 60 ticks (histéresis) y el cooldown de 90 expira; ejecuta `bots.equip_weapon(ref, handle)` (que solo acepta armas que el bot ya lleva; `[HUNT] equip: refused` en la caja negra si no) y comprueba el booleano real devuelto. Al spawn se aplica la misma regla (primer tick con inventario).
- **Recogida sin bucles:** cada bot escanea 1 vez cada 30 ticks las armas sueltas (`get_entities` kind==2 con `parent` nulo) a <=30 u; score = munición total - 2*distancia (+25 si el arma activa tiene <=8 balas). Fija meta prioritaria `pickup` y a <=3 u devuelve `action=true` en `on_bot_think` (el motor recoge al pisar). Timeout de **75 ticks** o arma desaparecida -> **blacklist 300 ticks** de ese handle + meta liberada; recogida confirmada comparando el inventario.
- **Coste:** 1 barrido de `get_entities` por tick compartido (cache `state.ents`), distancia al enemigo cada 10 ticks por bot, inventario por tick (4 armas validadas en C++).

**3) `2_forge_squad_master.lua` (vehiculos, asientos y escuadra; 9.3 KB):**
- **Embarque:** cuando `human_data.vehicle` es un handle valido, cuenta asientos ocupados con los bipeds cuyo `parent == vehiculo` (campo nuevo de §158N) y su `seat_index`; asigna como maximo `MAX_ASSIGN=3` de `SEAT_CAP=4` plazas a los bots libres mas cercanos (<=25 u), con `claim {vehicle, seat, expire=tick+90}` y meta prioritaria `vehicle` (override_combat). A <=4 u el `think` devuelve `action=true` y el motor lo sienta al pisar.
- **Liberacion sin bucles:** exito cuando el bot queda montado en ese vehiculo **con cualquier asiento** (el motor puede dar otra plaza); timeout de 90 ticks (renovable mientras se acerca), vehiculo desaparecido, humano bajado o distancia >25 u -> meta liberada + **blacklist de 300 ticks** de ese vehiculo para ese bot. Al llenarse (3 asignados) los bots sin claim dejan de perseguirlo.
- **Escuadra:** formacion en anillo (angulo por slot, radio 6.5 u) cada 15 ticks **solo si el slot no tiene ya meta** (no pisa pickup/vehiculo/combate); rescate anti-atasco: >38 u del humano durante ~18 ticks -> `bots.set_unit_pos` 4 u detras con cooldown 90.
- Mismo cache de entidades por tick que combat.

**Verificacion:** sintaxis Lua 5.4 validada compilando un checker minimo (`lua_check.c`) con las fuentes vendidas de `bots\lua\*.c` y `cl.exe` (VS2013): **`0_forge_guard_master.lua: OK`, `1_...: OK`, `2_...: OK`** (el unico fallo real fue usar `until` — palabra reservada — como campo del claim; renombrado a `expire`). Sin redefiniciones de `on_*` fuera del guard (grep verificado). Desplegados en `C:\HALOCE\bots\scripts\` (no existian: sin backups que hacer). No se compilo ni desplego el DLL.

**Donde mirar los logs en runtime:** los mensajes `[master]`/`[combat]`/`[squad]` de `bots.log` salen por **OutputDebugString (DebugView)**, no en los ficheros de traza; las acciones que pasan por C++ dejan linea en `C:\HALOCE\opence_crash_hunt.log`: `[HUNT] equip: bot N -> weapon slot S` / `equip: refused (0x...)`, `[HUNT] drop: bot N released weapon slot S`, `[HUNT] nav_goal: set/cleared slot N` (guardia: `FORGE_MASTER_ClearGoal` -> `opence.clear_bot_nav_goal`) y `[HUNT] team: bot N ...` si algo toca equipos.

**Como probar (usuario; el agente no ejecuta el juego):**
1. **Arranque seguro:** activar los tres en F8 -> Lua Scripts **antes** de empezar la partida: en DebugView solo debe aparecer `guard ready`, `registered ...` y `map load:` cuando el mapa ya corre; nada con la pantalla de carga.
2. **Alternancia de armas (campana y MP):** acercarse a >18 u de un enemigo con rifle de asalto -> `switched to slot ... (precision, dist ...)` en DebugView y `[HUNT] equip: bot N -> weapon slot S` en la caja negra; a corta distancia vuelve a "auto". Con el arma sobrecalentada/vacia cambia sin esperar la histéresis completa.
3. **Vehiculos sin bucles (MP, Warthog):** montarse de conductor: los 2-3 bots mas cercanos reciben `assigned bot N -> seat S`; los que entren dejan `seated in vehicle seat S (wanted T)`; si el Warthog se llena o se destruye, los demas sueltan con `released bot N ... + 300t blacklist` y vuelven a la formacion (sin correr en circulo).
4. **Recogida de armas:** soltar un arma cerca (o dejar la de un cadaver): `bot N -> weapon 0x... (X pts)`, al pisarla `picked up weapon`; si no consigue cogerla en 75 ticks, `weapon pickup timed out -> blacklist 300t` y el bot sigue su ruta.
5. **Sprint/reaccion:** bot lejos de su meta (>12 u): `sprint bot N -> ... u` (rafagas de 12 ticks, maximo 3 antes de fatiga); al rozar una pared con el sensor, strafe lateral breve; una meta que no se alcanza en 60 ticks se suelta con `unreachable goal cleared`.
6. **Colisiones:** dejar un script viejo `[ON]` (p. ej. `example_tactics.lua`): a los ~30 ticks debe aparecer `[master] on_tick reclaimed from another script` y los maestros siguen funcionando.

**Pendiente de validacion en runtime:** todo lo anterior (el agente no ejecuta el juego). Si un modulo fallara, el guard sigue vivo (`pcall`) y el fallo queda en DebugView con el prefijo del modulo.

## 158O. Crash `0x4BC3E` al activar un script con coroutines: `lua_resume` con `nresults = nullptr`

**Evidencia (crash `98371011-b86c-4639-b50c-c7e217a3cae3`, `c20`):** `opence_crash_hunt_4.log` termina en `[HUNT] script '0_forge_guard_master.lua' -> [ON] (tick 37539)` y `lua: reload requested (tick 37539)`; la excepcion es `0xC0000005` en `C:\HALOCE\dinput8.dll` **RVA `0x4BC3E`**, que el PDB de la build resuelve como **`lua_resume + 0xEE`** (`ldo.c:860`).

**Causa raiz (verificada con la pila del `.dmp`):** la pila contiene `BotSpawn` (`opence_bots_lua.cpp:647`) -> `lua_resume` (`ldo.c:851`) -> `BotWaitTicks` (`opence_bots_lua.cpp:673`, el `lua_yield`). Es decir: al recargar con el script nuevo `[ON]`, su chunk (que corre en `LoadScripts`) llama a **`bots.spawn(fn)`**, y `BotSpawn` arrancaba la corrutina con

```
lua_resume(thread, nullptr, 0, nullptr);
```

En este Lua 5.4.6 `lua_resume` **no comprueba** el cuarto argumento:

```
*nresults = (status == LUA_YIELD) ? L->ci->u2.nyield
                                  : cast_int(L->top.p - (L->ci->func.p + 1));   /* ldo.c:859-860 */
```

Con `nresults = nullptr` esa linea **escribe en la direccion 0** y revienta en `lua_resume+0xEE` (coincide con `Eax = 0` del contexto). `RunCoroutines()` tenia el mismo defecto, asi que cualquier corrutina (`bots.wait_ticks`) habria caido igual.

**Correccion (�158O, solo `opence_bots_lua.cpp`):**
1. **`BotSpawn`:** `int nresults = 0; lua_resume(thread, nullptr, 0, &nresults);` y sonda `[HUNT] spawn: coroutine N started (status S, results R)`.
2. **`RunCoroutines`:** `int nresults = 0;` por iteracion y el mismo `&nresults` (la variable se declara dentro del bucle, se inicializa a 0 cada vez).
3. **Sondas del Reload:** `[HUNT] lua: old state closed` y `[HUNT] lua: state recreated (N script(s) loaded)` alrededor de `Dispose()`/`Initialize()`.

**Verificacion:** `Release|Win32` con **0 errores** (`build_158o2_release.log`). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`6F6391C1FEFC767F1123496DE2D97630A6D3F1CD5EE2D77F5D600D73F4FB3158`** (1601024 bytes). Confirmado en los bytes: `spawn: coroutine %d started`, `lua: old state closed`, `lua: state recreated`.

**Que buscar en runtime:** activar `0_forge_guard_master.lua` (o cualquier script con `bots.spawn`/`bots.wait_ticks`) debe dejar en `opence_crash_hunt.log` `spawn: coroutine N started (status 1 = yield)` sin excepcion, y en cada F9/`[ON]`/`[OFF]` la pareja `lua: old state closed` / `lua: state recreated (N script(s) loaded)`. Si un script llama `bots.spawn` y la corrutina termina en el acto, se vera `status 0` y la entrada se libera sola.
## 158P. Fase F1 del plan maestro: slots unificados, think overrides en campana, segunda arma, `los_clear` y sensor/nav en MP

**Alcance:** solo C++ aditivo (`opence_lua_bridge.cpp/.hpp` y `opence_bots_module.cpp`). `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp` y �149-�157 intactos; **no** se toca `lua_resume` (fix �158O) ni el control del jugador local.

**F1.1 - Unificacion de slots (`SetBotSlotForUnit`):** el puente guarda `handle -> slot` (16 entradas) y `CampaignControlTick` lo publica cada tick por bot (`LuaBridge::SetBotSlotForUnit(unit_index.handle, slot)`). `opence.get_entities()` usa ese registro cuando el bipedo **no tiene `player_datum`** (bots de campana): `e.slot` pasa a ser el slot de campana `0..15` en vez del indice de objeto. Con eso coinciden snapshot de la guardia, `bots.set_goal`, `opence.set_bot_nav_goal` y `GuardThink(bot_index=slot)`. Sonda `[HUNT] slot: unit 0x. -> bot slot N (tick T)` (solo al cambiar).

**F1.2 - Think overrides en campana:** en `CampaignControlTick`, justo despues de `ApplyNavGoal` y **antes** del freeze de Forge y de `DeliverControl`, si `Lua::AnyScriptEnabled()` se llama `Lua::OnBotThink(slot, slot, unit_handle, &ov)` y se fusiona en el control: `move_x/move_y` -> `throttle.i/j`; `yaw/pitch` -> `facing/aiming/looking`; `fire` -> bit `_unit_control_primary_trigger_bit` + `primary_trigger=1`; `jump` -> `_unit_control_jump_bit`; `action` -> `_unit_control_action_bit` (recogida/interaccion). Forge sigue ganando (el freeze va despues) y el humano nunca llega aqui (no esta en `g_campaign_bot_units`).

**F1.3 - Segunda arma de campana:** tras armar con `GiveWeaponToUnit`, si `weapon_object_indices[1]` esta libre se da una sidearm: Elite -> `plasma pistol`, resto -> `pistol` (`FindLoadedWeaponByName`), sin duplicar el arma principal. `bots.equip_weapon` ya tiene con que alternar y la capa de pickup rellena huecos.

**F1.4 - `opence.los_clear(x1,y1,z1,x2,y2,z2[,ignore_handle])`:** usa `opence_bots_segment_clear` (flags LOS `0xC2AD`, �155) con `MapReady()`; el quinto parametro opcional es el handle del objeto a ignorar (se convierte a indice de datum). Devuelve `true` si la linea esta despejada.

**F1.5 - Sensor y nav en multijugador:** `ApplyControl()` (el unico punto que convierte accion -> `s_unit_control_data` en MP) llama ahora a `LuaBridge::SensorTick` y `LuaBridge::ApplyNavGoal` con el slot del jugador bot (`unit->object.player_index.index`), `best_distance = 0` si esta disparando/golpeando y `999` si no: sensores anti-atasco y metas Lua funcionan en MP sin tocar el apuntado ni el disparo de �152-�155, y `SensorTick`/`ApplyNavGoal` siguen rechazando la unidad del jugador local.

**Verificacion:** `Release|Win32` con **0 errores** (`build_158p3_release.log`; `158p`/`158p2` fueron los intentos previos). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`779055D9FE90D868733184B16639FA1152CB7D2BC836B07FFBD67A1CAFACD151`** (1603072 bytes). Confirmado en los bytes: `los_clear`, `get_weapon_info`, `slot: unit 0x%08X -> bot slot %d`.

**Que comprobar en `opence_crash_hunt.log`:**
- **c20 (campana):** al entrar, `[HUNT] slot: unit 0x. -> bot slot N` una vez por bot (0..15). Al activar los maestros, `[HUNT] nav_goal: set slot N`/`cleared slot N` con slots 0..15 (no indices de objeto), `[HUNT] equip: bot N -> weapon slot S` (alternancia con la sidearm) y, si un script pide una meta inalcanzable, `nav_goal: slot N refused` solo cuando apunte al humano.
- **MP (bloodgulch):** los mismos `nav_goal`/`equip` por slot de jugador; `SensorTick`/`ApplyNavGoal` no dejan linea propia (son silenciosos salvo rechazo), y no debe aparecer `nav_goal: slot N refused (unit is the local player)` salvo que un script lo intente.
- Sin excepciones nuevas al activar `0_forge_guard_master.lua` (si el guard llama `bots.spawn`, se ve `spawn: coroutine N started`).
## 158Q. Fase F2 del plan maestro: cadena cooperativa de `on_tick` y `3_forge_tactics_master.lua`

**Alcance:** **solo scripts** en `C:\HALOCE\bots\scripts\`. **No se toca `dinput8.dll`** (sigue el build �158P `779055D9.AFACD151`). `auto_nav_forge.lua` **sin modificar** (hash `6D46EC5A.`); copias previas de los editados: `0_forge_guard_master.lua.bak_158Q`, `1_forge_combat_master.lua.bak_158Q`. Los cuatro maestros siguen arrancando `[OFF]` (�46) y gateados por `opence.map_ready()`.

**F2.1 - Cadena cooperativa de `on_tick` (guardia):** se elimino el robo destructivo. La guardia sigue siendo la duena de las globales, pero ahora:
- `GuardTick` ejecuta su ciclo (snapshot, renewal de metas, modulos `combat`/`squad`/`tactics`) y **despues** llama al `on_tick` ajeno guardado: `M.chained.tick` con `pcall`.
- La corrutina de re-assert, cuando encuentra `_G.on_tick ~= GuardTick`, **adopta** la funcion (`M.chained.tick = _G.on_tick`, `_G.chained_on_tick = _G.on_tick`) y registra `on_tick chained from another script` en vez de `reclaimed`.
- Resultado: `auto_nav_forge.lua` recupera su `on_tick` (sampler + `steer_bots`) y vuelve a escribir nodos en `nav_cache\<mapa>.lua`, mientras los maestros siguen recibiendo su ciclo.

**F2.2 - Nuevo `3_forge_tactics_master.lua` (7.4 KB), registrado con `FORGE_MASTER_RegisterTactics`:**
- **Firing spots universales:** cuando un bot lleva 15 ticks seguidos casi quieto (`|v|^2 < 4`) en el mismo punto (�1.5 u) se registra ese punto como *firing spot* (dedup 2.5 u, max 64 por mapa, sin nombres de mapa). Se usan como destino de cobertura.
- **Cobertura con poca vida:** si `health + shield < 0.35` y hay un firing spot a <=12 u, fija meta de prioridad baja (`owner "tactics"`) hacia el, con cooldown 150 ticks.
- **Salto tactico con cooldown:** solo cuando `opence.get_collisions()` reporta una colision de ese bot en los ultimos 30 ticks y el cooldown (90 ticks) expiro; devuelve `jump = true` una vez (sin bucles). Nunca para el humano.
- **Leash de escuadra:** si el bot esta a >45 u del humano, meta de vuelta al escuadron con cooldown 120 ticks (prioridad `tactics`, la mas baja).
- Despacho: `GuardTick` llama a `mod.tick` de `tactics` tras combate y escuadra; `GuardThink` hace `Merge(out, tactics)` **sin** `override`, asi solo rellena huecos (no pisa combate/escuadra/vehiculo).

**F2.3 - Diagnostico en combate (`1_forge_combat_master.lua`):** al leer el inventario cuenta armas usables (ni sobrecalentadas ni vacias); si `<= 1` deja `[combat] bot N has 1 weapon (no alternation)` (cooldown 600 ticks por slot). Se mantienen histeresis 60, cooldown de cambio 90, pickup acotado (30 ticks de escaneo, timeout 75 + blacklist 300) sin cambios.

**F2.4 - `auto_nav_forge.lua` intacto:** no se ha editado en esta fase; su `on_tick` vuelve a ejecutarse por la cadena cooperativa y su `ensure_map_key()` (�158M) sigue resolviendo el nombre corto del mapa para `nav_cache`.

**Verificacion (sin compilar DLL, es solo Lua):** los cinco scripts pasan el checker Lua 5.4 compilado con `cl.exe` sobre las fuentes vendidas (`lua_check.c`): `0_forge_guard_master.lua: OK`, `1_forge_combat_master.lua: OK`, `2_forge_squad_master.lua: OK`, `3_forge_tactics_master.lua: OK`, `auto_nav_forge.lua: OK`. `dinput8.dll` sin cambios (�158P).

**Que comprobar en runtime:**
- **c20 (campana) y MP:** activar los cuatro maestros en F8 -> Lua Scripts **despues** de entrar en partida; en DebugView deben salir `[master] ...`, `[combat] registered ...`, `[squad] ...` y `[tactics] registered in guard (learn 15t, jump cd 90t, leash 45 u)`. A los ~30 ticks de cargar `auto_nav_forge.lua`, `[master] on_tick chained from another script` y **el sampler vuelve a correr**.
- `C:\HALOCE\bots\nav_cache\<mapa>.lua` debe crecer con `(N nodos, M aristas)` (log del script) tras caminar por el nivel; el Save Nav de F8 sigue funcionando.
- `[combat] bot N has 1 weapon (no alternation)` solo cuando el bot lleve una sola arma; con la sidearm de �158P deberia alternar (`[HUNT] equip: bot N -> weapon slot S`) al pasar de 18 u.
- `[tactics] firing spot #K at (x y z) from bot N` al quedarse disparando/cubierto; `leash: bot N ... u away` si se aleja >45 u; ningun salto repetido (cooldown 90).
- En `opence_crash_hunt.log` no debe aparecer nada nuevo de F2 (es Lua puro); si un modulo fallara, el `pcall` del guard lo aisla y se ve en DebugView con su prefijo.
## 159A. Crash `0x4FA442` (`mov ecx,[ecx+11Ch]`) al borrar un bot armado y bipedos zombis de savegame

**Preservacion:** `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp`, �149-�157 y los scripts Lua quedan intactos.

**Causa (confirmada con el log del menu):** `object_delete(unit)` sobre un bipedo armado destruye la unidad pero deja sus armas (`unit->weapon_object_indices[0..3]`) con `parent_object_index` apuntando al bipedo ya liberado; en el tick siguiente `0x4FA420` recorre `parent_object_index` (`0x4FA442: mov ecx,[ecx+11Ch]`) y lee un datum muerto -> `0xC0000005`. Solo ocurria con bots **armados** (todo bot de campana desde �158X). Ademas, el `.bin` de un savegame conserva bipedos de sesiones anteriores (`player_index == NONE`, `actor_index == NONE`) que corren sin cerebro.

**Cambios (solo `opence_bots_module.cpp`):**
1. **`SafeDeleteBotUnit(unit)`** (nueva, declarada en el bloque de forward decls): recorre `weapon_object_indices[0..3]`, pone `parent_object_index = NONE` y hace `object_delete` de cada arma viva, limpia los slots y `current_weapon_index = -1`, y **solo despues** borra el bipedo. `DeleteCampaignBotUnit` es ahora un reenvio.
2. **Todas** las bajas de bot usan el helper: mensaje de creacion fallida (`object_new` inutilizable), unidad no verificable, bipedo que rechaza el arma, rearme fallido (unarmed), `RemoveOneBot` (Ctrl+F6 / `bot_remove` / bajar contador en F8) y `RespawnBotsAfterAnnounce`. Ninguna ruta deja armas huerfanas.
3. **`SweepZombieBotBipeds()`**: una vez por mapa, **solo si `WantedBotCount() == 0`** y tras la gracia de 45 ticks con el humano vivo; borra con `SafeDeleteBotUnit` unicamente bipedos con `player_index == NONE` **y** `actor_index == NONE`, excluyendo la unidad del humano y las registradas en `g_campaign_bot_units`. La IA nativa (campana dormida o MP custom) siempre tiene `actor_index != NONE` y nunca se toca. Log `[CAMPAIGN] swept %d zombie bot biped(s) from the savegame`. Se llama desde `CampaignControlTick` cuando no hay purga diferida pendiente; `g_zombie_sweep_done` se resetea en `InitializeForNewMap` (step 7/8).
4. Restos de �158Z conservados: `PurgeOrphanCampaignBipeds` ya no recorre la tabla de objetos (solo limpia handles muertos del registro) y la purga del revert sigue diferida 45 ticks con jugador vivo.

**Verificacion:** `Release|Win32` con **0 errores** (`build_159a6_release.log`, `exit=0`; intentos previos `159a`..`159a5` corrigieron la declaracion de `g_zombie_sweep_done` y un `static` duplicado en `CampaignControlTick`). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`A79AD1F541630D326F42ECDCFA9F7A7E2F1F0473FABBD500D25E918EDDC06681`** (1604096 bytes).

**Que buscar en runtime:** bajar `Campaign Bots` de 3 a 2 y a 0 (F8 o Ctrl+F6) **sin crash** en `0x4FA442`; al cargar un savegame con `Count = 0` debe aparecer `swept N zombie bot biped(s)` a los ~1,5 s y no quedar Spartans corriendo sin cerebro. Con bots activos no hay barrido y el borrado de cualquiera de ellos arrastra sus armas.
## 159B. Crash `0x4F49AE` (`mov eax,[eax+11Ch]`) con spawn en el origen `(0,0,0)`

**Preservacion:** `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp`, �149-�159A y los scripts Lua intactos.

**Evidencia (b40, tick ~6157):** `spawn attempt bot 3: biped_tag 3005 pos (-0.05 0.00 0.27)` -> `object_new -> 0xE8FB023A` -> `spawned bot 3 ... pos (-0.0 0.0 0.3)` -> `0xC0000005` en `0x4F49AE` (`mov eax,[eax+11Ch]`, la caminata de `parent_object_index`/hijos con `eax = [edx + idx*12 + 8]`). El b�pedo se cre� en el **origen del mundo**, fuera del BSP de `b40`: el ancla del humano era basura/casi cero en ese tick (candidatos de anillo sin suelo -> fallback a la posici�n del humano, que tambi�n estaba a cero) y el update del objeto le�a un �ndice inv�lido de la tabla de hijos.

**Cambio (solo `opence_bots_module.cpp`, `SpawnCampaignBotUnit`, justo antes de `object_new`):**
- Se validan las coordenadas finales del `placement`: finitas (ni NaN ni > 1e5) y **no** dentro de `|x|<0.5 && |y|<0.5 && |z|<0.5`.
- Se exige ademas que el ancla del humano sea v�lida: `human_unit` no nulo, `damage.health > 0` y posici�n finita fuera de ese cubo del origen.
- Si algo falla **no se llama a `object_new`**: log `[CAMPAIGN] spawn bot %d postponed: invalid anchor (pos ... , human 0/1)` y reintento a **+15 ticks** (`g_campaign_spawn_tick[slot]`). Nunca queda un objeto fuera del BSP ni se crea/suprime en el mismo tick del revert.

**Verificacion:** `Release|Win32` con **0 errores** (`build_159b_release.log`, `exit=0`). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`D95968C368D8C26F7EF88F115C811872FA24804A3BBC565F7F6533AC111F9C4B`** (1604608 bytes).

**Que buscar en runtime:** si el ancla a�n no est� lista (cambio de BSP, revert, muerte del humano) aparece `spawn bot N postponed: invalid anchor (... human 0)` y **no** hay `object_new` ni crash; en el siguiente tick v�lido el anillo t�ctico (que ya exige suelo por `raycast_surface`) coloca al bot a 3.5-8.5 u del humano. Ya no debe existir ning�n `pos (0.0 0.0 0.x)` en los logs de spawn.
## 158Y. Fix del nav_cache vacio: Save Nav sin VM vacia, merge consistente y dispatcher de on_tick

Solo `opence_bots_lua.cpp` y los scripts `auto_nav_forge.lua` / `0_forge_guard_master.lua`. Sin tocar donor/net/ballistics ni §149-§157.

- **C++:** el action consumer ya no llama a `Reload()` antes de guardar: si falta `opence_nav_save`, activa `auto_nav_forge.lua` y re-encola `RequestAction(1)` para el tick siguiente. `Reload()` persiste antes de `Dispose()` con `CallGlobal("opence_nav_save")` (`[HUNT] nav saved before reload`).
- **auto_nav_forge.lua:** `save_nav()` no sobreescribe un archivo con nodos si el VM esta vacio; merge con `nodes[next_id]`/`edges[next_id]` y reconstruccion de aristas por `clear_los`; `add_node` marca `dirty` tambien al subir `weight`; siembra tambien desde el humano; `GROUND_NORMAL=0.55`; log unico del primer hit; auto-save cada 60 ticks.
- **Guardia:** eliminado el wrapper duplicado de `on_map_load` (adopcion simple con bandera anti-recursion); `_G.on_tick` es ahora un dispatcher que ejecuta `M.chained.tick(tick)` ANTES de los `if not Gate()`, con coroutine que compara contra el dispatcher.

**Verificacion:** `Release|Win32` 0 errores (`build_158y_release.log`), DLL `C:\HALOCE\dinput8.dll` SHA-256 `5A2FAA50774DD81A4DE710DCD5B2A29CCEBA164762E3261B1251D7F0C879ABB2` (backup `.bak_20261208_235606`). `lua_check.exe`: los 5 scripts OK.

## 159C. Crash `0x4FAB52` (`cmp [edx+14h],edi`) al restar bots: el arma seguia en la lista de hijos

**Preservacion:** `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp`, �149-�159B y los scripts Lua intactos.

**Evidencia (b40, menu F8):** ultima linea `[CAMPAIGN] deleting bot 2 (unit 0xE71A00E2, count 3 -> 2)` y `0xC0000005` en `0x4FAB52` (`cmp dword ptr [edx+14h],edi; mov [edx+14h],edi`), con `edx = [0x7FB710]+idx*12+8` (el `address` del header de objeto) dentro del recorrido/enumeracion de objetos del motor; `+0x14` es `s_object_data.object_marker_id`.

**Causa:** `SafeDeleteBotUnit` (�159A) escribia a mano `parent_object_index = NONE` y llamaba `object_delete(weapon)`. Al poner el padre a NONE el borrado del motor **ya no desenlaza** el arma de la cadena de hijos de la unidad (`first_object_index`/`next_object_index`), asi que quedaba una entrada apuntando a memoria liberada y la enumeracion/marcado posterior del motor (`0x4FA9xx`-`0x4FABxx`) leia el objeto muerto -> AV.

**Cambio (solo `opence_bots_module.cpp`):**
1. `SafeDeleteBotUnit` ya **no escribe** `parent_object_index` ni juega con la cadena: por cada slot de `weapon_object_indices` hace `object_detach(weapon)` (**desenlaza nativamente**, limpia el padre y lo saca de la cadena de la unidad) y despues `object_delete(weapon)`; el handle del slot se pone a NONE **antes** de borrar y, al final, `current_weapon_index = -1` y `object_delete(unit)`.
2. `ApplyLoadoutNow` (rearme en caliente) usa la misma secuencia `object_detach + object_delete` por arma en vez de borrar el arma enlazada.
3. `GiveWeaponToUnit` sigue igual: el arma que borra ahi nunca llego a estar enlazada.

**Verificacion:** `Release|Win32` con **0 errores** (`build_159c_release.log`, `exit=0`). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`6486A1F904A5856643C5FB42131C9275426D940DA665E209F71C69EF2073F860`** (1604608 bytes).

**Que buscar en runtime:** bajar `Campaign Bots` de 3 a 2 y a 0 (F8/Ctrl+F6) y usar *Apply Loadout Now* sin crash; las armas de cada bot desaparecen con el b�pedo (no quedan rifles en el suelo ni en el aire) y el ciclo de guardado/savegame sigue limpio.
## 159D. Gatillo alineado con el enemigo (fin del disparo al humano) y nodos de `nav_cache` en campana

**Preservacion:** `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp`, �149-�159C y el netcode intactos.

**1) Bots disparando 1 bala/rafaga hacia el humano al detectar IA o Flood que revive.**
- **Causa:** el cerebro activaba `primary_trigger` en el mismo tick en que adquiria objetivo; el giro de la unidad va 1-2 ticks por detras, asi que el primer proyectil salia con el `forward` aun apuntando al humano al que seguia. Los scripts (`ov.fire`) tampoco comprobaban alineacion.
- **Cambio C++ (`opence_bots_module.cpp`):** nueva `FireGateClear(unit, target, human_unit, target_absolute)` que exige (a) objetivo valido: no nulo, **no es la unidad del humano**, `player_index` NULO (nunca se dispara a una unidad de jugador), `health > 0`, sin flag `destroyed_object` y de **equipo distinto**; (b) el `forward` real de la unidad ya alineado con el centro de masa del enemigo (`dot >= 0.95`); (c) el humano **fuera del cono frontal cercano** (`dot >= 0.97` con `dot_human` solo bloquea si ademas esta mas cerca que el enemigo). Se aplica en el bloque de rafaga (`best_distance < 35 && allow_fire && FireGateClear(...)`) y en la fusion de `Lua::OnBotThink` (`ov.fire` solo pasa el gate; si no, se ignora).
- **Cambio Lua:** `1_forge_combat_master.lua` exporta `FORGE_COMBAT_CanFire(bot_index, unit_handle, snapshot)` (enemigo biped vivo de otro equipo a <=35 u, `opence.los_clear` limpio y humano fuera del corredor de 1,5 u del segmento bot->enemigo, con `SegmentDistance`). `0_forge_guard_master.lua` ejecuta ese gate sobre el `out.fire` de **cualquier** modulo antes de devolverlo al motor.

**2) `nav_cache\<mapa>.lua` vacio (`nodes={}`, `edges={}`).**
- **Causa:** el muestreo lanzaba el rayo desde `z + 0.6`, dentro de la propia capsula del bipedo, asi que el primer impacto era el propio cuerpo (normal invalida) o nada en BSP de campana; `get_entities()` ya devolvia bien humano y bots (todos los bipedos con `x/y/z` reales del datum).
- **Cambio (`auto_nav_forge.lua`):** el rayo nace en **`z + 1.5`** y baja `GROUND_DROP`; si aun no hay impacto valido (`nz < GROUND_NORMAL`) y la entidad esta quieta en vertical (`math.abs(vz) < 0.25`), se siembra el nodo con su **propia posicion** `(x, y, z)`; el primer nodo del mapa se registra en la caja negra con `[HUNT] nav: primer nodo del mapa <mapa> en (...)`. Se anadio el binding **`opence.hunt(msg)`** (escribe en `C:\HALOCE\opence_crash_hunt.log`) y el humano tambien siembra nodos con el mismo fallback.

**Verificacion:** `Release|Win32` con **0 errores** (`build_159d_release.log`, `exit=0`). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`9861C3644EB0552BAF9A75D9041BC8639E8E3B8B10844D309156AE7AF48CEC08`** (1605632 bytes). `lua_check.exe` (Lua 5.4): `auto_nav_forge.lua: OK`, `0_forge_guard_master.lua: OK`, `1_forge_combat_master.lua: OK`. Copias de los tres scripts sincronizadas en `bots\scripts\` del repo.

**Que buscar en runtime:** al aparecer Covenant/Flood los bots ya no sueltan la primera bala hacia el jugador (giran y despues disparan; `dot < 0.95` = sin gatillo); ningun script puede disparar sin enemigo valido. En `opence_crash_hunt.log` aparece `[HUNT] nav: primer nodo del mapa c20 en (...)` y `C:\HALOCE\bots\nav_cache\<mapa>.lua` deja de estar vacio (`(N nodos, M aristas)` al guardar).
## 159E. Ledge check permanente, grafo de navegacion sin abismo y hold-off de disparo

**Preservacion:** `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp`, �149-�159D y el netcode intactos.

**1) Bots cayendo en barrancos.**
- **C++ (`CampaignControlTick`):** el `ledge check` ya **no se desactiva nunca**. Se elimino el failsafe `g_ledge_off` (`g_ledge_off[slot] = 0` cada tick, sin rama "failsafe active"). Si el sondeo de suelo falla (centro o ambos laterales: `raycast_surface` sin impacto, `normal.z < 0.62` o caida > 1.85 u) el bot **frena** (`throttle = 0`) y gira hacia el **nav goal seguro** (`goal_x/goal_y`, normalizado; si el goal esta a menos de 0.5 u usa la tangente libre). El contador anti-spin ya solo informa: log `ledge at bot N: braking, steering to the goal (check kept)`.
- **Lua (`auto_nav_forge.lua`):** `sample_entities` descarta muestras con velocidad vertical de caida (`vz < -1.2`), b�pedos con salud <= 0 o muertos en los ultimos 60 ticks (`recent_death`, leido con `bots.get_unit_data`) y cualquier punto sin conexion al grafo (`connected_to_graph`: algun nodo a <=12 u en horizontal y `|dz| <= 3.0`; el primer nodo del mapa siembra). Se anade `z < -15` como descarte duro. Al cargar el cache, `prune_unreachable()` conserva **solo la componente conectada mayor** y borra los clusters aislados del abismo (los `z = -226` / `z = -47.99`), con log `nav: descartados N nodos sin conexion (abismo)` y linea `[HUNT] nav: N nodos del abismo descartados en <mapa>`; el siguiente guardado reescribe `b40.lua` ya limpio.

**2) Fuego amigo al spawnear o fijar objetivo nuevo.**
- Nuevos `g_bot_fire_holdoff_until[slot]` y `g_bot_last_target[slot]`: al spawnear un bot y cada vez que su `target_absolute` cambia se bloquea el gatillo **30 ticks** mientras el arma gira (si el objetivo desaparece no se rearma el bloqueo).
- `FireGateClear` usa ahora el **aim real** (`unit->unit.aiming_vector`, con respaldo `object.forward`), exige `dot >= 0.98f` hacia el enemigo y bloquea si el humano entra en el cono de **~21�** (`dot_human > 0.93f`). Los dos call sites (rafaga del cerebro y `ov.fire` de Lua) comprueban ademas el hold-off.

**3) Bots zombis tras `checkpoint/revert` con `Campaign Bots = 0`.** Al terminar la ventana diferida del revert (purga a +45 ticks con jugador vivo) se rearma el barrido: `g_zombie_sweep_done = false`, `g_zombie_sweep_at_tick = now` (nuevo, manda sobre `map_loaded + 45`) y `SweepZombieBotBipeds` borra los b�pedos con `player_index == NONE` **y** `actor_index == NONE` que el `.bin` restaura, sin tocar la IA nativa. Log `revert purge done: zombie sweep armed` + `swept N zombie bot biped(s)`.

**Verificacion:** `Release|Win32` con **0 errores** (`build_159e_release.log`, `exit=0`). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`194C59309A18F8893597FD4802C13C50189A743A594A1A9CA63066002672C654`** (1606656 bytes). `lua_check.exe`: `auto_nav_forge.lua: OK`, `0_forge_guard_master.lua: OK`, `1_forge_combat_master.lua: OK`. Scripts sincronizados en `bots\scripts\`.

**Que buscar en runtime:** ningun `ledge check disabled` (solo el frenado con giro al goal) y ningun bot caminando hacia el borde; `nav_cache` reescrito sin nodos `z = -226`; tras `checkpoint/revert` con 0 bots aparece `zombie sweep armed` y `swept N`; el primer disparo de un bot recien spawneado tarda ~1 s y nunca sale hacia el jugador.
## 159F. FPS tras muerte/revert, spawn escalonado y navmesh solo desde el humano

**Preservacion:** `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp`, �149-�159E y el netcode intactos.

**1) Tirones al morir / `checkpoint/revert`.**
- **C++ (`EnsureCampaignBots`):** guarda de entrada nueva: si el jugador local no tiene unidad viva (`damage.health <= 0` o flag `destroyed_object`) **return inmediato**, antes del log de entrada, del bucle de 15 slots, del rescate y del bucle de spawn. Se acabo el `spawn bot 0..14 postponed: invalid anchor` cientos de veces por segundo.
- **Lua (`auto_nav_forge.lua`):** `steer_bots` recalcula Dijkstra/`next_hop` como mucho **1 vez cada 10 ticks por bot** (`steer_next_tick[slot] = tick + 10`); en los ticks intermedios solo reaplica la meta cacheada. El grafo se limita a **`MAX_NODES = 350`** por mapa: al crear un nodo con el tope alcanzado se poda el de **menor `weight`** (con sus aristas) para mantener 60 FPS.

**2) Spawn superpuesto tras el revert (`SpawnCampaignBotUnit`).**
- **Escalonado:** `g_campaign_next_spawn_tick` (estatico) permite **1 intento cada 8 ticks** y el bucle hace `break` tras cada intento: nunca 4 bots en el mismo tick ni 15 sondeos por frame.
- **Separacion y suelo:** el punto elegido sigue pasando por `TooCloseToAlliedBots` (>= 2.2 u, cubre el >= 1.8 u pedido) y empuje radial; antes de `object_new` se relanza un `raycast_surface` bajo el punto y se fija `position.z = hit.z + 0.25f` (siempre por encima del suelo del BSP).

**3) Navmesh muestreado solo desde el humano.**
- `sample_entities` ya **no recorre los bots**: toma el jugador local de `bots.get_players()`, exige `vz > -1.0`, salud > 0 y posicion no nula; siembra `(x, y, z)` y lanza **4 rayos N/S/E/O a 2.5 u** desde `z + 1.2` hasta `z - 2.0`, aceptando solo impactos solidos con `nz >= 0.65` y `|hit_z - player_z| <= 1.5`. El primer nodo del mapa sigue registrandose con `[HUNT] nav: primer nodo del mapa <mapa> en (...)`. Se conservan los filtros de conexion (`<=12 u`, `|dz| <= 3`), `z < -15` y la poda de la componente mayor al cargar.

**Verificacion:** `Release|Win32` con **0 errores** (`build_159f_release.log`, `exit=0`). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`C1A26204E55C5C91F2CA34906621FDB576E2DC51301F25E1229AAC63CEB70B0B`** (1606656 bytes). `lua_check.exe`: `auto_nav_forge.lua: OK`, `0_forge_guard_master.lua: OK`, `1_forge_combat_master.lua: OK`. Script sincronizado en `bots\scripts\`.

**Que buscar en runtime:** al morir el humano no aparecen lineas de spawn ni sondeos (los FPS se mantienen) y los bots vuelven a crearse 8 ticks despues de revivir; tras un revert, los 4-8 bots aparecen escalonados en puntos distintos y **por encima** del suelo (nunca debajo del BSP); el navmesh solo crece alrededor del jugador y `nav_cache` no pasa de ~350 nodos.
## 159G. Crash `0x4F9F7A` al pulsar Continue: barrido/lecturas con el savegame a medio restaurar

**Preservacion:** `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp`, �149-�159F y el netcode intactos.

**Evidencia:** con `Campaign Bots = 0`, al pulsar **Continue** sobre el savegame de `b40` el log acaba en `[MAP] init step 8/8: done` -> `[CAMPAIGN] in_progress 0 -> 1: purge window armed` y el `0xC0000005` llega en `0x4F9F7A` (`movsx ecx,word ptr [eax+1F2h]`, con `eax = [[0x7FB710]+0x34 + idx*12 + 8]` obtenido de `[esi+0x11C]`, `parent_object_index`): otra caminata de hijos sobre un objeto que el savegame a�n no hab�a restaurado. El barrido de zombis (`SweepZombieBotBipeds`, �159A/E) se disparaba en el primer tick de `in_progress` (el `g_map_loaded_tick` anterior ya cumpl�a la espera de 45 ticks) y borraba b�pedos con la tabla de objetos a medio construir.

**Cambios:**
1. **`WorldReady()` / `BeginWorldWarmup(ticks)`** (nuevas, en `opence_bots_module.hpp/.cpp`): ventana de calentamiento global que se arma en **cada `in_progress 0 -> 1`** y en cada **`checkpoint/revert`** (+45 ticks); `WorldReady()` exige `game_in_progress()` y `game_time_get() >= g_world_ready_tick`. Log `[HUNT] world warmup: 45 ticks (savegame objects loading)`.
2. **Guardas:** `CampaignControlTick` retorna justo tras `in_progress` (sin barrido, sin control, sin raycasts); `EnsureCampaignBots` retorna antes de cualquier sonda o spawn; `SweepZombieBotBipeds` retorna sin tocar la tabla de objetos.
3. **Lua (`opence_lua_bridge.cpp`):** `MapReady()` ahora exige adem�s `WorldReady()`, de modo que `opence.get_entities`, `raycast_solid`, `los_clear`, `forge_*`, `SensorTick` y `ApplyNavGoal` no leen el mundo durante la carga del savegame (devuelven vac�o/false). `auto_nav_forge.lua` ya no muestrea sin `map_ready`.

**Verificacion:** `Release|Win32` con **0 errores** (`build_159g2_release.log`, `exit=0`; el primer intento `build_159g_release.log` ya compilaba, `159g2` a�ade el rearme del revert). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`E76ADE628AED1C64E2C7B139577EB05B78479FB0B1EC86828D0B81206E0D05E2`** (1607680 bytes).

**Que buscar en runtime:** al pulsar Continue aparece `[HUNT] world warmup: 45 ticks` y durante esos 45 ticks **no** hay log de spawn/barrido ni lecturas de Lua; despu�s arranca la partida con normalidad y el barrido de zombis (con 0 bots) se ejecuta ya con el mundo restaurado. Ningun crash en `0x4F9F7A`.
## 159H. Crash `0x4F9F7A` al expirar el warmup: barrido con `unit_kill` y validacion de datos en `SafeDeleteBotUnit`

**Preservacion:** `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp`, �149-�159G y el netcode intactos.

**Evidencia:** tras `Continue` en `b40` el mapa cargo y renderizo los 45 ticks del `world warmup`, y el `0xC0000005` en `0x4F9F7A` (`movsx ecx,word ptr [eax+1F2h]`) llego **exactamente al expirar el warmup**, cuando `SweepZombieBotBipeds` llamo a `SafeDeleteBotUnit` (`object_delete`) sobre un b�pedo heredado del `.bin` del savegame; el borrado rompio la cadena `parent_object_index` de objetos deserializados.

**Cambios (solo `opence_bots_module.cpp`):**
1. **`SweepZombieBotBipeds` ya NO usa `object_delete`.** Los b�pedos heredados (`player_index == NONE` **y** `actor_index == NONE`) se eliminan con **`Yelo::blam::unit_kill(handle)`**: el motor los mata, suelta sus armas y desmonta los hijos de forma 100 % nativa. Antes de matar se registra `[CAMPAIGN] sweeping zombie bot biped 0x%08X at (x y z) via unit_kill` y luego el recuento `swept N zombie bot biped(s)`.
2. **`SafeDeleteBotUnit` valida los datos** (solo bots propios creados en la sesi�n): un lambda `valid_object` comprueba indice dentro de `max_datum`, `GetHeader() != 0`, `address != nullptr` y que la **sal** coincida; el `parent_object_index` de la unidad se limpia si no es valido y cada `weapon_object_indices[w]` solo pasa a `object_detach` + `object_delete` si supera esa comprobacion y `object_try_and_get_and_verify_type` (index + salt + address). Los slots invalidos solo se anulan.

**Verificacion:** `Release|Win32` con **0 errores** (`build_159h_release.log`, `exit=0`). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`0FA2D3C5CCB9157C6C8439E5C2AA5F3552B9DF7A11A0F105F9C44085828B992A`** (1607680 bytes).

**Que buscar en runtime:** tras Continue en `b40` con `Campaign Bots = 0`, al expirar el warmup aparece `sweeping zombie bot biped 0x. via unit_kill` y despues `swept N` **sin crash**; los b�pedos heredados desaparecen como una muerte normal (sin dejar armas colgadas) y `SafeDeleteBotUnit` sigue usandose para bajar bots propios desde F8/Ctrl+F6 sin tocar datos ajenos.
## 159I. Reset de temporizadores de spawn al revertir checkpoint

**Preservacion:** `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp`, �149-�159H y el netcode intactos.

**Bug:** tras `checkpoint/revert` (`17784 -> 16307 -> 16352`) `EnsureCampaignBots` entraba con `wanted 6 bots 0` pero no creaba nada durante mas de 1000 ticks: `game_time_get()` retrocede pero `g_campaign_next_spawn_tick` y `g_campaign_spawn_tick[slot]`/`g_campaign_respawn_tick[slot]` conservaban timestamps futuros de antes de morir, bloqueando el spawn hasta que el reloj volviera a alcanzarlos.

**Cambio (solo `opence_bots_module.cpp`):** `g_campaign_next_spawn_tick` pasa a ser **estatico de clase** (visible desde todo el modulo) y se resetea a `0`, junto con `g_campaign_spawn_tick[0..15]` y `g_campaign_respawn_tick[0..15]` a `-1`, en **dos puntos**: al detectar la regresion de tiempo (`now < g_last_campaign_tick`, bloque `checkpoint/revert detected`) y al completar la purga diferida (`revert purge done`, log ahora `... zombie sweep armed, spawn timers reset`).

**Verificacion:** `Release|Win32` con **0 errores** (`build_159i3_release.log`, `exit=0`; los intentos `159i`/`159i2` fallaron por la declaracion local y las secuencias de reemplazo). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`842B0CE8182D92B71882EAF07757EB0AB6BF7C6AFA44E7AB5723ADFA2690EA13`** (1608704 bytes); texto `spawn timers reset` confirmado en el binario.

**Que buscar en runtime:** tras morir y revertir, a los ~45+8 ticks vuelve a aparecer `creating unit for bot slot N` y los bots se recrean escalonados (ya no hay esperas de 1000+ ticks).
## 159J. Via B / Chimera Bloque 1: FOV, throttle y comandos de consola (sin hooks nuevos)

**Preservacion:** `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp`, �149-�159I y los hooks `0x00445257` / `0x004423EF` / `0x004C9A63` intactos: **no se ha copiado ninguna direccion de Chimera ni ningun `write_jmp_call`**.

**Integrado (aditivo):**
1. **FOV / viewmodel-camera (`fix/fov_fix.cpp` de Chimera, traducido):** `SetCameraFovOverrideDegrees(float)` guarda el valor (5..170 grados, 0 = motor) y `ApplyCameraFovOverride()` escribe `Yelo::Render::RenderGlobals()->camera.vertical_field_of_view` cada tick del `Update()` del modulo (solo con partida en curso). Sin hook de render.
2. **FPS cap / throttle (`chimera_throttle`):** `SetFpsCap(int32)` (10..1000, 0 = off) y `ApplyFrameThrottle()` duermen el resto del presupuesto de frame con `GetTickCount` en el mismo `Update()` (equivalente aditivo al throttle de Chimera, sin tocar `Present` ni D3D9).
3. **Comandos de consola** (via `HandleBotCommand`, es decir por nuestro hook de `0x4C9A63`, sin segundo dueno): `fov [grados]`, `fps_cap [n]`, `chimera_throttle [n]` y `throttle [n]` (alias), todos con respuesta de estado y 0/ vacio para desactivar.

**Verificacion:** `Release|Win32` con **0 errores** (`build_159j2_release.log`, `exit=0`; el primer intento `159j` fallo por `timeGetTime`, cambiado a `GetTickCount`). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`DE5981316DDDAB588ED437F2B6A07A1E95D50E9B82435402F7DA0424A34212D5`** (1609216 bytes).

**VAs nuevas tocadas por este bloque:** **ninguna** (escritura de datos en `RenderGlobals()->camera`, `Sleep` en el update propio, comandos por el hook existente). Candidatos de Chimera **no** portados por riesgo/colision: `extend_limits` (13 signatures de BSP), `descope_fix`/`weapon_swap_ticks`/`death_reset_time` (hooks de tick con JMP), `fast_load`/CRC (chocan con `.yelo`/HAC2).

**Siguientes bloques de la Via B (orden recomendado):** Bloque 2 = interpolacion de camara y de armas FP/viewmodel a altos FPS (`fix/interpolate/camera.cpp`, `fix/interpolate/fp.cpp`, `fix/fp_model.cpp`) enganchados a `RenderGlobals`/GBuffer (nunca a las VAs de Chimera); Bloque 3 = fixes de render uno a uno (`contrail`, `decal`, `glass`, `water`, `z_fighting`, `shader_environment`) con test visual; Bloque 4 = audio (doppler/`fp_reverb`) como modulo nuevo; Bloque 5 = `sane_defaults`, `model_detail`, `motion_sensor_fix`, `hud_bitmap_scale`; Bloque 6 = utilidades de camara/inspeccion (`show_coordinates`, `camera` lock, `budget/load_ui_map`) por consola. `extend_limits`, `fast_load` y el Lua 5.5.1 de Chimera quedan **fuera** de la Via B.
## 159K. Via B / Chimera Bloque 2: interpolacion de camara de render a altos FPS

**Preservacion:** `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp`, �149-�159J, los tres candados (`0x473814`, `0x51B960`, `0x519751`) y el `0x4C9A63` intactos; **ninguna** VA ni signature de Chimera copiada.

**Auditoria de Chimera:** `fix/interpolate/camera.cpp` mantiene **dos buffers** de `CameraData` que intercambia cada tick y, en el evento precamera, mezcla posicion (y rotacion solo en vehiculo) con `interpolation_tick_progress`; `fix/interpolate/fp.cpp` hace lo mismo con los nodos FP (`first_person_node_base_address_sig`), y `event/camera.cpp` expone los eventos `precamera`/`camera`.

**Integrado (aditivo, solo estado de render):** en `opence_bots_module.cpp`, `ApplyCameraInterpolation()` guarda la camara del motor al cambiar de tick (`game_time_get`) y, en cada frame, escribe en `Yelo::Render::RenderGlobals()->camera` la mezcla `prev..cur` con el progreso del tick (0..1 sobre 33.3 ms), tanto `point` como `forward`/`up`. Se salta si el salto entre ticks supera 25 u (teleport/respawn). La camara logica, los bots a 30 Hz y el `camera` que leen nuestras herramientas no se tocan. Interruptor `g_interpolate_enabled` (por defecto **ON**) y comandos **`interpolate [0|1]`** / **`chimera_interpolate [0|1]`** por `HandleBotCommand` (hook de consola existente). No se interpolan aun los nodos FP/viewmodel ni las animaciones de objetos.

**Verificacion:** `Release|Win32` con **0 errores** (`build_159k_release.log`, `exit=0`), sin errores de linkeo. `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`B8633B8AE39355288063E31F500DF7760BC8C9A52DE85D6611EC81C82215CF39`** (1609728 bytes).

**Que buscar en runtime:** con `interpolate 1` la camara se mueve suave a 60+ FPS (sin el paso de 30 Hz) y `interpolate 0` devuelve el comportamiento original; un teleport/`Continue` no arrastra la camara. Los bots siguen igual (su cerebro y control no se interpolan).
## 159L. Via B / Chimera Bloque 2 (cierre FP) y Bloque 3 (z-fighting seguro)

**Preservacion:** `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp`, �149-�159K y los candados `0x473814` / `0x51B960` / `0x519751` / `0x4C9A63` intactos; ninguna VA ni signature de Chimera copiada.

**1) Interpolacion del viewmodel en primera persona (`fix/interpolate/fp.cpp`).** Chimera guarda dos copias de los nodos FP y las mezcla con el progreso del tick. BlamLib expone ese mismo bloque en `s_first_person_weapon` (**`node_matrices` en +0x108C, 64 matrices**) via `GameUI::FirstPersonWeapons()`: `ApplyFpViewModelInterpolation()` copia la matriz por tick y escribe la mezcla `prev -> cur` (progreso 0..1 sobre 33.3 ms) solo en ese bloque de render, respetando `interpolate [0|1]`, el umbral de teleport de la camara y sin tocar la animacion/estado logico de 30 Hz. Se desactiva si el arma FP no es visible.

**2) Fix de render seguro: `z_fighting` (Chimera `fix/z_fighting.cpp`).** Se porta su parte **data-only**: `ApplySafeRenderFixes()` escribe `RenderGlobals()->camera.z_near` cada frame, `0.01171875` en primera persona y `0.0312585` en tercera/vehiculo (los dos valores de Chimera), sin tocar `z_far`, sin estado del device y sin parchear shaders. `contrail`, `decal`, `glass`, `water` y `shader_environment` **no se portan** en este ciclo: son parches de shader/estado D3D9 en `0x51B960`/`0x519751` (prohibidos) y requieren su propio bloque con test visual.

**3) Comando:** `chimera_render_fixes [0|1]` (alias `render_fixes`), activo por defecto en `1`, por `HandleBotCommand` (hook `0x4C9A63` existente). `interpolate 0` apaga camara y viewmodel a la vez.

**Verificacion:** `Release|Win32` con **0 errores** y sin fallos de linkeo (`build_159l2_release.log`; `159l` fallo por `IsVisible` vs `GetIsVisible`). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`599597E507FF284ECA38EF736FEDFE46FCB54559935A41BB935B874C68EDCF2B`** (1611776 bytes).

**Que buscar en runtime:** con `interpolate 1` el arma en primera persona ya no da el paso de 30 Hz (matrices mezcladas por frame) y la camara sigue suave; `chimera_render_fixes on` reduce el z-fighting de las superficies lejanas; `interpolate 0` y `chimera_render_fixes 0` devuelven el comportamiento original en caliente.
## 159M. Via B / Chimera Bloques 4-5: LOD maximo por datos, comandos `chimera_lod` y `chimera_status`

**Preservacion:** `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp`, �149-�159L y las VAs `0x00445257` / `0x004423EF` / `0x004C9A63` / `0x473814` / `0x51B960` / `0x519751` intactas.

**Auditoria de Chimera (Bloques 4-5):**
- `fix/fp_reverb.cpp` (audio): exige hooks del sistema de sonido y parametros DSP; **no portado** (audio/OpenSauce propios, riesgo alto y sin punto aditivo).
- `fix/motion_sensor_fix.cpp` y `fix/hud_bitmap_scale.cpp`: parchean shaders/texturas con el device D3D9 (implican `0x51B960`/`0x519751`); **no portados**.
- `fix/sane_defaults.cpp`: escribe valores por defecto de configuracion; **no portado** para no chocar con `OS_Settings`/`.yelo`.
- `fix/model_detail.cpp`: Chimera parchea la instruccion de seleccion de LOD (`model_lod_sig`). **Portado de forma data-only** usando el override del propio motor: `Yelo::Rasterizer::DebugOptions()->debug_model_lod` a `0` (detalle maximo) cada frame y de vuelta a `-1` al apagarlo. Sin parchear codigo ni tocar D3D9.

**Comandos nuevos (por `HandleBotCommand`, hook `0x4C9A63` existente):** `chimera_lod [0|1]` (alias `lod`, ON por defecto) y **`chimera_status`**, que imprime en una linea `fov`, `fps_cap`, `interpolate`, `render_fixes` y `lod`.

**Verificacion:** `Release|Win32` con **0 errores** y sin fallos de linkeo (`build_159m_release.log`, `exit=0`). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`C2EAA1BF27AB2830F22D7D25ED636585C3D46C703B34A05375E0DD83AFC2A27F`** (1611776 bytes); textos `chimera_lod is %s` y `chimera_status: fov` confirmados en el binario.

**Que buscar en runtime:** `chimera_status` muestra el estado de los cinco interruptores de la Via B; `chimera_lod on` mantiene los modelos a maxima malla incluso de lejos (y `chimera_lod 0` devuelve el LOD normal del motor); sin cambios en los candados ni en la logica de bots.
## 159N. Via B / Chimera Bloque 6: utilidades de consola y persistencia de preferencias

**Preservacion:** `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp`, �149-�159M y las VAs `0x00445257` / `0x004423EF` / `0x004C9A63` / `0x473814` / `0x51B960` / `0x519751` intactas.

**Comandos nuevos (todos por `HandleBotCommand`, hook `0x4C9A63` existente, sin VAs nuevas):**
- **`player_info`** / `chimera_player_info`: `slot`, `team`, handle de la unidad, `pos (x y z)`, vida y escudo del jugador local (`Yelo::Players::Players()` + `local_player_index >= 0` y `object_get_and_verify_type<s_unit_datum>`).
- **`tp x y z`** / `chimera_tp`: teletransporta al jugador local con `object_set_position` (punto `z + 0.25` para no aparecer enterrado) para pruebas de navmesh/BSP; exige los tres numeros y avisa si no hay jugador vivo.
- **`freecam`/`spectate`**: **no portados**; dependen de la camara del observer y del hook de camara (`on_camera_sig`), fuera del alcance aditivo de este bloque.

**Persistencia:** nuevo `PrefsSave()` / `PrefsLoad()` en `opence_bots_module.cpp`; el fichero es **`C:\HALOCE\bots\chimera_prefs.cfg`** (ruta relativa al directorio del ejecutable) con cinco claves: `fov`, `fps_cap`, `interpolate`, `render_fixes` y `lod`. Se guarda tras **cada** cambio por consola de esos cinco valores y se recarga automaticamente en `Initialize()` (tras `TraceFileOpen`), dejando `[HUNT] chimera prefs loaded from .` en la caja negra. No se toca `init.txt` ni la configuracion de OpenSauce.

**Verificacion:** `Release|Win32` con **0 errores** y sin fallos de linkeo (`build_159n3_release.log`, `exit=0`; `159n`/`159n2` fallaron por la firma de `object_set_position`, que recibe punteros). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`2384DAB18D79A1BB260BEC8A0042713D24C55C5A5A19FD6C665F3830B7361FF0`** (1614336 bytes). Textos `chimera_prefs.cfg`, `player_info: slot` y `tp needs three coordinates` confirmados en el binario.

**Que buscar en runtime:** `player_info` imprime la posicion/vida/escudo del jugador; `tp 41 -14 48` lo mueve al punto pedido; cambiar `fov`, `fps_cap`, `interpolate`, `render_fixes` o `chimera_lod` crea/actualiza `bots\chimera_prefs.cfg` y al reiniciar el juego esos valores vuelven solos.
## 159O. Crash `0x4C5527` con el jugador de pasajero en un Warthog: ancla de asiento y cadena de padres

**Preservacion:** `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp`, �149-�159N y las VAs de los candados intactas.

**Evidencia:** al subir a un Warthog (`PASSENGER`) en `b40`, `spawn attempt bot 2 ... pos (-0.02 0.17 0.17)` -> `postponed: invalid anchor` y `0xC0000005` en `0x4C5527` (`test byte ptr [ecx+10h],1`), dentro del bucle `0x4C5510..0x4C552B` que sube por `parent_object_index` (`[ecx+11Ch]`) hasta el objeto ra�z. Un eslab�n con `address` nulo/invalido (o la coordenada local del asiento usada como ancla) rompia esa caminata, la misma que usa la camara de pasajero.

**Cambios (solo `opence_bots_module.cpp`):**
1. **`UnitWorldPosition(unit, out)`**: sube por `parent_object_index` hasta el objeto **raiz** (vehiculo) validando indice, `GetHeader()`, `address` y **sal**, con tope de 4 niveles; devuelve la posicion **mundial**. `SpawnCampaignBotUnit` la usa para el rayo de anclaje, el origen del anillo, el punto por defecto y los candidatos: un pasajero ya no genera `(-0.02 0.17 0.17)` ni spawns en el asiento.
2. **`SafeDeleteBotUnit`**: si la unidad esta montada (`parent_object_index` valido), hace **`object_detach(unit_index)`** nativo antes de tocar armas o borrar, de modo que el vehiculo nunca conserva un hijo apuntando a memoria liberada.
3. **Guardas de vehiculo**: `LocalPlayerInVehicle()` y `FpNodeMatrices()`/`ApplySafeRenderFixes()` dejan de interpolar el viewmodel FP y de forzar el `z_near` de primera persona mientras el jugador local va montado (el paso FP no existe y las transformadas son locales al asiento).

**Verificacion:** `Release|Win32` con **0 errores** y sin fallos de linkeo (`build_159o_release.log`, `exit=0`). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`33814CB84EF9A290E7DC31D3A7290C6000A9567309AE7EB00580D2346653AF14`** (1614336 bytes).

**Que buscar en runtime:** subir de pasajero a un Warthog ya no dispara spawns con coordenadas de asiento (si el ancla no es valida, `postponed: invalid anchor` y sigue); los bots spawnean alrededor del **vehiculo** y no del asiento; sin crash en `0x4C5527`; al bajar vuelve el viewmodel FP y el `z_near` de primera persona.
## 159P. Crash `0x4F49AE` al subir el jugador de conductor al Warthog con 6 bots

**Preservacion:** `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp`, �149-�159O y los candados intactos.

**Causa:** con el jugador **conduciendo**, `human_unit->object.position` es la coordenada **local al asiento**: las distancias de la correa (leash), la formacion y el rescate se volvian enormes, de modo que `CampaignControlTick` teleportaba (`object_set_position`) y reencaminaba a todos los bots en el mismo tick, y ademas se les mandaba a subir al **mismo** vehiculo. Mover una unidad montada (o meter mas bots que asientos libres) deja el `parent_object_index` con un eslabon invalido y el motor revienta al recorrer hijos en `0x4F49AE`.

**Cambios (solo `opence_bots_module.cpp`):**
1. `CampaignControlTick` calcula `human_world` con **`UnitWorldPosition()`** y lo usa en la distancia de correa, el punto de formacion y el corredor de tiro (nunca mas el punto del asiento).
2. **Bot montado = bot valido**: si `unit->object.parent_object_index != NONE` el pase sale con `continue` (sin control, sin plan de vehiculo, sin teleport, sin borrado); solo deja una traza cada ~5 s (`campaign: bot N is mounted ..., control skipped`). El motor es el due�o de sus transformadas mientras esta sentado.
3. **Sin competencia por el vehiculo del humano**: el plan de vehiculos (`Vehicles::Plan`) solo se evalua si el jugador **no** esta en un vehiculo, de modo que nunca se manda a los bots a un Warthog cuyos asientos libres reales no estan confirmados.
4. El rescate de `EnsureCampaignBots` usa su propio `rescue_human_world` (misma resolucion), evitando teleports con coordenadas de asiento.

**Verificacion:** `Release|Win32` con **0 errores** y sin fallos de linkeo (`build_159p3_release.log`, `exit=0`; `159p`/`159p2` fallaron por `human_world` fuera de ambito, `TraceDue` y el flag del bloque MP). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`746259CE018CB68A18B366323536481823C2FB70071EDD270C600110A0A99980`** (1614848 bytes).

**Que buscar en runtime:** subir de conductor al Warthog con 6 bots ya no los hace desaparecer ni crashea en `0x4F49AE`; los bots siguen a pie alrededor del vehiculo (leash calculada con la posicion mundial) y, si alguno llega a montarse por su cuenta, deja de recibir control hasta bajar.
## 159Q. Crash `0x4C5527` al alejarse conduciendo: rescate suspendido y ancla en vehiculo

**Preservacion:** `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp`, �149-�159P y los candados intactos.

**Causa:** al alejarse rapido en el Warthog, el rescate por distancia (`campaign_far_ticks` / `object_set_position` en `CampaignControlTick` y el de `EnsureCampaignBots`) teleportaba bots mientras el vehiculo llevaba `GUNNER`/`PASSENGER`, moviendo unidades junto a la cadena de hijos viva del vehiculo (`0x4C5527`). Ademas la guarda de ancla seguia leyendo `human_unit->object.position`, que con el piloto montado es la coordenada del asiento, y por eso registraba `human 0`.

**Cambios (solo `opence_bots_module.cpp`):**
1. **Rescate suspendido en vehiculo:** el bucle de rescate de `EnsureCampaignBots` solo corre si `rescue_allowed` (jugador local **sin** `parent_object_index`), y el teleport de la correa en `CampaignControlTick` exige ahora `!human_in_vehicle`. Mientras el jugador conduce o va de pasajero no se mueve ningun bot por distancia.
2. **Ancla valida con el piloto montado:** `SpawnCampaignBotUnit` calcula el ancla con **`UnitWorldPosition()`** (posicion mundial del objeto raiz), la acepta si el piloto sigue vivo (`health > 0`) aunque vaya en vehiculo, y ademas empuja el punto de spawn a **>= 5.5 u del vehiculo** si caia dentro de 5 u (nunca se aparece encima del Warthog).

**Verificacion:** `Release|Win32` con **0 errores** y sin fallos de linkeo (`build_159q3_release.log`, `exit=0`; `159q`/`159q2` fallaron por la declaracion de `LocalPlayerInVehicle` fuera de su namespace, sustituida por la comprobacion en linea). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`1AA6E6FBA13E8BAD0B89D70500926AC00225F6B9754EF7A70246D743D691618E`** (1615360 bytes).

**Que buscar en runtime:** alejarse a toda velocidad con artillero y pasajero a bordo ya no crashea en `0x4C5527`; los bots rezagados dejan de teletransportarse mientras el jugador conduce y se reagrupan a pie cuando baja; con el piloto montado el spawn ya no imprime `human 0` y los bots aparecen a >= 5 u del vehiculo.
## 159R. `chimera_render_fixes` como bitmask y auditoria de los 3 fixes visuales

**Preservacion:** `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp`, �149-�159Q y los candados (`0x51B960` / `0x519751` incluidos) intactos.

**Control (hecho):** `g_render_fixes_enabled` pasa a **bitmask** (`g_render_fixes_mask`, 0..7): bit **1 = z_near** (unico aplicado hoy), bit 2 = motion sensor, bit 4 = HUD scale. `chimera_render_fixes [0|1|mascara]` acepta el numero, se guarda en `C:\HALOCE\bots\chimera_prefs.cfg` (`render_fixes=<mascara>`) y se recarga en `Initialize`; `chimera_status` informa el estado. `ApplySafeRenderFixes` solo actua con el bit 1.

**Auditoria de los 3 fixes pedidos (por que no se han portado en este ciclo):**
- **Contrails (`contrail_fix.cpp`):** no existe un tipo de objeto "contrail" en BlamLib; el fix de Chimera intercepta `contrail_update` (signature propia) y reinyecta `forward`/`up` con el `skip_update` de `0x44D5E5`. Reproducirlo exige un hook a mitad de frame con su signature; desde `Update()` no hay acceso a esos datos.
- **Motion sensor (`motion_sensor_fix.cpp`):** Chimera cambia sampler/stage states **justo antes del dibujo del sensor** (hook propio). Nuestro `EndScene` corre **despues** de todo el dibujo del frame: aplicar alli los estados no tiene efecto sobre el HUD (y aplicarlos en `BeginScene` rompe todas las texturas). Requiere el hook de la funcion que dibuja el sensor.
- **HUD bitmap scale (`hud_bitmap_scale.cpp`):** son **cuatro** hooks a funciones del motor (`fix_counters_w/h` con `write_function_override` y dos `write_jmp_call` de escalado); depende de getters de bounds internos, no de `s_bitmap_definition`, y choca con `/Gz`.

**Verificacion:** `Release|Win32` con **0 errores** (`build_159r_release.log`, `exit=0`). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`6B577589F72E15AF1B9E3E39C712F764D0146C39C63AF2730108AF38C88861F9`** (1615360 bytes).

**Siguiente ciclo propuesto:** auditar y portar **una** de las tres con su signature (recomendado: motion sensor, el de mayor impacto visual), y no aceptar bits 2/4 como "aplicados" hasta entonces.
## 159S. Los bots caminaban a (0,0,0) con el jugador en vehiculo: lecturas de posicion local

**Preservacion:** `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp`, �149-�159R y los candados intactos.

**Causa:** `CampaignControlTick` seguia leyendo `human_unit->object.position` en las ramas de formacion, "look at", corredor de tiro y escolta. Con el jugador montado esa coordenada es **local al asiento** (~0,0,0), asi que todos los objetivos de seguimiento caian en el **origen del mapa** y los bots caminaban en linea recta hacia alli hasta que el jugador bajaba.

**Cambio (solo `opence_bots_module.cpp`):** dentro de `CampaignControlTick` (lineas 5770-7607) **todas** las lecturas de `human_unit->object.position` (30 lineas en total: origen de formacion, `goal_x/goal_y/goal_z`, distancia de escolta, corredor de fuego humano, puntos de evasiva y look-at) usan ahora **`human_world`**, calculado una vez por tick con `UnitWorldPosition()` (posicion mundial del objeto raiz: el Warthog/Ghost cuando conduce). El rescate de `EnsureCampaignBots` ya usaba `rescue_human_world` y el volcado de `TraceUnits` tambien resuelve la posicion mundial.

**Verificacion:** `Release|Win32` con **0 errores** y sin fallos de linkeo (`build_159s_release.log`, `exit=0`). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`7DEB9F62461168CDF0DADB228E1C8AB925D053A72BB2BD2F76ACF38CE17A1AFD`** (1615360 bytes).

**Que buscar en runtime:** al subir a un Warthog o Ghost los bots ya no giran hacia el origen: siguen al vehiculo a 3.5-8.5 u con el anillo tactico, disparan a los enemigos y vuelven a la formacion al bajar el jugador.
## 159T. Sprint horizontal de escolta (X/Y del objeto, nunca Z)

**Preservacion:** `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp`, �149-�159S y los candados intactos.

**Cambio (`CampaignControlTick`, `opence_bots_module.cpp`):** el bloque de `ledge check` publica por bot `ground_tick` (rayo central con suelo solido) y `ledge_blocked_tick` (borde detectado). Tras escribir el control y los campos del `s_unit_datum`, si `ground_tick && !ledge_blocked_tick && control.throttle.i > 0.5f` se escala **solo `object.transitional_velocity.i/j`** (la componente **Z nunca se toca**, no hay levitacion):
- **Jugador en vehiculo:** x**1.7** con tope de velocidad horizontal de **11 u/s** (el teleport esta suspendido, la escuadra alcanza al Warthog/Ghost sin atravesar geometria).
- **Jugador a pie:** x**1.25** solo si la distancia horizontal al jugador supera **8.0 u**, con tope de **8 u/s**; a <= 8 u el multiplicador es 1.0, de modo que al acercarse o al bajar el jugador del vehiculo la velocidad vuelve a la normal en el mismo tick (no hay inercia residual).

**Verificacion:** `Release|Win32` con **0 errores** (`build_159t2_release.log`, `exit=0`; `159t` fallo por las declaraciones `ground_tick`/`ledge_blocked_tick`). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`58F36806F74E552613F9EC860DBE1EA10DE178C015335215B53C26E5C2DE70BC`** (1615360 bytes).

**Que buscar en runtime:** los bots mantienen el ritmo del Warthog/Ghost a campo abierto (sin saltar ni flotar: Z intacta) y frenan en bordes/rampas por el ledge check; a pie solo aceleran cuando quedan a mas de 8 u y recuperan la carrera normal al reagruparse.
## 159U. Conmutador `.yelo` vs `.map` estandar (Via B)

**Preservacion:** `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp`, �149-�159T y los candados DX9 intactos; ningun hook nuevo.

**1) `IsYeloOrShaderExtActive()`** (nueva, `opence_bots_module.hpp/.cpp`): exige `Map::IsMapLoaded()` y devuelve `true` si `CacheFileGlobals()->cache_header.yelo.signature == Yelo::Cache::s_cache_header_yelo_base::k_signature` (`'yelo'`), si `Yelo::Rasterizer::ShaderExtension::ExtensionsEnabled()` es verdadero, o si `Yelo::DX9::c_gbuffer_system::g_system_enabled` esta activo. En ese modo los fixes visuales de Chimera se retiran: solo queda disponible el **`z_near`** basico (bit 1), porque el motor/ShaderExtension ya son duenos del pipeline de shaders y estados.

**2) Contrails:** el datum de BlamLib (`Yelo::Effects::s_contrail_datum`, 68 B) es **opaco** (sin `forward`/`up` accesibles) y el fix de Chimera intercepta `contrail_update` con signature propia; por eso el bit 2 sigue **pendiente** y no se aplica en `.yelo` ni en `.map`. El conmutador ya deja el terreno preparado: cuando se porte, solo correra con `!IsYeloOrShaderExtActive()` y el bit 2 activo.

**3) Control y persistencia:** `chimera_render_fixes [0|1|mascara]` se mantiene (0 apagado, 1 = fixes seguros disponibles para el mapa - hoy solo `z_near` -, mascara explicita 0..7) y se persiste en `C:\HALOCE\bots\chimera_prefs.cfg`. `chimera_status` y el propio comando muestran el modo activo **`YELO/OS`** o **`RETAIL-MAP`** junto a la mascara.

**Verificacion:** `Release|Win32` con **0 errores** (`build_159u4_release.log`, `exit=0`; `159u` fallo por la ruta del header `YeloLib`, `159u3` dejo la cadena de formato sin argumentos y se corrigio en `159u4`). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`82FA750DE1890D3B17F0D89579429079AA2ADFBB76A8CC16F6B41AAA1D3AB9E2`** (1616384 bytes).

**Que buscar en runtime:** en un `.yelo`/SPV3 `chimera_render_fixes` imprime `on YELO/OS` y solo aplica `z_near`; en un `.map` retail imprime `on RETAIL-MAP`; `chimera_status` muestra mascara y modo; `chimera_render_fixes 0` deja el render identico al base en ambos.
## 159V. Bloque 2 (Via B): bloque de estados DX9 solo en RETAIL-MAP

**Preservacion:** `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp`, �149-�159U, `0x51B960`, `0x51974F`, los `SetVertexShaderConstantF_*` del GBuffer y el resto del pipeline intactos.

**Implementado (solo `Rasterizer/DX9/DeviceHooks.cpp`, dentro de nuestro `EndScene` ya existente):**
- `ApplySafeSamplerFixes()` / `RestoreSafeSamplerFixes()`: guardan con `GetSamplerState`/`GetTextureStageState` los seis estados que tocan (`BORDERCOLOR`, `ADDRESSU`, `ADDRESSV`, `MIPFILTER` del sampler 0 y `COLOROP`/`ALPHAOP` del stage 0), aplican los valores del `motion_sensor_fix` de Chimera (borde ARGB(70,0,0,0), `ADDRESS_BORDER`, `TEXF_LINEAR`, `D3DTOP_MODULATE` fixed-function) y los **restauran en orden estricto inverso**: jamas queda un estado cambiado al terminar el frame.
- **Guarda maestra:** si `IsYeloOrShaderExtActive()` es `true` o `(chimera_render_fixes & 2) == 0`, ambas funciones salen sin tocar el device: cero interferencia con `.yelo`, ShaderExtension o GBuffer.
- No se usan pixel shaders ni render targets; `glass`/`water`/`decal` siguen **fuera** (requieren reescribir shaders/RTs, prohibido en este bloque).

**Bit y persistencia:** `chimera_render_fixes` acepta `0` (base), `1` (seguro del mapa: hoy `z_near`) o mascara; **bit 2** activa este bloque DX9, bit 4 sigue reservado. La mascara se guarda en `C:\HALOCE\bots\chimera_prefs.cfg` y `chimera_status` muestra mascara + modo `YELO/OS` / `RETAIL-MAP`. Convencion `/Gz` respetada: funciones `static` del TU con firma normal, sin callbacks ni cambios de pila.

**Verificacion:** `Release|Win32` con **0 errores** (`build_159v3_release.log`, `exit=0`; `159v`/`159v2` fallaron por el namespace y por un `#include` roto al inyectar texto). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`346B1B6E1F0B24B2E55816915F40DBB16717B7993A30183B390B61EB11D5A08A`** (1616896 bytes).

**Que buscar en runtime:** en `.map` retail con `chimera_render_fixes 3` el bloque de sampler corre y se restaura cada frame (sin artefactos persistentes); en `.yelo`/SPV3 el mismo valor no toca el device (solo `z_near`); con `0` nada se modifica.
## 159W. Crash `0x4F9F7A` al restar bots en F8: borrado fuera del tick logico

**Preservacion:** `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp`, �149-�159V y los candados intactos.

**Causa:** el menu F8 (y la consola) bajaban `Campaign Bots` y `RemoveOneBot` llamaba **directamente** a `DeleteCampaignBotUnit` -> `SafeDeleteBotUnit` (`object_detach` + `object_delete`) **desde el callback de UI/render**, en medio del frame, mientras `0x4F9F7A` recorre `parent_object_index`/hijos. El objeto desaparecia por debajo del recorrido del motor.

**Cambios (solo `opence_bots_module.cpp`):**
1. **`RemoveOneBot` (campana) ya NO borra.** Solo baja el contador objetivo (`m_count`) y deja `[CAMPAIGN] removal of bot N ... queued for the next logic tick`; el borrado lo hace `EnsureCampaignBots` (que ya exige `WorldReady()` y humano vivo) **de uno en uno por tick**: el bucle de excedente para tras la primera baja (`deleted_this_tick`).
2. **`SafeDeleteBotUnit` blinda la cadena**: antes de tocar armas ya desenlazaba del padre; ahora ademas, justo antes de `object_delete(unit)`, recorre `first_object_index` (maximo 8, validando indice/sal/address) y hace `object_detach` de cada hijo, y deja `first_object_index = NONE`. Ninguna ruta deja hijos ni padres apuntando a memoria liberada.

**Verificacion:** `Release|Win32` con **0 errores** (`build_159w_release.log`, `exit=0`). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`08715A159B1C7F104C285801F6ED4F6A3D18189A1E89A9C643589C3C1BC922B2`** (1616384 bytes).

**Que buscar en runtime:** bajar `Campaign Bots` de 14 a 13 (y seguir bajando) en F8 con 15 bots y Warthog ya no crashea: cada segundo-tick aparece `deleting bot N` y el contador baja de uno en uno, sin tocar el render.
## 159X. Crash `0x4F9F7A` al restar bots desde F8: `SetBotCount` borraba, sidearm fuera y `unit_kill` al retirar

**Preservacion:** `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp`, �149-�159W y los candados intactos.

**Causa:** el cambio de contador de F8 entra en `SetBotCount`, que ademas de escribir `m_count` llamaba a `EnsureBotPlayers()` y **`RemoveBots(BotCount() - WantedBotCount())`** en el hilo de UI/Render: el borrado (`object_delete` sobre un bipedo **armado**) ocurria a mitad de frame y `0x4F9F7A` recorria `parent_object_index` sobre el objeto ya liberado. `SweepZombieBotBipeds` sobre 91 bipedos nunca fallo porque usa `unit_kill`.

**Cambios (solo `opence_bots_module.cpp`):**
1. **Sin sidearm:** eliminada la entrega de la segunda arma (�158P) en `SpawnCampaignBotUnit`; cada bot de campana lleva **una sola** arma principal (menos hijos en el bipedo y ruta de borrado mas simple).
2. **F8 100 % desacoplado:** `SetBotCount` **solo** escribe `m_count`; ya no llama a `EnsureBotPlayers()` ni a `RemoveBots()`. El spawn y la retirada los hace `EnsureCampaignBots` en el tick logico (con `WorldReady()`), y el excedente se quita **de uno en uno por tick**.
3. **Retirada nativa:** nuevo `RetireCampaignBotUnit`: desenlaza y borra el arma con `object_detach` + `object_delete` y despues llama a **`unit_kill(unit)`** (el motor suelta el resto de hijos y mata el bipedo) en lugar de `object_delete`. El bucle de excedente lo usa y saca el slot de `g_campaign_bot_units`.

**Verificacion:** `Release|Win32` con **0 errores** (`build_159x2_release.log`, `exit=0`; `159x` fallo porque la edicion por lineas dejo `SetBotCount` sin su llave de cierre, restaurada). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`B6B94407ABA516345C9145F5ED7DD23094AF0FDBCB4B165E7373E02C1BF5C938`** (1616384 bytes).

**Que buscar en runtime:** bajar `Campaign Bots` de 5 a 4 (y seguir) en F8 sin crash: el log deja de mostrar `deleting bot` en el tick de la pulsacion y aparece uno por tick logico (`retiring bot N via unit_kill`); los bots llevan una sola arma.
## 159Y. `RetireCampaignBotUnit` pasa a ser `unit_kill` puro (fin del `0x4F9F7A` al restar bots)

**Preservacion:** `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp`, �149-�159X y los candados intactos.

**Confirmado:** el texto `[CAMPAIGN] WantedBotCount changed ->` vive en el **registro de cambio de contador de `EnsureCampaignBots`** (bloque que solo escribe el log y el valor `wanted`; no borra nada). El `deleting bot N` que le sigue sale del bucle de excedente del mismo tick, que llamaba a `RetireCampaignBotUnit` y este **aun desenlazaba y borraba el arma** con `object_detach` + `object_delete` antes de `unit_kill`; ese `object_delete` sobre el hijo armado es lo que rompia `parent_object_index`.

**Cambio (solo `opence_bots_module.cpp`):** `RetireCampaignBotUnit` queda reducido a **`unit_kill(unit)`** (sin `object_detach` ni `object_delete` de nada): el motor suelta el arma al suelo y desmonta todos los hijos de forma 100 % nativa. `EnsureCampaignBots` sigue retirando el excedente de uno en uno por tick en la fase logica y saca el slot de `g_campaign_bot_units`.

**Verificacion:** `Release|Win32` con **0 errores** (`build_159y_release.log`, `exit=0`). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`2F1CDD5A6BF26CA506494D5097B0C5E5E7D3F7E016FA3659E900195D641F3ABA`** (1615872 bytes).

**Que buscar en runtime:** bajar `Campaign Bots` de 14 a 13 (y seguir) en F8 sin crash: el bot sobrante muere como una baja normal (suelta el arma al suelo) y el contador baja de uno en uno por tick logico.
## 159Z. Limpieza diferida de bots retirados: `unit_kill` + `object_destroy` a +2 ticks + GC

**Preservacion:** `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp`, �149-�159Y y los candados intactos.

**Nota:** BlamLib **no expone `unit_kill_silent`**; se mantiene `Yelo::blam::unit_kill` (el motor no reproduce grito en un b�pedo sin jugador) como unica via segura de baja.

**Flujo nuevo (solo `opence_bots_module.cpp`):**
1. **Cola de limpieza diferida** `g_pending_destroy[64]` con `QueuePendingDestroy(handle)` (handle + `due_tick = now + 2`).
2. `RetireCampaignBotUnit` (excedente de `EnsureCampaignBots`): guarda las armas del bot y el propio `unit` en la cola y llama a **`unit_kill`** (nada de `object_detach`/`object_delete` en caliente). `SweepZombieBotBipeds` encola tambien cada b�pedo barrido tras `unit_kill`.
3. **`ProcessPendingDestroy()`** se ejecuta al inicio de `EnsureCampaignBots` (tick logico, tras `WorldReady`): para cada entrada con `now >= due_tick`, valida indice/sal/address y llama a **`object_destroy`** solo sobre esos handles exactos (cadaver y armas ya desenlazados nativamente por el motor), dejando `[HUNT] pending destroy: N object(s) freed`.
4. **GC del pool:** cuando `WantedBotCount() == 0` y la cola esta vacia se pone una sola vez `Yelo::Objects::ObjectGlobals()->garbage_collect_now = true` (se rearma al volver a pedir bots). No toca IA nativa ni armas del escenario.

**Verificacion:** `Release|Win32` con **0 errores** (`build_159z_release.log`, `exit=0`). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`2719047922D70A2E82078EBA04D59EB32473D1CF1E08BC4D2159FBDA8B7C4A12`** (1617920 bytes).

**Que buscar en runtime:** al bajar bots no queda cadaver ni arma en el suelo (`[HUNT] pending destroy: N object(s) freed` a los 2 ticks), y al llegar a 0 el pool se recoge una vez; los objetos del mapa y la IA nativa siguen intactos.
## 160A. `SweepZombieBotBipeds` deja de exigir `WantedBotCount() == 0`

**Preservacion:** `opence_bots_donor.cpp`, `opence_bots_net.cpp`, `opence_bots_ballistics.hpp`, �149-�159Z y los candados intactos.

**Bug:** tras un `checkpoint/revert` con bots activos (`wanted = 2`) el `.bin` restauraba tambien los bipedos de la sesion anterior y `SweepZombieBotBipeds` no los tocaba porque solo corria con `WantedBotCount() == 0`; quedaban corriendo sin cerebro.

**Cambio (solo `opence_bots_module.cpp`):** eliminado el `if(WantedBotCount() != 0) return;`. El barrido corre siempre que `WorldReady()` y el mapa esta cargado (tras el warmup inicial o desde `revert purge done`), y sigue exigiendo `player_index == NONE` **y** `actor_index == NONE`, excluyendo la unidad del humano y **todo** lo registrado en `g_campaign_bot_units`; cada bipedo se retira con `unit_kill` + `QueuePendingDestroy` (limpieza a +2 ticks de �159Z). La IA nativa (`actor_index != NONE`) nunca se toca.

**Verificacion:** `Release|Win32` con **0 errores** (`build_160a_release.log`, `exit=0`). `C:\HALOCE\dinput8.dll` (hard link al binario) SHA-256 **`FCD9BDB286E33A617A434C09E85217D160055DDFF214577B749943B81BC08B14`** (1617920 bytes).

**Que buscar en runtime:** revertir con `Campaign Bots = 2` ya no deja b�pedos viejos corriendo: aparecen `sweeping zombie bot biped ... via unit_kill` y `swept N` aunque haya bots pedidos, sin tocar a los bots vivos ni a los Marines de la IA.