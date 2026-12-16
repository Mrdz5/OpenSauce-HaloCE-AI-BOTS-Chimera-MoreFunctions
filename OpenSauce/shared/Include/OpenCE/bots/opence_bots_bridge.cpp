/*
 * OpenCE bots -> OpenSauce bridge.
 *
 * The vendored OpenCE bot sources (bots.c) are written against OpenCE's own
 * engine. This file is the only place where the two models meet: it
 * implements, with OpenSauce's own API, the surface that bots.c expects from
 * an engine.
 *
 * Two kinds of functions live here:
 *
 *  - LIVE: bound to the real OpenSauce/BlamLib API. Everything that does not
 *    depend on the runtime datum layout is bound: the configuration, the log,
 *    the game time, the game state, the teams, the local game test, the tag
 *    names and the collision queries (translated field by field, never by a
 *    raw copy).
 *
 *  - The runtime datums (objects, units, players, iterators, head
 *    position, devices, scenario) and the tag definitions: those live in
 *    opence_bots_runtime.cpp and opence_bots_tags.cpp, which read CE 1.10's
 *    live data and fill OpenCE-layout mirrors field by field (the vendored
 *    headers are never ported, and no CE pointer is cast to an OpenCE one).
 *
 * Everything the bots read from the game is therefore either translated
 * explicitly or absent: the bots can never corrupt the game's memory.
 */
#include "Common/Precompile.hpp"

#include <blamlib/Halo1/game/game_allegiance.hpp>
#include <blamlib/Halo1/game/game_time.hpp>
#include <blamlib/Halo1/main/console.hpp>
#include <blamlib/Halo1/main/main.hpp>
#include <blamlib/Halo1/objects/damage.hpp>
#include <blamlib/Halo1/objects/objects.hpp>
#include <blamlib/Halo1/units/unit_control.hpp>
#include <blamlib/Halo1/units/unit_structures.hpp>
#include <blamlib/Halo1/physics/collision_bsp.hpp>
#include <blamlib/Halo1/physics/collision_models.hpp>
#include <blamlib/tag_files/tag_groups_base.hpp>

#include "Game/GameEngine.hpp"

#include "OpenCE/bots/opence_bots_movement.hpp"
#include "OpenCE/bots/opence_bots_settings.hpp"
#include "OpenCE/bots/opence_bots_types.h"

#include <cmath>
#include <float.h>

/*
 * BlamLib's collisions.hpp names a type that does not exist: the collision
 * surface's result is s_collision_surface_result. The header is included
 * nowhere else in the tree, so the mistake was never compiled. BlamLib is
 * left untouched and the missing name is provided here, so that the engine's
 * collision result can be used as it is: its layout is Halo CE 1.10's, the
 * one the mirror in opence_bots_types.h reproduces field for field.
 */
namespace Yelo
{
	namespace Physics
	{
		typedef s_collision_surface_result s_collision_bsp_test_surface_result;
	};
};

#include <blamlib/Halo1/physics/collisions.hpp>

/* the engine's player data array, as OpenCE's players.h declares it */
extern "C" void* player_data = nullptr;

