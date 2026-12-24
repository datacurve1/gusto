#pragma once
// Map projection / clipping and presentation rules adapted from Zeal and
// Hailstone (MIT). See THIRD_PARTY_NOTICES.md.
#include <cstdint>
#include <array>
#include <deque>
#include <string>
#include <string_view>
#include <vector>
namespace gusto::client::rof2::hud {
constexpr float Pi = 3.14159265358979323846f;
constexpr float MapRanges[] = {150, 300, 600, 1200, 2400};
struct Point {
  float x = 0, y = 0, z = 0;
};
struct Line {
  Point a, b;
  std::uint32_t color = 0xffffffff;
  int layer = 0;
};
struct Label {
  Point p;
  std::uint32_t color = 0xffffffff;
  int size = 1, layer = 0;
  std::string text;
};
struct Map {
  std::vector<Line> lines;
  std::vector<Label> labels;
};
Map ParseMap(std::string_view text, int layer);
bool ValidZoneName(std::string_view name);
Point ProjectMap(Point mapPoint, Point playerWorld, float heading, float radius,
                 float range, bool rotate);
bool ClipCircle(Point &a, Point &b, float radius);
bool ClipRect(Point &a, Point &b, float halfW, float halfH);
float HeightAlpha(float z, float feet, bool enabled, float above, float below);
float Smooth(float current, float target, float dt, float seconds);
float SmoothAngle(float current, float target, float dt, float seconds);
// Resource values absent from the client must never become a fabricated bar.
float ResourceRatio(int current, int maximum);
// Chat percent replacements (Zeal): %n/%mana, %h/%hp, %loc, %th/%targethp,
// %t (target name); %% is a literal percent. A -1 percent or empty string
// leaves its token untouched.
struct ChatPercentValues {
  int manaPct = -1, hpPct = -1, targetHpPct = -1;
  std::string loc, targetName;
};
std::string ExpandChatPercents(std::string_view text,
                               const ChatPercentValues &values);
bool IsChatTextForPercents(std::string_view text);
// RoF2 spawn class byte (1..16) <-> short names.
const char *ClassShortName(int cls);
int ClassIdFromShortName(std::string_view name);
std::vector<int> ParseClassList(std::string_view text);
std::array<int, 16> DefaultClassPriority();
std::string JoinClassIds(const std::vector<int> &ids);
std::string JoinClassFlags(const std::array<bool, 16> &flags);
// Raid bars (Zeal /raidbars): visibility + draw order. Class mode shows a
// member when showAll/always applies or hpPercent is below the class
// threshold (filter classes use options.threshold, others 99); out-of-zone
// members count as 0% and draw grey in the overlay. Group mode shows
// everyone, groups 0..11 then ungrouped, leader first within a group.
struct RaidMemberInfo {
  std::string name;
  int cls = 0, group = -1, hpPercent = 0;
  bool groupLeader = false, inZone = false, self = false, afk = false;
};
struct RaidBarOptions {
  bool byGroup = false, showAll = false;
  int threshold = 100;
  std::array<int, 16> classPriority = DefaultClassPriority();
  std::array<bool, 16> classFilter{}, classAlways{}, classNever{};
};
std::vector<int> OrderRaidBars(const std::vector<RaidMemberInfo> &members,
                               const RaidBarOptions &options);
// Zeal /timestamp modes: 1=[hh:mm:ss tt] 12h, 2=[HH:mm], 3=[HH:mm:ss].
std::string FormatChatTimestamp(int mode, int hour24, int minute, int second);
std::string ParseTellSender(std::string_view text);
std::string StripMercFromChat(std::string_view text);
// True for TAKP spell-damage lines landing on the local player:
// "You were hit by non-melee for N damage." (and the caster-side
// "X hit you for N points of non-melee damage." form). Melee lines
// ("X slashes YOU for N points of damage.") are false.
bool IsDetrimentalSpellHitOnYou(std::string_view text);
// True for TAKP detrimental-effect landing lines on the local player:
// "You are stunned!", "You have been poisoned...", "You slow down.",
// "You are entangled by roots.", "You have been ensnared.", ... (wear
// messages; resists, expiries and can't-cast/attack warnings are false).
bool IsDetrimentalEffectOnYou(std::string_view text);
// Name-returning forms usable for any spawn: ParseDetrimentalSpellHit
// extracts the victim ("Lord Inquisitor Seru was hit by non-melee...",
// "Funes hit <victim> for ... non-melee damage.", self forms give "You");
// ParseDetrimentalEffect extracts the subject of a detrimental wear
// message ("A gorgon is entangled by roots.", "You are stunned!", ...).
bool ParseDetrimentalSpellHit(std::string_view text, std::string &victim);
bool ParseDetrimentalEffect(std::string_view text, std::string &subject);
// True for server-wide broadcast lines ("[SYSTEM] The server will shut
// down in 30 minutes..."), stamped or not. MOTD lines (server or guild)
// are excluded.
bool IsServerWideSystemMessage(std::string_view text);
// Parses eqstr 1023 melee criticals ("%1 Scores a critical hit!(%2)"),
// returning the attacker name (timestamp prefix stripped). Spell crits
// (eqstr 428/1040) and quoted occurrences are false.
bool ParseMeleeCritAttacker(std::string_view text, std::string &attacker);
// Spell-crit forms (eqstr 428 "You deliver a critical blast! (%1)" and
// 1040 "%1 delivers a critical blast! (%2)"); attacker is "You" for 428.
bool ParseSpellCritAttacker(std::string_view text, std::string &attacker);
bool ParseSayChatLine(std::string_view text, std::string &speaker,
                      std::string &message);
struct ChatBubbleSegment {
  std::string text;
  bool link = false;
  std::string body; // dialoglink body (56 hex chars), STML href, or dialog keyword
  bool stml = false;
  bool dialog = false; // [bracketed] NPC dialog option; body is the keyword
  bool emoticon = false; // :name: image token; body is the emoticon key
};
struct DialogLinkInfo {
  bool valid = false;
  int action = 0;
  std::uint32_t itemId = 0;
  std::array<std::uint32_t, 6> aug{};
  int evolving = 0;
  std::uint32_t evolveGroup = 0;
  int evolveLevel = 0;
  std::uint32_t ornamentIcon = 0;
  std::uint32_t hash = 0;
};
DialogLinkInfo DecodeDialogLinkBody(std::string_view body);
std::vector<ChatBubbleSegment> ParseBubbleSegments(std::string_view message);
bool IsTellOrInviteText(std::string_view text);
// Tell tab-completion: "/tell <partial>" -> cycle matching names.
bool ParseTellCompletionPrefix(std::string_view text, std::string &commandPart,
                               std::string &partial);
std::vector<std::string> FilterTellCandidates(
    const std::vector<std::string> &names, std::string_view prefix);
struct TabCompletion {
  std::string prefix;
  std::vector<std::string> candidates;
  int index = -1;
  bool Start(std::string partial, std::vector<std::string> values);
  const std::string *Current() const;
  const std::string *Next(bool reverse);
  void Reset();
};
// Zeal /triggers: "Action^Label^Pattern^DurationSec^ColorHex" (regex_match,
// first matching trigger wins; Add stacks, Refresh replaces same label,
// Clear removes same label).
enum class TriggerAction { Add, Clear, Refresh };
struct TriggerDef {
  TriggerAction action = TriggerAction::Clear;
  std::string label, pattern;
  int durationSec = 0;
  std::uint32_t color = 0xffffffff;
};
bool ParseTriggerLine(std::string_view line, TriggerDef &out);
bool TriggerPatternMatches(const std::string &pattern, std::string_view text);
struct ActiveTrigger {
  std::string label;
  std::uint32_t color = 0xffffffff;
  std::uint64_t bornMs = 0, expiresMs = 0;
};
void ActivateTriggerEvent(std::vector<ActiveTrigger> &active,
                          const TriggerDef &def, std::uint64_t nowMs);
void PruneActiveTriggers(std::vector<ActiveTrigger> &active,
                         std::uint64_t nowMs);
// Zeal /abbreviatedchat: "[prefix] [Sender]: message" rewriting plus
// two-line /random roll pairing. rollPlayer carries the pending roller
// between the two roll lines; suppress=true drops the line entirely.
struct AbbreviatedChatLine {
  bool suppress = false;
  std::string text;
};
AbbreviatedChatLine AbbreviateChatLine(std::string_view text,
                                       std::string_view selfName,
                                       std::string &rollPlayer);
// Zeal target ring styles and colors.
enum class TargetRingStyle { Classic = 0, Dashed = 1, Arrows = 2, Dots = 3, Double = 4 };
constexpr int TargetRingStyleCount = 5;
const char *TargetRingStyleName(int style);
int ParseTargetRingStyle(std::string_view text);
float TargetRingInnerRadius(float outer, float innerPercent);
// Con color for a level pair, mirroring the nameplate tint table.
std::uint32_t ConColorForLevels(int playerLevel, int npcLevel);
// Triangle-wave fade 0..1 for the auto-attack indicator pulse.
float AttackFadeFactor(std::uint64_t nowMs, float cyclesPerSecond);
// Zeal get_target_blink_fade_factor: triangle fade whose cycle time is
// 300ms * speedFactor (minimum 2ms); returns 1 when auto-attack-only
// blinking is requested but the client is not auto-attacking.
float TargetBlinkFadeFactor(std::uint64_t nowMs, float speedFactor,
                            bool autoAttackOnly, bool attacking);
// Zeal notification sounds (tell/invite comboboxes): display label ->
// RoF2 soundassets.txt wav name (lowercase). Index 0 is None.
struct NotificationSound {
  const char *label;
  const char *file;
};
constexpr NotificationSound kNotificationSounds[] = {
    {"None", ""},
    {"Gate", "Teleport.WAV"},
    {"Ka-ching!", "BuyItem.WAV"},
    {"Ding!", "LevelUp.WAV"},
    {"Zoom", "LevDn.WAV"},
    {"Trumpet", "EndQuest.WAV"},
    {"Lightning1", "thunder1.wav"},
    {"Lightning2", "thunder2.wav"},
    {"Fishing", "WaterOut.WAV"},
    {"Arrow", "BowDraw.WAV"},
    {"Uh", "GetHit2FL.WAV"},
    {"Aa-uh", "GetHit4FL.WAV"},
    {"Oof", "GetHit4MB.WAV"},
    {"Gurgle", "Drown_M.WAV"},
    {"OpenBox", "Chest_Op.WAV"},
    {"OpenBag", "itemclth.WAV"},
};
constexpr int NotificationSoundCount =
    int(sizeof(kNotificationSounds) / sizeof(kNotificationSounds[0]));
int FindNotificationSound(std::string_view nameOrFile);
std::string LowerAscii(std::string_view text);
// Player nameplate colors. With both toggles on, class colors take
// over except AFK/LFG/Group/Raid status exceptions for other players.
// Status-only keeps the Zeal priority (PvP > AFK > LD > LFG > Group >
// Raid > Roleplay > Guild > Adventurer). Returns ARGB, or 0 for none.
struct PlayerNameplateStatus {
  bool pvpEnemy = false, pvpAlly = false, afk = false, ld = false,
       lfg = false, guildLfg = false, group = false, raid = false,
       roleplay = false, myGuild = false, otherGuild = false;
  bool self = false;
  int cls = 0;
};
std::uint32_t ClassNameplateColor(int cls);
// Adjustable nameplate palettes (ARGB). Status order: PVP, PvpAlly, AFK,
// LD, LFG, GuildLFG, Group, Raid, Roleplay, MyGuild, OtherGuild,
// Adventurer. Class order follows class ids 1..16. Con order: White,
// Yellow, Red, Blue, LightBlue, Green, Pink(target).
struct NameplatePalettes {
  std::array<std::uint32_t, 12> status{};
  std::array<std::uint32_t, 16> cls{};
  std::array<std::uint32_t, 7> con{};
};
NameplatePalettes DefaultNameplatePalettes();
std::uint32_t PlayerNameplateColor(const PlayerNameplateStatus &status,
                                   bool useStatus, bool useClass,
                                   const NameplatePalettes &palettes);
std::uint32_t PlayerNameplateColor(const PlayerNameplateStatus &status,
                                   bool useStatus, bool useClass);
bool ShowManaBar(bool player, bool self, bool grouped);
bool ShowStaminaBar(bool player);
std::string PetOwnerCaption(std::string_view ownerName);
std::string PetNameplate(std::string_view base, std::string_view ownerName);
std::string AttackNameplate(std::string_view base, bool attacking);
std::string StripMercSuffix(std::string_view base);
std::string StripTagText(std::string_view base, std::string_view tag);
float ArrowScaleFromSlider(float x, float left, float width);
// Low-spec tuning for dual-core machines, applied automatically (there is
// no user toggle): perfMode 0 = low-spec when the process sees <=2 logical
// processors. Modes 1/2 exist for tests.
// Zero fields mean "unlimited / no cap" for the stack and range caps.
struct PerfTuning {
  bool lowSpec = false;
  int maxBarStacks = 0;
  float npcBarRange = 0;
  int spawnRefreshMs = 100;
  int externalMapPublishMs = 100;
  int externalMapPaintMs = 100;
  int circleSegments = 96;
  int mapPosStepDivisor = 150;
};
PerfTuning TuningForCores(int cores, int perfMode);
float EffectiveNpcBarRange(float configured, const PerfTuning &tuning);
// Minimap motion smoothing: extrapolate a snapshot position/heading by
// its velocity since the previous snapshot, capped at one snapshot
// interval, so arrows glide between refreshes instead of stepping.
// Teleports (large jumps) and wild heading swings are not extrapolated.
struct SmoothedSpawnMotion {
  float x = 0, y = 0, heading = 0;
};
SmoothedSpawnMotion SmoothSpawnMotion(float prevX, float prevY,
                                      float prevHeading, float curX,
                                      float curY, float curHeading,
                                      std::uint64_t prevAtMs,
                                      std::uint64_t curAtMs,
                                      std::uint64_t nowMs, bool hasPrev);
// Auto-consent (Zeal): the sender when a tell ends in "Consent me".
std::string ConsentMeTellSender(std::string_view line);
// Zeal /sit on|off: decide whether the native /sit toggle is needed.
// StandState (PlayerClient+0x35c): 0x64 stand, 0x66 casting, 0x6e sit,
// 0x6f duck, 0x73 feign, 0x78 dead (MQ emu-rof2 headers).
enum class SitAction { Sit, Stand, None };
SitAction SitActionFor(std::uint8_t standState, bool wantSit);
// Zeal /fcd font-size steps for floating combat text.
constexpr float FloatTextScales[] = {0.75f, 1.f, 1.25f, 1.5f, 2.f};
// Player-corpse spawn name to owner name ("Corpse of Bob", "Bob's corpse").
std::string StripCorpseOwnerName(std::string_view name);
// RoF2 spawn Type 2 covers PC and NPC corpses alike; a PC corpse is
// identified by its "<Player>'s corpse" name (single capitalized token).
bool IsPlayerCorpseName(std::string_view rawName);
// Experience points/hour from the PcClient Exp field, tracked over a
// rolling two-hour window. Level-ups (raw value resets) are folded into
// a running adjustment so gained points stay monotonic.
// Own-buff timers from PcProfile EQ_Affect entries: Duration is
// remaining server ticks (1 tick = 6 seconds). Out-of-range values
// (permanent/unknown effects) report -1 / "--:--".
int BuffRemainingSeconds(int durationTicks);
std::string FormatBuffDuration(int durationTicks);
// Approximate server-tick phase inferred from mana increases between
// spawn snapshots (no extra polling). Needs two observed regen edges.
struct TickTracker {
  void Sample(std::uint64_t nowMs, int mana, int manaMax, int level);
  double CycleFraction(std::uint64_t nowMs) const;
  std::uint64_t LastTickAt() const { return lastTickAt_; }
  std::uint64_t PeriodMs() const { return periodMs_; }
  int Edges() const { return edges_; }

