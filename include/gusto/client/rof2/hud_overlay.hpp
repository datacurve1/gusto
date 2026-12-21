#pragma once
#include "gusto/client/rof2/compatibility.hpp"
#include <d3d9.h>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
namespace gusto::client::rof2 {
bool InstallHudHooks(HMODULE module, const ValidatedClient &validation);
void TickHudHooks();
void ReadHudLocalResources(int& mana,int& maxMana,int& endurance,int& maxEndurance);
void DrawHudWorldBars(IDirect3DDevice9 *device, void *render,
                      IDirect3DStateBlock9 *outerSaved = nullptr);
void DrawHudOverlay(IDirect3DDevice9 *device, void *render);
void ResetHudState();
// Chat display pipeline (called from the DspChat detour in tag_hooks):
// tracks tells/triggers/sounds and prefixes Zeal-style timestamps.
void HudChatText(const char* text, int chatColor);
std::optional<std::string> HudAbbreviateChat(const char* text, bool logLine);
std::string HudClassTagText(const char* text);
std::string HudTimestampedText(const char* text);
void RecordOutgoingTell(const std::string& name);
std::vector<std::string> HudTellCandidates(const std::string& prefix);
void RemoveHudSpawn(std::uint32_t id,void* object=nullptr);
bool HandleHudCommand(std::string_view text, std::string &reply);
// "/ct ..." crosstalk send (called from the InterpretCmd detour); always
// handled, reply carries usage/errors for the detour to print locally.
bool HandleCrosstalkCommand(const char* text, std::string& reply);
void ShutdownHudOverlay();
} // namespace gusto::client::rof2
