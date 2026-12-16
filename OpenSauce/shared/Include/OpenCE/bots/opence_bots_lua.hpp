/*
 * OpenCE bots -> OpenSauce: the Lua layer (Fase 4, hito 4E).
 *
 * A stock Lua 5.4 interpreter (lua/*.c, compiled straight into the module)
 * loads every script of C:\HALOCE\bots\scripts once per map, and reloads
 * them with the bot_lua_reload console command or F7. Scripts get the
 * global table `bots` and three callbacks:
 *
 *   on_map_load(map_name)
 *   on_tick(tick)
 *   on_bot_think(bot_index, player_slot, unit_handle)
 *       may return { move_x, move_y, yaw, pitch, fire, jump, action }
 *       to steer that bot (an action is the control's bit index 6).
 *
 * The table's functions: bots.count(), bots.get_pos(unit_handle),
 * bots.set_goal(bot_index, x, y, z), bots.get_players(),
 * bots.spawn_object(tag_type, tag_name, x, y, z), bots.say(msg),
 * bots.log(msg).
 *
 * The header is neutral (no lua_State crosses it): the module only sees the
 * think override and the goals the scripts set.
 */
#ifndef OPENCE_BOTS_LUA_HPP
#define OPENCE_BOTS_LUA_HPP

namespace Yelo
{
	namespace OpenCE
	{
		namespace Bots
		{
			namespace Lua
			{
				/* what a script asked a bot to do this tick */
				struct s_think_override
				{
					int has;					/* any field of the table was read */
					float move_x, move_y;		/* throttle i and j */
					float yaw, pitch;
					int fire;
					int jump;
					int action;					/* the control's action bit */
				};

				/* the interpreter is created; the scripts are loaded */
				void Initialize();
				void Dispose();

				/* a new map: the callbacks' state starts over and the scripts
				   are run again (their on_map_load is called) */
				void OnMapLoad(const char* map_name);

				/* one game tick: on_tick is called */
				void OnTick(long tick);

				/* universal navigation engine: runs `opence_nav_engine_tick`
				   once per game tick even when no user script is enabled,
				   from the server/client pre-game hooks (map fully loaded) */
				void NavEngineTick(long tick);

				/* one bot: on_bot_think is called. Returns true when the script
				   returned a table (the module applies the override) */
				bool OnBotThink(int bot_index, int player_slot, unsigned long unit_handle,
					s_think_override* out);

				/* the goal a script set for a bot (hito 4E: bots.set_goal); the
				   fifth Lua argument, override_combat, says the goal is walked
				   to even in a fight */
				bool GetBotGoal(int bot_index, float* x, float* y, float* z,
					bool* out_override_combat = nullptr);

				/* the scripts found on disk, and their on/off switch (F8
				   menu). An entry is a file name: setting it reloads. */
				int ScriptCount();
				bool GetScriptEntry(int index, char* name, int name_size, bool* enabled);
				bool SetScriptEnabled(const char* name, bool enabled);

				/* whether any script is switched on (when none is, the module
				   never calls into the interpreter) */
				bool AnyScriptEnabled();

				/* whether any script has a goal in force (bots.set_goal) */
				bool HasAnyGoal();

				/* closes and recreates the interpreter, loading the folder
				   again; returns the scripts loaded (or -1: no interpreter) */
				/* discovers (if needed) and switches a script ON without
				   reloading; the caller then reloads once to run its chunk */
				bool EnsureScriptEnabledForReload(const char* name);
				/* force bypasses the one-reload-per-tick guard */
				int Reload(bool force = false);

				/* §158D: `forge_core.lua` is NOT loaded at startup or at map
				   load any more: it is created on demand (first F6 open, or
				   once the map has been playable for 30 ticks). */
				void EnsureForgeCoreLoaded();

				/* §158D: work queued by OnMapLoad (LuaBridge reset, the Forge
				   core and the scripts' on_map_load) runs here, in a real game
				   tick of the loaded map, never inside InitializeForNewMap */
				void ProcessPendingMapLoad();

				/* §158: neutral call into the Forge store loaded from
				   bots\forge_scripts\forge_core.lua. The menu passes an action
				   name, an optional string (tag path / preset name) and one
				   integer (handle, index or value). No lua_State crosses. */
				int ForgeStoreCall(const char* function, const char* string_arg,
				                   int int_arg);
			};
		};
	};
};

#endif /* OPENCE_BOTS_LUA_HPP */
