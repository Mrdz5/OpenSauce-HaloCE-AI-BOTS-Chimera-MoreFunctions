/*
 * OpenCE bots -> OpenSauce: compile time layout audit.
 *
 * This translation unit never runs. It exists to make the compiler prove two
 * things about the OpenCE/OpenSauce boundary:
 *
 *  1. Every structure OpenSauce mirrors in opence_bots_types.h is byte for
 *     byte the one OpenCE's headers define (offsets and sizes). If upstream
 *     OpenCE changes a structure, this file stops compiling and the bridge
 *     is fixed instead of silently mistranslating memory.
 *
 *  2. The pathfinding's boundary (the neutral structures of
 *     opence_bots_path.h) is laid out exactly as OpenCE's own structures
 *     are, and the path state the OpenCE side writes is at the offsets
 *     OpenCE's path code reads it at.
 *
 *  3. The structures that are NOT compatible with Halo CE 1.10 (the engine
 *     OpenSauce targets) are called out explicitly, so the gap is a build
 *     time fact and not a runtime surprise. Each of those assertions is
 *     written so that it FAILS once the vendored headers are ported to
 *     CE 1.10: that is the tripwire telling us to update the bridge.
 *
 * It is compiled with /Zp8 (natural alignment), the alignment OpenCE's
 * headers are written for.
 */
#include <stddef.h>

#include "opence_bots_types.h"
#include "opence_bots_path.h"

#include "cseries.h"
#include "math/real_math.h"
#include "objects/objects.h"
#include "objects/object_definitions.h"
#include "units/units.h"
#include "units/bipeds.h"
#include "units/unit_definitions.h"
#include "items/items.h"
#include "items/weapons.h"
#include "items/weapon_definitions.h"
#include "items/projectile_definitions.h"
#include "devices/device_definitions.h"
#include "game/game.h"
#include "game/players.h"
#include "memory/data.h"
#include "physics/collisions.h"
#include "physics/collision_bsp_definitions.h"
#include "ai/path.h"

/* ------------------------------------------------------------------ */
/* 1. The mirrors must match OpenCE's definitions exactly               */
/* ------------------------------------------------------------------ */

/* struct collision_result */
OPENCE_BOTS_STATIC_ASSERT(a_collision_result_size,
	(sizeof(struct collision_result) == sizeof(struct opence_collision_result)));
OPENCE_BOTS_STATIC_ASSERT(a_collision_result_type,
	(offsetof(struct collision_result, type) == offsetof(struct opence_collision_result, type)));
OPENCE_BOTS_STATIC_ASSERT(a_collision_result_start_location,
	(offsetof(struct collision_result, start_location) == 0x04));
OPENCE_BOTS_STATIC_ASSERT(a_collision_result_location,
	(offsetof(struct collision_result, location) == offsetof(struct opence_collision_result, leaf_index)));
OPENCE_BOTS_STATIC_ASSERT(a_collision_result_t,
	(offsetof(struct collision_result, t) == offsetof(struct opence_collision_result, t)));
OPENCE_BOTS_STATIC_ASSERT(a_collision_result_point,
	(offsetof(struct collision_result, point) == offsetof(struct opence_collision_result, point)));
OPENCE_BOTS_STATIC_ASSERT(a_collision_result_plane,
	(offsetof(struct collision_result, plane) == offsetof(struct opence_collision_result, plane)));
OPENCE_BOTS_STATIC_ASSERT(a_collision_result_material_type,
	(offsetof(struct collision_result, material_type) == offsetof(struct opence_collision_result, material_type)));
OPENCE_BOTS_STATIC_ASSERT(a_collision_result_object_index,
	(offsetof(struct collision_result, object_index) == offsetof(struct opence_collision_result, object_index)));
OPENCE_BOTS_STATIC_ASSERT(a_collision_result_surface_index,
	(offsetof(struct collision_result, surface_index) == offsetof(struct opence_collision_result, surface_index)));
OPENCE_BOTS_STATIC_ASSERT(a_collision_result_material_index,
	(offsetof(struct collision_result, material_index) == offsetof(struct opence_collision_result, material_index)));

/* struct player_action */
OPENCE_BOTS_STATIC_ASSERT(a_player_action_size,
	(sizeof(struct player_action) == sizeof(struct opence_player_action)));
