#include "pch.hpp"

#include "database/social.hpp"
#include "onVariant/ConsoleMessage.hpp"

#include <algorithm>
#include <cctype>

#include "friend.hpp"

namespace
{
    std::string to_lower(std::string s)
    {
        std::ranges::transform(s, s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return s;
    }

    std::vector<std::string> split_args(std::string_view text)
    {
        std::string trimmed(text);
        while (!trimmed.empty() && std::isspace(static_cast<unsigned char>(trimmed.back())))
            trimmed.pop_back();

        std::vector<std::string> out;
        std::size_t pos = 0;
        while (pos < trimmed.size())
        {
            const std::size_t start = trimmed.find_first_not_of(' ', pos);
            if (start == std::string::npos) break;
            const std::size_t end = trimmed.find(' ', start);
            if (end == std::string::npos)
            {
                out.push_back(trimmed.substr(start));
                break;
            }
            out.push_back(trimmed.substr(start, end - start));
            pos = end;
        }
        return out;
    }
}

void command::friend_cmd(ENetEvent& event, const std::string_view text)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    if (pPeer == nullptr || pPeer->user_id <= 0) return;

    const auto args = split_args(text);
    if (args.size() < 2)
    {
        on::ConsoleMessage(event.peer, "`6>> Usage: /friend <add|accept|decline|remove|list> [name]``");
        return;
    }

    const std::string sub = to_lower(args[1]);
    if (sub == "list")
    {
        const auto friends = social::get_friends(pPeer->user_id);
        const auto pending = social::get_pending_requests(pPeer->user_id);

        if (friends.empty())
        {
            on::ConsoleMessage(event.peer, "`6>> You have no friends yet. Use `/friend add <name>` to add someone!``");
        }
        else
        {
            std::vector<std::string> lines;
            int online_count = 0;
            for (const auto &entry : friends)
            {
                if (ENetPeer *fp = social::find_online_peer_by_uid(entry.uid))
                {
                    ++online_count;
                    ::peer *pFriend = static_cast<::peer*>(fp->data);
                    const std::string loc = (pFriend->netid != 0 && !pFriend->recent_worlds.back().empty())
                        ? pFriend->recent_worlds.back()
                        : "world menu";
                    lines.push_back(std::format("`2{}`` (in {})", entry.growid, loc));
                }
                else
                {
                    lines.push_back(std::format("`o{}`` (offline)", entry.growid));
                }
            }
            on::ConsoleMessage(event.peer,
                std::format("`6>> Friends ({} of {} online): ``{}", online_count, friends.size(), join(lines, ", ")));
        }

        if (!pending.empty())
        {
            std::vector<std::string> names;
            for (const auto &entry : pending) names.push_back(entry.growid);
            on::ConsoleMessage(event.peer,
                std::format("`6>> Pending requests ({}): ``{}", pending.size(), join(names, ", ")));
        }
        return;
    }

    if (args.size() < 3)
    {
        on::ConsoleMessage(event.peer, "`6>> Usage: /friend <add|accept|decline|remove|list> [name]``");
        return;
    }

    const std::string &target_name = args[2];
    const int target_uid = social::resolve_uid_by_growid(target_name);
    if (target_uid <= 0)
    {
        on::ConsoleMessage(event.peer, std::format("`6>> Player `${}`` was not found.``", target_name));
        return;
    }
    const std::string canonical_name = social::resolve_growid_by_uid(target_uid);
    const std::string &display_name = canonical_name.empty() ? target_name : canonical_name;

    if (sub == "add")
    {
        switch (social::send_friend_request(pPeer->user_id, target_uid))
        {
        case social::friend_req_result::sent:
            on::ConsoleMessage(event.peer, std::format("`6>> Friend request sent to `${}``.``", display_name));
            if (ENetPeer *fp = social::find_online_peer_by_uid(target_uid))
            {
                on::ConsoleMessage(fp,
                    std::format("`5>> `${}`` sent you a friend request! Open your Social Portal or type `/friend accept {}`.``",
                        pPeer->growid, pPeer->growid));
            }
            break;
        case social::friend_req_result::accepted_mutual:
            on::ConsoleMessage(event.peer, std::format("`2>> You and `${}`` are now friends!``", display_name));
            if (ENetPeer *fp = social::find_online_peer_by_uid(target_uid))
                on::ConsoleMessage(fp, std::format("`2>> You and `${}`` are now friends!``", pPeer->growid));
            break;
        case social::friend_req_result::already_friends:
            on::ConsoleMessage(event.peer, std::format("`6>> You are already friends with `${}``.``", display_name));
            break;
        case social::friend_req_result::already_pending:
            on::ConsoleMessage(event.peer, std::format("`6>> You already sent a friend request to `${}``.``", display_name));
            break;
        case social::friend_req_result::ignored:
            on::ConsoleMessage(event.peer, std::format("`6>> Unable to send a friend request to `${}``.``", display_name));
            break;
        case social::friend_req_result::invalid:
            if (target_uid == pPeer->user_id)
                on::ConsoleMessage(event.peer, "`6>> You cannot add yourself as a friend.``");
            else
                on::ConsoleMessage(event.peer, "`6>> Unable to send friend request.``");
            break;
        }
    }
    else if (sub == "accept")
    {
        if (social::accept_friend(pPeer->user_id, target_uid))
        {
            on::ConsoleMessage(event.peer, std::format("`2>> You are now friends with `${}``!``", display_name));
            if (ENetPeer *fp = social::find_online_peer_by_uid(target_uid))
                on::ConsoleMessage(fp, std::format("`2>> `${}`` accepted your friend request!``", pPeer->growid));
        }
        else
        {
            on::ConsoleMessage(event.peer, std::format("`6>> No pending friend request from `${}``.``", display_name));
        }
    }
    else if (sub == "decline")
    {
        const auto pending = social::get_pending_requests(pPeer->user_id);
        const bool is_pending = std::ranges::any_of(pending, [target_uid](const auto &e) { return e.uid == target_uid; });
        if (is_pending && social::decline_or_remove_friend(pPeer->user_id, target_uid))
            on::ConsoleMessage(event.peer, std::format("`6>> Declined friend request from `${}``.``", display_name));
        else
            on::ConsoleMessage(event.peer, std::format("`6>> No pending friend request from `${}``.``", display_name));
    }
    else if (sub == "remove")
    {
        if (social::decline_or_remove_friend(pPeer->user_id, target_uid))
            on::ConsoleMessage(event.peer, std::format("`6>> Removed `${}`` from your friends list.``", display_name));
        else
            on::ConsoleMessage(event.peer, std::format("`6>> `${}`` is not on your friends list.``", display_name));
    }
    else
    {
        on::ConsoleMessage(event.peer, "`6>> Usage: /friend <add|accept|decline|remove|list> [name]``");
    }
}
