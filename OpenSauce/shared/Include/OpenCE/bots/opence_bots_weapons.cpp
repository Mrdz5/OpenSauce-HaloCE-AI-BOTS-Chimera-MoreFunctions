/*
 * OpenCE bots -> OpenSauce: the inventory layer (Fase 4, hito 4B).
 *
 * Reads a bot's live unit (its two weapon slots and their ammunition, its
 * grenades) and the map layer's live pickups (the weapons, grenades and
 * powerups the map spawns), weighs them the way the OpenCE port's bots do
 * (port/linux/game/bots.c, bots_weapon_value_compute) and answers where to
 * walk and when to press the engine's pickup.
 *
 * The pickup itself is the engine's own: a player standing on an item with
 * the control's _unit_control_action_bit examines it
 * (players.c, player_examine_nearby_objects) and takes it if
 * unit_approve_weapon_pickup allows it (never the same definition it
 * already carries). Walking onto an item picks it up without any bit when
 * a slot is free. The module only writes the control data, exactly as a
 * human player's input would.
 */
#include "Common/Precompile.hpp"

#include <blamlib/Halo1/game/game_time.hpp>
#include <blamlib/Halo1/items/weapon_structures.hpp>
#include <blamlib/Halo1/objects/object_structures.hpp>
#include <blamlib/Halo1/objects/objects.hpp>
#include <blamlib/Halo1/units/unit_structures.hpp>
#include <blamlib/Halo1/units/unit_control.hpp>
#include <blamlib/tag_files/tag_groups_base.hpp>

#include "OpenCE/bots/opence_bots_map.hpp"
#include "OpenCE/bots/opence_bots_weapons.hpp"

#include <math.h>
#include <string.h>

namespace Yelo
{
	namespace OpenCE
	{
		namespace Bots
		{
			namespace Weapons
			{
				/* how far a pickup is worth walking to (units) */
				static const float k_pickup_range = 35.0f;
				/* how near the bot must stand for the engine to examine it */
				static const float k_touch_range = 3.0f;
				/* the ticks the pickup bit stays pressed once at the item */
				static const long k_press_ticks = 3;
				/* the value of a weapon the port's bots default to */
				static const short k_default_value = 4;
				/* the most unit indices the press memory holds (the player
				   and object arrays are smaller than this) */
				static const long k_maximum_units = 1024;

				/* the game tick each unit's pickup bit was last pressed on
				   (-1 never), indexed by the unit's absolute index */
				static long g_press_tick[k_maximum_units];

				/* per-bot pickup cooldown: a weapon it failed to take for
				   75 ticks is skipped for 300 */
				static const int k_maximum_bot_slots = 16;
				static unsigned long g_attempt_weapon[k_maximum_bot_slots];
				static long g_attempt_start[k_maximum_bot_slots];
				static unsigned long g_cooldown_weapon[k_maximum_bot_slots];
				static long g_cooldown_until[k_maximum_bot_slots];

				void Reset()
				{
					for(long index = 0; index < k_maximum_units; index++)
						g_press_tick[index] = -1;

					for(int index = 0; index < k_maximum_bot_slots; index++)
					{
						g_attempt_weapon[index] = 0;
						g_attempt_start[index] = -1;
						g_cooldown_weapon[index] = 0;
						g_cooldown_until[index] = -1;
					}
				}

				/* ------------------------------------------------------------------ */
				/* the weapon values (the port's table, by the tag's name)             */
				/* ------------------------------------------------------------------ */

				static bool NameContains(const char* name, const char* substring)
				{
					return name && substring && strstr(name, substring) != NULL;
				}

				static short WeaponValue(unsigned long definition)
				{
					Yelo::datum_index tag_index;
					const char* name;

					if(definition == 0)
						return 0;

					tag_index = definition;
					name = Yelo::blam::tag_try_get_name(tag_index);
					if(!name)
						return k_default_value;

					if(NameContains(name, "rocket"))			return 9;
					if(NameContains(name, "sniper"))			return 8;
					if(NameContains(name, "shotgun"))			return 8;
					if(NameContains(name, "fuel rod"))			return 7;
					if(NameContains(name, "plasma_cannon"))		return 7;
					if(NameContains(name, "pistol"))			return 7;
					if(NameContains(name, "assault rifle"))		return 6;
					if(NameContains(name, "needler"))			return 5;
					if(NameContains(name, "plasma rifle"))		return 5;
					if(NameContains(name, "flamethrower"))		return 4;
					if(NameContains(name, "plasma pistol"))		return 3;
					if(NameContains(name, "flag") || NameContains(name, "ball") || NameContains(name, "skull"))
						return -1;

					return k_default_value;
				}

