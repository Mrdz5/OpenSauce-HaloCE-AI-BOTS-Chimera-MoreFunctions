# BOTS_NETCODE_PLAN.md — Diagnóstico de red de los bots de OpenCE y plan de la Fase 3

> Documento de investigación para el agente de la siguiente fase (2D/Net, `OpenCE_Net.props`).
> Todo lo marcado como **verificado** fue leído directamente en el árbol vendorizado
> `OpenSauce/shared/Include/OpenCE/` (fecha: dic 2026). Lo marcado **por confirmar** es
> el primer trabajo de la fase. No se ha ejecutado msbuild ni se ha modificado ningún
> `.cpp/.hpp/.c/.vcxproj` para producir este documento.

---

## 0. Resumen ejecutivo

1. En el código vendorizado, **los bots NO se sincronizan por red: es una decisión explícita**.
   Solo existen en el lobby (pregame) de una partida Slayer **local** (split-screen), y el
   comentario lo dice literalmente: *"system link and internet games: no bots there, which
   would need the clients told"* (`network_server_manager.c:1645`).
2. La identidad del bot ya viaja por los mensajes existentes: un bot es un `network_player`
   normal en `server->game.players[]` con una **máquina falsa** (`BOTS_FIRST_MACHINE + n`).
3. El netcode nativo de OpenCE es **distribuido, no lockstep**: cada máquina envía por tick
   sus `player_action` (`_message_client_game_update`) y el host las retransmite por la capa
   `update_server_*` (`network_distributed.c`). **Los bots ya tienen formato en el cable: el
   `struct player_action` es exactamente lo que el cliente de una máquina humana envía.**
   Por tanto, la Fase 3 consiste en que **el host haga de "cliente" de cada máquina de bot**:
   inyectar las acciones que `bots_update_actions` ya calcula en
   `update_server_handle_client_update(machine_de_bot, actions)`.
4. Hay **dos modelos de sesión distintos** que no confundir (ver §6): el OpenCE nativo
   (128 máquinas/128 jugadores, `BOTS_FIRST_MACHINE = 113`) y el de Halo CE 1.10 real que
   usa hoy el módulo de OpenSauce (16 máquinas, primera máquina de bot = 1).

---

## 1. Estructuras exactas (verificado)

### 1.1 `struct network_game_server` (la `s_network_game_server`)

Definida en `OpenSauce/shared/Include/OpenCE/source/networking/network_server_manager.c`
(el header `network_server_manager_internal.h` solo la declara opaca, línea 27).

Campos **verificados por uso directo** en el código:

```c
struct network_game_server {
    enum { _network_game_server_state_pregame,      // network_server_manager.c:518
           _network_game_server_state_ingame,       // (enum en :517-521)
           _network_game_server_state_postgame } state;
    boolean sent_start_game_message;                // leído en port_bots (:1637)
    struct network_game game;                       // :1640, :1670, :1722
    struct network_connection *connection;          // :2476 aprox, envío
    struct network_game_server_client_machine client_machines[MAXIMUM_NETWORK_MACHINE_COUNT];
                                                    // :2860 aprox (update_ticks la indexa por máquina 0..127)
    long next_update_number;                        // :2817 aprox ("server->next_update_number++")
    // cola de altas en partida:
    struct network_player queued_player;  boolean queued_player_valid;   // :2880-2886
    struct network_player waiting_players[MAXIMUM_NETWORK_PLAYER_COUNT]; // :701, :2882
    long waiting_player_count;
    byte player_updates[MAXIMUM_NETWORK_PLAYER_COUNT * PLAYER_UPDATE_SIZE]; // :658
};
```

> **Por confirmar:** el layout completo campo a campo del struct (leer la definición
> íntegra en `network_server_manager.c`, busca `struct network_game_server {`).

### 1.2 `struct network_game` (los ajustes de partida)

Definida en `network_game_manager.h` (campos vistos en :73 y :81). Su layout lo fija
`port/linux/include/halo_port_limits.h:33-52` ( offsets verificados):

