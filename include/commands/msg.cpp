#include "pch.hpp"

#include "database/social.hpp"
#include "onVariant/ConsoleMessage.hpp"

#include <algorithm>
#include <cctype>

#include "msg.hpp"

namespace
{
    std::string to_lower(std::string s)
    {
        std::ranges::transform(s, s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return s;
    }
}

void msg(ENetEvent& event, const std::string_view text)
{
    std::string trimmed(text);
    while (!trimmed.empty() && std::isspace(static_cast<unsigned char>(trimmed.back())))
        trimmed.pop_back();

    std::string growid;
    std::string message;
    if (const std::size_t first_space = trimmed.find(' '); first_space != std::string::npos)
    {
        if (const std::size_t name_start = trimmed.find_first_not_of(' ', first_space); name_start != std::string::npos)
        {
            const std::size_t msg_sep = trimmed.find(' ', name_start);
            if (msg_sep == std::string::npos)
            {
                growid = trimmed.substr(name_start);
            }
            else
            {
                growid = trimmed.substr(name_start, msg_sep - name_start);
                if (const std::size_t msg_start = trimmed.find_first_not_of(' ', msg_sep); msg_start != std::string::npos)
                    message = trimmed.substr(msg_start);
            }
        }
    }

    if (growid.empty())
    {
        send_gameMessage(event.peer, {.message = "action|log\nmsg|Usage: /msg <`$full or first part of a name``> <`$your message``> - This will send a private message to someone anywhere in the universe.  If you don't include a message, you can just see if he/she is online or not."});
        return;
    }

    const std::string target_lower = to_lower(growid);
    ENetPeer *exact_match = nullptr;
    ENetPeer *prefix_match = nullptr;
    int prefix_count = 0;

    peers("", PeerSearch::EVERYONE, [&](ENetPeer *peer)
    {
        if (peer->data == nullptr) return;
        ::peer *pOthers = static_cast<::peer*>(peer->data);
        if (pOthers->user_id <= 0 || pOthers->growid.empty()) return;

        const std::string other_lower = to_lower(pOthers->growid);
        if (other_lower == target_lower)
        {
            exact_match = peer;
        }
        else if (target_lower.length() >= 5 && other_lower.starts_with(target_lower))
        {
            prefix_match = peer;
            ++prefix_count;
        }
    });

    ENetPeer *target_peer = exact_match;
    if (target_peer == nullptr && target_lower.length() >= 5)
    {
        if (prefix_count > 1)
        {
            on::ConsoleMessage(event.peer, std::format("`6>> More than one player matches `${}``. Please be more specific!``", growid));
            return;
        }
        if (prefix_count == 1)
            target_peer = prefix_match;
    }

    if (target_peer == nullptr)
    {
        std::string hint = (growid.length() < 5) ? " (you need to enter at least 5 letters if you meant a longer name!)" : "";
        send_gameMessage(event.peer, {.message = std::format("action|log\nmsg|`6>> `{}` is not online right now{}.``", growid, hint)});
        return;
    }

    ::peer *pTarget = static_cast<::peer*>(target_peer->data);
    if (message.empty())
    {
        on::ConsoleMessage(event.peer, std::format("`6>> `${}`` is online!``", pTarget->growid));
        return;
    }

    social::send_private_message(event, target_peer, message);
}
