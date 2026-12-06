// A player who hunts swarms all campaign on autopilot; prints its level and experience by
// cycle over 30 seeds. Arguments: MAX_SWARMS UPGRADE CREDITS_A_CYCLE RIFTS, e.g. "3 1 300 1"
// (fight packs of up to 3, Bulwark Mk II at cycle 25 and Mk III at 70, +300 credits a cycle,
// dive rifts within two jumps). docs/DESIGN.md, Milestone 7, has the results.
#include "sim/world.h"
#include "sim/skills.h"
#include "sim/battle.h"
#include "sim/endgame.h"
#include "sim/rift.h"
#include "sim/fitting.h"
#include <cstdio>
#include <queue>
#include <algorithm>
using namespace cr;
static int nextHop(World& w, int from, auto good){
  std::vector<int> prev(w.subnets.size(),-2); std::queue<int> q; q.push(from); prev[from]=-1;
  while(!q.empty()){ int s=q.front(); q.pop(); if(s!=from && good(s)){ int t=s; while(prev[t]!=from) t=prev[t]; return t;}
    for(int l: w.subnets[s].links) if(prev[l]==-2){prev[l]=s;q.push(l);} }
  return -1;
}
int main(int argc,char**argv){
  int maxSwarms = argc>1? atoi(argv[1]) : 3; int upg = argc>2? atoi(argv[2]):0; int income = argc>3? atoi(argv[3]):0; int rifts = argc>4? atoi(argv[4]):0; int dives=0, clears=0;
  const int marks[]={10,25,50,100,150,200};
  double lv[6]={},xp[6]={},src[6][kXpSources]={},kills[6]={},cr[6]={}; int n[6]={}, lvmin[6], lvmax[6]={};
  std::fill(lvmin,lvmin+6,99);
  int ended=0, lost=0;
  for(uint64_t seed=1;seed<=30;++seed){
    World w=generate(seed); int m=0; int pl=w.player;
    for(int c=1;c<=200;++c){
      Agent& me=w.me();
      me.credits += income;
      auto rig=[&](int t){ me.chassis=3; me.core=t; me.mounts={{Weapon::Icebreaker,t},{Weapon::FragPacket,t},{Weapon::LogicBomb,t},{Weapon::LogicBomb,t}}; me.modules={{ModuleKind::FirewallGen,t},{ModuleKind::AutoPatcher,t},{ModuleKind::PingRadar,t}}; refit(me); me.hull=me.maxHull; };
      if(upg && c==25) rig(2);
      if(upg && c==70) rig(3);
      if(w.pendingBattle>=0){
        Battle b=startBattle(w,w.pendingBattle);
        for(int r=0;r<150&&!b.over();++r){aiPlot(b,b.player);battleRound(b);}
        if(b.outcome==BattleOutcome::Lost) ++lost;
        finishBattle(w,b);

      }
      if(!me.travelling() && me.downTurns==0 && me.alive){
        const bool hurt = me.hull < me.maxHull*0.6f;
        if(me.docked>=0){
          patch(w,pl);
          if(me.fragments>0 && w.servers[me.docked].kind==ServerKind::RnD) deliverFragments(w,pl);
        }
        if(hurt || (me.docked>=0 && patchCost(me)>0)){
          int dockAt=-1; for(size_t i=0;i<w.servers.size();++i){auto&s=w.servers[i]; if(s.subnet==me.subnet && !w.subnets[s.subnet].quarantined && s.kind!=ServerKind::Darknet) {dockAt=int(i);break;}}
          if(dockAt>=0 && me.docked!=dockAt) orderDock(w,pl,dockAt), patch(w,pl);
          else if(dockAt<0){ int h=nextHop(w,me.subnet,[&](int s){ if(w.subnets[s].quarantined) return false; for(auto&v:w.servers) if(v.subnet==s) return true; return false;}); if(h>=0) orderJump(w,pl,h);}
        }
        if(rifts && !me.travelling() && me.hull>=me.maxHull*0.8f && w.pendingBattle<0){
          if(riftIn(w,me.subnet)>=0 && canDive(w)){ if(me.docked>=0) orderUndock(w,pl); RiftRun r=startRift(w); for(int i=0;i<60*400&&!r.over();++i) riftStep(r,riftAutopilot(r)); int before=me.riftsCleared; finishRift(w,r); ++dives; clears+=me.riftsCleared>before; }
          else { int h=nextHop(w,me.subnet,[&](int s){return riftIn(w,s)>=0;}); if(h>=0 && jumpTurns(w,me.subnet,h,&me)<=2){ orderJump(w,pl,h); } }
        }
        if(!me.travelling() && me.hull>=me.maxHull*0.6f){
          int here=w.countIn(me.subnet,AgentKind::Purger);
          if(here==0 || here>maxSwarms){
            int h=nextHop(w,me.subnet,[&](int s){int p=w.countIn(s,AgentKind::Purger); return p>0&&p<=maxSwarms && !w.subnets[s].deep;});
            if(h>=0) orderJump(w,pl,h);
          } else if(me.docked>=0) orderUndock(w,pl);
        }
      }
      endTurn(w);
      if(w.ending!=Ending::None) ++ended;
      if(m<6&&c==marks[m]){ Agent&a=w.me(); int L=level(a); lv[m]+=L; xp[m]+=a.xp; lvmin[m]=std::min(lvmin[m],L); lvmax[m]=std::max(lvmax[m],L); kills[m]+=a.kills; cr[m]+=a.credits; ++n[m];
        for(int s=0;s<kXpSources;++s) src[m][s]+=a.xpFrom[s]; ++m;}
      if(w.ending!=Ending::None) break;
    }
  }
  for(int m=0;m<6;++m){ if(!n[m]) continue;
    printf("cycle %3d (n%2d): level %.1f [%d..%d] xp %.0f kills %.0f credits %.0f | ",marks[m],n[m],lv[m]/n[m],lvmin[m],lvmax[m],xp[m]/n[m],kills[m]/n[m],cr[m]/n[m]);
    for(int s=0;s<kXpSources;++s) printf("%s %.0f ",xpSourceName(XpSource(s)),src[m][s]/n[m]); printf("\n"); }
  printf("battles lost %d, wars ended %d, dives %d clears %d\n",lost,ended,dives,clears);
}