extern "C"
{
	/* ------------------------------------------------------------------ */
	/* cseries: the C runtime                                             */
	/* ------------------------------------------------------------------ */

	void* __stdcall csmemset(void* destination, int value, size_t count)
	{
		return std::memset(destination, value, count);
	}

	void* __stdcall csmemcpy(void* destination, const void* source, size_t count)
	{
		return std::memcpy(destination, source, count);
	}

	long __stdcall csstrcmp(const char* left, const char* right)
	{
		return static_cast<long>(std::strcmp(left, right));
	}

	/* cseries.h: debug_malloc(unsigned int size, boolean clear, const char *file, long line) */
	void* __stdcall debug_malloc(unsigned int size, unsigned char clear, const char* file, long line)
	{
		(void)file; (void)line;

		void* memory = std::malloc(size);
		if(clear && memory)
			std::memset(memory, 0, size);

		return memory;
	}

	void __stdcall debug_free(void* address, const char* file, long line)
	{
		(void)file; (void)line;
		std::free(address);
	}

	/* ------------------------------------------------------------------ */
	/* the port layer: configuration and logging                          */
	/* ------------------------------------------------------------------ */

	const char* __stdcall config_string(const char* name)
	{
		return Yelo::OpenCE::Bots::GetConfigString(name);
	}

	long __stdcall config_integer(const char* name)
	{
		return Yelo::OpenCE::Bots::GetConfigInteger(name);
	}

	/* variadic: the C calling convention, whatever the project's default is
	   (a variadic function is never decorated as stdcall, so the name and
	   the stack cleanup match the one bots.c calls) */
	void __cdecl platform_log(const char* format, ...)
	{
		char buffer[2048];
		va_list arguments;

		va_start(arguments, format);
		_vsnprintf_s(buffer, sizeof(buffer), _TRUNCATE, format, arguments);
		va_end(arguments);

		Yelo::blam::console_printf(false, "%s", buffer);
	}

	/* ------------------------------------------------------------------ */
	/* the game state                                                     */
	/* ------------------------------------------------------------------ */

	long __stdcall game_time_get(void)
	{
		return Yelo::blam::game_time_get();
	}

	unsigned char __stdcall game_engine_running(void)
	{
		return Yelo::blam::game_in_progress() ? 1 : 0;
	}

	unsigned char __stdcall game_engine_has_teams(void)
	{
		const Yelo::GameEngine::s_game_variant* variant = Yelo::GameEngine::GlobalVariant();

		return (variant && variant->universal_variant.teams) ? 1 : 0;
	}

	/* a local game (campaign or split screen) is the only kind the bots
	   are allowed to be in: no other machine ever sees them */
	unsigned char __stdcall network_game_is_splitscreen_local(void)
	{
		/* local campaign or a listen server hosted by this process */
		return (Yelo::GameState::IsLocal() || Yelo::GameState::IsServer()) ? 1 : 0;
	}

	long __stdcall network_game_get_random_seed(void)
	{
		return Yelo::OpenCE::Bots::GetGameSeed();
	}

	/* ------------------------------------------------------------------ */
	/* the collision queries                                               */
	/*                                                                     */
	/* CE 1.10's collision result and OpenCE's have the same layout, but  */
	/* their fields are translated one by one: nothing is copied wholesale */
	/* out of one engine's structure into another's. The two fields that   */
	/* differ in meaning are the region and the node indices (the engine  */
	/* stores them the other way round) and the object index (the engine  */
	/* hands out a salted handle, OpenCE an absolute index).              */
	/* ------------------------------------------------------------------ */

	static short TranslateCollisionType(Yelo::Enums::collision_result type)
	{
		switch(type)
		{
		case Yelo::Enums::_collision_result_water:
			return _opence_collision_result_media;
		case Yelo::Enums::_collision_result_bsp:
			return _opence_collision_result_structure;
		case Yelo::Enums::_collision_result_object:
			return _opence_collision_result_object;
		default:
			break;
		}

		/* the engine's second type is not used; the bots only ever look for
		   the structure and the object types */
		return _opence_collision_result_mesh;
	}

	unsigned char __stdcall collision_test_vector(unsigned long flags, const float* point, const float* vector,
		long ignore_object_index, struct opence_collision_result* collision)
	{
		if(!collision || !point || !vector)
			return 0;

		/* CE 1.10 has 23 collision flags (0 to 22); OpenCE adds one more
		   (the players' bipeds), which the engine would read as a flag it
		   does not know */
		static const unsigned long k_ce_collision_flags = 0x007FFFFFUL;
		flags &= k_ce_collision_flags;

		Yelo::Physics::s_collision_result result;
		std::memset(&result, 0, sizeof(result));

		Yelo::real_point3d location;
		location.x = point[0];
		location.y = point[1];
		location.z = point[2];

		Yelo::real_vector3d direction;
		direction.i = vector[0];
		direction.j = vector[1];
		direction.k = vector[2];

		Yelo::datum_index ignored = Yelo::datum_index::null;
		if(ignore_object_index != -1)
		{
			/* The engine compares the whole handle (the index and the salt),
			   so the ignored object must be handed over with the salt of
			   its live header: with a salt of zero the engine never
			   recognises it, and the bot's own unit (or whatever it wants
			   to ignore) blocks the ray it casts: its line of sight always
			   fails and it never sees an enemy. */
			const long absolute_index = ignore_object_index & 0xFFFF;
			auto& headers = Yelo::Objects::ObjectHeader();
			if(absolute_index >= 0 && absolute_index < headers.Header.max_datum)
			{
				auto& header = headers.Datums()[absolute_index];
				if(header.GetHeader())
				{
					ignored = Yelo::datum_index::Create(
						static_cast<Yelo::datum_index::index_t>(absolute_index),
						static_cast<Yelo::datum_index::salt_t>(header.GetHeader()));
				}
			}
		}

		if(!Yelo::blam::collision_test_vector(flags, location, direction, ignored, result))
			return 0;

		collision->type = TranslateCollisionType(result.type);
		collision->start_leaf_index = result.leaves.first_leaf_index;
		collision->start_cluster_index = result.leaves.count;
		collision->start_bonus = 0;
		collision->leaf_index = result.location.leaf_index;
		collision->cluster_index = result.location.cluster_index;
		collision->bonus = 0;

		/* the distance along the ray: the field is unnamed in BlamLib's
		   structure, so it is read at its documented offset */
		std::memcpy(&collision->t, reinterpret_cast<const Yelo::byte*>(&result) + 0x14, sizeof(collision->t));

		collision->point[0] = result.point.x;
		collision->point[1] = result.point.y;
		collision->point[2] = result.point.z;
		collision->plane[0] = result.plane.i;
		collision->plane[1] = result.plane.j;
		collision->plane[2] = result.plane.k;
		collision->plane[3] = result.plane.d;
		collision->material_type = static_cast<short>(result.material_type);
		collision->material_type_pad = 0;

		/* the engine's handle: its index is the object's absolute index */
		collision->object_index = static_cast<long>(static_cast<unsigned short>(result.object_index.index));

		/* the engine stores the node index before the region index */
		collision->region_index = result.model_test.region_index;
		collision->node_index = result.model_test.node_index;
		collision->bsp_index = result.model_test.collision_bsp_index;
		collision->pad_42 = 0;

		collision->surface_index = result.surface.index;
		collision->plane_designator = result.surface.plane_index;
		collision->flags = static_cast<unsigned char>(result.surface.flags);
		collision->breakable_surface_index = static_cast<unsigned char>(result.surface.breakable_surface_index);
		collision->material_index = result.surface.material_index;

		return 1;
	}

	/* §147: structure raycast with the hit point and surface normal, for
	   the walkable-ground checks (0xC2AD = structure/mesh flags). */
	unsigned char __stdcall opence_bots_raycast_surface(const float* from, const float* to,
	                                                    float* out_point, float* out_normal)
	{
		if(!from || !to)
			return 0;
		const float delta[3] = { to[0] - from[0], to[1] - from[1], to[2] - from[2] };
		struct opence_collision_result collision = {};
		/* §149: solid geometry only (structure + objects); never portals,
		   triggers or media, which gave false "no ground" in interiors */
		if(!collision_test_vector(0x00000003UL, from, delta, -1, &collision))
			return 0;
		/* only the structure counts as ground (not a biped/vehicle body) */
		if(collision.type != 0 /* _opence_collision_result_mesh */ &&
		   collision.type != 1 /* _opence_collision_result_object */)
			return 0;
		if(out_point)
		{
			out_point[0] = collision.point[0];
			out_point[1] = collision.point[1];
			out_point[2] = collision.point[2];
		}
		if(out_normal)
		{
			out_normal[0] = collision.plane[0];
			out_normal[1] = collision.plane[1];
			out_normal[2] = collision.plane[2];
		}
		return 1;
	}

	/* ------------------------------------------------------------------ */
	/* The runtime datums (objects, units, players, their iterators, the   */
	/* head position, the devices and the map's scenario) are implemented */
	/* in opence_bots_runtime.cpp: it reads CE 1.10's live data and fills  */
	/* OpenCE-layout mirrors field by field. Only the tag definitions are */
	/* still pending (below).                                            */
	/* ------------------------------------------------------------------ */

	/* ------------------------------------------------------------------ */
	/* campaign: the level's AI                                            */
	/*                                                                     */
	/* bots.c only looks for enemies among the players' datums, and a     */
	/* campaign level's Covenant and Flood are AI-controlled bipeds, not  */
	/* players, so without this the bots would never see them. The engine */
	/* table is walked and every alive, non-player biped unit whose team  */
	/* the engine itself considers an enemy of [team_index] is handed    */
	/* back; opence_bots_runtime turns each one into a synthetic player   */
	/* mirror that the bots' target scan can read like any other enemy.   */
	/* ------------------------------------------------------------------ */

	/* whether the straight segment from->to is clear: Halo's
	   collision_test_vector takes the DISPLACEMENT (to - from) as its third
	   argument and returns true when something is hit, so a clear segment is
	   simply !collision_test_vector(...). [accept_object_index] (a live
	   object's absolute index) is the target itself: a hit on it is the
	   shot reaching the enemy, not a wall. */
	unsigned char __stdcall opence_bots_segment_clear(const float* from,
		const float* to, long ignore_object_index, long accept_object_index,
		long accept_object_index2)
	{
		if(!from || !to)
			return 0;

		/* never call the engine collision code outside a running game or
		   with a non-finite / degenerate segment (crash 0x509691 was a read
		   of [eax+14h] with a bad object/segment state) */
		if(!Yelo::blam::game_in_progress())
			return 0;
		if(!_finite(from[0]) || !_finite(from[1]) || !_finite(from[2]) ||
			!_finite(to[0]) || !_finite(to[1]) || !_finite(to[2]))
			return 0;

		float delta[3] = { to[0] - from[0], to[1] - from[1], to[2] - from[2] };
		const float length = std::sqrt(delta[0]*delta[0] +
			delta[1]*delta[1] + delta[2]*delta[2]);

		if(length < 0.05f || length > 250.0f)
			return 0;

		const float point[3] = { from[0], from[1], from[2] };
		struct opence_collision_result collision = {};

		/* OpenCE's _collision_test_for_line_of_sight_flags (0xC2AD):
		   front/back facing, structure, media, objects and the objects'
		   biped/vehicle/scenery/machine types. An ally standing in the
		   line blocks it exactly like a wall. */
		if(!collision_test_vector(0x000000C2ADUL, point, delta,
			ignore_object_index, &collision))
			return 1;

		if(accept_object_index >= 0 &&
			static_cast<long>(collision.object_index) == accept_object_index)
			return 1;
		/* a mounted enemy is hit through its vehicle */
		if(accept_object_index2 >= 0 &&
			static_cast<long>(collision.object_index) == accept_object_index2)
			return 1;

		return 0;
	}

	long __stdcall opence_bots_collect_hostiles(long team_index,
		long* unit_indices, long* team_indices, long maximum_count)
	{
		if(!unit_indices || maximum_count <= 0)
			return 0;

		auto& headers = Yelo::Objects::ObjectHeader();
		long count = 0;

		for(long index = 0;
			index < headers.Header.max_datum && count < maximum_count;
			index++)
		{
			auto& header = headers.Datums()[index];
			if(!header.GetHeader() || !header.address)
				continue;
			if(header.object_type != Yelo::Enums::_object_type_biped &&
				header.object_type != Yelo::Enums::_object_type_vehicle)
				continue;

			auto* unit = reinterpret_cast<Yelo::Objects::s_unit_datum*>(header.address);
			if(!unit)
				continue;
			/* a corpse (Flood dying included) is not a target */
			if(unit->object.damage.health <= 0.0f)
				continue;
			if(unit->object.damage.flags &
				(1UL << Yelo::Flags::_object_damage_flag_destroyed_object))
				continue;
			/* a player or bot drives its unit through a player datum, which
			   is already in the bots' own player iteration */
			if(!unit->unit.controlling_player_index.IsNull())
				continue;

			const long unit_team = static_cast<long>(unit->object.owner_team);
			if(!Yelo::blam::game_team_is_enemy(team_index, unit_team))
				continue;

			/* an empty parked Ghost/Banshee has an enemy owner_team too:
			   only fire at a vehicle that carries a live enemy biped */
			if(header.object_type == Yelo::Enums::_object_type_vehicle)
			{
				bool has_enemy_occupant = false;

				for(long other = 0; other < headers.Header.max_datum &&
					!has_enemy_occupant; other++)
				{
					auto& other_header = headers.Datums()[other];
					if(!other_header.GetHeader() || !other_header.address)
						continue;
					if(other_header.object_type != Yelo::Enums::_object_type_biped)
						continue;

					auto* occupant = reinterpret_cast<Yelo::Objects::s_unit_datum*>(
						other_header.address);
					if(!occupant || occupant->object.parent_object_index.index != index)
						continue;
					if(occupant->object.damage.health <= 0.0f ||
						(occupant->object.damage.flags &
							(1UL << Yelo::Flags::_object_damage_flag_destroyed_object)))
						continue;
					if(Yelo::blam::game_team_is_enemy(team_index,
						static_cast<long>(occupant->object.owner_team)))
					{
						has_enemy_occupant = true;
						break;
					}
				}

				if(!has_enemy_occupant)
					continue;
			}

			unit_indices[count] = index;
			if(team_indices)
				team_indices[count] = unit_team;
			count++;
		}

		return count;
	}

	/* the tag names are a string: no layout involved, so they are live */
	char* __stdcall tag_get_name(long index)
	{
		const Yelo::cstring name = Yelo::blam::tag_get_name(Yelo::datum_index::Create(
			static_cast<Yelo::datum_index::index_t>(index), static_cast<Yelo::datum_index::salt_t>(0)));
		return name ? const_cast<char*>(name) : const_cast<char*>("");
	}

	/* The tag definitions (weapons, projectiles, objects, machines, units)
	   and the tag block indexing are implemented in opence_bots_tags.cpp:
	   the bots receive our own buffers, with only the fields they read
	   filled from the live tags. */

	/* ------------------------------------------------------------------ */
	/* the pathfinding                                                    */
	/*                                                                     */
	/* The pathfinding is not stubbed here: it is the native pathfinder   */
	/* over Halo CE 1.10's collision BSP (opence_bots_pathfinder.cpp),    */
	/* with OpenCE's own path API answered on top of it                  */
	/* (opence_bots_path_api.c). CE 1.10's maps carry no pathfinding      */
	/* surfaces, so the walkability of every collision surface is worked  */
	/* out from the BSP's planes and kept in the pathfinding surfaces the */
	/* bots' code reads.                                                  */
	/* ------------------------------------------------------------------ */
};

