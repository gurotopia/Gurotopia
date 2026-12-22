#include "pch.hpp"

#include "onVariant/SetClothing.hpp"
#include "onVariant/ConsoleMessage.hpp"

#include "skin.hpp"

void skin(ENetEvent& event, const std::string_view text)
{
    const std::size_t pos = text.find_first_not_of(' ', sizeof("/skin ") - 1);
    if (text.size() <= sizeof("/skin ") - 1 || pos == std::string_view::npos)
    {
        on::ConsoleMessage(event.peer, "`6>> Usage: /skin <color>``");
        return;
    }
    const std::string id{ text.substr(pos) };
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