```c
// offset 0x000: nombre/mapa/variante...  (por confirmar el principio)
// offset 0x114: struct network_machine machines[128];   (cada una 0x44)
// offset 0x114 + 128*0x44 = 0x2314: byte player_count (word)
// offset 0x2316: struct network_player players[128];    (cada uno 0x20)
// offset (players_end + 2): long random_seed
// offset (players_end + 0xA): struct game_variant_options (0x2C)
// tamaño total: HALO_PORT_NETWORK_GAME_SIZE = players_end + 0x3A + 64  (13.200 bytes a 128)
// Se envía en fragmentos de HALO_PORT_NETWORK_GAME_SETTINGS_FRAGMENT_SIZE = 0xE00 (4 piezas)
```

Campos usados por los bots: `game.variant.game_engine_index` (== `game_engine_slayer`),
`game.variant.universal_variant.teams`, `game.players[]`, `game.player_count`,
`game.maximum_players`.

### 1.3 `struct network_player` (0x20 bytes, `HALO_PORT_NETWORK_PLAYER_SIZE`)

Rellenado por `bots_network_player()` (`OpenCE/bots/bots.c:419-440`):

```c
struct network_player {           // 0x20 bytes, índices char firmados (límite 128)
    wchar_t name[12];             // NETWORK_PLAYER_NAME_LENGTH = 12
    byte machine_index;           // bots: BOTS_FIRST_MACHINE + bot_index
    byte controller_index;        // bots: 0
    byte team_index;              // 0/1 (NUMBER_OF_MULTIPLAYER_TEAMS = 2)
    byte primary_color_index;     // NONE → el host elige (get_unique_random_color)
    byte icon_index;              // bots: 0
    char player_list_index;       // bots: NONE → el host asigna slot (datum salado en clientes)
    // ... resto por confirmar
};
```

El espejo de OpenSauce `struct opence_network_player` ya asserta `sizeof == 0x20`
(`opence_bots_types.h:104`) — mismo tamaño que el del cable.

### 1.4 `struct network_game_server_client_machine` (verificada íntegra, `network_server_manager.c:668-675`)

```c
struct network_game_server_client_machine {
    struct network_connection *connection;
    unsigned long last_received_update_sequence_number;
    unsigned long last_heard_time;       // antes stall_start_time del lockstep
    short machine_index;
    word flags;                          // connected/validated/level_loaded/precached/started_late
};   // flags: enum en :522-534
```

Una **máquina de bot no tiene entrada en este array**: es el hueco que la Fase 3 debe
rellenar (o saltarse, inyectando directamente en la capa de updates, ver §4 paso 4).

### 1.5 Los mensajes del protocolo (`network_messages.h:19-55`, enum completo verificado)

Índices en el orden del enum (0-based):

```c
enum network_game_message_type {
    _message_client_broadcast_game_search = 0,
    _message_client_ping,                       // 1
    _message_server_game_advertise,             // 2
    _message_server_pong,                       // 3
    _message_server_machine_accepted,           // 4
    _message_server_machine_rejected,           // 5
    _message_server_game_settings_update,       // 6  ← identidad de bots en el lobby
    _message_server_pregame_countdown,          // 7
    _message_server_begin_game,                 // 8
    _message_server_graceful_game_exit_pregame, // 9
    _message_server_pregame_keep_alive,         // 10
    _message_server_postgame_keep_alive,        // 11
    _message_client_join_game_request,          // 12
    _message_client_add_player_request_pregame, // 13
    _message_client_remove_player_request_pregame, // 14
    _message_client_settings_request,           // 15
    _message_client_player_settings_request,    // 16
    _message_client_game_start_request,         // 17
    _message_client_graceful_game_exit_pregame, // 18
    _message_client_map_is_precached_pregame,   // 19
    _message_server_game_update,                // 20 ← tick del host (tiempo/nº de update)
    _message_server_add_player_ingame,          // 21 ← alta de jugador (bot) en partida
    _message_server_remove_player_ingame,       // 22
    _message_server_game_over,                  // 23
    _message_client_loaded,                     // 24
    _message_client_game_update,                // 25 ← ACCIONES por tick de una máquina
    _message_client_add_player_request_ingame,  // 26
    _message_client_remove_player_request_ingame, // 27
    _message_client_host_crashed_cry_for_help,  // 28
    _message_client_join_new_host,              // 29
    _message_server_switch_to_pregame,          // 30
    _message_server_graceful_game_exit_postgame,// 31
    _message_client_remove_player_request_postgame, // 32
    _message_client_switch_to_pregame,          // 33
    _message_client_graceful_game_exit_postgame,// 34
};
```

