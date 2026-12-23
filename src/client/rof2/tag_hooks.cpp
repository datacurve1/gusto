#include "gusto/client/rof2/tag_hooks.hpp"
#include "gusto/client/rof2/hud_overlay.hpp"
#include "gusto/client/rof2/chat_input.hpp"
#include "gusto/client/rof2/named_pipe.hpp"
#include "gusto/client/rof2/life_fx.hpp"
#include "gusto/client/rof2/addresses.hpp"
#include "gusto/client/rof2/globals.hpp"
#include "gusto/client/rof2/hook_utils.hpp"
#include "gusto/client/rof2/initialization.hpp"
#include "gusto/client/rof2/nameplate_hooks.hpp"
#include "gusto/client/rof2/tag_channels.hpp"
#include "gusto/client/rof2/tag_models.hpp"
#include "gusto/client/rof2/tag_state.hpp"
#include "gusto/client/rof2/instance_gate.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <d3d8.h>
#include <chrono>
#include <limits>
#include <thread>
#include <filesystem>
#include <fstream>
#include <vector>

namespace gusto::client::rof2 {
extern IDirect3DDevice8* g_dxDevice; // defined in hook_utils.cpp, set by render hooks
namespace {
// May 10 2013 RoF2: eqlib emu-rof2 offsets; graphics corrections verified
// against EQGraphicsDX9.dll. See docs/tagging.md for provenance and byte
// checks.
constexpr addresses::Global SpawnManager{0x00e641d0,
                                         addresses::Storage::PointerStorage};
constexpr addresses::Global GraphicsEngine{0x015d4698,
                                           addresses::Storage::PointerStorage};
constexpr addresses::Global EverQuest{0x00e67ccc,
                                      addresses::Storage::PointerStorage};
constexpr addresses::Global LocalPC{0x00dd261c,
                                    addresses::Storage::PointerStorage};
constexpr addresses::Global Raid{0x00dd2690, addresses::Storage::DirectObject};
constexpr std::size_t ActorOffset = 0x84, IdOffset = 0x94, NameOffset = 0x01,
                      TypeOffset = 0xa8; // Quarm Entity offsets (IdOffset is WORD SpawnId)
constexpr std::size_t DeviceOffset = 0xf08, CallbackOffset = 0xa9c4;
using GetSpawnFn = void *(__thiscall *)(void *, int);
using NameStateFn = int(__thiscall *)(void *, bool);
using ChatFn = void(__thiscall *)(void *, const char *, int, bool); // Quarm dsp_chat (no percent param)
using GameStateFn = void(__thiscall *)(void *, int);
using RemoveSpawnFn = void *(__thiscall *)(void *, void *);
using RenderCallback = void (*)();
using PrimitiveRenderFn = void(__thiscall *)(void *, bool, bool);
PrimitiveRenderFn originalPrimitives = nullptr;
std::atomic_bool drawPending{false};
std::atomic_bool overlayPending{false};
std::atomic_ulong latePasses{0};
std::atomic<float> lastClipX{0}, lastClipY{0}, lastClipZ{0}, lastClipW{0};
HMODULE module = nullptr;
ValidatedClient validation;
GetSpawnFn getSpawn = nullptr;
NameStateFn refreshName = nullptr;
ChatFn originalChat = nullptr;
void* g_chatContext = nullptr;
SRWLOCK gateLock = SRWLOCK_INIT;
std::string gatePending, gateLastSent;
using UseSwitchFn = void(__thiscall *)(void *, unsigned, int, int, const float *);
UseSwitchFn originalUseSwitch = nullptr;
struct GateBook {
  void *object = nullptr, *vtable = nullptr;
  unsigned user = 0;
  int key = 0, skill = 0;
  BYTE id = 0;
  float hit[3]{};
  bool hasHit = false;
  ULONGLONG clicked = 0;
};
GateBook gateLastBook, gateBook;
bool gateAwaitingAck = false, gateReplayPending = false;
// Lock-free fast-path flag for TickInstanceGate: set when gate work is
// queued, cleared under gateLock once drained.
std::atomic_bool gateWorkPending{false};
GameStateFn originalGameState = nullptr;
RemoveSpawnFn originalRemoveSpawn = nullptr;
SRWLOCK lock = SRWLOCK_INIT;
TagState tags;
std::atomic_bool suppress{false}, filter{false}, prettyprint{false};
std::atomic_bool showModels{true}, showText{true}, optionsDirty{false}, clearRequested{false};
std::string tagChannel;
void *hookedRender = nullptr;
RenderCallback previousRender = nullptr;
std::atomic_bool ready{false};
std::atomic_ulong renderFrames{0}, renderDraws{0};
std::atomic<HRESULT> renderResult{S_OK};
std::atomic<const char *> renderStage{"not attached"};
void RenderFailure(const char *stage, HRESULT result) {
  renderResult = result;
  renderStage = stage;
}

bool Readable(const void *source, std::size_t size) {
  auto p = reinterpret_cast<std::uintptr_t>(source);
  if (!p || size > std::numeric_limits<std::uintptr_t>::max() - p)
    return false;
  const auto end = p + size;
  while (p < end) {
    MEMORY_BASIC_INFORMATION info{};
    if (!VirtualQuery(reinterpret_cast<void *>(p), &info, sizeof(info)) ||
        info.State != MEM_COMMIT ||
        (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)))
      return false;
    const auto protection = info.Protect & 255;
    if (protection != PAGE_READONLY && protection != PAGE_READWRITE &&
        protection != PAGE_WRITECOPY && protection != PAGE_EXECUTE_READ &&
        protection != PAGE_EXECUTE_READWRITE &&
        protection != PAGE_EXECUTE_WRITECOPY)
      return false;
    const std::uintptr_t next =
        reinterpret_cast<std::uintptr_t>(info.BaseAddress) +
        static_cast<std::uintptr_t>(info.RegionSize);
    if (next <= p)
      return false;
    p = (std::min)(end, next);
  }
  return true;
}
template <class T> bool Read(const void *object, std::size_t offset, T &value) {
  auto base = reinterpret_cast<std::uintptr_t>(object);
  if (!base || offset > std::numeric_limits<std::uintptr_t>::max() - base)
    return false;
  auto source = reinterpret_cast<const void *>(base + offset);
  if (!Readable(source, sizeof(T)))
    return false;
  std::memcpy(&value, source, sizeof(T));
  return true;
}
bool Text(const char *source, std::string &out, std::size_t max = 512) {
  out.clear();
  if (!source)
    return false;
  // Copy in whole VM-region chunks: one VirtualQuery per region instead
  // of one per character (chat lines are read several times per message).
  std::size_t i = 0;
  while (i < max) {
    const auto address =
        reinterpret_cast<std::uintptr_t>(source) + i;
    MEMORY_BASIC_INFORMATION info{};
    if (!VirtualQuery(reinterpret_cast<const void *>(address), &info,
                      sizeof(info)) ||
        info.State != MEM_COMMIT ||
        (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)))
      return false;
    const auto protection = info.Protect & 255;
    if (protection != PAGE_READONLY && protection != PAGE_READWRITE &&
        protection != PAGE_WRITECOPY && protection != PAGE_EXECUTE_READ &&
        protection != PAGE_EXECUTE_READWRITE &&
        protection != PAGE_EXECUTE_WRITECOPY)
      return false;
    const std::uintptr_t regionEnd =
        reinterpret_cast<std::uintptr_t>(info.BaseAddress) + info.RegionSize;
    if (regionEnd <= address)
      return false;
    const std::size_t chunk = static_cast<std::size_t>(
        (std::min)(regionEnd, reinterpret_cast<std::uintptr_t>(source) + max) -
        address);
    const char *nul =
        static_cast<const char *>(std::memchr(source + i, '\0', chunk));
    if (nul) {
      out.append(source + i, nul - (source + i));
      return true;
    }
    out.append(source + i, chunk);
    i += chunk;
  }
  out.clear();
  return false;
}
void *Global(addresses::Global global, std::size_t size = sizeof(void *)) {
  return global.storage == addresses::Storage::DirectObject
             ? ResolveObject(module, validation, global, size)
             : ResolvePointer(module, validation, global, size);
}
bool InGame() {
  if (!ready.load()) return false;
  static ULONGLONG cachedAt = 0;
  static bool cached = false, has = false;
  const auto now = GetTickCount64();
  if (has && now - cachedAt < 16) return cached;
  int state = 0;
  void* gameClass = nullptr; // Quarm: *(GameClass**)0x809478, game_state at +0x5AC
  bool haveGameClass = false;
  if (const auto addr = ResolvePreferredVA(module, 0x809478, sizeof(void*)))
    haveGameClass = Read(reinterpret_cast<void*>(addr), 0, gameClass) && gameClass;
  cached = haveGameClass && Read(gameClass, 0x5ac, state) && state == 5;
  has = true;
  cachedAt = now;
  return cached;
}
struct Spawn {
  void *object = nullptr;
  void *actor = nullptr;
  std::uint32_t id = 0;
  BYTE type = 255;
  std::string name;
  float x = 0, y = 0, z = 0, height = 0;
};
bool Snapshot(void *object, Spawn &out) {
  out = {};
  out.object = object;
  char rawName[64]{};
  std::uint16_t spawnId = 0;
  if (!Readable(object, addresses::PlayerClientReferenceSize) ||
      !Read(object, IdOffset, spawnId) || !spawnId ||
      !Read(object, TypeOffset, out.type) || out.type > 1 ||
      !Read(object, ActorOffset, out.actor) || !out.actor ||
      !Read(object, NameOffset, rawName) ||
      !std::memchr(rawName, 0, sizeof(rawName)))
    return false;
  out.id = spawnId;
  out.name = rawName;
  // Entity Position memory order is Y,X,Z (Zeal); store X,Y semantics.
  return !out.name.empty() && Read(object, 0x48, out.y) &&
         Read(object, 0x4c, out.x) && Read(object, 0x50, out.z) &&
         Read(object, 0xf0, out.height) && std::isfinite(out.x) &&
         std::isfinite(out.y) && std::isfinite(out.z) &&
         std::isfinite(out.height) && out.height >= 0 && out.height < 1000;
}
bool Lookup(std::uint32_t id, Spawn &out) {
  if (!id || id >= 5000) return false;
  const auto table = ResolvePreferredVA(module, 0x78c47c, 5000 * sizeof(void*));
  void* ent = nullptr;
  return table && Read(reinterpret_cast<void*>(table), id * sizeof(void*), ent) && ent &&
         Snapshot(ent, out) && out.id == id;
}
std::vector<std::pair<std::uint32_t, TagEntry>> Entries() {
  AcquireSRWLockShared(&lock);
  std::vector<std::pair<std::uint32_t, TagEntry>> result;
  if (tags.enabled)
    for (const auto &pair : tags.Entries())
      result.push_back(pair);
  ReleaseSRWLockShared(&lock);
  return result;
}
void Refresh(const std::vector<std::pair<std::uint32_t, TagEntry>> &entries) {
  if (!InGame() || !refreshName)
    return;
  for (const auto &[id, entry] : entries) {
    Spawn spawn;
    if (Lookup(id, spawn) && NormalizeTagName(spawn.name) == entry.name)
      refreshName(spawn.object, true);
  }
}
void ResetTags() {
  auto old = Entries();
  AcquireSRWLockExclusive(&lock);
  tags.Clear();
  ReleaseSRWLockExclusive(&lock);
  Refresh(old);
}
bool Apply(const TagMessage &message) {
  if (!InGame())
    return false;
  Spawn spawn;
  if (message.text != "clear" &&
      (!Lookup(message.spawnId, spawn) ||
       NormalizeTagName(spawn.name) != NormalizeTagName(message.name)))
    return false;
  auto old = Entries();
  AcquireSRWLockExclusive(&lock);
  const bool result = tags.Apply(message, spawn.type == 1);
  ReleaseSRWLockExclusive(&lock);
  if (result) {
    if (message.spawnId)
      old.emplace_back(message.spawnId,
                       TagEntry{NormalizeTagName(message.name), {}, 0});
    Refresh(old);
  }
  return result;
}
bool InRaid() {
  int state = 0;
  return Read(Global(Raid, 0x3490), 0x3488, state) && state == 4;
}
bool InGroup() {
  void *group = nullptr;
  if (!Read(Global(LocalPC), 0x31cc, group) || !group)
    return false;
  int count = 0;
  for (int i = 0; i < 6; ++i) {
    void *member = nullptr;
    if (Read(group, 4 + i * 4, member) && member)
      ++count;
  }
  return count > 1;
}
std::string ChannelName() {
  AcquireSRWLockShared(&lock);
  const std::string name = tagChannel;
  ReleaseSRWLockShared(&lock);
  return name;
}
void SetChannelName(std::string_view name) {
  AcquireSRWLockExclusive(&lock);
  tagChannel = name;
  ReleaseSRWLockExclusive(&lock);
}
bool NativeCommand(const std::string &text) {
  using InterpretFn = void(__thiscall *)(void *, void *, const char *);
  const auto address = ResolvePreferredVA(module, 0x51fce0, 1);
  auto *player = Global(addresses::LocalPlayer, addresses::PlayerClientReferenceSize);
  auto *game = Global(EverQuest);
  if (!address || !player || !game) return false;
  reinterpret_cast<InterpretFn>(address)(game, player, text.c_str());
  return true;
}
bool SendGateReply(const std::string &command) {
  // Use the transport under /say, without its local echo or input history.
  constexpr std::string_view prefix = "/say ";
  if (!command.starts_with(prefix)) return false;
  using SendTextFn = void(__thiscall *)(void *, int, const char *, const char *, int);
  const auto address = ResolvePreferredVA(module, 0x51dcd0, 1);
  auto *game = Global(EverQuest);
  if (!address || !game || !Global(addresses::LocalPlayer, addresses::PlayerClientReferenceSize)) return false;
  reinterpret_cast<SendTextFn>(address)(game, 8, nullptr, command.c_str() + prefix.size(), 0);
  return true;
}
void __fastcall GateUseSwitchHook(void *object, void *, unsigned user, int key,
                                  int skill, const float *hit) {
  GateBook book;
  unsigned localId = 0;
  std::uint16_t sid = 0;
  if (user && Read(Global(addresses::LocalPlayer), IdOffset, sid) && sid == localId &&
      Read(object, 0, book.vtable) && Read(object, 5, book.id)) {
    book.object = object;
    book.user = user;
    book.key = key;
    book.skill = skill;
    book.hasHit = hit && Read(hit, 0, book.hit);
    book.clicked = GetTickCount64();
    AcquireSRWLockExclusive(&gateLock);
    gateLastBook = book;
    ReleaseSRWLockExclusive(&gateLock);
  }
  if (originalUseSwitch) originalUseSwitch(object, user, key, skill, hit);
}
std::vector<std::string> JoinedChannels(std::size_t proxyOffset) {
  void *proxy = nullptr, *list = nullptr;
  int count = 0;
  if (!Read(Global(EverQuest), proxyOffset, proxy) || !proxy ||
      !Read(proxy, 0x10, count) || count < 0 || count > 10)
    return {};
  if (!count)
    return {};
  if (!Read(proxy, 0xc, list) || !list)
    return {};
  std::vector<std::string> channels;
  for (int i = 0; i < count; ++i) {
    const char *name = nullptr;
    std::string text;
    // Preserve each slot number, including an unavailable slot. Never shift
    // later channels into an earlier native /1, /2, ... destination.
    if (!Read(list, i * 4, name) || !Text(name, text, 48))
      text.clear();
    channels.push_back(std::move(text));
  }
  return channels;
}
int ChannelNumber() {
  const auto current = JoinedChannels(0x0c);
  const auto service = JoinedChannels(0x2a4);
  return FindTagChannelNumber(ChannelName(), current, service);
}

