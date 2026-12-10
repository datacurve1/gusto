#include "gusto/client/rof2/ui_cleanup.hpp"
#include "gusto/client/rof2/ui_cleanup_policy.hpp"
#include "gusto/client/rof2/addresses.hpp"
#include "gusto/client/rof2/client_state.hpp"
#include "gusto/client/rof2/globals.hpp"
#include "gusto/client/rof2/hook_utils.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string_view>
namespace gusto::client::rof2 {
namespace {
HMODULE game = nullptr;
ValidatedClient token;
using StringFn = void*(__thiscall *)(void*, const char*);
using FreeStringFn = void(__thiscall *)(void*, void*);
using FindFn = void*(__thiscall *)(void*, const void*);
using RemoveFn = void(__thiscall *)(void*, void*);
StringFn makeString = nullptr;
FreeStringFn freeString = nullptr;
FindFn findChild = nullptr;
RemoveFn removePage = nullptr;
using DrawFn = int(__thiscall *)(void*);
DrawFn originalDrawWindows = nullptr;
using PopupFn = void(__thiscall *)(void*, void*);
PopupFn originalPopup = nullptr;
using ShowFn = int(__thiscall *)(void*, bool, bool, bool);
using BringToTopFn = void(__thiscall *)(void*);
BringToTopFn bringJournalToTop = nullptr;
bool journalHookInstalled = false;
constexpr std::uintptr_t kTaskJournal = 0xf75790;
constexpr std::uintptr_t kLeadershipWindow = 0xf73be8;
void* lastInventory = nullptr;
void* lastEqMain = nullptr;
void* lastSelect = nullptr;
void* lastCreate = nullptr;
ULONGLONG lastCleanupTick = 0;
void Trace(const char* message) {
  if (!GustoVerboseLogEnabled()) return;
  if (auto* f = std::fopen("gusto-ui-cleanup.log", "a")) {
    std::fprintf(f, "%lu %s\n", GetTickCount(), message); std::fclose(f);
  }
}
bool Readable(const void* data, std::size_t size) {
  auto p = reinterpret_cast<std::uintptr_t>(data);
  if (!p || !size || size > std::numeric_limits<std::uintptr_t>::max() - p) return false;
  const auto end = p + size;
  while (p < end) {
    MEMORY_BASIC_INFORMATION info{};
    if (!VirtualQuery(reinterpret_cast<void*>(p), &info, sizeof(info)) || info.State != MEM_COMMIT ||
        (info.Protect & (PAGE_GUARD | PAGE_NOACCESS))) return false;
    const auto access = info.Protect & 255;
    if (access != PAGE_READONLY && access != PAGE_READWRITE && access != PAGE_WRITECOPY &&
        access != PAGE_EXECUTE_READ && access != PAGE_EXECUTE_READWRITE && access != PAGE_EXECUTE_WRITECOPY) return false;
    const auto next = reinterpret_cast<std::uintptr_t>(info.BaseAddress) + static_cast<std::uintptr_t>(info.RegionSize);
    if (next <= p) return false;
    p = (std::min)(end, next);
  }
  return true;
}
template<class T> bool Read(const void* object, std::size_t offset, T& value) {
  const auto base = reinterpret_cast<std::uintptr_t>(object);
  if (!base || offset > UINTPTR_MAX - base) return false;
  const auto* source = reinterpret_cast<const void*>(base + offset);
  if (!Readable(source, sizeof(value))) return false;
  std::memcpy(&value, source, sizeof(value)); return true;
}
void* Global(std::uintptr_t va, std::size_t size = 4) {
  return ResolvePointer(game, token, {va, addresses::Storage::PointerStorage}, size);
}
void* Child(void* parent, const char* name) {
  if (!parent || !Readable(parent, 0x1b0)) return nullptr;
  void* text = nullptr;
  makeString(&text, name);
  void* child = findChild(parent, &text);
  if (text) freeString(&text, text);
  return child;
}
ShowFn WindowShow(void* window) {
  void* vtable = nullptr;
  std::uintptr_t show = 0;
  if (!Read(window, 0, vtable) || !Read(vtable, 0xd8, show)) return nullptr;
  const auto base = reinterpret_cast<std::uintptr_t>(game);
  if (show < base || !ResolvePreferredVA(game, PreferredImageBase + (show - base), 1)) return nullptr;
  return reinterpret_cast<ShowFn>(show);
}
void Hide(void* window) {
  BYTE shown = 0;
  if (!Read(window, 0x196, shown) || !shown) return;
  if (auto show = WindowShow(window)) show(window, false, false, true);
}
void __fastcall OpenTaskJournal(std::uint32_t taskId) {
  // Vanguard's Plane of Knowledge entry script assigns New Beginnings.
  constexpr std::uint32_t newBeginnings = 5745;
  constexpr std::uint32_t planeOfKnowledge = 202;
  if (taskId == newBeginnings) {
    ZoneSnapshot zone{};
    ClientState state(game, token);
    if (state.GetZoneSnapshot(zone) && zone.zoneIdValid &&
        zone.zoneId == planeOfKnowledge) return;
  }
  auto* journal = Global(kTaskJournal);
  if (auto show = WindowShow(journal)) {
    show(journal, true, true, true);
    bringJournalToTop(Global(kTaskJournal));
  }
}
bool InstallTaskJournalHook() {
  if (journalHookInstalled) return true;
  constexpr std::uintptr_t showSite = 0x4814f6;
  const auto site = ResolvePreferredVA(game, showSite, 33);
  const auto journal = ResolvePreferredVA(game, kTaskJournal, sizeof(void*));
  const auto toTop = ResolvePreferredVA(game, 0x85ce90, 6);
  constexpr BYTE topBytes[] = {0x81, 0xec, 0x00, 0x01, 0x00, 0x00};
  if (!site || !journal || !toTop ||
      std::memcmp(reinterpret_cast<const void*>(toTop), topBytes, sizeof(topBytes))) return false;
  bringJournalToTop = reinterpret_cast<BringToTopFn>(toTop);
  // Replace only Show/BringToTop in the TaskDescription handler. The native
  // assignment, slot reset, refresh and Quest Overlay update all run.
  CodePatch patch{showSite,
      {0x8b, 0x0d, 0, 0, 0, 0, 0x8b, 0x01, 0x8b, 0x90, 0xd8, 0, 0, 0,
       0x6a, 1, 0x6a, 1, 0x6a, 1, 0xff, 0xd2, 0x8b, 0x0d, 0, 0, 0, 0,
       0xe8, 0x79, 0xb9, 0x3d, 0},
      std::vector<BYTE>(33, 0x90)};
  std::memcpy(patch.expected.data() + 2, &journal, sizeof(journal));
  std::memcpy(patch.expected.data() + 24, &journal, sizeof(journal));
  patch.replacement[0] = 0x8b; // mov ecx, [esi] (task ID)
  patch.replacement[1] = 0x0e;
  patch.replacement[2] = 0xe8; // call OpenTaskJournal
  const auto displacement = reinterpret_cast<std::uintptr_t>(&OpenTaskJournal) - (site + 7);
  std::memcpy(patch.replacement.data() + 3, &displacement, sizeof(displacement));
  journalHookInstalled = ApplyCodePatches(game, token, std::span(&patch, 1));
  return journalHookInstalled;
}
bool ReadPopupField(std::string_view& payload, std::string_view& field) {
  std::uint32_t length = 0;
  if (payload.size() < sizeof(length)) return false;
  std::memcpy(&length, payload.data(), sizeof(length));
  payload.remove_prefix(sizeof(length));
  if (length > payload.size()) return false;
  field = payload.substr(0, length);
  field = field.substr(0, field.find('\0'));
  payload.remove_prefix(length);
  return true;
}
bool IsOriginPopup(const void* reader) {
  struct PacketReader {
    const char* data;
    std::uint32_t size, cursor;
  } packet{};
  if (!Read(reader, 0, packet) || packet.cursor >= packet.size ||
      packet.size > 8192 || !Readable(packet.data, packet.size)) return false;
  std::string_view payload(packet.data + packet.cursor, packet.size - packet.cursor);
  std::string_view title, message, button;
  if (!ReadPopupField(payload, title) || !title.empty() ||
      !ReadPopupField(payload, message) || !ReadPopupField(payload, button) ||
      !ReadPopupField(payload, button) || payload.size() < 14 || payload[0] != 0)
    return false;
  // Only dismiss the informational popup. IDs after Buttons, SoundControls
  // and Duration identify dialogs that can send responses to the server.
  std::uint32_t popupId = 0, negativeId = 0;
  std::memcpy(&popupId, payload.data() + 6, sizeof(popupId));
  std::memcpy(&negativeId, payload.data() + 10, sizeof(negativeId));
  return !popupId && !negativeId &&
      message.find("Welcome to level 5.") != std::string_view::npos &&
      message.find("You have just been granted a new ability called") != std::string_view::npos &&
      message.find(">Origin</c>") != std::string_view::npos &&
      message.find("Alternate Advancement window") != std::string_view::npos;
}
void __fastcall PopupHook(void* window, void*, void* packet) {
  if (!IsOriginPopup(packet)) originalPopup(window, packet);
}
bool RemoveTab(void* tab, void* page) {
  int count = 0; void** pages = nullptr;
  if (!page || !Read(tab, 0x1e0, count) || count < 0 || count > 64 ||
      !Read(tab, 0x1e4, pages) || (count && !Readable(pages, count * sizeof(void*)))) return false;
  for (int i = 0; i < count; ++i) {
    if (pages[i] == page) {
      // RemovePage detaches the tab without destroying the native page/children.
      removePage(tab, page); Hide(page); return true;
    }
  }
  Hide(page); return false;
}
int __fastcall DrawWindowsHook(void* manager, void*) {
  TickUiCleanup();
  return originalDrawWindows(manager);
}
}
bool InitializeUiCleanup(HMODULE module, const ValidatedClient& validation) {
  if (!validation.IsValidFor(module)) return false;
  const auto check = [&](std::uintptr_t va, const auto& bytes) -> void* {
    auto p = ResolvePreferredVA(module, va, sizeof(bytes));
    return p && !std::memcmp(reinterpret_cast<void*>(p), bytes, sizeof(bytes)) ? reinterpret_cast<void*>(p) : nullptr;
  };
  // RoF2 CXStr ctor/release, recursive GetChildItem and CTabWnd::RemovePage.
  constexpr BYTE stringBytes[] = {0x55,0x8b,0xec,0x8b,0x45,0x08};
  constexpr BYTE freeBytes[] = {0x55,0x8b,0xec,0x6a,0xff};
  constexpr BYTE findBytes[] = {0x53,0x8b,0x5c,0x24,0x08};
  constexpr BYTE removeBytes[] = {0x51,0x55,0x56,0x8b,0xe9};
  auto make = reinterpret_cast<StringFn>(check(0x805c20, stringBytes));
  auto release = reinterpret_cast<FreeStringFn>(check(0x805b20, freeBytes));
  auto find = reinterpret_cast<FindFn>(check(0x868330, findBytes));
  auto remove = reinterpret_cast<RemoveFn>(check(0x88d650, removeBytes));
  if (!make || !release || !find || !remove) {
    Trace("ERROR: native UI function signature mismatch"); return false;
  }
  makeString = make; freeString = release; findChild = find; removePage = remove;
  game = module; token = validation;
  constexpr BYTE drawBytes[] = {0x6a,0xff,0x64,0xa1,0,0,0,0};
  if (!originalDrawWindows && !InstallDetour(module, validation, 0x877600, drawBytes, sizeof(drawBytes),
      reinterpret_cast<void*>(&DrawWindowsHook), reinterpret_cast<void**>(&originalDrawWindows))) {
    Trace("ERROR: UI draw hook unavailable"); return false;
  }
  if (!InstallTaskJournalHook()) Trace("ERROR: New Beginnings journal hook unavailable");
  // CPW's OP_OnLevelMessage handler takes a bounded native packet reader.
  constexpr std::uintptr_t popupHandler = 0x755350;
  const auto exceptionHandler = ResolvePreferredVA(module, 0x995d7c, 1);
  BYTE popupBytes[] = {0x6a, 0xff, 0x68, 0, 0, 0, 0, 0x64, 0xa1, 0, 0, 0, 0};
  std::memcpy(popupBytes + 3, &exceptionHandler, sizeof(exceptionHandler));
  if (!originalPopup && (!exceptionHandler || !InstallDetour(module, validation, popupHandler,
      popupBytes, sizeof(popupBytes), reinterpret_cast<void*>(&PopupHook),
      reinterpret_cast<void**>(&originalPopup)))) Trace("ERROR: Origin popup hook unavailable");
  Trace("native UI cleanup initialized"); return true;
}
void TickUiCleanup() {
  if (!game || !token.IsValidFor(game)) return;
  // Called on every UI draw; the pointer/state reads below are gated to
  // 10Hz (the detailed child lookups inside are further throttled).
  static ULONGLONG lastEntryTick = 0;
  const ULONGLONG entryNow = GetTickCount64();
  if (lastEntryTick && entryNow - lastEntryTick < 100) return;
  lastEntryTick = entryNow;
  int state = 0;
  if (!Read(Global(0xe67ccc), 0x5c8, state)) return;
  // This runs on every UI draw. The Child() lookups below allocate an EQ
  // CXStr and search the window tree each, so repeat them at most 4x/sec
  // (or immediately when the window roots change, e.g. a UI reload).
  const ULONGLONG now = GetTickCount64();
  if (state == 1) {
    auto* select = Global(0xd1fc34, 0x220);
    auto* create = Global(0xd1fc78, 0x220);
    if (select == lastSelect && create == lastCreate && now - lastCleanupTick < 250)
      return;
    lastSelect = select; lastCreate = create; lastCleanupTick = now;
    for (const auto* control : CharacterSelectHiddenControls) Hide(Child(select, control));
    for (const auto* control : CharacterCreateHiddenControls) Hide(Child(create, control));
    return;
  }
  if (state != 5) return;
  Hide(Global(kLeadershipWindow));
  // CDisplay::CreateWindows stores these roots at 498b86 and 498a13.
  auto* inventory = Global(0xd1fc8c, 0x220);
  auto* eqMain = Global(0xf713c0, 0x220);
  if (inventory == lastInventory && eqMain == lastEqMain && now - lastCleanupTick < 250)
    return;
  lastCleanupTick = now;
  if (inventory) {
    bool removed = false;
    auto* tabs = Child(inventory, "IW_Subwindows");
    for (const auto* page : InventoryRemovedPages) removed |= RemoveTab(tabs, Child(inventory, page));
    for (const auto* control : InventoryHiddenControls) Hide(Child(inventory, control));
    if (inventory != lastInventory || removed) Trace("inventory tabs, crystal controls, reclaim, plot items and power source hidden");
  }
  if (eqMain) {
    for (const auto* control : EqMainHiddenControls) Hide(Child(eqMain, control));
    Hide(eqMain); // The small frame contains only the EQ/Marketplace buttons.
    if (eqMain != lastEqMain) Trace("Marketplace and EQ-menu button panel hidden");
  }
  lastInventory = inventory; lastEqMain = eqMain;
}
}
