#include "campaign.h"
#include "settings.h"
#include "log.h"
#include "../engine/halo_api.h"

#include <windows.h>
#include <math.h>
#include <string.h>

#pragma pack(push, 4)
struct s_data_array_local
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

struct s_vector3d { float i, j, k; };
struct s_point3d { float x, y, z; };

struct s_unit_control_data
{
	uint8_t  animation_state;
	uint8_t  aiming_speed;
	uint16_t control_flags;
	int16_t  weapon_index;
	int16_t  grenade_index;
	int16_t  zoom_index;
	uint16_t pad;
	s_vector3d throttle;
	float primary_trigger;
	s_vector3d facing_vector;
	s_vector3d aiming_vector;
	s_vector3d looking_vector;
};
#pragma pack(pop)

static_assert(sizeof(s_unit_control_data) == 0x40, "unit control layout");

static DWORD g_units[16];
static long  g_respawn_tick[16];
static int   g_far_ticks[16];
static int   g_slow_ticks[16];
static bool  g_boot_logged = false;

typedef void (__cdecl* t_set_position)(int, void*);

typedef void (__cdecl* t_placement_new)(void*, int, int);
typedef int  (__cdecl* t_object_new)(void*);
typedef void (__cdecl* t_object_delete)(int);
typedef int  (__cdecl* t_tag_loaded)(int, const char*);
typedef bool (__cdecl* t_team_enemy)(int, int);
typedef bool (__cdecl* t_collision_test)(int, void*, void*, int, void*);

static void UnitControlRaw(DWORD unit_handle, const s_unit_control_data* control)
{
	__asm
	{
		push 0FFFFFFFFh
		mov  eax, unit_handle
		mov  edx, control
		mov  ecx, 566EB0h
		call ecx
		add  esp, 4
	}
}

static s_data_array_local* PlayersArray()
{
	s_halo_api& api = HaloAPI();
	if(!api.players && api.players_global && *api.players_global)
		api.players = reinterpret_cast<s_data_array*>(*api.players_global);

	s_data_array_local* array = reinterpret_cast<s_data_array_local*>(api.players);
	if(!array || IsBadReadPtr(array, sizeof(s_data_array_local)))
		return nullptr;
	if(!array->is_valid || array->max_datum <= 0 || array->max_datum > 64 ||
		array->datum_size != 0x200 || !array->base_address ||
		reinterpret_cast<DWORD>(array->base_address) < 0x10000000)
		return nullptr;
	return array;
}

static s_data_array_local* ObjectArray()
{
	s_halo_api& api = HaloAPI();
	if(!api.object_headers && api.object_headers_global && *api.object_headers_global)
		api.object_headers = reinterpret_cast<s_data_array*>(*api.object_headers_global);

	s_data_array_local* array = reinterpret_cast<s_data_array_local*>(api.object_headers);
	if(!array || IsBadReadPtr(array, sizeof(s_data_array_local)))
		return nullptr;
	if(!array->is_valid || array->max_datum <= 0 || array->max_datum > 8192 ||
		!array->base_address || reinterpret_cast<DWORD>(array->base_address) < 0x10000000)
		return nullptr;
	return array;
}

static BYTE* ObjectDatum(int handle)
{
	if(handle < 0)
		return nullptr;
	s_data_array_local* array = ObjectArray();
	if(!array || !array->base_address)
		return nullptr;

	const int index = handle & 0xFFFF;
	if(index < 0 || index >= array->max_datum)
		return nullptr;

	const BYTE* base = reinterpret_cast<const BYTE*>(array->base_address);
	const BYTE* entry = base + index * 12;
	const int16_t header = *reinterpret_cast<const int16_t*>(entry);
	if(!header)
		return nullptr;

	/* a stale handle from a BSP switch carries an old salt: the header is
	   the live salt, so a mismatch means the datum is gone */
	const unsigned short salt = static_cast<unsigned short>((handle >> 16) & 0xFFFF);
	if(salt != 0 && salt != static_cast<unsigned short>(header))
		return nullptr;

	BYTE* datum = *reinterpret_cast<BYTE* const*>(entry + 8);
	return datum;
}

