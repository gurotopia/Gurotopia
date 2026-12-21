#include "pch.hpp"

#include "tools/string.hpp"

#include "return_msg.hpp"

void unknown_command(ENetEvent &event)
{
    send_gameMessage(event.peer, {
        .message = "action|log\nmsg|`4Unknown command.`` Enter `$/?`` for a list of valid commands."
    });
}

void world_owned_by(ENetEvent &event, const ::pos &punch, const ::world &world)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);

    send_varlist(event.peer, { 
        "OnTalkBubble", pPeer->netid, 
        std::format("`wThat area is owned by {}", username_of(world.tile_owner_id(punch))), 
        0u, 
        1u 
    });
}
