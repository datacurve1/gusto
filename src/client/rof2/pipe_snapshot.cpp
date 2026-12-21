#include "gusto/client/rof2/named_pipe.hpp"
#include "gusto/client/rof2/pipe_model.hpp"
#include "gusto/client/rof2/hud_overlay.hpp"
#include "gusto/client/rof2/initialization.hpp"
#include "gusto/client/rof2/hook_utils.hpp"
#include "gusto/client/rof2/globals.hpp"
#include "gusto/client/rof2/addresses.hpp"
#include "gusto/third_party/json.hpp"
#include <algorithm>
#include <array>
#include <cstring>
#include <cmath>
#include <sstream>
#include <cstdlib>
#include <unordered_map>
#include <unordered_set>
namespace gusto::client::rof2 {
namespace {
HMODULE module=nullptr;ValidatedClient validation;
NamedPipeServer server,zealServer;PipeOptions options;bool started=false,zealStarted=false;
std::string character;std::wstring settings;ULONGLONG lastOutput=0;
template<class T> bool Read(const void* ptr,std::size_t offset,T& out){
 auto address=reinterpret_cast<std::uintptr_t>(ptr);if(!address || offset>UINTPTR_MAX-address)return false;
 SIZE_T got=0;return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(address+offset),&out,sizeof(T),&got)&&got==sizeof(T);
}
void* VA(std::uintptr_t value,std::size_t bytes=4){return ResolveObject(module,validation,{value,addresses::Storage::DirectObject},bytes);}
void* Global(std::uintptr_t value){void* ptr=nullptr;Read(VA(value),0,ptr);return ptr;}
std::string Utf8(std::string_view text){
 if(text.empty())return {};
 int length=MultiByteToWideChar(CP_ACP,0,text.data(),int(text.size()),nullptr,0);if(length<=0)return {};
 std::wstring wide(length,L'\0');MultiByteToWideChar(CP_ACP,0,text.data(),int(text.size()),wide.data(),length);
 length=WideCharToMultiByte(CP_UTF8,0,wide.data(),int(wide.size()),nullptr,0,nullptr,nullptr);std::string result(length,'\0');
 WideCharToMultiByte(CP_UTF8,0,wide.data(),int(wide.size()),result.data(),length,nullptr,nullptr);return result;
}
std::string Name(const void* ptr,std::size_t off){std::array<char,64> text{};if(!Read(ptr,off,text))return {};text.back()=0;return Utf8(text.data());}
std::optional<PipeEntity> Entity(void* ptr){
 PipeEntity e;
 // Quarm Entity (Zeal game_structures.h): magic +0x00, Name +0x01 (30),
 // ZoneId +0x44, Position Vec3 +0x48 (memory order Y,X — Zeal pipe dumps
 // raw Position.x/y, kept here for consumer compatibility), Heading
 // +0x54 (already 0..512), SpawnId WORD +0x94, HpMax +0x98, HpCurrent
 // +0x9C, Type +0xA8, Class +0xA9, Race WORD +0xAA, Level +0xAD.
 // One bulk copy covers every field; fall back to per-field reads if
 // the object is truncated at a page boundary.
 std::array<BYTE,0x160> bytes{};
 if(Read(ptr,0,bytes)){
  if(bytes[0]!=0x03)return {}; // Zeal StructType validity check
  auto field=[&]<class T>(std::size_t off,T& v){std::memcpy(&v,bytes.data()+off,sizeof(v));};
  std::uint16_t id16=0,race16=0;
  field(0x94,id16);if(!id16)return {};e.id=id16;
  char text[31]{};std::memcpy(text,bytes.data()+0x01,sizeof(text)-1);e.name=Utf8(text);
  field(0x9c,e.hp);field(0x98,e.maxHP);
  BYTE byte=0;field(0xad,byte);e.level=byte;field(0xa8,byte);e.type=byte;field(0xa9,byte);e.cls=byte;
  field(0xaa,race16);e.race=race16;
  field(0x48,e.x);field(0x4c,e.y);field(0x50,e.z);field(0x54,e.heading);
  { // Zeal appearance fields (named_pipe.cpp appearanceJson)
   BYTE gender=0,face=0,texture=0,hairColor=0,beardColor=0,hairStyle=0,beardStyle=0;
   field(0xac,gender);field(0xb3,face);field(0xec,texture);field(0xf0,e.height);
   field(0x151,hairColor);field(0x152,beardColor);field(0x155,hairStyle);field(0x156,beardStyle);
   e.gender=gender;e.face=face;e.texture=texture;e.hairColor=hairColor;e.beardColor=beardColor;e.hairStyle=hairStyle;e.beardStyle=beardStyle;
   std::uint16_t word=0;
   for(int i=0;i<7;++i){field(0xb4+std::size_t(i)*2,word);e.equipMaterial[i]=word;}
   field(0xc2,word);e.equipPrimary=word;field(0xc4,word);e.equipSecondary=word;
   for(int i=0;i<7;++i)field(0xc8+std::size_t(i)*4,e.equipColor[i]);
   e.appearance=true;
  }
  e.position=std::isfinite(e.x)&&std::isfinite(e.y)&&std::isfinite(e.z)&&std::isfinite(e.heading);
  return e;
 }
 BYTE magic=0;std::uint16_t id16=0;
 if(!Read(ptr,0,magic)||magic!=0x03||!Read(ptr,0x94,id16)||!id16)return {};
 e.id=id16;
 e.name=Name(ptr,0x01);Read(ptr,0x9c,e.hp);Read(ptr,0x98,e.maxHP);
 BYTE byte=0;if(Read(ptr,0xad,byte))e.level=byte;if(Read(ptr,0xa8,byte))e.type=byte;
 if(Read(ptr,0xa9,byte))e.cls=byte;
 std::uint16_t race16=0;if(Read(ptr,0xaa,race16))e.race=race16;
 { BYTE gender=0,texture=0;std::uint16_t word=0;
   if(Read(ptr,0xac,gender)&&Read(ptr,0xec,texture)&&Read(ptr,0xf0,e.height)){
    e.gender=gender;e.texture=texture;e.appearance=true;
    BYTE face=0,hc=0,bc=0,hs=0,bs=0;
    if(Read(ptr,0xb3,face))e.face=face;if(Read(ptr,0x151,hc))e.hairColor=hc;if(Read(ptr,0x152,bc))e.beardColor=bc;
    if(Read(ptr,0x155,hs))e.hairStyle=hs;if(Read(ptr,0x156,bs))e.beardStyle=bs;
    for(int i=0;i<7;++i)if(Read(ptr,0xb4+i*2,word))e.equipMaterial[i]=word;
    if(Read(ptr,0xc2,word))e.equipPrimary=word;if(Read(ptr,0xc4,word))e.equipSecondary=word;
    for(int i=0;i<7;++i)Read(ptr,0xc8+i*4,e.equipColor[i]);
   }
  }
 e.position=Read(ptr,0x48,e.x)&&Read(ptr,0x4c,e.y)&&Read(ptr,0x50,e.z)&&Read(ptr,0x54,e.heading)&&std::isfinite(e.x)&&std::isfinite(e.y)&&std::isfinite(e.z)&&std::isfinite(e.heading);
 return e;
}
void Publish(PipeType type,const std::string& data){auto packet=PipeEnvelope(type,data,character);server.Publish(packet);if(options.zealAlias)zealServer.Publish(packet);}
// Zeal NamedPipe packet writers (named_pipe.cpp): death/spell/consider
// via the HandleWorldMessage hook (0x4E829F), auto-consider, item writes.
using WorldMessageFn=char(__fastcall*)(int*,int,unsigned int,unsigned int,char*,unsigned int);
WorldMessageFn g_originalWorldMessage=nullptr;
std::unordered_map<int,ULONGLONG> autoConsiders;
int lastAutoConsiderTarget=0;
constexpr ULONGLONG kAutoConsiderTimeoutMs=30000;
std::size_t PipeClientCount(){return server.Clients()+zealServer.Clients();}
void* ZealEntityById(unsigned id){
 if(!id||id>=5000)return nullptr;
 auto* table=VA(0x78c47c,5000*sizeof(void*));void* ent=nullptr;
 return table&&Read(table,id*sizeof(void*),ent)?ent:nullptr;
}
std::string ZealEntName(void* ent){return ent?Name(ent,0x01):std::string{};}
void WriteDeath(const char* buffer){
 std::uint16_t spawn=0,killer=0;
 std::memcpy(&spawn,buffer,sizeof(spawn));std::memcpy(&killer,buffer+2,sizeof(killer));
 using Json=nlohmann::json;
 Json d={{"spawn_id",spawn}};
 if(auto* ent=ZealEntityById(spawn)){BYTE type=255,lvl=0;Read(ent,0xa8,type);Read(ent,0xad,lvl);d["name"]=ZealEntName(ent);d["type"]=type;d["level"]=lvl;}
 d["killer_id"]=killer;
 if(killer)if(auto* k=ZealEntityById(killer))d["killer_name"]=ZealEntName(k);
 Publish(PipeType::Death,d.dump());
}
void WriteSpellAction(const char* buffer){
 if(options.spells<=0)return;
 std::uint16_t target=0,source=0,spell=0;BYTE buffUnknown=0;
 std::memcpy(&target,buffer,2);std::memcpy(&source,buffer+2,2);std::memcpy(&spell,buffer+30,2);std::memcpy(&buffUnknown,buffer+33,1);
 void* spellMgr=Global(0x805cb0);if(!spellMgr)return; // *(SPELLMGR**)0x805CB0
 void* spellPtr=nullptr;
 if(spell<1||spell>=4000||!Read(spellMgr,std::size_t(spell)*sizeof(void*),spellPtr)||!spellPtr)return;
 if(options.spells==1){BYTE st=1;if(!Read(spellPtr,0x87,st)||st!=0)return;} // detrimental only (SpellType 0)
 using Json=nlohmann::json;
 Json d={{"spell_id",spell},{"source_id",source},{"target_id",target},{"success",buffUnknown==0x04}};
 if(auto* s=ZealEntityById(source))d["source_name"]=ZealEntName(s);
 if(auto* tg=ZealEntityById(target))d["target_name"]=ZealEntName(tg);
 Publish(PipeType::Spell,d.dump());
}
void WriteConsider(const char* buffer){
 std::uint16_t targetId=0;std::uint32_t faction=0;
 std::memcpy(&targetId,buffer+2,2);std::memcpy(&faction,buffer+4,4);
 auto* ent=ZealEntityById(targetId);if(!ent)return;
 BYTE type=255;if(!Read(ent,0xa8,type)||type!=1)return; // NPCs only (players always ally)
 int f=int(faction);if(f>=6&&f<=9)f=15-f; // undo server swap of worst four standings
 Publish(PipeType::Consider,nlohmann::json{{"spawn_id",targetId},{"name",ZealEntName(ent)},{"faction",f}}.dump());
}
bool HandleConsider(const char* buffer){
 std::uint16_t targetId=0;std::memcpy(&targetId,buffer+2,2);
 if(PipeClientCount())WriteConsider(buffer);
 auto it=autoConsiders.find(targetId);
 if(it==autoConsiders.end())return false;
 const bool ours=GetTickCount64()-it->second<=kAutoConsiderTimeoutMs;
 autoConsiders.erase(it);
 return ours;
}
void AutoConsider(){
 const auto* state=GetClientState();
 const bool enabled=options.consider&&options.enabled&&PipeClientCount()>0&&state&&state->GetLocalPlayer();
 void* target=enabled?static_cast<void*>(state->GetTarget()):nullptr;
 std::uint16_t tid=0;if(target)Read(target,0x94,tid);
 const int targetId=tid;
 if(targetId==lastAutoConsiderTarget)return;
 lastAutoConsiderTarget=targetId;
 if(!target||target==static_cast<void*>(state->GetLocalPlayer()))return;
 BYTE type=255;if(!Read(target,0xa8,type)||type!=1)return;
 const auto now=GetTickCount64();
 std::erase_if(autoConsiders,[now](const auto& r){return now-r.second>kAutoConsiderTimeoutMs;});
 if(autoConsiders.count(targetId))return;
 autoConsiders[targetId]=now;
 using DoConsiderFn=void(__cdecl*)(void*,const char*);
 static DoConsiderFn fn=nullptr;static bool tried=false;
 if(!tried){tried=true;fn=reinterpret_cast<DoConsiderFn>(ResolvePreferredVA(module,0x4f6364,5));}
 if(fn)fn(target," "); // Zeal do_consider
}
char __fastcall ZealWorldMessageHook(int* conn,int unused,unsigned int unk,unsigned int opcode,char* buffer,unsigned int len){
 if(buffer&&len&&HudAssistIncoming(opcode,buffer,len))return 1; // Zeal AssistTarget may swallow assist replies
 if(buffer&&len)HudFloatingPacket(opcode,buffer,len); // Zeal HPUpdate heal numbers
 if(buffer&&opcode==0x414D)HudCameraZonePacket(); // Zeal RequestClientZoneChange
 if(buffer&&len&&options.enabled){
  if(opcode==0x404A&&len>=20&&PipeClientCount()>0)WriteDeath(buffer); // DeathDamage
  else if(opcode==0x4046&&len>=36&&PipeClientCount()>0){BYTE t=0;std::memcpy(&t,buffer+24,1);if(t==231)WriteSpellAction(buffer);} // Action, spell type
  else if(opcode==0x4137&&len>=24){if(HandleConsider(buffer))return 1;} // Consider: suppress our own auto reply
 }
 return g_originalWorldMessage?g_originalWorldMessage(conn,unused,unk,opcode,buffer,len):0;
}
// Zeal labels/gauges: Zeal's labels_hook wraps the client's own
// GetLabel (0x436680) / GetGauge (0x43600D) with CXSTR helpers
// (ctor 0x575F30, CastToCharPtr 0x577E80, FreeRep 0x575DC0). Call the
// originals directly, exactly as Zeal's fallthrough does for most ids.
struct ZealCxStr{void* data=nullptr;};
using ZealGetLabelFn=bool(__cdecl*)(int,ZealCxStr*,bool*,unsigned long*);
using ZealGetGaugeFn=int(__cdecl*)(int,ZealCxStr*);
using ZealCxCtorFn=void(__thiscall*)(ZealCxStr*,const char*);
using ZealCxCastFn=char*(__thiscall*)(const ZealCxStr*);
using ZealCxFreeFn=void(__thiscall*)(ZealCxStr*,void*);
std::optional<std::pair<std::string,std::string>> ZealNativeLabelGauges(){
 static ZealGetLabelFn getLabel=nullptr;static ZealGetGaugeFn getGauge=nullptr;
 static ZealCxCtorFn ctor=nullptr;static ZealCxCastFn cast=nullptr;static ZealCxFreeFn freeRep=nullptr;
 static bool tried=false;
 if(!tried){tried=true;
  auto ris=[](std::uintptr_t va){return ResolvePreferredVA(module,va,16);};
  getLabel=reinterpret_cast<ZealGetLabelFn>(ris(0x436680));
  getGauge=reinterpret_cast<ZealGetGaugeFn>(ris(0x43600d));
  ctor=reinterpret_cast<ZealCxCtorFn>(ris(0x575f30));
  cast=reinterpret_cast<ZealCxCastFn>(ris(0x577e80));
  freeRep=reinterpret_cast<ZealCxFreeFn>(ris(0x575dc0));
  if(!getLabel||!getGauge||!ctor||!cast||!freeRep){getLabel=nullptr;getGauge=nullptr;}
 }
 if(!getLabel||!getGauge)return std::nullopt;
 using Json=nlohmann::json;
 Json labels=Json::array(),gauges=Json::array();
 auto textOf=[&](ZealCxStr& s){if(!s.data)return std::string{};const char* p=cast(&s);return p?Utf8(p):std::string{};};
 auto done=[&](ZealCxStr& s){if(s.data)freeRep(&s,s.data);};
 static constexpr int kLabelIds[]={1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47,48,49,50,51,52,53,54,55,56,57,58,59,60,61,62,63,64,65,66,67,68,69,70,71,72,73,74,80,81,82,124,125,134,135,136,137,138,139,140};
 void* charInfo=Global(0x7f94e8);
 for(int id:kLabelIds){ZealCxStr tmp{};ctor(&tmp,"");bool ov=false;unsigned long color=0;
  const bool val=getLabel(id,&tmp,&ov,&color);
  Json meta=Json::object();
  if(id>=45&&id<=59&&charInfo){ // Zeal buff meta ticks (CharInfo Buff slots)
   const int slot=id-45;const std::size_t base=slot<15?0x264+std::size_t(slot)*0xA:0xDF2+std::size_t(slot-15)*0xA;
   std::uint16_t sid=0xFFFF,ticks=0;
   if(Read(charInfo,base+4,sid)&&sid!=0xFFFF)Read(charInfo,base+6,ticks);
   meta["ticks"]=int(ticks);
  }
  std::string text=tmp.data?textOf(tmp):std::string{};
  bool emit=val&&tmp.data;
  if(id==29){ // Zeal override: clear when no target or a corpse
   const auto* st=GetClientState();void* tgt=st?st->GetTarget():nullptr;BYTE tt=255;
   const bool has=tgt&&Read(tgt,0xa8,tt);
   if(!has||tt>1)text="";emit=true;
  }
  if(id==28&&(options.showTargetSpawnId||options.showTargetDistance)){
   const auto* st=GetClientState();void* tgt=st?st->GetTarget():nullptr;
   if(tgt){
    int dist=0;bool showDist=false;
    if(options.showTargetDistance){
     void* selfEnt=st->GetLocalPlayer();
     float sx=0,sy=0,tx=0,ty=0;
     if(selfEnt&&Read(selfEnt,0x48,sx)&&Read(selfEnt,0x4c,sy)&&Read(tgt,0x48,tx)&&Read(tgt,0x4c,ty)){
      dist=int(std::hypot(tx-sx,ty-sy));if(dist>=250)dist=0;showDist=dist>0;
     }
    }
    if(options.showTargetSpawnId||showDist){
     std::uint16_t sid=0;Read(tgt,0x94,sid);
     const std::string nm=Name(tgt,0x01);
     char buf[256];
     if(options.showTargetSpawnId&&showDist)std::snprintf(buf,sizeof(buf),"%s (%d, %d)",nm.c_str(),int(sid),dist);
     else if(options.showTargetSpawnId)std::snprintf(buf,sizeof(buf),"%s (%d)",nm.c_str(),int(sid));
     else std::snprintf(buf,sizeof(buf),"%s (%d)",nm.c_str(),dist);
     text=buf;emit=true;
    }
   }
  }
  if(id==80){int mana=0,maxMana=0,endur=0,maxEndur=0;ReadHudLocalResources(mana,maxMana,endur,maxEndur);char buf[64];std::snprintf(buf,sizeof(buf),"%d/%d",mana,maxMana);text=buf;emit=true;}
  if(id==81){const double pct=std::clamp(HudExpPerHour()/330.0*100.0,0.0,999.0);char buf[64];std::snprintf(buf,sizeof(buf),"%.0f",pct);text=buf;emit=true;}
  if(id==82){
   text="";
   const auto* st=GetClientState();void* tgt=st?st->GetTarget():nullptr;std::uint16_t owner=0;
   if(tgt&&Read(tgt,0x96,owner)&&owner)if(void* o=ZealEntityById(owner))text=ZealEntName(o);
   emit=true;
  }
  if(emit)labels.push_back(Json{{"type",id},{"value",text},{"meta",meta}});
  done(tmp);}
 static constexpr int kGaugeIds[]={1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,23,24,25,26,27,28,29,30,31,32,33};
 for(int id:kGaugeIds){
  if(id==23){ // Zeal experience gauge: permille of %(330xp=100%)/hr
   const int v=int(std::clamp(HudExpPerHour()*1000.f/330.f,0.f,1000.f));
   gauges.push_back(Json{{"type",id},{"text",""},{"value",v}});continue;
  }
  if(id==24){ // Zeal tick gauge: drains 1000->0 over the 6010ms tick
   const float frac=HudTickCycleFraction();
   if(frac>=0){const long rem=long((1.f-frac)*6010.f);long secs=rem/1000+1;if(secs>6)secs=6;
    gauges.push_back(Json{{"type",id},{"text",std::to_string(secs)},{"value",int(rem*1000/6010)}});continue;}
  }
  { // Zeal gauge overrides (labels.cpp): 25 cast recovery, 26-33 recasts, 34 attack timer
   const auto* st=GetClientState();
   void* selfEnt=st?st->GetLocalPlayer():nullptr;
   void* actorInfo=nullptr;if(selfEnt)Read(selfEnt,0x84,actorInfo);
   unsigned gameTime=0;if(void* disp=Global(0x7f9510))Read(disp,0xC8,gameTime);
   auto pushGauge=[&](const std::string& txt,int val){gauges.push_back(Json{{"type",id},{"text",txt},{"value",val}});};
   if(id==25){
    unsigned rec=0;
    if(actorInfo){unsigned timeout=0;Read(actorInfo,0x160,timeout);if(timeout>gameTime)rec=timeout-gameTime;}
    pushGauge(std::to_string(int((rec+500)/1000)),int(std::clamp(rec*1000/2500,0u,1000u)));continue;
   }
   if(id>=26&&id<=33){
    const int idx=id-26;int value=0;std::string txt="0";
    std::int16_t spellId=0;
    bool valid=charInfo&&Read(charInfo,0xB32+idx*2,spellId)&&spellId>0&&spellId<4000;
    void* spellPtr=nullptr;
    if(valid){void* mgr=Global(0x805cb0);valid=mgr&&Read(mgr,std::size_t(spellId)*sizeof(void*),spellPtr)&&spellPtr!=nullptr;}
    std::uint16_t casting=0;
    if(valid&&actorInfo)Read(actorInfo,0x27C,casting);
    unsigned timeout=0;
    if(valid&&actorInfo)Read(actorInfo,0xD8+idx*4,timeout);
    if(valid&&casting!=spellId&&timeout>gameTime){
     const int timeLeft=int(timeout-gameTime);
     txt=std::to_string((timeLeft+500)/1000);
     std::int32_t full=0;if(spellPtr)Read(spellPtr,0x1C,full);
     full=std::max(1000,full);
     value=int(std::clamp(1000*timeLeft/full,0,1000));
    }
    pushGauge(txt,value);continue;
   }
   if(id==34){
    std::string txt="";int value=0;
    BYTE ready=1;const auto ra=ResolvePreferredVA(module,0x7cd844,1);
    if(ra)Read(reinterpret_cast<const void*>(ra),0,ready);
    if(selfEnt&&actorInfo&&charInfo&&!ready){
     auto itemDelay=[&](int slot)->unsigned{
      void* item=nullptr;Read(charInfo,0xD7C+slot*4,item);if(!item)return 0;
      BYTE delay=0,skill=0;Read(item,0x1DD,delay);Read(item,0x1E1,skill);
      if(!delay)return 0;
      if(skill<6)return unsigned(delay)*100;
      if(skill==0x16){
       void* base=Global(0x7f7aec);void* row=nullptr;unsigned v=0;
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
       void* base=Global(0x7f7aec);void* row=nullptr;unsigned v=0;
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
       void* base=Global(0x7f7aec);void* row=nullptr;unsigned v=0;
       if(base&&Read(base,std::size_t(delay)*sizeof(void*),row)&&row)Read(row,sizeof(unsigned),v);
       attackDelay=v;
      }
     }
     if(attackDelay){
      using ModifyFn=unsigned(__thiscall*)(void*,unsigned,unsigned);
      static ModifyFn fn=nullptr;static bool tried=false;
      if(!tried){tried=true;fn=reinterpret_cast<ModifyFn>(ResolvePreferredVA(module,0x50a039,5));}
      if(fn)attackDelay=fn(selfEnt,attackDelay,isBow?1:0);
     }
     unsigned attackTimer=0;Read(actorInfo,0x68,attackTimer);
     const unsigned delayTime=gameTime-attackTimer;
     if(attackDelay&&attackDelay>delayTime){
      const int timeLeft=int(attackDelay-delayTime);
      txt=std::to_string((timeLeft+999)/1000);
      value=int(std::clamp(1000u*timeLeft/attackDelay,0u,1000u));
     }
    }
    pushGauge(txt,value);continue;
   }
  }
  ZealCxStr tmp{};ctor(&tmp,"");const int v=getGauge(id,&tmp);
  gauges.push_back(Json{{"type",id},{"text",tmp.data?textOf(tmp):std::string{}},{"value",v}});
  done(tmp);}
 return std::pair{labels.dump(-1,' ',false,Json::error_handler_t::replace),gauges.dump(-1,' ',false,Json::error_handler_t::replace)};
}
void Snapshot(){
 const auto* state=GetClientState();ZoneSnapshot zone;
 if(!state || !state->GetZoneSnapshot(zone))return;
 auto self=Entity(state->GetLocalPlayer());if(!self)return;
 PipeSnapshot s;s.self=*self;s.zone=zone.zoneIdValid?zone.zoneId:0;character=s.self.name;
 { static unsigned lastZone=0;if(lastZone&&s.zone&&s.zone!=lastZone)autoConsiders.clear();if(s.zone)lastZone=s.zone; }
  BYTE attacking=0;Read(VA(0x7f6ffe,1),0,attacking);s.autoattack=attacking!=0; // Zeal is_autoattacking
  s.target=Entity(state->GetTarget());
  { // Zeal: ActorInfo->PetID (SHORT +0x1C2, -1 when no pet)
   void* actorInfo=nullptr;std::int16_t petId=0;
   if(Read(state->GetLocalPlayer(),0x84,actorInfo)&&actorInfo&&Read(actorInfo,0x1c2,petId)&&petId>0)s.pet=std::uint32_t(petId);
  }
  { // Zeal GroupInfo (direct 0x7912B0): is_in_group = LeaderName[0]; EntityList +0x148
   auto* groupInfo=VA(0x7912b0,0x15c+64);
   s.inGroup=groupInfo&&!Name(groupInfo,0x15c).empty();
   if(s.inGroup)for(int i=0;i<5;++i){void* member=nullptr;
    if(Read(groupInfo,0x148+i*4,member)&&member)if(auto e=Entity(member))s.group.push_back(*e); // Zeal: all slots incl. self
   }
  }
  ReadHudLocalResources(s.mana,s.maxMana,s.endurance,s.maxEndurance);
  std::vector<PipeRaidMember> roster;auto* raid=VA(0x7914d0,0x3b10); // Zeal RaidInfo direct
  int raidCount=0;if(raid)Read(raid,0x3acc,raidCount);raidCount=std::clamp(raidCount,0,72);
  std::string raidLeader;if(raid)raidLeader=Name(raid,0x3ad0);
  for(int i=0;i<raidCount;++i){
   std::size_t off=0x48+std::size_t(i)*0xd0; // RaidMember stride 0xD0
   PipeRaidMember m;m.entity.name=Name(raid,off);if(m.entity.name.empty())continue;
   m.classText=Name(raid,off+0x48);{char lt[8]{};if(Read(raid,off+0x40,lt)){lt[sizeof(lt)-1]='\0';m.levelText=lt;}}
   char levelText[8]{};if(Read(raid,off+0x40,levelText)){levelText[sizeof(levelText)-1]='\0';m.entity.level=std::atoi(levelText);}
   std::uint16_t cls16=0;if(Read(raid,off+0xc8,cls16))m.entity.cls=cls16; // ClassValue
   BYTE groupLeader=0;Read(raid,off+0xcb,groupLeader); // IsGroupLeader
   std::uint32_t groupNumber=0xffffffffu;Read(raid,off+0xcc,groupNumber); // GroupNumber
   m.group=groupNumber==0xffffffffu?-1:int(groupNumber);
   m.rank=m.entity.name==raidLeader&&!raidLeader.empty()?"Raid Leader":groupLeader?"Group Leader":"";
   roster.push_back(m);
  }
  // Resolve pet and raid members by walking only while a consumer needs a snapshot.
  // One bulk copy per spawn (next/id/name all lie in the first 0x160 bytes)
  // instead of a full Entity() read for every spawn in the zone.
  std::unordered_map<std::string_view,int> rosterByName;
  for(int i=0;i<int(roster.size());++i)rosterByName.emplace(roster[i].entity.name,i);
  std::vector<PipeEntity> matched(roster.size());
  std::vector<char> hasMatched(roster.size(),0);
  static thread_local std::unordered_set<void*> seen;seen.clear();
  void* spawn=nullptr;if(s.pet || !roster.empty())spawn=Global(0x7f9498); // EntListPtr var -> head
  while(spawn && seen.size()<8192){
   if(!seen.insert(spawn).second)break;
   std::array<BYTE,0x160> bytes{};
   void* next=nullptr;
   if(!Read(spawn,0,bytes)){if(!Read(spawn,0x7c,next))break;spawn=next;continue;}
   if(bytes[0]!=0x03)break; // Zeal StructType validity
   std::memcpy(&next,bytes.data()+0x7c,sizeof(next)); // Entity.Next
   std::uint16_t id16=0;std::memcpy(&id16,bytes.data()+0x94,sizeof(id16)); // SpawnId
   const std::uint32_t id=id16;
   if(id && s.pet && id==s.pet){if(auto e=Entity(spawn))s.petEntity=*e;}
   if(id && !rosterByName.empty()){
    const char* raw=reinterpret_cast<const char*>(bytes.data()+0x01);
    const char* nul=static_cast<const char*>(std::memchr(raw,'\0',30));
    if(nul){
     auto found=rosterByName.find(std::string_view(raw,std::size_t(nul-raw)));
     if(found!=rosterByName.end() && !hasMatched[found->second]){
      if(auto e=Entity(spawn)){matched[found->second]=*e;hasMatched[found->second]=1;}
     }
    }
   }
   spawn=next;
  }
 for(int i=0;i<int(roster.size());++i){auto& m=roster[i];if(hasMatched[i])m.entity=matched[i];s.raid.push_back(m);}
 { // Zeal main_loop order: raid, group, native labels/gauges, player.
  auto native=ZealNativeLabelGauges();
  for(const auto& [type,data]:BuildPipeMessages(s,options.verbose)){
   if(native&&type==1){Publish(PipeType::Label,native->first);Publish(PipeType::Gauge,native->second);continue;}
   if(native&&type==2)continue; // replaced by native Zeal labels/gauges above
   Publish(static_cast<PipeType>(type),data);
  }
 }
}
}
bool InitializePipes(HMODULE game,const ValidatedClient& token){if(!token.IsValidFor(game))return false;module=game;validation=token;
 if(!g_originalWorldMessage){ // Zeal HandleWorldMessage hook (0x4E829F)
  BYTE actual[5]{};const auto addr=ResolvePreferredVA(module,0x4e829f,5);
  if(addr&&Read(reinterpret_cast<const void*>(addr),0,actual))
   InstallDetour(module,validation,0x4e829f,actual,5,reinterpret_cast<void*>(&ZealWorldMessageHook),reinterpret_cast<void**>(&g_originalWorldMessage));
 }
 return true;}
