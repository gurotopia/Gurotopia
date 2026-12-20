#include "pch.hpp"

#include "database/social.hpp"
#include "onVariant/ConsoleMessage.hpp"
#include "tools/create_dialog.hpp"

#include "popup.hpp"
#include <cctype>
#include <unordered_map>

namespace
{
    ENetPeer *find_target_in_world(const ::peer *pPeer, const ::hPipe &hPipe)
    {
        if (pPeer == nullptr || pPeer->recent_worlds.back().empty()) return nullptr;
        const int netid = atoi(hPipe["netID"].c_str());
        if (netid <= 0) return nullptr;

        ENetPeer *target_peer = nullptr;
        peers(pPeer->recent_worlds.back(), PeerSearch::WORLD, [&target_peer, netid](ENetPeer *p)
        {
            if (target_peer != nullptr || p->data == nullptr) return;
            ::peer *pOthers = static_cast<::peer*>(p->data);
            if (pOthers->netid == netid) target_peer = p;
        });
        return target_peer;
    }
}

static const std::unordered_map<std::string, std::string> rml_pages{
    {"seed_diary_customization", "show_seed_diary_ui"},
    {"open_worldlock_storage", "show_world_lock_storage"}
};

void popup(ENetEvent& event, const ::hPipe &hPipe)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);

    if (hPipe["buttonClicked"] == "my_worlds")
    {
        auto section = [](const auto &range) 
        {
            std::string result;
            for (const std::string &name : range)
                if (!name.empty())
                    result.append(std::format("add_button|{0}|{0}|noflags|0|0|\n", name));
            return result;
        };
        send_varlist(event.peer, {
            "OnDialogRequest",
            std::format(
                "set_default_color|`o\n"
                "start_custom_tabs|\n"
                "add_custom_button|myWorldsUiTab_0|image:interface/large/btn_tabs2.rttex;image_size:228,92;frame:1,0;width:0.15;|\n"
                "add_custom_button|myWorldsUiTab_1|image:interface/large/btn_tabs2.rttex;image_size:228,92;frame:0,1;width:0.15;|\n"
                "add_custom_button|myWorldsUiTab_2|image:interface/large/btn_tabs2.rttex;image_size:228,92;frame:0,2;width:0.15;|\n"
                "end_custom_tabs|\n"
                "add_label|big|Locked Worlds|left|0|\n"
                "add_spacer|small|\n"
                "add_textbox|Place a World Lock in a world to lock it. Break your World Lock to unlock a world.|left|\n"
                "add_spacer|small|\n"
                "{}\n"
                "add_spacer|small|\n"
                "end_dialog|worlds_list||Back|\n"
                "add_quick_exit|\n",
                section(pPeer->my_worlds)
            )
        });
    }
    else if (hPipe["buttonClicked"] == "acceptlock")
    {
        auto world = std::ranges::find(worlds, pPeer->recent_worlds.back(), &::world::name);
        if (world == worlds.end()) return;

        std::vector<int> offered_positions{};
        if (std::ranges::find(world->access_offers, pPeer->user_id) != world->access_offers.end())
        {
            const int lock_index = world->world_lock_index();
            if (lock_index >= 0) offered_positions.emplace_back(lock_index);
        }
        for (const ::tile_lock &lock : world->tile_locks)
        {
            if (std::ranges::find(lock.offers, pPeer->user_id) == lock.offers.end()) continue;
            const int lock_index = lock.pos.y_int() * 100 + lock.pos.x_int();
            if (lock_index >= 0 && lock_index < static_cast<int>(world->blocks.size()))
                offered_positions.emplace_back(lock_index);
        }
        if (offered_positions.empty()) return;

        if (!world->accept_access_offers(pPeer->user_id)) return;

        if (pPeer->user_id == world->owner)
            pPeer->display_growid = std::format("`2{}``", pPeer->growid);
        else if (std::ranges::find(world->access, pPeer->user_id) != world->access.end())
            pPeer->display_growid = std::format("`^{}``", pPeer->growid);
        else
            pPeer->display_growid = std::format("`w{}``", pPeer->growid);
        send_varlist(event.peer, { "OnNameChanged", pPeer->display_growid }, pPeer->netid);
        send_gameMessage(event.peer, {.message = "action|play_sfx\nfile|audio/secret.wav\ndelayMS|0\n"});

        for (int lock_index : offered_positions)
        {
            ::block &block = world->blocks[lock_index];
            const ::pos pos{lock_index % 100, lock_index / 100};
            const std::string item_name = id_to_item(block.fg).raw_name;

            peers(pPeer->recent_worlds.back(), PeerSearch::WORLD, [&pPeer, &item_name](ENetPeer *peer)
            {
                send_varlist(peer, { "OnConsoleMessage", std::format("``{} `owas given access to a `o{}`o.", pPeer->growid, item_name), 0 }, -1, 0);
            });
            send_tile_update(event, ::gamePacket{.id = block.fg, .punch = pos}, block, *world);
        }
        world->save();
    }
    else if (hPipe["buttonClicked"] == "billboard_edit")
    {
        const ::item &item = id_to_item(pPeer->billboard.id);

        send_varlist(event.peer, {
            "OnDialogRequest",
            std::format(
                "set_default_color|`o\n"
                "add_label_with_icon|big|`wTrade Billboard``|left|8282|\n"
                "add_spacer|small|\n"
                "{}"
                "add_item_picker|billboard_item|`wSelect Billboard Item``|Choose an item to put on your billboard!|\n"
                "add_spacer|small|\n"
                "add_checkbox|billboard_toggle|`$Show Billboard``|{}\n"
                "add_checkbox|billboard_buying_toggle|`$Is Buying``|{}\n"
                "add_text_input|setprice|Price of item:|{}|5|\n"
                "add_checkbox|chk_peritem|World Locks per Item|{}\n"
                "add_checkbox|chk_perlock|Items per World Lock|{}\n"
                "add_spacer|small|\n"
                "end_dialog|billboard_edit|Close|Update|\n",
                (pPeer->billboard.id == 0) ? 
                    "" : 
                    std::format("add_label_with_icon|small|`w{}``|left|{}|\n", item.raw_name, pPeer->billboard.id),
                to_char(pPeer->billboard.show),
                to_char(pPeer->billboard.isBuying),
                pPeer->billboard.price,
                to_char(pPeer->billboard.perItem),
                to_char(!pPeer->billboard.perItem)
            )
        });
    }
    else if (const auto it = rml_pages.find(hPipe["buttonClicked"]); it != rml_pages.end())
    {
        send_varlist(event.peer, { "OnDialogRequestRML", it->second });
    }
    else if (hPipe["buttonClicked"] == "trade")
    {
        int user_id = atoi(hPipe["netID"].c_str());

        peers(pPeer->recent_worlds.back(), PeerSearch::WORLD, [&event, &pPeer, user_id](ENetPeer *p)
        {
            ::peer *pOthers = static_cast<::peer*>(p->data);
            if (pOthers->user_id == user_id)
            {
                send_varlist(event.peer, { "OnStartTrade", pOthers->display_growid, pOthers->user_id });
            }
        });
    }
    else if (hPipe["buttonClicked"] == "friend_add")
    {
        ENetPeer *target_peer = find_target_in_world(pPeer, hPipe);
        if (target_peer == nullptr) return;
        ::peer *pOthers = static_cast<::peer*>(target_peer->data);
        if (pPeer->user_id <= 0 || pOthers->user_id <= 0) return;

        switch (social::send_friend_request(pPeer->user_id, pOthers->user_id))
        {
        case social::friend_req_result::sent:
            on::ConsoleMessage(event.peer, std::format("`6>> Friend request sent to `${}``.``", pOthers->growid));
            on::ConsoleMessage(target_peer,
                std::format("`5>> `${}`` sent you a friend request! Open your Social Portal or type `/friend accept {}`.``",
                    pPeer->growid, pPeer->growid));
            break;
        case social::friend_req_result::accepted_mutual:
            on::ConsoleMessage(event.peer, std::format("`2>> You and `${}`` are now friends!``", pOthers->growid));
            on::ConsoleMessage(target_peer, std::format("`2>> You and `${}`` are now friends!``", pPeer->growid));
            break;
        case social::friend_req_result::already_friends:
            on::ConsoleMessage(event.peer, std::format("`6>> You are already friends with `${}``.``", pOthers->growid));
            break;
        case social::friend_req_result::already_pending:
            on::ConsoleMessage(event.peer, std::format("`6>> You already sent a friend request to `${}``.``", pOthers->growid));
            break;
        case social::friend_req_result::ignored:
            on::ConsoleMessage(event.peer, std::format("`6>> Unable to send a friend request to `${}``.``", pOthers->growid));
            break;
        case social::friend_req_result::invalid:
            break;
        }
    }
    else if (hPipe["buttonClicked"] == "ignore_player")
    {
        ENetPeer *target_peer = find_target_in_world(pPeer, hPipe);
        if (target_peer == nullptr) return;
        ::peer *pOthers = static_cast<::peer*>(target_peer->data);
        if (pPeer->user_id <= 0 || pOthers->user_id <= 0 || pPeer->user_id == pOthers->user_id) return;

        if (social::is_ignoring(pPeer->user_id, pOthers->user_id))
        {
            if (social::remove_ignore(pPeer->user_id, pOthers->user_id))
                on::ConsoleMessage(event.peer, std::format("`6>> You are no longer ignoring `${}``.``", pOthers->growid));
        }
        else if (social::set_ignore(pPeer->user_id, pOthers->user_id))
        {
            on::ConsoleMessage(event.peer, std::format("`6>> You are now ignoring `${}``.``", pOthers->growid));
        }
    }
    else if (hPipe["buttonClicked"] == "sendpm")
    {
        ENetPeer *target_peer = find_target_in_world(pPeer, hPipe);
        if (target_peer == nullptr) return;
        ::peer *pOthers = static_cast<::peer*>(target_peer->data);
        if (pPeer->user_id <= 0 || pOthers->user_id <= 0) return;

        send_varlist(event.peer, {
            "OnDialogRequest",
            ::create_dialog()
                .set_default_color("`o")
                .add_label_with_icon("big", std::format("`wMessage {}``", pOthers->display_growid), 18)
                .add_spacer("small")
                .embed_data("target_uid", pOthers->user_id)
                .embed_data("target_name", pOthers->growid)
                .add_text_input("pm_text", "Message:", "", 120)
                .add_spacer("small")
                .end_dialog("sendpm_dialog", "Cancel", "Send")
        });
    }
}

void sendpm_dialog(ENetEvent& event, const ::hPipe &hPipe)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    if (pPeer == nullptr || pPeer->user_id <= 0) return;

    const int target_uid = atoi(hPipe["target_uid"].c_str());
    const std::string target_name = hPipe["target_name"];
    std::string message = hPipe["pm_text"];
    while (!message.empty() && std::isspace(static_cast<unsigned char>(message.back())))
        message.pop_back();
    while (!message.empty() && std::isspace(static_cast<unsigned char>(message.front())))
        message.erase(message.begin());

    if (message.empty()) return;

    ENetPeer *target_peer = social::find_online_peer_by_uid(target_uid);
    if (target_peer == nullptr)
    {
        on::ConsoleMessage(event.peer,
            std::format("`6>> `{}` is not online right now.``",
                target_name.empty() ? "That player" : target_name));
        return;
    }

    social::send_private_message(event, target_peer, message);
}