static float Health(BYTE* object) { return *reinterpret_cast<float*>(object + 0xE0); }
static uint16_t DamageFlags(BYTE* object) { return *reinterpret_cast<uint16_t*>(object + 0x106); }
static int16_t ObjectType(BYTE* object) { return *reinterpret_cast<int16_t*>(object + 0xB4); }
static BYTE Team(BYTE* object) { return *(object + 0xB8); }
static s_point3d Position(BYTE* object) { return *reinterpret_cast<s_point3d*>(object + 0x5C); }
static s_vector3d Forward(BYTE* object) { return *reinterpret_cast<s_vector3d*>(object + 0x74); }
static float Radius(BYTE* object) { return *reinterpret_cast<float*>(object + 0xBC); }

static bool Alive(BYTE* object)
{
	if(!object)
		return false;
	return Health(object) > 0.0f && (DamageFlags(object) & 0x0004) == 0;
}

static DWORD HumanUnit()
{
	s_data_array_local* array = PlayersArray();
	if(!array || !array->base_address)
		return 0xFFFFFFFF;

	const BYTE* base = reinterpret_cast<const BYTE*>(array->base_address);
	for(int index = 0; index < array->max_datum; index++)
	{
		const BYTE* datum = base + index * array->datum_size;
		if(!*reinterpret_cast<const int16_t*>(datum))
			continue;
		if(*reinterpret_cast<const int16_t*>(datum + 0x02) == -1)
			continue;
		return *reinterpret_cast<const DWORD*>(datum + 0x34);
	}
	return 0xFFFFFFFF;
}

static bool InTeam(int a, int b)
{
	s_halo_api& api = HaloAPI();
	if(api.game_team_is_enemy)
		return reinterpret_cast<t_team_enemy>(api.game_team_is_enemy)(a, b);
	return a != b;
}

static int FindWeaponDefinition(BYTE* human)
{
	if(!human)
		return 0xFFFFFFFF;
	const DWORD first = *reinterpret_cast<DWORD*>(human + 0x2F8);
	BYTE* weapon = ObjectDatum(static_cast<int>(first));
	if(!weapon)
		return 0xFFFFFFFF;
	return *reinterpret_cast<int*>(weapon + 0x00);
}

static bool Arm(BYTE* unit, DWORD unit_handle, int weapon_definition, BYTE team)
{
	s_halo_api& api = HaloAPI();
	if(!api.object_placement_data_new || !api.object_new || weapon_definition == 0xFFFFFFFF)
		return false;

	BYTE placement[0x88];
	memset(placement, 0, sizeof(placement));
	reinterpret_cast<t_placement_new>(api.object_placement_data_new)(placement, weapon_definition, -1);

	const int weapon = reinterpret_cast<t_object_new>(api.object_new)(placement);
	if(weapon == -1)
		return false;

	BYTE* weapon_object = ObjectDatum(weapon);
	if(!weapon_object)
		return false;

	s_point3d position = Position(unit);
	*reinterpret_cast<s_point3d*>(weapon_object + 0x5C) = position;
	*reinterpret_cast<DWORD*>(weapon_object + 0x11C) = unit_handle;	/* parent */
	*reinterpret_cast<DWORD*>(weapon_object + 0xC0) = 0xFFFFFFFF;	/* player NONE */
	*reinterpret_cast<BYTE*>(weapon_object + 0xB8) = team;
	*reinterpret_cast<uint32_t*>(weapon_object + 0x10) |= 1UL;		/* hidden */
	*reinterpret_cast<uint32_t*>(weapon_object + 0x1F4) |= 1UL;		/* in unit inventory */

	*reinterpret_cast<DWORD*>(unit + 0x2F8) = static_cast<DWORD>(weapon);
	*reinterpret_cast<int32_t*>(unit + 0x308) = 0;
	*reinterpret_cast<int16_t*>(unit + 0x2F2) = 0;
	*reinterpret_cast<int16_t*>(unit + 0x2F4) = 0;
	*reinterpret_cast<uint8_t*>(unit + 0x288) = 1;
	return true;
}

