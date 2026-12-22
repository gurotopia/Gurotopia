#include "pch.hpp"

#include "onVariant/ConsoleMessage.hpp"

#include "me.hpp"

void me(ENetEvent& event, const std::string_view text)
{
    
    const std::size_t pos = text.find_first_not_of(' ', sizeof("/me ") - 1);
    if (text.size() <= sizeof("/me ") - 1 || pos == std::string_view::npos)
    {
        on::ConsoleMessage(event.peer, "`6>> Usage: /me <message>``");
        return;
    }
    const std::string message{ text.substr(pos) };
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    
    peers(pPeer->recent_worlds.back(), PeerSearch::WORLD, [&event, &pPeer, message](ENetPeer *peer)
    {
        send_varlist(peer, {
            "OnTalkBubble",
            pPeer->netid,
            std::format(
                "player_chat= `6<{} `#{}```6>``", 
                pPeer->display_growid, message).c_str(),
            0u
        });
        on::ConsoleMessage(peer, 
            std::format(
                "CP:0_PL:0_OID:__CT:[W]_ `6<{} `#{}```6>``", 
                pPeer->display_growid, message
            )
        );
    });
}
