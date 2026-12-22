#include "pch.hpp"

#include "protocol.hpp"
#include "tankIDName.hpp"
#include "refresh_item_data.hpp"
#include "enter_game.hpp"

#include "dialog_return.hpp"
#include "friends.hpp"

#include "join_request.hpp"
#include "validate_world.hpp"
#include "quit_to_exit.hpp"
#include "respawn.hpp"
#include "respawn_spike.hpp"
#include "setSkin.hpp"
#include "input.hpp"
#include "drop.hpp"
#include "info.hpp"
#include "trash.hpp"
#include "wrench.hpp"
#include "trade_started.hpp"
#include "trade_accept.hpp"
#include "trade_cancel.hpp"
#include "mod_trade.hpp"
#include "rem_trade.hpp"
#include "itemfavourite.hpp"
#include "inventoryfavuitrigger.hpp"
#include "store.hpp"
#include "storenavigate.hpp"
#include "buy.hpp"

#include "worldlock_storage_getpage.hpp"
#include "worldlock_storage_modify_amount.hpp"

#include "quit.hpp"

#include "__action.hpp"

std::unordered_map<std::string, std::function<void(ENetEvent&, const std::string&)>> action_pool
{
    {"protocol", std::bind(&action::protocol, std::placeholders::_1, std::placeholders::_2)},
    {"tankIDName", std::bind(&action::tankIDName, std::placeholders::_1, std::placeholders::_2)},
    {"action|refresh_item_data", std::bind(&action::refresh_item_data, std::placeholders::_1, std::placeholders::_2)}, 
    {"action|enter_game", std::bind(&action::enter_game, std::placeholders::_1, std::placeholders::_2)},
    
    {"action|dialog_return", std::bind(&action::dialog_return, std::placeholders::_1, std::placeholders::_2)},
    {"action|friends", std::bind(&action::friends, std::placeholders::_1, std::placeholders::_2)},

    {"action|join_request", std::bind(&action::join_request, std::placeholders::_1, std::placeholders::_2, "")},
    {"action|validate_world", std::bind(&action::validate_world, std::placeholders::_1, std::placeholders::_2)},
    {"action|quit_to_exit", std::bind(&action::quit_to_exit, std::placeholders::_1, std::placeholders::_2, false)},
    {"action|respawn", std::bind(&action::respawn, std::placeholders::_1, std::placeholders::_2)},
    {"action|respawn_spike", std::bind(&action::respawn_spike, std::placeholders::_1, std::placeholders::_2)},
    {"action|setSkin", std::bind(&action::setSkin, std::placeholders::_1, std::placeholders::_2)},
    {"action|input", std::bind(&action::input, std::placeholders::_1, std::placeholders::_2)},
    {"action|drop", std::bind(&action::drop, std::placeholders::_1, std::placeholders::_2)},
    {"action|info", std::bind(&action::info, std::placeholders::_1, std::placeholders::_2)},
    {"action|trash", std::bind(&action::trash, std::placeholders::_1, std::placeholders::_2)},
    {"action|wrench", std::bind(&action::wrench, std::placeholders::_1, std::placeholders::_2)},
    {"action|trade_started", std::bind(&action::trade_started, std::placeholders::_1, std::placeholders::_2)},
    {"action|trade_accept", std::bind(&action::trade_accept, std::placeholders::_1, std::placeholders::_2)},
    {"action|trade_cancel", std::bind(&action::trade_cancel, std::placeholders::_1, std::placeholders::_2)},
    {"action|mod_trade", std::bind(&action::mod_trade, std::placeholders::_1, std::placeholders::_2)},
    {"action|rem_trade", std::bind(&action::rem_trade, std::placeholders::_1, std::placeholders::_2)},
    {"action|itemfavourite", std::bind(&action::itemfavourite, std::placeholders::_1, std::placeholders::_2)},
    {"action|inventoryfavuitrigger", std::bind(&action::inventoryfavuitrigger, std::placeholders::_1, std::placeholders::_2)},
    {"action|store", std::bind(&action::store, std::placeholders::_1, std::placeholders::_2)},
    {"action|storenavigate", std::bind(&action::storenavigate, std::placeholders::_1, std::placeholders::_2)},
    {"action|buy", std::bind(&action::buy, std::placeholders::_1, std::placeholders::_2, "")},

    {"action|worldlock_storage_getpage", std::bind(&action::worldlock_storage_getpage, std::placeholders::_1, std::placeholders::_2)},
    {"action|worldlock_storage_modify_amount", std::bind(&action::worldlock_storage_modify_amount, std::placeholders::_1, std::placeholders::_2)},

    {"action|quit", std::bind(&action::quit, std::placeholders::_1, std::placeholders::_2)}
};
