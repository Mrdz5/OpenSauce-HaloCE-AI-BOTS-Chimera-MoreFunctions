/*
 * OpenCE bots -> OpenSauce: the map's tactical layer (Fase 4, hito 4A).
 *
 * Reads the live scenario tag's places when the map loads, keeps the
 * equipment's live objects fresh every tick, and answers the strategic
 * waypoint questions of a bot (the enemy's base, the hill, a heavy
 * weapon still on the map, a spawn of the enemy to watch, a teleporter).
 *
 * Everything is read from the engine and translated field by field into
 * the neutral s_landmark of opence_bots_map.hpp (never cast): the same
 * discipline as opence_bots_pathfinder.cpp's. Nothing here writes to the
 * engine, and nothing here is on the bots' hot path: the map is read
 * once on load, the live objects once a tick, and a waypoint is asked
 * for when a bot has nothing nearer to do.
 *
 * The walkable surface under every landmark is found over the same
 * boundary the pathfinder serves (opence_bots_path.h): the surfaces'
 * walkability bit and their vertex rings, walked the way the game's own
 * collision code walks a surface's ring.
 *
 * The equipment's content (weapon, powerup, grenades) is classified from
 * the item_collection tag's name, the way the OpenCE port's bots weigh
 * weapons from their tags' names (port/linux/game/bots.c,
 * bots_weapon_value_compute): the stock maps' collections carry the
 * words. The weapon layer of hito 4B refines this from the collection's
 * own items (through opence_bots_tags.cpp) and the priorities.
 */
#include "Common/Precompile.hpp"

#include <blamlib/Halo1/scenario/scenario.hpp>
#include <blamlib/Halo1/scenario/scenario_definitions.hpp>
#include <blamlib/Halo1/scenario/scenario_object_definitions_structures.hpp>
#include <blamlib/Halo1/objects/object_definitions.hpp>
#include <blamlib/Halo1/models/collision_model_definitions.hpp>
#include <blamlib/Halo1/models/model_definitions.hpp>
#include <blamlib/Halo1/cache/cache_files_globals.hpp>
#include <blamlib/Halo1/cache/cache_files.hpp>
#include <blamlib/Halo1/game/game_time.hpp>
#include <blamlib/tag_files/tag_groups_base.hpp>

#include "OpenCE/bots/opence_bots_map.hpp"
#include "OpenCE/bots/opence_bots_path.h"

#include <math.h>
#include <string.h>
#include <vector>

namespace Yelo
{
	namespace OpenCE
	{
		namespace Bots
		{
			namespace Map
			{
				/* ------------------------------------------------------------------ */
				/* constants and state                                                 */
				/* ------------------------------------------------------------------ */

				/* the most places a map's layer keeps (the stock maps have
				   some dozens: a few flags, some spawns of equipment, up to
				   32 starting locations, the volumes aside) */
				static const long k_maximum_landmarks = 256;
				/* the most edges of a surface's ring (the pathfinder's own
				   bound: Graph::k_maximum_edges_per_surface) */
				static const int k_maximum_ring_edges = 64;
				/* team index of "no team" (a free for all's places) */
				static const short k_team_none = -1;

				/* the map's places */
				static std::vector<s_landmark> g_landmarks;
				/* where an equipment landmark's live object comes from: the
				   scenario block the landmark was read from */
				struct s_equipment_ref
				{
					long landmark_index;
					long block_index;
				};
				static std::vector<s_equipment_ref> g_equipment_refs;
				/* for a teleporter landmark: the landmark of its exit (-1
				   none: a source with no target) */
				static std::vector<long> g_teleporter_targets;

				/* whether the map's places are read (and of which map) */
				static const void* g_scenario_read = nullptr;

				/* the round robin that spreads bots over equal candidates */
				static unsigned long g_waypoint_rotation = 0;

				/* the per-bot path cache of PathStepForBot */
				static const int k_maximum_cached_bots = 16;
				static const int k_cached_path_steps = OPENCE_BOTS_PATH_MAXIMUM_NODES;
				static const float k_path_destination_tolerance = 3.5f;
				static const long k_path_recalc_ticks = 15;

				struct s_cached_path
				{
					bool valid;
					float destination[3];
					long next_recalc_tick;
					int count;
					struct opence_bots_path_step steps[k_cached_path_steps];
				};
				static s_cached_path g_cached_paths[k_maximum_cached_bots];

				/* ------------------------------------------------------------------ */
				/* small helpers                                                       */
				/* ------------------------------------------------------------------ */

				static float DistanceSquared(const s_point3d& a, const s_point3d& b)
				{
					float dx = a.x - b.x;
					float dy = a.y - b.y;
					float dz = a.z - b.z;

					return dx*dx + dy*dy + dz*dz;
				}

				/* whether the equipment (or the starting location) spawns in
				   the game being played: the same match the engine's
				   netgame_verify_equipment does with match_game_type (the
				   four slots of the entry against the running type, with the
				   "all games" slots matching the rest) */
				static bool GameTypeMatches(short game_type, const short (&entry_types)[4])
				{
					using namespace Yelo::Enums;

					long index;

					if(game_type < 0)
						return true;	/* the caller does not care (yet) */

					for(index = 0; index < 4; index++)
					{
						/* the layer's own sentinel: -1 in a slot is "every
						   game" (the bases and the teleporters carry it) */
						if(entry_types[index] < 0)
							return true;

						switch(entry_types[index])
						{
						case _scenario_netgame_type_all_games:
							return true;
						case _scenario_netgame_type_all_except_ctf:
							return game_type != _scenario_netgame_type_ctf;
						case _scenario_netgame_type_all_except_ctf_y_race:
							return game_type != _scenario_netgame_type_ctf &&
								game_type != _scenario_netgame_type_race;
						default:
							if(entry_types[index] == game_type)
								return true;
							break;
						}
					}

					return false;
				}

				/* the substring test the port's bots weigh weapons with */
				static bool NameContains(const char* name, const char* substring)
				{
					return name && substring && strstr(name, substring) != NULL;
				}

