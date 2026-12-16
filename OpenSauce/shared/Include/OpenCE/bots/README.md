# OpenCE bots -> OpenSauce (módulo aislado)

Este directorio contiene la IA de bots de OpenCE, vendorizada y adaptada para
compilar dentro de OpenSauce **sin tocar la lógica del motor**.

## Qué hay aquí

| Fichero | Qué es |
| --- | --- |
| `bots.c`, `bots.h` | Código de los bots de OpenCE (vendorizado, sin modificar). |
| `bots_combat.c`, `bots_combat.h` | Lógica de combate de los bots (vendorizada). |
| `opence_bots_types.h` | Espejos de frontera: los tipos que cruzan entre OpenCE y OpenSauce. |
| `opence_bots_layout_audit.c` | Auditoría de layouts **en tiempo de compilación**. |
| `opence_bots_compat.h` | Shim de compatibilidad con MSVC 2013 (`/FI`, solo para las `.c` de OpenCE). |
| `opence_bots_bridge.cpp` | El puente: el único punto donde se encuentran los dos motores. |
| `opence_bots_settings.hpp/.cpp` | Settings `OpenCE.Bots` (`Count`, `Skill`, `Teams`, `Trace`). |
| `opence_bots_module.hpp/.cpp` | Glue del módulo (arranque, ciclo de mapa, update). |
| `opence_bots_path.h` | Frontera neutral del pathfinding: estructuras e interfaz `__cdecl`. |
| `opence_bots_pathfinder_core.hpp` | Núcleo del pathfinder (grafo, caminabilidad, A\*, suavizado), sin motor. |
| `opence_bots_pathfinder.cpp` | Lado OpenSauce: el BSP de colisión vivo → grafo → búsquedas. |
| `opence_bots_path_api.c` | Lado OpenCE: la API de path que espera `bots.c` y la estructura del mapa de OpenCE. |
| `opence_bots_pathfinder_test.cpp` | Test autónomo del núcleo (no entra en el build). |
| `opence_bots_runtime.cpp` | Traducción de los datums vivos de CE 1.10 a espejos con layout de OpenCE (hito 2B). |
| `opence_bots_tags.cpp` | Traducción de las definiciones de tags que leen los bots (hito 2B, cola). |

El árbol de OpenCE completo está en `OpenSauce/shared/Include/OpenCE/source/`
(solo se compilan `bots.c` y `bots_combat.c`; el resto se usa como
referencia y para la auditoría).

## Estado

El módulo **compila** (`Release|Win32` y `Debug|Win32`, 0 errores) y está
**registrado** en el motor mediante el mecanismo de *project components*
(`Common/GameSystemComponents.OpenCEBots.inl`), que no requiere modificar
ninguna lógica del motor.

Los bots, sin embargo, **no aparecen en el juego todavía**, y es a propósito:

1. **Un bot de OpenCE es un jugador de red**, creado por el lobby del
   servidor de red. Inyectar su acción en el juego es, por tanto, trabajo
   del netcode, que está pospuesto por decisión propia. `bots_update_actions`
   solo controla jugadores con `machine_index` de bot, y hoy no los hay.
El **mundo ya está vivo** (hito 2B): `opence_bots_runtime.cpp` lee los datums
de CE 1.10 y rellena, campo a campo, espejos con el layout de OpenCE que los
bots reciben, y `opence_bots_tags.cpp` hace lo mismo con las definiciones de
tags (armas, proyectiles, objetos, máquinas, unidades) y los bloques de tags.
Los headers vendorizados siguen sin modificar y la auditoría valida cada
offset en compilación.

`opence_bots_layout_audit.c` es el **tripwire**: en cuanto los headers
vendorizados se porten a CE 1.10, deja de compilar y avisa de que el puente
tiene que actualizarse.

## Pathfinding (hito 2C)

