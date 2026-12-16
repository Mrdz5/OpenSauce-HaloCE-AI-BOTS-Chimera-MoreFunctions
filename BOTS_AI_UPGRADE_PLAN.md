# BOTS_AI_UPGRADE_PLAN.md — Fase 4: IA Avanzada y Compatibilidad OpenCE

Plano de implementación para los bots de OpenCE integrados en OpenSauce (`dinput8.dll`,
Halo Custom Edition 1.10.0.621). Todo el análisis de referencia está hecho sobre el
clon local `halo-content-evolved-main\` (OpenCE: descompilación de Halo Xbox 01.01.14.2342
+ port), especialmente `source\` (juego) y `port\linux\game\bots*.c` (los bots completos).

> **Estado de este documento:** plano. No se ha tocado ningún `.cpp`/`.hpp` ni compilado
> nada en el turno en que se escribió. Otra sesión está trabajando en `opence_bots_net.cpp`.

---

## §0. Contexto, estado actual y reglas

### 0.1 Qué existe hoy (módulo de bots en OpenSauce)

Todo el módulo vive en `OpenSauce\shared\Include\OpenCE\bots\` y se compila desde
`OpenSauce\shared\config\msbuild\OpenCE_Bots.props` (importado por `Halo1_CE.vcxproj`):

| Fichero | Papel |
|---|---|
| `bots.c`, `bots.h`, `bots_combat.c/.h` | Cerebro de OpenCE, vendorizado sin modificar. Produce `opence_player_action` por bot/tick (`bots_update_actions`). |
| `opence_bots_types.h` | Espejos de frontera C/C++ con layout de OpenCE (`#pragma pack(push,8)`), auditados por `opence_bots_layout_audit.c`. |
| `opence_bots_runtime.cpp` | Traduce los datums vivos de CE 1.10 a los espejos de OpenCE (objetos, unidades, jugadores, armas, ítems, escenario). Accesores `extern "C" __stdcall` que llama `bots.c`. |
| `opence_bots_tags.cpp` | Traducción de definiciones de tags (`tag_get`) que leen los bots: armas, proyectiles, objetos, máquinas, unidades. |
| `opence_bots_bridge.cpp` | Punto único de encuentro de los dos motores; posee `extern "C" void* player_data` y los accesores que `bots.c` espera. |
| `opence_bots_pathfinder.cpp` / `opence_bots_pathfinder_core.hpp` / `opence_bots_path_api.c` | Pathfinder nativo sobre el `collision_bsp` vivo (A*, caminabilidad, suavizado). Lee `Yelo::Scenario::Scenario()` y `Yelo::Scenario::CollisionBsp()` (BlamLib). |
| `opence_bots_module.cpp/.hpp` | Glue del módulo: registro como *project component*, hooks de tick, creación de jugadores bot, inyección de control vía `unit_control`. |
| `opence_bots_settings.hpp/.cpp` | Settings `OpenCE.Bots`: `Count`, `Skill`, `Teams`, `Trace`. |
| `opence_bots_net.hpp/.cpp` | Fase 3 (netcode retail): broadcast `add_player_ingame` e inyección de acciones en las colas del servidor. **Otra sesión lo está tocando ahora mismo.** |
| `Game/Console.cpp/.hpp` (Halo1_CE) | Hook de consola en `0x4C9A63`: `bot_skill`, `bot_team`, `bot_count`, `bot_trace`. |

Direcciones ya verificadas de `haloce.exe` 1.10.0.621 (imagen base 0x400000; ver AGENTS.md §9):

| Dirección | Qué es |
|---|---|
| `0x45C0F0` | Tick del juego (`game_connection` word en `0x6B47B0`: 0 local / 2 servidor → `0x476C30`; 1 cliente → `0x477130`). |
| `0x476C30` (ret `0x477127`) | `players_update_before_game` del servidor/local — **hook del servidor** (`PTR_PLAYERS_UPDATE_BEFORE_GAME_SERVER_HOOK`). |
| `0x477130` (ret `0x47755B`) | Versión cliente — hook (`..._CLIENT_HOOK`). |
| `0x451410` | `units_update` (el control se inyecta antes). |
| `0x566EB0` | `unit_control(EAX=handle unidad, EDX=&s_unit_control_data[0x40], pila=update id)`. |
| `0x4E1930` / `0x475870` | `network_game_add_player` / `update_server_add_player`. |
| `0x4E1CC0` | Alta de jugador en partida → broadcast `_message_server_add_player_ingame`. |
| `0x475900` + `0x68CD88/90` | `update_server_next_update` + globals de colas (datum de cola `0x64`, `current_action` `s_player_action`[0x20] en `+8`). |
| `0x461AD0` / `0x461D10` | Comprobación de reaparición / spawn de jugador. |
| `0x4C9A63` / `0x4C9DC0` | Call site de consola / `console_process_command`. |
| `0x4F238A` / `0x457660` | Despacho de efectos de daño / `player_effect_start` (guardas del hito 2K). |
| Crash sites conocidos | `0x4E6D61` (lookup de máquina en puntuación), `0x4E466F`/`0x4E4A76` (stall/mensajes con `connection`), `0x47CB4F` (arrays dimensionados con `maximum_players`). |

### 0.2 Reglas de la Fase 4 (heredadas de la Fase 2/3)

1. **Cero cambios en la lógica del motor**: no se tocan offsets existentes ni structs de
   CE. Solo hooks/adaptadores nuevos. Nada de la Fase 4 toca `opence_bots_net.cpp` (hito
   en curso por otra sesión) ni introduce netcode.
