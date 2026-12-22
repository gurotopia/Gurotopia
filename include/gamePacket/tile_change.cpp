#include "pch.hpp"

#include "onVariant/NameChanged.hpp"
#include "onVariant/SetClothing.hpp"
#include "onVariant/Action.hpp"
#include "onVariant/ConsoleMessage.hpp"
#include "commands/weather.hpp"
#include "tools/random.hpp"
#include "tools/time.hpp"
#include "tools/string.hpp"
#include "tools/return_msg.hpp"
#include "tools/create_dialog.hpp"
#include "action/quit_to_exit.hpp"
#include "action/join_request.hpp"
#include "action/dialog_return/donation_box.hpp"

#include "item_activate_object.hpp"
#include "item_activate.hpp"

#include "tile_change.hpp"

#include <algorithm>

namespace
{

    std::string build_lock_edit_dialog(const ::world &world, const ::pos &pos, const ::block &block, const ::item &item)
    {
        std::string d = "set_default_color|`o\n";
        d += std::format("add_label_with_icon|big|`wEdit {}``|left|{}|\n", item.raw_name, item.id);
        d += "add_popup_name|LockEdit|\n";
        d += "add_label|small|`wAccess list:``|left\n";
        d += std::format("embed_data|tilex|{}\n", pos.x_int());
        d += std::format("embed_data|tiley|{}\n", pos.y_int());
        d += "add_spacer|small|\n";

        const bool is_world_lock = !is_tile_lock(block.fg);
        const ::tile_lock *lock = (is_world_lock) ? nullptr : world.tile_lock_at(pos);
        static const std::vector<int> empty_access{};
        const std::vector<int> &access = (is_world_lock) ? world.access : (lock) ? lock->access : empty_access;

        if (access.empty())
        {
            d += "add_label|small|Currently, you're the only one with access.``|left\n";
        }
        else
        {
            for (int user_id : access)
                d += std::format("add_checkbox|LockAdmin#{}|{}|1|\n", user_id, username_of(user_id));
        }

        d += "add_spacer|small|\n";
        d += "add_player_picker|NewAdminNetID|`wAdd``|\n";

        if (is_world_lock)
        {
            d += std::format("add_checkbox|WorldPublic|Allow anyone to build and break|{}|\n", to_char(block.state[2] & S_PUBLIC));
            d += std::format("add_checkbox|NoMusic|Disable custom music blocks|{}|\n", to_char(world.lock_state & DISABLE_MUSIC));
            d += std::format("add_text_input|Tempo|Music Tempo|{}|3|\n", world.tempo);
            d += std::format("add_checkbox|InvisibleMusic|Make custom music blocks invisible for other players|{}|\n", to_char(world.lock_state & DISABLE_MUSIC_RENDER));
            d += "add_checkbox|SetAsHome|Set as Home World|0|\n";
            d += std::format("add_text_input|EntryLevel|Minimum entry level|{}|3|\n", world.minimum_entry_level);
            d += "add_smalltext|Set minimum world entry level.|\n";
            d += std::format("add_text_input|WorldTimer|World timer (minutes)|{}|3|\n", world.world_timer);
        }
        else
        {
            const bool area_public = (block.state[2] & S_PUBLIC) != 0;
            if (item.id == 4994/*builder*/)
            {
                d += std::format("add_checkbox|AreaPublic|Allow anyone to Build or Break|{}|\n", to_char(area_public));
                d += "add_smalltext|This lock allows Building or Breaking.|\n";
                d += "add_smalltext|(ONLY if \"Allow anyone to Build or Break\" is checked above)|\n";
                d += "add_spacer|small|\n";
                d += std::format("add_checkbox|BuildingOnly|Only Allow Building!|{}|\n", to_char(lock && lock->builder_only));
                d += "add_smalltext|Leaving this box unchecked only allows Breaking.|\n";
                d += "add_smalltext|People with lock access can both build and break unless you check the option below. The lock owner can always build and break.|\n";
                d += std::format("add_checkbox|RestrictAdmins|Admins Are Limited|{}|\n", to_char(lock && lock->restrict_admins));
            }
            else
            {
                d += std::format("add_checkbox|AreaPublic|Allow anyone to build and break|{}|\n", to_char(area_public));
            }
            d += std::format("add_checkbox|IgnoreEmptyAir|Ignore empty air|{}|\n", to_char(lock && lock->ignore_empty_air));
            d += std::format("add_checkbox|AirOnly|Lock air only|{}|\n", to_char(lock && lock->air_only));
            d += "add_button|Reapply|Re-apply lock|noflags|0|0|\n";
        }
        d += "end_dialog|lock_edit|Cancel|OK|\n";
        return d;
    }

    std::string build_remove_self_access_dialog(const ::world &world, const ::pos &pos, const ::block &block, int owner_id)
    {
        return std::format(
            "set_default_color|`o\n"
            "add_label_with_icon|big|`wEdit {}``|left|{}|\n"
            "add_label|small|This lock is owned by ``{}``, but I have access on it.|\n"
            "embed_data|tilex|{}\n"
            "embed_data|tiley|{}\n"
            "end_dialog|remove_self_access|Cancel|Remove My Access|\n",
            id_to_item(block.fg).raw_name, block.fg, username_of(owner_id), pos.x_int(), pos.y_int()
        );
    }

    void bubble(ENetEvent &event, const std::string &message, bool no_spam = true)
    {
        ::peer *pPeer = static_cast<::peer*>(event.peer->data);
        send_varlist(event.peer, { "OnTalkBubble", pPeer->netid, message, 0u, no_spam ? 1u : 0u });
    }

    void play_sfx(ENetEvent &event, const std::string &audio)
    {
        send_gameMessage(event.peer, {.message = std::format("action|play_sfx\nfile|{}\ndelayMS|0\n", audio)});
    }

