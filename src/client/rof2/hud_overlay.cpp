#include "gusto/client/rof2/bank.hpp"
// Zeal-inspired map/combat/camera features with Hailstone's modern minimap
// layout and Midnight palette. MIT reference attributions in
// THIRD_PARTY_NOTICES.md.
#include "gusto/client/rof2/hud_overlay.hpp"
#include "gusto/client/rof2/spell_categories.h"
#include "gusto/client/rof2/charselect_zones.hpp"
#include "gusto/version.hpp"
#include "gusto/client/rof2/chat_input.hpp"
#include "gusto/client/rof2/crosstalk.hpp"
#include "gusto/client/rof2/interpret_cmd_hook.hpp"
#include "gusto/client/rof2/addresses.hpp"
#include "gusto/client/rof2/globals.hpp"
#include "gusto/client/rof2/hook_utils.hpp"
#include "gusto/client/rof2/hud_model.hpp"
#include "gusto/client/rof2/life_fx.hpp"
#include "gusto/client/rof2/named_pipe.hpp"
#include "gusto/client/rof2/hud_external_map.hpp"
#include "gusto/client/rof2/nameplate_hooks.hpp"
#include "gusto/client/rof2/tag_hooks.hpp"
#include "gusto/client/rof2/tag_state.hpp"
#include "gusto/client/rof2/tag_arrows.hpp"
#include "gusto/client/rof2/initialization.hpp"
#include <algorithm>
#include <array>
#include <random>
#include <deque>
#include <mutex>
#include <thread>
#include <wininet.h>
#include <list>
#include <atomic>
#include <charconv>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdarg>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <set>
#include <regex>
#include <sstream>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <mmsystem.h>
#include <shellapi.h>
#include <windowsx.h>
#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
#include <gdiplus.h>
namespace gusto::client::rof2 {
bool IconLinkClick(float x, float y, UINT message); // ItemDisplay icon -> Gusto chat link
// Zeal melody forward declarations (definitions further below, outer scope).
void MelodyTick();
void MelodyHandleDeactivateUi();
void MelodyOnEnterZone();
using MelodyStopCastFn = void(__fastcall*)(int,int,BYTE,unsigned short);
inline MelodyStopCastFn originalStopCast = nullptr;
void __fastcall MelodyStopCastHook(int,int,BYTE,unsigned short);
void HelmTick();
void HelmOnZone();
void HelmSyncShowHelm(bool);
void HelmRefreshHelm(bool, int);
void HelmToggleShow();
bool HudHelmPacketOut(unsigned opcode, char* buffer, unsigned len);
using HelmSwapHeadFn = int(__fastcall*)(void*, int, void*, int, int, unsigned int, int);
using HelmChangeFormFn = int(__fastcall*)(void*, int, void*);
using HelmWearArmorFn = void(__fastcall*)(void*, int, void*, int, unsigned short, unsigned short, unsigned int, int);
extern HelmSwapHeadFn originalSwapHead;
extern HelmChangeFormFn originalEntityChangeForm;
extern HelmWearArmorFn originalWearChangeArmor;
int __fastcall HelmSwapHeadHook(void*, int, void*, int, int, unsigned int, int);
int __fastcall HelmIllusionHook(void*, int, void*);
void __fastcall HelmWearChangeHook(void*, int, void*, int, unsigned short, unsigned short, unsigned int, int);
struct SsCXPoint { int x; int y; };
using SsInitKbdFn = void(__fastcall*)(void*, int);
using SsFinishFn = void(__fastcall*)(int, int, int, int);
using SsGemRbuttonFn = int(__fastcall*)(void*, int, SsCXPoint, unsigned int);
using SsCastWndFn = int(__fastcall*)(void*, int, void*, unsigned int, void*);
extern SsInitKbdFn originalInitKeyboardAssignments;
extern SsFinishFn originalFinishMemorizing;
extern SsFinishFn originalFinishScribing;
extern SsGemRbuttonFn originalSpellGemRbutton;
extern SsCastWndFn originalCastSpellWndNotification;
void SsTick();
void SsOnZone();
void SsPrint(const std::string& s);
void SsMarkSpellsDirty();
void SsInstallBindsRegistry();
void SsApplyCtxMenuManagerPatch();
bool SsPromptTryConsume(const std::string& text);
void __fastcall SsInitKeyboardAssignmentsHook(void*, int);
void __fastcall SsFinishMemorizingHook(int, int, int, int);
void __fastcall SsFinishScribingHook(int, int, int, int);
int __fastcall SsSpellGemRbuttonHook(void*, int, SsCXPoint, unsigned int);
int __fastcall SsCastSpellWndNotificationHook(void*, int, void*, unsigned int, void*);
using CsStartWorldFn = void(__fastcall*)(DWORD, DWORD, DWORD, DWORD);
using CsSelectCharFn = void(__fastcall*)(void*, int, DWORD, DWORD);
extern CsStartWorldFn originalStartWorldDisplay;
extern CsSelectCharFn originalSelectCharacter;
void __fastcall CsStartWorldDisplayHook(DWORD, DWORD, DWORD, DWORD);
void __fastcall CsSelectCharacterHook(void*, int, DWORD, DWORD);
void CsOverlayCharSelect(IDirect3DDevice8* device);
void CsCycleZone(int dir);
std::string CsMenuZoneLabel();
using IdSetItemFn = void(__fastcall*)(void*, int, void*, bool);
using IdSetSpellFn = void(__fastcall*)(void*, int, int, bool, int);
using IdInspectFn = void(__cdecl*)(void*);
extern IdSetItemFn originalSetItem;
extern IdSetSpellFn originalSetSpell;
extern IdInspectFn originalMsgInspectItem;
extern std::vector<void*> g_idPoolWindows;
extern void* g_idMouseoverWindow;
BYTE IdByteAt(const void* p, std::size_t off); // fwd: defined with item-display block
int IdIntAt(const void* p, std::size_t off);
void IdInstallCrashFilter();
extern ULONGLONG g_moZoneTick; // mouseover section
void CdInitSnapshots(); // stale-trampoline guard for SetItem/SetSpell originals
void MoTick();
void SeEnsureInitialized(); // Zeal spell_effects lazy init (sprite patch + spell DB sync)
bool SeHandleCommand(const std::vector<std::string>& args);
void SeCycleBard(int dir); void SeCycleBuff(int dir); void SeCycleHeal(int dir);
void SeToggleClassic(); void SeToggleDisableSprites();
void MoOnZone();
void MoSetMouseoverEnabled(bool);
void IdInstallVtableHooks();
const char* __fastcall GsGetStringHook(int,int,int,bool*); // Zeal game_str GetString
using GsGetStringFn = const char* (__fastcall*)(int, int, int, bool*);
extern GsGetStringFn originalGetString;
void AfTick(); // Zeal autofire.cpp Main (per-frame)
void AfSetAutoFire(bool enabled, bool doPrint);
bool AfEnabled();
void BdTick(); // Zeal bandolier.cpp tick
void BdCycleBag(int dir);
void __fastcall GvQtyPickupItemHook(void*, int);
int __fastcall GvMoveMoneyHook(void*, int, int, int, int, int, int, char);
void __fastcall GvMoveItemHook(void*, int, int, int, int, int);
extern void(__fastcall* originalQtyPickupItem)(void*, int);
extern int(__fastcall* originalMoveMoney)(void*, int, int, int, int, int, int, char);
extern void(__fastcall* originalInvSlotMoveItem)(void*, int, int, int, int, int);
void GvTick(); // Zeal npc_give.cpp tick
void GvToggleGive(); void GvToggleLogTrade();
void __fastcall EqRButtonUpHook(void*, int, int, int); // Zeal equip_item CInvSlot_HandleRButtonUp
extern void(__fastcall* originalInvSlotRButtonUp)(void*, int, int, int);
void* IdWndManager(); // fwd (defined with item-display block)
void* SsGetChildItem(void* wnd, const std::string& name); // fwd (defined with item-display block)
void __fastcall GrpSetClassColorHook(void*, int, int, DWORD); // Zeal ui_group CRaidWnd_SetClassColor
extern void(__fastcall* originalRaidSetClassColor)(void*, int, int, DWORD);
void GrpTick(); // Zeal ui_group InitUI defaults cache
void GrpHandleColors(bool logError);
void BkTick(); // Zeal ui_bank ChangeButton cache (ui_bank click hook below)
void BkInstallChangeButtonHook(); // Zeal ui_bank ChangeButton LButtonDown vtable patch
void HbTick(); // Zeal ui_hotbutton render tick
void __fastcall HbDoHotButtonHook(void*, int, int, int);
void __fastcall HbSetCheckHook(void*, int, int);
extern void(__fastcall* originalDoHotButton)(void*, int, int, int);
extern void(__fastcall* originalSetCheck)(void*, int, int);
bool HbHandleTimerCommand(const std::vector<std::string>& args);
void HfsTick(); // Zeal ui_hide_fake_slots delayed check + InitUI update
void HfsUpdateVisibility();
void HfsCheckAndUpdate();
void HfsOnSlotClicked(void* wnd); // called from IdInvSlotLButtonUpHook
int __fastcall MusPlayHook(void*, int, int, int);
int __fastcall MusSetHook(void*, int, int, int, int, int, int, int, int, int, int);
extern int(__fastcall* originalMusicPlay)(void*, int, int, int);
extern int(__fastcall* originalMusicSet)(void*, int, int, int, int, int, int, int, int, int, int);
void MusFixupPlayTrampoline();
void RdTick(); // Zeal raid.cpp queued moves tick
void __fastcall RdSetLootTypeHook(void*, int, int);
extern void(__fastcall* originalRaidSetLootType)(void*, int, int);
void __fastcall PcPercentConvertHook(void*, int, char*, int); // Zeal chat DoPercentConvert
extern void(__fastcall* originalPercentConvert)(void*, int, char*, int);
bool AiTryAutoInvite(const char* text, int chatColor, std::string& replaced); // Zeal chat auto-raid-invite
void CcApplyByte(); // Zeal chat set_classes threshold byte
void __cdecl PhysProcessHook(void*, int, int); // Zeal physics ProcessPhysics
int __fastcall PhysMovePlayerHook(void*, int, void*); // Zeal physics MovePlayer
extern void(__cdecl* originalProcessPhysics)(void*, int, int);
extern int(__fastcall* originalMovePlayer)(void*, int, void*);
void PhysInstall(); void PhysTick();
void P10Tick(); // Zeal page10_binds social queue tick
void P10PressHotbutton(int slot); void P10ExecuteSocial(int button);
void OfTick(); // Zeal outputfile popflags capture scheduler
bool OfCapturePopflags(const char* text, int chatColor); // Zeal outputfile popflags capture
void __fastcall OfGameCampHook(void*, int); // Zeal outputfile GameCamp detour
void CfApplyLifetapFilter(); // Zeal chatfilter lifetap level byte
void SnTick(); // Zeal nameplate raid-shownames check
void SnSetRaidShownames(int value);
bool SnHandleShownames(const std::vector<std::string>& args);
void QeTick(); // QuarmChar-Exporter capture/upload poll
void QeCaptureLine(const char* text, int chatColor);
bool QeHandleExport(const std::vector<std::string>& args);
int IdAltDown(); // fwd (defined with item-display block)
void SsWriteVTableSlot(void* vtbl, std::size_t off, void* fn); // fwd
void UiInspectInstallVtablePatch(); // Zeal ui_inspect shared-vtable alt-click hook
extern void(__fastcall* originalGameCamp)(void*, int);
void __fastcall IdSetItemHook(void*, int, void*, bool);
void __fastcall IdSetSpellHook(void*, int, int, bool, int);
void __cdecl IdInspectItemHook(void*);
void AdvCycleSkin(int dir);
SsInitKbdFn originalInitKeyboardAssignments = nullptr;
SsFinishFn originalFinishMemorizing = nullptr;
SsFinishFn originalFinishScribing = nullptr;
SsGemRbuttonFn originalSpellGemRbutton = nullptr;
SsCastWndFn originalCastSpellWndNotification = nullptr;
CsStartWorldFn originalStartWorldDisplay = nullptr;
CsSelectCharFn originalSelectCharacter = nullptr;
IdSetItemFn originalSetItem = nullptr;
IdSetSpellFn originalSetSpell = nullptr;
IdInspectFn originalMsgInspectItem = nullptr;
HelmSwapHeadFn originalSwapHead = nullptr;
HelmChangeFormFn originalEntityChangeForm = nullptr;
HelmWearArmorFn originalWearChangeArmor = nullptr;
bool XtellRecentInvalidCmd(const char* text);
bool CfShouldSuppressText(const char* text, int chatColor); // Zeal chatfilter suppressions
const std::vector<std::string>& AdvSkinFolders();
std::string AdvActiveSkinName();

void EnsureAdvSoundsLoaded(); // defined after AdvEndsWithSoundExt below
void AdvReloadSounds(); void AdvReloadEmotes(); // force rescan of gusto-sounds / gusto-emoticons
void AdvMaybeReloadSounds(); void AdvMaybeReloadEmotes(); // rescan when the folder changed on disk
void EnsureAdvEmoteNames(); // defined after AdvEndsWithSoundExt below
std::string AdvResolveSoundToken(const std::string& body); // chat sound token -> pack filename (or "")
bool AdvEndsWithSoundExt(std::string_view s); // defined below (after DrawChatBubbles)
bool AdvIsSndPrefixToken(const std::string& s, std::string* fileOut); // defined below (default arg there)
bool AdvIsUrlToken(const std::string& s); // defined below
extern bool g_xtWorkerActive; // crosstalk worker state, defined with the crosstalk glue below
extern std::string g_xtWorkerKey;
extern bool mainChatFiltersApplied;
extern IDirect3DDevice8* g_dxDevice; // tag_hooks.cpp: latest device from BeginScene
extern std::string g_mainFilterDiag;
bool ApplyMainChatFilters(); // defined with the crosstalk glue below
bool TellHandleTabKey(int key,bool down,int modifier); // tell windows (below)
extern std::map<int,std::string> advKnownChannels; // chat channel number -> name (parsed in HudChatText)
std::string AdvChanDefaultName(int chanIdx);
namespace {
using hud::Point;
HMODULE game = nullptr;
ValidatedClient token;
// Recursive lock: command submission from inside a Guard (auto-consent
// flush, /consentclerics, /drag) re-enters chat processing on the same
// thread, which takes Guard again. An SRWLock deadlocks there (the
// Amgeon freeze on receiving "Consent me"); a CRITICAL_SECTION is
// recursive per-thread, so re-entry is safe.
struct Guard {
  static CRITICAL_SECTION* Lock() {
    static CRITICAL_SECTION* cs = [] {
      auto* cs = new CRITICAL_SECTION;
      InitializeCriticalSection(cs);
      return cs;
    }();
    return cs;
  }
  CRITICAL_SECTION* cs_;
  Guard() : cs_(Lock()) { EnterCriticalSection(cs_); }
  ~Guard() { LeaveCriticalSection(cs_); }
};
inline constexpr const char* kDefaultCrosstalkRelay = "75.183.12.73:46599"; // home relay (srv01 via router forward)
struct Settings {
  bool minimap = true, rotate = false, autoZ = true, group = true,
       raid = true, labels = true, floating = true;
  bool melee = true, spells = true, self = true, others = false, camera = false;
  bool healing = true, players = true, pets = true, petOwnerNames = true;
  bool hpBars = true, manaBars = true, staminaBars = true;
  bool barPlayers = true, barNpcs = true, barPets = true, barSelf = true;
  bool barsTargetOnly = false;
  // Player bars layer: false = drawn in the world pass (under native UI
  // menus/labels); true = drawn in the overlay pass (over UI, legacy).
  bool playerBarsOverlay = false;
  // Zeal assist bar (target-of-target), raid bars and target ring.
  bool assistBar=false; int assistMode=0; float assistX=-1,assistY=-1;
  int assistWindowMs=10000; bool assistAutoRefresh=false; int assistRefreshMs=10000; float autoAaLow=0,autoAaHigh=0; // Zeal /autoaaswitch thresholds
  bool raidBars=false, raidBarsClickable=false;
  hud::RaidBarOptions raidOptions;
  float raidBarX=5, raidBarY=40; int raidBarRows=18;
  bool targetRing=true;
  int targetRingStyle=0; std::string targetRingTexture;
  float targetRingOuter=10, targetRingInner=.5f, targetRingTransparency=.7f, targetRingFlash=1;
  bool targetRingCone=true, targetRingTargetColor=false, targetRingIndicator=true,
       targetRingDisableSelf=true;
  bool targetRingSpin=false; // false (default): ring turns with the target's heading; true: free slow spin
  int chatTimestamps=0; bool tellSound=false;
  std::string tellSoundName="Ding!", inviteSoundName="Ding!";
  bool inviteSound=false;
  int abbrevChat=0;
  bool classChatColors=false; // class tags in chat (RoF2-native; STML colors are not parsed)
  bool chatBubblesPlayers=false, chatBubblesNpcs=false; // say bubbles, split by speaker type
  float bubbleScale=1; // bubble size multiplier
  float zapScale=1; // zap bubble size multiplier (fixed screen size, independent of bubbleScale/camera)
  bool zapCasts=true, zapEmotes=true, zapDetrimental=true; // per-kind zap toggles
  float emoticonScale=4; // :name: bubble image size relative to the text line (400% max by default)
  float bubbleDistance=200; // chat bubbles appear for speakers within this many units (20-300)
  std::uint32_t bubbleColor=0xffffff, bubbleFontColor=0x141414;
  bool triggers=false; float triggerX=100,triggerY=200;
  bool autoConsent=false; // Zeal: grant /consent on "Consent me" tells from group/raid/guild
  bool autoConsentAll=false; // grant to anyone telling "Consent me" (explicit opt-in)
  bool advChat=true; // advanced chat window (DrawAdvChatWindow), on by default
  std::string advInputChannel="/say"; // default send channel for plain adv-input text
  float advChatX=-1,advChatY=-1,advChatW=560,advChatH=280;
  std::uint32_t advChatFilters=0x7f; // bits: Say Tell Guild GroupRaid Public Emote Other
  std::uint32_t advChannelMask=0x7ff; // per-chat-channel show bits (0=system, 1..10=CHAT_1..10)
  float advChatOpacity=1.f; // adv window background/frame opacity (text stays opaque)
  float advChatEmoticonScale=6.f; // adv-window emoticon size (600% default; chat bubbles use emoticonScale)
  bool advChatCharcoal=false; // dark adv-chat window, UI skin dropped (off by default)
  int advChatSkinMode=0; // 0=active UISkin folder, 1=default skin, 2=no skin (dark flat); advChatCharcoal mirrors mode==2
  bool mainChatFiltersOff=true; // per-tab: lines in enabled Gusto tabs are suppressed from native Main Chat
  std::array<int,57> mainChatOrig{}; bool mainChatOrigValid=false; // saved ChannelMap to restore
  bool crosstalk=false; // cross-server relay chat enabled (off by default)
  std::string crosstalkRelay = kDefaultCrosstalkRelay; // relay host:port (default home relay; autoconnects first run)
  std::string crosstalkServer; // manual server shortname override; empty = auto-detect
  bool expRateShow=false; // exp points/hour under the minimap clock
  int floatSizeIdx=1; // index into hud::FloatTextScales (Zeal /fcd size)
  bool buffTimers=true; // buff panel (own buffs; separated from minimap)
  bool tickBar=true; // approximate server-tick phase bar under the minimap clock
  float buffX=100, buffY=340; // buff panel position (see /gusto buffpos)
  float expBarX=280, expBarY=200; // exp/hour + tick bar (separate from minimap)
  std::string triggerFile;
  bool mapWindowed=false, mapFrame=true;
  bool mapExpanded=false; // expanded map stays open across zoning when selected
  float mapOpacity=1;
  float mapWinX=-1,mapWinY=-1,mapWinW=720,mapWinH=580;
  float barRange = 250, arrowScale = 1,barWidth=48,barHeight=4;
  std::array<float,4> barWidths{48,48,48,48},barHeights{6,4,4,6};bool barRpg=true;
  std::uint32_t hpColor=0xff35d85b,manaColor=0xff468dff,staminaColor=0xffffd45e,npcHpColor=0xff35d85b;
  LifeOptions life;
  int zoom = 2, above = 30, below = 30, bigHit = 100, layers = 15;
  float x = -1, y = 40, scale = 1, smoothing = .12f, fov = 45, maxZoom = 100;
  float sensX=.1f,sensY=.1f,sens3X=.1f,sens3Y=.1f; bool useOldSens=false; // Zeal MouseSensitivity
  bool camLock=true; // Zeal CamLock
  bool selfClickThru=false,playerClickThru=false,leftClickCon=false,dampenLev=false; // Zeal camera_mods
  bool toggleOverheadView=true,toggleZealView=true,toggleFree1View=true,toggleFree2View=true; int panDelay=0; // Zeal toggle-cam slots + pan
  bool recastTimers=false,recastLeftAlign=false,buffClickThru=false; // Zeal ui_buff
  bool zealInput=true; // Zeal UseZealInput (native chat box enhancements)
  bool brownSkeletons=false; // Zeal BrownSkeletons patch
  bool lootHideLooted=false, lootCtrlRightClick=true, lootCompactLinkAll=true, lootAltDelimiter=false; // Zeal looting.cpp
  int lootLastItem=0, protectValue=10;
  bool protectEnabled=false;
  bool tellWindowsEnabled=false, tellWindowsHistory=false; // Zeal tellwindows.cpp
  bool showHelm=true; // Zeal helm_manager ShowHelm toggle
  int lockToggleBagSlot=0; // Zeal utils LockToggleBagSlot
  bool altTransportCats=false; // Zeal spellsets AltTransportCats
  int charSelectZone=-1; // Zeal character_select ZoneIndex (-1=default)
  bool mouseoverTooltips=false, mouseoverSmartScroll=false, enhancedSpellInfo=true, showSpellId=false; // Zeal mouseover/item_display
  int mouseoverMaxWidth=0, mouseoverMaxHeight=0;
  bool spellFxDisableSprites=false, spellFxClassic=false; // Zeal spell_effects.cpp
  int spellFxBardEffects=0, spellFxBuffEffects=-1, spellFxHealingEffects=-1;
  int bandolierBagSlot=0; // Zeal BandolierBagSlot (0=off, 1-8 preferred swap bag)
  bool singleClickGive=false, singleClickLogTrade=false; // Zeal npc_give settings
  bool rightClickEquip=false, clickFromInventory=true, useAltForClicky=true; // Zeal equip_item settings
  bool addGroupColors=false; // Zeal ui_group AddGroupColors
  bool hideFakeSlots=false; // Zeal ui_hide_fake_slots HideFakeSlots
  bool classicMusic=false; // Zeal music ClassicMusic
  bool classicClasses=false; // Zeal chat ClassicClasses (class title level threshold)
  bool exportOnCamp=false, popFlagsHide=false, popFlagsOnCamp=false; int exportFormat=0; // Zeal outputfile settings
  bool suppressMissedNotes=false, suppressOtherFizzles=false, suppressOtherPets=false, suppressLifeTapFeeling=false; // Zeal chatfilter settings
  bool nameplateExtended=true; int raidShownames=0; // Zeal nameplate extended shownames
  bool showCursorUiHidden=true; // Zeal hide_ui_cursor ShowCursorWithUiHidden
  bool castAutoStand=true,spellBookAutoStand=true,enhancedAutoRun=false,autoFollowEnable=false; float autoFollowDistance=15.f; // Zeal player_movement
  bool netstatVisible=true,tooltipAllContainers=false; int tooltipTimeout=500; // Zeal netstat/tooltip
  bool buffPanel=false; // Gusto custom buff panel (opt-in; native timers default)
} cfg;
hud::MinimapGesture mapGesture;
bool menu = false, fullMap = false, dragging = false, dragMoved = false,
     ownedLeft = false, ownedRight = false;
ULONGLONG wheelMessageTick = 0, blockLeftUntil = 0, blockRightUntil = 0;
float dragX = 0, dragY = 0;
POINT mouse{};
HWND window = nullptr;
float hudViewW = 0, hudViewH = 0; // last D3D viewport size (button/canvas space); 0 = unknown (no scaling)
void ScalePointToHudSpace(POINT& pt) {
  // In fullscreen the Win32 client rect (e.g. 1920x1080) differs from the
  // D3D viewport Gusto draws/buttons in (e.g. 1280x720 backbuffer scaled up
  // by the wrapper). Map cursor client coords into viewport space so hit
  // tests line up; identity when sizes match (windowed).
  if (!window || hudViewW <= 0 || hudViewH <= 0) return;
  RECT cr{};
  if (!GetClientRect(window, &cr) || cr.right <= 0 || cr.bottom <= 0) return;
  pt.x = LONG(pt.x * hudViewW / float(cr.right));
  pt.y = LONG(pt.y * hudViewH / float(cr.bottom));
}
int hudPollX = 0, hudPollY = 0; // freshest EQ poll accumulators (viewport space)
ULONGLONG hudPollTick = 0;     // tick of last completed poll snapshot; stale while poll suppressed (Gusto owns mouse)
bool PollMousePoint(POINT& out) {
  if (!hudPollTick || GetTickCount64() - hudPollTick >= 100) return false;
  if (hudPollX < -64 || hudPollY < -64 || hudPollX > 32766 || hudPollY > 32766) return false;
  out = {hudPollX, hudPollY};
  // EQ accumulators live in res-global space (0x798564/68), not viewport
  // space. They coincide at fullscreen, but windowed toggles rewrite the
  // res globals, after which raw poll coords overshoot the backbuffer
  // viewport and hover/click tracking breaks. Map res->viewport when
  // they diverge; fall back to the Win32 cursor if still out of bounds.
  if (hudViewW > 0 && hudViewH > 0) {
    int resX = 0, resY = 0;
    SIZE_T gotR = 0;
    ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(0x798564), &resX, sizeof(resX), &gotR);
    if (gotR != sizeof(resX)) resX = 0;
    gotR = 0;
    ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(0x798568), &resY, sizeof(resY), &gotR);
    if (gotR != sizeof(resY)) resY = 0;
    if (resX > 0 && resY > 0) {
      out.x = LONG(out.x * hudViewW / float(resX));
      out.y = LONG(out.y * hudViewH / float(resY));
    }
    if (out.x < -64 || out.y < -64 || out.x > LONG(hudViewW) + 64 || out.y > LONG(hudViewH) + 64)
      return false;
  }
  return true;
}
void CurrentHudMousePoint(POINT& out) {
  // Primary: EQ's own poll position (already viewport space, any resolution).
  // Fallback: Win32 cursor scaled client->viewport (poll is suppressed while
  // Gusto owns the mouse, so its sample goes stale).
  if (PollMousePoint(out)) return;
  GetCursorPos(&out);
  if (window) { ScreenToClient(window, &out); ScalePointToHudSpace(out); }
}
WNDPROC previousWndProc = nullptr;
std::filesystem::path settingsPath;
std::string zoneName, mapZone, lastError;
hud::Map map;
std::shared_ptr<const hud::Map> externalMapData;
std::vector<hud::FloatEffect> effects;
struct ChatBubble {
  std::uint32_t targetId = 0;
  std::uintptr_t identity = 0;
  std::string speakerKey;
  std::string text;
  std::vector<hud::ChatBubbleSegment> segs;
  float ageMs = 0;
  int scroll = 0;
  bool cloud = false;
  int zapKind = 0; // cloud only: 1 blue beneficial effect landing, 2 green /em emote, 3 red detrimental spell hit/effect on the victim
};
std::vector<ChatBubble> chatBubbles;
struct HudSpawn {
  void *object = nullptr;
  void *actor = nullptr;
  std::uint32_t id = 0, owner = 0;
  BYTE type = 0;
  Point position{};
  float heading = 0, height = 0;
  int race = 0;
  char name[64]{};
  int cls = 0, level = 0;
  int guild = 0;
  // Previous snapshot's motion, for minimap arrow smoothing between
  // refreshes (see hud::SmoothSpawnMotion).
  Point prevPosition{};
  float prevHeading = 0;
  ULONGLONG sampledAt = 0, prevSampledAt = 0;
  bool hasPrev = false;
  bool ownerIsPlayer = false;
  bool afk = false;
  int hp = -1, hpMax = 0, mana = -1, manaMax = 0, stamina = -1, staminaMax = 0;
};
std::vector<HudSpawn> hudSpawns;
hud::ExpRateTracker expTracker;
hud::ExpRateTracker aaExpTracker; // Zeal AA exp rate (AA window total points)
hud::TickTracker tickTracker;
struct BuffTimerInfo { int spellId=0, durationTicks=0; };
std::vector<BuffTimerInfo> localBuffs;
bool expResetPending = false;
std::string pendingConsentName;
std::string lastChatDiag="not tried";
int lastSayChatColor = 0;
std::string lastRingDiag="not tried";
// Commands queued from the command hook and flushed at frame time:
// submitting from inside InterpretCmd is dropped by the client
// (reentrancy), which silently broke /drag and /drag off.
std::deque<std::string> pendingHudCommands;
void QueueHudCommand(std::string command){
  if(command.empty()||pendingHudCommands.size()>64)return;
  pendingHudCommands.push_back(std::move(command));
}
std::uint32_t draggingCorpseId=0;
std::string draggingCorpseName;
void *trackedTarget = nullptr, *trackedPrevTarget = nullptr;
std::uint32_t trackedTargetId = 0, trackedPrevTargetId = 0;
struct RaidRosterEntry {
  std::string name;
  int cls = 0, group = -1;
  bool groupLeader = false;
};
const std::vector<RaidRosterEntry>& RaidRoster();
struct HitLink { std::uint32_t other=0; ULONGLONG born=0; };
std::unordered_map<std::uint32_t,HitLink> lastAttackerByVictim,lastVictimByAttacker;
std::unordered_map<std::uint32_t, hud::HealthSample> previousHealth;
ULONGLONG spawnTick = 0;
int menuPage = 0,barEdit=0,colorGroup=0;
constexpr std::uint32_t barColors[]={0xff35d85b,0xff468dff,0xffffd45e,0xffffffff,0xffff8024,0xffff70c9,0xffb68bff,0xffff5555,0xff55ddd0};
const char* barColorNames[]={"Green","Blue","Gold","White","Orange","Pink","Purple","Red","Teal"};
int BarColorIndex(std::uint32_t color){for(int i=0;i<9;++i)if(barColors[i]==color)return i;return -1;}
std::string BarColorName(std::uint32_t color){int index=BarColorIndex(color);return index>=0?barColorNames[index]:"Custom RGB";}

constexpr std::uint32_t ghostPalette[]={0xffffffff,0xffff8024,0xff55bfff,0xff65ed96,0xffff70c9,0xffb68bff,0xffffdf66,0xffff5555};
const char* ghostColorNames[]={"White","Orange","Blue","Green","Pink","Purple","Yellow","Red"};
const std::uint32_t bubbleColorChoices[]={0xffffff,0xfff7ae,0xbfe3ff,0xffc7e0,0xc8f7c8,0x2a2f3a};
const char* bubbleColorNames[]={"White","Cream","Sky","Pink","Mint","Charcoal"};
const std::uint32_t bubbleFontColorChoices[]={0x141414,0x222222,0x1b2a4a,0x3a0d0d,0x0d2b1a,0xffffff};
const char* bubbleFontColorNames[]={"Black","Charcoal","Navy","Maroon","Forest","White"};
int BubbleColorIndex(std::uint32_t c){c&=0xffffffu;for(int i=0;i<6;++i)if(bubbleColorChoices[i]==c)return i;return 0;}
int BubbleFontColorIndex(std::uint32_t c){c&=0xffffffu;for(int i=0;i<6;++i)if(bubbleFontColorChoices[i]==c)return i;return 0;}
int GhostColorIndex(std::uint32_t color){for(int i=0;i<8;++i)if(ghostPalette[i]==color)return i;return 0;}
hud::Point lifeViewer; bool lifeViewerValid=false;
int skeletonLaughId=-1;
int localManaCurrent = -1, localManaMaximum = 0;

std::atomic_bool initialized{false};
std::atomic_ulong hudFrames{0};
using HitFn = bool(__thiscall *)(void *, void *, bool, int);
using MouseFn = void(__thiscall *)(void *, int, int);
using WheelFn = void(__cdecl *)(int);
using CameraFn = void(__thiscall *)(void *);
using ProcessMouseFn = void(__cdecl *)();
ProcessMouseFn originalProcessMouse = nullptr;
using SetCameraLensFn = int(__cdecl *)(int, float, float, float, float);
SetCameraLensFn originalSetCameraLens = nullptr; // eqgfx_dx8 t3dSetCameraLens (Zeal)
MouseFn originalLeftDown = nullptr, originalRightDown = nullptr;
bool flushNativeMouse = false;
std::atomic_bool worldLeftHeld{false}, worldRightHeld{false};
HitFn originalHit = nullptr;
MouseFn originalLeft = nullptr, originalRight = nullptr;
WheelFn originalWheel = nullptr;
CameraFn originalCamera = nullptr;
float originalMaxZoom = 53, lastMaxZoom = 53;
bool zoomOwned = false;
void *lastCamera = nullptr;
float savedFov = 45;
bool ownedFov = false;
Point smoothPos{}, smoothAngles{};
ULONGLONG cameraTick = 0;
void ZealSynchronizeLev();
void ZealSyncAutoFollow(bool firstBoot);
float g_barCamExtra = 0; // camera-distance bar-range extension (status diag)
std::unique_ptr<TagArrows> g_tagArrows; // Zeal tag shapes renderer (lazy, released on reset)
std::size_t g_tagArrowQueued=0;
std::uint32_t localId = 0, petId = 0;
constexpr addresses::Global EverQuest{0xe67ccc,
                                      addresses::Storage::PointerStorage};
constexpr addresses::Global SpawnManager{0x7f9498,
                                         addresses::Storage::PointerStorage}; // EntListPtr var -> Entity list head
constexpr addresses::Global LocalPC{0x7f94e8,
                                    addresses::Storage::PointerStorage}; // GAMECHARINFO* var (self)
constexpr addresses::Global WorldData{0xdd2600,
                                      addresses::Storage::PointerStorage};
void *Global(addresses::Global a, std::size_t size = 4) {
  return ResolvePointer(game, token, a, size);
}
template <class T> bool Read(const void *p, std::size_t off, T &out) {
  auto a = reinterpret_cast<std::uintptr_t>(p);
  if (!a || off > UINTPTR_MAX - a)
    return false;
  SIZE_T got = 0;
  return ReadProcessMemory(GetCurrentProcess(),
                           reinterpret_cast<void *>(a + off), &out, sizeof(out),
                           &got) &&
         got == sizeof(out);
}
bool InGame() {
  if (!initialized) return false;
  // Called per window message and per frame from many hooks; the game
  // state cannot change meaningfully within a 16ms window.
  static ULONGLONG cachedAt = 0;
  static bool cached = false, has = false;
  const auto now = GetTickCount64();
  if (has && now - cachedAt < 16) return cached;
  int state = 0;
  // Quarm: GameClass* var at 0x809478, game_state int at +0x5AC (5 = in game).
  void* gameClass = nullptr;
  bool haveGameClass = false;
  if (const auto addr = ResolvePreferredVA(game, 0x809478, sizeof(void*)))
    haveGameClass = Read(reinterpret_cast<void*>(addr), 0, gameClass) && gameClass;
  cached = haveGameClass && Read(gameClass, 0x5ac, state) && state == 5;
  has = true;
  cachedAt = now;
  return cached;
}
std::uintptr_t VA(std::uintptr_t va, std::size_t n = 4) {
  return token.IsValidFor(game) ? ResolvePreferredVA(game, va, n) : 0;
}
bool StoreFloat(void *p, float f) {
  DWORD old = 0;
  if (!p || !std::isfinite(f) || !VirtualProtect(p, 4, PAGE_READWRITE, &old))
    return false;
  std::memcpy(p, &f, 4);
  DWORD unused;
  VirtualProtect(p, 4, old, &unused);
  return true;
}
// Logical processors available to this process (affinity mask), computed
// once. <=2 means a dual-core laptop: apply the low-spec tuning in
// hud::TuningForCores automatically. There is no user toggle.
int DetectedCores() {
  static const int cores = [] {
    DWORD_PTR mask = 0, systemMask = 0;
    int count = 0;
    if (GetProcessAffinityMask(GetCurrentProcess(), &mask, &systemMask) && mask) {
      while (mask) { count += int(mask & 1); mask >>= 1; }
    }
    if (count <= 0)
      count = int(GetActiveProcessorCount(ALL_PROCESSOR_GROUPS));
    if (count <= 0) {
      SYSTEM_INFO info{};
      GetSystemInfo(&info);
      count = int(info.dwNumberOfProcessors);
    }
    return count > 0 ? count : 4;
  }();
  return cores;
}
hud::PerfTuning Tuning() {
  return hud::TuningForCores(DetectedCores(), 0);
}
void Save() {
  if (settingsPath.empty())
    return;
  std::wstring section;
  auto put = [&](const wchar_t *key, auto value) {
    section += key; section += L"="; section += std::to_wstring(value);
    section.push_back(L'\0');
  };
  SavePipes(settingsPath.c_str());
  SetLifeOptions(cfg.life);
  put(L"DeathNPC",cfg.life.npc);put(L"DeathPlayer",cfg.life.player);put(L"FeignJester",cfg.life.feign);put(L"FeignLaugh",cfg.life.laugh);
  put(L"LifeDuration",cfg.life.duration);put(L"LifeRise",cfg.life.rise);put(L"GhostNPCScale",cfg.life.npcScale);
  put(L"GhostPlayerScale",cfg.life.playerScale);put(L"JesterScale",cfg.life.jesterScale);put(L"LifeRange",cfg.life.range);
  put(L"GhostNPCColor",cfg.life.npcColor & 0xffffffu);put(L"GhostPlayerColor",cfg.life.playerColor & 0xffffffu);
  put(L"ArrowScale",cfg.arrowScale);
  put(L"PetOwnerNames",cfg.petOwnerNames);
  put(L"Healing",cfg.healing); put(L"Players",cfg.players); put(L"Pets",cfg.pets);
  put(L"HPBars",cfg.hpBars); put(L"ManaBars",cfg.manaBars); put(L"StaminaBars",cfg.staminaBars);
  put(L"BarPlayers",cfg.barPlayers); put(L"BarNPCs",cfg.barNpcs); put(L"BarPets",cfg.barPets);
  const wchar_t* widths[]={L"HPBarWidth",L"ManaBarWidth",L"StaminaBarWidth",L"NPCHPBarWidth"};
  const wchar_t* heights[]={L"HPBarHeight",L"ManaBarHeight",L"StaminaBarHeight",L"NPCHPBarHeight"};
  for(int i=0;i<4;++i){put(widths[i],cfg.barWidths[i]);put(heights[i],cfg.barHeights[i]);}put(L"RpgBars",cfg.barRpg);
  put(L"BarWidth",cfg.barWidth);put(L"BarHeight",cfg.barHeight);
  put(L"NPCHPBarColor",cfg.npcHpColor&0xffffffu);put(L"HPBarColor",cfg.hpColor&0xffffffu);put(L"ManaBarColor",cfg.manaColor&0xffffffu);put(L"StaminaBarColor",cfg.staminaColor&0xffffffu);
  put(L"BarSelf",cfg.barSelf); put(L"BarsTargetOnly",cfg.barsTargetOnly); put(L"BarRange",cfg.barRange);
  put(L"PlayerBarsOverlay",cfg.playerBarsOverlay);
  put(L"AssistBar",cfg.assistBar); put(L"AssistMode",cfg.assistMode);
  put(L"AssistX",cfg.assistX); put(L"AssistY",cfg.assistY); put(L"AssistWindowMs",cfg.assistWindowMs); put(L"AssistAutoRefresh",cfg.assistAutoRefresh); put(L"AssistRefreshMs",cfg.assistRefreshMs); put(L"AutoAaLow",cfg.autoAaLow); put(L"AutoAaHigh",cfg.autoAaHigh);
  put(L"RaidBars",cfg.raidBars); put(L"RaidBarsClickable",cfg.raidBarsClickable);
  put(L"RaidByGroup",cfg.raidOptions.byGroup); put(L"RaidShowAll",cfg.raidOptions.showAll);
  put(L"RaidThreshold",cfg.raidOptions.threshold);
  put(L"RaidBarX",cfg.raidBarX); put(L"RaidBarY",cfg.raidBarY); put(L"RaidBarRows",cfg.raidBarRows);
  put(L"TargetRing",cfg.targetRing);
  put(L"TargetRingStyle",cfg.targetRingStyle); put(L"TargetRingOuter",cfg.targetRingOuter);
  put(L"TargetRingInner",cfg.targetRingInner); put(L"TargetRingTransparency",cfg.targetRingTransparency);
  put(L"TargetRingFlash",cfg.targetRingFlash);
  put(L"TargetRingCone",cfg.targetRingCone); put(L"TargetRingTargetColor",cfg.targetRingTargetColor);
  put(L"TargetRingIndicator",cfg.targetRingIndicator); put(L"TargetRingDisableSelf",cfg.targetRingDisableSelf);
  put(L"TargetRingSpin",cfg.targetRingSpin);
  put(L"ChatTimestamps",cfg.chatTimestamps); put(L"TellSound",cfg.tellSound);
  put(L"InviteSound",cfg.inviteSound);
  put(L"ChatAbbrev",cfg.abbrevChat); put(L"ClassChatColors",cfg.classChatColors);
  put(L"ChatBubbles",cfg.chatBubblesPlayers||cfg.chatBubblesNpcs);
  put(L"ChatBubblesPlayers",cfg.chatBubblesPlayers); put(L"ChatBubblesNpcs",cfg.chatBubblesNpcs);
  put(L"BubbleScale",cfg.bubbleScale); put(L"ZapScale",cfg.zapScale); put(L"ZapCasts",cfg.zapCasts); put(L"ZapEmotes",cfg.zapEmotes); put(L"ZapDetrimental",cfg.zapDetrimental);
  put(L"EmoticonScale",cfg.emoticonScale);
  put(L"BubbleDistance",int(cfg.bubbleDistance));
  put(L"BubbleColor",cfg.bubbleColor&0xffffffu); put(L"BubbleFontColor",cfg.bubbleFontColor&0xffffffu);
  put(L"Triggers",cfg.triggers); put(L"TriggerX",cfg.triggerX); put(L"TriggerY",cfg.triggerY);
  put(L"AutoConsent",cfg.autoConsent); put(L"AutoConsentAll",cfg.autoConsentAll); put(L"ExpRateShow",cfg.expRateShow);
  put(L"AdvChat",cfg.advChat); put(L"AdvChatX",int(cfg.advChatX)); put(L"AdvChatY",int(cfg.advChatY));
  put(L"AdvChatW",int(cfg.advChatW)); put(L"AdvChatH",int(cfg.advChatH)); put(L"AdvChatFilters",int(cfg.advChatFilters)); put(L"AdvChannelMask",int(cfg.advChannelMask));
  put(L"AdvChatOpacity",cfg.advChatOpacity); put(L"AdvChatEmoticonScale",cfg.advChatEmoticonScale);
  put(L"AdvChatCharcoal",cfg.advChatCharcoal); put(L"AdvChatSkin",cfg.advChatSkinMode);
  put(L"MainChatTabFilter",cfg.mainChatFiltersOff); // new key: legacy MainChatFiltersOff=0 saves must not disable per-tab filtering
  put(L"MainChatOrigValid",cfg.mainChatOrigValid);
  for (int i = 0; i < 57; ++i) {
    const std::wstring key = L"MainChatMap" + std::to_wstring(i);
    put(key.c_str(), cfg.mainChatOrig[std::size_t(i)]);
  }
  put(L"Crosstalk",cfg.crosstalk);
  put(L"FloatSize",cfg.floatSizeIdx);
  put(L"BuffTimers",cfg.buffTimers); put(L"TickBar",cfg.tickBar);
  put(L"BuffX",cfg.buffX); put(L"BuffY",cfg.buffY);
  put(L"ExpBarX",cfg.expBarX); put(L"ExpBarY",cfg.expBarY);
  put(L"MapWindowed",cfg.mapWindowed); put(L"MapFrame",cfg.mapFrame);
  put(L"MapExpanded",cfg.mapExpanded);
  put(L"MapWinX",cfg.mapWinX); put(L"MapWinY",cfg.mapWinY); put(L"MapWinW",cfg.mapWinW); put(L"MapWinH",cfg.mapWinH);
  put(L"MapOpacity",cfg.mapOpacity);
  auto putText=[&](const wchar_t* key,const std::string& value){
    section+=key; section+=L"=";
    for(char c:value) section.push_back(static_cast<wchar_t>(static_cast<unsigned char>(c)));
    section.push_back(L'\0');
  };
  putText(L"RaidClassPriority",hud::JoinClassIds(std::vector<int>(cfg.raidOptions.classPriority.begin(),cfg.raidOptions.classPriority.end())));
  putText(L"AdvChatSkinFolder", cfg.advChatSkinMode >= 3 && cfg.advChatSkinMode - 3 < int(AdvSkinFolders().size()) ? AdvSkinFolders()[cfg.advChatSkinMode - 3] : std::string());
  putText(L"RaidClassFilter",hud::JoinClassFlags(cfg.raidOptions.classFilter));
  putText(L"RaidClassAlways",hud::JoinClassFlags(cfg.raidOptions.classAlways));
  putText(L"RaidClassNever",hud::JoinClassFlags(cfg.raidOptions.classNever));
  putText(L"TriggerFile",cfg.triggerFile);
  putText(L"TargetRingTexture",cfg.targetRingTexture);
  putText(L"CrosstalkRelay",cfg.crosstalkRelay);
  putText(L"CrosstalkServer",cfg.crosstalkServer);
  putText(L"TellSoundFile",cfg.tellSoundName); putText(L"AdvInputChannel",cfg.advInputChannel);
  putText(L"InviteSoundFile",cfg.inviteSoundName);
  auto names=GetNameplateOptions();
  names.blinkSpeed=cfg.targetRingFlash; SetNameplateOptions(names); // Zeal: blink shares ring flash speed
  put(L"ConColors",names.conColors); put(L"PinkTarget",names.pinkTarget);
  put(L"Brackets",names.brackets); put(L"AttackFlash",names.attackFlash);
  put(L"FlashRate",names.flashChangesPerSecond);
  put(L"PlayerStatusColors",names.playerStatusColors); put(L"PlayerClassColors",names.playerClassColors); put(L"TargetBlink",names.targetBlink); put(L"TargetBlinkAttackOnly",names.targetBlinkAttackOnly);
  {
    const auto pal=GetNameplatePalettes();
    const wchar_t* statusKeys[]={L"StatusColorPVP",L"StatusColorPvpAlly",L"StatusColorAFK",L"StatusColorLD",L"StatusColorLFG",L"StatusColorGuildLFG",L"StatusColorGroup",L"StatusColorRaid",L"StatusColorRole",L"StatusColorMyGuild",L"StatusColorOtherGuild",L"StatusColorAdventurer"};
    for(int i=0;i<12;++i)put(statusKeys[i],pal.status[i]&0xffffffu);
    for(int i=0;i<16;++i)put((L"ClassColor"+std::to_wstring(i+1)).c_str(),pal.cls[i]&0xffffffu);
    const wchar_t* conKeys[]={L"ConColorWhite",L"ConColorYellow",L"ConColorRed",L"ConColorBlue",L"ConColorLightBlue",L"ConColorGreen",L"ConColorPink"};
    for(int i=0;i<7;++i)put(conKeys[i],pal.con[i]&0xffffffu);
  }
  auto tags=GetTagDisplayOptions();
  put(L"Tags",tags.enabled); put(L"TagModels",tags.models); put(L"TagText",tags.text);
  put(L"TagDefaultArrow",tags.defaultArrow); put(L"TagFilter",tags.filter);
  put(L"TagSuppress",tags.suppress); put(L"TagPrettyprint",tags.prettyprint);
  put(L"Minimap", cfg.minimap);
  put(L"Rotate", cfg.rotate);
  put(L"AutoZ", cfg.autoZ);
  put(L"Group", cfg.group);
  put(L"Raid", cfg.raid);
  put(L"Labels", cfg.labels);
  put(L"Floating", cfg.floating);
  put(L"Melee", cfg.melee);
  put(L"Spells", cfg.spells);
  put(L"Self", cfg.self);
  put(L"Others", cfg.others);
  put(L"Camera", cfg.camera);
  put(L"Zoom", cfg.zoom);
  put(L"Above", cfg.above);
  put(L"Below", cfg.below);
  put(L"BigHit", cfg.bigHit);
  put(L"Layers", cfg.layers);
  put(L"X", cfg.x);
  put(L"Y", cfg.y);
  put(L"Scale", cfg.scale);
  put(L"Smoothing", cfg.smoothing);
  put(L"Fov", cfg.fov); put(L"SensX",cfg.sensX); put(L"SensY",cfg.sensY); put(L"Sens3X",cfg.sens3X); put(L"Sens3Y",cfg.sens3Y); put(L"OldSens",cfg.useOldSens); put(L"CamLock",cfg.camLock); put(L"SelfClickThru",cfg.selfClickThru); put(L"PlayerClickThru",cfg.playerClickThru); put(L"LeftClickCon",cfg.leftClickCon); put(L"DampenLev",cfg.dampenLev); put(L"ToggleOverheadView",cfg.toggleOverheadView); put(L"ToggleZealView",cfg.toggleZealView); put(L"ToggleFree1View",cfg.toggleFree1View); put(L"ToggleFree2View",cfg.toggleFree2View); put(L"PanDelay",cfg.panDelay); put(L"RecastTimers",cfg.recastTimers); put(L"RecastTimersLeftAlign",cfg.recastLeftAlign); put(L"BuffClickThru",cfg.buffClickThru); put(L"ZealInput",cfg.zealInput); put(L"BrownSkeletons",cfg.brownSkeletons); put(L"LootHideLooted",cfg.lootHideLooted); put(L"LootCtrlRightClick",cfg.lootCtrlRightClick); put(L"LootCompactLinkAll",cfg.lootCompactLinkAll); put(L"LootAltDelimiter",cfg.lootAltDelimiter); put(L"LootLastItem",cfg.lootLastItem); put(L"ProtectEnabled",cfg.protectEnabled); put(L"ProtectValue",cfg.protectValue); put(L"TellWindowsEnabled",cfg.tellWindowsEnabled); put(L"TellWindowsHistory",cfg.tellWindowsHistory); put(L"ShowHelm",cfg.showHelm); put(L"LockToggleBagSlot",cfg.lockToggleBagSlot); put(L"AltTransportCats",cfg.altTransportCats); put(L"CharSelectZone",cfg.charSelectZone); put(L"MouseoverTooltips",cfg.mouseoverTooltips); put(L"MouseoverMaxWidth",cfg.mouseoverMaxWidth); put(L"MouseoverMaxHeight",cfg.mouseoverMaxHeight); put(L"MouseoverSmartScroll",cfg.mouseoverSmartScroll); put(L"EnhancedSpellInfo",cfg.enhancedSpellInfo); put(L"ShowSpellId",cfg.showSpellId); put(L"CastAutoStand",cfg.castAutoStand); put(L"SpellBookAutoStand",cfg.spellBookAutoStand); put(L"EnhancedAutoRun",cfg.enhancedAutoRun);
  put(L"AutoFollowEnable",cfg.autoFollowEnable); put(L"AutoFollowDistance",cfg.autoFollowDistance); put(L"NetstatVisibilityState",cfg.netstatVisible); put(L"AltAllContainers",cfg.tooltipAllContainers); put(L"TooltipTime",cfg.tooltipTimeout); put(L"BuffPanel",cfg.buffPanel); put(L"SpellFxDisableSprites",cfg.spellFxDisableSprites); put(L"SpellFxBardEffects",cfg.spellFxBardEffects); put(L"SpellFxClassic",cfg.spellFxClassic); put(L"SpellFxBuffEffects",cfg.spellFxBuffEffects); put(L"SpellFxHealingEffects",cfg.spellFxHealingEffects); put(L"BandolierBagSlot",cfg.bandolierBagSlot); put(L"SingleClickGive",cfg.singleClickGive); put(L"SingleClickLogTrade",cfg.singleClickLogTrade); put(L"RightClickToEquip",cfg.rightClickEquip); put(L"ClickFromInventory",cfg.clickFromInventory); put(L"UseAltForClicky",cfg.useAltForClicky); put(L"AddGroupColors",cfg.addGroupColors); put(L"HideFakeSlots",cfg.hideFakeSlots); put(L"ClassicMusic",cfg.classicMusic); put(L"ClassicClasses",cfg.classicClasses); put(L"ExportOnCamp",cfg.exportOnCamp); put(L"ExportFormat",cfg.exportFormat); put(L"PopFlagsHide",cfg.popFlagsHide); put(L"PopFlagsOnCamp",cfg.popFlagsOnCamp); put(L"SuppressMissedNotes",cfg.suppressMissedNotes); put(L"SuppressOtherFizzles",cfg.suppressOtherFizzles); put(L"SuppressOtherPets",cfg.suppressOtherPets); put(L"SuppressLifeTapFeeling",cfg.suppressLifeTapFeeling); put(L"NameplateExtended",cfg.nameplateExtended); put(L"NameplateRaidShownames",cfg.raidShownames); put(L"ShowCursorWithUiHidden",cfg.showCursorUiHidden);
  put(L"MaxZoom", cfg.maxZoom);
  section.push_back(L'\0');
  if (!WritePrivateProfileSectionW(L"GustoHUD",section.c_str(),settingsPath.c_str()))
    lastError="HUD settings could not be saved";
}
void Load() {
  wchar_t path[32768]{};
  DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", path, 32768);
  if (!n || n >= 32768)
    return;
  auto dir = std::filesystem::path(path) / L"Gusto";
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  if (ec)
    return;
  settingsPath = dir / L"hud.ini";
  auto get = [&](const wchar_t *key, int fallback) {
    return int(GetPrivateProfileIntW(L"GustoHUD", key, fallback,
                                     settingsPath.c_str()));
  };
  auto number = [&](const wchar_t *key, float fallback, float lo, float hi) {
    wchar_t b[64]{};
    GetPrivateProfileStringW(L"GustoHUD", key, L"", b, 64,
                             settingsPath.c_str());
    wchar_t *end;
    float f = wcstof(b, &end);
    return b[0] && end != b && !*end && std::isfinite(f) ? std::clamp(f, lo, hi)
                                                         : fallback;
  };
  LoadPipes(settingsPath.c_str());
  cfg.life.npcColor=0xff000000u|(get(L"GhostNPCColor",0xffffff)&0xffffffu);
  cfg.life.playerColor=0xff000000u|(get(L"GhostPlayerColor",0xff8024)&0xffffffu);
  cfg.life.npc=get(L"DeathNPC",1)!=0;cfg.life.player=get(L"DeathPlayer",1)!=0;
  cfg.life.feign=get(L"FeignJester",1)!=0;cfg.life.laugh=get(L"FeignLaugh",1)!=0;
  cfg.life.duration=number(L"LifeDuration",8,4,20);cfg.life.rise=number(L"LifeRise",1.1f,.25f,3);
  cfg.life.npcScale=number(L"GhostNPCScale",1.5f,.5f,4);cfg.life.playerScale=number(L"GhostPlayerScale",2.8f,1,6);
  cfg.life.jesterScale=number(L"JesterScale",2,.5f,5);cfg.life.range=number(L"LifeRange",250,25,1000);SetLifeOptions(cfg.life);
  cfg.arrowScale=number(L"ArrowScale",1,.5f,3);
  cfg.petOwnerNames=get(L"PetOwnerNames",1)!=0;
  SetNativePetOwnerNames(cfg.petOwnerNames);
  cfg.healing=get(L"Healing",1)!=0; cfg.players=get(L"Players",1)!=0; cfg.pets=get(L"Pets",1)!=0;
  cfg.hpBars=get(L"HPBars",1)!=0; cfg.manaBars=get(L"ManaBars",1)!=0; cfg.staminaBars=get(L"StaminaBars",1)!=0;
  cfg.barPlayers=get(L"BarPlayers",1)!=0; cfg.barNpcs=get(L"BarNPCs",1)!=0; cfg.barPets=get(L"BarPets",1)!=0;
  cfg.barSelf=get(L"BarSelf",1)!=0; cfg.barsTargetOnly=get(L"BarsTargetOnly",0)!=0;
  cfg.playerBarsOverlay=get(L"PlayerBarsOverlay",0)!=0;
  cfg.barWidth=number(L"BarWidth",48,24,160);cfg.barHeight=number(L"BarHeight",4,2,12);
  const wchar_t* widths[]={L"HPBarWidth",L"ManaBarWidth",L"StaminaBarWidth",L"NPCHPBarWidth"};
  const wchar_t* heights[]={L"HPBarHeight",L"ManaBarHeight",L"StaminaBarHeight",L"NPCHPBarHeight"};
  for(int i=0;i<3;++i){cfg.barWidths[i]=number(widths[i],cfg.barWidth,24,160);cfg.barHeights[i]=number(heights[i],cfg.barHeight,2,16);}cfg.barWidths[3]=number(widths[3],cfg.barWidths[0],24,160);cfg.barHeights[3]=number(heights[3],cfg.barHeights[0],2,16);cfg.barRpg=get(L"RpgBars",1)!=0;
  cfg.npcHpColor=0xff000000u|(get(L"NPCHPBarColor",get(L"HPBarColor",0x35d85b))&0xffffffu);
  cfg.hpColor=0xff000000u|(get(L"HPBarColor",0x35d85b)&0xffffffu);cfg.manaColor=0xff000000u|(get(L"ManaBarColor",0x468dff)&0xffffffu);cfg.staminaColor=0xff000000u|(get(L"StaminaBarColor",0xffd45e)&0xffffffu);
  cfg.barRange=number(L"BarRange",250,10,1000);
  cfg.assistBar=get(L"AssistBar",0)!=0; cfg.assistMode=std::clamp(get(L"AssistMode",0),0,1);
  cfg.assistX=number(L"AssistX",-1,-1,16000); cfg.assistY=number(L"AssistY",-1,-1,16000);
  cfg.assistWindowMs=std::clamp(get(L"AssistWindowMs",10000),1000,60000);
  cfg.assistAutoRefresh=get(L"AssistAutoRefresh",0)!=0; cfg.autoAaLow=number(L"AutoAaLow",0,0,100); cfg.autoAaHigh=number(L"AutoAaHigh",0,0,100); {int r=get(L"AssistRefreshMs",10000);cfg.assistRefreshMs=r==0?0:std::clamp(r,1000,60000);}
  cfg.raidBars=get(L"RaidBars",0)!=0; cfg.raidBarsClickable=get(L"RaidBarsClickable",0)!=0;
  cfg.raidOptions.byGroup=get(L"RaidByGroup",0)!=0; cfg.raidOptions.showAll=get(L"RaidShowAll",0)!=0;
  cfg.raidOptions.threshold=std::clamp(get(L"RaidThreshold",100),0,100);
  cfg.raidBarX=number(L"RaidBarX",5,0,16000); cfg.raidBarY=number(L"RaidBarY",40,0,16000);
  cfg.raidBarRows=std::clamp(get(L"RaidBarRows",18),1,72);
  cfg.targetRing=get(L"TargetRing",1)!=0;
  {
    // TargetRingSize was a legacy multiplier; migrate to Zeal outer units.
    const float legacy=number(L"TargetRingSize",-1,.25f,4);
    cfg.targetRingOuter=number(L"TargetRingOuter",legacy>0?legacy*10:10,1,40);
  }
  cfg.targetRingStyle=std::clamp(get(L"TargetRingStyle",0),0,4);
  cfg.targetRingInner=number(L"TargetRingInner",.5f,.05f,.95f);
  cfg.targetRingTransparency=number(L"TargetRingTransparency",.7f,0,1);
  cfg.targetRingFlash=number(L"TargetRingFlash",1,.1f,5);
  cfg.targetRingCone=get(L"TargetRingCone",1)!=0;
  cfg.targetRingTargetColor=get(L"TargetRingTargetColor",0)!=0;
  cfg.targetRingIndicator=get(L"TargetRingIndicator",1)!=0;
  cfg.targetRingDisableSelf=get(L"TargetRingDisableSelf",1)!=0;
  cfg.targetRingSpin=get(L"TargetRingSpin",0)!=0; // default off: ring turns with the target's heading
  {
    wchar_t texBuf[256]{};
    if(GetPrivateProfileStringW(L"GustoHUD",L"TargetRingTexture",L"",texBuf,256,settingsPath.c_str())){
      cfg.targetRingTexture.clear();
      for(wchar_t c:texBuf){ if(!c)break; cfg.targetRingTexture.push_back(c<128?char(c):' '); }
    }
  }
  cfg.chatTimestamps=std::clamp(get(L"ChatTimestamps",0),0,3);
  cfg.abbrevChat=std::clamp(get(L"ChatAbbrev",0),0,2);
  cfg.classChatColors=get(L"ClassChatColors",0)!=0;
  cfg.chatBubblesPlayers=get(L"ChatBubblesPlayers",get(L"ChatBubbles",0))!=0;
  cfg.bubbleScale=number(L"BubbleScale",1,.5f,2.5f);
  cfg.zapScale=number(L"ZapScale",1,.5f,2.5f); cfg.zapCasts=get(L"ZapCasts",1)!=0; cfg.zapEmotes=get(L"ZapEmotes",1)!=0; cfg.zapDetrimental=get(L"ZapDetrimental",1)!=0;
  cfg.emoticonScale=number(L"EmoticonScale",4.f,.25f,4.f);
  cfg.bubbleDistance=number(L"BubbleDistance",200.f,20.f,300.f);
  cfg.bubbleColor=0xff000000u|(std::uint32_t(get(L"BubbleColor",0xffffff))&0xffffffu);
  cfg.bubbleFontColor=0xff000000u|(std::uint32_t(get(L"BubbleFontColor",0x141414))&0xffffffu);
  cfg.chatBubblesNpcs=get(L"ChatBubblesNpcs",get(L"ChatBubbles",0))!=0;
  cfg.tellSound=get(L"TellSound",0)!=0;
  cfg.inviteSound=get(L"InviteSound",0)!=0;
  {
    wchar_t sndBuf[128]{};
    auto loadSoundName=[&](const wchar_t* key,std::string& field){
      if(GetPrivateProfileStringW(L"GustoHUD",key,L"",sndBuf,128,settingsPath.c_str())&&sndBuf[0]){
        std::string text;
        for(wchar_t c:sndBuf){ if(!c)break; text.push_back(c<128?char(c):' '); }
        const int idx=hud::FindNotificationSound(text);
        if(idx>=0)field=hud::kNotificationSounds[idx].label;
      }
    };
    loadSoundName(L"TellSoundFile",cfg.tellSoundName);
    { wchar_t buf2[64]{}; if (GetPrivateProfileStringW(L"GustoHUD",L"AdvInputChannel",L"",buf2,64,settingsPath.c_str())&&buf2[0]) {
        std::string v; for(wchar_t c:buf2){ if(!c)break; v.push_back(c<128?char(c):' '); }
        if (v.size() >= 2 && v.size() <= 16 && v[0] == '/') cfg.advInputChannel = v;
      } }
    loadSoundName(L"InviteSoundFile",cfg.inviteSoundName);
  }
  cfg.triggers=get(L"Triggers",0)!=0;
  cfg.autoConsent=get(L"AutoConsent",0)!=0;
  cfg.autoConsentAll=get(L"AutoConsentAll",0)!=0;
  cfg.advChat=get(L"AdvChat",1)!=0; // default on
  cfg.advChatX=float(get(L"AdvChatX",-1)); cfg.advChatY=float(get(L"AdvChatY",-1));
  cfg.advChatW=std::clamp(float(get(L"AdvChatW",560)),240.f,2000.f); cfg.advChatH=std::clamp(float(get(L"AdvChatH",280)),120.f,1400.f);
  cfg.advChatFilters=std::uint32_t(get(L"AdvChatFilters",0x7f))&0xffu; if(!(cfg.advChatFilters&0x80u))cfg.advChatFilters|=0x80u; // Channels tab added at bit7
  cfg.advChannelMask=std::uint32_t(get(L"AdvChannelMask",0x7ff))&0x7ffu;
  cfg.advChatOpacity=number(L"AdvChatOpacity",1.f,.2f,1.f);
  cfg.advChatEmoticonScale=number(L"AdvChatEmoticonScale",6.f,.25f,10.f);
  cfg.advChatCharcoal=get(L"AdvChatCharcoal",0)!=0;
  cfg.advChatSkinMode=std::clamp(get(L"AdvChatSkin",cfg.advChatCharcoal?2:0),0,2);
  cfg.advChatCharcoal=cfg.advChatSkinMode==2;
  cfg.mainChatFiltersOff=get(L"MainChatTabFilter",1)!=0; // default on (per-tab filtering)
  cfg.mainChatOrigValid=get(L"MainChatOrigValid",0)!=0;
  for (int i = 0; i < 57; ++i) {
    const std::wstring key = L"MainChatMap" + std::to_wstring(i);
    cfg.mainChatOrig[std::size_t(i)] = get(key.c_str(), 0);
  }
  cfg.crosstalk=get(L"Crosstalk",0)!=0;
  {
    wchar_t xtBuf[256]{};
    auto loadXtText = [&](const wchar_t* key, std::string& field) {
      field.clear();
      if (GetPrivateProfileStringW(L"GustoHUD", key, L"", xtBuf, 256, settingsPath.c_str())) {
        for (wchar_t c : xtBuf) { if (!c) break; field.push_back(c < 128 ? char(c) : ' '); }
      }
    };
    loadXtText(L"CrosstalkRelay", cfg.crosstalkRelay);
    loadXtText(L"CrosstalkServer", cfg.crosstalkServer);
    if (cfg.advChatSkinMode >= 3) {
      std::string fname; loadXtText(L"AdvChatSkinFolder", fname);
      const auto& fl = AdvSkinFolders();
      int found = -1;
      for (int i = 0; i < int(fl.size()); ++i)
        if (hud::LowerAscii(fl[i]) == hud::LowerAscii(fname)) found = i;
      cfg.advChatSkinMode = found >= 0 ? 3 + found : 0;
      cfg.advChatCharcoal = cfg.advChatSkinMode == 2;
    }
    if (cfg.crosstalkRelay.empty()) {
      // First run (or relay never configured): autoconnect to the default
      // relay. Save() then persists the filled-in relay, so turning
      // Crosstalk off afterwards sticks.
      cfg.crosstalkRelay = kDefaultCrosstalkRelay;
      cfg.crosstalk = true;
    }
  }
  cfg.expRateShow=get(L"ExpRateShow",0)!=0;
  cfg.floatSizeIdx=std::clamp(get(L"FloatSize",1),0,4);
  cfg.buffTimers=get(L"BuffTimers",1)!=0;
  cfg.tickBar=get(L"TickBar",1)!=0;
  cfg.buffX=number(L"BuffX",100,0,16000); cfg.buffY=number(L"BuffY",340,0,16000);
  cfg.expBarX=number(L"ExpBarX",280,0,16000); cfg.expBarY=number(L"ExpBarY",200,0,16000);
  cfg.triggerX=number(L"TriggerX",100,0,16000); cfg.triggerY=number(L"TriggerY",200,0,16000);
  cfg.mapWindowed=get(L"MapWindowed",0)!=0; cfg.mapFrame=get(L"MapFrame",1)!=0;
  cfg.mapExpanded=get(L"MapExpanded",0)!=0; fullMap=cfg.mapExpanded;
  cfg.mapWinX=number(L"MapWinX",-1,-1,16000); cfg.mapWinY=number(L"MapWinY",-1,-1,16000);
  cfg.mapWinW=number(L"MapWinW",720,220,4000); cfg.mapWinH=number(L"MapWinH",580,180,4000);
  cfg.mapOpacity=number(L"MapOpacity",1,.1f,1);
  {
    wchar_t fileBuf[256]{};
    if(GetPrivateProfileStringW(L"GustoHUD",L"TriggerFile",L"",fileBuf,256,settingsPath.c_str())){
      cfg.triggerFile.clear();
      for(wchar_t c:fileBuf){ if(!c)break; cfg.triggerFile.push_back(c<128?char(c):' '); }
    }
  }
  {
    wchar_t classBuf[256]{};
    auto loadClasses=[&](const wchar_t* key,auto apply){
      if(GetPrivateProfileStringW(L"GustoHUD",key,L"",classBuf,256,settingsPath.c_str())){
        std::string text;
        for(wchar_t c:classBuf){ if(!c)break; text.push_back(c<128?char(c):' '); }
        apply(hud::ParseClassList(text));
      }
    };
    loadClasses(L"RaidClassPriority",[&](const std::vector<int>& ids){
      if(!ids.empty()){
        std::array<int,16> perm{}; int n=0;
        for(int id:ids) if(n<16) perm[n++]=id;
        for(int id:hud::DefaultClassPriority()){
          if(n>=16)break;
          bool have=false; for(int i=0;i<n;++i)have=have||perm[i]==id;
          if(!have)perm[n++]=id;
        }
        cfg.raidOptions.classPriority=perm;
      }
    });
    auto loadFlags=[&](const wchar_t* key,std::array<bool,16>& flags){
      loadClasses(key,[&](const std::vector<int>& ids){
        flags.fill(false); for(int id:ids)flags[id-1]=true; });
    };
    loadFlags(L"RaidClassFilter",cfg.raidOptions.classFilter);
    loadFlags(L"RaidClassAlways",cfg.raidOptions.classAlways);
    loadFlags(L"RaidClassNever",cfg.raidOptions.classNever);
  }
  SetNameplateOptions({get(L"ConColors",1)!=0,get(L"PinkTarget",1)!=0,
    get(L"Brackets",1)!=0,get(L"AttackFlash",1)!=0,number(L"FlashRate",15.5f,1,16),
    get(L"PlayerStatusColors",1)!=0,get(L"PlayerClassColors",0)!=0,
    get(L"TargetBlink",1)!=0,get(L"TargetBlinkAttackOnly",0)!=0,cfg.targetRingFlash});
  {
    auto pal=hud::DefaultNameplatePalettes();
    const wchar_t* statusKeys[]={L"StatusColorPVP",L"StatusColorPvpAlly",L"StatusColorAFK",L"StatusColorLD",L"StatusColorLFG",L"StatusColorGuildLFG",L"StatusColorGroup",L"StatusColorRaid",L"StatusColorRole",L"StatusColorMyGuild",L"StatusColorOtherGuild",L"StatusColorAdventurer"};
    for(int i=0;i<12;++i)pal.status[i]=0xff000000u|(std::uint32_t(get(statusKeys[i],int(pal.status[i]&0xffffffu)))&0xffffffu);
    for(int i=0;i<16;++i){const auto key=L"ClassColor"+std::to_wstring(i+1);pal.cls[i]=0xff000000u|(std::uint32_t(get(key.c_str(),int(pal.cls[i]&0xffffffu)))&0xffffffu);}
    const wchar_t* conKeys[]={L"ConColorWhite",L"ConColorYellow",L"ConColorRed",L"ConColorBlue",L"ConColorLightBlue",L"ConColorGreen",L"ConColorPink"};
    for(int i=0;i<7;++i)pal.con[i]=0xff000000u|(std::uint32_t(get(conKeys[i],int(pal.con[i]&0xffffffu)))&0xffffffu);
    SetNameplatePalettes(pal);
  }
  auto tags=GetTagDisplayOptions();
  tags.enabled=get(L"Tags",tags.enabled)!=0; tags.models=get(L"TagModels",1)!=0;
  tags.text=get(L"TagText",1)!=0; tags.defaultArrow=get(L"TagDefaultArrow",tags.defaultArrow)!=0;
  tags.filter=get(L"TagFilter",tags.filter)!=0; tags.suppress=get(L"TagSuppress",tags.suppress)!=0;
  tags.prettyprint=get(L"TagPrettyprint",tags.prettyprint)!=0; SetTagDisplayOptions(tags);
  cfg.minimap = get(L"Minimap", 1) != 0;
  cfg.rotate = get(L"Rotate", 0) != 0;
  cfg.autoZ = get(L"AutoZ", 1) != 0;
  cfg.group = get(L"Group", 1) != 0;
  cfg.raid = get(L"Raid", 1) != 0;
  cfg.labels = get(L"Labels", 1) != 0;
  cfg.floating = get(L"Floating", 1) != 0;
  cfg.melee = get(L"Melee", 1) != 0;
  cfg.spells = get(L"Spells", 1) != 0;
  cfg.self = get(L"Self", 1) != 0;
  cfg.others = get(L"Others", 0) != 0;
  cfg.camera = get(L"Camera", 0) != 0;
  cfg.zoom = std::clamp(get(L"Zoom", 2), 0, 4);
  cfg.above = std::clamp(get(L"Above", 30), 1, 1000);
  cfg.below = std::clamp(get(L"Below", 30), 1, 1000);
  cfg.bigHit = std::clamp(get(L"BigHit", 100), 1, 100000000);
  cfg.layers = get(L"Layers", 15) & 15;
  cfg.x = number(L"X", -1, -1, 16000);
  cfg.y = number(L"Y", 40, 0, 16000);
  cfg.scale = number(L"Scale", 1, .5f, 3);
  cfg.smoothing = number(L"Smoothing", .12f, 0, .5f);
  cfg.fov = number(L"Fov", 45, 10, 100);
  cfg.maxZoom = number(L"MaxZoom", 100, 5, 200);
  cfg.sensX=number(L"SensX",.1f,0,2); cfg.sensY=number(L"SensY",.1f,0,2);
  cfg.sens3X=number(L"Sens3X",.1f,0,2); cfg.sens3Y=number(L"Sens3Y",.1f,0,2);
  cfg.useOldSens=get(L"OldSens",0)!=0; cfg.camLock=get(L"CamLock",1)!=0; cfg.selfClickThru=get(L"SelfClickThru",0)!=0; cfg.playerClickThru=get(L"PlayerClickThru",0)!=0;
  cfg.leftClickCon=get(L"LeftClickCon",0)!=0; cfg.dampenLev=get(L"DampenLev",0)!=0; cfg.toggleOverheadView=get(L"ToggleOverheadView",1)!=0; cfg.toggleZealView=get(L"ToggleZealView",1)!=0;
  cfg.toggleFree1View=get(L"ToggleFree1View",1)!=0; cfg.toggleFree2View=get(L"ToggleFree2View",1)!=0;
  cfg.panDelay=std::clamp(get(L"PanDelay",0),0,5000); cfg.recastTimers=get(L"RecastTimers",0)!=0; cfg.recastLeftAlign=get(L"RecastTimersLeftAlign",0)!=0;
  cfg.buffClickThru=get(L"BuffClickThru",0)!=0; cfg.zealInput=get(L"ZealInput",1)!=0; cfg.brownSkeletons=get(L"BrownSkeletons",0)!=0; cfg.lootHideLooted=get(L"LootHideLooted",0)!=0; cfg.lootCtrlRightClick=get(L"LootCtrlRightClick",1)!=0; cfg.lootCompactLinkAll=get(L"LootCompactLinkAll",1)!=0; cfg.lootAltDelimiter=get(L"LootAltDelimiter",0)!=0; cfg.lootLastItem=int(get(L"LootLastItem",0)); cfg.protectEnabled=get(L"ProtectEnabled",0)!=0; cfg.protectValue=int(get(L"ProtectValue",10)); cfg.tellWindowsEnabled=get(L"TellWindowsEnabled",0)!=0; cfg.tellWindowsHistory=get(L"TellWindowsHistory",0)!=0;
  cfg.showHelm=get(L"ShowHelm",1)!=0;
  cfg.lockToggleBagSlot=get(L"LockToggleBagSlot",0); cfg.altTransportCats=get(L"AltTransportCats",0)!=0;
  cfg.charSelectZone=get(L"CharSelectZone",-1);
  cfg.mouseoverTooltips=get(L"MouseoverTooltips",0)!=0; cfg.mouseoverMaxWidth=get(L"MouseoverMaxWidth",0); cfg.mouseoverMaxHeight=get(L"MouseoverMaxHeight",0); cfg.mouseoverSmartScroll=get(L"MouseoverSmartScroll",0)!=0; cfg.enhancedSpellInfo=get(L"EnhancedSpellInfo",1)!=0; cfg.showSpellId=get(L"ShowSpellId",0)!=0; cfg.castAutoStand=get(L"CastAutoStand",1)!=0; cfg.spellBookAutoStand=get(L"SpellBookAutoStand",1)!=0;
  cfg.enhancedAutoRun=get(L"EnhancedAutoRun",0)!=0; cfg.autoFollowEnable=get(L"AutoFollowEnable",0)!=0;
  cfg.autoFollowDistance=number(L"AutoFollowDistance",15.f,1,50); cfg.netstatVisible=get(L"NetstatVisibilityState",1)!=0; cfg.tooltipAllContainers=get(L"AltAllContainers",0)!=0;
  cfg.tooltipTimeout=std::clamp(get(L"TooltipTime",500),0,60000); cfg.buffPanel=get(L"BuffPanel",0)!=0;
  cfg.spellFxDisableSprites=get(L"SpellFxDisableSprites",0)!=0; cfg.spellFxBardEffects=std::clamp(get(L"SpellFxBardEffects",0),0,3); cfg.spellFxClassic=get(L"SpellFxClassic",0)!=0; cfg.spellFxBuffEffects=std::clamp(get(L"SpellFxBuffEffects",-1),-1,1); cfg.spellFxHealingEffects=std::clamp(get(L"SpellFxHealingEffects",-1),-1,1); cfg.bandolierBagSlot=std::clamp(get(L"BandolierBagSlot",0),0,8); cfg.singleClickGive=get(L"SingleClickGive",0)!=0; cfg.singleClickLogTrade=get(L"SingleClickLogTrade",0)!=0; cfg.rightClickEquip=get(L"RightClickToEquip",0)!=0; cfg.clickFromInventory=get(L"ClickFromInventory",1)!=0; cfg.useAltForClicky=get(L"UseAltForClicky",1)!=0; cfg.addGroupColors=get(L"AddGroupColors",0)!=0; cfg.hideFakeSlots=get(L"HideFakeSlots",0)!=0; cfg.classicMusic=get(L"ClassicMusic",0)!=0; cfg.classicClasses=get(L"ClassicClasses",0)!=0; cfg.exportOnCamp=get(L"ExportOnCamp",0)!=0; cfg.exportFormat=std::clamp(get(L"ExportFormat",0),0,1); cfg.popFlagsHide=get(L"PopFlagsHide",0)!=0; cfg.popFlagsOnCamp=get(L"PopFlagsOnCamp",0)!=0; cfg.suppressMissedNotes=get(L"SuppressMissedNotes",0)!=0; cfg.suppressOtherFizzles=get(L"SuppressOtherFizzles",0)!=0; cfg.suppressOtherPets=get(L"SuppressOtherPets",0)!=0; cfg.suppressLifeTapFeeling=get(L"SuppressLifeTapFeeling",0)!=0; cfg.nameplateExtended=get(L"NameplateExtended",1)!=0; cfg.raidShownames=std::clamp(get(L"NameplateRaidShownames",0),0,7); cfg.showCursorUiHidden=get(L"ShowCursorWithUiHidden",1)!=0;
  CfApplyLifetapFilter();
  CcApplyByte();
}
void UpdateZoom() {
  // Quarm/Zeal has no RoF2 max-zoom constant to patch: Zeal clamps zoom
  // inside ZealCam (max_zoom_out=100). cfg.maxZoom is retained as the
  // ZealCam clamp for the future full camera port; nothing to write here.
  (void)lastMaxZoom; (void)zoomOwned; (void)originalMaxZoom;
}

struct Vertex {
  float x, y, z, rhw;
  std::uint32_t color;
  float u, v;
};

// The RoF2 A_SpellIcons animation has seven 256x256 pages of 40x40 cells.
constexpr int SpellSheetSize = 256, SpellCellSize = 40;
constexpr int SpellCellsPerRow = SpellSheetSize / SpellCellSize;
constexpr int SpellIconsPerSheet = SpellCellsPerRow * SpellCellsPerRow;
constexpr int SpellSheetCount = 7, AtlasWidth = 1024, AtlasHeight = 1024;
constexpr int FontAtlasWidth = 512;

std::unordered_map<int, int> LoadSpellIcons(const std::filesystem::path& path) {
  std::unordered_map<int, int> icons;
  std::error_code error;
  if (std::filesystem::file_size(path, error) > 128 * 1024 * 1024 || error)
    return icons;
  std::ifstream file(path);
  for (std::string line; std::getline(file, line);) {
    std::string_view fields(line);
    const auto first = fields.find('^');
    if (first == std::string_view::npos) continue;
    int spellId = 0;
    const auto idResult = std::from_chars(fields.data(), fields.data() + first, spellId);
    if (idResult.ec != std::errc{} || idResult.ptr != fields.data() + first || spellId <= 0)
      continue;
    // spells_us.txt, zero-based field 144 is new_icon.
    for (int column = 0; column < 144 && !fields.empty(); ++column) {
      const auto delimiter = fields.find('^');
      fields.remove_prefix(delimiter == std::string_view::npos ? fields.size() : delimiter + 1);
    }
    const auto icon = fields.substr(0, fields.find('^'));
    int cell = -1;
    const auto result = std::from_chars(icon.data(), icon.data() + icon.size(), cell);
    if (result.ec == std::errc{} && result.ptr == icon.data() + icon.size() &&
        cell >= 0 && cell < SpellSheetCount * SpellIconsPerSheet)
      icons[spellId] = cell;
  }
  return icons;
}

bool ReadSpellSheet(const std::filesystem::path& path, const D3DLOCKED_RECT& dest,
                    int atlasX, int atlasY) {
  std::ifstream file(path, std::ios::binary);
  std::array<BYTE, 18> header{};
  // The stock sheets are uncompressed 32-bit BGRA Targas.
  if (!file.read(reinterpret_cast<char*>(header.data()), header.size()) ||
      header[1] != 0 || header[2] != 2 || header[16] != 32 ||
      (header[12] | (header[13] << 8)) != SpellSheetSize ||
      (header[14] | (header[15] << 8)) != SpellSheetSize || (header[17] & 0xc0))
    return false;
  file.ignore(header[0]);
  std::vector<std::uint32_t> image(SpellSheetSize * SpellSheetSize);
  if (!file.read(reinterpret_cast<char*>(image.data()), image.size() * sizeof(image[0])))
    return false;
  for (int y = 0; y < SpellSheetSize; ++y) {
    const auto sourceY = (header[17] & 0x20) ? y : SpellSheetSize - 1 - y;
    auto* source = image.data() + sourceY * SpellSheetSize;
    auto* row = reinterpret_cast<std::uint32_t*>(
        static_cast<BYTE*>(dest.pBits) + (atlasY + y) * dest.Pitch) + atlasX;
    if (header[17] & 0x10) std::reverse_copy(source, source + SpellSheetSize, row);
    else std::copy_n(source, SpellSheetSize, row);
  }
  return true;
}

std::filesystem::path SpellGameDirectory() {
  wchar_t path[32768]{};
  const auto length = GetModuleFileNameW(game, path, std::size(path));
  if (!length || length >= std::size(path)) return {};
  return std::filesystem::path(path).parent_path();
}

void ReleaseRingTextures();
struct RingTexEntry;
RingTexEntry* LoadRingTexture(const std::string& name);
class Canvas {
  IDirect3DDevice8 *device = nullptr;
  IDirect3DTexture8 *atlas = nullptr;
  float widths[3][96]{};
  std::vector<Vertex> vertices;
  unsigned flushCount=0;
  std::unordered_map<int, int> spellIcons;
  std::array<bool, SpellSheetCount> spellSheets{};
  std::filesystem::path spellDataPath;
  bool spellIconsLoaded = false;
  float vertexDepth=0;bool depthEnabled=false;float alphaScale=1.f;
  IDirect3DTexture8* boundRing=nullptr;bool useRing=false;

public:
  ~Canvas() { Release(); }
  void Release() {
    if (atlas)
      atlas->Release();
    atlas = nullptr;
    boundRing = nullptr; useRing = false;
    device = nullptr;
    vertices.clear();
    spellIcons.clear();
    spellSheets.fill(false);
    spellDataPath.clear();
    spellIconsLoaded = false;
  }
  void DropTextures() { // device is gone: forget refs without COM calls into it
    atlas = nullptr;
    boundRing = nullptr; useRing = false;
    device = nullptr;
    vertices.clear();
    spellIcons.clear();
    spellSheets.fill(false);
    spellDataPath.clear();
    spellIconsLoaded = false;
  }
  bool Init(IDirect3DDevice8 *d, const std::filesystem::path& directory = {}) {
    // A lost/not-reset device invalidates the atlas; drop it (and let the
    // caller skip drawing) instead of holding it across EQ's Reset.
    if (d && d->TestCooperativeLevel() != D3D_OK) {
      Release();
      ReleaseRingTextures();
      return false;
    }
    if (device == d && atlas)
      return true;
    if (device && device != d) DropTextures(); else Release();
    // New device (or first Init): cached ring textures belong to the old
    // device state and can bind as black on native drivers after a reset.
    ReleaseRingTextures();
    device = d;
    const auto gamePath = directory.empty() ? SpellGameDirectory() : directory;
    HDC dc = CreateCompatibleDC(nullptr);
    if (!dc)
      return false;
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = 512;
    bi.bmiHeader.biHeight = -1024;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void *pixels = nullptr;
    HBITMAP bmp =
        CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &pixels, nullptr, 0);
    if (!bmp) {
      DeleteDC(dc);
      return false;
    }
    auto oldBmp = SelectObject(dc, bmp);
    std::memset(pixels, 0, 512 * 1024 * 4);
    SetTextColor(dc, RGB(255, 255, 255));
    SetBkMode(dc, TRANSPARENT);
    const int heights[3] = {13, 16, 24};
    for (int f = 0; f < 3; ++f) {
      HFONT font =
          CreateFontW(-heights[f], 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                      DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                      ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Arial");
      auto old = SelectObject(dc, font);
      for (int c = 32; c < 128; ++c) {
        char ch = char(c);
        SIZE size{};
        GetTextExtentPoint32A(dc, &ch, 1, &size);
        widths[f][c - 32] = float(size.cx);
        TextOutA(dc, ((c - 32) % 16) * 32 + 2,
                 f * 256 + ((c - 32) / 16) * 40 + 2, &ch, 1);
      }
      SelectObject(dc, old);
      DeleteObject(font);
    }
    GdiFlush();
    HRESULT hr = d->CreateTexture(AtlasWidth, AtlasHeight, 1, 0, D3DFMT_A8R8G8B8,
                                  D3DPOOL_MANAGED, &atlas);
    if (SUCCEEDED(hr)) {
      D3DLOCKED_RECT dest{};
      hr = atlas->LockRect(0, &dest, nullptr, 0);
      if (SUCCEEDED(hr)) {
        for (int y = 0; y < 1024; ++y) {
          auto *row = reinterpret_cast<std::uint32_t *>(
              static_cast<BYTE *>(dest.pBits) + y * dest.Pitch);
          std::fill_n(row, AtlasWidth, 0);
          auto *src = static_cast<std::uint32_t *>(pixels) + y * 512;
          for (int x = 0; x < 512; ++x) {
            auto c = src[x];
            auto a = std::max({c & 255, (c >> 8) & 255, (c >> 16) & 255});
            row[x] = (a << 24) | 0xffffff;
          }
        }
        *static_cast<std::uint32_t *>(dest.pBits) = 0xffffffff;
        if (!gamePath.empty()) {
          spellDataPath = gamePath / "spells_us.txt";
          const auto skin = gamePath / "uifiles" / "default";
          for (int sheet = 0; sheet < SpellSheetCount; ++sheet) {
            spellSheets[sheet] = ReadSpellSheet(
                skin / ("spells0" + std::to_string(sheet + 1) + ".tga"), dest,
                FontAtlasWidth + (sheet % 2) * SpellSheetSize,
                (sheet / 2) * SpellSheetSize);
          }
        }
        atlas->UnlockRect(0);
      }
    }
    SelectObject(dc, oldBmp);
    DeleteObject(bmp);
    DeleteDC(dc);
    if (FAILED(hr)) {
      Release();
      return false;
    }
    // Preload the selected ring texture in the same creation context as
    // the atlas (proven good on native drivers), rather than first
    // creating it mid-batch in the world pass.
    if (!cfg.targetRingTexture.empty())
      (void)LoadRingTexture(cfg.targetRingTexture);
    return true;
  }
  bool SpellIcon(int spell, float x, float y, float size, std::uint32_t color) {
    if (!spellIconsLoaded) {
      spellIconsLoaded = true;
      if (std::any_of(spellSheets.begin(), spellSheets.end(), [](bool loaded) { return loaded; }))
        spellIcons = LoadSpellIcons(spellDataPath);
    }
    const auto found = spellIcons.find(spell);
    if (found == spellIcons.end()) return false;
    const int sheet = found->second / SpellIconsPerSheet;
    if (!spellSheets[sheet]) return false;
    const int cell = found->second % SpellIconsPerSheet;
    const float u = FontAtlasWidth + (sheet % 2) * SpellSheetSize +
                    (cell % SpellCellsPerRow) * SpellCellSize;
    const float v = (sheet / 2) * SpellSheetSize + (cell / SpellCellsPerRow) * SpellCellSize;
    auto a = V(x, y, color, (u + .5f) / AtlasWidth, (v + .5f) / AtlasHeight);
    auto b = V(x + size, y, color, (u + SpellCellSize - .5f) / AtlasWidth, a.v);
    auto d = V(x, y + size, color, a.u, (v + SpellCellSize - .5f) / AtlasHeight);
    auto e = V(x + size, y + size, color, b.u, d.v);
    Tri(a, b, d);
    Tri(b, e, d);
    return true;
  }
  void Begin() {
    vertices.clear();vertexDepth=0;depthEnabled=false;useRing=false;boundRing=nullptr;
    device->SetVertexShader(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1); // D3D8: FVF is the vertex shader handle
    device->SetPixelShader(0);
    device->SetTexture(0, atlas);
    device->SetRenderState(D3DRS_ZENABLE, FALSE);
    device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    device->SetRenderState(D3DRS_LIGHTING, FALSE);
    device->SetRenderState(D3DRS_FOGENABLE, FALSE);
    device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    device->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
    device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    device->SetRenderState(D3DRS_STENCILENABLE, FALSE);
    device->SetRenderState(D3DRS_COLORWRITEENABLE, 15);
    device->SetRenderState(D3DRS_CLIPPLANEENABLE, 0);
    device->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
    device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
    device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    device->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
    device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
    device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
    device->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
    device->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS,
                                 D3DTTFF_DISABLE);
    device->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
    device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    device->SetTextureStageState(0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
    device->SetTextureStageState(0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
    device->SetTextureStageState(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
    device->SetTextureStageState(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
    // Reset sampler/stage state EQ's world pass may leave behind (logged
    // above before reset): sRGB decode, mip clamps/bias and extra enabled
    // texture stages can corrupt ring sampling on native drivers while
    // leaving the white atlas texels unaffected.
    device->SetTextureStageState(0, D3DTSS_MAXMIPLEVEL, 0);
    { float zb=0.f; device->SetTextureStageState(0, D3DTSS_MIPMAPLODBIAS, *reinterpret_cast<DWORD*>(&zb)); }
    for (DWORD stage=2; stage<8; ++stage) device->SetTextureStageState(stage, D3DTSS_COLOROP, D3DTOP_DISABLE);
  }
  void Flush() {
    if (vertices.empty())
      return;
    ++flushCount;
    auto hr =
        device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, UINT(vertices.size() / 3),
                                vertices.data(), sizeof(Vertex));
    if (FAILED(hr))
      lastError = "HUD DrawPrimitiveUP failed";
    vertices.clear();
  }
  IDirect3DDevice8* Device() const { return device; }
  // Bind a target-ring texture for subsequent quads (nullptr restores the
  // font atlas). Flushes first so batched triangles keep their texture.
  void UseRingTexture(IDirect3DTexture8* tex) {
    if (tex) {
      if (boundRing != tex) {
        Flush(); device->SetTexture(0, tex); boundRing = tex;
        // Ring/emoticon textures are single-level MANAGED uploads (see
        // LoadRingTexture for why no mip chain); mip-filtering while bound
        // is harmless because LOD clamps to level 0. (D3D9 mip blending
        // is D3DSAMP_MIPFILTER, not a MINFILTER value.)
        device->SetTextureStageState(0, D3DTSS_MIPFILTER, D3DTEXF_LINEAR);
      }
      useRing = true;
    } else if (useRing) {
      Flush(); device->SetTexture(0, atlas); useRing = false; boundRing = nullptr;
      device->SetTextureStageState(0, D3DTSS_MIPFILTER, D3DTEXF_POINT);
    }
  }
  std::size_t VertexCount() const { return vertices.size(); }
  unsigned FlushCount() const { return flushCount; }
  void AppendCachedVertices(const std::vector<Vertex>& cached, float dx = 0,
                            float dy = 0, float cosD = 1, float sinD = 0,
                            float cx = 0, float cy = 0) {
    if (dx == 0 && dy == 0 && cosD == 1 && sinD == 0) {
      vertices.insert(vertices.end(), cached.begin(), cached.end());
      return;
    }
    vertices.reserve(vertices.size() + cached.size());
    for (auto v : cached) {
      if (sinD != 0) {
        const float rx = v.x - cx, ry = v.y - cy;
        v.x = cx + rx * cosD - ry * sinD;
        v.y = cy + rx * sinD + ry * cosD;
      }
      v.x += dx;
      v.y += dy;
      vertices.push_back(v);
    }
  }
  std::vector<Vertex> ExtractVertices(std::size_t begin) const {
    return std::vector<Vertex>(vertices.begin() + static_cast<long>(begin),
                                vertices.end());
  }
  bool clipEnabled=false;
  float clipL=0, clipT=0, clipR=0, clipB=0;
  void SetAlphaScale(float a){ alphaScale=a; }
  void SetClipRect(bool en,float l,float tt,float r,float b){
    clipEnabled=en; clipL=l-.5f; clipT=tt-.5f; clipR=r-.5f; clipB=b-.5f; // V() stores at -0.5
  }
  void Depth(bool enabled,float z=0){
    if(enabled!=depthEnabled){Flush();depthEnabled=enabled;
      device->SetRenderState(D3DRS_ZENABLE,enabled?D3DZB_TRUE:D3DZB_FALSE);
      device->SetRenderState(D3DRS_ZFUNC,D3DCMP_LESSEQUAL);
      device->SetRenderState(D3DRS_ZWRITEENABLE,FALSE);
    }
    vertexDepth=z;
  }
  Vertex V(float x, float y, std::uint32_t c, float u = 0.5f / AtlasWidth,
           float v = 0.5f / AtlasHeight) {
    if (alphaScale != 1.f) {
      const unsigned a = (unsigned)((c >> 24) & 0xffu);
      c = (std::uint32_t(a * alphaScale) << 24) | (c & 0xffffffu);
    }
    return {x - .5f, y - .5f, vertexDepth, 1, c, u, v};
  }
  void EmitTri(Vertex a, Vertex b, Vertex c) {
    if (vertices.size() > 60000)
      Flush();
    vertices.insert(vertices.end(), {a, b, c});
  }
  static Vertex LerpVertex(const Vertex& a, const Vertex& b, float tt) {
    Vertex o;
    o.x = a.x + (b.x - a.x) * tt; o.y = a.y + (b.y - a.y) * tt;
    o.z = a.z + (b.z - a.z) * tt; o.rhw = a.rhw + (b.rhw - a.rhw) * tt;
    o.u = a.u + (b.u - a.u) * tt; o.v = a.v + (b.v - a.v) * tt;
    auto ch = [&](int sh) {
      const int ca = (int)((a.color >> sh) & 0xffu), cb = (int)((b.color >> sh) & 0xffu);
      return (std::uint32_t)std::clamp(int(ca + (cb - ca) * tt + .5f), 0, 255) << sh;
    };
    o.color = ch(24) | ch(16) | ch(8) | ch(0);
    return o;
  }
  void Tri(Vertex a, Vertex b, Vertex c) {
    if (!clipEnabled) { EmitTri(a, b, c); return; }
    Vertex poly[16];
    int n = 3;
    poly[0] = a; poly[1] = b; poly[2] = c;
    const float bounds[4] = {clipL, clipR, clipT, clipB};
    for (int plane = 0; plane < 4 && n > 0; ++plane) {
      Vertex out[16];
      int m = 0;
      auto inside = [&](const Vertex& v) {
        return plane == 0 ? v.x >= bounds[0] : plane == 1 ? v.x <= bounds[1] : plane == 2 ? v.y >= bounds[2] : v.y <= bounds[3];
      };
      auto coord = [&](const Vertex& v) { return plane < 2 ? v.x : v.y; };
      for (int i = 0; i < n; ++i) {
        const Vertex& cur = poly[i];
        const Vertex& prv = poly[(i + n - 1) % n];
        const bool curIn = inside(cur), prvIn = inside(prv);
        if (curIn != prvIn) {
          const float dc = coord(cur) - bounds[plane], dp = coord(prv) - bounds[plane];
          out[m++] = LerpVertex(prv, cur, dp / (dp - dc));
        }
        if (curIn) out[m++] = cur;
      }
      n = m;
      for (int i = 0; i < n; ++i) poly[i] = out[i];
    }
    for (int i = 1; i + 1 < n; ++i) EmitTri(poly[0], poly[i], poly[i + 1]);
  }
  void Rect(float x, float y, float w, float h, std::uint32_t c) {
    auto a = V(x, y, c), b = V(x + w, y, c), d = V(x, y + h, c),
         e = V(x + w, y + h, c);
    Tri(a, b, d);
    Tri(b, e, d);
  }
  void Line(float x, float y, float xx, float yy, std::uint32_t c,
            float width = 1.5f) {
    float dx = xx - x, dy = yy - y, len = std::hypot(dx, dy);
    if (len < .01f)
      return;
    float nx = -dy / len * width / 2, ny = dx / len * width / 2;
    auto a = V(x + nx, y + ny, c), b = V(xx + nx, yy + ny, c),
         d = V(x - nx, y - ny, c), e = V(xx - nx, yy - ny, c);
    Tri(a, b, d);
    Tri(b, e, d);
  }
  int circleSegments = 96;
  void Circle(float x, float y, float r, std::uint32_t c, bool fill = false,
              float width = 1.5f) {
    const int segments = std::clamp(circleSegments, 8, 96);
    for (int i = 0; i < segments; ++i) {
      float a = i * 2 * hud::Pi / segments, b = (i + 1) * 2 * hud::Pi / segments;
      if (fill)
        Tri(V(x, y, c), V(x + std::cos(a) * r, y + std::sin(a) * r, c),
            V(x + std::cos(b) * r, y + std::sin(b) * r, c));
      else
        Line(x + std::cos(a) * r, y + std::sin(a) * r, x + std::cos(b) * r,
             y + std::sin(b) * r, c, width);
    }
  }
  float Width(std::string_view text, int font = 1, float scale = 1) {
    font = std::clamp(font, 0, 2);
    float w = 0;
    for (unsigned char c : text)
      w += widths[font][(c >= 32 && c < 128) ? c - 32 : '?' - 32] * scale;
    return w;
  }
  std::string Fit(std::string s, float w, int font, float scale) {
    while (!s.empty() && Width(s, font, scale) > w)
      s.pop_back();
    return s;
  }
  void Text(float x, float y, std::string_view text, std::uint32_t color,
            int font = 1, float scale = 1, bool center = false,
            bool shadow = true) {
    font = std::clamp(font, 0, 2);
    if (center)
      x -= Width(text, font, scale) / 2;
    if (shadow)
      Text(x + scale, y + scale, text, 0xd9000000, font, scale, false, false);
    const int heights[3] = {13, 16, 24};
    for (unsigned char c : text) {
      if (c < 32 || c >= 128)
        c = '?';
      int idx = c - 32;
      float w = widths[font][idx];
      if (c != ' ') {
        float u = (idx % 16) * 32.f + 1,
              v = font * 256.f + (idx / 16) * 40.f + 1;
        auto a = V(x - scale, y - scale, color, u / AtlasWidth, v / AtlasHeight),
             b = V(x + (w + 1) * scale, y - scale, color, (u + w + 2) / AtlasWidth,
                   v / AtlasHeight),
             d = V(x - scale, y + (heights[font] + 1) * scale, color, u / AtlasWidth,
                   (v + heights[font] + 2) / AtlasHeight),
             e = V(x + (w + 1) * scale, y + (heights[font] + 1) * scale, color,
                   (u + w + 2) / AtlasWidth, (v + heights[font] + 2) / AtlasHeight);
        Tri(a, b, d);
        Tri(b, e, d);
      }
      x += w * scale;
    }
  }
} canvas;
constexpr std::uint32_t TextColor = 0xffedf2fa, Accent = 0xff7ac7ff,
                        Danger = 0xffff4d40, Panel = 0x8f0e1117;
std::uint32_t Alpha(std::uint32_t color, float alpha) {
  return (color & 0xffffff) |
         (std::uint32_t(std::clamp(alpha, 0.f, 1.f) * 255) << 24);
}
struct Button {
  float x, y, w, h;
  int action;
};
std::vector<Button> buttons;
Button fullMapBounds{}, arrowSliderBounds{};
bool arrowSliding=false;
bool buffDragging=false; float buffDragX=0,buffDragY=0;
bool raidDragging=false; float raidDragX=0,raidDragY=0;
bool expDragging=false; float expDragX=0,expDragY=0;
float menuX = 0, menuY = 0, menuW = 300, menuH = 0, mapCX = 0, mapCY = 0,
      mapR = 86;
bool Inside(float x, float y, const Button &b) {
  return x >= b.x && x <= b.x + b.w && y >= b.y && y <= b.y + b.h;
}
bool MapHit(float x, float y) {
  return cfg.minimap && std::hypot(x - mapCX, y - mapCY) <= mapR;
}
struct BubbleLinkHit {
  Button rect{};
  std::string body;
  std::string display;
  bool stml = false;
  bool dialog = false;
  bool url = false; // web link: body is the URL, click opens the browser
};
std::vector<BubbleLinkHit> bubbleLinkHits;
struct BubbleSoundHit {
  Button rect{};
  std::string file; // gusto-sounds pack filename to play on click
};
std::vector<BubbleSoundHit> bubbleSoundHits;
struct BubbleItemTipState {
  bool open = false;
  float x = 0, y = 0;
  std::string title;
  std::string body;
  std::vector<std::string> lines;
};
BubbleItemTipState bubbleItemTip;
void OpenBubbleItemTip(const BubbleLinkHit& hit, float clickX, float clickY);
struct BubbleScrollHit {
  Button rect{};
  std::string speakerKey;
  std::uint32_t targetId = 0;
};
std::vector<BubbleScrollHit> bubbleScrollHits;
std::vector<std::vector<hud::ChatBubbleSegment>> WrapBubbleSegments(
    const std::vector<hud::ChatBubbleSegment>& segs, float s, int font);
enum AdvChan { AdvSay=0, AdvTell, AdvGuild, AdvGroupRaid, AdvPublic, AdvEmote, AdvOther, AdvChannels };
struct AdvChatLine { std::string text; int channel = AdvOther; std::uint32_t color = 0; // player-defined ARGB, or 0 = per-tab default
  std::string xtName; bool xtRemote = false; int chanIdx = -1; }; // Crosstalk: "SRV:Name" first token; SRV:Name draws yellow; chanIdx: chat-channel slot (0=system290, 1..10=CHAT_1..10)
struct AdvChanRow { Button rect; int chanIdx = 0; std::string name; bool joined = false; };
bool advChanPopupOpen = false;
Button advChanPopupRect{};
std::vector<AdvChanRow> advChanPopupRows;
struct AdvInputChan { const char* label; const char* prefix; };
constexpr AdvInputChan kAdvInputChans[] = {{"Say","/say"},{"Tell","/tell"},{"Guild","/guildsay"},{"Group","/groupsay"},{"Raid","/raidsay"},{"OOC","/ooc"},{"Auction","/auction"},{"Shout","/shout"},{"Emote","/emote"}};
bool advInputMenuOpen = false;
Button advInputMenuRect{};
struct AdvInputMenuRow { Button rect; int idx = 0; };
std::vector<AdvInputMenuRow> advInputMenuRows;
std::vector<AdvChatLine> advChatLines;
int advChatScroll = 0; // lines scrolled up from the bottom (0 = follow)
bool advChatStick = true; // follow newest messages unless user scrolled up
std::string advChatInput;
std::size_t advChatCursor = 0;
bool advChatFocus = false;
bool advOtherChatHidden = false;
bool advChatSelAll = false;
bool advChatCollapsed = false;
HANDLE advSuppressEvent = nullptr;
void AdvUpdateSuppress(bool on) {
  g_advChatSuppressKeys = on; // read by chat_input KeyboardHook (same DLL)
  if (!advSuppressEvent)
    advSuppressEvent = CreateEventW(nullptr, TRUE, FALSE, L"GustoAdvChatSuppressInput");
  if (!advSuppressEvent) return;
  if (on) SetEvent(advSuppressEvent); else ResetEvent(advSuppressEvent);
}
int advSearchFocus = 0; // 0 none, 1 sound search, 2 emote search (declared before AdvSetFocus uses it)
void AdvSetFocus(bool on) {
  if (on) advSearchFocus = 0;
  if (on == advChatFocus) { if (on) AdvUpdateSuppress(true); return; }
  advChatFocus = on;
  if (on) advChatCursor = advChatInput.size();
  else advChatSelAll = false;
  // Force the native chat edit box focused+editable so the client's own
  // keyboard path also suppresses hotkeys while typing (KeyboardHook
  // swallow above is the primary block; this covers paths around it).
  SetNativeChatInputFocus(on);
  AdvUpdateSuppress(on);
}
std::vector<std::string> advSoundFiles; // filenames in gusto-sounds\ (soundboard)
bool advSoundOpen = false;
int advSoundPage = 0; // 0 = first half (Sounds chip), 1 = second half (Sounds2 chip)
bool advSoundsTried = false;
std::filesystem::file_time_type advSoundsDirStamp{}, advEmotesDirStamp{};
bool advSoundsStampValid = false, advEmotesStampValid = false;
bool advEmoteOpen = false;
bool advEmoteTried = false;
int advPanelScroll = 0; // rows scrolled in the sound/emote panels
std::string advSoundSearch, advEmoteSearch; // panel filter text
Button advSearchRect{}; // search box rect (set during panel draw)
Button advScrollTrack{}, advScrollThumb{};
bool advScrollDragging = false;
float advScrollGrabDy = 0, advScrollRangeTop = 0, advScrollRangeH = 0;
int advScrollMax = 0, advScrollPageRows = 1;
bool advScrollPanelMode = false; // true while a panel (not the log) is the scroll source
std::vector<std::string> advEmoteNames;
IDirect3DTexture8* advPlayIconTex = nullptr;
IDirect3DDevice8* advPlayIconDevice = nullptr;
bool advPlayIconTried = false;
int advPlayIconW = 0, advPlayIconH = 0;
std::vector<std::uint32_t> advPlayIconPixels;
// EnsureAdvSoundsLoaded is declared in the enclosing namespace at the top of this file.
std::vector<std::string> advChatHistory;
int advChatHistIdx = -1;
bool advDragging = false, advResizing = false;
float advDragDX = 0, advDragDY = 0, advResizeStartX = 0, advResizeStartY = 0, advResizeStartW = 0, advResizeStartH = 0;
Button advChatBounds{-100,-100,0,0,0}, advTitleRect{}, advInputRect{}, advResizeRect{}, advCloseRect{}, advClearRect{}, advMinRect{};
struct AdvHit {
  Button rect{};
  int kind = 0; // 1=item link, 2=dialog, 3=url, 4=sound
  std::string body;
  std::string display;
  bool stml = false;
};
std::vector<AdvHit> advHits;
void PlayAdvSound(const std::string& url);
void AdvSendChatInput();
void PlayAdvSound(const std::string& url) {
  auto wideOf = [](const std::string& s) { return std::wstring(s.begin(), s.end()); };
  auto quoted = [](const std::string& s) {
    std::string q = "\"";
    for (char c : s) if (c != '"') q += c;
    return q + "\"";
  };
  std::string path = url;
  std::string low;
  for (char c : path) low += char(std::tolower(static_cast<unsigned char>(c)));
  const bool isHttp = low.rfind("http://", 0) == 0 || low.rfind("https://", 0) == 0;
  if (!isHttp && low.rfind("file://", 0) == 0) {
    path = path.substr(7);
    if (path.size() > 2 && path[0] == '/' && path[2] == ':') path = path.substr(1);
    low = path;
    for (char& c : low) c = char(std::tolower(static_cast<unsigned char>(c)));
  }
  if (!isHttp && low.size() >= 4 && low.compare(low.size() - 4, 4, ".wav") == 0) {
    std::filesystem::path fp(wideOf(path));
    if (!fp.is_absolute()) fp = SpellGameDirectory() / fp;
    if (PlaySoundW(fp.c_str(), nullptr, SND_ASYNC | SND_FILENAME)) return;
  }
  mciSendStringA("stop gadvchat", nullptr, 0, nullptr);
  mciSendStringA("close gadvchat", nullptr, 0, nullptr);
  const std::string openCmd = "open " + quoted(path) + " type mpegvideo alias gadvchat";
  if (mciSendStringA(openCmd.c_str(), nullptr, 0, nullptr) == 0) {
    mciSendStringA("play gadvchat", nullptr, 0, nullptr);
    return;
  }
  ShellExecuteW(nullptr, L"open", wideOf(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}
// Open a web link in the default browser: strip surrounding punctuation the
// chat token may carry, and give bare domains a scheme.
void OpenAdvUrl(const std::string& raw) {
  std::string url = raw;
  while (!url.empty() && std::strchr(".,;:!?)]}\"'", url.back())) url.pop_back();
  while (!url.empty() && (url.front() == '"' || url.front() == '\'' || url.front() == '(' ||
                          url.front() == '[' || url.front() == '<'))
    url.erase(url.begin());
  if (url.empty()) return;
  // Only web links open from chat: block file://, UNC/local paths and
  // custom protocol handlers carried in other players' messages.
  if (url.rfind("\\\\", 0) == 0) return; // UNC path
  const std::size_t schemeEnd = url.find("://");
  if (schemeEnd != std::string::npos) {
    std::string scheme = url.substr(0, schemeEnd);
    for (auto& c : scheme) c = char(std::tolower(static_cast<unsigned char>(c)));
    if (scheme != "http" && scheme != "https") return;
  } else if (url.size() >= 2 && url[1] == ':' &&
             ((url[0] >= 'A' && url[0] <= 'Z') || (url[0] >= 'a' && url[0] <= 'z'))) {
    return; // drive-letter path (C:\...)
  } else {
    url = "http://" + url;
  }
  ShellExecuteW(nullptr, L"open", std::wstring(url.begin(), url.end()).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}
void AdvSendChatInput() {
  std::string text = advChatInput;
  while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) text.erase(text.begin());
  while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) text.pop_back();
  if (SsPromptTryConsume(text)) { advChatInput.clear(); advChatCursor = 0; return; }
  if (text.empty()) { advChatInput.clear(); advChatCursor = 0; return; }
  if (advChatHistory.empty() || advChatHistory.back() != text) advChatHistory.push_back(text);
  advChatHistIdx = -1;
  const std::string cmd = (text[0] == '/' || text[0] == '#') ? text : cfg.advInputChannel + " " + text;
  // SubmitHudCommand calls the original InterpretCmd directly, bypassing the
  // detour, so Gusto-only commands (/ct, /gusto, ...) must be handled here.
  bool handled = false;
  std::string hudReply;
  {
    std::string low = hud::LowerAscii(cmd);
    if (low.rfind("/ct", 0) == 0 && (low.size() == 3 || low[3] == ' ' || low[3] == '\t')) {
      HandleCrosstalkCommand(cmd.c_str(), hudReply);
      handled = true;
    } else if (low.rfind("/gusto version", 0) == 0 &&
               (low.size() == 14 || low[14] == ' ' || low[14] == '\t')) {
      // HandleHudCommand deliberately leaves /gusto version to the
      // InterpretCmd hook block; that block is bypassed from this input.
      hudReply = std::string("GUSTO ") + GUSTO_VERSION_STRING + " - Quarm/Titanium";
      handled = true;
    }
    else if (low.rfind("/tag", 0) == 0 &&
             (low.size() == 4 || low[4] == ' ' || low[4] == '\t')) {
      // The detour's /tag block is bypassed from this input; handle here.
      // Send callback routes wire/join messages through the original cmd.
      struct TagCtx { int unused = 0; } tagCtx;
      HandleTagCommand(std::string_view(cmd).substr(4), &tagCtx,
                       [](void*, const char* command) { SubmitHudCommand(command); },
                       hudReply);
      handled = true;
    } else if (low.rfind("/pipe", 0) == 0 &&
               (low.size() == 5 || low[5] == ' ' || low[5] == '\t')) {
      handled = HandlePipeCommand(cmd, hudReply); // detour path bypassed here
    }
  }
  if (!handled && HandleHudCommand(cmd, hudReply)) handled = true;
  if (handled) {
    if (!hudReply.empty()) InjectLocalChatLine(hudReply.c_str(), 273);
  } else {
    SubmitHudCommand(cmd.c_str());
  }
  if (cmd.rfind("/tell ", 0) == 0 || cmd.rfind("/t ", 0) == 0 || cmd.rfind("/te ", 0) == 0) {
    std::istringstream iss(cmd);
    std::string slash, name;
    iss >> slash >> name;
    if (!name.empty()) RecordOutgoingTell(name);
  }
  advChatInput.clear();
  advChatCursor = 0;
  advChatSelAll = false;
  advChatScroll = 0;
  advChatStick = true; // own send returns to the bottom and re-engages follow mode
}
void AdvInsertIntoChatInput(const std::string& text) { // panel/token click: queue text in the adv bar, focused, awaiting more typing
  if (advChatSelAll) { advChatInput.clear(); advChatCursor = 0; advChatSelAll = false; }
  if (advChatCursor > advChatInput.size()) advChatCursor = advChatInput.size();
  std::string ins = text;
  if (advChatCursor > 0 && advChatInput[advChatCursor - 1] != ' ' && advChatInput[advChatCursor - 1] != '\t')
    ins = " " + ins;
  advChatInput.insert(advChatCursor, ins);
  advChatCursor += ins.size();
  AdvSetFocus(true);
}
void* ZealWindowPtr(std::uintptr_t fieldVa); // fwd (defined below, anonymous namespace)
struct HudOccRect { float l, t, r, b; };
bool g_chatRaised = false; // Gusto Chat raised over native windows (click-to-front, Main Chat layer)
std::vector<std::pair<void*, HudOccRect>> HudNativeOccluderWindows() {
  std::vector<std::pair<void*, HudOccRect>> out;
  auto consider = [&](void* wnd) {
    if (!wnd) return;
    BYTE vis = 0;
    if (!Read(wnd, 0x50, vis) || !vis) return;
    BYTE mini = 0;
    Read(wnd, 0x52, mini);
    if (mini) return;
    int l = 0, tt = 0, r = 0, b = 0;
    Read(wnd, 0x30, l); Read(wnd, 0x34, tt); Read(wnd, 0x38, r); Read(wnd, 0x3c, b);
    if (r <= l || b <= tt) return;
    if (l < -10000 || tt < -10000 || r > 10000 || b > 10000) return;
    constexpr float kMargin = 10.f;
    out.push_back({wnd, {(float)l - kMargin, (float)tt - kMargin, (float)r + kMargin, (float)b + kMargin}});
  };
  for (std::uintptr_t va = 0x63d5d4; va <= 0x63d6b0; va += 4) consider(ZealWindowPtr(va));
  if (void* mgr = ZealWindowPtr(0x63d6b8))
    for (int i = 0; i < 0x11; ++i) {
      void* cw = nullptr;
      Read(mgr, std::size_t(4 + i * 4), cw);
      consider(cw);
    }
  for (void* w : g_idPoolWindows) consider(w);
  consider(g_idMouseoverWindow);
  if (void* cmgr = ZealWindowPtr(0x63d5d0)) {
    unsigned maxChat = 0;
    Read(cmgr, 0x80, maxChat);
    if (maxChat > 32) maxChat = 32;
    for (unsigned i = 0; i < maxChat; ++i) {
      void* cw = nullptr;
      Read(cmgr, std::size_t(i * 4), cw);
      consider(cw);
    }
  }
  if (void* mmgr = ZealWindowPtr(0x63d5cc)) {
    unsigned count = 0;
    Read(mmgr, 0x1128, count);
    if (count > 400) count = 400;
    for (unsigned i = 0; i < count; ++i) {
      void* mw = nullptr;
      Read(mmgr, std::size_t(0x128 + i * 4), mw);
      consider(mw);
    }
  }
  return out;
}
std::vector<HudOccRect> HudNativeOccluderRects() {
  std::vector<HudOccRect> out;
  for (const auto& pr : HudNativeOccluderWindows()) out.push_back(pr.second);
  return out;
}
bool HudPointInOccluders(float x, float y) {
  for (const auto& o : HudNativeOccluderRects())
    if (x >= o.l && x <= o.r && y >= o.t && y <= o.b) return true;
  return false;
}
// True when rect (screen space) overlaps any visible native UI window.
// World-pass bars write depth, so native UI sprites would otherwise
// depth-test behind them and bars would visually sit on top of windows;
 // culling the bar where a native window covers it keeps bars behind UI.
bool HudRectBlockedByNativeUI(const std::vector<HudOccRect>& occ, float l, float t, float r, float b) {
  for (const auto& o : occ)
    if (l < o.r && r > o.l && t < o.b && b > o.t) return true;
  return false;
}
bool OwnedPoint(float x, float y) {
  if (MapHit(x, y))
    return true;
  if ((fullMap || mapGesture.preview) && Inside(x, y, fullMapBounds))
    return true;
  if (menu && x >= menuX && x <= menuX + menuW && y >= menuY &&
      y <= menuY + menuH)
    return true;
  if (cfg.advChat && advChatBounds.w > 0 && Inside(x, y, advChatBounds) && !g_chatRaised &&
      HudPointInOccluders(x, y))
    return false; // native window over the chat area owns this point
  for (auto b : buttons)
    if (Inside(x, y, b))
      return true;
  for (const auto& h : bubbleLinkHits)
    if (Inside(x, y, h.rect))
      return true;
  for (const auto& h : bubbleSoundHits)
    if (Inside(x, y, h.rect))
      return true;
  for (const auto& h : bubbleScrollHits)
    if (Inside(x, y, h.rect))
      return true;
  if (cfg.advChat && advChatBounds.w > 0 && Inside(x, y, advChatBounds))
    return true;
  return false;
}
bool ExpandedMapSuppressesCursor() {
  // Expanded map out: no OS mouse cursor, unless the windowed frame is on
  // (drag/resize affordances) or the external map window is open.
  return (fullMap || mapGesture.preview) && !menu && !cfg.mapFrame && !ExternalMapWindow();
}
void PublishExternalMap(const PlayerSnapshot& player,bool force=false);
void OpenHudExternalMap() {
  flushNativeMouse=true; // Do not replay the opening click when game focus returns.
  const auto* state=GetClientState();PlayerSnapshot player;
  if (state && state->GetPlayerSnapshot(player) && player.positionValid && player.headingValid)
    PublishExternalMap(player,true);
  if (!OpenExternalMap()) lastError="External map window could not be opened";
}
void UpdateArrowSlider(float x) {
  cfg.arrowScale=hud::ArrowScaleFromSlider(x,arrowSliderBounds.x,arrowSliderBounds.w);
}
void PlayTellSound();
void PlayInviteSound();
std::string PaletteColorName(std::uint32_t color){
  const int index=BarColorIndex(color);
  if(index>=0)return barColorNames[index];
  const char* hex="0123456789ABCDEF";
  std::string name="#";
  for(int shift=20;shift>=0;shift-=4)name.push_back(hex[(color>>shift)&0xf]);
  return name;
}
void CyclePaletteColor(std::uint32_t& slot,int dir){
  // Bar palette first, then every Zeal default nameplate color not
  // already included, so cycling from a default lands on a neighbour
  // instead of jumping to an unrelated color.
  static constexpr std::uint32_t choices[]={
    0xff35d85b,0xff468dff,0xffffd45e,0xffffffff,0xffff8024,0xffff70c9,
    0xffb68bff,0xffff5555,0xff55ddd0,
    0xffff0000,0xffff8080,0xffff8000,0xffffff00,0xffffffa0,0xff90ee90,
    0xffe6c8ff,0xffa020f0,0xffffff80,0xff4080ff,
    0xffc78c46,0xfff58cba,0xff178019,0xff808080,0xff228b22,0xff20b2aa,
    0xffa0a0a0,0xff696969,0xff00ced1,0xff006400,0xff4169e1,0xffdc143c,
    0xffff00ff,0xff8b4513,0xffff4500,
    0xfff0f0f0,0xfff0f000,0xff0040f0,0xff00f0f0,0xff00f000,0xffff50b4};
  const int count=int(sizeof(choices)/sizeof(choices[0]));
  int idx=-1;
  for(int i=0;i<count;++i)if(choices[i]==slot){idx=i;break;}
  const int next=idx<0?(dir>0?0:count-1):(idx+dir+count)%count;
  slot=choices[next];
}
extern int tellSoundId;
extern int inviteSoundAssetId;
void CycleSoundSetting(std::string& setting,int& cache,int dir){
  int idx=hud::FindNotificationSound(setting); if(idx<0)idx=0;
  const int n=hud::NotificationSoundCount;
  idx=((idx+dir)%n+n)%n;
  setting=hud::kNotificationSounds[idx].label; cache=-1;
}
void CycleRingTexture(int dir);
void Action(int a) {
  auto names=GetNameplateOptions();
  auto tags=GetTagDisplayOptions();
  if(a>=6000 && a<7000){const int idx=a-6000;const auto& roster=RaidRoster();if(idx>=0&&idx<int(roster.size())){std::string cmd="/target "+roster[idx].name;SubmitHudCommand(cmd.c_str());}return;}

  if (a == 326) { advSoundOpen = !advSoundOpen; if (advSoundOpen) { advEmoteOpen = false; AdvReloadSounds(); advPanelScroll = 0; } else advSearchFocus = 0; return; }
  if (a == 327) { advEmoteOpen = !advEmoteOpen; if (advEmoteOpen) { advSoundOpen = false; AdvReloadEmotes(); advPanelScroll = 0; } else advSearchFocus = 0; return; }
  if (a >= 10000) { // sound panel items (moved out of the 400s: collided with Colors actions 500-595)
    const int idx = a - 10000;
    EnsureAdvSoundsLoaded();
    if (idx >= 0 && idx < int(advSoundFiles.size())) {
      std::string stem = advSoundFiles[idx]; // bare filename, e.g. bruh.mp3
      const size_t dot = stem.rfind('.');
      if (dot != std::string::npos) stem.resize(dot);
      AdvInsertIntoChatInput("snd:" + stem); // queue in chat bar; Enter sends
      PlayAdvSound((SpellGameDirectory() / L"gusto-sounds" / std::wstring(advSoundFiles[idx].begin(), advSoundFiles[idx].end())).string()); // preview
    }
    return;
  }
  if (a >= 8000 && a < 10000) {
    const int idx = a - 8000;
    EnsureAdvEmoteNames();
    if (idx >= 0 && idx < int(advEmoteNames.size()))
      AdvInsertIntoChatInput(":" + advEmoteNames[idx] + ":"); // queue in chat bar only
    return;
  }
  if (a >= 600 && a < 611) { // Channels popup row: join (unjoined) or toggle filter (joined)
    const int chanIdx = a - 600;
    const auto known = advKnownChannels.find(chanIdx);
    if (known != advKnownChannels.end()) {
      { Guard guard; cfg.advChannelMask ^= (1u << chanIdx); }
      Save();
    } else {
      const std::string nm = AdvChanDefaultName(chanIdx);
      if (!nm.empty()) SubmitHudCommand(("/join " + nm).c_str());
    }
    return;
  }
  if (a >= 800 && a < 809) {
    { Guard guard; cfg.advInputChannel = kAdvInputChans[a - 800].prefix; }
    advInputMenuOpen = false;
    Save();
    return;
  }
  if (a >= 811 && a <= 820) { // input-menu channel row: /1../10 send prefix
    { Guard guard; cfg.advInputChannel = "/" + std::to_string(a - 810); }
    advInputMenuOpen = false;
    Save();
    return;
  }
  if(a==140){menuPage=8;return;}
  if(a==141){menuPage=9;return;}
  if(a==142){menuPage=10;return;}
  if(a==143){menuPage=11;return;}
  if (a>=100 && a<108) { menuPage=a-100; return; }
  if(a==500||a==501){colorGroup=(colorGroup+(a==500?2:1))%3;return;}
  if(a==595){SetNameplatePalettes(hud::DefaultNameplatePalettes());Save();return;}
  if((a>=510&&a<=533)||(a>=540&&a<=571)||(a>=580&&a<=593)){
    auto pal=GetNameplatePalettes();
    std::uint32_t* slot=nullptr;
    if(a<=533)slot=&pal.status[(a-510)/2];
    else if(a<=571)slot=&pal.cls[(a-540)/2];
    else slot=&pal.con[(a-580)/2];
    CyclePaletteColor(*slot,(a%2==1)?1:-1);
    SetNameplatePalettes(pal);Save();return;
  }
  switch (a) {
  case 1:
    cfg.zoom = std::max(0, cfg.zoom - 1);
    break;
  case 2:
    cfg.zoom = std::min(4, cfg.zoom + 1);
    break;
  case 3:
    menu = !menu;
    break;
  case 4:
    cfg.minimap = !cfg.minimap;
    break;
  case 5:
    cfg.rotate = !cfg.rotate;
    break;
  case 6:
    cfg.autoZ = !cfg.autoZ;
    break;
  case 7:
    cfg.group = !cfg.group;
    break;
  case 37:
    cfg.raid = !cfg.raid;
    break;
  case 8:
    cfg.floating = !cfg.floating;
    break;
  case 9:
    cfg.melee = !cfg.melee;
    break;
  case 10:
    cfg.spells = !cfg.spells;
    break;
  case 11:
    cfg.self = !cfg.self;
    break;
  case 12:
    cfg.others = !cfg.others;
    break;
  case 13:
    cfg.camera = !cfg.camera;
    UpdateZoom();
    break;
  case 14:
    cfg.fov = std::max(10.f, cfg.fov - 5);
    break;
  case 15:
    cfg.fov = std::min(100.f, cfg.fov + 5);
    break;
  case 16:
    cfg.maxZoom = std::max(5.f, cfg.maxZoom - 10);
    UpdateZoom();
    break;
  case 17:
    cfg.maxZoom = std::min(200.f, cfg.maxZoom + 10);
    UpdateZoom();
    break;
  case 240: cfg.sensX=std::clamp(cfg.sensX-.05f,0.f,2.f); break;
  case 241: cfg.sensX=std::clamp(cfg.sensX+.05f,0.f,2.f); break;
  case 242: cfg.sensY=std::clamp(cfg.sensY-.05f,0.f,2.f); break;
  case 243: cfg.sensY=std::clamp(cfg.sensY+.05f,0.f,2.f); break;
  case 244: cfg.useOldSens=!cfg.useOldSens; break;
  case 245: cfg.camLock=!cfg.camLock; break;
  case 246: cfg.selfClickThru=!cfg.selfClickThru; break;
  case 247: cfg.playerClickThru=!cfg.playerClickThru; break;
  case 248: cfg.leftClickCon=!cfg.leftClickCon; break;
  case 249: cfg.dampenLev=!cfg.dampenLev; ZealSynchronizeLev(); break;
  case 250: cfg.toggleOverheadView=!cfg.toggleOverheadView; break;
  case 251: cfg.toggleZealView=!cfg.toggleZealView; break;
  case 252: cfg.toggleFree1View=!cfg.toggleFree1View; break;
  case 253: cfg.toggleFree2View=!cfg.toggleFree2View; break;
  case 18:
    cfg.above = std::min(1000, cfg.above + 10);
    break;
  case 19:
    cfg.above = std::max(1, cfg.above - 10);
    break;
  case 20:
    mapZone.clear();
    break;
  case 21:
    cfg.labels = !cfg.labels;
    break;
  case 22:
    cfg.bigHit = std::max(1, cfg.bigHit - 100);
    break;
  case 23:
    cfg.bigHit = std::min(100000000, cfg.bigHit + 100);
    break;
  case 24:
    cfg.smoothing = std::max(0.f, cfg.smoothing - .02f);
    break;
  case 25:
    cfg.smoothing = std::min(.5f, cfg.smoothing + .02f);
    break;
  case 26:
    cfg.below = std::max(1, cfg.below - 10);
    break;
  case 27:
    cfg.below = std::min(1000, cfg.below + 10);
    break;
  case 150: cfg.assistBar=!cfg.assistBar; break;
  case 151: cfg.raidBars=!cfg.raidBars; break;
  case 152: cfg.raidOptions.showAll=!cfg.raidOptions.showAll; break;
  case 153: cfg.raidOptions.byGroup=!cfg.raidOptions.byGroup; break;
  case 154: cfg.targetRing=!cfg.targetRing; break;
  case 155: cfg.targetRingSpin=!cfg.targetRingSpin; break;
  case 163: cfg.targetRingStyle=(cfg.targetRingStyle+4)%5;cfg.targetRingTexture.clear();break;
  case 164: cfg.targetRingStyle=(cfg.targetRingStyle+1)%5;cfg.targetRingTexture.clear();break;
  case 165: cfg.targetRingOuter=std::max(1.f,cfg.targetRingOuter-1);break;
  case 166: cfg.targetRingOuter=std::min(40.f,cfg.targetRingOuter+1);break;
  case 167: cfg.targetRingInner=std::max(.05f,cfg.targetRingInner-.05f);break;
  case 168: cfg.targetRingInner=std::min(.95f,cfg.targetRingInner+.05f);break;
  case 169: CycleRingTexture(-1);break;
  case 170: CycleRingTexture(1);break;
  case 171: CycleSoundSetting(cfg.tellSoundName,tellSoundId,-1);if(cfg.tellSound)PlayTellSound();break;
  case 172: CycleSoundSetting(cfg.tellSoundName,tellSoundId,1);if(cfg.tellSound)PlayTellSound();break;
  case 173: CycleSoundSetting(cfg.inviteSoundName,inviteSoundAssetId,-1);if(cfg.inviteSound)PlayInviteSound();break;
  case 174: CycleSoundSetting(cfg.inviteSoundName,inviteSoundAssetId,1);if(cfg.inviteSound)PlayInviteSound();break;
  case 175: cfg.inviteSound=!cfg.inviteSound;if(cfg.inviteSound)PlayInviteSound();break;
  case 176: cfg.autoConsent=!cfg.autoConsent;break;
  case 300: cfg.advChat=!cfg.advChat; if(cfg.advChat)advChatScroll=0; else { AdvSetFocus(false); AdvUpdateSuppress(false); if (advOtherChatHidden) { RestoreOtherChatWindow(); advOtherChatHidden=false; } } break;
  case 301: cfg.advChat=false; AdvSetFocus(false); if (advOtherChatHidden) { RestoreOtherChatWindow(); advOtherChatHidden=false; } break;
  case 302: advChatLines.clear(); break;
  case 303: advChatCollapsed=!advChatCollapsed; break;
  case 322: cfg.advChatOpacity=std::clamp(std::round((cfg.advChatOpacity-0.1f)*10.f)/10.f,0.2f,1.f); break;
  case 323: cfg.advChatOpacity=std::clamp(std::round((cfg.advChatOpacity+0.1f)*10.f)/10.f,0.2f,1.f); break;
  case 324: cfg.advChatEmoticonScale=std::clamp(cfg.advChatEmoticonScale-0.25f,0.25f,10.f); break;
  case 325: cfg.advChatEmoticonScale=std::clamp(cfg.advChatEmoticonScale+0.25f,0.25f,10.f); break;
  case 320: advChatScroll+=3; advChatStick=false; break;
  case 321: advChatScroll=std::max(0,advChatScroll-3); if(advChatScroll==0)advChatStick=true; break;
  case 310: case 311: case 312: case 313: case 314: case 315: case 316: case 317:
    cfg.advChatFilters^=(1u<<(a-310)); break;
  case 177: cfg.expRateShow=!cfg.expRateShow;break;
  case 183: cfg.floatSizeIdx=std::max(0,cfg.floatSizeIdx-1);break;
  case 184: cfg.floatSizeIdx=std::min(4,cfg.floatSizeIdx+1);break;
  case 270: cfg.recastTimers=!cfg.recastTimers; break;
  case 271: cfg.recastLeftAlign=!cfg.recastLeftAlign; break;
  case 272: cfg.buffClickThru=!cfg.buffClickThru; break;
  case 273: cfg.zealInput=!cfg.zealInput; break;
  case 185: cfg.buffTimers=!cfg.buffTimers;break;
  case 274: cfg.buffPanel=!cfg.buffPanel; break;
  case 276: { cfg.netstatVisible=!cfg.netstatVisible; const BYTE v=cfg.netstatVisible?1:0; if(const auto a=VA(0x7985ec,1))WriteProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(a),&v,1,nullptr); break; }
  case 277: {
    cfg.tooltipAllContainers=!cfg.tooltipAllContainers;
    const bool on=cfg.tooltipAllContainers;
    auto wp=[&](std::uintptr_t va,const BYTE* b){if(const auto a=VA(va,2))WriteProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(a),b,2,nullptr);};
    const BYTE nop2[2]={0x90,0x90},r1[2]={0x74,0x74},r2[2]={0x74,0x6F};
    wp(0x416d1d,on?nop2:r1);wp(0x416d22,on?nop2:r2);
    break;
  }
  case 275: {
    cfg.brownSkeletons=!cfg.brownSkeletons;
    const auto a=VA(0x49f297,1); // Zeal SetBrownSkeletons byte
    if(a){const BYTE v=cfg.brownSkeletons?0xEB:0x75;SIZE_T w=0;WriteProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(a),&v,1,&w);}
    break;
  }
  case 278: cfg.castAutoStand=!cfg.castAutoStand; break;
  case 279: cfg.spellBookAutoStand=!cfg.spellBookAutoStand; break;
  case 280: cfg.enhancedAutoRun=!cfg.enhancedAutoRun; break;
  case 281: cfg.autoFollowEnable=!cfg.autoFollowEnable; ZealSyncAutoFollow(false); break;
  case 186: cfg.tickBar=!cfg.tickBar;break;
  case 178: cfg.mapWindowed=!cfg.mapWindowed;break;
  case 179: cfg.mapFrame=!cfg.mapFrame;break;
  case 181: cfg.mapOpacity=std::max(.1f,cfg.mapOpacity-.05f);break;
  case 182: cfg.mapOpacity=std::min(1.f,cfg.mapOpacity+.05f);break;
  case 156: cfg.tellSound=!cfg.tellSound; if(cfg.tellSound)PlayTellSound(); break;
  case 157: cfg.chatTimestamps=std::max(0,cfg.chatTimestamps-1); break;
  case 158: cfg.chatTimestamps=std::min(3,cfg.chatTimestamps+1); break;
  case 159: cfg.triggers=!cfg.triggers; break;
  case 160: cfg.abbrevChat=(cfg.abbrevChat+2)%3; break;
  case 161: cfg.abbrevChat=(cfg.abbrevChat+1)%3; break;
  case 162: cfg.classChatColors=!cfg.classChatColors; break;
  case 216: cfg.chatBubblesPlayers=!cfg.chatBubblesPlayers; break;
  case 217: cfg.chatBubblesNpcs=!cfg.chatBubblesNpcs; break;
  case 220: cfg.bubbleScale=std::clamp(cfg.bubbleScale-.1f,.5f,2.5f); break;
  case 221: cfg.bubbleScale=std::clamp(cfg.bubbleScale+.1f,.5f,2.5f); break;
  case 222: cfg.bubbleColor=0xff000000u|bubbleColorChoices[(BubbleColorIndex(cfg.bubbleColor)+5)%6]; break;
  case 223: cfg.bubbleColor=0xff000000u|bubbleColorChoices[(BubbleColorIndex(cfg.bubbleColor)+1)%6]; break;
  case 224: cfg.bubbleFontColor=0xff000000u|bubbleFontColorChoices[(BubbleFontColorIndex(cfg.bubbleFontColor)+5)%6]; break;
  case 225: cfg.bubbleFontColor=0xff000000u|bubbleFontColorChoices[(BubbleFontColorIndex(cfg.bubbleFontColor)+1)%6]; break;
  case 226: cfg.emoticonScale=std::clamp(cfg.emoticonScale-.25f,.25f,4.f); break;
  case 227: cfg.emoticonScale=std::clamp(cfg.emoticonScale+.25f,.25f,4.f); break;
  case 860: cfg.zapCasts=!cfg.zapCasts; break;
  case 861: cfg.zapEmotes=!cfg.zapEmotes; break;
  case 862: cfg.zapDetrimental=!cfg.zapDetrimental; break;
  case 863: cfg.zapScale=std::clamp(cfg.zapScale-.1f,.5f,2.5f); break;
  case 864: cfg.zapScale=std::clamp(cfg.zapScale+.1f,.5f,2.5f); break;
  case 218: cfg.bubbleDistance=std::clamp(cfg.bubbleDistance-10.f,20.f,300.f); break;
  case 219: cfg.bubbleDistance=std::clamp(cfg.bubbleDistance+10.f,20.f,300.f); break;
  case 284: AdvCycleSkin(-1); break;
  case 285: AdvCycleSkin(1); break;
  case 286: HelmToggleShow(); break;
  case 330: CsCycleZone(-1); break;
  case 331: CsCycleZone(1); break;
  case 287: { bool v=false; {Guard guard; cfg.altTransportCats=!cfg.altTransportCats; v=cfg.altTransportCats;} Save(); SsMarkSpellsDirty(); SsPrint(std::string("Alternate transport spell categories ")+(v?"on.":"off.")); break; }
  case 288: { int v=0; {Guard guard; cfg.lockToggleBagSlot=(cfg.lockToggleBagSlot+1)%9; v=cfg.lockToggleBagSlot;} Save(); SsPrint("locktogglebagslot set to "+std::to_string(v)); break; }
  case 289: { bool v=false; {Guard guard; cfg.mouseoverTooltips=!cfg.mouseoverTooltips; v=cfg.mouseoverTooltips;} Save(); MoSetMouseoverEnabled(v); SsPrint(std::string("Mouseover tooltips: ")+(v?"ON":"OFF")); break; }
  case 290: { Guard guard; cfg.enhancedSpellInfo=!cfg.enhancedSpellInfo; Save(); break; }
  case 291: { bool v=false; {Guard guard; cfg.showSpellId=!cfg.showSpellId; v=cfg.showSpellId;} Save(); SsPrint(std::string("Spell ID in spell info: ")+(v?"on":"off")); break; }
  case 292: { Guard guard; cfg.mouseoverSmartScroll=!cfg.mouseoverSmartScroll; Save(); break; }
  case 340: SeCycleBard(-1); break;
  case 341: SeCycleBard(1); break;
  case 342: SeToggleClassic(); break;
  case 343: SeCycleBuff(-1); break;
  case 344: SeCycleBuff(1); break;
  case 345: SeCycleHeal(-1); break;
  case 346: SeCycleHeal(1); break;
  case 347: SeToggleDisableSprites(); break;
  case 348: AfSetAutoFire(!AfEnabled(), true); break;
  case 349: BdCycleBag(-1); break;
  case 350: BdCycleBag(1); break;
  case 351: GvToggleGive(); break;
  case 352: GvToggleLogTrade(); break;
  case 353: { Guard guard; cfg.rightClickEquip=!cfg.rightClickEquip; } break;
  case 354: { Guard guard; cfg.clickFromInventory=!cfg.clickFromInventory; } break;
  case 355: { Guard guard; cfg.useAltForClicky=!cfg.useAltForClicky; } break;
  case 356: { Guard guard; cfg.addGroupColors=!cfg.addGroupColors; } GrpHandleColors(false); break;
  case 357: { Guard guard; cfg.hideFakeSlots=!cfg.hideFakeSlots; } HfsUpdateVisibility(); break;
  case 358: { Guard guard; cfg.classicMusic=!cfg.classicMusic; } break;
  case 359: { Guard guard; cfg.classicClasses=!cfg.classicClasses; } CcApplyByte(); break;
  case 373: { Guard guard; cfg.showCursorUiHidden=!cfg.showCursorUiHidden; } break;
  case 360: { Guard guard; cfg.exportOnCamp=!cfg.exportOnCamp; } break;
  case 361: { Guard guard; cfg.popFlagsHide=!cfg.popFlagsHide; } break;
  case 362: { Guard guard; cfg.popFlagsOnCamp=!cfg.popFlagsOnCamp; } break;
  case 364: { Guard guard; cfg.exportFormat=0; } break;
  case 365: { Guard guard; cfg.exportFormat=1; } break;
  case 366: { Guard guard; cfg.suppressMissedNotes=!cfg.suppressMissedNotes; } break;
  case 367: { Guard guard; cfg.suppressOtherFizzles=!cfg.suppressOtherFizzles; } break;
  case 368: { Guard guard; cfg.suppressOtherPets=!cfg.suppressOtherPets; } break;
  case 369: { Guard guard; cfg.suppressLifeTapFeeling=!cfg.suppressLifeTapFeeling; } CfApplyLifetapFilter(); break;
  case 370: { Guard guard; cfg.nameplateExtended=!cfg.nameplateExtended; } break;
  case 371: { int v=0; {Guard guard; v=std::clamp(cfg.raidShownames-1,0,7);} SnSetRaidShownames(v); break; }
  case 372: { int v=0; {Guard guard; v=std::clamp(cfg.raidShownames+1,0,7);} SnSetRaidShownames(v); break; }
  case 229: cfg.mainChatFiltersOff=!cfg.mainChatFiltersOff; break; // per-tab suppression in ChatHook
  case 230: cfg.crosstalk=!cfg.crosstalk; if(!cfg.crosstalk){CrosstalkStop();g_xtWorkerActive=false;g_xtWorkerKey.clear();} break;
  case 41: cfg.healing=!cfg.healing; break;

  case 43: cfg.pets=!cfg.pets; break;
  case 44: cfg.hpBars=!cfg.hpBars; break;
  case 45: cfg.manaBars=!cfg.manaBars; break;
  case 46: cfg.staminaBars=!cfg.staminaBars; break;
  case 47: cfg.barPlayers=!cfg.barPlayers; break;
  case 48: cfg.barNpcs=!cfg.barNpcs; break;
  case 49: cfg.barPets=!cfg.barPets; break;
  case 50: cfg.barSelf=!cfg.barSelf; break;
  case 51: cfg.barsTargetOnly=!cfg.barsTargetOnly; break;
  // Fine steps at the short end so melee-only ranges (10 units) are reachable.
  case 52: cfg.barRange=std::max(10.f,cfg.barRange-(cfg.barRange<=60?5:25)); break;
  case 53: cfg.barRange=std::min(1000.f,cfg.barRange+(cfg.barRange<60?5:25)); break;
  case 54: names.conColors=!names.conColors; break;
  case 55: names.pinkTarget=!names.pinkTarget; break;
  case 56: names.brackets=!names.brackets; break;
  case 57: names.attackFlash=!names.attackFlash; break;
  case 254: names.targetBlink=!names.targetBlink; break;
  case 255: names.targetBlinkAttackOnly=!names.targetBlinkAttackOnly; break;
  case 58: names.flashChangesPerSecond=std::max(1.f,names.flashChangesPerSecond-.5f); break;
  case 59: names.flashChangesPerSecond=std::min(16.f,names.flashChangesPerSecond+.5f); break;
  case 187: names.playerStatusColors=!names.playerStatusColors; break;
  case 188: names.playerClassColors=!names.playerClassColors; break;
  case 60: tags.enabled=!tags.enabled; break;
  case 61: tags.models=!tags.models; break;
  case 62: tags.text=!tags.text; break;
  case 63: tags.defaultArrow=!tags.defaultArrow; break;
  case 64: tags.filter=!tags.filter; break;
  case 65: tags.suppress=!tags.suppress; break;
  case 66: tags.prettyprint=!tags.prettyprint; break;
  case 67: RequestClearTags(); break;
  case 68: cfg.scale=std::max(.5f,cfg.scale-.1f); break;
  case 69: cfg.scale=std::min(3.f,cfg.scale+.1f); break;
  case 76:cfg.life.npc=!cfg.life.npc;break;
  case 77:cfg.life.player=!cfg.life.player;break;
  case 78:cfg.life.feign=!cfg.life.feign;break;
  case 79:cfg.life.laugh=!cfg.life.laugh;break;
  case 80:cfg.life.duration=std::max(4.f,cfg.life.duration-1);break;
  case 81:cfg.life.duration=std::min(20.f,cfg.life.duration+1);break;
  case 82:cfg.life.rise=std::max(.25f,cfg.life.rise-.1f);break;
  case 83:cfg.life.rise=std::min(3.f,cfg.life.rise+.1f);break;
  case 84:cfg.life.npcScale=std::max(.5f,cfg.life.npcScale-.1f);break;
  case 85:cfg.life.npcScale=std::min(4.f,cfg.life.npcScale+.1f);break;
  case 86:cfg.life.playerScale=std::max(1.f,cfg.life.playerScale-.1f);break;
  case 87:cfg.life.playerScale=std::min(6.f,cfg.life.playerScale+.1f);break;
  case 88:cfg.life.jesterScale=std::max(.5f,cfg.life.jesterScale-.1f);break;
  case 89:cfg.life.jesterScale=std::min(5.f,cfg.life.jesterScale+.1f);break;
  case 92:case 93:cfg.life.npcColor=ghostPalette[(GhostColorIndex(cfg.life.npcColor)+(a==92?7:1))%8];break;
  case 94:case 95:cfg.life.playerColor=ghostPalette[(GhostColorIndex(cfg.life.playerColor)+(a==94?7:1))%8];break;
  case 130:case 131:case 132:case 133:case 134:{
    auto options=GetPipeOptions();if(a==130)options.enabled=!options.enabled;if(a==131)options.verbose=!options.verbose;if(a==134)options.zealAlias=!options.zealAlias;
    if(a==132 || a==133)options.delay=std::clamp(options.delay+(a==132?-25:25),25,5000);
    SetPipeOptions(options);break;
  }
  case 210:case 211:barEdit=(barEdit+(a==210?3:1))%4;break;
  case 213:case 214:cfg.npcHpColor=barColors[(std::max(0,BarColorIndex(cfg.npcHpColor))+(a==213?8:1))%9];break;
  case 212:cfg.barRpg=!cfg.barRpg;break;
  case 215:break; // player bars always Under UI now (see DrawOverheadBars)
  case 200:case 201:cfg.barWidths[barEdit]=std::clamp(cfg.barWidths[barEdit]+(a==200?-4.f:4.f),24.f,160.f);break;
  case 202:case 203:cfg.barHeights[barEdit]=std::clamp(cfg.barHeights[barEdit]+(a==202?-1.f:1.f),2.f,16.f);break;
  case 204:case 205:case 206:case 207:case 208:case 209:{
    auto& color=a<206?cfg.hpColor:a<208?cfg.manaColor:cfg.staminaColor;
    color=barColors[(std::max(0,BarColorIndex(color))+(a%2==0?8:1))%9];break;
  }
  case 90:cfg.life.range=std::max(25.f,cfg.life.range-25);break;
  case 91:cfg.life.range=std::min(1000.f,cfg.life.range+25);break;
  case 70: fullMap=!fullMap; cfg.mapExpanded=fullMap; break;
  case 74: OpenHudExternalMap(); break;
  case 73: cfg.petOwnerNames=!cfg.petOwnerNames; SetNativePetOwnerNames(cfg.petOwnerNames); break;
  case 71: case 72: {
    int type=0; const auto address=VA(0xd1fd9c);
    if (address && Read(reinterpret_cast<void*>(address),0,type)) {
      type=(std::clamp(type,0,4)+(a==71?4:1))%5;
      SIZE_T written; WriteProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(address),&type,4,&written);
    }
    break;
  }
  case 40:
    fullMap = false;
    cfg.mapExpanded = false;
    break;
  default:
    if (a >= 30 && a < 34)
      cfg.layers ^= 1 << (a - 30);
    break;
  }
  if ((a>=54 && a<=59)||a>=187&&a<=188||a==254||a==255) SetNameplateOptions(names);
  if (a>=60 && a<=66) SetTagDisplayOptions(tags);
  Save();
}
void CancelHudInput(UINT message) {
  // Losing mouse capture is independent of keyboard focus. EQ can transfer
  // capture during ordinary play without releasing a held movement key.
  if (advDragging || advResizing) Save();
  advDragging = advResizing = false; advScrollDragging = false; AdvSetFocus(false);
  if (arrowSliding) {arrowSliding=false;Save();}
  if (raidDragging) {raidDragging=false;Save();}
  if (expDragging) {expDragging=false;Save();}
  mapGesture.Cancel();
  dragging = ownedLeft = ownedRight = false;
}
void ReleaseRingTextures();
// Persist the windowed size to eqclient.ini [Gusto] so manual resizes
// (adopted by the Alt+Enter desired-mode enforcement below) become
// the next windowed toggle size. Fullscreen size stays primary-screen.
static int g_desiredWindowed = -1; // -1 unknown, 0 fullscreen, 1 windowed (Alt+Enter)
void SaveVideoModeSize(int clientW, int clientH) {
  const std::filesystem::path iniPath = SpellGameDirectory() / L"eqclient.ini";
  WritePrivateProfileStringW(L"VideoMode", L"Width", std::to_wstring(clientW).c_str(), iniPath.c_str());
  WritePrivateProfileStringW(L"VideoMode", L"Height", std::to_wstring(clientH).c_str(), iniPath.c_str());
}
// Point EQ res globals + EQW's cached expected size at a target
// client/outer size. EQW's handler only reapplies geometry on byte
// CHANGE, and its proc syncs the byte from rect-vs-cache mismatches;
// with a stale 1920 cache every windowed resize flipped byte=1 and
// snapped back to fullscreen (2026-12-24). Cache layout in eqw.dll:
// +0x1414c = width, +0x14148 = height (from its apply function).
void WriteEqSizeGlobals(int outerW, int outerH, int clientW, int clientH) {
  if (const auto a = VA(0x798564, 4)) *reinterpret_cast<int*>(a) = clientW;
  if (const auto a = VA(0x798568, 4)) *reinterpret_cast<int*>(a) = clientH;
  if (HMODULE eqw = GetModuleHandleA("eqw.dll")) {
    *reinterpret_cast<int*>((BYTE*)eqw + 0x1414c) = outerW;
    *reinterpret_cast<int*>((BYTE*)eqw + 0x14148) = outerH;
  }
}
LRESULT CALLBACK HudWndProc(HWND hwnd, UINT message, WPARAM wp, LPARAM lp) {
  // EQ resets its D3D device on window resize/fullscreen toggles, and
  // native D3D9 refuses Reset while Gusto holds the atlas texture or the
  // cached state block (DXVK tolerates both, native drivers do not).
  // Release them before EQ's own handler processes the change. Alt+Enter
  // arrives here first because we are the outermost subclass.
  // Quarm: deliberately no pre-reset releases here (RoF2 releases the atlas,
  // state block and ring textures on WINDOWPOSCHANGING/Alt+Enter). On this
  // DXVK wrapper those releases during the mode change crash the client;
  // held MANAGED resources survive Reset fine.
  // Desired-mode rect enforcement (Alt+Enter branch below): while
  // windowed is desired, forward WM_WINDOWPOSCHANGING down the chain
  // first (EQW/EQ rewrite fullscreen rects there -- including delayed
  // reassertion after device resets), then overwrite the shared
  // WINDOWPOS fields if they forced the fullscreen rect: the system
  // applies the struct as left by the outermost proc, so ours wins.
  // User drags to other rects pass through and are adopted as the new
  // desired rect on WINDOWPOSCHANGED. Popup style sneaking back is
  // re-asserted to overlapped there (throttled, capped).
  static int wposX = 0, wposY = 0, wposCx = 0, wposCy = 0;
  static ULONGLONG lastReassertTick = 0;
  static int reassertCount = 0;
  // Manual drag resizes while windowed: adopt the new client size into
  // res+cache globals, persist it as [VideoMode], and reset the device
  // via EQW's recovery message so the scene rescales. No geometry
  // enforcement here -- EQW owns window geometry in its native model.
  if (message == WM_WINDOWPOSCHANGED && g_desiredWindowed == 1) {
    const LRESULT r = previousWndProc
        ? CallWindowProcW(previousWndProc, hwnd, message, wp, lp)
        : DefWindowProcW(hwnd, message, wp, lp);
    const LONG_PTR styleNow = GetWindowLongPtrW(hwnd, GWL_STYLE);
    RECT wr{};
    if ((styleNow & WS_CAPTION) && GetWindowRect(hwnd, &wr)) {
      const int swH = GetSystemMetrics(SM_CXSCREEN), shH = GetSystemMetrics(SM_CYSCREEN);
      const bool fsRect = (wr.right - wr.left) >= swH - 16 && (wr.bottom - wr.top) >= shH - 16;
      if (!fsRect) {
        static ULONGLONG lastWinSaveTick = 0;
        static int lastSavedW = 0, lastSavedH = 0;
        RECT crNow{};
        GetClientRect(hwnd, &crNow);
        const int cw = crNow.right - crNow.left, ch = crNow.bottom - crNow.top;
        const ULONGLONG nowTick2 = GetTickCount64();
        const int dw = cw > lastSavedW ? cw - lastSavedW : lastSavedW - cw;
        const int dh = ch > lastSavedH ? ch - lastSavedH : lastSavedH - ch;
        if ((dw >= 4 || dh >= 4) && nowTick2 - lastWinSaveTick >= 400) {
          lastWinSaveTick = nowTick2; lastSavedW = cw; lastSavedH = ch;
          SaveVideoModeSize(cw, ch);
          WriteEqSizeGlobals(wr.right - wr.left, wr.bottom - wr.top, cw, ch);
          SendMessageW(hwnd, WM_USER, 0, 0);
          SendMessageW(hwnd, 0x4645, 0x4645, 0);
        }
      }
    }
    return r;
  }
  if (message == WM_NCDESTROY) {
    auto previous = previousWndProc;
    window = nullptr;
    previousWndProc = nullptr;
    return previous ? CallWindowProcW(previous, hwnd, message, wp, lp)
                    : DefWindowProcW(hwnd, message, wp, lp);
  }
  // Alt+Enter: EQW's native toggle is inert in this config (both
  // FullScreenMode ini states; its windowed geometry is also the same
  // 1920x1080 rect). With FullScreenMode=FALSE EQW does not enforce
  // geometry, so toggle directly here: WS_CAPTION selects direction,
  // swap WS_POPUP<->WS_OVERLAPPEDWINDOW and SetWindowPos to screen
  // metrics or a centered 800x600. Consume the keystroke. (Calls into
  // EQW's SetEnableFullScreen export tested 2026-12-24: handler only
  // records its byte while management is disabled.)
  // Bit 30 of lParam = previous key state: ignore autorepeat downs
  // (holding Alt+Enter strobed the toggle at repeat rate, 2026-12-24).
  if (InGame() && (message == WM_SYSKEYDOWN ||
       (message == WM_KEYDOWN && (GetAsyncKeyState(VK_MENU) & 0x8000))) && wp == VK_RETURN &&
      !(lp & (1u << 30))) {
    // EQW/EQ rewrite the rect to fullscreen during WM_WINDOWPOSCHANGING,
    // undoing bare SetWindowPos resizes (2026-12-24). Arm the
    // WINDOWPOSCHANGING fix above, apply style here, and let the
    // handler force our rect after the chain has had its say.
    const LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
    const bool fullscreenStyle = (style & WS_CAPTION) == 0;
    // Direction from tracked desired state, not live style: during a
    // transition the style is popup while we are heading windowed, and
    // style-based direction toggled back to fullscreen (desync:
    // g_desiredWindowed stuck 1 with fullscreen rect vars, 2026-12-24).
    static ULONGLONG lastToggleTick = 0;
    const ULONGLONG nowTickT = GetTickCount64();
    if (nowTickT - lastToggleTick < 600) return TRUE; // mid-transition press: ignore
    lastToggleTick = nowTickT;
    const bool toWindowed = g_desiredWindowed == 1 ? false
        : g_desiredWindowed == 0 ? true
        : fullscreenStyle;
    const int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    // Sync EQW's enable byte first (its WM_USER handler, synchronous
    // via SendMessage): EQW enforces that byte on WINDOWPOSCHANGING
    // and only handles WM_SIZE device resets in windowed state, so
    // without this the resize snaps back / never scales natively.
    g_desiredWindowed = toWindowed ? 1 : 0;
    // EQW-native toggle: point res+cache globals at the target, then
    // let EQW's WM_USER handler apply style/rect/device-reset
    // coherently. Windowed size = [VideoMode] (EQ res, persisted on
    // manual drags); fullscreen = primary screen. No manual geometry
    // and no enforcement handlers: fighting EQW's apply desynced
    // backbuffer vs window (double-render/snap-back, 2026-12-24).
    int cliW = sw, cliH = sh;
    int outerW = sw, outerH = sh;
    if (toWindowed) {
      const std::filesystem::path iniPath = SpellGameDirectory() / L"eqclient.ini";
      cliW = GetPrivateProfileIntW(L"VideoMode", L"Width", 800, iniPath.c_str());
      cliH = GetPrivateProfileIntW(L"VideoMode", L"Height", 600, iniPath.c_str());
      cliW = std::clamp(cliW, 640, sw);
      cliH = std::clamp(cliH, 480, sh);
      RECT adj{0, 0, cliW, cliH};
      if (AdjustWindowRectEx(&adj, WS_OVERLAPPEDWINDOW | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, FALSE, 0)) {
        outerW = adj.right - adj.left;
        outerH = adj.bottom - adj.top;
      } else { outerW = cliW; outerH = cliH; }
    }
    WriteEqSizeGlobals(outerW, outerH, cliW, cliH);
    SendMessageW(hwnd, WM_USER, toWindowed ? 0 : 1, 0);
    return TRUE;
  }
  bool consumed = false, arrowCursor = false;
  int capture = 0;
  if (InGame()) {
    Guard guard;
    POINT p{};
    // Only mouse/cursor/wheel messages need the cursor position;
    // keyboard and focus messages skip two user32 calls per message.
    const bool needsPoint =
        message == WM_MOUSEMOVE || message == WM_MOUSEWHEEL ||
        message == WM_SETCURSOR || message == WM_LBUTTONDOWN ||
        message == WM_LBUTTONUP || message == WM_LBUTTONDBLCLK ||
        message == WM_RBUTTONDOWN || message == WM_RBUTTONUP ||
        message == WM_RBUTTONDBLCLK || message == WM_MBUTTONDOWN ||
        message == WM_MBUTTONUP || message == WM_MBUTTONDBLCLK;
    if (needsPoint) {
      CurrentHudMousePoint(p);
      mouse = p;
    }
    float x = needsPoint ? float(p.x) : 0, y = needsPoint ? float(p.y) : 0;
    // Clicking anywhere outside the adv window (native chat, other UI)
    // releases adv focus so key suppression cannot outlive the adv box.
    if (message == WM_LBUTTONDOWN && advChatFocus && cfg.advChat &&
        advChatBounds.w > 0 && !Inside(x, y, advChatBounds))
      AdvSetFocus(false);
    // Gusto Chat z-order follows Main Chat: clicking Main Chat or the (visible
    // part of) Gusto Chat raises it over native windows; clicking another
    // native window lowers it behind them again.
    bool occludedClick = false;
    if (message == WM_LBUTTONDOWN && cfg.advChat && advChatBounds.w > 0) {
      const bool inChat = Inside(x, y, advChatBounds);
      bool inMain = false;
      if (void* mgr = ZealWindowPtr(0x63d5d0)) {
        void* mc = nullptr;
        Read(mgr, 0, mc);
        if (mc) {
          int l = 0, tt = 0, r = 0, b = 0;
          Read(mc, 0x30, l); Read(mc, 0x34, tt); Read(mc, 0x38, r); Read(mc, 0x3c, b);
          inMain = x >= l && x <= r && y >= tt && y <= b;
        }
      }
      bool inOcc = false;
      if (!inMain && (inChat || g_chatRaised)) inOcc = HudPointInOccluders(x, y);
      if (inMain || (inChat && (!inOcc || g_chatRaised)))
        g_chatRaised = true;
      else if (inOcc)
        g_chatRaised = false;
      occludedClick = !g_chatRaised && inChat && inOcc;
    }
    // Consume WM_SETCURSOR over the whole screen while the settings menu
    // or expanded map is open, matching the overlay osCursor condition:
    // unconsumed, the game's handler blanks the cursor on every move
    // event outside the menu rect (arrow vanishes there, 2026-12-24).
    if (message == WM_SETCURSOR && LOWORD(lp)==HTCLIENT && (menu || fullMap || OwnedPoint(x,y)) && !ExpandedMapSuppressesCursor()) {
      arrowCursor=true;
      consumed=true;
    } else if (message == WM_MOUSEWHEEL) {
      if (OwnedPoint(x, y)) {
        wheelMessageTick = GetTickCount64();
        const int delta = GET_WHEEL_DELTA_WPARAM(wp);
        bool scrolled = false;
        if (delta) {
          if (cfg.advChat && advChatBounds.w > 0 && Inside(x, y, advChatBounds)) {
            if (advSoundOpen || advEmoteOpen) {
              advPanelScroll = std::clamp(advPanelScroll + (delta > 0 ? -3 : 3), 0, 100000); // inverted: wheel up = toward top
            } else {
              advChatScroll = std::clamp(advChatScroll + (delta > 0 ? 3 : -3), 0, 1000000);
              if (delta > 0) advChatStick = false;
              if (advChatScroll == 0) advChatStick = true;
            }
            scrolled = true;
          }
          for (const auto& hit : bubbleScrollHits) {
            if (!Inside(x, y, hit.rect)) continue;
            for (auto& b : chatBubbles) {
              if (b.speakerKey != hit.speakerKey || b.targetId != hit.targetId) continue;
              const int total = int(WrapBubbleSegments(b.segs, cfg.scale * cfg.bubbleScale, 0).size());
              const int maxScroll = std::max(0, total - 5);
              b.scroll = std::clamp(b.scroll + (delta > 0 ? -1 : 1), 0, maxScroll);
              scrolled = true;
              break;
            }
            if (scrolled) break;
          }
        }
        if (!scrolled && delta && (MapHit(x, y) ||
                      ((fullMap || mapGesture.preview) && Inside(x, y, fullMapBounds)))) {
          cfg.zoom = std::clamp(cfg.zoom + (delta > 0 ? -1 : 1), 0, 4);
          Save();
        }
        consumed = true;
      }
    } else if (cfg.advChat && (message == WM_LBUTTONDOWN || message == WM_LBUTTONDBLCLK || message == WM_LBUTTONUP) &&
               IconLinkClick(x, y, message)) {
      consumed = true; // ItemDisplay icon: link queued into Gusto input, native insert suppressed
    } else if ((message == WM_LBUTTONDOWN || message == WM_LBUTTONDBLCLK) && OwnedPoint(x, y)) {
      ownedLeft = true;
      if (advChanPopupOpen && !Inside(x, y, advChanPopupRect)) advChanPopupOpen = false;
      if (advInputMenuOpen && !Inside(x, y, advInputMenuRect)) advInputMenuOpen = false;
      blockLeftUntil = GetTickCount64() + 250;
      consumed = true;
      bool popupHandled = false;
      if ((advChanPopupOpen && Inside(x, y, advChanPopupRect)) ||
          (advInputMenuOpen && Inside(x, y, advInputMenuRect))) {
        // Popup rows draw over the chat log; handle them here so the click
        // cannot fall through to a dialog/timestamp/item hit underneath.
        popupHandled = true;
        for (auto b : buttons)
          if (Inside(x, y, b) && ((b.action >= 600 && b.action < 611) || (b.action >= 800 && b.action < 821))) {
            Action(b.action);
            break;
          }
      }
      if ((advSoundOpen || advEmoteOpen) && Inside(x, y, advSearchRect)) {
        advSearchFocus = advSoundOpen ? 1 : 2;
        popupHandled = true; // reuse gate: skip log-hit processing below
        if (advChatFocus) AdvSetFocus(false);
      } else if (advSearchFocus && !Inside(x, y, advSearchRect)) {
        advSearchFocus = 0;
      }
      bool button = popupHandled;
      if (!popupHandled) {
      for (const auto& hit : advHits) {
        if (!Inside(x, y, hit.rect)) continue;
        if (hit.kind == 1) {
          if (hit.stml && AdvIsUrlToken(hit.body)) {
            OpenAdvUrl(hit.body); // STML web link: open in the browser, not as an item link
          } else {
            std::string linkLine;
            if (hit.stml) linkLine = "<a href=\"" + hit.body + "\">" + hit.display + "</a>";
            else linkLine = std::string(1, '\x12') + hit.body + hit.display + '\x12';
            // Copy the item tag for pasting into native chat; do not post it
            // into the native window. Open the pqdi item page by numeric id.
            if (OpenClipboard(nullptr)) {
              EmptyClipboard();
              if (HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, linkLine.size() + 1)) {
                if (void* p = GlobalLock(h)) {
                  std::memcpy(p, linkLine.c_str(), linkLine.size() + 1);
                  GlobalUnlock(h);
                  SetClipboardData(CF_TEXT, h);
                } else GlobalFree(h);
              }
              CloseClipboard();
            }
            const auto info = hud::DecodeDialogLinkBody(hit.body);
            if (info.valid && info.itemId)
              OpenAdvUrl("https://www.pqdi.cc/item/" + std::to_string(info.itemId));
          }
        } else if (hit.kind == 2) {
          SubmitHudCommand(("/say " + hit.body).c_str());
        } else if (hit.kind == 3) {
          OpenAdvUrl(hit.body); // plain URL token: open in the default browser
        } else if (hit.kind == 4) {
          std::string snd = hit.body;
          if (snd.rfind("http", 0) == 0 || snd.rfind("www.", 0) == 0) {
            PlayAdvSound(snd);
          } else {
            const std::string file = AdvResolveSoundToken(snd);
            if (!file.empty())
              snd = (SpellGameDirectory() / L"gusto-sounds" / std::wstring(file.begin(), file.end())).string();
            else if (snd.find('/') == std::string::npos && snd.find('\\') == std::string::npos)
              snd = (SpellGameDirectory() / L"gusto-sounds" / std::wstring(snd.begin(), snd.end())).string();
            PlayAdvSound(snd);
          }
        }
        button = true;
        break;
      }
      for (const auto& hit : bubbleSoundHits) {
        if (Inside(x, y, hit.rect)) {
          const std::string snd = (SpellGameDirectory() / L"gusto-sounds" /
                                   std::wstring(hit.file.begin(), hit.file.end())).string();
          PlayAdvSound(snd);
          button = true;
          break;
        }
      }
      for (const auto& hit : bubbleLinkHits) {
        if (Inside(x, y, hit.rect)) {
          if (hit.url) {
            OpenAdvUrl(hit.body);
          } else if (hit.dialog) {
            SubmitHudCommand(("/say " + hit.body).c_str());
          } else {
            std::string linkLine;
            if (hit.stml) linkLine = "<a href=\"" + hit.body + "\">" + hit.display + "</a>";
            else linkLine = std::string(1, '\x12') + hit.body + hit.display + '\x12';
            InjectLocalChatLine(linkLine.c_str(), lastSayChatColor ? lastSayChatColor : 258);
          }
          button = true;
          break;
        }
      }
      } // !popupHandled (advHits / bubble sound+link hits)
      if (!button) {
        for (const auto& hit : bubbleScrollHits) {
          if (!Inside(x, y, hit.rect)) continue;
          const ChatBubble* bb = nullptr;
          for (const auto& b : chatBubbles)
            if (b.speakerKey == hit.speakerKey && b.targetId == hit.targetId) { bb = &b; break; }
          const hud::ChatBubbleSegment* firstDialog = nullptr;
          if (bb) for (const auto& sg : bb->segs) if (sg.dialog) { firstDialog = &sg; break; }
          if (bb && !bb->cloud && firstDialog) {
            SubmitHudCommand(("/say " + firstDialog->body).c_str());
            button = true;
            break;
          }
          if (bb && !bb->cloud) {
            for (const auto& e : hudSpawns) {
              if (e.id != bb->targetId || e.type == 0) continue;
              SubmitHudCommand(("/target " + std::string(e.name)).c_str());
              SubmitHudCommand("/hail");
              button = true;
              break;
            }
          }
          if (button) break;
        }
      }
      if (!button && !occludedClick && cfg.advChat && advChatBounds.w > 0 && Inside(x, y, advChatBounds)) {
        // Resize grip first: it overlaps the input box's bottom-right corner.
        if (Inside(x, y, advResizeRect)) {
          advResizing = true; advResizeStartX = x; advResizeStartY = y;
          advResizeStartW = cfg.advChatW; advResizeStartH = cfg.advChatH; button = true;
        } else if (Inside(x, y, advScrollTrack) && advScrollTrack.w > 0) {
          if (Inside(x, y, advScrollThumb)) { advScrollDragging = true; advScrollGrabDy = y - advScrollThumb.y; }
          else { // track click: page toward the click
            const int step = std::max(1, advScrollPageRows);
            if (advScrollPanelMode) advPanelScroll = std::clamp(advPanelScroll + (y < advScrollThumb.y ? -step : step), 0, std::max(0, advScrollMax));
            else { advChatScroll = std::clamp(advChatScroll + (y < advScrollThumb.y ? step : -step), 0, 1000000); advChatStick = advChatScroll == 0; }
          }
          button = true;
        } else if (Inside(x, y, advInputRect)) { AdvSetFocus(true); button = true; }
        else if (Inside(x, y, advTitleRect) && !Inside(x, y, advCloseRect) && !Inside(x, y, advClearRect) && !Inside(x, y, advMinRect)) {
          advDragging = true; advDragDX = x - cfg.advChatX; advDragDY = y - cfg.advChatY; button = true;
        } else if (!Inside(x, y, advTitleRect)) AdvSetFocus(false);
      }
      if (!button && !(occludedClick && cfg.advChat && advChatBounds.w > 0 && Inside(x, y, advChatBounds))) for (auto b : buttons)
        if (Inside(x, y, b)) {
          if (b.action==75) { arrowSliding=true; UpdateArrowSlider(x); }
          else if (b.action==190) { buffDragging=true; buffDragX=x-cfg.buffX; buffDragY=y-cfg.buffY; }
          else if (b.action==191) { raidDragging=true; raidDragX=x-cfg.raidBarX; raidDragY=y-cfg.raidBarY; }
          else if (b.action==192) { expDragging=true; expDragX=x-cfg.expBarX; expDragY=y-cfg.expBarY; }
          else Action(b.action);
          button = true;
          break;
        }
      if (!button && MapHit(x, y)) {
        dragging=mapGesture.Press(x,y,GetTickCount64(),GetDoubleClickTime(),
          float(GetSystemMetrics(SM_CXDOUBLECLK))/2,
          float(GetSystemMetrics(SM_CYDOUBLECLK))/2);
        dragX=x-cfg.x; dragY=y-cfg.y;
        if (dragging) capture=1;
      } else mapGesture.Cancel();
    } else if (message == WM_MOUSEMOVE && arrowSliding && ownedLeft) {
      UpdateArrowSlider(x); consumed=true;
    } else if (message == WM_MOUSEMOVE && buffDragging && ownedLeft) {
      cfg.buffX=std::max(0.f,x-buffDragX);
      cfg.buffY=std::max(0.f,y-buffDragY);
      consumed=true;
    } else if (message == WM_MOUSEMOVE && raidDragging && ownedLeft) {
      cfg.raidBarX=std::max(0.f,x-raidDragX);
      cfg.raidBarY=std::max(0.f,y-raidDragY);
      consumed=true;
    } else if (message == WM_MOUSEMOVE && expDragging && ownedLeft) {
      cfg.expBarX=std::max(0.f,x-expDragX);
      cfg.expBarY=std::max(0.f,y-expDragY);
      consumed=true;
    } else if (message == WM_MOUSEMOVE && advScrollDragging && ownedLeft) {
      const float frac = advScrollRangeH > 0 ? std::clamp((y - advScrollGrabDy - advScrollRangeTop) / advScrollRangeH, 0.f, 1.f) : 0.f;
      if (advScrollPanelMode) advPanelScroll = int(std::round(frac * float(std::max(0, advScrollMax))));
      else { advChatScroll = int(std::round((1.f - frac) * float(std::max(0, advScrollMax)))); advChatStick = advChatScroll == 0; }
      consumed = true;
    } else if (message == WM_MOUSEMOVE && advDragging && ownedLeft) {
      cfg.advChatX = std::max(0.f, x - advDragDX);
      cfg.advChatY = std::max(0.f, y - advDragDY);
      consumed = true;
    } else if (message == WM_MOUSEMOVE && advResizing && ownedLeft) {
      cfg.advChatW = std::clamp(advResizeStartW + (x - advResizeStartX), 260.f, 1600.f);
      cfg.advChatH = std::clamp(advResizeStartH + (y - advResizeStartY), 150.f, 1200.f);
      consumed = true;
    } else if (message == WM_MOUSEMOVE && cfg.advChat && advChatBounds.w > 0 && Inside(x, y, advChatBounds)) {
      consumed = true; // mouse moves over the adv window are not the game's (no camera-look feed)
    } else if (message == WM_MOUSEMOVE && dragging) {
      cfg.x = std::max(0.f,x-dragX);
      cfg.y = std::max(0.f,y-dragY);
      consumed = true;
    } else if (message == WM_LBUTTONUP && ownedLeft) {
      if (arrowSliding) { arrowSliding=false; Save(); }
      if (buffDragging) { buffDragging=false; Save(); }
      if (raidDragging) { raidDragging=false; Save(); }
      if (expDragging) { expDragging=false; Save(); }
      if (advDragging || advResizing) { advDragging = advResizing = false; Save(); }
      advScrollDragging = false;
      const bool wasDragging=dragging;
      mapGesture.Release(GetTickCount64());
      dragging=false;
      if (wasDragging) { capture=-1; Save(); }
      ownedLeft = false;
      blockLeftUntil = GetTickCount64() + 250;
      consumed = true;
    } else if (message == WM_RBUTTONDOWN && OwnedPoint(x, y)) {
      ownedRight = true;
      blockRightUntil = GetTickCount64() + 250;
      consumed = true;
      bool chanMenuHandled = false;
      if (advChanPopupOpen) {
        for (const auto& row : advChanPopupRows) {
          if (Inside(x, y, row.rect)) {
            if (row.joined) SubmitHudCommand(("/leave " + row.name).c_str());
            chanMenuHandled = true;
            break;
          }
        }
        if (!chanMenuHandled) advChanPopupOpen = false;
      }
      if (!chanMenuHandled) {
        for (const auto& b : buttons) {
          if (b.action == 317 && Inside(x, y, b)) { advChanPopupOpen = !advChanPopupOpen; chanMenuHandled = true; break; }
        }
      }
      if (chanMenuHandled) {
        // popup toggled / leave sent: do not fall through to menu toggle
      } else if (cfg.advChat && advChatBounds.w > 0 && Inside(x, y, advChatBounds)) {
        // Right-clicks inside the advanced chat window do not toggle the menu.
        if (Inside(x, y, advInputRect)) { AdvSetFocus(true); advInputMenuOpen = !advInputMenuOpen; }
      } else if (GetKeyState(VK_MENU) < 0 || !MapHit(x, y))
        menu = !menu;
      else
        cfg.rotate = !cfg.rotate;
      Save();
    } else if (message == WM_RBUTTONUP && ownedRight) {
      ownedRight = false;
      blockRightUntil = GetTickCount64() + 250;
      consumed = true;
    } else if (message == WM_KEYDOWN && advSearchFocus != 0) {
      consumed = true;
      std::string& search = advSearchFocus == 1 ? advSoundSearch : advEmoteSearch;
      bool changed = false;
      if ((GetKeyState(VK_CONTROL) & 0x8000) != 0 && wp == 'A') { if (!search.empty()) { search.clear(); changed = true; } }
      else if (wp == VK_RETURN || wp == VK_ESCAPE) advSearchFocus = 0;
      else if (wp == VK_BACK) { if (!search.empty()) { search.pop_back(); changed = true; } }
      else if (wp == VK_UP && (GetKeyState(VK_SHIFT) & 0x8000)) advPanelScroll = std::max(0, advPanelScroll - 3); // inverted: Up = toward top
      else if (wp == VK_DOWN && (GetKeyState(VK_SHIFT) & 0x8000)) advPanelScroll = std::min(100000, advPanelScroll + 3);
      else if (wp == VK_UP && !(GetKeyState(VK_SHIFT) & 0x8000)) advPanelScroll = std::max(0, advPanelScroll - 1);
      else if (wp == VK_DOWN && !(GetKeyState(VK_SHIFT) & 0x8000)) advPanelScroll = std::min(100000, advPanelScroll + 1);
      else {
        BYTE kbd[256] = {};
        GetKeyboardState(kbd);
        WORD wch = 0;
        if (ToAscii(WORD(wp), WORD(MapVirtualKeyW(WORD(wp), MAPVK_VK_TO_VSC)), kbd, &wch, 0) == 1 &&
            wch >= 32 && wch < 128 && search.size() < 64) {
          search.push_back(char(wch));
          changed = true;
        }
      }
      if (changed) advPanelScroll = 0;
    } else if (message == WM_CHAR && advSearchFocus != 0) {
      consumed = true; // chars handled in KEYDOWN via ToAscii (same as adv chat)
    } else if (message == WM_KEYDOWN && advChatFocus) {
      consumed = true;
      {
        static int advKeyLogs = 0;
      }
      if ((GetKeyState(VK_CONTROL) & 0x8000) != 0 && (wp == 'C' || wp == 'X' || wp == 'V' || wp == 'A')) {
        if (wp == 'A') { advChatSelAll = true; advChatCursor = advChatInput.size(); }
        else if (wp == 'V') {
          if (OpenClipboard(window)) {
            HANDLE h = GetClipboardData(CF_TEXT);
            if (h) {
              if (const char* txt = static_cast<const char*>(GlobalLock(h))) {
                std::string ins;
                for (const char* q = txt; *q && ins.size() < 256; ++q) {
                  char c = *q;
                  if (c == '\r' || c == '\n' || c == '\t') c = ' ';
                  if (c >= 32 && c < 127) ins += c;
                }
                GlobalUnlock(h);
                if (advChatSelAll) { advChatInput.clear(); advChatCursor = 0; advChatSelAll = false; }
                advChatInput.insert(advChatCursor, ins);
                advChatCursor += ins.size();
              }
            }
            CloseClipboard();
          }
        } else {
          if (!advChatInput.empty() && OpenClipboard(window)) {
            EmptyClipboard();
            HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, advChatInput.size() + 1);
            if (mem) {
              char* dst = static_cast<char*>(GlobalLock(mem));
              std::memcpy(dst, advChatInput.c_str(), advChatInput.size() + 1);
              GlobalUnlock(mem);
              SetClipboardData(CF_TEXT, mem);
            }
            CloseClipboard();
          }
          if (wp == 'X') { advChatInput.clear(); advChatCursor = 0; advChatSelAll = false; }
        }
      } else if (wp == VK_RETURN) { AdvSendChatInput(); AdvSetFocus(false); } // Enter sends and returns keyboard control, like native chat
      else if (wp == VK_ESCAPE) AdvSetFocus(false);
      else if (wp == VK_BACK) { if (advChatSelAll) { advChatInput.clear(); advChatCursor = 0; advChatSelAll = false; } else if (advChatCursor > 0) { advChatInput.erase(advChatCursor - 1, 1); --advChatCursor; } }
      else if (wp == VK_DELETE) { if (advChatSelAll) { advChatInput.clear(); advChatCursor = 0; advChatSelAll = false; } else if (advChatCursor < advChatInput.size()) advChatInput.erase(advChatCursor, 1); }
      else if (wp == VK_LEFT) { if (advChatCursor > 0) --advChatCursor; }
      else if (wp == VK_RIGHT) { if (advChatCursor < advChatInput.size()) ++advChatCursor; }
      else if (wp == VK_HOME) advChatCursor = 0;
      else if (wp == VK_END) advChatCursor = advChatInput.size();
      else if (wp == VK_UP && (GetKeyState(VK_SHIFT) & 0x8000)) { // Shift+Up: scroll log/panel up
        if (advSoundOpen || advEmoteOpen) advPanelScroll = std::max(0, advPanelScroll - 3); // panel inverted: Shift+Up = toward top
        else { advChatScroll = std::min(1000000, advChatScroll + 3); advChatStick = false; }
      }
      else if (wp == VK_DOWN && (GetKeyState(VK_SHIFT) & 0x8000)) { // Shift+Down: scroll back down
        if (advSoundOpen || advEmoteOpen) advPanelScroll = std::min(100000, advPanelScroll + 3); // panel inverted: Shift+Down = toward bottom
        else { advChatScroll = std::max(0, advChatScroll - 3); if (advChatScroll == 0) advChatStick = true; }
      }
      else if (wp == VK_UP && !(GetKeyState(VK_SHIFT) & 0x8000)) {
        if (!advChatHistory.empty()) {
          if (advChatHistIdx < 0) advChatHistIdx = int(advChatHistory.size());
          if (advChatHistIdx > 0) { advChatInput = advChatHistory[size_t(--advChatHistIdx)]; advChatCursor = advChatInput.size(); }
        }
      } else if (wp == VK_DOWN && !(GetKeyState(VK_SHIFT) & 0x8000)) {
        if (advChatHistIdx >= 0 && !advChatHistory.empty()) {
          if (advChatHistIdx < int(advChatHistory.size()) - 1) advChatInput = advChatHistory[size_t(++advChatHistIdx)];
          else { advChatHistIdx = -1; advChatInput.clear(); }
          advChatCursor = advChatInput.size();
        }
      } else if (wp == VK_TAB) {
        std::size_t ws = advChatInput.rfind(' ', advChatCursor > 0 ? advChatCursor - 1 : 0);
        ws = (ws == std::string::npos) ? 0 : ws + 1;
        const std::string prefix = advChatInput.substr(ws, advChatCursor - ws);
        const auto cands = HudTellCandidates(prefix);
        if (!cands.empty()) {
          advChatInput.replace(ws, advChatCursor - ws, cands.front());
          advChatCursor = ws + cands.front().size();
        }
      }
      else {
        BYTE kbd[256] = {};
        GetKeyboardState(kbd);
        WORD wch = 0;
        if (ToAscii(WORD(wp), WORD(MapVirtualKeyW(WORD(wp), MAPVK_VK_TO_VSC)), kbd, &wch, 0) == 1 &&
            wch >= 32 && wch < 128) {
          if (advChatSelAll) { advChatInput.clear(); advChatCursor = 0; advChatSelAll = false; }
          advChatInput.insert(advChatCursor, 1, char(wch)); ++advChatCursor;
        }
      }
    } else if (message == WM_CHAR && advChatFocus) {
      consumed = true;
      if (wp == 27) AdvSetFocus(false);
      else if (wp >= 32 && wp != 127 && wp < 128) { /* handled in KEYDOWN via VkKeyScanW */ }
    } else if (message == WM_KEYDOWN && wp == VK_ESCAPE && (menu || fullMap)) {
      menu = false;
      fullMap = false;
      cfg.mapExpanded = false;
      Save();
      mapGesture.Cancel();
      dragging=false; capture=-1;
      consumed = true;
    } else if (message == WM_CAPTURECHANGED || message == WM_KILLFOCUS || message == WM_CANCELMODE) {
      CancelHudInput(message);
      if (message != WM_CAPTURECHANGED) capture=-1;
    }
  }
  if (capture > 0)
    SetCapture(hwnd);
  else if (capture < 0 && GetCapture() == hwnd)
    ReleaseCapture();
  if (arrowCursor) {
    // Bring the real desktop cursor forward over Gusto elements: EQ/DXVK
    // blank the Win32 cursor in fullscreen (the game draws its own sprite),
    // so re-assert the arrow here. The sprite is hidden while owned (see
    // DrawHudOverlay) so there is no double cursor.
    SetCursor(LoadCursorW(nullptr,MAKEINTRESOURCEW(32512)));
    ShowCursor(TRUE);
    return TRUE;
  }
  if (consumed)
    return 0;
  return previousWndProc
             ? CallWindowProcW(previousWndProc, hwnd, message, wp, lp)
             : DefWindowProcW(hwnd, message, wp, lp);
}
void *Spawn(std::uint32_t id) {
  // Client ID LUT: Entity*[5000] at 0x78C47C (Zeal get_entity_by_id).
  if (!id || id >= 5000)
    return nullptr;
  const auto table = VA(0x78c47c, 5000 * sizeof(void*));
  void* found = nullptr;
  return table && Read(reinterpret_cast<void*>(table), id * sizeof(void*), found) ? found : nullptr;
}
// Render position for an entity: ActorInfo (+0x84) -> DagHeadPoint (+0x288)
// -> GAMEDAGINFO.Position (+0x7C); height is Entity.Height (+0xF0).
bool WorldPosition(void *spawn, Point &p, float &height) {
  void *actorInfo = nullptr, *dag = nullptr;
  if (!Read(spawn, 0x84, actorInfo) || !actorInfo || !Read(actorInfo, 0x288, dag) || !dag ||
      !Read(dag, 0x7c, p) || !Read(spawn, 0xf0, height))
    return false;
  return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) &&
         std::isfinite(height) && height >= 0 && height < 1000;
}
const std::unordered_set<std::uint32_t>& GroupPlayerIds() {
  // Called several times per frame (both bar passes, minimap, external
  // map); group membership does not change at that timescale.
  static std::unordered_set<std::uint32_t> cached;
  static ULONGLONG cachedAt=0;
  if(GetTickCount64()-cachedAt<32)return cached;
  cached.clear();
  // Quarm GroupInfo (direct base 0x7912B0): LeaderName+0x15C empty = ungrouped,
  // member entities at EntityList+0x148, SpawnId at Entity+0x94.
  void* groupInfo=reinterpret_cast<void*>(VA(0x7912b0,0x15c+64));
  char leader[64]{};
  if (groupInfo && Read(groupInfo,0x15c,leader) && leader[0])
    for (int i=0;i<5;++i) {
      void *member=nullptr; std::uint16_t id=0;
      if (Read(groupInfo,0x148+i*4,member)&&member&&Read(member,0x94,id)&&id) cached.insert(id);
    }
  cachedAt=GetTickCount64();
  return cached;
}
const std::vector<RaidRosterEntry>& RaidRoster() {
  // Quarm RaidInfo (direct base 0x7914D0): MemberList at +0x48, stride 0xD0,
  // MemberCount at +0x3ACC. Roster changes are infrequent, so cache 250ms.
  static std::vector<RaidRosterEntry> cached;
  static ULONGLONG cachedAt=0;
  if(GetTickCount64()-cachedAt<250)return cached;
  cached.clear();
  void* raid=reinterpret_cast<void*>(VA(0x7914d0,0x3acc+4));
  if(raid){
    int count=0;
    if(Read(raid,0x3acc,count)){
      count=std::clamp(count,0,72);
      for(int i=0;i<count;++i){
        const std::size_t base=std::size_t(0x48+i*0xd0);
        char text[64]{};
        if(!Read(raid,base,text))continue;
        text[63]='\0';
        if(!text[0])continue;
        RaidRosterEntry entry;
        entry.name=text;
        std::uint16_t cls=0; BYTE groupLeader=0; std::uint32_t group=0xffffffffu;
        Read(raid,base+0xc8,cls); Read(raid,base+0xcb,groupLeader);
        Read(raid,base+0xcc,group); // GroupNumber (0xffffffff = ungrouped)
        entry.cls=cls; entry.groupLeader=groupLeader!=0;
        entry.group=(group<=11)?int(group):-1;
        cached.push_back(std::move(entry));
      }
    }
  }
  cachedAt=GetTickCount64();
  return cached;
}
const std::unordered_set<std::string>& RaidPlayerNames() {
  // Rebuilt at most every 250ms (with the roster cache): DrawZone asks
  // per frame, and re-inserting 72 names into a cleared set every call
  // was pure allocator churn on single-core machines.
  static std::unordered_set<std::string> cached;
  static ULONGLONG cachedAt=0;
  if(GetTickCount64()-cachedAt>=250){
    cachedAt=GetTickCount64();
    cached.clear();
    for(const auto& e:RaidRoster())cached.insert(e.name);
  }
  return cached;
}
// Quarm: LocalPC resolves to the self GAMECHARINFO (global var 0x7F94E8).
// Mana comes from the client thiscall accessors on CharInfo; endurance is
// the inverted Stamina byte (100 = empty). See docs/quarm-port.md.
bool LocalMana(int& current,int& maximum) {
  void* charInfo=Global(LocalPC);
  const auto fnCur=VA(0x4b9450,16);
  const auto fnMax=VA(0x4b9483,16);
  if (!charInfo || !fnCur || !fnMax) return false;
  using ManaFn=short(__thiscall*)(void*);
  current=reinterpret_cast<ManaFn>(fnCur)(charInfo);
  maximum=reinterpret_cast<ManaFn>(fnMax)(charInfo);
  return maximum>0 && current>=0;
}
bool LocalEndurance(int& current,int& maximum) {
  void* charInfo=Global(LocalPC);
  BYTE stamina=0;
  if (!charInfo || !Read(charInfo,0x135E,stamina)) return false;
  current=std::clamp(100-int(stamina),0,100); maximum=100;
  return true;
}
int FindSoundAsset(std::string_view wantedLower) {
  wchar_t path[32768]{};if(!GetModuleFileNameW(game,path,32768))return -1;
  const auto file=std::filesystem::path(path).parent_path()/L"soundassets.txt";
  std::error_code ec;
  if(std::filesystem::file_size(file,ec)>4*1024*1024 || ec)return -1;
  std::ifstream input(file);std::string line;
  while(std::getline(input,line)) {
    const auto split=line.find('^');if(split==line.npos)continue;
    int id=-1;auto parsed=std::from_chars(line.data(),line.data()+split,id);
    if(parsed.ec!=std::errc{} || parsed.ptr!=line.data()+split || id<0 || id>65535)continue;
    auto name=line.substr(split+1);name=name.substr(0,name.find_first_of("^\r\n"));
    for(char& c:name)if(c>='A'&&c<='Z')c=char(c-'A'+'a');
    if(name==wantedLower)return id;
  }
  return -1;
}
void LoadSkeletonLaugh() { skeletonLaughId=FindSoundAsset("skelatt1.wav"); }
bool WriteByteAt(void* base,std::size_t off,BYTE v){
  SIZE_T written=0;
  return WriteProcessMemory(GetCurrentProcess(),static_cast<char*>(base)+off,&v,1,&written)&&written==1;
}
// The RoF2 sound manager gates WaveLoad/WavePlay on the byte at +0x2c
// (a disabled flag that stays set when Miles audio fails to init, e.g.
// under Wine). Clearing it for the duration of one load+play (restored
// immediately after) lets the real client assets play; WinMM remains
// the fallback if the client audio path is truly dead.
struct SoundGateBypass{
  void* manager=nullptr;BYTE saved=0;bool active=false;
  explicit SoundGateBypass(void* mgr):manager(mgr){
    if(manager&&Read(manager,0x28,saved)&&saved)active=WriteByteAt(manager,0x28,0);
  }
  ~SoundGateBypass(){if(active)WriteByteAt(manager,0x28,saved);}
};
int tellSoundId=-1, inviteSoundAssetId=-1;
constexpr addresses::Global SoundManagerGlobal{0xd20460,
                                      addresses::Storage::PointerStorage};
template<class Fn>
Fn ValidatedWaveFn(std::uintptr_t va,const BYTE* expected,std::size_t len){
  const auto addr=VA(va,len);
  if(!addr)return nullptr;
  for(std::size_t i=0;i<len;++i){
    BYTE b=0;
    if(!Read(reinterpret_cast<void*>(addr),i,b)||b!=expected[i])return nullptr;
  }
  return reinterpret_cast<Fn>(addr);
}
bool PlaySoundAsset(int id){
  if(id<0)return false;
  // TAKP (Zeal game_functions.cpp): sound manager ptr at 0x63dea8, WavePlay
  // thiscall (manager, index, 0) at 0x4d518b. Assets are preloaded by index
  // from soundassets.txt, so no slot pre-check or WaveLoad is needed.
  void* manager=nullptr;
  const auto ma=VA(0x63dea8,sizeof(void*));
  if(!ma||!Read(reinterpret_cast<void*>(ma),0,manager)||!manager)return false;
  using WavePlayFn=void(__thiscall*)(void*,int,int);
  static WavePlayFn play=nullptr;static bool tried=false;
  if(!tried){tried=true;play=reinterpret_cast<WavePlayFn>(VA(0x4d518b,5));}
  if(!play)return false;
  { SoundGateBypass gate(manager); play(manager,id,0); }
  return true;
}
void PlaySynthFallback(int idx){
  static const int freqs[]={0,392,784,880,659,440,1175,1245,392,494,587,330,262,196,523,440};
  const int freq=freqs[std::clamp(idx,0,15)];
  if(freq<=0)return;
  static thread_local std::vector<BYTE> wav;
  wav.clear();
  const int rate=22050,samples=rate/4;
  const std::uint32_t dataBytes=std::uint32_t(samples*2);
  auto put=[&](const void* p,std::size_t n){
    const auto* b=static_cast<const BYTE*>(p);
    wav.insert(wav.end(),b,b+n);
  };
  auto put32=[&](std::uint32_t v){put(&v,4);};
  auto put16=[&](std::uint16_t v){put(&v,2);};
  put("RIFF",4);put32(36+dataBytes);put("WAVE",4);put("fmt ",4);
  put32(16);put16(1);put16(1);put32(rate);put32(rate*2);put16(2);put16(16);
  put("data",4);put32(dataBytes);
  for(int i=0;i<samples;++i){
    const double env=1.0-double(i)/samples;
    const double s=std::sin(6.283185307179586*double(freq)*i/rate)*env*0.5;
    const auto v=std::int16_t(s*32767);
    put(&v,2);
  }
  PlaySoundW(reinterpret_cast<LPCWSTR>(wav.data()),nullptr,
             SND_MEMORY|SND_ASYNC|SND_NODEFAULT);
}
int TakpWaveIndexForLabel(const char* label){
  // Zeal ui_options.cpp hardcoded TAKP wave indices (TAKP ships no
  // soundassets.txt, so filename->id lookup always fails here).
  static const std::pair<const char*,int> kTakpWaves[]={
      {"Gate",137},{"Ka-ching!",138},{"Ding!",139},{"Zoom",140},{"Trumpet",141},
      {"Lightning1",143},{"Lightning2",144},{"Fishing",99},{"Arrow",116},{"Uh",64},
      {"Aa-uh",66},{"Oof",76},{"Gurgle",41},{"OpenBox",134},{"OpenBag",145}};
  if(!label)return -1;
  for(const auto& p:kTakpWaves)if(std::string_view(label)==p.first)return p.second;
  return -1;
}
void PlayNotificationSound(const std::string& settingName,int& cacheId){
  const int idx=hud::FindNotificationSound(settingName);
  if(idx<0){
    return;
  }
  const char* label=hud::kNotificationSounds[idx].label;
  if(!label||!*label||std::string_view(label)=="None"){
    return;
  }
  if(cacheId<0)cacheId=TakpWaveIndexForLabel(label);
  if(cacheId>=0&&PlaySoundAsset(cacheId))return;
  // Fallback chain by TAKP index: Gate(teleport), Ding(levelup), Ka-ching(buyitem).
  for(int cand:{137,139,138}){
    if(PlaySoundAsset(cand))return;
  }
  PlaySynthFallback(idx);
}
void PlaySkeletonLaugh(){
  if(skeletonLaughId>=0)PlaySoundAsset(skeletonLaughId);
}
void PlayTellSound(){PlayNotificationSound(cfg.tellSoundName,tellSoundId);}
void PlayInviteSound(){PlayNotificationSound(cfg.inviteSoundName,inviteSoundAssetId);}
void CaptureLifeSample(void* spawn,const BYTE* data,ULONGLONG now,bool inGame) {
  if(!inGame)return;
  if(!cfg.life.npc&&!cfg.life.player&&!cfg.life.feign)return;
  life::Sample sample;
  auto field=[&]<class T>(std::size_t offset,T& value){std::memcpy(&value,data+offset,sizeof(value));};
  { std::uint16_t spawnId=0; field(0x94,spawnId); sample.id=spawnId; }
  field(0xa8,sample.type);field(0xb1,sample.stand);
  field(0x9c,sample.hp);
  if(sample.type==1) sample.maximum=100; // NPC HpCurrent is already a percent on Quarm
  else field(0x98,sample.maximum);
  sample.identity=reinterpret_cast<std::uintptr_t>(spawn);
  // Same Y,X memory order as RefreshHudSpawns; labeled X,Y here so the
  // nearby test compares against the PlayerSnapshot lifeViewer axes.
  Point position;field(0x48,position.y);field(0x4c,position.x);field(0x50,position.z);
  const bool nearby=lifeViewerValid && std::isfinite(position.x)&&std::isfinite(position.y)&&std::isfinite(position.z) &&
    std::hypot(std::hypot(position.x-lifeViewer.x,position.y-lifeViewer.y),position.z-lifeViewer.z)<=cfg.life.range;
  if(nearby && (cfg.life.npc||cfg.life.player||cfg.life.feign)){
    // Height is already in the copied entity block; only the ActorInfo ->
    // DagHeadPoint graphics position needs fresh reads.
    float height=0;field(0xf0,height);
    void* actorInfo=nullptr;void* dag=nullptr;Point graphics{};
    if(Read(spawn,0x84,actorInfo)&&actorInfo&&Read(actorInfo,0x288,dag)&&dag&&Read(dag,0x7c,graphics)&&
       std::isfinite(graphics.x)&&std::isfinite(graphics.y)&&std::isfinite(graphics.z)&&
       std::isfinite(height)&&height>=0&&height<1000){
      sample.position=graphics;sample.height=height;sample.positionValid=true;
    }
  }
  if(ObserveLifeSample(sample,now,nearby))PlaySkeletonLaugh();
}
const std::unordered_map<int,std::string>& SpellNames() {
  static std::unordered_map<int,std::string> names;
  static bool loaded=false;
  if(loaded)return names;
  // RoF2 uses spells_us.txt; Titanium/TAKP ships spells_en.txt (same format).
  for(const auto* fname:{"spells_us.txt","spells_en.txt"}){
  const auto path=SpellGameDirectory()/fname;
  std::error_code ec;
  if(!ec&&std::filesystem::file_size(path,ec)<=128*1024*1024){
    std::ifstream input(path);
    if(input){
      loaded=true;
      for(std::string line;std::getline(input,line);){
        // Fields 0=id, 1=name only: find the first two separators directly
        // instead of splitting all ~237 fields per line.
        const auto first=line.find('^');
        if(first==std::string::npos)continue;
        int id=-1;
        const auto parsed=std::from_chars(line.data(),line.data()+first,id);
        if(parsed.ec!=std::errc{}||parsed.ptr!=line.data()+first||id<=0)continue;
        const auto second=line.find('^',first+1);
        if(second==std::string::npos)continue;
        std::string name=line.substr(first+1,second-first-1);
        while(!name.empty()&&(name.back()=='\r'||name.back()=='\n'))name.pop_back();
        if(!name.empty())names.emplace(id,std::move(name));
      }
      return names;
    }
  }
  } // file candidates exhausted
  // No spells file: resolve names from the client SPELLMGR
  // (Spells[id]->Name at +0xD0, Zeal get_spell_name). Retry until ready.
  void* mgr=nullptr;
  if(const auto ma=VA(0x805cb0,sizeof(void*)))Read(reinterpret_cast<void*>(ma),0,mgr);
  if(!mgr)return names;
  std::array<void*,4000> ptrs{};
  if(!Read(mgr,0,ptrs))return names;
  for(int id=1;id<4000;++id){
    if(!ptrs[id])continue;
    const char* namePtr=nullptr;
    if(!Read(ptrs[id],0xD0,namePtr)||!namePtr)continue;
    char buf[64]{};
    if(Read(namePtr,0,buf)&&buf[0])names.emplace(id,std::string(buf));
  }
  if(!names.empty())loaded=true;
  return names;
}

struct SpellZapMessages {
  bool loaded = false;
  std::unordered_set<std::string> detSelf, benSelf;
  std::vector<std::string> detOther, benOther; // lowercased, longest first
};
const SpellZapMessages& LoadSpellZapMessages() {
  static SpellZapMessages msgs;
  if (msgs.loaded) return msgs;
  auto trimEnd = [](std::string s) {
    while (!s.empty() && (s.back() == ' ' || s.back() == '\r' || s.back() == '\n')) s.pop_back();
    return s;
  };
  auto finishSuffixes = [&](std::unordered_set<std::string>& detSet, std::unordered_set<std::string>& benSet) {
    auto conv = [](std::unordered_set<std::string>& set) {
      std::vector<std::string> v(set.begin(), set.end());
      std::sort(v.begin(), v.end(), [](const std::string& a, const std::string& b) { return a.size() > b.size(); });
      return v;
    };
    msgs.detOther = conv(detSet);
    msgs.benOther = conv(benSet);
  };
  for (const auto* fname : {"spells_us.txt", "spells_en.txt"}) {
    const auto path = SpellGameDirectory() / fname;
    std::error_code ec;
    if (ec || std::filesystem::file_size(path, ec) > 128 * 1024 * 1024) continue;
    std::ifstream input(path);
    if (!input) continue;
    std::unordered_set<std::string> detSuf, benSuf;
    for (std::string line; std::getline(input, line);) {
      std::vector<std::string> f;
      f.reserve(72);
      std::size_t pos = 0;
      while (f.size() <= 71) {
        const auto sep = line.find('^', pos);
        if (sep == std::string::npos) { f.push_back(line.substr(pos)); break; }
        f.push_back(line.substr(pos, sep - pos));
        pos = sep + 1;
      }
      if (f.size() <= 71 || (f[71] != "0" && f[71] != "1" && f[71] != "2")) continue; // Beneficial flag: 0=detrimental, 1/2=beneficial (2 = group/size utility)
      auto& selfSet = f[71] == "0" ? msgs.detSelf : msgs.benSelf;
      auto& sufSet = f[71] == "0" ? detSuf : benSuf;
      if (f.size() > 6) {
        std::string m = trimEnd(hud::LowerAscii(f[6]));
        if (!m.empty()) selfSet.insert(std::move(m));
      }
      if (f.size() > 7) {
        std::string m = trimEnd(hud::LowerAscii(f[7]));
        if (m.size() > 3) sufSet.insert(std::move(m));
      }
    }
    finishSuffixes(detSuf, benSuf);
    msgs.loaded = true;
    return msgs;
  }
  // Fallback: client SPELLMGR (SpellType@0x87: 0=detrimental, 1/2=beneficial;
  // CastOnYou@0xE4, CastOnAnother@0xE8).
  void* mgr = nullptr;
  if (const auto ma = VA(0x805cb0, sizeof(void*))) Read(reinterpret_cast<void*>(ma), 0, mgr);
  if (!mgr) return msgs; // not ready yet; retry on a later chat line
  std::array<void*, 4000> ptrs{};
  if (!Read(mgr, 0, ptrs)) return msgs;
  auto readStr = [](const char* p, std::string& out) {
    if (!p) return false;
    char buf[192]{};
    if (!Read(p, 0, buf)) return false;
    out = buf;
    return !out.empty();
  };
  std::unordered_set<std::string> detSuf, benSuf;
  for (int id = 1; id < 4000; ++id) {
    void* spell = ptrs[id];
    if (!spell) continue;
    BYTE type = 1;
    if (!Read(spell, 0x87, type) || type > 2) continue;
    auto& selfSet = type == 0 ? msgs.detSelf : msgs.benSelf;
    auto& sufSet = type == 0 ? detSuf : benSuf;
    const char* p = nullptr;
    std::string s;
    if (Read(spell, 0xE4, p) && readStr(p, s)) {
      std::string m = trimEnd(hud::LowerAscii(s));
      if (!m.empty()) selfSet.insert(std::move(m));
    }
    if (Read(spell, 0xE8, p) && readStr(p, s)) {
      std::string m = trimEnd(hud::LowerAscii(s));
      if (m.size() > 3) sufSet.insert(std::move(m));
    }
  }
  finishSuffixes(detSuf, benSuf);
  msgs.loaded = true;
  return msgs;
}
// Match a chat line against CastOnYou/CastOnOther messages (detrimental or
// beneficial). Returns the victim/recipient subject ("You" for self
// messages, else the name prefix before the CastOnOther suffix).
bool MatchSpellZapMessage(std::string_view text, std::string &subject, bool detrimental) {
  subject.clear();
  std::string_view t = text;
  while (!t.empty() && (t.front() == ' ' || t.front() == '\t')) t.remove_prefix(1);
  if (!t.empty() && t.front() == '[') {
    const auto close = t.find("] ");
    if (close != std::string_view::npos && close < 32) t.remove_prefix(close + 2);
  }
  const std::string low = hud::LowerAscii(std::string(t));
  if (low.rfind("you resist", 0) == 0 || low.find(" says") != std::string::npos ||
      low.find(" tells") != std::string::npos)
    return false; // resists and quoted say/tell lines never zap
  const auto& msgs = LoadSpellZapMessages();
  const auto& selfMsgs = detrimental ? msgs.detSelf : msgs.benSelf;
  const auto& suffixes = detrimental ? msgs.detOther : msgs.benOther;
  for (const auto& m : selfMsgs) {
    if (low.size() < m.size() || low.compare(0, m.size(), m) != 0) continue;
    if (low.size() > m.size() && low[m.size()] != ' ' && low[m.size()] != '.') continue;
    subject = "You";
    return true;
  }
  for (const auto& sfx : suffixes) {
    if (low.size() <= sfx.size()) continue;
    if (low.compare(low.size() - sfx.size(), sfx.size(), sfx) != 0) continue;
    std::string subj(t.substr(0, t.size() - sfx.size()));
    while (!subj.empty() && subj.front() == ' ') subj.erase(subj.begin());
    while (!subj.empty() && subj.back() == ' ') subj.pop_back();
    if (subj.empty()) continue;
    if (hud::LowerAscii(subj).rfind("your ", 0) == 0) { subject = "You"; return true; }
    subject = subj;
    return true;
  }
  return false;
}
bool MatchDetrimentalSpellMessage(std::string_view text, std::string &subject) {
  return MatchSpellZapMessage(text, subject, true);
}
bool MatchBeneficialSpellMessage(std::string_view text, std::string &subject) {
  return MatchSpellZapMessage(text, subject, false);
}

// Sample own buffs from GAMECHARINFO (Quarm): Buff[15] at +0x264 and
// BuffsExt[15] at +0xDF2, _GAMEBUFFINFO size 0x0A (SpellId WORD+4, Ticks
// WORD+6 in 6-second units; active iff SpellId != 0xFFFF). One checked
// bulk read per refresh, only when enabled.
void CaptureBuffs(void* charInfo){
  localBuffs.clear();
  if(!charInfo)return;
  std::array<BYTE,0xEA8> bytes{};
  if(!Read(charInfo,0,bytes))return;
  for(int i=0;i<30;++i){
    const std::size_t base=i<15?std::size_t(0x264+i*0x0A):std::size_t(0xDF2+(i-15)*0x0A);
    std::uint16_t spellId=0,ticks=0;
    std::memcpy(&spellId,bytes.data()+base+4,sizeof(spellId));
    std::memcpy(&ticks,bytes.data()+base+6,sizeof(ticks));
    if(spellId==0xFFFF||spellId<=0)continue;
    localBuffs.push_back({int(spellId),int(ticks)}); // raw ticks; BuffRemainingSeconds converts
  }
  if(!localBuffs.empty())(void)SpellNames();
}
void RefreshHudSpawns(ULONGLONG now) {
  if (spawnTick && now-spawnTick<ULONGLONG(Tuning().spawnRefreshMs)) return;
  // Timestamp at completion (end of function): if this walk overruns the
  // 100ms interval on Windows it must not immediately re-run next frame.
  const bool inGame=InGame();
  // Keep the outgoing snapshot's positions so each new entry can carry
  // its previous motion for minimap smoothing.
  static thread_local std::unordered_map<std::uint32_t,HudSpawn> prevById;
  prevById.clear();
  prevById.reserve(hudSpawns.size()*2+1);
  for(const auto& o:hudSpawns)prevById.emplace(o.id,o);
  hudSpawns.clear();
  static thread_local std::unordered_set<void*> seen;seen.clear();
  static thread_local std::unordered_set<std::uint32_t> seenHealth;seenHealth.clear();
  void *spawn=nullptr;
  // Quarm: entity list head is *(Entity**)EntListPtr (0x7F9498, via the
  // SpawnManager global); entities link via Next at +0x7C, magic 0x03.
  spawn=Global(SpawnManager);
  while (spawn && seen.size()<4096) {
    if(!seen.insert(spawn).second)break;
    HudSpawn e; e.object=spawn;
    // One checked copy of the 0x160-byte Entity; fall back to the prefix
    // covering every field below if truncated at a page boundary.
    std::array<BYTE,0x160> bigBytes{};
    const bool bigOk=Read(spawn,0,bigBytes);
    std::array<BYTE,0xF4> smallBytes{};
    const BYTE* dataPtr=nullptr;
    std::size_t dataSize=0;
    if(bigOk){dataPtr=bigBytes.data();dataSize=bigBytes.size();}
    else{
      if(!Read(spawn,0,smallBytes))break;
      dataPtr=smallBytes.data();dataSize=smallBytes.size();
    }
    if(dataSize==0||dataPtr[0]!=0x03)break; // StructType magic (Zeal validity check)
    CaptureLifeSample(spawn,dataPtr,now,inGame);
    auto field=[&]<class T>(std::size_t offset,T& out) {
      if (offset+sizeof(T)<=dataSize) std::memcpy(&out,dataPtr+offset,sizeof(T));
    };
    void *next=nullptr; field(0x7c,next); // Entity::Next
    { std::uint16_t spawnId=0; field(0x94,spawnId); e.id=spawnId; }
    field(0xa8,e.type);
    // Quarm Entity Position memory order is Y,X,Z (Zeal). Store Gusto's
    // X,Y convention (x=+0x4C, y=+0x48) so minimap markers convert with
    // (-x,-y), matching Zeal's (-Position.y,-Position.x).
    field(0x48,e.position.y); field(0x4c,e.position.x); field(0x50,e.position.z);
    { float heading=0; field(0x54,heading);
      heading=std::fmod(heading,512.f); if(heading<0)heading+=512.f;
      e.heading=heading; } // Zeal: Entity Heading is already 0..512 per turn
    { std::uint16_t ownerId=0; field(0x96,ownerId); e.owner=ownerId; }
    { short guildId=0; field(0xa0,guildId); e.guild=guildId; }
    { int afkTmp=0; field(0x11c,afkTmp); e.afk=(afkTmp!=0); }
    field(0x9c,e.hp); field(0x98,e.hpMax);
    if(e.type==1)e.hpMax=100; // NPC HpCurrent is already a percent on Quarm
    { BYTE clsByte=0, lvlByte=0; field(0xa9,clsByte); e.cls=clsByte;
      field(0xad,lvlByte); e.level=lvlByte; }
    // Mana/stamina stay -1/0 for non-self (only self CharInfo is populated
    // on this client); the self override below fills them from CharInfo.
    field(0xf0,e.height);
    std::memcpy(e.name,dataPtr+0x01,30);
    e.name[30]='\0'; e.name[sizeof(e.name)-1]='\0';
    field(0x84,e.actor); // ActorInfo* (stage 3: DagHeadPoint graphics position)
    { std::uint16_t raceW=0; field(0xaa,raceW); e.race=raceW; }
    if (e.id && e.type<=1 && std::isfinite(e.position.x) &&
        std::isfinite(e.position.y) && std::isfinite(e.position.z) && std::isfinite(e.heading)) {
      if (e.id==localId) {
        // Spawn mana fields are not the authoritative local-character source.
        e.mana=-1; e.manaMax=0;
        LocalMana(e.mana,e.manaMax);
        e.stamina=-1; e.staminaMax=0; LocalEndurance(e.stamina,e.staminaMax);
        localManaCurrent=e.mana; localManaMaximum=e.manaMax;
        // Exp/buffs live on the self GAMECHARINFO (LocalPC global).
        void* localPc=Global(LocalPC); // GAMECHARINFO (self)
        std::int64_t rawExp=0;
        std::uint32_t rawExp32=0;
        if(localPc&&Read(localPc,0x94,rawExp32)){ rawExp=rawExp32;
          if(expResetPending){expTracker.Reset(now,rawExp,e.level);expResetPending=false;}
          else expTracker.Add(now,rawExp,e.level);
        }
        { // Zeal Experience AA tracking: AA-window total points + CharInfo AA exp
          int aaTotal=-1;void* aaWnd=nullptr;
          if(const auto a=VA(0x63d604,sizeof(void*)))Read(reinterpret_cast<void*>(a),0,aaWnd);
          if(aaWnd){int unspent=0,spent=0;if(Read(aaWnd,0x980,unspent)&&Read(aaWnd,0x984,spent))aaTotal=unspent+spent;}
          std::int32_t aaExp=0;
          if(aaTotal>=0&&aaTotal<=1000&&localPc&&Read(localPc,0x1528,aaExp)&&aaExp>=0&&aaExp<=330)
            aaExpTracker.Add(now,aaExp,aaTotal);
        }
        tickTracker.Sample(now,e.mana,e.manaMax,e.level);
        { // Zeal check_autoswitch: hysteresis AA share 0/100 at level thresholds
          if(cfg.autoAaLow>0&&cfg.autoAaHigh>0&&localPc){
            const int lvl=e.level;
            if(lvl>=1&&lvl<=65&&rawExp>=0&&rawExp<=330){
              const std::int64_t totalExp=std::int64_t(lvl)*330+rawExp;
              int share=-1;
              if(totalExp<=cfg.autoAaLow*330)share=0;
              else if(totalExp>=cfg.autoAaHigh*330)share=100;
              if(share>=0){BYTE cur=0;if(Read(localPc,0x152d,cur)&&cur!=BYTE(share)){BYTE v=BYTE(share);SIZE_T w=0;WriteProcessMemory(GetCurrentProcess(),static_cast<BYTE*>(localPc)+0x152d,&v,1,&w);}}
            }
          }
        }
        if(cfg.buffPanel&&localPc)CaptureBuffs(localPc);
      }
      hud::HealthSample h{reinterpret_cast<std::uintptr_t>(spawn),e.hp,e.hpMax,
        e.type==0,e.owner!=0,e.id==localId};
      auto old=previousHealth.find(e.id);
      if (cfg.floating && cfg.healing && e.id==localId && old!=previousHealth.end()) { // others: HPUpdate packets (Zeal)
        auto gain=hud::DetectHealing(old->second,h);
        if (gain.amount>0) {
          hud::FloatEffect effect;
          effect.target=e.id; effect.identity=h.identity;
          effect.damage=gain.amount; effect.healing=true; effect.percent=gain.percent;
          effect.born=now; effect.x=float(int((now+e.id*17)%61)-30);
          if (effects.size()>=256) effects.erase(effects.begin());
          effects.push_back(effect);
        }
      }
      // Update the persistent health map in place instead of rebuilding
      // (and freeing) a fresh unordered_map of nodes every 100ms.
      if(old!=previousHealth.end())old->second=h;else previousHealth.emplace(e.id,h);
      seenHealth.insert(e.id);
      e.sampledAt=now;
      if(const auto pit=prevById.find(e.id);
         pit!=prevById.end()&&pit->second.sampledAt){
        e.prevPosition=pit->second.position;
        e.prevHeading=pit->second.heading;
        e.prevSampledAt=pit->second.sampledAt;
        e.hasPrev=true;
      }
      hudSpawns.push_back(e);
    }
    spawn=next;
  }
  // Resolve pet ownership against the snapshot itself: only pets whose
  // owner is a player get arrows (enemy/NPC pets are excluded).
  for(auto& e:hudSpawns){
    if(!e.owner)continue;
    for(const auto& o:hudSpawns){
      if(o.id==e.owner){e.ownerIsPlayer=(o.type==0);break;}
    }
  }
  for(auto it=previousHealth.begin();it!=previousHealth.end();){
    if(!seenHealth.contains(it->first))it=previousHealth.erase(it);else ++it;
  }
  spawnTick=GetTickCount64();
}
hud::SmoothedSpawnMotion SmoothSpawn(const HudSpawn& e,ULONGLONG now) {
  return hud::SmoothSpawnMotion(e.prevPosition.x,e.prevPosition.y,
      e.prevHeading,e.position.x,e.position.y,e.heading,
      e.prevSampledAt,e.sampledAt,now,e.hasPrev);
}
// Quarm has no stored view-projection matrix (RoF2 read render+0x16C0);
// the frame entry fills this from the device's live VIEW/PROJECTION
// transforms (row-vector convention: clip = p * (View * Proj)).
D3DMATRIX g_viewProj{};
bool g_viewProjValid = false;
bool ReadViewProj(IDirect3DDevice8* device, D3DMATRIX& out) {
  if (!device) return false;
  D3DMATRIX view{}, proj{};
  if (FAILED(device->GetTransform(D3DTS_VIEW, &view)) ||
      FAILED(device->GetTransform(D3DTS_PROJECTION, &proj)))
    return false;
  for (int i = 0; i < 4; ++i)
    for (int j = 0; j < 4; ++j) {
      float sum = 0;
      for (int k = 0; k < 4; ++k) sum += view.m[i][k] * proj.m[k][j];
      out.m[i][j] = sum;
    }
  return true;
}
bool ScreenHeadPoint(Point p,float height,const D3DMATRIX& vp,const D3DVIEWPORT8& view,float &x,float &y,float* depth=nullptr,float* rhwOut=nullptr) {
  if (!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z)||
      !std::isfinite(height)||height<0||height>=1000) return false;
  p.z+=height+1.5f;
  float clip[4]{};
  for (int c=0;c<4;++c)
    clip[c]=p.x*vp.m[0][c]+p.y*vp.m[1][c]+p.z*vp.m[2][c]+vp.m[3][c];
  if (!std::isfinite(clip[3]) || clip[3]<=.01f) return false;
  const float nx=clip[0]/clip[3], ny=clip[1]/clip[3], nz=clip[2]/clip[3];
  if (!std::isfinite(nx)||!std::isfinite(ny)||!std::isfinite(nz)||nz<0||nz>1||std::fabs(nx)>1||std::fabs(ny)>1) return false;
  x=view.X+(nx+1)*view.Width/2; y=view.Y+(1-ny)*view.Height/2;
  if(depth)*depth=view.MinZ+nz*(view.MaxZ-view.MinZ);
  if(rhwOut)*rhwOut=1.f/clip[3];
  return true;
}
bool ScreenHead(void *spawn,const D3DMATRIX& vp,const D3DVIEWPORT8& view,float &x,float &y,float* depth=nullptr) {
  Point p; float height=0;
  if (!WorldPosition(spawn,p,height)) return false;
  return ScreenHeadPoint(p,height,vp,view,x,y,depth);
}

// One bulk actor copy covers every field bar drawing needs per frame:
// graphics position (+0x114), DPVS frame (+0x44), alpha (+0x48),
// visibility flags (+0x13c) and model definition (+0x174).
struct ActorFields {
  void* definition=nullptr;
  float alpha=0;
  unsigned flags=0, visibleFrame=0;
  Point position{};
};
bool ReadActorFields(void* entity,ActorFields& out){
  // Quarm: entity is an Entity*; position is its feet (Vec3 at +0x48,
  // matching Zeal's ring/head computations). Visibility flags come from
  // ActorInfo->ViewActor_ (+0x0) Flags+0xC (0x40000000 = invisible).
  if(!entity)return false;
  std::array<BYTE,0x160> bytes{};
  if(!Read(entity,0,bytes))return false;
  auto field=[&]<class T>(std::size_t offset,T& value){std::memcpy(&value,bytes.data()+offset,sizeof(value));};
  field(0x48,out.position);
  if(!std::isfinite(out.position.x)||!std::isfinite(out.position.y)||!std::isfinite(out.position.z))return false;
  out.definition=nullptr; out.alpha=1.f; out.visibleFrame=1; out.flags=0;
  void* actorInfo=nullptr;
  field(0x84,actorInfo);
  if(actorInfo){
    void* viewActor=nullptr;
    if(Read(actorInfo,0,viewActor)&&viewActor){
      out.definition=viewActor;
      std::uint32_t flags=0;
      if(Read(viewActor,0xc,flags)){ out.flags=flags; if(flags&0x40000000u)out.alpha=0.f; }
    }
  }
  return true;
}
struct NpcVisibilityContext {unsigned frame=0,invisibleMask=0;bool ready=false;};
NpcVisibilityContext ReadNpcVisibility(){
 NpcVisibilityContext out;
 // Cache the validated code-derived storages after the first successful
 // probe (the graphics DLL stays loaded); frame/mask values stay live.
 // A failed probe is not cached, so it retries on the next call.
 static std::uintptr_t engineStorage=0,maskStorage=0;
 if(!engineStorage){
  auto graphics=GetModuleHandleA("EQGraphicsDX9.dll");if(!graphics)return out;
  // Audited RoF2 actor getters: definition +0x174, alpha +0x48,
  // IsInvisible uses actorData (+0xe0) flags +0x5c, and DPVS compares
  // actor +0x44 with the graphics engine's current visibility index.
  constexpr BYTE definition[]={0x8b,0x81,0x74,0x01,0,0,0xc3},alpha[]={0xd9,0x41,0x48,0xc3};
  BYTE def[7]{},a[4]{},dpvs[19]{},invisible[12]{};
  if(!Read(graphics,0x526b0,def)||std::memcmp(def,definition,7)||
     !Read(graphics,0x56460,a)||std::memcmp(a,alpha,4)||
     !Read(graphics,0x39f70,dpvs)||!Read(graphics,0xc4010,invisible))return out;
  constexpr BYTE dpvsHead[]={0x8b,0x41,0x44,0x8b,0x0d},dpvsTail[]={0x3b,0x81,0xe4,0xaf,0,0,0x0f,0x94,0xc0,0xc3};
  constexpr BYTE hiddenTail[]={0x85,0x41,0x5c,0x0f,0x95,0xc0,0xc3};
  std::uintptr_t foundEngine=0,foundMask=0;
  std::memcpy(&foundEngine,dpvs+5,4);std::memcpy(&foundMask,invisible+1,4);
  if(std::memcmp(dpvs,dpvsHead,5)||std::memcmp(dpvs+9,dpvsTail,10)||invisible[0]!=0xa1||
     std::memcmp(invisible+5,hiddenTail,7)||foundEngine!=reinterpret_cast<std::uintptr_t>(graphics)+0x17910c||
     foundMask!=reinterpret_cast<std::uintptr_t>(graphics)+0x174ba4)return out;
  engineStorage=foundEngine;maskStorage=foundMask;
 }
 void* engine=nullptr;
 out.ready=Read(reinterpret_cast<void*>(engineStorage),0,engine)&&Read(engine,0xafe4,out.frame)&&
   Read(reinterpret_cast<void*>(maskStorage),0,out.invisibleMask)&&out.invisibleMask!=0;
 return out;
}
const std::unordered_map<void*,std::string>& TagTextsCached(){
  static std::unordered_map<void*,std::string> cached;
  static ULONGLONG cachedAt=0;
  const auto now=GetTickCount64();
  if(now-cachedAt>=16){cached=GetSpawnTagTexts();cachedAt=now;}
  return cached;
}
const std::unordered_map<void*,float>& TagIconHeightsCached(){
  static std::unordered_map<void*,float> cached;
  static ULONGLONG cachedAt=0;
  const auto now=GetTickCount64();
  if(now-cachedAt>=16){cached=GetSpawnTagIconHeights();cachedAt=now;}
  return cached;
}
bool NpcModelVisible(const HudSpawn& spawn,const ActorFields& actor,const NpcVisibilityContext& visibility){
 if(visibility.ready) return actor.definition&&
   std::isfinite(actor.alpha)&&actor.alpha>0&&
   !(actor.flags&visibility.invisibleMask)&&actor.visibleFrame==visibility.frame&&
   // Race 240 is Teleport Man / TPN_ACTORDEF: Nexus helpers report
   // visible DPVS/alpha and have a definition, but no visible body.
   spawn.race!=127&&spawn.race!=240;
 // Quarm: no DPVS probe; ViewActor invisible bit is the gate.
 return actor.definition&&std::isfinite(actor.alpha)&&actor.alpha>0&&!(actor.flags&0x40000000u);
}
void DrawOverheadBars(void *render,const D3DVIEWPORT8& view,const PlayerSnapshot& player,int pass=0,const NpcVisibilityContext* fixtureVisibility=nullptr) {
  if (!cfg.hpBars && !cfg.manaBars && !cfg.staminaBars) return;
  // All overhead bars draw in the world pass (pass 1), behind native UI
  // and Gusto Chat. The former player-bars overlay pass (pass 2, after
  // UI) is retired per user request (2026-12-24); cfg.playerBarsOverlay
  // is kept only for ini compatibility.
  if (pass == 2) return;
  D3DMATRIX vp{};
  vp=g_viewProj; if(!g_viewProjValid) return;
  auto state=GetClientState();
  void *target=state?state->GetTarget():nullptr;
  const auto& grouped=GroupPlayerIds();
  const float s=cfg.scale;
  const auto visibility=fixtureVisibility?*fixtureVisibility:ReadNpcVisibility();
  const auto& tagIconHeights=TagIconHeightsCached();
  // Zooming the camera out reveals models beyond barRange from the
  // character; extend the effective range by the camera's distance
  // from the local player so their bars stay attached when zoomed out.
  // Camera position comes from Zeal's CameraInfo (ptr var 0x63B928,
  // Position +0x08) — the old RoF2 Display+0x118/+0xBC read is garbage
  // on Quarm and inflated this extension to thousands of units.
  // Cached for 16ms: this used to re-walk the spawns and re-read the
  // local actor every pass.
  static ULONGLONG camCachedAt=0;
  static float camExtra=0;
  const auto camNow=GetTickCount64();
  if(camNow-camCachedAt>=16){
    camCachedAt=camNow; camExtra=0;
    void* camInfo=nullptr;Point camPos{};
    if(const auto var=VA(0x63b928,sizeof(void*)))
      Read(reinterpret_cast<void*>(var),0,camInfo);
    if(camInfo&&Read(camInfo,0x08,camPos)&&
       std::isfinite(camPos.x)&&std::isfinite(camPos.y)&&std::isfinite(camPos.z)){
      for(const auto& ls:hudSpawns){
        if(ls.id!=localId||!ls.actor)continue;
        ActorFields localFields;
        if(ReadActorFields(ls.object,localFields)){
          // Both positions are raw Vec3 memory order (Y,X,Z): magnitude is exact.
          const float d=std::hypot(std::hypot(camPos.x-localFields.position.x,
                                              camPos.y-localFields.position.y),
                                   camPos.z-localFields.position.z);
          if(std::isfinite(d))camExtra=std::clamp(d,0.f,250.f);
        }
        break;
      }
    }
    g_barCamExtra=camExtra;
  }
  const float effectiveRange=cfg.barRange+camExtra;
  const hud::PerfTuning tuning=Tuning();
  const float npcRange=std::min(effectiveRange,
      hud::EffectiveNpcBarRange(cfg.barRange,tuning)+camExtra);
  // Select candidates from snapshot fields only (no memory reads), nearest
  // first. The visibility/actor reads below then run only for bars that
  // will actually draw, and on low-spec machines only for the nearest
  // tuning.maxBarStacks non-exempt stacks. Tiers: 0=self, 1=target,
  // 2=grouped player / own pet, 3=everyone else (capped, nearest first).
  struct BarCandidate{const HudSpawn* spawn=nullptr;float distSq=0;int tier=3;};
  static thread_local std::vector<BarCandidate> candidates;
  candidates.clear();
  const Point playerPos{player.x,player.y,player.z};
  for (const auto &e:hudSpawns) {
    // Pass 1 (world) draws every bar type (see pass==2 return above).
    if ((e.id==localId && !cfg.barSelf) ||
        (e.owner ? !cfg.barPets : e.type==0 ? !cfg.barPlayers : !cfg.barNpcs) ||
        (cfg.barsTargetOnly && e.object!=target))
      continue;
    // Zeal is_hp_updated: overhead HP bars on NPCs/pets only for the
    // current target and pets of self/group members (self/group players
    // are handled by the player toggles above). Without this, every NPC
    // in range gets a bar.
    if(e.type!=0 && !(e.object==target ||
        (e.owner!=0 && (e.owner==localId || grouped.contains(e.owner)))))
      continue;
    const bool isTarget=e.object==target;
    const float range=(isTarget||e.type==0)?effectiveRange:npcRange;
    const float distSq=hud::DistanceSq(e.position,playerPos);
    if(!std::isfinite(distSq)||distSq>range*range)continue;
    const bool anyResource=
      (cfg.hpBars&&hud::ResourceRatio(e.hp,e.hpMax)>=0)||
      (cfg.manaBars&&hud::ShowManaBar(e.type==0,e.id==localId,grouped.contains(e.id))&&hud::ResourceRatio(e.mana,e.manaMax)>=0)||
      (cfg.staminaBars&&hud::ShowStaminaBar(e.type==0)&&hud::ResourceRatio(e.stamina,e.staminaMax)>=0);
    if(!anyResource)continue;
    const int tier=e.id==localId?0:isTarget?1:
      ((e.type==0&&grouped.contains(e.id))||(e.owner&&e.owner==localId))?2:3;
    candidates.push_back({&e,distSq,tier});
  }
  // Nearest-first ordering only matters when stacks must be trimmed;
  // in uncrowded scenes (and on full-spec machines) snapshot order is
  // fine and sorting every frame is wasted work on low-core CPUs.
  if(tuning.maxBarStacks>0){
    int exempt=0;
    for(const auto& c:candidates)if(c.tier<3)++exempt;
    if(int(candidates.size())>tuning.maxBarStacks+exempt){
      std::sort(candidates.begin(),candidates.end(),[](const BarCandidate& a,const BarCandidate& b){
        return a.tier!=b.tier?a.tier<b.tier:a.distSq<b.distSq;});
      int kept=0;
      std::erase_if(candidates,[&](const BarCandidate& c){
        if(c.tier<3)return false;
        return kept++>=tuning.maxBarStacks;});
    }
  }
  const std::vector<HudOccRect> occRects = HudNativeOccluderRects(); // native UI windows: HP bars never paint over them
  // Draw depth-tested bars (NPC/pet) first, then player bars:
  // Canvas::Depth flushes the vertex buffer on every switch, and raw
  // spawn order interleaves the two constantly in a crowd.
  auto drawOne=[&](const BarCandidate& cand){
    const auto& e=*cand.spawn;
    std::uint32_t actual=0;
    { std::uint16_t actualW=0; if(!Read(e.object,0x94,actualW)||actualW!=e.id)return; }
    ActorFields actorFields;
    if(!ReadActorFields(e.object,actorFields))return;
    if(e.type!=0 && !NpcModelVisible(e,actorFields,visibility))return;
    float x=0,y=0,depth=0;
    if(!ScreenHeadPoint(actorFields.position,e.height,vp,view,x,y,&depth))return;
    canvas.Depth(true,depth); // all overhead bars depth-tested (player bars included)
    const bool allowMana=cfg.manaBars && hud::ShowManaBar(e.type==0,e.id==localId,grouped.contains(e.id));
    const bool allowStamina=cfg.staminaBars && hud::ShowStaminaBar(e.type==0);
    float stack=0;int rows=0;float gap=cfg.barRpg?7.f:3.f;
    auto account=[&](int resource,bool enabled,int current,int maximum){if(enabled && hud::ResourceRatio(current,maximum)>=0){stack+=cfg.barHeights[resource]+gap;++rows;}};
    const int hpResource=e.type==0?0:3;
    account(hpResource,cfg.hpBars,e.hp,e.hpMax);account(1,allowMana,e.mana,e.manaMax);account(2,allowStamina,e.stamina,e.staminaMax);
    if(rows)stack-=gap;
    float lift=std::max(36.f,stack+2);
    // Pet nameplates carry an extra "(owner's pet)" line under the
    // (possibly >>bracketed<<) name; lift pet bars by one line so the
    // bar clears both lines instead of crossing the owner caption.
    if(e.owner && cfg.petOwnerNames)lift+=16.f;
    // Bars stay visible on tagged spawns but never cover the tag icon:
    // lift the stack above the icon's projected top (plus a small gap).
    {
      const auto iconIt=tagIconHeights.find(e.actor);
      const float iconHeight=iconIt==tagIconHeights.end()?0:iconIt->second;
      if(iconHeight>0){
        const float topZ=actorFields.position.z+e.height+kTagIconBaseOffset+iconHeight;
        float clip[4]{};
        for(int c=0;c<4;++c)
          clip[c]=actorFields.position.x*vp.m[0][c]+actorFields.position.y*vp.m[1][c]+topZ*vp.m[2][c]+vp.m[3][c];
        if(std::isfinite(clip[1])&&std::isfinite(clip[3])&&clip[3]>0.01f){
          const float topY=view.Y+(1.f-clip[1]/clip[3])*float(view.Height)*0.5f;
          const float neededPx=(y-topY)+8.f;
          if(neededPx>lift*s)lift=neededPx/s;
        }
      }
    }
    y-=lift*s;
    {
      const float halfW = (std::max({cfg.barWidths[hpResource], cfg.barWidths[1], cfg.barWidths[2]}) * s) / 2 + 3 * s;
      if (HudRectBlockedByNativeUI(occRects, x - halfW, y, x + halfW, y + stack * s)) return; // behind a native UI window
    }
    auto bar=[&](int resource,bool enabled,int value,int maximum,std::uint32_t color) {
      const float w=cfg.barWidths[resource]*s,h=cfg.barHeights[resource]*s;
      const float ratio=hud::ResourceRatio(value,maximum);
      if (!enabled||ratio<0) return;
      if(cfg.barRpg){
        canvas.Rect(x-w/2-3*s,y-3*s,w+6*s,h+6*s,0xe8000000);
        canvas.Rect(x-w/2-2*s,y-2*s,w+4*s,h+4*s,0xff5b4329);
        canvas.Line(x-w/2-2*s,y-2*s,x+w/2+2*s,y-2*s,0xffc6a468,s);
        canvas.Line(x-w/2-2*s,y+h+2*s,x+w/2+2*s,y+h+2*s,0xff32271e,s);
        for(int side:{-1,1}){float xx=x+side*(w/2+3*s);canvas.Line(xx-2*s,y+h/2,xx,y-2*s,0xffad8a52,s);canvas.Line(xx,y-2*s,xx+2*s,y+h/2,0xffad8a52,s);canvas.Line(xx-2*s,y+h/2,xx,y+h+2*s,0xff6d5031,s);canvas.Line(xx,y+h+2*s,xx+2*s,y+h/2,0xff6d5031,s);}
      }else canvas.Rect(x-w/2-s,y-s,w+2*s,h+2*s,0xe6000000);
      canvas.Rect(x-w/2,y,w,h,0xd92e394c);
      if (ratio>0) canvas.Rect(x-w/2,y,w*ratio,h,color);
      if(cfg.barRpg && ratio>0){canvas.Rect(x-w/2,y,w*ratio,std::min(s,h*.2f),0x40ffffff);canvas.Rect(x-w/2,y+h-s,w*ratio,s,0x55000000);}
      y+=h+(cfg.barRpg?7:3)*s;
    };
    bar(hpResource,cfg.hpBars,e.hp,e.hpMax,e.type==0?cfg.hpColor:cfg.npcHpColor);
    bar(1,cfg.manaBars && hud::ShowManaBar(e.type==0,e.id==localId,grouped.contains(e.id)),e.mana,e.manaMax,cfg.manaColor);
    bar(2,cfg.staminaBars && hud::ShowStaminaBar(e.type==0),e.stamina,e.staminaMax,cfg.staminaColor);
  };
  for(bool depthPass:{true,false})
    for(const auto& cand:candidates)
      if((cand.spawn->type!=0)==depthPass)drawOne(cand);
  canvas.Depth(false);
}
// Tag text rides with the tag icon: drawn in the larger font just
// under the icon mesh in the world pass, instead of inside the
// nameplate sprite where stacked lines overlap the name.
void DrawTagTexts(void* render,const D3DVIEWPORT8& view){
  g_tagArrowQueued=0;
  const auto& texts=TagTextsCached();
  static thread_local std::unordered_map<void*,std::uint32_t> cachedColors;
  static ULONGLONG colorsCachedAt=0;
  const auto nowMs=GetTickCount64();
  if(nowMs-colorsCachedAt>=16){cachedColors=GetSpawnTagColors();colorsCachedAt=nowMs;}
  const bool modelsOn=GetTagDisplayOptions().models;
  if(texts.empty()&&(!modelsOn||cachedColors.empty()))return;
  D3DMATRIX vp{};
  vp=g_viewProj; if(!g_viewProjValid)return;
  auto* device=static_cast<IDirect3DDevice8*>(render);
  if(modelsOn&&device&&!g_tagArrows)g_tagArrows=std::make_unique<TagArrows>(*device);
  // Self raw position (Y,X order) for Zeal bearing computation.
  float selfRawA=0,selfRawB=0;bool haveSelf=false;
  for(const auto& e:hudSpawns)if(e.id==localId){selfRawA=e.position.y;selfRawB=e.position.x;haveSelf=true;break;}
  for(const auto& e:hudSpawns){
    const auto textIt=texts.find(e.actor);
    const auto colorIt=cachedColors.find(e.actor);
    if(textIt==texts.end()&&colorIt==cachedColors.end())continue;
    Point wp{};float wh=0;
    const bool haveWp=WorldPosition(e.object,wp,wh);
    float iconH=0;bool willQueue=false;
    if(modelsOn&&colorIt!=cachedColors.end()&&g_tagArrows&&haveWp){
      const std::uint32_t entryColor=colorIt->second;
      const auto shape=entryColor==TagPaw?TagArrows::Shape::Paw
                       :entryColor==TagStop?TagArrows::Shape::Octagon
                                            :TagArrows::Shape::Arrow;
      iconH=shape==TagArrows::Shape::Paw?2.3f:shape==TagArrows::Shape::Octagon?2.5f:4.f;
      const std::uint32_t argb=entryColor==TagNameplate?GetNameplateTagColor(e.object):entryColor;
      float bearing=0;
      if(shape!=TagArrows::Shape::Arrow&&haveSelf)
        bearing=std::atan2(wp.x-selfRawA,wp.y-selfRawB); // Zeal get_bearing (raw coords)
      wp.z+=kTagIconBaseOffset+(textIt!=texts.end()?2.f:0.f);
      g_tagArrows->QueueTagShape(wp,argb,shape,bearing);
      willQueue=true;
    }
    if(textIt==texts.end()||e.type!=1)continue;
    float x=0,y=0,depth=0;
    if(willQueue){
      // Label above the icon top (icon base at dagZ+1.5[+2], mesh extends iconH up).
      if(!ScreenHeadPoint(wp,iconH+2.5f,vp,view,x,y,&depth))continue;
      canvas.Depth(true,depth);
      canvas.Text(x,y-2.f*cfg.scale,textIt->second,0xffffffffu,2,cfg.scale,true);
      continue;
    }
    ActorFields actorFields;
    if(!ReadActorFields(e.object,actorFields))continue;
    if(!ScreenHeadPoint(actorFields.position,e.height,vp,view,x,y,&depth))continue;
    // Depth-test tag text like NPC bars so it is occluded by meshes and
    // walls instead of drawing over geometry.
    canvas.Depth(true,depth);
    canvas.Text(x,y+4.f*cfg.scale,textIt->second,0xffffffffu,2,cfg.scale,true);
  }
  if(modelsOn&&g_tagArrows)g_tagArrows->FlushQueueToScreen();
  canvas.Depth(false);
}
void LoadMap(const std::string &name) {
  map = {};
  externalMapData.reset();
  mapZone = name;
  if (!hud::ValidZoneName(name))
    return;
  wchar_t path[32768]{};
  DWORD size = GetModuleFileNameW(game, path, 32768);
  if (!size || size >= 32768)
    return;
  auto dir = std::filesystem::path(path).parent_path() / L"maps";
  for (int layer = 0; layer < 4; ++layer) {
    auto file =
        dir / (name + (layer ? "_" + std::to_string(layer) : "") + ".txt");
    std::error_code ec;
    auto bytes = std::filesystem::file_size(file, ec);
    if (ec || bytes > 16 * 1024 * 1024)
      continue;
    std::ifstream in(file, std::ios::binary);
    if (!in)
      continue;
    std::string data(std::istreambuf_iterator<char>(in), {});
    auto parsed = hud::ParseMap(data, layer);
    map.lines.insert(map.lines.end(), parsed.lines.begin(), parsed.lines.end());
    map.labels.insert(map.labels.end(), parsed.labels.begin(),
                      parsed.labels.end());
  }
  externalMapData=std::make_shared<const hud::Map>(map);
  if (map.lines.empty())
    lastError =
        "No map lines: install zone .txt files in the client's maps folder";
}
void PublishExternalMap(const PlayerSnapshot& player,bool force) {
  if (!force && (!ExternalMapWindow() || ExternalMapIconic())) return;
  static ULONGLONG published=0;
  const auto now=GetTickCount64(); if(!force && now-published<ULONGLONG(Tuning().externalMapPublishMs))return; published=now;
  ExternalMapState out;
  out.map=externalMapData; out.zone=zoneName;
  out.paintMs=Tuning().externalMapPaintMs;
  out.player={player.x,player.y,player.z}; out.heading=player.heading;
  out.arrowScale=cfg.arrowScale;out.layers=cfg.layers;out.labels=cfg.labels;
  out.autoZ=cfg.autoZ;out.above=float(cfg.above);out.below=float(cfg.below);
  const auto& group=GroupPlayerIds();
  const auto& raidNames=RaidPlayerNames();
  std::unordered_map<std::uint32_t,std::string> spawnNames;
  if (cfg.raid) for (const auto& s:hudSpawns) spawnNames.emplace(s.id,s.name);
  for (const auto& e:hudSpawns) {
    if (e.id==localId) continue;
    const bool pet=e.owner!=0;
    if (pet) {
      if (!cfg.pets || !e.ownerIsPlayer) continue;
      bool ownerOk = e.owner==localId || (cfg.group && group.contains(e.owner));
      if (!ownerOk && cfg.raid) {
        const auto oit = spawnNames.find(e.owner);
        ownerOk = oit != spawnNames.end() && raidNames.contains(oit->second);
      }
      if (!ownerOk) continue;
    } else {
      if (e.type!=0) continue;
      if (!((cfg.group && group.contains(e.id)) || (cfg.raid && raidNames.contains(e.name)))) continue;
    }
    const auto sm=SmoothSpawn(e,now);
    out.markers.push_back({{-sm.x,-sm.y,e.position.z},sm.heading,
      pet?0xffc9a477u:hud::PlayerArrowColor(e.id)});
  }
  UpdateExternalMap(std::move(out));
}
void DrawZone(float cx, float cy, float radius, float range,
              const PlayerSnapshot &player, bool rotating, bool circle,
              float halfW = 0, float halfH = 0) {
  const Point me{player.x, player.y, player.z};
  // Precompute the rotation once per frame instead of cos/sin per map line.
  const float projScale = radius / std::max(range, 1.f);
  const float projAngle = rotating ? player.heading * 2 * hud::Pi / 512.f : 0;
  const float projCos = std::cos(projAngle), projSin = std::sin(projAngle);
  auto project = [&](Point p) {
    float px = (p.x + me.x) * projScale, py = (p.y + me.y) * projScale;
    return Point{px * projCos - py * projSin, px * projSin + py * projCos, p.z};
  };
  auto clip = [&](Point &a, Point &b) {
    return circle ? hud::ClipCircle(a, b, radius)
                  : hud::ClipRect(a, b, halfW, halfH);
  };
  auto pointInside = [&](Point p) {
    return circle ? std::hypot(p.x, p.y) < radius - 5
                  : std::fabs(p.x) < halfW - 5 && std::fabs(p.y) < halfH - 5;
  };
  // Cache the static line/label vertices keyed by the quantized view
  // (position step chosen so a cache step is sub-pixel at this range).
  // Player/pet arrows below are drawn live and are not cached.
  struct ZoneCache {
    bool valid=false;
    float cx=0,cy=0,radius=0,range=0,halfW=0,halfH=0,scale=0;
    float buildX=0,buildY=0; // exact player pos the cache was built at
    float buildHeading=0; // exact heading the cache was built at (rotation reuse)
    long long qx=0,qy=0,qz=0;
    int headingQ=0,layers=0,above=0,below=0;
    bool rotating=false,circle=false,labels=false,autoZ=false;
    std::string zone;
    std::size_t lineCount=0,labelCount=0;
    std::vector<Vertex> vertices;
  };
  static ZoneCache zoneCache;
  const float posStep=std::max(range/float(std::max(1,Tuning().mapPosStepDivisor)),0.5f);
  const long long qx=std::llround(player.x/posStep);
  const long long qy=std::llround(player.y/posStep);
  const long long qz=std::llround(player.z/5.f);
  const int headingQ=rotating?int(std::llround(player.heading)):0;
  // Circular views can reuse the cache across heading changes by
  // rotating the cached vertices (the clip disk is rotation-invariant),
  // instead of rescanning/rebuilding every heading step while turning.
  float headingDelta=0;
  if(rotating&&zoneCache.valid){
    headingDelta=player.heading-zoneCache.buildHeading;
    while(headingDelta>256.f)headingDelta-=512.f;
    while(headingDelta<-256.f)headingDelta+=512.f;
  }
  const bool headingOk=!rotating||zoneCache.headingQ==headingQ||
      (circle&&std::fabs(headingDelta)<=64.f);
  const bool cacheHit=zoneCache.valid&&zoneCache.cx==cx&&zoneCache.cy==cy&&
    zoneCache.radius==radius&&zoneCache.range==range&&
    zoneCache.halfW==halfW&&zoneCache.halfH==halfH&&zoneCache.scale==cfg.scale&&
    zoneCache.qx==qx&&zoneCache.qy==qy&&zoneCache.qz==qz&&
    headingOk&&zoneCache.layers==cfg.layers&&
    zoneCache.above==cfg.above&&zoneCache.below==cfg.below&&
    zoneCache.rotating==rotating&&zoneCache.circle==circle&&
    zoneCache.labels==cfg.labels&&zoneCache.autoZ==cfg.autoZ&&
    zoneCache.zone==mapZone&&zoneCache.lineCount==map.lines.size()&&
    zoneCache.labelCount==map.labels.size();
  const std::size_t vertsBegin=canvas.VertexCount();
  const unsigned flushesBegin=canvas.FlushCount();
  bool cached=false;
  if(cacheHit){
    // Translate the cached lines by the exact movement since the cache
    // was built, so the map scrolls smoothly with the player instead of
    // stepping at each quantization boundary.
    const float deltaX=player.x-zoneCache.buildX;
    const float deltaY=player.y-zoneCache.buildY;
    const float offsetX=projScale*(deltaX*projCos-deltaY*projSin);
    const float offsetY=projScale*(deltaX*projSin+deltaY*projCos);
    float cosD=1,sinD=0;
    if(rotating&&circle&&headingDelta!=0.f){
      const float ang=headingDelta*2*hud::Pi/512.f;
      cosD=std::cos(ang);sinD=std::sin(ang);
    }
    canvas.AppendCachedVertices(zoneCache.vertices,offsetX,offsetY,cosD,sinD,cx,cy);
    cached=true;
  } else {
  // Map-space cull before projecting: on cache misses (moving/rotating)
  // most zone lines are far outside the visible range, and this scan
  // repeats every rebuild. Circle range maps 1:1 to world range; rect
  // views use the corner distance.
  const float cullRange=range*(circle?1.f:std::hypot(halfW,halfH)/std::max(radius,1.f));
  for (const auto &l : map.lines) {
    if (!(cfg.layers & (1 << l.layer)))
      continue;
    if(!hud::SegmentNearCenter(l.a,l.b,{player.x,player.y,0},cullRange))continue;
    Point a = project(l.a), b = project(l.b);
    if (!clip(a, b))
      continue;
    auto color = l.color;
    if ((color & 0xffffff) == 0)
      color = 0xffc6ccd6;
    float alpha = hud::HeightAlpha((l.a.z + l.b.z) / 2, player.z, cfg.autoZ,
                                   float(cfg.above), float(cfg.below));
    canvas.Line(cx + a.x, cy + a.y, cx + b.x, cy + b.y, Alpha(color, alpha),
                std::max(1.5f, radius / 90));
  }
  if (!circle && cfg.labels)
    for (const auto &l : map.labels) {
      if (!(cfg.layers & (1 << l.layer)))
        continue;
      if(!hud::SegmentNearCenter(l.p,l.p,{player.x,player.y,0},cullRange))continue;
      auto p = project(l.p);
      if (!pointInside(p))
        continue;
      float alpha = hud::HeightAlpha(l.p.z, player.z, cfg.autoZ,
                                     float(cfg.above), float(cfg.below));
      canvas.Text(cx + p.x, cy + p.y, l.text,
                  Alpha((l.color & 0xffffff) ? l.color : TextColor, alpha), 0,
                  cfg.scale, true);
    }
  } // else (cache miss: lines/labels drawn above)
  if(!cached){
    if(canvas.FlushCount()==flushesBegin&&canvas.VertexCount()>=vertsBegin){
      zoneCache={};
      zoneCache.valid=true;zoneCache.cx=cx;zoneCache.cy=cy;
      zoneCache.radius=radius;zoneCache.range=range;
      zoneCache.halfW=halfW;zoneCache.halfH=halfH;zoneCache.scale=cfg.scale;
      zoneCache.buildX=player.x;zoneCache.buildY=player.y;
      zoneCache.buildHeading=player.heading;
      zoneCache.qx=qx;zoneCache.qy=qy;zoneCache.qz=qz;
      zoneCache.headingQ=headingQ;zoneCache.layers=cfg.layers;
      zoneCache.above=cfg.above;zoneCache.below=cfg.below;
      zoneCache.rotating=rotating;zoneCache.circle=circle;
      zoneCache.labels=cfg.labels;zoneCache.autoZ=cfg.autoZ;
      zoneCache.zone=mapZone;zoneCache.lineCount=map.lines.size();
      zoneCache.labelCount=map.labels.size();
      zoneCache.vertices=canvas.ExtractVertices(vertsBegin);
    }else{
      zoneCache.valid=false;
    }
  }
  const auto& groupIds=GroupPlayerIds();
  const auto& raidNames=RaidPlayerNames();
  std::unordered_map<std::uint32_t,std::string> spawnNames;
  if (cfg.raid) for (const auto& s:hudSpawns) spawnNames.emplace(s.id,s.name);
  auto arrow=[&](Point p,float heading,std::uint32_t color,float size) {
    auto v=hud::HeadingArrow({cx+p.x,cy+p.y},heading-(rotating?player.heading:0),size);
    canvas.Tri(canvas.V(v[0].x,v[0].y,color),canvas.V(v[1].x,v[1].y,color),canvas.V(v[2].x,v[2].y,color));
  };
  const auto motionNow=GetTickCount64();
  for (const auto &e:hudSpawns) {
    if (e.id==localId) continue;
    const bool pet=e.owner!=0;
    if (pet) {
      if (!cfg.pets || !e.ownerIsPlayer) continue;
      bool ownerOk = e.owner==localId || (cfg.group && groupIds.contains(e.owner));
      if (!ownerOk && cfg.raid) {
        const auto oit = spawnNames.find(e.owner);
        ownerOk = oit != spawnNames.end() && raidNames.contains(oit->second);
      }
      if (!ownerOk) continue;
    } else {
      if (e.type!=0) continue;
      if (!((cfg.group && groupIds.contains(e.id)) || (cfg.raid && raidNames.contains(e.name)))) continue;
    }
    const auto sm=SmoothSpawn(e,motionNow);
    auto p=project({-sm.x,-sm.y,e.position.z});
    if (!pointInside(p)) continue;
    auto color=pet ? 0xffc9a477u : hud::PlayerArrowColor(e.id);
    arrow(p,sm.heading,color,7*cfg.scale*cfg.arrowScale);
  }
  arrow({0,0},player.heading,Accent,9*cfg.scale*cfg.arrowScale);
}
void RingButton(float x, float y, const char *text, int action) {
  float r = 12 * cfg.scale;
  bool hover = std::hypot(float(mouse.x) - x, float(mouse.y) - y) <= r;
  canvas.Circle(x, y, r, 0xf20e1117, true);
  canvas.Circle(x, y, r, Alpha(Accent, hover ? .9f : .35f), false,
                1.5f * cfg.scale);
  canvas.Text(x, y - 9 * cfg.scale, text, hover ? Accent : TextColor, 1,
              cfg.scale, true, false);
  buttons.push_back({x - r, y - r, r * 2, r * 2, action});
}
// Exp/hour + server-tick bar: its own draggable panel (action 192),
// separated from the minimap. Visibility still follows the existing
// expRateShow / tickBar toggles.
void DrawExpBar(const D3DVIEWPORT8 &view) {
  if (!cfg.expRateShow && !cfg.tickBar) return;
  const float s = cfg.scale;
  const float w = 110 * s;
  float h = 4 * s;
  if (cfg.expRateShow) h += 18 * s;
  if (cfg.tickBar) h += 10 * s;
  const float x = std::clamp(cfg.expBarX, 0.f, std::max(0.f, float(view.Width) - w));
  const float y = std::clamp(cfg.expBarY, 0.f, std::max(0.f, float(view.Height) - h));
  canvas.Rect(x - 2 * s, y - 2 * s, w + 4 * s, h + 4 * s, Panel);
  float cy = y;
  if (cfg.expRateShow) {
    const double rate = expTracker.PointsPerHour(GetTickCount64());
    {
      char text[64];
      std::snprintf(text, sizeof(text), "%.0f exp/hr", rate);
      canvas.Text(x + w / 2, cy + 2 * s, text, 0xff9fd8ff, 0, s, true);
    }
    cy += 18 * s;
  }
  if (cfg.tickBar) {
    const double frac = tickTracker.CycleFraction(GetTickCount64());
    if (frac >= 0) {
      const float bw = 100 * s, bx = x + (w - bw) / 2, by = cy + 3 * s;
      canvas.Rect(bx, by, bw, 5 * s, 0xff2e394c);
      if (frac > 0) canvas.Rect(bx, by, bw * float(frac), 5 * s, 0xff7ac7ff);
    }
    cy += 10 * s;
  }
  buttons.push_back({x - 2 * s, y - 2 * s, w + 4 * s, h + 4 * s, 192});
}
void DrawMinimap(const PlayerSnapshot &player, const D3DVIEWPORT8 &view) {
  float s = cfg.scale;
  if (cfg.x < 0)
    cfg.x = std::max(0.f, float(view.Width) - 220 * s);
  cfg.x = std::clamp(cfg.x, 0.f, std::max(0.f, float(view.Width) - 200 * s));
  cfg.y = std::clamp(cfg.y, 0.f, std::max(0.f, float(view.Height) - 248 * s));
  mapCX = cfg.x + 100 * s;
  mapCY = cfg.y + 116 * s;
  mapR = 86 * s;
  auto name = canvas.Fit(zoneName, 176 * s, 0, s);
  canvas.Text(mapCX, cfg.y + 4 * s, name, 0xfff7faff, 0, s, true);
  canvas.Circle(mapCX + s, mapCY + 3 * s, mapR + 2 * s, 0x32000000, true);
  canvas.Circle(mapCX, mapCY, mapR, Panel, true);
  canvas.Circle(mapCX, mapCY, mapR, 0x0effffff, false, 1);
  DrawZone(mapCX, mapCY, mapR, hud::MapRanges[cfg.zoom], player, cfg.rotate,
           true);
  canvas.Circle(mapCX, mapCY, mapR, Alpha(Accent, .35f), false, 1.5f * s);
  float a = cfg.rotate ? player.heading * 2 * hud::Pi / 512 : 0,
        nx = mapCX + std::sin(a) * mapR, ny = mapCY - std::cos(a) * mapR;
  canvas.Circle(nx, ny, 10 * s, 0xff0e1117, true);
  canvas.Circle(nx, ny, 10 * s, Alpha(Danger, .9f), false, 1.5f * s);
  canvas.Text(nx, ny - 6.5f * s, "N", Danger, 0, s, true, false);
  RingButton(mapCX + std::cos(35 * hud::Pi / 180) * (mapR + 2 * s),
             mapCY + std::sin(35 * hud::Pi / 180) * (mapR + 2 * s), "+", 1);
  RingButton(mapCX + std::cos(58 * hud::Pi / 180) * (mapR + 2 * s),
             mapCY + std::sin(58 * hud::Pi / 180) * (mapR + 2 * s), "-", 2);
  BYTE hour = 0, minute = 0;
  auto world = Global(WorldData, 8);
  if (Read(world, 4, hour) && Read(world, 5, minute) && hour >= 1 &&
      hour <= 24 && minute < 60) {
    int h = (int(hour) + 23) % 24;
    char text[32];
    std::snprintf(text, sizeof(text), "%d:%02u %s", h % 12 ? h % 12 : 12,
                  unsigned(minute), h < 12 ? "AM" : "PM");
    canvas.Text(mapCX, mapCY + mapR + 11 * s, text, 0xfff7faff, 0, s, true);
  }

  if (MapHit(float(mouse.x), float(mouse.y)) && !menu) {
    const float w = 290 * s, h = 62 * s;
    const float x = std::clamp(float(mouse.x) + 14 * s, 0.f,
                               std::max(0.f, float(view.Width) - w));
    const float y = std::clamp(float(mouse.y) + 18 * s, 0.f,
                               std::max(0.f, float(view.Height) - h));
    canvas.Rect(x, y, w, h, 0xf20e1117);
    canvas.Text(x + 8*s, y + 5*s, zoneName, TextColor, 0, s);
    canvas.Text(x + 8*s, y + 23*s, "Hold: map   Wheel: zoom (range " +
                std::to_string(int(hud::MapRanges[cfg.zoom])) + ")", TextColor, 0, s);
    canvas.Text(x + 8*s, y + 41*s, cfg.rotate ? "Right-click: north up" :
                "Right-click: turn with the player", TextColor, 0, s);
  }
}
void DrawFullMap(const PlayerSnapshot &player, const D3DVIEWPORT8 &view) {
  float s = cfg.scale;
  if (!cfg.mapWindowed) {
    float w = std::min(720.f * s, float(view.Width) - 40),
          h = std::min(580.f * s, float(view.Height) - 40),
          x = (view.Width - w) / 2, y = (view.Height - h) / 2;
    fullMapBounds = {x, y, w, h, 0};
    // Fully transparent expanded map: no panel, border or captions, just
    // the zone lines/labels and arrows over the game view. The invisible
    // close button area (top-right) and Escape still close it.
    buttons.push_back({x + w - 40, y, 40, 32 * s, 40});
    DrawZone(x + w / 2, y + h / 2 + 12 * s, std::min(w, h) / 2 - 30 * s,
             hud::MapRanges[cfg.zoom] * 2, player, false, false, w / 2 - 14 * s,
             h / 2 - 42 * s);
    return;
  }
  // Windowed expanded map: movable panel (drag the title bar, resize at
  // the bottom-right corner) with an optional frame. Without a frame the
  // top edge drags and the corner resizes, with a subtle grip drawn.
  float w = std::clamp(cfg.mapWinW, 220.f, float(view.Width) - 20),
        h = std::clamp(cfg.mapWinH, 180.f, float(view.Height) - 20);
  if (cfg.mapWinX < 0 || cfg.mapWinY < 0) {
    cfg.mapWinX = (float(view.Width) - w) / 2;
    cfg.mapWinY = (float(view.Height) - h) / 2;
  }
  cfg.mapWinX = std::clamp(cfg.mapWinX, 0.f, std::max(0.f, float(view.Width) - 60));
  cfg.mapWinY = std::clamp(cfg.mapWinY, 0.f, std::max(0.f, float(view.Height) - 60));
  const float x = cfg.mapWinX, y = cfg.mapWinY;
  const float titleH = cfg.mapFrame ? 22 * s : 0;
  {
    static bool panelDrag = false, panelResize = false, prevLeft = false;
    static float dragOffX = 0, dragOffY = 0;
    const bool leftDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    const float mx = float(mouse.x), my = float(mouse.y);
    const bool inTitle = cfg.mapFrame && mx >= x && mx < x + w && my >= y && my < y + titleH;
    const bool inTopEdge = !cfg.mapFrame && mx >= x && mx < x + w && my >= y && my < y + 10 * s;
    const bool inCorner = mx >= x + w - 16 * s && mx < x + w && my >= y + h - 16 * s && my < y + h;
    if (leftDown && !prevLeft) {
      if (inCorner) panelResize = true;
      else if (inTitle || inTopEdge) { panelDrag = true; dragOffX = mx - cfg.mapWinX; dragOffY = my - cfg.mapWinY; }
    }
    if (panelDrag && leftDown) { cfg.mapWinX = mx - dragOffX; cfg.mapWinY = my - dragOffY; }
    if (panelResize && leftDown) {
      cfg.mapWinW = std::clamp(mx - cfg.mapWinX, 220.f, 4000.f);
      cfg.mapWinH = std::clamp(my - cfg.mapWinY, 180.f, 4000.f);
    }
    if (!leftDown && (panelDrag || panelResize)) { panelDrag = panelResize = false; Save(); }
    prevLeft = leftDown;
  }
  fullMapBounds = {x, y, w, h, 0};
  if (cfg.mapFrame) {
    canvas.Rect(x + 2 * s, y + 3 * s, w, h, 0x66000000);
    const std::uint32_t panelFill=(std::uint32_t(std::clamp(cfg.mapOpacity,.1f,1.f)*255.f)<<24)|0x12151cu;
    canvas.Rect(x, y, w, h, panelFill);
    canvas.Line(x, y, x + w, y, Accent, 2 * s);
    canvas.Line(x, y, x, y + h, Accent, 1.5f * s);
    canvas.Line(x + w, y, x + w, y + h, Accent, 1.5f * s);
    canvas.Line(x, y + h, x + w, y + h, Accent, 1.5f * s);
    canvas.Text(x + 10 * s, y + 4 * s, "Map", Accent, 0, s);
    canvas.Text(x + w - 24 * s, y + 3 * s, "X", Danger, 1, s);
    buttons.push_back({x + w - 30 * s, y, 30 * s, 26 * s, 40});
  }
  buttons.push_back({x + w - 40, y, 40, 32 * s, 40});
  // Resize grip at the bottom-right corner.
  const std::uint32_t gripColor = cfg.mapFrame ? Accent : 0x80ffffffu;
  canvas.Line(x + w - 12 * s, y + h - 2 * s, x + w - 2 * s, y + h - 12 * s, gripColor, 1.5f * s);
  canvas.Line(x + w - 8 * s, y + h - 2 * s, x + w - 2 * s, y + h - 8 * s, gripColor, 1.5f * s);
  const float ix = x + 8 * s, iy = y + titleH + 6 * s;
  const float iw = std::max(40.f, w - 16 * s), ih = std::max(40.f, h - titleH - 14 * s);
  DrawZone(ix + iw / 2, iy + ih / 2 + 6 * s, std::min(iw, ih) / 2 - 18 * s,
           hud::MapRanges[cfg.zoom] * 2, player, false, false, iw / 2 - 8 * s,
           ih / 2 - 24 * s);
}
void DrawMenu(const D3DVIEWPORT8 &view) {
  const float s=std::min(cfg.scale,std::max(.5f,(float(view.Height)-20)/700.f));
  menuW=380*s; menuH=720*s;
  menuX=std::clamp(cfg.x-menuW-10*s,10.f,std::max(10.f,float(view.Width)-menuW-10));
  menuY=std::clamp(cfg.y,10.f,std::max(10.f,float(view.Height)-menuH-10));
  const float x=menuX; float y=menuY;
  canvas.Rect(x+3*s,y+4*s,menuW,menuH,0x66000000);
  canvas.Rect(x,y,menuW,menuH,0xfa12151c);
  canvas.Line(x,y,x+menuW,y,Accent,2*s);
  canvas.Text(x+14*s,y+10*s,"Gusto settings",Accent,1,s);
  canvas.Text(x+menuW-24*s,y+10*s,"X",Danger,1,s);
  buttons.push_back({x+menuW-36*s,y,36*s,36*s,3});
  y+=40*s;
  const char* pages[]={"Map","Combat","Bars","Nameplates","Camera","Tags","Death / FD","Pipes","Chat","Colors","Misc.","Misc.2"};
  for (int i=0;i<12;++i) {
    float bx=x+10*s+(i%4)*90*s,by=y+(i/4)*29*s;
    canvas.Rect(bx,by,86*s,25*s,menuPage==i?0xff2b4059:0xff202936);
    canvas.Text(bx+6*s,by+5*s,pages[i],menuPage==i?Accent:TextColor,0,s);
    buttons.push_back({bx,by,86*s,25*s,i==8?140:i==9?141:i==10?142:i==11?143:100+i});
  }
  y+=100*s;
  auto row=[&](const char* label,bool on,int action) {
    canvas.Rect(x+14*s,y+3*s,13*s,13*s,on?Accent:0xff2e394c);
    canvas.Text(x+36*s,y,label,TextColor,0,s);
    buttons.push_back({x+10*s,y-2*s,menuW-20*s,22*s,action}); y+=22*s;
  };
  auto adjust=[&](std::string label,int minus,int plus) {
    canvas.Text(x+14*s,y,label,TextColor,0,s);
    canvas.Text(x+menuW-65*s,y,"-",Accent,1,s);
    canvas.Text(x+menuW-32*s,y,"+",Accent,1,s);
    buttons.push_back({x+menuW-80*s,y-2*s,30*s,21*s,minus});
    buttons.push_back({x+menuW-46*s,y-2*s,30*s,21*s,plus}); y+=23*s;
  };
  auto action=[&](const char* label,int id) {
    canvas.Text(x+14*s,y+3*s,label,Accent,0,s);
    buttons.push_back({x+10*s,y-2*s,menuW-20*s,24*s,id}); y+=25*s;
  };
  auto header=[&](const char* label){
    canvas.Text(x+14*s,y,label,Accent,1,s);
    canvas.Line(x+14*s,y+17*s,x+menuW-14*s,y+17*s,0xff2e394c,s);
    y+=21*s;
  };
  if (menuPage==0) {
    row("Show minimap",cfg.minimap,4); row("Rotate with player",cfg.rotate,5);
    row("Auto Z fade",cfg.autoZ,6);
    row("Friendly pet arrows",cfg.pets,43); row("Show group player arrows",cfg.group,7);
    row("Show raid player arrows",cfg.raid,37);
    row("Map labels (expanded map)",cfg.labels,21);
    for (int i=0;i<4;++i) { auto label="Layer "+std::to_string(i); row(label.c_str(),cfg.layers&(1<<i),30+i); }
    adjust("Auto Z above: "+std::to_string(cfg.above),19,18);
    adjust("Auto Z below: "+std::to_string(cfg.below),26,27);
    adjust("Map range: "+std::to_string(int(hud::MapRanges[cfg.zoom])),1,2);
    row("Expanded map",fullMap,70);
    row("Map windowed",cfg.mapWindowed,178); row("Map window frame",cfg.mapFrame,179);
    adjust("Map window opacity %: "+std::to_string(int(cfg.mapOpacity*100+.5f)),181,182);
    action("Reload map files",20);
    canvas.Text(x+14*s,y,"Arrow size: "+std::to_string(int(cfg.arrowScale*100))+"%",TextColor,0,s);
    y+=18*s;
    arrowSliderBounds={x+20*s,y,menuW-40*s,12*s,75};
    canvas.Rect(arrowSliderBounds.x,y+4*s,arrowSliderBounds.w,4*s,0xff2e394c);
    float knob=arrowSliderBounds.x+(cfg.arrowScale-.5f)/2.5f*arrowSliderBounds.w;
    canvas.Rect(knob-4*s,y,8*s,12*s,Accent);
    buttons.push_back(arrowSliderBounds); y+=18*s;
    action("Open external map window",74);
  } else if (menuPage==1) {
    header("Combat text");
    row("Floating combat text",cfg.floating,8); row("Healing / HP gains",cfg.healing,41);
    row("Melee / misses",cfg.melee,9); row("Spell damage",cfg.spells,10);
    row("Damage to me",cfg.self,11); row("Other people's damage",cfg.others,12);
    adjust("Big hit threshold: "+std::to_string(cfg.bigHit),22,23);
    adjust("Floating text size: "+std::to_string(int(hud::FloatTextScales[std::clamp(cfg.floatSizeIdx,0,4)]*100+.5f))+"%",183,184);
    row("Buff timers",cfg.buffTimers,185);
    row("Custom buff panel",cfg.buffPanel,274);
    row("Spell recast timers",cfg.recastTimers,270);
    row("Recast timers left-aligned",cfg.recastLeftAlign,271);
    canvas.Text(x+14*s,y+12*s,"Green healing uses received HP changes.",TextColor,0,s); y+=26*s;
    header("Overlays");
    row("Target-of-target bar",cfg.assistBar,150); row("Raid HP bars",cfg.raidBars,151);
    row("Raid bars: show all",cfg.raidOptions.showAll,152); row("Raid bars: group order",cfg.raidOptions.byGroup,153);
  } else if (menuPage==8) {
    header("Chat display");
    adjust(std::string("Chat timestamps: ")+(cfg.chatTimestamps==0?"off":cfg.chatTimestamps==1?"long":cfg.chatTimestamps==2?"short":"short+secs"),157,158);
    adjust(std::string("Abbreviated chat: ")+(cfg.abbrevChat==0?"off":cfg.abbrevChat==1?"chat only":"chat+log"),160,161);
    row("Class tags in chat",cfg.classChatColors,162);
    row("Player chat bubbles",cfg.chatBubblesPlayers,216);
    row("NPC chat bubbles",cfg.chatBubblesNpcs,217);
    adjust("Bubble size: "+std::to_string(int(cfg.bubbleScale*100))+"%",220,221);
    adjust("Bubble distance: "+std::to_string(int(cfg.bubbleDistance))+" units",218,219);
    adjust(std::string("Bubble color: ")+bubbleColorNames[BubbleColorIndex(cfg.bubbleColor)],222,223);
    adjust(std::string("Bubble font color: ")+bubbleFontColorNames[BubbleFontColorIndex(cfg.bubbleFontColor)],224,225);
    adjust("Emoticon size: "+std::to_string(int(cfg.emoticonScale*100))+"%",226,227);
    row("Zap bubbles: beneficial effects",cfg.zapCasts,860);
    row("Zap bubbles: /em emotes",cfg.zapEmotes,861);
    row("Zap bubbles: detrimental hits/effects",cfg.zapDetrimental,862);
    adjust("Zap size: "+std::to_string(int(cfg.zapScale*100))+"%",863,864);
    row("Chat triggers",cfg.triggers,159);
    row("Auto-consent tells",cfg.autoConsent,176);
    row("Advanced chat window",cfg.advChat,300);
    adjust(std::string("Chat window skin: ")+(cfg.advChatSkinMode==0?"Active skin":cfg.advChatSkinMode==1?"Default skin":cfg.advChatSkinMode==2?"None (dark flat)":AdvSkinFolders()[cfg.advChatSkinMode-3]),284,285);
    row("Gusto Chat filters native Main Chat",cfg.mainChatFiltersOff,229);
    row("Crosstalk relay chat (/ct)",cfg.crosstalk,230);
    row("Zeal native chat input",cfg.zealInput,273);
    adjust("Adv chat opacity: "+std::to_string(int(cfg.advChatOpacity*100.f))+"%",322,323);
    adjust("Adv chat emoticons: "+std::to_string(int(cfg.advChatEmoticonScale*100.f))+"%",324,325);
    header("Sounds");
    row("Tell sound",cfg.tellSound,156);
    adjust("Tell sound: "+cfg.tellSoundName,171,172);
    row("Invite sound",cfg.inviteSound,175);
    adjust("Invite sound: "+cfg.inviteSoundName,173,174);
  } else if (menuPage==2) {
    row("Health bars",cfg.hpBars,44); row("Mana bars",cfg.manaBars,45);
    row("Stamina / endurance bars",cfg.staminaBars,46);
    row("Player bars",cfg.barPlayers,47); row("NPC bars",cfg.barNpcs,48);
    row("Pet bars",cfg.barPets,49); row("My own bars",cfg.barSelf,50);
    row("Target only",cfg.barsTargetOnly,51);
    action("All player bars layer: Under UI (behind chat)",215);
    adjust("Maximum distance: "+std::to_string(int(cfg.barRange)),52,53);
    const char* resources[]={"Player HP","Mana","Stamina","NPC HP"};
    adjust(std::string("Edit bar: ")+resources[barEdit],210,211);
    adjust("Selected width: "+std::to_string(int(cfg.barWidths[barEdit])),200,201);
    adjust("Selected height: "+std::to_string(int(cfg.barHeights[barEdit])),202,203);
    row("RPG bronze frames",cfg.barRpg,212);
    adjust("Player HP color: "+BarColorName(cfg.hpColor),204,205);
    adjust("NPC HP color: "+BarColorName(cfg.npcHpColor),213,214);
    adjust("Mana color: "+BarColorName(cfg.manaColor),206,207);
    adjust("Stamina color: "+BarColorName(cfg.staminaColor),208,209);
    canvas.Text(x+14*s,y+12*s,"NPCs: HP only. Mana: self / group.",TextColor,0,s);
    canvas.Text(x+14*s,y+30*s,"Unknown resource values are hidden.",TextColor,0,s);
  } else if (menuPage==3) {
    auto names=GetNameplateOptions();
    row("Pet owner names",cfg.petOwnerNames,73);
    row("NPC con colors",names.conColors,54); row("Pink NPC target",names.pinkTarget,55);
    row("Target brackets >>Name<<",names.brackets,56);
    row("Pink / white auto-attack flash",names.attackFlash,57);
    row("Target blink fade",names.targetBlink,254);
    row("Blink only while attacking",names.targetBlinkAttackOnly,255);
    adjust("Color changes / second: "+std::to_string(names.flashChangesPerSecond).substr(0,4),58,59);
    row("Player status colors",names.playerStatusColors,187);
    row("Player class colors",names.playerClassColors,188);
    row("Target ring",cfg.targetRing,154);
    adjust(std::string("Ring style: ")+(cfg.targetRingTexture.empty()?hud::TargetRingStyleName(cfg.targetRingStyle):("texture:"+cfg.targetRingTexture)),163,164);
    adjust("Ring size: "+std::to_string(int(cfg.targetRingOuter)),165,166);
    adjust("Ring inner %: "+std::to_string(int(cfg.targetRingInner*100+.5f)),167,168);
    adjust(std::string("Ring texture: ")+(cfg.targetRingTexture.empty()?"(procedural)":cfg.targetRingTexture),169,170);
    row("Spin target ring",cfg.targetRingSpin,155);
    canvas.Text(x+14*s,y+12*s,"Off: turns with target. TANK=front, STAB=back.",TextColor,0,s); y+=26*s;
  } else if (menuPage==4) {
    row("Camera enhancements",cfg.camera,13);
    adjust("FOV (Zeal units): "+std::to_string(int(cfg.fov)),14,15);
    adjust("Maximum zoom: "+std::to_string(int(cfg.maxZoom)),16,17);
    adjust("Smoothing (ms): "+std::to_string(int(cfg.smoothing*1000)),24,25);
    adjust("Mouse sens X: "+std::to_string(int(cfg.sensX*100)),240,241);
    adjust("Mouse sens Y: "+std::to_string(int(cfg.sensY*100)),242,243);
    row("Old sensitivity scaling",cfg.useOldSens,244);
    row("Camera lock (chase)",cfg.camLock,245);
    row("Self click-through",cfg.selfClickThru,246);
    row("Player click-through",cfg.playerClickThru,247);
    row("Left-click consider",cfg.leftClickCon,248);
    row("Dampen levitation",cfg.dampenLev,249);
    row("Toggle overhead view (F9)",cfg.toggleOverheadView,250);
    row("Toggle ZealCam view (F9)",cfg.toggleZealView,251);
    row("Toggle free1 view (F9)",cfg.toggleFree1View,252);
    row("Toggle free2 view (F9)",cfg.toggleFree2View,253);
    int mode=0; Read(reinterpret_cast<void*>(VA(0xd1fd9c)),0,mode);
    adjust("Native camera mode: "+std::to_string(mode),71,72);
  } else if(menuPage==5) {
    auto tags=GetTagDisplayOptions();
    row("Tagging enabled",tags.enabled,60); row("3D tag models",tags.models,61);
    row("Tag nameplate text",tags.text,62); row("Default arrow",tags.defaultArrow,63);
    row("Filter protocol chat",tags.filter,64); row("Suppress tag chat",tags.suppress,65);
    row("Pretty-print tag chat",tags.prettyprint,66);
    action("Clear received / local tags",67);
    canvas.Text(x+14*s,y+8*s,"Use /tag join Gt123 for shared channels.",TextColor,0,s);y+=38*s;
  } else if(menuPage==6) {
    row("NPC death ghost",cfg.life.npc,76);
    row("Player death ghost",cfg.life.player,77);
    row("Player feign death: blue jester",cfg.life.feign,78);
    row("Skeleton laugh on feign death",cfg.life.laugh,79);
    auto number=[](float value){return std::to_string(value).substr(0,4);};
    adjust("Lifetime (seconds): "+number(cfg.life.duration),80,81);
    adjust("Rise (units / second): "+number(cfg.life.rise),82,83);
    adjust("NPC ghost size: "+number(cfg.life.npcScale),84,85);
    adjust("Player ghost size: "+number(cfg.life.playerScale),86,87);
    adjust("Jester head size: "+number(cfg.life.jesterScale),88,89);
    adjust("Maximum distance: "+std::to_string(int(cfg.life.range)),90,91);
    adjust(std::string("NPC color: ")+ghostColorNames[GhostColorIndex(cfg.life.npcColor)],92,93);
    adjust(std::string("Player color: ")+ghostColorNames[GhostColorIndex(cfg.life.playerColor)],94,95);
  } else if(menuPage==7){
    auto pipes=GetPipeOptions();row("Named pipes (Zeal data protocol)",pipes.enabled,130);
    row("Verbose group / raid data",pipes.verbose,131);
    row("Zeal endpoint compatibility",pipes.zealAlias,134);
    adjust("Pipe interval (ms): "+std::to_string(pipes.delay),132,133);
    canvas.Text(x+14*s,y+10*s,"Gusto endpoint: gusto_<game process ID>",TextColor,0,s);
    canvas.Text(x+14*s,y+32*s,"Zeal endpoint: zeal_<game process ID>",TextColor,0,s);
    canvas.Text(x+14*s,y+60*s,"/gusto pipes status shows connected readers.",TextColor,0,s);
    canvas.Text(x+14*s,y+82*s,"/pipe <text> sends a custom JSON message.",TextColor,0,s);
  } else if(menuPage==9){
    // Colors: every Gusto-specific nameplate tint. Sub-grouped so all
    // 35 slots fit the menu; each row shows a live swatch and cycles
    // through the shared palette (bar + Zeal default colors).
    const auto pal=GetNameplatePalettes();
    auto colorRow=[&](const std::string& label,std::uint32_t color,int minus,int plus){
      canvas.Rect(x+14*s,y+2*s,14*s,12*s,color);
      canvas.Text(x+34*s,y,label+": "+PaletteColorName(color),TextColor,0,s);
      canvas.Text(x+menuW-65*s,y,"-",Accent,1,s);
      canvas.Text(x+menuW-32*s,y,"+",Accent,1,s);
      buttons.push_back({x+menuW-80*s,y-2*s,30*s,21*s,minus});
      buttons.push_back({x+menuW-46*s,y-2*s,30*s,21*s,plus}); y+=23*s;
    };
    const char* groups[]={"Player status","Player class","NPC con / target"};
    adjust(std::string("Color group: ")+groups[colorGroup],500,501);
    if(colorGroup==0){
      const char* labels[]={"PvP enemy","PvP ally","AFK","Link-dead","LFG","Guild LFG","Group","Raid","Roleplay","My guild","Other guild","Adventurer (default)"};
      for(int i=0;i<12;++i)colorRow(labels[i],pal.status[i],510+2*i,511+2*i);
    }else if(colorGroup==1){
      for(int i=0;i<16;++i)colorRow(hud::ClassShortName(i+1),pal.cls[i],540+2*i,541+2*i);
      canvas.Text(x+14*s,y+8*s,"Needs Player class colors on Nameplates.",TextColor,0,s);y+=24*s;
    }else{
      const char* labels[]={"Even level","Yellow (+1..3)","Red (+4+)","Dark blue","Light blue","Green","Target highlight"};
      for(int i=0;i<7;++i)colorRow(labels[i],pal.con[i],580+2*i,581+2*i);
      canvas.Text(x+14*s,y+8*s,"NPC tints need NPC con colors + pink target",TextColor,0,s);y+=20*s;
      canvas.Text(x+14*s,y+8*s,"on the Nameplates page.",TextColor,0,s);y+=24*s;
    }
    action("Reset nameplate colors to defaults",595);
  } else if (menuPage==10) {
    header("HUD & misc");
    row("Exp/hour bar",cfg.expRateShow,177);
    adjust("HUD scale (%): "+std::to_string(int(cfg.scale*100)),68,69);
    row("Approx tick bar",cfg.tickBar,186);
    row("Netstat",cfg.netstatVisible,276);
    adjust("Char select backdrop: "+CsMenuZoneLabel(),330,331);
    header("Movement & casting");
    row("Cast auto-stand",cfg.castAutoStand,278);
    row("Spellbook auto-stand",cfg.spellBookAutoStand,279);
    row("Enhanced auto-run",cfg.enhancedAutoRun,280);
    row("Auto-follow patches",cfg.autoFollowEnable,281);
    row("Buff window click-through",cfg.buffClickThru,272);
    row("Alt: all container tooltips",cfg.tooltipAllContainers,277);
    header("Helm, bags & spells");
    row("Show helm",cfg.showHelm,286);
    row("Alt transport spell categories",cfg.altTransportCats,287);
    row("Lock toggle bag slot (cycle)",cfg.lockToggleBagSlot>0,288);
    row("Mouseover tooltips",cfg.mouseoverTooltips,289);
    row("Enhanced spell info",cfg.enhancedSpellInfo,290);
    row("Show spell ID",cfg.showSpellId,291);
    row("Mouseover smart scroll",cfg.mouseoverSmartScroll,292);
    adjust("Bandolier preferred bag: "+std::to_string(cfg.bandolierBagSlot),349,350);
    row("Hide empty bag slots",cfg.hideFakeSlots,357);
    row("Cursor while UI hidden (F10)",cfg.showCursorUiHidden,373);
  } else if (menuPage==11) {
    header("Spell effects");
    adjust("Bard song effects (0-3): "+std::to_string(cfg.spellFxBardEffects),340,341);
    row("Classic spell effects (global)",cfg.spellFxClassic,342);
    adjust(std::string("Buff spell effects: ")+(cfg.spellFxBuffEffects==1?"classic":cfg.spellFxBuffEffects==0?"default":"global"),343,344);
    adjust(std::string("Heal spell effects: ")+(cfg.spellFxHealingEffects==1?"classic":cfg.spellFxHealingEffects==0?"default":"global"),345,346);
    row("Disable sprite effects (crash patch)",cfg.spellFxDisableSprites,347);
    row("Single-click give (Shift/Ctrl)",cfg.singleClickGive,351);
    row("Log trade additions",cfg.singleClickLogTrade,352);
    row("Right-click bag item to equip",cfg.rightClickEquip,353);
    row("Right-click clicky from inventory",cfg.clickFromInventory,354);
    row("Alt+right-click for clickies",cfg.useAltForClicky,355);
    header("Chat & windows");
    row("Group window class colors",cfg.addGroupColors,356);
    row("Classic combat music",cfg.classicMusic,358);
    row("Classic class names (50+ titles)",cfg.classicClasses,359);
    row("Suppress others' missed notes",cfg.suppressMissedNotes,366);
    row("Suppress non-group fizzles",cfg.suppressOtherFizzles,367);
    row("Suppress other pets' messages",cfg.suppressOtherPets,368);
    row("Suppress lifetap feelings",cfg.suppressLifeTapFeeling,369);
    header("Export & camp");
    row("Export files on camp",cfg.exportOnCamp,360);
    row("Hide #popflags reply",cfg.popFlagsHide,361);
    row("Include popflags on camp",cfg.popFlagsOnCamp,362);
    adjust("Output file format: "+std::to_string(cfg.exportFormat),364,365);
    row("Extended nameplates (/shownames raid)",cfg.nameplateExtended,370);
    adjust("Raid shownames (0=normal): "+std::to_string(cfg.raidShownames),371,372);
  }
}

// Zeal assist bar: name + HP of the spawn inferred to be fighting your
// target (last victim/attacker from combat packets), for assistWindowMs.
// Zeal AssistTarget (assist_target.cpp): PassiveTargetTracker observations
// from assist responses, melee damage and animation packets, plus the
// assist request/response state machine (deferral + internal refresh).
struct AssistObservation{unsigned timestamp=0;unsigned target=0;};
std::unordered_map<unsigned,AssistObservation> assistObservations;
bool assistInternalSend=false,assistPendingInternal=false,assistTriggerRefresh=false;
unsigned assistPendingId=0,assistRefreshTargetId=0,assistDeferredId=0;
unsigned assistPendingAt=0,assistRefreshAt=0,assistDeferredAt=0;
unsigned AssistGameTime(){
  void* display=Global(addresses::Display);unsigned t=0;
  if(display)Read(display,0xC8,t); // Display.GameTimeMs (Zeal get_game_time)
  return t;
}
bool AssistValidLiving(unsigned id){
  if(!id||id==0xffff)return false;
  void* ent=Spawn(id);if(!ent)return false;
  BYTE magic=0,type=255;
  if(!Read(ent,0,magic)||magic!=0x03||!Read(ent,0xa8,type))return false;
  return type<2; // not NPCCorpse/PlayerCorpse
}
void AssistClean(){
  assistInternalSend=assistPendingInternal=assistTriggerRefresh=false;
  assistPendingId=assistRefreshTargetId=assistDeferredId=0;
  assistPendingAt=assistRefreshAt=assistDeferredAt=0;
  assistObservations.clear();
}
void AssistRecord(unsigned actor,unsigned victim){
  if(!actor||!victim||actor==victim||actor==0xffff||victim==0xffff)return;
  if(!AssistValidLiving(actor)||!AssistValidLiving(victim))return;
  assistObservations[actor]={AssistGameTime(),victim};
}
void AssistSendRequest(unsigned id,bool internal){
  using SendMsgFn=void(__cdecl*)(int*,unsigned int,char*,unsigned int,int);
  static SendMsgFn fn=nullptr;static bool tried=false;
  if(!tried){tried=true;fn=reinterpret_cast<SendMsgFn>(VA(0x54e51a,5));}
  std::int16_t eid=static_cast<std::int16_t>(id);
  assistInternalSend=internal;
  if(fn)fn(reinterpret_cast<int*>(VA(0x7952fc,4)),0x4200,reinterpret_cast<char*>(&eid),2,1);
  assistInternalSend=false;
}
void AssistProcessRequests(unsigned targetId){
  const unsigned now=AssistGameTime();
  if(assistPendingId&&(now-assistPendingAt>=1000)){assistPendingId=0;assistPendingInternal=false;}
  if(assistDeferredId&&(now-assistDeferredAt>=1000))assistDeferredId=0;
  if(assistPendingId)return;
  if(assistDeferredId){AssistSendRequest(assistDeferredId,false);return;}
  const bool allow=assistTriggerRefresh||cfg.assistAutoRefresh;
  if(!allow||cfg.assistMode==1||!AssistValidLiving(targetId)){assistTriggerRefresh=false;return;}
  const unsigned elapsed=now-assistRefreshAt;
  const unsigned threshold=unsigned(std::max(1000,cfg.assistRefreshMs));
  const bool intervalTrigger=cfg.assistRefreshMs&&(elapsed>=threshold);
  if(assistTriggerRefresh||assistRefreshTargetId!=targetId||intervalTrigger){
    assistTriggerRefresh=false;assistRefreshTargetId=targetId;assistRefreshAt=now;
    AssistSendRequest(targetId,true);
  }
}
const HudSpawn* AssistLatestCandidate(unsigned targetId,unsigned& candidateId){
  candidateId=0;
  AssistProcessRequests(targetId);
  if(!targetId)return nullptr;
  const unsigned now=AssistGameTime();
  const unsigned freshness=unsigned(std::max(1000,cfg.assistWindowMs));
  if(cfg.assistMode==0){
    const auto it=assistObservations.find(targetId);
    if(it==assistObservations.end())return nullptr;
    if(now-it->second.timestamp>freshness)return nullptr;
    candidateId=it->second.target;
  }else{
    unsigned newestAge=0;bool have=false;
    for(const auto& [actor,obs]:assistObservations){
      if(obs.target!=targetId)continue;
      const unsigned age=now-obs.timestamp;
      if(age>freshness||(have&&age>=newestAge))continue;
      candidateId=actor;newestAge=age;have=true;
    }
  }
  if(!candidateId)return nullptr;
  for(const auto& e:hudSpawns)if(e.id==candidateId)return &e;
  return nullptr;
}
using SendMessageFn=void(__cdecl*)(int*,unsigned int,char*,unsigned int,int);
SendMessageFn originalSendMessage=nullptr;
void __cdecl SendMessageHook(int* conn,unsigned int opcode,char* buffer,unsigned int len,int unknown){
  if(buffer&&HudHelmPacketOut(opcode,buffer,len))return; // Zeal helm outbound WearChange gate
  if(buffer&&HudAssistOutgoing(opcode,buffer,len))return;
  if(originalSendMessage)originalSendMessage(conn,opcode,buffer,len,unknown);
}
void DrawAssistBar(void *render,const D3DVIEWPORT8& view,const PlayerSnapshot& player){
  (void)render;(void)player;
  if(!cfg.assistBar)return;
  auto state=GetClientState(); void* target=state?state->GetTarget():nullptr;
  if(!target)return;
  std::uint16_t targetId16=0;
  if(!Read(target,0x94,targetId16)||!targetId16)return; // Entity.SpawnId (WORD)
  const unsigned targetId=targetId16;
  static unsigned lastAssistTarget=0;
  if(targetId!=lastAssistTarget){lastAssistTarget=targetId;assistTriggerRefresh=true;} // Zeal TriggerAssistRequest on target change
  unsigned candidate=0;
  const HudSpawn* spawn=AssistLatestCandidate(targetId,candidate);
  if(!spawn)return;
  float ratio=hud::ResourceRatio(spawn->hp,spawn->hpMax);
  if(ratio<0)ratio=0;
  const float s=cfg.scale,w=210*s,h=34*s;
  const float x=cfg.assistX>=0?cfg.assistX:view.Width/2-w/2;
  const float y=cfg.assistY>=0?cfg.assistY:64*s;
  if (HudRectBlockedByNativeUI(HudNativeOccluderRects(), x-2*s, y-2*s, x+w+2*s, y+h+2*s)) return; // never over native UI windows
  // Zeal CallbackRender: ToT:/HitBy: label, white within anim range else light red.
  const float dx=spawn->position.x-player.x,dy=spawn->position.y-player.y;
  const std::uint32_t color=std::hypot(dx,dy)<=135?0xffffffffu:0xffff8080u;
  canvas.Rect(x-2*s,y-2*s,w+4*s,h+4*s,0xe8000000);
  const std::string label=(cfg.assistMode==0?"ToT: ":"HitBy: ")+
    canvas.Fit(hud::StripMercSuffix(spawn->name),std::max(10.f,w-70*s),0,s);
  canvas.Text(x+6*s,y+3*s,label,color,0,s);
  canvas.Text(x+w-6*s,y+3*s,std::to_string(int(ratio*100))+"%",color,0,s,true);
  canvas.Rect(x+6*s,y+20*s,w-12*s,7*s,0xd92e394c);
  if(ratio>0)canvas.Rect(x+6*s,y+20*s,(w-12*s)*ratio,7*s,spawn->type==0?cfg.hpColor:cfg.npcHpColor);
}
std::string MercBaseName(std::string_view name,bool* hadSuffix=nullptr){
  std::string base(name);
  bool suf=false;
  if(base.size()>=4&&base.substr(base.size()-4)==" (M)"){base.resize(base.size()-4);suf=true;}
  while(base.size()>1&&base.back()=='0')base.pop_back();
  if(hadSuffix)*hadSuffix=suf;
  return base;
}
std::string RaidDisplayName(std::string_view name){
  bool suf=false;
  auto base=MercBaseName(name,&suf);
  return suf?base+" (M)":base;
}
// Zeal raid bars: raid roster HP grid, class-priority or by-group order.
// Mercenary roster entries resolve to their NPC spawn by cleaned base
// name (trailing zeros and "(M)" stripped for matching; the display
// keeps "(M)" but hides the zeros). Drag grip (action 191) above the
// grid origin moves the bars; position also settable via raidbars pos.
void DrawRaidBars(const D3DVIEWPORT8& view){
  if(!cfg.raidBars)return;
  const float s=cfg.scale;
  const std::vector<HudOccRect> occRects = HudNativeOccluderRects(); // native UI windows: HP bar rows never paint over them
  {
    const float gx=cfg.raidBarX-2*s, gy=std::max(0.f,cfg.raidBarY-16*s);
    canvas.Rect(gx,gy,18*s,14*s,0x99000000);
    for(int i=0;i<3;++i)canvas.Rect(gx+3*s,gy+(3+i*4)*s,12*s,2*s,Accent);
    buttons.push_back({gx,gy,18*s,14*s,191});
  }
  const auto& roster=RaidRoster();
  if(roster.empty())return;
  std::unordered_map<std::string_view,const HudSpawn*> byName;
  std::unordered_map<std::string,const HudSpawn*> mercByBase;
  byName.reserve(hudSpawns.size()*2+1);
  mercByBase.reserve(hudSpawns.size()*2+1);
  for(const auto& e:hudSpawns){
    if(e.type==0)byName[std::string_view(e.name)]=&e;
    else mercByBase.emplace(hud::LowerAscii(MercBaseName(e.name)),&e);
  }
  std::vector<hud::RaidMemberInfo> members;
  std::vector<const HudSpawn*> resolved;
  members.reserve(roster.size());
  resolved.reserve(roster.size());
  for(const auto& r:roster){
    hud::RaidMemberInfo m;
    m.name=r.name;m.cls=r.cls;m.group=r.group;m.groupLeader=r.groupLeader;
    const HudSpawn* spawn=nullptr;
    if(const auto it=byName.find(r.name);it!=byName.end())spawn=it->second;
    else if(const auto it=mercByBase.find(hud::LowerAscii(MercBaseName(r.name)));it!=mercByBase.end())spawn=it->second;
    if(spawn){
      m.inZone=true;m.self=spawn->id==localId;m.afk=spawn->afk;
      const float ratio=hud::ResourceRatio(spawn->hp,spawn->hpMax);
      m.hpPercent=ratio>=0?int(ratio*100):0;
    }
    resolved.push_back(spawn);
    members.push_back(std::move(m));
  }
  const auto order=hud::OrderRaidBars(members,cfg.raidOptions);
  const auto npOpts=GetNameplateOptions();
  const auto pal=GetNameplatePalettes();
  const float rowH=16*s,colW=176*s,barOff=68*s,barW=100*s;
  float x=cfg.raidBarX,y=cfg.raidBarY;
  int row=0,prevGroup=-2;
  auto advance=[&](){
    ++row;y+=rowH;
    if(row>=cfg.raidBarRows){row=0;y=cfg.raidBarY;x+=colW;}
  };
  for(const int idx:order){
    if(x+colW>float(view.Width))break;
    const auto& m=members[idx];
    if(cfg.raidOptions.byGroup){
      const int gk=m.group>=0&&m.group<=11?m.group:12;
      if(gk!=prevGroup){
        prevGroup=gk;
        canvas.Text(x,y+2*s,gk==12?"Ungrouped:":"Group "+std::to_string(gk+1)+":",Accent,0,s);
        advance();
        if(x+colW>float(view.Width))break;
      }
    }
    const HudSpawn* spawn=resolved[idx];
    float ratio=0; std::uint32_t color=0xff808080;
    if(spawn){
      const float r=hud::ResourceRatio(spawn->hp,spawn->hpMax);
      ratio=r>=0?r:0;
      color=ratio>=.5f?0xff35d85b:ratio>=.25f?0xffffd45e:0xffff5555;
    }
    if (HudRectBlockedByNativeUI(occRects, x-2*s, y-1*s, x+colW-2*s, y+rowH-1*s)) { advance(); continue; } // behind a native UI window
    canvas.Rect(x-2*s,y-1*s,colW-4*s,rowH-2*s,0x99000000);
    std::uint32_t nameColor=m.self?Accent:TextColor;
    if(m.afk&&npOpts.playerStatusColors&&pal.status[2])nameColor=pal.status[2];
    canvas.Text(x+2*s,y+2*s,canvas.Fit(RaidDisplayName(m.name),barOff-4*s,0,s),nameColor,0,s);
    canvas.Rect(x+barOff,y+4*s,barW,8*s,0xd92e394c);
    if(ratio>0)canvas.Rect(x+barOff,y+4*s,barW*ratio,8*s,color);
    if(cfg.raidBarsClickable&&spawn)buttons.push_back({x,y,colW,rowH,6000+idx});
    advance();
  }
}
// Zeal-style target rings. Textures are user .tga strips from
// <game>/targetrings (same folder Zeal uses); type 2 and RLE type 10,
// 32bpp, padded to power-of-two D3D textures.
struct RingTexEntry{IDirect3DTexture8* tex=nullptr;float uScale=1,vScale=1;IDirect3DDevice8* device=nullptr;};
std::map<std::string,RingTexEntry> ringTextures;
std::vector<std::string> ringTextureNames;
bool ringTexturesScanned=false;
std::string LowerAscii(std::string_view s){
  std::string out;
  for(char c:s)out+=(c>='A'&&c<='Z')?char(c-'A'+'a'):c;
  return out;
}
const std::vector<std::string>& RingTextureNames(){
  if(ringTexturesScanned)return ringTextureNames;
  ringTexturesScanned=true;
  // Quarm installs keep Zeal's textures under uifiles/zeal/targetrings;
  // accept both that and the classic <game>/targetrings folder.
  const std::filesystem::path dirs[]={
    SpellGameDirectory()/L"targetrings",
    SpellGameDirectory()/L"uifiles"/L"zeal"/L"targetrings"};
  std::unordered_set<std::string> seen;
  for(const auto& dir:dirs){
    std::error_code ec;
    if(!std::filesystem::is_directory(dir,ec))continue;
    for(const auto& entry:std::filesystem::directory_iterator(dir,ec)){
      if(ec)break;
      if(!entry.is_regular_file(ec))continue;
      if(LowerAscii(entry.path().extension().string())!=".tga")continue;
      std::string stem=entry.path().stem().string();
      if(!seen.insert(LowerAscii(stem)).second)continue;
      ringTextureNames.push_back(stem);
    }
  }
  std::sort(ringTextureNames.begin(),ringTextureNames.end());
  return ringTextureNames;
}
int RingTextureIndex(){
  if(cfg.targetRingTexture.empty())return 0;
  const auto& names=RingTextureNames();
  for(int i=0;i<int(names.size());++i)
    if(LowerAscii(names[i])==LowerAscii(cfg.targetRingTexture))return i+1;
  return 0;
}
void CycleRingTexture(int dir);
bool DecodeRingTGA(const std::vector<BYTE>& data,std::uint32_t& w,std::uint32_t& h,
                   std::vector<std::uint32_t>& out){
  if(data.size()<18||data[1]!=0)return false;
  const BYTE type=data[2];
  if(type!=2&&type!=10)return false;
  const std::uint32_t width=std::uint32_t(data[12])|(std::uint32_t(data[13])<<8);
  const std::uint32_t height=std::uint32_t(data[14])|(std::uint32_t(data[15])<<8);
  if(!width||!height||width>4096||height>4096||data[16]!=32)return false;
  const bool topOrigin=(data[17]&0x20)!=0;
  size_t pos=18+data[0];
  out.assign(size_t(width)*height,0);
  auto putPixel=[&](size_t pixel,std::uint32_t value){
    if(pixel>=out.size())return false;
    size_t y=pixel/width;
    if(!topOrigin)y=height-1-y;
    out[y*width+(pixel%width)]=value;
    return true;
  };
  auto readPx=[&](std::uint32_t& value){
    if(pos+4>data.size())return false;
    std::memcpy(&value,data.data()+pos,4);pos+=4;return true;
  };
  if(type==2){
    for(size_t i=0;i<out.size();++i){std::uint32_t v=0;if(!readPx(v)||!putPixel(i,v))return false;}
  }else{
    size_t pixel=0;
    while(pixel<out.size()){
      if(pos>=data.size())return false;
      const BYTE header=data[pos++];
      const size_t count=(header&0x7f)+1;
      if(header&0x80){
        std::uint32_t v=0;if(!readPx(v))return false;
        for(size_t k=0;k<count;++k)if(!putPixel(pixel++,v))return false;
      }else{
        for(size_t k=0;k<count;++k){std::uint32_t v=0;if(!readPx(v)||!putPixel(pixel++,v))return false;}
      }
    }
  }
  w=width;h=height;return true;
}
RingTexEntry* LoadRingTexture(const std::string& name){
  const std::string key=LowerAscii(name);
  auto* device=canvas.Device();
  if(!device)return nullptr;
  // Never create/cache a texture while the device is lost or resetting:
  // it can bind as black for the rest of the session (the cache is keyed
  // on the device pointer, which survives EQ's Reset). Retry next frame.
  if(device->TestCooperativeLevel()!=D3D_OK)return nullptr;
  if(const auto found=ringTextures.find(key);found!=ringTextures.end()){
    // Textures created on a previous D3D device bind as black/garbage
    // on native drivers after a device change; recreate on mismatch.
    if(found->second.tex&&found->second.device==device)return &found->second;
    if(found->second.tex)found->second.tex->Release();
    ringTextures.erase(found);
  }
  RingTexEntry entry;
  const std::wstring wideName(name.begin(),name.end());
  auto path=SpellGameDirectory()/L"targetrings"/(wideName+L".tga");
  { std::error_code pec;
    if(!std::filesystem::is_regular_file(path,pec)){
      const auto alt=SpellGameDirectory()/L"uifiles"/L"zeal"/L"targetrings"/(wideName+L".tga");
      if(std::filesystem::is_regular_file(alt,pec))path=alt;
    } }
  // Deterministic upload: decode the TGA ourselves (verified byte-correct
  // against all 18 pack files), pad to power-of-two by edge replication in
  // a system-memory texture, then UpdateSurface into a DEFAULT autogen
  // texture. D3DX NPOT handling (stretch vs pad) varies by device caps and
  // cannot be probed reliably from texels, and LockRect-ing a MANAGED GPU
  // texture sampled as black/garbage in EQ's device. Zeal's D3DX path
  // differs only in where the system-memory copy comes from.
  std::ifstream input(path,std::ios::binary);
  std::error_code ec;
  if(input&&std::filesystem::file_size(path,ec)<=8*1024*1024&&!ec){
    std::vector<BYTE> data((std::istreambuf_iterator<char>(input)),{});
    std::uint32_t w=0,h=0;std::vector<std::uint32_t> pixels;
    if(DecodeRingTGA(data,w,h,pixels)){
      bool anyAlpha=false;
      for(const std::uint32_t px:pixels)
        if(px&0xFF000000u){anyAlpha=true;break;}
      auto pot=[](std::uint32_t v){std::uint32_t p=1;while(p<v&&p<4096)p<<=1;return p;};
      const std::uint32_t pw=pot(w),ph=pot(h);
      std::vector<std::uint32_t> padded(size_t(pw)*ph,0);
      for(std::uint32_t y=0;y<ph;++y){
        const std::uint32_t sy=std::min(y,h-1);
        for(std::uint32_t x=0;x<pw;++x){
          const std::uint32_t sx=std::min(x,w-1);
          const std::uint32_t px=pixels[size_t(sy)*w+sx];
          padded[size_t(y)*pw+x]=anyAlpha?px:(px|0xFF000000u);
        }
      }
      IDirect3DTexture8* tex=nullptr;
      // D3D8: no UpdateSurface/autogen-mips on this wrapper; upload into a
      // MANAGED texture directly (the path bubble/emoticon textures use).
      HRESULT createHr=device->CreateTexture(pw,ph,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&tex);
      bool uploadOk=false;
      if(SUCCEEDED(createHr)){
        D3DLOCKED_RECT locked{};
        if(SUCCEEDED(tex->LockRect(0,&locked,nullptr,0))){
          auto* rows=static_cast<std::uint32_t*>(locked.pBits);
          const size_t pitch=locked.Pitch/sizeof(std::uint32_t);
          for(std::uint32_t y=0;y<ph;++y)
            std::copy(padded.begin()+std::ptrdiff_t(y*pw),padded.begin()+std::ptrdiff_t((y+1)*pw),rows+y*pitch);
          tex->UnlockRect(0);
          uploadOk=true;
        }
        if(uploadOk)entry={tex,float(w)/float(pw),float(h)/float(ph),device};
        else tex->Release();
      }else{
      }
    }
  }
  // Cache successes only: caching a transient failure (e.g. no device
  // yet at character select) would poison this texture forever.
  if(!entry.tex)return nullptr;
  ringTextures[key]=entry;
  return &ringTextures[key];
}

void CycleRingTexture(int dir){
  const auto& names=RingTextureNames();
  const int count=int(names.size())+1; // including None at index 0
  int idx=RingTextureIndex();
  idx=((idx+dir)%count+count)%count;
  if(idx==0){cfg.targetRingTexture.clear();return;}
  const std::string& wanted=names[size_t(idx-1)];
  if(LoadRingTexture(wanted))cfg.targetRingTexture=wanted;
}
void ReleaseRingTextures(){
  for(auto& [key,entry]:ringTextures)if(entry.tex&&entry.device==g_dxDevice)entry.tex->Release(); // dead-device textures are just forgotten
  ringTextures.clear();ringTextureNames.clear();ringTexturesScanned=false;
}
// Zeal target ring: flat annulus at the target's feet (outer radius in
// world units, inner from the inner percentage), con or target color at
// configurable transparency, optional cone walls, and an auto-attack
// fade pulse. Drawn in the world pass with world depth.
void DrawTargetRing(void* render,const D3DVIEWPORT8& view,const PlayerSnapshot& player){
  auto setRingDiag=[&](const char* what){ if(lastRingDiag!=what)lastRingDiag=what; };
  if(!cfg.targetRing||!render){setRingDiag("off/no-render");return;}
  auto state=GetClientState(); void* target=state?state->GetTarget():nullptr;
  if(!target){setRingDiag("no target");return;}
  const HudSpawn* found=nullptr;
  for(const auto& e:hudSpawns)if(e.object==target){found=&e;break;}
  if(!found){setRingDiag("target not in snapshot");return;}
  if(cfg.targetRingDisableSelf&&found->id==localId){setRingDiag("self hidden");return;}
  D3DMATRIX vp{};
  vp=g_viewProj; if(!g_viewProjValid)return;
  ActorFields actorFields;
  if(!ReadActorFields(found->object,actorFields)){setRingDiag("actor read fail");return;}
  const float outer=cfg.targetRingOuter;
  if(!std::isfinite(outer)||outer<.5f||outer>80)return;
  const float inner=hud::TargetRingInnerRadius(outer,cfg.targetRingInner);
  std::uint32_t base=cfg.targetRingTargetColor?0xffff70c9u
      :hud::ConColorForLevels(int(player.level),found->level);
  BYTE attacking=0;
  // Zeal is_autoattacking(): direct byte at 0x7F6FFE in eqgame.
  Read(reinterpret_cast<void*>(VA(0x7f6ffe,1)),0,attacking);
  float fade=1.f;
  if(cfg.targetRingIndicator)
    fade=hud::TargetBlinkFadeFactor(GetTickCount64(),cfg.targetRingFlash,true,attacking!=0);
  if(fade<1.f){
    auto scaled=[&](int shift){return std::uint32_t(((base>>shift)&255)*fade);};
    base=(base&0xFF000000u)|(scaled(16)<<16)|(scaled(8)<<8)|scaled(0);
  }
  const float alphaF=std::clamp(1.f-cfg.targetRingTransparency,.02f,1.f);
  const std::uint32_t color=(base&0x00FFFFFFu)|(std::uint32_t(alphaF*255.f)<<24);
  // Texture rings render in their own colors (white multiply); only the
  // attack fade and transparency apply.
  const std::uint32_t texShade=std::uint32_t(255.f*fade);
  const std::uint32_t texColor=(texShade<<16)|(texShade<<8)|texShade|
      (std::uint32_t(alphaF*255.f)<<24);
  // Textures render in their own colors at full opacity (no alpha);
  // the configured transparency applies only to the solid cone walls.
  const std::uint32_t texColorBand=texColor|0xFF000000u;
  // Ground the ring at the target's feet. Zeal grounds at ActorInfo.Z
  // (terrain height under the actor) and draws the band 0.3 above it
  // (render_ring height=0.3f); the fallback drops half the model height
  // from the Entity origin to approximate the feet.
  float groundZ=actorFields.position.z;
  if(found->height>0&&found->height<200)
    groundZ-=found->height*.5f; // Entity origin is model-center; drop to feet
  { void* actorInfo=nullptr;
    float terrainZ=0;
    if(Read(found->object,0x84,actorInfo)&&actorInfo&&Read(actorInfo,0x48,terrainZ)&&std::isfinite(terrainZ))
      groundZ=terrainZ;
  }
  const float cz=groundZ;
  auto proj=[&](float radius,float ang,float z,float& x,float& y,float& d,float& rhw){
    const Point p{actorFields.position.x+std::cos(ang)*radius,
                  actorFields.position.y+std::sin(ang)*radius,cz+z};
    return ScreenHeadPoint(p,0,vp,view,x,y,&d,&rhw);
  };
  RingTexEntry* ringTex=nullptr;
  if(!cfg.targetRingTexture.empty()){
    ringTex=LoadRingTexture(cfg.targetRingTexture);
    if(!ringTex)setRingDiag("texture load failed");
  }
  const float headingRad=found->heading*2*hud::Pi/512.f;
  const float timeRad=float(GetTickCount64()%6000)/6000.f*2*hud::Pi;
  // TankStab alignment: the texture seam (TANK marker) sits at angle=rotation
  // and the STAB marker half a turn later, so heading-locked rotation with a
  // zero offset puts TANK at the target's front and STAB at its back. Spin
  // mode (toggle on) free-spins instead; heading-lock is the default.
  constexpr float kRingHeadingOffset=0.f;
  const float rotation=cfg.targetRingSpin?timeRad:headingRad+kRingHeadingOffset;
  setRingDiag(ringTex?"ok textured":"ok procedural");
  canvas.Depth(true,0);
  auto quad=[&](float r1,float r2,float a1,float a2,float z,std::uint32_t col,
                float u1=0,float u2=0,float v1=0,float v2=0,bool textured=false){
    float x1,y1,d1,x2,y2,d2,x3,y3,d3,x4,y4,d4;
    float w1=1,w2=1,w3=1,w4=1;
    if(!proj(r1,a1,z,x1,y1,d1,w1)||!proj(r2,a1,z,x2,y2,d2,w2)||
       !proj(r2,a2,z,x3,y3,d3,w3)||!proj(r1,a2,z,x4,y4,d4,w4))return;
    const float avgD=(d1+d2+d3+d4)*.25f;
    canvas.Depth(true,avgD);
    if(textured){
      // Affine rhw=1 with subdivided quads (see band()): EQ's driver does
      // not honor perspective rhw interpolation, and world-space textured
      // draws sample as panels/fans in EQ's device despite identical code
      // rendering clean in isolated D3D9/D3D9Ex devices. Small sub-quads
      // keep affine error invisible.
      canvas.Tri(canvas.V(x1,y1,col,u1,v1),canvas.V(x2,y2,col,u2,v1),canvas.V(x4,y4,col,u1,v2));
      canvas.Tri(canvas.V(x2,y2,col,u2,v1),canvas.V(x3,y3,col,u2,v2),canvas.V(x4,y4,col,u1,v2));
    }else{
      canvas.Tri(canvas.V(x1,y1,col),canvas.V(x2,y2,col),canvas.V(x4,y4,col));
      canvas.Tri(canvas.V(x2,y2,col),canvas.V(x3,y3,col),canvas.V(x4,y4,col));
    }
  };
  auto wall=[&](float r,float a1,float a2,float zTop,std::uint32_t col){
    float x1,y1,d1,x2,y2,d2,x3,y3,d3,x4,y4,d4;
    float w1=1,w2=1,w3=1,w4=1;
    if(!proj(r,a1,0,x1,y1,d1,w1)||!proj(r,a1,zTop,x2,y2,d2,w2)||
       !proj(r,a2,zTop,x3,y3,d3,w3)||!proj(r,a2,0,x4,y4,d4,w4))return;
    canvas.Depth(true,(d1+d2+d3+d4)*.25f);
    canvas.Tri(canvas.V(x1,y1,col),canvas.V(x2,y2,col),canvas.V(x4,y4,col));
    canvas.Tri(canvas.V(x2,y2,col),canvas.V(x3,y3,col),canvas.V(x4,y4,col));
  };
  auto band=[&](float ri,float ro,int segments,float rot,std::uint32_t col,
                const RingTexEntry* tex=nullptr){
    for(int i=0;i<segments;++i){
      const float a1=rot+float(i)*2*hud::Pi/float(segments);
      const float a2=rot+float(i+1)*2*hud::Pi/float(segments);
      if(tex){
        constexpr int kRadial=8;
        const float v1=tex->vScale*(1.f-float(i)/segments),v2=tex->vScale*(1.f-float(i+1)/segments);
        for(int s=0;s<kRadial;++s){
          const float f1=float(s)/kRadial,f2=float(s+1)/kRadial;
          quad(ri+(ro-ri)*f1,ri+(ro-ri)*f2,a1,a2,.3f,col,tex->uScale*f1,tex->uScale*f2,v1,v2,true);
        }
      }
      else quad(ri,ro,a1,a2,.3f,col);
    }
  };
  constexpr int kSeg=256; // Zeal defaults to 128 segments; finer still avoids visible seam kinks close-up.
  if(ringTex){
    // Cone (when enabled) draws first, underneath the textured band:
    // Zeal layering (solid cone below, texture on top). The earlier
    // striping came from drawing the cone AFTER the band.
    // Textured band drawn screen-space with subdivided quads (band()):
    // world-space textured draws sample as panels/fans in EQ's device
    // despite identical code rendering clean in isolated devices, so the
    // world path below is disabled and the subdivided affine fallback
    // under it is used.
    if(cfg.targetRingCone)for(int i=0;i<kSeg;++i){
      const float a1=rotation+float(i)*2*hud::Pi/kSeg,a2=rotation+float(i+1)*2*hud::Pi/kSeg;
      quad(inner,outer,a1,a2,0,texColor);wall(outer,a1,a2,.3f,texColor);wall(inner,a1,a2,.3f,texColor);
    }
    canvas.UseRingTexture(ringTex->tex);
    band(inner,outer,kSeg,rotation,texColorBand,ringTex);
    canvas.UseRingTexture(nullptr);
  }else if(cfg.targetRingStyle==1){ // Dashed
    const int ticks=16;const float step=2*hud::Pi/ticks;
    for(int i=0;i<ticks;++i){const float a=rotation+float(i)*step;quad(inner,outer,a,a+step*.5f,.3f,color);}
  }else if(cfg.targetRingStyle==2){ // Arrows
    const int ticks=16;
    const float tipR=outer*1.3f;
    for(int i=0;i<ticks;++i){
      const float a=rotation+float(i)*2*hud::Pi/ticks;
      float x1,y1,d1,x2,y2,d2,x3,y3,d3;
      float w1=1,w2=1,w3=1;
      if(!proj(inner,a-.11f,.3f,x1,y1,d1,w1)||!proj(inner,a+.11f,.3f,x2,y2,d2,w2)||
         !proj(tipR,a,.3f,x3,y3,d3,w3))continue;
      canvas.Depth(true,(d1+d2+d3)/3.f);
      canvas.Tri(canvas.V(x1,y1,color),canvas.V(x2,y2,color),canvas.V(x3,y3,color));
    }
  }else if(cfg.targetRingStyle==3){ // Dots
    const int ticks=16;const float step=2*hud::Pi/ticks;
    for(int i=0;i<ticks;++i){const float a=rotation+float(i)*step+step*.3f;quad(inner,outer,a,a+step*.4f,.3f,color);}
  }else if(cfg.targetRingStyle==4){ // Double
    const float bandW=(outer-inner)*.3f;
    for(int i=0;i<kSeg;++i){
      const float a1=rotation+float(i)*2*hud::Pi/kSeg,a2=rotation+float(i+1)*2*hud::Pi/kSeg;
      quad(inner,inner+bandW,a1,a2,.3f,color);quad(outer-bandW,outer,a1,a2,.3f,color);
    }
  }else{ // Classic (Zeal solid annulus + optional cone)
    band(inner,outer,kSeg,0,color);
    if(cfg.targetRingCone)for(int i=0;i<kSeg;++i){
      const float a1=float(i)*2*hud::Pi/kSeg,a2=float(i+1)*2*hud::Pi/kSeg;
      quad(inner,outer,a1,a2,0,color);wall(outer,a1,a2,.3f,color);wall(inner,a1,a2,.3f,color);
    }
  }
  canvas.Depth(false);
}
struct TriggerRule { hud::TriggerDef def; std::regex pattern; };
std::vector<TriggerRule> triggerRules;
std::vector<hud::ActiveTrigger> triggerEvents;
std::string rollPlayerState;
std::string triggerLoadedFor, hudCharacterName;
std::vector<std::string> tellHistory;
void RecordTell(const std::string& name) {
  if(name.empty())return;
  std::erase(tellHistory,name);
  tellHistory.insert(tellHistory.begin(),name);
  if(tellHistory.size()>32)tellHistory.resize(32);
}
bool LoadTriggerFile(const std::string& filename,const std::string& character,
                     int& count,std::string& error) {
  triggerRules.clear(); triggerEvents.clear(); count=0;
  const std::string wanted=filename.empty()?character+"-Triggers.txt":filename;
  if(wanted.empty()||wanted=="-Triggers.txt"){error="character unknown";return false;}
  const auto dir=SpellGameDirectory();
  if(dir.empty()){error="game folder unknown";return false;}
  const auto path=dir/std::filesystem::path(wanted);
  std::error_code ec;
  if(std::filesystem::file_size(path,ec)>1024*1024||ec){error="cannot open "+wanted;return false;}
  std::ifstream input(path);
  if(!input){error="cannot open "+wanted;return false;}
  std::string line; int lineno=0;
  while(std::getline(input,line)) {
    ++lineno;
    if(!line.empty()&&line.back()=='\r')line.pop_back();
    if(line.empty())continue;
    hud::TriggerDef def;
    if(!hud::ParseTriggerLine(line,def)){
      triggerRules.clear();
      error="line "+std::to_string(lineno)+": "+line;
      return false;
    }
    try{ triggerRules.push_back({def,std::regex(def.pattern)}); }
    catch(...){ triggerRules.clear(); error="bad pattern on line "+std::to_string(lineno); return false; }
  }
  count=int(triggerRules.size());
  return true;
}
void DrawTriggers(const D3DVIEWPORT8& view) {
  (void)view;
  if(!cfg.triggers)return;
  const auto now=GetTickCount64();
  hud::PruneActiveTriggers(triggerEvents,now);
  const float s=cfg.scale;
  for(std::size_t i=0;i<triggerEvents.size();++i){
    const auto& e=triggerEvents[i];
    std::uint32_t color=e.color;
    if((color>>24)==0)color|=0xff000000u;
    const auto remaining=(e.expiresMs-now+999)/1000;
    canvas.Text(cfg.triggerX,cfg.triggerY+float(i)*16*s,
                e.label+" "+std::to_string(remaining)+"s",color,0,s);
  }
}
// Buff panel, independent of the minimap (position via /gusto buffpos).
// Shortest remaining first, urgency colors (red <1m, gold <5m).
void DrawBuffTimers(const D3DVIEWPORT8& view) {
  (void)view;
  if(!cfg.buffPanel)return;
  const float s=cfg.scale;
  const auto& names=SpellNames();
  auto spellLabel=[&](int spellId){
    if(const auto found=names.find(spellId);found!=names.end())return found->second;
    return std::string("Spell ")+std::to_string(spellId);
  };
  auto drawList=[&](const std::vector<BuffTimerInfo>& input,float y,int maxShown){
    static thread_local std::vector<BuffTimerInfo> list;
    list=input;
    std::sort(list.begin(),list.end(),[](const BuffTimerInfo& a,const BuffTimerInfo& b){
      const int sa=hud::BuffRemainingSeconds(a.durationTicks);
      const int sb=hud::BuffRemainingSeconds(b.durationTicks);
      if(sa<0||sb<0)return sa>=0&&sb<0;
      return sa<sb;});
    int shown=0;
    for(const auto& b:list){
      if(shown>=maxShown)break;
      const int secs=hud::BuffRemainingSeconds(b.durationTicks);
      const std::uint32_t color=secs<0?TextColor:secs<60?Danger:secs<300?0xffffd45e:TextColor;
      const std::string label=spellLabel(b.spellId);
      canvas.Text(cfg.buffX,y+float(shown)*13*s,
                  canvas.Fit(label,220*s,0,s)+" "+hud::FormatBuffDuration(b.durationTicks),
                  color,0,s);
      ++shown;
    }
    return shown;
  };
  const int own=drawList(localBuffs,cfg.buffY,30); // every captured slot (15 beneficial + 15 more), not just the 8 shortest
  if(own>0)
    buttons.push_back({cfg.buffX-2*s,cfg.buffY-2*s,234*s,
                       float(own)*13*s+10*s,190});
}
struct BubbleTexEntry { IDirect3DTexture8* tex=nullptr; IDirect3DDevice8* device=nullptr; };
BubbleTexEntry bubbleTexes[5];
BubbleTexEntry cloudTexes[5];
int BubbleBucketFor(float bw, float bh) {
  const float needW = bw * 2, needH = bh * 2;
  const std::uint32_t W[5] = {128, 256, 256, 512, 512}, H[5] = {64, 64, 128, 128, 256};
  for (int i = 0; i < 5; ++i) if (W[i] >= needW && H[i] >= needH) return i;
  return 4;
}
IDirect3DTexture8* BubbleTexture(IDirect3DDevice8* device, int bucket, bool cloud = false) {
  if (!device || bucket < 0 || bucket > 4) return nullptr;
  auto& e = cloud ? cloudTexes[bucket] : bubbleTexes[bucket];
  if (e.tex && e.device == device) return e.tex;
  if (e.tex) { e.tex->Release(); e.tex = nullptr; e.device = nullptr; }
  const std::uint32_t W[5] = {128, 256, 256, 512, 512}, H[5] = {64, 64, 128, 128, 256};
  const std::uint32_t w = W[bucket], h = H[bucket];
  IDirect3DTexture8* tex = nullptr;
  if (FAILED(device->CreateTexture(w, h, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &tex)))
    return nullptr;
  D3DLOCKED_RECT locked{};
  if (FAILED(tex->LockRect(0, &locked, nullptr, 0))) { tex->Release(); return nullptr; }
  auto* rows = static_cast<std::uint32_t*>(locked.pBits);
  const std::size_t pitch = locked.Pitch / sizeof(std::uint32_t);
  const float rad = 16.f;
  const float tailW = float(w) * 0.18f, tailH = float(h) * 0.12f;
  const float cx = float(w) / 2.f, rectBottom = float(h) - tailH;
  auto inRounded = [&](float px, float py, float inset, float ox, float oy) {
    const float x0 = inset + ox, x1 = float(w) - inset + ox;
    const float y0 = inset + oy, y1 = rectBottom - inset + oy;
    if (px < x0 || px > x1 || py < y0 || py > y1) return false;
    const float ccx = std::clamp(px, x0 + rad, x1 - rad);
    const float ccy = std::clamp(py, y0 + rad, y1 - rad);
    const float dx = px - ccx, dy = py - ccy;
    return dx * dx + dy * dy <= rad * rad;
  };
  std::vector<std::array<float,3>> scallops, blips;
  if (cloud) {
    const float sr = rad * 0.9f;
    for (float x = rad; x <= float(w) - rad; x += sr * 1.05f) {
      scallops.push_back({x, rad * 0.75f, sr});
      scallops.push_back({x, rectBottom - rad * 0.75f, sr});
    }
    for (float y = rad; y <= rectBottom - rad; y += sr * 1.05f) {
      scallops.push_back({rad * 0.75f, y, sr});
      scallops.push_back({float(w) - rad * 0.75f, y, sr});
    }
    for (int i = 0; i < 4; ++i) {
      const float t = float(i) / 3.f;
      blips.push_back({float(w) * (0.47f + 0.06f * t),
                       rectBottom + tailH * (0.10f + 0.80f * t),
                       (1.f - 0.6f * t) * float(w) * 0.045f});
    }
  }
  const std::array<std::array<float,2>,4> tailQuad = {{
      {float(w) * 0.38f, rectBottom - 2.f}, {float(w) * 0.62f, rectBottom - 2.f},
      {float(w) * 0.54f, rectBottom + tailH * 0.55f}, {float(w) * 0.50f, float(h) - 2.f}}};
  auto inPoly = [&](float px, float py, const std::array<std::array<float,2>,4>& q) {
    bool inside = false;
    for (int i = 0, j = 3; i < 4; j = i++) {
      const auto& a = q[i];
      const auto& b = q[j];
      if ((a[1] > py) != (b[1] > py) &&
          px < (b[0] - a[0]) * (py - a[1]) / (b[1] - a[1]) + a[0])
        inside = !inside;
    }
    return inside;
  };
  std::array<std::array<float,2>,4> tailQuadInner = tailQuad;
  {
    std::array<float,2> cen{0, 0};
    for (const auto& p : tailQuad) { cen[0] += p[0] / 4.f; cen[1] += p[1] / 4.f; }
    for (auto& p : tailQuadInner) {
      const float dx = p[0] - cen[0], dy = p[1] - cen[1];
      const float len = std::hypot(dx, dy);
      if (len > 3.f) { p[0] -= dx / len * 3.f; p[1] -= dy / len * 3.f; }
    }
  }
  for (std::uint32_t y = 0; y < h; ++y) {
    for (std::uint32_t x = 0; x < w; ++x) {
      const float px = float(x) + .5f, py = float(y) + .5f;
      bool inOuter = false, inInner = false, inShadow = false;
      bool tailIn = false, tailBorder = false;
      if (cloud) {
        inOuter = inRounded(px, py, 0.f, 0.f, 0.f);
        inInner = inRounded(px, py, 3.5f, 0.f, 0.f);
        inShadow = inRounded(px, py, 0.f, 6.f, 8.f);
        for (const auto& c : scallops) {
          const float dx = px - c[0], dy = py - c[1], d2 = dx * dx + dy * dy;
          if (d2 <= c[2] * c[2]) inOuter = true;
          const float ri = c[2] - 3.5f;
          if (ri > 0 && d2 <= ri * ri) inInner = true;
          const float sx = px - (c[0] + 6.f), sy = py - (c[1] + 8.f);
          if (sx * sx + sy * sy <= c[2] * c[2]) inShadow = true;
        }
        for (const auto& c : blips) {
          const float dx = px - c[0], dy = py - c[1], d2 = dx * dx + dy * dy;
          if (d2 <= c[2] * c[2]) {
            tailIn = true;
            const float ri = c[2] - 3.f;
            if (ri <= 0 || d2 > ri * ri) tailBorder = true;
          }
        }
      } else {
        inOuter = inRounded(px, py, 0.f, 0.f, 0.f);
        inInner = inRounded(px, py, 3.5f, 0.f, 0.f);
        inShadow = inRounded(px, py, 0.f, 6.f, 8.f);
        if (py >= rectBottom - 4.f) {
          tailIn = inPoly(px, py, tailQuad);
          tailBorder = tailIn && !inPoly(px, py, tailQuadInner);
        }
      }
      std::uint32_t out = 0;
      if (inShadow && !inOuter && !tailIn) out = 0x59000000u;
      else if (inInner || (tailIn && !tailBorder)) out = 0xFFF7F3E8u;
      else if (inOuter || tailIn) out = 0xFF111111u;
      rows[y * pitch + x] = out;
    }
  }
  tex->UnlockRect(0);
  e = {tex, device};
  return tex;
}
// ---- Chat-bubble emoticons: :name: tokens rendered as inline images.
// Files live in "gusto-emoticons" next to eqgame.exe (the filename stem is
// the lowercase trigger). Indexed by filename; decoded lazily on first use
// via GDI+ (PNG/JPG/BMP/GIF, animated GIFs keep frames/delays) under a
// decoded-bytes budget (see kEmoticonBudgetBytes); D3D textures are created
// lazily per frame and released on eviction.
struct BubbleEmoticon {
  std::string key;
  std::filesystem::path filePath;
  int w = 0, h = 0;
  std::vector<std::vector<std::uint32_t>> frames; // straight-alpha ARGB rows
  std::vector<std::uint32_t> delays;              // ms per frame
  std::uint32_t totalMs = 0;
  std::vector<BubbleTexEntry> texes;
  bool decoded = false;
  bool decodeFailed = false;
  std::size_t decodedBytes = 0;
  ULONGLONG lastUse = 0;
};
std::unordered_map<std::string, BubbleEmoticon> bubbleEmoticons;
bool emoticonsLoadTried = false;
std::size_t emoticonDecodedBytes = 0;
// TAKP is a 32-bit client (~2GB user address space): decoding all ~245
// emoticon GIFs up front costs ~222MB resident and fragments the heap
// until zone loads fail with "ran out of memory". Decode lazily per
// emoticon and keep total decoded frames under this budget (LRU evict).
constexpr std::size_t kEmoticonBudgetBytes = 384 * 1024 * 1024; // 48MB thrashed decode/evict with the 1340-file pack
int Pow2AtLeast(int v) { int p = 1; while (p < v) p <<= 1; return p; }
void EnsureEmoticonsLoaded() { // builds the filename index only (no decode)
  if (emoticonsLoadTried) return;
  emoticonsLoadTried = true;
  const auto exeDir = SpellGameDirectory();
  std::vector<std::filesystem::path> dirs;
  if (!exeDir.empty()) {
    dirs.push_back(exeDir / "gusto-emoticons");
    dirs.push_back(exeDir / "assets" / "emoticons");
  }
  std::error_code ec0;
  dirs.push_back(std::filesystem::current_path(ec0) / "gusto-emoticons");
  auto lower = [](std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
  };
  for (const auto& dir : dirs) {
    std::error_code ec;
    if (!std::filesystem::is_directory(dir, ec)) continue;
    for (const auto& ent : std::filesystem::directory_iterator(dir, ec)) {
      if (ec) break;
      if (!ent.is_regular_file(ec)) continue;
      const std::string ext = lower(ent.path().extension().string());
      if (ext != ".gif" && ext != ".png" && ext != ".jpg" && ext != ".jpeg" &&
          ext != ".bmp")
        continue;
      const std::string key = lower(ent.path().stem().string());
      if (key.empty() || bubbleEmoticons.count(key)) continue;
      BubbleEmoticon emo;
      emo.key = key;
      emo.filePath = ent.path();
      bubbleEmoticons.emplace(key, std::move(emo));
      if (bubbleEmoticons.size() >= 8192) break; // pack now ~1340 files; was 512
    }
    if (!bubbleEmoticons.empty()) break;
  }
}
bool DecodeBubbleEmoticon(BubbleEmoticon& e) {
  static ULONG_PTR gdiToken = 0;
  if (!gdiToken) {
    Gdiplus::GdiplusStartupInput gdiIn;
    Gdiplus::GdiplusStartupOutput gdiOut;
    if (Gdiplus::GdiplusStartup(&gdiToken, &gdiIn, &gdiOut) != Gdiplus::Ok) return false;
  }
  std::error_code ec;
  const auto fsize = std::filesystem::file_size(e.filePath, ec);
  if (ec || fsize > 8 * 1024 * 1024) return false;
  Gdiplus::Bitmap bmp(e.filePath.wstring().c_str(), FALSE);
  if (bmp.GetLastStatus() != Gdiplus::Ok) return false;
  const UINT fw = bmp.GetWidth(), fh = bmp.GetHeight();
  if (!fw || !fh || fw > 512 || fh > 512) return false;
  UINT frameCount = bmp.GetFrameCount(&Gdiplus::FrameDimensionTime);
  if (frameCount == 0) frameCount = 1;
  if (frameCount > 120) frameCount = 120;
  std::vector<std::vector<std::uint32_t>> frames;
  std::vector<std::uint32_t> delays;
  for (UINT fi = 0; fi < frameCount; ++fi) {
    if (frameCount > 1 &&
        bmp.SelectActiveFrame(&Gdiplus::FrameDimensionTime, fi) != Gdiplus::Ok) {
      return false;
    }
    std::uint32_t delayMs = 100;
    if (frameCount > 1) {
      const UINT propSize = bmp.GetPropertyItemSize(PropertyTagFrameDelay);
      if (propSize >= sizeof(Gdiplus::PropertyItem)) {
        std::vector<BYTE> buf(propSize);
        auto* item = reinterpret_cast<Gdiplus::PropertyItem*>(buf.data());
        if (bmp.GetPropertyItem(PropertyTagFrameDelay, propSize, item) ==
                Gdiplus::Ok &&
            item->value && item->length >= sizeof(std::uint32_t)) {
          const auto count = item->length / sizeof(std::uint32_t);
          const auto* vals = static_cast<const std::uint32_t*>(item->value);
          const std::uint32_t v = vals[std::min<std::size_t>(fi, count - 1)];
          delayMs = v == 0 ? 100u : std::clamp(v * 10u, 10u, 10000u);
        }
      }
    }
    Gdiplus::Rect rect(0, 0, int(fw), int(fh));
    Gdiplus::BitmapData data{};
    if (bmp.LockBits(&rect, Gdiplus::ImageLockModeRead,
                     PixelFormat32bppPARGB, &data) != Gdiplus::Ok) {
      return false;
    }
    std::vector<std::uint32_t> px(std::size_t(fw) * fh);
    const auto* base = static_cast<const BYTE*>(data.Scan0);
    const long stride = data.Stride;
    auto rowAt = [&](UINT y) -> const BYTE* {
      return stride >= 0 ? base + y * stride
                         : base + (long(fh - 1 - y)) * stride;
    };
    for (UINT y = 0; y < fh; ++y) {
      const BYTE* row = rowAt(y);
      for (UINT x = 0; x < fw; ++x) {
        const std::uint32_t bgra =
            *reinterpret_cast<const std::uint32_t*>(row + x * 4);
        std::uint32_t a = (bgra >> 24) & 255, r = (bgra >> 16) & 255,
                      g = (bgra >> 8) & 255, b = bgra & 255;
        if (a && a < 255) { // PARGB -> straight alpha
          r = std::min(255u, r * 255 / a);
          g = std::min(255u, g * 255 / a);
          b = std::min(255u, b * 255 / a);
        }
        px[std::size_t(y) * fw + x] = (a << 24) | (r << 16) | (g << 8) | b;
      }
    }
    bmp.UnlockBits(&data);
    frames.push_back(std::move(px));
    delays.push_back(delayMs);
  }
  if (frames.empty()) return false;
  e.w = int(fw);
  e.h = int(fh);
  e.frames = std::move(frames);
  e.delays = std::move(delays);
  e.totalMs = 0;
  e.decodedBytes = 0;
  for (auto d : e.delays) e.totalMs += d;
  for (const auto& fr : e.frames) e.decodedBytes += fr.size() * sizeof(std::uint32_t);
  e.decoded = true;
  emoticonDecodedBytes += e.decodedBytes;
  return true;
}
void EvictEmoticonsOverBudget(const BubbleEmoticon* keep) {
  while (emoticonDecodedBytes > kEmoticonBudgetBytes) {
    BubbleEmoticon* victim = nullptr;
    for (auto& kv : bubbleEmoticons) {
      BubbleEmoticon& cand = kv.second;
      if (!cand.decoded || &cand == keep) continue;
      if (!victim || cand.lastUse < victim->lastUse) victim = &cand;
    }
    if (!victim) break;
    for (auto& te : victim->texes)
      if (te.tex) { te.tex->Release(); te.tex = nullptr; te.device = nullptr; }
    victim->texes.clear();
    victim->frames.clear();
    victim->frames.shrink_to_fit();
    victim->delays.clear();
    emoticonDecodedBytes -= victim->decodedBytes;
    victim->decodedBytes = 0;
    victim->decoded = false;
    victim->totalMs = 0;
  }
}
const BubbleEmoticon* FindBubbleEmoticon(const std::string& key) {
  EnsureEmoticonsLoaded();
  const auto it = bubbleEmoticons.find(key);
  if (it == bubbleEmoticons.end()) return nullptr;
  BubbleEmoticon& e = it->second;
  if (!e.decoded && !e.decodeFailed) {
    if (DecodeBubbleEmoticon(e)) EvictEmoticonsOverBudget(&e);
    else e.decodeFailed = true;
  }
  if (!e.decoded) return nullptr;
  e.lastUse = GetTickCount64();
  return &e;
}
float BubbleFontHeightPx(int font, float scale) {
  return (font == 2 ? 24.f : font == 1 ? 16.f : 13.f) * scale;
}
float BubbleEmoticonHeight(int font, float scale) {
  return BubbleFontHeightPx(font, scale) * 1.15f * cfg.emoticonScale;
}
// Sound bites in bubbles mirror the adv-chat window: snd:<name> and :name:
// (when no emoticon image has that name) render as a lone play button, a
// bare <file>.mp3 in the pack renders as button + filename. fileOut gets
// the resolved pack filename; bareFile marks the button+text form.
bool BubbleSoundFile(const hud::ChatBubbleSegment& sg, std::string* fileOut = nullptr,
                     bool* bareFile = nullptr) {
  if (bareFile) *bareFile = false;
  if (sg.link || sg.dialog) return false;
  std::string file;
  if (sg.emoticon) {
    if (FindBubbleEmoticon(sg.body)) return false; // emoticon image wins, like adv chat
    if (AdvIsSndPrefixToken("snd:" + sg.body, &file)) { if (fileOut) *fileOut = file; return true; }
    return false;
  }
  if (AdvIsSndPrefixToken(sg.text, &file)) { if (fileOut) *fileOut = file; return true; }
  if (AdvEndsWithSoundExt(sg.text)) {
    EnsureAdvSoundsLoaded();
    std::string t = sg.text;
    while (!t.empty() && std::strchr(".,;:!?)]}\"'", t.back())) t.pop_back();
    const std::string low = hud::LowerAscii(t);
    for (const auto& f : advSoundFiles)
      if (hud::LowerAscii(f) == low) { if (fileOut) *fileOut = f; if (bareFile) *bareFile = true; return true; }
  }
  return false;
}
float BubbleSoundButtonSize(int font, float scale) {
  return BubbleEmoticonHeight(font, scale); // inherits bubble emoticon height (Emoticon size setting)
}
float BubbleTokenWidth(const hud::ChatBubbleSegment& sg, int font, float scale) {
  {
    std::string sndFile;
    bool bare = false;
    if (BubbleSoundFile(sg, &sndFile, &bare)) {
      const float btn = BubbleSoundButtonSize(font, scale);
      return bare ? btn + 4 * scale + canvas.Width(sg.text, font, scale) : btn;
    }
  }
  if (sg.emoticon) {
    if (const BubbleEmoticon* e = FindBubbleEmoticon(sg.body)) {
      const float eh = BubbleEmoticonHeight(font, scale);
      const float ew = eh * float(e->w) / float(std::max(1, e->h));
      return std::clamp(ew, eh * 0.6f, eh * 4.f);
    }
    return canvas.Width(":" + sg.text + ":", font, scale); // unknown falls back to text
  }
  return canvas.Width(sg.text, font, scale);
}
int BubbleEmoticonFrame(const BubbleEmoticon& e, ULONGLONG now) {
  if (e.frames.size() <= 1 || e.totalMs == 0) return 0;
  std::uint32_t t = std::uint32_t(now % e.totalMs);
  for (std::size_t i = 0; i < e.frames.size(); ++i) {
    if (t < e.delays[i]) return int(i);
    t -= e.delays[i];
  }
  return 0;
}
IDirect3DTexture8* BubbleEmoticonTexture(BubbleEmoticon& e, std::size_t frame,
                                         IDirect3DDevice8* device) {
  if (!device || frame >= e.frames.size()) return nullptr;
  if (e.texes.size() != e.frames.size()) e.texes.assign(e.frames.size(), {});
  auto& entry = e.texes[frame];
  if (entry.tex && entry.device == device) return entry.tex;
  if (entry.tex) { entry.tex->Release(); entry.tex = nullptr; entry.device = nullptr; }
  const int tw = Pow2AtLeast(e.w), th = Pow2AtLeast(e.h);
  IDirect3DTexture8* tex = nullptr;
  if (FAILED(device->CreateTexture(tw, th, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED,
                                   &tex)))
    return nullptr;
  D3DLOCKED_RECT locked{};
  if (FAILED(tex->LockRect(0, &locked, nullptr, 0))) { tex->Release(); return nullptr; }
  auto* rows = static_cast<std::uint32_t*>(locked.pBits);
  const std::size_t pitch = locked.Pitch / sizeof(std::uint32_t);
  const auto& src = e.frames[frame];
  for (int y = 0; y < th; ++y)
    for (int x = 0; x < tw; ++x)
      rows[y * pitch + x] = (x < e.w && y < e.h) ? src[std::size_t(y) * e.w + x] : 0;
  tex->UnlockRect(0);
  entry = {tex, device};
  return tex;
}
std::vector<std::vector<hud::ChatBubbleSegment>> WrapBubbleSegments(
    const std::vector<hud::ChatBubbleSegment>& segs, float s, int font) {
  const float maxW = 300.f * s;
  const float spaceW = canvas.Width(" ", font, s);
  std::vector<hud::ChatBubbleSegment> toks;
  for (const auto& sg : segs) {
    if ((sg.link || sg.dialog || sg.emoticon) && BubbleTokenWidth(sg, font, s) <= maxW) {
      toks.push_back(sg);
      continue;
    }
    std::size_t wi = 0;
    while (wi < sg.text.size()) {
      while (wi < sg.text.size() && sg.text[wi] == ' ') ++wi;
      if (wi >= sg.text.size()) break;
      std::size_t wj = sg.text.find(' ', wi);
      if (wj == std::string::npos) wj = sg.text.size();
      toks.push_back({sg.text.substr(wi, wj - wi), sg.link, sg.body, sg.stml, sg.dialog, sg.emoticon});
      wi = wj;
    }
  }
  if (toks.empty()) toks.push_back({"", false, "", false});
  std::vector<std::vector<hud::ChatBubbleSegment>> lines;
  std::vector<hud::ChatBubbleSegment> cur;
  float curW = 0;
  auto flushLine = [&]() {
    if (!cur.empty()) { lines.push_back(cur); cur.clear(); curW = 0; }
  };
  for (auto& tk : toks) {
    while (!tk.emoticon && !BubbleSoundFile(tk) && !tk.text.empty() && canvas.Width(tk.text, font, s) > maxW) {
      const float avail = maxW - (cur.empty() ? 0 : curW + spaceW);
      std::size_t k = 1;
      while (k < tk.text.size() && canvas.Width(tk.text.substr(0, k + 1), font, s) <= avail) ++k;
      if (!cur.empty()) flushLine();
      lines.push_back({{tk.text.substr(0, k), tk.link, tk.body, tk.stml, tk.dialog, tk.emoticon}});
      tk.text = tk.text.substr(k);
    }
    if (tk.text.empty()) continue;
    const float tw = BubbleTokenWidth(tk, font, s);
    if (cur.empty()) { cur.push_back(tk); curW = tw; }
    else if (curW + spaceW + tw <= maxW) { cur.push_back(tk); curW += spaceW + tw; }
    else { flushLine(); cur.push_back(tk); curW = tw; }
  }
  flushLine();
  if (lines.empty()) lines.push_back({});
  return lines;
}
void OpenBubbleItemTip(const BubbleLinkHit& hit, float clickX, float clickY) {
  bubbleItemTip.open = true;
  bubbleItemTip.x = clickX;
  bubbleItemTip.y = clickY;
  bubbleItemTip.title = hit.display;
  bubbleItemTip.body = hit.body;
  bubbleItemTip.lines.clear();
  if (!hit.stml && hit.body.size() >= 7) {
    const auto info = hud::DecodeDialogLinkBody(hit.body);
    if (info.valid) {
      PipeItem(int(info.itemId),hit.display); // Zeal write_item (item display filled)
      bubbleItemTip.lines.push_back("Item ID: " + std::to_string(info.itemId));
      std::string aug;
      for (auto a : info.aug) if (a) { if (!aug.empty()) aug += ", "; aug += std::to_string(a); }
      bubbleItemTip.lines.push_back("Augments: " + (aug.empty() ? std::string("none") : aug));
      if (info.evolving)
        bubbleItemTip.lines.push_back("Evolving: group " + std::to_string(info.evolveGroup) +
                                      " level " + std::to_string(info.evolveLevel));
      if (info.ornamentIcon)
        bubbleItemTip.lines.push_back("Ornament icon: " + std::to_string(info.ornamentIcon));
    }
  }
  if (hit.stml && !hit.body.empty())
    bubbleItemTip.lines.push_back("Link: " + hit.body);
}
void DrawBubbleItemTip(const D3DVIEWPORT8& view) {
  const BubbleLinkHit* hoveredHit = nullptr;
  for (const auto& hit : bubbleLinkHits) {
    if (hit.dialog) continue;
    if (Inside(float(mouse.x), float(mouse.y), hit.rect)) { hoveredHit = &hit; break; }
  }
  if (!hoveredHit) { bubbleItemTip.open = false; return; }
  if (!bubbleItemTip.open || bubbleItemTip.body != hoveredHit->body ||
      bubbleItemTip.title != hoveredHit->display)
    OpenBubbleItemTip(*hoveredHit, float(mouse.x), float(mouse.y));
  bubbleItemTip.x = float(mouse.x);
  bubbleItemTip.y = float(mouse.y);
  const float s = cfg.scale;
  float w = canvas.Width(bubbleItemTip.title, 1, s);
  for (const auto& ln : bubbleItemTip.lines) w = std::max(w, canvas.Width(ln, 1, s));
  w += 20 * s;
  const float h = (float(bubbleItemTip.lines.size()) + 1.f) * 17.f * s + 14.f * s;
  float x = bubbleItemTip.x + 14 * s, y = bubbleItemTip.y + 14 * s;
  x = std::clamp(x, 4.f, std::max(4.f, float(view.Width) - w - 4.f));
  y = std::clamp(y, 4.f, std::max(4.f, float(view.Height) - h - 4.f));
  canvas.Rect(x, y, w, h, 0xf20e1117u);
  canvas.Rect(x, y, w, 2 * s, Accent);
  float ly = y + 7 * s;
  canvas.Text(x + w / 2, ly, bubbleItemTip.title, Accent, 1, s, true);
  ly += 17 * s;
  for (const auto& ln : bubbleItemTip.lines) {
    canvas.Text(x + 10 * s, ly, ln, TextColor, 1, s);
    ly += 17 * s;
  }
}
void DrawChatBubbles(void* render, const D3DVIEWPORT8& view) {
  bubbleLinkHits.clear();
  bubbleSoundHits.clear();
  bubbleScrollHits.clear();
  static ULONGLONG lastBubbleTick = 0;
  const auto now = GetTickCount64();
  const float dt = lastBubbleTick ? std::min(float(now - lastBubbleTick), 250.f) : 0.f;
  lastBubbleTick = now;
  if ((!cfg.chatBubblesPlayers && !cfg.chatBubblesNpcs) || chatBubbles.empty()) return;
  D3DMATRIX vp{};
  vp=g_viewProj; if(!g_viewProjValid) return;
  canvas.Depth(false);
  const float s = cfg.scale;
  const auto& tagIconHeights = TagIconHeightsCached();
  std::erase_if(chatBubbles, [&](const ChatBubble& b) { return b.ageMs >= 4000.f; });
  for (auto& b : chatBubbles) {
    const HudSpawn* spawn = nullptr;
    for (const auto& e : hudSpawns) {
      if (e.id == b.targetId && reinterpret_cast<std::uintptr_t>(e.object) == b.identity) { spawn = &e; break; }
    }
    if (!spawn) continue;
    if (spawn->type==0 ? !cfg.chatBubblesPlayers : !cfg.chatBubblesNpcs) continue;
    if (b.cloud && ((b.zapKind == 2 && !cfg.zapEmotes) || (b.zapKind == 3 && !cfg.zapDetrimental) || (b.zapKind == 1 && !cfg.zapCasts))) continue;
    float x = 0, y = 0;
    ActorFields actorFields;
    if (!ReadActorFields(spawn->object, actorFields)) continue;
    float headDepth = 0;
    if (!ScreenHeadPoint(actorFields.position, spawn->height, vp, view, x, y, &headDepth)) continue;
    const float bs = b.cloud ? s * cfg.zapScale : s * cfg.bubbleScale; // zap: fixed screen size from ZapScale (no camera/bubble-scale scaling)
    const int bf = 0;
    const float pitch = (bf == 2 ? 28.f : bf == 0 ? 17.f : 20.f) * bs;
    const float fontH = (bf == 2 ? 24.f : bf == 0 ? 13.f : 16.f) * bs;
    const auto allLines = WrapBubbleSegments(b.segs, bs, bf);
    const float spaceW = canvas.Width(" ", bf, bs);
    const int totalLines = int(allLines.size());
    const int maxScroll = std::max(0, totalLines - 5);
    b.scroll = std::clamp(b.scroll, 0, maxScroll);
    const int visCount = std::min(5, totalLines);
    float bw = 0;
    for (int li = b.scroll; li < b.scroll + visCount; ++li) {
      float lw = 0;
      const auto& ln = allLines[li];
      for (std::size_t ti = 0; ti < ln.size(); ++ti) {
        if (ti) lw += spaceW;
        lw += BubbleTokenWidth(ln[ti], bf, bs);
      }
      bw = std::max(bw, lw);
    }
    bw += 24 * bs;
    // Lines holding oversized emoticons grow so images stay inside the card.
    std::vector<float> visHeights;
    float bh = 14.f * bs;
    for (int li = b.scroll; li < b.scroll + visCount; ++li) {
      float lh = pitch;
      for (const auto& tok : allLines[li]) {
        if (tok.emoticon && FindBubbleEmoticon(tok.body))
          lh = std::max(lh, BubbleEmoticonHeight(bf, bs));
        if (BubbleSoundFile(tok))
          lh = std::max(lh, BubbleSoundButtonSize(bf, bs)); // play button is emoticon-sized; keep it inside the card
      }
      visHeights.push_back(lh);
      bh += lh;
    }
    const float totalH = bh / 0.88f; // texture card is the top 88% (tail below)
    float top = y - 36 * s - bh;
    const auto iconIt = tagIconHeights.find(spawn->actor);
    if (iconIt != tagIconHeights.end() && iconIt->second > 0) {
      const float topZ = actorFields.position.z + spawn->height + kTagIconBaseOffset + iconIt->second;
      float clip[4]{};
      for (int c = 0; c < 4; ++c)
        clip[c] = actorFields.position.x * vp.m[0][c] + actorFields.position.y * vp.m[1][c] +
                  topZ * vp.m[2][c] + vp.m[3][c];
      if (std::isfinite(clip[3]) && clip[3] > 0.01f) {
        const float topY = view.Y + (1.f - clip[1] / clip[3]) * float(view.Height) * 0.5f;
        top = std::min(top, topY - 8 * s - bh);
      }
    }
    top = std::max(top, 8 * s);
    if (top + totalH > float(view.Height) - 8 * s)
      top = std::max(8 * s, float(view.Height) - 8 * s - totalH);
    const float bx = x - bw / 2;
    const bool hovered = float(mouse.x) >= bx && float(mouse.x) <= bx + bw &&
                         float(mouse.y) >= top && float(mouse.y) <= top + totalH;
    if (!hovered) b.ageMs += dt;
    if (b.ageMs >= 4000.f) continue;
    bubbleScrollHits.push_back({{bx, top, bw, totalH}, b.speakerKey, b.targetId});
    float alpha = 1.f;
    if (b.ageMs > 3000.f) alpha = std::max(0.f, 1.f - (b.ageMs - 3000.f) / 1000.f);
    const auto a255 = std::uint32_t(std::clamp(alpha, 0.f, 1.f) * 255.f);
    canvas.Depth(true, headDepth);
    // Zap (cloud) bubbles render as a Blender-generated starburst
    // (polygon, /tmp/opencode/make_zap.py) instead of the comic card:
    // white burst, drop shadow, pop-in, fades with bubble age. Border by
    // zapKind: 1 blue = beneficial effect, 2 green = /em emote, 3 red = detrimental
    // spell hit/effect on the victim. b.cloud still gates click-through hail/dialog.
    if (b.cloud) {
      static constexpr float zapPts[28][2] = {
        {1.0214f,-0.0341f},{0.5474f,0.0863f},{0.9278f,0.3628f},{0.5188f,0.2988f},
        {0.6478f,0.5814f},{0.2387f,0.3870f},{0.2300f,0.6982f},{-0.0025f,0.4766f},
        {-0.2200f,0.7251f},{-0.2492f,0.4541f},{-0.6685f,0.6305f},{-0.4326f,0.2867f},
        {-0.9599f,0.3742f},{-0.5150f,0.1072f},{-1.0556f,-0.0077f},{-0.6141f,-0.1198f},
        {-0.8868f,-0.3702f},{-0.4463f,-0.2803f},{-0.6475f,-0.6474f},{-0.2739f,-0.4517f},
        {-0.2708f,-0.7774f},{-0.0105f,-0.4304f},{0.1856f,-0.7130f},{0.2221f,-0.3789f},
        {0.6273f,-0.6291f},{0.4376f,-0.2871f},{0.8831f,-0.2990f},{0.5967f,-0.1014f}};
      const float zcx = bx + bw * 0.5f, zcy = top + bh * 0.5f;
      const float pop = b.ageMs < 150.f ? (0.65f + 0.35f * (b.ageMs / 150.f)) : 1.f;
      const float zR = std::max(bw, bh) * 0.62f * pop;
      const std::uint32_t fill = (a255 << 24) | 0xffffffu;
      const std::uint32_t edge = (a255 << 24) | (b.zapKind == 3 ? 0xc81f24u : b.zapKind == 2 ? 0x1e9e46u : 0x2456c8u);
      const std::uint32_t shad = (std::uint32_t(float(a255) * 0.45f) << 24);
      const auto zcs = canvas.V(zcx + 4 * bs, zcy + 5 * bs, shad);
      for (int zi = 0; zi < 28; ++zi) {
        const float* p1 = zapPts[zi];
        const float* p2 = zapPts[(zi + 1) % 28];
        canvas.Tri(zcs, canvas.V(zcx + 4 * bs + p1[0] * zR, zcy + 5 * bs + p1[1] * zR, shad),
                       canvas.V(zcx + 4 * bs + p2[0] * zR, zcy + 5 * bs + p2[1] * zR, shad));
      }
      const auto zc = canvas.V(zcx, zcy, fill);
      for (int zi = 0; zi < 28; ++zi) {
        const float* p1 = zapPts[zi];
        const float* p2 = zapPts[(zi + 1) % 28];
        canvas.Tri(zc, canvas.V(zcx + p1[0] * zR, zcy + p1[1] * zR, fill),
                      canvas.V(zcx + p2[0] * zR, zcy + p2[1] * zR, fill));
      }
      for (int zi = 0; zi < 28; ++zi) {
        const float* p1 = zapPts[zi];
        const float* p2 = zapPts[(zi + 1) % 28];
        canvas.Line(zcx + p1[0] * zR, zcy + p1[1] * zR, zcx + p2[0] * zR, zcy + p2[1] * zR, edge, 2.5f * bs);
      }
    } else if (IDirect3DTexture8* btex = BubbleTexture(canvas.Device(), BubbleBucketFor(bw, totalH), false)) {
      canvas.UseRingTexture(btex);
      const std::uint32_t tint = (a255 << 24) | (cfg.bubbleColor & 0xffffffu);
      auto qa = canvas.V(bx, top, tint, 0, 0), qb = canvas.V(bx + bw, top, tint, 1, 0),
           qc = canvas.V(bx, top + totalH, tint, 0, 1), qd = canvas.V(bx + bw, top + totalH, tint, 1, 1);
      canvas.Tri(qa, qb, qc);
      canvas.Tri(qb, qd, qc);
      canvas.UseRingTexture(nullptr);
    } else {
      canvas.Rect(bx, top, bw, bh, (a255 << 24) | (cfg.bubbleColor & 0xffffffu));
    }
    if (totalLines > 5) {
      const float trackX = bx + bw - 9 * bs, trackY = top + 6 * bs;
      const float trackH = std::max(4.f, bh - 12 * bs);
      canvas.Rect(trackX, trackY, 4 * bs, trackH, (a255 << 24) | 0x66808080u);
      const float thumbH = std::max(6 * bs, trackH * float(visCount) / float(totalLines));
      const float thumbY = trackY + (maxScroll > 0 ? (trackH - thumbH) * float(b.scroll) / float(maxScroll) : 0.f);
      canvas.Rect(trackX, thumbY, 4 * bs, thumbH, (a255 << 24) | 0xd8deeau);
    }
    float ly = top + 7 * bs;
    for (int li = b.scroll; li < b.scroll + visCount; ++li) {
      const auto& ln = allLines[li];
      const float lh = visHeights[std::size_t(li - b.scroll)];
      float totalW = 0;
      for (std::size_t ti = 0; ti < ln.size(); ++ti) {
        if (ti) totalW += spaceW;
        totalW += BubbleTokenWidth(ln[ti], bf, bs);
      }
      float tx = x - totalW / 2;
      for (const auto& tok : ln) {
        const float tw = BubbleTokenWidth(tok, bf, bs);
        bool drewImage = false;
        std::string sndFile;
        bool sndBare = false;
        const bool isSound = BubbleSoundFile(tok, &sndFile, &sndBare);
        if (isSound) { // play button for a posted sound bite; click plays it
          const float btn = BubbleSoundButtonSize(bf, bs);
          const float by = ly + std::max(0.f, (lh - btn) / 2.f);
          { // the same play button Gusto Chat draws: dark fill, green edge, white triangle
            const std::uint32_t edge = (a255 << 24) | 0x7cff7cu;
            canvas.Rect(tx, by, btn, btn, (a255 << 24) | 0x22344au);
            canvas.Rect(tx, by, btn, 1, edge);
            canvas.Rect(tx, by + btn - 1, btn, 1, edge);
            canvas.Rect(tx, by, 1, btn, edge);
            canvas.Rect(tx + btn - 1, by, 1, btn, edge);
            const float t1x = tx + btn * 0.35f, t2x = tx + btn * 0.72f;
            const float t1y = by + btn * 0.28f, tmy = by + btn * 0.5f, t2y = by + btn * 0.72f;
            const std::uint32_t tri = (a255 << 24) | 0xffffffu;
            canvas.Line(t1x, t1y, t2x, tmy, tri, std::max(1.f, bs));
            canvas.Line(t2x, tmy, t1x, t2y, tri, std::max(1.f, bs));
            canvas.Line(t1x, t2y, t1x, t1y, tri, std::max(1.f, bs));
          }
          if (sndBare) {
            const float ty = ly + std::max(0.f, (lh - fontH) / 2.f);
            canvas.Text(tx + btn + 4 * bs, ty, tok.text, (a255 << 24) | 0x7cff7cu, bf, bs, false, false);
          }
          bubbleSoundHits.push_back({{tx, by, tw, btn}, sndFile});
          drewImage = true;
        }
        if (tok.emoticon && !drewImage) {
          if (const BubbleEmoticon* emoPtr = FindBubbleEmoticon(tok.body)) {
            BubbleEmoticon& emo = const_cast<BubbleEmoticon&>(*emoPtr);
            const float eh = BubbleEmoticonHeight(bf, bs);
            const float iy = ly + std::max(0.f, (lh - eh) / 2.f);
            const int frame = BubbleEmoticonFrame(emo, now);
            if (IDirect3DTexture8* etex =
                    BubbleEmoticonTexture(emo, std::size_t(frame), canvas.Device())) {
              const int tw2 = Pow2AtLeast(emo.w), th2 = Pow2AtLeast(emo.h);
              const float u0 = 0.5f / float(tw2), v0 = 0.5f / float(th2);
              const float u1 = (float(emo.w) - 0.5f) / float(tw2);
              const float v1 = (float(emo.h) - 0.5f) / float(th2);
              const std::uint32_t tint = (a255 << 24) | 0xffffffu;
              canvas.UseRingTexture(etex);
              auto qa = canvas.V(tx, iy, tint, u0, v0), qb = canvas.V(tx + tw, iy, tint, u1, v0),
                   qc = canvas.V(tx, iy + eh, tint, u0, v1), qd = canvas.V(tx + tw, iy + eh, tint, u1, v1);
              canvas.Tri(qa, qb, qc);
              canvas.Tri(qb, qd, qc);
              canvas.UseRingTexture(nullptr);
              drewImage = true;
            }
          }
        }
        const bool isUrl = !drewImage && !tok.link && !tok.dialog && !tok.emoticon && AdvIsUrlToken(tok.text);
        if (!drewImage) {
          const std::uint32_t tc = tok.dialog ? ((a255 << 24) | 0xffa64du)
                                   : (tok.link || isUrl) ? ((a255 << 24) | 0x82b4ffu)
                                              : ((a255 << 24) | (b.cloud ? 0x3a2408u : (cfg.bubbleFontColor & 0xffffffu)));
          const float ty = ly + std::max(0.f, (lh - fontH) / 2.f);
          canvas.Text(tx, ty, tok.emoticon ? (":" + tok.text + ":") : tok.text, tc, bf, bs, false, false);
          if (isUrl) canvas.Rect(tx, ty + fontH, tw, std::max(1.f, bs), tc); // underline, like Gusto Chat links
        }
        if (tok.link || tok.dialog) {
          const float ty = ly + std::max(0.f, (lh - fontH) / 2.f);
          bubbleLinkHits.push_back({{tx, ty - 2 * bs, tw, fontH + 4 * bs}, tok.body, tok.text, tok.stml, tok.dialog});
        } else if (isUrl) {
          const float ty = ly + std::max(0.f, (lh - fontH) / 2.f);
          bubbleLinkHits.push_back({{tx, ty - 2 * bs, tw, fontH + 4 * bs}, tok.text, tok.text, false, false, true});
        }
        tx += tw + spaceW;
      }
      ly += lh;
    }
    canvas.Depth(false);
  }
}
void DrawEffects(void *render, const D3DVIEWPORT8 &viewport, ULONGLONG now) {
  D3DMATRIX vp=g_viewProj;
  if(!g_viewProjValid) return;
  std::erase_if(effects, [&](const auto &e) { return e.Life(now) >= 1; });
  for (const auto &e : effects) {
    // Resolve through the spawn snapshot instead of a native
    // GetSpawnById call per effect per frame. Effects for spawns not
    // yet in the snapshot appear within one refresh interval.
    void* target=nullptr;
    {
      static thread_local std::unordered_map<std::uint32_t,const HudSpawn*> byId;
      static thread_local ULONGLONG byIdTick=0;
      // Rebuild only when the snapshot refreshes (spawnTick changes),
      // not every frame while effects are active.
      if(byIdTick!=spawnTick){
        byIdTick=spawnTick;
        byId.clear();
        byId.reserve(hudSpawns.size()*2+1);
        for(const auto& s:hudSpawns)byId.emplace(s.id,&s);
      }
      if(const auto found=byId.find(e.target);
         found!=byId.end()&&reinterpret_cast<std::uintptr_t>(found->second->object)==e.identity)
        target=found->second->object;
    }
    float x=0,y=0,fxDepth=0;
    if (!target || !ScreenHead(target,vp,viewport,x,y,&fxDepth)) continue;
    x+=e.x; y+=e.y-e.Rise(now);
    auto color = e.healing ? 0xff35ef69 : e.target == localId ? 0xffff5757
                 : e.critical        ? 0xffffcc5c
                 : e.spell > 0       ? Accent
                                     : TextColor;
    std::string text = e.healing ? "+"+std::to_string(e.damage)+(e.percent?"%":"") :
      e.damage == 0 ? "MISS" : std::to_string(e.damage);
    const int font = e.critical ? 2 : 1;
    const float alpha = e.Alpha(now);
    const float effScale = cfg.scale *
        hud::FloatTextScales[std::clamp(cfg.floatSizeIdx, 0, 4)];
    const float size = (e.critical ? 24.f : 18.f) * effScale;
    const float gap = 4.f * effScale;
    canvas.Depth(true,fxDepth); // occluded by meshes like bars/bubbles
    const float textWidth = canvas.Width(text, font, effScale);
    if (e.spell > 0 && canvas.SpellIcon(e.spell, x - (textWidth + size + gap) / 2,
                                      y, size, Alpha(0xffffffff, alpha)))
      x += (size + gap) / 2;
    canvas.Text(x, y, text, Alpha(color, alpha), font, effScale, true);
  }
  canvas.Depth(false);
}
// Zeal ReportSuccessfulHit (0x5297D2) floating damage source: Damage_Struct
// target@0 source@2 type@4 spellid@6 damage@8 (Zeal add_damage rules mapped
// to Gusto toggles: mine always, toMe needs cfg.self, others need cfg.others).
using ReportHitFn=void(__fastcall*)(int,int,void*,char,int);
ReportHitFn originalReportHit=nullptr;
void CaptureZealDamage(const void* dmg){
  std::uint16_t target=0,source=0,type=0;std::int16_t spellid=0,damage=0;
  if(!dmg||!Read(dmg,0,target)||!Read(dmg,2,source)||!Read(dmg,4,type)||
     !Read(dmg,6,spellid)||!Read(dmg,8,damage))return;
  if(!target)return;
  const bool isSpell=spellid>0;
  const bool mine=source==localId||(petId&&source==petId);
  const bool toMe=target==localId;
  if(mine)HudNoteCombatDamage(target); // bracket recency (incl. misses below)
  else if(toMe)HudNoteCombatDamage(source);
  if(damage<=0)return; // Zeal add_damage guard (heals via HPUpdate)
  Guard guard;
  if(!cfg.floating||!(mine||(toMe&&cfg.self)||cfg.others))return;
  if(isSpell?!cfg.spells:!cfg.melee)return;
  if(effects.size()>=256)effects.erase(effects.begin());
  hud::FloatEffect effect;
  effect.target=target;
  effect.identity=reinterpret_cast<std::uintptr_t>(Spawn(target));
  effect.source=source;
  effect.damage=damage;
  effect.spell=isSpell?spellid:-1;
  effect.born=GetTickCount64();
  effect.critical=damage>=cfg.bigHit||type==8; // Zeal highlight: big hit or backstab
  effect.y=float(int((effect.born+source*7)%41)-20);
  effect.x=float(int((effect.born+target*17+effects.size()*13)%81)-40);
  effects.push_back(effect);
}
void __fastcall ReportHitHook(int t,int u,void* dmg,char output_text,int always_zero){
  CaptureZealDamage(dmg);
  if(originalReportHit)originalReportHit(t,u,dmg,output_text,always_zero);
}
void CaptureHit(void *packet) {
  std::uint16_t target = 0, source = 0;
  int spell = -1, damage = -1;
  if (InGame() && Read(packet, 0, target) && Read(packet, 2, source) &&
      Read(packet, 5, spell) && Read(packet, 9, damage) && target &&
      damage >= 0 && damage < 1000000000) {
    Guard guard;
    if (source && target && source!=target) {
      const auto linkNow=GetTickCount64();
      lastAttackerByVictim[target]={source,linkNow};
      lastVictimByAttacker[source]={target,linkNow};
    }
    bool isSpell = spell > 0;
    bool mine = source == localId || (petId && source == petId),
         toMe = target == localId;
    if (cfg.floating && (mine || (toMe && cfg.self) || cfg.others) &&
        (isSpell ? cfg.spells : cfg.melee)) {
      if (effects.size() >= 256)
        effects.erase(effects.begin());
      hud::FloatEffect effect;
      effect.target = target;
      effect.identity = reinterpret_cast<std::uintptr_t>(Spawn(target));
      effect.source = source;
      effect.damage = damage;
      effect.spell = isSpell ? spell : -1;
      effect.born = GetTickCount64();
      effect.critical = damage >= cfg.bigHit;
      effect.y = float(int((effect.born + source * 7) % 41) - 20);
      effect.x = float(
          int((effect.born + target * 17 + effects.size() * 13) % 81) - 40);
      effects.push_back(effect);
    }
  }
}
bool __fastcall HitHookResult(void *self, void *, void *packet, bool flag,
                              int value) {
  CaptureHit(packet);
  return originalHit ? originalHit(self, packet, flag, value) : false;
}
void FlushMouseDevice(IDirectInputDevice8A *device) {
  if (!device) return;
  DIDEVICEOBJECTDATA events[128];
  for (int i=0;i<4;++i) {
    DWORD count=128;
    if (FAILED(device->GetDeviceData(sizeof(DIDEVICEOBJECTDATA),events,&count,0)) || count<128) break;
  }
  DIMOUSESTATE2 state{};
  device->GetDeviceState(sizeof(state),&state);
}
bool OwnNativeMouse() {
  // A world drag that crosses the HUD must still receive its release; that
  // release also restores the cursor hidden by the native mouse-down routine.
  if (worldLeftHeld || worldRightHeld) return false;
  if (!window || !InGame() || GetForegroundWindow()!=window) return false;
  POINT point{}; CurrentHudMousePoint(point);
  Guard guard;
  return OwnedPoint(float(point.x),float(point.y)) || ownedLeft || ownedRight || dragging ||
    (cfg.advChat && advChatFocus) ||
    GetTickCount64()<blockLeftUntil || GetTickCount64()<blockRightUntil;
}
bool FocusedWindowEditsText(void* focusedWindow,bool& editing){
 editing=false;if(!focusedWindow)return true;
 // RoF2 CXWnd::IsType (0x868e10): ArrayClass2 runtime types at +0x44.
 // WRT_EDITWND=2; WRT_EDITHOTKEYWND=8 in the emu-rof2 layout.
 int count=0,shift=0;unsigned mask=0;void* blocks=nullptr;
 if(!Read(focusedWindow,0x44,count)||!Read(focusedWindow,0x4c,mask)||
    !Read(focusedWindow,0x50,shift)||!Read(focusedWindow,0x54,blocks)||
    count<0||count>64||shift<0||shift>16||mask!=((1u<<shift)-1))return false;
 for(int i=0;i<count;++i){void* block=nullptr;unsigned type=0;
  if(!Read(blocks,4*(unsigned(i)>>shift),block)||!Read(block,4*(unsigned(i)&mask),type))return false;
  if(type==2||type==8)editing=true;
 }
 return true;
}
bool ParseBoolArg(const std::string& tok,bool current,bool& out){
  std::string lower=tok;
  for(auto& c:lower)c=char(std::tolower(static_cast<unsigned char>(c)));
  if(lower=="on"){out=true;return true;}
  if(lower=="off"){out=false;return true;}
  if(lower=="toggle"){out=!current;return true;}
  return false;
}
bool ParseFloatArg(const std::string& tok,float& out){
  char* end=nullptr; out=std::strtof(tok.c_str(),&end);
  return end&&*end=='\0'&&std::isfinite(out);
}
bool ParseIntArg(const std::string& tok,int& out){
  char* end=nullptr; const long v=std::strtol(tok.c_str(),&end,10);
  if(!end||*end!='\0')return false;
  out=int(std::clamp(v,-1000000L,1000000L)); return true;
}
// Caller holds Guard. Mirrors Zeal /assistbar (inference mode only).
std::string AssistBarCommand(const std::vector<std::string>& args){
  if(args.empty()||args[0]=="status")
    return "Assist bar "+std::string(cfg.assistBar?"on":"off")+" mode="+
      (cfg.assistMode?"defend":"assist")+" window="+std::to_string(cfg.assistWindowMs)+
      "ms refresh="+(cfg.assistAutoRefresh?"on ":"off ")+std::to_string(cfg.assistRefreshMs)+"ms at "+(cfg.assistX>=0?std::to_string(int(cfg.assistX))+","+std::to_string(int(cfg.assistY)):"auto");
  bool value=false;
  if(ParseBoolArg(args[0],cfg.assistBar,value)){
    cfg.assistBar=value;AssistClean();Save();
    return std::string("Assist bar ")+(value?"on":"off");
  }
  if(args[0]=="position"&&args.size()>=3){
    float x=0,y=0;
    if(ParseFloatArg(args[1],x)&&ParseFloatArg(args[2],y)){
      cfg.assistX=std::clamp(x,0.f,16000.f);cfg.assistY=std::clamp(y,0.f,16000.f);Save();
      return "Assist bar position "+std::to_string(int(cfg.assistX))+" "+std::to_string(int(cfg.assistY));
    }
  }
  if(args[0]=="mode"&&args.size()>=2&&(args[1]=="assist"||args[1]=="defend")){
    cfg.assistMode=args[1]=="defend"?1:0;Save();
    return "Assist bar mode "+args[1];
  }
  if(args[0]=="window"&&args.size()>=2){
    int ms=0;
    if(ParseIntArg(args[1],ms)){
      cfg.assistWindowMs=std::clamp(ms,1000,60000);Save();
      return "Assist bar window "+std::to_string(cfg.assistWindowMs)+"ms";
    }
  }
  if(args[0]=="refresh"&&args.size()>=2){
    if(args[1]=="off"){cfg.assistAutoRefresh=false;Save();return "Assist bar auto-refresh off";}
    if(args[1]=="on"){
      cfg.assistAutoRefresh=true;
      if(args.size()>=3){int ms=0;if(ParseIntArg(args[2],ms))cfg.assistRefreshMs=ms==0?0:std::clamp(ms,1000,60000);}
      Save();
      return "Assist bar auto-refresh on ("+std::to_string(cfg.assistRefreshMs)+" ms)";
    }
    int ms=0;
    if(ParseIntArg(args[1],ms)){
      cfg.assistRefreshMs=ms==0?0:std::clamp(ms,1000,60000);Save();
      return "Assist bar refresh interval "+std::to_string(cfg.assistRefreshMs)+"ms";
    }
  }
  return "Usage: assistbar [on|off|toggle|status|position X Y|mode assist|defend|window MS|refresh on [MS]|off|MS]";
}
// Caller holds Guard. Mirrors Zeal /raidbars (font/barsize/background use
// the HUD scale instead of bitmap fonts; grid sets rows, columns flow to
// the screen edge).
std::string RaidBarCommand(const std::vector<std::string>& args){
  auto status=[&]{
    const std::vector<int> priority(cfg.raidOptions.classPriority.begin(),cfg.raidOptions.classPriority.end());
    return "Raid bars "+std::string(cfg.raidBars?"on":"off")+
      " groups="+(cfg.raidOptions.byGroup?"on":"off")+
      " showall="+(cfg.raidOptions.showAll?"on":"off")+
      " clickable="+(cfg.raidBarsClickable?"on":"off")+
      " pos="+std::to_string(int(cfg.raidBarX))+","+std::to_string(int(cfg.raidBarY))+
      " threshold="+std::to_string(cfg.raidOptions.threshold)+
      " priority="+hud::JoinClassIds(priority)+
      " filter="+hud::JoinClassFlags(cfg.raidOptions.classFilter)+
      " always="+hud::JoinClassFlags(cfg.raidOptions.classAlways)+
      " never="+hud::JoinClassFlags(cfg.raidOptions.classNever);
  };
  if(args.empty()||args[0]=="status")return status();
  bool value=false;
  if(ParseBoolArg(args[0],cfg.raidBars,value)){
    cfg.raidBars=value;Save();
    return std::string("Raid bars ")+(value?"on":"off");
  }
  if(args.size()>=2){
    if(args[0]=="groups"&&ParseBoolArg(args[1],cfg.raidOptions.byGroup,value)){cfg.raidOptions.byGroup=value;Save();return std::string("Raid bars group sort ")+(value?"on":"off");}
    if(args[0]=="showall"&&ParseBoolArg(args[1],cfg.raidOptions.showAll,value)){cfg.raidOptions.showAll=value;Save();return std::string("Raid bars showall ")+(value?"on":"off");}
    if(args[0]=="clickable"&&ParseBoolArg(args[1],cfg.raidBarsClickable,value)){cfg.raidBarsClickable=value;Save();return std::string("Raid bars clickable ")+(value?"on":"off");}
  }
  if(args[0]=="threshold"&&args.size()>=2){
    int v=0;
    if(ParseIntArg(args[1],v)){
      cfg.raidOptions.threshold=std::clamp(v,0,100);Save();
      return "Raid bars filter threshold "+std::to_string(cfg.raidOptions.threshold)+"%";
    }
  }
  if(args[0]=="position"&&args.size()>=3){
    float x=0,y=0;
    if(ParseFloatArg(args[1],x)&&ParseFloatArg(args[2],y)){
      cfg.raidBarX=std::clamp(x,0.f,16000.f);cfg.raidBarY=std::clamp(y,0.f,16000.f);Save();
      return "Raid bars position "+std::to_string(int(cfg.raidBarX))+" "+std::to_string(int(cfg.raidBarY));
    }
  }
  if(args[0]=="grid"&&args.size()>=2){
    int rows=0;
    if(ParseIntArg(args[1],rows)){
      cfg.raidBarRows=std::clamp(rows,1,72);Save();
      return "Raid bars grid rows "+std::to_string(cfg.raidBarRows);
    }
  }
  if(args[0]=="priority"||args[0]=="always"||args[0]=="never"||args[0]=="filter"){
    std::string list;
    for(std::size_t i=1;i<args.size();++i){ if(!list.empty())list+=' '; list+=args[i]; }
    const auto ids=hud::ParseClassList(list);
    if(args[0]=="priority"){
      std::array<int,16> perm{}; int n=0;
      for(int id:ids)if(n<16)perm[n++]=id;
      for(int id:hud::DefaultClassPriority()){
        if(n>=16)break;
        bool have=false; for(int i=0;i<n;++i)have=have||perm[i]==id;
        if(!have)perm[n++]=id;
      }
      cfg.raidOptions.classPriority=perm;Save();
      return "Raid bars priority "+hud::JoinClassIds(ids);
    }
    auto& flags=args[0]=="always"?cfg.raidOptions.classAlways:
      args[0]=="never"?cfg.raidOptions.classNever:cfg.raidOptions.classFilter;
    flags.fill(false);
    for(int id:ids)flags[id-1]=true;
    Save();
    return "Raid bars "+args[0]+" "+hud::JoinClassIds(ids);
  }
  if(args[0]=="barwidth"||args[0]=="barheight"||args[0]=="font"||args[0]=="background")
    return "Raid bar size follows the HUD scale; use position/grid/threshold/groups/showall.";
  return "Usage: raidbars [on|off|toggle|status|groups on|off|showall on|off|clickable on|off|threshold N|position X Y|grid ROWS|priority|always|never|filter <classes>]";
}
// Caller holds Guard.
std::string TimestampCommand(const std::vector<std::string>& args){
  auto describe=[&]{
    return std::string("Chat timestamps ")+
      (cfg.chatTimestamps==0?"off":cfg.chatTimestamps==1?"long [hh:mm:ss tt]":
       cfg.chatTimestamps==2?"short [HH:mm]":"short+secs [HH:mm:ss]");
  };
  if(args.empty()||args[0]=="status")return describe();
  int mode=cfg.chatTimestamps;
  if(args[0]=="off"||args[0]=="0")mode=0;
  else if(args[0]=="on"||args[0]=="1")mode=1;
  else if(args[0]=="2")mode=2;
  else if(args[0]=="3")mode=3;
  else if(args[0]=="toggle")mode=(mode+1)%4;
  else return "Usage: timestamp [0|1|2|3|on|off|toggle|status]";
  cfg.chatTimestamps=mode; Save();
  return describe();
}
// Caller holds Guard.
std::string TriggerCommand(const std::vector<std::string>& args){
  auto status=[&]{
    std::string out="Triggers "+std::string(cfg.triggers?"on":"off")+", "+
      std::to_string(triggerRules.size())+" loaded ("+
      (cfg.triggerFile.empty()?hudCharacterName+"-Triggers.txt":cfg.triggerFile)+")";
    if(!triggerEvents.empty()){
      const auto now=GetTickCount64();
      out+="; active:";
      for(const auto& e:triggerEvents)
        out+=" "+e.label+" ("+std::to_string((e.expiresMs>now?(e.expiresMs-now+999)/1000:0))+"s)";
    }
    return out;
  };
  if(args.empty()||args[0]=="status")return status();
  bool value=false;
  if(ParseBoolArg(args[0],cfg.triggers,value)){
    cfg.triggers=value;
    if(value&&triggerRules.empty()){
      int loaded=0; std::string error;
      if(!cfg.triggerFile.empty())
        LoadTriggerFile(cfg.triggerFile,hudCharacterName,loaded,error);
      else if(!hudCharacterName.empty())
        LoadTriggerFile("",hudCharacterName,loaded,error);
    }
    Save();
    return std::string("Triggers ")+(value?"on":"off");
  }
  if(args[0]=="clear"){triggerEvents.clear();return "Cleared active trigger events";}
  if(args[0]=="list"){
    if(triggerRules.empty())return "No triggers are loaded";
    std::string out="Triggers:";
    for(const auto& rule:triggerRules)
      out+=" ["+std::string(rule.def.action==hud::TriggerAction::Add?"Add":
        rule.def.action==hud::TriggerAction::Refresh?"Refresh":"Clear")+
        " "+rule.def.label+" "+std::to_string(rule.def.durationSec)+"s]";
    return out;
  }
  if(args[0]=="load"){
    const std::string filename=args.size()>=2?args[1]:"";
    if(!filename.empty()){
      bool clean=filename.size()<=128&&filename.find("..")==std::string::npos;
      for(char c:filename){
        const bool ok=(c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.';
        if(!ok)clean=false;
      }
      if(!clean)return "Usage: triggers load [filename] (plain file name in the game folder)";
    }
    if(filename.empty()&&hudCharacterName.empty())
      return "Character unknown yet; zone in once, then load triggers";
    int loaded=0; std::string error;
    if(!LoadTriggerFile(filename,hudCharacterName,loaded,error))
      return "Triggers load failed: "+error;
    cfg.triggerFile=filename;
    triggerLoadedFor=hudCharacterName;
    Save();
    return "Loaded "+std::to_string(loaded)+" triggers from "+
      (filename.empty()?hudCharacterName+"-Triggers.txt":filename);
  }
  if(args[0]=="position"&&args.size()>=3){
    float x=0,y=0;
    if(ParseFloatArg(args[1],x)&&ParseFloatArg(args[2],y)){
      cfg.triggerX=std::clamp(x,0.f,16000.f);cfg.triggerY=std::clamp(y,0.f,16000.f);Save();
      return "Trigger position "+std::to_string(int(cfg.triggerX))+" "+std::to_string(int(cfg.triggerY));
    }
  }
  if(args[0]=="font")return "Trigger font follows the HUD font; /triggers font is not supported";
  return "Usage: triggers [on|off|toggle|status|clear|list|load [file]|position X Y]";
}
// Caller holds Guard.
std::string AbbrevCommand(const std::vector<std::string>& args){
  auto describe=[&]{
    return "Abbreviated chat set to "+std::to_string(cfg.abbrevChat)+" ("+
      (cfg.abbrevChat==0?"Off":cfg.abbrevChat==1?"Chat only":"Chat and Log")+")";
  };
  if(args.empty()||args[0]=="status")return describe();
  if(args[0]=="off"||args[0]=="0")cfg.abbrevChat=0;
  else if(args[0]=="on"||args[0]=="1")cfg.abbrevChat=1;
  else if(args[0]=="2")cfg.abbrevChat=2;
  else if(args[0]=="toggle")cfg.abbrevChat=cfg.abbrevChat>0?0:1;
  else return "Usage: abbreviatedchat [0|1|2|on|off|toggle|status]";
  Save();
  return describe();
}
// Caller holds Guard. Zeal /targetring parity plus style/texture options.
std::string TargetRingCommand(const std::vector<std::string>& args){
  auto describe=[&]{
    return "Target ring "+std::string(cfg.targetRing?"on":"off")+
      " style="+(cfg.targetRingTexture.empty()
        ?std::string(hud::TargetRingStyleName(cfg.targetRingStyle))
        :"texture:"+cfg.targetRingTexture)+
      " size="+std::to_string(int(cfg.targetRingOuter))+
      " inner="+std::to_string(int(cfg.targetRingInner*100+.5f))+"%"+
      " cone="+(cfg.targetRingCone?"on":"off")+
      " color="+(cfg.targetRingTargetColor?"target":"con")+
      " indicator="+(cfg.targetRingIndicator?"on":"off")+
      " spin="+(cfg.targetRingSpin?"on":"off")+
      " headinglock="+(cfg.targetRingSpin?"off":"on")+
      " disableself="+(cfg.targetRingDisableSelf?"on":"off");
  };
  if(args.empty()||args[0]=="status")return describe();
  bool value=false;
  if(ParseBoolArg(args[0],cfg.targetRing,value)){
    cfg.targetRing=value;Save();
    return std::string("Target ring ")+(value?"on":"off");
  }
  auto boolOpt=[&](const char* key,bool& field,const char* label)->std::string{
    if(args.size()>=2&&ParseBoolArg(args[1],field,value))field=value;
    else field=!field;
    Save();
    return std::string("Target ring ")+label+" "+(field?"on":"off");
  };
  if(args[0]=="indicator")return boolOpt("indicator",cfg.targetRingIndicator,"attack indicator");
  if(args[0]=="cone")return boolOpt("cone",cfg.targetRingCone,"cone");
  if(args[0]=="targetcolor")return boolOpt("targetcolor",cfg.targetRingTargetColor,"target color");
  if(args[0]=="spin")return boolOpt("spin",cfg.targetRingSpin,"spin (off = turns with target heading)");
  if(args[0]=="matchheading"){
    bool desired=!cfg.targetRingSpin; // current heading-lock state
    if(args.size()>=2&&ParseBoolArg(args[1],desired,value))desired=value; else desired=!desired;
    cfg.targetRingSpin=!desired; Save();
    return std::string("Target ring match heading ")+(desired?"on":"off");
  }
  if(args[0]=="disableself")return boolOpt("disableself",cfg.targetRingDisableSelf,"disable for self");
  if(args[0]=="style"&&args.size()>=2){
    const int style=hud::ParseTargetRingStyle(args[1]);
    if(style<0)return "Ring styles: classic dashed arrows dots double (or number 0-4)";
    cfg.targetRingStyle=style;cfg.targetRingTexture.clear();Save();
    return std::string("Ring style ")+hud::TargetRingStyleName(style);
  }
  if(args[0]=="textures"){
    const auto& names=RingTextureNames();
    if(names.empty())return "No ring textures: drop .tga files in the targetrings folder by eqgame.exe";
    std::string out="Ring textures:";
    for(const auto& n:names)out+=" "+n;
    return out;
  }
  if(args[0]=="texture"&&args.size()>=2){
    if(args[1]=="none"||args[1]=="off"){cfg.targetRingTexture.clear();Save();return "Ring texture off";}
    std::string canonical;
    for(const auto& n:RingTextureNames())
      if(LowerAscii(n)==LowerAscii(args[1]))canonical=n;
    if(canonical.empty())return "Unknown ring texture '"+args[1]+"' (see /targetring textures)";
    if(!LoadRingTexture(canonical))return "Could not load ring texture '"+canonical+"'";
    cfg.targetRingTexture=canonical;Save();
    return "Ring texture "+canonical;
  }
  if((args[0]=="size"||args[0]=="outer")&&args.size()>=2){
    float f=0;
    if(ParseFloatArg(args[1],f)){cfg.targetRingOuter=std::clamp(f,1.f,40.f);Save();return "Ring size "+std::to_string(int(cfg.targetRingOuter));}
  }
  if(args[0]=="inner"&&args.size()>=2){
    float f=0;
    if(ParseFloatArg(args[1],f)){
      if(f>1.f)f/=100.f;
      cfg.targetRingInner=std::clamp(f,.05f,.95f);Save();
      return "Ring inner "+std::to_string(int(cfg.targetRingInner*100+.5f))+"%";
    }
  }
  if((args[0]=="transparency"||args[0]=="alpha")&&args.size()>=2){
    float f=0;
    if(ParseFloatArg(args[1],f)){cfg.targetRingTransparency=std::clamp(f,0.f,1.f);Save();return "Ring transparency "+std::to_string(cfg.targetRingTransparency);}
  }
  if(args[0]=="flash"&&args.size()>=2){
    float f=0;
    if(ParseFloatArg(args[1],f)){cfg.targetRingFlash=std::clamp(f,.1f,5.f);Save();return "Ring flash speed "+std::to_string(cfg.targetRingFlash);}
  }
  if(args.size()==1){
    float f=0; // Zeal compat: bare number sets the inner percentage.
    if(ParseFloatArg(args[0],f)){
      if(f>1.f)f/=100.f;
      cfg.targetRingInner=std::clamp(f,.05f,.95f);Save();
      return "Ring inner "+std::to_string(int(cfg.targetRingInner*100+.5f))+"%";
    }
  }
  return "Usage: targetring [on|off|toggle|status|indicator|style classic|dashed|arrows|dots|double|texture <name>|textures|size 1-40|inner <pct>|transparency 0-1|cone|targetcolor|spin|matchheading|disableself|flash <speed>]";
}
void __cdecl ProcessMouseHook() {
  const bool blocked=OwnNativeMouse();
  if (blocked || flushNativeMouse) {
    auto *device=static_cast<IDirectInputDevice8A*>(Global(
      {0xe67b50,addresses::Storage::PointerStorage}));
    FlushMouseDevice(device);
  }
  flushNativeMouse=blocked;
  if (!blocked && originalProcessMouse) originalProcessMouse();
}
void __fastcall LeftDownHook(void *self,void*,int x,int y) {
  if (!OwnNativeMouse() && originalLeftDown) { worldLeftHeld=true; originalLeftDown(self,x,y); }
}
void __fastcall RightDownHook(void *self,void*,int x,int y) {
  {
    static int advMouseLogs = 0;
  }
  if (!OwnNativeMouse() && originalRightDown) { worldRightHeld=true; originalRightDown(self,x,y); }
}
void __cdecl WheelHook(int delta) {
  bool used = false;
  if (InGame()) {
    Guard guard;
    POINT p{};
    CurrentHudMousePoint(p);
    if (delta && MapHit(float(p.x), float(p.y))) {
      if (GetTickCount64() - wheelMessageTick > 100) {
        cfg.zoom = std::clamp(cfg.zoom + (delta > 0 ? -1 : 1), 0, 4);
        Save();
      }
      used = true;
    } else if (cfg.advChat && advChatBounds.w > 0 && Inside(float(p.x), float(p.y), advChatBounds)) {
      if (advSoundOpen || advEmoteOpen) advPanelScroll = std::clamp(advPanelScroll + (delta > 0 ? -3 : 3), 0, 100000); // inverted wheel
      else { advChatScroll = std::clamp(advChatScroll + (delta > 0 ? 3 : -3), 0, 1000000); if (delta > 0) advChatStick = false; if (advChatScroll == 0) advChatStick = true; }
      used = true;
    } else if ((menu || (cfg.advChat && advChatBounds.w > 0 && Inside(float(p.x), float(p.y), advChatBounds))) && OwnedPoint(float(p.x), float(p.y)))
      used = true;
  }
  if (!used && originalWheel)
    originalWheel(delta);
}
void __fastcall LeftHook(void *self, void *, int x, int y) {
  if (worldLeftHeld.exchange(false)) {
    if (originalLeft) originalLeft(self,x,y);
    return;
  }
  bool used = false;
  if (InGame()) {
    Guard guard;
    used = OwnedPoint(float(x), float(y)) || ownedLeft || GetTickCount64() < blockLeftUntil;
  }
  if (!used && originalLeft)
    originalLeft(self, x, y);
}
void __fastcall RightHook(void *self, void *, int x, int y) {
  if (worldRightHeld.exchange(false)) {
    if (originalRight) originalRight(self,x,y);
    return;
  }
  bool used = false;
  if (InGame()) {
    Guard guard;
    used = OwnedPoint(float(x), float(y)) || ownedRight || GetTickCount64() < blockRightUntil;
  }
  if (!used && originalRight)
    originalRight(self, x, y);
}
// Zeal CameraMods mouse smoothing/sensitivity (camera_mods.cpp):
// ProcessMouseAndGetKey (0x52437F) fps-compensated sensitivity update and
// procMouse (0x537707) smoothed deltas. First-person view only this
// increment; ZealCam view (DoCamAI/wheel) follows in the next stage.
float camFps=60.f,camSensX=0.7f,camSensY=0.4f;
ULONGLONG camSensLastTick=0;
int ReadCameraViewInt(){
  int v=-1;const auto a=VA(0x63be68,4);
  if(a)Read(reinterpret_cast<void*>(a),0,v);
  return v;
}
bool ZealUiActive(){
  void* display=Global(addresses::Display);unsigned started=0;
  return display&&Read(display,0x2ca4,started)&&started!=0; // WorldDisplayStarted
}
void* ZealViewActorEntity(){
  void* va=nullptr;const auto a=VA(0x63d6c0,sizeof(void*));
  if(a)Read(reinterpret_cast<void*>(a),0,va);
  void* ent=nullptr;
  if(va)Read(va,0x60,ent); // ViewActor->Entity
  return ent;
}
void* ZealPitchControlEntity(void* controlled){
  void* self=Global(addresses::LocalPlayer);
  if(self&&self!=controlled){
    void* sa=nullptr;
    if(Read(self,0x84,sa)&&sa){void* mount=nullptr;if(Read(sa,0x194,mount)&&mount==controlled)return self;}
  }
  return controlled;
}
bool ZealCanMove(void* controlled){
  if(!controlled)return false;
  void* self=Global(addresses::LocalPlayer);
  void* ent=controlled;
  if(ent!=self&&self){
    void* sa=nullptr;
    if(Read(self,0x84,sa)&&sa){void* mount=nullptr;if(Read(sa,0x194,mount)&&mount==ent){void* rider=nullptr;if(Read(sa,0x198,rider)&&rider)ent=rider;}}
  }
  void* ai=nullptr;if(!Read(ent,0x84,ai)||!ai)return false;
  void* va=nullptr;Read(ai,0,va);
  void* viewActor=nullptr;const auto a=VA(0x63d6c0,sizeof(void*));
  if(a)Read(reinterpret_cast<void*>(a),0,viewActor);
  if(va!=viewActor)return false;
  void* ci=nullptr;
  if(Read(ent,0x88,ci)&&ci){std::uint16_t st=0;if(Read(ci,0x9e,st)&&st)return false;} // StunnedState
  BYTE stand=0;
  return Read(ent,0xb1,stand)&&(stand==100||stand==111); // Standing/Ducking
}
// ZealCam view replacement (camera_mods.cpp): DoCamAI override, wheel
// zoom transitions, cam-lock chase. Left-pan/cursor, auto-follow and
// dampen-levitation remain backlog.
float zealCamPitch=0,zealCamYaw=0,zealCamZoom=0,zealDesiredZoom=0;
bool camChaseMode=false,camResetPending=false;
float ZealMaxZoom(){return std::clamp(cfg.maxZoom,5.f,100.f);} // Zeal max_zoom_out=100 cap
float ZealPitchToNormal(float gp){float s=(gp/128.f)*90.f;return std::clamp(s,-89.99f,89.99f);}
float ZealPitchToGame(float zp){float u=(zp/90.f)*128.f;return std::clamp(u,-128.f,128.f);}
bool ZealKeyDown(int idx){
  const auto a=VA(0x7ce04c,4);int v=0; // kKeyDownStates
  return a&&Read(reinterpret_cast<void*>(a+idx*4),0,v)&&v!=0;
}
bool ZealCamActiveNow(){return cfg.camera&&ZealUiActive()&&ReadCameraViewInt()==2;}
void ZealSetCameraView(int v){
  const auto a=VA(0x63be68,4);SIZE_T w=0;
  if(a)WriteProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(a),&v,4,&w);
}
void ZealSetCamActive(){
  if(!cfg.camera)return;
  ZealSetCameraView(2); // ZealCam index == ThirdPerson2 slot
  void* controlled=Global(addresses::ControlledPlayer);
  if(controlled){float h=0;if(Read(controlled,0x54,h))zealCamYaw=h;}
  void* pitchEnt=ZealPitchControlEntity(controlled);
  float p=0;if(pitchEnt&&Read(pitchEnt,0x74,p))zealCamPitch=ZealPitchToNormal(p);
  zealDesiredZoom=std::clamp(zealDesiredZoom,5.f,ZealMaxZoom());
  zealCamZoom=zealDesiredZoom;
}
Point ZealViewActorHeadPos(){
  void* self=ZealViewActorEntity();Point head{};
  if(!self)return head;
  Read(self,0x48,head); // Entity.Position (raw Y,X,Z order)
  float camOff=0,modelOff=0;
  Read(self,0x8c,camOff);Read(self,0x90,modelOff);
  head.z+=(camOff-modelOff)-0.5f;
  return head;
}
Point ZealCamPosBehind(const Point& head,float dist,float yaw,float pitchDeg){
  static Point lastGood{};
  const float yawRads=yaw*(2.f*hud::Pi)/512.f;
  const float pitchRads=pitchDeg*(hud::Pi/180.f);
  if(pitchRads>-hud::Pi/2&&pitchRads<hud::Pi/2){
    const float horiz=dist*std::cos(pitchRads);
    const float vert=dist*std::sin(pitchRads);
    lastGood={head.x-horiz*std::cos(yawRads),head.y-horiz*std::sin(yawRads),head.z+vert};
  }
  return lastGood;
}
bool ZealCollideWithWorld(const Point& start,const Point& end,Point& result){
  void* display=Global(addresses::Display);if(!display)return false;
  using CollideFn=char(__thiscall*)(void*,float,float,float,float,float,float,float*,float*,float*,char);
  static CollideFn fn=nullptr;static bool tried=false;
  if(!tried){tried=true;fn=reinterpret_cast<CollideFn>(VA(0x4b3c45,5));}
  if(!fn)return false;
  result=end;
  fn(display,start.x,start.y,start.z,end.x,end.y,end.z,&result.x,&result.y,&result.z,3);
  const float dx=result.x-end.x,dy=result.y-end.y,dz=result.z-end.z;
  return std::hypot(std::hypot(dx,dy),dz)>0.1f;
}
bool ZealCalcCameraPositions(Point& head,Point& wanted){
  head=ZealViewActorHeadPos();
  wanted=ZealCamPosBehind(head,zealCamZoom,zealCamYaw,-zealCamPitch);
  Point result=wanted;
  if(ZealCollideWithWorld(head,wanted,result)){wanted=result;return false;}
  return true;
}
float ZealGetPitch(const Point& camPos,const Point& target){
  const float dx=target.x-camPos.x,dy=target.y-camPos.y,dz=target.z-camPos.z;
  const float pitch=std::atan2(dz,std::hypot(dx,dy))*(180.f/hud::Pi);
  return pitch*(128.f/90.f);
}
int ZealRegionFromPos(Point& pos){
  static int lastGood=0;
  void* display=Global(addresses::Display);if(!display)return lastGood;
  void* world=nullptr;Read(display,0x4,world);
  using RegionFn=int(__cdecl*)(void*,Point*);
  static RegionFn fn=nullptr;static bool tried=false;
  if(!tried){tried=true;const auto a=VA(0x7f9a30,sizeof(void*));void* f=nullptr;
    if(a&&Read(reinterpret_cast<void*>(a),0,f))fn=reinterpret_cast<RegionFn>(f);}
  if(!fn)return lastGood;
  const int r=fn(world,&pos);
  if(r!=-1)lastGood=r;
  return lastGood;
}
void ZealHandleDoCamAI(){
  if(!ZealCamActiveNow())return;
  Point head,wanted;
  ZealCalcCameraPositions(head,wanted);
  void* camInfo=nullptr;const auto var=VA(0x63b928,sizeof(void*));
  if(var)Read(reinterpret_cast<void*>(var),0,camInfo);
  if(!camInfo)return;
  SIZE_T w=0;
  WriteProcessMemory(GetCurrentProcess(),static_cast<BYTE*>(camInfo)+0x08,&wanted,sizeof(wanted),&w);
  StoreFloat(static_cast<BYTE*>(camInfo)+0x14,zealCamYaw);
  StoreFloat(static_cast<BYTE*>(camInfo)+0x18,ZealGetPitch(wanted,head));
  const int region=ZealRegionFromPos(wanted);
  WriteProcessMemory(GetCurrentProcess(),static_cast<BYTE*>(camInfo)+0x04,&region,4,&w);
}
void ZealUpdateDesiredZoom(float zoom){
  zealDesiredZoom+=zoom;
  const float mx=ZealMaxZoom();
  if(zealDesiredZoom>mx)zealDesiredZoom=mx;
  else if(zealDesiredZoom<5&&zoom<0)zealDesiredZoom=0;
  if(zealDesiredZoom==0&&ZealCamActiveNow()){
    void* pitchEnt=ZealPitchControlEntity(Global(addresses::ControlledPlayer));
    if(pitchEnt)StoreFloat(static_cast<BYTE*>(pitchEnt)+0x74,ZealPitchToGame(zealCamPitch));
    ZealSetCameraView(0);
  }
  if(zoom>0&&ZealCamActiveNow()){
    Point h,w;if(!ZealCalcCameraPositions(h,w))zealDesiredZoom-=zoom;
  }
}
bool ZealHandleMouseWheel(int delta){
  if(!ZealUiActive()||!cfg.camera)return false;
  const int view=ReadCameraViewInt();
  if(view!=0&&view!=2)return false;
  int hover=0;const auto ha=VA(0x809dd8,4); // mouse_hover_window
  if(ha)Read(reinterpret_cast<void*>(ha),0,hover);
  if(hover)return false;
  if(delta<0&&view==0)ZealSetCamActive();
  else if(delta&&view==2)ZealUpdateDesiredZoom(delta>0?-5.f:5.f);
  return true;
}
void ZealSetMountLev(void* mount,bool dampen){
  if(!mount)return;
  std::uint16_t race=0;
  if(!Read(mount,0xaa,race)||race!=216)return; // Horse race
  void* ai=nullptr;if(!Read(mount,0x84,ai)||!ai)return;
  const std::uint16_t sz=dampen?0x02:0x10;
  const float mod=dampen?0.01f:0.1f;
  SIZE_T w=0;
  WriteProcessMemory(GetCurrentProcess(),static_cast<BYTE*>(ai)+0x84,&sz,2,&w);
  WriteProcessMemory(GetCurrentProcess(),static_cast<BYTE*>(ai)+0x8C,&mod,4,&w);
}
void ZealSynchronizeLev(){
  void* self=Global(addresses::LocalPlayer);if(!self)return;
  void* ai=nullptr;if(!Read(self,0x84,ai)||!ai)return;
  const bool dampen=cfg.dampenLev;
  const std::uint16_t sz=dampen?0x02:0x10;
  const float mod=dampen?0.01f:0.1f;
  SIZE_T w=0;
  WriteProcessMemory(GetCurrentProcess(),static_cast<BYTE*>(ai)+0x84,&sz,2,&w);
  WriteProcessMemory(GetCurrentProcess(),static_cast<BYTE*>(ai)+0x8C,&mod,4,&w);
  void* mount=nullptr;Read(ai,0x194,mount);
  ZealSetMountLev(mount,dampen);
}
ULONGLONG g_levResyncAt=0;
// Zoning recreates ActorInfo and the client reapplies its own lev/mount
// sizing after CallbackZone, clobbering the dampened fields; a plain
// re-sync there is not enough (2026-12-24). Cycle the toggle off->on
// (writes undampened then dampened size/modifier, mounts included) to
// force the dampened state to stick. cfg ends in its original state.
void ZealCycleLevDampen(){
  if(!cfg.dampenLev){ZealSynchronizeLev();return;}
  cfg.dampenLev=false;ZealSynchronizeLev();
  cfg.dampenLev=true;ZealSynchronizeLev();
}
void ZealCallbackZone(){
  void* controlled=Global(addresses::ControlledPlayer);
  if(controlled){float h=0;if(Read(controlled,0x54,h))zealCamYaw=h;zealCamPitch=0;}
  if(zealDesiredZoom>0){zealDesiredZoom=std::clamp(zealDesiredZoom,5.f,ZealMaxZoom());zealCamZoom=zealDesiredZoom;}
  camChaseMode=false;
  ZealCycleLevDampen();
  if(cfg.dampenLev)g_levResyncAt=GetTickCount64()+3000; // one delayed re-cycle, in case spawn setup overwrote it again
}
bool ZealHandleProcMouse();
ULONGLONG camLmouseTime=0;
POINT camLmousePos{32767,32767};
bool camHideCursor=false;
bool ZealOverClientRect(){
  if(!window||!IsWindowVisible(window))return false;
  POINT cursor{};GetCursorPos(&cursor);
  POINT offset{0,0};ClientToScreen(window,&offset);
  cursor.x-=offset.x;cursor.y-=offset.y;
  RECT rect{};GetClientRect(window,&rect);
  return PtInRect(&rect,cursor)!=FALSE;
}
bool ZealGameUiHovered(){
  void* mgr=nullptr;const auto a=VA(0x809db4,sizeof(void*));
  if(a)Read(reinterpret_cast<void*>(a),0,mgr);
  void* hov=nullptr;
  return mgr&&Read(mgr,0x3c,hov)&&hov!=nullptr; // CXWndManager.Hovered
}
void ZealSetInternalCursorEnable(bool enable){
  const auto a=VA(0x53edef,1);if(!a)return;
  const BYTE want=enable?0x75:0xEB;
  BYTE cur=0;if(!Read(reinterpret_cast<void*>(a),0,cur)||cur==want)return;
  DWORD old=0;
  if(VirtualProtect(reinterpret_cast<void*>(a),1,PAGE_EXECUTE_READWRITE,&old)){
    *reinterpret_cast<BYTE*>(a)=want;
    DWORD ignored=0;VirtualProtect(reinterpret_cast<void*>(a),1,old,&ignored);
  }
}
void ZealSetGameMousePosition(int x,int y){
  SIZE_T w=0;
  auto put32=[&](std::uintptr_t va,int v){const auto a=VA(va,4);if(a)WriteProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(a),&v,4,&w);};
  put32(0x8092e8,x);put32(0x8092ec,y);put32(0x8090a8,x);put32(0x8090ac,y);
  const std::int16_t sx=std::int16_t(x),sy=std::int16_t(y);
  if(const auto a=VA(0x798580,2))WriteProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(a),&sx,2,&w);
  if(const auto a=VA(0x798582,2))WriteProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(a),&sy,2,&w);
}
void ZealSetWin32CursorToClientPosition(POINT pt){
  POINT offset{0,0};RECT rect{0,640,0,480};
  if(!window||!ClientToScreen(window,&offset)||!GetClientRect(window,&rect))return;
  int resX=640,resY=480;
  if(const auto a=VA(0x798564,4))Read(reinterpret_cast<void*>(a),0,resX);
  if(const auto a=VA(0x798568,4))Read(reinterpret_cast<void*>(a),0,resY);
  const int width=std::max(resX,640),height=std::max(resY,480);
  static int eqwType=0;
  if(!eqwType){
    HMODULE dll=GetModuleHandleA("eqw.dll");
    eqwType=(dll&&GetProcAddress(dll,"GetVersionStr"))?2:1;
  }
  const bool scaled=(width!=rect.right-rect.left)||(height!=rect.bottom-rect.top);
  if(eqwType==2&&scaled){
    pt.x=pt.x*(rect.right-rect.left)/width;
    pt.y=pt.y*(rect.bottom-rect.top)/height;
  }
  SetCursorPos(pt.x+offset.x,pt.y+offset.y);
}
void ZealUpdateLeftPan(){
  BYTE rdown=0,ldown=0;
  if(const auto a=VA(0x7985ea,1))Read(reinterpret_cast<void*>(a),0,rdown);
  if(const auto a=VA(0x798614,1))Read(reinterpret_cast<void*>(a),0,ldown);
  if(!rdown&&ldown&&ZealCamActiveNow()&&(camLmouseTime||ZealOverClientRect())&&!ZealGameUiHovered()){
    if(!camLmouseTime){
      camLmouseTime=GetTickCount64();
      camLmousePos={32767,32767};
      camHideCursor=true;
    }
    if(GetTickCount64()-camLmouseTime>unsigned(std::max(0,cfg.panDelay))){
      if(camHideCursor){
        camHideCursor=false;
        std::int32_t ax=0,ay=0;
        if(const auto a=VA(0x8092e8,4))Read(reinterpret_cast<void*>(a),0,ax);
        if(const auto a=VA(0x8092ec,4))Read(reinterpret_cast<void*>(a),0,ay);
        camLmousePos={ax,ay};
        ZealSetInternalCursorEnable(false);
      }
      if(camLmousePos.x!=32767){
        ZealHandleProcMouse();
        ZealSetGameMousePosition(camLmousePos.x,camLmousePos.y);
        ZealSetWin32CursorToClientPosition(camLmousePos);
      }
    }
  }else if(camLmouseTime){
    camLmouseTime=0;
    ZealSetInternalCursorEnable(true);
    camHideCursor=false;
  }
}
void ZealUpdateAutofollow(){
  if(!ZealCamActiveNow()||camLmouseTime)return;
  void* self=Global(addresses::LocalPlayer);if(!self)return;
  void* ai=nullptr;if(!Read(self,0x84,ai)||!ai)return;
  void* leader=nullptr;Read(ai,0x2e4,leader);if(!leader)return; // ActorInfo.Following
  void* controlled=Global(addresses::ControlledPlayer);
  void* mount=nullptr;Read(ai,0x194,mount);
  if(!controlled||(controlled!=self&&controlled!=mount))return;
  float h=0;if(Read(self,0x54,h))zealCamYaw=h;
}
void ZealProcessTimeTick(){
  if(camResetPending){camResetPending=false;ZealCallbackZone();}
  if(g_levResyncAt&&GetTickCount64()>=g_levResyncAt){
    g_levResyncAt=0;
    if(cfg.dampenLev)ZealCycleLevDampen();
  }
  const int view=ReadCameraViewInt();
  bool zoomOut=ZealKeyDown(19); // CMD_ZOOM_OUT
  if(zoomOut&&view==0){ZealSetCamActive();zoomOut=false;}
  ZealUpdateLeftPan();
  if(!ZealCamActiveNow())return;
  ZealUpdateAutofollow();
  if(ZealKeyDown(18))ZealUpdateDesiredZoom(-0.3f); // CMD_ZOOM_IN
  else if(zoomOut)ZealUpdateDesiredZoom(5>zealDesiredZoom?(5-zealDesiredZoom):0.3f);
  zealCamZoom+=(zealDesiredZoom-zealCamZoom)*0.3f;
  void* controlled=Global(addresses::ControlledPlayer);
  if(camChaseMode&&controlled){float h=0;if(Read(controlled,0x54,h))zealCamYaw=h;}
  camChaseMode=(ZealKeyDown(5)||ZealKeyDown(6))&&cfg.camLock; // CMD_RIGHT/LEFT
  if(ZealKeyDown(17))zealCamPitch=0.f; // CMD_CENTER_VIEW
  void* pitchEnt=ZealPitchControlEntity(controlled);
  if(pitchEnt){
    float p=0;Read(pitchEnt,0x74,p);
    if(ZealKeyDown(17)||(ZealKeyDown(15)&&p<0)||(ZealKeyDown(16)&&p>0)) // PITCH_UP/DOWN keys
      StoreFloat(static_cast<BYTE*>(pitchEnt)+0x74,0.f);
  }
}
void ZealUpdateFpsSensitivity(){
  const auto now=GetTickCount64();
  if(camSensLastTick){
    const auto elapsed=now-camSensLastTick;
    if(elapsed>2&&elapsed<100){
      const float newFps=1000.f/float(elapsed);
      camFps+=(newFps-camFps)*0.5f;
    }
  }
  camSensLastTick=now;
  const bool third=ReadCameraViewInt()==2; // ZealCam index
  if(cfg.useOldSens){
    const float scale=camFps/144.f;
    camSensX=(third?cfg.sens3X:cfg.sensX)*scale;
    camSensY=(third?cfg.sens3Y:cfg.sensY)*scale;
  }else{
    camSensX=third?cfg.sens3X:cfg.sensX;
    camSensY=third?cfg.sens3Y:cfg.sensY;
  }
}
void ZealHandleProcessMouse(){
  static int prevView=-1;
  const int view=ReadCameraViewInt();
  if(ZealUiActive()&&cfg.camera){
    Guard guard;
    ZealUpdateFpsSensitivity();
    ZealProcessTimeTick();
  }
  if(prevView!=view&&ZealUiActive()&&cfg.camera&&view==2)ZealSetCamActive();
  prevView=view;
}
bool ZealHandleProcMouse(){
  Guard guard;
  if(!cfg.camera||!ZealUiActive())return false;
  void* controlled=Global(addresses::ControlledPlayer);
  if(!controlled)return false;
  const int view=ReadCameraViewInt();
  const bool isZeal=view==2;
  if(view!=0&&!isZeal)return false; // FirstPerson + ZealCam view only
  BYTE rbutton=0,lbutton=0;
  if(const auto ra=VA(0x7985ea,1))Read(reinterpret_cast<void*>(ra),0,rbutton);
  if(const auto la=VA(0x798614,1))Read(reinterpret_cast<void*>(la),0,lbutton);
  if(!rbutton&&!(lbutton&&isZeal))return true; // Zeal: skip native procMouse, nothing to do
  const auto da=VA(0x798586,4);if(!da)return false;
  std::int16_t dx=0,dy=0;
  Read(reinterpret_cast<void*>(da),0,dx);Read(reinterpret_cast<void*>(da),2,dy);
  static float smoothX=0,smoothY=0;
  const float t=1.f/1.5f;
  smoothX+=(dx*camSensX-smoothX)*t;
  smoothY+=(dy*camSensY-smoothY)*t;
  if(std::fabs(smoothX)>5)smoothY/=2;
  const std::int16_t zero=0;SIZE_T written=0;
  WriteProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(da),&zero,2,&written);
  WriteProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(da+2),&zero,2,&written);
  BYTE invert=0;const auto ia=VA(0x7985e8,1);
  if(ia)Read(reinterpret_cast<void*>(ia),0,invert);
  if(invert)smoothY=-smoothY;
  if(rbutton&&ZealCanMove(controlled)){
    float heading=0;Read(controlled,0x54,heading);
    StoreFloat(static_cast<BYTE*>(controlled)+0x6C,std::fabs(smoothX)>0.1f?-smoothX/1000.f:0.f); // MovementSpeedHeading
    if(isZeal){
      zealCamYaw-=smoothX;
      zealCamYaw=std::fmod(zealCamYaw+512.f,512.f);
      StoreFloat(static_cast<BYTE*>(controlled)+0x54,zealCamYaw);
    }else{
      StoreFloat(static_cast<BYTE*>(controlled)+0x54,heading-smoothX);
    }
  }else if(isZeal){
    zealCamYaw-=smoothX; // left-button pan independent of heading
  }
  if(std::fabs(smoothY)>0){
    void* pitchEnt=ZealPitchControlEntity(controlled);
    if(isZeal){
      zealCamPitch=std::clamp(zealCamPitch-smoothY,-89.9f,89.9f);
      int shift=0;const auto ka=VA(0x799738,4); // KeyMods+Shift
      if(ka)Read(reinterpret_cast<void*>(ka),0,shift);
      if(shift&&pitchEnt)StoreFloat(static_cast<BYTE*>(pitchEnt)+0x74,ZealPitchToGame(zealCamPitch));
    }else if(pitchEnt&&pitchEnt==ZealViewActorEntity()){
      float pitch=0;
      if(Read(pitchEnt,0x74,pitch)){
        pitch=std::clamp(pitch-smoothY,-128.f,128.f);
        StoreFloat(static_cast<BYTE*>(pitchEnt)+0x74,pitch);
      }
    }
  }
  return true;
}
using ProcessMouseAndGetKeyFn=int(__cdecl*)();
ProcessMouseAndGetKeyFn originalProcessMouseAndGetKey=nullptr;
// Zeal CycleTarget (cycle_target.cpp): visible-list based cycling.
std::pair<unsigned,unsigned> cycleLastTargets{0,0};
int cycleIndex=-1;
std::vector<void*> cycleNearEnts;
bool ZealChatInputActive(){
  if(advChatFocus||advSearchFocus)return true;
  void* foc=nullptr;void* in=nullptr;BYTE ed=0;
  return NativeChatFocusReadback(foc,in,ed)&&foc&&foc==in;
}
bool ZealIsInvisibleToMe(void* ent,bool canSeeInvis,bool amGm){
  if(!ent)return false;
  BYTE type=255;int hp=0;
  Read(ent,0xa8,type);Read(ent,0x9c,hp);
  if(type>=2||hp<=0)return false;
  unsigned targetType=0;Read(ent,0x10c,targetType);
  if(targetType>0x40)return true;
  BYTE vis=0;Read(ent,0xae,vis);
  if(vis!=1)return false;
  if(!canSeeInvis)return true;
  BYTE gm=0;Read(ent,0x109,gm);
  if(!gm)return false;
  return !amGm;
}
std::vector<void*> ZealVisibleEnts(float maxDist,bool onlyTargetable){
  std::vector<void*> result;
  void* disp=Global(addresses::Display);if(!disp)return result;
  void* self=Global(addresses::LocalPlayer);if(!self)return result;
  { // Zeal update_get_camera_location
    void* fnPtr=nullptr;const auto fa=VA(0x7f99d4,sizeof(void*));
    if(fa)Read(reinterpret_cast<void*>(fa),0,fnPtr);
    if(fnPtr){
      using Fn=int(__cdecl*)(float*,float*);
      void* activeCam=nullptr;Read(disp,0x08,activeCam);
      reinterpret_cast<Fn>(fnPtr)(reinterpret_cast<float*>(activeCam),reinterpret_cast<float*>(static_cast<BYTE*>(disp)+0x1C));
    }
  }
  int count=0;
  {
    void* fnPtr=nullptr;const auto fa=VA(0x7f9850,sizeof(void*));
    if(fa)Read(reinterpret_cast<void*>(fa),0,fnPtr);
    if(!fnPtr)return result;
    using Fn=int(__cdecl*)(int*,float*,float*,float,int,void*);
    void* world=nullptr;Read(disp,0x04,world);
    void* activeCam=nullptr;Read(disp,0x08,activeCam);
    count=reinterpret_cast<Fn>(fnPtr)(reinterpret_cast<int*>(world),reinterpret_cast<float*>(activeCam),nullptr,maxDist,0x11,static_cast<BYTE*>(disp)+0x2CD0);
  }
  if(count<=0)return result;
  void* list=nullptr;Read(disp,0x2CD0+12,list);if(!list)return result;
  void* ci=Global(LocalPC);
  bool canSeeInvis=false;
  if(ci){
    using Fn=bool(__thiscall*)(void*);
    static Fn fn=nullptr;static bool tried=false;
    if(!tried){tried=true;fn=reinterpret_cast<Fn>(VA(0x4c0d02,5));}
    if(fn)canSeeInvis=fn(ci);
  }
  BYTE selfGm=0;Read(self,0x109,selfGm);
  Point selfPos{};Read(self,0x48,selfPos);
  for(int i=0;i<count;++i){
    std::int32_t cObj=0;
    if(!Read(list,std::size_t(i)*4,cObj)||!cObj)continue;
    void* ent=nullptr;
    if(!Read(reinterpret_cast<void*>(std::uintptr_t(cObj)+0x60),0,ent)||!ent||ent==self)continue;
    BYTE magic=0;if(!Read(ent,0,magic)||magic!=0x03)continue;
    void* ai=nullptr;if(!Read(ent,0x84,ai)||!ai)continue;
    unsigned invis=0;if(Read(ai,0x1B4,invis)&&invis)continue;
    if(ZealIsInvisibleToMe(ent,canSeeInvis,selfGm!=0))continue;
    Point ep{};if(!Read(ent,0x48,ep))continue;
    if(std::hypot(ep.x-selfPos.x,ep.y-selfPos.y)>maxDist)continue;
    bool add=!onlyTargetable;
    if(onlyTargetable){
      Point entHead=ep;float eh=0;Read(ent,0xf0,eh);entHead.z+=eh;
      Point myHead=selfPos;float sh=0;Read(self,0xf0,sh);myHead.z+=sh;
      const Point pairs[4][2]={{myHead,entHead},{myHead,ep},{selfPos,ep},{selfPos,entHead}};
      for(auto& pr:pairs){Point res;if(!ZealCollideWithWorld(pr[0],pr[1],res)){add=true;break;}}
    }
    if(add)result.push_back(ent);
  }
  return result;
}
bool ZealIsAMount(void* ent){
  void* ai=nullptr;if(!ent||!Read(ent,0x84,ai)||!ai)return false;
  void* rider=nullptr;if(!Read(ai,0x198,rider)||!rider)return false;
  BYTE rt=255;return Read(rider,0xa8,rt)&&rt==0;
}
void ZealCycleFilter(const std::vector<void*>& visible,BYTE type){
  cycleNearEnts.clear();
  for(void* ent:visible){
    BYTE magic=0,t=255,lvl=0;
    if(!Read(ent,0,magic)||magic!=0x03)continue;
    Read(ent,0xa8,t);Read(ent,0xad,lvl);
    if(t!=type||lvl==0)continue;
    if(ZealIsAMount(ent))continue;
    std::uint16_t ownerId=0;Read(ent,0x96,ownerId);
    if(ownerId){
      void* owner=Spawn(ownerId);
      BYTE ot=255;const bool haveOwner=owner&&Read(owner,0xa8,ot);
      if(!owner||(haveOwner&&(ot==1||ot==2)))cycleNearEnts.push_back(ent);
    }else cycleNearEnts.push_back(ent);
  }
  void* self=Global(addresses::LocalPlayer);
  Point sp{};if(self)Read(self,0x48,sp);
  std::sort(cycleNearEnts.begin(),cycleNearEnts.end(),[&](void* a,void* b){
    Point pa{},pb{};Read(a,0x48,pa);Read(b,0x48,pb);
    const float da=std::hypot(std::hypot(pa.x-sp.x,pa.y-sp.y),pa.z-sp.z);
    const float db=std::hypot(std::hypot(pb.x-sp.x,pb.y-sp.y),pb.z-sp.z);
    return da<db;
  });
}
void ZealCycleAddIndex(){
  ++cycleIndex;
  if(cycleIndex>=int(cycleNearEnts.size()))cycleIndex=0;
}
void* ZealGetNextEnt(float dist,BYTE type){
  static ULONGLONG lastPress=0;
  auto visible=ZealVisibleEnts(dist,true);
  if(GetTickCount64()-lastPress>3000)cycleIndex=-1;
  lastPress=GetTickCount64();
  if(visible.empty())return nullptr;
  ZealCycleFilter(visible,type);
  if(cycleNearEnts.empty())return nullptr;
  ZealCycleAddIndex();
  const auto* state=GetClientState();
  void* cur=state?state->GetTarget():nullptr;
  void* pick=cycleNearEnts[std::size_t(cycleIndex)];
  if(pick&&cur&&cur==pick){ZealCycleAddIndex();pick=cycleNearEnts[std::size_t(cycleIndex)];}
  return pick;
}
void* ZealGetNearestEnt(float dist,BYTE type){
  auto visible=ZealVisibleEnts(dist,type>0);
  if(visible.empty())return nullptr;
  ZealCycleFilter(visible,type);
  if(cycleNearEnts.empty())return nullptr;
  ZealCycleAddIndex(); // Zeal side effect (result uses front)
  return cycleNearEnts.front();
}
void ZealSetTargetEnt(void* ent){
  const auto a=VA(0x7f94ec,sizeof(void*));
  if(a){SIZE_T w=0;WriteProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(a),&ent,sizeof(ent),&w);}
}
void ZealCycleMainLoop(){
  const auto* state=GetClientState();
  void* tgt=state?state->GetTarget():nullptr;
  if(!tgt)return;
  std::uint16_t id=0;Read(tgt,0x94,id);
  if(id&&id!=cycleLastTargets.first){cycleLastTargets.second=cycleLastTargets.first;cycleLastTargets.first=id;}
}
void ZealCycleOnZone(){
  cycleLastTargets={0,0};cycleIndex=-1;cycleNearEnts.clear();
}
int __cdecl ProcessMouseAndGetKeyHook(){
  const int result=originalProcessMouseAndGetKey?originalProcessMouseAndGetKey():0;
  ZealHandleProcessMouse();
  MelodyTick(); // Zeal melody.cpp generic tick
  HelmTick(); // Zeal helm_manager delayed refresh/zone sync
  SsTick(); // Zeal spellsets delayed memorize + abort check
  MoTick(); // Zeal mouseover/item_display lazy init + process frame
  SeEnsureInitialized(); // Zeal spell_effects: sprite crash patch + deferred spell DB sync
  AfTick(); // Zeal autofire.cpp MainLoop
  BdTick(); // Zeal bandolier.cpp swap-step tick
  GvTick(); // Zeal npc_give.cpp tick
  GrpTick(); // Zeal ui_group InitUI defaults cache (zone change)
  BkTick(); // Zeal ui_bank money display fix
  HbTick(); // Zeal ui_hotbutton /timer render
  HfsTick(); // Zeal ui_hide_fake_slots delayed visibility check
  RdTick(); // Zeal raid.cpp queued raidmove sender
  PhysTick(); // Zeal physics.cpp move-timer reset on zone
  P10Tick(); // Zeal page10_binds social queue
  OfTick(); // Zeal outputfile popflags sends/finish
  SnTick(); // Zeal nameplate raid shownames transition check
  QeTick(); // QuarmChar-Exporter capture/upload poll
  return result;
}
using ProcMouseFn=void(__fastcall*)(void*,void*,int);
ProcMouseFn originalProcMouse=nullptr;
void __fastcall ProcMouseHook(void* game,void* unused,int a1){
  if(ZealHandleProcMouse())return;
  if(originalProcMouse)originalProcMouse(game,unused,a1);
}
using DoCamAIFn=void(__fastcall*)(int,int,void*);
DoCamAIFn originalDoCamAI=nullptr;
void __fastcall DoCamAIHook(int display,int u,void* player){
  if(originalDoCamAI)originalDoCamAI(display,u,player);
  ZealHandleDoCamAI();
}
using MouseWheelFn=int(__fastcall*)(void*,int,int);
MouseWheelFn originalMouseWheel=nullptr;
int __fastcall MouseWheelHook(void* mgr,int unused,int delta){
  if(ZealHandleMouseWheel(delta))return 0;
  return originalMouseWheel?originalMouseWheel(mgr,unused,delta):0;
}
using GetClickedActorFn=int(__fastcall*)(int,int,int,int,int);
GetClickedActorFn originalGetClickedActor=nullptr;
void ZealMinimizeRadius(void* entity,std::vector<std::pair<void*,float>>& radii){
  void* ai=nullptr;if(!entity||!Read(entity,0x84,ai)||!ai)return;
  void* va=nullptr;if(!Read(ai,0,va)||!va)return;
  float* radius=reinterpret_cast<float*>(static_cast<BYTE*>(va)+0x38); // ViewActor.BoundingRadius
  float orig=0;std::memcpy(&orig,radius,sizeof(orig));
  radii.push_back({radius,orig});
  StoreFloat(radius,0.001f);
  void* mount=nullptr;Read(ai,0x194,mount);
  if(!mount)return;
  void* mai=nullptr;if(!Read(mount,0x84,mai)||!mai)return;
  void* mva=nullptr;if(!Read(mai,0,mva)||!mva)return;
  float* mr=reinterpret_cast<float*>(static_cast<BYTE*>(mva)+0x38);
  float morig=0;std::memcpy(&morig,mr,sizeof(morig));
  radii.push_back({mr,morig});
  StoreFloat(mr,0.001f);
}
int __fastcall GetClickedActorHook(int display,int unused,int mx,int my,int getOnActor){
  bool selfCt=false,playerCt=false;
  { Guard guard; selfCt=!getOnActor&&cfg.selfClickThru; playerCt=!getOnActor&&cfg.playerClickThru; }
  std::vector<std::pair<void*,float>> radii;
  void* self=Global(addresses::LocalPlayer);
  if(selfCt&&self)ZealMinimizeRadius(self,radii);
  if(playerCt){
    void* ent=Global(SpawnManager);
    std::unordered_set<void*> seen;
    while(ent&&seen.size()<4096&&seen.insert(ent).second){
      BYTE magic=0,type=255;void* next=nullptr;
      if(!Read(ent,0,magic)||magic!=0x03)break;
      Read(ent,0xa8,type);
      if(ent!=self&&type==0)ZealMinimizeRadius(ent,radii);
      if(!Read(ent,0x7c,next))break;
      ent=next;
    }
  }
  const int rval=originalGetClickedActor?originalGetClickedActor(display,unused,mx,my,getOnActor):0;
  for(auto& [ptr,orig]:radii)StoreFloat(ptr,orig);
  return rval;
}
void ZealDoConsider(void* entity){
  using DoConsiderFn=void(__cdecl*)(void*,const char*);
  static DoConsiderFn fn=nullptr;static bool tried=false;
  if(!tried){tried=true;fn=reinterpret_cast<DoConsiderFn>(VA(0x4f6364,5));}
  if(fn)fn(entity," ");
}
using LeftClickedFn=void(__fastcall*)(int,int,void*);
LeftClickedFn originalLeftClicked=nullptr;
void __fastcall LeftClickedHook(int game,int unused,void* player){
  if(originalLeftClicked)originalLeftClicked(game,unused,player);
  bool enabled=false;
  { Guard guard; enabled=cfg.leftClickCon; }
  if(!enabled||!InGame())return;
  const auto* state=GetClientState();
  void* target=state?state->GetTarget():nullptr;
  void* self=Global(addresses::LocalPlayer);
  if(!target||target==self)return;
  BYTE type=255;
  if(Read(target,0xa8,type)&&type==1)ZealDoConsider(target);
}
using MountEQPlayerFn=void(__fastcall*)(void*,int,void*);
MountEQPlayerFn originalMountEQPlayer=nullptr;
void __fastcall MountEQPlayerHook(void* thisPtr,int unused,void* horse){
  if(originalMountEQPlayer)originalMountEQPlayer(thisPtr,unused,horse);
  void* self=Global(addresses::LocalPlayer);
  void* ai=nullptr;if(!self||!Read(self,0x84,ai)||!ai)return;
  void* mount=nullptr;Read(ai,0x194,mount);
  if(self!=thisPtr||horse!=mount)return;
  bool dampen=false;
  { Guard guard; dampen=cfg.dampenLev; }
  ZealSetMountLev(mount,dampen);
}
// Zeal ui_buff: buff timer tooltips/overlays in the native buff windows,
// spell-gem recast tooltips, and buff-window click-through (vtable swaps).
struct ZealRect{int l=0,t=0,r=0,b=0;};
using ZealCxSetFn=void(__thiscall*)(void*,const char*);
using ZealCxAppendFn=void(__thiscall*)(void*,const char*);
using ZealValidSpellFn=bool(__cdecl*)(int);
using ZealMaxBuffsFn=unsigned char(__thiscall*)(void*);
using ZealGetRectFn=void(__thiscall*)(const void*,ZealRect*); // (unused: rect computed from Location chain below)
using ZealDrawTipFn=void(__thiscall*)(const void*,int,int);
void* ZealCxPtr(void* wnd){void* d=nullptr;if(wnd)Read(wnd,0x64,d);return d;}
std::string ZealCxText(void* wnd){
  void* rep=ZealCxPtr(wnd);if(!rep)return {};
  char buf[256]{};Read(rep,0x10,buf);
  return std::string(buf);
}
bool ZealValidSpell(int sid){
  static ZealValidSpellFn fn=nullptr;static bool tried=false;
  if(!tried){tried=true;fn=reinterpret_cast<ZealValidSpellFn>(VA(0x4d79ea,5));}
  return fn&&fn(sid);
}
int ZealMaxBuffs(void* charInfo){
  using Fn=ZealMaxBuffsFn;static Fn fn=nullptr;static bool tried=false;
  if(!tried){tried=true;fn=reinterpret_cast<Fn>(VA(0x4c4637,5));}
  return fn?int(fn(charInfo)):30;
}
void ZealCxSet(void* cxstr,const char* text){
  static ZealCxSetFn fn=nullptr;static bool tried=false;
  if(!tried){tried=true;fn=reinterpret_cast<ZealCxSetFn>(VA(0x576190,5));}
  if(fn)fn(cxstr,text);
}
void ZealCxAppend(void* cxstr,const char* text){
  static ZealCxAppendFn fn=nullptr;static bool tried=false;
  if(!tried){tried=true;fn=reinterpret_cast<ZealCxAppendFn>(VA(0x577310,5));}
  if(fn)fn(cxstr,text);
}
ZealRect ZealGetScreenRect(const void* wnd){
  // Client GetScreenRect via explicit MSVC hidden-return-pointer ABI
  // (the E9-aware detour fix removed the actual crash cause; calling
  // the client function keeps rects exact vs. manual Location chains).
  static ZealGetRectFn fn=nullptr;static bool tried=false;
  if(!tried){tried=true;fn=reinterpret_cast<ZealGetRectFn>(VA(0x5751c0,5));}
  ZealRect r{};
  if(fn&&wnd)fn(wnd,&r);
  if(r.r<=r.l||r.b<=r.t||r.l<-4096||r.t<-4096||r.r>16384||r.b>16384)return ZealRect{};
  return r;
}
void ZealDrawTooltipAtPoint(const void* wnd,int x,int y){
  static ZealDrawTipFn fn=nullptr;static bool tried=false;
  if(!tried){tried=true;fn=reinterpret_cast<ZealDrawTipFn>(VA(0x574800,5));}
  if(fn)fn(wnd,x,y);
}
std::string ZealShortTickTime(int ticks){
  // Gusto exact-time format (mm:ss / h:mm) instead of Zeal's single-unit
  // short form, per user request; same call sites (tooltip + overlay).
  return hud::FormatBuffDuration(ticks);
}
bool ZealBuffSlotInfo(void* charInfo,int slot,int& ticksOut){
  const std::size_t base=slot<15?0x264+std::size_t(slot)*0xA:0xDF2+std::size_t(slot-15)*0xA;
  BYTE bt=0;std::uint16_t sid=0,ticks=0;
  if(!Read(charInfo,base,bt)||!bt)return false;
  if(!Read(charInfo,base+4,sid)||!ZealValidSpell(sid))return false;
  if(!Read(charInfo,base+6,ticks)||!ticks)return false;
  ticksOut=ticks;return true;
}
void* ZealBuffWindowNormal(){
  void* w=nullptr;const auto a=VA(0x63d638,sizeof(void*));
  if(a)Read(reinterpret_cast<void*>(a),0,w);
  return w;
}
using BuffHookFn=int(__fastcall*)(void*,void*);
BuffHookFn originalBuffRefresh=nullptr,originalBuffPostDraw=nullptr,originalCastPostDraw=nullptr;
int __fastcall BuffRefreshHook(void* self,void* unused){
  const int result=originalBuffRefresh?originalBuffRefresh(self,unused):0;
  bool on=false;{Guard guard;on=cfg.buffTimers;}
  if(!on||!InGame())return result;
  void* ci=Global(LocalPC);if(!ci)return result;
  const int maxBuffs=ZealMaxBuffs(ci);
  const int start=self==ZealBuffWindowNormal()?0:15;
  for(int i=0;i<15;++i){
    const int slot=i+start;
    if(slot>=maxBuffs)break;
    int ticks=0;if(!ZealBuffSlotInfo(ci,slot,ticks))continue;
    void* btn=nullptr;if(!Read(self,0x17C+std::size_t(i)*4,btn)||!btn)continue;
    if(!ZealCxPtr(btn))continue;
    { // Idempotent append: strip any previous " <n>[hms]" suffix first so
      // repeated refreshes do not accumulate garbled duplicate times.
      std::string base=ZealCxText(btn);
      for(int k=0;k<4;++k){
        const auto pos=base.rfind(' ');
        if(pos==std::string::npos||pos+1>=base.size())break;
        const std::string tail=base.substr(pos+1);
        bool digits=!tail.empty();
        for(char c:tail)if(!std::isdigit(static_cast<unsigned char>(c))&&c!=':'&&c!='h'&&c!='m'&&c!='s')digits=false;
        if(!digits||tail.size()<2)break;
        if(!digits)break;
        base=base.substr(0,pos);
      }
      ZealCxSet(static_cast<BYTE*>(btn)+0x64,(base+" "+ZealShortTickTime(ticks)).c_str());
    }
  }
  return result;
}
int __fastcall BuffPostDrawHook(void* self,void* unused){
  const int result=originalBuffPostDraw?originalBuffPostDraw(self,unused):0;
  bool on=false;{Guard guard;on=cfg.buffTimers;}
  if(!on||!InGame())return result;
  void* ci=Global(LocalPC);if(!ci)return result;
  const int maxBuffs=ZealMaxBuffs(ci);
  const int start=self==ZealBuffWindowNormal()?0:15;
  for(int i=0;i<15;++i){
    const int slot=i+start;
    if(slot>=maxBuffs)break;
    int ticks=0;if(!ZealBuffSlotInfo(ci,slot,ticks))continue;
    void* btn=nullptr;if(!Read(self,0x17C+std::size_t(i)*4,btn)||!btn)continue;
    if(!ZealCxPtr(btn))continue;
    const std::string orig=ZealCxText(btn);
    void* tip=static_cast<BYTE*>(btn)+0x64;
    ZealCxSet(tip,ZealShortTickTime(ticks).c_str());
    const ZealRect rect=ZealGetScreenRect(btn);
    if(rect.r>rect.l)ZealDrawTooltipAtPoint(btn,rect.l,rect.t);
    ZealCxSet(tip,orig.c_str());
  }
  return result;
}
int __fastcall CastPostDrawHook(void* self,void* unused){
  const int result=originalCastPostDraw?originalCastPostDraw(self,unused):0;
  bool on=false,leftAlign=false;
  {Guard guard;on=cfg.recastTimers;leftAlign=cfg.recastLeftAlign;}
  if(!on||!InGame())return result;
  void* mgr=nullptr;const auto ma=VA(0x809db4,sizeof(void*));
  if(ma)Read(reinterpret_cast<void*>(ma),0,mgr);
  BYTE alt=0;if(mgr)Read(mgr,0x57,alt);
  if(alt)return result; // Zeal: skip while alt tooltip key pressed
  void* selfEnt=Global(addresses::LocalPlayer);
  void* ai=nullptr;void* ci=Global(LocalPC);
  void* disp=Global(addresses::Display);
  if(!selfEnt||!Read(selfEnt,0x84,ai)||!ai||!ci||!disp)return result;
  unsigned gameTime=0;Read(disp,0xC8,gameTime);
  for(int i=0;i<8;++i){
    std::int16_t spellId=0;
    if(!Read(ci,0xB32+i*2,spellId)||!ZealValidSpell(spellId))continue;
    std::uint16_t casting=0;Read(ai,0x27C,casting);
    if(casting==std::uint16_t(spellId))continue;
    unsigned timeout=0;Read(ai,0xD8+i*4,timeout);
    if(timeout<=gameTime)continue;
    const int timeLeft=int(timeout-gameTime);
    const int secs=(timeLeft+500)/1000;
    if(secs<=0)continue;
    const std::string timeText=secs>11?ZealShortTickTime((secs+5)/6):std::to_string(secs)+"s";
    void* gem=nullptr;if(!Read(self,0x13C+std::size_t(i)*4,gem)||!gem)continue;
    if(!ZealCxPtr(gem))continue;
    const std::string orig=ZealCxText(gem);
    void* tip=static_cast<BYTE*>(gem)+0x64;
    ZealCxSet(tip,timeText.c_str());
    const ZealRect rect=ZealGetScreenRect(gem);
    if(rect.r>rect.l)ZealDrawTooltipAtPoint(gem,(leftAlign?rect.l:rect.r)+2,rect.t+2);
    ZealCxSet(tip,orig.c_str());
  }
  return result;
}
using BuffClickFn=int(__fastcall*)(void*,int,std::int32_t,std::int32_t,std::uint32_t);
BuffClickFn originalBuffDown=nullptr,originalBuffUp=nullptr;
bool ZealBuffClickThru(void* wnd){
  BYTE locked=0;if(!wnd||!Read(wnd,0x12,locked)||!locked)return false;
  Guard guard;return cfg.buffClickThru;
}
int __fastcall BuffDownHook(void* wnd,int unused,std::int32_t x,std::int32_t y,std::uint32_t u3){
  if(ZealBuffClickThru(wnd))return -100;
  return originalBuffDown?originalBuffDown(wnd,unused,x,y,u3):0;
}
int __fastcall BuffUpHook(void* wnd,int unused,std::int32_t x,std::int32_t y,std::uint32_t u3){
  if(ZealBuffClickThru(wnd))return -100;
  return originalBuffUp?originalBuffUp(wnd,unused,x,y,u3):0;
}
using BuffHitTestFn=int(__fastcall*)(void*,int,std::int32_t,std::int32_t,std::uint32_t*);
BuffHitTestFn originalBuffHitTest=nullptr;
int __fastcall BuffHitTestHook(void* wnd,int unused,std::int32_t x,std::int32_t y,std::uint32_t* hitcode){
  bool clickThru=ZealBuffClickThru(wnd);
  BYTE ctrl=0;
  void* mgr=nullptr;const auto ma=VA(0x809db4,sizeof(void*));
  if(ma)Read(reinterpret_cast<void*>(ma),0,mgr);
  if(mgr)Read(mgr,0x56,ctrl);
  const BYTE disable=(clickThru&&!ctrl)?1:0;
  SIZE_T w=0;WriteProcessMemory(GetCurrentProcess(),static_cast<BYTE*>(wnd)+0x14,&disable,1,&w); // DisableRightClick
  return originalBuffHitTest?originalBuffHitTest(wnd,unused,x,y,hitcode):0;
}
bool SwapZealVTableSlot(std::uintptr_t va,void* ours,void** origOut){
  const auto a=VA(va,sizeof(void*));if(!a)return false;
  void* orig=nullptr;if(!Read(reinterpret_cast<void*>(a),0,orig))return false;
  DWORD old=0;
  if(!VirtualProtect(reinterpret_cast<void*>(a),sizeof(void*),PAGE_READWRITE,&old))return false;
  *reinterpret_cast<void**>(a)=ours;
  DWORD ignored=0;VirtualProtect(reinterpret_cast<void*>(a),sizeof(void*),old,&ignored);
  if(origOut)*origOut=orig;
  return true;
}
// Zeal chat.cpp native EditWnd input: tab completion (tell targets +
// commands), caret/home/end/link-aware movement, clipboard cut/copy/paste.
using EditWndKeyFn=int(__fastcall*)(void*,int,unsigned int,int,char);
EditWndKeyFn originalEditWndKey=nullptr;
struct ZealCxStrView{void* data=nullptr;};
void* ZealEditRep(void* edit){void* r=nullptr;if(edit)Read(edit,0x110,r);return r;}
std::string ZealEditText(void* edit){
  void* rep=ZealEditRep(edit);if(!rep)return {};
  char buf[1024]{};Read(rep,0x10,buf);return std::string(buf);
}
int ZealEditInputLength(void* edit){
  void* rep=ZealEditRep(edit);if(!rep)return 0;
  unsigned len=0;Read(rep,0x08,len);
  unsigned links=0;Read(edit,0x204,links);
  return int(len)-int(links)*9;
}
unsigned ZealEditCaret(void* edit,std::size_t off){unsigned v=0;if(edit)Read(edit,off,v);return v;}
void ZealEditSetCaret(void* edit,std::size_t off,unsigned v){
  SIZE_T w=0;WriteProcessMemory(GetCurrentProcess(),static_cast<BYTE*>(edit)+off,&v,4,&w);
}
bool ZealKeyMod(int off){int v=0;const auto a=VA(0x799738,4);return a&&Read(reinterpret_cast<void*>(a+off),0,v)&&v!=0;} // KeyMods Shift+0 Ctrl+4 Alt+8
void ZealCxAssure(void* cxstr,int len,int enc){
  using Fn=void(__thiscall*)(void*,int,int);
  static Fn fn=nullptr;static bool tried=false;
  if(!tried){tried=true;fn=reinterpret_cast<Fn>(VA(0x575a60,5));}
  if(fn)fn(cxstr,len,enc);
}
void ZealCxSetText(void* cxstr,const char* text){ZealCxSet(cxstr,text);}
void ZealEditSetText(void* edit,const std::string& text){
  ZealCxSetText(static_cast<BYTE*>(edit)+0x110,text.c_str());
  const unsigned len=unsigned(text.size());
  ZealEditSetCaret(edit,0x100,len);ZealEditSetCaret(edit,0x104,len);
}
void ZealEditReplaceSelection(void* edit,const char* text,bool filter){
  using CtorFn=void(__thiscall*)(ZealCxStrView*,const char*);
  using ReplaceFn=void(__thiscall*)(const void*,ZealCxStrView,int);
  static CtorFn ctor=nullptr;static ReplaceFn replace=nullptr;static bool tried=false;
  if(!tried){tried=true;ctor=reinterpret_cast<CtorFn>(VA(0x575f30,5));replace=reinterpret_cast<ReplaceFn>(VA(0x5a3f00,5));}
  if(!ctor||!replace)return;
  ZealCxStrView tmp{};ctor(&tmp,text);
  replace(edit,tmp,filter?1:0);
}
enum class ZealCaretDir{none,left,right};
void ZealMoveCaret(void* edit,ZealCaretDir dir){
  static ZealCaretDir highlightDir=dir;
  const bool shift=ZealKeyMod(0);
  if(shift&&ZealEditCaret(edit,0x104)==ZealEditCaret(edit,0x100))
    highlightDir=dir;
  else if(!shift)
    highlightDir=ZealCaretDir::none;
  std::size_t caretOff=0x104; // Caret_End
  int moveIndex=0;
  if(dir==ZealCaretDir::left){
    caretOff=0x100;
    if(highlightDir==ZealCaretDir::right&&shift)caretOff=0x104;
    moveIndex=int(ZealEditCaret(edit,caretOff))-1;
    if(moveIndex<0)moveIndex=0;
  }else{
    caretOff=0x104;
    if(highlightDir==ZealCaretDir::left&&shift)caretOff=0x100;
    moveIndex=int(ZealEditCaret(edit,caretOff))+1;
    const int len=ZealEditInputLength(edit);
    if(moveIndex>len)moveIndex=len;
  }
  unsigned links=0;Read(edit,0x204,links);
  for(unsigned i=0;i<links&&i<10;++i){
    unsigned ls=0,le=0;Read(edit,0x114+i*4,ls);Read(edit,0x13C+i*4,le);
    if((dir==ZealCaretDir::left&&int(le)-1==moveIndex)||
       (dir==ZealCaretDir::right&&int(ls)+1==moveIndex)){
      moveIndex=dir==ZealCaretDir::left?int(ls):int(le);
      break;
    }
  }
  ZealEditSetCaret(edit,caretOff,unsigned(moveIndex));
  if(dir==ZealCaretDir::left){
    if(!shift)ZealEditSetCaret(edit,0x104,unsigned(moveIndex));
  }else{
    if(!shift)ZealEditSetCaret(edit,0x100,unsigned(moveIndex));
  }
}
std::string ZealReadClipboard(){
  std::string text;
  if(OpenClipboard(nullptr)){
    HANDLE hData=GetClipboardData(CF_TEXT);
    if(hData){
      char* psz=static_cast<char*>(GlobalLock(hData));
      if(psz){text=psz;GlobalUnlock(hData);}
    }
    CloseClipboard();
  }
  return text;
}
void ZealSetClipboard(const std::string& text){
  if(OpenClipboard(nullptr)){
    EmptyClipboard();
    HGLOBAL mem=GlobalAlloc(GMEM_MOVEABLE,text.length()+1);
    if(mem){
      char* buffer=static_cast<char*>(GlobalLock(mem));
      if(buffer){
        std::memcpy(buffer,text.c_str(),text.length());
        buffer[text.length()]='\0';
        GlobalUnlock(mem);
        SetClipboardData(CF_TEXT,mem);
      }
    }
    CloseClipboard();
  }
}
bool ZealStartsWithCi(const std::string& s,const std::string& prefix){
  if(s.size()<prefix.size())return false;
  for(std::size_t i=0;i<prefix.size();++i)
    if(std::tolower(static_cast<unsigned char>(s[i]))!=std::tolower(static_cast<unsigned char>(prefix[i])))return false;
  return true;
}
std::vector<std::string> ZealTellListMatches(const std::string& start){
  std::vector<std::string> result;
  const auto base=VA(0x7ce45c,31*64);
  if(!base)return result;
  for(int i=0;i<31;++i){
    char buf[64]{};
    if(!Read(reinterpret_cast<void*>(base+std::size_t(i)*64),0,buf))break;
    if(!buf[0])break;
    std::string name(buf);
    if(start.empty()||ZealStartsWithCi(name,start))result.push_back(name);
  }
  return result;
}
std::vector<std::string> ZealAllTellMatches(const std::string& start){
  auto matches=ZealTellListMatches(start);
  if(const std::uintptr_t raid=VA(0x7914d0,0x3ad0)){
    int count=0;Read(reinterpret_cast<void*>(raid),0x3acc,count);
    count=std::clamp(count,0,72);
    for(int i=0;i<count;++i){
      char buf[64]{};Read(reinterpret_cast<void*>(raid),0x48+std::size_t(i)*0xD0,buf);
      std::string name(buf);
      if(!name.empty()&&ZealStartsWithCi(name,start)&&
         std::find(matches.begin(),matches.end(),name)==matches.end())
        matches.push_back(name);
    }
  }
  std::string selfName;
  for(const auto& e:hudSpawns)if(e.id==localId){selfName=e.name;break;}
  for(const auto& e:hudSpawns){
    if(e.type!=0||e.id==localId)continue;
    std::string name(e.name);
    if((start.empty()||ZealStartsWithCi(name,start))&&
       std::find(matches.begin(),matches.end(),name)==matches.end())
      matches.push_back(name);
  }
  if(!selfName.empty())std::erase(matches,selfName);
  return matches;
}
std::vector<std::string> ZealCommandMatches(const std::string& prefix){
  std::vector<std::string> result;
  const auto base=VA(0x609af8,0x116*20);
  if(base){
    for(int i=0;i<0x116;++i){
      const auto entry=base+std::size_t(i)*20;
      const char* loc=nullptr;const char* nm=nullptr;
      Read(reinterpret_cast<void*>(entry),4,nm);
      Read(reinterpret_cast<void*>(entry),8,loc);
      auto readStr=[](const char* p){std::string s;if(p){char b[64]{};SIZE_T got=0;ReadProcessMemory(GetCurrentProcess(),p,b,sizeof(b)-1,&got);s=b;}return s;};
      const std::string localized=readStr(loc),name=readStr(nm);
      if(!localized.empty()&&ZealStartsWithCi(localized,prefix))result.push_back(localized);
      if(!name.empty()&&ZealStartsWithCi(name,prefix)&&(localized.empty()||name!=localized))result.push_back(name);
    }
  }
  static const char* kGustoCommands[]={"/gusto","/assistbar","/raidbars","/targetring","/timestamp","/triggers","/abbreviatedchat","/classchatcolors","/ct","/tag","/pipe","/pipedelay","/pipeverbose","/pipespells","/pipeconsider","/camera","/map","/minimap","/fcd","/drag","/sit","/autoaaswitch","/buffpos","/helptarget","/resetexp","/targetprevious","/tellconsent","/replyconsent","/consentclerics","/consentmonks","/consentrogues","/melody","/mel","/stopsong","/ctjoin","/spelleffects","/spellfx","/autofire","/af","/bandolier","/band","/bd","/singleclick","/sortgroup","/sg","/timer","/zealinput","/autoconsent","/classicclasses","/autoraidinvite","/optchat","/raidmove","/raidpromote","/raidmoves","/cc","/ari","/rm","/rp","/outputfile","/output","/out","#export","/export"};
  for(const char* c:kGustoCommands)
    if(ZealStartsWithCi(c,prefix)&&std::find(result.begin(),result.end(),c)==result.end())result.push_back(c);
  return result;
}
std::string ZealCommonPrefix(const std::vector<std::string>& strs){
  if(strs.empty())return {};
  std::string prefix=strs[0];
  for(std::size_t i=1;i<strs.size();++i){
    while(!ZealStartsWithCi(strs[i],prefix)){
      if(prefix.empty())return {};
      prefix.pop_back();
    }
  }
  return prefix;
}
bool ZealTellTabCompletion(void* edit,int modifier,std::vector<std::string>& matches){
  if(!matches.empty()&&matches.front().starts_with("/"))return false;
  const std::string text=ZealEditText(edit);
  static const char* prefixes[]={"/tell","/t","/consent"};
  for(const char* prefix:prefixes){
    const std::string withSpace=std::string(prefix)+" ";
    if(text!=prefix&&!text.starts_with(withSpace))continue;
    if(matches.empty()){
      std::string target;
      if(text.starts_with(withSpace)&&text.size()>withSpace.size()&&text.find(' ',withSpace.size())==std::string::npos)
        target=text.substr(withSpace.size());
      if(!target.empty()){
        matches=ZealAllTellMatches(target);
        if(matches.size()>1){
          InjectLocalChatLine("Possible matches:",273);
          for(const auto& m:matches)InjectLocalChatLine(("  "+m).c_str(),273);
        }else if(matches.empty())
          InjectLocalChatLine(("No matching targets found for "+target).c_str(),273);
      }
      if(matches.empty()){
        matches=ZealTellListMatches("");
      }else{
        for(const auto& name:ZealTellListMatches(""))
          if(std::find(matches.begin(),matches.end(),name)==matches.end())matches.push_back(name);
      }
      if(matches.size()>1&&!matches.empty()){
        // Zeal rotates when the fragment already equals the first match.
        std::string frag;
        if(text.starts_with(withSpace)&&text.size()>withSpace.size())frag=text.substr(withSpace.size());
        if(frag==matches.front())std::rotate(matches.begin(),matches.begin()+1,matches.end());
      }
    }else if(matches.size()>1){
      if(modifier==0)std::rotate(matches.begin(),matches.begin()+1,matches.end());
      else std::rotate(matches.rbegin(),matches.rbegin()+1,matches.rend());
    }
    if(matches.empty()){
      InjectLocalChatLine("Tab cycle list empty",273);
    }else{
      const char* endSpace=std::strcmp(prefix,"/consent")? " ":"";
      ZealEditSetText(edit,withSpace+matches.front()+endSpace);
    }
    return true;
  }
  return false;
}
bool ZealCommandTabCompletion(void* edit,int modifier,std::vector<std::string>& matches){
  const std::string text=ZealEditText(edit);
  if(text.size()<2||text[0]!='/'||text.find(' ')!=std::string::npos)return false;
  std::string prefix;
  if(matches.empty()){
    matches=ZealCommandMatches(text);
    if(matches.size()>1){
      InjectLocalChatLine("Possible matches:",273);
      for(const auto& m:matches)InjectLocalChatLine(("  "+m).c_str(),273);
      prefix=ZealCommonPrefix(matches);
    }
  }else if(matches.size()>1&&text==matches.front()){
    if(modifier==0)std::rotate(matches.begin(),matches.begin()+1,matches.end());
    else std::rotate(matches.rbegin(),matches.rbegin()+1,matches.rend());
  }
  if(matches.empty()){
    InjectLocalChatLine("No matches",273);
  }else{
    ZealEditSetText(edit,prefix.empty()?matches.front():prefix);
  }
  return !matches.empty();
}
bool ZealCheckTabCompletion(void* edit,unsigned key,int modifier,char keydown){
  static std::vector<std::string> matches;
  void* rep=ZealEditRep(edit);
  unsigned len=0;if(rep)Read(rep,0x08,len);
  unsigned links=0;if(edit)Read(edit,0x204,links);
  const bool notTab=(key!=0xf||!keydown||(modifier!=0&&modifier!=1));
  if(notTab||!rep||links||len<2){
    if(keydown&&key!=0x2a&&key!=0x36)matches.clear();
    return false;
  }
  if(ZealTellTabCompletion(edit,modifier,matches))return true;
  if(ZealCommandTabCompletion(edit,modifier,matches))return true;
  matches.clear();
  return false;
}
int __fastcall EditWndKeyHook(void* edit,int u,unsigned int key,int modifier,char keydown){
  if(keydown&&key==0x0F&&TellHandleTabKey(key,true,modifier))return 0;
  bool zealOn=false;
  {Guard guard;zealOn=cfg.zealInput;}
  if(!zealOn)return originalEditWndKey?originalEditWndKey(edit,u,key,modifier,keydown):0;
  if(ZealCheckTabCompletion(edit,key,modifier,keydown))return 0;
  if(keydown){
    if(!ZealEditRep(edit))ZealCxAssure(static_cast<BYTE*>(edit)+0x110,32,0);
    switch(key){
      case 0x01: { // escape: focus parent
        void* parent=nullptr;Read(edit,0x1C,parent);
        void* mgr=nullptr;const auto ma=VA(0x809db4,sizeof(void*));
        if(ma)Read(reinterpret_cast<void*>(ma),0,mgr);
        if(mgr&&parent){SIZE_T w=0;WriteProcessMemory(GetCurrentProcess(),static_cast<BYTE*>(mgr)+0x30,&parent,sizeof(parent),&w);}
        return 0;
      }
      case 0xC7: // home
        ZealEditSetCaret(edit,0x100,0);
        if(!ZealKeyMod(0))ZealEditSetCaret(edit,0x104,0);
        return 0;
      case 0xCF: // end
        ZealEditSetCaret(edit,0x104,unsigned(ZealEditInputLength(edit)));
        if(!ZealKeyMod(0))ZealEditSetCaret(edit,0x100,ZealEditCaret(edit,0x104));
        return 0;
      case 0xCB: ZealMoveCaret(edit,ZealCaretDir::left); return 0;
      case 0xCD: ZealMoveCaret(edit,ZealCaretDir::right); return 0;
      default: break;
    }
    if(ZealKeyMod(4)){ // ctrl
      switch(key){
        case 0x2F: { // v paste
          std::string temp=ZealReadClipboard();
          temp.erase(std::remove_if(temp.begin(),temp.end(),[](char c){return c=='\n'||c=='\r';}),temp.end());
          int linksInPaste=int(std::count(temp.begin(),temp.end(),'\x12'));
          if(linksInPaste>0)linksInPaste/=2;
          unsigned links=0;Read(edit,0x204,links);
          if(int(links)+linksInPaste<10){
            ZealCxAssure(static_cast<BYTE*>(edit)+0x110,int(temp.length())+ZealEditInputLength(edit)+1,0);
            ZealEditReplaceSelection(edit,temp.c_str(),false);
          }else{
            InjectLocalChatLine("<c \"#FF0000\">Too many item links to paste</c>",273);
          }
          return 0;
        }
        case 0x1E: // a select all
          ZealEditSetCaret(edit,0x100,0);
          ZealEditSetCaret(edit,0x104,unsigned(ZealEditInputLength(edit)));
          return 0;
        case 0x2D: // x cut
        case 0x2E: { // c copy
          const unsigned cs=ZealEditCaret(edit,0x100),ce=ZealEditCaret(edit,0x104);
          if(ce>cs){
            unsigned links=0;Read(edit,0x204,links);
            int highlightedLinks=0,linksPrior=0;
            for(unsigned i=0;i<links&&i<10;++i){
              unsigned ls=0,le=0;Read(edit,0x114+i*4,ls);Read(edit,0x13C+i*4,le);
              if(int(ls)<int(cs))linksPrior++;
              if(int(le)<=int(ce)&&int(ls)>=int(cs))highlightedLinks++;
            }
            const int start=int(cs)+linksPrior*9;
            const int end=int(ce)+linksPrior*9;
            const std::string full=ZealEditText(edit);
            const int take=std::max(0,end-start+highlightedLinks*9);
            ZealSetClipboard(full.substr(std::size_t(std::max(0,start)),std::size_t(take)));
          }
          if(key==0x2D)ZealEditReplaceSelection(edit,"",false);
          return 0;
        }
        default: break;
      }
    }
  }
  return originalEditWndKey?originalEditWndKey(edit,u,key,modifier,keydown):0;
}
// Zeal labels.cpp GetLabel/GetGauge detours: EQ UI label overrides
// (28/29/80-89/124/125/134), with gauges sharing HudZealGaugeOverride.
using GetLabelFn=bool(__cdecl*)(int,ZealCxStrView*,bool*,unsigned long*);
using GetGaugeFn=int(__cdecl*)(int,ZealCxStrView*);
GetLabelFn originalGetLabel=nullptr;
GetGaugeFn originalGetGauge=nullptr;
void ZealLabelPrint(ZealCxStrView* str,const std::string& text){
  using Fn=int(__cdecl*)(ZealCxStrView*,const char*,...);
  static Fn fn=nullptr;static bool tried=false;
  if(!tried){tried=true;fn=reinterpret_cast<Fn>(VA(0x578110,5));}
  if(fn)fn(str,"%s",text.c_str());
}
void ZealLabelDefaultEmpty(ZealCxStrView* str,bool* overrideColor,unsigned long* color){
  if(overrideColor)*overrideColor=true;
  if(color)*color=0xffc0c0c0;
  ZealLabelPrint(str,"");
}
void ZealInventoryCounts(int& empty,int& total){
  empty=0;total=0;
  void* ci=Global(LocalPC);if(!ci)return;
  for(int i=0;i<8;++i){
    void* pack=nullptr;Read(ci,0xDD0+i*4,pack);
    if(!pack){empty++;total++;continue;}
    BYTE type=255,cap=0;Read(pack,0xB2,type);Read(pack,0x10D,cap);
    if(type==1){
      total+=cap;
      if(cap<=10)for(int j=0;j<cap;++j){void* item=nullptr;Read(pack,0xE4+j*4,item);if(!item)empty++;}
    }else total++;
  }
}
float ZealTargetDistance2D(){
  const auto* state=GetClientState();
  void* self=state?state->GetLocalPlayer():nullptr;
  void* tgt=state?state->GetTarget():nullptr;
  if(!self||!tgt||self==tgt)return -1;
  float sx=0,sy=0,tx=0,ty=0;
  if(!Read(self,0x48,sx)||!Read(self,0x4c,sy)||!Read(tgt,0x48,tx)||!Read(tgt,0x4c,ty))return -1;
  return std::hypot(tx-sx,ty-sy);
}
bool __cdecl GetLabelHook(int type,ZealCxStrView* str,bool* overrideColor,unsigned long* color){
  auto noOverride=[&](){if(overrideColor)*overrideColor=false;};
  switch(type){
    case 28: {
      const auto* state=GetClientState();
      void* tgt=state?state->GetTarget():nullptr;
      if(str&&tgt){
        bool showId=false,showDist=false;
        {const auto po=GetPipeOptions();showId=po.showTargetSpawnId;showDist=po.showTargetDistance;}
        int dist=0;
        if(showDist){const float d=ZealTargetDistance2D();dist=d>=0&&d<250?int(d):0;showDist=dist>0;}
        if(showId||showDist){
          std::uint16_t sid=0;Read(tgt,0x94,sid);
          char nameBuf[64]{};Read(tgt,0x01,nameBuf);
          char buf[256];
          if(showId&&showDist)std::snprintf(buf,sizeof(buf),"%s (%d, %d)",nameBuf,int(sid),dist);
          else if(showId)std::snprintf(buf,sizeof(buf),"%s (%d)",nameBuf,int(sid));
          else std::snprintf(buf,sizeof(buf),"%s (%d)",nameBuf,dist);
          ZealLabelPrint(str,buf);noOverride();return true;
        }
      }
      break;
    }
    case 29: {
      const auto* state=GetClientState();
      void* tgt=state?state->GetTarget():nullptr;
      BYTE tt=255;const bool has=tgt&&Read(tgt,0xa8,tt);
      if(str&&(!has||tt>1)){
        ZealLabelPrint(str,"");noOverride();
        if(const auto a=VA(0x630984,4)){const int zero=0;SIZE_T w=0;WriteProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(a),&zero,4,&w);}
        return true;
      }
      break;
    }
    case 80: {
      int mana=0,maxMana=0;
      if(LocalMana(mana,maxMana))ZealLabelPrint(str,std::to_string(mana)+"/"+std::to_string(maxMana));
      noOverride();return true;
    }
    case 81: {
      char buf[64];std::snprintf(buf,sizeof(buf),"%.0f",double(std::clamp(HudExpPerHour()/330.0*100.0,0.0,999.0)));
      ZealLabelPrint(str,buf);noOverride();return true;
    }
    case 82: {
      const auto* state=GetClientState();
      void* tgt=state?state->GetTarget():nullptr;
      std::uint16_t owner=0;
      if(tgt&&Read(tgt,0x96,owner)&&owner){
        void* ownEnt=Spawn(owner);
        if(ownEnt){char buf[64]{};Read(ownEnt,0x01,buf);ZealLabelPrint(str,buf);noOverride();return true;}
      }
      ZealLabelDefaultEmpty(str,overrideColor,color);return true;
    }
    case 83: case 85: {
      int empty=0,total=0;ZealInventoryCounts(empty,total);
      const int val=type==83?empty:total-empty;
      ZealLabelPrint(str,std::to_string(val));
      if(overrideColor)*overrideColor=true;
      if(color)*color=empty<=0?0xffff0000:empty==1?0xffffff00:0xffc0c0c0;
      return true;
    }
    case 84: {
      int empty=0,total=0;ZealInventoryCounts(empty,total);
      ZealLabelPrint(str,std::to_string(total));noOverride();return true;
    }
    case 86: {
      char buf[64];std::snprintf(buf,sizeof(buf),"%.0f",double(HudAaExpPerHourPct()));
      ZealLabelPrint(str,buf);noOverride();return true;
    }
    case 87: {
      const float d=ZealTargetDistance2D();
      if(d<0||d>=250){ZealLabelDefaultEmpty(str,overrideColor,color);return true;}
      char buf[64];std::snprintf(buf,sizeof(buf),"%.0f",double(d));
      ZealLabelPrint(str,buf);noOverride();return true;
    }
    case 88: case 89: {
      const auto* state=GetClientState();
      void* tgt=state?state->GetTarget():nullptr;
      BYTE tt=255;unsigned anon=0;
      const bool has=tgt&&Read(tgt,0xa8,tt);
      if(has&&tt==0)Read(tgt,0x114,anon);
      if(!has||tt>1||(tt==0&&anon!=0)){ZealLabelDefaultEmpty(str,overrideColor,color);return true;}
      if(type==88){
        BYTE lvl=0;Read(tgt,0xAD,lvl);
        ZealLabelPrint(str,std::to_string(int(lvl)));
      }else{
        BYTE cls=0;Read(tgt,0xA9,cls);
        int c=cls;if(c>16&&c<32)c-=16;
        ZealLabelPrint(str,hud::ClassShortName(c));
      }
      noOverride();return true;
    }
    case 124: {
      int mana=0,maxMana=0;
      if(LocalMana(mana,maxMana))ZealLabelPrint(str,std::to_string(mana));
      noOverride();return true;
    }
    case 125: {
      int mana=0,maxMana=0;
      if(LocalMana(mana,maxMana))ZealLabelPrint(str,std::to_string(maxMana));
      noOverride();return true;
    }
    case 134: {
      void* controlled=Global(addresses::ControlledPlayer);
      void* actor=nullptr;
      if(controlled&&Read(controlled,0x84,actor)&&actor){
        void* rider=nullptr;Read(actor,0x198,rider);
        std::uint16_t race=0;Read(controlled,0xAA,race);
        if(rider&&race==216){void* rai=nullptr;if(Read(rider,0x84,rai)&&rai)actor=rai;}
        std::uint16_t sid=0;Read(actor,0x27C,sid);
        if(sid==0xFFFF)sid=0;
        if(sid>0&&sid<4000){
          void* mgr=nullptr;const auto ma=VA(0x805cb0,sizeof(void*));
          if(ma)Read(reinterpret_cast<void*>(ma),0,mgr);
          void* spell=nullptr;
          if(mgr&&Read(mgr,std::size_t(sid)*sizeof(void*),spell)&&spell){
            const char* namePtr=nullptr;Read(spell,0xD0,namePtr);
            if(namePtr){char buf[128]{};SIZE_T got=0;ReadProcessMemory(GetCurrentProcess(),namePtr,buf,sizeof(buf)-1,&got);ZealLabelPrint(str,buf);noOverride();}
          }
        }
      }
      return true;
    }
    default: break;
  }
  return originalGetLabel?originalGetLabel(type,str,overrideColor,color):false;
}
int __cdecl GetGaugeHook(int type,ZealCxStrView* str){
  int value=0;std::string text;
  if(HudZealGaugeOverride(type,value,text)){
    if(type==24||type==25||(type>=26&&type<=34))ZealLabelPrint(str,text);
    return value;
  }
  return originalGetGauge?originalGetGauge(type,str):0;
}
// Zeal patches.cpp: client byte patches + zone-info retry, corpse-type
// fix, CanIBreathe guard, hand-to-hand delay call patch.
int ZealHandToHandDelayMs(){
  void* ci=Global(LocalPC);if(!ci)return 3500;
  static const BYTE kMnkHumH[]={99,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,34,34,34,34,33,33,33,33,32,32,32,32,31,31,31,31,30,30,30,30,29,29,29,29,28,28,28,28,27,27,27,27,26,24,22};
  static const BYTE kMnkIksH[]={99,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,34,34,34,34,34,34,33,33,33,33,33,33,32,32,32,32,32,32,31,31,31,31,31,31,30,30,30,30,30,30,29,25,23};
  static const BYTE kBstH[]={99,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,34,34,34,34,34,33,33,33,33,33,32,32,32,32,32,31,31,31,31,31,30,30,30,30,30,29,29,29,29,29,28,28,28,28,28};
  std::uint16_t lvl16=0,race16=0;BYTE clsB=0;
  Read(ci,0x90,lvl16);Read(ci,0x8A,race16);Read(ci,0x8C,clsB);
  const int level=lvl16;int h2h=35;
  if(clsB==7){
    void* hands=nullptr;Read(ci,0xD7C+11*4,hands);
    std::uint16_t wid=0;if(hands)Read(hands,0xB4,wid);
    if(hands&&wid==10652&&level>50)h2h=16;
    else if(level>62)h2h=race16==128?21:20;
    else if(level>=0)h2h=race16==128?kMnkIksH[level]:kMnkHumH[level];
  }else if(clsB==15){
    if(level>63)h2h=27;else if(level>=0)h2h=kBstH[level];
  }
  return h2h*100;
}
using GetZoneInfoFn=void(__fastcall*)(int*,int,char*);
GetZoneInfoFn originalGetZoneInfo=nullptr;
void __fastcall GetZoneInfoHook(int* t,int unused,char* p1){
  int* backup=t;
  if(originalGetZoneInfo)originalGetZoneInfo(t,unused,p1);
  int retries=0;
  while(!t){
    if(++retries>=15){MessageBoxA(nullptr,"Zeal attempted to retry GetZoneInfoFromNetwork but has failed","Crash",0);break;}
    Sleep(100);t=backup;
    if(originalGetZoneInfo)originalGetZoneInfo(t,unused,p1);
  }
}
using ProcessDeathFn=void(__fastcall*)(unsigned int,unsigned int,void*);
ProcessDeathFn originalProcessDeath=nullptr;
void __fastcall ProcessDeathHook(unsigned int ecx_,unsigned int edx_,void* death){
  std::uint16_t spawnId=0;if(death)std::memcpy(&spawnId,death,2);
  void* ent=Spawn(spawnId);
  BYTE type=255;const bool playerDeath=ent&&Read(ent,0xa8,type)&&type==0;
  if(originalProcessDeath)originalProcessDeath(ecx_,edx_,death);
  if(playerDeath&&ent){
    BYTE now=255;
    if(Read(ent,0xa8,now)&&now==2){const BYTE v=3;SIZE_T w=0;WriteProcessMemory(GetCurrentProcess(),static_cast<BYTE*>(ent)+0xa8,&v,1,&w);}
  }
}
using CanIBreatheFn=int(__fastcall*)(void*,unsigned int);
CanIBreatheFn originalCanIBreathe=nullptr;
int __fastcall CanIBreatheHook(void* charInfo,unsigned int unused){
  if(!charInfo)return 1;
  void* spawnInfo=nullptr;Read(charInfo,0xD74,spawnInfo);
  if(!spawnInfo){
    const unsigned zero=0;SIZE_T w=0;
    WriteProcessMemory(GetCurrentProcess(),static_cast<BYTE*>(charInfo)+0xD04,&zero,4,&w); // IsSwimmingUnderwater
    return 1;
  }
  return originalCanIBreathe?originalCanIBreathe(charInfo,unused):1;
}
void ZealApplyClientPatches(){
  std::vector<CodePatch> patches;
  auto add=[&](std::uintptr_t va,std::vector<BYTE> exp,std::vector<BYTE> rep){
    patches.push_back(CodePatch{va,std::move(exp),std::move(rep)});
  };
  add(0x548822,{0x08},{0x0F}); // social editor name limit 8->15
  add(0x42d14d,{0x33,0xC0},{0xEB,0x1A}); // pet sit shortcut crash fix
  if(cfg.brownSkeletons)add(0x49f297,{0x75},{0xEB});
  add(0x4c1d99,{0x0D},{0x2D}); // martial itemtype 0xd -> patched 0x2d
  {
    std::vector<BYTE> rep(10,0x90);rep[0]=0xE8;
    const std::int32_t rel=std::int32_t(reinterpret_cast<std::uintptr_t>(&ZealHandToHandDelayMs)-(0x4c1dad+5));
    std::memcpy(&rep[1],&rel,4);
    add(0x4c1dad,{0x8b,0x04,0x85,0xec,0x7a,0x7f,0x00,0x8b,0x40,0x04},rep);
  }
  add(0x4c3f93,{0x66,0x01,0xbe,0x9a,0,0,0},std::vector<BYTE>(7,0x90)); // client mana ticking off
  add(0x4c7642,{0x66,0x01,0x87,0x9a,0,0,0},std::vector<BYTE>(7,0x90));
  add(0x4c28b5,{0x55,0x50,0x8b,0xce,0xe8,0x10,0x65,0xff,0xff},std::vector<BYTE>(9,0x90)); // client hp ticking off
  add(0x4c28ef,{0x0F,0x89},{0x90,0xE9});
  add(0x4c298b,{0x55,0x57},{0x90,0x90});
  add(0x4c2991,{0xE8,0x38,0x64,0xFF,0xFF},std::vector<BYTE>(5,0x90));
  add(0x4c2bb4,{0x55,0x57,0x8b,0xce,0xe8,0x11,0x62,0xff,0xff},std::vector<BYTE>(9,0x90));
  add(0x40f07a,{0x01},{0x00}); // char select rotation default off
  add(0x40f07d,{0x74},{0xEB});
  {
    BYTE cur[27]{};bool have=false;
    if(const auto a=VA(0x5ff96c,sizeof(cur)))have=Read(reinterpret_cast<void*>(a),0,cur);
    if(have){
      std::vector<BYTE> rep={'P','a','t','c','h','i','n','g','_','r','a','n','d','o','m','_','Z','e','a','l','_','c','r','a','s','h',0};
      add(0x5ff96c,std::vector<BYTE>(cur,cur+sizeof(cur)),rep);
    }
  }
  add(0x4a14cf,{0x75},{0xEB}); // skip XML-compat warning jump
  add(0x59e112,{0x86},{0x82}); // tooltip hover: JBE->JB so timeout -1 never reached
  { // hover timeout immediate (Zeal synchronize_hover_timeout)
    std::vector<BYTE> rep(4);const std::int32_t v=cfg.tooltipTimeout;std::memcpy(rep.data(),&v,4);
    add(0x59e10d,{0xF4,0x01,0x00,0x00},rep);
  }
  if(cfg.tooltipAllContainers){
    add(0x416d1d,{0x74,0x74},{0x90,0x90});
    add(0x416d22,{0x74,0x6f},{0x90,0x90});
  }
  ApplyCodePatches(game,token,patches);
}
// Zeal PlayerMovement: autostand, spellbook close-on-move, slow-turn
// patches, enhanced auto-run, auto-follow patches + pitch control.
// (Strafe custom binds await the Zeal binds-system port.)
bool ZealWriteGameBytes(std::uintptr_t va,const BYTE* data,std::size_t len){
  const auto a=VA(va,len);if(!a)return false;
  DWORD old=0;
  if(!VirtualProtect(reinterpret_cast<void*>(a),len,PAGE_EXECUTE_READWRITE,&old))return false;
  std::memcpy(reinterpret_cast<void*>(a),data,len);
  DWORD ign=0;VirtualProtect(reinterpret_cast<void*>(a),len,old,&ign);
  FlushInstructionCache(GetCurrentProcess(),reinterpret_cast<void*>(a),len);
  return true;
}
void ZealChangeStance(void* ent,BYTE stance){
  using Fn=void(__thiscall*)(void*,BYTE);
  static Fn fn=nullptr;static bool tried=false;
  if(!tried){tried=true;fn=reinterpret_cast<Fn>(VA(0x50be3c,5));}
  if(fn&&ent)fn(ent,stance);
}
void* ZealWindowPtr(std::uintptr_t fieldVa){
  void* w=nullptr;const auto a=VA(fieldVa,sizeof(void*));
  if(a)Read(reinterpret_cast<void*>(a),0,w);
  return w;
}
void ZealCloseSpellbook(){
  void* self=Global(addresses::LocalPlayer);
  if(self)ZealChangeStance(self,100); // Stance::Stand
  void* sb=ZealWindowPtr(0x63d64c); // Windows->SpellBook
  if(!sb)return;
  BYTE act=0;Read(sb,0x134,act);
  if(act){
    using Fn=void(__thiscall*)(const void*);
    static Fn fn=nullptr;static bool tried=false;
    if(!tried){tried=true;fn=reinterpret_cast<Fn>(VA(0x43450a,5));}
    if(fn)fn(sb);
  }
}
void ZealSetSlowTurnRightMode(bool slow){
  const auto a=VA(0x53fb60,1);BYTE cur=0;if(a)Read(reinterpret_cast<void*>(a),0,cur);
  if(cur==(slow?4:12))return;
  const BYTE b1=slow?4:8,b2=slow?4:12;
  ZealWriteGameBytes(0x53fb43,&b1,1);ZealWriteGameBytes(0x53fb49,&b1,1);
  ZealWriteGameBytes(0x53fb60,&b2,1);ZealWriteGameBytes(0x53fb66,&b2,1);
}
void ZealSetSlowTurnLeftMode(bool slow){
  const auto a=VA(0x53f758,1);BYTE cur=0;if(a)Read(reinterpret_cast<void*>(a),0,cur);
  if(cur==(slow?4:12))return;
  const BYTE b1=slow?4:8,b2=slow?4:12;
  ZealWriteGameBytes(0x53f73b,&b1,1);ZealWriteGameBytes(0x53f741,&b1,1);
  ZealWriteGameBytes(0x53f758,&b2,1);ZealWriteGameBytes(0x53f75e,&b2,1);
}
float autoFollowModifiedDistance=15.f;
void ZealSyncAutoFollow(bool firstBoot){
  const std::uintptr_t distOperandVa=0x507d92+2;
  const BYTE runOff[3]={0xEB,0x43,0x90},runOn[3]={0xD9,0x45,0xFC};
  const BYTE turnOff[2]={0x90,0x90},turnOn[2]={0x73,0x0E};
  if(cfg.autoFollowEnable){
    autoFollowModifiedDistance=std::clamp(cfg.autoFollowDistance,1.f,50.f);
    const std::uint32_t ptr=std::uint32_t(reinterpret_cast<std::uintptr_t>(&autoFollowModifiedDistance));
    ZealWriteGameBytes(distOperandVa,reinterpret_cast<const BYTE*>(&ptr),4);
    ZealWriteGameBytes(0x507db0,runOff,3);
    ZealWriteGameBytes(0x507cb1,turnOff,2);
  }else if(!firstBoot){
    BYTE def[4]{};const auto a=VA(0x5e44d4,4);
    const std::uint32_t defPtr=std::uint32_t(a?a:0x5e44d4);
    std::memcpy(def,&defPtr,4);
    ZealWriteGameBytes(distOperandVa,def,4);
    ZealWriteGameBytes(0x507db0,runOn,3);
    ZealWriteGameBytes(0x507cb1,turnOn,2);
  }
}
void ZealHandleAutofollow(){
  if(!cfg.autoFollowEnable)return;
  void* self=Global(addresses::LocalPlayer);
  void* controlled=Global(addresses::ControlledPlayer);
  if(!self||self!=controlled)return;
  void* ai=nullptr;if(!Read(self,0x84,ai)||!ai)return;
  void* leader=nullptr;Read(ai,0x2E4,leader);if(!leader)return;
  Point sp{},lp{};
  if(!Read(self,0x48,sp)||!Read(leader,0x48,lp))return;
  float pitch=ZealGetPitch(sp,lp);
  if(pitch<0)pitch*=0.75f;
  static unsigned lastFollowMs=0;
  float coeff=0.1f;
  const unsigned now=AssistGameTime();
  int dt=int(now-lastFollowMs);lastFollowMs=now;
  dt=std::clamp(dt,2,100);
  coeff*=dt/(1000.f/60.f);
  float cur=0;Read(self,0x74,cur);
  const float np=std::clamp(cur+coeff*(pitch-cur),-64.f,64.f);
  StoreFloat(static_cast<BYTE*>(self)+0x74,np);
}
using CastSpellFn=int(__fastcall*)(void*,void*,unsigned char,short,void**,short);
CastSpellFn originalCastSpell=nullptr;
int __fastcall CastSpellHook(void* thisPtr,void* notUsed,unsigned char a1,short a2,void** a3,short a4){
  bool on=false;
  {Guard guard;on=cfg.castAutoStand;}
  if(on){
    void* self=Global(addresses::LocalPlayer);
    if(self){BYTE st=0;if(Read(self,0xb1,st)&&st==110)ZealChangeStance(self,100);}
  }
  return originalCastSpell?originalCastSpell(thisPtr,notUsed,a1,a2,a3,a4):0;
}
void __fastcall CameraHook(void *camera, void *) {
  // With camera enhancements off (and no owned FOV to restore) the hook
  // only needs to call through; skip its per-frame memory reads.
  if (!cfg.camera && !ownedFov) {
    if (originalCamera) originalCamera(camera);
    return;
  }
  void *activeCamera = nullptr;
  const bool active = Read(Global(addresses::Display), 0x118, activeCamera) &&
                      activeCamera == camera;
  if (InGame() && active) {
    Guard guard;
    float fov = 0;
    Point pos{}, angles{};
    int type = 0;
    auto now = GetTickCount64();
    if (Read(camera, 4, fov) && Read(camera, 0xbc, pos) &&
        Read(camera, 0xb0, angles) &&
        Read(reinterpret_cast<void *>(VA(0xd1fd9c)), 0, type) &&
        std::isfinite(fov) && std::isfinite(pos.x) && std::isfinite(pos.y) &&
        std::isfinite(pos.z) && std::isfinite(angles.x) &&
        std::isfinite(angles.y) && std::isfinite(angles.z)) {
      if (camera != lastCamera) {
        lastCamera = camera;
        smoothPos = pos;
        smoothAngles = angles;
        cameraTick = now;
        savedFov = fov;
        ownedFov = false;
      }
      if (cfg.camera) {
        if (!ownedFov)
          savedFov = fov;
        if (fov != cfg.fov)
          StoreFloat(static_cast<BYTE *>(camera) + 4, cfg.fov);
        ownedFov = true;
        float dt = float(now - cameraTick) / 1000;
        float dist =
            std::hypot(std::hypot(pos.x - smoothPos.x, pos.y - smoothPos.y),
                       pos.z - smoothPos.z);
        if (type > 0 && type <= 4 && dist < 200 && now - cameraTick < 500) {
          // Keep the native collision-resolved position. Only smooth orientation;
          // interpolating the position after collision resolution can cross walls.
          angles.x =
              hud::SmoothAngle(smoothAngles.x, angles.x, dt, cfg.smoothing);
          angles.y =
              hud::SmoothAngle(smoothAngles.y, angles.y, dt, cfg.smoothing);
          SIZE_T written;
          WriteProcessMemory(GetCurrentProcess(),
                             static_cast<BYTE *>(camera) + 0xb0, &angles,
                             sizeof(angles), &written);
        }
      } else if (ownedFov) {
        StoreFloat(static_cast<BYTE *>(camera) + 4, savedFov);
        ownedFov = false;
      }
      smoothPos = pos;
      smoothAngles = angles;
      cameraTick = now;
    }
  }
  if (originalCamera)
    originalCamera(camera);
}
} // namespace

void HudToggleCam(){
  // Zeal handle_toggle_cam: park the view on the previous enabled slot so
  // the client's own ToggleView increment lands on the next enabled one.
  Guard guard;
  int next=ReadCameraViewInt();int update=-1;
  while(update<0){
    ++next;
    switch(next){
      case 1: if(cfg.toggleOverheadView)update=0; break;
      case 2: if(cfg.toggleZealView)update=1; break;
      case 3: if(cfg.toggleFree1View)update=2; break;
      case 4: if(cfg.toggleFree2View)update=3; break;
      default: update=4; break;
    }
  }
  ZealSetCameraView(update);
}
void HudToggleNetstat(){
  Guard guard;
  cfg.netstatVisible=!cfg.netstatVisible;
  const BYTE v=cfg.netstatVisible?1:0;
  if(const auto a=VA(0x7985ec,1))*reinterpret_cast<BYTE*>(a)=v;
  Save();
}
void HudCameraZonePacket(){camResetPending=true;} // Zeal RequestClientZoneChange -> deferred callback_zone
bool HudZealGaugeOverride(int id,int& value,std::string& text){
  value=0;text.clear();
  if(id==23){ // Zeal experience gauge: permille of %(330xp=100%)/hr
    value=int(std::clamp(HudExpPerHour()*1000.f/330.f,0.f,1000.f));return true;
  }
  if(id==24){ // Zeal tick gauge: drains 1000->0 over the 6010ms tick
    const float frac=HudTickCycleFraction();
    if(frac<0)return false;
    const long rem=long((1.f-frac)*6010.f);long secs=rem/1000+1;if(secs>6)secs=6;
    text=std::to_string(secs);value=int(rem*1000/6010);return true;
  }
  if(id==35){ // Zeal AA exp/hr gauge (labels.cpp case 35)
    value=int(std::clamp(HudAaExpPerHourPct()*10.f,0.f,1000.f));return true;
  }
  void* charInfo=Global(LocalPC);
   const auto* st=GetClientState();
   void* selfEnt=st?st->GetLocalPlayer():nullptr;
   void* actorInfo=nullptr;if(selfEnt)Read(selfEnt,0x84,actorInfo);
   unsigned gameTime=0;if(void* disp=Global(addresses::Display))Read(disp,0xC8,gameTime);
      if(id==25){
    unsigned rec=0;
    if(actorInfo){unsigned timeout=0;Read(actorInfo,0x160,timeout);if(timeout>gameTime)rec=timeout-gameTime;}
    text=std::to_string(int((rec+500)/1000));value=int(std::clamp(rec*1000/2500,0u,1000u));return true;
   }
   if(id>=26&&id<=33){
    const int idx=id-26;int val2=0;std::string txt="0";
    std::int16_t spellId=0;
    bool valid=charInfo&&Read(charInfo,0xB32+idx*2,spellId)&&spellId>0&&spellId<4000;
    void* spellPtr=nullptr;
    if(valid){void* mgr=nullptr;if(const auto ma2=VA(0x805cb0,sizeof(void*)))Read(reinterpret_cast<void*>(ma2),0,mgr);valid=mgr&&Read(mgr,std::size_t(spellId)*sizeof(void*),spellPtr)&&spellPtr!=nullptr;}
    std::uint16_t casting=0;
    if(valid&&actorInfo)Read(actorInfo,0x27C,casting);
    unsigned timeout=0;
    if(valid&&actorInfo)Read(actorInfo,0xD8+idx*4,timeout);
    if(valid&&casting!=spellId&&timeout>gameTime){
     const int timeLeft=int(timeout-gameTime);
     txt=std::to_string((timeLeft+500)/1000);
     std::int32_t full=0;if(spellPtr)Read(spellPtr,0x1C,full);
     full=std::max(1000,full);
     val2=int(std::clamp(1000*timeLeft/full,0,1000));
    }
    text=txt;value=val2;return true;
   }
   if(id==34){
    std::string txt="";int val2=0;
    BYTE ready=1;const auto ra=VA(0x7cd844,1);
    if(ra)Read(reinterpret_cast<const void*>(ra),0,ready);
    if(selfEnt&&actorInfo&&charInfo&&!ready){
     auto itemDelay=[&](int slot)->unsigned{
      void* item=nullptr;Read(charInfo,0xD7C+slot*4,item);if(!item)return 0;
      BYTE delay=0,skill=0;Read(item,0x1DD,delay);Read(item,0x1E1,skill);
      if(!delay)return 0;
      if(skill<6)return unsigned(delay)*100;
      if(skill==0x16){
       void* base=nullptr;if(const auto ba=VA(0x7f7aec,sizeof(void*)))Read(reinterpret_cast<void*>(ba),0,base);void* row=nullptr;unsigned v=0;
       if(base&&Read(base,std::size_t(delay)*sizeof(void*),row)&&row)Read(row,sizeof(unsigned),v);
       return v;
      }
      return 0;
     };
     BYTE lastAtk=0;Read(actorInfo,0x91,lastAtk);
     unsigned attackDelay=0;bool isBow=false;
     if(lastAtk==11){
      attackDelay=itemDelay(10);
      BYTE skill=0;void* ri=nullptr;Read(charInfo,0xD7C+10*4,ri);
      if(ri)Read(ri,0x1E1,skill);
      if(skill==0x16){
       // Zeal ranged skilldict lookup uses the ranged item delay index directly
       BYTE d=0;if(ri)Read(ri,0x1DD,d);
       void* base=nullptr;if(const auto ba=VA(0x7f7aec,sizeof(void*)))Read(reinterpret_cast<void*>(ba),0,base);void* row=nullptr;unsigned v=0;
       if(base&&d&&Read(base,std::size_t(d)*sizeof(void*),row)&&row)Read(row,sizeof(unsigned),v);
       attackDelay=v;
      }
      isBow=attackDelay>0&&skill==5;
     }
     if(!attackDelay){
      void* prim=nullptr;Read(charInfo,0xD7C+12*4,prim);
      BYTE delay=0,skill=0;
      if(prim){Read(prim,0x1DD,delay);Read(prim,0x1E1,skill);}
      if(!prim||!delay){
       // Zeal get_hand_to_hand_delay (monk/beastlord tables, default 35)
       static const BYTE kMnkHum[]={99,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,34,34,34,34,33,33,33,33,32,32,32,32,31,31,31,31,30,30,30,30,29,29,29,29,28,28,28,28,27,27,27,27,26,24,22};
       static const BYTE kMnkIks[]={99,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,34,34,34,34,34,34,33,33,33,33,33,33,32,32,32,32,32,32,31,31,31,31,31,31,30,30,30,30,30,30,29,25,23};
       static const BYTE kBst[]={99,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,35,34,34,34,34,34,33,33,33,33,33,32,32,32,32,32,31,31,31,31,31,30,30,30,30,30,29,29,29,29,29,28,28,28,28,28};
       std::uint16_t lvl16=0,race16=0;BYTE clsB=0;
       Read(charInfo,0x90,lvl16);Read(charInfo,0x8A,race16);Read(charInfo,0x8C,clsB);
       const int level=lvl16;
       int h2h=35;
       if(clsB==7){ // Monk
        void* hands=nullptr;Read(charInfo,0xD7C+11*4,hands);
        std::uint16_t wid=0;
        if(hands)Read(hands,0xB4,wid);
        if(hands&&wid==10652&&level>50)h2h=16;
        else if(level>62)h2h=race16==128?21:20;
        else if(level>=0)h2h=race16==128?kMnkIks[level]:kMnkHum[level];
       }else if(clsB==15){ // Beastlord
        if(level>63)h2h=27;else if(level>=0)h2h=kBst[level];
       }
       attackDelay=unsigned(h2h)*100;
      }else if(skill<6||skill==0x2d){
       attackDelay=unsigned(delay)*100;
      }else if(skill==0x16){
       void* base=nullptr;if(const auto ba=VA(0x7f7aec,sizeof(void*)))Read(reinterpret_cast<void*>(ba),0,base);void* row=nullptr;unsigned v=0;
       if(base&&Read(base,std::size_t(delay)*sizeof(void*),row)&&row)Read(row,sizeof(unsigned),v);
       attackDelay=v;
      }
     }
     if(attackDelay){
      using ModifyFn=unsigned(__thiscall*)(void*,unsigned,unsigned);
      static ModifyFn fn=nullptr;static bool tried=false;
      if(!tried){tried=true;fn=reinterpret_cast<ModifyFn>(VA(0x50a039,5));}
      if(fn)attackDelay=fn(selfEnt,attackDelay,isBow?1:0);
     }
     unsigned attackTimer=0;Read(actorInfo,0x68,attackTimer);
     const unsigned delayTime=gameTime-attackTimer;
     if(attackDelay&&attackDelay>delayTime){
      const int timeLeft=int(attackDelay-delayTime);
      txt=std::to_string((timeLeft+999)/1000);
      val2=int(std::clamp(1000u*timeLeft/attackDelay,0u,1000u));
     }
    }
    text=txt;value=val2;return true;
   }
  return false;
}
std::unordered_map<unsigned,ULONGLONG> g_lastCombatByTarget;
void HudNoteCombatDamage(unsigned otherId){
  if(otherId)g_lastCombatByTarget[otherId]=GetTickCount64();
}
bool HudRecentCombat(unsigned otherId,unsigned windowMs){
  const auto it=g_lastCombatByTarget.find(otherId);
  return it!=g_lastCombatByTarget.end()&&(GetTickCount64()-it->second<=windowMs);
}
void HudCycleNext(int type){
  if(ZealChatInputActive())return;
  if(void* e=ZealGetNextEnt(250,BYTE(type)))ZealSetTargetEnt(e);
}
void HudCycleNearest(int type){
  if(ZealChatInputActive())return;
  if(void* e=ZealGetNearestEnt(250,BYTE(type)))ZealSetTargetEnt(e);
}
void HudToggleLastTwo(bool skipInputCheck){
  if(!skipInputCheck&&ZealChatInputActive())return;
  const auto* state=GetClientState();
  void* tgt=state?state->GetTarget():nullptr;
  if(tgt){
    std::uint16_t id=0;Read(tgt,0x94,id);
    if(cycleLastTargets.first==id&&cycleLastTargets.second){
      if(void* e=Spawn(cycleLastTargets.second))ZealSetTargetEnt(e);
    }
  }else if(cycleLastTargets.first){
    if(void* e=Spawn(cycleLastTargets.first))ZealSetTargetEnt(e);
  }
}
bool g_slowTurnFlagR = false, g_slowTurnFlagL = false; // Zeal player_movement slow_turn_flag
bool HudToggleContainersBind(int isdown){
  if(!isdown||ZealChatInputActive())return false;
  HudToggleAllContainers();
  return true;
}
bool HudSlowTurnBind(unsigned cmd,int isdown){
  // Zeal handle_slow_turn_right/left: ignored while chat wants input on keydown.
  if (ZealChatInputActive() && isdown) return true;
  if (cmd==223) g_slowTurnFlagR = isdown!=0;
  else if (cmd==224) g_slowTurnFlagL = isdown!=0;
  else return true;
  return false;
}
bool HudMovementBind(unsigned cmd,int isdown){
  Guard guard;
  const bool slowFlagR=g_slowTurnFlagR, slowFlagL=g_slowTurnFlagL; // Zeal: cache+reset at entry
  g_slowTurnFlagR=false; g_slowTurnFlagL=false;
  if(cmd==1){ // EnhancedAutoRun replace (Zeal binds.cpp cmd 1)
    if(!isdown||!cfg.enhancedAutoRun)return false;
    int autoRun=0;
    if(const auto a=VA(0x798600,4))Read(reinterpret_cast<void*>(a),0,autoRun);
    if(ZealKeyDown(3))return autoRun!=0; // forward held: keep lock-on, consume if already running
    return false;
  }
  if(cmd>=51&&cmd<=58){ // spellcast binds: cast autostand (falls through)
    if(!ZealChatInputActive()&&cfg.castAutoStand){
      void* self=Global(addresses::LocalPlayer);
      if(self){BYTE st=0;if(Read(self,0xb1,st)&&st==110)ZealChangeStance(self,100);}
    }
    return false;
  }
  if(cmd==3||cmd==4||cmd==5||cmd==6){
    if(ZealChatInputActive()||!isdown)return false;
    if(cmd==5)ZealSetSlowTurnRightMode(slowFlagR); // Zeal player_movement slow-turn flag
    if(cmd==6)ZealSetSlowTurnLeftMode(slowFlagL);
    if(!ZealKeyMod(0)&&!ZealKeyMod(4)&&!ZealKeyMod(8)){ // no Shift/Ctrl/Alt
      void* loot=ZealWindowPtr(0x63d65c);
      BYTE lootOpen=0,lootVis=0;
      const bool lootShown=loot&&Read(loot,0x54,lootOpen)&&lootOpen&&Read(loot,0x50,lootVis)&&lootVis;
      if(lootShown){
        using Fn=int(__fastcall*)(int,int);
        static Fn fn=nullptr;static bool tried=false;
        if(!tried){tried=true;fn=reinterpret_cast<Fn>(VA(0x42651f,5));}
        if(fn)fn(int(std::uintptr_t(loot)),0);
        return false;
      }
      void* sb=ZealWindowPtr(0x63d64c);
      BYTE sbAct=0;
      if(sb&&Read(sb,0x134,sbAct)&&sbAct){
        if(cmd==3)ZealCloseSpellbook();
        else{
          if(!cfg.spellBookAutoStand)return false;
          ZealCloseSpellbook();
        }
      }
      void* controlled=Global(addresses::ControlledPlayer);
      if(controlled){BYTE st=0;if(Read(controlled,0xb1,st)&&st==110)ZealChangeStance(controlled,100);}
    }
  }
  return false;
}
void HudFloatingPacket(unsigned opcode,const char* buffer,unsigned len){
  // Zeal handle_hp_update_packet (OP 0x40B2): green +percent heals, pre-client-update.
  if(opcode!=0x40B2||!buffer||len<12)return;
  if(!cfg.floating||!cfg.healing)return;
  std::uint32_t spawnId=0;std::int32_t cur=0,maxHp=0;
  std::memcpy(&spawnId,buffer,4);std::memcpy(&cur,buffer+4,4);std::memcpy(&maxHp,buffer+8,4);
  void* ent=Spawn(spawnId);if(!ent)return;
  BYTE magic=0,type=255;
  if(!Read(ent,0,magic)||magic!=0x03||!Read(ent,0xa8,type))return;
  std::uint16_t id16=0;Read(ent,0x94,id16);
  if(id16==localId)return; // Zeal: self HP updates disabled here (snapshot self-heal retained)
  Guard guard;
  auto pushHeal=[&](int delta){
    if(effects.size()>=256)effects.erase(effects.begin());
    hud::FloatEffect effect;
    effect.target=spawnId;effect.identity=reinterpret_cast<std::uintptr_t>(ent);
    effect.damage=delta;effect.healing=true;effect.percent=true;
    effect.born=GetTickCount64();
    effect.x=float(int((effect.born+spawnId*17)%61)-30);
    effect.y=float(int((effect.born+spawnId*7)%41)-20);
    effects.push_back(effect);
  };
  if(type==1){ // NPC: percents, ignore pet regen ticks <5%
    if(cur<=100&&maxHp==100){
      int curPct=0;Read(ent,0x9c,curPct);
      const int delta=int(cur)-curPct;
      std::uint16_t owner=0;Read(ent,0x96,owner);
      const int minLimit=owner?5:0;
      if(delta>minLimit&&cur>0)pushHeal(delta);
    }
    return;
  }
  if(type!=0)return; // corpses: no bars
  int hpCur=0,hpMax=0;Read(ent,0x9c,hpCur);Read(ent,0x98,hpMax);
  if(!maxHp||!hpMax)return;
  const int curPct=hpCur*100/hpMax;
  const int newPct=int(cur)*100/int(maxHp);
  const int delta=newPct-curPct;
  if(newPct>0&&delta>=5)pushHeal(delta);
}
bool HudAssistIncoming(unsigned opcode,const char* buffer,unsigned len){
  if(!cfg.assistBar||!buffer)return false;
  if(opcode==0x4200&&len>=2){ // Assist response
    if(!assistPendingId)return false;
    const unsigned now=AssistGameTime();
    if(now-assistPendingAt>=1000){assistPendingId=0;assistPendingInternal=false;return false;}
    std::int16_t entityId=0;std::memcpy(&entityId,buffer,2);
    const bool deferredMatch=assistDeferredId==assistPendingId;
    const bool swallow=assistPendingInternal&&!deferredMatch;
    if(deferredMatch)assistDeferredId=0;
    const unsigned targetId=entityId!=-1?unsigned(std::uint16_t(entityId)):0;
    AssistRecord(assistPendingId,targetId);
    assistPendingId=0;assistPendingInternal=false;
    return swallow;
  }
  if(opcode==0x4058&&len>=8){ // Damage: melee only (spellid<0, type!=231)
    std::uint16_t type=0;std::int16_t spellid=-1;
    std::memcpy(&type,buffer+4,2);std::memcpy(&spellid,buffer+6,2);
    if(spellid>=0||type==231)return false;
    std::uint16_t source=0,target=0;
    std::memcpy(&target,buffer,2);std::memcpy(&source,buffer+2,2);
    AssistRecord(source,target);
    return false;
  }
  if(opcode==0x40A1&&len>=12){ // Animation: DoAnim melee actions
    std::uint16_t spawnid=0,target=0,unk10=0;BYTE action=0;
    std::memcpy(&spawnid,buffer,2);std::memcpy(&target,buffer+2,2);
    std::memcpy(&action,buffer+4,1);std::memcpy(&unk10,buffer+10,2);
    if(unk10!=16256)return false;
    if(!((action>=1&&action<=11)||(action>=45&&action<=47)))return false;
    AssistRecord(spawnid,target);
    return false;
  }
  if(opcode==0x426C&&len>=4){ // TargetHoTT
    std::uint16_t source=0,target=0;
    std::memcpy(&source,buffer,2);std::memcpy(&target,buffer+2,2);
    AssistRecord(source,target);
    return false;
  }
  return false;
}
bool HudAssistOutgoing(unsigned opcode,const char* buffer,unsigned len){
  if(!cfg.assistBar||!buffer)return false;
  if(opcode!=0x4200||len!=2)return false; // Assist request, EntityId_Struct
  std::int16_t entityId=0;std::memcpy(&entityId,buffer,2);
  const unsigned now=AssistGameTime();
  if(!assistInternalSend){
    const bool busy=assistPendingId!=0;
    const bool timedout=busy&&((now-assistPendingAt)>=1000);
    if(busy&&!timedout){assistDeferredId=unsigned(std::uint16_t(entityId));assistDeferredAt=now;return true;}
    assistDeferredId=0;
  }
  assistPendingInternal=assistInternalSend;
  assistPendingId=unsigned(std::uint16_t(entityId));
  assistPendingAt=now;
  return false;
}
void __cdecl QuarmProcessMouseHook() {
  if (OwnNativeMouse()) return; // skip the poll: no camera/mouse processing this frame
  if (originalProcessMouse) originalProcessMouse();
  // Snapshot EQ poll accumulators (viewport space) as the primary mouse source.
  std::int32_t ax = 0, ay = 0;
  const auto px = VA(0x8092e8, 4); if (px) Read(reinterpret_cast<void*>(px), 0, ax);
  const auto py = VA(0x8092ec, 4); if (py) Read(reinterpret_cast<void*>(py), 0, ay);
  hudPollX = ax; hudPollY = ay; hudPollTick = GetTickCount64();
}
bool InstallHudHooks(HMODULE module, const ValidatedClient &validation) {
  if (initialized)
    return true;
  if (!validation.IsValidFor(module))
    return false;
  game = module;
  token = validation;
  InitializePipes(game,token);
  Load();
  ZealApplyClientPatches();
  ZealSyncAutoFollow(true);
  LoadSkeletonLaugh();
  // Quarm stage 5d: ProcessMouseEvent detour (Zeal 0x525DB4) so the game
  // doesn't poll mouse/camera input while Gusto UI owns the mouse. The
  // RoF2 button/wheel detours stay dormant (WndProc consumption covers
  // clicks; wheel goes through WM_MOUSEWHEEL).
  { // Zeal ReportSuccessfulHit hook (0x5297D2): floating damage source (8-byte PIC prologue)
    BYTE actual[8]{};
    const auto addr = ResolvePreferredVA(module, 0x5297d2, sizeof(actual));
    if (addr && Read(reinterpret_cast<void*>(addr), 0, actual))
      InstallDetour(game, token, 0x5297d2, actual, (actual[0]==0xE9?5:sizeof(actual)),
                    reinterpret_cast<void*>(&ReportHitHook),
                    reinterpret_cast<void**>(&originalReportHit));
  }
  { // Zeal camera hooks: ProcessMouseAndGetKey (0x52437F, 7-byte first insn) + procMouse (0x537707, 10-byte prologue)
    BYTE actual7[7]{};
    const auto addr1 = ResolvePreferredVA(module, 0x52437f, sizeof(actual7));
    if (addr1 && Read(reinterpret_cast<void*>(addr1), 0, actual7))
      InstallDetour(game, token, 0x52437f, actual7, (actual7[0]==0xE9?5:sizeof(actual7)),
                    reinterpret_cast<void*>(&ProcessMouseAndGetKeyHook),
                    reinterpret_cast<void**>(&originalProcessMouseAndGetKey));
    BYTE actual10[10]{};
    const auto addr2 = ResolvePreferredVA(module, 0x537707, sizeof(actual10));
    if (addr2 && Read(reinterpret_cast<void*>(addr2), 0, actual10))
      InstallDetour(game, token, 0x537707, actual10, (actual10[0]==0xE9?5:sizeof(actual10)),
                    reinterpret_cast<void*>(&ProcMouseHook),
                    reinterpret_cast<void**>(&originalProcMouse));
    BYTE actual6[6]{};
    const auto addr3 = ResolvePreferredVA(module, 0x4db384, sizeof(actual6));
    if (addr3 && Read(reinterpret_cast<void*>(addr3), 0, actual6))
      InstallDetour(game, token, 0x4db384, actual6, (actual6[0]==0xE9?5:sizeof(actual6)),
                    reinterpret_cast<void*>(&DoCamAIHook),
                    reinterpret_cast<void**>(&originalDoCamAI));
    const auto addr4 = ResolvePreferredVA(module, 0x55b2e0, sizeof(actual6));
    if (addr4 && Read(reinterpret_cast<void*>(addr4), 0, actual6))
      InstallDetour(game, token, 0x55b2e0, actual6, (actual6[0]==0xE9?5:sizeof(actual6)),
                    reinterpret_cast<void*>(&MouseWheelHook),
                    reinterpret_cast<void**>(&originalMouseWheel));
    BYTE actualClick[6]{};
    const auto addr5 = ResolvePreferredVA(module, 0x4b008a, sizeof(actualClick));
    if (addr5 && Read(reinterpret_cast<void*>(addr5), 0, actualClick))
      InstallDetour(game, token, 0x4b008a, actualClick, (actualClick[0]==0xE9?5:sizeof(actualClick)),
                    reinterpret_cast<void*>(&GetClickedActorHook),
                    reinterpret_cast<void**>(&originalGetClickedActor));
    BYTE actual5[5]{};
    const auto addr6 = ResolvePreferredVA(module, 0x53271e, sizeof(actual5));
    if (addr6 && Read(reinterpret_cast<void*>(addr6), 0, actual5))
      InstallDetour(game, token, 0x53271e, actual5, sizeof(actual5),
                    reinterpret_cast<void*>(&LeftClickedHook),
                    reinterpret_cast<void**>(&originalLeftClicked));
    BYTE actualMount[7]{};
    const auto addr7 = ResolvePreferredVA(module, 0x51fd83, sizeof(actualMount));
    if (addr7 && Read(reinterpret_cast<void*>(addr7), 0, actualMount))
      InstallDetour(game, token, 0x51fd83, actualMount, (actualMount[0]==0xE9?5:sizeof(actualMount)),
                    reinterpret_cast<void*>(&MountEQPlayerHook),
                    reinterpret_cast<void**>(&originalMountEQPlayer));
  { // Zeal EditWndHandleKey (0x5A3010): native chat input enhancements
    BYTE actualKey[5]{};
    const auto addr8 = ResolvePreferredVA(module, 0x5a3010, sizeof(actualKey));
    if (addr8 && Read(reinterpret_cast<void*>(addr8), 0, actualKey))
      InstallDetour(game, token, 0x5a3010, actualKey, sizeof(actualKey),
                    reinterpret_cast<void*>(&EditWndKeyHook),
                    reinterpret_cast<void**>(&originalEditWndKey));
  }
  // Looting hook forward decls (definitions below, before DrawHudOverlay)
  void __fastcall LootCLootWndDeactivateHook(int,int,int);
  void __fastcall LootReleaseHook(int,int);
  void __fastcall LootDestroyHeldHook(void*,int);
  void __fastcall LootDropHeldItemHook(void*,int,int);
  void __fastcall LootDropHeldMoneyHook(void*,int,int);
  void __fastcall LootClickedTradeHook(void*,int);
  void __fastcall LootRequestSellHook(void*,int,int);
  void LootInstallRightClickPatch();
  extern void(__fastcall* originalCLootWndDeactivate)(int,int,int);
  extern void(__fastcall* originalReleaseLoot)(int,int);
  extern void(__fastcall* originalDestroyHeld)(void*,int);
  extern void(__fastcall* originalDropHeldItem)(void*,int,int);
  extern void(__fastcall* originalDropHeldMoney)(void*,int,int);
  extern void(__fastcall* originalClickedTrade)(void*,int);
  extern void(__fastcall* originalRequestSell)(void*,int,int);
  void __fastcall TellAddOutputTextHook(void*,int,ZealCxStrView,short);
  void __fastcall TellDeactivateMgrHook(void*,int);
  int __fastcall TellChatNotifHook(void*,int,void*,int,int);
  void TellInstallActiveChatPatch();
  extern void(__fastcall* originalAddOutputText)(void*,int,ZealCxStrView,short);
  extern void(__fastcall* originalDeactivateChatMgr)(void*,int);
  extern int(__fastcall* originalChatWndNotif)(void*,int,void*,int,int);
  {
    // Runtime-read detour install: if the entry already starts with an
    // eqw E9 jmp, patch length must be 5 (Gusto's trampoline relocates a
    // lone E9 only at length 5; longer copies tear the next instruction
    // and crash on first call). Otherwise use the whole-instruction len.
    auto installRuntime=[&](std::uintptr_t va,std::size_t wholeLen,void* hook,void** orig){
      BYTE actual[16]{};
      const auto a=ResolvePreferredVA(module,va,sizeof(actual));
      if(!a||!Read(reinterpret_cast<void*>(a),0,actual))return;
      const std::size_t len=actual[0]==0xE9?5:wholeLen;
      InstallDetour(game,token,va,actual,len,hook,orig);
    };
    // Zeal ui_buff detours (whole-instruction lengths from objdump).
    installRuntime(0x409334,6,reinterpret_cast<void*>(&BuffRefreshHook),reinterpret_cast<void**>(&originalBuffRefresh));
    installRuntime(0x436680,7,reinterpret_cast<void*>(&GetLabelHook),reinterpret_cast<void**>(&originalGetLabel));
    installRuntime(0x4c483b,9,reinterpret_cast<void*>(&CastSpellHook),reinterpret_cast<void**>(&originalCastSpell));
    installRuntime(0x4a1735,9,reinterpret_cast<void*>(&HelmSwapHeadHook),reinterpret_cast<void**>(&originalSwapHead)); // Zeal helm SwapHead
    installRuntime(0x5074fa,9,reinterpret_cast<void*>(&HelmIllusionHook),reinterpret_cast<void**>(&originalEntityChangeForm)); // Zeal helm EntityChangeForm
    installRuntime(0x4a2a7a,6,reinterpret_cast<void*>(&HelmWearChangeHook),reinterpret_cast<void**>(&originalWearChangeArmor)); // Zeal helm WearChangeArmor
    IdInstallCrashFilter();
    SsInstallBindsRegistry(); // Zeal binds.cpp keymap registry (cmds 215/223/224)
    SsApplyCtxMenuManagerPatch(); // Zeal spellsets context-menu manager null-check patch
    installRuntime(0x42a9d7,6,reinterpret_cast<void*>(&SsInitKeyboardAssignmentsHook),reinterpret_cast<void**>(&originalInitKeyboardAssignments)); // Zeal binds InitKeyboardAssignments
    installRuntime(0x434b38,9,reinterpret_cast<void*>(&SsFinishMemorizingHook),reinterpret_cast<void**>(&originalFinishMemorizing)); // Zeal spellsets FinishMemorizing
    installRuntime(0x43501f,9,reinterpret_cast<void*>(&SsFinishScribingHook),reinterpret_cast<void**>(&originalFinishScribing)); // Zeal spellsets FinishScribing
    installRuntime(0x5a67b0,6,reinterpret_cast<void*>(&SsSpellGemRbuttonHook),reinterpret_cast<void**>(&originalSpellGemRbutton)); // Zeal spellsets SpellGem RButtonUp
    installRuntime(0x40a32a,6,reinterpret_cast<void*>(&SsCastSpellWndNotificationHook),reinterpret_cast<void**>(&originalCastSpellWndNotification)); // Zeal spellsets CastSpellWnd notification
    installRuntime(0x4a849e,11,reinterpret_cast<void*>(&CsStartWorldDisplayHook),reinterpret_cast<void**>(&originalStartWorldDisplay)); // Zeal character_select StartWorldDisplay
    installRuntime(0x40f56d,7,reinterpret_cast<void*>(&CsSelectCharacterHook),reinterpret_cast<void**>(&originalSelectCharacter)); // Zeal character_select SelectCharacter
    { const BYTE nop2[2]={0x90,0x90}; ZealWriteGameBytes(0x55B4A1,nop2,2); ZealWriteGameBytes(0x525aaa,nop2,2); ZealWriteGameBytes(0x525ab1,nop2,2); } // Zeal character_select explore-mode patches
    IdInstallVtableHooks(); // Zeal item_display alt-click routing + mouseover InvSlot vtable patches
    UiInspectInstallVtablePatch(); // Zeal ui_inspect alt-click item view on inspect slots
    BkInstallChangeButtonHook(); // Zeal ui_bank ChangeButton click -> money label refresh
    installRuntime(0x423640,5,reinterpret_cast<void*>(&IdSetItemHook),reinterpret_cast<void**>(&originalSetItem)); // Zeal item_display SetItem (len5: stolen mov excludes the rel32 EH call at +5, which CopyEntryInstructions cannot relocate)
    installRuntime(0x425957,9,reinterpret_cast<void*>(&IdSetSpellHook),reinterpret_cast<void**>(&originalSetSpell)); // Zeal item_display SetSpell
    CdInitSnapshots(); // snapshot eqw trampoline bytes behind SetItem/SetSpell originals (stale-guard)
    installRuntime(0x4e81c6,7,reinterpret_cast<void*>(&IdInspectItemHook),reinterpret_cast<void**>(&originalMsgInspectItem)); // Zeal item_display inspect response (len7: stolen cmp excludes the rel8 je at +7)
    installRuntime(0x4cb510,10,reinterpret_cast<void*>(&MelodyStopCastHook),reinterpret_cast<void**>(&originalStopCast)); // Zeal melody StopCast
    installRuntime(0x550efe,5,reinterpret_cast<void*>(&GsGetStringHook),reinterpret_cast<void**>(&originalGetString)); // Zeal game_str GetString (len5: stolen pushes exclude rel32 call)
    installRuntime(0x42f65a,16,reinterpret_cast<void*>(&GvQtyPickupItemHook),reinterpret_cast<void**>(&originalQtyPickupItem)); // Zeal npc_give QtyPickupItem (len16 excludes rel32)
    installRuntime(0x530fd3,13,reinterpret_cast<void*>(&GvMoveMoneyHook),reinterpret_cast<void**>(&originalMoveMoney)); // Zeal npc_give CEverquestMoveMoney (len13: through push edi; je rel32 starts at +13)
    installRuntime(0x422b1c,16,reinterpret_cast<void*>(&GvMoveItemHook),reinterpret_cast<void**>(&originalInvSlotMoveItem)); // Zeal npc_give CInvSlotMgrMoveItem (len16)
    installRuntime(0x422804,12,reinterpret_cast<void*>(&EqRButtonUpHook),reinterpret_cast<void**>(&originalInvSlotRButtonUp)); // Zeal equip_item CInvSlot_HandleRButtonUp (len12 excludes rel32 jne)
    installRuntime(0x431af5,7,reinterpret_cast<void*>(&GrpSetClassColorHook),reinterpret_cast<void**>(&originalRaidSetClassColor)); // Zeal ui_group CRaidWnd_SetClassColor (len7 excludes rel8 je)
    installRuntime(0x4209bd,13,reinterpret_cast<void*>(&HbDoHotButtonHook),reinterpret_cast<void**>(&originalDoHotButton)); // Zeal ui_hotbutton DoHotButton (len13 excludes rel8 je)
    installRuntime(0x595790,12,reinterpret_cast<void*>(&HbSetCheckHook),reinterpret_cast<void**>(&originalSetCheck)); // Zeal ui_hotbutton SetCheck (len12 excludes rel8 je)
    installRuntime(0x4d54c1,6,reinterpret_cast<void*>(&MusPlayHook),reinterpret_cast<void**>(&originalMusicPlay)); // Zeal music MusicManager_Play/SetMusicSelection (len6; trampoline fixed up for rel8 jne below)
    MusFixupPlayTrampoline();
    installRuntime(0x550af8,5,reinterpret_cast<void*>(&MusSetHook),reinterpret_cast<void**>(&originalMusicSet)); // Zeal music MusicManager_Set (len5: stolen mov excludes rel32 call)
    installRuntime(0x49dbc1,12,reinterpret_cast<void*>(&RdSetLootTypeHook),reinterpret_cast<void**>(&originalRaidSetLootType)); // Zeal raid SetLootTypeResponse (len12)
    { const BYTE four=4; ZealWriteGameBytes(0x49e182,&four,1); ZealWriteGameBytes(0x42fab3,&four,1); } // Zeal raid: allow 4 loot types in options UI
    installRuntime(0x538110,13,reinterpret_cast<void*>(&PcPercentConvertHook),reinterpret_cast<void**>(&originalPercentConvert)); // Zeal chat DoPercentConvert (len13: prologue only, no rel branches)
    installRuntime(0x54d964,15,reinterpret_cast<void*>(&PhysProcessHook),reinterpret_cast<void**>(&originalProcessPhysics)); // Zeal physics ProcessPhysics (len15)
    installRuntime(0x504765,13,reinterpret_cast<void*>(&PhysMovePlayerHook),reinterpret_cast<void**>(&originalMovePlayer)); // Zeal physics MovePlayer (len13)
    PhysInstall(); // Zeal physics: lev fall multiplier operand + move timers
    installRuntime(0x530c7b,5,reinterpret_cast<void*>(&OfGameCampHook),reinterpret_cast<void**>(&originalGameCamp)); // Zeal outputfile GameCamp (len5: stolen mov)
    installRuntime(0x53d026,9,reinterpret_cast<void*>(&GetZoneInfoHook),reinterpret_cast<void**>(&originalGetZoneInfo));
    installRuntime(0x528e16,9,reinterpret_cast<void*>(&ProcessDeathHook),reinterpret_cast<void**>(&originalProcessDeath));
    installRuntime(0x4c0dab,9,reinterpret_cast<void*>(&CanIBreatheHook),reinterpret_cast<void**>(&originalCanIBreathe));
    installRuntime(0x43600d,5,reinterpret_cast<void*>(&GetGaugeHook),reinterpret_cast<void**>(&originalGetGauge));
    installRuntime(0x4095fe,7,reinterpret_cast<void*>(&BuffPostDrawHook),reinterpret_cast<void**>(&originalBuffPostDraw));
    installRuntime(0x40a2a4,6,reinterpret_cast<void*>(&CastPostDrawHook),reinterpret_cast<void**>(&originalCastPostDraw));
    // Zeal looting hooks (E9-aware via installRuntime)
    installRuntime(0x426559,5,reinterpret_cast<void*>(&LootCLootWndDeactivateHook),reinterpret_cast<void**>(&originalCLootWndDeactivate));
    installRuntime(0x426576,5,reinterpret_cast<void*>(&LootReleaseHook),reinterpret_cast<void**>(&originalReleaseLoot));
    installRuntime(0x4d0d88,6,reinterpret_cast<void*>(&LootDestroyHeldHook),reinterpret_cast<void**>(&originalDestroyHeld));
    installRuntime(0x530d7e,5,reinterpret_cast<void*>(&LootDropHeldItemHook),reinterpret_cast<void**>(&originalDropHeldItem));
    installRuntime(0x5313b3,5,reinterpret_cast<void*>(&LootDropHeldMoneyHook),reinterpret_cast<void**>(&originalDropHeldMoney));
    installRuntime(0x43964e,11,reinterpret_cast<void*>(&LootClickedTradeHook),reinterpret_cast<void**>(&originalClickedTrade));
    installRuntime(0x427c83,9,reinterpret_cast<void*>(&LootRequestSellHook),reinterpret_cast<void**>(&originalRequestSell));
    LootInstallRightClickPatch();
    // Zeal tell windows hooks
    installRuntime(0x4139a2,5,reinterpret_cast<void*>(&TellAddOutputTextHook),reinterpret_cast<void**>(&originalAddOutputText));
    installRuntime(0x410871,5,reinterpret_cast<void*>(&TellDeactivateMgrHook),reinterpret_cast<void**>(&originalDeactivateChatMgr));
    installRuntime(0x413be9,5,reinterpret_cast<void*>(&TellChatNotifHook),reinterpret_cast<void**>(&originalChatWndNotif));
    TellInstallActiveChatPatch();
    // Buff click-through: SidlWnd vtable swaps (Zeal hook_type_vtable slots)
    SwapZealVTableSlot(0x5e3ed4, reinterpret_cast<void*>(&BuffDownHook), reinterpret_cast<void**>(&originalBuffDown));
    SwapZealVTableSlot(0x5e3ed8, reinterpret_cast<void*>(&BuffUpHook), reinterpret_cast<void**>(&originalBuffUp));
    SwapZealVTableSlot(0x5e3f6c, reinterpret_cast<void*>(&BuffHitTestHook), reinterpret_cast<void**>(&originalBuffHitTest));
  }
  }
  { // Zeal SendMessage hook (0x54E51A): outgoing assist interception
    BYTE actual[5]{};
    const auto addr = ResolvePreferredVA(module, 0x54e51a, sizeof(actual));
    if (addr && Read(reinterpret_cast<void*>(addr), 0, actual))
      InstallDetour(game, token, 0x54e51a, actual, sizeof(actual),
                    reinterpret_cast<void*>(&SendMessageHook),
                    reinterpret_cast<void**>(&originalSendMessage));
  }
  {
    BYTE actual[5]{};
    const auto addr = ResolvePreferredVA(module, 0x525db4, sizeof(actual));
    if (addr && Read(reinterpret_cast<void*>(addr), 0, actual))
      InstallDetour(game, token, 0x525db4, actual, sizeof(actual),
                    reinterpret_cast<void*>(&QuarmProcessMouseHook),
                    reinterpret_cast<void**>(&originalProcessMouse));
  }
  initialized = true;
  return true;
}
void ReadHudLocalResources(int& mana,int& maxMana,int& endurance,int& maxEndurance){
  LocalMana(mana,maxMana);LocalEndurance(endurance,maxEndurance);
}
float HudTickCycleFraction(){
  const double f=tickTracker.CycleFraction(GetTickCount64());
  return f>=0?float(f):-1.f;
}
float HudExpPerHour(){
  return float(expTracker.PointsPerHour(GetTickCount64()));
}
float HudAaExpPerHourPct(){
  const double pph=aaExpTracker.PointsPerHour(GetTickCount64());
  return float(std::clamp(pph/330.0*100.0,0.0,999.0));
}
// Zeal SetCameraLens override (camera_mods.cpp): in game, the lens FOV
// parameter is 2x the stored half-angle FOV; on the character select
// screen, widen the horizontal FOV for wide aspect ratios. Gated by
// Gusto's Camera enhancements toggle (Zeal's MouseSmoothing default-on
// is not adopted as a default here).
int __cdecl QuarmSetCameraLens(int a1, float fov, float aspect_ratio,
                               float a4, float a5) {
  if (cfg.camera) {
    int gamestate = -1;
    if (const auto addr = ResolvePreferredVA(game, 0x809478, sizeof(void *))) {
      void *gameClass = nullptr;
      if (Read(reinterpret_cast<void *>(addr), 0, gameClass) && gameClass)
        Read(gameClass, 0x5ac, gamestate);
    }
    if (gamestate == 1) { // GAMESTATE_CHARSELECT (Zeal aspect widening)
      if (std::isfinite(fov) && std::isfinite(aspect_ratio) && aspect_ratio > 0) {
        const double pi = 3.14159265358979323846;
        const double origAspect = 4.0 / 3.0;
        const double origHor = (pi / 180.0) * double(fov) / 2.0;
        const double vertFov = std::atan(std::tan(origHor) / origAspect);
        const float scaleRatio = aspect_ratio +
            std::max(0.f, (aspect_ratio - float(origAspect)) * aspect_ratio);
        const double horFov = std::atan(std::tan(vertFov) * double(scaleRatio));
        const float widened = float(2.0 * horFov * (180.0 / pi));
        if (std::isfinite(widened) && widened > 0) fov = widened;
      }
    } else if (gamestate == 5 || gamestate == 253) { // INGAME / LOGGINGIN
      fov = 2 * std::clamp(cfg.fov, 45.f, 90.f); // Zeal /fov range; 0.5x in lens
    }
  }
  return originalSetCameraLens ? originalSetCameraLens(a1, fov, aspect_ratio, a4, a5) : 0;
}
void SyncZealFov() {
  // Zeal synchronize_fov: CameraInfo.FieldOfView (+0x20) = stored FOV.
  if (!cfg.camera || !InGame()) return;
  void *cam = nullptr;
  const auto var = VA(0x63b928, sizeof(void *));
  if (!var || !Read(reinterpret_cast<void *>(var), 0, cam) || !cam) return;
  StoreFloat(static_cast<BYTE *>(cam) + 0x20, std::clamp(cfg.fov, 45.f, 90.f));
}
void TickHudHooks() {
  TickPipes();
  if (!originalSetCameraLens) {
    static ULONGLONG nextLensRetry = 0;
    if (GetTickCount64() >= nextLensRetry) {
      bool ok = false;
      if (auto *gfx = GetModuleHandleA("eqgfx_dx8.dll")) {
        if (FARPROC proc = GetProcAddress(gfx, "t3dSetCameraLens")) {
          BYTE actual[6]{};
          // Audited entry: mov ecx,[esp+4]; xor edx,edx (whole instructions).
          static constexpr BYTE kExpected[6] = {0x8b, 0x4c, 0x24, 0x04, 0x33, 0xd2};
          if (Read(reinterpret_cast<const void *>(proc), 0, actual) && std::memcmp(actual, kExpected, 6) == 0)
            ok = InstallModuleDetour(game, token, gfx,
                reinterpret_cast<std::uintptr_t>(proc) -
                    reinterpret_cast<std::uintptr_t>(gfx),
                actual, sizeof(actual),
                reinterpret_cast<void *>(&QuarmSetCameraLens),
                reinterpret_cast<void **>(&originalSetCameraLens));
        }
      }
      if (!ok) nextLensRetry = GetTickCount64() + 5000;
    }
  }
  SyncZealFov();
  if (!InGame() || GetInitializationStatus() != InitializationStatus::Ready ||
      originalCamera)
    return;
  // Back off failed installs: InstallModuleDetour suspends threads, so
  // retrying at TickTags cadence (4Hz) after a failure would hitch.
  static ULONGLONG nextCameraRetry = 0;
  if (GetTickCount64() < nextCameraRetry)
    return;
  auto graphics = GetModuleHandleA("EQGraphicsDX9.dll");
  if (!graphics)
    return;
  constexpr BYTE expected[] = {0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf0};
  if (!InstallModuleDetour(game, token, graphics, 0x6470, expected,
                           sizeof(expected),
                           reinterpret_cast<void *>(&CameraHook),
                           reinterpret_cast<void **>(&originalCamera))){
    lastError = "Camera matrix hook unavailable";
    nextCameraRetry = GetTickCount64() + 5000;
  }
}
// Player snapshot shared by the world-bar and overlay passes in the
// same frame (16ms cache): position/heading/name reads otherwise run
// twice per frame.
bool CachedPlayerSnapshot(PlayerSnapshot& out){
  static ULONGLONG cachedAt=0;
  static PlayerSnapshot cached;
  static bool valid=false;
  const auto now=GetTickCount64();
  if(valid&&now-cachedAt<16){out=cached;return true;}
  const auto* state=GetClientState();
  if(!state||!state->GetPlayerSnapshot(cached))return false;
  valid=true;cachedAt=now;out=cached;
  return true;
}
// Zone identity changes only on zone transitions; cache the snapshot
// (three string reads) for 250ms instead of rebuilding it every frame.
bool CachedZoneSnapshot(ZoneSnapshot& out){
  static ULONGLONG cachedAt=0;
  static ZoneSnapshot cached;
  static bool valid=false;
  const auto now=GetTickCount64();
  if(valid&&now-cachedAt<250){out=cached;return true;}
  const auto* state=GetClientState();
  if(!state||!state->GetZoneSnapshot(cached))return false;
  valid=true;cachedAt=now;out=cached;
  return true;
}
void DrawHudWorldBars(IDirect3DDevice8* device,DWORD saved=0){
  if(!InGame()||!device)return;
  Guard guard;
  auto state=GetClientState();PlayerSnapshot player;
  if(!state||!CachedPlayerSnapshot(player)||!player.positionValid)return;
  { std::uint16_t sid=0; if(Read(state->GetLocalPlayer(),0x94,sid)) localId=sid; } // Entity SpawnId
  if(!cfg.hpBars && !cfg.manaBars && !cfg.staminaBars && TagTextsCached().empty() && GetSpawnTagIconHeights().empty())return;
  RefreshHudSpawns(GetTickCount64());
  D3DVIEWPORT8 view{};
  if(SUCCEEDED(device->GetViewport(&view))){
    DrawOverheadBars(device,view,player,1);DrawTagTexts(device,view);DrawTargetRing(device,view,player);
  }
}
// Quarm frame: called from the EndScene detour after the original EndScene
// (Zeal pattern). Owns the scene bracket + one state capture for both
// passes; tag 3D models draw in the world pass with this saved token.
void DrawHudWorldBars(IDirect3DDevice8* device);
void DrawHudOverlay(IDirect3DDevice8 *device, void *render);
void DrawAdvChatWindow(const D3DVIEWPORT8& view); // fwd for world-pass chat layer
void DrawHudQuarmWorldPass(IDirect3DDevice8* device) {
  // Inside the game's scene (from the BeginScene hook): depth-tested
  // world elements draw against the scene depth buffer.
  if (!device || !InGame()) return;
  DWORD saved = CaptureDeviceStateBlock(device);
  if (!saved) return;
  D3DVIEWPORT8 view{};
  if (FAILED(device->GetViewport(&view)) || !canvas.Init(device)) {
    device->ApplyStateBlock(saved);
    return;
  }
  g_viewProjValid = ReadViewProj(device, g_viewProj);
  canvas.circleSegments = Tuning().circleSegments;
  canvas.Begin();
  { // life effects first, camera from CameraInfo (+0x08)
    Point camera{};
    void* camInfo = nullptr;
    if (const auto varAddr = VA(0x63b928, sizeof(void*)))
      Read(reinterpret_cast<void*>(varAddr), 0, camInfo);
    if (camInfo) Read(camInfo, 0x08, camera);
    DrawLifeEffects(device, g_viewProj, camera, GetTickCount64(), saved);
  }
  DrawHudWorldBars(device,saved);
  DrawChatBubbles(device, view);
  canvas.Flush();
  device->ApplyStateBlock(saved);

}
void DrawHudQuarmOverlayPass(IDirect3DDevice8* device) {
  // After the game's EndScene (from the EndScene hook): own Begin/End
  // bracketing. The closing EndScene re-enters the hook, whose guard
  // passes it straight to the original.
  if (!device) return;
  if (!InGame()) { CsOverlayCharSelect(device); return; } // Zeal character_select explore loc text
  if (FAILED(device->BeginScene())) return;
  DWORD saved = CaptureDeviceStateBlock(device);
  if (!saved) { device->EndScene(); return; }
  D3DVIEWPORT8 view{};
  if (FAILED(device->GetViewport(&view)) || !canvas.Init(device)) {
    device->ApplyStateBlock(saved);
    device->EndScene();
    return;
  }
  hudViewW = float(view.Width); hudViewH = float(view.Height);
  canvas.circleSegments = Tuning().circleSegments;
  canvas.Begin();
  DrawHudOverlay(device, device);
  canvas.Flush();
  device->ApplyStateBlock(saved);
  device->EndScene();
}
void HudOnDeviceReset() {
  ReleaseRingTextures(); // DEFAULT-pool ring textures cannot survive Reset
  g_tagArrows.reset(); // Zeal TagArrows buffers are DEFAULT-pool too
}
int ClassifyAdvChannel(std::string_view raw) {
  std::string low;
  low.reserve(raw.size());
  for (char c : raw) low += char(std::tolower(static_cast<unsigned char>(c)));
  auto has = [&](std::string_view needle) { return low.find(needle) != std::string::npos; };
  { // chat-channel tells: "X tells <Channel>:<n>, '...'" (General/LFG/Ports/custom)
    const auto chanTell = [&]() {
      std::size_t pos = low.find(" tells ");
      std::size_t skip = 7;
      if (pos == std::string::npos) { pos = low.find(" tell "); skip = 6; }
      if (pos == std::string::npos) return false;
      std::size_t i = pos + skip;
      std::size_t j = i;
      while (j < low.size() && std::isalpha(static_cast<unsigned char>(low[j]))) ++j;
      if (j == i || j >= low.size() || low[j] != ':') return false;
      if (j + 1 >= low.size() || !std::isdigit(static_cast<unsigned char>(low[j + 1]))) return false;
      return true;
    };
    if (chanTell()) return AdvChannels;
  }
  if (!hud::ParseTellSender(raw).empty() || has(" tells you") || has(" told you") ||
      has(" says to you") || low.rfind("you tell", 0) == 0)
    return AdvTell;
  if (has("out of character") || has("auction") || has(" shout,") || has(" shouts,") || has("shout:"))
    return AdvPublic; // /shout: others print "X shouts, '...'", your own echo "You shout, '...'"
  if (has("to guild") || has("[guild]") || has("guild:"))
    return AdvGuild;
  if (has("to group") || has("to raid") || has("group:") || has("raid:"))
    return AdvGroupRaid;
  std::string spk, msg;
  if (hud::ParseSayChatLine(raw, spk, msg)) return AdvSay;
  return AdvOther; // emotes land here too; the Emote slot is now the Crosstalk tab
}
// Tab assignment by DspChat color code (base code, or echo code for your own
// lines) is exact where text patterns are not: e.g. guild/group phrasings
// like "tells the guild" / "says to your party" defeated the string rules.
bool AdvChannelForColorCode(int code, int& channel) {
  switch (code) {
    case 256: case 307: channel = AdvSay; return true;       // Say / Say echo
    case 257: case 308: channel = AdvTell; return true;      // Tell / Tell echo
    case 258: case 309: case 327: channel = AdvGroupRaid; return true; // Group, Group echo, Raid say
    case 259: case 310: channel = AdvGuild; return true;     // Guild / Guild echo
    case 260: case 261: case 262:                            // OOC, Auction, Shout
    case 311: case 312: case 313: channel = AdvPublic; return true;    // their echoes
    // 263/314 (Emote) deliberately unmapped: emotes fall through to Other.
    case 290: case 291: case 292: case 293: case 294: case 295: case 296: case 297: case 298: case 299: case 300:
    case 315: case 316: case 317: case 318: case 319: case 320: case 321: case 322: case 323: case 324:
      channel = AdvChannels; return true; // chat channel system/CHAT_1..10 + echoes
    default: return false;
  }
}
// Player-defined chat colors: the DspChat color code selects a [TextColors]
// User_N entry in eqclient.ini (User_1 = code 256 Say, User_2 = 257 Tell,
// User_3 = 258 Group, User_4 = 259 Guild, User_5 = 260 OOC, User_6 = 261
// Auction, User_7 = 262 Shout, User_8 = 263 Emote, ...; n = code - 255).
// The Options menu rewrites eqclient.ini, so reload when its mtime changes.
std::array<std::uint32_t, 99> advUserColors{};
std::array<bool, 99> advUserColorPresent{};
bool advColorsTried = false;
ULONGLONG advColorsLastCheck = 0;
std::filesystem::file_time_type advColorsMtime{};
bool advColorsHasMtime = false;
void EnsureAdvChatColorsLoaded() {
  const ULONGLONG now = GetTickCount64();
  if (advColorsTried && now - advColorsLastCheck < 2000) return;
  advColorsLastCheck = now;
  const auto path = SpellGameDirectory() / L"eqclient.ini";
  std::error_code ec;
  const auto mtime = std::filesystem::last_write_time(path, ec);
  if (advColorsTried && !ec && advColorsHasMtime && mtime == advColorsMtime) return;
  advColorsTried = true;
  if (!ec) { advColorsMtime = mtime; advColorsHasMtime = true; }
  for (int n = 1; n <= 99; ++n) {
    auto readPart = [&](const wchar_t* part) -> int {
      // No swprintf: Wine's msvcrt swprintf truncates the key ("User_7_R").
      const std::wstring key = L"User_" + std::to_wstring(n) + L"_" + part;
      return GetPrivateProfileIntW(L"TextColors", key.c_str(), -1, path.c_str());
    };
    const int r = readPart(L"Red"), g = readPart(L"Green"), b = readPart(L"Blue");
    std::size_t i = std::size_t(n - 1);
    if (r >= 0 && g >= 0 && b >= 0) {
      advUserColors[i] = ((std::uint32_t(r) & 0xff) << 16) | ((std::uint32_t(g) & 0xff) << 8) |
                         (std::uint32_t(b) & 0xff);
      advUserColorPresent[i] = true;
    } else {
      advUserColors[i] = 0;
      advUserColorPresent[i] = false;
    }
  }
}
std::uint32_t AdvPlayerChatColor(int chatColor) {
  // TAKP native rules (color resolver at 0x4116b8):
  //  code > 255: User_(code-255) from eqclient.ini [TextColors]; a missing or
  //    all-zero slot substitutes 0xF0F0F0 (light gray).
  //  code <= 255: hardcoded basic palette switch (0/9 light, 10 lighter,
  //    12/8 grays, 2/14 greens, 4/16 blues, 6 magenta, 13 red, 15 yellow,
  //    18 cyan, 20 black, everything else dark gray 0x606060).
  if (chatColor >= 256) {
    const int idx = chatColor - 256;
    if (idx < 0 || idx > 0x47) return 0xfff0f0f0u;
    EnsureAdvChatColorsLoaded();
    if (!advUserColorPresent[std::size_t(idx)]) return 0xfff0f0f0u;
    const std::uint32_t rgb = advUserColors[std::size_t(idx)];
    return rgb ? (0xff000000u | rgb) : 0xfff0f0f0u;
  }
  switch (chatColor) {
    case 0: case 9: return 0xfff0f0f0u;
    case 2: return 0xff008000u;
    case 4: return 0xff000080u;
    case 6: return 0xfff000f0u;
    case 8: return 0xff808080u;
    case 10: return 0xffe0e0e0u;
    case 12: return 0xffa0a0a0u;
    case 13: return 0xfff00000u;
    case 14: return 0xff00f000u;
    case 15: return 0xfff0f000u;
    case 16: return 0xff0000f0u;
    case 18: return 0xff00f0f0u;
    case 20: return 0xff000000u;
    default: return 0xff606060u;
  }
}
// Crosstalk (cross-server relay chat): "/ct <message>" sends to the relay
// (tools/crosstalk_relay.py); received lines land in the Crosstalk tab
// (AdvEmote slot) as "<server>:<player> <text>", remote senders in orange.
std::string CrosstalkOwnName() {
  PlayerSnapshot player;
  const auto* state = GetClientState();
  if (state && state->GetPlayerSnapshot(player) && player.nameValid) {
    std::string name = player.name;
    const std::size_t sp = name.find(' ');
    if (sp != std::string::npos) name.resize(sp);
    if (!name.empty()) return name;
  }
  for (const auto& e : hudSpawns) {
    if (e.id != localId) continue;
    std::string name = MercBaseName(e.name);
    const std::size_t sp = name.find(' ');
    if (sp != std::string::npos) name.resize(sp);
    return name;
  }
  return "";
}
std::string CrosstalkToken(std::string_view s) { // single wire token: spaces become '_'
  std::string t;
  for (char c : s) {
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
      if (!t.empty() && t.back() != '_') t += '_';
      continue;
    }
    if (static_cast<unsigned char>(c) < 32) continue;
    t += c;
  }
  while (!t.empty() && t.back() == '_') t.pop_back();
  return t;
}
std::string CrosstalkServerAlias(const std::string& s) {
  // Display/wire alias: Project Quarm's detected shortname is "pq.proj".
  return hud::LowerAscii(s) == "pq.proj" ? std::string("Quarm") : s;
}
std::string CrosstalkNormSrv(std::string s) { // compare server names ignoring '_' vs space
  s = hud::LowerAscii(s);
  for (char& c : s) if (c == '_') c = ' ';
  if (s == "pq.proj" || s == "pq proj") s = "quarm"; // alias-insensitive same-server comparison
  return s;
}
std::string CrosstalkServerShortName() {
  if (!cfg.crosstalkServer.empty()) return CrosstalkServerAlias(cfg.crosstalkServer);
  static std::string cachedFor;
  static std::string cachedServer;
  const std::string player = CrosstalkOwnName();
  if (player.empty()) return CrosstalkServerAlias(cachedServer);
  if (cachedFor == player) return CrosstalkServerAlias(cachedServer);
  cachedFor = player;
  cachedServer.clear();
  std::error_code ec;
  for (const auto& entry : std::filesystem::directory_iterator(SpellGameDirectory(), ec)) {
    if (ec) break;
    const std::string file = entry.path().filename().string();
    if (file.size() < 8 || file.compare(0, 3, "UI_") != 0) continue;
    const std::size_t us = file.find('_', 3);
    const std::size_t dot = file.rfind(".ini");
    if (us == std::string::npos || dot == std::string::npos || dot <= us + 1) continue;
    if (hud::LowerAscii(file.substr(3, us - 3)) != hud::LowerAscii(player)) continue;
    cachedServer = file.substr(us + 1, dot - us - 1);
    break;
  }
  return CrosstalkServerAlias(cachedServer);
}
void PushAdvChatLine(std::string text, int channel, std::uint32_t color,
                     std::string xtName = "", bool xtRemote = false) {
  advChatLines.push_back({std::move(text), channel, color, std::move(xtName), xtRemote});
  if (advChatStick) advChatScroll = 0; else advChatScroll++;
  if (advChatLines.size() > 1000) advChatLines.erase(advChatLines.begin(), advChatLines.begin() + (advChatLines.size() - 1000));
}
void PushCrosstalkLine(const std::string& srv, const std::string& name, const std::string& text) {
  std::string srvDisplay = CrosstalkServerAlias(srv);
  for (char& c : srvDisplay) if (c == ' ' || c == '\t') c = '_'; // match the wire form (Project_Lazarus)
  const std::string displayName = srvDisplay.empty() ? name : srvDisplay + ":" + name;
  const std::string own = CrosstalkServerShortName();
  const bool remote = !srv.empty() && CrosstalkNormSrv(srv) != CrosstalkNormSrv(own);
  PushAdvChatLine(HudTimestampedText((displayName + " " + text).c_str()), AdvEmote, AdvPlayerChatColor(290), displayName, remote);
}
bool g_xtWorkerActive = false;
std::string g_xtWorkerKey;
bool mainChatFiltersApplied = false;
std::string g_mainFilterDiag = "per-tab suppression in ChatHook";
void EnsureCrosstalkWorker() {
  if (!cfg.crosstalk || cfg.crosstalkRelay.empty()) {
    if (g_xtWorkerActive) { CrosstalkStop(); g_xtWorkerActive = false; g_xtWorkerKey.clear(); }
    return;
  }
  const std::string name = CrosstalkOwnName();
  if (name.empty()) return;
  const std::string srv = CrosstalkServerShortName();
  const std::string key = cfg.crosstalkRelay + "|" + name + "|" + srv;
  if (g_xtWorkerActive && g_xtWorkerKey == key) return;
  const std::string hello = "XT1 HELLO " + (srv.empty() ? std::string("-") : CrosstalkToken(srv)) +
                            " " + CrosstalkToken(name);
  CrosstalkStart(cfg.crosstalkRelay, hello);
  g_xtWorkerActive = true;
  g_xtWorkerKey = key;
}
void* TellFindWnd(const std::string& name);
void* TellCreateWindow(const std::string& name);
void TellRestoreState(void* wnd);
void TellPrintToWnd(void* wnd, short color, const std::string& text);
void TellUpdateRecent(const std::string& name);
extern std::unordered_map<std::string, std::vector<std::pair<short, std::string>>> tellCache;
void RecordXtellReplyTarget(const std::string& srvColonName) {
  // Mirror the game's reply-to slot so /reply and the reply key (R) target
  // this cross-server correspondent; submissions go through the
  // /tell <server>:<name> interception in HandleHudCommand.
  RecordTell(srvColonName);
  std::int32_t lastIdx = 0;
  const auto ia = VA(0x7cf0dc, 4);
  if (!ia || !Read(reinterpret_cast<void*>(ia), 0, lastIdx)) return;
  if (lastIdx < 0 || lastIdx >= 31) lastIdx = 0;
  const auto ra = VA(0x7ce45c + std::size_t(lastIdx) * 0x40, 64);
  if (!ra) return;
  char buf[64]{};
  const std::string clipped = srvColonName.substr(0, 63);
  std::memcpy(buf, clipped.data(), clipped.size());
  SIZE_T written = 0;
  WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(ra), buf, 64, &written);
}
std::map<std::string, ULONGLONG> xtellProbeDeadlines; // normSrv|lowername -> tick deadline
ULONGLONG g_lastXtellSendTick = 0; // last cross-server tell send (invalid-command filter window)
std::map<std::string, std::string> xtellProbeDisplay;   // key -> "Srv:Name" display form
std::string XtellProbeKey(const std::string& srv, const std::string& name) {
  return CrosstalkNormSrv(srv) + "|" + hud::LowerAscii(name);
}
void CrosstalkQueueProbe(const std::string& toSrv, const std::string& toName) {
  g_lastXtellSendTick = GetTickCount64();
  const std::string ownSrv = CrosstalkServerShortName();
  const std::string ownName = CrosstalkOwnName();
  if (CrosstalkNormSrv(toSrv) == CrosstalkNormSrv(ownSrv) &&
      hud::LowerAscii(toName) == hud::LowerAscii(ownName)) return; // self: no probe
  CrosstalkSendLine("XT1 MSG " + (ownSrv.empty() ? std::string("-") : CrosstalkToken(ownSrv)) +
                    " " + CrosstalkToken(ownName) + " %%" + CrosstalkToken(toSrv) + ":" + CrosstalkToken(toName));
  const std::string key = XtellProbeKey(toSrv, toName);
  xtellProbeDeadlines[key] = GetTickCount64() + 3000;
  xtellProbeDisplay[key] = CrosstalkServerAlias(toSrv) + ":" + toName;
}
void DrainCrosstalk() {
  EnsureCrosstalkWorker();
  std::string line;
  while (CrosstalkPopReceived(line)) {
    if (line.rfind("XT1 MSG ", 0) != 0) continue;
    std::istringstream iss(line.substr(8));
    std::string srv, name;
    iss >> srv >> name;
    std::string text;
    std::getline(iss, text);
    const std::size_t lead = text.find_first_not_of(" \t");
    if (lead != std::string::npos) text.erase(0, lead);
    if (name.empty() || text.empty()) continue;
    if (srv == "-") srv.clear();
    if (text.size() >= 2 && text[0] == '%' && text[1] == '%') {
      // Liveness probe/response: filtered from all chats. Probe addressed to
      // us -> reply ALIVE; ALIVE addressed to us -> clear pending offline note.
      const auto sp = text.find(' ');
      const std::string target = sp == std::string::npos ? text.substr(2) : text.substr(2, sp - 2);
      std::string pbody = sp == std::string::npos ? std::string() : text.substr(sp + 1);
      const auto plead = pbody.find_first_not_of(" \t");
      if (plead != std::string::npos) pbody.erase(0, plead);
      const auto colon = target.find(':');
      if (colon != std::string::npos) {
        const std::string toSrv = target.substr(0, colon), toName = target.substr(colon + 1);
        const std::string ownSrv = CrosstalkServerShortName();
        const std::string ownName = CrosstalkOwnName();
        const bool addressed = CrosstalkNormSrv(toSrv) == CrosstalkNormSrv(ownSrv) &&
                               hud::LowerAscii(toName) == hud::LowerAscii(ownName);
        if (addressed) {
          const bool isAliveReply = pbody.rfind("ALIVE", 0) == 0 || pbody.rfind("is alive", 0) == 0;
          if (isAliveReply) {
            xtellProbeDeadlines.erase(XtellProbeKey(srv, name));
            xtellProbeDisplay.erase(XtellProbeKey(srv, name));
          } else {
            const bool fromSelf = CrosstalkNormSrv(srv) == CrosstalkNormSrv(ownSrv) &&
                                  hud::LowerAscii(name) == hud::LowerAscii(ownName);
            if (!fromSelf) {
              CrosstalkSendLine("XT1 MSG " + (ownSrv.empty() ? std::string("-") : CrosstalkToken(ownSrv)) +
                                " " + CrosstalkToken(ownName) + " %%" + CrosstalkToken(srv) + ":" + CrosstalkToken(name) + " is alive");
            }
          }
        }
      }
      continue;
    }
    if (!text.empty() && text[0] == '@') {
      // Private cross-server tell: "@<server>:<name> <msg>". Never enters the
      // world (Crosstalk) tab; delivered to the Tell tab only when addressed
      // to this player on this server.
      const auto sp = text.find(' ');
      const std::string target = sp == std::string::npos ? text.substr(1) : text.substr(1, sp - 1);
      std::string pmsg = sp == std::string::npos ? std::string() : text.substr(sp + 1);
      const auto lead = pmsg.find_first_not_of(" \t");
      if (lead != std::string::npos) pmsg.erase(0, lead);
      const auto colon = target.find(':');
      if (colon == std::string::npos || pmsg.empty()) continue;
      std::string toSrv = target.substr(0, colon), toName = target.substr(colon + 1);
      for (char& c : toName) if (c == '_') c = ' ';
      const std::string ownSrv = CrosstalkServerShortName();
      const std::string ownName = CrosstalkOwnName();
      const bool addressed = CrosstalkNormSrv(toSrv) == CrosstalkNormSrv(ownSrv) &&
                             hud::LowerAscii(toName) == hud::LowerAscii(ownName);
      const bool fromSelf = CrosstalkNormSrv(srv) == CrosstalkNormSrv(ownSrv) &&
                            hud::LowerAscii(name) == hud::LowerAscii(ownName);
      if (addressed && !fromSelf) {
        const std::string srvDisp = CrosstalkServerAlias(srv);
        const std::string displayName = srvDisp.empty() ? name : srvDisp + ":" + name;
        const std::string lineText = HudTimestampedText((displayName + " tells you, '" + pmsg + "'").c_str());
        PushAdvChatLine(lineText, AdvTell, AdvPlayerChatColor(257), displayName);
        RecordXtellReplyTarget(displayName);
        { Guard guard; if (cfg.tellSound) PlayTellSound(); }
        bool twOn = false, hist = false;
        { Guard guard; twOn = cfg.tellWindowsEnabled; hist = cfg.tellWindowsHistory; }
        if (twOn) {
          TellUpdateRecent(name);
          void* tw = TellFindWnd(name);
          if (!tw) tw = TellCreateWindow(name);
          else TellRestoreState(tw);
          std::string winText = lineText;
          const auto wp = winText.find(displayName);
          if (wp != std::string::npos)
            winText = winText.substr(0, wp) + "<c \"#FFFF00\">" + displayName + "</c>" + winText.substr(wp + displayName.size());
          if (tw) TellPrintToWnd(tw, 257, winText);
          if (hist) tellCache[name].push_back({257, winText});
        }
      }
      continue;
    }
    PushCrosstalkLine(srv, name, text);
  }
  { // Offline notes for xtells whose probe got no ALIVE reply in 3s.
    const auto now = GetTickCount64();
    for (auto it = xtellProbeDeadlines.begin(); it != xtellProbeDeadlines.end();) {
      if (now < it->second) { ++it; continue; }
      const auto dit = xtellProbeDisplay.find(it->first);
      const std::string disp = dit != xtellProbeDisplay.end() ? dit->second : std::string();
      if (dit != xtellProbeDisplay.end()) xtellProbeDisplay.erase(dit);
      it = xtellProbeDeadlines.erase(it);
      if (!disp.empty()) {
        PushAdvChatLine(HudTimestampedText(("Crosstalk tells you, '" + disp + " appears to be offline'").c_str()),
                        AdvTell, AdvPlayerChatColor(257), "Crosstalk");
        { Guard guard; if (cfg.tellSound) PlayTellSound(); }
      }
    }
  }
}
bool CrosstalkTryServerTell(const char* text, std::string& reply) {
  // Cross-server tell: /tell <server>:<name> <msg> goes over the Crosstalk
  // relay with an "@<server>:<name>" marker so receiving clients filter it
  // out of the world tab and deliver it to the addressed player's Tell tab.
  Guard guard;
  const std::string_view view(text ? text : "");
  const auto sp1 = view.find_first_of(" \t");
  if (sp1 == std::string_view::npos) return false;
  const auto tstart = view.find_first_not_of(" \t", sp1);
  if (tstart == std::string_view::npos) return false;
  const auto tend = view.find_first_of(" \t", tstart);
  const std::string target(view.substr(tstart, tend == std::string_view::npos ? view.size() - tstart : tend - tstart));
  if (target.find(':') == std::string::npos) return false; // ordinary tell: let the game handle it
  std::string msg;
  if (tend != std::string_view::npos) {
    const auto mstart = view.find_first_not_of(" \t", tend);
    if (mstart != std::string_view::npos) msg = std::string(view.substr(mstart));
  }
  while (!msg.empty() && (msg.back() == ' ' || msg.back() == '\t' || msg.back() == '\r' || msg.back() == '\n')) msg.pop_back();
  const auto colon = target.find(':');
  const std::string toSrv = target.substr(0, colon), toName = target.substr(colon + 1);
  if (toSrv.empty() || toName.empty() || msg.empty()) {
    reply = "Usage: /tell <server>:<name> <message> (cross-server via Crosstalk)";
    return true;
  }
  if (!cfg.crosstalk) {
    reply = "Crosstalk is off. Enable it with /gusto ct on (relay: /gusto ct relay <host:port>).";
    return true;
  }
  if (cfg.crosstalkRelay.empty()) {
    reply = "Crosstalk relay not set. Use /gusto ct relay <host:port> first.";
    return true;
  }
  const std::string name = CrosstalkOwnName();
  if (name.empty()) {
    reply = "Crosstalk: not logged in yet.";
    return true;
  }
  for (char& c : msg) if (c == '\r' || c == '\n') c = ' ';
  EnsureCrosstalkWorker();
  const std::string srv = CrosstalkServerShortName();
  CrosstalkSendLine("XT1 MSG " + (srv.empty() ? std::string("-") : CrosstalkToken(srv)) +
                    " " + CrosstalkToken(name) + " @" + CrosstalkToken(toSrv) + ":" + CrosstalkToken(toName) + " " + msg);
  CrosstalkQueueProbe(toSrv, toName);
  const std::string echoName = CrosstalkServerAlias(toSrv) + ":" + toName;
  PushAdvChatLine(HudTimestampedText(("You tell " + echoName + ", '" + msg + "'").c_str()),
                  AdvTell, AdvPlayerChatColor(308), echoName);
  RecordXtellReplyTarget(echoName);
  return true;
}
bool HandleCrosstalkCommand(const char* text, std::string& reply) {
  Guard guard;
  std::string_view view(text ? text : "");
  std::string msg;
  const std::size_t sp = view.find_first_of(" \t");
  if (sp != std::string_view::npos) msg = std::string(view.substr(view.find_first_not_of(" \t", sp)));
  while (!msg.empty() && (msg.back() == ' ' || msg.back() == '\t' || msg.back() == '\r' || msg.back() == '\n')) msg.pop_back();
  if (msg.empty()) {
    reply = "Usage: /ct <message>  (Crosstalk: /gusto ct on|off|relay <host:port>|server <short>|status)";
    return true;
  }
  for (char& c : msg) if (c == '\r' || c == '\n') c = ' ';
  if (!cfg.crosstalk) {
    reply = "Crosstalk is off. Enable it with /gusto ct on (relay: /gusto ct relay <host:port>).";
    return true;
  }
  if (cfg.crosstalkRelay.empty()) {
    reply = "Crosstalk relay not set. Use /gusto ct relay <host:port> first.";
    return true;
  }
  const std::string name = CrosstalkOwnName();
  if (name.empty()) {
    reply = "Crosstalk: not logged in yet.";
    return true;
  }
  if (!msg.empty() && msg[0] == '@') {
    // /ct @<server>:<name> <msg>: private cross-server tell (same wire form
    // as /tell <server>:<name> <msg>).
    const auto spc = msg.find(' ');
    const std::string tgt = spc == std::string::npos ? msg.substr(1) : msg.substr(1, spc - 1);
    const auto colon2 = tgt.find(':');
    if (colon2 != std::string::npos && colon2 > 0 && colon2 + 1 < tgt.size()) {
      std::string pmsg = spc == std::string::npos ? std::string() : msg.substr(spc + 1);
      const auto pleed = pmsg.find_first_not_of(" \t");
      if (pleed != std::string::npos) pmsg.erase(0, pleed);
      if (!pmsg.empty()) {
        EnsureCrosstalkWorker();
        const std::string srv2 = CrosstalkServerShortName();
        const std::string toSrv = tgt.substr(0, colon2), toName = tgt.substr(colon2 + 1);
        CrosstalkSendLine("XT1 MSG " + (srv2.empty() ? std::string("-") : CrosstalkToken(srv2)) +
                          " " + CrosstalkToken(name) + " @" + CrosstalkToken(toSrv) + ":" + CrosstalkToken(toName) + " " + pmsg);
        CrosstalkQueueProbe(toSrv, toName);
        const std::string echoName2 = CrosstalkServerAlias(toSrv) + ":" + toName;
        PushAdvChatLine(HudTimestampedText(("You tell " + echoName2 + ", '" + pmsg + "'").c_str()),
                        AdvTell, AdvPlayerChatColor(308), echoName2);
        RecordXtellReplyTarget(echoName2);
        return true;
      }
    }
  }
  EnsureCrosstalkWorker();
  const std::string srv = CrosstalkServerShortName();
  CrosstalkSendLine("XT1 MSG " + (srv.empty() ? std::string("-") : CrosstalkToken(srv)) +
                    " " + CrosstalkToken(name) + " " + msg);
  PushCrosstalkLine(srv, name, msg); // local echo in the Crosstalk tab
  return true;
}
bool AdvEndsWithSoundExt(std::string_view s) {
  while (!s.empty() && std::strchr(".,;:!?)]}\"'", s.back())) s.remove_suffix(1);
  std::string low;
  for (char c : s) low += char(std::tolower(static_cast<unsigned char>(c)));
  auto ends = [&](std::string_view suf) { return low.size() >= suf.size() && low.compare(low.size() - suf.size(), suf.size(), suf) == 0; };
  return ends(".wav") || ends(".mp3") || ends(".ogg") || ends(".flac");
}
std::string AdvNormStem(std::string_view s) { // lowercase alnum only: hyphenated and one-word forms match equally
  std::string o;
  for (char c : s) {
    if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) o += c;
  }
  return o;
}
bool AdvIsSndPrefixToken(const std::string& s, std::string* fileOut = nullptr) {
  std::string t = s;
  while (!t.empty() && std::strchr(".,;:!?)]}}\"'", t.back())) t.pop_back();
  while (!t.empty() && (t.front() == '\'' || t.front() == '"' || t.front() == '[' || t.front() == '(')) t.erase(t.begin()); // own-say echo quotes the whole line: 'snd:name'
  if (t.size() < 5) return false;
  std::string low4 = t.substr(0, 4);
  for (char& c : low4) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
  if (low4 != "snd:") return false;
  const std::string slow = AdvNormStem(t.substr(4));
  EnsureAdvSoundsLoaded();
  for (const auto& f : advSoundFiles) {
    const size_t dot = f.rfind('.');
    if (AdvNormStem(dot == std::string::npos ? f : f.substr(0, dot)) == slow) { if (fileOut) *fileOut = f; return true; }
  }
  return false;
}
void EnsureAdvSoundsLoaded() {
  if (advSoundsTried) return;
  advSoundsTried = true;
  std::error_code ec;
  const auto dir = SpellGameDirectory() / L"gusto-sounds";
  for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
    if (!e.is_regular_file(ec)) continue;
    std::string name = e.path().filename().string();
    if (AdvEndsWithSoundExt(name)) advSoundFiles.push_back(name);
  }
  std::sort(advSoundFiles.begin(), advSoundFiles.end());
}
void EnsureAdvEmoteNames() {
  if (advEmoteTried) return;
  advEmoteTried = true;
  EnsureEmoticonsLoaded();
  advEmoteNames.reserve(bubbleEmoticons.size());
  for (const auto& kv : bubbleEmoticons) advEmoteNames.push_back(kv.first);
  std::sort(advEmoteNames.begin(), advEmoteNames.end());
}
void AdvReloadSounds() {
  advSoundsTried = false;
  advSoundFiles.clear();
  EnsureAdvSoundsLoaded();
  std::error_code ec;
  advSoundsDirStamp = std::filesystem::last_write_time(SpellGameDirectory() / L"gusto-sounds", ec);
  advSoundsStampValid = !ec;
}
void AdvReloadEmotes() {
  advEmoteTried = false;
  advEmoteNames.clear();
  emoticonsLoadTried = false;
  bubbleEmoticons.clear();
  EnsureAdvEmoteNames();
  std::error_code ec;
  advEmotesDirStamp = std::filesystem::last_write_time(SpellGameDirectory() / L"gusto-emoticons", ec);
  advEmotesStampValid = !ec;
}
void AdvMaybeReloadSounds() {
  if (!advSoundsTried) { AdvReloadSounds(); return; }
  std::error_code ec;
  const auto st = std::filesystem::last_write_time(SpellGameDirectory() / L"gusto-sounds", ec);
  if (!ec && advSoundsStampValid && st != advSoundsDirStamp) AdvReloadSounds();
  else if (!ec && !advSoundsStampValid) { advSoundsDirStamp = st; advSoundsStampValid = true; }
}
void AdvMaybeReloadEmotes() {
  if (!advEmoteTried) { AdvReloadEmotes(); return; }
  std::error_code ec;
  const auto st = std::filesystem::last_write_time(SpellGameDirectory() / L"gusto-emoticons", ec);
  if (!ec && advEmotesStampValid && st != advEmotesDirStamp) AdvReloadEmotes();
  else if (!ec && !advEmotesStampValid) { advEmotesDirStamp = st; advEmotesStampValid = true; }
}
bool AdvIsSoundToken(const std::string& s) { return AdvEndsWithSoundExt(s) || AdvIsSndPrefixToken(s); }
std::string AdvResolveSoundToken(const std::string& body) {
  std::string file;
  if (AdvIsSndPrefixToken(body, &file)) return file;
  if (AdvEndsWithSoundExt(body)) {
    std::string t = body;
    while (!t.empty() && std::strchr(".,;:!?)]}}\"'", t.back())) t.pop_back();
    return t;
  }
  EnsureAdvSoundsLoaded();
  const std::string slow = AdvNormStem(body);
  for (const auto& f : advSoundFiles) {
    const size_t dot = f.rfind('.');
    if (AdvNormStem(dot == std::string::npos ? f : f.substr(0, dot)) == slow) return f;
  }
  return "";
}
bool AdvIsUrlToken(const std::string& s) {
  std::string low;
  for (char c : s) low += char(std::tolower(static_cast<unsigned char>(c)));
  while (!low.empty() && (low.back() == '.' || low.back() == ',' || low.back() == ';' ||
         low.back() == ':' || low.back() == '!' || low.back() == '?' ||
         low.back() == ')' || low.back() == ']' || low.back() == '}'))
    low.pop_back();
  // Strip leading quotes/brackets so 'www.x.com' or (https://...) classify.
  std::size_t begin = 0;
  while (begin < low.size() && std::strchr("\"'([{<", low[begin])) ++begin;
  if (begin) low = low.substr(begin);
  if (low.rfind("http://", 0) == 0 || low.rfind("https://", 0) == 0 || low.rfind("www.", 0) == 0)
    return true;
  // Bare domain like example.com or sub.example.org/path (any alphabetic TLD of 2+ chars)
  const std::size_t slash = low.find('/');
  const std::string host = low.substr(0, slash);
  const std::size_t lastDot = host.rfind('.');
  if (lastDot == std::string::npos || lastDot == 0 || lastDot + 1 >= host.size()) return false;
  for (char c : host)
    if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' || c == '_')) return false;
  if (host.front() == '.' || host.back() == '.' || host.find("..") != std::string::npos) return false; // empty label (e.g. pet text "Master..calming")
  const std::string tld = host.substr(lastDot + 1);
  if (tld.size() < 2) return false;
  for (char c : tld)
    if (!std::isalpha(static_cast<unsigned char>(c))) return false;
  return true;
}
// Split plain text into word tokens, classifying http(s)/www links and sound files.
std::vector<hud::ChatBubbleSegment> AdvLinkifyPlain(const std::string& text) {
  std::vector<hud::ChatBubbleSegment> out;
  std::size_t i = 0;
  auto flushWord = [&](const std::string& word) {
    if (word.empty()) return;
    {
      hud::ChatBubbleSegment seg;
      seg.text = word;
      out.push_back(seg);
    }
  };
  while (i < text.size()) {
    std::size_t j = i;
    while (j < text.size() && text[j] != ' ' && text[j] != '\t') ++j;
    flushWord(text.substr(i, j - i));
    i = j;
    while (i < text.size() && (text[i] == ' ' || text[i] == '\t')) ++i;
    if (i < text.size()) { hud::ChatBubbleSegment sp; sp.text = " "; out.push_back(sp); }
  }
  return out;
}
std::vector<hud::ChatBubbleSegment> AdvExpandSegments(const std::string& raw) {
  std::vector<hud::ChatBubbleSegment> out;
  for (const auto& seg : hud::ParseBubbleSegments(raw)) {
    if (!seg.link && !seg.dialog && !seg.emoticon) {
      auto parts = AdvLinkifyPlain(seg.text);
      out.insert(out.end(), parts.begin(), parts.end());
    } else out.push_back(seg);
  }
  return out;
}
float AdvTokenWidth(const hud::ChatBubbleSegment& tok, float s) {
  if (tok.emoticon) {
    if (const BubbleEmoticon* emo = FindBubbleEmoticon(tok.body)) {
      const float eh = BubbleFontHeightPx(0, s) * 1.15f * cfg.advChatEmoticonScale;
      return std::clamp(eh * float(emo->w) / float(std::max(1, emo->h)), eh * 0.6f, eh * 4.f);
    }
  }
  {
    const std::string& src = !tok.body.empty() ? tok.body : tok.text;
    const float btnW = BubbleFontHeightPx(0, s) * 1.15f * cfg.advChatEmoticonScale; // button sized like adv emoticons
    if (AdvIsSndPrefixToken(src) || (tok.emoticon && AdvIsSndPrefixToken("snd:" + tok.body)))
      return btnW; // snd:name / :name: codes are filtered out - button only, no text
    if (AdvIsSoundToken(src))
      return btnW + 4 * s + canvas.Width(tok.text, 0, s); // play button + filename
  }
  return canvas.Width(tok.text, 0, s);
}
// Wrap preserving segment identity (WrapBubbleSegments drops body/stml on
// plain tokens, which would kill url/sound click data). Plain long tokens
// are split by character only when a single token exceeds the line width.
std::vector<std::vector<hud::ChatBubbleSegment>> AdvWrapSegments(
    const std::vector<hud::ChatBubbleSegment>& segs, float maxW, float s) {
  std::vector<std::vector<hud::ChatBubbleSegment>> lines;
  std::vector<hud::ChatBubbleSegment> cur;
  float curW = 0;
  const float spaceW = canvas.Width(" ", 0, s);
  auto pushLine = [&]() {
    if (!cur.empty()) { lines.push_back(cur); cur.clear(); curW = 0; }
  };
  for (const auto& seg : segs) {
    if (seg.text.empty()) continue;
    // Split plain (non-link/dialog/emoticon) segments into words, preserving seg fields.
    std::vector<hud::ChatBubbleSegment> toks;
    const bool hasSep = seg.text.find_first_of(" \t") != std::string::npos;
    if (seg.link || seg.dialog || seg.emoticon || !hasSep ||
        seg.text.find_first_not_of(" \t") == std::string::npos) {
      toks.push_back(seg); // whole token, or a preserved space-only token
    } else {
      std::size_t i = 0;
      while (i < seg.text.size()) {
        while (i < seg.text.size() && (seg.text[i] == ' ' || seg.text[i] == '\t')) ++i;
        std::size_t j = i;
        while (j < seg.text.size() && seg.text[j] != ' ' && seg.text[j] != '\t') ++j;
        if (j > i) {
          hud::ChatBubbleSegment w = seg;
          w.text = seg.text.substr(i, j - i);
          toks.push_back(w);
        }
        i = j;
      }
    }
    for (auto& tok : toks) {
      float tw = AdvTokenWidth(tok, s);
      if (!cur.empty() && curW + spaceW + tw > maxW) pushLine();
      if (!cur.empty()) curW += spaceW;
      cur.push_back(tok);
      curW += tw;
    }
  }
  pushLine();
  return lines;
}
struct AdvAnimRect { std::string file; int x = 0, y = 0, w = 0, h = 0; bool valid = false; };
struct AdvUiTex { IDirect3DTexture8* tex = nullptr; std::uint32_t w = 0, h = 0; };
std::map<std::string, AdvUiTex> advUiTexCache;
std::map<std::string, AdvAnimRect> advAnimMap;
struct AdvBorderNames { std::string tl, t, tr, rt, r, rb, br, b, bl, lt, l, lb; };
AdvBorderNames advBorderDef, advBorderInner;
std::string advBgDarkFile = "wnd_bg_dark_rock.tga", advGutterFile = "scrollbar_gutter.tga";
std::uint32_t advGutterTint = 0xff808080u;
std::string advTitleL = "A_WindowTitleLeft", advTitleM = "A_WindowTitleMiddle", advTitleR = "A_WindowTitleRight";
std::string advCloseN = "A_CloseBtnNormal", advCloseF = "A_CloseBtnFlyby";
std::string advMinN = "A_MinimizeBtnNormal", advMinF = "A_MinimizeBtnFlyby";
std::string advVsbUp = "A_VSBUpNormal", advVsbDown = "A_VSBDownNormal";
std::string advVsbThT = "A_VSBThumbTop", advVsbThM = "A_VSBThumbMiddle", advVsbThB = "A_VSBThumbBottom";
int advOutLeft = 2, advOutTop = 3, advOutRight = 2, advInLeft = 2, advInBottom = 1, advInTopFromBottom = 21;
bool advUiReady = false, advUiTried = false;
std::string advSkinFolder; // active UISkin folder name (eqclient.ini [Defaults] UISkin), empty = default
std::string AdvReadSkinFile(const wchar_t* name) {
  const std::filesystem::path base = SpellGameDirectory() / L"uifiles";
  std::filesystem::path path = base / L"default" / name;
  if (!advSkinFolder.empty()) {
    const std::filesystem::path skinPath = base / std::wstring(advSkinFolder.begin(), advSkinFolder.end()) / name;
    std::ifstream skinIn(skinPath, std::ios::binary);
    if (skinIn) return std::string((std::istreambuf_iterator<char>(skinIn)), {});
  }
  std::ifstream in(path, std::ios::binary);
  if (!in) return {};
  return std::string((std::istreambuf_iterator<char>(in)), {});
}
std::string AdvXmlSectionItem(const std::string& src, const std::string& tag, const std::string& item,
                              const std::string& closeTag) {
  // Like AdvXmlSection but matches <tag item = "name"> with any spacing around '='.
  const std::string pat = "<" + tag;
  std::size_t pos = 0;
  while (true) {
    const std::size_t a = src.find(pat, pos);
    if (a == std::string::npos) return {};
    const std::size_t gt = src.find('>', a);
    if (gt == std::string::npos) return {};
    const std::string attrs = src.substr(a, gt - a);
    const std::size_t ip = attrs.find("item");
    bool match = false;
    if (ip != std::string::npos) {
      const std::size_t q1 = attrs.find('"', ip);
      if (q1 != std::string::npos) {
        const std::size_t q2 = attrs.find('"', q1 + 1);
        if (q2 != std::string::npos) match = attrs.substr(q1 + 1, q2 - q1 - 1) == item;
      }
    }
    if (match) {
      const std::size_t b = src.find(closeTag, gt);
      if (b == std::string::npos) return {};
      return src.substr(a, b + closeTag.size() - a);
    }
    pos = a + pat.size();
  }
}
std::string AdvXmlSection(const std::string& src, const std::string& open, const std::string& close) {
  const std::size_t a = src.find(open);
  if (a == std::string::npos) return {};
  const std::size_t b = src.find(close, a + open.size());
  if (b == std::string::npos) return {};
  return src.substr(a, b + close.size() - a);
}
std::string AdvXmlTag(const std::string& sec, const std::string& tag) {
  const std::string open = "<" + tag + ">", close = "</" + tag + ">";
  const std::size_t a = sec.find(open);
  if (a == std::string::npos) return {};
  const std::size_t b = sec.find(close, a + open.size());
  if (b == std::string::npos) return {};
  std::string v = sec.substr(a + open.size(), b - a - open.size());
  const std::size_t s0 = v.find_first_not_of(" \t\r\n");
  const std::size_t s1 = v.find_last_not_of(" \t\r\n");
  return s0 == std::string::npos ? std::string() : v.substr(s0, s1 - s0 + 1);
}
int AdvXmlTagInt(const std::string& sec, const std::string& tag, int def) {
  const std::string v = AdvXmlTag(sec, tag);
  if (v.empty()) return def;
  try { return std::stoi(v); } catch (...) { return def; }
}
AdvBorderNames AdvParseBorder(const std::string& tpl) {
  AdvBorderNames b;
  const std::string sec = AdvXmlSection(tpl, "<Border>", "</Border>");
  if (sec.empty()) return b;
  b.tl = AdvXmlTag(sec, "TopLeft"); b.t = AdvXmlTag(sec, "Top"); b.tr = AdvXmlTag(sec, "TopRight");
  b.rt = AdvXmlTag(sec, "RightTop"); b.r = AdvXmlTag(sec, "Right"); b.rb = AdvXmlTag(sec, "RightBottom");
  b.br = AdvXmlTag(sec, "BottomRight"); b.b = AdvXmlTag(sec, "Bottom"); b.bl = AdvXmlTag(sec, "BottomLeft");
  b.lt = AdvXmlTag(sec, "LeftTop"); b.l = AdvXmlTag(sec, "Left"); b.lb = AdvXmlTag(sec, "LeftBottom");
  return b;
}
void AdvCycleSkin(int dir) {
  const int total = 3 + int(AdvSkinFolders().size());
  int m = cfg.advChatSkinMode + (dir > 0 ? 1 : -1);
  m = ((m % total) + total) % total;
  cfg.advChatSkinMode = m;
  cfg.advChatCharcoal = m == 2;
  for (auto& kv : advUiTexCache) if (kv.second.tex) kv.second.tex->Release();
  advUiTexCache.clear();
  advAnimMap.clear();
  advUiTried = false;
  advUiReady = false;
  Save();
}
std::string AdvActiveSkinName() {
  static std::string cached;
  static bool done = false;
  if (!done) {
    done = true;
    wchar_t buf[128]{};
    const auto iniPath = SpellGameDirectory() / L"eqclient.ini";
    if (GetPrivateProfileStringW(L"Defaults", L"UISkin", L"", buf, 128, iniPath.c_str()) && buf[0]) {
      for (wchar_t c : buf) { if (!c) break; cached.push_back(c < 128 ? char(c) : ' '); }
    }
  }
  return cached;
}
const std::vector<std::string>& AdvSkinFolders() {
  static std::vector<std::string> folders;
  static bool built = false;
  if (!built) {
    built = true;
    const std::string activeLow = hud::LowerAscii(AdvActiveSkinName());
    std::error_code ec;
    const auto base = SpellGameDirectory() / L"uifiles";
    for (const auto& e : std::filesystem::directory_iterator(base, ec)) {
      if (ec) break;
      if (!e.is_directory(ec)) continue;
      const std::string nm = e.path().filename().string();
      const std::string low = hud::LowerAscii(nm);
      if (low == "default" || low == activeLow) continue; // covered by modes 1 and 0
      bool hasTpl = std::filesystem::is_regular_file(e.path() / L"EQUI_Templates.xml", ec);
      bool hasAnim = std::filesystem::is_regular_file(e.path() / L"EQUI_Animations.xml", ec);
      if (hasTpl || hasAnim) folders.push_back(nm);
    }
    std::sort(folders.begin(), folders.end(),
              [](const std::string& a, const std::string& b) { return hud::LowerAscii(a) < hud::LowerAscii(b); });
  }
  return folders;
}
void AdvLoadUiSkin() {
  if (advUiTried) return;
  advUiTried = true;
  // Mode 0: active UISkin folder (eqclient.ini) with default fallback.
  // Mode 1: stock default UI only. Mode 2: no skin (flat draw ignores pieces).
  advSkinFolder.clear();
  if (cfg.advChatSkinMode == 0) {
    advSkinFolder = AdvActiveSkinName();
    if (advSkinFolder == "default") advSkinFolder.clear();
  } else if (cfg.advChatSkinMode >= 3) {
    const auto& fl = AdvSkinFolders();
    if (cfg.advChatSkinMode - 3 < int(fl.size())) advSkinFolder = fl[cfg.advChatSkinMode - 3];
  }
  const std::string tpl = AdvReadSkinFile(L"EQUI_Templates.xml");
  const std::string anim = AdvReadSkinFile(L"EQUI_Animations.xml");
  const std::string chat = AdvReadSkinFile(L"EQUI_ChatWindow.xml");
  if (tpl.empty() || anim.empty()) return;
  const std::string def2 = AdvXmlSectionItem(tpl, "WindowDrawTemplate", "WDT_Def2", "</WindowDrawTemplate>");
  const std::string inner = AdvXmlSectionItem(tpl, "WindowDrawTemplate", "WDT_Inner", "</WindowDrawTemplate>");
  if (def2.empty() || inner.empty()) return;
  if (const std::string bg = AdvXmlTag(def2, "Background"); !bg.empty()) advBgDarkFile = bg;
  advBorderDef = AdvParseBorder(def2);
  advBorderInner = AdvParseBorder(inner);
  const std::string title = AdvXmlSection(def2, "<Titlebar>", "</Titlebar>");
  if (!title.empty()) {
    if (auto v = AdvXmlTag(title, "Left"); !v.empty()) advTitleL = v;
    if (auto v = AdvXmlTag(title, "Middle"); !v.empty()) advTitleM = v;
    if (auto v = AdvXmlTag(title, "Right"); !v.empty()) advTitleR = v;
  }
  const std::string closeSec = AdvXmlSection(def2, "<CloseBox>", "</CloseBox>");
  if (!closeSec.empty()) {
    if (auto v = AdvXmlTag(closeSec, "Normal"); !v.empty()) advCloseN = v;
    if (auto v = AdvXmlTag(closeSec, "Flyby"); !v.empty()) advCloseF = v;
  }
  const std::string minSec = AdvXmlSection(def2, "<MinimizeBox>", "</MinimizeBox>");
  if (!minSec.empty()) {
    if (auto v = AdvXmlTag(minSec, "Normal"); !v.empty()) advMinN = v;
    if (auto v = AdvXmlTag(minSec, "Flyby"); !v.empty()) advMinF = v;
  }
  const std::string vsb = AdvXmlSection(def2, "<VSBTemplate>", "</VSBTemplate>");
  if (!vsb.empty()) {
    const std::string up = AdvXmlSection(vsb, "<UpButton>", "</UpButton>");
    const std::string down = AdvXmlSection(vsb, "<DownButton>", "</DownButton>");
    const std::string thumb = AdvXmlSection(vsb, "<Thumb>", "</Thumb>");
    if (auto v = AdvXmlTag(up, "Normal"); !v.empty()) advVsbUp = v;
    if (auto v = AdvXmlTag(down, "Normal"); !v.empty()) advVsbDown = v;
    if (auto v = AdvXmlTag(thumb, "Top"); !v.empty()) advVsbThT = v;
    if (auto v = AdvXmlTag(thumb, "Middle"); !v.empty()) advVsbThM = v;
    if (auto v = AdvXmlTag(thumb, "Bottom"); !v.empty()) advVsbThB = v;
    if (auto v = AdvXmlTag(vsb, "MiddleTextureInfo"); !v.empty()) advGutterFile = v;
    const std::string tint = AdvXmlSection(vsb, "<MiddleTint>", "</MiddleTint>");
    if (!tint.empty()) {
      const int a = AdvXmlTagInt(tint, "Alpha", 255), r = AdvXmlTagInt(tint, "R", 128),
                g = AdvXmlTagInt(tint, "G", 128), b = AdvXmlTagInt(tint, "B", 128);
      advGutterTint = (std::uint32_t(a) << 24) | (std::uint32_t(r) << 16) | (std::uint32_t(g) << 8) | std::uint32_t(b);
    }
  }
  std::vector<std::string> needed = {
    advBorderDef.tl, advBorderDef.t, advBorderDef.tr, advBorderDef.rt, advBorderDef.r, advBorderDef.rb,
    advBorderDef.br, advBorderDef.b, advBorderDef.bl, advBorderDef.lt, advBorderDef.l, advBorderDef.lb,
    advBorderInner.tl, advBorderInner.t, advBorderInner.tr, advBorderInner.r, advBorderInner.br,
    advBorderInner.b, advBorderInner.bl, advBorderInner.l,
    advTitleL, advTitleM, advTitleR, advCloseN, advCloseF, advMinN, advMinF,
    advVsbUp, advVsbDown, advVsbThT, advVsbThM, advVsbThB};
  std::sort(needed.begin(), needed.end());
  needed.erase(std::unique(needed.begin(), needed.end()), needed.end());
  for (const auto& name : needed) {
    if (name.empty()) continue;
    const std::string sec = AdvXmlSectionItem(anim, "Ui2DAnimation", name, "</Ui2DAnimation>");
    if (sec.empty()) continue;
    const std::string frames = AdvXmlSection(sec, "<Frames>", "</Frames>");
    if (frames.empty()) continue;
    AdvAnimRect r;
    r.file = AdvXmlTag(frames, "Texture");
    const std::string loc = AdvXmlSection(frames, "<Location>", "</Location>");
    const std::string size = AdvXmlSection(frames, "<Size>", "</Size>");
    r.x = AdvXmlTagInt(loc, "X", 0); r.y = AdvXmlTagInt(loc, "Y", 0);
    r.w = AdvXmlTagInt(size, "CX", 0); r.h = AdvXmlTagInt(size, "CY", 0);
    r.valid = !r.file.empty() && r.w > 0 && r.h > 0;
    if (r.valid) advAnimMap[name] = r;
  }
  if (!chat.empty()) {
    const std::string outSec = AdvXmlSectionItem(chat, "STMLbox", "CW_ChatOutput", "</STMLbox>");
    if (!outSec.empty()) {
      advOutLeft = AdvXmlTagInt(outSec, "LeftAnchorOffset", advOutLeft);
      advOutTop = AdvXmlTagInt(outSec, "TopAnchorOffset", advOutTop);
      advOutRight = AdvXmlTagInt(outSec, "RightAnchorOffset", advOutRight);
    }
    const std::string inSec = AdvXmlSectionItem(chat, "Editbox", "CW_ChatInput", "</Editbox>");
    if (!inSec.empty()) {
      advInLeft = AdvXmlTagInt(inSec, "LeftAnchorOffset", advInLeft);
      advInBottom = AdvXmlTagInt(inSec, "BottomAnchorOffset", advInBottom);
      advInTopFromBottom = AdvXmlTagInt(inSec, "TopAnchorOffset", advInTopFromBottom);
    }
  }
  advUiReady = !advBgDarkFile.empty() && advAnimMap.count(advBorderDef.tl) &&
               advAnimMap.count(advTitleM) && advAnimMap.count(advCloseN);
}
const AdvUiTex* LoadAdvUiTexture(const std::string& fileName) {
  if (auto it = advUiTexCache.find(fileName); it != advUiTexCache.end()) return &it->second;
  AdvUiTex entry;
  auto* device = canvas.Device();
  if (device && device->TestCooperativeLevel() == D3D_OK) {
    std::filesystem::path path = SpellGameDirectory() / L"uifiles" / L"default" /
        std::wstring(fileName.begin(), fileName.end());
    if (!advSkinFolder.empty()) {
      const std::filesystem::path skinPath = SpellGameDirectory() / L"uifiles" /
          std::wstring(advSkinFolder.begin(), advSkinFolder.end()) /
          std::wstring(fileName.begin(), fileName.end());
      std::ifstream skinIn(skinPath, std::ios::binary);
      if (skinIn) path = skinPath;
    }
    std::ifstream input(path, std::ios::binary);
    std::error_code ec;
    if (input && std::filesystem::file_size(path, ec) <= 8 * 1024 * 1024 && !ec) {
      std::vector<BYTE> data((std::istreambuf_iterator<char>(input)), {});
      std::uint32_t w = 0, h = 0;
      std::vector<std::uint32_t> pixels;
      if (DecodeRingTGA(data, w, h, pixels)) {
        auto pot = [](std::uint32_t v) { std::uint32_t q = 1; while (q < v && q < 65536) q <<= 1; return q; };
        const std::uint32_t pw = pot(w), ph = pot(h);
        IDirect3DTexture8* tex = nullptr;
        if (SUCCEEDED(device->CreateTexture(pw, ph, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &tex))) {
          D3DLOCKED_RECT locked{};
          if (SUCCEEDED(tex->LockRect(0, &locked, nullptr, 0))) {
            auto* rows = static_cast<std::uint32_t*>(locked.pBits);
            const size_t pitch = locked.Pitch / sizeof(std::uint32_t);
            for (std::uint32_t yy = 0; yy < ph; ++yy) {
              const std::uint32_t sy = std::min(yy, h - 1);
              for (std::uint32_t xx = 0; xx < pw; ++xx) {
                const std::uint32_t sx = std::min(xx, w - 1);
                rows[yy * pitch + xx] = pixels[size_t(sy) * w + sx];
              }
            }
            tex->UnlockRect(0);
            entry = {tex, pw, ph};
          } else tex->Release();
        }
      }
    }
  }
  auto [ins, _] = advUiTexCache.emplace(fileName, entry);
  return &ins->second;
}
bool AdvDrawTexRectI(const AdvUiTex* t, float x, float y, float w, float h, std::uint32_t tint,
                     float u0, float v0, float u1, float v1) {
  if (!t || !t->tex) return false;
  canvas.UseRingTexture(t->tex);
  auto qa = canvas.V(x, y, tint, u0, v0), qb = canvas.V(x + w, y, tint, u1, v0),
       qc = canvas.V(x, y + h, tint, u0, v1), qd = canvas.V(x + w, y + h, tint, u1, v1);
  canvas.Tri(qa, qb, qc);
  canvas.Tri(qb, qd, qc);
  canvas.UseRingTexture(nullptr);
  return true;
}
bool AdvDrawPiece(const std::string& name, float x, float y, float w, float h, std::uint32_t tint = 0xffffffffu, float inset = 0.5f) {
  if (auto it = advAnimMap.find(name); it != advAnimMap.end() && it->second.valid) {
    const AdvAnimRect& a = it->second;
    const AdvUiTex* t = LoadAdvUiTexture(a.file);
    if (t && t->tex && t->w && t->h) {
      // UV inset (half-texel by default, as EQ/emoticon draws do): without it,
      // LINEAR filtering bleeds neighboring sheet art into sprite edges as
      // dark fringe/lines. Larger insets trim fringe further (point caps).
      const float ins = std::min(inset, std::min(float(a.w), float(a.h)) * 0.25f);
      return AdvDrawTexRectI(t, x, y, w, h, tint,
                             (float(a.x) + ins) / float(t->w), (float(a.y) + ins) / float(t->h),
                             (float(a.x + a.w) - ins) / float(t->w), (float(a.y + a.h) - ins) / float(t->h));
    }
  }
  return false;
}
float AdvPieceW(const std::string& name, float def) {
  auto it = advAnimMap.find(name);
  return (it != advAnimMap.end() && it->second.valid) ? float(it->second.w) : def;
}
float AdvPieceH(const std::string& name, float def) {
  auto it = advAnimMap.find(name);
  return (it != advAnimMap.end() && it->second.valid) ? float(it->second.h) : def;
}
void AdvDrawBorder(const AdvBorderNames& b, float x, float y, float w, float h, std::uint32_t tint = 0xffffffffu) {
  const float tlw = AdvPieceW(b.tl, 13), tlh = AdvPieceH(b.tl, 2);
  const float trw = AdvPieceW(b.tr, 16), trh = AdvPieceH(b.tr, 2);
  const float blw = AdvPieceW(b.bl, 3), blh = AdvPieceH(b.bl, 2);
  const float brw = AdvPieceW(b.br, 2), brh = AdvPieceH(b.br, 2);
  const float topH = AdvPieceH(b.t, 2), botH = AdvPieceH(b.b, 2);
  const float leftW = AdvPieceW(b.l, 3), rightW = AdvPieceW(b.r, 2);
  const float ltH = AdvPieceH(b.lt, 38), rtH = AdvPieceH(b.rt, 38);
  const float lbH = AdvPieceH(b.lb, 2), rbH = AdvPieceH(b.rb, 2);
  // Corners
  AdvDrawPiece(b.tl, x, y, tlw, tlh, tint);
  AdvDrawPiece(b.tr, x + w - trw, y, trw, trh, tint);
  AdvDrawPiece(b.bl, x, y + h - blh, blw, blh, tint);
  AdvDrawPiece(b.br, x + w - brw, y + h - brh, brw, brh, tint);
  // Top/bottom edges stretched between corners
  AdvDrawPiece(b.t, x + tlw, y, std::max(0.f, w - tlw - trw), topH, tint);
  AdvDrawPiece(b.b, x + blw, y + h - botH, std::max(0.f, w - blw - brw), botH, tint);
  // Left edge: LeftTop segment, stretched Left, LeftBottom segment
  const float leftMidH = std::max(0.f, h - tlh - ltH - lbH - blh);
  AdvDrawPiece(b.lt, x, y + tlh, leftW, std::min(ltH, std::max(0.f, h - tlh - blh)), tint);
  AdvDrawPiece(b.l, x, y + tlh + ltH, leftW, leftMidH, tint);
  AdvDrawPiece(b.lb, x, y + h - blh - lbH, leftW, lbH, tint);
  // Right edge: RightTop segment, stretched Right, RightBottom segment
  const float rightMidH = std::max(0.f, h - trh - rtH - rbH - brh);
  AdvDrawPiece(b.rt, x + w - rightW, y + trh, rightW, std::min(rtH, std::max(0.f, h - trh - brh)), tint);
  AdvDrawPiece(b.r, x + w - rightW, y + trh + rtH, rightW, rightMidH, tint);
  AdvDrawPiece(b.rb, x + w - rightW, y + h - brh - rbH, rightW, rbH, tint);
}
IDirect3DTexture8* AdvPlayIconTexture(IDirect3DDevice8* device) {
  if (!device) return nullptr;
  if (advPlayIconTex && advPlayIconDevice == device) return advPlayIconTex;
  if (advPlayIconTex) { advPlayIconTex->Release(); advPlayIconTex = nullptr; advPlayIconDevice = nullptr; }
  if (!advPlayIconTried) {
    advPlayIconTried = true;
    static ULONG_PTR iconGdiToken = 0; // intentionally not shut down (process-lifetime)
    Gdiplus::GdiplusStartupInput iconIn;
    Gdiplus::GdiplusStartupOutput iconOut;
    if (Gdiplus::GdiplusStartup(&iconGdiToken, &iconIn, &iconOut) == Gdiplus::Ok) {
      const auto exeDir = SpellGameDirectory();
      const std::filesystem::path candidates[] = {
          exeDir / L"gusto-sounds" / L"play-icon.png",
          exeDir / L"play-icon.png",
      };
      for (const auto& path : candidates) {
        std::error_code ec;
        if (!std::filesystem::is_regular_file(path, ec)) continue;
        Gdiplus::Bitmap bmp(path.wstring().c_str(), FALSE);
        if (bmp.GetLastStatus() != Gdiplus::Ok) continue;
        const UINT fw = bmp.GetWidth(), fh = bmp.GetHeight();
        if (!fw || !fh || fw > 512 || fh > 512) continue;
        Gdiplus::Rect rect(0, 0, int(fw), int(fh));
        Gdiplus::BitmapData data{};
        if (bmp.LockBits(&rect, Gdiplus::ImageLockModeRead, PixelFormat32bppPARGB, &data) != Gdiplus::Ok) continue;
        advPlayIconPixels.assign(std::size_t(fw) * fh, 0);
        const auto* base = static_cast<const BYTE*>(data.Scan0);
        const long stride = data.Stride;
        for (UINT y = 0; y < fh; ++y) {
          const BYTE* row = stride >= 0 ? base + y * stride : base + long(fh - 1 - y) * stride;
          for (UINT x = 0; x < fw; ++x) {
            const std::uint32_t bgra = *reinterpret_cast<const std::uint32_t*>(row + x * 4);
            std::uint32_t a = (bgra >> 24) & 255, r = (bgra >> 16) & 255,
                          g = (bgra >> 8) & 255, b = bgra & 255;
            if (a && a < 255) { // PARGB -> straight alpha
              r = std::min(255u, r * 255 / a);
              g = std::min(255u, g * 255 / a);
              b = std::min(255u, b * 255 / a);
            }
            advPlayIconPixels[std::size_t(y) * fw + x] = (a << 24) | (r << 16) | (g << 8) | b;
          }
        }
        bmp.UnlockBits(&data);
        advPlayIconW = int(fw);
        advPlayIconH = int(fh);
        break;
      }
    }
  }
  if (!advPlayIconW || !advPlayIconH || advPlayIconPixels.empty()) return nullptr;
  if (device->TestCooperativeLevel() != D3D_OK) return nullptr;
  const int tw = Pow2AtLeast(advPlayIconW), th = Pow2AtLeast(advPlayIconH);
  IDirect3DTexture8* tex = nullptr;
  if (FAILED(device->CreateTexture(tw, th, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &tex))) return nullptr;
  D3DLOCKED_RECT locked{};
  if (FAILED(tex->LockRect(0, &locked, nullptr, 0))) { tex->Release(); return nullptr; }
  auto* rows = static_cast<std::uint32_t*>(locked.pBits);
  const std::size_t pitch = locked.Pitch / sizeof(std::uint32_t);
  for (int y = 0; y < th; ++y)
    for (int x = 0; x < tw; ++x)
      rows[y * pitch + x] = (x < advPlayIconW && y < advPlayIconH)
          ? advPlayIconPixels[std::size_t(y) * advPlayIconW + x] : 0;
  tex->UnlockRect(0);
  advPlayIconTex = tex;
  advPlayIconDevice = device;
  return tex;
}
void DrawAdvChatWindow(const D3DVIEWPORT8& view) {
  DrainCrosstalk();
  if (!cfg.advChat) return;
  AdvLoadUiSkin();
  AdvUpdateSuppress(advChatFocus); // keys are suppressed only while typing in the adv box, not on hover
  if (InGame()) // auto-hide the native "Other Chat" window while adv chat is up (re-hides if EQ reshows it)
    advOtherChatHidden = HideOtherChatWindow();
  const float s = cfg.scale;
  if (cfg.advChatX < 0) {
    cfg.advChatX = 8.f;
    cfg.advChatY = std::max(0.f, float(view.Height) - cfg.advChatH - 8.f);
  }
  const float x = std::clamp(cfg.advChatX, 0.f, std::max(0.f, float(view.Width) - 60.f));
  const float y = std::clamp(cfg.advChatY, 0.f, std::max(0.f, float(view.Height) - 60.f));
  const float w = std::clamp(cfg.advChatW, 260.f, std::max(260.f, float(view.Width) - x));
  const float titlePieceH = AdvPieceH(advTitleM, 16);
  const float titleH = titlePieceH + 4.f;
  const float hFull = std::clamp(cfg.advChatH, 140.f, std::max(140.f, float(view.Height) - y));
  const float h = advChatCollapsed ? (titleH + 6.f) : hFull;
  cfg.advChatX = x; cfg.advChatY = y;
  if (!advChatCollapsed) { cfg.advChatW = w; cfg.advChatH = h; }
  advChatBounds = {x, y, w, h, 0};
  advHits.clear();
  const float fontH = BubbleFontHeightPx(0, s);
  const float chipH = 18.f * s, inputH = 22.f * s;
  const float advOp = std::clamp(cfg.advChatOpacity, 0.2f, 1.f);
  auto applyOp = [advOp](std::uint32_t argb) {
    const std::uint32_t a = std::uint32_t(float((argb >> 24) & 0xff) * advOp);
    return (a << 24) | (argb & 0x00ffffffu);
  };
  // Background + frame from WDT_Def2 (fallback: flat rects). Dark mode
  // (AdvChatCharcoal) drops the UI skin entirely: flat dark gray/black body
  // and frame (title banner, borders and chips go flat too, below).
  bool framed = false;
  if (cfg.advChatCharcoal) {
    canvas.Rect(x, y, w, h, applyOp(0xff191b1eu)); // dark gray/black
    framed = true;
    canvas.Rect(x, y, w, 1, applyOp(0xff3a3f45u));
    canvas.Rect(x, y + h - 1, w, 1, applyOp(0xff3a3f45u));
    canvas.Rect(x, y, 1, h, applyOp(0xff3a3f45u));
    canvas.Rect(x + w - 1, y, 1, h, applyOp(0xff3a3f45u));
  } else if (advUiReady) {
    const AdvUiTex* bg = LoadAdvUiTexture(advBgDarkFile);
    if (bg && bg->tex && bg->w && bg->h) {
      // Tile the rock background at natural size like native windows (no stretch).
      framed = true;
      for (float ty2 = y; ty2 < y + h; ty2 += float(bg->h))
        for (float tx2 = x; tx2 < x + w; tx2 += float(bg->w)) {
          const float tw = std::min(float(bg->w), x + w - tx2);
          const float th = std::min(float(bg->h), y + h - ty2);
          AdvDrawTexRectI(bg, tx2, ty2, tw, th, applyOp(0xffffffffu), 0, 0, tw / float(bg->w), th / float(bg->h));
        }
      AdvDrawBorder(advBorderDef, x, y, w, h, applyOp(0xffffffffu));
    }
  }
  if (!framed) {
    canvas.Rect(x, y, w, h, applyOp(0xff0e1117u)); // opaque Panel RGB at 100% (global Panel const is translucent)
    canvas.Rect(x, y, w, 1, applyOp(0xff3a4556u));
    canvas.Rect(x, y + h - 1, w, 1, applyOp(0xff3a4556u));
    canvas.Rect(x, y, 1, h, applyOp(0xff3a4556u));
    canvas.Rect(x + w - 1, y, 1, h, applyOp(0xff3a4556u));
  }
  advTitleRect = {x, y, w, titleH, 0};
  const float btnS = AdvPieceW(advCloseN, 12);
  const float btnY = y + 2 + std::max(0.f, (titlePieceH - btnS) / 2);
  const float capLw = AdvPieceW(advTitleL, 17);
  const float capRw = AdvPieceW(advTitleR, 15);
  const float capLX = x + 2;
  const float capRX = x + w - 2 - capRw;
  advCloseRect = {capRX - btnS - 2, btnY, btnS, btnS, 301};
  advMinRect = {capLX + capLw + 2, btnY, btnS, btnS, 303};
  advClearRect = {advCloseRect.x - 24 * s, btnY + 12 * s, 20 * s, btnS, 302};
  if (advUiReady && !cfg.advChatCharcoal) { // dark mode: no gold banner/UI buttons, flat fallback below
    // Gold title banner: points at the extreme ends, buttons just inside them (like Main Chat).
    // Caps drawn as full cells (default half-texel inset only): their sprite alpha
    // fades to ~0 at cell edges, which layers out past the point like native windows.
    AdvDrawPiece(advTitleL, capLX, y + 2, capLw, titlePieceH, applyOp(0xffffffffu));
    AdvDrawPiece(advTitleR, capRX, y + 2, capRw, titlePieceH, applyOp(0xffffffffu));
    AdvDrawPiece(advTitleM, capLX + capLw, y + 2, std::max(0.f, capRX - (capLX + capLw)), titlePieceH, applyOp(0xffffffffu));
    const bool closeHover = Inside(float(mouse.x), float(mouse.y), advCloseRect);
    const bool minHover = Inside(float(mouse.x), float(mouse.y), advMinRect);
    AdvDrawPiece(closeHover ? advCloseF : advCloseN, advCloseRect.x, advCloseRect.y, btnS, btnS);
    AdvDrawPiece(minHover ? advMinF : advMinN, advMinRect.x, advMinRect.y, btnS, btnS);
  } else {
    canvas.Rect(x + 2, y + titleH - 1, w - 4, 1, 0xff3d4a59u);
    canvas.Rect(advCloseRect.x, advCloseRect.y, btnS, btnS, 0xff1b2432u);
    canvas.Text(advCloseRect.x + 3 * s, advCloseRect.y + 1 * s, "X", TextColor, 0, s, false, false);
    canvas.Rect(advMinRect.x, advMinRect.y, btnS, btnS, 0xff1b2432u);
    canvas.Text(advMinRect.x + 4 * s, advMinRect.y + 1 * s, "-", TextColor, 0, s, false, false);
  }
  {
    const char* advTitle = "Gusto Chat";
    const float labelW = canvas.Width(advTitle, 0, s);
    const float freeL = capLX + capLw, freeR = capRX;
    const float labelY = y + 2 + std::max(0.f, (titlePieceH - fontH) * 0.5f); // seated on the banner band
    canvas.Text(freeL + std::max(0.f, (freeR - freeL - labelW) * 0.5f), labelY, advTitle,
                (advUiReady && !cfg.advChatCharcoal) ? 0xffffffffu : 0xffc7d3e0u, 0, s, false, false);
  }
  canvas.Text(advClearRect.x + 2 * s, advClearRect.y + 2 * s, "Clr", 0xff8a94a6u, 0, s, false, false);
  buttons.push_back(advCloseRect);
  buttons.push_back(advMinRect);
  buttons.push_back(advClearRect);
  if (advChatCollapsed) {
    advInputRect = {}; advResizeRect = {};
    return;
  }
  // Filter chips (rock-textured tabs)
  static const char* chipNames[8] = {"Say", "Tell", "Guild", "Group", "Public", "Crosstalk", "Other", "Channels"}; // slot 5 was Emote
  float chipX = x + 8 * s;
  const float chipY = y + titleH + 3 * s;
  float chipRowY = chipY;
  int advChipRows = 1;
  auto advChipNewRow = [&]() { chipX = x + 8 * s; chipRowY += chipH + 3 * s; advChipRows++; };
  const AdvUiTex* rockTex = advUiReady ? LoadAdvUiTexture(advBgDarkFile) : nullptr;
  for (int c = 0; c < 8; ++c) {
    const float cw = canvas.Width(chipNames[c], 0, s) + 12 * s;
    if (chipX + cw > x + w - 4 && chipX > x + 8 * s) advChipNewRow();
    const bool on = (cfg.advChatFilters >> c) & 1u;
    if (rockTex && rockTex->tex && !cfg.advChatCharcoal)
      AdvDrawTexRectI(rockTex, chipX, chipRowY, cw, chipH, applyOp(on ? 0xffffffffu : 0xff5a6575u), 0, 0, 1, 1);
    else
      canvas.Rect(chipX, chipRowY, cw, chipH, applyOp(cfg.advChatCharcoal ? (on ? 0xff2e3237u : 0xff1e2124u) : (on ? 0xff46586bu : 0xff161e28u)));
    canvas.Rect(chipX, chipRowY, cw, 1, on ? 0xff9fb4c9u : 0xff3d4a59u);
    canvas.Rect(chipX, chipY + chipH - 1, cw, 1, 0xff3d4a59u);
    canvas.Text(chipX + 6 * s, chipRowY + 3 * s, chipNames[c], on ? 0xffffffffu : 0xff8a94a6u, 0, s, false, false);
    buttons.push_back({chipX, chipRowY, cw, chipH, 310 + c});
    chipX += cw + 4 * s;
  }
  const bool sndOn1 = advSoundOpen;
  { // Soundboard toggle chip page 1 (click = insert snd:name + preview)
    const float cw2 = canvas.Width("Sounds", 0, s) + 12 * s;
    if (chipX + cw2 > x + w - 4 && chipX > x + 8 * s) advChipNewRow();
    if (rockTex && rockTex->tex && !cfg.advChatCharcoal)
      AdvDrawTexRectI(rockTex, chipX, chipRowY, cw2, chipH, applyOp(sndOn1 ? 0xffffffffu : 0xff5a6575u), 0, 0, 1, 1);
    else
      canvas.Rect(chipX, chipRowY, cw2, chipH, applyOp(cfg.advChatCharcoal ? (sndOn1 ? 0xff2e3237u : 0xff1e2124u) : (sndOn1 ? 0xff46586bu : 0xff161e28u)));
    canvas.Rect(chipX, chipRowY, cw2, 1, sndOn1 ? 0xff9fb4c9u : 0xff3d4a59u);
    canvas.Rect(chipX, chipY + chipH - 1, cw2, 1, 0xff3d4a59u);
    canvas.Text(chipX + 6 * s, chipRowY + 3 * s, "Sounds", sndOn1 ? 0xffffffffu : 0xff8a94a6u, 0, s, false, false);
    buttons.push_back({chipX, chipRowY, cw2, chipH, 326});
    chipX += cw2 + 4 * s;
  }
  { // Emoticon picker chip (click an emoticon = insert :name: into the chat bar)
    const float cw3 = canvas.Width("Emotes", 0, s) + 12 * s;
    if (chipX + cw3 > x + w - 4 && chipX > x + 8 * s) advChipNewRow();
    const float ex = chipX;
    if (rockTex && rockTex->tex && !cfg.advChatCharcoal)
      AdvDrawTexRectI(rockTex, ex, chipRowY, cw3, chipH, applyOp(advEmoteOpen ? 0xffffffffu : 0xff5a6575u), 0, 0, 1, 1);
    else
      canvas.Rect(ex, chipRowY, cw3, chipH, applyOp(cfg.advChatCharcoal ? (advEmoteOpen ? 0xff2e3237u : 0xff1e2124u) : (advEmoteOpen ? 0xff46586bu : 0xff161e28u)));
    canvas.Rect(ex, chipRowY, cw3, 1, advEmoteOpen ? 0xff9fb4c9u : 0xff3d4a59u);
    canvas.Rect(ex, chipY + chipH - 1, cw3, 1, 0xff3d4a59u);
    canvas.Text(ex + 6 * s, chipRowY + 3 * s, "Emotes", advEmoteOpen ? 0xffffffffu : 0xff8a94a6u, 0, s, false, false);
    buttons.push_back({ex, chipRowY, cw3, chipH, 327});
  }
  // Inner output/input boxes from EQUI_ChatWindow offsets (chips row sits
  // between output and input in this adaptation).
  const float inH = std::max(16.f, float(advInTopFromBottom - advInBottom));
  const float inputY = y + h - float(advInBottom) - inH;
  const float outX = x + float(advOutLeft) + 2;
  const float outY = chipY + float(advChipRows) * chipH + float(std::max(0, advChipRows - 1)) * 3 * s + 4 * s;
  const float outW = std::max(40.f, w - float(advOutLeft) - float(advOutRight) - 4);
  const float outBottom = inputY - 6 * s;
  const float outH = std::max(20.f, outBottom - outY);
  if (advUiReady && !cfg.advChatCharcoal) canvas.Rect(outX, outY, outW, outH, applyOp(0xff000000u)); // native STML interior is smooth black
  if (advUiReady && !cfg.advChatCharcoal) AdvDrawBorder(advBorderInner, outX, outY, outW, outH, applyOp(0xffffffffu));
  else {
    canvas.Rect(outX, outY, outW, 1, applyOp(0xff3d4a59u));
    canvas.Rect(outX, outY + outH - 1, outW, 1, applyOp(0xff3d4a59u));
    canvas.Rect(outX, outY, 1, outH, applyOp(0xff3d4a59u));
    canvas.Rect(outX + outW - 1, outY, 1, outH, applyOp(0xff3d4a59u));
  }
  const float sbW = AdvPieceW(advVsbThM, 12);
  const float logX = outX + 4 * s;
  const float logY = outY + 3;
  const float logW = std::max(40.f, outW - sbW - 14 * s);
  const float logH = std::max(0.f, outH - 6);
  auto chanColor = [](int ch) -> std::uint32_t {
    switch (ch) {
      case AdvTell: return 0xff82b4ffu;
      case AdvGuild: return 0xff4dff4du;
      case AdvGroupRaid: return 0xff7ac7ffu;
      case AdvPublic: return 0xffffff7au;
      case AdvEmote: return 0xffffa64du;
      case AdvSay: return 0xffffffffu;
      default: return 0xffd8deeau;
    }
  };
  struct DrawnLine { std::vector<std::vector<hud::ChatBubbleSegment>> wrapped; float height = 0; int channel = AdvOther; std::uint32_t color = 0; std::string xtName; bool xtRemote = false; };
  auto advLineVisible = [&](const AdvChatLine& l) {
    if (!((cfg.advChatFilters >> l.channel) & 1u)) return false;
    if (l.channel == AdvChannels && l.chanIdx >= 0 && l.chanIdx <= 10 &&
        !((cfg.advChannelMask >> l.chanIdx) & 1u)) return false;
    return true;
  };
  {
    int totalFiltered0 = 0;
    for (const auto& l : advChatLines)
      if (advLineVisible(l)) ++totalFiltered0;
    advChatScroll = std::clamp(advChatScroll, 0, std::max(0, totalFiltered0 - 1));
  }
  auto isAdvSoundTok = [](const hud::ChatBubbleSegment& tok) {
    const std::string& src = !tok.body.empty() ? tok.body : tok.text;
    return AdvIsSoundToken(src) || (tok.emoticon && AdvIsSndPrefixToken("snd:" + tok.body));
  };
  std::vector<DrawnLine> vis;
  float accH = 0;
  int skipped = 0;
  for (int li = int(advChatLines.size()) - 1; li >= 0; --li) {
    const auto& line = advChatLines[size_t(li)];
    if (!advLineVisible(line)) continue;
    if (skipped < advChatScroll) { ++skipped; continue; }
    DrawnLine dl;
    dl.channel = line.channel;
    dl.color = line.color;
    dl.xtName = line.xtName;
    dl.xtRemote = line.xtRemote;
    dl.wrapped = AdvWrapSegments(AdvExpandSegments(line.text), logW, s);
    for (const auto& wl : dl.wrapped) {
      float lh = fontH;
      for (const auto& tok : wl)
        if ((tok.emoticon && FindBubbleEmoticon(tok.body)) || isAdvSoundTok(tok))
          lh = std::max(lh, fontH * 1.15f * cfg.advChatEmoticonScale);
      dl.height += lh + 1.f * s;
    }
    if (dl.wrapped.empty()) dl.height = fontH + 1.f * s;
    if (!vis.empty() && accH + dl.height > logH) break;
    vis.push_back(std::move(dl));
    accH += vis.back().height;
  }
  std::reverse(vis.begin(), vis.end());
  const float spaceW = canvas.Width(" ", 0, s);
  float ly = logY + std::max(0.f, logH - accH);
  const ULONGLONG now = GetTickCount64();
  if (advSoundOpen) {
    AdvMaybeReloadSounds();
    canvas.Rect(outX, outY, outW, outH, applyOp(0xf210141cu));
    const int sndTotal = int(advSoundFiles.size());
    const int sndBase = 0; // single tab: every sound in one scrollable panel
    const int sndCount = sndTotal;
    canvas.Text(outX + 6 * s, outY + 4 * s, "Soundboard (click = insert snd:name + preview; click search to filter)", 0xffc7d3e0u, 0, s, false, false);
    const float btnH2 = std::max(16.f, fontH + 4 * s);
    const float searchH2 = btnH2;
    const float searchY2 = outY + 4 * s + fontH + 4 * s;
    advSearchRect = {outX + 6 * s, searchY2, std::min(outW - 20 * s, 340 * s), searchH2, 0};
    {
      const bool sFocus = advSearchFocus == 1;
      canvas.Rect(advSearchRect.x, advSearchRect.y, advSearchRect.w, advSearchRect.h, applyOp(sFocus ? 0xff2c4a6bu : 0xff1c2836u));
      canvas.Rect(advSearchRect.x, advSearchRect.y, advSearchRect.w, 1, applyOp(0xff3d4a59u));
      canvas.Rect(advSearchRect.x, advSearchRect.y + advSearchRect.h - 1, advSearchRect.w, 1, applyOp(0xff3d4a59u));
      std::string sLabel = advSoundSearch.empty() ? "(search sounds)" : advSoundSearch;
      if (sFocus && (GetTickCount64() / 500) % 2 == 0) sLabel += "_";
      canvas.Text(advSearchRect.x + 6 * s, searchY2 + 2 * s, sLabel,
                  (advSoundSearch.empty() && !sFocus) ? 0xff8a94a6u : 0xffe8eef5u, 0, s, false, false);
    }
    const std::string sNeedle = hud::LowerAscii(advSoundSearch);
    std::vector<int> sndIdx;
    for (int i = 0; i < sndCount; ++i)
      if (sNeedle.empty() || hud::LowerAscii(advSoundFiles[sndBase + i]).find(sNeedle) != std::string::npos) sndIdx.push_back(i);
    const float colW = 118.f * s;
    const int cols = std::max(1, int(outW / colW));
    const float startY = searchY2 + searchH2 + 6 * s;
    for (int fi = 0; fi < int(sndIdx.size()); ++fi) {
      const int i = sndIdx[fi];
      const int row = cols > 0 ? fi / cols : 0, col = cols > 0 ? fi % cols : 0;
      if (row < advPanelScroll) continue;
      const float bx2 = outX + 4 * s + float(col) * colW;
      const float by2 = startY + float(row - advPanelScroll) * (btnH2 + 4 * s);
      if (by2 + btnH2 > outY + outH - 2) break;
      const bool hov = Inside(float(mouse.x), float(mouse.y), Button{bx2, by2, colW - 4 * s, btnH2, 0});
      canvas.Rect(bx2, by2, colW - 4 * s, btnH2, hov ? applyOp(0xff2c4a6bu) : applyOp(0xff1c2836u));
      canvas.Rect(bx2, by2, colW - 4 * s, 1, applyOp(0xff3d4a59u));
      canvas.Rect(bx2, by2 + btnH2 - 1, colW - 4 * s, 1, applyOp(0xff3d4a59u));
      std::string label = advSoundFiles[sndBase + i];
      const size_t dot = label.rfind('.');
      if (dot != std::string::npos) label.resize(dot);
      while (label.size() > 3 && canvas.Width(label, 0, s) > colW - 16 * s) label.pop_back();
      canvas.Text(bx2 + 8 * s, by2 + 2 * s, label, 0xffe8eef5u, 0, s, false, false);
      buttons.push_back({bx2, by2, colW - 4 * s, btnH2, 10000 + sndBase + i});
    }
    if (advSoundFiles.empty())
      canvas.Text(outX + 6 * s, outY + fontH + 10 * s, "(no sounds in gusto-sounds folder)", 0xff8a94a6u, 0, s, false, false);
    else if (sndIdx.empty())
      canvas.Text(outX + 6 * s, startY + 2 * s, "(no sounds match the search)", 0xff8a94a6u, 0, s, false, false);
  } else if (advEmoteOpen) {
    AdvMaybeReloadEmotes();
    canvas.Rect(outX, outY, outW, outH, applyOp(0xf210141cu));
    canvas.Text(outX + 6 * s, outY + 4 * s, "Emoticons (click = insert :name:; click search to filter)", 0xffc7d3e0u, 0, s, false, false);
    const float cellW = std::max(48.f, 56.f * s), cellH = std::max(40.f, 44.f * s);
    const float eh = std::min(32.f * s, cellH - 8 * s);
    const float searchH3 = std::max(16.f, fontH + 4 * s);
    const float searchY3 = outY + 4 * s + fontH + 4 * s;
    advSearchRect = {outX + 6 * s, searchY3, std::min(outW - 20 * s, 340 * s), searchH3, 0};
    {
      const bool eFocus = advSearchFocus == 2;
      canvas.Rect(advSearchRect.x, advSearchRect.y, advSearchRect.w, advSearchRect.h, applyOp(eFocus ? 0xff2c4a6bu : 0xff1c2836u));
      canvas.Rect(advSearchRect.x, advSearchRect.y, advSearchRect.w, 1, applyOp(0xff3d4a59u));
      canvas.Rect(advSearchRect.x, advSearchRect.y + advSearchRect.h - 1, advSearchRect.w, 1, applyOp(0xff3d4a59u));
      std::string eLabel = advEmoteSearch.empty() ? "(search emoticons)" : advEmoteSearch;
      if (eFocus && (GetTickCount64() / 500) % 2 == 0) eLabel += "_";
      canvas.Text(advSearchRect.x + 6 * s, searchY3 + 2 * s, eLabel,
                  (advEmoteSearch.empty() && !eFocus) ? 0xff8a94a6u : 0xffe8eef5u, 0, s, false, false);
    }
    const std::string eNeedle = hud::LowerAscii(advEmoteSearch);
    std::vector<int> emoteIdx;
    for (int i = 0; i < int(advEmoteNames.size()); ++i)
      if (eNeedle.empty() || hud::LowerAscii(advEmoteNames[(std::size_t)i]).find(eNeedle) != std::string::npos) emoteIdx.push_back(i);
    const int cols = std::max(1, int(outW / cellW));
    const float startY = searchY3 + searchH3 + 6 * s;
    for (int fi = 0; fi < int(emoteIdx.size()); ++fi) {
      const int i = emoteIdx[fi];
      const int row = cols > 0 ? fi / cols : 0, col = cols > 0 ? fi % cols : 0;
      if (row < advPanelScroll) continue;
      const float bx2 = outX + 4 * s + float(col) * cellW;
      const float by2 = startY + float(row - advPanelScroll) * (cellH + 4 * s);
      if (by2 + cellH > outY + outH - 2) break;
      const bool hov = Inside(float(mouse.x), float(mouse.y), Button{bx2, by2, cellW - 4 * s, cellH, 0});
      canvas.Rect(bx2, by2, cellW - 4 * s, cellH, hov ? applyOp(0xff2c4a6bu) : applyOp(0xff1c2836u));
      canvas.Rect(bx2, by2, cellW - 4 * s, 1, applyOp(0xff3d4a59u));
      canvas.Rect(bx2, by2 + cellH - 1, cellW - 4 * s, 1, applyOp(0xff3d4a59u));
      if (const BubbleEmoticon* emoPtr = FindBubbleEmoticon(advEmoteNames[i])) {
        BubbleEmoticon& emo = const_cast<BubbleEmoticon&>(*emoPtr);
        const float ew = std::clamp(eh * float(emo.w) / float(std::max(1, emo.h)), eh * 0.6f, cellW - 12 * s);
        const float ix = bx2 + std::max(0.f, (cellW - 4 * s - ew) * 0.5f);
        const float iy = by2 + std::max(0.f, (cellH - eh) * 0.5f);
        const int frame = BubbleEmoticonFrame(emo, now);
        if (IDirect3DTexture8* etex = BubbleEmoticonTexture(emo, std::size_t(frame), canvas.Device())) {
          const int tw2 = Pow2AtLeast(emo.w), th2 = Pow2AtLeast(emo.h);
          const float u0 = 0.5f / float(tw2), v0 = 0.5f / float(th2);
          const float u1 = (float(emo.w) - 0.5f) / float(tw2);
          const float v1 = (float(emo.h) - 0.5f) / float(th2);
          canvas.UseRingTexture(etex);
          auto qa = canvas.V(ix, iy, 0xffffffffu, u0, v0), qb = canvas.V(ix + ew, iy, 0xffffffffu, u1, v0),
               qc = canvas.V(ix, iy + eh, 0xffffffffu, u0, v1), qd = canvas.V(ix + ew, iy + eh, 0xffffffffu, u1, v1);
          canvas.Tri(qa, qb, qc);
          canvas.Tri(qb, qd, qc);
          canvas.UseRingTexture(nullptr);
        }
      }
      buttons.push_back({bx2, by2, cellW - 4 * s, cellH, 8000 + i}); // 8000+: 5000+ collided with raid-roster 6000+ at idx>=1000
    }
    if (advEmoteNames.empty())
      canvas.Text(outX + 6 * s, outY + fontH + 10 * s, "(no emoticons loaded)", 0xff8a94a6u, 0, s, false, false);
    else if (emoteIdx.empty())
      canvas.Text(outX + 6 * s, startY + 2 * s, "(no emoticons match the search)", 0xff8a94a6u, 0, s, false, false);
  } else
  for (const auto& dl : vis) {
    const std::uint32_t baseCol = dl.color ? dl.color : chanColor(dl.channel); // player-defined color wins when present
    bool xtNamePending = !dl.xtName.empty(); // first matching token (Crosstalk SRV:Name) draws yellow
    for (const auto& wl : dl.wrapped) {
      float lh = fontH;
      for (const auto& tok : wl)
        if ((tok.emoticon && FindBubbleEmoticon(tok.body)) || isAdvSoundTok(tok))
          lh = std::max(lh, fontH * 1.15f * cfg.advChatEmoticonScale);
      if (ly + lh > logY + logH) break;
      float tx = logX;
      for (const auto& tok : wl) {
        float tw = AdvTokenWidth(tok, s);
        bool drewImage = false;
        if (tok.emoticon) {
          if (const BubbleEmoticon* emoPtr = FindBubbleEmoticon(tok.body)) {
            BubbleEmoticon& emo = const_cast<BubbleEmoticon&>(*emoPtr);
            const float eh = fontH * 1.15f * cfg.advChatEmoticonScale;
            const float ew = std::clamp(eh * float(emo.w) / float(std::max(1, emo.h)), eh * 0.6f, eh * 4.f);
            const float iy = ly + std::max(0.f, (lh - eh) / 2.f);
            const int frame = BubbleEmoticonFrame(emo, now);
            if (IDirect3DTexture8* etex = BubbleEmoticonTexture(emo, std::size_t(frame), canvas.Device())) {
              const int tw2 = Pow2AtLeast(emo.w), th2 = Pow2AtLeast(emo.h);
              const float u0 = 0.5f / float(tw2), v0 = 0.5f / float(th2);
              const float u1 = (float(emo.w) - 0.5f) / float(tw2);
              const float v1 = (float(emo.h) - 0.5f) / float(th2);
              canvas.UseRingTexture(etex);
              auto qa = canvas.V(tx, iy, 0xffffffffu, u0, v0), qb = canvas.V(tx + ew, iy, 0xffffffffu, u1, v0),
                   qc = canvas.V(tx, iy + eh, 0xffffffffu, u0, v1), qd = canvas.V(tx + ew, iy + eh, 0xffffffffu, u1, v1);
              canvas.Tri(qa, qb, qc);
              canvas.Tri(qb, qd, qc);
              canvas.UseRingTexture(nullptr);
              drewImage = true;
              tw = ew;
            }
          }
        }
        if (!drewImage) {
          std::uint32_t tc = baseCol;
          int kind = 0;
          const std::string& tokenBody = !tok.body.empty() ? tok.body : tok.text;
          if (tok.dialog) { tc = 0xffffa64du; kind = 2; }
          else if (tok.link) { tc = 0xffff7dffu; kind = 1; }
          else if (AdvIsSoundToken(tokenBody) || (tok.emoticon && AdvIsSndPrefixToken("snd:" + tokenBody))) { tc = 0xff7cff7cu; kind = 4; }
          else if (AdvIsUrlToken(tokenBody)) { tc = 0xff6ec3ffu; kind = 3; }
          if (xtNamePending && (tok.text == dl.xtName || tok.text == dl.xtName + ",")) { tc = 0xffffff00u; kind = 0; xtNamePending = false; } // Crosstalk SRV:Name in yellow, not clickable
          const float ty = ly + std::max(0.f, (lh - fontH) / 2.f);
          float textX = tx;
          if (kind == 4) { // clickable play button, sized like adv-window emoticons
            const float btnS2 = fontH * 1.15f * cfg.advChatEmoticonScale;
            const float bx = tx, by = ly + std::max(0.f, (lh - btnS2) / 2.f);
            canvas.Rect(bx, by, btnS2, btnS2, applyOp(0xff22344au));
            canvas.Rect(bx, by, btnS2, 1, tc);
            canvas.Rect(bx, by + btnS2 - 1, btnS2, 1, tc);
            canvas.Rect(bx, by, 1, btnS2, tc);
            canvas.Rect(bx + btnS2 - 1, by, 1, btnS2, tc);
            const float t1x = bx + btnS2 * 0.35f, t2x = bx + btnS2 * 0.72f;
            const float t1y = by + btnS2 * 0.28f, tmy = by + btnS2 * 0.5f, t2y = by + btnS2 * 0.72f;
            canvas.Line(t1x, t1y, t2x, tmy, 0xffffffffu, std::max(1.f, s));
            canvas.Line(t2x, tmy, t1x, t2y, 0xffffffffu, std::max(1.f, s));
            canvas.Line(t1x, t2y, t1x, t1y, 0xffffffffu, std::max(1.f, s));
            textX = tx + btnS2 + 4 * s;
          }
          const bool hideSndText = kind == 4 && (AdvIsSndPrefixToken(tokenBody) || tok.emoticon);
          if (!hideSndText && !tok.text.empty() && tok.text != " ")
            canvas.Text(textX, ty, tok.text, tc, 0, s, false, false);
          if (kind == 3)
            canvas.Rect(textX, ty + fontH, tw - (textX - tx), std::max(1.f, s), tc);
          if (kind != 0 && tok.text != " ") {
            if (kind >= 3) {
              static int advHitLogs = 0;
            }
            advHits.push_back({{tx, ty - 2 * s, tw, fontH + 4 * s, 0}, kind, tokenBody, tok.text, tok.stml});
          }
        }
        tx += tw + ((tok.text == " ") ? 0.f : spaceW);
        if (tx > logX + logW) break;
      }
      ly += lh + 1.f * s;
    }
  }
  // Scrollbar (WDT_Inner VSB): gutter + arrow/thumb pieces; thumb/track are mouse-draggable.
  {
    int totalFiltered = 0;
    for (const auto& l : advChatLines)
      if ((cfg.advChatFilters >> l.channel) & 1u) ++totalFiltered;
    const float trackX = outX + outW - sbW - 2;
    const float trackY = outY + 2;
    const float trackH = std::max(0.f, outH - 4);
    const float upH = AdvPieceH(advVsbUp, 22), downH = AdvPieceH(advVsbDown, 22);
    advScrollPanelMode = advSoundOpen || advEmoteOpen;
    if (advSoundOpen) {
      EnsureAdvSoundsLoaded();
      const float btnH2 = std::max(16.f, fontH + 4 * s), colW = 118.f * s;
      const int cols = std::max(1, int(outW / colW));
      const std::string sNeedle2 = hud::LowerAscii(advSoundSearch);
      int filtered = 0;
      for (const auto& f : advSoundFiles)
        if (sNeedle2.empty() || hud::LowerAscii(f).find(sNeedle2) != std::string::npos) ++filtered;
      const int rows = cols > 0 ? (filtered + cols - 1) / cols : 0;
      const int vis = std::max(1, int((outH - 2 - (4 * s + fontH + 4 * s + btnH2 + 6 * s)) / (btnH2 + 4 * s)));
      advScrollMax = std::max(0, rows - vis); advScrollPageRows = vis;
    } else if (advEmoteOpen) {
      EnsureAdvEmoteNames();
      const float cellW = std::max(48.f, 56.f * s), cellH = std::max(40.f, 44.f * s);
      const float searchH3 = std::max(16.f, fontH + 4 * s);
      const int cols = std::max(1, int(outW / cellW));
      const std::string eNeedle2 = hud::LowerAscii(advEmoteSearch);
      int filtered = 0;
      for (const auto& f : advEmoteNames)
        if (eNeedle2.empty() || hud::LowerAscii(f).find(eNeedle2) != std::string::npos) ++filtered;
      const int rows = cols > 0 ? (filtered + cols - 1) / cols : 0;
      const int vis = std::max(1, int((outH - 2 - (4 * s + fontH + 4 * s + searchH3 + 6 * s)) / (cellH + 4 * s)));
      advScrollMax = std::max(0, rows - vis); advScrollPageRows = vis;
    } else {
      const int vis = std::max(1, int(logH / std::max(1.f, fontH)));
      advScrollMax = std::max(0, totalFiltered - vis); advScrollPageRows = vis;
    }
    if (advScrollPanelMode) advPanelScroll = std::clamp(advPanelScroll, 0, advScrollMax);
    const float frac = advScrollMax > 0
        ? (advScrollPanelMode ? std::clamp(float(advPanelScroll) / float(advScrollMax), 0.f, 1.f)
                               : std::clamp(1.f - float(advChatScroll) / float(std::max(1, advScrollMax)), 0.f, 1.f))
        : (advScrollPanelMode ? 0.f : 1.f);
    const float innerH = std::max(0.f, trackH - upH - downH);
    float thumbH = innerH;
    if (advScrollMax > 0) thumbH = std::clamp(innerH * float(advScrollPageRows) / float(advScrollPageRows + advScrollMax), 8.f, innerH);
    const float range = std::max(0.f, innerH - thumbH);
    const float thumbY = trackY + upH + range * frac;
    advScrollTrack = {trackX, trackY, sbW, trackH, 0};
    advScrollThumb = {trackX, thumbY, sbW, thumbH, 0};
    advScrollRangeTop = trackY + upH;
    advScrollRangeH = range;
    if (advUiReady && trackH > upH + downH + 8) {
      if (!AdvDrawPiece(advVsbUp, trackX, trackY, sbW, upH))
        canvas.Rect(trackX, trackY, sbW, upH, 0xff2a3542u);
      if (!AdvDrawPiece(advVsbDown, trackX, trackY + trackH - downH, sbW, downH))
        canvas.Rect(trackX, trackY + trackH - downH, sbW, downH, 0xff2a3542u);
      const AdvUiTex* gut = LoadAdvUiTexture(advGutterFile);
      if (gut && gut->tex)
        AdvDrawTexRectI(gut, trackX, trackY + upH, sbW, innerH, advGutterTint, 0, 0, 1, 1);
      else
        canvas.Rect(trackX, trackY + upH, sbW, innerH, 0xff10161fu);
      const float thT = AdvPieceH(advVsbThT, 4), thB = AdvPieceH(advVsbThB, 4);
      AdvDrawPiece(advVsbThT, trackX, thumbY, sbW, thT);
      AdvDrawPiece(advVsbThM, trackX, thumbY + thT, sbW, std::max(0.f, thumbH - thT - thB));
      AdvDrawPiece(advVsbThB, trackX, thumbY + thumbH - thB, sbW, thB);
      buttons.push_back({trackX, trackY, sbW, upH, 320});
      buttons.push_back({trackX, trackY + trackH - downH, sbW, downH, 321});
    } else if (trackH > 0) {
      canvas.Rect(trackX, trackY, sbW, trackH, 0xff10161fu);
      const float fbThumbH = std::min(thumbH, trackH);
      const float fbThumbY = trackY + std::max(0.f, trackH - fbThumbH) * frac;
      canvas.Rect(trackX, fbThumbY, sbW, fbThumbH, 0xff5a6b7eu);
      advScrollThumb = {trackX, fbThumbY, sbW, fbThumbH, 0};
      advScrollRangeTop = trackY;
      advScrollRangeH = std::max(0.f, trackH - fbThumbH);
      buttons.push_back({trackX, trackY, sbW, std::min(upH, trackH), 320});
      buttons.push_back({trackX, trackY + trackH - std::min(downH, trackH), sbW, std::min(downH, trackH), 321});
    }
  }
  // Input inner box (CW_ChatInput offsets)
  const float inX = x + float(advInLeft) + 2;
  const float inW = std::max(40.f, w - float(advInLeft) - 4);
  advInputRect = {inX, inputY, inW, inH, 0};
  // Input box fill stays transparent like CW_ChatInput (Style_Transparent).
  // Input fill transparent (CW_ChatInput Style_Transparent).
  if (advUiReady && !cfg.advChatCharcoal) canvas.Rect(inX, inputY, inW, inH, applyOp(0xff000000u));
  if (advUiReady && !cfg.advChatCharcoal) AdvDrawBorder(advBorderInner, inX, inputY, inW, inH, applyOp(0xffffffffu));
  else {
    canvas.Rect(inX, inputY, inW, 1, applyOp(0xff3d4a59u));
    canvas.Rect(inX, inputY + inH - 1, inW, 1, applyOp(0xff3d4a59u));
    canvas.Rect(inX, inputY, 1, inH, applyOp(0xff3d4a59u));
    canvas.Rect(inX + inW - 1, inputY, 1, inH, applyOp(0xff3d4a59u));
  }
  // Display-masked input text: dialoglink spans (\x12<body>name\x12) and
  // STML anchors render as just the display name; the raw buffer (sent
  // verbatim) is unchanged (2026-12-24: posted links showed raw codes).
  std::string inDisp;
  std::vector<int> rawToDisp(advChatInput.size() + 1, 0);
  {
    const std::string& raw = advChatInput;
    std::size_t ri = 0;
    while (ri < raw.size()) {
      if (raw[ri] == '\x12') {
        const std::size_t close = raw.find('\x12', ri + 1);
        if (close != std::string::npos) {
          const std::string_view body(raw.data() + ri + 1, close - ri - 1);
          std::string disp;
          const bool takpShort = body.size() >= 8 && body.size() < 56 &&
              std::all_of(body.begin(), body.begin() + 7, [](char c) { return c >= '0' && c <= '9'; });
          if (takpShort) {
            disp = std::string(body.substr(7));
            if (!disp.empty() && disp.front() == ' ') disp.erase(disp.begin());
          } else if (body.size() > 56) {
            disp = std::string(body.substr(56));
          } else {
            std::size_t k = 0;
            while (k < body.size() && ((body[k] >= '0' && body[k] <= '9') ||
                   (body[k] >= 'A' && body[k] <= 'F') || (body[k] >= 'a' && body[k] <= 'f'))) ++k;
            disp = std::string(body.substr(k));
          }
          for (std::size_t r = ri; r <= close; ++r) rawToDisp[r] = int(inDisp.size());
          inDisp += disp;
          rawToDisp[close] = int(inDisp.size());
          ri = close + 1;
          continue;
        }
      }
      if (raw.compare(ri, 9, "<a href=\"") == 0) {
        const std::size_t gt = raw.find('>', ri);
        if (gt != std::string::npos) {
          for (std::size_t r = ri; r <= gt; ++r) rawToDisp[r] = int(inDisp.size());
          ri = gt + 1;
          continue;
        }
      }
      if (raw.compare(ri, 4, "</a>") == 0) {
        for (std::size_t r = ri; r < ri + 4; ++r) rawToDisp[r] = int(inDisp.size());
        ri += 4;
        continue;
      }
      rawToDisp[ri] = int(inDisp.size());
      inDisp.push_back(raw[ri]);
      ++ri;
    }
    rawToDisp[raw.size()] = int(inDisp.size());
  }
  // Horizontal input scrolling: draw only the text window around the cursor so long
  // input stays inside the box and the cursor is always visible while typing.
  const float inTextMaxW = std::max(0.f, inW - 12 * s);
  std::size_t inViewStart = 0, inViewEnd = inDisp.size();
  const std::size_t curD = std::size_t(rawToDisp[std::min(advChatCursor, advChatInput.size())]);
  {
    std::size_t lo = 0, hi = curD;
    while (lo < hi) {
      const std::size_t mid = lo + (hi - lo) / 2;
      if (canvas.Width(std::string_view(inDisp).substr(mid, curD - mid), 0, s) <= inTextMaxW) hi = mid; else lo = mid + 1;
    }
    inViewStart = lo;
    std::size_t lo2 = inViewStart, hi2 = inDisp.size();
    while (lo2 < hi2) {
      const std::size_t mid = lo2 + (hi2 - lo2 + 1) / 2;
      if (canvas.Width(std::string_view(inDisp).substr(inViewStart, mid - inViewStart), 0, s) <= inTextMaxW) lo2 = mid; else hi2 = mid - 1;
    }
    inViewEnd = lo2;
  }
  const std::string_view inViewText = std::string_view(inDisp).substr(inViewStart, inViewEnd - inViewStart);
  const float inCursorX = inX + 6 * s + canvas.Width(std::string_view(inDisp).substr(inViewStart, std::min(curD, inDisp.size()) - inViewStart), 0, s);
  if (!advChatInput.empty()) {
    if (advChatSelAll)
      canvas.Rect(inX + 5 * s, inputY + 3 * s, std::min(inTextMaxW + 2 * s, canvas.Width(inViewText, 0, s) + 2 * s), fontH + 2 * s, 0xff2a4a73u);
    canvas.Text(inX + 6 * s, inputY + 4 * s, inViewText, 0xffffffffu, 0, s, false, false);
  } else if (!advChatFocus) {
    { std::string chanLabel = "Say";
      for (const auto& c : kAdvInputChans) if (cfg.advInputChannel == c.prefix) chanLabel = c.label;
      if (chanLabel == "Say" && cfg.advInputChannel.size() == 2 && cfg.advInputChannel[0] == '/' &&
          cfg.advInputChannel[1] >= '1' && cfg.advInputChannel[1] <= '9') {
        const int ci = cfg.advInputChannel[1] - '0';
        const auto it = advKnownChannels.find(ci);
        chanLabel = it != advKnownChannels.end() ? it->second : ("Channel " + std::to_string(ci));
      }
      canvas.Text(inX + 6 * s, inputY + 4 * s, chanLabel + "...  (/t name msg)", 0xff66707fu, 0, s, false, false); }
  }
  if (advChatFocus && (now % 1000) < 500) {
    if (inCursorX < inX + inW - 2)
      canvas.Rect(inCursorX, inputY + 3 * s, std::max(1.f, s), fontH, TextColor);
  }
  if (advInputMenuOpen) {
    advInputMenuRows.clear();
    const float menuW2 = 150.f * s;
    const float rowH3 = chipH + 2 * s;
    int joinedCount = 0;
    for (int ci = 1; ci <= 10; ++ci)
      if (advKnownChannels.find(ci) != advKnownChannels.end()) ++joinedCount;
    const float menuH2 = rowH3 * float(9 + joinedCount) + 8 * s;
    const float menuX2 = advInputRect.x;
    float menuY2 = advInputRect.y - menuH2 - 4 * s;
    if (menuY2 < advChatBounds.y + 4) menuY2 = advChatBounds.y + 4;
    advInputMenuRect = {menuX2, menuY2, menuW2, menuH2, 0};
    // Popups are fully opaque (no chat-opacity scaling).
    canvas.Rect(menuX2, menuY2, menuW2, menuH2, 0xff10141cu);
    canvas.Rect(menuX2, menuY2, menuW2, 1, 0xff9fb4c9u);
    canvas.Rect(menuX2, menuY2 + menuH2 - 1, menuW2, 1, 0xff3d4a59u);
    canvas.Rect(menuX2, menuY2, 1, menuH2, 0xff3d4a59u);
    canvas.Rect(menuX2 + menuW2 - 1, menuY2, 1, menuH2, 0xff3d4a59u);
    float ry3 = menuY2 + 4 * s;
    for (int i = 0; i < 9; ++i) {
      const Button row{menuX2 + 4 * s, ry3, menuW2 - 8 * s, rowH3, 800 + i};
      const bool hov = Inside(float(mouse.x), float(mouse.y), row);
      const bool sel = cfg.advInputChannel == kAdvInputChans[i].prefix;
      canvas.Rect(row.x, row.y, row.w, row.h, hov ? 0xff2c4a6bu : 0xff1c2836u);
      canvas.Text(row.x + 6 * s, row.y + 3 * s, (sel ? "> " : "  ") + std::string(kAdvInputChans[i].label), sel ? 0xffe8eef5u : 0xffc7d3e0u, 0, s, false, false);
      buttons.push_back(row);
      advInputMenuRows.push_back({row, i});
      ry3 += rowH3;
    }
    for (int chanIdx = 1; chanIdx <= 10; ++chanIdx) {
      const auto known = advKnownChannels.find(chanIdx);
      if (known == advKnownChannels.end()) continue;
      const std::string prefix = "/" + std::to_string(chanIdx);
      const Button row{menuX2 + 4 * s, ry3, menuW2 - 8 * s, rowH3, 810 + chanIdx};
      const bool hov = Inside(float(mouse.x), float(mouse.y), row);
      const bool sel = cfg.advInputChannel == prefix;
      canvas.Rect(row.x, row.y, row.w, row.h, hov ? 0xff2c4a6bu : 0xff1c2836u);
      canvas.Text(row.x + 6 * s, row.y + 3 * s, (sel ? "> " : "  ") + known->second + " " + prefix, sel ? 0xffe8eef5u : 0xffc7d3e0u, 0, s, false, false);
      buttons.push_back(row);
      ry3 += rowH3;
    }
  } else {
    advInputMenuRows.clear();
  }
  advResizeRect = {x + w - 16 * s, y + h - 16 * s, 16 * s, 16 * s, 0};
  canvas.Line(advResizeRect.x + 3 * s, advResizeRect.y + advResizeRect.h - 3 * s,
              advResizeRect.x + advResizeRect.h - 3 * s, advResizeRect.y + 3 * s, 0xff5a6b7eu, 1.5f);
  canvas.Line(advResizeRect.x + 7 * s, advResizeRect.y + advResizeRect.h - 3 * s,
              advResizeRect.x + advResizeRect.h - 3 * s, advResizeRect.y + 7 * s, 0xff5a6b7eu, 1.5f);
  if (advChanPopupOpen) {
    advChanPopupRows.clear();
    const float popW = 240.f * s;
    const float rowH = chipH + 2 * s;
    const float popX = x + 8 * s;
    float popY = chipRowY + chipH + 4 * s;
    const float popH = rowH * 10.f + 8 * s;
    advChanPopupRect = {popX, popY, popW, popH, 0};
    canvas.Rect(popX, popY, popW, popH, 0xff10141cu);
    canvas.Rect(popX, popY, popW, 1, 0xff9fb4c9u);
    canvas.Rect(popX, popY + popH - 1, popW, 1, 0xff3d4a59u);
    canvas.Rect(popX, popY, 1, popH, 0xff3d4a59u);
    canvas.Rect(popX + popW - 1, popY, 1, popH, 0xff3d4a59u);
    float ry = popY + 4 * s;
    for (int chanIdx = 1; chanIdx <= 10; ++chanIdx) {
      const auto known = advKnownChannels.find(chanIdx);
      const bool joined = known != advKnownChannels.end();
      std::string nm = joined ? known->second : AdvChanDefaultName(chanIdx);
      if (nm.empty()) nm = "Channel " + std::to_string(chanIdx);
      const bool shown = (cfg.advChannelMask >> chanIdx) & 1u;
      std::string label = joined ? (shown ? "[x] " : "[ ] ") + nm : "+ " + nm + " (join)";
      const Button row{popX + 4 * s, ry, popW - 8 * s, rowH, 600 + chanIdx};
      const bool hov = Inside(float(mouse.x), float(mouse.y), row);
      canvas.Rect(row.x, row.y, row.w, row.h, (hov ? 0xff2c4a6bu : 0xff1c2836u));
      canvas.Text(row.x + 6 * s, row.y + 3 * s, label, (joined ? 0xffe8eef5u : 0xff8a94a6u), 0, s, false, false);
      buttons.push_back(row);
      advChanPopupRows.push_back({row, chanIdx, nm, joined});
      ry += rowH;
    }
    if (advKnownChannels.empty())
      canvas.Text(popX + 6 * s, ry + 2 * s, "(no channels joined yet)", 0xff8a94a6u, 0, s, false, false);
  } else {
    advChanPopupRows.clear();
  }

}


// Zeal Alarm (alarm.cpp): simple countdown with chat messages.
bool alarmEnabled=false;
ULONGLONG alarmStartMs=0,alarmDurationMs=0;
void AlarmTick(){
  if(alarmEnabled){
    if(!alarmStartMs)alarmStartMs=GetTickCount64();
    if(GetTickCount64()-alarmStartMs>alarmDurationMs){
      InjectLocalChatLine("[Alarm] COMPLETED!",273);
      alarmEnabled=false;alarmStartMs=0;
    }
  }else alarmStartMs=0;
}
bool AlarmSet(int minutes,int seconds){
  if(alarmEnabled)return false;
  alarmEnabled=true;
  alarmStartMs=0;
  alarmDurationMs=ULONGLONG((minutes*60)+seconds)*1000ULL;
  return true;
}
void AlarmHalt(){alarmEnabled=false;alarmStartMs=0;}


// ---- Zeal tell windows (tellwindows.cpp): per-correspondent native chat
// windows for tells, tab cycling, reply-key focusing. Opt-in (Zeal default
// off); Gusto Chat adv tabs keep working independently. ----
std::unordered_map<std::string,std::vector<std::pair<short,std::string>>> tellCache;
std::list<std::string> tellRecent;
void* TellChatManager(){
  void* mgr=nullptr; const auto a=VA(0x63d5d0,sizeof(void*));
  if(a)Read(reinterpret_cast<void*>(a),0,mgr);
  return mgr;
}
int TellMaxWindows(void* mgr){ int n=0; if(mgr)Read(mgr,0x80,n); return n; }
void* TellWndAt(void* mgr,int idx){ void* w=nullptr; if(mgr&&idx>=0)Read(mgr,std::size_t(idx)*4,w); return w; }
void* TellActiveWnd(void* mgr){
  if(!mgr)return nullptr;
  int idx=-1; Read(mgr,0x84,idx);
  const int maxW=TellMaxWindows(mgr);
  if(idx<0||idx>=maxW)return nullptr;
  return TellWndAt(mgr,idx);
}
std::string TellCxCast(ZealCxStrView* s); // fwd: CXSTR CastToCharPtr (0x577e80)
std::string TellCxTextFrom(void* obj,std::size_t off){
  // CXSTR fields must go through CastToCharPtr (0x577e80): rep data offset /
  // encoding varies and a raw rep+0x10 read returns garbage for window titles.
  if(!obj)return {};
  return TellCxCast(reinterpret_cast<ZealCxStrView*>(reinterpret_cast<char*>(obj)+off));
}
std::string TellWndTitle(void* wnd){ return TellCxTextFrom(wnd,0x60); }
bool TellIsTellWindow(void* wnd){
  if(!wnd)return false;
  const std::string title=TellWndTitle(wnd);
  return !title.empty()&&title[0]==' ';
}
void* TellFindWnd(const std::string& name){
  void* mgr=TellChatManager(); if(!mgr)return nullptr;
  const int maxW=TellMaxWindows(mgr);
  for(int i=0;i<maxW;++i){
    void* w=TellWndAt(mgr,i); if(!w)continue;
    if(!TellIsTellWindow(w))continue;
    const std::string title=TellWndTitle(w);
    if(hud::LowerAscii(title.substr(1))==hud::LowerAscii(name))return w;
  }
  return nullptr;
}
void TellRestoreState(void* wnd){
  if(!wnd)return;
  void* root=wnd;
  for(int guard=0;guard<64;++guard){ void* parent=nullptr; if(!Read(root,0x1c,parent)||!parent)break; root=parent; }
  BYTE minimized=0; if(!Read(root,0x52,minimized)||!minimized)return;
  void* vt=nullptr; if(!Read(root,0x0,vt)||!vt)return;
  void* fn=nullptr; if(!Read(vt,0x98,fn)||!fn)return;
  using ToggleFn=void(__thiscall*)(void*);
  reinterpret_cast<ToggleFn>(fn)(root);
}
void TellUpdateRecent(const std::string& name){
  if(name.empty())return;
  std::string target=hud::LowerAscii(name);
  if(!tellRecent.empty()&&tellRecent.front()==target)return;
  tellRecent.remove(target); tellRecent.push_front(target);
  while(tellRecent.size()>20)tellRecent.pop_back();
}
void* TellFindPrevNext(bool previous){
  void* mgr=TellChatManager(); if(!mgr)return nullptr;
  int active=-1; Read(mgr,0x84,active);
  const int maxW=TellMaxWindows(mgr);
  if(active<=0||active>=maxW)return nullptr;
  if(previous){
    for(int i=active-1;i!=active;--i){
      if(i<0)i+=maxW;
      void* w=TellWndAt(mgr,i);
      if(TellIsTellWindow(w))return w;
    }
  }else{
    for(int i=active+1;i!=active;++i){
      if(i>=maxW)i=0;
      void* w=TellWndAt(mgr,i);
      if(TellIsTellWindow(w))return w;
    }
  }
  return nullptr;
}
std::string TellStripTags(const std::string& message){
  static const std::regex tagA(R"(<a\s+[^>]*>([^<]+)</a>)");
  static const std::regex tagC(R"(<c\s+[^>]*>([^<]+)</c>)");
  std::string s=std::regex_replace(message,tagA,"$1");
  s=std::regex_replace(s,tagC,"$1");
  return s;
}
std::string TellGetName(const std::string& data){
  const std::string stripped=TellStripTags(data);
  static const std::regex tellsPat(R"(^(?:\[[\d:]+(?:\s[AP]M)?\]\s)?(?:\[\bFr\b\]\s+)?\[?(\b\w+\b)\]?(?:\s+tells\s+you|:\s+))");
  static const std::regex toldPat(R"(^(?:\[[\d:]+(?:\s[AP]M)?\]\s)?(?:\[\bTo\b\]\s+)?(?:You told\s+|\[)(\b\w+\b)(?:,|\]:))");
  std::smatch m;
  if(std::regex_search(stripped,m,tellsPat))return m[1].str();
  if(std::regex_search(stripped,m,toldPat))return m[1].str();
  return {};
}
std::string TellSelfName(){
  void* self=Global(addresses::LocalPlayer); if(!self)return {};
  char buf[32]{}; Read(self,0x01,buf); buf[31]=0; return buf;
}
std::string TellAbbreviate(const std::string& original){
  static const std::regex normalPat(R"(^(\b\w+\b) (tells|told) (\b\w+\b),? '(.*)'$)");
  static const std::regex abbrevPat(R"(^(\[[\d\w: ]+\]\s+)?(?:\[(To|Fr)\])\s+\[(?:<.*>)?(\b\w+\b)(?:<.*>)?\]:\s+(.*)$)");
  std::smatch m;
  std::string sender,message,out;
  if(std::regex_search(original,m,normalPat)){
    message=m[4].str(); sender=(m[2].str()=="told")?"You":m[1].str();
    out="["+sender+"]: "+message;
  }else if(std::regex_search(original,m,abbrevPat)){
    const std::string dir=m[2].str(); sender=m[3].str(); message=m[4].str();
    if(dir=="To")sender="You";
    out=m[1].str()+"["+sender+"]: "+message;
  }else return original;
  if(sender=="You"){
    const std::string self=TellSelfName();
    if(!self.empty())out=std::regex_replace(out,std::regex(R"(\[You\])"),"["+self+"]");
  }
  return out;
}
void TellReplaceNameLinks(std::string& message){
  const std::string name=TellGetName(message);
  if(name.empty())return;
  if(hud::LowerAscii(TellSelfName())==hud::LowerAscii(name))return;
  const std::regex word("\\b"+name+"\\b");
  message=std::regex_replace(message,word,"<a WndNotify=\"153,"+name+"\">"+name+"</a>");
}
using TellOutputFn=void(__fastcall*)(void*,int,ZealCxStrView,short);
TellOutputFn originalAddOutputText=nullptr;
using TellCxCtorFn=void(__thiscall*)(ZealCxStrView*,const char*);
using TellCxFreeFn=void(__thiscall*)(const void*,void*);
using TellCxCastFn=const char*(__thiscall*)(const void*);
void TellCxCtor(ZealCxStrView* s,const char* text){
  static TellCxCtorFn fn=nullptr; static bool tried=false;
  if(!tried){tried=true;fn=reinterpret_cast<TellCxCtorFn>(VA(0x575f30,5));}
  if(fn)fn(s,text);
}
void TellCxFree(ZealCxStrView* s){
  static TellCxFreeFn fn=nullptr; static bool tried=false;
  if(!tried){tried=true;fn=reinterpret_cast<TellCxFreeFn>(VA(0x575dc0,5));}
  if(fn&&s->data)fn(s,s->data);
}
std::string TellCxCast(ZealCxStrView* s){
  static TellCxCastFn fn=nullptr; static bool tried=false;
  if(!tried){tried=true;fn=reinterpret_cast<TellCxCastFn>(VA(0x577e80,5));}
  const char* p=fn?fn(s):nullptr;
  return p?std::string(p):std::string();
}
void TellPrintToWnd(void* wnd,short color,const std::string& text){
  if(!wnd||!originalAddOutputText)return;
  ZealCxStrView tmp{}; TellCxCtor(&tmp,text.c_str());
  originalAddOutputText(wnd,0,tmp,color);
  TellCxFree(&tmp);
}
std::filesystem::path TellUiIniPath(){
  const std::string player=TellSelfName(); if(player.empty())return {};
  std::error_code ec;
  for(const auto& entry:std::filesystem::directory_iterator(SpellGameDirectory(),ec)){
    if(ec)break;
    const std::string file=entry.path().filename().string();
    if(file.size()<8||file.compare(0,3,"UI_")!=0)continue;
    const std::size_t us=file.find('_',3);
    if(us==std::string::npos)continue;
    if(hud::LowerAscii(file.substr(3,us-3))!=hud::LowerAscii(player))continue;
    return entry.path();
  }
  return {};
}
void* TellCreateWindow(const std::string& name){
  void* mgr=TellChatManager(); if(!mgr)return nullptr;
  int fontSize=3;
  const auto ini=TellUiIniPath();
  if(!ini.empty()){
    fontSize=GetPrivateProfileIntW(L"ChatManager",L"ChatWindow0_FontStyle",3,ini.wstring().c_str());
    fontSize=std::clamp(fontSize,0,6);
  }
  using CreateFn=void(__thiscall*)(void*,const char*,int,int,int,const char*,int);
  static CreateFn fn=nullptr; static bool tried=false;
  if(!tried){tried=true;fn=reinterpret_cast<CreateFn>(VA(0x410e84,5));}
  if(!fn)return nullptr;
  const std::string winName=" "+name;
  fn(mgr,winName.c_str(),0,3,-1,"",fontSize);
  return TellFindWnd(name);
}
void __fastcall TellAddOutputTextHook(void* wnd,int unused,ZealCxStrView msg,short channel){
  if (msg.data && XtellRecentInvalidCmd(TellCxCast(&msg).c_str())) return; // omit game invalid-command error after xtells
  if (msg.data && CfShouldSuppressText(TellCxCast(&msg).c_str(), channel)) return; // Zeal chatfilter suppression
  bool enabled=false; {Guard guard;enabled=cfg.tellWindowsEnabled;}
  if(!enabled||!msg.data){
    if(originalAddOutputText)originalAddOutputText(wnd,unused,msg,channel);
    return;
  }
  std::string text=TellCxCast(&msg);
  short ch=channel;
  void* useWnd=wnd;
  if(ch==257||ch==308){
    std::string name=TellGetName(text);
    if(!name.empty()){
      name[0]=char(std::toupper(static_cast<unsigned char>(name[0])));
      void* tellWnd=TellFindWnd(name);
      bool abc=false,autoConsent=false,hist=false;
      {Guard guard;abc=cfg.abbrevChat!=0;autoConsent=cfg.autoConsent;hist=cfg.tellWindowsHistory;}
      auto endsWith=[&](const std::string& s,const std::string& suf){ return s.size()>=suf.size()&&s.compare(s.size()-suf.size(),suf.size(),suf)==0; };
      if(!tellWnd&&ch==308&&autoConsent&&endsWith(text,abc?"Consent me":"'Consent me'")){
        ch=273;
        text="You sent an autoconsent trigger tell to "+name;
      }else{
        TellUpdateRecent(name);
        if(abc)text=TellAbbreviate(text);
        TellReplaceNameLinks(text);
        if(!tellWnd){
          tellWnd=TellCreateWindow(name);
          useWnd=tellWnd;
          if(tellWnd&&hist){
            const auto cached=tellCache.find(name);
            if(cached!=tellCache.end())
              for(const auto& hc:cached->second)TellPrintToWnd(tellWnd,hc.first,"<c \"#666666\">"+hc.second+"</c>");
          }
        }else{
          useWnd=tellWnd;
          TellRestoreState(tellWnd);
        }
        if(hist)tellCache[name].push_back({ch,text});
      }
    }
  }
  if(text.empty())return; // suppressed (Zeal bails when callbacks empty the message)
  if(!useWnd){
    void* mgr=TellChatManager();
    if(mgr)useWnd=TellWndAt(mgr,0);
  }
  ZealCxStrView out{}; TellCxCtor(&out,text.c_str());
  if(originalAddOutputText)originalAddOutputText(useWnd,unused,out,ch);
  TellCxFree(&out);
}
using TellDeactivateFn=void(__fastcall*)(void*,int);
TellDeactivateFn originalDeactivateChatMgr=nullptr;
void __fastcall TellDeactivateMgrHook(void* mgr,int unused){
  if(originalDeactivateChatMgr)originalDeactivateChatMgr(mgr,unused);
  const auto ini=TellUiIniPath(); if(ini.empty()||!mgr)return;
  const int maxW=TellMaxWindows(mgr);
  for(int i=0;i<maxW;++i){
    if(TellIsTellWindow(TellWndAt(mgr,i))){
      const std::wstring key=L"ChatWindow"+std::to_wstring(i)+L"_Language";
      WritePrivateProfileStringW(L"ChatManager",key.c_str(),L"@42",ini.wstring().c_str());
    }
  }
}
using TellNotifFn=int(__fastcall*)(void*,int,void*,int,int);
TellNotifFn originalChatWndNotif=nullptr;
void TellDoTarget(const char* name){
  using Fn=int(__cdecl*)(int,const char*);
  static Fn fn=nullptr; static bool tried=false;
  if(!tried){tried=true;fn=reinterpret_cast<Fn>(VA(0x4fd9a7,5));}
  if(fn)fn(0,name);
}
int __fastcall TellChatNotifHook(void* wnd,int unused,void* sender,int message,int data){
  if(message==0x99){ TellDoTarget(reinterpret_cast<const char*>(std::intptr_t(data))); return 0; }
  return originalChatWndNotif?originalChatWndNotif(wnd,unused,sender,message,data):0;
}
bool TellHandleTabKey(int key,bool down,int modifier){
  bool enabled=false; {Guard guard;enabled=cfg.tellWindowsEnabled;}
  if(!enabled)return false;
  void* mgr=TellChatManager(); if(!mgr)return false;
  if(!TellIsTellWindow(TellActiveWnd(mgr)))return false;
  if(key!=0x0F||!down)return false;
  void* target=modifier==1?TellFindPrevNext(true):TellFindPrevNext(false);
  if(!target)return false;
  void* edit=nullptr; Read(target,0x138,edit); if(!edit)return false;
  TellRestoreState(target);
  using SetFocusFn=void(__thiscall*)(void*);
  static SetFocusFn setFocusFn=nullptr; static bool tried=false;
  if(!tried){tried=true;setFocusFn=reinterpret_cast<SetFocusFn>(VA(0x572290,5));}
  if(setFocusFn)setFocusFn(edit);
  return true;
}
void TellCleanUI(){
  bool enabled=false; {Guard guard;enabled=cfg.tellWindowsEnabled;}
  if(!enabled)return;
  void* mgr=TellChatManager(); if(!mgr)return;
  using ShowFn=void(__thiscall*)(void*,int,bool);
  static ShowFn showFn=nullptr; static bool tried=false;
  if(!tried){tried=true;showFn=reinterpret_cast<ShowFn>(VA(0x572310,5));}
  if(!showFn)return;
  const int maxW=TellMaxWindows(mgr);
  for(int i=0;i<maxW;++i){ void* w=TellWndAt(mgr,i); if(TellIsTellWindow(w))showFn(w,0,false); }
}
std::string TellGetActiveName(){
  void* mgr=TellChatManager(); if(!mgr)return {};
  void* w=TellActiveWnd(mgr); if(!TellIsTellWindow(w))return {};
  const std::string title=TellWndTitle(w);
  return title.size()>1?title.substr(1):std::string();
}
bool HudTellBind(unsigned cmd,int isdown){
  bool enabled=false,tellTabOn=false;
  {Guard guard;enabled=cfg.tellWindowsEnabled;tellTabOn=cfg.advChat&&((cfg.advChatFilters>>AdvTell)&1u);}
  if(!enabled&&!tellTabOn)return false;
  void* mgr=nullptr;
  auto chatInputActive=[&](){
    using Fn=int(__cdecl*)();
    static Fn fn=nullptr; static bool tried=false;
    if(!tried){tried=true;fn=reinterpret_cast<Fn>(VA(0x54042d,5));}
    return fn&&fn()!=0;
  };
  if(cmd==59){ // reply key: focus last-teller window
    if(!isdown||chatInputActive())return false;
    std::int32_t lastIdx=0; const auto ia=VA(0x7cf0dc,4);
    if(!ia||!Read(reinterpret_cast<void*>(ia),0,lastIdx))return false;
    const auto ra=VA(0x7ce45c+std::size_t(lastIdx)*0x40,64);
    if(!ra)return false;
    char buf[65]{}; Read(reinterpret_cast<void*>(ra),0,buf); buf[64]=0;
    if(tellTabOn&&buf[0]){
      // Tell tab selected in Gusto Chat: reply into the Gusto input (native
      // windows untouched). Xtel reply entries ("srv:name") submit through
      // the cross-server /tell interception.
      advChatInput=std::string("/tell ")+buf+" ";
      advChatCursor=advChatInput.size();
      advChatSelAll=false;
      AdvSetFocus(true);
      return true;
    }
    if(!enabled)return false;
    mgr=TellChatManager(); if(!mgr)return false;
    void* wnd=TellFindWnd(buf);
    if(!wnd)return false;
    void* edit=nullptr; Read(wnd,0x138,edit); if(!edit)return false;
    TellRestoreState(wnd);
    using SetFocusFn=void(__thiscall*)(void*);
    static SetFocusFn setFocusFn=nullptr; static bool tried=false;
    if(!tried){tried=true;setFocusFn=reinterpret_cast<SetFocusFn>(VA(0x572290,5));}
    if(setFocusFn)setFocusFn(edit);
    return true;
  }
  if(cmd==206){ // chat key: switch focus to always-chat-here window
    if(!enabled)return false;
    mgr=TellChatManager(); if(!mgr)return false;
    if(isdown&&!chatInputActive()){
      std::int32_t always=-1; Read(mgr,0x88,always);
      if(always>=0){ SIZE_T w=0; WriteProcessMemory(GetCurrentProcess(),static_cast<BYTE*>(mgr)+0x84,&always,4,&w); }
    }
    return false;
  }
  return false;
}
void* origGetActiveChatAddr=nullptr;
void* __fastcall TellGetActiveChatHook(void* cm,int unused){
  bool enabled=false; {Guard guard;enabled=cfg.tellWindowsEnabled;}
  if(enabled&&cm){
    void* w=TellActiveWnd(cm);
    if(TellIsTellWindow(w))return w;
  }
  using Fn=void*(__fastcall*)(void*,int);
  return reinterpret_cast<Fn>(origGetActiveChatAddr)(cm,unused);
}
void TellInstallActiveChatPatch(){
  const auto site=VA(0x425d27,5);
  if(!site)return;
  BYTE bytes[5]{}; if(!Read(reinterpret_cast<void*>(site),0,bytes)||bytes[0]!=0xE8)return;
  std::int32_t rel=0; std::memcpy(&rel,bytes+1,4);
  origGetActiveChatAddr=reinterpret_cast<void*>(site+5+rel);
  DWORD old=0;
  if(!VirtualProtect(reinterpret_cast<void*>(site+1),4,PAGE_EXECUTE_READWRITE,&old))return;
  const std::int32_t disp=static_cast<std::int32_t>(reinterpret_cast<std::intptr_t>(&TellGetActiveChatHook)-(site+5));
  std::memcpy(reinterpret_cast<void*>(site+1),&disp,4);
  DWORD ign=0; VirtualProtect(reinterpret_cast<void*>(site+1),4,old,&ign);
  FlushInstructionCache(GetCurrentProcess(),reinterpret_cast<void*>(site),5);
}
bool TellHandleRt(){
  bool enabled=false; {Guard guard;enabled=cfg.tellWindowsEnabled;}
  if(!enabled)return false;
  const std::string name=TellGetActiveName();
  if(name.empty())return false;
  TellDoTarget(name.c_str());
  return true;
}

// ---- Zeal looting suite (looting.cpp): hide looted corpses, loot-all /
// loot-last, /linkall, /protect item safeguards, ctrl+right-click loot. ----
bool lootAllPending=false;
int lootAllRemaining=-1; // /lootall <n> cap (-1 = unlimited)
ULONGLONG lootNextItemTime=0;
void* lootLastHiddenEntity=nullptr;
std::uint16_t lootLastHiddenSpawnId=0;
struct LootProtectedItem{int id=0;std::string name;};
std::vector<LootProtectedItem> lootProtectedItems;
bool lootProtectLoaded=false;
void LootPrint(const std::string& text,int code=273){ InjectLocalChatLine(text.c_str(),code); }
void* LootWindowPtr(){ void* w=nullptr; const auto a=VA(0x63d65c,sizeof(void*)); if(a)Read(reinterpret_cast<void*>(a),0,w); return w; }
void* LootActiveCorpse(){ void* e=nullptr; const auto a=VA(0x7f9500,sizeof(void*)); if(a)Read(reinterpret_cast<void*>(a),0,e); return e; }
bool LootWindowVisible(){ void* w=LootWindowPtr(); BYTE v=0; return w&&Read(w,0x50,v)&&v; }
std::string LootItemName(void* item){ char buf[65]{}; if(item)Read(item,0,buf); buf[64]=0; return buf; }
std::uint16_t LootItemId(void* item){ std::uint16_t id=0; if(item)Read(item,0xb4,id); return id; }
std::string LootStripName(const std::string& s){ auto p=s.find('\''); return p==std::string::npos?s:s.substr(0,p); }
bool LootWrite(void* base,std::size_t off,const void* data,std::size_t n){
  SIZE_T w=0; return WriteProcessMemory(GetCurrentProcess(),static_cast<BYTE*>(base)+off,data,n,&w)&&w==n;
}
bool LootHideNpcCorpse(void* corpse){
  if(!corpse)return false;
  BYTE type=255; if(!Read(corpse,0xa8,type)||type!=2)return false;
  void* ai=nullptr; if(!Read(corpse,0x84,ai)||!ai)return false;
  void* va=nullptr; if(!Read(ai,0x0,va)||!va)return false;
  const std::uint32_t one=1; LootWrite(ai,0x1b4,&one,4);
  std::uint32_t flags=0; if(Read(va,0xc,flags))LootWrite(va,0xc,&(flags|=0x40000000u),4);
  return true;
}
void LootSetLastHidden(void* corpse){
  lootLastHiddenEntity=corpse;
  std::uint16_t id=0; if(corpse)Read(corpse,0x94,id);
  lootLastHiddenSpawnId=id;
}
void LootHandleHideLooted(){
  bool on=false; {Guard guard;on=cfg.lootHideLooted;}
  if(!on)return;
  void* corpse=LootActiveCorpse();
  if(LootHideNpcCorpse(corpse))LootSetLastHidden(corpse);
}
void LootHideNpcCorpses(){
  LootPrint("Hiding all existing npc corpses.");
  void* ent=Global(SpawnManager);
  std::unordered_set<void*> seen;
  int guard=0;
  while(ent&&guard++<4096){
    if(!seen.insert(ent).second)break;
    LootHideNpcCorpse(ent);
    void* next=nullptr; if(!Read(ent,0x7c,next))break;
    ent=next;
  }
}
void LootUnhideLast(){
  void* corpse=nullptr;
  if(lootLastHiddenEntity&&lootLastHiddenSpawnId&&Spawn(lootLastHiddenSpawnId)==lootLastHiddenEntity)corpse=lootLastHiddenEntity;
  bool done=false;
  if(corpse){
    BYTE type=255; void* ai=nullptr;
    if(Read(corpse,0xa8,type)&&type==2&&Read(corpse,0x84,ai)&&ai){
      std::uint32_t invis=0; if(Read(ai,0x1b4,invis)&&invis){ const std::uint32_t zero=0; LootWrite(ai,0x1b4,&zero,4); done=true; }
    }
  }
  if(!done)LootPrint("No valid last hidden corpse to unhide");
  LootSetLastHidden(nullptr);
}
bool LootCanEquip(void* item){
  void* ci=Global(LocalPC); if(!item||!ci)return false;
  using CanUseFn=bool(__thiscall*)(void*,void*);
  static CanUseFn canUse=nullptr; static bool triedUse=false;
  if(!triedUse){triedUse=true;canUse=reinterpret_cast<CanUseFn>(VA(0x4bb8e8,5));}
  if(!canUse||!canUse(ci,item))return false;
  std::uint32_t equipable=0; Read(item,0xbc,equipable);
  using CheckSlotFn=bool(__cdecl*)(void*,unsigned,unsigned,void*);
  static CheckSlotFn checkSlot=nullptr; static bool triedSlot=false;
  if(!triedSlot){triedSlot=true;checkSlot=reinterpret_cast<CheckSlotFn>(VA(0x4f0db4,5));}
  if(!checkSlot)return false;
  for(int i=0;i<21;++i){
    void* inv=nullptr; Read(ci,0xd7c+std::size_t(i)*4,inv);
    if(!inv&&checkSlot(ci,equipable,unsigned(i+1),item))return true;
  }
  return false;
}
bool LootCanStack(void* baseItem,void* addedItem){
  if(!baseItem||!addedItem)return false;
  std::uint16_t bid=0,aid=0; Read(baseItem,0xb4,bid); Read(addedItem,0xb4,aid);
  BYTE st=0; Read(baseItem,0x114,st);
  if(bid!=aid||!st)return false;
  BYTE bc=0,ac=0; Read(baseItem,0x116,bc); Read(addedItem,0x116,ac);
  return int(bc)+int(ac)<=20;
}
bool LootCanInventory(void* item){
  void* ci=Global(LocalPC); if(!item||!ci)return false;
  if(LootCanEquip(item))return true;
  BYTE itype=255,isize=0; Read(item,0xb2,itype); Read(item,0xb1,isize);
  for(int i=0;i<8;++i){
    void* pack=nullptr; Read(ci,0xdd0+std::size_t(i)*4,pack); if(!pack)return true;
    BYTE ptype=255,cap=0,szcap=0; Read(pack,0xb2,ptype); Read(pack,0x10d,cap); Read(pack,0x10f,szcap);
    if(ptype==1&&cap>0&&szcap>=isize&&itype!=1){
      if(LootCanStack(pack,item))return true;
      for(int b=0;b<cap;++b){
        void* bag=nullptr; Read(pack,0xe4+std::size_t(b)*4,bag);
        if(!bag)return true;
        if(LootCanStack(bag,item))return true;
      }
    }
  }
  return false;
}
void LootRequestSlot(int slot){
  void* w=LootWindowPtr(); if(!w)return;
  using Fn=void(__thiscall*)(void*,unsigned,bool);
  static Fn fn=nullptr; static bool tried=false;
  if(!tried){tried=true;fn=reinterpret_cast<Fn>(VA(0x426b02,5));}
  if(fn)fn(w,unsigned(slot),true);
}
void LootedItemStep(){
  void* ci=Global(LocalPC);
  void* cursor=nullptr; if(ci)Read(ci,0xd78,cursor);
  if(cursor){ lootAllPending=false; lootNextItemTime=0; return; }
  void* lw=LootWindowPtr();
  if(!lootAllPending||!lw||!LootWindowVisible()){ lootAllPending=false; return; }
  void* corpse=LootActiveCorpse();
  void* self=Global(addresses::LocalPlayer);
  if(!corpse||!self){ lootAllPending=false; return; }
  const std::string corpseName=LootStripName(LootItemName(corpse));
  char selfBuf[32]{}; Read(self,0x01,selfBuf); selfBuf[31]=0;
  const bool isMe=corpseName==std::string(selfBuf);
  int itemCount=0;
  for(int i=0;i<30;++i){ void* it=nullptr; Read(lw,0x1b8+std::size_t(i)*4,it); if(it)itemCount++; }
  if(isMe&&itemCount==1){
    LootPrint("Loot all but 1 item on your own corpse for safety, you may click the item to loot it yourself.",267);
    lootAllPending=false; return;
  }
  bool skippedLast=false;
  for(int i=0;i<30;++i){
    void* item=nullptr; Read(lw,0x1b8+std::size_t(i)*4,item); if(!item)continue;
    bool loot=false;
    BYTE nodrop=0; Read(item,0xb0,nodrop);
    if(isMe&&itemCount>1)loot=true;
    else if(nodrop!=0)loot=true;
    if(loot&&!LootCanInventory(item)){
      LootPrint("Cannot loot "+LootItemName(item)+" - not enough inventory space");
      lootAllPending=false; loot=false;
    }
    int lastItem=0; {Guard guard;lastItem=cfg.lootLastItem;}
    if(loot&&isMe&&!skippedLast&&lastItem>0&&int(LootItemId(item))==lastItem){ loot=false; skippedLast=true; }
    if(loot){
      LootRequestSlot(i);
      if(lootAllRemaining>0 && --lootAllRemaining==0) lootAllPending=false;
      return;
    }
  }
  lootAllPending=false;
}
void LootTickMainLoop(){
  if(!lootNextItemTime)return;
  if(!LootWindowVisible()){ lootNextItemTime=0; lootAllPending=false; return; }
  if(GetTickCount64()>=lootNextItemTime&&lootAllPending){ LootedItemStep(); lootNextItemTime=0; }
}
void HudLootPacket(unsigned opcode){
  if(opcode==0x4031){lootNextItemTime=GetTickCount64()+250; HfsCheckAndUpdate();} // Zeal ui_hide_fake_slots also reacts to 0x4031
}
std::string LootProtectedFileName(){
  PlayerSnapshot player; const auto* state=GetClientState();
  if(!state||!state->GetPlayerSnapshot(player)||player.nameValid==false)return {};
  std::string name=player.name; const auto sp=name.find(' '); if(sp!=std::string::npos)name.resize(sp);
  if(name.empty())return {};
  return (SpellGameDirectory()/std::filesystem::path(std::wstring(name.begin(),name.end())+L"_protected.ini")).string();
}
void LootEnsureProtectedLoaded(){
  if(lootProtectLoaded)return;
  const std::string file=LootProtectedFileName(); if(file.empty())return;
  lootProtectLoaded=true;
  std::ifstream input(file,std::ios::binary); if(!input)return;
  lootProtectedItems.clear();
  std::string line; int errors=0;
  while(std::getline(input,line)){
    if(!line.empty()&&line.back()=='\r')line.pop_back();
    auto splitLine=[&](char delim){
      std::vector<std::string> parts; std::size_t pos=0;
      while(true){ const auto d=line.find(delim,pos); if(d==std::string::npos){ parts.push_back(line.substr(pos)); break; } parts.push_back(line.substr(pos,d-pos)); pos=d+1; }
      return parts;
    };
    auto fields=splitLine('^');
    if(fields.size()!=2)fields=splitLine(',');
    bool ok=false;
    if(fields.size()==2){
      int id=0; const auto r=std::from_chars(fields[0].data(),fields[0].data()+fields[0].size(),id);
      if(r.ec==std::errc{}&&id>0){ lootProtectedItems.push_back({id,std::string(fields[1])}); ok=true; }
    }
    if(!ok&&errors++==0)LootPrint("Zeal protect error parsing line: "+line,262);
  }
  if(errors)LootPrint("Zeal protect failed to parse "+std::to_string(errors)+" lines",262);
}
void LootSaveProtectedItems(){
  std::sort(lootProtectedItems.begin(),lootProtectedItems.end(),[](const LootProtectedItem& a,const LootProtectedItem& b){return a.id<b.id;});
  const std::string file=LootProtectedFileName();
  std::ofstream out(file,std::ios::binary|std::ios::trunc);
  if(!out){ LootPrint("Error: Failed to save protected item list",262); return; }
  for(const auto& it:lootProtectedItems)out<<it.id<<"^"<<it.name<<"\n";
}
void LootUpdateProtectedItem(int itemId,const std::string& name,bool addOnly=false){
  LootEnsureProtectedLoaded();
  auto it=std::find_if(lootProtectedItems.begin(),lootProtectedItems.end(),[itemId](const LootProtectedItem& x){return x.id==itemId;});
  if(it==lootProtectedItems.end()){
    LootPrint("protect: Adding item "+std::to_string(itemId)+" ("+name+") to the list");
    lootProtectedItems.push_back({itemId,name});
  }else if(addOnly){
    LootPrint("protect: Item "+std::to_string(itemId)+" ("+name+") already protected");
    return;
  }else{
    LootPrint("protect: Removing item "+std::to_string(itemId)+" ("+name+") from the list",262);
    lootProtectedItems.erase(it);
  }
  LootSaveProtectedItems();
}
bool LootIsProtectedId(int itemId){
  LootEnsureProtectedLoaded();
  return std::find_if(lootProtectedItems.begin(),lootProtectedItems.end(),[itemId](const LootProtectedItem& x){return x.id==itemId;})!=lootProtectedItems.end();
}
bool LootContainerNonEmpty(void* item){
  BYTE type=255; if(!item||!Read(item,0xb2,type)||type!=1)return false;
  BYTE cap=0; if(!Read(item,0x10d,cap))return false;
  for(int i=0;i<cap&&i<10;++i){ void* sub=nullptr; Read(item,0xe4+std::size_t(i)*4,sub); if(sub)return true; }
  return false;
}
bool LootItemProtectedFromSelling(void* item){
  bool enabled=false; {Guard guard;enabled=cfg.protectEnabled;}
  if(!enabled||!item)return false;
  const int id=int(LootItemId(item));
  if(LootIsProtectedId(id)){ LootPrint("Zeal /protect blocked action: Use /protect off or disable protection with /protect item "+std::to_string(id),262); return true; }
  if(LootContainerNonEmpty(item)){ LootPrint("Zeal /protect blocked non-empty container: Use /protect off",262); return true; }
  return false;
}
bool LootCursorProtected(void* charInfo){
  bool enabled=false; int protectValue=10;
  {Guard guard;enabled=cfg.protectEnabled;protectValue=cfg.protectValue;}
  if(!enabled||!charInfo)return false;
  void* cursor=nullptr; Read(charInfo,0xd78,cursor);
  if(!cursor){
    std::uint32_t plat=0,gold=0,silver=0,copper=0;
    Read(charInfo,0xb88,plat); Read(charInfo,0xb8c,gold); Read(charInfo,0xb90,silver); Read(charInfo,0xb94,copper);
    const long long value=static_cast<long long>(plat)*1000+static_cast<long long>(gold)*100+static_cast<long long>(silver)*10+copper;
    const bool block=value>=static_cast<long long>(protectValue)*1000;
    if(block)LootPrint("Zeal /protect blocked action: Use /protect off or change /protect value",262);
    return block;
  }
  const int id=int(LootItemId(cursor));
  if(LootIsProtectedId(id)){ LootPrint("Zeal /protect blocked action: Use /protect off or disable protection with /protect item "+std::to_string(id),262); return true; }
  if(LootContainerNonEmpty(cursor)){ LootPrint("Zeal /protect blocked non-empty container: Use /protect off",262); return true; }
  BYTE type=255; Read(cursor,0xb2,type);
  std::uint32_t cost=0; Read(cursor,0xc0,cost);
  long long value=cost;
  BYTE stackable=0; Read(cursor,0x114,stackable);
  if(type==0&&stackable){ BYTE sc=0; Read(cursor,0x116,sc); value*=sc; }
  if(value>=static_cast<long long>(protectValue)*1000){ LootPrint("Zeal /protect blocked action: Use /protect off or change /protect value",262); return true; }
  return false;
}
bool LootTradeProtected(void* wnd){
  bool enabled=false; {Guard guard;enabled=cfg.protectEnabled;}
  if(!enabled||!wnd)return false;
  void* target=nullptr; const auto ta=VA(0x7f94c8,sizeof(void*));
  if(ta)Read(reinterpret_cast<void*>(ta),0,target);
  BYTE ttype=255; std::uint16_t tclass=0;
  if(!target||!Read(target,0xa8,ttype)||ttype==0)return false;
  if(Read(target,0xa9,tclass)&&tclass==16){ LootPrint("Zeal blocked trading with banker: use /protect off",262); return true; }
  for(int i=0;i<4;++i){ void* item=nullptr; Read(wnd,0x1d0+std::size_t(i)*4,item); if(item&&LootItemProtectedFromSelling(item))return true; }
  return false;
}
void LootLogCursorAction(const char* action){
  void* ci=Global(LocalPC); if(!ci)return;
  void* cursor=nullptr; Read(ci,0xd78,cursor);
  if(cursor){
    BYTE type=255; Read(cursor,0xb2,type);
    if(type==1){
      BYTE cap=0; Read(cursor,0x10d,cap);
      for(int i=0;i<cap&&i<10;++i){ void* sub=nullptr; Read(cursor,0xe4+std::size_t(i)*4,sub); if(sub)LootPrint(std::string(action)+" "+LootItemName(sub)+" in bag"); }
    }
    const std::string nm=LootItemName(cursor);
    LootPrint(std::string(action)+" "+(nm.empty()?std::string("unknown"):nm));
    return;
  }
  std::uint32_t plat=0,gold=0,silver=0,copper=0;
  Read(ci,0xb88,plat); Read(ci,0xb8c,gold); Read(ci,0xb90,silver); Read(ci,0xb94,copper);
  if(plat||gold||silver||copper)
    LootPrint(std::string(action)+" "+std::to_string(plat)+" pp, "+std::to_string(gold)+" gp, "+std::to_string(silver)+" sp, "+std::to_string(copper)+" cp");
}
using LootDeactivateFn=void(__fastcall*)(int,int,int);
LootDeactivateFn originalCLootWndDeactivate=nullptr;
using LootReleaseFn=void(__fastcall*)(int,int);
LootReleaseFn originalReleaseLoot=nullptr;
void __fastcall LootCLootWndDeactivateHook(int uk,int unused,int lootwnd){
  LootHandleHideLooted();
  if(originalCLootWndDeactivate)originalCLootWndDeactivate(uk,unused,lootwnd);
}
void __fastcall LootReleaseHook(int uk,int lootwnd){
  LootHandleHideLooted();
  if(originalReleaseLoot)originalReleaseLoot(uk,lootwnd);
}
using LootDestroyFn=void(__fastcall*)(void*,int);
LootDestroyFn originalDestroyHeld=nullptr;
void __fastcall LootDestroyHeldHook(void* charInfo,int unused){
  if(LootCursorProtected(charInfo))return;
  LootLogCursorAction("Destroying");
  if(originalDestroyHeld)originalDestroyHeld(charInfo,unused);
}
using LootDropFn=void(__fastcall*)(void*,int,int);
LootDropFn originalDropHeldItem=nullptr, originalDropHeldMoney=nullptr;
void __fastcall LootDropHeldItemHook(void* game,int unused,int printMessage){
  if(LootCursorProtected(Global(LocalPC)))return;
  LootLogCursorAction("Dropping");
  if(originalDropHeldItem)originalDropHeldItem(game,unused,printMessage);
}
void __fastcall LootDropHeldMoneyHook(void* game,int unused,int printMessage){
  if(LootCursorProtected(Global(LocalPC)))return;
  LootLogCursorAction("Dropping");
  if(originalDropHeldMoney)originalDropHeldMoney(game,unused,printMessage);
}
using LootTradeFn=void(__fastcall*)(void*,int);
LootTradeFn originalClickedTrade=nullptr;
void __fastcall LootClickedTradeHook(void* wnd,int unused){
  if(LootTradeProtected(wnd))return;
  if(originalClickedTrade)originalClickedTrade(wnd,unused);
}
using LootSellFn=void(__fastcall*)(void*,int,int);
LootSellFn originalRequestSell=nullptr;
void __fastcall LootRequestSellHook(void* wnd,int unused,int param){
  void* item=nullptr;
  if(wnd){ void* slot=nullptr; if(Read(wnd,0x288,slot)&&slot)Read(slot,0,item); }
  if(item&&LootItemProtectedFromSelling(item))return;
  if(originalRequestSell)originalRequestSell(wnd,unused,param);
}
void* origLootCorpseAddr=nullptr;
int __fastcall LootRightClickHook(void* game,int unused,void* entity,int param){
  bool ctrlGate=false; {Guard guard;ctrlGate=cfg.lootCtrlRightClick;}
  if(ctrlGate){
    void* mgr=nullptr; const auto ma=VA(0x809db4,sizeof(void*));
    if(ma&&Read(reinterpret_cast<void*>(ma),0,mgr)&&mgr){
      BYTE ctrl=0; Read(mgr,0x56,ctrl);
      if(!ctrl)return 0;
    }
  }
  using Fn=int(__fastcall*)(void*,int,void*,int);
  return reinterpret_cast<Fn>(origLootCorpseAddr)(game,unused,entity,param);
}
void LootLinkAll(const std::string& channel,const std::string& optionalText){
  void* lw=LootWindowPtr();
  if(!lw||!LootWindowVisible()){ LootPrint("Looting window not visible"); return; }
  struct Info{int id;int count;std::string name;};
  std::vector<Info> items;
  for(int i=0;i<30;++i){ void* it=nullptr; Read(lw,0x1b8+std::size_t(i)*4,it); if(it)items.push_back({int(LootItemId(it)),1,LootItemName(it)}); }
  if(items.empty())return;
  std::sort(items.begin(),items.end(),[](const Info& a,const Info& b){return a.name<b.name;});
  bool compact=false; {Guard guard;compact=cfg.lootCompactLinkAll;}
  if(compact&&items.size()>1){
    std::vector<Info> unpacked=items; items.resize(1);
    for(std::size_t i=1;i<unpacked.size();++i){
      if(unpacked[i].id==items.back().id)items.back().count++;
      else items.push_back(unpacked[i]);
    }
  }
  const char* delimiter=nullptr; bool alt=false; {Guard guard;alt=cfg.lootAltDelimiter;}
  delimiter=alt?" | ":", ";
  auto linkOf=[&](const Info& in){
    std::string s; s.push_back(char(0x12)); s+="0";
    char idbuf[8]; std::snprintf(idbuf,sizeof(idbuf),"%06d",in.id); s+=idbuf; s+=in.name; s.push_back(char(0x12));
    if(in.count>1)s+=" ("+std::to_string(in.count)+")";
    return s;
  };
  if(!channel.empty()){
    const int maxLinks=optionalText.empty()?10:9;
    int linkCount=0; std::string linkText;
    auto flush=[&](){
      if(linkText.empty())return;
      std::string out=linkText;
      if(!optionalText.empty())out+=" "+optionalText;
      void* self=Global(addresses::LocalPlayer);
      auto sendCdecl=[&](std::uintptr_t va){
        using Fn=int(__cdecl*)(void*,const char*);
        static Fn fn=nullptr; 
        fn=reinterpret_cast<Fn>(VA(va,5));
        if(fn&&self)fn(self,out.c_str());
      };
      if(channel.rfind("rs",0)==0){
        using Fn=int(__fastcall*)(void*,int,const char*);
        static Fn fn=nullptr; static bool tried=false;
        if(!tried){tried=true;fn=reinterpret_cast<Fn>(VA(0x49e2e8,5));}
        void* raid=nullptr; const auto ra=VA(0x7914d0,sizeof(void*)); if(ra)Read(reinterpret_cast<void*>(ra),0,raid);
        if(fn&&raid)fn(raid,0,out.c_str());
      }
      else if(channel.rfind("gs",0)==0)sendCdecl(0x4f82a8);
      else if(channel.rfind("gu",0)==0)sendCdecl(0x4f4bd1);
      else if(channel.rfind("ooc",0)==0)sendCdecl(0x4f8346);
      else if(channel.rfind("auc",0)==0)sendCdecl(0x4f8325);
      else sendCdecl(0x4f8172);
      linkText.clear(); linkCount=0;
    };
    for(const auto& in:items){
      if(linkCount)linkText+=delimiter;
      linkCount++; linkText+=linkOf(in);
      if(linkCount>=maxLinks)flush();
    }
    flush();
    return;
  }
  void* mgr=nullptr; const auto ma=VA(0x63d5d0,sizeof(void*));
  if(ma)Read(reinterpret_cast<void*>(ma),0,mgr);
  using GetActiveFn=void*(__thiscall*)(void*);
  static GetActiveFn getActive=nullptr; static bool triedActive=false;
  if(!triedActive){triedActive=true;getActive=reinterpret_cast<GetActiveFn>(VA(0x41114a,5));}
  void* chatWnd=mgr&&getActive?getActive(mgr):nullptr;
  void* edit=nullptr; if(chatWnd)Read(chatWnd,0x138,edit);
  if(!edit){ LootPrint("No active chat window found"); return; }
  std::uint32_t linkCountNow=0; Read(edit,0x204,linkCountNow);
  using ReplaceFn=void(__thiscall*)(void*,ZealCxStrView,int);
  using AddTagFn=void(__thiscall*)(void*,int,const char*);
  using CtorFn=void(__thiscall*)(ZealCxStrView*,const char*);
  using FreeFn=void(__thiscall*)(const void*,void*);
  static ReplaceFn replaceFn=nullptr; static AddTagFn addTagFn=nullptr;
  static CtorFn ctorFn=nullptr; static FreeFn freeFn=nullptr;
  static bool triedFns=false;
  if(!triedFns){
    triedFns=true;
    replaceFn=reinterpret_cast<ReplaceFn>(VA(0x5a3f00,5));
    addTagFn=reinterpret_cast<AddTagFn>(VA(0x5a2920,5));
    ctorFn=reinterpret_cast<CtorFn>(VA(0x575f30,5));
    freeFn=reinterpret_cast<FreeFn>(VA(0x575dc0,5));
  }
  auto replaceSel=[&](const std::string& s){
    if(!replaceFn||!ctorFn)return;
    ZealCxStrView tmp{}; ctorFn(&tmp,s.c_str());
    replaceFn(edit,tmp,0);
    if(freeFn&&tmp.data)freeFn(&tmp,tmp.data);
  };
  for(std::size_t i=0;i<items.size();++i){
    if(i>0)replaceSel(delimiter);
    if(addTagFn&&linkCountNow<10){ addTagFn(edit,items[i].id,items[i].name.c_str()); linkCountNow++; }
    else replaceSel(items[i].name);
    if(items[i].count>1)replaceSel(" ("+std::to_string(items[i].count)+")");
  }
  using SetFocusFn=void(__thiscall*)(void*);
  static SetFocusFn setFocusFn=nullptr; static bool triedFocus=false;
  if(!triedFocus){triedFocus=true;setFocusFn=reinterpret_cast<SetFocusFn>(VA(0x572290,5));}
  if(setFocusFn)setFocusFn(edit);
}
bool LootParseLinkId(const std::string& link,int& idOut,std::string& nameOut){
  if(link.size()<9||link.front()!=char(0x12)||link.back()!=char(0x12))return false;
  const std::string idStr=link.substr(2,6);
  int v=0; const auto r=std::from_chars(idStr.data(),idStr.data()+idStr.size(),v);
  if(r.ec!=std::errc{}||v<=0)return false;
  idOut=v; nameOut=link.substr(8,link.length()-1-8);
  return true;
}
bool LootHandleCommand(const std::string& cmd,const std::vector<std::string>& args){
  auto lowerEq=[&](const std::string& s,const char* want){ return hud::LowerAscii(s)==want; };
  if(cmd=="/hidecorpse"||cmd=="/hc"||cmd=="/hideco"||cmd=="/hidec"){
    if(args.size()==1&&lowerEq(args[0],"looted")){
      bool v=false; {Guard guard;cfg.lootHideLooted=!cfg.lootHideLooted;v=cfg.lootHideLooted;}
      Save();
      LootPrint(v?"Corpses will be hidden after looting.":"Corpses will no longer be hidden after looting.");
    }else if(args.size()==1&&args[0]=="showlast")LootUnhideLast();
    else if(args.size()==1&&args[0]=="npc")LootHideNpcCorpses();
    else LootPrint("/hidecorpse zeal options: looted, showlast, npc");
    return true;
  }
  if(cmd=="/lootall"){
    if(!LootWindowVisible()){ LootPrint("Looting window not visible"); return true; }
    lootAllRemaining=-1;
    if(args.size()>=1){
      int n=0;
      if(ParseIntArg(args[0],n)&&n>=1){ lootAllRemaining=n; LootPrint("Looting up to "+std::to_string(n)+" item(s)."); }
      else { LootPrint("Usage: /lootall [count]"); return true; }
    }
    lootAllPending=true; LootedItemStep();
    return true;
  }
  if(cmd=="/linkall"){
    if(args.size()==1&&args[0]=="compact"){
      bool now=false; {Guard guard;cfg.lootCompactLinkAll=!cfg.lootCompactLinkAll;now=cfg.lootCompactLinkAll;}
      Save();
      LootPrint("Linkall compact mode set to "+std::string(now?"on":"off"));
      return true;
    }
    LootLinkAll(args.empty()?std::string():args[0],args.size()>1?args[1]:std::string());
    return true;
  }
  if(cmd=="/lootlast"){
    const char kMarker=char(0x12);
    if(args.size()>=1&&!args[0].empty()&&args[0].front()==kMarker){
      std::string link=args[0];
      for(std::size_t i=1;i<args.size();++i)link+=" "+args[i];
      int id=0; std::string nm;
      if(LootParseLinkId(link,id,nm)){ Guard guard;cfg.lootLastItem=id; }
      else LootPrint("Error: Invalid link item id: "+link.substr(2,6));
    }else if(args.size()==1){
      int v=0; const auto r=std::from_chars(args[0].data(),args[0].data()+args[0].size(),v);
      if(r.ec==std::errc{}){ v=std::max(0,v); Guard guard;cfg.lootLastItem=v; }
      else LootPrint("Usage: /lootlast <item#> (0 to disable) or /lootlast <itemlink>");
    }else LootPrint("Usage: /lootlast <item#> (0 to disable) or /lootlast <itemlink>");
    int cur=0; {Guard guard;cur=cfg.lootLastItem;}
    Save();
    LootPrint(cur==0?"Loot last item disabled":"Loot last item set to "+std::to_string(cur));
    return true;
  }
  if(cmd=="/lootctrl"){
    bool showUsage=false; bool now=false;
    { Guard guard;
      if(args.empty())cfg.lootCtrlRightClick=!cfg.lootCtrlRightClick;
      else if(args[0]=="on")cfg.lootCtrlRightClick=true;
      else if(args[0]=="off")cfg.lootCtrlRightClick=false;
      else showUsage=true;
      now=cfg.lootCtrlRightClick;
    }
    Save();
    if(showUsage)LootPrint("Usage: /lootctrl, /lootctrl on, /lootctrl off");
    LootPrint("Ctrl right click loot: "+std::string(now?"On":"Off"));
    return true;
  }
  if(cmd=="/protect"){
    LootEnsureProtectedLoaded();
    auto printStatus=[&](){
      bool on=false; int val=10; {Guard guard;on=cfg.protectEnabled;val=cfg.protectValue;}
      if(on)LootPrint("protect: ON, Value: "+std::to_string(val)+" pp, ItemCount: "+std::to_string(lootProtectedItems.size()));
      else LootPrint("protect: OFF",262);
    };
    if(args.size()==1&&args[0]=="on"){ Guard guard;cfg.protectEnabled=true; Save(); }
    else if(args.size()==1&&args[0]=="off"){ Guard guard;cfg.protectEnabled=false; Save(); }
    else if(args.size()==1&&args[0]=="list"){
      LootPrint("Protected items: "+std::to_string(lootProtectedItems.size()));
      for(const auto& it:lootProtectedItems)LootPrint(std::to_string(it.id)+": "+it.name);
    }
    else if(args.size()==1&&args[0]=="cursor"){
      void* ci=Global(LocalPC); void* cursor=nullptr; if(ci)Read(ci,0xd78,cursor);
      if(cursor)LootUpdateProtectedItem(int(LootItemId(cursor)),LootItemName(cursor));
      else LootPrint("No valid item in cursor to toggle protect");
    }
    else if(args.size()==1&&args[0]=="worn"){
      void* ci=Global(LocalPC);
      if(ci)for(int i=0;i<21;++i){ void* it=nullptr; Read(ci,0xd7c+std::size_t(i)*4,it); if(it)LootUpdateProtectedItem(int(LootItemId(it)),LootItemName(it),true); }
    }
    else if(args.size()==2&&args[0]=="value"){
      int v=0; const auto r=std::from_chars(args[1].data(),args[1].data()+args[1].size(),v);
      if(r.ec==std::errc{}&&v>=0){ Guard guard;cfg.protectValue=v; Save(); }
      else LootPrint("Usage: /protect value #: blocks destruction of items with a value > # pp");
    }
    else if(args.size()==2&&args[0]=="item"){
      int v=0; const auto r=std::from_chars(args[1].data(),args[1].data()+args[1].size(),v);
      if(r.ec==std::errc{}&&v>0)LootUpdateProtectedItem(v,"IdOnly");
      else LootPrint("Usage: /protect item #: toggles protection of item_id == #");
    }
    else if(!args.empty()&&!args[0].empty()&&args[0].front()==char(0x12)){
      std::string link=args[0];
      for(std::size_t i=1;i<args.size();++i)link+=" "+args[i];
      int id=0; std::string nm;
      if(LootParseLinkId(link,id,nm))LootUpdateProtectedItem(id,nm);
      else LootPrint("Error: Invalid link item id: "+link.substr(2,6));
    }
    else{
      LootPrint("Usage: /protect on, off: enables or disables protection");
      LootPrint("Usage: /protect list: prints the list of protected item_ids");
      LootPrint("Usage: /protect value #: blocks destruction of items with a value > # pp");
      LootPrint("Usage: /protect item #: toggles protection of item_id == #");
      LootPrint("Usage: /protect <item_link>: toggles item protection from a link");
      LootPrint("Usage: /protect cursor: toggles protection of item in cursor");
      LootPrint("Usage: /protect worn: enables protection of all equipped items");
    }
    printStatus();
    return true;
  }
  return false;
}
void LootInstallRightClickPatch(){
  const auto site=VA(0x532981,5);
  if(!site)return;
  BYTE bytes[5]{}; if(!Read(reinterpret_cast<void*>(site),0,bytes)||bytes[0]!=0xE8)return;
  std::int32_t rel=0; std::memcpy(&rel,bytes+1,4);
  origLootCorpseAddr=reinterpret_cast<void*>(site+5+rel);
  DWORD old=0;
  if(!VirtualProtect(reinterpret_cast<void*>(site+1),4,PAGE_EXECUTE_READWRITE,&old))return;
  const std::int32_t disp=static_cast<std::int32_t>(reinterpret_cast<std::intptr_t>(&LootRightClickHook)-(site+5));
  std::memcpy(reinterpret_cast<void*>(site+1),&disp,4);
  DWORD ign=0; VirtualProtect(reinterpret_cast<void*>(site+1),4,old,&ign);
  FlushInstructionCache(GetCurrentProcess(),reinterpret_cast<void*>(site),5);
}


// ---- Zeal hide_ui_cursor.cpp port (/uicursor) + entity_manager Dump ----
void HudDrawUiCursor() {
  bool enabled = false;
  { Guard guard; enabled = cfg.showCursorUiHidden; }
  if (!enabled || !InGame()) return;
  int screenMode = 0;
  const auto ma = VA(0x63b918, 4); // ScreenMode (3 = UI hidden/F10)
  if (ma) Read(reinterpret_cast<void*>(ma), 0, screenMode);
  if (screenMode != 3) return; // client draws its own cursor with UI visible
  BYTE rmb = 0;
  const auto ra = VA(0x7985ea, 1); // right-mouse-look down
  if (ra) Read(reinterpret_cast<void*>(ra), 0, rmb);
  if (rmb) return;
  if (window && GetForegroundWindow() != GetAncestor(window, GA_ROOT)) return;
  std::int16_t mx = 32767, my = 32767;
  const auto xa = VA(0x798580, 2), ya = VA(0x798582, 2);
  if (!xa || !ya) return;
  Read(reinterpret_cast<void*>(xa), 0, mx);
  Read(reinterpret_cast<void*>(ya), 0, my);
  if (mx == 32767 || my == 32767) return;
  void* mgr = IdWndManager();
  const int sw = mgr ? IdIntAt(mgr, 0xbc) : 0;
  const int sh = mgr ? IdIntAt(mgr, 0xc0) : 0;
  if (sw > 0 && sh > 0 && (mx < 0 || my < 0 || mx >= sw || my >= sh)) return;
  POINT pt{mx, my};
  ScalePointToHudSpace(pt);
  const float viewH = hudViewH > 0 ? hudViewH : (float)(sh > 0 ? sh : 1080);
  const float scale = 20.f * std::clamp(viewH / 1080.f, 0.8f, 3.f) / 19.f;
  static const float kOutline[7][2] = {{0, 0}, {0, 16}, {4, 12}, {7, 18}, {9, 17}, {6, 11}, {11, 11}};
  static const int kTris[5][3] = {{0, 1, 2}, {0, 2, 5}, {0, 5, 6}, {2, 3, 4}, {2, 4, 5}};
  float ox[7], oy[7];
  for (int i = 0; i < 7; ++i) {
    ox[i] = (float)pt.x + kOutline[i][0] * scale;
    oy[i] = (float)pt.y + kOutline[i][1] * scale;
  }
  for (const auto& t : kTris)
    canvas.Tri(canvas.V(ox[t[0]], oy[t[0]], 0xffffffffu), canvas.V(ox[t[1]], oy[t[1]], 0xffffffffu),
               canvas.V(ox[t[2]], oy[t[2]], 0xffffffffu));
  const float lw = std::clamp(scale * 0.07f, 1.f, 3.f);
  for (int i = 0; i < 7; ++i) {
    const int j = (i + 1) % 7;
    canvas.Line(ox[i], oy[i], ox[j], oy[j], 0xff000000u, lw);
  }
}
void EmDumpEntities() {
  void* head = nullptr;
  const auto ha = VA(0x7f9498, sizeof(void*));
  if (ha) Read(reinterpret_cast<void*>(ha), 0, head);
  struct Row { std::uint16_t id; BYTE type; std::string name; void* ent; };
  std::vector<Row> rows;
  for (void* ent = head; ent && rows.size() < 10000;) {
    char buf[64] = {};
    Read(ent, 0x01, buf);
    buf[63] = 0;
    std::uint16_t id = 0;
    Read(ent, 0x94, id);
    BYTE type = 255;
    Read(ent, 0xa8, type);
    rows.push_back({id, type, buf, ent});
    void* next = nullptr;
    if (!Read(ent, 0x7c, next)) break;
    ent = next;
  }
  SsPrint("Num entities: " + std::to_string(rows.size()) + ", Num in manager: " +
          std::to_string(rows.size()));
  for (const auto& r : rows) {
    if (r.type != 0) continue; // players only (Zeal checks validity first)
    if (r.id && Spawn(r.id) == r.ent) {
      char buf[192];
      std::snprintf(buf, sizeof(buf), "[%u]: name: %s, entity: 0x%08x", (unsigned)r.id, r.name.c_str(),
                    (unsigned)(std::uintptr_t)r.ent);
      SsPrint(buf);
    } else {
      SsPrint("MISMATCH: client[" + std::to_string(r.id) + "] entity does not match for name: " + r.name);
    }
  }
  int missing = 0, missingCorpses = 0;
  for (const auto& r : rows) {
    if (r.id && Spawn(r.id) == r.ent) continue;
    if (r.type == 2) {
      ++missingCorpses;
    } else {
      ++missing;
      SsPrint("MISSING: entity[" + std::to_string(r.id) + "]: " + r.name);
      if (!r.id || Spawn(r.id) != r.ent)
        SsPrint("IDARRAY MISMATCH: entity[" + std::to_string(r.id) + "]: " + r.name);
    }
  }
  if (missingCorpses) SsPrint("Missing corpse count: " + std::to_string(missingCorpses));
  (void)missing;
}

void DrawHudOverlay(IDirect3DDevice8 *device, void *render) {
  (void)render; // Quarm: viewport matrix comes from g_viewProj (frame entry)
  TickInstanceGate();
  if (!InGame() || !device)
    return;
  TickNameplateOptions();
  // Windowed mouse lock: confine the cursor to the EQ window (outer
  // rect, so borders/titlebar stay grabbable) while windowed and
  // foreground; released on Alt+Tab focus loss, re-acquired on return.
  {
    static bool cursorClipped = false;
    static RECT cursorClipRect{};
    RECT wantRect{};
    // Root ancestor (top-level EQ window), not the device focus child:
    // clipping to the child inset the lock ~frame-width inside the
    // visible window ("smaller square", 2026-12-24).
    HWND rootWin = window ? GetAncestor(window, GA_ROOT) : nullptr;
    if (!rootWin) rootWin = window;
    const bool wantClip = g_desiredWindowed == 1 && rootWin &&
                          GetForegroundWindow() == rootWin && GetWindowRect(rootWin, &wantRect);
    if (wantClip) {
      if (!cursorClipped || wantRect.left != cursorClipRect.left || wantRect.top != cursorClipRect.top ||
          wantRect.right != cursorClipRect.right || wantRect.bottom != cursorClipRect.bottom) {
        ClipCursor(&wantRect);
        cursorClipped = true;
        cursorClipRect = wantRect;
      }
    } else if (cursorClipped) {
      ClipCursor(nullptr);
      cursorClipped = false;
    }
  }
  LootTickMainLoop();
  Guard guard;
  ++hudFrames;
  const auto *state = GetClientState();
  PlayerSnapshot player;
  ZoneSnapshot zone;
  if (!state || !CachedPlayerSnapshot(player) || !player.positionValid ||
      !player.headingValid || !CachedZoneSnapshot(zone) ||
      !zone.shortNameValid)
    return;
  { std::uint16_t sid=0; if(Read(state->GetLocalPlayer(),0x94,sid)) localId=sid; } // Entity SpawnId
  { void* selfEnt=state->GetLocalPlayer(); void* actorInfo=nullptr; std::int16_t pid=0;
    if(selfEnt&&Read(selfEnt,0x84,actorInfo)&&actorInfo&&Read(actorInfo,0x1c2,pid)) petId=std::uint32_t(pid>0?pid:0); } // ActorInfo->PetID
  if (mapZone!=zone.shortName) {
    previousHealth.clear(); hudSpawns.clear(); spawnTick=0;
  }
  lifeViewer={player.x,player.y,player.z};lifeViewerValid=true;
  RefreshHudSpawns(GetTickCount64());
  ZealCycleMainLoop();
  ZealHandleAutofollow();
  { // Zeal netstat flag (written every main-loop frame)
    const BYTE v=cfg.netstatVisible?1:0;
    if(const auto a=VA(0x7985ec,1))*reinterpret_cast<BYTE*>(a)=v;
  }
  AlarmTick();
  { static std::uint64_t lastTickEdges=0;const std::uint64_t edges=tickTracker.Edges();
    if(edges>lastTickEdges){lastTickEdges=edges;PipeChat("Tick",0);} } // Zeal tick callback`

  // Track the last two targets for /targetprevious, and flush any
  // auto-consent queued by the chat hook (submitting commands from the
  // chat detour itself would re-enter command interpretation).
  {
    void* curTarget=state->GetTarget();
    if(curTarget!=trackedTarget){
      trackedPrevTarget=trackedTarget; trackedPrevTargetId=trackedTargetId;
      trackedTarget=curTarget; trackedTargetId=0;
      if(curTarget){ std::uint16_t id16=0;
        if(Read(curTarget,0x94,id16))trackedTargetId=id16; } // Entity.SpawnId
    }
    if(!pendingConsentName.empty()){
      SubmitHudCommand(("/consent "+pendingConsentName).c_str());
      pendingConsentName.clear();
    }
    while(!pendingHudCommands.empty()){
      SubmitHudCommand(pendingHudCommands.front().c_str());
      pendingHudCommands.pop_front();
    }
  }
  // A noncapturing menu/preview press may be released outside the window.
  if (ownedLeft && !dragging && !(GetAsyncKeyState(VK_LBUTTON)&0x8000)) {
    if (arrowSliding) {arrowSliding=false;Save();}
    mapGesture.Release(GetTickCount64()); ownedLeft=false;
  }
  if (ownedRight && !(GetAsyncKeyState(VK_RBUTTON)&0x8000)) ownedRight=false;
  zoneName = zone.longNameValid ? zone.longName : zone.shortName;
  if (mapZone != zone.shortName) {
    LoadMap(zone.shortName);
    MelodyOnEnterZone(); // Zeal melody EnterZone callback
    HelmOnZone(); // Zeal helm_manager EnterZone callback
    SsOnZone(); // Zeal spellsets CleanUI/InitUI menu reset
    MoOnZone(); // Zeal item_display CleanUI window destroy
  }
  if (zone.characterNameValid) {
    hudCharacterName=zone.characterName;
    if (cfg.triggers && cfg.triggerFile.empty() &&
        triggerLoadedFor!=hudCharacterName) {
      triggerLoadedFor=hudCharacterName;
      int loaded=0; std::string loadError;
      if(!LoadTriggerFile("",hudCharacterName,loaded,loadError))
        lastError="Triggers: "+loadError;
    }
  }
  PublishExternalMap(player);
  if (!window) {
    // Creation parameters are immutable for a device; only query them
    // until the focus window is hooked (retry while that keeps failing).
    D3DDEVICE_CREATION_PARAMETERS creation{};
    if (SUCCEEDED(device->GetCreationParameters(&creation)) &&
        creation.hFocusWindow) {
      window = creation.hFocusWindow;
      SetLastError(0);
      auto previous = SetWindowLongPtrW(window, GWLP_WNDPROC,
                                        reinterpret_cast<LONG_PTR>(&HudWndProc));
      if (previous)
        previousWndProc = reinterpret_cast<WNDPROC>(previous);
      else
        window = nullptr;
    }
  }
  if (window) {
    CurrentHudMousePoint(mouse);
    if (GetTickCount64() - hudPollTick >= 100) {
      // Poll suppressed (Gusto owns mouse): keep EQ's cursor sprite at the
      // real cursor by writing the client-pair globals the sprite draws from.
      const auto ax = VA(0x798580, 2), ay = VA(0x798582, 2);
      SIZE_T written = 0;
      const std::int16_t sx = std::int16_t(std::clamp(int(mouse.x), 0, 32767));
      const std::int16_t sy = std::int16_t(std::clamp(int(mouse.y), 0, 32767));
      if (ax) WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(ax), &sx, 2, &written);
      if (ay) WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(ay), &sy, 2, &written);
    }
  }
  if (!cfg.minimap && !menu && !fullMap && !mapGesture.preview &&
      !cfg.floating && !cfg.hpBars && !cfg.manaBars && !cfg.staminaBars &&
      !cfg.raidBars && !cfg.assistBar && !cfg.expRateShow && !cfg.tickBar &&
      !cfg.chatBubblesPlayers && !cfg.chatBubblesNpcs)
    return;
  // State capture + canvas Init/Begin are owned by DrawHudQuarmFrame.
  D3DVIEWPORT8 viewport{};
  if (FAILED(device->GetViewport(&viewport)))
    return;
  canvas.Begin();
  // Gusto Chat + menu layer (own the buttons reset for this frame):
  // lowered = faint underlay (native-window-alpha-like) + full-alpha clipped
  // overdraw where uncovered (no holes through translucent windows);
  // raised = full-alpha over everything.
  buttons.clear();
  if (cfg.advChat) {
    if (g_chatRaised) {
      DrawAdvChatWindow(viewport);
    } else {
      struct OccRect { float l, t, r, b; };
      OccRect chatR;
      if (advChatBounds.w > 0)
        chatR = {advChatBounds.x, advChatBounds.y, advChatBounds.x + advChatBounds.w, advChatBounds.y + advChatBounds.h};
      else
        chatR = {cfg.advChatX, cfg.advChatY, cfg.advChatX + cfg.advChatW, cfg.advChatY + cfg.advChatH};
      std::vector<OccRect> vis{chatR};
      for (const auto& o : HudNativeOccluderRects()) {
        if (vis.empty()) break;
        std::vector<OccRect> next;
        for (const auto& r : vis) {
          const float il = std::max(r.l, o.l), it = std::max(r.t, o.t);
          const float ir = std::min(r.r, o.r), ib = std::min(r.b, o.b);
          if (il >= ir || it >= ib) { next.push_back(r); continue; }
          if (r.t < it) next.push_back({r.l, r.t, r.r, it});
          if (ib < r.b) next.push_back({r.l, ib, r.r, r.b});
          if (r.l < il) next.push_back({r.l, it, il, ib});
          if (ir < r.r) next.push_back({ir, it, r.r, ib});
        }
        vis = std::move(next);
      }
      const bool fullyVisible = vis.size() == 1 && vis[0].l == chatR.l && vis[0].t == chatR.t &&
                                vis[0].r == chatR.r && vis[0].b == chatR.b;
      if (fullyVisible) {
        DrawAdvChatWindow(viewport);
      } else {
        canvas.SetAlphaScale(0.6f);
        DrawAdvChatWindow(viewport);
        canvas.SetAlphaScale(1.f);
        for (const auto& r : vis) {
          canvas.SetClipRect(true, r.l, r.t, r.r, r.b);
          DrawAdvChatWindow(viewport);
        }
        canvas.SetClipRect(false, 0, 0, 0, 0);
      }
    }
  }
  DrawOverheadBars(render,viewport,player,2);
  if (fullMap || mapGesture.preview)
    DrawFullMap(player, viewport);
  if (cfg.floating)
    DrawEffects(render, viewport, GetTickCount64());
  else
    effects.clear();
  DrawBubbleItemTip(viewport); // bubbles themselves draw in the world pass
  DrawAssistBar(render,viewport,player);
  DrawRaidBars(viewport);
  DrawTriggers(viewport);
  DrawBuffTimers(viewport);
  if (cfg.minimap)
    DrawMinimap(player, viewport);
  DrawExpBar(viewport);
  if (menu) DrawMenu(viewport); // settings menu last: no bars/effects paint over it
  // (Gusto Chat + menu drawn in the world pass.)
  // Desktop cursor forward over Gusto elements (menu/fullmap/owned points):
  // re-assert the OS arrow each frame (EQ/DXVK hide it in fullscreen) and hide
  // EQ's own sprite while we do, avoiding a double cursor. Bare expanded map
  // (no frame/external) keeps the sprite hidden with no OS arrow either.
  const bool panHiding = camLmouseTime &&
      (GetTickCount64() - camLmouseTime > unsigned(std::max(0, cfg.panDelay)));
  const bool osCursor = !ExpandedMapSuppressesCursor() &&
      (menu || fullMap || OwnedPoint(float(mouse.x), float(mouse.y)));
  if (osCursor) {
    SetCursor(LoadCursorW(nullptr,MAKEINTRESOURCEW(32512)));
    ShowCursor(TRUE);
  }
  ZealSetInternalCursorEnable(!osCursor && !panHiding);
  HudDrawUiCursor(); // Zeal hide_ui_cursor: arrow while UI hidden (F10)
  canvas.Flush();
}
void RemoveHudSpawn(std::uint32_t id,void* object) {
  if (!id) return;
  Guard guard;
  if(object){std::array<BYTE,0x160> bytes{};if(Read(object,0,bytes))CaptureLifeSample(object,bytes.data(),GetTickCount64(),InGame());}
  ForgetLifeSpawn(id);
  previousHealth.erase(id);
  std::erase_if(hudSpawns,[&](const auto& e){ return e.id==id; });
  std::erase_if(effects,[&](const auto& e){ return e.target==id; });
}
void ResetHudState() {
  ZealSetInternalCursorEnable(true); // let the game draw the cursor outside gameplay
  MelodyHandleDeactivateUi(); // Zeal melody DeactivateUI callback
  ShutdownPipes();
  TellCleanUI();
  Guard guard;
  ResetLifeEffects();lifeViewerValid=false;
  effects.clear(); lastAttackerByVictim.clear(); lastVictimByAttacker.clear(); AssistClean(); ZealCycleOnZone();
  triggerEvents.clear(); rollPlayerState.clear();
  hudSpawns.clear(); previousHealth.clear(); spawnTick=0; mapGesture.Cancel();
  trackedTarget=trackedPrevTarget=nullptr; trackedTargetId=trackedPrevTargetId=0;
  draggingCorpseId=0; draggingCorpseName.clear();
  pendingConsentName.clear(); pendingHudCommands.clear(); expResetPending=true;
  localBuffs.clear(); tickTracker=hud::TickTracker{}; aaExpTracker=hud::ExpRateTracker{};
  externalMapData.reset(); UpdateExternalMap({}); arrowSliding=false;
  map = {};
  mapZone.clear();
  zoneName.clear();
  localId = petId = 0;
  localManaCurrent=-1; localManaMaximum=0;
  if (ownedFov && lastCamera)
    StoreFloat(static_cast<BYTE *>(lastCamera) + 4, savedFov);
  ownedFov = false;
  lastCamera = nullptr;
  cameraTick = 0;
  menu = dragging = false; // fullMap persists across zoning (cfg.mapExpanded)
  ownedLeft = ownedRight = false;
  flushNativeMouse=false; worldLeftHeld=worldRightHeld=false;
  buttons.clear();
}
void ShutdownHudOverlay() {
  ShutdownPipes();
  CloseExternalMap();
  Guard guard;
  ResetLifeEffects();
  if (window && previousWndProc &&
      reinterpret_cast<WNDPROC>(GetWindowLongPtrW(window, GWLP_WNDPROC)) ==
          &HudWndProc)
    SetWindowLongPtrW(window, GWLP_WNDPROC,
                      reinterpret_cast<LONG_PTR>(previousWndProc));
  window = nullptr;
  previousWndProc = nullptr;
  cfg.camera = false;
  UpdateZoom();
  if (ownedFov && lastCamera)
    StoreFloat(static_cast<BYTE *>(lastCamera) + 4, savedFov);
  ownedFov = false;
  ReleaseCachedStateBlock();
  canvas.Release();
  ReleaseRingTextures();
}
std::string NormName(std::string_view s);
bool ConsentEligible(const std::string& name);
bool AdvParseChannelTellNumber(const char* text,int& numOut){
  if(!text)return false;
  const std::string low=hud::LowerAscii(text);
  std::size_t pos=low.find(" tells ");
  std::size_t skip=7;
  if(pos==std::string::npos){ pos=low.find(" tell "); skip=6; }
  if(pos==std::string::npos)return false;
  std::size_t i=pos+skip;
  std::size_t j=i;
  while(j<low.size()&&std::isalpha(static_cast<unsigned char>(low[j])))++j;
  if(j==i||j>=low.size()||low[j]!=':')return false;
  ++j;
  if(j>=low.size()||!std::isdigit(static_cast<unsigned char>(low[j])))return false;
  int v=0;
  const auto r=std::from_chars(low.data()+j,low.data()+low.size(),v);
  if(r.ec!=std::errc{}||v<1||v>10)return false;
  numOut=v;
  return true;
}
bool XtellRecentInvalidCmd(const char* text); // defined below
bool HudShouldSuppressNativeChat(int chatColor, const char* text) {
  if (XtellRecentInvalidCmd(text)) return true;
  if (CfShouldSuppressText(text, chatColor)) return true; // Zeal chatfilter suppression
  if (!cfg.mainChatFiltersOff || !cfg.advChat || !text) return false;
  int tab = 0;
  int chanNum = 0;
  const bool chanTell = (chatColor == 257 || chatColor == 308) && AdvParseChannelTellNumber(text, chanNum);
  if (chanTell) tab = AdvChannels; // LFG/Ports/custom arrive as tell-type lines; checked before the tell-windows bypass (they are not person tells)
  else if (cfg.tellWindowsEnabled && (chatColor == 257 || chatColor == 308)) return false; // route via AddOutputText to tell windows
  else if (chatColor == 263 || chatColor == 314) tab = AdvOther; // /em displays in Other
  else if (!AdvChannelForColorCode(chatColor, tab)) tab = ClassifyAdvChannel(text);
  if (!((cfg.advChatFilters >> tab) & 1u)) return false; // tab deselected in Gusto Chat: line returns to the native window
  if (tab == AdvChannels) {
    int chanIdx = -1;
    if (chanTell) chanIdx = chanNum;
    else if (chatColor >= 290 && chatColor <= 300) chanIdx = chatColor - 290;
    else if (chatColor >= 315 && chatColor <= 324) chanIdx = chatColor - 314;
    else if (AdvParseChannelTellNumber(text, chanNum)) chanIdx = chanNum;
    if (chanIdx >= 0 && chanIdx <= 10 && !((cfg.advChannelMask >> chanIdx) & 1u)) return false; // channel unchecked in the popup: line returns to the native window
  }
  return true;
}
std::map<int,std::string> advKnownChannels; // chat channel number -> name (from "Channels: ..." system line)
void AdvParseChannelsLine(const char* text){
  if(!text)return;
  const std::string_view sv(text);
  const auto pos=sv.find("Channels:");
  if(pos==std::string_view::npos)return;
  advKnownChannels.clear(); // this line lists every joined channel; drop stale entries (e.g. after /leave)
  std::size_t i=pos+9;
  while(i<sv.size()){
    while(i<sv.size()&&!(sv[i]>='0'&&sv[i]<='9'))++i;
    if(i>=sv.size())break;
    int num=0; const auto r1=std::from_chars(sv.data()+i,sv.data()+sv.size(),num);
    if(r1.ec!=std::errc{})break;
    i=std::size_t(r1.ptr-sv.data());
    if(i>=sv.size()||sv[i]!='=')break;
    ++i;
    const auto open=sv.find('(',i);
    if(open==std::string_view::npos)break;
    const std::string name(sv.substr(i,open-i));
    if(num>=1&&num<=10&&!name.empty())advKnownChannels[num]=name;
    const auto close=sv.find(')',open);
    if(close==std::string_view::npos)break;
    i=close+1; // skip the "(count)" population; its digits are not the next channel number
  }
}
std::string AdvChanDefaultName(int chanIdx){
  switch(chanIdx){ case 1: return "General"; case 2: return "LFG"; case 3: return "Ports"; default: return {}; }
}
bool XtellRecentInvalidCmd(const char* text) {
  return text && g_lastXtellSendTick && GetTickCount64() - g_lastXtellSendTick < 3000 &&
         std::strstr(text, "That is not a valid command") != nullptr;
}
void HudChatText(const char* text, int chatColor) {
  if(!text)return;
  Guard guard;
  QeCaptureLine(text, chatColor); // QuarmChar-Exporter server-reply capture (raw lines)
  if (XtellRecentInvalidCmd(text)) return; // game rejects the xtell-shaped command; omit entirely
  if (CfShouldSuppressText(text, chatColor)) return; // Zeal chatfilter suppression
  std::string aiReplaced;
  if (AiTryAutoInvite(text, chatColor, aiReplaced)) {
    text = aiReplaced.c_str();
    chatColor = 0; // Zeal CHATCOLOR_DEFAULT
  }
  if (OfCapturePopflags(text, chatColor)) text = ""; // Zeal outputfile popflags hide
  {
    std::string stamped = HudTimestampedText(HudClassTagText(text).c_str());
    int advChannel = 0;
    int chanIdx = -1;
    int chanNum = 0;
    const bool chanTellText = (chatColor == 257 || chatColor == 308) && AdvParseChannelTellNumber(text, chanNum);
    bool codeKnown = AdvChannelForColorCode(chatColor, advChannel);
    if (chanTellText) { advChannel = AdvChannels; chanIdx = chanNum; codeKnown = true; }
    else if (!codeKnown) { // known codes win over text patterns
      advChannel = ClassifyAdvChannel(std::string_view(text));
      if (advChannel == AdvChannels && AdvParseChannelTellNumber(text, chanNum)) chanIdx = chanNum;
    }
    else if (advChannel == AdvChannels) {
      if (chatColor >= 290 && chatColor <= 300) chanIdx = chatColor - 290;
      else if (chatColor >= 315 && chatColor <= 324) chanIdx = chatColor - 314;
    }
    if (chatColor == 290) AdvParseChannelsLine(text); // "Channels: 1=General(34),..."
    advChatLines.push_back({stamped, advChannel, AdvPlayerChatColor(chatColor), "", false, chanIdx});
    if (advChatStick) advChatScroll = 0; else advChatScroll++; // follow bottom only when already at bottom; keep scrolled-up place otherwise
    if (advChatLines.size() > 1000) advChatLines.erase(advChatLines.begin(), advChatLines.begin() + (advChatLines.size() - 1000));
  }
  const std::string_view line=text;
  const auto sender=hud::ParseTellSender(line);
  if(!sender.empty())RecordTell(sender);
  if(cfg.autoConsent&&!sender.empty()){
    if(const auto consentFrom=hud::ConsentMeTellSender(line);
       !consentFrom.empty()&&(cfg.autoConsentAll||ConsentEligible(consentFrom)))
      pendingConsentName=consentFrom;
  }
  const bool isInvite=line.find(" invites you to join ")!=std::string_view::npos;
  const bool tellLike=!sender.empty()||
      line.find(" tells you")!=std::string_view::npos||
      line.find(" told you")!=std::string_view::npos||
      line.find(" says to you")!=std::string_view::npos;
  if(cfg.tellSound&&tellLike)PlayTellSound();
  if(cfg.inviteSound&&isInvite)PlayInviteSound();
  if(cfg.chatBubblesPlayers||cfg.chatBubblesNpcs){
    std::string saySpeaker, sayMessage;
    std::string detSubject;
    int detZapKind = 0; // 3 = detrimental landing (red), 1 = beneficial landing (blue)
    if (hud::ParseDetrimentalSpellHit(line, detSubject) || hud::ParseDetrimentalEffect(line, detSubject) ||
        MatchDetrimentalSpellMessage(line, detSubject))
      detZapKind = 3;
    else if (MatchBeneficialSpellMessage(line, detSubject))
      detZapKind = 1;
    if (detZapKind == 3 ? cfg.zapDetrimental : (detZapKind == 1 && cfg.zapCasts)) { // spell effect landing: colored zap over the recipient's head
      std::string_view dline = line;
      while (!dline.empty() && (dline.front() == ' ' || dline.front() == '\t')) dline.remove_prefix(1);
      if (!dline.empty() && dline.front() == '[') {
        const auto cl = dline.find("] ");
        if (cl != std::string_view::npos && cl < 32) dline.remove_prefix(cl + 2);
      }
      const std::string dlow = hud::LowerAscii(std::string(dline));
      const HudSpawn* localSelf = nullptr;
      for (const auto& e : hudSpawns) if (e.id == localId) { localSelf = &e; break; }
      const HudSpawn* detTarget = nullptr;
      auto detBubbleKey = [](std::string_view n) {
        // Client stripName semantics: Entity names carry numeric suffixes
        // ("a_diaku_death_knight001") and apostrophe suffixes; drop digits,
        // stop at an apostrophe, underscores become spaces.
        std::string k = hud::LowerAscii(MercBaseName(n));
        std::string out;
        for (char c : k) {
          if (static_cast<unsigned char>(c) == 39) break; // apostrophe
          if (c == '_') c = ' ';
          if (c >= '0' && c <= '9') continue;
          out += c;
        }
        while (!out.empty() && out.back() == ' ') out.pop_back();
        std::size_t b = 0;
        while (b < out.size() && out[b] == ' ') ++b;
        return out.substr(b);
      };
      if (localSelf && hud::LowerAscii(detSubject) == "you") {
        detTarget = localSelf;
      } else if (localSelf) {
        // Equality match on the parsed victim/subject (article-insensitive).
        std::string want = detBubbleKey(detSubject);
        std::string wantNoArt = want;
        if (wantNoArt.rfind("a ", 0) == 0) wantNoArt.erase(0, 2);
        else if (wantNoArt.rfind("an ", 0) == 0) wantNoArt.erase(0, 3);
        float bestD2 = cfg.bubbleDistance * cfg.bubbleDistance;
        for (const auto& e : hudSpawns) {
          const std::string k = detBubbleKey(e.name);
          if (k != want && k != wantNoArt) continue;
          const float d2 = hud::DistanceSq(e.position, localSelf->position);
          if (d2 <= bestD2) { bestD2 = d2; detTarget = &e; }
        }
        if (!detTarget && detZapKind != 0 && (dlow.rfind(hud::LowerAscii(detSubject), 0) == 0 || dlow.find(" was hit by non-melee") != std::string::npos)) {
          // Prefix match at line start (subject-first forms only; never
          // for caster-form hits, where the line starts with the caster).
          std::size_t bestLen = 0;
          for (const auto& e : hudSpawns) {
            const std::string low = detBubbleKey(e.name);
            if (low.size() >= dlow.size() || dlow.compare(0, low.size(), low) != 0) continue;
            if (dlow[low.size()] != ' ') continue;
            if (low.size() <= bestLen) continue;
            if (hud::DistanceSq(e.position, localSelf->position) > cfg.bubbleDistance * cfg.bubbleDistance) continue;
            bestLen = low.size();
            detTarget = &e;
          }
        }
      }

      if (detTarget && localSelf) {
        const bool typeOk = detTarget->type == 0 ? cfg.chatBubblesPlayers : cfg.chatBubblesNpcs;
        const float dd2 = hud::DistanceSq(detTarget->position, localSelf->position);
        if (typeOk && dd2 <= cfg.bubbleDistance * cfg.bubbleDistance) {
          std::string dkey = detBubbleKey(detTarget->name);
          std::erase_if(chatBubbles, [&](const ChatBubble& b) { return b.targetId == detTarget->id || b.speakerKey == dkey; });
          if (chatBubbles.size() >= 32) chatBubbles.erase(chatBubbles.begin());
          chatBubbles.push_back({detTarget->id, reinterpret_cast<std::uintptr_t>(detTarget->object), dkey, std::string(dline), hud::ParseBubbleSegments(dline), 0.f, 0, true, detZapKind});
        }
      }
    } else if(hud::ParseSayChatLine(line,saySpeaker,sayMessage)){
      const HudSpawn* local=nullptr;
      for(const auto& e:hudSpawns)if(e.id==localId){local=&e;break;}
      if(!local){
      } else {
        if(hud::LowerAscii(saySpeaker)=="you")saySpeaker=local->name;
        auto bubbleKey=[](std::string_view n){
          std::string k=hud::LowerAscii(MercBaseName(n));
          for(char& c:k)if(c=='_')c=' ';
          return k;
        };
        const std::string want=bubbleKey(saySpeaker);
        const HudSpawn* best=nullptr; const float bestD2Limit=cfg.bubbleDistance*cfg.bubbleDistance; float bestD2=bestD2Limit; // within bubbleDistance units (default 200)
        const HudSpawn* nearest=nullptr; float nearestD2=1e30f;
        for(const auto& e:hudSpawns){
          if(bubbleKey(e.name)!=want)continue;
          const float d2=hud::DistanceSq(e.position,local->position);
          if(d2<nearestD2){nearest=&e;nearestD2=d2;}
          if(d2<=bestD2){best=&e;bestD2=d2;}
        }
        if(best&&((best->type==0&&cfg.chatBubblesPlayers)||(best->type!=0&&cfg.chatBubblesNpcs))){
          std::erase_if(chatBubbles,[&](const ChatBubble& b){return b.targetId==best->id||b.speakerKey==want;});
          if(chatBubbles.size()>=32)chatBubbles.erase(chatBubbles.begin());
          chatBubbles.push_back({best->id,reinterpret_cast<std::uintptr_t>(best->object),want,sayMessage,hud::ParseBubbleSegments(sayMessage),0.f,0});
          lastSayChatColor = chatColor;
          {
            std::string rawHex;
            std::string_view rawView = line;
            if (rawView.size() > 100) rawView = rawView.substr(0, 100);
            for (char ch : rawView) {
              const auto uc = static_cast<unsigned char>(ch);
              if (uc >= 32 && uc < 127 && ch != '\\') rawHex += ch;
              else {
                const char* hexd = "0123456789ABCDEF";
                rawHex += "\\x"; rawHex += hexd[uc >> 4]; rawHex += hexd[uc & 15];
              }
            }
          }
        } else if(best){
        } else if(nearest){
        } else {
        }
      }
    } else if (chatColor == 263 || chatColor == 314 || chatColor == 264 ||
               line.find("begins to cast a spell") != std::string_view::npos ||
               line.find("begin casting") != std::string_view::npos) { // emotes + spell casts: zap bubbles never for gsay/raid/guild
      bool emoteDone = false;
      const HudSpawn* local2 = nullptr;
      for (const auto& e : hudSpawns) if (e.id == localId) { local2 = &e; break; }
      if (local2) {
        std::string_view eline = line;
        while (!eline.empty() && (eline.front() == ' ' || eline.front() == '\t')) eline.remove_prefix(1);
        if (!eline.empty() && eline.front() == '[') {
          const auto cl = eline.find("] ");
          if (cl != std::string_view::npos && cl < 32) eline.remove_prefix(cl + 2);
        }
        const std::string elower = hud::LowerAscii(eline);
        const HudSpawn* esp = nullptr;
        std::size_t espLen = 0;
        float espD2 = 1e30f;
        std::string espChatName;
        for (const auto& e : hudSpawns) {
          std::string chatName = MercBaseName(e.name);
          for (char& c : chatName) if (c == '_') c = ' ';
          const std::string low = hud::LowerAscii(chatName);
          if (low.size() >= eline.size() || elower.compare(0, low.size(), low) != 0) continue;
          if (elower[low.size()] != ' ') continue;
          if (low.size() <= espLen) continue;
          esp = &e; espLen = low.size();
          espD2 = hud::DistanceSq(e.position, local2->position);
          espChatName = chatName;
        }
        if (!esp && elower.rfind("you begin cast", 0) == 0) { // "You begin casting <spell>."
          esp = local2; espLen = 3; espD2 = 0.f; // own casts: "You begin to cast a spell."
        }
        if (esp && espD2 <= cfg.bubbleDistance*cfg.bubbleDistance) {
          std::string_view emsg = eline.substr(espLen + 1);
          while (!emsg.empty() && emsg.front() == ' ') emsg.remove_prefix(1);
          std::string firstWord = hud::LowerAscii(emsg.substr(0, emsg.find(' ')));
          static const char* kCombatVerbs[] = {"hits","hit","tries","misses","pierces","backstabs","slashes","crushes","bashes","kicks","bites","stings","punches","casts","conjures","swings","attacks","is","was","dies","flees","points"};
          bool combat = false;
          for (const char* v : kCombatVerbs) if (firstWord == v) combat = true;
          if (emsg.find(" damage") != std::string_view::npos ||
              emsg.find(" tries to ") != std::string_view::npos) combat = true;
          const bool typeOk = esp->type == 0 ? cfg.chatBubblesPlayers : cfg.chatBubblesNpcs;
          const bool isCastLine = elower.find("begins to cast") != std::string::npos ||
                                  elower.find("begin casting") != std::string::npos;
          const int zapKind = 2; // green /em emotes only in this branch; spell effects zap on landing (beneficial blue / detrimental red)
          const bool zapOn = !isCastLine && (chatColor == 263 || chatColor == 314) && cfg.zapEmotes;
          if (!combat && !emsg.empty() && typeOk && zapOn) {
            std::string ekey = hud::LowerAscii(MercBaseName(esp->name));
            for (char& c : ekey) if (c == '_') c = ' ';
            std::erase_if(chatBubbles, [&](const ChatBubble& b) { return b.targetId == esp->id || b.speakerKey == ekey; });
            if (chatBubbles.size() >= 32) chatBubbles.erase(chatBubbles.begin());
            chatBubbles.push_back({esp->id, reinterpret_cast<std::uintptr_t>(esp->object), ekey, std::string(emsg), hud::ParseBubbleSegments(emsg), 0.f, 0, true, zapKind});
            emoteDone = true;
          } else if (combat) {
          }
        }
      }
    }
  }
  if(!cfg.triggers||triggerRules.empty())return;
  const auto now=GetTickCount64();
  for(const auto& rule:triggerRules){
    bool match=false;
    try{ match=std::regex_match(text,rule.pattern); }catch(...){ match=false; }
    if(match){ hud::ActivateTriggerEvent(triggerEvents,rule.def,now); break; }
  }
}
std::string SelfDisplayName() {
  if(!hudCharacterName.empty())return hudCharacterName;
  for(const auto& e:hudSpawns)if(e.id==localId)return e.name;
  return {};
}
std::string NormName(std::string_view s){
  // Names may carry EQ link markers (\x12<token>Name\x12); strip any
  // leading/trailing non-letters so comparisons use the clean name.
  auto isAlpha=[](char c){return (c>='A'&&c<='Z')||(c>='a'&&c<='z');};
  while(!s.empty()&&!isAlpha(s.front()))s.remove_prefix(1);
  while(!s.empty()&&!isAlpha(s.back()))s.remove_suffix(1);
  return hud::LowerAscii(s);
}
bool KnownPlayerName(std::string_view name) {
  if(name.empty())return false;
  const std::string want=NormName(name);
  if(want==NormName(SelfDisplayName()))return true;
  for(const auto& e:hudSpawns){
    if(e.type!=0)continue;
    if(want==NormName(e.name))return true;
  }
  for(const auto& r:RaidRoster())if(want==NormName(r.name))return true;
  return false;
}
std::optional<std::string> HudAbbreviateChat(const char* text, bool logLine) {
  if(!text)return std::string{};
  Guard guard;
  if(cfg.abbrevChat<=0){lastChatDiag="abbr:off";return hud::StripMercFromChat(text);}
  if(cfg.abbrevChat==1&&logLine){lastChatDiag="abbr:logskip";return hud::StripMercFromChat(text);}
  auto result=hud::AbbreviateChatLine(text,SelfDisplayName(),rollPlayerState);
  if(result.suppress){lastChatDiag="abbr:suppress";return std::nullopt;}
  // Only rewrite lines spoken by known players. NPC/pet dialogue and
  // other quoted lines keep their original form.
  const std::string& rewritten=result.text;
  const auto bracket=rewritten.find("] [");
  if(bracket!=std::string::npos){
    const auto senderBegin=bracket+3;
    const auto senderEnd=rewritten.find("]:",senderBegin);
    if(senderEnd!=std::string::npos&&
       !KnownPlayerName(std::string_view(rewritten).substr(senderBegin,senderEnd-senderBegin))){
      lastChatDiag="abbr:unknown";
      return hud::StripMercFromChat(text);
    }
    lastChatDiag="abbr:ok";
  }
  if(result.text==text)lastChatDiag="abbr:model-raw";
  return hud::StripMercFromChat(result.text);
}
// RoF2-native class identification in chat: RoF2 renders STML color
// tags literally, so instead of coloring the sender name we prefix it
// with its class tag ("[WAR] [Bob]: ..." abbreviated, "[WAR] Bob says"
// raw). Only known players are tagged.
std::string HudClassTagText(const char* text) {
  if(!text||!cfg.classChatColors)return text?text:"";
  Guard guard;
  // Cache the name->class map for 250ms: rebuilding it (with a string
  // allocation per spawn) on every chat line caused visible slowdown
  // in busy chat.
  static std::unordered_map<std::string,int> cachedMap;
  static int cachedSelfCls=0;
  static ULONGLONG cachedAt=0;
  if(GetTickCount64()-cachedAt>=250){
    cachedAt=GetTickCount64();
    cachedMap.clear(); cachedSelfCls=0;
    for(const auto& e:hudSpawns){
      if(e.type!=0||e.cls<1||e.cls>16)continue;
      cachedMap[NormName(e.name)]=e.cls;
      if(e.id==localId)cachedSelfCls=e.cls;
    }
  }
  const auto& byLower=cachedMap;
  const int selfCls=cachedSelfCls;
  auto shortFor=[&](std::string_view name)->std::string{
    const auto it=byLower.find(NormName(name));
    const int cls=it!=byLower.end()?it->second:
        ((name=="You"||name=="you")?selfCls:0);
    lastChatDiag="tag "+std::string(name)+" cls="+std::to_string(cls)+
        " map="+std::to_string(byLower.size());
    return cls>=1&&cls<=16?hud::ClassShortName(cls):"";
  };
  const std::string_view line=text;
  if(line.starts_with("[")){
    const auto sep=line.find("] [");
    const auto end=sep==std::string_view::npos
        ?std::string_view::npos:line.find("]:",sep+3);
    if(end==std::string_view::npos){
      lastChatDiag="tag:abbrparsefail";
      return text;
    }
    const std::string_view sender=line.substr(sep+3,end-(sep+3));
    const std::string tag=shortFor(sender);
    if(!tag.empty()){
      // Class tag replaces the channel prefix: "[MNK Amgeon]: ..." .
      std::string out="[";
      out+=tag+" ";
      out.append(line.substr(sep+3));
      return out;
    }
    return text;
  }
  auto isAlpha=[](char c){return (c>='A'&&c<='Z')||(c>='a'&&c<='z');};
  // Skip leading markup/link bytes (\x12 markers, <a...> tags, token digits).
  std::size_t i=0;
  while(i<line.size()&&!isAlpha(line[i])){
    if(line[i]=='<'){
      const auto close=line.find('>',i);
      if(close==std::string_view::npos)return text;
      i=close+1;
    }else ++i;
  }
  std::size_t j=i;
  while(j<line.size()&&isAlpha(line[j]))++j;
  if(j==i||j>=line.size())return text;
  const std::string_view name=line.substr(i,j-i);
  // Skip markup/spaces between the name and the verb
  // ("<a ...>Amgeon</a> tells ...").
  std::size_t k=j;
  for(;;){
    while(k<line.size()&&(line[k]==' '||line[k]=='\t'||line[k]=='\x12'))++k;
    if(k<line.size()&&line[k]=='<'){
      const auto close=line.find('>',k);
      if(close==std::string_view::npos)return text;
      k=close+1;
      continue;
    }
    break;
  }
  if(k>=line.size())return text;
  static constexpr std::string_view verbs[]={
      "says","tell","tells","say","shouts","shout","auctions","yells","yell"};
  const std::string_view after=line.substr(k);
  bool speech=false;
  for(std::string_view verb:verbs)
    if(after.starts_with(verb)&&(after.size()==verb.size()||after[verb.size()]==' '||after[verb.size()]=='\''))speech=true;
  if(!speech)return text;
  const std::string tag=shortFor(name);
  if(tag.empty())return text;
  return "["+tag+"] "+std::string(text);
}
std::string HudTimestampedText(const char* text) {
  if(!text)return {};
  Guard guard;
  if(cfg.chatTimestamps<=0)return text;
  SYSTEMTIME local{};
  GetLocalTime(&local);
  const auto stamp=hud::FormatChatTimestamp(cfg.chatTimestamps,local.wHour,
                                            local.wMinute,local.wSecond);
  if(stamp.empty())return text;
  return stamp+" "+text;
}
void RecordOutgoingTell(const std::string& name) {
  Guard guard;
  RecordTell(name);
}
std::vector<std::string> HudTellCandidates(const std::string& prefix) {
  Guard guard;
  std::vector<std::string> names=tellHistory;
  for(const auto& e:RaidRoster())names.push_back(e.name);
  const auto& grouped=GroupPlayerIds();
  for(const auto& e:hudSpawns)if(e.type==0&&grouped.contains(e.id))names.emplace_back(e.name);
  for(const auto& e:hudSpawns)if(e.type==0)names.emplace_back(e.name);
  std::string self;
  for(const auto& e:hudSpawns)if(e.id==localId){self=e.name;break;}
  if(!self.empty())
    names.erase(std::remove(names.begin(),names.end(),self),names.end());
  return hud::FilterTellCandidates(names,prefix);
}
bool ConsentEligible(const std::string& name){
  if(name.empty())return false;
  const std::string wanted=NormName(name);
  int selfGuild=0;
  for(const auto& e:hudSpawns)if(e.id==localId){selfGuild=e.guild;break;}
  for(const auto& e:hudSpawns){
    if(e.type!=0||NormName(e.name)!=wanted)continue;
    if(GroupPlayerIds().contains(e.id))return true;
    if(RaidPlayerNames().contains(e.name))return true;
    return selfGuild>0&&e.guild==selfGuild;
  }
  return RaidPlayerNames().contains(name);
}
std::string ReadSpawnName(void* spawn){
  // Quarm Entity.Name (+0x01, 30 bytes); corpses are "Name's_corpse0".
  char buf[31]{};
  if(!spawn||!Read(spawn,0x01,buf))return {};
  buf[sizeof(buf)-1]='\0';
  return buf;
}
struct CorpseCandidate{void* object=nullptr;std::uint32_t id=0;std::string rawName;};
// Quarm has no RoF2 DisplayedName field; Entity.Name is the corpse label.
std::string ReadDisplayedName(void* spawn){ return ReadSpawnName(spawn); }
// Zeal: player corpses are EntityTypes::PlayerCorpse (3) named
// "Name's_corpse0" (cf. RaidBars::FindNearestCorpse).
bool IsPcCorpseSpawnAt(void* spawn){
  BYTE type=255;
  if(!spawn||!Read(spawn,0xa8,type))return false;
  return type==3;
}
bool NearestPlayerCorpse(float maxDist,CorpseCandidate& out){
  float selfX=0,selfY=0;bool haveSelf=false;
  for(const auto& e:hudSpawns)if(e.id==localId){selfX=e.position.x;selfY=e.position.y;haveSelf=true;break;}
  if(!haveSelf)return false;
  void* spawn=Global(SpawnManager); // EntListPtr var -> Entity list head
  std::unordered_set<void*> seen;
  float bestSq=maxDist*maxDist;bool found=false;
  while(spawn&&seen.size()<4096&&seen.insert(spawn).second){
    BYTE magic=0,type=255;std::uint16_t id16=0;float x=0,y=0;void* next=nullptr;
    if(!Read(spawn,0,magic)||magic!=0x03)break; // Zeal StructType validity
    Read(spawn,0xa8,type);Read(spawn,0x94,id16); // Type, SpawnId (WORD)
    if(type==3){
      Read(spawn,0x4c,x);Read(spawn,0x48,y); // semantic X,Y (memory Y,X)
      const float dx=x-selfX,dy=y-selfY,distSq=dx*dx+dy*dy;
      if(distSq<bestSq){
        bestSq=distSq;
        out={spawn,id16,ReadSpawnName(spawn)};
        found=true;
      }
    }
    if(!Read(spawn,0x7c,next))break; // Entity.Next
    spawn=next;
  }
  return found;
}
std::string NearestPlayerCorpseOwner(float maxDist){
  CorpseCandidate corpse;
  if(!NearestPlayerCorpse(maxDist,corpse))return {};
  return hud::StripCorpseOwnerName(corpse.rawName);
}
// Zeal /drag convenience on RoF2's native /corpsedrag: drag the targeted
// player corpse, or auto-target the nearest one within 250 units first.
std::string DragCommand(const std::string& arg){
  if(arg=="off"||arg=="stop"||arg=="drop"){
    // Drop needs the dragged corpse targeted (native /corpsedrop acts
    // on the current target), so re-target it by name first.
    if(!draggingCorpseName.empty())
      QueueHudCommand("/target "+draggingCorpseName);
    QueueHudCommand("/corpsedrop");
    draggingCorpseId=0;
    draggingCorpseName.clear();
    return "Drag stopped.";
  }
  const auto* state=GetClientState();
  void* target=state?state->GetTarget():nullptr;
  std::uint32_t targetId=0;
  if(target&&IsPcCorpseSpawnAt(target)){
    std::uint16_t id16=0;
    if(Read(target,0x94,id16))targetId=id16; // Entity.SpawnId (WORD)
    std::string corpseName=ReadSpawnName(target);
    if(targetId&&targetId==draggingCorpseId){
      draggingCorpseId=0;
      draggingCorpseName.clear();
      QueueHudCommand("/corpsedrop");
      return "Drag stopped.";
    }
    draggingCorpseId=targetId;
    draggingCorpseName=corpseName;
    QueueHudCommand("/corpsedrag");
    return {};
  }
  CorpseCandidate corpse;
  if(NearestPlayerCorpse(250.f,corpse)&&!corpse.rawName.empty()){
    if(corpse.id&&corpse.id==draggingCorpseId){
      draggingCorpseId=0;
      draggingCorpseName.clear();
      QueueHudCommand("/target "+corpse.rawName);
      QueueHudCommand("/corpsedrop");
      return "Drag stopped.";
    }
    draggingCorpseId=corpse.id;
    draggingCorpseName=corpse.rawName;
    QueueHudCommand("/target "+corpse.rawName);
    QueueHudCommand("/corpsedrag");
    return {};
  }
  // Alias fallback: behave exactly like native /corpsedrag on the
  // current target even when corpse detection above misses.
  QueueHudCommand("/corpsedrag");
  return {};
}
std::string TellConsentCommand(){
  const auto* state=GetClientState();
  std::string owner;
  if(state){
    void* target=state->GetTarget();
    if(target&&IsPcCorpseSpawnAt(target))
      owner=hud::StripCorpseOwnerName(ReadSpawnName(target));
  }
  if(owner.empty())owner=NearestPlayerCorpseOwner(50.f);
  if(owner.empty())
    return "TellConsent: target a player corpse (or get within 50 units of one).";
  QueueHudCommand("/tell "+owner+" Consent me");
  return "TellConsent: told "+owner+" 'Consent me'.";
}
std::string ConsentClassCommand(int cls,const char* label){
  int count=0;
  for(const auto& m:RaidRoster())if(m.cls==cls&&!m.name.empty()){
    QueueHudCommand("/consent "+m.name);
    ++count;
  }
  if(!count)return std::string("No ")+label+" in raid to consent.";
  return "Consented "+std::to_string(count)+" "+label+" in raid.";
}
std::string TargetPreviousCommand(){
  if(!trackedPrevTargetId)return "No previous target.";
  for(const auto& e:hudSpawns)
    if(e.id==trackedPrevTargetId&&e.object==trackedPrevTarget){
      QueueHudCommand("/target "+std::string(e.name));
      return {};
    }
  return "Previous target is no longer in zone.";
}
std::string ExpStatusText(){
  const auto now=GetTickCount64();
  char buf[160];
  std::snprintf(buf,sizeof(buf),
      "Exp: %lld pts, %.0f pts/hr over %.1f min (%zu samples)",
      static_cast<long long>(expTracker.LastRaw()),
      expTracker.PointsPerHour(now),expTracker.WindowMinutes(now),
      expTracker.SampleCount());
  return buf;
}
std::string SitCommand(bool wantSit){
  void* selfObj=nullptr;
  for(const auto& e:hudSpawns)if(e.id==localId){selfObj=e.object;break;}
  BYTE standState=0;
  if(!selfObj||!Read(selfObj,0x35c,standState))
    return "Sit state unavailable.";
  if(hud::SitActionFor(standState,wantSit)!=hud::SitAction::None)
    QueueHudCommand("/sit");
  return {};
}
// /gusto emoti [filter]: list loaded bubble emoticons (chat lines are
// injected directly because a reply carries only one line; 273 = the
// UserColorDefault used for other command replies).
std::string EmoticonListCommand(const std::vector<std::string> &args) {
  EnsureEmoticonsLoaded();
  std::string filter;
  if (!args.empty()) {
    filter = args[0];
    for (char &c : filter) c = char(std::tolower(static_cast<unsigned char>(c)));
  }
  std::vector<std::string> animated, still;
  for (const auto &kv : bubbleEmoticons) {
    if (!filter.empty() && kv.first.find(filter) == std::string::npos) continue;
    (kv.second.frames.size() > 1 ? animated : still).push_back(kv.first);
  }
  std::sort(animated.begin(), animated.end());
  std::sort(still.begin(), still.end());
  std::vector<std::string> lines;
  lines.push_back("Gusto emoticons: " + std::to_string(animated.size() + still.size()) +
                  " (" + std::to_string(animated.size()) + " animated, " +
                  std::to_string(still.size()) + " static)" +
                  (filter.empty() ? std::string() : " matching \"" + filter + "\"") +
                  " - type :name: in /say");
  auto emitSection = [&](const char *label, const std::vector<std::string> &keys) {
    if (keys.empty()) return;
    std::string cur = std::string(label) + " ";
    for (const auto &k : keys) {
      const std::string tok = ":" + k + ": ";
      if (cur.size() + tok.size() > 112) { lines.push_back(cur); cur = "  "; }
      cur += tok;
    }
    if (cur.size() > 2) lines.push_back(cur);
  };
  emitSection("Animations:", animated);
  emitSection("Static:", still);
  if (animated.empty() && still.empty())
    lines.push_back(filter.empty() ? "No emoticons loaded (check the gusto-emoticons folder)."
                                   : "No emoticons match \"" + filter + "\".");
  lines.push_back("Add your own .gif/.png/.jpg/.bmp to gusto-emoticons next to eqgame.exe; size: Gusto menu > Chat display > Emoticon size.");
  for (const auto &ln : lines) InjectLocalChatLine(ln.c_str(), 273);
  return "";
}
// Zeal melody.cpp: bard auto-twist (/melody). Gem steps cycle memorized
// songs; item steps click bard-song items. Retry/rewind on missed notes,
// pause on zoning/transacting, quiet song-stop to avoid log spam.
struct MelodyStep {
  int gem = -1;
  int itemSlot = -1;
  std::string key;
  bool isGem() const { return gem >= 0; }
  bool isItem() const { return itemSlot >= 0; }
};
constexpr unsigned short kMelodyInvalidSpell = 0xffff;
constexpr int kMelodyRetryRewindLimit = 8;
constexpr int kMelodyRetryEndLimit = 15;
constexpr unsigned int kMelodyZoneInDelay = 2000;
constexpr unsigned int kMelodyWaitTimeout = 1500;
constexpr unsigned int kMelodyWaitUseItemTimeout = 500;
constexpr unsigned int kMelodyUseItemQueueTimeout = 3650;
enum MelodyUseItemState { kMelodyUseIdle = 0, kMelodyUseRequested = 1, kMelodyUseStarted = 2 };
void MelodyPrint(const std::string& text, int color) { InjectLocalChatLine(text.c_str(), color); }
void* MelodyCharInfo() { return Global(LocalPC); }
void* MelodySelf() { return Global(addresses::LocalPlayer); }
void* MelodyActorInfo(void* self) { void* ai = nullptr; if (self) Read(self, 0x84, ai); return ai; }
bool MelodyParseInt(const std::string& s, int& out) {
  if (s.empty()) return false;
  const auto r = std::from_chars(s.data(), s.data() + s.size(), out);
  return r.ec == std::errc{} && r.ptr == s.data() + s.size();
}
void* MelodySpellPtr(int spellId) {
  if (spellId < 0 || spellId >= 4000) return nullptr;
  void* mgr = nullptr;
  const auto ma = VA(0x805cb0, sizeof(void*));
  if (!ma || !Read(reinterpret_cast<void*>(ma), 0, mgr) || !mgr) return nullptr;
  void* sp = nullptr;
  Read(mgr, std::size_t(spellId) * sizeof(void*), sp);
  return sp;
}
bool MelodySpellIsBardSong(void* spell) {
  if (!spell) return false;
  BYTE lvl = 0;
  return Read(spell, 0x9c + 8, lvl) && lvl != 0 && lvl != 0xff; // ClassLevel[Bard(8)]
}
bool MelodyIsSingingSong() {
  using Fn = bool(__cdecl*)();
  static Fn fn = nullptr; static bool tried = false;
  if (!tried) { tried = true; fn = reinterpret_cast<Fn>(VA(0x40a74a, 5)); }
  return fn ? fn() : false;
}
int MelodyGetCastingTime() {
  using Fn = int(__cdecl*)();
  static Fn fn = nullptr; static bool tried = false;
  if (!tried) { tried = true; fn = reinterpret_cast<Fn>(VA(0x435f28, 5)); }
  return fn ? fn() : -1;
}
bool MelodyIsOkToTransact() {
  void* game = nullptr;
  const auto ga = VA(0x809478, sizeof(void*));
  if (!ga || !Read(reinterpret_cast<void*>(ga), 0, game) || !game) return false;
  using Fn = BYTE(__thiscall*)(void*);
  static Fn fn = nullptr; static bool tried = false;
  if (!tried) { tried = true; fn = reinterpret_cast<Fn>(VA(0x54825c, 5)); }
  return fn ? fn(game) != 0 : false;
}
short MelodyTotalSpellAffects(void* ci, BYTE affect, BYTE a3) {
  if (!ci) return 0;
  using Fn = short(__thiscall*)(void*, BYTE, BYTE, int*);
  static Fn fn = nullptr; static bool tried = false;
  if (!tried) { tried = true; fn = reinterpret_cast<Fn>(VA(0x4c6b6d, 5)); }
  return fn ? fn(ci, affect, a3, nullptr) : 0;
}
unsigned int MelodyGameTimeMs() {
  void* disp = nullptr;
  const auto da = VA(0x7f9510, sizeof(void*));
  if (!da || !Read(reinterpret_cast<void*>(da), 0, disp) || !disp) return 0;
  unsigned int v = 0; Read(disp, 0xc8, v); return v;
}
// Zeal is_valid_item_to_use (game_functions.cpp): clicky checks on GAMEITEMINFO.
bool MelodyIsValidItemToUse(void* item, bool isEquipped, bool printError) {
  if (!item) return false;
  BYTE type = 255, charges = 0, stackable = 0, skill = 0, effect = 0;
  short spellId = 0;
  if (!Read(item, 0xb2, type) || type != 0) return false;
  Read(item, 0x116, charges); Read(item, 0x114, stackable);
  Read(item, 0x118, spellId); Read(item, 0xfd, skill);
  if (!(charges > 0 && stackable >= 2 && spellId >= 1 && spellId < 4000 &&
        skill != 20 && skill != 42 && skill != 14 && skill != 15 && skill != 38)) return false;
  Read(item, 0x117, effect);
  if (effect == 1 || effect == 3 || effect == 5) return true; // Click / Expendable / CanEquipClick
  if (effect == 4) { // MustEquipClick
    if (isEquipped) return true;
    if (printError) MelodyPrint("You cannot use this item unless it is equipped.", 289);
  }
  return false;
}
void* MelodyGetItemFromSlot(int slotId, bool printError) {
  void* ci = MelodyCharInfo(); if (!ci) return nullptr;
  auto at = [&](std::size_t off) { void* v = nullptr; Read(ci, off, v); return v; };
  if (slotId >= 1 && slotId <= 21) {
    void* item = at(std::size_t(0xd7c + (slotId - 1) * 4));
    if (!item && printError) MelodyPrint("You don't have an item in equipment Slot " + std::to_string(slotId - 1), 289);
    return item;
  }
  if (slotId >= 22 && slotId <= 29) {
    void* item = at(std::size_t(0xdd0 + (slotId - 22) * 4));
    if (!item && printError) MelodyPrint("You don't have an item in Slot " + std::to_string(slotId), 289);
    return item;
  }
  if (slotId < 250 || slotId > 329) {
    if (printError) MelodyPrint("Invalid item Slot " + std::to_string(slotId), 289);
    return nullptr;
  }
  const int bagSlot = (slotId - 250) / 10, bagIdx = (slotId - 250) % 10;
  void* bag = at(std::size_t(0xdd0 + bagSlot * 4));
  BYTE bagType = 255;
  if (!bag || !Read(bag, 0xb2, bagType) || bagType != 1) {
    if (printError) MelodyPrint("You don't have a bag in Slot " + std::to_string(bagSlot + 1), 289);
    return nullptr;
  }
  void* item = nullptr; Read(bag, std::size_t(0xe4 + bagIdx * 4), item);
  if (!item && printError)
    MelodyPrint("You don't have an item in Bag " + std::to_string(bagSlot + 1) + ", Slot " + std::to_string(bagIdx + 1), 289);
  return item;
}
int MelodyFindUseItemByName(const std::string& name, bool checkBags) {
  void* ci = MelodyCharInfo(); if (!ci || name.empty()) return -1;
  auto itemName = [](void* item) {
    char buf[64]{}; if (item) Read(item, 0, buf); buf[63] = 0; return std::string(buf);
  };
  auto matches = [&](void* item) {
    return MelodyIsValidItemToUse(item, false, false) && itemName(item).compare(0, name.size(), name) == 0;
  };
  for (int i = 0; i < 21; ++i) {
    void* item = nullptr; Read(ci, std::size_t(0xd7c + i * 4), item);
    if (MelodyIsValidItemToUse(item, true, false) && itemName(item).compare(0, name.size(), name) == 0)
      return 1 + i;
  }
  for (int i = 0; i < 8; ++i) {
    void* item = nullptr; Read(ci, std::size_t(0xdd0 + i * 4), item);
    if (matches(item)) return 22 + i;
  }
  if (checkBags) {
    for (int i = 0; i < 8; ++i) {
      void* bag = nullptr; Read(ci, std::size_t(0xdd0 + i * 4), bag);
      BYTE bagType = 255, cap = 0;
      if (!bag || !Read(bag, 0xb2, bagType) || bagType != 1 || !Read(bag, 0x10d, cap) || cap > 10) continue;
      for (int s = 0; s < cap; ++s) {
        void* item = nullptr; Read(bag, std::size_t(0xe4 + s * 4), item);
        if (matches(item)) return 250 + i * 10 + s;
      }
    }
  }
  return -1;
}
bool MelodyStepItemValid(const MelodyStep& step, bool doPrint) {
  if (!step.isItem()) return false;
  const bool equipped = step.itemSlot >= 1 && step.itemSlot <= 21;
  void* item = MelodyGetItemFromSlot(step.itemSlot, false);
  if (!item || !MelodyIsValidItemToUse(item, equipped, false)) {
    if (doPrint) MelodyPrint("Melody Error: item " + step.key + " is not a usable clickable item", 289);
    return false;
  }
  short spellEx = -1; Read(item, 0x10a, spellEx);
  if (MelodySpellIsBardSong(MelodySpellPtr(spellEx))) return true;
  if (doPrint) MelodyPrint("Melody Error: item " + step.key + " does not have a clickable bard song effect", 289);
  return false;
}
bool MelodyStepValid(const MelodyStep& step, bool doPrint) {
  return step.isGem() || MelodyStepItemValid(step, doPrint);
}
MelodyStep MelodyParseStep(const std::string& token) {
  MelodyStep step; step.key = token;
  int number = -1;
  if (MelodyParseInt(token, number)) {
    if (number > 0 && number <= 8) step.gem = number - 1;
    else MelodyPrint("Parsing error: Invalid gem # " + std::to_string(number) + ", use 1-8", 289);
    return step;
  }
  const std::size_t dot = token.find('.');
  if (dot != std::string::npos) {
    int bag = 0, bagslot = 0;
    if (MelodyParseInt(token.substr(0, dot), bag) && MelodyParseInt(token.substr(dot + 1), bagslot) &&
        bag >= 0 && bag <= 8) {
      if (bag == 0) {
        if (bagslot >= 0 && bagslot <= 29 && bagslot != 21) {
          if (bagslot < 21) bagslot += 1;
          step.itemSlot = bagslot;
          return step;
        }
      } else if (bagslot >= 1 && bagslot <= 10) {
        step.itemSlot = 250 + (bag - 1) * 10 + bagslot - 1;
        return step;
      }
    }
    MelodyPrint("Invalid inventory location " + step.key +
                ", use <#.#> like 0.10 for Ranged (equipment slot 10) or 2.3 for bag 2, slot 3", 289);
    return step;
  }
  std::string name = token;
  for (char& c : name) if (c == '_') c = ' ';
  step.itemSlot = MelodyFindUseItemByName(name, true);
  if (step.itemSlot < 0)
    MelodyPrint("Failed to find a usable clickable item that matches " + step.key, 289);
  return step;
}
// Melody state (Zeal Melody class fields).
bool melodyActive = false, melodyVerbose = false;
int melodyIndex = -1, melodyRetryCount = 0, melodyUseItemIndex = -1, melodyUseAckState = 0;
unsigned short melodyCastingId = kMelodyInvalidSpell, melodyRetryId = kMelodyInvalidSpell, melodyDeferredId = kMelodyInvalidSpell;
ULONGLONG melodyUseItemTimeout = 0, melodyEnterZoneTime = 0, melodyCastingVisibleTs = 0, melodyStartCastTs = 0;
std::vector<MelodyStep> melodySongs;
void MelodyEnd(bool doPrint, bool fullStop) {
  if (!melodyActive) return;
  if (melodyCastingId != kMelodyInvalidSpell) {
    melodyIndex--;
    if (melodyIndex < 0 && !melodySongs.empty()) melodyIndex = int(melodySongs.size()) - 1;
  }
  if (melodyVerbose) {
    char buf[128];
    std::snprintf(buf, sizeof(buf), "Melody end: spell ID: %d, state: %d", int(melodyCastingId), melodyUseAckState);
    MelodyPrint(buf, 273);
  }
  melodyActive = false;
  melodyRetryCount = 0;
  melodyCastingId = melodyRetryId = melodyDeferredId = kMelodyInvalidSpell;
  melodyUseItemIndex = -1;
  if (fullStop) melodyUseAckState = kMelodyUseIdle;
  if (doPrint) MelodyPrint("Your melody has ended.", 289);
}
bool MelodyStart(const std::vector<MelodyStep>& newSongs, bool resume) {
  if (!InGame()) return false;
  void* ci = MelodyCharInfo();
  WORD stunned = 0;
  if (!ci || (Read(ci, 0x9e, stunned) && stunned)) {
    MelodyPrint("Can not start melody while stunned.", 289);
    return false;
  }
  void* self = MelodySelf();
  BYTE stance = 0;
  if (!self || !Read(self, 0xb1, stance) || stance != 100) {
    MelodyPrint("Can only start melody when standing.", 289);
    return false;
  }
  std::vector<MelodyStep> valid;
  for (const auto& step : newSongs) {
    if (step.isItem()) {
      if (!MelodyStepItemValid(step, false)) {
        MelodyPrint("Error: skipping " + step.key + " (not a valid bard song item)", 289);
        continue;
      }
      valid.push_back(step);
      continue;
    }
    if (step.gem < 0 || step.gem >= 8) {
      MelodyPrint("Error: Invalid spell gem " + std::to_string(step.gem + 1), 289);
      return false;
    }
    short mem = -1; Read(ci, std::size_t(0xb32 + step.gem * 2), mem);
    if (mem == -1) MelodyPrint("Error: skipping empty spell gem " + std::to_string(step.gem + 1), 289);
    else valid.push_back(step);
  }
  if (valid.empty() && !newSongs.empty()) {
    MelodyPrint("Error: no valid songs", 289);
    return false;
  }
  if (!melodyEnterZoneTime) melodyEnterZoneTime = GetTickCount64() - kMelodyZoneInDelay;
  if (!resume || newSongs.size() != valid.size() || melodyIndex < 0 ||
      melodyIndex >= int(valid.size()))
    melodyIndex = -1;
  melodySongs = valid;
  melodyActive = !melodySongs.empty();
  melodyRetryCount = 0;
  melodyCastingId = melodyRetryId = melodyDeferredId = kMelodyInvalidSpell;
  melodyUseItemIndex = -1;
  if (melodyActive) MelodyPrint("You begin playing a melody.", 264);
  return true;
}
void MelodyResume() { if (!melodyActive) MelodyStart(melodySongs, true); }
void MelodyHandleStopCast(BYTE reason, unsigned short spellId) {
  if (reason != 3 || !melodyActive) { MelodyEnd(true, true); return; }
  const bool rewindable = (melodyCastingId == spellId) && (melodyUseAckState == kMelodyUseIdle);
  if (rewindable && (++melodyRetryCount % kMelodyRetryRewindLimit)) melodyRetryId = melodyCastingId;
  if (melodyVerbose) {
    char buf[128];
    std::snprintf(buf, sizeof(buf), "Melody stop_cast: %d vs %d, state: %d", int(spellId), int(melodyCastingId), melodyUseAckState);
    MelodyPrint(buf, 273);
  }
  if (spellId == melodyCastingId) melodyUseAckState = kMelodyUseIdle;
  melodyCastingId = kMelodyInvalidSpell;
}
void __fastcall MelodyStopCastHook(int t, int u, BYTE reason, unsigned short spellId) {
  MelodyHandleStopCast(reason, spellId);
  if (originalStopCast) originalStopCast(t, u, reason, spellId);
}
void MelodyStopCurrentCast() {
  void* ci = MelodyCharInfo();
  void* self = MelodySelf();
  void* ai = MelodyActorInfo(self);
  unsigned short casting = kMelodyInvalidSpell;
  if (ci && ai && Read(ai, 0x27c, casting) && casting != kMelodyInvalidSpell &&
      originalStopCast) {
    originalStopCast(int(reinterpret_cast<std::uintptr_t>(ci)), 0, 0, casting);
  }
  melodyCastingId = kMelodyInvalidSpell;
}
void MelodyStopCurrentSongQuietly() {
  void* self = MelodySelf();
  void* ci = MelodyCharInfo();
  void* ai = MelodyActorInfo(self);
  if (!self || !ci || !ai) return;
  const std::int16_t minusOne = -1;
  SIZE_T written = 0;
  if (const auto a = VA(0x7ce45a, 2))
    WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(a), &minusOne, 2, &written);
  auto put16 = [&](std::size_t off, unsigned short v) { WriteProcessMemory(GetCurrentProcess(), static_cast<BYTE*>(ai) + off, &v, 2, &written); };
  auto put32 = [&](std::size_t off, unsigned int v) { WriteProcessMemory(GetCurrentProcess(), static_cast<BYTE*>(ai) + off, &v, 4, &written); };
  put16(0x27c, kMelodyInvalidSpell);
  { const BYTE z = 0; WriteProcessMemory(GetCurrentProcess(), static_cast<BYTE*>(ai) + 0x27e, &z, 1, &written); }
  put32(0xcc, 0);
  put32(0x160, 0);
  void* mgr = nullptr;
  const auto ma = VA(0x805cb0, sizeof(void*));
  if (ma) Read(reinterpret_cast<void*>(ma), 0, mgr);
  for (int i = 0; i < 8; ++i) {
    short mem = -1; Read(ci, std::size_t(0xb32 + i * 2), mem);
    bool keep = false;
    if (mgr && mem > 0 && mem < 4000) {
      void* sp = nullptr;
      if (Read(mgr, std::size_t(mem) * sizeof(void*), sp) && sp) {
        unsigned int recast = 0; Read(sp, 0x1c, recast);
        if (recast) keep = true;
      }
    }
    if (!keep) put32(std::size_t(0xd8 + i * 4), 0);
  }
  if (originalSendMessage) originalSendMessage(reinterpret_cast<int*>(0x7952fc), 0x417f, nullptr, 0, 1);
}
bool MelodyIsValidStateToUseItem(bool printError) {
  void* ci = MelodyCharInfo();
  WORD stunned = 0;
  if (!ci || (Read(ci, 0x9e, stunned) && stunned)) {
    if (printError) MelodyPrint("You can not cast a spell while stunned.", 289);
    return false;
  }
  void* self = MelodySelf();
  if (!self) return false;
  BYTE stance = 0; Read(self, 0xb1, stance);
  if (stance != 100 && stance != 110) {
    if (printError) MelodyPrint("You must be standing to cast a spell.", 289);
    return false;
  }
  void* ai = MelodyActorInfo(self);
  unsigned short casting = kMelodyInvalidSpell;
  if (!ai || !Read(ai, 0x27c, casting) || casting != kMelodyInvalidSpell) {
    if (printError) MelodyPrint("You must stop casting to cast this spell!", 289);
    return false;
  }
  if (!MelodyIsOkToTransact()) {
    if (printError) MelodyPrint("You are too busy to cast a spell!", 289);
    return false;
  }
  if (MelodyTotalSpellAffects(ci, 40, 0) > 0) { // SE_DivineAura (Zeal checks this twice; silence uses same constant)
    if (printError) MelodyPrint("You cannot cast a spell while INVULNERABLE!", 289);
    return false;
  }
  if (MelodyTotalSpellAffects(ci, 40, 0) > 0) {
    if (printError) MelodyPrint("You cannot cast a spell while silenced!", 289);
    return false;
  }
  return true;
}
bool MelodyUseItemNow(int globalSlot, bool quiet, void** outItem) {
  if (!MelodyIsValidStateToUseItem(!quiet)) return false;
  void* ci = MelodyCharInfo();
  const bool equipped = globalSlot >= 1 && globalSlot <= 21;
  void* item = MelodyGetItemFromSlot(globalSlot, !quiet);
  if (item && !MelodyIsValidItemToUse(item, equipped, !quiet)) item = nullptr;
  if (!ci || !item) return false;
  if (outItem) *outItem = item;
  void* itemArg = item;
  return originalCastSpell &&
      originalCastSpell(ci, nullptr, 10, 0, reinterpret_cast<void**>(&itemArg), short(globalSlot)) != 0;
}
bool MelodyQueueUseItem(int itemIndex) {
  if (!melodyActive) return false;
  melodyUseItemIndex = itemIndex;
  melodyUseItemTimeout = GetTickCount64() + kMelodyUseItemQueueTimeout;
  return true;
}
bool MelodyActivateUseItem() {
  if (melodyUseItemIndex < 0) return false;
  if (MelodyIsSingingSong()) MelodyStopCurrentSongQuietly();
  else MelodyStopCurrentCast();
  void* usedItem = nullptr;
  const ULONGLONG now = GetTickCount64();
  const bool success = (melodyUseItemTimeout >= now) && MelodyUseItemNow(melodyUseItemIndex, false, &usedItem);
  if (success) {
    short spellEx = -1;
    if (usedItem) Read(usedItem, 0x10a, spellEx);
    melodyCastingId = usedItem ? static_cast<unsigned short>(spellEx) : kMelodyInvalidSpell;
    int castTime = 0;
    if (usedItem) Read(usedItem, 0x124, castTime);
    if (usedItem && castTime <= 0) {
      melodyUseAckState = MelodySpellIsBardSong(MelodySpellPtr(spellEx)) ? kMelodyUseIdle : kMelodyUseStarted;
    } else {
      melodyUseAckState = kMelodyUseRequested;
    }
    melodyStartCastTs = now;
    melodyCastingVisibleTs = now;
  }
  if (melodyVerbose) {
    char buf[128];
    std::snprintf(buf, sizeof(buf), "Melody use item: %d, state: %d", int(melodyCastingId), melodyUseAckState);
    MelodyPrint(buf, 273);
  }
  melodyUseItemIndex = -1;
  return success;
}
bool MelodyIsGemReady(int gemIndex) {
  if (gemIndex < 0 || gemIndex >= 8) return true;
  void* self = MelodySelf();
  void* ai = MelodyActorInfo(self);
  void* ci = MelodyCharInfo();
  void* disp = nullptr;
  const auto da = VA(0x7f9510, sizeof(void*));
  if (!self || !ai || !ci || !da || !Read(reinterpret_cast<void*>(da), 0, disp) || !disp) return true;
  unsigned int gameTime = 0; Read(disp, 0xc8, gameTime);
  short mem = -1; Read(ci, std::size_t(0xb32 + gemIndex * 2), mem);
  unsigned int recastEnds = 0; Read(ai, std::size_t(0xd8 + gemIndex * 4), recastEnds);
  return !(mem != -1 && recastEnds > gameTime);
}
int MelodyGetNextGemIndex() {
  void* ci = MelodyCharInfo();
  if (ci && melodyRetryId != kMelodyInvalidSpell) {
    const unsigned short spellId = melodyRetryId;
    melodyRetryId = kMelodyInvalidSpell;
    for (const auto& step : melodySongs) {
      if (step.isItem()) continue;
      short mem = -1; Read(ci, std::size_t(0xb32 + step.gem * 2), mem);
      if (mem >= 0 && static_cast<unsigned short>(mem) == spellId) return step.gem;
    }
  }
  if (ci && melodyDeferredId) {
    for (const auto& step : melodySongs) {
      if (step.isItem()) continue;
      short mem = -1; Read(ci, std::size_t(0xb32 + step.gem * 2), mem);
      if (mem >= 0 && static_cast<unsigned short>(mem) == melodyDeferredId && MelodyIsGemReady(step.gem)) return step.gem;
    }
  }
  melodyIndex++;
  if (melodySongs.empty() || melodyIndex >= int(melodySongs.size()) || melodyIndex < 0) melodyIndex = 0;
  if (melodySongs[melodyIndex].isItem()) {
    if (MelodyStepItemValid(melodySongs[melodyIndex], false)) {
      MelodyQueueUseItem(melodySongs[melodyIndex].itemSlot);
      MelodyActivateUseItem();
    }
    return -1;
  }
  const int gem = melodySongs[melodyIndex].gem;
  if (MelodyIsGemReady(gem)) return gem;
  if (melodyDeferredId == kMelodyInvalidSpell && ci) {
    short mem = -1; Read(ci, std::size_t(0xb32 + gem * 2), mem);
    melodyDeferredId = mem >= 0 ? static_cast<unsigned short>(mem) : kMelodyInvalidSpell;
  }
  return -1;
}
void MelodyTick() {
  if (!melodyActive) return;
  void* self = MelodySelf();
  void* ci = MelodyCharInfo();
  void* ai = MelodyActorInfo(self);
  BYTE stance = 0;
  WORD stunned = 0;
  const bool badState = !InGame() || !self || !ai || !ci ||
      (Read(self, 0xb1, stance) && stance == 110) ||
      (Read(ci, 0x9e, stunned) && stunned) ||
      melodyRetryCount > kMelodyRetryEndLimit;
  if (badState) { MelodyEnd(true, true); return; }
  const ULONGLONG now = GetTickCount64();
  if (!melodyEnterZoneTime || now < melodyEnterZoneTime + kMelodyZoneInDelay) return;
  if (MelodyGetCastingTime() != -1) {
    melodyCastingVisibleTs = now;
    if (melodyCastingVisibleTs - melodyStartCastTs > 1000) melodyRetryCount = 0;
    return;
  } else if (melodyUseAckState == kMelodyUseRequested) {
    if (now - melodyStartCastTs < 750) return;
    MelodyPrint("Melody: Timeout waiting for the server to send item begin cast", 289);
  } else if (melodyUseAckState == kMelodyUseStarted) {
    if (now - melodyCastingVisibleTs < 750) return;
    MelodyPrint("Melody: Timeout waiting for the server to send item end cast", 289);
  }
  if (melodyCastingId == melodyDeferredId) melodyDeferredId = kMelodyInvalidSpell;
  melodyCastingId = kMelodyInvalidSpell;
  unsigned short castingId = kMelodyInvalidSpell;
  BYTE gemNumber = 0;
  Read(ai, 0x27c, castingId);
  Read(ai, 0x27e, gemNumber);
  const bool castingActive = castingId != kMelodyInvalidSpell;
  const bool serverAck = gemNumber == 0xff;
  if (castingActive && !serverAck) {
    const bool useItemActive = melodyUseAckState != kMelodyUseIdle;
    const unsigned int timeout = useItemActive ? kMelodyWaitUseItemTimeout : kMelodyWaitTimeout;
    if (now - melodyCastingVisibleTs <= timeout) return;
    if (!useItemActive) {
      MelodyPrint("Melody: ack time out error, trying to restart", 289);
      MelodyStopCurrentCast();
    }
  }
  if (!MelodyIsOkToTransact()) return;
  Read(self, 0xb1, stance);
  if (stance != 100) return;
  melodyUseAckState = kMelodyUseIdle;
  if (MelodyActivateUseItem()) return;
  const int gem = MelodyGetNextGemIndex();
  if (gem < 0) return;
  short mem = -1; Read(ci, std::size_t(0xb32 + gem * 2), mem);
  if (mem == -1) return;
  void* spell = MelodySpellPtr(mem);
  BYTE targetType = 0;
  if (spell && Read(spell, 0x96, targetType) && (targetType == 5 || targetType == 8)) {
    void* tgt = nullptr;
    const auto ta = VA(0x7f94ec, sizeof(void*));
    if (ta) Read(reinterpret_cast<void*>(ta), 0, tgt);
    if (!tgt) {
      MelodyPrint("You must first select a target for spell " + std::to_string(gem + 1), 289);
      melodyRetryCount++;
      return;
    }
  }
  if (MelodyIsSingingSong()) MelodyStopCurrentSongQuietly();
  else MelodyStopCurrentCast();
  const int castResult = originalCastSpell ? originalCastSpell(ci, nullptr, static_cast<unsigned char>(gem), mem, nullptr, -1) : 0;
  if (castResult != 0)
    melodyCastingId = static_cast<unsigned short>(mem);
  else
    melodyRetryCount++;
  melodyStartCastTs = now;
}
void MelodyHandleDeactivateUi() {
  melodyEnterZoneTime = 0;
  if (!melodyActive || !MelodyIsSingingSong()) return;
  void* ai = MelodyActorInfo(MelodySelf());
  unsigned short casting = kMelodyInvalidSpell;
  if (ai) Read(ai, 0x27c, casting);
  MelodyHandleStopCast(3, casting);
}
void MelodyOnEnterZone() { melodyEnterZoneTime = GetTickCount64(); }
void HudMelodyPacket(unsigned opcode, const char* buffer, unsigned len) {
  if (!melodyActive || melodyUseAckState == kMelodyUseIdle || !buffer) return;
  void* self = MelodySelf();
  unsigned short selfId = 0;
  if (self) Read(self, 0x94, selfId);
  if (opcode == 0x40a9 && melodyUseAckState == kMelodyUseRequested) { // BeginCast
    if (len < 4) return;
    unsigned short caster = 0; std::memcpy(&caster, buffer, 2);
    if (caster == selfId) melodyUseAckState = kMelodyUseStarted;
    if (melodyVerbose && caster == selfId) {
      unsigned short sp = 0; std::memcpy(&sp, buffer + 2, 2);
      if (sp != melodyCastingId) {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "Melody BeginCast mismatch: spell ID: %d vs %d", int(sp), int(melodyCastingId));
        MelodyPrint(buf, 273);
      }
    }
  } else if (opcode == 0x4046 && melodyUseAckState == kMelodyUseStarted) { // Action
    if (len < 0x24) return;
    unsigned short source = 0, actionSpell = 0;
    BYTE actType = 0;
    std::memcpy(&source, buffer + 2, 2);
    std::memcpy(&actType, buffer + 0x18, 1);
    std::memcpy(&actionSpell, buffer + 0x1e, 2);
    if (!self || source != selfId || actType != 231) return;
    if (actionSpell != melodyCastingId || melodyCastingId == kMelodyInvalidSpell) {
      if (melodyVerbose) {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "Melody Action mismatch: %d vs %d", int(actionSpell), int(melodyCastingId));
        MelodyPrint(buf, 273);
      }
      return;
    }
    void* ai = MelodyActorInfo(self);
    unsigned short casting = kMelodyInvalidSpell;
    BYTE gemNumber = 0;
    if (ai) { Read(ai, 0x27c, casting); Read(ai, 0x27e, gemNumber); }
    if (MelodySpellIsBardSong(MelodySpellPtr(melodyCastingId)) && ai && casting == melodyCastingId && gemNumber == 0) {
      const BYTE ack = 0xff;
      SIZE_T written = 0;
      WriteProcessMemory(GetCurrentProcess(), static_cast<BYTE*>(ai) + 0x27e, &ack, 1, &written);
      melodyCastingId = kMelodyInvalidSpell;
      melodyUseAckState = kMelodyUseIdle;
      if (melodyVerbose) {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "Melody: Cast finished for spell ID: %d", int(actionSpell));
        MelodyPrint(buf, 273);
      }
    }
  }
}
void MelodyDump() {
  char buf[256];
  std::snprintf(buf, sizeof(buf), "is_active: %d, current_index: %d, casting_id: %d", melodyActive ? 1 : 0, melodyIndex, int(melodyCastingId));
  MelodyPrint(buf, 273);
  std::snprintf(buf, sizeof(buf), "retry_count: %d, retry_id: %d, deferred_id: %d", melodyRetryCount, int(melodyRetryId), int(melodyDeferredId));
  MelodyPrint(buf, 273);
  std::snprintf(buf, sizeof(buf), "use_item: %d, ack_state: %d, item_timeout: %llu", melodyUseItemIndex, melodyUseAckState, melodyUseItemTimeout);
  MelodyPrint(buf, 273);
  std::snprintf(buf, sizeof(buf), "enter_zone_time: %llu, casting_visible: %llu, start_of_cast: %llu", melodyEnterZoneTime, melodyCastingVisibleTs, melodyStartCastTs);
  MelodyPrint(buf, 273);
}
void MelodyHandleCommand(const std::vector<std::string>& args) {
  if (args.size() == 1 && args[0] == "resume") { MelodyResume(); return; }
  if (args.size() == 1 && args[0] == "dump") { MelodyDump(); return; }
  if (args.size() == 1 && args[0] == "verbose") { melodyVerbose = !melodyVerbose; return; }
  MelodyEnd(true, false);
  void* ci = MelodyCharInfo();
  BYTE cls = 0;
  if (!ci || !Read(ci, 0x8c, cls) || cls != 8) {
    MelodyPrint("Only bards can keep a melody.", 289);
    return;
  }
  if (args.size() > 5) {
    MelodyPrint("A melody can only consist of up to 5 songs.", 289);
    return;
  }
  std::vector<MelodyStep> steps;
  for (const auto& tok : args) {
    const MelodyStep step = MelodyParseStep(tok);
    if (!MelodyStepValid(step, true)) {
      MelodyPrint("Melody example: /melody 1 2 3 0.10 Composers_Chestplate", 289);
      MelodyPrint("Specify songs with 1-8 for gems or use either bag#.slot# (bag 0 = equipped slots) or case sensitive start of item name with underscore replacing spaces.", 289);
      return;
    }
    steps.push_back(step);
  }
  MelodyStart(steps, false);
}
bool MelodyHandleStopsong() { return !MelodyIsSingingSong(); } // true=swallow (Zeal desync guard)


// Zeal helm_manager.cpp: /showhelm toggle + Velious racial helm fixes.
// Hooks SwapHead / EntityChangeForm / WearChangeArmor, inbound/outbound
// WearChange packets, delayed helm refresh, zone sync via #showhelm.
constexpr unsigned short kHelmSlotHead = 0;
constexpr unsigned short kHelmNone = 0, kHelmLeather = 1, kHelmChain = 2, kHelmPlate = 3;
constexpr unsigned short kHelmVelious = 240, kHelmVeliousOgreRZ = 241;
constexpr unsigned short kHelmDefaultHeadOverride = 4;
struct HelmWcState { std::uint16_t spawn = 0; std::uint16_t material = 0; std::uint32_t color = 0; };
HelmWcState g_helmLastWc;
unsigned int g_helmBlockOutbound = 0;
bool g_helmRefreshPending = false, g_helmRefreshLocal = false;
ULONGLONG g_helmRefreshDue = 0;
bool g_helmZonePending = false;
std::string g_helmLastChar;
bool g_helmFixesDone = false, g_helmFixHumF = false, g_helmFixBarF = false, g_helmFixEruF = false,
     g_helmFixEruM = false, g_helmFixElfF = false, g_helmFixDefF = false;
bool HelmIsPlayableRace(unsigned short race) {
  switch (race) { case 1: case 2: case 3: case 4: case 5: case 6: case 7: case 8: case 9: case 10: case 11: case 12: case 128: case 130: return true; default: return false; }
}
void HelmReadRaceGender(void* ent, unsigned short& race, BYTE& gender) {
  race = 0; gender = 0;
  if (ent) { Read(ent, 0xaa, race); Read(ent, 0xac, gender); }
}
void* HelmDisplay() {
  void* d = nullptr;
  const auto da = VA(0x7f9510, sizeof(void*));
  if (da) Read(reinterpret_cast<void*>(da), 0, d);
  return d;
}
bool HelmIniBool(const wchar_t* key) {
  wchar_t buf[16]{};
  const auto iniPath = SpellGameDirectory() / L"eqclient.ini";
  if (!GetPrivateProfileStringW(L"Defaults", key, L"", buf, 16, iniPath.c_str()) || !buf[0]) return false;
  std::string v;
  for (wchar_t c : buf) { if (!c) break; v.push_back(c < 128 ? char(c) : ' '); }
  const std::string low = hud::LowerAscii(v);
  return low == "true" || low == "1" || low == "yes";
}
void HelmDetectFixes() {
  void* display = HelmDisplay();
  if (!display) return;
  std::uintptr_t dict = 0;
  if (!Read(display, 4, dict) || !dict) return;
  HMODULE mod = GetModuleHandleA("eqgfx_dx8.dll");
  if (!mod) return;
  using DictFn = std::uintptr_t(__cdecl*)(std::uintptr_t, const char*);
  auto fn = reinterpret_cast<DictFn>(GetProcAddress(mod, "t3dGetPointerFromDictionary"));
  if (!fn) return;
  if (!fn(dict, "ELFHE00_DMSPRITEDEF")) return;
  g_helmFixHumF = !HelmIniBool(L"UseLuclinHumanFemale") && fn(dict, "HUFHE04_DMSPRITEDEF") != 0;
  g_helmFixBarF = !HelmIniBool(L"UseLuclinBarbarianFemale") && fn(dict, "BAFHE04_DMSPRITEDEF") != 0;
  g_helmFixEruF = !HelmIniBool(L"UseLuclinEruditeFemale") && fn(dict, "ERFHE04_DMSPRITEDEF") != 0;
  g_helmFixEruM = !HelmIniBool(L"UseLuclinEruditeMale") && fn(dict, "ERMHE04_DMSPRITEDEF") != 0;
  g_helmFixElfF = !HelmIniBool(L"UseLuclinWoodElfFemale") && fn(dict, "ELFHE04_DMSPRITEDEF") != 0;
  g_helmFixDefF = !HelmIniBool(L"UseLuclinDarkElfFemale") && fn(dict, "DAFHE04_DMSPRITEDEF") != 0;
  g_helmFixesDone = true;
}
bool HelmIsBuggedOldModel(unsigned short race, BYTE gender) {
  if (!g_helmFixesDone) HelmDetectFixes();
  if (gender == 0) return race == 3 ? g_helmFixEruM : false;
  if (gender == 1) {
    switch (race) {
      case 1: return g_helmFixHumF;
      case 2: return g_helmFixBarF;
      case 3: return g_helmFixEruF;
      case 4: return g_helmFixElfF;
      case 6: return g_helmFixDefF;
      default: return false;
    }
  }
  return false;
}
unsigned short HelmToCanonical(unsigned short material, unsigned short race) {
  if (!HelmIsPlayableRace(race)) return material;
  switch (material) {
    case kHelmDefaultHeadOverride: return kHelmNone;
    case 661: case 666: return kHelmLeather;
    case 662: case 667: return kHelmChain;
    case 663: case 668: return kHelmPlate;
    case 665: case 660: case 627: case 620: case 537: case 530: case 570: case 575:
    case 565: case 561: case 605: case 600: case 545: case 540: case 595: case 590:
    case 557: case 550: case 655: case 650: case 645: case 640: case 615: case 610:
    case 585: case 580: case 635: case 630:
      if (race == 130) return kHelmPlate;
      return kHelmVelious;
    case 641: case 646:
      if (race == 10) return kHelmVeliousOgreRZ;
      return kHelmVelious;
    default: return material;
  }
}
unsigned short HelmToRacial(unsigned short material, unsigned short race, BYTE gender) {
  if (material == kHelmNone) {
    switch (race) {
      case 1: return gender ? kHelmDefaultHeadOverride : material;
      case 2: return gender ? kHelmDefaultHeadOverride : material;
      case 3: return kHelmDefaultHeadOverride;
      case 4: return gender ? kHelmDefaultHeadOverride : material;
      case 6: return gender ? kHelmDefaultHeadOverride : material;
      default: return material;
    }
  }
  if (material == kHelmVeliousOgreRZ) {
    if (race == 10) return kHelmVeliousOgreRZ;
    if (HelmIsPlayableRace(race)) material = kHelmVelious;
  }
  if (material == kHelmVelious) {
    switch (race) {
      case 1: return gender ? 620 : material;
      case 2: return gender ? 530 : material;
      case 3: return gender ? 570 : 575;
      case 4: return gender ? 561 : material;
      case 6: return gender ? 540 : material;
      default: return material;
    }
  }
  return material;
}
unsigned short HelmGetMaterial(void* item) {
  if (!item) return 0;
  BYTE type = 255;
  if (!Read(item, 0xb2, type) || type != 0) return 0;
  unsigned int mat = 0;
  Read(item, 0x100, mat);
  if (mat) return static_cast<unsigned short>(mat);
  char idf[16]{};
  Read(item, 0x90, idf);
  if (idf[0] == 'I' && idf[1] == 'T' && idf[2]) {
    const int m = std::atoi(idf + 2);
    if (m >= int(kHelmVelious)) return static_cast<unsigned short>(m);
  }
  return 0;
}
int HelmSwapHeadHookImpl(void* display, void* entity, int newMaterial, int oldMaterial, unsigned int color, int localOnly);
int HelmCallSwapHead(void* entity, int newMaterial, int oldMaterial, unsigned int color, int localOnly) {
  return HelmSwapHeadHookImpl(HelmDisplay(), entity, newMaterial, oldMaterial, color, localOnly);
}
int HelmSwapHeadHookImpl(void* display, void* entity, int newMaterial, int oldMaterial, unsigned int color, int localOnly) {
  void* self = Global(addresses::LocalPlayer);
  unsigned short race = 0;
  BYTE gender = 0;
  HelmReadRaceGender(entity, race, gender);
  if (entity && entity == self) {
    bool show = true;
    { Guard guard; show = cfg.showHelm; }
    if (!show && HelmIsPlayableRace(race)) newMaterial = kHelmNone;
  }
  if (entity && HelmIsBuggedOldModel(race, gender)) {
    newMaterial = HelmToRacial(static_cast<unsigned short>(newMaterial), race, gender);
    unsigned short cur = 0;
    if (Read(entity, 0xb4, cur) && cur == kHelmDefaultHeadOverride) oldMaterial = kHelmDefaultHeadOverride;
  }
  if (newMaterial < int(kHelmVelious) || g_helmBlockOutbound > 0) localOnly = true;
  const int result = originalSwapHead ? originalSwapHead(display, 0, entity, newMaterial, oldMaterial, color, localOnly) : 0;
  if (entity) {
    const unsigned short nm = static_cast<unsigned short>(newMaterial);
    SIZE_T written = 0;
    WriteProcessMemory(GetCurrentProcess(), static_cast<BYTE*>(entity) + 0xb4, &nm, 2, &written);
  }
  return result;
}
int __fastcall HelmSwapHeadHook(void* display, int unused, void* entity, int newMaterial, int oldMaterial,
                                unsigned int color, int localOnly) {
  return HelmSwapHeadHookImpl(display, entity, newMaterial, oldMaterial, color, localOnly);
}
int HelmSwapHeadOriginal(void* entity, int newMaterial, int oldMaterial, unsigned int color, int localOnly) {
  return originalSwapHead ? originalSwapHead(HelmDisplay(), 0, entity, newMaterial, oldMaterial, color, localOnly) : 0;
}
void HelmWearChangeHookImpl(void* display, void* spawn, int wearSlot, unsigned short newMaterial,
                            unsigned short oldMaterial, unsigned int colors, int localOnly);
void __fastcall HelmWearChangeHook(void* display, int unused, void* spawn, int wearSlot, unsigned short newMaterial,
                                   unsigned short oldMaterial, unsigned int colors, int localOnly) {
  HelmWearChangeHookImpl(display, spawn, wearSlot, newMaterial, oldMaterial, colors, localOnly);
}
void HelmWearChangeHookImpl(void* display, void* spawn, int wearSlot, unsigned short newMaterial,
                            unsigned short oldMaterial, unsigned int colors, int localOnly) {
  int block = 0;
  void* self = Global(addresses::LocalPlayer);
  if (wearSlot == int(kHelmSlotHead) && localOnly && spawn && spawn == self) {
    bool show = true;
    { Guard guard; show = cfg.showHelm; }
    if (newMaterial != kHelmNone && !show) HelmRefreshHelm(false, 0);
    block = 1;
  }
  g_helmBlockOutbound += static_cast<unsigned int>(block);
  if (originalWearChangeArmor) originalWearChangeArmor(display, 0, spawn, wearSlot, newMaterial, oldMaterial, colors, localOnly);
  g_helmBlockOutbound -= static_cast<unsigned int>(block);
}
int HelmIllusionHookImpl(void* entity, void* illusion);
int __fastcall HelmIllusionHook(void* entity, int unused, void* illusion) {
  return HelmIllusionHookImpl(entity, illusion);
}
int HelmIllusionHookImpl(void* entity, void* illusion) {
  if (!entity || !illusion) return originalEntityChangeForm ? originalEntityChangeForm(entity, 0, illusion) : 0;
  void* self = Global(addresses::LocalPlayer);
  g_helmLastWc = {};
  bool refreshHelm = false;
  unsigned short setBefore = 0xffff, setAfter = 0xffff, color = 0;
  unsigned short oldMaterial = 0;
  Read(entity, 0xb4, oldMaterial);
  unsigned short race = 0;
  BYTE gender = 0;
  HelmReadRaceGender(entity, race, gender);
  const unsigned short oldGeneric = HelmToCanonical(oldMaterial, race);
  if (HelmIsBuggedOldModel(race, gender) &&
      (oldMaterial == kHelmDefaultHeadOverride || oldGeneric >= kHelmVelious))
    setBefore = kHelmNone;
  unsigned short illRace = 0;
  std::memcpy(&illRace, static_cast<const BYTE*>(illusion) + 2, 2);
  BYTE illGender = 0, illHelm = 0;
  std::memcpy(&illGender, static_cast<const BYTE*>(illusion) + 4, 1);
  std::memcpy(&illHelm, static_cast<const BYTE*>(illusion) + 6, 1);
  if (HelmIsPlayableRace(illRace)) {
    if (illHelm != 0xff) {
      setAfter = illHelm;
    } else if (entity == self) {
      refreshHelm = true;
    } else {
      setAfter = oldGeneric;
      Read(entity, 0xc8, color);
    }
  }
  (void)illGender;
  g_helmBlockOutbound++;
  if (setBefore != 0xffff) {
    HelmSwapHeadOriginal(entity, setBefore, oldMaterial, 0, true);
    const unsigned short v = setBefore;
    SIZE_T written = 0;
    WriteProcessMemory(GetCurrentProcess(), static_cast<BYTE*>(entity) + 0xb4, &v, 2, &written);
  }
  const int result = originalEntityChangeForm ? originalEntityChangeForm(entity, 0, illusion) : 0;
  if (refreshHelm) {
    HelmRefreshHelm(true, 0);
  } else if (setAfter != 0xffff) {
    HelmCallSwapHead(entity, setAfter, kHelmNone, color, true);
  }
  g_helmBlockOutbound--;
  return result;
}
void HelmRefreshCallback(bool localOnly) {
  void* self = Global(addresses::LocalPlayer);
  void* ci = Global(LocalPC);
  if (!self || !ci || !g_helmRefreshPending) return;
  g_helmRefreshPending = false;
  unsigned short race = 0;
  BYTE gender = 0;
  HelmReadRaceGender(self, race, gender);
  if (!HelmIsPlayableRace(race)) return;
  unsigned short oldMaterial = 0;
  Read(self, 0xb4, oldMaterial);
  unsigned short material = 0;
  unsigned int color = 0;
  bool show = true;
  { Guard guard; show = cfg.showHelm; }
  void* headItem = nullptr;
  if (show) {
    Read(ci, std::size_t(0xd7c + 4), headItem);
    if (headItem) {
      material = HelmGetMaterial(headItem);
      Read(headItem, 0x104, color);
    }
  }
  g_helmBlockOutbound++;
  HelmCallSwapHead(self, material, oldMaterial, color, true);
  g_helmBlockOutbound--;
  if (!localOnly) {
    const unsigned short canonical = HelmToCanonical(material, race);
    unsigned short selfSpawn = 0;
    Read(self, 0x94, selfSpawn);
    if (selfSpawn != g_helmLastWc.spawn || canonical != g_helmLastWc.material || color != g_helmLastWc.color) {
      struct HelmWcPkt { unsigned short spawn; BYTE slot; BYTE pad; unsigned short mat; unsigned short pad2; unsigned int color; } wc{};
      wc.spawn = selfSpawn;
      wc.slot = BYTE(kHelmSlotHead);
      wc.mat = canonical;
      wc.color = color;
      if (originalSendMessage)
        originalSendMessage(reinterpret_cast<int*>(0x7952fc), 0x4092, reinterpret_cast<char*>(&wc), sizeof(wc), 0);
      g_helmLastWc = {selfSpawn, canonical, color};
    }
  }
}
void HelmRefreshHelm(bool localOnly, int delayMs) {
  if (g_helmRefreshPending) return;
  g_helmRefreshPending = true;
  g_helmRefreshLocal = localOnly;
  g_helmRefreshDue = GetTickCount64() + static_cast<unsigned int>(std::max(0, delayMs));
}
void HelmTick() {
  if (g_helmRefreshPending && GetTickCount64() >= g_helmRefreshDue) HelmRefreshCallback(g_helmRefreshLocal);
  if (g_helmZonePending) {
    void* ci = Global(LocalPC);
    if (ci && InGame()) {
      char nameBuf[64]{};
      Read(ci, 0x02, nameBuf);
      nameBuf[63] = 0;
      const std::string name(nameBuf);
      if (!name.empty() && name != g_helmLastChar) {
        g_helmLastChar = name;
        HelmSyncShowHelm(true);
      }
      if (!name.empty()) g_helmZonePending = false;
    }
  }
}
void HelmOnZone() {
  g_helmLastWc = {};
  g_helmZonePending = true;
}
void HelmDoSay(const std::string& text) {
  void* self = Global(addresses::LocalPlayer);
  if (!self) return;
  using SayFn = int(__cdecl*)(void*, const char*);
  static SayFn fn = nullptr;
  static bool tried = false;
  if (!tried) { tried = true; fn = reinterpret_cast<SayFn>(VA(0x4f8172, 5)); }
  if (!fn) return;
  // Hide local echo (Zeal do_say hide_local): NOP the 13-byte echo block, restore after.
  const auto patchAddr = VA(0x538672, 13);
  BYTE orig[13]{};
  DWORD oldProtect = 0;
  bool patched = false;
  if (patchAddr && Read(reinterpret_cast<void*>(patchAddr), 0, orig) &&
      VirtualProtect(reinterpret_cast<void*>(patchAddr), 13, PAGE_EXECUTE_READWRITE, &oldProtect)) {
    BYTE nops[13];
    std::memset(nops, 0x90, sizeof(nops));
    std::memcpy(reinterpret_cast<void*>(patchAddr), nops, sizeof(nops));
    patched = true;
  }
  fn(self, text.c_str());
  if (patched) {
    std::memcpy(reinterpret_cast<void*>(patchAddr), orig, sizeof(orig));
    DWORD ignored = 0;
    VirtualProtect(reinterpret_cast<void*>(patchAddr), 13, oldProtect, &ignored);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(patchAddr), 13);
  }
}
void HelmSyncShowHelm(bool serverSilent) {
  bool show = true;
  { Guard guard; show = cfg.showHelm; }
  HelmDoSay(std::string("#showhelm ") + (show ? "on" : "off") + (serverSilent ? " silent" : ""));
}
void HudHelmPacketIn(unsigned opcode, char* buffer, unsigned len) {
  if (opcode != 0x4092 || !buffer || len < 12) return;
  const BYTE slot = BYTE(buffer[2]);
  if (slot != kHelmSlotHead) return;
  unsigned short spawn = 0;
  std::memcpy(&spawn, buffer, 2);
  void* self = Global(addresses::LocalPlayer);
  unsigned short selfSpawn = 0;
  if (self) Read(self, 0x94, selfSpawn);
  if (self && spawn == selfSpawn) {
    unsigned short mat = 0;
    unsigned int color = 0;
    std::memcpy(&mat, buffer + 4, 2);
    std::memcpy(&color, buffer + 8, 4);
    g_helmLastWc = {spawn, mat, color};
  }
}
bool HudHelmPacketOut(unsigned opcode, char* buffer, unsigned len) {
  if (opcode != 0x4092 || !buffer || len < 12) return false;
  const BYTE slot = BYTE(buffer[2]);
  if (slot != kHelmSlotHead) return false;
  if (g_helmBlockOutbound > 0) return true;
  void* self = Global(addresses::LocalPlayer);
  if (!self) return false;
  unsigned short race = 0;
  BYTE gender = 0;
  HelmReadRaceGender(self, race, gender);
  unsigned short wire = 0;
  std::memcpy(&wire, buffer + 4, 2);
  bool show = true;
  { Guard guard; show = cfg.showHelm; }
  unsigned short material = show ? wire : kHelmNone;
  material = HelmToCanonical(material, race);
  std::memcpy(buffer + 4, &material, 2);
  unsigned short spawn = 0;
  unsigned int color = 0;
  std::memcpy(&spawn, buffer, 2);
  std::memcpy(&color, buffer + 8, 4);
  g_helmLastWc = {spawn, material, color};
  return false;
}
void HelmSetShow(bool v) {
  { Guard guard; cfg.showHelm = v; }
  Save();
  if (InGame()) { HelmSyncShowHelm(false); HelmRefreshHelm(false, 0); }
}
bool HelmHandleShowhelm(const std::vector<std::string>& args) {
  void* ci = Global(LocalPC);
  BYTE cls = 0;
  bool show = true;
  { Guard guard; show = cfg.showHelm; }
  if (args.empty()) { HelmSetShow(!show); return true; }
  if (args.size() == 1) {
    const std::string low = hud::LowerAscii(args[0]);
    if (low == "on") { HelmSetShow(true); return true; }
    if (low == "off") { HelmSetShow(false); return true; }
  }
  (void)ci; (void)cls;
  InjectLocalChatLine("Usage: /showhelm or /showhelm <on|off>", 273);
  return true;
}


void HelmToggleShow() {
  bool v = true;
  { Guard guard; v = !cfg.showHelm; }
  HelmSetShow(v);
}

// ---- Zeal binds.cpp registry (cmds 215/223/224), slow-turn, toggle-all-
// containers (utils.cpp) and SpellSets (spellsets.cpp) ports. Fork
// adaptations: menus are built lazily instead of InitUI/CleanUI callbacks,
// and Save/Delete prompts go through the Gusto adv chat input instead of
// Zeal's InputDialog window. All addresses/offsets verified against the
// TAKP binary (objdump) and Zeal headers.

// Zeal Binds::execute_cmd gating counterpart is in QuarmExecuteCmd
// (tag_hooks.cpp); slow-turn flag consumption is in HudMovementBind.

void* SsCharInfo() { return Global(LocalPC); }
void* SsSelfEnt() { return Global(addresses::LocalPlayer); }
void SsPrint(const std::string& s) { InjectLocalChatLine(s.c_str(), 273); }
void SsPrintShout(const std::string& s) { InjectLocalChatLine(s.c_str(), 262); }
extern bool g_ssSpellsDirty, g_ssSetsDirty;
int __fastcall SsSpellsMenuNotification(void*, int, void*, unsigned int, void*);
int __fastcall SsSpellsetMenuNotification(void*, int, void*, unsigned int, void*);

// ---------------- Zeal utils: toggle all containers ----------------
void HudToggleAllContainers() {
  void* self = SsSelfEnt();
  void* ci = SsCharInfo();
  if (!self || !ci) return;
  void* mgr = nullptr;
  const auto ma = VA(0x63d6b8, sizeof(void*)); // ptr_ContainerMgr
  if (!ma || !Read(reinterpret_cast<void*>(ma), 0, mgr) || !mgr) return;
  void* pack[8] = {};
  bool anyOpen = false, anyClosed = false;
  for (int i = 0; i < 8; ++i) {
    Read(ci, std::size_t(0xdd0 + i * 4), pack[i]); // InventoryPackItem
    if (!pack[i]) continue;
    BYTE type = 255; Read(pack[i], 0xb2, type);
    if (type != 1) continue;
    BYTE cap = 0; Read(pack[i], 0x10d, cap);
    if (!cap) continue;
    BYTE open = 0; Read(pack[i], 0x10e, open);
    if (open) anyOpen = true; else anyClosed = true;
  }
  using SsOpenContFn = void(__thiscall*)(void*, void*, int);
  using SsCloseContFn = void(__thiscall*)(void*, void*, bool);
  using SsCloseAllFn = int(__thiscall*)(void*);
  static SsOpenContFn openFn = nullptr;
  static SsCloseContFn closeFn = nullptr;
  static SsCloseAllFn closeAllFn = nullptr;
  static bool tried = false;
  if (!tried) {
    tried = true;
    openFn = reinterpret_cast<SsOpenContFn>(VA(0x4168bd, 5));
    closeFn = reinterpret_cast<SsCloseContFn>(VA(0x4169e5, 5));
    closeAllFn = reinterpret_cast<SsCloseAllFn>(VA(0x416a43, 5));
  }
  if (!openFn || !closeFn || !closeAllFn) return;
  if (anyOpen && !anyClosed) {
    int lock = 0;
    { Guard guard; lock = cfg.lockToggleBagSlot; }
    if (lock <= 0 || lock > 8) {
      closeAllFn(mgr);
    } else {
      void* locked = pack[lock - 1];
      for (int i = 0; i < 0x11; ++i) {
        void* wnd = nullptr;
        Read(mgr, std::size_t(4 + i * 4), wnd);
        if (!wnd) continue;
        void* cont = nullptr;
        Read(wnd, 0x138, cont); // ContainerWnd::pContainerInfo
        if (!cont || cont == locked) continue;
        BYTE type = 255; Read(cont, 0xb2, type);
        BYTE cap = 0; Read(cont, 0x10d, cap);
        BYTE open = 0; Read(cont, 0x10e, open);
        if (type == 1 && cap && open) closeFn(mgr, cont, true);
      }
    }
  } else {
    for (int i = 0; i < 8; ++i) {
      void* item = pack[i];
      if (!item) continue;
      BYTE type = 255; Read(item, 0xb2, type);
      BYTE cap = 0; Read(item, 0x10d, cap);
      BYTE open = 0; Read(item, 0x10e, open);
      if (type == 1 && cap && !open) openFn(mgr, item, 22 + i);
    }
  }
}

// ---------------- Zeal binds.cpp registry ----------------
// Only cmds 215/223/224 are registered by this port; the patch set mirrors
// Zeal Binds::Binds() exactly (operand sites verified by objdump).
char* g_ssKeyMapNames[256] = {};
char g_ssKeyMapNamesBuffer[256][64] = {};
int g_ssKeyMapCategories[256] = {};
bool g_ssKeyMapRegistered[256] = {};
char g_ssKeyMapIniSection[40] = "KeyMaps";
void SsBindsAdd(int cmd, const char* shortName, int category) {
  if (cmd < 0 || cmd >= 256) return;
  std::strncpy(g_ssKeyMapNamesBuffer[cmd], shortName, 63);
  g_ssKeyMapNamesBuffer[cmd][63] = 0;
  g_ssKeyMapNames[cmd] = g_ssKeyMapNamesBuffer[cmd];
  g_ssKeyMapCategories[cmd] = category;
  g_ssKeyMapRegistered[cmd] = true;
}
int SsReadKeyMapFromIni(int key, int type) {
  using Fn = int(__cdecl*)(int, int);
  static Fn fn = nullptr;
  static bool tried = false;
  if (!tried) { tried = true; fn = reinterpret_cast<Fn>(VA(0x525520, 5)); }
  return fn ? fn(key, type) : -2;
}
void SsBindsReadIni() {
  BYTE invert = 0;
  DWORD sens = 0;
  { const auto a = VA(0x7985e8, 1); if (a) Read(reinterpret_cast<void*>(a), 0, invert); }
  { const auto a = VA(0x79858a, 4); if (a) Read(reinterpret_cast<void*>(a), 0, sens); }
  {
    using Fn = void(__cdecl*)();
    static Fn fn = nullptr;
    static bool tried = false;
    if (!tried) { tried = true; fn = reinterpret_cast<Fn>(VA(0x55a83b, 5)); }
    if (fn) fn(); // default_key_bindings: resets maps (and mouse invert/sens)
  }
  ZealWriteGameBytes(0x7985e8, &invert, 1);
  ZealWriteGameBytes(0x79858a, reinterpret_cast<const BYTE*>(&sens), 4);
  for (int i = 1; i < 256; ++i) {
    if (!g_ssKeyMapNames[i]) continue;
    const int kc = SsReadKeyMapFromIni(i, 0);
    if (kc != -2) {
      const auto a = VA(0x7cd84c + i * 4, 4);
      if (a) { SIZE_T w = 0; WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(a), &kc, 4, &w); }
    }
    const int ka = SsReadKeyMapFromIni(i, 1);
    if (ka != -2) {
      const auto a = VA(0x7cdc4c + i * 4, 4);
      if (a) { SIZE_T w = 0; WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(a), &ka, 4, &w); }
    }
  }
}
void SsBindsHandleInit(void* optWnd) {
  if (!optWnd) return;
  for (int cmd = 0; cmd < 256; ++cmd) {
    if (!g_ssKeyMapNames[cmd] || !g_ssKeyMapRegistered[cmd]) continue;
    ZealCxSet(static_cast<BYTE*>(optWnd) + 0x20c + cmd * 8, g_ssKeyMapNames[cmd]);
    const int cat = g_ssKeyMapCategories[cmd];
    SIZE_T w = 0;
    WriteProcessMemory(GetCurrentProcess(), static_cast<BYTE*>(optWnd) + 0x20c + cmd * 8 + 4, &cat, 4, &w);
  }
  SsBindsReadIni();
}
void __fastcall SsInitKeyboardAssignmentsHook(void* optWnd, int unused) {
  SsBindsHandleInit(optWnd);
  if (originalInitKeyboardAssignments) originalInitKeyboardAssignments(optWnd, unused);
}
void SsInstallBindsRegistry() {
  const auto namesArr = VA(0x611220, sizeof(void*) * 128);
  for (int i = 0; i < 128; ++i) {
    char* p = nullptr;
    if (namesArr) Read(reinterpret_cast<void*>(namesArr + i * 4), 0, p);
    g_ssKeyMapNames[i] = p;
  }
  SsBindsAdd(215, "OpenCloseContainers", 64 | 2); // UI | Commands
  SsBindsAdd(223, "SlowMoveRight", 1);            // Movement
  SsBindsAdd(224, "SlowMoveLeft", 1);             // Movement
  // Zeal zeal.cpp bind expansion (categories: Movement=1 Commands=2 Target=8 Chat=32 UI=64 Macros=128)
  SsBindsAdd(211, "StrafeLeft", 1);
  SsBindsAdd(212, "StrafeRight", 1);
  SsBindsAdd(213, "CycleTargetNPC", 8);
  SsBindsAdd(214, "CycleTargetPC", 8);
  SsBindsAdd(216, "ToggleLastTwo", 8);
  SsBindsAdd(217, "ReplyTarget", 8);
  SsBindsAdd(218, "PetAttack", 2);
  SsBindsAdd(219, "PetGuard", 2);
  SsBindsAdd(220, "PetBack", 2);
  SsBindsAdd(221, "PetFollow", 2);
  SsBindsAdd(222, "PetSit", 2);
  SsBindsAdd(225, "AutoFire", 2);
  SsBindsAdd(226, "TargetNPCCorpse", 8);
  SsBindsAdd(227, "TargetPCCorpse", 8);
  SsBindsAdd(228, "ToggleMap", 64);
  SsBindsAdd(229, "ToggleMapBackground", 64);
  SsBindsAdd(230, "ToggleMapZoom", 64);
  SsBindsAdd(231, "ToggleMapLabels", 64);
  SsBindsAdd(232, "ToggleMapLevelUp", 64);
  SsBindsAdd(233, "ToggleMapLevelDown", 64);
  SsBindsAdd(234, "ToggleMapShowRaid", 64);
  SsBindsAdd(235, "ToggleNameplateColors", 8);
  SsBindsAdd(236, "ToggleNameplateConColors", 8);
  SsBindsAdd(237, "FlashMapMemberNames", 64);
  SsBindsAdd(238, "ToggleNameplateSelf", 8);
  SsBindsAdd(239, "ToggleNameplateX", 8);
  SsBindsAdd(240, "ToggleNameplateRaidPets", 8);
  SsBindsAdd(241, "ToggleMapGridLines", 64);
  SsBindsAdd(242, "ToggleMapInteractiveMode", 64);
  SsBindsAdd(243, "CycleTargetPCCorpses", 8);
  SsBindsAdd(244, "BuySell", 64);
  SsBindsAdd(245, "CloseAllTellWindows", 32);
  SsBindsAdd(246, "LootTarget", 2);
  SsBindsAdd(247, "PetHealth", 2);
  SsBindsAdd(248, "CloseRecentTellWindow", 32);
  SsBindsAdd(249, "PetHold", 2);
  SsBindsAdd(250, "Assist", 8);
  SsBindsAdd(251, "RangeAttack", 2);
  SsBindsAdd(252, "AssistRefresh", 8);
  SsBindsAdd(255, "AutoInventory", 2 | 128);
  for (int slot = 0; slot < 10; ++slot)
    SsBindsAdd(131 + slot, ("HotbarPage10Slot" + std::to_string(slot + 1)).c_str(), 128); // Macros
  for (int button = 0; button < 12; ++button)
    SsBindsAdd(141 + button, ("SocialPage10Slot" + std::to_string(button + 1)).c_str(), 128); // Macros
  const std::uint32_t namesImm = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(g_ssKeyMapNames));
  const std::uint32_t sectionImm = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(g_ssKeyMapIniSection));
  ZealWriteGameBytes(0x52507a, reinterpret_cast<const BYTE*>(&namesImm), 4);
  ZealWriteGameBytes(0x525477, reinterpret_cast<const BYTE*>(&sectionImm), 4);
  ZealWriteGameBytes(0x5254d9, reinterpret_cast<const BYTE*>(&namesImm), 4);
  ZealWriteGameBytes(0x525514, reinterpret_cast<const BYTE*>(&sectionImm), 4);
  ZealWriteGameBytes(0x525544, reinterpret_cast<const BYTE*>(&namesImm), 4);
  ZealWriteGameBytes(0x525596, reinterpret_cast<const BYTE*>(&sectionImm), 4);
  const BYTE eb = 0xeb;
  ZealWriteGameBytes(0x42c52f, &eb, 1);
  const std::uint32_t numBinds = 256;
  ZealWriteGameBytes(0x52485a, reinterpret_cast<const BYTE*>(&numBinds), 4);
  std::uint32_t altEnd = 0x7cdc4c + 256 * 4;
  { const auto a = VA(0x7cdc4c, 4); if (a) altEnd = static_cast<std::uint32_t>(a + 256 * 4); }
  ZealWriteGameBytes(0x52591c, reinterpret_cast<const BYTE*>(&altEnd), 4);
}

// ---------------- Zeal spellsets.cpp core ----------------
void* SsSpellMgr() {
  void* m = nullptr;
  const auto a = VA(0x805cb0, sizeof(void*));
  if (a) Read(reinterpret_cast<void*>(a), 0, m);
  return m;
}
void* SsSpellById(int id) {
  void* mgr = SsSpellMgr();
  if (!mgr || id < 1 || id >= 4000) return nullptr;
  void* s = nullptr;
  Read(mgr, std::size_t(id * 4), s);
  return s;
}
std::string SsSpellName(void* spell) {
  char* p = nullptr;
  if (spell) Read(spell, 0xd0, p);
  if (!p) return {};
  char buf[128] = {};
  Read(p, 0, buf);
  buf[127] = 0;
  return buf;
}
bool SsCheckCasterLevel(int spellId) {
  void* mgr = SsSpellMgr();
  void* ci = SsCharInfo();
  if (!mgr || !ci) { SsPrintShout("SpellSet game state error. Aborting."); return false; }
  void* spell = SsSpellById(spellId);
  if (!spell) { SsPrintShout("SpellSet game state error. Aborting."); return false; }
  BYTE cls = 0; Read(ci, 0x8c, cls);
  BYTE lvl = 0; Read(spell, std::size_t(0x9c + cls), lvl);
  WORD myLevel = 0; Read(ci, 0x90, myLevel);
  if ((int)myLevel < (int)lvl) {
    char buf[256];
    std::snprintf(buf, sizeof(buf), "Stop dying. You will have to achieve level %i to memorize the spell %s",
                  (int)lvl, SsSpellName(spell).c_str());
    SsPrintShout(buf);
    return false;
  }
  return true;
}
void* SsSpellBookWnd() { return ZealWindowPtr(0x63d64c); }
bool SsSpellBookActive() {
  void* sb = SsSpellBookWnd();
  BYTE a = 0;
  return sb && Read(sb, 0x134, a) && a != 0;
}
void SsSbActivate() {
  void* sb = SsSpellBookWnd();
  if (!sb) return;
  using Fn = void(__thiscall*)(const void*);
  static Fn fn = nullptr;
  static bool tried = false;
  if (!tried) { tried = true; fn = reinterpret_cast<Fn>(VA(0x43441f, 5)); }
  if (fn) fn(sb);
}
void SsSbDeactivate() {
  void* sb = SsSpellBookWnd();
  if (!sb) return;
  using Fn = void(__thiscall*)(const void*);
  static Fn fn = nullptr;
  static bool tried = false;
  if (!tried) { tried = true; fn = reinterpret_cast<Fn>(VA(0x43450a, 5)); }
  if (fn) fn(sb);
}
void SsSbStopAction() {
  void* sb = SsSpellBookWnd();
  if (!sb) return;
  using Fn = void(__thiscall*)(const void*);
  static Fn fn = nullptr;
  static bool tried = false;
  if (!tried) { tried = true; fn = reinterpret_cast<Fn>(VA(0x435531, 5)); }
  if (fn) fn(sb);
}
void SsSbBeginMemorize(int book, int gem) {
  void* sb = SsSpellBookWnd();
  if (!sb) return;
  using Fn = void(__thiscall*)(const void*, int, int, bool);
  static Fn fn = nullptr;
  static bool tried = false;
  if (!tried) { tried = true; fn = reinterpret_cast<Fn>(VA(0x434a05, 5)); }
  if (fn) fn(sb, book, gem, false);
}
void SsForgetGem(int idx) {
  void* cw = ZealWindowPtr(0x63d648);
  if (!cw) return;
  using Fn = void(__thiscall*)(const void*, int);
  static Fn fn = nullptr;
  static bool tried = false;
  if (!tried) { tried = true; fn = reinterpret_cast<Fn>(VA(0x40a662, 5)); }
  if (fn) fn(cw, idx);
}
struct SsPendingMem { int book; int gem; ULONGLONG due; };
std::vector<SsPendingMem> g_ssPendingMem;
std::vector<std::pair<int, int>> g_ssMemBuffer;
void SsMemorize(int book, int gem) {
  if (!SsSpellBookWnd()) return;
  if (!SsSpellBookActive()) SsSbActivate();
  if (!SsSpellBookActive()) return;
  g_ssPendingMem.push_back({book, gem, GetTickCount64() + 25});
}
bool SsIsMounted() {
  void* self = SsSelfEnt();
  void* ai = nullptr;
  if (!self || !Read(self, 0x84, ai) || !ai) return false;
  void* m = nullptr;
  Read(ai, 0x194, m);
  return m != nullptr;
}
bool SsIsSitting() {
  void* self = SsSelfEnt();
  BYTE st = 0;
  return self && Read(self, 0xb1, st) && st == 110;
}
void SsTick() {
  if (!g_ssMemBuffer.empty() && !SsSpellBookActive()) g_ssMemBuffer.clear();
  const ULONGLONG now = GetTickCount64();
  for (std::size_t i = 0; i < g_ssPendingMem.size();) {
    if (g_ssPendingMem[i].due > now) { ++i; continue; }
    const SsPendingMem pm = g_ssPendingMem[i];
    g_ssPendingMem.erase(g_ssPendingMem.begin() + std::ptrdiff_t(i));
    if (SsSpellBookActive() && (SsIsSitting() || SsIsMounted())) SsSbBeginMemorize(pm.book, pm.gem);
  }
}
// --- per-character spellsets.ini storage (Zeal IO_ini adapted to profile APIs)
std::wstring SsWideStr(const std::string& s) {
  std::wstring w;
  for (unsigned char c : s) w += static_cast<wchar_t>(c);
  return w;
}
std::string SsNarrowStr(const std::wstring& w) {
  std::string s;
  for (wchar_t c : w) s += (c >= 0 && c < 128) ? static_cast<char>(c) : '?';
  return s;
}
std::wstring SsIniPathW() {
  std::string name = "unknown";
  if (void* ci = SsCharInfo()) {
    char buf[64] = {};
    Read(ci, 0x02, buf);
    buf[63] = 0;
    if (buf[0]) name = buf;
  }
  return SpellGameDirectory() / (SsWideStr(name) + L"_spellsets.ini");
}
bool SsIniExists(const std::string& sec) {
  wchar_t buf[64] = {};
  GetPrivateProfileStringW(SsWideStr(sec).c_str(), L"0", L"__ss_none__", buf, 64, SsIniPathW().c_str());
  return std::wcscmp(buf, L"__ss_none__") != 0;
}
void SsIniKeyStr(int key, wchar_t* out, std::size_t n) { std::swprintf(out, n, L"%d", key); }
int SsIniGetInt(const std::string& sec, int key, int def) {
  wchar_t k[8] = {};
  SsIniKeyStr(key, k, 8);
  return GetPrivateProfileIntW(SsWideStr(sec).c_str(), k, def, SsIniPathW().c_str());
}
void SsIniSetInt(const std::string& sec, int key, int val) {
  wchar_t k[8] = {};
  wchar_t v[16] = {};
  SsIniKeyStr(key, k, 8);
  std::swprintf(v, 16, L"%d", val);
  WritePrivateProfileStringW(SsWideStr(sec).c_str(), k, v, SsIniPathW().c_str());
}
bool SsIniDeleteSection(const std::string& sec) {
  return WritePrivateProfileStringW(SsWideStr(sec).c_str(), nullptr, nullptr, SsIniPathW().c_str()) != FALSE;
}
std::vector<std::string> SsIniSectionNames() {
  std::vector<std::string> out;
  std::vector<wchar_t> buf(65536, 0);
  const std::wstring path = SsIniPathW();
  const UINT n = GetPrivateProfileSectionNamesW(buf.data(), static_cast<DWORD>(buf.size()), path.c_str());
  if (!n) return out;
  for (UINT i = 0; i < n;) {
    const std::wstring sec(&buf[i]);
    if (sec.empty()) break;
    out.push_back(SsNarrowStr(sec));
    i += static_cast<UINT>(sec.size()) + 1;
  }
  return out;
}
bool SsValidName(const std::string& name) {
  if (name.empty() || name.size() > 32) { SsPrint("Invalid spellset name"); return false; }
  return true;
}
void SsSaveSet(const std::string& name) {
  if (!SsValidName(name)) return;
  void* ci = SsCharInfo();
  if (!ci) return;
  SsPrint("Saving spellset [" + name + "]");
  for (int i = 0; i < 8; ++i) {
    short v = -1;
    Read(ci, std::size_t(0xb32 + i * 2), v);
    SsIniSetInt(name, i, (int)v);
  }
  g_ssSetsDirty = true;
}
void SsRemoveSet(const std::string& name) {
  SsPrint("Removing spellset [" + name + "]");
  if (!SsIniDeleteSection(name)) SsPrint("Error removing spellset [" + name + "]");
  g_ssSetsDirty = true;
}
void SsLoadSet(const std::string& name) {
  g_ssMemBuffer.clear();
  SsSbStopAction();
  if (!SsValidName(name)) return;
  void* ci = SsCharInfo();
  if (!SsSpellMgr() || !ci) return;
  if (!SsIniExists(name)) { SsPrint("The spellset [" + name + "] does not exist"); return; }
  SsPrint("Loading spellset [" + name + "]");
  for (int gem = 7; gem >= 0; --gem) {
    const int spellId = SsIniGetInt(name, gem, -1);
    if (spellId == -1) continue;
    if (spellId < 1 || spellId >= 4000 || !SsSpellById(spellId)) {
      char buf[256];
      std::snprintf(buf, sizeof(buf), "Error loading spellset [%s]: spell id at index [%i] is [%i]",
                    name.c_str(), gem, spellId);
      SsPrint(buf);
      break;
    }
    short memmed = -1;
    Read(ci, std::size_t(0xb32 + gem * 2), memmed);
    if ((int)memmed != spellId) {
      if (memmed != -1) SsForgetGem(gem);
      if (!SsCheckCasterLevel(spellId)) continue;
      for (int book = 0; book < 512; ++book) {
        WORD bs = 0;
        Read(ci, std::size_t(0x732 + book * 2), bs);
        if ((int)bs == spellId) { g_ssMemBuffer.push_back({book, gem}); break; }
      }
    }
  }
  if (!g_ssMemBuffer.empty()) SsMemorize(g_ssMemBuffer.back().first, g_ssMemBuffer.back().second);
}
void SsMemorizeSingle(int book, int gem) {
  g_ssMemBuffer.clear();
  SsSbStopAction();
  void* ci = SsCharInfo();
  if (!SsSpellMgr() || !ci) return;
  WORD sid = 0;
  Read(ci, std::size_t(0x732 + book * 2), sid);
  if (!SsCheckCasterLevel((int)sid)) return;
  g_ssMemBuffer.push_back({book, gem});
  SsMemorize(book, gem);
}
void SsHandleFinishedMemorizing() {
  if (g_ssMemBuffer.empty()) return;
  if (!SsSpellBookActive()) { g_ssMemBuffer.clear(); return; }
  g_ssMemBuffer.pop_back();
  if (!g_ssMemBuffer.empty())
    SsMemorize(g_ssMemBuffer.back().first, g_ssMemBuffer.back().second);
  else
    SsSbDeactivate();
}
void __fastcall SsFinishMemorizingHook(int t, int u, int a1, int a2) {
  SsHandleFinishedMemorizing();
  if (originalFinishMemorizing) originalFinishMemorizing(t, u, a1, a2);
}
void __fastcall SsFinishScribingHook(int t, int u, int a1, int a2) {
  if (originalFinishScribing) originalFinishScribing(t, u, a1, a2);
  g_ssSpellsDirty = true;
}
// --- native context menus (Zeal ContextMenu/ContextMenuManager) ---
struct SsMenuPair { int index; void* menu; };
std::vector<SsMenuPair> g_ssSpellsMenus, g_ssSetsMenus;
std::map<int, std::string> g_ssSetsMap;
void* g_ssLastGem = nullptr;
bool g_ssSpellsDirty = true, g_ssSetsDirty = true;
void SsMarkSpellsDirty() { g_ssSpellsDirty = true; }
void* SsCtxManager() { return ZealWindowPtr(0x63d5cc); }
void __fastcall SsMenuCustomDestructor(void* menu, int unusedEDX, bool deleteMe) {
  (void)unusedEDX;
  void* tbl = nullptr;
  if (menu) Read(menu, 0, tbl);
  if (tbl) std::free(tbl);
  const auto defVa = VA(0x5e4a24, sizeof(void*));
  if (menu && defVa) {
    const void* dv = reinterpret_cast<const void*>(defVa);
    SIZE_T w = 0;
    WriteProcessMemory(GetCurrentProcess(), menu, &dv, sizeof(void*), &w);
    void* fn = nullptr;
    Read(reinterpret_cast<void*>(defVa + 4), 0, fn);
    if (fn) reinterpret_cast<void(__thiscall*)(void*, bool)>(fn)(menu, deleteMe);
  }
}
struct SsCXRect { int l, t, r, b; };
void* SsCreateContextMenu(void* notificationFn) {
  void* heap = nullptr;
  { const auto a = VA(0x80b420, sizeof(void*)); if (a) Read(reinterpret_cast<void*>(a), 0, heap); }
  if (!heap) return nullptr;
  void* menu = HeapAlloc(heap, 0, 0x1f8);
  if (!menu) return nullptr;
  std::memset(menu, 0, 0x1f8);
  {
    using CtorFn = void(__fastcall*)(void*, int, int, int, SsCXRect);
    static CtorFn fn = nullptr;
    static bool tried = false;
    if (!tried) { tried = true; fn = reinterpret_cast<CtorFn>(VA(0x417785, 5)); }
    if (fn) fn(menu, 0, 0, 0, SsCXRect{100, 100, 100, 100});
  }
  void* oldTbl = nullptr;
  Read(menu, 0, oldTbl);
  if (!oldTbl) return menu;
  void* newTbl = std::malloc(0x120);
  if (!newTbl) return menu;
  { SIZE_T got = 0; ReadProcessMemory(GetCurrentProcess(), oldTbl, newTbl, 0x120, &got); }
  {
    SIZE_T w = 0;
    void* dtor = reinterpret_cast<void*>(&SsMenuCustomDestructor);
    WriteProcessMemory(GetCurrentProcess(), static_cast<BYTE*>(newTbl) + 4, &dtor, sizeof(void*), &w);
    if (notificationFn)
      WriteProcessMemory(GetCurrentProcess(), static_cast<BYTE*>(newTbl) + 0x84, &notificationFn, sizeof(void*), &w);
    WriteProcessMemory(GetCurrentProcess(), menu, &newTbl, sizeof(void*), &w);
    BYTE one = 1;
    WriteProcessMemory(GetCurrentProcess(), static_cast<BYTE*>(menu) + 0x28, &one, 1, &w);
    WriteProcessMemory(GetCurrentProcess(), static_cast<BYTE*>(menu) + 0x29, &one, 1, &w);
  }
  return menu;
}
int SsMenuAddItem(void* menu, const std::string& text, int index, bool hasChildren) {
  struct Cx { void* data; };
  Cx cx{nullptr};
  {
    using CxCtorFn = void(__thiscall*)(void*, const char*);
    static CxCtorFn fn = nullptr;
    static bool tried = false;
    if (!tried) { tried = true; fn = reinterpret_cast<CxCtorFn>(VA(0x575f30, 5)); }
    if (fn) fn(&cx, text.c_str());
  }
  using AddFn = int(__thiscall*)(void*, Cx, int, bool);
  static AddFn fn = nullptr;
  static bool tried = false;
  if (!tried) { tried = true; fn = reinterpret_cast<AddFn>(VA(0x417910, 5)); }
  if (!fn) return -1;
  return fn(menu, cx, hasChildren ? (index | (int)0x80000000) : index, false);
}
int SsMenuAddToManager(std::vector<SsMenuPair>& menus, void* menu) {
  void* mgr = SsCtxManager();
  if (!mgr || !menu) return -1;
  using AddFn = int(__thiscall*)(void*, void*);
  static AddFn fn = nullptr;
  static bool tried = false;
  if (!tried) { tried = true; fn = reinterpret_cast<AddFn>(VA(0x417ed4, 5)); }
  const int idx = fn ? fn(mgr, menu) : -1;
  menus.push_back({idx, menu});
  return idx;
}
void SsMenuPopup(int idx, void* menu, SsCXPoint pt) {
  void* mgr = SsCtxManager();
  if (!mgr || idx < 0) return;
  using Fn = int(__thiscall*)(void*, int, SsCXPoint, void*);
  static Fn fn = nullptr;
  static bool tried = false;
  if (!tried) { tried = true; fn = reinterpret_cast<Fn>(VA(0x41822d, 5)); }
  if (fn) fn(mgr, idx, pt, menu);
}
void SsDestroyMenus(std::vector<SsMenuPair>& menus) {
  if (menus.empty()) return;
  void* mgr = SsCtxManager();
  for (const auto& pr : menus) {
    if (!mgr || !pr.menu || pr.index < 0) continue;
    void* cur = nullptr;
    Read(mgr, std::size_t(0x128 + pr.index * 4), cur);
    if (cur == pr.menu) {
      using Fn = int(__thiscall*)(void*, int, bool);
      static Fn fn = nullptr;
      static bool tried = false;
      if (!tried) { tried = true; fn = reinterpret_cast<Fn>(VA(0x417e1b, 5)); }
      if (fn) fn(mgr, pr.index, true);
    }
  }
  menus.clear();
}
void SsMenuSeparator(void* menu) {
  using Fn = void(__thiscall*)(const void*);
  static Fn fn = nullptr;
  static bool tried = false;
  if (!tried) { tried = true; fn = reinterpret_cast<Fn>(VA(0x417a41, 5)); }
  if (fn) fn(menu);
}
void SsMenuEnableLine(void* menu, int idx, bool on) {
  using Fn = void(__thiscall*)(const void*, int, bool);
  static Fn fn = nullptr;
  static bool tried = false;
  if (!tried) { tried = true; fn = reinterpret_cast<Fn>(VA(0x579f90, 5)); }
  if (fn) fn(menu, idx, on);
}
void SsApplyCtxMenuManagerPatch() {
  BYTE stub[16] = {0x85, 0xd2, 0x74, 0x04, 0x80, 0x62, 0x29, 0x00,
                   0x41, 0xba, 0x56, 0x82, 0x41, 0x00, 0xff, 0xe2};
  const auto targetVa = VA(0x418256, 4);
  const std::uint32_t imm = static_cast<std::uint32_t>(targetVa ? targetVa : 0x418256);
  std::memcpy(stub + 10, &imm, 4);
  void* mem = VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
  if (!mem) return;
  std::memcpy(mem, stub, sizeof(stub));
  DWORD oldProt = 0;
  VirtualProtect(mem, sizeof(stub), PAGE_EXECUTE_READ, &oldProt);
  const auto patchVa = VA(0x418251, 5);
  if (!patchVa) return;
  BYTE jmp[5] = {0xe9, 0, 0, 0, 0};
  const std::int32_t rel = static_cast<std::int32_t>(
      reinterpret_cast<std::uintptr_t>(mem) - static_cast<std::uintptr_t>(patchVa + 5));
  std::memcpy(jmp + 1, &rel, 4);
  ZealWriteGameBytes(0x418251, jmp, 5);
}
// --- Gusto adv-input prompts (fork adaptation of Zeal InputDialog) ---
enum SsPromptMode { SsPromptNone, SsPromptSave, SsPromptDelete };
SsPromptMode g_ssPrompt = SsPromptNone;
std::string g_ssPromptTarget;
void SsCancelPrompt() {
  g_ssPrompt = SsPromptNone;
  g_ssPromptTarget.clear();
}
void SsBeginPrompt(SsPromptMode m, const std::string& target, const std::string& msg) {
  g_ssPrompt = m;
  g_ssPromptTarget = target;
  SsPrint(msg);
  AdvSetFocus(true);
}
bool SsPromptTryConsume(const std::string& text) {
  if (g_ssPrompt == SsPromptNone) return false;
  if (!text.empty() && text[0] == '/') { SsCancelPrompt(); return false; }
  if (text.empty()) { SsPrint("Spellset prompt cancelled."); SsCancelPrompt(); return true; }
  if (g_ssPrompt == SsPromptSave) {
    SsCancelPrompt();
    SsSaveSet(text);
    return true;
  }
  const std::string target = g_ssPromptTarget;
  SsCancelPrompt();
  if (hud::LowerAscii(text) == "yes") SsRemoveSet(target);
  return true;
}
// --- menu data/build/notification handlers ---
struct SsMenuData {
  std::string name;
  std::string category;
  std::string subcategory;
  int id = 0;
  bool operator<(const SsMenuData& o) const { return name < o.name; }
};
std::map<std::string, std::map<std::string, std::list<SsMenuData>>> SsSpellCategories() {
  std::map<std::string, std::map<std::string, std::list<SsMenuData>>> out;
  void* ci = SsCharInfo();
  if (!ci) return out;
  BYTE cls = 0;
  Read(ci, 0x8c, cls);
  struct SpellRef { int id; void* spell; BYTE level; std::string name; };
  std::vector<SpellRef> spells;
  for (int n = 0; n < 512; ++n) {
    WORD sid = 0;
    Read(ci, std::size_t(0x732 + n * 2), sid);
    if (!sid || sid >= 4000) continue;
    void* sp = SsSpellById((int)sid);
    if (!sp) continue;
    BYTE lv = 0;
    Read(sp, std::size_t(0x9c + cls), lv);
    spells.push_back({(int)sid, sp, lv, SsSpellName(sp)});
  }
  std::sort(spells.begin(), spells.end(), [](const SpellRef& a, const SpellRef& b) {
    if (a.level != b.level) return a.level > b.level;
    return a.name < b.name;
  });
  bool alt = false;
  { Guard guard; alt = cfg.altTransportCats; }
  for (auto& s : spells) {
    SpellCat sc = getSpellCategoryAndSubcategory(s.id, alt);
    const std::string spellName = SsSpellName(s.spell);
    const char* nm = sc.NewName ? sc.NewName : spellName.c_str();
    const bool altT = (sc.Category == 123 && alt);
    char buf[256];
    if (altT) std::snprintf(buf, sizeof(buf), "%s - %d", nm, (int)s.level);
    else std::snprintf(buf, sizeof(buf), "%d - %s", (int)s.level, nm);
    SsMenuData md;
    md.name = buf;
    md.id = s.id;
    out[GetSpellCategoryName(static_cast<DWORD>(sc.Category))][GetSpellSubCategoryName(static_cast<DWORD>(sc.SubCategory))].push_back(md);
  }
  if (alt) {
    auto it = out.find("Transport");
    if (it != out.end()) for (auto& sub : it->second) sub.second.sort();
  }
  return out;
}
void SsEnsureSpellsMenus() {
  if (!g_ssSpellsDirty && !g_ssSpellsMenus.empty()) return;
  if (!SsCtxManager()) return;
  SsDestroyMenus(g_ssSpellsMenus);
  g_ssSpellsDirty = false;
  if (!SsSelfEnt() || !SsCharInfo()) return;
  void* root = SsCreateContextMenu(reinterpret_cast<void*>(&SsSpellsMenuNotification));
  if (!root) return;
  const auto cats = SsSpellCategories();
  for (const auto& catPair : cats) {
    void* sub = SsCreateContextMenu(nullptr);
    for (const auto& subPair : catPair.second) {
      void* subMenu = SsCreateContextMenu(nullptr);
      for (const auto& sp : subPair.second) SsMenuAddItem(subMenu, sp.name, 0x10000 + sp.id, false);
      SsMenuAddItem(sub, subPair.first, SsMenuAddToManager(g_ssSpellsMenus, subMenu), true);
    }
    SsMenuAddItem(root, catPair.first, SsMenuAddToManager(g_ssSpellsMenus, sub), true);
  }
  SsMenuAddToManager(g_ssSpellsMenus, root);
}
void SsEnsureSetsMenus() {
  if (!g_ssSetsDirty && !g_ssSetsMenus.empty()) return;
  if (!SsCtxManager()) return;
  SsDestroyMenus(g_ssSetsMenus);
  g_ssSetsDirty = false;
  if (!SsSelfEnt() || !SsCharInfo()) return;
  g_ssSetsMap.clear();
  std::vector<std::string> sets = SsIniSectionNames();
  std::sort(sets.begin(), sets.end());
  void* root = SsCreateContextMenu(reinterpret_cast<void*>(&SsSpellsetMenuNotification));
  if (!root) return;
  const int headerIdx = SsMenuAddItem(root, "Spell Sets", 0x30000, false);
  if (headerIdx >= 0) SsMenuEnableLine(root, headerIdx, false);
  for (std::size_t i = 0; i < sets.size(); ++i) {
    SsMenuAddItem(root, sets[i], 0x20000 + (int)i, false);
    g_ssSetsMap[0x20000 + (int)i] = sets[i];
  }
  SsMenuSeparator(root);
  void* delMenu = SsCreateContextMenu(nullptr);
  for (std::size_t i = 0; i < sets.size(); ++i) SsMenuAddItem(delMenu, sets[i], 0x22000 + (int)i, false);
  SsMenuAddItem(root, "Delete", SsMenuAddToManager(g_ssSetsMenus, delMenu), true);
  SsMenuSeparator(root);
  SsMenuAddItem(root, "Save New", 0x21000, false);
  SsMenuAddToManager(g_ssSetsMenus, root);
}
void SsHandleGemMenuNotification(int msgData) {
  if (g_ssSpellsMenus.empty() || !g_ssLastGem) return;
  void* cw = ZealWindowPtr(0x63d648);
  if (!cw) return;
  int index = -1;
  for (int i = 0; i < 8; ++i) {
    void* g = nullptr;
    Read(cw, std::size_t(0x13c + i * 4), g);
    if (g && g == g_ssLastGem) { index = i; break; }
  }
  if (index == -1) { SsPrint("Could not find gem index to update"); return; }
  void* ci = SsCharInfo();
  if (!ci) return;
  const int spellId = msgData - 0x10000;
  int book = -1;
  for (int i = 0; i < 512; ++i) {
    WORD bs = 0;
    Read(ci, std::size_t(0x732 + i * 2), bs);
    if ((int)bs == spellId) { book = i; break; }
  }
  if (book != -1) SsMemorizeSingle(book, index);
  else {
    char buf[128];
    std::snprintf(buf, sizeof(buf), "Could not find spell [%i] in your spellbook.", spellId);
    SsPrint(buf);
  }
}
void SsHandleSetsMenuNotification(int msgData) {
  if (g_ssSetsMenus.empty()) return;
  if (msgData == 0x21000) {
    SsBeginPrompt(SsPromptSave, "", "Enter a name for this spellset in Gusto Chat input and press Enter.");
    return;
  }
  if (msgData >= 0x22000) {
    const int off = 0x22000 - 0x20000;
    auto it = g_ssSetsMap.find(msgData - off);
    if (it == g_ssSetsMap.end()) return;
    SsBeginPrompt(SsPromptDelete, it->second, "Delete " + it->second + "? Type yes in Gusto Chat input to confirm.");
    return;
  }
  auto it = g_ssSetsMap.find(msgData);
  if (it != g_ssSetsMap.end()) SsLoadSet(it->second);
}
int __fastcall SsSpellsMenuNotification(void* menuThis, int unused, void* pWnd, unsigned int msg, void* data) {
  (void)menuThis; (void)unused; (void)pWnd; (void)msg;
  SsHandleGemMenuNotification((int)reinterpret_cast<std::intptr_t>(data));
  return 1;
}
int __fastcall SsSpellsetMenuNotification(void* menuThis, int unused, void* pWnd, unsigned int msg, void* data) {
  (void)menuThis; (void)unused; (void)pWnd; (void)msg;
  SsHandleSetsMenuNotification((int)reinterpret_cast<std::intptr_t>(data));
  return 1;
}
int __fastcall SsSpellGemRbuttonHook(void* gem, int unused, SsCXPoint pt, unsigned int flag) {
  if (gem) {
    std::int32_t icon = -2;
    Read(gem, 0x168, icon);
    if (icon == -1) {
      SsEnsureSpellsMenus();
      if (!g_ssSpellsMenus.empty()) {
        g_ssLastGem = gem;
        const auto& pr = g_ssSpellsMenus.back();
        SsMenuPopup(pr.index, pr.menu, pt);
      }
    }
  }
  if (originalSpellGemRbutton) return originalSpellGemRbutton(gem, unused, pt, flag);
  return 0;
}
int __fastcall SsCastSpellWndNotificationHook(void* wnd, int unused, void* src, unsigned int flag, void* unk3) {
  if (src && wnd && flag == 3) {
    void* sb = nullptr;
    Read(wnd, 0x15c, sb);
    if (sb && src == sb) {
      SsEnsureSetsMenus();
      if (!g_ssSetsMenus.empty()) {
        std::int16_t mx = 0, my = 0;
        if (const auto a = VA(0x798580, 2)) Read(reinterpret_cast<void*>(a), 0, mx);
        if (const auto a = VA(0x798582, 2)) Read(reinterpret_cast<void*>(a), 0, my);
        const auto& pr = g_ssSetsMenus.back();
        SsMenuPopup(pr.index, pr.menu, SsCXPoint{(int)mx, (int)my});
      }
    }
  }
  if (originalCastSpellWndNotification) return originalCastSpellWndNotification(wnd, unused, src, flag, unk3);
  return 0;
}
void SsOnZone() {
  g_ssSpellsMenus.clear();
  g_ssSetsMenus.clear();
  g_ssSetsMap.clear();
  g_ssMemBuffer.clear();
  g_ssPendingMem.clear();
  g_ssLastGem = nullptr;
  SsCancelPrompt();
  g_ssSpellsDirty = true;
  g_ssSetsDirty = true;
}


// ---- Zeal item_display.cpp + mouseover_display.cpp ports ----
// Fork adaptations: InitUI/CleanUI callbacks become lazy creation on the
// HUD tick (gated on charinfo + a live ItemWnd) and guarded destroy on
// zone; buff/gem vtable slots are not restored on zone (the old vtable
// objects may already be freed by then - new windows are re-patched).
// spell_info.txt is embedded as an RCDATA resource (id 1).

void MoCleanUi();
extern void* g_moOrigInvSlotMouseMove;
extern void* g_moOrigInvSlotWheelMove;
int __fastcall MoInvSlotMouseMoveHook(void*, int, int, int, unsigned int);
int __fastcall MoInvSlotWheelHook(void*, int, int, int, int, int);
void* SsReadPtrAt(void* base, std::size_t off) {
  void* p = nullptr;
  if (base) Read(base, off, p);
  return p;
}
bool SsWriteMemAt(void* addr, const void* data, std::size_t len) {
  if (!addr || !data) return false;
  SIZE_T w = 0;
  return WriteProcessMemory(GetCurrentProcess(), addr, data, len, &w) != FALSE && w == len;
}
std::vector<std::string> SsSplitText(const std::string& input, const std::string& delim) {
  std::vector<std::string> strings;
  std::size_t start = 0, end = 0;
  while (end != std::string::npos && start < input.size()) {
    end = input.find(delim, start);
    const std::size_t count = (end == std::string::npos) ? std::string::npos : end - start;
    strings.push_back(input.substr(start, count));
    start = end + delim.size();
  }
  return strings;
}
// --- struct field readers (offsets from Zeal game_structures/game_ui) ---
BYTE IdByteAt(const void* p, std::size_t off) { BYTE v = 0; if (p) Read(p, off, v); return v; }
signed char IdSByteAt(const void* p, std::size_t off) { signed char v = 0; if (p) Read(p, off, v); return v; }
WORD IdWordAt(const void* p, std::size_t off) { WORD v = 0; if (p) Read(p, off, v); return v; }
short IdShortAt(const void* p, std::size_t off) { short v = 0; if (p) Read(p, off, v); return v; }
int IdIntAt(const void* p, std::size_t off) { int v = 0; if (p) Read(p, off, v); return v; }
DWORD IdDwordAt(const void* p, std::size_t off) { DWORD v = 0; if (p) Read(p, off, v); return v; }
// ---- Zeal spell_effects.cpp port ----
// SPELL fields (Zeal game_structures SPELL): OldParticleEffect +0xF0,
// SpellAffectIndex +0xF4, NewParticleEffect +0xF8, SpellAnim +0xFC.
struct SeOrigEffect { void* oldFx = nullptr; int affect = 0; DWORD newFx = 0; int anim = 0; };
struct SeOverride { int type = 0; int src = -1; bool useOld = false; }; // 0=ClientDefault 1=Classic 2=Replacement
std::array<std::optional<SeOrigEffect>, 4000> g_seOriginal;
std::array<std::optional<SeOverride>, 4000> g_seIndividual;
bool g_seInitialized = false;
bool g_seSpritesSynced = false; // sync-once guard for the per-frame init path
struct SeIdName { int id; const char* name; };
constexpr SeIdName kSeBardRefs[3] = {{717, "Selo`s Accelerando"}, {2050, "Nature's Melody"}, {7, "Hymn of Restoration"}};
constexpr SeIdName kSeBardSongs[14] = {
    {709, "Guardian Rhythms"}, {710, "Elemental Rhythms"}, {711, "Purifying Rhythms"},
    {712, "Psalm of Warmth"}, {713, "Psalm of Cooling"}, {714, "Psalm of Mystic Shielding"},
    {715, "Psalm of Vitality"}, {716, "Psalm of Purity"}, {722, "Jaxan`s Jig o` Vigor"},
    {723, "Cassindra`s Chorus of Clarity"}, {1287, "Cassindra`s Chant of Clarity"},
    {2607, "Elemental Chorus"}, {2608, "Purifying Chorus"}, {3368, "Psalm of Veeshan"}};
bool SeIsBardRef(int id) { for (const auto& s : kSeBardRefs) if (s.id == id) return true; return false; }
bool SeIsBardSong(int id) { for (const auto& s : kSeBardSongs) if (s.id == id) return true; return false; }
DWORD SeSpellNewFx(void* spell) { return spell ? IdDwordAt(spell, 0xf8) : 0; }
void SeSyncDisableSprites() {
  bool disable = false;
  { Guard guard; disable = cfg.spellFxDisableSprites; }
  const auto a = VA(0x52cbb1, 5);
  if (!a) return;
  BYTE cur[5] = {};
  SIZE_T got = 0;
  if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(a), cur, 5, &got) || got < 5) return;
  const bool currentlyDisabled = cur[0] == 0x90;
  if (disable == currentlyDisabled) { g_seSpritesSynced = true; return; }
  if (disable) {
    const BYTE nops[5] = {0x90, 0x90, 0x90, 0x90, 0x90};
    ZealWriteGameBytes(0x52cbb1, nops, 5);
  } else {
    const BYTE orig[5] = {0xe8, 0x89, 0xeb, 0xff, 0xff};
    ZealWriteGameBytes(0x52cbb1, orig, 5);
  }
  g_seSpritesSynced = true;
}
bool SeSyncBardEffects() {
  if (!SsSpellMgr()) return false;
  int mode = 0;
  { Guard guard; mode = cfg.spellFxBardEffects; }
  DWORD newEffect = 0;
  if (mode > 0 && mode <= 3) {
    const auto& ref = kSeBardRefs[mode - 1];
    void* refSpell = SsSpellById(ref.id);
    if (!refSpell || SsSpellName(refSpell) != ref.name || !SeSpellNewFx(refSpell)) return false;
    newEffect = SeSpellNewFx(refSpell);
  }
  bool noErrors = true;
  for (const auto& song : kSeBardSongs) {
    void* spell = SsSpellById(song.id);
    if (!spell || SsSpellName(spell) != song.name || IdIntAt(spell, 0xf4) != 6) {
      noErrors = false;
      continue;
    }
    SsWriteMemAt(static_cast<BYTE*>(spell) + 0xf8, &newEffect, 4);
  }
  return noErrors;
}
int SeCacheOriginalEffects() {
  g_seOriginal.fill(std::nullopt);
  int cached = 0;
  if (!SsSpellMgr()) return 0;
  for (int id = 0; id < 4000; ++id) {
    void* spell = SsSpellById(id);
    if (!spell) continue;
    SeOrigEffect o;
    Read(spell, 0xf0, o.oldFx);
    o.affect = IdIntAt(spell, 0xf4);
    o.newFx = IdDwordAt(spell, 0xf8);
    o.anim = IdIntAt(spell, 0xfc);
    g_seOriginal[id] = o;
    ++cached;
  }
  return cached;
}
void SeSyncSpellEffect(int spellId) {
  void* spell = SsSpellById(spellId);
  if (!spell || !g_seOriginal[spellId]) return;
  bool classic = false;
  int buffFx = -1, healFx = -1;
  { Guard guard; classic = cfg.spellFxClassic; buffFx = cfg.spellFxBuffEffects; healFx = cfg.spellFxHealingEffects; }
  const int affect = IdIntAt(spell, 0xf4);
  if (affect == 1 && healFx >= 0) classic = (healFx != 0);
  else if (affect == 2 && buffFx >= 0) classic = (buffFx != 0);
  const SeOrigEffect& orig = *g_seOriginal[spellId];
  SsWriteMemAt(static_cast<BYTE*>(spell) + 0xf0, &orig.oldFx, sizeof(void*));
  SsWriteMemAt(static_cast<BYTE*>(spell) + 0xf4, &orig.affect, 4);
  const DWORD newFx = classic ? 0 : orig.newFx;
  SsWriteMemAt(static_cast<BYTE*>(spell) + 0xf8, &newFx, 4);
  SsWriteMemAt(static_cast<BYTE*>(spell) + 0xfc, &orig.anim, 4);
  if (!g_seIndividual[spellId]) return;
  const SeOverride& ov = *g_seIndividual[spellId];
  if (ov.type == 1) { // Classic
    const DWORD zero = 0;
    SsWriteMemAt(static_cast<BYTE*>(spell) + 0xf8, &zero, 4);
  } else if (ov.type == 0) { // ClientDefault
    SsWriteMemAt(static_cast<BYTE*>(spell) + 0xf8, &orig.newFx, 4);
  } else if (ov.type == 2) {
    const int src = ov.src;
    if (src < 0 || src >= 4000 || !g_seOriginal[src]) return;
    const SeOrigEffect& srcFx = *g_seOriginal[src];
    if (ov.useOld && srcFx.oldFx) {
      const DWORD zero = 0;
      SsWriteMemAt(static_cast<BYTE*>(spell) + 0xf8, &zero, 4);
      SsWriteMemAt(static_cast<BYTE*>(spell) + 0xf0, &srcFx.oldFx, sizeof(void*));
      SsWriteMemAt(static_cast<BYTE*>(spell) + 0xfc, &srcFx.anim, 4);
      SsWriteMemAt(static_cast<BYTE*>(spell) + 0xf4, &srcFx.affect, 4);
    } else if (srcFx.newFx) {
      SsWriteMemAt(static_cast<BYTE*>(spell) + 0xf8, &srcFx.newFx, 4);
    }
  }
}
bool SeSyncSpellEffects() {
  if (!SsSpellMgr()) return false;
  SeSyncBardEffects();
  for (int id = 0; id < 4000; ++id) {
    if (!SsSpellById(id)) continue;
    if ((SeIsBardRef(id) || SeIsBardSong(id)) && !g_seIndividual[id]) continue;
    SeSyncSpellEffect(id);
  }
  return true;
}
std::filesystem::path SeOverridesPath() {
  return SpellGameDirectory() / L"zeal_spell_effects_override.ini";
}
void SeSaveOverrides() {
  std::ofstream out(SeOverridesPath());
  if (!out) {
    SsPrint("Error: Failed saving spell effect overrides to " + SeOverridesPath().string());
    return;
  }
  int count = 0;
  for (int id = 0; id < 4000; ++id) {
    if (!g_seIndividual[id]) continue;
    ++count;
    const SeOverride& v = *g_seIndividual[id];
    out << id << "^" << v.type << "^" << v.src << "^" << (v.useOld ? 1 : 0) << "\n";
  }
  SsPrint("Saved " + std::to_string(count) + " spell effect overrides to " + SeOverridesPath().string());
}
bool SeParseOverrideLine(const std::string& line) {
  const auto f = SsSplitText(line, "^");
  if (f.size() != 4) return false;
  int spellId = -1, type = -1;
  if (!ParseIntArg(f[0], spellId) || spellId < 0 || spellId >= 4000) return false;
  if (!ParseIntArg(f[1], type) || type < 0 || type > 2) return false;
  int src = -1;
  bool useOld = false;
  if (type == 2) {
    if (!ParseIntArg(f[2], src) || src < 0 || src >= 4000 || !g_seOriginal[src]) return false;
    int uo = 0;
    if (!ParseIntArg(f[3], uo)) return false;
    useOld = uo != 0;
  }
  g_seIndividual[spellId] = SeOverride{type, src, useOld};
  return true;
}
void SeLoadOverrides() {
  g_seIndividual.fill(std::nullopt);
  const auto path = SeOverridesPath();
  std::error_code ec;
  if (!std::filesystem::exists(path, ec)) return;
  std::ifstream in(path);
  if (!in) return;
  std::string line;
  int errors = 0;
  while (std::getline(in, line)) {
    if (!SeParseOverrideLine(line)) {
      ++errors;
      if (errors == 1) InjectLocalChatLine(("Zeal error parsing spell effects override line: " + line).c_str(), 262);
    }
  }
  if (errors)
    InjectLocalChatLine(("Zeal failed to fully parse " + std::to_string(errors) + " spell effect overrides lines").c_str(), 262);
}
void SeInitialize() {
  // Zeal syncs the sprite-crash patch immediately at load; the spell DB
  // sync is deferred until the spell manager exists (zone-in).
  if (!g_seSpritesSynced) SeSyncDisableSprites();
  if (g_seInitialized) return;
  if (!SsSpellMgr()) return; // retry next tick; caching now would cache nothing
  // The spell manager object can exist before its Spells[] entries are
  // populated (character select); only latch once the DB actually loaded,
  // otherwise every sync would no-op against an empty cache forever.
  if (SeCacheOriginalEffects() < 1000) return;
  g_seInitialized = true;
  SeLoadOverrides();
  SeSyncSpellEffects();
}
void SeEnsureInitialized() { SeInitialize(); }
std::string SeNormalizeName(const std::string& in) {
  std::string out;
  out.reserve(in.size());
  bool inWs = false;
  for (unsigned char c : in) {
    if (c == '\'' || c == '`') c = '`';
    if (std::isspace(c)) {
      if (!inWs) { out.push_back(' '); inWs = true; }
    } else {
      out.push_back((char)std::tolower(c));
      inWs = false;
    }
  }
  if (!out.empty() && out.front() == ' ') out.erase(out.begin());
  if (!out.empty() && out.back() == ' ') out.pop_back();
  if (out.size() >= 2 && ((out.front() == '"' && out.back() == '"') || (out.front() == '\'' && out.back() == '\'')))
    out = out.substr(1, out.size() - 2);
  return out;
}
void SePrintUsage() {
  SsPrint("Usage:");
  SsPrint("/spelleffects nosprites");
  SsPrint("/spelleffects list (print current settings)");
  SsPrint("/spelleffects bard <0,1,2,3>");
  SsPrint("/spelleffects <classic | default> (global settings)");
  SsPrint("/spelleffects buff <classic | default | global> (buff spells)");
  SsPrint("/spelleffects heal <classic | default | global> (healing spells)");
  SsPrint("/spelleffects lookup <spellname> (returns spell id for spellname)");
  SsPrint("/spelleffects override <target spell id> <classic | default | copy spell id | reset>");
  SsPrint("/spelleffects override reset (resets all individual spell overrides");
  SsPrint("nosprites: Disables the minor sprite enhancement of the 180 songs (out of 4000) that can cause a crash when `/showspelleffects on` is enabled");
  SsPrint("bard: Sets the effects mode (0 = default, 1, 2, 3 = alternatives) of 14 bard songs to optionally be more subtle (0 is invisible with /showspelleffects off)");
  SsPrint("global: most spell effects unless overridden (bard, buff, and heal have optional group overrides)");
  SsPrint("classic: use the old effects, default: use the new default style");
}
void SeHandleList() {
  SsPrint("/spelleffect settings:");
  bool noSprites = false, classic = false;
  int bard = 0, buff = -1, heal = -1;
  { Guard guard; noSprites = cfg.spellFxDisableSprites; bard = cfg.spellFxBardEffects; classic = cfg.spellFxClassic; buff = cfg.spellFxBuffEffects; heal = cfg.spellFxHealingEffects; }
  SsPrint(std::string("No sprites: ") + (noSprites ? "True (crash source disabled)" : "False (may crash with /showspelleffects"));
  SsPrint("Bard spells: " + std::to_string(bard) + " (0 = default invisible, 1-3 = visible)");
  SsPrint(std::string("Global spells: ") + (classic ? "Use classic" : "Use default"));
  int cachedCount = 0;
  for (const auto& o : g_seOriginal) if (o) ++cachedCount;
  SsPrint("Cached spell effects: " + std::to_string(cachedCount) + " (needs /showspelleffects on to see particles)");
  auto modeName = [](int v) { return v == 1 ? "Use classic" : v == 0 ? "Use default" : "Use global"; };
  SsPrint(std::string("Buff spells: ") + modeName(buff));
  SsPrint(std::string("Heal spells: ") + modeName(heal));
  for (int id = 0; id < 4000; ++id) {
    if (!g_seIndividual[id]) continue;
    const SeOverride& v = *g_seIndividual[id];
    if (v.type == 0) SsPrint("[" + std::to_string(id) + "]: Use client default spell effects");
    else if (v.type == 1) SsPrint("[" + std::to_string(id) + "]: Use classic spell effects");
    else SsPrint("[" + std::to_string(id) + "]: Copy " + std::string(v.useOld ? "classic" : "default") + " effects from spell id: " + std::to_string(v.src));
  }
}
bool SeHandleLookup(const std::vector<std::string>& args) {
  if (args.empty()) return false;
  std::string search = args[0];
  for (std::size_t i = 1; i < args.size(); ++i) search += " " + args[i];
  if (search.size() < 3) {
    SsPrint("Spell name lookup search requires at least the first three letters");
    return false;
  }
  if (!SsSpellMgr()) return false;
  SsPrint("[Id] lookup for \"" + search + "\":");
  const std::string norm = SeNormalizeName(search);
  for (int id = 0; id < 4000; ++id) {
    void* spell = SsSpellById(id);
    if (!spell) continue;
    const std::string name = SsSpellName(spell);
    if (name.empty()) continue;
    const std::string cand = SeNormalizeName(name);
    if (cand.rfind(norm, 0) == 0) SsPrint("[" + std::to_string(id) + "]: " + cand);
  }
  return true;
}
bool SeHandleOverride(const std::vector<std::string>& args) {
  if (args.size() == 1 && args[0] == "reset") {
    g_seIndividual.fill(std::nullopt);
    SsPrint("All individual spell effect overrides reset");
    return true;
  }
  if (args.size() != 2) return false;
  int target = -1;
  if (!ParseIntArg(args[0], target) || target < 0 || target >= 4000) return false;
  if (!SsSpellMgr()) return false;
  void* spell = SsSpellById(target);
  if (!spell || SsSpellName(spell).empty()) {
    SsPrint("Unrecognized spell id: " + std::to_string(target));
    return false;
  }
  const std::string spellName = SsSpellName(spell);
  if (args[1] == "reset") {
    SsPrint("Clearing override of spell [" + std::to_string(target) + "]: " + spellName);
    g_seIndividual[target] = std::nullopt;
    return true;
  }
  if (args[1] == "classic") {
    SsPrint("Setting classic mode override for spell [" + std::to_string(target) + "]: " + spellName);
    g_seIndividual[target] = SeOverride{1, -1, false};
    return true;
  }
  if (args[1] == "default") {
    SsPrint("Setting default mode override of spell [" + std::to_string(target) + "]: " + spellName);
    g_seIndividual[target] = SeOverride{0, -1, false};
    return true;
  }
  int copyId = -1;
  if (!ParseIntArg(args[1], copyId) || copyId < 0 || copyId >= 4000) return false;
  void* copySpell = SsSpellById(copyId);
  if (!copySpell || SsSpellName(copySpell).empty()) {
    SsPrint("Unrecognized copy spell id: " + std::to_string(copyId));
    return false;
  }
  bool useClassic = false;
  { Guard guard; useClassic = cfg.spellFxClassic; }
  SsPrint("Setting override of spell [" + std::to_string(target) + "]: " + spellName + " to copy from [" +
          std::to_string(copyId) + "]: " + SsSpellName(copySpell) + " in " + (useClassic ? "classic" : "default") + " mode");
  g_seIndividual[target] = SeOverride{2, copyId, useClassic};
  return true;
}
bool SeHandleCommand(const std::vector<std::string>& args) {
  // args = tokens after /spelleffects (or /spellfx)
  if (args.size() == 1 && args[0] == "nosprites") {
    bool v = false;
    { Guard guard; cfg.spellFxDisableSprites = !cfg.spellFxDisableSprites; v = cfg.spellFxDisableSprites; }
    Save();
    SsPrint(std::string("No sprites: ") + (v ? "True (disabled)" : "False(enabled, dpvs.dll may crash)"));
    SeSyncDisableSprites();
    return true;
  }
  if (args.size() == 1 && args[0] == "list") { SeHandleList(); return true; }
  if (args.size() == 2 && args[0] == "bard") {
    int mode = 0;
    if (!ParseIntArg(args[1], mode) || mode < 0 || mode > 3) {
      SsPrint("Error: bard effects mode must be between 0 and 3");
      return true;
    }
    { Guard guard; cfg.spellFxBardEffects = mode; }
    Save();
    SsPrint("Bard effects mode: " + std::to_string(mode));
    if (!SeSyncBardEffects()) SsPrint("Unable to modify bard effects (spell db change?)");
    return true;
  }
  if (args.size() == 1 && args[0] == "classic") {
    { Guard guard; cfg.spellFxClassic = true; }
    Save();
    SsPrint("Global spell effects: Classic");
    SeSyncSpellEffects();
    return true;
  }
  if (args.size() == 1 && args[0] == "default") {
    { Guard guard; cfg.spellFxClassic = false; }
    Save();
    SsPrint("Global spell effects: Default");
    SeSyncSpellEffects();
    return true;
  }
  if (args.size() == 2 && (args[0] == "buff" || args[0] == "heal")) {
    int& slot = (args[0] == "buff") ? cfg.spellFxBuffEffects : cfg.spellFxHealingEffects;
    const char* what = (args[0] == "buff") ? "Buff" : "Heal";
    if (args[1] == "classic") { { Guard guard; slot = 1; } SsPrint(std::string(what) + " spell effects: Classic"); }
    else if (args[1] == "default") { { Guard guard; slot = 0; } SsPrint(std::string(what) + " spell effects: Default"); }
    else if (args[1] == "global") { { Guard guard; slot = -1; } SsPrint(std::string(what) + " spell effects: Use global"); }
    else { SePrintUsage(); return true; }
    Save();
    SeSyncSpellEffects();
    return true;
  }
  if (args.size() >= 2 && args[0] == "lookup") {
    std::vector<std::string> rest(args.begin() + 1, args.end());
    SeHandleLookup(rest);
    return true;
  }
  if (args.size() >= 2 && args[0] == "override") {
    std::vector<std::string> rest(args.begin() + 1, args.end());
    if (SeHandleOverride(rest)) {
      SeSaveOverrides();
      SeSyncSpellEffects();
      return true;
    }
  }
  SePrintUsage();
  return true;
}
// Menu helpers (Misc page adjust rows)
void SeCycleBard(int dir) {
  int mode = 0;
  { Guard guard; mode = cfg.spellFxBardEffects; }
  mode += dir;
  if (mode < 0) mode = 3;
  if (mode > 3) mode = 0;
  { Guard guard; cfg.spellFxBardEffects = mode; }
  Save();
  SeSyncBardEffects();
}
void SeCycleMode(int& slot, int dir) {
  int v = -1;
  { Guard guard; v = slot; }
  v += dir;
  if (v < -1) v = 1;
  if (v > 1) v = -1;
  { Guard guard; slot = v; }
  Save();
  SeSyncSpellEffects();
}
void SeCycleBuff(int dir) { SeCycleMode(cfg.spellFxBuffEffects, dir); }
void SeCycleHeal(int dir) { SeCycleMode(cfg.spellFxHealingEffects, dir); }
void SeToggleDisableSprites() {
  { Guard guard; cfg.spellFxDisableSprites = !cfg.spellFxDisableSprites; }
  Save();
  SeSyncDisableSprites();
}
void SeToggleClassic() {
  { Guard guard; cfg.spellFxClassic = !cfg.spellFxClassic; }
  Save();
  SeSyncSpellEffects();
}

// ---- Zeal game_str.cpp port (GetString detour: replacements + suppression) ----
// Entry at 0x550EFE: push [ecx+8] / push 0 / push [esp+0xc] / call rel32.
// Hook length 5 steals only the two pushes (excludes the rel32 call, which
// CopyEntryInstructions cannot relocate).
using GsGetStringFn = const char* (__fastcall*)(int, int, int, bool*);
GsGetStringFn originalGetString = nullptr;
const std::unordered_map<int, const char*> g_gsReplacements = {
    {6551, "Toggle target and myself"},
    {4061, "You are already dragging as much as you can!"},
    {4062, "You are already dragging %1."},
    {4063, "Someone else is dragging %1."},
    {4064, "You begin to drag %1."},
    {4065, "You stop dragging the corpses."},
    {4066, "You stop dragging the corpse."},
};
std::unordered_set<int> g_gsNoPrint;
const char* __fastcall GsGetStringHook(int stringtable, int unused, int stringId, bool* valid) {
  const auto ri = g_gsReplacements.find(stringId);
  if (ri != g_gsReplacements.end()) {
    if (valid) *valid = true;
    return ri->second;
  }
  if (g_gsNoPrint.count(stringId)) return "";
  return originalGetString ? originalGetString(stringtable, unused, stringId, valid) : "";
}

// ---- Zeal autofire.cpp port ----
bool g_afEnabled = false;
bool AfEnabled() { return g_afEnabled; }
void* AfTarget() {
  void* t = nullptr;
  const auto a = VA(0x7f94ec, sizeof(void*));
  if (a) Read(reinterpret_cast<void*>(a), 0, t);
  return t;
}
bool AfIsAutoAttacking() {
  BYTE b = 0;
  const auto a = VA(0x7f6ffe, 1);
  if (a) Read(reinterpret_cast<void*>(a), 0, b);
  return b != 0;
}
void AfDoAutoAttack(bool enabled) {
  // Zeal do_autoattack: __thiscall(this=0x798540) at 0x5493B5.
  const auto fnVa = VA(0x5493b5, 5);
  const auto thisVa = VA(0x798540, 4);
  if (!fnVa || !thisVa) return;
  using Fn = void(__thiscall*)(void*, bool);
  reinterpret_cast<Fn>(fnVa)(reinterpret_cast<void*>(thisVa), enabled);
}
void AfSetMusicSelection(int number, bool enabled) {
  void* mgr = nullptr;
  const auto ma = VA(0x63dea8, sizeof(void*));
  if (ma) Read(reinterpret_cast<void*>(ma), 0, mgr);
  if (!mgr) return;
  const auto fnVa = VA(0x4d54c1, 5);
  if (!fnVa) return;
  using Fn = void(__thiscall*)(void*, int, bool);
  reinterpret_cast<Fn>(fnVa)(mgr, number, enabled);
}
bool AfCanIHitTarget(float dist) {
  void* self = SsSelfEnt();
  void* tgt = AfTarget();
  if (!self || !tgt) return false;
  const auto fnVa = VA(0x509e09, 5);
  if (!fnVa) return false;
  using Fn = bool(__thiscall*)(void*, void*, float);
  return reinterpret_cast<Fn>(fnVa)(self, tgt, dist);
}
bool AfDoAttack(unsigned char type, unsigned char p2) {
  void* self = SsSelfEnt();
  void* tgt = AfTarget();
  if (!self || !tgt) return false;
  const auto fnVa = VA(0x50a0f8, 5);
  if (!fnVa) return false;
  using Fn = bool(__thiscall*)(void*, unsigned char, unsigned char, void*);
  return reinterpret_cast<Fn>(fnVa)(self, type, p2, tgt);
}
void AfSuppressFaultMessages(bool flag) {
  static const int kIds[8] = {108, 123, 124, 125, 12695, 12696, 12698, 12699};
  for (int id : kIds) {
    if (flag) g_gsNoPrint.insert(id);
    else g_gsNoPrint.erase(id);
  }
}
void AfSetAutoFire(bool enabled, bool doPrint) {
  if (enabled && !AfTarget()) {
    if (doPrint) InjectLocalChatLine("Autofire needs a target", 313);
    enabled = false;
  }
  if (g_afEnabled && !enabled) {
    if (doPrint) InjectLocalChatLine("Autofire disabled", 313);
    if (!AfIsAutoAttacking()) AfSetMusicSelection(2, false);
  } else if (enabled) {
    AfDoAutoAttack(false); // Automatically disable auto-attack when enabling.
    if (doPrint) InjectLocalChatLine("Autofire enabled.", 313);
    BYTE musicDisabled = 0;
    const auto a = VA(0x61d25c, 1); // combat music disabled flag
    if (a) Read(reinterpret_cast<void*>(a), 0, musicDisabled);
    if (!musicDisabled) AfSetMusicSelection(2, true);
  }
  g_afEnabled = enabled;
}
void AfTick() {
  if (!SsCharInfo() || !SsSelfEnt()) {
    if (g_afEnabled) AfSetAutoFire(false, false); // Zeal resets on CharacterSelect/EnterZone
    return;
  }
  if (!AfTarget() || AfIsAutoAttacking()) {
    AfSetAutoFire(false, false);
    return;
  }
  if (!g_afEnabled) return;
  BYTE ready = 0;
  const auto ra = VA(0x7cd844, 1); // attack recovery timer: 1 = ready
  if (ra) Read(reinterpret_cast<void*>(ra), 0, ready);
  if (!ready) return;
  int range = 0;
  void* ci = SsCharInfo();
  void* ranged = nullptr;
  void* ammo = nullptr;
  if (ci) {
    const auto inv = static_cast<BYTE*>(ci) + 0xd7c; // GAMECHARINFO.Inventory
    Read(inv + 10 * 4, 0, ranged);                   // GAMEINVENTORY::Ranged (slot 10)
    Read(inv + 20 * 4, 0, ammo);                     // GAMEINVENTORY::Ammo (slot 20)
  }
  const BYTE rangedSkill = ranged ? IdByteAt(ranged, 0xfd) : 0;
  const int rangedRange = ranged ? IdByteAt(ranged, 0xfc) : 0;
  const int ammoRange = ammo ? IdByteAt(ammo, 0xfc) : 0;
  if (ranged && rangedSkill == 0x5) {
    range += rangedRange;
    if (ammo) range += ammoRange;
  } else if (ranged && ammo && ammoRange) {
    range += ammoRange;
  } else {
    InjectLocalChatLine("You do not have a ranged weapon", 273);
    AfSetAutoFire(false, false);
  }
  // Suppress spam messages to only a 1 Hz rate.
  static ULONGLONG lastPrintTime = GetTickCount64();
  if (GetTickCount64() - lastPrintTime < 1000) {
    AfSuppressFaultMessages(true);
  } else {
    lastPrintTime = GetTickCount64();
  }
  if (AfCanIHitTarget(static_cast<float>(range))) {
    const BYTE zero = 0;
    ZealWriteGameBytes(0x7cd844, &zero, 1);
    AfDoAttack(11, 0);
  }
  AfSuppressFaultMessages(false); // Always re-enable before exiting.
}

// ---- Zeal game_functions inventory helpers (bandolier dependencies) ----
void* BdDisplay() {
  void* d = nullptr;
  const auto a = VA(0x7f9510, sizeof(void*));
  if (a) Read(reinterpret_cast<void*>(a), 0, d);
  return d;
}
int BdItemId(void* item) { return item ? IdWordAt(item, 0xb4) : 0; }
std::string BdItemName(void* item) {
  char buf[64] = {};
  if (item) Read(item, 0, buf);
  buf[63] = 0;
  return buf;
}
bool BdWndActivated(void* wnd) { return wnd && IdByteAt(wnd, 0x134) != 0; }
void BdWndDeactivate(void* wnd) {
  if (!wnd) return;
  void* tbl = nullptr;
  if (!Read(wnd, 0, tbl) || !tbl) return;
  void* fn = nullptr;
  Read(static_cast<BYTE*>(tbl) + 0x88, 0, fn); // CXWnd vtable Deactivate slot
  if (!fn) return;
  using Fn = void(__thiscall*)(void*);
  reinterpret_cast<Fn>(fn)(wnd);
}
bool BdCanUseItem(void* ci, void* item) {
  if (!ci || !item) return false;
  const auto a = VA(0x4bb8e8, 5);
  if (!a) return false;
  using Fn = bool(__thiscall*)(void*, void*);
  return reinterpret_cast<Fn>(a)(ci, item);
}
bool BdCanItemEquipInSlot(void* ci, void* item, int slot) {
  if (!ci || !item) return false;
  const auto a = VA(0x4f0db4, 5);
  if (!a) return false;
  using Fn = bool(__cdecl*)(void*, unsigned int, unsigned int, void*);
  return reinterpret_cast<Fn>(a)(ci, IdDwordAt(item, 0xbc), static_cast<unsigned int>(slot), item);
}
bool BdCanGoInBag(void* item, void* bag) {
  if (!item || !bag) return false;
  const auto a = VA(0x4f11a3, 5);
  if (!a) return false;
  using Fn = int(__cdecl*)(void*, void*, int);
  return reinterpret_cast<Fn>(a)(item, bag, 0) != 0;
}
bool BdCanGoInSlot(void* item, int slotId, bool checkEmpty = false) {
  void* ci = SsCharInfo();
  if (!ci || !item) return false;
  if (slotId >= 1 && slotId <= 21) { // equipment slots
    if (!BdCanItemEquipInSlot(ci, item, slotId)) return false;
    void* cur = nullptr;
    Read(ci, std::size_t(0xd7c + (slotId - 1) * 4), cur);
    return BdCanUseItem(ci, item) && (!checkEmpty || !cur);
  }
  if (slotId >= 22 && slotId <= 29) { // pack slots
    void* cur = nullptr;
    Read(ci, std::size_t(0xdd0 + (slotId - 22) * 4), cur);
    return !checkEmpty || !cur;
  }
  if (slotId >= 250 && slotId <= 329) { // container slots
    const int bagSlot = (slotId - 250) / 10;
    const int bagIdx = (slotId - 250) % 10;
    void* bag = nullptr;
    Read(ci, std::size_t(0xdd0 + bagSlot * 4), bag);
    if (!bag || IdByteAt(bag, 0xb2) != 1) return false;
    if (bagIdx >= IdByteAt(bag, 0x10d)) return false;
    void* cur = nullptr;
    Read(bag, std::size_t(0xe4 + bagIdx * 4), cur);
    return BdCanGoInBag(item, bag) && (!checkEmpty || !cur);
  }
  return false;
}
bool BdIsInvSlot(int slotId) {
  return (slotId >= 1 && slotId <= 21) || (slotId >= 22 && slotId <= 29) ||
         (slotId >= 250 && slotId <= 329);
}
bool BdMoveItem(int from, int to, int printError, int combine) {
  void* mgr = nullptr;
  const auto ma = VA(0x63d6b4, sizeof(void*));
  if (ma) Read(reinterpret_cast<void*>(ma), 0, mgr);
  if (!mgr) return false;
  const auto a = VA(0x422b1c, 5);
  if (!a) return false;
  using Fn = bool(__thiscall*)(void*, int, int, int, int);
  return reinterpret_cast<Fn>(a)(mgr, from, to, printError, combine);
}
void BdHandleMaterial(void* disp, void* ci, short slot, void* newItem, void* oldItem) {
  const auto a = VA(0x4a28b0, 5);
  if (!a) return;
  using Fn = void(__thiscall*)(void*, void*, short, void*, void*);
  reinterpret_cast<Fn>(a)(disp, ci, slot, newItem, oldItem);
}
void BdDoItemSlot(void* disp, void* self, int slot) {
  const auto a = VA(0x4a9c8a, 5);
  if (!a) return;
  using Fn = void(__thiscall*)(void*, void*, int);
  reinterpret_cast<Fn>(a)(disp, self, slot);
}
void BdUpdateLight(void* ci) {
  const auto a = VA(0x4f0c7b, 5);
  if (!a) return;
  using Fn = void(__cdecl*)(void*);
  reinterpret_cast<Fn>(a)(ci);
}
void BdWavePlay(int idx) {
  void* mgr = nullptr;
  const auto ma = VA(0x63dea8, sizeof(void*));
  if (ma) Read(reinterpret_cast<void*>(ma), 0, mgr);
  if (!mgr) return;
  const auto a = VA(0x4d518b, 5);
  if (!a) return;
  using Fn = void(__thiscall*)(void*, int, int);
  reinterpret_cast<Fn>(a)(mgr, idx, 0);
}
void* BdCursorItem(void* ci) {
  void* p = nullptr;
  if (ci) Read(ci, 0xd78, p);
  return p;
}
bool BdPickupItem(int itemSlot, void* item) {
  void* self = SsSelfEnt();
  void* ci = SsCharInfo();
  void* disp = BdDisplay();
  if (!self || !ci || !disp) return false;
  if (itemSlot >= 1 && itemSlot <= 21)
    BdHandleMaterial(disp, ci, static_cast<short>(itemSlot), BdCursorItem(ci), item);
  void* cursorItem = BdCursorItem(ci);
  const int fromSlot = cursorItem ? 0 : itemSlot;
  const int toSlot = cursorItem ? itemSlot : 0;
  const bool result = BdMoveItem(fromSlot, toSlot, 1, 0);
  if (fromSlot == 0) {
    void* ca = ZealWindowPtr(0x63d640); // CursorAttachment wnd
    if (ca) BdWndDeactivate(ca);
  }
  if (result) {
    if (itemSlot == 13 || itemSlot == 14 || itemSlot == 11) BdDoItemSlot(disp, self, itemSlot);
    if (itemSlot <= 29) BdUpdateLight(ci);
    BdWavePlay(0x92);
  }
  const BYTE set = BdCursorItem(ci) ? 1 : 0; // Display.CursorItemSet (+0x40)
  SIZE_T w = 0;
  WriteProcessMemory(GetCurrentProcess(), static_cast<BYTE*>(disp) + 0x40, &set, 1, &w);
  return BdCursorItem(ci) == item;
}
const char* BdSwapThroughCursor(int firstSlot, int secondSlot) {
  void* qty = ZealWindowPtr(0x63d658); // Quantity wnd
  if (!qty || BdWndActivated(qty)) return "You are too busy to swap items!";
  void* self = SsSelfEnt();
  void* ci = SsCharInfo();
  void* actor = nullptr;
  if (self) Read(self, 0x84, actor);
  if (!self || !actor || !ci || IdWordAt(ci, 0x9e) != 0 || !MelodyIsOkToTransact() || !BdDisplay())
    return "You are too busy to swap items!";
  if (IdWordAt(actor, 0x27c) != 0xffff && !MelodyIsSingingSong())
    return "You cannot swap items when casting!";
  if (BdCursorItem(ci) || IdDwordAt(ci, 0xb94) || IdDwordAt(ci, 0xb8c) || IdDwordAt(ci, 0xb88) ||
      IdDwordAt(ci, 0xb90))
    return "You cannot swap items when holding something in the cursor!";
  void* ca = ZealWindowPtr(0x63d640);
  if (!ca || BdWndActivated(ca)) return "You cannot swap items when the cursor is busy!";
  if (!BdIsInvSlot(firstSlot) || !BdIsInvSlot(secondSlot))
    return "You can only swap between inventory slots on your character!";
  if (firstSlot == secondSlot) return "Ignoring pointless swap.";
  void* firstItem = MelodyGetItemFromSlot(firstSlot, false);
  void* secondItem = MelodyGetItemFromSlot(secondSlot, false);
  if (!firstItem && !secondItem) return "Ignoring swapping empty slots.";
  if ((firstItem && IdByteAt(firstItem, 0xb2) != 0) ||
      (secondItem && IdByteAt(secondItem, 0xb2) != 0))
    return "You can only swap common equipment (not bags or special items)!";
  if (firstItem && !BdCanGoInSlot(firstItem, secondSlot))
    return "The first item can not be moved to the second slot!";
  if (secondItem && !BdCanGoInSlot(secondItem, firstSlot))
    return "The second item can not be moved to the first slot!";
  if (firstItem && !BdPickupItem(firstSlot, firstItem)) return "Failed to pickup the first item";
  if (!BdPickupItem(secondSlot, secondItem)) return "Failed to swap the second item with the cursor";
  if (secondItem && !BdPickupItem(firstSlot, nullptr)) return "Failed to place the second item";
  return nullptr;
}
int BdFindItemInInventory(int itemId, const std::vector<int>& ignoreSlots) {
  if (itemId <= 0) return -1;
  void* ci = SsCharInfo();
  if (!ci) return -1;
  auto ignored = [&](int s) {
    return std::find(ignoreSlots.begin(), ignoreSlots.end(), s) != ignoreSlots.end();
  };
  for (int pack = 0; pack < 8; ++pack) {
    void* bag = nullptr;
    Read(ci, std::size_t(0xdd0 + pack * 4), bag);
    if (!bag) continue;
    if (BdItemId(bag) == itemId) {
      const int gid = 22 + pack;
      if (!ignored(gid)) return gid;
    }
    if (IdByteAt(bag, 0xb2) != 1) continue;
    BYTE cap = IdByteAt(bag, 0x10d);
    if (cap > 10) cap = 10;
    for (int s = 0; s < cap; ++s) {
      void* it = nullptr;
      Read(bag, std::size_t(0xe4 + s * 4), it);
      if (it && BdItemId(it) == itemId) {
        const int gid = 250 + pack * 10 + s;
        if (!ignored(gid)) return gid;
      }
    }
  }
  return -1;
}

// ---- Zeal bandolier.cpp port ----
constexpr int kBdSlots[4] = {13, 14, 11, 21}; // primary, secondary, range, ammo (global ids)
struct BdStep { int from = -1; int to = -1; };
std::vector<BdStep> g_bdSteps;
std::map<int, int> g_bdOriginalPos;
void BdPrint(const std::string& s) { InjectLocalChatLine(s.c_str(), 273); }
void BdPrintFail(const std::string& s) { InjectLocalChatLine(s.c_str(), 289); }
std::string BdIniPath() {
  std::string who = "unknown";
  if (void* ci = SsCharInfo()) {
    char buf[64] = {};
    Read(ci, 0x02, buf); // GAMECHARINFO::Name
    buf[63] = 0;
    who = buf;
  }
  auto path = SpellGameDirectory() / std::filesystem::path(who + "_bandolier.ini");
  return path.string();
}
bool BdValidName(const std::string& n) {
  if (n.empty() || n.size() > 32) {
    BdPrintFail("Invalid bandolier name");
    return false;
  }
  return true;
}
bool BdIniExists(const std::string& path, const std::string& sec) {
  char buf[16] = {};
  return GetPrivateProfileStringA(sec.c_str(), "0", "", buf, sizeof(buf), path.c_str()) > 0;
}
int BdFindEmpty(void* item, const std::vector<int>& reserved) {
  auto isRes = [&](int s) {
    return std::find(reserved.begin(), reserved.end(), s) != reserved.end();
  };
  const auto it = g_bdOriginalPos.find(BdItemId(item));
  if (it != g_bdOriginalPos.end()) {
    const int slot = it->second;
    if (!isRes(slot) && BdCanGoInSlot(item, slot, true)) return slot;
  }
  int bagSlot = 0;
  { Guard guard; bagSlot = cfg.bandolierBagSlot; }
  if (bagSlot > 0 && bagSlot <= 8) {
    const int start = 250 + 10 * (bagSlot - 1);
    for (int s = start; s < start + 10; ++s)
      if (!isRes(s) && BdCanGoInSlot(item, s, true)) return s;
  }
  for (int s = 329; s >= 250; --s)
    if (!isRes(s) && BdCanGoInSlot(item, s, true)) return s;
  for (int s = 29; s >= 22; --s)
    if (!isRes(s) && BdCanGoInSlot(item, s, true)) return s;
  return -1;
}
bool BdCheckCanSwap(void* ci) {
  void* qty = ZealWindowPtr(0x63d658);
  if (!qty || BdWndActivated(qty)) {
    BdPrintFail("You are too busy to swap items!");
    return false;
  }
  void* self = SsSelfEnt();
  void* actor = nullptr;
  if (self) Read(self, 0x84, actor);
  if (!self || !actor || !ci || IdWordAt(ci, 0x9e) != 0 || !MelodyIsOkToTransact() || !BdDisplay()) {
    BdPrintFail("You are too busy to equip bandolier set!");
    return false;
  }
  if (IdWordAt(actor, 0x27c) != 0xffff && !MelodyIsSingingSong()) {
    BdPrintFail("You cannot swap items when casting!");
    return false;
  }
  if (BdCursorItem(ci) || IdDwordAt(ci, 0xb94) || IdDwordAt(ci, 0xb8c) || IdDwordAt(ci, 0xb88) ||
      IdDwordAt(ci, 0xb90)) {
    BdPrintFail("You cannot swap items when holding something in the cursor!");
    return false;
  }
  void* ca = ZealWindowPtr(0x63d640);
  if (!ca || BdWndActivated(ca)) {
    BdPrintFail("You cannot swap items when the cursor is busy!");
    return false;
  }
  return true;
}
void BdSave(const std::string& name) {
  if (!BdValidName(name)) return;
  const auto path = BdIniPath();
  BdPrint("Saving bandolier set [" + name + "]");
  if (!SsCharInfo()) return;
  for (int i = 0; i < 4; ++i) {
    void* item = MelodyGetItemFromSlot(kBdSlots[i], false);
    WritePrivateProfileStringA(name.c_str(), std::to_string(i).c_str(),
                               std::to_string(BdItemId(item)).c_str(), path.c_str());
  }
}
void BdRemove(const std::string& name) {
  const auto path = BdIniPath();
  BdPrint("Removing bandolier set [" + name + "]");
  if (!WritePrivateProfileSectionA(name.c_str(), nullptr, path.c_str()))
    BdPrintFail("Error removing bandolier set [" + name + "]");
}
void BdLoad(const std::string& name) {
  if (!g_bdSteps.empty()) {
    BdPrint("Already swapping bandolier sets, please wait");
    return;
  }
  if (!BdValidName(name)) return;
  const auto path = BdIniPath();
  if (!BdIniExists(path, name)) {
    BdPrintFail("The bandolier set [" + name + "] does not exist");
    return;
  }
  BdPrint("Loading bandolier set [" + name + "]");
  void* ci = SsCharInfo();
  if (!ci) return;
  if (!BdCheckCanSwap(ci)) return;
  struct MovedItem { int slot; void* item; };
  std::vector<MovedItem> moved;
  void* equipped[4] = {};
  int ids[4] = {};
  for (int i = 0; i < 4; ++i) {
    equipped[i] = MelodyGetItemFromSlot(kBdSlots[i], false);
    ids[i] = (int)GetPrivateProfileIntA(name.c_str(), std::to_string(i).c_str(), 0, path.c_str());
  }
  bool emptySlot = (!ids[0] || !ids[1] || !equipped[0] || !equipped[1]);
  bool unload = emptySlot &&
                ((equipped[0] && BdItemId(equipped[0]) != ids[0]) ||
                 (equipped[1] && BdItemId(equipped[1]) != ids[1]));
  for (int i = 0; i < 4; ++i) {
    if (unload && equipped[i] && (kBdSlots[i] == 13 || kBdSlots[i] == 14)) {
      std::vector<int> reserved;
      for (const auto& m : moved) reserved.push_back(m.slot);
      const int store = BdFindEmpty(equipped[i], reserved);
      if (store == -1) {
        BdPrintFail("No empty inventory slot to unequip [" + BdItemName(equipped[i]) +
                    "], canceling set load.");
        g_bdSteps.clear();
        return;
      }
      g_bdSteps.push_back({kBdSlots[i], store});
      moved.push_back({store, equipped[i]});
      equipped[i] = nullptr;
    }
  }
  const bool bothEmpty = (kBdSlots[2] == 11 && !ids[2]) && (kBdSlots[3] == 21 && !ids[3]);
  std::vector<int> used;
  for (int i = 3; i >= 0; --i) {
    const int itemId = ids[i];
    const bool noLoadEligible = bothEmpty && (kBdSlots[i] == 11 || kBdSlots[i] == 21);
    if ((itemId == 0 && (noLoadEligible || !equipped[i])) ||
        (equipped[i] && BdItemId(equipped[i]) == itemId))
      continue;
    int loadSlot = -1;
    if (itemId > 0) {
      for (auto it = moved.begin(); it != moved.end(); ++it) {
        if (it->item && BdItemId(it->item) == itemId) {
          loadSlot = it->slot;
          moved.erase(it);
          break;
        }
      }
      for (int j = i - 1; j >= 0 && loadSlot < 0; --j) {
        if (equipped[j] && BdItemId(equipped[j]) == itemId) {
          loadSlot = kBdSlots[j];
          equipped[j] = nullptr;
        }
      }
      if (loadSlot < 0) {
        loadSlot = BdFindItemInInventory(itemId, used);
        if (loadSlot > 0) {
          g_bdOriginalPos[itemId] = loadSlot;
          used.push_back(loadSlot);
        }
      }
      if (loadSlot == -1) {
        BdPrintFail("Item with ID [" + std::to_string(itemId) +
                    "] not found in inventory for bandolier set [" + name + "], canceling set load.");
        g_bdSteps.clear();
        return;
      }
    }
    int storeSlot = -1;
    if (equipped[i]) {
      const bool canSwap = (loadSlot > 21 && BdCanGoInSlot(equipped[i], loadSlot));
      std::vector<int> reserved;
      for (const auto& m : moved) reserved.push_back(m.slot);
      storeSlot = canSwap ? loadSlot : BdFindEmpty(equipped[i], reserved);
      if (storeSlot == -1) {
        BdPrintFail("No empty inventory slot to unequip [" + BdItemName(equipped[i]) +
                    "], canceling set load.");
        g_bdSteps.clear();
        return;
      }
      moved.push_back({storeSlot, equipped[i]});
      equipped[i] = nullptr;
    }
    if (storeSlot != loadSlot && storeSlot != -1) g_bdSteps.push_back({kBdSlots[i], storeSlot});
    if (loadSlot != -1) g_bdSteps.push_back({loadSlot, kBdSlots[i]});
  }
  if (g_bdSteps.empty()) {
    BdPrint("Bandolier set [" + name + "] is already equipped");
    return;
  }
}
void BdTick() {
  static void* lastSelf = nullptr;
  void* self = SsSelfEnt();
  if (self != lastSelf) { // Zeal clears swap state on InitUI (zone)
    lastSelf = self;
    g_bdSteps.clear();
    g_bdOriginalPos.clear();
  }
  if (g_bdSteps.empty()) return;
  const BdStep step = g_bdSteps.front();
  if (const char* err = BdSwapThroughCursor(step.from, step.to)) {
    BdPrintFail(err);
    g_bdSteps.clear();
    return;
  }
  g_bdSteps.erase(g_bdSteps.begin());
  if (g_bdSteps.empty()) BdPrint("Bandolier set swap complete");
}
void BdCycleBag(int dir) {
  int v = 0;
  { Guard guard; cfg.bandolierBagSlot = (cfg.bandolierBagSlot + dir + 9) % 9; v = cfg.bandolierBagSlot; }
  Save();
  BdPrint("Preferred Bandolier bag: " + std::to_string(v) + (v ? "" : " (off)"));
}
bool BdHandleCommand(const std::vector<std::string>& args) {
  // args = tokens after /bandolier (or /band, /bd)
  if (args.size() == 1 && hud::LowerAscii(args[0]) == "list") {
    const auto path = BdIniPath();
    char buf[8192] = {};
    const DWORD n = GetPrivateProfileSectionNamesA(buf, sizeof(buf), path.c_str());
    std::vector<std::string> sets;
    if (n > 0 && n < sizeof(buf)) {
      for (DWORD i = 0; i + 1 < n;) {
        sets.emplace_back(buf + i);
        i += (DWORD)sets.back().size() + 1;
      }
    }
    BdPrint("--- bandolier sets (" + std::to_string(sets.size()) + ") ---");
    for (auto& s : sets) BdPrint(s);
    BdPrint("--- end of bandolier sets ---");
    return true;
  }
  if (args.size() == 2 && SsSelfEnt() && SsCharInfo()) {
    const std::string sub = hud::LowerAscii(args[0]);
    if (sub == "save") { BdSave(args[1]); return true; }
    if (sub == "delete" || sub == "remove") { BdRemove(args[1]); return true; }
    if (sub == "load") { BdLoad(args[1]); return true; }
    if (sub == "bag") {
      int slot = 0;
      if (ParseIntArg(args[1], slot) && slot > 0 && slot <= 8) {
        { Guard guard; cfg.bandolierBagSlot = slot; }
        Save();
        BdPrint("Preferred Bandolier bag set to pack slot " + std::to_string(slot));
      }
      return true;
    }
  }
  BdPrint("usage: /band save/load/delete <name>, /band list, /band bag <1 to 8>");
  return true;
}

// ---- Zeal npc_give.cpp port (/singleclick) ----
// Detours (all len-16 steals exclude the first relative branch):
// QtyPickupItem 0x42F65A, CEverquestMoveMoney 0x530FD3, CInvSlotMgrMoveItem 0x422B1C.
void(__fastcall* originalQtyPickupItem)(void*, int) = nullptr;
int(__fastcall* originalMoveMoney)(void*, int, int, int, int, int, int, char) = nullptr;
void(__fastcall* originalInvSlotMoveItem)(void*, int, int, int, int, int) = nullptr;
void* g_giveWaitItem = nullptr;
int g_giveBagIndex = 0;
bool GvEnabled() {
  bool v = false;
  { Guard guard; v = cfg.singleClickGive; }
  return v;
}
bool GvLogTrade() {
  bool v = false;
  { Guard guard; v = cfg.singleClickLogTrade; }
  return v;
}
bool GvShiftOrCtrl() {
  const auto a = VA(0x799738, 8); // KeyboardModifiers {Shift, Ctrl, Alt}
  if (!a) return false;
  int shift = 0, ctrl = 0;
  Read(reinterpret_cast<void*>(a), 0, shift);
  Read(reinterpret_cast<void*>(a + 4), 0, ctrl);
  return shift != 0 || ctrl != 0;
}
bool GvIsNewUi() {
  BYTE b = 0;
  const auto a = VA(0x8092d8, 1);
  if (a) Read(reinterpret_cast<void*>(a), 0, b);
  return b != 0;
}
bool GvCursorHasMoney(void* ci) {
  return ci && (IdDwordAt(ci, 0xb94) || IdDwordAt(ci, 0xb8c) || IdDwordAt(ci, 0xb88) ||
                IdDwordAt(ci, 0xb90));
}
bool GvGiveOrTradeActive() {
  void* give = ZealWindowPtr(0x63d678);
  if (give && IdByteAt(give, 0x50)) return true;
  void* trade = ZealWindowPtr(0x63d668);
  return trade && IdByteAt(trade, 0x50) != 0;
}
void* GvActiveTradeskillContainer() {
  void* mgr = nullptr;
  const auto ma = VA(0x63d6b8, sizeof(void*));
  if (ma) Read(reinterpret_cast<void*>(ma), 0, mgr);
  if (!mgr) return nullptr;
  void* world = nullptr;
  Read(mgr, 0x48, world); // ContainerMgr::pWorldItems
  if (world) {
    if (IdByteAt(world, 0x10e) && IdByteAt(world, 0x10c) >= 9) {
      for (int i = 0; i < 0x11; ++i) {
        void* wnd = nullptr;
        Read(mgr, std::size_t(4 + i * 4), wnd);
        void* info = nullptr;
        if (wnd) Read(wnd, 0x138, info);
        if (wnd && info == world) return IdByteAt(wnd, 0x50) ? wnd : nullptr;
      }
    }
    return nullptr;
  }
  if (g_giveBagIndex < 1 || g_giveBagIndex > 8) return nullptr;
  void* ci = SsCharInfo();
  if (!ci) return nullptr;
  void* itemInfo = nullptr;
  Read(ci, std::size_t(0xdd0 + (g_giveBagIndex - 1) * 4), itemInfo);
  for (int i = 0; i < 0x11; ++i) {
    void* wnd = nullptr;
    Read(mgr, std::size_t(4 + i * 4), wnd);
    if (!wnd || !IdByteAt(wnd, 0x50)) continue;
    void* info = nullptr;
    Read(wnd, 0x138, info);
    if (info && info == itemInfo && IdByteAt(info, 0x10e) && IdByteAt(info, 0x10c) >= 9) return wnd;
  }
  return nullptr;
}
bool GvGateOpen() {
  return GvEnabled() && GvIsNewUi() && GvShiftOrCtrl() &&
         (GvGiveOrTradeActive() || GvActiveTradeskillContainer() != nullptr);
}
void GvHandleItemInCursor() {
  g_giveWaitItem = nullptr;
  void* ci = SsCharInfo();
  if (!ci || !BdCursorItem(ci) || GvCursorHasMoney(ci)) return;
  if (!GvGateOpen()) return;
  g_giveWaitItem = BdCursorItem(ci);
}
void GvHandleItemPickup(int fromSlot) {
  g_giveWaitItem = nullptr;
  if (fromSlot == 0) return;
  void* ci = SsCharInfo();
  if (!ci || BdCursorItem(ci) || GvCursorHasMoney(ci)) return;
  if (!GvGateOpen()) return;
  if (fromSlot >= 22 && fromSlot <= 29) {
    Read(ci, std::size_t(0xdd0 + (fromSlot - 22) * 4), g_giveWaitItem);
    return;
  }
  if (fromSlot >= 250 && fromSlot < 330) {
    const int bagIndex = (fromSlot - 250) / 10;
    const int bagSlot = (fromSlot - 250) % 10;
    void* bag = nullptr;
    Read(ci, std::size_t(0xdd0 + bagIndex * 4), bag);
    if (!bag || IdByteAt(bag, 0xb2) != 1 || bagSlot >= IdByteAt(bag, 0x10d)) return;
    Read(bag, std::size_t(0xe4 + bagSlot * 4), g_giveWaitItem);
  }
}
bool CdOriginalCallable(const void* p, const char* what) {
  // Rare-path detour originals: a trampoline page that lost its execute
  // mapping faulted the whole process at first instruction fetch
  // (2026-12-24 MoveMoney crash, fault at trampoline base 0x02161000).
  // Validate before calling through; log and skip degradation instead.
  bool ok = false;
  if (p) {
    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(p, &mbi, sizeof(mbi)) && mbi.State == MEM_COMMIT &&
        (mbi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)))
      ok = true;
    else {
      std::ofstream f((SpellGameDirectory() / L"gusto-diaglog.txt"), std::ios::app);
      if (f) f << "CdOriginalCallable FAIL " << what << " p=" << p << " state=" << mbi.State
               << " protect=0x" << std::hex << mbi.Protect << std::dec << "\n";
    }
  } else {
    std::ofstream f((SpellGameDirectory() / L"gusto-diaglog.txt"), std::ios::app);
    if (f) f << "CdOriginalCallable NULL " << what << "\n";
  }
  return ok;
}
void __fastcall GvQtyPickupItemHook(void* qtyWnd, int unused) {
  void* ci = SsCharInfo();
  const bool emptyCursor = ci && !BdCursorItem(ci);
  if (CdOriginalCallable(reinterpret_cast<const void*>(originalQtyPickupItem), "QtyPickup"))
    originalQtyPickupItem(qtyWnd, unused);
  if (ci && emptyCursor && BdCursorItem(ci)) GvHandleItemInCursor();
}
void __fastcall GvMoveItemHook(void* mgr, int unused, int fromSlot, int toSlot, int printError, int unknown) {
  if (fromSlot == 0 && toSlot >= 3000 && toSlot < 3008 && GvLogTrade()) {
    void* ci = SsCharInfo();
    void* item = ci ? BdCursorItem(ci) : nullptr;
    if (item) InjectLocalChatLine(("Adding " + BdItemName(item) + " to trade window").c_str(), 273);
  }
  g_giveWaitItem = nullptr; // ClearItem
  if (fromSlot != 0 && toSlot == 0 && printError == 1 && unknown == 1) GvHandleItemPickup(fromSlot);
  if (originalInvSlotMoveItem) originalInvSlotMoveItem(mgr, unused, fromSlot, toSlot, printError, unknown);
}
int __fastcall GvMoveMoneyHook(void* game, int unused, int src, int dest, int srcType, int dstType, int amount,
                               char doCheck) {
  const int result = CdOriginalCallable(reinterpret_cast<const void*>(originalMoveMoney), "MoveMoney")
                         ? originalMoveMoney(game, unused, src, dest, srcType, dstType, amount, doCheck)
                         : 0;
  if (result && src == 0 && dest == 3 && amount != 0 && GvLogTrade()) {
    if (srcType >= 0 && srcType <= 3) {
      const char* what = srcType == 0 ? "pp" : srcType == 1 ? "gp" : srcType == 2 ? "sp" : "cp";
      InjectLocalChatLine(("Adding " + std::to_string(amount) + " " + what + " to trade window").c_str(), 273);
    }
    void* tw = ZealWindowPtr(0x63d668);
    if (tw)
      InjectLocalChatLine(("Your total added money is: " + std::to_string(IdIntAt(tw, 0x1c0)) +
                           " PP, " + std::to_string(IdIntAt(tw, 0x1c4)) + " GP, " +
                           std::to_string(IdIntAt(tw, 0x1c8)) + " SP, " + std::to_string(IdIntAt(tw, 0x1cc)) +
                           " CP").c_str(),
                          273);
  }
  return result;
}
bool GvIsProtectedFromSelling(void* item) {
  bool on = false;
  { Guard guard; on = cfg.protectEnabled; }
  if (!on || !item) return false;
  if (LootIsProtectedId(BdItemId(item))) return true;
  return LootContainerNonEmpty(item);
}
void GvTick() {
  if (!SsCharInfo()) { // Zeal resets on CharacterSelect
    g_giveWaitItem = nullptr;
    g_giveBagIndex = 0;
    return;
  }
  if (!g_giveWaitItem) return;
  void* target = g_giveWaitItem;
  g_giveWaitItem = nullptr; // single attempt
  void* ci = SsCharInfo();
  if (!ci || BdCursorItem(ci) != target || IdByteAt(target, 0xb2) != 0 || IdByteAt(target, 0xb0) == 0 ||
      !InGame())
    return;
  if (GvIsProtectedFromSelling(target)) {
    InjectLocalChatLine("Zeal disabled the single click move to trade or craft", 273);
    return;
  }
  if (GvGiveOrTradeActive()) {
    void* tradeTarget = nullptr;
    const auto ta = VA(0x7f94c8, sizeof(void*));
    if (ta) Read(reinterpret_cast<void*>(ta), 0, tradeTarget);
    void* tradeWnd = ZealWindowPtr(0x63d668);
    if (!tradeTarget || !tradeWnd) return;
    BYTE ttype = 255;
    Read(tradeTarget, 0xa8, ttype);
    if (ttype != 1) return; // NPC only (player trade disabled in Zeal pending client-path work)
    void* giveWnd = ZealWindowPtr(0x63d678);
    if (!giveWnd || !IdByteAt(giveWnd, 0x50)) return;
    for (int i = 0; i < 4; ++i) {
      void* gi = nullptr;
      Read(tradeWnd, std::size_t(0x1d0 + i * 4), gi);
      if (!gi) {
        BdMoveItem(0, i + 0xbb8, 0, 1);
        break;
      }
    }
    return;
  }
  void* wnd = GvActiveTradeskillContainer();
  if (!wnd) return;
  void* info = nullptr;
  Read(wnd, 0x138, info);
  if (!info) return;
  if (IdByteAt(info, 0x10f) < IdByteAt(target, 0xb1)) return; // SizeCapacity < item Size
  const int numSlots = IdByteAt(info, 0x10d);
  for (int i = 0; i < numSlots && i < 10; ++i) {
    void* inv = nullptr;
    Read(wnd, std::size_t(0x13c + i * 4), inv);
    if (!inv) continue;
    void* slot = nullptr;
    Read(inv, 0x118, slot);
    void* slotItem = nullptr;
    if (slot) Read(slot, 0x10, slotItem);
    if (slot && !slotItem) {
      BdMoveItem(0, (int)IdDwordAt(inv, 0x100), 0, 1);
      break;
    }
  }
}
void GvToggleGive() {
  bool now = false;
  { Guard guard; cfg.singleClickGive = !cfg.singleClickGive; now = cfg.singleClickGive; }
  Save();
  InjectLocalChatLine(now ? "Single click give: ON" : "Single click give: OFF", 273);
}
void GvToggleLogTrade() {
  { Guard guard; cfg.singleClickLogTrade = !cfg.singleClickLogTrade; }
  Save();
}
bool GvHandleCommand(const std::vector<std::string>& args) {
  // args = tokens after /singleclick
  if (args.empty()) {
    GvToggleGive();
    return true;
  }
  if (args.size() == 2 && hud::LowerAscii(args[0]) == "bag") {
    int value = 0;
    if (ParseIntArg(args[1], value)) {
      g_giveBagIndex = value;
      InjectLocalChatLine(("Single click bag index set to " + std::to_string(value)).c_str(), 273);
    }
    return true;
  }
  InjectLocalChatLine("Usage: /singleclick to toggle, /singleclick bag # (1-8, 0 disables)", 273);
  return true;
}

// ---- Zeal equip_item.cpp port (right-click equip + clicky activation) ----
// Detour: CInvSlot_HandleRButtonUp at 0x422804, len-12 steal excludes the
// rel32 jne at +12.
void(__fastcall* originalInvSlotRButtonUp)(void*, int, int, int) = nullptr;
bool EqRightClickToEquip() {
  bool v = false;
  { Guard guard; v = cfg.rightClickEquip; }
  return v;
}
bool EqClickFromInventory() {
  bool v = false;
  { Guard guard; v = cfg.clickFromInventory; }
  return v;
}
bool EqUseAltForClicky() {
  bool v = false;
  { Guard guard; v = cfg.useAltForClicky; }
  return v;
}
void* EqFindInvSlot(int slotId) {
  void* mgr = nullptr;
  const auto ma = VA(0x63d6b4, sizeof(void*)); // Windows->InvSlotMgr
  if (ma) Read(reinterpret_cast<void*>(ma), 0, mgr);
  if (!mgr) return nullptr;
  const auto a = VA(0x423010, 5);
  if (!a) return nullptr;
  using Fn = void*(__thiscall*)(void*, int);
  return reinterpret_cast<Fn>(a)(mgr, slotId);
}
void* EqGetInventorySlot(int invSlotId) {
  if (invSlotId < 1 || invSlotId > 22) return nullptr;
  void* slot = EqFindInvSlot(invSlotId);
  if (!slot) return nullptr;
  void* wnd = nullptr;
  Read(slot, 4, wnd);
  if (!wnd || (int)IdDwordAt(wnd, 0x100) != invSlotId) return nullptr; // InvSlotWnd::SlotID
  return slot;
}
void EqSlotLButtonUp(void* slot) {
  if (!slot) return;
  void* wnd = nullptr;
  Read(slot, 4, wnd);
  const BYTE flag = wnd ? IdByteAt(wnd, 0x115) : 0; // InvSlotWnd::Unknown0015
  const auto a = VA(0x421e48, 5);
  if (!a) return;
  using Fn = int(__thiscall*)(void*, int, int, BYTE);
  reinterpret_cast<Fn>(a)(slot, 0, 0, flag);
}
bool EqHandleRightClickActivation(void* invSlot) {
  if (!invSlot) return false;
  void* item = nullptr;
  Read(invSlot, 0x10, item); // InvSlot::Item
  void* wnd = nullptr;
  Read(invSlot, 4, wnd);
  if (!item || !wnd) return false;
  const int slotId = (int)IdDwordAt(wnd, 0x100);
  const bool isEquipped = (slotId >= 1 && slotId <= 21);
  const bool isPack = (slotId >= 22 && slotId <= 29);
  const bool isBagged = (slotId >= 250 && slotId <= 329);
  if (!isEquipped && !isPack && !isBagged) return false;
  if (!MelodyIsValidItemToUse(item, isEquipped, true)) return false;
  void* ci = SsCharInfo();
  if (ci && IdByteAt(ci, 0x8c) == 8 && MelodyQueueUseItem(slotId)) return true; // Bard melody queue
  MelodyUseItemNow(slotId, false, nullptr);
  return true;
}
bool EqHandleRButtonUp(void* invSlot) {
  void* mgr = IdWndManager();
  if (!mgr) return false;
  const BYTE alt = IdByteAt(mgr, 0x57);
  const BYTE shift = IdByteAt(mgr, 0x55);
  const BYTE ctrl = IdByteAt(mgr, 0x56);
  const bool clickyModifier = !shift && !ctrl && ((alt != 0) == EqUseAltForClicky());
  if (clickyModifier && EqClickFromInventory()) return EqHandleRightClickActivation(invSlot);
  if (!EqRightClickToEquip()) return false;
  void* srcWnd = nullptr;
  if (invSlot) Read(invSlot, 4, srcWnd);
  if (!srcWnd) return false;
  const int srcSlotId = (int)IdDwordAt(srcWnd, 0x100);
  if (srcSlotId < 250 || srcSlotId > 329) return false; // must be in an inventory bag
  const int srcContainerI = (srcSlotId - 250) / 10;
  if (srcContainerI < 0 || srcContainerI >= 8) return false;
  void* ci = SsCharInfo();
  if (!ci || BdCursorItem(ci) || IdDwordAt(ci, 0xb94) || IdDwordAt(ci, 0xb8c) ||
      IdDwordAt(ci, 0xb88) || IdDwordAt(ci, 0xb90))
    return false;
  void* srcContainer = nullptr;
  Read(ci, std::size_t(0xdd0 + srcContainerI * 4), srcContainer);
  if (!srcContainer || IdByteAt(srcContainer, 0xb2) != 1) return false;
  void* srcItem = nullptr;
  Read(invSlot, 0x10, srcItem);
  if (!srcItem || IdByteAt(srcItem, 0xb2) != 0) return false;
  if (!BdCanUseItem(ci, srcItem)) return false;
  static const int kEquipPriority[21] = {12, 13, 10, 16, 17, 1, 6, 11, 18, 5, 7,
                                         4,  2,  19, 8,  9,  0, 3, 14, 15, 20};
  struct DstSlot { int slot; int id; };
  std::vector<DstSlot> dst;
  const int srcId = BdItemId(srcItem);
  for (int idx : kEquipPriority) {
    void* cur = nullptr;
    Read(ci, std::size_t(0xd7c + idx * 4), cur);
    if (!cur && BdCanItemEquipInSlot(ci, srcItem, idx + 1)) dst.push_back({idx + 1, 0});
  }
  if (dst.empty()) {
    for (int idx : kEquipPriority) {
      void* cur = nullptr;
      Read(ci, std::size_t(0xd7c + idx * 4), cur);
      if (!cur || !BdCanItemEquipInSlot(ci, srcItem, idx + 1)) continue;
      if (IdByteAt(cur, 0xb2) != 0) continue;
      const int curId = BdItemId(cur);
      if (curId == srcId) {
        if (IdByteAt(srcItem, 0x114)) { // IsStackable
          if (IdByteAt(cur, 0x116) >= 20) continue;
        } else if (IdByteAt(srcItem, 0x116) == IdByteAt(cur, 0x116)) {
          continue;
        }
      } else if (IdByteAt(srcContainer, 0x10f) < IdByteAt(cur, 0xb1)) {
        continue; // swapped-out item would not fit back in the bag
      }
      dst.push_back({idx + 1, curId});
    }
    if (dst.empty()) return false;
  }
  int sel = (shift ? 1 : 0) + (ctrl ? 2 : 0);
  if (sel >= (int)dst.size()) sel = (int)dst.size() - 1;
  const int dstSlotId = dst[sel].slot;
  const int dstItemId = dst[sel].id;
  void* dstSlot = EqGetInventorySlot(dstSlotId);
  if (!dstSlot) return false;
  auto setKey = [&](std::size_t off, BYTE v) {
    SIZE_T w = 0;
    WriteProcessMemory(GetCurrentProcess(), static_cast<BYTE*>(mgr) + off, &v, 1, &w);
  };
  setKey(0x55, 1); // force Shift (pick up stacks), clear Ctrl/Alt
  setKey(0x56, 0);
  setKey(0x57, 0);
  EqSlotLButtonUp(invSlot); // pickup bagged item onto cursor
  if (BdCursorItem(ci) == srcItem) {
    EqSlotLButtonUp(dstSlot); // equip (swap out destination item if any)
    if (dstItemId && BdCursorItem(ci) && BdItemId(BdCursorItem(ci)) == dstItemId)
      EqSlotLButtonUp(invSlot); // put swapped-out item into the emptied bag slot
  }
  setKey(0x55, shift);
  setKey(0x56, ctrl);
  setKey(0x57, alt);
  return true;
}
void __fastcall EqRButtonUpHook(void* invSlot, int unused, int x, int y) {
  if (EqHandleRButtonUp(invSlot)) return;
  if (originalInvSlotRButtonUp) originalInvSlotRButtonUp(invSlot, unused, x, y);
}

// ---- Zeal ui_group.cpp port (group sort/swap + window class colors) ----
// GroupInfo direct object at 0x7912B0: Names[i] char[64] at +5+i*64,
// EntityList[i] ptr at +0x148+i*4 (GAME_NUM_GROUP_MEMBERS = 5).
void(__fastcall* originalRaidSetClassColor)(void*, int, int, DWORD) = nullptr;
DWORD g_grpDefaultColors[5] = {0xfff0f0f0u, 0xfff0f0f0u, 0xfff0f0f0u, 0xfff0f0f0u, 0xfff0f0f0u};
bool GrpAddGroupColors() {
  bool v = false;
  { Guard guard; v = cfg.addGroupColors; }
  return v;
}
void* GrpGroupInfo() {
  const auto a = VA(0x7912b0, 1);
  return a ? reinterpret_cast<void*>(a) : nullptr;
}
DWORD GrpRaidClassColor(BYTE classId) {
  const DWORD kDefaultWhite = 0xffffffffu;
  void* raid = ZealWindowPtr(0x63d618); // Windows->Raid
  if (!raid || !IdDwordAt(raid, 0x104)) return kDefaultWhite; // SidlPiece
  static const int kLut[16] = {0, 13, 2, 8, 9, 11, 3, 6, 0, 10, 12, 7, 14, 5, 4, 1};
  if (classId < 1 || classId > 15) return kDefaultWhite;
  return IdDwordAt(raid, std::size_t(0x170 + kLut[classId] * 4)); // RaidWnd::ClassColors
}
bool GrpUpdateWindowColors(bool useRaidColors, bool storeDefaults = false) {
  void* groupWnd = ZealWindowPtr(0x63d608); // Windows->Group
  void* gi = GrpGroupInfo();
  if (!groupWnd || !gi) return !GvIsNewUi(); // old UI: nothing to do (success)
  for (int i = 0; i < 5; ++i) {
    void* gauge = SsGetChildItem(groupWnd, "Gauge" + std::to_string(i + 1));
    if (!gauge) return false;
    if (storeDefaults) g_grpDefaultColors[i] = IdDwordAt(gauge, 0x68); // CXWnd::TextColor
    DWORD textColor = g_grpDefaultColors[i];
    if (useRaidColors) {
      char first = 0;
      Read(static_cast<BYTE*>(gi) + 5 + i * 64, 0, first);
      if (first && InGame()) {
        void* member = nullptr;
        Read(gi, std::size_t(0x148 + i * 4), member);
        if (member) textColor = GrpRaidClassColor(IdByteAt(member, 0xa9)); // Entity::Class
      }
    }
    SsWriteMemAt(static_cast<BYTE*>(gauge) + 0x68, &textColor, 4);
  }
  return true;
}
void GrpHandleColors(bool logError) {
  const bool on = GrpAddGroupColors();
  const bool ok = GrpUpdateWindowColors(on);
  if (!ok && logError && on)
    InjectLocalChatLine("Error: Failed to update group window colors", 273);
}
void HudGroupPacket(unsigned opcode) {
  // Zeal ui_group WorldMessagePost callback (non-consuming).
  if (opcode == 0x2026 || opcode == 0x4036) GrpHandleColors(false); // GroupUpdate, PlayerProfile
  if (opcode == 0x415f && GrpAddGroupColors()) GrpHandleColors(false); // ZoneSpawns
}
void __fastcall GrpSetClassColorHook(void* raidWnd, int unused, int index, DWORD argb) {
  if (originalRaidSetClassColor) originalRaidSetClassColor(raidWnd, unused, index, argb);
  if (GrpAddGroupColors()) GrpUpdateWindowColors(true);
}
std::string GrpReadName(void* gi, int i) {
  char buf[65] = {};
  Read(static_cast<BYTE*>(gi) + 5 + i * 64, 0, buf);
  buf[64] = 0;
  return buf;
}
void GrpSwap(int i1, int i2) {
  void* gi = GrpGroupInfo();
  if (!gi) return;
  if (i1 < 5 && i2 < 5 && i1 >= 0 && i2 >= 0) {
    const std::string n1 = GrpReadName(gi, i1);
    const std::string n2 = GrpReadName(gi, i2);
    void* e1 = nullptr;
    void* e2 = nullptr;
    Read(gi, std::size_t(0x148 + i1 * 4), e1);
    Read(gi, std::size_t(0x148 + i2 * 4), e2);
    SsWriteMemAt(static_cast<BYTE*>(gi) + 5 + i1 * 64, n2.c_str(), n2.size() + 1);
    SsWriteMemAt(static_cast<BYTE*>(gi) + 5 + i2 * 64, n1.c_str(), n1.size() + 1);
    SsWriteMemAt(static_cast<BYTE*>(gi) + 0x148 + i1 * 4, &e2, 4);
    SsWriteMemAt(static_cast<BYTE*>(gi) + 0x148 + i2 * 4, &e1, 4);
  } else {
    InjectLocalChatLine(("Error moving group members: " + std::to_string(i1) + " to " +
                         std::to_string(i2)).c_str(),
                        273);
  }
  GrpHandleColors(true);
}
void GrpSort() {
  void* gi = GrpGroupInfo();
  if (!gi) return;
  struct Member { std::string name; void* ent; };
  std::vector<Member> v;
  for (int i = 0; i < 5; ++i) {
    void* e = nullptr;
    Read(gi, std::size_t(0x148 + i * 4), e);
    v.push_back({GrpReadName(gi, i), e});
  }
  std::sort(v.begin(), v.end(), [](const Member& a, const Member& b) {
    if (a.name.empty() && !b.name.empty()) return false;
    if (!a.name.empty() && b.name.empty()) return true;
    std::string la = hud::LowerAscii(a.name);
    std::string lb = hud::LowerAscii(b.name);
    return la < lb;
  });
  const BYTE zeros[320] = {};
  SsWriteMemAt(static_cast<BYTE*>(gi) + 0x148, zeros, 20); // EntityList[5]
  SsWriteMemAt(static_cast<BYTE*>(gi) + 5, zeros, 320);    // Names[5][64]
  for (int i = 0; i < 5; ++i) {
    SsWriteMemAt(static_cast<BYTE*>(gi) + 5 + i * 64, v[i].name.c_str(), v[i].name.size());
    SsWriteMemAt(static_cast<BYTE*>(gi) + 0x148 + i * 4, &v[i].ent, 4);
  }
  GrpHandleColors(true);
}
void GrpTick() {
  static void* lastSelf = nullptr;
  void* self = SsSelfEnt();
  if (self != lastSelf) { // Zeal InitUI: cache default gauge colors
    lastSelf = self;
    if (self) GrpUpdateWindowColors(GrpAddGroupColors(), true);
  }
}
bool GrpHandleCommand(const std::vector<std::string>& args) {
  // args = tokens after /sortgroup (or /sg)
  int i1 = 0, i2 = 0;
  if (args.size() >= 2 && ParseIntArg(args[0], i1) && ParseIntArg(args[1], i2) && i1 > 0 && i1 <= 6 &&
      i2 > 0 && i2 <= 6)
    GrpSwap(i1 - 1, i2 - 1);
  else
    GrpSort();
  return true;
}

// ---- Zeal ui_bank.cpp port (bank window money display fix) ----
// Zeal hooks the ChangeButton's LButtonDown via a custom vtable clone
// and calls change() once per click; Gusto patches the shared
// CButtonWnd vtable slot scoped to that button (see BkTick below).
void BkSetMoney(void* wnd, int which, int amount) {
  if (!wnd) return;
  const auto a = VA(0x404aec, 5);
  if (!a) return;
  using Fn = void(__thiscall*)(void*, int, int);
  reinterpret_cast<Fn>(a)(wnd, which, amount);
}
void BkSetInvMoney(void* wnd, int which, int amount) {
  if (!wnd) return;
  const auto a = VA(0x421876, 5);
  if (!a) return;
  using Fn = void(__thiscall*)(void*, int, int);
  reinterpret_cast<Fn>(a)(wnd, which, amount);
}
void BkChange() {
  void* bank = ZealWindowPtr(0x63d654); // Windows->Bank
  void* ci = SsCharInfo();
  if (!bank || !ci || !IdByteAt(bank, 0x50)) return;
  const int bankGold = (int)IdDwordAt(ci, 0xb7c);
  const int bankSilver = (int)IdDwordAt(ci, 0xb80);
  const int bankCopper = (int)IdDwordAt(ci, 0xb84);
  if (bankGold > 0) {
    BkSetMoney(bank, 1, bankGold);
    BkSetMoney(bank, 2, -1);
  }
  if (bankSilver > 0) {
    BkSetMoney(bank, 2, bankSilver);
    BkSetMoney(bank, 3, -1);
  }
  if (bankCopper > 0) {
    BkSetMoney(bank, 3, bankCopper);
    BkSetMoney(bank, 0, -1);
    BkSetMoney(bank, 1, -1);
    BkSetMoney(bank, 2, -1);
    BkSetMoney(bank, 3, -1);
  }
  void* inv = ZealWindowPtr(0x63d650); // Windows->Inventory
  const int gold = (int)IdDwordAt(ci, 0xb6c);
  const int silver = (int)IdDwordAt(ci, 0xb70);
  const int copper = (int)IdDwordAt(ci, 0xb74);
  if (gold > 0) {
    BkSetInvMoney(inv, 1, gold);
    BkSetInvMoney(inv, 2, -1);
  }
  if (silver > 0) {
    BkSetInvMoney(inv, 2, silver);
    BkSetInvMoney(inv, 3, -1);
  }
  if (copper > 0) {
    BkSetInvMoney(inv, 3, copper);
    BkSetInvMoney(inv, 0, -1);
    BkSetInvMoney(inv, 1, -1);
    BkSetInvMoney(inv, 2, -1);
    BkSetInvMoney(inv, 3, -1);
  }
}
// 0x404aec is CBankWnd::OnMoneyButton: with a positive amount it calls
// CEverquestMoveMoney (a real transfer), with -1 it opens the quantity
// popup. Zeal calls BkChange() exactly once per ChangeButton click.
// The previous Gusto polling port called it whenever the money tuple
// changed -- but each call itself moves money, so the tuple kept
// changing and the poller re-fired forever: the character endlessly
// deposited/withdrew at the banker until the server kicked the client
// for the packet flood (2026-12-24 00:13 disconnect). Fire only from
// the ChangeButton click, like Zeal: shared CButtonWnd vtable slot
// +0x34 (HandleLButtonDown) scoped to the bank's ChangeButton child.
using BkDownFn = int(__fastcall*)(void*, int, int, int, unsigned int);
BkDownFn g_bkOrigDown = nullptr;
BkDownFn g_bkOrigDownExtra = nullptr;
void* g_bkExtraVtable = nullptr;
void* g_bkChangeButton = nullptr;
bool BkIsChangeButton(void* wnd) {
  if (!wnd) return false;
  if (wnd == g_bkChangeButton) return true;
  void* bank = ZealWindowPtr(0x63d654); // Windows->Bank
  if (!bank) return false;
  for (void* parent = SsReadPtrAt(wnd, 0x1c); parent; parent = SsReadPtrAt(parent, 0x1c)) {
    if (parent == bank) return SsGetChildItem(bank, "ChangeButton") == wnd;
  }
  return false;
}
int __fastcall BkChangeButtonDownHook(void* pWnd, int unused, int x, int y, unsigned int flag) {
  BkDownFn orig = g_bkOrigDown;
  if (pWnd && SsReadPtrAt(pWnd, 0) == g_bkExtraVtable) orig = g_bkOrigDownExtra;
  const int rval = orig ? orig(pWnd, unused, x, y, flag) : 0;
  if (BkIsChangeButton(pWnd)) BkChange();
  return rval;
}
void BkPatchButtonVtable(void* vtbl, BkDownFn* origSlot) {
  if (!vtbl || !origSlot) return;
  void* cur = SsReadPtrAt(vtbl, 0x34);
  if (cur == reinterpret_cast<void*>(&BkChangeButtonDownHook)) return;
  *origSlot = reinterpret_cast<BkDownFn>(cur);
  SsWriteVTableSlot(vtbl, 0x34, reinterpret_cast<void*>(&BkChangeButtonDownHook));
}
void BkInstallChangeButtonHook() {
  const auto va = VA(0x5eaf00, 0x38); // CButtonWnd default vtable (Zeal ui_bank)
  if (!va) return;
  void* vtbl = reinterpret_cast<void*>(va);
  if (SsReadPtrAt(vtbl, 0x34) == reinterpret_cast<void*>(&BkChangeButtonDownHook)) return;
  BkPatchButtonVtable(vtbl, &g_bkOrigDown);
}
void BkTick() {
  // Cache the ChangeButton instance (skin/zone can recreate it) and
  // patch its vtable too if it is not the shared CButtonWnd one.
  static ULONGLONG lastCheck = 0;
  void* bank = ZealWindowPtr(0x63d654); // Windows->Bank
  if (!bank) return;
  const ULONGLONG now = GetTickCount64();
  if (now - lastCheck < 500) return;
  lastCheck = now;
  void* btn = SsGetChildItem(bank, "ChangeButton");
  if (!btn) return;
  g_bkChangeButton = btn;
  void* vtbl = SsReadPtrAt(btn, 0);
  const auto va = VA(0x5eaf00, 0x38);
  if (vtbl && va && vtbl != reinterpret_cast<void*>(va) && vtbl != g_bkExtraVtable) {
    BkPatchButtonVtable(vtbl, &g_bkOrigDownExtra);
    g_bkExtraVtable = vtbl;
  }
}

// ---- Zeal ui_hotbutton.cpp port (/timer visual press hold) ----
// Detours: DoHotButton 0x4209BD (len-13 steal), SetCheck 0x595790 (len-12).
void(__fastcall* originalDoHotButton)(void*, int, int, int) = nullptr;
void(__fastcall* originalSetCheck)(void*, int, int) = nullptr;
struct HbState {
  void* wnd = nullptr;
  ULONGLONG start = 0;
  int duration = 0;
  bool active() const { return GetTickCount64() < start + (ULONGLONG)duration; }
  void set(int ms) {
    duration = ms;
    start = GetTickCount64();
  }
  void tick() {
    if (!wnd) return;
    const BYTE v = active() ? 1 : 0; // CXWnd::Checked (+0x108)
    SsWriteMemAt(static_cast<BYTE*>(wnd) + 0x108, &v, 1);
  }
};
std::map<int, void*> g_hbButtons;
std::map<int, std::map<int, HbState>> g_hbStates;
int g_hbLastButton = 0;
int g_hbLastPage = 0;
bool g_hbInitialized = false;
int HbGetPage() {
  int p = 0;
  const auto a = VA(0x7f69f6, 4);
  if (a) Read(reinterpret_cast<void*>(a), 0, p);
  return p;
}
void HbEnsureInit() {
  if (g_hbInitialized) return;
  void* hb = ZealWindowPtr(0x63d628); // Windows->HotButton
  if (!hb) return;
  g_hbButtons.clear();
  g_hbStates.clear();
  for (int i = 0; i < 10; ++i) {
    void* btn = SsGetChildItem(hb, "HB_Button" + std::to_string(i + 1));
    if (btn) g_hbButtons[i] = btn;
  }
  for (int page = 0; page < 10; ++page)
    for (int slot = 0; slot < 10; ++slot) {
      HbState st;
      const auto it = g_hbButtons.find(slot);
      if (it != g_hbButtons.end()) st.wnd = it->second;
      g_hbStates[page][slot] = st;
    }
  g_hbInitialized = true;
}
bool HbIsBtnActive(void* btn) {
  const int page = HbGetPage();
  const auto pit = g_hbStates.find(page);
  if (pit == g_hbStates.end()) return false;
  for (const auto& kv : pit->second)
    if (kv.second.wnd == btn) return kv.second.active();
  return false;
}
void __fastcall HbDoHotButtonHook(void* wnd, int unused, int p1, int p2) {
  g_hbLastButton = p1;
  g_hbLastPage = HbGetPage();
  if (originalDoHotButton) originalDoHotButton(wnd, unused, p1, p2);
}
void __fastcall HbSetCheckHook(void* wnd, int unused, int checked) {
  if (HbIsBtnActive(wnd)) return;
  if (originalSetCheck) originalSetCheck(wnd, unused, checked);
}
void HbTick() {
  static void* lastSelf = nullptr;
  void* self = SsSelfEnt();
  if (self != lastSelf) { // Zeal CleanUI on zone
    lastSelf = self;
    g_hbButtons.clear();
    g_hbStates.clear();
    g_hbInitialized = false;
    g_hbLastButton = 0;
    g_hbLastPage = 0;
  }
  if (!InGame()) return;
  HbEnsureInit();
  if (g_hbStates.empty()) return;
  const auto pit = g_hbStates.find(HbGetPage());
  if (pit == g_hbStates.end()) return;
  for (auto& kv : pit->second)
    if (kv.second.active()) kv.second.tick();
}
bool HbHandleTimerCommand(const std::vector<std::string>& args) {
  // args = tokens after /timer; duration in deciseconds (10 = 1 second)
  if (!args.empty()) {
    int dur = 10;
    ParseIntArg(args[0], dur);
    HbEnsureInit();
    g_hbStates[g_hbLastPage][g_hbLastButton].set(dur * 100);
  } else {
    InjectLocalChatLine("an argument is required for duration", 273);
  }
  return true;
}

// ---- Zeal ui_hide_fake_slots.cpp port (hide empty bag slots) ----
// Zeal patches the shared InvSlotWnd vtable HandleLButtonUp slot; Gusto's
// mouseover/alt-click hook already owns that slot, so the pack-slot click
// trigger is invoked from IdInvSlotLButtonUpHook instead (same chaining:
// original runs first, then the delayed visibility check is scheduled).
int g_hfsCachedPackIds[8] = {};
ULONGLONG g_hfsPendingTick = 0;
bool HfsEnabled() {
  bool v = false;
  { Guard guard; v = cfg.hideFakeSlots; }
  return v;
}
void HfsShowWnd(void* wnd, bool show) {
  if (!wnd) return;
  const auto a = VA(0x572310, 5); // SidlWnd::show(int, bool)
  if (!a) return;
  using Fn = void(__thiscall*)(void*, int, bool);
  reinterpret_cast<Fn>(a)(wnd, show ? 1 : 0, false);
}
void HfsUpdateVisibility() {
  void* mgr = nullptr;
  const auto ma = VA(0x63d6b4, sizeof(void*)); // Windows->InvSlotMgr
  if (ma) Read(reinterpret_cast<void*>(ma), 0, mgr);
  void* ci = SsCharInfo();
  if (!mgr || !ci) return;
  const bool enabled = HfsEnabled();
  for (int i = 0; i < 450; ++i) { // CInvSlotMgr::InvSlots[450]
    void* slot = nullptr;
    Read(mgr, std::size_t(4 + i * 4), slot);
    if (!slot) continue;
    void* wnd = nullptr;
    Read(slot, 4, wnd);
    if (!wnd) continue;
    const int slotId = (int)IdDwordAt(wnd, 0x100); // InvSlotWnd::SlotID
    if (slotId < 250 || slotId > 329) continue;
    const int bagSlot = (slotId - 250) / 10;
    const int bagIdx = (slotId - 250) % 10;
    void* bag = nullptr;
    Read(ci, std::size_t(0xdd0 + bagSlot * 4), bag);
    const int capacity = (bag && IdByteAt(bag, 0xb2) == 1) ? IdByteAt(bag, 0x10d) : 0;
    HfsShowWnd(wnd, !enabled || bagIdx < capacity);
  }
}
void HfsCheckAndUpdate() {
  if (!HfsEnabled()) return;
  void* ci = SsCharInfo();
  if (!ci) return;
  bool changed = false;
  for (int i = 0; i < 8; ++i) {
    void* bag = nullptr;
    Read(ci, std::size_t(0xdd0 + i * 4), bag);
    const int id = (bag && IdByteAt(bag, 0xb2) == 1) ? BdItemId(bag) : 0;
    if (id != g_hfsCachedPackIds[i]) {
      g_hfsCachedPackIds[i] = id;
      changed = true;
    }
  }
  if (changed) HfsUpdateVisibility();
}
void HfsOnSlotClicked(void* wnd) {
  if (!HfsEnabled() || !wnd) return;
  const int slotId = (int)IdDwordAt(wnd, 0x100);
  if (slotId >= 22 && slotId <= 29) g_hfsPendingTick = GetTickCount64() + 50;
}

// ---- Zeal music.cpp port (ClassicMusic) ----
// MusicManager_Play detour at 0x4D54C1 (SetMusicSelection): entry is
// cmp [ecx+0x28],0 / jne rel8, whose rel8 the stock trampoline cannot
// relocate within its 16-byte stolen limit. MusFixupPlayTrampoline (called
// right after install) rewrites the trampoline to jump to a second-stage
// stub with a proper rel32 conditional jump (see below).
using MusPlayFn = int(__fastcall*)(void*, int, int, int);
MusPlayFn originalMusicPlay = nullptr;
using MusSetFn = int(__fastcall*)(void*, int, int, int, int, int, int, int, int, int, int);
MusSetFn originalMusicSet = nullptr;
ULONGLONG g_musLastStop = 0;
int g_musCurTrack = 2;
int g_musGlobalTrack = 0;
bool MusClassicMusic() {
  bool v = false;
  { Guard guard; v = cfg.classicMusic; }
  return v;
}
int __fastcall MusPlayHook(void* pthis, int unused, int trackIdx, int bStartStop) {
  if (MusClassicMusic()) {
    if (trackIdx == 2) {
      const ULONGLONG now = GetTickCount64();
      if (g_musLastStop == 0) g_musLastStop = now;
      if (bStartStop == 1) {
        if (now >= g_musLastStop + 10000) {
          static std::mt19937 mt{std::random_device{}()};
          const int r = std::uniform_int_distribution<int>(1, 3)(mt);
          g_musCurTrack = (r == 1) ? 2501 : (r == 2) ? 2502 : 2500;
        }
        trackIdx = g_musCurTrack;
      } else if (bStartStop == 0) {
        trackIdx = g_musCurTrack;
        g_musLastStop = now;
      }
    }
  }
  g_musGlobalTrack = (bStartStop == 1) ? trackIdx : 0;
  return originalMusicPlay ? originalMusicPlay(pthis, unused, trackIdx, bStartStop) : 0;
}
int __fastcall MusSetHook(void* pthis, int unused, int musicIdx, int unknown1, int trackIdx, int volume,
                          int unknown, int timeoutDelay, int timeInDelay, int range, int bIsMp3) {
  MusSetFn orig = originalMusicSet;
  if (orig && musicIdx == 2 && MusClassicMusic()) {
    for (int i = 0; i < 22; ++i)
      orig(pthis, unused, 2500 + i, unknown1, i, volume, unknown, timeoutDelay, timeInDelay, range, bIsMp3);
  }
  return orig ? orig(pthis, unused, musicIdx, unknown1, trackIdx, volume, unknown, timeoutDelay, timeInDelay,
                     range, bIsMp3)
              : 0;
}
// Second-stage trampoline for the rel8 jne at the Play entry:
//   stage2: cmp [ecx+0x28],0   (copied, sets flags)
//           jne rel32 -> original jne target (absolute)
//           jmp rel32 -> entry+6 (original code resumes; flags intact)
// The first-stage trampoline becomes a plain jmp to stage2. Skipped when
// the entry was already an eqw E9 (stock installer handles that case).
void MusFixupPlayTrampoline() {
  BYTE* tramp = reinterpret_cast<BYTE*>(originalMusicPlay);
  if (!tramp) return;
  const auto entryVa = VA(0x4d54c1, 6);
  if (!entryVa) return;
  BYTE orig[6] = {};
  SIZE_T got = 0;
  if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(entryVa), orig, 6, &got) ||
      got < 6)
    return;
  if (orig[0] == 0xe9) return;            // eqw chain: stock trampoline is correct
  if (orig[0] != 0x80 || orig[1] != 0x79) return; // unexpected entry (validated binary: cmp)
  BYTE* stage2 = static_cast<BYTE*>(
      VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
  if (!stage2) return;
  std::memcpy(stage2, orig, 4); // cmp [ecx+0x28],0
  const std::int8_t rel8 = static_cast<std::int8_t>(orig[5]);
  const std::uintptr_t absTarget = entryVa + 6 + rel8;
  stage2[4] = 0x0f;
  stage2[5] = 0x85; // jne rel32
  const std::int32_t d = (std::int32_t)(absTarget - (std::uintptr_t)(stage2 + 10));
  std::memcpy(stage2 + 6, &d, 4);
  stage2[10] = 0xe9; // jmp rel32 -> entry+6
  const std::int32_t d2 = (std::int32_t)((entryVa + 6) - (std::uintptr_t)(stage2 + 15));
  std::memcpy(stage2 + 11, &d2, 4);
  FlushInstructionCache(GetCurrentProcess(), stage2, 15);
  DWORD oldProt = 0;
  if (!VirtualProtect(tramp, 16, PAGE_EXECUTE_READWRITE, &oldProt)) return;
  tramp[0] = 0xe9;
  const std::int32_t d3 = (std::int32_t)((std::uintptr_t)stage2 - (std::uintptr_t)(tramp + 5));
  std::memcpy(tramp + 1, &d3, 4);
  for (int i = 5; i < 11; ++i) tramp[i] = 0x90;
  DWORD ign = 0;
  VirtualProtect(tramp, 16, oldProt, &ign);
  FlushInstructionCache(GetCurrentProcess(), tramp, 16);
}


// ---- Zeal raid.cpp port (/raidmove, /raidmoves, /raidpromote) ----
void(__fastcall* originalRaidSetLootType)(void*, int, int) = nullptr;
std::deque<std::string> g_rdPendingMoves;
ULONGLONG g_rdNextMoveTime = 0;
int g_rdMovesSent = 0;
bool RdInRaid() {
  const auto a = VA(0x7914d0, 4); // RaidInfo direct base; MemberCount at +0x3ACC
  if (!a) return false;
  int count = 0;
  Read(reinterpret_cast<void*>(a), 0x3acc, count);
  return count > 0;
}
std::string RdTargetName() {
  void* tgt = AfTarget();
  if (!tgt) return {};
  char buf[31] = {};
  Read(tgt, 0x01, buf);
  buf[30] = 0;
  return buf;
}
void CbSendSayHidden(const std::string& text) {
  // Zeal do_say(hide_local=true): NOP the 13-byte echo call in the say
  // wrapper at 0x538672 for the duration of the send.
  const auto a = VA(0x538672, 13);
  BYTE orig[13] = {};
  SIZE_T got = 0;
  const bool haveOrig = a && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(a), orig, 13,
                                               &got) &&
                        got == 13;
  if (haveOrig) {
    const BYTE nops[13] = {0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90};
    ZealWriteGameBytes(0x538672, nops, 13);
  }
  SubmitHudCommand(text.c_str());
  if (haveOrig) ZealWriteGameBytes(0x538672, orig, 13);
}
void RdTick() {
  if (g_rdPendingMoves.empty()) return;
  if (!InGame() || !SsSelfEnt() || !RdInRaid()) {
    SsPrint("Raid moves cancelled with " + std::to_string(g_rdPendingMoves.size()) + " not sent.");
    g_rdPendingMoves.clear();
    return;
  }
  const ULONGLONG now = GetTickCount64();
  if (now < g_rdNextMoveTime) return;
  g_rdNextMoveTime = now + 1000;
  CbSendSayHidden(g_rdPendingMoves.front());
  g_rdPendingMoves.pop_front();
  ++g_rdMovesSent;
  if (g_rdPendingMoves.empty())
    SsPrint("Raid moves done: " + std::to_string(g_rdMovesSent) + " sent.");
}
void __fastcall RdSetLootTypeHook(void* t, int unused, int p1) {
  int newLootType = 0;
  if (p1) Read(reinterpret_cast<void*>((std::uintptr_t)p1), 0x84, newLootType);
  if (newLootType == 4) {
    InjectLocalChatLine("The loot type is now - free for all", 273);
    return;
  }
  if (originalRaidSetLootType) originalRaidSetLootType(t, unused, p1);
}
bool RdHandleRaidmove(const std::vector<std::string>& args) {
  const std::string target = RdTargetName();
  if (target.empty()) {
    SsPrint("/raidmove requires a target.");
    return true;
  }
  int groupNumber = 0;
  if (args.size() == 1 && ParseIntArg(args[0], groupNumber)) {
    CbSendSayHidden("#raidmove " + target + " " + std::to_string(groupNumber));
  } else {
    SsPrint("Usage: /raidmove [groupnumber]");
  }
  return true;
}
bool RdHandleRaidpromote() {
  const std::string target = RdTargetName();
  if (target.empty()) {
    SsPrint("/raidpromote requires a target.");
    return true;
  }
  CbSendSayHidden("#raidpromote " + target);
  return true;
}
bool RdHandleRaidmoves(const std::vector<std::string>& args) {
  if (args.size() == 1 && hud::LowerAscii(args[0]) == "stop") {
    SsPrint("Raid moves stopped with " + std::to_string(g_rdPendingMoves.size()) + " not sent.");
    g_rdPendingMoves.clear();
    return true;
  }
  static constexpr int kPromote = -1;
  std::vector<std::pair<std::string, int>> moves;
  bool valid = args.size() >= 3 && args.size() % 2 == 1;
  for (std::size_t i = 0; valid && i + 1 < args.size(); i += 2) {
    int groupNumber = kPromote;
    const std::string& name = args[i];
    const bool alpha = !name.empty() &&
                       std::all_of(name.begin(), name.end(),
                                   [](unsigned char c) { return std::isalpha(c) != 0; });
    valid = alpha &&
            (args[i + 1] == "lead" ||
             (ParseIntArg(args[i + 1], groupNumber) && groupNumber >= 0 && groupNumber <= 12));
    if (valid) moves.emplace_back(name, groupNumber);
  }
  if (!valid) {
    SsPrint("Usage: /raidmoves <name> <group 0-12 or lead> [<name> <group or lead> ...]");
    SsPrint("Usage: /raidmoves stop");
    return true;
  }
  if (!RdInRaid()) {
    SsPrint("/raidmoves requires being in a raid.");
    return true;
  }
  if (g_rdPendingMoves.empty()) g_rdMovesSent = 0;
  for (const auto& m : moves) {
    if (m.second == kPromote)
      g_rdPendingMoves.push_back("#raidpromote " + m.first);
    else
      g_rdPendingMoves.push_back("#raidmove " + m.first + " " + std::to_string(m.second));
  }
  SsPrint("Queued " + std::to_string(moves.size()) + " raid commands, sending one per second.");
  return true;
}

// ---- Zeal chat.cpp leftovers: percent replacements, /log, /loc noprint,
// ---- optchat, autoraidinvite, classic class names ----
void(__fastcall* originalPercentConvert)(void*, int, char*, int) = nullptr;
std::string g_aiPassword; // non-persistent (Zeal autoInvitePassword)
std::string PcLabelText(int type) {
  if (!originalGetLabel) return {};
  ZealCxStrView str{};
  TellCxCtor(&str, "");
  bool overrideColor = false;
  unsigned long color = 0;
  originalGetLabel(type, &str, &overrideColor, &color);
  std::string out = TellCxCast(&str);
  TellCxFree(&str);
  return out;
}
std::string PcLocString() {
  void* self = SsSelfEnt();
  if (!self) return {};
  float x = 0, y = 0, z = 0;
  Read(self, 0x4c, x); // Zeal Position.x (+0x4C; memory order Y,X,Z)
  Read(self, 0x48, y);
  Read(self, 0x50, z);
  char buf[128];
  std::snprintf(buf, sizeof(buf), "%.2f, %.2f, %.2f", std::ceil(x * 100) / 100.0, std::ceil(y * 100) / 100.0,
                std::ceil(z * 100) / 100.0);
  return buf;
}
void PcReplaceAll(std::string& s, const std::string& from, const std::string& to) {
  if (from.empty()) return;
  std::size_t pos = 0;
  while ((pos = s.find(from, pos)) != std::string::npos) {
    s.replace(pos, from.size(), to);
    pos += to.size();
  }
}
void PcDoReplacements(std::string& s) {
  const std::string mana = PcLabelText(20) + "%";
  PcReplaceAll(s, "%mana", mana);
  PcReplaceAll(s, "%n", mana);
  const std::string hp = PcLabelText(19) + "%";
  PcReplaceAll(s, "%hp", hp);
  PcReplaceAll(s, "%h", hp);
  PcReplaceAll(s, "%loc", PcLocString());
  const std::string thp = PcLabelText(29) + "%";
  PcReplaceAll(s, "%targethp", thp);
  PcReplaceAll(s, "%th", thp);
}
void PcLogText(const std::string& s) {
  const auto a = VA(0x5240dc, 5); // Zeal Game::log
  if (!a) return;
  using Fn = void(__cdecl*)(const char*);
  reinterpret_cast<Fn>(a)(s.c_str());
}
void __fastcall PcPercentConvertHook(void* t, int u, char* data, int u2) {
  if (!data) return;
  std::string s = data;
  if (s.find('%') == std::string::npos) return; // Zeal: skip original entirely
  if (InGame()) {
    PcDoReplacements(s);
    const std::size_t cap = 2047;
    const std::size_t n = std::min(s.size(), cap);
    std::memcpy(data, s.c_str(), n);
    data[n] = 0;
  }
  if (originalPercentConvert) originalPercentConvert(t, u, data, u2);
}
bool AiWordName(const std::string& s) {
  return !s.empty() &&
         std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isalnum(c) || c == '_'; });
}
bool AiTryAutoInvite(const char* text, int chatColor, std::string& replaced) {
  if (!text || g_aiPassword.empty()) return false;
  if (chatColor != 257 && chatColor != 308) return false; // TELL + tell echo
  std::string s = text;
  std::string name;
  if (s.rfind("[Fr] [", 0) == 0) {
    const auto close = s.find("]: ", 5);
    if (close != std::string::npos) {
      std::string cand = s.substr(6, close - 6);
      if (AiWordName(cand) && s.substr(close + 3) == g_aiPassword) name = cand;
    }
  }
  if (name.empty()) {
    std::string t = s;
    while (!t.empty() && t[0] == '[') {
      const auto close = t.find(']');
      if (close == std::string::npos) break;
      std::size_t after = close + 1;
      if (after < t.size() && t[after] == ' ') ++after;
      t = t.substr(after);
    }
    const std::string marker = " tells you, '";
    const auto pos = t.find(marker);
    if (pos != std::string::npos && pos > 0) {
      std::string cand = t.substr(0, pos);
      if (AiWordName(cand) && t.substr(pos + marker.size()) == g_aiPassword + "'") name = cand;
    }
  }
  if (name.empty()) return false;
  CbSendSayHidden("#raidinvite " + name);
  RecordTell(name);
  replaced = name + " sent a tell that triggered a #raidinvite.";
  return true;
}
void CcApplyByte() {
  bool v = false;
  { Guard guard; v = cfg.classicClasses; }
  const BYTE b = v ? 66 : 51; // cmp dx,imm8 at 0x4BC090 (level threshold for modern class titles)
  ZealWriteGameBytes(0x4bc090, &b, 1);
}
bool CbHandleOptChat(const std::vector<std::string>& args) {
  if (args.size() >= 2) {
    const std::string mode = hud::LowerAscii(args[0]);
    const bool rsay = (mode == "rs" || mode == "rsgs");
    const bool gsay = (mode == "rsgs" || mode == "gs");
    const bool doRsay = rsay && RdInRaid();
    bool doGsay = false;
    if (!doRsay && gsay) {
      void* gi = GrpGroupInfo();
      doGsay = gi && IdByteAt(static_cast<BYTE*>(gi) + 0x15c, 0) != 0;
    }
    if (doRsay || doGsay) {
      std::string message = args[1];
      for (std::size_t i = 2; i < args.size(); ++i) message += " " + args[i];
      SubmitHudCommand(((doRsay ? "/rsay " : "/gsay ") + message).c_str());
    }
    if (rsay || gsay) return true;
  }
  SsPrint("Usage: /optchat <rs | gs | rsgs> <message>");
  return true;
}


// ---- Zeal binds expansion (zeal.cpp add_bind registry 211-255) ----
// Dispatch runs from QuarmExecuteCmd (tag_hooks.cpp). Zeal callbacks gate
// on keydown + chat-input-free; registered cmds are consumed either way
// (the game has no native handler for cmd >= 211).
void ZbPetCommand(int cmd, short spawnId) {
  void* gameObj = nullptr;
  const auto ga = VA(0x809478, sizeof(void*));
  if (ga) Read(reinterpret_cast<void*>(ga), 0, gameObj);
  if (!gameObj) return;
  const auto a = VA(0x547749, 5); // Game::IssuePetCommand
  if (!a) return;
  using Fn = void(__thiscall*)(void*, int, short);
  reinterpret_cast<Fn>(a)(gameObj, cmd, spawnId);
}
void ZbBuySellStack() {
  if (!InGame()) return;
  void* merch = ZealWindowPtr(0x63d664); // Windows->Merchant
  if (!merch || !IdByteAt(merch, 0x50)) return;
  void* mgr = IdWndManager();
  if (!mgr) return;
  const DWORD sel = IdDwordAt(merch, 0x284); // InventoryItemSlot
  void* btn = nullptr;
  Read(merch, sel >= 6000 && sel < 6080 ? std::size_t(0x294) : std::size_t(0x298), btn);
  if (!btn || !IdByteAt(btn, 0x51)) return; // BuyButton / SellButton IsEnabled
  const BYTE shift = IdByteAt(mgr, 0x55);
  const BYTE ctrl = IdByteAt(mgr, 0x56);
  const BYTE alt = IdByteAt(mgr, 0x57);
  auto setKey = [&](std::size_t off, BYTE v) {
    SIZE_T w = 0;
    WriteProcessMemory(GetCurrentProcess(), static_cast<BYTE*>(mgr) + off, &v, 1, &w);
  };
  setKey(0x55, 1);
  setKey(0x56, 0);
  setKey(0x57, 0);
  int quantity = -1;
  void* tbl = nullptr;
  if (Read(merch, 0, tbl) && tbl) {
    void* fn = nullptr;
    Read(static_cast<BYTE*>(tbl) + 0x84, 0, fn); // CXWnd::WndNotification slot
    if (fn) {
      using Fn = int(__thiscall*)(void*, int, int, int);
      reinterpret_cast<Fn>(fn)(merch, (int)(std::uintptr_t)merch, 29, (int)(std::uintptr_t)&quantity);
    }
  }
  setKey(0x55, shift);
  setKey(0x56, ctrl);
  setKey(0x57, alt);
}
void ZbCloseAllTellWindows() {
  bool enabled = false;
  { Guard guard; enabled = cfg.tellWindowsEnabled; }
  if (!enabled) return;
  void* mgr = TellChatManager();
  if (!mgr) return;
  const int maxW = TellMaxWindows(mgr);
  for (int i = 0; i < maxW; ++i) {
    void* w = TellWndAt(mgr, i);
    if (w && IdByteAt(w, 0x50) && TellIsTellWindow(w)) BdWndDeactivate(w);
  }
}
void ZbCloseRecentTellWindow() {
  bool enabled = false;
  { Guard guard; enabled = cfg.tellWindowsEnabled; }
  if (!enabled) return;
  while (!tellRecent.empty()) {
    std::string name = tellRecent.front();
    tellRecent.pop_front();
    void* w = TellFindWnd(name);
    if (w && IdByteAt(w, 0x50)) {
      BdWndDeactivate(w);
      return;
    }
  }
}
void ZbAutoInventory() {
  void* ci = SsCharInfo();
  if (!ci) return;
  void* item = BdCursorItem(ci);
  if (!item) return;
  if (LootCanInventory(item)) {
    const auto a = VA(0x4f0eeb, 5); // GameInternal::auto_inventory
    if (!a) return;
    using Fn = void(__cdecl*)(void*, void**, int);
    reinterpret_cast<Fn>(a)(ci, reinterpret_cast<void**>(static_cast<BYTE*>(ci) + 0xd78), 0);
  } else {
    InjectLocalChatLine(("Cannot auto inventory " + BdItemName(item)).c_str(), 273);
  }
}
bool HudZealBind(unsigned cmd, int isdown) {
  switch (cmd) {
    case 211: case 212: case 229: case 237: case 238: case 239: case 240: case 241:
      return true; // Zeal stubs / no Gusto equivalent yet (registered for options parity)
    default:
      break;
  }
  // Only consume our own bind numbers: returning true for other cmds (the
  // previous behaviour) swallowed native keyup events and left movement
  // keys stuck down in game.
  const bool handled = (cmd >= 131 && cmd <= 152) || cmd == 213 || cmd == 214 ||
                       cmd == 216 || cmd == 217 || cmd == 218 || cmd == 219 || cmd == 220 ||
                       cmd == 221 || cmd == 222 || cmd == 225 || cmd == 226 || cmd == 227 ||
                       cmd == 228 || cmd == 230 || cmd == 231 || cmd == 232 || cmd == 233 ||
                       cmd == 234 || cmd == 235 || cmd == 236 || cmd == 242 || cmd == 243 ||
                       cmd == 244 || cmd == 245 || cmd == 246 || cmd == 247 || cmd == 248 ||
                       cmd == 249 || cmd == 250 || cmd == 251 || cmd == 252 || cmd == 255;
  if (!handled) return false;
  if (!isdown || ZealChatInputActive()) return true; // our binds: swallow keyups/chat-time keydowns, fire only on clean keydown
  if (cmd >= 131 && cmd <= 140) { P10PressHotbutton((int)cmd - 131); return true; }
  if (cmd >= 141 && cmd <= 152) { P10ExecuteSocial((int)cmd - 140); return true; }
  switch (cmd) {
    case 213: HudCycleNext(1); return true;
    case 214: HudCycleNext(0); return true;
    case 216: HudToggleLastTwo(false); return true;
    case 217: {
      const auto a = VA(0x4ff62d, 5); // GameInternal::ReplyTarget(self, "")
      if (a) {
        using Fn = int(__cdecl*)(void*, const char*);
        reinterpret_cast<Fn>(a)(SsSelfEnt(), "");
      }
      return true;
    }
    case 218: {
      void* t = AfTarget();
      if (t) {
        std::uint16_t id = 0;
        Read(t, 0x94, id);
        ZbPetCommand(7, (short)id); // PetCommand::Attack
      }
      return true;
    }
    case 219: ZbPetCommand(5, 0); return true;  // Guard
    case 220: ZbPetCommand(1, 0); return true;  // Back
    case 221: ZbPetCommand(8, 0); return true;  // Follow
    case 222: ZbPetCommand(9, 0); return true;  // Sit
    case 225: AfSetAutoFire(!AfEnabled(), true); return true;
    case 226: HudCycleNearest(2); return true;
    case 227: HudCycleNearest(3); return true;
    case 228: {
      fullMap = !fullMap;
      { Guard guard; cfg.mapExpanded = fullMap; }
      Save();
      return true;
    }
    case 230: { Guard guard; cfg.zoom = (cfg.zoom + 1) % 5; } Save(); return true;
    case 231: { Guard guard; cfg.labels = !cfg.labels; } Save(); return true;
    case 232: { Guard guard; cfg.layers = std::min(15, cfg.layers + 1); } Save(); return true;
    case 233: { Guard guard; cfg.layers = std::max(0, cfg.layers - 1); } Save(); return true;
    case 234: { Guard guard; cfg.raid = !cfg.raid; } Save(); return true;
    case 235: {
      auto o = GetNameplateOptions();
      const bool v = !o.conColors;
      o.conColors = v;
      o.playerStatusColors = v;
      o.playerClassColors = v;
      SetNameplateOptions(o);
      return true;
    }
    case 236: {
      auto o = GetNameplateOptions();
      o.conColors = !o.conColors;
      SetNameplateOptions(o);
      return true;
    }
    case 242: { Guard guard; cfg.mapWindowed = !cfg.mapWindowed; } Save(); return true;
    case 243: HudCycleNext(3); return true;
    case 244: ZbBuySellStack(); return true;
    case 245: ZbCloseAllTellWindows(); return true;
    case 246: {
      const auto a = VA(0x4fb5ae, 5); // do_loot()
      if (a) reinterpret_cast<void (*)()>(a)();
      return true;
    }
    case 247: ZbPetCommand(4, 0); return true;  // Health
    case 248: ZbCloseRecentTellWindow(); return true;
    case 249: ZbPetCommand(12, 0); return true; // Hold
    case 250: {
      const auto a = VA(0x4fd7dc, 5); // do_assist(self, "")
      if (a) reinterpret_cast<void (*)(void*, const char*)>(a)(SsSelfEnt(), "");
      return true;
    }
    case 251: {
      const auto ra = VA(0x7cd844, 1);
      BYTE ready = 0;
      if (ra) Read(reinterpret_cast<void*>(ra), 0, ready);
      if (ready) {
        const BYTE z = 0;
        ZealWriteGameBytes(0x7cd844, &z, 1);
        AfDoAttack(11, 0);
      }
      return true;
    }
    case 252: assistTriggerRefresh = true; return true;
    case 255: ZbAutoInventory(); return true;
    default: return false;
  }
}


// ---- Zeal physics.cpp port (60fps movement/physics rate limits) ----
// Detours: ProcessPhysics 0x54D964 (len-15 steal), MovePlayer 0x504765
// (len-13 steal); neither stolen prefix contains a relative branch.
void(__cdecl* originalProcessPhysics)(void*, int, int) = nullptr;
int(__fastcall* originalMovePlayer)(void*, int, void*) = nullptr;
float g_levFallMultiplier = 0.15f;
std::vector<unsigned int> g_physMoveTimers;
bool PhysCanMove(short spawnId) {
  if (spawnId < 0 || spawnId >= (short)g_physMoveTimers.size()) return true;
  const unsigned int now = MelodyGameTimeMs();
  unsigned int& slot = g_physMoveTimers[(std::size_t)spawnId];
  if (now - slot < 16) return false; // 1000/60 frametime
  slot = now;
  return true;
}
void __cdecl PhysProcessHook(void* ent, int missile, int effect) {
  void* charsel = ZealWindowPtr(0x63d5d8); // Windows->CharacterSelect
  if (charsel && IdByteAt(charsel, 0x171) != 0) { // Explore mode: pass through
    if (originalProcessPhysics) originalProcessPhysics(ent, missile, effect);
    return;
  }
  void* self = SsSelfEnt();
  if (ent && missile == 0 && ent == self) {
    void* actor = nullptr;
    Read(ent, 0x84, actor);
    if (actor) {
      static unsigned int prevTime = 0;
      static bool prevInit = false;
      const unsigned int now = MelodyGameTimeMs();
      const unsigned int timeDiff = prevInit ? now - prevTime : 0;
      prevTime = now;
      prevInit = true;
      unsigned int physTimer = 0;
      Read(actor, 0x58, physTimer); // ActorInfo::PhysicsTimer
      if (now - physTimer >= 16) {
        if (originalProcessPhysics) originalProcessPhysics(ent, missile, effect);
      }
      const float v = (float)timeDiff * 0.02f;
      const auto ga = VA(0x7d01dc, 4);
      if (ga) {
        SIZE_T w = 0;
        WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(ga), &v, 4, &w);
      }
      return;
    }
  }
  if (originalProcessPhysics) originalProcessPhysics(ent, missile, effect);
}
int __fastcall PhysMovePlayerHook(void* t, int u, void* ent) {
  bool canMove = false;
  if (ent) {
    std::uint16_t sid = 0;
    Read(ent, 0x94, sid); // Entity::SpawnId
    canMove = PhysCanMove((short)sid);
  }
  const bool charSelect = ZealWindowPtr(0x63d5d8) != nullptr;
  if (canMove || charSelect) return originalMovePlayer ? originalMovePlayer(t, u, ent) : 1;
  return 1;
}
void PhysInstall() {
  if (g_physMoveTimers.empty()) g_physMoveTimers.assign(5000, 0);
  // Zeal: write the lev_fall_multiplier float address over the embedded
  // constant operand of the fadd at 0x54E130 (imm32 at 0x54E132).
  const auto a = VA(0x54e132, 4);
  if (a) {
    const std::uint32_t ptr = (std::uint32_t)(std::uintptr_t)&g_levFallMultiplier;
    SIZE_T w = 0;
    WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(a), &ptr, 4, &w);
  }
}
void PhysTick() {
  static void* lastSelf = nullptr;
  void* self = SsSelfEnt();
  if (self != lastSelf) { // Zeal clears timers on EnterZone/CharacterSelect
    lastSelf = self;
    std::fill(g_physMoveTimers.begin(), g_physMoveTimers.end(), 0);
  }
}


// ---- Zeal page10_binds.cpp port (hotbar/social page-10 binds 131-152) ----
std::deque<std::pair<std::string, ULONGLONG>> g_p10Queue;
std::string P10HostTag() {
  const auto a = VA(0x437481, 5); // GetUIIniFilename
  if (!a) return {};
  using Fn = const char*(__cdecl*)();
  const char* file = reinterpret_cast<Fn>(a)();
  if (!file || !file[0]) return {};
  std::string s = file;
  const std::string ext = ".ini";
  if (s.size() <= ext.size() || s.compare(s.size() - ext.size(), ext.size(), ext) != 0) return {};
  const auto us = s.rfind('_', s.size() - ext.size() - 1);
  if (us == std::string::npos) return {};
  return s.substr(us, s.size() - ext.size() - us);
}
std::string P10ParseSocialLine(std::string line, int& pauseTicks) {
  pauseTicks = 0;
  if (line.size() >= 6 && hud::LowerAscii(line.substr(0, 6)) == "/pause" &&
      (line.size() == 6 || !std::isalpha((unsigned char)line[6]))) {
    pauseTicks = std::clamp(std::atoi(line.c_str() + 6), 0, 600);
    const auto comma = line.find(',');
    line = (comma == std::string::npos) ? std::string() : line.substr(comma + 1);
  }
  const auto first = line.find_first_not_of(" \t");
  if (first == std::string::npos) return {};
  return line.substr(first);
}
void P10PressHotbutton(int slot) {
  void* hb = ZealWindowPtr(0x63d628); // Windows->HotButton
  if (!hb) return;
  const int saved = HbGetPage();
  const auto pageVa = VA(0x7f69f6, 4);
  auto setPage = [&](int p) {
    if (pageVa) {
      SIZE_T w = 0;
      WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(pageVa), &p, 4, &w);
    }
  };
  const auto execVa = VA(0x54050c, 5); // ExecuteCmd entry (our dispatch chain)
  if (!execVa) return;
  using Fn = void(__cdecl*)(unsigned int, int, int);
  setPage(9); // page 10 (zero-based)
  reinterpret_cast<Fn>(execVa)(31 + (unsigned)slot, 1, 0); // CMD_HOT1 + slot, key down
  reinterpret_cast<Fn>(execVa)(31 + (unsigned)slot, 0, 0); // key up
  setPage(saved);
}
void P10ExecuteSocial(int button) {
  void* ci = SsCharInfo();
  if (!ci) return;
  char nameBuf[64] = {};
  Read(ci, 0x02, nameBuf);
  nameBuf[63] = 0;
  if (!nameBuf[0]) return;
  const std::string fileName = std::string(nameBuf) + P10HostTag() + ".ini";
  const auto path = (SpellGameDirectory() / std::filesystem::path(fileName)).string();
  g_p10Queue.clear();
  ULONGLONG executeTime = GetTickCount64();
  for (int line = 1; line <= 5; ++line) {
    char key[32];
    std::snprintf(key, sizeof(key), "Page10Button%dLine%d", button, line);
    char buf[1024] = {};
    GetPrivateProfileStringA("Socials", key, "", buf, sizeof(buf), path.c_str());
    int pauseTicks = 0;
    std::string command = P10ParseSocialLine(buf, pauseTicks);
    if (!command.empty()) g_p10Queue.emplace_back(std::move(command), executeTime);
    executeTime += (ULONGLONG)pauseTicks * 100; // /pause is in tenths of a second
  }
}
void P10Tick() {
  static void* lastSelf = nullptr;
  void* self = SsSelfEnt();
  if (self != lastSelf) {
    lastSelf = self;
    g_p10Queue.clear();
  }
  if (g_p10Queue.empty()) return;
  if (!InGame() || !SsSelfEnt()) {
    g_p10Queue.clear();
    return;
  }
  const ULONGLONG now = GetTickCount64();
  while (!g_p10Queue.empty() && g_p10Queue.front().second <= now) {
    if (!InGame() || !SsSelfEnt()) {
      g_p10Queue.clear();
      return;
    }
    std::string command = std::move(g_p10Queue.front().first);
    g_p10Queue.pop_front();
    SubmitHudCommand(command.c_str());
  }
}


// ---- Zeal outputfile.cpp port (/outputfile exports + camp export) ----
void(__fastcall* originalGameCamp)(void*, int) = nullptr;
bool g_ofPfPending = false;
bool g_ofPfVerbose = false;
bool g_ofPfInReply = false;
int g_ofPfSent = 0;
ULONGLONG g_ofPfNextTick = 0;
ULONGLONG g_ofPfFinishTick = 0;
std::string g_ofPfCharacter;
std::string g_ofPfFilename;
std::vector<std::string> g_ofPfLines;
std::string OfTimestamp() {
  const std::time_t raw = std::time(nullptr);
  std::tm tmv{};
  if (const std::tm* p = std::localtime(&raw)) tmv = *p;
  char buf[32] = {};
  std::strftime(buf, sizeof(buf), "%Y-%m-%d_%H-%M-%S", &tmv);
  return buf;
}
unsigned int OfCrc32(const std::string& data) {
  // Standard zlib CRC32 (miniz mz_crc32 with MZ_CRC32_INIT == zlib crc32(0,...)).
  static unsigned int table[256] = {};
  static bool built = false;
  if (!built) {
    for (unsigned int i = 0; i < 256; ++i) {
      unsigned int c = i;
      for (int k = 0; k < 8; ++k) c = (c & 1) ? (0xedb88320u ^ (c >> 1)) : (c >> 1);
      table[i] = c;
    }
    built = true;
  }
  unsigned int crc = 0xffffffffu;
  for (const unsigned char ch : data) crc = table[(crc ^ ch) & 0xff] ^ (crc >> 8);
  return crc ^ 0xffffffffu;
}
std::string OfEquipSlotName(int idx, bool newFormat) {
  switch (idx) {
    case 0: return newFormat ? "Ear1" : "Ear";
    case 3: return newFormat ? "Ear2" : "Ear";
    case 1: return "Head";
    case 2: return "Face";
    case 4: return "Neck";
    case 5: return "Shoulders";
    case 6: return "Arms";
    case 7: return "Back";
    case 8: return newFormat ? "Wrist1" : "Wrist";
    case 9: return newFormat ? "Wrist2" : "Wrist";
    case 10: return "Range";
    case 11: return "Hands";
    case 12: return "Primary";
    case 13: return "Secondary";
    case 14: return newFormat ? "Finger1" : "Fingers";
    case 15: return newFormat ? "Finger2" : "Fingers";
    case 16: return "Chest";
    case 17: return "Legs";
    case 18: return "Feet";
    case 19: return "Waist";
    case 20: return "Ammo";
    default: return "Unknown";
  }
}
bool OfIsContainer(void* item) {
  return item && IdByteAt(item, 0xb2) == 1 && IdByteAt(item, 0x10d) > 0;
}
int OfTotalBankSlots() {
  int total = 0;
  const auto ta = VA(0x4ce985, 4);
  if (ta) Read(reinterpret_cast<void*>(ta), 0, total);
  int sizeVal = 0;
  const auto sa = VA(0x40b037, 4);
  if (sa) Read(reinterpret_cast<void*>(sa), 0, sizeVal);
  if (total == 60 && sizeVal == 0x21a4) return 60;
  return 8; // GAME_NUM_INVENTORY_BANK_SLOTS fallback
}
int OfPersonalBankSlots() { return OfTotalBankSlots() == 60 ? 30 : 8; }
std::string OfGuildName(short guildId) {
  const auto a = VA(0x54c7e1, 5);
  if (!a) return {};
  using Fn = const char*(__cdecl*)(short);
  const char* desc = reinterpret_cast<Fn>(a)(guildId);
  return desc ? desc : "";
}
void OfWriteToFile(const std::string& data, const std::string& fileArg, const std::string& optionalName,
                   bool addHostTag) {
  std::string filename = optionalName;
  if (filename.empty()) {
    void* ci = SsCharInfo();
    char buf[64] = {};
    if (ci) Read(ci, 0x02, buf);
    buf[63] = 0;
    filename = std::string(buf) + "-" + fileArg;
    if (addHostTag) filename += P10HostTag();
  }
  filename += ".txt";
  std::ofstream file((SpellGameDirectory() / std::filesystem::path(filename)).string());
  file << data;
}
void OfInventorySection(std::ostringstream& oss, void* ci, bool newFormat) {
  const char* t = "\t";
  const char* countTitle = newFormat ? "Count/Charges" : "Count";
  oss << "Location" << t << "Name" << t << "ID" << t << countTitle << t << "Slots" << std::endl;
  auto itemLine = [&](const std::string& loc, void* item, bool containerLine) {
    if (item && OfIsContainer(item) && containerLine) {
      const int capacity = IdByteAt(item, 0x10d);
      oss << loc << t << BdItemName(item) << t << BdItemId(item) << t << 1 << t << capacity << std::endl;
      for (int j = 0; j < capacity && j < 10; ++j) {
        void* sub = nullptr;
        Read(item, std::size_t(0xe4 + j * 4), sub);
        oss << loc << "-Slot" << j + 1 << t << (sub ? BdItemName(sub) : "Empty") << t
            << (sub ? BdItemId(sub) : 0) << t << (sub ? (int)IdByteAt(sub, 0x116) : 0) << t << 0 << std::endl;
      }
    } else if (item) {
      oss << loc << t << BdItemName(item) << t << BdItemId(item) << t << (int)IdByteAt(item, 0x116) << t << 0
          << std::endl;
    } else {
      oss << loc << t << "Empty" << t << 0 << t << 0 << t << 0 << std::endl;
    }
  };
  for (int i = 0; i < 21; ++i) {
    void* item = nullptr;
    Read(ci, std::size_t(0xd7c + i * 4), item);
    itemLine(OfEquipSlotName(i, newFormat), item, false);
  }
  for (int i = 0; i < 8; ++i) {
    void* item = nullptr;
    Read(ci, std::size_t(0xdd0 + i * 4), item);
    itemLine("General" + std::to_string(i + 1), item, true);
  }
  ULONGLONG coin = (ULONGLONG)IdDwordAt(ci, 0xb68) * 1000 + (ULONGLONG)IdDwordAt(ci, 0xb6c) * 100 +
                   (ULONGLONG)IdDwordAt(ci, 0xb70) * 10 + IdDwordAt(ci, 0xb74);
  oss << "General-Coin" << t << "Currency" << t << 0 << t << coin << t << 0 << std::endl;
  {
    void* item = BdCursorItem(ci);
    if (item) {
      itemLine("Held", item, true);
    } else {
      ULONGLONG ccoin = (ULONGLONG)IdDwordAt(ci, 0xb88) * 1000 + (ULONGLONG)IdDwordAt(ci, 0xb8c) * 100 +
                        (ULONGLONG)IdDwordAt(ci, 0xb90) * 10 + IdDwordAt(ci, 0xb94);
      if (ccoin != 0)
        oss << "Held" << t << "Currency" << t << 0 << t << ccoin << t << 0 << std::endl;
      else
        oss << "Held" << t << "Empty" << t << 0 << t << 0 << t << 0 << std::endl;
    }
  }
  const int personal = OfPersonalBankSlots();
  const int total = OfTotalBankSlots();
  for (int i = 0; i < total; ++i) {
    void* item = nullptr;
    Read(ci, std::size_t(0x20b4 + i * 4), item); // InventoryBankItem
    const std::string label = (i < personal ? "Bank" : "SharedBank") +
                              std::to_string(i < personal ? i + 1 : i + 1 - personal);
    itemLine(label, item, true);
  }
  ULONGLONG bcoin = (ULONGLONG)IdDwordAt(ci, 0xb78) * 1000 + (ULONGLONG)IdDwordAt(ci, 0xb7c) * 100 +
                    (ULONGLONG)IdDwordAt(ci, 0xb80) * 10 + IdDwordAt(ci, 0xb84);
  oss << "Bank-Coin" << t << "Currency" << t << 0 << t << bcoin << t << 0 << std::endl;
}
bool OfNewFormat() {
  bool v = false;
  { Guard guard; v = cfg.exportFormat != 0; }
  return v;
}
void OfExportInventory(const std::string& optionalName) {
  void* ci = SsCharInfo();
  if (!ci || !SsSelfEnt()) return;
  std::ostringstream oss;
  OfInventorySection(oss, ci, OfNewFormat());
  OfWriteToFile(oss.str(), "Inventory", optionalName, OfNewFormat());
}
void OfExportQuarmy(const std::string& optionalName) {
  void* self = SsSelfEnt();
  void* ci = SsCharInfo();
  if (!self || !ci) return;
  const bool newFormat = OfNewFormat();
  std::ostringstream oss;
  const char* t = "\t";
  oss << "Character" << t << "Name" << t << "LastName" << t << "Level" << t << "Class" << t << "Race" << t
      << "Gender" << t << "Deity" << t << "Guild" << t << "GuildRank" << t << "BaseSTR" << t << "BaseSTA" << t
      << "BaseCHA" << t << "BaseDEX" << t << "BaseINT" << t << "BaseAGI" << t << "BaseWIS" << std::endl;
  char nameBuf[64] = {};
  Read(ci, 0x02, nameBuf);
  nameBuf[63] = 0;
  char lastBuf[71] = {};
  Read(ci, 0x42, lastBuf);
  lastBuf[70] = 0;
  std::string guildName = OfGuildName((short)IdWordAt(self, 0xa0));
  if (guildName.empty()) guildName = "None";
  oss << "Character" << t << nameBuf << t << lastBuf << t << IdWordAt(ci, 0x90) << t << (int)IdByteAt(ci, 0x8c)
      << t << IdWordAt(ci, 0x8a) << t << IdWordAt(ci, 0x88) << t << IdWordAt(ci, 0x134c) << t << guildName << t
      << (int)IdByteAt(ci, 0x1363) << t << IdWordAt(ci, 0xa0) << t << IdWordAt(ci, 0xa2) << t << IdWordAt(ci, 0xa4)
      << t << IdWordAt(ci, 0xa6) << t << IdWordAt(ci, 0xa8) << t << IdWordAt(ci, 0xaa) << t << IdWordAt(ci, 0xac)
      << std::endl;
  OfInventorySection(oss, ci, newFormat);
  oss << "AAIndex" << t << "Rank" << std::endl;
  void* actor = nullptr;
  Read(self, 0x84, actor);
  if (actor) {
    for (int i = 0; i <= 227; ++i) {
      const int rank = IdByteAt(actor, std::size_t(0x338 + i));
      if (rank > 0) oss << i << t << rank << std::endl;
    }
  }
  oss << "SkillID" << t << "Value" << std::endl;
  static const int kTradeskills[12] = {55, 56, 57, 58, 59, 60, 61, 63, 64, 65, 68, 69};
  for (int skill : kTradeskills) oss << skill << t << IdWordAt(ci, std::size_t(0xba8 + skill * 2)) << std::endl;
  std::string content = oss.str();
  content += "Checksum\t" + std::to_string(OfCrc32(content)) + "\n";
  OfWriteToFile(content, "Quarmy", optionalName, newFormat);
}
void OfExportSpellbook(const std::string& optionalName) {
  void* ci = SsCharInfo();
  if (!ci) return;
  const BYTE myClass = IdByteAt(ci, 0x8c);
  std::ostringstream oss;
  oss << "Index\tSpellId\tLevel\tName" << std::endl;
  for (int i = 0; i < 512; ++i) {
    const int spellId = IdWordAt(ci, std::size_t(0x732 + i * 2));
    if (spellId == 0 || spellId == 0xffff) continue;
    void* spell = SsSpellById(spellId);
    const int level = spell ? IdByteAt(spell, std::size_t(0x9c + myClass)) : -1;
    const std::string name = spell ? SsSpellName(spell) : "Unknown";
    oss << i << "\t" << spellId << "\t" << level << "\t" << (name.empty() ? "Unknown" : name) << std::endl;
  }
  OfWriteToFile(oss.str(), "Spellbook", optionalName, OfNewFormat());
}
void OfExportRaidlist(const std::string& points) {
  const auto raidVa = VA(0x7914d0, 4);
  if (!raidVa) {
    SsPrint("Currently not in a raid.");
    return;
  }
  int count = 0;
  Read(reinterpret_cast<void*>(raidVa), 0x3acc, count);
  if (count <= 0) {
    SsPrint("Currently not in a raid.");
    return;
  }
  const std::string timestamp = OfTimestamp();
  std::ostringstream oss;
  oss << "Player\tLevel\tClass\tTimestamp\tPoints" << std::endl;
  int written = 0;
  for (int i = 0; i < 72; ++i) {
    const std::size_t base = std::size_t(0x48 + i * 0xd0);
    char nameBuf[65] = {};
    Read(reinterpret_cast<void*>(raidVa), base, nameBuf);
    nameBuf[64] = 0;
    if (!nameBuf[0]) continue;
    char levelBuf[9] = {};
    Read(reinterpret_cast<void*>(raidVa), base + 0x40, levelBuf);
    levelBuf[8] = 0;
    char classBuf[65] = {};
    Read(reinterpret_cast<void*>(raidVa), base + 0x48, classBuf);
    classBuf[64] = 0;
    oss << nameBuf << "\t" << levelBuf << "\t" << classBuf << "\t" << timestamp << "\t" << points << std::endl;
    ++written;
  }
  if (!written) {
    SsPrint("Currently not in a raid.");
    return;
  }
  const std::string fname = "RaidTick-" + timestamp;
  OfWriteToFile(oss.str(), "", fname, false);
  SsPrint("Raid tick saved to: " + fname);
}
std::string OfStripTimestamp(const std::string& msg) {
  if (msg.size() < 3 || msg[0] != '[') return msg;
  const auto close = msg.find(']');
  if (close == std::string::npos || close > 12) return msg;
  for (std::size_t i = 1; i < close; ++i)
    if (!std::isdigit((unsigned char)msg[i]) && msg[i] != ':') return msg;
  return msg.substr((close + 1 < msg.size() && msg[close + 1] == ' ') ? close + 2 : close + 1);
}
bool OfCapturePopflags(const char* text, int chatColor) {
  if (!g_ofPfPending || !text) return false;
  const std::string msg = text;
  const std::string line = OfStripTimestamp(msg);
  const bool header = line.rfind("===", 0) == 0 || line.rfind("---", 0) == 0;
  if (header) g_ofPfInReply = true;
  const bool colorOk = chatColor == 0 || chatColor == 14 || chatColor == 15 || chatColor == 13;
  const bool reply = colorOk && (header || line.find(": ") != std::string::npos ||
                                 (g_ofPfInReply && chatColor == 15));
  if (reply) g_ofPfLines.push_back(line);
  bool hide = false;
  { Guard guard; hide = cfg.popFlagsHide; }
  return hide && (reply || msg.find("#popflags") != std::string::npos);
}
void OfPopflagsFinish() {
  if (!g_ofPfPending) return;
  g_ofPfPending = false;
  std::vector<std::string> lines;
  lines.swap(g_ofPfLines);
  const bool print = g_ofPfVerbose && InGame();
  if (lines.empty()) {
    if (print) SsPrint("No reply to #popflags, nothing saved.");
    return;
  }
  std::ostringstream oss;
  const char* t = "\t";
  oss << "Character" << t << g_ofPfCharacter << std::endl;
  oss << "Timestamp" << t << OfTimestamp() << std::endl;
  oss << "Command" << t << "#popflags, #popflags 1-5" << std::endl;
  oss << "---" << std::endl;
  for (const auto& line : lines) oss << line << std::endl;
  OfWriteToFile(oss.str(), "", g_ofPfFilename, false);
  if (print) SsPrint("PoP flags saved to: " + g_ofPfFilename + ".txt (" + std::to_string(lines.size()) + " lines)");
}
void OfExportPopflags(const std::string& optionalName, bool verbose) {
  void* ci = SsCharInfo();
  if (!ci || !InGame()) return;
  if (g_ofPfPending) {
    if (verbose) SsPrint("A #popflags request is already running. Try again in a few seconds.");
    return;
  }
  char nameBuf[64] = {};
  Read(ci, 0x02, nameBuf);
  nameBuf[63] = 0;
  g_ofPfCharacter = nameBuf;
  g_ofPfFilename = optionalName;
  if (g_ofPfFilename.empty()) {
    g_ofPfFilename = g_ofPfCharacter + "-PoPFlags";
    if (OfNewFormat()) g_ofPfFilename += P10HostTag();
  }
  g_ofPfVerbose = verbose;
  g_ofPfLines.clear();
  g_ofPfInReply = false;
  g_ofPfPending = true;
  static const char* kCommands[6] = {"#popflags", "#popflags 1", "#popflags 2", "#popflags 3", "#popflags 4",
                                     "#popflags 5"};
  const ULONGLONG now = GetTickCount64();
  CbSendSayHidden(kCommands[0]);
  g_ofPfSent = 1;
  g_ofPfNextTick = now + 250;
  g_ofPfFinishTick = now + 5 * 250 + 1500;
}
void OfTick() {
  if (!g_ofPfPending) return;
  static const char* kCommands[6] = {"#popflags", "#popflags 1", "#popflags 2", "#popflags 3", "#popflags 4",
                                     "#popflags 5"};
  const ULONGLONG now = GetTickCount64();
  if (g_ofPfSent < 6 && now >= g_ofPfNextTick) {
    if (InGame()) {
      CbSendSayHidden(kCommands[g_ofPfSent]);
      ++g_ofPfSent;
      g_ofPfNextTick = now + 250;
    } else {
      g_ofPfSent = 6; // Zeal delayed sends no-op out of game; finish still runs
    }
  }
  if (g_ofPfPending && now >= g_ofPfFinishTick) OfPopflagsFinish();
}
void OfSit() {
  if (!InGame()) return;
  void* self = SsSelfEnt();
  void* ci = SsCharInfo();
  if (!self || !ci) return;
  const short mez = MelodyTotalSpellAffects(ci, 31, 1);
  if (mez != 0) return; // SE_Mez
  BYTE est = 0;
  Read(self, 0xb1, est);
  if (est == 0x66) return; // Stance::NotInControl
  BYTE cst = 0;
  Read(ci, 0xb64, cst); // CharInfo::StandingState
  if (cst == 100 || cst == 111) ZealChangeStance(self, 110); // Stand/Duck -> Sit
}
void __fastcall OfGameCampHook(void* gameObj, int unused) {
  auto noSlash = []() {
    const auto a = VA(0x545bbd, 5);
    if (!a) return false;
    using Fn = bool(__cdecl*)();
    return reinterpret_cast<Fn>(a)() != 0;
  };
  if (InGame() && !noSlash()) {
    void* self = SsSelfEnt();
    void* actor = nullptr;
    if (self) Read(self, 0x84, actor);
    void* mount = nullptr;
    if (actor) Read(actor, 0x194, mount);
    if (mount) {
      const auto da = VA(0x4ff5a6, 5);
      if (da) reinterpret_cast<void(__cdecl*)(int)>(da)(1);
    }
    OfSit();
  }
  bool onCamp = false;
  { Guard guard; onCamp = cfg.exportOnCamp; }
  if (onCamp) {
    OfExportInventory("");
    OfExportSpellbook("");
    OfExportQuarmy("");
    bool pfOnCamp = false;
    { Guard guard; pfOnCamp = cfg.popFlagsOnCamp; }
    if (InGame() && !noSlash() && pfOnCamp) OfExportPopflags("", false);
  }
  if (CdOriginalCallable(reinterpret_cast<const void*>(originalGameCamp), "GameCamp"))
    originalGameCamp(gameObj, unused);
}
bool OfHandleCommand(const std::vector<std::string>& args) {
  // args = tokens after /outputfile (or /output, /out)
  auto lower = [](const std::string& s) { return hud::LowerAscii(s); };
  if (args.size() == 1 || args.size() == 2) {
    const std::string sub = lower(args[0]);
    const std::string opt = args.size() == 2 ? args[1] : "";
    if (sub == "inventory") {
      SsPrint("Outputting inventory...");
      OfExportInventory(opt);
      return true;
    }
    if (sub == "spellbook") {
      SsPrint("Outputting spellbook...");
      OfExportSpellbook(opt);
      return true;
    }
    if (sub == "quarmy") {
      SsPrint("Outputting quarmy...");
      OfExportQuarmy(opt);
      return true;
    }
    if (sub == "popflags") {
      SsPrint("Requesting #popflags (saved in a few seconds)...");
      OfExportPopflags(opt, true);
      return true;
    }
    if (sub == "raidlist") {
      OfExportRaidlist(opt.empty() ? "1" : opt);
      return true;
    }
  }
  if (args.size() == 2 && lower(args[0]) == "format") {
    int format = 0;
    if (ParseIntArg(args[1], format) && (format == 0 || format == 1)) {
      { Guard guard; cfg.exportFormat = format; }
      Save();
      SsPrint("Output format set to " + std::to_string(format));
      return true;
    }
  }
  if (args.size() == 1 && lower(args[0]) == "hidepopflags") {
    bool now = false;
    { Guard guard; cfg.popFlagsHide = !cfg.popFlagsHide; now = cfg.popFlagsHide; }
    Save();
    SsPrint(std::string("Hiding the #popflags reply in chat is ") + (now ? "on" : "off"));
    return true;
  }
  if (args.size() == 1 && lower(args[0]) == "popflagsoncamp") {
    bool now = false;
    { Guard guard; cfg.popFlagsOnCamp = !cfg.popFlagsOnCamp; now = cfg.popFlagsOnCamp; }
    Save();
    SsPrint(std::string("Including the #popflags reply with the camp export is ") + (now ? "on" : "off"));
    return true;
  }
  SsPrint("usage: /outputfile [inventory | spellbook | quarmy | popflags | raidlist] [optional filename]");
  SsPrint("usage: /outputfile format [0 | 1], /outputfile [ hidepopflags | popflagsoncamp ]");
  return true;
}


// ---- Zeal chatfilter.cpp suppression subset ----
// Zeal implements these via serverGetString/serverPrintChat call-site
// hooks keyed on string ids; Gusto classifies by formatted text at its
// existing suppression sites (HudChatText, HudShouldSuppressNativeChat,
// TellAddOutputTextHook), which is equivalent for these patterns.
// The extended channel-map routing half of chatfilter is not ported.
std::string CfMyPetName() {
  if (!petId) return {};
  for (const auto& e : hudSpawns)
    if (e.id == petId) return e.name;
  return {};
}
bool CfIsNonGroupFizzle(std::string_view line) {
  static const std::string_view suffix = "'s spell fizzles!";
  if (line.size() <= suffix.size() ||
      line.substr(line.size() - suffix.size()) != suffix)
    return false;
  void* gi = GrpGroupInfo();
  if (!gi) return true;
  char leader[64] = {};
  Read(static_cast<BYTE*>(gi) + 0x15c, 0, leader);
  if (!leader[0]) return true; // not in a group
  const std::string name(line.substr(0, line.size() - suffix.size()));
  for (int i = 0; i < 5; ++i) {
    if (name == GrpReadName(gi, i)) return false;
  }
  return true;
}
bool CfIsOtherPetSay(std::string_view line) {
  if (line.find("My leader is ") != std::string_view::npos ||
      line.find("I follow no one.") != std::string_view::npos ||
      line.find("I beg forgiveness, Master. That is not a legal target.") != std::string_view::npos)
    return false; // leader-response exceptions Zeal lets through
  if (line.find("percent of my hit points left") != std::string_view::npos)
    return false; // /pet health report stays
  const auto pos = line.find(" says");
  if (pos == std::string_view::npos || pos == 0) return false;
  const std::string petName = CfMyPetName();
  if (petName.empty()) return true; // no pet of ours: not ours
  const std::string speaker(line.substr(0, pos));
  return hud::LowerAscii(MercBaseName(speaker)) != hud::LowerAscii(MercBaseName(petName));
}
bool CfShouldSuppressText(const char* text, int chatColor) {
  if (!text) return false;
  { // Body-less lines (e.g. autofire fault strings blanked by the GameStr
    // suppression hook) are dropped everywhere instead of flooding chat
    // with empty lines. A lone [hh:mm:ss] timestamp prefix counts as empty.
    std::string_view body(text);
    if (!body.empty() && body[0] == '[') {
      const auto close = body.find(']');
      if (close != std::string_view::npos && close <= 12) {
        bool ts = true;
        for (std::size_t i = 1; i < close; ++i)
          if (!std::isdigit((unsigned char)body[i]) && body[i] != ':') ts = false;
        if (ts) body = body.substr(close + 1);
      }
    }
    bool any = false;
    for (char ch : body)
      if (ch != ' ' && ch != '\t' && ch != '\r' && ch != '\n') { any = true; break; }
    if (!any) return true;
  }
  bool missedNotes = false, otherFizzles = false, otherPets = false;
  { Guard guard; missedNotes = cfg.suppressMissedNotes; otherFizzles = cfg.suppressOtherFizzles; otherPets = cfg.suppressOtherPets; }
  if (!missedNotes && !otherFizzles && !otherPets) return false;
  const std::string_view line(text);
  if (missedNotes && line.rfind("A missed note brings ", 0) == 0) return true;
  if (otherFizzles && CfIsNonGroupFizzle(line)) return true;
  if (otherPets && chatColor == 337 && CfIsOtherPetSay(line)) return true; // 337 = PetResponse channel
  return false;
}
void CfApplyLifetapFilter() {
  // Client already filters lifetap feelings for targets >= level 35;
  // lowering the embedded compare to 1 suppresses them almost always.
  bool v = false;
  { Guard guard; v = cfg.suppressLifeTapFeeling; }
  const BYTE b = v ? 1 : 35;
  ZealWriteGameBytes(0x52a07e, &b, 1);
}


// ---- Zeal ui_inspect.cpp port (alt-click inspect slot item view) ----
// Zeal clones each inspect slot's vtable; Gusto patches the shared
// InvSlotWnd default vtable HandleLButtonDown slot (+0x34) and passes
// through for non-inspect windows, which composes with the existing
// mouseover slot patches and survives UI rebuilds automatically.
// Item name->id table embedded as RCDATA id 2 (generated from Zeal items.cpp).
using UiInspectDownFn = int(__fastcall*)(void*, int, int, int, unsigned int);
UiInspectDownFn g_uiOrigInvSlotDown = nullptr;
const std::unordered_map<std::string, short>& UiItemDb() {
  static std::unordered_map<std::string, short> db;
  static bool loaded = false;
  if (loaded) return db;
  loaded = true;
  HMODULE ownMod = nullptr;
  GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                     reinterpret_cast<LPCWSTR>(&UiItemDb), &ownMod);
  HRSRC r = ownMod ? FindResourceW(ownMod, MAKEINTRESOURCEW(2), MAKEINTRESOURCEW(10)) : nullptr;
  if (r) {
    HGLOBAL h = LoadResource(ownMod, r);
    const void* data = h ? LockResource(h) : nullptr;
    const DWORD sz = data ? SizeofResource(ownMod, r) : 0;
    if (data && sz) {
      std::string blob(static_cast<const char*>(data), sz);
      std::size_t start = 0;
      while (start < blob.size()) {
        const std::size_t nl = blob.find('\n', start);
        std::string line = blob.substr(start, (nl == std::string::npos ? blob.size() : nl) - start);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto tab = line.rfind('\t');
        if (tab != std::string::npos && tab + 1 < line.size()) {
          int id = 0;
          if (ParseIntArg(line.substr(tab + 1), id)) db.emplace(line.substr(0, tab), (short)id);
        }
        if (nl == std::string::npos) break;
        start = nl + 1;
      }
    }
  }
  return db;
}
short UiLookupItemId(const std::string& key) {
  std::string mod = key;
  mod.erase(std::remove(mod.begin(), mod.end(), ','), mod.end()); // keys exported comma-stripped
  const auto& db = UiItemDb();
  const auto it = db.find(mod);
  return it != db.end() ? it->second : -1;
}
int __fastcall UiInspectLButtonDownHook(void* wnd, int unused, int x, int y, unsigned int flags) {
  void* inspect = ZealWindowPtr(0x63d680); // Windows->Inspect
  bool isInspect = false;
  if (inspect && wnd) {
    void* cur = wnd;
    for (int guard = 0; guard < 32 && cur; ++guard) {
      if (cur == inspect) { isInspect = true; break; }
      void* parent = nullptr;
      if (!Read(cur, 0x1c, parent)) break; // ParentWnd
      cur = parent;
    }
  }
  if (!isInspect)
    return g_uiOrigInvSlotDown ? g_uiOrigInvSlotDown(wnd, unused, x, y, flags) : 0;
  void* invSlot = nullptr;
  if (wnd) Read(wnd, 0x118, invSlot);
  void* item = nullptr;
  if (invSlot) Read(invSlot, 0x10, item);
  if (item && IdAltDown()) {
    const std::string itemName = BdItemName(item);
    const short id = UiLookupItemId(itemName);
    if (id > 0) {
      struct ItemViewRequest { short itemId; char itemName[64]; };
      ItemViewRequest req{};
      req.itemId = id;
      const auto a = VA(0x54e51a, 5); // Game::send_message
      const auto conn = VA(0x7952fc, 4);
      if (a && conn) {
        using Fn = void(__cdecl*)(int*, unsigned int, char*, unsigned int, int);
        reinterpret_cast<Fn>(a)(reinterpret_cast<int*>(conn), 0x4264, reinterpret_cast<char*>(&req),
                                sizeof(req), 0); // OP_ItemLinkResponse (view request)
      }
    } else {
      SsPrint("Unable to find id for item: " + itemName);
    }
  }
  return 0;
}
void UiInspectInstallVtablePatch() {
  const auto va = VA(0x5eb774, 0x38); // InvSlotWnd default vtable
  if (!va) return;
  void* cur = nullptr;
  Read(reinterpret_cast<void*>(va + 0x34), 0, cur); // HandleLButtonDown slot
  g_uiOrigInvSlotDown = reinterpret_cast<UiInspectDownFn>(cur);
  SsWriteVTableSlot(reinterpret_cast<void*>(va), 0x34,
                    reinterpret_cast<void*>(&UiInspectLButtonDownHook));
}


// ---- Zeal nameplate.cpp /shownames raid port ----
int g_snNormalShownames = -1;
bool g_snRaidActive = false;
int SnGetShowname() {
  int v = 0;
  const auto a = VA(0x7d01e4, 4);
  if (a) Read(reinterpret_cast<void*>(a), 0, v);
  return v;
}
void SnSetShownameValue(int value) {
  const auto a = VA(0x7d01e4, 4);
  if (a) {
    SIZE_T w = 0;
    WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(a), &value, 4, &w);
  }
  const int flag = value != 0 ? 1 : 0;
  const auto b = VA(0x798af4, 4);
  if (b) {
    SIZE_T w = 0;
    WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(b), &flag, 4, &w);
  }
}
void SnSetRaidShownames(int value) {
  { Guard guard; cfg.raidShownames = value; }
  Save();
  if (value > 0) {
    if (RdInRaid()) {
      if (!g_snRaidActive) g_snNormalShownames = SnGetShowname();
      g_snRaidActive = true;
      SnSetShownameValue(value);
    }
  } else if (g_snRaidActive) {
    g_snRaidActive = false;
    const int restore = (g_snNormalShownames >= 0 && g_snNormalShownames <= 7) ? g_snNormalShownames : 4;
    SnSetShownameValue(restore);
  }
}
void SnTick() {
  bool extended = false;
  int raidShownames = 0;
  { Guard guard; extended = cfg.nameplateExtended; raidShownames = cfg.raidShownames; }
  if (!extended || !InGame()) return;
  if (!g_snRaidActive && raidShownames <= 0) return;
  const bool inRaid = RdInRaid();
  if (inRaid == g_snRaidActive) return;
  g_snRaidActive = inRaid;
  if (inRaid) {
    g_snNormalShownames = SnGetShowname();
    SnSetShownameValue(raidShownames);
  } else {
    SnSetShownameValue(g_snNormalShownames);
  }
}
bool SnHandleShownames(const std::vector<std::string>& args) {
  // args = tokens after /shownames
  bool extended = false;
  { Guard guard; extended = cfg.nameplateExtended; }
  if (!extended) return false; // native /shownames handles it
  if (!args.empty() && hud::LowerAscii(args[0]) == "raid") {
    if (args.size() >= 2 && hud::LowerAscii(args[1]) == "off") {
      SsPrint("Raid shownames disabled (using normal shownames setting in raids).");
      SnSetRaidShownames(0);
      return true;
    }
    int raidValue = -1;
    if (args.size() >= 2 && ParseIntArg(args[1], raidValue) && raidValue >= 1 && raidValue <= 7) {
      SnSetRaidShownames(raidValue);
      SsPrint("Raid shownames set to " + std::to_string(raidValue) + ".");
    }
    return true;
  }
  if (args.empty()) {
    SsPrint("Format: /shownames [raid] <off/1/2/3/4/5/6/7>");
    return true;
  }
  int value = -1;
  if (!ParseIntArg(args[0], value) || value < 1 || value > 7)
    value = hud::LowerAscii(args[0]).rfind("off", 0) == 0 ? 0 : 4;
  if (value == 5)
    SsPrint("Showing title and first names.");
  else if (value == 6)
    SsPrint("Showing title, first, and last names.");
  else if (value == 7)
    SsPrint("Showing first and guild names.");
  if (g_snRaidActive) {
    SsPrint("Raid shownames are active so changes did not take immediate effect.");
    g_snNormalShownames = value;
    const auto iniPath = (SpellGameDirectory() / L"eqclient.ini").string();
    WritePrivateProfileStringA("Defaults", "ShowNamesLevel", std::to_string(value).c_str(), iniPath.c_str());
    return true;
  }
  SnSetShownameValue(value);
  const auto a = VA(0x4ff84f, 5); // client do_showname(char, const BYTE*)
  if (a) {
    using Fn = void(__cdecl*)(char, const BYTE*);
    reinterpret_cast<Fn>(a)(0, reinterpret_cast<const BYTE*>(args[0].c_str()));
  }
  return true;
}


// ---- QuarmChar-Exporter port (#export Quarm -> Vanguard) ----
// Adapted from the standalone QuarmChar-Exporter .asi (~/sus/source):
// rich local export file (character/inventory/currency/keys/all skills/
// all AAs/spellbook/flags + captured #popflags 1-5 and /keys replies)
// plus the server-shaped Vanguard importer upload payload.
struct QeWalkedItem { std::string location; void* item; };
std::string QeSanitizeTsv(const std::string& in) {
  std::string out = in;
  for (char& ch : out)
    if (ch == '\t' || ch == '\r' || ch == '\n') ch = ' ';
  return out;
}
std::string QeSanitizeFilename(const std::string& in) {
  std::string out;
  for (unsigned char ch : in) {
    if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == ' ' ||
        ch == '_' || ch == '-')
      out += static_cast<char>(ch);
    else if (ch == '.')
      out += '.';
    else
      out += '_';
  }
  while (!out.empty() && out.front() == '.') out.erase(out.begin());
  while (!out.empty() && out.back() == '.') out.pop_back();
  return out;
}
bool QeNameLooksLikeKey(const std::string& name) {
  const std::string lower = hud::LowerAscii(name);
  std::size_t pos = 0;
  while ((pos = lower.find("key", pos)) != std::string::npos) {
    const bool beforeOk = (pos == 0) || !std::isalpha((unsigned char)lower[pos - 1]);
    const std::size_t after = pos + 3;
    const bool afterOk = (after >= lower.size()) || !std::isalpha((unsigned char)lower[after]);
    if (beforeOk && afterOk) return true;
    pos = after;
  }
  return false;
}
bool QeIsReadableRange(const void* ptr, std::size_t size) {
  if (!ptr || size == 0) return false;
  const std::uintptr_t begin = reinterpret_cast<std::uintptr_t>(ptr);
  std::uintptr_t addr = begin;
  const std::uintptr_t end = begin + size;
  while (addr < end) {
    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(reinterpret_cast<LPCVOID>(addr), &mbi, sizeof(mbi)) == 0) return false;
    if (mbi.State != MEM_COMMIT) return false;
    if ((mbi.Protect & PAGE_NOACCESS) || (mbi.Protect & PAGE_GUARD)) return false;
    const std::uintptr_t regionEnd = reinterpret_cast<std::uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
    addr = regionEnd > addr ? regionEnd : addr + 1;
  }
  return true;
}
std::array<BYTE, 228> QeSnapshotAARanks(void* self) {
  std::array<BYTE, 228> ranks{};
  ranks.fill(0);
  void* actor = nullptr;
  if (self) Read(self, 0x84, actor);
  constexpr std::size_t kAABytes = 0x338 + 228;
  if (actor && QeIsReadableRange(actor, kAABytes)) {
    SIZE_T got = 0;
    ReadProcessMemory(GetCurrentProcess(), static_cast<BYTE*>(actor) + 0x338, ranks.data(), ranks.size(), &got);
  } else if (actor) {
    static bool warned = false;
    if (!warned) {
      warned = true;
      char buf[192];
      std::snprintf(buf, sizeof(buf),
                    "QuarmChar-Exporter: ActorInfo unreadable (0x%p); AA ranks will export as 0. Please report this.",
                    actor);
      SsPrint(buf);
    }
  }
  return ranks;
}
std::string QeRenderInventory(void* ci, std::vector<QeWalkedItem>* items, bool newFormat) {
  const std::string t = "\t";
  std::ostringstream oss;
  oss << "Location" << t << "Name" << t << "ID" << t << (newFormat ? "Count/Charges" : "Count") << t << "Slots"
      << std::endl;
  auto pushItem = [&](const std::string& loc, void* item) {
    if (items) items->push_back({loc, item});
  };
  auto renderItem = [&](const std::string& loc, void* item, bool expandContainer) {
    if (item && expandContainer && OfIsContainer(item)) {
      const int capacity = IdByteAt(item, 0x10d);
      pushItem(loc, item);
      oss << loc << t << BdItemName(item) << t << BdItemId(item) << t << 1 << t << capacity << std::endl;
      for (int j = 0; j < capacity && j < 10; ++j) {
        void* sub = nullptr;
        Read(item, std::size_t(0xe4 + j * 4), sub);
        const std::string bloc = loc + "-Slot" + std::to_string(j + 1);
        if (sub) pushItem(bloc, sub);
        oss << bloc << t << (sub ? BdItemName(sub) : "Empty") << t << (sub ? BdItemId(sub) : 0) << t
            << (sub ? (int)IdByteAt(sub, 0x116) : 0) << t << 0 << std::endl;
      }
    } else if (item) {
      pushItem(loc, item);
      oss << loc << t << BdItemName(item) << t << BdItemId(item) << t << (int)IdByteAt(item, 0x116) << t << 0
          << std::endl;
    } else {
      oss << loc << t << "Empty" << t << 0 << t << 0 << t << 0 << std::endl;
    }
  };
  for (int i = 0; i < 21; ++i) {
    void* item = nullptr;
    Read(ci, std::size_t(0xd7c + i * 4), item);
    renderItem(OfEquipSlotName(i, newFormat), item, false);
  }
  for (int i = 0; i < 8; ++i) {
    void* item = nullptr;
    Read(ci, std::size_t(0xdd0 + i * 4), item);
    renderItem("General" + std::to_string(i + 1), item, true);
  }
  ULONGLONG coin = (ULONGLONG)IdDwordAt(ci, 0xb68) * 1000 + (ULONGLONG)IdDwordAt(ci, 0xb6c) * 100 +
                   (ULONGLONG)IdDwordAt(ci, 0xb70) * 10 + IdDwordAt(ci, 0xb74);
  oss << "General-Coin" << t << "Currency" << t << 0 << t << coin << t << 0 << std::endl;
  {
    void* item = BdCursorItem(ci);
    if (item) {
      renderItem("Held", item, true);
    } else {
      ULONGLONG ccoin = (ULONGLONG)IdDwordAt(ci, 0xb88) * 1000 + (ULONGLONG)IdDwordAt(ci, 0xb8c) * 100 +
                        (ULONGLONG)IdDwordAt(ci, 0xb90) * 10 + IdDwordAt(ci, 0xb94);
      if (ccoin != 0)
        oss << "Held" << t << "Currency" << t << 0 << t << ccoin << t << 0 << std::endl;
      else
        oss << "Held" << t << "Empty" << t << 0 << t << 0 << t << 0 << std::endl;
    }
  }
  const int personal = OfPersonalBankSlots();
  const int total = OfTotalBankSlots();
  for (int i = 0; i < total; ++i) {
    void* item = nullptr;
    Read(ci, std::size_t(0x20b4 + i * 4), item);
    const std::string loc = std::string(i < personal ? "Bank" : "SharedBank") +
                            std::to_string(i < personal ? i + 1 : i + 1 - personal);
    renderItem(loc, item, true);
  }
  ULONGLONG bcoin = (ULONGLONG)IdDwordAt(ci, 0xb78) * 1000 + (ULONGLONG)IdDwordAt(ci, 0xb7c) * 100 +
                    (ULONGLONG)IdDwordAt(ci, 0xb80) * 10 + IdDwordAt(ci, 0xb84);
  oss << "Bank-Coin" << t << "Currency" << t << 0 << t << bcoin << t << 0 << std::endl;
  return oss.str();
}
struct QeSkillName { int id; const char* name; };
constexpr QeSkillName kQeSkillNames[] = {
    {0, "1HBlunt"},
    {1, "1HSlashing"},
    {2, "2HBlunt"},
    {3, "2HSlashing"},
    {4, "Abjuration"},
    {5, "Alteration"},
    {6, "ApplyPoison"},
    {7, "Archery"},
    {8, "Backstab"},
    {9, "BindWound"},
    {10, "Bash"},
    {11, "Block"},
    {12, "BrassInstruments"},
    {13, "Channeling"},
    {14, "Conjuration"},
    {15, "Defense"},
    {16, "Disarm"},
    {17, "DisarmTraps"},
    {18, "Divination"},
    {19, "Dodge"},
    {20, "DoubleAttack"},
    {21, "DragonPunch"},
    {22, "DualWield"},
    {23, "EagleStrike"},
    {24, "Evocation"},
    {25, "FeignDeath"},
    {26, "FlyingKick"},
    {27, "Forage"},
    {28, "HandtoHand"},
    {29, "Hide"},
    {30, "Kick"},
    {31, "Meditate"},
    {32, "Mend"},
    {33, "Offense"},
    {34, "Parry"},
    {35, "PickLock"},
    {36, "1HPiercing"},
    {37, "Riposte"},
    {38, "RoundKick"},
    {39, "SafeFall"},
    {40, "SenseHeading"},
    {41, "Singing"},
    {42, "Sneak"},
    {43, "SpecializeAbjure"},
    {44, "SpecializeAlteration"},
    {45, "SpecializeConjuration"},
    {46, "SpecializeDivination"},
    {47, "SpecializeEvocation"},
    {48, "PickPockets"},
    {49, "StringedInstruments"},
    {50, "Swimming"},
    {51, "Throwing"},
    {52, "TigerClaw"},
    {53, "Tracking"},
    {54, "WindInstruments"},
    {55, "Fishing"},
    {56, "MakePoison"},
    {57, "Tinkering"},
    {58, "Research"},
    {59, "Alchemy"},
    {60, "Baking"},
    {61, "Tailoring"},
    {62, "SenseTraps"},
    {63, "Blacksmithing"},
    {64, "Fletching"},
    {65, "Brewing"},
    {66, "AlcoholTolerance"},
    {67, "Begging"},
    {68, "JewelryMaking"},
    {69, "Pottery"},
    {70, "PercussionInstruments"},
    {71, "Intimidation"},
    {72, "Berserking"},
    {73, "Taunt"},};
const char* QeSkillNameFor(int id) {
  for (const auto& s : kQeSkillNames)
    if (s.id == id) return s.name;
  return "Unknown";
}
std::string QeCharName(void* ci) {
  char buf[64] = {};
  if (ci) Read(ci, 0x02, buf);
  buf[63] = 0;
  return buf;
}
std::string QeBuildCharacterSection(void* self, void* ci) {
  const std::string t = "\t";
  std::ostringstream oss;
  oss << "Character" << t << "Name" << t << "LastName" << t << "Level" << t << "Class" << t << "Race" << t
      << "Gender" << t << "Deity" << t << "Guild" << t << "GuildRank" << t << "BaseSTR" << t << "BaseSTA" << t
      << "BaseCHA" << t << "BaseDEX" << t << "BaseINT" << t << "BaseAGI" << t << "BaseWIS" << std::endl;
  char lastBuf[71] = {};
  Read(ci, 0x42, lastBuf);
  lastBuf[70] = 0;
  std::string guildName = OfGuildName((short)IdWordAt(self, 0xa0));
  if (guildName.empty()) guildName = "None";
  oss << "Character" << t << QeCharName(ci) << t << lastBuf << t << IdWordAt(ci, 0x90) << t
      << (int)IdByteAt(ci, 0x8c) << t << IdWordAt(ci, 0x8a) << t << IdWordAt(ci, 0x88) << t << IdWordAt(ci, 0x134c)
      << t << guildName << t << (int)IdByteAt(ci, 0x1363) << t << IdWordAt(ci, 0xa0) << t << IdWordAt(ci, 0xa2)
      << t << IdWordAt(ci, 0xa4) << t << IdWordAt(ci, 0xa6) << t << IdWordAt(ci, 0xa8) << t << IdWordAt(ci, 0xaa)
      << t << IdWordAt(ci, 0xac) << std::endl;
  return oss.str();
}
std::string QeBuildSpellbookSection(void* ci, bool forUpload) {
  const std::string t = "\t";
  const BYTE myClass = IdByteAt(ci, 0x8c);
  std::ostringstream oss;
  oss << "Index" << t << "SpellId" << t << "Level" << t << "Name" << std::endl;
  for (int i = 0; i < 512; ++i) {
    const int spellId = IdWordAt(ci, std::size_t(0x732 + i * 2));
    if (spellId == 0 || spellId == 0xffff) continue;
    void* spell = SsSpellById(spellId);
    const int level = spell ? IdByteAt(spell, std::size_t(0x9c + myClass)) : -1;
    if (forUpload && level < 0) continue;
    const std::string name = spell ? SsSpellName(spell) : "Unknown";
    oss << i << t << spellId << t << level << t << QeSanitizeTsv(name.empty() ? "Unknown" : name) << std::endl;
  }
  return oss.str();
}
std::string QeBuildBody(void* self, void* ci, const std::string& inventoryText,
                        const std::vector<QeWalkedItem>& items, const std::array<BYTE, 228>& aaRanks) {
  const std::string t = "\t";
  std::ostringstream oss;
  oss << QeBuildCharacterSection(self, ci);
  oss << inventoryText;
  oss << "Location" << t << "Platinum" << t << "Gold" << t << "Silver" << t << "Copper" << t << "TotalCopper"
      << std::endl;
  auto coinRow = [&](const char* loc, DWORD plat, DWORD gold, DWORD silver, DWORD copper) {
    const ULONGLONG total = (ULONGLONG)plat * 1000 + (ULONGLONG)gold * 100 + (ULONGLONG)silver * 10 + copper;
    oss << loc << t << plat << t << gold << t << silver << t << copper << t << total << std::endl;
  };
  coinRow("General", IdDwordAt(ci, 0xb68), IdDwordAt(ci, 0xb6c), IdDwordAt(ci, 0xb70), IdDwordAt(ci, 0xb74));
  coinRow("Held", IdDwordAt(ci, 0xb88), IdDwordAt(ci, 0xb8c), IdDwordAt(ci, 0xb90), IdDwordAt(ci, 0xb94));
  coinRow("Bank", IdDwordAt(ci, 0xb78), IdDwordAt(ci, 0xb7c), IdDwordAt(ci, 0xb80), IdDwordAt(ci, 0xb84));
  oss << "Location" << t << "Name" << t << "ID" << t << "Count/Charges" << t << "UseType" << t << "Match"
      << std::endl;
  for (const auto& w : items) {
    void* item = w.item;
    if (!item) continue;
    const char* match = nullptr;
    int useType = -1;
    const BYTE itemType = IdByteAt(item, 0xb2);
    if (itemType == 0) {
      useType = IdByteAt(item, 0xfd); // Common.Skill (item-use type for common items)
      if (useType == 33)
        match = "ItemTypeKey";
      else if (useType == 39)
        match = "ItemTypeKey2";
      else if (useType == 12)
        match = "LockPick";
    }
    if (!match && QeNameLooksLikeKey(BdItemName(item))) match = "NameContainsKey";
    if (!match) continue;
    const int count = (itemType == 0) ? (int)IdByteAt(item, 0x116) : 1;
    oss << w.location << t << BdItemName(item) << t << BdItemId(item) << t << count << t << useType << t << match
        << std::endl;
  }
  oss << "SkillID" << t << "SkillName" << t << "Level" << std::endl;
  for (int i = 0; i < 74; ++i) oss << i << t << QeSkillNameFor(i) << t << IdWordAt(ci, std::size_t(0xba8 + i * 2)) << std::endl;
  oss << "AAIndex" << t << "Rank" << std::endl;
  for (int i = 0; i <= 227; ++i) oss << i << t << (int)aaRanks[(std::size_t)i] << std::endl;
  oss << QeBuildSpellbookSection(ci, false);
  oss << "Flag" << t << "Value" << std::endl;
  const DWORD charExp = IdDwordAt(ci, 0xd3c);
  char hexbuf[32];
  std::snprintf(hexbuf, sizeof(hexbuf), "0x%02x", (unsigned)(charExp & 0xFF));
  oss << "ExpansionsCharInfoHex" << t << hexbuf << std::endl;
  oss << "ExpansionsCharInfoDec" << t << charExp << std::endl;
  oss << "ExpansionKunark" << t << ((charExp & 0x01) ? 1 : 0) << std::endl;
  oss << "ExpansionVelious" << t << ((charExp & 0x02) ? 1 : 0) << std::endl;
  oss << "ExpansionLuclin" << t << ((charExp & 0x04) ? 1 : 0) << std::endl;
  oss << "ExpansionPlanesOfPower" << t << ((charExp & 0x08) ? 1 : 0) << std::endl;
  auto opFlag = [&](std::uintptr_t va) {
    int v = 0;
    const auto a = VA(va, 4);
    if (a) Read(reinterpret_cast<void*>(a), 0, v);
    return v != 0 ? 1 : 0;
  };
  oss << "OPExpansionInfoKunark" << t << opFlag(0x7cf1e8) << std::endl;
  oss << "OPExpansionInfoVelious" << t << opFlag(0x7cf1ec) << std::endl;
  oss << "OPExpansionInfoLuclin" << t << opFlag(0x7cf1f0) << std::endl;
  oss << "OPExpansionInfoPlanesOfPower" << t << opFlag(0x7cf1f4) << std::endl;
  oss << "AlternateAdvancementExperience" << t << IdDwordAt(ci, 0x1528) << std::endl;
  oss << "AlternateAdvancementUnspent" << t << IdWordAt(ci, 0x170a) << std::endl;
  oss << "AlternateAdvancementShareOfExpPercent" << t << (int)IdByteAt(ci, 0x152d) << std::endl;
  oss << "AnonymousState" << t << (int)IdByteAt(ci, 0x1361) << std::endl;
  void* actor = nullptr;
  Read(self, 0x84, actor);
  void* viewActor = nullptr;
  if (actor) Read(actor, 0, viewActor);
  if (actor && QeIsReadableRange(actor, 0x338 + 228) && viewActor && QeIsReadableRange(viewActor, 0x10)) {
    std::snprintf(hexbuf, sizeof(hexbuf), "0x%08x", (unsigned)IdDwordAt(viewActor, 0xc));
    oss << "SelfViewActorFlags" << t << hexbuf << std::endl;
  } else {
    oss << "SelfViewActorFlags" << t << "unavailable" << std::endl;
  }
  return oss.str();
}
struct QeUploadPayloads { std::string characterText; std::string spellbookText; };
QeUploadPayloads QeBuildUploadPayloads(void* self, void* ci, const std::array<BYTE, 228>& aaRanks) {
  const std::string t = "\t";
  std::ostringstream oss;
  oss << QeBuildCharacterSection(self, ci);
  oss << QeRenderInventory(ci, nullptr, false);
  oss << "AAIndex" << t << "Rank" << std::endl;
  for (int i = 0; i <= 227; ++i)
    if (aaRanks[(std::size_t)i] > 0) oss << i << t << (int)aaRanks[(std::size_t)i] << std::endl;
  oss << "SkillID" << t << "Value" << std::endl;
  for (int i = 0; i < 74; ++i) oss << i << t << IdWordAt(ci, std::size_t(0xba8 + i * 2)) << std::endl;
  std::string content = oss.str();
  content += "Checksum\t" + std::to_string(OfCrc32(content)) + "\n";
  QeUploadPayloads payloads;
  payloads.characterText = std::move(content);
  payloads.spellbookText = QeBuildSpellbookSection(ci, true);
  return payloads;
}
using QeChatLines = std::vector<std::pair<short, std::string>>;
constexpr int kQeNumPhases = 6; // #popflags 1..5, then /keys
constexpr const char* kQePhaseHeaders[kQeNumPhases] = {"PopFlags1Line", "PopFlags2Line", "PopFlags3Line",
                                                       "PopFlags4Line", "PopFlags5Line", "KeysLine"};
ULONGLONG constexpr kQeInitialWaitMs = 8000;
ULONGLONG constexpr kQePhaseWaitMs = 4000;
ULONGLONG constexpr kQeIdleMs = 2500;
ULONGLONG constexpr kQePhaseMaxMs = 12000;
struct QeCaptureState {
  bool active = false;
  int phase = 0;
  ULONGLONG idleDeadline = 0;
  ULONGLONG hardDeadline = 0;
  std::string filename;
  std::string body;
  std::array<QeChatLines, kQeNumPhases> phaseLines;
  std::string account;
  std::string sourceChar;
  std::string uploadCharacterText;
  std::string uploadSpellbookText;
};
QeCaptureState g_qeCapture;
void QeCaptureLine(const char* text, int chatColor) {
  if (!g_qeCapture.active || !text || !text[0]) return;
  const int idx = g_qeCapture.phase >= kQeNumPhases ? kQeNumPhases - 1 : g_qeCapture.phase;
  if (idx < 0) return;
  g_qeCapture.phaseLines[(std::size_t)idx].emplace_back((short)chatColor, std::string(text));
  g_qeCapture.idleDeadline = GetTickCount64() + kQeIdleMs;
}
bool QeWriteFile(const std::string& filename, const std::string& content) {
  std::ofstream file((SpellGameDirectory() / std::filesystem::path(filename)).string());
  if (!file) return false;
  file << content;
  file.close();
  return !file.fail();
}
void QeAppendCapturedSection(std::ostringstream& oss, const char* header, const QeChatLines* lines, bool queried,
                             const char* notQueriedNote, const char* noReplyNote) {
  const std::string t = "\t";
  oss << header << t << "Channel" << t << "Text" << std::endl;
  if (!queried) {
    oss << 0 << t << -1 << t << notQueriedNote << std::endl;
  } else if (!lines || lines->empty()) {
    oss << 0 << t << -1 << t << noReplyNote << std::endl;
  } else {
    int n = 1;
    for (const auto& line : *lines) oss << n++ << t << line.first << t << QeSanitizeTsv(line.second) << std::endl;
  }
}
std::string QeAppendServerRepliesAndChecksum(std::string content,
                                             const std::array<QeChatLines, kQeNumPhases>* phaseLines, bool queried) {
  std::ostringstream oss;
  for (int i = 0; i < kQeNumPhases; ++i) {
    const QeChatLines* lines = phaseLines ? &(*phaseLines)[(std::size_t)i] : nullptr;
    if (i < 5) {
      const std::string notQueried =
          "(server #popflags " + std::to_string(i + 1) + " not queried; local export. Run #export without 'local' to capture them.)";
      const std::string noReply =
          "(no #popflags " + std::to_string(i + 1) + " reply captured within the capture window)";
      QeAppendCapturedSection(oss, kQePhaseHeaders[i], lines, queried, notQueried.c_str(), noReply.c_str());
    } else {
      QeAppendCapturedSection(oss, kQePhaseHeaders[i], lines, queried,
                              "(/keys not run; local export. The Keys section above lists keys found in inventory.)",
                              "(no /keys reply captured; /keys may have opened a window instead of printing to chat. "
                              "The Keys section above lists keys found in inventory.)");
    }
  }
  content += oss.str();
  content += "Checksum\t" + std::to_string(OfCrc32(content)) + "\n";
  return content;
}
// ---- Vanguard importer upload (WinINet, worker thread) ----
struct QeUploadState { bool active = false; bool finished = false; std::string message; };
std::mutex g_qeUploadMutex;
QeUploadState g_qeUpload;
constexpr const char* kQeImporterHost = "vg.southerncodeworks.com";
constexpr INTERNET_PORT kQeImporterPort = 443;
constexpr const char* kQeImporterPath = "/upload";
constexpr const char* kQeBoundary = "----QuarmCharExporterBoundary7MA4YWxkTrZu0gW";
void QeFinishUpload(std::string message) {
  std::lock_guard<std::mutex> lock(g_qeUploadMutex);
  g_qeUpload.finished = true;
  g_qeUpload.message = std::move(message);
}
std::string QeReadAll(HINTERNET request) {
  std::string body;
  char buf[4096];
  DWORD read = 0;
  while (InternetReadFile(request, buf, sizeof(buf), &read) && read > 0) body.append(buf, read);
  return body;
}
std::string QeExtractImporterErrors(const std::string& html) {
  const std::size_t marker = html.find("The submission could not be accepted.");
  if (marker == std::string::npos) return "";
  const std::size_t listEnd = html.find("</ul>", marker);
  std::string joined;
  std::size_t pos = marker;
  for (int count = 0; count < 4; ++count) {
    const std::size_t li = html.find("<li>", pos);
    const std::size_t liEnd = (li == std::string::npos) ? std::string::npos : html.find("</li>", li);
    if (li == std::string::npos || liEnd == std::string::npos ||
        (listEnd != std::string::npos && liEnd > listEnd))
      break;
    const std::string text = html.substr(li + 4, liEnd - li - 4);
    std::string clean;
    bool inTag = false;
    for (char ch : text) {
      if (ch == '<') inTag = true;
      if (!inTag) clean += ch;
      if (ch == '>') inTag = false;
    }
    auto replaceAll = [&clean](const char* from, const char* to) {
      const std::string needle(from);
      std::size_t at = 0;
      while ((at = clean.find(needle, at)) != std::string::npos) {
        clean.replace(at, needle.size(), to);
        at += std::string(to).size();
      }
    };
    replaceAll("&amp;", "&");
    replaceAll("&quot;", "\"");
    replaceAll("&#039;", "'");
    replaceAll("&lt;", "<");
    replaceAll("&gt;", ">");
    if (!joined.empty()) joined += " ";
    joined += clean;
    pos = liEnd + 5;
  }
  return joined;
}
std::string QeExtractCsrfToken(const std::string& html) {
  const std::size_t namePos = html.find("_token");
  if (namePos == std::string::npos) return "";
  const std::size_t valuePos = html.find("value=", namePos);
  if (valuePos == std::string::npos) return "";
  const std::size_t quote = html.find('"', valuePos);
  if (quote == std::string::npos || quote + 1 >= html.size()) return "";
  const std::size_t end = html.find('"', quote + 1);
  if (end == std::string::npos) return "";
  return html.substr(quote + 1, end - quote - 1);
}
void QeAppendPart(std::string* body, const char* name, const char* filename, const std::string* value) {
  *body += "--";
  *body += kQeBoundary;
  *body += "\r\nContent-Disposition: form-data; name=\"";
  *body += name;
  *body += '"';
  if (filename) {
    *body += "; filename=\"";
    *body += filename;
    *body += "\"\r\nContent-Type: text/plain";
  }
  *body += "\r\n\r\n";
  if (value) *body += *value;
  *body += "\r\n";
}
void QeDoUpload(std::string accountName, std::string characterText, std::string spellbookText,
                std::string popflagsText, std::string keysText, std::string characterFilename,
                std::string spellbookFilename, std::string popflagsFilename, std::string keysFilename) {
  HINTERNET session = InternetOpenA("QuarmChar-Exporter/1.0", INTERNET_OPEN_TYPE_DIRECT, nullptr, nullptr, 0);
  if (!session) {
    QeFinishUpload("QuarmChar-Exporter: upload FAILED (could not open network session).");
    return;
  }
  DWORD timeoutMs = 15000;
  InternetSetOptionA(session, INTERNET_OPTION_CONNECT_TIMEOUT, &timeoutMs, sizeof(timeoutMs));
  InternetSetOptionA(session, INTERNET_OPTION_SEND_TIMEOUT, &timeoutMs, sizeof(timeoutMs));
  InternetSetOptionA(session, INTERNET_OPTION_RECEIVE_TIMEOUT, &timeoutMs, sizeof(timeoutMs));
  std::string result;
  HINTERNET connect = InternetConnectA(session, kQeImporterHost, kQeImporterPort, nullptr, nullptr,
                                       INTERNET_SERVICE_HTTP, 0, 0);
  if (!connect) {
    result = "QuarmChar-Exporter: upload FAILED (could not connect to importer at " +
             std::string(kQeImporterHost) + ").";
  } else {
    std::string token;
    HINTERNET getReq = HttpOpenRequestA(connect, "GET", kQeImporterPath, "HTTP/1.1", nullptr, nullptr,
                                        INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_RELOAD | INTERNET_FLAG_SECURE, 0);
    if (getReq) {
      if (HttpSendRequestA(getReq, nullptr, 0, nullptr, 0)) token = QeExtractCsrfToken(QeReadAll(getReq));
      InternetCloseHandle(getReq);
    }
    if (token.empty()) {
      result = "QuarmChar-Exporter: upload FAILED (importer form did not return a CSRF token).";
    } else {
      std::string body;
      QeAppendPart(&body, "_token", nullptr, &token);
      QeAppendPart(&body, "account_name", nullptr, &accountName);
      QeAppendPart(&body, "character_export", characterFilename.c_str(), &characterText);
      QeAppendPart(&body, "spellbook_export", spellbookFilename.c_str(), &spellbookText);
      if (!popflagsText.empty()) QeAppendPart(&body, "popflags_export", popflagsFilename.c_str(), &popflagsText);
      if (!keysText.empty()) QeAppendPart(&body, "keys_export", keysFilename.c_str(), &keysText);
      body += "--";
      body += kQeBoundary;
      body += "--\r\n";
      std::string headers = "Content-Type: multipart/form-data; boundary=";
      headers += kQeBoundary;
      HINTERNET postReq = HttpOpenRequestA(connect, "POST", kQeImporterPath, "HTTP/1.1", nullptr, nullptr,
                                           INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_RELOAD | INTERNET_FLAG_SECURE, 0);
      if (!postReq) {
        result = "QuarmChar-Exporter: upload FAILED (could not open importer request).";
      } else if (!HttpSendRequestA(postReq, headers.c_str(), static_cast<DWORD>(headers.size()),
                                   const_cast<char*>(body.data()), static_cast<DWORD>(body.size()))) {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "%lu", GetLastError());
        result = std::string("QuarmChar-Exporter: upload FAILED (send error ") + buf + ").";
      } else {
        const std::string response = QeReadAll(postReq);
        if (response.find("awaiting GM review") != std::string::npos ||
            response.find("submitted successfully") != std::string::npos) {
          result = "QuarmChar-Exporter: uploaded to Vanguard importer for account '" + accountName +
                   "' (awaiting GM review).";
        } else if (const std::string errors = QeExtractImporterErrors(response); !errors.empty()) {
          result = "QuarmChar-Exporter: importer rejected the upload: " + errors;
        } else {
          char statusBuf[64] = "";
          DWORD status = 0;
          DWORD statusSize = sizeof(statusBuf);
          if (HttpQueryInfoA(postReq, HTTP_QUERY_STATUS_CODE, statusBuf, &statusSize, nullptr))
            status = std::strtoul(statusBuf, nullptr, 10);
          char buf[160];
          std::snprintf(buf, sizeof(buf), "%lu", status);
          result = std::string("QuarmChar-Exporter: upload FAILED (importer HTTP ") + buf +
                   "). Verify the account name exists on Vanguard.";
        }
      }
      if (postReq) InternetCloseHandle(postReq);
    }
    InternetCloseHandle(connect);
  }
  InternetCloseHandle(session);
  QeFinishUpload(result);
}
bool QeStartUpload(std::string accountName, std::string characterText, std::string spellbookText,
                   std::string popflagsText, std::string keysText, std::string characterFilename,
                   std::string spellbookFilename, std::string popflagsFilename, std::string keysFilename) {
  {
    std::lock_guard<std::mutex> lock(g_qeUploadMutex);
    if (g_qeUpload.active) return false;
    g_qeUpload.active = true;
    g_qeUpload.finished = false;
    g_qeUpload.message.clear();
  }
  std::thread([accountName = std::move(accountName), characterText = std::move(characterText),
               spellbookText = std::move(spellbookText), popflagsText = std::move(popflagsText),
               keysText = std::move(keysText), characterFilename = std::move(characterFilename),
               spellbookFilename = std::move(spellbookFilename), popflagsFilename = std::move(popflagsFilename),
               keysFilename = std::move(keysFilename)]() mutable {
    QeDoUpload(std::move(accountName), std::move(characterText), std::move(spellbookText),
               std::move(popflagsText), std::move(keysText), std::move(characterFilename),
               std::move(spellbookFilename), std::move(popflagsFilename), std::move(keysFilename));
  }).detach();
  return true;
}
void QePollUpload() {
  std::string message;
  {
    std::lock_guard<std::mutex> lock(g_qeUploadMutex);
    if (!g_qeUpload.active || !g_qeUpload.finished) return;
    message = g_qeUpload.message;
    g_qeUpload.active = false;
    g_qeUpload.finished = false;
    g_qeUpload.message.clear();
  }
  if (!message.empty()) SsPrint(message);
}
void QeSendPhaseCommand(int phase) {
  if (phase < 5) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "#popflags %d", phase + 1);
    CbSendSayHidden(buf);
  } else {
    SubmitHudCommand("/keys");
  }
}
void QeFinalizeCapture() {
  QeCaptureState cap = g_qeCapture;
  g_qeCapture.active = false;
  g_qeCapture.phaseLines = {};
  const std::string content = QeAppendServerRepliesAndChecksum(cap.body, &cap.phaseLines, true);
  std::size_t totalLines = 0;
  for (const auto& phase : cap.phaseLines) totalLines += phase.size();
  if (QeWriteFile(cap.filename, content))
    SsPrint("Export written to " + cap.filename + " (" + std::to_string(totalLines) +
            " server line(s) captured: #popflags 1-5 + /keys)");
  else
    SsPrint("Export FAILED to write " + cap.filename);
  if (!cap.account.empty()) {
    std::string popflagsText;
    for (int tier = 0; tier < 5; ++tier) {
      popflagsText += "#popflags " + std::to_string(tier + 1) + "\n";
      for (const auto& line : cap.phaseLines[(std::size_t)tier]) popflagsText += QeSanitizeTsv(line.second) + "\n";
      popflagsText += "\n";
    }
    std::string keysText;
    for (const auto& line : cap.phaseLines[5]) keysText += QeSanitizeTsv(line.second) + "\n";
    std::string charFile = QeSanitizeFilename(cap.sourceChar);
    if (charFile.empty()) charFile = "character";
    if (QeStartUpload(cap.account, std::move(cap.uploadCharacterText), std::move(cap.uploadSpellbookText),
                      std::move(popflagsText), std::move(keysText), charFile + "-Quarmy.txt",
                      charFile + "-Spellbook.txt", charFile + "-PopFlags.txt", charFile + "-Keys.txt"))
      SsPrint("Uploading export to Vanguard importer for account '" + cap.account + "'...");
    else
      SsPrint("QuarmChar-Exporter: an upload is already in progress; skipping upload for '" + cap.account + "'.");
  }
}
void QePollCapture() {
  if (!g_qeCapture.active) return;
  const ULONGLONG now = GetTickCount64();
  if (now < g_qeCapture.idleDeadline && now < g_qeCapture.hardDeadline) return;
  if (g_qeCapture.phase >= kQeNumPhases - 1) {
    QeFinalizeCapture();
    return;
  }
  ++g_qeCapture.phase;
  g_qeCapture.idleDeadline = now + kQePhaseWaitMs;
  g_qeCapture.hardDeadline = now + kQePhaseMaxMs;
  QeSendPhaseCommand(g_qeCapture.phase);
}
void QePrintUsage() {
  SsPrint("#export ................ full export + capture server #popflags 1-5 and /keys replies");
  SsPrint("#export <account> ...... same + upload to the Vanguard importer for that account");
  SsPrint("#export local .......... full export, no server query (instant)");
  SsPrint("#export local <name> ... same, but write to <name>.txt");
  SsPrint("Output: <CharName>-Export.txt in the game directory (keys, all skills, all AAs, spellbook, flags)");
}
bool QeHandleExport(const std::vector<std::string>& args) {
  // args = tokens after #export
  bool local = false;
  std::string nameToken;
  for (const auto& tok : args) {
    if (hud::LowerAscii(tok) == "local") {
      local = true;
    } else if (nameToken.empty()) {
      nameToken = tok;
    } else {
      QePrintUsage();
      return true;
    }
  }
  if (hud::LowerAscii(nameToken) == "help") {
    QePrintUsage();
    return true;
  }
  void* self = SsSelfEnt();
  void* ci = SsCharInfo();
  if (!InGame() || !self || !ci) {
    SsPrint("QuarmChar-Exporter: not in game yet (no character loaded).");
    return true;
  }
  if (g_qeCapture.active) {
    SsPrint("QuarmChar-Exporter: an export is already capturing server replies; wait a few seconds.");
    return true;
  }
  std::vector<QeWalkedItem> items;
  const std::string inventoryText = QeRenderInventory(ci, &items, true);
  const std::array<BYTE, 228> aaRanks = QeSnapshotAARanks(self);
  const std::string body = QeBuildBody(self, ci, inventoryText, items, aaRanks);
  const std::string account = local ? std::string() : nameToken;
  const std::string fileToken = local ? nameToken : std::string();
  std::string base = QeSanitizeFilename(fileToken);
  if (base.empty()) base = QeCharName(ci) + "-Export" + P10HostTag();
  const std::string filename = base + ".txt";
  if (local) {
    const std::string content = QeAppendServerRepliesAndChecksum(body, nullptr, false);
    if (QeWriteFile(filename, content))
      SsPrint("Export written to " + filename);
    else
      SsPrint("Export FAILED to write " + filename);
    return true;
  }
  std::string uploadAccount;
  std::string uploadCharText;
  std::string uploadSpellText;
  if (!account.empty()) {
    QeUploadPayloads payloads = QeBuildUploadPayloads(self, ci, aaRanks);
    uploadAccount = account;
    uploadCharText = std::move(payloads.characterText);
    uploadSpellText = std::move(payloads.spellbookText);
  }
  SsPrint("Exporting... querying server #popflags 1-5, then /keys (replies are captured into the file)");
  if (g_qeCapture.active) {
    SsPrint("QuarmChar-Exporter: an export is already capturing server replies; wait a few seconds.");
    return true;
  }
  const ULONGLONG now = GetTickCount64();
  g_qeCapture.active = true;
  g_qeCapture.phase = 0;
  g_qeCapture.idleDeadline = now + kQeInitialWaitMs;
  g_qeCapture.hardDeadline = now + kQePhaseMaxMs;
  g_qeCapture.filename = filename;
  g_qeCapture.body = body;
  g_qeCapture.phaseLines = {};
  g_qeCapture.account = std::move(uploadAccount);
  g_qeCapture.sourceChar = QeCharName(ci);
  g_qeCapture.uploadCharacterText = std::move(uploadCharText);
  g_qeCapture.uploadSpellbookText = std::move(uploadSpellText);
  QeSendPhaseCommand(0);
  return true;
}
void QeTick() {
  QePollCapture();
  QePollUpload();
}


void HudPrintCommandHelp() {
  SsPrint("- - - Gusto commands (most also work as /gusto <cmd>) - - -");
  SsPrint("/gusto [menu|options] .... toggle the Gusto menu");
  SsPrint("/gusto status ............. dump settings/status");
  SsPrint("/gusto version ............ print version");
  SsPrint("/gusto cycle <what> ....... cycle targets: npc|pc|corpse|nearestnpc|nearestpc");
  SsPrint("/gusto exp ................ exp/hour tracker status");
  SsPrint("/gusto chatwindow ......... chat window options");
  SsPrint("/gusto sounds|tellsound|invitesound ... notification sound options");
  SsPrint("/gusto emoti|emoticon|emoticons|emotes ... emote/sound insert options");
  SsPrint("Chat and windows:");
  SsPrint("/timestamp <0-3> .......... chat timestamps: 0 off, 1 long, 2 short, 3 short+secs");
  SsPrint("/abbreviatedchat (/abc) ... <0|1|2> 0 off, 1 chat only, 2 chat+log");
  SsPrint("/classchatcolors (/clc) ... [on|off|toggle|status] class tags in chat");
  SsPrint("/classicclasses (/cc) ..... toggle classic class titles (50+ threshold)");
  SsPrint("/zealinput (/zinput) ...... toggle Zeal native chat-input enhancements");
  SsPrint("/tellwindows .............. toggle tell windows");
  SsPrint("/rt ....................... reply to the last teller (focused tell window)");
  SsPrint("/tellconsent /replyconsent . consent reply helpers");
  SsPrint("/consentclerics|monks|rogues  consent-triggers for those classes");
  SsPrint("/autoconsent [on|off|toggle|all|group|status]  auto-grant consent");
  SsPrint("/autoraidinvite (/ari) <pw|off>  raid-invite tells matching the password");
  SsPrint("/optchat <rs|gs|rsgs> <msg>  send to raid/group whichever you are in");
  SsPrint("/alarm set #m#s | halt .... countdown alarm");
  SsPrint("/timer <deciseconds> ...... hold the last hotbutton visually pressed (10 = 1s)");
  SsPrint("/tooltipall ............... alt shows tooltips for all containers");
  SsPrint("/ttimer (/tooltiptimer) ... <ms> native tooltip hover delay");
  SsPrint("/mouseover ................ on|off|width|height [px]|shiftscroll always|smart");
  SsPrint("/spellid [on|off] ......... show spell ID in spell info");
  SsPrint("Crosstalk (cross-server chat/tells):");
  SsPrint("/ct <message> ............. send to Crosstalk (also /gusto ct, /xt)");
  SsPrint("/gusto ct on|off|toggle|status|relay <host:port>|server <short|auto>");
  SsPrint("/ctjoin <host> <port> ..... set/persist the Crosstalk relay");
  SsPrint("/tell <server>:<name> <msg>  cross-server tell (reply works too)");
  SsPrint("/ct @<server>:<name> <msg> . cross-server tell via Crosstalk");
  SsPrint("Combat, movement, targeting:");
  SsPrint("/melody (/mel) <gems...> .. bard twist: gem/item steps, optional delay");
  SsPrint("/stopsong ................. stop current song (desync guard)");
  SsPrint("/autofire (/af) [on|off] .. ranged auto-fire toggle");
  SsPrint("/follow [zeal on|off|distance <n>]  auto-follow patches");
  SsPrint("/autostand [spellbook] .... auto-stand on cast / spellbook open");
  SsPrint("/drag, /sit ............... corpse drag / sit stand (native + Gusto handling)");
  SsPrint("/autoaaswitch <low> <high>|off  AA exp share switch thresholds");
  SsPrint("/targetprevious ........... target the previous target");
  SsPrint("/assistbar, /raidbars ..... assist bar / raid bars [on|off|status...]");
  SsPrint("/targetring ............... target ring options");
  SsPrint("/buffpos <x> <y> .......... buff panel position");
  SsPrint("/resetexp ................. reset exp/hour tracker");
  SsPrint("Spells, gear, bags:");
  SsPrint("/spelleffects (/spellfx) .. nosprites|list|bard <0-3>|classic|default|buff|heal <mode>|lookup <name>|override ...");
  SsPrint("/spellset (/ss) ........... save|load|delete <name>|list|test");
  SsPrint("/showhelm (/helm) [on|off]  show/hide helm");
  SsPrint("/locktogglebagslot <0-8> .. lock toggle-containers to a bag slot (0 = off)");
  SsPrint("/bandolier (/band,/bd) .... save|load|delete <name>|list|bag <1-8>");
  SsPrint("/singleclick [bag #] ...... Shift/Ctrl single-click move to give/trade/craft windows");
  SsPrint("/sortgroup (/sg) [n1 n2] .. sort group alpha, or swap members n1/n2");
  SsPrint("/tooltipall ............... (see Chat) all-container tooltips");
  SsPrint("Raid:");
  SsPrint("/raidmove (/rm) [group] ... move current target to raid group");
  SsPrint("/raidmoves <name> <group|lead> [...] | stop   queued raid moves 1/s");
  SsPrint("/raidpromote (/rp) ........ promote current target to raid leader");
  SsPrint("Loot:");
  SsPrint("/lootall [count] .......... loot all (or up to count) from target corpse");
  SsPrint("/linkall, /lootlast, /lootctrl  loot link/last-item/ctrl-right-click options");
  SsPrint("/hidecorpse (/hc) ......... hide looted corpses");
  SsPrint("/protect .................. protected-items list/value options");
  SsPrint("Files and export:");
  SsPrint("/outputfile (/output,/out)  inventory|spellbook|quarmy|popflags|raidlist [filename]");
  SsPrint("/outputfile format <0|1> .. export format (0 classic labels, 1 new labels)");
  SsPrint("/outputfile hidepopflags|popflagsoncamp  toggles");
  SsPrint("#export (/export) ......... full Quarm->Vanguard export: [account] upload, [local [name]] file only");
  SsPrint("Misc:");
  SsPrint("/loc [noprint] ............ your location (noprint logs it only)");
  SsPrint("/log [on|off|<text>] ...... toggle file log or write text to it");
  SsPrint("/shownames [raid] <off|1-7>  name display level; raid = separate raid level");
  SsPrint("/map, /minimap, /camera, /fcd  map/camera/float-damage toggles");
  SsPrint("/triggers ................. chat trigger lines options");
  SsPrint("/tag, /pipe ............... shared tags / named-pipe data (see /gusto pipes status)");
  SsPrint("/pipedelay|pipeverbose|pipespells|pipeconsider  pipe options");
  SsPrint("Keybinds: Options > Keyboard — Zeal binds live there too: Toggle all containers,");
  SsPrint("  SlowMoveRight/Left, cycle targets, pet commands, AutoFire, map/nameplate toggles,");
  SsPrint("  Buy/Sell stack, tell-window closes, loot target, assist, range attack, auto-inventory.");
}

void HfsTick() {
  static void* lastSelf = nullptr;
  void* self = SsSelfEnt();
  if (self != lastSelf) { // Zeal InitUI: initial visibility update
    lastSelf = self;
    if (self && HfsEnabled()) HfsUpdateVisibility();
  }
  if (g_hfsPendingTick && GetTickCount64() >= g_hfsPendingTick) {
    g_hfsPendingTick = 0;
    HfsCheckAndUpdate();
  }
}









std::string IdCxTextAt(void* wnd, std::size_t off) { return TellCxTextFrom(wnd, off); } // CXSTR at wnd+off
void IdCxSetAt(void* wnd, std::size_t off, const std::string& s) {
  if (wnd) ZealCxSet(static_cast<BYTE*>(wnd) + off, s.c_str());
}
void IdCxAppendAt(void* wnd, std::size_t off, const std::string& s) {
  if (wnd) ZealCxAppend(static_cast<BYTE*>(wnd) + off, s.c_str());
}
void* IdWndManager() {
  void* m = nullptr;
  const auto a = VA(0x809db4, sizeof(void*));
  if (a) Read(reinterpret_cast<void*>(a), 0, m);
  return m;
}
bool IdKeyStateByte(std::size_t off) {
  void* mgr = IdWndManager();
  return mgr && IdByteAt(mgr, off) != 0;
}
int IdGetAbility(void* ci, int aaId) {
  if (!ci || aaId < 1 || aaId > 226) return 0;
  using Fn = int(__thiscall*)(void*, int);
  static Fn fn = nullptr;
  static bool tried = false;
  if (!tried) { tried = true; fn = reinterpret_cast<Fn>(VA(0x4c3fb0, 5)); }
  return fn ? fn(ci, aaId) : 0;
}
bool IdIsClothCaster(void* ci) {
  if (!ci) return false;
  const int cls = (int)IdByteAt(ci, 0x8c);
  return cls == 12 || cls == 13 || cls == 14 || cls == 11;
}
void* IdGetBuff(void* ci, WORD slot) {
  if (!ci) return nullptr;
  using Fn = void*(__thiscall*)(void*, WORD);
  static Fn fn = nullptr;
  static bool tried = false;
  if (!tried) { tried = true; fn = reinterpret_cast<Fn>(VA(0x4c465a, 5)); }
  return fn ? fn(ci, slot) : nullptr;
}
short IdCalcAffectChange(void* ci, void* spell, BYTE casterLevel, BYTE effectIndex) {
  if (!ci || !spell) return 0;
  const DWORD spellId = IdDwordAt(spell, 0x00);
  if (spellId == 742 && IdByteAt(spell, std::size_t(0x8a + effectIndex)) == 0) {
    const int level = casterLevel > 43 ? (int)casterLevel - 43 : 0;
    return (short)(315 + 10 * level);
  }
  using Fn = short(__thiscall*)(void*, void*, BYTE, BYTE, void*);
  static Fn fn = nullptr;
  static bool tried = false;
  if (!tried) { tried = true; fn = reinterpret_cast<Fn>(VA(0x4c657d, 5)); }
  return fn ? fn(ci, spell, casterLevel, effectIndex, nullptr) : 0;
}
short IdCalcSpellDuration(void* ci, void* spell, BYTE casterLevel) {
  if (!ci || !spell) return 0;
  using Fn = short(__thiscall*)(void*, void*, BYTE, BYTE);
  static Fn fn = nullptr;
  static bool tried = false;
  if (!tried) { tried = true; fn = reinterpret_cast<Fn>(VA(0x4ca746, 5)); }
  return fn ? fn(ci, spell, casterLevel, (BYTE)0) : 0;
}
bool IdIsBardSong(void* spell) {
  if (!spell) return false;
  const BYTE lv = IdByteAt(spell, 0x9c + 8);
  return lv != 0 && lv != 0xff;
}
bool IdInstrumentModdable(void* spell, BYTE effect) {
  if (!IdIsBardSong(spell)) return false;
  switch (effect) {
    case 0: case 1: case 2: case 3: case 4: case 5: case 6: case 7: case 8: case 9: case 10:
    case 24: case 46: case 47: case 48: case 49: case 50: case 55: case 59: case 78: case 111:
      return true;
    case 15: {
      const bool durFormula = IdDwordAt(spell, 0x20) == 0;
      const BYTE tt = IdByteAt(spell, 0x96);
      const BYTE st = IdByteAt(spell, 0x87);
      return durFormula && tt != 0x0d && tt != 0x14 && st == 0;
    }
    default:
      return false;
  }
}
std::string IdClassNameShort(int classId) {
  int modified = classId;
  if (modified > 16 && modified < 32) modified -= 16;
  const char* s = nullptr;
  switch (modified) {
    case 1: s = "WAR"; break;
    case 2: s = "CLR"; break;
    case 3: s = "PAL"; break;
    case 4: s = "RNG"; break;
    case 5: s = "SHD"; break;
    case 6: s = "DRU"; break;
    case 7: s = "MNK"; break;
    case 8: s = "BRD"; break;
    case 9: s = "ROG"; break;
    case 10: s = "SHM"; break;
    case 11: s = "NEC"; break;
    case 12: s = "WIZ"; break;
    case 13: s = "MAG"; break;
    case 14: s = "ENC"; break;
    case 15: s = "BST"; break;
    case 16: s = "Banker"; break;
    case 32: s = "Merchant"; break;
    default: s = "Unknown"; break;
  }
  std::string result = s;
  if (classId > 16 && classId < 32) result += " GuildMaster";
  return result;
}
std::string IdRaceNameShort(int raceId) {
  switch (raceId) {
    case 1: return "HUM";
    case 2: return "BAR";
    case 3: return "ERU";
    case 4: return "ELF";
    case 5: return "HIE";
    case 6: return "DEF";
    case 7: return "HEF";
    case 8: return "DWF";
    case 9: return "TRL";
    case 10: return "OGR";
    case 11: return "HFL";
    case 12: return "GNM";
    case 128: return "IKS";
    case 130: return "VAH";
    default: return "UNK";
  }
}
std::string IdDeityName(int deityId) {
  switch (deityId) {
    case 140: case 396: return "Agnostic";
    case 201: return "Bertoxxulous";
    case 202: return "Brell Serilis";
    case 203: return "Cazic-Thule";
    case 204: return "Erollisi Marr";
    case 205: return "Bristlebane";
    case 206: return "Innoruuk";
    case 207: return "Karana";
    case 208: return "Mithaniel Marr";
    case 209: return "Prexus";
    case 210: return "Quellious ";
    case 211: return "Rallos Zek";
    case 212: return "Rodcet Nife";
    case 213: return "Solusek Ro";
    case 214: return "The Tribunal";
    case 215: return "Tunare";
    case 216: return "Veeshan";
    default: return "UNK";
  }
}
int IdEffectRequiredLevel(const void* item) {
  if (!item || IdByteAt(item, 0xb2) != 0) return 0;
  const BYTE skill = IdByteAt(item, 0xfd);
  if (skill == 21 || skill == 42 || skill == 20) return 0;
  const WORD spellEx = IdWordAt(item, 0x10a);
  if (spellEx < 1 || spellEx >= 4000) return 0;
  switch (IdByteAt(item, 0xfb)) {
    case 0: case 4: case 5:
      return (int)IdByteAt(item, 0xff);
    default:
      return 0;
  }
}
// --- embedded spell_info.txt (RCDATA id 1) ---
const std::vector<std::string>& IdSpellInfoLines() {
  static std::vector<std::string> lines;
  static bool loaded = false;
  if (loaded) return lines;
  loaded = true;
  HMODULE ownMod = nullptr;
  GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                     reinterpret_cast<LPCWSTR>(&IdSpellInfoLines), &ownMod);
  HRSRC r = ownMod ? FindResourceW(ownMod, MAKEINTRESOURCEW(1), MAKEINTRESOURCEW(10)) : nullptr;
  if (r) {
    HGLOBAL h = LoadResource(ownMod, r);
    const void* data = h ? LockResource(h) : nullptr;
    const DWORD sz = data ? SizeofResource(ownMod, r) : 0;
    if (data && sz) {
      std::string blob(static_cast<const char*>(data), sz);
      std::size_t start = 0;
      while (start <= blob.size()) {
        const std::size_t nl = blob.find('\n', start);
        if (nl == std::string::npos) { lines.push_back(blob.substr(start)); break; }
        std::string line = blob.substr(start, nl - start);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(line);
        start = nl + 1;
      }
    }
  }
  return lines;
}
std::string IdGetSpellInfo(int spellId) {
  const auto& lines = IdSpellInfoLines();
  return (spellId >= 0 && spellId < (int)lines.size()) ? lines[spellId] : std::string();
}
bool IdIsFixedLevelSpell(int spellId) {
  return (spellId >= 1252 && spellId <= 1266) || spellId == 3999;
}
int IdCastingLevelBonus(void* ci) {
  if (!ci) return 0;
  const int rank = IdGetAbility(ci, 94);
  return rank > 0 ? (rank * 2 - 1) : 0;
}
int IdGetCastingLevel(void* ci, void* spell, const void* item) {
  if (!ci) return 0;
  if (item && IdByteAt(item, 0xb2) == 0) {
    const int castingLevel = (int)IdByteAt(item, 0x115);
    if (castingLevel > 0) {
      if (IdByteAt(item, 0xfd) == 21 && spell && IdIsFixedLevelSpell((int)IdDwordAt(spell, 0)))
        return castingLevel;
      if (IdByteAt(item, 0xfb) == 2)
        return castingLevel;
    }
  }
  return (int)IdWordAt(ci, 0x90) + IdCastingLevelBonus(ci);
}
short IdCalcEffectAtLevel(std::string& valueStr, void* ci, void* spell, BYTE castingLevel, BYTE effectIndex,
                          int bardModifier = 10) {
  valueStr.clear();
  if (!ci || !spell) return 0;
  const BYTE effect = IdByteAt(spell, std::size_t(0x8a + effectIndex));
  short value = IdCalcAffectChange(ci, spell, castingLevel, effectIndex);
  if (bardModifier > 10 && IdInstrumentModdable(spell, effect))
    value = (short)(value * bardModifier / 10);
  char buf[64];
  switch (effect) {
    case 1:
      if (value >= 0 && IdIsClothCaster(ci)) value /= 3;
      else value /= 4;
      std::snprintf(buf, sizeof(buf), "%d", std::abs((int)value));
      break;
    case 3:
      std::snprintf(buf, sizeof(buf), "%d%%", std::abs((int)value));
      break;
    case 11:
      if (value > 100) value -= 100;
      else if (value > 0) value = (short)(100 - value);
      std::snprintf(buf, sizeof(buf), "%d%%", std::abs((int)value));
      break;
    case 21:
      std::snprintf(buf, sizeof(buf), "(%g seconds)", value * 1.0 / 1000.0);
      break;
    case 118:
      value = (short)(value * 10);
      std::snprintf(buf, sizeof(buf), "%d%%", (int)value);
      break;
    case 119:
      std::snprintf(buf, sizeof(buf), "%d%%", (int)value);
      break;
    default:
      std::snprintf(buf, sizeof(buf), "%d", std::abs((int)value));
      break;
  }
  valueStr = buf;
  return value;
}
int IdMaxBardModifier(void* ci) {
  if (!ci) return 36;
  return 36 + IdGetAbility(ci, 192);
}
std::string IdCopperToAll(unsigned long long copper) {
  char buf[96];
  std::snprintf(buf, sizeof(buf), "%llup %llug %llus %lluc", copper / 1000, (copper % 1000) / 100,
                (copper % 100) / 10, copper % 10);
  return buf;
}
void IdAppendEffectDescription(std::string& line, void* ci, void* spell, BYTE casterLevel, BYTE effectIndex) {
  if (!ci || !spell) return;
  const BYTE highest = (BYTE)(65 + IdCastingLevelBonus(ci));
  BYTE minLevel = 0, maxLevel = 0;
  if (IdIsFixedLevelSpell((int)IdDwordAt(spell, 0))) {
    minLevel = casterLevel;
    maxLevel = casterLevel;
  } else {
    minLevel = 0xff;
    for (int i = 1; i <= 15; ++i) {
      const BYTE lv = IdByteAt(spell, std::size_t(0x9c + i));
      if (lv > 0 && lv < minLevel) minLevel = lv;
    }
    if (minLevel == 0xff) minLevel = 1;
    short value = IdCalcAffectChange(ci, spell, minLevel, effectIndex);
    for (int lvl = (int)minLevel + 1; lvl <= (int)highest; ++lvl) {
      if (IdCalcAffectChange(ci, spell, (BYTE)lvl, effectIndex) == value)
        minLevel = (BYTE)lvl;
      else
        break;
    }
    value = IdCalcAffectChange(ci, spell, minLevel, effectIndex);
    maxLevel = minLevel;
    for (int lvl = (int)minLevel + 1; lvl <= (int)highest; ++lvl) {
      const short testValue = IdCalcAffectChange(ci, spell, (BYTE)lvl, effectIndex);
      if (testValue != value) {
        maxLevel = (BYTE)lvl;
        value = testValue;
      }
    }
  }
  std::string minStr;
  IdCalcEffectAtLevel(minStr, ci, spell, minLevel, effectIndex);
  if (maxLevel == minLevel) {
    line += minStr;
  } else {
    std::string maxStr;
    IdCalcEffectAtLevel(maxStr, ci, spell, maxLevel, effectIndex);
    char buf[256];
    std::snprintf(buf, sizeof(buf), "%s (L%d) to %s (L%d)", minStr.c_str(), (int)minLevel, maxStr.c_str(), (int)maxLevel);
    line += buf;
  }
}
void IdFixEffectLine(std::string& line, void* ci, void* spell, BYTE casterLevel, BYTE effectIndex) {
  const BYTE effect = IdByteAt(spell, std::size_t(0x8a + effectIndex));
  char buf[128];
  switch (effect) {
    case 1: {
      const short base = IdShortAt(spell, std::size_t(0x2e + effectIndex * 2));
      if (base < 0)
        std::snprintf(buf, sizeof(buf), "  %d: Decrease AC by ", (int)effectIndex + 1);
      else if (ci && IdIsClothCaster(ci))
        std::snprintf(buf, sizeof(buf), "  %d: Increase AC for Cloth Casters by ", (int)effectIndex + 1);
      else
        std::snprintf(buf, sizeof(buf), "  %d: Increase AC by ", (int)effectIndex + 1);
      line = buf;
      IdAppendEffectDescription(line, ci, spell, casterLevel, effectIndex);
      break;
    }
    case 11: {
      const short base = IdShortAt(spell, std::size_t(0x2e + effectIndex * 2));
      const short mx = IdShortAt(spell, std::size_t(0x46 + effectIndex * 2));
      if (base < 100 || (mx > 0 && mx < 100))
        std::snprintf(buf, sizeof(buf), "  %d: Decrease Attack Speed by ", (int)effectIndex + 1);
      else
        std::snprintf(buf, sizeof(buf), "  %d: Increase Attack Speed by ", (int)effectIndex + 1);
      line = buf;
      IdAppendEffectDescription(line, ci, spell, casterLevel, effectIndex);
      break;
    }
    default:
      break;
  }
}
void IdAddValueAtLevel(std::string& line, void* ci, void* spell, int level, int bardModifier = 10, bool isBuff = false) {
  if (!spell || level <= 0 || !ci) return;
  const bool isEffect = line.rfind("  ", 0) == 0;
  const bool isDuration = line.rfind("Duration:", 0) == 0;
  const bool isDetrimental = IdByteAt(spell, 0x87) == 0;
  if (!isEffect && !isDuration) return;
  if (isDuration) {
    const short ticks = IdCalcSpellDuration(ci, spell, (BYTE)level);
    if (ticks > 0 && !isBuff) {
      char buf[96];
      std::snprintf(buf, sizeof(buf), "<c \"#c0c000\"> [%d ticks @ L%d]</c>", (int)ticks, level);
      line += buf;
    }
    return;
  }
  // Manual equivalent of Zeal's regex search for the leading effect index.
  std::size_t p = 0;
  while (p < line.size() && line[p] == ' ') ++p;
  int effectNumber = -1;
  {
    std::size_t q = p;
    long v = 0;
    bool any = false;
    while (q < line.size() && line[q] >= '0' && line[q] <= '9') { v = v * 10 + (line[q] - '0'); ++q; any = true; }
    if (any && q < line.size() && line[q] == ':') effectNumber = (int)v;
  }
  if (effectNumber < 0) return;
  const int effectIndex = effectNumber - 1;
  if (effectIndex < 0 || effectIndex > 11) return;
  IdFixEffectLine(line, ci, spell, (BYTE)level, (BYTE)effectIndex);
  const bool hasLevelRange = line.find("(L") != std::string::npos;
  const BYTE effect = IdByteAt(spell, std::size_t(0x8a + effectIndex));
  std::string value1, value2;
  char buf[256];
  if (isBuff) {
    if (!isDetrimental && (hasLevelRange || IdInstrumentModdable(spell, effect))) {
      IdCalcEffectAtLevel(value1, ci, spell, (BYTE)level, (BYTE)effectIndex, bardModifier);
      std::snprintf(buf, sizeof(buf), "<c \"#c0c000\"> [%s]</c>", value1.c_str());
      line += buf;
    }
  } else if (IdInstrumentModdable(spell, effect)) {
    IdCalcEffectAtLevel(value1, ci, spell, (BYTE)level, (BYTE)effectIndex, 10);
    IdCalcEffectAtLevel(value2, ci, spell, (BYTE)level, (BYTE)effectIndex, IdMaxBardModifier(ci));
    if (hasLevelRange)
      std::snprintf(buf, sizeof(buf), "<c \"#c0c000\"> [%s-%s @ L%d]</c>", value1.c_str(), value2.c_str(), level);
    else
      std::snprintf(buf, sizeof(buf), "<c \"#c0c000\"> [%s-%s]</c>", value1.c_str(), value2.c_str());
    line += buf;
  } else if (hasLevelRange) {
    IdCalcEffectAtLevel(value1, ci, spell, (BYTE)level, (BYTE)effectIndex);
    std::snprintf(buf, sizeof(buf), "<c \"#c0c000\"> [%s @ L%d]</c>", value1.c_str(), level);
    line += buf;
  }
}
std::string IdSpellClassLevels(const void* item, const std::string& original) {
  if (IdByteAt(item, 0xb2) != 0 || IdByteAt(item, 0xfd) != 0x14) return original;
  const int spellId = (int)IdWordAt(item, 0x10a);
  if (spellId < 1 || spellId >= 4000) return original;
  void* spell = SsSpellById(spellId);
  if (!spell) return original;
  const WORD classes = IdWordAt(item, 0x10c);
  std::string result = "Class: ";
  char buf[64];
  for (int i = 1; i <= 15; ++i) {
    const unsigned int classBit = 1u << (i - 1);
    if ((classes & classBit) == 0) continue;
    const int classLevel = (int)IdByteAt(spell, std::size_t(0x9c + i));
    std::snprintf(buf, sizeof(buf), " %s (%d)", IdClassNameShort(i).c_str(), classLevel);
    result += buf;
  }
  return result;
}
void IdApplyRestrictionHighlight(void* ci, std::string& s) {
  if (!ci) return;
  std::string search;
  if (s.rfind("Class: ", 0) == 0)
    search = IdClassNameShort((int)IdByteAt(ci, 0x8c));
  else if (s.rfind("Race: ", 0) == 0)
    search = IdRaceNameShort((int)IdWordAt(ci, 0x8a));
  else if (s.rfind("Deity: ", 0) == 0)
    search = IdDeityName((int)IdWordAt(ci, 0x134c));
  else
    return;
  const auto colon = s.find(':');
  if (colon == std::string::npos) return;
  s.insert(colon, "</c>");
  const bool pass = s.find(search) != std::string::npos || s.find("ALL") != std::string::npos;
  s = std::string(pass ? "<c \"#00FF00\">" : "<c \"#FF4040\">") + s;
}
void IdApplySpellInfo(void* ci, const void* item, std::string& s) {
  if (IdByteAt(item, 0xb2) == 0 && IdByteAt(item, 0xfd) != 0x14 && IdByteAt(item, 0x114) > 1 &&
      IdByteAt(item, 0x114) < 5) {
    const BYTE effectType = IdByteAt(item, 0xfb);
    const WORD spellEx = IdWordAt(item, 0x10a);
    if (effectType >= 0 && effectType <= 5 && spellEx > 0 && spellEx < 4000) {
      const int effectLevelReq = IdEffectRequiredLevel(item);
      char buf[128];
      if (effectType == 0 && s.find(" (Combat)") != std::string::npos) {
        s = std::string("Combat ") + s.substr(0, s.find(" (Combat)"));
        if (effectLevelReq > 1) {
          std::snprintf(buf, sizeof(buf), " (Level %d)", effectLevelReq);
          s += buf;
        }
      } else if (effectType == 2 && s.find("Effect: Haste (Worn)") != std::string::npos) {
        std::snprintf(buf, sizeof(buf), "Effect: Haste: +%d%%", (int)IdByteAt(item, 0x115) + 1);
        s = buf;
      } else if (effectType == 1 && s.find("Casting Time:") != std::string::npos) {
        if (effectLevelReq > 1) {
          std::snprintf(buf, sizeof(buf), "Level: %d. ", effectLevelReq);
          s.insert(s.find("Casting Time:"), buf);
        }
      } else if (effectType == 4 && s.find("(Must Equip") != std::string::npos) {
        if (effectLevelReq > 1) {
          std::snprintf(buf, sizeof(buf), "Level: %d. ", effectLevelReq);
          s.insert(s.find("(Must Equip") + 1, buf);
        }
      } else if (effectType == 5 && s.find("Casting Time:") != std::string::npos) {
        if (effectLevelReq > 1) {
          std::snprintf(buf, sizeof(buf), "Level: %d. ", effectLevelReq);
          s.insert(s.find("Casting Time:"), buf);
        }
        s.insert(s.find("Casting Time:"), "Can Equip. ");
      }
    }
  }
  if (IdByteAt(item, 0xb2) == 0 && IdByteAt(item, 0xfd) == 0x14 && s.rfind("Class: ", 0) == 0)
    s = IdSpellClassLevels(item, s);
}
void IdApplyInstrumentModifiers(const void* item, std::string& s) {
  const bool cond = (IdByteAt(item, 0xb2) == 0 && IdWordAt(item, 0x162) != 0 && IdWordAt(item, 0x164) > 10 &&
                     s.ends_with("Instruments")) ||
                    s.ends_with("Instrument Types");
  if (!cond) return;
  const int modifier = ((int)IdWordAt(item, 0x164) - 10) * 10;
  char buf[64];
  std::snprintf(buf, sizeof(buf), ": %d%%", modifier);
  s += buf;
}
void IdApplyWeaponRatio(const void* item, std::string& s) {
  const int damage = (int)IdByteAt(item, 0xfa);
  const int delay = (int)IdByteAt(item, 0xf9);
  if (damage <= 0 || delay <= 0) return;
  char buf[64];
  if (s.rfind("Bane DMG: ", 0) == 0) {
    const float ratio = (damage + (int)IdByteAt(item, 0x140)) / (float)delay;
    std::snprintf(buf, sizeof(buf), " (%.3f)", (double)ratio);
    s += buf;
    return;
  }
  std::size_t pos = s.find("DMG: ");
  if (pos != std::string::npos) {
    pos = s.find(" ", pos + 5);
    pos = (pos == std::string::npos) ? s.length() : pos;
    const float ratio = (float)damage / (float)delay;
    std::snprintf(buf, sizeof(buf), " (%.3f)", (double)ratio);
    s.insert(pos, buf);
  }
}
void IdApplyMealTime(const void* item, std::string& s) {
  if (IdByteAt(item, 0xb2) != 0) return;
  const BYTE skill = IdByteAt(item, 0xfd);
  if (skill != 0xe && skill != 0xf) return;
  static const char* kSuffixes[] = {" snack.", " meal.", " feast!", " meal!", " wetter.", " drink.", " drink!"};
  for (const char* suffix : kSuffixes) {
    if (s.ends_with(suffix)) {
      char buf[64];
      std::snprintf(buf, sizeof(buf), " (%d)", IdIntAt(item, 0x124));
      s += buf;
      return;
    }
  }
}
bool IdEnhancedSpellInfoEnabled() {
  bool v = true;
  { Guard guard; v = cfg.enhancedSpellInfo; }
  return v;
}
void IdAppendItemFocusInfo(void* wnd, const void* item) {
  if (!IdEnhancedSpellInfoEnabled() || !wnd || !SsReadPtrAt(wnd, 0x144) || !item ||
      IdByteAt(item, 0xb2) != 0 || !SsSelfEnt())
    return;
  const int focusId = (int)IdWordAt(item, 0x166);
  if (focusId < 1 || focusId >= 4000) return;
  void* spell = SsSpellById(focusId);
  const std::string focusName = spell ? SsSpellName(spell) : std::string();
  if (focusName.empty()) return;
  const std::string desc = IdGetSpellInfo(focusId);
  if (desc.empty()) return;
  const std::string br = "<BR>";
  IdCxAppendAt(wnd, 0x144, br + "<c \"#ff7eff\">" + focusName + ":</c>" + br);
  for (auto& line : SsSplitText(desc, "^")) {
    const char* prefix = line.rfind("  ", 0) == 0 ? "&nbsp;&nbsp;" : (line.rfind(" 1", 0) == 0 ? "&nbsp;" : nullptr);
    if (prefix) IdCxAppendAt(wnd, 0x144, std::string(prefix) + line + br);
  }
}
void IdAppendItemEffectInfo(void* wnd, const void* item) {
  if (!IdEnhancedSpellInfoEnabled() || !wnd || !SsReadPtrAt(wnd, 0x144) || !item ||
      IdByteAt(item, 0xb2) != 0 || !SsSelfEnt())
    return;
  void* ci = SsCharInfo();
  if (!ci) return;
  const int spellId = (int)IdWordAt(item, 0x10a);
  if (spellId < 1 || spellId >= 4000) return;
  void* spell = SsSpellById(spellId);
  if (!spell) return;
  const BYTE skill = IdByteAt(item, 0xfd);
  const BYTE effectType = IdByteAt(item, 0xfb);
  const bool isScroll = skill == 0x14;
  const bool isProc = skill != 0x14 && effectType == 0;
  const bool isWorn = skill != 0x14 && effectType == 2;
  const bool isClick = skill != 0x14 && (effectType == 1 || effectType == 4 || effectType == 3 || effectType == 5);
  if (!(isScroll || isProc || isWorn || isClick)) return;
  const std::string desc = IdGetSpellInfo(spellId);
  if (desc.empty()) return;
  const bool detrimental = IdByteAt(spell, 0x87) == 0;
  const std::string br = "<BR>";
  IdCxAppendAt(wnd, 0x144, br);
  const int level = IdGetCastingLevel(ci, spell, item);
  if (!isScroll) {
    char buf[96];
    std::snprintf(buf, sizeof(buf), "Effect casting level: %d%s", level, br.c_str());
    IdCxAppendAt(wnd, 0x144, buf);
  }
  for (auto& line : SsSplitText(desc, "^")) {
    if (line.rfind("Skill:", 0) == 0 || line.rfind("Mana Cost:", 0) == 0 ||
        line.rfind("Classes:", 0) == 0 || line.empty())
      continue;
    if ((isClick || isProc || isWorn) && line.rfind("Cast Time:", 0) == 0) continue;
    if ((isProc || isWorn) && line.rfind("Range:", 0) == 0) continue;
    if (!isScroll && line.rfind("Recast Time:", 0) == 0) continue;
    if (line.rfind("Resist:", 0) == 0 && !detrimental) continue;
    if (isWorn && (line.rfind("Target:", 0) == 0 || line.rfind("Duration:", 0) == 0)) continue;
    IdAddValueAtLevel(line, ci, spell, level);
    if (line.rfind("  ", 0) == 0) line = "&nbsp;&nbsp;" + line + br;
    else if (line.rfind(" 1", 0) == 0) line = "&nbsp;" + line + br;
    else line += br;
    IdCxAppendAt(wnd, 0x144, line);
  }
}
void IdUpdateSetItemText(void* wnd, const void* item) {
  if (!item || !wnd || !SsReadPtrAt(wnd, 0x144)) return;
  void* ci = SsCharInfo();
  const std::string br = "<BR>";
  auto strings = SsSplitText(IdCxTextAt(wnd, 0x144), br);
  IdCxSetAt(wnd, 0x144, "");
  for (auto& s : strings) {
    IdApplySpellInfo(ci, item, s);
    IdApplyInstrumentModifiers(item, s);
    IdApplyWeaponRatio(item, s);
    IdApplyMealTime(item, s);
    IdApplyRestrictionHighlight(ci, s);
    s += br;
    IdCxAppendAt(wnd, 0x144, s);
  }
  if (IdByteAt(item, 0xb0) != 0)
    IdCxAppendAt(wnd, 0x144, "Value: " + IdCopperToAll((unsigned long long)IdDwordAt(item, 0xc0)) + br);
  IdAppendItemEffectInfo(wnd, item);
  IdAppendItemFocusInfo(wnd, item);
}
std::string IdTargetTypeString(int targetType) {
  const char* type = nullptr;
  switch (targetType) {
    case 3: case 41: type = "Group"; break;
    case 4: type = "Area of effect (Point blank)"; break;
    case 5: type = "Single"; break;
    case 6: type = "Self"; break;
    case 8: type = "Area of effect (Targeted)"; break;
    case 9: type = "Animal"; break;
    case 10: type = "Undead"; break;
    case 14: type = "Pet"; break;
    case 16: type = "Plant"; break;
    default: break;
  }
  if (!type) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "Target: Unknown (%d)", targetType);
    return buf;
  }
  return std::string("Target: ") + type;
}
void IdAppendSpellId(void* wnd, int spellId) {
  bool show = false;
  { Guard guard; show = cfg.showSpellId; }
  if (show && wnd && SsReadPtrAt(wnd, 0x144)) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "Spell ID: %d<BR>", spellId);
    IdCxAppendAt(wnd, 0x144, buf);
  }
}
bool IdUpdateSetSpellTextEnhanced(void* wnd, int spellId, bool buff) {
  if (!IdEnhancedSpellInfoEnabled() || !wnd || !SsReadPtrAt(wnd, 0x144) || !SsSelfEnt()) return false;
  void* ci = SsCharInfo();
  if (!ci || spellId < 1 || spellId >= 4000 || !SsSpellMgr()) return false;
  void* spell = SsSpellById(spellId);
  if (!spell) return false;
  const bool isDetrimental = IdByteAt(spell, 0x87) == 0;
  int level = IdGetCastingLevel(ci, spell, nullptr);
  int bardModifier = 10;
  if (buff && !isDetrimental) {
    const int maxBuffs = ZealMaxBuffs(ci);
    for (int i = 0; i < maxBuffs; ++i) {
      void* b = IdGetBuff(ci, (WORD)i);
      if (b && (int)IdWordAt(b, 4) == spellId) {
        level = (int)IdByteAt(b, 1);
        bardModifier = (int)IdByteAt(b, 2);
        break;
      }
    }
  }
  const std::string desc = IdGetSpellInfo(spellId);
  if (desc.empty()) return false;
  const std::string br = "<BR>";
  IdCxSetAt(wnd, 0x144, "");
  for (auto& line : SsSplitText(desc, "^")) {
    if (line.rfind("Resist:", 0) == 0 && !isDetrimental) continue;
    IdAddValueAtLevel(line, ci, spell, level, bardModifier, buff);
    line += br;
    IdCxAppendAt(wnd, 0x144, line);
  }
  return true;
}
void IdUpdateSetSpellText(void* wnd, int spellId, bool buff) {
  if (IdUpdateSetSpellTextEnhanced(wnd, spellId, buff)) {
    IdAppendSpellId(wnd, spellId);
    return;
  }
  if (!SsSpellMgr() || spellId < 1 || spellId >= 4000 || !wnd || !SsReadPtrAt(wnd, 0x144)) return;
  void* spell = SsSpellById(spellId);
  if (!spell) return;
  const std::string br = "<BR>";
  IdCxAppendAt(wnd, 0x144, IdTargetTypeString((int)IdByteAt(spell, 0x96)) + br);
  const BYTE resist = IdByteAt(spell, 0x89);
  if (resist >= 0 && resist < 6) {
    static const char* kResist[] = {"Unresistable", "Magic", "Fire", "Cold", "Poison", "Disease"};
    IdCxAppendAt(wnd, 0x144, std::string("Resist: ") + kResist[resist] + br);
  }
  if (IdByteAt(spell, 0x87) == 0) IdCxAppendAt(wnd, 0x144, std::string("Detrimental") + br);
  const BYTE loc = IdByteAt(spell, 0x99);
  if (loc > 0 && loc < 3)
    IdCxAppendAt(wnd, 0x144, std::string("Location: ") + (loc == 1 ? "Outdoors" : "Dungeons") + br);
  IdAppendSpellId(wnd, spellId);
}
// --- item cache + pool windows ---
std::map<int, std::array<std::uint8_t, 0x178>> g_idItemCache;
std::vector<void*> g_idPoolWindows;
void* g_idMouseoverWindow = nullptr;
bool g_idWindowsReady = false;
void IdAddToCache(const void* item) {
  if (!item || IdByteAt(item, 0xb2) != 0) return;
  std::array<std::uint8_t, 0x178> copy{};
  SIZE_T got = 0;
  if (ReadProcessMemory(GetCurrentProcess(), item, copy.data(), copy.size(), &got) && got == copy.size())
    g_idItemCache[(int)IdWordAt(item, 0xb4)] = copy;
}
void* IdItemWndGlobal() { return ZealWindowPtr(0x63d5e0); }
void IdSetItemWndGlobal(void* wnd) {
  const auto a = VA(0x63d5e0, sizeof(void*));
  if (a) SsWriteMemAt(reinterpret_cast<void*>(a), &wnd, sizeof(void*));
}
bool IdMoWindowValid(void* wnd) {
  if (!wnd) return false;
  void* tbl = nullptr;
  if (!Read(wnd, 0, tbl) || !tbl) return false;
  const auto defVa = VA(0x5e5a98, sizeof(void*));
  if (!defVa || tbl != reinterpret_cast<void*>(defVa)) return false;
  // Windows created mid-zone-transition can have the right vtable but
  // uninitialized children; SetItem on those jumps through garbage.
  void* desc = nullptr;
  void* icon = nullptr;
  if (!Read(wnd, 0x134, desc) || !desc) return false;
  if (!Read(wnd, 0x13c, icon) || !icon) return false;
  return true;
}
void IdWndCallSlot(void* wnd, std::size_t off) {
  if (!IdMoWindowValid(wnd)) return; // stale/freed window (zone transition): never call through it
  if (!wnd) return;
  void* tbl = SsReadPtrAt(wnd, 0);
  void* fn = tbl ? SsReadPtrAt(tbl, off) : nullptr;
  if (fn) reinterpret_cast<void(__thiscall*)(void*)>(fn)(wnd);
}
void IdWndActivate(void* wnd) { IdWndCallSlot(wnd, 0x104); }
void IdWndDeactivate(void* wnd) { IdWndCallSlot(wnd, 0x88); }
bool IdWndIsVisible(const void* wnd) { return wnd && IdByteAt(wnd, 0x50) != 0; }
bool IdWndIsActivated(const void* wnd) { return wnd && IdByteAt(wnd, 0x140) != 0; }
void* IdCreateDisplayWindow() {
  void* heap = nullptr;
  { const auto a = VA(0x80b420, sizeof(void*)); if (a) Read(reinterpret_cast<void*>(a), 0, heap); }
  if (!heap) return nullptr;
  void* wnd = HeapAlloc(heap, 0, 0x23c);
  if (!wnd) return nullptr;
  std::memset(wnd, 0, 0x23c);
  {
    using CtorFn = void(__fastcall*)(void*, int, void*);
    static CtorFn fn = nullptr;
    static bool tried = false;
    if (!tried) { tried = true; fn = reinterpret_cast<CtorFn>(VA(0x423331, 5)); }
    if (fn) fn(wnd, 0, nullptr);
  }
  void* desc = SsReadPtrAt(wnd, 0x134);
  void* icon = SsReadPtrAt(wnd, 0x13c);
  const BYTE one = 1;
  SsWriteMemAt(static_cast<BYTE*>(wnd) + 0x28, &one, 1);
  SsWriteMemAt(static_cast<BYTE*>(wnd) + 0x29, &one, 1);
  if (desc) {
    SsWriteMemAt(static_cast<BYTE*>(wnd) + 0x20, &desc, sizeof(void*));
    SsWriteMemAt(static_cast<BYTE*>(desc) + 0x24, &icon, sizeof(void*));
    SsWriteMemAt(static_cast<BYTE*>(desc) + 0x28, &one, 1);
    SsWriteMemAt(static_cast<BYTE*>(desc) + 0x29, &one, 1);
  }
  if (icon) {
    SsWriteMemAt(static_cast<BYTE*>(icon) + 0x28, &one, 1);
    SsWriteMemAt(static_cast<BYTE*>(icon) + 0x29, &one, 1);
  }
  return wnd;
}
void* IdGetAvailableWindow(int itemId) {
  if (itemId >= 0) {
    for (void* w : g_idPoolWindows) {
      if (IdMoWindowValid(w) && IdWndIsVisible(w) && IdByteAt(w, 0x230) != 0 &&
          (int)IdWordAt(w, std::size_t(0x14c + 0xb4)) == itemId)
        return w;
    }
  }
  for (void* w : g_idPoolWindows)
    if (IdMoWindowValid(w) && !IdWndIsVisible(w)) return w;
  for (auto it = g_idPoolWindows.rbegin(); it != g_idPoolWindows.rend(); ++it)
    if (IdMoWindowValid(*it)) return *it;
  return nullptr;
}
// ItemDisplay icon click -> post the item link into Gusto Chat input
// instead of the game's focused (native Main Chat) edit. Arms on
// button-down inside an ItemDisplay icon rect, inserts on release
// inside it, and consumes both messages when armed.
bool IconLinkClick(float x, float y, UINT message) {
  static std::string pendingLink;
  static Button pendingRect{};
  auto tryHit = [&](void* wnd, std::string& linkOut, Button& rectOut) -> bool {
    if (!wnd || !IdMoWindowValid(wnd) || !IdWndIsVisible(wnd) || IdByteAt(wnd, 0x230) == 0) return false;
    // Icon child's own Location is all-zero (piece-positioned; its
    // screen rect comes from GetScreenRect parent walks). Use the
    // stats window body instead: parent Location rect inset below the
    // title bar (close/min buttons stay clickable), which contains
    // the item picture at its top-right (2026-12-24 live dump).
    const int l = IdIntAt(wnd, 0x30), tt = IdIntAt(wnd, 0x34), r = IdIntAt(wnd, 0x38), bb = IdIntAt(wnd, 0x3c);
    if (r <= l || bb <= tt + 40) return false;
    float sx = 1.f, sy = 1.f;
    if (window && hudViewW > 0 && hudViewH > 0) {
      RECT cr{};
      if (GetClientRect(window, &cr) && cr.right > 0 && cr.bottom > 0) {
        sx = hudViewW / float(cr.right);
        sy = hudViewH / float(cr.bottom);
      }
    }
    rectOut = {float(l) * sx, float(tt + 40) * sy, float(r - l) * sx, float(bb - tt - 40) * sy, 0};
    if (!Inside(x, y, rectOut)) return false;
    const int id = IdWordAt(wnd, std::size_t(0x14c + 0xb4));
    if (!id) return false;
    char nameBuf[64]{};
    Read(wnd, std::size_t(0x14c), nameBuf);
    nameBuf[63] = '\0';
    const std::string nm(nameBuf);
    char idbuf[16]{};
    snprintf(idbuf, sizeof(idbuf), "%07d", id);
    linkOut = std::string(1, '\x12') + idbuf + (nm.empty() ? std::string() : " " + nm) + std::string(1, '\x12');
    return true;
  };
  if (message == WM_LBUTTONDOWN || message == WM_LBUTTONDBLCLK) {
    pendingLink.clear();
    std::string link;
    Button rect{};
    bool hit = tryHit(g_idMouseoverWindow, link, rect);
    if (!hit) hit = tryHit(IdItemWndGlobal(), link, rect);
    if (!hit)
      for (void* w : g_idPoolWindows)
        if (tryHit(w, link, rect)) { hit = true; break; }
    if (hit) {
      pendingLink = link;
      pendingRect = rect;
      ownedLeft = true;
      blockLeftUntil = GetTickCount64() + 250;
    }
    return hit;
  }
  if (message == WM_LBUTTONUP) {
    if (pendingLink.empty()) return false;
    const bool inside = Inside(x, y, pendingRect);
    std::string link = pendingLink;
    pendingLink.clear();
    if (inside) AdvInsertIntoChatInput(link);
    return true;
  }
  return false;
}
void IdDestroyDisplayWindow(void* wnd) {
  if (!wnd) return;
  const auto defVa = VA(0x5e5a98, sizeof(void*));
  void* tbl = SsReadPtrAt(wnd, 0);
  if (defVa && tbl != reinterpret_cast<void*>(defVa)) return; // stale/freed window: drop only
  if (IdWndIsVisible(wnd)) IdWndDeactivate(wnd);
  void* fn = tbl ? SsReadPtrAt(tbl, 4) : nullptr;
  if (fn) reinterpret_cast<void(__thiscall*)(void*, bool)>(fn)(wnd, true);
}
void IdEnsureWindows();
void MoInitUiRest();
void IdDestroyWindows() {
  MoCleanUi();
  for (void* w : g_idPoolWindows) IdDestroyDisplayWindow(w);
  g_idPoolWindows.clear();
  IdDestroyDisplayWindow(g_idMouseoverWindow);
  g_idMouseoverWindow = nullptr;
  g_idItemCache.clear();
  g_idWindowsReady = false;
}
void IdEnsureWindows() {
  if (g_idWindowsReady) return;
  if (!InGame() || !SsCharInfo() || !SsSelfEnt() || !IdItemWndGlobal()) return;
  // Creating ItemDisplay windows during the zone transition races the game's
  // own UI teardown/build and yields malformed windows (crash on first
  // SetItem). Wait for the UI to settle.
  if (g_moZoneTick && GetTickCount64() - g_moZoneTick < 1500) return;
  g_idMouseoverWindow = IdCreateDisplayWindow();
  if (g_idMouseoverWindow) {
    const DWORD zero = 0;
    SsWriteMemAt(static_cast<BYTE*>(g_idMouseoverWindow) + 0x11c, &zero, 4);
  }
  for (int i = 0; i < 5; ++i) {
    void* wnd = IdCreateDisplayWindow();
    if (!wnd) break;
    g_idPoolWindows.push_back(wnd);
    const DWORD magic = 0x19;
    SsWriteMemAt(static_cast<BYTE*>(wnd) + 0x11c, &magic, 4);
    IdCxSetAt(wnd, 0x120, "ZealItemDisplay" + std::to_string(i));
    void* tbl = SsReadPtrAt(wnd, 0);
    void* loadFn = tbl ? SsReadPtrAt(tbl, 0xfc) : nullptr;
    if (loadFn) reinterpret_cast<void(__fastcall*)(void*, int)>(loadFn)(wnd, 0);
  }
  if (g_idMouseoverWindow && !g_idPoolWindows.empty()) {
    std::array<std::uint8_t, 16> rect{};
    SIZE_T got = 0;
    if (ReadProcessMemory(GetCurrentProcess(), static_cast<BYTE*>(g_idPoolWindows.back()) + 0x30,
                          rect.data(), rect.size(), &got))
      SsWriteMemAt(static_cast<BYTE*>(g_idMouseoverWindow) + 0x30, rect.data(), rect.size());
  }
  if (g_idMouseoverWindow) {
    g_idWindowsReady = true;
    MoInitUiRest();
  }
}
// Stale-trampoline guard: our detour trampolines for SetItem/SetSpell chain
// into eqw trampolines in a heap pool that EQW rebuilds on zone-in. Calling
// the stored original after a rebuild jumps into reused pool memory and
// crashes (fault in heap, called from MoShowItem/MoShowSpell). Snapshot the
// eqw trampoline's first bytes at install; validate before explicit calls.
struct CdOrigSnap { void* tramp = nullptr; void* eqwTramp = nullptr; BYTE bytes[16] = {}; bool have = false; };
CdOrigSnap g_snapSetItem, g_snapSetSpell;
void CdSnapshotOne(CdOrigSnap& s, void* trampoline) {
  s = {};
  if (!trampoline) return;
  s.tramp = trampoline;
  BYTE hdr[5] = {};
  SIZE_T got = 0;
  if (!ReadProcessMemory(GetCurrentProcess(), trampoline, hdr, 5, &got) || got < 5) return;
  if (hdr[0] != 0xE9) return; // direct stolen-prologue trampoline: no eqw chain, always safe
  std::int32_t rel = 0;
  std::memcpy(&rel, hdr + 1, 4);
  s.eqwTramp = static_cast<BYTE*>(trampoline) + 5 + rel;
  if (ReadProcessMemory(GetCurrentProcess(), s.eqwTramp, s.bytes, 16, &got) && got == 16) s.have = true;
}
void CdInitSnapshots() {
  CdSnapshotOne(g_snapSetItem, reinterpret_cast<void*>(originalSetItem));
  CdSnapshotOne(g_snapSetSpell, reinterpret_cast<void*>(originalSetSpell));
}
bool CdOrigStale(const CdOrigSnap& s) {
  if (!s.have || !s.eqwTramp) return false;
  BYTE cur[16] = {};
  SIZE_T got = 0;
  if (!ReadProcessMemory(GetCurrentProcess(), s.eqwTramp, cur, 16, &got) || got < 16) return true;
  return std::memcmp(cur, s.bytes, 16) != 0;
}
void __fastcall IdSetItemHook(void* wnd, int unused, void* item, bool show) {
  if (originalSetItem) originalSetItem(wnd, unused, item, show);
  IdAddToCache(item);
  IdUpdateSetItemText(wnd, item);
}
void __fastcall IdSetSpellHook(void* wnd, int unused, int spellId, bool show, int unknown) {
  const bool buff = !show;
  if (!show) {
    bool enhanced = true;
    { Guard guard; enhanced = cfg.enhancedSpellInfo; }
    show = enhanced;
  }
  if (originalSetSpell) originalSetSpell(wnd, unused, spellId, show, unknown);
  IdUpdateSetSpellText(wnd, spellId, buff);
}
void __cdecl IdInspectItemHook(void* item) {
  void* def = IdItemWndGlobal();
  void* wnd = item ? IdGetAvailableWindow((int)IdWordAt(item, 0xb4)) : IdGetAvailableWindow(-1);
  if (!wnd) {
    if (originalMsgInspectItem) originalMsgInspectItem(item);
    return;
  }
  IdSetItemWndGlobal(wnd);
  if (IdWndIsVisible(wnd)) IdWndDeactivate(wnd);
  if (originalMsgInspectItem) originalMsgInspectItem(item);
  IdSetItemWndGlobal(def);
}
using IdInvSlotLButtonFn = int(__thiscall*)(void*, int, int, unsigned int);
int __fastcall IdInvSlotLButtonUpHook(void* wnd, int unused, int mouseX, int mouseY, unsigned int flags) {
  (void)unused;
  void* def = IdItemWndGlobal();
  const DWORD isActive = IdDwordAt(wnd, 0x120);
  void* invSlot = SsReadPtrAt(wnd, 0x118);
  void* item = invSlot ? SsReadPtrAt(invSlot, 0x10) : nullptr;
  if (isActive && invSlot && item) {
    void* disp = IdGetAvailableWindow((int)IdWordAt(item, 0xb4));
    if (disp) IdSetItemWndGlobal(disp);
  }
  void* cur = IdItemWndGlobal();
  if (cur && IdWndIsVisible(cur)) IdWndDeactivate(cur);
  int result = 0;
  {
    static IdInvSlotLButtonFn fn = nullptr;
    static bool tried = false;
    if (!tried) { tried = true; fn = reinterpret_cast<IdInvSlotLButtonFn>(VA(0x5a7b10, 5)); }
    if (fn) result = fn(wnd, mouseX, mouseY, flags);
  }
  IdSetItemWndGlobal(def);
  HfsOnSlotClicked(wnd); // Zeal ui_hide_fake_slots pack-slot click trigger (post-original)
  (void)result;
  return result;
}
int IdAltDown() { return IdKeyStateByte(0x57) ? 1 : 0; }
int __fastcall IdCastSpellWndNotificationHook(void* wnd, int unused, void* src, int param2, void* param3) {
  (void)unused;
  using OrigFn = int(__thiscall*)(void*, void*, int, void*);
  static OrigFn origFn = nullptr;
  static bool tried = false;
  if (!tried) { tried = true; origFn = reinterpret_cast<OrigFn>(VA(0x40a32a, 5)); }
  if (param2 != 1 || !IdAltDown()) return origFn ? origFn(wnd, src, param2, param3) : 0;
  void* def = IdItemWndGlobal();
  void* disp = IdGetAvailableWindow(-1);
  if (!disp) return origFn ? origFn(wnd, src, param2, param3) : 0;
  IdSetItemWndGlobal(disp);
  if (IdWndIsVisible(disp)) IdWndDeactivate(disp);
  {
    using Fn = void(__thiscall*)(void*, void*);
    static Fn fn = nullptr;
    static bool tried2 = false;
    if (!tried2) { tried2 = true; fn = reinterpret_cast<Fn>(VA(0x40a480, 5)); }
    if (fn) fn(wnd, src);
  }
  IdSetItemWndGlobal(def);
  return 0;
}
int __fastcall IdSpellBookWndNotificationHook(void* wnd, int unused, void* src, int param2, void* param3) {
  (void)unused;
  using OrigFn = int(__thiscall*)(void*, void*, int, void*);
  static OrigFn origFn = nullptr;
  static bool tried = false;
  if (!tried) { tried = true; origFn = reinterpret_cast<OrigFn>(VA(0x4345cb, 5)); }
  if (param2 != 1 || !IdAltDown()) return origFn ? origFn(wnd, src, param2, param3) : 0;
  void* def = IdItemWndGlobal();
  void* disp = IdGetAvailableWindow(-1);
  if (!disp) return origFn ? origFn(wnd, src, param2, param3) : 0;
  IdSetItemWndGlobal(disp);
  if (IdWndIsVisible(disp)) IdWndDeactivate(disp);
  {
    using Fn = void(__thiscall*)(void*, void*);
    static Fn fn = nullptr;
    static bool tried2 = false;
    if (!tried2) { tried2 = true; fn = reinterpret_cast<Fn>(VA(0x435234, 5)); }
    if (fn) fn(wnd, src);
  }
  IdSetItemWndGlobal(def);
  return 0;
}
void SsWriteVTableSlot(void* vtbl, std::size_t off, void* fn) {
  if (!vtbl || !fn) return;
  BYTE* addr = static_cast<BYTE*>(vtbl) + off;
  DWORD old = 0;
  if (!VirtualProtect(addr, 4, PAGE_READWRITE, &old)) return;
  SsWriteMemAt(addr, &fn, sizeof(void*));
  DWORD ign = 0;
  VirtualProtect(addr, 4, old, &ign);
}
void IdInstallVtableHooks() {
  auto patchDefault = [](std::uintptr_t vtblVa, std::size_t off, void* fn, void** origOut) {
    const auto va = VA(vtblVa, off + 4);
    if (!va) return;
    void* cur = nullptr;
    Read(reinterpret_cast<void*>(va + off), 0, cur);
    if (origOut) *origOut = cur;
    SsWriteVTableSlot(reinterpret_cast<void*>(va), off, fn);
  };
  patchDefault(0x5eb774, 0x38, reinterpret_cast<void*>(&IdInvSlotLButtonUpHook), nullptr);
  patchDefault(0x5eb774, 0x5c, reinterpret_cast<void*>(&MoInvSlotMouseMoveHook), &g_moOrigInvSlotMouseMove);
  patchDefault(0x5eb774, 0x60, reinterpret_cast<void*>(&MoInvSlotWheelHook), &g_moOrigInvSlotWheelMove);
  patchDefault(0x5e41ac, 0x84, reinterpret_cast<void*>(&IdCastSpellWndNotificationHook), nullptr);
  patchDefault(0x5e6e48, 0x84, reinterpret_cast<void*>(&IdSpellBookWndNotificationHook), nullptr);
}
// ---------------- Zeal mouseover_display.cpp ----------------
void* g_moOrigInvSlotMouseMove = nullptr;
void* g_moOrigInvSlotWheelMove = nullptr;
void* g_moOrigGemMouseMove = nullptr;
void* g_moOrigGemWheelMove = nullptr;
void* g_moOrigBuffBtnMouseMove = nullptr;
void* g_moOrigBuffBtnWheelMove = nullptr;
void* g_moGemVtbl = nullptr;
void* g_moBuffBtnVtbl = nullptr;
void* g_moSongWnd = nullptr;
int g_moSlotIndex = -1;
ULONGLONG g_moZoneTick = 0; // last zone change (window-create delay guard)
bool g_moAcquired = false;
bool g_moVtablesPatched = false;
bool g_moBuffPatched = false, g_moGemPatched = false, g_moBookMapped = false;
bool g_moSuppressState = false;
int g_moNativeMaxWidth = 0, g_moNativeMaxHeight = 0;
std::map<void*, int> g_moSpellBookIconMap;
void MoSuppressNative(bool suppressed) {
  if (suppressed == g_moSuppressState) return;
  g_moSuppressState = suppressed;
  int v = 0;
  { Guard guard; v = suppressed ? -1 : cfg.tooltipTimeout; }
  const auto a = VA(0x59e10d, 4);
  if (a) SsWriteMemAt(reinterpret_cast<void*>(a), &v, 4);
}
bool MoEnabled() {
  bool v = false;
  { Guard guard; v = cfg.mouseoverTooltips; }
  return v;
}
void MoHideWindow() {
  void* wnd = g_idMouseoverWindow;
  if (!IdMoWindowValid(wnd)) { g_moSlotIndex = -1; return; }
  const int wdt = (int)IdDwordAt(wnd, 0x38) - (int)IdDwordAt(wnd, 0x30);
  const int hgt = (int)IdDwordAt(wnd, 0x3c) - (int)IdDwordAt(wnd, 0x34);
  const int x = -10000, y = -10000;
  SsWriteMemAt(static_cast<BYTE*>(wnd) + 0x30, &x, 4);
  SsWriteMemAt(static_cast<BYTE*>(wnd) + 0x34, &y, 4);
  const int r = x + wdt, b = y + hgt;
  SsWriteMemAt(static_cast<BYTE*>(wnd) + 0x38, &r, 4);
  SsWriteMemAt(static_cast<BYTE*>(wnd) + 0x3c, &b, 4);
  g_moSlotIndex = -1;
}
void MoBringToFront(void* wnd) {
  using Fn = void(__thiscall*)(void*, int);
  static Fn fn = nullptr;
  static bool tried = false;
  if (!tried) { tried = true; fn = reinterpret_cast<Fn>(VA(0x573a80, 5)); }
  if (fn) fn(wnd, 1);
}
void MoRepositionWindow(int mouseX, int mouseY) {
  void* wnd = g_idMouseoverWindow;
  void* mgr = IdWndManager();
  if (!wnd || !mgr) return;
  const int screenW = (int)IdDwordAt(mgr, 0xbc);
  const int screenH = (int)IdDwordAt(mgr, 0xc0);
  const int wdt = (int)IdDwordAt(wnd, 0x38) - (int)IdDwordAt(wnd, 0x30);
  const int hgt = (int)IdDwordAt(wnd, 0x3c) - (int)IdDwordAt(wnd, 0x34);
  int x = mouseX + 16;
  int y = mouseY + 16;
  if (x + wdt > screenW) x = mouseX - wdt;
  if (y + hgt > screenH) y = mouseY - hgt;
  if (y + hgt > screenH) y = screenH - hgt;
  SsWriteMemAt(static_cast<BYTE*>(wnd) + 0x30, &x, 4);
  SsWriteMemAt(static_cast<BYTE*>(wnd) + 0x34, &y, 4);
  const int r = x + wdt, b = y + hgt;
  SsWriteMemAt(static_cast<BYTE*>(wnd) + 0x38, &r, 4);
  SsWriteMemAt(static_cast<BYTE*>(wnd) + 0x3c, &b, 4);
  MoBringToFront(wnd);
}
void MoHideTitlebarButtons() {
  void* wnd = g_idMouseoverWindow;
  if (!wnd) return;
  DWORD flags = IdDwordAt(wnd, 0x58);
  flags &= ~(0x08u | 0x20u);
  SsWriteMemAt(static_cast<BYTE*>(wnd) + 0x58, &flags, 4);
}
void MoAcquireWindow(void* wnd) {
  if (!wnd) return;
  void* def = IdItemWndGlobal();
  if (def && def != wnd) {
    g_moNativeMaxWidth = (int)IdDwordAt(def, 0x38) - (int)IdDwordAt(def, 0x30);
    g_moNativeMaxHeight = (int)IdDwordAt(def, 0x3c) - (int)IdDwordAt(def, 0x34);
  }
  IdWndActivate(wnd);
  g_moAcquired = true;
  MoHideTitlebarButtons();
  MoHideWindow();
}
void MoReleaseWindow() {
  MoSuppressNative(false);
  if (g_idMouseoverWindow && IdWndIsVisible(g_idMouseoverWindow)) IdWndDeactivate(g_idMouseoverWindow);
  g_moAcquired = false;
  g_moSlotIndex = -1;
}
void MoSetMouseoverEnabled(bool enabled) {
  if (!enabled) {
    MoReleaseWindow();
    return;
  }
  IdEnsureWindows();
  if (g_idMouseoverWindow && !g_moAcquired) MoAcquireWindow(g_idMouseoverWindow);
}
void* SsGetChildItem(void* wnd, const std::string& name) {
  if (!wnd) return nullptr;
  struct Cx { void* data; };
  Cx cx{nullptr};
  {
    using CxCtorFn = void(__thiscall*)(void*, const char*);
    static CxCtorFn fn = nullptr;
    static bool tried = false;
    if (!tried) { tried = true; fn = reinterpret_cast<CxCtorFn>(VA(0x575f30, 5)); }
    if (fn) fn(&cx, name.c_str());
  }
  BYTE saved = 0x75;
  const auto patchAddr = VA(0x570378, 1);
  if (patchAddr) Read(reinterpret_cast<void*>(patchAddr), 0, saved);
  const BYTE eb = 0xeb;
  if (patchAddr) SsWriteMemAt(reinterpret_cast<void*>(patchAddr), &eb, 1);
  void* result = nullptr;
  {
    using Fn = void*(__thiscall*)(void*, Cx);
    static Fn fn = nullptr;
    static bool tried = false;
    if (!tried) { tried = true; fn = reinterpret_cast<Fn>(VA(0x570320, 5)); }
    if (fn) result = fn(wnd, cx);
  }
  if (patchAddr) SsWriteMemAt(reinterpret_cast<void*>(patchAddr), &saved, 1);
  return result;
}
int IdFontHeightOf(const void* fontPtr) {
  if (!fontPtr) return 0;
  using Fn = int(__thiscall*)(const void*);
  static Fn fn = nullptr;
  static bool tried = false;
  if (!tried) { tried = true; fn = reinterpret_cast<Fn>(VA(0x5a4930, 5)); }
  return fn ? fn(fontPtr) : 0;
}
bool IdIsBigFontsMode() {
  static int cached = -1;
  if (cached >= 0) return cached != 0;
  cached = 0;
  wchar_t buf[128] = {};
  GetPrivateProfileStringW(L"Defaults", L"UISkin", L"", buf, 128,
                           (SpellGameDirectory() / L"eqclient.ini").c_str());
  std::string skin;
  for (const wchar_t* p = buf; *p; ++p) skin += (*p >= 0 && *p < 128) ? static_cast<char>(*p) : '?';
  cached = (hud::LowerAscii(skin) == "default") ? 1 : 0;
  return cached != 0;
}
std::map<std::int64_t, HFONT> g_moMeasureFonts;
HFONT MoCreateFontMatchingHeight(int lineHeight, int weight, int requestHeight, const char* face) {
  HFONT bestFont = nullptr;
  int bestDiff = INT_MAX;
  int heightToTry = requestHeight;
  int triedHeights[8] = {};
  int triedCount = 0;
  for (int attempt = 0; attempt < 8; ++attempt) {
    if (heightToTry <= 0) break;
    bool already = false;
    for (int i = 0; i < triedCount; ++i) if (triedHeights[i] == heightToTry) already = true;
    if (already) break;
    triedHeights[triedCount++] = heightToTry;
    HFONT candidate = CreateFontA(-heightToTry, 0, 0, 0, weight, FALSE, FALSE, FALSE, ANSI_CHARSET,
                                  OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                  DEFAULT_PITCH | FF_DONTCARE, face);
    if (!candidate) break;
    HDC hdc = GetDC(nullptr);
    TEXTMETRICA tm = {0};
    if (hdc) {
      HFONT oldFont = static_cast<HFONT>(SelectObject(hdc, candidate));
      GetTextMetricsA(hdc, &tm);
      SelectObject(hdc, oldFont);
      ReleaseDC(nullptr, hdc);
    }
    const int diff = std::abs((int)tm.tmHeight - lineHeight);
    if (diff < bestDiff) {
      if (bestFont) DeleteObject(bestFont);
      bestFont = candidate;
      bestDiff = diff;
    } else {
      DeleteObject(candidate);
    }
    if (diff == 0 || tm.tmHeight <= 0) break;
    heightToTry += (tm.tmHeight > lineHeight ? -1 : 1);
  }
  return bestFont;
}
HFONT MoMeasureFont(int lineHeight, int weight) {
  const bool bigFonts = IdIsBigFontsMode();
  const std::int64_t key = (static_cast<std::int64_t>(lineHeight) << 33) |
                           (static_cast<std::int64_t>(weight) << 1) | (bigFonts ? 1 : 0);
  auto it = g_moMeasureFonts.find(key);
  if (it != g_moMeasureFonts.end()) return it->second;
  HFONT font = MoCreateFontMatchingHeight(lineHeight, weight, lineHeight, bigFonts ? "Calibri" : "Arial");
  g_moMeasureFonts[key] = font;
  return font;
}
float MoMeasureTextWidth(const std::string& text, int lineHeight, int weight) {
  if (text.empty()) return 0.0f;
  HFONT font = MoMeasureFont(lineHeight, weight);
  if (!font) return 0.0f;
  HDC hdc = GetDC(nullptr);
  if (!hdc) return 0.0f;
  HFONT oldFont = static_cast<HFONT>(SelectObject(hdc, font));
  SIZE size = {0, 0};
  GetTextExtentPoint32A(hdc, text.c_str(), static_cast<int>(text.size()), &size);
  SelectObject(hdc, oldFont);
  ReleaseDC(nullptr, hdc);
  return static_cast<float>(size.cx);
}
std::string MoStripCollapseLine(const std::string& line) {
  std::string plain;
  plain.reserve(line.size());
  bool inSpaceRun = false;
  for (std::size_t i = 0; i < line.size();) {
    const char c = line[i];
    if (c == '<' && i + 1 < line.size() &&
        ((line[i + 1] >= 'A' && line[i + 1] <= 'Z') || (line[i + 1] >= 'a' && line[i + 1] <= 'z') || line[i + 1] == '/')) {
      const std::size_t close = line.find('>', i);
      if (close != std::string::npos) { i = close + 1; continue; }
    }
    if (line.compare(i, 6, "&nbsp;") == 0) {
      plain += ' ';
      inSpaceRun = false;
      i += 6;
      continue;
    }
    ++i;
    if (c == ' ') {
      if (inSpaceRun) continue;
      inSpaceRun = true;
      plain += ' ';
      continue;
    }
    inSpaceRun = false;
    plain += c;
  }
  return plain;
}
float MoEstimateLineWidth(const std::string& line, int lineHeight) {
  const std::string plain = MoStripCollapseLine(line);
  const float normalPx = MoMeasureTextWidth(plain, lineHeight, FW_NORMAL);
  const float boldPx = MoMeasureTextWidth(plain, lineHeight, FW_BOLD);
  return normalPx > boldPx ? normalPx : boldPx;
}
void MoTriggerRedraw(void* wnd) {
  using Fn = void(__thiscall*)(void*);
  static Fn fn = nullptr;
  static bool tried = false;
  if (!tried) { tried = true; fn = reinterpret_cast<Fn>(VA(0x42359a, 5)); }
  if (fn) fn(wnd);
}
void MoFitWindowToContent() {
  void* wnd = g_idMouseoverWindow;
  if (!wnd || !SsReadPtrAt(wnd, 0x144)) return;
  int maxW = 0, maxH = 0;
  { Guard guard; maxW = cfg.mouseoverMaxWidth; maxH = cfg.mouseoverMaxHeight; }
  maxW = maxW > 0 ? maxW : g_moNativeMaxWidth;
  maxH = maxH > 0 ? maxH : g_moNativeMaxHeight;
  if (maxW <= 0 || maxH <= 0) return;
  maxW = maxW < 80 ? 80 : maxW;
  maxH = maxH < 40 ? 40 : maxH;
  void* desc = SsReadPtrAt(wnd, 0x134);
  const void* descFontPtr = desc ? SsReadPtrAt(desc, 0x5c) : SsReadPtrAt(wnd, 0x5c);
  int lineHeight = IdFontHeightOf(descFontPtr);
  if (lineHeight <= 0) {
    void* mgr = IdWndManager();
    void* fallbackFont = nullptr;
    if (mgr) {
      using Fn = void*(__thiscall*)(void*, int);
      static Fn fn = nullptr;
      static bool tried = false;
      if (!tried) { tried = true; fn = reinterpret_cast<Fn>(VA(0x538eaa, 5)); }
      if (fn) fallbackFont = fn(mgr, 3);
    }
    lineHeight = IdFontHeightOf(fallbackFont);
  }
  if (lineHeight <= 0) lineHeight = 14;
  const auto lines = SsSplitText(IdCxTextAt(wnd, 0x144), "<BR>");
  std::vector<float> lineWidths;
  lineWidths.reserve(lines.size());
  float longest = 0.0f;
  for (const auto& line : lines) {
    const float px = MoEstimateLineWidth(line, lineHeight);
    lineWidths.push_back(px);
    if (px > longest) longest = px;
  }
  if (SsReadPtrAt(wnd, 0x60)) {
    const int titleHeight = IdFontHeightOf(SsReadPtrAt(wnd, 0x5c));
    const float titlePx = MoEstimateLineWidth(IdCxTextAt(wnd, 0x60), titleHeight > 0 ? titleHeight : lineHeight);
    if (titlePx > longest) longest = titlePx;
  }
  const int horizontalPadding = (int)(lineHeight * 0.4f);
  const int widthSafety = [&] { const int v = (int)(lineHeight * 1.0f); return v < 18 ? 18 : v; }();
  const int heightSafety = (int)(lineHeight * 0.15f);
  const int naturalW = (int)longest + horizontalPadding + widthSafety;
  const int finalW = [&] { const int v = maxW < naturalW ? maxW : naturalW; return v < 80 ? 80 : v; }();
  const float availW = (float)(finalW - horizontalPadding > 1 ? finalW - horizontalPadding : 1);
  int totalLines = 0;
  for (const float px : lineWidths) {
    const int wrapped = (int)std::ceil(px / availW);
    totalLines += wrapped < 1 ? 1 : wrapped;
  }
  if (lines.empty()) totalLines = 1;
  const int contentH = totalLines * lineHeight;
  const int wantedH = contentH + 20 + heightSafety;
  const int finalH = [&] { const int v = maxH < wantedH ? maxH : wantedH; return v < 40 ? 40 : v; }();
  const int l = (int)IdDwordAt(wnd, 0x30);
  const int t = (int)IdDwordAt(wnd, 0x34);
  {
    using Fn = char(__fastcall*)(void*, int, int, int, int, int);
    static Fn fn = nullptr;
    static bool tried = false;
    if (!tried) { tried = true; fn = reinterpret_cast<Fn>(VA(0x573600, 5)); }
    if (fn) fn(wnd, 0, l, t, l + finalW, t + finalH);
  }
  MoTriggerRedraw(wnd);
}
template <typename PopulateFn>
void MoRunUpdate(int slotKey, int mouseX, int mouseY, PopulateFn populate) {
  void* wnd = g_idMouseoverWindow;
  if (!wnd) return;
  if (!IdWndIsActivated(wnd)) IdWndActivate(wnd);
  if (slotKey == g_moSlotIndex) {
    MoRepositionWindow(mouseX, mouseY);
    return;
  }
  void* def = IdItemWndGlobal();
  IdSetItemWndGlobal(wnd);
  populate();
  MoTriggerRedraw(wnd);
  void* icon = SsReadPtrAt(wnd, 0x13c);
  if (icon) {
    const BYTE zero = 0;
    SsWriteMemAt(static_cast<BYTE*>(icon) + 0x50, &zero, 1);
  }
  MoHideTitlebarButtons();
  IdSetItemWndGlobal(def);
  MoFitWindowToContent();
  MoRepositionWindow(mouseX, mouseY);
  g_moSlotIndex = slotKey;
}
void MoShowItem(void* item, int slotIndex, int mouseX, int mouseY) {
  if (!IdMoWindowValid(g_idMouseoverWindow) || !MoEnabled()) return;
  MoRunUpdate(slotIndex, mouseX, mouseY, [&] {
    if (CdOrigStale(g_snapSetItem)) {
      char nm[64] = {};
      if (item) Read(item, 0, nm);
      nm[63] = 0;
      IdCxSetAt(g_idMouseoverWindow, 0x144, std::string(nm) + "<BR>");
    } else if (originalSetItem) originalSetItem(g_idMouseoverWindow, 0, item, true);
    IdAddToCache(item);
    IdUpdateSetItemText(g_idMouseoverWindow, item);
  });
}
void MoShowSpell(int spellId, int mouseX, int mouseY, bool isBuff = false) {
  if (!IdMoWindowValid(g_idMouseoverWindow) || !MoEnabled()) return;
  MoRunUpdate(spellId, mouseX, mouseY, [&] {
    if (CdOrigStale(g_snapSetSpell)) {
      if (void* sp = SsSpellById(spellId)) IdCxSetAt(g_idMouseoverWindow, 0x60, SsSpellName(sp));
    } else if (originalSetSpell) originalSetSpell(g_idMouseoverWindow, 0, spellId, true, 0);
    IdUpdateSetSpellText(g_idMouseoverWindow, spellId, isBuff);
  });
}
bool MoIsInspectSlot(void* wnd) {
  void* inspect = ZealWindowPtr(0x63d680);
  if (!inspect || !wnd) return false;
  for (void* parent = SsReadPtrAt(wnd, 0x1c); parent; parent = SsReadPtrAt(parent, 0x1c))
    if (parent == inspect) return true;
  return false;
}
bool MoHasScrollableParent(void* wnd) {
  for (void* parent = wnd ? SsReadPtrAt(wnd, 0x1c) : nullptr; parent; parent = SsReadPtrAt(parent, 0x1c))
    if (IdDwordAt(parent, 0x58) & 0x01u) return true;
  return false;
}
bool MoRouteWheel(void* wnd, int mouseX, int mouseY, int wheelDelta, int unknown) {
  if (!g_idMouseoverWindow || g_moSlotIndex == -1) return false;
  void* desc = SsReadPtrAt(g_idMouseoverWindow, 0x134);
  if (!desc) return false;
  void* mgr = IdWndManager();
  const bool shift = mgr && IdByteAt(mgr, 0x55) != 0;
  bool smart = false;
  { Guard guard; smart = cfg.mouseoverSmartScroll; }
  const bool inScrollable = MoHasScrollableParent(wnd);
  if (shift || (smart && !inScrollable)) {
    void* tbl = SsReadPtrAt(desc, 0);
    void* fn = tbl ? SsReadPtrAt(tbl, 0x60) : nullptr;
    if (fn) reinterpret_cast<int(__thiscall*)(void*, int, int, int, int)>(fn)(desc, mouseX, mouseY, wheelDelta, unknown);
    return true;
  }
  if (inScrollable) MoHideWindow();
  return false;
}
using MoOrigMouseMoveFn = int(__thiscall*)(void*, int, int, unsigned int);
using MoOrigWheelFn = int(__thiscall*)(void*, int, int, int, int);
int __fastcall MoInvSlotMouseMoveHook(void* wnd, int unused, int mouseX, int mouseY, unsigned int flags) {
  (void)unused;
  const bool enabled = MoEnabled() && !MoIsInspectSlot(wnd);
  if (enabled && g_idMouseoverWindow) MoSuppressNative(true);
  int result = 0;
  if (g_moOrigInvSlotMouseMove)
    result = reinterpret_cast<MoOrigMouseMoveFn>(g_moOrigInvSlotMouseMove)(wnd, mouseX, mouseY, flags);
  if (!enabled) return result;
  void* invSlot = SsReadPtrAt(wnd, 0x118);
  void* item = invSlot ? SsReadPtrAt(invSlot, 0x10) : nullptr;
  if (item) {
    const int idx = (int)IdDwordAt(invSlot, 0xc);
    MoShowItem(item, idx, mouseX, mouseY);
  } else {
    MoHideWindow();
  }
  return result;
}
int __fastcall MoInvSlotWheelHook(void* wnd, int unused, int mouseX, int mouseY, int wheelDelta, int unknown) {
  (void)unused;
  if (MoRouteWheel(wnd, mouseX, mouseY, wheelDelta, unknown)) return 1;
  if (g_moOrigInvSlotWheelMove)
    return reinterpret_cast<MoOrigWheelFn>(g_moOrigInvSlotWheelMove)(wnd, mouseX, mouseY, wheelDelta, unknown);
  return 0;
}
int __fastcall MoGemMouseMoveHook(void* wnd, int unused, int mouseX, int mouseY, unsigned int flags) {
  (void)unused;
  const bool enabled = MoEnabled();
  if (enabled && g_idMouseoverWindow) MoSuppressNative(true);
  int result = 0;
  if (g_moOrigGemMouseMove)
    result = reinterpret_cast<MoOrigMouseMoveFn>(g_moOrigGemMouseMove)(wnd, mouseX, mouseY, flags);
  if (!enabled) return result;
  void* ci = SsCharInfo();
  void* castWnd = ZealWindowPtr(0x63d648);
  if (!ci || !castWnd) { MoHideWindow(); return result; }
  for (int i = 0; i < 8; ++i) {
    void* gem = SsReadPtrAt(castWnd, std::size_t(0x13c + i * 4));
    if (gem == wnd) {
      const int spellId = (int)IdShortAt(ci, std::size_t(0xb32 + i * 2));
      if (spellId > 0 && spellId < 4000) MoShowSpell(spellId, mouseX, mouseY);
      else MoHideWindow();
      return result;
    }
  }
  MoHideWindow();
  return result;
}
int __fastcall MoGemWheelHook(void* wnd, int unused, int mouseX, int mouseY, int wheelDelta, int unknown) {
  (void)unused;
  if (MoRouteWheel(wnd, mouseX, mouseY, wheelDelta, unknown)) return 1;
  if (g_moOrigGemWheelMove)
    return reinterpret_cast<MoOrigWheelFn>(g_moOrigGemWheelMove)(wnd, mouseX, mouseY, wheelDelta, unknown);
  return 0;
}
int __fastcall MoBuffBtnMouseMoveHook(void* wnd, int unused, int mouseX, int mouseY, unsigned int flags) {
  (void)unused;
  const bool enabled = MoEnabled();
  if (enabled && g_idMouseoverWindow) MoSuppressNative(true);
  int result = 0;
  if (g_moOrigBuffBtnMouseMove)
    result = reinterpret_cast<MoOrigMouseMoveFn>(g_moOrigBuffBtnMouseMove)(wnd, mouseX, mouseY, flags);
  if (!enabled) return result;
  void* parent = SsReadPtrAt(wnd, 0x1c);
  void* buffWnd = ZealWindowPtr(0x63d638);
  void* spellBook = ZealWindowPtr(0x63d64c);
  if (buffWnd && parent && parent == buffWnd) {
    void* ci = SsCharInfo();
    if (!ci) { MoHideWindow(); return result; }
    const int maxBuffs = ZealMaxBuffs(ci);
    for (int i = 0; i < maxBuffs && i < 15; ++i) {
      void* btn = SsReadPtrAt(buffWnd, std::size_t(0x17c + i * 4));
      if (btn && btn == wnd) {
        void* buff = IdGetBuff(ci, (WORD)i);
        const int spellId = buff ? (int)IdWordAt(buff, 4) : 0;
        if (spellId > 0 && spellId < 4000) MoShowSpell(spellId, mouseX, mouseY, true);
        else MoHideWindow();
        return result;
      }
    }
    MoHideWindow();
    return result;
  }
  if (!g_moSongWnd && parent && buffWnd && parent != buffWnd && parent != spellBook) {
    if (SsReadPtrAt(parent, 0) && SsReadPtrAt(parent, 0) == SsReadPtrAt(buffWnd, 0)) g_moSongWnd = parent;
  }
  if (g_moSongWnd && parent && parent == g_moSongWnd) {
    void* ci = SsCharInfo();
    if (!ci) { MoHideWindow(); return result; }
    int buttonIndex = -1;
    for (int i = 0; i < 6 && i < 15; ++i) {
      void* btn = SsReadPtrAt(g_moSongWnd, std::size_t(0x17c + i * 4));
      if (btn && btn == wnd) { buttonIndex = i; break; }
    }
    if (buttonIndex == -1) { MoHideWindow(); return result; }
    void* buff = IdGetBuff(ci, (WORD)(15 + buttonIndex));
    const int spellId = buff ? (int)IdWordAt(buff, 4) : 0;
    if (spellId > 0 && spellId < 4000) MoShowSpell(spellId, mouseX, mouseY, true);
    else MoHideWindow();
    return result;
  }
  if (spellBook && parent && parent == spellBook) {
    void* spellBookWnd = ZealWindowPtr(0x63d64c);
    void* ci = SsCharInfo();
    if (!spellBookWnd || !ci) { MoHideWindow(); return result; }
    auto it = g_moSpellBookIconMap.find(wnd);
    if (it == g_moSpellBookIconMap.end()) { MoHideWindow(); return result; }
    const DWORD bookIndex = IdDwordAt(spellBookWnd, 0x138);
    if (bookIndex >= 32) { MoHideWindow(); return result; }
    const DWORD actual = bookIndex * 8 + (DWORD)it->second;
    if (actual >= 256) { MoHideWindow(); return result; }
    const int spellId = (int)IdWordAt(ci, std::size_t(0x732 + actual * 2));
    if (spellId > 0 && spellId < 4000) MoShowSpell(spellId, mouseX, mouseY);
    else MoHideWindow();
    return result;
  }
  return result;
}
int __fastcall MoBuffBtnWheelHook(void* wnd, int unused, int mouseX, int mouseY, int wheelDelta, int unknown) {
  (void)unused;
  if (MoRouteWheel(wnd, mouseX, mouseY, wheelDelta, unknown)) return 1;
  if (g_moOrigBuffBtnWheelMove)
    return reinterpret_cast<MoOrigWheelFn>(g_moOrigBuffBtnWheelMove)(wnd, mouseX, mouseY, wheelDelta, unknown);
  return 0;
}
void MoProcessFrame() {
  const bool active = g_idMouseoverWindow && IdWndIsActivated(g_idMouseoverWindow) && MoEnabled();
  void* mgr = active ? IdWndManager() : nullptr;
  void* hovered = mgr ? SsReadPtrAt(mgr, 0x3c) : nullptr;
  if (!hovered) {
    MoSuppressNative(false);
    MoHideWindow();
    return;
  }
  void* hovVtbl = SsReadPtrAt(hovered, 0);
  void* hovMouseMove = hovVtbl ? SsReadPtrAt(hovVtbl, 0x5c) : nullptr;
  const bool isInvSlot = hovMouseMove == reinterpret_cast<void*>(&MoInvSlotMouseMoveHook) && !MoIsInspectSlot(hovered);
  const bool isSpellGem = g_moOrigGemMouseMove != nullptr &&
                          hovMouseMove == reinterpret_cast<void*>(&MoGemMouseMoveHook);
  void* parent = SsReadPtrAt(hovered, 0x1c);
  void* buffWnd = ZealWindowPtr(0x63d638);
  void* spellBook = ZealWindowPtr(0x63d64c);
  const bool isBuffButton = parent && ((buffWnd && parent == buffWnd) || (g_moSongWnd && parent == g_moSongWnd));
  const bool isSpellBookIcon = spellBook && parent && parent == spellBook &&
                               g_moSpellBookIconMap.find(hovered) != g_moSpellBookIconMap.end();
  const bool overValid = isInvSlot || isSpellGem || isSpellBookIcon || isBuffButton;
  MoSuppressNative(overValid);
  if (!overValid) MoHideWindow();
}
void MoPatchAllVtables(const std::vector<void*>& wnds, void* moveHook, void* wheelHook, void** origMove,
                       void** origWheel, void** hookedOut) {
  std::vector<void*> seen;
  for (void* w : wnds) {
    if (!w) continue;
    void* vtbl = SsReadPtrAt(w, 0);
    if (!vtbl) continue;
    bool dup = false;
    for (void* s : seen) if (s == vtbl) dup = true;
    if (dup) continue;
    seen.push_back(vtbl);
    if (SsReadPtrAt(vtbl, 0x5c) == reinterpret_cast<void*>(moveHook)) continue;
    if (!*origMove) *origMove = SsReadPtrAt(vtbl, 0x5c);
    if (!*origWheel) *origWheel = SsReadPtrAt(vtbl, 0x60);
    if (!*hookedOut) *hookedOut = vtbl;
    SsWriteVTableSlot(vtbl, 0x5c, reinterpret_cast<void*>(moveHook));
    SsWriteVTableSlot(vtbl, 0x60, reinterpret_cast<void*>(wheelHook));
  }
}
void MoInitUiRest() {
  if (!g_moAcquired && MoEnabled() && g_idMouseoverWindow) MoAcquireWindow(g_idMouseoverWindow);
  void* buffWnd = ZealWindowPtr(0x63d638);
  if (!g_moBuffPatched && buffWnd) {
    std::vector<void*> btns;
    for (int i = 0; i < 15; ++i) {
      void* btn = SsReadPtrAt(buffWnd, std::size_t(0x17c + i * 4));
      if (btn) btns.push_back(btn);
    }
    if (!btns.empty()) {
      MoPatchAllVtables(btns, reinterpret_cast<void*>(&MoBuffBtnMouseMoveHook),
                        reinterpret_cast<void*>(&MoBuffBtnWheelHook), &g_moOrigBuffBtnMouseMove,
                        &g_moOrigBuffBtnWheelMove, &g_moBuffBtnVtbl);
      g_moBuffPatched = true;
    }
  }
  void* castWnd = ZealWindowPtr(0x63d648);
  if (!g_moGemPatched && castWnd) {
    std::vector<void*> gems;
    for (int i = 0; i < 8; ++i) {
      void* gem = SsReadPtrAt(castWnd, std::size_t(0x13c + i * 4));
      if (gem) gems.push_back(gem);
    }
    if (!gems.empty()) {
      MoPatchAllVtables(gems, reinterpret_cast<void*>(&MoGemMouseMoveHook),
                        reinterpret_cast<void*>(&MoGemWheelHook), &g_moOrigGemMouseMove,
                        &g_moOrigGemWheelMove, &g_moGemVtbl);
      g_moGemPatched = true;
    }
  }
  void* spellBook = ZealWindowPtr(0x63d64c);
  if (!g_moBookMapped && spellBook) {
    g_moSpellBookIconMap.clear();
    for (int i = 0; i < 16; ++i) {
      void* btn = SsGetChildItem(spellBook, "SBW_Spell" + std::to_string(i));
      if (btn) g_moSpellBookIconMap[btn] = i;
    }
    if (!g_moSpellBookIconMap.empty()) g_moBookMapped = true;
  }
  g_moVtablesPatched = g_moBuffPatched && g_moGemPatched && g_moBookMapped;
}
void MoCleanUi() {
  MoReleaseWindow();
  g_moGemVtbl = nullptr;
  g_moBuffBtnVtbl = nullptr;
  // Stored originals intentionally kept: our vtable slots stay hooked across
  // zones (fork does not restore instance vtables), and MoProcessFrame's
  // validity check keys on the originals being non-null.
  g_moSpellBookIconMap.clear();
  g_moSongWnd = nullptr;
  g_moVtablesPatched = false;
  g_moBuffPatched = false;
  g_moGemPatched = false;
  g_moBookMapped = false;
}
void MoTick() {
  if (g_idWindowsReady && !IdMoWindowValid(g_idMouseoverWindow)) {
    // Zone transition freed our windows under us (destroy raced the recreate
    // tick): drop the stale pointers WITHOUT calling into them and rebuild.
    g_idPoolWindows.clear();
    g_idMouseoverWindow = nullptr;
    g_idItemCache.clear();
    g_idWindowsReady = false;
    g_moGemVtbl = nullptr;
    g_moBuffBtnVtbl = nullptr;
    g_moOrigGemMouseMove = nullptr;
    g_moOrigGemWheelMove = nullptr;
    g_moOrigBuffBtnMouseMove = nullptr;
    g_moOrigBuffBtnWheelMove = nullptr;
    g_moSpellBookIconMap.clear();
    g_moSongWnd = nullptr;
    g_moVtablesPatched = false;
    g_moBuffPatched = false;
    g_moGemPatched = false;
    g_moBookMapped = false;
    g_moAcquired = false;
    g_moSlotIndex = -1;
  }
  IdEnsureWindows();
  if (!g_idWindowsReady) return;
  if (MoEnabled() && !g_moAcquired && g_idMouseoverWindow) MoAcquireWindow(g_idMouseoverWindow);
  if (!g_moVtablesPatched) MoInitUiRest();
  MoProcessFrame();
}
void MoOnZone() {
  g_moZoneTick = GetTickCount64();
  IdDestroyWindows();
}


// ---- Zeal character_select.cpp port (fork-adapted) ----
// Custom character-select backdrop zone: StartWorldDisplay detour swaps the
// default zone (185) for the configured one; SelectCharacter detour fixes
// heading/camera/safe-coords/lighting for the backdrop. Explore-mode
// loc/heading text draws via canvas in the overlay pass. No native
// zoneselect button (fork adaptation): the backdrop zone is chosen from the
// Gusto menu (Map page) and persists in hud.ini (CharSelectZone, -1=Default).
const CsZoneEntry* CsZoneFind(int id) {
  for (const auto& e : kCsZoneEntries)
    if (e.id == id) return &e;
  return nullptr;
}
std::string CsZoneName(int id) {
  void* world = nullptr;
  { const auto a = VA(0x7f9494, sizeof(void*)); if (a) Read(reinterpret_cast<void*>(a), 0, world); }
  if (!world) return {};
  using Fn = bool(__thiscall*)(void*, int, char*);
  static Fn fn = nullptr;
  static bool tried = false;
  if (!tried) { tried = true; fn = reinterpret_cast<Fn>(VA(0x523f73, 5)); }
  char buf[512] = {};
  if (!fn || !fn(world, id, buf)) return {};
  buf[511] = 0;
  return buf;
}
int CsSettingZoneIndex() {
  int zone = -1;
  { Guard guard; zone = cfg.charSelectZone; }
  if (zone > 0 && CsZoneFind(zone) && !CsZoneName(zone).empty()) return zone;
  return 185;
}
std::string CsMenuZoneLabel() {
  int zone = -1;
  { Guard guard; zone = cfg.charSelectZone; }
  if (zone <= 0 || !CsZoneFind(zone)) return "Default";
  const std::string name = CsZoneName(zone);
  return name.empty() ? std::to_string(zone) : name;
}
void CsCycleZone(int dir) {
  int zone = -1;
  { Guard guard; zone = cfg.charSelectZone; }
  // Cycle list: -1 (Default) followed by sorted ZoneData ids (table is sorted).
  int idx = -1;
  for (int i = 0; i < (int)(sizeof(kCsZoneEntries) / sizeof(kCsZoneEntries[0])); ++i)
    if (kCsZoneEntries[i].id == zone) { idx = i; break; }
  const int total = (int)(sizeof(kCsZoneEntries) / sizeof(kCsZoneEntries[0])) + 1; // incl. Default at idx -1
  int next = idx + dir + 1; // shift by Default slot
  next %= total;
  if (next < 0) next += total;
  const int value = (next == 0) ? -1 : kCsZoneEntries[next - 1].id;
  { Guard guard; cfg.charSelectZone = value; }
  Save();
}
void CsSetSafeCoordsAndMove(const CsZoneEntry& e) {
  const auto base = VA(0x798784, 4);
  if (base) {
    const float sy = e.x, sx = e.y, sz = e.z; // Zeal assignment order (Vec3[0]->SafeCoordsY...)
    SsWriteMemAt(reinterpret_cast<void*>(base + 0x1e8), &sy, 4);
    SsWriteMemAt(reinterpret_cast<void*>(base + 0x1ec), &sx, 4);
    SsWriteMemAt(reinterpret_cast<void*>(base + 0x1f0), &sz, 4);
  }
  using Fn = void(__cdecl*)();
  static Fn fn = nullptr;
  static bool tried = false;
  if (!tried) { tried = true; fn = reinterpret_cast<Fn>(VA(0x4b459c, 5)); }
  if (fn) fn(); // MovePlayerLocalSafeCoords()
}
void* CsDisplay() {
  void* d = nullptr;
  const auto a = VA(0x7f9510, sizeof(void*));
  if (a) Read(reinterpret_cast<void*>(a), 0, d);
  return d;
}
void __fastcall CsStartWorldDisplayHook(DWORD t, DWORD unused, DWORD zoneIndex, DWORD uhh) {
  if (zoneIndex == 185) zoneIndex = (DWORD)CsSettingZoneIndex();
  if (originalStartWorldDisplay) originalStartWorldDisplay(t, unused, zoneIndex, uhh);
}
float g_csLastHeading = -1.f;
void __fastcall CsSelectCharacterHook(void* t, int unused, DWORD slot, DWORD unk2) {
  (void)slot; (void)unk2;
  void* self = Global(addresses::LocalPlayer);
  int prevCam = 0;
  { const auto a = VA(0x63be68, 4); if (a) Read(reinterpret_cast<void*>(a), 0, prevCam); }
  if (originalSelectCharacter) originalSelectCharacter(t, unused, slot, unk2);
  void* charsel = ZealWindowPtr(0x63d5d8);
  BYTE explore = 0;
  if (charsel) Read(charsel, 0x171, explore);
  unsigned int zoneIndex = 0;
  { const auto a = VA(0x7b9648, 4); if (a) Read(reinterpret_cast<void*>(a), 0, zoneIndex); }
  if (zoneIndex == 0) zoneIndex = 185;
  if (self) {
    float heading = 0;
    Read(self, 0x54, heading);
    if (zoneIndex != 185) {
      if (const CsZoneEntry* e = CsZoneFind((int)zoneIndex)) heading = e->heading;
    }
    if (heading == g_csLastHeading) heading += (heading < 256.f ? 0.01f : -0.01f);
    SsWriteMemAt(static_cast<BYTE*>(self) + 0x54, &heading, 4);
  }
  {
    const auto a = VA(0x63be68, 4);
    const int cam = explore ? prevCam : 5; // CameraView::CharacterSelect
    if (a) SsWriteMemAt(reinterpret_cast<void*>(a), &cam, 4);
  }
  if (zoneIndex == 185) return;
  const CsZoneEntry* ze = CsZoneFind((int)zoneIndex);
  if (!ze) return;
  CsSetSafeCoordsAndMove(*ze);
  { // ZoneInfo far-clip fields (Unknown0184/Unknown0194 floats)
    const auto base = VA(0x798784, 4);
    if (base) {
      const float v184 = 5000.f - 100.f, v194 = 5000.f;
      SsWriteMemAt(reinterpret_cast<void*>(base + 0x184), &v184, 4);
      SsWriteMemAt(reinterpret_cast<void*>(base + 0x194), &v194, 4);
    }
  }
  if (void* disp = CsDisplay()) {
    using SetDayFn = void(__thiscall*)(void*, int);
    using SetSunFn = void(__thiscall*)(void*);
    using SetYonFn = void(__thiscall*)(void*, float);
    using UpdFn = bool(__thiscall*)(void*, void*);
    static SetDayFn setDay = nullptr;
    static SetSunFn setSun = nullptr;
    static SetYonFn setYon = nullptr;
    static UpdFn updActor = nullptr;
    static bool tried = false;
    if (!tried) {
      tried = true;
      setDay = reinterpret_cast<SetDayFn>(VA(0x4b177f, 5));
      setSun = reinterpret_cast<SetSunFn>(VA(0x4b18b1, 5));
      setYon = reinterpret_cast<SetYonFn>(VA(0x4aca7f, 5));
      updActor = reinterpret_cast<UpdFn>(VA(0x4af76e, 5));
    }
    if (setDay) setDay(disp, 0x10);
    if (setSun) setSun(disp);
    if (setYon) setYon(disp, 5000.f + 100.f);
    if (updActor && self) updActor(disp, self);
  }
  if (self) {
    const float spd = 2.5f;
    SsWriteMemAt(static_cast<BYTE*>(self) + 0x104, &spd, 4); // MovementForwardSpeedMultiplier
    SsWriteMemAt(static_cast<BYTE*>(self) + 0x100, &spd, 4); // MovementBackwardSpeedMultiplier
  }
}
void CsOverlayCharSelect(IDirect3DDevice8* device) {
  void* charsel = ZealWindowPtr(0x63d5d8);
  if (!charsel) return;
  void* self = Global(addresses::LocalPlayer);
  if (self) {
    float h = 0;
    Read(self, 0x54, h);
    g_csLastHeading = h;
  }
  BYTE explore = 0;
  Read(charsel, 0x171, explore);
  if (!explore || !self) return;
  float px = 0, py = 0, pz = 0, ph = 0;
  Read(self, 0x48, px); Read(self, 0x4c, py); Read(self, 0x50, pz); Read(self, 0x54, ph);
  char buf[128];
  std::snprintf(buf, sizeof(buf), "[%.0f, %.0f, %.0f] Heading: %.0f", (double)px, (double)py, (double)pz, (double)ph);
  if (FAILED(device->BeginScene())) return;
  DWORD saved = CaptureDeviceStateBlock(device);
  if (!saved) { device->EndScene(); return; }
  D3DVIEWPORT8 view{};
  if (FAILED(device->GetViewport(&view)) || !canvas.Init(device)) {
    device->ApplyStateBlock(saved);
    device->EndScene();
    return;
  }
  hudViewW = float(view.Width);
  hudViewH = float(view.Height);
  canvas.circleSegments = Tuning().circleSegments;
  canvas.Begin();
  canvas.Text(10, 50, buf, 0xff00ff00u, 0, 1.f, false);
  canvas.Flush();
  device->ApplyStateBlock(saved);
  device->EndScene();
}


// ---- Crash filter: log fault module+RVA and a stack walk to gusto-telllog.txt ----
LONG WINAPI IdCrashFilter(EXCEPTION_POINTERS* ep) {
  struct FrameInfo { void* addr; wchar_t mod[MAX_PATH]; DWORD rva; };
  auto describe = [&](void* addr, FrameInfo& fi) {
    fi.addr = addr; fi.mod[0] = 0; fi.rva = 0;
    if (!addr) return;
    HMODULE m = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(addr), &m) && m) {
      GetModuleFileNameW(m, fi.mod, MAX_PATH);
      fi.rva = (DWORD)((std::uintptr_t)addr - (std::uintptr_t)m);
    }
  };
  auto* rec = ep && ep->ExceptionRecord ? ep->ExceptionRecord : nullptr;
  if (!rec || rec->ExceptionCode != 0xC0000005) return EXCEPTION_CONTINUE_SEARCH;
  void* faultAddr = rec->ExceptionAddress;
  FrameInfo ff{};
  describe(faultAddr, ff);
  CONTEXT* ctx = ep->ContextRecord;
  char head[384];
  std::snprintf(head, sizeof(head), "CRASHFILTER code=0x%08x fault=%p mod=%ls rva=0x%x eip=%08x esp=%08x ebp=%08x",
                (unsigned)rec->ExceptionCode, faultAddr, ff.mod, (unsigned)ff.rva,
                ctx ? (unsigned)ctx->Eip : 0, ctx ? (unsigned)ctx->Esp : 0, ctx ? (unsigned)ctx->Ebp : 0);
  {
    std::ofstream dlog(SpellGameDirectory() / L"gusto-telllog.txt", std::ios::app);
    if (dlog) dlog << head << "\n";
  }
  // Walk the frame-pointer chain from the fault context (safe reads only).
  void* ebp = ctx ? reinterpret_cast<void*>(ctx->Ebp) : nullptr;
  for (int i = 0; i < 16 && ebp; ++i) {
    void* prev = nullptr;
    void* ret = nullptr;
    SIZE_T got = 0;
    if (!ReadProcessMemory(GetCurrentProcess(), ebp, &prev, sizeof(void*), &got) || got != sizeof(void*)) break;
    if (!ReadProcessMemory(GetCurrentProcess(), static_cast<BYTE*>(ebp) + sizeof(void*), &ret, sizeof(void*), &got) || got != sizeof(void*)) break;
    FrameInfo fi{};
    describe(ret, fi);
    char line[384];
    std::snprintf(line, sizeof(line), "  #%d ret=%p %ls+0x%x", i, ret, fi.mod, (unsigned)fi.rva);
    std::ofstream dlog(SpellGameDirectory() / L"gusto-telllog.txt", std::ios::app);
    if (dlog) dlog << line << "\n";
    if (prev == ebp) break;
    ebp = prev;
  }
  return EXCEPTION_CONTINUE_SEARCH;
}
void IdInstallCrashFilter() {
  static bool done = false;
  if (done) return;
  done = true;
  AddVectoredExceptionHandler(1, IdCrashFilter); // fires before the game SEH handler
}

bool HandleHudCommand(std::string_view text, std::string &reply) {
  { // Arm the invalid-command filter for tell-shaped submissions (xtell or native tell errors).
    std::string_view sv=text;
    const auto sp=sv.find_first_of(" 	");
    std::string_view first=sp==std::string_view::npos?sv:sv.substr(0,sp);
    if(first=="/tell"||first=="/t"||first=="/ct") g_lastXtellSendTick=GetTickCount64();
  }
  if(HandlePipeCommand(text,reply))return true;
  std::istringstream input{std::string(text)};
  std::string cmd, sub, value;
  input >> cmd >> sub >> value;
  bool root = cmd == "/gusto" || cmd == "/zeal";
  {
    std::vector<std::string> toks;
    { std::istringstream probe{std::string(text)}; std::string w; while(probe>>w)toks.push_back(w); }
    auto rest=[&](std::size_t skip){
      return toks.size()>skip?std::vector<std::string>(toks.begin()+std::ptrdiff_t(skip),toks.end())
                             :std::vector<std::string>{};
    };
    if(cmd=="/help"){
      const auto hargs=rest(1);
      if(!hargs.empty()&&hud::LowerAscii(hargs[0])=="gusto"){ HudPrintCommandHelp(); return true; }
      return false; // native /help otherwise
    }
    if(root&&sub=="help"){ HudPrintCommandHelp(); return true; }
    if(cmd=="/autoaaswitch"||(root&&sub=="autoaaswitch")){
      Guard guard;
      const auto args=cmd=="/autoaaswitch"?rest(1):rest(2);
      float low=0,high=0;
      if(args.size()==2&&ParseFloatArg(args[0],low)&&ParseFloatArg(args[1],high)){
        const float minDelta=0.25f;
        const float maxThr=float(66*330-1)/330.f;
        std::string notes;
        if(low<51.f||high<51.f){low=high=0;notes="A threshold below 51 disables /autoaaswitch.";}
        else if(high>maxThr){high=maxThr;low=std::min(low,high-minDelta);}
        else if(high<low+minDelta){notes="Enforcing a minimum threshold delta of 0.25 to avoid rez toggling.";low=high-minDelta;}
        cfg.autoAaLow=low;cfg.autoAaHigh=high;Save();
        char buf[256];
        if(low&&high)std::snprintf(buf,sizeof(buf),"/autoaaswitch thresholds: 0%% at %.2f, 100%% at %.2f",low,high);
        else std::snprintf(buf,sizeof(buf),"/autoaaswitch is disabled");
        reply=notes.empty()?std::string(buf):notes+"; "+buf;
      }else if(args.size()==1&&args[0]=="off"){
        cfg.autoAaLow=cfg.autoAaHigh=0;Save();
        reply="/autoaaswitch is disabled";
      }else{
        reply="Usage: /autoaaswitch <low> <high> where low switches to 0% aa and high to 100% aa; Use /autoaaswitch off to disable";
      }
      return true;
    }
    if(cmd=="/alarm"||(root&&sub=="alarm")){
      Guard guard;
      const auto args=cmd=="/alarm"?rest(1):rest(2);
      void* alarmWnd=nullptr;
      if(const auto a=VA(0x63d610,sizeof(void*)))Read(reinterpret_cast<void*>(a),0,alarmWnd);
      if(alarmWnd){ // Zeal new-UI path: just show the window
        const BYTE one=1;SIZE_T w=0;
        WriteProcessMemory(GetCurrentProcess(),static_cast<BYTE*>(alarmWnd)+0x50,&one,1,&w);
        return true;
      }
      if(args.empty()){
        reply="-- ALARM COMMANDS --; /alarm set #m#s; /alarm halt";
        return true;
      }
      if(args[0]=="set"&&args.size()>=2){
        const std::string& dur=args[1];
        const auto dm=dur.find('m');const auto ds=dur.find('s');
        int minutes=0,seconds=0;bool ok=false;
        if(dm!=std::string::npos&&ds!=std::string::npos&&ds>dm){
          const std::string mp=dur.substr(0,dm),sp=dur.substr(dm+1,ds-dm-1);
          char* e1=nullptr;char* e2=nullptr;
          const long mv=std::strtol(mp.c_str(),&e1,10);
          const long sv=std::strtol(sp.c_str(),&e2,10);
          if(e1&&*e1=='\0'&&e2&&*e2=='\0'){minutes=int(mv);seconds=int(sv);ok=true;}
        }
        if(!ok){reply="[Alarm] Failed to parse the specified duration.";return true;}
        if(AlarmSet(minutes,seconds))reply="[Alarm] SET! ("+std::to_string(minutes)+"m"+std::to_string(seconds)+"s)";
        else reply="[Alarm] Please halt the active alarm before attempting to set a new one.";
        return true;
      }
      if(args[0]=="halt"){
        if(alarmEnabled){AlarmHalt();reply="[Alarm] HALT!";}
        else reply="[Alarm] No active alarm.";
        return true;
      }
      reply="[Alarm] Failed to parse the specified duration.";
      return true;
    }
    if(cmd=="/tooltipall"||cmd=="/ttimer"||cmd=="/tooltiptimer"||(root&&(sub=="tooltipall"||sub=="tooltiptimer"))){
      Guard guard;
      if(cmd=="/tooltipall"||(root&&sub=="tooltipall")){
        cfg.tooltipAllContainers=!cfg.tooltipAllContainers;
        const bool on=cfg.tooltipAllContainers;
        auto wp=[&](std::uintptr_t va,const BYTE* b){if(const auto a=VA(va,2))WriteProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(a),b,2,nullptr);};
        const BYTE nop2[2]={0x90,0x90},r1[2]={0x74,0x74},r2[2]={0x74,0x6F};
        wp(0x416d1d,on?nop2:r1);wp(0x416d22,on?nop2:r2);
        Save();
        return true;
      }
      const auto args=cmd=="/autoaaswitch"?rest(1):rest(2);
      int timeout=0;
      if(args.size()>=1&&ParseIntArg(args[0],timeout)){
        cfg.tooltipTimeout=std::clamp(timeout,0,60000);
        if(const auto a=VA(0x59e10d,4)){
          const std::int32_t v=cfg.tooltipTimeout;SIZE_T w=0;
          WriteProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(a),&v,4,&w);
        }
        Save();
        reply="Tooltip hover timer now set to "+std::to_string(cfg.tooltipTimeout);
      }
      return true;
    }
    if(cmd=="/autostand"||(root&&sub=="autostand")){
      Guard guard;
      const auto args=cmd=="/autostand"?rest(1):rest(2);
      if(args.size()==1&&args[0]=="spellbook"){
        cfg.spellBookAutoStand=!cfg.spellBookAutoStand;Save();
        reply=std::string("[Autostand] spellbook autostand has been ")+(cfg.spellBookAutoStand?"enabled.":"disabled.");
        return true;
      }
      if(args.empty()||args.size()>1){reply="usage: /autostand spellbook";return true;}
      return false;
    }
    if(cmd=="/follow"||(root&&sub=="follow")){
      Guard guard;
      const auto args=cmd=="/follow"?rest(1):rest(2);
      if(args.empty())return false; // native /follow handles it
      if(args.size()==2&&args[0]=="zeal"&&args[1]=="on"){
        cfg.autoFollowEnable=true;ZealSyncAutoFollow(false);Save();
        reply="Setting /follow mode to use Zeal patches";return true;
      }
      if(args.size()==2&&args[0]=="zeal"&&args[1]=="off"){
        cfg.autoFollowEnable=false;ZealSyncAutoFollow(false);Save();
        reply="Setting /follow mode to use default client behavior";return true;
      }
      if(args.size()==2&&args[0]=="distance"){
        float d=0;
        if(ParseFloatArg(args[1],d)){
          cfg.autoFollowDistance=std::clamp(d,1.f,50.f);
          ZealSyncAutoFollow(false);Save();
          char buf[96];std::snprintf(buf,sizeof(buf),"Setting /follow distance in zeal mode to: %f",double(cfg.autoFollowDistance));
          reply=buf;return true;
        }
      }
      reply="Usage: /follow: Enable / disable auto-follow.; Usage: /follow zeal on, /follow zeal off: Enable / disable zeal follow mode.; Usage: /follow distance <value>: Sets the follow distance in zeal mode.";
      return true;
    }
    if(cmd=="/tellwindows"){
      bool now=false; {Guard guard;cfg.tellWindowsEnabled=!cfg.tellWindowsEnabled;now=cfg.tellWindowsEnabled;}
      Save();
      reply=now?"Tell windows enabled.":"Tell windows disabled.";
      return true;
    }
    if(cmd=="/rt"&&TellHandleRt())return true;
    if(cmd=="/tell"||cmd=="/t"){ std::string rep; if(CrosstalkTryServerTell(std::string(text).c_str(),rep)){reply=rep;return true;} }
    if(cmd=="/showhelm"||cmd=="/helm"){ HelmHandleShowhelm(rest(1)); return true; }
    if(cmd=="/spellset"||cmd=="/ss"){
      const auto args=rest(1);
      const std::string low1=args.size()>=1?hud::LowerAscii(args[0]):"";
      if(args.size()==1&&low1=="list"){
        auto sets=SsIniSectionNames();
        char buf[128]; std::snprintf(buf,sizeof(buf),"--- spell sets (%d) ---",(int)sets.size()); SsPrint(buf);
        for(auto& s:sets) SsPrint(s);
        SsPrint("--- end of spell sets ---");
        return true;
      }
      if(args.size()==2&&SsSelfEnt()&&SsCharInfo()){
        if(low1=="test"){ g_ssSpellsDirty=true; g_ssSetsDirty=true; SsEnsureSpellsMenus(); SsEnsureSetsMenus(); return true; }
        if(low1=="save"){ SsSaveSet(args[1]); return true; }
        if(low1=="delete"||low1=="remove"){ SsRemoveSet(args[1]); return true; }
        if(low1=="load"){ SsLoadSet(args[1]); return true; }
      }
      SsPrint("usage: /spellset save/load/delete [name], /spellset list");
      return true;
    }
    if(cmd=="/locktogglebagslot"){
      const auto args=rest(1);
      int slot=-1;
      if(args.size()==1&&ParseIntArg(args[0],slot)&&slot>=0&&slot<=8){
        { Guard guard; cfg.lockToggleBagSlot=slot; }
        Save();
      } else {
        SsPrint("Usage: /locktogglebagslot # (slot 1 to 8, 0 = off)");
      }
      { Guard guard; char buf[96]; std::snprintf(buf,sizeof(buf),"locktogglebagslot set to %d",cfg.lockToggleBagSlot); SsPrint(buf); }
      return true;
    }
    if(cmd=="/mouseover"){
      const auto args=rest(1);
      const std::string low1=args.size()>=1?hud::LowerAscii(args[0]):"";
      if(low1=="on"){ {Guard guard; cfg.mouseoverTooltips=true;} Save(); MoSetMouseoverEnabled(true); SsPrint("Mouseover tooltips: ON"); return true; }
      if(low1=="off"){ {Guard guard; cfg.mouseoverTooltips=false;} Save(); MoSetMouseoverEnabled(false); SsPrint("Mouseover tooltips: OFF"); return true; }
      if(low1=="width"||low1=="height"){
        const bool isWidth=low1=="width";
        if(args.size()>=2){
          int v=0;
          if(ParseIntArg(args[1],v)&&v>=0){
            { Guard guard; if(isWidth)cfg.mouseoverMaxWidth=v; else cfg.mouseoverMaxHeight=v; }
            Save();
            if(v>0){ char b[96]; std::snprintf(b,sizeof(b),"Mouseover max %s set to %d.",isWidth?"width":"height",v); SsPrint(b); }
            else { char b[128]; std::snprintf(b,sizeof(b),"Mouseover max %s reset to the default (%d).",isWidth?"width":"height",isWidth?g_moNativeMaxWidth:g_moNativeMaxHeight); SsPrint(b); }
          } else {
            SsPrint(std::string("Invalid value, usage: /mouseover ")+(isWidth?"width":"height")+" <pixels>");
          }
          return true;
        }
        int cur=0; {Guard guard; cur=isWidth?cfg.mouseoverMaxWidth:cfg.mouseoverMaxHeight;}
        char b[128];
        if(cur>0) std::snprintf(b,sizeof(b),"Mouseover max %s: %d",isWidth?"width":"height",cur);
        else std::snprintf(b,sizeof(b),"Mouseover max %s: default (%d)",isWidth?"width":"height",isWidth?g_moNativeMaxWidth:g_moNativeMaxHeight);
        SsPrint(b);
        return true;
      }
      if(low1=="shiftscroll"){
        if(args.size()>=2&&hud::LowerAscii(args[1])=="always"){ {Guard guard; cfg.mouseoverSmartScroll=false;} Save(); }
        else if(args.size()>=2&&hud::LowerAscii(args[1])=="smart"){ {Guard guard; cfg.mouseoverSmartScroll=true;} Save(); }
        else if(args.size()>=2){ SsPrint("Invalid value, usage: /mouseover shiftscroll always|smart"); return true; }
        bool smart=false; {Guard guard; smart=cfg.mouseoverSmartScroll;}
        SsPrint(std::string("Mouseover shiftscroll: ")+(smart?"smart":"always"));
        return true;
      }
      SsPrint("Mouseover tooltips dynamically resize to fit their content, up to a max width/height.");
      SsPrint("  /mouseover on|off - enables or disables mouseover tooltips.");
      SsPrint("  /mouseover width|height - shows the current maximum width or height");
      SsPrint("  /mouseover width <pixels> - sets the maximum width (0 to reset)");
      SsPrint("  /mouseover height <pixels> - sets the maximum height (0 to reset)");
      SsPrint("  /mouseover shiftscroll always|smart - Smart only needs shift + scroll wheel for windows that already have a scroll bar (e.g. merchant)");
      return true;
    }
    if(cmd=="/spellid"){
      const auto args=rest(1);
      if(args.empty()){ {Guard guard; cfg.showSpellId=!cfg.showSpellId;} Save(); }
      else if(args.size()==1&&(args[0]=="on"||args[0]=="off")){ {Guard guard; cfg.showSpellId=(args[0]=="on");} Save(); }
      else { SsPrint("Usage: /spellid [on|off]"); return true; }
      bool now=false; {Guard guard; now=cfg.showSpellId;}
      SsPrint(std::string("Spell ID in spell info: ")+(now?"on":"off"));
      return true;
    }
    if(cmd=="/spelleffects"||cmd=="/spellfx"||(root&&(sub=="spelleffects"||sub=="spellfx"))){
      SeEnsureInitialized();
      auto args=rest(cmd=="/spelleffects"||cmd=="/spellfx"?1:2);
      for(auto& a:args)a=hud::LowerAscii(a);
      SeHandleCommand(args);
      return true;
    }
    if(cmd=="/zealinput"||cmd=="/zinput"){
      {Guard guard; cfg.zealInput=!cfg.zealInput;} Save();
      return true;
    }
    if(cmd=="/autoconsent"){
      bool now=false; {Guard guard; cfg.autoConsent=!cfg.autoConsent; now=cfg.autoConsent;} Save();
      SsPrint(std::string("Auto-consent response is ")+(now?"ON":"OFF"));
      return true;
    }
    if(cmd=="/classicclasses"||cmd=="/cc"){
      bool now=false; {Guard guard; cfg.classicClasses=!cfg.classicClasses; now=cfg.classicClasses;} Save(); CcApplyByte();
      SsPrint(std::string("Classic Class Names ")+(now?"enabled":"disabled"));
      return true;
    }
    if(cmd=="/autoraidinvite"||cmd=="/ari"){
      const auto args=rest(1);
      if(args.size()==1){
        if(hud::LowerAscii(args[0])=="off") g_aiPassword.clear(); else g_aiPassword=args[0];
        SsPrint(std::string("Auto-Raid invite ")+(g_aiPassword.empty()?"disabled.":"enabled."));
      } else {
        SsPrint("Use \"/autoraidinvite <password>\" to enable or \"/autoraidinvite off\" to disable.");
      }
      return true;
    }
    if(cmd=="/optchat"){ CbHandleOptChat(rest(1)); return true; }
    if(cmd=="/loc"){
      const auto args=rest(1);
      if(args.size()>=1&&hud::LowerAscii(args[0])=="noprint"){
        PcLogText("Your Location is "+PcLocString());
        return true;
      }
      return false;
    }
    if(cmd=="/log"){
      const auto args=rest(1);
      if(args.size()>=1){
        const std::string lo=hud::LowerAscii(args[0]);
        if(lo=="on"||lo=="off")return false; // native toggles the file log
        std::string full;
        for(std::size_t i=0;i<args.size();++i){ if(i)full+=" "; full+=args[i]; }
        PcDoReplacements(full);
        PcLogText(full);
        return true;
      }
      return false;
    }
    if(cmd=="/raidmove"||cmd=="/rm"){ RdHandleRaidmove(rest(1)); return true; }
    if(cmd=="/raidpromote"||cmd=="/rp"){ RdHandleRaidpromote(); return true; }
    if(cmd=="/raidmoves"){ RdHandleRaidmoves(rest(1)); return true; }
    if(cmd=="#export"||cmd=="/export"){
      QeHandleExport(rest(1));
      return true;
    }
    if(cmd=="/uicursor"){
      const auto args=rest(1);
      if(args.size()>=1&&hud::LowerAscii(args[0])=="on"){ {Guard guard; cfg.showCursorUiHidden=true;} }
      else if(args.size()>=1&&hud::LowerAscii(args[0])=="off"){ {Guard guard; cfg.showCursorUiHidden=false;} }
      else if(args.empty()){ {Guard guard; cfg.showCursorUiHidden=!cfg.showCursorUiHidden;} }
      else SsPrint("Usage: /uicursor [on|off]");
      bool now=false; {Guard guard; now=cfg.showCursorUiHidden;}
      Save();
      SsPrint(std::string("Cursor with UI hidden is ")+(now?"on":"off"));
      return true;
    }
    if(root&&sub=="entities"){ EmDumpEntities(); return true; }
    if(cmd=="/shownames"){
      if(SnHandleShownames(rest(1)))return true;
      return false; // extended nameplates off: native /shownames
    }
    if(cmd=="/outputfile"||cmd=="/output"||cmd=="/out"){
      OfHandleCommand(rest(1));
      return true;
    }
    if(cmd=="/timer"){
      HbHandleTimerCommand(rest(1));
      return true;
    }
    if(cmd=="/sortgroup"||cmd=="/sg"||(root&&(sub=="sortgroup"||sub=="sg"))){
      GrpHandleCommand(rest(cmd=="/sortgroup"||cmd=="/sg"?1:2));
      return true;
    }
    if(cmd=="/singleclick"||(root&&sub=="singleclick")){
      GvHandleCommand(rest(cmd=="/singleclick"?1:2));
      return true;
    }
    if(cmd=="/bandolier"||cmd=="/band"||cmd=="/bd"||(root&&(sub=="bandolier"||sub=="band"||sub=="bd"))){
      BdHandleCommand(rest(cmd=="/bandolier"||cmd=="/band"||cmd=="/bd"?1:2));
      return true;
    }
    if(cmd=="/autofire"||cmd=="/af"||(root&&(sub=="autofire"||sub=="af"))){
      const auto args=rest(cmd=="/autofire"||cmd=="/af"?1:2);
      bool enable=!AfEnabled();
      if(args.size()==1&&hud::LowerAscii(args[0])=="on")enable=true;
      else if(args.size()==1&&hud::LowerAscii(args[0])=="off")enable=false;
      AfSetAutoFire(enable,true);
      return true;
    }
    if(cmd=="/melody"||cmd=="/mel"||(root&&sub=="melody")){ MelodyHandleCommand(rest(cmd=="/melody"||cmd=="/mel"?1:2)); return true; }
    if(cmd=="/stopsong"&&MelodyHandleStopsong())return true; // Zeal desync guard: swallow unless bard singing a song
    if(cmd=="/ctjoin"){
      const auto args=rest(1);
      std::string hostport;
      if(args.size()==1)hostport=args[0];
      else if(args.size()==2)hostport=args[0]+":"+args[1];
      const auto colon=hostport.rfind(':');
      int port=0; bool ok=false;
      if(colon!=std::string::npos&&colon>0&&colon+1<hostport.size()){
        const std::string portStr=hostport.substr(colon+1);
        ok=MelodyParseInt(portStr,port)&&port>=1&&port<=65535;
      }
      if(!ok){
        std::string cur; {Guard guard;cur=cfg.crosstalkRelay;}
        reply="Crosstalk relay: "+(cur.empty()?std::string("(none)")+" - ":cur+" - ")+"Usage: /ctjoin <host> <port>";
        return true;
      }
      {Guard guard;cfg.crosstalkRelay=hostport;cfg.crosstalk=true;}
      Save();
      reply="Crosstalk relay set to "+hostport+".";
      return true;
    }
    if(cmd=="/hidecorpse"||cmd=="/hc"||cmd=="/hideco"||cmd=="/hidec"||cmd=="/lootall"||cmd=="/linkall"||cmd=="/lootlast"||cmd=="/lootctrl"||cmd=="/protect"){
      LootHandleCommand(cmd,rest(1));
      return true;
    }
    if(cmd=="/assistbar"||cmd=="/raidbars"||cmd=="/timestamp"||cmd=="/triggers"){
      Guard guard;
      reply=cmd=="/assistbar"?AssistBarCommand(rest(1)):
        cmd=="/raidbars"?RaidBarCommand(rest(1)):
        cmd=="/timestamp"?TimestampCommand(rest(1)):TriggerCommand(rest(1));
      return true;
    }
    if(cmd=="/abbreviatedchat"||cmd=="/abc"){
      Guard guard;reply=AbbrevCommand(rest(1));return true;
    }
    if(cmd=="/classchatcolors"||cmd=="/clc"){
      Guard guard;bool value=false;auto args=rest(1);
      if(args.empty()||args[0]=="status"){reply=std::string("Class tags in chat ")+(cfg.classChatColors?"on":"off");return true;}
      if(ParseBoolArg(args[0],cfg.classChatColors,value)){cfg.classChatColors=value;Save();reply=std::string("Class tags in chat ")+(value?"on":"off");return true;}
      reply="Usage: classchatcolors [on|off|toggle|status]";
      return true;
    }
    if(root&&sub=="cycle"){
      Guard guard;
      const auto args=rest(2);
      const std::string what=args.empty()?"npc":hud::LowerAscii(args[0]);
      if(what=="npc")HudCycleNext(1);
      else if(what=="pc")HudCycleNext(0);
      else if(what=="corpse")HudCycleNext(3);
      else if(what=="nearestnpc")HudCycleNearest(1);
      else if(what=="nearestpc")HudCycleNearest(0);
      else reply="Usage: /gusto cycle [npc|pc|corpse|nearestnpc|nearestpc]";
      return true;
    }
    if(root&&sub=="assistbar"){Guard guard;reply=AssistBarCommand(rest(2));return true;}
    if(root&&sub=="raidbars"){Guard guard;reply=RaidBarCommand(rest(2));return true;}
    if(root&&sub=="timestamp"){Guard guard;reply=TimestampCommand(rest(2));return true;}
    if(root&&sub=="triggers"){Guard guard;reply=TriggerCommand(rest(2));return true;}
    if(root&&(sub=="abbreviatedchat"||sub=="abc")){Guard guard;reply=AbbrevCommand(rest(2));return true;}
    if(root&&(sub=="classchatcolors"||sub=="clc")){
      Guard guard;bool value=false;auto args=rest(2);
      if(args.empty()||args[0]=="status"){reply=std::string("Class tags in chat ")+(cfg.classChatColors?"on":"off");return true;}
      if(ParseBoolArg(args[0],cfg.classChatColors,value)){cfg.classChatColors=value;Save();reply=std::string("Class tags in chat ")+(value?"on":"off");return true;}
      reply="Usage: /gusto classchatcolors [on|off|toggle|status]";
      return true;
    }
    if(root&&(sub=="ct"||sub=="xt")){ // /gusto ct (xt kept as alias)
      Guard guard;auto args=rest(2);
      auto xtStatus=[&]{
        const std::string srv=cfg.crosstalkServer.empty()?CrosstalkServerShortName():cfg.crosstalkServer;
        return std::string("Crosstalk ")+(cfg.crosstalk?"on":"off")+
          " relay="+(cfg.crosstalkRelay.empty()?std::string("(not set)") : cfg.crosstalkRelay)+
          " worker="+(g_xtWorkerActive?"running":"stopped")+
          " server="+(srv.empty()?std::string("(auto-detect failed; /gusto ct server <short>)"):(cfg.crosstalkServer.empty()?srv+" (auto)":srv+" (set)"))+
          " | " + g_mainFilterDiag;
      };
      if(args.empty()||args[0]=="status"){reply=xtStatus();return true;}
      if(args[0]=="on"||args[0]=="off"||args[0]=="toggle"){
        bool value=cfg.crosstalk;
        if(args[0]=="toggle")value=!value;
        else if(!ParseBoolArg(args[0],cfg.crosstalk,value)){reply="Usage: /gusto ct [on|off|toggle|relay <host:port>|server <short|auto>|status]";return true;}
        cfg.crosstalk=value;Save();
        if(!value){CrosstalkStop();g_xtWorkerActive=false;g_xtWorkerKey.clear();}
        reply=xtStatus();return true;
      }
      if(args[0]=="relay"&&args.size()>=2){
        cfg.crosstalkRelay=args[1];Save();
        if(cfg.crosstalk){CrosstalkStop();g_xtWorkerActive=false;g_xtWorkerKey.clear();}
        reply=xtStatus();return true;
      }
      if(args[0]=="server"&&args.size()>=2){
        cfg.crosstalkServer=(args[1]=="auto"||args[1]=="detect")?"":args[1];Save();
        reply=xtStatus();return true;
      }
      reply="Usage: /gusto ct [on|off|toggle|relay <host:port>|server <short|auto>|status]";
      return true;
    }
    if(root&&sub=="chatwindow"){
      Guard guard;bool value=false;auto args=rest(2);
      if(args.empty()||args[0]=="status"){reply=std::string("Advanced chat window ")+(cfg.advChat?"on":"off");return true;}
      if(ParseBoolArg(args[0],cfg.advChat,value)){cfg.advChat=value;if(value)advChatScroll=0;Save();reply=std::string("Advanced chat window ")+(value?"on":"off");return true;}
      reply="Usage: /gusto chatwindow [on|off|toggle|status]";
      return true;
    }
    if(root&&sub=="sounds"){
      Guard guard;auto args=rest(2);
      EnsureAdvSoundsLoaded();
      advSoundOpen=true; advSoundPage=0; advPanelScroll=0; // also open the soundboard panel (page 1) in adv chat
      std::string filter;
      int page=1;
      if(!args.empty()){
        std::string joined;
        for(const auto& a:args)joined+=a;
        bool numeric=!joined.empty();
        for(char c:joined)if(c<'0'||c>'9')numeric=false;
        if(numeric)page=std::max(1,std::atoi(joined.c_str()));
        else filter=AdvNormStem(joined);
      }
      std::vector<std::string> names;
      for(const auto& f:advSoundFiles){
        const size_t dot=f.rfind('.');
        std::string stem=dot==std::string::npos?f:f.substr(0,dot);
        if(!filter.empty()&&AdvNormStem(stem).find(filter)==std::string::npos)continue;
        names.push_back(f); // full filename: renders as a clickable play-button link in adv chat
      }
      const int perPage=12;
      const int pages=std::max(1,(int(names.size())+perPage-1)/perPage);
      page=std::min(page,pages);
      reply="Sounds ("+std::to_string(names.size())+") page "+std::to_string(page)+"/"+std::to_string(pages)+": ";
      for(int i=(page-1)*perPage;i<std::min((int)names.size(),page*perPage);++i){
        if(i>(page-1)*perPage)reply+=", ";
        reply+=names[size_t(i)];
      }
      if(names.empty())reply+="none";
      if(pages>1)reply+=" | /gusto sounds <page>";
      return true;
    }
    if(root&&(sub=="emoticons"||sub=="emotes")){
      Guard guard;auto args=rest(2);
      EnsureEmoticonsLoaded();
      std::vector<std::string> all;
      all.reserve(bubbleEmoticons.size());
      for(const auto& kv:bubbleEmoticons)all.push_back(kv.first);
      std::sort(all.begin(),all.end());
      std::string filter;
      int page=1;
      if(!args.empty()){
        std::string joined;
        for(const auto& a:args)joined+=a;
        bool numeric=!joined.empty();
        for(char c:joined)if(c<'0'||c>'9')numeric=false;
        if(numeric)page=std::max(1,std::atoi(joined.c_str()));
        else filter=AdvNormStem(joined);
      }
      std::vector<std::string> names;
      for(const auto& n:all){
        if(!filter.empty()&&AdvNormStem(n).find(filter)==std::string::npos)continue;
        names.push_back(":"+n+":"); // :name: tokens render as emoticon images in adv chat
      }
      const int perPage=20;
      const int pages=std::max(1,(int(names.size())+perPage-1)/perPage);
      page=std::min(page,pages);
      reply="Emoticons ("+std::to_string(names.size())+") page "+std::to_string(page)+"/"+std::to_string(pages)+": ";
      for(int i=(page-1)*perPage;i<std::min((int)names.size(),page*perPage);++i){
        if(i>(page-1)*perPage)reply+=" ";
        reply+=names[size_t(i)];
      }
      if(names.empty())reply+="none";
      if(pages>1)reply+=" | /gusto emoticons <page>";
      return true;
    }
    if(root&&(sub=="tellsound"||sub=="invitesound")){
      const bool invite=sub=="invitesound";
      Guard guard;auto args=rest(2);bool value=false;
      auto describe=[&]{
        return std::string(invite?"Invite sound ":"Tell sound ")+
          std::string(invite?(cfg.inviteSound?"on":"off"):(cfg.tellSound?"on":"off"))+
          " ("+(invite?cfg.inviteSoundName:cfg.tellSoundName)+
          ", asset "+std::to_string(invite?inviteSoundAssetId:tellSoundId)+")";
      };
      if(args.empty()||args[0]=="status"){reply=describe();return true;}
      if(args[0]=="file"&&args.size()>=2){
        std::string name=args[1];
        for(size_t i=2;i<args.size();++i)name+=" "+args[i];
        const int idx=hud::FindNotificationSound(name);
        if(idx<0){reply="Sounds: None Gate Ka-ching! Ding! Zoom Trumpet Lightning1 Lightning2 Fishing Arrow Uh Aa-uh Oof Gurgle OpenBox OpenBag";return true;}
        if(invite){cfg.inviteSoundName=hud::kNotificationSounds[idx].label;inviteSoundAssetId=-1;}
        else{cfg.tellSoundName=hud::kNotificationSounds[idx].label;tellSoundId=-1;}
        Save();
        if(invite?(cfg.inviteSound):(cfg.tellSound))(invite?PlayInviteSound():PlayTellSound());
        reply=describe();return true;
      }
      if(args[0]=="test"){(invite?PlayInviteSound():PlayTellSound());reply=describe();return true;}
      bool& field=invite?cfg.inviteSound:cfg.tellSound;
      if(ParseBoolArg(args[0],field,value)){
        field=value;Save();
        if(value)(invite?PlayInviteSound():PlayTellSound());
        reply=describe();return true;
      }
      reply=invite?"Usage: /gusto invitesound [on|off|toggle|status|test|file <name>]"
                  :"Usage: /gusto tellsound [on|off|toggle|status|test|file <name>]";
      return true;
    }
    if(cmd=="/targetring"){Guard guard;reply=TargetRingCommand(rest(1));return true;}
    if(root&&sub=="targetring"){Guard guard;reply=TargetRingCommand(rest(2));return true;}
    if(cmd=="/emoti"){Guard guard;reply=EmoticonListCommand(rest(1));return true;}
    if(root&&(sub=="emoti"||sub=="emoticon"||sub=="emoticons")){Guard guard;reply=EmoticonListCommand(rest(2));return true;}
    {
      auto replyConsent=[&]{
        if(tellHistory.empty())return std::string("No recent tell sender to consent.");
        QueueHudCommand("/consent "+tellHistory.front());
        return "Consented "+tellHistory.front()+".";
      };
      const bool consentClerics=cmd=="/consentclerics"||(root&&sub=="consentclerics");
      const bool consentMonks=cmd=="/consentmonks"||(root&&sub=="consentmonks");
      const bool consentRogues=cmd=="/consentrogues"||(root&&sub=="consentrogues");
      if(consentClerics||consentMonks||consentRogues){
        Guard guard;
        reply=consentClerics?ConsentClassCommand(2,"clerics"):
          consentMonks?ConsentClassCommand(7,"monks"):ConsentClassCommand(9,"rogues");
        return true;
      }
      if(cmd=="/tellconsent"||cmd=="/tc"||(root&&(sub=="tellconsent"||sub=="tc"))){
        Guard guard;reply=TellConsentCommand();return true;
      }
      if(cmd=="/replyconsent"||cmd=="/rc"||(root&&(sub=="replyconsent"||sub=="rc"))){
        Guard guard;reply=replyConsent();return true;
      }
      if(cmd=="/targetprevious"||(root&&sub=="targetprevious")){
        Guard guard;reply=TargetPreviousCommand();return true;
      }
      if(cmd=="/resetexp"||(root&&sub=="resetexp")){
        expResetPending=true;reply="Exp rate reset.";return true;
      }
      if(root&&sub=="exp"){reply=ExpStatusText();return true;}
      if(root&&sub=="autoconsent"){
        bool value=false;auto args=rest(2);
        if(args.empty()||args[0]=="status"){reply=std::string("Auto-consent ")+(cfg.autoConsent?(cfg.autoConsentAll?"all":"group/raid/guild"):"off");return true;}
        if(args[0]=="all"){cfg.autoConsent=true;cfg.autoConsentAll=true;Save();reply="Auto-consent all (anyone)";return true;}
        if(args[0]=="group"){cfg.autoConsent=true;cfg.autoConsentAll=false;Save();reply="Auto-consent group/raid/guild";return true;}
        if(ParseBoolArg(args[0],cfg.autoConsent,value)){cfg.autoConsent=value;if(!value)cfg.autoConsentAll=false;Save();reply=std::string("Auto-consent ")+(value?"on":"off");return true;}
        reply="Usage: /gusto autoconsent [on|off|toggle|all|group|status]";
        return true;
      }
      if(cmd=="/drag"||(root&&sub=="drag")){
        Guard guard;
        auto dragArgs=cmd=="/drag"?rest(1):rest(2);
        reply=DragCommand(dragArgs.empty()?"":dragArgs[0]);
        return true;
      }
      if(cmd=="/buffpos"||(root&&sub=="buffpos")){
        auto args=cmd=="/buffpos"?rest(1):rest(2);
        if(args.size()<2){reply="Usage: /buffpos X Y (current "+
          std::to_string(int(cfg.buffX))+" "+std::to_string(int(cfg.buffY))+")";return true;}
        char* end=nullptr;
        const long bx=std::strtol(args[0].c_str(),&end,10);
        const long by=end&&*end==0?std::strtol(args[1].c_str(),&end,10):-1;
        if(end&&*end==0){
          cfg.buffX=std::clamp(float(bx),0.f,16000.f);
          cfg.buffY=std::clamp(float(by),0.f,16000.f);
          Save();
          reply="Buff position "+std::to_string(int(cfg.buffX))+" "+
                std::to_string(int(cfg.buffY));
          return true;
        }
        reply="Usage: /buffpos X Y";
        return true;
      }
      if(cmd=="/sit"||(root&&sub=="sit")){
        auto args=cmd=="/sit"?rest(1):rest(2);
        if(!args.empty()){
          bool wantSit=true;
          if(args[0]=="on"||args[0]=="down"||args[0]=="sit")wantSit=true;
          else if(args[0]=="off"||args[0]=="stand"||args[0]=="up")wantSit=false;
          else{reply="Usage: /sit [on|off] (no argument toggles)";return true;}
          Guard guard;reply=SitCommand(wantSit);return true;
        }
      }
    }
  }
  if (root && (sub.empty() || sub == "menu" || sub == "options")) {
    if (!initialized) {
      reply = "Gusto HUD hooks unavailable for this client.";
      return true;
    }
    Guard guard;
    menu = !menu;
    return true;
  }
  if(root && sub=="bank") { reply=BankExpansionStatus(); return true; }
  bool mapCmd = cmd == "/map" || cmd == "/minimap" ||
                (root && (sub == "map" || sub == "minimap"));
  bool floatCmd = cmd == "/fcd" || (root && sub == "floating");
  bool camCmd = cmd == "/camera" || (root && sub == "camera");
  bool status = root && sub == "status";
  if (!mapCmd && !floatCmd && !camCmd && !status)
    return false;
  if (root && !status) {
    sub = value;
    input >> value;
  }
  if (!initialized) {
    reply = "Gusto HUD hooks unavailable for this client.";
    return true;
  }
  Guard guard;
  auto toggle = [](bool &b, const std::string &s) {
    if (s == "on")
      b = true;
    else if (s == "off")
      b = false;
    else
      b = !b;
  };
  auto parse = [](const std::string &s, float &f) {
    char *end = nullptr;
    f = std::strtof(s.c_str(), &end);
    return !s.empty() && end == s.c_str() + s.size() && std::isfinite(f);
  };
  float f = 0;
  if (status) {
    EnsureEmoticonsLoaded();
    reply = "Gusto HUD: frames=" + std::to_string(hudFrames.load()) +
            ", map lines=" + std::to_string(map.lines.size()) +
            ", effects=" + std::to_string(effects.size()) +
            ", death/FD=" + std::to_string(LifeEffectCount()) + ", laugh=" + std::to_string(skeletonLaughId) +
            ", spawns=" + std::to_string(hudSpawns.size()) +
            ", perf=" + std::string(Tuning().lowSpec?"low-spec":"full") +
            ", cores=" + std::to_string(DetectedCores()) +
            ", maxBarStacks=" + std::to_string(Tuning().maxBarStacks) +
            ", barRange=" + std::to_string(int(cfg.barRange)) +
            " camExtra=" + std::to_string(int(g_barCamExtra)) +
            ", assistBar=" + std::to_string(cfg.assistBar) +
            ", raidBars=" + std::to_string(cfg.raidBars) +
            ", targetRing=" + std::to_string(cfg.targetRing) +
            ", ringStyle=" + std::to_string(cfg.targetRingStyle) +
            ", ringTex=" + (cfg.targetRingTexture.empty() ? std::string("none") : cfg.targetRingTexture) +
            ", timestamps=" + std::to_string(cfg.chatTimestamps) +
            ", triggers=" + std::to_string(triggerRules.size()) +
            "/" + std::to_string(triggerEvents.size()) +
            ", abbrevChat=" + std::to_string(cfg.abbrevChat) +
            ", classTags=" + std::to_string(cfg.classChatColors) +
            ", mainFiltersOff=" + std::to_string(cfg.mainChatFiltersOff) +
            " (" + g_mainFilterDiag + ")" +
            ", crosstalk=" + std::to_string(cfg.crosstalk) +
            " relay=" + (cfg.crosstalkRelay.empty() ? std::string("(not set)") : cfg.crosstalkRelay) +
            " server=" + (CrosstalkServerShortName().empty() ? std::string("(unknown)") : CrosstalkServerShortName()) +
            ", autoConsent=" + std::to_string(cfg.autoConsent) +
            ", " + ExpStatusText() +
            ", buffs=" + std::to_string(localBuffs.size()) +
            ", chatDiag=" + lastChatDiag +
            ", emoticons=" + std::to_string(bubbleEmoticons.size()) +
            ", ringDiag=" + lastRingDiag +
            ", local mana=" + std::to_string(localManaCurrent) + "/" + std::to_string(localManaMaximum) +
            ", input=" + (originalProcessMouse ? "attached" : "unavailable") +
            ", camera=" + (originalSetCameraLens ? "attached" : "waiting") +
            ", zealcam=" + (originalDoCamAI&&originalProcMouse&&originalMouseWheel ? "attached" : "waiting") +
            ", tagArrows=" + (g_tagArrows?(g_tagArrows->Ready()?"ready":"nobuf"):"none") +
            " queued=" + std::to_string(g_tagArrowQueued) +
            ", settings=" + (settingsPath.empty() ? "unavailable" : "saved");
    if (!lastError.empty())
      reply += "; " + lastError;
    return true;
  }
  if (mapCmd) {
    if (sub.empty() || sub == "on" || sub == "off")
      toggle(cfg.minimap, sub);
    else if (sub == "rotate")
      toggle(cfg.rotate, value);
    else if (sub == "autoz")
      toggle(cfg.autoZ, value);
    else if (sub == "reload")
      mapZone.clear();
    else if (sub == "full") {
      fullMap = !fullMap;
      cfg.mapExpanded = fullMap;
    }
    else if (sub == "window")
      toggle(cfg.mapWindowed, value);
    else if (sub == "frame")
      toggle(cfg.mapFrame, value);
    else if (sub == "opacity" && parse(value, f) && f >= 10 && f <= 100)
      cfg.mapOpacity = f / 100.f;
    else if (sub == "external")
      OpenHudExternalMap();
    else if (sub == "scale" && parse(value, f) && f >= .5f && f <= 3)
      cfg.scale = f;
    else if (sub == "zoom" && parse(value, f) && f >= 1 && f <= 5)
      cfg.zoom = int(f) - 1;
    else if (sub == "group")
      toggle(cfg.group, value);
    else if (sub == "labels")
      toggle(cfg.labels, value);
    else {
      reply =
          "Usage: /minimap [on|off|rotate|autoz|group|labels|reload|full|window|frame|opacity 10-100|zoom "
          "1..5|scale 0.5..3]";
      return true;
    }
    reply = std::string("Minimap ") + (cfg.minimap ? "on" : "off") +
            "; range " + std::to_string(int(hud::MapRanges[cfg.zoom])) +
            "; expanded map " + (cfg.mapWindowed ? (cfg.mapFrame ? "windowed, framed" : "windowed, frameless") : "fullscreen");
  } else if (floatCmd) {
    if (sub.empty() || sub == "on" || sub == "off")
      toggle(cfg.floating, sub);
    else if (sub == "bighit" && parse(value, f) && f >= 1 && f <= 100000000)
      cfg.bigHit = int(f);
    else if (sub == "healing")
      toggle(cfg.healing,value);
    else if (sub == "melee")
      toggle(cfg.melee, value);
    else if (sub == "spells")
      toggle(cfg.spells, value);
    else if (sub == "self")
      toggle(cfg.self, value);
    else if (sub == "others")
      toggle(cfg.others, value);
    else {
      reply = "Usage: /fcd [on|off|healing on/off|melee on/off|spells on/off|self "
              "on/off|others on/off|bighit N]";
      return true;
    }
    reply =
        std::string("Floating combat text ") + (cfg.floating ? "on" : "off");
  } else if (camCmd) {
    if (sub.empty() || sub == "on" || sub == "off")
      toggle(cfg.camera, sub);
    else if (sub == "fov" && parse(value, f) && f >= 10 && f <= 100)
      cfg.fov = f;
    else if (sub == "zoom" && parse(value, f) && f >= 5 && f <= 200)
      cfg.maxZoom = f;
    else if (sub == "smooth" && parse(value, f) && f >= 0 && f <= .5f)
      cfg.smoothing = f;
    else if (sub == "sensx" && parse(value, f) && f >= 0 && f <= 2)
      cfg.sensX = f;
    else if (sub == "sensy" && parse(value, f) && f >= 0 && f <= 2)
      cfg.sensY = f;
    else if (sub == "sens3x" && parse(value, f) && f >= 0 && f <= 2)
      cfg.sens3X = f;
    else if (sub == "sens3y" && parse(value, f) && f >= 0 && f <= 2)
      cfg.sens3Y = f;
    else if (sub == "oldsens")
      toggle(cfg.useOldSens, value);
    else if (sub == "camlock")
      toggle(cfg.camLock, value);
    else if (sub == "recasttimers")
      toggle(cfg.recastTimers, value);
    else if (sub == "recastalign")
      toggle(cfg.recastLeftAlign, value);
    else if (sub == "buffclickthru")
      toggle(cfg.buffClickThru, value);
    else if (sub == "selfclickthru")
      toggle(cfg.selfClickThru, value);
    else if (sub == "playerclickthru")
      toggle(cfg.playerClickThru, value);
    else if (sub == "leftclickcon")
      toggle(cfg.leftClickCon, value);
    else if (sub == "dampenlev") {
      toggle(cfg.dampenLev, value);
      ZealSynchronizeLev();
    }
    else if (sub == "pandelay" && parse(value, f) && f >= 0 && f <= 5000)
      cfg.panDelay = int(f);
    else if (sub == "toggleoverhead")
      toggle(cfg.toggleOverheadView, value);
    else if (sub == "togglezeal")
      toggle(cfg.toggleZealView, value);
    else if (sub == "togglefree1")
      toggle(cfg.toggleFree1View, value);
    else if (sub == "togglefree2")
      toggle(cfg.toggleFree2View, value);
    else if (sub == "mode" && parse(value, f) && f >= 0 && f <= 4 &&
             std::floor(f) == f) {
      auto p = VA(0xd1fd9c);
      int v = int(f);
      SIZE_T written;
      if (p)
        WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void *>(p), &v,
                           4, &written);
    } else {
      reply = "Usage: /camera [on|off|fov 10..100|zoom 5..200|sensx/sensy/sens3x/sens3y 0..2|oldsens on/off|mode 0..4]";
      return true;
    }
    UpdateZoom();
    reply = std::string("Camera enhancements ") + (cfg.camera ? "on" : "off") +
            "; FOV " + std::to_string(int(cfg.fov)) + "; zoom " +
            std::to_string(int(cfg.maxZoom)) +
            "; sens " + std::to_string(cfg.sensX) + "/" + std::to_string(cfg.sensY) +
            " (3rd " + std::to_string(cfg.sens3X) + "/" + std::to_string(cfg.sens3Y) +
            ", oldsens " + (cfg.useOldSens ? "on" : "off") + ")";
  }
  Save();
  return true;
}
} // namespace gusto::client::rof2