2. Ficheros nuevos exclusivamente en `OpenSauce\shared\Include\OpenCE\bots\`; si hacen
   falta compilar, se añaden a **nuestro** `OpenCE_Bots.props` (propietario, aislado), o a
   un props nuevo importado con **una línea** más en `Halo1_CE.vcxproj`.
3. Los espejos de frontera (`opence_bots_types.h`) y la auditoría (`opence_bots_layout_audit.c`)
   son la barrera: cualquier campo nuevo de CE 1.10 que se necesite se expone como accesor
   nuevo en `opence_bots_runtime.cpp` (traducción campo a campo), nunca con casts.
4. Reversibilidad: retirar las líneas de registro del componente devuelve la base a 0 errores.
5. El agente no ejecuta el juego: verificación = build 0 errores (`Release|Win32`) + trazas
   que el usuario captura (`C:\HALOCE\opence_bots_trace.log`, consola).

### 0.3 Cómo llegan las decisiones del cerebro al juego (recapitulación)

El flujo por tick es: hook del servidor (`0x477127`) → `bots_update_actions(actions[128])`
(cerebro OpenCE) → `InjectActions` en `opence_bots_module.cpp` construye el
`s_unit_control_data` (0x40) y lo aplica con `unit_control` (`0x566EB0`) + escritura directa
en `unit->unit.control_data` (`0x478`). Los bits de control que la Fase 4 usará
(`source\units\units.h` de OpenCE, líneas 111/119) son idénticos a los de CE 1.10:

```c
enum unit_control_flags   /* units.h:111.. */
{
    _unit_control_throttle_bit,          /* 0  */
    _unit_control_primary_trigger_bit,   /* 1  */
    _unit_control_secondary_trigger_bit, /* 2  */
    _unit_control_jump_bit,              /* 3  */
    _unit_control_crouch_modifier_bit,   /* 4  */
    _unit_control_flashlight_bit,        /* 5  */
    _unit_control_melee_bit,             /* 6  */
    _unit_control_action_bit,            /* 7  */  <-- recoger armas / subir a vehículos
    _unit_control_throw_grenade_bit,     /* 8  */
    _unit_control_weapon_swap...,
    _unit_control_weapon_reload_bit,     /* 11 */
    _unit_control_swap_weapons_bit,      /* 12 */ <-- cambiar de arma
    ...
};
```

---

## §1. Exploración global del mapa y objetivos tácticos

**Objetivo:** que los bots no patrullen "en círculos alrededor de su base" sino que
conozcan todo el mapa: dónde caen las armas/powerups, dónde están las bases/banderas,
dónde reaparecen los enemigos y qué zonas definen objetivos (hill, volumen de asalto).

### 1.1 De dónde se lee (memoria, via BlamLib — sin offsets nuevos del exe)

`Yelo::Scenario::Scenario()` (BlamLib, `blamlib\Halo1\scenario\scenario.hpp:53`) devuelve
el `TagGroups::scenario*` del mapa cargado — el mismo acceso que ya usa
`opence_bots_pathfinder.cpp:116`. Los bloques que interesan están en
`blamlib\Halo1\scenario\scenario_definitions.hpp` (tamaños auditados con `BOOST_STATIC_ASSERT`):

```cpp
// scenario_definitions.hpp:225+  (struct TagGroups::scenario)
TAG_TBLOCK(player_starting_profiles, scenario_starting_profile);   // línea 286
TAG_TBLOCK(player_starting_locations, scenario_player);            // 287 (== "players" de OpenCE)
TAG_TBLOCK(trigger_volumes, scenario_trigger_volume);              // 288
TAG_TBLOCK(recorded_animations, recorded_animation_definition);    // 289
TAG_TBLOCK(netgame_flags, scenario_netpoint);                      // 290 (banderas/bases/hills/teleporters)
TAG_TBLOCK_(netgame_equipment, scenario_netgame_equipment);        // 291 (armas/powerups del mapa)
TAG_TBLOCK(starting_equipment, scenario_starting_equipment);       // 292
```

Estructuras (mismas que OpenCE usa; OpenCE las declara en
`source\scenario\scenario_definitions.h`):

| Struct | Tamaño | Campos clave | Uso táctico |
|---|---|---|---|
| `scenario_netgame_equipment` (`scenario_definitions.hpp:118`, 0x90) | `flags` (long), `game_types[4]`, `team_index`, `respawn_time`, `runtime_object_index` (datum; el motor lo rellena con el objeto vivo), `position`, `facing_degrees`, `item_collection` ('itmc') | `runtime_object_index` ≠ NONE ⇒ el ítem está en el suelo **ahora**; `item_collection` + `tag_get` da qué armas/powerups spawnear allí. | Nodos de patrulla + control de armas pesadas + powerups. |
| `scenario_netpoint` (== `scenario_netgame_flag`, `scenario_definitions.hpp:108`, 0x94) | `position`, `facing_degrees`, `type` (`scenario_netgame_flag_type`), `team_index`, `weapon_group` | Bases CTF (`_netgame_flag_ctf_flag`=0, con `team_index` 0/1), vehículos de flag (1), ball (2), race (3/4), vegas (5), teleporters (6 source / 7 target), hill (8). | Asalto/defensa de bases, hill, rutas por teleporters. |
| `scenario_player` (`scenario_definitions.hpp:83`, 0x34; en OpenCE `player_starting_location`, `source\scenario\scenario_definitions.h:116`) | `position`, `facing`, `team_designator`, `bsp_index`, `game_types[4]` | Spawns del mapa filtrables por modo de juego. | Puntos de vigilancia/patrulla y "spawn hunting" (en FFA los spawns enemigos). |
| `scenario_trigger_volume` (`scenario_definitions.hpp:94`, 0x60) | `type` (0 = axis-aligned, 1 = oriented), `name` (32), `forward`, `up`, `position`, `extents/transform` | Volúmenes del escenario con nombre. | Zonas objetivo con nombre (`volumen "base_invasora"`), campaña y mapas custom. |

El enum de tipos de flag (OpenCE `source\scenario\scenario_definitions.h:49-57`,
coincidente con BlamLib `Enums::scenario_netgame_flag_type`):

```c
_netgame_flag_ctf_flag = 0, _netgame_flag_ctf_vehicle, _netgame_flag_oddball_ball_spawn,
_netgame_flag_race_track, _netgame_flag_race_vehicle, _netgame_flag_vegas_bank,
_netgame_flag_teleporter_source, _netgame_flag_teleporter_target, _netgame_flag_hill
```

### 1.2 Cómo lo lee el código de referencia (patrones a imitar)

- **Filtrado por modo de juego** — `netgame_verify_equipment` (`source\game\game_engine.c:9213`):
  recorre `scenario->netgame_equipment` y cuenta los que pasan
  `match_game_type(game_type, 4, equipment->game_type)`. Igual hay que filtrar los
  `game_types[4]` de spawns y equipment contra `game_variant->game_engine_index`.
- **Bases CTF** — `find_netgame_flags` (`source\game\game_engine.c:6293`, decl.
  `game_engine.h:773`) y el assert de layout `offsetof(struct scenario, netgame_flags) == 0x378`
  (`game_engine_king.c:170-171`) confirman bloque y semántica. El port de bots hace lo mismo
  en su preparación de mapa (ver abajo).
- **El port de bots ya lo hace** (`port\linux\game\bots.c`):
  - `bots_prepare_map` (`bots.c:3287`) construye los *roam points* del mapa.
  - `bots_add_roam_point` (`bots.c:2381`): punto + superficie bajo él (`bots_surface_below`,
    `bots.c:1673`); cap `BOTS_MAXIMUM_ROAM_POINTS`.
  - Lee `scenario->players` (starting locations) y `scenario->netgame_flags` para trazas y
    lugares (`bots.c:3443-3462`); teleporters source→target por `team_index` (`bots.c:3327-3342`);
    stands CTF por equipo (`bots.c:3535-3545`): `flag->type == _netgame_flag_ctf_flag && team 0|1`.
  - `bots_object_marks_place` (`bots.c:3025`): un scenery/máquina que "cubre" un netgame_flag
    no se cierra nunca como obstáculo (¡los stands/base no se aprenden como muros!).
  - Ladders: `bots_prepare_ladders` (`bots.c:3152`) + bit `BOTS_COLLISION_SURFACE_CLIMBABLE_BIT`
    de `collision_surface.flags` (Boarding Action, Prisoner, Sidewinder).
  - CTF/King en vivo: `bots_ctf_update` (`bots.c:5488`), `bots_ctf_carrying` (`5506`),
    `bots_king_on_hill` (`258`).
- **Trigger volumes en runtime** — `scenario_trigger_volume_test_point(index, &position)`
  (`source\scenario\scenario.c:966`): axis-aligned compara bounds; oriented construye una
  matriz 4x3 con `position/forward/up`. BlamLib ya lo expone para nosotros:
  `Yelo::Scenario::scenario_trigger_volume_test_point(int32, const real_point3d&)`
  (`blamlib\Halo1\scenario\scenario.hpp:85`) y su variante `..._test_object` (`:88`).

### 1.3 Qué se añade a nuestro módulo (plano exacto)

**Fichero nuevo:** `OpenCE/bots/opence_bots_map.hpp/.cpp` (C++ lado OpenSauce; usa BlamLib,
no toca OpenCE). Nada de esto toca `opence_bots_net.cpp`.

```cpp
namespace Yelo::OpenCE::Bots::Map {
  struct s_landmark {
    real_point3d   position;      // en suelo (raycast hacia abajo via pathfinder)
    long           surface_index; // superficie caminable más cercana (grafo A*)
    short          kind;          // _landmark_weapon/_powerup/_base/_flag/_hill/_spawn/_teleporter
    short          team_index;    // NONE en FFA/spawns
    short          priority;      // armas: valor (§2); bases/hill: alto; spawns: bajo
    datum_index    live_object;   // si es equipment vivo (se refresca por tick)
    unsigned long  last_seen_tick;
  };
  void  InitializeForNewMap();          // lee el scenario y construye la lista
  void  DisposeFromOldMap();            // libera
  void  RefreshLive();                  // por tick: runtime_object_index de cada equipment
  const s_landmark* Get(unsigned long *count);
  bool  ObjectiveFor(const s_bot_state& bot, real_point3d *goal, long *surface_index);
}
```

Semántica de `InitializeForNewMap` (una sola pasada al cargar el mapa, como
`bots_initialize_for_new_map` del port):

1. `scenario = Yelo::Scenario::Scenario()`; si `scenario->type != _scenario_type_multiplayer`
   → salir (los bots solo juegan multiplayer).
2. **Equipamiento**: para cada `netgame_equipment` que pase el filtro de `game_types[]`
   (idéntico a `match_game_type` del engine): resolver `item_collection` ('itmc') con el
   `tag_get` de `opence_bots_tags.cpp` → cada weapon del `itmc` se registra como landmark
   `kind=weapon` con `priority = bots_weapon_value(nombre del tag)` (§2.2) y
   `kind=powerup` si es equipo/powerup (`bots_powerup_kind`, `port\bots.c:2309`).
3. **Banderas/bases**: `netgame_flags` con `type == _netgame_flag_ctf_flag` y
   `team_index` 0/1 → landmarks `kind=base` (asalto/defensa). `type == _netgame_flag_hill`
   → `kind=hill`. Teleporters source/target emparejados por `team_index` → el pathfinder
   añade una "portal edge" (los bots del port los usan como atajos, `bots.c:3327`).
4. **Spawns**: `player_starting_locations` filtradas por `game_types[]` → landmarks
   `kind=spawn` (vigilancia/patrulla; en equipos, las de `team_designator` enemigo).
5. Cada punto se baja a suelo con la misma rutina del pathfinder
   (`opence_bots_pathfinder.cpp`: superficie caminable debajo) y se inserta como **nodo
   extra del grafo** con aristas a las superficies que lo tocan (`bots_surface_below`
   del port hace exactamente esto).
6. Trazas (una línea, estilo existente): `OpenCE bots: map layer: W weapons, P powerups,
   B bases, H hills, S spawns, T teleporters, V trigger volumes`.

**Objetivos por modo** (`ObjectiveFor`):
- **CTF/Assault**: atacante → base enemiga (`team_index != mío`); defensa → base propia;
  portador de bandera → base propia (mismo modelo que `bots_ctf_update` del port).
- **KOTH**: hill más cercana no dominada (`_netgame_flag_hill`).
- **Slayer/FFA**: patrulla con memoria — rondar landmarks de arma pesada libres,
  spawn points recientes (donde murió/reapareció un enemigo), y centro del mapa;
  nunca repetir el mismo objetivo antes de N segundos (evita el "rodeo a la base").

**Trigger volumes**: se exponen como zonas nombradas consultables por el módulo
(`Yelo::Scenario::scenario_trigger_volume_test_point`) para dos usos: (a) en mapas que
marcan zonas de armas con volúmenes, preferir patrullar dentro de ellos; (b) trazas.
**No** se activa ningún script del escenario: solo lectura.

**Gancho en el módulo:** en `InitializeForNewMap`/`DisposeFromOldMap` de
`opence_bots_module.cpp` (junto a los ya existentes) llamar a `Map::InitializeForNewMap`
/ `Map::DisposeFromOldMap`; en cada tick (hook del servidor, antes de
`bots_update_actions`) llamar a `Map::RefreshLive()` para refrescar
`runtime_object_index` de los landmarks de equipment.

---

## §2. Recogida y selección inteligente de armas

**Objetivo:** prioridad realista sobre 10+ armas (Sniper > Rocket > Shotgun > Pistol >
AR > Plasma…), verificación de munición, recogida con el bit de acción y cambio de arma
con el bit de swap — usando el pipeline de pickup del propio motor.

### 2.1 Cómo el motor (y el port) hacen la recogida

Cadena en OpenCE (`source\`, igual en CE 1.10 retail):

```
(unidad con _unit_control_action_bit apretado)
bipeds.c:4416   TEST_FLAG(biped->unit.control_flags, _unit_control_action_bit)
   └─ players.c:4917   player_examine_nearby_objects(player, objeto_cercano)   [players.c:4883]
        ├─ player_examine_nearby_unit     (players.c:4423)
        ├─ player_examine_nearby_vehicle  (players.c:4434)  → §3
        ├─ player_examine_nearby_device   (players.c:4752)
        └─ player_examine_nearby_item     (players.c:4528)
             └─ unit_should_autopick_weapon (players.c:4049)
                  └─ unit_approve_weapon_pickup (units.c:1931)   // no tener ya ESA definición
                     + _weapon_doesnt_count_toward_maximum_bit   // flag del arma
                     + weapon_count == 0 || weapon_count < 2
                     + game_engine_force_autopickup (game_engine.c)
