/*
    @copyright gurotopia (c) 2024-05-25
    @version parent SHA: 729a7b969e2a6d60f8179a7e48b8f5a0e89ebed7 2026-12-20
*/
#include "include/pch.hpp"
#include "include/eventType/_eventType.hpp"

#include "include/database/shouhin.hpp" // @include parse_store()
#include "include/https/https.hpp" // @include https::listener()
#include "include/https/server_data.hpp" // @include gServer_data
#include "include/database/database.hpp"
#include "include/automate/holiday.hpp"
#include "include/tools/terminal.hpp"
#include "include/tools/time.hpp"

#include <csignal>
#include <thread>

namespace
{
    volatile std::sig_atomic_t gSignal = 0;
}
static void signal_handler(int signal) { gSignal = signal; }

int main()
{
    std::signal(SIGINT, signal_handler);
#ifdef SIGHUP // @note unix
    std::signal(SIGHUP, signal_handler); // @note PuTTY, SSH problems
#endif

    mysql_library_init(0, NULL, NULL);
    enet_initialize();
    {
        gServer_data.init(); // @note ./server_data.php
        std::thread(&https::listener).detach();

        ENetAddress address{
            .type = ENET_ADDRESS_TYPE_IPV4, 
            .port = gServer_data.port
        };
        host = enet_host_create (ENET_ADDRESS_TYPE_IPV4, &address, 50ull/* max peer count */, 2ull, 0u, 0u);
    } // @note delete address
    host->usingNewPacketForServer = true;
    host->checksum = enet_crc32;
    enet_host_compress_with_range_coder(host);

    db.load_login(); // @note ./mysql_login.txt
    db.mysql_connect();

    decode_items_dat();
    parse_store();
    check_for_holiday();

    ENetEvent event{};
    u_int last_autosave = ticks(); // @note in seconds
    while (!gSignal)
    {
        while (enet_host_service(host, &event, 1000/*ms*/) > 0)
            eventType_pool[event.type](event);

        if (ticks() - last_autosave >= 30)
        {
            autosave_dirty_state(false);
            last_autosave = ticks();
        }
    }

    autosave_dirty_state(true);
    safe_disconnect_peers(gSignal);
    enet_host_destroy(host);
    if (host != nullptr) host = nullptr;
    enet_deinitialize();
    mysql_library_end();

    print("killed gurotopia! [EXIT_SUCCESS]");
    return EXIT_SUCCESS;
}