				/* what an item_collection's name says it spawns, and how much
				   a bot wants it (the port's weapons' values:
				   port/linux/game/bots.c, bots_weapon_value_compute) */
				static void ClassifyEquipment(const char* name, short& out_kind, short& out_priority)
				{
					out_kind = _landmark_weapon;
					out_priority = 4;	/* the port's default value */

					if(!name)
						return;

					/* powerups and grenades first (a name with both a weapon's
					   and a powerup's word is not a thing) */
					if(NameContains(name, "overshield"))
					{
						out_kind = _landmark_powerup;
						out_priority = 8;
						return;
					}
					if(NameContains(name, "camo") || NameContains(name, "camouflage"))
					{
						out_kind = _landmark_powerup;
						out_priority = 7;
						return;
					}
					if(NameContains(name, "health"))
					{
						out_kind = _landmark_powerup;
						out_priority = 5;
						return;
					}
					if(NameContains(name, "grenade"))
					{
						out_kind = _landmark_powerup;
						out_priority = 6;
						return;
					}

					/* the weapons, the heavier the dearer */
					if(NameContains(name, "rocket"))			{ out_priority = 9; return; }
					if(NameContains(name, "sniper"))			{ out_priority = 8; return; }
					if(NameContains(name, "shotgun"))			{ out_priority = 8; return; }
					if(NameContains(name, "fuel rod"))			{ out_priority = 7; return; }
					if(NameContains(name, "plasma_cannon"))		{ out_priority = 7; return; }
					if(NameContains(name, "pistol"))			{ out_priority = 7; return; }
					if(NameContains(name, "assault rifle"))		{ out_priority = 6; return; }
					if(NameContains(name, "needler"))			{ out_priority = 5; return; }
					if(NameContains(name, "plasma rifle"))		{ out_priority = 5; return; }
					if(NameContains(name, "flamethrower"))		{ out_priority = 4; return; }
					if(NameContains(name, "plasma pistol"))		{ out_priority = 3; return; }

					/* the flags, the balls and the skulls are no landmark: a
					   collection named so carries the game's own objective */
					if(NameContains(name, "flag") || NameContains(name, "ball") || NameContains(name, "skull"))
					{
						out_kind = _landmark_none;
						out_priority = 0;
						return;
					}
				}

				/* ------------------------------------------------------------------ */
				/* the walkable surface under a place                                  */
				/* ------------------------------------------------------------------ */

				/* the walkable surface whose polygon is nearest to the point
				   (-1 when the map's graph has no walkable surface). The
				   surface's ring is walked the way the game's collision code
				   walks it: the edge's side this surface is on gives the
				   vertex and the next edge
				   (source/physics/collision_bsp.c:439 of OpenCE) */
				static long ResolveSurfaceIndex(const s_point3d& point)
				{
					long surface_count = opence_bots_bsp_surface_count();
					long best_surface = -1;
					float best_distance = 0.0f;
					long index;

					if(surface_count <= 0)
						return -1;

					for(index = 0; index < surface_count; index++)
					{
						struct opence_bots_bsp_surface surface;
						unsigned char pathfinding_flags = opence_bots_bsp_get_pathfinding_flags(index);

						if((pathfinding_flags & (1 << opence_bots_pathfinding_surface_walkable_bit)) == 0)
							continue;
						if(!opence_bots_bsp_get_surface(index, &surface))
							continue;

						{
							float centroid_x = 0.0f, centroid_y = 0.0f, centroid_z = 0.0f;
							int corners = 0;
							long edge_index = surface.first_edge_index;
							int walked = 0;

							/* the ring: from the surface's first edge, the way
							   round it, until it comes back (or the bound) */
							do
							{
								struct opence_bots_bsp_edge edge;
								int side;
								struct opence_bots_bsp_vertex vertex;

								if(edge_index < 0 || !opence_bots_bsp_get_edge(edge_index, &edge))
									break;

								side = (edge.surface_indices[1] == index) ? 1 : 0;
								if(!opence_bots_bsp_get_vertex(edge.vertex_indices[side], &vertex))
									break;

								centroid_x += vertex.point[0];
								centroid_y += vertex.point[1];
								centroid_z += vertex.point[2];
								corners++;

								edge_index = edge.edge_indices[side];
								walked++;
							} while(edge_index != surface.first_edge_index && walked < k_maximum_ring_edges);

							if(corners > 0)
							{
								s_point3d centroid;
								float distance;

								centroid.x = centroid_x / corners;
								centroid.y = centroid_y / corners;
								centroid.z = centroid_z / corners;

								/* the height weighs double: a place stands on
								   the floor it is over, not on the one under a
								   bridge a height below */
								{
									s_point3d weighted = centroid;

									weighted.z = point.z + (centroid.z - point.z) * 2.0f;
									distance = DistanceSquared(point, weighted);
								}

								if(best_surface == -1 || distance < best_distance)
								{
									best_surface = index;
									best_distance = distance;
								}
							}
						}
					}

					return best_surface;
				}

				/* ------------------------------------------------------------------ */
				/* the lifecycle                                                       */
				/* ------------------------------------------------------------------ */

				void Reset()
				{
					g_landmarks.clear();
					g_equipment_refs.clear();
					g_teleporter_targets.clear();
					g_scenario_read = nullptr;
					g_waypoint_rotation = 0;

					for(int index = 0; index < k_maximum_cached_bots; index++)
					{
						g_cached_paths[index].valid = false;
						g_cached_paths[index].count = 0;
						g_cached_paths[index].next_recalc_tick = -1;
					}
				}