void __fastcall ChatHook(void *self, void *, const char *message, int color,
                         bool log) {
  g_chatContext = self;
  std::string text;
  if (Text(message, text)) {
    const auto command = InstanceGateCommand(text);
    if (!command.empty()) {
      AcquireSRWLockExclusive(&gateLock);
      if (command != gateLastSent) {
        gatePending = command;
        gateAwaitingAck = false;
        gateReplayPending = false;
        gateBook = gateLastBook;
        if (GetTickCount64() - gateBook.clicked > 5000) gateBook = {};
        gateWorkPending.store(true, std::memory_order_release);
      }
      ReleaseSRWLockExclusive(&gateLock);
      return;
    }
    if (text == "GUSTO.asi verified. Click the instance book again to enter.") {
      AcquireSRWLockExclusive(&gateLock);
      gateReplayPending = gateAwaitingAck && gateBook.object;
      gateAwaitingAck = false;
      if (gateReplayPending) gateWorkPending.store(true, std::memory_order_release);
      ReleaseSRWLockExclusive(&gateLock);
      return;
    }
  }

  std::string pipeText;if(Text(message,pipeText))PipeChat(pipeText.c_str(),color);
  const bool group = color == 258 || color == 309 || color == 327;
  const int number = ChannelNumber();
  const bool channel =
      number && (color == 290 + number || color == 314 + number);
  bool handled = false;
  std::string replacement;
  AcquireSRWLockShared(&lock);
  const bool enabled = false; // Quarm tagging port is stage 5; chat display path only for now
  ReleaseSRWLockShared(&lock);
  if (enabled && (group || channel) && Text(message, text)) {
    const auto quote = text.find('\'');
    auto contents = std::string_view(text);
    if (quote != text.npos && text.size() > quote + 1 && text.back() == '\'')
      contents = contents.substr(quote + 1, text.size() - quote - 2);
    if (auto parsed = ParseTagMessage(contents)) {
      if (parsed->text.starts_with(TagChannelAnnouncement)) {
        const auto name = std::string_view(parsed->text)
                              .substr(TagChannelAnnouncement.size());
        handled = IsTagChannelName(name);
        if (handled && ChannelName() != name) {
          SetChannelName(name);
          NativeCommand("/join " + std::string(name));
        }
      } else
        handled = Apply(*parsed);
      if (handled && prettyprint)
        replacement = parsed->text + " => " + parsed->name;
    }
  }
  if (handled && (suppress || filter))
    return;
  const char* displayText = replacement.empty() ? message : replacement.c_str();
  std::string stamped;
  try {
    HudChatText(displayText, color);
    auto abbreviated = HudAbbreviateChat(displayText, log);
    if (!abbreviated) return;
    const std::string tagged = HudClassTagText(abbreviated->c_str());
    stamped = HudTimestampedText(tagged.c_str());
  } catch (...) {
    // A transform failure must never take the client down with it; fall
    // back to displaying the untouched line.
    stamped = displayText;
  }
  if (originalChat && !HudShouldSuppressNativeChat(color, displayText))
    originalChat(self, stamped.c_str(), color, log);
  // else: line's Gusto Chat tab is enabled and filtering is on — the line
  // shows only in Gusto Chat, not in the native Main Chat window.
}
void *__fastcall RemoveSpawnHook(void *self, void *, void *spawn) {
  std::uint32_t id = 0;
  std::uint16_t sidW = 0;
  if (Read(spawn, IdOffset, sidW) && sidW) { id = sidW;
    RemoveHudSpawn(id,spawn);
    AcquireSRWLockExclusive(&lock);
    tags.Clear(id);
    ReleaseSRWLockExclusive(&lock);
  }
  return originalRemoveSpawn ? originalRemoveSpawn(self, spawn) : nullptr;
}
void __fastcall GameStateHook(void *self, void *, int state) {
  AcquireSRWLockExclusive(&gateLock);
  gatePending.clear();
  gateLastSent.clear();
  gateLastBook = {}; gateBook = {};
  gateAwaitingAck = false; gateReplayPending = false;
  gateWorkPending.store(false, std::memory_order_release);
  ReleaseSRWLockExclusive(&gateLock);
  ResetHudState();
  // Drop identities before any zone or character transition can recycle spawn
  // IDs.
  AcquireSRWLockExclusive(&lock);
  tags.Clear();
  ReleaseSRWLockExclusive(&lock);
  if (originalGameState)
    originalGameState(self, state);
}

