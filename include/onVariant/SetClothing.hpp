#pragma once

namespace on
{
    extern void SetClothing(ENetPeer *peer);
    extern void SetClothing(ENetPeer &peer, const ::peer &target);
    extern void ChangeSkin(ENetPeer *peer);
}
