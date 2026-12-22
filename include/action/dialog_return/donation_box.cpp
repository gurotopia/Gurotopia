#include "pch.hpp"

#include "onVariant/ConsoleMessage.hpp"
#include "tools/string.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <utility>

#include "donation_box.hpp"

namespace
{
    constexpr short WL_ID = 242;
    constexpr short DL_ID = 1796;
    constexpr short BGL_ID = 7188;
    constexpr int DL_VAL = 100;
    constexpr int BGL_VAL = 10000;
    constexpr int MAX_DONATION = 1000000;

    bool parse_uint(const std::string &s, int &out)
    {
        if (s.empty() || s.size() > 7) return false;
        for (char c : s) if (!std::isdigit(c)) return false;
        out = atoi(s.c_str());
        return out >= 0;
    }

    bool is_box_owner(const ::peer &p, const ::world &w, const ::pos &pos, const ::donation_box &box)
    {
        if (p.role >= MODERATOR) return true;
        const int lock_owner = w.tile_owner_id(pos);
        if (lock_owner > 0) return p.user_id == lock_owner;
        return box.owner_id == 0 || p.user_id == box.owner_id;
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

    bool plan_lock_payment(std::vector<::slot> &sim, int slot_size, int cost)
    {
        if (cost <= 0 || cost > MAX_DONATION) return false;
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

        int d_bgl = give_bgl - take_bgl;
        int d_dl = give_dl - take_dl;
        int d_wl = give_wl - take_wl;

        if (d_bgl < 0 && !sim_apply(sim, slot_size, BGL_ID, d_bgl)) return false;
        if (d_dl < 0 && !sim_apply(sim, slot_size, DL_ID, d_dl)) return false;
        if (d_wl < 0 && !sim_apply(sim, slot_size, WL_ID, d_wl)) return false;
        if (d_bgl > 0 && !sim_apply(sim, slot_size, BGL_ID, d_bgl)) return false;
        if (d_dl > 0 && !sim_apply(sim, slot_size, DL_ID, d_dl)) return false;
        if (d_wl > 0 && !sim_apply(sim, slot_size, WL_ID, d_wl)) return false;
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

    ::donation_box &ensure_box(::world &w, const ::pos &pos, int owner_id)
    {
        if (::donation_box *box = w.donation_box_at(pos)) return *box;
        return w.donations.emplace_back(::donation_box{.pos = pos, .owner_id = owner_id});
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
}

void open_donation_box_dialog(ENetEvent &event, ::world &world, const ::pos &pos, const ::item &tile_item)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    ::donation_box &box = ensure_box(world, pos, world.tile_owner_id(pos));
    const bool owner = is_box_owner(*pPeer, world, pos, box);
    const int display_owner = (world.tile_owner_id(pos) > 0) ? world.tile_owner_id(pos) : box.owner_id;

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
        d += std::format("add_textbox|Donated balance: `w{}``|left|\n", format_wls(box.balance));
        if (box.balance > 0)
            d += "add_button|collect|Collect Donations|noflags|0|0|\n";
        d += "add_text_input|amount|World Locks to donate|1|5|\n";
        d += "add_spacer|small|\nend_dialog|donation_box|Cancel|Donate|\n";
    }
    else
    {
        if (display_owner > 0)
            d += std::format("add_textbox|Donate World Locks to `w{}``!|left|\n", username_of(display_owner));
        else
            d += "add_textbox|Donate World Locks to this Donation Box!|left|\n";
        d += "add_text_input|amount|World Locks to donate|1|5|\n";
        d += "add_spacer|small|\nend_dialog|donation_box|Cancel|Donate|\n";
    }

    send_varlist(event.peer, { "OnDialogRequest", d });
}

void return_donation_box_contents(ENetEvent &event, ::world &world, const ::pos &pos)
{
    auto it = std::ranges::find_if(world.donations, [&pos](const ::donation_box &box) {
        return box.pos.x_int() == pos.x_int() && box.pos.y_int() == pos.y_int();
    });
    if (it == world.donations.end()) return;

    const int balance = it->balance;
    world.donations.erase(it);

    give_locks_or_drop(event, world, pos, balance);
    sync_peer_inv(event.peer);
    world.save();
}

void donation_box_dialog(ENetEvent &event, const ::hPipe &hPipe)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    auto wit = std::ranges::find(worlds, pPeer->recent_worlds.back(), &::world::name);
    if (wit == worlds.end()) return;

    int tx{}, ty{};
    if (!parse_uint(hPipe["tilex"], tx) || !parse_uint(hPipe["tiley"], ty)) return;
    if (tx >= 100 || ty >= 60) return;

    ::pos peer_tile = pPeer->pos.by_32(true);
    if (pPeer->role < MODERATOR && (std::abs(tx - peer_tile.x_int()) > 6 || std::abs(ty - peer_tile.y_int()) > 6))
        return;

    ::pos pos{tx, ty};
    ::block &block = wit->blocks[cord(tx, ty)];
    if (id_to_item(block.fg).type != type::DONATION_BOX) return;

    ::donation_box &box = ensure_box(*wit, pos, wit->tile_owner_id(pos));
    if (hPipe["buttonClicked"] == "collect")
    {
        if (!is_box_owner(*pPeer, *wit, pos, box))
        {
            on::ConsoleMessage(event.peer, "`4Only the owner can collect donations from this box.``");
            return;
        }
        if (box.balance <= 0) return;

        std::vector<::slot> sim = pPeer->slots;
        int rem = box.balance;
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

        int collected = w_bgl * BGL_VAL + w_dl * DL_VAL + w_wl;
        if (collected <= 0)
        {
            on::ConsoleMessage(event.peer, "`4No room in your backpack to collect donations.``");
            return;
        }

        box.balance -= collected;
        pPeer->slots = std::move(sim);
        sync_peer_inv(event.peer);
        wit->save();
        on::ConsoleMessage(event.peer, std::format("`2Collected {} from the Donation Box.``", format_wls(collected)));
        play_sfx(event.peer, "audio/secret.wav");
        return;
    }

    int amount{};
    if (!parse_uint(hPipe["amount"], amount) || amount <= 0 || amount > MAX_DONATION)
    {
        on::ConsoleMessage(event.peer, "`4Invalid donation amount.``");
        return;
    }
    if ((long long)box.balance + amount > MAX_DONATION)
    {
        on::ConsoleMessage(event.peer, "`4This Donation Box cannot hold that many World Locks.``");
        return;
    }

    std::vector<::slot> sim = pPeer->slots;
    if (!plan_lock_payment(sim, pPeer->slot_size, amount))
    {
        on::ConsoleMessage(event.peer, "`4You don't have enough World Locks or backpack space for change.``");
        return;
    }

    pPeer->slots = std::move(sim);
    box.balance += amount;
    sync_peer_inv(event.peer);
    wit->save();
    play_sfx(event.peer, "audio/purchase.wav");
    peers(wit->name, PeerSearch::WORLD, [&](ENetPeer *p)
    {
        on::ConsoleMessage(p, std::format("`o{} donated `w{}`` to the Donation Box!``", pPeer->display_growid, format_wls(amount)));
    });
}
