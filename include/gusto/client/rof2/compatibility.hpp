#pragma once

#include <windows.h>
#include <cstdint>
#include <cstddef>

namespace gusto::client::rof2
{
    // Project Quarm / TAKP Titanium client (see docs/quarm-port.md).
    inline constexpr std::uint32_t ClientDate = 20021204;
    inline constexpr std::uint32_t ExpectedTimeDateStamp = 1039031929; // 2002-12-04 19:58:49 UTC

    inline constexpr std::uintptr_t PreferredImageBase = 0x00400000;
    inline constexpr std::uint32_t ExpectedImageSize = 0x00453000;

    inline constexpr char ExpectedSha256[] =
        "41585afe85f419d57d6ff8a43681cbf7b030a227b8ba0c76e8f3a276d2b81012";

    enum class ValidationStatus
    {
        Valid,
        NullModule,
        InvalidDosHeader,
        InvalidNtHeader,
        UnsupportedMachine,
        UnsupportedOptionalHeader,
        UnexpectedImageBase,
        UnexpectedImageSize,
        AddressOutOfBounds,
        UnreadableMemory,
        VersionMismatch,
        ModulePathUnavailable,
        HashFailure,
        HashMismatch
    };

    struct ValidationReport
    {
        ValidationStatus status = ValidationStatus::NullModule;
        std::uintptr_t moduleBase = 0;
        std::uint32_t imageSize = 0;
        char actualDate[32]{};
        char actualTime[32]{};
        char sha256[65]{};

        bool IsValid() const
        {
            return status == ValidationStatus::Valid;
        }
    };

    class ValidatedClient
    {
    public:
        ValidatedClient() = default;

        ValidatedClient(const ValidatedClient&) = default;
        ValidatedClient& operator=(const ValidatedClient&) = default;

        bool IsValidFor(HMODULE module) const noexcept
        {
            return module != nullptr && m_module == module;
        }

    private:
        explicit ValidatedClient(HMODULE module) noexcept
            : m_module(module)
        {
        }

        HMODULE m_module = nullptr;

        friend bool ValidateLoadedClient(
            HMODULE module,
            ValidationReport& report,
            ValidatedClient& validatedClient);
    };

    // A successful validation produces a token tied to that exact module.
    // The diagnostic report alone does not authorize memory access.
    bool ValidateLoadedClient(
        HMODULE module,
        ValidationReport& report,
        ValidatedClient& validatedClient);

    std::uintptr_t ResolvePreferredVA(
        HMODULE module,
        std::uintptr_t preferredVA,
        std::size_t length);
}
