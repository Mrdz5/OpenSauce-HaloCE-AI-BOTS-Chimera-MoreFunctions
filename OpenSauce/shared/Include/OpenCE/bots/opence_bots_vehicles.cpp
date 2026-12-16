/*
 * OpenCE bots -> OpenSauce: the vehicle layer (Fase 4, hito 4C).
 *
 * Reads the live objects of the map (the vehicle types the port's bots use:
 * Warthog, Ghost, Banshee, Scorpion and the fixed turrets/Shades), who is
 * sitting in each seat (the units whose object is parented to the vehicle
 * and their vehicle_seat_index), and answers the module:
 *
 *  - walk to an ally's Warthog and take a free gunner/passenger seat (the
 *    engine seats the bot when it stands at the vehicle with the control's
 *    _unit_control_action_bit);
 *  - walk to a free vehicle and take its driver's seat when the place it has
 *    to reach is far;
 *  - once its driver, drive: the module writes the vehicle's own control data
 *    (throttle and facing), the same path the campaign's AI takes.
 *
 * Everything is read from the engine, field by field; nothing is written
 * here.
 */
#include "Common/Precompile.hpp"

#include <blamlib/Halo1/objects/object_structures.hpp>
#include <blamlib/Halo1/game/game_time.hpp>
#include <blamlib/Halo1/objects/objects.hpp>
#include <blamlib/Halo1/units/unit_structures.hpp>
#include <blamlib/Halo1/units/unit_control.hpp>
#include <blamlib/tag_files/tag_groups_base.hpp>

#include "OpenCE/bots/opence_bots_vehicles.hpp"

#include <math.h>
#include <string.h>

namespace Yelo
{
	namespace OpenCE
	{
		namespace Bots
		{
			namespace Vehicles
			{
				/* how near a vehicle is worth walking to (units) */
				static const float k_vehicle_range = 25.0f;
				/* how near the bot must stand to be seated by the engine */
				static const float k_entrance_range = 4.0f;
				/* the distance from the goal above which a free vehicle is
				   worth driving instead of walking */
				static const float k_drive_worth_range = 25.0f;
				/* the vehicle seat numbers the stock vehicles use */
				static const long k_seat_driver = 0;
				static const long k_seat_warthog_gunner = 2;
				static const long k_seat_warthog_passenger = 1;
				static const long k_seat_scorpion_gunner = 1;

				struct s_vehicle_kind
				{
					bool is_vehicle;
					bool is_warthog;
					bool is_scorpion;
					bool is_fixed_turret;
				};

				static bool NameContains(const char* name, const char* substring)
				{
					return name && substring && strstr(name, substring) != NULL;
				}

				static const char* DefinitionName(unsigned long definition)
				{
					Yelo::datum_index tag_index;
					const char* name;

					if(definition == 0)
						return NULL;

					tag_index = definition;
					name = Yelo::blam::tag_try_get_name(tag_index);
					return name;
				}

				/* the vehicles the layer uses, by their tags' names (the same
				   restriction the port's bots make: no flying ones but the
				   Banshee, which is asked for by the module's setting) */
				static void ClassifyVehicle(const char* name, s_vehicle_kind* kind)
				{
					memset(kind, 0, sizeof(*kind));

					if(!name)
						return;

					if(NameContains(name, "warthog"))
					{
						kind->is_vehicle = true;
						kind->is_warthog = true;
						return;
					}
					if(NameContains(name, "scorpion"))
					{
						kind->is_vehicle = true;
						kind->is_scorpion = true;
						return;
					}
					if(NameContains(name, "ghost"))
					{
						kind->is_vehicle = true;
						return;
					}
					if(NameContains(name, "banshee"))
					{
						kind->is_vehicle = true;
						return;
					}
					if(NameContains(name, "shade") || NameContains(name, "turret"))
					{
						kind->is_vehicle = true;
						kind->is_fixed_turret = true;
						return;
					}
				}

				/* ---- reservation and cooldowns (one bot per vehicle) ---- */
				static const int k_maximum_bot_slots = 16;
				static unsigned long g_claimed_vehicle[k_maximum_bot_slots];
				static unsigned long g_attempt_vehicle[k_maximum_bot_slots];
				static long g_attempt_start[k_maximum_bot_slots];
				static unsigned long g_cooldown_vehicle[k_maximum_bot_slots];
				static long g_cooldown_until[k_maximum_bot_slots];

				static bool ClaimedByAnotherBot(int bot_index, unsigned long handle)
				{
					for(int index = 0; index < k_maximum_bot_slots; index++)
						if(index != bot_index && g_claimed_vehicle[index] == handle)
							return true;
					return false;
				}

