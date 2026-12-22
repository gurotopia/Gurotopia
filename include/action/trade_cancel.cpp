#include "pch.hpp"

#include "database/trade.hpp"

#include "trade_cancel.hpp"

void action::trade_cancel(ENetEvent& event, const ::hPipe &hPipe)
{
    trade::cancel(event.peer);
}