```

- `unit_approve_weapon_pickup(unit_index, weapon_index)` (`units.c:1931`): rechaza solo si
  ya hay un arma del **mismo definition_index** en el inventario
  (`unit->unit.weapon_object_indices[]`, `MAXIMUM_WEAPONS_PER_UNIT`).
- El bit **`_unit_control_action_bit`** (`units.h:111`) es lo único que hay que escribir
  desde nuestro módulo mientras el bot está de pie sobre/junto al arma: el motor hace
  el examen y la recogida por su propio camino de jugador (los bots son jugadores).
- Cambio de arma: **`_unit_control_swap_weapons_bit`** (`units.h:119`); nuestro `bots.c`
  vendorizado ya lo usa (`bots.c:2765`) cuando el arma actual está vacía.

Estado actual de nuestro cerebro vendorizado (no tocar el vendorizado; ampliar por el puente):
`bots_find_item` (`OpenCE\bots\bots.c:773`) ya busca el arma mejor que la actual con
`object_iterator_new(&iterator, _object_mask_weapon, 0)`, saltando ítems con
`parent_object_index != NONE`, no conectados al mapa, atados a un unidad o marcados
inaccesibles, y puntúa `score = distance - (value - current_value) * 3.0f`.
`bots_weapon_empty` (`bots.c:536`: `rounds_loaded + rounds_total <= 0`) y
`bots_weapon_loaded` (`bots.c:547`, fracción 0..1) ya leen munición de
`weapon->weapon.magazines[0]`.

### 2.2 Tabla de prioridades (la del port, `port\linux\game\bots.c:1927`)

`bots_weapon_value_compute(definition_index)` — match por substring del nombre del tag:

```c
{ "rocket", 9 }, { "sniper", 8 }, { "shotgun", 8 }, { "fuel rod", 7 }, { "plasma_cannon", 7 },
{ "plasma pistol", 3 }, { "pistol", 7 }, { "assault rifle", 6 }, { "needler", 5 },
{ "plasma rifle", 5 }, { "flamethrower", 4 }, { "flag", -1 }, { "ball", -1 }, { "skull", -1 },
/* default: 4 */
```

Otros parámetros por arma ya computados en el port (copiar la lógica, no el fichero):

| Función (port `bots.c`) | Línea | Qué da |
|---|---|---|
| `bots_weapon_tap_ticks_compute` | 1956 | Pulsar-a-pulsar si trigger `latched` o `charging_time > 0`; rate = `trigger->initial_rate_of_fire`. |
| `bots_weapon_range_compute` | 1972 | Distancia de combate mantenida: shotgun/flamethrower 2.0, sniper 18.0, rocket/fuel rod/plasma_cannon 12.0, plasma pistol/needler 5.0, pistol 9.0, resto 7.0. |
| `bots_weapon_level_compute` | 1995 | `headshots` (pistol no-plasma, sniper), `sniper` (`_weapon_trigger_use_error_when_unzoomed_bit` && `zoom_level_count > 0`), `blooms` (error upper > lower). |
| `bots_weapon_precision_compute` | 2035 | Clasificación desde el tag, sin nombres: `BOTS_PRECISION_SPEED 6.0`, `BOTS_PRECISION_ERROR 0.0175`, `BOTS_PRECISION_SCOPE 4.0`, `BOTS_HEAVY_SPEED 1.0` (líneas 2031-2034). |
| `bots_weapon_charge_seconds` | 2185 | Carga del plasma pistol. |

Munición baja (para ir a buscar otra): `bots_tactics_weapon_low` (`port\bots_roles.c:245`):
`rounds_loaded + rounds_total <= MAX(1, magazine->rounds_loaded_maximum / 2)`
(las de batería, `rounds_loaded_maximum <= 0`, no cuentan).

### 2.3 Qué se añade a nuestro módulo (plano exacto)

**Fichero nuevo:** `OpenCE/bots/opence_bots_items.hpp/.cpp` — la tabla de armas como
*caché de definiciones* (el port la tiene en `bots_weapon_kinds`, `bots.c:692/2122`,
con `BOTS_WEAPON_KINDS` entradas y una `spare`; caduca por mapa):

```cpp
namespace Yelo::OpenCE::Bots::Items {
  struct s_weapon_kind { long definition_index; short value, tap_ticks, precision;
                         real range; boolean headshots, sniper, blooms; };
  const s_weapon_kind* Kind(long definition_index);   // cachea por mapa
  short Value(long definition_index);                 // tabla §2.2 (+4 default)
  void  Tick();   // una vez por tick: arma objetivo por bot + bits de acción
}
```

Comportamiento por bot (coordinado con el cerebro, que sigue decidiendo combate):

1. **Elección de arma objetivo**: `Items::Tick` recorre el iterator de armas del mapa vía
   los accesores de `opence_bots_runtime.cpp` (el mirror de `object_iterator` ya existe),
   aplica los mismos filtros de `bots_find_item` (parent NONE, connected, no attached,
   no inalcanzable) y el score `distance - (value - current_value)*3`. El arma elegida va
   al estado del bot y el pathfinder recibe un *sub-objetivo* (landmark de §1 con el
   `live_object` de ese arma).
2. **Munición**: si el arma actual está `bots_weapon_empty` → bit
   `_unit_control_swap_weapons_bit` (ya lo hace el cerebro vendorizado); si está
   *low* (≤ ½ cargador, §2.2) → aumentar el peso del landmark de arma/itmc cercano.
3. **Recogida**: cuando la distancia al arma elegida < 1.5 u (el radio de examen del
   motor) y `unit_approve_weapon_pickup` pasaría (no tener ya esa definición — se calcula
   con los mirrors de `weapon_object_indices`), escribir en el `s_unit_control_data`
   que inyecta `opence_bots_module.cpp`:
   `control_flags |= FLAG(_unit_control_action_bit)` durante 2 ticks y soltar
   (los bits de presión de un solo disparo se gestionan igual en el port: `bots.c:2946`
   marca `pressed = JUMP|GRENADE|EQUIPMENT|RELOAD` por tick).
4. **No tocar `bots.c` vendorizado**: la elección de arma del cerebro sigue viniendo de
   `bots_find_item`; `Items::Tick` solo añade *objetivos de viaje* y los bits de recogida.
   Si un día se quiere sustituir la heurística del cerebro, se hace desde el puente con
   la acción que este produce (igual que §4), nunca editando el vendorizado.
5. Trazas: `OpenCE bots: bot N wants WEAP "<tag>" (value X, dist Y, surface S)`.

**Verificación de la vía del motor** (paso de prueba): si el motor retail no examinara
objetos para jugadores no locales en listen server (los bots son jugadores con
`local_player_index = NONE`), plan B verificado en el port: ejecutar la recogida nosotros
— caminar hasta el arma basta para `unit_should_autopick_weapon` con `weapon_count < 2`
(auto-recogida al pisarla, `players.c:4049`), y el swap ya existe vía bits. La línea de
traza del punto 5 confirma en runtime cuál de las dos vías funciona.

---

## §3. Vehículos y soporte de artillero (Gunner seat)

**Objetivo:** que un bot elija un vehículo libre o conducido por un aliado, camine al
asiento correcto (`seat_index`), entre con el bit de acción, conduzca hacia objetivos y,
si va en el asiento de artillero (Warthog/Scorpion/Ghost/Shade), dispare la torreta.

### 3.1 Datos y funciones del motor que ya existen (referencia OpenCE)

- **Asientos en el tag**: `struct unit_seat` dentro de
  `vehicle_definitions.h`/`unit_definitions.h`; el vehículo declara `unit.seats.count`.
  La IA de campaña decide asiento por los flags de cada seat
  (`_unit_seat_filled`, `_unit_seat_is_driver`, `_unit_seat_is_gunner`,
  `_unit_seat_allow_noncombatants` — `units.c:148-154`) y por
  `seat_label_to_base_seat_index` (`units.c:190`, las etiquetas `"D"`, `"G"`, `"P"`... del tag).
- **API de asientos** (`source\units\units.h/.c`):
  - `unit_get_seat_entrance_point(unit_index, target_unit_index, seat_index, entry_position, exit_position, seat_transform)` (`units.h:615`) — dónde de pie para entrar.
  - `unit_can_enter_seat` (`units.h:890`), `unit_seat_filled` (`units.c:1793`).
  - `unit_seat_is_driver / unit_seat_is_gunner` (`units.h:936/939`).
  - `unit_enter_seat(unit_index, vehicle_index, seat_index)` (`units.c:3213`; llamada también por la IA de campaña en `ai/action_vehicle.c:875` y `ai/ai.c:3105`).
- **Entrada de jugador** (lo que usaremos): `player_examine_nearby_vehicle`
  (`source\game\players.c:4434`) — mismo examen del §2: bot de pie en el entrance point
  con `_unit_control_action_bit` → el motor lo sienta con `unit_enter_seat`
  (`players.c:2097`). El port de bots entra exactamente así ("It gets in where and when
  a player could (still at the seat's entrance: players.c's player_examine_nearby_vehicle),
  into the seat it chose, as the campaign's AI does (unit_enter_seat)" — `bots.c:83-85`).

### 3.2 La lógica del port de bots (`port\linux\game\bots.c`) — qué portamos

| Función | Línea | Qué hace / qué copiamos |
|---|---|---|
| `bots_unit_vehicle` | 1739 | Vehículo en que está la unidad (`object.parent_object_index`). |
| `bots_vehicle_drivable` | 1768 | Solo tipos terrestres: `_bots_vehicle_type_human_tank`(0)=Scorpion, `_human_jeep`(1)=Warthog, `_alien_scout`(4)=Ghost. **Excluye turret(6) y voladores (Banshee)**: "not a turret, nor one that flies, which the walkable surfaces' paths are not for" (`bots.c:1765`). Banshee queda fuera de la Fase 4 (pathfinding aéreo no existe). |
| `bots_vehicle_kind` | 1779 | 0 tank / 1 jeep / 2 scout (para pesos). |
| `bots_vehicle_worths` | 1803 | {reach, share, close, slack, bonus} por tipo: Scorpion {50, 1.0, 20, 20, 12}, Warthog {30, 0.6, 0, 5, 0}, Ghost {40, 0.8, 10, 10, 5} — cuánto se desvía un bot a por un vehículo según su meta. |
| `bots_turret_seat` | 1816 | Asiento de torreta: vehículo `type == turret`, o con seat gunner y **sin** seat driver (Shade, torres de mapas custom); primero gunner, si no driver. |
| `bots_seat_occupant` | 1836 | Recorre `object.first_child_object_index` → `next_object_index` y busca un unit con `unit.parent_seat_index == seat_index`. |
| `bots_vehicle_has_riders` | 1852 | ¿Alguien dentro? |
| `bots_seat_kind` | 1861 | `_bots_seat_driver` / `_bots_seat_gunner` / `_bots_seat_passenger` (enum `bots.c:424-426`). |
| `bots_vehicle_path_radius` | 1758 | Radio de pathfinding del vehículo: `definition->ai_pathfinding_radius` limitado a 2.0 (mínimo 1.0). |
| `unit_get_seat_entrance_point` (copia local) | 301 | Declarada como la de units.c; el bot se coloca ahí antes de apretar acción. |
| Emisión del bit | 8302, 8825 | `tick->flags |= FLAG(_unit_control_action_bit);` al llegar al asiento. |

Política de conducta (cabecera `bots.c:71-111`): el bot va a por un vehículo si su meta
está más lejos que un umbral y el vehículo está a su alcance según `bots_vehicle_worths`;
elige el asiento **gunner** (si no, passenger) cuando un compañero conduce; un driver
espera a un compañero que vio venir; un bot mucho más cerca de un asiento que otro bot
ya había elegido, se lo quita; un bot recién salido de base ignora vehículos 10 s;
salir cuando el vehículo está volcado, atascado, sin conductor, sin munición de torreta
o sin camino (enum de motivos `_bots_leave_*`, `bots.c:438-447`); turrets estáticas
(type 6 o gunner-sin-driver) se guardan como puestos fijos ("further than 60 from it").
Conducción: el driver circula hacia la meta (o "va por" al enemigo para que su gunner
dispare, `bots.c:91-92`) con throttle/facing sobre `s_unit_control_data` del **vehículo**
(`unit_control(vehículo, control)` — es lo que la IA de campaña hace en
`ai/action_vehicle.c`, que además llama `unit_enter_seat` al llegar).

### 3.3 Qué se añade a nuestro módulo (plano exacto)

**Fichero nuevo:** `OpenCE/bots/opence_bots_vehicles.hpp/.cpp`:

```cpp
namespace Yelo::OpenCE::Bots::Vehicles {
  struct s_bot_vehicle_plan {
    long  vehicle_index;      // NONE = a pie
    short seat_index;         // asiento elegido (driver/gunner/passenger)
    short seat_kind;          // _bots_seat_*
    real_point3d entrance;    // unit_get_seat_entrance_point equivalente
    long  surface_index;      // superficie del entrance (A*)
    boolean driving, gunning;
  };
  void  Tick();               // por tick: plan por bot (elegir/renunciar/entrar/salir)
  bool  DriveGoal(long bot_index, real_point3d *goal, long *surface_index);
}
```

1. **Detección** (todo por mirrors de `opence_bots_runtime.cpp`, sin offsets nuevos):
   iterar objetos tipo `_object_type_vehicle` (ya existe el iterator de objetos con
   máscaras en el runtime); para cada uno: `vehicle_drivable` = tipo del tag
   (el `definition_index` del mirror de objeto + `opence_bots_tags.cpp` ya traduce
   definiciones de unidades: leer `unit_definition.seats` → `seat_index`, flags
   driver/gunner por los campos que `opence_bots_tags.cpp` ya expone; si falta un campo
   de seat, añadirlo **allí**, campo a campo, y a la auditoría), ocupantes por
   `first_child_object_index`/`parent_seat_index` (campos del mirror de objeto/unidad;
   añadir los que falten como accesor nuevo).
2. **Elección**: replicar `bots_vehicle_worths` (tabla §3.2) contra la meta actual del bot
   (§1: landmark). Respetar la exclusividad de asiento: un asiento ya prometido a otro bot
   se puede arrebatar solo si se está "mucho más cerca" (port: `bots_vehicle_consider`).
3. **Entrar**: pathfinding hasta `entrance` (surface del punto); al llegar y con asiento
   libre, `control_flags |= _unit_control_action_bit` 2 ticks. El motor sienta al bot
   (`players.c:4434 → unit_enter_seat`). Trazas: `OpenCE bots: bot N enters VEH M seat S (driver|gunner|passenger)`.
4. **Conducir**: con el bot dentro (`unit.parent_object_index != NONE` y
   `parent_seat_index == seat_index` driver), `DriveGoal` da el siguiente paso de A* hacia
   la meta con radio ampliado (`ai_pathfinding_radius`, cap 2.0 como el port) y el módulo
   inyecta `unit_control` **del vehículo** (EAX = handle del vehículo) con
   `facing` hacia el siguiente punto y throttle; frenar cerca (mirar
   `bots_search_long_drive`, `bots.c:3838`). Como pasajero/gunner: no tocar
   (el motor mueve al pasivo); como gunner (torreta o asiento gun con driver):
   apuntar `facing/aiming/looking` al enemigo visible y `primary_trigger`.
5. **Salir**: vehículo volcado/atascado (velocidad ~0 durante 3 s con throttle puesto),
   sin camino, o sin conductor siendo gunner — soltar acción y morder el bit de acción
   del asiento un tick (el motor des-sienta en el examen). Enum de motivos como el port
   (`_bots_leave_*`) para la traza.
6. **Alcance Fase 4**: Warthog (driver + gunner + passenger), Scorpion (driver + gunner),
   Ghost (driver), Shades/torretas estáticas. **Banshee/tanque volador: fuera** (igual que
   el port). Setting nuevo `OpenCE.Bots.Vehicles` (0/1, default 0 = como `bots.vehicles`
   del port, `bots.c:1572`) para activarlo.

**Riesgo controlado:** los bucles de red del motor no se tocan (los vehículos no tocan
`client_machines[]`); los crash sites conocidos (§0.1) no cambian de ruta porque no se
crean jugadores nuevos aquí.

---

## §4. Movimiento humanoide (anti-robótico)

**Objetivo:** mirar y moverse como un jugador: giro de cámara limitado, strafe en
combate, paradas, y roles distintos por bot (attacker/flanker por carriles, defender,
roamer).

### 4.1 Suavizado de mira (aim smoothing) — referencia

`bots_tactics_look` (`port\linux\game\bots_roles.c:687-735`):

```c
desired_yaw   = (real)atan2(dy, dx);
desired_pitch = (real)atan2(dz, sqrt(dx*dx + dy*dy));
off = fmod(desired_yaw - *yaw, 2π);   /* normalizado a (-π, π] */
*yaw   += PIN(off, -0.105f, 0.105f);  /* 6 grados/tick como máximo */
*pitch += PIN(desired_pitch - *pitch, -0.05f, 0.05f);
```

El lugar vigilado se cambia cada 2–4 s (`look_until_tick = now + 2s + random%2s`,
línea 717) entre los "places" que el puesto de vigilancia cubre. Complemento del
cerebro vendorizado: el bot ya *sujeta el disparo* hasta que el error del arma se asienta
(`bots.c` vendorizado: "the tick it began holding a shot for its weapon's error to
settle", línea 232) — el suavizado de mira debe convivir con eso (no retorcer la mira
durante la fase de asentamiento).

### 4.2 Strafe y pausas — referencia (`port\linux\game\bots_combat.c`)

| Función | Línea | Valores por skill |
|---|---|---|
| `bots_combat_strafe_ticks` | 379 | recruit 1.0–4.0 s, easy 1.5–3.0, normal 2.0–4.0, heroic 1.0–2.0, legendary 0.2–0.8 (dirección alternada). |
| `bots_combat_strafe_strength` | 391 | recruit 0.15, resto 1.0. |
| `bots_combat_halt_ticks` | 396 | recruit/easy 0 (parar de moverse dispara mejor); normal 20% de 1–2 s; heroic 10% de 0.1–0.2 s; legendary 5% de 0.05–0.1 s. |
| `bots_combat_step_in` | 366 | Acercarse si `distance < 2.5/3.5/4.0` según skill y escudo del objetivo. |
| `bots_combat_charge` | 360 | Cargar a melee: heroic+, confianza ≥ 0.6, escudo ≤ 0.05, cuerpo < 0.5, 0.8 < dist < 6.0. |

En CE el `s_unit_control_data` lleva throttle como vector (i = adelante/atrás,
j = lateral): el strafe se escribe en **throttle.j**, y el facing se mantiene al enemigo.

### 4.3 Roles y carriles — referencia

- `bots_roles_assign` (`port\bots_roles.c:269`), una vez por segundo: por equipo cuenta
  bots y asigna `role = quake_defender ? _bots_role_defender : (game == slayer ?
  _bots_role_roamer : _bots_role_attacker)`; a cada attacker/roamer le da un **rank**
  secuencial y de ahí su **carril**: `lane = bots_routes_lane_for_rank(rank)`
  (`port\bots_routes.c:1197`). Nombres de rol en `bots_role_name` (`bots_roles.c:231`).
- Carriles: `bots_routes.c` — grafo grueso del mapa (`bots_routes_begin` :334,
  nodos :411, enlaces :508, Dijkstra con heap :655-693), 3 modos
  (`bots_routes_mode` :186): `lanes` / `mixed` / `direct`; las lanes se generan como
  rutas laterales (`bots_routes_make_lane` :908) con `lane_side` en la búsqueda
  (`bots_routes_search_start` :696). `bots_routes_lane_waypoint` (:1314) da el waypoint
  k de una lane; `bots_routes_waypoint_reached` (:1263) el radio de llegada.
- Puestos de tirador: `bots_vantage.c` — `bots_vantage_find_places` (:194) descubre
  puntos con línea de visión desde la geometría, `bots_vantage_choose` (:717) elige el
  spot para un bot contra su objetivo, `bots_vantage_release` (:770) lo suelta, y
  `bots_tactics_fight` (`bots_roles.c:737`) se planta (`throttle *= 0.3f`) y dispara
  desde el vantage hasta que el enemigo se acerque (`BOTS_VANTAGE_ENEMY_NEAR*`).

### 4.4 Qué se añade a nuestro módulo (plano exacto)

**Fichero nuevo:** `OpenCE/bots/opence_bots_movement.hpp/.cpp` (estado por bot; se aplica
en `InjectActions` de `opence_bots_module.cpp` **después** del cerebro y antes de
`unit_control`):

```cpp
namespace Yelo::OpenCE::Bots::Movement {
  struct s_bot_motion {
    short role;            // attacker/roamer/defender (bots_roles_assign)
    short lane;            // carril del rank (si hay rutas)
    real  aim_yaw, aim_pitch;         // mira suavizada (limitada por tick)
    long  strafe_until_tick; short strafe_direction; // ±1
    long  halt_until_tick;
    real  throttle_scale;    // strafe_strength
  };
  void  AssignRolesOncePerSecond();
  void  Apply(long bot_index, s_unit_control_data *control, const s_bot_state& brain);
}
```

1. **Roles**: copiar el esquema de `bots_roles_assign`: en equipos, 1 **defender**
   (quien tenga arma de zona, el "quake defender" del port), resto **attacker** con rank;
   en Slayer todos **roamer**. El rank → carril (§1 landmarks como waypoints de carril:
   flanker = carril lateral hacia la base enemiga, rusher = carril directo).
2. **Mira suavizada**: `Apply` recalcula `aim_yaw/pitch` hacia el objetivo que el cerebro
   ya eligió (la acción del cerebro trae yaw deseado) con el límite `±0.105 yaw /
   ±0.05 pitch` por tick; escribir el resultado en `facing/aiming/looking`. Mientras el
   arma dispara a pulsos (`tap_ticks`), no acelerar la mira por encima del límite.
3. **Strafe**: si el cerebro dice "en combate" y `game_time` > `strafe_until_tick`, girar
   dirección (`±1`) y programar `strafe_ticks(skill)`; escribir
   `control->throttle = { i = brain.throttle.i * escala, j = dirección * strength }`;
   aplicar `halt_ticks` con su probabilidad por skill (cero en easy/recruit).
4. **Roles ↔ vantage**: la Fase 4 v1 usa los landmarks (§1) como puestos de tirador
   (spot con línea de visión hacia la base/hill = el post de `bots_vantage_post`);
   el descubrimiento automático de spots del port (`bots_vantage_find_places`) queda como
   extensión 4.x, no bloqueante.
5. **Skill**: reutilizar `Skill` (`easy|normal|heroic|legendary`) de
   `opence_bots_settings` para escalar strafe/pausas/carga (tablas §4.2).

---

## §5. Adaptador de protocolo de red OpenCE (opcional/configurable)

**Objetivo:** detectar si un servidor remoto habla protocolo **OpenCE** (port, versión
`HALO_PORT_NETWORK_VERSION`) o **retail 1.10.0.621**, antes de intentar jugar/bots ahí.

### 5.1 Qué registra `tools/network_format.py` (leído completo)

- Documenta el wire format de `HALO_PORT_NETWORK_VERSION` en `port/linux/network_format.txt`
  a partir de las fuentes: números/tamaños/campos de mensajes (`network_messages.c/.h`),
  netcode distribuido (`network_*.c/h`, `map_share*.c/h`), structs `distributed_*` como
  hashes SHA-256 (12 hex), constantes `DISTRIBUTED_*`, opciones PC de gametype
  (`game_variant_options`) y sus offsets (`HALO_PORT_NETWORK_GAME_VARIANT_OPTIONS_OFFSET`,
  `_LOCAL_DATA_OFFSET`, `_SIZE`).
- `test_linux_port.py` **falla** si las fuentes difieren del registro; un cambio de cable
  exige subir la versión y anotarlo en `NETCODE.md`; `network_format.py --record` re-graba.
- Claves para nosotros: los mensajes 20 (`_message_server_game_update`, tick del host:
  `update_number`, `random_seed`, `game_time`), 21 (`_message_server_add_player_ingame`,
  alta de jugador/bot con el `network_player` completo), 25 (`_message_client_game_update`,
  acciones por tick). **Nota de verificación:** AGENTS.md §10/§18 citan 21 y 23 para
  `add_player_ingame`; el enum retail 0-based de `source\networking\network_messages.h:19-55`
  da `_message_server_add_player_ingame = 21` (20 = server_game_update). Confirmar en
  `haloce.exe` (dumpbin) antes de tocar bytes.

### 5.2 Dónde está la versión en el protocolo (detección)

1. **Anuncio del servidor** — `struct message_server_game_advertise`
   (`source\networking\network_server_message_handler.c:437`): tras `port` lleva
   `word version; word platform;` y `byte reserved[0x1A]`.
   - **Retail**: `advertisement.version = NETWORK_GAME_MESSAGE_VERSION` (línea 2020) —
     la constante retail del 1.10 — y `reserved` a cero.
   - **OpenCE/port**: `NETWORK_GAME_MESSAGE_VERSION = HALO_PORT_NETWORK_GAME_MESSAGE_VERSION`
     (= 2, `halo_port_limits.h:64`) y además **esconde** su versión de red en los bytes
     reservados: el cliente la lee de
     `advertisement->__unknown5A[HALO_PORT_ADVERTISED_VERSION_OFFSET]`
     (`network_client_manager.c:2846-2861`: version word, flags byte, randomizer setup,
     skulls, `base_version`). Constantes de `halo_port_limits.h`:
     `HALO_PORT_NETWORK_VERSION` = **44** (línea 84), `_OLDEST` = 43 (95), `_MCC` = 44 (96),
     y el macro de compatibilidad `HALO_PORT_NETWORK_VERSION_PLAYS(theirs, mcc)` (106).
2. **Petición de join** — `message_client_join_game_request` lleva
   `word network_version` (línea 470, "port: shared agreement before host admission");
   el servidor la valida (`network_server_message_handler.c:1987`:
   `client_message->version == NETWORK_GAME_MESSAGE_VERSION`).
3. **Rechazos**: `_rejection_code_version_too_old` / `_rejection_code_version_too_new`
   (`network_client_manager.c:2567-2572`) y el aviso al usuario
   `network_game_client_tell_version(theirs, distributed)` (`network_client_manager.h:76`).
4. **Compatibilidad de build/host**: `network_game_client_advertised_game_compatible`
   (`network_client_manager.h:70`) y los offsets `HALO_PORT_ADVERTISED_*` del `__unknown5A`
   (la zona que retail deja a cero) son el **fingerprint** fiable: `version != 0` en los
   bytes reservados ⇒ host OpenCE; `version == constante retail && reserved == 0` ⇒ retail.

### 5.3 Qué se añade (opcional, detrás de setting)

**Fichero nuevo:** `OpenCE/bots/opence_bots_netproto.hpp/.cpp` (solo lectura; nada toca
`opence_bots_net.cpp`):

- Setting `OpenCE.Bots.Net` = `auto` (default) | `retail` | `opence` (en
  `opence_bots_settings`, misma property tree jerárquica: `<OpenCE><Bots><Net>auto</Net>`).
- Sniffer de anuncios: hook de solo lectura (una variable global + retorno) sobre el
  handler del cliente que recibe `_message_server_game_advertise` (mensaje 2) en
  `haloce.exe` — **dirección por verificar** con dumpbin (el enum retail lo sitúa; el
  handler de advertise del 1.10 es el que llena la lista de juegos LAN). Al detectar:
  `OpenCE bots: host <name> speaks <retail 1.10 | OpenCE net vNN>`.
- Uso: en `auto`, los bots solo se crean/anuncian por la vía que ya funciona (retail
  listen server, Fase 3); si el host remoto es OpenCE y algún día se decide, la tabla de
  tamaños/hashes de `network_format.txt` dice qué mensajes cambian (nada de eso se
  implementa ahora).
- **Fuera de alcance explícito**: escribir en el protocolo, `HALO_PORT_*` sizes, o
  mezclar esto con `opence_bots_net.cpp`.

---

## §6. Integración, hitos, riesgos y verificación

### 6.1 Ficheros y puntos de enganche

| Fichero nuevo (todos en `OpenSauce\shared\Include\OpenCE\bots\`) | Contenido | Se engancha en |
|---|---|---|
| `opence_bots_map.hpp/.cpp` | Landmarks (§1): equipment/flags/spawns/trigger volumes → objetivos. | `opence_bots_module.cpp`: `InitializeForNewMap` / `DisposeFromOldMap` / tick (`RefreshLive`). |
| `opence_bots_items.hpp/.cpp` | Tabla de armas y bits de recogida (§2). | tick, junto a `Map::RefreshLive`; bits en `InjectActions`. |
| `opence_bots_vehicles.hpp/.cpp` | Plan de vehículos/asientos (§3). | tick; `unit_control` del vehículo en `InjectActions`. |
| `opence_bots_movement.hpp/.cpp` | Roles, mira suavizada, strafe (§4). | `InjectActions` (post-cerebro, pre-`unit_control`). |
| `opence_bots_netproto.hpp/.cpp` | Sniffer de protocolo (§5, opcional). | hook de advertise del cliente (dirección por verificar). |

Modificaciones en ficheros existentes (mínimas, mismas reglas que la Fase 2):
- `opence_bots_module.cpp`: llamadas a los nuevos `Tick()`/`Apply()` y 3–4 líneas de traza.
- `opence_bots_settings.hpp/.cpp`: settings nuevos (`Vehicles`, `Roles`, `Net`, opcional
  `Explore`), propiedad de **nuestro** props — no toca settings de OpenSauce.
- `opence_bots_runtime.cpp`: accesorios nuevos **solo** para campos que falten en los
  espejos (`parent_seat_index`, `first_child_object_index`, `seats` del tag vehículo) —
  siempre campo a campo + auditoría.
- `opence_bots_pathfinder.cpp` / `opence_bots_pathfinder_core.hpp`: nodo "landmark" con
  aristas a superficies tocadas (el grafo ya es adyacencia por bordes compartidos; los
  landmarks son nodos más).
- **No se toca**: `bots.c`/`bots_combat.c` vendorizados, `opence_bots_net.cpp`, ningún
  hook ya instalado, ninguna dirección de la tabla §0.1.

### 6.2 Hitos propuestos (orden y reversibilidad)

| Hito | Contenido | Criterio de salida |
|---|---|---|
| **4A — Capa de mapa** | `opence_bots_map.*` + nodo landmark en el pathfinder + settings `Explore`. | Build `Release|Win32` 0 errores; traza `map layer: ...` al cargar bloodgulch; bots patrullan landmarks (killfeed/trace). |
| **4B — Armas** | `opence_bots_items.*` + bits de acción/swap. | Trazas `bot N wants ...`; el bot viaja a sniper/rocket y lo recoge (checklist §2.3-5). |
| **4C — Movimiento/roles** | `opence_bots_movement.*` + settings `Roles`. | Mira suavizada observable (sin snaps de 180°), strafe visible en duelos, roles en traza `roles: ...` 1/s. |
| **4D — Vehículos** | `opence_bots_vehicles.*` + settings `Vehicles=1`. | Entra/sale de Warthog/Ghost/Scorpion, gunner dispara; ninguna línea nueva de crash en `opence_bots_trace.log`. |
| **4E — Netproto (opcional)** | `opence_bots_netproto.*` + setting `Net=auto`. | Traza `host ... speaks ...` correcta contra un host retail y contra un OpenCE. |

Cada hito se compila y despliega por separado (backup `dinput8.dll.bak_*` como siempre) y
se revierte con: quitar el `#include`/llamadas del hito (los ficheros nuevos pueden quedar
sin compilar si el props no los lista).

