/*
 * OpenCE bots -> OpenSauce: C++ <-> Lua 5.4.6 bridge (§156).
 *
 * Registers the global table `opence` beside the existing `bots` table and
 * implements the 3D volumetric sensor. Protected files (donor/net/ballistics)
 * are not touched; the campaign controller only calls SensorTick/ApplyNavGoal.
 */
#include "Common/Precompile.hpp"

#include <blamlib/Halo1/cache/cache_files_globals.hpp>
#include <blamlib/Halo1/game/game_time.hpp>
#include <blamlib/Halo1/game/players.hpp>
#include <blamlib/Halo1/game/player_structures.hpp>
#include <blamlib/Halo1/memory/data.hpp>
#include <blamlib/Halo1/objects/object_structures.hpp>
#include <blamlib/Halo1/objects/objects.hpp>
#include <blamlib/Halo1/objects/damage.hpp>	/* §158K: object damage flags */
#include <blamlib/Halo1/tag_files/tag_groups.hpp>
#include <blamlib/Halo1/units/unit_structures.hpp>
#include <blamlib/Halo1/units/vehicle_definitions.hpp>
#include <blamlib/Halo1/units/biped_definitions.hpp>
#include <blamlib/Halo1/items/weapon_definitions.hpp>
#include <blamlib/Halo1/models/model_animation_definitions.hpp>
#include <blamlib/Halo1/scenario/scenario.hpp>
#include <blamlib/Halo1/scenario/scenario_definitions.hpp>

#include "OpenCE/bots/opence_lua_bridge.hpp"
#include "OpenCE/bots/opence_bots_map.hpp"	/* §158B: IsMapLoaded() */
#include "OpenCE/bots/opence_bots_module.hpp"	/* §158K: HuntLog() */
#include "OpenCE/bots/opence_master_window.hpp"	/* 160a Paso 2: squad script assignments */

#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

extern "C"
{
#include "OpenCE/bots/lua/lua.h"
#include "OpenCE/bots/lua/lauxlib.h"
#include "OpenCE/bots/lua/lualib.h"
}

/* opence_bots_bridge.cpp: solid-only raycast (mask 0x00000003), §147/§149 */
extern "C" unsigned char __stdcall opence_bots_raycast_surface(const float* from,
	const float* to, float* out_point, float* out_normal);
/* opence_bots_bridge.cpp: line of sight (flags 0xC2AD), §155/§158P */
extern "C" unsigned char __stdcall opence_bots_segment_clear(const float* from,
	const float* to, long ignore_object_index, long accept_object_index,
	long accept_object_index2);

namespace Yelo
{
	namespace TagGroups
	{
		/* 160a Paso 1: local overlay of s_scenario identical in layout
		   (0x5B0) but with the AI section's 7 padded tag_blocks named so the
		   encounters block can be read for the scenario catalog. */
		struct s_scenario_catalog
		{
			TAG_FIELD(tag_reference, _dont_use);
			TAG_FIELD(tag_reference, _wont_use);
			TAG_FIELD(tag_reference, _cant_use);
			TAG_TBLOCK_(skies, tag_reference);
			Enums::scenario_type type;
			TAG_FIELD(word_flags, flags);
			TAG_PAD(tag_block, 1);
			TAG_FIELD(angle, local_north);
			TAG_PAD(tag_data, 1);
			TAG_PAD(int32, 34);
			TAG_PAD(tag_block, 1 + 1);
			TAG_PAD(tag_data, 1);
			TAG_PAD(tag_block, 1);
			TAG_PAD(tag_block, 1);
			TAG_PAD(int32, 53);
			TAG_TBLOCK(object_names, scenario_object_name);
			TAG_TBLOCK(scenery, s_scenario_scenery);
			TAG_TBLOCK(scenery_palette, scenario_object_palette_entry);
			TAG_TBLOCK(bipeds, s_scenario_biped);
			TAG_TBLOCK(bipeds_palette, scenario_object_palette_entry);
			TAG_TBLOCK(vehicles, s_scenario_vehicle);
			TAG_TBLOCK(vehicles_palette, scenario_object_palette_entry);
			TAG_TBLOCK(equipment, s_scenario_equipment);
			TAG_TBLOCK(equipment_palette, scenario_object_palette_entry);
			TAG_TBLOCK(weapon, s_scenario_weapon);
			TAG_TBLOCK(weapon_palette, scenario_object_palette_entry);
			TAG_TBLOCK(device_groups, scenario_device_group);
			TAG_TBLOCK(machines, s_scenario_machine);
			TAG_TBLOCK(machines_palette, scenario_object_palette_entry);
			TAG_TBLOCK(controls, s_scenario_control);
			TAG_TBLOCK(controls_palette, scenario_object_palette_entry);
			TAG_TBLOCK(light_fixtures, s_scenario_light_fixture);
			TAG_TBLOCK(light_fixtures_palette, scenario_object_palette_entry);
			TAG_TBLOCK(sound_scenery, s_scenario_sound_scenery);
			TAG_TBLOCK(sound_scenery_palette, scenario_object_palette_entry);
			TAG_PAD(tag_block, 1 + 1);
			TAG_PAD(int32, 15);
			TAG_TBLOCK(player_starting_profiles, scenario_starting_profile);
			TAG_TBLOCK(player_starting_locations, scenario_player);
			TAG_TBLOCK(trigger_volumes, scenario_trigger_volume);
			TAG_TBLOCK(recorded_animations, recorded_animation_definition);
			TAG_TBLOCK(netgame_flags, scenario_netpoint);
			TAG_TBLOCK_(netgame_equipment, scenario_netgame_equipment);
			TAG_TBLOCK(starting_equipment, scenario_starting_equipment);
			TAG_PAD(tag_block, 1 + 1 + 1 + 1);
			TAG_PAD(int32, 9);
			TAG_PAD(tag_block, 1 + 1 + 1 + 1);
			/* the AI section, named (was one TAG_PAD(tag_block, 7)) */
			TAG_BLOCK(actor_palette, tag_block);
			TAG_BLOCK(encounters, tag_block);
			TAG_BLOCK(ai_command_lists, tag_block);
			TAG_BLOCK(ai_animation_references, tag_block);
			TAG_BLOCK(ai_script_references, tag_block);
			TAG_BLOCK(ai_recording_references, tag_block);
			TAG_BLOCK(ai_conversations, tag_block);
			TAG_FIELD(tag_data, hs_syntax_data);
			TAG_FIELD(tag_data, hs_string_data);
			TAG_TBLOCK(scripts, hs_script);
			TAG_TBLOCK(globals, hs_global_internal);
			TAG_TBLOCK(references, hs_tag_reference);
			TAG_TBLOCK(source_files, hs_source_file);
			TAG_PAD(tag_block, 1);
			TAG_PAD(tag_block, 1);
			TAG_TBLOCK(cutscene_flags, scenario_cutscene_flag);
			TAG_TBLOCK(cutscene_camera_points, scenario_cutscene_camera_point);
			TAG_TBLOCK(cutscene_titles, s_scenario_cutscene_title);
			TAG_TBLOCK(bsp_modifiers, s_scenario_bsp_modifier);
			TAG_PAD(int32, 24);
			TAG_FIELD(tag_reference, custom_object_names, 'ustr');
			TAG_FIELD(tag_reference, ingame_help_text, 'ustr');
			TAG_FIELD(tag_reference, hud_messages, 'hmt ');
			TAG_TBLOCK(structure_bsps, scenario_structure_bsp_reference);
		};
		BOOST_STATIC_ASSERT(sizeof(s_scenario_catalog) == 0x5B0);

		/* 160a Paso 1: raw encounter (0xB0) and squad (0xE8) element layouts
		   verified against OpenCE ai_scenario_definitions.h / BlamLib. */
		struct s_squad_catalog_raw
		{
			char name[32];
			byte data[0xE8 - 32];
		};
		BOOST_STATIC_ASSERT(sizeof(s_squad_catalog_raw) == 0xE8);

		struct s_encounter_catalog_raw
		{
			char name[32];
			long_flags flags;
			int16 team_index;
			int16 version;
			int16 searching;
			int16 manual_structure_reference_index;
			real respawn_delay_lower;
			real respawn_delay_upper;
			uint32 unused[18];
			uint16 pad2;
			int16 runtime_structure_reference_index;
			tag_block squads;
			tag_block platoons;
			tag_block firing_positions;
			tag_block starting_locations;
		};
		BOOST_STATIC_ASSERT(sizeof(s_encounter_catalog_raw) == 0xB0);

		struct s_firing_position_catalog_raw
		{
			real_point3d position;
			int16 group_index;
			int16 runtime_cluster_index;
			uint32 unused;
			int32 runtime_surface_index;
		};
		BOOST_STATIC_ASSERT(sizeof(s_firing_position_catalog_raw) == 0x18);
	};

	namespace OpenCE
	{
		namespace Bots
		{
			namespace LuaBridge
			{
				static const int k_maximum_bots = 16;
				static const int k_maximum_events = 64;
				static const int k_maximum_forge_objects = 128;

				struct s_goal
				{
					int set;
					float x, y, z;
					int mode;
				};
				struct s_event
				{
					int slot;
					float x, y, z;
				};
				struct s_forge_object
				{
					Yelo::datum_index handle;
					char path[128];
					float x, y, z;
					float yaw, pitch, roll;	/* §158A: Sledmine conventions (degrees) */
				};

				static s_goal g_goals[k_maximum_bots] = {};
				static s_event g_events[k_maximum_events] = {};
				static int g_event_write = 0;
				static s_forge_object g_forge[k_maximum_forge_objects] = {};
				static int g_nav_version = 0;
				static Yelo::datum_index g_last_spawn = {};
				static int g_pending_action = 0;
				static int g_jump_cooldown[k_maximum_bots] = {};
				static int g_blocked[k_maximum_bots] = {};
				static char g_map_name[128] = {0};
				static char g_forge_scripts[MAX_PATH] = {0};
				static char g_forge_presets[MAX_PATH] = {0};
				static char g_forge_core_path[MAX_PATH] = {0};
				static char g_forge_maps[MAX_PATH] = {0};

				/* ---------------------------------------------------------------- */
				/* helpers                                                           */
				/* ---------------------------------------------------------------- */

				/* §158B: no tag, object, BSP or physics call of the mod may run
				   while the engine is still loading the map (the tag index and
				   the collision BSP are not in memory yet). */
				static bool MapReady()
				{
					/* 159G: no world reads while the savegame objects load */
					return Map::IsMapLoaded() && Yelo::OpenCE::Bots::WorldReady();
				}

				const char* CurrentMapName()
				{
					auto* globals = Yelo::Cache::CacheFileGlobals();
					if(!globals || !globals->cache_header.name[0])
						return "";
					/* §157: the cache name is a path (levels\c20\c20,
					   levels\bloodgulch\bloodgulch). Scripts key their
					   nav_cache/forge_maps files by the real level name. */
					const char* name = globals->cache_header.name;
					const char* slash = strrchr(name, '\\');
					if(slash && slash[1])
						return slash + 1;
					return name;
				}

				/* 160a Paso 2: scenario catalog C++ accessors for the master
				   window (same overlay/guards as L_GetScenarioCatalog). */
				static const Yelo::TagGroups::s_scenario_catalog* CatalogScenario()
				{
					if(!MapReady())
						return nullptr;
					const Yelo::TagGroups::scenario* scenario = Yelo::Scenario::Scenario();
					if(!scenario)
						return nullptr;
					return reinterpret_cast<const Yelo::TagGroups::s_scenario_catalog*>(scenario);
				}

				static void CopyScenarioName(const char* source, char* out, int out_size)
				{
					if(!out || out_size <= 0)
						return;
					char temp[33];
					memcpy(temp, source, 32);
					temp[32] = 0;
					strncpy_s(out, static_cast<size_t>(out_size), temp, _TRUNCATE);
				}

				static const Yelo::TagGroups::s_encounter_catalog_raw* CatalogEncounter(int index)
				{
					const auto* cat = CatalogScenario();
					if(!cat)
						return nullptr;
					const auto& block = cat->encounters;
					if(index < 0 || block.count <= 0 || !block.address ||
					   IsBadReadPtr(block.address, sizeof(Yelo::TagGroups::s_encounter_catalog_raw) *
					       block.count))
						return nullptr;
					if(index >= block.count || index >= 64)
						return nullptr;
					return reinterpret_cast<const Yelo::TagGroups::s_encounter_catalog_raw*>(
						block.address) + index;
				}

