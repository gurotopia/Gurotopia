#include "pch.hpp"
#include "tools/return_msg.hpp"

#include "find.hpp"

void find(ENetEvent& event, const std::string_view text)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    if (pPeer->role < DEVELOPER) return unknown_command(event);

    send_varlist(event.peer, {
        "OnDialogRequest", 
        "set_default_color|`o\n"
        "add_text_input|n|Search: ||26|\n"
        "add_searchable_item_list||sourceType:allItems;listType:iconWithCustomLabel;resultLimit:30|n|\n"
        "add_quick_exit|\n"
        "end_dialog|find_item|||"
    });
}