/*
 * OpenCE bots -> OpenSauce: the live runtime datum translation.
 *
 * bots.c walks OpenCE's object/unit/weapon/item/player datums directly.
 * CE 1.10's datums are not the same size (0x1F4 vs. 0x1A4 for an object,
 * 0x200 vs. 0xD4 for a player), so a CE pointer must NEVER be handed to
 * the bots as if it were an OpenCE one.
 *
 * This file implements the accessors the bots call: it reads the live
 * CE 1.10 datums through BlamLib and fills the mirrors of OpenCE's layout
 * in opence_bots_types.h, field by field. The mirrors the bots receive
 * are scratch buffers, valid for the current tick (they are released when
 * the game time changes), and are cleared on a map change.
 *
 * Nothing here writes to the engine: the bots only read the world through
 * these buffers. The layout of every mirrored field is proved by
 * opence_bots_layout_audit.c at compile time.
 */
#include "Common/Precompile.hpp"

#include <blamlib/Halo1/game/game_time.hpp>
#include <blamlib/Halo1/game/player_structures.hpp>
#include <blamlib/Halo1/game/players.hpp>
#include <blamlib/Halo1/devices/device_structures.hpp>
#include <blamlib/Halo1/items/item_structures.hpp>
#include <blamlib/Halo1/items/weapon_structures.hpp>
#include <blamlib/Halo1/memory/data.hpp>
#include <blamlib/Halo1/objects/object_structures.hpp>
#include <blamlib/Halo1/objects/objects.hpp>
#include <blamlib/Halo1/scenario/scenario.hpp>
#include <blamlib/Halo1/scenario/scenario_definitions.hpp>
#include <blamlib/Halo1/units/biped_structures.hpp>
#include <blamlib/Halo1/units/unit_structures.hpp>

#include "OpenCE/bots/opence_bots_types.h"

#include <map>
#include <vector>

/* declared in opence_bots_bridge.cpp: the symbol bots.c links against */
extern "C" extern void* player_data;
/* opence_bots_bridge.cpp: the campaign AI (alive, hostile biped units) */
extern "C" long __stdcall opence_bots_collect_hostiles(long team_index,
	long* unit_indices, long* team_indices, long maximum_count);

namespace
{
	const long k_absolute_index_mask = 0xFFFF;
	const int k_object_iterator_signature = 0x86868686;	/* OpenCE: OBJECT_ITERATOR_SIGNATURE */

	long AbsoluteIndex(long datum_index)
	{
		return datum_index & k_absolute_index_mask;
	}

	unsigned short DatumSalt(long datum_index)
	{
		return static_cast<unsigned short>((datum_index >> 16) & k_absolute_index_mask);
	}

	long MakeDatumIndex(long absolute_index, unsigned short salt)
	{
		return (static_cast<long>(salt) << 16) | (absolute_index & k_absolute_index_mask);
	}

	/* ------------------------------------------------------------------ */
	/* the per-tick scratch buffers                                        */
	/* ------------------------------------------------------------------ */

	typedef std::vector<Yelo::byte> ObjectBuffer;
	typedef std::map<long, ObjectBuffer> ObjectBuffers;

	long g_tick = -1;
	ObjectBuffers g_object_buffers;
	std::vector<struct opence_player_datum> g_players;
	/* campaign: one synthetic player mirror per alive, hostile AI biped,
	   handed to the bots after the real players (their targets) */
	std::vector<struct opence_player_datum> g_ai_players;
	const long k_maximum_hostile_ai = 64;

	/* the descriptor the bots see as OpenCE's player_data; only this file
	   reads it, so its fields need no layout other than our own */
	struct s_player_data_descriptor
	{
		void* base;
		long size;
		long maximum_count;
		long count;
	};
	s_player_data_descriptor g_player_data;

