# WEAPONS_AND_BIPEDS_OPENSAUCE_SPEC.md — Mapeo OpenCE → OpenSauce (structs, offsets y fórmulas para `dinput8.dll`)

> **Complemento de** `WEAPONS_AND_BIPEDS_SPEC.md` (auditoría OpenCE). Este documento cruza las **3 fuentes**
> y entrega los offsets **reales del `haloce.exe` 1.10 retail** que consume nuestro módulo de bots:
>
> 1. **Comportamiento/IA:** `C:\Users\CrMar\Desktop\Opence-nuevo\OpenCE` (`source/items/weapons.c`,
>    `source/units/bipeds.c`, `bots.c`, `bots_combat.c`) — el *porqué* de cada fórmula.
> 2. **Structs/tags reales de OpenSauce:** `OpenSauce\shared\Include\blamlib\Halo1\**` (`weapon_definitions.hpp`,
>    `weapon_structures.hpp`, `unit_definitions.hpp`, `unit_structures.hpp`, `biped_definitions.hpp`,
>    `biped_structures.hpp`, `object_structures.hpp`, `item_definitions.hpp`) — todos con
>    `BOOST_STATIC_ASSERT(sizeof(...) == …)` que **compilan**: son verdad verificada.
> 3. **Memoria retail verificada:** `Halo_CE-master\offsets.lua` (Wizard, editado por aLTis — el script SAPP
>    de referencia del ecosistema "Altis"), cuyos `object + 0x…` coinciden 1:1 con los asserts de OpenSauce.
>
> Regla: **offsets de datum = absolutos al puntero del objeto** (lo que `getobject()` devuelve en SAPP y lo
> que `ObjectHeader()` nos da en el puente). Offsets de tag = absolutos al root del tag en memoria
> (`tag_get`/tag data @ 0x40440000-equivalente). Todo ILP32, pack(4), `tag_reference` de **16 bytes**
> (`.index` en +0x0C, igual que `tag_index` en BlamLib — verificado en el hito 2B).

---

## 1. Tamaños de datum retail (`object_structures.hpp:28-46`, asserts)

| Tipo | Tamaño del datum | Parte añadida |
|---|---|---|
| `s_object_data` | **0x1F4** | — |
| item (`weap`/`eqip`/`garb`) | 0x1F4 + 0x38 = **0x22C** | `s_item_data` 0x38 |
| weapon | 0x22C + 0x114 = **0x340** | `s_weapon_data` 0x114 |
| equipment | 0x22C + 0x68 = 0x294 | `s_equipment_data` |
| unit (`unit`/`bipd`/`vehi`) | 0x1F4 + 0x2D8 = **0x4CC** | `s_unit_data` 0x2D8 |
| biped | 0x4CC + 0x84 = **0x550** | `s_biped_data` 0x84 |
| vehicle | 0x4CC + 0xF4 = **0x5C0** | `s_vehicle_data` |
| projectile | 0x1F4 + 0xBC = **0x2B0** | `s_projectile_data` |

> Coincide con los "node information" de `offsets.lua:26-34` (Biped 0x550, Vehicle 0x5C0, Weapon 0x340…)
> y con el AGENTS.md §2B ("datum de objeto 0x1F4 de CE 1.10" vs 0x1A4 del port OpenCE). El **biped retail es
> 0x550**; el port lo recorta a 0x4EC sustituyendo los bloques de red HaloPC (baseline/delta @ 0x526-0x550)
> por sus campos de riding.

## 2. Tag `weap` en OpenSauce (`weapon_definitions.hpp`) — `s_weapon_definition` = **0x508**

Jerarquía idéntica a OpenCE: `s_object_definition` (0x17C) + `s_item_definition` (0x18C) + `_weapon_definition` (0x200).

**Campos pedidos (offsets absolutos al root del tag):**

