# WEAPONS_AND_BIPEDS_SPEC.md — Auditoría de tags `weap` / `bipd` / `unit` / `proj` en OpenCE

> **Fuente auditada:** `C:\Users\CrMar\Desktop\Opence-nuevo\OpenCE` (solo lectura, sin compilar).
> **Compañero:** `WEAPONS_AND_BIPEDS_OPENSAUCE_SPEC.md` (mismo repo, cruce con los structs reales de
> OpenSauce y `offsets.lua` de Altis para el `haloce.exe` 1.10 retail).
>
> **Base del layout:** ILP32 (punteros de 4 bytes, `long` de 4), empaquetado 4, `TAG_STRING_LENGTH = 31`
> (cadenas de **32 bytes**) — `source/tag_files/tag_files.h:15`. En OpenCE (igual que en el motor retail)
> `struct tag_reference` ocupa **16 bytes**: `{ group_tag +0x00, name +0x04, name_length +0x08, index +0x0C }`
> (`source/tag_files/tag_groups.h:94-100`); `struct tag_block` ocupa **12 bytes**
> (`{ count, address, definition }`). `TICKS_PER_SECOND = 30` (`source/cseries/cseries.h`).
>
> **Validación de los offsets** (sin compilar): los asserts `offsetof/sizeof` del propio repositorio
> los confirman —
> `offsetof(weapon_definition, weapon.weapon_type) == 0x4E2` (`source/interface/first_person_weapons.c:311`),
> `offsetof(vehicle_definition, vehicle_type) == 0x2F4` (`input_abstraction.c:139`),
> `offsetof(vehicle_definition, flags) == 0x2F0` y `ai_destination_radius == 0x384` (`ai/actors.c:530-532`),
> `unit.dive_distance == 0x238` en el tag `unit` (`ai/actions.c:369-370`),
> `unit.constant_sound == 0x182` (`ai/actor_perception.c:960`),
> `collision_model.index == 0x7C` (`objects/damage.c:330`),
> `sizeof(vehicle_definition) == 0x3F0` (`port/linux/game/tag_schema_objects.c:167`).
> Además **cuadran con los tamaños mínimos que ya verificamos con datos reales de SPV3** en el donante
> (AGENTS.md §128): `bipd = 0x4F4`, `weap = 0x508`. Son los mismos offsets del motor retail de CE 1.10.

---

## 0. Tamaños raíz y jerarquía de grupos (`tag_schema_objects.c:1125-1148`)

| Grupo | Hereda de | Estructura raíz | Tamaño raíz |
|---|---|---|---|
| `obje` | — | `object_definition` | **0x134**… ver §1 (OpenCE: `_object_definition` = **0x17C**) |
| `unit` | `obje` | `unit_definition` (`object` + `unit`) | **0x2F0** (0x17C + 0x174) |
| `bipd` | `unit`, `obje` | `biped_definition` (`object` + `unit` + `biped`) | **0x4F4** (0x17C + 0x174 + 0x204) |
| `vehi` | `unit`, `obje` | `vehicle_definition` | **0x3F0** (assert) |
| `item` | `obje` | `item_definition` | 0x17C + 0x18C = 0x308 |
| `weap` | `item`, `obje` | `weapon_definition` (`object` + `item` + `weapon`) | **0x508** (0x17C + 0x18C + 0x200) |
| `proj` | `obje` | `projectile_definition` (`object` + `projectile`) | **0x24C** (0x17C + 0xD0) |

Partes base dentro del tag raíz:

| Parte | Campo | Offset |
|---|---|---|
| `object` | `.object` | **0x000** |
| `item` | `.item` | **0x17C** (solo `item`/`weap`/`eqip`/`garb`) |
| `unit` | `.unit` | **0x17C** (`unit`/`bipd`/`vehi`) |
| `biped` | `.biped` | **0x2F0** (solo `bipd`) |
| `weapon` | `.weapon` | **0x308** (solo `weap`) |
| `projectile` | `.projectile` | **0x17C** (solo `proj`) |
| `vehicle` | flags de vehículo | **0x2F0** (solo `vehi`) |

---

## 1. Tag `weap` (`weapon_definitions.h`) — tamaño 0x508

### 1.1 Parte `object` (0x000–0x17C, `_object_definition`)

| Offset | Campo | Tipo |
|---|---|---|
| 0x000 | `type` | short (enum `_object_type_*`; `weap` = `_object_type_weapon`) |
| 0x002 | `flags` | word |
| 0x004 | `bounding_radius` | real |
| 0x008 | `bounding_offset` | real_point3d |
| 0x014 | `origin_offset` | real_point3d |
| 0x020 | `acceleration_scale` | real |
| 0x024 | `runtime_flags` | ulong (runtime; el validador lo resetea) |
| 0x028 | `model` | tag_reference → `mode`/`mod2` (`.index` en +0x0C) |
| 0x038 | `animation_graph` | tag_reference → `antr` |
| 0x048 | `unused3[10]` | long[10] |
| **0x070** | `collision_model` | tag_reference → `coll` (`.index` en **0x7C**, assert) |
| 0x080 | `physics` | tag_reference → `phys` |
| 0x090 | `modifier_shader` | tag_reference → `shdr` |
| 0x0A0 | `creation_effect` | tag_reference → `effe` |
| 0x0B0 | `unused1[21]` | long[21] |
| 0x104 | `render_bounding_radius` | real |
| 0x108 | `function_modes[4]` | short[4] |
| 0x110 | `unused2[11]` | long[11] |
| 0x13C | `icon_text_index` | short |
| 0x13E | `forced_shader_permutation_index` | short |
| 0x140 | `attachments` | tag_block (máx 8) |
| 0x14C | `widgets` | tag_block (máx 4) |
| 0x158 | `functions` | tag_block (máx 4, elemento 0x140 con `runtime_*`) |
| 0x164 | `change_colors` | tag_block (máx `NUMBER_OF_OBJECT_CHANGE_COLORS`) |
| 0x170 | `predicted_resources` | tag_block (máx 1024, elemento **8 bytes**) |

