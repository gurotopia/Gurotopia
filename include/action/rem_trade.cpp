#include "pch.hpp"

#include "database/trade.hpp"

#include "rem_trade.hpp"

void action::rem_trade(ENetEvent& event, const std::string& header) 
{
    const std::vector<std::string> pipes = readch(header, '|');
    if (pipes.size() < 4) return;

    trade::remove_offer(event.peer, atoi(pipes[3].c_str()));
}
