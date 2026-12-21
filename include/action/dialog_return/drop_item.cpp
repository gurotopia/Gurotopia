#include "pch.hpp"

#include "database/trade.hpp"
#include "onVariant/ConsoleMessage.hpp"
#include "tools/random.hpp"

#include "drop_item.hpp"

void drop_item(ENetEvent& event, const ::hPipe &hPipe)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    if (trade::is_trading(pPeer->user_id)) return;

    auto world = std::ranges::find(worlds, pPeer->recent_worlds.back(), &::world::name);
    if (world == worlds.end()) return;

    const short itemID = atoi(hPipe["itemID"].c_str());
    if (id_to_item(itemID).cat & CAT_UNTRADEABLE) return;

    auto slot = std::ranges::find(pPeer->slots, itemID, &::slot::id);
    if (slot == pPeer->slots.end()) return; // @note you can only drop what you have
    const short count = static_cast<short>(std::clamp(atoi(hPipe["count"].c_str()), 0, static_cast<int>(slot->count)));
    if (count == 0) return;

    const float x_nabor = (pPeer->facing_left) ? pPeer->pos.x - 32 : pPeer->pos.x + 32; // @note peer's naboring tile (drop position)
    const ::pos drop_pos{
        x_nabor + RandomRange(0, 16),
        pPeer->pos.y + RandomRange(0, 16)
    };
    const ::pos tile_pos = drop_pos.by_32(true);

    int capacity = 0;
    for (const ::object &object : world->objects)
    {
        if (object.id == itemID && object.count < 200 && object.pos.by_32(true) == tile_pos)
            capacity += 200 - object.count;
    }
    if (world->objects.size() < MAX_WORLD_OBJECTS)
        capacity += static_cast<int>((MAX_WORLD_OBJECTS - world->objects.size()) * 200);

    if (capacity <= 0)
    {
        on::ConsoleMessage(event.peer, "This world has too many dropped items!");
        return;
    }

    const short drop_count = static_cast<short>(std::min<int>(count, capacity));
    modify_item_inventory(event, ::slot(itemID, -drop_count));
    add_object(event, {itemID, drop_count}, drop_pos, *world);
    if (drop_count < count)
        on::ConsoleMessage(event.peer, "This world has too many dropped items!");
}