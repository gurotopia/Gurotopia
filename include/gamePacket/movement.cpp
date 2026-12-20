#include "pch.hpp"

#include "action/respawn.hpp"

#include <cmath>

#include "movement.hpp"

void movement(ENetEvent& event, ::gamePacket gamePacket) 
{
    if (!event.peer || !event.peer->data) return;
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    if (pPeer->netid == 0) return;

    if (!std::isfinite(gamePacket.pos.x) || !std::isfinite(gamePacket.pos.y) ||
        gamePacket.pos.x < 0.0f || gamePacket.pos.x >= 100.0f * 32.0f ||
        gamePacket.pos.y < 0.0f || gamePacket.pos.y >= 60.0f * 32.0f) return;
    
    pPeer->pos = gamePacket.pos;
    pPeer->facing_left = gamePacket.state & (int)gamePacketState::MOVE_LEFT;

    /* add fireproof only take away 1 hp instead of 2 */
    if (gamePacket.state & (int)gamePacketState::HIT_BY_LAVA) pPeer->pain_hp -= 2;
    if (pPeer->pain_hp <= 0) action::respawn(event, ""), pPeer->pain_hp = 10;
    
    gamePacket.netid = pPeer->netid;
    send_gamePacket(*event.peer, gamePacket); // finished.
}
