/*
 * OpenCE bots -> OpenSauce: settings.
 */
#include "Common/Precompile.hpp"
#include <string.h>
#include "OpenCE/bots/opence_bots_settings.hpp"

namespace Yelo
{
	namespace OpenCE
	{
		namespace Bots
		{
			/* the limit lives in the header (k_bots_maximum), shared with the
			   module and the hotkey */

			static long g_game_seed = 0;

			c_settings_container::c_settings_container()
				: Configuration::c_configuration_container("OpenCE.Bots")
				, m_count("Count", 0)
				, m_skill("Skill", "normal")
				, m_teams("Teams", "even")
				, m_trace("Trace", false)
			{ }

			const std::vector<Configuration::i_configuration_value* const> c_settings_container::GetMembers()
			{
				return std::vector<Configuration::i_configuration_value* const>
				{
					&m_count,
					&m_skill,
					&m_teams,
					&m_trace
				};
			}

			void c_settings_bots::PostLoad()
			{
				auto& settings = Get();

				if(settings.m_count.GetConst() < 0)
					settings.m_count = 0;
				if(settings.m_count.GetConst() > k_bots_maximum)
					settings.m_count = k_bots_maximum;
			}

			/* the valid difficulties the bots support, mapped to the flat
			   OpenCE names (bots_skills: recruit, easy, normal, heroic, veteran,
			   legendary; the level the bot fights as a player does) */
			static const char* const k_bots_valid_skills[] =
			{
				"easy",
				"normal",
				"heroic",
				"legendary",
			};
			static const int32 k_bots_skill_count = (int32)sizeof(k_bots_valid_skills) / sizeof(k_bots_valid_skills[0]);

			void c_settings_bots::SetSkill(const char* skill)
			{
				auto& settings = Get();

				if(!skill)
				{
					settings.m_skill = "normal";
					return;
				}

				for(int32 x = 0; x < k_bots_skill_count; x++)
				{
					if(_stricmp(skill, k_bots_valid_skills[x]) == 0)
					{
						settings.m_skill = k_bots_valid_skills[x];
						return;
					}
				}

				/* unknown difficulty: fall back to normal */
				settings.m_skill = "normal";
			}

			/*
			 * The team setups the bots support. The flat OpenCE config only
			 * knows two modes (bots.c: bots_teams): "even" - the bots on both
			 * teams, evening them with the players, which is also what a
			 * free-for-all game uses - and "against", every bot on the team
			 * the players are not on (the engine's bots.teams has no fixed
			 * colour). The four names the console's bot_team command accepts
			 * map onto those two: ffa and balance even the teams, red and blue
			 * put every bot against the players' team.
			 */
			static const char* const k_bots_valid_teams[] =
			{
				"even",
				"against",
			};
			static const int32 k_bots_teams_count = (int32)sizeof(k_bots_valid_teams) / sizeof(k_bots_valid_teams[0]);

			void c_settings_bots::SetTeams(const char* teams)
			{
				auto& settings = Get();

				if(!teams || !*teams)
				{
					settings.m_teams = "even";
					return;
				}

				/* the names the console's bot_team command and the XML take */
				if(_stricmp(teams, "ffa") == 0 || _stricmp(teams, "balance") == 0)
				{
					settings.m_teams = "even";
					return;
				}
				if(_stricmp(teams, "red") == 0 || _stricmp(teams, "blue") == 0)
				{
					settings.m_teams = "against";
					return;
				}

				/* the flat OpenCE names themselves (bots.teams) */
				for(int32 x = 0; x < k_bots_teams_count; x++)
				{
					if(_stricmp(teams, k_bots_valid_teams[x]) == 0)
					{
						settings.m_teams = k_bots_valid_teams[x];
						return;
					}
				}

				/* unknown team setup: free for all */
				settings.m_teams = "even";
			}

			long GetConfigInteger(const char* name)
			{
				if(!name)
					return 0;

				const auto& settings = c_settings_bots::Instance().Get();

				if(strcmp(name, "bots.count") == 0)
					return settings.m_count.GetConst();
				if(strcmp(name, "debug.bot_trace") == 0)
					return settings.m_trace.GetConst() ? 1 : 0;

				return 0;
			}

			const char* GetConfigString(const char* name)
			{
				if(!name)
					return "";

				const auto& settings = c_settings_bots::Instance().Get();

				if(strcmp(name, "bots.skill") == 0)
					return settings.m_skill.GetConst().c_str();
				if(strcmp(name, "bots.teams") == 0)
					return settings.m_teams.GetConst().c_str();

				return "";
			}

			void SetGameSeed(const long seed)
			{
				g_game_seed = seed;
			}

			long GetGameSeed()
			{
				return g_game_seed;
			}
		};
	};
};