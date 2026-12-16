/*
 * OpenCE bots -> OpenSauce: the Lua layer (Fase 4, hito 4E).
 *
 * Lua 5.4.6, stock sources (lua/), compiled as C into the DLL; no external
 * dependency. The scripts live outside the game (C:\HALOCE\bots\scripts) so
 * a map author or a server owner can change the bots' behaviour without
 * touching the DLL: F7 (or the bot_lua_reload console command) reloads them
 * in the middle of a game.
 */
#include "Common/Precompile.hpp"

#include <blamlib/Halo1/game/game_time.hpp>
#include <blamlib/Halo1/game/player_structures.hpp>
#include <blamlib/Halo1/main/console.hpp>
#include <blamlib/Halo1/objects/object_structures.hpp>
#include <blamlib/Halo1/objects/objects.hpp>
#include <blamlib/Halo1/units/unit_structures.hpp>
#include <blamlib/Halo1/items/weapon_structures.hpp>	/* §158N: weapon datum */
#include <blamlib/Halo1/game/players.hpp>
#include <blamlib/Halo1/ai/actors.hpp>
#include <blamlib/Halo1/scenario/scenario.hpp>
#include <blamlib/Halo1/scenario/scenario_definitions.hpp>
#include <blamlib/Halo1/networking/network_server_manager.hpp>
#include <blamlib/Halo1/networking/network_server_manager_structures.hpp>
#include <blamlib/tag_files/tag_groups_base.hpp>

#include "OpenCE/bots/opence_bots_lua.hpp"
#include "OpenCE/bots/opence_bots_module.hpp"
#include "OpenCE/bots/opence_bots_map.hpp"
#include "OpenCE/bots/opence_lua_bridge.hpp"	/* §156: global table `opence` */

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

namespace Yelo
{
	namespace OpenCE
	{
		namespace Bots
		{
			namespace Lua
			{
				static char k_scripts_folder[MAX_PATH] = {0};
				static const int k_maximum_goal_bots = 32;

				static lua_State* g_state = nullptr;
				static int g_loaded_scripts = 0;

				/* §158D: the Forge store and the map callbacks are lazy */
				static const long k_forge_core_delay_ticks = 30;
				static bool g_forge_core_loaded = false;
				static bool g_map_load_pending = false;
				static bool g_map_load_dispatched = false;
				static bool g_map_load_immediate = false;
				static long g_map_load_tick = -1;
				static char g_pending_map[128] = {0};

				/* ---- the coroutine scheduler (Fase 5) -------------------- */
				static const int k_maximum_coroutines = 32;

				struct s_coroutine
				{
					lua_State* thread;
					int reference;		/* registry ref, keeps the thread alive */
					long wait_ticks;	/* ticks left before resuming it */
					bool dead;
				};

				static s_coroutine g_coroutines[k_maximum_coroutines];

				static void DropCoroutine(s_coroutine& entry)
				{
					if(!g_state || entry.dead && entry.thread == nullptr)
						return;

					if(entry.reference != LUA_NOREF)
						luaL_unref(g_state, LUA_REGISTRYINDEX, entry.reference);

					entry.thread = nullptr;
					entry.reference = LUA_NOREF;
					entry.wait_ticks = 0;
					entry.dead = true;
				}

				static void RunCoroutines()
				{
					int index;

					if(!g_state)
						return;

					for(index = 0; index < k_maximum_coroutines; index++)
					{
						s_coroutine& entry = g_coroutines[index];
						int status;
						int nresults = 0;	/* §158O: lua_resume() dereferences it */

						if(entry.dead || !entry.thread)
							continue;

						if(entry.wait_ticks > 0)
						{
							entry.wait_ticks--;
							continue;
						}

						status = lua_resume(entry.thread, nullptr, 0, &nresults);

						if(status == LUA_YIELD)
						{
							const lua_Integer wait = lua_tointeger(entry.thread, -1);

							lua_pop(entry.thread, 1);
							entry.wait_ticks = wait > 0 ? static_cast<long>(wait) : 0;
						}
						else if(status == LUA_OK)
						{
							DropCoroutine(entry);
						}
						else
						{
							OutputDebugStringA("OpenCE bots lua: coroutine error: ");
							OutputDebugStringA(lua_tostring(entry.thread, -1));
							OutputDebugStringA("\n");
							lua_pop(entry.thread, 1);
							DropCoroutine(entry);
						}
					}
				}

				static void ClearCoroutines()
				{
					for(int index = 0; index < k_maximum_coroutines; index++)
					{
						g_coroutines[index].thread = nullptr;
						g_coroutines[index].reference = LUA_NOREF;
						g_coroutines[index].wait_ticks = 0;
						g_coroutines[index].dead = true;
					}
				}

				/* the scripts found (name and whether they run), kept across
				   reloads so a toggle stays where the menu left it */
				static const int k_maximum_scripts = 64;
				static const int k_maximum_script_name = 64;
				struct s_script_entry
				{
					char name[k_maximum_script_name];
					bool enabled;
				};
				static s_script_entry g_scripts[k_maximum_scripts];
				static int g_script_count = 0;

				/* the goals the scripts set, by bot index (-1: none) */
				struct s_goal
				{
					float x, y, z;
					long until_tick;
					bool override_combat;
				};
				static s_goal g_goals[k_maximum_goal_bots];
				static bool g_goal_set[k_maximum_goal_bots];

				/* ------------------------------------------------------------------ */
				/* helpers                                                            */
				/* ------------------------------------------------------------------ */

				static int CountBots()
				{
					auto& players = Yelo::Players::Players();
					int count = 0;

					for(int32 index = 0; index < players.Header.max_datum; index++)
					{
						const auto& player = players.Datums()[index];
						if(player.GetHeader() == 0)
							continue;
						if(player.local_player_index != -1)
							continue;			/* a human */
						if(player.network_player.machine_index < 1 ||
							player.network_player.machine_index > 15)
							continue;

						count++;
					}

					return count;
				}

				/* the object of a handle (validated: the datum's salt must match) */
				static const Yelo::Objects::s_object_data* ObjectOf(unsigned long handle)
				{
					Yelo::datum_index index;
					auto& headers = Yelo::Objects::ObjectHeader();

					if(handle == 0)
						return nullptr;

					index = handle;
					if(index.index < 0 || index.index >= headers.Header.max_datum)
						return nullptr;

					{
						auto& header = headers.Datums()[index.index];
						if(!header.GetHeader())
							return nullptr;
						if(static_cast<unsigned short>(header.GetHeader()) !=
							static_cast<unsigned short>(index.salt))
							return nullptr;
						return reinterpret_cast<const Yelo::Objects::s_object_data*>(header.address);
					}
				}

				/* a tag's group from the script's four character name */
				static Yelo::tag GroupTagOf(const char* type)
				{
					if(!type)
						return 0;
					if(_stricmp(type, "weapon") == 0 || _stricmp(type, "weap") == 0)	return 'weap';
					if(_stricmp(type, "scenery") == 0 || _stricmp(type, "scen") == 0)	return 'scen';
					if(_stricmp(type, "equipment") == 0 || _stricmp(type, "eqip") == 0)	return 'eqip';
					if(_stricmp(type, "vehicle") == 0 || _stricmp(type, "vehi") == 0)	return 'vehi';
					if(_stricmp(type, "biped") == 0 || _stricmp(type, "bipd") == 0)		return 'bipd';
					if(_stricmp(type, "machine") == 0 || _stricmp(type, "mach") == 0)	return 'mach';
					return 0;
				}

