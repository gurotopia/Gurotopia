#include "pch.hpp"

#include "onVariant/ConsoleMessage.hpp"

#include <algorithm>

#include "lock_edit.hpp"

namespace
{
    std::string username_of(int user_id)
    {
        if (user_id <= 0) return "DeletedUser";

        ::peer offline{};
        offline.user_id = user_id;
        std::string name = offline.mysql_select<std::string>("growid", "", true);
        return name.empty() ? "DeletedUser" : name;
    }

    void bubble(ENetEvent &event, const std::string &message)
    {
        ::peer *pPeer = static_cast<::peer*>(event.peer->data);
        send_varlist(event.peer, { "OnTalkBubble", pPeer->netid, message, 0u, 1u });
    }

    void bubble(ENetPeer *peer, const std::string &message)
    {
        ::peer *pOther = static_cast<::peer*>(peer->data);
        send_varlist(peer, { "OnTalkBubble", pOther->netid, message, 0u, 1u });
    }

    void play_sfx(ENetPeer *peer, const std::string &audio)
    {
        send_gameMessage(peer, {.message = std::format("action|play_sfx\nfile|{}\ndelayMS|0\n", audio)});
    }

    void play_positioned(ENetEvent &event, const std::string &audio)
    {
        ::peer *pPeer = static_cast<::peer*>(event.peer->data);
        peers(pPeer->recent_worlds.back(), PeerSearch::WORLD, [&](ENetPeer *peer)
        {
            send_varlist(peer, { "OnPlayPositioned", audio }, pPeer->netid);
        });
    }
}