### 6.3 Riesgos y mitigaciones conocidas

| Riesgo | Mitigación |
|---|---|
| El examen de objetos del motor (acción) no corre para jugadores no locales → pickup/entrada de vehículo no ocurre. | Plan B documentado (§2.3-5 / §3.3-3): pisar el arma (auto-pickup, `players.c:4049`) y swap por bits; entrada de vehículo = replicar `unit_enter_seat` vía un hook propio solo si la vía natural falla (último recurso, nunca tocar engine). |
| `unit_control` sobre el vehículo en listen server: la rama interna `game_connection == 2` copia el control a `unit+0x478` (verificado, AGENTS.md §9) — igual que con bipeds. | Escribir también el `control_data` del vehículo directamente (mismo patrón que el módulo ya usa con bipeds). |
| Landmarks con `runtime_object_index` caducado tras cambio de mapa. | `DisposeFromOldMap` + re-lectura completa (patrón `bots_initialize_for_new_map` del port). |
| Los "bots fantasmas"/HUD (hitos 2I–2K) podrían reaparecer al añadir más acción. | No se toca el despacho de efectos (`0x4F238A`/`0x457660` ya con guardas); `[HUMAN]`/`[MIRROR]` de la traza siguen activos para verificar. |
| Mezclar con la Fase 3 en curso (`opence_bots_net.cpp`). | Prohibido por diseño: Fase 4 no edita ese fichero ni añade mensajes de red. |