				/* ------------------------------------------------------------------ */
				/* the bots table                                                     */
				/* ------------------------------------------------------------------ */

				static int BotCount(lua_State* state)
				{
					lua_pushinteger(state, CountBots());
					return 1;
				}

				static int BotSetCount(lua_State* state)
				{
					SetBotCount(static_cast<int32>(luaL_checkinteger(state, 1)));
					lua_pushinteger(state, CountBots());
					return 1;
				}

				static int BotGetPos(lua_State* state)
				{
					const unsigned long handle =
						static_cast<unsigned long>(luaL_checkinteger(state, 1));
					const Yelo::Objects::s_object_data* object = ObjectOf(handle);

					if(!object)
						return 0;	/* nil */

					lua_pushnumber(state, object->position.x);
					lua_pushnumber(state, object->position.y);
					lua_pushnumber(state, object->position.z);
					return 3;
				}

				static int BotSetGoal(lua_State* state)
				{
					const int bot = static_cast<int>(luaL_checkinteger(state, 1));
					const float x = static_cast<float>(luaL_checknumber(state, 2));
					const float y = static_cast<float>(luaL_checknumber(state, 3));
					const float z = static_cast<float>(luaL_checknumber(state, 4));
					const bool override_combat = lua_toboolean(state, 5) != 0;

					if(bot < 0 || bot >= k_maximum_goal_bots)
						return 0;

					g_goals[bot].x = x;
					g_goals[bot].y = y;
					g_goals[bot].z = z;
					g_goals[bot].until_tick = Yelo::blam::game_time_get() + 300;
					g_goals[bot].override_combat = override_combat;
					g_goal_set[bot] = true;
					return 0;
				}

				static int BotGetPlayers(lua_State* state)
				{
					auto& players = Yelo::Players::Players();
					int count = 0;

					lua_newtable(state);

					for(int32 index = 0; index < players.Header.max_datum; index++)
					{
						const auto& player = players.Datums()[index];

						if(player.GetHeader() == 0)
							continue;

						lua_newtable(state);
						lua_pushinteger(state, index); lua_setfield(state, -2, "index");
						lua_pushinteger(state, player.network_player.machine_index); lua_setfield(state, -2, "machine");
						lua_pushinteger(state, player.team_index); lua_setfield(state, -2, "team");
						lua_pushinteger(state, static_cast<lua_Integer>(player.slave_unit_index.handle));
						lua_setfield(state, -2, "unit");
						lua_pushboolean(state, player.local_player_index >= 0);
						lua_setfield(state, -2, "human");

						lua_rawseti(state, -2, ++count);
					}

					return 1;
				}

				static int BotSpawnObject(lua_State* state)
				{
					const char* type = luaL_checkstring(state, 1);
					const char* name = luaL_checkstring(state, 2);
					const float x = static_cast<float>(luaL_optnumber(state, 3, 0.0));
					const float y = static_cast<float>(luaL_optnumber(state, 4, 0.0));
					const float z = static_cast<float>(luaL_optnumber(state, 5, 0.0));
					const Yelo::tag group = GroupTagOf(type);
					Yelo::datum_index tag_index;
					Yelo::Objects::s_object_placement_data placement;

					if(group == 0)
					{
						lua_pushnil(state);
						return 1;
					}

					tag_index = Yelo::blam::tag_loaded(group, name);
					if(tag_index.IsNull())
					{
						lua_pushnil(state);
						return 1;
					}

					memset(&placement, 0, sizeof(placement));
					Yelo::blam::object_placement_data_new(placement, tag_index);
					placement.position.x = x;
					placement.position.y = y;
					placement.position.z = z;

					{
						const Yelo::datum_index object = Yelo::blam::object_new(placement);

						if(object.IsNull())
							lua_pushnil(state);
						else
							lua_pushinteger(state, static_cast<lua_Integer>(object.handle));
					}

					return 1;
				}

				static int BotSay(lua_State* state)
				{
					const char* message = luaL_checkstring(state, 1);
					Yelo::blam::console_response_printf(false, "OpenCE bots lua: %s", message);
					return 0;
				}

				static int BotLog(lua_State* state)
				{
					const char* message = luaL_checkstring(state, 1);
					OutputDebugStringA("OpenCE bots lua: ");
					OutputDebugStringA(message);
					OutputDebugStringA("\n");
					return 0;
				}

				/* ------------------------------------------------------------------ */
				/* safe memory (the Altis helpers: offsets.lua)                        */
				/* ------------------------------------------------------------------ */

				static unsigned long CheckAddress(lua_State* state, bool write)
				{
					const unsigned long address =
						static_cast<unsigned long>(luaL_checkinteger(state, 1));

					if(address == 0)
						return 0;
					if(write)
					{
						if(IsBadWritePtr(reinterpret_cast<void*>(address), 4))
							return 0;
					}
					else
					{
						if(IsBadReadPtr(reinterpret_cast<void*>(address), 4))
							return 0;
					}
					return address;
				}

				static int MemReadU8(lua_State* state)
				{
					const unsigned long a = CheckAddress(state, false);
					if(!a) { lua_pushnil(state); return 1; }
					lua_pushinteger(state, *reinterpret_cast<unsigned char*>(a));
					return 1;
				}
				static int MemReadU16(lua_State* state)
				{
					const unsigned long a = CheckAddress(state, false);
					if(!a) { lua_pushnil(state); return 1; }
					lua_pushinteger(state, *reinterpret_cast<unsigned short*>(a));
					return 1;
				}
				static int MemReadU32(lua_State* state)
				{
					const unsigned long a = CheckAddress(state, false);
					if(!a) { lua_pushnil(state); return 1; }
					lua_pushinteger(state, static_cast<lua_Integer>(*reinterpret_cast<unsigned long*>(a)));
					return 1;
				}
				static int MemReadF32(lua_State* state)
				{
					const unsigned long a = CheckAddress(state, false);
					if(!a) { lua_pushnil(state); return 1; }
					lua_pushnumber(state, *reinterpret_cast<float*>(a));
					return 1;
				}
				static int MemWriteU8(lua_State* state)
				{
					const unsigned long a = CheckAddress(state, true);
					if(!a) return 0;
					*reinterpret_cast<unsigned char*>(a) = static_cast<unsigned char>(luaL_checkinteger(state, 2));
					return 0;
				}
				static int MemWriteU16(lua_State* state)
				{
					const unsigned long a = CheckAddress(state, true);
					if(!a) return 0;
					*reinterpret_cast<unsigned short*>(a) = static_cast<unsigned short>(luaL_checkinteger(state, 2));
					return 0;
				}
				static int MemWriteU32(lua_State* state)
				{
					const unsigned long a = CheckAddress(state, true);
					if(!a) return 0;
					*reinterpret_cast<unsigned long*>(a) = static_cast<unsigned long>(luaL_checkinteger(state, 2));
					return 0;
				}
				static int MemWriteF32(lua_State* state)
				{
					const unsigned long a = CheckAddress(state, true);
					if(!a) return 0;
					*reinterpret_cast<float*>(a) = static_cast<float>(luaL_checknumber(state, 2));
					return 0;
				}

				/* ------------------------------------------------------------------ */
				/* the unit helpers                                                    */
				/* ------------------------------------------------------------------ */

