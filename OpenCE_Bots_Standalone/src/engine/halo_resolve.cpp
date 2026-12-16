#include "halo_api.h"
#include "log.h"

#include <stdio.h>
#include <string.h>
#include <winver.h>

#pragma pack(push, 4)
struct s_data_array
{
	char     name[32];
	int16_t  max_datum;
	int16_t  datum_size;
	uint8_t  is_valid;
	uint8_t  identifier_zero_invalid;
	uint16_t pad;
	uint32_t signature;
	int16_t  next_index;
	int16_t  last_datum;
	uint32_t next_datum;
	void*    base_address;
};
#pragma pack(pop)

static s_halo_api g_api;

s_halo_api& HaloAPI() { return g_api; }

static void SetKnownAddresses()
{
	const DWORD base = g_api.image_base;
	g_api.game_connection = reinterpret_cast<int16_t*>(base + 0x2B47B0);
	g_api.unit_control = reinterpret_cast<void*>(base + 0x166EB0);
	g_api.datum_new_at_index = reinterpret_cast<void*>(base + 0x0D37D0);
	g_api.player_new = reinterpret_cast<void*>(base + 0x076340);
	g_api.network_game_add_player = reinterpret_cast<void*>(base + 0x0E1930);
	g_api.update_server_add_player = reinterpret_cast<void*>(base + 0x075870);
	g_api.players_update_before_game = reinterpret_cast<void*>(base + 0x076C30);
	g_api.game_tick = reinterpret_cast<void*>(base + 0x05C0F0);

	/* Memory/1.10/Pointers/HaloCE_110_Runtime.Game.EngineFunctions.inl */
	g_api.object_placement_data_new = reinterpret_cast<void*>(base + 0x0F8CB0);
	g_api.object_new = reinterpret_cast<void*>(base + 0x0F8D70);
	g_api.object_delete = reinterpret_cast<void*>(base + 0x0F94E0);
	g_api.object_set_position = reinterpret_cast<void*>(base + 0x0F8AD0);
	g_api.collision_test_vector = reinterpret_cast<void*>(base + 0x109190);
	g_api.game_team_is_enemy = reinterpret_cast<void*>(base + 0x05C6C0);
	g_api.tag_loaded = reinterpret_cast<void*>(base + 0x042990);
	g_api.datum_new = reinterpret_cast<void*>(base + 0x0D3880);
	g_api.datum_delete = reinterpret_cast<void*>(base + 0x0D3910);

	g_api.players_global = reinterpret_cast<void**>(base + 0x415920);
	g_api.object_headers_global = reinterpret_cast<void**>(base + 0x3FB710);
	g_api.scenario_global = reinterpret_cast<void**>(base + 0x2E224C);
	g_api.game_time_globals = reinterpret_cast<void*>(base + 0x28CD70);
}

static bool CheckVersion()
{
	char path[MAX_PATH];
	if(!GetModuleFileNameA(g_api.game, path, MAX_PATH))
		return false;

	DWORD dummy = 0;
	DWORD size = GetFileVersionInfoSizeA(path, &dummy);
	if(size == 0)
		return false;

	BYTE* data = new BYTE[size];
	bool ok = false;

	if(GetFileVersionInfoA(path, 0, size, data))
	{
		VS_FIXEDFILEINFO* info = nullptr;
		UINT length = 0;
		if(VerQueryValueA(data, "\\", reinterpret_cast<void**>(&info), &length) &&
			info && length >= sizeof(VS_FIXEDFILEINFO))
		{
			const DWORD ms = info->dwFileVersionMS;
			const DWORD ls = info->dwFileVersionLS;
			const DWORD major = HIWORD(ms), minor = LOWORD(ms);
			const DWORD build = HIWORD(ls), revision = LOWORD(ls);

			_snprintf_s(g_api.version, sizeof(g_api.version), _TRUNCATE,
				"%lu.%lu.%lu.%lu", major, minor, build, revision);

			/* haloce.exe 1.10.0.621 reports file version 1.0.10.621
			   (MS = 1.0, LS = 10.621) */
			ok = (major == 1) && (minor == 0) && (build == 10) && (revision == 621);
		}
	}

	delete[] data;
	return ok;
}

