/*
 * OpenCE bots -> OpenSauce: the tag definitions.
 *
 * bots.c walks the tags' definitions (weapons, projectiles, objects,
 * machines, units) with OpenCE's own tag structures. As with the runtime
 * datums, no live CE 1.10 tag is handed over: the definition the bots
 * receive is a buffer of ours, with the fields they read filled from the
 * live tag, and the tag blocks they index pointing at arrays of ours.
 *
 * Only what the bots read is filled; the rest is zero. The layouts used
 * are OpenCE's, measured on the vendored headers (the same /Zp8 the bots
 * compile with); they are asserted in opence_bots_layout_audit.c.
 */
#include "Common/Precompile.hpp"

#include <blamlib/Halo1/devices/device_definitions.hpp>
#include <blamlib/Halo1/items/projectile_definitions.hpp>
#include <blamlib/Halo1/items/weapon_definitions.hpp>
#include <blamlib/Halo1/objects/object_definitions.hpp>
#include <blamlib/Halo1/scenario/scenario.hpp>
#include <blamlib/Halo1/units/unit_definitions.hpp>

#include <blamlib/tag_files/tag_groups_base.hpp>

#include "OpenCE/bots/opence_bots_types.h"

#include <map>
#include <vector>

namespace
{
	/* the tag group identifiers the bots use (four character codes) */
	const long k_group_weapon = 0x77656170L;	/* 'weap' */
	const long k_group_projectile = 0x70726F6AL;	/* 'proj' */
	const long k_group_object = 0x6F626A65L;		/* 'obje' */
	const long k_group_machine = 0x6D616368L;		/* 'mach' */
	const long k_group_unit = 0x756E6974L;		/* 'unit' */

	/* OpenCE's weapon_definition: the weapon's zoom levels, and its two
	   tag blocks */
	const int k_weapon_size = 0x508;
	const int k_weapon_zoom_level_count = 0x3DA;
	const int k_weapon_magazines = 0x4F0;
	const int k_weapon_triggers = 0x4FC;
	const int k_magazine_size = 0x70;
	const int k_magazine_rounds_loaded_maximum = 0x00A;
	const int k_trigger_size = 0x114;
	const int k_trigger_flags = 0x000;
	const int k_trigger_initial_rate_of_fire = 0x004;
	const int k_trigger_charging_time = 0x048;
	const int k_trigger_error_lower = 0x07C;
	const int k_trigger_error_upper = 0x080;
	const int k_trigger_projectile = 0x094;

	/* OpenCE's projectile, object, machine and unit definitions */
	const int k_projectile_size = 0x24C;
	const int k_projectile_initial_velocity = 0x1E4;
	const int k_projectile_final_velocity = 0x1E8;
	const int k_object_size = 0x17C;
	const int k_object_collision_model = 0x070;
	const int k_machine_size = 0x324;
	const int k_machine_flags = 0x292;
	const int k_unit_size = 0x2F0;
	const int k_unit_grenade_velocity = 0x2C0;

	/* a tag_reference: the datum index sits at +0xC in OpenCE's */
	const int k_tag_reference_index = 0x0C;

	struct s_tag_block_mirror
	{
		long count;
		void* address;
		void* definition;
	};

	typedef std::vector<Yelo::byte> Buffer;
	std::map<unsigned long long, Buffer> g_definitions;

	/* the tags are a map's: another map's tags must never be read through
	   the buffers of the old one */
	const void* g_scenario = nullptr;

	void EnsureCurrentMap()
	{
		const void* scenario = Yelo::Scenario::Scenario();
		if(scenario == g_scenario)
			return;

		g_scenario = scenario;
		g_definitions.clear();
	}

	template<typename T> void Write(Yelo::byte* at, T value)
	{
		std::memcpy(at, &value, sizeof(value));
	}

	void WriteBlock(Yelo::byte* at, long count, void* address)
	{
		s_tag_block_mirror block = { count, address, nullptr };
		std::memcpy(at, &block, sizeof(block));
	}

	void* GetDefinition(unsigned long long key, long size)
	{
		auto it = g_definitions.find(key);
		if(it == g_definitions.end())
		{
			it = g_definitions.insert(std::make_pair(key, Buffer())).first;
			it->second.assign(static_cast<size_t>(size), 0);
		}
		return &it->second[0];
	}

