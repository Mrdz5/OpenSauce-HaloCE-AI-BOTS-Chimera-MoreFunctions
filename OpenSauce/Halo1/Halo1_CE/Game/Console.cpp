/*
 * Yelo: Open Sauce SDK
 * 		Halo 1 (CE) Edition
 *
 * See license\OpenSauce\Halo1_CE for specific license information
 */
#include "Common/Precompile.hpp"
#include "Game/Console.hpp"
#include "OpenCE/bots/opence_bots_settings.hpp"
#include "OpenCE/bots/opence_bots_lua.hpp"
#include "OpenCE/bots/opence_bots_menu.hpp"
#include "OpenCE/bots/opence_bots_module.hpp"

#include "Memory/MemoryInterface.hpp"

#include <stdlib.h>
#include <string.h>

namespace Yelo
{
	namespace Console
	{
#define __EL_INCLUDE_ID			__EL_INCLUDE_GAME
#define __EL_INCLUDE_FILE_ID	__EL_GAME_CONSOLE
#include "Memory/_EngineLayout.inl"

		s_terminal_globals* TerminalGlobals()				DPTR_IMP_GET(terminal_globals);
		s_console_globals* Globals()						PTR_IMP_GET2(console_globals);

		void Initialize()
		{
			/*
			 * The hook is the engine's own call to console_process_command
			 * (0x4C9A63): the command is in edi and the access flags are
			 * the stack argument. The bots' commands are not script
			 * functions, so the engine would reject them ("Requested
			 * function ... cannot be executed now"); they are handled here,
			 * before the engine ever sees them.
			 */
			Memory::WriteRelativeCall(&Console::Update, GET_FUNC_VPTR(CONSOLE_UPDATE_HOOK));
		}

		void Dispose()
		{
		}

		////////////////////////////////////////////////////////////////////////////////////////////////////
		/// <summary>	Matches a command's name, and returns its argument. </summary>
		///
		/// <remarks>	The argument is the text after the name, without the
		///				spaces that follow it. It is empty when the command
		///				was typed without one.</remarks>
		static bool MatchCommand(const char* command, const char* name, const char** out_argument)
		{
			const size_t name_length = strlen(name);

			if(_strnicmp(command, name, name_length) != 0)
				return false;

			/* "bot_skills" is not "bot_skill" */
			if(command[name_length] != '\0' && command[name_length] != ' ')
				return false;

			const char* argument = command + name_length;
			while(*argument == ' ')
				argument++;

			*out_argument = argument;
			return true;
		}

