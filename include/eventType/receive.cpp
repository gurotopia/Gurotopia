#include "pch.hpp"

#include "action/__action.hpp"
#include "gamePacket/_gamePacket.hpp"

#include "receive.hpp"

void receive(ENetEvent& event) 
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    if (pPeer != nullptr && pPeer->displaced)
    {
        enet_packet_destroy(event.packet);
        return;
    }

    switch (event.packet->data[0ull])
    {
        case 2: case 3: 
        {
            std::string header = { 
                reinterpret_cast<const char*>(event.packet->data + 4), 
                event.packet->dataLength - 4 - sizeof('\0')
            };
            print(header.c_str());
            
            for (char &c : header) if (c == '\n') c = '|';
            const std::vector<std::string> pipes = readch(header, '|');
            if (pipes.size() < 2) break;
            
            std::string action{};
            if (pipes[0ull] == "protocol" || pipes[0ull] == "tankIDName" || pipes[0ull] == "requestedName")
            {
                action = (pipes[0ull] == "requestedName") ? "tankIDName" : pipes[0ull];
            }
            else action = std::format("{}|{}", pipes[0ull], pipes[1ull]);

            if (const auto i = action_pool.find(action); i != action_pool.end())
                i->second(event, header);
            break;
        }
        case 4: 
        {
            if (event.packet->dataLength < sizeof(::gamePacket)) break;

            ::gamePacket gamePacket = make_gamePacket(event.packet->data);
            gamePacket.size = event.packet->dataLength - sizeof(::gamePacket); // @todo did i do this right? or check for flag ::EXTENDED

            if (const auto i = gamePacket_pool.find(gamePacket.type); i != gamePacket_pool.end())
                i->second(event, std::move(gamePacket));
            break;
        }
    }
    enet_packet_destroy(event.packet);
}