CE 1.10 no tiene datos de pathfinding (los bloques `pathfinding_surfaces` y
`pathfinding_edges` del `sbsp` van vacíos), así que el pathfinding **no** es
el de OpenCE (que es un grafo sobre esas superficies) sino un **pathfinder
nativo sobre el BSP de colisión** del mapa vivo:

- `opence_bots_pathfinder_core.hpp` es el núcleo: el grafo (nodo = superficie
  de colisión caminable, arista = borde compartido), la búsqueda **A\*** y el
  suavizado. No depende del motor, y por eso el pathfinder del motor y el
  test son el mismo código.
- `opence_bots_pathfinder.cpp` (lado OpenSauce) lee
  `Yelo::Scenario::CollisionBsp()` y lo pasa al núcleo en estructuras neutras.
- `opence_bots_path_api.c` (lado OpenCE) responde la API que `bots.c` espera
  (`path_state_new/find/build_path`, `path_smooth`, `path_node_from_hash_table`)
  y entrega a los bots la estructura del mapa en las estructuras de OpenCE,
  con la caminabilidad de cada superficie en los bytes de
  `pathfinding_surfaces` (bit 6 caminable, bit 7 rompible).

Una superficie es caminable cuando la normal de su plano (orientada con el
signo del designador, que apunta hacia fuera de la superficie) tiene
`k >= 0.5`: suelos y rampas sí; muros, techos y Faces muy inclinadas no. El
anillo de las aristas se recorre igual que lo recorre el código de colisión
del juego (`side = (edge.surface_indices[1] == superficie)`).

Diferencias con el path de OpenCE, documentadas a propósito: el suavizado
aquí quita esquinas (tramo recto que sigue sobre las superficies del camino)
en vez de hacer evasión de obstáculos por píldoras; la evasión de obstáculos
de `path_state_build_path` no se ha portado (el propio `bots.c` tiene su
camino *unavoided* para eso); y el estado de las superficies rompibles ya
rotas no es consultable desde BlamLib, así que no se excluyen.

El test `opence_bots_pathfinder_test.cpp` se compila y ejecuta a mano (no
entra en el build) y valida el núcleo sobre un BSP sintético:

```
cl /nologo /EHsc /I"<repo>\OpenSauce\shared\Include\OpenCE\bots" ^
   opence_bots_pathfinder_test.cpp /Fe:pathfinder_test.exe
pathfinder_test.exe
```

## Lo que sí está vivo

Configuración, log, tiempo de juego, estado de juego, equipos, test de
partida local, nombres de tags, consultas de colisión (traducidas campo a
campo: el resultado de colisión de CE 1.10 y el de OpenCE tienen el mismo
layout, pero el motor guarda el índice de nodo antes que el de región y da
un handle salado donde OpenCE usa el índice absoluto), el **pathfinding**
sobre el BSP de colisión del mapa vivo y los **datums de runtime**
(objetos, unidades, bipeds, armas, ítems, jugadores, iteradores, posición
de la cabeza, dispositivos y escenario), traducidos a espejos de OpenCE
layout por `opence_bots_runtime.cpp`.

## Cómo revertirlo

Tres líneas, en tres ficheros:

1. `OpenSauce/Halo1/Halo1_CE/Halo1_CE.vcxproj`: quitar el import de
   `OpenCE_Bots.props`.
2. `OpenSauce/Halo1/Halo1_CE/Common/GameSystemComponent.Definitions.inl`:
   quitar el include de `Common/GameSystemComponents.OpenCEBots.inl`.
3. `OpenSauce/Halo1/Halo1_CE/Common/GameSystems.cpp`: quitar el include de
   `OpenCE/bots/opence_bots_module.hpp`.

Y, si se quiere quitar también el código, borrar `OpenSauce/shared/Include/OpenCE/`
y `OpenSauce/shared/config/msbuild/OpenCE_Bots.props`.

La base de compilación (Fase 1) sigue dando 0 errores sin nada de esto.
