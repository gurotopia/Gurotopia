#include "pch.hpp"

#include "onVariant/SetClothing.hpp"
#include "onVariant/ConsoleMessage.hpp"

#include "punch.hpp"

u_char get_punch_id(u_int item_id)
{
    switch (item_id)
    {
        case 138: case 2976: return 1; // @note https://growtopia.fandom.com/wiki/Mods/Eye_Beam
        case 366: return 2;
        case 472: return 3;
        case 594: return 4;
        case 768: return 5;
        case 900: return 6;

        case 930: return 8; // @todo or 12

        case 1204: return 10;
        case 1738: return 11;
        case 1484: return 12;

        case 3066: case 5206: case 7504: case 10288: return 17; // @note https://growtopia.fandom.com/wiki/Mods/Fire_Hose
        case 2636: case 2908: case 3070: case 3108: case 3466: case 2952: return 29; // @note https://growtopia.fandom.com/wiki/Mods/Slasher

        default: return 0;
    }
}

void punch(ENetEvent& event, const std::string_view text) 
{
    const std::size_t pos = text.find_first_not_of(' ', sizeof("/punch ") - 1);
    if (text.size() <= sizeof("/punch ") - 1 || pos == std::string_view::npos)
    {
        on::ConsoleMessage(event.peer, "`6>> Usage: /punch <id>``");
        return;
    }
    const std::string id{ text.substr(pos) };
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);

    pPeer->punch_effect = (u_char)atoi(id.c_str());
    on::SetClothing(event.peer);
}