Estructuras de los cuatro mensajes críticos para bots (**verificadas íntegras**,
`network_server_manager.c:622-657`):

```c
struct message_server_remove_player_ingame {
    struct network_player player;   // identidad completa (bots montan aquí sin cambios)
    long reason;
};

struct message_client_game_update {                 // lo que CADA máquina envía por tick
    unsigned long update_number;                    // bit alto = out-of-sync del lockstep viejo
    short unknown04;
    short player_count;                             // 0..MAXIMUM_PLAYERS_PER_MACHINE (4)
    struct player_action actions[MAXIMUM_PLAYERS_PER_MACHINE];  // ← ¡EL INPUT DE LOS BOTS!
};

struct message_server_game_update {                 // el tick del host
    long update_number;
    long random_seed;                               // el puerto nativo manda 0 (ver :2836)
    long game_time;
    word unknown0C;
    word player_count;
    byte player_updates[MAXIMUM_NETWORK_PLAYER_COUNT * PLAYER_UPDATE_SIZE]; // 128*0x20
};
// PLAYER_UPDATE_SIZE = 0x20 (network_server_manager.c:499)
// MAXIMUM_PLAYERS_PER_MACHINE = MAXIMUM_LOCAL_PLAYERS = 4 (:498)
```

**Constantes de sesión** (`halo_port_limits.h`, verificadas):

```c
HALO_PORT_MAXIMUM_NETWORK_PLAYERS = 128   // :21
HALO_PORT_MAXIMUM_NETWORK_MACHINES = 128 // :22  (índices char firmados: tope 127)
HALO_PORT_NETWORK_MACHINE_SIZE  = 0x44   // :40
HALO_PORT_NETWORK_PLAYER_SIZE  = 0x20    // :41
HALO_PORT_MAXIMUM_NETWORK_MESSAGE_SIZE = 0x1000  // :123
HALO_PORT_NETWORK_PACKET_SIZE = 0x1100   // :127
HALO_PORT_NETWORK_VERSION = 44, OLDEST = 43  // :80-92
// bit 0 del anuncio = Distributed flag: "the host plays the distributed netcode
// (always, since the lockstep netcode was removed)"  (:111-113)
```

### 1.6 BOTS_FIRST_MACHINE y la API de bots (`OpenCE/bots/bots.h`, verificado)

```c
#define BOTS_MAXIMUM 15                                                     // :17
#define BOTS_FIRST_MACHINE (HALO_PORT_MAXIMUM_NETWORK_MACHINES - BOTS_MAXIMUM) // :19 → 113 con 128
enum { _bots_teams_even = 0, _bots_teams_against };                          // :25-26

long  bots_wanted_count(void);          // config bots.count, clampeado 0..15
short bots_skill(void);                 // config bots.skill → índice 0..5
short bots_teams(void);                 // "even"→_bots_teams_even, "against"→against
int   bots_machine_is_bot(long machine_index);  // >=113 && <128 (con 128 máquinas)
void  bots_network_player(long bot_index, struct network_player *player);
void  bots_update_actions(struct player_action *actions);  // acciones por tick, por índice de jugador
void  bots_initialize_for_new_map(void);   // llamado desde players.c:616
void  bots_dispose_from_old_map(void);
```

