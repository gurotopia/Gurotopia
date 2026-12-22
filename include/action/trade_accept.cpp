#include "pch.hpp"

#include "database/trade.hpp"

#include "trade_accept.hpp"

void action::trade_accept(ENetEvent& event, const ::hPipe &hPipe)
{
    const std::string status = hPipe["status"];
    const bool accepted = status.empty() || atoi(status.c_str()) != 0;
    trade::accept(event.peer, accepted);
}