				static int BotGetUnitData(lua_State* state)
				{
					const unsigned long handle =
						static_cast<unsigned long>(luaL_checkinteger(state, 1));
					const Yelo::Objects::s_object_data* object = ObjectOf(handle);
					const auto* unit = reinterpret_cast<const Yelo::Objects::s_unit_data*>(object);

					if(!object)
					{
						lua_pushnil(state);
						return 1;
					}

					lua_newtable(state);

					lua_pushnumber(state, object->position.x); lua_setfield(state, -2, "x");
					lua_pushnumber(state, object->position.y); lua_setfield(state, -2, "y");
					lua_pushnumber(state, object->position.z); lua_setfield(state, -2, "z");
					lua_pushnumber(state, object->transitional_velocity.i); lua_setfield(state, -2, "vx");
					lua_pushnumber(state, object->transitional_velocity.j); lua_setfield(state, -2, "vy");
					lua_pushnumber(state, object->transitional_velocity.k); lua_setfield(state, -2, "vz");
					lua_pushnumber(state, object->damage.health); lua_setfield(state, -2, "health");
					lua_pushnumber(state, object->damage.shield); lua_setfield(state, -2, "shield");
					lua_pushinteger(state, object->owner_team); lua_setfield(state, -2, "team");
					lua_pushinteger(state, static_cast<lua_Integer>(object->parent_object_index.handle));
					lua_setfield(state, -2, "vehicle");

					if(unit)
					{
						const int16 weapon_slot = unit->current_weapon_index;
						unsigned long weapon = 0;

						if(weapon_slot >= 0 && weapon_slot < 4)
							weapon = unit->weapon_object_indices[weapon_slot].handle;

						lua_pushinteger(state, static_cast<lua_Integer>(weapon));
						lua_setfield(state, -2, "weapon");
						lua_pushinteger(state, unit->vehicle_seat_index);
						lua_setfield(state, -2, "seat_index");
						lua_pushinteger(state, unit->animation.state);
						lua_setfield(state, -2, "anim_state");
					}

					return 1;
				}

				static int BotSetUnitPos(lua_State* state)
				{
					const unsigned long handle =
						static_cast<unsigned long>(luaL_checkinteger(state, 1));
					const Yelo::Objects::s_object_data* object = ObjectOf(handle);

					if(!object)
						return 0;

					{
						/* 160b: native motor path (recomputes node matrices and
						   reconnects the object), not a raw position write. */
						Yelo::datum_index index;
						index = handle;
						Yelo::real_point3d point;
						point.x = static_cast<float>(luaL_checknumber(state, 2));
						point.y = static_cast<float>(luaL_checknumber(state, 3));
						point.z = static_cast<float>(luaL_checknumber(state, 4));
						Yelo::blam::object_set_position(index, &point);
					}

					return 0;
				}

				static int BotSetUnitHealth(lua_State* state)
				{
					const unsigned long handle =
						static_cast<unsigned long>(luaL_checkinteger(state, 1));
					const Yelo::Objects::s_object_data* object = ObjectOf(handle);

					if(!object)
						return 0;

					{
						Yelo::Objects::s_object_data* writable =
							const_cast<Yelo::Objects::s_object_data*>(object);

						writable->damage.shield = static_cast<float>(luaL_checknumber(state, 2));
						writable->damage.health = static_cast<float>(luaL_checknumber(state, 3));
					}

					return 0;
				}

				static int BotGetAnimState(lua_State* state)
				{
					const unsigned long handle =
						static_cast<unsigned long>(luaL_checkinteger(state, 1));
					const Yelo::Objects::s_object_data* object = ObjectOf(handle);

					if(!object)
					{
						lua_pushnil(state);
						return 1;
					}

					{
						const auto* unit = reinterpret_cast<const Yelo::Objects::s_unit_data*>(object);

						lua_newtable(state);
						lua_pushinteger(state, unit->animation.state);
						lua_setfield(state, -2, "anim");
						lua_pushinteger(state, unit->current_weapon_index);
						lua_setfield(state, -2, "weapon_index");
					}

					return 1;
				}

				static int BotSetAnimState(lua_State* state)
				{
					const unsigned long handle =
						static_cast<unsigned long>(luaL_checkinteger(state, 1));
					const int anim = static_cast<int>(luaL_checkinteger(state, 2));
					const Yelo::Objects::s_object_data* object = ObjectOf(handle);

					if(!object)
						return 0;

					{
						auto* unit = const_cast<Yelo::Objects::s_unit_data*>(
							reinterpret_cast<const Yelo::Objects::s_unit_data*>(object));

						unit->animation.state = static_cast<Yelo::byte_enum>(anim & 0xFF);
					}

					return 0;
				}

				static int BotGetScenarioInfo(lua_State* state)
				{
					const Yelo::TagGroups::scenario* scenario = Yelo::Scenario::Scenario();

					if(!scenario)
					{
						lua_pushnil(state);
						return 1;
					}

					lua_newtable(state);
					lua_pushstring(state, scenario->type == Yelo::Enums::_scenario_type_multiplayer
						? "mp" : "sp");
					lua_setfield(state, -2, "type");
					lua_pushboolean(state, scenario->type != Yelo::Enums::_scenario_type_multiplayer);
					lua_setfield(state, -2, "campaign");

					return 1;
				}

				static int BotSpawn(lua_State* state)
				{
					int index;
					lua_State* thread;

					if(!g_state || !lua_isfunction(state, 1))
					{
						lua_pushboolean(state, 0);
						return 1;
					}

					for(index = 0; index < k_maximum_coroutines; index++)
						if(g_coroutines[index].dead)
							break;

					if(index >= k_maximum_coroutines)
					{
						lua_pushboolean(state, 0);
						return 1;
					}

					thread = lua_newthread(state);
					{
						s_coroutine& entry = g_coroutines[index];

						entry.thread = thread;
						entry.reference = luaL_ref(state, LUA_REGISTRYINDEX);
						entry.wait_ticks = 0;
						entry.dead = false;
					}

					/* the function moves to the new thread and starts at once */
					lua_xmove(state, thread, 1);

					{
						/* §158O: this Lua's lua_resume() writes *nresults with no
						   null check (ldo.c:859). Passing nullptr crashed at the
						   first yield (bots.wait_ticks) with an AV in lua_resume */
						int nresults = 0;
						const int status = lua_resume(thread, nullptr, 0, &nresults);
						HuntLog("[HUNT] spawn: coroutine %d started (status %d, results %d)",
							index, status, nresults);

						if(status == LUA_YIELD)
						{
							const lua_Integer wait = lua_tointeger(thread, -1);

							lua_pop(thread, 1);
							g_coroutines[index].wait_ticks = wait > 0 ? static_cast<long>(wait) : 0;
						}
						else if(status == LUA_OK)
						{
							DropCoroutine(g_coroutines[index]);
						}
						else
						{
							OutputDebugStringA("OpenCE bots lua: coroutine error: ");
							OutputDebugStringA(lua_tostring(thread, -1));
							OutputDebugStringA("\n");
							lua_pop(thread, 1);
							DropCoroutine(g_coroutines[index]);
						}
					}

					lua_pushboolean(state, 1);
					return 1;
				}

				static int BotWaitTicks(lua_State* state)
				{
					const lua_Integer ticks = luaL_checkinteger(state, 1);

					lua_pushinteger(state, ticks > 0 ? ticks : 1);
					return lua_yield(state, 1);
				}

				/* §158M: the team a bot had before a script changed it, so
				   set_bot_team(i, -1) restores it instead of picking the
				   "balanced" team (in CTF that put the bots back on the
				   human's side and they stopped being enemies) */
				static int32 g_script_saved_team[32];
				static bool g_script_saved_team_init = false;

				/* §158N: weapons and inventory. Every entry point resolves the
				   handle through the object table (index + salt) and refuses the
				   local player's unit, exactly like the nav-goal gate. */
				static unsigned long LuaLocalUnitHandle()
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

