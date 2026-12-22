#include "pch.hpp"

#include "onVariant/ConsoleMessage.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <utility>

#include "vending.hpp"

namespace
{
    constexpr short WL_ID = 242;
    constexpr short DL_ID = 1796;
    constexpr short BGL_ID = 7188;
    constexpr int DL_VAL = 100;
    constexpr int BGL_VAL = 10000;
    constexpr int MAX_VEND_STOCK = 5000;
    constexpr int MAX_VEND_PRICE = 20000;
    constexpr int DIGIVEND_COST = 4000;

    bool parse_uint(const std::string &s, int &out)
    {
        if (s.empty() || s.size() > 7) return false;
        for (char c : s) if (!std::isdigit(c)) return false;
        out = atoi(s.c_str());
        return out >= 0;
    }

    bool is_vendable_item(short item_id)
    {
        if (item_id <= 0 || item_id >= items.size()) return false;
        const ::item &it = id_to_item(item_id);
        return it.type != type::FIST && it.type != type::WRENCH && it.type != type::LOCK && !(it.cat & CAT_UNTRADEABLE);
    }

    bool is_vending_owner(const ::peer &p, const ::world &w, const ::pos &pos, const ::vending &v)
    {
        if (p.role >= MODERATOR) return true;
        const int lock_owner = w.tile_owner_id(pos);
        if (lock_owner > 0) return p.user_id == lock_owner;
        return v.owner_id == 0 || p.user_id == v.owner_id;
    }

    int slot_qty(const std::vector<::slot> &slots, short id)
    {
        auto it = std::ranges::find(slots, id, &::slot::id);
        return (it != slots.end()) ? it->count : 0;
    }

    bool sim_apply(std::vector<::slot> &sim, int slot_size, short id, int delta)
    {
        if (delta == 0) return true;
        auto it = std::ranges::find(sim, id, &::slot::id);
        if (delta < 0)
        {
            if (it == sim.end() || it->count < -delta) return false;
            it->count += (short)delta;
            if (it->count == 0) sim.erase(it);
            return true;
        }
        if (it != sim.end())
        {
            if (it->count + delta > 200) return false;
            it->count += (short)delta;
            return true;
        }
        if (sim.size() >= slot_size) return false;
        sim.emplace_back(::slot{id, (short)delta});
        return true;
    }

    struct lock_delta
    {
        int wl{};
        int dl{};
        int bgl{};
    };

    bool plan_lock_payment(std::vector<::slot> &sim, int slot_size, int cost, lock_delta &out)
    {
        if (cost <= 0) return false;
        int have_wl = slot_qty(sim, WL_ID);
        int have_dl = slot_qty(sim, DL_ID);
        int have_bgl = slot_qty(sim, BGL_ID);
        if ((long long)have_wl + (long long)have_dl * DL_VAL + (long long)have_bgl * BGL_VAL < cost)
            return false;

        int rem = cost;
        int take_bgl = std::min(have_bgl, rem / BGL_VAL);
        rem -= take_bgl * BGL_VAL;
        have_bgl -= take_bgl;

        int take_dl = std::min(have_dl, rem / DL_VAL);
        rem -= take_dl * DL_VAL;
        have_dl -= take_dl;

        int take_wl = 0;
        int change = 0;
        if (rem <= have_wl)
        {
            take_wl = rem;
        }
        else if (have_dl > 0)
        {
            ++take_dl;
            change = DL_VAL - rem;
        }
        else if (have_bgl > 0)
        {
            ++take_bgl;
            change = BGL_VAL - rem;
        }
        else return false;

        int give_bgl = change / BGL_VAL; change %= BGL_VAL;
        int give_dl = change / DL_VAL; change %= DL_VAL;
        int give_wl = change;

        out.bgl = give_bgl - take_bgl;
        out.dl = give_dl - take_dl;
        out.wl = give_wl - take_wl;

        if (out.bgl < 0 && !sim_apply(sim, slot_size, BGL_ID, out.bgl)) return false;
        if (out.dl < 0 && !sim_apply(sim, slot_size, DL_ID, out.dl)) return false;
        if (out.wl < 0 && !sim_apply(sim, slot_size, WL_ID, out.wl)) return false;
        if (out.bgl > 0 && !sim_apply(sim, slot_size, BGL_ID, out.bgl)) return false;
        if (out.dl > 0 && !sim_apply(sim, slot_size, DL_ID, out.dl)) return false;
        if (out.wl > 0 && !sim_apply(sim, slot_size, WL_ID, out.wl)) return false;
        return true;
    }

