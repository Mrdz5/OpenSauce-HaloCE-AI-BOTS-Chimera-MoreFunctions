/*
 * OpenCE bots -> network (Phase 3): implementation. See opence_bots_net.hpp
 * for the design. Retail CE 1.10 addresses verified against haloce.exe
 * (image base 0x400000):
 *
 *  - 0x4E1CC0: ingame add-player broadcast (EAX = &game.players[slot], AL =
 *    result). Validates the player (0x4E1110), resolves its datum through
 *    machine_to_player_table (0x476340), then broadcasts
 *    _message_server_add_player_ingame (23) via 0x4ED510. Called by the
 *    engine from 0x4DD2B2 (mid-game join) and 0x4E328D (machine accept).
 *  - update_server_globals at 0x68CD88 (K_UPDATE_SERVER_GLOBALS): queues
 *    data array pointer at +8, updates ring at +0xC. Each queue datum is
 *    0x64 bytes (0x475870/0x4758A0/0x475900 index it with imul 64h):
 *    identifier (int16) at +0, next_update_number at +4, current_action
 *    (s_player_action, 0x20) at +8, the action queue at +0x28.
 *  - update_server_next_update (0x475900) copies queue->current_action into
 *    update->actions[player index] for every live queue and the server relay
 *    sends that array to every joined client each tick.
 */
#include "Common/Precompile.hpp"
#include "OpenCE/bots/opence_bots_net.hpp"
#include "OpenCE/bots/opence_bots_types.h"

#include <blamlib/Halo1/game/player_action.hpp>
#include <blamlib/Halo1/main/main.hpp>
#include <blamlib/Halo1/memory/data.hpp>
#include <blamlib/Halo1/networking/network_game_manager.hpp>
#include <blamlib/Halo1/networking/network_game_manager_structures.hpp>
#include <blamlib/Halo1/networking/network_server_manager.hpp>
#include <blamlib/Halo1/networking/network_server_manager_structures.hpp>
#include <blamlib/Halo1/networking/player_update_server.hpp>

#include "Networking/Networking.hpp"

#include <stdint.h>

/* the AOB-resolved address of 0x4E4FC0 (opence_bots_module.cpp) */
extern "C" uintptr_t opence_bots_broadcast_address();

namespace Yelo
{
	namespace OpenCE
	{
		namespace Bots
		{
			namespace Net
			{
				/* retail CE 1.10 ingame add-player broadcast (see header) */
				static const uintptr_t k_ptr_add_player_ingame_broadcast = 0x4E1CC0;

				/* the _message_server_add_player_ingame definition (referenced
				   by 0x4E1CC0 at 0x4E1CF3) and the server's message queue
				   (0x4ED510: EAX = message definition, one stack argument =
				   the player datum handle; returns the queue slot or -1) */
				static const uintptr_t k_ptr_message_def_add_player_ingame = 0x622AC0;
				static const uintptr_t k_ptr_queue_server_message = 0x4ED510;

				bool ServerIngame()
				{
					if(Yelo::blam::game_connection() != Yelo::Enums::_game_connection_network_server)
						return false;

					auto* server = Yelo::Networking::NetworkGameServer();
					return server != nullptr &&
						server->state == Yelo::Enums::_network_game_server_state_ingame;
				}

				bool BroadcastAddPlayerIngame(Yelo::Networking::s_network_game_player* player)
				{
					if(!player)
						return false;

					bool result = false;
					__asm
					{
						mov		eax, player
						mov		ecx, 4E1CC0h
						call	ecx
						movzx	eax, al
						mov		result, al
					}
					return result;
				}

				bool BroadcastPlayerAdded(Yelo::Networking::s_network_game_server* server,
					Yelo::Networking::s_network_game_player* player)
				{
					if(!server || !player)
						return false;

					/* 0x4E4FC0 hands 0x4E4E30 the "include the local
					   connection" flag as a hardcoded 1 (push 1 at
					   0x4E5030). On a listen server that loops the
					   add-player message back into this same process, where
					   the bot's player datum already exists: the local
					   client's 0x4DD270 -> 0x4E1CC0 -> player_new
					   (datum_new_at_index) fails on the occupied slot,
					   0x4DD270 returns 0 and the engine treats it as out of
					   sync and ends the game ("A networking error has
					   occurred."). Clear the joined bit (bit 1) of the local
					   machine slot for the duration of the broadcast so only
					   the remote clients receive the message; restore it
					   right after. */
					Yelo::Networking::s_network_client_machine* local_slot = nullptr;
					word_flags saved_flags = 0;
					for(int32 m = 0;
						m < static_cast<int32>(Yelo::Enums::k_maximum_network_machine_count);
						m++)
					{
						auto* slot = server->GetClient(m);
						if(!slot || !slot->connection || !slot->connection->is_local_connection)
							continue;
						if((slot->flags & 0x2) == 0)
							continue;
						local_slot = slot;
						saved_flags = slot->flags;
						slot->flags = static_cast<word_flags>(saved_flags & ~0x2);
						break;
					}

					bool result = false;
					const uintptr_t broadcast = opence_bots_broadcast_address();
					if(!broadcast)
						return false;
					__asm
					{
						mov		eax, player
						push	server
						mov		ecx, broadcast
						call	ecx
						add		esp, 4
						movzx	eax, al
						mov		result, al
					}

					if(local_slot)
						local_slot->flags = saved_flags;

					return result;
				}