				void OnMapLoad()
				{
					const Yelo::TagGroups::scenario* scenario = Yelo::Scenario::Scenario();
					long index;

					/* a scenario already read (the same map re-initialised):
					   the places are the same */
					if(scenario != NULL && scenario == g_scenario_read)
						return;

					Reset();

					if(!scenario || scenario->type != Yelo::Enums::_scenario_type_multiplayer)
						return;

					g_scenario_read = scenario;

					/* ---- the netgame flags: bases, hills, teleporters ---- */
					for(index = 0; index < scenario->netgame_flags.Count; index++)
					{
						const Yelo::TagGroups::scenario_netpoint& flag = scenario->netgame_flags[index];

						if(g_landmarks.size() >= k_maximum_landmarks)
							break;

						switch(flag.type)
						{
						case Yelo::Enums::_scenario_netgame_flag_ctf_flag:
							/* the teams' stands (a stand of every team: -1 is
							   no team's, and is left out) */
							if(flag.team_index >= 0)
							{
								s_landmark landmark;

								landmark.kind = _landmark_base;
								landmark.team_index = flag.team_index;
								landmark.priority = 10;
								landmark.game_types[0] = static_cast<short>(Yelo::Enums::_scenario_netgame_type_ctf);
								landmark.game_types[1] = landmark.game_types[2] = landmark.game_types[3] = 0;
								landmark.position.x = flag.position.x;
								landmark.position.y = flag.position.y;
								landmark.position.z = flag.position.z;
								landmark.surface_index = -1;
								landmark.live_object_handle = 0;
								landmark.item_collection_tag_handle = 0;

								g_landmarks.push_back(landmark);
							}
							break;

						case Yelo::Enums::_scenario_netgame_flag_hill:
							{
								s_landmark landmark;

								landmark.kind = _landmark_hill;
								landmark.team_index = k_team_none;
								landmark.priority = 9;
								landmark.game_types[0] = static_cast<short>(Yelo::Enums::_scenario_netgame_type_koth);
								landmark.game_types[1] = landmark.game_types[2] = landmark.game_types[3] = 0;
								landmark.position.x = flag.position.x;
								landmark.position.y = flag.position.y;
								landmark.position.z = flag.position.z;
								landmark.surface_index = -1;
								landmark.live_object_handle = 0;
								landmark.item_collection_tag_handle = 0;

								g_landmarks.push_back(landmark);
							}
							break;

						case Yelo::Enums::_scenario_netgame_flag_teleporter_source:
							/* the source is the landmark; its exit is found
							   just after (the pairs are matched by team, the
							   way the port's bots match them) */
							{
								s_landmark landmark;
								long target_index = -1;
								long search;

								for(search = 0; search < scenario->netgame_flags.Count; search++)
								{
									const Yelo::TagGroups::scenario_netpoint& target = scenario->netgame_flags[search];

									if(target.type == Yelo::Enums::_scenario_netgame_flag_teleporter_target &&
										target.team_index == flag.team_index)
									{
										target_index = static_cast<long>(g_landmarks.size());
										break;
									}
								}

								landmark.kind = _landmark_teleporter;
								landmark.team_index = k_team_none;
								landmark.priority = 2;
								landmark.game_types[0] = -1;	/* every game */
								landmark.game_types[1] = landmark.game_types[2] = landmark.game_types[3] = 0;
								landmark.position.x = flag.position.x;
								landmark.position.y = flag.position.y;
								landmark.position.z = flag.position.z;
								landmark.surface_index = -1;
								landmark.live_object_handle = 0;
								landmark.item_collection_tag_handle = 0;

								g_landmarks.push_back(landmark);
								g_teleporter_targets.push_back(target_index);
							}
							break;

						default:
							break;
						}
					}

					/* ---- the netgame equipment: weapons, grenades, powerups ---- */
					for(index = 0; index < scenario->netgame_equipment.Count; index++)
					{
						const Yelo::TagGroups::scenario_netgame_equipment& equipment = scenario->netgame_equipment[index];

						if(g_landmarks.size() >= k_maximum_landmarks)
							break;

						{
							s_landmark landmark;
							short kind, priority;
							const char* name = Yelo::blam::tag_try_get_name(equipment.item_collection.tag_index);

							ClassifyEquipment(name, kind, priority);
							if(kind == _landmark_none)
								continue;

							landmark.kind = kind;
							landmark.team_index = k_team_none;
							landmark.priority = priority;
							landmark.game_types[0] = static_cast<short>(equipment.game_types[0]);
							landmark.game_types[1] = static_cast<short>(equipment.game_types[1]);
							landmark.game_types[2] = static_cast<short>(equipment.game_types[2]);
							landmark.game_types[3] = static_cast<short>(equipment.game_types[3]);
							landmark.position.x = equipment.position.x;
							landmark.position.y = equipment.position.y;
							landmark.position.z = equipment.position.z;
							landmark.surface_index = -1;
							landmark.live_object_handle = !equipment.runtime_object_index.IsNull()
								? equipment.runtime_object_index.handle
								: 0;
							landmark.item_collection_tag_handle = !equipment.item_collection.tag_index.IsNull()
								? equipment.item_collection.tag_index.handle
								: 0;

							{
								s_equipment_ref reference;

								reference.landmark_index = static_cast<long>(g_landmarks.size());
								reference.block_index = index;

								g_equipment_refs.push_back(reference);
							}

							g_landmarks.push_back(landmark);
						}
					}

					/* ---- the starting locations: the spawns, and the teams' bases ---- */
					{
						/* the teams found, and where each team's locations
						   added up to (a base is where a team's spawns are) */
						float team_sum_x[8] = { 0 };
						float team_sum_y[8] = { 0 };
						float team_sum_z[8] = { 0 };
						int team_locations[8] = { 0 };
						const long k_maximum_teams = 8;
						long team;

						for(index = 0; index < scenario->player_starting_locations.Count; index++)
						{
							const Yelo::TagGroups::scenario_player& location = scenario->player_starting_locations[index];

							if(g_landmarks.size() >= k_maximum_landmarks)
								break;

							{
								s_landmark landmark;
								short team_index = static_cast<short>(location.team_designator);

								/* a spawn point of the location's team (or of
								   no team: the free for all's starts) */
								landmark.kind = _landmark_spawn;
								landmark.team_index = team_index < 0 ? k_team_none : team_index;
								landmark.priority = 1;
								landmark.game_types[0] = static_cast<short>(location.game_types[0]);
								landmark.game_types[1] = static_cast<short>(location.game_types[1]);
								landmark.game_types[2] = static_cast<short>(location.game_types[2]);
								landmark.game_types[3] = static_cast<short>(location.game_types[3]);
								landmark.position.x = location.position.x;
								landmark.position.y = location.position.y;
								landmark.position.z = location.position.z;
								landmark.surface_index = -1;
								landmark.live_object_handle = 0;
								landmark.item_collection_tag_handle = 0;

								g_landmarks.push_back(landmark);

								/* and it adds to its team's base */
								if(team_index >= 0 && team_index < k_maximum_teams)
								{
									team_sum_x[team_index] += location.position.x;
									team_sum_y[team_index] += location.position.y;
									team_sum_z[team_index] += location.position.z;
									team_locations[team_index]++;
								}
							}
						}

						/* a team game: two teams' bases at least. The bases
						   already read from the CTF flags stay (they are the
						   flags' own stands); the teams without a flag stand
						   get theirs at their spawns' middle */
						bool team_game = false;
						{
							int teams_with_locations = 0;

							for(team = 0; team < k_maximum_teams; team++)
								if(team_locations[team] > 0)
									teams_with_locations++;

							team_game = teams_with_locations >= 2;
						}

						if(team_game)
						{
							bool has_ctf_stand[8] = { false };

							for(index = 0; index < static_cast<long>(g_landmarks.size()); index++)
							{
								const s_landmark& landmark = g_landmarks[index];

								if(landmark.kind == _landmark_base && landmark.team_index >= 0 && landmark.team_index < k_maximum_teams)
									has_ctf_stand[landmark.team_index] = true;
							}

							for(team = 0; team < k_maximum_teams; team++)
							{
								if(team_locations[team] <= 0 || has_ctf_stand[team])
									continue;
								if(g_landmarks.size() >= k_maximum_landmarks)
									break;

								{
									s_landmark landmark;

									landmark.kind = _landmark_base;
									landmark.team_index = static_cast<short>(team);
									landmark.priority = 10;
									landmark.game_types[0] = -1;	/* every game */
									landmark.game_types[1] = landmark.game_types[2] = landmark.game_types[3] = 0;
									landmark.position.x = team_sum_x[team] / team_locations[team];
									landmark.position.y = team_sum_y[team] / team_locations[team];
									landmark.position.z = team_sum_z[team] / team_locations[team];
									landmark.surface_index = -1;
									landmark.live_object_handle = 0;
									landmark.item_collection_tag_handle = 0;

									g_landmarks.push_back(landmark);
								}
							}
						}
					}

					/* ---- the walkable surface under every place ---- */
					for(index = 0; index < static_cast<long>(g_landmarks.size()); index++)
						g_landmarks[index].surface_index = ResolveSurfaceIndex(g_landmarks[index].position);
				}