	void BeginTick()
	{
		const long tick = Yelo::blam::game_time_get();
		if(tick == g_tick)
			return;

		g_tick = tick;
		g_object_buffers.clear();

		auto& players = Yelo::Players::Players();
		g_player_data.base = players.Datums();
		g_player_data.size = sizeof(Yelo::Players::s_player_datum);
		g_player_data.maximum_count = Yelo::Enums::k_multiplayer_maximum_players_upgrade;
		g_player_data.count = g_player_data.maximum_count;
		player_data = &g_player_data;

		g_players.assign(g_player_data.maximum_count, struct opence_player_datum());

		/* campaign: the AI the bots may target. They are collected as
		   enemies of the human player's team and exposed as synthetic
		   player datums AFTER the real players, so bots.c's player
		   iteration (target scan and roam) sees them, while its action
		   pass skips them (no local player slot and machine NONE). */
		g_ai_players.clear();
		{
			long human_team = 0;
			for(long index = 0; index < players.Header.max_datum; index++)
			{
				const auto& player = players.Datums()[index];
				if(player.GetHeader() != 0 && player.local_player_index != -1)
				{
					human_team = player.team_index;
					break;
				}
			}

			long unit_indices[64];
			long team_indices[64];
			const long hostile_count = opence_bots_collect_hostiles(human_team,
				unit_indices, team_indices, k_maximum_hostile_ai);

			for(long index = 0; index < hostile_count; index++)
			{
				struct opence_player_datum ai;
				std::memset(&ai, 0, sizeof(ai));

				ai.identifier = 1;
				ai.local_player_index = -1;
				ai.team_index = team_indices[index];
				ai.unit_index = unit_indices[index];
				ai.dead_unit_index = -1;
				ai.network_player_machine_index = -1;
				ai.network_player_controller_index = -1;
				ai.network_player_team_index = static_cast<char>(team_indices[index]);
				ai.network_player_list_index = -1;

				g_ai_players.push_back(ai);
			}
		}
	}

	/* one scratch datum per object the bots touch this tick; all the
	   OpenCE datum variants fit in a biped-sized mirror */
	void* GetObjectBuffer(long absolute_index)
	{
		ObjectBuffers::iterator it = g_object_buffers.find(absolute_index);
		if(it == g_object_buffers.end())
		{
			it = g_object_buffers.insert(std::make_pair(absolute_index, ObjectBuffer())).first;
			it->second.assign(sizeof(struct opence_biped_datum), 0);
		}
		return &it->second[0];
	}

	/* ------------------------------------------------------------------ */
	/* the field-by-field translations                                     */
	/* ------------------------------------------------------------------ */

	void TranslateObject(struct opence_object_datum& target, const Yelo::Objects::s_object_data& source)
	{
		std::memset(&target, 0, sizeof(target));

		target.definition_index = source.definition_index.index;
		target.flags = source.flags;
		/* OpenCE's magic number is an Xbox-style signature CE 1.10 has no
		   equivalent for; the bots only use it as an identity hint */
		target.magic_number = 0;

		target.position[0] = source.position.x;
		target.position[1] = source.position.y;
		target.position[2] = source.position.z;
		target.translational_velocity[0] = source.transitional_velocity.i;
		target.translational_velocity[1] = source.transitional_velocity.j;
		target.translational_velocity[2] = source.transitional_velocity.k;
		target.forward[0] = source.forward.i;
		target.forward[1] = source.forward.j;
		target.forward[2] = source.forward.k;
		target.up[0] = source.up.i;
		target.up[1] = source.up.j;
		target.up[2] = source.up.k;
		target.angular_velocity[0] = source.angular_velocity.i;
		target.angular_velocity[1] = source.angular_velocity.j;
		target.angular_velocity[2] = source.angular_velocity.k;

		target.bounding_sphere_center[0] = source.center.x;
		target.bounding_sphere_center[1] = source.center.y;
		target.bounding_sphere_center[2] = source.center.z;
		target.bounding_sphere_radius = source.radius;
		target.scale = source.scale;
		target.type = source.type;
		target.owner_team_index = source.owner_team;
		target.name_index = source.name_list_index;
		target.idle_ticks = source.moving_time;
		target.owner_player_index = source.player_index.index;
		target.owner_object_index = source.owner_object_index.index;

		/* CE 1.10's damage block sits at 0xD8 (OpenCE's at 0x88): the
		   fields are the same, only the names and the base differ */
		target.maximum_body_vitality = source.damage.maximum_health;
		target.maximum_shield_vitality = source.damage.maximum_shield;
		target.body_vitality = source.damage.health;
		target.shield_vitality = source.damage.shield;
		target.damage_flags = source.damage.flags;
		target.parent_object_index = source.parent_object_index.index;
	}

