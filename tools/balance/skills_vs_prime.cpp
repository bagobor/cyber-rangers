// Warden Prime at cycle N (argument) against the starting rig, a Bulwark Mk II and Mk III
// and an Arbiter Mk III with skill mixes, 40 seeds.
#include "sim/endgame.h"
#include "sim/fitting.h"
#include "sim/skills.h"
#include <cstdio>
#include <cstdlib>
#include <array>
#include <vector>
using namespace cr;
void fit(Agent& me, int rig){
  if(rig==1){ me.chassis=3; me.core=2; me.mounts={{Weapon::Icebreaker,2},{Weapon::FragPacket,2},{Weapon::LogicBomb,2},{Weapon::LogicBomb,2}}; me.modules={{ModuleKind::FirewallGen,2},{ModuleKind::AutoPatcher,2},{ModuleKind::PingRadar,2}}; }
  if(rig==3){ me.chassis=5; me.core=3; me.mounts={{Weapon::Icebreaker,3},{Weapon::FragPacket,3},{Weapon::LogicBomb,3},{Weapon::LogicBomb,3}}; me.modules={{ModuleKind::FirewallGen,3},{ModuleKind::AutoPatcher,3},{ModuleKind::PingRadar,3}}; }
  if(rig==2){ me.chassis=3; me.core=3; me.mounts={{Weapon::Icebreaker,3},{Weapon::FragPacket,3},{Weapon::LogicBomb,3},{Weapon::LogicBomb,3}}; me.modules={{ModuleKind::FirewallGen,3},{ModuleKind::AutoPatcher,3},{ModuleKind::PingRadar,3}}; }
}
struct Cfg{ const char* name; std::array<int,6> s; };
int main(int argc,char**argv){
  int at=atoi(argv[1]);
  std::vector<Cfg> cfgs={{"none",{0,0,0,0,0,0}},{"targeting 5",{5,0,0,0,0,0}},{"evasion 5",{0,5,0,0,0,0}},{"botnet 3",{0,0,0,0,0,3}},{"botnet 5",{0,0,0,0,0,5}},{"tgt5 eva2",{5,2,0,0,0,0}},{"tgt5 bot2",{5,0,0,0,0,2}},{"bot5 tgt2",{2,0,0,0,0,5}}};
  for(int rig=0;rig<=3;++rig) for(auto&c:cfgs){
    int won=0, N=40; double rounds=0;
    for(uint64_t seed=1;seed<=N;++seed){
      World w=generate(seed);
      for(int k=0;k<at&&w.ending==Ending::None;++k) endTurn(w);
      Agent& me=w.me(); fit(me,rig); for(int i=0;i<6;++i) me.skills[i]=c.s[i]; refit(me); me.hull=me.maxHull;
      me.subnet=w.deepSubnet; me.destination=-1; me.docked=-1; me.downTurns=0;
      Battle b=startBattle(w,w.deepSubnet);
      for(int r=0;r<150&&!b.over();++r){aiPlot(b,b.player);battleRound(b);}
      rounds+=b.round; won+=b.outcome==BattleOutcome::Won;
    }
    printf("rig %s  %-12s won %2d/40  rounds %.0f\n", rig==0?"start":rig==1?"Bulwark MkII":rig==2?"Bulwark MkIII":"Arbiter MkIII", c.name, won, rounds/N);
  }
}