s_data_array* HaloFindDataArray(const char* name, int datum_size)
{
	if(!g_api.game || !name)
		return nullptr;

	const DWORD base = g_api.image_base;
	IMAGE_DOS_HEADER* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
	if(dos->e_magic != IMAGE_DOS_SIGNATURE)
		return nullptr;
	IMAGE_NT_HEADERS* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
	if(nt->Signature != IMAGE_NT_SIGNATURE)
		return nullptr;

	const DWORD end = base + nt->OptionalHeader.SizeOfImage;
	const size_t name_length = strlen(name);

	for(DWORD address = base; address + sizeof(s_data_array) < end; )
	{
		MEMORY_BASIC_INFORMATION mbi;
		if(!VirtualQuery(reinterpret_cast<void*>(address), &mbi, sizeof(mbi)))
			break;
		if(mbi.State != MEM_COMMIT || (mbi.Protect & PAGE_GUARD) ||
			(mbi.Protect & PAGE_NOACCESS))
		{
			address = reinterpret_cast<DWORD>(mbi.BaseAddress) + mbi.RegionSize;
			continue;
		}

		const DWORD region_end = reinterpret_cast<DWORD>(mbi.BaseAddress) + mbi.RegionSize;
		for(DWORD p = address; p + sizeof(s_data_array) < region_end; p += 4)
		{
			if(*reinterpret_cast<unsigned char*>(p) != static_cast<unsigned char>(name[0]))
				continue;
			if(memcmp(reinterpret_cast<void*>(p), name, name_length) != 0)
				continue;
			if(reinterpret_cast<char*>(p)[name_length] != 0)
				continue;

			s_data_array* array = reinterpret_cast<s_data_array*>(p);
			if(array->datum_size != datum_size)
				continue;
			if(!array->is_valid)
				continue;
			if(array->max_datum <= 0 || array->max_datum > 256)
				continue;
			const DWORD base_address = reinterpret_cast<DWORD>(array->base_address);
			if(base_address < 0x10000000 || base_address >= 0x80000000)
				continue;

			return array;
		}

		address = region_end;
	}

	return nullptr;
}

bool HaloResolve(const char* module_name)
{
	memset(&g_api, 0, sizeof(g_api));
	g_api.game = GetModuleHandleA(module_name);
	if(!g_api.game)
		return false;

	g_api.image_base = reinterpret_cast<DWORD>(g_api.game);
	g_api.version_ok = CheckVersion();
	SetKnownAddresses();

	/* the globals are verified addresses; reading them here is safe even
	   before the engine creates the arrays (they are null then). The old
	   whole-image scan is deliberately NOT run at startup: walking the
	   module's pages in a bootstrap thread was the source of the native
	   "Exception!/freeze" when OpenSauce was not present. */
	g_api.players = nullptr;
	g_api.object_headers = nullptr;
	if(g_api.players_global && *g_api.players_global)
		g_api.players = reinterpret_cast<s_data_array*>(*g_api.players_global);
	if(g_api.object_headers_global && *g_api.object_headers_global)
		g_api.object_headers = reinterpret_cast<s_data_array*>(*g_api.object_headers_global);

	ObLog("halo_resolve: base 0x%08X version '%s' ok %d | players %p | objects %p",
		g_api.image_base, g_api.version, g_api.version_ok ? 1 : 0,
		g_api.players, g_api.object_headers);

	ObLog("halo_resolve: unit_control %p, datum_new_at_index %p, player_new %p, tick %p",
		g_api.unit_control, g_api.datum_new_at_index, g_api.player_new, g_api.game_tick);

	return g_api.version_ok;
}

