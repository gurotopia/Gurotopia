#include "pch.hpp"

#include "onVariant/ConsoleMessage.hpp"
#include "onVariant/TradeStatus.hpp"
#include "onVariant/SetClothing.hpp"
#include "tools/create_dialog.hpp"

#include "trade.hpp"

namespace
{
    std::vector<trade::session> sessions{};

    std::vector<trade::session>::iterator find_session(int user_id)
    {
        if (user_id <= 0) return sessions.end();
        return std::ranges::find_if(sessions, [user_id](const trade::session &s) {
            return s.a.user_id == user_id || s.b.user_id == user_id;
        });
    }

    bool is_side_a(const trade::session &s, int user_id)
    {
        return s.a.user_id == user_id;
    }

    ENetPeer *find_world_peer(const std::string &world, int user_id, int netid)
    {
        if (world.empty() || user_id <= 0 || netid <= 0) return {};
        ENetPeer *found{};
        peers(world, PeerSearch::WORLD, [&](ENetPeer *p)
        {
            ::peer *pOthers = static_cast<::peer*>(p->data);
            if (pOthers->user_id == user_id && pOthers->netid == netid) found = p;
        });
        return found;
    }

    bool is_tradeable_item(short item_id)
    {
        if (item_id <= 0 || item_id >= items.size()) return false;
        const ::item &item = id_to_item(item_id);
        return item.type != type::FIST && item.type != type::WRENCH && !(item.cat & CAT_UNTRADEABLE);
    }

    bool validate_offers(const ::peer &p, const std::vector<::slot> &offers)
    {
        for (const ::slot &offer : offers)
        {
            if (offer.count <= 0 || offer.count > 200 || !is_tradeable_item(offer.id)) return false;
            auto it = std::ranges::find(p.slots, offer.id, &::slot::id);
            if (it == p.slots.end() || it->count < offer.count) return false;
        }
        return true;
    }

    bool can_apply_swap(const ::peer &p, const std::vector<::slot> &give, const std::vector<::slot> &receive)
    {
        std::vector<::slot> sim = p.slots;
        for (const ::slot &g : give)
        {
            auto it = std::ranges::find(sim, g.id, &::slot::id);
            if (it == sim.end() || it->count < g.count) return false;
            it->count -= g.count;
            if (it->count == 0) sim.erase(it);
        }
        for (const ::slot &r : receive)
        {
            auto it = std::ranges::find(sim, r.id, &::slot::id);
            if (it != sim.end())
            {
                if (it->count + r.count > 200) return false;
                it->count += r.count;
            }
            else
            {
                if (sim.size() >= p.slot_size) return false;
                sim.emplace_back(r);
            }
        }
        return true;
    }

    void apply_swap(ENetPeer *peer, const std::vector<::slot> &give, const std::vector<::slot> &receive)
    {
        ::peer *pPeer = static_cast<::peer*>(peer->data);
        bool clothing_changed{};

        for (const ::slot &g : give)
        {
            const ::item &item = id_to_item(g.id);
            const bool was_worn = item.cloth_type != clothing::NONE && pPeer->clothing[item.cloth_type] == g.id;
            pPeer->emplace(::slot{g.id, (short)-g.count});
            if (was_worn && pPeer->clothing[item.cloth_type] == 0) clothing_changed = true;
        }
        std::erase_if(pPeer->slots, [](const ::slot &s) { return s.count <= 0; });

        for (const ::slot &r : receive)
            pPeer->emplace(r);

        ENetEvent fake{.peer = peer};
        send_inventory_state(fake);
        if (clothing_changed) on::SetClothing(peer);
        pPeer->mysql_update_all();
    }

    void play_sfx(ENetPeer *peer, const std::string &file)
    {
        send_gameMessage(peer, {.message = std::format("action|play_sfx\nfile|{}\ndelayMS|0\n", file)});
    }

    void send_both_status(const trade::session &s, ENetPeer *peer_a, ENetPeer *peer_b, bool reset_locks)
    {
        ::peer *pA = static_cast<::peer*>(peer_a->data);
        ::peer *pB = static_cast<::peer*>(peer_b->data);

        on::TradeStatus(peer_a, *pB, s.b.offers, s.b.accepted, reset_locks);
        on::TradeStatus(peer_a, *pA, s.a.offers, s.a.accepted, reset_locks);
        on::TradeStatus(peer_b, *pA, s.a.offers, s.a.accepted, reset_locks);
        on::TradeStatus(peer_b, *pB, s.b.offers, s.b.accepted, reset_locks);
    }

    void notify_deal_changed(ENetPeer *peer_a, ENetPeer *peer_b)
    {
        for (ENetPeer *p : {peer_a, peer_b})
        {
            send_varlist(p, { "OnTextOverlay", "The deal has changed" });
            play_sfx(p, "audio/tile_removed.wav");
        }
    }