Nombres de bot (`bots.c:422-426`): Johnson, Jenkins, Mendoza, Bisenti, Stacker, Polaski,
Chips, Kojo, Rawley, Riley, Wellsley, Hall, Fitzgerald, Locklear, Mitchell.

**Discrepancia a reconciliar:** `opence_bots_module.cpp:85` usa
`k_first_bot_machine = 1 /* OpenCE: BOTS_FIRST_MACHINE with 16 machines */`. Eso es el
modelo de **CE 1.10 real (16 máquinas)** que usa hoy el módulo de OpenSauce, no el del
OpenCE nativo vendorizado (128). En Fase 3 hay que decidir cuál manda (ver §6).

---

## 2. Símbolos y ubicaciones exactas

### 2.1 Funciones con dirección Xbox original (tabla de símbolos, cabecera de `network_server_manager.c`)

| Símbolo | Dirección | Tamaño | Nota |
|---|---|---|---|
| `network_game_server_handle_client_update_packet` | **0x11C460** | 0x150 | El relevo de acciones: puerta de entrada de los bots |
| `network_game_server_add_player_to_game` | 0x11C030 | 0x140 | Valida `machine == player->machine_index` |
| `network_game_server_remove_player_from_game` | 0x11C170 | 0xE0 | |
| `network_game_server_update_ticks` | 0x11C600 | 0x1B0 | Emite `_message_server_game_update` por tick |
| `network_game_server_accept_client_machine_into_game` | 0x11BDB0 | 0x130 | Aquí se reservan/validan slots de máquina |
| `network_game_server_queue_player_for_addition` | 0x11C7B0 | 0x70 | Cola de altas en partida |
| `network_game_server_idle` | 0x11E370 | 0x180 | Llama a `port_bots` cada tick del lobby |
| `network_game_server_get_game` | 0x11CDC0 | 0x40 | Devuelve `&server->game` |
| `network_game_server_get_client_machine` / `_at_index` / `_at_address` | 0x11CB40 / 0x11CCA0 / 0x11CCF0 | | |
| `network_game_server_invalidate_network_machine` | 0x11CA60 | 0x50 | |
| `get_unique_random_name` / `_color` | 0x11BF20 / 0x11BFA0 | | |
| `network_game_server_get_state` | 0x11B870 | 0x40 | pregame/ingame/postgame |

### 2.2 Ubicación del código real en el fichero vendorizado (lo útil para editar)

| Código | Línea (`network_server_manager.c`) |
|---|---|
| Estructuras de mensajes (`message_client_game_update`, `message_server_game_update`, …) | 622-679 |
| `network_game_server_port_bots` (comentario + cuerpo) — **función port, sin símbolo Xbox** | **1619-1760** |
| Comentario de la puerta ("no bots there, which would need the clients told") | **1643-1646** |
| Gate `network_game_is_splitscreen_local() && game_engine_slayer` | 1663-1664 |
| Detección de bots por `bots_machine_is_bot` | 1673-1674 |
| `bots_network_player(bot_index, &joining)` | 1717 |
| `network_game_add_player(&server->game, &joining)` | 1722 |
| Anuncio de cambios: `network_game_server_send_game_data_pregame(server)` | 1730-1732 |
| `network_game_server_handle_client_update_packet` (cuerpo real) | **2698-2730** |
| **`update_server_handle_client_update(machine->machine_index, actions)`** — la inyección | **2719** |
| `network_game_server_update_ticks` (cuerpo) | 2758+ |
| Construcción y envío de `message_server_game_update` | 2832-2850 |

Otros ficheros:

