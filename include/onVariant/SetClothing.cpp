#include "pch.hpp"

#include "SetClothing.hpp"

namespace
{
    void send_clothing_variant(ENetPeer &peer, const ::peer &target)
    {
        send_varlist(&peer, {
            "OnSetClothing",
            CL_Vec3f{target.clothing[clothing::HAIR], target.clothing[clothing::SHIRT], target.clothing[clothing::LEGS]},
            CL_Vec3f{target.clothing[clothing::FEET], target.clothing[clothing::FACE], target.clothing[clothing::HAND]},
            CL_Vec3f{target.clothing[clothing::BACK], target.clothing[clothing::HEAD], target.clothing[clothing::CHARM]},
            (target.state & S_GHOST) ? -140 : target.skin_color,
            CL_Vec3f{target.clothing[clothing::ANCES], 0.0f, 0.0f}
        }, target.netid);
    }

    ::gamePacket character_state(const ::peer &target)
    {
        return ::gamePacket {
            .type = 0x14 | ((0x808000 + target.punch_effect) << 8), // @note 0x8080{}14 - PACKET_SET_CHARACTER_STATE
            .netid = target.netid,
            .waterspeed = 125.0f,
            .id = target.state, // @note 04 invisible (only eyes/mouth), 08 no arms, 16 no face, 32 invisible (only legs/arms), 64 devil horns, 128 angel halo, 2048 frozen, 4096 gray skin?,8192 ducttape, 16384 Onion effect, 32768 stars effect, 65536 zombie, 131072 hit by lava, 262144 shadow effect, 524288 irradiated effect, 1048576 spotlight, 2097152 pineapple thingy
            .pos = ::pos{ 1200.0f, 200.0f }, // @todo magic numbers
            .speed = ::pos{ 250.0f, 1000.0f }, // @todo magic numbers
            .punch = ::pos{ target.hair_color, 0x00000000u } // @todo can this even be unsigned?
        };
    }
}

void on::SetClothing(ENetPeer *peer)
{
    ::peer *pPeer = static_cast<::peer*>(peer->data);

    if (!pPeer->recent_worlds.empty() && !pPeer->recent_worlds.back().empty())
    {
        const std::string &world_name = pPeer->recent_worlds.back();
        peers(world_name, PeerSearch::WORLD, [&](ENetPeer *p)
        {
            send_clothing_variant(*p, *pPeer);
        });
    }
    else
    {
        send_clothing_variant(*peer, *pPeer);
    }

    ::gamePacket gamePacket = character_state(*pPeer);
    send_gamePacket(*peer, gamePacket); // @todo handle for 'p'
}

void on::SetClothing(ENetPeer &peer, const ::peer &target)
{
    send_clothing_variant(peer, target);
    ::gamePacket gamePacket = character_state(target);
    send_data(peer, compress_state(gamePacket));
}

void on::ChangeSkin(ENetPeer *peer)
{
    ::peer *pPeer = static_cast<::peer*>(peer->data);
    VariantList vlist {
        "OnChangeSkin",
        (pPeer->state & S_GHOST) ? -140 : pPeer->skin_color
    };

    if (!pPeer->recent_worlds.empty() && !pPeer->recent_worlds.back().empty())
    {
        const std::string &world_name = pPeer->recent_worlds.back();
        peers(world_name, PeerSearch::WORLD, [&](ENetPeer *p)
        {
            send_varlist(p, vlist, pPeer->netid);
        });
    }
    else
    {
        send_varlist(peer, vlist, pPeer->netid);
    }
}