OPENCE_BOTS_STATIC_ASSERT(a_player_action_control_flags,
	(offsetof(struct player_action, control_flags) == offsetof(struct opence_player_action, control_flags)));
OPENCE_BOTS_STATIC_ASSERT(a_player_action_desired_facing,
	(offsetof(struct player_action, desired_facing) == offsetof(struct opence_player_action, desired_facing_yaw)));
OPENCE_BOTS_STATIC_ASSERT(a_player_action_desired_facing_pitch,
	(offsetof(struct player_action, desired_facing) + sizeof(real) == offsetof(struct opence_player_action, desired_facing_pitch)));
OPENCE_BOTS_STATIC_ASSERT(a_player_action_throttle,
	(offsetof(struct player_action, throttle) == offsetof(struct opence_player_action, throttle_i)));
OPENCE_BOTS_STATIC_ASSERT(a_player_action_primary_trigger,
	(offsetof(struct player_action, primary_trigger) == offsetof(struct opence_player_action, primary_trigger)));
OPENCE_BOTS_STATIC_ASSERT(a_player_action_weapon,
	(offsetof(struct player_action, desired_weapon_index) == offsetof(struct opence_player_action, desired_weapon_index)));
OPENCE_BOTS_STATIC_ASSERT(a_player_action_grenade,
	(offsetof(struct player_action, desired_grenade_index) == offsetof(struct opence_player_action, desired_grenade_index)));
OPENCE_BOTS_STATIC_ASSERT(a_player_action_zoom,
	(offsetof(struct player_action, desired_zoom_level) == offsetof(struct opence_player_action, desired_zoom_level)));

/* struct network_player */
OPENCE_BOTS_STATIC_ASSERT(a_network_player_size,
	(sizeof(struct network_player) == sizeof(struct opence_network_player)));
OPENCE_BOTS_STATIC_ASSERT(a_network_player_name,
	(offsetof(struct network_player, name) == offsetof(struct opence_network_player, name)));
OPENCE_BOTS_STATIC_ASSERT(a_network_player_primary_color,
	(offsetof(struct network_player, primary_color_index) == offsetof(struct opence_network_player, primary_color_index)));
OPENCE_BOTS_STATIC_ASSERT(a_network_player_icon,
	(offsetof(struct network_player, icon_index) == offsetof(struct opence_network_player, icon_index)));
OPENCE_BOTS_STATIC_ASSERT(a_network_player_machine,
	(offsetof(struct network_player, machine_index) == offsetof(struct opence_network_player, machine_index)));
OPENCE_BOTS_STATIC_ASSERT(a_network_player_controller,
	(offsetof(struct network_player, controller_index) == offsetof(struct opence_network_player, controller_index)));
OPENCE_BOTS_STATIC_ASSERT(a_network_player_team,
	(offsetof(struct network_player, team_index) == offsetof(struct opence_network_player, team_index)));
OPENCE_BOTS_STATIC_ASSERT(a_network_player_list,
	(offsetof(struct network_player, player_list_index) == offsetof(struct opence_network_player, player_list_index)));

/* struct object_iterator */
OPENCE_BOTS_STATIC_ASSERT(a_object_iterator_size,
	(sizeof(struct object_iterator) == sizeof(struct opence_object_iterator)));
OPENCE_BOTS_STATIC_ASSERT(a_object_iterator_type_flags,
	(offsetof(struct object_iterator, type_flags) == offsetof(struct opence_object_iterator, type_flags)));
OPENCE_BOTS_STATIC_ASSERT(a_object_iterator_flags,
	(offsetof(struct object_iterator, flags) == offsetof(struct opence_object_iterator, flags)));
OPENCE_BOTS_STATIC_ASSERT(a_object_iterator_absolute_index,
	(offsetof(struct object_iterator, absolute_index) == offsetof(struct opence_object_iterator, absolute_index)));
OPENCE_BOTS_STATIC_ASSERT(a_object_iterator_index,
	(offsetof(struct object_iterator, index) == offsetof(struct opence_object_iterator, index)));
OPENCE_BOTS_STATIC_ASSERT(a_object_iterator_signature,
	(offsetof(struct object_iterator, signature) == offsetof(struct opence_object_iterator, signature)));

/* struct data_iterator */
OPENCE_BOTS_STATIC_ASSERT(a_data_iterator_size,
	(sizeof(struct data_iterator) == sizeof(struct opence_data_iterator)));