				/* ------------------------------------------------------------------ */
				/* the live objects                                                    */
				/* ------------------------------------------------------------------ */

				/* the live object of a handle, as the object table has it now
				   (null when the datum is gone or of another generation) */
				static const Yelo::Objects::s_object_data* ObjectData(unsigned long handle,
					long* out_type)
				{
					Yelo::datum_index object_index;
					auto& headers = Yelo::Objects::ObjectHeader();

					if(handle == 0)
						return NULL;

					object_index = handle;
					if(object_index.index < 0 || object_index.index >= headers.Header.max_datum)
						return NULL;

					{
						auto& header = headers.Datums()[object_index.index];

						if(!header.GetHeader())
							return NULL;
						if(static_cast<unsigned short>(header.GetHeader()) !=
							static_cast<unsigned short>(object_index.salt))
							return NULL;

						if(out_type)
							*out_type = header.object_type;
						return reinterpret_cast<const Yelo::Objects::s_object_data*>(header.address);
					}
				}

				/* the rounds of a weapon object (loaded plus the reserve) and
				   whether it counts by a magazine at all (a battery does not) */
				static bool WeaponAmmo(unsigned long weapon_handle, short* out_rounds,
					short* out_magazine)
				{
					Yelo::datum_index weapon_index;
					const Yelo::Objects::s_weapon_datum* weapon;

					if(weapon_handle == 0)
						return false;

					weapon_index = weapon_handle;
					weapon = Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_weapon_datum>(weapon_index);
					if(!weapon)
						return false;

					if(out_rounds)
						*out_rounds = static_cast<short>(
							weapon->weapon.magazines[0].rounds_loaded +
							weapon->weapon.magazines[0].rounds_unloaded);
					if(out_magazine)
						*out_magazine = static_cast<short>(weapon->weapon.magazines[0].rounds_loaded);

					return true;
				}

				/* what the bot carries: its best weapon's value, whether a
				   slot is free, the active weapon's ammunition and its
				   grenades */
				struct s_inventory
				{
					short best_value;
					short current_value;
					short current_rounds;
					bool  slot_free;
					bool  current_empty;
					bool  has_grenades;
					unsigned long definitions[4];
					int definition_count;
				};

				static bool OwnsDefinition(const s_inventory& inventory, unsigned long definition)
				{
					for(int index = 0; index < inventory.definition_count; index++)
						if(inventory.definitions[index] == definition)
							return true;
					return false;
				}

				static void ReadInventory(const Yelo::Objects::s_unit_datum* unit, s_inventory* inventory)
				{
					inventory->best_value = 0;
					inventory->current_value = 0;
					inventory->current_rounds = 0;
					inventory->slot_free = false;
					inventory->current_empty = true;
					inventory->has_grenades = false;
					inventory->definition_count = 0;

					if(!unit)
					{
						inventory->slot_free = true;
						return;
					}

					inventory->has_grenades = unit->unit.grenade_counts[0] > 0 ||
						unit->unit.grenade_counts[1] > 0;

					for(int index = 0; index < 4; index++)
					{
						const Yelo::datum_index weapon_index = unit->unit.weapon_object_indices[index];
						const Yelo::Objects::s_weapon_datum* weapon;
						short value;

						if(weapon_index.IsNull())
						{
							inventory->slot_free = true;
							continue;
						}

						weapon = Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_weapon_datum>(weapon_index);
						if(!weapon)
							continue;

						value = WeaponValue(weapon->object.definition_index.handle);
						if(value < 0)
							continue;	/* a flag or a ball */

						if(inventory->definition_count < 4)
							inventory->definitions[inventory->definition_count++] =
								weapon->object.definition_index.handle;

						if(value > inventory->best_value)
							inventory->best_value = value;

						/* the active weapon (the engine's index into the
						   weapon slots): its ammunition decides whether the
						   bot needs a replacement now */
						if(index == unit->unit.current_weapon_index)
						{
							short rounds = 0, magazine = 0;

							inventory->current_value = value;
							inventory->current_rounds = rounds;
							if(WeaponAmmo(weapon_index.handle, &rounds, &magazine))
							{
								inventory->current_rounds = rounds;
								/* a battery (no magazine) is never "empty" here */
								if(magazine > 0 || rounds > 0)
									inventory->current_empty = (rounds + magazine) <= 0;
							}
							else
							{
								inventory->current_empty = true;
							}
						}
					}
				}