	void* BuildWeapon(const Yelo::TagGroups::s_weapon_definition* source)
	{
		const long magazine_count = source->weapon.magazines.Count;
		const long trigger_count = source->weapon.triggers.Count;
		const long magazines_offset = k_weapon_size;
		const long triggers_offset = magazines_offset + magazine_count * k_magazine_size;
		const long total_size = triggers_offset + trigger_count * k_trigger_size;

		Yelo::byte* buffer = static_cast<Yelo::byte*>(
			GetDefinition((static_cast<unsigned long long>(k_group_weapon) << 32) |
				static_cast<unsigned long>(reinterpret_cast<UINT_PTR>(source)), total_size));
		if(!buffer)
			return nullptr;

		Yelo::byte* magazines = buffer + magazines_offset;
		Yelo::byte* triggers = buffer + triggers_offset;

		Write<short>(buffer + k_weapon_zoom_level_count, source->weapon.magnification_levels);
		WriteBlock(buffer + k_weapon_magazines, magazine_count, magazines);
		WriteBlock(buffer + k_weapon_triggers, trigger_count, triggers);

		for(long index = 0; index < magazine_count; index++)
		{
			Write<short>(magazines + index * k_magazine_size + k_magazine_rounds_loaded_maximum,
				source->weapon.magazines[index].rounds_loaded_maximum);
		}

		for(long index = 0; index < trigger_count; index++)
		{
			const Yelo::TagGroups::weapon_trigger_definition& trigger = source->weapon.triggers[index];
			Yelo::byte* target = triggers + index * k_trigger_size;

			std::memcpy(target + k_trigger_flags, &trigger.flags, sizeof(long));
			Write<float>(target + k_trigger_initial_rate_of_fire, trigger.rounds_per_second.lower);
			Write<float>(target + k_trigger_charging_time, trigger.charging_time);
			Write<float>(target + k_trigger_error_lower, trigger.error_angle.lower);
			Write<float>(target + k_trigger_error_upper, trigger.error_angle.upper);
			Write<long>(target + k_trigger_projectile + k_tag_reference_index, trigger.projectile.tag_index.index);
		}

		return buffer;
	}

	void* BuildProjectile(const Yelo::TagGroups::s_projectile_definition* source)
	{
		Yelo::byte* buffer = static_cast<Yelo::byte*>(
			GetDefinition((static_cast<unsigned long long>(k_group_projectile) << 32) |
				static_cast<unsigned long>(reinterpret_cast<UINT_PTR>(source)), k_projectile_size));
		if(!buffer)
			return nullptr;

		Write<float>(buffer + k_projectile_initial_velocity, source->projectile.initial_velocity);
		Write<float>(buffer + k_projectile_final_velocity, source->projectile.final_velocity);

		return buffer;
	}

	void* BuildObject(const Yelo::TagGroups::s_object_definition* source)
	{
		Yelo::byte* buffer = static_cast<Yelo::byte*>(
			GetDefinition((static_cast<unsigned long long>(k_group_object) << 32) |
				static_cast<unsigned long>(reinterpret_cast<UINT_PTR>(source)), k_object_size));
		if(!buffer)
			return nullptr;

		Write<long>(buffer + k_object_collision_model + k_tag_reference_index,
			source->object.references.collision.tag_index.index);

		return buffer;
	}

	void* BuildMachine(const Yelo::TagGroups::s_machine_definition* source)
	{
		Yelo::byte* buffer = static_cast<Yelo::byte*>(
			GetDefinition((static_cast<unsigned long long>(k_group_machine) << 32) |
				static_cast<unsigned long>(reinterpret_cast<UINT_PTR>(source)), k_machine_size));
		if(!buffer)
			return nullptr;

		std::memcpy(buffer + k_machine_flags, &source->machine.flags, sizeof(short));

		return buffer;
	}

	void* BuildUnit(const Yelo::TagGroups::s_unit_definition* source)
	{
		Yelo::byte* buffer = static_cast<Yelo::byte*>(
			GetDefinition((static_cast<unsigned long long>(k_group_unit) << 32) |
				static_cast<unsigned long>(reinterpret_cast<UINT_PTR>(source)), k_unit_size));
		if(!buffer)
			return nullptr;

		Write<float>(buffer + k_unit_grenade_velocity, source->unit.grenade_velocity);

		return buffer;
	}
}

extern "C"
{
	void* __stdcall tag_get(long group, long index)
	{
		EnsureCurrentMap();

		if(index == -1)
			return nullptr;

		const Yelo::datum_index handle = Yelo::datum_index::Create(
			static_cast<Yelo::datum_index::index_t>(index), static_cast<Yelo::datum_index::salt_t>(0));
		const void* source = Yelo::blam::tag_get(static_cast<Yelo::tag>(group), handle);
		if(!source)
			return nullptr;

		switch(group)
		{
		case k_group_weapon:
			return BuildWeapon(static_cast<const Yelo::TagGroups::s_weapon_definition*>(source));
		case k_group_projectile:
			return BuildProjectile(static_cast<const Yelo::TagGroups::s_projectile_definition*>(source));
		case k_group_object:
			return BuildObject(static_cast<const Yelo::TagGroups::s_object_definition*>(source));
		case k_group_machine:
			return BuildMachine(static_cast<const Yelo::TagGroups::s_machine_definition*>(source));
		case k_group_unit:
			return BuildUnit(static_cast<const Yelo::TagGroups::s_unit_definition*>(source));
		default:
			break;
		}

		return nullptr;
	}

	void* __stdcall tag_block_get_element_with_size(void* block, long index, long size)
	{
		if(!block || index < 0)
			return nullptr;

		const s_tag_block_mirror* source = static_cast<const s_tag_block_mirror*>(block);
		if(index >= source->count || !source->address)
			return nullptr;

		return static_cast<Yelo::byte*>(source->address) + index * size;
	}
}