// The getter at graphics + 0x54560 returns actor + 0x114. Unlike the
// gameplay Y/X fields, these are the coordinates consumed by the renderer.
bool ActorPosition(void *actor, float (&position)[3]) {
  // Quarm: ActorInfo->DagHeadPoint (+0x288) -> GAMEDAGINFO.Position (+0x7C),
  // raw Vec3 order (the same source hud_overlay projects heads from).
  void *dag = nullptr;
  if (!actor || !Read(actor, 0x288, dag) || !dag || !Read(dag, 0x7c, position))
    return false;
  return std::all_of(std::begin(position), std::end(position),
                     [](float f) { return std::isfinite(f); });
}

void DrawTagModels(DWORD outerSaved = 0) {
  if (!showModels || !InGame())
    return;
  const auto entries = Entries();
  if (entries.empty()) {
    renderStage = "no tags";
    return;
  }
  IDirect3DDevice8 *device = g_dxDevice;
  D3DMATRIX viewProjection{};
  if (!device) {
    RenderFailure("device unavailable", E_POINTER);
    return;
  }
  { // Quarm: live VIEW/PROJECTION transforms (no stored VP matrix like RoF2)
    D3DMATRIX view{}, projection{};
    if (FAILED(device->GetTransform(D3DTS_VIEW, &view)) ||
        FAILED(device->GetTransform(D3DTS_PROJECTION, &projection))) {
      RenderFailure("camera transform unavailable", E_FAIL);
      return;
    }
    for (int i = 0; i < 4; ++i)
      for (int j = 0; j < 4; ++j) {
        float sum = 0;
        for (int k = 0; k < 4; ++k) sum += view.m[i][k] * projection.m[k][j];
        viewProjection.m[i][j] = sum;
      }
  }
  HRESULT result = device->TestCooperativeLevel();
  if (FAILED(result)) {
    RenderFailure("device lost", result);
    return;
  }
  for (const auto &row : viewProjection.m)
    for (float value : row)
      if (!std::isfinite(value)) {
        RenderFailure("invalid camera", E_INVALIDARG);
        return;
      }
  DWORD saved = outerSaved;
  bool ownSaved = false;
  if (!saved) {
    saved = CaptureDeviceStateBlock(device);
    if (!saved) {
      RenderFailure("create state", E_FAIL);
      return;
    }
    ownSaved = true;
  }
  D3DMATRIX world{}, view{}, projection{};
  // Pure devices can reject GetTransform. D3DSBT_ALL still restores the
  // transforms we change; use explicit restoration when reads are supported.
  const bool haveTransforms =
      SUCCEEDED(device->GetTransform(D3DTS_WORLD, &world)) &&
      SUCCEEDED(device->GetTransform(D3DTS_VIEW, &view)) &&
      SUCCEEDED(device->GetTransform(D3DTS_PROJECTION, &projection));
  D3DMATRIX identity{};
  for (int i = 0; i < 4; ++i)
    identity.m[i][i] = 1;
  result = device->SetVertexShader(D3DFVF_XYZ | D3DFVF_DIFFUSE);
  device->SetPixelShader(0);
  if (FAILED(result)) {
    RenderFailure("vertex format", result);
    if (ownSaved) device->ApplyStateBlock(saved);
    return;
  }
  // User-memory draws cannot inherit the engine's instancing stream flags.
  device->SetTexture(0, nullptr);
  device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
  device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
  device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
  device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
  device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
  device->SetRenderState(D3DRS_LIGHTING, FALSE);
  device->SetRenderState(D3DRS_FOGENABLE, FALSE);
  device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
  device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
  device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
  device->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
  device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
  device->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
  device->SetRenderState(D3DRS_STENCILENABLE, FALSE);
  device->SetRenderState(D3DRS_COLORWRITEENABLE, 15);
  device->SetRenderState(D3DRS_VERTEXBLEND, D3DVBF_DISABLE);
  device->SetRenderState(D3DRS_INDEXEDVERTEXBLENDENABLE, FALSE);
  device->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
  device->SetRenderState(D3DRS_ZBIAS, 0);
  result = device->SetTransform(D3DTS_VIEW, &identity);
  if (SUCCEEDED(result))
    result = device->SetTransform(D3DTS_PROJECTION, &viewProjection);
  if (FAILED(result)) {
    RenderFailure("camera transform", result);
    if (ownSaved) device->ApplyStateBlock(saved);
    return;
  }
  renderStage = "no drawable tags";
  renderResult = S_OK;
  static const TagModels models;
  Spawn player;
  const auto *state = GetClientState();
  const bool havePlayer = state && Snapshot(state->GetLocalPlayer(), player);
  for (const auto &[id, entry] : entries) {
    if (entry.color == TagOff)
      continue;
    Spawn spawn;
    if (!Lookup(id, spawn) || entry.name != NormalizeTagName(spawn.name))
      continue;
    auto shape = entry.color == TagPaw    ? TagModels::Shape::Paw
                 : entry.color == TagStop ? TagModels::Shape::Octagon
                                          : TagModels::Shape::Arrow;
    auto mesh = models.Get(shape, entry.color == TagNameplate
                                      ? GetNameplateTagColor(spawn.object)
                                      : entry.color);
    float position[3]{}, playerPosition[3]{};
    if (!ActorPosition(spawn.actor, position)) {
      RenderFailure("actor graphics position unavailable", E_POINTER);
      continue;
    }
    auto transform = identity;
    if (shape != TagModels::Shape::Arrow && havePlayer &&
        ActorPosition(player.actor, playerPosition)) {
      const float angle = std::atan2(position[0] - playerPosition[0],
                                     position[1] - playerPosition[1]); // Zeal get_bearing
      transform.m[0][0] = std::cos(angle);
      transform.m[0][1] = -std::sin(angle);
      transform.m[1][0] = std::sin(angle);
      transform.m[1][1] = std::cos(angle);
    }
    transform.m[3][0] = position[0];
    transform.m[3][1] = position[1];
    transform.m[3][2] = position[2] + kTagIconBaseOffset; // DagHeadPoint is head-top already
    float clip[4]{};
    for (int c = 0; c < 4; ++c)
      clip[c] = transform.m[3][0] * viewProjection.m[0][c] +
                transform.m[3][1] * viewProjection.m[1][c] +
                (transform.m[3][2] + 2.f) * viewProjection.m[2][c] +
                viewProjection.m[3][c];
    lastClipW = clip[3];
    if (std::isfinite(clip[3]) && std::fabs(clip[3]) > 0.0001f) {
      lastClipX = clip[0] / clip[3];
      lastClipY = clip[1] / clip[3];
      lastClipZ = clip[2] / clip[3];
    }
    result = device->SetTransform(D3DTS_WORLD, &transform);
    if (SUCCEEDED(result))
      result = device->DrawIndexedPrimitiveUP(
          D3DPT_TRIANGLESTRIP, 0, mesh.vertices.size(), mesh.indices.size() - 2,
          mesh.indices.data(), D3DFMT_INDEX16, mesh.vertices.data(),
          sizeof(TagMesh::Vertex));
    renderResult = result;
    if (SUCCEEDED(result)) {
      ++renderDraws;
      renderStage = "drawing";
    } else
      renderStage = "draw failed";
  }
  if (ownSaved) device->ApplyStateBlock(saved);
  if (haveTransforms) {
    device->SetTransform(D3DTS_WORLD, &world);
    device->SetTransform(D3DTS_VIEW, &view);
    device->SetTransform(D3DTS_PROJECTION, &projection);
  }
}
} // namespace