    void play_positioned(ENetEvent &event, const std::string &audio)
    {
        ::peer *pPeer = static_cast<::peer*>(event.peer->data);
        peers(pPeer->recent_worlds.back(), PeerSearch::WORLD, [&](ENetPeer *peer)
        {
            send_varlist(peer, { "OnPlayPositioned", audio }, pPeer->netid);
        });
    }

    void remove_owned_world(::peer &peer, const std::string &world_name)
    {
        if (auto it = std::ranges::find(peer.my_worlds, world_name); it != peer.my_worlds.end())
            *it = "";
    }
}

void tile_change(ENetEvent& event, ::gamePacket gamePacket) 
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    if (pPeer->netid == 0) return;

    if (!std::isfinite(gamePacket.punch.x) || !std::isfinite(gamePacket.punch.y)) return;
    const int tx = gamePacket.punch.x_int();
    const int ty = gamePacket.punch.y_int();
    if (tx < 0 || tx >= 100 || ty < 0 || ty >= 60) return;

    const ::pos peer_tile = pPeer->pos.by_32(true);
    const int dx = std::abs(tx - peer_tile.x_int());
    const int dy = std::abs(ty - peer_tile.y_int());
    if (pPeer->role < MODERATOR && (dx > 6 || dy > 6)) return;

    try
    {
        auto world = std::ranges::find(worlds, pPeer->recent_worlds.back(), &::world::name);
        if (world == worlds.end()) return;

        ::block &block = world->blocks[cord(tx, ty)];

        const ::item &item = id_to_item((gamePacket.id != 32 && gamePacket.id != 18) ? gamePacket.id : (block.fg != 0) ? block.fg : block.bg);
        if (item.id == 0) return;

        if (block.state[3] & S_FIRE) // @note allow anyone to take out fire
            if (pPeer->clothing[clothing::HAND] == 3066/* fire hose */)
            {
                remove_fire(event, gamePacket, block, *world);
                return; // @note avoid hitting the block
            }

        if (gamePacket.id == 18) // @note punching/breaking a block
        {
            if (item.type == type::LOCK)
            {
                const int lock_owner = world->tile_owner_id(gamePacket.punch);
                if (lock_owner != pPeer->user_id && !pPeer->role)
                {
                    std::string access_type = "`4No Access";
                    if (world->has_access(pPeer->user_id, gamePacket.punch, 0))
                        access_type = "`2Access Granted";
                    else if (block.state[2] & S_PUBLIC)
                        access_type = "`9Open To Public";

                    bubble(event, std::format("{}'s `o{}`w. ({}`w)", username_of(lock_owner), item.raw_name, access_type), true);
                    play_positioned(event, "audio/punch_locked.wav");
                    return;
                }
            }
            else if (!world->can_break(pPeer->user_id, gamePacket.punch, pPeer->role))
            {
                play_positioned(event, "audio/punch_locked.wav");
                return;
            }
        }
        else if (gamePacket.id == 32) // @note wrenching a block
        {
            if (item.type != type::LOCK && item.type != type::DONATION_BOX && !world->can_place(pPeer->user_id, gamePacket.punch, pPeer->role))
            {
                play_positioned(event, "audio/cant_place_tile.wav");
                return;
            }
        }
        else // @note placing a block
        {
            if (item.type != type::LOCK && !world->can_place(pPeer->user_id, gamePacket.punch, pPeer->role))
            {
                world_owned_by(event, gamePacket.punch, *world);
                play_positioned(event, "audio/punch_locked.wav");
                return;
            }
        }

        bool tile_update{};
        
        if (gamePacket.id == 18) // @note punching a block
        {
            static bool punch{}; // @note true if tile_change has been called within this inital (punch)

            if (!punch) // @note put all multiple punch features here
            {
                punch = true;
                if (pPeer->clothing[clothing::HAND] == 5480) // @note Rayman's Fist
                {
                    ::gamePacket copy_gamePacket = gamePacket;

                    /* @note up and down */
                    if (gamePacket.punch.y == gamePacket.pos.by_32(true).y)
                    {
                        copy_gamePacket.punch.x += (pPeer->facing_left) ? -1 : 1;
                        tile_change(event, std::move(copy_gamePacket));
                        
                        copy_gamePacket.punch.x += (pPeer->facing_left) ? -1 : 1;
                        tile_change(event, std::move(copy_gamePacket));
                    }
                    /* @note left and right <- -> */
                    else if (gamePacket.punch.x == gamePacket.pos.by_32(true).x)
                    {
                        copy_gamePacket.punch.y += (gamePacket.punch.y < gamePacket.pos.by_32(true).y) ? -1 : 1;
                        tile_change(event, std::move(copy_gamePacket));

                        copy_gamePacket.punch.y += (gamePacket.punch.y < gamePacket.pos.by_32(true).y) ? -1 : 1;
                        tile_change(event, std::move(copy_gamePacket));
                    }
                    /* @note horizontal adjacent \/ */
                    else if (gamePacket.punch.y != gamePacket.pos.by_32(true).y)
                    {
                        copy_gamePacket.punch.x += (pPeer->facing_left) ? -1 : 1;
                        copy_gamePacket.punch.y += (gamePacket.punch.y < gamePacket.pos.by_32(true).y) ? -1 : 1;
                        tile_change(event, std::move(copy_gamePacket));

                        copy_gamePacket.punch.x += (pPeer->facing_left) ? -1 : 1;
                        copy_gamePacket.punch.y += (gamePacket.punch.y < gamePacket.pos.by_32(true).y) ? -1 : 1;
                        tile_change(event, std::move(copy_gamePacket));
                    }
                }
                punch = false;
            }
            u_char apply_damage_value{}; // @note used to change a tile value without using send_tile_update() 

            if (pPeer->clothing[clothing::HAND] == 2952/*Digger's Spade*/)
            {
                if(item.id == 2/*Dirt*/ || item.id == 14)
                {
                    if (block.fg != 0) block.hits[0] = 3;
                    else block.hits[1] = 3;
    
                    int color = (item.id ==  2/*Dirt*/) ? RandomRange(0x02, 0x03)/* @note idk if this is the correct one, at least by looking at the color it looks like dirt*/ : 
                                  (item.id == 14/*Cave Background*/) ? RandomRange(0x0e, 0x0f) : 0x02;

                    send_particle_effect(event, gamePacket.punch.by_32(), {color, 0x61});
                }
            }
            switch (item.id)
            {
                case 758: // @note Roulette Wheel
                {
                    const u_char number = RandomRange(0, 36);
                    const char color = (number == 0) ? '2' : (RandomRange(0, 3) < 2) ? 'b' : '4';
                    const std::string message = std::format("[{} spun the wheel and got `{}{}``!]", pPeer->display_growid, color, number);
                    peers(pPeer->recent_worlds.back(), PeerSearch::WORLD, [&event, &pPeer, message](ENetPeer *peer)
                    {
                        send_varlist(peer, { "OnTalkBubble", pPeer->netid, message }, -1, 2000);
                        on::ConsoleMessage(peer, message, 2000);
                    });
                    break;
                }
            }
            switch (item.type)
            {
                case type::STRONG: throw std::runtime_error("It's too strong to break.");
                case type::MAIN_DOOR: throw std::runtime_error("(stand over and punch to use)");
                case type::LOCK:
                    break;
                case type::PROVIDER:
                {
                    //if (ticks() - block.tick >= item.tick)
                    //{
                        switch (item.id)
                        {
                            case 1008: // @note ATM
                            {
                                u_char gems = RandomRange(1, 100); // @note source: https://growtopia.fandom.com/wiki/ATM_Machine
                                for (short i : {100, 50, 10, 5, 1}/* gem type */)
                                    for (; gems >= i; gems -= i/* downgrade type */)
                                        add_drop(event, {112, i}, gamePacket.punch.by_32(), *world);
                                        
                                break;
                            }
                            case 872:/*chicken*/ case 866:/*cow*/ case 1632:/*coffee maker*/ case 3888:/*sheep*/
                            {
                                add_drop(event, ::slot(item.id+2, RandomRange(1, 2)), gamePacket.punch.by_32(), *world);
                                break;
                            }
                            case 5116:/*tea set*/
                            {
                                add_drop(event, ::slot(item.id-2, RandomRange(1, 2)), gamePacket.punch.by_32(), *world);
                                break;
                            }
                            case 2798:/*well*/
                            {
                                add_drop(event, ::slot(822/*water bucket*/, RandomRange(1, 2)), gamePacket.punch.by_32(), *world);
                                break;
                            }
                            case 928:/*science station*/ // @note source: https://growtopia.fandom.com/wiki/Science_Station
                            {
                                short chemcial = 
                                    (!RandomRange(0, 16)) ? chemcial = 918/*P*/ : 
                                    (!RandomRange(0, 8))  ? chemcial = 920/*B*/ : 
                                    (!RandomRange(0, 6))  ? chemcial = 924/*Y*/ : 
                                    (!RandomRange(0, 4))  ? chemcial = 916/*R*/ : chemcial = 914/*G*/;
                                add_drop(event, {chemcial, 1}, gamePacket.punch.by_32(), *world);
                                break;
                            }
                        }
                        //block.tick = ticks();
                        send_tile_update(event, std::move(gamePacket), block, *world); // @note update countdown on provider.

                        pPeer->add_xp(event, 1);
                        return;
                    //}
                    break;
                }
                case type::SEED:
                {
                    auto tree = std::ranges::find(world->trees, gamePacket.punch, &::tree::pos);
                    if (ticks() - tree->tick >= item.tick) // @todo limit this check.
                    {
                        block.hits[0] = 99;
                        add_drop(event, ::slot(item.id - 1, RandomRange(1, tree->fruit*3)), gamePacket.punch.by_32(), *world); // @note fruit (from tree)
                    }
                    break;
                }
                case type::WEATHER_MACHINE:
                {
                    if (world->weather != gamePacket.punch && world->weather.x >= 0 && world->weather.y >= 0)
                    {
                        const std::size_t prev_index = static_cast<std::size_t>(cord(world->weather.x_int(), world->weather.y_int()));
                        if (prev_index < world->blocks.size())
                        {
                            ::block &weather_machine = world->blocks[prev_index];
                            if ((weather_machine.state[2] & S_TOGGLE) && id_to_item(weather_machine.fg).type == type::WEATHER_MACHINE)
                            {
                                weather_machine.state[2] &= ~S_TOGGLE;
                                send_tile_update(event, ::gamePacket{ .id = weather_machine.fg, .punch = world->weather }, weather_machine, *world);
                            }
                        }
                    }
                    block.state[2] ^= S_TOGGLE; // @note if punched twice it can detoggle that is why we use ^= not |=

                    world->weather = gamePacket.punch;
                    world->weather_id = (block.state[2] & S_TOGGLE) ? get_weather_id(item.id) : 0;
                    world->dirty = true;

                    peers(pPeer->recent_worlds.back(), PeerSearch::WORLD, [world](ENetPeer *peer)
                    {
                        send_varlist(peer, { "OnSetCurrentWeather", world->weather_id });
                    });
                    break;
                }
                case type::TOGGLEABLE_BLOCK:
                case type::TOGGLEABLE_ANIMATED_BLOCK:
                case type::CHEST:
                {
                    block.state[2] ^= S_TOGGLE;
                    world->dirty = true;
                    break;
                }
                case type::RANDOM:
                {
                    apply_damage_value = 
                        (item.id == 456/*Dice*/) ? RandomRange(0, 5) : 
                        (item.id == 1300/*Roshambo*/) ? RandomRange(1, 3) : 0;

                    auto random = std::ranges::find(world->random_blocks, gamePacket.punch, &::random_block::pos);
                    if (random == world->random_blocks.end())
                    {
                        world->random_blocks.emplace_back(::random_block{apply_damage_value, gamePacket.punch});
                    }
                    else random->value = apply_damage_value;
                    break;
                }
            }
            tile_apply_damage(event, std::move(gamePacket), block, apply_damage_value);

            if (block.hits[0] >= item.hits) block.fg = 0, block.hits[0] = 0;
            else if (block.hits[1] >= item.hits) block.bg = 0, block.hits[1] = 0;
            else return;
            world->dirty = true;
            
            /* @todo update these changes with tile_update() */
            block.state[0] = 0;
            block.state[1] = 0;
            block.state[2] = 0x00; // @note reset tile direction
            block.state[3] &= ~S_VANISH; // @note remove paint

            if (item.type == type::LOCK)
            {
                if (is_tile_lock(item.id))
                {
                    if (const ::tile_lock *lock = world->tile_lock_at(gamePacket.punch))
                    {
                        std::vector<int> cleared = lock->tiles;
                        world->remove_tile_lock(gamePacket.punch);
                        for (int index : cleared)
                        {
                            if (index < 0 || index >= static_cast<int>(world->blocks.size())) continue;
                            ::block &cleared_block = world->blocks[index];
                            broadcast_tile_update(*world, ::gamePacket{
                                .id = cleared_block.fg,
                                .punch = {index % 100, index / 100}
                            }, cleared_block);
                        }
                    }
                }
                else
                {
                    const int old_owner = world->owner;
                    const std::vector<int> old_access = world->access;
                    world->clear_world_lock();

                    if (pPeer->user_id == old_owner)
                    {
                        pPeer->display_growid = std::format("`w{}``", pPeer->growid);
                        on::NameChanged(event);
                    }
                    remove_owned_world(*pPeer, world->name);

                    peers(world->name, PeerSearch::WORLD, [&world, &old_access, old_owner](ENetPeer *peer)
                    {
                        ::peer *pOthers = static_cast<::peer*>(peer->data);
                        on::ConsoleMessage(peer, std::format("`5[```w{}`` has had its `$World Lock`` removed!`5]``", world->name));

                        if (pOthers->user_id == old_owner ||
                            std::ranges::find(old_access, pOthers->user_id) != old_access.end())
                        {
                            pOthers->display_growid = std::format("`w{}``", pOthers->growid);
                            send_varlist(peer, { "OnNameChanged", pOthers->display_growid }, pOthers->netid);
                        }
                    });
                }
                world->save();
                tile_update = true;
            }
            else if (item.type == type::DONATION_BOX)
            {
                return_donation_box_contents(event, *world, gamePacket.punch);
            }

            world->mark_block_locked(gamePacket.punch, block);
            
            if (item.id == 392/*Heartstone*/ || item.id == 3402/*GBC*/ || item.id == 9350/*Super GBC*/)
            {
                short reward =
                    (!RandomRange(0, 99)) ? 1458 : // @note GHC
                    (!RandomRange(0, 20)) ? 362 : // @note Angel Wings
                    (!RandomRange(0, 8))  ? 366 : // @note Heartbow
                    (!RandomRange(0, 8))  ? 1470 : // @note Ruby Necklace
                    (!RandomRange(0, 20)) ? 2384 : // @note Love Bug
                    (!RandomRange(0, 4))  ? 2396 : // @note Valensign
                    (!RandomRange(0, 10)) ? 3388 : // @note Heartbreaker Hammer
                    (!RandomRange(0, 10)) ? 2390 : // @note Teeny Angel Wings
                    (!RandomRange(0, 10)) ? 3396 : // @note Lovebird Pendant
                    (!RandomRange(0, 2))  ? 3404 : // @note Sour Lollipop
                    (!RandomRange(0, 4))  ? 3406 : // @note Sweet Lollipop
                    (!RandomRange(0, 2))  ? 3408 : // @note Pink Marble Arch
                    388; // @note Perfume
                    // @todo add all the remaining drops - https://growtopia.fandom.com/wiki/Golden_Booty_Chest

                add_drop(event, ::slot(reward, (reward == 3408 || reward == 3404) ? 10 : 1), gamePacket.punch.by_32(), *world);
                if (reward == 1458)
                {
                    std::string message = std::format("msg|`4The Power of Love! `2{} found a `#Golden Heart Crystal`2 in a `#{}`2!", pPeer->growid, item.raw_name);
                    peers(pPeer->recent_worlds.back(), PeerSearch::EVERYONE, [message](ENetPeer *peer)
                    {
                        send_gameMessage(peer, {.message = std::format("action|log\n{}", message.c_str())});
                    });
                }
                if (++pPeer->gbc_pity % 100 == 0) modify_item_inventory(event, ::slot{9350, 1});
            }
            if (item.cat == CAT_RETURN)
            {
                int uid = add_object(event, ::slot(item.id, 1), gamePacket.pos, *world);
                item_activate_object(event, ::gamePacket{.id = uid, .punch = gamePacket.punch});
            }
            else if (u_char(item.property) & 04) { } // @note "This item never drops any seeds."; should it drop a block?
            else // @note normal break (drop gem, seed, block & give XP)
            {
                if (item.type != type::SEED)
                { /* gem drop */
                    /* if greater than 1, assume it's a farmable.*/
                    u_char rarity_to_gem =
                        (item.rarity >= 87) ? 22 : 
                        (item.rarity >= 68) ? 18 : 
                        (item.rarity >= 53) ? 14 : 
                        (item.rarity >= 41) ? 11 : 
                        (item.rarity >= 36) ? 10 :
                        (item.rarity >= 32) ? 9 :
                        (item.rarity >= 24) ? 5 : 1;

                    if (!RandomRange(0, (rarity_to_gem > 1) ? 1 : 4)) // @note double chances if farmable.
                    {
                        /* @todo merge gems more effectively */
                        u_char gems = RandomRange(1, rarity_to_gem);
                        for (short i : {10, 5, 1}/* gem type */)
                            for (; gems >= i; gems -= i/* downgrade type */)
                                add_drop(event, {112, i}, gamePacket.punch.by_32(), *world);
                    }
                    if (!RandomRange(0, (rarity_to_gem > 1) ? 2 : 4)) add_drop(event, ::slot(item.id + 1, 1), gamePacket.punch.by_32(), *world); 
                    else if (!RandomRange(0, (rarity_to_gem > 1) ? 4 : 8)) add_drop(event, ::slot(item.id, 1), gamePacket.punch.by_32(), *world);
                } /* ~gem drop */

                pPeer->add_xp(event, std::trunc(1.0f + item.rarity / 5.0f));
            }
        } // @note delete im, id
        else if (item.cloth_type != clothing::NONE) 
        {
            if (gamePacket.punch != pPeer->pos.by_32(true)) throw std::runtime_error("To wear clothing, use on yourself");

            item_activate(event, gamePacket);
            return; 
        }
        else if (item.type == type::CONSUMEABLE) 
        {
            if (item.raw_name.find(" Blast") != std::string::npos)
            {
                send_varlist(event.peer, {
                    "OnDialogRequest",
                    std::format(
                        "set_default_color|`o\n"
                        "embed_data|id|{0}\n"
                        "add_label_with_icon|big|`w{1}``|left|{0}|\n"
                        "add_label|small|This item creates a new world! Enter a unique name for it.|left\n"
                        "add_text_input|name|New World Name||24|\n"
                        "end_dialog|create_blast|Cancel|Create!|\n", // @todo rgt "Create!" is a purple-ish pink color
                        item.id, item.raw_name
                    )
                });
            }

            if (item.raw_name.find("Paint Bucket - ") != std::string::npos && pPeer->clothing[clothing::HAND] != 3494) throw std::runtime_error("you need a Paintbrush to apply paint!");
            if (item.raw_name.find("Hair Dye") != std::string::npos)
            {
                if (gamePacket.punch != pPeer->pos.by_32(true)) throw std::runtime_error("Don't spill your dye!");
                else if (world->blocks[cord(pPeer->pos.by_32(true).x, pPeer->pos.by_32(true).y)].fg != 230/*Bathtub*/) throw std::runtime_error("You'll make a huge mess if you do that outside the Bathtub!");

                on::Action(event, "shower");
                // audio/shower.wav
                send_varlist(event.peer, { "OnTalkBubble", pPeer->netid, "You dyed your hair!", 0u, 1u });
            }
            float color{}; // @note the color of the particle effect.
            float particle{};
            switch (item.id)
            {
                case 1404: // @note Door Mover
                {
                    if (!door_mover(*world, gamePacket.punch)) throw std::runtime_error("There's no room to put the door there! You need 2 empty spaces vertically.");
                    world->dirty = true;

                    std::string remember_name = world->name;
                    peers(pPeer->recent_worlds.back(), PeerSearch::WORLD, [&](ENetPeer *peer) 
                    { 
                        ENetEvent fake{.peer = peer};
                        action::quit_to_exit(fake, "", true); // @note everyone in world exits
                        action::join_request(fake, "", remember_name); // @note everyone in world re-joins
                    });
                    return;
                }
                case 822: // @note Water Bucket
                {
                    if (block.state[3] & S_FIRE) remove_fire(event, gamePacket, block, *world);
                    else block.state[3] ^= S_WATER;
                    break;
                }
                case 1866: // @note Block Glue
                {
                    block.state[3] ^= S_GLUE;
                    break;
                }
                case 3062: // @note Pocket Lighter
                {
                    if (block.fg == 0 && block.bg == 0) throw std::runtime_error("There's nothing to burn!");
                    if (block.state[3] & (S_FIRE | S_WATER)) return; // @note avoid fire on water & fire on fire

                    block.state[3] |= S_FIRE;

                    std::string message = "`7[```4MWAHAHAHA!! FIRE FIRE FIRE```7]``";
                    peers(pPeer->recent_worlds.back(), PeerSearch::WORLD, [&](ENetPeer *peer) 
                    {
                        send_varlist(peer, { "OnTalkBubble", pPeer->netid, message, 0u });
                        on::ConsoleMessage(peer, message);
                    });
                    particle = 0x96;

                    if (block.fg == 3090) // @note Highly Combustible Box
                    {
                        block.fg = 3128; // @note Combusted Box
                        if (!(block.state[2] & S_TOGGLE)/*closed*/) {} // @todo recipes: https://growtopia.fandom.com/wiki/Guide:Highly_Combustible_Box
                    }
                    break;
                }
                case 3404:/*Sour Lollipop*/ case 3406:/*Sweet Lollipop*/
                {
                    send_varlist(event.peer, { "OnTalkBubble", pPeer->netid, "`#YUM!:D", 0u });

                    break;
                }
                case 3400: // @note Love Potion #8
                {
                    if (block.fg != 10) return; // @note Rock

                    block.fg = 392; // @note Heartstone
                    particle = 0x2c;
                    break;
                }
                case 1488: // @note Experience Potion
                {
                    send_varlist(event.peer, { "OnTalkBubble", pPeer->netid, "`#GULP! You got smarter!", 0u });
                    pPeer->add_xp(event, 10000);
                    break;
                }
                case 834: // @note Fireworks
                {
                    fireworks(event, gamePacket.punch.by_32());
                    break;
                }
                case 2480: // @note Megaphone
                {
                    send_varlist(event.peer, {
                        "OnDialogRequest",
                        ::create_dialog()
                            .set_default_color("`o")
                            .add_label_with_icon("big", "`wMegaphone``", item.id)
                            .add_textbox("Enter a message you want to broadcast to every player in Growtopia! This will use up 1 Megaphone")
                            .add_text_input("message", "", "", 128)
                            .end_dialog("megaphone", "Nevermind", "Broadcast")
                    });
                    break;
                }
                case 408: // @note Duct Tape
                {
                    peers(pPeer->recent_worlds.back(), PeerSearch::WORLD, [&](ENetPeer *peer) 
                    {
                        ::peer *_p = static_cast<::peer*>(peer->data);

                        if (gamePacket.punch == _p->pos.by_32(true))
                        {
                            _p->state |= S_DUCT_TAPE; // @todo add a 10 minute timer that will remove it.
                            on::SetClothing(peer);
                        }
                    });
                    break;
                }
                case 3478: // @note Paint Bucket - Red
                {
                    block.state[3] |= S_RED;
                    color = bgra::RED, particle = 0xa8; 
                    break;
                }
                case 3480: // @note Paint Bucket - Yellow
                {
                    block.state[3] |= S_YELLOW;
                    color = bgra::GREEN | bgra::RED, particle = 0xa8;
                    break;
                }
                case 3482: // @note Paint Bucket - Green
                {
                    block.state[3] |= S_GREEN;
                    color = bgra::GREEN, particle = 0xa8;
                    break;
                }
                case 3484: // @note Paint Bucket - Aqua
                {
                    block.state[3] |= S_AQUA;
                    color = bgra::BLUE | bgra::GREEN, particle = 0xa8;
                    break;
                }
                case 3486: // @note Paint Bucket - Blue
                {
                    block.state[3] |= S_BLUE;
                    color = bgra::BLUE, particle = 0xa8;
                    break;
                }
                case 3488: // @note Paint Bucket - Purple
                {
                    block.state[3] |= S_PURPLE;
                    color = bgra::BLUE | bgra::RED, particle = 0xa8; // @note blue + red
                    break;
                }
                case 3490: // @note Paint Bucket - Charcoal
                {
                    block.state[3] |= S_CHARCOAL;
                    color = bgra::BLUE | bgra::GREEN | bgra::RED | bgra::ALPHA, particle = 0xa8; // @note max will provide a pure black color. idk if growtopia is the same.
                    break;
                }
                case 3492: // @note Paint Bucket - Vanish
                {
                    block.state[3] &= ~S_VANISH;
                    color = bgra::BLUE | bgra::GREEN | bgra::RED, particle = 0xa8; // @todo get exact color. I just guessed T-T
                }
                case 3822: break; // Red Hair Dye
                case 3824: break; // Green Hair Dye
                case 3826: break; // Blue Hair Dye
                default: return; // @note prevent taking the consumeable if nothing happended
            }
            if (particle > 0.0f)
            {
                send_particle_effect(event, gamePacket.punch.by_32(), {color, particle});
            }
            send_tile_update(event, std::move(gamePacket), block, *world);

            modify_item_inventory(event, ::slot(item.id, -1));
            pPeer->add_xp(event, 1);
            return;
        }
        else if (gamePacket.id == 32)
        {
            switch (item.type)
            {
                case type::LOCK:
                {
                    const int lock_owner = world->tile_owner_id(gamePacket.punch);
                    if (lock_owner != pPeer->user_id && !pPeer->role)
                    {
                        if (world->has_access(pPeer->user_id, gamePacket.punch, 0))
                        {
                            send_varlist(event.peer, {
                                "OnDialogRequest",
                                build_remove_self_access_dialog(*world, gamePacket.punch, block, lock_owner)
                            });
                        }
                        else
                        {
                            play_sfx(event, "audio/cant_place_tile.wav");
                            bubble(event, "`wI'm `4unable`w to pick the lock!", false);
                        }
                        return;
                    }

                    send_varlist(event.peer, {
                        "OnDialogRequest",
                        build_lock_edit_dialog(*world, gamePacket.punch, block, item)
                    });
                    return;
                }
                case type::DOOR:
                case type::PORTAL:
                {
                    std::string label, dest, id{};
                    for (::door& door : world->doors)
                        if (door.pos == gamePacket.punch) { label = door.label, dest = door.dest, id = door.id; break; }
                        
                    send_varlist(event.peer, {
                        "OnDialogRequest",
                        std::format(
                            "set_default_color|`o\n"
                            "add_label_with_icon|big|`wEdit {}``|left|{}|\n"
                            "add_text_input|door_name|Label|{}|100|\n"
                            "add_popup_name|DoorEdit|\n"
                            "add_text_input|door_target|Destination|{}|24|\n"
                            "add_smalltext|Enter a Destination in this format: `2WORLDNAME:ID``|left|\n"
                            "add_smalltext|Leave `2WORLDNAME`` blank (:ID) to go to the door with `2ID`` in the `2Current World``.|left|\n"
                            "add_text_input|door_id|ID|{}|11|\n"
                            "add_smalltext|Set a unique `2ID`` to target this door as a Destination from another!|left|\n"
                            "add_checkbox|checkbox_locked|Is open to public|1\n"
                            "embed_data|tilex|{}\n"
                            "embed_data|tiley|{}\n"
                            "end_dialog|door_edit|Cancel|OK|", 
                            item.raw_name, item.id, label, dest, id, gamePacket.punch.x, gamePacket.punch.y
                        )
                    });
                    break;
                }
                case type::SIGN:
                {
                    std::string label{};
                    for (::sign& sign : world->signs)
                        if (sign.pos == gamePacket.punch) { label = sign.label; break; }

                    send_varlist(event.peer, {
                        "OnDialogRequest",
                        std::format(
                            "set_default_color|`o\n"
                            "add_popup_name|SignEdit|\n"
                            "add_label_with_icon|big|`wEdit {}``|left|{}|\n"
                            "add_textbox|What would you like to write on this sign?``|left|\n"
                            "add_text_input|sign_text||{}|128|\n"
                            "embed_data|tilex|{}\n"
                            "embed_data|tiley|{}\n"
                            "end_dialog|sign_edit|Cancel|OK|", 
                            item.raw_name, item.id, label, gamePacket.punch.x, gamePacket.punch.y
                        )
                    });
                    break;
                }
                case type::ENTRANCE:
                {
                    send_varlist(event.peer, {
                        "OnDialogRequest",
                        std::format(
                            "set_default_color|`o\n"
                            "add_label_with_icon|big|`wEdit {}``|left|{}|\n"
                            "add_checkbox|checkbox_public|Is open to public|{}\n"
                            "embed_data|tilex|{}\n"
                            "embed_data|tiley|{}\n"
                            "end_dialog|gateway_edit|Cancel|OK|\n", 
                            item.raw_name, item.id, to_char((block.state[2] & S_PUBLIC)), gamePacket.punch.x, gamePacket.punch.y
                        )
                    });
                    break;
                }
                case type::DISPLAY_BLOCK:
                {
                    // @todo
                    break;
                }
                case type::DONATION_BOX:
                {
                    open_donation_box_dialog(event, *world, gamePacket.punch, item);
                    break;
                }
                case type::VENDING_MACHINE:
                {
                    send_varlist(event.peer, {
                        "OnDialogRequest",
                        ::create_dialog()
                            .set_default_color("`o")
                            .add_label_with_icon("big", std::format("`w{}``", item.raw_name), item.id)
                            .add_spacer("small")
                            .embed_data("tilex", gamePacket.punch.x)
                            .embed_data("tiley", gamePacket.punch.y)
                            .add_textbox("This machine is empty.")
                            .add_item_picker("stockitem", "`wPut an item in``", "Choose an item to put in the machine!")
                            .add_smalltext("Upgrade to a DigiVend Machine for `44,000 Gems``.")
                            .add_button("upgradedigital", "Upgrade to DigiVend")
                            .add_spacer("small")
                            .end_dialog("vending", "Close", "")
                    });
                    break;
                }
            }
            return; // @note leave early else wrench will act as a block unlike fist which breaks. this is cause of send_gamePacket()
        }
        else // @note placing a block
        {
            if (block.fg != 0) // @note placing something ontop of exisitng block
            {
                bool update_tile{};
                switch (items[world->blocks[cord(gamePacket.punch.x, gamePacket.punch.y)].fg].type)
                {
                    case type::SEED:
                    {
                        if (item.type != type::SEED) break; // @note only allow another seed to be placed ontop

                        auto tree = std::ranges::find(world->trees, gamePacket.punch, &::tree::pos);
                        if (block.state[2] == S_SPLICED) throw std::runtime_error("It would be too dangerous to try to mix three seeds.");
                        for (::item &item : items)
                        {
                            if ((item.splice[0] == gamePacket.id && item.splice[1] == block.fg) ||
                                (item.splice[1] == gamePacket.id && item.splice[0] == block.fg) /* allow reverse splice combo */)
                            {
                                const ::item &splice0 = id_to_item(item.splice[0]);
                                const ::item &splice1 = id_to_item(item.splice[1]);

                                send_varlist(event.peer, {
                                    "OnTalkBubble", 
                                    pPeer->netid, 
                                    std::format("`w{}`` and `w{}`` have been spliced to make a `${} Tree``!", 
                                        splice0.raw_name, splice1.raw_name, item.raw_name.substr(0, item.raw_name.length()-5/* seed*/)), // @todo this is hardcoded
                                    0u, 1u
                                });
                                tree->tick = ticks();
                                block.state[2] = S_SPLICED; // @todo handle for multiple flags

                                block.fg = item.id;
                                update_tile = true;
                                break;
                            }
                        }
                        if (block.state[2] != S_SPLICED) throw std::runtime_error(std::format("Hmm, it looks like `w{}`` and `w{}`` can't be spliced.", id_to_item(block.fg).raw_name, id_to_item(gamePacket.id).raw_name));
                        break;
                    }
                }
                if (update_tile)
                {
                    modify_item_inventory(event, ::slot(gamePacket.id, -1));
                    send_tile_update(event, std::move(gamePacket), block, *world);
                    return;
                }
            }
            if ((item.type == type::BACKGROUND && block.bg != 0) ||
                (item.type != type::BACKGROUND && block.fg != 0)) return; // @note an extra check, i will later make this cleaner.
            if (item.collision == collision::FULL)
            {
                if (gamePacket.punch == gamePacket.pos.by_32(true)) return; // @todo when moving avoid collision.
            }
            switch (item.type)
            {
                case type::DOOR:
                {
                    world->doors.emplace_back("","","", gamePacket.punch);
                    tile_update = true;
                    break;
                }
                case type::SIGN:
                {
                    world->signs.emplace_back("", gamePacket.punch);
                    tile_update = true;
                    break;
                }
                case type::DONATION_BOX:
                {
                    world->donations.emplace_back(::donation_box{.pos = gamePacket.punch, .owner_id = pPeer->user_id});
                    tile_update = true;
                    break;
                }
                case type::LOCK:
                {
                    const ::pos pos = gamePacket.punch;
                    const int tile_index = cord(pos.x_int(), pos.y_int());
                    const bool world_lock = !is_tile_lock(item.id);

                    // @note Nomikai never echoes a TILE_CHANGE packet for locks.
                    if (tile_index == 0)
                    {
                        bubble(event, "For some reason, a lock can't be placed here. I wonder why..");
                        play_positioned(event, "audio/punch_locked.wav");
                        return;
                    }

                    if (world_lock)
                    {
                        if (world->owner == pPeer->user_id && world->world_lock_index() >= 0)
                        {
                            bubble(event, "Only one `$World Lock`` can be placed in a world, you'd have to remove the other one first.");
                            play_positioned(event, "audio/punch_locked.wav");
                            return;
                        }

                        const int tile_owner = world->tile_owner_id(pos);
                        if (world->can_place(pPeer->user_id, pos, pPeer->role) &&
                            ((world->owner > 0 && world->owner != pPeer->user_id) ||
                             (tile_owner > 0 && tile_owner != pPeer->user_id)))
                        {
                            bubble(event, std::format("`w{}`w allows public building here but no locks!", username_of(world->tile_owner_id(gamePacket.punch))));
                            play_positioned(event, "audio/punch_locked.wav");
                            return;
                        }

                        if (!world->can_place(pPeer->user_id, pos, pPeer->role))
                        {
                            world_owned_by(event, gamePacket.punch, *world);
                            play_positioned(event, "audio/punch_locked.wav");
                            return;
                        }

                        if (world->has_other_locks(pPeer->user_id))
                        {
                            bubble(event, std::format(
                                "`wYour `${}`` can't be placed in this world unless everyone else's locks are removed.",
                                item.raw_name));
                            play_positioned(event, "audio/punch_locked.wav");
                            return;
                        }

                        world->clear_world_lock();
                        world->owner = pPeer->user_id;

                        block.state[0] = 0;
                        block.state[1] = 0;
                        block.state[2] = (pPeer->facing_left) ? S_LEFT : S_RIGHT;
                        block.fg = item.id;

                        pPeer->display_growid = std::format("`2{}``", pPeer->growid);
                        on::NameChanged(event);
                        if (std::ranges::find(pPeer->my_worlds, world->name) == pPeer->my_worlds.end())
                        {
                            std::ranges::rotate(pPeer->my_worlds, pPeer->my_worlds.begin() + 1);
                            pPeer->my_worlds.back() = world->name;
                        }

                        std::string placed_message = std::format("`5[```w{}`` has been `$World Locked`` by {}`5]``", world->name, pPeer->growid);
                        peers(pPeer->recent_worlds.back(), PeerSearch::WORLD, [&event, &pPeer, placed_message](ENetPeer *peer)
                        {
                            send_varlist(peer, { "OnTalkBubble", pPeer->netid, placed_message });
                            on::ConsoleMessage(peer, placed_message);
                        });
                        play_positioned(event, "audio/use_lock.wav");
                    }
                    else // @note tile lock
                    {
                        const int tile_owner = world->tile_owner_id(pos);
                        if (world->can_place(pPeer->user_id, pos, pPeer->role) &&
                            ((world->owner > 0 && world->owner != pPeer->user_id) ||
                             (tile_owner > 0 && tile_owner != pPeer->user_id)))
                        {
                            bubble(event, std::format("`w{}`w allows public building here but no locks!", username_of(world->tile_owner_id(gamePacket.punch))));
                            play_positioned(event, "audio/punch_locked.wav");
                            return;
                        }

                        if (!world->can_place(pPeer->user_id, pos, pPeer->role))
                        {
                            world_owned_by(event, gamePacket.punch, *world);
                            play_positioned(event, "audio/punch_locked.wav");
                            return;
                        }

                        ::tile_lock &lock = world->tile_locks.emplace_back(pos, pPeer->user_id);
                        block.state[0] = 0;
                        block.state[1] = 0;
                        block.state[2] = (pPeer->facing_left) ? S_LEFT : S_RIGHT;
                        block.fg = item.id;

                        std::vector<int> cleared{};
                        const bool completed = world->apply_tile_lock(lock, item.id, &cleared);

                        bubble(event, "Area Locked.");
                        play_positioned(event, "audio/use_lock.wav");
                        if (completed)
                            broadcast_lock_packet(*world, lock.owner, item.id, pos, lock.tiles);
                    }

                    world->mark_block_locked(pos, block);
                    modify_item_inventory(event, ::slot(item.id, -1));
                    broadcast_tile_update(*world, ::gamePacket{
                        .id = block.fg,
                        .punch = pos
                    }, block);
                    world->save();
                    return;
                }
                case type::SEED:
                {
                    world->trees.emplace_back(ticks(), RandomRange(1, 3), gamePacket.punch);
                    block.state[2] = 0x11; // @todo
                    tile_update = true;
                    break;
                }
                case type::ENTRANCE:
                {
                    block.state[2] |= S_PUBLIC;
                    tile_update = true;
                    break;
                }
                case type::PROVIDER:
                {
                    //block.tick = ticks();
                    break;
                }
            }
            block.state[2] |= (pPeer->facing_left) ? S_LEFT : S_RIGHT;
            (item.type == type::BACKGROUND) ? block.bg = gamePacket.id : block.fg = gamePacket.id;
            world->mark_block_locked(gamePacket.punch, block);
            world->dirty = true;
            modify_item_inventory(event, ::slot(item.id, -1));
        }
        gamePacket.netid = pPeer->netid; // @todo sometimes rgt has this as 0
        send_gamePacket(*event.peer, gamePacket); // finished.
        if (tile_update || (block.state[2] & S_TILE_LOCKED))
        {
            send_tile_update(event, std::move(gamePacket), block, *world);
        }
    }
    catch (const std::exception& exc)
    {
        send_varlist(event.peer, { "OnTalkBubble", pPeer->netid, exc.what(), 0u, 1u });
        return;
    }
}
