#include "pch.hpp"

#include "database/trade.hpp"

#include "trade_item.hpp"

void trade_item(ENetEvent& event, const ::hPipe &hPipe)
{
    trade::add_offer(event.peer, atoi(hPipe["itemID"].c_str()), atoi(hPipe["count"].c_str()));
}

void trade_confirm(ENetEvent& event, const ::hPipe &hPipe)
{
    if (hPipe["buttonClicked"] == "cancel")
        trade::cancel(event.peer);
    else
        trade::confirm(event.peer);
}
