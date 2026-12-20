#include "pch.hpp"

#include <cctype>

#include "automate/holiday.hpp"

#include "tankIDName.hpp"

namespace
{
    bool same_account(const ::peer &left, const ::peer &right)
    {
        if (left.user_id > 0 && right.user_id > 0) return left.user_id == right.user_id;
        if (left.growid.empty() || right.growid.empty() || left.growid.size() != right.growid.size()) return false;

        for (std::size_t i = 0; i < left.growid.size(); ++i)
        {
            if (std::tolower(static_cast<unsigned char>(left.growid[i])) !=
                std::tolower(static_cast<unsigned char>(right.growid[i]))) return false;
        }
        return true;
    }

    bool disconnect_existing_sessions(ENetPeer *current, const ::peer &account)
    {
        bool displaced = false;
        peers("", PeerSearch::EVERYONE, [current, &account, &displaced](ENetPeer *peer)
        {
            if (peer == current) return;

            ::peer *pOthers = static_cast<::peer*>(peer->data);
            if (pOthers == nullptr || !pOthers->logged_in || pOthers->displaced) return;
            if (!same_account(*pOthers, account)) return;

            pOthers->mysql_update_all(); // @note flush the previous session before the new one reloads.
            pOthers->displaced = true;

            enet_peer_disconnect_later(peer, 0);
            displaced = true;
        });
        return displaced;
    }
}

/* GameLogicComponent::OnInitialLogonAccepted(VariantList*) */

