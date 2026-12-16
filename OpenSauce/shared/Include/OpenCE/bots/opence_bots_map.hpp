/*
 * OpenCE bots -> OpenSauce: the map's tactical layer (Fase 4, hito 4A).
 *
 * The map's places a bot fights over, read out of the live scenario tag
 * (BOTS_AI_UPGRADE_PLAN.md, section 1):
 *
 *  - netgame_flags: the CTF teams' flags (stands), the king of the hill's
 *    hill, and the teleporters' sources and targets (the bots use the
 *    pairs as shortcuts, as the OpenCE port's bots do).
 *
 *  - netgame_equipment: where the map spawns its weapons, grenades and
 *    powerups (the overshields, the active camouflages), with each one's
 *    live object (runtime_object_index, which the engine fills in and
 *    takes away as the items spawn and are picked up).
 *
 *  - player_starting_locations: the teams' spawn points (the bases of a
 *    team game, the map's ends of a free for all).
 *
 *  - trigger_volumes: the scenario's named volumes, tested with the same
 *    axis-aligned / oriented test the game's scenario code does.
 *
 * The header is neutral on purpose (like opence_bots_path.h): it carries
 * no engine type, so that it may be included from anywhere. The reading
 * side (opence_bots_map.cpp) reads the live TagGroups::scenario through
 * BlamLib and copies the fields one by one, never casting.
 *
 * Nothing here writes to the engine: the layer only reads the map and
 * answers the waypoint questions. It is driven by the module's map
 * lifecycle (OnMapLoad with InitializeForNewMap, Reset with
 * DisposeFromOldMap, Tick once a game tick) and by ChooseGlobalWaypoint
 * when a bot has no nearer business (a fight, an objective it carries).
 */
#ifndef OPENCE_BOTS_MAP_HPP
#define OPENCE_BOTS_MAP_HPP

/* ------------------------------------------------------------------ */
/* the neutral elements                                                */
/* ------------------------------------------------------------------ */

namespace Yelo
{
	namespace OpenCE
	{
		namespace Bots
		{
			namespace Map
			{
				/* a point in the map's space (three floats, the layout of
				   the engine's real_point3d: pass one across, the fields
				   are read one by one) */
				struct s_point3d
				{
					float x, y, z;
				};

				/* what a landmark is */
				enum landmark_kind
				{
					_landmark_none = 0,

					/* a base: the CTF stand of a team, or a team's spawn
					   cluster of a team game */
					_landmark_base,
					/* the king of the hill's hill (a netgame flag of the
					   hill's type) */
					_landmark_hill,
					/* a weapon the map spawns (heavy ones carry a priority) */
					_landmark_weapon,
					/* a powerup or grenades the map spawns (the overshields,
					   the active camouflages, the health packs) */
					_landmark_powerup,
					/* a free for all's spawn point (a starting location of
					   no team) */
					_landmark_spawn,
					/* a teleporter's entrance (its exit is the landmark it
					   leads to) */
					_landmark_teleporter,

					k_landmark_kind_count
				};

				/* what a bot is playing (the module's roles; the map layer
				   only weighs destinations by them) */
				enum bot_role
				{
					_bot_role_none = 0,
					_bot_role_attacker,		/* goes at the enemy's base */
					_bot_role_roamer,		/* slayer: roams the map's places */
					_bot_role_defender,		/* keeps its own base */
					_bot_role_flanker,		/* takes the long way round */

					k_bot_role_count
				};

				/* one place of the map */
				struct s_landmark
				{
					short kind;						/* landmark_kind */
					short team_index;				/* -1 for none (a spawn, a hill) */
					short priority;					/* how much a bot wants it (weapons: heavy > light) */
					short game_types[4];			/* the scenario netgame types it spawns in (-1 all) */

					s_point3d position;				/* on the ground */

					long surface_index;				/* the walkable surface under it (-1 none yet) */

					/* the live item of an equipment landmark, as the datum's
					   handle (0 for none; refreshed every Tick) */
					unsigned long live_object_handle;

					/* the item_collection tag the equipment spawns from, as
					   the tag datum's handle (0 none); the weapon layer of
					   hito 4B classifies and prioritises from it */
					unsigned long item_collection_tag_handle;
				};

				/* what a bot is, when it asks for a waypoint */
				struct s_bot_context
				{
					s_point3d position;				/* where the bot stands */