    int fit_max_item(const std::vector<::slot> &slots, int slot_size, short id, int want)
    {
        if (want <= 0) return 0;
        auto it = std::ranges::find(slots, id, &::slot::id);
        if (it != slots.end()) return std::min(want, std::max(0, 200 - it->count));
        if (slots.size() >= slot_size) return 0;
        return std::min(want, 200);
    }

    void sync_peer_inv(ENetPeer *peer)
    {
        ::peer *pPeer = static_cast<::peer*>(peer->data);
        std::erase_if(pPeer->slots, [](const ::slot &s) { return s.count <= 0; });
        ENetEvent fake{.peer = peer};
        send_inventory_state(fake);
        pPeer->mysql_update_all();
    }

    void play_sfx(ENetPeer *peer, const std::string &file)
    {
        send_gameMessage(peer, {.message = std::format("action|play_sfx\nfile|{}\ndelayMS|0\n", file)});
    }

    std::string price_text(int price)
    {
        if (price > 0) return std::format("{} `wWorld Lock{}`o per item", price, price == 1 ? "" : "s");
        if (price < 0) return std::format("{} `witem{}`o per World Lock", -price, -price == 1 ? "" : "s");
        return "`4Not priced``";
    }

    std::string format_wls(int total)
    {
        int bgl = total / BGL_VAL; total %= BGL_VAL;
        int dl = total / DL_VAL; total %= DL_VAL;
        int wl = total;
        std::string out{};
        if (bgl > 0) out += std::format("{} Blue Gem Lock{}", bgl, bgl == 1 ? "" : "s");
        if (dl > 0) out += std::format("{}{} Diamond Lock{}", out.empty() ? "" : ", ", dl, dl == 1 ? "" : "s");
        if (wl > 0 || out.empty()) out += std::format("{}{} World Lock{}", out.empty() ? "" : ", ", wl, wl == 1 ? "" : "s");
        return out;
    }

    ::vending &ensure_vending(::world &w, const ::pos &pos, int owner_id)
    {
        if (::vending *v = w.vending_at(pos)) return *v;
        return w.vendings.emplace_back(::vending{.pos = pos, .owner_id = owner_id});
    }

    void give_locks_or_drop(ENetEvent &event, ::world &w, const ::pos &pos, int total_wl)
    {
        if (total_wl <= 0) return;
        ::peer *pPeer = static_cast<::peer*>(event.peer->data);
        int rem = total_wl;
        for (auto [id, val] : {std::pair{BGL_ID, BGL_VAL}, std::pair{DL_ID, DL_VAL}, std::pair{WL_ID, 1}})
        {
            int count = rem / val;
            rem %= val;
            while (count > 0)
            {
                int fit = fit_max_item(pPeer->slots, pPeer->slot_size, id, count);
                if (fit > 0)
                {
                    pPeer->emplace(::slot{id, (short)fit});
                    count -= fit;
                }
                else
                {
                    int chunk = std::min(count, 200);
                    add_drop(event, ::slot{id, (short)chunk}, pos.by_32(), w);
                    count -= chunk;
                }
            }
        }
    }

    void broadcast_vending_tile(ENetEvent &event, ::world &w, const ::pos &pos, ::block &b)
    {
        send_tile_update(event, ::gamePacket{.id = b.fg, .punch = pos}, b, w);
        w.save();
    }

