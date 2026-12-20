#include "pch.hpp"

#include "database/social.hpp"
#include "onVariant/ConsoleMessage.hpp"

#include <cctype>

#include "ignore.hpp"

namespace
{
    std::string parse_target_name(std::string_view text)
    {
        std::string trimmed(text);
        while (!trimmed.empty() && std::isspace(static_cast<unsigned char>(trimmed.back())))
            trimmed.pop_back();

        const std::size_t first_space = trimmed.find(' ');
        if (first_space == std::string::npos) return {};
        const std::size_t name_start = trimmed.find_first_not_of(' ', first_space);
        if (name_start == std::string::npos) return {};
        const std::size_t name_end = trimmed.find(' ', name_start);
        return (name_end == std::string::npos)
            ? trimmed.substr(name_start)
            : trimmed.substr(name_start, name_end - name_start);
    }
}

void command::ignore(ENetEvent& event, const std::string_view text)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    if (pPeer == nullptr || pPeer->user_id <= 0) return;

    const std::string target_name = parse_target_name(text);
    if (target_name.empty())
    {
        on::ConsoleMessage(event.peer, "`6>> Usage: /ignore <name>``");
        return;
    }

    const int target_uid = social::resolve_uid_by_growid(target_name);
    if (target_uid <= 0)
    {
        on::ConsoleMessage(event.peer, std::format("`6>> Player `${}`` was not found.``", target_name));
        return;
    }
    if (target_uid == pPeer->user_id)
    {
        on::ConsoleMessage(event.peer, "`6>> You cannot ignore yourself.``");
        return;
    }

    const std::string canonical_name = social::resolve_growid_by_uid(target_uid);
    const std::string &display_name = canonical_name.empty() ? target_name : canonical_name;

    if (social::is_ignoring(pPeer->user_id, target_uid))
    {
        on::ConsoleMessage(event.peer, std::format("`6>> You are already ignoring `${}``.``", display_name));
        return;
    }
    if (social::set_ignore(pPeer->user_id, target_uid))
        on::ConsoleMessage(event.peer, std::format("`6>> You are now ignoring `${}``.``", display_name));
    else
        on::ConsoleMessage(event.peer, std::format("`6>> Unable to ignore `${}``.``", display_name));
}

void command::unignore(ENetEvent& event, const std::string_view text)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    if (pPeer == nullptr || pPeer->user_id <= 0) return;

    const std::string target_name = parse_target_name(text);
    if (target_name.empty())
    {
        on::ConsoleMessage(event.peer, "`6>> Usage: /unignore <name>``");
        return;
    }

    const int target_uid = social::resolve_uid_by_growid(target_name);
    if (target_uid <= 0)
    {
        on::ConsoleMessage(event.peer, std::format("`6>> Player `${}`` was not found.``", target_name));
        return;
    }

    const std::string canonical_name = social::resolve_growid_by_uid(target_uid);
    const std::string &display_name = canonical_name.empty() ? target_name : canonical_name;

    if (social::remove_ignore(pPeer->user_id, target_uid))
        on::ConsoleMessage(event.peer, std::format("`6>> You are no longer ignoring `${}``.``", display_name));
    else
        on::ConsoleMessage(event.peer, std::format("`6>> You are not ignoring `${}``.``", display_name));
}