void action::tankIDName(ENetEvent& event, const std::string& header)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);

    std::vector<std::string> pipes = readch(header, '|');
    if (pipes.empty() || pipes.size() < 10ull) {
        enet_peer_disconnect_later(event.peer, 0);
        return;
    }

    /* @todo instead of setting these values we should check if there valid from SQL.*/
    std::string protocol{};
    for (std::size_t i = 0; i < pipes.size(); ++i)
    {
        if      (pipes[i] == "tankIDName") pPeer->growid = pipes[i+1];
        else if (pipes[i] == "tankIDPass") pPeer->password = pipes[i+1];
        else if (pipes[i] == "protocol")   protocol = pipes[i+1];
        else if (pipes[i] == "country")    pPeer->country = pipes[i+1];
        else if (pipes[i] == "user")       pPeer->user_id = std::atoi(pipes[i+1].c_str());
        else if (pipes[i] == "game_version") 
        {
            try { 
                pPeer->game_version = std::stof(pipes[i+1]); 
            } 
            catch (const std::logic_error &le) {} // @note std::invalid_argument std::out_of_range
        }
    }
    if (atoi(protocol.c_str()) == 0) return; // @todo <226

    bool loaded = false;
    if (pPeer->user_id > 0)
    {
        loaded = pPeer->load_by_uid(pPeer->user_id);
    }
    else if (!pPeer->growid.empty()) {
        loaded = pPeer->load(pPeer->growid, pPeer->password);
    }
    if (!loaded)
    {
        send_gameMessage(event.peer, {.message = "action|logon_fail\n"}); // @note triggers action|quit on client.
        return;
    }

    if (disconnect_existing_sessions(event.peer, *pPeer))
    {
        if (!pPeer->load_by_uid(pPeer->user_id)) // @note reload the state flushed by the old session.
        {
            send_gameMessage(event.peer, {.message = "action|logon_fail\n"});
            return;
        }
        pPeer->kicked_existing = true;
    }
    pPeer->logged_in = true;

    send_varlist(event.peer, { "OnOverrideGDPRFromServer", 18, 1, 0, 1 });

    /* v5.62 - Thanksgiving Week */
    send_varlist(event.peer, {
        "OnSuperMainStartAcceptLogonHrdxs47254722215a",
        1849942333u, // @note items.dat
        "ubistatic-a.akamaihd.net",
        "0098/181220260/cache/",
        "cc.cz.madkite.freedom org.aqua.gg idv.aqua.bulldog com.cih.gamecih2 com.cih.gamecih com.cih.game_cih cn.maocai.gamekiller com.gmd.speedtime org.dax.attack com.x0.strai.frep com.x0.strai.free org.cheatengine.cegui org.sbtools.gamehack com.skgames.traffikrider org.sbtoods.gamehaca com.skype.ralder org.cheatengine.cegui.xx.multi1458919170111 com.prohiro.macro me.autotouch.autotouch com.cygery.repetitouch.free com.cygery.repetitouch.pro com.proziro.zacro com.slash.gamebuster",
        std::format(
            "proto=230|choosemusic=audio/mp3/about_theme.mp3|active_holiday={}|wing_week_day=0|ubi_week_day=0|server_tick=0|game_theme={}|clash_active=0|drop_lavacheck_faster=1|isPayingUser=1|usingStoreNavigation=1|enableInventoryTab=1|bigBackpack=1|seed_diary_hash=3856714732",
            (u_char)active_holiday, game_theme_string()
        ) + "|m_clientBits=|eventButtons={\"EventButtonData\":[{\"active\":false,\"buttonAction\":\"eventmenu\",\"buttonTemplate\":\"BaseEventButton\",\"counter\":0,\"counterMax\":0,\"itemIdIcon\":6244,\"name\":\"ClashEventButton\",\"order\":9,\"rcssClass\":\"clash-event\",\"text\":\"\"},{\"active\":true,\"buttonAction\":\"dailychallengemenu\",\"buttonTemplate\":\"BaseEventButton\",\"counter\":0,\"counterMax\":0,\"itemIdIcon\":23,\"name\":\"DailyChallenge\",\"order\":10,\"rcssClass\":\"daily_challenge\",\"text\":\"\"},{\"active\":true,\"buttonAction\":\"openPiggyBank\",\"buttonTemplate\":\"BaseEventButton\",\"counter\":0,\"counterMax\":0,\"name\":\"PiggyBankButton\",\"order\":20,\"rcssClass\":\"piggybank\",\"text\":\"\"},{\"active\":false,\"buttonAction\":\"showdungeonsui\",\"buttonTemplate\":\"DungeonEventButton\",\"counter\":0,\"counterMax\":20,\"name\":\"ScrollsPurchaseButton\",\"order\":30,\"rcssClass\":\"scrollbank\",\"text\":\"\"},{\"active\":false,\"buttonAction\":\"show_mailbox_ui\",\"buttonTemplate\":\"BaseEventButton\",\"counter\":0,\"counterMax\":0,\"name\":\"MailboxButton\",\"order\":30,\"rcssClass\":\"mailbox\",\"text\":\"\"},{\"active\":false,\"buttonAction\":\"show_auction_ui\",\"buttonTemplate\":\"BaseEventButton\",\"counter\":0,\"counterMax\":0,\"name\":\"AuctionButton\",\"order\":30,\"rcssClass\":\"auction\",\"text\":\"\"},{\"active\":false,\"buttonTemplate\":\"ActiveAuctionEventButton\",\"counter\":0,\"counterMax\":20,\"name\":\"ActiveAuctionButton\",\"order\":30,\"rcssClass\":\"activeauction\",\"text\":\"\"},{\"active\":false,\"buttonAction\":\"eventmenu\",\"buttonTemplate\":\"BaseEventButton\",\"counter\":0,\"counterMax\":0,\"itemIdIcon\":6244,\"name\":\"ClashEventButton\",\"order\":21,\"rcssClass\":\"clash-event\",\"text\":\"\"},{\"active\":false,\"buttonAction\":\"show_bingo_ui\",\"buttonTemplate\":\"BaseEventButton\",\"counter\":0,\"counterMax\":0,\"name\":\"WinterBingoButton\",\"order\":49,\"rcssClass\":\"wf-bingo\",\"text\":\"\"},{\"active\":false,\"buttonAction\":\"show_bingo_ui\",\"buttonTemplate\":\"BaseEventButton\",\"name\":\"UbiBingoButton\",\"order\":50,\"rcssClass\":\"ubi-bingo\",\"text\":\"\"},{\"active\":false,\"buttonAction\":\"winterrallymenu\",\"buttonTemplate\":\"BaseEventButton\",\"counter\":0,\"counterMax\":0,\"name\":\"WinterRallyButton\",\"order\":50,\"rcssClass\":\"winter-rally\",\"text\":\"\"},{\"active\":false,\"buttonAction\":\"leaderboardBtnClicked\",\"buttonTemplate\":\"BaseEventButton\",\"counter\":0,\"counterMax\":0,\"name\":\"AnniversaryLeaderboardButton\",\"order\":50,\"rcssClass\":\"anniversary-leaderboard\",\"text\":\"\"},{\"active\":false,\"buttonAction\":\"euphoriaBtnClicked\",\"buttonTemplate\":\"BaseEventButton\",\"counter\":0,\"counterMax\":0,\"name\":\"AnniversaryEuphoriaButton\",\"order\":50,\"rcssClass\":\"anniversary-euphoria\",\"text\":\"\"},{\"active\":false,\"buttonAction\":\"openLnySparksPopup\",\"buttonTemplate\":\"BaseEventButton\",\"counter\":0,\"counterMax\":5,\"name\":\"LnyButton\",\"order\":50,\"rcssClass\":\"cny\",\"text\":\"\"},{\"active\":false,\"buttonAction\":\"ShowValentinesQuestDialog\",\"buttonTemplate\":\"EventButtonWithCounter\",\"counter\":0,\"counterMax\":100,\"name\":\"ValentinesButton\",\"order\":50,\"rcssClass\":\"valentines_day\",\"text\":\"\"},{\"active\":false,\"buttonAction\":\"showegseeventui\",\"buttonTemplate\":\"EventButtonWithCounter\",\"counter\":0,\"counterMax\":20,\"name\":\"EasterButton\",\"order\":50,\"rcssClass\":\"easter_event\",\"text\":\"\"},{\"active\":false,\"buttonAction\":\"openStPatrickPiggyBank\",\"buttonTemplate\":\"BaseEventButton\",\"name\":\"StPatrickPBButton\",\"order\":50,\"rcssClass\":\"st_patrick_event\",\"text\":\"\"},{\"active\":false,\"buttonAction\":\"dailyrewardmenu\",\"buttonTemplate\":\"BaseEventButton\",\"counter\":0,\"counterMax\":1,\"name\":\"CincoPinataButton\",\"order\":50,\"rcssClass\":\"cinco_pinata_event\",\"text\":\"\"},{\"active\":false,\"buttonAction\":\"show_fruit_mixer_dialog\",\"buttonTemplate\":\"BaseEventButton\",\"counter\":0,\"counterMax\":0,\"name\":\"SPP_TropicalFruitsButton\",\"order\":50,\"rcssClass\":\"spp_tropical_fruits\",\"text\":\"\"},{\"active\":false,\"buttonAction\":\"claimprogressbar\",\"buttonTemplate\":\"EventButtonWithCounter\",\"counter\":0,\"counterMax\":0,\"name\":\"SummerfestButton\",\"order\":50,\"rcssClass\":\"summerfest\",\"text\":\"\"},{\"active\":false,\"buttonAction\":\"claimprogressbar\",\"buttonTemplate\":\"EventButtonWithCounter\",\"counter\":0,\"counterMax\":15,\"name\":\"HalloweenButton\",\"order\":50,\"rcssClass\":\"halloween\",\"text\":\"\"}]}"
    });
}