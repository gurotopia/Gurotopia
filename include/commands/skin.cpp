#include "pch.hpp"

#include "onVariant/SetClothing.hpp"

#include "skin.hpp"

void skin(ENetEvent& event, const std::string_view text)
{
    const std::string id{ text.substr(sizeof("/skin ")-1) };
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);

    try
    {
        pPeer->skin_color = static_cast<u_int>(stoul(id));
        on::SetClothing(event.peer);
        on::ChangeSkin(event.peer);
        if (!pPeer->growid.empty()) pPeer->mysql_update("skin_color", pPeer->skin_color);
    }
    catch (const std::logic_error &le) {} // @note std::invalid_argument std::out_of_range
}
