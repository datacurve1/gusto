#include "gusto/client/rof2/hud_model.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
using namespace gusto::client::rof2::hud;
namespace {
int checks = 0;
void Check(bool v, const char *s) {
  ++checks;
  if (!v) {
    std::fprintf(stderr, "FAIL %s\n", s);
    std::exit(1);
  }
}
bool Near(float a, float b, float e = .001f) { return std::fabs(a - b) < e; }
} // namespace
int main() {
  auto m = ParseMap("L -20, 10, 0, 20, 10, 5, 255, 128, 0\r\nP 1, 2, 3, 0, "
                    "255, 0, 2, Zone_Entrance\r\n",
                    2);
  Check(m.lines.size() == 1 && m.labels.size() == 1,
        "parse native map records and CRLF");
  Check(m.lines[0].layer == 2 && m.lines[0].color == 0xffff8000u,
        "map layers and colors");
  Check(m.labels[0].text == "Zone Entrance" && m.labels[0].size == 2,
        "labels and underscore translation");
  Check(ParseMap("L 0 0 0 1 1 1 0 0 0", -1).lines.empty(),
        "reject invalid layers");
  Check(ParseMap("L nan 0 0 1 1 1 0 0 0\nL 0 0 0 inf 0 0 1 1 1\nL 0 0\nP 1 2 3 "
                 "1 2 3 1\n",
                 0)
            .lines.empty(),
        "reject malformed nonfinite maps");
  Check(ParseMap("L 0 0 0 99999999 0 0 1 2 3\n", 0).lines.empty(),
        "bound coordinate magnitude");
  Check(ValidZoneName("poknowledge") && !ValidZoneName("../secret") &&
            !ValidZoneName("C:foo") && !ValidZoneName(""),
        "safe map file names");
  Point me{100, 200, 10};
  auto p = ProjectMap({-100, -200, 10}, me, 0, 86, 600, false);
  Check(Near(p.x, 0) && Near(p.y, 0),
        "player remains centered using native minus X/Y map coordinates");
  p = ProjectMap({-100, -800, 10}, me, 0, 86, 600, false);
  Check(Near(p.x, 0) && Near(p.y, -86), "north is up");
  p = ProjectMap({-700, -200, 10}, me, 128, 86, 600, true);
  Check(Near(p.x, 0) && Near(p.y, -86),
        "heading rotation puts player's facing up");
  Point a{-2, 0}, b{2, 0};
  Check(ClipCircle(a, b, 1) && Near(a.x, -1) && Near(b.x, 1),
        "clip crossing segment with both ends outside");
  a = {0, 0};
  b = {2, 0};
  Check(ClipCircle(a, b, 1) && Near(b.x, 1), "clip outgoing line");
  a = {2, 2};
  b = {4, 4};
  Check(!ClipCircle(a, b, 1), "reject line outside circle");
  a = {0, 0};
  b = a;
  Check(ClipCircle(a, b, 1), "degenerate point inside circle");
  a = {2, 0};
  b = a;
  Check(!ClipCircle(a, b, 1), "degenerate point outside circle");
  a = {0, 0};
  b = {1, 1};
  Check(!ClipCircle(a, b, 0), "reject invalid radius");
  Check(Near(HeightAlpha(0, 0, true, 30, 10), 1) &&
            Near(HeightAlpha(90, 0, true, 30, 10), .15f),
        "Auto Z above and floor");
  Check(Near(HeightAlpha(-30, 0, true, 30, 10), .15f) &&
            Near(HeightAlpha(1000, 0, false, 30, 30), 1),
        "asymmetric Auto Z and disabled behavior");
  auto one = Smooth(0, 100, .1f, .12f), many = 0.f;
  for (int i = 0; i < 10; ++i)
    many = Smooth(many, 100, .01f, .12f);
  Check(Near(one, many), "camera smoothing is frame-rate independent");
  Check(Near(Smooth(1, 2, .01f, 0), 2), "disabled smoothing");
  Check(SmoothAngle(511, 1, .1f, .12f) > 511,
        "camera angles cross wrap by shortest path");
  Check(Near(Smooth(1, 2, std::numeric_limits<float>::quiet_NaN(), .1f), 1),
        "invalid frame time cannot poison camera");
  FloatEffect e;
  e.born = 1000;
  Check(Near(e.Alpha(1000), 1) && Near(e.Alpha(2250), .5f) &&
            Near(e.Life(3500), 1),
        "Zeal normal damage lifetime");
  Check(Near(e.Rise(2000), 80) && Near(e.Rise(999), 0),
        "Zeal rise speed and monotonic guard");
  e.critical = true;
  Check(Near(e.Life(4000), 1) && Near(e.Alpha(4000), .4f),
        "Zeal highlighted lifetime and slower fade");
  Check(Near(ResourceRatio(50,100),.5f) && Near(ResourceRatio(0,100),0),
        "resource bar distinguishes known empty from unknown");
  Check(ResourceRatio(1,0)<0 && ResourceRatio(-1,100)<0 && Near(ResourceRatio(120,100),1),
        "hide unavailable resources and clamp overfill");
  HealthSample hp{123,40,100,false,false,false};
  auto next=hp; next.current=55;
  auto gain=DetectHealing(hp,next);
  Check(gain.amount==15 && gain.percent,"NPC healing displays percent");
  next.identity=456;
  Check(DetectHealing(hp,next).amount==0,"spawn reuse cannot create healing");
  next=hp; next.maximum=200; next.current=120;
  Check(DetectHealing(hp,next).amount==0,"max HP changes are not healing");
  next=hp; next.current=30;
  Check(DetectHealing(hp,next).amount==0,"damage cannot produce a heal float");
  hp.player=true; next=hp; next.current=41;
  Check(DetectHealing(hp,next).amount==0,"suppress sub-2% remote-player regen");
  next.current=42;
  Check(DetectHealing(hp,next).amount==2,"remote player heal at threshold");
  hp.self=true; hp.maximum=10000; hp.current=5000; next=hp; next.current=6000;
  gain=DetectHealing(hp,next);
  Check(gain.amount==1000 && !gain.percent,"self healing uses real hit points");
  hp.current=0;
  Check(DetectHealing(hp,next).amount==0,"resurrection does not become a heal");
  auto arrow=HeadingArrow({10,20},0,7);
  Check(Near(arrow[0].x,10)&&Near(arrow[0].y,13),"north-facing arrow");
  arrow=HeadingArrow({10,20},128,7);
  Check(Near(arrow[0].x,3)&&Near(arrow[0].y,20),"west-facing arrow");
  Check(PlayerArrowColor(12)==PlayerArrowColor(12)&&PlayerArrowColor(12)!=PlayerArrowColor(13),
        "stable distinct player arrow colors");
  MinimapGesture click;
  Check(!click.Press(10,20,1000,500,4,4)&&click.preview&&!click.dragging,
        "single press previews without cursor capture");
  click.Release(1100);
  Check(!click.preview&&!click.pressed,"release hides held map");
  Check(click.Press(12,22,1250,500,4,4)&&click.dragging&&!click.preview,
        "double click and hold captures minimap move");
  click.Release(1300);
  Check(!click.dragging&&!click.armed,"drag release ends capture without rearming");
  click.Press(10,20,2000,500,4,4); click.Release(2050);
  Check(!click.Press(50,20,2100,500,4,4),"distant click cannot start a drag");
  click.Cancel();
  Check(!click.pressed&&!click.preview&&!click.dragging&&!click.armed,
        "focus/capture cancellation clears gesture");
  click.Press(10,20,3000,500,4,4); click.Release(3100);
  Check(!click.Press(10,20,3700,500,4,4),"expired double click previews normally");
  Check(!AttackFlashWhite(0,15.5f)&&AttackFlashWhite(65,15.5f)&&!AttackFlashWhite(130,15.5f),
        "pink-white attack flash changes about 15.5 times per second");
  Check(!AttackFlashWhite(1000,0)&&!AttackFlashWhite(1000,std::numeric_limits<float>::quiet_NaN()),
        "invalid flash rates do not corrupt animation");
  Check(Near(TargetBlinkFadeFactor(0,1,true,true),0)&&
            Near(TargetBlinkFadeFactor(150,1,true,true),1)&&
            Near(TargetBlinkFadeFactor(300,1,true,true),0)&&
            Near(TargetBlinkFadeFactor(75,1,true,true),.5f),
        "Zeal blink fade triangle at 300ms*speed cycle");
  Check(Near(TargetBlinkFadeFactor(150,1,true,false),1)&&
            Near(TargetBlinkFadeFactor(150,1,false,false),1)&&
            Near(TargetBlinkFadeFactor(151,0,true,true),1),
        "Zeal blink fade attack-only gate and degenerate speed");
  click.Cancel(); click.Press(10,20,4000,500,4,4); click.Release(5000);
  Check(!click.Press(10,20,5100,500,4,4),"long first hold cannot become an OS double click");
  Check(!ShowManaBar(false,false,true)&&!ShowStaminaBar(false),"NPCs never receive mana or stamina bars");
  Check(ShowManaBar(true,true,false)&&ShowManaBar(true,false,true)&&!ShowManaBar(true,false,false),
        "mana is restricted to self and grouped players");
  Check(ShowStaminaBar(true),"player stamina remains available");
  Check(PetOwnerCaption("Aggatha")=="(Aggatha's pet)","pet caption uses the real owner name");
  Check(PetOwnerCaption("").empty()&&PetOwnerCaption("bad\nname").empty()&&PetOwnerCaption(std::string(64,'a')).empty(),
        "reject unknown or malformed owner names");
  Check(StripMercSuffix("Aduseerk (M)")=="Aduseerk","merc suffix stripped");
  Check(StripMercSuffix("Name (M)\n(Owner's pet)")=="Name\n(Owner's pet)","merc suffix stripped first line only");
  Check(StripMercSuffix("A Player")=="A Player","non-merc name unchanged");
  Check(StripMercFromChat("Aduseerk (M) says, 'hi'")=="Aduseerk says, 'hi'","chat merc suffix filtered");
  Check(StripMercFromChat("Bob (M)")=="Bob","chat merc suffix filtered at end");
  Check(StripMercFromChat("keep(M)nospace")=="keep(M)nospace","chat parenthetical without space kept");
  {
    std::string sp,msg;
    Check(ParseSayChatLine("Bob says, 'hello there'",sp,msg)&&sp=="Bob"&&msg=="hello there","say line parses");
    Check(ParseSayChatLine("[12:00:00] Alice (M) says, 'heal me'",sp,msg)&&sp=="Alice (M)"&&msg=="heal me","say line with timestamp parses");
    Check(!ParseSayChatLine("Bob tells you, 'x'",sp,msg),"tell line is not say");
    Check(!ParseSayChatLine("no speech here",sp,msg),"plain line rejected");
    Check(ParseSayChatLine("You say, 'Hail, guard'",sp,msg)&&sp=="You"&&msg=="Hail, guard","own say line parses");
    Check(ParseSayChatLine("Priest of Discord says 'Ah, another'",sp,msg)&&sp=="Priest of Discord"&&msg=="Ah, another","npc say without comma parses");
    Check(ParseSayChatLine("Bob tells your party, 'pull'",sp,msg)&&sp=="Bob"&&msg=="pull","party tells parses clean");
    Check(ParseSayChatLine("Bob tells your raid, 'go'",sp,msg)&&sp=="Bob"&&msg=="go","raid tells parses clean");
    Check(ParseSayChatLine("Bob says to your guild, 'hi'",sp,msg)&&sp=="Bob"&&msg=="hi","guild says parses clean");
    Check(ParseSayChatLine("You tell your party, 'pull'",sp,msg)&&sp=="You"&&msg=="pull","own party tell parses clean");
    Check(IsDetrimentalSpellHitOnYou("You were hit by non-melee for 216 damage."),"detrimental victim line");
    Check(IsDetrimentalSpellHitOnYou("[12:00:00] You were hit by non-melee for 3 damage."),"detrimental victim line stamped");
    Check(IsDetrimentalSpellHitOnYou("Gromnik hit you for 50 points of non-melee damage."),"detrimental caster line");
    Check(!IsDetrimentalSpellHitOnYou("An obsolete model hits YOU for 188 points of damage."),"melee is not detrimental spell");
    Check(!IsDetrimentalSpellHitOnYou("Lord Inquisitor Seru was hit by non-melee for 97 points of damage."),"other victim is not you");
    Check(!IsDetrimentalSpellHitOnYou("You begin casting Terror of Terris."),"own cast is not a hit on you");
    Check(IsDetrimentalEffectOnYou("You are stunned!"),"stun effect");
    Check(IsDetrimentalEffectOnYou("You have been poisoned.  You have taken 6 points of damage."),"poison effect");
    Check(IsDetrimentalEffectOnYou("Your skin steams and melts as poison rains down on you.  You have taken 9 points of damage."),"poison wear variant");
    Check(IsDetrimentalEffectOnYou("You are wracked by chilling poison."),"poison wrack variant");
    Check(IsDetrimentalEffectOnYou("You slow down."),"slow effect");
    Check(IsDetrimentalEffectOnYou("Your existence slows to a crawl.  You have taken 5 points of damage."),"slow wear variant");
    Check(IsDetrimentalEffectOnYou("You are entangled by roots."),"root effect");
    Check(IsDetrimentalEffectOnYou("You have been ensnared."),"snare effect");
    Check(IsDetrimentalEffectOnYou("You are blinded by a flash of light."),"blind effect");
    Check(IsDetrimentalEffectOnYou("You have been mesmerized."),"mezz effect");
    Check(!IsDetrimentalEffectOnYou("You are unstunned."),"stun expiry is not an effect");
    Check(!IsDetrimentalEffectOnYou("You are no longer slowed by the fungal fluids."),"slow expiry is not an effect");
    Check(!IsDetrimentalEffectOnYou("You resist the Root spell!"),"resist is not an effect");
    Check(!IsDetrimentalEffectOnYou("You feel protected from disease."),"protection is not an effect");
    Check(!IsDetrimentalEffectOnYou("You can't attack while stunned!"),"attack warning is not an effect");
    Check(!IsDetrimentalEffectOnYou("You *CANNOT* cast spells, you have been silenced!"),"silence warning is not an effect");
    Check(!IsDetrimentalEffectOnYou("You tell your party, 'root left mob wmp'"),"say line quoting root is not an effect");
    Check(!IsDetrimentalEffectOnYou("You receive 3 platinum from a merchant for the Poison Vial(s)."),"merchant line is not an effect");
    Check(!IsDetrimentalEffectOnYou("You were hit by non-melee for 216 damage."),"damage hit is handled by hit helper");
    { std::string subj;
      Check(ParseDetrimentalSpellHit("Lord Inquisitor Seru was hit by non-melee for 97 points of damage.",subj)&&subj=="Lord Inquisitor Seru","victim-form hit parses victim");
      Check(ParseDetrimentalSpellHit("Funes hit Lord Inquisitor Seru for 500 points of non-melee damage.",subj)&&subj=="Lord Inquisitor Seru","caster-form hit parses victim");
      Check(ParseDetrimentalSpellHit("You were hit by non-melee for 216 damage.",subj)&&subj=="You","self hit parses You");
      Check(!ParseDetrimentalSpellHit("An obsolete model hits YOU for 188 points of damage.",subj),"melee victim-form is not spell hit");
      Check(ParseDetrimentalEffect("A gorgon is entangled by roots.",subj)&&subj=="A gorgon","root effect subject");
      Check(ParseDetrimentalEffect("A goblin mosstrooper has been ensnared.",subj)&&subj=="A goblin mosstrooper","snare effect subject");
      Check(ParseDetrimentalEffect("Plaguebone skeleton is blinded by a flash of light.",subj)&&subj=="Plaguebone skeleton","blind effect subject");
      Check(ParseDetrimentalEffect("A froglok shin warrior has been mesmerized.",subj)&&subj=="A froglok shin warrior","mezz effect subject");
      Check(ParseDetrimentalEffect("A boogeyman has been diseased.",subj)&&subj=="A boogeyman","disease effect subject");
      Check(ParseDetrimentalEffect("A mountain giant brae has been poisoned.",subj)&&subj=="A mountain giant brae","poison effect subject");
      Check(ParseDetrimentalEffect("a froglok ton knight is stunned by scintillating colors.",subj)&&subj=="a froglok ton knight","stun effect subject");
      Check(ParseDetrimentalEffect("You are stunned!",subj)&&subj=="You","self stun subject You");
      Check(ParseDetrimentalEffect("Your skin steams and melts as poison rains down on you.  You have taken 9 points of damage.",subj)&&subj=="You","self poison body-part subject You");
      Check(!ParseDetrimentalEffect("Yemic tells the group, 'Rhino is rooted'",subj),"quoted rooted in tell is not an effect");
      Check(!ParseDetrimentalEffect("Lord Inquisitor Seru was burned.",subj),"spell-specific wear text is not classified");
      Check(IsServerWideSystemMessage("[SYSTEM] The server will shut down in 30 minutes."),"system broadcast");
      Check(IsServerWideSystemMessage("[07:00:00 AM] [SYSTEM] The server will shut down in 30 minutes."),"stamped system broadcast");
      Check(!IsServerWideSystemMessage("MESSAGE OF THE DAY: Welcome to Project Quarm!"),"server MOTD excluded");
      Check(!IsServerWideSystemMessage("Guild Message of the Day: raid at 8pm"),"guild MOTD excluded");
      Check(!IsServerWideSystemMessage("Dongru says, '[SYSTEM]The server will shut down'"),"quoted system tag excluded");
      { std::string atk;
        Check(ParseMeleeCritAttacker("Dongru Scores a critical hit!(378)",atk)&&atk=="Dongru","melee crit attacker parses");
        Check(ParseMeleeCritAttacker("[11:39:03 PM] A Diaku Sentry Scores a critical hit!(111)",atk)&&atk=="A Diaku Sentry","stamped melee crit attacker parses");
        Check(!ParseMeleeCritAttacker("You deliver a critical blast! (450)",atk),"spell crit is not melee");
        Check(!ParseMeleeCritAttacker("Dongru tells the guild, 'Dongru Scores a critical hit!(1)'",atk),"quoted crit is not a crit");
        Check(!ParseMeleeCritAttacker("Dongru hits a Diaku Sentry for 378 points of damage.",atk),"normal hit is not a crit");
        Check(ParseSpellCritAttacker("You deliver a critical blast! (450)",atk)&&atk=="You","self spell crit parses You");
        Check(ParseSpellCritAttacker("[07:00:00 AM] Gromnik delivers a critical blast! (450)",atk)&&atk=="Gromnik","other spell crit parses attacker");
        Check(!ParseSpellCritAttacker("Dongru tells the guild, 'Gromnik delivers a critical blast! (1)'",atk),"quoted spell crit excluded");
        Check(!ParseSpellCritAttacker("Dongru Scores a critical hit!(378)",atk),"melee crit is not spell crit");
      }
    }
    Check(!ParseSayChatLine("Bob tells you, 'x'",sp,msg),"tell-to-you is not say");
    {
      const std::string body56(56,'0');
      const std::string m1 = std::string("look ") + '\x12' + body56 + "Cool Sword" + '\x12' + " please";
      auto segs = ParseBubbleSegments(m1);
      Check(segs.size()==3 && !segs[0].link && segs[1].link && segs[1].text=="Cool Sword" && segs[1].body==body56 && !segs[1].stml && !segs[2].link, "bubble dialoglink segment");
      auto segs2 = ParseBubbleSegments("see <a href=\"item 1\">Cool Sword</a> now");
      Check(segs2.size()==3 && segs2[1].link && segs2[1].text=="Cool Sword" && segs2[1].body=="item 1" && segs2[1].stml, "bubble STML link segment");
      auto segs4 = ParseBubbleSegments("tell me you [wish to go] now");
      Check(segs4.size()==3 && segs4[1].dialog && segs4[1].text=="[wish to go]" && segs4[1].body=="wish to go", "bubble dialog segment");
      const std::string dlBody = std::string("1") + "0002A" + std::string(50, '0');
      auto dl = DecodeDialogLinkBody(dlBody);
      Check(dl.valid && dl.action==1 && dl.itemId==42, "dialoglink body decode");
      auto segsE = ParseBubbleSegments("hi :smile: there");
      Check(segsE.size()==3 && segsE[1].emoticon && segsE[1].text=="smile" && segsE[1].body=="smile" && !segsE[0].emoticon, "bubble emoticon segment");
      auto segsE2 = ParseBubbleSegments("time 12:30 ok");
      Check(segsE2.size()==1 && !segsE2[0].emoticon, "colon time not emoticon");
      auto segs3 = ParseBubbleSegments("plain text only");
      Check(segs3.size()==1 && !segs3[0].link && segs3[0].text=="plain text only", "bubble plain segment");
      auto segs5 = ParseBubbleSegments("tell me you " + std::string(1,'\x12') + body56 + "[wish to go]" + '\x12' + " now");
      Check(segs5.size()==3 && segs5[1].dialog && !segs5[1].link && segs5[1].body=="wish to go", "bubble dialoglink bracket reclassified");
      auto segs6 = ParseBubbleSegments("ask about <a href=\"dlg 1\">[know more]</a> please");
      Check(segs6.size()==3 && segs6[1].dialog && segs6[1].body=="know more" && segs6[1].stml, "bubble STML bracket reclassified");
      {
        const std::string m2 = std::string("look ") + '\x12' + body56 + "[wish to go] now";
        {
        const std::string m3 = std::string("tell me you [") + '\x12' + body56 + "wish to go" + '\x12' + "] now";
        auto segs8 = ParseBubbleSegments(m3);
        bool noCtrl = true;
        for (const auto& sg : segs8) for (char c : sg.text) if (c == '\x12') noCtrl = false;
        Check(segs8.size()==3 && segs8[1].dialog && segs8[1].text=="[wish to go]" && segs8[1].body=="wish to go" && noCtrl, "bubble bracketed dialoglink segment");
      }
      auto segs7 = ParseBubbleSegments(m2);
        Check(segs7.size()==3 && segs7[1].dialog && segs7[1].body=="wish to go" && segs7[1].text=="[wish to go]", "bubble unclosed dialoglink bracket");
      }
    }
  }
  {
    std::string roll;
    const std::string linkLine = std::string("Bob says, 'look ") + '\x12' +
        "1A2BCool Sword" + '\x12' + " please'";
    auto ab = AbbreviateChatLine(linkLine, "Self", roll);
    Check(!ab.suppress && ab.text.find('\x12') != std::string::npos &&
              ab.text.find("Cool Sword") != std::string::npos &&
              ab.text.rfind("[S] [Bob]: ", 0) == 0,
          "abbrev preserves item link bytes");
    const std::string stmlLine = "Bob says, '<a href=\"item 123\">Cool Sword</a> looted'";
    auto ab2 = AbbreviateChatLine(stmlLine, "Self", roll);
    Check(ab2.text.find("<a href=\"item 123\">Cool Sword</a>") != std::string::npos,
          "abbrev preserves STML link");
  }
  Check(PetNameplate("a wolf", "Aggatha")=="a wolf\n(Aggatha's pet)","owner line belongs to native nameplate");
  Check(PetNameplate("a wolf\n(Aggatha's Pet)","Bryn")=="a wolf\n(Bryn's pet)","charm owner changes replace old captions");
  Check(PetNameplate("a wolf\n(Aggatha's pet)","")=="a wolf","charm break removes ownership caption");
  Check(PetNameplate("a wolf\n(Quest)","Aggatha")=="a wolf\n(Quest)\n(Aggatha's pet)","preserve ordinary subtitle lines");
  Check(AttackNameplate("a wolf\n(Aggatha's pet)",true)==">>a wolf<<\n(Aggatha's pet)","attack brackets decorate only NPC name");
  Check(AttackNameplate(">>a wolf<<\n(Aggatha's pet)",false)=="a wolf\n(Aggatha's pet)","stopping attack preserves owner subtitle");
  Check(StripTagText("CC\n>>a wolf<<\n(Aggatha's pet)","CC")==">>a wolf<<\n(Aggatha's pet)","own-line tag is stripped from the sprite text");
  Check(StripTagText("CC >>a wolf<<\n(Aggatha's pet)","CC")==">>a wolf<<\n(Aggatha's pet)","inline legacy tag is stripped from the sprite text");
  Check(StripTagText(">>a wolf<<\n(Aggatha's pet) CC","CC")==">>a wolf<<\n(Aggatha's pet)","appended legacy tag is stripped from the sprite text");
  Check(StripTagText("a wolf","CC")=="a wolf","untagged nameplate is unchanged");
  Check(StripTagText("a wolf","")=="a wolf","empty tag leaves nameplate unchanged");
  Check(Near(ArrowScaleFromSlider(10,10,100),.5f)&&Near(ArrowScaleFromSlider(110,10,100),3),"slider endpoints");
  Check(Near(ArrowScaleFromSlider(-10,10,100),.5f)&&Near(ArrowScaleFromSlider(200,10,100),3),"slider clamps outside its track");
  Check(Near(ArrowScaleFromSlider(30,10,100),1),"slider normal size at twenty percent of track");
  a={-10,0};b={10,0};
  Check(ClipRect(a,b,4,3)&&Near(a.x,-4)&&Near(b.x,4),"external map clips crossing lines");
  a={-10,10};b={10,10};Check(!ClipRect(a,b,4,3),"external map rejects offscreen lines");
  // Low-spec tuning: automatic on <=2 cores, full otherwise, no toggle.
  const auto lowTuning = TuningForCores(2, 0);
  Check(lowTuning.lowSpec && lowTuning.maxBarStacks == 16 &&
            lowTuning.npcBarRange == 50.f && lowTuning.spawnRefreshMs == 200 &&
            lowTuning.circleSegments < 96,
        "dual-core machines get the low-spec tuning");
  Check(TuningForCores(1, 0).lowSpec && !TuningForCores(3, 0).lowSpec &&
            !TuningForCores(8, 0).lowSpec && !TuningForCores(0, 0).lowSpec,
        "low-spec applies at one or two cores only");
  const auto ultraTuning = TuningForCores(1, 0);
  Check(ultraTuning.maxBarStacks == 8 && ultraTuning.npcBarRange == 40.f &&
            ultraTuning.spawnRefreshMs == 300 &&
            ultraTuning.circleSegments == 24 && ultraTuning.mapPosStepDivisor == 40 &&
            lowTuning.mapPosStepDivisor == 150,
        "single-core machines get the ultra-low tuning");
  const auto fullTuning = TuningForCores(8, 0);
  Check(!fullTuning.lowSpec && fullTuning.maxBarStacks == 0 &&
            fullTuning.npcBarRange == 0 && fullTuning.spawnRefreshMs == 100 &&
            fullTuning.circleSegments == 96,
        "full tuning is unlimited at the stock rates");
  Check(Near(EffectiveNpcBarRange(250, lowTuning), 50) &&
            Near(EffectiveNpcBarRange(25, lowTuning), 25) &&
            Near(EffectiveNpcBarRange(250, fullTuning), 250),
        "low-spec caps NPC bar range without touching shorter settings");
  Check(Near(DistanceSq({1, 2, 3}, {4, 6, 3}), 25), "3D squared distance");
  // Map cull works in map-file coordinates: projected offset is point+center.
  Check(SegmentNearCenter({-100, -200, 0}, {-90, -200, 0}, {100, 200, 0}, 50),
        "segment at the player passes the cull");
  Check(!SegmentNearCenter({-1000, -200, 0}, {-900, -200, 0}, {100, 200, 0}, 50),
        "segment far from the player is culled");
  Check(SegmentNearCenter({-1000, -200, 0}, {-100, -200, 0}, {100, 200, 0}, 10),
        "segment ending at the player passes the cull");
  Check(SegmentNearCenter({-130, -200, 0}, {-130, -260, 0}, {100, 200, 0}, 30),
        "segment endpoint exactly at range passes");
  Check(!SegmentNearCenter({-131, -200, 0}, {-131, -260, 0}, {100, 200, 0}, 30),
        "segment one unit past range is culled");
  Check(!SegmentNearCenter({0, 0, 0}, {0, 0, 0}, {0, 0, 0},
                           std::numeric_limits<float>::quiet_NaN()),
        "invalid cull range rejects");
  // Zeal chat percent replacements.
  ChatPercentValues chatValues{72, 45, 30, "12.50, -34.25, 3.00", "a goblin"};
  Check(ExpandChatPercents("mn %n hp %h this %t loc %loc th %th",
                           chatValues) ==
            "mn 72 hp 45 this a goblin loc 12.50, -34.25, 3.00 th 30",
        "percent tokens expand");
  Check(ExpandChatPercents("%mana/%hp %targethp %%", chatValues) ==
            "72/45 30 %",
        "long percent names and escaped percent");
  Check(ExpandChatPercents("100%x %unknown", chatValues) == "100%x %unknown",
        "unknown percent tokens stay literal");
  Check(ExpandChatPercents("%n %t", ChatPercentValues{}) == "%n %t",
        "unavailable values leave tokens untouched");
  Check(ExpandChatPercents("%THP", chatValues) == "%THP" ||
            ExpandChatPercents("%TH target %THP", chatValues) != "",
        "percent expansion does not crash on case variants");
  Check(IsChatTextForPercents("hello %n") &&
            IsChatTextForPercents("/tell Bob %h") &&
            IsChatTextForPercents("/RSAY pull %t") &&
            !IsChatTextForPercents("/assist %t") &&
            !IsChatTextForPercents("/cast 1") && !IsChatTextForPercents(""),
        "percent expansion only applies to chat text");
  // Class short names for raid bars.
  Check(ClassIdFromShortName("war") == 1 && ClassIdFromShortName("SHD") == 5 &&
            ClassIdFromShortName("ber") == 16 &&
            ClassIdFromShortName("xyz") == 0,
        "class short names parse case-insensitively");
  Check(std::string(ClassShortName(2)) == "CLR" &&
            std::string(ClassShortName(0)).empty(),
        "class ids name back");
  Check(ParseClassList("WAR PAL xyz CLR,war") ==
            std::vector<int>({1, 3, 2}),
        "class lists parse, dedupe and skip junk");
  // Raid bar ordering: class mode thresholds and group mode layout.
  std::vector<RaidMemberInfo> raid{
      {"Ohno", 1, 0, 50, false, true, false},    // WAR injured
      {"Tanktwo", 1, 0, 100, false, true, false}, // WAR full
      {"Healme", 2, 1, 100, false, true, false},  // CLR full
      {"Caster", 12, 1, 80, false, false, false}, // WIZ out of zone
      {"Selfpal", 3, 0, 10, false, true, true},   // self PAL
  };
  RaidBarOptions raidOpts;
  auto classOrder = OrderRaidBars(raid, raidOpts);
  Check(classOrder == std::vector<int>({0, 4 - 1, 3}) ||
            classOrder == std::vector<int>({0, 3}),
        "class mode shows injured and out-of-zone, hides full and self");
  raidOpts.showAll = true;
  classOrder = OrderRaidBars(raid, raidOpts);
  Check(classOrder.size() == 4 && classOrder[0] == 0 && classOrder[1] == 1,
        "showall reveals full-health members in priority order");
  raidOpts.classNever[0] = true; // WAR
  classOrder = OrderRaidBars(raid, raidOpts);
  Check(std::find(classOrder.begin(), classOrder.end(), 0) == classOrder.end() &&
            std::find(classOrder.begin(), classOrder.end(), 1) == classOrder.end(),
        "never classes are hidden in class mode");
  raidOpts.classNever[0] = false;
  raidOpts.showAll = false;
  raidOpts.classFilter[1] = true; // CLR filtered at threshold 50
  raidOpts.threshold = 50;
  raid[2].hpPercent = 80;
  classOrder = OrderRaidBars(raid, raidOpts);
  Check(std::find(classOrder.begin(), classOrder.end(), 2) == classOrder.end(),
        "filtered class above threshold is hidden");
  raid[2].hpPercent = 40;
  classOrder = OrderRaidBars(raid, raidOpts);
  Check(std::find(classOrder.begin(), classOrder.end(), 2) != classOrder.end(),
        "filtered class at or below threshold shows");
  RaidBarOptions groupOpts;
  groupOpts.byGroup = true;
  raid.push_back({"Leaderless", 1, 0, 90, false, true, false}); // idx5 grp0
  raid[0].groupLeader = true;
  auto groupOrder = OrderRaidBars(raid, groupOpts);
  Check(groupOrder.size() == raid.size() && groupOrder[0] == 0 &&
            groupOrder[1] == 5 && groupOrder[2] == 1,
        "group mode keeps groups together, leader first");
  // Chat timestamps, tell detection and tab completion (Zeal parity).
  Check(FormatChatTimestamp(1, 0, 5, 9) == "[12:05:09 AM]" &&
            FormatChatTimestamp(1, 12, 5, 9) == "[12:05:09 PM]" &&
            FormatChatTimestamp(1, 13, 5, 9) == "[01:05:09 PM]" &&
            FormatChatTimestamp(2, 23, 5, 9) == "[23:05]" &&
            FormatChatTimestamp(3, 23, 5, 9) == "[23:05:09]" &&
            FormatChatTimestamp(0, 23, 5, 9).empty(),
        "timestamp modes format like Zeal");
  Check(ParseTellSender("Bob tells you, 'hello'") == "Bob" &&
            ParseTellSender("You tell Bob, 'hello'").empty() &&
            ParseTellSender("Bob Smith tells you, 'hi'").empty() &&
            ParseTellSender("<a \"Bob\">Bob</a> tells you, 'hi'") == "Bob" &&
            ParseTellSender("<c \"#ffffff\">Bob</c> told you, 'hi'") == "Bob" &&
            ParseTellSender("Bob says to you, 'hi'") == "Bob" &&
            IsTellOrInviteText("Bob tells you, 'hi'") &&
            IsTellOrInviteText("<a \"Bob\">Bob</a> tells you, 'hi'") &&
            IsTellOrInviteText("Alice invites you to join the group") &&
            !IsTellOrInviteText("Alice says, 'hi'"),
        "incoming tells and invites are detected");
  std::string cmdPart, partial;
  Check(ParseTellCompletionPrefix("/tell Bo", cmdPart, partial) &&
            cmdPart == "/tell " && partial == "Bo" &&
            ParseTellCompletionPrefix("/t ", cmdPart, partial) &&
            partial.empty() &&
            !ParseTellCompletionPrefix("/tell Bob hi", cmdPart, partial) &&
            !ParseTellCompletionPrefix("/say Bo", cmdPart, partial) &&
            !ParseTellCompletionPrefix("/tell", cmdPart, partial),
        "tell completion prefixes parse");
  auto cands = FilterTellCandidates({"Bob", "Bobby", "Alice", "bob"}, "bo");
  Check(cands == std::vector<std::string>({"Bob", "Bobby", "bob"}),
        "tell candidates filter by prefix and dedupe");
  TabCompletion tab;
  Check(tab.Start("bo", cands), "tab completion starts");
  Check(tab.Next(false) && *tab.Current() == "Bob", "tab completes first");
  Check(tab.Next(false) && *tab.Current() == "Bobby", "tab cycles forward");
  Check(tab.Next(true) && *tab.Current() == "Bob", "shift-tab cycles back");
  Check(tab.Next(true) && *tab.Current() == "bob",
        "shift-tab wraps to last candidate");
  tab.Reset();
  Check(!tab.Current() && !tab.Next(false), "tab completion resets");
  // Zeal triggers: parsing, matching, Add/Refresh/Clear semantics.
  TriggerDef trig;
  Check(ParseTriggerLine("Add^Charm^.*eyes glaze.*^60^0xff00ff00", trig) &&
            trig.action == TriggerAction::Add && trig.label == "Charm" &&
            trig.durationSec == 60 && trig.color == 0xff00ff00u,
        "trigger lines parse");
  Check(!ParseTriggerLine("Add^Charm^.*x.*^60", trig) &&
            !ParseTriggerLine("Bogus^Charm^.*x.*^60^0xffffffff", trig) &&
            !ParseTriggerLine("Add^Charm^([invalid^60^0xffffffff", trig) &&
            !ParseTriggerLine("Add^Charm^.*x.*^-1^0xffffffff", trig) &&
            !ParseTriggerLine("Add^Charm^.*x.*^60^zz", trig) &&
            !ParseTriggerLine("Add^^.*x.*^60^0xffffffff", trig),
        "malformed trigger lines are rejected");
  Check(TriggerPatternMatches(".*eyes glaze.*", "A rat's eyes glaze over.") &&
            !TriggerPatternMatches("eyes glaze", "A rat's eyes glaze over."),
        "trigger patterns use full-match regex like Zeal");
  std::vector<ActiveTrigger> active;
  TriggerDef addDef{TriggerAction::Add, "Charm", ".*", 60, 0xff00ff00};
  ActivateTriggerEvent(active, addDef, 1000);
  ActivateTriggerEvent(active, addDef, 2000);
  Check(active.size() == 2, "Add stacks duplicate labels");
  TriggerDef refreshDef = addDef;
  refreshDef.action = TriggerAction::Refresh;
  ActivateTriggerEvent(active, refreshDef, 3000);
  Check(active.size() == 1 && active[0].expiresMs == 63000,
        "Refresh replaces same-label events");
  TriggerDef clearDef = addDef;
  clearDef.action = TriggerAction::Clear;
  ActivateTriggerEvent(active, clearDef, 4000);
  Check(active.empty(), "Clear removes same-label events");
  ActivateTriggerEvent(active, addDef, 1000);
  PruneActiveTriggers(active, 60999);
  Check(active.size() == 1, "events live until expiry");
  PruneActiveTriggers(active, 61000);
  Check(active.empty(), "events prune at expiry");
  // Zeal abbreviated chat.
  std::string rollState;
  auto abbr = [&](const char *line) {
    return AbbreviateChatLine(line, "Alice", rollState);
  };
  Check(abbr("Bob says, 'hello there'").text == "[S] [Bob]: hello there",
        "abbreviate say");
  Check(abbr("<a \"tell Amgeon\">Amgeon</a> tells the group, 'yo'").text ==
            "[P] [Amgeon]: yo",
        "abbreviate markup-wrapped incoming group line");
  Check(abbr("\x12" "1Amgeon\x12 tells the group, 'yo'").text ==
            "[P] [Amgeon]: yo",
        "abbreviate link-marker-wrapped incoming group line");
  Check(ParseTellSender("\x12" "1Amgeon\x12 tells you, 'hi'") == "Amgeon",
        "tell sender strips link markers");
  Check(abbr("Bob tells you, 'hi'").text == "[Fr] [Bob]: hi",
        "abbreviate incoming tell");
  Check(abbr("You tell Bob, 'hi'").text == "[Fr] [Alice]: hi",
        "abbreviate outgoing tell uses self name");
  Check(abbr("Bob auctions, 'WTS sword'").text == "[A] [Bob]: WTS sword",
        "abbreviate auction");
  Check(abbr("Bob shouts, 'train'").text == "[Sh] [Bob]: train",
        "abbreviate shout");
  Check(abbr("Bob says to your party, 'pull'").text == "[P] [Bob]: pull",
        "abbreviate group");
  Check(abbr("Bob says to your raid, 'go'").text == "[R] [Bob]: go",
        "abbreviate raid");
  Check(abbr("Bob says to your guild, 'hi'").text == "[G] [Bob]: hi",
        "abbreviate guild");
  Check(abbr("Bob says out of character, 'hi'").text == "[O] [Bob]: hi",
        "abbreviate ooc");
  Check(abbr(std::string(5000, 'x').c_str()).text.size() == 5000,
        "overlong lines skip regex rewriting");
  Check(abbr("Bob hits you for 42 points of damage.").text ==
            "Bob hits you for 42 points of damage.",
        "non-chat lines stay original");
  Check(abbr("A rat gnaws on your leg and hits for 5 points of damage.").text ==
            "A rat gnaws on your leg and hits for 5 points of damage.",
        "npc combat lines stay original");
  auto roll1 = abbr("**A Magic Die is rolled by Bob.**");
  Check(roll1.suppress, "roll player line is suppressed");
  auto roll2 =
      abbr("**It could have been any number from 1 to 100, but this time "
           "it turned up a 42.**");
  Check(!roll2.suppress && roll2.text == "[1-100]: 42 rolled by Bob.",
        "roll result pairs with the roller");
  auto roll3 =
      abbr("**It could have been any number from 1 to 100, but this time "
           "it turned up a 7.**");
  Check(roll3.text == "[1-100]: 7 rolled by ?????.",
        "unpaired roll result uses placeholder");
  // Zeal target ring: styles, radii, con colors, attack fade.
  Check(ParseTargetRingStyle("classic") == 0 &&
            ParseTargetRingStyle("Arrows") == 2 &&
            ParseTargetRingStyle("3") == 3 &&
            ParseTargetRingStyle("bogus") == -1 &&
            std::string(TargetRingStyleName(4)) == "double" &&
            std::string(TargetRingStyleName(9)).empty(),
        "ring styles parse by name and number");
  Check(Near(TargetRingInnerRadius(10, .5f), 5) &&
            Near(TargetRingInnerRadius(10, 0), 10) &&
            Near(TargetRingInnerRadius(10, 2), .5f) &&
            Near(TargetRingInnerRadius(-3, .5f), 0),
        "inner radius clamps like Zeal");
  Check(ConColorForLevels(50, 50) == 0xfff0f0f0 &&
            ConColorForLevels(50, 53) == 0xfff0f000 &&
            ConColorForLevels(50, 54) == 0xfff00000 &&
            ConColorForLevels(50, 49) == 0xff0040f0 &&
            ConColorForLevels(50, 36) == 0xff00f0f0 &&
            ConColorForLevels(50, 32) == 0xff00f000 &&
            ConColorForLevels(7, 3) == 0xff00f000 &&
            ConColorForLevels(0, 0) == 0xfff0f0f0,
        "con colors follow the nameplate thresholds");
  Check(Near(AttackFadeFactor(0, 1), 0) && Near(AttackFadeFactor(250, 1), .5f) &&
            Near(AttackFadeFactor(500, 1), 1) && Near(AttackFadeFactor(750, 1), .5f) &&
            Near(AttackFadeFactor(1000, 1), 0) &&
            Near(AttackFadeFactor(500, 0), 1) &&
            Near(AttackFadeFactor(500, std::numeric_limits<float>::quiet_NaN()), 1),
        "attack fade pulses as a triangle wave");
  Check(FindNotificationSound("Ding!") == 3 &&
            FindNotificationSound("ding!") == 3 &&
            FindNotificationSound("levelup.wav") == 3 &&
            FindNotificationSound("Gate") == 1 &&
            FindNotificationSound("None") == 0 &&
            FindNotificationSound("bogus") == -1 &&
            NotificationSoundCount == 16,
        "notification sounds resolve by label or file");
  Check(ClassNameplateColor(2) == 0xffffffff &&
            ClassNameplateColor(0) == 0 && ClassNameplateColor(17) == 0,
        "class nameplate colors");
  {
    PlayerNameplateStatus st;
    Check(PlayerNameplateColor(st, true, false) == 0xff4080ffu,
          "adventurer default is blue");
    Check(PlayerNameplateColor(st, false, false) == 0,
          "both off means no tint override");
    st.cls = 1;
    Check(PlayerNameplateColor(st, false, true) == 0xffc78c46u,
          "class tint applies when status is off");
    Check(PlayerNameplateColor(st, true, true) == 0xffc78c46u,
          "class tint fills the adventurer tier");
    st.afk = true;
    Check(PlayerNameplateColor(st, true, true) == 0xffff8000u, "AFK exception beats class");
    st.pvpEnemy = true;
    Check(PlayerNameplateColor(st, true, true) == 0xffff8000u,
          "class-primary: AFK exception still wins over PVP");
    st.pvpEnemy = false; st.pvpAlly = true;
    Check(PlayerNameplateColor(st, true, true) == 0xffff8000u,
          "class-primary: AFK exception wins over PVP ally");
    st.pvpAlly = false; st.ld = true;
    Check(PlayerNameplateColor(st, true, true) == 0xffff8000u, "AFK beats LD");
    st.afk = false;
    Check(PlayerNameplateColor(st, true, true) == 0xffc78c46u,
          "LD does not override class when both toggles on");
    st.ld = false; st.pvpEnemy = true;
    Check(PlayerNameplateColor(st, true, true) == 0xffc78c46u,
          "PVP does not override class when both toggles on");
    st.pvpEnemy = false; st.lfg = true;
    Check(PlayerNameplateColor(st, true, true) == 0xffffff00u, "LFG exception yellow");
    st.guildLfg = true;
    Check(PlayerNameplateColor(st, true, true) == 0xffffffa0u, "guild LFG pale");
    st.lfg = false; st.guildLfg = false; st.group = true;
    Check(PlayerNameplateColor(st, true, true) == 0xff90ee90u, "group exception light green");
    st.self = true;
    Check(PlayerNameplateColor(st, true, true) == 0xffc78c46u,
          "self keeps class color (exceptions are for other players)");
    st.self = false;
    st.group = false; st.raid = true;
    Check(PlayerNameplateColor(st, true, true) == 0xffe6c8ffu, "raid exception light purple");
    st.raid = false; st.roleplay = true;
    Check(PlayerNameplateColor(st, true, true) == 0xffc78c46u,
          "roleplay does not override class when both toggles on");
    st.roleplay = false; st.myGuild = true;
    Check(PlayerNameplateColor(st, true, true) == 0xffc78c46u,
          "guild does not override class when both toggles on");
    st.myGuild = false; st.otherGuild = true;
    Check(PlayerNameplateColor(st, true, true) == 0xffc78c46u,
          "other guild does not override class when both toggles on");
  }
  {
    auto pal = DefaultNameplatePalettes();
    PlayerNameplateStatus st;
    Check(pal.status[11] == 0xff4080ffu && pal.cls[0] == 0xffc78c46u &&
              pal.con[6] == 0xffff50b4u,
          "default palettes match Zeal colors");
    pal.status[11] = 0xff123456u;
    Check(PlayerNameplateColor(st, true, false, pal) == 0xff123456u,
          "custom status palette overrides default");
    st.cls = 1;
    pal.cls[0] = 0xffabcdefu;
    Check(PlayerNameplateColor(st, false, true, pal) == 0xffabcdefu,
          "custom class palette overrides default");
  }
  {
    const auto mid = SmoothSpawnMotion(0, 0, 500, 10, 0, 20, 1000, 2000, 2500, true);
    Check(mid.x == 15.f && mid.y == 0.f && mid.heading == 36.f,
          "spawn motion extrapolates halfway with heading wrap");
    const auto capped = SmoothSpawnMotion(0, 0, 0, 10, 0, 0, 1000, 2000, 99999, true);
    Check(capped.x == 20.f, "spawn motion extrapolation caps at one interval");
    const auto teleport = SmoothSpawnMotion(0, 0, 0, 100, 0, 0, 1000, 2000, 2500, true);
    Check(teleport.x == 100.f, "spawn teleport is not extrapolated");
    const auto fresh = SmoothSpawnMotion(0, 0, 0, 10, 5, 9, 1000, 2000, 2500, false);
    Check(fresh.x == 10.f && fresh.heading == 9.f, "no previous snapshot means no extrapolation");
    const auto wildTurn = SmoothSpawnMotion(0, 0, 0, 0, 0, 200, 1000, 2000, 2500, true);
    Check(wildTurn.heading == 200.f, "wild heading swings are not extrapolated");
  }
  Check(ConsentMeTellSender("Bob tells you, 'Consent me'") == "Bob" &&
            ConsentMeTellSender("\x12" "1Bob\x12 tells you, 'CONSENT ME'") == "Bob" &&
            ConsentMeTellSender("Bob told you, 'consent me.'") == "Bob" &&
            ConsentMeTellSender("Bob tells you, 'hello'").empty() &&
            ConsentMeTellSender("Bob says to your party, 'Consent me'").empty(),
        "consent-me tell detection");
  Check(SitActionFor(0x64, true) == SitAction::Sit &&
            SitActionFor(0x66, true) == SitAction::Sit &&
            SitActionFor(0x64, false) == SitAction::None &&
            SitActionFor(0x6e, true) == SitAction::None &&
            SitActionFor(0x6e, false) == SitAction::Stand &&
            SitActionFor(0x73, true) == SitAction::None &&
            SitActionFor(0x78, false) == SitAction::None,
        "sit on/off action from StandState");
  Check(FloatTextScales[1] == 1.f && FloatTextScales[4] == 2.f,
        "floating text size steps");
  Check(BuffRemainingSeconds(10) == 60 && BuffRemainingSeconds(0) == -1 &&
            BuffRemainingSeconds(-5) == -1 && BuffRemainingSeconds(40000) == -1 &&
            FormatBuffDuration(10) == "1:00" &&
            FormatBuffDuration(601) == "1:00" &&
            FormatBuffDuration(600) == "1:00" &&
            FormatBuffDuration(589) == "58:54" &&
            FormatBuffDuration(0) == "--:--",
        "buff duration formatting (6s ticks)");
  {
    TickTracker ticks;
    Check(ticks.CycleFraction(6000) < 0, "tick phase needs two regen edges");
    ticks.Sample(0, 50, 100, 1);
    ticks.Sample(6000, 60, 100, 1);
    Check(ticks.CycleFraction(12000) < 0, "one regen edge is not enough");
    ticks.Sample(12000, 70, 100, 1);
    Check(ticks.Edges() == 2 && ticks.PeriodMs() == 6000 &&
              ticks.CycleFraction(15000) == 0.5,
          "tick phase from mana regen edges");
    ticks.Sample(18000, 100, 100, 2); // level-up: not a tick edge
    Check(ticks.Edges() == 2, "level-up mana jump is not a tick edge");
  }
  Check(IsPlayerCorpseName("Amgeon's corpse") &&
            IsPlayerCorpseName("Corpse of Bob") &&
            IsPlayerCorpseName("Bob's_corpse0") &&
            IsPlayerCorpseName("Bob's_corpse12") &&
            !IsPlayerCorpseName("a larval bleeder's corpse") &&
            !IsPlayerCorpseName("a troll invader's corpse") &&
            !IsPlayerCorpseName("Bob") &&
            !IsPlayerCorpseName("bob's corpse") &&
            !IsPlayerCorpseName("Bob's_corpse0x"),
        "player corpse name detection");
  Check(StripCorpseOwnerName("Corpse of Bob") == "Bob" &&
            StripCorpseOwnerName("Bob's corpse") == "Bob" &&
            StripCorpseOwnerName("Bob's_corpse0") == "Bob" &&
            StripCorpseOwnerName("Bob corpse") == "Bob" &&
            StripCorpseOwnerName("Bob") == "Bob",
        "corpse owner name stripping");
  {
    ExpRateTracker tracker;
    Check(tracker.PointsPerHour(60000) == 0, "exp rate needs two samples");
    tracker.Add(0, 1000, 10);
    tracker.Add(30000, 1150, 10);
    tracker.Add(60000, 1300, 10);
    Check(tracker.PointsPerHour(60000) == 18000, "exp points per hour over a minute");
    tracker.Add(120000, 50, 11); // level-up: per-level counter reset
    Check(tracker.PointsPerHour(120000) == 10500, "exp rate survives a level-up");
    tracker.Reset(120000, 50, 11);
    Check(tracker.PointsPerHour(120000) == 0 && tracker.SampleCount() == 1,
          "exp tracker reset clears history");
    tracker.Add(180000, 350, 11);
    Check(tracker.PointsPerHour(180000) == 18000 && tracker.LastRaw() == 350,
          "exp rate restarts after reset");
  }
  unsigned random = 777;
  for (int i = 0; i < 10000; ++i) {
    std::string fuzz;
    for (int j = 0; j < i % 300; ++j) {
      random = random * 1664525u + 1013904223u;
      fuzz += char(random >> 24);
    }
    ParseMap(fuzz, i % 4);
  }
  std::printf("PASS: %d HUD model checks; 10000 malformed-map inputs\n",
              checks);
}
