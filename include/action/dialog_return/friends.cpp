#include "pch.hpp"

#include "action/friends.hpp"
#include "database/social.hpp"
#include "onVariant/ConsoleMessage.hpp"

#include <algorithm>
#include <charconv>

#include "friends.hpp"

namespace
{
    int parse_uid_suffix(const std::string &str, const std::string_view prefix)
    {
        if (!str.starts_with(prefix)) return 0;
        const std::string_view num = std::string_view(str).substr(prefix.size());
        if (num.empty()) return 0;
        int uid = 0;
        auto [ptr, ec] = std::from_chars(num.data(), num.data() + num.size(), uid);
        if (ec != std::errc{} || ptr != num.data() + num.size() || uid <= 0) return 0;
        return uid;
    }
}

void show_friends_dialog(ENetEvent &event, bool show_all)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    if (pPeer == nullptr || pPeer->user_id <= 0) return;

    const auto all_friends = social::get_friends(pPeer->user_id);
    const auto pending = social::get_pending_requests(pPeer->user_id);
    const auto ignored = show_all ? social::get_ignored(pPeer->user_id) : std::vector<social::social_entry>{};

    std::vector<std::pair<social::social_entry, std::string>> online_friends;
    std::vector<social::social_entry> offline_friends;
    for (const auto &entry : all_friends)
    {
        if (ENetPeer *fp = social::find_online_peer_by_uid(entry.uid))
        {
            ::peer *pFriend = static_cast<::peer*>(fp->data);
            const std::string loc = (pFriend->netid != 0 && !pFriend->recent_worlds.back().empty())
                ? pFriend->recent_worlds.back()
                : "world menu";
            online_friends.emplace_back(entry, loc);
        }
        else
        {
            offline_friends.push_back(entry);
        }
    }

    std::string dlg = std::format(
        "set_default_color|`o\n"
        "add_label_with_icon|big|{} of {} `wFriends Online``|left|1366|\n"
        "add_spacer|small|\n",
        online_friends.size(), all_friends.size()
    );

    if (online_friends.empty())
    {
        dlg += "add_textbox|`oNone of your friends are currently online.``|left|\n";
    }
    else
    {
        for (const auto &[entry, loc] : online_friends)
        {
            dlg += std::format("add_textbox|`w{}`` (`2in {}``)|left|\n", entry.growid, loc);
            if (show_all)
                dlg += std::format("add_button|remove_{}|Remove {}|noflags|0|0|\n", entry.uid, entry.growid);
        }
    }

    if (!pending.empty())
    {
        dlg += "add_spacer|small|\n";
        dlg += "add_textbox|`wPending Friend Requests:``|left|\n";
        for (const auto &entry : pending)
        {
            dlg += std::format("add_textbox|`w{}`` wants to be your friend.|left|\n", entry.growid);
            dlg += std::format("add_button|accept_{}|Accept {}|noflags|0|0|\n", entry.uid, entry.growid);
            dlg += std::format("add_button|decline_{}|Decline {}|noflags|0|0|\n", entry.uid, entry.growid);
        }
    }

    if (show_all)
    {
        dlg += "add_spacer|small|\n";
        dlg += "add_textbox|`wOffline Friends:``|left|\n";
        if (offline_friends.empty())
        {
            dlg += "add_textbox|`oNo offline friends.``|left|\n";
        }
        else
        {
            for (const auto &entry : offline_friends)
            {
                dlg += std::format("add_textbox|`o{}`` (offline)|left|\n", entry.growid);
                dlg += std::format("add_button|remove_{}|Remove {}|noflags|0|0|\n", entry.uid, entry.growid);
            }
        }

        dlg += "add_spacer|small|\n";
        dlg += "add_textbox|`wIgnored Players:``|left|\n";
        if (ignored.empty())
        {
            dlg += "add_textbox|`oNo ignored players.``|left|\n";
        }
        else
        {
            for (const auto &entry : ignored)
            {
                dlg += std::format("add_textbox|`4{}`` (ignored)|left|\n", entry.growid);
                dlg += std::format("add_button|unignore_{}|Unignore {}|noflags|0|0|\n", entry.uid, entry.growid);
            }
        }
    }

    dlg +=
        "add_spacer|small|\n"
        "add_spacer|small|\n"
        "add_button|friend_all|Show offline and ignored too|noflags|0|0|\n"
        "add_button|all_friends|Edit Friends|noflags|0|0|\n"
        "add_button|friends_options|Friend Options|noflags|0|0|\n"
        "add_button|back|Back|noflags|0|0|\n"
        "add_button||Close|noflags|0|0|\n"
        "end_dialog|friends|||\n"
        "add_quick_exit|\n";

    send_varlist(event.peer, { "OnDialogRequest", dlg });
}

void friends_dialog(ENetEvent &event, const ::hPipe &hPipe)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    if (pPeer == nullptr || pPeer->user_id <= 0) return;

    const std::string btn = hPipe["buttonClicked"];
    if (const int uid = parse_uid_suffix(btn, "accept_"); uid > 0)
    {
        const std::string name = social::resolve_growid_by_uid(uid);
        if (social::accept_friend(pPeer->user_id, uid))
        {
            on::ConsoleMessage(event.peer, std::format("`2>> You are now friends with `${}``!``", name.empty() ? "Player" : name));
            if (ENetPeer *fp = social::find_online_peer_by_uid(uid))
                on::ConsoleMessage(fp, std::format("`2>> `${}`` accepted your friend request!``", pPeer->growid));
        }
        show_friends_dialog(event, false);
    }
    else if (const int uid = parse_uid_suffix(btn, "decline_"); uid > 0)
    {
        const auto pending = social::get_pending_requests(pPeer->user_id);
        const bool is_pending = std::ranges::any_of(pending, [uid](const auto &e) { return e.uid == uid; });
        if (is_pending && social::decline_or_remove_friend(pPeer->user_id, uid))
        {
            const std::string name = social::resolve_growid_by_uid(uid);
            on::ConsoleMessage(event.peer, std::format("`6>> Declined friend request from `${}``.``", name.empty() ? "Player" : name));
        }
        show_friends_dialog(event, false);
    }
    else if (const int uid = parse_uid_suffix(btn, "remove_"); uid > 0)
    {
        const std::string name = social::resolve_growid_by_uid(uid);
        if (social::decline_or_remove_friend(pPeer->user_id, uid))
            on::ConsoleMessage(event.peer, std::format("`6>> Removed `${}`` from your friends list.``", name.empty() ? "Player" : name));
        show_friends_dialog(event, true);
    }
    else if (const int uid = parse_uid_suffix(btn, "unignore_"); uid > 0)
    {
        const std::string name = social::resolve_growid_by_uid(uid);
        if (social::remove_ignore(pPeer->user_id, uid))
            on::ConsoleMessage(event.peer, std::format("`6>> You are no longer ignoring `${}``.``", name.empty() ? "Player" : name));
        show_friends_dialog(event, true);
    }
    else if (btn == "friend_all" || btn == "all_friends")
    {
        show_friends_dialog(event, true);
    }
    else if (btn == "friends_options")
    {
        on::ConsoleMessage(event.peer, "`oFriend options are not available yet.``");
    }
    else if (btn == "back")
    {
        action::friends(event, "");
    }
}
