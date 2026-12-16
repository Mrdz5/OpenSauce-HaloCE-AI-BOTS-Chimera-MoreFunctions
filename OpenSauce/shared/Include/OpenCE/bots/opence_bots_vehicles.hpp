/*
 * OpenCE bots -> OpenSauce: the vehicle layer (Fase 4, hito 4C).
 *
 * Decides, once a game tick, what a bot does with the vehicles of the map:
 * boards an ally's Warthog as its gunner or passenger, takes an empty one
 * as its driver when the place it has to reach is far, and drives towards
 * that place. The boarding itself is the engine's own examination of a
 * nearby vehicle (a player with the control's _unit_control_action_bit
 * standing at the vehicle's entrance), so the layer only answers where to
 * walk, which vehicle, and (once inside) where to drive.
 *
 * Neutral header: no engine type crosses it (opence_bots_vehicles.cpp
 * reads the live datums through BlamLib).
 */
#ifndef OPENCE_BOTS_VEHICLES_HPP
#define OPENCE_BOTS_VEHICLES_HPP

namespace Yelo
{
	namespace OpenCE
	{
		namespace Bots
		{
			namespace Vehicles
			{
				/* what the module knows about a bot */
				struct s_bot_input
				{
					int bot_index;					/* 0..15: reservation and cooldowns */
					unsigned long unit_handle;
					float position[3];
					short team_index;
					int has_enemy;

					/* the place the bot is going to (the map layer's or the
					   brain's goal); valid when has_goal is 1 */
					float goal[3];
					int has_goal;
				};

				struct s_bot_output
				{
					int steer;						/* 1: walk to the vehicle */
					float yaw;
					float pitch;
					float throttle_i;
					float throttle_j;
					unsigned long extra_control_flags;	/* the action bit, at the entrance */

					unsigned long wanted_vehicle;
					long seat_index;				/* the seat the bot would take */

					/* the bot sits in a vehicle as its driver and drives it */
					int driving;
					unsigned long drive_vehicle;
					float drive_yaw;
					float drive_throttle;
				};

				void Reset();

				/* answers what the bot does with the vehicles around it.
				   Returns false when there is none (the bot walks). */
				bool Plan(const s_bot_input& bot, s_bot_output* out);
			};
		};
	};
};

#endif /* OPENCE_BOTS_VEHICLES_HPP */
