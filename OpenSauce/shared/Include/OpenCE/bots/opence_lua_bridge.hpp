/*
 * OpenCE bots -> OpenSauce: C++ <-> Lua 5.4.6 bridge (§156).
 *
 * The VM (opence_bots_lua.cpp) owns lua_State; this file only exposes a
 * neutral C++ surface so no Lua type crosses into the module. The global
 * table registered in the VM is `opence` (the older `bots` table is intact).
 *
 * Nothing here touches opence_bots_donor.cpp, opence_bots_net.cpp or
 * opence_bots_ballistics.hpp; the campaign/combat logic of §149-§155 is only
 * *called*, never changed. The sensor and the nav goal are no-ops when there
 * is a visible enemy (best_distance < 25 u) or Forge Mode is active.
 */
#ifndef OPENCE_LUA_BRIDGE_HPP
#define OPENCE_LUA_BRIDGE_HPP

namespace Yelo
{
	namespace OpenCE
	{
		namespace Bots
		{
			namespace LuaBridge
			{
				/* registers the `opence` table in the VM (state is a lua_State*) */
				void RegisterApi(void* state);

				/* map change: drops goals, collision events and Forge tracking */
				void OnMapLoad();
				void Dispose();

				/* ---- nav goals delivered by auto_nav_forge.lua ---- */
				void SetBotNavGoal(int slot, float x, float y, float z, int mode);
				void ClearBotNavGoal(int slot);
				bool GetBotNavGoal(int slot, float* x, float* y, float* z, int* mode);
				/* called from CampaignControlTick: steers only with no enemy in LOS */
				void ApplyNavGoal(int slot, void* unit_datum, float best_distance, void* control);

				/* ---- volumetric sensor (every 3 ticks per bot, in C++) ---- */
				void SensorTick(int slot, unsigned long unit_handle, void* unit_datum,
				                float best_distance, void* control);

				/* collision events drained by Lua to invalidate BSP graph edges */
				int  CollisionCount();
				bool GetCollision(int index, float* x, float* y, float* z, int* slot);

				/* ---- Forge objects placed from Lua ---- */
				int  ForgeCount();
				bool ForgeEntry(int index, char* path, int path_size,
				                float* x, float* y, float* z);
				bool ForgeEntryTransform(int index, char* path, int path_size,
				                         float* x, float* y, float* z,
				                         float* yaw, float* pitch, float* roll);
				bool ForgeSpawnAt(const char* path, float x, float y, float z,
				                  float yaw, float pitch, float roll);
				/* §158A: an object spawned by the C++ F6 palette joins the same
				   registry the Lua store and forge_list() see */
				bool ForgeRegister(unsigned long handle, const char* path,
				                   float x, float y, float z,
				                   float yaw, float pitch, float roll);
				bool ForgeMoveHandle(unsigned long handle, float x, float y, float z);
				bool ForgeDeleteHandle(unsigned long handle);
				/* §158A: dynamic palette straight from the loaded map's tags */
				/* §158P (F1.1): handle -> campaign slot (0..15) for units without
				   a player datum. Called by CampaignControlTick every tick. */
				void SetBotSlotForUnit(unsigned long unit_handle, int slot);

				int  ForgeTagCount(const char* group);				bool ForgeTagPath(const char* group, int index, char* path, int path_size);
				int  ForgeClearAll();
				/* bumped on every Forge spawn/move/delete/clear */
				int  NavVersion();
				void TouchForge();
				/* <exe>\bots\forge_scripts\forge_core.lua, auto-created */
				const char* ForgeCorePath();
				const char* ForgeMapsPath();
				const char* ForgePresetsPath();

				/* 160b: passive tag advisor. Handles are tag datums (bipd/weap). */
				bool CanBipedUseWeaponDefinitions(unsigned long biped_definition,
				                                  unsigned long weapon_definition);
				/* 160b: trigger volume names from the loaded scenario */
				int  TriggerVolumeCount();
				bool TriggerVolumeName(int index, char* name, int name_size);
				/* 160b: forced camo state for squads (camo_power/regrowth each tick) */
				void ForceCamoRegister(const char* encounter, const char* squad);
				void ForceCamoClear();
				void ForceCamoTick();
				/* 160b: true if the local player or any allied bot is inside
				   the named trigger volume */
				bool TestVolumeAnyFriendly(const char* name);

				/* requested F8 actions, consumed by Lua::OnTick */
				void RequestAction(int action);   /* 1 save nav, 2 export fmap, 3 import fmap */
				int  ConsumeAction();

				/* current map name from CacheFileGlobals (e.g. levels\c20\c20) */
				const char* CurrentMapName();

				/* 160a Paso 2: scenario catalog read from the loaded scenario
				   (MapReady guarded); consumed by the external master window. */
				int ScenarioCatalogEncounterCount();
				bool ScenarioCatalogEncounter(int index, char* name, int name_size,
				                              int* squad_count);
				bool ScenarioCatalogSquad(int encounter_index, int squad_index,
				                          char* name, int name_size);
				int ScenarioCatalogObjectNameCount();
				bool ScenarioCatalogObjectName(int index, char* name, int name_size,
				                               int* object_type, const char** kind);
				/* 160a fix: compiled scenario scripts (scenario->scripts) */
				int ScenarioCatalogScriptCount();
				bool ScenarioCatalogScriptName(int index, char* name, int name_size);
				/* live native-AI read helpers: no tag_block resize, no invented surfaces */
				unsigned long ScenarioCatalogEncounterFlags(int index);
				bool ScenarioCatalogEncounter3D(int index);
				int ScenarioCatalogFiringPositionCount(int encounter_index);
				bool ScenarioCatalogFiringPosition(int encounter_index, int firing_index,
				                                   float* x, float* y, float* z,
				                                   int* group_index, int* cluster_index,
				                                   int* surface_index);
				unsigned long ScenarioCatalogSquadFlags(int encounter_index, int squad_index);
				int ScenarioCatalogSquadGroupCount(int encounter_index, int squad_index);
				unsigned long ScenarioCatalogSquadFiringGroup(int encounter_index,
				                                             int squad_index, int group_index);
				int ScenarioCatalogCommandListCount();
				bool ScenarioCatalogCommandListName(int index, char* name, int name_size);
				bool ScenarioCatalogCommandListInfo(int index, int* flags,
				                                    int* command_count, int* point_count);
				bool IsVehicleAiFlying(unsigned long unit_handle);
			};
		};
	};
};

#endif /* OPENCE_LUA_BRIDGE_HPP */