    bool resolve_tile(ENetEvent &event, const ::hPipe &hPipe, ::world *&out_world, ::pos &out_pos, ::block *&out_block, const ::item *&out_item)
    {
        ::peer *pPeer = static_cast<::peer*>(event.peer->data);
        auto wit = std::ranges::find(worlds, pPeer->recent_worlds.back(), &::world::name);
        if (wit == worlds.end()) return false;

        int tx{}, ty{};
        if (!parse_uint(hPipe["tilex"], tx) || !parse_uint(hPipe["tiley"], ty)) return false;
        if (tx >= 100 || ty >= 60) return false;

        ::pos peer_tile = pPeer->pos.by_32(true);
        if (pPeer->role < MODERATOR && (std::abs(tx - peer_tile.x_int()) > 6 || std::abs(ty - peer_tile.y_int()) > 6))
            return false;

        ::block &b = wit->blocks[cord(tx, ty)];
        const ::item &it = id_to_item(b.fg);
        if (it.type != type::VENDING_MACHINE) return false;

        out_world = &*wit;
        out_pos = ::pos{tx, ty};
        out_block = &b;
        out_item = &it;
        return true;
    }
}

void open_vending_dialog(ENetEvent &event, ::world &world, const ::pos &pos, const ::item &tile_item)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    ::vending &v = ensure_vending(world, pos, world.tile_owner_id(pos));
    const bool owner = is_vending_owner(*pPeer, world, pos, v);

    std::string d = std::format(
        "set_default_color|`o\n"
        "add_label_with_icon|big|`w{}``|left|{}|\n"
        "add_spacer|small|\n"
        "embed_data|tilex|{}\n"
        "embed_data|tiley|{}\n",
        tile_item.raw_name, tile_item.id, pos.x_int(), pos.y_int()
    );

    if (owner)
    {
        if (v.item_id == 0 || v.count <= 0)
        {
            d += "add_textbox|This machine is empty.|left|\n";
            d += "add_item_picker|stockitem|`wPut an item in``|Choose an item to put in the machine!|\n";
            if (v.earned > 0)
            {
                d += std::format("add_textbox|Earned: `w{}``|left|\n", format_wls(v.earned));
                d += "add_button|withdraw|Withdraw Earnings|noflags|0|0|\n";
            }
            if (tile_item.id == 2978)
            {
                d += "add_smalltext|Upgrade to a DigiVend Machine for `44,000 Gems``.|left|\n";
                d += "add_button|upgradedigital|Upgrade to DigiVend|noflags|0|0|\n";
            }
            d += "add_spacer|small|\nend_dialog|vending|Close||\n";
        }
        else
        {
            const ::item &stocked = id_to_item(v.item_id);
            d += std::format("add_textbox|Selling: `w{}`` ({} / {} in stock)|left|\n", stocked.raw_name, v.count, MAX_VEND_STOCK);
            d += std::format("add_textbox|Price: {}|left|\n", price_text(v.price));
            if (v.earned > 0)
            {
                d += std::format("add_textbox|Earned: `w{}``|left|\n", format_wls(v.earned));
                d += "add_button|withdraw|Withdraw Earnings|noflags|0|0|\n";
            }
            d += "add_button|addstock|Add Stock|noflags|0|0|\n";
            d += "add_button|pullstock|Pull Stock|noflags|0|0|\n";
            d += std::format("add_text_input|setprice|Price|{}|5|\n", std::abs(v.price));
            d += std::format("add_checkbox|chk_peritem|World Locks per item|{}|\n", v.price > 0 ? 1 : 0);
            d += std::format("add_checkbox|chk_perlock|Items per World Lock|{}|\n", v.price < 0 ? 1 : 0);
            d += "add_spacer|small|\nend_dialog|vending|Close|Update|\n";
        }
    }
    else
    {
        if (v.item_id == 0 || v.count <= 0)
        {
            d += "add_textbox|This machine is empty.|left|\n";
            d += "add_spacer|small|\nend_dialog|vending|Close||\n";
        }
        else if (v.price == 0)
        {
            const ::item &stocked = id_to_item(v.item_id);
            d += std::format("add_textbox|Stocked with `w{}`` ({} in stock), but no price is set yet.|left|\n", stocked.raw_name, v.count);
            d += "add_spacer|small|\nend_dialog|vending|Close||\n";
        }
        else
        {
            const ::item &stocked = id_to_item(v.item_id);
            const int default_qty = (v.price < 0) ? -v.price : 1;
            d += std::format("add_textbox|Selling: `w{}`` ({} in stock)|left|\n", stocked.raw_name, v.count);
            d += std::format("add_textbox|Price: {}|left|\n", price_text(v.price));
            d += std::format("embed_data|expectitem|{}\n", v.item_id);
            d += std::format("embed_data|expectprice|{}\n", v.price);
            d += std::format("add_text_input|buycount|How many to buy?|{}|4|\n", default_qty);
            d += "add_spacer|small|\nend_dialog|vending|Cancel|Buy|\n";
        }
    }

    send_varlist(event.peer, { "OnDialogRequest", d });
}