					short team_index;				/* the bot's team (-1 free for all) */
					short role;						/* bot_role */
					short game_type;				/* the scenario netgame type of the running game */
					short carrying_objective;		/* 1 when the bot carries a flag or a ball */
				};

				/* ------------------------------------------------------------------ */
				/* the lifecycle                                                       */
				/* ------------------------------------------------------------------ */

				/* the map is loaded: read the scenario's places (called from
				   the module's InitializeForNewMap) */
				void OnMapLoad();

				/* the map is gone: forget everything (DisposeFromOldMap) */
				void Reset();

				/* one game tick: refresh the live objects of the equipment
				   landmarks (the engine spawns and takes the items away) */
				void Tick();

				/* ------------------------------------------------------------------ */
				/* the questions                                                       */
				/* ------------------------------------------------------------------ */

				/* the map's landmarks, count and all (NULL never: an empty
				   map has a count of 0) */
				const s_landmark* Landmarks(long* out_count);

				/* the strategic destination of a bot: the enemy's base (or
				   its own, for a defender), the hill, a heavy weapon's spawn
				   the map still holds, a spawn point of the enemy, or a
				   teleporter's pair. Returns false when the map has nothing
				   to offer (and the bot keeps what it was doing) */
				bool ChooseGlobalWaypoint(const s_bot_context& bot, s_point3d* out_goal, long* out_surface_index);

				/* whether a point stands in the scenario's trigger volume
				   [volume_index] (the same axis-aligned and oriented test
				   the game's scenario code does; a volume out of range is
				   no volume) */
				bool TestTriggerVolume(int volume_index, const s_point3d& position);

				/* the first point of the walkable path from a place to another,
				   over the map's collision BSP (the pathfinder): walls are
				   walked around instead of pushed against. False when there is
				   no path (the caller may steer straight). */
				bool PathStep(const s_point3d& from, const s_point3d& to, s_point3d* out_step);

				/* the same, cached per bot (0..15): the search is only run
				   when the bot has no path, when the destination moved more
				   than 3.5 u, or every 15 ticks (staggered by the bot's
				   index). Every other tick it returns the cached waypoint,
				   which keeps 15 bots at 60 fps. */
				bool PathStepForBot(int bot_index, const s_point3d& from, const s_point3d& to,
					s_point3d* out_step);

				/* forgets a bot's cached path (a stuck bot searches again) */
				void InvalidatePathForBot(int bot_index);

				/* how many trigger volumes the scenario has */
				int TriggerVolumeCount();

				/* §158B: the map is fully loaded (the cache header names a
				   real level and both the scenario and its structure BSP
				   are in memory). False during the loading screen, in the
				   main menu and in the lobby: no tag, object or BSP call of
				   the mod may run while this is false. */
				bool IsMapLoaded();

				/* the map being played is a campaign (singleplayer) one.
				   Requires IsMapLoaded(): the loading screen used to read as
				   a campaign map (the scenario type was still zero) and the
				   campaign pipeline ran on a multiplayer map load. */
				bool IsCampaign();

				/* ------------------------------------------------------------------ */
				/* tactical overlay (Fase 2A)                                          */
				/* ------------------------------------------------------------------ */

				/* firing position query: reads live scenario's encounters block
				   (s_encounter_definition 0xB0 -> firing_positions +0x5C, stride 0x18) */
				int GetFiringPositions(float x, float y, float z, float radius,
				                       float* out_x, float* out_y, float* out_z,
				                       short* out_group, short* out_cluster, int max_count);

				/* scenery exclusion query: reads live scenario's scenery_palette
				   and scenery placements; computes bounding radius from model/
				   collision definition; returns spheres with radius >= min_radius */
				int GetSceneryExclusions(float min_radius,
				                         float* out_x, float* out_y, float* out_z,
				                         float* out_radius, int max_count);
			};
		};
	};
};

/* C-linkage declarations for Lua bridge (Fase 2A) */
extern "C" {
	int OpenCE_Map_GetFiringPositions(float x, float y, float z, float radius,
	                                  float* out_x, float* out_y, float* out_z,
	                                  short* out_group, short* out_cluster, int max_count);
	int OpenCE_Map_GetSceneryExclusions(float min_radius,
	                                    float* out_x, float* out_y, float* out_z,
	                                    float* out_radius, int max_count);
}

#endif /* OPENCE_BOTS_MAP_HPP */
