#pragma once
#include "gusto/client/rof2/compatibility.hpp"
#include <string>
#include <string_view>
#include <unordered_map>
namespace gusto::client::rof2 {
struct TagDisplayOptions {
  bool enabled = true, models = true, text = true, defaultArrow = false;
  bool filter = false, suppress = false, prettyprint = false;
};
// Tag icon anchor above the actor's head top, shared by the icon draw
// and the overhead-bar lift calculation so bars clear the icon.
inline constexpr float kTagIconBaseOffset = 1.5f;
TagDisplayOptions GetTagDisplayOptions();
void SetTagDisplayOptions(const TagDisplayOptions& options);
void RequestClearTags();
bool InstallInstanceGateHooks(HMODULE module, const ValidatedClient &validation);
void TickInstanceGate();
bool InstallTagHooks(HMODULE module, const ValidatedClient &validation);
using TagSendCommand = void (*)(void *context, const char *command);
bool HandleTagCommand(std::string_view command, void *context,
                      TagSendCommand send, std::string &reply);
void TickTags();
void DrawTagModels(DWORD outerSaved = 0); // 3D tag shapes (world pass)
bool InjectLocalChatLine(const char* text, int color);
bool InjectLocalChatLine(const char* text, int color);
std::string GetActorTagText(void *actor);
// World-space height of the tag icon (arrow/stop/paw model) drawn for
// this actor under the same conditions as DrawTagModels, or 0 if none.
float SpawnTagIconHeight(void *actor);
// Tag texts keyed by actor, for decoration drawn with the tag icons
// (above the icon) rather than inside the nameplate sprite.
std::unordered_map<void *, std::string> GetSpawnTagTexts();
// Tag icon heights keyed by actor (same conditions as above).
std::unordered_map<void *, float> GetSpawnTagIconHeights();
// Tag colors keyed by actor (TagOff entries excluded), for 3D tag shapes.
std::unordered_map<void *, std::uint32_t> GetSpawnTagColors();
} // namespace gusto::client::rof2
