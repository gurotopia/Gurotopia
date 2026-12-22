#include "pch.hpp"

#include "popup.hpp"

#include "drop_item.hpp"
#include "trash_item.hpp"
#include "find_item.hpp"
#include "trade_item.hpp"

#include "gateway_edit.hpp"

#include "billboard_edit.hpp"
#include "lock_edit.hpp"

#include "create_blast.hpp"
#include "socialportal.hpp"
#include "friends.hpp"
#include "megaphone.hpp"
#include "vending.hpp"

#include "__dialog_return.hpp"

std::unordered_map<std::string, std::function<void(ENetEvent &, const ::hPipe &)>> dialog_return_pool
{
    {"popup", std::bind(&popup, std::placeholders::_1, std::placeholders::_2)},
    {"sendpm_dialog", std::bind(&sendpm_dialog, std::placeholders::_1, std::placeholders::_2)},

    {"drop_item", std::bind(&drop_item, std::placeholders::_1, std::placeholders::_2)},
    {"trash_item", std::bind(&trash_item, std::placeholders::_1, std::placeholders::_2)},
    {"find_item", std::bind(&find_item, std::placeholders::_1, std::placeholders::_2)},
    {"trade_item", std::bind(&trade_item, std::placeholders::_1, std::placeholders::_2)},
    {"trade_confirm", std::bind(&trade_confirm, std::placeholders::_1, std::placeholders::_2)},

    {"gateway_edit", std::bind(&gateway_edit, std::placeholders::_1, std::placeholders::_2)},
    {"door_edit", std::bind(&gateway_edit, std::placeholders::_1, std::placeholders::_2)},
    {"sign_edit", std::bind(&gateway_edit, std::placeholders::_1, std::placeholders::_2)},

    {"billboard_edit", std::bind(&billboard_edit, std::placeholders::_1, std::placeholders::_2)},
    {"lock_edit", std::bind(&lock_edit, std::placeholders::_1, std::placeholders::_2)},
    {"remove_self_access", std::bind(&remove_self_access, std::placeholders::_1, std::placeholders::_2)},

    {"create_blast", std::bind(&create_blast, std::placeholders::_1, std::placeholders::_2)},
    {"socialportal", std::bind(&socialportal, std::placeholders::_1, std::placeholders::_2)},
    {"friends", std::bind(&friends_dialog, std::placeholders::_1, std::placeholders::_2)},
    {"megaphone", std::bind(&megaphone, std::placeholders::_1, std::placeholders::_2)},
    {"vending", std::bind(&vending_dialog, std::placeholders::_1, std::placeholders::_2)},
    {"vending_buy", std::bind(&vending_buy_dialog, std::placeholders::_1, std::placeholders::_2)}
};