### 1.2 Parte `item` (0x17C–0x308, `_item_definition`, tamaño 0x18C)

| Offset (tag) | Campo | Tipo |
|---|---|---|
| 0x17C | `flags` | ulong (`_item_belongs_to_player_bit`, …) |
| 0x180 | `hud_message_index` | short |
| 0x182 | `inventory_sort_order` | short |
| 0x184 | `scale` | real |
| 0x188 | `hud_message_value_scale` | short |
| 0x18A | `padd` | short |
| 0x18C | `unused[4]` | long[4] |
| 0x19C | `function_modes[4]` | short[4] |
| 0x1A4 | `inventory_unused[41]` | long[41] |
| 0x248 | `material_effects` | tag_reference → `foot` |
| 0x258 | `collision_sound` | tag_reference → `snd!` |
| 0x268 | `unused2[30]` | long[30] |
| 0x2E0 | `detonation_delay_timer_lower_bound` | real |
| 0x2E4 | `detonation_delay_timer_upper_bound` | real |
| 0x2E8 | `detonating_effect` | tag_reference → `effe` |
| 0x2F8 | `detonation_effect` | tag_reference → `effe` |

### 1.3 Parte `weapon` (0x308–0x508, `_weapon_definition`, tamaño 0x200)

**Flags (0x308, ulong, 16 bits — `weapon_definitions.h:26-45`):**

| Bit | Nombre |
|---|---|
| 0 | `vertical_heat_display` |
| 1 | `mutually_exclusive_triggers` |
| 2 | `attacks_on_bump` |
| 3 | `must_be_readied` |
| 4 | `doesnt_count_toward_maximum` |
| 5 | `aim_assists_only_when_zoomed` |
| 6 | `prevents_grenade_throwing` |
| 7 | `must_be_picked_up` |
| 8 | `holds_triggers_when_dropped` |
| 9 | `prevents_melee_attack` |
| 10 | `detonates_when_dropped` |
| 11 | `cannot_fire_at_maximum_age` |
| 12 | `secondary_trigger_overrides_grenades` |
| 13 | `does_not_depower_active_camo` |
| 14 | `enables_unit_integrated_night_vision` |
| 15 | `non_players_use_melee_damage` |

> Nota: **no existe** un flag "overheats" ni "can't fire while jumping" en el tag `weap` de CE 1.10:
> el sobrecalentamiento es implícito (`heat_overheated_threshold > 0` + bits de runtime
> `_weapon_overheated_bit` del datum), y "no disparar en el aire" vive en el *actor variant* (`actv`),
> no en el arma. `tracks` es el flag **bit 0 del trigger** (§1.5).

| Offset (tag) | Campo | Tipo |
|---|---|---|
| **0x308** | `flags` | ulong (tabla de arriba) |
| 0x30C | `label` | char[32] |
| 0x32C | `secondary_trigger_mode` | short (enum, 5 valores) |
| 0x32E | `maximum_alternate_shots_loaded` | short |
| 0x330 | `function_modes[4]` | short[4] |
| 0x338 | `ready_time` | real |
| 0x33C | `ready_effect` | tag_reference → `effe`/`snd!` |
| **0x34C** | **`heat_recovery_threshold`** | real (0..1; umbral para poder volver a disparar tras sobrecalentar) |
| **0x350** | **`heat_overheated_threshold`** | real (0..1; al alcanzarlo → `_weapon_overheated_bit`) |
| 0x354 | `heat_detonation_threshold` | real |
| 0x358 | `overheated_explosion_fraction` | real |
| **0x35C** | **`heat_loss_per_second`** | real (enfriamiento por segundo) |
| 0x360 | `heat_illumination` | real |
| 0x364 | `heat_unused[4]` | real[4] |
| 0x374 | `overheated_effect` | tag_reference → `effe`/`snd!` |
| 0x384 | `detonation_effect` | tag_reference → `effe`/`snd!` |
| 0x394 | `melee_attack_damage` | tag_reference → `jpt!` |
| 0x3A4 | `melee_attack_response` | tag_reference → `jpt!` |
| 0x3B4 | `unused_sabine_women[2]` | ulong[2] |
| 0x3BC | `ai_firing_parameters` | tag_reference → `actv` |
| 0x3CC | `near_reticle_range` | real |
| 0x3D0 | `far_reticle_range` | real |
| 0x3D4 | `intersection_reticle_range` | real |
| 0x3D8 | pad / `zoom_level_count` | word pad, short (**0x3DA**) |
| 0x3DC | `zoom_magnification_minimum` | real |
| 0x3E0 | `zoom_magnification_maximum` | real |
| **0x3E4** | **`aim_assist_parameters`** | struct **0x18** (§1.6) |
| 0x3FC | `movement_penalty_mode` | short (enum, 3 valores) |
| 0x400 | `forward_movement_penalty` | real |
| 0x404 | `sideways_movement_penalty` | real |
| 0x408 | `properties_unused` | real |
| 0x40C | `ai_minimum_target_range` | real |
| 0x410 | `ai_idle_look_time_modifier` | real |
| 0x418 | `integrated_light_poweron_time` | real |
| 0x41C | `integrated_light_poweroff_time` | real |
| 0x420 | `integrated_light_on_effect` | tag_reference |
| 0x430 | `integrated_light_off_effect` | tag_reference |
| 0x440 | **`age_heat_recovery_penalty`** | real (multiplica el enfriamiento) |
| 0x444 | **`age_rate_of_fire_penalty`** | real (alarga los ticks por disparo) |
| 0x448 | `age_misfire_start` | real |
| 0x44C | `age_misfire_chance` | real |
| 0x45C | `interface_definition` | struct 0x34: `first_person_model` 0x45C (`mode`), `first_person_animations` 0x46C (`antr`), `unused` 0x47C, `hud_interface` 0x480 (`wphi`) |
| 0x490 | `pickup_sound` | tag_reference → `snd!` |
| 0x4A0 | `zoom_in_sound` | tag_reference |
| 0x4B0 | `zoom_out_sound` | tag_reference |
| 0x4C0 | `unused_block` | tag_block |
| 0x4CC | `active_camo_ding` | real |
| 0x4D0 | `active_camo_regrowth_rate` | real |
| 0x4E0 | `unused5` | short |
| **0x4E2** | **`weapon_type`** | short (enum `NUMBER_OF_WEAPON_TYPES`; assert) |
| **0x4E4** | `predicted_resources` | tag_block (assert con el doc de cachés de CE) |
| **0x4F0** | **`magazines`** | tag_block (máx 2, elemento **0x70**) |
| **0x4FC** | **`triggers`** | tag_block (máx 2, elemento **0x114**) |