OPENCE_BOTS_STATIC_ASSERT(a_data_iterator_data,
	(offsetof(struct data_iterator, data) == offsetof(struct opence_data_iterator, data)));
OPENCE_BOTS_STATIC_ASSERT(a_data_iterator_absolute_index,
	(offsetof(struct data_iterator, absolute_index) == offsetof(struct opence_data_iterator, absolute_index)));
OPENCE_BOTS_STATIC_ASSERT(a_data_iterator_datum_index,
	(offsetof(struct data_iterator, datum_index) == offsetof(struct opence_data_iterator, datum_index)));
OPENCE_BOTS_STATIC_ASSERT(a_data_iterator_signature,
	(offsetof(struct data_iterator, signature) == offsetof(struct opence_data_iterator, signature)));

/* ------------------------------------------------------------------ */
/* 1b. The runtime datum mirrors must match OpenCE's headers            */
/*                                                                     */
/* The bridge never casts a CE 1.10 datum to an OpenCE one: it fills    */
/* these mirrors field by field. If any of them drifts from OpenCE's   */
/* headers, this file stops compiling here, not at runtime.            */
/* ------------------------------------------------------------------ */

/* The offsets are the ones OpenCE's own headers give these fields (see
   opence_bots_layout_audit.c's sibling assertions above for the ones that
   share a name). */
#define A_MIRROR(name, mirror, field, expected) \
	OPENCE_BOTS_STATIC_ASSERT(name, (offsetof(struct mirror, field) == (expected)))

/* struct object_datum */
A_MIRROR(a_object_datum_definition_index, opence_object_datum, definition_index, 0x000);
A_MIRROR(a_object_datum_flags, opence_object_datum, flags, 0x004);
A_MIRROR(a_object_datum_magic_number, opence_object_datum, magic_number, 0x008);
A_MIRROR(a_object_datum_position, opence_object_datum, position, 0x00C);
A_MIRROR(a_object_datum_translational_velocity, opence_object_datum, translational_velocity, 0x018);
A_MIRROR(a_object_datum_forward, opence_object_datum, forward, 0x024);
A_MIRROR(a_object_datum_up, opence_object_datum, up, 0x030);
A_MIRROR(a_object_datum_angular_velocity, opence_object_datum, angular_velocity, 0x03C);
A_MIRROR(a_object_datum_bounding_sphere_center, opence_object_datum, bounding_sphere_center, 0x050);
A_MIRROR(a_object_datum_bounding_sphere_radius, opence_object_datum, bounding_sphere_radius, 0x05C);
A_MIRROR(a_object_datum_scale, opence_object_datum, scale, 0x060);
A_MIRROR(a_object_datum_type, opence_object_datum, type, 0x064);
A_MIRROR(a_object_datum_owner_team_index, opence_object_datum, owner_team_index, 0x068);
A_MIRROR(a_object_datum_name_index, opence_object_datum, name_index, 0x06A);
A_MIRROR(a_object_datum_idle_ticks, opence_object_datum, idle_ticks, 0x06C);
A_MIRROR(a_object_datum_owner_player_index, opence_object_datum, owner_player_index, 0x070);
A_MIRROR(a_object_datum_owner_object_index, opence_object_datum, owner_object_index, 0x074);
A_MIRROR(a_object_datum_maximum_body_vitality, opence_object_datum, maximum_body_vitality, 0x088);
A_MIRROR(a_object_datum_maximum_shield_vitality, opence_object_datum, maximum_shield_vitality, 0x08C);
A_MIRROR(a_object_datum_body_vitality, opence_object_datum, body_vitality, 0x090);
A_MIRROR(a_object_datum_shield_vitality, opence_object_datum, shield_vitality, 0x094);
A_MIRROR(a_object_datum_damage_flags, opence_object_datum, damage_flags, 0x0B6);
A_MIRROR(a_object_datum_parent_object_index, opence_object_datum, parent_object_index, 0x0CC);

/* struct unit_datum */
OPENCE_BOTS_STATIC_ASSERT(a_unit_datum_size,
	(sizeof(struct opence_unit_datum) == sizeof(struct unit_datum)));