	void TranslateUnit(struct opence_unit_datum& target, const Yelo::Objects::s_unit_data& source)
	{
		target.flags = source.flags;

		/* OpenCE's active_camouflaged bit has no CE 1.10 flag: the engine
		   keeps a camouflage power instead */
		const float k_camouflage_threshold = 0.0f;
		if(source.camo_power > k_camouflage_threshold)
			target.flags |= (1UL << 4);	/* OpenCE's _unit_active_camouflaged_bit */

		target.player_index = source.controlling_player_index.index;
		target.current_weapon_index = source.current_weapon_index;
		for(int index = 0; index < 4; index++)
			target.weapon_object_indices[index] = source.weapon_object_indices[index].index;

		target.current_grenade_index = source.current_grenade_index;
		target.grenade_counts[0] = source.grenade_counts[0];
		target.grenade_counts[1] = source.grenade_counts[1];
		/* the zoom level is the byte BlamLib exposes through GetZoomLevel()
		   at 0x320; read it as a byte so the translation stays a copy */
		target.current_zoom_level = *reinterpret_cast<const char*>(
			reinterpret_cast<const Yelo::byte*>(&source) + 0x320);
		target.active_camouflage = source.camo_power;
	}

	void TranslateItem(struct opence_item_datum& target, const Yelo::Objects::s_item_data& source)
	{
		target.flags = source.flags;
		target.ignore_object_index = source.dropped_by_unit_index.index;
		target.item_on_rest_object_index = source.object_collision.object_index.index;
	}

	void TranslateWeapon(struct opence_weapon_datum& target, const Yelo::Objects::s_weapon_data& source)
	{
		target.flags = source.flags;
		/* the trigger's error angle is the unnamed real at +0x1C */
		std::memcpy(&target.trigger0_error,
			reinterpret_cast<const Yelo::byte*>(&source.triggers[0]) + 0x1C,
			sizeof(target.trigger0_error));
		target.magazine0_rounds_loaded = source.magazines[0].rounds_loaded;
		target.magazine0_rounds_total =
			static_cast<short>(source.magazines[0].rounds_loaded + source.magazines[0].rounds_unloaded);
	}

	void TranslateBiped(struct opence_biped_datum& target, const Yelo::Objects::s_biped_data& source)
	{
		/* the field BlamLib calls UNKNOWN_TYPE(int32) at 0x4D8 is the
		   collision surface the biped stands on (OpenCE's field at 0x430) */
		const Yelo::byte* raw = reinterpret_cast<const Yelo::byte*>(&source);
		std::memcpy(&target.support_surface_index, raw + 0x4D8 - 0x4CC, sizeof(target.support_surface_index));
	}

	/* OpenCE's _object_connected_to_map_bit: the twelfth flag of an
	   object's own flags (objects.h). CE 1.10 numbers the object's flags
	   the same way, so the copy of the flags already carries it; the
	   constant is here to name the bit we may have to set by hand. */
	static const long k_opence_object_connected_to_map_bit = 1UL << 11;