### 1.4 Bloque `magazines` (elemento 0x70 — `weapon_magazine_definition`)

| Off. elem. | Campo | Tipo |
|---|---|---|
| 0x00 | `flags` | ulong |
| 0x04 | `rounds_recharged_per_second` | short |
| 0x06 | `rounds_total_initial` | short |
| 0x08 | `rounds_total_maximum` | short |
| **0x0A** | **`rounds_loaded_maximum`** | short |
| 0x0C | `rounds_unused[4]` | short[4] |
| 0x14 | `reload_time` | real |
| 0x18 | `rounds_reloaded` | short |
| 0x1C | `chamber_time` | real |
| 0x20 | `interface_definition` | struct 0x18 |
| 0x38 | `reloading_effect` | tag_reference → `effe`/`snd!` |
| 0x48 | `chambering_effect` | tag_reference → `effe`/`snd!` |
| 0x58 | `unused[3]` | long[3] |
| 0x64 | `ammunition_objects` | tag_block (máx 8; elemento 0x1C: `rounds` short + `object` → `eqip`) |

### 1.5 Bloque `triggers` (elemento 0x114 — `weapon_trigger_definition`)

**Flags del trigger (off. 0x00, ulong — `weapon_definitions.h:47-64`):**

| Bit | Nombre |
|---|---|
| **0** | **`tracks_projectile`** (el "tracks") |
| 1 | `random_firing_effects` |
| 2 | `can_fire_with_partial_ammunition` |
| 3 | `latched` |
| 4 | `toggles` |
| 5 | `uses_weapon_origin` |
| 6 | `sticks_when_dropped` |
| 7 | `ejection_port_during_chamber_animation` |
| 8 | `discharging_spews` |
| **9** | **`analog_rate_of_fire`** |
| 10 | `use_error_when_unzoomed` |
| 11 | `projectiles_cannot_be_aimed` |
| 12 | `projectiles_have_identical_error` |
| 13 | `client_side_only` |

| Off. elem. | Campo | Tipo |
|---|---|---|
| 0x00 | `flags` | ulong (tabla de arriba) |
| **0x04** | **`initial_rate_of_fire`** | real (disparos/segundo al empezar a mantener) |
| **0x08** | **`final_rate_of_fire`** | real (disparos/segundo a régimen) |
| 0x0C | `rate_of_fire_acceleration_time` | real (s para pasar de initial a final) |
| 0x10 | `rate_of_fire_deceleration_time` | real (s de vuelta) |
| 0x14 | `blurred_rate_of_fire` | real |
| 0x20 | `magazine_index` | short (índice en `magazines`) |
| 0x22 | `rounds_per_shot` | short |
| 0x24 | `minimum_rounds_loaded_per_shot` | short |
| 0x26 | `rounds_between_tracers` | short |
| 0x2E | `firing_noise` | short (enum volumen IA, 5 valores) |
| **0x30** | **`initial_error`** | real (dispersión al empezar, grados) |
| **0x34** | **`final_error`** | real (dispersión a régimen) |
| 0x38 | `error_acceleration_time` | real |
| 0x3C | `error_deceleration_time` | real |
| **0x48** | **`charging_time`** | real (>0 ⇒ arma de carga: plasma pistol/fuel rod) |
| **0x4C** | **`charged_time`** | real (ventana de sobrecarga tras `charging_time`) |
| 0x50 | `overcharged_action` | short (enum, 3 valores) |
| 0x54 | `charged_illumination` | real |
| 0x58 | `spew_time` | real |
| 0x5C | `charging_effect` | tag_reference → `effe`/`snd!` |
| 0x6C | `projectile_distribution_function` | short (0 point, 1 fan) |
| 0x6E | `projectiles_per_shot` | short |
| 0x70 | `projectile_distribution_angle` | real |
| **0x78** | `projectile_error_inner_cone_angle` | real |
| 0x7C | `projectile_error_angle_lower_bound` | real |
| 0x80 | `projectile_error_angle_upper_bound` | real |
| 0x84 | `first_person_weapon_offset` | real_point3d |
| **0x94** | **`projectile`** | tag_reference → `obje` (`.index` en **0xA0**; el datum `proj`) |
| 0xA4 | `ejection_port_recovery_time` | real |
| 0xA8 | `illumination_recovery_time` | real |
| **0xB8** | **`heat_generated_per_round`** | real (0..1 por disparo) |
| **0xBC** | **`age_generated_per_round`** | real (0..1 por disparo) |
| 0xC4 | `overloading_time` | real |
| 0xF0 | `runtime_illumination_recovery_time` … `runtime_error_deceleration_time` | 6 reales **runtime** (los resetea el validador) |
| 0x108 | `firing_effects` | tag_block (máx 8; elemento **0x84**: shot_count lower/upper + 6 tag_references) |

> Nota: `burst_rounds`/`burst_delay` **no existen** en el tag `weap` de CE 1.10: las ráfagas del IA viven
> en el *actor variant* (`actv`, bloque `ranged_combat`: burst origin/velocity/duration/delay y
> `action_fight`). En `bots.c`/`bots_combat.c` la ráfaga se sintetiza; véase §5.1.