void return_vending_contents(ENetEvent &event, ::world &world, const ::pos &pos)
{
    auto it = std::ranges::find_if(world.vendings, [&pos](const ::vending &v) {
        return v.pos.x_int() == pos.x_int() && v.pos.y_int() == pos.y_int();
    });
    if (it == world.vendings.end()) return;

    ::vending copy = *it;
    world.vendings.erase(it);

    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    int stock_rem = copy.count;
    while (copy.item_id > 0 && stock_rem > 0)
    {
        int fit = fit_max_item(pPeer->slots, pPeer->slot_size, (short)copy.item_id, stock_rem);
        if (fit > 0)
        {
            pPeer->emplace(::slot{(short)copy.item_id, (short)fit});
            stock_rem -= fit;
        }
        else
        {
            int chunk = std::min(stock_rem, 200);
            add_drop(event, ::slot{(short)copy.item_id, (short)chunk}, pos.by_32(), world);
            stock_rem -= chunk;
        }
    }
    give_locks_or_drop(event, world, pos, copy.earned);
    sync_peer_inv(event.peer);
    world.save();
}

void vending_dialog(ENetEvent &event, const ::hPipe &hPipe)
{
    ::world *w{};
    ::pos pos{};
    ::block *block{};
    const ::item *tile_item{};
    if (!resolve_tile(event, hPipe, w, pos, block, tile_item)) return;

    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    ::vending &v = ensure_vending(*w, pos, w->tile_owner_id(pos));
    const std::string btn = hPipe["buttonClicked"];

    if (is_vending_owner(*pPeer, *w, pos, v))
    {
        if (btn == "withdraw")
        {
            if (v.earned <= 0) return;
            std::vector<::slot> sim = pPeer->slots;
            int rem = v.earned;
            int w_bgl = 0, w_dl = 0, w_wl = 0;

            int try_bgl = rem / BGL_VAL;
            while (try_bgl > 0 && !sim_apply(sim, pPeer->slot_size, BGL_ID, try_bgl)) --try_bgl;
            if (try_bgl > 0) { w_bgl = try_bgl; rem -= try_bgl * BGL_VAL; }

            int try_dl = rem / DL_VAL;
            while (try_dl > 0 && !sim_apply(sim, pPeer->slot_size, DL_ID, try_dl)) --try_dl;
            if (try_dl > 0) { w_dl = try_dl; rem -= try_dl * DL_VAL; }

            int try_wl = rem;
            while (try_wl > 0 && !sim_apply(sim, pPeer->slot_size, WL_ID, try_wl)) --try_wl;
            if (try_wl > 0) { w_wl = try_wl; rem -= try_wl; }

            int withdrawn = w_bgl * BGL_VAL + w_dl * DL_VAL + w_wl;
            if (withdrawn <= 0)
            {
                on::ConsoleMessage(event.peer, "`4No room in your backpack to withdraw earnings.``");
                return;
            }
            v.earned -= withdrawn;
            pPeer->slots = std::move(sim);
            sync_peer_inv(event.peer);
            w->save();
            on::ConsoleMessage(event.peer, std::format("`2Withdrew {} from the Vending Machine.``", format_wls(withdrawn)));
            play_sfx(event.peer, "audio/secret.wav");
            return;
        }
        if (btn == "upgradedigital")
        {
            if (tile_item->id != 2978) return;
            if (pPeer->gems < DIGIVEND_COST)
            {
                on::ConsoleMessage(event.peer, "`4You need 4,000 Gems to upgrade to a DigiVend Machine.``");
                return;
            }
            pPeer->gems -= DIGIVEND_COST;
            block->fg = 9268;
            pPeer->mysql_update_all();
            broadcast_vending_tile(event, *w, pos, *block);
            on::ConsoleMessage(event.peer, "`2Upgraded to a DigiVend Machine!``");
            play_sfx(event.peer, "audio/secret.wav");
            return;
        }
        if (hPipe.contains("stockitem"))
        {
            if (v.item_id != 0 && v.count > 0) return;
            int item_id{};
            if (!parse_uint(hPipe["stockitem"], item_id) || !is_vendable_item((short)item_id))
            {
                on::ConsoleMessage(event.peer, "`4That item cannot be placed in a Vending Machine.``");
                return;
            }
            int have = slot_qty(pPeer->slots, (short)item_id);
            if (have <= 0) return;
            int put = std::min(have, MAX_VEND_STOCK);
            pPeer->emplace(::slot{(short)item_id, (short)-put});
            v.item_id = (u_int)item_id;
            v.count = put;
            v.price = 0;
            sync_peer_inv(event.peer);
            broadcast_vending_tile(event, *w, pos, *block);
            on::ConsoleMessage(event.peer, std::format("`2Stocked {} `w{}``. Set a price to start selling.``", put, id_to_item((u_short)item_id).raw_name));
            return;
        }
        if (btn == "addstock")
        {
            if (v.item_id == 0 || v.count <= 0) return;
            int have = slot_qty(pPeer->slots, (short)v.item_id);
            int room = MAX_VEND_STOCK - v.count;
            int add = std::min(have, room);
            if (add <= 0)
            {
                on::ConsoleMessage(event.peer, "`4No more stock to add or machine is full.``");
                return;
            }
            pPeer->emplace(::slot{(short)v.item_id, (short)-add});
            v.count += add;
            sync_peer_inv(event.peer);
            broadcast_vending_tile(event, *w, pos, *block);
            on::ConsoleMessage(event.peer, std::format("`2Added {} `w{}`` ({} in stock).``", add, id_to_item((u_short)v.item_id).raw_name, v.count));
            return;
        }
        if (btn == "pullstock")
        {
            if (v.item_id == 0 || v.count <= 0) return;
            int pull = fit_max_item(pPeer->slots, pPeer->slot_size, (short)v.item_id, v.count);
            if (pull <= 0)
            {
                on::ConsoleMessage(event.peer, "`4Your backpack has no room for that item.``");
                return;
            }
            const std::string item_name = id_to_item((u_short)v.item_id).raw_name;
            pPeer->emplace(::slot{(short)v.item_id, (short)pull});
            v.count -= pull;
            if (v.count == 0)
            {
                v.item_id = 0;
                v.price = 0;
            }
            sync_peer_inv(event.peer);
            broadcast_vending_tile(event, *w, pos, *block);
            on::ConsoleMessage(event.peer, std::format("`2Pulled {} `w{}`` from the machine.``", pull, item_name));
            return;
        }
        if (hPipe.contains("setprice"))
        {
            if (v.item_id == 0 || v.count <= 0) return;
            int val{};
            if (!parse_uint(hPipe["setprice"], val) || val > MAX_VEND_PRICE)
            {
                on::ConsoleMessage(event.peer, "`4Invalid price.``");
                return;
            }
            const bool per_lock = atoi(hPipe["chk_perlock"].c_str()) != 0;
            const bool per_item = atoi(hPipe["chk_peritem"].c_str()) != 0;
            if (val == 0) v.price = 0;
            else if (per_lock && !per_item) v.price = -val;
            else if (per_item && !per_lock) v.price = val;
            else v.price = (v.price < 0) ? -val : val;

            broadcast_vending_tile(event, *w, pos, *block);
            on::ConsoleMessage(event.peer, std::format("`2Updated price: {}``.``", price_text(v.price)));
            return;
        }
        return;
    }

    // Buyer path: validate offer snapshot and show confirmation dialog.
    if (v.item_id == 0 || v.count <= 0 || v.price == 0) return;
    int expect_item{}, buy_count{};
    if (!parse_uint(hPipe["expectitem"], expect_item) || expect_item != (int)v.item_id) return;
    if (!hPipe.contains("expectprice") || atoi(hPipe["expectprice"].c_str()) != v.price)
    {
        on::ConsoleMessage(event.peer, "`4The Vending Machine price changed. Please open it again.``");
        return;
    }
    if (!parse_uint(hPipe["buycount"], buy_count) || buy_count <= 0 || buy_count > v.count || buy_count > 200)
    {
        on::ConsoleMessage(event.peer, "`4Invalid purchase quantity.``");
        return;
    }
    if (v.price < 0 && (buy_count % (-v.price)) != 0)
    {
        on::ConsoleMessage(event.peer, std::format("`4Quantity must be a multiple of {}.``", -v.price));
        return;
    }

    const int cost = (v.price > 0) ? (buy_count * v.price) : (buy_count / (-v.price));
    const ::item &stocked = id_to_item((u_short)v.item_id);
    std::string d = std::format(
        "set_default_color|`o\n"
        "add_label_with_icon|big|`wConfirm Purchase``|left|{}|\n"
        "add_spacer|small|\n"
        "add_textbox|Buy `w{} {}`` for `w{}``?|left|\n"
        "embed_data|tilex|{}\n"
        "embed_data|tiley|{}\n"
        "embed_data|expectitem|{}\n"
        "embed_data|expectprice|{}\n"
        "embed_data|buycount|{}\n"
        "add_spacer|small|\n"
        "end_dialog|vending_buy|Cancel|Buy|\n",
        stocked.id, buy_count, stocked.raw_name, format_wls(cost),
        pos.x_int(), pos.y_int(), v.item_id, v.price, buy_count
    );
    send_varlist(event.peer, { "OnDialogRequest", d });
}