    std::string format_offer_list(const std::vector<::slot> &offers)
    {
        if (offers.empty()) return "Nothing";
        std::string out{};
        for (std::size_t i = 0; i < offers.size(); ++i)
        {
            if (i > 0) out += ", ";
            out += std::format("{} `w{}``", offers[i].count, id_to_item(offers[i].id).raw_name);
        }
        return out;
    }

    void send_confirm_dialog(ENetPeer *peer, const ::peer &other, const std::vector<::slot> &give, const std::vector<::slot> &receive)
    {
        send_varlist(peer, {
            "OnDialogRequest",
            ::create_dialog()
                .set_default_color("`o")
                .add_label_with_icon("big", "`wConfirm Trade``", 18)
                .add_spacer("small")
                .add_textbox(std::format("`oTrading with {}``", other.display_growid))
                .add_textbox(std::format("`4You give:`` {}", format_offer_list(give)))
                .add_textbox(std::format("`2You receive:`` {}", format_offer_list(receive)))
                .add_spacer("small")
                .end_dialog("trade_confirm", "Cancel", "Do The Trade!")
        });
    }

    void close_session(trade::session s, const std::string &msg_a, const std::string &msg_b, const std::string &sfx = "")
    {
        if (ENetPeer *peer_a = find_world_peer(s.world, s.a.user_id, s.a.netid))
        {
            send_varlist(peer_a, { "OnForceTradeEnd" });
            if (!msg_a.empty()) on::ConsoleMessage(peer_a, msg_a);
            if (!sfx.empty()) play_sfx(peer_a, sfx);
        }
        if (ENetPeer *peer_b = find_world_peer(s.world, s.b.user_id, s.b.netid))
        {
            send_varlist(peer_b, { "OnForceTradeEnd" });
            if (!msg_b.empty()) on::ConsoleMessage(peer_b, msg_b);
            if (!sfx.empty()) play_sfx(peer_b, sfx);
        }
    }

    bool resolve_pair(ENetPeer *peer, std::vector<trade::session>::iterator &it, ENetPeer *&peer_a, ENetPeer *&peer_b)
    {
        ::peer *pPeer = static_cast<::peer*>(peer->data);
        it = find_session(pPeer->user_id);
        if (it == sessions.end()) return false;

        peer_a = find_world_peer(it->world, it->a.user_id, it->a.netid);
        peer_b = find_world_peer(it->world, it->b.user_id, it->b.netid);
        if (!peer_a || !peer_b)
        {
            trade::session copy = *it;
            sessions.erase(it);
            close_session(copy, "`oTrade canceled.``", "`oTrade canceled.``");
            return false;
        }
        return true;
    }
}

bool trade::is_trading(int user_id)
{
    return find_session(user_id) != sessions.end();
}

void trade::start(ENetPeer *initiator, ENetPeer *target)
{
    ::peer *pInit = static_cast<::peer*>(initiator->data);
    ::peer *pTarg = static_cast<::peer*>(target->data);
    if (pInit->user_id == pTarg->user_id) return;

    const std::string &world = pInit->recent_worlds.back();
    if (world.empty() || world != pTarg->recent_worlds.back()) return;
    if (pInit->netid <= 0 || pTarg->netid <= 0) return;

    if (is_trading(pInit->user_id) || is_trading(pTarg->user_id))
    {
        on::ConsoleMessage(initiator, "`oOne of you is already trading.``");
        return;
    }

    sessions.emplace_back(session{
        .world = world,
        .a = { .user_id = pInit->user_id, .netid = pInit->netid },
        .b = { .user_id = pTarg->user_id, .netid = pTarg->netid }
    });

    send_varlist(initiator, { "OnStartTrade", pTarg->display_growid, pTarg->netid });
    send_varlist(target, { "OnStartTrade", pInit->display_growid, pInit->netid });
}

void trade::sync_status(ENetPeer *peer)
{
    std::vector<session>::iterator it;
    ENetPeer *peer_a{}, *peer_b{};
    if (!resolve_pair(peer, it, peer_a, peer_b)) return;
    send_both_status(*it, peer_a, peer_b, false);
}

void trade::add_offer(ENetPeer *peer, short item_id, short count)
{
    if (count <= 0 || count > 200 || !is_tradeable_item(item_id)) return;

    std::vector<session>::iterator it;
    ENetPeer *peer_a{}, *peer_b{};
    if (!resolve_pair(peer, it, peer_a, peer_b)) return;

    ::peer *pPeer = static_cast<::peer*>(peer->data);
    if (pPeer->have_slot(::slot{item_id, 1}) < count) return;

    side &mine = is_side_a(*it, pPeer->user_id) ? it->a : it->b;
    auto existing = std::ranges::find(mine.offers, item_id, &::slot::id);
    if (existing != mine.offers.end())
    {
        existing->count = count;
    }
    else
    {
        if (mine.offers.size() >= 4) return;
        mine.offers.emplace_back(::slot{item_id, count});
    }

    it->a.accepted = it->b.accepted = false;
    it->a.confirmed = it->b.confirmed = false;
    send_both_status(*it, peer_a, peer_b, true);
    notify_deal_changed(peer_a, peer_b);
}