bool InstallInstanceGateHooks(HMODULE clientModule, const ValidatedClient &clientValidation) {
  if (!clientValidation.IsValidFor(clientModule)) return false;
  if (originalChat) return module == clientModule;
  module = clientModule;
  validation = clientValidation;
  // Quarm dsp_chat 0x537F99: mov eax, imm32 (5-byte prologue from the TAKP exe).
  constexpr BYTE bytes[] = {0xb8, 0xdc, 0xb1, 0x5d, 0x00};
  const bool installed = InstallDetour(module, validation, 0x537f99, bytes, sizeof(bytes),
      reinterpret_cast<void *>(&ChatHook), reinterpret_cast<void **>(&originalChat));
  // No UseSwitch/instance-gate hook on Quarm (stage 4 scope: chat display).
  return installed;
}

void TickInstanceGate() {
  // Fast path for the hundreds of calls/sec from sprite/frame hooks: no
  // lock or memory read unless gate work is queued, and the in-game test
  // is the 16ms-cached InGame() rather than a fresh read.
  if (!originalChat || !gateWorkPending.load(std::memory_order_acquire) || !InGame()) return;
  std::string command;
  GateBook retry;
  AcquireSRWLockExclusive(&gateLock);
  if (gateReplayPending) { retry = gateBook; gateReplayPending = false; gateBook = {}; }
  command.swap(gatePending);
  if (!command.empty()) gateAwaitingAck = true;
  if (command.empty() && !gateReplayPending)
    gateWorkPending.store(false, std::memory_order_release);
  ReleaseSRWLockExclusive(&gateLock);
  if (retry.object && originalUseSwitch && GetTickCount64() - retry.clicked <= 15000) {
    void *vtable = nullptr; BYTE id = 0; unsigned localId = 0; std::uint16_t sidW = 0;
    if (Read(retry.object, 0, vtable) && vtable == retry.vtable &&
        Read(retry.object, 5, id) && id == retry.id &&
        Read(Global(addresses::LocalPlayer), IdOffset, sidW) && (localId = sidW) == retry.user) {
      originalUseSwitch(retry.object, retry.user, retry.key, retry.skill, retry.hasHit ? retry.hit : nullptr);
    }
  }
  if (command.empty()) return;
  // Drain before sending, so a nested game callback cannot submit twice.
  if (SendGateReply(command)) {
    AcquireSRWLockExclusive(&gateLock);
    gateLastSent = command;
    ReleaseSRWLockExclusive(&gateLock);
  } else {
    AcquireSRWLockExclusive(&gateLock);
    if (gatePending.empty()) gatePending = std::move(command);
    ReleaseSRWLockExclusive(&gateLock);
  }
}

