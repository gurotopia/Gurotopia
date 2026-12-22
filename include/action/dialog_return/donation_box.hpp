#pragma once

extern void open_donation_box_dialog(ENetEvent &event, ::world &world, const ::pos &pos, const ::item &tile_item);
extern void return_donation_box_contents(ENetEvent &event, ::world &world, const ::pos &pos);
extern void donation_box_dialog(ENetEvent &event, const ::hPipe &hPipe);
