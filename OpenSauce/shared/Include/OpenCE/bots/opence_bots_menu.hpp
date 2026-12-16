/*
 * OpenCE bots -> OpenSauce: the in-game bots menu (F8).
 *
 * A small panel drawn over the game window (GDI: it works in windowed mode
 * and never touches the engine's D3D device, so it cannot crash a game).
 * F8 opens and closes it; the arrows move and change values and Enter runs
 * the action:
 *
 *   Bots active   0..15          the live bot count (adds/removes them)
 *   Skill         easy..legendary
 *   Team mode     balanced / team 0 / team 1 / ffa
 *   Reload *.lua  the Lua reload
 *   every .lua    [ON] / [OFF]   its own switch (toggling reloads)
 *
 * The module owns the settings and the bots; the menu only asks it through
 * MenuHost, so no engine type crosses this header.
 */
#ifndef OPENCE_BOTS_MENU_HPP
#define OPENCE_BOTS_MENU_HPP

namespace Yelo
{
	namespace OpenCE
	{
		namespace Bots
		{
			/* what the menu asks the module (implemented in
			   opence_bots_module.cpp) */
			namespace MenuHost
			{
				int BotCount();
				void SetBotCount(int count);
				bool IsCampaign();

				int SkillIndex();				/* 0..3 */
				void SetSkillIndex(int index);
				const char* SkillName();

				int TeamsIndex();				/* 0..3 */
				void SetTeamsIndex(int index);
				const char* TeamsName();

				/* §145 Campaign AI mode comparison (F8) */
				int CampaignAiMode();              /* 0 hybrid, 1 native firepos, 2 mind free */
				void SetCampaignAiMode(int mode);
				const char* CampaignAiModeName();

				/* §157: F8 respawn delay (0 instant, 1 normal, 2 tactical,
				   3 none) and loadout (0 auto, 1 UNSC, 2 heavy, 3 elite,
				   4 heavy grunt) */
				int RespawnTimeIndex();
				void SetRespawnTimeIndex(int index);
				const char* RespawnTimeName();
				int LoadoutIndex();
				void SetLoadoutIndex(int index);
				const char* LoadoutName();
				void ApplyLoadoutNow();

				/* §143 OpenCE Forge & AI Director (F6) */
				bool ForgeActive();
				void SetForgeActive(bool active);
				int ForgeCategoryCount();              /* 0 vehicles, 1 weapons, 2 scenery, 3 equipment */
				int ForgeItemCount(int category);
				const char* ForgeItemName(int category, int index);
				bool ForgeSpawn(int category, int index);
				bool ForgeGrabAimed();
				bool ForgeDeleteAimed();
				bool ForgeDuplicateAI();
				bool ForgeClearAI();
				bool ForgeRestoreAI();
				int ForgeNativeBipedCount();
				const char* ForgeNativeBipedName(int index);
				bool ForgeSpawnBiped(int index, bool ally);
				int ForgeCampaignBots();
				void ForgeSetCampaignBots(int count);
			};

			namespace Menu
			{
				void Initialize();
				void Dispose();

				/* once a frame: reads F8 and the arrows, and draws the panel
				   while it is open */
				void Tick();

				bool IsOpen();

				/* the nametags over the bots (F8 entry, bot_nametags) */
				void SetNametags(bool enabled);
				bool Nametags();

				/* the ESP boxes and distance (F8 entry, bot_esp) */
				void SetEsp(bool enabled);
				bool Esp();

				/* the read-only probe of the local aim (bot_aimprobe) */
				void SetAimProbe(bool enabled);
				bool AimProbe();

				/* the aimbot and its lead (bot_aimbot / bot_lead) */
				void SetAimbot(bool enabled);
				bool Aimbot();
				void SetLead(bool enabled);
				bool Lead();
			};
		};
	};
};

#endif /* OPENCE_BOTS_MENU_HPP */
