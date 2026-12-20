#include "pch.hpp"

#include "onVariant/SetClothing.hpp"

#include "setSkin.hpp"

void action::setSkin(ENetEvent& event, const std::string& header)
{
    std::vector<std::string> pipes = readch(header, '|');
    if (pipes.size() < 4ull) return;

    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    try
    {
        pPeer->skin_color = static_cast<u_int>(stoul(pipes[3]));
        on::SetClothing(event.peer);
        on::ChangeSkin(event.peer);
        if (!pPeer->growid.empty()) pPeer->mysql_update("skin_color", pPeer->skin_color);
    }
    catch (const std::logic_error &le) {} // @note std::invalid_argument std::out_of_range
}
