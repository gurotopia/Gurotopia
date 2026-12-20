#pragma once

#include <string>
#include <vector>

namespace social
{
    enum class friend_req_result
    {
        sent,
        accepted_mutual,
        already_friends,
        already_pending,
        ignored,
        invalid
    };

    struct social_entry
    {
        int uid{};
        std::string growid{};
    };

    friend_req_result send_friend_request(int from_uid, int to_uid);
    bool accept_friend(int uid, int requester_uid);
    bool decline_or_remove_friend(int uid, int other_uid);
    bool is_friends(int u1, int u2);
    std::vector<social_entry> get_friends(int uid);
    std::vector<social_entry> get_pending_requests(int uid);

    bool set_ignore(int uid, int target_uid);
    bool remove_ignore(int uid, int target_uid);
    bool is_ignoring(int uid, int target_uid);
    std::vector<social_entry> get_ignored(int uid);

    int resolve_uid_by_growid(const std::string &growid);
    std::string resolve_growid_by_uid(int uid);
    ENetPeer *find_online_peer_by_uid(int uid);
    int count_online_friends(int uid);

    bool send_private_message(ENetEvent &event, ENetPeer *target_peer, const std::string &message);
}