| Código | Fichero:línea |
|---|---|
| Enum de mensajes | `network_messages.h:19-55` |
| `struct network_game` (campos) | `network_game_manager.h:73,81`; layout: `halo_port_limits.h:33-52` |
| `network_game_add_player` / `_remove_player` | `network_game_manager.c:346 / :676` |
| **Materialización de un jugador remoto en el cliente** (mapea `player_list_index` → slot de `player_data`, copia los bytes del jugador del servidor, crea el datum salado) | `network_game_manager.c:522-553` |
| `bots_initialize_for_new_map` en el ciclo del engine | `source/game/players.c:616` |
| `bots_network_player` (vendorizado) | `OpenCE/bots/bots.c:419-440` |
| Dispatch de `_message_client_game_update` → `handle_client_update_packet` | `network_server_message_handler.c:1665` |
| Envío del servidor: `network_game_server_write(get_connection(server), …)` | `network_server_message_handler.c:927` |
| Puente OpenSauce: `network_game_is_splitscreen_local` (= `GameState::IsLocal() \|\| IsServer()`) | `opence_bots_bridge.cpp:151-157` |
| Puente OpenSauce: seed de bots | `opence_bots_bridge.cpp:159-162` |
| Espejo `opence_network_player` (assert 0x20) | `opence_bots_types.h:104` |

---

## 3. Cómo funciona hoy el flujo por tick (verificado)

```
CLIENTE (máquina humana)                      HOST (servidor)
─────────────────────────                     ─────────────────────────────────────
_message_client_game_update    ───UDP───►     network_game_server_handle_client_update_packet
  { update_number, player_count,               (0x11C460, nsm.c:2698)
    player_action actions[4] }                   └─ valida nº secuencia (máscara 0x7FFFFFFF)
                                                    y player_count 0..4
                                                 └─ update_server_handle_client_update(
                                                       machine_index, actions)   ← nsm.c:2719
                                                    (capa distribuida: network_distributed.c,
                                                     retransmite las acciones "unreliably,
                                                     each tick's buttons with the next ticks'")

HOST por tick de juego (nsm.c:2758 update_ticks):
  message_server_game_update { update_number, random_seed=0, game_time,
                               player_count=0, player_updates[]={0} }
  → enviado a cada máquina unida con level_loaded (cada tick el 1er segundo,
    luego 1/seg) — "this update only keeps the clients' count of the host's
    ticks and gives them the host's time". Las ACCIONES viajan por la capa
    update_server_*, no por este mensaje (player_count=0 en el puerto nativo).
```

Cita clave (`nsm.c:2826-2831`): *"the distributed netcode relays the actions unreliably,
each tick's buttons with the next ticks', network_distributed.c"* y
*"the distributed netcode's machines are never in sync, and **the host's game is the game**"*.

Altas en partida: `_message_server_add_player_ingame` lleva el `network_player` completo;
el cliente lo materializa en `network_game_manager.c:522-553` (slot por
`player_list_index`, copia de los bytes de `player_data` del host, datum salado).
El host asigna el slot: `network_game_server_add_player_to_game` (`nsm.c:2731-2804`)
rechaza altas cuyo `player->machine_index` no coincida con la máquina que las pide —
**para bots el host las pide por ellos (o llama a `network_game_add_player` directamente,
como ya hace `port_bots` en el lobby)**.

---

## 4. Plan ordenado de la Fase 3 (`OpenCE_Net.props`)

Regla del AGENTS.md que sigue vigente: props **nuevo y aislado**, sin mezclar con 2B/2C,
reversible quitando el import del `.vcxproj`. No tocar `opence_bots_bridge.cpp` /
`opence_bots_runtime.cpp` (el módulo actual) salvo lo imprescindible y coordinado.

**Paso 0 — Decisión de ecosistema (bloqueante, ver §6):**
¿Destino = CE 1.10 real (GameSpy/RetroSpy/Sapphire/LAN propio, 16 máquinas, BlamLib)
o = OpenCE nativo vendorizado (128 máquinas, versión 44)? Todo lo demás depende de esto.