void TickTags() {
  // EQ calls SetNameSpriteState (and therefore this) hundreds of times a
  // second, even with tagging off and alone in a zone. The bootstrap
  // below -- instance-gate drain, camera/render hook attach checks --
  // only needs periodic revalidation once attached, and the instance
  // gate also runs per frame from DrawHudOverlay/RenderTags. Throttle
  // the full body to 4Hz unless tag options changed; the pipe tick
  // (internally throttled to 16ms) still runs on every call.
  static ULONGLONG lastFullTick = 0;
  const auto tickNow = GetTickCount64();
  if (!optionsDirty.load() && !clearRequested.load() && lastFullTick &&
      tickNow - lastFullTick < 250) {
    TickPipes();
    return;
  }
  lastFullTick = tickNow;
  TickInstanceGate();
  // Bootstrap only after the initialization worker has finished installing
  // game hooks; two patching threads must never suspend one another.
  if (!InGame() || GetInitializationStatus() != InitializationStatus::Ready)
    return;
  if (optionsDirty.exchange(false) || clearRequested.load()) {
    std::vector<std::pair<std::uint32_t, TagEntry>> old;
    AcquireSRWLockExclusive(&lock);
    for (const auto& pair : tags.Entries()) old.push_back(pair);
    if (clearRequested.exchange(false)) tags.Clear();
    ReleaseSRWLockExclusive(&lock);
    Refresh(old);
  }
  TickHudHooks();
}
const std::unordered_map<void *, std::string> &TagTextsByActor() {
  // Built once per 16ms window: GetActorTagText runs per nameplate
  // sprite set, and Lookup per entry per call was the expensive part.
  static std::unordered_map<void *, std::string> cached;
  static ULONGLONG cachedAt = 0;
  const auto now = GetTickCount64();
  if (now - cachedAt < 16)
    return cached;
  cached.clear();
  if (showText && ready.load()) {
    for (const auto &[id, entry] : Entries()) {
      if (entry.text.empty())
        continue;
      Spawn spawn;
      if (Lookup(id, spawn) && spawn.actor && spawn.type == 1 &&
          entry.name == NormalizeTagName(spawn.name))
        cached.emplace(spawn.actor, entry.text);
    }
  }
  cachedAt = now;
  return cached;
}
std::string GetActorTagText(void *actor) {
  if (!showText || !actor || !ready.load())
    return {};
  const auto &texts = TagTextsByActor();
  const auto it = texts.find(actor);
  return it == texts.end() ? std::string{} : it->second;
}
float SpawnTagIconHeight(void *actor) {
  // Callers (overhead bars) already only run in game; checking the atomic
  // avoids a resolved-pointer read per bar candidate per frame.
  if (!showModels || !actor || !ready.load())
    return 0;
  for (const auto &[id, entry] : Entries()) {
    if (entry.color == TagOff)
      continue;
    Spawn spawn;
    if (Lookup(id, spawn) && spawn.actor == actor &&
        entry.name == NormalizeTagName(spawn.name)) {
      // Heights mirror the meshes in tag_models.cpp (local Z extent).
      return entry.color == TagPaw    ? 2.3f
             : entry.color == TagStop ? 2.5f
                                      : 4.f;
    }
  }
  return 0;
}

