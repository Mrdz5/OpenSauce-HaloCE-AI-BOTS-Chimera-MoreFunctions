#include "script.h"
#include "campaign.h"
#include "log.h"

#include <windows.h>

extern "C" {
#include "../../third_party/lua54/lua.h"
#include "../../third_party/lua54/lauxlib.h"
#include "../../third_party/lua54/lualib.h"
}

#include <string.h>

static const int k_maximum_scripts = 64;
static char g_scripts_dir[MAX_PATH] = {0};

struct s_script
{
	char name[64];
	char path[MAX_PATH];
	bool enabled;
};

static s_script g_scripts[k_maximum_scripts];
static int g_script_count = 0;
static lua_State* g_state = nullptr;

static int LuaBotCount(lua_State* state)
{
	lua_pushinteger(state, CampaignGetCount());
	return 1;
}

static int LuaBotSetCount(lua_State* state)
{
	CampaignSetCount(static_cast<int>(luaL_checkinteger(state, 1)));
	return 0;
}

static int LuaBotSay(lua_State* state)
{
	const char* message = luaL_checkstring(state, 1);
	ObLog("[lua] %s", message ? message : "");
	return 0;
}

static int LuaBotLog(lua_State* state)
{
	return LuaBotSay(state);
}

static int LuaBotGetPlayers(lua_State* state)
{
	lua_newtable(state);
	lua_pushinteger(state, 1);
	lua_rawseti(state, -2, 1);
	lua_pushinteger(state, CampaignGetCount());
	lua_rawseti(state, -2, 2);
	return 1;
}

static int LuaBotSpawn(lua_State* state)
{
	/* spawn requests go through the campaign count today (F3 spawn path) */
	CampaignSetCount(CampaignGetCount() + 1);
	lua_pushboolean(state, 1);
	return 1;
}

static void Register(lua_State* state)
{
	lua_newtable(state);
	lua_pushcfunction(state, LuaBotCount); lua_setfield(state, -2, "count");
	lua_pushcfunction(state, LuaBotSetCount); lua_setfield(state, -2, "set_count");
	lua_pushcfunction(state, LuaBotSay); lua_setfield(state, -2, "say");
	lua_pushcfunction(state, LuaBotLog); lua_setfield(state, -2, "log");
	lua_pushcfunction(state, LuaBotGetPlayers); lua_setfield(state, -2, "get_players");
	lua_pushcfunction(state, LuaBotSpawn); lua_setfield(state, -2, "spawn");
	lua_setglobal(state, "bots");
}

static void ResolveScriptsDir()
{
	if(g_scripts_dir[0])
		return;

	char exe[MAX_PATH] = {0};
	GetModuleFileNameA(nullptr, exe, MAX_PATH);
	char* slash = strrchr(exe, '\\');
	if(slash)
		slash[1] = 0;
	else
		exe[0] = 0;

	_snprintf_s(g_scripts_dir, sizeof(g_scripts_dir), _TRUNCATE, "%sbots\\scripts", exe);
}

static void Discover()
{
	g_script_count = 0;
	ResolveScriptsDir();

	char pattern[MAX_PATH];
	_snprintf_s(pattern, sizeof(pattern), _TRUNCATE, "%s\\*.lua", g_scripts_dir);

	WIN32_FIND_DATAA data;
	HANDLE find = FindFirstFileA(pattern, &data);
	if(find == INVALID_HANDLE_VALUE)
		return;

	do
	{
		if(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
			continue;
		if(g_script_count >= k_maximum_scripts)
			break;

		s_script& script = g_scripts[g_script_count];
		memset(&script, 0, sizeof(script));
		strncpy_s(script.name, data.cFileName, _TRUNCATE);
		_snprintf_s(script.path, sizeof(script.path), _TRUNCATE, "%s\\%s", g_scripts_dir, data.cFileName);
		script.enabled = false;		/* scripts start OFF, like the OpenSauce build */
		g_script_count++;
	} while(FindNextFileA(find, &data));

	FindClose(find);
	ObLog("lua: %d script(s) in %s", g_script_count, g_scripts_dir);
}

static bool RunFile(const char* path)
{
	if(!g_state || !path)
		return false;

	if(luaL_loadfile(g_state, path) != LUA_OK)
	{
		ObLog("lua: load '%s' failed: %s", path, lua_tostring(g_state, -1));
		lua_pop(g_state, 1);
		return false;
	}

	if(lua_pcall(g_state, 0, 0, 0) != LUA_OK)
	{
		ObLog("lua: run '%s' failed: %s", path, lua_tostring(g_state, -1));
		lua_pop(g_state, 1);
		return false;
	}

	return true;
}

static void LoadEnabled()
{
	for(int index = 0; index < g_script_count; index++)
		if(g_scripts[index].enabled)
			RunFile(g_scripts[index].path);
}

bool ScriptInit()
{
	Discover();

	g_state = luaL_newstate();
	if(!g_state)
		return false;

	luaL_openlibs(g_state);
	Register(g_state);
	LoadEnabled();
	return true;
}

void ScriptShutdown()
{
	if(g_state)
	{
		lua_close(g_state);
		g_state = nullptr;
	}
}

int ScriptReload()
{
	bool states[k_maximum_scripts];
	int count = g_script_count;
	for(int index = 0; index < count && index < k_maximum_scripts; index++)
		states[index] = g_scripts[index].enabled;

	ScriptShutdown();
	ScriptInit();

	for(int index = 0; index < count && index < g_script_count; index++)
		g_scripts[index].enabled = states[index];

	LoadEnabled();
	ObLog("lua: reloaded, %d script(s)", g_script_count);
	return g_script_count;
}

void ScriptOnTick(long tick)
{
	if(!g_state)
		return;

	for(int index = 0; index < g_script_count; index++)
	{
		if(!g_scripts[index].enabled)
			continue;

		lua_getglobal(g_state, "on_tick");
		if(!lua_isfunction(g_state, -1))
		{
			lua_pop(g_state, 1);
			continue;
		}

		lua_pushinteger(g_state, static_cast<lua_Integer>(tick));
		if(lua_pcall(g_state, 1, 0, 0) != LUA_OK)
		{
			ObLog("lua: on_tick '%s': %s", g_scripts[index].name, lua_tostring(g_state, -1));
			lua_pop(g_state, 1);
		}
	}
}

void ScriptOnMapLoad(const char* map)
{
	if(!g_state)
		return;
	lua_getglobal(g_state, "on_map_load");
	if(!lua_isfunction(g_state, -1))
	{
		lua_pop(g_state, 1);
		return;
	}
	lua_pushstring(g_state, map ? map : "");
	if(lua_pcall(g_state, 1, 0, 0) != LUA_OK)
	{
		ObLog("lua: on_map_load: %s", lua_tostring(g_state, -1));
		lua_pop(g_state, 1);
	}
}

int ScriptCount() { return g_script_count; }

const char* ScriptName(int index)
{
	if(index < 0 || index >= g_script_count)
		return "";
	return g_scripts[index].name;
}

bool ScriptEnabled(int index)
{
	if(index < 0 || index >= g_script_count)
		return false;
	return g_scripts[index].enabled;
}

void ScriptSetEnabled(int index, bool enabled)
{
	if(index < 0 || index >= g_script_count)
		return;
	g_scripts[index].enabled = enabled;
	if(enabled && g_state)
		RunFile(g_scripts[index].path);
	ObLog("lua: '%s' -> %s", g_scripts[index].name, enabled ? "ON" : "OFF");
}
