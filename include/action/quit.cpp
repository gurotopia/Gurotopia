#include "pch.hpp"

#include "action/quit_to_exit.hpp"
#include "database/social.hpp"
#include "database/trade.hpp"
#include "onVariant/ConsoleMessage.hpp"

#include "quit.hpp"

void action::quit(ENetEvent& event, const std::string& header) 
{
    action::quit_to_exit(event, "", true);
    
    if (event.peer == nullptr) return;
    if (event.peer->data != nullptr) 
    {
        trade::cancel(event.peer);
        ::peer *pPeer = static_cast<::peer*>(event.peer->data);
        if (pPeer->user_id > 0 && !pPeer->growid.empty())
        {
            const auto friends = social::get_friends(pPeer->user_id);
            const std::string logoff_msg = std::format("`5>> Your friend `${}`` has logged off.``", pPeer->growid);
            for (const auto &entry : friends)
            {
                if (ENetPeer *fp = social::find_online_peer_by_uid(entry.uid); fp != nullptr && fp != event.peer)
                    on::ConsoleMessage(fp, logoff_msg);
            }
        }
        delete pPeer;
        event.peer->data = nullptr;
    }
    enet_peer_reset(event.peer);
}