std::unordered_map<void *, std::string> GetSpawnTagTexts() {
  return TagTextsByActor();
}
std::unordered_map<void *, float> GetSpawnTagIconHeights() {
  std::unordered_map<void *, float> result;
  if (!showModels || !ready.load())
    return result;
  for (const auto &[id, entry] : Entries()) {
    if (entry.color == TagOff)
      continue;
    Spawn spawn;
    if (Lookup(id, spawn) && spawn.actor &&
        entry.name == NormalizeTagName(spawn.name))
      result.emplace(spawn.actor, entry.color == TagPaw    ? 2.3f
                                              : entry.color == TagStop ? 2.5f
                                                                       : 4.f);
  }
  return result;
}
std::unordered_map<void *, std::uint32_t> GetSpawnTagColors() {
  std::unordered_map<void *, std::uint32_t> result;
  if (!ready.load())
    return result;
  for (const auto &[id, entry] : Entries()) {
    if (entry.color == TagOff)
      continue;
    Spawn spawn;
    if (Lookup(id, spawn) && spawn.actor &&
        entry.name == NormalizeTagName(spawn.name))
      result.emplace(spawn.actor, entry.color);
  }
  return result;
}
TagDisplayOptions GetTagDisplayOptions() {
  AcquireSRWLockShared(&lock);
  TagDisplayOptions o{tags.enabled, showModels.load(), showText.load(),
    tags.defaultArrow, filter.load(), suppress.load(), prettyprint.load()};
  ReleaseSRWLockShared(&lock);
  return o;
}

void SetTagDisplayOptions(const TagDisplayOptions& o) {
  AcquireSRWLockExclusive(&lock);
  tags.enabled=o.enabled; tags.defaultArrow=o.defaultArrow;
  showModels=o.models; showText=o.text;
  filter=o.filter; suppress=o.suppress; prettyprint=o.prettyprint;
  ReleaseSRWLockExclusive(&lock);
  optionsDirty=true;
}
void RequestClearTags() { clearRequested=true; }