				static Yelo::Objects::s_unit_datum* ResolveBotUnit(long value)
				{
					auto& players = Yelo::Players::Players();
					Yelo::Objects::s_unit_datum* unit = nullptr;

					if(value >= 0 && value < players.Header.max_datum)
					{
						auto& player = players.Datums()[value];
						if(player.GetHeader() && player.local_player_index < 0 &&
						   !player.slave_unit_index.IsNull())
							unit = Yelo::blam::object_get_and_verify_type<
							    Yelo::Objects::s_unit_datum>(player.slave_unit_index);
					}
					if(!unit && value > 0xFFFF)
					{
						Yelo::datum_index handle;
						handle = static_cast<unsigned long>(value);
						unit = Yelo::blam::object_get_and_verify_type<
						    Yelo::Objects::s_unit_datum>(handle);
					}
					if(!unit)
						return nullptr;
					if(unit->object.player_index.index >= 0)
					{
						auto& player = players.Datums()[unit->object.player_index.index];
						if(player.GetHeader() && player.local_player_index >= 0)
							return nullptr;		/* never the human */
					}
					return unit;
				}

				static int BotGetWeaponInfo(lua_State* state)
				{
					const unsigned long raw = static_cast<unsigned long>(
						luaL_checkinteger(state, 1));
					Yelo::datum_index handle;
					handle = raw;
					auto* weapon = Yelo::blam::object_get_and_verify_type<
					    Yelo::Objects::s_weapon_datum>(handle);
					if(!weapon)
					{
						lua_pushnil(state);
						return 1;
					}
					lua_newtable(state);
					lua_pushinteger(state, static_cast<lua_Integer>(raw)); lua_setfield(state, -2, "handle");
					lua_pushinteger(state, static_cast<lua_Integer>(
						weapon->object.definition_index.handle)); lua_setfield(state, -2, "definition");
					lua_pushnumber(state, weapon->weapon.heat); lua_setfield(state, -2, "heat");
					lua_pushboolean(state,
						(weapon->weapon.flags & 1UL) ? 1 : 0); lua_setfield(state, -2, "overheated");
					lua_pushnumber(state, weapon->weapon.primary_trigger); lua_setfield(state, -2, "trigger");
					lua_pushinteger(state,
						static_cast<lua_Integer>(weapon->weapon.magazines[0].rounds_loaded));
					lua_setfield(state, -2, "ammo");
					lua_pushinteger(state,
						static_cast<lua_Integer>(weapon->weapon.magazines[0].rounds_unloaded));
					lua_setfield(state, -2, "reserve");
					return 1;
				}

				static int BotGetInventory(lua_State* state)
				{
					const long value = static_cast<long>(luaL_checkinteger(state, 1));
					auto* unit = ResolveBotUnit(value);
					lua_newtable(state);
					if(!unit)
					{
						HuntLog("[HUNT] inventory: refused (not a bot unit, arg %ld)", value);
						return 1;
					}
					int count = 0;
					for(int32 w = 0; w < 4; w++)
					{
						const Yelo::datum_index weapon = unit->unit.weapon_object_indices[w];
						if(weapon.IsNull())
							continue;
						auto* datum = Yelo::blam::object_get_and_verify_type<
						    Yelo::Objects::s_weapon_datum>(weapon);
						lua_newtable(state);
						lua_pushinteger(state, w); lua_setfield(state, -2, "slot");
						lua_pushinteger(state, static_cast<lua_Integer>(weapon.handle));
						lua_setfield(state, -2, "handle");
						lua_pushinteger(state, static_cast<lua_Integer>(
							datum ? datum->object.definition_index.handle : 0));
						lua_setfield(state, -2, "definition");
						lua_pushboolean(state,
							(unit->unit.current_weapon_index == w) ? 1 : 0);
						lua_setfield(state, -2, "active");
						lua_rawseti(state, -2, ++count);
					}
					lua_pushinteger(state, static_cast<lua_Integer>(
						unit->unit.current_weapon_index));
					lua_setfield(state, -2, "current");
					return 1;
				}

				static int BotEquipWeapon(lua_State* state)
				{
					const long unit_arg = static_cast<long>(luaL_checkinteger(state, 1));
					const unsigned long raw = static_cast<unsigned long>(
						luaL_checkinteger(state, 2));
					auto* unit = ResolveBotUnit(unit_arg);
					if(!unit)
					{
						HuntLog("[HUNT] equip: refused (target %ld is not a bot unit)", unit_arg);
						lua_pushboolean(state, 0);
						return 1;
					}
					int32 slot = -1;
					for(int32 w = 0; w < 4 && slot < 0; w++)
						if(unit->unit.weapon_object_indices[w].handle == raw)
							slot = w;
					if(slot < 0)
					{
						/* the engine owns the inventory rig; forcing a weapon that
						   the unit does not carry is not safe from Lua */
						HuntLog("[HUNT] equip: refused (0x%08X is not carried by the bot)",
							static_cast<unsigned>(raw));
						lua_pushboolean(state, 0);
						return 1;
					}
					unit->unit.current_weapon_index = static_cast<int16>(slot);
					HuntLog("[HUNT] equip: bot %ld -> weapon slot %d (0x%08X) (tick %ld)",
						unit_arg, slot, static_cast<unsigned>(raw),
						Yelo::blam::game_time_get());
					lua_pushboolean(state, 1);
					return 1;
				}

				static int BotDropWeapon(lua_State* state)
				{
					const long unit_arg = static_cast<long>(luaL_checkinteger(state, 1));
					const unsigned long raw = static_cast<unsigned long>(
						luaL_checkinteger(state, 2));
					auto* unit = ResolveBotUnit(unit_arg);
					if(!unit)
					{
						HuntLog("[HUNT] drop: refused (target %ld is not a bot unit)", unit_arg);
						lua_pushboolean(state, 0);
						return 1;
					}
					int32 slot = -1;
					for(int32 w = 0; w < 4 && slot < 0; w++)
						if(unit->unit.weapon_object_indices[w].handle == raw)
							slot = w;
					if(slot < 0)
					{
						HuntLog("[HUNT] drop: refused (0x%08X is not carried by the bot)",
							static_cast<unsigned>(raw));
						lua_pushboolean(state, 0);
						return 1;
					}
					Yelo::datum_index handle;
					handle = raw;
					auto* weapon = Yelo::blam::object_get_and_verify_type<
					    Yelo::Objects::s_weapon_datum>(handle);
					/* drop without deleting: the weapon leaves the unit's inventory
					   and is left in the world (no object_delete from Lua) */
					unit->unit.weapon_object_indices[slot] = Yelo::datum_index::null;
					if(unit->unit.current_weapon_index == slot)
						unit->unit.current_weapon_index = -1;
					if(weapon)
					{
						weapon->object.parent_object_index = Yelo::datum_index::null;
						weapon->object.parent_node_index = NONE;
					}
					HuntLog("[HUNT] drop: bot %ld released weapon slot %d (0x%08X) (tick %ld)",
						unit_arg, slot, static_cast<unsigned>(raw),
						Yelo::blam::game_time_get());
					lua_pushboolean(state, 1);
					return 1;
				}