**Paso 1 — Investigación pendiente (solo lectura):**
1. Cuerpo de `update_server_handle_client_update` / `update_server_next_update`
   (capa `network_distributed.c` del árbol vendorizado): cómo almacena y retransmite
   las acciones por `machine_index`. Es la función que los bots llamarán.
2. Campos restantes de `struct network_player` y de `struct network_machine` (0x44).
3. `network_client_manager.c`: cómo un cliente aplica las acciones recibidas de máquinas
   remotas (para confirmar que la de un bot se aplica igual sin código nuevo).
4. Confirmar el valor correcto de `BOTS_FIRST_MACHINE` para el destino elegido.

**Paso 2 — `OpenSauce/shared/config/msbuild/OpenCE_Net.props`:** props nuevo con los
`.c` de red vendorizados que se compilen (empezar por el mínimo: `network_distributed.c`
o equivalente + lo que `update_server_*` exija). Nada de `source/networking/*` completo.

**Paso 3 — Levantar la puerta de identidad (host):**
- `network_game_server_port_bots` (`nsm.c:1633`): sustituir el gate
  `network_game_is_splitscreen_local() && game_engine_slayer` por
  "(local **o host**) && slayer", manteniendo `state == pregame` y el resto intacto.
- Los bots ya se anuncian con `send_game_data_pregame` (`_message_server_game_settings_update`)
  y en partida viajan dentro de `_message_server_add_player_ingame` sin cambios de protocolo.
- Validar en `accept_client_machine_into_game` (0x11BDB0) que ninguna máquina real recibe
  los slots `BOTS_FIRST_MACHINE..127`, y contar los bots en `maximum_players`.

**Paso 4 — Inyección de acciones (el corazón):**
En el tick del host, tras `bots_update_actions(actions)`:
```
for cada bot b con jugador vivo:
    update_server_handle_client_update(BOTS_FIRST_MACHINE + b, &actions_del_bot)
```
La capa distribuida los retransmite como las de cualquier máquina; los clientes ya
saben simular input de máquinas remotas. **No hay que serializar nada nuevo**: el
`struct player_action` ya es el formato del cable. La IA corre SOLO en el host
(el `random_seed` del `_message_server_game_update` va a 0 en el nativo; la seed de
los bots ya viaja en `network_game` en su campo propio, `halo_port_limits.h:48`).

**Paso 5 — Ciclo de vida en partida:**
- Altas: si el juego empieza con bots, ya están en `game.players[]` y el cliente los
  recibe con el flujo normal. Altas tardías de bot: `_message_server_add_player_ingame`
  con `player_list_index` asignado por `network_game_add_player`.
- Bajas/mapa nuevo: `bots_dispose_from_old_map` ya se engancha al ciclo (`players.c:616`
  para el alta; comprobar la baja en `players_update_*`).
- Teleporters/respawn del bot: ya invalidan el path (`bots.c:2889-2897`); nada que hacer.

**Paso 6 — Lado OpenSauce (solo si el destino es CE 1.10 real, §6 opción A):**
- El módulo actual expone las acciones (`GetPlayerAction`, `opence_bots_module.hpp:51`);
  la Fase 3 las metería por el camino de entrada del netcode de haloce.exe
  (jugador de red con `machine_index` de bot), **no** por los controles locales.
- Reconciliar `k_first_bot_machine` del módulo con el `BOTS_FIRST_MACHINE` del destino.

**Paso 7 — Pruebas (el usuario prueba; el agente no ejecuta el juego):**
- 1 host + 1 cliente LAN, Slayer `bots.count=4`: el cliente debe ver 4 jugadores
  "Johnson/…", moverse, disparar y puntuar.
- Verificar marcador/equipos (`_message_server_game_update` + `game.players[]`).
- Verificar desync en cambio de mapa y altas tardías.

---

## 5. Riesgos de desincronización (por qué no se desincronizarán, y dónde vigilar)