A_MIRROR(a_unit_datum_flags, opence_unit_datum, flags, 0x1B4);
A_MIRROR(a_unit_datum_player_index, opence_unit_datum, player_index, 0x1C8);
A_MIRROR(a_unit_datum_current_weapon_index, opence_unit_datum, current_weapon_index, 0x2A2);
A_MIRROR(a_unit_datum_weapon_object_indices, opence_unit_datum, weapon_object_indices, 0x2A8);
A_MIRROR(a_unit_datum_current_grenade_index, opence_unit_datum, current_grenade_index, 0x2CC);
A_MIRROR(a_unit_datum_grenade_counts, opence_unit_datum, grenade_counts, 0x2CE);
A_MIRROR(a_unit_datum_current_zoom_level, opence_unit_datum, current_zoom_level, 0x2D0);
A_MIRROR(a_unit_datum_active_camouflage, opence_unit_datum, active_camouflage, 0x32C);

/* struct biped_datum */
OPENCE_BOTS_STATIC_ASSERT(a_biped_datum_size,
	(sizeof(struct opence_biped_datum) == sizeof(struct biped_datum)));
A_MIRROR(a_biped_datum_support_surface_index, opence_biped_datum, support_surface_index, 0x430);

/* struct item_datum */
OPENCE_BOTS_STATIC_ASSERT(a_item_datum_size,
	(sizeof(struct opence_item_datum) == sizeof(struct item_datum)));
A_MIRROR(a_item_datum_flags, opence_item_datum, flags, 0x1A4);
A_MIRROR(a_item_datum_ignore_object_index, opence_item_datum, ignore_object_index, 0x1B0);
A_MIRROR(a_item_datum_item_on_rest_object_index, opence_item_datum, item_on_rest_object_index, 0x1B8);

/* struct weapon_datum: the mirror's flat fields stand for the nested ones */
OPENCE_BOTS_STATIC_ASSERT(a_weapon_datum_size,
	(sizeof(struct opence_weapon_datum) == sizeof(struct weapon_datum)));
OPENCE_BOTS_STATIC_ASSERT(a_weapon_datum_flags,
	(offsetof(struct opence_weapon_datum, flags) == offsetof(struct weapon_datum, weapon.flags)));
OPENCE_BOTS_STATIC_ASSERT(a_weapon_datum_trigger0_error,
	(offsetof(struct opence_weapon_datum, trigger0_error) ==
		offsetof(struct weapon_datum, weapon.triggers) + offsetof(struct weapon_trigger, error)));
OPENCE_BOTS_STATIC_ASSERT(a_weapon_datum_magazine0_rounds_loaded,
	(offsetof(struct opence_weapon_datum, magazine0_rounds_loaded) ==
		offsetof(struct weapon_datum, weapon.magazines) + offsetof(struct weapon_magazine, rounds_loaded)));
OPENCE_BOTS_STATIC_ASSERT(a_weapon_datum_magazine0_rounds_total,
	(offsetof(struct opence_weapon_datum, magazine0_rounds_total) ==
		offsetof(struct weapon_datum, weapon.magazines) + offsetof(struct weapon_magazine, rounds_total)));

/* struct player_datum and its statistics */
OPENCE_BOTS_STATIC_ASSERT(a_player_datum_size,
	(sizeof(struct opence_player_datum) == sizeof(struct player_datum)));
A_MIRROR(a_player_datum_local_player_index, opence_player_datum, local_player_index, 0x002);
A_MIRROR(a_player_datum_name, opence_player_datum, name, 0x004);
A_MIRROR(a_player_datum_team_index, opence_player_datum, team_index, 0x020);
A_MIRROR(a_player_datum_action_object_index, opence_player_datum, action_object_index, 0x024);
A_MIRROR(a_player_datum_action_result, opence_player_datum, action_result, 0x028);
A_MIRROR(a_player_datum_unit_index, opence_player_datum, unit_index, 0x034);
A_MIRROR(a_player_datum_network_player_data, opence_player_datum, network_player_name, 0x048);
A_MIRROR(a_player_datum_network_player_machine_index,
	opence_player_datum, network_player_machine_index, 0x064);
A_MIRROR(a_player_datum_statistics, opence_player_datum, statistics, 0x08C);
A_MIRROR(a_player_datum_statistics_kills, opence_player_datum, statistics.kills, 0x098);
A_MIRROR(a_player_datum_statistics_deaths, opence_player_datum, statistics.deaths, 0x0AA);
A_MIRROR(a_game_statistics_kills, opence_game_statistics, kills, 0x00C);
A_MIRROR(a_game_statistics_deaths, opence_game_statistics, deaths, 0x01E);

