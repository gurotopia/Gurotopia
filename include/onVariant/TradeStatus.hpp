#pragma once

namespace on
{
    extern void TradeStatus(ENetPeer *recipient, const ::peer &offerer, const std::vector<::slot> &offers, bool accepted, bool reset_locks);
}