				static int BotSetBotTeam(lua_State* state)
				{
					const int bot = static_cast<int>(luaL_checkinteger(state, 1));
					const int team = static_cast<int>(luaL_checkinteger(state, 2));
					auto& players = Yelo::Players::Players();
					int count = 0;

					if(!g_script_saved_team_init)
					{
						for(int s = 0; s < 32; s++)
							g_script_saved_team[s] = -2;
						g_script_saved_team_init = true;
					}

					if(bot < 0 || bot >= 32)
						return 0;

					for(int index = 0; index < players.Header.max_datum; index++)
					{
						auto& player = players.Datums()[index];

						if(player.GetHeader() == 0 || player.local_player_index >= 0)
							continue;
						if(player.network_player.machine_index < 1 ||
							player.network_player.machine_index > 15)
							continue;

						if(count == bot)
						{
							int32 final_team = team;
							auto* server = Yelo::Networking::NetworkGameServer();

							if(team >= 0 && g_script_saved_team[bot] == -2)
								g_script_saved_team[bot] = player.team_index;	/* §158M */

							if(team < 0 && g_script_saved_team[bot] != -2)
							{
								/* -1: the team the script found, never "balanced" */
								final_team = g_script_saved_team[bot];
								g_script_saved_team[bot] = -2;
								HuntLog("[HUNT] team: bot %d restored to team %d (tick %ld)",
									bot, final_team, Yelo::blam::game_time_get());
							}
							else if(team < 0)
							{
								/* -1 means "back to the balanced team" */
								if(!server || !server->game.game_variant.universal_variant.teams)
								{
									final_team = index;		/* free for all: own slot */
								}
								else
								{
									int32 counts[2] = { 0, 0 };
									int32 slot;

									for(slot = 0;
										slot < static_cast<int32>(Yelo::Enums::k_network_game_maximum_player_count);
										slot++)
									{
										const auto& entry = server->game.players[slot];
										if(entry.machine_index != -1 && entry.team_index >= 0 && entry.team_index < 2)
											counts[entry.team_index]++;
									}
									final_team = counts[1] < counts[0] ? 1 : 0;
								}
							}

							player.team_index = static_cast<int16>(final_team);
							player.network_player.team_index = static_cast<Yelo::sbyte>(final_team);

							if(!player.slave_unit_index.IsNull())
							{
								auto* unit = Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(
									player.slave_unit_index);

								if(unit)
									unit->object.owner_team = static_cast<Yelo::Enums::game_team>(final_team);
							}
							return 0;
						}
						count++;
					}

					return 0;
				}

				/* 160a Paso 2: these setters target NATIVE AI units only:
				   reject the local player and reject our own bots
				   (IsOurBotUnit true); require actor_index != NONE. */
				static bool IsAllowedNativeHandle(unsigned long handle)
				{
					if(!handle || handle == LuaLocalUnitHandle())
						return false;
					if(!Yelo::OpenCE::Bots::Map::IsMapLoaded() ||
					   !Yelo::OpenCE::Bots::WorldReady())
						return false;
					if(Yelo::OpenCE::Bots::IsOurBotUnit(static_cast<uint32>(handle)))
						return false;
					const Yelo::Objects::s_object_data* object = ObjectOf(handle);
					if(!object || object->type != Yelo::Enums::_object_type_biped)
						return false;
					const auto* unit = reinterpret_cast<const Yelo::Objects::s_unit_datum*>(object);
					if(unit->unit.actor_index.IsNull())
						return false;	/* not native AI */
					if(!unit->object.player_index.IsNull())
					{
						auto& players = Yelo::Players::Players();
						const int32 p = unit->object.player_index.index;
						if(p >= 0 && p < players.Header.max_datum &&
						   players.Datums()[p].GetHeader() != 0 &&
						   players.Datums()[p].local_player_index >= 0)
							return false;	/* the human's own unit */
					}
					return true;
				}

				static int BotCleanDebris(lua_State* state)
				{
					Yelo::OpenCE::Bots::CleanBattlefieldDebris();
					lua_pushboolean(state, 1);
					return 1;
				}

				static int BotHscExecute(lua_State* state)
				{
					const char* expression = luaL_checkstring(state, 1);
					const bool queued = expression && expression[0] &&
						Yelo::OpenCE::Bots::HscExecuteEnqueue(expression);
					lua_pushboolean(state, queued ? 1 : 0);
					return 1;
				}

				static int BotAssignWeaponToUnit(lua_State* state)
				{
					const unsigned long handle =
						static_cast<unsigned long>(luaL_checkinteger(state, 1));
					const char* tag_path = luaL_checkstring(state, 2);
					if(!IsAllowedNativeHandle(handle))
					{
						HuntLog("[HUNT] assign_weapon: refused 0x%08X (local/our bot/not native AI)",
							static_cast<unsigned>(handle));
						lua_pushboolean(state, 0);
						return 1;
					}
					const bool ok = Yelo::OpenCE::Bots::AssignWeaponToUnitByPath(
						static_cast<uint32>(handle), tag_path);
					lua_pushboolean(state, ok ? 1 : 0);
					return 1;
				}

				static int BotSetUnitTeam(lua_State* state)
				{
					const unsigned long handle =
						static_cast<unsigned long>(luaL_checkinteger(state, 1));
					const int team = static_cast<int>(luaL_checkinteger(state, 2));
					if(!IsAllowedNativeHandle(handle))
					{
						HuntLog("[HUNT] unit_team: refused 0x%08X (local/our bot/not native AI)",
							static_cast<unsigned>(handle));
						lua_pushboolean(state, 0);
						return 1;
					}
					Yelo::datum_index index;
					index = handle;
					auto* unit = Yelo::blam::object_get_and_verify_type<
						Yelo::Objects::s_unit_datum>(index);
					if(!unit)
					{
						lua_pushboolean(state, 0);
						return 1;
					}
					unit->object.owner_team = static_cast<Yelo::Enums::game_team>(team);
					if(!unit->object.player_index.IsNull())
					{
						auto& players = Yelo::Players::Players();
						const int32 pindex = unit->object.player_index.index;
						if(pindex >= 0 && pindex < players.Header.max_datum)
						{
							auto& player = players.Datums()[pindex];
							if(player.GetHeader() != 0)
							{
								player.team_index = static_cast<int16>(team);
								player.network_player.team_index = static_cast<Yelo::sbyte>(team);
							}
						}
					}
					HuntLog("[HUNT] unit_team: unit 0x%08X -> team %d (tick %ld)",
						static_cast<unsigned>(handle), team, Yelo::blam::game_time_get());
					lua_pushboolean(state, 1);
					return 1;
				}

				static int BotSetCamouflage(lua_State* state)
				{
					const unsigned long handle =
						static_cast<unsigned long>(luaL_checkinteger(state, 1));
					const float power = static_cast<float>(luaL_checknumber(state, 2));
					if(!IsAllowedNativeHandle(handle))
					{
						HuntLog("[HUNT] camo: refused 0x%08X (local/our bot/not native AI)",
							static_cast<unsigned>(handle));
						lua_pushboolean(state, 0);
						return 1;
					}
					Yelo::datum_index index;
					index = handle;
					auto* unit = Yelo::blam::object_get_and_verify_type<
						Yelo::Objects::s_unit_datum>(index);
					if(!unit)
					{
						lua_pushboolean(state, 0);
						return 1;
					}
					unit->unit.camo_power = power;
					HuntLog("[HUNT] camo: unit 0x%08X camo_power %.3f (tick %ld)",
						static_cast<unsigned>(handle), power, Yelo::blam::game_time_get());
					lua_pushboolean(state, 1);
					return 1;
				}