				int ScenarioCatalogEncounterCount()
				{
					const auto* cat = CatalogScenario();
					if(!cat || cat->encounters.count <= 0 || !cat->encounters.address)
						return 0;
					int count = cat->encounters.count;
					return count > 64 ? 64 : count;
				}

				bool ScenarioCatalogEncounter(int index, char* name, int name_size,
				                              int* squad_count)
				{
					const auto* enc = CatalogEncounter(index);
					if(!enc)
						return false;
					CopyScenarioName(enc->name, name, name_size);
					if(squad_count)
						*squad_count = enc->squads.count > 0 && enc->squads.address &&
							!IsBadReadPtr(enc->squads.address,
							    sizeof(Yelo::TagGroups::s_squad_catalog_raw) * enc->squads.count)
							? enc->squads.count : 0;
					return true;
				}

				bool ScenarioCatalogSquad(int encounter_index, int squad_index,
				                          char* name, int name_size)
				{
					const auto* enc = CatalogEncounter(encounter_index);
					if(!enc || enc->squads.count <= 0 || !enc->squads.address ||
					   squad_index < 0 || squad_index >= enc->squads.count ||
					   IsBadReadPtr(enc->squads.address,
					       sizeof(Yelo::TagGroups::s_squad_catalog_raw) * enc->squads.count))
						return false;
					const auto* squads = reinterpret_cast<
						const Yelo::TagGroups::s_squad_catalog_raw*>(enc->squads.address);
					CopyScenarioName(squads[squad_index].name, name, name_size);
					return true;
				}

				/* 160b: normalise the engine's encounter/squad indices to the
				   0-based indices used by the scenario catalog. The retail
				   unit datum stores them 1-based on some builds. */
				static void NormalizeEncounterSquad(int raw_encounter, int raw_squad,
					int* out_encounter, int* out_squad)
				{
					*out_encounter = -1;
					*out_squad = -1;
					const int total = ScenarioCatalogEncounterCount();
					int encounter = raw_encounter;
					if(encounter < 0 || encounter >= total)
						encounter = raw_encounter - 1;
					if(encounter < 0 || encounter >= total)
						return;
					char name[33] = {0};
					int squad_count = 0;
					if(!ScenarioCatalogEncounter(encounter, name, sizeof(name), &squad_count))
						return;
					int squad = raw_squad;
					if(squad < 0 || squad >= squad_count)
						squad = raw_squad - 1;
					if(squad < 0 || squad >= squad_count)
						return;
					*out_encounter = encounter;
					*out_squad = squad;
				}

				int ScenarioCatalogObjectNameCount()
				{
					const auto* cat = CatalogScenario();
					if(!cat || cat->object_names.Count <= 0 || !cat->object_names.Definitions ||
					   IsBadReadPtr(cat->object_names.Definitions,
					       sizeof(Yelo::TagGroups::scenario_object_name) *
					       cat->object_names.Count))
						return 0;
					int count = cat->object_names.Count;
					return count > 512 ? 512 : count;
				}

				bool ScenarioCatalogObjectName(int index, char* name, int name_size,
				                               int* object_type, const char** kind)
				{
					const auto* cat = CatalogScenario();
					if(!cat || index < 0 || index >= ScenarioCatalogObjectNameCount())
						return false;
					const auto& entry = cat->object_names.Definitions[index];
					CopyScenarioName(entry.name, name, name_size);
					if(object_type)
						*object_type = static_cast<int>(entry.object_type);
					if(kind)
					{
						const char* k = "other";
						switch(entry.object_type)
						{
						case 0: k = "biped"; break;
						case 1: k = "vehicle"; break;
						case 2: k = "weapon"; break;
						case 3: k = "equipment"; break;
						case 6: k = "scenery"; break;
						case 7: k = "machine"; break;
						default: break;
						}
						*kind = k;
					}
					return true;
				}

				int ScenarioCatalogScriptCount()
				{
					const auto* cat = CatalogScenario();
					if(!cat || cat->scripts.Count <= 0 || !cat->scripts.Definitions)
						return 0;
					if(IsBadReadPtr(cat->scripts.Definitions,
					    sizeof(Yelo::TagGroups::hs_script) * cat->scripts.Count))
						return 0;
					int count = cat->scripts.Count;
					return count > 256 ? 256 : count;
				}

				bool ScenarioCatalogScriptName(int index, char* name, int name_size)
				{
					const auto* cat = CatalogScenario();
					if(!cat || index < 0 || index >= ScenarioCatalogScriptCount())
						return false;
					CopyScenarioName(cat->scripts.Definitions[index].name, name, name_size);
					return true;
				}

				unsigned long ScenarioCatalogEncounterFlags(int index)
				{
					const auto* enc = CatalogEncounter(index);
					return enc ? static_cast<unsigned long>(enc->flags) : 0UL;
				}

				bool ScenarioCatalogEncounter3D(int index)
				{
					return (ScenarioCatalogEncounterFlags(index) & (1UL << 5)) != 0;
				}

				int ScenarioCatalogFiringPositionCount(int encounter_index)
				{
					const auto* enc = CatalogEncounter(encounter_index);
					if(!enc || enc->firing_positions.count <= 0 || !enc->firing_positions.address)
						return 0;
					if(IsBadReadPtr(enc->firing_positions.address,
					    sizeof(Yelo::TagGroups::s_firing_position) * enc->firing_positions.count))
						return 0;
					int count = enc->firing_positions.count;
					return count > 256 ? 256 : count;
				}

				bool ScenarioCatalogFiringPosition(int encounter_index, int firing_index,
				                                   float* x, float* y, float* z,
				                                   int* group_index, int* cluster_index,
				                                   int* surface_index)
				{
					const auto* enc = CatalogEncounter(encounter_index);
					if(!enc || firing_index < 0 || firing_index >= ScenarioCatalogFiringPositionCount(encounter_index))
						return false;
					const byte* fp = reinterpret_cast<const byte*>(enc->firing_positions.address) +
						static_cast<size_t>(firing_index) * 0x18;
					const auto* point = reinterpret_cast<const Yelo::real_point3d*>(fp);
					if(x) *x = point->x;
					if(y) *y = point->y;
					if(z) *z = point->z;
					const int group = static_cast<int>(*reinterpret_cast<const short*>(fp + 0x0C));
					if(group_index) *group_index = group;
					if(cluster_index) *cluster_index = static_cast<int>(*reinterpret_cast<const short*>(fp + 0x0E));
					if(surface_index) *surface_index = static_cast<int>(*reinterpret_cast<const long*>(fp + 0x14));
					return group >= 0 && group < 26;
				}

				unsigned long ScenarioCatalogSquadFlags(int encounter_index, int squad_index)
				{
					const auto* enc = CatalogEncounter(encounter_index);
					if(!enc || enc->squads.count <= 0 || !enc->squads.address ||
					   squad_index < 0 || squad_index >= enc->squads.count ||
					   IsBadReadPtr(enc->squads.address,
					       sizeof(Yelo::TagGroups::s_squad_catalog_raw) * enc->squads.count))
						return 0UL;
					const auto* squads = reinterpret_cast<const Yelo::TagGroups::s_squad_catalog_raw*>(
						enc->squads.address);
					const byte* flags = reinterpret_cast<const byte*>(squads[squad_index].data) + 0x28;
					return *reinterpret_cast<const unsigned long*>(flags);
				}

				int ScenarioCatalogSquadGroupCount(int encounter_index, int squad_index)
				{
					const auto* enc = CatalogEncounter(encounter_index);
					if(!enc || enc->squads.count <= 0 || !enc->squads.address ||
					   squad_index < 0 || squad_index >= enc->squads.count ||
					   IsBadReadPtr(enc->squads.address,
					       sizeof(Yelo::TagGroups::s_squad_catalog_raw) * enc->squads.count))
						return 0;
					const auto* squads = reinterpret_cast<const Yelo::TagGroups::s_squad_catalog_raw*>(
						enc->squads.address);
					const byte* groups = reinterpret_cast<const byte*>(squads[squad_index].data) + 0x54;
					int count = 0;
					for(int i = 0; i < 8; i++)
					{
						const unsigned long mask = *reinterpret_cast<const unsigned long*>(groups + i * 4);
						if(mask)
							count++;
					}
					return count;
				}

				unsigned long ScenarioCatalogSquadFiringGroup(int encounter_index,
				                                             int squad_index, int group_index)
				{
					const auto* enc = CatalogEncounter(encounter_index);
					if(!enc || enc->squads.count <= 0 || !enc->squads.address ||
					   squad_index < 0 || squad_index >= enc->squads.count || group_index < 0 ||
					   group_index >= 8 ||
					   IsBadReadPtr(enc->squads.address,
					       sizeof(Yelo::TagGroups::s_squad_catalog_raw) * enc->squads.count))
						return 0UL;
					const auto* squads = reinterpret_cast<const Yelo::TagGroups::s_squad_catalog_raw*>(
						enc->squads.address);
					const byte* groups = reinterpret_cast<const byte*>(squads[squad_index].data) + 0x54;
					return *reinterpret_cast<const unsigned long*>(groups + group_index * 4);
				}

				int ScenarioCatalogCommandListCount()
				{
					const auto* cat = CatalogScenario();
					if(!cat || cat->ai_command_lists.count <= 0 || !cat->ai_command_lists.address)
						return 0;
					if(IsBadReadPtr(cat->ai_command_lists.address, 0x60 * cat->ai_command_lists.count))
						return 0;
					int count = cat->ai_command_lists.count;
					return count > 256 ? 256 : count;
				}

				bool ScenarioCatalogCommandListName(int index, char* name, int name_size)
				{
					const auto* cat = CatalogScenario();
					if(!cat || index < 0 || index >= ScenarioCatalogCommandListCount())
						return false;
					const byte* list = reinterpret_cast<const byte*>(cat->ai_command_lists.address) +
						static_cast<size_t>(index) * 0x60;
					CopyScenarioName(reinterpret_cast<const char*>(list), name, name_size);
					return true;
				}

				bool ScenarioCatalogCommandListInfo(int index, int* flags,
				                                    int* command_count, int* point_count)
				{
					const auto* cat = CatalogScenario();
					if(!cat || index < 0 || index >= ScenarioCatalogCommandListCount())
						return false;
					const byte* list = reinterpret_cast<const byte*>(cat->ai_command_lists.address) +
						static_cast<size_t>(index) * 0x60;
					if(flags) *flags = static_cast<int>(*reinterpret_cast<const unsigned long*>(list + 0x20));
					const Yelo::tag_block* commands = reinterpret_cast<const Yelo::tag_block*>(list + 0x30);
					const Yelo::tag_block* points = reinterpret_cast<const Yelo::tag_block*>(list + 0x3C);
					if(command_count) *command_count = commands->count;
					if(point_count) *point_count = points->count;
					return true;
				}

				bool IsVehicleAiFlying(unsigned long unit_handle)
				{
					if(!MapReady())
						return false;
					Yelo::datum_index index;
					index = unit_handle;
					auto* unit = Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(index);
					if(!unit || unit->object.definition_index.IsNull())
						return false;
					auto* instances = Yelo::TagGroups::Instances();
					auto* tag_index = Yelo::TagGroups::Index();
					const int definition_index = unit->object.definition_index.index;
					if(!instances || !tag_index || definition_index < 0 ||
					   definition_index >= tag_index->count)
						return false;
					if(instances[definition_index].group_tag != Yelo::TagGroups::s_vehicle_definition::k_group_tag)
						return false;
					auto* definition = Yelo::blam::tag_get<Yelo::TagGroups::s_vehicle_definition>(
						unit->object.definition_index);
					if(!definition)
						return false;
					const unsigned long flags =
						*reinterpret_cast<const unsigned long*>(&definition->vehicle.flags);
					return (flags & (1UL << 12)) != 0;	/* _vehicle_ai_driver_flying_bit */
				}

				/* §157: the human unit is never a sensor target */
				static unsigned long LocalUnitHandle()
				{
					auto& players = Yelo::Players::Players();
					for(int32 i = 0; i < players.Header.max_datum; i++)
					{
						const auto& player = players.Datums()[i];
						if(player.GetHeader() && player.local_player_index >= 0)
							return player.slave_unit_index.handle;
					}
					return 0;
				}