void lock_edit(ENetEvent& event, const ::hPipe &hPipe)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);

    auto world = std::ranges::find(worlds, pPeer->recent_worlds.back(), &::world::name);
    if (world == worlds.end()) return;

    const int tilex = atoi(hPipe["tilex"].c_str());
    const int tiley = atoi(hPipe["tiley"].c_str());
    if (tilex < 0 || tilex >= 100 || tiley < 0 || tiley >= 60) return;

    ::pos pos(tilex, tiley);
    const int tile_index = cord(tilex, tiley);
    if (tile_index < 0 || tile_index >= static_cast<int>(world->blocks.size())) return;

    ::block &block = world->blocks[tile_index];
    const ::item &item = id_to_item(block.fg);
    if (item.type != type::LOCK) return;

    const bool is_world_lock = !is_tile_lock(item.id);
    ::tile_lock *tile_lock = (is_world_lock) ? nullptr : world->tile_lock_at(pos);

    if (is_world_lock)
    {
        if (world->owner != pPeer->user_id && !pPeer->role) return;

        const bool worldPublic = atoi(hPipe["WorldPublic"].c_str()) != 0;
        const bool noMusic = atoi(hPipe["NoMusic"].c_str()) != 0;
        int tempo = atoi(hPipe["Tempo"].c_str());
        if (tempo < 1) tempo = 1;
        const bool invisibleMusic = atoi(hPipe["InvisibleMusic"].c_str()) != 0;
        u_int entryLevel = static_cast<u_int>(std::clamp(atoi(hPipe["EntryLevel"].c_str()), 1, 125));
        u_int worldTimer = static_cast<u_int>(std::max(atoi(hPipe["WorldTimer"].c_str()), 0));

        if (worldPublic && !world->is_public)
        {
            peers(pPeer->recent_worlds.back(), PeerSearch::WORLD, [&pPeer, &item](ENetPeer *peer)
            {
                on::ConsoleMessage(peer, std::format("``{}`` has set the `${}`` to `$PUBLIC", pPeer->growid, item.raw_name));
            });
        }
        else if (!worldPublic && world->is_public)
        {
            peers(pPeer->recent_worlds.back(), PeerSearch::WORLD, [&pPeer, &item](ENetPeer *peer)
            {
                on::ConsoleMessage(peer, std::format("``{}`` has set the `${}`` to `4PRIVATE", pPeer->growid, item.raw_name));
            });
        }

        world->minimum_entry_level = entryLevel;
        if (invisibleMusic) world->lock_state |= DISABLE_MUSIC_RENDER;
        else world->lock_state &= ~DISABLE_MUSIC_RENDER;
        if (noMusic) world->lock_state |= DISABLE_MUSIC;
        else world->lock_state &= ~DISABLE_MUSIC;
        world->is_public = worldPublic;
        world->tempo = tempo;
        world->world_timer = worldTimer;

        if (worldPublic) block.state[2] |= S_PUBLIC;
        else block.state[2] &= ~S_PUBLIC;
    }
    else
    {
        if (!tile_lock) return;
        if (tile_lock->owner != pPeer->user_id && !pPeer->role) return;

        const bool areaPublic = atoi(hPipe["AreaPublic"].c_str()) != 0;
        bool ignoreEmptyAir = atoi(hPipe["IgnoreEmptyAir"].c_str()) != 0;
        bool airOnly = atoi(hPipe["AirOnly"].c_str()) != 0;

        if (item.id == 4994/*builder*/)
        {
            tile_lock->builder_only = atoi(hPipe["BuildingOnly"].c_str()) != 0;
            tile_lock->restrict_admins = atoi(hPipe["RestrictAdmins"].c_str()) != 0;
        }

        if (areaPublic) block.state[2] |= S_PUBLIC;
        else block.state[2] &= ~S_PUBLIC;

        if (ignoreEmptyAir && airOnly) airOnly = false;
        tile_lock->ignore_empty_air = ignoreEmptyAir;
        tile_lock->air_only = airOnly;

        if (hPipe["buttonClicked"] == "Reapply")
        {
            std::vector<int> cleared{};
            const bool completed = world->apply_tile_lock(*tile_lock, item.id, &cleared);
            for (int index : cleared)
            {
                if (index < 0 || index >= static_cast<int>(world->blocks.size())) continue;
                ::block &cleared_block = world->blocks[index];
                broadcast_tile_update(*world, ::gamePacket{
                    .id = cleared_block.fg,
                    .punch = {index % 100, index / 100}
                }, cleared_block);
            }
            if (completed)
                broadcast_lock_packet(*world, tile_lock->owner, item.id, pos, tile_lock->tiles);
            play_positioned(event, "audio/use_lock.wav");
        }
    }

    if (hPipe.contains("NewAdminNetID"))
    {
        const int netid = atoi(hPipe["NewAdminNetID"].c_str());
        if (netid == 0) return;

        if (!is_world_lock && !tile_lock) return;

        ::peer *target = nullptr;
        peers(pPeer->recent_worlds.back(), PeerSearch::WORLD, [&target, netid](ENetPeer *peer)
        {
            ::peer *pOthers = static_cast<::peer*>(peer->data);
            if (pOthers->netid == netid) target = pOthers;
        });

        if (!target)
        {
            bubble(event, "That player already left.");
            return;
        }
        if (target->user_id == pPeer->user_id)
        {
            bubble(event, "I already have access.");
            return;
        }

        std::vector<int> &access = (is_world_lock) ? world->access : tile_lock->access;
        if (std::ranges::find(access, target->user_id) != access.end())
        {
            bubble(event, "That player already has access.");
            return;
        }

        std::vector<int> &offers = (is_world_lock) ? world->access_offers : tile_lock->offers;
        if (std::ranges::find(offers, target->user_id) == offers.end())
            offers.emplace_back(target->user_id);

        bubble(event, std::format("``Offered `w{} ``access to lock.", target->display_growid));

        ENetPeer *target_peer = nullptr;
        for (ENetPeer *peer = host->peers, *end = peer + host->peerCount; peer != end; ++peer)
        {
            if (peer->state != ENET_PEER_STATE_CONNECTED) continue;
            ::peer *pOthers = static_cast<::peer*>(peer->data);
            if (pOthers == target)
            {
                target_peer = peer;
                break;
            }
        }
        if (target_peer)
        {
            on::ConsoleMessage(target_peer, std::format("`2{}`` wants to add you to a {}. Wrench yourself to accept.", pPeer->growid, item.raw_name));
            play_sfx(target_peer, "audio/secret.wav");
        }
    }
    else
    {
        std::vector<int> *access = (is_world_lock) ? &world->access : (tile_lock) ? &tile_lock->access : nullptr;
        if (!access) return;

        const std::vector<int> current = *access;
        for (int user_id : current)
        {
            const std::string key = std::format("LockAdmin#{}", user_id);
            if (!hPipe.contains(key)) continue;
            if (atoi(hPipe[key].c_str()) != 0) continue;
            auto it = std::ranges::find(*access, user_id);
            if (it == access->end()) break;

            const std::string username = username_of(user_id);

            for (ENetPeer *peer = host->peers, *end = peer + host->peerCount; peer != end; ++peer)
            {
                if (peer->state != ENET_PEER_STATE_CONNECTED) continue;
                ::peer *pOthers = static_cast<::peer*>(peer->data);
                if (pOthers->user_id != user_id) continue;
                if (pOthers->netid == 0 || pOthers->recent_worlds.back() != world->name) continue;

                bubble(peer, std::format("`w{}`` has `4removed`w your access from a ``{}`w.", pPeer->display_growid, item.raw_name));
                play_sfx(peer, "audio/dialog_cancel.wav");
            }

            peers(pPeer->recent_worlds.back(), PeerSearch::WORLD, [&username, &item](ENetPeer *peer)
            {
                on::ConsoleMessage(peer, std::format("``{} `owas removed from a `o{}`o.", username, item.raw_name));
            });

            access->erase(it);
        }
    }

    world->dirty = true;
    send_tile_update(event, {
        .id = block.fg,
        .punch = pos
    }, block, *world);
    world->save();
}