| Concepto | Campo OpenSauce | Offset | Tipo |
|---|---|---|---|
| flags del arma (incl. `attacks_automatically_on_bump` = "can't fire while jumping" vive en `actv`, no aquí) | `weapon.flags` | **0x308** | long_flags, 17 bits (`weapon_definitions.hpp:154-172`) |
| **overheats** | `weapon.heat_recovery_threshold` | **0x34C** | real_fraction 0..1 |
| **overheated_threshold** | `weapon.overheated_threshold` | **0x350** | real_fraction |
| detonación por calor | `weapon.heat_detonation_threshold` / `heat_detonation_fraction` | 0x354 / 0x358 | real |
| enfriamiento | `weapon.heat_loss_per_second` | **0x35C** | real_fraction/s |
| bloque `magazines` | `weapon.magazines` | **0x4F0** | tag_block (máx 2, elem **0x70**) |
| bloque `triggers` | `weapon.triggers` | **0x4FC** | tag_block (máx 2, elem **0x114**) |
| tipo | `weapon.weapon_type` | **0x4E2** | short (assert `first_person_weapons.c` de OpenCE) |
| predicted resources | `weapon.predicted_resources` | **0x4E4** | tag_block |
| autoaim | `weapon.aim_assist` | **0x3E4** | struct 0x18 |

**`aim_assist_parameters` (0x3E4, 0x18):** `autoaim_angle` **0x3E4** (angle), **`autoaim_range`** **0x3E8**
(real), `magnetism_angle` 0x3EC, `magnetism_range` 0x3F0, **`deviation_angle`** **0x3F4**, pad 0x3F8.
(Nombres OpenSauce: `autoaim_range`/`magnetism_range`; en OpenCE `autoaim_distance`/`magnetism_distance`.)

**`weapon_trigger_definition` (0x114) — nombres OpenSauce y offsets (elemento):**

| Off. elem. | Campo OpenSauce | OpenCE | Uso |
|---|---|---|---|
| 0x00 | `flags` (`tracks_fired_projectile` bit 0 = "tracks") | igual | bit 9 `analog_rate_of_fire` |
| **0x04** | **`rounds_per_second.lower/upper`** (`real_bounds`) | `initial_rate_of_fire`/`final_rate_of_fire` @ 0x04/0x08 | disparos/s min→max |
| 0x0C / 0x10 | `firing_acceleration_time` / `firing_deceleration_time` | idem | s de rampa |
| 0x20 | `magazine` (short) | idem | índice en `magazines` |
| 0x22 / 0x24 | `rounds_per_shot` / `minimum_rounds_loaded` | idem | munición por disparo |
| 0x26 | `rounds_between_tracers` | idem | trazadoras |
| **0x30** | **`error.lower/upper`** (`real_bounds`) | `initial_error`/`final_error` | dispersión (grados) |
| 0x38 / 0x3C | `error_acceleration_time` / `error_deceleration_time` | idem | s |
| **0x48** | **`charging_time`** | idem | >0 ⇒ arma de carga (Plasma Pistol, Fuel Rod) |
| **0x4C** | **`charged_time`** | idem | ventana de sobrecarga |
| 0x58 | `spew_time` | idem | descarga |
| **0x94** | **`projectile`** (tag_reference) | idem | `.index` en **0xA0** → datum del tag `proj` |
| **0xB8** | **`heat_generated_per_round`** | idem | 0..1 por disparo |
| **0xBC** | **`age_generated_per_round`** | idem | 0..1 por disparo |
| 0xC0 | **`age_generated_while_charged`** (OpenSauce) | `heat_unused[1]` en OpenCE | edad extra durante carga |
| 0xC4 | `overload_time` | `overloading_time` | s |
| 0xF0-0x104 | `postprocessed.*` (6 reales **runtime en ticks**) | `runtime_*` | `charging_time*30`, etc. |
| 0x108 | `firing_effects` | idem | tag_block, elem **0x84** |

> `burst_rounds`/`burst_delay` **no existen en `weap`**: las ráfagas del IA viven en el
> `actor_firing_parameters` (`actv` referenciado en tag+0x3BC) y en `bots_combat.c` se sintetizan
> (ver §6.1).