				/* ------------------------------------------------------------------ */
				/* the answer                                                          */
				/* ------------------------------------------------------------------ */

				bool Plan(const s_bot_input& bot, s_bot_output* out)
				{
					Yelo::datum_index unit_index;
					const Yelo::Objects::s_unit_datum* unit;
					s_inventory inventory;
					Map::s_landmark const* landmarks;
					long landmark_count = 0;
					unsigned long best_handle = 0;
					unsigned long best_definition = 0;
					short best_priority = 0;
					float best_distance = 0.0f;
					float best_score = 0.0f;
					long index;

					if(!out)
						return false;

					out->steer = 0;
					out->extra_control_flags = 0;
					out->wanted_handle = 0;
					out->wanted_definition = 0;
					out->wanted_priority = 0;
					out->wanted_distance = 0.0f;

					/* a fight comes first (the plan's "outside a critical
					   combat"): the brain's targets are not overridden */
					if(bot.in_combat)
						return false;

					unit_index = bot.unit_handle;
					unit = Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(unit_index);
					if(!unit)
						return false;

					ReadInventory(unit, &inventory);

					/* the bot has no rounds: a replacement is worth the walk
					   even without a free slot */
					{
						const bool low_ammo = inventory.current_empty || inventory.current_rounds <= 1;

						landmarks = Map::Landmarks(&landmark_count);
						for(index = 0; landmarks && index < landmark_count; index++)
						{
							const Map::s_landmark& landmark = landmarks[index];
							const Yelo::Objects::s_object_data* object;
							unsigned long definition;
							short priority;
							float dx, dy, dz, distance, score;

							if(landmark.kind != Map::_landmark_weapon &&
								landmark.kind != Map::_landmark_powerup)
								continue;
							if(landmark.live_object_handle == 0)
								continue;		/* not on the map now */

							object = ObjectData(landmark.live_object_handle, NULL);
							if(!object)
								continue;

							definition = object->definition_index.handle;
							priority = landmark.priority;

							dx = object->position.x - bot.position[0];
							dy = object->position.y - bot.position[1];
							dz = object->position.z - bot.position[2];
							distance = (float)sqrt(dx*dx + dy*dy + dz*dz);

							if(distance > k_pickup_range)
								continue;

							if(landmark.kind == Map::_landmark_weapon)
							{
								/* the engine refuses a definition the unit
								   already has (unit_approve_weapon_pickup); a
								   better weapon is only worth it with a free
								   slot or a real need */
								if(OwnsDefinition(inventory, definition))
									continue;
								if(!inventory.slot_free && !low_ammo &&
									priority <= inventory.best_value)
									continue;
							}
							else
							{
								/* a powerup: only the grenades have a need test */
								if(priority == 6 && inventory.has_grenades)
									continue;
							}

							/* the port's score shape, plus the heavy weapons'
							   pull: the high value ones (5 and up: rocket,
							   sniper, shotgun, plasma rifle, needler) come
							   before a light one at the feet */
							score = static_cast<float>(priority) * 6.0f - distance;
							if(priority >= 5)
								score += 15.0f;

							if(best_handle == 0 || score > best_score)
							{
								best_handle = landmark.live_object_handle;
								best_definition = definition;
								best_priority = priority;
								best_score = score;
								best_distance = distance;
							}
						}

						/* ---- the live weapon objects of the whole table ----
						   (a weapon is not always a netgame equipment entry:
						   dropped, scripted and spawned ones only exist as
						   objects) */
						{
							auto& headers = Yelo::Objects::ObjectHeader();
							const long maximum = headers.Header.max_datum;
							long absolute;

							for(absolute = 0; absolute < maximum; absolute++)
							{
								auto& header = headers.Datums()[absolute];
								const Yelo::Objects::s_object_data* object;
								unsigned long handle, definition;
								short priority;
								float dx, dy, dz, distance, score;

								if(!header.GetHeader())
									continue;
								if(header.object_type != Yelo::Enums::_object_type_weapon)
									continue;

								object = reinterpret_cast<const Yelo::Objects::s_object_data*>(header.address);
								if(!object)
									continue;
								/* held by a unit (or attached): not a pickup */
								if(!object->parent_object_index.IsNull())
									continue;

								definition = object->definition_index.handle;
								priority = WeaponValue(definition);
								if(priority <= 0)
									continue;

								if(OwnsDefinition(inventory, definition))
									continue;
								if(!inventory.slot_free && !low_ammo &&
									priority <= inventory.best_value)
									continue;

								dx = object->position.x - bot.position[0];
								dy = object->position.y - bot.position[1];
								dz = object->position.z - bot.position[2];
								distance = (float)sqrt(dx*dx + dy*dy + dz*dz);

								if(distance > k_pickup_range)
									continue;

								handle = static_cast<unsigned long>(absolute) |
									(static_cast<unsigned long>(
										static_cast<unsigned short>(header.GetHeader())) << 16);

								score = static_cast<float>(priority) * 6.0f - distance;
								if(priority >= 5)
									score += 15.0f;

								if(best_handle == 0 || score > best_score)
								{
									best_handle = handle;
									best_definition = definition;
									best_priority = priority;
									best_score = score;
									best_distance = distance;
								}
							}
						}
					}

					if(best_handle == 0)
						return false;

					/* the pickup cooldown: a weapon the bot could not take for
					   75 ticks is left alone for 300 */
					if(bot.bot_index >= 0 && bot.bot_index < k_maximum_bot_slots)
					{
						const long now = Yelo::blam::game_time_get();

						if(best_handle == g_cooldown_weapon[bot.bot_index] &&
							now < g_cooldown_until[bot.bot_index])
							return false;

						if(g_attempt_weapon[bot.bot_index] != best_handle)
						{
							g_attempt_weapon[bot.bot_index] = best_handle;
							g_attempt_start[bot.bot_index] = now;
						}
						else if(now - g_attempt_start[bot.bot_index] > 75)
						{
							g_cooldown_weapon[bot.bot_index] = best_handle;
							g_cooldown_until[bot.bot_index] = now + 300;
							g_attempt_weapon[bot.bot_index] = 0;
							return false;
						}
					}

					{
						const Yelo::Objects::s_object_data* object = ObjectData(best_handle, NULL);
						const float dx = object ? object->position.x - bot.position[0] : 0.0f;
						const float dy = object ? object->position.y - bot.position[1] : 0.0f;
						const float dz = object ? object->position.z - bot.position[2] : 0.0f;

						out->steer = 1;
						out->yaw = (float)atan2(dy, dx);
						out->pitch = (float)atan2(dz, (float)sqrt(dx*dx + dy*dy));
						out->wanted_handle = best_handle;
						out->wanted_definition = best_definition;
						out->wanted_priority = best_priority;
						out->wanted_distance = best_distance;

						/* walk at it; stop on it and press the engine's pickup
						   for a few ticks so the examine runs */
						if(best_distance > k_touch_range)
						{
							out->throttle_i = 1.0f;
							out->throttle_j = 0.0f;
						}
						else
						{
							out->throttle_i = 0.0f;
							out->throttle_j = 0.0f;

							if(unit_index.index >= 0 && unit_index.index < k_maximum_units)
							{
								const long now = Yelo::blam::game_time_get();

								if(g_press_tick[unit_index.index] < 0 ||
									now - g_press_tick[unit_index.index] > k_press_ticks + 6)
									g_press_tick[unit_index.index] = now;

								if(now - g_press_tick[unit_index.index] <= k_press_ticks)
									out->extra_control_flags |= 1UL << Yelo::Flags::_unit_control_action_bit;
							}
						}

						return true;
					}
				}
			};
		};
	};
};