				static bool IsBotUnit(unsigned long handle, const Yelo::Objects::s_unit_datum* unit)
				{
					if(!handle || handle == LocalUnitHandle())
						return false;
					if(!unit->object.player_index.IsNull())
					{
						auto& players = Yelo::Players::Players();
						const int32 index = unit->object.player_index.index;
						if(index >= 0 && index < players.Header.max_datum)
						{
							const auto& player = players.Datums()[index];
							if(player.GetHeader() && player.local_player_index >= 0)
								return false;	/* the human's own unit */
							return true;		/* a player datum of a bot */
						}
					}
					/* campaign fallback units (no player datum): controllable
					   and explicitly registered by the module's bot loop */
					return (unit->unit.flags & (1UL << 6)) != 0;
				}

				static Yelo::Objects::s_object_data* ObjectOf(unsigned long handle)
				{
					if(!handle)
						return nullptr;
					Yelo::datum_index index;
					index = handle;
					auto& headers = Yelo::Objects::ObjectHeader();
					if(index.index < 0 || index.index >= headers.Header.max_datum)
						return nullptr;
					const auto& header = headers.Datums()[index.index];
					if(!header.GetHeader() ||
					   static_cast<unsigned short>(header.GetHeader()) !=
					   static_cast<unsigned short>(index.salt))
						return nullptr;
					return reinterpret_cast<Yelo::Objects::s_object_data*>(header.address);
				}

				static int ForgeIndexOf(unsigned long handle)
				{
					if(!handle)
						return -1;
					for(int i = 0; i < k_maximum_forge_objects; i++)
						if(!g_forge[i].handle.IsNull() && g_forge[i].handle.handle == handle)
							return i;
					return -1;
				}

				/* §158A / FORGE_SLEDMINE_SPEC §1.5: the literal
				   core.eulerToRotation matrix (Egor Skriptunoff). Column 1 is
				   the forward vector (s_object_data+0x74), column 3 the up
				   vector (+0x80). Pitch is negated exactly like Sapien does. */
				static void EulerToVectors(float yaw_deg, float pitch_deg, float roll_deg,
				                           Yelo::real_vector3d& forward,
				                           Yelo::real_vector3d& up)
				{
					const float k_pi = 3.14159265358979323846f;
					const float k_deg = k_pi / 180.0f;
					const float y = yaw_deg * k_deg;
					const float p = (-pitch_deg) * k_deg;
					const float r = roll_deg * k_deg;
					const float cosA = cosf(r), sinA = sinf(r);
					const float cosB = cosf(p), sinB = sinf(p);
					const float cosY = cosf(y), sinY = sinf(y);
					const float m[3][3] = {
						{ cosB * cosY, -cosB * sinY, sinB },
						{ cosA * sinY + sinA * sinB * cosY,
						  cosA * cosY - sinA * sinB * sinY, -sinA * cosB },
						{ sinA * sinY - cosA * sinB * cosY,
						  sinA * cosY + cosA * sinB * sinY, cosA * cosB }
					};
					forward.i = m[0][0]; forward.j = m[1][0]; forward.k = m[2][0];
					up.i = m[0][2];      up.j = m[1][2];      up.k = m[2][2];
				}

				static float YawOf(const Yelo::real_vector3d& forward)
				{
					return static_cast<float>(atan2(-forward.j, forward.i));
				}

				static void FolderPaths(char* scripts, int scripts_size,
				                        char* nav, int nav_size,
				                        char* forge_dir, int forge_size)
				{
					char exe[MAX_PATH] = {0};
					char bots[MAX_PATH] = {0};
					GetModuleFileNameA(NULL, exe, MAX_PATH);
					char* slash = strrchr(exe, '\\');
					if(slash) *slash = 0;
					sprintf_s(bots, sizeof(bots), "%s\\bots", exe);
					sprintf_s(scripts, scripts_size, "%s\\scripts", bots);
					sprintf_s(nav, nav_size, "%s\\nav_cache", bots);
					sprintf_s(forge_dir, forge_size, "%s\\forge_maps", bots);
					strncpy_s(g_forge_maps, forge_dir, MAX_PATH - 1);
					sprintf_s(g_forge_scripts, sizeof(g_forge_scripts), "%s\\forge_scripts", bots);
					sprintf_s(g_forge_presets, sizeof(g_forge_presets), "%s\\forge_presets", bots);
					sprintf_s(g_forge_core_path, sizeof(g_forge_core_path),
					          "%s\\forge_core.lua", g_forge_scripts);
					CreateDirectoryA(bots, nullptr);
					CreateDirectoryA(scripts, nullptr);
					CreateDirectoryA(nav, nullptr);
					CreateDirectoryA(forge_dir, nullptr);
					CreateDirectoryA(g_forge_scripts, nullptr);
					CreateDirectoryA(g_forge_presets, nullptr);
				}

				const char* ForgeCorePath() { return g_forge_core_path; }
				const char* ForgeMapsPath() { return g_forge_maps; }
				const char* ForgePresetsPath() { return g_forge_presets; }
				void TouchForge() { g_nav_version++; }

				/* ---------------------------------------------------------------- */
				/* nav goals                                                         */
				/* ---------------------------------------------------------------- */

				void SetBotNavGoal(int slot, float x, float y, float z, int mode)
				{
					if(slot < 0 || slot >= k_maximum_bots)
						return;
					g_goals[slot].set = 1;
					g_goals[slot].x = x;
					g_goals[slot].y = y;
					g_goals[slot].z = z;
					g_goals[slot].mode = mode;
					/* §158L: leave a trail of every goal the scripts set */
					HuntLog("[HUNT] nav_goal: set slot %d -> (%.1f %.1f %.1f) mode %d (tick %ld)",
						slot, x, y, z, mode, Yelo::blam::game_time_get());
				}

				void ClearBotNavGoal(int slot)
				{
					if(slot < 0 || slot >= k_maximum_bots)
						return;
					if(g_goals[slot].set)
						HuntLog("[HUNT] nav_goal: cleared slot %d (tick %ld)",
							slot, Yelo::blam::game_time_get());
					memset(&g_goals[slot], 0, sizeof(g_goals[slot]));
				}

				/* §158P (F1.1): campaign bots have no player datum, so their
				   L_GetEntities() slot used to be the object index. The module
				   publishes handle -> campaign slot (0..15) every tick. */
				static unsigned long g_bot_slot_handles[k_maximum_bots] = {};
				static int32 g_bot_slot_values[k_maximum_bots] = {};

				void SetBotSlotForUnit(unsigned long unit_handle, int slot)
				{
					if(slot < 0 || slot >= k_maximum_bots || !unit_handle)
						return;
					if(g_bot_slot_handles[slot] != unit_handle)
					{
						HuntLog("[HUNT] slot: unit 0x%08X -> bot slot %d (tick %ld)",
							static_cast<unsigned>(unit_handle), slot,
							Yelo::blam::game_time_get());
					}
					g_bot_slot_handles[slot] = unit_handle;
					g_bot_slot_values[slot] = slot;
				}

				static int SlotForUnitHandle(unsigned long unit_handle)
				{
					if(!unit_handle)
						return -1;
					for(int i = 0; i < k_maximum_bots; i++)
						if(g_bot_slot_handles[i] == unit_handle)
							return g_bot_slot_values[i];
					return -1;
				}

				bool GetBotNavGoal(int slot, float* x, float* y, float* z, int* mode)				{
					if(slot < 0 || slot >= k_maximum_bots || !g_goals[slot].set)
						return false;
					if(x) *x = g_goals[slot].x;
					if(y) *y = g_goals[slot].y;
					if(z) *z = g_goals[slot].z;
					if(mode) *mode = g_goals[slot].mode;
					return true;
				}

				void ApplyNavGoal(int slot, void* unit_datum, float best_distance, void* control_data)
				{
					if(!MapReady())
						return;
					if(slot < 0 || slot >= k_maximum_bots || !g_goals[slot].set ||
					   best_distance < 25.0f || !unit_datum || !control_data)
						return;		/* combat §152-§155 always wins */

					auto* unit = static_cast<Yelo::Objects::s_unit_datum*>(unit_datum);
					auto* control = static_cast<Yelo::Objects::s_unit_control_data*>(control_data);

					/* §158L: a nav goal never steers the local player. The script
					   may pick the wrong entity (the human is not always team 0),
					   so the unit itself is compared against the human's here,
					   exactly like SensorTick's hard gate */
					const unsigned long local_handle = LocalUnitHandle();
					if(local_handle)
					{
						Yelo::datum_index local_index;
						local_index = local_handle;
						auto* local_unit = Yelo::blam::object_get_and_verify_type<
						    Yelo::Objects::s_unit_datum>(local_index);
						if(local_unit && (local_unit == unit ||
						   local_unit->object.player_index == unit->object.player_index))
						{
							HuntLog("[HUNT] nav_goal: slot %d refused (unit is the local player)", slot);
							return;
						}
					}
					const float dx = g_goals[slot].x - unit->object.position.x;
					const float dy = g_goals[slot].y - unit->object.position.y;
					const float length = sqrtf(dx*dx + dy*dy);
					if(length < 0.4f)
						return;

					const float fx = dx / length;
					const float fy = dy / length;
					Yelo::real_vector3d facing = {};
					facing.i = fx; facing.j = fy; facing.k = 0.0f;
					control->facing_vector = facing;
					control->aiming_vector = facing;
					control->looking_vector = facing;
					control->throttle.i = 0.85f;
					if(control->throttle.j == 0.0f)
						control->throttle.j = 0.0f;
				}

				/* ---------------------------------------------------------------- */
				/* volumetric sensor (solid rays, every 3 ticks)                     */
				/* ---------------------------------------------------------------- */

				static int RayHit(const float from[3], float dx, float dy,
				                  float out[3], float normal[3])
				{
					const float to[3] = { from[0] + dx, from[1] + dy, from[2] };
					return opence_bots_raycast_surface(from, to, out, normal) ? 1 : 0;
				}

				void SensorTick(int slot, unsigned long unit_handle, void* unit_datum,
				                float best_distance, void* control_data)
				{
					if(!MapReady())
						return;
					if(slot < 0 || slot >= k_maximum_bots || !unit_datum || !control_data)
						return;
					/* §157: hard gate - never steer or jump the local player */
					const Yelo::Objects::s_unit_datum* probe =
						static_cast<const Yelo::Objects::s_unit_datum*>(unit_datum);
					if(unit_handle == 0 || unit_handle == LocalUnitHandle() ||
					   !IsBotUnit(unit_handle, probe))
						return;
					const long tick = Yelo::blam::game_time_get();
					if(tick < 0 || (tick % 3) != 0)
						return;

					if(g_jump_cooldown[slot] > 0)
						g_jump_cooldown[slot]--;
					if(g_blocked[slot] > 0)
						g_blocked[slot]--;

					auto* unit = static_cast<Yelo::Objects::s_unit_datum*>(unit_datum);
					auto* control = static_cast<Yelo::Objects::s_unit_control_data*>(control_data);
					const float px = unit->object.position.x;
					const float py = unit->object.position.y;
					const float pz = unit->object.position.z;

					float f[2] = { unit->object.forward.i, unit->object.forward.j };
					const float fl = sqrtf(f[0]*f[0] + f[1]*f[1]);
					if(fl > 0.001f) { f[0] /= fl; f[1] /= fl; }
					else { f[0] = 1.0f; f[1] = 0.0f; }

					const float right[2] = { -f[1], f[0] };
					const float cos32 = 0.8480f, sin32 = 0.5299f;
					const float dirs[3][2] = {
						{ f[0], f[1] },
						{ f[0]*cos32 + right[0]*sin32, f[1]*cos32 + right[1]*sin32 },
						{ f[0]*cos32 - right[0]*sin32, f[1]*cos32 - right[1]*sin32 }
					};

					float origin[3] = { px, py, pz + 0.55f };
					float point[3] = {}, normal[3] = {};
					bool hit[3] = { false, false, false };
					for(int d = 0; d < 3; d++)
						hit[d] = RayHit(origin, dirs[d][0]*2.2f, dirs[d][1]*2.2f,
						                point, normal) != 0;

					if(hit[0] && hit[1] && hit[2])
					{
						g_blocked[slot] = 8;
						control->throttle.i = -0.6f;
						control->throttle.j = 0.0f;
						if(best_distance >= 25.0f)
						{
							/* turn toward a clear flank, never overwrite an aim in combat */
							const float flanks[2][2] = { { right[0], right[1] },
							                             { -right[0], -right[1] } };
							for(int s = 0; s < 2; s++)
							{
								if(!RayHit(origin, flanks[s][0]*2.2f, flanks[s][1]*2.2f,
								           point, normal))
								{
									Yelo::real_vector3d facing = {};
									facing.i = flanks[s][0]; facing.j = flanks[s][1];
									control->facing_vector = facing;
									control->aiming_vector = facing;
									control->looking_vector = facing;
									break;
								}
							}
						}
						/* notify Lua so it can drop this BSP graph edge */
						const int index = g_event_write++ % k_maximum_events;
						g_events[index].slot = slot;
						g_events[index].x = px;
						g_events[index].y = py;
						g_events[index].z = pz;
					}
					else if(!hit[0] && (hit[1] != hit[2]))
					{
						/* one wall on a side: soft strafe toward the open side */
						const float side = hit[1] ? -0.65f : 0.65f;
						control->throttle.j += side;
					}

					/* smart step over a low barricade */
					const float low[3] = { px, py, pz + 0.35f };
					const float high[3] = { px, py, pz + 1.15f };
					const float low_to[3] = { low[0] + f[0]*1.3f, low[1] + f[1]*1.3f, low[2] };
					const float high_to[3] = { high[0] + f[0]*2.2f, high[1] + f[1]*2.2f, high[2] };
					const bool low_blocked = opence_bots_raycast_surface(low, low_to, point, normal) != 0;
					const bool high_clear = opence_bots_raycast_surface(high, high_to, point, normal) == 0;
					bool ground_beyond = false;
					if(high_clear && g_jump_cooldown[slot] <= 0)
					{
						const float beyond[3] = { high_to[0], high_to[1], high[2] };
						const float down[3] = { beyond[0], beyond[1], beyond[2] - 2.5f };
						float gpoint[3] = {}, gnormal[3] = {};
						ground_beyond = opence_bots_raycast_surface(beyond, down, gpoint, gnormal) != 0 &&
						                gnormal[2] >= 0.62f;
					}
					if(low_blocked && high_clear && ground_beyond)
					{
						control->control_flags |= (1UL << 1);	/* _unit_control_jump_bit */
						g_jump_cooldown[slot] = 45;
					}
				}

