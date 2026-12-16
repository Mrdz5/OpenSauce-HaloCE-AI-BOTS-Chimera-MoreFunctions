/*
	Yelo: Open Sauce SDK
		Halo 1 (CE) Edition

	See license\OpenSauce\Halo1_CE for specific license information
*/

// This memory upgrade design can only work with a DLL override system
#if defined(DX_WRAPPER) || PLATFORM_IS_DEDI
	static void PhysicalMemoryReInitialize()
	{
		static const uintptr_t INITIALIZE = GET_FUNC_PTR(PHYSICAL_MEMORY_INITIALIZE);

		s_physical_memory_map_globals* globals = PhysicalMemoryMapGlobals();

		VirtualFree(globals->sound_cache_base_address, 0, MEM_RELEASE);
		VirtualFree(globals->texture_cache_base_address, 0, MEM_RELEASE);
		VirtualFree(globals->game_state_base_address, 0, MEM_RELEASE);

		__asm	call	INITIALIZE
	}

	static void MemoryUpgradesInitialize()
	{
		/* HAC2 (controls\halonet_addons.dll) owns the large-map/cache limits:
		   leave its bytes untouched when it is present */
		bool hac2 = GetModuleHandleA("halonet_addons.dll") != nullptr;
		if(!hac2)
		{
			char path[MAX_PATH] = {0};
			if(GetModuleFileNameA(nullptr, path, MAX_PATH) != 0)
			{
				char* slash = strrchr(path, '\\');
				if(slash)
				{
					slash[1] = 0;
					strcat_s(path, "controls\\halonet_addons.dll");
					hac2 = GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
				}
			}
		}

		if(hac2)
			return;

		const uint32 k_allocation_size = Enums::k_physical_memory_map_allocation_size_upgrade;
		Memory::WriteMemory(GET_DATA_VPTR(PHYSICAL_MEMORY_ALLOCATION_SIZE), CAST_PTR(void*, k_allocation_size));

		PhysicalMemoryReInitialize();
	}

	static void MemoryUpgradesDispose()
	{
	}
#else
	DOC_TODO_DEBUG("Game state memory upgrades not implemented...");
	static void MemoryUpgradesInitialize() {}
	static void MemoryUpgradesDispose() {}
#endif