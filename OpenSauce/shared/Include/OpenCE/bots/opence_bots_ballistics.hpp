/*
 * OpenCE bots: ballistics + biped eye height (WEAPONS_AND_BIPEDS_OPENSAUCE_SPEC.md).
 * Header-only so it can be included without touching the build props.
 */
#ifndef OPENCE_BOTS_BALLISTICS_HPP
#define OPENCE_BOTS_BALLISTICS_HPP

#include <blamlib/Halo1/units/biped_definitions.hpp>
#include <blamlib/Halo1/items/weapon_definitions.hpp>
#include <blamlib/Halo1/items/projectile_definitions.hpp>
#include <blamlib/Halo1/units/unit_structures.hpp>
#include <blamlib/Halo1/objects/object_structures.hpp>
#include <cmath>
#include <cstring>

namespace Yelo
{
	namespace OpenCE
	{
		namespace Bots
		{
			namespace Ballistics
			{
				/* biped_get_sight_position: eyes = feet +
				   (1-crouch)*standing_camera_height + crouch*crouching_camera_height;
				   crouch is the runtime real at unit+0x50C. */
				inline float EyeHeight(const Objects::s_unit_datum* unit,
				                       datum_index biped_tag)
				{
					auto* definition = blam::tag_get<TagGroups::s_biped_definition>(biped_tag);
					if(!definition)
						return 0.65f;
					float crouch = 0.0f;
					if(unit)
					{
						const float raw = *reinterpret_cast<const float*>(
						    reinterpret_cast<const byte*>(unit) + 0x50C);
						if(raw >= 0.0f && raw <= 1.0f)
							crouch = raw;
					}
					return (1.0f - crouch) * definition->biped.standing_camera_height +
					       crouch * definition->biped.crouching_camera_height;
				}

				/* initial projectile speed of the weapon's first trigger */
				inline float ProjectileSpeed(const Objects::s_unit_datum* unit)
				{
					if(!unit)
						return 0.0f;
					const datum_index weapon = unit->unit.weapon_object_indices[0];
					if(weapon.IsNull())
						return 0.0f;
					auto* weapon_object = blam::object_get_and_verify_type<
					    Objects::s_weapon_datum>(weapon);
					if(!weapon_object)
						return 0.0f;
					auto* definition = blam::tag_get<TagGroups::s_weapon_definition>(
					    weapon_object->object.definition_index);
					if(!definition || definition->weapon.triggers.Count <= 0)
						return 0.0f;
					auto& trigger = definition->weapon.triggers[0];
					if(trigger.projectile.tag_index.IsNull())
						return 0.0f;
					auto* projectile = blam::tag_get<TagGroups::s_projectile_definition>(
					    trigger.projectile.tag_index);
					if(!projectile)
						return 0.0f;
					return projectile->projectile.initial_velocity;
				}

				/* §153: live weapon physics for the trigger */
				struct s_weapon_info
				{
					bool valid;
					bool explosive;
					bool overheated;
					float heat;
					float overheated_threshold;
					float heat_recovery_threshold;
					float charging_time;
					float rounds_per_second;
					float deviation;
				};

				inline bool GetWeaponInfo(const Objects::s_unit_datum* unit, s_weapon_info* info)
				{
					if(info)
						*info = s_weapon_info();
					if(!unit || !info)
						return false;
					const datum_index weapon = unit->unit.weapon_object_indices[0];
					if(weapon.IsNull())
						return false;
					auto* weapon_object = blam::object_get_and_verify_type<
					    Objects::s_weapon_datum>(weapon);
					if(!weapon_object)
						return false;
					auto* definition = blam::tag_get<TagGroups::s_weapon_definition>(
					    weapon_object->object.definition_index);
					if(!definition)
						return false;
					const byte* raw = reinterpret_cast<const byte*>(weapon_object);
					info->heat = *reinterpret_cast<const float*>(raw + 0x23C);
					info->overheated = (*reinterpret_cast<const uint32*>(raw + 0x22C) & 1) != 0;
					info->overheated_threshold = definition->weapon.overheated_threshold;
					info->heat_recovery_threshold = definition->weapon.heat_recovery_threshold;
					info->charging_time = 0.0f;
					info->rounds_per_second = 0.0f;
					info->deviation = 0.0f;
					if(definition->weapon.triggers.Count > 0)
					{
						auto& trigger = definition->weapon.triggers[0];
						info->charging_time = trigger.charging_time;
						info->rounds_per_second = trigger.rounds_per_second.upper;
						info->deviation = trigger.error_angle.upper;
					}
					const char* name = blam::tag_get_name(weapon_object->object.definition_index);
					info->explosive = name &&
					    (strstr(name, "rocket") || strstr(name, "fuel") || strstr(name, "flak"));
					info->valid = true;
					return true;
				}

				/* target leading: t = dist / v0 (clamp 1.5 s) */
				inline void LeadAim(const Objects::s_unit_datum* bot,
				                    const Objects::s_unit_datum* target,
				                    const float* eye, float* aim)
				{
					aim[0] = target->object.position.x;
					aim[1] = target->object.position.y;
					aim[2] = target->object.position.z;
					const float v0 = ProjectileSpeed(bot);
					if(v0 <= 1.0f)
						return;
					const float dx = aim[0] - eye[0];
					const float dy = aim[1] - eye[1];
					const float dz = aim[2] - eye[2];
					float t = std::sqrt(dx*dx + dy*dy + dz*dz) / v0;
					if(t > 1.5f)
						t = 1.5f;
					aim[0] += target->object.transitional_velocity.i * t;
					aim[1] += target->object.transitional_velocity.j * t;
					aim[2] += target->object.transitional_velocity.k * t;
				}
			};
		};
	};
};

#endif