				/* ---------------------------------------------------------------- */
				/* collision events / Forge registry                                 */
				/* ---------------------------------------------------------------- */

				int CollisionCount()
				{
					int count = 0;
					for(int i = 0; i < k_maximum_events; i++)
						if(g_events[i].slot >= 0) count++;
					return count;
				}

				bool GetCollision(int index, float* x, float* y, float* z, int* slot)
				{
					if(index < 0 || index >= k_maximum_events || g_events[index].slot < 0)
						return false;
					if(x) *x = g_events[index].x;
					if(y) *y = g_events[index].y;
					if(z) *z = g_events[index].z;
					if(slot) *slot = g_events[index].slot;
					return true;
				}

				int ForgeCount()
				{
					int count = 0;
					for(int i = 0; i < k_maximum_forge_objects; i++)
						if(!g_forge[i].handle.IsNull()) count++;
					return count;
				}

				bool ForgeEntry(int index, char* path, int path_size,
				                float* x, float* y, float* z)
				{
					return ForgeEntryTransform(index, path, path_size, x, y, z, nullptr, nullptr, nullptr);
				}

				bool ForgeEntryTransform(int index, char* path, int path_size,
				                         float* x, float* y, float* z,
				                         float* yaw, float* pitch, float* roll)
				{
					if(index < 0 || index >= k_maximum_forge_objects || g_forge[index].handle.IsNull())
						return false;
					if(path && path_size > 0)
						strcpy_s(path, path_size, g_forge[index].path);
					if(x) *x = g_forge[index].x;
					if(y) *y = g_forge[index].y;
					if(z) *z = g_forge[index].z;
					if(yaw) *yaw = g_forge[index].yaw;
					if(pitch) *pitch = g_forge[index].pitch;
					if(roll) *roll = g_forge[index].roll;
					return true;
				}

				bool ForgeSpawnAt(const char* path, float x, float y, float z,
				                  float yaw, float pitch, float roll)
				{
					if(!MapReady() || !path || !path[0])
						return false;
					static const Yelo::tag groups[] = { 'vehi', 'weap', 'scen',
					                                    'eqip', 'bipd', 'garb', 'mach' };
					Yelo::datum_index tag_index;
					bool found = false;
					for(int g = 0; g < (int)(sizeof(groups)/sizeof(groups[0])); g++)
					{
						tag_index = Yelo::blam::tag_loaded(groups[g], path);
						if(!tag_index.IsNull()) { found = true; break; }
					}
					if(!found)
						return false;

					Yelo::Objects::s_object_placement_data placement = {};
					Yelo::blam::object_placement_data_new(placement, tag_index);
					placement.position.x = x;
					placement.position.y = y;
					placement.position.z = z;
					EulerToVectors(yaw, pitch, roll, placement.forward, placement.up);

					const Yelo::datum_index object = Yelo::blam::object_new(placement);
					if(object.IsNull())
						return false;
					if(!ForgeRegister(object.handle, path, x, y, z, yaw, pitch, roll))
					{
						Yelo::blam::object_delete(object);	/* registry full: do not leak */
						return false;
					}
					g_last_spawn = object;
					return true;
				}

				bool ForgeRegister(unsigned long handle, const char* path,
				                   float x, float y, float z,
				                   float yaw, float pitch, float roll)
				{
					if(!handle || !path || ForgeIndexOf(handle) >= 0)
						return false;
					for(int i = 0; i < k_maximum_forge_objects; i++)
					{
						if(!g_forge[i].handle.IsNull())
							continue;
						g_forge[i].handle = handle;
						strcpy_s(g_forge[i].path, sizeof(g_forge[i].path), path);
						g_forge[i].x = x; g_forge[i].y = y; g_forge[i].z = z;
						g_forge[i].yaw = yaw; g_forge[i].pitch = pitch; g_forge[i].roll = roll;
						g_nav_version++;
						return true;
					}
					return false;
				}

				bool ForgeMoveHandle(unsigned long handle, float x, float y, float z)
				{
					if(!MapReady())
						return false;
					const int i = ForgeIndexOf(handle);
					if(i < 0)
						return false;
					auto* object = ObjectOf(handle);
					if(object)
					{
						object->position.x = x;
						object->position.y = y;
						object->position.z = z;
					}
					g_forge[i].x = x; g_forge[i].y = y; g_forge[i].z = z;
					g_nav_version++;
					return true;
				}

				bool ForgeSetTransform(unsigned long handle, float x, float y, float z,
				                       float yaw, float pitch, float roll)
				{
					if(!MapReady())
						return false;
					const int i = ForgeIndexOf(handle);
					if(i < 0)
						return false;
					auto* object = ObjectOf(handle);
					if(!object)
						return false;
					object->position.x = x;
					object->position.y = y;
					object->position.z = z;
					EulerToVectors(yaw, pitch, roll, object->forward, object->up);
					g_forge[i].x = x; g_forge[i].y = y; g_forge[i].z = z;
					g_forge[i].yaw = yaw; g_forge[i].pitch = pitch; g_forge[i].roll = roll;
					g_nav_version++;
					return true;
				}

				bool ForgeDeleteHandle(unsigned long handle)
				{
					if(!MapReady())
						return false;
					const int i = ForgeIndexOf(handle);
					if(i < 0)
						return false;
					/* §158K: same guard as ForgeClearAll: a stale handle must
					   never reach object_delete (0x4F94F8 crash) */
					auto* object = ObjectOf(handle);
					const bool destroyed = object &&
					    (object->damage.flags & (1UL << Yelo::Flags::_object_damage_flag_destroyed_object)) != 0;
					HuntLog("[HUNT] forge_delete: handle 0x%08X (obj %p, destroyed %d)",
						static_cast<unsigned>(handle), object, destroyed ? 1 : 0);
					if(object && !destroyed)
					{
						Yelo::datum_index datum;
						datum = handle;
						Yelo::blam::object_delete(datum);
					}
					memset(&g_forge[i], 0, sizeof(g_forge[i]));
					g_nav_version++;
					return true;
				}

				/* MSVC's multichar-literal convention used by BlamLib ('scen') */
				static Yelo::tag ForgeGroupTag(const char* group)
				{
					return static_cast<Yelo::tag>(
						(static_cast<unsigned long>(static_cast<unsigned char>(group[0])) << 24) |
						(static_cast<unsigned long>(static_cast<unsigned char>(group[1])) << 16) |
						(static_cast<unsigned long>(static_cast<unsigned char>(group[2])) << 8) |
						static_cast<unsigned long>(static_cast<unsigned char>(group[3])));
				}

				int ForgeTagCount(const char* group)
				{
					if(!MapReady() || !group || !group[0] || strlen(group) != 4)
						return 0;
					Yelo::TagGroups::s_tag_iterator iterator;
					Yelo::blam::tag_iterator_new(iterator, ForgeGroupTag(group));
					int count = 0;
					while(!Yelo::blam::tag_iterator_next(iterator).IsNull())
						count++;
					return count;
				}

				bool ForgeTagPath(const char* group, int index, char* path, int path_size)
				{
					if(!MapReady() || index < 0 || !group || !path || path_size <= 0 ||
					   strlen(group) != 4)
						return false;
					Yelo::TagGroups::s_tag_iterator iterator;
					Yelo::blam::tag_iterator_new(iterator, ForgeGroupTag(group));
					int n = 0;
					for(;;)
					{
						const Yelo::datum_index tag = Yelo::blam::tag_iterator_next(iterator);
						if(tag.IsNull())
							return false;
						if(n++ != index)
							continue;
						const char* name = Yelo::blam::tag_get_name(tag);
						if(!name)
							return false;
						strcpy_s(path, path_size, name);
						return true;
					}
				}

				int ForgeClearAll()
				{
					/* deleting objects of a map that is no longer loaded (or
					   not loaded yet) is exactly what must never happen */
					if(!MapReady())
						return 0;
					int deleted = 0, skipped = 0;
					/* §158K: the Redo/Undo path clears every registered piece, and
					   a piece may already be gone (destroyed, recycled, out of the
					   world). object_delete on a stale datum crashes inside the
					   engine (0x4F94F8), so only live objects are deleted and the
					   registry entry is dropped either way. */
					HuntLog("[HUNT] forge_clear: begin (%d entries)", ForgeCount());
					for(int i = 0; i < k_maximum_forge_objects; i++)
					{
						if(g_forge[i].handle.IsNull())
							continue;
						auto* object = ObjectOf(g_forge[i].handle.handle);
						const bool destroyed = object &&
						    (object->damage.flags & (1UL << Yelo::Flags::_object_damage_flag_destroyed_object)) != 0;
						if(object && !destroyed)
						{
							Yelo::blam::object_delete(g_forge[i].handle);
							deleted++;
						}
						else
						{
							skipped++;
							HuntLog("[HUNT] forge_clear: handle 0x%08X already gone (obj %p), unregistered only",
								static_cast<unsigned>(g_forge[i].handle.handle), object);
						}
						memset(&g_forge[i], 0, sizeof(g_forge[i]));
					}
					HuntLog("[HUNT] forge_clear: deleted %d, skipped %d", deleted, skipped);
					if(deleted) g_nav_version++;
					return deleted;
				}

				int NavVersion() { return g_nav_version; }
				void RequestAction(int action) { g_pending_action = action; }
				int ConsumeAction() { const int a = g_pending_action; g_pending_action = 0; return a; }

				/* ---------------------------------------------------------------- */
				/* Lua surface                                                       */
				/* ---------------------------------------------------------------- */

				static int L_RaycastSolid(lua_State* state)
				{
					/* §158B: no physics test until the map's BSP is loaded */
					if(!MapReady())
					{
						lua_pushboolean(state, 0);
						for(int i = 0; i < 7; i++)
							lua_pushnumber(state, 0.0f);
						return 8;
					}
					const float from[3] = {
						static_cast<float>(luaL_checknumber(state, 1)),
						static_cast<float>(luaL_checknumber(state, 2)),
						static_cast<float>(luaL_checknumber(state, 3)) };
					const float to[3] = {
						static_cast<float>(luaL_checknumber(state, 4)),
						static_cast<float>(luaL_checknumber(state, 5)),
						static_cast<float>(luaL_checknumber(state, 6)) };
					float point[3] = {}, normal[3] = {};
					const bool hit = opence_bots_raycast_surface(from, to, point, normal) != 0;
					lua_pushboolean(state, hit ? 1 : 0);
					for(int i = 0; i < 3; i++) lua_pushnumber(state, point[i]);
					for(int i = 0; i < 3; i++) lua_pushnumber(state, normal[i]);
					const float dx = to[0]-from[0], dy = to[1]-from[1], dz = to[2]-from[2];
					lua_pushnumber(state, hit ? sqrtf(dx*dx + dy*dy + dz*dz) : 0.0f);
					return 8;
				}