PipeOptions GetPipeOptions(){return options;}
void SetPipeOptions(PipeOptions value){value.delay=value.delay==0?0:std::clamp(value.delay,25,5000);options=value;if(!value.zealAlias){zealServer.Stop();zealStarted=false;}if(!value.enabled){server.Stop();zealServer.Stop();started=zealStarted=false;character.clear();}if(!settings.empty())SavePipes(settings.c_str());}
void LoadPipes(const wchar_t* path){settings=path;PipeOptions value;value.enabled=GetPrivateProfileIntW(L"Pipes",L"Enabled",1,path)!=0;value.verbose=GetPrivateProfileIntW(L"Pipes",L"Verbose",0,path)!=0;value.zealAlias=GetPrivateProfileIntW(L"Pipes",L"ZealAlias",0,path)!=0;value.delay=int(GetPrivateProfileIntW(L"Pipes",L"Delay",100,path));value.delay=value.delay==0?0:std::clamp(value.delay,25,5000);value.spells=std::clamp(int(GetPrivateProfileIntW(L"Pipes",L"Spells",0,path)),0,2);value.consider=GetPrivateProfileIntW(L"Pipes",L"Consider",0,path)!=0;value.showTargetSpawnId=GetPrivateProfileIntW(L"Pipes",L"ShowTargetSpawnId",0,path)!=0;value.showTargetDistance=GetPrivateProfileIntW(L"Pipes",L"ShowTargetDistance",0,path)!=0;options=value;}
void SavePipes(const wchar_t* path){auto put=[&](const wchar_t* key,int value){auto text=std::to_wstring(value);WritePrivateProfileStringW(L"Pipes",key,text.c_str(),path);};put(L"ZealAlias",options.zealAlias);put(L"Enabled",options.enabled);put(L"Verbose",options.verbose);put(L"Delay",options.delay);put(L"Spells",options.spells);put(L"Consider",options.consider?1:0);put(L"ShowTargetSpawnId",options.showTargetSpawnId?1:0);put(L"ShowTargetDistance",options.showTargetDistance?1:0);}
void TickPipes(){
 if(!options.enabled || !validation.IsValidFor(module) || GetInitializationStatus()!=InitializationStatus::Ready)return;
 try{
  if(!started)started=server.Start(L"\\\\.\\pipe\\gusto_"+std::to_wstring(GetCurrentProcessId()));
  if(!started)return;
   static ULONGLONG lastTick=0;
   const auto tickNow=GetTickCount64();
   if(lastTick&&tickNow-lastTick<16)return;
   lastTick=tickNow;
   AutoConsider(); // Zeal main_loop: auto_consider() before the delay gate
   server.Tick();
  if(options.zealAlias && !zealStarted)zealStarted=zealServer.Start(L"\\\\.\\pipe\\zeal_"+std::to_wstring(GetCurrentProcessId()));
  if(zealStarted)zealServer.Tick();
  auto now=GetTickCount64();
  // Completion-based like the other spawn sweeps: timestamp after the
  // snapshot so a slow walk (crowded zone, Wine read costs) waits a full
  // delay afterwards instead of rerunning back-to-back and pegging the
  // game thread.
  if((server.Clients()+zealServer.Clients()) && options.delay>0 && now-lastOutput>=std::uint64_t(options.delay)){Snapshot();lastOutput=GetTickCount64();server.Tick();if(zealStarted)zealServer.Tick();}
 }catch(const std::exception&){server.Stop();zealServer.Stop();started=zealStarted=false;}
}
void ShutdownPipes(){server.Stop();zealServer.Stop();started=zealStarted=false;character.clear();lastOutput=0;}
void PipeChat(const char* message,int color){
 if(!options.enabled || !(server.Clients()+zealServer.Clients()) || !message)return;
 try{std::string clean;for(std::size_t i=0;i<4096 && message[i];++i)if(static_cast<unsigned char>(message[i])>=32)clean+=message[i];
  Publish(PipeType::Log,nlohmann::json{{"type",color},{"text",Utf8(clean)}}.dump());
 }catch(const std::exception&){}
}
void PipeItem(int itemId,const std::string& name){
 if(!options.enabled||!PipeClientCount())return;
 Publish(PipeType::Item,nlohmann::json{{"item_id",itemId},{"name",Utf8(name)}}.dump()); // Zeal write_item
}
std::string PipeStatus(){return "Pipe: \\\\.\\pipe\\gusto_"+std::to_string(GetCurrentProcessId())+", "+(options.enabled?"on":"off")+", clients="+std::to_string(server.Clients())+", zeal="+(options.zealAlias?"on":"off")+", zeal clients="+std::to_string(zealServer.Clients())+", delay="+std::to_string(options.delay)+"ms, drops="+std::to_string(server.Drops())+", error="+std::to_string(server.Error());}
bool HandlePipeCommand(std::string_view text,std::string& reply){
 std::istringstream input{std::string(text)};std::string cmd,value;input>>cmd;
 if(cmd=="/gusto"){input>>value;if(value!="pipes" && value!="pipe")return false;input>>value;
  if(value.empty()||value=="status"){reply=PipeStatus();return true;}
  auto cfg=options;if(value=="zeal"){std::string state;input>>state;if(state=="on")cfg.zealAlias=true;else if(state=="off")cfg.zealAlias=false;else{reply="Use /gusto pipes zeal [on|off].";return true;}}else if(value=="on")cfg.enabled=true;else if(value=="off")cfg.enabled=false;else{reply="Use /gusto pipes [on|off|status].";return true;}SetPipeOptions(cfg);reply=PipeStatus();return true;
 }
 if(cmd!="/pipe" && cmd!="/pipedelay" && cmd!="/pipeverbose" && cmd!="/pipespells" && cmd!="/pipeconsider")return false;
 if(cmd=="/pipe"){
  std::string data;std::getline(input>>std::ws,data);if(data.size()>4096){reply="Pipe text exceeds 4096 bytes.";return true;}
  if(!options.enabled){reply="Gusto pipes are off.";return true;}
  try{Publish(PipeType::Custom,nlohmann::json{{"text",Utf8(data)}}.dump());}catch(const std::exception&){reply="Unable to encode pipe text.";}return true;
 }
 if(cmd=="/pipespells"){ // Zeal update_pipe_spells
  std::string mode;input>>mode;auto cfg=options;bool changed=true;
  if(mode=="off")cfg.spells=0;else if(mode=="detrimental")cfg.spells=1;else if(mode=="all")cfg.spells=2;
  else{changed=false;if(!mode.empty()){reply="usage: /pipespells [all | detrimental | off]";return true;}}
  SetPipeOptions(cfg);static const char* names[]={"off","detrimental","all"};
  reply=std::string("pipe spells ")+(changed?"is now ":"is ")+names[cfg.spells];return true;
 }
 if(cmd=="/pipeconsider"){ // Zeal /pipeconsider
  std::string state;input>>state;auto cfg=options;
  if(state=="on")cfg.consider=true;else if(state=="off")cfg.consider=false;else if(state.empty())cfg.consider=!cfg.consider;
  else{reply="Use /pipeconsider [on|off].";return true;}
  SetPipeOptions(cfg);reply=std::string("pipe consider is now ")+(cfg.consider?"on":"off");return true;
 }
 auto cfg=options;input>>value;
 if(cmd=="/pipedelay"){
  int delay=-1;std::istringstream number(value);char extra;
  if(!(number>>delay)||(number>>extra)||delay<0||delay>5000){reply="Use /pipedelay <0 or 25-5000 milliseconds>.";return true;}cfg.delay=delay;
 }else{if(value.empty())cfg.verbose=!cfg.verbose;else if(value=="on")cfg.verbose=true;else if(value=="off")cfg.verbose=false;else{reply="Use /pipeverbose [on|off].";return true;}}
 SetPipeOptions(cfg);reply=PipeStatus()+", verbose="+(cfg.verbose?"on":"off");return true;
}
}