static bool SpawnUnit(int slot)
{
	s_halo_api& api = HaloAPI();
	if(!api.object_placement_data_new || !api.object_new)
		return false;

	BYTE* human = ObjectDatum(static_cast<int>(HumanUnit()));
	if(!human)
		return false;

	int definition = 0xFFFFFFFF;
	if(api.tag_loaded)
	{
		definition = reinterpret_cast<t_tag_loaded>(api.tag_loaded)('bipd', "characters\\cyborg\\cyborg_mp");
		if(definition == -1)
			definition = reinterpret_cast<t_tag_loaded>(api.tag_loaded)('bipd', "characters\\cyborg\\cyborg");
	}
	if(definition == -1)
		definition = *reinterpret_cast<int*>(human + 0x00);	/* the human's own biped */
	if(definition == -1)
		return false;

	BYTE placement[0x88];
	memset(placement, 0, sizeof(placement));
	reinterpret_cast<t_placement_new>(api.object_placement_data_new)(placement, definition, -1);

	s_point3d position = Position(human);
	s_vector3d forward = Forward(human);
	const float length = sqrtf(forward.i*forward.i + forward.j*forward.j);
	const float fx = length > 0.001f ? forward.i / length : 1.0f;
	const float fy = length > 0.001f ? forward.j / length : 0.0f;
	const float lateral = (static_cast<float>(slot % 5) - 2.0f) * 1.2f;

	position.x -= fx * 3.0f - (-fy) * lateral;
	position.y -= fy * 3.0f - ( fx) * lateral;
	position.z += 0.35f;

	*reinterpret_cast<s_point3d*>(placement + 0x1C) = position;
	*reinterpret_cast<s_vector3d*>(placement + 0x38) = forward;
	*reinterpret_cast<s_vector3d*>(placement + 0x44) = *reinterpret_cast<s_vector3d*>(human + 0x80);
	*reinterpret_cast<BYTE*>(placement + 0x14) = Team(human);
	*reinterpret_cast<int*>(placement + 0x08) = -1;

	const int handle = reinterpret_cast<t_object_new>(api.object_new)(placement);
	if(handle == -1)
	{
		ObLog("campaign: object_new failed (slot %d, tag %d)", slot, definition);
		return false;
	}

	BYTE* unit = ObjectDatum(handle);
	if(!unit)
		return false;

	*reinterpret_cast<DWORD*>(unit + 0x218) = 0xFFFFFFFF;	/* controlling player NONE */
	*reinterpret_cast<DWORD*>(unit + 0x204) |= (1UL << 6) | 1UL;	/* controllable + actively controlled */

	if(Arm(unit, static_cast<DWORD>(handle), FindWeaponDefinition(human), Team(human)))
		ObLog("campaign: bot %d armed", slot);

	g_units[slot] = static_cast<DWORD>(handle);
	g_respawn_tick[slot] = -1;
	ObLog("campaign: spawned bot %d unit 0x%08X (tag %d)", slot, handle, definition);
	return true;
}

void CampaignInit()
{
	memset(g_units, 0xFF, sizeof(g_units));
	for(int i = 0; i < 16; i++)
	{
		g_respawn_tick[i] = -1;
		g_far_ticks[i] = 0;
		g_slow_ticks[i] = 0;
	}
	g_boot_logged = false;
}

void CampaignShutdown() {}

void CampaignSetCount(int count)
{
	if(count < 0) count = 0;
	if(count > 15) count = 15;
	ObSettingSetInt("count", count);
	ObLog("campaign: desired count -> %d", count);
}

int CampaignGetCount()
{
	return ObSettingGetInt("count", 0);
}

bool CampaignIsActive()
{
	return HaloAPI().version_ok && PlayersArray() && PlayersArray()->max_datum <= 2;
}