				void Reset()
				{
					for(int index = 0; index < k_maximum_bot_slots; index++)
					{
						g_claimed_vehicle[index] = 0;
						g_attempt_vehicle[index] = 0;
						g_attempt_start[index] = -1;
						g_cooldown_vehicle[index] = 0;
						g_cooldown_until[index] = -1;
					}
				}

				/* the seats taken, as the units parented to the vehicle say */
				static void ReadSeats(unsigned long vehicle_handle, bool taken[8])
				{
					auto& headers = Yelo::Objects::ObjectHeader();
					const long maximum = headers.Header.max_datum;

					for(long index = 0; index < 8; index++)
						taken[index] = false;

					for(long absolute = 0; absolute < maximum; absolute++)
					{
						auto& header = headers.Datums()[absolute];

						if(!header.GetHeader())
							continue;
						if(header.object_type != Yelo::Enums::_object_type_biped &&
							header.object_type != Yelo::Enums::_object_type_vehicle)
							continue;

						{
							const auto* object = reinterpret_cast<const Yelo::Objects::s_object_data*>(header.address);
							const auto* unit = reinterpret_cast<const Yelo::Objects::s_unit_data*>(header.address);
							long seat;

							if(!object)
								continue;
							if(object->parent_object_index.handle != vehicle_handle)
								continue;

							seat = unit->vehicle_seat_index;
							if(seat >= 0 && seat < 8)
								taken[seat] = true;
						}
					}
				}

