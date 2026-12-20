#include "pch.hpp"

#include "action/quit_to_exit.hpp" // @note peer leave world
#include "action/join_request.hpp" // @note peer enter (blast) world

#include "create_blast.hpp"

void create_blast(ENetEvent& event, const ::hPipe &hPipe)
{
    if (!event.peer || !event.peer->data) return;
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);

    const int id = atoi(hPipe["id"].c_str());
    std::string world_name = hPipe["name"];

    for (char &c : world_name) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c))); // @note start -> START
    if (world_name.empty() || world_name.length() > 24 || !isalnum(world_name) || world_name == "EXIT") return;

    if (id <= 0 || id >= static_cast<int>(items.size()) || id != 1402) return;
    if (pPeer->have_slot(::slot{static_cast<short>(id), 1}) < 1) return;

    if (std::ranges::find(worlds, world_name, &::world::name) != worlds.end()) return;
    {
        ::hStmt hStmt{ "SELECT 1 FROM world WHERE name = ? LIMIT 1" };
        MYSQL_BIND param = make_bind_in(world_name);
        hStmt.bind_param(&param);
        hStmt.execute();
        if (!mysql_stmt_store_result(hStmt.pStmt) && mysql_stmt_num_rows(hStmt.pStmt) > 0) return;
    }

    modify_item_inventory(event, ::slot{static_cast<short>(id), -1});
    {
        ::world world{world_name}; // @note we don't need emplace into worlds since no one is in the world yet!
        blast::thermonuclear(world);
    } // @note save the world and continue in action::join_request.
    action::quit_to_exit(event, "", true);
    action::join_request(event, "", world_name);
}