### 6.4 Verificación (agente = build + trazas; usuario = juego)

1. `build_win32.cmd` (o MSBuild) `OpenSauce_Pc.sln Release|Win32` → 0 errores
   (log `build_4x_*.log` por hito). Con `CL=/D_CRTIMP=__declspec(dllimport)`.
2. Desplegar `bin\Release\Win32\Halo1_CE\dinput8.dll` en `C:\HALOCE` (SHA-256 + backup).
3. Checklist runtime del usuario (mismo formato que hitos 2F–2K):
   - `OpenCE bots: map layer: ...` al cargar el mapa (4A).
   - `OpenCE bots: bot N wants ...` y recogida real del arma (4B).
   - `OpenCE bots: roles ...` y duelos con strafe (4C).
   - `OpenCE bots: bot N enters VEH ... seat ...` y conducción/torreta (4D).
   - `OpenCE bots: host ... speaks ...` (4E).
4. Devolver `C:\HALOCE\opence_bots_trace.log` + líneas de consola; tabla de síntomas
   añadida a AGENTS.md como en hitos previos.

---

*Fin del plano — `BOTS_AI_UPGRADE_PLAN.md` (Fase 4). Referencias de código:
`halo-content-evolved-main\source\` (scenario/, game/players.c, game/game_engine*.c,
units/, ai/, networking/) y `halo-content-evolved-main\port\linux\game\bots*.c`
(bots.c, bots_roles.c, bots_tactics.h, bots_routes.c, bots_vantage.c, bots_nav.c,
bots_combat.c, bots_team.c), más BlamLib (`OpenSauce\shared\Include\blamlib\Halo1\...`).*