				/* §159D: lets a script write into the crash-hunt log
				   (C:\HALOCE\opence_crash_hunt.log), e.g. the first nav node
				   of a map. */
				static int L_Hunt(lua_State* state)
				{
					const char* message = luaL_checkstring(state, 1);
					HuntLog("%s", message);
					lua_pushboolean(state, 1);
					return 1;
				}

				/* §158P (F1.4): line of sight from the bridge, using the same
				   collision flags as the combat code (0xC2AD) and the same
				   accepted/ignored object rules. */
				static int L_LosClear(lua_State* state)
				{
					if(!MapReady())
					{
						lua_pushboolean(state, 0);
						return 1;
					}
					const float from[3] = {
						static_cast<float>(luaL_checknumber(state, 1)),
						static_cast<float>(luaL_checknumber(state, 2)),
						static_cast<float>(luaL_checknumber(state, 3)) };
					const float to[3] = {
						static_cast<float>(luaL_checknumber(state, 4)),
						static_cast<float>(luaL_checknumber(state, 5)),
						static_cast<float>(luaL_checknumber(state, 6)) };
					int ignore = -1;
					if(lua_gettop(state) >= 7 && lua_isnumber(state, 7))
					{
						const long handle = static_cast<long>(lua_tointeger(state, 7));
						Yelo::datum_index index;
						index = static_cast<unsigned long>(handle);
						ignore = index.index;
					}
					const bool clear = opence_bots_segment_clear(from, to, ignore, -1, -1) != 0;
					lua_pushboolean(state, clear ? 1 : 0);
					return 1;
				}

				static int L_GetMapName(lua_State* state)
				{
					lua_pushstring(state, CurrentMapName());
					return 1;
				}

				/* §158N: true only with a loaded map and a running game (not
				   during the loading screen, the menu or a map transition) */
				static int L_MapReady(lua_State* state)
				{
					const bool ready = MapReady() && Yelo::blam::game_in_progress();
					lua_pushboolean(state, ready ? 1 : 0);
					return 1;
				}

				static int L_GetEntities(lua_State* state)
				{
					lua_newtable(state);
					if(!MapReady())
						return 1;
					int count = 0;
					auto& headers = Yelo::Objects::ObjectHeader();
					const int maximum = headers.Header.max_datum;
					for(int index = 0; index < maximum && count < 256; index++)
					{
						const auto& header = headers.Datums()[index];
						if(!header.GetHeader() || !header.address)
							continue;
						auto* object = reinterpret_cast<Yelo::Objects::s_object_data*>(header.address);
						if(object->type > 2)	/* biped, vehicle, weapon */
							continue;

						lua_newtable(state);
						/* the bot slot the module steers (player datum index,
						   0..15), falling back to the object index for AI units */
						int slot = index;
						if(object->type == 0 &&
						   object->player_index.index >= 0 && object->player_index.index < k_maximum_bots)
							slot = object->player_index.index;

						/* §158P: a campaign bot (no player datum) is published by
						   the module; its slot is the 0..15 one of the campaign
						   loop, not the object index */
						if(object->type == 0 && object->player_index.IsNull())
						{
							const unsigned long unit_handle = static_cast<unsigned long>(
								(static_cast<unsigned long>(static_cast<unsigned short>(header.GetHeader())) << 16) |
								static_cast<unsigned long>(index));
							const int published = SlotForUnitHandle(unit_handle);
							if(published >= 0)
								slot = published;
						}
						lua_pushinteger(state, slot); lua_setfield(state, -2, "slot");
						lua_pushinteger(state, index); lua_setfield(state, -2, "id");
						lua_pushinteger(state, static_cast<lua_Integer>(
							(static_cast<unsigned long>(static_cast<unsigned short>(header.GetHeader())) << 16) |
							static_cast<unsigned long>(index)));
						lua_setfield(state, -2, "handle");
						lua_pushinteger(state, object->type); lua_setfield(state, -2, "kind");
						/* §158N: the parent object (vehicle / holder) and the tag
						   definition, so scripts can tell types safely */
						lua_pushinteger(state, static_cast<lua_Integer>(
							object->parent_object_index.handle));
						lua_setfield(state, -2, "parent");
						lua_pushinteger(state, static_cast<lua_Integer>(
							object->definition_index.handle));
						lua_setfield(state, -2, "definition");
						lua_pushnumber(state, object->position.x); lua_setfield(state, -2, "x");
						lua_pushnumber(state, object->position.y); lua_setfield(state, -2, "y");
						lua_pushnumber(state, object->position.z); lua_setfield(state, -2, "z");
						lua_pushnumber(state, object->transitional_velocity.i); lua_setfield(state, -2, "vx");
						lua_pushnumber(state, object->transitional_velocity.j); lua_setfield(state, -2, "vy");
						lua_pushnumber(state, object->transitional_velocity.k); lua_setfield(state, -2, "vz");
						lua_pushnumber(state, YawOf(object->forward)); lua_setfield(state, -2, "yaw");
						lua_pushinteger(state, static_cast<lua_Integer>(object->owner_team));
						lua_setfield(state, -2, "team");
						bool combat = false, stuck = false;
						lua_Integer actor_index = 0xFFFFFFFFLL;
						lua_Integer encounter_index = -1;
						lua_Integer squad_index = -1;
						lua_pushnumber(state, object->damage.health); lua_setfield(state, -2, "hp");
						lua_pushnumber(state, object->damage.shield); lua_setfield(state, -2, "shield");
						if(object->type == 0)
						{
							auto* unit = reinterpret_cast<Yelo::Objects::s_unit_datum*>(object);
							combat = unit->unit.primary_trigger > 0.0f ||
							         (unit->unit.control_flags & (1UL << 11)) != 0;
							if(unit->object.player_index.index >= 0 &&
							   unit->object.player_index.index < k_maximum_bots)
								stuck = g_blocked[unit->object.player_index.index] > 0;
							/* 160a Paso 1: offsets 0x1F4 (actor_index), 0x334/0x336 */
							actor_index = static_cast<lua_Integer>(unit->unit.actor_index.handle);
							int normalized_encounter = -1, normalized_squad = -1;
							NormalizeEncounterSquad(unit->unit.encounter_index,
								unit->unit.squad_index, &normalized_encounter, &normalized_squad);
							encounter_index = normalized_encounter;
							squad_index = normalized_squad;
							lua_pushinteger(state, static_cast<lua_Integer>(
								unit->unit.controlling_player_index.handle));
							lua_setfield(state, -2, "controlling_player");
							lua_pushnumber(state, unit->unit.camo_power);
							lua_setfield(state, -2, "camo");
						}
						else
						{
							lua_pushinteger(state, 0xFFFFFFFFLL);
							lua_setfield(state, -2, "controlling_player");
							lua_pushnumber(state, 0.0); lua_setfield(state, -2, "camo");
						}
						lua_pushinteger(state, actor_index); lua_setfield(state, -2, "actor_index");
						lua_pushinteger(state, actor_index); lua_setfield(state, -2, "actor");
						lua_pushinteger(state, encounter_index); lua_setfield(state, -2, "encounter_index");
						lua_pushinteger(state, squad_index); lua_setfield(state, -2, "squad_index");
						lua_pushboolean(state, combat ? 1 : 0); lua_setfield(state, -2, "in_combat");
						lua_pushboolean(state, stuck ? 1 : 0); lua_setfield(state, -2, "stuck");
						lua_rawseti(state, -2, ++count);
					}
					return 1;
				}

				/* Battle hearing: live projectiles/garbage (grenades, rockets,
				   effects) let the nav graph detect shots and explosions that
				   are not visible from the units' trigger state. Read-only. */
				static int L_GetProjectiles(lua_State* state)
				{
					lua_newtable(state);
					if(!MapReady())
						return 1;
					int count = 0;
					auto& headers = Yelo::Objects::ObjectHeader();
					const int maximum = headers.Header.max_datum;
					for(int index = 0; index < maximum && count < 96; index++)
					{
						const auto& header = headers.Datums()[index];
						if(!header.GetHeader() || !header.address)
							continue;
						auto* object = reinterpret_cast<Yelo::Objects::s_object_data*>(header.address);
						if(object->type != 4 && object->type != 5)	/* garbage, projectile */
							continue;
						lua_newtable(state);
						lua_pushinteger(state, static_cast<lua_Integer>(
							(static_cast<unsigned long>(static_cast<unsigned short>(header.GetHeader())) << 16) |
							static_cast<unsigned long>(index)));
						lua_setfield(state, -2, "handle");
						lua_pushinteger(state, object->type); lua_setfield(state, -2, "kind");
						lua_pushinteger(state, static_cast<lua_Integer>(object->definition_index.handle));
						lua_setfield(state, -2, "definition");
						lua_pushnumber(state, object->position.x); lua_setfield(state, -2, "x");
						lua_pushnumber(state, object->position.y); lua_setfield(state, -2, "y");
						lua_pushnumber(state, object->position.z); lua_setfield(state, -2, "z");
						lua_pushnumber(state, object->transitional_velocity.i); lua_setfield(state, -2, "vx");
						lua_pushnumber(state, object->transitional_velocity.j); lua_setfield(state, -2, "vy");
						lua_pushnumber(state, object->transitional_velocity.k); lua_setfield(state, -2, "vz");
						lua_rawseti(state, -2, ++count);
					}
					return 1;
				}

				static int L_SetBotNavGoal(lua_State* state)
				{
					const int slot = static_cast<int>(luaL_checkinteger(state, 1));
					const float x = static_cast<float>(luaL_checknumber(state, 2));
					const float y = static_cast<float>(luaL_checknumber(state, 3));
					const float z = static_cast<float>(luaL_checknumber(state, 4));
					const int mode = static_cast<int>(luaL_optinteger(state, 5, 0));
					SetBotNavGoal(slot, x, y, z, mode);
					lua_pushboolean(state, 1);
					return 1;
				}

				static int L_ClearBotNavGoal(lua_State* state)
				{
					ClearBotNavGoal(static_cast<int>(luaL_checkinteger(state, 1)));
					lua_pushboolean(state, 1);
					return 1;
				}

				static int L_GetCollisions(lua_State* state)
				{
					lua_newtable(state);
					int count = 0;
					for(int i = 0; i < k_maximum_events; i++)
					{
						if(g_events[i].slot < 0)
							continue;
						lua_newtable(state);
						lua_pushinteger(state, g_events[i].slot); lua_setfield(state, -2, "slot");
						lua_pushnumber(state, g_events[i].x); lua_setfield(state, -2, "x");
						lua_pushnumber(state, g_events[i].y); lua_setfield(state, -2, "y");
						lua_pushnumber(state, g_events[i].z); lua_setfield(state, -2, "z");
						lua_rawseti(state, -2, ++count);
						g_events[i].slot = -1;	/* drained */
					}
					return 1;
				}

				static int L_ForgeList(lua_State* state)
				{
					lua_newtable(state);
					int count = 0;
					for(int i = 0; i < k_maximum_forge_objects; i++)
					{
						char path[128] = {};
						float x = 0.0f, y = 0.0f, z = 0.0f;
						float yaw = 0.0f, pitch = 0.0f, roll = 0.0f;
						if(!ForgeEntryTransform(i, path, sizeof(path), &x, &y, &z,
						                        &yaw, &pitch, &roll))
							continue;
						lua_newtable(state);
						lua_pushstring(state, path); lua_setfield(state, -2, "path");
						lua_pushinteger(state, static_cast<lua_Integer>(g_forge[i].handle.handle));
						lua_setfield(state, -2, "handle");
						lua_pushnumber(state, x); lua_setfield(state, -2, "x");
						lua_pushnumber(state, y); lua_setfield(state, -2, "y");
						lua_pushnumber(state, z); lua_setfield(state, -2, "z");
						lua_pushnumber(state, yaw); lua_setfield(state, -2, "yaw");
						lua_pushnumber(state, pitch); lua_setfield(state, -2, "pitch");
						lua_pushnumber(state, roll); lua_setfield(state, -2, "roll");
						lua_rawseti(state, -2, ++count);
					}
					return 1;
				}

