/*
 * OpenCE bots -> network (Phase 3): syncing the bots to the remote clients
 * of a CE 1.10 listen server.
 *
 * The decision (BOTS_NETCODE_PLAN.md, step 0) is option A: the retail
 * CE 1.10 netcode is the target, because the clients that must see the bots
 * are retail haloce.exe 1.10 machines (LAN/Internet). No vendored OpenCE
 * networking source is compiled; this file only drives the retail engine's
 * own paths:
 *
 *  - player announcement: when a bot is added mid-game, the engine's own
 *    ingame add-player broadcast (0x4E1CC0, the same one the mid-game join
 *    path 0x4DD270 and the machine-accept path 0x4E30F0 call) sends
 *    _message_server_add_player_ingame (23) with the full network_player to
 *    every joined machine. Bots present before the game starts travel in the
 *    game settings / the engine's start loop, and a human joining mid-game
 *    receives the whole roster (bots included) from those same engine paths,
 *    because the bots are ordinary entries of server->game.players[].
 *
 *  - per-tick actions: each bot's action is written into its datum of
 *    update_server_globals.queues (current_action at +0x08), which is
 *    exactly what the retail update_server_handle_distributed_input does for
 *    a remote machine. update_server_next_update (0x475900) then copies it
 *    into update->actions[player] and the server's normal relay sends it to
 *    every client, which simulates the bot like any other remote player.
 *    Nothing new is serialized: s_player_action is the wire format.
 *
 * Everything here is additive and reversible: remove the OpenCE_Net.props
 * import from Halo1_CE.vcxproj and this file, and the bots go back to being
 * local-only.
 */
#pragma once

#include <blamlib/memory/datum_index.hpp>

/* the boundary type, defined in OpenCE/bots/opence_bots_types.h */
struct opence_player_action;

namespace Yelo
{
	namespace Networking
	{
		struct s_network_game_player;
		struct s_network_game_server;
	};

	namespace OpenCE
	{
		namespace Bots
		{
			namespace Net
			{
				/* whether the local game is a listen server currently ingame
				   (game_connection == network server and server state ingame):
				   the only case in which remote clients can exist */
				bool ServerIngame();

				/* announces a roster player to the remote clients with the
				   engine's own ingame add-player broadcast (retail 0x4E1CC0,
				   EAX = &server->game.players[slot], returns AL). Call it
				   after the player datum and the machine table entry exist.
				   Returns whether the broadcast was accepted. */
				bool BroadcastAddPlayerIngame(Yelo::Networking::s_network_game_player* player);

				/* sends the engine's real _message_server_add_player_ingame
				   (message 23) for an ALREADY EXISTING network_player:
				   retail 0x4E4FC0, EAX = network_player*, one stack argument =
				   the server (the same function the engine calls for
				   server->queued_player at 0x4E38D2). It copies the 0x20-byte
				   record, builds the message and broadcasts it to every
				   joined machine through 0x4E4E30. Unlike 0x4E1CC0 it does
				   NOT call player_new, so it works for a player whose datum
				   already exists (the bots). */
				bool BroadcastPlayerAdded(Yelo::Networking::s_network_game_server* server,
					Yelo::Networking::s_network_game_player* player);

				/* KEPT FOR REFERENCE, NOT THE ADD ANNOUNCEMENT: queues the
				   player index in the game-update field queue (retail 0x4ED510
				   with the "player_index" field definition 0x622AC0, exactly
				   what 0x4E1CC0 does after player_new). That queue only feeds
				   the player-index field of the server update; it does NOT
				   send _message_server_add_player_ingame. Use
				   BroadcastPlayerAdded (0x4E4FC0) to announce an existing
				   player. */
				bool QueueAddPlayerIngameBroadcast(const datum_index& player_datum);

				/* writes a bot's action into its update_server queue datum, so
				   the retail server-update relay carries it to the remote
				   clients. A null action writes the idle action (stand still,
				   keep facing, keep weapon/grenade/zoom). Returns whether the
				   queue slot was found and written. */
				bool InjectAction(const datum_index& player_index, const struct opence_player_action* action);

				/* releases a bot's update_server queue datum (identifier = 0,
				   current_action zeroed) at map unload, so no stale queue
				   survives into the next START GAME: the engine's ring walk
				   at 0x479530 reads the queue's action-array pointer at
				   queue+0x30 without a null check. Only called for the
				   module's own bot slots. */
				bool ClearQueueAtIndex(int32 player_index);
			};
		};
	};
};