### 1.6 `aim_assist_parameters` (0x3E4, 0x18 bytes — `game/aim_assist.h:23-31`)

| Off. (tag) | Campo | Tipo |
|---|---|---|
| **0x3E4** | **`autoaim_angle`** | real (radianes) |
| **0x3E8** | **`autoaim_distance`** | real (wu; el "autoaim_range") |
| **0x3EC** | **`magnetism_angle`** | real |
| **0x3F0** | **`magnetism_distance`** | real |
| **0x3F4** | **`deviation_angle`** | real (dispersión base del arma) |
| 0x3F8 | `unused` | real |

---

## 2. Tag `proj` (`projectile_definitions.h`) — tamaño 0x24C

Parte `object` = §1.1 (0x000–0x17C). Parte `projectile` (0x17C–0x24C, `_projectile_definition`, 0xD0):

| Offset (tag) | Campo | Tipo |
|---|---|---|
| 0x17C | `flags` | ulong |
| 0x180 | `detonation_timer_starts` | short (enum, 3) |
| 0x182 | `impact_noise` | short |
| 0x184 | `function_inputs[4]` | short[4] |
| 0x188 | `super_detonation` | tag_reference → `effe` |
| 0x198 | `ai_perception_radius` | real |
| 0x19C | `collision_radius` | real |
| **0x1A0** | **`arming_time`** | real (s; el proyectil no hace daño hasta armarse) |
| 0x1A4 | `danger_radius` | real |
| 0x1A8 | `effect` | tag_reference → `effe` |
| 0x1B8 | `timer_lower_bound` / `timer_upper_bound` | 2 reales |
| **0x1C0** | **`minimum_velocity`** | real |
| **0x1C4** | **`maximum_range`** | real (wu) |
| **0x1C8** | **`air_gravity_scale`** | real (× la gravedad del motor; 0 = recto) |
| **0x1CC** | **`air_damage_range_lower_bound`** | real (daño pleno hasta aquí) |
| **0x1D0** | **`air_damage_range_upper_bound`** | real (daño 0 aquí; falloff lineal) |
| 0x1D4 | `water_gravity_scale` / `water_damage_range_*` | 3 reales |
| **0x1E0** | **`initial_velocity`** | real (wu/s; velocidad de salida) |
| **0x1E4** | **`final_velocity`** | real (wu/s; velocidad final del easing) |
| 0x1E8 | `guided_angular_velocity` | real |
| 0x1EC | `detonation_noise` + pad | short, word |
| 0x1F0 | `detonation_started` | tag_reference |
| 0x200 | `flyby_sound` | tag_reference → `snd!` |
| 0x210 | `attached_detonation_damage` | tag_reference → `jpt!` |
| 0x220 | `impact_damage` | tag_reference → `jpt!` |
| 0x230 | `unused[3]` | long[3] |
| 0x23C | `material_responses` | tag_block (máx `NUMBER_OF_MATERIAL_TYPES`) |

> Cálculo previo de este documento usaba 0x1E4/0x1E8 para initial/final: la tabla final es la de arriba
> (`initial_velocity` **0x1E0**, `final_velocity` **0x1E4**). Verificar contra `weapon_trigger.projectile`
> en memoria si se consume desde el puente (los dos últimos `tag_reference` van a 0x210/0x220, luego
> `unused[3]` a 0x230 y `material_responses` a 0x23C ⇒ fin 0x24C ✓).

---

## 3. Tags `bipd` / `unit`

### 3.1 Parte `unit` (0x17C–0x2F0, `_unit_definition`, 0x174) — común a `unit`, `bipd`, `vehi`

**Flags (0x17C, ulong, 25 bits — `unit_definitions.h:21-49`):**

| Bit | Nombre |
|---|---|
| 0 | `has_circular_aiming_angles` |
| 1 | `is_destroyed_after_dying` |
| 2 | `has_slow_animation_interpolation` |
| 3 | `fires_from_camera` |
| 4 | `has_entrance_points_inside_bounding_sphere` |
| 6 | `causes_passenger_dialogue` |
| 7 | `resists_pings` |
| 8 | `melee_attack_is_fatal` |
| 9 | `does_not_reorient_during_pings` |
| 10 | `has_no_aiming` |
| 11 | `simple_creature` |
| 12 | `impact_melee_attaches` |
| 13 | `impact_melee_die_on_shield` |
| 14 | `cannot_open_doors_automatically` |
| 15 | `melee_attackers_cannot_attach` |
| 16 | `never_unsuspecting` |
| 17 | `shield_sapping` |
| 18 | `runs_around_flaming` |
| **19** | **`is_inconsequential`** (visibilidad IA: objetivo prescindible) |
| 20 | `is_special` |
| **21** | **`ignored_by_autoaiming`** |
| 22 | `shields_fry_infection_forms` |
| 23 | `integrated_light_controls_weapon_directly` |
| 24 | `integrated_light_lasts_forever` |