/* struct object_iterator */
A_MIRROR(a_object_iterator_type_flags, opence_object_iterator, type_flags, 0x00);
A_MIRROR(a_object_iterator_flags, opence_object_iterator, flags, 0x04);
A_MIRROR(a_object_iterator_absolute_index, opence_object_iterator, absolute_index, 0x06);
A_MIRROR(a_object_iterator_index, opence_object_iterator, index, 0x08);
A_MIRROR(a_object_iterator_signature, opence_object_iterator, signature, 0x0C);

/* ------------------------------------------------------------------ */
/* 1c. The tag definition buffers                                        */
/*                                                                     */
/* opence_bots_tags.cpp builds these at OpenCE's offsets, so every     */
/* constant it writes at is pinned here against the vendored headers.  */
/* ------------------------------------------------------------------ */

/* struct tag_reference (the datum index is at +0x0C) */
OPENCE_BOTS_STATIC_ASSERT(a_tag_reference_index,
	(offsetof(struct tag_reference, index) == 0x0C));

/* struct weapon_definition */
OPENCE_BOTS_STATIC_ASSERT(a_weapon_definition_size,
	(sizeof(struct weapon_definition) == 0x508));
OPENCE_BOTS_STATIC_ASSERT(a_weapon_definition_zoom_level_count,
	(offsetof(struct weapon_definition, weapon.zoom_level_count) == 0x3DA));
OPENCE_BOTS_STATIC_ASSERT(a_weapon_definition_magazines,
	(offsetof(struct weapon_definition, weapon.magazines) == 0x4F0));
OPENCE_BOTS_STATIC_ASSERT(a_weapon_definition_triggers,
	(offsetof(struct weapon_definition, weapon.triggers) == 0x4FC));
OPENCE_BOTS_STATIC_ASSERT(a_weapon_magazine_definition_size,
	(sizeof(struct weapon_magazine_definition) == 0x70));
OPENCE_BOTS_STATIC_ASSERT(a_weapon_magazine_rounds_loaded_maximum,
	(offsetof(struct weapon_magazine_definition, rounds_loaded_maximum) == 0x00A));
OPENCE_BOTS_STATIC_ASSERT(a_weapon_trigger_definition_size,
	(sizeof(struct weapon_trigger_definition) == 0x114));
OPENCE_BOTS_STATIC_ASSERT(a_weapon_trigger_flags,
	(offsetof(struct weapon_trigger_definition, flags) == 0x000));
OPENCE_BOTS_STATIC_ASSERT(a_weapon_trigger_initial_rate_of_fire,
	(offsetof(struct weapon_trigger_definition, initial_rate_of_fire) == 0x004));
OPENCE_BOTS_STATIC_ASSERT(a_weapon_trigger_charging_time,
	(offsetof(struct weapon_trigger_definition, charging_time) == 0x048));
OPENCE_BOTS_STATIC_ASSERT(a_weapon_trigger_error_upper,
	(offsetof(struct weapon_trigger_definition, projectile_error_angle_upper_bound) == 0x080));
OPENCE_BOTS_STATIC_ASSERT(a_weapon_trigger_error_lower,
	(offsetof(struct weapon_trigger_definition, projectile_error_angle_lower_bound) == 0x07C));
OPENCE_BOTS_STATIC_ASSERT(a_weapon_trigger_projectile,
	(offsetof(struct weapon_trigger_definition, projectile) == 0x094));

/* struct projectile_definition */
OPENCE_BOTS_STATIC_ASSERT(a_projectile_definition_size,
	(sizeof(struct projectile_definition) == 0x24C));
OPENCE_BOTS_STATIC_ASSERT(a_projectile_initial_velocity,
	(offsetof(struct projectile_definition, projectile.initial_velocity) == 0x1E4));
OPENCE_BOTS_STATIC_ASSERT(a_projectile_final_velocity,
	(offsetof(struct projectile_definition, projectile.final_velocity) == 0x1E8));

/* struct object_definition (the collision model is a tag_reference) */
OPENCE_BOTS_STATIC_ASSERT(a_object_definition_size,
	(sizeof(struct object_definition) == 0x17C));
OPENCE_BOTS_STATIC_ASSERT(a_object_definition_collision_model,
	(offsetof(struct object_definition, object.collision_model) == 0x070));