void vending_buy_dialog(ENetEvent &event, const ::hPipe &hPipe)
{
    ::world *w{};
    ::pos pos{};
    ::block *block{};
    const ::item *tile_item{};
    if (!resolve_tile(event, hPipe, w, pos, block, tile_item)) return;

    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    ::vending &v = ensure_vending(*w, pos, w->tile_owner_id(pos));
    if (v.item_id == 0 || v.count <= 0 || v.price == 0) return;

    int expect_item{}, buy_count{};
    if (!parse_uint(hPipe["expectitem"], expect_item) || expect_item != (int)v.item_id) return;
    if (!hPipe.contains("expectprice") || atoi(hPipe["expectprice"].c_str()) != v.price)
    {
        on::ConsoleMessage(event.peer, "`4The Vending Machine price changed. Purchase canceled.``");
        return;
    }
    if (!parse_uint(hPipe["buycount"], buy_count) || buy_count <= 0 || buy_count > v.count || buy_count > 200)
    {
        on::ConsoleMessage(event.peer, "`4Invalid or out-of-stock quantity.``");
        return;
    }
    if (v.price < 0 && (buy_count % (-v.price)) != 0) return;

    const long long cost64 = (v.price > 0) ? (long long)buy_count * v.price : buy_count / (-v.price);
    if (cost64 <= 0 || cost64 > 1000000) return;
    const int cost = (int)cost64;

    std::vector<::slot> sim = pPeer->slots;
    lock_delta delta{};
    if (!plan_lock_payment(sim, pPeer->slot_size, cost, delta))
    {
        on::ConsoleMessage(event.peer, "`4You don't have enough World Locks or backpack space for change.``");
        return;
    }
    if (!sim_apply(sim, pPeer->slot_size, (short)v.item_id, buy_count))
    {
        on::ConsoleMessage(event.peer, "`4You don't have enough backpack space for those items.``");
        return;
    }

    const std::string item_name = id_to_item((u_short)v.item_id).raw_name;
    pPeer->slots = std::move(sim);
    v.count -= buy_count;
    v.earned += cost;
    if (v.count == 0)
    {
        v.item_id = 0;
        v.price = 0;
    }

    sync_peer_inv(event.peer);
    broadcast_vending_tile(event, *w, pos, *block);
    play_sfx(event.peer, "audio/purchase.wav");
    peers(w->name, PeerSearch::WORLD, [&](ENetPeer *p)
    {
        on::ConsoleMessage(p, std::format("`o{} bought `w{} {}`` for `w{}``.``", pPeer->display_growid, buy_count, item_name, format_wls(cost)));
    });
}