				void Tick()
				{
					const Yelo::TagGroups::scenario* scenario = Yelo::Scenario::Scenario();
					long index;

					if(!scenario || scenario != g_scenario_read)
						return;

					/* the engine spawns the items and takes them away: the
					   landmarks' live objects are read again (a read: nothing
					   is written) */
					for(index = 0; index < static_cast<long>(g_equipment_refs.size()); index++)
					{
						const s_equipment_ref& reference = g_equipment_refs[index];
						const Yelo::TagGroups::scenario_netgame_equipment& equipment =
							scenario->netgame_equipment[reference.block_index];

						g_landmarks[reference.landmark_index].live_object_handle =
							!equipment.runtime_object_index.IsNull()
								? equipment.runtime_object_index.handle
								: 0;
					}
				}

				/* ------------------------------------------------------------------ */
				/* the questions                                                       */
				/* ------------------------------------------------------------------ */

				const s_landmark* Landmarks(long* out_count)
				{
					if(out_count)
						*out_count = static_cast<long>(g_landmarks.size());

					return g_landmarks.empty() ? NULL : &g_landmarks[0];
				}

				/* the nearest landmark of a kind and a team (-1 none). The
				   landmark's game types are matched against the game being
				   played (a CTF stand is no place of a slayer game) */
				static long NearestLandmark(short kind, short team_index, const s_point3d& position,
					bool teams_matter, bool must_be_live, short game_type)
				{
					long best_index = -1;
					float best_distance = 0.0f;
					long index;

					for(index = 0; index < static_cast<long>(g_landmarks.size()); index++)
					{
						const s_landmark& landmark = g_landmarks[index];

						if(landmark.kind != kind)
							continue;
						if(!GameTypeMatches(game_type, landmark.game_types))
							continue;
						if(teams_matter)
						{
							if(team_index >= 0 && landmark.team_index == team_index)
								continue;		/* the same team's: not an enemy place */
							if(team_index < 0 && landmark.team_index >= 0)
								continue;		/* a free for all's bot: no team's places */
						}
						if(must_be_live && landmark.live_object_handle == 0)
							continue;			/* spawned out, or taken */

						{
							float distance = DistanceSquared(position, landmark.position);

							if(best_index == -1 || distance < best_distance)
							{
								best_index = index;
								best_distance = distance;
							}
						}
					}

					return best_index;
				}

				void InvalidatePathForBot(int bot_index)
				{
					if(bot_index < 0 || bot_index >= k_maximum_cached_bots)
						return;

					g_cached_paths[bot_index].valid = false;
					g_cached_paths[bot_index].count = 0;
					g_cached_paths[bot_index].next_recalc_tick = -1;
				}