| Offset (tag) | Campo | Tipo |
|---|---|---|
| **0x17C** | `flags` | ulong (tabla de arriba) |
| **0x180** | **`default_team`** | short (enum `NUMBER_OF_SOLO_CAMPAIGN_TEAMS`; el "team/allegiance" del tag) |
| 0x182 | `constant_sound` | short (assert: 0x182) |
| 0x184 | `child_damage_fraction` | real |
| 0x188 | `integrated_light_toggle_effect` | tag_reference |
| 0x198 | `function_modes[4]` | short[4] |
| 0x1A0 | `camera_field_of_view` | real |
| 0x1A4 | `camera_impulse_stiffness` | real |
| 0x1A8 | `camera` | `unit_camera` 0x58: `marker_name` 0x1A8 (char[32]), `submerged_marker_name` 0x1C8, `pitch_autolevel` 0x1E8, `pitch_minimum` 0x1EC, `pitch_maximum` 0x1F0, `unit_camera_tracks` block 0x1F4 (máx 2, elemento 0x1C) |
| 0x200 | `acceleration_scale` | real_vector3d |
| 0x20C | `integrated_light_poweron_time` / `poweroff` / `lifespan` | 3 reales |
| 0x218 | `soft_ping_threshold` / `soft_ping_minimum_interrupt_time` | 2 reales |
| 0x220 | `hard_ping_threshold` / `hard_ping_minimum_interrupt_time` | 2 reales |
| 0x228 | `hard_death_threshold` | real |
| 0x22C | `feign_death_threshold` / `feign_death_time` | 2 reales |
| 0x234 | `evade_distance` | real |
| **0x238** | **`dive_distance`** | real (assert: 0x238 en el tag `unit`) |
| 0x23C | `movement_unused` | long |
| 0x240 | `stunned_movement_threshold` | real |
| 0x244 | `feign_death_chance` / `feign_death_repeat_chance` | 2 reales |
| 0x24C | `spawned_actor_variant` | tag_reference → `actv` |
| 0x25C | `spawn_actor_lower_bound` / `upper_bound` | 2 shorts |
| 0x260 | `spawn_throw_velocity` | real |
| **0x264** | **`aiming_velocity_maximum`** | real (el "turning velocity" de puntería, rad/s) |
| 0x268 | `aiming_acceleration_maximum` | real |
| 0x26C | `casual_aiming_modifier` | real |
| **0x270** | **`looking_velocity_maximum`** | real (rad/s; giro libre de la vista) |
| 0x274 | `looking_acceleration_maximum` | real |
| 0x278 | `unused4[2]` | long[2] |
| 0x280 | `ai_vehicle_avoidance_radius` / `ai_danger_radius` | 2 reales |
| 0x288 | `melee_damage` | tag_reference → `jpt!` |
| 0x298 | `blip_type` | short |
| 0x2A8 | `huds` | tag_block (máx 2, elemento 0x24 → `unhi`) |
| 0x2B4 | `dialogue_variants` | tag_block (máx 16, elemento **0x18**, `dialogue_index` en +0x14) |
| **0x2C0** | **`grenade_velocity`** | real (wu/s) |
| 0x2C4 | `grenade_type` | short (0 frag, 1 plasma) |
| 0x2C6 | `grenade_count` | short |
| 0x2CC | `powered_seats` | tag_block (máx 2, elemento 0x48) |
| 0x2D8 | `initial_weapons` | tag_block (máx 4, elemento **0x24**: `weapon` → `weap` en +0, `unused[5]`) |
| 0x2E4 | `seats` | tag_block (máx 16, elemento 0x11C) |

> `acceleration_time`/`deceleration_time` del enunciado: en CE 1.10 la aceleración de la unidad vive en
> `acceleration_scale` (0x200, vector) + el `maximum_forward_speed`/`speed_acceleration` **del vehículo**
> (0x2F8/0x300 en `vehi`, asserts de `actor_moving.c:312-316`); para biped la suavización la dan
> `aiming/looking_velocity_maximum` + sus `*_acceleration_maximum` (0x264–0x278).

### 3.2 Parte `biped` (0x2F0–0x4F4, `_biped_definition`, 0x204) — solo `bipd`

**Flags (0x2F4, ulong, 13 bits — `biped_definitions.h:23-39`):**

| Bit | Nombre |
|---|---|
| 0 | `turns_without_animating` |
| 1 | `uses_player_physics` |
| 2 | `flying` |
| 3 | `pill_centered_at_origin` |
| 4 | `spherical` |
| **5** | **`passes_through_bipeds`** |
| 6 | `climbs_anything` |
| **7** | **`immune_to_falling_damage`** (semi-invulnerabilidad a caída) |
| 8 | `rotate_while_airborne` |
| 9 | `uses_limp_body_physics` |
| 10 | `has_no_dying_airborne` |
| 11 | `random_speed_increase` |
| 12 | `uses_old_player_physics` |

| Offset (tag) | Campo | Tipo |
|---|---|---|
| 0x2F0 | `moving_turning_speed` | real (rad/s girando en movimiento — el "turning_velocity") |
| **0x2F4** | `flags` | ulong (tabla de arriba) |
| 0x2F8 | `stationary_turning_threshold` | real |
| 0x2FC | `turning_unused[4]` | real[4] |
| 0x30C | `function_modes[4]` | short[4] (0 none, 1 flying_speed) |
| 0x314 | `melee_damage` | tag_reference → `jpt!` |
| 0x324 | `flying_bank_amount` … `flying_crouch_velocity_modifier` | 11 reales |
| 0x350 | `flying_unused[2]` | real[2] |
| **0x358** | **`maximum_slope_angle`** | real (grados; pendiente máxima caminable) |
| 0x35C | `downhill_falloff_angle` / `downhill_cutoff_angle` / `downhill_velocity_scale` | 3 reales |
| 0x368 | `uphill_falloff_angle` / `uphill_cutoff_angle` / `uphill_velocity_scale` | 3 reales |
| 0x374 | `velocity_unused[6]` | real[6] |
| 0x38C | `material_effects` | tag_reference → `foot` |
| 0x39C | `more_unused[6]` | real[6] |
| **0x3B4** | **`jump_velocity`** | real (wu/s) |
| 0x3B8 | `jumping_unused[7]` | real[7] |
| 0x3D4 | `maximum_soft_landing_time` / `maximum_hard_landing_time` | 2 reales |
| 0x3DC | `minimum_soft_landing_velocity` / `minimum_hard_landing_velocity` / `maximum_hard_landing_velocity` / `death_hard_landing_velocity` | 4 reales |
| **0x400** | **`standing_camera_height`** | real (altura de ojos de pie) |
| **0x404** | **`crouching_camera_height`** | real (altura de ojos agachado) |
| 0x408 | `crouch_transition_time` | real (s) |
| 0x40C | `camera_unused[6]` | real[6] |
| 0x424 | `collision_height_standing` | real |
| 0x428 | `collision_height_crouching` | real |
| 0x42C | `collision_radius` | real |
| **0x458** | **`autoaim_width`** | real (anchura del píldora de autoaim) |
| 0x4C8 | `runtime_cosine_stationary_turning_threshold` … `runtime_uphill_k1` | 7 reales **runtime** |
| 0x4E4 | `runtime_pelvis_node_index` / `runtime_head_node_index` | 2 shorts **runtime** (validados contra el modelo, `biped_nodes_check`) |
| 0x4E8 | `contact_points` | tag_block (máx 2, elemento **0x40**: 32 bytes + `marker_name` 32) |

