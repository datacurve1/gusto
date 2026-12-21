#include "gusto/client/rof2/pipe_model.hpp"
#include "gusto/third_party/json.hpp"
#include <cstdio>
#include <cstdlib>
using namespace gusto::client::rof2;
using Json=nlohmann::json;
int main(){
 int count=0;auto check=[&](bool b){if(!b){std::printf("FAIL: pipe model check %d\n",count+1);std::exit(1);}++count;};
 PipeSnapshot s;s.self={"Aggatha",123,1,2,3,64,50,100,60,11,1,0,true};s.zone=202;s.mana=250;s.maxMana=500;s.endurance=800;s.maxEndurance=1000;
 s.target=PipeEntity{"a_skeleton",456,3,4,5,32,80,100,45,1,60,1,true};s.pet=789;
 s.inGroup=true;s.group.push_back({"Friend",987,10,20,30,256,75,100,60,2,1,0,true});s.raid.push_back({s.group[0],1,"Group Leader","60","Warrior"});s.petEntity=PipeEntity{"Pet",111,7,8,9,128,50,100,30,1,5,1,true};
 auto messages=BuildPipeMessages(s,false);check(messages.size()==5);
 auto find=[&](int type){for(const auto& [t,data]:messages)if(t==type)return Json::parse(data);return Json();};
 auto player=find(3);check(player["zone"]==202 && player["spawn_id"]==123);check(player["target_id"]==456 && player["target_loc"]["x"]==3);check(player["pet_id"]==789 && player["pet_loc"]["x"]==7 && player["pet_heading"]==128);
 auto group=find(6);check(group[0]["name"]=="Friend" && !group[0].contains("hp_current"));
 auto raid=find(5);check(raid[0]["group"]=="2" && raid[0]["rank"]=="Group Leader" && raid[0]["level"]=="60" && raid[0]["class"]=="Warrior");
 auto labels=find(1);bool name=false,mana=false;for(auto l:labels){if(l["type"]==1)name=l["value"]=="Aggatha";if(l["type"]==124)mana=l["value"]=="250";}check(name&&mana);
 auto gauges=find(2);auto value=[&](int type){for(auto& g:gauges)if(g["type"]==type)return g["value"].get<int>();return -1;};check(value(1)==500 && value(2)==500 && value(3)==800);
 s.target->x=1000;messages=BuildPipeMessages(s,true);player=find(3);check(!player.contains("target_loc"));group=find(6);check(group[0]["hp_current"]==75);
 s.target->appearance=true;s.target->texture=255;s.target->gender=1;s.target->height=9.5f;s.target->equipMaterial[0]=3;s.target->equipPrimary=17;s.target->equipSecondary=18;
 s.group[0].appearance=true;s.group[0].gender=0;s.group[0].face=4;s.group[0].hairStyle=2;s.group[0].equipColor[1]=0x112233;
 messages=BuildPipeMessages(s,true);player=find(3);group=find(6);
 check(player["target_texture"]==255&&player["target_gender"]==1&&player["target_size"]==9.5&&player["target_equipment"].size()==9&&player["target_equipment"][0]==3&&player["target_equipment"][8]==18);
 check(group[0]["appearance"]["gender"]==0&&group[0]["appearance"]["face"]==4&&group[0]["appearance"]["hair_style"]==2&&group[0]["appearance"]["equipment"].size()==9&&group[0]["appearance"]["equipment_colors"][1]==0x112233);
 messages=BuildPipeMessages(s,false);check(find(3)["target_texture"]==255&&!find(6)[0].contains("appearance")); // Zeal: target fields unconditional, appearance verbose-only
 s.target.reset();s.pet=0;s.group.clear();s.raid.clear();s.petEntity.reset();messages=BuildPipeMessages(s,false);player=find(3);check(!player.contains("target_id") && !player.contains("pet_id"));check(find(5).empty() && find(6).empty());
 s.self.hp=-1;s.self.maxHP=0;s.mana=-1;s.maxMana=0;s.endurance=-1;messages=BuildPipeMessages(s,false);check(find(2).empty());
 s.self.name="Quoted \"Name\"\n";messages=BuildPipeMessages(s,false);labels=find(1);check(labels[0]["value"]==s.self.name);
 std::printf("PASS: %d pipe snapshot checks (Zeal types, fields, resources, range, empty rosters, unknowns and escaping)\n",count);
}