				/* 160b: braindead a NATIVE actor only. The handle is a unit;
				   actor_braindead takes the actor datum from unit.actor_index. */
				static int BotSetActorBraindead(lua_State* state)
				{
					const unsigned long handle =
						static_cast<unsigned long>(luaL_checkinteger(state, 1));
					const bool braindead = lua_toboolean(state, 2) != 0;
					if(!IsAllowedNativeHandle(handle))
					{
						HuntLog("[HUNT] braindead: refused 0x%08X (local/our bot/not native AI)",
							static_cast<unsigned>(handle));
						lua_pushboolean(state, 0);
						return 1;
					}
					Yelo::datum_index unit_index;
					unit_index = handle;
					auto* unit = Yelo::blam::object_get_and_verify_type<
						Yelo::Objects::s_unit_datum>(unit_index);
					if(!unit || unit->unit.actor_index.IsNull())
					{
						lua_pushboolean(state, 0);
						return 1;
					}
					Yelo::blam::actor_braindead(unit->unit.actor_index, braindead);
					HuntLog("[HUNT] braindead: unit 0x%08X actor 0x%08X -> %d (tick %ld)",
						static_cast<unsigned>(handle), unit->unit.actor_index.handle,
						braindead ? 1 : 0, Yelo::blam::game_time_get());
					lua_pushboolean(state, 1);
					return 1;
				}

				static void RegisterApi(lua_State* state)
				{
					static const luaL_Reg functions[] =
					{
						{ "count",			BotCount },
						{ "set_count",		BotSetCount },
						{ "get_pos",		BotGetPos },
						{ "set_goal",		BotSetGoal },
						{ "get_players",	BotGetPlayers },
						{ "spawn_object",	BotSpawnObject },
						{ "say",			BotSay },
						{ "log",			BotLog },

						{ "read_u8",		MemReadU8 },
						{ "read_u16",		MemReadU16 },
						{ "read_u32",		MemReadU32 },
						{ "read_f32",		MemReadF32 },
						{ "write_u8",		MemWriteU8 },
						{ "write_u16",		MemWriteU16 },
						{ "write_u32",		MemWriteU32 },
						{ "write_f32",		MemWriteF32 },

						{ "get_unit_data",	BotGetUnitData },
						{ "set_unit_pos",	BotSetUnitPos },
						{ "set_unit_health",BotSetUnitHealth },
						{ "get_anim_state",	BotGetAnimState },
						{ "set_anim_state",	BotSetAnimState },
						{ "get_scenario_info", BotGetScenarioInfo },
						{ "spawn",			BotSpawn },
						{ "start_coroutine", BotSpawn },
						{ "wait_ticks",		BotWaitTicks },
						{ "set_bot_team",	BotSetBotTeam },
					{ "get_weapon_info", BotGetWeaponInfo },
					{ "get_inventory",	BotGetInventory },
					{ "equip_weapon",	BotEquipWeapon },
					{ "drop_weapon",	BotDropWeapon },
					{ "hsc_execute",	BotHscExecute },
					{ "clean_debris",	BotCleanDebris },
					{ "assign_weapon_to_unit", BotAssignWeaponToUnit },
					{ "set_unit_team",	BotSetUnitTeam },
					{ "set_camouflage",	BotSetCamouflage },
					{ "set_actor_braindead", BotSetActorBraindead },

						{ NULL, NULL }
					};

					luaL_newlib(state, functions);
					lua_setglobal(state, "bots");
				}
				/* ------------------------------------------------------------------ */
				/* the scripts                                                        */
				/* ------------------------------------------------------------------ */

				static int FindScript(const char* name)
				{
					for(int index = 0; index < g_script_count; index++)
						if(_stricmp(g_scripts[index].name, name) == 0)
							return index;
					return -1;
				}

