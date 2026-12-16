/*
 * OpenCE bots -> OpenSauce: settings.
 *
 * The vendored OpenCE bot sources read their configuration through the flat
 * port API (config_integer("bots.count"), config_string("bots.skill"), ...).
 * OpenSauce's settings system is hierarchical instead, so the bots' three
 * settings live in a container of their own ("OpenCE.Bots") and the bridge
 * adapts the flat names to it.
 */
#pragma once

#include <YeloLib/configuration/c_configuration_container.hpp>
#include <YeloLib/configuration/c_configuration_value.hpp>
#include <YeloLib/open_sauce/settings/c_settings_singleton.hpp>

namespace Yelo
{
	namespace OpenCE
	{
		namespace Bots
		{
			/* the most bots CE 1.10 can hold: 16 machine slots less the human's
			   own machine. bots.h's BOTS_MAXIMUM is 15 for the same reason, and
			   the Count setting is clamped to it */
			static const int32 k_bots_maximum = 15;

			class c_settings_container
				: public Configuration::c_configuration_container
			{
			public:
				Configuration::c_configuration_value<int32> m_count;			/* bots.count */
				Configuration::c_configuration_value<std::string> m_skill;	/* bots.skill */
				Configuration::c_configuration_value<std::string> m_teams;	/* bots.teams */
				Configuration::c_configuration_value<bool> m_trace;			/* debug.bot_trace */

				c_settings_container();

			protected:
				const std::vector<Configuration::i_configuration_value* const> GetMembers() final override;
			};

			class c_settings_bots
				: public Settings::c_settings_singleton<c_settings_container, c_settings_bots>
			{
			public:
				/// <summary>	Clamps the settings to the values the bots support. </summary>
				void PostLoad() final override;

				/// <summary>	Set the bots' difficulty: easy, normal, heroic or legendary. </summary>
				void SetSkill(const char* skill);

				/// <summary>	Set the bots' team setup: ffa, red, blue or balance. </summary>
				void SetTeams(const char* teams);
			};

			/* the flat, OpenCE style accessors the bridge calls */
			long GetConfigInteger(const char* name);
			const char* GetConfigString(const char* name);

			/* the seed the bots' random numbers run on: fixed for a game */
			void SetGameSeed(long seed);
			long GetGameSeed();
		};
	};
};
