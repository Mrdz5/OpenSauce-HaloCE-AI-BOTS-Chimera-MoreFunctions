/*
 * OpenCE bots -> OpenSauce: module.
 *
 * The module's entry points: the settings are registered on startup, the
 * bots' map lifecycle is driven with the engine's, and the bots' actions
 * are computed once a tick.
 *
 * The actions are not handed to the game here: a bot is a network player,
 * and its action belongs to the network code's input path, which is
 * deliberately not part of this change.
 *
 * It is registered through OpenSauce's project component mechanism (see
 * Common/GameSystemComponents.OpenCEBots.inl), so no engine logic is
 * touched: removing that one include from
 * Common/GameSystemComponent.Definitions.inl (and the props import) takes
 * the whole feature out again.
 */
#pragma once

/* the boundary type, defined in OpenCE/bots/opence_bots_types.h */
struct opence_player_action;

namespace Yelo
{
	namespace OpenCE
	{
		namespace Bots
		{
			void API_FUNC Initialize();
			void API_FUNC Dispose();
			/* 160a Paso 1: strict registry check for our bots (MP + campaign) */
			bool IsOurBotUnit(uint32 handle);
			/* 160a Paso 1: HSC queue (Lua enqueues, UpdateForServer drains 1/tick) */
			bool HscExecuteEnqueue(const char* expression);
			/* 160b: external .hsc threads (text or file) with sleep/sleep_until */
			bool HscThreadStartText(const char* text, const char* target, const char* label);
			bool HscThreadStartFile(const char* path, const char* target);
			void HscThreadTickAll();
			void HscThreadStopAll();
			void HscThreadPauseToggle();
			int  HscThreadActiveCount();
			/* requests a battlefield cleanup; processed on the next logic tick */
			void CleanBattlefieldDebris();
			/* 160a Paso 1: assign a weapon by tag path to one of our bots */
			bool AssignWeaponToUnitByPath(uint32 unit_handle, const char* tag_path);

			void API_FUNC InitializeForNewMap();
			void API_FUNC DisposeFromOldMap();

			/* §158F: black-box trace. Opens <exe>\opence_crash_hunt.log on the
			   first call and fflushes every line, so the last line before an
			   exception is never lost. Only used around the mod's startup and
			   first in-game ticks. */
			void HuntLog(const char* format, ...);

			/* §159G: false while the engine is still restoring the savegame's
			   objects (45 ticks after in_progress 0 -> 1). Raycasts, entity
			   reads and sweeps must wait: the child lists are half built and
			   walking them faulted at 0x4F9F7A (movsx ecx,[eax+1F2h]). */
			bool WorldReady();
			void BeginWorldWarmup(long ticks);

			/* 159J (Via B / Chimera Bloque 1): camera FOV + frame throttle */
			float CameraFovOverrideDegrees();
			void SetCameraFovOverrideDegrees(float degrees);
			int32 FpsCap();
			void SetFpsCap(int32 fps);

			/* 159K (Via B / Chimera Bloque 2): render camera interpolation */
			bool InterpolationEnabled();
			void SetInterpolationEnabled(bool enabled);

			/* 159L (Via B / Chimera Bloque 3): safe render fixes (z_near) */
			bool RenderFixesEnabled();
			void SetRenderFixesEnabled(bool enabled);
			int32 RenderFixesMask();
			void SetRenderFixesMask(int32 mask);

			/* 159U (Via B): true on .yelo / ShaderExtension / GBuffer maps */
			bool IsYeloOrShaderExtActive();

			/* 159M (Via B / Chimera Bloques 4-5): forced max model LOD */
			bool ModelLodForced();
			void SetModelLodForced(bool forced);

			/* 159N (Via B / Chimera Bloque 6): console utilities + prefs */
			void PrefsSave();
			void PrefsLoad();
			void PrintPlayerInfo();
			bool TeleportLocalPlayer(float x, float y, float z);

			/* the bots' controls for this tick */
			void API_FUNC Update(real delta_time);

			////////////////////////////////////////////////////////////////////////////////////////////////////
			/// <summary>	The action the bots computed for a player, if they control it. </summary>
			///
			/// <remarks>
			///	A bot is a network player: its action has to be injected in the input path of
			///	the game, which is the network code's business. That is deliberately not part
			///	of this change, so the actions are only made available here.
			/// </remarks>
			///
			/// <param name="player_index">		The player to get the action of. </param>
			/// <param name="out_action">			[out] The action of that player. </param>
			///
			/// <returns>	<c>true</c> if the bots control that player. </returns>
			bool GetPlayerAction(const datum_index& player_index, struct opence_player_action& out_action);

			/* the live bot management (console: bot_remove / bot_count; the
			   F8 menu). SetBotCount grows or shrinks the bots at once. */
			int32 BotCount();
			void API_FUNC SetBotCount(int32 count);
			void API_FUNC RemoveBots(int32 count);
		};
	};
};