**`weapon_magazine_definition` (0x70):** `flags` 0x00 (`wastes_rounds_when_reloaded` bit 0,
`every_round_must_be_chambered` bit 1), `rounds_recharged` 0x04, `rounds_total_initial` 0x06,
`rounds_total_maximum` 0x08, **`rounds_loaded_maximum` 0x0A**, `reload_time` 0x14, `rounds_reloaded` 0x18,
`chamber_time` 0x1C, `reloading_effect` 0x38, `chambering_effect` 0x48, `magazines` (ammunition_objects,
elem 0x1C) 0x64.

## 3. Tag `proj` — velocidades y rango de daño (para balística)

Parte `projectile` (base **0x17C**, `_projectile_definition` 0xD0; assert OpenSauce `s_projectile_definition`):

| Offset (tag) | Campo | Uso en el puente |
|---|---|---|
| 0x1A0 | `arming_time` (s) | distancia mínima de daño = `arming_time * initial_velocity` |
| 0x1C4 | `maximum_range` (wu) | tope de alcance |
| **0x1C8** | **`air_gravity_scale`** | gravedad efectiva = `scale * gravedad_global` |
| **0x1CC** | **`air_damage_range_lower_bound`** | daño pleno hasta aquí |
| **0x1D0** | **`air_damage_range_upper_bound`** | daño 0 aquí (falloff lineal) |
| **0x1E0** | **`initial_velocity`** (wu/s) | **`t_impact = dist / initial_velocity`** |
| **0x1E4** | **`final_velocity`** (wu/s) | easing del vuelo |

Gravedad del motor en runtime: **`gravity_global = read_float(0x637BE4)`** (`offsets.lua:59`, Halo CE ≈
110 wu/s² escalada por tickrate: `g_tick = g/900`). No hay tablas hardcodeadas: la velocidad se lee
siempre del `proj` referenciado por `trigger.projectile.index`.

## 4. Tags `bipd` / `unit` (`unit_definitions.hpp` + `biped_definitions.hpp`)

`_unit_definition` = **0x174** (assert) → tag `unit` = 0x2F0; `s_biped_definition` = **0x4F4** (assert).
`unit_seat` = 284 = 0x11C (assert) — idéntico a OpenCE.

| Offset (tag bipd) | Campo OpenSauce | OpenCE | Notas |
|---|---|---|---|
| 0x17C | `unit.flags` (25 bits) | idem | `inconsequential` bit 19, `ignored_by_autoaiming` bit 21 |
| **0x180** | **`unit.default_team`** | idem | el "team/allegiance" del tag (enum `game_team`) |
| 0x1A8 | `unit.camera` (`unit_camera` 0x58) | idem | marker + pitch autolevel/min/max + tracks |
| 0x200 | `unit.acceleration_scale` (vector) | idem | aceleración de la unidad |
| **0x264** | **`unit.aiming_velocity_maximum`** (+ `aiming_acceleration_maximum` 0x268) | idem | "turning velocity" de puntería (rad/s) |
| **0x270** | **`unit.looking_velocity_maximum`** (+ 0x274) | idem | giro libre de la vista |
| 0x2C0 | `unit.grenade_velocity` | idem | wu/s |
| 0x2D8 | `unit.initial_weapons` (elem 0x24) | idem | armas iniciales |
| 0x2E4 | `unit.seats` (elem **0x11C**) | idem | asientos |
| 0x2F0 | `biped.moving_turning_speed` (angle) | idem | giro en movimiento |
| 0x2F4 | `biped.flags` (13 bits) | idem | `passes_through_other_bipeds` bit 5, `immune_to_falling_damage` bit 7 |
| **0x358** | **`biped.maximum_slope_angle`** | idem | grados; junto a `downhill/uphill_falloff/cutoff/velocity_scale` (0x35C-0x374) |
| **0x3B4** | **`biped.jump_velocity`** | idem | wu/s |
| **0x400** | **`biped.standing_camera_height`** | idem | altura de ojos de pie (wu) |
| **0x404** | **`biped.crouching_camera_height`** | idem | altura de ojos agachado (wu) |
| 0x408 | `biped.crouch_transition_time` | idem | s |
| 0x424/0x428/0x42C | `standing/crouching_collision_height`, `collision_radius` | idem | píldora de física |
| **0x458** | **`biped.autoaim_width`** | idem | radio de la píldora de autoaim |
| 0x4E4/0x4E6 | `runtime_pelvis/head_node_index` | idem | nodos para orígenes exactos |

