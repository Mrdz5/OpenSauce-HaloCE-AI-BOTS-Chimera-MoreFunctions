#pragma once

#include <windows.h>
#include <stdint.h>

struct s_data_array;

/* The engine surface, resolved once at load. Only what the plan marks as
   verified is filled with a fixed value; everything else is found by
   signature/validation at runtime and left null when it cannot be proved
   (the DLL then runs in degraded mode and says so in the log). */
struct s_halo_api
{
	HMODULE game;
	DWORD   image_base;
	bool    version_ok;
	char    version[64];

	int16_t* game_connection;			/* 0x6B47B0, verified §9 */

	s_data_array* players;				/* resolved: data array named "players", datum 0x200 */
	s_data_array* object_headers;		/* resolved: data array named "objects" */
	void** players_global;				/* 0x815920 */
	void** object_headers_global;		/* 0x7FB710 */
	void** scenario_global;				/* 0x6E224C */
	void*  game_time_globals;			/* 0x68CD70 */
	void*  tag_loaded;					/* 0x442990 */
	void*  datum_new;					/* 0x4D3880 */
	void*  datum_delete;				/* 0x4D3910 */

	/* verified retail addresses (AGENTS §9/§38/§39-41) */
	void* unit_control;					/* 0x566EB0 */
	void* datum_new_at_index;			/* 0x4D3830 */
	void* player_new;					/* 0x476340 */
	void* network_game_add_player;		/* 0x4E1930 */
	void* update_server_add_player;		/* 0x475870 */
	void* players_update_before_game;	/* 0x476C30 */
	void* game_tick;					/* 0x45C0F0 */

	/* resolved by signature (null = not proved on this build) */
	void* object_new;
	void* object_placement_data_new;
	void* object_delete;
	void* object_set_position;
	void* collision_test_vector;
	void* game_time_get;
	void* game_in_progress;
	void* game_team_is_enemy;
	void* object_try_and_get_and_verify_type;
};

bool HaloResolve(const char* module_name);
s_halo_api& HaloAPI();

/* the data array scan: locates a named s_data_array by validating the header
   fields (name, datum_size, is_valid, base_address) inside the game module's
   writable data. Used for players/objects when no fixed address is proved. */
s_data_array* HaloFindDataArray(const char* name, int datum_size);