				bool Plan(const s_bot_input& bot, s_bot_output* out)
				{
					Yelo::datum_index unit_index;
					const Yelo::Objects::s_unit_datum* unit;
					auto& headers = Yelo::Objects::ObjectHeader();
					const long maximum = headers.Header.max_datum;

					if(!out)
						return false;

					memset(out, 0, sizeof(*out));
					out->seat_index = -1;

					unit_index = bot.unit_handle;
					unit = Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(unit_index);
					if(!unit)
						return false;

					/* already in a vehicle: the driver drives, the rest let the
					   engine (and the brain) use its seat */
					if(!unit->object.parent_object_index.IsNull())
					{
						if(bot.bot_index >= 0 && bot.bot_index < k_maximum_bot_slots)
						{
							g_claimed_vehicle[bot.bot_index] = 0;
							g_attempt_vehicle[bot.bot_index] = 0;
						}
						if(unit->unit.vehicle_seat_index == k_seat_driver && bot.has_goal)
						{
							const auto* vehicle = Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(
								unit->object.parent_object_index);
							float dx, dy;

							if(!vehicle)
								return false;

							dx = bot.goal[0] - vehicle->object.position.x;
							dy = bot.goal[1] - vehicle->object.position.y;

							out->driving = 1;
							out->drive_vehicle = unit->object.parent_object_index.handle;
							out->drive_yaw = (float)atan2(dy, dx);
							out->drive_throttle = 1.0f;
							out->seat_index = k_seat_driver;
							return true;
						}

						return false;
					}

					/* on foot: the nearest vehicle worth taking */
					{
						const Yelo::Objects::s_object_data* best_vehicle = NULL;
						unsigned long best_handle = 0;
						s_vehicle_kind best_kind;
						bool best_taken[8];
						long best_seat = -1;
						float best_distance = 0.0f;
						bool best_drive = false;
						long absolute;

						for(absolute = 0; absolute < maximum; absolute++)
						{
							auto& header = headers.Datums()[absolute];
							const Yelo::Objects::s_object_data* object;
							s_vehicle_kind kind;
							bool taken[8];
							long seat = -1;
							bool drive = false;
							float dx, dy, dz, distance;
							unsigned long handle;

							if(!header.GetHeader())
								continue;
							if(header.object_type != Yelo::Enums::_object_type_vehicle)
								continue;

							object = reinterpret_cast<const Yelo::Objects::s_object_data*>(header.address);
							if(!object)
								continue;

							ClassifyVehicle(DefinitionName(object->definition_index.handle), &kind);
							if(!kind.is_vehicle)
								continue;

							/* its team: an empty one is nobody's */
							if(object->owner_team != Yelo::Enums::_game_team_none &&
								bot.team_index >= 0 &&
								object->owner_team != bot.team_index)
								continue;

							dx = object->position.x - bot.position[0];
							dy = object->position.y - bot.position[1];
							dz = object->position.z - bot.position[2];
							distance = (float)sqrt(dx*dx + dy*dy + dz*dz);

							if(distance > k_vehicle_range)
								continue;

							handle = (static_cast<unsigned>(absolute) |
								(static_cast<unsigned>(static_cast<unsigned short>(header.GetHeader())) << 16));

							/* one bot per vehicle, and the ones this bot failed
							   to board stay in cooldown for a while */
							if(bot.bot_index >= 0 && bot.bot_index < k_maximum_bot_slots)
							{
								const long now_tick = Yelo::blam::game_time_get();

								if(handle == g_cooldown_vehicle[bot.bot_index] &&
									now_tick < g_cooldown_until[bot.bot_index])
									continue;
								if(ClaimedByAnotherBot(bot.bot_index, handle))
									continue;
							}

							ReadSeats(handle, taken);

							if(kind.is_fixed_turret)
							{
								/* a fixed turret: gunner, if free */
								seat = k_seat_driver;
								if(taken[seat])
									continue;
							}
							else if(!taken[k_seat_driver])
							{
								/* nobody drives it: only worth it for a far goal */
								if(!bot.has_goal)
									continue;
								{
									float gx = bot.goal[0] - bot.position[0];
									float gy = bot.goal[1] - bot.position[1];
									float gz = bot.goal[2] - bot.position[2];

									if((float)sqrt(gx*gx + gy*gy + gz*gz) < k_drive_worth_range)
										continue;
								}
								seat = k_seat_driver;
								drive = true;
							}
							else
							{
								/* an ally drives: the gunner's or the passenger's
								   seat, whoever is free */
								if(kind.is_warthog)
								{
									if(!taken[k_seat_warthog_gunner])
										seat = k_seat_warthog_gunner;
									else if(!taken[k_seat_warthog_passenger])
										seat = k_seat_warthog_passenger;
								}
								else if(kind.is_scorpion)
								{
									if(!taken[k_seat_scorpion_gunner])
										seat = k_seat_scorpion_gunner;
								}
								else
								{
									/* Ghost/Banshee: one seat, taken */
									seat = -1;
								}

								if(seat < 0)
									continue;
							}

							if(!best_vehicle || distance < best_distance)
							{
								best_vehicle = object;
								best_handle = handle;
								best_kind = kind;
								memcpy(best_taken, taken, sizeof(best_taken));
								best_seat = seat;
								best_distance = distance;
								best_drive = drive;
							}
						}

						if(!best_vehicle)
							return false;

						{
							/* the entrance is beside the chassis, not its centre:
							   the driver's door is to its left, the gunner's
							   place behind it */
							float entrance[3];
							float fwd_i = best_vehicle->forward.i;
							float fwd_j = best_vehicle->forward.j;
							float dx, dy, dz, distance;
							long seat = best_seat;

							(void)best_kind;
							(void)best_taken;
							(void)best_drive;

							if(seat == k_seat_driver)
							{
								entrance[0] = best_vehicle->position.x - fwd_j * 1.6f;
								entrance[1] = best_vehicle->position.y + fwd_i * 1.6f;
								entrance[2] = best_vehicle->position.z;
							}
							else
							{
								entrance[0] = best_vehicle->position.x - fwd_i * 2.0f;
								entrance[1] = best_vehicle->position.y - fwd_j * 2.0f;
								entrance[2] = best_vehicle->position.z;
							}

							dx = entrance[0] - bot.position[0];
							dy = entrance[1] - bot.position[1];
							dz = entrance[2] - bot.position[2];
							distance = (float)sqrt(dx*dx + dy*dy + dz*dz);

							/* the reservation and the boarding timeout */
							if(bot.bot_index >= 0 && bot.bot_index < k_maximum_bot_slots)
							{
								const long now_tick = Yelo::blam::game_time_get();

								if(g_attempt_vehicle[bot.bot_index] != best_handle)
								{
									g_attempt_vehicle[bot.bot_index] = best_handle;
									g_attempt_start[bot.bot_index] = now_tick;
								}
								else if(now_tick - g_attempt_start[bot.bot_index] > 90)
								{
									g_cooldown_vehicle[bot.bot_index] = best_handle;
									g_cooldown_until[bot.bot_index] = now_tick + 300;
									g_claimed_vehicle[bot.bot_index] = 0;
									g_attempt_vehicle[bot.bot_index] = 0;
									return false;
								}

								g_claimed_vehicle[bot.bot_index] = best_handle;
							}

							out->steer = 1;
							out->yaw = (float)atan2(dy, dx);
							out->pitch = (float)atan2(dz, (float)sqrt(dx*dx + dy*dy));
							out->wanted_vehicle = best_handle;
							out->seat_index = seat;

							if(distance > k_entrance_range)
							{
								out->throttle_i = 1.0f;
								out->throttle_j = 0.0f;
							}
							else
							{
								out->throttle_i = 0.0f;
								out->throttle_j = 0.0f;
								out->extra_control_flags |= 1UL << Yelo::Flags::_unit_control_action_bit;
							}

							return true;
						}
					}
				}
			};
		};
	};
};
