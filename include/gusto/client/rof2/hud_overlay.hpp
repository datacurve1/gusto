#pragma once
#include "gusto/client/rof2/compatibility.hpp"
#include <d3d8.h>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
namespace gusto::client::rof2 {
bool InstallHudHooks(HMODULE module, const ValidatedClient &validation);
void TickHudHooks();
void ReadHudLocalResources(int& mana,int& maxMana,int& endurance,int& maxEndurance);
float HudTickCycleFraction(); // Zeal server-tick gauge source; -1 until learned
float HudExpPerHour(); // Zeal experience gauge source (raw exp points/hour)
float HudAaExpPerHourPct(); // Zeal AA exp/hr percent (0..999)
bool HudZealGaugeOverride(int id,int& value,std::string& text); // Zeal labels.cpp gauges 23-26,34,35
bool HudAssistIncoming(unsigned opcode,const char* buffer,unsigned len); // Zeal AssistTarget packets; true=consumed
void HudFloatingPacket(unsigned opcode,const char* buffer,unsigned len); // Zeal HPUpdate heals
void HudLootPacket(unsigned opcode); // Zeal looting packet timer (0x4031)
void HudMelodyPacket(unsigned opcode,const char* buffer,unsigned len); // Zeal melody item-cast handshake (BeginCast/Action)
void HudHelmPacketIn(unsigned opcode, char* buffer, unsigned len); // Zeal helm WearChange cache (inbound)
void HudGroupPacket(unsigned opcode); // Zeal ui_group colors (GroupUpdate/PlayerProfile/ZoneSpawns)
bool HudTellBind(unsigned cmd,int isdown); // Zeal tell-window reply/chat binds
void HudCameraZonePacket(); // ZealCam zone reset (RequestClientZoneChange)
void HudNoteCombatDamage(unsigned otherId); // bracket combat recency
bool HudRecentCombat(unsigned otherId,unsigned windowMs);
void HudToggleCam(); // Zeal F9 toggle-view slot filtering (ExecuteCmd cmd 20)
void HudToggleNetstat(); // Zeal netstat flag toggle (ExecuteCmd cmd 30)
void HudCycleNext(int type); // Zeal cycle-target (0=PC,1=NPC,3=PC corpse)
void HudCycleNearest(int type);
void HudToggleLastTwo(bool skipInputCheck);
bool HudMovementBind(unsigned cmd,int isdown); // Zeal player_movement; true=consumed
void HudToggleAllContainers(); // Zeal utils toggle-all-containers (bind cmd 215)
bool HudSlowTurnBind(unsigned cmd,int isdown); // Zeal slow-turn binds 223/224; true=swallowed
bool HudToggleContainersBind(int isdown); // Zeal toggle-containers bind gate (cmd 215)
bool HudZealBind(unsigned cmd,int isdown); // Zeal binds expansion 211-255; true=consumed
bool HudAssistOutgoing(unsigned opcode,const char* buffer,unsigned len);
// Quarm frame entries: world pass inside the game's scene (BeginScene
// hook), overlay pass in its own Begin/EndScene (EndScene hook).
void DrawHudQuarmWorldPass(IDirect3DDevice8 *device);
void DrawHudQuarmOverlayPass(IDirect3DDevice8 *device);
void HudOnDeviceReset(); // release DEFAULT-pool textures before Reset
void ResetHudState();
// Chat display pipeline (called from the DspChat detour in tag_hooks):
// tracks tells/triggers/sounds and prefixes Zeal-style timestamps.
void HudChatText(const char* text, int chatColor);
// Per-tab native suppression (mainChatFiltersOff): true when this line's
// Gusto Chat tab is enabled, so ChatHook skips the native display.
bool HudShouldSuppressNativeChat(int chatColor, const char* text);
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