---

## 4. Datums de runtime (memoria viva)

> OpenCE es una reimplementación: los **datums** tienen su propio layout (p. ej. `BIPED_DATUM_SIZE = 0x4EC`,
> `bipeds.h:103`) que **NO** es el del `haloce.exe` 1.10 retail (datum de objeto 0x1F4, posición en +0x5C).
> Nuestro puente (`opence_bots_runtime.cpp`) traduce campo a campo; los offsets retail están en
> `WEAPONS_AND_BIPEDS_OPENSAUCE_SPEC.md`. Aquí se documenta el **orden y semántica** de los campos.

### 4.1 `_object_datum` (`objects/objects.h:255`)

Orden: `flags` → `magic_number` → `position` (real_point3d) → `transitional_velocity` → `forward` →
`up` → `angular_velocity` → `location` → `bounding_sphere_center` → `bounding_sphere_radius` → `scale` →
`type` (short) → `render_flags` (word) → **`owner_team_index` (short)** → `name_index` → `idle_ticks` →
`variant_number` → `owner_player_index` → `owner_object_index` → `owner_object_definition_index` →
`animation` → `maximum_body_vitality` → `maximum_shield_vitality` → `body_vitality` → `shield_vitality` →
`current_shield_damage` → `current_body_damage` → … → `damage_flags` (word; bit de
`_object_damage_flag_destroyed_object`) → … → `parent_object_index` → … → `regions_destroyed_flags` →
`region_damage[8]` → `region_permutations[8]` → `base_change_colors[4]` → `outgoing_change_colors[4]` →
`original_node_orientations` / `node_orientations` / `node_matrices` (bloques).

Flags de objeto runtime (bits): 0 `invisible`, 1 `on_ground`, 2 `on_media`, 3 `partially_under_media`,
4 `wholly_under_media`, 5 `at_rest`, … (el bit de "hidden" para HUD/visibilidad es el 0).

### 4.2 `_unit_datum` (`units/units.h:466`)

Orden: `actor_index` → `swarm_*` → `flags` (ulong) → `control_flags` (ulong) → `timer` → … →
`player_index` → … → **`desired_facing_vector`** → **`desired_aiming_vector`** → **`aiming_vector`** →
`aiming_velocity` → **`desired_looking_vector`** → **`looking_vector`** → `looking_velocity` →
`throttle` (real_vector3d) → **`primary_trigger`** (real 0..1) → `aiming_speed` (char) → … →
`animation` (unit_animation) → … → `parent_seat_index` → **`current_weapon_index`** (short) →
`desired_weapon_index` → **`weapon_object_indices[4]`** (long[4], handles de `weap`) →
`weapon_last_used_at_game_time[4]` → `equipment_object_index` → `current_grenade_index` /
`desired_grenade_index` / **`grenade_counts[2]`** (char[2]) → zoom → `driver_object_index` /
`gunner_object_index` → … → `active_camouflage` → …

**Flags del unit datum (30 bits — `units.h:68-101`):** 0 `actively_controlled`, 3 `exact_facing`,
4 `active_camouflaged`, 5 `super_camouflaged`, **6 `controllable`**, 10 `ignored_by_actors`,
11 `preferred_target`, 12 `no_falling_damage`, 16 `not_enterable_by_player`, **23 `impervious`**
(invulnerable), **24 `suspended`** (congelado), 26 `integrated_night_vision_on`.

**Control flags (`units.h:103-136`):** 0 `crouch_modifier`, 1 `jump`, 2/3 `user_animation1/2`,
4 `integrated_light`, 5 `exact_facing`, 6 `action`, 7 `use_equipment`, 8 `look_dont_turn`,
9 `force_alert`, 10 `weapon_reload`, **11 `weapon_primary_trigger`**, 12 `weapon_secondary_trigger`,
13 `throw_grenade`, 14 `swap_weapons`. Máscaras: `UNIT_CONTROL_DRIVER_MASK` (bits 0-5),
`UNIT_CONTROL_GUNNER_MASK` (bits 10-14).

### 4.3 `_weapon_datum` (`items/weapons.h:188`)

Orden: `flags` (ulong) → `control_flags` (word) → `primary_trigger` (real) → `state` (char,
`_weapon_state_*`) → `last_reported_state` → `state_timer` (short) → **`heat` (real 0..1)** →
**`age` (real 0..1)** → `overcharged` → `integrated_light_power` → `integrated_light_delay_ticks` →
`tracked_object_index` → `recoil_angular_velocity` → `recoil_recovery_time` → `shots_until_demotion` →
`alternate_shots_loaded` → **`triggers[2]`** → **`magazines[2]`** → `animation` →
`overheated_effect_index` → `game_time_last_fired`.

**Flags del weapon datum:** bit 0 `overheated`, bit 1 `overheated_exit`, … bit **5
`_weapon_runtime_game_engine_active_bit`** (`weapons.h:56-59`).