	void* TranslateObjectDatum(long absolute_index, const Yelo::Objects::s_object_header_datum& header)
	{
		void* buffer = GetObjectBuffer(absolute_index);
		const Yelo::Objects::s_object_data* source =
			reinterpret_cast<const Yelo::Objects::s_object_data*>(header.address);
		if(!source)
			return nullptr;

		switch(header.object_type)
		{
		case Yelo::Enums::_object_type_biped:
			{
				const Yelo::Objects::s_biped_datum* datum = reinterpret_cast<const Yelo::Objects::s_biped_datum*>(source);
				TranslateObject(*reinterpret_cast<struct opence_object_datum*>(buffer), datum->object);
				TranslateUnit(*reinterpret_cast<struct opence_unit_datum*>(buffer), datum->unit);
				TranslateBiped(*reinterpret_cast<struct opence_biped_datum*>(buffer), datum->biped);
			}
			break;

		case Yelo::Enums::_object_type_vehicle:
			{
				const Yelo::Objects::s_unit_datum* datum = reinterpret_cast<const Yelo::Objects::s_unit_datum*>(source);
				TranslateObject(*reinterpret_cast<struct opence_object_datum*>(buffer), datum->object);
				TranslateUnit(*reinterpret_cast<struct opence_unit_datum*>(buffer), datum->unit);
			}
			break;

		case Yelo::Enums::_object_type_weapon:
			{
				const Yelo::Objects::s_weapon_datum* datum = reinterpret_cast<const Yelo::Objects::s_weapon_datum*>(source);
				TranslateObject(*reinterpret_cast<struct opence_object_datum*>(buffer), datum->object);
				TranslateItem(*reinterpret_cast<struct opence_item_datum*>(buffer), datum->item);
				TranslateWeapon(*reinterpret_cast<struct opence_weapon_datum*>(buffer), datum->weapon);
			}
			break;

		case Yelo::Enums::_object_type_equipment:
		case Yelo::Enums::_object_type_garbage:
			{
				const Yelo::Objects::s_item_datum* datum = reinterpret_cast<const Yelo::Objects::s_item_datum*>(source);
				TranslateObject(*reinterpret_cast<struct opence_object_datum*>(buffer), datum->object);
				TranslateItem(*reinterpret_cast<struct opence_item_datum*>(buffer), datum->item);
			}
			break;

		default:
			TranslateObject(*reinterpret_cast<struct opence_object_datum*>(buffer), *source);
			break;
		}

		/* "This object is connected to the map" (a weapon lying on the
		   ground, scenery, ...) is what the bots use to tell the things
		   they can pick up from the ones in a unit's hands
		   (bots.c: bots_find_item). CE 1.10 keeps that state in the
		   object's header flags, and sets and clears it together with
		   the object's own flag, so the header's flag is copied over
		   when the object's own flag is not set: otherwise the bots
		   never see a weapon lying on the floor. */
		auto* object = reinterpret_cast<struct opence_object_datum*>(buffer);
		if((header.flags & Yelo::Flags::_object_header_connected_to_map_bit) != 0)
			object->flags |= k_opence_object_connected_to_map_bit;

		return buffer;
	}

	void TranslatePlayer(struct opence_player_datum& target, const Yelo::Players::s_player_datum& source)
	{
		std::memset(&target, 0, sizeof(target));

		target.identifier = source.GetHeader();
		target.local_player_index = source.local_player_index;
		std::memcpy(target.name, source.display_name, sizeof(target.name));
		target.team_index = source.team_index;
		target.action_object_index = source.nearest_object_action_result.action_object_index.index;
		target.action_result = source.nearest_object_action_result.action_result;
		target.unit_index = source.slave_unit_index.index;
		target.dead_unit_index = source.last_slave_unit_index.index;
		target.cluster_index = source.cluster_index;

		std::memcpy(target.network_player_name, source.network_player.name, sizeof(target.network_player_name));
		target.network_player_primary_color = source.network_player.primary_color_index;
		target.network_player_icon = source.network_player.icon_index;
		target.network_player_machine_index = source.network_player.machine_index;
		target.network_player_controller_index = source.network_player.controller_index;
		target.network_player_team_index = source.network_player.team_index;
		target.network_player_list_index = source.network_player.player_list_index;

		/* CE 1.10's statistics start at 0x90, OpenCE's at 0x8C: only the
		   two fields the bots read are translated */
		target.statistics.kills[0] = source.player_score.kills[0];
		target.statistics.deaths = source.deaths;
	}
}

namespace
{
	/* ------------------------------------------------------------------ */
	/* the map's scenario, as the three blocks the bots read               */
	/*                                                                     */
	/* OpenCE's scenario is 0x5B0 bytes, with the starting locations at     */
	/* 0x354, the netgame flags at 0x378 and the netgame equipment at       */
	/* 0x384. Only those blocks are filled: everything else is padding.    */
	/* ------------------------------------------------------------------ */