				bool ChooseGlobalWaypoint(const s_bot_context& bot, s_point3d* out_goal, long* out_surface_index)
				{
					long chosen = -1;

					if(g_landmarks.empty() || !out_goal)
						return false;

					/* the kinds the bot may be sent to, by what it is */
					do
					{
						/* a bot carrying the flag or the ball goes home, and
						   so does a defender (the port's bots: a flag it
						   carries takes it to its stand) */
						if(bot.carrying_objective || bot.role == _bot_role_defender)
						{
							long own_base = -1;
							long index;

							for(index = 0; index < static_cast<long>(g_landmarks.size()); index++)
							{
								const s_landmark& landmark = g_landmarks[index];

								if(landmark.kind != _landmark_base)
									continue;
								if(!GameTypeMatches(bot.game_type, landmark.game_types))
									continue;
								if(landmark.team_index != bot.team_index)
									continue;

								own_base = index;
								break;
							}

							/* a free for all has no bases: the farthest spawn
							   from where it stands will do (a corner to hold) */
							if(own_base == -1 && bot.team_index < 0)
							{
								float best_distance = -1.0f;

								for(index = 0; index < static_cast<long>(g_landmarks.size()); index++)
								{
									const s_landmark& landmark = g_landmarks[index];

									if(landmark.kind != _landmark_spawn)
										continue;
									if(!GameTypeMatches(bot.game_type, landmark.game_types))
										continue;

									{
										float distance = DistanceSquared(bot.position, landmark.position);

										if(distance > best_distance)
										{
											best_distance = distance;
											own_base = index;
										}
									}
								}
							}

							chosen = own_base;
							break;
						}

						/* king of the hill: every bot that fights goes at the
						   hill (the nearest of them) */
						if(bot.game_type == Yelo::Enums::_scenario_netgame_type_koth)
						{
							chosen = NearestLandmark(_landmark_hill, k_team_none, bot.position, false, false, bot.game_type);
							break;
						}

						/* an attacker or a flanker goes at the enemy's base */
						if(bot.role == _bot_role_attacker || bot.role == _bot_role_flanker)
						{
							long enemy_base = NearestLandmark(_landmark_base, bot.team_index, bot.position, true, false, bot.game_type);

							/* a flanker takes the teleporter's pair when one
							   is near (the shortcut round the enemy) */
							if(bot.role == _bot_role_flanker)
							{
								long teleporter = NearestLandmark(_landmark_teleporter, k_team_none, bot.position, false, false, bot.game_type);

								if(teleporter != -1 && DistanceSquared(bot.position, g_landmarks[teleporter].position) < 40.0f * 40.0f)
									chosen = teleporter;
							}

							if(chosen == -1)
							{
								if(enemy_base != -1)
								{
									chosen = enemy_base;
								}
								else
								{
									/* a free for all: the farthest spawn of the
									   map (the other end, not the one it
									   stands on) */
									float farthest_distance = -1.0f;
									long index;

									for(index = 0; index < static_cast<long>(g_landmarks.size()); index++)
									{
										const s_landmark& landmark = g_landmarks[index];

										if(landmark.kind != _landmark_spawn)
											continue;
										if(!GameTypeMatches(bot.game_type, landmark.game_types))
											continue;

										{
											float distance = DistanceSquared(bot.position, landmark.position);

											if(distance > farthest_distance)
											{
												farthest_distance = distance;
												chosen = index;
											}
										}
									}
								}
							}
							break;
						}

						/* a roamer (and a bot with no role): on a map with bases
						   (CTF) it goes at the enemy's stand first — that is the
						   flag — so the bots leave their base in waves; else a
						   weapon worth the walk, else a spawn of the enemy */
						{
							long heavy_weapon = -1;
							long enemy_base = NearestLandmark(_landmark_base, bot.team_index, bot.position, true, false, bot.game_type);
							long candidates[64];
							long candidate_count = 0;
							long index;

							if(enemy_base != -1)
							{
								chosen = enemy_base;
								break;
							}

							for(index = 0; index < static_cast<long>(g_landmarks.size()); index++)
							{
								const s_landmark& landmark = g_landmarks[index];

								if(landmark.kind != _landmark_weapon && landmark.kind != _landmark_powerup)
									continue;
								if(!GameTypeMatches(bot.game_type, landmark.game_types))
									continue;
								if(landmark.priority < 7)
									continue;
								if(landmark.live_object_handle == 0)
									continue;		/* not on the map now */

								{
									float distance = DistanceSquared(bot.position, landmark.position);

									if(heavy_weapon == -1 || distance < DistanceSquared(bot.position, g_landmarks[heavy_weapon].position))
										heavy_weapon = index;
								}
							}

							if(heavy_weapon != -1)
							{
								chosen = heavy_weapon;
								break;
							}

							/* the enemy's (or the free for all's) spawns, in
							   rotation, so that the bots do not all walk the
							   same way */
							for(index = 0; index < static_cast<long>(g_landmarks.size()) && candidate_count < 64; index++)
							{
								const s_landmark& landmark = g_landmarks[index];

								if(landmark.kind != _landmark_spawn)
									continue;
								if(!GameTypeMatches(bot.game_type, landmark.game_types))
									continue;
								if(bot.team_index >= 0 && landmark.team_index == bot.team_index)
									continue;

								candidates[candidate_count++] = index;
							}

							if(candidate_count > 0)
								chosen = candidates[g_waypoint_rotation++ % candidate_count];
							else
								chosen = NearestLandmark(_landmark_spawn, k_team_none, bot.position, false, false, bot.game_type);
						}
					} while(false);

					if(chosen == -1)
						return false;

					/* a teleporter's destination is its exit (the bot walks
					   in, and comes out by the other side) */
					if(g_landmarks[chosen].kind == _landmark_teleporter)
					{
						long exit_index = chosen < static_cast<long>(g_teleporter_targets.size())
							? g_teleporter_targets[chosen]
							: -1;

						if(exit_index >= 0 && exit_index < static_cast<long>(g_landmarks.size()))
						{
							*out_goal = g_landmarks[exit_index].position;
							if(out_surface_index)
								*out_surface_index = g_landmarks[exit_index].surface_index;

							return true;
						}
					}

					*out_goal = g_landmarks[chosen].position;
					if(out_surface_index)
						*out_surface_index = g_landmarks[chosen].surface_index;

					return true;
				}

				/* ------------------------------------------------------------------ */
				/* the trigger volumes                                                 */
				/* ------------------------------------------------------------------ */

				int TriggerVolumeCount()
				{
					const Yelo::TagGroups::scenario* scenario = Yelo::Scenario::Scenario();

					return scenario ? static_cast<int>(scenario->trigger_volumes.Count) : 0;
				}

				bool IsMapLoaded()
				{
					/* the cache header is the first thing the engine fills when
					   a map loads and the last one it clears: while it has no
					   name there is no map, only the loading screen or a menu */
					auto* globals = Yelo::Cache::CacheFileGlobals();
					if(!globals || !globals->cache_header.name[0])
						return false;

					if(static_cast<int>(globals->cache_header.cache_type) ==
					   static_cast<int>(Yelo::Enums::_cache_file_type_main_menu))
						return false;

					const char* name = globals->cache_header.name;
					const char* short_name = strrchr(name, '\\');
					short_name = (short_name && short_name[1]) ? short_name + 1 : name;
					if(_stricmp(short_name, "ui") == 0)
						return false;

					/* the scenario and its structure BSP only come into memory
					   when the engine finishes loading the map: the scenario's
					   type still reads zero while the tags are being loaded, and
					   StructureBspIndex is -1 until a BSP is selected */
					const Yelo::TagGroups::scenario* scenario = Yelo::Scenario::Scenario();
					if(!scenario)
						return false;
					if(scenario->structure_bsps.Count <= 0)
						return false;
					if(Yelo::Scenario::StructureBspIndex() < 0)
						return false;
					if(!Yelo::Scenario::StructureBsp())
						return false;

					return true;
				}