				static int L_ForgeSpawn(lua_State* state)
				{
					const char* path = luaL_checkstring(state, 1);
					const float x = static_cast<float>(luaL_optnumber(state, 2, 0.0));
					const float y = static_cast<float>(luaL_optnumber(state, 3, 0.0));
					const float z = static_cast<float>(luaL_optnumber(state, 4, 0.0));
					const float yaw = static_cast<float>(luaL_optnumber(state, 5, 0.0));
					const float pitch = static_cast<float>(luaL_optnumber(state, 6, 0.0));
					const float roll = static_cast<float>(luaL_optnumber(state, 7, 0.0));
					if(!ForgeSpawnAt(path, x, y, z, yaw, pitch, roll))
					{
						lua_pushnil(state);
						return 1;
					}
					lua_pushinteger(state, static_cast<lua_Integer>(g_last_spawn.handle));
					return 1;
				}

				static int L_ForgeClear(lua_State* state)
				{
					lua_pushinteger(state, ForgeClearAll());
					return 1;
				}

				/* §158A: the three bindings the Forge store needs */
				static int L_ForgeDelete(lua_State* state)
				{
					const unsigned long handle =
						static_cast<unsigned long>(luaL_checkinteger(state, 1));
					lua_pushboolean(state, ForgeDeleteHandle(handle) ? 1 : 0);
					return 1;
				}

				static int L_ForgeSetTransform(lua_State* state)
				{
					const unsigned long handle =
						static_cast<unsigned long>(luaL_checkinteger(state, 1));
					const float x = static_cast<float>(luaL_checknumber(state, 2));
					const float y = static_cast<float>(luaL_checknumber(state, 3));
					const float z = static_cast<float>(luaL_checknumber(state, 4));
					const float yaw = static_cast<float>(luaL_optnumber(state, 5, 0.0));
					const float pitch = static_cast<float>(luaL_optnumber(state, 6, 0.0));
					const float roll = static_cast<float>(luaL_optnumber(state, 7, 0.0));
					lua_pushboolean(state,
						ForgeSetTransform(handle, x, y, z, yaw, pitch, roll) ? 1 : 0);
					return 1;
				}

				static int L_ForgeGetTags(lua_State* state)
				{
					const char* group = luaL_checkstring(state, 1);
					lua_newtable(state);
					int count = 0;
					const int maximum = ForgeTagCount(group);
					for(int i = 0; i < maximum && i < 2048; i++)
					{
						char path[256] = {};
						if(!ForgeTagPath(group, i, path, sizeof(path)))
							break;
						lua_pushstring(state, path);
						lua_rawseti(state, -2, ++count);
					}
					return 1;
				}

				static int L_ForgeTouch(lua_State* state)
				{
					TouchForge();
					lua_pushinteger(state, g_nav_version);
					return 1;
				}

				static int L_ForgePaths(lua_State* state)
				{
					lua_pushstring(state, ForgeMapsPath());
					lua_pushstring(state, ForgePresetsPath());
					return 2;
				}

				static int L_NavVersion(lua_State* state)
				{
					lua_pushinteger(state, g_nav_version);
					return 1;
				}

				static int L_IsOurBot(lua_State* state)
				{
					const uint32 handle = static_cast<uint32>(luaL_checkinteger(state, 1));
					const bool ours = MapReady() &&
						Yelo::OpenCE::Bots::IsOurBotUnit(handle);
					lua_pushboolean(state, ours ? 1 : 0);
					return 1;
				}

				/* 160b: accept either names or 0-based catalog indices, so
				   get_entities()/get_squad_script() use the same indexing. */
				static bool ResolveSquadArgs(lua_State* state,
					char* encounter, int encounter_size,
					char* squad, int squad_size)
				{
					encounter[0] = 0;
					squad[0] = 0;
					if(lua_type(state, 1) == LUA_TNUMBER)
					{
						const int e = static_cast<int>(luaL_checkinteger(state, 1));
						const int s = static_cast<int>(luaL_optinteger(state, 2, -1));
						int squad_count = 0;
						if(!ScenarioCatalogEncounter(e, encounter, encounter_size, &squad_count) ||
						   !ScenarioCatalogSquad(e, s, squad, squad_size))
							return false;
						return true;
					}
					const char* e = luaL_checkstring(state, 1);
					const char* s = luaL_optstring(state, 2, "");
					strncpy_s(encounter, static_cast<size_t>(encounter_size), e, _TRUNCATE);
					strncpy_s(squad, static_cast<size_t>(squad_size), s, _TRUNCATE);
					return encounter[0] != 0;
				}

				static int L_GetSquadScript(lua_State* state)
				{
					char encounter[33] = {0};
					char squad[33] = {0};
					char script[128] = {0};
					if(!ResolveSquadArgs(state, encounter, sizeof(encounter),
					       squad, sizeof(squad)) ||
					   !Yelo::OpenCE::Bots::MasterWindow::GetSquadScript(
					       encounter, squad, script, sizeof(script)) || !script[0])
					{
						lua_pushnil(state);
						return 1;
					}
					lua_pushstring(state, script);
					return 1;
				}

				static int L_GetNativeScriptsDir(lua_State* state)
				{
					lua_pushstring(state,
						Yelo::OpenCE::Bots::MasterWindow::NativeScriptsDir());
					return 1;
				}

				static int L_GetObjectAddress(lua_State* state)
				{
					const unsigned long handle =
						static_cast<unsigned long>(luaL_checkinteger(state, 1));
					if(!MapReady())
					{
						lua_pushnil(state);
						return 1;
					}
					auto* object = ObjectOf(handle);
					if(!object)
					{
						lua_pushnil(state);
						return 1;
					}
					lua_pushinteger(state,
						static_cast<lua_Integer>(reinterpret_cast<uintptr_t>(object)));
					return 1;
				}

				/* 160a Paso 1: encounters/squads + object_names from the loaded
				   scenario (MapReady guarded). */
				/* 160b: resolve a tag by path, with the same fallback as the
				   campaign loadout code (tag_loaded first, then name scan). */
				static Yelo::datum_index ResolveTagByPath(Yelo::tag group,
					const char* path)
				{
					if(!path || !path[0])
						return Yelo::datum_index::null;
					Yelo::datum_index tag = Yelo::blam::tag_loaded(group, path);
					if(!tag.IsNull())
						return tag;
					const char* slash = strrchr(path, '\\');
					const char* leaf = slash ? slash + 1 : path;
					Yelo::TagGroups::s_tag_iterator iterator;
					Yelo::blam::tag_iterator_new(iterator, group);
					for(;;)
					{
						const Yelo::datum_index candidate = Yelo::blam::tag_iterator_next(iterator);
						if(candidate.IsNull())
							break;
						const char* name = Yelo::blam::tag_get_name(candidate);
						if(name && (_stricmp(name, path) == 0 || _stricmp(name, leaf) == 0))
							return candidate;
					}
					return Yelo::datum_index::null;
				}

				int TriggerVolumeCount()
				{
					const auto* scenario = Yelo::Scenario::Scenario();
					if(!MapReady() || !scenario)
						return 0;
					const auto* catalog = reinterpret_cast<const Yelo::TagGroups::s_scenario_catalog*>(scenario);
					const auto& block = catalog->trigger_volumes;
					if(block.Count <= 0 || !block.Definitions ||
					   IsBadReadPtr(block.Definitions,
					       sizeof(Yelo::TagGroups::scenario_trigger_volume) * block.Count))
						return 0;
					int count = block.Count;
					return count > 128 ? 128 : count;
				}

				bool TriggerVolumeName(int index, char* name, int name_size)
				{
					if(!name || name_size <= 0 || index < 0 || index >= TriggerVolumeCount())
						return false;
					const auto* scenario = Yelo::Scenario::Scenario();
					const auto* catalog = reinterpret_cast<const Yelo::TagGroups::s_scenario_catalog*>(scenario);
					const auto* volumes = reinterpret_cast<const Yelo::TagGroups::scenario_trigger_volume*>(
						catalog->trigger_volumes.Definitions);
					CopyScenarioName(volumes[index].name, name, name_size);
					return true;
				}

				static int L_TestVolume(lua_State* state)
				{
					const char* name = luaL_checkstring(state, 1);
					lua_pushboolean(state, 0);
					if(!name || !name[0] || !MapReady() ||
					   !Yelo::OpenCE::Bots::WorldReady())
						return 1;
					const auto* scenario = Yelo::Scenario::Scenario();
					if(!scenario)
						return 1;
					const auto* catalog = reinterpret_cast<const Yelo::TagGroups::s_scenario_catalog*>(scenario);
					const auto& block = catalog->trigger_volumes;
					if(block.Count <= 0 || !block.Definitions ||
					   IsBadReadPtr(block.Definitions,
					       sizeof(Yelo::TagGroups::scenario_trigger_volume) * block.Count))
						return 1;
					int index = -1;
					const int limit = block.Count > 128 ? 128 : block.Count;
					const auto* volumes = reinterpret_cast<const Yelo::TagGroups::scenario_trigger_volume*>(
						block.Definitions);
					for(int i = 0; i < limit; i++)
					{
						if(_stricmp(volumes[i].name, name) == 0)
						{
							index = i;
							break;
						}
					}
					if(index < 0)
						return 1;
					unsigned long handle = static_cast<unsigned long>(luaL_optinteger(state, 2, 0));
					if(!handle)
						handle = LocalUnitHandle();
					const auto* object = ObjectOf(handle);
					if(!object)
						return 1;
					Yelo::datum_index datum;
					datum = handle;
					const bool inside = Yelo::blam::scenario_trigger_volume_test_object(index, datum);
					lua_pushboolean(state, inside ? 1 : 0);
					return 1;
				}

				static int FindTriggerVolumeIndex(const char* name)
				{
					if(!name || !name[0] || !MapReady() ||
					   !Yelo::OpenCE::Bots::WorldReady())
						return -1;
					const auto* scenario = Yelo::Scenario::Scenario();
					if(!scenario)
						return -1;
					const auto* catalog = reinterpret_cast<const Yelo::TagGroups::s_scenario_catalog*>(scenario);
					const auto& block = catalog->trigger_volumes;
					if(block.Count <= 0 || !block.Definitions ||
					   IsBadReadPtr(block.Definitions,
					       sizeof(Yelo::TagGroups::scenario_trigger_volume) * block.Count))
						return -1;
					const int limit = block.Count > 128 ? 128 : block.Count;
					const auto* volumes = reinterpret_cast<const Yelo::TagGroups::scenario_trigger_volume*>(
						block.Definitions);
					for(int i = 0; i < limit; i++)
						if(_stricmp(volumes[i].name, name) == 0)
							return i;
					return -1;
				}

				bool TestVolumeAnyFriendly(const char* name)
				{
					const int index = FindTriggerVolumeIndex(name);
					if(index < 0)
						return false;
					const unsigned long local = LocalUnitHandle();
					if(local)
					{
						Yelo::datum_index datum;
						datum = local;
						if(ObjectOf(local) &&
						   Yelo::blam::scenario_trigger_volume_test_object(index, datum))
							return true;
					}
					auto& players = Yelo::Players::Players();
					for(int32 i = 0; i < players.Header.max_datum; i++)
					{
						const auto& player = players.Datums()[i];
						if(player.GetHeader() == 0 || player.slave_unit_index.IsNull())
							continue;
						if(ObjectOf(player.slave_unit_index.handle) &&
						   Yelo::blam::scenario_trigger_volume_test_object(
						       index, player.slave_unit_index))
							return true;
					}
					/* campaign bots: controllable bipeds without player datum */
					auto& headers = Yelo::Objects::ObjectHeader();
					for(int i = 0; i < headers.Header.max_datum; i++)
					{
						const auto& header = headers.Datums()[i];
						if(!header.GetHeader() || !header.address || header.object_type != 0)
							continue;
						const auto* unit = reinterpret_cast<const Yelo::Objects::s_unit_datum*>(
							header.address);
						if(!unit->object.player_index.IsNull() || !unit->unit.actor_index.IsNull())
							continue;
						if(unit->object.damage.health <= 0.0f)
							continue;
						Yelo::datum_index datum;
						datum = static_cast<unsigned long>(
							(static_cast<unsigned long>(
							    static_cast<unsigned short>(header.GetHeader())) << 16) |
							static_cast<unsigned long>(i));
						if(Yelo::blam::scenario_trigger_volume_test_object(index, datum))
							return true;
					}
					return false;
				}