void CampaignTick()
{
	s_halo_api& api = HaloAPI();
	if(!api.version_ok || !api.game_connection)
		return;

	if(!g_boot_logged)
	{
		g_boot_logged = true;
		ObLog("campaign: engine resolvers %s (object_new %p placement %p collision %p)",
			(api.object_new && api.object_placement_data_new) ? "READY" : "degraded",
			api.object_new, api.object_placement_data_new, api.collision_test_vector);
	}

	if(!CampaignIsActive())
		return;

	const int wanted = CampaignGetCount();
	const long now = static_cast<long>(GetTickCount64() / 33);
	DWORD human_handle = HumanUnit();
	BYTE* human = ObjectDatum(static_cast<int>(human_handle));

	int current = 0;
	for(int slot = 0; slot < 16; slot++)
	{
		if(g_units[slot] == 0xFFFFFFFF)
			continue;
		BYTE* unit = ObjectDatum(static_cast<int>(g_units[slot]));
		if(Alive(unit) && g_units[slot] != human_handle)
		{
			current++;
			continue;
		}
		if(unit && api.object_delete)
			reinterpret_cast<t_object_delete>(api.object_delete)(static_cast<int>(g_units[slot]));
		g_units[slot] = 0xFFFFFFFF;
		g_respawn_tick[slot] = now + 90;
		ObLog("campaign: bot %d dead/invalid, respawn in 90 ticks", slot);
	}

	/* remove the surplus */
	for(int slot = 15; slot >= 0 && current > wanted; slot--)
	{
		if(g_units[slot] == 0xFFFFFFFF)
			continue;
		if(api.object_delete)
			reinterpret_cast<t_object_delete>(api.object_delete)(static_cast<int>(g_units[slot]));
		g_units[slot] = 0xFFFFFFFF;
		g_respawn_tick[slot] = -1;
		current--;
	}

	/* create the missing ones */
	for(int slot = 0; slot < 16 && current < wanted; slot++)
	{
		if(g_units[slot] != 0xFFFFFFFF)
			continue;
		if(g_respawn_tick[slot] >= 0 && now < g_respawn_tick[slot])
			continue;
		if(SpawnUnit(slot))
			current++;
	}

	if(!human)
		return;

	/* aim/fire at the nearest alive hostile inside the leash */
	for(int slot = 0; slot < 16; slot++)
	{
		if(g_units[slot] == 0xFFFFFFFF || g_units[slot] == human_handle)
			continue;
		BYTE* unit = ObjectDatum(static_cast<int>(g_units[slot]));
		if(!Alive(unit))
			continue;

		s_point3d bot = Position(unit);
		s_point3d human_position = Position(human);
		const int team = Team(human);

		/* speed and leash: a bot far behind or stuck in a corridor is
		   brought back behind the player (fallback: radial, then on the
		   player's own position) instead of walking against a wall */
		const s_vector3d velocity = *reinterpret_cast<s_vector3d*>(unit + 0x68);
		const float speed = sqrtf(velocity.i*velocity.i + velocity.j*velocity.j);
		const float to_human_x = human_position.x - bot.x;
		const float to_human_y = human_position.y - bot.y;
		const float to_human = sqrtf(to_human_x*to_human_x + to_human_y*to_human_y);

		if(to_human > 18.0f || (speed < 0.1f))
			g_far_ticks[slot]++;
		else
			g_far_ticks[slot] = 0;

		if(speed < 0.2f)
			g_slow_ticks[slot]++;
		else
			g_slow_ticks[slot] = 0;

		if(g_far_ticks[slot] > 90 && to_human > 18.0f)
		{
			s_vector3d forward = Forward(human);
			const float length = sqrtf(forward.i*forward.i + forward.j*forward.j);
			const float fx = length > 0.001f ? forward.i / length : 1.0f;
			const float fy = length > 0.001f ? forward.j / length : 0.0f;

			s_point3d point;
			point.x = human_position.x - fx * 3.5f;
			point.y = human_position.y - fy * 3.5f;
			point.z = human_position.z + 0.2f;

			if(api.object_set_position)
				reinterpret_cast<t_set_position>(api.object_set_position)(static_cast<int>(g_units[slot]), &point);
			else
				*reinterpret_cast<s_point3d*>(unit + 0x5C) = point;

			g_far_ticks[slot] = 0;
			g_slow_ticks[slot] = 0;
			ObLog("campaign: bot %d teleported behind the player (was %.1f u away, speed %.2f)",
				slot, to_human, speed);
		}

		BYTE* target = nullptr;
		DWORD target_handle = 0xFFFFFFFF;
		DWORD target_parent = 0xFFFFFFFF;
		float best = 1.0e9f;

		s_data_array_local* objects = ObjectArray();
		if(objects && objects->base_address)
		{
			for(int index = 0; index < objects->max_datum; index++)
			{
				const BYTE* entry = reinterpret_cast<const BYTE*>(objects->base_address) + index * 12;
				if(!*reinterpret_cast<const int16_t*>(entry))
					continue;
				BYTE* other = *reinterpret_cast<BYTE* const*>(entry + 8);
				if(!other || other == unit || other == human)
					continue;
				if(ObjectType(other) != 0 && ObjectType(other) != 1)
					continue;
				if(!Alive(other))
					continue;
				if(!InTeam(team, Team(other)))
					continue;

				s_point3d position = Position(other);
				const float dx = position.x - bot.x;
				const float dy = position.y - bot.y;
				const float dz = position.z - bot.z;
				const float distance = sqrtf(dx*dx + dy*dy + dz*dz);

				const float hx = position.x - human_position.x;
				const float hy = position.y - human_position.y;
				const float hz = position.z - human_position.z;
				const float human_distance = sqrtf(hx*hx + hy*hy + hz*hz);

				if(human_distance > 22.0f || distance > 25.0f)
					continue;
				if(distance < best)
				{
					best = distance;
					target = other;
					target_handle = static_cast<DWORD>(index | (static_cast<int>(*reinterpret_cast<const int16_t*>(entry)) << 16));
					/* a mounted biped is hit through its vehicle */
					target_parent = (ObjectType(other) == 0)
						? *reinterpret_cast<DWORD*>(other + 0x11C) : 0xFFFFFFFF;
				}
			}
		}

		s_unit_control_data control;
		memset(&control, 0, sizeof(control));
		control.animation_state = 3;
		control.aiming_speed = 1;
		control.weapon_index = static_cast<int16_t>(-1);
		control.grenade_index = static_cast<int16_t>(-1);
		control.zoom_index = static_cast<int16_t>(-1);

		s_vector3d unit_forward = Forward(unit);
		float aim_x = unit_forward.i;
		float aim_y = unit_forward.j;
		float aim_z = 0.0f;

		if(target)
		{
			s_point3d target_position = Position(target);
			const float target_z = target_position.z + Radius(target) * 0.40f;
			aim_x = target_position.x - bot.x;
			aim_y = target_position.y - bot.y;
			aim_z = target_z - (bot.z + 0.6f);

			/* line of sight over the collision BSP and objects */
			bool line_of_sight = false;
			if(api.collision_test_vector)
			{
				float from[3] = { bot.x, bot.y, bot.z + 0.6f };
				float delta[3] = { target_position.x - from[0], target_position.y - from[1], target_z - from[2] };
				BYTE result[0x50];
				memset(result, 0, sizeof(result));
				const bool hit = reinterpret_cast<t_collision_test>(api.collision_test_vector)(
					0x000000C2AD, from, delta, static_cast<int>(g_units[slot]), result);
				if(!hit)
					line_of_sight = true;
				else
				{
					const int result_type = *reinterpret_cast<int*>(result + 0x00);
					const DWORD result_object = *reinterpret_cast<DWORD*>(result + 0x38);
					const DWORD hit = result_object & 0xFFFF;
					if(result_type == 3 &&
						(hit == (target_handle & 0xFFFF) ||
						 (target_parent != 0xFFFFFFFF && hit == (target_parent & 0xFFFF))))
						line_of_sight = true;
				}
			}
			else
				line_of_sight = true;

			/* the human is never in the line of fire */
			if(line_of_sight)
			{
				const float vx = target_position.x - bot.x;
				const float vy = target_position.y - bot.y;
				const float vz = target_z - (bot.z + 0.6f);
				const float length2 = vx*vx + vy*vy + vz*vz;
				if(length2 > 0.0001f)
				{
					const float hx = human_position.x - bot.x;
					const float hy = human_position.y - bot.y;
					const float hz = (human_position.z + 0.6f) - (bot.z + 0.6f);
					float t = (hx*vx + hy*vy + hz*vz) / length2;
					if(t < 0.0f) t = 0.0f;
					if(t > 1.0f) t = 1.0f;
					const float cx = bot.x + vx * t;
					const float cy = bot.y + vy * t;
					const float cz = (bot.z + 0.6f) + vz * t;
					const float fx = human_position.x - cx;
					const float fy = human_position.y - cy;
					const float fz = (human_position.z + 0.6f) - cz;
					if(sqrtf(fx*fx + fy*fy + fz*fz) < 1.15f)
						line_of_sight = false;
				}
			}

			if(line_of_sight && best < 35.0f)
			{
				control.control_flags |= (1 << 11);	/* primary trigger */
				control.primary_trigger = 1.0f;
			}
			if(best < 2.5f)
				control.control_flags |= (1 << 7);	/* melee */
			control.throttle.i = line_of_sight ? (best > 8.0f ? 1.0f : 0.0f) : 1.0f;
		}
		else
		{
			/* follow a point 3.5 u behind the human */
			s_vector3d forward = Forward(human);
			const float length = sqrtf(forward.i*forward.i + forward.j*forward.j);
			const float fx = length > 0.001f ? forward.i / length : 1.0f;
			const float fy = length > 0.001f ? forward.j / length : 0.0f;
			const float goal_x = human_position.x - fx * 3.5f;
			const float goal_y = human_position.y - fy * 3.5f;
			aim_x = goal_x - bot.x;
			aim_y = goal_y - bot.y;
			control.throttle.i = sqrtf(aim_x*aim_x + aim_y*aim_y) > 4.0f ? 1.0f : 0.0f;
		}

		/* never a zero vector */
		float aim_length = sqrtf(aim_x*aim_x + aim_y*aim_y + aim_z*aim_z);
		if(aim_length < 0.001f) { aim_x = 1.0f; aim_y = 0.0f; aim_z = 0.0f; aim_length = 1.0f; }
		control.facing_vector.i = aim_x / aim_length;
		control.facing_vector.j = aim_y / aim_length;
		control.facing_vector.k = aim_z / aim_length;
		control.aiming_vector = control.facing_vector;
		control.looking_vector = control.facing_vector;

		/* a step or slope the biped cannot climb: pulse the jump while it
		   keeps trying to advance with almost no horizontal speed */
		if(control.throttle.i > 0.1f && g_slow_ticks[slot] >= 20)
		{
			control.control_flags |= 0x0002;	/* _unit_control_jump_bit */
			g_slow_ticks[slot] = 10;
		}

		UnitControlRaw(g_units[slot], &control);

		*reinterpret_cast<s_vector3d*>(unit + 0x278) = control.throttle;
		*reinterpret_cast<s_vector3d*>(unit + 0x224) = control.facing_vector;
		*reinterpret_cast<s_vector3d*>(unit + 0x230) = control.aiming_vector;
		*reinterpret_cast<s_vector3d*>(unit + 0x23C) = control.aiming_vector;
		*reinterpret_cast<s_vector3d*>(unit + 0x260) = control.looking_vector;
		*reinterpret_cast<float*>(unit + 0x284) = control.primary_trigger;
		*reinterpret_cast<uint16_t*>(unit + 0x208) = control.control_flags;
		*reinterpret_cast<uint8_t*>(unit + 0x288) = 1;
		*reinterpret_cast<uint32_t*>(unit + 0x204) |= 1UL | (1UL << 6);
		*reinterpret_cast<uint32_t*>(unit + 0x204) &= ~(1UL << 23);
	}
}

extern "C" __declspec(dllexport) void opence_bots_register_unit(int slot, DWORD handle)
{
	if(slot >= 0 && slot < 16)
		g_units[slot] = handle;
}