/* ------------------------------------------------------------------ */
/* Fase 4, hito 4D: the footwork of a fight                            */
/*                                                                     */
/* A fighting bot strafes: its lateral throttle (throttle j) flips      */
/* every 25..45 ticks, and every couple of seconds it jumps. These are  */
/* returns, never writes: the module puts them in the control data it   */
/* injects, so the engine moves the bot as it moves a player that holds */
/* those keys.                                                          */
/* ------------------------------------------------------------------ */
namespace Yelo
{
	namespace OpenCE
	{
		namespace Bots
		{
			namespace Movement
			{
				/* the most bot slots the state holds (the module's limit) */
				static const long k_maximum_slots = 32;
				/* the strafe flips between these ticks (the port's recruit
				   values, 1..2 seconds) */
				static const long k_flip_min_ticks = 25;
				static const long k_flip_max_ticks = 45;
				/* a tactical jump every 2..3 seconds while strafing */
				static const long k_jump_min_ticks = 60;
				static const long k_jump_max_ticks = 90;

				struct s_state
				{
					float direction;
					long next_flip_tick;
					long next_jump_tick;
				};

				static s_state g_state[k_maximum_slots];

				/* the strafe is not a metronome: each burst lives 18..60
				   ticks, a quarter of the time it holds still, and its
				   amplitude follows the skill */
				static float StrafeAmplitude()
				{
					const auto& skill = c_settings_bots::Instance().Get().m_skill.GetConst();

					if(skill == "easy")	return 0.35f;
					if(skill == "heroic")	return 0.75f;
					if(skill == "legendary")return 0.90f;
					return 0.55f;	/* normal */
				}

