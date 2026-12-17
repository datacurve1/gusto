#pragma once

#include "gusto/client/rof2/compatibility.hpp"

namespace gusto::client::rof2
{
    bool InstallInterpretCmdHook(
        HMODULE module,
        const ValidatedClient& validation);

    // Re-enter the client's own command interpreter (raid-bar clicks).
    // False until the first in-game command has been seen.
    bool SubmitHudCommand(const char* command);
}