bool HandleTagCommand(std::string_view command, void *context,
                      TagSendCommand send, std::string &reply) {
  if (!ready) {
    reply = "Tagging hooks unavailable for this client.";
    return true;
  }
  TickTags();
  while (!command.empty() &&
         (command.front() == ' ' || command.front() == '\t'))
    command.remove_prefix(1);
  auto space = command.find_first_of(" \t");
  auto verb = command.substr(0, space);
  auto text =
      space == command.npos ? std::string_view{} : command.substr(space + 1);
  while (!text.empty() && (text.front() == ' ' || text.front() == '\t'))
    text.remove_prefix(1);
  if (verb == "status") {
    AcquireSRWLockShared(&lock);
    reply = std::string("Tags: ") + (tags.enabled ? "on" : "off") +
            "; tracked: " + std::to_string(tags.Entries().size()) +
            "; models: " + (hookedRender ? "attached" : "waiting/unavailable");
    ReleaseSRWLockShared(&lock);
    char details[256]{};
    std::snprintf(details, sizeof(details),
                  "; frames: %lu; draws: %lu; stage: %s; hr: %08lX",
                  renderFrames.load(), renderDraws.load(), renderStage.load(),
                  static_cast<unsigned long>(renderResult.load()));
    reply += details;
    std::snprintf(
        details, sizeof(details), "; late: %lu; clip: %.2f/%.2f/%.2f; w: %.2f",
        latePasses.load(), double(lastClipX.load()), double(lastClipY.load()),
        double(lastClipZ.load()), double(lastClipW.load()));
    reply += details;
    const auto selected = ChannelName();
    const int number = ChannelNumber();
    reply +=
        "; channel: " + (selected.empty() ? std::string("none") : selected) +
        (number ? " (/" + std::to_string(number) + ")" : " (not joined)") +
        "; current/service channels: " +
        std::to_string(JoinedChannels(0x0c).size()) + "/" +
        std::to_string(JoinedChannels(0x2a4).size());
    return true;
  }
  if (verb == "on" || verb == "off") {
    auto old = Entries();
    AcquireSRWLockExclusive(&lock);
    tags.enabled = verb == "on";
    if (!tags.enabled)
      tags.Clear();
    ReleaseSRWLockExclusive(&lock);
    Refresh(old);
    reply =
        verb == "on" ? "Nameplate tags enabled." : "Nameplate tags disabled.";
    return true;
  }
  if (verb == "filter" || verb == "suppress" || verb == "prettyprint" ||
      verb == "defaultarrow") {
    if (text != "on" && text != "off") {
      reply = "Usage: /tag <filter|suppress|prettyprint|defaultarrow> <on|off>";
      return true;
    }
    if (verb == "filter")
      filter = text == "on";
    if (verb == "suppress")
      suppress = text == "on";
    if (verb == "prettyprint")
      prettyprint = text == "on";
    if (verb == "defaultarrow") {
      AcquireSRWLockExclusive(&lock);
      tags.defaultArrow = text == "on";
      ReleaseSRWLockExclusive(&lock);
    }
    reply = std::string(verb) + " " + std::string(text);
    return true;
  }
  if (!InGame()) {
    reply = "Enter the world before tagging.";
    return true;
  }
  const auto *state = GetClientState();
  if (verb == "clear") {
    Spawn target;
    if (state && Snapshot(state->GetTarget(), target)) {
      AcquireSRWLockExclusive(&lock);
      tags.Clear(target.id);
      ReleaseSRWLockExclusive(&lock);
      refreshName(target.object, true);
    } else
      ResetTags();
    reply = "Nameplate tags cleared.";
    return true;
  }
  if (verb == "target" && !text.empty()) {
    Spawn player, best;
    float bestDistance = std::numeric_limits<float>::max();
    if (state && Snapshot(state->GetLocalPlayer(), player))
      for (const auto &[id, entry] : Entries()) {
        Spawn spawn;
        if (!Lookup(id, spawn) || entry.name != NormalizeTagName(spawn.name))
          continue;
        bool match = false;
        std::size_t pos = 0;
        do {
          auto end = entry.text.find(" | ", pos);
          if (std::string_view(entry.text)
                  .substr(pos, end == entry.text.npos ? end : end - pos) ==
              text)
            match = true;
          if (end == entry.text.npos)
            break;
          pos = end + 3;
        } while (pos < entry.text.size());
        const float distance = (spawn.x - player.x) * (spawn.x - player.x) +
                               (spawn.y - player.y) * (spawn.y - player.y);
        if (match && distance < bestDistance) {
          best = spawn;
          bestDistance = distance;
        }
      }
    auto targetSlot = ResolvePreferredVA(module, addresses::Target.preferredVA,
                                         sizeof(void *));
    if (targetSlot)
      InterlockedExchangePointer(reinterpret_cast<PVOID volatile *>(targetSlot),
                                 best.object);
    if (!best.object)
      reply = "No matching tag target found.";
    return true;
  }
  if (verb == "join" || verb == "channel") {
    const std::string name = text.empty() ? ChannelName() : std::string(text);
    if (!IsTagChannelName(name)) {
      reply = "Usage: /tag join Gt<name>";
      return true;
    }
    if (verb == "channel" && !InRaid() && !InGroup()) {
      reply = "Join a group or raid before broadcasting a tag channel.";
      return true;
    }
    SetChannelName(name);
    if (send && !ChannelNumber())
      send(context, ("/join " + name).c_str());
    if (send && verb == "channel") {
      const auto message = EncodeTagMessage(
          {std::string(TagChannelAnnouncement) + name, "0", 0});
      if (message)
        send(context, ((InRaid() ? "/rsay " : "/gsay ") + *message).c_str());
    }
    const int number = ChannelNumber();
    reply = number ? "Tag channel: " + name + " (joined as /" +
                         std::to_string(number) + ")"
                   : "Join requested for tag channel " + name +
                         ". Wait for EverQuest's join confirmation; /list "
                         "shows joined channels.";
    return true;
  }
  if (verb == "local" || verb == "gsay" || verb == "rsay" || verb == "rsgs" ||
      verb == "chat") {
    if (text.empty()) {
      reply = "Supply tag text, a shape prefix, or clear.";
      return true;
    }
    std::string route(verb);
    if (route == "rsgs")
      route = InRaid() ? "rsay" : InGroup() ? "gsay" : "local";
    if ((route == "rsay" && !InRaid()) || (route == "gsay" && !InGroup())) {
      reply = "Join a group or raid before broadcasting tags.";
      return true;
    }
    int channel = route == "chat" ? ChannelNumber() : 0;
    if (route == "chat" && !channel) {
      const auto selected = ChannelName();
      reply =
          selected.empty()
              ? "Select a tag channel with /tag join Gt<name> first."
              : "Tag channel " + selected +
                    " is not confirmed in the joined-channel list. Run /join " +
                    selected + ", then /list to check the server's response.";
      return true;
    }
    Spawn target;
    const bool clear = text == "clear";
    if (!clear && (!state || !Snapshot(state->GetTarget(), target))) {
      reply = "Select a living player or NPC with an actor to tag.";
      return true;
    }
    std::string payload(text.substr(0, 32));
    for (char &c : payload)
      if (static_cast<unsigned char>(c) < 32 ||
          static_cast<unsigned char>(c) > 126)
        c = '?';
    const std::string name = clear ? "0" : NormalizeTagName(target.name);
    const auto message =
        EncodeTagMessage({payload, name, clear ? 0 : target.id});
    const auto parsed = message ? ParseTagMessage(*message) : std::nullopt;
    if (!parsed) {
      reply =
          "Invalid tag formatting (32 characters maximum; no ' | ' in text).";
      return true;
    }
    AcquireSRWLockExclusive(&lock);
    tags.enabled = true;
    ReleaseSRWLockExclusive(&lock);
    // Applying locally gives immediate feedback; field updates are idempotent
    // on the chat echo.
    if (!Apply(*parsed)) {
      reply = "Tagging failed: target changed or is unavailable.";
      return true;
    }
    if (send && route != "local")
      send(context, ("/" + (route == "chat" ? std::to_string(channel) : route) +
                     " " + *message)
                        .c_str());
    return true;
  }
  reply = "Usage: /tag <on|off|clear>; /tag <local|gsay|rsay|rsgs|chat> "
          "<text|clear>; /tag target <text>; /tag join Gt<name>. Shapes: ^R^ "
          "^O^ ^Y^ ^G^ ^B^ ^W^ ^S^ ^P^; ^-^ hides arrow.";
  return true;
}

bool InjectLocalChatLine(const char* text, int color) {
  if (!originalChat || !g_chatContext || !text) return false;
  originalChat(g_chatContext, HudTimestampedText(text).c_str(), color, false);
  return true;
}
// Quarm render hooks (stage 3): no detours on eqgame code. A detached
// poll thread waits for eqgfx_dx8.dll and the game device pointer
// (eqgfx+0xA4F92C, Zeal directx.cpp), then patches the device vtable
// EndScene[35]/Reset[14] slots once. EndScene calls the original first,
// then DrawHudQuarmFrame (its own BeginScene/EndScene). The patches stay
// across device recreation (same vtable); the handler adopts whichever
// device calls it.
extern IDirect3DDevice8* g_dxDevice; // defined in hook_utils.cpp
using QuarmEndSceneFn = HRESULT(__stdcall*)(IDirect3DDevice8*);
QuarmEndSceneFn g_origEndScene = nullptr; // retained for the pre-Reset scene close (unused while BeginScene-hooked)
bool g_quarmRenderHooked = false;