	const int k_scenario_size = 0x5B0;
	const int k_scenario_players_offset = 0x354;
	const int k_scenario_flags_offset = 0x378;
	const int k_scenario_equipment_offset = 0x384;
	const int k_starting_location_size = 0x34;
	const int k_netgame_flag_size = 0x94;
	const int k_netgame_equipment_size = 0x90;
	const int k_netgame_equipment_position_offset = 0x40;

	struct s_tag_block_mirror
	{
		long count;
		void* address;
		void* definition;
	};

	Yelo::byte g_scenario[k_scenario_size];
	std::vector<Yelo::byte> g_scenario_players;
	std::vector<Yelo::byte> g_scenario_flags;
	std::vector<Yelo::byte> g_scenario_equipment;

	void SetScenarioBlock(int offset, void* address, long count)
	{
		auto* block = reinterpret_cast<s_tag_block_mirror*>(g_scenario + offset);
		block->count = count;
		block->address = address;
		block->definition = nullptr;	/* the inline fast path then indexes address directly */
	}

	void CopyPoint(float* target, const Yelo::real_point3d& source)
	{
		target[0] = source.x;
		target[1] = source.y;
		target[2] = source.z;
	}
}

extern "C"
{
	void* __stdcall global_scenario_get(void)
	{
		BeginTick();

		const Yelo::TagGroups::scenario* source = Yelo::Scenario::Scenario();
		if(!source)
			return nullptr;

		std::memset(g_scenario, 0, sizeof(g_scenario));

		const long player_count = source->player_starting_locations.Count;
		g_scenario_players.assign(player_count * k_starting_location_size, 0);
		for(long index = 0; index < player_count; index++)
		{
			CopyPoint(reinterpret_cast<float*>(&g_scenario_players[index * k_starting_location_size]),
				source->player_starting_locations[index].position);
		}
		SetScenarioBlock(k_scenario_players_offset,
			g_scenario_players.empty() ? nullptr : &g_scenario_players[0], player_count);

		const long flag_count = source->netgame_flags.Count;
		g_scenario_flags.assign(flag_count * k_netgame_flag_size, 0);
		for(long index = 0; index < flag_count; index++)
		{
			CopyPoint(reinterpret_cast<float*>(&g_scenario_flags[index * k_netgame_flag_size]),
				source->netgame_flags[index].position);
		}
		SetScenarioBlock(k_scenario_flags_offset,
			g_scenario_flags.empty() ? nullptr : &g_scenario_flags[0], flag_count);

		const long equipment_count = source->netgame_equipment.Count;
		g_scenario_equipment.assign(equipment_count * k_netgame_equipment_size, 0);
		for(long index = 0; index < equipment_count; index++)
		{
			CopyPoint(reinterpret_cast<float*>(&g_scenario_equipment[index * k_netgame_equipment_size +
				k_netgame_equipment_position_offset]), source->netgame_equipment[index].position);
		}
		SetScenarioBlock(k_scenario_equipment_offset,
			g_scenario_equipment.empty() ? nullptr : &g_scenario_equipment[0], equipment_count);

		return g_scenario;
	}

	void* __stdcall datum_get(void* data, long index)
	{
		BeginTick();

		auto* descriptor = static_cast<s_player_data_descriptor*>(data);
		const long absolute_index = AbsoluteIndex(index);
		if(!descriptor || !descriptor->base || absolute_index < 0)
			return nullptr;

		/* the synthetic campaign-AI players live past the real player
		   array: their indices are descriptor->maximum_count + n */
		if(absolute_index >= descriptor->maximum_count)
		{
			const long ai_index = absolute_index - descriptor->maximum_count;
			if(ai_index >= 0 && ai_index < static_cast<long>(g_ai_players.size()))
				return &g_ai_players[ai_index];
			return nullptr;
		}

		auto* raw = static_cast<Yelo::byte*>(descriptor->base) + absolute_index * descriptor->size;
		auto* base = reinterpret_cast<Yelo::Memory::s_datum_base*>(raw);
		if(!base->GetHeader())
			return nullptr;

		/* a bot may hand out a bare absolute index, so only check the salt
		   of a handle that actually carries one.

		   BlamLib's datum header is an int16 salt (memory/datum_index.hpp),
		   so a header with the top bit set reads back negative. Comparing
		   the 16 bits is the only correct test: comparing the sign-extended
		   value made every datum whose salt is >= 0x8000 unreachable, which
		   stopped the player iterator at the first such player and left the
		   bots without actions. */
		const unsigned short salt = DatumSalt(index);
		const unsigned short header = static_cast<unsigned short>(base->GetHeader());
		if(salt != 0 && salt != header)
			return nullptr;

		TranslatePlayer(g_players[absolute_index], *reinterpret_cast<Yelo::Players::s_player_datum*>(raw));
		return &g_players[absolute_index];
	}

	void* __stdcall datum_try_and_get(void* data, long index)
	{
		return datum_get(data, index);
	}

	void __stdcall data_iterator_new(void* iterator, void* data)
	{
		BeginTick();

		auto* target = static_cast<struct opence_data_iterator*>(iterator);
		if(!target)
			return;

		target->data = data;
		target->signature = reinterpret_cast<unsigned long>(data) ^ 0x69746572UL;	/* 'iter' */
		target->absolute_index = 0;
		target->datum_index = -1;
	}

	void* __stdcall data_iterator_next(void* iterator)
	{
		BeginTick();

		auto* state = static_cast<struct opence_data_iterator*>(iterator);
		if(!state || !state->data ||
			state->signature != (reinterpret_cast<unsigned long>(state->data) ^ 0x69746572UL))
		{
			return nullptr;
		}

		auto* descriptor = static_cast<s_player_data_descriptor*>(state->data);
		auto* raw = static_cast<Yelo::byte*>(descriptor->base);
		while(state->absolute_index < descriptor->count)
		{
			const long absolute_index = state->absolute_index++;
			auto* base = reinterpret_cast<Yelo::Memory::s_datum_base*>(raw + absolute_index * descriptor->size);
			if(!base->GetHeader())
				continue;

			state->datum_index = MakeDatumIndex(absolute_index, base->GetHeader());
			return datum_get(descriptor, state->datum_index);
		}

		/* after the real players, the campaign AI (synthetic player
		   mirrors) is handed to the bots as additional enemy datums */
		{
			const long ai_base = descriptor->maximum_count;
			const long ai_total = static_cast<long>(g_ai_players.size());

			if(state->absolute_index < ai_base)
				state->absolute_index = ai_base;

			if(state->absolute_index < ai_base + ai_total)
			{
				const long absolute_index = state->absolute_index++;
				state->datum_index = MakeDatumIndex(absolute_index, 0);
				return &g_ai_players[absolute_index - ai_base];
			}
		}

		return nullptr;
	}

	void* __stdcall object_get_and_verify_type(long index, unsigned long type)
	{
		BeginTick();

		const long absolute_index = AbsoluteIndex(index);
		auto& headers = Yelo::Objects::ObjectHeader();
		if(absolute_index < 0 || absolute_index >= headers.Header.max_datum)
			return nullptr;

		auto& header = headers.Datums()[absolute_index];
		if(!header.GetHeader() || (type & (1UL << header.object_type)) == 0)
			return nullptr;

		/* the header is an int16 salt: compare the 16 bits, not the
		   sign-extended value (see datum_get) */
		const unsigned short salt = DatumSalt(index);
		const unsigned short datum_header = static_cast<unsigned short>(header.GetHeader());
		if(salt != 0 && salt != datum_header)
			return nullptr;

		return TranslateObjectDatum(absolute_index, header);
	}

	void* __stdcall object_try_and_get_and_verify_type(long index, unsigned long type)
	{
		return object_get_and_verify_type(index, type);
	}

	void __stdcall object_iterator_new(void* iterator, unsigned long mask, unsigned char flags)
	{
		BeginTick();

		auto* target = static_cast<struct opence_object_iterator*>(iterator);
		if(!target)
			return;

		target->signature = k_object_iterator_signature;
		target->type_flags = mask;
		target->flags = flags;
		target->absolute_index = 0;
		target->index = -1;
	}

	void* __stdcall object_iterator_next(void* iterator)
	{
		BeginTick();

		auto* state = static_cast<struct opence_object_iterator*>(iterator);
		if(!state || state->signature != k_object_iterator_signature)
			return nullptr;

		auto& headers = Yelo::Objects::ObjectHeader();
		const long maximum = headers.Header.max_datum;
		while(state->absolute_index < maximum)
		{
			const long absolute_index = state->absolute_index++;
			auto& header = headers.Datums()[absolute_index];
			if(!header.GetHeader())
				continue;
			if((state->flags & header.flags) != state->flags)
				continue;
			if((state->type_flags & (1UL << header.object_type)) == 0)
				continue;

			state->index = MakeDatumIndex(absolute_index, header.GetHeader());
			return TranslateObjectDatum(absolute_index, header);
		}

		return nullptr;
	}

	void __stdcall unit_get_head_position(long unit_index, void* point)
	{
		BeginTick();

		auto* result = static_cast<float*>(point);
		if(!result)
			return;

		/* The bots use the eye for sight and aim tests. CE 1.10 has no head
		   marker accessor, so the head is taken from the unit's live
		   bounding sphere: its top is the head's height (and it shrinks
		   with the biped when it crouches). The old fixed 0.55 units put
		   the eye at the chest, which made the rays the bots cast hit the
		   ground and their aim miss the enemy's head. */
		void* datum = object_get_and_verify_type(unit_index, Yelo::Enums::_object_type_mask_unit);
		if(!datum)
			return;

		auto* object = static_cast<struct opence_object_datum*>(datum);
		const float center_height = object->bounding_sphere_center[2] - object->position[2];
		const float head_height = center_height + object->bounding_sphere_radius * 0.75f;

		result[0] = object->position[0];
		result[1] = object->position[1];
		result[2] = object->position[2] + (head_height > 0.1f ? head_height : 1.5f);
	}

	float __stdcall device_get_position(long index)
	{
		BeginTick();

		const long absolute_index = AbsoluteIndex(index);
		auto& headers = Yelo::Objects::ObjectHeader();
		if(absolute_index < 0 || absolute_index >= headers.Header.max_datum)
			return 0.0f;

		auto& header = headers.Datums()[absolute_index];
		if(!header.GetHeader() || (header.flags & Yelo::Flags::_object_header_connected_to_map_bit) == 0)
			return 0.0f;

		if(!header.address)
			return 0.0f;

		/* header.address is the whole object datum; the device section
		   begins at 0x1F4 (k_object_size_object) */
		const Yelo::Objects::s_device_data* device = reinterpret_cast<const Yelo::Objects::s_device_data*>(
			reinterpret_cast<const Yelo::byte*>(header.address) + 0x1F4);
		return device->position.value;
	}
}

/*
 * Diagnostic boundary for the module's trace: the player mirror bots.c
 * reads, refreshed from the live CE 1.10 datum. The trace uses it to record
 * exactly what the bots see for a player (the unit they think it controls,
 * its local player index and its machine) instead of inferring it from the
 * engine's data, which is what catches a mirror that makes the bots treat
 * the human as one of them. Read-only: the engine is never written here.
 */
extern "C" const struct opence_player_datum* __stdcall opence_bots_player_mirror(long absolute_index)
{
	BeginTick();

	if(!g_player_data.base || absolute_index < 0 || absolute_index >= g_player_data.maximum_count)
		return nullptr;

	auto* raw = static_cast<Yelo::byte*>(g_player_data.base) + absolute_index * g_player_data.size;
	auto* base = reinterpret_cast<Yelo::Memory::s_datum_base*>(raw);
	if(!base->GetHeader())
		return nullptr;

	TranslatePlayer(g_players[absolute_index], *reinterpret_cast<Yelo::Players::s_player_datum*>(raw));
	return &g_players[absolute_index];
}
