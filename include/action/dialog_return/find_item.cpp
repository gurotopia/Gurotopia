#include "pch.hpp"

#include "onVariant/SetClothing.hpp"

#include "find_item.hpp"

void find_item(ENetEvent& event, const ::hPipe &hPipe)
{
    if (!event.peer || !event.peer->data) return;
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    if (pPeer->role < DEVELOPER) return;

    const auto parts = readch(hPipe["buttonClicked"], '_'); // e.g. searchableItemListButton_2_0_-1
    if (parts.size() < 2 || parts[1].empty()) return;

    int item_id = 0;
    try
    {
        item_id = std::stoi(parts[1]);
    }
    catch (...)
    {
        return;
    }
    if (item_id < 1 || item_id >= static_cast<int>(items.size())) return;

    modify_item_inventory(event, ::slot(static_cast<short>(item_id), 200));
}