/* struct machine_definition */
OPENCE_BOTS_STATIC_ASSERT(a_machine_definition_size,
	(sizeof(struct machine_definition) == 0x324));
OPENCE_BOTS_STATIC_ASSERT(a_machine_definition_flags,
	(offsetof(struct machine_definition, machine.flags) == 0x292));

/* struct unit_definition */
OPENCE_BOTS_STATIC_ASSERT(a_unit_definition_size,
	(sizeof(struct unit_definition) == 0x2F0));
OPENCE_BOTS_STATIC_ASSERT(a_unit_definition_grenade_velocity,
	(offsetof(struct unit_definition, unit.grenade_velocity) == 0x2C0));

/* ------------------------------------------------------------------ */
/* 2. The pathfinding boundary                                          */
/*                                                                     */
/* The pathfinding crosses the boundary in neutral structures (the    */
/* ones of opence_bots_path.h), which are filled field by field on    */
/* one side and copied field by field on the other. They must be     */
/* laid out exactly as OpenCE's own structures are, and the path      */
/* state the OpenCE side writes must be at the offsets OpenCE's path */
/* code reads them at.                                                */
/* ------------------------------------------------------------------ */

/* struct collision_surface (the map's collision BSP) */
OPENCE_BOTS_STATIC_ASSERT(a_bsp_surface_size,
	(sizeof(struct opence_bots_bsp_surface) == sizeof(struct collision_surface)));
OPENCE_BOTS_STATIC_ASSERT(a_bsp_surface_plane_designator,
	(offsetof(struct opence_bots_bsp_surface, plane_designator) == offsetof(struct collision_surface, plane_designator)));
OPENCE_BOTS_STATIC_ASSERT(a_bsp_surface_first_edge_index,
	(offsetof(struct opence_bots_bsp_surface, first_edge_index) == offsetof(struct collision_surface, first_edge_index)));
OPENCE_BOTS_STATIC_ASSERT(a_bsp_surface_flags,
	(offsetof(struct opence_bots_bsp_surface, flags) == offsetof(struct collision_surface, flags)));
OPENCE_BOTS_STATIC_ASSERT(a_bsp_surface_breakable_surface_index,
	(offsetof(struct opence_bots_bsp_surface, breakable_surface_index) == offsetof(struct collision_surface, breakable_surface_index)));
OPENCE_BOTS_STATIC_ASSERT(a_bsp_surface_material_index,
	(offsetof(struct opence_bots_bsp_surface, material_index) == offsetof(struct collision_surface, material_index)));

/* struct collision_edge */
OPENCE_BOTS_STATIC_ASSERT(a_bsp_edge_size,
	(sizeof(struct opence_bots_bsp_edge) == sizeof(struct collision_edge)));
OPENCE_BOTS_STATIC_ASSERT(a_bsp_edge_vertex_indices,
	(offsetof(struct opence_bots_bsp_edge, vertex_indices) == offsetof(struct collision_edge, vertex_indices)));
OPENCE_BOTS_STATIC_ASSERT(a_bsp_edge_edge_indices,
	(offsetof(struct opence_bots_bsp_edge, edge_indices) == offsetof(struct collision_edge, edge_indices)));
OPENCE_BOTS_STATIC_ASSERT(a_bsp_edge_surface_indices,
	(offsetof(struct opence_bots_bsp_edge, surface_indices) == offsetof(struct collision_edge, surface_indices)));

/* struct collision_vertex */
OPENCE_BOTS_STATIC_ASSERT(a_bsp_vertex_size,
	(sizeof(struct opence_bots_bsp_vertex) == sizeof(struct collision_vertex)));
OPENCE_BOTS_STATIC_ASSERT(a_bsp_vertex_point,
	(offsetof(struct opence_bots_bsp_vertex, point) == offsetof(struct collision_vertex, point)));
OPENCE_BOTS_STATIC_ASSERT(a_bsp_vertex_first_edge_index,
	(offsetof(struct opence_bots_bsp_vertex, first_edge_index) == offsetof(struct collision_vertex, first_edge_index)));

/* struct path_step (a step of a path) */
OPENCE_BOTS_STATIC_ASSERT(a_path_step_size,
	(sizeof(struct opence_bots_path_step) == sizeof(struct path_step)));
