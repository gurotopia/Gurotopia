#include "pch.hpp"

#include "database/trade.hpp"

#include "trade_started.hpp"

void action::trade_started(ENetEvent& event, const ::hPipe &hPipe)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    if (trade::is_trading(pPeer->user_id))
    {
        trade::sync_status(event.peer);
        return;
    }

    const int netid = atoi(hPipe["netid"].c_str());
    if (netid <= 0 || pPeer->recent_worlds.back().empty()) return;

    ENetPeer *target{};
    peers(pPeer->recent_worlds.back(), PeerSearch::WORLD, [&target, netid](ENetPeer *p)
    {
        ::peer *pOthers = static_cast<::peer*>(p->data);
        if (pOthers->netid == netid) target = p;
    });
    if (target) trade::start(event.peer, target);
}