				bool CanBipedUseWeaponDefinitions(unsigned long biped_definition,
					unsigned long weapon_definition)
				{
					if(!MapReady() || !biped_definition || !weapon_definition)
						return false;
					Yelo::datum_index biped_tag;
					biped_tag = biped_definition;
					Yelo::datum_index weapon_tag;
					weapon_tag = weapon_definition;
					const auto* biped = Yelo::blam::tag_get<Yelo::TagGroups::s_biped_definition>(biped_tag);
					const auto* weapon = Yelo::blam::tag_get<Yelo::TagGroups::s_weapon_definition>(weapon_tag);
					if(!biped || !weapon ||
					   IsBadReadPtr(biped, sizeof(Yelo::TagGroups::s_biped_definition)) ||
					   IsBadReadPtr(weapon, sizeof(Yelo::TagGroups::s_weapon_definition)))
						return false;
					const char* label = weapon->weapon.label;
					if(!label || !label[0])
						return false;
					const Yelo::datum_index graph_tag = biped->object.references.animations.tag_index;
					if(graph_tag.IsNull())
						return false;
					const auto* graph = Yelo::blam::tag_get<Yelo::TagGroups::model_animation_graph>(graph_tag);
					if(!graph || IsBadReadPtr(graph, sizeof(Yelo::TagGroups::model_animation_graph)))
						return false;
					const auto& seats = graph->units;
					if(seats.Count <= 0 || !seats.Definitions ||
					   IsBadReadPtr(seats.Definitions,
					       sizeof(Yelo::TagGroups::animation_graph_unit_seat) * seats.Count))
						return false;
					const int seat_limit = seats.Count > 32 ? 32 : seats.Count;
					for(int s = 0; s < seat_limit; s++)
					{
						const auto& weapons = seats.Definitions[s].weapons;
						if(weapons.Count <= 0 || !weapons.Definitions ||
						   IsBadReadPtr(weapons.Definitions,
						       sizeof(Yelo::TagGroups::animation_graph_weapon) * weapons.Count))
							continue;
						const int weapon_limit = weapons.Count > 16 ? 16 : weapons.Count;
						for(int w = 0; w < weapon_limit; w++)
						{
							const auto& types = weapons.Definitions[w].weapon_types;
							if(types.Count <= 0 || !types.Definitions ||
							   IsBadReadPtr(types.Definitions,
							       sizeof(Yelo::TagGroups::animation_graph_weapon_type) * types.Count))
								continue;
							const int type_limit = types.Count > 16 ? 16 : types.Count;
							for(int t = 0; t < type_limit; t++)
							{
								if(_stricmp(label, types.Definitions[t].label) == 0)
									return true;
							}
						}
					}
					return false;	/* no compatible animation: never assign */
				}

				static int L_CanBipedUseWeapon(lua_State* state)
				{
					lua_pushboolean(state, 0);
					if(!MapReady())
						return 1;
					Yelo::datum_index biped_tag = Yelo::datum_index::null;
					if(lua_type(state, 1) == LUA_TSTRING)
						biped_tag = ResolveTagByPath(Yelo::TagGroups::s_biped_definition::k_group_tag,
							luaL_checkstring(state, 1));
					else
						biped_tag = static_cast<unsigned long>(luaL_checkinteger(state, 1));
					const char* path = luaL_checkstring(state, 2);
					const Yelo::datum_index weapon_tag = ResolveTagByPath(
						Yelo::TagGroups::s_weapon_definition::k_group_tag, path);
					if(biped_tag.IsNull() || weapon_tag.IsNull())
						return 1;
					const bool ok = CanBipedUseWeaponDefinitions(biped_tag.handle, weapon_tag.handle);
					lua_pushboolean(state, ok ? 1 : 0);
					return 1;
				}

				static int L_GetLoadedWeapons(lua_State* state)
				{
					lua_newtable(state);
					if(!MapReady())
						return 1;
					int count = 0;
					Yelo::TagGroups::s_tag_iterator iterator;
					Yelo::blam::tag_iterator_new(iterator,
						Yelo::TagGroups::s_weapon_definition::k_group_tag);
					for(;;)
					{
						const Yelo::datum_index tag = Yelo::blam::tag_iterator_next(iterator);
						if(tag.IsNull())
							break;
						const char* name = Yelo::blam::tag_get_name(tag);
						if(!name || !name[0])
							continue;
						lua_pushstring(state, name);
						lua_rawseti(state, -2, ++count);
						if(count >= 512)
							break;
					}
					return 1;
				}

				static int L_GetSquadTriggerVolume(lua_State* state)
				{
					char encounter[33] = {0};
					char squad[33] = {0};
					char volume[128] = {0};
					if(!ResolveSquadArgs(state, encounter, sizeof(encounter),
					       squad, sizeof(squad)) ||
					   !Yelo::OpenCE::Bots::MasterWindow::GetSquadTriggerVolume(
					       encounter, squad, volume, sizeof(volume)) || !volume[0])
					{
						lua_pushnil(state);
						return 1;
					}
					lua_pushstring(state, volume);
					return 1;
				}

				/* 160b: forced camouflage for native squads. The engine decides
				   camo visibility from camo_power/camo_regrowth; writing them on
				   the live unit datum works for any biped animation set. */
				static const int k_force_camo_max = 16;
				static char g_force_camo[k_force_camo_max][33][33] = {};
				static int g_force_camo_count = 0;

				void ForceCamoRegister(const char* encounter, const char* squad)
				{
					if(!encounter || !squad || !encounter[0] || !squad[0])
						return;
					for(int i = 0; i < g_force_camo_count; i++)
						if(_stricmp(g_force_camo[i][0], encounter) == 0 &&
						   _stricmp(g_force_camo[i][1], squad) == 0)
							return;
					if(g_force_camo_count >= k_force_camo_max)
						return;
					strncpy_s(g_force_camo[g_force_camo_count][0], 33, encounter, _TRUNCATE);
					strncpy_s(g_force_camo[g_force_camo_count][1], 33, squad, _TRUNCATE);
					g_force_camo_count++;
				}

				void ForceCamoClear()
				{
					g_force_camo_count = 0;
				}

				void ForceCamoTick()
				{
					if(g_force_camo_count <= 0 || !MapReady() ||
					   !Yelo::OpenCE::Bots::WorldReady())
						return;
					auto& headers = Yelo::Objects::ObjectHeader();
					for(int index = 0; index < headers.Header.max_datum; index++)
					{
						const auto& header = headers.Datums()[index];
						if(!header.GetHeader() || !header.address ||
						   header.object_type != 0)
							continue;
						auto* unit = reinterpret_cast<Yelo::Objects::s_unit_datum*>(header.address);
						if(unit->unit.actor_index.IsNull())
							continue;
						int enc = -1, sq = -1;
						NormalizeEncounterSquad(unit->unit.encounter_index,
							unit->unit.squad_index, &enc, &sq);
						if(enc < 0 || sq < 0)
							continue;
						char enc_name[33] = {0};
						char sq_name[33] = {0};
						int squad_count = 0;
						if(!ScenarioCatalogEncounter(enc, enc_name, sizeof(enc_name), &squad_count) ||
						   !ScenarioCatalogSquad(enc, sq, sq_name, sizeof(sq_name)))
							continue;
						bool forced = false;
						for(int f = 0; f < g_force_camo_count; f++)
						{
							if(_stricmp(enc_name, g_force_camo[f][0]) == 0 &&
							   _stricmp(sq_name, g_force_camo[f][1]) == 0)
							{
								forced = true;
								break;
							}
						}
						if(!forced)
							continue;
						unit->unit.camo_power = 1.0f;
						unit->unit.camo_regrowth =
							static_cast<Yelo::Enums::unit_camo_regrowth>(1);
					}
				}

				static int L_GetScenarioCatalog(lua_State* state)
				{
					lua_newtable(state);
					if(!MapReady())
						return 1;
					const Yelo::TagGroups::scenario* scenario = Yelo::Scenario::Scenario();
					if(!scenario)
						return 1;
					const auto* catalog =
						reinterpret_cast<const Yelo::TagGroups::s_scenario_catalog*>(scenario);

					/* object_names block (vehicles/bipeds/weapons/scenery/...) */
					lua_newtable(state);
					int name_count = 0;
					if(catalog->object_names.Count > 0 &&
					   catalog->object_names.Definitions &&
					   !IsBadReadPtr(catalog->object_names.Definitions,
					       sizeof(Yelo::TagGroups::scenario_object_name) *
					       catalog->object_names.Count))
					{
						const int limit = catalog->object_names.Count > 512
							? 512 : catalog->object_names.Count;
						for(int i = 0; i < limit; i++)
						{
							const auto& entry = catalog->object_names.Definitions[i];
							char name[33];
							memcpy(name, entry.name, 32);
							name[32] = 0;
							lua_newtable(state);
							lua_pushstring(state, name); lua_setfield(state, -2, "name");
							lua_pushinteger(state, i); lua_setfield(state, -2, "index");
							lua_pushinteger(state, static_cast<lua_Integer>(entry.object_type));
							lua_setfield(state, -2, "type");
							const char* kind = "other";
							switch(entry.object_type)
							{
							case 0: kind = "biped"; break;
							case 1: kind = "vehicle"; break;
							case 2: kind = "weapon"; break;
							case 3: kind = "equipment"; break;
							case 6: kind = "scenery"; break;
							case 7: kind = "machine"; break;
							default: break;
							}
							lua_pushstring(state, kind); lua_setfield(state, -2, "kind");
							lua_pushinteger(state, entry.scenario_object_index);
							lua_setfield(state, -2, "scenario_index");
							lua_rawseti(state, -2, ++name_count);
						}
					}
					lua_setfield(state, -2, "object_names");

					/* compiled scenario scripts (scenario->scripts) */
					lua_newtable(state);
					int script_count = 0;
					if(catalog->scripts.Count > 0 && catalog->scripts.Definitions &&
					   !IsBadReadPtr(catalog->scripts.Definitions,
					       sizeof(Yelo::TagGroups::hs_script) * catalog->scripts.Count))
					{
						const int limit = catalog->scripts.Count > 256
							? 256 : catalog->scripts.Count;
						for(int i = 0; i < limit; i++)
						{
							char sname[33];
							memcpy(sname, catalog->scripts.Definitions[i].name, 32);
							sname[32] = 0;
							if(!sname[0])
								continue;
							lua_newtable(state);
							lua_pushstring(state, sname); lua_setfield(state, -2, "name");
							lua_pushinteger(state, i); lua_setfield(state, -2, "index");
							lua_rawseti(state, -2, ++script_count);
						}
					}
					lua_setfield(state, -2, "scripts");

					/* 160b: trigger volumes (names for the master window catalog) */
					lua_newtable(state);
					int vol_count = 0;
					const int vol_total = TriggerVolumeCount();
					for(int v = 0; v < vol_total; v++)
					{
						char vname[33] = {0};
						if(!TriggerVolumeName(v, vname, sizeof(vname)))
							continue;
						lua_newtable(state);
						lua_pushstring(state, vname); lua_setfield(state, -2, "name");
						lua_pushinteger(state, v); lua_setfield(state, -2, "index");
						lua_rawseti(state, -2, ++vol_count);
					}
					lua_setfield(state, -2, "trigger_volumes");

					/* encounters/squads */
					lua_newtable(state);
					int enc_count = 0;
					const auto& enc_block = catalog->encounters;
					if(enc_block.count > 0 && enc_block.address &&
					   !IsBadReadPtr(enc_block.address,
					       sizeof(Yelo::TagGroups::s_encounter_catalog_raw) *
					       enc_block.count))
					{
						const auto* encounters = reinterpret_cast<
							const Yelo::TagGroups::s_encounter_catalog_raw*>(enc_block.address);
						const int limit = enc_block.count > 64 ? 64 : enc_block.count;
						for(int i = 0; i < limit; i++)
						{
							const auto& enc = encounters[i];
							char name[33];
							memcpy(name, enc.name, 32);
							name[32] = 0;
							lua_newtable(state);
							lua_pushstring(state, name); lua_setfield(state, -2, "name");
							lua_pushinteger(state, i); lua_setfield(state, -2, "index");
							lua_pushinteger(state, enc.team_index); lua_setfield(state, -2, "team_index");
							lua_pushnumber(state, enc.respawn_delay_lower);
							lua_setfield(state, -2, "respawn_delay_lower");
							lua_pushnumber(state, enc.respawn_delay_upper);
							lua_setfield(state, -2, "respawn_delay_upper");
							lua_pushinteger(state, enc.squads.count);
							lua_setfield(state, -2, "squad_count");
							lua_pushinteger(state, enc.platoons.count);
							lua_setfield(state, -2, "platoon_count");
							lua_pushinteger(state, enc.firing_positions.count);
							lua_setfield(state, -2, "firing_position_count");

							/* squads: name at +0x00, stride 0xE8 */
							lua_newtable(state);
							int sq_count = 0;
							if(enc.squads.count > 0 && enc.squads.address &&
							   !IsBadReadPtr(enc.squads.address,
							       sizeof(Yelo::TagGroups::s_squad_catalog_raw) *
							       enc.squads.count))
							{
								const auto* squads = reinterpret_cast<
									const Yelo::TagGroups::s_squad_catalog_raw*>(enc.squads.address);
								const int sq_limit = enc.squads.count > 64 ? 64 : enc.squads.count;
								for(int s = 0; s < sq_limit; s++)
								{
									char sname[33];
									memcpy(sname, squads[s].name, 32);
									sname[32] = 0;
									lua_newtable(state);
									lua_pushstring(state, sname); lua_setfield(state, -2, "name");
									lua_pushinteger(state, s); lua_setfield(state, -2, "index");
									lua_pushstring(state, name); lua_setfield(state, -2, "encounter");
									lua_rawseti(state, -2, ++sq_count);
								}
							}
							lua_setfield(state, -2, "squads");

							/* firing positions (position at +0x00, stride 0x18) */
							lua_newtable(state);
							int fp_count = 0;
							if(enc.firing_positions.count > 0 && enc.firing_positions.address &&
							   !IsBadReadPtr(enc.firing_positions.address,
							       sizeof(Yelo::TagGroups::s_firing_position_catalog_raw) *
							       enc.firing_positions.count))
							{
								const auto* positions = reinterpret_cast<
									const Yelo::TagGroups::s_firing_position_catalog_raw*>(
									    enc.firing_positions.address);
								const int fp_limit = enc.firing_positions.count > 64
									? 64 : enc.firing_positions.count;
								for(int f = 0; f < fp_limit; f++)
								{
									lua_newtable(state);
									lua_pushnumber(state, positions[f].position.x);
									lua_setfield(state, -2, "x");
									lua_pushnumber(state, positions[f].position.y);
									lua_setfield(state, -2, "y");
									lua_pushnumber(state, positions[f].position.z);
									lua_setfield(state, -2, "z");
									lua_pushinteger(state, positions[f].group_index);
									lua_setfield(state, -2, "group_index");
									lua_rawseti(state, -2, ++fp_count);
								}
							}
							lua_setfield(state, -2, "firing_positions");
							lua_rawseti(state, -2, ++enc_count);
						}
					}
					lua_setfield(state, -2, "encounters");
					return 1;
				}