OPENCE_BOTS_STATIC_ASSERT(a_path_step_surface_index,
	(offsetof(struct opence_bots_path_step, surface_index) == offsetof(struct path_step, surface_index)));
OPENCE_BOTS_STATIC_ASSERT(a_path_step_point,
	(offsetof(struct opence_bots_path_step, point) == offsetof(struct path_step, point)));

/* struct path_state: the offsets the OpenCE side writes the search's
   answer at (the nodes of the path, the hash table they are found by,
   the node the search came as close as it could) */
OPENCE_BOTS_STATIC_ASSERT(a_path_state_destination_valid,
	(offsetof(struct path_state, destination_valid) == 0x4C));
OPENCE_BOTS_STATIC_ASSERT(a_path_state_destination,
	(offsetof(struct path_state, destination) == 0x50));
OPENCE_BOTS_STATIC_ASSERT(a_path_state_structure,
	(offsetof(struct path_state, structure) == 0x64));
OPENCE_BOTS_STATIC_ASSERT(a_path_state_closest_node_index,
	(offsetof(struct path_state, closest_node_index) == 0x68));
OPENCE_BOTS_STATIC_ASSERT(a_path_state_node_count,
	(offsetof(struct path_state, node_count) == 0x80));
OPENCE_BOTS_STATIC_ASSERT(a_path_state_node_list,
	(offsetof(struct path_state, node_list) == 0x84));
OPENCE_BOTS_STATIC_ASSERT(a_path_state_hash_table,
	(offsetof(struct path_state, hash_table) == 0x1208A));

/* the sizes the search and the smoothing rely on */
OPENCE_BOTS_STATIC_ASSERT(a_path_input_size,
	(sizeof(struct path_input) == 0x48));
OPENCE_BOTS_STATIC_ASSERT(a_path_node_size,
	(sizeof(struct path_node) == 0x44));
OPENCE_BOTS_STATIC_ASSERT(a_path_state_size,
	(sizeof(struct path_state) == 0x1408C));
OPENCE_BOTS_STATIC_ASSERT(a_path_result_steps,
	(offsetof(struct path_result, steps) + MAXIMUM_SMOOTHED_PATH_STEPS * sizeof(struct path_step) == sizeof(struct path_result)));
OPENCE_BOTS_STATIC_ASSERT(a_path_node_list_size,
	(offsetof(struct path_state, node_list) + PATH_NODE_LIST_SIZE * sizeof(struct path_node) == offsetof(struct path_state, heap_count)));

/* the flags the walkability of a surface is written in */
OPENCE_BOTS_STATIC_ASSERT(a_pathfinding_surface_walkable_bit,
	(opence_bots_pathfinding_surface_walkable_bit == 6));
OPENCE_BOTS_STATIC_ASSERT(a_pathfinding_surface_breakable_bit,
	(opence_bots_pathfinding_surface_breakable_bit == 7));

/* ------------------------------------------------------------------ */
/* 3. The Halo CE 1.10 gap                                              */
/*                                                                     */
/* OpenCE is a re-implementation of the engine with its own runtime    */
/* layout. Halo CE 1.10 (the retail data OpenSauce talks to) inserts a */
/* 0x50 byte network delta block in the object datum and a 0x12C byte */
/* tail in the player datum, so OpenCE's and CE 1.10's offsets differ: */
/*                                                                     */
/*   object_datum.object.position : OpenCE 0x0C | CE 1.10 0x5C        */
/*   player_datum.statistics      : OpenCE 0x8C | CE 1.10 0x90        */
/*                                                                     */
/* The bots DO read live engine state: opence_bots_runtime.cpp fills   */
/* OpenCE-layout mirrors field by field instead of casting a CE datum  */
/* to an OpenCE one. These assertions fail the moment someone ports   */
/* the vendored headers to CE 1.10: the mirrors would then be the      */
/* wrong shape and the runtime translation would have to be removed.   */
/* ------------------------------------------------------------------ */
OPENCE_BOTS_STATIC_ASSERT(a_object_datum_is_not_ce110,
	(offsetof(struct object_datum, object.position) != 0x5C));
OPENCE_BOTS_STATIC_ASSERT(a_object_datum_size_is_not_ce110,
	(sizeof(struct object_datum) != 0x1F4));
OPENCE_BOTS_STATIC_ASSERT(a_player_datum_size_is_not_ce110,
	(sizeof(struct player_datum) != 0x200));
