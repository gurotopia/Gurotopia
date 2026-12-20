#include "pch.hpp"

#include "dialog_return/__dialog_return.hpp"
#include "tools/time.hpp"

#include "action/dialog_return.hpp"

void action::dialog_return(ENetEvent& event, const std::string& header) 
{
    if (!event.peer || !event.peer->data) return;

    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    const u_int now = ticks();
    if (now - pPeer->rl_dlg_sec >= 2)
    {
        pPeer->rl_dlg_sec = now;
        pPeer->rl_dlg_count = 1;
    }
    else if (++pPeer->rl_dlg_count > 20) return;

    ::hPipe hPipe{ header };

    // @note found at ./action/dialog_return/
    if (const auto it = dialog_return_pool.find(hPipe["dialog_name"]); it != dialog_return_pool.end()) 
        it->second(std::ref(event), std::move(hPipe));
}