		bool PLATFORM_API HandleBotCommand(const char* command)
		{
			if(!command)
				return false;

			const char* argument = nullptr;

			// bot_skill [easy|normal|heroic|legendary]
			if(MatchCommand(command, "bot_skill", &argument))
			{
				if(*argument)
					OpenCE::Bots::c_settings_bots::Instance().SetSkill(argument);
				blam::console_response_printf(false,
					"bot_skill is %s (easy, normal, heroic or legendary)",
					OpenCE::Bots::c_settings_bots::Instance().Get().m_skill.GetConst().c_str());
				return true;
			}

			// bot_team [ffa|red|blue|balance]
			if(MatchCommand(command, "bot_team", &argument))
			{
				if(*argument)
					OpenCE::Bots::c_settings_bots::Instance().SetTeams(argument);
				blam::console_response_printf(false,
					"bot_team is %s (ffa, red, blue or balance)",
					OpenCE::Bots::c_settings_bots::Instance().Get().m_teams.GetConst().c_str());
				return true;
			}

			// bot_count [n]
			if(MatchCommand(command, "bot_count", &argument))
			{
				if(*argument)
				{
					int32 count = atoi(argument);
					if(count < 0)
						count = 0;
					if(count > OpenCE::Bots::k_bots_maximum)
						count = OpenCE::Bots::k_bots_maximum;
					OpenCE::Bots::c_settings_bots::Instance().Get().m_count = count;
				}
				blam::console_response_printf(false,
					"bot_count is %d (0-%d)",
					OpenCE::Bots::c_settings_bots::Instance().Get().m_count.GetConst(),
					OpenCE::Bots::k_bots_maximum);
				return true;
			}

			// bot_trace [on|off]
			if(MatchCommand(command, "bot_trace", &argument))
			{
				if(*argument)
				{
					OpenCE::Bots::c_settings_bots::Instance().Get().m_trace =
						(_stricmp(argument, "on") == 0 || _stricmp(argument, "true") == 0 ||
						 atoi(argument) != 0);
				}
				blam::console_response_printf(false,
					"bot_trace is %s",
					OpenCE::Bots::c_settings_bots::Instance().Get().m_trace.GetConst() ? "on" : "off");
				return true;
			}

			// bot_aimbot [0|1] / bot_lead [0|1]
			if(MatchCommand(command, "bot_aimbot", &argument))
			{
				if(*argument)
					OpenCE::Bots::Menu::SetAimbot(atoi(argument) != 0 || _stricmp(argument, "on") == 0);
				blam::console_response_printf(false,
					"bot_aimbot is %s", OpenCE::Bots::Menu::Aimbot() ? "on" : "off");
				return true;
			}
			if(MatchCommand(command, "bot_lead", &argument))
			{
				if(*argument)
					OpenCE::Bots::Menu::SetLead(atoi(argument) != 0 || _stricmp(argument, "on") == 0);
				blam::console_response_printf(false,
					"bot_lead is %s", OpenCE::Bots::Menu::Lead() ? "on" : "off");
				return true;
			}

			// bot_aimprobe [0|1]: read-only probe of the local aim (aimbot work)
			if(MatchCommand(command, "bot_aimprobe", &argument))
			{
				if(*argument)
					OpenCE::Bots::Menu::SetAimProbe(atoi(argument) != 0 || _stricmp(argument, "on") == 0);
				blam::console_response_printf(false,
					"bot_aimprobe is %s", OpenCE::Bots::Menu::AimProbe() ? "on" : "off");
				return true;
			}

			// bot_esp [0|1]: the ESP boxes and the distance over the bots
			if(MatchCommand(command, "bot_esp", &argument))
			{
				if(*argument)
					OpenCE::Bots::Menu::SetEsp(atoi(argument) != 0 || _stricmp(argument, "on") == 0);
				blam::console_response_printf(false,
					"bot_esp is %s", OpenCE::Bots::Menu::Esp() ? "on" : "off");
				return true;
			}

			// bot_nametags [0|1]: the bots' names over their heads
			if(MatchCommand(command, "bot_nametags", &argument))
			{
				if(*argument)
					OpenCE::Bots::Menu::SetNametags(atoi(argument) != 0 || _stricmp(argument, "on") == 0);
				blam::console_response_printf(false,
					"bot_nametags is %s", OpenCE::Bots::Menu::Nametags() ? "on" : "off");
				return true;
			}

			// bot_remove [n]: takes n bots away (their unit, datum, roster and machine)
			if(MatchCommand(command, "bot_remove", &argument))
			{
				int32 count = 1;

				if(*argument)
					count = atoi(argument);
				if(count < 0)
					count = 0;
				if(count > OpenCE::Bots::k_bots_maximum)
					count = OpenCE::Bots::k_bots_maximum;

				OpenCE::Bots::RemoveBots(count);
				blam::console_response_printf(false,
					"bot_remove: %d bots left", OpenCE::Bots::BotCount());
				return true;
			}

			// bot_lua_reload: reloads every .lua script (hito 4E)
			if(MatchCommand(command, "bot_lua_reload", &argument))
			{
				const int32 loaded = OpenCE::Bots::Lua::Reload();
				blam::console_response_printf(false,
					"bot_lua_reload: %d script(s) loaded from C:\\HALOCE\\bots\\scripts", loaded);
				return true;
			}

			// 159J (Via B / Chimera Bloque 1): camera FOV override, no hook
			if(MatchCommand(command, "fov", &argument))
			{
				if(*argument)
				{
					const float value = static_cast<float>(atof(argument));
					OpenCE::Bots::SetCameraFovOverrideDegrees(value);
					OpenCE::Bots::PrefsSave();
				}
				const float current = OpenCE::Bots::CameraFovOverrideDegrees();
				if(current > 5.0f)
					blam::console_response_printf(false, "fov is %.1f (engine FOV restored with fov 0)", current);
				else
					blam::console_response_printf(false, "fov is the engine default (use fov <degrees>, 0 restores it)");
				return true;
			}

			// fps_cap [n] / chimera_throttle [n] / throttle [n]: frame limiter
			if(MatchCommand(command, "fps_cap", &argument) ||
			   MatchCommand(command, "chimera_throttle", &argument) ||
			   MatchCommand(command, "throttle", &argument))
			{
				if(*argument)
					OpenCE::Bots::SetFpsCap(atoi(argument));
					OpenCE::Bots::PrefsSave();
				const int32 cap = OpenCE::Bots::FpsCap();
				if(cap > 0)
					blam::console_response_printf(false, "fps_cap is %d (0 = uncapped)", cap);
				else
					blam::console_response_printf(false, "fps_cap is off (use fps_cap <fps>, 0 disables it)");
				return true;
			}

			// 159K (Via B / Chimera Bloque 2): render camera interpolation
			if(MatchCommand(command, "interpolate", &argument) ||
			   MatchCommand(command, "chimera_interpolate", &argument))
			{
				if(*argument)
				{
					const int32 value = atoi(argument);
					OpenCE::Bots::SetInterpolationEnabled(value != 0);
					OpenCE::Bots::PrefsSave();
				}
				blam::console_response_printf(false,
					"interpolate is %s (use interpolate 0|1)",
					OpenCE::Bots::InterpolationEnabled() ? "on" : "off");
				return true;
			}

			// 159L / 159R (Via B): render fixes as a bitmask
			if(MatchCommand(command, "chimera_render_fixes", &argument) ||
			   MatchCommand(command, "render_fixes", &argument))
			{
				if(*argument)
				{
					/* 159U: 1 = every safe fix available for THIS map */
					const int32 requested = atoi(argument);
					OpenCE::Bots::SetRenderFixesMask(
						requested == 1 && !OpenCE::Bots::IsYeloOrShaderExtActive() ? 1 : requested);
					OpenCE::Bots::PrefsSave();
				}
				blam::console_response_printf(false,
					"chimera_render_fixes is 0x%X on %s (1 = z_near[+map fixes], 2 = motion sensor, 4 = hud scale)",
					OpenCE::Bots::RenderFixesMask(),
					OpenCE::Bots::IsYeloOrShaderExtActive() ? "YELO/OS" : "RETAIL-MAP");
				return true;
			}

			// 159M (Via B / Chimera Bloques 4-5): forced maximum model LOD
			if(MatchCommand(command, "chimera_lod", &argument) ||
			   MatchCommand(command, "lod", &argument))
			{
				if(*argument)
					OpenCE::Bots::SetModelLodForced(atoi(argument) != 0);
					OpenCE::Bots::PrefsSave();
				blam::console_response_printf(false,
					"chimera_lod is %s (use chimera_lod 0|1)",
					OpenCE::Bots::ModelLodForced() ? "on" : "off");
				return true;
			}

			// chimera_status: every Via B toggle in one line
			if(MatchCommand(command, "chimera_status", &argument))
			{
				const float fov = OpenCE::Bots::CameraFovOverrideDegrees();
				if(fov > 5.0f)
					blam::console_response_printf(false, "chimera_status: fov %.1f | fps_cap %d | interpolate %s | render_fixes 0x%X %s | lod %s",
						fov, OpenCE::Bots::FpsCap(),
						OpenCE::Bots::InterpolationEnabled() ? "on" : "off",
						OpenCE::Bots::RenderFixesMask(),
						OpenCE::Bots::IsYeloOrShaderExtActive() ? "YELO/OS" : "RETAIL-MAP",
						OpenCE::Bots::ModelLodForced() ? "on" : "off");
				else
					blam::console_response_printf(false, "chimera_status: fov engine | fps_cap %d | interpolate %s | render_fixes 0x%X %s | lod %s",
						OpenCE::Bots::FpsCap(),
						OpenCE::Bots::InterpolationEnabled() ? "on" : "off",
						OpenCE::Bots::RenderFixesMask(),
						OpenCE::Bots::IsYeloOrShaderExtActive() ? "YELO/OS" : "RETAIL-MAP",
						OpenCE::Bots::ModelLodForced() ? "on" : "off");
				return true;
			}

			// 159N (Via B / Chimera Bloque 6): local player inspection
			if(MatchCommand(command, "player_info", &argument) ||
			   MatchCommand(command, "chimera_player_info", &argument))
			{
				OpenCE::Bots::PrintPlayerInfo();
				return true;
			}

			// 159N: teleport the local player for navmesh/BSP tests
			if(MatchCommand(command, "tp", &argument) ||
			   MatchCommand(command, "chimera_tp", &argument))
			{
				float x = 0.0f, y = 0.0f, z = 0.0f;
				if(sscanf_s(argument, "%f %f %f", &x, &y, &z) == 3)
				{
					if(OpenCE::Bots::TeleportLocalPlayer(x, y, z))
						blam::console_response_printf(false, "tp: local player -> (%.2f %.2f %.2f)", x, y, z);
					else
						blam::console_response_printf(false, "tp: no live local player");
				}
				else
					blam::console_response_printf(false, "tp needs three coordinates: tp x y z");
				return true;
			}

			return false;
		}

		API_FUNC_NAKED void PLATFORM_API Update(long_flags access_flags)
		{
			// our hook is placed where the update function calls console_process_command, so we have to call it
			API_FUNC_NAKED_START()
				push	edi // the command string buffer is given to us in edi
				call	HandleBotCommand
				add		esp, 4 * 1
				test	eax, eax
				jne		skip_original
				// fall through: pass to original game console processor
				push	edi
				push	access_flags
				call	blam::console_process_command
				add		esp, 4 * 2
			skip_original:
				// do any custom stuff after here
			API_FUNC_NAKED_END(0)
		}
	};
}
