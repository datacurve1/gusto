#include "gusto/client/rof2/hud_model.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <locale>
#include <regex>
#include <unordered_map>
#include <sstream>
namespace gusto::client::rof2::hud {
bool ValidZoneName(std::string_view s) {
  if (s.empty() || s.size() > 127)
    return false;
  for (unsigned char c : s)
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
          (c >= '0' && c <= '9') || c == '_'))
      return false;
  return true;
}
Map ParseMap(std::string_view text, int layer) {
  Map out;
  if (layer < 0 || layer > 3 || text.size() > 16 * 1024 * 1024)
    return out;
  std::istringstream input{std::string(text)};
  input.imbue(std::locale::classic());
  std::string row;
  auto finite = [](Point p) {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) &&
           std::fabs(p.x) < 1e7f && std::fabs(p.y) < 1e7f &&
           std::fabs(p.z) < 1e7f;
  };
  while (std::getline(input, row) &&
         out.lines.size() + out.labels.size() < 100000) {
    if (!row.empty() && row.back() == '\r')
      row.pop_back();
    if (row.size() > 1024)
      continue;
    std::replace(row.begin(), row.end(), ',', ' ');
    std::istringstream s(row);
    s.imbue(std::locale::classic());
    char type = 0;
    s >> type;
    int r = 0, g = 0, b = 0;
    auto color = [&] {
      return 0xff000000u | (std::uint32_t(std::clamp(r, 0, 255)) << 16) |
             (std::uint32_t(std::clamp(g, 0, 255)) << 8) |
             std::uint32_t(std::clamp(b, 0, 255));
    };
    if (type == 'L' || type == 'l') {
      Line l;
      l.layer = layer;
      if (s >> l.a.x >> l.a.y >> l.a.z >> l.b.x >> l.b.y >> l.b.z >> r >> g >>
              b &&
          finite(l.a) && finite(l.b)) {
        l.color = color();
        out.lines.push_back(l);
      }
    } else if (type == 'P' || type == 'p') {
      Label l;
      l.layer = layer;
      if (s >> l.p.x >> l.p.y >> l.p.z >> r >> g >> b >> l.size &&
          finite(l.p)) {
        std::getline(s >> std::ws, l.text);
        if (l.text.empty() || l.text.size() > 256)
          continue;
        std::replace(l.text.begin(), l.text.end(), '_', ' ');
        l.size = std::clamp(l.size, 1, 3);
        l.color = color();
        out.labels.push_back(l);
      }
    }
  }
  return out;
}
Point ProjectMap(Point p, Point player, float heading, float radius,
                 float range, bool rotate) {
  float x = (p.x + player.x) * radius / std::max(range, 1.f),
        y = (p.y + player.y) * radius / std::max(range, 1.f);
  if (!rotate)
    return {x, y, p.z};
  const float a = heading * 2 * Pi / 512.f, cs = std::cos(a), sn = std::sin(a);
  return {x * cs - y * sn, x * sn + y * cs, p.z};
}
bool ClipCircle(Point &a, Point &b, float r) {
  if (!std::isfinite(r) || r <= 0 || !std::isfinite(a.x) ||
      !std::isfinite(a.y) || !std::isfinite(b.x) || !std::isfinite(b.y))
    return false;
  const float dx = b.x - a.x, dy = b.y - a.y, aa = dx * dx + dy * dy;
  const float cc = a.x * a.x + a.y * a.y - r * r;
  if (aa < 1e-12f)
    return cc <= 0;
  const float bb = 2 * (a.x * dx + a.y * dy), disc = bb * bb - 4 * aa * cc;
  if (disc < 0)
    return false;
  const float root = std::sqrt(disc),
              lo = std::max(0.f, (-bb - root) / (2 * aa)),
              hi = std::min(1.f, (-bb + root) / (2 * aa));
  if (lo > hi)
    return false;
  Point start = a;
  a.x = start.x + lo * dx;
  a.y = start.y + lo * dy;
  b.x = start.x + hi * dx;
  b.y = start.y + hi * dy;
  return true;
}
bool ClipRect(Point &a, Point &b, float w, float h) {
  if (!std::isfinite(a.x)||!std::isfinite(a.y)||!std::isfinite(b.x)||!std::isfinite(b.y)||w<=0||h<=0) return false;
  float dx = b.x - a.x, dy = b.y - a.y, lo = 0, hi = 1;
  auto edge = [&](float p, float q) {
    if (std::fabs(p) < 1e-12f)
      return q >= 0;
    float t = q / p;
    if (p < 0)
      lo = std::max(lo, t);
    else
      hi = std::min(hi, t);
    return lo <= hi;
  };
  if (!edge(-dx, a.x + w) || !edge(dx, w - a.x) || !edge(-dy, a.y + h) ||
      !edge(dy, h - a.y))
    return false;
  Point start = a;
  a.x = start.x + lo * dx;
  a.y = start.y + lo * dy;
  b.x = start.x + hi * dx;
  b.y = start.y + hi * dy;
  return true;
}
float HeightAlpha(float z, float feet, bool enabled, float above, float below) {
  if (!enabled)
    return 1;
  float d = z - feet, range = std::max(1.f, d >= 0 ? above : below),
        distance = std::fabs(d);
  return distance <= range
             ? 1.f
             : std::max(.15f, 1.f - (distance - range) / (2 * range) * .85f);
}
float Smooth(float current, float target, float dt, float seconds) {
  if (!std::isfinite(current) || !std::isfinite(target))
    return 0;
  if (!std::isfinite(dt) || !std::isfinite(seconds))
    return current;
  if (seconds <= 0)
    return target;
  return current + (target - current) *
                       (1 - std::exp(-std::clamp(dt, 0.f, .25f) / seconds));
}
float SmoothAngle(float current, float target, float dt, float seconds) {
  float delta = std::remainder(target - current, 512.f);
  return current + Smooth(0, delta, dt, seconds);
}
namespace {
bool TokenEq(std::string_view text, std::string_view lowerToken) {
  if (text.size() < lowerToken.size()) return false;
  for (std::size_t i = 0; i < lowerToken.size(); ++i) {
    char c = text[i];
    if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    if (c != lowerToken[i]) return false;
  }
  return true;
}
std::string PctText(int pct) {
  return std::to_string(std::clamp(pct, 0, 100));
}
} // namespace
std::string ExpandChatPercents(std::string_view text,
                               const ChatPercentValues &values) {
  struct Token { const char *name; int pct; const std::string *word; };
  // Longest first so %targethp/%th win over %t.
  const Token tokens[] = {
      {"%targethp", values.targetHpPct, nullptr},
      {"%mana", values.manaPct, nullptr},
      {"%loc", -1, &values.loc},
      {"%th", values.targetHpPct, nullptr},
      {"%hp", values.hpPct, nullptr},
      {"%n", values.manaPct, nullptr},
      {"%h", values.hpPct, nullptr},
      {"%t", -1, &values.targetName},
  };
  std::string out;
  out.reserve(text.size() + 16);
  for (std::size_t i = 0; i < text.size();) {
    if (text[i] != '%') { out += text[i++]; continue; }
    if (TokenEq(text.substr(i), "%%")) { out += '%'; i += 2; continue; }
    bool matched = false;
    for (const auto &tok : tokens) {
      const std::string_view name = tok.name;
      if (!TokenEq(text.substr(i), name)) continue;
      matched = true;
      if (tok.word) {
        if (!tok.word->empty()) out += *tok.word;
        else out.append(text.substr(i, name.size()));
      } else if (tok.pct >= 0) {
        out += PctText(tok.pct);
      } else {
        out.append(text.substr(i, name.size()));
      }
      i += name.size();
      break;
    }
    if (!matched) out += text[i++];
  }
  return out;
}
bool IsChatTextForPercents(std::string_view text) {
  while (!text.empty() && (text.front() == ' ' || text.front() == '\t'))
    text.remove_prefix(1);
  if (text.empty()) return false;
  if (text.front() != '/') return true;
  const auto end = text.find_first_of(" \t");
  const std::string_view cmd = text.substr(0, end);
  static constexpr std::string_view channels[] = {
      "/tell", "/t", "/say", "/ooc", "/gsay", "/rsay", "/raidsay",
      "/gu", "/guildsay", "/auc", "/me", "/emote", "/shout", "/reply"};
  for (std::string_view channel : channels) {
    std::string lower(cmd);
    for (auto &c : lower)
      if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    if (lower == channel) return true;
  }
  return false;
}
const char *ClassShortName(int cls) {
  switch (cls) {
    case 1: return "WAR"; case 2: return "CLR"; case 3: return "PAL";
    case 4: return "RNG"; case 5: return "SHD"; case 6: return "DRU";
    case 7: return "MNK"; case 8: return "BRD"; case 9: return "ROG";
    case 10: return "SHM"; case 11: return "NEC"; case 12: return "WIZ";
    case 13: return "MAG"; case 14: return "ENC"; case 15: return "BST";
    case 16: return "BER";
    default: return "";
  }
}
int ClassIdFromShortName(std::string_view name) {
  std::string upper;
  for (char c : name) {
    if (c == ' ' || c == '\t' || c == ',') continue;
    upper += (c >= 'a' && c <= 'z') ? char(c - 'a' + 'A') : c;
  }
  for (int cls = 1; cls <= 16; ++cls)
    if (upper == ClassShortName(cls)) return cls;
  return 0;
}
std::vector<int> ParseClassList(std::string_view text) {
  std::vector<int> out;
  std::size_t i = 0;
  while (i < text.size()) {
    while (i < text.size() &&
           (text[i] == ' ' || text[i] == '\t' || text[i] == ','))
      ++i;
    std::size_t j = i;
    while (j < text.size() && text[j] != ' ' && text[j] != '\t' &&
           text[j] != ',')
      ++j;
    if (j > i) {
      const int cls = ClassIdFromShortName(text.substr(i, j - i));
      if (cls && std::find(out.begin(), out.end(), cls) == out.end())
        out.push_back(cls);
    }
    i = j;
  }
  return out;
}
std::array<int, 16> DefaultClassPriority() {
  // Zeal's default: likelihood of needing healing/monitoring first.
  return {1, 3, 5, 14, 12, 7, 4, 9, 15, 8, 2, 10, 6, 13, 11, 16};
}
std::string JoinClassIds(const std::vector<int> &ids) {
  std::string out;
  for (int cls : ids) {
    if (!out.empty()) out += ' ';
    out += ClassShortName(cls);
  }
  return out;
}
std::string JoinClassFlags(const std::array<bool, 16> &flags) {
  std::vector<int> ids;
  for (int cls = 1; cls <= 16; ++cls)
    if (flags[cls - 1]) ids.push_back(cls);
  return JoinClassIds(ids);
}
std::vector<int> OrderRaidBars(const std::vector<RaidMemberInfo> &members,
                               const RaidBarOptions &options) {
  std::vector<int> rank(17, 16);
  for (int i = 0; i < 16; ++i) {
    const int cls = options.classPriority[i];
    if (cls >= 1 && cls <= 16) rank[cls] = i;
  }
  auto classRank = [&](int cls) {
    return cls >= 1 && cls <= 16 ? rank[cls] : 16;
  };
  std::vector<int> order(members.size());
  for (std::size_t i = 0; i < members.size(); ++i) order[i] = int(i);
  std::vector<int> out;
  if (options.byGroup) {
    auto groupKey = [](const RaidMemberInfo &m) {
      return m.group >= 0 && m.group <= 11 ? m.group : 12;
    };
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
      const auto &ma = members[a], &mb = members[b];
      if (groupKey(ma) != groupKey(mb)) return groupKey(ma) < groupKey(mb);
      if (ma.groupLeader != mb.groupLeader) return ma.groupLeader;
      if (classRank(ma.cls) != classRank(mb.cls))
        return classRank(ma.cls) < classRank(mb.cls);
      return ma.name < mb.name;
    });
    return order;
  }
  for (int cls : options.classPriority) {
    if (cls < 1 || cls > 16 || options.classNever[cls - 1]) continue;
    const bool showClass = options.showAll || options.classAlways[cls - 1];
    const int threshold =
        options.classFilter[cls - 1]
            ? std::clamp(options.threshold, 0, 100)
            : 99;
    for (std::size_t i = 0; i < members.size(); ++i) {
      const auto &m = members[i];
      if (m.cls != cls || m.self) continue;
      const int hp = m.inZone ? std::clamp(m.hpPercent, 0, 100) : 0;
      if (!showClass && hp >= threshold) continue;
      out.push_back(int(i));
    }
  }
  // Unknown-class members (no class byte from this client) last, same rule.
  for (std::size_t i = 0; i < members.size(); ++i) {
    const auto &m = members[i];
    if (m.cls >= 1 && m.cls <= 16 && m.cls <= 16 &&
        std::find(options.classPriority.begin(),
                  options.classPriority.end(),
                  m.cls) != options.classPriority.end())
      continue;
    if (m.self) continue;
    const int hp = m.inZone ? std::clamp(m.hpPercent, 0, 100) : 0;
    if (!options.showAll && hp >= 99) continue;
    out.push_back(int(i));
  }
  return out;
}
std::string FormatChatTimestamp(int mode, int hour24, int minute, int second) {
  hour24 = std::clamp(hour24, 0, 23);
  minute = std::clamp(minute, 0, 59);
  second = std::clamp(second, 0, 59);
  char buffer[32]{};
  if (mode == 1) {
    int hour = hour24 % 12;
    if (hour == 0) hour = 12;
    std::snprintf(buffer, sizeof(buffer), "[%02d:%02d:%02d %s]", hour, minute,
                  second, hour24 >= 12 ? "PM" : "AM");
  } else if (mode == 2) {
    std::snprintf(buffer, sizeof(buffer), "[%02d:%02d]", hour24, minute);
  } else if (mode == 3) {
    std::snprintf(buffer, sizeof(buffer), "[%02d:%02d:%02d]", hour24, minute,
                  second);
  } else {
    return {};
  }
  return buffer;
}
std::string ParseTellSender(std::string_view text) {
  // RoF2 wraps sender names in STML/link markup, so strip <...> spans
  // from the sender portion before validating it as a single name token.
  std::size_t pos = std::string_view::npos;
  for (std::string_view marker :
       {" tells you,", " told you,", " says to you,"}) {
    if (const auto found = text.find(marker);
        found != std::string_view::npos && found < pos)
      pos = found;
  }
  if (pos == std::string_view::npos || pos == 0 || pos > 255) return {};
  const std::string_view raw = text.substr(0, pos);
  std::string sender;
  for (std::size_t i = 0; i < raw.size();) {
    if (raw[i] == '<') {
      const auto close = raw.find('>', i);
      if (close == std::string_view::npos) return {};
      i = close + 1;
      continue;
    }
    if (raw[i] == '\x12') { ++i; continue; }
    sender += raw[i++];
  }
  while (!sender.empty() &&
         !((sender.front() >= 'A' && sender.front() <= 'Z') ||
           (sender.front() >= 'a' && sender.front() <= 'z')))
    sender.erase(sender.begin());
  while (!sender.empty() && (sender.back() == ' ' || sender.back() == '\t'))
    sender.pop_back();
  if (sender.empty() || sender.size() > 63) return {};
  for (char c : sender) {
    const auto u = static_cast<unsigned char>(c);
    if (u < 32 || u == 127 || c == ' ' || c == '\t' || c == '\'' ||
        c == '"' || c == '<' || c == '>')
      return {};
  }
  return sender;
}
std::string StripMercFromChat(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  std::size_t i = 0;
  while (i < text.size()) {
    if (text.substr(i, 4) == " (M)") {
      const std::size_t after = i + 4;
      if (after >= text.size() || text[after] == ' ' || text[after] == '\t' ||
          text[after] == ':' || text[after] == '\'') {
        i = after;
        continue;
      }
    }
    out += text[i++];
  }
  return out;
}
bool ParseSayChatLine(std::string_view text, std::string &speaker,
                      std::string &message) {
  speaker.clear();
  message.clear();
  std::string_view t = text;
  while (!t.empty() && (t.front() == ' ' || t.front() == '\t')) t.remove_prefix(1);
  if (!t.empty() && t.front() == '[') {
    const auto close = t.find("] ");
    if (close != std::string_view::npos && close < 32) t.remove_prefix(close + 2);
  }
  auto pos = t.find(" says");
  std::size_t verbLen = 5;
  bool tellVerb = false;
  if (pos == std::string_view::npos) {
    // TAKP group/raid/guild lines read "Bob tells your party, '...'"
    // (and own "You tell your party, '...'"): treat like "says to ...".
    pos = t.find(" tells");
    verbLen = 6;
    tellVerb = pos != std::string_view::npos;
  }
  if (pos == std::string_view::npos) {
    // Own lines read "You say, '...'" (singular verb).
    pos = t.find(" say");
    verbLen = 4;
    tellVerb = false;
  }
  if (pos == std::string_view::npos) {
    pos = t.find(" tell");
    verbLen = 5;
    tellVerb = pos != std::string_view::npos;
  }
  if (pos != std::string_view::npos) {
    const char after = pos + verbLen < t.size() ? t[pos + verbLen] : '\0';
    if (after != ',' && after != ':' && after != ' ' && after != '\t') return false;
  }
  if (pos == std::string_view::npos || pos == 0 || pos > 255) return false;
  const std::string_view raw = t.substr(0, pos);
  std::string cleaned;
  for (std::size_t i = 0; i < raw.size();) {
    if (raw[i] == '<') {
      const auto close = raw.find('>', i);
      if (close == std::string_view::npos) return false;
      i = close + 1;
      continue;
    }
    if (raw[i] == '\x12') { ++i; continue; }
    cleaned += raw[i++];
  }
  auto isAlpha = [](char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
  };
  while (!cleaned.empty() && !isAlpha(cleaned.front())) cleaned.erase(cleaned.begin());
  while (!cleaned.empty() && (cleaned.back() == ' ' || cleaned.back() == '\t'))
    cleaned.pop_back();
  if (cleaned.empty() || cleaned.size() > 63) return false;
  std::string_view rest = t.substr(pos + verbLen); // past " says"/" say"
  while (!rest.empty() && (rest.front() == ' ' || rest.front() == '\t' ||
                            rest.front() == ',' || rest.front() == ':'))
    rest.remove_prefix(1);
  {
    // Strip channel preambles ("to your party", "your raid", ...) so the
    // bubble shows the message only. "tells you" lines are tells, not
    // say bubbles: reject those for tell-verbs (2026-12-24: they were
    // falling through to the emote/zap branch).
    const std::string lowRest = LowerAscii(std::string(rest));
    auto startsWord = [&](const char* w) {
      const std::size_t n = std::string_view(w).size();
      if (lowRest.size() < n || lowRest.compare(0, n, w) != 0) return false;
      const char a = lowRest.size() > n ? lowRest[n] : '\0';
      return a == ',' || a == ':' || a == ' ' || a == '\t' || a == '\0';
    };
    if (tellVerb && startsWord("you")) return false;
    static const char* kPre[] = {"to your party", "to the party", "to your group", "to the group",
                                 "to your raid", "to the raid", "to your guild", "to the guild", "to you",
                                 "your party", "the party", "your group", "the group",
                                 "your raid", "the raid", "your guild", "the guild"};
    for (const char* pre : kPre) {
      if (startsWord(pre)) {
        rest.remove_prefix(std::string_view(pre).size());
        break;
      }
    }
    while (!rest.empty() && (rest.front() == ' ' || rest.front() == '\t' ||
                              rest.front() == ',' || rest.front() == ':'))
      rest.remove_prefix(1);
  }
  if (rest.size() >= 2 && rest.front() == '\'' && rest.back() == '\'')
    rest = rest.substr(1, rest.size() - 2);
  if (rest.empty()) return false;
  speaker = cleaned;
  message = std::string(rest);
  return true;
}
bool ParseDetrimentalSpellHit(std::string_view text, std::string &victim) {
  victim.clear();
  std::string_view t = text;
  while (!t.empty() && (t.front() == ' ' || t.front() == '\t')) t.remove_prefix(1);
  if (!t.empty() && t.front() == '[') {
    const auto close = t.find("] ");
    if (close != std::string_view::npos && close < 32) t.remove_prefix(close + 2);
  }
  const std::string low = LowerAscii(std::string(t));
  if (low.rfind("you were hit by non-melee", 0) == 0 ||
      low.rfind("you are hit by non-melee", 0) == 0) {
    victim = "You";
    return true;
  }
  const std::size_t byIdx = low.find(" was hit by non-melee for ");
  if (byIdx != std::string::npos && byIdx > 0) {
    victim = std::string(t.substr(0, byIdx));
    return true;
  }
  // Caster form: "<Caster> hit <Victim> for N points of non-melee damage."
  for (const char* verb : {" hit ", " hits "}) {
    const std::size_t vi = low.find(verb);
    if (vi == std::string::npos || vi == 0) continue;
    const std::size_t vstart = vi + std::string_view(verb).size();
    const std::size_t fi = low.find(" for ", vstart);
    if (fi == std::string::npos) continue;
    if (low.find("non-melee", fi) == std::string::npos) continue;
    std::string_view seg = t.substr(vstart, fi - vstart);
    while (!seg.empty() && seg.front() == ' ') seg.remove_prefix(1);
    while (!seg.empty() && seg.back() == ' ') seg.remove_suffix(1);
    victim = std::string(seg);
    if (LowerAscii(victim) == "you") victim = "You";
    return !victim.empty();
  }
  return false;
}
bool IsDetrimentalSpellHitOnYou(std::string_view text) {
  std::string victim;
  return ParseDetrimentalSpellHit(text, victim) && LowerAscii(victim) == "you";
}
bool ParseDetrimentalEffect(std::string_view text, std::string &subject) {
  subject.clear();
  std::string_view t = text;
  while (!t.empty() && (t.front() == ' ' || t.front() == '\t')) t.remove_prefix(1);
  if (!t.empty() && t.front() == '[') {
    const auto close = t.find("] ");
    if (close != std::string_view::npos && close < 32) t.remove_prefix(close + 2);
  }
  const std::string low = LowerAscii(std::string(t));
  auto starts = [&](const char* w) { return low.rfind(w, 0) == 0; };
  auto has = [&](const char* w) { return low.find(w) != std::string::npos; };
  // Negatives first: resists, expiries, beneficial protections, the
  // repeated can't-cast/attack warnings, and say/tell lines quoting
  // these words must never zap.
  if (starts("you resist") || starts("you say") || starts("you tell") ||
      has(" says ") || has(" says,") || has(" tells ") ||
      has("no longer") || has("wears off") || has("worn off") ||
      has("protected from") || has("immune") || has("unstunned") ||
      has("can't") || has("*cannot*") || has("cannot cast spells while"))
    return false;
  auto finish = [&](std::string_view subj) {
    while (!subj.empty() && subj.front() == ' ') subj.remove_prefix(1);
    while (!subj.empty() && subj.back() == ' ') subj.remove_suffix(1);
    std::string s(subj);
    const std::string slow = LowerAscii(s);
    if (slow.rfind("your ", 0) == 0) { // body-part subject of the local player
      subject = "You";
      return;
    }
    const std::size_t poss = slow.find("'s ");
    if (poss != std::string::npos)
      s = s.substr(0, poss);
    else if (slow.size() >= 2 && slow.compare(slow.size() - 2, 2, "'s") == 0)
      s = s.substr(0, s.size() - 2);
    subject = s;
  };
  // Self poison body-part lines carry no extractable name.
  if ((starts("your skin steams") || starts("your body is wracked by")) && has("poison")) {
    subject = "You";
    return true;
  }
  static const char* kPhrases[] = {
      " is entangled by roots", " are entangled by roots", " become entangled",
      " is rooted", " are rooted", " has been rooted", " have been rooted",
      " is blinded", " are blinded", " has been blinded", " have been blinded",
      " has been ensnared", " have been ensnared", " is ensnared", " are ensnared",
      " is snared", " are snared", " has been snared", " have been snared",
      " has been mesmerized", " have been mesmerized", " is mesmerized", " are mesmerized",
      " has been diseased", " have been diseased", " is diseased", " are diseased",
      " is stunned", " are stunned", " has been stunned", " have been stunned",
      " has been poisoned", " have been poisoned", " is poisoned", " are poisoned",
      " is wracked by", " are wracked by",
      " is slowed", " are slowed", " has been slowed", " have been slowed",
      " slows to a crawl", " slow down", " slows down", " movement slows",
      " is silenced", " are silenced", " has been silenced", " have been silenced",
      " is charmed", " are charmed", " has been charmed", " have been charmed",
      " fills with fear", " is overcome by fear", " are overcome by fear",
      " is feared", " are feared"};
  for (const char* ph : kPhrases) {
    const std::size_t idx = low.find(ph);
    if (idx == std::string::npos || idx == 0) continue;
    finish(t.substr(0, idx));
    return !subject.empty();
  }
  if (starts("your feet") && (has("entangl") || has("root"))) {
    subject = "You";
    return true;
  }
  return false;
}
bool IsServerWideSystemMessage(std::string_view text) {
  std::string_view t = text;
  while (!t.empty() && (t.front() == ' ' || t.front() == '\t')) t.remove_prefix(1);
  if (!t.empty() && t.front() == '[') {
    // Strip a leading timestamp bracket only ("[07:00:00 AM] ..."); the
    // "[SYSTEM]" tag itself is also bracketed and must survive.
    const auto close = t.find(']');
    if (close != std::string_view::npos && close < 32) {
      const std::string_view inner = t.substr(1, close - 1);
      bool ts = inner.find(':') != std::string_view::npos;
      for (char ch : inner)
        if (!((ch >= '0' && ch <= '9') || ch == ':' || ch == ' ' || ch == 'A' || ch == 'P' || ch == 'M')) ts = false;
      if (ts && close + 1 < t.size() && t[close + 1] == ' ') t.remove_prefix(close + 2);
    }
  }
  if (LowerAscii(std::string(t)).find("message of the day") != std::string::npos) return false;
  return t.size() >= 8 && t.compare(0, 8, "[SYSTEM]") == 0 && (t.size() == 8 || t[8] == ' ');
}
bool ParseMeleeCritAttacker(std::string_view text, std::string &attacker) {
  attacker.clear();
  std::string_view t = text;
  while (!t.empty() && (t.front() == ' ' || t.front() == '\t')) t.remove_prefix(1);
  if (!t.empty() && t.front() == '[') {
    const auto close = t.find(']');
    if (close != std::string_view::npos && close < 32) {
      t.remove_prefix(close + 1);
      while (!t.empty() && t.front() == ' ') t.remove_prefix(1);
    }
  }
  const std::size_t pos = t.find(" Scores a critical hit!(");
  if (pos == std::string_view::npos || pos == 0) return false;
  std::string_view name = t.substr(0, pos);
  while (!name.empty() && name.back() == ' ') name.remove_suffix(1);
  if (name.empty() || name.find('\'') != std::string_view::npos || name.find(',') != std::string_view::npos) return false;
  attacker = std::string(name);
  return true;
}
bool ParseSpellCritAttacker(std::string_view text, std::string &attacker) {
  attacker.clear();
  std::string_view t = text;
  while (!t.empty() && (t.front() == ' ' || t.front() == '\t')) t.remove_prefix(1);
  if (!t.empty() && t.front() == '[') {
    const auto close = t.find(']');
    if (close != std::string_view::npos && close < 32) {
      t.remove_prefix(close + 1);
      while (!t.empty() && t.front() == ' ') t.remove_prefix(1);
    }
  }
  if (t.rfind("You deliver a critical blast!", 0) == 0) {
    attacker = "You";
    return true;
  }
  const std::size_t pos = t.find(" delivers a critical blast! (");
  if (pos == std::string_view::npos || pos == 0) return false;
  std::string_view name = t.substr(0, pos);
  while (!name.empty() && name.back() == ' ') name.remove_suffix(1);
  if (name.empty() || name.find('\'') != std::string_view::npos || name.find(',') != std::string_view::npos) return false;
  attacker = std::string(name);
  return true;
}
bool IsDetrimentalEffectOnYou(std::string_view text) {
  std::string subject;
  return ParseDetrimentalEffect(text, subject) && LowerAscii(subject) == "you";
}
std::vector<ChatBubbleSegment> ParseBubbleSegments(std::string_view message) {
  // TAKP dialoglinks: \x12 + 55 hex chars of link body + display text +
  // \x12 (EQEmu SAY_LINK_BODY_SIZE for RoF2). STML item links arrive as
  // <a href="...">Display</a>. Both yield the display name; other STML
  // tags are dropped for bubble display.
  std::vector<ChatBubbleSegment> out;
  std::string plain;
  auto flushPlain = [&]() {
    if (!plain.empty()) { out.push_back({plain, false}); plain.clear(); }
  };
  std::size_t i = 0;
  while (i < message.size()) {
    if (message[i] == '\x12') {
      const auto close = message.find('\x12', i + 1);
      const std::size_t spanEnd =
          close != std::string_view::npos ? close : message.size();
      const std::string_view body = message.substr(i + 1, spanEnd - i - 1);
      std::string display;
      const bool takpShort = close != std::string_view::npos && body.size() >= 8 && body.size() < 56 &&
                             std::all_of(body.begin(), body.begin() + 7, [](char c) { return c >= '0' && c <= '9'; });
      if (takpShort) {
        display = std::string(body.substr(7));
        if (!display.empty() && display.front() == ' ') display.erase(display.begin());
      } else if (body.size() > 56) {
        display = std::string(body.substr(56));
      } else {
        std::size_t k = 0;
        while (k < body.size() &&
               ((body[k] >= '0' && body[k] <= '9') ||
                (body[k] >= 'A' && body[k] <= 'F') ||
                (body[k] >= 'a' && body[k] <= 'f')))
          ++k;
        display = std::string(body.substr(k));
      }
      if (close == std::string_view::npos) {
        const auto brOpen = display.find('[');
        const auto brClose = brOpen == std::string::npos
                                 ? std::string::npos
                                 : display.find(']', brOpen + 1);
        if (brOpen != std::string::npos && brClose != std::string::npos &&
            brClose > brOpen + 1) {
          if (brOpen > 0) plain += display.substr(0, brOpen);
          flushPlain();
          std::string kw = display.substr(brOpen + 1, brClose - brOpen - 1);
          std::size_t ks = 0, ke = kw.size();
          while (ks < ke && (kw[ks] == ' ' || kw[ks] == '\t')) ++ks;
          while (ke > ks && (kw[ke - 1] == ' ' || kw[ke - 1] == '\t')) --ke;
          kw = kw.substr(ks, ke - ks);
          if (!kw.empty())
            out.push_back({display.substr(brOpen, brClose - brOpen + 1), false, kw, false, true});
          plain += display.substr(brClose + 1);
          i = spanEnd;
          continue;
        }
      }
      flushPlain();
      {
        std::string disp = display.empty() ? std::string("[item]") : display;
        bool isDialog = disp.size() >= 3 && disp.front() == '[' && disp.back() == ']';
        std::string kw;
        if (isDialog) {
          kw = disp.substr(1, disp.size() - 2);
          std::size_t ks = 0, ke = kw.size();
          while (ks < ke && (kw[ks] == ' ' || kw[ks] == '\t')) ++ks;
          while (ke > ks && (kw[ke - 1] == ' ' || kw[ke - 1] == '\t')) --ke;
          kw = kw.substr(ks, ke - ks);
          isDialog = !kw.empty();
        }
        if (isDialog)
          out.push_back({disp, false, kw, false, true});
        else
          out.push_back({disp, true,
                         std::string(body.substr(0, takpShort ? (7 + (body.size() > 7 && body[7] == ' ' ? 1 : 0)) : 56)),
                         false});
      }
      i = close == std::string_view::npos ? message.size() : close + 1;
      continue;
    }
    if (message[i] == '<') {
      const auto close = message.find('>', i);
      if (close != std::string_view::npos) {
        const bool isAnchor = close > i + 1 &&
            (message[i + 1] == 'a' || message[i + 1] == 'A') &&
            (message[i + 2] == ' ' || message[i + 2] == '\t' || message[i + 2] == '>');
        if (isAnchor) {
          const auto endTag = message.find("</a>", close + 1);
          if (endTag != std::string_view::npos) {
            std::string display;
            for (std::size_t k = close + 1; k < endTag;) {
              if (message[k] == '<') {
                const auto c2 = message.find('>', k);
                if (c2 == std::string_view::npos || c2 > endTag) { k = endTag; break; }
                k = c2 + 1;
                continue;
              }
              display += message[k++];
            }
            std::string href;
            {
              const auto hpos = message.find("href", i);
              if (hpos != std::string_view::npos && hpos < close) {
                std::size_t hp = hpos + 4;
                while (hp < close && (message[hp] == ' ' || message[hp] == '\t' || message[hp] == '=')) ++hp;
                if (hp < close && (message[hp] == '"' || message[hp] == '\'')) {
                  const char q = message[hp++];
                  const auto hend = message.find(q, hp);
                  if (hend != std::string_view::npos && hend <= close)
                    href = std::string(message.substr(hp, hend - hp));
                } else {
                  const auto hend = message.find_first_of(" \t>", hp);
                  const std::size_t hend2 = hend == std::string_view::npos ? close : std::min(hend, close);
                  if (hend2 > hp) href = std::string(message.substr(hp, hend2 - hp));
                }
              }
            }
            flushPlain();
            {
              std::string disp = display.empty() ? std::string("[item]") : display;
              bool isDialog = disp.size() >= 3 && disp.front() == '[' && disp.back() == ']';
              std::string kw;
              if (isDialog) {
                kw = disp.substr(1, disp.size() - 2);
                std::size_t ks = 0, ke = kw.size();
                while (ks < ke && (kw[ks] == ' ' || kw[ks] == '\t')) ++ks;
                while (ke > ks && (kw[ke - 1] == ' ' || kw[ke - 1] == '\t')) --ke;
                kw = kw.substr(ks, ke - ks);
                isDialog = !kw.empty();
              }
              if (isDialog)
                out.push_back({disp, false, kw, true, true});
              else
                out.push_back({disp, true, href, true});
            }
            i = endTag + 4;
            continue;
          }
        }
        i = close + 1;
        continue;
      }
    }
    if (message[i] == '[') {
      if (i + 1 < message.size() && message[i + 1] == '\x12') {
        // Dialoglink-bracket form: [\x12<body55>phrase\x12]
        const auto linkClose = message.find('\x12', i + 2);
        if (linkClose != std::string_view::npos &&
            linkClose + 1 < message.size() && message[linkClose + 1] == ']') {
          const std::string_view lbody = message.substr(i + 2, linkClose - i - 2);
          std::string disp;
          if (lbody.size() > 56) {
            disp = std::string(lbody.substr(56));
          } else {
            std::size_t k = 0;
            while (k < lbody.size() &&
                   ((lbody[k] >= '0' && lbody[k] <= '9') ||
                    (lbody[k] >= 'A' && lbody[k] <= 'F') ||
                    (lbody[k] >= 'a' && lbody[k] <= 'f')))
              ++k;
            disp = std::string(lbody.substr(k));
          }
          std::size_t ks = 0, ke = disp.size();
          while (ks < ke && (disp[ks] == ' ' || disp[ks] == '\t')) ++ks;
          while (ke > ks && (disp[ke - 1] == ' ' || disp[ke - 1] == '\t')) --ke;
          disp = disp.substr(ks, ke - ks);
          if (!disp.empty()) {
            flushPlain();
            out.push_back({"[" + disp + "]", false, disp, false, true});
            i = linkClose + 2;
            continue;
          }
        }
      }
      const auto close = message.find(']', i + 1);
      if (close != std::string_view::npos && close > i + 1 && close - i <= 80) {
        std::string keyword(message.substr(i + 1, close - i - 1));
        std::size_t ks = 0, ke = keyword.size();
        while (ks < ke && (keyword[ks] == ' ' || keyword[ks] == '\t')) ++ks;
        while (ke > ks && (keyword[ke - 1] == ' ' || keyword[ke - 1] == '\t')) --ke;
        keyword = keyword.substr(ks, ke - ks);
        if (!keyword.empty()) {
          flushPlain();
          out.push_back({std::string(message.substr(i, close - i + 1)), false, keyword, false, true});
          i = close + 1;
          continue;
        }
      }
    }
    if (message[i] == ':') {
      std::size_t j = i + 1;
      while (j < message.size() && j - i <= 49) { // emoticon tokens up to 48 chars (long Twemoji shortcodes)
        const char c = message[j];
        if (c == ':') break;
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '+' || c == '-')) break;
        ++j;
      }
      if (j < message.size() && message[j] == ':' && j > i + 1) {
        flushPlain();
        std::string ename(message.substr(i + 1, j - i - 1));
        for (char& c : ename) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
        out.push_back({ename, false, ename, false, false, true});
        i = j + 1;
        continue;
      }
    }
    plain += message[i++];
  }
  flushPlain();
  if (out.empty()) out.push_back({std::string(message), false});
  return out;
}
DialogLinkInfo DecodeDialogLinkBody(std::string_view body) {
  DialogLinkInfo info;
  if (body.size() < 56) {
    // TAKP short forms: pure decimal id, or %07d id + optional space + name.
    const bool allDigits = !body.empty() &&
        std::all_of(body.begin(), body.end(), [](char c) { return c >= '0' && c <= '9'; });
    if (allDigits && body.size() <= 7) {
      std::uint32_t id = 0;
      for (char c : body) id = id * 10 + std::uint32_t(c - '0');
      info.itemId = id;
      info.valid = id != 0;
      return info;
    }
    if (body.size() >= 8 &&
        std::all_of(body.begin(), body.begin() + 7, [](char c) { return c >= '0' && c <= '9'; })) {
      std::uint32_t id = 0;
      for (int i = 0; i < 7; ++i) id = id * 10 + std::uint32_t(body[i] - '0');
      info.itemId = id;
      info.valid = id != 0;
      return info;
    }
    return info;
  }
  auto hexAt = [&](std::size_t pos, std::size_t len) -> std::uint32_t {
    std::uint32_t v = 0;
    for (std::size_t i = 0; i < len && pos + i < body.size(); ++i) {
      const char c = body[pos + i];
      v <<= 4;
      if (c >= '0' && c <= '9') v |= std::uint32_t(c - '0');
      else if (c >= 'A' && c <= 'F') v |= std::uint32_t(c - 'A' + 10);
      else if (c >= 'a' && c <= 'f') v |= std::uint32_t(c - 'a' + 10);
      else return 0;
    }
    return v;
  };
  info.action = int(hexAt(0, 1));
  info.itemId = hexAt(1, 5);
  for (int i = 0; i < 6; ++i) info.aug[i] = hexAt(6 + i * 5, 5);
  info.evolving = int(hexAt(36, 1));
  info.evolveGroup = hexAt(37, 4);
  info.evolveLevel = int(hexAt(41, 2));
  info.ornamentIcon = hexAt(43, 5);
  info.hash = hexAt(48, 8);
  info.valid = true;
  return info;
}
bool IsTellOrInviteText(std::string_view text) {
  return !ParseTellSender(text).empty() ||
         text.find(" invites you to join ") != std::string_view::npos;
}
bool ParseTellCompletionPrefix(std::string_view text,
                               std::string &commandPart,
                               std::string &partial) {
  commandPart.clear();
  partial.clear();
  std::size_t i = 0;
  while (i < text.size() && (text[i] == ' ' || text[i] == '\t')) ++i;
  const std::size_t cmdStart = i;
  while (i < text.size() && text[i] != ' ' && text[i] != '\t') ++i;
  const std::string_view cmd = text.substr(cmdStart, i - cmdStart);
  std::string lower(cmd);
  for (auto &c : lower)
    if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
  if (lower != "/tell" && lower != "/t" && lower != "/consent") return false;
  while (i < text.size() && (text[i] == ' ' || text[i] == '\t')) ++i;
  if (i == cmdStart + cmd.size()) return false; // no separator typed
  for (std::size_t j = i; j < text.size(); ++j) {
    const unsigned char c = static_cast<unsigned char>(text[j]);
    if (!(std::isalpha(c) || c == '-' || c == '\'')) return false;
  }
  commandPart = std::string(text.substr(0, i));
  partial = std::string(text.substr(i));
  return true;
}
std::vector<std::string> FilterTellCandidates(
    const std::vector<std::string> &names, std::string_view prefix) {
  std::vector<std::string> out;
  for (const std::string &name : names) {
    if (name.size() < prefix.size()) continue;
    bool match = true;
    for (std::size_t i = 0; i < prefix.size(); ++i) {
      char a = name[i], b = prefix[i];
      if (a >= 'A' && a <= 'Z') a = char(a - 'A' + 'a');
      if (b >= 'A' && b <= 'Z') b = char(b - 'A' + 'a');
      if (a != b) { match = false; break; }
    }
    if (!match) continue;
    bool dup = false;
    for (const auto &kept : out)
      if (kept == name) { dup = true; break; }
    if (!dup) out.push_back(name);
  }
  return out;
}
bool TabCompletion::Start(std::string partial,
                          std::vector<std::string> values) {
  prefix = std::move(partial);
  candidates = std::move(values);
  index = -1;
  return !candidates.empty();
}
const std::string *TabCompletion::Current() const {
  if (index < 0 || index >= int(candidates.size())) return nullptr;
  return &candidates[size_t(index)];
}
const std::string *TabCompletion::Next(bool reverse) {
  if (candidates.empty()) return nullptr;
  const int count = int(candidates.size());
  if (reverse)
    index = index <= 0 ? count - 1 : index - 1;
  else
    index = index + 1 >= count ? 0 : index + 1;
  return &candidates[size_t(index)];
}
void TabCompletion::Reset() {
  prefix.clear();
  candidates.clear();
  index = -1;
}
bool ParseTriggerLine(std::string_view line, TriggerDef &out) {
  std::vector<std::string_view> fields;
  std::size_t start = 0;
  for (;;) {
    const auto pos = line.find('^', start);
    if (pos == std::string_view::npos) {
      fields.push_back(line.substr(start));
      break;
    }
    fields.push_back(line.substr(start, pos - start));
    start = pos + 1;
  }
  if (fields.size() != 5) return false;
  TriggerDef def;
  if (fields[0] == "Add") def.action = TriggerAction::Add;
  else if (fields[0] == "Refresh") def.action = TriggerAction::Refresh;
  else if (fields[0] == "Clear") def.action = TriggerAction::Clear;
  else return false;
  def.label = std::string(fields[1]);
  def.pattern = std::string(fields[2]);
  if (def.label.empty() || def.pattern.empty()) return false;
  int duration = 0;
  const auto dur = std::from_chars(fields[3].data(),
                                   fields[3].data() + fields[3].size(),
                                   duration);
  if (dur.ec != std::errc{} || dur.ptr != fields[3].data() + fields[3].size() ||
      duration < 0 || duration > 36000)
    return false;
  def.durationSec = duration;
  unsigned long color = 0;
  std::string colorText(fields[4]);
  try {
    std::size_t used = 0;
    color = std::stoul(colorText, &used, 0);
    if (used != colorText.size()) return false;
  } catch (...) {
    return false;
  }
  def.color = std::uint32_t(color);
  try {
    const std::regex compiled(def.pattern);
    (void)compiled;
  } catch (const std::regex_error &) {
    return false;
  }
  out = std::move(def);
  return true;
}
bool TriggerPatternMatches(const std::string &pattern, std::string_view text) {
  try {
    return std::regex_match(text.begin(), text.end(), std::regex(pattern));
  } catch (const std::regex_error &) {
    return false;
  }
}
void ActivateTriggerEvent(std::vector<ActiveTrigger> &active,
                          const TriggerDef &def, std::uint64_t nowMs) {
  if (def.action == TriggerAction::Clear) {
    std::erase_if(active, [&](const ActiveTrigger &e) {
      return e.label == def.label;
    });
    return;
  }
  if (def.action == TriggerAction::Refresh) {
    std::erase_if(active, [&](const ActiveTrigger &e) {
      return e.label == def.label;
    });
  }
  active.push_back({def.label, def.color, nowMs,
                    nowMs + std::uint64_t(def.durationSec) * 1000});
}
void PruneActiveTriggers(std::vector<ActiveTrigger> &active,
                         std::uint64_t nowMs) {
  std::erase_if(active, [&](const ActiveTrigger &e) {
    return nowMs >= e.expiresMs;
  });
}
AbbreviatedChatLine AbbreviateChatLine(std::string_view text,
                                       std::string_view selfName,
                                       std::string &rollPlayer) {
  AbbreviatedChatLine out;
  out.text = std::string(text);
  if (text.size() > 1024) return out;
  // Incoming RoF2 lines wrap sender names in link markup
  // (<a href="...">Name</a> tells you, ...), which breaks quote/verb
  // parsing. Parse a tag-stripped copy; the original is kept for the
  // no-match return above.
  std::string cleanedStorage;
  std::vector<std::size_t> cleanMap;
  const std::string_view originalText = text;
  std::string_view cleaned = text;
  if (text.find('<') != std::string_view::npos ||
      text.find('\x12') != std::string_view::npos) {
    cleanedStorage.reserve(text.size());
    cleanMap.reserve(text.size());
    for (std::size_t i = 0; i < text.size();) {
      if (text[i] == '<') {
        const auto close = text.find('>', i);
        if (close == std::string_view::npos) break;
        i = close + 1;
        continue;
      }
      // EQ name links wrap senders in \x12 markers (with a leading token
      // digit); drop the marker bytes, sender cleanup removes the rest.
      // cleanMap records cleaned->original offsets so message links can
      // be restored byte-for-byte below.
      if (text[i] == '\x12') { ++i; continue; }
      cleanMap.push_back(i);
      cleanedStorage += text[i++];
    }
    cleaned = cleanedStorage;
  }
  text = cleaned;
  auto trimRight = [](std::string_view s) {
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
    return s;
  };
  // /random rolls (two lines); suffix may be "." or ".**".
  auto stripRollSuffix = [&](std::string_view s) {
    s = trimRight(s);
    if (s.ends_with(".**")) return s.substr(0, s.size() - 3);
    if (s.ends_with('.')) return s.substr(0, s.size() - 1);
    return std::string_view{};
  };
  const std::string_view rollPlayerPrefix = "**A Magic Die is rolled by ";
  if (text.starts_with(rollPlayerPrefix)) {
    const std::string_view name = stripRollSuffix(text.substr(rollPlayerPrefix.size()));
    bool valid = !name.empty();
    for (char c : name) {
      const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                      (c >= '0' && c <= '9') || c == '_';
      if (!ok) valid = false;
    }
    if (valid) {
      rollPlayer = std::string(name);
      out.suppress = true;
      out.text.clear();
      return out;
    }
  }
  const std::string_view rollMid = "**It could have been any number from ";
  if (text.starts_with(rollMid)) {
    std::string_view rest = text.substr(rollMid.size());
    auto parseNum = [](std::string_view &s) {
      std::size_t n = 0;
      while (n < s.size() && s[n] >= '0' && s[n] <= '9') ++n;
      std::string_view digits = s.substr(0, n);
      s.remove_prefix(n);
      return digits;
    };
    const std::string_view lo = parseNum(rest);
    if (rest.starts_with(" to ")) {
      rest.remove_prefix(4);
      const std::string_view hi = parseNum(rest);
      const std::string_view tail = ", but this time it turned up a ";
      if (!lo.empty() && !hi.empty() && rest.starts_with(tail)) {
        rest.remove_prefix(tail.size());
        const std::string_view val = stripRollSuffix(rest);
        if (!val.empty()) {
          if (rollPlayer.empty()) rollPlayer = "?????";
          out.text = "[" + std::string(lo) + "-" + std::string(hi) + "]: " +
                     std::string(val) + " rolled by " + rollPlayer + ".";
          rollPlayer.clear();
          return out;
        }
      }
    }
    return out;
  }
  // Speech lines: "<head>,? '<message>'", message spans first..last quote.
  const auto firstQuote = text.find('\'');
  if (firstQuote == std::string_view::npos) return out;
  const auto lastQuote = text.rfind('\'');
  if (lastQuote <= firstQuote) return out;
  if (!trimRight(text.substr(lastQuote + 1)).empty()) return out;
  std::string_view head = trimRight(text.substr(0, firstQuote));
  if (head.ends_with(',')) head = trimRight(head.substr(0, head.size() - 1));
  const std::string_view message =
      text.substr(firstQuote + 1, lastQuote - firstQuote - 1);
  std::string sender, prefix;
  auto setSender = [&](std::string_view s) {
    s = trimRight(s);
    while (!s.empty() && !((s.front() >= 'A' && s.front() <= 'Z') ||
                            (s.front() >= 'a' && s.front() <= 'z')))
      s.remove_prefix(1);
    sender = std::string(s);
    if (sender == "You" && !selfName.empty()) sender = std::string(selfName);
  };
  bool matched = false;
  static constexpr std::string_view channelPhrases[] = {
      " says to your ", " says to the ", " tells your ", " tells the "};
  for (std::string_view phrase : channelPhrases) {
    const auto at = head.find(phrase);
    if (at == std::string_view::npos) continue;
    const std::string_view channel = head.substr(at + phrase.size());
    if (channel == "party" || channel == "group") { setSender(head.substr(0, at)); prefix = "P"; matched = true; }
    else if (channel == "raid") { setSender(head.substr(0, at)); prefix = "R"; matched = true; }
    else if (channel == "guild") { setSender(head.substr(0, at)); prefix = "G"; matched = true; }
    break;
  }
  if (!matched) {
    struct Suffix { std::string_view text; const char *prefix; };
    static constexpr Suffix suffixes[] = {
        {" tells you", "Fr"}, {" told you", "Fr"},
        {" says out of character", "O"},
        {" auctions", "A"}, {" auction", "A"},
        {" shouts", "Sh"}, {" shout", "Sh"},
        {" says", "S"}, {" say", "S"}, {" BROADCAST", "B"}};
    for (const auto &suf : suffixes) {
      if (head.ends_with(suf.text)) {
        setSender(head.substr(0, head.size() - suf.text.size()));
        prefix = suf.prefix;
        matched = true;
        break;
      }
    }
  }
  if (!matched && head.starts_with("You tell ")) {
    setSender("You");
    prefix = "Fr";
    matched = true;
  }
  if (!matched) {
    // Numeric channel: "<sender> says to <word>:<digits>".
    const auto toAt = head.find(" says to ");
    if (toAt != std::string_view::npos) {
      const std::string_view rest = head.substr(toAt + 9);
      const auto colon = rest.find(':');
      if (colon != std::string_view::npos && colon > 0) {
        bool wordOk = true;
        for (std::size_t i = 0; i < colon; ++i) {
          const char c = rest[i];
          if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                (c >= '0' && c <= '9') || c == '_'))
            wordOk = false;
        }
        const std::string_view digits = rest.substr(colon + 1);
        bool numOk = !digits.empty();
        for (char c : digits)
          if (c < '0' || c > '9') numOk = false;
        if (wordOk && numOk) {
          setSender(head.substr(0, toAt));
          prefix = std::string(digits);
          matched = true;
        }
      }
    }
  }
  if (!matched || sender.empty()) return out;
  std::string_view messageOrig = message;
  if (!cleanMap.empty() && firstQuote < cleanMap.size() &&
      lastQuote > firstQuote && lastQuote < cleanMap.size()) {
    const std::size_t oStart = cleanMap[firstQuote] + 1;
    const std::size_t oEnd = cleanMap[lastQuote];
    if (oStart < oEnd && oEnd <= originalText.size())
      messageOrig = originalText.substr(oStart, oEnd - oStart);
  }
  out.text = "[" + prefix + "] [" + sender + "]: " + std::string(messageOrig);
  return out;
}
const char *TargetRingStyleName(int style) {
  switch (style) {
    case 0: return "classic";
    case 1: return "dashed";
    case 2: return "arrows";
    case 3: return "dots";
    case 4: return "double";
    default: return "";
  }
}
int ParseTargetRingStyle(std::string_view text) {
  if (text.size() == 1 && text[0] >= '0' && text[0] <= '4')
    return text[0] - '0';
  std::string lower;
  for (char c : text)
    lower += (c >= 'A' && c <= 'Z') ? char(c - 'A' + 'a') : c;
  for (int i = 0; i < TargetRingStyleCount; ++i)
    if (lower == TargetRingStyleName(i)) return i;
  return -1;
}
float TargetRingInnerRadius(float outer, float innerPercent) {
  if (!std::isfinite(outer) || outer <= 0) return 0;
  if (!std::isfinite(innerPercent)) innerPercent = .5f;
  innerPercent = std::clamp(innerPercent, 0.f, .95f);
  return outer * (1.f - innerPercent);
}
std::uint32_t ConColorForLevels(int playerLevel, int npcLevel) {
  // Same thresholds/palette as the nameplate con tints (nameplate_hooks).
  constexpr std::uint32_t kWhite = 0xfff0f0f0, kYellow = 0xfff0f000,
                          kRed = 0xfff00000, kBlue = 0xff0040f0,
                          kLightBlue = 0xff00f0f0, kGreen = 0xff00f000;
  if (playerLevel <= 0 || npcLevel <= 0) return kWhite;
  const int difference = npcLevel - playerLevel;
  if (difference == 0) return kWhite;
  if (difference > 0) return difference <= 3 ? kYellow : kRed;
  int greenThreshold = -16, lightBlueThreshold = -11;
  if (playerLevel <= 7) { greenThreshold = -4; lightBlueThreshold = -4; }
  else if (playerLevel <= 8) { greenThreshold = -5; lightBlueThreshold = -4; }
  else if (playerLevel <= 12) { greenThreshold = -6; lightBlueThreshold = -4; }
  else if (playerLevel <= 16) { greenThreshold = -7; lightBlueThreshold = -5; }
  else if (playerLevel <= 20) { greenThreshold = -8; lightBlueThreshold = -6; }
  else if (playerLevel <= 24) { greenThreshold = -9; lightBlueThreshold = -7; }
  else if (playerLevel <= 28) { greenThreshold = -10; lightBlueThreshold = -8; }
  else if (playerLevel <= 30) { greenThreshold = -11; lightBlueThreshold = -9; }
  else if (playerLevel <= 32) { greenThreshold = -12; lightBlueThreshold = -9; }
  else if (playerLevel <= 36) { greenThreshold = -13; lightBlueThreshold = -10; }
  else if (playerLevel <= 40) { greenThreshold = -11; lightBlueThreshold = -6; }
  else if (playerLevel <= 44) { greenThreshold = -16; lightBlueThreshold = -12; }
  else if (playerLevel <= 48) { greenThreshold = -17; lightBlueThreshold = -13; }
  else if (playerLevel <= 52) { greenThreshold = -18; lightBlueThreshold = -14; }
  else if (playerLevel <= 54) { greenThreshold = -19; lightBlueThreshold = -15; }
  else if (playerLevel <= 56) { greenThreshold = -20; lightBlueThreshold = -15; }
  else if (playerLevel <= 60) { greenThreshold = -21; lightBlueThreshold = -16; }
  else if (playerLevel <= 61) { greenThreshold = -19; lightBlueThreshold = -14; }
  else if (playerLevel <= 62) { greenThreshold = -17; lightBlueThreshold = -12; }
  if (difference <= greenThreshold) return kGreen;
  if (difference <= lightBlueThreshold) return kLightBlue;
  return kBlue;
}
float AttackFadeFactor(std::uint64_t nowMs, float cyclesPerSecond) {
  if (!std::isfinite(cyclesPerSecond) || cyclesPerSecond <= 0) return 1.f;
  const double phase = std::fmod(double(nowMs) * double(cyclesPerSecond) / 1000., 1.);
  const float tri = phase < .5 ? float(phase * 2.) : float(2. - phase * 2.);
  return std::clamp(tri, 0.f, 1.f);
}
float TargetBlinkFadeFactor(std::uint64_t nowMs, float speedFactor,
                            bool autoAttackOnly, bool attacking) {
  // Zeal::Game::get_target_blink_fade_factor (game_functions.cpp).
  if (autoAttackOnly && !attacking) return 1.f;
  const float cycleTimeMs =
      std::max(2.f, (!std::isfinite(speedFactor) || speedFactor <= 0)
                        ? 2.f
                        : 300.f * speedFactor);
  const float fraction =
      float(std::fmod(double(nowMs), double(cycleTimeMs))) / cycleTimeMs;
  const float fade = fraction < .5f ? fraction * 2.f : (1.f - fraction) * 2.f;
  return std::clamp(fade, 0.f, 1.f);
}
std::string LowerAscii(std::string_view text) {
  std::string out;
  for (char c : text)
    out += (c >= 'A' && c <= 'Z') ? char(c - 'A' + 'a') : c;
  return out;
}
int FindNotificationSound(std::string_view nameOrFile) {
  std::string lower;
  for (char c : nameOrFile)
    lower += (c >= 'A' && c <= 'Z') ? char(c - 'A' + 'a') : c;
  for (int i = 0; i < NotificationSoundCount; ++i) {
    std::string label, file;
    for (char c : std::string_view(kNotificationSounds[i].label))
      label += (c >= 'A' && c <= 'Z') ? char(c - 'A' + 'a') : c;
    for (char c : std::string_view(kNotificationSounds[i].file))
      file += (c >= 'A' && c <= 'Z') ? char(c - 'A' + 'a') : c;
    if (lower == label || (!file.empty() && lower == file)) return i;
  }
  return -1;
}
std::uint32_t ClassNameplateColor(int cls) {
  switch (cls) {
    case 1: return 0xffc78c46;  // WAR
    case 2: return 0xffffffff;  // CLR
    case 3: return 0xfff58cba;  // PAL
    case 4: return 0xff178019;  // RNG
    case 5: return 0xff808080;  // SHD
    case 6: return 0xff228b22;  // DRU
    case 7: return 0xff20b2aa;  // MNK
    case 8: return 0xffa0a0a0;  // BRD
    case 9: return 0xff696969;  // ROG
    case 10: return 0xff00ced1; // SHM
    case 11: return 0xff006400; // NEC
    case 12: return 0xff4169e1; // WIZ
    case 13: return 0xffdc143c; // MAG
    case 14: return 0xffff00ff; // ENC
    case 15: return 0xff8b4513; // BST
    case 16: return 0xffff4500; // BER
    default: return 0;
  }
}
NameplatePalettes DefaultNameplatePalettes() {
  NameplatePalettes pal;
  pal.status = {0xffff0000u, 0xffff8080u, 0xffff8000u, 0xffff0000u,
                0xffffff00u, 0xffffffa0u, 0xff90ee90u, 0xffe6c8ffu,
                0xffa020f0u, 0xffffffffu, 0xffffff80u, 0xff4080ffu};
  for (int i = 0; i < 16; ++i) pal.cls[i] = ClassNameplateColor(i + 1);
  pal.con = {0xfff0f0f0u, 0xfff0f000u, 0xfff00000u, 0xff0040f0u,
             0xff00f0f0u, 0xff00f000u, 0xffff50b4u};
  return pal;
}
std::uint32_t PlayerNameplateColor(const PlayerNameplateStatus &s,
                                   bool useStatus, bool useClass,
                                   const NameplatePalettes &pal) {
  // With both toggles on, class colors take over the nameplate except
  // for other players who are AFK / LFG / grouped / raided, which keep
  // their status colors (AFK > LFG > Group > Raid).
  if (useClass && s.cls >= 1 && s.cls <= 16) {
    if (useStatus && !s.self) {
      if (s.afk) return pal.status[2];
      if (s.lfg) return pal.status[s.guildLfg ? 5 : 4];
      if (s.group) return pal.status[6];
      if (s.raid) return pal.status[7];
    }
    return pal.cls[s.cls - 1];
  }
  if (useStatus) {
    // Zeal get_player_color_index priority over the status palette.
    if (s.pvpEnemy) return pal.status[0];
    if (s.pvpAlly) return pal.status[1];
    if (s.afk) return pal.status[2];
    if (s.ld) return pal.status[3];
    if (s.lfg) return pal.status[s.guildLfg ? 5 : 4];
    if (s.group) return pal.status[6];
    if (s.raid) return pal.status[7];
    if (s.roleplay) return pal.status[8];
    if (s.myGuild) return pal.status[9];
    if (s.otherGuild) return pal.status[10];
    return pal.status[11]; // Adventurer default
  }
  return 0;
}
std::uint32_t PlayerNameplateColor(const PlayerNameplateStatus &s,
                                   bool useStatus, bool useClass) {
  return PlayerNameplateColor(s, useStatus, useClass, DefaultNameplatePalettes());
}
bool ShowManaBar(bool player, bool self, bool grouped) { return player && (self || grouped); }
bool ShowStaminaBar(bool player) { return player; }
std::string PetOwnerCaption(std::string_view name) {
  if (name.empty() || name.size()>63) return {};
  for (unsigned char c:name) if (c<32 || c==127) return {};
  return "("+std::string(name)+"'s pet)";
}
std::string PetNameplate(std::string_view base,std::string_view owner) {
  std::string result;
  while (!base.empty()) {
    auto split=base.find('\n'); auto line=base.substr(0,split);
    const bool ownerLine=line.starts_with("(") && (line.ends_with("'s pet)") || line.ends_with("'s Pet)"));
    if (!ownerLine) { if (!result.empty()) result+='\n'; result+=line; }
    if (split==base.npos) break;
    base.remove_prefix(split+1);
  }
  auto caption=PetOwnerCaption(owner);
  if (!caption.empty()) { if (!result.empty()) result+='\n'; result+=caption; }
  return result;
}
std::string StripMercSuffix(std::string_view base) {
  auto split = base.find('\n');
  auto first = base.substr(0, split);
  if (first.ends_with(" (M)")) first.remove_suffix(4);
  std::string out(first);
  if (split != std::string_view::npos) { out += '\n'; out += base.substr(split + 1); }
  return out;
}
std::string AttackNameplate(std::string_view base,bool attack) {
  auto split=base.find('\n'); auto first=base.substr(0,split);
  if (first.starts_with(">>") && first.ends_with("<<") && first.size()>=4)
    first=first.substr(2,first.size()-4);
  std::string result=attack ? ">>"+std::string(first)+"<<" : std::string(first);
  if (split!=base.npos) result+=base.substr(split);
  return result;
}
std::string StripTagText(std::string_view base,std::string_view tag) {
  // Tag text is drawn with the tag icon, not in the nameplate sprite
  // (stacked sprite lines overlap the name). Strip every legacy form
  // in which it was embedded in the sprite text.
  if (tag.empty())
    return std::string(base);
  auto text=base;
  const std::string prefix=std::string(tag)+"\n";
  const std::string inlinePrefix=std::string(tag)+" ";
  if (text.starts_with(prefix))
    text.remove_prefix(prefix.size());
  else if (text.starts_with(inlinePrefix))
    text.remove_prefix(inlinePrefix.size());
  const std::string suffix=" "+std::string(tag);
  if (text.size()>suffix.size() && text.ends_with(suffix))
    text.remove_suffix(suffix.size());
  return std::string(text);
}
PerfTuning TuningForCores(int cores, int perfMode) {
  perfMode = std::clamp(perfMode, 0, 2);
  const bool low = perfMode == 2 || (perfMode == 0 && cores >= 1 && cores <= 2);
  if (!low) return {};
  // Single-core budget: everything halved again versus dual-core. The
  // game thread, draw sweeps, and the external-map thread all share one
  // core, so refresh/publish cadences and bar counts drop further.
  if (perfMode == 0 && cores == 1)
    return {true, 8, 40.f, 300, 300, 300, 24, 40};
  // Dual-core budget: fewer, nearer bar stacks (nearest-first, with
  // self/target/group exempt in the caller), a shorter NPC/pet bar range,
  // and every periodic sweep/poll roughly halved. NPC range 50 keeps bars
  // to the pull/melee bubble; lower it further with the distance slider
  // (10 units = melee only).
  return {true, 16, 50.f, 200, 200, 200, 32, 150};
}
float EffectiveNpcBarRange(float configured, const PerfTuning &tuning) {
  if (!tuning.lowSpec || tuning.npcBarRange <= 0 ||
      !std::isfinite(configured))
    return configured;
  return std::min(configured, tuning.npcBarRange);
}
SmoothedSpawnMotion SmoothSpawnMotion(float prevX, float prevY,
                                      float prevHeading, float curX,
                                      float curY, float curHeading,
                                      std::uint64_t prevAtMs,
                                      std::uint64_t curAtMs,
                                      std::uint64_t nowMs, bool hasPrev) {
  SmoothedSpawnMotion out{curX, curY, curHeading};
  if (!hasPrev || curAtMs <= prevAtMs || nowMs <= curAtMs)
    return out;
  const std::uint64_t interval = curAtMs - prevAtMs;
  const std::uint64_t age = std::min(nowMs - curAtMs, interval);
  const float fraction = float(age) / float(interval);
  const float dx = curX - prevX, dy = curY - prevY;
  const float distance = std::hypot(dx, dy);
  if (std::isfinite(distance) && distance <= 30.f) {
    out.x += dx * fraction;
    out.y += dy * fraction;
  }
  float headingDelta = curHeading - prevHeading;
  while (headingDelta > 256.f)
    headingDelta -= 512.f;
  while (headingDelta < -256.f)
    headingDelta += 512.f;
  if (std::isfinite(headingDelta) && std::fabs(headingDelta) <= 128.f) {
    out.heading = curHeading + headingDelta * fraction;
    while (out.heading < 0)
      out.heading += 512.f;
    while (out.heading >= 512.f)
      out.heading -= 512.f;
  }
  return out;
}
std::string ConsentMeTellSender(std::string_view line) {
  if (line.find(" tells you,") == std::string_view::npos &&
      line.find(" told you,") == std::string_view::npos)
    return {};
  const std::string sender = ParseTellSender(line);
  if (sender.empty())
    return {};
  // Allocation-free tail check (this runs per chat line): trim trailing
  // quote/punctuation, then compare the last 10 chars case-insensitively.
  std::size_t end = line.size();
  while (end > 0) {
    const char c = line[end - 1];
    if (c == '\'' || c == '"' || c == '.' || c == ' ' || c == '\t')
      --end;
    else
      break;
  }
  constexpr std::string_view ending = "consent me";
  if (end < ending.size())
    return {};
  const std::size_t begin = end - ending.size();
  for (std::size_t i = 0; i < ending.size(); ++i) {
    char c = line[begin + i];
    if (c >= 'A' && c <= 'Z')
      c = char(c - 'A' + 'a');
    if (c != ending[i])
      return {};
  }
  return sender;
}
SitAction SitActionFor(std::uint8_t standState, bool wantSit) {
  constexpr std::uint8_t kStand = 0x64, kCasting = 0x66, kSit = 0x6e;
  if (standState == kStand || standState == kCasting)
    return wantSit ? SitAction::Sit : SitAction::None;
  if (standState == kSit)
    return wantSit ? SitAction::None : SitAction::Stand;
  return SitAction::None; // ducking, feigning, dead, or unknown
}
std::string StripCorpseOwnerName(std::string_view name) {
  while (!name.empty() && (name.front() == ' ' || name.front() == '\t'))
    name.remove_prefix(1);
  while (!name.empty() && (name.back() == ' ' || name.back() == '\t'))
    name.remove_suffix(1);
  const std::string trimmed(name);
  const std::string lower = LowerAscii(trimmed);
  constexpr std::string_view prefix = "corpse of ";
  if (lower.rfind(prefix, 0) == 0) {
    std::string owner = trimmed.substr(prefix.size());
    while (!owner.empty() && owner.front() == ' ')
      owner.erase(owner.begin());
    return owner;
  }
  // Quarm/Zeal corpse names look like "Name's_corpse0": Zeal's strip_name
  // drops everything from the apostrophe on.
  if (const std::size_t apostrophe = lower.find('\'');
      apostrophe != std::string_view::npos) {
    const std::string_view suffix = lower.substr(apostrophe);
    if (suffix.rfind("'s corpse", 0) == 0 || suffix.rfind("'s_corpse", 0) == 0)
      return trimmed.substr(0, apostrophe);
  }
  constexpr std::string_view possessive = "'s corpse";
  if (lower.size() >= possessive.size() &&
      lower.compare(lower.size() - possessive.size(), possessive.size(),
                    possessive) == 0)
    return trimmed.substr(0, trimmed.size() - possessive.size());
  constexpr std::string_view plain = " corpse";
  if (lower.size() >= plain.size() &&
      lower.compare(lower.size() - plain.size(), plain.size(), plain) == 0)
    return trimmed.substr(0, trimmed.size() - plain.size());
  return trimmed;
}
bool IsPlayerCorpseName(std::string_view rawName) {
  const std::string lower = LowerAscii(rawName);
  bool hasSuffix =
      lower.rfind("corpse of ", 0) == 0 ||
      (lower.size() >= 9 && lower.compare(lower.size() - 9, 9, "'s corpse") == 0) ||
      (lower.size() >= 7 && lower.compare(lower.size() - 7, 7, " corpse") == 0);
  if (!hasSuffix) {
    // Zeal/Quarm form "Name's_corpse0" (optional trailing digits).
    if (const std::size_t apostrophe = lower.find('\'');
        apostrophe != std::string_view::npos) {
      std::string_view suffix = lower.substr(apostrophe);
      if (suffix.rfind("'s_corpse", 0) == 0) {
        suffix.remove_prefix(9);
        hasSuffix = suffix.find_first_not_of("0123456789") == std::string_view::npos;
      }
    }
  }
  if (!hasSuffix)
    return false;
  const std::string owner = StripCorpseOwnerName(rawName);
  if (owner.empty() || owner.size() > 24)
    return false;
  if (!(owner[0] >= 'A' && owner[0] <= 'Z'))
    return false;
  for (char c : owner)
    if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')))
      return false;
  return true;
}
void ExpRateTracker::Add(std::uint64_t nowMs, std::int64_t rawExp, int level) {
  if (samples_.empty()) {
    lastRaw_ = lastTotal_ = rawExp;
    lastLevel_ = level;
    samples_.emplace_back(nowMs, rawExp);
    return;
  }
  if (rawExp == lastRaw_) {
    lastLevel_ = level;
    return;
  }
  std::int64_t total = rawExp + adjustment_;
  if (total < lastTotal_) {
    // Level-up resets the per-level counter: fold the old value in.
    // A decrease without a level change (delevel) re-anchors instead.
    if (level > lastLevel_)
      adjustment_ += lastRaw_;
    else
      adjustment_ = lastTotal_ - rawExp;
    total = rawExp + adjustment_;
  }
  lastRaw_ = rawExp;
  lastTotal_ = total;
  lastLevel_ = level;
  samples_.emplace_back(nowMs, total);
  constexpr std::uint64_t windowMs = 2ull * 60 * 60 * 1000;
  while (samples_.size() > 2 && nowMs - samples_[1].first > windowMs)
    samples_.pop_front();
  while (samples_.size() > 4096)
    samples_.pop_front();
}
void ExpRateTracker::Reset(std::uint64_t nowMs, std::int64_t rawExp,
                           int level) {
  samples_.clear();
  adjustment_ = 0;
  lastRaw_ = lastTotal_ = rawExp;
  lastLevel_ = level;
  samples_.emplace_back(nowMs, rawExp);
}
double ExpRateTracker::PointsPerHour(std::uint64_t nowMs) const {
  if (samples_.size() < 2)
    return 0;
  const auto first = samples_.front();
  const auto last = samples_.back();
  if (nowMs <= first.first)
    return 0;
  double seconds = double(nowMs - first.first) / 1000.0;
  if (seconds < 10)
    return 0;
  seconds = std::min(seconds, 7200.0);
  const double gained = double(last.second - first.second);
  if (gained <= 0)
    return 0;
  return gained / seconds * 3600.0;
}
double ExpRateTracker::WindowMinutes(std::uint64_t nowMs) const {
  if (samples_.empty() || nowMs <= samples_.front().first)
    return 0;
  return double(nowMs - samples_.front().first) / 60000.0;
}
int BuffRemainingSeconds(int durationTicks) {
  if (durationTicks <= 0 || durationTicks > 30000)
    return -1;
  return durationTicks * 6;
}
std::string FormatBuffDuration(int durationTicks) {
  const int seconds = BuffRemainingSeconds(durationTicks);
  if (seconds < 0)
    return "--:--";
  char buf[24];
  if (seconds >= 3600)
    std::snprintf(buf, sizeof(buf), "%d:%02d", seconds / 3600,
                  (seconds % 3600) / 60);
  else
    std::snprintf(buf, sizeof(buf), "%d:%02d", seconds / 60, seconds % 60);
  return buf;
}
void TickTracker::Sample(std::uint64_t nowMs, int mana, int manaMax,
                         int level) {
  (void)manaMax;
  if (prevMana_ < 0 || level != prevLevel_) {
    prevMana_ = mana;
    prevLevel_ = level;
    return;
  }
  if (mana > prevMana_) {
    if (lastTickAt_) {
      const std::uint64_t gap = nowMs - lastTickAt_;
      if (gap >= 4000 && gap <= 8000)
        periodMs_ = gap;
    }
    lastTickAt_ = nowMs;
    ++edges_;
  }
  prevMana_ = mana;
  prevLevel_ = level;
}
double TickTracker::CycleFraction(std::uint64_t nowMs) const {
  if (edges_ < 2 || !lastTickAt_ || nowMs < lastTickAt_ || !periodMs_)
    return -1;
  return double((nowMs - lastTickAt_) % periodMs_) / double(periodMs_);
}
float DistanceSq(Point a, Point b) {
  const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
  return dx * dx + dy * dy + dz * dz;
}
bool SegmentNearCenter(Point a, Point b, Point center, float range) {
  if (!std::isfinite(range) || range < 0) return false;
  const float ax = a.x + center.x, ay = a.y + center.y;
  const float bx = b.x + center.x, by = b.y + center.y;
  if (!std::isfinite(ax) || !std::isfinite(ay) || !std::isfinite(bx) ||
      !std::isfinite(by))
    return false;
  const float dx = bx - ax, dy = by - ay;
  const float lenSq = dx * dx + dy * dy;
  float t = 0;
  if (lenSq > 1e-12f) t = std::clamp(-(ax * dx + ay * dy) / lenSq, 0.f, 1.f);
  const float cx = ax + dx * t, cy = ay + dy * t;
  return cx * cx + cy * cy <= range * range;
}
float ArrowScaleFromSlider(float x,float left,float width) {
  if (!std::isfinite(x)||!std::isfinite(left)||!std::isfinite(width)||width<=0) return 1;
  return .5f+std::clamp((x-left)/width,0.f,1.f)*2.5f;
}
float ResourceRatio(int current, int maximum) {
  if (maximum <= 0 || current < 0) return -1;
  return std::clamp(float(current) / float(maximum), 0.f, 1.f);
}
bool AttackFlashWhite(std::uint64_t elapsedMs, float changesPerSecond) {
  if (!std::isfinite(changesPerSecond) || changesPerSecond<=0) return false;
  const double phase=std::fmod(double(elapsedMs)*double(changesPerSecond)/1000.,2.);
  return phase>=1.;
}
std::uint32_t PlayerArrowColor(std::uint32_t id) {
  const double hue = std::fmod(double(id) * .6180339887498949, 1.) * 6.;
  const int sector = int(hue);
  const float f = float(hue - sector), low = .28f, high = .96f;
  const float up = low + (high - low) * f, down = high - (high - low) * f;
  float r = 0, g = 0, b = 0;
  switch (sector) {
  case 0: r=high; g=up; b=low; break;
  case 1: r=down; g=high; b=low; break;
  case 2: r=low; g=high; b=up; break;
  case 3: r=low; g=down; b=high; break;
  case 4: r=up; g=low; b=high; break;
  default:r=high; g=low; b=down; break;
  }
  return 0xff000000u | (std::uint32_t(r*255)<<16) |
         (std::uint32_t(g*255)<<8) | std::uint32_t(b*255);
}
std::array<Point,3> HeadingArrow(Point c, float heading, float size) {
  const float a = heading * 2 * Pi / 512, x = -std::sin(a), y = -std::cos(a);
  return {Point{c.x+x*size,c.y+y*size},
          Point{c.x-x*size*.55f+y*size*.55f,c.y-y*size*.55f-x*size*.55f},
          Point{c.x-x*size*.55f-y*size*.55f,c.y-y*size*.55f+x*size*.55f}};
}
HealingGain DetectHealing(const HealthSample &a, const HealthSample &b) {
  if (!a.identity || a.identity != b.identity || a.maximum != b.maximum ||
      a.current <= 0 || b.current <= a.current ||
      ResourceRatio(a.current,a.maximum) < 0 ||
      ResourceRatio(b.current,b.maximum) < 0 || b.current > b.maximum)
    return {};
  if (b.self) return {b.current-a.current, false};
  const int delta = int((std::int64_t(b.current)*100)/b.maximum -
                        (std::int64_t(a.current)*100)/a.maximum);
  // Suppress sub-2% remote-player/pet changes that can be regeneration.
  // (Zeal uses 5% on its HP-update packets; with 100ms snapshots a real
  // heal that moves a large pool by 2-4% is otherwise invisible.)
  if (delta <= 0 || ((b.player || b.pet) && delta < 2)) return {};
  return {delta, true};
}
bool MinimapGesture::Press(float x, float y, std::uint64_t now,
                           unsigned doubleMs, float tx, float ty) {
  dragging = armed && now >= lastDown && now-lastDown <= doubleMs &&
             std::fabs(x-lastX) <= tx && std::fabs(y-lastY) <= ty;
  pressed = true;
  preview = !dragging;
  armed = false;
  lastX=x; lastY=y; lastDown=now;
  return dragging;
}
void MinimapGesture::Release(std::uint64_t now) {
  armed = pressed && !dragging && now>=lastDown;
  pressed=dragging=preview=false;
}
void MinimapGesture::Cancel() { pressed=dragging=preview=armed=false; }
float FloatEffect::Life(std::uint64_t now) const {
  return now >= born ? float(now - born) / float(critical ? 3000 : 2500) : 0;
}
float FloatEffect::Alpha(std::uint64_t now) const {
  const float elapsed = now >= born ? float(now - born) : 0;
  return std::clamp(1.f - elapsed / (critical ? 5000.f : 2500.f), 0.f, 1.f);
}
float FloatEffect::Rise(std::uint64_t now) const {
  return now >= born ? float(now - born) * .08f : 0.f;
}
} // namespace gusto::client::rof2::hud
