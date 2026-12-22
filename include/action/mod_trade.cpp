#include "pch.hpp"

#include "database/trade.hpp"
#include "tools/create_dialog.hpp"

#include "mod_trade.hpp"

void action::mod_trade(ENetEvent& event, const std::string& header) 
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    if (!trade::is_trading(pPeer->user_id)) return;

    const std::vector<std::string> pipes = readch(header, '|');
    if (pipes.size() < 4) return;

    const ::item &item = id_to_item(atoi(pipes[3].c_str()));
    if (item.id == 0 || item.type == type::FIST || item.type == type::WRENCH || (item.cat & CAT_UNTRADEABLE)) return;

    for (const ::slot &slot : pPeer->slots)
        if (slot.id == item.id && slot.count > 0) 
        {
            send_varlist(event.peer, { 
                "OnDialogRequest", 
                create_dialog()
                    .set_default_color("`o")
                    .add_label_with_icon("big", std::format("`2Trade`` `w{}``", item.raw_name), item.id)
                    .add_textbox("`2Trade how many?``")
                    .add_text_input("count", "", slot.count, 5)
                    .embed_data("itemID", item.id)
                    .end_dialog("trade_item")
            });
            return;
        }
}