				static int LoadScripts()
				{
					WIN32_FIND_DATAA found;
					HANDLE search;
					char pattern[MAX_PATH];
					int loaded = 0;
					bool seen[k_maximum_scripts];
					int index;

					if(!g_state)
						return -1;

					for(index = 0; index < g_script_count; index++)
						seen[index] = false;

					sprintf(pattern, "%s\\*.lua", k_scripts_folder);
					search = FindFirstFileA(pattern, &found);

					if(search == INVALID_HANDLE_VALUE)
						return 0;

					do
					{
						char path[MAX_PATH];
						int entry;

						if(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
							continue;

						entry = FindScript(found.cFileName);
						if(entry < 0 && g_script_count < k_maximum_scripts)
						{
							entry = g_script_count++;
							strncpy(g_scripts[entry].name, found.cFileName, k_maximum_script_name - 1);
							g_scripts[entry].name[k_maximum_script_name - 1] = 0;
							/* a script found for the first time starts OFF: it is
							   turned on by hand from the F8 menu, so a folder
							   with many scripts never changes the game until
							   its owner says so */
							/* auto_nav_forge.lua is the universal navigation
						   engine: always loaded and driven by NavEngineTick,
						   independently of the F8 user script switches */
						g_scripts[entry].enabled =
							_stricmp(found.cFileName, "auto_nav_forge.lua") == 0;
						}
						if(entry < 0)
							continue;

						seen[entry] = true;

						if(!g_scripts[entry].enabled)
							continue;	/* toggled OFF from the menu */

						sprintf(path, "%s\\%s", k_scripts_folder, found.cFileName);

						if(luaL_loadfile(g_state, path) == LUA_OK)
						{
							if(lua_pcall(g_state, 0, 0, 0) != LUA_OK)
							{
								OutputDebugStringA("OpenCE bots lua: script error: ");
								OutputDebugStringA(lua_tostring(g_state, -1));
								OutputDebugStringA("\n");
								lua_pop(g_state, 1);
							}
							else
							{
								loaded++;
							}
						}
						else
						{
							OutputDebugStringA("OpenCE bots lua: cannot load: ");
							OutputDebugStringA(path);
							OutputDebugStringA("\n");
							lua_pop(g_state, 1);
						}
					} while(FindNextFileA(search, &found));

					FindClose(search);

					/* forget the entries of scripts no longer on disk */
					{
						int write = 0;

						for(index = 0; index < g_script_count; index++)
						{
							if(!seen[index])
								continue;
							if(write != index)
								g_scripts[write] = g_scripts[index];
							write++;
						}
						g_script_count = write;
					}

					return loaded;
				}

				/* ------------------------------------------------------------------ */
				/* the lifecycle                                                      */
				/* ------------------------------------------------------------------ */

				static int CallGlobal(const char* name, int arguments)
				{
					lua_State* state = g_state;

					if(!state)
						return 0;

					lua_getglobal(state, name);
					if(!lua_isfunction(state, -1))
					{
						/* the function sits above the arguments pushed by the
						   caller: drop them together, or the stack would grow
						   every tick (a slow leak that ends in a silent exit) */
						lua_pop(state, 1 + arguments);
						return 0;
					}

					lua_insert(state, -(arguments + 1));

					if(lua_pcall(state, arguments, LUA_MULTRET, 0) != LUA_OK)
					{
						OutputDebugStringA("OpenCE bots lua: callback error: ");
						OutputDebugStringA(lua_tostring(state, -1));
						OutputDebugStringA("\n");
						lua_pop(state, 1);
						return 0;
					}

					return 1;
				}

				/* the scripts live next to the game executable (not a fixed
				   C:\HALOCE path): <exe dir>\bots\scripts\*.lua */
				static void ResolveScriptsFolder()
				{
					char exe[MAX_PATH] = {0};
					if(GetModuleFileNameA(nullptr, exe, MAX_PATH) == 0)
					{
						strcpy_s(k_scripts_folder, "bots\\scripts");
						return;
					}

					char* slash = strrchr(exe, '\\');
					if(slash)
						slash[1] = 0;
					else
						exe[0] = 0;

					sprintf_s(k_scripts_folder, sizeof(k_scripts_folder),
						"%sbots\\scripts", exe);

					/* a clean install carries only dinput8.dll: create the
					   scripts folder next to the executable */
					char bots_folder[MAX_PATH];
					sprintf_s(bots_folder, sizeof(bots_folder), "%sbots", exe);
					CreateDirectoryA(bots_folder, nullptr);
					CreateDirectoryA(k_scripts_folder, nullptr);
				}

				void Initialize()
				{
					if(g_state)
						return;

					ResolveScriptsFolder();
					g_state = luaL_newstate();
					if(!g_state)
						return;

					ClearCoroutines();
					luaL_openlibs(g_state);
					RegisterApi(g_state);
					LuaBridge::RegisterApi(g_state);	/* §156: opence.* */
					/* §158D: the Forge store (forge_core.lua) is no longer
					   loaded here: it is created on demand, so neither the
					   startup nor the map load runs its code */
					g_forge_core_loaded = false;
					g_map_load_pending = false;
					g_map_load_tick = -1;
					g_loaded_scripts = LoadScripts();
					memset(g_goal_set, 0, sizeof(g_goal_set));
					ClearCoroutines();
				}

				/* §158D: lazy Forge store. The first F6 open (or the 30th
				   game tick of a loaded map, see ProcessPendingMapLoad)
				   loads bots\forge_scripts\forge_core.lua. */
				void EnsureForgeCoreLoaded()
				{
					if(!g_state || g_forge_core_loaded)
						return;
					/* set first: a script with an error is not retried on
					   every menu keypress */
					g_forge_core_loaded = true;

					const char* core = LuaBridge::ForgeCorePath();
					if(!core || !core[0])
						return;
					HuntLog("[HUNT] forge_core: loading '%s'", core);
					if(luaL_loadfile(g_state, core) == LUA_OK)
					{
						if(lua_pcall(g_state, 0, 0, 0) != LUA_OK)
						{
							OutputDebugStringA("OpenCE bots lua: forge_core error: ");
							OutputDebugStringA(lua_tostring(g_state, -1));
							OutputDebugStringA("\n");
							lua_pop(g_state, 1);
						}
					}
					else
						lua_pop(g_state, 1);	/* error chunk on the stack */
					HuntLog("[HUNT] forge_core: loaded");
				}

				/* §158D: everything OnMapLoad used to run inside
				   InitializeForNewMap (LuaBridge reset, forge_core, on_map_load)
				   is deferred to a real game tick of the loaded map. */
				void ProcessPendingMapLoad()
				{
					if(!g_state)
						return;

					const long tick = Yelo::blam::game_time_get();

					if(g_map_load_pending)
					{
						g_map_load_pending = false;
						/* a manual reload (F9, empty name) dispatches at once;
						   a real map change waits k_forge_core_delay_ticks */
						g_map_load_tick = tick;
						g_map_load_immediate = (g_pending_map[0] == 0);
						HuntLog("[HUNT] lua: pending map load consumed (map '%s', tick %ld)",
							g_pending_map, tick);
						LuaBridge::OnMapLoad();	/* clears §156/§158A arrays */
						HuntLog("[HUNT] lua: bridge reset done");
					}

					if(g_map_load_dispatched)
						return;
					if(!g_map_load_immediate)
					{
						if(g_map_load_tick < 0 ||
						   tick < g_map_load_tick + k_forge_core_delay_ticks)
							return;
					}
					g_map_load_dispatched = true;
					g_map_load_immediate = false;

					HuntLog("[HUNT] lua: dispatching on_map_load (tick %ld)", tick);
					EnsureForgeCoreLoaded();
					lua_pushstring(g_state, g_pending_map);
					CallGlobal("on_map_load", 1);
					HuntLog("[HUNT] lua: on_map_load done");
				}

				void Dispose()
				{
					if(!g_state)
						return;

					ClearCoroutines();
					lua_close(g_state);
					g_state = nullptr;
					g_loaded_scripts = 0;
				}

				bool EnsureScriptEnabledForReload(const char* name)
				{
					if(!name || !name[0])
						return false;
					if(FindScript(name) < 0 && g_state)
						LoadScripts();	/* discover files added after startup */
					const int entry = FindScript(name);
					if(entry < 0)
						return false;
					g_scripts[entry].enabled = true;
					return true;
				}

				int Reload(bool force)
				{
					/* §158L: one reload per game tick at most. A held key or a
					   repeated request was reloading the VM and re-dispatching
					   on_map_load again and again in the same tick */
					static long last_reload_tick = -1;
					const long now = Yelo::blam::game_time_get();
					if(now == last_reload_tick && !force)
					{
						HuntLog("[HUNT] lua: reload ignored (same tick %ld)", now);
						return g_state ? g_loaded_scripts : -1;
					}
					last_reload_tick = now;
					HuntLog("[HUNT] lua: reload requested (tick %ld)", now);

					if(!g_state)
					{
						Initialize();
						if(g_state)
							OnMapLoad("");
						return g_state ? g_loaded_scripts : -1;
					}

					/* §158Y: persist learned nav nodes before lua_close(). */
					{
						const int persist_top = lua_gettop(g_state);
						lua_getglobal(g_state, "opence_nav_save");
						if(lua_isfunction(g_state, -1))
						{
							if(lua_pcall(g_state, 0, 0, 0) != LUA_OK)
								lua_pop(g_state, 1);
							HuntLog("[HUNT] nav saved before reload");
						}
						else
							lua_pop(g_state, 1);
						lua_settop(g_state, persist_top);
					}
					Dispose();
					HuntLog("[HUNT] lua: old state closed");
					Initialize();
					HuntLog("[HUNT] lua: state recreated (%d script(s) loaded)", g_loaded_scripts);
					if(g_state)
						OnMapLoad("");

					return g_loaded_scripts;
				}

				int ForgeStoreCall(const char* function, const char* string_arg, int int_arg)
				{
					if(!g_state || !function || !function[0])
						return -1;
					lua_State* state = g_state;
					const int top = lua_gettop(state);
					lua_getglobal(state, function);
					if(!lua_isfunction(state, -1))
					{
						/* §47: restore the stack on every path, or a missing
						   store function leaks a value per menu keypress */
						lua_settop(state, top);
						return -1;
					}
					if(string_arg)
						lua_pushstring(state, string_arg);
					else
						lua_pushnil(state);
					lua_pushinteger(state, int_arg);
					if(lua_pcall(state, 2, 1, 0) != LUA_OK)
					{
						OutputDebugStringA("OpenCE bots lua: forge store error: ");
						OutputDebugStringA(lua_tostring(state, -1));
						OutputDebugStringA("\n");
						lua_settop(state, top);
						return -1;
					}
					const int result = lua_isnumber(state, -1) ?
						static_cast<int>(lua_tointeger(state, -1)) : 0;
					lua_settop(state, top);
					return result;
				}

				void OnMapLoad(const char* map_name)
				{
					if(!g_state)
						return;

					/* §157: checkpoints and BSP-cluster transitions happen
					   inside the same map. Keep the ON/OFF script state, its
					   coroutines and the learned nav graph: only a real map
					   name change resets them. */
					static char last_map[128] = {0};
					const char* name = map_name ? map_name : "";
					const bool same_map = name[0] && last_map[0] &&
					                      _stricmp(name, last_map) == 0;
					if(same_map)
						return;

					memset(g_goal_set, 0, sizeof(g_goal_set));
					ClearCoroutines();
					strcpy_s(last_map, sizeof(last_map), name);

					/* §158D: nothing of the Lua/Forge layer runs here: this
					   function is called from InitializeForNewMap, which the
					   engine may reach while it is still setting the map up.
					   The bridge reset, forge_core.lua and the scripts'
					   on_map_load are queued for a real game tick of the
					   loaded map (ProcessPendingMapLoad). */
					/* §158V: InitializeForNewMap passes "" ; resolve the real short
					   map name here so auto_nav_forge.lua can key nav_cache */
					if(!name[0])
					{
						const char* resolved = Yelo::OpenCE::Bots::LuaBridge::CurrentMapName();
						if(resolved && resolved[0])
							name = resolved;
					}
					strcpy_s(g_pending_map, sizeof(g_pending_map), name);
					g_map_load_pending = true;
					g_map_load_dispatched = false;
				}

				void OnTick(long tick)
				{
					if(!g_state)
						return;

					lua_pushinteger(g_state, tick);
					CallGlobal("on_tick", 1);

					/* the coroutines the scripts started */
					RunCoroutines();

					/* §156: F8 buttons ask the script to save the graph or
					   export/import the Forge layout. A missing callback is a
					   no-op; the stack is restored in either case (the §47
					   silent-exit bug must not come back). */
					{
						const int action = LuaBridge::ConsumeAction();
						if(action == 1 || action == 2 || action == 3)
						{
							const char* callback = action == 1 ? "opence_nav_save" :
							                       action == 2 ? "opence_forge_export" :
							                                     "opence_forge_import";
							const int top = lua_gettop(g_state);
							bool called = CallGlobal(callback, 0) != 0;
							lua_settop(g_state, top);

							/* §157: Save Nav must work even if the script was
							   [OFF]: switch it on and reload, then save. */
							if(!called && action == 1 &&
							   SetScriptEnabled("auto_nav_forge.lua", true))
							{
								/* §158Y: never Reload()+save in the same tick:
								   the fresh VM has no learned nodes. Re-queue. */
								LuaBridge::RequestAction(1);
								called = true;
							}
							if(!called)
								OutputDebugStringA("OpenCE bots Lua: auto_nav_forge.lua callback unavailable\n");
						}
					}
				}

				/* Universal nav engine. Called once per game tick from the
				   server/client pre-game hooks, after the map/warmup guards,
				   so it runs even with every user script switched off. The
				   callback is optional and CallGlobal restores the stack. */
				void NavEngineTick(long tick)
				{
					if(!g_state)
						return;

					lua_pushinteger(g_state, static_cast<lua_Integer>(tick));
					CallGlobal("opence_nav_engine_tick", 1);
				}

				bool OnBotThink(int bot_index, int player_slot, unsigned long unit_handle,
					s_think_override* out)
				{
					if(!g_state || !out)
						return false;

					memset(out, 0, sizeof(*out));

					lua_pushinteger(g_state, bot_index);
					lua_pushinteger(g_state, player_slot);
					lua_pushinteger(g_state, static_cast<lua_Integer>(unit_handle));

					if(!CallGlobal("on_bot_think", 3))
						return false;

					if(!lua_istable(g_state, -1))
					{
						lua_pop(g_state, 1);
						return false;
					}

					out->has = 1;

					lua_getfield(g_state, -1, "move_x");
					if(lua_isnumber(g_state, -1)) out->move_x = static_cast<float>(lua_tonumber(g_state, -1));
					lua_pop(g_state, 1);

					lua_getfield(g_state, -1, "move_y");
					if(lua_isnumber(g_state, -1)) out->move_y = static_cast<float>(lua_tonumber(g_state, -1));
					lua_pop(g_state, 1);

					lua_getfield(g_state, -1, "yaw");
					if(lua_isnumber(g_state, -1)) out->yaw = static_cast<float>(lua_tonumber(g_state, -1));
					lua_pop(g_state, 1);

					lua_getfield(g_state, -1, "pitch");
					if(lua_isnumber(g_state, -1)) out->pitch = static_cast<float>(lua_tonumber(g_state, -1));
					lua_pop(g_state, 1);

					lua_getfield(g_state, -1, "fire");
					if(lua_isboolean(g_state, -1)) out->fire = lua_toboolean(g_state, -1);
					else if(lua_isnumber(g_state, -1)) out->fire = lua_tointeger(g_state, -1) != 0;
					lua_pop(g_state, 1);

					lua_getfield(g_state, -1, "jump");
					if(lua_isboolean(g_state, -1)) out->jump = lua_toboolean(g_state, -1);
					else if(lua_isnumber(g_state, -1)) out->jump = lua_tointeger(g_state, -1) != 0;
					lua_pop(g_state, 1);

					lua_getfield(g_state, -1, "action");
					if(lua_isboolean(g_state, -1)) out->action = lua_toboolean(g_state, -1);
					else if(lua_isnumber(g_state, -1)) out->action = lua_tointeger(g_state, -1) != 0;
					lua_pop(g_state, 1);

					lua_pop(g_state, 1);	/* the returned table */

					return true;
				}

				bool GetBotGoal(int bot_index, float* x, float* y, float* z,
					bool* out_override_combat)
				{
					if(bot_index < 0 || bot_index >= k_maximum_goal_bots || !g_goal_set[bot_index])
						return false;

					if(g_goals[bot_index].until_tick >= 0 &&
						Yelo::blam::game_time_get() > g_goals[bot_index].until_tick)
					{
						g_goal_set[bot_index] = false;
						return false;
					}

					if(x) *x = g_goals[bot_index].x;
					if(y) *y = g_goals[bot_index].y;
					if(z) *z = g_goals[bot_index].z;
					if(out_override_combat) *out_override_combat = g_goals[bot_index].override_combat;
					return true;
				}

				int ScriptCount()
				{
					return g_script_count;
				}

				bool GetScriptEntry(int index, char* name, int name_size, bool* enabled)
				{
					if(index < 0 || index >= g_script_count)
						return false;

					if(name && name_size > 0)
					{
						strncpy(name, g_scripts[index].name, name_size - 1);
						name[name_size - 1] = 0;
					}
					if(enabled)
						*enabled = g_scripts[index].enabled;

					return true;
				}

				bool SetScriptEnabled(const char* name, bool enabled)
				{
					const int entry = FindScript(name);

					if(entry < 0)
						return false;

					/* turning a script off lets it undo what it changed (the
					   zombie script gives the bots their teams back) */
					if(!enabled && g_state && g_scripts[entry].enabled)
					{
						lua_getglobal(g_state, "on_disable");
						if(lua_isfunction(g_state, -1))
						{
							if(lua_pcall(g_state, 0, 0, 0) != LUA_OK)
							{
								OutputDebugStringA("OpenCE bots lua: on_disable error: ");
								OutputDebugStringA(lua_tostring(g_state, -1));
								OutputDebugStringA("\n");
								lua_pop(g_state, 1);
							}
						}
						else
						{
							lua_pop(g_state, 1);
						}
					}

					g_scripts[entry].enabled = enabled;
					/* §158L: every [ON]/[OFF] change leaves a line (whoever did it) */
					HuntLog("[HUNT] script '%s' -> %s (tick %ld)",
						name, enabled ? "[ON]" : "[OFF]", Yelo::blam::game_time_get());
					return true;
				}

				bool AnyScriptEnabled()
				{
					if(!g_state)
						return false;

					for(int index = 0; index < g_script_count; index++)
						if(g_scripts[index].enabled)
							return true;

					return false;
				}

				bool HasAnyGoal()
				{
					for(int index = 0; index < k_maximum_goal_bots; index++)
						if(g_goal_set[index])
							return true;

					return false;
				}
			};
		};
	};
};