> `acceleration_time`/`deceleration_time` del enunciado: en el motor viven como
> `aiming/looking_*_acceleration_maximum` (0x268/0x274) y, para vehículos, `maximum_forward_speed`
> (vehi tag **0x2F8**) + `speed_acceleration` (**0x300**) — asserts de `actor_moving.c` en OpenCE.

## 5. Datums de runtime retail (`*_structures.hpp`, asserts; = `offsets.lua`)

### 5.1 `s_object_data` (base del objeto, 0x1F4)

| Offset | Campo | Notas (offsets.lua) |
|---|---|---|
| 0x00 | `definition_index` (datum del tag) | |
| 0x10 | `flags` (long) | bit 4 `_object_hidden`/invisible |
| **0x5C** | **`position`** (real_point3d) | pies/base (`obj_x/y/z_coord` 0x5C/0x60/0x64) |
| 0x68 | `transitional_velocity` | wu/tick |
| **0x74** | **`forward`** | vector de orientación (x adelante) |
| **0x80** | **`up`** | |
| 0x8C | `angular_velocity` | |
| 0x98 | `location` (cluster/leaf) | |
| 0xA0 | `center` (real_point3d) | centro real para puntería (`obj_center_*`) |
| 0xAC / 0xB0 | `radius` / `scale` | |
| **0xB4** | **`type`** | 0 biped, 1 vehicle, 2 weapon, … |
| **0xB8** | **`owner_team`** (game_team) | |
| 0xC0 | `player_index` | |
| 0xC4 | `owner_object_index` | |
| 0xD8 | `damage` (s_object_datum_damage_data) | flags @ **0x106**: bit 2 health empty, bit 3 shield empty, **bit 11 `cannot_take_damage`** |
| 0xE0 / 0xE4 | `body_vitality` / `shield_vitality` | 0..1 |
| 0x11C | `parent_object_index` | vehículo montado |
| 0x124-0x140 | `incoming/outgoing_function_values` | |

### 5.2 `s_unit_data` (base **0x1F4**; tamaño 0x2D8)

| Offset | Campo | Notas |
|---|---|---|
| 0x1F4 | `actor_index` | |
| **0x204** | `flags` (long) | bit 4 `active_camouflaged`/invisible, **bit 6 `controllable`**, bit 23 `impervious`, **bit 24 `suspended`** |
| **0x208** | `control_flags` (long) | bit 1 jump, bit 6 action, bit 11 primary trigger, bit 12 secondary, bit 13 grenade (mismos bits que OpenCE) |
| 0x218 | `controlling_player_index` | |
| **0x224** | **`desired_facing_vector`** | |
| **0x230** | **`desired_aiming_vector`** | lo que el control pide apuntar |
| **0x23C** | **`aiming_vector`** | el que dispara (suavizado) |
| 0x248 | `aiming_velocity` | |
| **0x254** | **`looking_angles`** (real_euler_angles3d yaw/pitch/roll) | el ángulo crudo |
| **0x260** | **`looking_vector`** | |
| 0x26C | `looking_velocity` | |
| **0x278** | **`throttle`** (real_vector3d) | |
| **0x284** | **`primary_trigger`** (real 0..1) | |
| 0x288 | `aiming_speed` (byte) | |
| 0x298 | `animation` (0x48; `state` @ **0x2A3**, `base_seat` 0x2A7, `aiming/looking_bounds` 0x2B8/0x2C8) | |
| **0x2F0** | `vehicle_seat_index` | 0xFFFF fuera de vehículo |
| **0x2F2** | **`current_weapon_index`** / `next_weapon_index` 0x2F4 | slot 0..3 |
| **0x2F8** | **`weapon_object_indices[4]`** | 0x2F8/0x2FC/0x300/0x304 (handles de `weap`) |
| 0x308 | `weapon_ready_times[4]` | |
| **0x31C** | `current_grenade_index` / `next_grenade_index` 0x31D | |
| **0x31E** | **`grenade_counts[2]`** | frag/plasma |
| 0x320 | `zoom_level` / `desired_zoom_level` 0x321 | |
| **0x37C** | **`camo_power`** | |
| **0x478** | **`control_data`** (`s_unit_control_data`, **0x40**) | lo que escribe `unit_control` (0x566EB0) |
| 0x4BC | `last_completed_client_update_id` | |

