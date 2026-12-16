/*
 * OpenCE bots -> OpenSauce: the footwork of a fight (Fase 4, hito 4D).
 *
 * A bot that is fighting does not walk straight at its enemy: it strafes
 * sideways, flips direction every 25 to 45 ticks (the port's
 * bots_combat_strafe_ticks) and takes the odd tactical jump when it closes
 * in. The maths lives in opence_bots_bridge.cpp (the module calls it when it
 * builds the bot's control data), so that the side the bot walks to is a
 * plain function of the tick and its slot, and nothing engine-side changes.
 */
#ifndef OPENCE_BOTS_MOVEMENT_HPP
#define OPENCE_BOTS_MOVEMENT_HPP

namespace Yelo
{
	namespace OpenCE
	{
		namespace Bots
		{
			namespace Movement
			{
				/* the lateral throttle (-1..1) of a fighting bot, flipped every
				   25..45 ticks; 0 when the bot is not fighting */
				float StrafeThrottle(long bot_slot, long now_tick, int in_combat);

				/* the flags to add while strafing: a tactical jump every couple
				   of seconds (the port's "jump to dodge") */
				unsigned long ExtraControlFlags(long bot_slot, long now_tick, int in_combat);

				/* the per-bot strafe state starts over (a new map) */
				void Reset();
			};
		};
	};
};

#endif /* OPENCE_BOTS_MOVEMENT_HPP */
