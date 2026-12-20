#include "pch.hpp"

#include "onVariant/TradeStatus.hpp"

#include "trade_item.hpp"

void trade_item(ENetEvent& event, const ::hPipe &hPipe)
{
    if (!event.peer || !event.peer->data) return;
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    const int itemID = atoi(hPipe["itemID"].c_str());
    const int count  = atoi(hPipe["count"].c_str());

    if (itemID <= 0 || itemID >= static_cast<int>(items.size()) || count <= 0) return;
    const ::item &item = id_to_item(static_cast<u_short>(itemID));
    if (item.type == type::FIST || item.type == type::WRENCH || (item.cat & CAT_UNTRADEABLE)) return;
    if (pPeer->have_slot(::slot{static_cast<short>(itemID), 1}) < count) return;

    if (pPeer->trade_offers.size() >= 4) return; // @todo get the prompt message

    pPeer->trade_offers.emplace_back(::slot{static_cast<short>(itemID), static_cast<short>(count)});

    on::TradeStatus(event.peer);

    peers(pPeer->recent_worlds.back(), PeerSearch::WORLD, [&event, &pPeer](ENetPeer *peer) 
    {
        ::peer *pOthers = static_cast<::peer*>(peer->data);

        if (pOthers->user_id == /*@todo trading with*/0 ||
            pOthers->user_id == pPeer->user_id)
        {
            send_varlist(event.peer, { "OnTextOverlay", "The deal has changed" });
            // action|play_sfx
            // audio/tile_removed.wav
            // delayMS|0
        }
    });
}