void remove_self_access(ENetEvent& event, const ::hPipe &hPipe)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);

    auto world = std::ranges::find(worlds, pPeer->recent_worlds.back(), &::world::name);
    if (world == worlds.end()) return;

    const int tilex = atoi(hPipe["tilex"].c_str());
    const int tiley = atoi(hPipe["tiley"].c_str());
    if (tilex < 0 || tilex >= 100 || tiley < 0 || tiley >= 60) return;

    ::pos pos(tilex, tiley);
    const int tile_index = cord(tilex, tiley);
    if (tile_index < 0 || tile_index >= static_cast<int>(world->blocks.size())) return;

    ::block &block = world->blocks[tile_index];
    const ::item &item = id_to_item(block.fg);
    if (item.type != type::LOCK) return;

    const bool is_world_lock = !is_tile_lock(item.id);
    std::vector<int> *access = (is_world_lock) ? &world->access : nullptr;
    if (!is_world_lock)
    {
        ::tile_lock *tile_lock = world->tile_lock_at(pos);
        if (!tile_lock) return;
        access = &tile_lock->access;
    }

    auto it = std::ranges::find(*access, pPeer->user_id);
    if (it == access->end()) return;

    peers(pPeer->recent_worlds.back(), PeerSearch::WORLD, [&pPeer, &item](ENetPeer *peer)
    {
        on::ConsoleMessage(peer, std::format("``{} `oremoved their access from a `o{}`o.", pPeer->growid, item.raw_name));
    });

    bubble(event, "`wI've removed my access!");
    access->erase(it);

    if (pPeer->user_id == world->owner)
        pPeer->display_growid = std::format("`2{}``", pPeer->growid);
    else if (std::ranges::find(world->access, pPeer->user_id) != world->access.end())
        pPeer->display_growid = std::format("`^{}``", pPeer->growid);
    else
        pPeer->display_growid = std::format("`w{}``", pPeer->growid);
    send_varlist(event.peer, { "OnNameChanged", pPeer->display_growid }, pPeer->netid);

    send_tile_update(event, {
        .id = block.fg,
        .punch = pos
    }, block, *world);
    world->save();
}
