#include "pch.hpp"

#include "friends.hpp"
#include "onVariant/ConsoleMessage.hpp"

#include "socialportal.hpp"

void socialportal(ENetEvent& event, const ::hPipe &hPipe)
{
    const std::string btn = hPipe["buttonClicked"];

    if (btn == "showfriend")
    {
        show_friends_dialog(event, false);
    }
    else if (btn == "communityhub" || btn == "show_apprentices" || btn == "showguild" || btn == "trade_history")
    {
        on::ConsoleMessage(event.peer, "`oThat feature is not available yet.``");
    }
}