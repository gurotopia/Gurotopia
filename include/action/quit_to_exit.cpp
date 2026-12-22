#include "pch.hpp"

#include "database/trade.hpp"
#include "onVariant/RequestWorldSelectMenu.hpp"
#include "onVariant/ConsoleMessage.hpp"

#include "quit_to_exit.hpp"

void action::quit_to_exit(ENetEvent& event, const std::string& header, bool skip_selection = false) 
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);

    if (pPeer->netid == 0) return; // @note already outside a world; ignore duplicate quit_to_exit packets.

    trade::cancel(event.peer);

    auto world = std::ranges::find(worlds, pPeer->recent_worlds.back(), &::world::name);
    if (world == worlds.end()) return; // @note peer was not in a world, therefore nothing to exit from.

    world->remove_access_offers(pPeer->user_id);

    std::string netid = std::format("netID|{}\n", pPeer->netid);
    std::string pId = std::format("pId|{}\n", pPeer->user_id); // @note this is found during OnSpawn 'eid', the value is the same for user_id.
    pPeer->netid = 0; // this will fix any packets being sent outside of world; this can also be used to check if peer is not in a world.

    std::vector<ENetPeer*> world_peers{};
    peers(world->name, PeerSearch::WORLD, [&pPeer, &world_peers](ENetPeer *peer) 
    {
        ::peer *pOthers = static_cast<::peer*>(peer->data);
        if (pOthers->user_id == pPeer->user_id) return;
        world_peers.emplace_back(peer);
    });

    std::string message = std::format("`5<{} left, `w{}`` others here>``", pPeer->display_growid, world_peers.size());
    for (ENetPeer *peer : world_peers)
    {
        on::ConsoleMessage(peer, message);
        send_varlist(peer, { "OnRemove", netid, pId }); // @todo
    }

    world->visitors = static_cast<u_char>(world_peers.size());
    if (world->visitors == 0)
    {
        world->save();
        worlds.erase(world); // @note only erase the world once nobody is left in it.
    }

    pPeer->display_growid = std::format("`w{}``", pPeer->growid);
    if (!skip_selection) on::RequestWorldSelectMenu(event);
}