 private:
  std::uint64_t lastTickAt_ = 0, periodMs_ = 6000;
  int prevMana_ = -1, prevLevel_ = 0, edges_ = 0;
};
struct ExpRateTracker {
  void Add(std::uint64_t nowMs, std::int64_t rawExp, int level);
  void Reset(std::uint64_t nowMs, std::int64_t rawExp, int level);
  double PointsPerHour(std::uint64_t nowMs) const;
  double WindowMinutes(std::uint64_t nowMs) const;
  std::int64_t LastRaw() const { return lastRaw_; }
  std::size_t SampleCount() const { return samples_.size(); }

 private:
  std::deque<std::pair<std::uint64_t, std::int64_t>> samples_;
  std::int64_t adjustment_ = 0, lastRaw_ = 0, lastTotal_ = 0;
  int lastLevel_ = 0;
};
float DistanceSq(Point a, Point b);
// Map-space cull: true when segment a-b (map-file coordinates, so the
// projected offset is point+center) comes within range of the center.
// Rotation-invariant, unlike a screen-space box test.
bool SegmentNearCenter(Point a, Point b, Point center, float range);
bool AttackFlashWhite(std::uint64_t elapsedMs, float changesPerSecond);
std::uint32_t PlayerArrowColor(std::uint32_t id);
std::array<Point, 3> HeadingArrow(Point center, float heading, float size);
struct HealthSample {
  std::uintptr_t identity = 0;
  int current = 0, maximum = 0;
  bool player = false, pet = false, self = false;
};
struct HealingGain { int amount = 0; bool percent = false; };
HealingGain DetectHealing(const HealthSample &before, const HealthSample &after);
// A first press previews the map. Only a second nearby press captures a drag.
struct MinimapGesture {
  bool pressed = false, dragging = false, preview = false, armed = false;
  float lastX = 0, lastY = 0;
  std::uint64_t lastDown = 0;
  bool Press(float x, float y, std::uint64_t now, unsigned doubleMs,
             float toleranceX, float toleranceY);
  void Release(std::uint64_t now);
  void Cancel();
};
struct FloatEffect {
  std::uint32_t target = 0, source = 0;
  std::uintptr_t identity = 0;
  int damage = 0, spell = -1;
  std::uint64_t born = 0;
  bool critical = false, healing = false, percent = false;
  float x = 0, y = 0;
  float Life(std::uint64_t now) const;
  float Alpha(std::uint64_t now) const;
  float Rise(std::uint64_t now) const;
};
} // namespace gusto::client::rof2::hud
