#include "pch.hpp"

#include "onVariant/BillboardChange.hpp"

#include <algorithm>

#include "billboard_edit.hpp"

void billboard_edit(ENetEvent& event, const ::hPipe &hPipe)
{
    if (!event.peer || !event.peer->data) return;
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);

    const int billboard_item = atoi(hPipe["billboard_item"].c_str());
    if (billboard_item != 0 && (billboard_item < 0 || billboard_item >= static_cast<int>(items.size()))) return;

    pPeer->billboard.id = static_cast<short>(billboard_item);
    pPeer->billboard.show = atoi(hPipe["billboard_toggle"].c_str());
    pPeer->billboard.isBuying = atoi(hPipe["billboard_buying_toggle"].c_str());
    pPeer->billboard.perItem = atoi(hPipe["chk_peritem"].c_str());
    pPeer->billboard.price = std::clamp(atoi(hPipe["setprice"].c_str()), 1, 200);

    on::BillboardChange(event);
}