				void Reset()
				{
					for(long index = 0; index < k_maximum_slots; index++)
					{
						g_state[index].direction = 0.0f;
						g_state[index].next_flip_tick = -1;
						g_state[index].next_jump_tick = -1;
					}
				}

				static s_state* StateFor(long bot_slot)
				{
					if(bot_slot < 0 || bot_slot >= k_maximum_slots)
						return NULL;
					return &g_state[bot_slot];
				}

				float StrafeThrottle(long bot_slot, long now_tick, int in_combat)
				{
					s_state* state = StateFor(bot_slot);

					if(!state || !in_combat)
						return 0.0f;

					if(state->direction == 0.0f || now_tick >= state->next_flip_tick)
					{
						/* 25% of the bursts hold still (steady aim), the rest
						   alternate side, each with its own length */
						const unsigned long phase = static_cast<unsigned long>(
							(now_tick + bot_slot * 37L) % 100L);

						if(phase < 25UL)
							state->direction = 0.0f;
						else
							state->direction = state->direction > 0.0f ? -1.0f : 1.0f;

						state->next_flip_tick = now_tick + 18L +
							(now_tick + bot_slot * 13L) % 43L;
					}

					return state->direction * StrafeAmplitude();
				}

				unsigned long ExtraControlFlags(long bot_slot, long now_tick, int in_combat)
				{
					s_state* state = StateFor(bot_slot);

					if(!state || !in_combat)
						return 0;

					if(state->next_jump_tick < 0 || now_tick >= state->next_jump_tick)
					{
						state->next_jump_tick = now_tick + k_jump_min_ticks +
							(now_tick + bot_slot * 11L) % (k_jump_max_ticks - k_jump_min_ticks + 1);

						/* this very tick: the jump */
						return 1UL << Yelo::Flags::_unit_control_jump_bit;
					}

					return 0;
				}
			};
		};
	};
};
