/*
	Yelo: Open Sauce SDK
		Halo 1 (Editing Kit) Edition

	See license\OpenSauce\Halo1_CheApe for specific license information
*/
#pragma once

namespace Yelo
{
	namespace TagGroups
	{
		void ScenarioYeloLoadHookInitialize();
		void ScenarioYeloLoadHookDispose();

		// nav_spheres block (Fase 2B): 0x1C bytes per element
		// real_point3d position; real radius; int16 type; int16 flags; real weight; int32 reserved
		#pragma pack(push, 1)
		struct s_scenario_nav_sphere
		{
			real_point3d position; // 0x0
			real radius;           // 0xC
			int16 type;            // 0x10 (0=walk, 1=avoid, 2=cover, 3=jump)
			int16 flags;           // 0x12
			real weight;           // 0x14
			int32 reserved;        // 0x18
		};
		#pragma pack(pop)
		BOOST_STATIC_ASSERT(sizeof(s_scenario_nav_sphere) == 0x1C);
	};
};