### 5.3 `s_weapon_data` (base **0x22C**; tamaño 0x114) — **el `heat` está aquí**

| Offset | Campo | Notas |
|---|---|---|
| **0x22C** | `flags` (long) | **bit 0 `_weapon_overheated_bit`**, bit 1 overheat-exit, bit 3 must_be_readied |
| 0x230 | `owner_unit_flags` (word) | bit 1 primary trigger hold, bit 6 zoomed |
| 0x234 | `primary_trigger` (real) | |
| 0x238 | `weapon_state` (byte: 0 idle … 7/8 charged … 9 ready) | |
| **0x23C** | **`heat`** (real 0..1) | **lectura directa del calor** (offsets.lua:2128) |
| **0x240** | **`age`** (real 0..1) | desgaste (offsets.lua:2129) |
| 0x244 / 0x248 | `illumination_fraction` / `integrated_light_power` | |
| 0x250 | `tracked_object_index` | objetivo del tracking |
| 0x25C | `alt_shots_loaded` | |
| **0x260** | **`triggers[2]`** (stride **0x28**) | trigger 0 @ 0x260, trigger 1 @ 0x288 |
| **0x2B0** | **`magazines[2]`** (stride **0x10**) | mag 0 @ 0x2B0, mag 1 @ 0x2C0 |
| 0x2D0 | `last_trigger_fire_time` | ticks |
| 0x2D4 | `start_reload_update` (starting ammo 4×int16) | |

**`s_trigger_state` (0x28, elem):** `idle_ticks` +0x00, `state` +0x01 (`weapon_trigger_state`), `time`
+0x02, flags +0x04 (bit 0 `currently_not_firing`), `rounds_since_last_tracer` +0x0E,
**`rate_of_fire` +0x10** (fracción 0..1 → interpola `rounds_per_second`), `ejection_port_recovery_time`
+0x14, `illumination_recovery_time` +0x18, **`error` +0x1C** (el error efectivo del próximo disparo),
`charging_effect_index` +0x20.
(Weapon+0x270 = trigger0.rate_of_fire ✓ offsets.lua:2146-2156.)

**`s_magazine_state` (0x10, elem):** `state` +0x00 (0 idle, 1 chambering start, 2 finish, 3 chambering),
`reload_time_remaining` +0x02, `reload_time` +0x04, **`rounds_unloaded` +0x06** (reserva),
**`rounds_loaded` +0x08** (cargador), `rounds_left_to_recharge` +0x0A.
(Weapon+0x2B6 = mag0.rounds_unloaded, +0x2B8 = mag0.rounds_loaded ✓ offsets.lua:2175-2176.)

### 5.4 `s_biped_data` (base **0x4CC**; tamaño 0x84) — el `crouch` está en +0x50C

Mapeo 1:1 con el `_biped_datum` de OpenCE (`bipeds.h`): `flags` **0x4CC**, `landing_recovery_counter/time`
0x4D0/0x4D1, `movement_state` 0x4D2, `elevator_*` 0x4D3-0x4D8, `support_surface_index` **0x4D8**,
`pathfinding_surface_index` 0x4DC, `pathfinding_point` 0x4E0, `impact_target_object_index` 0x4F4,
`bump_source_unit_index` 0x4FC, `bump_ticks` 0x500, `airborne_ticks` 0x501, `slipping_ticks` 0x502,
`stop_ticks` 0x503, `jump_recovery_timer` 0x504, `player_melee_ticks` 0x505, `melee_attack_tick` 0x506,
`landing` 0x508, **`crouch` real 0..1 @ 0x50C**, **`bank` @ 0x510**, **`ground_plane` (real_plane3d) @ 0x514**
(los UNKNOWN reales/plane de `biped_structures.hpp:60-64` resueltos con el orden exacto de OpenCE).
Diferencia port: 0x526-0x550 en retail son los bloques de red HaloPC (`baseline/delta`), que OpenCE
sustituye por sus campos de riding; el resto es idéntico byte a byte.