				bool IsCampaign()
				{
					/* §158B: a map load used to read as a campaign map (the
					   scenario type was still zero and the previous map's
					   scenario could still be pointed at), so the whole campaign
					   pipeline - the checkpoint purge included - ran while the
					   engine was still placing the objects of Blood Gulch and
					   crashed in the biped update (exe 0x4D7E86). */
					if(!IsMapLoaded())
						return false;

					auto* globals = Yelo::Cache::CacheFileGlobals();
					const int cache_type = static_cast<int>(globals->cache_header.cache_type);

					/* the cache type is read from the map file itself: it is
					   already right while the scenario tag is still loading, and
					   it cannot be confused with the previous map's */
					if(cache_type == static_cast<int>(Yelo::Enums::_cache_file_type_campaign))
						return true;

					const Yelo::TagGroups::scenario* scenario = Yelo::Scenario::Scenario();
					if(!scenario)
						return false;

					/* the main menu is never a campaign */
					if(scenario->type == Yelo::Enums::_scenario_type_main_menu)
						return false;

					/* a stale scenario (the previous map's) is not this map's:
					   a campaign scenario under a multiplayer cache means the
					   load has not finished and nothing may run */
					if(cache_type == static_cast<int>(Yelo::Enums::_cache_file_type_multiplayer))
						return scenario->type == Yelo::Enums::_scenario_type_multiplayer &&
						       scenario->netgame_flags.Count <= 0 &&
						       scenario->player_starting_locations.Count < 4;

					return false;
				}

				/* the first step of the walkable path from one place to another,
				   over the collision BSP the bots' pathfinder serves: the
				   surfaces' walkability comes from the same bytes the bots read,
				   and the search is the native A* */
				bool PathStep(const s_point3d& from, const s_point3d& to, s_point3d* out_step)
				{
					long surface_count = opence_bots_bsp_surface_count();
					long start_surface;
					long destination_surface;
					struct opence_bots_path_step raw[OPENCE_BOTS_PATH_MAXIMUM_NODES];
					struct opence_bots_path_step smoothed[OPENCE_BOTS_PATH_MAXIMUM_NODES];
					std::vector<unsigned char> walkable;
					long raw_count;
					int finishes = 0;
					long smoothed_count;
					long index;

					if(surface_count <= 0 || !out_step)
						return false;

					start_surface = ResolveSurfaceIndex(from);
					destination_surface = ResolveSurfaceIndex(to);

					if(start_surface < 0 || destination_surface < 0)
						return false;

					walkable.resize(surface_count);
					for(index = 0; index < surface_count; index++)
						walkable[index] = opence_bots_bsp_get_pathfinding_flags(index);

					raw_count = opence_bots_path_search(start_surface, destination_surface,
						&from.x, &to.x, 1.0f, &walkable[0], surface_count,
						raw, OPENCE_BOTS_PATH_MAXIMUM_NODES, NULL);

					if(raw_count <= 0)
						return false;

					smoothed_count = opence_bots_path_smooth(&from.x, start_surface,
						raw, raw_count, 1.0f, smoothed, OPENCE_BOTS_PATH_MAXIMUM_NODES, &finishes);

					if(smoothed_count <= 0)
						return false;

					out_step->x = smoothed[0].point[0];
					out_step->y = smoothed[0].point[1];
					out_step->z = smoothed[0].point[2];
					return true;
				}

				/* the cached per-bot version: the search runs at most once every
				   k_path_recalc_ticks (or when the destination moves), and the
				   waypoint in between is O(steps) at worst and O(1) in practice */				bool PathStepForBot(int bot_index, const s_point3d& from, const s_point3d& to,
					s_point3d* out_step)
				{
					s_cached_path* cache;
					const long now = Yelo::blam::game_time_get();
					float dx, dy, dz;
					int index;
					int chosen;

					if(bot_index < 0 || bot_index >= k_maximum_cached_bots || !out_step)
						return PathStep(from, to, out_step);

					cache = &g_cached_paths[bot_index];

					dx = to.x - cache->destination[0];
					dy = to.y - cache->destination[1];
					dz = to.z - cache->destination[2];

					if(!cache->valid ||
						(dx*dx + dy*dy + dz*dz) > k_path_destination_tolerance * k_path_destination_tolerance ||
						now >= cache->next_recalc_tick)
					{
						long surface_count = opence_bots_bsp_surface_count();
						long start_surface;
						long destination_surface;
						struct opence_bots_path_step raw[OPENCE_BOTS_PATH_MAXIMUM_NODES];
						int finishes = 0;
						long raw_count = 0;
						long smoothed_count = 0;
						std::vector<unsigned char> walkable;

						cache->valid = false;
						cache->count = 0;
						cache->destination[0] = to.x;
						cache->destination[1] = to.y;
						cache->destination[2] = to.z;
						cache->next_recalc_tick = now + k_path_recalc_ticks;

						if(surface_count > 0)
						{
							start_surface = ResolveSurfaceIndex(from);
							destination_surface = ResolveSurfaceIndex(to);

							if(start_surface >= 0 && destination_surface >= 0)
							{
								walkable.resize(surface_count);
								for(index = 0; index < surface_count; index++)
									walkable[index] = opence_bots_bsp_get_pathfinding_flags(index);

								raw_count = opence_bots_path_search(start_surface, destination_surface,
									&from.x, &to.x, 1.0f, &walkable[0], surface_count,
									raw, OPENCE_BOTS_PATH_MAXIMUM_NODES, NULL);

								if(raw_count > 0)
								{
									smoothed_count = opence_bots_path_smooth(&from.x, start_surface,
										raw, raw_count, 1.0f, cache->steps, k_cached_path_steps, &finishes);

									if(smoothed_count > 0)
									{
										cache->count = static_cast<int>(smoothed_count);
										cache->valid = true;
									}
								}
							}
						}

						if(!cache->valid)
							return false;
					}

					/* the next cached waypoint: the first one beyond arm's reach */
					chosen = cache->count - 1;
					for(index = 0; index < cache->count; index++)
					{
						const float sx = cache->steps[index].point[0] - from.x;
						const float sy = cache->steps[index].point[1] - from.y;
						const float sz = cache->steps[index].point[2] - from.z;

						if((sx*sx + sy*sy + sz*sz) > 2.25f)
						{
							chosen = index;
							break;
						}
					}

					out_step->x = cache->steps[chosen].point[0];
					out_step->y = cache->steps[chosen].point[1];
					out_step->z = cache->steps[chosen].point[2];
					return true;
				}

