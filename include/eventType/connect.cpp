#include "pch.hpp"

#include "connect.hpp"

void _connect(ENetEvent& event) 
{
    if (host->connectedPeers > host->peerCount) 
    {
        send_gameMessage(event.peer, {.message = std::format(
            "action|log\nmsg|`4SERVER OVERLOADED`` : Sorry, our servers are currently at max capacity with {} online, please try later. We are working to improve this!",
            host->peerCount
        )});
        send_gameMessage(event.peer, {.message = "action|logon_fail\n"}); // @note triggers action|quit on client.
    }
    int hello = 1;
    ENetPacket *packet = enet_packet_create(&hello, sizeof(hello), ENET_PACKET_FLAG_RELIABLE);
    if (enet_peer_send(event.peer, 0, packet)) 
    {
        enet_packet_destroy(packet);
        return; // @note return from allocating peer()
    }
    event.peer->data = new peer();
}
