/*
	Yelo: Open Sauce SDK
		Halo 1 (CE) Edition

	See license\OpenSauce\Halo1_CE for specific license information
*/
#pragma once

#include <blamlib/Halo1/interface/terminal.hpp>
#include <blamlib/Halo1/main/console.hpp>
#include <blamlib/Halo1/memory/data.hpp>

namespace Yelo
{
	namespace Console
	{
		s_terminal_globals* TerminalGlobals();
		s_console_globals* Globals();


		void Initialize();
		void Dispose();
		void PLATFORM_API Update(long_flags access_flags);

		////////////////////////////////////////////////////////////////////////////////////////////////////
		/// <summary>	Handle bot skill/team console commands before the game processes them as scripts. </summary>
		///
		/// <param name="command">	The full command string typed in the console. </param>
		/// <returns>	true if the command was handled (should not be passed to the game's script processor). </returns>
		bool PLATFORM_API HandleBotCommand(const char* command);
	};
};