### 5.5 Ojos y vector de mirada en retail

```
ojo  = object->position;                       // +0x5C (base de los pies)
ojo.z += (1.0f - crouch) * biped_tag.standing_camera_height    // tag +0x400
       +      crouch     * biped_tag.crouching_camera_height   // tag +0x404
// crouch = biped_datum + 0x50C (real 0..1); a pelo: object + 0x50C

look = unit->aiming_vector;                    // object + 0x23C  (el que dispara el arma)
// o looking_vector (+0x260) / looking_angles (+0x254, yaw/pitch/roll)
// camo/invisibilidad: unit flags bit 4 (+0x204) y object flags bit 4 (+0x10)
```
Raycast: `blam::collision_test_vector(0xC2AD, &from, &delta, ...)` — ya usado por
`opence_bots_segment_clear` (AGENTS.md §81); `from` = ojo del bot, `delta = to - from`.

## 6. Fórmulas exactas (C++, leyendo memoria retail — sin tablas hardcodeadas)

Constantes: `k_ticks_per_second = 30` (verificable en runtime: `read_float(0x612190)`).

### 6.1 Control de ráfaga y calor (corte en 0.82, reanudación en `heat_recovery_threshold`)

```cpp
// lecturas (todas directas de memoria):
//   weap = weapon_object_indices[unit.current_weapon_index] -> s_weapon_data
const float heat     = *(float*)(weap + 0x23C);
const float age      = *(float*)(weap + 0x240);
const bool  overheated = (*(uint32*)(weap + 0x22C) & 1) != 0;

// tag del arma equipada (definition_index @ object+0x00):
auto* wdef = (s_weapon_definition*)tag_data(weap_tag_index);            // 0x508
auto* trg  = (weapon_trigger_definition*)(wdef + 0x4FC)->address + 0;   // trigger 0

// ticks entre disparos (weapons.c:1966-1982 del port):
float fraction  = trg->flags.analog_rate_of_fire
                ? *(float*)(weap + 0x260 + 0x10)                        // trigger.rate_of_fire
                : *(float*)(weap + 0x260 + 0x10);
float rps       = (trg->rounds_per_second.upper - trg->rounds_per_second.lower) * fraction
                + trg->rounds_per_second.lower;
int   interval  = max(1, (int)roundf(30.0f / rps));
if (wdef->weapon.age_rate_of_fire_penalty > 0.0f)                       // tag +0x444
    interval = (int)ceilf(interval * (1.0f + age * wdef->weapon.age_rate_of_fire_penalty));
```

**Clasificación por arma (regla del cerebro del bot):**

| Clase | Test (todo del tag/datum) | Comportamiento |
|---|---|---|
| **Carga** (Plasma Pistol, Fuel Rod) | `trg->charging_time > 0` (tag +0x48) | Mantener gatillo `charging_time*30 + charged_time*15` ticks y soltar dentro de la ventana cargada; nunca superar `(charging_time + charged_time + overload_time)*30` |
| **Precisión/semi** (Sniper, Pistol) | `heat_generated_per_round == 0` (tag +0xB8) y `interval >= 12` | Disparo aislado por `interval` + pausa de dispersión `error_deceleration_time*30` (tag +0x3C) |
| **Automática** (AR, Plasma Rifle, Needler) | resto | Ráfagas por presupuesto de calor (abajo) |