void trade::remove_offer(ENetPeer *peer, short item_id)
{
    std::vector<session>::iterator it;
    ENetPeer *peer_a{}, *peer_b{};
    if (!resolve_pair(peer, it, peer_a, peer_b)) return;

    ::peer *pPeer = static_cast<::peer*>(peer->data);
    side &mine = is_side_a(*it, pPeer->user_id) ? it->a : it->b;
    auto existing = std::ranges::find(mine.offers, item_id, &::slot::id);
    if (existing == mine.offers.end()) return;

    mine.offers.erase(existing);
    it->a.accepted = it->b.accepted = false;
    it->a.confirmed = it->b.confirmed = false;
    send_both_status(*it, peer_a, peer_b, true);
    notify_deal_changed(peer_a, peer_b);
}

void trade::accept(ENetPeer *peer, bool accepted)
{
    std::vector<session>::iterator it;
    ENetPeer *peer_a{}, *peer_b{};
    if (!resolve_pair(peer, it, peer_a, peer_b)) return;

    ::peer *pPeer = static_cast<::peer*>(peer->data);
    side &mine = is_side_a(*it, pPeer->user_id) ? it->a : it->b;
    if (accepted && !validate_offers(*pPeer, mine.offers))
    {
        trade::cancel(peer, "Trade canceled because an offered item is no longer valid.");
        return;
    }

    mine.accepted = accepted;
    mine.confirmed = false;
    if (!accepted)
    {
        it->a.confirmed = false;
        it->b.confirmed = false;
    }

    send_both_status(*it, peer_a, peer_b, false);
    if (it->a.accepted && it->b.accepted)
    {
        ::peer *pA = static_cast<::peer*>(peer_a->data);
        ::peer *pB = static_cast<::peer*>(peer_b->data);
        send_confirm_dialog(peer_a, *pB, it->a.offers, it->b.offers);
        send_confirm_dialog(peer_b, *pA, it->b.offers, it->a.offers);
    }
}

void trade::confirm(ENetPeer *peer)
{
    std::vector<session>::iterator it;
    ENetPeer *peer_a{}, *peer_b{};
    if (!resolve_pair(peer, it, peer_a, peer_b)) return;
    if (!it->a.accepted || !it->b.accepted) return;

    ::peer *pPeer = static_cast<::peer*>(peer->data);
    const bool side_a = is_side_a(*it, pPeer->user_id);
    side &mine = side_a ? it->a : it->b;
    side &other = side_a ? it->b : it->a;
    if (mine.confirmed) return;

    mine.confirmed = true;
    if (!other.confirmed)
    {
        ::peer *pOther = static_cast<::peer*>((side_a ? peer_b : peer_a)->data);
        on::ConsoleMessage(peer, std::format("`oWaiting for {} to confirm the trade.``", pOther->display_growid));
        return;
    }

    // Copy and remove the session before touching inventories so duplicate confirms cannot re-enter.
    session s = *it;
    sessions.erase(it);

    ::peer *pA = static_cast<::peer*>(peer_a->data);
    ::peer *pB = static_cast<::peer*>(peer_b->data);

    if (!validate_offers(*pA, s.a.offers) || !validate_offers(*pB, s.b.offers))
    {
        close_session(s, "`4Trade canceled: offered items are no longer available.``",
                         "`4Trade canceled: offered items are no longer available.``");
        return;
    }
    if (!can_apply_swap(*pA, s.a.offers, s.b.offers) || !can_apply_swap(*pB, s.b.offers, s.a.offers))
    {
        close_session(s, "`4Trade canceled: insufficient backpack space or stack limit reached.``",
                         "`4Trade canceled: insufficient backpack space or stack limit reached.``");
        return;
    }

    apply_swap(peer_a, s.a.offers, s.b.offers);
    apply_swap(peer_b, s.b.offers, s.a.offers);
    close_session(s, "`2Trade completed!``", "`2Trade completed!``", "audio/secret.wav");
}

void trade::cancel(ENetPeer *peer, const std::string &reason)
{
    ::peer *pPeer = static_cast<::peer*>(peer->data);
    auto it = find_session(pPeer->user_id);
    if (it == sessions.end()) return;

    session s = *it;
    sessions.erase(it);

    const std::string msg = reason.empty()
        ? std::format("`o{} canceled the trade.``", pPeer->display_growid)
        : std::format("`o{}``", reason);
    close_session(s, msg, msg);
}