using QuarmBeginSceneFn = HRESULT(__stdcall*)(IDirect3DDevice8*);
QuarmBeginSceneFn g_origBeginScene = nullptr;
HRESULT __stdcall QuarmBeginScene(IDirect3DDevice8* device) {
  // Draw inside the game's scene (after its BeginScene): no extra
  // Begin/End bracketing of our own, which this wrapper mishandles
  // around Reset/mode changes.
  HRESULT hr = g_origBeginScene ? g_origBeginScene(device) : D3D_OK;
  if (SUCCEEDED(hr) && device) {
    g_dxDevice = device;
    DrawHudQuarmWorldPass(device);
  }
  return hr;
}
HRESULT __stdcall QuarmEndScene(IDirect3DDevice8* device) {
  // Overlay pass after the game's EndScene, in our own Begin/EndScene.
  // The closing EndScene re-enters here: pass straight through then.
  static thread_local bool inOverlay = false;
  if (inOverlay)
    return g_origEndScene ? g_origEndScene(device) : D3D_OK;
  HRESULT hr = g_origEndScene ? g_origEndScene(device) : D3D_OK;
  if (device) {
    g_dxDevice = device;
    inOverlay = true;
    DrawHudQuarmOverlayPass(device);
    inOverlay = false;
  }
  return hr;
}
bool PatchVtableSlot(void** slot, void* fn, void** orig) {
  DWORD oldProtect = 0;
  if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &oldProtect)) return false;
  *orig = *slot;
  *slot = fn;
  DWORD tmp = 0;
  VirtualProtect(slot, sizeof(void*), oldProtect, &tmp);
  return true;
}
void QuarmRenderPoll() {
  for (int i = 0; i < 720 && !g_quarmRenderHooked; ++i) { // ~6 minutes max
    HMODULE gfx = GetModuleHandleA("eqgfx_dx8.dll");
    IDirect3DDevice8* dev = nullptr;
    if (gfx && Read(reinterpret_cast<void*>(reinterpret_cast<std::uintptr_t>(gfx) + 0xa4f92c), 0, dev) && dev) {
      void** vtable = *reinterpret_cast<void***>(dev);
      if (vtable) {
        void* origEnd = nullptr;
                // NOTE: no Reset vtable hook (slot 14 intentionally unpatched):
        // forwarding Reset through our handler returns DEVICELOST on this
        // wrapper (its Reset is thiscall on a different object than the
        // stack-arg device). Pre-reset releases happen in HudWndProc on
        // WM_WINDOWPOSCHANGING/Alt+Enter, before the game's own Reset.
        void* origBegin = nullptr;
        if (PatchVtableSlot(&vtable[34], reinterpret_cast<void*>(&QuarmBeginScene), &origBegin) &&
            PatchVtableSlot(&vtable[35], reinterpret_cast<void*>(&QuarmEndScene), &origEnd)) {
          g_origBeginScene = reinterpret_cast<QuarmBeginSceneFn>(origBegin);
          g_origEndScene = reinterpret_cast<QuarmEndSceneFn>(origEnd);
          g_dxDevice = dev;
          g_quarmRenderHooked = true;
          renderStage = "quarm render hooked";
          return;
        }
      }
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
  }
  renderStage = "quarm render hook timeout";
}

// While the Gusto chat input is focused, swallow game keybind commands
// (ExecuteCmd 0x54050C, Zeal's executecmd_hk point) so typing in the adv
// box doesn't drive the character. The native-focus route alone doesn't
// suppress on this client (keys leaked in testing).
using QuarmExecuteCmdFn = void(__cdecl*)(unsigned int, int, int);
QuarmExecuteCmdFn g_origExecuteCmd = nullptr;
void __cdecl QuarmExecuteCmd(unsigned int cmd, int isdown, int unk2) {
  if (g_advChatSuppressKeys) return;
  // Zeal CameraMods bind replacements (camera_mods.cpp): center-view key
  // state is not cleared by the client on release; toggle-cam parks the
  // view so the native increment lands on the next enabled slot.
  if (cmd == 17 && !isdown) { // CMD_CENTER_VIEW keyup: clear stuck state
    if (const auto addr = ResolvePreferredVA(module, 0x7ce04c + 17 * 4, 4)) {
      const int zero = 0; SIZE_T written = 0;
      WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(addr), &zero, 4, &written);
    }
  } else if (cmd == 20 && isdown) { // CMD_TOGGLE_CAM keydown
    HudToggleCam();
  }
  else if (cmd == 28 && isdown) { // Zeal nearest-PC replace (consumed)
    HudCycleNearest(0);
    return;
  } else if (cmd == 29 && isdown) { // Zeal nearest-NPC replace (consumed)
    HudCycleNearest(1);
    return;
  } else if (cmd == 30 && isdown) { // Zeal netstat toggle bind (falls through to original)
    HudToggleNetstat();
  }
  else if (cmd == 215) { // Zeal "Toggle all containers" bind (OpenCloseContainers)
    HudToggleContainersBind(isdown);
    return;
  } else if (cmd == 223 || cmd == 224) { // Zeal SlowMoveRight/Left binds: convert to turn cmds 5/6
    if (HudSlowTurnBind(cmd, isdown)) return;
    cmd = (cmd == 223 ? 5 : 6);
  }
  if (HudZealBind(cmd, isdown)) return; // Zeal binds expansion (pet/map/nameplate/tell/loot)
  if (HudTellBind(cmd, isdown)) return; // Zeal tell-window reply/chat binds
  if (HudMovementBind(cmd, isdown)) return; // Zeal movement/spellcast binds (cmd 1 may consume)
  if (g_origExecuteCmd) g_origExecuteCmd(cmd, isdown, unk2);
}
void InstallQuarmExecuteCmdHook() {
  // Runtime-read the first 5 bytes at the entry (the eqw wrapper may
  // already detour it with an E9; CopyEntryInstructions relocates it).
  BYTE actual[5]{};
  const auto addr = ResolvePreferredVA(module, 0x54050c, sizeof(actual));
  bool ok = false;
  if (addr && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(addr), actual, sizeof(actual), nullptr))
    ok = InstallDetour(module, validation, 0x54050c, actual, sizeof(actual),
                       reinterpret_cast<void*>(&QuarmExecuteCmd),
                       reinterpret_cast<void**>(&g_origExecuteCmd));
  (void)ok;
}

bool InstallTagHooks(HMODULE clientModule,
                     const ValidatedClient &clientValidation) {
  if (ready)
    return true;
  if (!clientValidation.IsValidFor(clientModule))
    return false;
  module = clientModule;
  validation = clientValidation;
  ready = true;
  // Stage 3/4b: render hooks + ExecuteCmd suppression. The RoF2
  // chat/nameplate/instance-gate detours in this file stay dormant until
  // their Quarm stages (see docs/quarm-port.md).
  std::thread(QuarmRenderPoll).detach();
  InstallQuarmExecuteCmdHook();
  return true;
}
} // namespace gusto::client::rof2