```cpp
// ráfaga con presupuesto de calor (corte preventivo al 0.82*overheated):
const float hpr   = trg->heat_generated_per_round;                      // 0 si no calienta
const float cut   = 0.82f * wdef->weapon.overheated_threshold;          // tag +0x350
int   shots_left  = (hpr > 0.0f) ? (int)floorf((cut - heat) / hpr) : k_burst_rounds_default;
int   hold_ticks  = min(shots_left * interval, (int)(trg->error_acceleration_time * 30.0f) | interval);
int   pause_ticks = (hpr > 0.0f)
    ? (int)ceilf((heat - wdef->weapon.heat_recovery_threshold) * 30.0f
                 / max(wdef->weapon.heat_loss_per_second * (1.0f - age * wdef->weapon.age_heat_recovery_penalty), 1e-4f))
    : (int)ceilf(trg->error_deceleration_time * 30.0f);                 // reset de dispersión
// máquina de estados del bot: disparar `hold_ticks` (escribir primary_trigger=1 y
// control_flags bit 11), soltar `pause_ticks`; reanudar cuando (!overheated && shots_left >= 1).
```
Justificación del motor: `heat += heat_generated_per_round` por disparo (`weapons.c:2881` del port),
sobre-caliente al cruzar `overheated_threshold` (`weapons.c:3175`, bit 0 de `flags` @ 0x22C), el arma
**no vuelve a disparar** hasta `heat < heat_recovery_threshold` (`weapons.c:3213`), y el enfriamiento por
tick es `heat_loss_per_second/30 * (1 - age*age_heat_recovery_penalty)` (`weapons.c:3192-3196`).
El corte en **0.82 × overheated_threshold** deja 2-3 disparos de margen y evita el periodo de bloqueo total.

### 6.2 Predicción de impacto (target leading)

```cpp
auto* proj = (s_projectile_definition*)tag_data(trg->projectile.index);   // trigger +0xA0
const float v0    = proj->projectile.initial_velocity;                    // tag +0x1E0, wu/s
const real_point3d* tpos = &target_unit->object.position;                 // +0x5C
const real_vector3d* tvel = &target_unit->object.transitional_velocity;   // +0x68

float dist = distance3d(eye, *tpos);
float t    = dist / max(v0, 0.01f);                                       // primera pasada
real_point3d aim = { tpos->x + tvel->i*t, tpos->y + tvel->j*t, tpos->z + tvel->k*t };
// refinamiento (opcional):
t = distance3d(eye, aim) / max(v0, 0.01f);  aim = tpos + tvel*t;
// gravedad (granadas / proj con air_gravity_scale > 0, tag +0x1C8):
const float g = proj->projectile.air_gravity_scale * *(float*)0x637BE4;   // wu/s², ≈110
// ángulo balístico cerrado (d = dist horizontal, dz = dy):
// tan(pitch) = (v² - sqrt(v⁴ - g*(g*d² + 2*dz*v²))) / (g*d)   [raíz menor]
// discretizado a 30 Hz: v_tick = v/30, g_tick = g/900
```

### 6.3 Bandas de rango efectivo (corto/óptimo/largo)

```cpp
const float v0        = proj->projectile.initial_velocity;               // tag +0x1E0
const float arming    = proj->projectile.arming_time * v0;               // +0x1A0 * v0: daño nulo antes
const float full_dmg  = proj->projectile.air_damage_range_lower_bound;   // +0x1CC
const float zero_dmg  = proj->projectile.air_damage_range_upper_bound;   // +0x1D0
const float autoaim   = wdef->weapon.aim_assist.autoaim_range;           // tag +0x3E8
const float max_range = min(proj->projectile.maximum_range, zero_dmg);   // +0x1C4

range_cqb    = { max(arming, 1.0f),          0.50f * autoaim };
range_optimal= { 0.50f * autoaim,            min(2.0f * autoaim, full_dmg) };
range_far    = { range_optimal.upper,        max_range };
// fracción de daño a distancia d: 1.0 si d<=full_dmg; max(0,(zero_dmg-d)/(zero_dmg-full_dmg)) si entre; 0 si >= zero_dmg
// el bot mantiene posición dentro de range_optimal (retrocede si d < cqb.lower, avanza si d > optimal.upper)
```

## 7. Filtro estricto de bípedos en campaña (`ChooseCampaignBiped`)

Regla final (más estricta que la de §95 del AGENTS.md — **solo** cyborg/spartan/elite):

