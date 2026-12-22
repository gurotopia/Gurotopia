#include "pch.hpp"

#include "TradeStatus.hpp"

void on::TradeStatus(ENetPeer *recipient, const ::peer &offerer, const std::vector<::slot> &offers, bool accepted, bool reset_locks)
{
    std::string add_slots;
    for (const ::slot &slot : offers)
    {
        add_slots += std::format("add_slot|{}|{}\n", slot.id, slot.count);
    }
    send_varlist(recipient, {
        "OnTradeStatus",
        offerer.netid,
        "",
        std::format("`o{}'s offer.``", offerer.display_growid),
        std::format(
            "{}"
            "locked|{}\n"
            "reset_locks|{}\n"
            "accepted|{}\n",
            add_slots, accepted ? "1" : "0", reset_locks ? "1" : "0", accepted ? "1" : "0")
    });
}