				/*
				 * One datum of update_server_globals.queues. Only the fields
				 * up to current_action are named; the action queue at +0x28 is
				 * left alone (the engine owns it).
				 */
				struct s_server_queue_datum
				{
					int16 identifier;									// 0x00, non-zero for a live slot
					int16 pad0;
					int32 next_update_number;							// 0x04
					Yelo::Players::s_player_action current_action;		// 0x08, 0x20 bytes
				};
				BOOST_STATIC_ASSERT(sizeof(s_server_queue_datum) == 0x28);

				bool QueueAddPlayerIngameBroadcast(const datum_index& player_datum)
				{
					if(player_datum.IsNull())
						return false;

					const uint32 handle = player_datum.handle;
					int32 queued = -1;
					__asm
					{
						push	handle
						mov		eax, 622AC0h
						mov		ecx, 4ED510h
						call	ecx
						add		esp, 4
						mov		queued, eax
					}
					return queued != -1;
				}

				bool InjectAction(const datum_index& player_index, const struct opence_player_action* action)
				{
					if(!ServerIngame() || player_index.IsNull())
						return false;

					auto* update_server = Yelo::Networking::UpdateServerGlobals();
					if(!update_server || !update_server->initialized || !update_server->queue_data)
						return false;

					auto* queue = static_cast<s_server_queue_datum*>(
						Yelo::blam::datum_try_and_get(&update_server->queue_data->Header, player_index));
					if(!queue || queue->identifier == 0)
						return false;

					/* s_player_action is the wire format (0x20) and the vendored
					   opence_player_action has the same layout (asserted in
					   opence_bots_types.h); the fields are still copied one by
					   one, never with a raw struct copy */
					Yelo::Players::s_player_action network_action = {};
					if(action)
					{
						network_action.control_flags = action->control_flags & 0xFFFFUL;
						network_action.desired_facing.yaw = action->desired_facing_yaw;
						network_action.desired_facing.pitch = action->desired_facing_pitch;
						network_action.throttle.i = action->throttle_i;
						network_action.throttle.j = action->throttle_j;
						network_action.primary_trigger = action->primary_trigger;
						network_action.desired_weapon_index = action->desired_weapon_index;
						network_action.desired_grenade_index = action->desired_grenade_index;
						network_action.desired_zoom_index = action->desired_zoom_level;
					}
					else
					{
						/* no action this tick: stand still and keep the facing
						   the bot had, and tell the clients to keep the current
						   weapon/grenade/zoom (NONE) - the same idle action
						   update_server_next_update writes for an empty slot */
						network_action.desired_facing = queue->current_action.desired_facing;
						network_action.desired_weapon_index = -1;
						network_action.desired_grenade_index = -1;
						network_action.desired_zoom_index = -1;
					}

					queue->current_action = network_action;
					return true;
				}

				bool ClearQueueAtIndex(int32 player_index)
				{
					auto* update_server = Yelo::Networking::UpdateServerGlobals();
					if(!update_server || !update_server->initialized || !update_server->queue_data)
						return false;

					auto* data = &update_server->queue_data->Header;
					if(player_index < 0 || player_index >= data->max_datum)
						return false;

					/* raw datum at the index: the fields touched (identifier
					   at +0, current_action at +8) are at the head of the
					   0x64-byte queue datum, so the short struct cast is
					   enough; the engine owns the rest of the datum */
					auto* queue = reinterpret_cast<s_server_queue_datum*>(
						static_cast<byte*>(data->base_address) +
						player_index * data->datum_size);

					if(queue->identifier == 0)
						return false;	/* not a live queue */

					queue->identifier = 0;
					queue->current_action = {};
					return true;
				}
			};
		};
	};
};