				/* ------------------------------------------------------------------ */
				/* tactical overlay (Fase 2A)                                                          */
				/* ------------------------------------------------------------------ */

				/* typed overlay of s_scenario that names the AI section's 7 padded tag_blocks
				   (actor_palette, encounters, ai_command_lists, ai_animation_references,
				   ai_script_references, ai_recording_references, ai_conversations) so the
				   encounters block and firing_positions can be read. Matches sizeof(scenario)=0x5B0. */
				#pragma pack(push, 1)
				struct s_scenario_ai_overlay
				{
					/* fields before AI section (copied from scenario_definitions.hpp) */
					char _pad0[0x13C];  /* up to actor_palette */

					/* AI section (replaces TAG_PAD(tag_block, 7) = 0xC0 bytes) */
					Yelo::tag_block actor_palette;                  /* +0x13C */
					Yelo::tag_block encounters;                     /* +0x154 */
					Yelo::tag_block ai_command_lists;               /* +0x16C */
					Yelo::tag_block ai_animation_references;        /* +0x184 */
					Yelo::tag_block ai_script_references;           /* +0x19C */
					Yelo::tag_block ai_recording_references;        /* +0x1B4 */
					Yelo::tag_block ai_conversations;               /* +0x1CC */

					/* scenery (already typed in BlamLib, kept for layout) */
					Yelo::tag_block scenery_palette;                /* +0x1E4 */
					Yelo::tag_block scenery;                        /* +0x1FC */

					char _pad1[0x384];  /* rest of scenario (0x5B0 - 0x22C = 0x384) */
				};
				#pragma pack(pop)

				/* raw encounter element (0xB0) with firing_positions at +0x5C (stride 0x18) */
				#pragma pack(push, 1)
				struct s_encounter_raw
				{
					char name[32];              /* +0x00 */
					uint32_t flags;             /* +0x20 */
					int16_t team_index;         /* +0x24 */
					uint16_t pad0;              /* +0x26 */
					int16_t searching;          /* +0x28 */
					int16_t manual_structure;   /* +0x2A */
					float respawn_delay_lower;  /* +0x2C */
					float respawn_delay_upper;  /* +0x30 */
					uint32_t unused[18];        /* +0x34 */
					uint16_t pad2;              /* +0x7C */
					int16_t runtime_structure;  /* +0x7E */
					Yelo::tag_block squads;     /* +0x80 */
					Yelo::tag_block platoons;   /* +0x98 */
					Yelo::tag_block firing_positions; /* +0xB0 */
					Yelo::tag_block starting_locations;   /* +0xC8 */
				};
				#pragma pack(pop)
				BOOST_STATIC_ASSERT(sizeof(s_encounter_raw) == 0xB0);

				/* raw firing position (0x18) */
				#pragma pack(push, 1)
				struct s_firing_position_raw
				{
					float x, y, z;        /* +0x00 */
					int16_t group_index;  /* +0x0C */
					int16_t cluster_index;/* +0x0E */
					uint32_t pad0;        /* +0x10 */
					int32_t surface_idx;  /* +0x14 */
				};
				#pragma pack(pop)
				BOOST_STATIC_ASSERT(sizeof(s_firing_position_raw) == 0x18);

				/* raw scenery palette entry and placement (from scenario_definitions.hpp) */
				#pragma pack(push, 1)
				struct s_scenario_scenery_palette_entry
				{
					Yelo::tag_reference object_definition;   /* +0x00 */
					Yelo::tag_reference name;                /* +0x10 */
					/* PAD_TYPE(tag_reference) x2 */
				};
				#pragma pack(pop)

				#pragma pack(push, 1)
				struct s_scenario_scenery
				{
					int16_t palette_index;      /* +0x00 */
					int16_t pad;                /* +0x02 */
					float x, y, z;              /* +0x04 */
					float i, j, k;              /* +0x10 rotation */
					float scale;                /* +0x1C */
					/* bounds, flags, etc. follow */
				};
				#pragma pack(pop)
				BOOST_STATIC_ASSERT(sizeof(s_scenario_scenery) >= 0x20);

				/* helper: validate pointer range (2-arg IsBadReadPtr) */
				inline bool ValidatePtr(const void* ptr, size_t size)
				{
					return ptr != NULL && !IsBadReadPtr(ptr, size);
				}

				/* ------------------------------------------------------------------ */
				/* C-exported queries for Lua bridge                                                               */
				/* ------------------------------------------------------------------ */

