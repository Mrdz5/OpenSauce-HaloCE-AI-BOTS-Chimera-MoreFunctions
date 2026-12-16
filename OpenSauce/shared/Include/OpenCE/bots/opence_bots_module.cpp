/*
 * OpenCE bots -> OpenSauce: module (local/LAN bots).
 *
 * This milestone adds bot players to a local game only:
 *
 *  - up to fifteen synthetic players are created in the live player data array,
 *    each with its own machine slot (the server's client machine table gets a
 *    matching entry that shares the host machine's connection) and with
 *    local_player_index == NONE;
 *  - their actions are computed by the vendored OpenCE bots;
 *  - the actions are applied to the units' own control data (never to the
 *    local player's controls), through the engine's own unit_control.
 *
 * Where the actions are computed and applied:
 *
 *  - CE 1.10's game tick (0x45C0F0) calls the server's
 *    players_update_before_game (0x476C30) and then the units' update
 *    (0x451410). The server's function is the one that applies the control
 *    data of every player (it calls unit_control, 0x566EB0, once per
 *    player). The hook is the end of that function, so the bots' control
 *    data is written after the engine's own and before the units are
 *    updated: the bots move and fire in the very same tick.
 *  - the same hooks OpenSauce's Players component exposes are used, so no
 *    engine code is patched outside of them. The module's hooks are
 *    installed after the Players component's and are restored on Dispose.
 *  - the game's own update (the component's Update) is the fallback: when
 *    the engine's server hook does not run, the bots still act.
 *
 * F6 adds one bot; Shift+F6 adds four. The Count setting can also be set in
 * the OpenCE.Bots XML container and is honoured when a map starts.
 */
#include "Common/Precompile.hpp"
#include "OpenCE/bots/opence_bots_module.hpp"
#include "OpenCE/bots/opence_bots_net.hpp"
#include "OpenCE/bots/opence_lua_bridge.hpp"	/* §156: sensor + Lua nav goal */

#include <blamlib/Halo1/cache/cache_files_globals.hpp>
#include <blamlib/Halo1/game/game_allegiance.hpp>
#include <blamlib/Halo1/game/game_time.hpp>
#include <blamlib/Halo1/game/player_structures.hpp>
#include <blamlib/Halo1/main/console.hpp>
#include <blamlib/Halo1/main/main.hpp>
#include <blamlib/Halo1/memory/data.hpp>
#include <blamlib/Halo1/networking/network_client_manager.hpp>
#include <blamlib/Halo1/networking/network_client_manager_structures.hpp>
#include <blamlib/Halo1/networking/network_game_manager.hpp>
#include <blamlib/Halo1/networking/network_game_manager_structures.hpp>
#include <blamlib/Halo1/networking/network_server_manager.hpp>
#include <blamlib/Halo1/networking/network_server_manager_structures.hpp>
#include <blamlib/Halo1/networking/player_update_client.hpp>
#include <blamlib/Halo1/networking/player_update_server.hpp>
#include <blamlib/Halo1/items/item_structures.hpp>
#include <blamlib/Halo1/render/render.hpp>
#include <blamlib/Halo1/interface/first_person_weapons.hpp>
#include <blamlib/Halo1/rasterizer/rasterizer.hpp>	/* 159M: model LOD */
#include <YeloLib/cache/cache_files_yelo_base.hpp>
#include "Rasterizer/ShaderExtension/ShaderExtension.hpp"
#include "Rasterizer/GBuffer.hpp"	/* 159L: FP viewmodel */	/* 159J: FOV override */
#include <blamlib/Halo1/items/weapon_structures.hpp>
#include <blamlib/Halo1/objects/damage.hpp>
#include <blamlib/Halo1/objects/object_structures.hpp>
#include <blamlib/Halo1/objects/objects.hpp>
#include <blamlib/Halo1/items/weapon_definitions.hpp>
#include <blamlib/Halo1/tag_files/tag_groups.hpp>
#include <blamlib/Halo1/units/biped_definitions.hpp>
#include <blamlib/Halo1/units/unit_structures.hpp>
#include <blamlib/Halo1/units/units.hpp>

#include "Game/GameEngine.hpp"
#include "Game/Players.hpp"
#include "Memory/MemoryInterface.hpp"
#include "Networking/Networking.hpp"
#include "Settings/Settings.hpp"

#include "OpenCE/bots/opence_bots_settings.hpp"
#include "OpenCE/bots/opence_bots_types.h"
#include "OpenCE/bots/opence_bots_path.h"
#include "OpenCE/bots/opence_bots_map.hpp"
#include "OpenCE/bots/opence_bots_weapons.hpp"
#include "OpenCE/bots/opence_bots_vehicles.hpp"
#include "OpenCE/bots/opence_bots_movement.hpp"
#include "OpenCE/bots/opence_bots_lua.hpp"
#include "OpenCE/bots/opence_bots_menu.hpp"
#include "OpenCE/bots/opence_master_window.hpp"
#include "OpenCE/bots/opence_bots_donor.hpp"
#include "OpenCE/bots/opence_bots_ballistics.hpp"

#include <cmath>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * The vendored OpenCE bot sources are compiled with the project's stdcall
 * default, so their entry points are stdcall. They are declared here (and
 * not through bots.h) to keep the OpenCE headers out of this translation
 * unit: only the boundary types cross over.
 */
extern "C" void __stdcall bots_initialize_for_new_map(void);
extern "C" void __stdcall bots_dispose_from_old_map(void);
extern "C" void __stdcall bots_update_actions(struct opence_player_action* actions);
extern "C" void __stdcall bots_network_player(long bot_index, struct opence_network_player* player);
/* the vendored session helpers: what bots.c itself considers a bot machine
   and how many bots its own settings ask for */
extern "C" int __stdcall bots_machine_is_bot(long machine_index);
extern "C" long __stdcall bots_wanted_count(void);
/* the same gates bots_update_actions checks before it looks at any player */
extern "C" unsigned char __stdcall game_engine_running(void);
extern "C" unsigned char __stdcall network_game_is_splitscreen_local(void);
/* the bots' own view of the players: player_data is the bridge's
   descriptor, datum_get the accessor the iterator uses. The trace calls
   them to prove that a bot player is reachable through that very path. */
extern "C" extern void* player_data;
extern "C" void* __stdcall datum_get(void* data, long index);
/* opence_bots_runtime.cpp: the player mirror bots.c reads, for the trace */
extern "C" const struct opence_player_datum* __stdcall opence_bots_player_mirror(long absolute_index);
/* opence_bots_bridge.cpp: the campaign AI (alive, hostile biped units) */
extern "C" long __stdcall opence_bots_collect_hostiles(long team_index,
	long* unit_indices, long* team_indices, long maximum_count);
extern "C" unsigned char __stdcall opence_bots_segment_clear(const float* from,
	const float* to, long ignore_object_index, long accept_object_index,
	long accept_object_index2);
/* §147: structure raycast with hit point + surface normal */
extern "C" unsigned char __stdcall opence_bots_raycast_surface(const float* from,
	const float* to, float* out_point, float* out_normal);

namespace Yelo
{
	namespace Players
	{
#define __EL_INCLUDE_ID			__EL_INCLUDE_GAME
#define __EL_INCLUDE_FILE_ID	__EL_GAME_PLAYERS
#include "Memory/_EngineLayout.inl"
	};
};

namespace Yelo
{
	namespace OpenCE
	{
		namespace Bots
		{
			/*
			 * The bots only write the actions of the players they control, so
			 * the array is poisoned before they are called: an action that
			 * still holds the poison was not written by the bots, and its
			 * player is none of their business.
			 */
			static const unsigned long k_poison_control_flags = 0xFFFFFFFFUL;

			/* the most bots CE 1.10 can hold, shared with the settings
			   (k_bots_maximum): 16 machine slots less the human's own machine */
			static const int32 k_maximum_bots = k_bots_maximum;

			/*
			 * The bots' actions array is indexed by the player's absolute
			 * index, and the OpenCE sources bound that index by their own
			 * session limit (HALO_PORT_MAXIMUM_NETWORK_PLAYERS, 128 in the
			 * build of bots.c), not by CE's player count (16). The buffer is
			 * that big, so that an index the bots consider valid is never a
			 * write past its end.
			 */
			static const int32 k_maximum_action_players = 128;

			/* ------------------------------------------------------------------ */
			/* the trace file                                                      */
			/*                                                                      */
			/* The console trace is filtered by the settings (and by the game's    */
			/* developer mode); the disk trace is written only while the Trace     */
			/* setting is on, so a normal run leaves no file behind. While it is   */
			/* open it is flushed on every line, so that a run in which nothing    */
			/* happens still says which link of the chain broke: the hooks, the    */
			/* brain, the action, the unit or the control.                          */
			/* ------------------------------------------------------------------ */

			static const char* const k_trace_path = "C:\\HALOCE\\opence_bots_trace.log";
			/* the remote client gets its own file: two processes opening the
			   same log at once made the second one fail (the client's trace
			   stayed empty while the host held the file) */
			static const char* const k_trace_path_client = "C:\\HALOCE\\opence_bots_trace_client.log";

			static FILE* g_trace_file = nullptr;
			static const char* g_trace_open_path = nullptr;
			static bool g_trace_console_mirror = false;

			/* the log this process writes to right now: a machine that is a
			   network client uses its own file */
			static const char* CurrentTracePath()
			{
				return Yelo::blam::game_connection() == Yelo::Enums::_game_connection_network_client
					? k_trace_path_client
					: k_trace_path;
			}

			/* how many entries of the frame update and of each hook have been
			   logged in full (after that, once a second is enough to see the
			   counters move without filling the disk) */
			static int32 g_update_entries = 0;
			static int32 g_server_entries = 0;
			static int32 g_client_entries = 0;
			static const int32 k_verbose_entries = 200;

			static bool TraceEnabled()
			{
				return c_settings_bots::Instance().Get().m_trace.GetConst();
			}

			/* opens the file while Trace is on and closes it when Trace goes
			   off, so the setting can be flipped while the game runs. The
			   path follows the connection: when this process becomes a
			   network client its lines go to the client log. */
			static void TraceFileUpdate()
			{
				const char* path = CurrentTracePath();

				if(TraceEnabled())
				{
					if(g_trace_file && g_trace_open_path &&
						strcmp(g_trace_open_path, path) == 0)
						return;

					if(g_trace_file)
					{
						fprintf(g_trace_file, "===== trace moved to %s =====\n", path);
						fflush(g_trace_file);
						fclose(g_trace_file);
						g_trace_file = nullptr;
						g_trace_open_path = nullptr;
					}

					if(fopen_s(&g_trace_file, path, "a") != 0)
						g_trace_file = nullptr;

					if(g_trace_file)
					{
						g_trace_open_path = path;
						fprintf(g_trace_file,
							"\n===== OpenCE bots: module trace =====\n"
							"frame updates and tick hooks are logged in full for the first %d entries, then once a second\n",
							k_verbose_entries);
						fflush(g_trace_file);
					}
				}
				else if(g_trace_file)
				{
					fprintf(g_trace_file, "===== trace off =====\n");
					fflush(g_trace_file);
					fclose(g_trace_file);
					g_trace_file = nullptr;
					g_trace_open_path = nullptr;
				}
			}

			static void TraceFileOpen()
			{
				TraceFileUpdate();
			}

			static void TraceFile(bool mirror, const char* format, ...)
			{
				TraceFileUpdate();
				if(!g_trace_file)
					return;

				va_list arguments;
				va_start(arguments, format);
				vfprintf(g_trace_file, format, arguments);
				va_end(arguments);

				fputc('\n', g_trace_file);
				fflush(g_trace_file);

				if(mirror && g_trace_console_mirror)
				{
					/* the same line on screen when the console trace is on:
					   it is already formatted, so it goes out as one string */
					va_start(arguments, format);
					char buffer[1024];
					_vsnprintf_s(buffer, sizeof(buffer), _TRUNCATE, format, arguments);
					va_end(arguments);
					Yelo::blam::console_response_printf(false, "%s", buffer);
				}
			}

			static void TraceFileClose()
			{
				if(g_trace_file)
				{
					fprintf(g_trace_file, "===== end of the run =====\n");
					fflush(g_trace_file);
					fclose(g_trace_file);
					g_trace_file = nullptr;
				}
			}

			/* ------------------------------------------------------------------ */
			/* the campaign log: unconditional, independent of the Trace setting  */
			/* ------------------------------------------------------------------ */

			static const char* const k_campaign_log_path =
				"C:\\HALOCE\\opence_bots_campaign.log";
			static FILE* g_campaign_log = nullptr;

			static void CampaignLog(const char* format, ...)
			{
				if(!g_campaign_log)
				{
					if(fopen_s(&g_campaign_log, k_campaign_log_path, "a") != 0 ||
						!g_campaign_log)
						return;
				}

				va_list arguments;
				va_start(arguments, format);
				vfprintf(g_campaign_log, format, arguments);
				va_end(arguments);

				fputc('\n', g_campaign_log);
				fflush(g_campaign_log);
			}

			static void CampaignLogClose()
			{
				if(g_campaign_log)
				{
					fprintf(g_campaign_log, "===== end of the campaign log =====\n");
					fflush(g_campaign_log);
					fclose(g_campaign_log);
					g_campaign_log = nullptr;
				}
			}

			/* writes to <dir EXE>\opence_boot.log even when the module's
			   trace setting is off (used by the donor/checkpoint pipeline) */
			static void BootLogLine(const char* format, ...)
			{
				char path[MAX_PATH] = {0};
				if(GetModuleFileNameA(nullptr, path, MAX_PATH) == 0)
					return;
				char* slash = strrchr(path, '\\');
				if(!slash)
					return;
				slash[1] = 0;
				strcat_s(path, "opence_boot.log");

				FILE* file = nullptr;
				if(fopen_s(&file, path, "a") != 0 || !file)
					return;
				fputs("[BOTS] ", file);
				va_list args;
				va_start(args, format);
				vfprintf(file, format, args);
				va_end(args);
				fputc('\n', file);
				fflush(file);
				fclose(file);
			}

			/* the first machine index the vendored bots consider a bot's:
			   derived from bots.c itself (bots_network_player fills the machine
			   of bot 0), never assumed here, so a change of the session limits
			   in bots.c's build cannot silently make the module look at the
			   wrong machines */
			static int32 g_first_bot_machine = -1;

			/* one-shot report masks (bit per player datum index), reset on each
			   new map: which bots had a damage effect suppressed, and which
			   ones had their local_player_index clobbered by the engine */
			static uint32 g_bot_effect_reported = 0;
			static uint32 g_local_overwrite_reported = 0;
			/* bit per machine: a bot slot the engine had marked for removal
			   (a client's disconnect cleanup) and the module kept */
			static uint32 g_bot_removal_reported = 0;

			/*
			 * Explicit registry of what THIS module created: only these
			 * machine slots and roster slots are bots. A remote human
			 * client also has machine_index 1..15 and local_player_index
			 * NONE on the server, so the machine range alone cannot tell
			 * them apart - these flags can: they are set only in
			 * CreateBotPlayer, and only for slots that were free of real
			 * remote connections at that moment.
			 */
			static bool g_bot_machine_slots[Yelo::Enums::k_maximum_network_machine_count] = {};
			static bool g_bot_player_slots[Yelo::Enums::k_network_game_maximum_player_count] = {};

			/*
			 * Phase 3: which remote machines have already been sent the
			 * add_player_ingame (23) of every live bot. A machine that joins
			 * mid-game only gets the initial game-settings packet, which
			 * omits the bots (their machine slots do not carry
			 * is_joined_to_game), so each newly joined remote machine is
			 * re-announced the bots once (SyncBotsToJoinedMachines).
			 */
			static bool g_bots_synced_machines[Yelo::Enums::k_maximum_network_machine_count] = {};

			/* one-shot report: a machine that is validated (bit 1) but not
			   level loaded (bit 2) yet. Announcing the bots to a machine in
			   that window (the join handshake) is what made the client lose
			   the connection: the add-player message is reliable and rides
			   the server game update, which the client cannot consume before
			   it is ingame */
			static bool g_bots_waiting_machines[Yelo::Enums::k_maximum_network_machine_count] = {};

			/* the game tick at which a joined+loaded remote machine was first
			   seen, and how many ticks to wait after that before announcing
			   the bots. The client sets its own state ingame and sends
			   client_loaded before its first game tick; broadcasting the
			   add-player messages in that window creates player datums whose
			   update-client action queue is not initialized yet, and the
			   action-queue walk (0x4798E0 -> 0x47CB30) crashed at 0x47CB4F.
			   One second of game ticks lets the client be fully inside its
			   loop (all its tables and update-client state set up). */
			static long g_bots_ready_tick[Yelo::Enums::k_maximum_network_machine_count] = {};
			static const long k_bots_sync_delay_ticks = 30;
			/* after the msg 23 announcements the bots' current bipeds are
			   re-created so the server sends the native unit creation to the
			   clients, linked to the player_datum they just created */
			static long g_bots_respawn_tick = -1;
			static const long k_bots_respawn_delay_ticks = 10;

			/* campaign: the unit each bot is driving (registered as it is
			   spawned or adopted), and the next tick at which a bot with no
			   unit may be spawned directly */
			static Yelo::datum_index g_campaign_bot_units[k_maximum_bots] = {};
			static long g_campaign_spawn_tick[k_maximum_bots] = {};
			/* a dead or checkpoint-invalidated bot waits this many ticks
			   before its Spartan is spawned again */
			static long g_campaign_respawn_tick[k_maximum_bots] = {};
			static const long k_campaign_respawn_delay_ticks = 90;
			/* §157: F8-controlled respawn delay and loadout. 0 instant(30t),
			   1 normal(90t), 2 tactical(240t), 3 no respawn. Loadouts 0..4. */
			static int g_campaign_respawn_index = 1;
			static int g_campaign_loadout_index = 0;

			static long CampaignRespawnDelayTicks()
			{
				switch(g_campaign_respawn_index)
				{
				case 0: return 30;
				case 2: return 240;
				case 3: return -1;		/* never respawn */
				default: return 90;
				}
			}
			static bool LoadoutBipedAllowed(const char* name)
			{
				if(!name) return false;
				switch(g_campaign_loadout_index)
				{
				case 1: case 2:	/* Spartan UNSC / Heavy */
					return strstr(name, "cyborg") || strstr(name, "spartan");
				case 3:			/* Elite Covenant */
					return strstr(name, "elite") != nullptr;
				case 4:			/* Heavy Grunt (controlled §152 exception) */
					return strstr(name, "grunt") != nullptr;
				default:
					return strstr(name, "cyborg") || strstr(name, "spartan") ||
					       strstr(name, "elite");
				}
			}
			static bool LoadoutWeaponAllowed(const char* name)
			{
				if(!name) return false;
				switch(g_campaign_loadout_index)
				{
				case 1:	/* Spartan UNSC */
					return strstr(name, "assault rifle") || strstr(name, "assault_rifle") ||
					       strstr(name, "shotgun") || strstr(name, "pistol") ||
					       strstr(name, "sniper");
				case 2:	/* Spartan Heavy */
					return strstr(name, "rocket") || strstr(name, "flamethrower");
				case 3:	/* Elite Covenant */
					return strstr(name, "plasma rifle") || strstr(name, "plasma_rifle") ||
					       strstr(name, "needler") || strstr(name, "plasma pistol") ||
					       strstr(name, "plasma_pistol") || strstr(name, "energy sword") ||
					       strstr(name, "energy_sword");
				case 4:	/* Heavy Grunt: only the fuel rod / plasma cannon */
					return strstr(name, "fuel rod") || strstr(name, "fuel_rod") ||
					       strstr(name, "plasma cannon") || strstr(name, "plasma_cannon");
				default:
					return true;	/* the existing whitelist below still applies */
				}
			}
			/* detects a checkpoint load / revert (game time goes backwards) */
			static long g_last_campaign_tick = -1;
			static int32 g_campaign_purge_ticks = 0;
			static bool g_was_in_progress = false;
			static bool g_donor_injected_for_map = false;
			static const long k_campaign_spawn_retry_ticks = 120;

			static Yelo::Networking::s_network_connection* HostConnection();
			static bool MachineIsRemote(int32 machine_index);
			static void SyncBotsToJoinedMachines();
			static void RespawnBotsAfterAnnounce();
			static bool RemoveOneBot(bool adjust_setting);
			static bool IsCampaignMap();
			/* §158C: the map was not loaded yet when InitializeForNewMap ran */
			static bool g_map_init_pending = false;
			/* §158Y: purga diferida tras un checkpoint/revert */
			static bool g_campaign_purge_pending = false;
			static long g_campaign_purge_at_tick = -1;
			/* §159A: sweeps savegame zombie bipeds once per map */
			static bool g_zombie_sweep_done = false;
			/* §159E: earliest tick the sweep may run (-1 = map load + 45) */
			static long g_zombie_sweep_at_tick = -1;
			/* §159I: next allowed spawn tick (reset on checkpoint/revert) */
			static long g_campaign_next_spawn_tick = 0;
			/* §158E: the tick InitializeForNewMap finished on; the mod stays
			   inert for k_map_grace_ticks after it (the engine is still
			   finishing the network/object setup of the new game) */
			static long g_map_loaded_tick = -1;
			static const long k_map_grace_ticks = 5;
			/* §158G: how long the animation repair keeps watching the table */
			static const long k_anim_repair_ticks = 60;
			/* §159A: bot units are deleted weapons first (no orphan parent) */
			static void SafeDeleteBotUnit(Yelo::datum_index unit_index);
			static bool CreateBotPlayer(int32 bot_index);
			int32 BotCount();

			/* the game tick the bot creation last ran on (declared here so
			   ResetBotStateForNewGame can reset it) */
			static long g_last_create_tick = -1;

			/* CE 1.10 retail addresses hooked for the bots' local identity:
			   - 0x4F238A: damage dispatch, "mov eax,[eax+218h]" (victim unit's
			     player index), 6 bytes; 0x4F2390 continues the block,
			     0x4F2427 is the next damaged object.
			   - 0x457660: player_effect_start, "mov ecx,ds:[0x815920]",
			     6 bytes; 0x457666 continues the function. */
			static const uintptr_t k_ptr_damage_effect_dispatch = 0x4F238A;
			static const uintptr_t k_ptr_damage_effect_dispatch_resume = 0x4F2390;
			static const uintptr_t k_ptr_damage_effect_dispatch_skip = 0x4F2427;
			static const uintptr_t k_ptr_player_effect_start = 0x457660;
			static const uintptr_t k_ptr_player_effect_start_resume = 0x457666;

			/* retail client add-player-to-game (0x4DD270), probed at its
			   entry only when this process is a network client. It logs the
			   decoded 0x20-byte record and the client state so the exact
			   branch that rejects an add-player message is visible. */
			static const uintptr_t k_ptr_client_add_player_to_game = 0x4DD270;
			/* diagnostic isolation: the msg 23 handler entry and the
			   client's out-of-sync/close entry (0x4DF690 / 0x4DC740) */
			static const uintptr_t k_ptr_client_msg23_handler = 0x4DF690;
			static const uintptr_t k_ptr_client_out_of_sync = 0x4DC740;
			/* client message handlers that can end the game: remove player
			   ingame (msg 24) and game over (msg 25) */
			static const uintptr_t k_ptr_client_msg24_handler = 0x4DF730;
			static const uintptr_t k_ptr_client_msg25_handler = 0x4DF7F0;
			/* the server's send-to-one-machine (0x4E4DA0): EAX = machine
			   index (0..15 or -1; compared with the slot's machine_index at
			   +0xC), __cdecl with 7..15 stack arguments (the CALLER cleans:
			   add esp,1Ch / 38h / 3Ch), AL = result. Guarded so a bot
			   machine (registered, no real remote connection) is never
			   written to; the bots' entity/position/team replication goes
			   through the broadcasts (0x4E4E30/0x4E4EF0), which already
			   skip any machine without the is_joined_to_game bit. */
			static uintptr_t k_ptr_server_send_to_machine = 0x4E4DA0;
			static uintptr_t k_ptr_server_send_to_machine_resume = 0x4E4DA5;
			/* circular-queue dequeue of the per-player action queue
			   (0x47CB30; the crash site 0x47CB4F is inside it) */
			static uintptr_t k_ptr_action_queue_dequeue = 0x47CB30;
			static uintptr_t k_ptr_action_queue_dequeue_resume = 0x47CB36;
			/* the per-player action queue sums/counts in 0x4798E0:
			   0x47998E (before the entry loop) and 0x4799A0 (entry load) */
			static uintptr_t k_ptr_action_queue_sum = 0x47998E;
			static uintptr_t k_ptr_action_queue_sum_resume = 0x479994;
			static uintptr_t k_ptr_action_queue_entry = 0x4799A0;
			static uintptr_t k_ptr_action_queue_entry_resume = 0x4799A6;
			static uintptr_t k_ptr_action_queue_player_next = 0x479D23;
			static uintptr_t k_ptr_action_queue_entry_null = 0x4799B7;

			/* ---- AOB (sig-scan) resolution of the retail hooks ------------
			   A patched executable (4GB/No-CD/FOV/HXE) keeps the code
			   identical but may move the PE entry or rewrite headers, so a
			   hook is used when its retail address still holds the known
			   bytes; otherwise the pattern is searched in .text. If a
			   pattern is missing the hook is disabled alone (log), never a
			   crash. */
			static uintptr_t g_unit_control_address = 0x566EB0;
			static uintptr_t g_broadcast_address = 0x4E4FC0;

			static bool AobMatches(const unsigned char* address, const char* pattern)
			{
				for(; *pattern; )
				{
					while(*pattern == ' ') pattern++;
					if(*pattern == 0) break;

					if(pattern[0] == '?' && pattern[1] == '?')
					{
						address++;
						pattern += 2;
						continue;
					}

					char token[3] = { pattern[0], pattern[1], 0 };
					const unsigned char value = static_cast<unsigned char>(
						strtoul(token, nullptr, 16));
					if(*address != value)
						return false;
					address++;
					pattern += 2;
				}
				return true;
			}

			static uintptr_t AobFind(const char* pattern)
			{
				const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr));
				if(!base)
					return 0;

				auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
				if(dos->e_magic != IMAGE_DOS_SIGNATURE)
					return 0;
				auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);

				auto* section = IMAGE_FIRST_SECTION(nt);
				for(int index = 0; index < nt->FileHeader.NumberOfSections; index++, section++)
				{
					if(strncmp(reinterpret_cast<const char*>(section->Name), ".text", 5) != 0)
						continue;

					const unsigned char* start = reinterpret_cast<const unsigned char*>(
						base + section->VirtualAddress);
					const size_t size = section->Misc.VirtualSize;

					for(size_t offset = 0; offset + 32 < size; offset++)
						if(AobMatches(start + offset, pattern))
							return base + section->VirtualAddress + offset;
					return 0;
				}
				return 0;
			}

			static bool ResolveHook(uintptr_t& address, const char* pattern,
				const char* name)
			{
				if(address && AobMatches(reinterpret_cast<const unsigned char*>(address), pattern))
				{
					TraceFile(true, "aob: %s at retail 0x%08X (verified)", name,
						static_cast<unsigned>(address));
					return true;
				}

				const uintptr_t found = AobFind(pattern);
				if(found)
				{
					TraceFile(true, "aob: %s relocated 0x%08X -> 0x%08X", name,
						static_cast<unsigned>(address), static_cast<unsigned>(found));
					address = found;
					return true;
				}

				TraceFile(true, "aob: %s NOT FOUND - hook disabled", name);
				Yelo::blam::console_response_printf(false,
					"OpenCE bots: %s not found in this executable - disabled", name);
				address = 0;
				return false;
			}

			static void ResolveBotHooks()
			{
				static const char* k_aob_send =
					"51 53 57 8B F8 32 C0 33 C9 8D 96 04 04 00 00";
				static const char* k_aob_dequeue =
					"53 55 8B 6C 24 0C 57 8B F8 83 C8 FF 89 07 89 47 04 89 47 08";
				static const char* k_aob_sum =
					"81 EC EC 00 00 00 A1 ?? ?? ?? ?? 53 55 56 89 44 24 14 57 35 72 65 74 69";
				static const char* k_aob_unit_control =
					"8B 0D ?? ?? ?? ?? 8B 49 34 55 8B 6C 24 08 25 FF FF 00 00 66 83 3D ?? ?? ?? ?? 02";
				static const char* k_aob_broadcast =
					"81 EC 28 06 00 00 53 56 57 8B F0 6A 01 B9 08 00 00 00";
				static const char* k_aob_object_delete =
					"8B 0D ?? ?? ?? ?? 8B 51 34 57 8B F8 25 FF FF 00 00 8D 04 40 8B 44 82 08 8B 40 04";

				if(ResolveHook(k_ptr_server_send_to_machine, k_aob_send, "BotMachineSend"))
					k_ptr_server_send_to_machine_resume = k_ptr_server_send_to_machine + 5;

				if(ResolveHook(k_ptr_action_queue_dequeue, k_aob_dequeue, "ActionQueueDequeue"))
					k_ptr_action_queue_dequeue_resume = k_ptr_action_queue_dequeue + 6;

				uintptr_t sum = 0x4798E0;
				if(ResolveHook(sum, k_aob_sum, "ActionQueueSum"))
				{
					const uintptr_t delta = sum - 0x4798E0;
					k_ptr_action_queue_sum = 0x47998E + delta;
					k_ptr_action_queue_sum_resume = 0x479994 + delta;
					k_ptr_action_queue_entry = 0x4799A0 + delta;
					k_ptr_action_queue_entry_resume = 0x4799A6 + delta;
					k_ptr_action_queue_player_next = 0x479D23 + delta;
					k_ptr_action_queue_entry_null = 0x4799B7 + delta;
				}
				else
				{
					k_ptr_action_queue_sum = 0;
					k_ptr_action_queue_entry = 0;
				}

				ResolveHook(g_unit_control_address, k_aob_unit_control, "UnitControl");
				ResolveHook(g_broadcast_address, k_aob_broadcast, "BroadcastPlayerAdded");

				uintptr_t object_delete = 0x4F94E0;
				ResolveHook(object_delete, k_aob_object_delete, "object_delete (verify)");
			}

			extern "C" uintptr_t opence_bots_broadcast_address()
			{
				return g_broadcast_address;
			}

			static int32 FirstBotMachine()
			{
				if(g_first_bot_machine < 0)
				{
					struct opence_network_player probe = {};
					bots_network_player(0, &probe);
					g_first_bot_machine = static_cast<int32>(probe.machine_index);
					if(g_first_bot_machine < 0)
						g_first_bot_machine = 0;
				}
				return g_first_bot_machine;
			}

			static bool g_initialized = false;

			/* whether the bots were prepared for the current map */
			static bool g_bots_initialized = false;

			/* the actions of the last tick, indexed by player index */
			static std::vector<struct opence_player_action> g_actions;

			static void DeliverControl(Yelo::Objects::s_unit_datum* unit,
				Yelo::datum_index unit_index,
				const Yelo::Objects::s_unit_control_data& control);
			static bool g_f6_was_down = false;
			static bool g_forge_active = false;      /* §143 Forge freeze */
			/* §145 campaign AI mode: 0 Hybrid FirePos+Mind, 1 Native FirePos, 2 BotMind Free */
			static int32 g_campaign_ai_mode = 0;
			/* §145 per-slot cover claim and flank identity */
			static Yelo::real_point3d g_bot_claims[k_maximum_bots];
			static bool g_bot_has_claim[k_maximum_bots] = {};
			static float g_bot_flank[k_maximum_bots];
			/* §146 combat strafe hold + 360° guard */
			static int32 g_strafe_hold[k_maximum_bots] = {};
			static float g_strafe_sign[k_maximum_bots] = {};
			static float g_watch_yaw[k_maximum_bots] = {};
			static int32 g_ledge_turn_cooldown[k_maximum_bots] = {};   /* §148 */
			/* §149: anti-spin failsafe */
			static int32 g_ledge_off[k_maximum_bots] = {};
			/* §150 unstuck progress detector */
			static int32 g_unstuck_cooldown[k_maximum_bots] = {};
			static int32 g_unstuck_off[k_maximum_bots] = {};
			static int32 g_unstuck_ticks[k_maximum_bots] = {};
			static int32 g_unstuck_attempts[k_maximum_bots] = {};
			static float g_unstuck_sign[k_maximum_bots] = {};
			static float g_unstuck_start[k_maximum_bots][2] = {};
			/* §151 tactical cooldowns */
			static int32 g_grenade_cooldown[k_maximum_bots] = {};
			static int32 g_melee_cooldown[k_maximum_bots] = {};
			static int32 g_pickup_cooldown[k_maximum_bots] = {};
			static int32 g_evade_ticks[k_maximum_bots] = {};
			static float g_evade_sign[k_maximum_bots] = {};
			/* §153 trigger physics per slot */
			static int32 g_charge_ticks[k_maximum_bots] = {};
			static int32 g_charge_hold[k_maximum_bots] = {};   /* §154 release hold */
			/* §155 short target memory (45 ticks) */
			static long g_los_memory_unit[k_maximum_bots] = {};
			static int32 g_los_memory_ticks[k_maximum_bots] = {};
			static int32 g_semi_ticks[k_maximum_bots] = {};
			static int32 g_burst_ticks[k_maximum_bots] = {};
			static int32 g_ledge_spins[k_maximum_bots] = {};
			static float g_ledge_spin_pos[k_maximum_bots][3] = {};
			/* §159E: fire hold-off after a spawn / target change, while the
			   weapon is still turning toward the enemy */
			static long g_bot_fire_holdoff_until[k_maximum_bots] = {};
			static long g_bot_last_target[k_maximum_bots] = {};
			static Yelo::datum_index g_forge_grab = Yelo::datum_index::null;
			static Yelo::datum_index g_forge_enemy_units[16] = {};
			struct s_forge_snapshot
			{
				Yelo::datum_index biped_tag;
				int32 team;
				Yelo::real_point3d position;
			};
			static s_forge_snapshot g_forge_snapshots[64];
			static int32 g_forge_snapshot_count = 0;
			static bool g_f9_was_down = false;

			/// <summary>	Whether the bots are wanted in this game. </summary>
			static bool Enabled()
			{
				return c_settings_bots::Instance().Get().m_count.GetConst() > 0;
			}

			/// <summary>
			///	Why the bots may not act, or nullptr when they may. The
			///	reason is part of the trace, so that a game where the bots
			///	do nothing says why.
			/// </summary>
			static const char* MayActReason()
			{
				if(!Enabled())
					return "bots are disabled (Count is 0)";
				if(!Yelo::blam::game_in_progress())
					return "no game in progress";
				if(!(Yelo::GameState::IsLocal() || Yelo::GameState::IsServer()))
					return "this machine is neither the local game nor the server";
				return nullptr;
			}

			/// <summary>
			///	Whether the bots may act: only in a local game, which no other
			///	machine sees, so that no message of the network protocol changes.
			/// </summary>
			static bool MayAct()
			{
				return MayActReason() == nullptr;
			}

			/*
			 * Whether the network structures (server->game, client_machines,
			 * update_server_globals) may be touched right now. In the menu
			 * (levels\ui\ui) and in the pregame lobby the engine has not sized
			 * them for the game being started, so EnsureBotMachines /
			 * CreateBotPlayer / BroadcastAddPlayerIngame / InjectAction must
			 * not touch them there (that is what crashed at 0x47CB4F during
			 * START GAME). A pure local game has no server, so it is always
			 * allowed.
			 */
			static bool MayTouchNetwork()
			{
				/* a campaign map is a local game: there is no roster or
				   join handshake to protect, and blocking here left the
				   bots unable to be created at all */
				if(IsCampaignMap())
					return true;
				auto* server = Yelo::Networking::NetworkGameServer();
				return !server || Net::ServerIngame();
			}

			/*
			 * The host's MAX PLAYERS bounds the bots: one roster slot is the
			 * human, so at most maximum_players - 1 bots. The engine sizes
			 * the roster/queue arrays from maximum_players at START GAME, so
			 * a bot beyond this cap would index past them.
			 */
			static int32 MaximumAllowedBots()
			{
				/* campaign: the bots are local (no roster slot is spent on
				   them), so the whole machine budget is available - the
				   host's MAX PLAYERS is 1 there and used to clamp this to
				   1 - 1 = 0, which is why F6 / the F8 arrow never raised
				   the count */
				if(IsCampaignMap())
					return k_maximum_bots;

				int32 cap = k_maximum_bots;
				if(auto* server = Yelo::Networking::NetworkGameServer())
				{
					const int32 room = static_cast<int32>(server->game.maximum_players) - 1;
					if(room < cap)
						cap = room;
				}
				return cap < 0 ? 0 : cap;
			}

			static int32 WantedBotCount()
			{
				const int32 count = c_settings_bots::Instance().Get().m_count.GetConst();
				const int32 cap = MaximumAllowedBots();
				const int32 wanted = count < 0 ? 0 : count;
				return wanted > cap ? cap : wanted;
			}

			static void EnsureBotsInitialized()
			{
				if(g_bots_initialized)
					return;

				bots_initialize_for_new_map();
				g_bots_initialized = true;
			}

			static bool IsBotPlayer(const Yelo::Players::s_player_datum& player)
			{
				const int32 machine = player.network_player.machine_index;
				const int32 first = FirstBotMachine();
				if(machine < first || machine >= first + k_bots_maximum)
					return false;
				/* only machines this module created are bots: a remote
				   human client on machine 1..15 is NOT a bot */
				if(machine >= 0 &&
					machine < static_cast<int32>(Yelo::Enums::k_maximum_network_machine_count) &&
					!g_bot_machine_slots[machine])
					return false;
				/* belt and braces: the roster slot must be ours too */
				const int32 slot = player.network_player.player_list_index;
				if(slot >= 0 &&
					slot < static_cast<int32>(Yelo::Enums::k_network_game_maximum_player_count) &&
					!g_bot_player_slots[slot])
					return false;
				/* and the machine slot must not belong to a real remote
				   connection (it would have taken the slot over) */
				if(MachineIsRemote(machine))
					return false;
				return true;
			}

			/* a machine slot this module created for a bot (never a real
			   remote client's): __stdcall, the naked guard pushes one arg */
			static bool __stdcall IsBotMachineIndex(int32 machine_index)
			{
				if(machine_index < 0 ||
					machine_index >= static_cast<int32>(Yelo::Enums::k_maximum_network_machine_count))
					return false;
				if(!g_bot_machine_slots[machine_index])
					return false;
				if(MachineIsRemote(machine_index))
					return false;
				return true;
			}

			/*
			 * Guard on the server's send-to-one-machine (0x4E4DA0). Once
			 * the bots are back in server->game.players (they have to be, or
			 * the server never replicates their units/positions/teams to
			 * the human clients), the per-player send paths resolve each
			 * player's machine and write to it through this function. The
			 * bot machines share the host's loopback connection, so a write
			 * to them would loop back into this process. Bot machines are
			 * never targets: report the send as done and return without
			 * touching the connection. The real clients' broadcasts
			 * (0x4E4E30 / 0x4E4EF0) are untouched and do carry the bots'
			 * entities to machine 1..
			 */
			API_FUNC_NAKED static void PLATFORM_API BotMachineSendGuard()
			{
				API_FUNC_NAKED_START_()
					pushad
					push	eax
					call	IsBotMachineIndex
					test	al, al
					jne		skip
					popad
					/* the overwritten prologue: push ecx; push ebx;
					   push edi; mov edi,eax */
					push	ecx
					push	ebx
					push	edi
					mov		edi, eax
					push	0x4E4DA5
					ret
				skip:
					popad
					mov		al, 1			// "written": nothing to send to a bot
					/* 0x4E4DA0 is __cdecl: it reads its arguments and the
					   CALLER cleans them, with a count that differs per call
					   site (add esp,1Ch here, 38h/3Ch at 0x4EB755/0x4F1DBB).
					   An early return must therefore pop NOTHING. */
					ret
				API_FUNC_NAKED_END_()
			}

			/*
			 * Whether a player datum index (the raw handle the engine passes
			 * in EAX to player_effect_start, 0x457660, and to the damage-effect
			 * block of the damage dispatch, 0x4F238A) belongs to a bot.
			 * __stdcall on purpose: the naked guards below call it with one
			 * pushed argument and let the callee clean it.
			 */
			static bool __stdcall IsBotPlayerIndex(int32 player_index)
			{
				auto& players = Yelo::Players::Players();
				const int32 index = player_index & 0xFFFF;
				if(index < 0 || index >= players.Header.max_datum)
					return false;

				const auto& player = players.Datums()[index];
				if(player.GetHeader() == 0)
					return false;

				const Yelo::datum_index handle = Yelo::datum_index::Create(
					static_cast<Yelo::datum_index::index_t>(index), player.GetHeader());
				if(handle.handle != static_cast<Yelo::uint32>(player_index))
					return false;	/* stale salt: not this generation of the slot */

				if(!IsBotPlayer(player))
					return false;

				/* self-diagnosing: say once per bot that the engine tried to
				   draw a damage effect for it (the symptom this guard removes) */
				if(index < 32 && (g_bot_effect_reported & (1UL << index)) == 0)
				{
					g_bot_effect_reported |= (1UL << index);
					TraceFile(true, "damage effect suppressed for bot player %d (handle 0x%08X, machine %d)",
						index, static_cast<unsigned>(player_index),
						static_cast<int>(player.network_player.machine_index));
					Yelo::blam::console_response_printf(false,
						"OpenCE bots: damage HUD effect suppressed for bot player %d (machine %d)",
						index, static_cast<int>(player.network_player.machine_index));
				}
				return true;
			}

			/*
			 * Guard 1: the damage dispatch's player-effect block (0x4F238A,
			 * "mov eax,[eax+218h]" = the victim unit's player index, 6 bytes).
			 * For a bot victim the whole block is skipped: neither the local
			 * player_effect_start (0x457660) nor the server's
			 * network_damage_player_effect (0x457530, which would send the
			 * indicator to the bot's machine slot - a slot that shares the
			 * host's loopback connection, so the host's own HUD drew the red
			 * arrows and played the first-person impact sound) runs.
			 * The overwritten instruction is 6 bytes; the 5-byte jmp leaves
			 * one byte that is never executed (both paths jump past it).
			 */
			API_FUNC_NAKED static void PLATFORM_API DamageEffectDispatchGuard()
			{
				API_FUNC_NAKED_START_()
					pushad
					mov		eax, dword ptr [eax+218h]	// victim player index (the overwritten instruction)
					push	eax
					call	IsBotPlayerIndex
					test	al, al
					jne		bot_victim
					popad
					mov		eax, dword ptr [eax+218h]	// recreate the original register state
					push	0x4F2390					// cmp eax,-1; ... (original flow)
					ret
				bot_victim:
					popad
					push	0x4F2427					// next damaged object (skip the effect block)
					ret
				API_FUNC_NAKED_END_()
			}

			/*
			 * Guard 2: player_effect_start itself (0x457660, "mov ecx,
			 * ds:[0x815920]", 6 bytes). Defense in depth for the other callers
			 * (e.g. damage.c's direct player_effect_start): a bot player never
			 * gets a local damage effect drawn (the function resolves the
			 * victim's local_player_index; if anything ever set a bot's to 0,
			 * the human's HUD would light up - this guard makes that
			 * impossible). EAX = player index, nothing pushed at entry, so a
			 * plain ret is a balanced early return.
			 */
			API_FUNC_NAKED static void PLATFORM_API PlayerEffectStartGuard()
			{
				API_FUNC_NAKED_START_()
					pushad
					push	eax
					call	IsBotPlayerIndex
					test	al, al
					jne		bot_player
					popad
					mov		ecx, dword ptr ds:[00815920h]	// the overwritten instruction
					push	0x457666
					ret
				bot_player:
					popad
					ret
				API_FUNC_NAKED_END_()
			}

			/*
			 * Diagnostic probe for the client's add-player-to-game
			 * (0x4DD270). Only logs when this process is a network client.
			 * It prints the decoded 0x20-byte record, the client's state and
			 * count, the player data capacity and whether the target slot
			 * already has a datum, plus the roster entry with the same
			 * machine/controller (the duplicate that 0x4E1930 rejects).
			 */
			static bool __stdcall AddPlayerIngameProbe(const void* player_ptr)
			{
				const auto connection = Yelo::blam::game_connection();
				const bool is_client = connection == Yelo::Enums::_game_connection_network_client;
				const bool is_server = connection == Yelo::Enums::_game_connection_network_server;
				/* the listen server's own (local) client goes through this
				   same function when a message loops back from the local
				   connection: logging it there shows why 0x4DD270 fails */
				if((!is_client && !is_server) || !player_ptr)
					return true;

				const Yelo::uint32* raw = static_cast<const Yelo::uint32*>(player_ptr);
				const auto* player =
					static_cast<const Yelo::Networking::s_network_game_player*>(player_ptr);
				auto* client = is_client ? Yelo::Networking::NetworkGameClient() : nullptr;
				auto* server = is_server ? Yelo::Networking::NetworkGameServer() : nullptr;
				auto& players = Yelo::Players::Players();

				const int32 slot = player->player_list_index;
				const bool datum_at_slot = slot >= 0 &&
					slot < players.Header.max_datum &&
					players.Datums()[slot].GetHeader() != 0;

				int32 match = -1;
				const Yelo::Networking::s_network_game* roster_game =
					client ? &client->game : (server ? &server->game : nullptr);
				if(roster_game)
				{
					for(int32 i = 0;
						i < static_cast<int32>(Yelo::Enums::k_network_game_maximum_player_count);
						i++)
					{
						const auto& entry = roster_game->players[i];
						if(entry.machine_index == player->machine_index &&
							entry.controller_index == player->controller_index)
						{
							match = i;
							break;
						}
					}
				}

				TraceFile(false,
					"%s [ADD23] raw %08X %08X %08X %08X %08X %08X %08X %08X | "
					"machine %d ctrl %d list %d team %d color %d icon %d | "
					"client count %d max %d state %d | players max_datum %d datum_at_slot %d roster_match %d",
					client ? "[CLIENT]" : "[SERVER]",
					raw[0], raw[1], raw[2], raw[3], raw[4], raw[5], raw[6], raw[7],
					static_cast<int>(player->machine_index),
					static_cast<int>(player->controller_index),
					static_cast<int>(player->player_list_index),
					static_cast<int>(player->team_index),
					static_cast<int>(player->primary_color_index),
					static_cast<int>(player->icon_index),
					roster_game ? static_cast<int>(roster_game->player_count) : -1,
					roster_game ? static_cast<int>(roster_game->maximum_players) : -1,
					client ? static_cast<int>(client->state) : static_cast<int>(server->state),
					static_cast<int>(players.Header.max_datum),
					datum_at_slot ? 1 : 0,
					match);

				/* If the client's roster already carries this exact
				   machine/controller (a settings update raced the announce),
				   network_game_add_player (0x4E1930) would reject the add as a
				   duplicate and 0x4DD270 would close the game. Remove that
				   stale entry first so the engine's add really adds it (the
				   add then re-creates the same entry, count unchanged). The
				   client's own machine is never touched. */
				if(client && match >= 0 &&
					match != static_cast<int>(client->machine_index))
				{
					auto& entry = client->game.players[match];
					if(entry.machine_index == player->machine_index &&
						entry.controller_index == player->controller_index)
					{
						entry.machine_index = -1;
						entry.controller_index = -1;
						entry.team_index = -1;
						entry.player_list_index = -1;
						entry.name[0] = 0;
						if(client->game.player_count > 0)
							client->game.player_count--;
						TraceFile(true,
							"[CLIENT] [ADD23] duplicate roster entry %d removed for machine %d controller %d before the add",
							match,
							static_cast<int>(player->machine_index),
							static_cast<int>(player->controller_index));
					}
				}
				return true;
			}

			API_FUNC_NAKED static void PLATFORM_API AddPlayerIngameEntryHook()
			{
				API_FUNC_NAKED_START_()
					pushad
					push	eax
					call	AddPlayerIngameProbe
					popad
					/* the original prologue: push ebx; push esi;
					   mov esi,eax; xor bl,bl */
					push	ebx
					push	esi
					mov		esi, eax
					xor		bl, bl
					push	0x4DD276
					ret
				API_FUNC_NAKED_END_()
			}

			/* logs the caller of the message-23 handler and of the client's
			   out-of-sync function, so the exact close path is known */
			static bool __stdcall Msg23EntryProbe(Yelo::uint32 caller)
			{
				const auto connection = Yelo::blam::game_connection();
				if(connection == Yelo::Enums::_game_connection_network_client)
					TraceFile(true, "[CLIENT] [MSG23] handler 0x4DF690 entered from 0x%08X", caller);
				else if(connection == Yelo::Enums::_game_connection_network_server)
					TraceFile(true, "[SERVER] [MSG23] handler 0x4DF690 entered from 0x%08X (local connection loopback)", caller);
				return true;
			}

			static bool __stdcall ClientCloseProbe(Yelo::uint32 caller,
				Yelo::uint32 client_ptr)
			{
				const auto connection = Yelo::blam::game_connection();
				if(connection == Yelo::Enums::_game_connection_network_client)
					TraceFile(true, "[CLIENT] [CLOSE] 0x4DC740 entered from 0x%08X (client 0x%08X)",
						caller, client_ptr);
				else if(connection == Yelo::Enums::_game_connection_network_server)
					TraceFile(true,
						"[SERVER] [CLOSE] 0x4DC740 entered from 0x%08X (client 0x%08X): the local "
						"client went out of sync - the add of a player whose datum already exists "
						"(bot) or a rejected message",
						caller, client_ptr);
				return true;
			}

			API_FUNC_NAKED static void PLATFORM_API Msg23EntryHook()
			{
				API_FUNC_NAKED_START_()
					pushad
					push	dword ptr [esp+20h]		// return address at entry
					call	Msg23EntryProbe
					popad
					/* the original prologue: sub esp,28h; push edi; mov edi,eax */
					sub		esp, 28h
					push	edi
					mov		edi, eax
					push	0x4DF696
					ret
				API_FUNC_NAKED_END_()
			}

			API_FUNC_NAKED static void PLATFORM_API ClientCloseHook()
			{
				API_FUNC_NAKED_START_()
					pushad
					push	ebx
					push	dword ptr [esp+24h]		// return address at entry
					call	ClientCloseProbe
					popad
					mov		al, byte ptr ds:[00633468h]	// the overwritten instruction
					push	0x4DC745
					ret
				API_FUNC_NAKED_END_()
			}

			static bool __stdcall Msg24RemoveProbe(Yelo::uint32 caller)
			{
				if(Yelo::blam::game_connection() == Yelo::Enums::_game_connection_network_client)
					TraceFile(true, "[CLIENT] [MSG24] remove_player_ingame handler 0x4DF730 entered from 0x%08X", caller);
				return true;
			}

			static bool __stdcall Msg25GameOverProbe(Yelo::uint32 caller)
			{
				if(Yelo::blam::game_connection() == Yelo::Enums::_game_connection_network_client)
					TraceFile(true, "[CLIENT] [MSG25] game_over handler 0x4DF7F0 entered from 0x%08X", caller);
				return true;
			}

			API_FUNC_NAKED static void PLATFORM_API Msg24RemoveHook()
			{
				API_FUNC_NAKED_START_()
					pushad
					push	dword ptr [esp+20h]
					call	Msg24RemoveProbe
					popad
					sub		esp, 2Ch
					mov		eax, dword ptr [esi+00000ADCh]
					push	0x4DF739
					ret
				API_FUNC_NAKED_END_()
			}

			API_FUNC_NAKED static void PLATFORM_API Msg25GameOverHook()
			{
				API_FUNC_NAKED_START_()
					pushad
					push	dword ptr [esp+20h]
					call	Msg25GameOverProbe
					popad
					mov		eax, dword ptr [esi+00000ADCh]
					sub		esp, 20h
					push	0x4DF7F9
					ret
				API_FUNC_NAKED_END_()
			}

			/*
			 * 0x47CB30 is the simple-circular-queue dequeue used on each
			 * player datum's s_action_queue (player +0x120). player_new
			 * (0x476340) leaves user_data (+0x128) and start/end (+0x12C/
			 * +0x130) at -1 until the client's update-client initializes
			 * them; the dequeue then does "mov ebx,[user_data+end*4]" with
			 * user_data = -1, crashing at 0x47CB4F. An uninitialized queue
			 * is simply empty: return false instead of dereferencing it.
			 */
			API_FUNC_NAKED static void PLATFORM_API ActionQueueDequeueGuard()
			{
				API_FUNC_NAKED_START_()
					pushad
					mov		eax, dword ptr [esp+24h]	// queue pointer (one stack arg)
					test	eax, eax
					je		queue_empty
					mov		ecx, dword ptr [eax+8]	// user_data
					test	ecx, ecx
					je		queue_empty
					cmp		ecx, 0FFFFFFFFh
					je		queue_empty
					mov		edx, dword ptr [eax+0Ch]	// start
					cmp		edx, 0FFFFFFFFh
					je		queue_empty
					mov		ecx, dword ptr [eax+10h]	// end
					cmp		ecx, 0FFFFFFFFh
					je		queue_empty
					popad
					/* the original prologue: push ebx; push ebp;
					   mov ebp,[esp+0Ch] */
					push	ebx
					push	ebp
					mov		ebp, dword ptr [esp+0Ch]
					push	0x47CB36
					ret
				queue_empty:
					popad
					xor		eax, eax				// false: no entry
					ret
				API_FUNC_NAKED_END_()
			}

			/*
			 * 0x47998E: first access to the player's action queue in the
			 * 0x4798E0 walk (it sums the remaining ticks of the queued
			 * entries). Same uninitialized queue as the dequeue: player_new
			 * leaves user_data/start/end at -1. An invalid queue is empty:
			 * skip this player datum and go to the next one (0x479D23).
			 */
			API_FUNC_NAKED static void PLATFORM_API ActionQueueSumGuard()
			{
				API_FUNC_NAKED_START_()
					pushad
					mov		eax, ebp					// player datum
					test	eax, eax
					je		sum_skip
					mov		ecx, dword ptr [eax+128h]	// user_data
					test	ecx, ecx
					je		sum_skip
					cmp		ecx, 0FFFFFFFFh
					je		sum_skip
					mov		ecx, dword ptr [eax+12Ch]	// start
					cmp		ecx, 0FFFFFFFFh
					je		sum_skip
					mov		ecx, dword ptr [eax+130h]	// end
					cmp		ecx, 0FFFFFFFFh
					je		sum_skip
					popad
					/* the original: xor esi,esi; cmp edx,ecx;
					   je 0x4799B9 */
					xor		esi, esi
					cmp		edx, ecx
					jne		sum_continue
					push	0x4799B9
					ret
				sum_continue:
					push	0x479994
					ret
				sum_skip:
					popad
					push	0x479D23				// next player datum
					ret
				API_FUNC_NAKED_END_()
			}

			/*
			 * 0x4799A0: "mov eax,[user_data+end*4]; mov ebx,[eax+4]". A
			 * null entry pointer (queue mid-initialization) would fault at
			 * the second instruction; skip the rest of this player's sum.
			 */
			API_FUNC_NAKED static void PLATFORM_API ActionQueueEntryGuard()
			{
				API_FUNC_NAKED_START_()
					pushad
					mov		eax, dword ptr [edi+edx*4]
					test	eax, eax
					je		entry_null
					popad
					mov		eax, dword ptr [edi+edx*4]
					mov		ebx, dword ptr [eax+4]
					push	0x4799A6
					ret
				entry_null:
					popad
					push	0x4799B7				// xor ebx,ebx; jmp 0x4799B9
					ret
				API_FUNC_NAKED_END_()
			}

			/* the local (human) player of the listen server: the one with a
			   local player index (the bots are created with NONE, -1) */
			static bool IsLocalPlayer(const Yelo::Players::s_player_datum& player)
			{
				return player.local_player_index != -1;
			}

			/* the human player of the game, if it has one right now */
			static const Yelo::Players::s_player_datum* LocalPlayer(int32* out_index);

			/* §115: donors are only read once the local player has a unit
			   (never in the main menu / ui.map) */
			static bool DonorLocalUnitReady()
			{
				int32 index = -1;
				const Yelo::Players::s_player_datum* player = LocalPlayer(&index);
				return player && !player->slave_unit_index.IsNull();
			}

			static const Yelo::Players::s_player_datum* LocalPlayer(int32* out_index)
			{
				auto& players = Yelo::Players::Players();
				for(int32 index = 0; index < players.Header.max_datum; index++)
				{
					const auto& player = players.Datums()[index];
					if(player.GetHeader() != 0 && IsLocalPlayer(player))
					{
						if(out_index)
							*out_index = index;
						return &player;
					}
				}
				if(out_index)
					*out_index = -1;
				return nullptr;
			}

			/* 160a Paso 1: strict filter for units this module controls.
			   Validates index + unsigned short salt + address, rejects the
			   local player's unit, and accepts only MP bots (IsBotPlayer) or
			   registered campaign bot units (g_campaign_bot_units[]). Native
			   AI (actor_index != NONE) is never ours. */
			bool IsOurBotUnit(uint32 handle)
			{
				if(handle == 0)
					return false;
				Yelo::datum_index index;
				index = handle;
				auto& headers = Yelo::Objects::ObjectHeader();
				if(index.index < 0 || index.index >= headers.Header.max_datum)
					return false;
				const auto& header = headers.Datums()[index.index];
				if(!header.GetHeader() || !header.address)
					return false;
				if(static_cast<unsigned short>(header.GetHeader()) !=
				   static_cast<unsigned short>(index.salt))
					return false;
				auto* object = reinterpret_cast<Yelo::Objects::s_object_data*>(header.address);
				if(object->type != Yelo::Enums::_object_type_biped)
					return false;
				const Yelo::Players::s_player_datum* local = LocalPlayer(nullptr);
				if(local && local->slave_unit_index.handle == handle)
					return false;
				auto* unit = reinterpret_cast<Yelo::Objects::s_unit_datum*>(object);
				if(!unit->object.player_index.IsNull())
				{
					const int32 pindex = unit->object.player_index.index;
					auto& players = Yelo::Players::Players();
					if(pindex < 0 || pindex >= players.Header.max_datum)
						return false;
					const auto& player = players.Datums()[pindex];
					if(player.GetHeader() == 0)
						return false;
					if(IsLocalPlayer(player))
						return false;
					return IsBotPlayer(player);
				}
				if(!unit->unit.actor_index.IsNull())
					return false;
				for(int32 slot = 0; slot < k_maximum_bots; slot++)
				{
					if(!g_campaign_bot_units[slot].IsNull() &&
					   g_campaign_bot_units[slot].handle == handle)
						return true;
				}
				return false;
			}

			/* how many live bot slots the map already has */
			static int32 CountBotPlayers()
			{
				auto& players = Yelo::Players::Players();
				int32 count = 0;

				for(int32 index = 0; index < players.Header.max_datum; index++)
				{
					const auto& player = players.Datums()[index];
					if(player.GetHeader() != 0 && IsBotPlayer(player))
						count++;
				}

				return count;
			}

			static bool MachineSlotUsed(int32 machine_index)
			{
				auto& players = Yelo::Players::Players();
				for(int32 index = 0; index < players.Header.max_datum; index++)
				{
					const auto& player = players.Datums()[index];
					if(player.GetHeader() != 0 && player.network_player.machine_index == machine_index)
						return true;
				}
				return false;
			}

			/*
			 * Whether a machine slot belongs to a REAL remote connection
			 * (a human client). The bot slots share the host's loopback
			 * connection (is_local_connection true, and the host's own
			 * connection pointer); a remote client's connection is neither.
			 */
			static bool MachineIsRemote(int32 machine_index)
			{
				auto* server = Yelo::Networking::NetworkGameServer();
				if(!server)
					return false;
				auto* client = server->GetClient(machine_index);
				if(!client || !client->connection)
					return false;
				if(client->connection->is_local_connection)
					return false;
				if(client->connection == HostConnection())
					return false;
				return true;
			}

			/*
			 * The next free bot machine. Bots take the LOWEST free machine
			 * from FirstBotMachine() up, which keeps their machine index the
			 * same as the array position of their client_machines slot: the
			 * engine gives a joining machine the first free array position
			 * and writes that position as its machine index (0x4E41C0). With
			 * the bots in the low positions (1, 2, ...) a real client always
			 * lands after them (N+1, N+2, ...) and never shares a machine
			 * index with a bot.
			 *
			 * This is what broke the 8-bot test: taking machines from the
			 * BACK (15, 14, ...) put 8 bots on 15..8 while their slots were
			 * array positions 1..8; the next client then got array position
			 * 9, i.e. machine index 9 - already used by the bot on machine
			 * 9. The client's own player could not be added (duplicate
			 * machine/controller), the client was treated as that bot and
			 * dropped with "Network connection lost", and the bot on
			 * machine 9 was removed with the client's machine ("Rawley
			 * quit"). With 7 bots the collision was at 8 (free) and did not
			 * happen, which is why only 8+ bots failed.
			 */
			static int32 FindFreeBotMachine()
			{
				const int32 first = FirstBotMachine();
				/* campaign: no remote client can join, so machine 1 is a bot
				   like any other and all 15 are usable. A listen server keeps
				   machine (and roster slot) 1 free for the first human client. */
				const int32 start = IsCampaignMap() ? first : first + 1;
				for(int32 machine = start; machine < first + k_bots_maximum; machine++)
				{
					if(machine < static_cast<int32>(Yelo::Enums::k_maximum_network_machine_count) &&
						g_bot_machine_slots[machine])
						continue;	/* already one of ours */
					if(MachineSlotUsed(machine))
						continue;	/* a live player (human or bot) uses it */
					if(MachineIsRemote(machine))
						continue;	/* a real remote client's machine */
					return machine;
				}
				return -1;
			}

			/*
			 * The engine's network server looks a player's machine up in
			 * server->client_machines[] (16 slots of 0x60 bytes, the machine
			 * index at +0xC) and uses the slot it finds without checking that
			 * it found one: a player whose machine has no slot makes e.g. the
			 * score path (0x4E6CC0) read [0+0x5C] at 0x4E6D61 and crash. A
			 * real client gets its slot from network_game_server_add_client_
			 * machine (0x4E41C0) when it joins; a bot joins through no
			 * connection, so the module gives its machine a slot of its own.
			 *
			 * The slot must also carry a valid connection pointer: the stall
			 * loop (0x4E4640) reads [connection+0xA8C] at 0x4E466F and the
			 * incoming-message path (0x4E21F0) reads it at 0x4E2279, both
			 * without a null check (0xA8C is s_network_connection::flags,
			 * tested for _connection_closed_bit), so a null connection
			 * crashes there (seen at 0x004E466F right after the first bot
			 * was added). The bot slots therefore share the host machine's
			 * own connection (machine_index == 0; in a listen server that is
			 * the local loopback connection, always valid), so every loop
			 * treats a bot slot exactly like the host slot. The paths that
			 * must NOT act on a bot slot skip it on slot fields instead of
			 * the connection: the broadcast (0x4E4E30) requires the
			 * is_joined_to_game flag (bit 1), which the bot slots do not
			 * have, and the direct send (0x4E4DA0) skips local connections
			 * ([connection+0xA98] == 1) for unreliable messages.
			 */
			static volatile int32* const k_ptr_next_machine_key =
				reinterpret_cast<volatile int32*>(0x6B7378);

			/* the connection of the host's machine slot (machine_index == 0),
			   falling back to any live slot's connection: in a listen server
			   this is the local loopback connection, always a valid pointer */
			static Yelo::Networking::s_network_connection* HostConnection()
			{
				auto* server = Yelo::Networking::NetworkGameServer();
				if(!server)
					return nullptr;
				for(const auto& machine : server->client_machines)
					if(machine.machine_index == 0 && machine.connection)
						return machine.connection;
				for(const auto& machine : server->client_machines)
					if(machine.machine_index != -1 && machine.connection)
						return machine.connection;
				return nullptr;
			}

			static int32 NextMachineKey()
			{
				/* the same counter the engine's add path takes the machine keys
				   from (0x4E42E6): a key no real machine ever had, so the
				   message lookups by key find nothing and bail out cleanly */
				int32 key = *k_ptr_next_machine_key;
				if(key == -1)
					key++;
				*k_ptr_next_machine_key = key + 1;
				return key;
			}

			static bool EnsureBotMachine(int32 machine_index)
			{
				auto* server = Yelo::Networking::NetworkGameServer();
				if(!server || machine_index < 0 ||
					machine_index >= static_cast<int32>(Yelo::Enums::k_maximum_network_machine_count))
					return false;
				/* never touch a slot that belongs to a real remote client */
				if(MachineIsRemote(machine_index))
					return false;
				if(auto* existing = server->GetClient(machine_index))
				{
					/* the slot is already there; re-assert the connection in
					   case anything cleared it (0x4E466F/0x4E2279 read it
					   without a null check) */
					if(!existing->connection)
						existing->connection = HostConnection();

					/* a bot machine is not a real client: if the engine marked
					   it for removal (a remote client's disconnect cleanup, a
					   timeout or a failed write), keep it. This is what took a
					   bot out with "quit" when the remote client dropped. */
					if(existing->should_be_removed)
					{
						existing->should_be_removed = false;
						if(machine_index >= 0 && machine_index < 32 &&
							(g_bot_removal_reported & (1UL << machine_index)) == 0)
						{
							g_bot_removal_reported |= (1UL << machine_index);
							TraceFile(true,
								"bot machine %d: removal requested by the engine cleared (bots are not clients)",
								machine_index);
							Yelo::blam::console_response_printf(false,
								"OpenCE bots: bot machine %d kept (engine requested its removal)",
								machine_index);
						}
					}
					return true;
				}

				/* The engine's own invariant: a machine's index is the
				   position of its client_machines slot (the machine add path
				   0x4E41C0 takes the first free position and writes that
				   position as the machine index). Give the bot that very
				   slot, so any engine code that indexes the array by machine
				   index (instead of searching for it) sees the bot where it
				   expects. This is also why the bot machine indices are
				   allocated from the front (FindFreeBotMachine). */
				auto* own = &server->client_machines[machine_index];
				if(own->machine_index == -1)
				{
					memset(own, 0, sizeof(*own));
					own->connection = HostConnection();	/* the host's (local) connection, never null in a listen server */
					own->last_received_update_sequence_number = 0;
					own->stall_start_time = 0;
					own->machine_index = static_cast<int16>(machine_index);
					own->flags = 1;	/* the flag word the add path writes (0x4E42C3) */
					own->has_players = true;
					own->machine_key = NextMachineKey();

					Yelo::blam::console_response_printf(false,
						"OpenCE bots: machine slot created for bot machine %d (position %d, host connection%s)",
						machine_index, machine_index, own->connection ? "" : " MISSING");
					return true;
				}

				/* fallback: the first free position (the slot still carries
				   the bot's machine index) */
				for(auto& machine : server->client_machines)
				{
					if(machine.machine_index != -1)
						continue;	/* the slot is taken (a free slot reads -1) */

					memset(&machine, 0, sizeof(machine));
					machine.connection = HostConnection();	/* the host's (local) connection, never null in a listen server */
					machine.last_received_update_sequence_number = 0;
					machine.stall_start_time = 0;
					machine.machine_index = static_cast<int16>(machine_index);
					machine.flags = 1;	/* the flag word the add path writes (0x4E42C3) */
					machine.has_players = true;
					machine.machine_key = NextMachineKey();

					Yelo::blam::console_response_printf(false,
						"OpenCE bots: machine slot created for bot machine %d (free position, host connection%s)",
						machine_index, machine.connection ? "" : " MISSING");
					return true;
				}

				return false;
			}

			/*
			 * The bot roster entries in server->game.players are hidden while
			 * a remote machine is still joining (connected but not loaded),
			 * so the settings packet the server sends it omits the bots.
			 *
			 * Why this is mandatory: the client's add-player handler
			 * (0x4DF690 -> 0x4DD270) first calls network_game_add_player
			 * (0x4E1930), which REJECTS a machine/controller pair already in
			 * the client's roster. The client's roster is the settings copy,
			 * so a bot present there makes the add fail and the bot never
			 * reaches player_new (0x476340): no player datum, no Tab entry,
			 * frozen biped. With the bots out of the settings, the add really
			 * adds them and 0x4E1CC0 creates the datum at the bot's roster
			 * slot, which is also the index of its s_player_action relay.
			 */
			static Yelo::Networking::s_network_game_player
				g_hidden_bot_players[Yelo::Enums::k_network_game_maximum_player_count];
			static bool g_hidden_bot_valid[Yelo::Enums::k_network_game_maximum_player_count] = {};
			static bool g_bot_roster_hidden = false;

			static bool AnyRemoteMachineNotLoaded()
			{
				auto* server = Yelo::Networking::NetworkGameServer();
				if(!server)
					return false;
				for(int32 m = 0; m < static_cast<int32>(Yelo::Enums::k_maximum_network_machine_count); m++)
				{
					auto* slot = server->GetClient(m);
					if(slot && slot->connection && MachineIsRemote(m) && (slot->flags & 0x4) == 0)
						return true;
				}
				return false;
			}

			/* a remote machine whose bots have not been announced yet: it is
			   either still loading or inside the post-load delay. The roster
			   stays hidden from it until the announcement is done, so no
			   game-settings update can put the bots in its roster first. */
			static bool AnyRemoteMachinePendingSync()
			{
				auto* server = Yelo::Networking::NetworkGameServer();
				if(!server)
					return false;
				for(int32 m = 0; m < static_cast<int32>(Yelo::Enums::k_maximum_network_machine_count); m++)
				{
					auto* slot = server->GetClient(m);
					if(!slot || !slot->connection || !MachineIsRemote(m))
						continue;
					if((slot->flags & 0x4) == 0 || !g_bots_synced_machines[m])
						return true;
				}
				return false;
			}

			static void HideBotsFromRoster()
			{
				auto* server = Yelo::Networking::NetworkGameServer();
				if(!server || g_bot_roster_hidden)
					return;

				auto& game = server->game;

				/* the real humans in the roster: every valid entry that is
				   not one of this module's bots */
				int32 human_count = 0;
				for(int32 slot = 0; slot < static_cast<int32>(Yelo::Enums::k_network_game_maximum_player_count); slot++)
				{
					if(!g_bot_player_slots[slot] && game.players[slot].machine_index >= 0)
						human_count++;
				}

				bool hidden = false;
				for(int32 slot = 0; slot < static_cast<int32>(Yelo::Enums::k_network_game_maximum_player_count); slot++)
				{
					g_hidden_bot_valid[slot] = false;
					if(!g_bot_player_slots[slot])
						continue;

					auto& entry = game.players[slot];
					if(entry.machine_index == -1)
						continue;

					g_hidden_bot_players[slot] = entry;
					g_hidden_bot_valid[slot] = true;

					entry.machine_index = -1;
					entry.controller_index = -1;
					entry.team_index = -1;
					/* the slot stays RESERVED (player_list_index == slot):
					   network_game_add_player gives a joining human the first
					   slot whose player_list_index is NONE, so keeping it set
					   stops a human from taking a bot's roster/datum slot */
					entry.name[0] = 0;
					hidden = true;
				}

				if(hidden)
				{
					g_bot_roster_hidden = true;
					/* the roster count is the real humans (host + clients),
					   never a hard-coded 1 and never counting the hidden bots */
					game.player_count = static_cast<Yelo::int16>(human_count);
					TraceFile(false, "bot roster entries hidden from the joining machine (settings omit the bots): %d humans, player_count %d",
						human_count, static_cast<int>(game.player_count));
				}
			}

			static void RestoreBotsInRoster()
			{
				if(!g_bot_roster_hidden)
					return;

				auto* server = Yelo::Networking::NetworkGameServer();
				if(server)
				{
					auto& game = server->game;

					/* the humans that are in the roster now (the joining
					   client's player was added while the bots were hidden) */
					int32 human_count = 0;
					for(int32 slot = 0; slot < static_cast<int32>(Yelo::Enums::k_network_game_maximum_player_count); slot++)
					{
						if(!g_bot_player_slots[slot] && game.players[slot].machine_index >= 0)
							human_count++;
					}

					int32 restored = 0;
					for(int32 slot = 0; slot < static_cast<int32>(Yelo::Enums::k_network_game_maximum_player_count); slot++)
					{
						if(!g_hidden_bot_valid[slot])
							continue;
						game.players[slot] = g_hidden_bot_players[slot];
						/* the bot keeps its slot: slot == machine == datum index
						   (the index the client uses for its s_player_action) */
						game.players[slot].player_list_index = static_cast<Yelo::sbyte>(slot);

						/* the datum is the engine's truth (game_engine_player_added
						   may have re-balanced it): the restored entry carries
						   the same team so the client's Tab and the scoring
						   agree */
						auto& datum = Yelo::Players::Players().Datums()[slot];
						if(datum.GetHeader() != 0 && g_bot_player_slots[slot])
							game.players[slot].team_index = datum.team_index;
						restored++;
					}

					game.player_count = static_cast<Yelo::int16>(human_count + restored);
					TraceFile(false, "bot roster entries restored after the join: %d humans + %d bots, player_count %d",
						human_count, restored, static_cast<int>(game.player_count));
				}

				for(int32 slot = 0; slot < static_cast<int32>(Yelo::Enums::k_network_game_maximum_player_count); slot++)
					g_hidden_bot_valid[slot] = false;
				g_bot_roster_hidden = false;
			}

			static void UpdateBotRosterVisibility()
			{
				if(!MayTouchNetwork() || !Net::ServerIngame())
					return;	/* the map-change reset owns the roster then */

				/* Hide the bots only while a remote machine is still joining
				   or waiting for the add-player announcement, so the settings
				   packet it receives omits them and the message 23 adds are
				   not rejected as duplicates. As soon as every remote machine
				   is synced the bots go BACK into server->game.players: the
				   roster is what the server replicates its players with, so
				   without them the clients keep the bots' bipeds frozen (no
				   position/team updates). The sends to the bots' own machines
				   (2..9) are skipped by BotMachineSendGuard (0x4E4DA0) and by
				   the is_joined_to_game flag of every broadcast. */
				if(AnyRemoteMachinePendingSync())
					HideBotsFromRoster();
				else
				{
					RestoreBotsInRoster();

					/* one clean respawn after the announcements: a biped
					   created before the client had the bot's player_datum
					   is never linked to it there (unit 0xFFFFFFFF, frozen).
					   Deleting the unit on the server (a native object
					   deletion packet) leaves the player without a unit, so
					   the engine's own respawn creates a new one and sends
					   its native creation, which the client binds to the
					   player_datum it already has. */
					if(g_bots_respawn_tick >= 0 &&
						Yelo::blam::game_time_get() >= g_bots_respawn_tick)
					{
						g_bots_respawn_tick = -1;
						RespawnBotsAfterAnnounce();
					}
				}
			}

			/* delete each live bot's current biped (silently: the object
			   deletion packet, no kill credit) and leave the player without a
			   unit so the engine respawns it on its next player update */
			static void RespawnBotsAfterAnnounce()
			{
				auto& players = Yelo::Players::Players();
				int32 respawned = 0;
				for(int32 index = 0; index < players.Header.max_datum; index++)
				{
					auto& player = players.Datums()[index];
					if(player.GetHeader() == 0 || !IsBotPlayer(player))
						continue;

					const Yelo::datum_index unit = player.slave_unit_index;
					if(!unit.IsNull())
					{
						/* the real engine deletion (it encodes the object
						   deletion message for the clients in the same update;
						   OpenSauce's object_delete_to_network only encodes,
						   it does not delete). §159A: weapons go first so no
						   weapon keeps pointing at the destroyed biped. */
						SafeDeleteBotUnit(unit);
					}

					player.slave_unit_index = Yelo::datum_index::null;
					player.last_slave_unit_index = unit;
					respawned++;
				}

				TraceFile(true,
					"bot respawn after the announcement: %d bots without a unit (the engine spawns them and the clients link them to their player datum)",
					respawned);
				Yelo::blam::console_response_printf(false,
					"OpenCE bots: %d bots respawned so the clients bind their units", respawned);
			}

			/* ------------------------------------------------------------------ */
			/* campaign: the bots fight beside the human                         */
			/* ------------------------------------------------------------------ */

			/* The biped the direct spawn uses. The multiplayer biped is tried
			   first (it is what a listen server spawns), then the campaign
			   Master Chief, and finally whatever biped the human player is
			   already using: that last one always exists on a campaign map,
			   so the spawn can only abort (without creating anything) when
			   not even the human has a unit. */
			/* bipeds that rejected/shed their weapon on this map (shared by
			   ChooseCampaignBiped and the spawn fallback) */
			static Yelo::datum_index g_campaign_bad_bipeds[32] = {};
			static int32 g_campaign_bad_biped_count = 0;

			static Yelo::datum_index CampaignBipedDefinition(
				const Yelo::Objects::s_unit_datum* human_unit);

			/* the biped a campaign bot spawns as: any loaded, playable ally
			   biped (Spartans/ODST/Marines/Crewman, allied Elites in Yelo
			   maps), rotated by slot; Flood/Covenant/Cortana/monitors are
			   excluded. Falls back to cyborg_mp -> cyborg -> the human. */
			static Yelo::datum_index ChooseCampaignBiped(int32 slot,
				const Yelo::Objects::s_unit_datum* human_unit)
			{
				Yelo::datum_index list[32];
				int32 count = 0;

				/* T3: donor-injected bipeds (Spartans/Marines/ODSTs/Elites)
				   are candidates before the map's own tags */
				for(long i = 0; i < Donor::InjectedBipedCount() && count < 32; i++)
				{
					const long handle = Donor::InjectedBiped(i);
					if(handle < 0)
						continue;
					/* §157: the injected root must also honour the F8 class */
					{
						const Yelo::datum_index injected = Yelo::datum_index::Create(
							static_cast<short>(handle & 0xFFFF),
							static_cast<short>(handle >> 16));
						if(!LoadoutBipedAllowed(Yelo::blam::tag_get_name(injected)))
							continue;
					}
					list[count++] = Yelo::datum_index::Create(
					    static_cast<short>(handle & 0xFFFF),
					    static_cast<short>(handle >> 16));
					CampaignLog("[DONOR] ChooseCampaignBiped candidate handle 0x%08X", handle);
				}

				Yelo::TagGroups::s_tag_iterator iterator;
				Yelo::blam::tag_iterator_new(iterator,
					Yelo::TagGroups::s_biped_definition::k_group_tag);

				for(;;)
				{
					const Yelo::datum_index tag = Yelo::blam::tag_iterator_next(iterator);
					if(tag.IsNull() || count >= 32)
						break;

					const char* name = Yelo::blam::tag_get_name(tag);
					if(!name)
						continue;

					/* §158S: only tags really loaded in memory (an index without
					   base_address or of another group crashes object_new) */
					{
						auto* tag_index_check = Yelo::TagGroups::Index();
						auto* instances_check = tag_index_check ? Yelo::TagGroups::Instances() : nullptr;
						const int32 idx = tag.index;
						if(!tag_index_check || !instances_check || idx < 0 ||
						   idx >= static_cast<int32>(tag_index_check->count) ||
						   !instances_check[idx].base_address ||
						   instances_check[idx].group_tag !=
						       Yelo::TagGroups::s_biped_definition::k_group_tag ||
						   IsBadReadPtr(instances_check[idx].base_address, 16))
						{
							CampaignLog("[HUNT] ChooseCampaignBiped: skip tag %d '%s' (no data/group)",
								idx, name);
							continue;
						}
					}

					const bool grunt_exception = g_campaign_loadout_index == 4 &&
					                             strstr(name, "grunt") != nullptr;
					const bool excluded = !grunt_exception &&
						(strstr(name, "flood") || strstr(name, "grunt") ||
						 strstr(name, "jackal") || strstr(name, "hunter") ||
						 strstr(name, "sentinel") || strstr(name, "monitor") ||
						 strstr(name, "cortana") || strstr(name, "captain") ||
						 strstr(name, "pilot"));
					if(excluded)
						continue;

					/* §152 per spec: only cyborg/spartan/elite; hunters
					   (welded weapons), grunts, jackals and flood are
					   rejected short-circuit. §157: the F8 class narrows
					   the pool; Heavy Grunt is the one controlled exception. */
					if(!grunt_exception && !LoadoutBipedAllowed(name))
						continue;

					bool bad = false;
					for(int32 b = 0; b < g_campaign_bad_biped_count; b++)
						if(g_campaign_bad_bipeds[b] == tag)
							bad = true;
					if(bad)
						continue;

					list[count++] = tag;
				}

				if(count > 0)
					return list[(slot >= 0 ? slot : 0) % count];

				return CampaignBipedDefinition(human_unit);
			}

			/* 16 distinct armour colours through the placement's
			   change_colors: vanilla shows each Spartan in a different
			   colour, Yelo maps keep their own palettes */
			static void ApplyCampaignColor(Yelo::Objects::s_object_placement_data& placement,
				int32 slot)
			{
				static const float k_colors[16][3] = {
					{ 0.85f, 0.10f, 0.10f }, { 0.10f, 0.25f, 0.85f },
					{ 0.10f, 0.75f, 0.20f }, { 0.90f, 0.80f, 0.10f },
					{ 0.60f, 0.10f, 0.75f }, { 0.10f, 0.75f, 0.75f },
					{ 0.95f, 0.50f, 0.05f }, { 0.95f, 0.40f, 0.65f },
					{ 0.55f, 0.35f, 0.15f }, { 0.40f, 0.40f, 0.40f },
					{ 0.90f, 0.90f, 0.90f }, { 0.05f, 0.05f, 0.05f },
					{ 0.20f, 0.60f, 0.90f }, { 0.50f, 0.85f, 0.20f },
					{ 0.80f, 0.20f, 0.40f }, { 0.30f, 0.20f, 0.70f }
				};
				const int32 index = (slot >= 0 ? slot : 0) & 15;

				for(int32 color = 0; color < Yelo::Enums::k_number_of_object_change_colors; color++)
				{
					placement.change_colors[color].red = k_colors[index][0];
					placement.change_colors[color].green = k_colors[index][1];
					placement.change_colors[color].blue = k_colors[index][2];
				}
			}

			static Yelo::datum_index CampaignBipedDefinition(
				const Yelo::Objects::s_unit_datum* human_unit)
			{
				Yelo::datum_index definition = Yelo::blam::tag_loaded('bipd',
					"characters\\cyborg\\cyborg_mp");
				if(definition.IsNull())
					definition = Yelo::blam::tag_loaded('bipd', "characters\\cyborg\\cyborg");
				if(definition.IsNull() && human_unit)
					definition = human_unit->object.definition_index;
				return definition;
			}

			/* the weapon tag a campaign bot gets: a different portable,
			   fireable weapon per slot (random among the loaded 'weap' tags,
			   never flags/balls/turrets/stationary cannons). Falls back to
			   the human's weapon when the map carries nothing usable. */
			static Yelo::datum_index g_campaign_weapon_choices[k_maximum_bots] = {};

			static Yelo::datum_index HumanPrimaryWeaponDefinition(
				const Yelo::Objects::s_unit_datum* human_unit);

			/* Marines/ODSTs only carry human weapons: they drop Covenant
			   plasma/needler weapons and stand around unarmed */
			static bool IsHumanWeaponName(const char* name)
			{
				if(!name)
					return false;
				return strstr(name, "assault rifle") || strstr(name, "assault_rifle") ||
				       strstr(name, "shotgun") || strstr(name, "sniper") ||
				       strstr(name, "pistol") || strstr(name, "rocket");
			}

			/* §125: only real, fireable weapons (no cheat_all_weapons,
			   crash, grenades, flags, balls, turrets or Shade cannons) */
			static bool IsEquippableWeaponName(const char* name)
			{
				if(!name)
					return false;
				const bool excluded =
				    strstr(name, "cheat") || strstr(name, "crash") ||
				    strstr(name, "grenade") || strstr(name, "ball") ||
				    strstr(name, "flag") || strstr(name, "bomb") ||
				    strstr(name, "turret") || strstr(name, "shade") ||
				    strstr(name, "cannon");
				if(excluded)
					return false;
				return strstr(name, "rifle") || strstr(name, "pistol") ||
				       strstr(name, "carbine") || strstr(name, "needler") ||
				       strstr(name, "smg") || strstr(name, "shotgun") ||
				       strstr(name, "br") || strstr(name, "dmr");
			}

			static Yelo::datum_index ChooseCampaignWeapon(int32 slot,
				const Yelo::Objects::s_unit_datum* human_unit,
				bool human_only = false)
			{
				if(slot < 0 || slot >= k_maximum_bots)
					return HumanPrimaryWeaponDefinition(human_unit);

				Yelo::datum_index list[64];
				int32 count = 0;

				/* T3: donor-injected weapons join the rotation */
				for(long i = 0; i < Donor::InjectedWeaponCount() && count < 64; i++)
				{
					const long handle = Donor::InjectedWeapon(i);
					if(handle < 0)
						continue;
					Yelo::datum_index tag = Yelo::datum_index::Create(
					    static_cast<short>(handle & 0xFFFF),
					    static_cast<short>(handle >> 16));
					const char* injected_name = Yelo::blam::tag_get_name(tag);
					const bool injected_allowed = g_campaign_loadout_index >= 1
						? LoadoutWeaponAllowed(injected_name)
						: IsEquippableWeaponName(injected_name);
					if(!injected_allowed)
						continue;
					if(human_only && !IsHumanWeaponName(injected_name))
						continue;
					list[count++] = tag;
					CampaignLog("[DONOR] ChooseCampaignWeapon candidate handle 0x%08X '%s'",
						handle, injected_name ? injected_name : "?");
				}

				Yelo::TagGroups::s_tag_iterator iterator;
				Yelo::blam::tag_iterator_new(iterator,
					Yelo::TagGroups::s_weapon_definition::k_group_tag);

				for(;;)
				{
					const Yelo::datum_index tag = Yelo::blam::tag_iterator_next(iterator);
					if(tag.IsNull() || count >= 64)
						break;

					auto* definition = Yelo::blam::tag_get<Yelo::TagGroups::s_weapon_definition>(tag);
					if(!definition)
						continue;
					if(definition->weapon.triggers.Count <= 0 ||
						definition->weapon.magazines.Count <= 0)
						continue;

					const char* name = Yelo::blam::tag_get_name(tag);
					if(!name)
						continue;

					/* explicit whitelist of Spartan-portable weapons */
					const bool allowed =
						strstr(name, "assault rifle") || strstr(name, "assault_rifle") ||
						strstr(name, "pistol") ||
						strstr(name, "shotgun") ||
						strstr(name, "sniper") ||
						strstr(name, "rocket") ||
						strstr(name, "plasma rifle") || strstr(name, "plasma_rifle") ||
						strstr(name, "plasma pistol") || strstr(name, "plasma_pistol") ||
						strstr(name, "needler") ||
						strstr(name, "flamethrower");
					/* §157: an explicit F8 loadout replaces the generic
					   whitelist (it can ask for rocket/fuel rod/sword) */
					if(g_campaign_loadout_index >= 1 ? !LoadoutWeaponAllowed(name) : !allowed)
						continue;
					if(human_only && !IsHumanWeaponName(name))
						continue;

					list[count++] = tag;
				}

				if(count <= 0)
					return HumanPrimaryWeaponDefinition(human_unit);

				unsigned long seed = static_cast<unsigned long>(
					Yelo::blam::game_time_get() * 2654435761UL) +
					static_cast<unsigned long>(slot * 97);

				for(int32 attempt = 0; attempt < count; attempt++)
				{
					const Yelo::datum_index candidate = list[(seed + attempt * 7) % count];
					bool used = false;

					for(int32 other = 0; other < k_maximum_bots; other++)
						if(other != slot && g_campaign_weapon_choices[other] == candidate)
							used = true;

					if(!used || attempt == count - 1)
					{
						g_campaign_weapon_choices[slot] = candidate;
						return candidate;
					}
				}

				return list[slot % count];
			}

			/* first loaded weapon whose tag name contains [a] (or [b]) */
			static Yelo::datum_index FindLoadedWeaponByName(const char* a, const char* b)
			{
				Yelo::TagGroups::s_tag_iterator iterator;
				Yelo::blam::tag_iterator_new(iterator,
					Yelo::TagGroups::s_weapon_definition::k_group_tag);

				for(;;)
				{
					const Yelo::datum_index weapon = Yelo::blam::tag_iterator_next(iterator);
					if(weapon.IsNull())
						break;
					const char* name = Yelo::blam::tag_get_name(weapon);
					if(!name)
						continue;
					if((a && strstr(name, a)) || (b && strstr(name, b)))
						return weapon;
				}
				return Yelo::datum_index::null;
			}

			/* A weapon tag loaded by this map, for a bot whose human has no
			   weapon of its own to clone (the opening cinematic, a fresh
			   spawn). Any loaded weapon is enough: the bot can fight. */
			static Yelo::datum_index FirstLoadedWeaponDefinition()
			{
				Yelo::TagGroups::s_tag_iterator iterator;
				Yelo::blam::tag_iterator_new(iterator, Yelo::TagGroups::s_weapon_definition::k_group_tag);

				for(;;)
				{
					const Yelo::datum_index weapon = Yelo::blam::tag_iterator_next(iterator);
					if(weapon.IsNull())
						return Yelo::datum_index::null;
					return weapon;
				}
			}

			/* the definition of the weapon the human is holding */
			static Yelo::datum_index HumanPrimaryWeaponDefinition(
				const Yelo::Objects::s_unit_datum* human_unit)
			{
				if(!human_unit)
					return Yelo::datum_index::null;

				for(int32 index = 0; index < Yelo::Enums::k_maximum_weapons_per_unit; index++)
				{
					const Yelo::datum_index weapon_index = human_unit->unit.weapon_object_indices[index];
					if(weapon_index.IsNull())
						continue;

					auto* weapon = Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_weapon_datum>(
						weapon_index);
					if(weapon)
						return weapon->object.definition_index;
				}

				return Yelo::datum_index::null;
			}

			/* create a weapon object and put it in the unit's inventory,
				the same state unit_add_weapon_to_inventory leaves it in:
				hidden, disconnected from the map, flagged as in the unit's
				inventory, parented to the unit and in the unit's first free
				weapon slot. object_new already initialized its magazines
				from the tag. */
			static bool GiveWeaponToUnit(Yelo::datum_index unit_index,
				Yelo::datum_index weapon_definition, Yelo::datum_index player_index,
				Yelo::Enums::game_team team, bool allow_fallback = true)
			{
				if(weapon_definition.IsNull())
					return false;

				/* §158W: a real Halo datum handle carries a salt in the high
				   word (0xE54B03D7 is valid), so it must NOT be taken for a data
				   pointer. It is a handle when its .index falls inside the tag
				   table; only otherwise is it translated through base_address. */
				{
					auto* tag_index_norm = Yelo::TagGroups::Index();
					auto* instances_norm = tag_index_norm ? Yelo::TagGroups::Instances() : nullptr;
					const bool handle_ok = tag_index_norm && instances_norm &&
					    weapon_definition.index >= 0 &&
					    weapon_definition.index < static_cast<int32>(tag_index_norm->count);
					if(!handle_ok && tag_index_norm && instances_norm)
					{
						Yelo::datum_index translated = Yelo::datum_index::null;
						for(unsigned long i = 0; i < tag_index_norm->count; i++)
						{
							if(reinterpret_cast<uintptr_t>(instances_norm[i].base_address) ==
							   static_cast<uintptr_t>(weapon_definition.handle))
							{
								translated = Yelo::datum_index::Create(
									static_cast<int16>(i), instances_norm[i].handle.salt);
								break;
							}
						}
						CampaignLog("[HUNT] GiveWeaponToUnit: tag 0x%08X was a data pointer -> 0x%08X",
							static_cast<unsigned>(weapon_definition.handle),
							static_cast<unsigned>(translated.handle));
						weapon_definition = translated;
					}
				}
				/* §158U: object_new(weapon) reads the weapon tag's blocks; a stub or
				   non-weapon tag crashes it at 0x4FC554 (mov ecx,[esi+20h]). Only a
				   loaded 'weap' tag with readable data may reach the engine. */
				{
					auto* tag_index_check = Yelo::TagGroups::Index();
					auto* instances_check = tag_index_check ? Yelo::TagGroups::Instances() : nullptr;
					const int32 tag_value = weapon_definition.index;
					bool ok = tag_index_check && instances_check && tag_value >= 0 &&
					    tag_value < static_cast<int32>(tag_index_check->count);
					if(ok)
					{
						const auto& instance = instances_check[tag_value];
						ok = instance.base_address != nullptr &&
						    instance.group_tag == Yelo::TagGroups::s_weapon_definition::k_group_tag &&
						    !IsBadReadPtr(instance.base_address, 0x508);
					}
					if(!ok)
					{
						CampaignLog("[HUNT] GiveWeaponToUnit: weapon tag 0x%08X unusable - not calling object_new",
							static_cast<unsigned>(weapon_definition.handle));
						/* §158X: fall back to a real 'weap' tag of this map instead
						   of leaving the bot unarmed */
						if(allow_fallback)
						{
							Yelo::datum_index fallback = FindLoadedWeaponByName("plasma rifle", "assault rifle");
							if(fallback.IsNull())
								fallback = FindLoadedWeaponByName("assault rifle", "pistol");
							if(!fallback.IsNull())
							{
								CampaignLog("[HUNT] GiveWeaponToUnit: fallback weapon 0x%08X",
									static_cast<unsigned>(fallback.handle));
								return GiveWeaponToUnit(unit_index, fallback, player_index, team, false);
							}
						}
						return false;
					}
				}

				auto* unit = Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(
					unit_index);
				if(!unit)
					return false;

				int32 slot = -1;
				for(int32 index = 0; index < Yelo::Enums::k_maximum_weapons_per_unit; index++)
				{
					if(unit->unit.weapon_object_indices[index].IsNull())
					{
						slot = index;
						break;
					}
				}
				if(slot < 0)
					return false;

				Yelo::Objects::s_object_placement_data placement;
				memset(&placement, 0, sizeof(placement));
				Yelo::blam::object_placement_data_new(placement, weapon_definition, unit_index);
				placement.player_index = player_index;
				placement.owner_team = team;
				placement.position = unit->object.position;
				placement.forward = unit->object.forward;
				placement.up = unit->object.up;

				const Yelo::datum_index weapon_index = Yelo::blam::object_new(placement);
				if(weapon_index.IsNull())
					return false;

				auto* weapon = Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_weapon_datum>(
					weapon_index);
				if(!weapon)
				{
					Yelo::blam::object_delete(weapon_index);
					return false;
				}

				weapon->object.parent_object_index = unit_index;
				weapon->object.player_index = player_index;
				weapon->object.owner_team = team;
				weapon->object.flags |= 1UL << Yelo::Flags::_object_hidden_bit;
				weapon->object.flags &= ~(1UL << Yelo::Flags::_object_connected_to_map_bit);
				weapon->item.flags |= 1UL << Yelo::Flags::_item_in_unit_inventory_bit;

				unit->unit.weapon_object_indices[slot] = weapon_index;
				unit->unit.weapon_ready_times[slot] = 0;

				if(unit->unit.current_weapon_index < 0 ||
					unit->unit.current_weapon_index >= Yelo::Enums::k_maximum_weapons_per_unit ||
					unit->unit.weapon_object_indices[unit->unit.current_weapon_index].IsNull())
				{
					unit->unit.current_weapon_index = static_cast<int16>(slot);
					unit->unit.next_weapon_index = static_cast<int16>(slot);
				}

				Yelo::blam::unit_ready_desired_weapon(unit_index, true);
				return true;
			}

			/* 160a Paso 1: assign a weapon by tag path to one of OUR bots
			   (never the local player, never native AI). Uses the same safe
			   inventory path as the campaign loadout. */
			bool AssignWeaponToUnitByPath(uint32 unit_handle, const char* tag_path)
			{
				if(!tag_path || !tag_path[0])
					return false;
				if(!Map::IsMapLoaded() || !WorldReady())
					return false;
				/* 160a Paso 2: these setters target native AI only: never the
				   local player and never our own bots (IsOurBotUnit true). */
				bool valid_native = false;
				uint32 biped_definition = 0;
				if(unit_handle != 0 && !IsOurBotUnit(unit_handle))
				{
					Yelo::datum_index probe;
					probe = unit_handle;
					auto& headers = Yelo::Objects::ObjectHeader();
					if(probe.index >= 0 && probe.index < headers.Header.max_datum)
					{
						const auto& header = headers.Datums()[probe.index];
						if(header.GetHeader() && header.address &&
						   static_cast<unsigned short>(header.GetHeader()) ==
						   static_cast<unsigned short>(probe.salt))
						{
							auto* unit = reinterpret_cast<Yelo::Objects::s_unit_datum*>(header.address);
							const auto* local_player = LocalPlayer(nullptr);
							bool is_local = local_player &&
								local_player->slave_unit_index.handle == unit_handle;
							if(!is_local && !unit->object.player_index.IsNull())
							{
								const int32 pindex = unit->object.player_index.index;
								auto& players = Yelo::Players::Players();
								if(pindex >= 0 && pindex < players.Header.max_datum &&
								   players.Datums()[pindex].GetHeader() != 0 &&
								   players.Datums()[pindex].local_player_index >= 0)
									is_local = true;
							}
							if(!is_local && unit->object.type == Yelo::Enums::_object_type_biped &&
							   !unit->unit.actor_index.IsNull())
							{
								valid_native = true;
								biped_definition = unit->object.definition_index.handle;
							}
						}
					}
				}
				if(!valid_native)
				{
					HuntLog("[HUNT] assign_weapon: refused 0x%08X (local/our bot/not native AI)",
						unit_handle);
					return false;
				}
				Yelo::datum_index weapon_definition =
					Yelo::blam::tag_loaded(Yelo::TagGroups::s_weapon_definition::k_group_tag, tag_path);
				if(weapon_definition.IsNull())
				{
					const char* slash = strrchr(tag_path, '\\');
					const char* leaf = slash ? slash + 1 : tag_path;
					Yelo::TagGroups::s_tag_iterator iterator;
					Yelo::blam::tag_iterator_new(iterator,
						Yelo::TagGroups::s_weapon_definition::k_group_tag);
					for(;;)
					{
						const Yelo::datum_index tag = Yelo::blam::tag_iterator_next(iterator);
						if(tag.IsNull())
							break;
						const char* name = Yelo::blam::tag_get_name(tag);
						if(!name)
							continue;
						if(_stricmp(name, tag_path) == 0 || _stricmp(name, leaf) == 0)
						{
							weapon_definition = tag;
							break;
						}
					}
				}
				if(weapon_definition.IsNull())
				{
					HuntLog("[HUNT] assign_weapon: weapon tag '%s' not found", tag_path);
					return false;
				}
				/* 160b: passive tag advisor. Never put a weapon in a biped's
				   inventory when its animation graph has no label for it. */
				if(!biped_definition ||
				   !Yelo::OpenCE::Bots::LuaBridge::CanBipedUseWeaponDefinitions(
				       biped_definition, weapon_definition.handle))
				{
					HuntLog("[HUNT] assign_weapon: refused '%s' (no compatible antr label)",
						tag_path);
					return false;
				}
				Yelo::datum_index unit_index;
				unit_index = unit_handle;
				auto* unit = Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(
					unit_index);
				if(!unit)
					return false;
				const bool ok = GiveWeaponToUnit(unit_index, weapon_definition,
					unit->object.player_index, unit->object.owner_team);
				HuntLog("[HUNT] assign_weapon: unit 0x%08X <- '%s' (0x%08X) %s",
					unit_handle, tag_path, static_cast<unsigned>(weapon_definition.handle),
					ok ? "ok" : "failed");
				CampaignLog("[CAMPAIGN] assign_weapon: unit 0x%08X <- '%s' %s",
					unit_handle, tag_path, ok ? "ok" : "failed");
				return ok;
			}

			/* Campaign: the bots are pure biped units (no player datum at
			   all, player 0 stays 100% the human's). The biped is deleted
			   alone: the engine owns its children (weapons) and its own
			   deletion destroys them with it. Deleting them first left the
			   biped's inventory with dangling handles and the engine crashed
			   in its object code (0x4C5D75), so the only check here is that
			   the biped is still alive before asking the engine to delete
			   it. */
			/* §159A/§159C: delete a bot unit without leaving its inventory
			   weapons pointing at the destroyed biped (the engine walks
			   parent_object_index / first_object_index in 0x4FA442, 0x4F49AE
			   and 0x4FAB52 and crashed on those orphans). The unlink MUST be
			   the engine's own: writing parent_object_index by hand left the
			   weapon still inside the unit's child chain, so the deleted
			   object later showed up in the engine's scans. object_detach()
			   removes it from that chain natively, then object_delete() is
			   safe. Weapons go first, the unit last. */
			/* 159O: world position of a unit (passenger positions are seat-local). */
			static bool UnitWorldPosition(const Yelo::Objects::s_unit_datum* unit,
				Yelo::real_point3d* out)
			{
				if(!unit || !out)
					return false;
				auto& headers = Yelo::Objects::ObjectHeader();
				const Yelo::Objects::s_object_data* root = &unit->object;
				for(int32 depth = 0; depth < 4; depth++)
				{
					const Yelo::datum_index parent = root->parent_object_index;
					if(parent.IsNull())
						break;
					const int32 index = parent.index;
					if(index < 0 || index >= headers.Header.max_datum)
						break;
					const auto& header = headers.Datums()[index];
					if(header.GetHeader() == 0 || header.address == nullptr)
						break;
					if(static_cast<unsigned short>(header.GetHeader()) !=
					   static_cast<unsigned short>(parent.salt))
						break;
					root = reinterpret_cast<const Yelo::Objects::s_object_data*>(header.address);
				}
				*out = root->position;
				return true;
			}

			static void SafeDeleteBotUnit(Yelo::datum_index unit_index)
			{
				if(unit_index.IsNull())
					return;

				/* §159H: every handle is validated (index + salt + address)
				   before object_detach/object_delete: touching a datum the
				   engine already owns (or half restored from a savegame)
				   corrupts the child chain (0x4F9F7A) */
				auto& headers = Yelo::Objects::ObjectHeader();
				auto valid_object = [&headers](Yelo::datum_index handle) -> bool
				{
					if(handle.IsNull())
						return false;
					const int32 index = handle.index;
					if(index < 0 || index >= headers.Header.max_datum)
						return false;
					const auto& header = headers.Datums()[index];
					if(header.GetHeader() == 0 || header.address == nullptr)
						return false;
					if(static_cast<unsigned short>(header.GetHeader()) !=
					   static_cast<unsigned short>(handle.salt))
						return false;
					return true;
				};

				auto* unit = Yelo::blam::object_try_and_get_and_verify_type<
				    Yelo::Objects::s_unit_datum>(unit_index);
				if(unit)
				{
					/* 159O: a mounted bot leaves the vehicle's child chain
					   natively before being deleted (0x4C5527 walks it) */
					if(!unit->object.parent_object_index.IsNull() &&
					   valid_object(unit->object.parent_object_index))
						Yelo::blam::object_detach(unit_index);

					/* the unit's own parent chain must be sane before we walk
					   its inventory */
					const Yelo::datum_index parent = unit->object.parent_object_index;
					if(!parent.IsNull() && !valid_object(parent))
						unit->object.parent_object_index = Yelo::datum_index::null;

					for(int32 w = 0; w < Yelo::Enums::k_maximum_weapons_per_unit; w++)
					{
						const Yelo::datum_index weapon = unit->unit.weapon_object_indices[w];
						unit->unit.weapon_object_indices[w] = Yelo::datum_index::null;
						if(weapon.IsNull() || !valid_object(weapon))
							continue;
						auto* weapon_object = Yelo::blam::object_try_and_get_and_verify_type<
						    Yelo::Objects::s_weapon_datum>(weapon);
						if(!weapon_object)
							continue;
						/* native detach: the engine clears parent_object_index
						   and removes the child from the unit's chain */
						Yelo::blam::object_detach(weapon);
						Yelo::blam::object_delete(weapon);
					}
					unit->unit.current_weapon_index = -1;

					/* 159W: no child object survives the unit either (the
					   engine walks first_object_index in 0x4F9F7A) */
					for(int32 guard = 0; guard < 8; guard++)
					{
						const Yelo::datum_index child = unit->object.first_object_index;
						if(child.IsNull() || !valid_object(child))
							break;
						Yelo::blam::object_detach(child);
					}
					unit->object.first_object_index = Yelo::datum_index::null;
				}

				Yelo::blam::object_delete(unit_index);
			}

			/* 159Y: retire a surplus campaign bot with the ENGINE only. No
			   object_detach/object_delete at all: unit_kill lets the engine
			   drop the weapon to the ground and unlink every child natively,
			   which is the only path that never faults 0x4F9F7A. */
			/* 159Z: deferred cleanup. unit_kill leaves the corpse and drops the
			   weapon; two ticks later the engine has already unlinked the
			   children natively, so object_destroy on those exact handles is
			   safe (0x4F9F7A only fired when deleting in the same tick). */
			struct s_pending_destroy
			{
				Yelo::datum_index handle;
				long due_tick;
			};
			static s_pending_destroy g_pending_destroy[64];
			static int32 g_pending_destroy_count = 0;

			static void QueuePendingDestroy(Yelo::datum_index handle)
			{
				if(handle.IsNull() || g_pending_destroy_count >= 64)
					return;
				g_pending_destroy[g_pending_destroy_count].handle = handle;
				g_pending_destroy[g_pending_destroy_count].due_tick =
					Yelo::blam::game_time_get() + 2;
				g_pending_destroy_count++;
			}

			static void ProcessPendingDestroy()
			{
				if(g_pending_destroy_count == 0)
					return;
				const long now = Yelo::blam::game_time_get();
				auto& headers = Yelo::Objects::ObjectHeader();
				int32 destroyed = 0;
				for(int32 i = 0; i < g_pending_destroy_count; )
				{
					if(now < g_pending_destroy[i].due_tick)
					{
						i++;
						continue;
					}
					const Yelo::datum_index handle = g_pending_destroy[i].handle;
					bool valid = true;
					if(handle.IsNull())
						valid = false;
					else
					{
						const int32 index = handle.index;
						if(index < 0 || index >= headers.Header.max_datum)
							valid = false;
						else
						{
							const auto& header = headers.Datums()[index];
							if(header.GetHeader() == 0 || header.address == nullptr ||
							   static_cast<unsigned short>(header.GetHeader()) !=
							       static_cast<unsigned short>(handle.salt))
								valid = false;
						}
					}
					if(valid)
					{
						Yelo::blam::object_destroy(handle);
						destroyed++;
					}
					g_pending_destroy[i] = g_pending_destroy[--g_pending_destroy_count];
				}
				if(destroyed > 0)
					HuntLog("[HUNT] pending destroy: %d object(s) freed", destroyed);
			}

			static void RetireCampaignBotUnit(Yelo::datum_index unit_index)
			{
				if(unit_index.IsNull())
					return;
				auto* unit = Yelo::blam::object_try_and_get_and_verify_type<
				    Yelo::Objects::s_unit_datum>(unit_index);
				if(unit)
				{
					for(int32 w = 0; w < Yelo::Enums::k_maximum_weapons_per_unit; w++)
						QueuePendingDestroy(unit->unit.weapon_object_indices[w]);
				}
				Yelo::blam::unit_kill(unit_index);
				QueuePendingDestroy(unit_index);
			}

			static void DeleteCampaignBotUnit(Yelo::datum_index unit_index)
			{
				SafeDeleteBotUnit(unit_index);
			}

			/* §159A: bots loaded from an old savegame (player_index NONE and
			   actor_index NONE) with no brain. Swept once per map when no bots
			   are wanted, after the 45 tick grace; never the map's AI
			   (actor_index != NONE) nor the human's unit. */
			static void SweepZombieBotBipeds()
			{
				/* §159G: never touch the object table while the engine is
				   restoring the savegame (child lists half built) */
				if(!WorldReady())
					return;
				/* 160A: the sweep is independent of the bot count: after a
				   checkpoint/revert the .bin also restores old bot bipeds
				   while bots are wanted. Only bipeds with player_index NONE
				   and actor_index NONE that are NOT registered in
				   g_campaign_bot_units are swept (native AI keeps its actor). */
				if(g_zombie_sweep_done || g_map_loaded_tick < 0 || !IsCampaignMap())
					return;
				{
					const long now_sweep = Yelo::blam::game_time_get();
					const long ready_sweep = (g_zombie_sweep_at_tick >= 0)
						? g_zombie_sweep_at_tick : (g_map_loaded_tick + 45);
					if(now_sweep < ready_sweep)
						return;
				}
				g_zombie_sweep_done = true;

				int32 hi = -1;
				const Yelo::Players::s_player_datum* hp = LocalPlayer(&hi);
				const Yelo::datum_index human_unit_z = hp ? hp->slave_unit_index
				    : Yelo::datum_index::null;
				if(human_unit_z.IsNull())
					return;

				int32 removed = 0;
				auto& headers_z = Yelo::Objects::ObjectHeader();
				for(int32 i = 0; i < headers_z.Header.max_datum; i++)
				{
					auto& header = headers_z.Datums()[i];
					if(!header.GetHeader() || !header.address)
						continue;
					if(header.object_type != Yelo::Enums::_object_type_biped)
						continue;
					auto* unit_z = reinterpret_cast<Yelo::Objects::s_unit_datum*>(header.address);
					if(!unit_z || !unit_z->object.player_index.IsNull() ||
					   !unit_z->unit.actor_index.IsNull())
						continue;
					const Yelo::datum_index handle_z = Yelo::datum_index::Create(
						static_cast<Yelo::datum_index::index_t>(i), header.GetHeader());
					if(handle_z == human_unit_z)
						continue;
					bool ours = false;
					for(int32 s2 = 0; s2 < k_maximum_bots; s2++)
						if(g_campaign_bot_units[s2] == handle_z)
							ours = true;
					if(ours)
						continue;
					/* flag the position for the log before killing: the engine
					   destroys the biped and its weapons natively */
					const float kill_x = unit_z->object.position.x;
					const float kill_y = unit_z->object.position.y;
					const float kill_z = unit_z->object.position.z;
					CampaignLog("[CAMPAIGN] sweeping zombie bot biped 0x%08X at (%.1f %.1f %.1f) via unit_kill",
						handle_z.handle, kill_x, kill_y, kill_z);
					Yelo::blam::unit_kill(handle_z);
					QueuePendingDestroy(handle_z);
					removed++;
				}
				if(removed > 0)
					CampaignLog("[CAMPAIGN] swept %d zombie bot biped(s) from the savegame", removed);
			}

			static int32 CountCampaignBotUnits()
			{
				int32 count = 0;
				for(int32 slot = 0; slot < k_maximum_bots; slot++)
				{
					if(g_campaign_bot_units[slot].IsNull())
						continue;
					if(Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(
						g_campaign_bot_units[slot]))
						count++;
				}
				return count;
			}

			/* a campaign bot owns a player_datum of its own (slot 1..15,
			   local_player_index NONE) but that datum is removed only after
			   its biped, and the biped is deleted atomically by the engine */
			static void DeleteCampaignBotPlayer(int32 index,
				Yelo::Players::s_player_datum& player)
			{
				auto& players = Yelo::Players::Players();
				const Yelo::datum_index unit_index = player.slave_unit_index;

				if(!unit_index.IsNull())
				{
					DeleteCampaignBotUnit(unit_index);
					player.slave_unit_index = Yelo::datum_index::null;
				}

				const int32 machine = player.network_player.machine_index;
				const int32 slot = machine - FirstBotMachine();

				if(slot >= 0 && slot < k_maximum_bots)
				{
					g_campaign_bot_units[slot] = Yelo::datum_index::null;
					g_campaign_spawn_tick[slot] = -1;
				}

				if(machine >= 0 &&
					machine < static_cast<int32>(Yelo::Enums::k_maximum_network_machine_count))
					g_bot_machine_slots[machine] = false;

				const int32 list_index = player.network_player.player_list_index;
				if(list_index >= 0 &&
					list_index < static_cast<int32>(Yelo::Enums::k_network_game_maximum_player_count))
					g_bot_player_slots[list_index] = false;
				if(index >= 0 &&
					index < static_cast<int32>(Yelo::Enums::k_network_game_maximum_player_count))
					g_bot_player_slots[index] = false;

				const Yelo::datum_index handle = Yelo::datum_index::Create(
					static_cast<Yelo::datum_index::index_t>(index), player.GetHeader());
				Yelo::blam::datum_delete(&players.Header, handle);
			}

			/* Campaign maps run no multiplayer player_spawn: a bot gets its
			   own player_datum in slot 1..15 and a biped created with
			   object_new, linked to it (controlling_player_index and
			   object.player_index), placed BEHIND the human in a fan
			   (2.0..3.2 u, 1.2 u apart, z +0.35) and armed with a clone of
			   the human's primary weapon. */
			static bool TooCloseToAlliedBots(float x, float y, float z, int32 self_slot)
				{
					for(int32 other = 0; other < k_maximum_bots; other++)
					{
						if(other == self_slot || g_campaign_bot_units[other].IsNull())
							continue;
						auto* ally = Yelo::blam::object_get_and_verify_type<
						    Yelo::Objects::s_unit_datum>(g_campaign_bot_units[other]);
						if(!ally)
							continue;
						const float dx = ally->object.position.x - x;
						const float dy = ally->object.position.y - y;
						const float dz = ally->object.position.z - z;
						if(dx*dx + dy*dy + dz*dz < 3.0f * 3.0f)
							return true;
					}
					return false;
				}

				static bool SpawnCampaignBotUnit(int32 slot, int32 player_absolute_index,
				Yelo::Players::s_player_datum& player, Yelo::datum_index human_unit_index,
				const Yelo::Objects::s_unit_datum* human_unit, int32 team_index,
				bool allow_fallback = true,
				Yelo::datum_index forced_biped = Yelo::datum_index::null,
				Yelo::datum_index forced_weapon = Yelo::datum_index::null)
			{
				const Yelo::datum_index biped_definition = forced_biped.IsNull()
					? ChooseCampaignBiped(slot, human_unit) : forced_biped;
				if(biped_definition.IsNull())
				{
					static bool reported = false;
					if(!reported)
					{
						reported = true;
						Yelo::blam::console_response_printf(false,
							"OpenCE bots: campaign spawn aborted (no biped tag and no human unit)");
						TraceFile(true, "[CAMPAIGN] spawn aborted, no biped definition available");
					}
					return false;
				}

				const Yelo::datum_index player_index = (player_absolute_index >= 0)
					? Yelo::datum_index::Create(
						static_cast<Yelo::datum_index::index_t>(player_absolute_index), player.GetHeader())
					: Yelo::datum_index::null;

				/* §158S: the crash at 0x4F8E29 happens INSIDE object_new (it reads
				   the tag definition). Validate the biped tag here, before
				   object_placement_data_new/object_new, without going through any
				   unchecked index. */
				{
					auto* tag_index_check = Yelo::TagGroups::Index();
					auto* instances_check = tag_index_check ? Yelo::TagGroups::Instances() : nullptr;
					const int32 biped_tag_index = biped_definition.index;
					bool tag_ok = tag_index_check && instances_check && biped_tag_index >= 0 &&
					    biped_tag_index < static_cast<int32>(tag_index_check->count);
					if(tag_ok)
					{
						const auto& instance = instances_check[biped_tag_index];
						tag_ok = instance.base_address != nullptr &&
						    instance.group_tag == Yelo::TagGroups::s_biped_definition::k_group_tag;
						/* §158T: a non-null base_address can still be unreadable
						   (unmapped/unloaded tag in c20); object_new reads it */
						if(tag_ok && IsBadReadPtr(instance.base_address, 16))
						{
							CampaignLog("[HUNT] campaign spawn: biped tag %d '%s' base_address 0x%08X is unreadable",
								biped_tag_index, Yelo::blam::tag_get_name(biped_definition),
								static_cast<unsigned>(reinterpret_cast<uintptr_t>(instance.base_address)));
							tag_ok = false;
						}
					}
					if(!tag_ok)
					{
						CampaignLog("[HUNT] campaign spawn: biped tag 0x%08X unusable (idx %d, count %d) - not calling object_new",
							static_cast<unsigned>(biped_definition.handle), biped_tag_index,
							tag_index_check ? static_cast<int32>(tag_index_check->count) : -1);
						TraceFile(true, "[CAMPAIGN] spawn bot %d aborted before object_new: biped tag %d unusable",
							slot, biped_tag_index);
						if(slot >= 0 && slot < k_maximum_bots)
							g_campaign_spawn_tick[slot] = Yelo::blam::game_time_get() + 30;
						return false;
					}
				}

				Yelo::Objects::s_object_placement_data placement;
				memset(&placement, 0, sizeof(placement));
				Yelo::blam::object_placement_data_new(placement, biped_definition);
				ApplyCampaignColor(placement, slot);

				if(human_unit)
				{
					/* the human's horizontal look vector and its right */
					float fx = human_unit->object.forward.i;
					float fy = human_unit->object.forward.j;
					const float length = std::sqrt(fx * fx + fy * fy);

					if(length > 0.001f)
					{
						fx /= length;
						fy /= length;
					}
					else
					{
						fx = 1.0f;
						fy = 0.0f;
					}

					const float rx = -fy;
					const float ry = fx;
					/* §121: every bot gets its own angle on a free tactical
					   ring (3.5..8.5 u, uniform 2*PI*slot/total) so the
					   squad never walks as glued pairs. */
					const int32 squad_total = WantedBotCount() > 0 ? WantedBotCount() : 1;
					const float angle = (2.0f * 3.14159265f * static_cast<float>(slot)) /
					                    static_cast<float>(squad_total);
					const float ring = 3.5f + static_cast<float>(slot % 4) * (5.0f / 3.0f);
					const float depth = std::cos(angle) * ring;
					const float lateral = std::sin(angle) * ring;

					/* 159O: a passenger's object.position is SEAT-local; the
					   anchor is the world position of the root (vehicle) */
					Yelo::real_point3d human_world = {};
					UnitWorldPosition(human_unit, &human_world);
					const float from[3] = {
						human_world.x,
						human_world.y,
						human_world.z + 0.6f
					};

					/* only a point the human eye reaches without crossing a
					   wall is used; several bearings are tried before
					   falling back to the human's own position */
					float candidates[3][2] = {
						{ depth, lateral },
						{ depth, -lateral },
						{ depth, 0.0f }
					};
					float spawn_x = human_world.x;
					float spawn_y = human_world.y;
					float spawn_z = human_world.z + 0.2f;
					bool found = false;

					/* §154: 6 candidates; each needs a clear horizontal ray
					   from the human and solid floor (normal.z >= 0.62) */
					for(int32 candidate = 0; candidate < 6 && !found; candidate++)
					{
						const float off = (static_cast<float>(candidate) - 2.5f) * 0.35f;
						const float ca = std::cos(off), sa = std::sin(off);
						const float dfx = fx * ca - fy * sa;
						const float dfy = fx * sa + fy * ca;
						const float dd = depth + static_cast<float>(candidate % 3) * 0.6f;
						const float px = human_world.x - dfx * dd +
						                 rx * lateral * ((candidate & 1) ? -1.0f : 1.0f);
						const float py = human_world.y - dfy * dd +
						                 ry * lateral * ((candidate & 1) ? -1.0f : 1.0f);
						const float pz = human_world.z + 0.35f;
						const float to[3] = { px, py, pz };
						if(!opence_bots_segment_clear(from, to, human_unit_index.index, -1, -1) ||
						   TooCloseToAlliedBots(px, py, pz, slot))
							continue;
						const float gf[3] = { px, py, pz + 0.5f };
						const float gt[3] = { px, py, pz - 1.5f };
						float hit[3], normal[3];
						if(!opence_bots_raycast_surface(gf, gt, hit, normal) ||
						   normal[2] < 0.62f)
							continue;
						spawn_x = px;
						spawn_y = py;
						spawn_z = pz;
						found = true;
					}

					if(!found)
						TraceFile(true,
							"[CAMPAIGN] bot %d: no clear point behind, spawning at the human position", slot);

					/* last resort: push radially away from any ally inside
					   2.2 u so the squad never starts in a heap */
					for(int32 push = 0; push < 6 &&
					    TooCloseToAlliedBots(spawn_x, spawn_y, spawn_z, slot); push++)
					{
						float away_x = 0.0f, away_y = 0.0f;
						for(int32 other = 0; other < k_maximum_bots; other++)
						{
							if(other == slot || g_campaign_bot_units[other].IsNull())
								continue;
							auto* ally = Yelo::blam::object_get_and_verify_type<
							    Yelo::Objects::s_unit_datum>(g_campaign_bot_units[other]);
							if(!ally)
								continue;
							const float dx = spawn_x - ally->object.position.x;
							const float dy = spawn_y - ally->object.position.y;
							const float length = std::sqrt(dx*dx + dy*dy);
							if(length < 2.2f && length > 0.001f)
							{
								away_x += dx / length;
								away_y += dy / length;
							}
						}
						spawn_x += away_x * 0.6f;
						spawn_y += away_y * 0.6f;
					}

					placement.position.x = spawn_x;
					placement.position.y = spawn_y;
					placement.position.z = spawn_z;

					/* §159F: always 0.25 u above the BSP floor found under the
					   chosen point (the physics of a spawn slightly buried
					   pushed the biped under the map) */
					{
						const float gf2[3] = { spawn_x, spawn_y, spawn_z + 1.0f };
						const float gt2[3] = { spawn_x, spawn_y, spawn_z - 3.0f };
						float hit2[3], normal2[3];
						if(opence_bots_raycast_surface(gf2, gt2, hit2, normal2) &&
						   normal2[2] >= 0.62f)
							placement.position.z = hit2[2] + 0.25f;
					}
					/* 159Q: never spawn on top of the vehicle the player drives */
					if(!human_unit->object.parent_object_index.IsNull())
					{
						float ddx = placement.position.x - human_world.x;
						float ddy = placement.position.y - human_world.y;
						float ddl = std::sqrt(ddx*ddx + ddy*ddy);
						if(ddl < 5.0f)
						{
							if(ddl < 0.001f)
							{
								ddx = fx;
								ddy = fy;
								ddl = 1.0f;
							}
							placement.position.x = human_world.x + (ddx / ddl) * 5.5f;
							placement.position.y = human_world.y + (ddy / ddl) * 5.5f;
						}
					}
					placement.forward = human_unit->object.forward;
					placement.up = human_unit->object.up;
				}

				placement.player_index = player_index;
				placement.owner_team = static_cast<Yelo::Enums::game_team>(team_index);

				TraceFile(true,
					"[CAMPAIGN] spawn attempt bot %d: biped tag %d, pos (%.2f %.2f %.2f), team %d, player slot %d",
					slot, static_cast<int>(biped_definition.index),
					placement.position.x, placement.position.y, placement.position.z,
					team_index, player_absolute_index);
				CampaignLog("[CAMPAIGN] spawn attempt bot %d: biped_tag %d pos (%.2f %.2f %.2f) team %d player %d",
					slot, static_cast<int>(biped_definition.index),
					placement.position.x, placement.position.y, placement.position.z,
					team_index, player_absolute_index);

				/* §159B: a placement at/near the world origin (or with a non
				   finite coordinate) means the human anchor was not ready in
				   this tick. object_new would drop a biped outside the BSP and
				   the object update faulted at 0x4F49AE (mov eax,[eax+11Ch],
				   the parent/child walk). Reject, never call the engine. */
				{
					const float sx = placement.position.x;
					const float sy = placement.position.y;
					const float sz = placement.position.z;
					const bool finite = (sx == sx) && (sy == sy) && (sz == sz) &&
					    std::fabs(sx) < 1.0e5f && std::fabs(sy) < 1.0e5f &&
					    std::fabs(sz) < 1.0e5f;
					const bool near_origin = std::fabs(sx) < 0.5f &&
					    std::fabs(sy) < 0.5f && std::fabs(sz) < 0.5f;

					bool human_anchor_ok = false;
					{
						/* 159Q: a driver/passenger position is seat-local, so the
						   anchor is the WORLD point of the root (vehicle/human)
						   resolved with UnitWorldPosition and only required to be
						   finite and away from the origin, with the pilot alive */
						Yelo::real_point3d anchor_world = {};
						const bool resolved = human_unit && UnitWorldPosition(human_unit, &anchor_world);
						if(resolved &&
						   human_unit->object.damage.health > 0.0f &&
						   anchor_world.x == anchor_world.x &&
						   anchor_world.y == anchor_world.y &&
						   anchor_world.z == anchor_world.z)
						{
							human_anchor_ok = !(std::fabs(anchor_world.x) < 0.5f &&
							    std::fabs(anchor_world.y) < 0.5f &&
							    std::fabs(anchor_world.z) < 0.5f);
						}
					}

					if(!finite || near_origin || !human_anchor_ok)
					{
						CampaignLog("[CAMPAIGN] spawn bot %d postponed: invalid anchor (pos %.2f %.2f %.2f, human %d)",
							slot, sx, sy, sz, human_anchor_ok ? 1 : 0);
						if(slot >= 0 && slot < k_maximum_bots)
							g_campaign_spawn_tick[slot] = Yelo::blam::game_time_get() + 15;
						return false;
					}
				}

				const Yelo::datum_index unit_index = Yelo::blam::object_new(placement);
				TraceFile(true, "[CAMPAIGN] object_new -> 0x%08X%s",
					unit_index.handle, unit_index.IsNull() ? " (NONE)" : "");
				CampaignLog("[CAMPAIGN] object_new(biped_tag %d) -> 0x%08X%s",
					static_cast<int>(biped_definition.index), unit_index.handle,
					unit_index.IsNull() ? " (NONE)" : "");
				if(unit_index.IsNull())
					return false;

				/* §158R: validate the datum object_new() returned BEFORE asking the
				   engine to verify its type. object_get_and_verify_type() reads the
				   object's definition_index, indexes tag_instances and dereferences
				   the tag data: a datum that is out of range or not initialised made
				   that dereference fault at 0x4F8E29 (movsx edx,[edi]). Nothing here
				   touches a tag through an unchecked index. */
				{
					auto& headers_check = Yelo::Objects::ObjectHeader();
					const int32 datum_index_check = unit_index.index;
					bool usable = datum_index_check >= 0 &&
					    datum_index_check < headers_check.Header.max_datum;
					if(usable)
					{
						const auto& header_check = headers_check.Datums()[datum_index_check];
						const auto* object_check =
						    reinterpret_cast<const Yelo::Objects::s_object_data*>(header_check.address);
						usable = header_check.GetHeader() != 0 && object_check != nullptr &&
						    object_check->definition_index.handle == biped_definition.handle;
					}
					auto* tag_index_check = Yelo::TagGroups::Index();
					if(usable)
					{
						const int32 tag_index_value = biped_definition.index;
						usable = tag_index_check && tag_index_value >= 0 &&
						    tag_index_value < static_cast<int32>(tag_index_check->count);
						if(usable)
						{
							auto* instances_check = Yelo::TagGroups::Instances();
							usable = instances_check && instances_check[tag_index_value].base_address != nullptr;
						}
					}
					if(!usable)
					{
						CampaignLog("[HUNT] campaign spawn: object_new returned an unusable datum (0x%08X, def 0x%08X)",
							unit_index.handle, static_cast<unsigned>(biped_definition.handle));
						TraceFile(true, "[CAMPAIGN] spawn bot %d aborted: unusable datum 0x%08X (def 0x%08X)",
							slot, unit_index.handle, static_cast<unsigned>(biped_definition.handle));
						/* dispose it through the engine (it is a datum we own now) and
						   retry later: a half-initialised biped would fault the update */
						SafeDeleteBotUnit(unit_index);
						if(slot >= 0 && slot < k_maximum_bots)
							g_campaign_spawn_tick[slot] = Yelo::blam::game_time_get() + 30;
						return false;
					}
				}

				auto* unit = Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(
					unit_index);
				if(!unit)
				{
					SafeDeleteBotUnit(unit_index);
					return false;
				}

				unit->object.player_index = player_index;
				unit->object.owner_team = static_cast<Yelo::Enums::game_team>(team_index);
				unit->unit.controlling_player_index = player_index;
				unit->unit.flags |= 1UL << Yelo::Flags::_unit_controllable_bit;
				/* bit 0 (actively controlled): without it the engine ignores
				   the unit's control data for a biped that has no player
				   datum and no actor */
				Yelo::blam::unit_set_actively_controlled(unit_index, true);

				/* the player datum drives the biped through player_control;
				   without one (datum_new failed) the unit stays linked to no
				   player and CampaignControlTick keeps it moving */
				if(!player_index.IsNull())
				{
					player.slave_unit_index = unit_index;
					player.last_slave_unit_index = Yelo::datum_index::null;
					player.respawn_time = 0;
					player.team_index = team_index;
					player.network_player.team_index = static_cast<Yelo::sbyte>(team_index);
				}

				g_campaign_bot_units[slot] = unit_index;
				g_campaign_spawn_tick[slot] = -1;
				g_campaign_respawn_tick[slot] = -1;

				Yelo::datum_index weapon_definition = forced_weapon;
				const char* biped_name = Yelo::blam::tag_get_name(biped_definition);
				const bool elite = biped_name && (strstr(biped_name, "elite") != nullptr);
				const bool human_only_biped = biped_name &&
				    (strstr(biped_name, "marine") || strstr(biped_name, "odst"));

				if(weapon_definition.IsNull() && elite)
					weapon_definition = FindLoadedWeaponByName("plasma rifle", "plasma_rifle");
				if(weapon_definition.IsNull() && elite)
					weapon_definition = FindLoadedWeaponByName("needler", nullptr);
				if(weapon_definition.IsNull() && forced_biped.IsNull())
					weapon_definition = ChooseCampaignWeapon(slot, human_unit, human_only_biped);
				if(weapon_definition.IsNull())
					weapon_definition = FirstLoadedWeaponDefinition();

				const bool armed = GiveWeaponToUnit(unit_index, weapon_definition,
					player_index, static_cast<Yelo::Enums::game_team>(team_index));

				/* 159X: only ONE weapon per campaign bot. The sidearm of 158P
				   added a second child object to the biped for no benefit in
				   campaign and made the deletion path heavier. */

				/* some bipeds reject the weapon (their model/inventory does
				   not carry it): never leave a bot unarmed - mark the biped
				   bad, delete it and respawn as cyborg + AR/pistol */
				if(!armed || unit->unit.weapon_object_indices[0].IsNull())
				{
					CampaignLog("[CAMPAIGN] bot %d: biped %d rejected the weapon (armed %d, slot0 0x%08X)",
						slot, static_cast<int>(biped_definition.index), armed ? 1 : 0,
						static_cast<unsigned>(unit->unit.weapon_object_indices[0].handle));

					/* §158W: NO recursive respawn: delete the biped (no object pool
					   leak), blacklist the tag once and retry in 30 ticks */
					{
						bool already = false;
						for(int32 b2 = 0; b2 < g_campaign_bad_biped_count; b2++)
							if(g_campaign_bad_bipeds[b2] == biped_definition)
								already = true;
						if(!already && g_campaign_bad_biped_count < 32)
							g_campaign_bad_bipeds[g_campaign_bad_biped_count++] = biped_definition;
					}

					SafeDeleteBotUnit(unit_index);
					g_campaign_bot_units[slot] = Yelo::datum_index::null;
					if(slot >= 0 && slot < k_maximum_bots)
						g_campaign_spawn_tick[slot] = Yelo::blam::game_time_get() + 30;
					return false;
				}

				/* §159E: hold the trigger 30 ticks after spawning: the weapon
				   still has to turn from the human to the first enemy */
				if(slot >= 0 && slot < k_maximum_bots)
				{
					g_bot_fire_holdoff_until[slot] = Yelo::blam::game_time_get() + 30;
					g_bot_last_target[slot] = -1;
				}

				Yelo::blam::console_response_printf(false,
					"OpenCE bots: campaign bot %d spawned (player %d, unit 0x%08X, armed %d)",
					slot, player_absolute_index, unit_index.handle, armed ? 1 : 0);
				TraceFile(true,
					"[CAMPAIGN] spawned bot %d (player %d, unit 0x%08X, biped %d, weapon %d, armed %d, pos %.1f %.1f %.1f)",
					slot, player_absolute_index, unit_index.handle,
					static_cast<int>(biped_definition.index),
					static_cast<int>(weapon_definition.index), armed ? 1 : 0,
					placement.position.x, placement.position.y, placement.position.z);
				CampaignLog("[CAMPAIGN] spawned bot %d player %d unit 0x%08X armed %d pos (%.1f %.1f %.1f)",
					slot, player_absolute_index, unit_index.handle, armed ? 1 : 0,
					placement.position.x, placement.position.y, placement.position.z);

				return true;
			}

			/* Campaign bot lifecycle: one player_datum per bot in slots
			   1..15 (slot 0 is the human and is never touched), spawning up
			   to WantedBotCount() and deleting the surplus (also at 0, when
			   MayAct() is already false). */
			static void EnsureCampaignBots()
			{
				/* §159G: nothing spawns or probes until the savegame's objects
				   have been restored and the player is alive */
				if(!WorldReady())
					return;

				/* 159Z: deferred cleanup (corpse + dropped weapons, 2 ticks) */
				ProcessPendingDestroy();

				/* 159Z: release the object pool once the retired queue is empty */
				{
					static bool s_gc_requested = false;
					if(WantedBotCount() == 0 && g_pending_destroy_count == 0)
					{
						if(!s_gc_requested)
						{
							auto* object_globals = Yelo::Objects::ObjectGlobals();
							if(object_globals)
								object_globals->garbage_collect_now = true;
							s_gc_requested = true;
						}
					}
					else if(WantedBotCount() > 0)
						s_gc_requested = false;
				}

				/* §159F: with the human dead (or not spawned yet) there is no
				   valid anchor: return before any probe or log (the loop used
				   to run 15 ring searches + hundreds of "invalid anchor"
				   lines per second, costing the frame rate) */
				{
					int32 human_alive_index = -1;
					const Yelo::Players::s_player_datum* human_alive =
						LocalPlayer(&human_alive_index);
					auto* human_alive_unit = (human_alive &&
						!human_alive->slave_unit_index.IsNull())
						? Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(
							human_alive->slave_unit_index)
						: nullptr;
					if(!human_alive_unit ||
					   human_alive_unit->object.damage.health <= 0.0f ||
					   (human_alive_unit->object.damage.flags &
						(1UL << Yelo::Flags::_object_damage_flag_destroyed_object)) != 0)
						return;
				}

				{
					static DWORD last_entry_time = 0;
					const DWORD wall = GetTickCount();
					if(last_entry_time == 0 || wall - last_entry_time >= 1000)
					{
						last_entry_time = wall;
						CampaignLog("[CAMPAIGN] EnsureCampaignBots entry: campaign %d wanted %d bots %d max_datum %d in_progress %d MayAct %d (%s)",
							IsCampaignMap() ? 1 : 0, WantedBotCount(), CountCampaignBotUnits(),
							static_cast<int>(Yelo::Players::Players().Header.max_datum),
							Yelo::blam::game_in_progress() ? 1 : 0,
							MayAct() ? 1 : 0, MayActReason() ? MayActReason() : "yes");
					}
				}

				if(!IsCampaignMap() || !Yelo::blam::game_in_progress())
				{
					CampaignLog("[CAMPAIGN] EnsureCampaignBots early exit (campaign %d in_progress %d)",
						IsCampaignMap() ? 1 : 0, Yelo::blam::game_in_progress() ? 1 : 0);
					return;
				}

				/* §158Y: no bots during the deferred revert purge */
				if(g_campaign_purge_pending)
					return;

				const int32 wanted = WantedBotCount();

				/* an immediate line every time the requested count changes */
				{
					static int32 last_wanted = -1;
					if(wanted != last_wanted)
					{
						last_wanted = wanted;
						CampaignLog("[CAMPAIGN] WantedBotCount changed -> %d (bots %d)",
							wanted, CountCampaignBotUnits());
					}
				}

				/* campaign is 100% independent of the players/roster code:
				   only the registered units are counted and kept */
				const long now = Yelo::blam::game_time_get();
				int32 current = 0;
				for(int32 slot = 0; slot < k_maximum_bots; slot++)
				{
					if(g_campaign_bot_units[slot].IsNull())
						continue;

					auto* unit = Yelo::blam::object_try_and_get_and_verify_type<Yelo::Objects::s_unit_datum>(
						g_campaign_bot_units[slot]);

					/* a checkpoint restore can leave the handle invalid; a
					   dead biped must be replaced, not counted */
					const bool alive = unit != nullptr &&
						unit->object.damage.health > 0.0f &&
						(unit->object.damage.flags &
							(1UL << Yelo::Flags::_object_damage_flag_destroyed_object)) == 0;

					if(alive)
					{
						current++;
						continue;
					}

					/* §157: the F8 respawn setting drives this timer */
					const long respawn_delay = CampaignRespawnDelayTicks();
					CampaignLog("[CAMPAIGN] bot %d dead or invalid (handle 0x%08X): respawn in %ld ticks",
						slot, g_campaign_bot_units[slot].handle, respawn_delay);
					g_campaign_bot_units[slot] = Yelo::datum_index::null;
					g_campaign_spawn_tick[slot] = -1;
					if(g_campaign_respawn_tick[slot] < 0)
						g_campaign_respawn_tick[slot] = respawn_delay < 0
							? 0x7FFFFFFF : now + respawn_delay;
				}

				/* the surplus goes from the highest slot down. 159W: ONE per
				   tick, always in the logical tick (never from the UI/render
				   callback), so the object chain is never edited mid-frame */
				int32 deleted_this_tick = 0;
				for(int32 slot = k_maximum_bots - 1; slot >= 0 && current > wanted &&
				    deleted_this_tick == 0; slot--)
				{
					if(g_campaign_bot_units[slot].IsNull())
						continue;

					CampaignLog("[CAMPAIGN] deleting bot %d (unit 0x%08X, count %d -> %d)",
						slot, g_campaign_bot_units[slot].handle, current, wanted);
					RetireCampaignBotUnit(g_campaign_bot_units[slot]);
					g_campaign_bot_units[slot] = Yelo::datum_index::null;
					g_campaign_spawn_tick[slot] = -1;
					current--;
					deleted_this_tick++;
				}

				int32 human_index = -1;
				const Yelo::Players::s_player_datum* human = LocalPlayer(&human_index);
				auto* human_unit = (human && !human->slave_unit_index.IsNull())
					? Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(
						human->slave_unit_index)
					: nullptr;

				if(!human_unit)
				{
					CampaignLog("[CAMPAIGN] EnsureCampaignBots early exit: no human unit (local player %s)",
						human ? "yes" : "no");
					return;
				}

				const int32 team_index = human->team_index;

				/* §119: run the donor pipeline here, the first time the
				   playable map is active (cinematics included); ui.map is
				   rejected by the donor module itself. */
				{
					static char last_donor_map[32] = {0};
					auto* cache_globals = Yelo::Cache::CacheFileGlobals();
					const char* map_name = (cache_globals && cache_globals->cache_header.name[0])
					    ? cache_globals->cache_header.name : "";
					if(map_name[0] && _stricmp(map_name, "ui") != 0 &&
					   _stricmp(map_name, last_donor_map) != 0)
					{
						strcpy_s(last_donor_map, sizeof(last_donor_map), map_name);
						CampaignLog("[DONOR] map changed -> '%s'", map_name);
						Donor::ScanOnMapLoad();
						Donor::InjectOnMapLoad();
						CampaignLog("[DONOR] injected %ld bipds, %ld weapons",
							Donor::InjectedBipedCount(), Donor::InjectedWeaponCount());
					}
				}

				/* rescue teleport across BSP switches / old rooms: a live bot
				   more than 38 u away for 90 ticks is moved 5..8 u behind
				   the human on a clear segment */
				{
					static int32 rescue_ticks[k_maximum_bots] = {};
					Yelo::real_point3d rescue_human_world = {};
					UnitWorldPosition(human_unit, &rescue_human_world);

					/* 159Q: no teleports while the player drives (the vehicle's
					   gunner/passenger child chain is live, 0x4C5527) */
					bool rescue_allowed = true;
					{
						auto& rescue_players = Yelo::Players::Players();
						for(int32 p2 = 0; p2 < rescue_players.Header.max_datum; p2++)
						{
							auto& candidate = rescue_players.Datums()[p2];
							if(candidate.GetHeader() == 0 || candidate.local_player_index < 0)
								continue;
							if(candidate.slave_unit_index.IsNull())
								break;
							auto* hunit = Yelo::blam::object_get_and_verify_type<
							    Yelo::Objects::s_unit_datum>(candidate.slave_unit_index);
							if(hunit && !hunit->object.parent_object_index.IsNull())
								rescue_allowed = false;
							break;
						}
					}
					for(int32 slot = 0; slot < k_maximum_bots && rescue_allowed; slot++)
					{
						if(g_campaign_bot_units[slot].IsNull())
						{
							rescue_ticks[slot] = 0;
							continue;
						}

						auto* unit = Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(
							g_campaign_bot_units[slot]);
						if(!unit)
							continue;

						const float dx = unit->object.position.x - rescue_human_world.x;
						const float dy = unit->object.position.y - rescue_human_world.y;
						const float distance = std::sqrt(dx*dx + dy*dy);

						if(distance > 38.0f)
							rescue_ticks[slot]++;
						else
							rescue_ticks[slot] = 0;

						if(rescue_ticks[slot] < 90)
							continue;

						const Yelo::real_vector3d& fwd = human_unit->object.forward;
						const float length = std::sqrt(fwd.i*fwd.i + fwd.j*fwd.j);
						const float fx = length > 0.001f ? fwd.i / length : 1.0f;
						const float fy = length > 0.001f ? fwd.j / length : 0.0f;
						const float from[3] = {
							human_unit->object.position.x,
							human_unit->object.position.y,
							human_unit->object.position.z + 0.6f
						};
						bool placed = false;

						/* §122 rescue ring: random point 4.5..7.5 u around
						   the human (never at its centre, never a fixed
						   line behind) */
						/* §144: behind the human, 6.5..10.5 u in a ±70° arc, >=5.5 u from the
   human and other bots, with solid ground 2 u below */
						{
							const float base_angle = std::atan2(fy, fx) + 3.14159265f;
							for(int32 attempt = 0; attempt < 12 && !placed; attempt++)
							{
								const float arc = ((attempt % 7) - 3) * (70.0f / 3.0f) *
								                   (3.14159265f / 180.0f);
								const float radius = 6.5f + static_cast<float>(attempt % 5) * 1.0f;
								const float angle = base_angle + arc;
								Yelo::real_point3d point;
								point.x = human_unit->object.position.x + std::cos(angle) * radius;
								point.y = human_unit->object.position.y + std::sin(angle) * radius;
								point.z = human_unit->object.position.z + 0.35f;
								const float hdx = point.x - human_unit->object.position.x;
								const float hdy = point.y - human_unit->object.position.y;
								if(std::sqrt(hdx*hdx + hdy*hdy) < 5.5f)
									continue;
								bool crowded = false;
								for(int32 other = 0; other < k_maximum_bots && !crowded; other++)
								{
									if(other == slot || g_campaign_bot_units[other].IsNull())
										continue;
									auto* ally = Yelo::blam::object_get_and_verify_type<
									    Yelo::Objects::s_unit_datum>(g_campaign_bot_units[other]);
									if(!ally)
										continue;
									const float dx = ally->object.position.x - point.x;
									const float dy = ally->object.position.y - point.y;
									if(std::sqrt(dx*dx + dy*dy) < 5.5f)
										crowded = true;
								}
								if(crowded)
									continue;
								const float gfrom[3] = { point.x, point.y, point.z + 0.6f };
								const float gto[3] = { point.x, point.y, point.z - 2.0f };
								if(opence_bots_segment_clear(gfrom, gto,
									human->slave_unit_index.index, -1, -1))
									continue;
								const float to[3] = { point.x, point.y, point.z };
								if(opence_bots_segment_clear(from, to,
									human->slave_unit_index.index, -1, -1))
								{
									Yelo::blam::object_set_position(g_campaign_bot_units[slot], &point);
									unit->object.position = point;
									placed = true;
									rescue_ticks[slot] = 0;
									TraceFile(true,
										"campaign: bot %d rescued behind the human (was %.1f u away)",
										slot, distance);
								}
							}
						}
						if(false) for(int32 attempt = 0; attempt < 8 && !placed; attempt++)
						{
							unsigned long hash = static_cast<unsigned long>(
								Yelo::blam::game_time_get()) * 1103515245UL +
								static_cast<unsigned long>(slot) * 12345UL +
								static_cast<unsigned long>(attempt) * 2654435761UL;
							const float angle = static_cast<float>(hash & 0xFFFF) /
							    65535.0f * 6.2831853f;
							const float radius = 4.5f +
							    static_cast<float>((hash >> 16) % 31) / 10.0f;   /* 4.5..7.5 */
							Yelo::real_point3d point;
							point.x = human_unit->object.position.x + std::cos(angle) * radius;
							point.y = human_unit->object.position.y + std::sin(angle) * radius;
							point.z = human_unit->object.position.z + 0.35f;

							const float to[3] = { point.x, point.y, point.z };
							if(opence_bots_segment_clear(from, to,
								human->slave_unit_index.index, -1, -1))
							{
								Yelo::blam::object_set_position(g_campaign_bot_units[slot], &point);
								unit->object.position = point;
								placed = true;
								rescue_ticks[slot] = 0;
								TraceFile(true,
									"campaign: bot %d rescued into the ring (was %.1f u away)",
									slot, distance);
							}
						}
					}
				}

				/* a freshly spawned bot may reject its first weapon: give it
				   another one during the first 5 ticks, not after the whole
				   recycling cycle */
				static int32 fresh_weapon_ticks[k_maximum_bots] = {};
				{
					for(int32 slot = 0; slot < k_maximum_bots; slot++)
					{
						if(fresh_weapon_ticks[slot] <= 0)
							continue;
						fresh_weapon_ticks[slot]--;
						if(g_campaign_bot_units[slot].IsNull())
							continue;
						auto* fresh_unit = Yelo::blam::object_get_and_verify_type<
						    Yelo::Objects::s_unit_datum>(g_campaign_bot_units[slot]);
						if(!fresh_unit || !fresh_unit->unit.weapon_object_indices[0].IsNull())
							continue;
						const char* biped_name = Yelo::blam::tag_get_name(fresh_unit->object.definition_index);
						const bool human_only = biped_name &&
						    (strstr(biped_name, "marine") || strstr(biped_name, "odst"));
						Yelo::datum_index weapon = ChooseCampaignWeapon(slot, human_unit, human_only);
						if(weapon.IsNull())
							weapon = FirstLoadedWeaponDefinition();
						if(GiveWeaponToUnit(g_campaign_bot_units[slot], weapon,
						    Yelo::datum_index::null,
						    static_cast<Yelo::Enums::game_team>(team_index)))
							CampaignLog("[CAMPAIGN] bot %d re-armed in the first ticks", slot);
					}
				}

				/* create the missing units directly (no player datum, no
				   machine, no roster): every one is a plain biped driven by
				   CampaignControlTick */
				/* §159F: one spawn every 8 ticks. Creating 4 bots in the same
				   tick put them in the same point and their capsules pushed
				   each other under the BSP. The tick lives at class scope so a
				   checkpoint/revert can reset it (§159I). */
				for(int32 slot = 0; slot < k_maximum_bots && current < wanted; slot++)
				{
					if(!g_campaign_bot_units[slot].IsNull())
						continue;

					/* a dead bot waits its 90 tick respawn delay */
					if(g_campaign_respawn_tick[slot] >= 0 &&
						now < g_campaign_respawn_tick[slot])
						continue;

					if(now < g_campaign_next_spawn_tick)
						break;

					g_campaign_respawn_tick[slot] = -1;
					CampaignLog("[CAMPAIGN] creating unit for bot slot %d (want %d, have %d)",
						slot, wanted, current);

					Yelo::Players::s_player_datum dummy_player;
					memset(&dummy_player, 0, sizeof(dummy_player));
					dummy_player.team_index = team_index;

					g_campaign_next_spawn_tick = now + 8;
					if(SpawnCampaignBotUnit(slot, -1, dummy_player,
						human->slave_unit_index, human_unit, team_index))
					{
						current++;
						fresh_weapon_ticks[slot] = 5;
					}
					break;	/* never more than one attempt per tick */
				}
			}

			/* Bipeds saved inside a checkpoint (core.bin) come back with no
			   player and no actor: our old bots. Native campaign Marines keep
			   their actor_index and are left alone. */
			static void PurgeOrphanCampaignBipeds(bool clear_registry = false)
			{
				/* §158Z: NEVER delete by player_index/actor/team. The map's own
				   AI bipeds (sleeping encounters in a campaign level, local AI in
				   a custom MP map) also have player_index == -1 and are not ours;
				   deleting them left a stale parent_object_index that the engine
				   dereferenced at 0x4FA442 (mov ecx,[ecx+11Ch]).
				   Only units this module registered in g_campaign_bot_units and
				   that are already gone are cleaned from the registry. */
				if(!IsCampaignMap() || !Map::IsMapLoaded())
					return;

				int32 purged = 0;
				for(int32 slot = 0; slot < k_maximum_bots; slot++)
				{
					const Yelo::datum_index handle = g_campaign_bot_units[slot];
					if(handle.IsNull())
						continue;
					auto* unit = Yelo::blam::object_get_and_verify_type<
					    Yelo::Objects::s_unit_datum>(handle);
					if(unit)
						continue;        /* alive and ours: keep it */
					g_campaign_bot_units[slot] = Yelo::datum_index::null;
					purged++;
				}

				if(clear_registry)
				{
					for(int32 slot = 0; slot < k_maximum_bots; slot++)
					{
						if(!g_campaign_bot_units[slot].IsNull())
							g_campaign_bot_units[slot] = Yelo::datum_index::null;
						g_campaign_spawn_tick[slot] = -1;
						g_campaign_respawn_tick[slot] = -1;
					}
				}

				if(purged > 0)
				{
					TraceFile(true, "campaign: %d registered bot unit(s) were gone from the checkpoint/old map",
						purged);
					CampaignLog("[CAMPAIGN] cleared %d stale bot unit handle(s) (registry only, no object deleted)",
						purged);
				}
			}
			/* every live bot player needs its machine slot; re-asserted every
			   tick in case the engine clears the table (a new game, a lobby) */
			static void EnsureBotMachines()
			{				/* never touch client_machines from the menu / pregame lobby */
				if(!MayTouchNetwork())
					return;

				/* campaign: the bots are plain biped units in
				   g_campaign_bot_units, with no player datum, roster slot or
				   machine: nothing here may run or it would touch the
				   player's own data */
				if(IsCampaignMap())
					return;

				/* a campaign map: the bots fight beside the human */
				const bool campaign = IsCampaignMap();
				static int32 campaign_far_ticks[k_maximum_bots];
				int32 human_index = -1;
				const Yelo::Players::s_player_datum* human = LocalPlayer(&human_index);
				auto* human_unit = (human && !human->slave_unit_index.IsNull())
					? Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(human->slave_unit_index)
					: nullptr;

				auto& players = Yelo::Players::Players();
				auto* server = Yelo::Networking::NetworkGameServer();
				const bool teams_game = server && server->game.game_variant.universal_variant.teams;
				for(int32 index = 0; index < players.Header.max_datum; index++)
				{
					auto& player = players.Datums()[index];
					if(player.GetHeader() != 0 && IsBotPlayer(player))
					{
						if(!campaign)
							EnsureBotMachine(player.network_player.machine_index);

						/* the bots are not local players: if the engine ever
						   assigns one a local_player_index (0 would make the
						   HUD draw the bots' damage on the human's screen),
						   put NONE back and say so once per bot */
						if(player.local_player_index != -1)
						{
							const int16 clobbered = player.local_player_index;
							player.local_player_index = -1;
							if(index < 32 && (g_local_overwrite_reported & (1UL << index)) == 0)
							{
								g_local_overwrite_reported |= (1UL << index);
								TraceFile(true,
									"bot player %d: engine had set local_player_index %d, restored NONE",
									index, static_cast<int>(clobbered));
								Yelo::blam::console_response_printf(false,
									"OpenCE bots: bot player %d local index restored to NONE (engine had set %d)",
									index, static_cast<int>(clobbered));
							}
						}

						/* free for all: each bot on a team of its own (its slot,
						   kept inside the 0..9 friendly bitvector). All of them
						   are enemies of each other and of the human, so a kill
						   scores +1 and nothing reads as a betrayal (NONE for
						   everyone made NONE vs NONE friendly). */
						if(!teams_game)
						{
							/* each bot on its own team (its slot, exactly the
							   native FFA rule: two bots sharing a team is what
							   read as "was betrayed by") */
							const int32 ffa_team = index;

							if(player.team_index != ffa_team)
							{
								player.team_index = static_cast<int16>(ffa_team);
								player.network_player.team_index = static_cast<Yelo::sbyte>(ffa_team);
							}
						}

						/* the biped the player controls carries the team too
						   (its owner_team): the engine scores a kill with the
						   unit's team, so both must agree, at the spawn and
						   here every tick */
						if(!player.slave_unit_index.IsNull())
						{
							auto* unit = Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(
								player.slave_unit_index);

							if(unit && static_cast<int32>(unit->object.owner_team) != player.team_index)
								unit->object.owner_team = static_cast<Yelo::Enums::game_team>(player.team_index);
						}

						/* campaign: the bots are allies of the human and are
						   brought back when they are left behind (a door, a
						   BSP change) */
						if(campaign)
						{
							const int32 slot_c = player.network_player.machine_index - FirstBotMachine();

							if(human && player.team_index != human->team_index)
							{
								player.team_index = human->team_index;
								player.network_player.team_index = static_cast<Yelo::sbyte>(human->team_index);
							}

							if(slot_c >= 0 && slot_c < k_maximum_bots)
							{
								if(player.slave_unit_index.IsNull())
								{
									/* the engine has no multiplayer spawn for a
									   bot in a campaign map: after a short grace
									   period (the engine's own spawn may still
									   run) the unit is created directly, and
									   retried every few seconds if it fails */
									g_campaign_bot_units[slot_c] = Yelo::datum_index::null;

									const long now = Yelo::blam::game_time_get();
									if(human_unit &&
										(g_campaign_spawn_tick[slot_c] < 0 ||
											now >= g_campaign_spawn_tick[slot_c]))
									{
										g_campaign_spawn_tick[slot_c] = now + k_campaign_spawn_retry_ticks;

										SpawnCampaignBotUnit(slot_c, index, player, human->slave_unit_index, human_unit, player.team_index);
									}
								}
								else
								{
									/* registered for the lifecycle (death, map
									   change) and kept in sync with the player */
									g_campaign_bot_units[slot_c] = player.slave_unit_index;
									g_campaign_spawn_tick[slot_c] = -1;
								}

								if(!player.slave_unit_index.IsNull())
								{
									auto* bot_unit = Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(
										player.slave_unit_index);

									if(bot_unit)
									{
										/* keep the engine's link from unit to
										   player: InjectActions controls the
										   registered units through their
										   player datum, even though a
										   campaign bot is in no network
										   roster */
										const Yelo::datum_index player_handle = Yelo::datum_index::Create(
											static_cast<Yelo::datum_index::index_t>(index), player.GetHeader());

										if(bot_unit->unit.controlling_player_index != player_handle)
											bot_unit->unit.controlling_player_index = player_handle;
										if(bot_unit->object.player_index != player_handle)
											bot_unit->object.player_index = player_handle;

										/* and keep the cloned weapon: if the
										   spawn pass could not arm it (or the
										   unit lost it), try once more */
										bool has_weapon = false;
										for(int32 w = 0; w < Yelo::Enums::k_maximum_weapons_per_unit; w++)
											if(!bot_unit->unit.weapon_object_indices[w].IsNull())
												has_weapon = true;

										if(!has_weapon)
										{
											Yelo::datum_index weapon_definition =
												HumanPrimaryWeaponDefinition(human_unit);
											if(weapon_definition.IsNull())
												weapon_definition = FirstLoadedWeaponDefinition();
											if(GiveWeaponToUnit(player.slave_unit_index,
												weapon_definition, player_handle,
												static_cast<Yelo::Enums::game_team>(player.team_index)))
											{
												TraceFile(true,
													"[CAMPAIGN] bot %d re-armed with weapon %d",
													slot_c, static_cast<int>(weapon_definition.index));
											}
										}
									}

									if(human_unit)
									{
										const float dx = bot_unit->object.position.x - human_unit->object.position.x;
										const float dy = bot_unit->object.position.y - human_unit->object.position.y;
										const float dz = bot_unit->object.position.z - human_unit->object.position.z;
										const float distance = std::sqrt(dx*dx + dy*dy + dz*dz);

										if(distance > 45.0f)
											campaign_far_ticks[slot_c]++;
										else
											campaign_far_ticks[slot_c] = 0;

										if(campaign_far_ticks[slot_c] > 120)
										{
											Yelo::real_point3d point;

											campaign_far_ticks[slot_c] = 0;

											/* 5 u behind the human's own facing */
											point.x = human_unit->object.position.x - human_unit->object.forward.i * 5.0f;
											point.y = human_unit->object.position.y - human_unit->object.forward.j * 5.0f;
											point.z = human_unit->object.position.z;

											Yelo::blam::object_set_position(player.slave_unit_index, &point);

											TraceFile(true, "campaign: bot slot %d brought back to the human (was %.1f u away)",
												slot_c, distance);
										}
									}
								}
							}
						}

						if(!campaign && server && !g_bot_roster_hidden &&
							index < static_cast<int32>(Yelo::Enums::k_network_game_maximum_player_count) &&
							g_bot_player_slots[index])
						{
							auto& entry = server->game.players[index];
							if(entry.machine_index == player.network_player.machine_index)
							{
								if(entry.team_index != player.team_index)
									entry.team_index = player.team_index;
								if(player.network_player.team_index != player.team_index)
									player.network_player.team_index = player.team_index;
							}
						}
					}
				}

				/* the settings of a machine that is still joining must not
				   carry the bots (see HideBotsFromRoster); a campaign game
				   has no remote machines and never touches the roster */
				if(!campaign)
				{
					UpdateBotRosterVisibility();
					SyncBotsToJoinedMachines();
				}
			}

			/*
			 * Phase 3 (mid-game join sync): a remote machine that joins while
			 * the game is in progress receives the initial game-settings
			 * packet (0x4E5CD4 -> 0x4E30F0), and 0x4E30F0 only re-announces
			 * the roster players OF THE JOINING MACHINE (0x4E328D -> 0x4E1CC0);
			 * the rest travel in the settings, which skip the bots because
			 * their machine slots do not carry is_joined_to_game (flags bit
			 * 1). The result: the client sees the bot bipeds (object_new) but
			 * never creates their player datums - no Tab entry, and the
			 * actions of their slots in server_game_update are ignored
			 * (frozen bipeds).
			 *
			 * So, when a REAL remote machine finishes joining the game
			 * (validated AND level loaded, not a local/host connection),
			 * every live bot is re-announced once with the engine's own
			 * add-player-ingame message, queued directly with the bot's
			 * player datum (Net::QueueAddPlayerIngameBroadcast: 0x4ED510,
			 * def 0x622AC0). 0x4E1CC0 cannot be reused here: its player_new
			 * would fail on the already-created datum (datum_new_at_index
			 * returns -1 on an occupied slot) and skip the broadcast.
			 * Clients that already know a bot reject the duplicate (the
			 * client's network_game_add_player finds the machine/controller
			 * pair and adds nothing), so the broadcast is safe to repeat.
			 *
			 * TIMING (this is what crashed the client with "Network
			 * connection lost"): the joined bit (0x2) is set when the
			 * machine is validated, well before it has loaded the map.
			 * Announcing the bots then put their player updates in the
			 * server game update sent to a client that was still in its
			 * join handshake; the reliable stream desynchronized and the
			 * client dropped. The engine itself only adds players once the
			 * machine reports it has loaded (0x4E30F0 sets bit 2 and only
			 * then calls 0x4E1CC0 for the joining machine's players), so
			 * the sync now waits for the level-loaded bit too.
			 */
			static void SyncBotsToJoinedMachines()
			{
				if(!MayTouchNetwork())
					return;
				auto* server = Yelo::Networking::NetworkGameServer();
				if(!server || !Net::ServerIngame())
					return;

				for(int32 m = 0;
					m < static_cast<int32>(Yelo::Enums::k_maximum_network_machine_count);
					m++)
				{
					auto* slot = server->GetClient(m);
					/* bit 1 of the slot flags (0xE) is is_joined_to_game
					   (BlamLib: BIT(1); vendored: _network_client_machine_
					   validated_bit), bit 2 is level loaded (set by the
					   client_loaded handler 0x4E30F0). Both are required:
					   only then is the client ingame and able to consume
					   the add-player message. */
					const bool joined_remote = slot && slot->connection &&
						(slot->flags & 0x2) != 0 && MachineIsRemote(m);
					if(!joined_remote)
					{
						/* the machine left the game (or is local): if it ever
						   comes back, the bots are re-announced to it */
						g_bots_synced_machines[m] = false;
						g_bots_waiting_machines[m] = false;
						g_bots_ready_tick[m] = -1;
						continue;
					}
					/* joined, but still loading: never send the bots yet */
					if((slot->flags & 0x4) == 0)
					{
						g_bots_synced_machines[m] = false;
						g_bots_ready_tick[m] = -1;
						if(!g_bots_waiting_machines[m])
						{
							g_bots_waiting_machines[m] = true;
							TraceFile(true,
								"[NET] machine %d joined but has not loaded yet (flags 0x%X): bot announcement waits",
								m, static_cast<unsigned>(slot->flags));
						}
						continue;
					}
					if(g_bots_synced_machines[m])
						continue;

					/* loaded (flags 0x6): the client sets its own state ingame
					   and sends client_loaded just before its first game tick.
					   Announcing the bots in that window created datums whose
					   update-client action queue was not initialized yet and
					   the action-queue walk crashed at 0x47CB4F. Wait a
					   second of game ticks so the client is fully inside its
					   loop before the add messages arrive. */
					const long now_tick = Yelo::blam::game_time_get();
					if(g_bots_ready_tick[m] < 0)
					{
						g_bots_ready_tick[m] = now_tick;
						TraceFile(true,
							"[NET] machine %d loaded (flags 0x%X): waiting %ld ticks before announcing the bots",
							m, static_cast<unsigned>(slot->flags), k_bots_sync_delay_ticks);
						continue;
					}
					if(now_tick - g_bots_ready_tick[m] < k_bots_sync_delay_ticks)
						continue;
					g_bots_synced_machines[m] = true;

					/* the bots stay HIDDEN from the roster until this
					   announcement is done: that way any game-settings update
					   the engine sends to the client during the join still
					   omits them, and the add-player message cannot be
					   rejected as a duplicate of an entry the client already
					   received. The record sent is the hidden snapshot. */
					int32 bots = 0, announced = 0;
					for(int32 s = 0;
						s < static_cast<int32>(Yelo::Enums::k_network_game_maximum_player_count);
						s++)
					{
						if(!g_bot_player_slots[s])
							continue;

						const Yelo::Networking::s_network_game_player* record =
							g_hidden_bot_valid[s] ? &g_hidden_bot_players[s] : &server->game.players[s];
						if(record->machine_index == -1)
							continue;	/* the roster entry is gone */
						bots++;

						/* the engine's own broadcast for a player whose datum
						   already exists (retail 0x4E4FC0): it sends the real
						   _message_server_add_player_ingame (23) with this
						   network_player to every joined machine. 0x4ED510
						   (what 0x4E1CC0 calls) is only the field-value queue
						   of the game update and is not what announces a
						   player, which is why the client never received the
						   bots with it. */
						if(Net::BroadcastPlayerAdded(server, const_cast<Yelo::Networking::s_network_game_player*>(record)))
							announced++;
					}

					TraceFile(true,
						"[NET] machine %d joined and loaded (flags 0x%X): re-announcing %d bots (add_player_ingame 23 queued for %d)",
						m, static_cast<unsigned>(slot->flags), bots, announced);
					Yelo::blam::console_response_printf(false,
						"OpenCE bots: machine %d joined the game - %d/%d bots announced to it (add_player_ingame)",
						m, announced, bots);

					/* when the roster is back, re-create the bots' bipeds so
					   each client binds the new unit to the datum it just got */
					if(announced > 0)
						g_bots_respawn_tick = now_tick + k_bots_respawn_delay_ticks;

					/* another machine still loading its join: hide the bots
					   again so its pending settings omit them too */
					if(AnyRemoteMachineNotLoaded())
						HideBotsFromRoster();
				}
			}

			/* the bot machine slots are given back when the map ends, so a
			   later game on the same server starts from a clean table.
			   ONLY the slots this module created (g_bot_machine_slots) are
			   released: a real remote client's machine also sits in the
			   1..15 range and must never be cleared here */
			static void ReleaseBotMachines()
			{
				auto* server = Yelo::Networking::NetworkGameServer();
				if(server)
				{
					for(auto& machine : server->client_machines)
					{
						const int32 m = machine.machine_index;
						if(m >= 0 &&
							m < static_cast<int32>(Yelo::Enums::k_maximum_network_machine_count) &&
							g_bot_machine_slots[m])
						{
							memset(&machine, 0, sizeof(machine));
							machine.machine_index = -1;	/* the free-slot marker */
							machine.machine_key = -1;
							g_bot_machine_slots[m] = false;
						}
					}
				}
				else
				{
					for(int32 m = 0; m < static_cast<int32>(Yelo::Enums::k_maximum_network_machine_count); m++)
						g_bot_machine_slots[m] = false;
				}
			}

			static bool AnyBotSlotRegistered()
			{
				for(int32 m = 0; m < static_cast<int32>(Yelo::Enums::k_maximum_network_machine_count); m++)
					if(g_bot_machine_slots[m])
						return true;
				for(int32 s = 0; s < static_cast<int32>(Yelo::Enums::k_network_game_maximum_player_count); s++)
					if(g_bot_player_slots[s])
						return true;
				return false;
			}

			/*
			 * Removes the bots' entries from the server's lobby roster
			 * (server->game.players), exactly like the engine's
			 * network_game_remove_player does for a player that leaves:
			 * machine/controller/team/player_list_index = NONE (-1),
			 * name[0] = 0, and player_count--. The roster survives the map
			 * change (it is the lobby), and stale bot entries in it - with
			 * player_list_index up to 15 - are what crashed START GAME at
			 * 0x479530 when the next room was configured with a smaller
			 * MAX PLAYERS: the engine sizes its arrays from
			 * maximum_players at START GAME and then indexes them with
			 * the stale slot. Must run while g_bot_*_slots are still set.
			 */
			static void RemoveBotRosterEntries()
			{
				auto* server = Yelo::Networking::NetworkGameServer();
				if(!server)
					return;

				auto& game = server->game;
				for(int32 slot = 0;
					slot < static_cast<int32>(Yelo::Enums::k_network_game_maximum_player_count);
					slot++)
				{
					if(!g_bot_player_slots[slot])
						continue;

					auto& entry = game.players[slot];
					const int32 m = entry.machine_index;
					const bool ours = m >= 0 &&
						m < static_cast<int32>(Yelo::Enums::k_maximum_network_machine_count) &&
						g_bot_machine_slots[m];
					g_bot_player_slots[slot] = false;

					if(!ours)
						continue;	/* the slot was reused by a real player: leave it alone */

					entry.machine_index = -1;
					entry.controller_index = -1;
					entry.team_index = -1;
					entry.player_list_index = -1;
					entry.name[0] = 0;
					if(game.player_count > 0)
						game.player_count--;

					TraceFile(true, "roster entry %d (bot machine %d) invalidated, player_count now %d",
						slot, m, static_cast<int>(game.player_count));
				}
			}

			/* deletes the bot player datums from the live players array,
			   if the array is still up (in the lobby it is) */
			static void DeleteBotPlayerDatums()
			{
				auto& players = Yelo::Players::Players();
				if(players.Header.max_datum <= 0)
					return;

				for(int32 index = 0; index < players.Header.max_datum; index++)
				{
					auto& player = players.Datums()[index];
					if(player.GetHeader() == 0)
						continue;

					const int32 slot = player.network_player.player_list_index;
					if(slot >= 0 &&
						slot < static_cast<int32>(Yelo::Enums::k_network_game_maximum_player_count) &&
						g_bot_player_slots[slot])
					{
						const Yelo::datum_index handle = Yelo::datum_index::Create(
							static_cast<Yelo::datum_index::index_t>(index), player.GetHeader());
						Yelo::blam::datum_delete(&players.Header, handle);
						g_bot_player_slots[slot] = false;
						TraceFile(true, "bot player datum %d deleted", index);
					}
				}
			}

			/* clears the bots' entries in machine_to_player_table */
			static void ClearBotMachinePlayerTable()
			{
				Yelo::datum_index* machine_table = Yelo::Players::MachineToPlayerTable();
				if(!machine_table)
					return;

				for(int32 m = 0; m < static_cast<int32>(Yelo::Enums::k_maximum_network_machine_count); m++)
				{
					if(g_bot_machine_slots[m])
						machine_table[m * Yelo::Enums::k_maximum_number_of_local_players] =
							Yelo::datum_index::null;
				}
			}

			/*
			 * Full reset of the module's bot state for the transition
			 * between games (game -> levels\ui\ui -> new START GAME):
			 * roster entries, player datums, machine_to_player_table,
			 * client_machines slots, registries and counters. Runs on
			 * DisposeFromOldMap so SERVER SETUP always configures a clean
			 * room.
			 */
			static void ResetBotStateForNewGame()
			{
				/* the bots' update_server queue datums are released first
				   (while the slot registries are still set), so no stale
				   queue survives into the next START GAME - the engine's
				   ring walk at 0x479530 reads the queue's action-array
				   pointer at queue+0x30 without a null check */
				for(int32 s = 0;
					s < static_cast<int32>(Yelo::Enums::k_network_game_maximum_player_count);
					s++)
				{
					if(g_bot_player_slots[s])
						Net::ClearQueueAtIndex(s);
				}

				RemoveBotRosterEntries();
				DeleteBotPlayerDatums();
				ClearBotMachinePlayerTable();
				ReleaseBotMachines();

				for(int32 m = 0; m < static_cast<int32>(Yelo::Enums::k_maximum_network_machine_count); m++)
				{
					g_bot_machine_slots[m] = false;
					g_bots_synced_machines[m] = false;
					g_bots_waiting_machines[m] = false;
					g_bots_ready_tick[m] = -1;
				}
				for(int32 s = 0; s < static_cast<int32>(Yelo::Enums::k_network_game_maximum_player_count); s++)
					g_bot_player_slots[s] = false;

				g_actions.clear();
				g_last_create_tick = -1;
				g_bots_respawn_tick = -1;
				g_campaign_bad_biped_count = 0;
				g_last_campaign_tick = -1;
				g_campaign_purge_ticks = 20;
				g_was_in_progress = false;
				g_donor_injected_for_map = false;
				for(int32 slot = 0; slot < k_maximum_bots; slot++)
				{
					g_campaign_bot_units[slot] = Yelo::datum_index::null;
					g_campaign_spawn_tick[slot] = -1;
					g_campaign_respawn_tick[slot] = -1;
					g_campaign_weapon_choices[slot] = Yelo::datum_index::null;
				}
				g_bot_effect_reported = 0;
				g_local_overwrite_reported = 0;
				g_bot_removal_reported = 0;
				g_bot_roster_hidden = false;
				for(int32 slot = 0; slot < static_cast<int32>(Yelo::Enums::k_network_game_maximum_player_count); slot++)
					g_hidden_bot_valid[slot] = false;
			}

			/* CE 1.10 network_game_add_player: EAX = network player, the game
			   pointer is one stack argument, and AL is the result. */
			static bool NetworkGameAddPlayer(Yelo::Networking::s_network_game* game,
				Yelo::Networking::s_network_game_player* player)
			{
				bool added = false;
				__asm
				{
					mov		eax, player
					push	game
					mov		ecx, 4E1930h
					call	ecx
					add		esp, 4
					mov		added, al
				}
				return added;
			}
			/* CE 1.10 update_server_add_player: EAX = player handle, no stack
			   arguments. It allocates and initializes the 0x64-byte queue. */
			static void UpdateServerAddPlayer(Yelo::uint32 player_handle)
			{
				__asm
				{
					mov		eax, player_handle
					mov		ecx, 475870h
					call	ecx
				}
			}

			/*
			 * The team a bot player gets, replicating what the engine's
			 * game_engine_player_added does for a player added mid-game
			 * (the retail add path calls it; this module's direct add
			 * bypasses it, and player_new's default team 1 left every bot
			 * on the same team, so game_team_is_enemy said bot-vs-bot was
			 * friendly: the killfeed showed "X was betrayed by Y" and
			 * slayer scored -1 per kill):
			 *
			 *  - free for all: NONE. A team outside 0..1 (the own slot,
			 *    2..15) is not a retail team value, and NONE is enemy of
			 *    every team for game_team_is_enemy (the friendly bitvector
			 *    only has the 0..9 diagonal), so any kill scores +1 and no
			 *    kill is a betrayal;
			 *  - team game: the OpenCE.Bots Teams setting - "even" balances
			 *    like the engine's add path does (counting the roster per
			 *    team), "against" (bot_team red/blue) puts the bots on the
			 *    team the human player is not on.
			 */
			static int32 BotTeamForSlot(int32 absolute_player_index)
			{
				auto* server = Yelo::Networking::NetworkGameServer();
				if(!server || !server->game.game_variant.universal_variant.teams)
				{
					/* free for all: each bot on a team of its own, inside the
					   engine's friendly bitvector (0..9). NONE for every bot
					   makes them friendly to each other (NONE vs NONE), which
					   came out as "was betrayed by" and -1 points. */
					if(absolute_player_index < 0)
						return 0;
					return absolute_player_index;
				}

				const auto& teams_setting = c_settings_bots::Instance().Get().m_teams.GetConst();
				if(_stricmp(teams_setting.c_str(), "against") == 0)
				{
					/* the team the human is not on (in a listen server the
					   host is the only human player) */
					auto& players = Yelo::Players::Players();
					for(int32 index = 0; index < players.Header.max_datum; index++)
					{
						const auto& player = players.Datums()[index];
						if(player.GetHeader() != 0 && player.local_player_index != -1)
							return player.team_index == 0 ? 1 : 0;
					}
					return 1;
				}

				/* "even": the smaller team, as network_game_server_add_
				   player_to_game does when it assigns a joining player */
				int32 count[2] = { 0, 0 };
				for(int32 slot = 0; slot < static_cast<int32>(Yelo::Enums::k_network_game_maximum_player_count); slot++)
				{
					const auto& entry = server->game.players[slot];
					if(entry.machine_index != -1 && entry.team_index >= 0 && entry.team_index < 2)
						count[entry.team_index]++;
				}
				return count[1] < count[0] ? 1 : 0;
			}

			static bool CreateBotPlayer(int32 bot_index)
			{
				auto& players = Yelo::Players::Players();
				Yelo::Networking::s_network_game_server* server = Yelo::Networking::NetworkGameServer();
				/* campaign: the bots are local players with no roster slot;
				   the multiplayer roster limits (MAX PLAYERS = 1, the roster
				   full check and network_game_add_player) do not apply */
				const bool campaign = IsCampaignMap();

				/* Never overwrite maximum_players (the host's MAX PLAYERS):
				   the engine sizes the roster/queue arrays from it at START
				   GAME. The bot count is already capped to
				   maximum_players - 1 (MaximumAllowedBots); refuse to add a
				   bot when the roster is full so no slot index at or past
				   maximum_players is ever written. */
				if(!campaign && server &&
					server->game.player_count >= server->game.maximum_players)
				{
					Yelo::blam::console_response_printf(false,
						"OpenCE bots: roster full (players %d of max %d), bot %d not created",
						static_cast<int>(server->game.player_count),
						static_cast<int>(server->game.maximum_players),
						bot_index);
					return false;
				}

				Yelo::Networking::s_network_game_player bot = {};
				struct opence_network_player bot_description;
				bots_network_player(bot_index, &bot_description);
				/* never take a machine that belongs to a real remote client */
				if(MachineIsRemote(bot_description.machine_index))
				{
					Yelo::blam::console_response_printf(false,
						"OpenCE bots: machine %d belongs to a remote client, bot %d not created",
						static_cast<int>(bot_description.machine_index), bot_index);
					return false;
				}
				for(int32 character = 0; character < 12; character++)
					bot.name[character] = bot_description.name[character];
				/* a retail-valid palette index (the wire/message code expects
				   the same small range a real player gets; bot_index up to 14
				   was out of palette and could corrupt the add_player
				   message's bitstream, making the client's msg 23 handler
				   fail and close with "The game has closed down.") */
				bot.primary_color_index = static_cast<int16>(bot_index % 6);
				bot.icon_index = bot_description.icon_index;
				bot.machine_index = static_cast<Yelo::sbyte>(bot_description.machine_index);
				/* the roster add (0x4E1930) rejects a controller index outside
				   0..0 (0x4E1968-0x4E1976), so it must stay 0 here; the bot is
				   still not a local player: local_player_index is NONE below */
				bot.controller_index = 0;
				bot.team_index = 1;	/* placeholder; BotTeamForSlot sets the real team (NONE in FFA) once the add assigns the roster slot */
				bot.player_list_index = -1;
				/* Reserve the bot's roster slot at its machine index (2..15;
				   machine 1 is left free for the first human client). The
				   roster slot is also the player datum slot, which is the
				   index of the bot's relayed s_player_action: keeping the
				   slot stable is what lets the client create its datum at
				   the same index from the add message. */
				if(!campaign && server && bot_description.machine_index >= 0 &&
					bot_description.machine_index < static_cast<int32>(Yelo::Enums::k_network_game_maximum_player_count) &&
					server->game.players[bot_description.machine_index].player_list_index == -1)
				{
					bot.player_list_index = static_cast<Yelo::sbyte>(bot_description.machine_index);
				}

				/* a listen server also needs the roster slot: it is what the
				   lobby, the scores and the normal add-player path use */
				if(!campaign && server && !NetworkGameAddPlayer(&server->game, &bot))
				{
					Yelo::blam::console_response_printf(false,
						"OpenCE bots: network_game_add_player failed for bot %d (machine %d, max players %d, players %d)",
						bot_index,
						static_cast<int>(bot.machine_index),
						static_cast<int>(server->game.maximum_players),
						static_cast<int>(server->game.player_count));
					return false;
				}

				/* the team the engine's game_engine_player_added would give
				   a player added mid-game, patched into the roster slot the
				   add just took (the copy inside network_game_add_player
				   went in with the placeholder team): without this every
				   bot stayed on player_new's default team and same-team
				   kills counted as betrayals with negative score */
				if(!campaign && server && bot.player_list_index >= 0 &&
					bot.player_list_index < static_cast<int32>(Yelo::Enums::k_network_game_maximum_player_count))
				{
					const int32 team = BotTeamForSlot(bot.player_list_index);
					bot.team_index = static_cast<Yelo::sbyte>(team);
					server->game.players[bot.player_list_index].team_index =
						static_cast<Yelo::sbyte>(team);
				}

				/*
			 * Fase 3 (red): on a listen server in game, announce the bot to
			 * the remote clients FIRST, exactly as the engine does when a
			 * human joins mid-game (0x4DD270 -> 0x4E1CC0). 0x4E1CC0 runs
			 * player_new (0x476340), which creates the player datum
			 * (datum_new_at_index at the roster slot, 0x4D3830, when
			 * 0x4E1110 validates the player) and broadcasts
			 * _message_server_add_player_ingame (23) via 0x4ED510.
			 * The datum must NOT be pre-created at that slot: 0x4D3830
			 * returns -1 on an occupied slot, player_new would fail and
			 * 0x4E1CC0 would return 0 WITHOUT broadcasting - the remote
			 * clients would never register the bot (no Tab entry, no
			 * player datum, the actions of its slot in server_game_update
			 * ignored: frozen bipeds, though object_new still shows them).
			 */
			const bool may_announce = server && Net::ServerIngame() &&
				bot.player_list_index >= 0 &&
				bot.player_list_index < static_cast<int32>(Yelo::Enums::k_network_game_maximum_player_count);
			bool announced = false;
			if(may_announce)
				announced = Net::BroadcastAddPlayerIngame(&server->game.players[bot.player_list_index]);

			if(announced)
			{
				TraceFile(true,
					"[NET] add_player_ingame (23) broadcast for bot %d (roster slot %d, machine %d) -> remote clients",
					bot_index,
					static_cast<int>(bot.player_list_index),
					static_cast<int>(bot.machine_index));
				Yelo::blam::console_response_printf(false,
					"OpenCE bots: bot %d announced to remote clients (add_player_ingame, slot %d, machine %d)",
					bot_index,
					static_cast<int>(bot.player_list_index),
					static_cast<int>(bot.machine_index));
			}
			else if(may_announce)
			{
				TraceFile(true,
					"[NET] add_player_ingame (23) broadcast FAILED for bot %d (slot %d, machine %d) - local only",
					bot_index,
					static_cast<int>(bot.player_list_index),
					static_cast<int>(bot.machine_index));
				Yelo::blam::console_response_printf(false,
					"OpenCE bots: WARNING add_player_ingame broadcast failed for bot %d (slot %d) - bot is local only",
					bot_index,
					static_cast<int>(bot.player_list_index));
			}

			/*
			 * The player datum: when the broadcast ran, player_new created
			 * it (and registered machine_to_player_table[machine][0]); find
			 * it by machine index (salt-proof). Otherwise create it here
			 * (pure local game, or the broadcast failed).
			 */
			Yelo::datum_index new_index;
			if(announced)
			{
				for(int32 index = 0; index < players.Header.max_datum; index++)
				{
					const auto& player_datum = players.Datums()[index];
					if(player_datum.GetHeader() != 0 &&
						player_datum.network_player.machine_index == bot.machine_index)
					{
						new_index = Yelo::datum_index::Create(index, player_datum.GetHeader());
						break;
					}
				}
			}
			if(new_index.IsNull())
			{
				if(campaign)
				{
					/* campaign: the bot gets its own player_datum in slot
					   1..15 (never slot 0, the human's) at its machine index,
					   so bots.c / player_control drive it exactly like a
					   multiplayer bot */
					if(bot_description.machine_index <= 0 ||
						bot_description.machine_index >= static_cast<int32>(Yelo::Enums::k_network_game_maximum_player_count))
						return false;

					const Yelo::datum_index requested = Yelo::datum_index::Create(
						static_cast<Yelo::datum_index::index_t>(bot_description.machine_index),
						players.Header.next_datum.salt);
					new_index = Yelo::blam::datum_new_at_index(&players.Header, requested);
				}
				else if(server)
				{
					const Yelo::datum_index requested = Yelo::datum_index::Create(
						bot.player_list_index, players.Header.next_datum.salt);
					new_index = Yelo::blam::datum_new_at_index(&players.Header, requested);
				}
				else
				{
					new_index = Yelo::blam::datum_new(&players.Header);
				}
			}
			if(new_index.IsNull())
			{
				Yelo::blam::console_response_printf(false,
					"OpenCE bots: datum_new failed for bot %d (machine %d, max datums %d)",
					bot_index,
					static_cast<int>(bot.machine_index),
					static_cast<int>(players.Header.max_datum));
				return false;
			}

				auto* player = players[new_index];
				if(!player)
				{
					Yelo::blam::console_response_printf(false,
						"OpenCE bots: the player datum of bot %d is null", bot_index);
					return false;
				}

				/* the fields player_new initializes, without relying on an
				   unexported engine function address */
				player->local_player_index = -1; /* not a human/controller player */
				player->slave_unit_index = Yelo::datum_index::null;
				player->last_slave_unit_index = Yelo::datum_index::null;
				player->cluster_index = -1;
				player->auto_aim_target = Yelo::datum_index::null;
				player->speed = 1.0f;
				player->team_index = static_cast<int32>(bot.team_index);	/* set by BotTeamForSlot above */
				/* the fields initialize_player_multiplayer_data sets to NONE
				   (game_engine_player_added), which datum_new's zeroing
				   leaves at 0, not at NONE (-1) */
				player->source_teleporter_netgame_index = -1;
				player->engine_state_messsage.message_index = -1;
				player->engine_state_messsage.message_player_index = Yelo::datum_index::null;
				player->nearest_object_action_result.action_object_index = Yelo::datum_index::null;
				player->nearest_object_action_result.action_result = 0;
				player->quit_game_tick = -1;
				player->quit_out_of_game = false;
				player->network_player = bot;
				if(!server || campaign)
					player->network_player.player_list_index = static_cast<Yelo::sbyte>(new_index.index);

				for(int32 character = 0; character < 12; character++)
					player->display_name[character] = bot.name[character];

				/* machine_to_player_table[machine][local player slot]; the
				   table is CE's (16 machines), so a machine index outside it
				   is never written (a bot whose bots.c session is larger
				   than CE's would otherwise write past the table) */
				Yelo::datum_index* machine_table = Yelo::Players::MachineToPlayerTable();
				if(!campaign && machine_table && bot.machine_index >= 0 &&
					bot.machine_index < Yelo::Enums::k_multiplayer_maximum_players)
				{
					machine_table[bot.machine_index * Yelo::Enums::k_maximum_number_of_local_players] = new_index;
				}

				const Yelo::GameEngine::game_engine_definition* engine = Yelo::GameEngine::Current();
				if(!campaign && engine && engine->player_added)
					engine->player_added(new_index);

				/* players created mid-map need the same input queues the
				   normal add-player path creates */
				auto* client_globals = Yelo::Networking::UpdateClientGlobals();
				if(client_globals && client_globals->initialized && client_globals->queue_data)
					Yelo::blam::datum_new_at_index(&client_globals->queue_data->Header, new_index);
				if(server && !campaign)
					UpdateServerAddPlayer(new_index.handle);

				Yelo::blam::console_response_printf(false,
					"OpenCE bots: bot %d created (player %d, machine %d, roster slot %d, team %d)",
					bot_index,
					static_cast<int>(new_index.index),
					static_cast<int>(bot.machine_index),
					static_cast<int>(bot.player_list_index),
					static_cast<int>(bot.team_index));

				/* the bot's machine needs its slot in the server's client
				   machine table, or the engine's lookups by machine index
				   (the score path at 0x4E6CC0, among others) find nothing and
				   dereference null (a campaign game has no such table use) */
				if(!campaign)
					EnsureBotMachine(bot.machine_index);

				/* (the remote announcement already ran above, before the
				   datum existed, so 0x4E1CC0 could create it via player_new
				   and broadcast msg 23 instead of failing on the occupied
				   roster slot) */

				/*
				 * Register what this module created: from now on the
				 * machine slot and the roster slot are unambiguously bots.
				 * A remote human that lands on a machine in 1..15 is
				 * never mistaken for a bot, because IsBotPlayer requires
				 * these flags.
				 */
				if(bot.machine_index >= 0 &&
					bot.machine_index < static_cast<int32>(Yelo::Enums::k_maximum_network_machine_count))
					g_bot_machine_slots[bot.machine_index] = true;
				if(bot.player_list_index >= 0 &&
					bot.player_list_index < static_cast<int32>(Yelo::Enums::k_network_game_maximum_player_count))
					g_bot_player_slots[bot.player_list_index] = true;
				/* campaign: the "roster slot" IS the player datum index, and
				   IsBotPlayer checks it against this registry; without this
				   entry every campaign bot read as "not a bot" and was
				   skipped by CountBotPlayers and by the spawn pass */
				if(campaign && new_index.index >= 0 &&
					new_index.index < static_cast<int32>(Yelo::Enums::k_network_game_maximum_player_count))
					g_bot_player_slots[new_index.index] = true;

				return true;
			}

			/* the bots are created once a second at most: the creation can
			   fail (and says why), and the game's update runs every frame */

			static void EnsureBotPlayers()
			{
				/* campaign goes straight to its own lifecycle: no network
				   guard, no roster, no MayAct() */
				if(IsCampaignMap())
				{
					{
						static DWORD last_time = 0;
						const DWORD wall = GetTickCount();
						if(last_time == 0 || wall - last_time >= 1000)
						{
							last_time = wall;
							CampaignLog("[CAMPAIGN] EnsureBotPlayers -> EnsureCampaignBots (wanted %d bots %d in_progress %d MayAct %d)",
								WantedBotCount(), BotCount(),
								Yelo::blam::game_in_progress() ? 1 : 0, MayAct() ? 1 : 0);
						}
					}
					EnsureCampaignBots();
					return;
				}

				if(!MayAct())
					return;

				/* never create/announce bot players from the menu or the
				   pregame lobby: server->game is not sized for this game yet */
				if(!MayTouchNetwork())
					return;

				/* the machine slots are re-asserted even when the wanted
				   count is already there: the engine may clear them */
				EnsureBotMachines();

				/* do not add a bot while the roster entries are hidden for a
				   joining machine: network_game_add_player would reuse one of
				   the hidden slots and the restore would overwrite it */
				if(g_bot_roster_hidden)
					return;

				/* §158Y: no bots during the deferred revert purge */
				if(g_campaign_purge_pending)
					return;

				const int32 wanted = WantedBotCount();
				int32 current = CountBotPlayers();

				/* a lowered count (or bot_count/bot_remove) takes the extras
				   away: their unit, datum, roster entry and machine */
				while(current > wanted)
				{
					if(!RemoveOneBot(false))
						break;
					current--;
				}

				if(current >= wanted)
					return;

				const long tick = Yelo::blam::game_time_get();
				if(g_last_create_tick == tick)
					return;
				g_last_create_tick = tick;

				/* free bot machines are taken from the FRONT (1 up), so the
				   bot's machine index always equals the array position of
				   its client_machines slot and future remote clients (which
				   get the next free position) never share a machine index
				   with a bot: see FindFreeBotMachine */
				while(current < wanted)
				{
					const int32 machine_index = FindFreeBotMachine();
					if(machine_index < 0)
						break;	/* no free bot machine left (remote clients took the rest) */

					const int32 bot_index = machine_index - FirstBotMachine();
					if(bot_index < 0 || bot_index >= k_maximum_bots)
						break;

					if(!CreateBotPlayer(bot_index))
						break;	/* CreateBotPlayer already said why */
					current++;
				}
			}

			/* ------------------------------------------------------------------ */
			/* the live bot management (menu / console)                           */
			/* ------------------------------------------------------------------ */

			/* how many bots are registered right now (their live player
			   datums, not roster slots: a campaign bot has no roster slot,
			   so counting slots left the F6/F8 counter stuck at 0) */
			int32 BotCount()
			{
				return CountBotPlayers();
			}

			/* removes the bot with the highest machine index (the last one
			   added): its biped, its queue, its roster entry, its player
			   datum and its machine, in that order, so nothing points at a
			   datum that no longer exists */
			static bool RemoveOneBot(bool adjust_setting)
			{
				/* campaign: the bots are plain units in g_campaign_bot_units
				   (no player datum). 159W: the UI/render thread only lowers the
				   wanted count here; EnsureCampaignBots deletes the surplus in
				   the engine's logical tick (one bot per tick), never from the
				   F8/EndScene callback (deleting there faulted at 0x4F9F7A). */
				if(IsCampaignMap())
				{
					for(int32 slot = k_maximum_bots - 1; slot >= 0; slot--)
					{
						if(g_campaign_bot_units[slot].IsNull())
							continue;

						if(adjust_setting)
						{
							const int32 count = c_settings_bots::Instance().Get().m_count.GetConst();
							if(count > 0)
								c_settings_bots::Instance().Get().m_count = count - 1;
						}

						CampaignLog("[CAMPAIGN] removal of bot %d (unit 0x%08X) queued for the next logic tick",
							slot, g_campaign_bot_units[slot].handle);
						return true;
					}
					return false;
				}

				auto& players = Yelo::Players::Players();
				auto* server = Yelo::Networking::NetworkGameServer();

				int32 chosen = -1;
				int32 chosen_machine = -1;
				int32 chosen_slot = -1;

				for(int32 index = 0; index < players.Header.max_datum; index++)
				{
					const auto& player = players.Datums()[index];
					if(player.GetHeader() == 0 || !IsBotPlayer(player))
						continue;

					if(player.network_player.machine_index > chosen_machine)
					{
						chosen = index;
						chosen_machine = player.network_player.machine_index;
						chosen_slot = player.network_player.player_list_index;
					}
				}

				if(chosen < 0)
					return false;

				/* campaign: the removed bot's registered unit slot goes too */
				{
					const int32 campaign_slot = chosen_machine - FirstBotMachine();
					if(campaign_slot >= 0 && campaign_slot < k_maximum_bots)
					{
						g_campaign_bot_units[campaign_slot] = Yelo::datum_index::null;
						g_campaign_spawn_tick[campaign_slot] = -1;
					}
				}

				{
					auto& player = players.Datums()[chosen];
					const Yelo::datum_index unit = player.slave_unit_index;

					/* the biped goes first (its deletion is what the clients
					   see); no kill credit, it is not a death. §159A: its
					   weapons are deleted first, never orphaned. */
					if(!unit.IsNull())
						SafeDeleteBotUnit(unit);
					player.slave_unit_index = Yelo::datum_index::null;

					/* the roster slot (by its machine), its queue and count */
					if(server)
					{
						for(int32 slot = 0;
							slot < static_cast<int32>(Yelo::Enums::k_network_game_maximum_player_count);
							slot++)
						{
							auto& entry = server->game.players[slot];
							if(entry.machine_index != chosen_machine)
								continue;
							if(slot < static_cast<int32>(Yelo::Enums::k_network_game_maximum_player_count) &&
								g_bot_player_slots[slot])
								g_bot_player_slots[slot] = false;

							entry.machine_index = -1;
							entry.controller_index = -1;
							entry.team_index = -1;
							entry.player_list_index = -1;
							entry.name[0] = 0;
							if(server->game.player_count > 0)
								server->game.player_count--;
							break;
						}
					}

					if(chosen_slot >= 0 &&
						chosen_slot < static_cast<int32>(Yelo::Enums::k_network_game_maximum_player_count))
						Net::ClearQueueAtIndex(chosen_slot);

					{
						const Yelo::datum_index handle = Yelo::datum_index::Create(
							static_cast<Yelo::datum_index::index_t>(chosen), player.GetHeader());

						Yelo::blam::datum_delete(&players.Header, handle);
					}
				}

				if(g_bot_player_slots[chosen_slot])
					g_bot_player_slots[chosen_slot] = false;

				/* its machine slot and machine_to_player entry */
				if(chosen_machine >= 0)
				{
					auto* table = Yelo::Players::MachineToPlayerTable();
					if(table)
						table[chosen_machine * Yelo::Enums::k_maximum_number_of_local_players] =
							Yelo::datum_index::null;

					g_bot_machine_slots[chosen_machine] = false;

					if(server)
					{
						if(auto* slot = server->GetClient(chosen_machine))
						{
							slot->machine_index = -1;
							slot->flags = 0;
							slot->has_players = false;
							slot->connection = nullptr;
						}
					}
				}

				if(adjust_setting)
				{
					const int32 count = c_settings_bots::Instance().Get().m_count.GetConst();

					if(count > 0)
						c_settings_bots::Instance().Get().m_count = count - 1;
				}

				TraceFile(true, "bot removed: player %d machine %d slot %d (bots now %d)",
					chosen, chosen_machine, chosen_slot, BotCount());
				Yelo::blam::console_response_printf(false,
					"OpenCE bots: bot removed (machine %d), %d left", chosen_machine, BotCount());

				return true;
			}

			void API_FUNC RemoveBots(int32 count)
			{
				if(count < 0)
					count = 0;

				for(int32 index = 0; index < count; index++)
					if(!RemoveOneBot(false))
						break;
			}

			/* ------------------------------------------------------------------ */
			/* the F8 menu's side (opence_bots_menu.cpp asks these)                */
			/* ------------------------------------------------------------------ */

			namespace MenuHost
			{
				static void ForgeRegisterUnit(Yelo::datum_index unit, bool ally, int32 team);

				int BotCount()
				{
					/* the panel shows the requested count (what F6 / the
					   arrow is raising), not only the ones already alive:
					   with a campaign spawn that can take a tick, showing
					   the live count made the number look stuck at 0 */
					return static_cast<int>(WantedBotCount());
				}

				bool IsCampaign()
				{
					return IsCampaignMap();
				}

				void SetBotCount(int count)
				{
					Yelo::OpenCE::Bots::SetBotCount(count);
				}

				int SkillIndex()
				{
					const std::string& skill =
						c_settings_bots::Instance().Get().m_skill.GetConst();

					if(skill == "easy")		return 0;
					if(skill == "heroic")	return 2;
					if(skill == "legendary")return 3;
					return 1;
				}

				void SetSkillIndex(int index)
				{
					static const char* names[4] = { "easy", "normal", "heroic", "legendary" };

					if(index < 0) index = 0;
					if(index > 3) index = 3;
					c_settings_bots::Instance().SetSkill(names[index]);
				}

				const char* SkillName()
				{
					return c_settings_bots::Instance().Get().m_skill.GetConst().c_str();
				}

				int TeamsIndex()
				{
					const std::string& teams =
						c_settings_bots::Instance().Get().m_teams.GetConst();

					if(teams == "red")		return 1;
					if(teams == "blue")		return 2;
					if(teams == "ffa")		return 3;
					return 0;	/* balance */
				}

				void SetTeamsIndex(int index)
				{
					static const char* names[4] = { "balance", "red", "blue", "ffa" };

					if(index < 0) index = 0;
					if(index > 3) index = 3;
					c_settings_bots::Instance().SetTeams(names[index]);
				}

				const char* TeamsName()
				{
					auto* server = Yelo::Networking::NetworkGameServer();

					/* a free for all has no team to choose: say so */
					if(server && !server->game.game_variant.universal_variant.teams)
						return "FFA (game)";

					static const char* display[4] = { "Balanced", "Team 0", "Team 1", "FFA" };
					return display[TeamsIndex()];
				}

				/* ------------------- §143 Forge & AI Director ---------------- */
				/* §158: five dynamic categories read from the loaded map */
				static const Yelo::tag k_forge_groups[5] = {
					'scen', 'vehi', 'weap', 'eqip', 'bipd'
				};

				static Yelo::datum_index ForgeTagAt(int category, int index)
				{
					/* §158B: never iterate the tag table while the map is
					   still loading (the tag index is being built) */
					if(category < 0 || category > 4 || index < 0 ||
					   !Map::IsMapLoaded())
						return Yelo::datum_index::null;
					Yelo::TagGroups::s_tag_iterator iterator;
					Yelo::blam::tag_iterator_new(iterator, k_forge_groups[category]);
					int n = 0;
					for(;;)
					{
						const Yelo::datum_index tag = Yelo::blam::tag_iterator_next(iterator);
						if(tag.IsNull())
							return Yelo::datum_index::null;
						if(n++ == index)
							return tag;
					}
				}

				static const Yelo::Objects::s_unit_datum* ForgeHumanUnit()
				{
					int32 index = -1;
					const Yelo::Players::s_player_datum* player = LocalPlayer(&index);
					if(!player || player->slave_unit_index.IsNull())
						return nullptr;
					return Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(
					    player->slave_unit_index);
				}

				int CampaignAiMode()
				{
					return g_campaign_ai_mode;
				}

				void SetCampaignAiMode(int mode)
				{
					if(mode < 0) mode = 0;
					if(mode > 2) mode = 2;
					g_campaign_ai_mode = mode;
					for(int32 s = 0; s < k_maximum_bots; s++)
					{
						g_bot_has_claim[s] = false;
						g_bot_flank[s] = (s & 1) ? 1.0f : -1.0f;
					}
					CampaignLog("[CAMPAIGN] AI mode -> %s", CampaignAiModeName());
				}

				const char* CampaignAiModeName()
				{
					static const char* names[3] = {
						"Hybrid FirePos+Mind", "Native FirePos", "BotMind Free"
					};
					return names[g_campaign_ai_mode < 0 ? 0 :
					             (g_campaign_ai_mode > 2 ? 2 : g_campaign_ai_mode)];
				}

				/* §157: respawn delay and loadout, both F8-only settings */
				int RespawnTimeIndex() { return g_campaign_respawn_index; }
				void SetRespawnTimeIndex(int index)
				{
					if(index < 0) index = 3;
					if(index > 3) index = 0;
					g_campaign_respawn_index = index;
					CampaignLog("[CAMPAIGN] respawn time -> %d", index);
				}
				const char* RespawnTimeName()
				{
					static const char* names[] = {
						"Instant (30t / 1s)", "Normal (90t / 3s)",
						"Tactical (240t / 8s)", "No Respawn" };
					return names[g_campaign_respawn_index < 0 ? 0 :
					             (g_campaign_respawn_index > 3 ? 3 : g_campaign_respawn_index)];
				}

				int LoadoutIndex() { return g_campaign_loadout_index; }
				void SetLoadoutIndex(int index)
				{
					if(index < 0) index = 4;
					if(index > 4) index = 0;
					g_campaign_loadout_index = index;
					CampaignLog("[CAMPAIGN] loadout -> %d", index);
				}
				const char* LoadoutName()
				{
					static const char* names[] = {
						"Auto (Balanced)", "Spartan UNSC", "Spartan Heavy",
						"Elite Covenant", "Heavy Grunt (Fuel Rod)" };
					return names[g_campaign_loadout_index < 0 ? 0 :
					             (g_campaign_loadout_index > 4 ? 4 : g_campaign_loadout_index)];
				}

				/* Re-arm the bots that are already alive: no biped is deleted
				   and no checkpoint is touched (the class itself applies on
				   the next spawn/respawn). */
				void ApplyLoadoutNow()
				{
					Yelo::datum_index human_unit_index = Yelo::datum_index::null;
					auto& players = Yelo::Players::Players();
					for(int32 i = 0; i < players.Header.max_datum; i++)
					{
						const auto& player = players.Datums()[i];
						if(player.GetHeader() && player.local_player_index >= 0)
						{
							human_unit_index = player.slave_unit_index;
							break;
						}
					}
					auto* human = Yelo::blam::object_get_and_verify_type<
						Yelo::Objects::s_unit_datum>(human_unit_index);

					int rearmed = 0;
					for(int32 slot = 0; slot < k_maximum_bots; slot++)
					{
						const Yelo::datum_index handle = g_campaign_bot_units[slot];
						if(handle.IsNull())
							continue;
						auto* unit = Yelo::blam::object_get_and_verify_type<
							Yelo::Objects::s_unit_datum>(handle);
						if(!unit)
							continue;

						for(int32 w = 0; w < Yelo::Enums::k_maximum_weapons_per_unit; w++)
						{
							if(unit->unit.weapon_object_indices[w].IsNull())
								continue;
							/* §159C: detach natively before deleting (the engine
							   unlinks the child from the unit's chain) */
							Yelo::blam::object_detach(unit->unit.weapon_object_indices[w]);
							Yelo::blam::object_delete(unit->unit.weapon_object_indices[w]);
							unit->unit.weapon_object_indices[w] = Yelo::datum_index::null;
						}
						const bool human_only = g_campaign_loadout_index == 1 ||
						                        g_campaign_loadout_index == 2;
						const Yelo::datum_index weapon = ChooseCampaignWeapon(slot, human, human_only);
						if(GiveWeaponToUnit(handle, weapon, unit->object.player_index,
						                    unit->object.owner_team))
							rearmed++;
					}
					CampaignLog("[CAMPAIGN] Apply Loadout Now: rearmed %d bots (%s)",
						rearmed, LoadoutName());
				}

				bool ForgeActive()
				{
					return g_forge_active;
				}

				void SetForgeActive(bool active)
				{
					g_forge_active = active;
					/* freeze the map's native actors through their script
					   function, and our bots through g_forge_active */
					Yelo::blam::console_process_command(4, active ? "ai_enable 0" : "ai_enable 1");
					CampaignLog("[FORGE] Forge Mode %s", active ? "ON" : "OFF");
				}

				int ForgeCategoryCount()
				{
					return 5;
				}

				int ForgeItemCount(int category)
				{
					/* §158B: lazy - the palette is only read once the map is
					   loaded and the F6 menu asks for it */
					if(category < 0 || category > 4 || !Map::IsMapLoaded())
						return 0;
					Yelo::TagGroups::s_tag_iterator iterator;
					Yelo::blam::tag_iterator_new(iterator, k_forge_groups[category]);
					int n = 0;
					for(;;)
					{
						const Yelo::datum_index tag = Yelo::blam::tag_iterator_next(iterator);
						if(tag.IsNull())
							return n;
						n++;
					}
				}

				const char* ForgeItemName(int category, int index)
				{
					static char name[128];
					const Yelo::datum_index tag = ForgeTagAt(category, index);
					const char* path = tag.IsNull() ? nullptr : Yelo::blam::tag_get_name(tag);
					strcpy_s(name, path ? path : "(none)");
					return name;
				}

				bool ForgeSpawn(int category, int index)
				{
					const Yelo::datum_index tag = ForgeTagAt(category, index);
					const Yelo::Objects::s_unit_datum* human = ForgeHumanUnit();
					if(tag.IsNull() || !human)
						return false;
					const Yelo::real_vector3d& fwd = human->object.forward;
					float length = std::sqrt(fwd.i*fwd.i + fwd.j*fwd.j);
					if(length < 0.001f) length = 1.0f;
					const float fx = fwd.i / length, fy = fwd.j / length;
					Yelo::real_point3d point;
					point.x = human->object.position.x + fx * 4.0f;
					point.y = human->object.position.y + fy * 4.0f;
					point.z = human->object.position.z + 0.35f;
					const float from[3] = { human->object.position.x, human->object.position.y,
					                        human->object.position.z + 0.6f };
					const float to[3] = { point.x, point.y, point.z };
					const float ground[3] = { point.x, point.y, point.z - 2.0f };
					if(!opence_bots_segment_clear(from, to,
					    LocalPlayer(nullptr) ? LocalPlayer(nullptr)->slave_unit_index.index : -1, -1, -1))
						return false;
					if(opence_bots_segment_clear(to, ground,
					    LocalPlayer(nullptr) ? LocalPlayer(nullptr)->slave_unit_index.index : -1, -1, -1))
						return false;   /* no floor under the point */
					Yelo::Objects::s_object_placement_data placement;
					memset(&placement, 0, sizeof(placement));
					Yelo::blam::object_placement_data_new(placement, tag, Yelo::datum_index::null);
					placement.position = point;
					placement.forward = human->object.forward;
					placement.up = human->object.up;
					const Yelo::datum_index spawned = Yelo::blam::object_new(placement);
					if(!spawned.IsNull())
					{
						/* §158: make the piece visible to opence.forge_list()
						   and to the Lua store (Sledmine yaw convention) */
						const float yaw_deg = -std::atan2(fwd.j, fwd.i) * 57.2957795f;
						LuaBridge::ForgeRegister(spawned.handle, ForgeItemName(category, index),
						                         point.x, point.y, point.z,
						                         yaw_deg, 0.0f, 0.0f);
					}
					CampaignLog("[FORGE] spawned '%s' -> 0x%08X",
					            ForgeItemName(category, index), spawned.handle);
					return !spawned.IsNull();
				}

				bool ForgeGrabAimed()
				{
					/* no grabbed object: take the nearest one in front */
					const Yelo::Objects::s_unit_datum* human = ForgeHumanUnit();
					if(!human)
						return false;
					if(!g_forge_grab.IsNull())
					{
						auto* object = Yelo::blam::object_get_and_verify_type<
						    Yelo::Objects::s_object_datum>(g_forge_grab);
						if(!object)
						{
							g_forge_grab = Yelo::datum_index::null;
							return false;
						}
						const Yelo::real_vector3d& fwd = human->object.forward;
						float len = std::sqrt(fwd.i*fwd.i + fwd.j*fwd.j);
						if(len < 0.001f) len = 1.0f;
						Yelo::real_point3d point;
						point.x = human->object.position.x + fwd.i / len * 5.0f;
						point.y = human->object.position.y + fwd.j / len * 5.0f;
						point.z = human->object.position.z + 0.5f;
						Yelo::blam::object_set_position(g_forge_grab, &point);
						/* §158: keep the store/budget and the BSP graph in sync */
						LuaBridge::ForgeMoveHandle(g_forge_grab.handle,
						                           point.x, point.y, point.z);
						g_forge_grab = Yelo::datum_index::null;
						return true;
					}
					g_forge_grab = Yelo::datum_index::null;
					auto& headers = Yelo::Objects::ObjectHeader();
					for(int32 i = 0; i < headers.Header.max_datum; i++)
					{
						auto& header = headers.Datums()[i];
						if(!header.GetHeader())
							continue;
						const Yelo::datum_index index = Yelo::datum_index::Create(
						    static_cast<int16>(i), static_cast<int16>(header.GetHeader()));
						auto* object = Yelo::blam::object_get_and_verify_type<
						    Yelo::Objects::s_unit_datum>(index);
						if(!object)
							continue;
						const float dx = object->object.position.x - human->object.position.x;
						const float dy = object->object.position.y - human->object.position.y;
						const float dz = object->object.position.z - human->object.position.z;
						const float dist = std::sqrt(dx*dx + dy*dy + dz*dz);
						const float ahead = dx * human->object.forward.i +
						                    dy * human->object.forward.j +
						                    dz * human->object.forward.k;
						if(dist < 6.0f && ahead > 0.0f)
						{
							g_forge_grab = index;
							CampaignLog("[FORGE] grabbed object index %d", i);
							return true;
						}
					}
					return false;
				}

				bool ForgeDeleteAimed()
				{
					if(g_forge_grab.IsNull())
						ForgeGrabAimed();
					if(g_forge_grab.IsNull())
						return false;
					/* §158: unregister the piece as well; fall back to a raw
					   delete for native AI units that are not Forge pieces */
					if(!LuaBridge::ForgeDeleteHandle(g_forge_grab.handle))
						Yelo::blam::object_delete(g_forge_grab);
					CampaignLog("[FORGE] deleted aimed object");
					g_forge_grab = Yelo::datum_index::null;
					return true;
				}

				static bool ForgeIsOurUnit(Yelo::datum_index unit)
				{
					int32 human_index = -1;
					const Yelo::Players::s_player_datum* human_player = LocalPlayer(&human_index);
					if(human_player && unit == human_player->slave_unit_index)
						return true;
					for(int32 s = 0; s < k_maximum_bots; s++)
						if(g_campaign_bot_units[s] == unit)
							return true;
					return false;
				}

				bool ForgeDuplicateAI()
				{
					int32 created = 0;
					auto& headers = Yelo::Objects::ObjectHeader();
					for(int32 i = 0; i < headers.Header.max_datum; i++)
					{
						auto& header = headers.Datums()[i];
						if(!header.GetHeader())
							continue;
						const Yelo::datum_index index = Yelo::datum_index::Create(
						    static_cast<int16>(i), static_cast<int16>(header.GetHeader()));
						auto* unit = Yelo::blam::object_get_and_verify_type<
						    Yelo::Objects::s_unit_datum>(index);
						if(!unit || unit->object.type != Yelo::Enums::_object_type_biped)
							continue;
						if(unit->unit.actor_index.IsNull() || ForgeIsOurUnit(index))
							continue;
						Yelo::Objects::s_object_placement_data placement;
						memset(&placement, 0, sizeof(placement));
						Yelo::blam::object_placement_data_new(placement, unit->object.definition_index,
						                                           Yelo::datum_index::null);
						placement.position = unit->object.position;
						placement.position.x += 2.5f + static_cast<float>(created % 3) * 0.5f;
						placement.position.z += 0.35f;
						placement.forward = unit->object.forward;
						placement.up = unit->object.up;
						placement.owner_team = unit->object.owner_team;
						const Yelo::datum_index copy = Yelo::blam::object_new(placement);
						if(!copy.IsNull())
						{
							const Yelo::Objects::s_unit_datum* human = ForgeHumanUnit();
							const bool ally = human && unit->object.owner_team == human->object.owner_team;
							ForgeRegisterUnit(copy, ally, static_cast<int32>(unit->object.owner_team));
							created++;
						}
					}
					CampaignLog("[FORGE] duplicated %d native AI units", created);
					return created > 0;
				}

				bool ForgeClearAI()
				{
					int32 deleted = 0;
					auto& headers = Yelo::Objects::ObjectHeader();
					for(int32 i = 0; i < headers.Header.max_datum; i++)
					{
						auto& header = headers.Datums()[i];
						if(!header.GetHeader())
							continue;
						const Yelo::datum_index index = Yelo::datum_index::Create(
						    static_cast<int16>(i), static_cast<int16>(header.GetHeader()));
						auto* unit = Yelo::blam::object_get_and_verify_type<
						    Yelo::Objects::s_unit_datum>(index);
						if(!unit || unit->object.type != Yelo::Enums::_object_type_biped)
							continue;
						if(unit->unit.actor_index.IsNull() || ForgeIsOurUnit(index))
							continue;
						if(g_forge_snapshot_count < 64)
						{
							s_forge_snapshot& snap = g_forge_snapshots[g_forge_snapshot_count++];
							snap.biped_tag = unit->object.definition_index;
							snap.team = static_cast<int32>(unit->object.owner_team);
							snap.position = unit->object.position;
						}
						Yelo::blam::object_delete(index);
						deleted++;
					}
					CampaignLog("[FORGE] cleared %d native AI units", deleted);
					return deleted > 0;
				}

				bool ForgeRestoreAI()
				{
					int32 restored = 0;
					for(int32 i = 0; i < g_forge_snapshot_count; i++)
					{
						s_forge_snapshot& snap = g_forge_snapshots[i];
						if(snap.biped_tag.IsNull())
							continue;
						Yelo::Objects::s_object_placement_data placement;
						memset(&placement, 0, sizeof(placement));
						Yelo::blam::object_placement_data_new(placement, snap.biped_tag,
						                                           Yelo::datum_index::null);
						placement.position = snap.position;
						placement.owner_team = static_cast<Yelo::Enums::game_team>(snap.team);
						const Yelo::datum_index unit = Yelo::blam::object_new(placement);
						if(!unit.IsNull())
						{
							const Yelo::Objects::s_unit_datum* human = ForgeHumanUnit();
							const bool ally = human && snap.team == static_cast<int32>(human->object.owner_team);
							ForgeRegisterUnit(unit, ally, snap.team);
							restored++;
						}
					}
					g_forge_snapshot_count = 0;
					CampaignLog("[FORGE] restored %d native AI units", restored);
					return restored > 0;
				}

				/* §144: every tick with Forge Mode ON, freeze native actors
				   in RAM and run the forged-enemy combat loop */
				void ForgeTickWorld()
				{
					/* §158I: with Forge off there are no forged enemies and no
					   forged freeze: nothing of this function may run (the
					   enemy block at the bottom was still touching the world) */
					if(!g_forge_active)
					{
						static int32 inert_reports = 0;
						if(inert_reports < 3)
						{
							inert_reports++;
							HuntLog("[HUNT] ForgeTickWorld inert (g_forge_active=0), no world access");
						}
						return;
					}

					if(Map::IsMapLoaded())
					{
						auto& headers = Yelo::Objects::ObjectHeader();
						for(int32 i = 0; i < headers.Header.max_datum; i++)
						{
							auto& header = headers.Datums()[i];
							if(!header.GetHeader())
								continue;
							const Yelo::datum_index index = Yelo::datum_index::Create(
							    static_cast<int16>(i), static_cast<int16>(header.GetHeader()));
							auto* unit = Yelo::blam::object_get_and_verify_type<
							    Yelo::Objects::s_unit_datum>(index);
							if(!unit || unit->object.type != Yelo::Enums::_object_type_biped)
								continue;
							if(unit->unit.actor_index.IsNull() || ForgeIsOurUnit(index))
								continue;
							unit->unit.throttle.i = 0.0f;
							unit->unit.throttle.j = 0.0f;
							unit->unit.throttle.k = 0.0f;
							unit->unit.desired_facing_vector.i = 0.0f;
							unit->unit.desired_facing_vector.j = 0.0f;
							unit->unit.desired_facing_vector.k = 0.0f;
							unit->unit.primary_trigger = 0.0f;
						}
					}

					/* forged enemies shoot at the human / allies */
					const Yelo::Objects::s_unit_datum* human = ForgeHumanUnit();
					if(!human)
						return;
					for(int32 e = 0; e < 16; e++)
					{
						if(g_forge_enemy_units[e].IsNull())
							continue;
						auto* enemy = Yelo::blam::object_get_and_verify_type<
						    Yelo::Objects::s_unit_datum>(g_forge_enemy_units[e]);
						if(!enemy)
						{
							g_forge_enemy_units[e] = Yelo::datum_index::null;
							continue;
						}
						const float dx = human->object.position.x - enemy->object.position.x;
						const float dy = human->object.position.y - enemy->object.position.y;
						const float dz = human->object.position.z - enemy->object.position.z;
						const float dist = std::sqrt(dx*dx + dy*dy + dz*dz);
						float yaw = std::atan2(dy, dx);
						float pitch = std::atan2(dz, std::sqrt(dx*dx + dy*dy));
						Yelo::Objects::s_unit_control_data control = {};
						control.animation_state = 3;
						control.aiming_speed = 1.0f;
						control.weapon_index = -1;
						control.grenade_index = -1;
						control.zoom_index = -1;
						control.facing_vector.i = std::cos(yaw);
						control.facing_vector.j = std::sin(yaw);
						control.facing_vector.k = 0.0f;
						control.aiming_vector = control.facing_vector;
						control.looking_vector = control.facing_vector;
						control.throttle.i = dist > 12.0f ? 0.8f : 0.0f;
						if(dist < 35.0f)
							control.control_flags |= 1UL << Yelo::Flags::_unit_control_primary_trigger_bit;
						DeliverControl(enemy, g_forge_enemy_units[e], control);
					}
				}

				int ForgeNativeBipedCount()
				{
					/* §158B: no tag iteration before the map is loaded */
					if(!Map::IsMapLoaded())
						return 0;
					Yelo::TagGroups::s_tag_iterator iterator;
					Yelo::blam::tag_iterator_new(iterator, 'bipd');
					int n = 0;
					for(;;)
					{
						if(Yelo::blam::tag_iterator_next(iterator).IsNull())
							return n;
						n++;
					}
				}

				const char* ForgeNativeBipedName(int index)
				{
					static char name[128];
					if(!Map::IsMapLoaded() || index < 0)
					{
						strcpy_s(name, "(none)");
						return name;
					}
					Yelo::TagGroups::s_tag_iterator iterator;
					Yelo::blam::tag_iterator_new(iterator, 'bipd');
					int n = 0;
					for(;;)
					{
						const Yelo::datum_index tag = Yelo::blam::tag_iterator_next(iterator);
						if(tag.IsNull())
							break;
						if(n++ == index)
						{
							const char* path = Yelo::blam::tag_get_name(tag);
							strcpy_s(name, path ? path : "(none)");
							return name;
						}
					}
					strcpy_s(name, "(none)");
					return name;
				}

				static void ForgeRegisterUnit(Yelo::datum_index unit, bool ally, int32 team)
				{
					if(ally)
					{
						for(int32 s = 0; s < k_maximum_bots; s++)
							if(g_campaign_bot_units[s].IsNull())
							{
								g_campaign_bot_units[s] = unit;
								break;
							}
					}
					else
					{
						for(int32 s = 0; s < 16; s++)
							if(g_forge_enemy_units[s].IsNull())
							{
								g_forge_enemy_units[s] = unit;
								break;
							}
					}
					GiveWeaponToUnit(unit, FirstLoadedWeaponDefinition(),
					                 Yelo::datum_index::null,
					                 static_cast<Yelo::Enums::game_team>(team));
				}

				bool ForgeSpawnBiped(int index, bool ally)
				{
					Yelo::TagGroups::s_tag_iterator iterator;
					Yelo::blam::tag_iterator_new(iterator, 'bipd');
					Yelo::datum_index tag = Yelo::datum_index::null;
					int n = 0;
					for(;;)
					{
						const Yelo::datum_index candidate = Yelo::blam::tag_iterator_next(iterator);
						if(candidate.IsNull())
							break;
						if(n++ == index) { tag = candidate; break; }
					}
					const Yelo::Objects::s_unit_datum* human = ForgeHumanUnit();
					if(tag.IsNull() || !human)
						return false;
					Yelo::Objects::s_object_placement_data placement;
					memset(&placement, 0, sizeof(placement));
					Yelo::blam::object_placement_data_new(placement, tag, Yelo::datum_index::null);
					const Yelo::real_vector3d& fwd = human->object.forward;
					float len = std::sqrt(fwd.i*fwd.i + fwd.j*fwd.j);
					if(len < 0.001f) len = 1.0f;
					placement.position.x = human->object.position.x + fwd.i / len * 4.0f;
					placement.position.y = human->object.position.y + fwd.j / len * 4.0f;
					placement.position.z = human->object.position.z + 0.35f;
					placement.forward = human->object.forward;
					placement.up = human->object.up;
					placement.owner_team = ally ?
					    static_cast<Yelo::Enums::game_team>(human->object.owner_team) :
					    static_cast<Yelo::Enums::game_team>(human->object.owner_team == 0 ? 1 : 0);
					const Yelo::datum_index spawned = Yelo::blam::object_new(placement);
					if(!spawned.IsNull())
						ForgeRegisterUnit(spawned, ally,
						    ally ? static_cast<int32>(human->object.owner_team) :
						           (human->object.owner_team == 0 ? 1 : 0));
					CampaignLog("[FORGE] native biped '%s' -> 0x%08X (ally %d)",
					            ForgeNativeBipedName(index), spawned.handle, ally ? 1 : 0);
					return !spawned.IsNull();
				}

				int ForgeCampaignBots()
				{
					return static_cast<int>(WantedBotCount());
				}

				void ForgeSetCampaignBots(int count)
				{
					SetBotCount(count);
				}
			};

			void API_FUNC SetBotCount(int32 count)
			{
				if(count < 0)
					count = 0;
				if(count > k_bots_maximum)
					count = k_bots_maximum;

				c_settings_bots::Instance().Get().m_count = count;

			}

	/* 159X: the F8/console change only writes the target. Spawning and
	   deleting happen in the engine's logical tick (EnsureCampaignBots),
	   never from the UI/render callback (0x4F9F7A). */
			/* ------------------------------------------------------------------ */
			/* the response of the brain and the control injection                 */
			/* ------------------------------------------------------------------ */

			static void ProcessHotkey()
			{
				/* §143: F6 no longer spawns bots (F8 owns the count now);
				   Menu::Tick uses F6 for OpenCE Forge & AI Director */
				return;
				const bool down = (GetAsyncKeyState(VK_F6) & 0x8000) != 0;
				if(down && !g_f6_was_down)
				{
					const bool control = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;

					if(control)
					{
						/* Ctrl+F6 takes one bot away (its unit, datum, roster
						   entry and machine, all cleanly) */
						RemoveOneBot(true);
					}
					else
					{
						/* F6 adds one bot, Shift+F6 adds four, up to the 15 bot
						   machines CE's 16 machine slots leave for the bots */
						const int32 amount = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0 ? 4 : 1;
						const int32 old_count = WantedBotCount();
						const int32 cap = MaximumAllowedBots();
						const int32 new_count = old_count + amount > cap ? cap : old_count + amount;

						c_settings_bots::Instance().Get().m_count = new_count;
						EnsureBotPlayers();

						Yelo::blam::console_response_printf(false,
							"OpenCE bots: %d active (F6 adds one, Shift+F6 adds four, Ctrl+F6 removes one, up to %d)",
							new_count, cap);
					}
				}
				g_f6_was_down = down;

				/* F9 reloads the Lua scripts (hito 4E) in the middle of a
				   game: the state is recreated and the folder read again.
				   F7 is the mod's own native menu, so it is left alone. */
				{
					const bool down_f9 = (GetAsyncKeyState(VK_F9) & 0x8000) != 0;

					if(down_f9 && !g_f9_was_down)
					{
						const int loaded = Lua::Reload();

						Yelo::blam::console_response_printf(false,
							"OpenCE bots: Lua reloaded, %d script(s) (F9 / bot_lua_reload)", loaded);
					}
					g_f9_was_down = down_f9;
				}
			}

			/* CE 1.10's unit_control: EAX = unit handle, EDX = control data,
			   one stack update id, caller cleans that argument. The address is
			   the retail 1.10 function, also used by players_update_before_game. */
			static void UnitControl(Yelo::uint32 unit_handle, const Yelo::Objects::s_unit_control_data* control)
			{
				__asm
				{
					push	0FFFFFFFFh
					mov		eax, unit_handle
					mov		edx, control
					mov		ecx, dword ptr [g_unit_control_address]
					call	ecx
					add		esp, 4
				}
			}

			/*
			 * The control data is also written into the unit datum itself.
			 * unit_control copies it there when the game runs as a server
			 * (game_connection == 2, the listen server this module targets),
			 * but only the always-applied fields otherwise. Writing the block
			 * the units' update reads makes the delivery independent of that
			 * branch, which is exactly the branch a LAN listen server takes.
			 */
			static void DeliverControl(Yelo::Objects::s_unit_datum* unit,
				Yelo::datum_index unit_index, const Yelo::Objects::s_unit_control_data& control)
			{
				UnitControl(unit_index.handle, &control);

				if(unit)
					unit->unit.control_data = control;
			}

			static void ApplyControl(const struct opence_player_action& action,
				Yelo::Objects::s_unit_datum* unit, Yelo::datum_index unit_index)
			{
				Yelo::Objects::s_unit_control_data control = {};

				control.animation_state = 3; /* _unit_animation_state_in_combat */
				control.aiming_speed = 0;
				control.control_flags = static_cast<Yelo::word_flags>(action.control_flags & 0x7FFFUL);
				control.weapon_index = action.desired_weapon_index;
				control.grenade_index = action.desired_grenade_index;
				control.zoom_index = action.desired_zoom_level;
				control.throttle.i = action.throttle_i;
				control.throttle.j = action.throttle_j;
				control.throttle.k = 0.0f;
				control.primary_trigger = action.primary_trigger;

				const real cosine_pitch = std::cos(action.desired_facing_pitch);
				control.facing_vector.i = std::cos(action.desired_facing_yaw) * cosine_pitch;
				control.facing_vector.j = std::sin(action.desired_facing_yaw) * cosine_pitch;
				control.facing_vector.k = std::sin(action.desired_facing_pitch);
				control.aiming_vector = control.facing_vector;
				control.looking_vector = control.facing_vector;

				/* §158P (F1.5): the volumetric sensor and the Lua nav goal also
				   run in multiplayer. Additive and inert in combat
				   (best_distance 0) and never touch the local player's unit. */
				if(!g_forge_active && Map::IsMapLoaded())
				{
					const int32 lua_slot = unit->object.player_index.index;
					if(lua_slot >= 0 && lua_slot < k_maximum_bots)
					{
						const bool fighting = action.primary_trigger > 0.05f ||
							(action.control_flags & (1UL << Yelo::Flags::_unit_control_primary_trigger_bit)) != 0 ||
							(action.control_flags & (1UL << Yelo::Flags::_unit_control_melee_bit)) != 0;
						const float best_distance = fighting ? 0.0f : 999.0f;
						LuaBridge::SensorTick(lua_slot, unit_index.handle, unit, best_distance, &control);
						LuaBridge::ApplyNavGoal(lua_slot, unit, best_distance, &control);
					}
				}

				if(g_forge_active)
					{
						/* §143: Forge Mode freezes our bots too */
						memset(&control, 0, sizeof(control));
					}
					DeliverControl(unit, unit_index, control);
			}

			/* distance from a point to a segment (the friendly-fire check) */
			static float PointSegmentDistance(const float point[3],
				const float from[3], const float to[3])
			{
				float vx = to[0] - from[0];
				float vy = to[1] - from[1];
				float vz = to[2] - from[2];
				const float length2 = vx*vx + vy*vy + vz*vz;
				if(length2 < 0.0001f)
				{
					const float dx = point[0]-from[0], dy = point[1]-from[1],
						dz = point[2]-from[2];
					return std::sqrt(dx*dx + dy*dy + dz*dz);
				}

				float t = ((point[0]-from[0])*vx + (point[1]-from[1])*vy +
					(point[2]-from[2])*vz) / length2;

				/* only a body strictly between the bot and the target can
				   block the shot */
				if(t <= 0.0f || t >= 1.0f)
					return 1.0e9f;

				const float dx = point[0] - (from[0] + vx*t);
				const float dy = point[1] - (from[1] + vy*t);
				const float dz = point[2] - (from[2] + vz*t);
				return std::sqrt(dx*dx + dy*dy + dz*dz);
			}

			/* the weapon the unit holds is a rocket launcher / fuel rod */
			static bool WeaponIsExplosive(const Yelo::Objects::s_unit_datum* unit)
			{
				if(!unit)
					return false;

				for(int32 index = 0; index < Yelo::Enums::k_maximum_weapons_per_unit; index++)
				{
					const Yelo::datum_index weapon_index = unit->unit.weapon_object_indices[index];
					if(weapon_index.IsNull())
						continue;

					auto* weapon = Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_weapon_datum>(
						weapon_index);
					if(!weapon)
						continue;

					const char* name = Yelo::blam::tag_get_name(weapon->object.definition_index);
					if(name && (strstr(name, "rocket") ||
						strstr(name, "fuel rod") || strstr(name, "fuel_rod")))
						return true;
				}
				return false;
			}

			/* §159D: the trigger may only be pulled when the weapon is
			   already pointing at a living enemy and the human is not in
			   the near cone. A unit's turn lags a tick or two: right after
			   acquiring a target (or when a Flood revives) the first round
			   used to leave toward the human the bot was following. */
			static bool FireGateClear(const Yelo::Objects::s_unit_datum* unit,
				const Yelo::Objects::s_unit_datum* target,
				const Yelo::Objects::s_unit_datum* human_unit,
				long target_absolute)
			{
				if(!unit || !target || !human_unit)
					return false;

				/* a) a valid enemy: not the human, not a player unit, alive */
				if(target == human_unit)
					return false;
				if(!target->object.player_index.IsNull())
					return false;	/* a player's unit is never a bot target */
				if(target->object.damage.health <= 0.0f)
					return false;
				if((target->object.damage.flags &
					(1UL << Yelo::Flags::_object_damage_flag_destroyed_object)) != 0)
					return false;
				if(target->object.owner_team == unit->object.owner_team)
					return false;

				/* §159E: the real aim (what the engine is pointing the weapon
				   at this tick) instead of the body forward: writing the
				   desired vector every tick made the body-facing test
				   tautological and the first round left toward the human. */
				float fx = unit->unit.aiming_vector.i;
				float fy = unit->unit.aiming_vector.j;
				float fz = unit->unit.aiming_vector.k;
				float fl = std::sqrt(fx*fx + fy*fy + fz*fz);
				if(fl < 0.001f)
				{
					fx = unit->object.forward.i;
					fy = unit->object.forward.j;
					fz = unit->object.forward.k;
					fl = std::sqrt(fx*fx + fy*fy + fz*fz);
					if(fl < 0.001f)
						return false;
				}

				float tx = target->object.center.x;
				float ty = target->object.center.y;
				float tz = target->object.center.z;
				if(tx == 0.0f && ty == 0.0f && tz == 0.0f)
				{
					tx = target->object.position.x;
					ty = target->object.position.y;
					tz = target->object.position.z + target->object.radius * 0.40f;
				}
				const float dtx = tx - unit->object.position.x;
				const float dty = ty - unit->object.position.y;
				const float dtz = tz - (unit->object.position.z + 0.6f);
				const float tl = std::sqrt(dtx*dtx + dty*dty + dtz*dtz);
				if(tl < 0.001f)
					return false;

				/* b) the weapon already points at that enemy */
				const float dot_target = (dtx*fx + dty*fy + dtz*fz) / (tl*fl);
				if(dot_target < 0.98f)
					return false;

				/* c) a ~21 degree front cone at the human blocks the shot */
				const float dhx = human_unit->object.position.x - unit->object.position.x;
				const float dhy = human_unit->object.position.y - unit->object.position.y;
				const float dhz = (human_unit->object.position.z + 0.6f) -
					(unit->object.position.z + 0.6f);
				const float hl = std::sqrt(dhx*dhx + dhy*dhy + dhz*dhz);
				if(hl > 0.001f)
				{
					const float dot_human = (dhx*fx + dhy*fy + dhz*fz) / (hl*fl);
					if(dot_human > 0.93f)
						return false;
				}

				(void)target_absolute;
				return true;
			}

			/* Campaign: the bots are plain bipeds in g_campaign_bot_units,
			   with no player datum. Every tick their control is sent
			   straight to the unit (never to player 0's unit): face and
			   fire at the nearest live hostile AI, or follow a point behind
			   the human when there is none. */
			static void CampaignControlTick()
			{
				if(!IsCampaignMap())
					return;

				const bool in_progress = Yelo::blam::game_in_progress();
				if(in_progress && !g_was_in_progress)
				{
					/* menu/loading -> game: a checkpoint may restore old bots */
					g_campaign_purge_ticks = 20;
					CampaignLog("[CAMPAIGN] in_progress 0 -> 1: purge window armed");
					/* §159G: Continue restores the savegame's objects during the
					   first ticks; nothing may read/delete them until then */
					BeginWorldWarmup(45);
					/* §107: the real campaign load point. Re-read the donor
					   folder here: the map may not have existed at
					   InitializeForNewMap time ("continue campaign"). */
					BootLogLine("donor pipeline: in_progress 0 -> 1, scanning <exe>\\bots\\donor_maps");
					Donor::ScanOnMapLoad();
					Donor::InjectOnMapLoad();
					BootLogLine("donor pipeline: in_progress 0 -> 1 injected bipeds %ld, weapons %ld",
						Donor::InjectedBipedCount(), Donor::InjectedWeaponCount());
					g_donor_injected_for_map = Donor::BipedCount() > 0 || Donor::WeaponCount() > 0;
				}
				g_was_in_progress = in_progress;
				if(!in_progress)
					return;

				/* §159G: no sweeps, controls or raycasts while the savegame's
				   objects are still being restored */
				if(!WorldReady())
					return;

				/* §158Y: la purga del revert espera a que el motor termine de
				   recargar el checkpoint y el jugador local tenga unidad */
				if(!g_campaign_purge_pending)
					SweepZombieBotBipeds();

				if(g_campaign_purge_pending)
				{
					const long now_purge = Yelo::blam::game_time_get();
					if(now_purge >= g_campaign_purge_at_tick)
					{
						Yelo::datum_index human_probe = Yelo::datum_index::null;
						{
							int32 hi = -1;
							const Yelo::Players::s_player_datum* hp = LocalPlayer(&hi);
							if(hp)
								human_probe = hp->slave_unit_index;
						}
						if(!human_probe.IsNull())
						{
							g_campaign_purge_pending = false;
							PurgeOrphanCampaignBipeds(true);
							g_campaign_purge_ticks = 20;
							/* §159E: the checkpoint .bin also restores bot
							   bipeds of the previous session; sweep them now
							   that the engine finished reloading */
							g_zombie_sweep_done = false;
							g_zombie_sweep_at_tick = now_purge;
							/* §159I: timers again, the purge ran after the clock
							   jumped back */
							g_campaign_next_spawn_tick = 0;
							for(int32 slot_r2 = 0; slot_r2 < k_maximum_bots; slot_r2++)
							{
								g_campaign_spawn_tick[slot_r2] = -1;
								g_campaign_respawn_tick[slot_r2] = -1;
							}
							CampaignLog("[CAMPAIGN] revert purge done: zombie sweep armed, spawn timers reset");
						}
					}
					else
						return;      /* ni spawn ni control durante la ventana */
				}

				/* game time going backwards = checkpoint load / revert: the
				   snapshot restored our old bipeds with no player/actor */
				{
					const long tick = Yelo::blam::game_time_get();
					if(g_last_campaign_tick >= 0 && tick < g_last_campaign_tick)
					{
						CampaignLog("[CAMPAIGN] checkpoint/revert detected (tick %ld -> %ld): purge deferred",
							g_last_campaign_tick, tick);
						/* §158Y: during the revert the engine is still reloading the
						   object list; deleting/spawning bipeds in that tick made it
						   walk a stale object and fault at 0x4FA442
						   (mov ecx,[ecx+11Ch]). Purge after a grace window, with
						   the local player alive. */
						g_campaign_purge_pending = true;
						g_campaign_purge_at_tick = tick + 45;
						BeginWorldWarmup(45);

						/* §159I: the clock went backwards, so every spawn or
						   respawn timestamp from before the revert is in the
						   future. Clear them or the bots never spawn again. */
						g_campaign_next_spawn_tick = 0;
						for(int32 slot_r = 0; slot_r < k_maximum_bots; slot_r++)
						{
							g_campaign_spawn_tick[slot_r] = -1;
							g_campaign_respawn_tick[slot_r] = -1;
						}
					}
					g_last_campaign_tick = tick;
				}

				int32 human_index = -1;
				const Yelo::Players::s_player_datum* human = LocalPlayer(&human_index);
				if(!human || human->slave_unit_index.IsNull())
					return;

				const Yelo::datum_index human_unit_index = human->slave_unit_index;
				auto* human_unit = Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(
					human_unit_index);
				if(!human_unit)
					return;

				/* 159P: a driver/passenger position is SEAT-local. All the
				   distances below (leash, rescue, formation) must use the world
				   point of the root object, and no bot may be given a control
				   that touches the vehicle while the human owns it. */
				Yelo::real_point3d human_world = {};
				UnitWorldPosition(human_unit, &human_world);
				const bool human_in_vehicle = !human_unit->object.parent_object_index.IsNull();

				/* guaranteed post-checkpoint purge: 20 active ticks while the
				   human exists. Registered bots and AI actors are kept. */
				if(g_campaign_purge_ticks > 0)
				{
					PurgeOrphanCampaignBipeds(false);
					g_campaign_purge_ticks--;
					if(g_campaign_purge_ticks == 0)
						CampaignLog("[CAMPAIGN] post-checkpoint purge finished");
				}

				/* donor tags can be needed on "continue campaign" too, where
				   InitializeForNewMap may have run before the map existed */
				if(!g_donor_injected_for_map)
				{
					BootLogLine("donor pipeline: ScanOnMapLoad + InjectOnMapLoad (campaign tick)");
					Donor::ScanOnMapLoad();
					Donor::InjectOnMapLoad();
					BootLogLine("donor pipeline: donor files scanned, injected bipeds %ld, weapons %ld",
						Donor::InjectedBipedCount(), Donor::InjectedWeaponCount());
					g_donor_injected_for_map = Donor::BipedCount() > 0 || Donor::WeaponCount() > 0;
				}

				long hostile_units[64];
				long hostile_teams[64];
				const long hostile_count = opence_bots_collect_hostiles(
					human->team_index, hostile_units, hostile_teams, 64);

				int32 processed = 0;
				float sample_before_throttle = 0.0f;
				float sample_after_throttle = 0.0f;
				long_flags sample_flags = 0;
				bool sample_ai = false;
				bool sample_player = false;

				for(int32 slot = 0; slot < k_maximum_bots; slot++)
				{
					const Yelo::datum_index unit_index = g_campaign_bot_units[slot];
					if(unit_index.IsNull())
						continue;

					auto* unit = Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(
						unit_index);
					if(!unit)
					{
						g_campaign_bot_units[slot] = Yelo::datum_index::null;
						continue;
					}

					/* the human's biped is never driven by a bot */
					if(unit_index == human_unit_index)
					{
						TraceFile(true, "[CAMPAIGN] bot slot %d pointed at the human unit: dropped", slot);
						g_campaign_bot_units[slot] = Yelo::datum_index::null;
						continue;
					}

					/* a campaign bot with a player datum is driven by
					   bots.c / player_control; this pass only keeps a unit
					   alive when that datum could not be created */
					if(!unit->unit.controlling_player_index.IsNull())
						continue;

					/* 159P: a bot already seated in a vehicle is alive and
					   valid: the engine owns its transforms while mounted, so
					   it is never driven, teleported or deleted from here
					   (doing it corrupted parent_object_index -> 0x4F49AE). */
					if(!unit->object.parent_object_index.IsNull())
					{
						static long s_mounted_log[k_maximum_bots] = {};
						const long mounted_now = Yelo::blam::game_time_get();
						if(slot >= 0 && slot < k_maximum_bots &&
						   (s_mounted_log[slot] == 0 || mounted_now - s_mounted_log[slot] > 150))
						{
							s_mounted_log[slot] = mounted_now;
							TraceFile(true, "campaign: bot %d is mounted (parent 0x%08X), control skipped",
								slot, unit->object.parent_object_index.handle);
						}
						continue;
					}

					/* 159T: per-tick ground/ledge state for the horizontal sprint */
					bool ledge_blocked_tick = false;
					bool ground_tick = false;

					const float before_throttle = unit->unit.throttle.i;
					const long_flags before_flags = unit->unit.flags;
					const bool has_ai = !unit->unit.actor_index.IsNull();
					const bool has_player = !unit->unit.controlling_player_index.IsNull();

					/* the bots are always allies of the human */
					if(human && human_unit &&
						static_cast<int32>(unit->object.owner_team) != human->team_index)
						unit->object.owner_team =
							static_cast<Yelo::Enums::game_team>(human->team_index);

					/* keep them armed (a checkpoint restore can strip the
					   inventory): clone the human's weapon, else any loaded
					   weapon tag */
					{
						bool has_weapon = false;
						for(int32 w = 0; w < Yelo::Enums::k_maximum_weapons_per_unit; w++)
							if(!unit->unit.weapon_object_indices[w].IsNull())
								has_weapon = true;

						if(!has_weapon && human_unit)
						{
							const char* biped_name = Yelo::blam::tag_get_name(unit->object.definition_index);
							const bool human_only_biped = biped_name &&
							    (strstr(biped_name, "marine") || strstr(biped_name, "odst"));
							Yelo::datum_index weapon_definition =
								g_campaign_weapon_choices[slot];
							if(weapon_definition.IsNull())
								weapon_definition = ChooseCampaignWeapon(slot, human_unit, human_only_biped);
							if(weapon_definition.IsNull())
								weapon_definition = FirstLoadedWeaponDefinition();

							if(GiveWeaponToUnit(unit_index, weapon_definition,
								Yelo::datum_index::null,
								static_cast<Yelo::Enums::game_team>(human->team_index)))
								TraceFile(true, "campaign: bot slot %d re-armed", slot);
							else
							{
								/* the biped rejected every weapon: delete it
								   and let the next spawn use the cyborg fallback
								   (no bot is ever left unarmed) */
								if(g_campaign_bad_biped_count < 32)
									g_campaign_bad_bipeds[g_campaign_bad_biped_count++] =
									    unit->object.definition_index;
								SafeDeleteBotUnit(unit_index);
								g_campaign_bot_units[slot] = Yelo::datum_index::null;
								g_campaign_respawn_tick[slot] = Yelo::blam::game_time_get() + 10;
								CampaignLog("[CAMPAIGN] bot %d unarmed: deleted, respawning as cyborg", slot);
							}
						}
					}

					/* anti-stuck / BSP switch leash: >90 ticks far behind or
					   crawling in a corridor brings the bot 3.5 u behind the
					   human (radial fallbacks, then the human's own spot) */
					static int32 campaign_far_ticks[k_maximum_bots] = {};
					static int32 campaign_slow_ticks[k_maximum_bots] = {};
					static int32 campaign_jump_cooldown[k_maximum_bots] = {};
					/* sustained fire: plasma/needler need the trigger held */
					static int32 campaign_burst_ticks[k_maximum_bots] = {};
					static int32 campaign_burst_cooldown[k_maximum_bots] = {};

					if(slot >= 0 && slot < k_maximum_bots && human_unit)
					{
						const Yelo::real_vector3d& velocity = unit->object.transitional_velocity;

						/* §158V: climbing a ramp gives low XY speed while the unit
						   is really moving: the 3D speed (and a positive Z climb)
						   decides whether it is slow or just sloping */
						const float speed = std::sqrt(velocity.i*velocity.i +
							velocity.j*velocity.j + velocity.k*velocity.k);
						const bool climbing = velocity.k > 0.15f;
						const float dx = unit->object.position.x - human_world.x;
						const float dy = unit->object.position.y - human_world.y;
						const float distance = std::sqrt(dx*dx + dy*dy);

						if(distance > 18.0f || speed < 0.10f)
							campaign_far_ticks[slot]++;
						else
							campaign_far_ticks[slot] = 0;

						/* slow only when the whole velocity is low: on a ramp the
						   bot keeps 3D speed and must not be considered stuck */
						if(speed < 0.12f && !climbing)
							campaign_slow_ticks[slot]++;
						else
							campaign_slow_ticks[slot] = 0;

						if(campaign_jump_cooldown[slot] > 0)
							campaign_jump_cooldown[slot]--;

						if(campaign_far_ticks[slot] > 90 && distance > 18.0f &&
						   !human_in_vehicle)
						{
							const Yelo::real_vector3d& fwd = human_unit->object.forward;
							const float length = std::sqrt(fwd.i*fwd.i + fwd.j*fwd.j);
							const float fx = length > 0.001f ? fwd.i / length : 1.0f;
							const float fy = length > 0.001f ? fwd.j / length : 0.0f;
							Yelo::real_point3d point;

							float offsets[4][2] = {
								{ -fx * 3.5f, -fy * 3.5f },
								{ -fy * 2.5f,  fx * 2.5f },
								{  fy * 2.5f, -fx * 2.5f },
								{ 0.0f, 0.0f }
							};
							bool placed = false;
							const float from[3] = {
								human_world.x,
								human_world.y,
								human_world.z + 0.6f
							};

							for(int32 candidate = 0; candidate < 4 && !placed; candidate++)
							{
								point.x = human_world.x + offsets[candidate][0];
								point.y = human_world.y + offsets[candidate][1];
								point.z = human_world.z + (candidate == 3 ? 0.2f : 0.35f);

								const float to[3] = { point.x, point.y, point.z };
								if(candidate == 3 ||
									opence_bots_segment_clear(from, to, human->slave_unit_index.index, -1, -1))
								{
									Yelo::blam::object_set_position(unit_index, &point);
									unit->object.position = point;
									placed = true;
								}
							}

							campaign_far_ticks[slot] = 0;
							campaign_slow_ticks[slot] = 0;
							TraceFile(true,
								"campaign: bot %d teleported behind the human (was %.1f u away, speed %.2f, placed %d)",
								slot, distance, speed, placed ? 1 : 0);
						}
					}

					const Yelo::Objects::s_unit_datum* target = nullptr;
					float best_distance = 1.0e9f;
					long target_absolute = -1;
					long target_parent_absolute = -1;

					for(long index = 0; index < hostile_count; index++)
					{
						const Yelo::datum_index hostile_index = Yelo::datum_index::Create(
							static_cast<Yelo::datum_index::index_t>(hostile_units[index]),
							static_cast<Yelo::datum_index::salt_t>(0));
						auto* hostile = Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(
							hostile_index);
						if(!hostile)
							continue;
						/* never aim at a corpse (Flood in its death
						   animation counts as dead) */
						if(hostile->object.damage.health <= 0.0f ||
							(hostile->object.damage.flags &
								(1UL << Yelo::Flags::_object_damage_flag_destroyed_object)))
							continue;
						/* §150: campaign friendly-fire filter: never the
						   local player, never an allied team, never a
						   trigger-volume unit at the origin or half-spawned */
						if(hostile_index == human_unit_index)
							continue;
						if(hostile->object.owner_team == human_unit->object.owner_team)
							continue;
						if(hostile->object.position.x == 0.0f &&
						   hostile->object.position.y == 0.0f &&
						   hostile->object.position.z == 0.0f)
							continue;

						const float dx = hostile->object.position.x - unit->object.position.x;
						const float dy = hostile->object.position.y - unit->object.position.y;
						const float dz = hostile->object.position.z - unit->object.position.z;
						const float distance = std::sqrt(dx*dx + dy*dy + dz*dz);

						/* escort leash: only enemies within 22 u of the
						   human (and 25 u of the bot) are pursued, so the
						   squad advances with the player */
						const float leash_x = hostile->object.position.x -
							human_world.x;
						const float leash_y = hostile->object.position.y -
							human_world.y;
						const float leash_z = hostile->object.position.z -
							human_world.z;
						const float human_distance = std::sqrt(
							leash_x*leash_x + leash_y*leash_y + leash_z*leash_z);

						/* §121: each bot may push its own objective up to 14 u from the human */
							const float leash = (g_campaign_ai_mode == 2) ? 22.0f : 14.0f;
							if(human_distance > leash || distance > 25.0f)
							continue;

						/* §155: 28 u max; beyond 18 u only a 140° frontal
						   cone; a new target needs a clear LOS from the eye
						   to the enemy torso (memory keeps old targets) */
						if(distance > 28.0f)
							continue;
						if(distance > 18.0f)
						{
							const float fl = std::sqrt(unit->object.forward.i*unit->object.forward.i +
							                           unit->object.forward.j*unit->object.forward.j);
							if(fl > 0.001f)
							{
								const float dot = (dx * unit->object.forward.i +
								                   dy * unit->object.forward.j +
								                   dz * unit->object.forward.k) / (distance * fl);
								if(dot < 0.342f)   /* ±70° = 140° cone */
									continue;
							}
						}
						const float eye_los[3] = { unit->object.position.x,
						                           unit->object.position.y,
						                           unit->object.position.z +
						                               Ballistics::EyeHeight(unit, unit->object.definition_index) };
						const float torso_los[3] = { hostile->object.position.x,
						                             hostile->object.position.y,
						                             hostile->object.position.z + 0.85f };
						const bool clear_now = opence_bots_segment_clear(
						    eye_los, torso_los, unit_index.index, hostile_units[index], -1) != 0;
						if(!clear_now &&
						   !(g_los_memory_unit[slot] == hostile_units[index] &&
						     g_los_memory_ticks[slot] > 0))
							continue;

						if(distance < best_distance)
						{
							best_distance = distance;
							target = hostile;
							target_absolute = hostile_units[index];
							/* a mounted enemy is hit through its vehicle */
							target_parent_absolute = hostile->object.parent_object_index.IsNull()
								? -1 : hostile->object.parent_object_index.index;
						}
					}

					/* §159E: a fresh target means the weapon still has to
					   turn: hold the trigger 30 ticks (the human was being
					   followed, so the first round went to them) */
					if(slot >= 0 && slot < k_maximum_bots)
					{
						if(g_bot_last_target[slot] != target_absolute)
						{
							g_bot_last_target[slot] = target_absolute;
							if(target_absolute >= 0)
								g_bot_fire_holdoff_until[slot] =
									Yelo::blam::game_time_get() + 30;
						}
					}

					/* stuck detector (per bot slot): barely moving for 45 ticks
					   drops the cached path, strafes and jumps to get around a
					   column or a door of the level */
					static float campaign_last_pos[k_maximum_bots][3];
					static bool campaign_has_last[k_maximum_bots] = {};
					static int32 campaign_stuck_ticks[k_maximum_bots] = {};
					static int32 campaign_strafe_ticks[k_maximum_bots] = {};
					static float campaign_strafe_direction[k_maximum_bots] = {};

					if(slot >= 0 && slot < k_maximum_bots)
					{
						const float px = unit->object.position.x;
						const float py = unit->object.position.y;
						const float pz = unit->object.position.z;

						if(campaign_has_last[slot])
						{
							const float dx = px - campaign_last_pos[slot][0];
							const float dy = py - campaign_last_pos[slot][1];
							const float dz = pz - campaign_last_pos[slot][2];

							if((dx*dx + dy*dy + dz*dz) < (0.12f * 0.12f))
								campaign_stuck_ticks[slot]++;
							else
								campaign_stuck_ticks[slot] = 0;
						}

						campaign_last_pos[slot][0] = px;
						campaign_last_pos[slot][1] = py;
						campaign_last_pos[slot][2] = pz;
						campaign_has_last[slot] = true;

						if(campaign_stuck_ticks[slot] >= 110)
						{
							/* a bot waiting its turn in a narrow corridor
							   behind an ally is not stuck: the ally is less
							   than 2.5 u ahead in our facing direction */
							bool queued_behind_ally = false;
							for(int32 other = 0; other < k_maximum_bots; other++)
							{
								if(other == slot || g_campaign_bot_units[other].IsNull())
									continue;
								auto* ally = Yelo::blam::object_get_and_verify_type<
								    Yelo::Objects::s_unit_datum>(g_campaign_bot_units[other]);
								if(!ally)
									continue;
								const float ax = ally->object.position.x - px;
								const float ay = ally->object.position.y - py;
								const float az = ally->object.position.z - pz;
								const float dist = std::sqrt(ax*ax + ay*ay + az*az);
								const float ahead = ax * unit->object.forward.i +
								                    ay * unit->object.forward.j +
								                    az * unit->object.forward.k;
								if(dist < 2.5f && ahead > 0.0f)
								{
									queued_behind_ally = true;
									break;
								}
							}
							campaign_stuck_ticks[slot] = 0;
							/* §123: only a real freeze (0.25 u / 30 ticks)
							   with no visible enemy triggers one evasion turn;
							   never alternating +1/-1 in a loop */
							const bool no_visible_enemy = best_distance >= 25.0f;
							if(!queued_behind_ally && no_visible_enemy)
							{
								const float ground_from[3] = { px, py, pz + 0.6f };
								const float ground_to[3] = { px, py, pz - 3.0f };
								const bool has_ground = !opence_bots_segment_clear(
								    ground_from, ground_to, unit_index.index, -1, -1);
								if(has_ground)
								{
									if(campaign_strafe_direction[slot] == 0.0f)
										campaign_strafe_direction[slot] =
										    (slot & 1) ? 1.0f : -1.0f;
									campaign_strafe_ticks[slot] = 15;
									Map::InvalidatePathForBot(slot);
									/* §141: no log spam; the evasion turn is
									   silent (visible only by movement) */
								}
							}
						}
					}

					Yelo::Objects::s_unit_control_data control = {};
					float aim_x, aim_y, aim_z;
					float movement_distance = 0.0f;

					/* unit_control (0x566EB0) reads the weapon/grenade
					   indices as int16 words and only writes them when they
					   are not -1, so they stay NONE: a zero index made the
					   engine's weapon/grenade bookkeeping follow an empty
					   slot and corrupted later lookups (crash at 0x5CDD04,
					   inside the CRT's case-insensitive string compare,
					   called by the engine after the bad state) */
					control.animation_state = 3;	/* _unit_animation_state_in_combat */
					control.aiming_speed = 1;
					control.weapon_index = -1;
					control.grenade_index = -1;
					control.zoom_index = -1;
					/* use facing_vector as given, not the engine's smoothing */
					control.control_flags |= static_cast<Yelo::word_flags>(
						1UL << Yelo::Flags::_unit_control_exact_facing_bit);

					/* where the bot wants to go: the enemy, or a point 4 u
					   behind the human when there is none */
					float goal_x, goal_y, goal_z;

					if(target)
					{
						goal_x = target->object.position.x;
						goal_y = target->object.position.y;
						goal_z = target->object.position.z;
					}
					else
					{
						float fx = human_unit->object.forward.i;
						float fy = human_unit->object.forward.j;
						const float length = std::sqrt(fx * fx + fy * fy);

						if(length > 0.001f)
						{
							fx /= length;
							fy /= length;
						}
						else
						{
							fx = 1.0f;
							fy = 0.0f;
						}

						/* §122: four independent roles (slot % 4):
						   0 vanguard +4.5 u ahead, 1 left flank -5.5 u,
						   2 right flank +5.5 u, 3 rear -7.0 u. Extra
						   bots of the same role stagger behind. */
						const float rrx = -fy;
						const float rry = fx;
						float fwd = 0.0f;
						float side = 0.0f;
						switch(slot & 3)
						{
						case 0: fwd = 4.5f; break;
						case 1: side = -5.5f; break;
						case 2: side = 5.5f; break;
						default: fwd = -7.0f; break;
						}
						fwd -= static_cast<float>(slot / 4) * 2.0f;
						/* §141: personal coverage radius 4.5..10.5 u so each
						   bot spreads on its own arc instead of a ball */
						/* §146 mode differentiation: hybrid 6-11, native
						   8-15 (positional), free uses the hybrid ring */
						float coverage = 6.0f + static_cast<float>(slot % 3) * 2.5f;
						if(g_campaign_ai_mode == 1)
							coverage = 8.0f + static_cast<float>(slot % 4) * 2.3f;
						const float spread = coverage / 7.0f;
						fwd *= spread;
						side *= spread;

						goal_x = human_world.x + fx * fwd + rrx * side;
						goal_y = human_world.y + fy * fwd + rry * side;
						goal_z = human_world.z;
					}

					/* §145 BotMind flank: each bot attacks from its own side
					   instead of forming a single row behind the target */
					if(target && g_campaign_ai_mode != 2)
					{
						if(g_bot_flank[slot] == 0.0f)
							g_bot_flank[slot] = (slot & 1) ? 1.0f : -1.0f;
						float hfx = human_unit->object.forward.i;
						float hfy = human_unit->object.forward.j;
						float hlen = std::sqrt(hfx*hfx + hfy*hfy);
						if(hlen < 0.001f) hlen = 1.0f;
						hfx /= hlen; hfy /= hlen;
						const float rx = -hfy;
						const float ry = hfx;
						const float standoff = 2.0f + static_cast<float>(slot % 4) * 1.5f;
						goal_x += rx * g_bot_flank[slot] * 3.0f + hfx * standoff;
						goal_y += ry * g_bot_flank[slot] * 3.0f + hfy * standoff;
					}

					/* the next waypoint over the collision BSP (cached per
					   bot by the map layer): walls are walked around */
					Map::s_point3d path_from = { unit->object.position.x,
						unit->object.position.y, unit->object.position.z };
					Map::s_point3d path_to = { goal_x, goal_y, goal_z };
					Map::s_point3d path_step;
					float move_x = goal_x - unit->object.position.x;
					float move_y = goal_y - unit->object.position.y;

					if(Map::PathStepForBot(slot, path_from, path_to, &path_step))
					{
						move_x = path_step.x - unit->object.position.x;
						move_y = path_step.y - unit->object.position.y;
					}

					const float move_length = std::sqrt(move_x*move_x + move_y*move_y);

					/* dynamic obstacle avoidance (the 2D pill test of
					   path_obstacle_avoidance.c): when the short look-ahead
					   to the next waypoint is blocked by structure or a
					   body, sidestep tangentially instead of pushing the
					   wall or jumping */
					if(move_length > 0.5f)
					{
						const float nx = move_x / move_length;
						const float ny = move_y / move_length;
						const float probe = move_length < 2.0f ? move_length : 2.0f;
						const float probe_from[3] = {
							unit->object.position.x,
							unit->object.position.y,
							unit->object.position.z + 0.6f
						};
						const float probe_to[3] = {
							unit->object.position.x + nx * probe,
							unit->object.position.y + ny * probe,
							unit->object.position.z + 0.6f
						};

						if(!opence_bots_segment_clear(probe_from, probe_to, unit_index.index, -1, -1))
						{
							const float perp_x = -ny;
							const float perp_y = nx;

							for(int32 side = -1; side <= 1; side += 2)
							{
								const float steer_x = nx * probe + perp_x * 1.5f * side;
								const float steer_y = ny * probe + perp_y * 1.5f * side;
								const float steer_to[3] = {
									unit->object.position.x + steer_x,
									unit->object.position.y + steer_y,
									unit->object.position.z + 0.6f
								};

								if(opence_bots_segment_clear(probe_from, steer_to, unit_index.index, -1, -1))
								{
									move_x = steer_x;
									move_y = steer_y;
									break;
								}
							}
						}
					}

					/* fire only with a clear line of sight: the segment test
					   also rejects an allied Spartan standing in the way */
					bool line_of_sight = false;
					if(target)
					{
						/* §152: real biped eye height (standing/crouching) */
						const float eye_from[3] = {
							unit->object.position.x,
							unit->object.position.y,
							unit->object.position.z +
							    Ballistics::EyeHeight(unit, unit->object.definition_index)
						};

						/* the real centre of mass (Infection Forms and low
						   targets included), never a fixed height above the
						   feet; a mounted enemy is aimed through its vehicle */
						float aim_point[3];
						const Yelo::real_point3d* center = &target->object.center;

						if(target_parent_absolute >= 0)
						{
							const Yelo::datum_index parent_index = Yelo::datum_index::Create(
								static_cast<Yelo::datum_index::index_t>(target_parent_absolute),
								static_cast<Yelo::datum_index::salt_t>(0));
							auto* vehicle = Yelo::blam::object_try_and_get_and_verify_type<Yelo::Objects::s_unit_datum>(
								parent_index);
							if(vehicle)
								center = &vehicle->object.center;
						}

						if(center->x != 0.0f || center->y != 0.0f || center->z != 0.0f)
						{
							aim_point[0] = center->x;
							aim_point[1] = center->y;
							aim_point[2] = center->z;
						}
						else
						{
							aim_point[0] = target->object.position.x;
							aim_point[1] = target->object.position.y;
							aim_point[2] = target->object.position.z +
								target->object.radius * 0.40f;
						}

						/* §152: target leading from weap -> proj */
						Ballistics::LeadAim(unit, target, eye_from, aim_point);

						const float eye_to[3] = { aim_point[0], aim_point[1], aim_point[2] };

						line_of_sight = opence_bots_segment_clear(eye_from, eye_to,
							unit_index.index, target_absolute, target_parent_absolute) != 0;

						/* §155: remember a valid target through brief cover */
						if(target && line_of_sight)
						{
							g_los_memory_unit[slot] = target_absolute;
							g_los_memory_ticks[slot] = 45;
						}
						else if(g_los_memory_ticks[slot] > 0)
							g_los_memory_ticks[slot]--;

						/* only the human player blocks the shot: native AI
						   Marines running in front must not stop the bursts */
						if(line_of_sight)
						{
							const float eye_to_copy[3] = { eye_to[0], eye_to[1], eye_to[2] };
							const float human_point[3] = {
								human_world.x,
								human_world.y,
								human_world.z + 0.6f
							};

							if(PointSegmentDistance(human_point, eye_from, eye_to_copy) < 0.85f)
								line_of_sight = false;
						}
					}

					if(target)
					{
						const Yelo::real_point3d& center = target->object.center;

						if(center.x != 0.0f || center.y != 0.0f || center.z != 0.0f)
						{
							aim_x = center.x - unit->object.position.x;
							aim_y = center.y - unit->object.position.y;
							aim_z = center.z - (unit->object.position.z + 0.6f);
						}
						else
						{
							aim_x = target->object.position.x - unit->object.position.x;
							aim_y = target->object.position.y - unit->object.position.y;
							aim_z = (target->object.position.z +
								target->object.radius * 0.40f) -
								(unit->object.position.z + 0.6f);
						}

						if(line_of_sight &&
							target->object.damage.health > 0.0f &&
							(target->object.damage.flags &
								(1UL << Yelo::Flags::_object_damage_flag_destroyed_object)) == 0)
						{
							bool allow_fire = true;

							/* rockets / fuel rod: no shot at close range or
							   with the human/allies near the blast */
							if(WeaponIsExplosive(unit))
							{
								if(best_distance < 9.5f)
									allow_fire = false;

								const float hdx = target->object.position.x -
									human_world.x;
								const float hdy = target->object.position.y -
									human_world.y;
								const float hdz = target->object.position.z -
									human_world.z;
								if(std::sqrt(hdx*hdx + hdy*hdy + hdz*hdz) < 9.5f)
									allow_fire = false;

								for(int32 other = 0; other < k_maximum_bots && allow_fire; other++)
								{
									if(other == slot || g_campaign_bot_units[other].IsNull())
										continue;
									auto* ally = Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(
										g_campaign_bot_units[other]);
									if(!ally)
										continue;
									const float adx = target->object.position.x - ally->object.position.x;
									const float ady = target->object.position.y - ally->object.position.y;
									const float adz = target->object.position.z - ally->object.position.z;
									if(std::sqrt(adx*adx + ady*ady + adz*adz) < 9.5f)
										allow_fire = false;
								}
							}

							/* §118: strict friendly-fire corridor. If the
							   human or an allied bot is inside the line of
							   fire (perpendicular < 1.1 u and closer than
							   the enemy) the shot is cancelled and the bot
							   strafes to clear the angle. */
							if(allow_fire)
							{
								const float ex = target->object.position.x - unit->object.position.x;
								const float ey = target->object.position.y - unit->object.position.y;
								const float ez = target->object.position.z - unit->object.position.z;
								const float elen2 = ex*ex + ey*ey + ez*ez;
								bool blocked = false;
								if(elen2 > 0.0001f)
								{
									for(int32 a = -1; a < k_maximum_bots && !blocked; a++)
									{
										float ax, ay, az;
										if(a < 0)
										{
											ax = human_world.x;
											ay = human_world.y;
											az = human_world.z;
										}
										else
										{
											if(a == slot || g_campaign_bot_units[a].IsNull())
												continue;
											auto* ally = Yelo::blam::object_get_and_verify_type<
											    Yelo::Objects::s_unit_datum>(g_campaign_bot_units[a]);
											if(!ally)
												continue;
											ax = ally->object.position.x;
											ay = ally->object.position.y;
											az = ally->object.position.z;
										}
										const float px = ax - unit->object.position.x;
										const float py = ay - unit->object.position.y;
										const float pz = az - unit->object.position.z;
										const float t = (px*ex + py*ey + pz*ez) / elen2;
										if(t <= 0.0f || t >= 1.0f)
											continue;
										const float nx = px - ex * t;
										const float ny = py - ey * t;
										const float nz = pz - ez * t;
										/* §119: human corridor 0.75 u; an ally
										   only matters within 3.0 u and 0.55 u
										   so bots do not block each other */
										const float ally_distance =
										    std::sqrt(px*px + py*py + pz*pz);
										const float corridor = (a < 0) ? 0.75f :
										    (ally_distance < 3.0f ? 0.55f : 0.0f);
										if(corridor > 0.0f &&
										   std::sqrt(nx*nx + ny*ny + nz*nz) < corridor)
											blocked = true;
									}
								}
								if(blocked)
								{
									allow_fire = false;
									control.throttle.j = (slot % 2 == 0) ? 0.8f : -0.8f;
								}
							}

							if(best_distance < 35.0f && allow_fire &&
							   FireGateClear(unit, target, human_unit, target_absolute) &&
							   (slot < 0 || slot >= k_maximum_bots ||
							    Yelo::blam::game_time_get() >= g_bot_fire_holdoff_until[slot]))
							{
								if(slot >= 0 && slot < k_maximum_bots &&
									campaign_burst_cooldown[slot] > 0)
								{
									campaign_burst_cooldown[slot]--;
									campaign_burst_ticks[slot] = 0;
								}
								else
								{
									/* hold the trigger 18..30 ticks: plasma
									   rifle/pistol and needler only cycle with
									   a sustained trigger */
									control.control_flags |= static_cast<Yelo::word_flags>(
										1UL << Yelo::Flags::_unit_control_primary_trigger_bit);
									control.primary_trigger = 1.0f;

									if(slot >= 0 && slot < k_maximum_bots)
									{
										campaign_burst_ticks[slot]++;
										const int32 burst_length = 18 + (slot * 7) % 13;
										if(campaign_burst_ticks[slot] >= burst_length)
										{
											campaign_burst_ticks[slot] = 0;
											campaign_burst_cooldown[slot] = 6;
										}
									}
								}
							}
							else if(slot >= 0 && slot < k_maximum_bots)
								campaign_burst_ticks[slot] = 0;
							if(best_distance < 2.5f)
								control.control_flags |= static_cast<Yelo::word_flags>(
									1UL << Yelo::Flags::_unit_control_melee_bit);

							control.throttle.i = best_distance > 8.0f ? 1.0f :
								(best_distance < 3.0f ? -0.25f : 0.0f);
							movement_distance = best_distance;
						}
						else
						{
							/* no shot: walk the path around the wall and keep
							   the aim on the way instead of through it */
							if(slot >= 0 && slot < k_maximum_bots)
								campaign_burst_ticks[slot] = 0;
							control.throttle.i = move_length > 1.0f ? 1.0f : 0.0f;
							movement_distance = best_distance;
							aim_x = move_x;
							aim_y = move_y;
							aim_z = 0.0f;
						}
					}
					else
					{
						const float dx = goal_x - unit->object.position.x;
						const float dy = goal_y - unit->object.position.y;
						const float distance = std::sqrt(dx*dx + dy*dy);

						aim_x = move_x;
						aim_y = move_y;
						aim_z = 0.0f;

						control.throttle.i = distance > 5.0f ? 1.0f :
							(distance < 3.0f ? 0.0f : 0.5f);
						movement_distance = distance;

						/* looking where the human looks when they are close */
						if(distance < 4.0f)
						{
							aim_x = human_unit->object.forward.i;
							aim_y = human_unit->object.forward.j;
							aim_z = human_unit->object.forward.k;
						}
					}

					/* the un-stick strafe: sideways for 25 ticks (no jumping;
					   the turn points of path_smoothing.c are replaced by the
					   tangential sidestep above) */
					if(slot >= 0 && slot < k_maximum_bots && campaign_strafe_ticks[slot] > 0)
					{
						control.throttle.j = campaign_strafe_direction[slot];
						campaign_strafe_ticks[slot]--;
					}

					const float aim_length = std::sqrt(aim_x*aim_x + aim_y*aim_y + aim_z*aim_z);
					if(aim_length > 0.001f)
					{
						control.facing_vector.i = aim_x / aim_length;
						control.facing_vector.j = aim_y / aim_length;
						control.facing_vector.k = aim_z / aim_length;
					}
					else
					{
						control.facing_vector = human_unit->object.forward;
					}
					control.aiming_vector = control.facing_vector;
					control.looking_vector = control.facing_vector;

					if(control.facing_vector.i == 0.0f &&
						control.facing_vector.j == 0.0f &&
						control.facing_vector.k == 0.0f)
						control.facing_vector.i = 1.0f;

					/* mutual separation: too close to another Spartan, sidestep */
					for(int32 other = 0; other < k_maximum_bots; other++)
					{
						if(other == slot || g_campaign_bot_units[other].IsNull())
							continue;
						auto* ally = Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(
							g_campaign_bot_units[other]);
						if(!ally)
							continue;
						const float dx = unit->object.position.x - ally->object.position.x;
						const float dy = unit->object.position.y - ally->object.position.y;
						if(dx*dx + dy*dy < 3.5f * 3.5f)
						{
							const Yelo::real_vector3d& fwd = unit->object.forward;
							const float side = (dx * fwd.j - dy * fwd.i) >= 0.0f ? 1.0f : -1.0f;
							control.throttle.j = side * 0.8f;
							break;
						}
					}

					/* dodge enemy vehicles: a live hostile vehicle closer than
					   15 u makes the bot strafe sideways while firing */
					for(long index = 0; index < hostile_count; index++)
					{
						const Yelo::datum_index hostile_index = Yelo::datum_index::Create(
							static_cast<Yelo::datum_index::index_t>(hostile_units[index]),
							static_cast<Yelo::datum_index::salt_t>(0));
						auto* vehicle = Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(
							hostile_index);
						if(!vehicle || vehicle->object.type != Yelo::Enums::_object_type_vehicle)
							continue;
						const float dx = vehicle->object.position.x - unit->object.position.x;
						const float dy = vehicle->object.position.y - unit->object.position.y;
						if(dx*dx + dy*dy < 15.0f * 15.0f)
						{
							const Yelo::real_vector3d& fwd = unit->object.forward;
							const float side = (dx * fwd.j - dy * fwd.i) >= 0.0f ? -1.0f : 1.0f;
							control.throttle.j = side * 1.0f;
							break;
						}
					}

					/* a step or slope it keeps pushing against: one jump with a
					   ́ 45 tick cooldown, only while it really wants to travel
					   (not when standing still and shooting) */
					if(slot >= 0 && slot < k_maximum_bots &&
						control.throttle.i > 0.1f && movement_distance > 3.0f &&
						campaign_slow_ticks[slot] >= 15 &&
						campaign_jump_cooldown[slot] <= 0)
					{
						control.control_flags |= static_cast<Yelo::word_flags>(
							1UL << Yelo::Flags::_unit_control_jump_bit);
						campaign_slow_ticks[slot] = 15;
						campaign_jump_cooldown[slot] = 45;
					}

					/* §123 aggression: a visible enemy < 30 u makes every bot
					   press the attack, stopping only at 3.5 u (clean
					   bursts without hugging the target) */
					if(best_distance < 30.0f)
					{
						if(best_distance <= 3.5f)
						{
							control.throttle.i = 0.0f;
						}
						else if(control.throttle.i < 0.8f)
							control.throttle.i = 0.8f;
					}

					/* §122: sideways correction only in combat; outside it
					   the bots walk straight (no robotic strafing) */
					if(best_distance < 25.0f)
					{
						float nearest = 3.2f;
						float away = 0.0f;
						for(int32 other = 0; other < k_maximum_bots; other++)
						{
							if(other == slot || g_campaign_bot_units[other].IsNull())
								continue;
							auto* ally = Yelo::blam::object_get_and_verify_type<
							    Yelo::Objects::s_unit_datum>(g_campaign_bot_units[other]);
							if(!ally)
								continue;
							const float dx = ally->object.position.x - unit->object.position.x;
							const float dy = ally->object.position.y - unit->object.position.y;
							const float dist = std::sqrt(dx*dx + dy*dy);
							if(dist < nearest)
							{
								nearest = dist;
								const float side = (dx * unit->object.forward.j -
								                    dy * unit->object.forward.i) >= 0.0f ? -1.0f : 1.0f;
								away = side;
							}
						}
						if(away != 0.0f)
						{
							/* §123 soft repulsion added to the destination
							   vector (path_obstacle_avoidance.c style): it
							   steers, never cancels the advance */
							control.throttle.j += away * 0.35f;
							if(control.throttle.i < 0.4f)
								control.throttle.i = 0.4f;
						}
					}

					/* §150 (1) soft ally repulsion < 1.35 u: adds to the
					   movement vector only, never to facing/aiming */
					{
						float fdx = 0.0f, fdy = 0.0f;
						const float ufx = unit->object.forward.i;
						const float ufy = unit->object.forward.j;
						float flen = std::sqrt(ufx*ufx + ufy*ufy);
						if(flen < 0.001f) flen = 1.0f;
						const float nfx = ufx / flen, nfy = ufy / flen;
						const float rx = -nfy, ry = nfx;
						for(int32 other = -1; other < k_maximum_bots; other++)
						{
							if(other == slot)
								continue;
							float ox, oy;
							if(other < 0)
							{
								ox = human_world.x;
								oy = human_world.y;
							}
							else
							{
								if(g_campaign_bot_units[other].IsNull())
									continue;
								auto* ally = Yelo::blam::object_get_and_verify_type<
								    Yelo::Objects::s_unit_datum>(g_campaign_bot_units[other]);
								if(!ally)
									continue;
								ox = ally->object.position.x;
								oy = ally->object.position.y;
							}
							const float dx = unit->object.position.x - ox;
							const float dy = unit->object.position.y - oy;
							const float dist = std::sqrt(dx*dx + dy*dy);
							if(dist > 0.001f && dist < 1.35f)
							{
								const float push = (1.35f - dist) * 0.8f;
								fdx += dx / dist * push;
								fdy += dy / dist * push;
							}
						}
						if(fdx != 0.0f || fdy != 0.0f)
						{
							control.throttle.i += fdx * nfx + fdy * nfy;
							control.throttle.j += fdx * rx + fdy * ry;
							if(control.throttle.i < -1.0f) control.throttle.i = -1.0f;
							if(control.throttle.i > 1.0f) control.throttle.i = 1.0f;
							if(control.throttle.j < -1.0f) control.throttle.j = -1.0f;
							if(control.throttle.j > 1.0f) control.throttle.j = 1.0f;
						}
					}

					/* §150 (2) progress-based unstuck with anti-loop locks */
					if(slot >= 0 && slot < k_maximum_bots)
					{
						if(g_unstuck_cooldown[slot] > 0) g_unstuck_cooldown[slot]--;
						if(g_unstuck_off[slot] > 0) g_unstuck_off[slot]--;
						if(g_unstuck_ticks[slot] > 0)
						{
							control.throttle.j = g_unstuck_sign[slot] * 0.8f;
							if(g_unstuck_ticks[slot] == 15)
							{
								/* jump only on the first tick and only if
								   solid walkable ground is confirmed */
								const float pz = unit->object.position.z;
								const float jf[3] = { unit->object.position.x,
								                      unit->object.position.y, pz + 0.45f };
								const float jt[3] = { unit->object.position.x,
								                      unit->object.position.y, pz - 1.85f };
								float hit[3], normal[3];
								if(opence_bots_raycast_surface(jf, jt, hit, normal) &&
								   normal[2] >= 0.62f)
									control.control_flags |= static_cast<Yelo::word_flags>(
										1UL << Yelo::Flags::_unit_control_jump_bit);
							}
							g_unstuck_ticks[slot]--;
							if(g_unstuck_ticks[slot] == 0)
								g_unstuck_cooldown[slot] = 90;
						}
						else if(g_unstuck_off[slot] <= 0 && best_distance >= 25.0f &&
						   control.throttle.i > 0.3f &&
						   (Yelo::blam::game_time_get() % 25) == 0)
						{
							const float mdx = unit->object.position.x - g_unstuck_start[slot][0];
							const float mdy = unit->object.position.y - g_unstuck_start[slot][1];
							const float moved = std::sqrt(mdx*mdx + mdy*mdy);
							if(moved < 0.25f)
							{
								if(g_unstuck_attempts[slot] > 0 && moved < 0.5f)
									g_unstuck_attempts[slot]++;
								else
									g_unstuck_attempts[slot] = 1;
								if(g_unstuck_attempts[slot] >= 2)
								{
									g_unstuck_off[slot] = 120;
									g_unstuck_attempts[slot] = 0;
								}
								g_unstuck_ticks[slot] = 15;
								g_unstuck_sign[slot] = (slot & 1) ? 0.8f : -0.8f;
								CampaignLog("[CAMPAIGN] bot %d unstuck (cooldown %d, off %d)",
									slot, g_unstuck_cooldown[slot], g_unstuck_off[slot]);
							}
							g_unstuck_start[slot][0] = unit->object.position.x;
							g_unstuck_start[slot][1] = unit->object.position.y;
						}
					}

					/* §146: peace = straight walk + 360° guard on arrival;
					   combat = sustained lateral hold, never tick-by-tick */
					{
						const float dgx = goal_x - unit->object.position.x;
						const float dgy = goal_y - unit->object.position.y;
						const float goal_dist = std::sqrt(dgx*dgx + dgy*dgy);
						if(best_distance >= 25.0f)
						{
							control.throttle.j = 0.0f;
							if(goal_dist < 1.6f)
							{
								control.throttle.i = 0.0f;
								g_watch_yaw[slot] += 0.035f;   /* ~2°/tick */
								const float wy = g_watch_yaw[slot];
								control.facing_vector.i = std::cos(wy);
								control.facing_vector.j = std::sin(wy);
								control.facing_vector.k = 0.0f;
								control.aiming_vector = control.facing_vector;
								control.looking_vector = control.facing_vector;
							}
						}
						else
						{
							if(g_strafe_hold[slot] <= 0)
							{
								g_strafe_hold[slot] = 50 +
								    static_cast<int32>((Yelo::blam::game_time_get() + slot * 37) % 46);
								g_strafe_sign[slot] = (g_strafe_sign[slot] == 0.0f) ?
								    ((slot & 1) ? 0.65f : -0.65f) : 0.0f;
							}
							else
								g_strafe_hold[slot]--;
							control.throttle.j = g_strafe_sign[slot];
						}

						/* §148 walkable ground: 3 down rays 2.2 u ahead at
						   0/±25° with relaxed thresholds. Only the centre or
						   BOTH sides failing blocks the advance; one bad side
						   just steers 0.15 rad toward the free side. */
						bool rays_ok[3] = { false, false, false };
						const float fx0 = unit->object.forward.i;
						const float fy0 = unit->object.forward.j;
						const float flen = std::sqrt(fx0*fx0 + fy0*fy0);
						const float nfx = flen > 0.001f ? fx0 / flen : 1.0f;
						const float nfy = flen > 0.001f ? fy0 / flen : 0.0f;
						static const float k_fan[3] = { 0.0f, 0.4363f, -0.4363f };
						for(int32 r = 0; r < 3; r++)
						{
							const float ca = std::cos(k_fan[r]), sa = std::sin(k_fan[r]);
							const float dx = nfx * ca - nfy * sa;
							const float dy = nfx * sa + nfy * ca;
							const float px = unit->object.position.x + dx * 2.2f;
							const float py = unit->object.position.y + dy * 2.2f;
							const float pz = unit->object.position.z;
							/* §149: start above the floor triangle and only
							   probe 2.30 u down, avoiding interior false hits */
							const float gfrom[3] = { px, py, pz + 0.45f };
							const float gto[3] = { px, py, pz - 1.85f };
							float hit[3] = { 0.0f, 0.0f, 0.0f };
							float normal[3] = { 0.0f, 0.0f, 0.0f };
							rays_ok[r] = opence_bots_raycast_surface(gfrom, gto, hit, normal) &&
							             normal[2] >= 0.62f &&
							             unit->object.position.z - hit[2] <= 1.85f;
						}
						if(g_ledge_turn_cooldown[slot] > 0)
							g_ledge_turn_cooldown[slot]--;

						/* §159E: the ledge check is NEVER disabled. If it keeps
						   detecting a cliff it brakes and steers toward the
						   safe nav goal instead of walking off the edge. */
						g_ledge_off[slot] = 0;
						{
							const bool blocked = !rays_ok[0] || (!rays_ok[1] && !rays_ok[2]);
							/* 159T: horizontal sprint needs to know if the bot is
							   on solid ground and if the next step is a cliff */
							ledge_blocked_tick = blocked;
							ground_tick = rays_ok[0];
							const bool enemy_valid = best_distance < 25.0f;
							if(blocked && g_ledge_turn_cooldown[slot] <= 0)
							{
								g_ledge_turn_cooldown[slot] = 35;
								/* anti-spin counter, now only informational */
								const float mdx = unit->object.position.x - g_ledge_spin_pos[slot][0];
								const float mdy = unit->object.position.y - g_ledge_spin_pos[slot][1];
								const float moved = std::sqrt(mdx*mdx + mdy*mdy);
								if(g_ledge_spins[slot] > 0 && moved < 1.0f)
									g_ledge_spins[slot]++;
								else
									g_ledge_spins[slot] = 1;
								g_ledge_spin_pos[slot][0] = unit->object.position.x;
								g_ledge_spin_pos[slot][1] = unit->object.position.y;
								g_ledge_spin_pos[slot][2] = unit->object.position.z;
								if(g_ledge_spins[slot] >= 3)
								{
									g_ledge_spins[slot] = 0;
									/* no disabling: brake every time and point at
									   the goal so the next tick walks away from
									   the edge */
									CampaignLog("[CAMPAIGN] ledge at bot %d: braking, steering to the goal (check kept)",
										slot);
								}
								/* block only on the detection tick */
								control.throttle.i = 0.0f;
								control.throttle.j = 0.0f;
								/* combat aim wins: never overwrite the yaw
								   while an enemy is being fought */
								if(!enemy_valid)
								{
									float gx = goal_x - unit->object.position.x;
									float gy = goal_y - unit->object.position.y;
									const float gl = std::sqrt(gx*gx + gy*gy);
									if(gl > 0.5f)
									{
										gx /= gl;
										gy /= gl;
									}
									else
									{
										gx = -nfy;
										gy = nfx;
									}
									control.facing_vector.i = gx;
									control.facing_vector.j = gy;
									control.facing_vector.k = 0.0f;
									control.aiming_vector = control.facing_vector;
									control.looking_vector = control.facing_vector;
								}
							}
							else if(!rays_ok[1] || !rays_ok[2])
							{
								/* one side bad: keep walking, steer 0.15 rad
								   toward the free side (cooldown-limited) */
								if(g_ledge_turn_cooldown[slot] <= 0 && !enemy_valid)
								{
									const float turn = (!rays_ok[1]) ? -0.15f : 0.15f;
									const float ca = std::cos(turn), sa = std::sin(turn);
									control.facing_vector.i = nfx * ca - nfy * sa;
									control.facing_vector.j = nfx * sa + nfy * ca;
									control.facing_vector.k = 0.0f;
									control.aiming_vector = control.facing_vector;
									control.looking_vector = control.facing_vector;
									g_ledge_turn_cooldown[slot] = 35;
								}
							}
						}
					}

					/* §151 tactical: grenade evasion, weapon pickup, melee /
					   explosive safety and safe grenade throws */
					if(slot >= 0 && slot < k_maximum_bots)
					{
						if(g_grenade_cooldown[slot] > 0) g_grenade_cooldown[slot]--;
						if(g_melee_cooldown[slot] > 0) g_melee_cooldown[slot]--;
						if(g_pickup_cooldown[slot] > 0) g_pickup_cooldown[slot]--;

						/* 1) dodge nearby frag/plasma grenades for 20 ticks */
						if(g_evade_ticks[slot] > 0)
						{
							g_evade_ticks[slot]--;
							control.throttle.i = 0.7f;
							control.throttle.j = g_evade_sign[slot] * 0.9f;
						}
						else
						{
							auto& headers = Yelo::Objects::ObjectHeader();
							for(int32 i = 0; i < headers.Header.max_datum; i++)
							{
								auto& header = headers.Datums()[i];
								if(!header.GetHeader())
									continue;
								const Yelo::datum_index idx = Yelo::datum_index::Create(
								    static_cast<int16>(i), static_cast<int16>(header.GetHeader()));
								auto* obj = Yelo::blam::object_try_and_get_and_verify_type(
								    idx, 1UL << Yelo::Enums::_object_type_projectile);
								if(!obj)
									continue;
								const char* tname = Yelo::blam::tag_get_name(obj->definition_index);
								if(!tname || (!strstr(tname, "frag") && !strstr(tname, "plasma")))
									continue;
								const float dx = obj->position.x - unit->object.position.x;
								const float dy = obj->position.y - unit->object.position.y;
								if(std::sqrt(dx*dx + dy*dy) < 3.5f)
								{
									g_evade_ticks[slot] = 20;
									g_evade_sign[slot] = (slot & 1) ? 0.9f : -0.9f;
									break;
								}
							}
						}

						/* 2) melee at point blank / explosive weapon safety */
						if(target && best_distance < 4.2f)
						{
							const Yelo::datum_index weapon = unit->unit.weapon_object_indices[0];
							const char* wname = nullptr;
							if(!weapon.IsNull())
							{
								auto* w = Yelo::blam::object_get_and_verify_type<
								    Yelo::Objects::s_weapon_datum>(weapon);
								if(w)
									wname = Yelo::blam::tag_get_name(w->object.definition_index);
							}
							const bool explosive = wname &&
							    (strstr(wname, "rocket") || strstr(wname, "fuel") ||
							     strstr(wname, "flak"));
							Yelo::real_vector3d to_enemy = {
							    target->object.position.x - unit->object.position.x,
							    target->object.position.y - unit->object.position.y,
							    target->object.position.z - unit->object.position.z };
							const float elen = std::sqrt(to_enemy.i*to_enemy.i +
							    to_enemy.j*to_enemy.j + to_enemy.k*to_enemy.k);
							float dot = 0.0f;
							if(elen > 0.001f)
								dot = (to_enemy.i*unit->object.forward.i +
								       to_enemy.j*unit->object.forward.j +
								       to_enemy.k*unit->object.forward.k) / elen;
							if(best_distance < 1.45f && dot > 0.7f &&
							   g_melee_cooldown[slot] <= 0)
							{
								control.control_flags |= static_cast<Yelo::word_flags>(
									1UL << Yelo::Flags::_unit_control_melee_bit);
								g_melee_cooldown[slot] = 35;
							}
							if(explosive)
							{
								control.control_flags &= ~static_cast<Yelo::word_flags>(
									1UL << Yelo::Flags::_unit_control_primary_trigger_bit);
								control.primary_trigger = 0.0f;
								if(best_distance >= 1.6f)
									control.throttle.i = -0.8f;   /* back off */
							}
						}

						/* 3) pick up a nearby loose weapon when empty */
						if(g_pickup_cooldown[slot] <= 0 &&
						   (Yelo::blam::game_time_get() % 30) == 0 &&
						   unit->unit.weapon_object_indices[0].IsNull())
						{
							auto& headers = Yelo::Objects::ObjectHeader();
							for(int32 i = 0; i < headers.Header.max_datum; i++)
							{
								auto& header = headers.Datums()[i];
								if(!header.GetHeader())
									continue;
								const Yelo::datum_index idx = Yelo::datum_index::Create(
								    static_cast<int16>(i), static_cast<int16>(header.GetHeader()));
								auto* w = Yelo::blam::object_get_and_verify_type<
								    Yelo::Objects::s_weapon_datum>(idx);
								if(!w || !w->object.player_index.IsNull())
									continue;
								const float dx = w->object.position.x - unit->object.position.x;
								const float dy = w->object.position.y - unit->object.position.y;
								const float dz = w->object.position.z - unit->object.position.z;
								const float d = std::sqrt(dx*dx + dy*dy + dz*dz);
								if(d > 2.5f)
									continue;
								const float from2[3] = { unit->object.position.x,
								                         unit->object.position.y,
								                         unit->object.position.z + 0.5f };
								const float to2[3] = { w->object.position.x, w->object.position.y,
								                       w->object.position.z };
								if(!opence_bots_segment_clear(from2, to2, unit_index.index, -1, -1))
									continue;
								if(d < 1.2f)
								{
									control.control_flags |= static_cast<Yelo::word_flags>(
										1UL << Yelo::Flags::_unit_control_action_bit);
									g_pickup_cooldown[slot] = 90;
								}
								break;
							}
						}

						/* 4) safe grenade throw, 6..18 u, allies clear */
						if(target && g_grenade_cooldown[slot] <= 0 &&
						   best_distance >= 6.0f && best_distance <= 18.0f &&
						   (unit->unit.grenade_counts[0] > 0 || unit->unit.grenade_counts[1] > 0))
						{
							bool area_clear = true;
							int32 human_index2 = -1;
							const Yelo::Players::s_player_datum* hp = LocalPlayer(&human_index2);
							const Yelo::datum_index human_u = hp ? hp->slave_unit_index
							                                     : Yelo::datum_index::null;
							for(int32 a = -1; a < k_maximum_bots && area_clear; a++)
							{
								Yelo::real_point3d pos;
								if(a < 0)
								{
									if(human_unit)
										pos = human_world;
									else
										continue;
								}
								else
								{
									if(a == slot || g_campaign_bot_units[a].IsNull())
										continue;
									auto* ally = Yelo::blam::object_get_and_verify_type<
									    Yelo::Objects::s_unit_datum>(g_campaign_bot_units[a]);
									if(!ally)
										continue;
									pos = ally->object.position;
								}
								const float dx = pos.x - target->object.position.x;
								const float dy = pos.y - target->object.position.y;
								const float dz = pos.z - target->object.position.z;
								if(std::sqrt(dx*dx + dy*dy + dz*dz) < 5.5f)
									area_clear = false;
							}
							if(area_clear)
							{
								control.control_flags |= static_cast<Yelo::word_flags>(
									1UL << Yelo::Flags::_unit_control_grenade_bit);
								g_grenade_cooldown[slot] = 180;
							}
						}
					}

					/* §153: primary trigger driven by the live weapon
					   physics (heat, charging, rof and deviation) */
					if(slot >= 0 && slot < k_maximum_bots && target)
					{
						Ballistics::s_weapon_info wi;
						if(Ballistics::GetWeaponInfo(unit, &wi) && wi.valid)
						{
							bool fire = true;
							/* §155: never fire without a clear LOS this tick
							   (tracking memory still allows advancing) */
							if(!line_of_sight)
								fire = false;
							if(wi.explosive && best_distance < 4.2f)
								fire = false;                       /* §151 safety */
							else if(wi.charging_time > 0.0f)
							{
								/* §154: force a release and keep the trigger
								   up for 2 ticks before a new charge */
								int32 need = static_cast<int32>(wi.charging_time * 30.0f);
								if(need < 12) need = 12;
								if(need > 30) need = 30;
								if(g_charge_hold[slot] > 0)
								{
									g_charge_hold[slot]--;
									fire = false;
								}
								else
								{
									g_charge_ticks[slot]++;
									if(g_charge_ticks[slot] >= need ||
									   best_distance < 5.0f)
									{
										g_charge_ticks[slot] = 0;
										g_charge_hold[slot] = 2;
										fire = false;             /* release */
									}
								}
							}
							else if(wi.overheated ||
							        (wi.overheated_threshold > 0.0f &&
							         wi.heat >= 0.82f * wi.overheated_threshold))
								fire = false;
							else if(wi.heat > wi.heat_recovery_threshold &&
							        wi.rounds_per_second <= 4.5f)
								fire = false;
							else if(wi.rounds_per_second > 0.0f &&
							        wi.rounds_per_second <= 4.5f)
							{
								/* semi-auto: pulse so every shot registers */
								int32 ticks = static_cast<int32>(
								    30.0f / (wi.rounds_per_second > 0.1f ?
								             wi.rounds_per_second : 0.1f));
								if(ticks < 2) ticks = 2;
								g_semi_ticks[slot]++;
								fire = (g_semi_ticks[slot] % (ticks * 2)) < ticks;
							}
							else if(best_distance > 8.0f)
							{
								/* automatic at range: 12-18 ON / 6-8 OFF */
								g_burst_ticks[slot]++;
								const int32 phase = g_burst_ticks[slot] % 24;
								fire = phase < 16;
							}

							/* §154 absolute friendly fire: never if the
							   aim ray crosses the human or an ally */
							if(fire && target)
							{
								const float eye2[3] = { unit->object.position.x,
								                        unit->object.position.y,
								                        unit->object.position.z +
								                            Ballistics::EyeHeight(unit, unit->object.definition_index) };
								const float aim2[3] = { target->object.position.x,
								                        target->object.position.y,
								                        target->object.position.z };
								if(human_unit)
								{
									const float hp[3] = { human_world.x,
									                      human_world.y,
									                      human_world.z + 0.6f };
									if(PointSegmentDistance(hp, eye2, aim2) < 1.15f)
										fire = false;
								}
								for(int32 a = 0; a < k_maximum_bots && fire; a++)
								{
									if(a == slot || g_campaign_bot_units[a].IsNull())
										continue;
									auto* ally = Yelo::blam::object_get_and_verify_type<
									    Yelo::Objects::s_unit_datum>(g_campaign_bot_units[a]);
									if(!ally)
										continue;
									const float ap[3] = { ally->object.position.x,
									                      ally->object.position.y,
									                      ally->object.position.z + 0.6f };
									if(PointSegmentDistance(ap, eye2, aim2) < 1.15f)
										fire = false;
								}
							}

							if(fire)
							{
								control.control_flags |= static_cast<Yelo::word_flags>(
									1UL << Yelo::Flags::_unit_control_primary_trigger_bit);
								control.primary_trigger = 1.0f;
							}
							else
							{
								/* §155: clear every fire bit on cancel */
								control.control_flags &= ~static_cast<Yelo::word_flags>(
									(1UL << Yelo::Flags::_unit_control_primary_trigger_bit) |
									(1UL << Yelo::Flags::_unit_control_grenade_bit) |
									(1UL << Yelo::Flags::_unit_control_melee_bit));
								control.primary_trigger = 0.0f;
							}
						}
					}

					/* §107 global ravine guard: project the bot 1.6 u along
					   its desired velocity and test for solid ground 2.5 u
					   below. No ground => cancel the advance and pull the
					   formation point back towards the human. */
					{
						float dir[3] = { unit->object.transitional_velocity.i,
						                 unit->object.transitional_velocity.j,
						                 unit->object.transitional_velocity.k };
						float length = std::sqrt(dir[0]*dir[0] + dir[1]*dir[1] + dir[2]*dir[2]);
						if(length < 0.001f)
						{
							dir[0] = unit->object.forward.i;
							dir[1] = unit->object.forward.j;
							dir[2] = unit->object.forward.k;
							length = std::sqrt(dir[0]*dir[0] + dir[1]*dir[1] + dir[2]*dir[2]);
						}
						if(length > 0.001f)
						{
							dir[0] /= length; dir[1] /= length; dir[2] /= length;
							const float probe[3] = {
								unit->object.position.x + dir[0] * 1.6f,
								unit->object.position.y + dir[1] * 1.6f,
								unit->object.position.z + 0.5f
							};
							const float down[3] = { probe[0], probe[1], probe[2] - 2.5f };
							const bool ground = !opence_bots_segment_clear(
							    probe, down, unit_index.index, -1, -1);
							if(!ground)
							{
								/* §158X: the low probe hits the slope of a ramp. If the
								   chest/head height ahead is clear it is a ramp, not a
								   cliff: push forward and hop, never reverse or snap. */
								const float high[3] = {
									unit->object.position.x + dir[0] * 1.6f,
									unit->object.position.y + dir[1] * 1.6f,
									unit->object.position.z + 1.15f
								};
								const float high_to[3] = { high[0], high[1], high[2] };
								(void)high_to;
								const float ahead[3] = {
									high[0] + dir[0] * 0.6f, high[1] + dir[1] * 0.6f, high[2]
								};
								const bool ramp_ahead = !opence_bots_segment_clear(
								    high, ahead, unit_index.index, -1, -1);
								if(ramp_ahead)
								{
									control.throttle.i = 1.0f;
									control.throttle.j = 0.0f;
									if(slot >= 0 && slot < k_maximum_bots &&
									   campaign_jump_cooldown[slot] <= 0)
									{
										control.control_flags |= static_cast<Yelo::word_flags>(
											1UL << Yelo::Flags::_unit_control_jump_bit);
										campaign_jump_cooldown[slot] = 45;
									}
								}
								else
								{
								control.throttle.i = -0.3f;
								control.throttle.j = 0.0f;
								control.throttle.k = 0.0f;
								const float hx = human_world.x - unit->object.position.x;
								const float hy = human_world.y - unit->object.position.y;
								const float hz = human_world.z - unit->object.position.z;
								float hl = std::sqrt(hx*hx + hy*hy + hz*hz);
								if(hl > 0.001f)
								{
									control.facing_vector.i = hx / hl;
									control.facing_vector.j = hy / hl;
									control.facing_vector.k = hz / hl;
									control.aiming_vector = control.facing_vector;
									control.looking_vector = control.facing_vector;
								}
								}
							}
						}
					}

					/* §156: the volumetric sensor and the Lua-supplied BSP
					   waypoint are additive: both are inert in combat (>=25 u
					   enemy) and never touch the §149-§155 firing logic. */
					/* §157: pass the handle so the bridge can reject the
					   local player's unit before casting any ray */
					/* §158P (F1.1): the campaign slot is published to the bridge so
					   Lua sees e.slot == the 0..15 slot of this loop */
					LuaBridge::SetBotSlotForUnit(unit_index.handle, slot);
					LuaBridge::SensorTick(slot, unit_index.handle, unit, best_distance, &control);
					LuaBridge::ApplyNavGoal(slot, unit, best_distance, &control);

					/* §158P (F1.2): the Lua masters' think override is consumed
					   here too: campaign bots have no player datum, so the MP
					   pipeline (InjectActions) never reaches them. Merged before
					   the Forge freeze, so Forge still wins. */
					if(Lua::AnyScriptEnabled())
					{
						Lua::s_think_override ov;
						if(Lua::OnBotThink(slot, slot, unit_index.handle, &ov) && ov.has)
						{
							if(ov.move_x != 0.0f) control.throttle.i = ov.move_x;
							if(ov.move_y != 0.0f) control.throttle.j = ov.move_y;
							if(ov.yaw != 0.0f || ov.pitch != 0.0f)
							{
								const float cy = std::cos(ov.yaw), sy = std::sin(ov.yaw);
								const float cp = std::cos(ov.pitch), sp = std::sin(ov.pitch);
								Yelo::real_vector3d facing = {};
								facing.i = cy * cp;
								facing.j = sy * cp;
								facing.k = sp;
								control.facing_vector = facing;
								control.aiming_vector = facing;
								control.looking_vector = facing;
							}
							if(ov.fire)
							{
								/* §159D: a script cannot pull the trigger
								   toward the human either: same gate as the
								   brain (valid enemy + aligned + no human in
								   the near cone) */
								if(FireGateClear(unit, target, human_unit, target_absolute) &&
								   (slot < 0 || slot >= k_maximum_bots ||
								    Yelo::blam::game_time_get() >= g_bot_fire_holdoff_until[slot]))
								{
									control.control_flags |= static_cast<Yelo::word_flags>(
										1UL << Yelo::Flags::_unit_control_primary_trigger_bit);
									control.primary_trigger = 1.0f;
								}
							}
							if(ov.jump)
								control.control_flags |= static_cast<Yelo::word_flags>(
									1UL << Yelo::Flags::_unit_control_jump_bit);
							if(ov.action)
								control.control_flags |= static_cast<Yelo::word_flags>(
									1UL << Yelo::Flags::_unit_control_action_bit);
						}
					}

					if(g_forge_active)
					{
						/* §143: Forge Mode freezes our bots too */
						memset(&control, 0, sizeof(control));
					}
					DeliverControl(unit, unit_index, control);

					/* and the same fields the engine itself writes when it
					   applies an s_player_action: unit_control alone only
					   copies them for a network server, so a local campaign
					   unit needs the datum fields written directly */
					unit->unit.throttle.i = control.throttle.i;
					unit->unit.throttle.j = control.throttle.j;
					unit->unit.throttle.k = 0.0f;
					unit->unit.desired_facing_vector = control.facing_vector;
					unit->unit.desired_aiming_vector = control.aiming_vector;
					unit->unit.aiming_vector = control.aiming_vector;
					unit->unit.looking_vector = control.looking_vector;
					unit->unit.primary_trigger = control.primary_trigger;
					unit->unit.control_flags = control.control_flags;
					unit->unit.aiming_speed = 1;

					/* 159T: horizontal escort sprint. Only X/Y of the object
					   velocity are scaled (Z is never touched) and only while the
					   bot is on the ground, pushing forward and with no cliff in
					   front. With the player driving the teleport is suspended,
					   so the squad needs this to keep up with the vehicle. */
					if(ground_tick && !ledge_blocked_tick && control.throttle.i > 0.5f)
					{
						const float hdx = unit->object.position.x - human_world.x;
						const float hdy = unit->object.position.y - human_world.y;
						const float human_distance = std::sqrt(hdx*hdx + hdy*hdy);

						float mult = 1.0f;
						float cap = 0.0f;
						if(human_in_vehicle)
						{
							mult = 1.7f;
							cap = 11.0f;
						}
						else if(human_distance > 8.0f)
						{
							mult = 1.25f;
							cap = 8.0f;
						}

						if(mult > 1.0f)
						{
							float& vi = unit->object.transitional_velocity.i;
							float& vj = unit->object.transitional_velocity.j;
							vi *= mult;
							vj *= mult;
							const float speed = std::sqrt(vi*vi + vj*vj);
							if(cap > 0.0f && speed > cap)
							{
								const float k = cap / speed;
								vi *= k;
								vj *= k;
							}
						}
					}

					/* a freshly created biped must not start asleep */
					unit->unit.flags |= 1UL << Yelo::Flags::_unit_controllable_bit;
					unit->unit.flags &= ~(1UL << Yelo::Flags::_unit_suspended_bit);
					unit->object.flags &= ~(1UL << Yelo::Flags::_object_at_reset_bit);
					/* bit 0: actively controlled (the engine reads the
					   unit's control data for a biped with no player/actor) */
					Yelo::blam::unit_set_actively_controlled(unit_index, true);

					if(processed == 0)
					{
						sample_before_throttle = before_throttle;
						sample_after_throttle = unit->unit.throttle.i;
						sample_flags = unit->unit.flags;
						sample_ai = has_ai;
						sample_player = has_player;
					}
					processed++;
				}

				{
					static DWORD last_control_log = 0;
					const DWORD wall = GetTickCount();
					if(last_control_log == 0 || wall - last_control_log >= 1000)
					{
						last_control_log = wall;
						CampaignLog("[CAMPAIGN] CampaignControlTick: %d units | sample thr %.2f -> %.2f | flags 0x%08X | ai %d player %d | tick %ld",
							processed, sample_before_throttle, sample_after_throttle,
							static_cast<unsigned long>(sample_flags),
							sample_ai ? 1 : 0, sample_player ? 1 : 0,
							Yelo::blam::game_time_get());
					}
				}
			}

			/* the control data of a bot that has no action this tick: it
			   stands still, but keeps the facing it had (OpenCE does the
			   same, players.c: the inhibited control data) */
			static void ApplyInhibitedControl(Yelo::Objects::s_unit_datum* unit, Yelo::datum_index unit_index)
			{
				Yelo::Objects::s_unit_control_data control = {};

				control.animation_state = 3; /* _unit_animation_state_in_combat */
				control.aiming_speed = 0;
				control.control_flags = 0;
				control.weapon_index = -1; /* keep the weapon it has */
				control.grenade_index = -1;
				control.zoom_index = -1;
				if(unit)
				{
					control.facing_vector = unit->unit.desired_facing_vector;
					control.aiming_vector = unit->unit.desired_aiming_vector;
					memcpy(&control.looking_vector, &unit->unit.looking_angles, sizeof(control.looking_vector));
				}

				if(g_forge_active)
					{
						/* §143: Forge Mode freezes our bots too */
						memset(&control, 0, sizeof(control));
					}
					DeliverControl(unit, unit_index, control);
			}

			/* the ghost-bot evidence: the human's own unit and the last time
			   each diagnostic was written (so a condition that persists a
			   whole game cannot fill the disk, while its first occurrence is
			   still logged immediately) */
			static DWORD g_trace_units_time = 0;
			static DWORD g_trace_collision_time = 0;
			static DWORD g_trace_human_action_time = 0;
			static DWORD g_trace_attack_time[k_maximum_bots] = {0};
			/* the item layer's "wants" trace, once per bot per couple of seconds */
			static DWORD g_trace_want_time[k_maximum_bots] = {0};
			/* the vehicle layer's trace */
			static DWORD g_trace_vehicle_time[k_maximum_bots] = {0};

			/* the un-stick of a bot that cannot advance (the anti-jump) */
			static float g_unstick_last_position[k_maximum_bots][3];
			static bool g_unstick_has_last[k_maximum_bots];
			static int32 g_unstick_stuck_ticks[k_maximum_bots];
			static int32 g_unstick_strafe_ticks[k_maximum_bots];
			static float g_unstick_strafe_direction[k_maximum_bots] = {0};
			static int32 g_collision_events = 0;

			/* once per [interval] milliseconds, whatever calls it (the frame
			   update, the server's hook or the client's hook) */
			static bool TraceDue(DWORD& last_time, DWORD interval = 1000)
			{
				const DWORD now = GetTickCount();
				if(last_time != 0 && now - last_time < interval)
					return false;
				last_time = now;
				return true;
			}

			/* the name of a definition, for the item layer's trace */
			static const char* DefinitionName(unsigned long definition)
			{
				Yelo::datum_index tag_index;
				const char* name;

				if(definition == 0)
					return "?";

				tag_index = definition;
				name = Yelo::blam::tag_try_get_name(tag_index);
				return name ? name : "?";
			}

			static void InjectActions()
			{
				auto& players = Yelo::Players::Players();

				/* the human player and its unit: the fixed reference the
				   ghost-bot evidence is measured against */
				int32 human_player_index = -1;
				const Yelo::Players::s_player_datum* human_player = LocalPlayer(&human_player_index);
				const Yelo::datum_index human_unit_index = human_player ?
					human_player->slave_unit_index : Yelo::datum_index::null;
				auto* human_unit = human_unit_index.IsNull() ? nullptr :
					Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(human_unit_index);

				/* whatever the bots' brain wrote at the human's slot: an
				   action there means the vendored brain treats the human as a
				   bot (its machine index read as a bot's), which is the
				   shortest way for a bot's controls to reach the human's unit */
				if(human_player && !g_actions.empty())
				{
					struct opence_player_action human_action;
					const bool human_has_action = GetPlayerAction(Yelo::datum_index::Create(
						static_cast<Yelo::datum_index::index_t>(human_player_index),
						human_player->GetHeader()), human_action);

					if(human_has_action && TraceDue(g_trace_human_action_time))
					{
						TraceFile(true,
							"[COLLISION] bots.c wrote an action for the HUMAN player %d "
							"(machine %d, team %d): flags 0x%lx trigger %.1f melee %d "
							"| the bots think the human is one of them",
							human_player_index,
							static_cast<int>(human_player->network_player.machine_index),
							static_cast<int>(human_player->team_index),
							human_action.control_flags,
							human_action.primary_trigger,
							(human_action.control_flags & (1UL << Yelo::Flags::_unit_control_melee_bit)) != 0 ? 1 : 0);
					}
				}

				for(int32 index = 0; index < players.Header.max_datum; index++)
				{
					auto& player = players.Datums()[index];
					if(player.GetHeader() == 0 || !IsBotPlayer(player) || player.slave_unit_index.IsNull())
						continue;

					const Yelo::datum_index player_index = Yelo::datum_index::Create(
						static_cast<Yelo::datum_index::index_t>(index), player.GetHeader());
					struct opence_player_action action;
					bool has_action = GetPlayerAction(player_index, action);

					/* un-stick: a bot that barely moved for 45 ticks (a door, a
					   ramp) drops its cached path, strafes sideways and tries
					   again, instead of jumping against the same wall */
					{
						auto* unstick_unit = Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(
							player.slave_unit_index);
						const int32 slot_state = player.network_player.machine_index - FirstBotMachine();

						if(unstick_unit && slot_state >= 0 && slot_state < k_maximum_bots)
						{
							const float px = unstick_unit->object.position.x;
							const float py = unstick_unit->object.position.y;
							const float pz = unstick_unit->object.position.z;

							if(g_unstick_has_last[slot_state])
							{
								const float dx = px - g_unstick_last_position[slot_state][0];
								const float dy = py - g_unstick_last_position[slot_state][1];
								const float dz = pz - g_unstick_last_position[slot_state][2];

								if((dx*dx + dy*dy + dz*dz) < (0.8f * 0.8f))
									g_unstick_stuck_ticks[slot_state]++;
								else
									g_unstick_stuck_ticks[slot_state] = 0;
							}

							g_unstick_last_position[slot_state][0] = px;
							g_unstick_last_position[slot_state][1] = py;
							g_unstick_last_position[slot_state][2] = pz;
							g_unstick_has_last[slot_state] = true;

							if(g_unstick_stuck_ticks[slot_state] >= 45)
							{
								g_unstick_stuck_ticks[slot_state] = 0;
								g_unstick_strafe_ticks[slot_state] = 20;
								g_unstick_strafe_direction[slot_state] =
									g_unstick_strafe_direction[slot_state] > 0.0f ? -1.0f : 1.0f;

								Map::InvalidatePathForBot(slot_state);

								if(TraceDue(g_trace_want_time[slot_state], 2000))
									TraceFile(true, "bot %d stuck: path dropped, strafing %+.0f for 20 ticks",
										slot_state, g_unstick_strafe_direction[slot_state]);
							}
						}
					}

					auto* unit = Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(
						player.slave_unit_index);
					if(!unit)
						continue;

					const int32 bot_slot = player.network_player.machine_index - FirstBotMachine();
					const bool same_unit = human_unit != nullptr &&
						player.slave_unit_index.handle == human_unit_index.handle;
					const bool human_controlled = human_player != nullptr &&
						unit->unit.controlling_player_index.index == human_player_index;

					/* evidence: a bot resolving to the human's own unit, or
					   to a unit the engine says the human controls. Its
					   control is never delivered in that case: writing a bot's
					   melee or trigger into the human's unit is a human that
					   hits/attacks without pressing anything */
					if(same_unit || human_controlled)
					{
						g_collision_events++;
						if(TraceDue(g_trace_collision_time))
						{
							TraceFile(true,
								"[COLLISION] bot %d (player %d, machine %d) resolves to the HUMAN's unit 0x%08X "
								"(same unit %d, human-controlled %d); its control is NOT delivered (events %d)",
								bot_slot,
								index,
								static_cast<int>(player.network_player.machine_index),
								player.slave_unit_index.handle,
								same_unit ? 1 : 0,
								human_controlled ? 1 : 0,
								g_collision_events);
						}
						continue;
					}

					/* evidence: a bot that fires or swings with the human
					   close and inside the cone it faces. The action carries
					   no target index, so that is the bots' own rule read from
					   the outside (they aim where they face), plus a melee's
					   reach when the human is right on top of it */
					if(has_action && human_unit != nullptr && TraceEnabled())
					{
						const bool fires = action.primary_trigger > 0.05f ||
							(action.control_flags & (1UL << Yelo::Flags::_unit_control_primary_trigger_bit)) != 0;
						const bool melee =
							(action.control_flags & (1UL << Yelo::Flags::_unit_control_melee_bit)) != 0;

						if(fires || melee)
						{
							const float dx = human_unit->object.position.x - unit->object.position.x;
							const float dy = human_unit->object.position.y - unit->object.position.y;
							const float dz = human_unit->object.position.z - unit->object.position.z;
							const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);

							const float pi = 3.14159265f;
							float delta = std::atan2(dy, dx) - action.desired_facing_yaw;
							while(delta > pi)
								delta -= 2.0f * pi;
							while(delta < -pi)
								delta += 2.0f * pi;
							const float aim_error = std::fabs(delta) * 57.2957795f;

							const bool aimed = distance <= 30.0f && aim_error <= 45.0f;
							const bool close = distance <= 3.0f;

							if((aimed || close) &&
								bot_slot >= 0 && bot_slot < k_maximum_bots &&
								TraceDue(g_trace_attack_time[bot_slot]))
							{
								TraceFile(false,
									"[ATTACK_HUMAN] bot %d (player %d, machine %d, team %d) unit 0x%08X "
									"pos (%.2f %.2f %.2f) | human unit 0x%08X pos (%.2f %.2f %.2f) "
									"dist %.2f aim_error %.0f deg melee %d fire %d enemy %d "
									"| human shield %.1f health %.1f | flags 0x%lx",
									bot_slot,
									index,
									static_cast<int>(player.network_player.machine_index),
									static_cast<int>(player.team_index),
									player.slave_unit_index.handle,
									unit->object.position.x,
									unit->object.position.y,
									unit->object.position.z,
									human_unit_index.handle,
									human_unit->object.position.x,
									human_unit->object.position.y,
									human_unit->object.position.z,
									distance,
									aim_error,
									melee ? 1 : 0,
									fires ? 1 : 0,
									Yelo::blam::game_team_is_enemy(unit->object.owner_team,
										human_unit->object.owner_team) ? 1 : 0,
									human_unit->object.damage.shield,
									human_unit->object.damage.health,
									action.control_flags);
							}
						}
					}

					/* the bot is fighting this tick (the brain pulls a trigger
					   or swings): the tactical layers stay out of its way */
					const bool firing_now = has_action &&
						(action.primary_trigger > 0.05f ||
						(action.control_flags & (1UL << Yelo::Flags::_unit_control_primary_trigger_bit)) != 0 ||
						(action.control_flags & (1UL << Yelo::Flags::_unit_control_melee_bit)) != 0);

					/* a script goal marked override_combat (zombie horde, body
					   escort): the bot walks to it even while its brain fights,
					   around the walls the BSP pathfinder knows */
					{
						float goal[3];
						bool override_combat = false;

						if(!has_action)
						{
							memset(&action, 0, sizeof(action));
							action.desired_weapon_index = -1;
							action.desired_grenade_index = -1;
							action.desired_zoom_level = -1;
						}

						if(Lua::HasAnyGoal() &&
							Lua::GetBotGoal(bot_slot, &goal[0], &goal[1], &goal[2], &override_combat) &&
							override_combat)
						{
							const float dx = goal[0] - unit->object.position.x;
							const float dy = goal[1] - unit->object.position.y;

							if((dx * dx + dy * dy) > 16.0f)
							{
								Map::s_point3d from, target, step;

								from.x = unit->object.position.x;
								from.y = unit->object.position.y;
								from.z = unit->object.position.z;
								target.x = goal[0];
								target.y = goal[1];
								target.z = goal[2];

								if(Map::PathStepForBot(bot_slot, from, target, &step))
								{
									const float sx = step.x - from.x;
									const float sy = step.y - from.y;

									action.desired_facing_yaw = (float)atan2(sy, sx);
								}
								else
								{
									action.desired_facing_yaw = (float)atan2(dy, dx);
								}

								action.throttle_i = 1.0f;
								action.throttle_j = 0.0f;
								has_action = true;
							}
							else
							{
								action.throttle_i = 0.0f;
								action.throttle_j = 0.0f;
								has_action = true;
							}
						}
					}

					/* Fase 4 (hitos 4A/4B): the map and inventory layers.
					   A bot with no brain action (no enemy, nothing to carry)
					   goes to the map layer's strategic waypoint; a bot that
					   stands still outside a fight (or a patrolling one) goes
					   for the best weapon/powerup the map holds near it. The
					   pickup is the engine's own: walking onto an item takes
					   it, and the layer presses _unit_control_action_bit when
					   the bot stands on it. */
					if(has_action)
					{
						const bool firing = action.primary_trigger > 0.05f ||
							(action.control_flags & (1UL << Yelo::Flags::_unit_control_primary_trigger_bit)) != 0 ||
							(action.control_flags & (1UL << Yelo::Flags::_unit_control_melee_bit)) != 0;
						const bool idle = action.throttle_i == 0.0f && action.throttle_j == 0.0f;

						if(!firing && idle)
						{
							Weapons::s_bot_input input = {};
							Weapons::s_bot_output output;

							input.bot_index = bot_slot;
							input.unit_handle = player.slave_unit_index.handle;
							input.position[0] = unit->object.position.x;
							input.position[1] = unit->object.position.y;
							input.position[2] = unit->object.position.z;
							input.facing_yaw = action.desired_facing_yaw;
							input.throttle_i = action.throttle_i;
							input.throttle_j = action.throttle_j;
							input.control_flags = action.control_flags;
							input.in_combat = 0;

							if(Weapons::Plan(input, &output) && output.steer)
							{
								action.desired_facing_yaw = output.yaw;
								action.desired_facing_pitch = output.pitch;
								action.throttle_i = output.throttle_i;
								action.throttle_j = output.throttle_j;
								action.control_flags |= output.extra_control_flags;

								if(bot_slot >= 0 && bot_slot < k_maximum_bots &&
									TraceDue(g_trace_want_time[bot_slot], 2000))
								{
									TraceFile(true,
										"bot %d wants \"%s\" (value %d, dist %.1f, handle 0x%08X)",
										bot_slot,
										DefinitionName(output.wanted_definition),
										static_cast<int>(output.wanted_priority),
										output.wanted_distance,
										static_cast<unsigned>(output.wanted_handle));
								}
							}
						}
					}
					else
					{
						/* nothing to do: patrol a place of the map (or go for a
						   weapon first) */
						Weapons::s_bot_input input = {};
						Weapons::s_bot_output output;
						struct opence_player_action patrol;
						bool patrol_built = false;

						memset(&patrol, 0, sizeof(patrol));
						patrol.desired_weapon_index = -1;
						patrol.desired_grenade_index = -1;
						patrol.desired_zoom_level = -1;

						input.bot_index = bot_slot;
							input.unit_handle = player.slave_unit_index.handle;
						input.position[0] = unit->object.position.x;
						input.position[1] = unit->object.position.y;
						input.position[2] = unit->object.position.z;
						input.in_combat = 0;

						if(Weapons::Plan(input, &output) && output.steer)
						{
							patrol.desired_facing_yaw = output.yaw;
							patrol.desired_facing_pitch = output.pitch;
							patrol.throttle_i = output.throttle_i;
							patrol.throttle_j = output.throttle_j;
							patrol.control_flags = output.extra_control_flags;
							patrol_built = true;

							if(bot_slot >= 0 && bot_slot < k_maximum_bots &&
								TraceDue(g_trace_want_time[bot_slot], 2000))
							{
								TraceFile(true,
									"bot %d wants \"%s\" (value %d, dist %.1f, handle 0x%08X)",
									bot_slot,
									DefinitionName(output.wanted_definition),
									static_cast<int>(output.wanted_priority),
									output.wanted_distance,
									static_cast<unsigned>(output.wanted_handle));
							}
						}
						else
						{
							Map::s_bot_context context;
							Map::s_point3d goal;
							long goal_surface = -1;

							context.position.x = unit->object.position.x;
							context.position.y = unit->object.position.y;
							context.position.z = unit->object.position.z;
							context.team_index = player.team_index;
							context.role = Map::_bot_role_roamer;
							context.game_type = -1;	/* every game's places */
							context.carrying_objective = 0;

							/* a script's goal (bots.set_goal) wins over the map
							   layer: the escort/horde scripts drive the bots
							   from Lua */
							{
								float lua_goal[3];

								if(Lua::HasAnyGoal() &&
								Lua::GetBotGoal(bot_slot, &lua_goal[0], &lua_goal[1], &lua_goal[2]))
								{
									goal.x = lua_goal[0];
									goal.y = lua_goal[1];
									goal.z = lua_goal[2];
									goal_surface = -1;

									{
										Map::s_point3d from, target, step;

										from.x = unit->object.position.x;
										from.y = unit->object.position.y;
										from.z = unit->object.position.z;
										target.x = goal.x;
										target.y = goal.y;
										target.z = goal.z;

										if(Map::PathStepForBot(bot_slot, from, target, &step))
										{
											const float sx = step.x - from.x;
											const float sy = step.y - from.y;

											patrol.desired_facing_yaw = (float)atan2(sy, sx);
										}
										else
										{
											const float dx = goal.x - from.x;
											const float dy = goal.y - from.y;

											patrol.desired_facing_yaw = (float)atan2(dy, dx);
										}

										patrol.throttle_i = 1.0f;
										patrol_built = true;
									}
								}
								else if(Map::ChooseGlobalWaypoint(context, &goal, &goal_surface))
								{
								const float dx = goal.x - unit->object.position.x;
								const float dy = goal.y - unit->object.position.y;

								patrol.desired_facing_yaw = (float)atan2(dy, dx);
								patrol.throttle_i = 1.0f;
								patrol_built = true;

								if(bot_slot >= 0 && bot_slot < k_maximum_bots &&
									TraceDue(g_trace_want_time[bot_slot], 3000))
								{
									TraceFile(true,
										"bot %d patrols to (%.1f %.1f %.1f) surface %ld",
										bot_slot, goal.x, goal.y, goal.z, goal_surface);
								}
								}
							}
						}

						if(patrol_built)
						{
							action = patrol;
							has_action = true;
						}
					}

					/* ---- Fase 4C: vehicles ---- */
					{
						/* hito 4E: the scripts' say on this bot comes first:
						   a returned table steers it (the layers below keep
						   their own decisions only when the script says
						   nothing) */
						{
							Lua::s_think_override ov;

							if(!has_action)
							{
								memset(&action, 0, sizeof(action));
								action.desired_weapon_index = -1;
								action.desired_grenade_index = -1;
								action.desired_zoom_level = -1;
							}

							if(Lua::AnyScriptEnabled() &&
								Lua::OnBotThink(bot_slot, index, player.slave_unit_index.handle, &ov) && ov.has)
							{
								action.throttle_i = ov.move_x;
								action.throttle_j = ov.move_y;
								action.desired_facing_yaw = ov.yaw;
								action.desired_facing_pitch = ov.pitch;
								if(ov.fire)
									action.control_flags |= 1UL << Yelo::Flags::_unit_control_primary_trigger_bit;
								if(ov.jump)
									action.control_flags |= 1UL << Yelo::Flags::_unit_control_jump_bit;
								if(ov.action)
									action.control_flags |= 1UL << Yelo::Flags::_unit_control_action_bit;
								has_action = true;
							}
						}

						bool vehicle_drove = false;

						if(!firing_now)
						{
							Map::s_bot_context vcontext;
							Map::s_point3d vgoal;
							long vgoal_surface = -1;
							bool has_goal;

							vcontext.position.x = unit->object.position.x;
							vcontext.position.y = unit->object.position.y;
							vcontext.position.z = unit->object.position.z;
							vcontext.team_index = player.team_index;
							vcontext.role = Map::_bot_role_roamer;
							vcontext.game_type = -1;
							vcontext.carrying_objective = 0;
							has_goal = Map::ChooseGlobalWaypoint(vcontext, &vgoal, &vgoal_surface);

							{
								float lua_goal[3];

								if(Lua::HasAnyGoal() &&
								Lua::GetBotGoal(bot_slot, &lua_goal[0], &lua_goal[1], &lua_goal[2]))
								{
									vgoal.x = lua_goal[0];
									vgoal.y = lua_goal[1];
									vgoal.z = lua_goal[2];
									vgoal_surface = -1;
									has_goal = true;
								}
							}

							Vehicles::s_bot_input vin = {};
							Vehicles::s_bot_output vout;

							vin.bot_index = bot_slot;
							vin.unit_handle = player.slave_unit_index.handle;
							vin.position[0] = unit->object.position.x;
							vin.position[1] = unit->object.position.y;
							vin.position[2] = unit->object.position.z;
							vin.team_index = player.team_index;
							vin.has_enemy = firing_now ? 1 : 0;
							if(has_goal)
							{
								vin.goal[0] = vgoal.x;
								vin.goal[1] = vgoal.y;
								vin.goal[2] = vgoal.z;
								vin.has_goal = 1;
							}

							const bool human_has_vehicle = human_unit &&
							    !human_unit->object.parent_object_index.IsNull();
							if(!human_has_vehicle && Vehicles::Plan(vin, &vout))
							{
								if(vout.driving)
								{
									Yelo::datum_index vehicle_index;
									vehicle_index = vout.drive_vehicle;
									auto* vehicle = Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(vehicle_index);

									if(vehicle)
									{
										struct opence_player_action drive;
										memset(&drive, 0, sizeof(drive));
										drive.desired_weapon_index = -1;
										drive.desired_grenade_index = -1;
										drive.desired_zoom_level = -1;
										drive.desired_facing_yaw = vout.drive_yaw;
										drive.throttle_i = vout.drive_throttle;
										ApplyControl(drive, vehicle, vehicle_index);
										vehicle_drove = true;

										if(bot_slot >= 0 && bot_slot < k_maximum_bots &&
											TraceDue(g_trace_vehicle_time[bot_slot], 3000))
										{
											TraceFile(true,
												"bot %d drives vehicle 0x%08X yaw %.2f throttle %.2f",
												bot_slot,
												static_cast<unsigned>(vout.drive_vehicle),
												vout.drive_yaw,
												vout.drive_throttle);
										}
									}
								}
								else if(vout.steer)
								{
									/* run to the vehicle and press the engine's
									   action at its side (the examine seats it) */
									action.desired_facing_yaw = vout.yaw;
									action.desired_facing_pitch = vout.pitch;
									action.throttle_i = vout.throttle_i;
									action.throttle_j = vout.throttle_j;
									action.control_flags |= vout.extra_control_flags;
									has_action = true;

									if(bot_slot >= 0 && bot_slot < k_maximum_bots &&
										TraceDue(g_trace_vehicle_time[bot_slot], 3000))
									{
										TraceFile(true,
											"bot %d goes to vehicle 0x%08X (seat %ld)",
											bot_slot,
											static_cast<unsigned>(vout.wanted_vehicle),
											vout.seat_index);
									}
								}
							}
						}

						/* ---- Fase 4D: the fight's footwork ---- */
						if(has_action && firing_now)
						{
							const long now = Yelo::blam::game_time_get();

							action.throttle_j = Movement::StrafeThrottle(bot_slot, now, 1);
							action.control_flags |= Movement::ExtraControlFlags(bot_slot, now, 1);

							/* never charge in a straight line */
							if(action.throttle_j != 0.0f)
								action.throttle_i *= 0.85f;
						}

						if(vehicle_drove)
							continue;
					}

					if(has_action)
					{
						/* the un-stick strafe: sideways for 20 ticks, so the bot
						   leaves the door/ramp it was pushing against */
						if(bot_slot >= 0 && bot_slot < k_maximum_bots &&
							g_unstick_strafe_ticks[bot_slot] > 0 && !firing_now)
						{
							g_unstick_strafe_ticks[bot_slot]--;
							action.throttle_j = g_unstick_strafe_direction[bot_slot];
							action.throttle_i = 0.6f;
						}

						ApplyControl(action, unit, player.slave_unit_index);
					}
					else
						ApplyInhibitedControl(unit, player.slave_unit_index);

					/* Fase 3 (red): the same action goes into the bot's
					   update_server queue datum, so the server's normal relay
					   (server_update with the per-player action array) carries
					   it to the remote clients, which simulate the bot exactly
					   like any other remote player. Nothing new is serialized:
					   s_player_action is the wire format. */
					static DWORD g_net_inject_log_time = 0;
					if(!Net::InjectAction(player_index, has_action ? &action : nullptr) &&
						TraceDue(g_net_inject_log_time, 5000))
					{
						TraceFile(true,
							"[NET] action NOT queued for remote relay: bot player %d (machine %d) has no live update_server queue slot",
							index, static_cast<int>(player.network_player.machine_index));
					}
				}

				/* double safety in campaign: a unit without a player datum
				   (create_player failed) is still driven by the fallback
				   control pass */
				if(IsCampaignMap())
					CampaignControlTick();
			}

			/* the trace: once a second, the state of the bots. It tells the
			   three apart: the action its brain made (the flags and the
			   throttle it wants), the control data its unit really has (the
			   game may overwrite what we write), and the enemy it should be
			   looking at (whether it sees one at all).

			   The status line says how many times the engine's hooks ran and
			   why the bots may not act, so that a game where nothing happens
			   says why. The status goes to the trace file unconditionally and
			   to the console when the Trace setting is on. */
			static long g_trace_tick = -1;
			static long g_trace_bot_tick = -1;
			static DWORD g_trace_status_time = 0;
			static DWORD g_trace_bot_time = 0;
			static float g_trace_last_position[3] = {0.0f, 0.0f, 0.0f};
			static bool g_trace_has_last_position = false;

			/* the counters of the engine's hooks */
			static int32 g_server_ticks = 0;
			static int32 g_client_ticks = 0;
			static long g_nav_engine_tick = -1;	/* universal nav engine dedupe */

			/* the game tick the brain last ran on */
			static long g_actions_tick = -1;

			/* the active map is a campaign one (a singleplayer scenario) */
			/* §158C: the engine updates the objects (object_update) while the
			   map is still loading, and OpenSauce calls our component Update()
			   from inside that same loop (OBJECTS_UPDATE_HOOK). Anything the
			   mod does in that window runs between the engine's bookkeeping and
			   its object loop, so it must not touch tags, objects or the BSP:
			   nothing of the mod runs until the map is fully loaded. */
			static bool MapIsStillLoading()
			{
				return Yelo::blam::game_in_progress() && !Map::IsMapLoaded();
			}

			/* §158E: even with the map loaded, the first ticks of a network
			   game still belong to the engine (clients, roster, object setup).
			   The mod waits k_map_grace_ticks before doing anything. */
			static bool InMapGraceWindow()
			{
				if(g_map_loaded_tick < 0)
					return true;
				return Yelo::blam::game_time_get() < g_map_loaded_tick + k_map_grace_ticks;
			}

			/* §158F: the first 40 ticks of a loaded map are traced in detail */
			static bool HuntWindow()
			{
				if(g_map_loaded_tick < 0)
					return true;
				return Yelo::blam::game_time_get() <= g_map_loaded_tick + 40;
			}
			static long HuntOffset()
			{
				return g_map_loaded_tick < 0 ? -1 : Yelo::blam::game_time_get() - g_map_loaded_tick;
			}

			static bool IsCampaignMap()
			{
				/* la detecciÃ³n vive en la capa de mapa (esa unidad sÃ­ incluye
				   scenario_definitions sin romper blam::game_time_get) */
				return Map::IsCampaign();
			}

			/* how many ticks each bot has been far from the human (campaign) */
			static int32 g_campaign_far_ticks[k_maximum_bots];

			static long CurrentTick()			{
				return Yelo::blam::game_in_progress() ? Yelo::blam::game_time_get() : -1;
			}

			static const char* ConnectionName()
			{
				switch(Yelo::blam::game_connection())
				{
				case Yelo::Enums::_game_connection_local:			return "local";
				case Yelo::Enums::_game_connection_network_client:	return "client";
				case Yelo::Enums::_game_connection_network_server:	return "server";
				case Yelo::Enums::_game_connection_film_playback:	return "film";
				default:											return "unknown";
				}
			}

			static int32 CountPlayers()
			{
				auto& players = Yelo::Players::Players();
				int32 count = 0;

				for(int32 index = 0; index < players.Header.max_datum; index++)
					if(players.Datums()[index].GetHeader() != 0)
						count++;

				return count;
			}

			static int32 CountActions()
			{
				int32 count = 0;

				for(int32 index = 0; index < static_cast<int32>(g_actions.size()); index++)
					if(g_actions[index].control_flags != k_poison_control_flags)
						count++;

				return count;
			}

			static void TraceBrainGate()
			{
				if(CountActions() != 0 || !Yelo::blam::game_in_progress())
					return;

				auto& players = Yelo::Players::Players();
				for(int32 index = 0; index < players.Header.max_datum; index++)
				{
					const auto& player = players.Datums()[index];
					if(player.GetHeader() == 0 || !IsBotPlayer(player))
						continue;

					const Yelo::datum_index player_index = Yelo::datum_index::Create(
						static_cast<Yelo::datum_index::index_t>(index), player.GetHeader());
					const bool resolves =
						player_data && (datum_get(player_data, player_index.handle) != nullptr);

					TraceFile(true,
						"brain gate: actions 0 | engine %d splitscreen_local %d | "
						"first bot player %d header 0x%04X handle 0x%08X reaches datum %s",
						game_engine_running() ? 1 : 0,
						network_game_is_splitscreen_local() ? 1 : 0,
						index,
						static_cast<unsigned short>(player.GetHeader()),
						player_index.handle,
						resolves ? "yes" : "no");
					return;
				}
			}

			/* once a second, the human's own state: the unit the engine says
			   it has, what that unit carries (vitality and the damage flags
			   that can make a hit leave no mark) and the control data it has,
			   which no human input writes while the human stands still. The
			   closest other unit is included because a bot standing inside
			   the human is the ghost's most direct explanation. */
			static void TraceHuman()
			{
				if(!TraceEnabled())
					return;

				int32 human_index = -1;
				const Yelo::Players::s_player_datum* human_player = LocalPlayer(&human_index);
				if(!human_player)
				{
					TraceFile(false, "[HUMAN] no local player in the game");
					return;
				}

				const Yelo::datum_index unit_index = human_player->slave_unit_index;
				auto* unit = unit_index.IsNull() ? nullptr :
					Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(unit_index);
				if(!unit)
				{
					TraceFile(false, "[HUMAN] player %d (local %d, machine %d) has no unit (handle 0x%08X)",
						human_index,
						static_cast<int>(human_player->local_player_index),
						static_cast<int>(human_player->network_player.machine_index),
						unit_index.handle);
					return;
				}

				/* the closest other unit, which should never be inside it */
				Yelo::datum_index nearest_index = Yelo::datum_index::null;
				float nearest_distance = 0.0f;
				{
					Yelo::Objects::s_object_iterator iterator;
					Yelo::blam::object_iterator_new(iterator, Yelo::Enums::_object_type_mask_unit,
						static_cast<Yelo::Flags::object_header_flags>(0));
					while(auto* other = Yelo::blam::object_iterator_next(iterator))
					{
						if(iterator.object_index.handle == unit_index.handle)
							continue;

						const float dx = other->position.x - unit->object.position.x;
						const float dy = other->position.y - unit->object.position.y;
						const float dz = other->position.z - unit->object.position.z;
						const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
						if(nearest_index.IsNull() || distance < nearest_distance)
						{
							nearest_index = iterator.object_index;
							nearest_distance = distance;
						}
					}
				}

				const unsigned long killed_mask = 1UL <<
					(Yelo::Flags::_object_killed_bit -
						Yelo::Flags::_object_body_damage_effect_applied_bit);
				const unsigned long cannot_take_damage_mask = 1UL <<
					(Yelo::Flags::_object_cannot_take_damage_bit -
						Yelo::Flags::_object_body_damage_effect_applied_bit);

				TraceFile(false,
					"[HUMAN] player %d (local %d, machine %d, team %d) unit 0x%08X "
					"pos (%.2f %.2f %.2f) shield %.1f health %.1f dmgflags 0x%04X killed %d cannot_damage %d "
					"objflags 0x%08X hidden %d | ctrl flags 0x%X trig %.1f | nearest unit 0x%08X at %.2f "
					"| bots.c says this machine is a bot: %d",
					human_index,
					static_cast<int>(human_player->local_player_index),
					static_cast<int>(human_player->network_player.machine_index),
					static_cast<int>(human_player->team_index),
					unit_index.handle,
					unit->object.position.x,
					unit->object.position.y,
					unit->object.position.z,
					unit->object.damage.shield,
					unit->object.damage.health,
					static_cast<unsigned>(unit->object.damage.flags),
					(unit->object.damage.flags & killed_mask) != 0 ? 1 : 0,
					(unit->object.damage.flags & cannot_take_damage_mask) != 0 ? 1 : 0,
					static_cast<unsigned long>(unit->object.flags),
					(unit->object.flags & (1UL << Yelo::Flags::_object_hidden_bit)) != 0 ? 1 : 0,
					static_cast<unsigned>(unit->unit.control_data.control_flags),
					unit->unit.control_data.primary_trigger,
					nearest_index.handle,
					nearest_distance,
					/* bots.c's machine range (1..15) includes the machine a
					   remote client gets, but on a network client the brain
					   never runs (see UpdateForClient): report 0 so the trace
					   does not claim the local human is a bot */
					(Yelo::blam::game_connection() == Yelo::Enums::_game_connection_network_client)
						? 0
						: bots_machine_is_bot(human_player->network_player.machine_index));
			}

			static void TraceStatus()
			{
				g_trace_console_mirror = c_settings_bots::Instance().Get().m_trace.GetConst();

				if(!TraceDue(g_trace_status_time))
					return;

				const char* reason = MayActReason();
				TraceFile(true, "tick %ld | srv %d cli %d upd %d | conn %s local %d server %d in_progress %d | "
					"gates engine %d splitscreen_local %d | "
					"players %d bots %d want %d (bots.c wants %ld, first bot machine %d) | actions %d | %s",
					CurrentTick(),
					g_server_ticks,
					g_client_ticks,
					g_update_entries,
					ConnectionName(),
					Yelo::GameState::IsLocal() ? 1 : 0,
					Yelo::GameState::IsServer() ? 1 : 0,
					Yelo::blam::game_in_progress() ? 1 : 0,
					game_engine_running() ? 1 : 0,
					network_game_is_splitscreen_local() ? 1 : 0,
					CountPlayers(),
					CountBotPlayers(),
					WantedBotCount(),
					bots_wanted_count(),
					FirstBotMachine(),
					CountActions(),
					reason ? reason : "acting");

				TraceHuman();
				TraceBrainGate();
			}

			/*
			 * NOTE (Phase 3j): the client-side "create the missing player
			 * datum" fallback was REMOVED. Calling player_new (`0x476340`)
			 * outside the engine's own add flow leaves the player's
			 * s_action_queue (player datum +0x120, its data pointer at
			 * +0x128) at the -1 poison value that player_new writes
			 * (0x476445-0x476457). The per-tick player action-queue walk
			 * (0x4798E0) reads +0x128 as a pointer and crashed at
			 * 0x4799A0 (`mov eax,[edi+edx*4]`) when that walk saw the
			 * manually created datum. The native path is used instead:
			 * the host now hides the bots from the settings (they are not
			 * duplicates), so the client's own add handler
			 * (0x4DD270 -> network_game_add_player 0x4E1930 ->
			 * 0x4E1CC0 -> player_new) creates the datum and the next
			 * server game update initializes its action queue through
			 * the engine's update-client path.
			 */

			/*
			 * Logs the client roster every time it changes (an add-player
			 * message added or removed a player), not once a second: the
			 * add burst and any failure happen in a few ticks.
			 */
			static void TraceClientRosterChanges()
			{
				if(Yelo::blam::game_connection() != Yelo::Enums::_game_connection_network_client)
					return;
				if(!Yelo::blam::game_in_progress())
					return;

				auto* client = Yelo::Networking::NetworkGameClient();
				if(!client)
					return;

				const int32 count = client->game.player_count;
				Yelo::uint32 signature = static_cast<Yelo::uint32>(count) * 2654435761u;
				for(int32 slot = 0;
					slot < static_cast<int32>(Yelo::Enums::k_network_game_maximum_player_count);
					slot++)
				{
					const auto& entry = client->game.players[slot];
					if(entry.machine_index < 0)
						continue;
					signature = signature * 33 + static_cast<Yelo::uint32>(entry.machine_index + 2);
					signature = signature * 33 + static_cast<Yelo::uint32>(entry.controller_index + 2);
					signature = signature * 33 + static_cast<Yelo::uint32>(entry.player_list_index + 2);
				}

				static Yelo::uint32 last_signature = 0;
				static int32 last_count = -1;
				if(signature == last_signature && count == last_count)
					return;
				last_signature = signature;
				last_count = count;

				TraceFile(true, "[CLIENT] roster changed: player_count %d (player data max_datum %d)",
					count, static_cast<int>(Yelo::Players::Players().Header.max_datum));
				for(int32 slot = 0;
					slot < static_cast<int32>(Yelo::Enums::k_network_game_maximum_player_count);
					slot++)
				{
					const auto& entry = client->game.players[slot];
					if(entry.machine_index < 0)
						continue;
					TraceFile(true,
						"[CLIENT]   slot %d: machine %d controller %d team %d list %d",
						slot,
						static_cast<int>(entry.machine_index),
						static_cast<int>(entry.controller_index),
						static_cast<int>(entry.team_index),
						static_cast<int>(entry.player_list_index));
				}
			}

			/*
			 * Phase 3 diagnostics: the CLIENT's own view of the game. The
			 * host and the client run the same DLL, so the client trace is
			 * the only reliable way to tell whether the game settings
			 * packet brought the bots (game.players roster) and whether
			 * their player datums exist (the datum is what puts a player in
			 * the Tab scoreboard and lets the client apply the s_player_
			 * action relayed for it in server_game_update).
			 *
			 * Once a second, only on a machine that is a network client and
			 * only while the Trace setting is on.
			 */
			static void TraceClientRoster()
			{
				if(Yelo::blam::game_connection() != Yelo::Enums::_game_connection_network_client)
					return;
				if(!TraceEnabled())
					return;

				static DWORD last_time = 0;
				if(!TraceDue(last_time))
					return;

				auto* client = Yelo::Networking::NetworkGameClient();
				if(!client)
				{
					TraceFile(false, "[CLIENT] no network client state");
					return;
				}

				const auto& game = client->game;
				TraceFile(false,
					"[CLIENT] machine %d state %d | roster player_count %d maximum_players %d",
					static_cast<int>(client->machine_index),
					static_cast<int>(client->state),
					static_cast<int>(game.player_count),
					static_cast<int>(game.maximum_players));

				for(int32 slot = 0;
					slot < static_cast<int32>(Yelo::Enums::k_network_game_maximum_player_count);
					slot++)
				{
					const auto& entry = game.players[slot];
					if(entry.machine_index < 0)
						continue;

					char name[Yelo::Enums::k_player_name_length + 1] = {};
					for(int32 character = 0; character < Yelo::Enums::k_player_name_length; character++)
					{
						const wchar_t c = entry.name[character];
						if(c == 0)
							break;
						name[character] = (c > 0 && c < 128) ? static_cast<char>(c) : '?';
					}

					TraceFile(false,
						"[CLIENT] roster slot %d: machine %d controller %d team %d list %d name '%s'",
						slot,
						static_cast<int>(entry.machine_index),
						static_cast<int>(entry.controller_index),
						static_cast<int>(entry.team_index),
						static_cast<int>(entry.player_list_index),
						name);
				}

				auto& players = Yelo::Players::Players();
				for(int32 index = 0; index < players.Header.max_datum; index++)
				{
					const auto& player = players.Datums()[index];
					if(player.GetHeader() == 0)
						continue;

					TraceFile(false,
						"[CLIENT] datum %d: machine %d controller %d list %d unit 0x%08X local %d team %d",
						index,
						static_cast<int>(player.network_player.machine_index),
						static_cast<int>(player.network_player.controller_index),
						static_cast<int>(player.network_player.player_list_index),
						static_cast<unsigned>(player.slave_unit_index.handle),
						static_cast<int>(player.local_player_index),
						player.team_index);
				}
			}

			static void TraceBot()
			{
				if(!Yelo::blam::game_in_progress())
					return;
				if(!TraceDue(g_trace_bot_time))
					return;

				const Yelo::GameEngine::s_game_variant* variant = Yelo::GameEngine::GlobalVariant();
				const bool teams = (variant && variant->universal_variant.teams) ? true : false;

				auto& players = Yelo::Players::Players();
				for(int32 index = 0; index < players.Header.max_datum; index++)
				{
					auto& player = players.Datums()[index];
					if(player.GetHeader() == 0 || !IsBotPlayer(player))
						continue;

					const Yelo::datum_index player_index = Yelo::datum_index::Create(
						static_cast<Yelo::datum_index::index_t>(index), player.GetHeader());
					struct opence_player_action action;
					const bool has_action = GetPlayerAction(player_index, action);

					auto* unit = player.slave_unit_index.IsNull() ? nullptr :
						Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(player.slave_unit_index);

					/* the nearest enemy, as the bots' own rule has it */
					const Yelo::Players::s_player_datum* enemy = nullptr;
					float enemy_distance = 0.0f;
					float enemy_bearing = 0.0f;
					if(unit)
					{
						float best = 0.0f;
						for(int32 other_index = 0; other_index < players.Header.max_datum; other_index++)
						{
							auto& other = players.Datums()[other_index];
							if(other.GetHeader() == 0 || other_index == index || other.slave_unit_index.IsNull())
								continue;
							if(teams && player.team_index == other.team_index)
								continue;

							auto* other_unit = Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(
								other.slave_unit_index);
							if(!other_unit)
								continue;

							const float dx = other_unit->object.position.x - unit->object.position.x;
							const float dy = other_unit->object.position.y - unit->object.position.y;
							const float dz = other_unit->object.position.z - unit->object.position.z;
							const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
							if(!enemy || distance < best)
							{
								enemy = &other;
								best = distance;
							}
						}

						enemy_distance = best;
						if(enemy)
						{
							auto* enemy_unit = Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(
								enemy->slave_unit_index);
							if(enemy_unit)
							{
								const float dx = enemy_unit->object.position.x - unit->object.position.x;
								const float dy = enemy_unit->object.position.y - unit->object.position.y;
								enemy_bearing = std::atan2(dy, dx) * 57.2957795f;
							}
						}
					}

					/* how far the bot moved since the last trace (a second
					   ago): whether the game moved it at all */
					float moved = 0.0f;
					if(unit)
					{
						if(g_trace_has_last_position)
						{
							const float dx = unit->object.position.x - g_trace_last_position[0];
							const float dy = unit->object.position.y - g_trace_last_position[1];
							const float dz = unit->object.position.z - g_trace_last_position[2];
							moved = std::sqrt(dx * dx + dy * dy + dz * dz);
						}
						g_trace_last_position[0] = unit->object.position.x;
						g_trace_last_position[1] = unit->object.position.y;
						g_trace_last_position[2] = unit->object.position.z;
						g_trace_has_last_position = true;
					}

					TraceFile(true, "bot0 player %d (handle 0x%08X, machine %d, local %d, team %d) unit %s (handle 0x%08X) | "
						"action %s[flags=0x%lx thr=%.2f/%.2f yaw=%.0f wpn=%d trig=%.1f] | "
						"unit ctrl[flags=0x%lx thr=%.2f/%.2f anim=%d] moved=%.2f pos[%.1f %.1f %.1f] | enemy[%s %.1f bearing=%.0f]",
						index,
						player.GetHeader(),
						static_cast<int>(player.network_player.machine_index),
						static_cast<int>(player.local_player_index),
						static_cast<int>(player.team_index),
						unit ? "yes" : "no",
						player.slave_unit_index.handle,
						has_action ? "" : "MISSING",
						has_action ? action.control_flags : 0UL,
						has_action ? action.throttle_i : 0.0f,
						has_action ? action.throttle_j : 0.0f,
						has_action ? action.desired_facing_yaw * 57.2957795f : 0.0f,
						has_action ? static_cast<int>(action.desired_weapon_index) : -1,
						has_action ? action.primary_trigger : 0.0f,
						unit ? static_cast<unsigned long>(unit->unit.control_data.control_flags) : 0UL,
						unit ? unit->unit.control_data.throttle.i : 0.0f,
						unit ? unit->unit.control_data.throttle.j : 0.0f,
						unit ? static_cast<int>(unit->unit.control_data.animation_state) : -1,
						moved,
						unit ? unit->object.position.x : 0.0f,
						unit ? unit->object.position.y : 0.0f,
						unit ? unit->object.position.z : 0.0f,
						enemy ? "yes" : "no",
						enemy_distance,
						enemy_bearing);

					return;	/* the first bot only */
				}
			}

			/* every five seconds, every unit in the object table (the player
			   it says it has, its team, its position and its distance to the
			   human) plus the mirror bots.c reads for each player. A biped
			   sitting on the human, an orphan unit whose control data is
			   being written, or a mirror that turns the human into a bot
			   shows up here at once. */
			static void TraceUnits()
			{
				if(!Yelo::blam::game_in_progress() || !TraceEnabled())
					return;
				if(!TraceDue(g_trace_units_time, 5000))
					return;

				int32 human_player_index = -1;
				const Yelo::Players::s_player_datum* human_player = LocalPlayer(&human_player_index);
				const Yelo::datum_index human_unit_index = human_player ?
					human_player->slave_unit_index : Yelo::datum_index::null;
				auto* human_unit = human_unit_index.IsNull() ? nullptr :
					Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(human_unit_index);
				real_point3d human_position = {};
				if(human_unit)
					UnitWorldPosition(human_unit, &human_position);

				TraceFile(false, "----- units at tick %ld: human player %d unit 0x%08X pos (%.1f %.1f %.1f) -----",
					CurrentTick(),
					human_player_index,
					human_unit_index.handle,
					human_position.x,
					human_position.y,
					human_position.z);

				/* BlamLib numbers the damage flags after the header flags, so
				   the named cannot-take-damage bit cannot be shifted directly:
				   its distance from the start of the damage section is the
				   bit the object's damage.flags actually holds */
				const unsigned long cannot_take_damage_mask = 1UL <<
					(Yelo::Flags::_object_cannot_take_damage_bit -
						Yelo::Flags::_object_body_damage_effect_applied_bit);

				Yelo::Objects::s_object_iterator iterator;
				Yelo::blam::object_iterator_new(iterator, Yelo::Enums::_object_type_mask_unit,
					static_cast<Yelo::Flags::object_header_flags>(0));

				int32 count = 0;
				while(auto* object = Yelo::blam::object_iterator_next(iterator))
				{
					const Yelo::datum_index unit_index = iterator.object_index;
					auto* unit = reinterpret_cast<Yelo::Objects::s_unit_datum*>(object);

					const float dx = object->position.x - human_position.x;
					const float dy = object->position.y - human_position.y;
					const float dz = object->position.z - human_position.z;
					const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);

					TraceFile(false,
						"[UNITS] unit 0x%08X %s%s player 0x%08X team %d pos (%.2f %.2f %.2f) dist_human %.2f "
						"flags 0x%08X hidden %d connected %d dmgflags 0x%04X cannot_damage %d "
						"shield %.1f health %.1f ctrl[flags 0x%X trig %.1f]",
						unit_index.handle,
						unit_index.handle == human_unit_index.handle ? "HUMAN " : "",
						object->type == Yelo::Enums::_object_type_biped ? "biped" : "vehicle",
						unit->unit.controlling_player_index.handle,
						static_cast<int>(object->owner_team),
						object->position.x,
						object->position.y,
						object->position.z,
						distance,
						static_cast<unsigned long>(object->flags),
						(object->flags & (1UL << Yelo::Flags::_object_hidden_bit)) != 0 ? 1 : 0,
						(object->flags & (1UL << Yelo::Flags::_object_connected_to_map_bit)) != 0 ? 1 : 0,
						static_cast<unsigned>(object->damage.flags),
						(object->damage.flags & cannot_take_damage_mask) != 0 ? 1 : 0,
						object->damage.shield,
						object->damage.health,
						static_cast<unsigned>(unit->unit.control_data.control_flags),
						unit->unit.control_data.primary_trigger);
					count++;
				}

				TraceFile(false, "----- %d units -----", count);

				/* what the bots see for every player, next to what the engine
				   has: a mismatch here is a bot looking at the wrong unit */
				auto& players = Yelo::Players::Players();
				for(int32 index = 0; index < players.Header.max_datum; index++)
				{
					const auto& player = players.Datums()[index];
					if(player.GetHeader() == 0)
						continue;

					const struct opence_player_datum* mirror = opence_bots_player_mirror(index);
					struct opence_player_action action;
					const bool has_action = GetPlayerAction(Yelo::datum_index::Create(
						static_cast<Yelo::datum_index::index_t>(index), player.GetHeader()), action);

					TraceFile(false,
						"[MIRROR] slot %d ce[local %d machine %d team %d unit 0x%08X] -> "
						"bots[local %d machine %d team %d unit 0x%X] action %s | bots.c says a bot: %d",
						index,
						static_cast<int>(player.local_player_index),
						static_cast<int>(player.network_player.machine_index),
						static_cast<int>(player.team_index),
						player.slave_unit_index.handle,
						mirror ? static_cast<int>(mirror->local_player_index) : -999,
						mirror ? static_cast<int>(mirror->network_player_machine_index) : -999,
						mirror ? static_cast<int>(mirror->team_index) : -999,
						mirror ? static_cast<unsigned>(mirror->unit_index) : 0xFFFFFFFFu,
						has_action ? "yes" : "no",
						/* BUG 1: bots.c's machine range (1..15) also matches a
						   remote human client, so its "is a bot" answer is not
						   the module's. The explicit registry (IsBotPlayer:
						   machine slot + roster slot owned by this module and
						   no real remote connection) is the only truth. */
						IsBotPlayer(player) ? 1 : 0);
				}
			}

			/* the brain runs once per game tick, whichever of the engine's
			   hooks gets there first */
			static void ComputeActionsOncePerTick()
			{
				/* campaign runs its own pipeline even when MayAct() says no
				   (singleplayer is neither the local split-screen game nor
				   the server for GameState) */
				if(!MayAct() && !IsCampaignMap())
					return;

				const long tick = Yelo::blam::game_time_get();
				if(g_actions_tick == tick)
					return;
				g_actions_tick = tick;

				/* Fase 4A: refresh the map layer's live pickups once a tick
				   (the engine spawns the items and takes them away) */
				Map::Tick();

				/* hito 4E: the scripts' on_tick (only while one is switched on) */
				if(Lua::AnyScriptEnabled())
					Lua::OnTick(tick);

				const int32 player_count = k_maximum_action_players;

				g_actions.assign(player_count, struct opence_player_action());
				for(int32 index = 0; index < player_count; index++)
					g_actions[index].control_flags = k_poison_control_flags;

				bots_update_actions(g_actions.data());

				/* BUG 1: bots.c's bots_machine_is_bot() is true for every
				   machine 1..15, and a remote human client on the server has
				   local_player_index == NONE, so the brain writes an action for
				   it. Keep the brain's output only for the module's explicit
				   bot registry; poison every other player's action so no
				   consumer can ever apply it to a human unit. */
				auto& players = Yelo::Players::Players();
				for(int32 index = 0; index < players.Header.max_datum && index < k_maximum_action_players; index++)
				{
					const auto& player = players.Datums()[index];
					if(player.GetHeader() == 0)
						continue;
					if(IsBotPlayer(player))
						continue;
					g_actions[index].control_flags = k_poison_control_flags;
				}
			}

			/* the aimbot on the LOCAL player: the engine rewrites a human's
			   control every tick from the mouse, but this hook runs at the end
			   of players_update_before_game and before units_update, which is
			   where the bots' controls are delivered too: a control written
			   here is the one that tick uses, so the aim moves */
			static void ApplyAimbotToLocal()
			{
				auto& players = Yelo::Players::Players();
				int32 human_index = -1;
				const Yelo::Players::s_player_datum* human = LocalPlayer(&human_index);

				if(!human || human->slave_unit_index.IsNull())
					return;

				{
					auto* unit = Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(
						human->slave_unit_index);

					if(!unit)
						return;

					{
						float aim[3] = { unit->unit.aiming_vector.i,
							unit->unit.aiming_vector.j, unit->unit.aiming_vector.k };
						float best_dot = 0.94f;		/* ~20 degrees */
						const Yelo::Objects::s_object_data* best = nullptr;
						float best_distance = 0.0f;

						for(int32 index = 0; index < players.Header.max_datum; index++)
						{
							const auto& player = players.Datums()[index];
							const Yelo::Objects::s_object_data* object;
							float dx, dy, dz, distance, dot;

							if(player.GetHeader() == 0 || !IsBotPlayer(player))
								continue;
							if(player.slave_unit_index.IsNull())
								continue;

							{
								Yelo::datum_index unit_index = player.slave_unit_index;
								auto& headers = Yelo::Objects::ObjectHeader();

								if(unit_index.index < 0 || unit_index.index >= headers.Header.max_datum)
									continue;
								{
									auto& header = headers.Datums()[unit_index.index];

									if(!header.GetHeader() ||
										static_cast<unsigned short>(header.GetHeader()) !=
										static_cast<unsigned short>(unit_index.salt))
										continue;
									object = reinterpret_cast<const Yelo::Objects::s_object_data*>(header.address);
								}
							}

							if(!object)
								continue;

							dx = object->position.x - unit->object.position.x;
							dy = object->position.y - unit->object.position.y;
							dz = (object->position.z + 0.65f) - (unit->object.position.z + 0.6f);
							distance = std::sqrt(dx*dx + dy*dy + dz*dz);

							if(distance < 1.0f || distance > 60.0f)
								continue;

							dot = (dx*aim[0] + dy*aim[1] + dz*aim[2]) / distance;

							if(dot > best_dot)
							{
								best_dot = dot;
								best = object;
								best_distance = distance;
							}
						}

						if(!best)
							return;

						{
							float dx = best->position.x - unit->object.position.x;
							float dy = best->position.y - unit->object.position.y;
							float dz = (best->position.z + 0.65f) - (unit->object.position.z + 0.6f);

							if(Menu::Lead())
							{
								const float flight = best_distance / 300.0f;

								dx += best->transitional_velocity.i * flight;
								dy += best->transitional_velocity.j * flight;
								dz += best->transitional_velocity.k * flight;
							}

							{
								struct opence_player_action aim_action;
								const float flat = std::sqrt(dx*dx + dy*dy);

								memset(&aim_action, 0, sizeof(aim_action));
								aim_action.desired_weapon_index = -1;
								aim_action.desired_grenade_index = -1;
								aim_action.desired_zoom_level = -1;
								aim_action.desired_facing_yaw = std::atan2(dy, dx);
								aim_action.desired_facing_pitch = std::atan2(dz, flat);

								ApplyControl(aim_action, unit, human->slave_unit_index);
							}
						}
					}
				}
			}

			/* 160a Paso 1: HSC expression queue (Lua only enqueues; the module
			   drains one expression per tick at the start of UpdateForServer,
			   before the HS update and objects_update). Max depth 32. */
			static const int k_hsc_queue_capacity = 32;
			static const int k_hsc_expression_length = 256;
			static char g_hsc_queue[k_hsc_queue_capacity][k_hsc_expression_length];
			static int g_hsc_queue_head = 0;
			static int g_hsc_queue_count = 0;

			bool HscExecuteEnqueue(const char* expression)
			{
				if(!expression || !expression[0])
					return false;
				if(g_hsc_queue_count >= k_hsc_queue_capacity)
					return false;
				const int slot = (g_hsc_queue_head + g_hsc_queue_count) % k_hsc_queue_capacity;
				strncpy_s(g_hsc_queue[slot], k_hsc_expression_length, expression,
					k_hsc_expression_length - 1);
				g_hsc_queue[slot][k_hsc_expression_length - 1] = 0;
				g_hsc_queue_count++;
				HuntLog("[HUNT] hsc_execute queued (%d): %s", g_hsc_queue_count, g_hsc_queue[slot]);
				CampaignLog("[HUNT] hsc_execute queued: %s", g_hsc_queue[slot]);
				return true;
			}

			static void DrainHscExecute()
			{
				if(g_hsc_queue_count <= 0)
					return;
				if(!Map::IsMapLoaded() || !WorldReady() || MapIsStillLoading() ||
				   InMapGraceWindow() ||
				   Yelo::blam::game_connection() == Yelo::Enums::_game_connection_network_client)
					return;
				char expression[k_hsc_expression_length];
				strncpy_s(expression, sizeof(expression),
					g_hsc_queue[g_hsc_queue_head], _TRUNCATE);
				g_hsc_queue_head = (g_hsc_queue_head + 1) % k_hsc_queue_capacity;
				g_hsc_queue_count--;
				typedef unsigned char (__cdecl *hs_compile_and_evaluate_t)(const char*);
				hs_compile_and_evaluate_t evaluate =
					reinterpret_cast<hs_compile_and_evaluate_t>(0x487030u);
				const unsigned char result = evaluate(expression);
				HuntLog("[HUNT] hsc_execute ran (AL=%u): %s", static_cast<unsigned>(result), expression);
				CampaignLog("[HUNT] hsc_execute ran (AL=%u): %s",
					static_cast<unsigned>(result), expression);
			}

			/* 160b: real-time .hsc thread scheduler. Up to 8 independent
			   threads, d one expression per logical tick from UpdateForServer. */
			static const int k_hsc_thread_count = 8;
			static const int k_hsc_thread_exprs = 96;
			struct s_hsc_thread
			{
				bool active;
				bool paused;
				char label[64];
				char expressions[k_hsc_thread_exprs][k_hsc_expression_length];
				int count;
				int current;
				int wait_ticks;
				char condition[k_hsc_expression_length];
				int period;
				long next_check;
			};
			static s_hsc_thread g_hsc_threads[k_hsc_thread_count] = {};

			typedef unsigned char (__cdecl *hs_compile_and_evaluate_t)(const char*);
			static hs_compile_and_evaluate_t HscEvaluator()
			{
				return reinterpret_cast<hs_compile_and_evaluate_t>(0x487030u);
			}

			static void HscReplaceTarget(const char* source, const char* target,
				char* out, size_t out_size)
			{
				const char* token = "%TARGET%";
				if(!source || !out || out_size == 0)
					return;
				out[0] = 0;
				size_t written = 0;
				const char* cursor = source;
				for(;;)
				{
					const char* found = strstr(cursor, token);
					if(!found)
					{
						strncpy_s(out + written, out_size - written, cursor, _TRUNCATE);
						break;
					}
					const size_t head = static_cast<size_t>(found - cursor);
					if(written + head >= out_size)
						break;
					memcpy(out + written, cursor, head);
					written += head;
					const char* value = target ? target : "";
					const size_t available = out_size - written - 1;
					const size_t value_len = strlen(value);
					const size_t take = value_len < available ? value_len : available;
					memcpy(out + written, value, take);
					written += take;
					cursor = found + strlen(token);
				}
				out[out_size - 1] = 0;
			}

			static void HscThreadAdd(s_hsc_thread& thread, const char* expression,
				const char* target)
			{
				if(thread.count >= k_hsc_thread_exprs || !expression || !expression[0])
					return;
				char* dest = thread.expressions[thread.count];
				HscReplaceTarget(expression, target, dest, k_hsc_expression_length);
				if(dest[0])
					thread.count++;
			}

			static void HscParseInto(const char* text, s_hsc_thread& thread,
				const char* target)
			{
				if(!text)
					return;
				char current[k_hsc_expression_length] = {0};
				size_t used = 0;
				int depth = 0;
				bool in_string = false;
				bool in_comment = false;
				for(const char* p = text; *p; p++)
				{
					const char c = *p;
					if(in_comment)
					{
						if(c == '\n' || c == '\r')
							in_comment = false;
						continue;
					}
					if(c == ';' && depth == 0)
					{
						in_comment = true;
						continue;
					}
					if(c == '"')
					{
						in_string = !in_string;
						if(depth > 0 && used + 1 < sizeof(current))
							current[used++] = c;
						continue;
					}
					if(c == '(')
					{
						if(depth == 0)
						{
							used = 0;
							current[0] = 0;
						}
						depth++;
						if(used + 1 < sizeof(current))
							current[used++] = c;
						continue;
					}
					if(c == ')' && depth > 0)
					{
						if(used + 1 < sizeof(current))
							current[used++] = c;
						current[used] = 0;
						depth--;
						if(depth == 0)
						{
							size_t begin = 0;
							while(begin < used &&
							      (current[begin] == ' ' || current[begin] == '\t' ||
							       current[begin] == '\r' || current[begin] == '\n'))
								begin++;
							size_t end = used;
							while(end > begin &&
							      (current[end - 1] == ' ' || current[end - 1] == '\t' ||
							       current[end - 1] == '\r' || current[end - 1] == '\n'))
								end--;
							if(end <= begin)
								continue;
							char expression[k_hsc_expression_length] = {0};
							strncpy_s(expression, sizeof(expression), current + begin, end - begin);
							/* unwrap (script name type ...): keep its body */
							if(_strnicmp(expression, "(script ", 8) == 0)
							{
								const char* body = expression + 8;
								while(*body == ' ' || *body == '\t') body++;
								while(*body && *body != ' ' && *body != '\t') body++;
								while(*body == ' ' || *body == '\t') body++;
								while(*body && *body != ' ' && *body != '\t') body++;
								while(*body == ' ' || *body == '\t') body++;
								size_t length = strlen(expression);
								if(length > 1 && expression[length - 2] == ')')
								{
									char inner[k_hsc_expression_length] = {0};
									const size_t available =
										static_cast<size_t>(expression + length - 2 - body);
									const size_t body_len = strlen(body);
									const size_t take = body_len < available ? body_len : available;
									memcpy(inner, body, take);
									HscParseInto(inner, thread, target);
								}
							}
							else
								HscThreadAdd(thread, expression, target);
							used = 0;
							current[0] = 0;
						}
						continue;
					}
					if(depth > 0 && used + 1 < sizeof(current))
						current[used++] = c;
				}
			}

			bool HscThreadStartText(const char* text, const char* target,
				const char* label)
			{
				if(!text || !text[0])
					return false;
				s_hsc_thread* thread = nullptr;
				for(int i = 0; i < k_hsc_thread_count; i++)
					if(!g_hsc_threads[i].active)
					{
						thread = &g_hsc_threads[i];
						break;
					}
				if(!thread)
					return false;
				memset(thread, 0, sizeof(*thread));
				strncpy_s(thread->label, sizeof(thread->label), label ? label : "hsc", _TRUNCATE);
				thread->active = true;
				thread->period = 1;
				HscParseInto(text, *thread, target);
				if(thread->count <= 0)
				{
					memset(thread, 0, sizeof(*thread));
					return false;
				}
				HuntLog("[HUNT] hsc thread '%s': %d expressions", thread->label, thread->count);
				return true;
			}

			bool HscThreadStartFile(const char* path, const char* target)
			{
				if(!path || !path[0])
					return false;
				FILE* file = nullptr;
				if(fopen_s(&file, path, "rb") != 0 || !file)
					return false;
				fseek(file, 0, SEEK_END);
				const long size = ftell(file);
				fseek(file, 0, SEEK_SET);
				if(size < 0 || size > 262144)
				{
					fclose(file);
					return false;
				}
				char* buffer = new char[size + 1];
				const size_t read = fread(buffer, 1, size, file);
				buffer[read] = 0;
				fclose(file);
				const bool ok = HscThreadStartText(buffer, target, path);
				delete[] buffer;
				return ok;
			}

			void HscThreadTickAll()
			{
				if(!Map::IsMapLoaded() || !WorldReady() || MapIsStillLoading() ||
				   InMapGraceWindow() ||
				   Yelo::blam::game_connection() == Yelo::Enums::_game_connection_network_client)
					return;
				const long now = Yelo::blam::game_time_get();
				for(int i = 0; i < k_hsc_thread_count; i++)
				{
					s_hsc_thread& thread = g_hsc_threads[i];
					if(!thread.active || thread.paused || thread.current >= thread.count)
						continue;
					if(thread.wait_ticks > 0)
					{
						thread.wait_ticks--;
						continue;
					}
					const char* expression = thread.expressions[thread.current];
					if(_strnicmp(expression, "(sleep ", 7) == 0)
					{
						int ticks = 0;
						if(sscanf_s(expression + 7, "%d", &ticks) == 1 && ticks > 0)
							thread.wait_ticks = ticks;
						thread.current++;
						continue;
					}
					if(_strnicmp(expression, "(sleep_until ", 13) == 0)
					{
						if(!thread.condition[0])
						{
							strncpy_s(thread.condition, sizeof(thread.condition),
								expression + 13, _TRUNCATE);
							char* close = strrchr(thread.condition, ')');
							if(close)
								*close = 0;
							char* space = strchr(thread.condition, ' ');
							int period = 1;
							if(space)
							{
								*space = 0;
								sscanf_s(space + 1, "%d", &period);
							}
							thread.period = period > 0 ? period : 1;
							thread.next_check = now;
						}
						if(now < thread.next_check)
							continue;
						thread.next_check = now + thread.period;
						if(HscEvaluator()(thread.condition))
						{
							thread.condition[0] = 0;
							thread.current++;
						}
						continue;
					}
					const unsigned char result = HscEvaluator()(expression);
					HuntLog("[HUNT] hsc thread %d ran (AL=%u): %s", i,
						static_cast<unsigned>(result), expression);
					thread.current++;
				}
			}

			void HscThreadStopAll()
			{
				memset(g_hsc_threads, 0, sizeof(g_hsc_threads));
			}

			void HscThreadPauseToggle()
			{
				for(int i = 0; i < k_hsc_thread_count; i++)
					if(g_hsc_threads[i].active)
						g_hsc_threads[i].paused = !g_hsc_threads[i].paused;
			}

			int HscThreadActiveCount()
			{
				int active = 0;
				for(int i = 0; i < k_hsc_thread_count; i++)
					if(g_hsc_threads[i].active && g_hsc_threads[i].current < g_hsc_threads[i].count)
						active++;
				return active;
			}

			/* 160b: deferred battlefield cleanup. Never runs from the UI
			   thread (that faulted at 0x4F9F7A); only on a logical tick with
			   the world fully restored. */
			static bool g_clean_debris_pending = false;

			void CleanBattlefieldDebris()
			{
				g_clean_debris_pending = true;
			}

			static bool ObjectHasScenarioName(const Yelo::datum_index& handle)
			{
				/* scenario_definitions.hpp cannot be included in this TU
				   (§64), so use the runtime name->datum table directly. */
				auto* names = Yelo::Objects::ObjectNameList();
				if(!names)
					return false;
				for(int i = 0; i < Yelo::Enums::k_maximum_object_names_per_scenario; i++)
					if(names->object_name_to_datum_table[i].handle == handle.handle)
						return true;
				return false;
			}

			static void ProcessCleanDebris()
			{
				if(!g_clean_debris_pending)
					return;
				if(!Map::IsMapLoaded() || !WorldReady() || MapIsStillLoading() ||
				   InMapGraceWindow() ||
				   Yelo::blam::game_connection() == Yelo::Enums::_game_connection_network_client)
					return;
				g_clean_debris_pending = false;
				auto& headers = Yelo::Objects::ObjectHeader();
				const auto* local_player = LocalPlayer(nullptr);
				const Yelo::datum_index local_unit = local_player
					? local_player->slave_unit_index : Yelo::datum_index::null;
				int corpses = 0, items = 0;
				for(int index = 0; index < headers.Header.max_datum; index++)
				{
					const auto& header = headers.Datums()[index];
					if(!header.GetHeader() || !header.address)
						continue;
					auto* object = reinterpret_cast<Yelo::Objects::s_object_data*>(header.address);
					Yelo::datum_index handle;
					handle = index;
					if(static_cast<unsigned short>(header.GetHeader()) !=
					   static_cast<unsigned short>(handle.salt))
						continue;
					bool remove = false;
					if(header.object_type == 0)	/* biped */
					{
						const auto* unit = reinterpret_cast<const Yelo::Objects::s_unit_datum*>(object);
						const bool dead = object->damage.health <= 0.0f ||
							(unit->unit.flags & 0x00040000UL) != 0;
						if(dead && unit->unit.actor_index.IsNull() &&
						   handle.handle != local_unit.handle &&
						   !IsOurBotUnit(handle.handle))
							remove = true;
					}
					else if(header.object_type == 2 || header.object_type == 3 ||
					        header.object_type == 5)	/* weapon/equipment/garbage */
					{
						if(object->parent_object_index.IsNull() &&
						   !ObjectHasScenarioName(handle))
							remove = true;
					}
					if(remove)
					{
						Yelo::blam::object_delete(handle);
						if(header.object_type == 0)
							corpses++;
						else
							items++;
					}
				}
				const int destroyed = corpses + items;
				auto* object_globals = Yelo::Objects::ObjectGlobals();
				if(object_globals && destroyed > 0)
					object_globals->garbage_collect_now = true;
				CampaignLog("[CLEAN] destroyed %d objects (corpses=%d, items=%d)",
					destroyed, corpses, items);
				HuntLog("[CLEAN] destroyed %d objects (corpses=%d, items=%d)",
					destroyed, corpses, items);
			}

			/* 160a Paso 1: subclass the Halo main window so losing focus to an
			   external window no longer pauses the game (swallow WM_ACTIVATEAPP
			   and WM_ACTIVATE with wParam == 0 while another process's window is
			   foreground). Restored in Dispose. */
			static HWND g_halo_hwnd = nullptr;
			static WNDPROC g_halo_old_wndproc = nullptr;

			static LRESULT CALLBACK HaloFocusWndProc(HWND hwnd, UINT message,
			                                         WPARAM wparam, LPARAM lparam)
			{
				/* 160a fix: while the master window is open, losing focus to
				   ANY window (our master or an external app such as the browser)
				   must never pause the game/audio */
				if(MasterWindow::IsOpen() &&
				   ((message == WM_ACTIVATEAPP && wparam == 0) || message == WM_KILLFOCUS))
					return 0;
				if((message == WM_ACTIVATEAPP || message == WM_ACTIVATE) && wparam == 0)
				{
					HWND foreground = GetForegroundWindow();
					/* also block when our own external master window
					   (same process) takes focus, not only other apps */
					if(foreground && foreground != hwnd && !IsChild(hwnd, foreground))
						return 0;	/* block the focus-loss pause */
				}
				if(g_halo_old_wndproc)
					return CallWindowProcA(g_halo_old_wndproc, hwnd, message, wparam, lparam);
				return DefWindowProcA(hwnd, message, wparam, lparam);
			}

			static void EnsureHaloFocusSubclass()
			{
				if(g_halo_hwnd && g_halo_old_wndproc && IsWindow(g_halo_hwnd))
					return;
				if(g_halo_hwnd && !IsWindow(g_halo_hwnd))
				{
					g_halo_hwnd = nullptr;
					g_halo_old_wndproc = nullptr;
				}
				HWND hwnd = FindWindowA("Halo", NULL);
				if(!hwnd)
					return;
				SetLastError(0);
				LONG_PTR old = SetWindowLongPtrA(hwnd, GWLP_WNDPROC,
					reinterpret_cast<LONG_PTR>(&HaloFocusWndProc));
				if(old != 0 || GetLastError() == 0)
				{
					g_halo_hwnd = hwnd;
					g_halo_old_wndproc = reinterpret_cast<WNDPROC>(old);
					HuntLog("[HUNT] focus subclass installed on hwnd 0x%p", hwnd);
				}
			}

			static void RestoreHaloFocusSubclass()
			{
				if(g_halo_hwnd && g_halo_old_wndproc && IsWindow(g_halo_hwnd))
					SetWindowLongPtrA(g_halo_hwnd, GWLP_WNDPROC,
						reinterpret_cast<LONG_PTR>(g_halo_old_wndproc));
				g_halo_hwnd = nullptr;
				g_halo_old_wndproc = nullptr;
			}

			/* called at the end of the server's players_update_before_game:
			   the engine's own control data has been applied to every player
			   already, and the units are updated right after this function
			   (the game tick calls the units' update after it), so the bots'
			   control data written here is used by this very tick. */
			static void PLATFORM_API UpdateForServer()
			{
				g_server_ticks++;
				/* §158C: no bot work while the engine is loading the map */
				if(MapIsStillLoading())
					return;
				/* §158E: nor during the first ticks of the loaded map */
				if(InMapGraceWindow())
					return;
				/* 160a Paso 1: one queued HSC expression per tick, at the very
				   start of the hook and only with the world fully ready */
				/* universal nav/coverage engine: one tick, any map, even with
				   no user script enabled. The Lua callback gates itself on
				   map_ready() and reloads nav_cache\<map>.lua on a map change. */
				{
					const long nav_tick = CurrentTick();
					if(g_nav_engine_tick != nav_tick)
					{
						g_nav_engine_tick = nav_tick;
						Yelo::OpenCE::Bots::Lua::NavEngineTick(nav_tick);
					}
				}
				DrainHscExecute();
				HscThreadTickAll();
				ProcessCleanDebris();
				Yelo::OpenCE::Bots::LuaBridge::ForceCamoTick();
				if(g_server_entries < k_verbose_entries)
				{
					g_server_entries++;
					TraceFile(false, "hook server entry #%d: tick %ld in_progress %d conn %s mayact %s",
						g_server_entries,
						CurrentTick(),
						Yelo::blam::game_in_progress() ? 1 : 0,
						ConnectionName(),
						MayActReason() ? MayActReason() : "yes");
				}

				/* campaign: apply the bots' control at the start of the
				   server hook, which the engine calls before units_update */
				if(IsCampaignMap())
					CampaignControlTick();

				if(HuntWindow()) HuntLog("[HUNT] t=+%ld S0: server hook in (campaign=%d mayact=%d)",
					HuntOffset(), IsCampaignMap() ? 1 : 0, MayAct() ? 1 : 0);
				ComputeActionsOncePerTick();
				if(HuntWindow()) HuntLog("[HUNT] t=+%ld S1: server brain done", HuntOffset());
				EnsureBotMachines();
				if(HuntWindow()) HuntLog("[HUNT] t=+%ld S2: server machines done", HuntOffset());
				InjectActions();
				if(HuntWindow()) HuntLog("[HUNT] t=+%ld S3: server inject done", HuntOffset());

				/* the aimbot on the local player (before units_update) */
				if(Menu::Aimbot())
				{
					if(HuntWindow()) HuntLog("[HUNT] t=+%ld S4: aimbot local", HuntOffset());
					ApplyAimbotToLocal();
				}

				TraceStatus();
				TraceBot();
				TraceUnits();
				if(HuntWindow()) HuntLog("[HUNT] t=+%ld S5: server traces done", HuntOffset());
			}

			/* the same, for the client's players_update_before_game (a game
			   this machine is a client of) */
			static void PLATFORM_API UpdateForClient()
			{
				g_client_ticks++;
				/* §158C: no bot work while the engine is loading the map */
				if(MapIsStillLoading())
					return;
				/* §158E: nor during the first ticks of the loaded map */
				if(InMapGraceWindow())
					return;
				/* same universal nav engine on a network client (read-only
				   sampling and nav goals; never writes the remote world) */
				{
					const long nav_tick = CurrentTick();
					if(g_nav_engine_tick != nav_tick)
					{
						g_nav_engine_tick = nav_tick;
						Yelo::OpenCE::Bots::Lua::NavEngineTick(nav_tick);
					}
				}
				if(g_client_entries < k_verbose_entries)
				{
					g_client_entries++;
					TraceFile(false, "hook client entry #%d: tick %ld in_progress %d conn %s mayact %s",
						g_client_entries,
						CurrentTick(),
						Yelo::blam::game_in_progress() ? 1 : 0,
						ConnectionName(),
						MayActReason() ? MayActReason() : "yes");
				}

				/* the bots' brain runs ONLY on the machine that owns the game
				   (the listen server or a local game). On a network client the
				   players are simulated from the relayed actions, and running
				   bots_update_actions there would let bots.c sit on the local
				   human (whose machine happens to be in bots.c's 1..15 bot
				   range) and write an action for it. */
				const bool bots_act_here =
					Yelo::blam::game_connection() != Yelo::Enums::_game_connection_network_client &&
					MayAct();

				if(bots_act_here)
					ComputeActionsOncePerTick();
				EnsureBotMachines();
				if(bots_act_here)
					InjectActions();
				TraceStatus();
				TraceBot();
				TraceUnits();
				TraceClientRosterChanges();
				TraceClientRoster();
			}

			void API_FUNC Initialize()
			{
				if(g_initialized)
					return;

				/* the settings first: the trace file is gated on the Trace
				   setting, so the singleton has to exist before it opens */
				c_settings_bots::Register(Settings::Manager());
				g_initialized = true;

				TraceFileOpen();

				/* 159N: reload the Via B preferences (<exe>\bots\chimera_prefs.cfg) */
				PrefsLoad();

				/* T0: create <exe>\bots\donor_maps\ if needed (read only) */
				Donor::Initialize();
				/* §122: pre-read the .yelo once at startup (ui.map safe) */
				Donor::PreloadDonorCache();

				/* verify (or relocate by AOB) every retail hook before any
				   of them is installed: a patched exe keeps working, and a
				   missing pattern disables only that hook */
				ResolveBotHooks();

				/* hito 4E: the Lua interpreter and the scripts folder */
				Lua::Initialize();
				/* the F8 menu */
				Menu::Initialize();
				/* 160a Paso 2: external Win32 master window (F10) */
				MasterWindow::Initialize();

				/* 160a Paso 1: subclass the Halo window to block focus-loss pause */
				EnsureHaloFocusSubclass();
				g_hsc_queue_head = 0;
				g_hsc_queue_count = 0;
				HscThreadStopAll();

				/* OpenSauce's Players component installs its (empty) hooks first;
				   this component is registered after it. Dispose restores them. */
				Memory::WriteRelativeJmp(&UpdateForServer, reinterpret_cast<void*>(Yelo::Players::PTR_PLAYERS_UPDATE_BEFORE_GAME_SERVER_HOOK), true);
				Memory::WriteRelativeJmp(&UpdateForClient, reinterpret_cast<void*>(Yelo::Players::PTR_PLAYERS_UPDATE_BEFORE_GAME_CLIENT_HOOK), true);

				/* the bots' local identity: no damage HUD effect is drawn or
				   sent for a bot victim (0x4F238A skips the whole block, and
				   0x457660 early-returns for a bot player as defense in depth) */
				Memory::WriteRelativeJmp(&DamageEffectDispatchGuard, reinterpret_cast<void*>(k_ptr_damage_effect_dispatch), true);
				Memory::WriteRelativeJmp(&PlayerEffectStartGuard, reinterpret_cast<void*>(k_ptr_player_effect_start), true);
				/* diagnostics: probe the client's add-player-to-game entry */
				Memory::WriteRelativeJmp(&AddPlayerIngameEntryHook, reinterpret_cast<void*>(k_ptr_client_add_player_to_game), true);
				Memory::WriteRelativeJmp(&Msg23EntryHook, reinterpret_cast<void*>(k_ptr_client_msg23_handler), true);
				Memory::WriteRelativeJmp(&ClientCloseHook, reinterpret_cast<void*>(k_ptr_client_out_of_sync), true);
				if(k_ptr_action_queue_dequeue)
					Memory::WriteRelativeJmp(&ActionQueueDequeueGuard, reinterpret_cast<void*>(k_ptr_action_queue_dequeue), true);
				if(k_ptr_action_queue_sum)
					Memory::WriteRelativeJmp(&ActionQueueSumGuard, reinterpret_cast<void*>(k_ptr_action_queue_sum), true);
				if(k_ptr_action_queue_entry)
					Memory::WriteRelativeJmp(&ActionQueueEntryGuard, reinterpret_cast<void*>(k_ptr_action_queue_entry), true);
				Memory::WriteRelativeJmp(&Msg24RemoveHook, reinterpret_cast<void*>(k_ptr_client_msg24_handler), true);
				Memory::WriteRelativeJmp(&Msg25GameOverHook, reinterpret_cast<void*>(k_ptr_client_msg25_handler), true);
				/* no packet is ever written to a bot's own machine (2..9):
				   they share the host loopback connection */
				if(k_ptr_server_send_to_machine)
					Memory::WriteRelativeJmp(&BotMachineSendGuard, reinterpret_cast<void*>(k_ptr_server_send_to_machine), true);

				TraceFile(false, "module initialized: count setting %d (bots.c wants %ld), skill %s, teams %s, trace %d",
					c_settings_bots::Instance().Get().m_count.GetConst(),
					bots_wanted_count(),
					c_settings_bots::Instance().Get().m_skill.GetConst().c_str(),
					c_settings_bots::Instance().Get().m_teams.GetConst().c_str(),
					c_settings_bots::Instance().Get().m_trace.GetConst() ? 1 : 0);
				TraceFile(false, "hooks installed: server 0x%08X -> %p, client 0x%08X -> %p, unit_control 0x%08X, damage-effect guard 0x%08X -> %p, player_effect_start guard 0x%08X -> %p",
					static_cast<unsigned>(Yelo::Players::PTR_PLAYERS_UPDATE_BEFORE_GAME_SERVER_HOOK),
					reinterpret_cast<void*>(&UpdateForServer),
					static_cast<unsigned>(Yelo::Players::PTR_PLAYERS_UPDATE_BEFORE_GAME_CLIENT_HOOK),
					reinterpret_cast<void*>(&UpdateForClient),
					0x566EB0u,
					static_cast<unsigned>(k_ptr_damage_effect_dispatch),
					reinterpret_cast<void*>(&DamageEffectDispatchGuard),
					static_cast<unsigned>(k_ptr_player_effect_start),
					reinterpret_cast<void*>(&PlayerEffectStartGuard));
				TraceFile(false, "bots.c first bot machine %d, bots_machine_is_bot(1) %d, bots_machine_is_bot(%d) %d",
					FirstBotMachine(),
					bots_machine_is_bot(1),
					FirstBotMachine(),
					bots_machine_is_bot(FirstBotMachine()));
				TraceFile(false, "CE player limit %d, machine limit %d, maximum action players %d",
					static_cast<int>(Yelo::Enums::k_multiplayer_maximum_players_upgrade),
					static_cast<int>(Yelo::Enums::k_multiplayer_maximum_players_upgrade),
					k_maximum_action_players);

				Yelo::blam::console_response_printf(false,
					"OpenCE bots: initialized (server hook %p, client hook %p) - F6 adds one bot, Shift+F6 adds four, up to %d",
					reinterpret_cast<void*>(Yelo::Players::PTR_PLAYERS_UPDATE_BEFORE_GAME_SERVER_HOOK),
					reinterpret_cast<void*>(Yelo::Players::PTR_PLAYERS_UPDATE_BEFORE_GAME_CLIENT_HOOK),
					k_maximum_bots);
			}

			void API_FUNC Dispose()
			{
				if(!g_initialized)
					return;

				TraceFile(false, "module disposed: server ticks %d, client ticks %d, frame updates %d",
					g_server_ticks, g_client_ticks, g_update_entries);

				RestoreHaloFocusSubclass();
				g_hsc_queue_head = 0;
				g_hsc_queue_count = 0;
				HscThreadStopAll();

				Memory::WriteRelativeJmp(&Yelo::Players::UpdateForServer, reinterpret_cast<void*>(Yelo::Players::PTR_PLAYERS_UPDATE_BEFORE_GAME_SERVER_HOOK), true);
				Memory::WriteRelativeJmp(&Yelo::Players::UpdateForClient, reinterpret_cast<void*>(Yelo::Players::PTR_PLAYERS_UPDATE_BEFORE_GAME_CLIENT_HOOK), true);

				/* restore the original instructions of the two damage-effect
				   hooks (the dispatch hook's 6-byte instruction was only
				   overwritten in its first 5 bytes, so rewriting all 6 is
				   safe; the player_effect_start hook gets its saved bytes) */
				{
					/* "mov eax,[eax+218h]" (0x4F238A) and "mov ecx,ds:[0x815920]"
					   (0x457660): the original 6 bytes each, restored on Dispose
					   (the hooks only overwrote their first 5 bytes) */
					static const byte original_dispatch[6] = { 0x8B, 0x80, 0x18, 0x02, 0x00, 0x00 };
					static const byte original_effect_start[6] = { 0x8B, 0x0D, 0x20, 0x59, 0x81, 0x00 };
					static const byte original_add_player[6] = { 0x53, 0x56, 0x8B, 0xF0, 0x32, 0xDB };
					static const byte original_msg23_handler[6] = { 0x83, 0xEC, 0x28, 0x57, 0x8B, 0xF8 };
					static const byte original_out_of_sync[5] = { 0xA0, 0x68, 0x34, 0x63, 0x00 };
					static const byte original_action_dequeue[6] = { 0x53, 0x55, 0x8B, 0x6C, 0x24, 0x0C };
					static const byte original_action_sum[6] = { 0x33, 0xF6, 0x3B, 0xD1, 0x74, 0x25 };
					static const byte original_action_entry[6] = { 0x8B, 0x04, 0x97, 0x8B, 0x58, 0x04 };
					static const byte original_msg24[9] = { 0x83, 0xEC, 0x2C, 0x8B, 0x86, 0xDC, 0x0A, 0x00, 0x00 };
					static const byte original_msg25[9] = { 0x8B, 0x86, 0xDC, 0x0A, 0x00, 0x00, 0x83, 0xEC, 0x20 };
					static const byte original_send_to_machine[5] = { 0x51, 0x53, 0x57, 0x8B, 0xF8 };
					Memory::WriteMemory(reinterpret_cast<void*>(k_ptr_damage_effect_dispatch), original_dispatch, sizeof(original_dispatch));
					Memory::WriteMemory(reinterpret_cast<void*>(k_ptr_player_effect_start), original_effect_start, sizeof(original_effect_start));
					Memory::WriteMemory(reinterpret_cast<void*>(k_ptr_client_add_player_to_game), original_add_player, sizeof(original_add_player));
					Memory::WriteMemory(reinterpret_cast<void*>(k_ptr_client_msg23_handler), original_msg23_handler, sizeof(original_msg23_handler));
					Memory::WriteMemory(reinterpret_cast<void*>(k_ptr_client_out_of_sync), original_out_of_sync, sizeof(original_out_of_sync));
					if(k_ptr_action_queue_dequeue)
						Memory::WriteMemory(reinterpret_cast<void*>(k_ptr_action_queue_dequeue), original_action_dequeue, sizeof(original_action_dequeue));
					if(k_ptr_action_queue_sum)
						Memory::WriteMemory(reinterpret_cast<void*>(k_ptr_action_queue_sum), original_action_sum, sizeof(original_action_sum));
					if(k_ptr_action_queue_entry)
						Memory::WriteMemory(reinterpret_cast<void*>(k_ptr_action_queue_entry), original_action_entry, sizeof(original_action_entry));
					Memory::WriteMemory(reinterpret_cast<void*>(k_ptr_client_msg24_handler), original_msg24, sizeof(original_msg24));
					Memory::WriteMemory(reinterpret_cast<void*>(k_ptr_client_msg25_handler), original_msg25, sizeof(original_msg25));
					if(k_ptr_server_send_to_machine)
						Memory::WriteMemory(reinterpret_cast<void*>(k_ptr_server_send_to_machine), original_send_to_machine, sizeof(original_send_to_machine));
				}

				c_settings_bots::Unregister(Settings::Manager());
				g_actions.clear();
				g_bots_initialized = false;
				g_initialized = false;
				/* §139: restore tag_index->count before the DLL unloads */
				Donor::DisposeExternalPool();
				Lua::Dispose();
				Menu::Dispose();
				MasterWindow::Dispose();
				TraceFileClose();
				CampaignLogClose();
			}

			/* §158E: objects whose animation handle is not a tag handle crash the
			   engine in its object update (0x4FBC20 reads [def+0x78] from
			   tag_instances with that handle; an index past the map's tag count
			   lands in the 0xCA fill and faults at 0x4FBD24). They are put back
			   to NONE as soon as the map exists, before the object loop runs. */
			static void RepairBrokenObjectAnimations(bool force = false)
			{
				/* §158G: the engine rewrites object.animation when it
				   (re)initializes an object, so a single pass is not enough:
				   the table is checked on every tick of the first seconds of
				   the map, always before the engine's object loop runs */
				if(!force)
				{
					if(g_map_loaded_tick < 0)
						return;
					if(Yelo::blam::game_time_get() > g_map_loaded_tick + k_anim_repair_ticks)
						return;
				}

				auto* tag_index = Yelo::TagGroups::Index();
				if(!tag_index || tag_index->count == 0)
					return;	/* the tag table is not ready yet: retry next tick */
				const int32 tag_count = static_cast<int32>(tag_index->count);

				auto& headers = Yelo::Objects::ObjectHeader();
				int32 repaired = 0;
				for(int32 index = 0; index < headers.Header.max_datum; index++)
				{
					auto& header = headers.Datums()[index];
					if(!header.GetHeader() || !header.address)
						continue;
					auto* object = reinterpret_cast<Yelo::Objects::s_object_data*>(header.address);
					/* §158F: never write to a biped's (or any unit's) animation:
					   the engine's biped update does not tolerate a NONE there */
					if(object->type == Yelo::Enums::_object_type_biped)
						continue;
					const Yelo::datum_index animation = object->animation.definition_index;
					if(animation.IsNull())
						continue;
					const int32 animation_index = animation.index;
					bool broken = (animation_index < 0 || animation_index >= tag_count);
					if(!broken)
					{
						/* §158G: an index inside the table is not enough: the
						   instance must have its tag data in memory, or the
						   engine reads base_address 0 (or 0xCA) and crashes */
						auto* instances = Yelo::TagGroups::Instances();
						if(!instances || !instances[animation_index].base_address)
							broken = true;
					}
					if(!broken)
						continue;

					CampaignLog("[MAP] repair: object %d (def 0x%08X, type %d) had an invalid animation handle 0x%08X -> NONE",
						index, static_cast<unsigned>(object->definition_index.handle),
						static_cast<int32>(object->type),
						static_cast<unsigned>(animation.handle));
					HuntLog("[HUNT] repair: object %d def=0x%08X type=%d anim=0x%08X -> NONE",
						index, static_cast<unsigned>(object->definition_index.handle),
						static_cast<int32>(object->type),
						static_cast<unsigned>(animation.handle));
					object->animation.definition_index = Yelo::datum_index::null;
					repaired++;
				}
				if(repaired > 0)
					CampaignLog("[MAP] repaired %d object(s) with an invalid animation handle", repaired);
			}

			/* §158F: black-box crash hunt log. A dedicated file next to the
			   executable, flushed after every line so the last line executed
			   before an exception is always on disk. */
			/* 159G: first tick after in_progress 0 -> 1 in which the engine has finished
   restoring the savegame's objects (children included) */
static long g_world_ready_tick = -1;

void BeginWorldWarmup(long ticks)
{
    g_world_ready_tick = Yelo::blam::game_time_get() + ticks;
    HuntLog("[HUNT] world warmup: %ld ticks (savegame objects loading)", ticks);
}

bool WorldReady()
{
    if(!Yelo::blam::game_in_progress())
        return false;
    if(g_world_ready_tick < 0)
        return true;
    return Yelo::blam::game_time_get() >= g_world_ready_tick;
}

void HuntLog(const char* format, ...)
			{
				static FILE* file = nullptr;
				if(!file)
				{
					char path[MAX_PATH] = {0};
					if(GetModuleFileNameA(nullptr, path, MAX_PATH) == 0)
						return;
					char* slash = strrchr(path, '\\');
					if(!slash)
						return;
					slash[1] = 0;
					strcat_s(path, "opence_crash_hunt.log");
					if(fopen_s(&file, path, "a") != 0 || !file)
					{
						file = nullptr;
						return;
					}
					fputs("===== opence crash hunt =====\n", file);
				}
				va_list arguments;
				va_start(arguments, format);
				vfprintf(file, format, arguments);
				va_end(arguments);
				fputc('\n', file);
				fflush(file);
			}

			/* §158E: read-only probe of the object the engine chokes on
			   (object index 1, the one at 0x40066B08 in the crash dumps). It
			   tells whether its animation handle is already garbage before any
			   of our code runs. */
			static void TraceObjectOneProbe(const char* step)
			{
				auto& headers = Yelo::Objects::ObjectHeader();
				if(headers.Header.max_datum <= 1)
				{
					CampaignLog("[TICK0] %s: object table has %d datums (no index 1)",
						step, static_cast<int32>(headers.Header.max_datum));
					return;
				}
				const auto& header = headers.Datums()[1];
				if(!header.GetHeader() || !header.address)
				{
					CampaignLog("[TICK0] %s: object 1 not live (header 0x%04X)",
						step, static_cast<unsigned>(header.GetHeader()));
					return;
				}
				auto* object = reinterpret_cast<Yelo::Objects::s_object_data*>(header.address);
				const unsigned animation_handle = static_cast<unsigned>(object->animation.definition_index.handle);
				unsigned animation_base = 0;
				if(animation_handle != 0xFFFFFFFF)
				{
					auto* tag_index = Yelo::TagGroups::Index();
					auto* instances = Yelo::TagGroups::Instances();
					const int32 animation_index = static_cast<short>(animation_handle & 0xFFFF);
					if(tag_index && instances && animation_index >= 0 &&
					   animation_index < static_cast<int32>(tag_index->count))
						animation_base = static_cast<unsigned>(
							reinterpret_cast<uintptr_t>(instances[animation_index].base_address));
				}
				CampaignLog("[TICK0] %s: object 1 def=0x%08X type=0x%X scale=0x%08X anim=0x%08X animBase=0x%08X pos=(%.2f %.2f %.2f)",
					step,
					static_cast<unsigned>(object->definition_index.handle),
					static_cast<unsigned>(object->type),
					*reinterpret_cast<unsigned*>(&object->scale),
					animation_handle, animation_base,
					object->position.x, object->position.y, object->position.z);
			}

			void API_FUNC InitializeForNewMap()
			{
				/* §158C: the component initialize can run before the engine has
				   finished loading the map (the loading screen). Nothing of the
				   mod may read the scenario, the tag table or the BSP then: it
				   is deferred to the first real tick of the loaded map. */
				if(!Map::IsMapLoaded())
				{
					g_map_init_pending = true;
					g_map_loaded_tick = -1;
					CampaignLog("[MAP] InitializeForNewMap deferred: the map is not loaded yet");
					return;
				}
				g_map_init_pending = false;
				g_map_loaded_tick = Yelo::blam::game_time_get();

				CampaignLog("[MAP] init step 1/8: seed + state reset");
				/* §158E: the object's state before any of our steps run */
				TraceObjectOneProbe("init start");

				/* the bots' random numbers run on a seed that is fixed for the
				   game, so two runs of the same game are the same */
				SetGameSeed(Yelo::blam::game_time_get());
				/* §158E: first chance to fix an object whose animation handle
				   is not a tag handle (the engine would crash on it) */
				RepairBrokenObjectAnimations(true);

				TraceFile(false, "new map: enabled %d, count setting %d, bots.c wants %ld",
					Enabled() ? 1 : 0,
					c_settings_bots::Instance().Get().m_count.GetConst(),
					bots_wanted_count());

				g_actions.clear();
				g_bots_initialized = false;
				for(int32 m = 0; m < static_cast<int32>(Yelo::Enums::k_maximum_network_machine_count); m++)
					g_bots_ready_tick[m] = -1;
				g_bots_respawn_tick = -1;
				g_campaign_bad_biped_count = 0;
				g_last_campaign_tick = -1;
				g_campaign_purge_ticks = 20;
				g_was_in_progress = false;
				g_donor_injected_for_map = false;
				for(int32 slot = 0; slot < k_maximum_bots; slot++)
				{
					g_campaign_bot_units[slot] = Yelo::datum_index::null;
					g_campaign_spawn_tick[slot] = -1;
					g_campaign_respawn_tick[slot] = -1;
					g_campaign_weapon_choices[slot] = Yelo::datum_index::null;
				}

				/* the one-shot reports start over on the new map */
				g_bot_effect_reported = 0;
				g_local_overwrite_reported = 0;

				/* §158I: the handles of forged enemies belong to the old map:
				   resolving them on the new one and driving them with
				   unit_control is what corrupted an object of the new map */
				for(int32 slot = 0; slot < 16; slot++)
					g_forge_enemy_units[slot] = Yelo::datum_index::null;

				/* safety net: if the previous game's bot state somehow
				   survived (a path that skipped DisposeFromOldMap), clean
				   it now, before the new game's roster is used */
				if(AnyBotSlotRegistered())
				{
					TraceFile(true, "new map: stale bot state found, resetting before the new game");
					ResetBotStateForNewGame();
				}

				/* the pathfinding is over the map's collision BSP: the old
				   map's is forgotten (the new one is read when the bots
				   search) */
				opence_bots_path_reset();

				CampaignLog("[MAP] init step 2/8: path/map layer reset");

				/* Fase 4A/4B: the map's tactical layer and the item layer
				   are read for the new map */
				Map::Reset();
				Map::OnMapLoad();

				CampaignLog("[MAP] init step 3/8: map layer read");

				/* §158B: prove at every map start that the campaign pipeline
				   only runs on a fully loaded campaign map */
				CampaignLog("[MAP] InitializeForNewMap: map loaded %d campaign %d",
					Map::IsMapLoaded() ? 1 : 0, IsCampaignMap() ? 1 : 0);

				/* T0/T1: enumerate donor maps and log their bipd/weap roots
				   and dependency graph. Nothing is injected into the live map. */
				CampaignLog("[MAP] init step 4/8: donor scan");
				BootLogLine("donor pipeline: new map, scanning <exe>\\bots\\donor_maps");
				Donor::ScanOnMapLoad();

				/* T2/T3 never touch a networked table: inject only in a local
				   game (campaign or no remote client joined). */
				{
					bool remote_client = false;
					for(int32 m = 0; m < static_cast<int32>(Yelo::Enums::k_maximum_network_machine_count); m++)
						if(MachineIsRemote(m))
							remote_client = true;
					if(IsCampaignMap() || !remote_client)
					{
						Donor::InjectOnMapLoad();
						BootLogLine("donor pipeline: injected bipeds %ld, weapons %ld",
							Donor::InjectedBipedCount(), Donor::InjectedWeaponCount());
						g_donor_injected_for_map = Donor::BipedCount() > 0 || Donor::WeaponCount() > 0;
					}
					else
						TraceFile(false, "donor injection skipped: remote clients are joined");
				}

				CampaignLog("[MAP] init step 5/8: donor inject");

				Weapons::Reset();
				Vehicles::Reset();
				Movement::Reset();

				/* §158D: this only queues the work (LuaBridge reset, forge_core
				   and on_map_load run in ProcessPendingMapLoad, in a game tick
				   of the loaded map) */
				Lua::OnMapLoad("");

				CampaignLog("[MAP] init step 6/8: Lua map load queued");

				/* §158Z: no purge at map start. The registry is empty here and the
				   map's own AI bipeds must never be touched; the deferred revert
				   purge (45 ticks) clears only our own stale handles. */
				g_campaign_purge_pending = false;
				CampaignLog("[MAP] init step 7/8: purge skipped (registry only)");
				g_zombie_sweep_done = false;
				g_zombie_sweep_at_tick = -1;

				if(Enabled())
				{
					EnsureBotsInitialized();
					EnsureBotPlayers();
				}

				CampaignLog("[MAP] init step 8/8: done");
				/* §158E: probe before the engine's first in-game ticks */
				TraceObjectOneProbe("after init");
			}

			void API_FUNC DisposeFromOldMap()
			{
				TraceFile(false, "old map disposed: server ticks %d, client ticks %d, frame updates %d",
					g_server_ticks, g_client_ticks, g_update_entries);

				/*
				 * Full reset for the transition between games (game ->
				 * levels\ui\ui -> new START GAME): the lobby roster
				 * (server->game.players) and client_machines survive the
				 * map change, so every trace of the bots is removed here,
				 * before SERVER SETUP configures the new room. Stale bot
				 * roster entries (player_list_index up to 15) are what
				 * crashed START GAME at 0x479530 when the new room had a
				 * smaller MAX PLAYERS.
				 */
				ResetBotStateForNewGame();

				/* T3: the external bitmap/sound pool belongs to this map */
				Donor::DisposeExternalPool();

				/* the old map's collision BSP is forgotten */
				opence_bots_path_reset();

				/* Fase 4: the map layer and the item layer forget the old map */
				Map::Reset();
				Weapons::Reset();
				Vehicles::Reset();
				Movement::Reset();

				if(g_bots_initialized)
				{
					bots_dispose_from_old_map();
					g_bots_initialized = false;
				}
			}

			/* 159J (Via B / Chimera Bloque 1): camera FOV override and frame throttle.
   Both are additive: no engine hook, no write_jmp_call. The FOV is written on
   the render camera each tick (Chimera fix/fov_fix.cpp behaviour) and the
   throttle sleeps the render thread the remainder of the frame budget
   (Chimera command/client/enhancement/throttle.cpp behaviour). */
static float g_fov_override_deg = 0.0f;      /* 0 = engine default */
static int32 g_fps_cap = 0;                  /* 0 = uncapped */
static DWORD g_last_frame_ms = 0;

float CameraFovOverrideDegrees() { return g_fov_override_deg; }
void SetCameraFovOverrideDegrees(float degrees)
{
    g_fov_override_deg = (degrees > 5.0f && degrees < 170.0f) ? degrees : 0.0f;
}
int32 FpsCap() { return g_fps_cap; }
void SetFpsCap(int32 fps) { g_fps_cap = (fps > 10 && fps <= 1000) ? fps : 0; }

/* 160a fix: true when the render camera is not at the local player's unit
   (debug_camera / observer active): camera-based render overrides must not
   run there (they stretched the view). */
static bool IsObserverOrDebugCameraActive()
{
    if(!Yelo::blam::game_in_progress())
        return false;
    auto* globals = Yelo::Render::RenderGlobals();
    if(!globals)
        return false;
    const Yelo::Players::s_player_datum* local = LocalPlayer(nullptr);
    if(!local || local->slave_unit_index.IsNull())
        return false;
    auto* unit = Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(
        local->slave_unit_index);
    if(!unit)
        return false;
    /* vehicle/passenger (or any parented/observer unit) -> external camera */
    if(!unit->object.parent_object_index.IsNull())
        return true;
    Yelo::real_point3d world;
    if(!UnitWorldPosition(unit, &world))
        world = unit->object.position;
    const float dx = globals->camera.point.x - world.x;
    const float dy = globals->camera.point.y - world.y;
    const float dz = globals->camera.point.z - world.z;
    return (dx*dx + dy*dy + dz*dz) > (2.5f * 2.5f);
}

static void ApplyCameraFovOverride()
{
    if(g_fov_override_deg <= 5.0f)
        return;
    if(!Yelo::blam::game_in_progress())
        return;
    if(IsObserverOrDebugCameraActive())
        return;
    auto* globals = Yelo::Render::RenderGlobals();
    if(!globals)
        return;
    globals->camera.vertical_field_of_view = g_fov_override_deg * 0.01745329252f;
}

/* 159K (Via B / Chimera Bloque 2): render camera interpolation.
   Chimera keeps two camera buffers and blends them with the tick progress
   (fix/interpolate/camera.cpp). Here the same idea is applied to the camera
   the engine is about to render with: the logical camera (and every bot at
   30 Hz) is never modified, only RenderGlobals()->camera between ticks. */
static bool g_interpolate_enabled = true;
static long g_interp_last_tick = -1;
static DWORD g_interp_tick_ms = 0;
static Yelo::real_point3d g_interp_prev_point = {};
static Yelo::real_point3d g_interp_cur_point = {};
static Yelo::real_vector3d g_interp_prev_forward = {};
static Yelo::real_vector3d g_interp_cur_forward = {};
static Yelo::real_vector3d g_interp_prev_up = {};
static Yelo::real_vector3d g_interp_cur_up = {};
static bool g_interp_have_data = false;

bool InterpolationEnabled() { return g_interpolate_enabled; }
void SetInterpolationEnabled(bool enabled) { g_interpolate_enabled = enabled; }

static float InterpLerp(float a, float b, float t) { return a + (b - a) * t; }

static void ApplyCameraInterpolation()
{
    if(!g_interpolate_enabled || !Yelo::blam::game_in_progress())
        return;
    if(IsObserverOrDebugCameraActive())
        return;
    auto* globals = Yelo::Render::RenderGlobals();
    if(!globals)
        return;

    const long tick = Yelo::blam::game_time_get();
    const DWORD now_ms = GetTickCount();
    if(tick != g_interp_last_tick)
    {
        g_interp_prev_point = g_interp_cur_point;
        g_interp_prev_forward = g_interp_cur_forward;
        g_interp_prev_up = g_interp_cur_up;
        g_interp_cur_point = globals->camera.point;
        g_interp_cur_forward = globals->camera.forward;
        g_interp_cur_up = globals->camera.up;
        g_interp_last_tick = tick;
        g_interp_tick_ms = now_ms;
        if(!g_interp_have_data)
        {
            g_interp_prev_point = g_interp_cur_point;
            g_interp_prev_forward = g_interp_cur_forward;
            g_interp_prev_up = g_interp_cur_up;
            g_interp_have_data = true;
        }
    }
    if(!g_interp_have_data)
        return;

    float progress = static_cast<float>(now_ms - g_interp_tick_ms) / 33.3333f;
    if(progress < 0.0f) progress = 0.0f;
    if(progress > 1.0f) progress = 1.0f;

    /* teleport / respawn: never drag the camera across the level */
    const float dx = g_interp_cur_point.x - g_interp_prev_point.x;
    const float dy = g_interp_cur_point.y - g_interp_prev_point.y;
    const float dz = g_interp_cur_point.z - g_interp_prev_point.z;
    if((dx*dx + dy*dy + dz*dz) > (25.0f * 25.0f))
        return;

    globals->camera.point.x = InterpLerp(g_interp_prev_point.x, g_interp_cur_point.x, progress);
    globals->camera.point.y = InterpLerp(g_interp_prev_point.y, g_interp_cur_point.y, progress);
    globals->camera.point.z = InterpLerp(g_interp_prev_point.z, g_interp_cur_point.z, progress);
    globals->camera.forward.i = InterpLerp(g_interp_prev_forward.i, g_interp_cur_forward.i, progress);
    globals->camera.forward.j = InterpLerp(g_interp_prev_forward.j, g_interp_cur_forward.j, progress);
    globals->camera.forward.k = InterpLerp(g_interp_prev_forward.k, g_interp_cur_forward.k, progress);
    globals->camera.up.i = InterpLerp(g_interp_prev_up.i, g_interp_cur_up.i, progress);
    globals->camera.up.j = InterpLerp(g_interp_prev_up.j, g_interp_cur_up.j, progress);
    globals->camera.up.k = InterpLerp(g_interp_prev_up.k, g_interp_cur_up.k, progress);
}

/* 159L (Via B / Chimera Bloque 2 cierre): first person viewmodel interpolation.
   Chimera (fix/interpolate/fp.cpp) keeps two copies of the FP node data and
   blends them by tick progress. BlamLib exposes the same block inside
   s_first_person_weapon (node_matrices at +0x108C, 64 matrices): we blend only
   that render data, never the animation/logic state of the 30 Hz tick. */
static bool g_fp_blend_have_data = false;
static float g_fp_prev_matrices[64 * 12] = {};
static float g_fp_cur_matrices[64 * 12] = {};

/* 159O: in a vehicle there is no FP viewmodel pass to interpolate (and the
   passenger's transforms are seat-local): skip it entirely. */
static bool LocalPlayerInVehicle()
{
    auto& players = Yelo::Players::Players();
    for(int32 i = 0; i < players.Header.max_datum; i++)
    {
        auto& candidate = players.Datums()[i];
        if(candidate.GetHeader() == 0 || candidate.local_player_index < 0)
            continue;
        if(candidate.slave_unit_index.IsNull())
            return false;
        auto* unit = Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(
            candidate.slave_unit_index);
        return unit && !unit->object.parent_object_index.IsNull();
    }
    return false;
}

static float* FpNodeMatrices()
{
    if(LocalPlayerInVehicle())
        return nullptr;
    auto* fp = Yelo::GameUI::FirstPersonWeapons();
    if(!fp)
        return nullptr;
    auto& local = fp->local_players[0];
    if(!*local.GetIsVisible() || local.GetWeaponIndex()->IsNull())
        return nullptr;
    return reinterpret_cast<float*>(reinterpret_cast<byte*>(&local) + 0x108C);
}

static void ApplyFpViewModelInterpolation()
{
    if(!g_interpolate_enabled || !Yelo::blam::game_in_progress())
        return;
    auto* matrices = FpNodeMatrices();
    if(!matrices)
    {
        g_fp_blend_have_data = false;
        return;
    }

    const long tick = Yelo::blam::game_time_get();
    if(tick != g_interp_last_tick)
    {
        memcpy(g_fp_prev_matrices, g_fp_cur_matrices, sizeof(g_fp_prev_matrices));
        memcpy(g_fp_cur_matrices, matrices, sizeof(g_fp_cur_matrices));
        g_fp_blend_have_data = true;
    }
    if(!g_fp_blend_have_data)
    {
        memcpy(g_fp_cur_matrices, matrices, sizeof(g_fp_cur_matrices));
        memcpy(g_fp_prev_matrices, matrices, sizeof(g_fp_prev_matrices));
        g_fp_blend_have_data = true;
        return;
    }

    float progress = static_cast<float>(GetTickCount() - g_interp_tick_ms) / 33.3333f;
    if(progress < 0.0f) progress = 0.0f;
    if(progress > 1.0f) progress = 1.0f;

    const int count = 64 * 12;
    for(int i = 0; i < count; i++)
        matrices[i] = InterpLerp(g_fp_prev_matrices[i], g_fp_cur_matrices[i], progress);
}

/* 159L: safe render fix (z-fighting near plane, Chimera fix/z_fighting.cpp).
   Only the camera's z_near is written; no D3D9 device state, no shader
   patching and no device hook (0x51B960 / 0x519751 stay untouched). */
static int32 g_render_fixes_mask = 1;

bool RenderFixesEnabled() { return g_render_fixes_mask != 0; }
void SetRenderFixesEnabled(bool enabled) { g_render_fixes_mask = enabled ? 1 : 0; }
int32 RenderFixesMask() { return g_render_fixes_mask; }
void SetRenderFixesMask(int32 mask) { g_render_fixes_mask = (mask >= 0 && mask <= 7) ? mask : 1; }

static void ApplySafeRenderFixes()
{
    if((g_render_fixes_mask & 1) == 0 || !Yelo::blam::game_in_progress())
        return;
    if(IsObserverOrDebugCameraActive())
        return;
    auto* globals = Yelo::Render::RenderGlobals();
    if(!globals)
        return;
    auto* fp = Yelo::GameUI::FirstPersonWeapons();
    const bool first_person = fp && *fp->local_players[0].GetIsVisible() &&
        !LocalPlayerInVehicle();
    globals->camera.z_near = first_person ? 0.01171875f : 0.0312585f;
}

/* 159M (Via B / Chimera Bloques 4-5): forced maximum model LOD.
   Chimera patches the LOD selection instruction (fix/model_detail.cpp). Here
   the engine's own debug override is used instead, which is pure data:
   rasterizer debug_options.debug_model_lod = 0 -> highest detail, -1 -> engine
   default. No code patching, no D3D9 state. */
static bool g_lod_forced = true;
static bool g_lod_was_applied = false;

bool ModelLodForced() { return g_lod_forced; }
void SetModelLodForced(bool forced) { g_lod_forced = forced; }

static void ApplyModelLodOverride()
{
    if(!Yelo::blam::game_in_progress())
        return;
    auto* debug = Yelo::Rasterizer::DebugOptions();
    if(!debug)
        return;
    if(g_lod_forced)
    {
        debug->debug_model_lod = 0;
        g_lod_was_applied = true;
    }
    else if(g_lod_was_applied)
    {
        debug->debug_model_lod = -1;
        g_lod_was_applied = false;
    }
}

/* 159N (Via B / Chimera Bloque 6): console utilities + simple persistence.
   Preferences live in <exe>\bots\chimera_prefs.cfg (never init.txt) and are
   reloaded by PrefsLoad() when the module initialises. */
static void PrefsPath(char* out, size_t out_size)
{
    out[0] = 0;
    if(GetModuleFileNameA(nullptr, out, static_cast<DWORD>(out_size)) == 0)
        return;
    char* slash = strrchr(out, '\\');
    if(!slash)
        return;
    slash[1] = 0;
    strcat_s(out, out_size, "bots\\chimera_prefs.cfg");
}

void PrefsSave()
{
    char path[MAX_PATH] = {};
    PrefsPath(path, sizeof(path));
    if(!path[0])
        return;
    CreateDirectoryA("bots", nullptr);
    FILE* file = nullptr;
    if(fopen_s(&file, path, "w") != 0 || !file)
        return;
    fprintf(file, "fov=%.2f\n", g_fov_override_deg);
    fprintf(file, "fps_cap=%ld\n", static_cast<long>(g_fps_cap));
    fprintf(file, "interpolate=%d\n", g_interpolate_enabled ? 1 : 0);
    fprintf(file, "render_fixes=%ld\n", static_cast<long>(g_render_fixes_mask));
    fprintf(file, "lod=%d\n", g_lod_forced ? 1 : 0);
    fclose(file);
}

void PrefsLoad()
{
    char path[MAX_PATH] = {};
    PrefsPath(path, sizeof(path));
    if(!path[0])
        return;
    FILE* file = nullptr;
    if(fopen_s(&file, path, "r") != 0 || !file)
        return;
    char line[128];
    while(fgets(line, sizeof(line), file))
    {
        float f = 0.0f;
        long l = 0;
        if(sscanf_s(line, "fov=%f", &f) == 1)
            SetCameraFovOverrideDegrees(f);
        else if(sscanf_s(line, "fps_cap=%ld", &l) == 1)
            SetFpsCap(static_cast<int32>(l));
        else if(sscanf_s(line, "interpolate=%ld", &l) == 1)
            SetInterpolationEnabled(l != 0);
        else if(sscanf_s(line, "render_fixes=%ld", &l) == 1)
            SetRenderFixesMask(static_cast<int32>(l));
        else if(sscanf_s(line, "lod=%ld", &l) == 1)
            SetModelLodForced(l != 0);
    }
    fclose(file);
    HuntLog("[HUNT] chimera prefs loaded from %s", path);
}

void PrintPlayerInfo()
{
    auto& players = Yelo::Players::Players();
    const Yelo::Players::s_player_datum* player = nullptr;
    int32 index = -1;
    for(int32 i = 0; i < players.Header.max_datum; i++)
    {
        auto& candidate = players.Datums()[i];
        if(candidate.GetHeader() == 0)
            continue;
        if(candidate.local_player_index >= 0)
        {
            player = &candidate;
            index = i;
            break;
        }
    }
    if(!player)
    {
        Yelo::blam::console_response_printf(false, "player_info: no local player");
        return;
    }
    auto* unit = player->slave_unit_index.IsNull() ? nullptr
        : Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(
            player->slave_unit_index);
    if(!unit)
    {
        Yelo::blam::console_response_printf(false,
            "player_info: slot %d team %d unit none", index, player->team_index);
        return;
    }
    Yelo::blam::console_response_printf(false,
        "player_info: slot %d team %d unit 0x%08X pos (%.2f %.2f %.2f) hp %.0f sh %.0f",
        index, player->team_index, player->slave_unit_index.handle,
        unit->object.position.x, unit->object.position.y, unit->object.position.z,
        unit->object.damage.health, unit->object.damage.shield);
}

bool TeleportLocalPlayer(float x, float y, float z)
{
    auto& players = Yelo::Players::Players();
    const Yelo::Players::s_player_datum* player = nullptr;
    for(int32 i = 0; i < players.Header.max_datum; i++)
    {
        auto& candidate = players.Datums()[i];
        if(candidate.GetHeader() != 0 && candidate.local_player_index >= 0)
        {
            player = &candidate;
            break;
        }
    }
    if(!player || player->slave_unit_index.IsNull())
        return false;
    auto* unit = Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(
        player->slave_unit_index);
    if(!unit)
        return false;
    Yelo::real_point3d point = { x, y, z + 0.25f };
    Yelo::blam::object_set_position(player->slave_unit_index, &point, nullptr, nullptr);
    HuntLog("[HUNT] tp: local player -> (%.1f %.1f %.1f)", x, y, z);
    return true;
}

/* 159U (Via B): .yelo / shader-extension switch. On a .yelo map, with the
   ShaderExtension enabled or with the GBuffer active the engine already owns
   the shader/state pipeline, so every Chimera-style visual fix must stand
   down (only the basic z_near stays available). */
bool IsYeloOrShaderExtActive()
{
    if(!Map::IsMapLoaded())
        return false;
    auto* globals = Yelo::Cache::CacheFileGlobals();
    if(globals && globals->cache_header.yelo.signature ==
       Yelo::Cache::s_cache_header_yelo_base::k_signature)
        return true;
    if(Yelo::Rasterizer::ShaderExtension::ExtensionsEnabled())
        return true;
    if(Yelo::DX9::c_gbuffer_system::g_system_enabled)
        return true;
    return false;
}

static void ApplyFrameThrottle()
{
    if(g_fps_cap <= 0)
        return;
    const DWORD now_ms = GetTickCount();
    const DWORD budget = 1000u / static_cast<DWORD>(g_fps_cap);
    if(g_last_frame_ms != 0)
    {
        const DWORD elapsed = now_ms - g_last_frame_ms;
        if(elapsed < budget)
            Sleep(budget - elapsed);
    }
    g_last_frame_ms = GetTickCount();
}

void API_FUNC Update(real delta_time)
			{
				(void)delta_time;

				/* 160a Paso 1: focus-loss pause block (subclasses the Halo window) */
				EnsureHaloFocusSubclass();
				/* 160a Paso 2: external master window cycle (F10) */
				MasterWindow::Tick();

				/* 159J: FOV override + FPS cap (Via B / Chimera Bloque 1) */
				ApplyCameraFovOverride();
				ApplyFrameThrottle();
				ApplyCameraInterpolation();
				ApplyFpViewModelInterpolation();
				ApplySafeRenderFixes();
				ApplyModelLodOverride();

				if(g_update_entries < k_verbose_entries)
				{
					g_update_entries++;
					TraceFile(false, "update entry #%d: tick %ld in_progress %d conn %s mayact %s",
						g_update_entries,
						CurrentTick(),
						Yelo::blam::game_in_progress() ? 1 : 0,
						ConnectionName(),
						MayActReason() ? MayActReason() : "yes");
				}

				/* §158C: while the engine is still loading the map it updates
				   the objects and calls this Update() from inside that same
				   loop: the mod does nothing at all until the map is loaded
				   (no donor scan, no menu/overlay, no Lua, no object access) */
				if(MapIsStillLoading())
				{
					static DWORD last_loading_log = 0;
					const DWORD wall = GetTickCount();
					if(last_loading_log == 0 || wall - last_loading_log >= 2000)
					{
						last_loading_log = wall;
						CampaignLog("[MAP] map still loading: mod update suppressed");
					}
					return;
				}

				/* §158C: a map that was not ready when InitializeForNewMap
				   ran (the loading screen) is initialized on the first real
				   tick of the loaded map */
				if(g_map_init_pending && Map::IsMapLoaded())
				{
					CampaignLog("[MAP] pending InitializeForNewMap runs now (map loaded)");
					InitializeForNewMap();
				}

				/* §158E: the first in-game ticks belong to the engine (network
				   roster, object setup). The mod only repairs a provably broken
				   object animation handle and probes, read-only. */
				if(InMapGraceWindow())
				{
					RepairBrokenObjectAnimations();
					static long last_grace_tick = -1;
					const long grace_tick = Yelo::blam::game_time_get();
					if(grace_tick != last_grace_tick)
					{
						last_grace_tick = grace_tick;
						CampaignLog("[TICK0] grace: tick %ld (+%ld of %ld), mod inert",
							grace_tick,
							g_map_loaded_tick < 0 ? -1 : grace_tick - g_map_loaded_tick,
							k_map_grace_ticks);
						TraceObjectOneProbe("grace");
					}
					return;
				}

				/* §158E: any object that appeared later with a broken animation
				   handle is repaired before the engine's object loop runs */
				RepairBrokenObjectAnimations();
				if(HuntWindow())
					HuntLog("[HUNT] t=+%ld A: grace over, repair done (repaired=%d)", HuntOffset(), 0);

				/* §158D: the Lua/Forge work queued by OnMapLoad runs here, in a
				   real game tick (forge_core.lua 30 ticks after the map load) */
				if(Map::IsMapLoaded())
				{
					if(HuntWindow()) HuntLog("[HUNT] t=+%ld B: Lua::ProcessPendingMapLoad", HuntOffset());
					Lua::ProcessPendingMapLoad();
					if(HuntWindow()) HuntLog("[HUNT] t=+%ld B2: lua pending done", HuntOffset());
					if(HuntWindow()) TraceObjectOneProbe("after B2 (lua)");
				}

				/* §108: DonorMapManager is driven from the very first Update()
				   that sees a game (the campaign path can return early at
				   MayAct/IsCampaignMap before CampaignControlTick runs). */
				{
					/* §117: one scan per playable map (cache_type != 2 and a
					   name other than "ui"), even during the opening
					   cinematic, without waiting for the local unit */
					static char last_donor_map[32] = {0};
					auto* cache_globals = Yelo::Cache::CacheFileGlobals();
					const char* donor_map = (cache_globals && cache_globals->cache_header.name[0])
					    ? cache_globals->cache_header.name : "";
					const bool playable = cache_globals &&
					    cache_globals->cache_header.cache_type != 2 &&
					    donor_map[0] && _stricmp(donor_map, "ui") != 0;
					if(playable && _stricmp(donor_map, last_donor_map) != 0)
					{
						strcpy_s(last_donor_map, sizeof(last_donor_map), donor_map);
						bool remote_client = false;
						for(int32 m = 0; m < static_cast<int32>(Yelo::Enums::k_maximum_network_machine_count); m++)
							if(MachineIsRemote(m))
								remote_client = true;
						if(IsCampaignMap() || !remote_client)
						{
							BootLogLine("donor pipeline: map '%s' loaded, scanning donor_maps", donor_map);
							if(HuntWindow()) HuntLog("[HUNT] t=+%ld C: donor scan '%s'", HuntOffset(), donor_map);
							Donor::ScanOnMapLoad();
							if(HuntWindow()) HuntLog("[HUNT] t=+%ld C2: donor inject", HuntOffset());
							Donor::InjectOnMapLoad();
							BootLogLine("donor pipeline: map '%s' injected bipeds %ld, weapons %ld",
								donor_map, Donor::InjectedBipedCount(), Donor::InjectedWeaponCount());
							if(HuntWindow()) HuntLog("[HUNT] t=+%ld C3: donor done", HuntOffset());
							if(HuntWindow()) TraceObjectOneProbe("after C3 (donor)");
						}
					}
				}

				/* the hotkey is read before MayAct(): it is the way the bots
				   are turned on, and MayAct() needs the count to be above
				   zero, which is exactly what the hotkey sets */
				if(HuntWindow()) TraceObjectOneProbe("D0a before hotkey");
				ProcessHotkey();
				if(HuntWindow()) TraceObjectOneProbe("D0b after hotkey");

				/* the F8 menu draws and reads its keys even when no bot acts */
				Menu::Tick();
				if(HuntWindow()) TraceObjectOneProbe("D0c after Menu::Tick");
				/* §144: Forge freeze of native actors + forged enemy combat */
				MenuHost::ForgeTickWorld();
				if(HuntWindow()) TraceObjectOneProbe("D0d after ForgeTickWorld");
				if(HuntWindow())
					HuntLog("[HUNT] t=+%ld D: menu/forge done (mayact=%d campaign=%d)",
						HuntOffset(), MayAct() ? 1 : 0, IsCampaignMap() ? 1 : 0);
				if(HuntWindow()) TraceObjectOneProbe("after D (menu/forge)");

				/* campaign: singleplayer is often neither GameState::IsLocal()
				   nor IsServer(), so MayAct() is false there; the bots' own
				   pipeline (EnsureCampaignBots + bots.c) must still run */
				if(!MayAct() && !IsCampaignMap())
				{
					if(HuntWindow()) HuntLog("[HUNT] t=+%ld D1: early return branch (mayact=0, campaign=0): TraceStatus", HuntOffset());
					TraceStatus();
					if(HuntWindow()) HuntLog("[HUNT] t=+%ld D2: TraceStatus done, returning to the engine's object loop", HuntOffset());
					return;
				}
				if(HuntWindow()) HuntLog("[HUNT] t=+%ld D3: mayact/campaign passed", HuntOffset());

				if(IsCampaignMap())
				{
					static DWORD last_campaign_update = 0;
					const DWORD wall = GetTickCount();
					if(last_campaign_update == 0 || wall - last_campaign_update >= 1000)
					{
						last_campaign_update = wall;
						CampaignLog("[CAMPAIGN] Update pipeline: wanted %d bots %d max_datum %d in_progress %d MayAct %d (%s)",
							WantedBotCount(), BotCount(),
							static_cast<int>(Yelo::Players::Players().Header.max_datum),
							Yelo::blam::game_in_progress() ? 1 : 0,
							MayAct() ? 1 : 0, MayActReason() ? MayActReason() : "yes");
					}
				}

				EnsureBotsInitialized();
				EnsureBotPlayers();
				if(HuntWindow())
					HuntLog("[HUNT] t=+%ld E: bots ensured (wanted=%d count=%d players=%d)",
						HuntOffset(), WantedBotCount(), BotCount(),
						static_cast<int32>(Yelo::Players::Players().Header.max_datum));

				/* the fallback: when the engine's server hook does not run
				   (a game mode that does not call it), the bots still act,
				   from the game's own update */
				ComputeActionsOncePerTick();
				if(HuntWindow()) HuntLog("[HUNT] t=+%ld F: brain done", HuntOffset());
				InjectActions();
				if(HuntWindow()) HuntLog("[HUNT] t=+%ld G: inject done", HuntOffset());
				TraceStatus();
				TraceBot();
				TraceUnits();
				if(HuntWindow()) HuntLog("[HUNT] t=+%ld H: traces done", HuntOffset());
			}

			bool GetPlayerAction(const datum_index& player_index, struct opence_player_action& out_action)
			{
				if(player_index.IsNull())
					return false;

				const int32 index = player_index.index;
				if(index < 0 || index >= static_cast<int32>(g_actions.size()))
					return false;

				const struct opence_player_action& action = g_actions[index];
				if(action.control_flags == k_poison_control_flags)
					return false;

				out_action = action;
				return true;
			}
		};
	};
};




