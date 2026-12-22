#pragma once

extern void open_vending_dialog(ENetEvent &event, ::world &world, const ::pos &pos, const ::item &tile_item);
extern void return_vending_contents(ENetEvent &event, ::world &world, const ::pos &pos);
extern void vending_dialog(ENetEvent &event, const ::hPipe &hPipe);
extern void vending_buy_dialog(ENetEvent &event, const ::hPipe &hPipe);
