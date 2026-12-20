#pragma once

namespace command
{
    extern void ignore(ENetEvent& event, const std::string_view text);
    extern void unignore(ENetEvent& event, const std::string_view text);
}
