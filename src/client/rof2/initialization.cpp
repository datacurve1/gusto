#include "gusto/client/rof2/initialization.hpp"

#include "gusto/client/rof2/compatibility.hpp"
#include "gusto/client/rof2/aa_tabs.hpp"
#include "gusto/client/rof2/bank.hpp"
#include "gusto/client/rof2/server_select.hpp"
#include "gusto/client/rof2/mercenary_ui.hpp"
#include "gusto/client/rof2/ui_cleanup.hpp"
#include "gusto/client/rof2/chat_input.hpp"
#include "gusto/client/rof2/pvp_guard.hpp"
#include "gusto/client/rof2/interpret_cmd_hook.hpp"
#include "gusto/client/rof2/slow_turn_keys.hpp"

#include "gusto/client/rof2/nameplate_hooks.hpp"
#include "gusto/client/rof2/tag_hooks.hpp"
#include "gusto/client/rof2/hud_overlay.hpp"

#include <windows.h>
#include <atomic>

namespace gusto::client::rof2
{
    namespace
    {
        SRWLOCK g_lock = SRWLOCK_INIT;

        // Atomic so the hot getters below avoid SRW lock acquisition on
        // every call; writers still publish under g_lock, and the Ready
        // store happens-after g_clientState is assigned.
        std::atomic<InitializationStatus> g_status =
            InitializationStatus::NotStarted;

        ValidationReport g_report{};
        ValidatedClient g_validation{};
        ClientState* g_clientState = nullptr;
    }

    InitializationStatus InitializeClient()
    {
        AcquireSRWLockExclusive(&g_lock);

        if (g_status == InitializationStatus::Ready ||
            g_status == InitializationStatus::ValidationFailed ||
            g_status == InitializationStatus::HookInstallFailed)
        {
            const InitializationStatus status = g_status;
            ReleaseSRWLockExclusive(&g_lock);
            return status;
        }

        g_status = InitializationStatus::Initializing;

        const HMODULE module = GetModuleHandleW(nullptr);

        if (!ValidateLoadedClient(module, g_report, g_validation))
        {
            g_status = InitializationStatus::ValidationFailed;
            ReleaseSRWLockExclusive(&g_lock);
            return InitializationStatus::ValidationFailed;
        }

        // Quarm port stage 3: only the render + HUD-state installs run.
        // Every RoF2 detour below is dormant until its Quarm stage
        // (chat/nameplates in stage 4; mercenary/AA/bank/server-select
        // are RoF2-only and dropped in stage 5). See docs/quarm-port.md.
        InstallInstanceGateHooks(module, g_validation); // Quarm: DspChat detour (stage 4)
        //InstallAaTabs(module, g_validation);
        //InstallBankExpansion(module, g_validation);
        //InstallMercenaryUiExpansion(module, g_validation);
        //InstallMercenaryHotkeys(module, g_validation);
        //InitializeUiCleanup(module, g_validation);
        //InitializeChatInput(module, g_validation);
        //InstallPvpGuard(module, g_validation);

        InstallTagHooks(module, g_validation);
        InstallHudHooks(module, g_validation);

        InstallInterpretCmdHook(module, g_validation); // Quarm: InterpretCmd detour (stage 4)
        //install_slow_turn_keys(module, g_validation);
        //InstallNameplateHooks(module, g_validation);

        static ClientState clientState(module, g_validation);
        g_clientState = &clientState;

        g_status = InitializationStatus::Ready;

        ReleaseSRWLockExclusive(&g_lock);
        //StartServerSelectHooks(module, g_validation); // RoF2-only (stage 5)
        return InitializationStatus::Ready;
    }

    InitializationStatus GetInitializationStatus()
    {
        return g_status.load();
    }

    const ClientState* GetClientState()
    {
        return g_status.load() == InitializationStatus::Ready
            ? g_clientState
            : nullptr;
    }

    bool GetValidationReport(ValidationReport& report)
    {
        AcquireSRWLockShared(&g_lock);

        const bool ready =
            g_status == InitializationStatus::Ready;

        if (ready)
            report = g_report;

        ReleaseSRWLockShared(&g_lock);
        return ready;
    }
}

extern "C" __declspec(dllexport)
int GustoInitializeClient()
{
    using gusto::client::rof2::InitializeClient;
    using gusto::client::rof2::InitializationStatus;

    switch (InitializeClient())
    {
        case InitializationStatus::Ready:
            return 1;

        case InitializationStatus::ValidationFailed:
        case InitializationStatus::HookInstallFailed:
            return 0;

        default:
            return -1;
    }
}