**`weapon_trigger` runtime (0x24):** `idle_ticks` (char), `state` (char: 0 idle, 1 overloading,
2 charging, 3 charged, 4 recovering, 5 tracking, 6 spewing, 7 locked, 8 uninitialized),
`state_timer` (short), `flags` (ulong), `firing_effects_used_flags`, `firing_effect_index`,
`firing_effect_shots_remaining`, `sequential_non_tracer_rounds`, **`rate_of_fire`** (real, fracción 0..1),
`ejection_port_position`, `illumination`, **`error`** (real), `charging_effect_index`.

**`weapon_magazine` runtime (0xC):** `state`, `state_timer`, `original_time`, `rounds_total`,
`rounds_loaded`, `rounds_fractional_recharged` (todo short).

---

## 5. Fórmulas de runtime (propuestas, listas para el puente)

### 5.1 Ráfaga óptima y pausa de enfriamiento/dispersión

Datos del motor verificados en `source/items/weapons.c`:

- **Ticks por disparo** (weapons.c:1966-1982):
  ```
  fraction      = analog ? valor_del_trigger : trigger->rate_of_fire   // 0..1
  rate_of_fire  = (final_rate_of_fire - initial_rate_of_fire) * fraction
                  + initial_rate_of_fire            // disparos/segundo
  ticks_shot    = rate_of_fire > 0.0001 ? TICKS_PER_SECOND / rate_of_fire : 0   // 30 Hz
  // penalización por edad (armas viejas):
  if (age_rate_of_fire_penalty > 0)
      ticks_shot = (age * age_rate_of_fire_penalty + 1.0) * ticks_shot
  ```
  Intervalo entero: `interval = max(1, round(ticks_shot))` ticks entre gatilleos.
- **Calor** (weapons.c:2881, 3175-3215): por disparo `heat += heat_generated_per_round`;
  sobrecalentado cuando `heat >= heat_overheated_threshold` (se pone `_weapon_overheated_bit` y el arma
  **no dispara** hasta `heat < heat_recovery_threshold`); enfriamiento por tick
  `heat -= heat_loss_per_second/30 * (1 - age * age_heat_recovery_penalty)`.
- **Dispersión** (trigger `initial_error`→`final_error` en `error_acceleration_time` s; recuperación en
  `error_deceleration_time` s; el error efectivo del disparo es `trigger->error` del datum).
- **Carga** (weapons.c:988, 3011-3079): si `charging_time > 0`, mantener el gatillo
  `charging_time*30` ticks entra en `_trigger_charging`; al completarse pasa a `_trigger_charged` durante
  `charged_time*30` ticks (ventana para soltar y disparar el proyectil sobrecargado); si se sigue
  manteniendo `overloading_time*30` ticks más → overloading (descarga/detonación). Estados
  `_trigger_charging/_trigger_charged` (weapons.h:35-45).

**Presupuesto de ráfaga por calor (armas automáticas con `heat_generated_per_round > 0`):**
```
hpr       = trigger.heat_generated_per_round
disparos_disponibles = floor((overheated_threshold - heat_actual) / hpr)      // ya en caliente
burst_ticks          = disparos_disponibles * interval                        // gatillo presionado
cooldown_ticks       = ceil((heat_actual - heat_recovery_threshold) * 30
                             / (heat_loss_per_second * (1 - age * age_heat_recovery_penalty)))
```
Regla del bot: disparar mientras `heat_actual + hpr < overheated_threshold` (corte preventivo al llegar
a **0.82 × overheated_threshold** deja margen de 2-3 disparos), soltar y esperar `cooldown_ticks`; para
reanudar basta `heat_actual < heat_recovery_threshold` (leído del datum, §4.3).

**Ráfaga por dispersión (precisión/semi: `heat_generated_per_round == 0`):**
```
hold_ticks   = round(error_acceleration_time * 30)      // subir el error a régimen
pause_ticks  = round(error_deceleration_time * 30)      // resetear el error a initial
burst_rounds = clamp(round(hold_ticks / interval), 2, 12)
```
(El `burst_rounds` "oficial" del IA vive en `actv.ranged_combat`; si el mapa trae el `actv` del
`ai_firing_parameters` (tag +0x3BC), se prefiere ese valor.)

**Armas de carga (`charging_time > 0`):** mantener el gatillo `charging_time*30 + charged_time*30/2`
ticks y soltar dentro de la ventana cargada; nunca superar
`(charging_time + charged_time + overloading_time) * 30` ticks de mantenimiento.

### 5.2 Predicción de disparo (target leading)

```
// velocidad instantánea del proyectil (wu/s):
v_inst(t) = lerp(proj.initial_velocity, proj.final_velocity, min(1, t / t_flight))
// primera aproximación (suficiente a <30 u):
t_impact  = dist(ojo_bot, objetivo) / max(proj.initial_velocity, 0.01)
aim_pos   = target_pos + target_vel * t_impact          // un solo paso de iteración
// refinamiento (opcional, 2 iteraciones):
t_impact  = dist(ojo_bot, aim_pos) / proj.initial_velocity; aim_pos += target_vel * t_impact
```
Para **granadas / proyectiles con gravedad** (`air_gravity_scale > 0`), la gravedad efectiva es
`g = air_gravity_scale * g_engine` (Halo CE: ≈ **110 wu/s²**; en unidades por tick,
`g/900` wu/tick²) y el ángulo de tiro balístico cerrado:
```
d  = distancia horizontal;  dz = altura destino - origen;  v = initial_velocity
tanθ = (v² ± sqrt(v⁴ - g*(g*d² + 2*dz*v²))) / (g*d)     // tomar la raíz menor (trayectoria baja)
```
(Discretización a 30 Hz para el control: `v_tick = v/30`, `g_tick = g/900`.)

### 5.3 Bandas de rango efectivo por arma

