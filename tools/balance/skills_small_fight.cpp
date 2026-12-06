// The starting rig (or Bulwark Mk TIER) against SWARMS early swarms, each combat skill at 3 and 5.
// Arguments: SWARMS [TIER].
#include "sim/skills.h"
#include "sim/battle.h"
#include "sim/fitting.h"
#include <cstdio>
#include <cstdlib>
using namespace cr;
World arena(int swarms, uint64_t seed){
  World w=generate(seed); const int s=w.me().subnet; w.me().docked=-1; int placed=0;
  for(Agent&a:w.agents){ if(a.kind==AgentKind::Player) continue;
    if(a.kind==AgentKind::Purger && a.id!=w.wardenPrime && placed<swarms){a.subnet=s;++placed;} else a.alive=false; }
  w.subnets[s].fleet=0; return w;
}
int main(int argc,char**argv){
  int swarms=atoi(argv[1]); int tier=argc>2?atoi(argv[2]):0;
  const char* names[]={"none","targeting","evasion","systems","market","social","botnet"};
  for(int sk=-1; sk<6; ++sk){ if(sk==3||sk==4) continue;
    for(int lvl: {3,5}){ if(sk<0 && lvl==5) continue;
      int won=0; double hull=0, wear=0, rounds=0; int N=200;
      for(int i=0;i<N;++i){
        World w=arena(swarms, 100+i); Agent& me=w.me();
        if(tier){ me.chassis=3; me.core=tier; me.mounts={{Weapon::Icebreaker,tier},{Weapon::FragPacket,tier},{Weapon::LogicBomb,tier},{Weapon::LogicBomb,tier}}; me.modules={{ModuleKind::FirewallGen,tier},{ModuleKind::AutoPatcher,tier},{ModuleKind::PingRadar,tier}}; }
        if(sk>=0) me.skills[sk]=lvl; refit(me); me.hull=me.maxHull;
        Battle b=startBattle(w,me.subnet);
        for(int r=0;r<150&&!b.over();++r){aiPlot(b,b.player);battleRound(b);}
        rounds+=b.round; const Combatant& u=b.units[b.player];
        if(b.outcome==BattleOutcome::Won){ ++won; hull+=float(u.hull)/u.maxHull; }
        for(auto&m:u.mounts) wear+=m.wear;
      }
      printf("%-10s %d: won %5.1f%%  hull left %3.0f%%  wear %.2f  rounds %.1f\n", sk<0?"none":names[sk+1], sk<0?0:lvl, 100.0*won/N, won?100*hull/won:0, wear/N, rounds/N);
    }
  }
}
