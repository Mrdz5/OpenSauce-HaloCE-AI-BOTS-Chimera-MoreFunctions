/*
 * OpenCE bots -> OpenSauce: the inventory layer (Fase 4, hito 4B).
 *
 * Looks at what a bot carries (its two weapon slots, their ammunition and
 * its grenades) and at the weapons, grenades and powerups the map holds
 * around it (the live objects of the map layer's landmarks), and answers
 * the module with a pickup worth walking to while the bot is not in a
 * critical fight.
 *
 * The header is neutral (no engine type): the reading side
 * (opence_bots_weapons.cpp) looks at the live datums through BlamLib and
 * copies the fields one by one, like opence_bots_map.cpp does.
 *
 * Nothing here writes to the engine: the module applies the answer to the
 * control data it already injects (the movement, and the engine's own
 * _unit_control_action_bit pickup when the bot stands on the item), the
 * same path a human player's controls take.
 */
#ifndef OPENCE_BOTS_WEAPONS_HPP
#define OPENCE_BOTS_WEAPONS_HPP

namespace Yelo
{
	namespace OpenCE
	{
		namespace Bots
		{
			namespace Weapons
			{
				/* what the module knows about a bot when it asks */
				struct s_bot_input
				{
					int bot_index;					/* 0..15: pickup cooldowns */
					unsigned long unit_handle;		/* the bot's unit, as the datum's handle */

					float position[3];				/* where it stands */
					float facing_yaw;				/* where its brain wants to look */

					float throttle_i;				/* the brain's movement wish */
					float throttle_j;

					unsigned long control_flags;	/* the brain's control flags */

					/* the bot is firing or swinging this tick: a fight comes first */
					int in_combat;
				};

				/* what the layer wants for that bot */
				struct s_bot_output
				{
					int steer;						/* 1: walk to the pickup */
					float yaw;						/* the facing to travel with */
					float pitch;					/* and its pitch (the item's own height) */
					float throttle_i;
					float throttle_j;

					/* the flags to add to the control (the engine's pickup,
					   _unit_control_action_bit, for a few ticks when close) */
					unsigned long extra_control_flags;

					/* what it wants (for the trace and the calls) */
					unsigned long wanted_handle;	/* the pickup's object handle (0 none) */
					unsigned long wanted_definition;/* the pickup's definition index */
					short wanted_priority;
					float wanted_distance;
				};

				/* the map is gone: forget the per-bot pickup presses */
				void Reset();

				/* asks whether the bot should go for a better item now.
				   Returns false when the map has nothing better (or the bot
				   is fighting): the bot keeps what it was doing. */
				bool Plan(const s_bot_input& bot, s_bot_output* out);
			};
		};
	};
};

#endif /* OPENCE_BOTS_WEAPONS_HPP */