				static int L_GetEncounterInfo(lua_State* state)
				{
					lua_newtable(state);
					const int index = static_cast<int>(luaL_checkinteger(state, 1));
					char name[33] = {0};
					int squad_count = 0;
					if(!MapReady() ||
					   !ScenarioCatalogEncounter(index, name, sizeof(name), &squad_count))
						return 1;
					lua_pushstring(state, name); lua_setfield(state, -2, "name");
					lua_pushinteger(state, static_cast<lua_Integer>(ScenarioCatalogEncounterFlags(index)));
					lua_setfield(state, -2, "flags");
					lua_pushboolean(state, ScenarioCatalogEncounter3D(index) ? 1 : 0);
					lua_setfield(state, -2, "three_d");
					lua_pushinteger(state, ScenarioCatalogFiringPositionCount(index));
					lua_setfield(state, -2, "firing_position_count");
					lua_pushinteger(state, squad_count);
					lua_setfield(state, -2, "squad_count");
					return 1;
				}

				static int L_GetSquadFlags(lua_State* state)
				{
					if(!MapReady())
					{
						lua_pushinteger(state, 0);
						return 1;
					}
					const int encounter = static_cast<int>(luaL_checkinteger(state, 1));
					const int squad = static_cast<int>(luaL_checkinteger(state, 2));
					lua_pushinteger(state, static_cast<lua_Integer>(
						ScenarioCatalogSquadFlags(encounter, squad)));
					return 1;
				}

				static int L_GetSquadFiringGroups(lua_State* state)
				{
					lua_newtable(state);
					if(!MapReady())
						return 1;
					const int encounter = static_cast<int>(luaL_checkinteger(state, 1));
					const int squad = static_cast<int>(luaL_checkinteger(state, 2));
					for(int i = 0; i < 8; i++)
					{
						lua_pushinteger(state, static_cast<lua_Integer>(
							ScenarioCatalogSquadFiringGroup(encounter, squad, i)));
						lua_rawseti(state, -2, i + 1);
					}
					lua_pushinteger(state, ScenarioCatalogSquadGroupCount(encounter, squad));
					lua_setfield(state, -2, "count");
					return 1;
				}

				static int L_GetCommandLists(lua_State* state)
				{
					lua_newtable(state);
					const int total = MapReady() ? ScenarioCatalogCommandListCount() : 0;
					int count = 0;
					for(int i = 0; i < total; i++)
					{
						char name[33] = {0};
						int flags = 0, commands = 0, points = 0;
						if(!ScenarioCatalogCommandListName(i, name, sizeof(name)) ||
						   !ScenarioCatalogCommandListInfo(i, &flags, &commands, &points))
							continue;
						lua_newtable(state);
						lua_pushstring(state, name); lua_setfield(state, -2, "name");
						lua_pushinteger(state, i); lua_setfield(state, -2, "index");
						lua_pushinteger(state, flags); lua_setfield(state, -2, "flags");
						lua_pushinteger(state, commands); lua_setfield(state, -2, "commands");
						lua_pushinteger(state, points); lua_setfield(state, -2, "points");
						lua_rawseti(state, -2, ++count);
					}
					return 1;
				}

				static int L_VehicleAiFlying(lua_State* state)
				{
					const unsigned long handle =
						static_cast<unsigned long>(luaL_checkinteger(state, 1));
					lua_pushboolean(state, IsVehicleAiFlying(handle) ? 1 : 0);
					return 1;
				}

				/* Fase 2A: firing positions by position+radius (uses OpenCE_Map_GetFiringPositions) */
				static int L_GetFiringPositions(lua_State* state)
				{
					if(!MapReady())
					{
						lua_newtable(state);
						return 1;
					}
					const float x = static_cast<float>(luaL_checknumber(state, 1));
					const float y = static_cast<float>(luaL_checknumber(state, 2));
					const float z = static_cast<float>(luaL_checknumber(state, 3));
					const float radius = static_cast<float>(luaL_checknumber(state, 4));

					const int max_count = 256;
					float xs[max_count], ys[max_count], zs[max_count];
					short groups[max_count], clusters[max_count];
					const int count = OpenCE_Map_GetFiringPositions(x, y, z, radius,
						xs, ys, zs, groups, clusters, max_count);

					lua_newtable(state);
					for(int i = 0; i < count; i++)
					{
						lua_newtable(state);
						lua_pushnumber(state, xs[i]); lua_setfield(state, -2, "x");
						lua_pushnumber(state, ys[i]); lua_setfield(state, -2, "y");
						lua_pushnumber(state, zs[i]); lua_setfield(state, -2, "z");
						lua_pushinteger(state, groups[i]); lua_setfield(state, -2, "group");
						lua_pushinteger(state, clusters[i]); lua_setfield(state, -2, "cluster");
						lua_rawseti(state, -2, i + 1);
					}
					return 1;
				}

				/* Fase 2A: scenery exclusion spheres (radius >= min_radius) */
				static int L_GetSceneryExclusions(lua_State* state)
				{
					if(!MapReady())
					{
						lua_newtable(state);
						return 1;
					}
					const float min_radius = static_cast<float>(luaL_checknumber(state, 1));

					const int max_count = 256;
					float xs[max_count], ys[max_count], zs[max_count], radii[max_count];
					const int count = OpenCE_Map_GetSceneryExclusions(min_radius,
						xs, ys, zs, radii, max_count);

					lua_newtable(state);
					for(int i = 0; i < count; i++)
					{
						lua_newtable(state);
						lua_pushnumber(state, xs[i]); lua_setfield(state, -2, "x");
						lua_pushnumber(state, ys[i]); lua_setfield(state, -2, "y");
						lua_pushnumber(state, zs[i]); lua_setfield(state, -2, "z");
						lua_pushnumber(state, radii[i]); lua_setfield(state, -2, "radius");
						lua_rawseti(state, -2, i + 1);
					}
					return 1;
				}

				void RegisterApi(void* state)
				{
					lua_State* L = static_cast<lua_State*>(state);
					if(!L)
						return;
					static const luaL_Reg functions[] = {
						{ "raycast_solid",     L_RaycastSolid },
						{ "get_map_name",      L_GetMapName },
						{ "map_ready",         L_MapReady },
						{ "los_clear",         L_LosClear },
						{ "get_entities",      L_GetEntities },
						{ "get_projectiles",   L_GetProjectiles },
						{ "get_scenario_catalog", L_GetScenarioCatalog },
						{ "get_encounter_info",  L_GetEncounterInfo },
						{ "get_firing_positions", L_GetFiringPositions },
						{ "get_squad_flags",     L_GetSquadFlags },
						{ "get_squad_firing_groups", L_GetSquadFiringGroups },
						{ "get_command_lists",   L_GetCommandLists },
						{ "vehicle_ai_flying",   L_VehicleAiFlying },
						{ "firing_positions",  L_GetFiringPositions },
						{ "scenery_exclusions", L_GetSceneryExclusions },
						{ "is_our_bot",        L_IsOurBot },
						{ "get_squad_script",  L_GetSquadScript },
						{ "get_squad_trigger_volume", L_GetSquadTriggerVolume },
						{ "test_volume",       L_TestVolume },
						{ "can_biped_use_weapon", L_CanBipedUseWeapon },
						{ "get_loaded_weapons", L_GetLoadedWeapons },
						{ "get_native_scripts_dir", L_GetNativeScriptsDir },
						{ "get_object_address", L_GetObjectAddress },
						{ "set_bot_nav_goal",  L_SetBotNavGoal },
						{ "clear_bot_nav_goal",L_ClearBotNavGoal },
						{ "get_collisions",    L_GetCollisions },
						{ "forge_list",        L_ForgeList },
						{ "forge_spawn",       L_ForgeSpawn },
						{ "forge_delete",      L_ForgeDelete },
						{ "forge_set_transform", L_ForgeSetTransform },
						{ "forge_get_tags",    L_ForgeGetTags },
						{ "forge_touch",       L_ForgeTouch },
						{ "forge_paths",       L_ForgePaths },
						{ "forge_clear",       L_ForgeClear },
						{ "get_nav_version",   L_NavVersion },
						{ "hunt",              L_Hunt },
						{ NULL, NULL }
					};
					luaL_newlib(L, functions);
					lua_setglobal(L, "opence");

					char scripts[MAX_PATH] = {}, nav[MAX_PATH] = {}, forge[MAX_PATH] = {};
					FolderPaths(scripts, sizeof(scripts), nav, sizeof(nav), forge, sizeof(forge));
				}

				void OnMapLoad()
				{
					memset(g_goals, 0, sizeof(g_goals));
					memset(g_events, -1, sizeof(g_events));
					memset(g_jump_cooldown, 0, sizeof(g_jump_cooldown));
					memset(g_blocked, 0, sizeof(g_blocked));
					g_event_write = 0;
					/* §158: the objects themselves die with the old map; drop
					   the stale registry without calling object_delete on them */
					for(int i = 0; i < k_maximum_forge_objects; i++)
						memset(&g_forge[i], 0, sizeof(g_forge[i]));
					g_last_spawn = Yelo::datum_index::null;
					strcpy_s(g_map_name, sizeof(g_map_name), CurrentMapName());
				}

				void Dispose()
				{
					memset(g_goals, 0, sizeof(g_goals));
					g_pending_action = 0;
				}
			};
		};
	};
};