```
v            = proj.initial_velocity
arming_dist  = proj.arming_time * v                          // daño nulo antes de armarse
full_damage  = proj.air_damage_range_lower_bound             // daño pleno hasta aquí
zero_damage  = proj.air_damage_range_upper_bound             // daño 0 aquí (falloff lineal)
autoaim      = weapon.aim_assist_parameters.autoaim_distance // asistencia de puntería
max_range    = min(proj.maximum_range, zero_damage)

CORTO  = max(arming_dist, 1.0) .. 0.5*autoaim
OPTIMO = [0.5*autoaim, min(2*autoaim, full_damage)]
LARGO  = (OPTIMO.high, max_range)                            // daño decaído: exigir ráfagas más largas
```
Daño a distancia d (fracción): `1.0` si `d ≤ lower`; `max(0, (upper - d)/(upper - lower))` si
`lower < d < upper`; `0` si `d ≥ upper` (lineal, como lee `projectile_definition`).

---

## 6. Posición de ojos y vector de mirada (raycasts y apuntado)

Algoritmo literal de `biped_get_sight_position` (`source/units/bipeds.c:952-1010`):

```
// modos (_unit_estimate_*): 0 none, 1 head_standing, 2 head_crouching, 3 gun_position
origin = (modo == none) ? object_get_origin(biped) : estimated_body_position

// modo cabeza (1/2/3 con crouch del datum, 0..1):
eye.z = origin.z + (1 - crouch) * biped_def.standing_camera_height     // +0x400 del tag
                  + crouch     * biped_def.crouching_camera_height     // +0x404 del tag
// x/y = origen del objeto (el píldora es vertical; la cabeza no se desplaza lateralmente)

// modo gun_position (arma desde la cámara/tercera persona):
left   = (-facing.j, facing.i, 0)                 // perpendicular horizontal al facing
eye   += facing  * gun_offset.i                   // gun_offset = desired_gun_offset del actor
eye   += left    * gun_offset.j
eye.z += gun_offset.k
```

**Vector de mirada para el raycast:** del `_unit_datum` (§4.2) usar `desired_aiming_vector`
(intención de apuntado del control) o `aiming_vector` (suavizado, el que dispara el arma);
`looking_vector` es la vista libre. Normalizar antes del `collision_test_vector`.
Los nodos para orígenes exactos: `runtime_head_node_index` (+0x4E6) y `runtime_pelvis_node_index`
(+0x4E4) del tag biped (resueltos contra el modelo al cargar).

**Píldora de autoaim:** `biped_get_autoaim_pill` (base = origen, altura = `collision_height_*`,
radio = `autoaim_width` +0x458).

---

## 7. Selección de bípedos en campaña (`ChooseCampaignBiped`)

Regla estricta pedida (priorizar nativos jugables del `.map`/`.yelo` cargado; exclusión dura de los no
deseados). Orden de evaluación por **ruta de tag** (minúsculas, `characters\...`):

**1) Prioridad (por peso):**
| Peso | Patrón de ruta | Notas |
|---|---|---|
| 3 | contiene `spartan` | SPV3/CMT; primera opción |
| 3 | contiene `cyborg` | Master Chief: `characters\cyborg\cyborg_mp` (MP) o `characters\cyborg\cyborg` |
| 2 | contiene `elite` y NO `elite_shadow`… | aliado Covenant; asignar **plasma rifle/needler** |

**2) Exclusión dura (rechazar siempre):**
- `hunter` — **armas soldadas al brazo** (fuente de energía integrada, no se puede re-armar con el
  clon del arma humana; el motor las equipa vía `integrated_light`/weapon del vehículo).
- `grunt`, `jackal` — escala/animaciones no jugables, sin ranuras de arma estándar.
- `flood` (cualquier variante: `floodcarrier`, `floodfight`, `floodmonk`, `floodshield`, …) —
  sin animaciones de arma ni control de jugador.
- También: `sentinel`, `monitor`, `cortana`, `captain`, `pilot`, `crewman`, `marine`, `odst`
  (la regla estricta pide **solo** cyborg/spartan/elite), y cualquier `bipd` cuyo nombre contenga
  `dead`, `turret`, `flag`, `ball`, `bomb`.

**3) Requisitos técnicos del candidato:**
- Tag cargado en el mapa (`tag_iterator` de `bipd`) y con modelo/collision vivos (deps ≥ 1; los raíces
  sin `mod2`/`coll` del donante se descartan — AGENTS.md §134/§138).
- Acepta el arma asignada: tras `GiveWeaponToUnit` comprobar
  `unit.weapon_object_indices[0] != NONE`; si el bípedo la rechaza → marcar tag como "malo"
  (lista `g_campaign_bad_bipeds`), borrar la unidad y reintentar con el siguiente candidato (§96).
- Color: `ApplyCampaignColor` escribe `change_colors` del `object_placement_data` (16 colores por slot).

**4) Cadena de respaldo (fallback):**
```
spartan (del pool donante/mapa) → cyborg_mp → cyborg → biped del humano (player 0)
```
Nunca crear la unidad con definición nula: si la cadena entera falla, no se spawnea y se registra
una sola línea (`campaign: spawn aborted`).

---

## 8. Cruce con OpenSauce (resumen; detalle en el documento compañero)

| Concepto OpenCE | En OpenSauce / retail 1.10 |
|---|---|
| Tag `weap` (0x508), triggers 0x114 | `s_weapon_group_definition` / `s_trigger_definition` (BlamLib y `Yelo` C++); mismos offsets (0x4E2/0x4E4 verificados) |
| `heat` runtime del arma | `s_weapon_data::heat` (datum retail +0x…, ver doc compañero) |
| Tag `bipd` (0x4F4) | `s_biped_group_definition`; cámara 0x400/0x404; slope 0x358 |
| `biped_get_sight_position` | mismo algoritmo en `haloce.exe` (unidades retail usan `standing/crouching_camera_height` + `crouch` del datum) |
| `aim_assist_parameters` 0x18 | `autoaim_angle/autoaim_distance/magnetism_*/deviation_angle` idénticos |
| TICKS_PER_SECOND 30 | El motor retail corre a 30 ticks/s (mismas fórmulas de ticks) |