| Riesgo | Estado |
|---|---|
| IA no determinista entre máquinas | **No aplica**: la IA corre solo en el host; los clientes solo reciben `player_action` (mismo modelo que un jugador humano remoto). |
| RNG | La seed de los bots ya viaja en `network_game.random_seed` (`halo_port_limits.h:48`); si algún día la IA corre en clientes, ese campo ya está en el cable. |
| Acciones perdidas (UDP) | La capa distribuida ya retransmite "each tick's buttons with the next ticks'"; mismo tratamiento que un humano. |
| Slots de máquina | Los índices son `char` firmados (tope 127); `BOTS_FIRST_MACHINE=113..127` cabe. En el modelo de 16 máquinas (CE 1.10 real) los bots de hoy usan 1..4 — decidir y documentar. |
| Conteo de jugadores | `port_bots` ya respeta `game.maximum_players`; comprobar que el host no acepta humanos de más con bots dentro. |
| Lockstep out-of-sync | Eliminado en OpenCE (bit alto del `update_number` ya no se usa, `nsm.c:2705-2710`). |

---

## 6. Los dos ecosistemas — la decisión del Paso 0

| | **Opción A: CE 1.10 real** (lo que compila OpenSauce hoy) | **Opción B: OpenCE nativo vendorizado** |
|---|---|---|
| Máquinas/jugadores | 16 / 16 (BlamLib, offsets de haloce.exe) | 128 / 128 (`halo_port_limits.h`) |
| `BOTS_FIRST_MACHINE` | 1 (hoy, `opence_bots_module.cpp:85`) | 113 (`bots.h:19` con 128) |
| Netcode | El real de Halo PC (GameSpy/RetroSpy/Sapphire o LAN propio) | El distribuido de OpenCE v44, ya leído aquí |
| Trabajo | Inyectar bots en el netcode de haloce.exe vía BlamLib (más caro, offsets propios) | Usar el flujo de §3-§4 casi tal cual (más barato, pero exige compilar el netcode vendorizado) |
| Coherencia con lo ya hecho | El módulo 2E ya crea jugadores sintéticos con `opence_network_player` 0x20 | El código vendorizado está todo leído y citado en este documento |

Recomendación técnica: si el destino incluye servidores GameSpy/RetroSpy/Sapphire la
opción A es obligatoria; si el destino es "LAN propia con el netcode de OpenCE", la
opción B reutiliza todo lo documentado aquí sin tocar offsets de haloce.exe.

---

## 7. Índice de ficheros citados

```
OpenSauce/shared/Include/OpenCE/source/networking/network_server_manager.c   ← structs de mensajes, port_bots, handle_client_update_packet, update_ticks
OpenSauce/shared/Include/OpenCE/source/networking/network_server_manager_internal.h  ← API opaca del servidor
OpenSauce/shared/Include/OpenCE/source/networking/network_server_message_handler.c   ← dispatch de mensajes (:1665), envío (:927)
OpenSauce/shared/Include/OpenCE/source/networking/network_messages.h         ← enum completo de mensajes (:19-55)
OpenSauce/shared/Include/OpenCE/source/networking/network_game_manager.h/.c  ← network_game, add/remove player, materialización en cliente (:522-553)
OpenSauce/shared/Include/OpenCE/port/linux/include/halo_port_limits.h        ← límites, offsets de network_game, versión 44, distributed flag
OpenSauce/shared/Include/OpenCE/bots/bots.h / bots.c                         ← BOTS_*, bots_network_player, bots_update_actions
OpenSauce/shared/Include/OpenCE/source/game/players.c                        ← bots_initialize_for_new_map (:616)
OpenSauce/shared/Include/OpenCE/bots/opence_bots_bridge.cpp                  ← gates y seed ya expuestos (solo lectura: lo edita otra sesión)
OpenSauce/shared/Include/OpenCE/bots/opence_bots_module.cpp                  ← k_first_bot_machine=1 (16 máquinas) — reconciliar en Fase 3
```

*Fin del documento — generado sin modificar código ni compilar.*
