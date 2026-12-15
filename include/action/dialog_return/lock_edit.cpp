#include "pch.hpp"

#include "onVariant/ConsoleMessage.hpp"

#include "lock_edit.hpp"

void lock_edit(ENetEvent& event, const ::hPipe &hPipe)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);

    auto world = std::ranges::find(worlds, pPeer->recent_worlds.back(), &::world::name);
    if (world == worlds.end()) return;

    if (world->owner != pPeer->user_id) return; // @note only the owner can change the lock

    ::pos pos(
        atoi(hPipe["tilex"].c_str()),
        atoi(hPipe["tiley"].c_str())
    );
    if (cord(pos.x, pos.y) >= world->blocks.size()) return;

    ::block &block = world->blocks[cord(pos.x, pos.y)];

    if (get_type(id_to_item(block.fg)) != type::LOCK) return;

    if (int netid = atoi(hPipe["playerNetID"].c_str()); netid != 0)
    {
        if (netid == pPeer->netid) // @note nice thing about this is pPeer will always be the owner!
        {
            send_varlist(event.peer, { "OnTalkBubble", pPeer->netid, "I already have access!", 0u, 0u });
            return;
        }
        peers(pPeer->recent_worlds.back(), PeerSearch::WORLD, [&event, &world, netid](ENetPeer *p) 
        {
            ::peer *peer = static_cast<::peer*>(p->data);
            if (peer->netid == netid)
            {
                send_varlist(event.peer, { "OnTalkBubble", peer->netid, std::format("Offered {} access to lock.", peer->display_growid), 0u, 0u });
                world->access_offer.emplace_back(peer->user_id);
                return; // lambda
            }
        });
    }
    world->is_public = atoi(hPipe["checkbox_public"].c_str());

    /* disable music */
    if (atoi(hPipe["checkbox_disable_music"].c_str()) != 0)
        world->lock_state |= DISABLE_MUSIC;
    else world->lock_state &= ~DISABLE_MUSIC;
    
    world->minimum_entry_level = atoi(hPipe["minimum_entry_level"].c_str());

    if (world->is_public) 
         block.state[2] |= S_PUBLIC;
    else block.state[2] &= ~S_PUBLIC;
    on::ConsoleMessage(event.peer, std::format("`2{}`` has set the `$World Lock`` to {}``", pPeer->growid, (block.state[2] & S_PUBLIC) ? "`$PUBLIC" : "`4PRIVATE"));

    send_tile_update(event, {
        .id = block.fg,
        .punch = pos
    }, block, *world);
}