```cpp
// candidatos: tags 'bipd' cargados (tag_iterator), con deps de modelo/collision vivos
// y, si vienen del donante, con deps >= 2 (AGENTS.md §126-§127).
enum biped_class { BipedClass_None, BipedClass_Spartan, BipedClass_Cyborg, BipedClass_Elite };

static bool ContainsCI(const char* path, const char* needle);   // case-insensitive

static biped_class ClassifyBiped(const char* path) {
    // EXCLUSIONES DURAS (primeras, short-circuit):
    if (ContainsCI(path,"hunter"))  return BipedClass_None;  // armas soldadas: imposible re-armar
    if (ContainsCI(path,"grunt"))   return BipedClass_None;
    if (ContainsCI(path,"jackal"))  return BipedClass_None;
    if (ContainsCI(path,"flood"))   return BipedClass_None;  // cualquier variante flood*
    if (ContainsCI(path,"sentinel")||ContainsCI(path,"monitor")
     || ContainsCI(path,"cortana") ||ContainsCI(path,"captain")
     || ContainsCI(path,"pilot")   ||ContainsCI(path,"marine")
     || ContainsCI(path,"odst")    ||ContainsCI(path,"crewman")
     || ContainsCI(path,"dead")    ||ContainsCI(path,"turret")
     || ContainsCI(path,"flag")    ||ContainsCI(path,"ball")
     || ContainsCI(path,"bomb"))   return BipedClass_None;
    // PRIORIDAD:
    if (ContainsCI(path,"spartan")) return BipedClass_Spartan;   // peso 3
    if (ContainsCI(path,"cyborg"))  return BipedClass_Cyborg;    // peso 3 (cyborg_mp > cyborg)
    if (ContainsCI(path,"elite"))   return BipedClass_Elite;     // peso 2 (plasma rifle/needler)
    return BipedClass_None;                                      // TODO lo demás, fuera
}
```
- **Orden de selección:** los tags del donante inyectado primero (`Donor::InjectedRegistry`, AGENTS.md
  §102), luego los `bipd` del mapa; dentro de cada grupo, por clase (Spartan/Cyborg > Elite) y por slot
  (`list[slot % count]`, rotación de §95) sin repetir path (§133).
- **Elite ⇒ armas Covenant:** al asignar arma, si el bípedo elegido es `elite` usar
  `plasma rifle`/`needler` primero (§96); si es `marine/odst`... no aplica (ya excluidos); cyborg/spartan
  con la whitelist humana (`IsEquippableWeaponName`, §125).
- **Verificación de arma aceptada:** tras `GiveWeaponToUnit` comprobar
  `unit->unit.weapon_object_indices[0] != NONE` (object + 0x2F8); si la rechaza → marcar tag en
  `g_campaign_bad_bipeds`, `blam::object_delete(biped)` y respawn inmediato con el siguiente candidato
  (§96/§105).
- **Fallback final:** `spartan → cyborg_mp → cyborg → biped del humano (player 0)`. Si la cadena entera
  falla, no se crea unidad (`campaign: spawn aborted`), nunca `object_new` con definición nula.

## 8. Notas de integración con el módulo actual

- Todos los accesos de datum van por `ObjectHeader()`/`object_try_and_get_and_verify_type` del puente
  (ya validados en los hitos 2B/2F); los offsets de §5 aplican al **datum retail** que devuelve
  `Yelo::Objects::ObjectHeader()`, no a los espejos OpenCE.
- `unit_control` (0x566EB0) escribe el bloque `s_unit_control_data` de **0x40 bytes** en `unit+0x478`
  solo con `game_connection == 2`; en local los campos directos (§5.2) son la vía (§75-§77 del AGENTS.md).
- `weapon_object_indices` @ **0x2F8** (no 0x2F4): en §2B del AGENTS.md el mirror OpenCE usa el orden
  `unit_definition` correcto; al leer el datum retail directamente, usar 0x2F8-0x304.
- Los `runtime_*` del trigger del tag (0xF0-0x104) ya están en ticks (el loader los postprocesa
  `s*30`); si se leen del tag, preferirlos sobre multiplicar por 30 a mano.
- Gravedad global: **`0x637BE4`** (offsets.lua:59). Tickrate: `0x612190` (30.0).
