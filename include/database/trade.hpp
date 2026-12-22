#pragma once

namespace trade
{
    struct side
    {
        int user_id{};
        int netid{};
        std::vector<::slot> offers{};
        bool accepted{};
        bool confirmed{};
    };

    struct session
    {
        std::string world{};
        side a{};
        side b{};
    };

    extern bool is_trading(int user_id);
    extern void start(ENetPeer *initiator, ENetPeer *target);
    extern void sync_status(ENetPeer *peer);
    extern void add_offer(ENetPeer *peer, short item_id, short count);
    extern void remove_offer(ENetPeer *peer, short item_id);
    extern void accept(ENetPeer *peer, bool accepted);
    extern void confirm(ENetPeer *peer);
    extern void cancel(ENetPeer *peer, const std::string &reason = "");
}