				extern "C" int OpenCE_Map_GetFiringPositions(float x, float y, float z, float radius,
				                                             float* out_x, float* out_y, float* out_z,
				                                             short* out_group, short* out_cluster, int max_count)
				{
					if(!Yelo::OpenCE::Bots::Map::IsMapLoaded() || !out_x || !out_y || !out_z ||
					   !out_group || !out_cluster || max_count <= 0)
						return 0;

					const Yelo::TagGroups::scenario* scenario = Yelo::Scenario::Scenario();
					if(!scenario)
						return 0;

					const s_scenario_ai_overlay* ai = reinterpret_cast<const s_scenario_ai_overlay*>(scenario);
					if(!ai || ai->encounters.count <= 0 || !ai->encounters.address ||
					   !ValidatePtr(ai->encounters.address, sizeof(s_encounter_raw) * ai->encounters.count))
						return 0;

					const s_encounter_raw* encounters = reinterpret_cast<const s_encounter_raw*>(ai->encounters.address);
					float rx = x, ry = y, rz = z;
					float r2 = radius * radius;
					int count = 0;

					for(int e = 0; e < ai->encounters.count && count < max_count; e++)
					{
						const s_encounter_raw* enc = &encounters[e];
						if(enc->firing_positions.count <= 0 || !enc->firing_positions.address ||
						   !ValidatePtr(enc->firing_positions.address, sizeof(s_firing_position_raw) * enc->firing_positions.count))
							continue;

						const s_firing_position_raw* fps = reinterpret_cast<const s_firing_position_raw*>(enc->firing_positions.address);
						for(int f = 0; f < enc->firing_positions.count && count < max_count; f++)
						{
							const s_firing_position_raw* fp = &fps[f];
							float dx = fp->x - x, dy = fp->y - y, dz = fp->z - z;
							if(dx*dx + dy*dy + dz*dz > radius * radius)
								continue;

							/* validate surface (ground) if possible */
							bool ok = true;
							if(fp->surface_idx >= 0)
							{
								unsigned char flags = opence_bots_bsp_get_pathfinding_flags(fp->surface_idx);
								if((flags & (1 << opence_bots_pathfinding_surface_walkable_bit)) == 0)
									ok = false;
							}
							if(!ok)
								continue;

							out_x[count] = fp->x;
							out_y[count] = fp->y;
							out_z[count] = fp->z;
							out_group[count] = fp->group_index;
							out_cluster[count] = fp->cluster_index;
							count++;
						}
					}

					return count;
				}

				extern "C" int OpenCE_Map_GetSceneryExclusions(float min_radius,
				                                               float* out_x, float* out_y, float* out_z,
				                                               float* out_radius, int max_count)
				{
					if(!Yelo::OpenCE::Bots::Map::IsMapLoaded() || !out_x || !out_y || !out_z ||
					   !out_radius || max_count <= 0)
						return 0;

					const Yelo::TagGroups::scenario* scenario = Yelo::Scenario::Scenario();
					if(!scenario)
						return 0;

					const s_scenario_ai_overlay* ai = reinterpret_cast<const s_scenario_ai_overlay*>(scenario);
					if(!ai || ai->scenery.count <= 0 || !ai->scenery.address ||
					   ai->scenery_palette.count <= 0 || !ai->scenery_palette.address)
						return 0;

					if(!ValidatePtr(ai->scenery.address, sizeof(s_scenario_scenery) * ai->scenery.count) ||
					   !ValidatePtr(ai->scenery_palette.address, sizeof(s_scenario_scenery_palette_entry) * ai->scenery_palette.count))
						return 0;

					const s_scenario_scenery* scenery = reinterpret_cast<const s_scenario_scenery*>(ai->scenery.address);
					const s_scenario_scenery_palette_entry* palette = reinterpret_cast<const s_scenario_scenery_palette_entry*>(ai->scenery_palette.address);

					int count = 0;
					for(int s = 0; s < ai->scenery.count && count < max_count; s++)
					{
						const s_scenario_scenery* sc = &scenery[s];
						if(sc->palette_index < 0 || sc->palette_index >= ai->scenery_palette.count)
							continue;

						const s_scenario_scenery_palette_entry* pe = &palette[sc->palette_index];
						/* palette entry's object_definition is a tag_reference to an 'obje' tag */
						if(pe->object_definition.tag_index.IsNull())
							continue;

						/* resolve the object_definition tag */
						auto* obj_def = Yelo::blam::tag_get<Yelo::TagGroups::s_object_definition>(pe->object_definition.tag_index);
						if(!obj_def)
							continue;

						/* use object's bounding_radius directly (from _object_definition) */
						float radius = obj_def->object.bounding_radius;
						if(radius <= 0.0f)
						{
							radius = 1.0f * sc->scale;
						}

						/* apply scale */
						if(sc->scale > 0.0f)
							radius *= sc->scale;

						if(radius < min_radius)
							continue;

						out_x[count] = sc->x;
						out_y[count] = sc->y;
						out_z[count] = sc->z;
						out_radius[count] = radius;
						count++;
					}

					return count;
				}

/* ------------------------------------------------------------------ */
/* the test of the game's scenario code
				   (source/scenario/scenario.c:966, scenario_trigger_volume_test_point):
				   an axis-aligned volume is its two corners (the position and
				   the "transform" the tag carries, the extents of the union),
				   and an oriented one is its basis (the position, the forward
				   and the up), with the point inside when every coordinate in
				   the volume's space stands between -1 and 1 */
				bool TestTriggerVolume(int volume_index, const s_point3d& position)
				{
					const Yelo::TagGroups::scenario* scenario = Yelo::Scenario::Scenario();

					if(!scenario || volume_index < 0 || volume_index >= static_cast<int>(scenario->trigger_volumes.Count))
						return false;

					{
						const Yelo::TagGroups::scenario_trigger_volume& volume = scenario->trigger_volumes[volume_index];

						/* the axis-aligned volume: the point inside the two
						   corners (the strict comparison of the game's) */
						if(volume.type == 0)
						{
							return position.x > volume.position.x && position.y > volume.position.y &&
								position.z > volume.position.z &&
								position.x < volume.transform.i && position.y < volume.transform.j &&
								position.z < volume.transform.k;
						}

						/* the oriented volume: the point in the volume's space
						   (the basis its forward and up carry, the third axis
						   their cross), every coordinate between -1 and 1 */
						{
							float dx = position.x - volume.position.x;
							float dy = position.y - volume.position.y;
							float dz = position.z - volume.position.z;

							/* the third axis: forward crossed with up */
							float right_i = volume.forward.j * volume.up.k - volume.forward.k * volume.up.j;
							float right_j = volume.forward.k * volume.up.i - volume.forward.i * volume.up.k;
							float right_k = volume.forward.i * volume.up.j - volume.forward.j * volume.up.i;

							float local_forward = dx * volume.forward.i + dy * volume.forward.j + dz * volume.forward.k;
							float local_right = dx * right_i + dy * right_j + dz * right_k;
							float local_up = dx * volume.up.i + dy * volume.up.j + dz * volume.up.k;

							return local_forward > -1.0f && local_forward < 1.0f &&
								local_right > -1.0f && local_right < 1.0f &&
								local_up > -1.0f && local_up < 1.0f;
						}
					}
				}
			};
		};
	};
};
