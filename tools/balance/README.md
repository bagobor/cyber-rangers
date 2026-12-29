# Balance probes

Small programs that play the sim without a screen and print numbers to compare with
docs/DESIGN.md. Build the sim first (`ninja -C build/sim`), then one probe:

```bash
c++ -std=c++20 -O2 -Isrc -Ibuild/sim/_deps/glm-src tools/balance/levelling.cpp build/sim/libcrsim.a -o build/levelling
```

```bash
./build/levelling 3 1 300 1
```

- `levelling.cpp`: how fast an active player levels over a campaign (Milestone 7).
- `skills_vs_prime.cpp CYCLE`: Warden Prime against four rigs with skill mixes (Milestones 6, 7).
  Rerun it after any change to enemy movement.
- `black_hat_fight.cpp [SEEDS] [CYCLE]`: five rigs against Vex Corrin with his bodyguards, and
  against 1 to 4 black-hats ("Vex Corrin"). Rerun it after any change to enemy movement.
- `skills_small_fight.cpp SWARMS [TIER]`: what each combat skill does in a small fight.
- `ai_rangers.cpp SKILLS`: the war without the player, AI Ranger skills on (1) or wiped (0).
- `income.cpp [SEEDS] [HOLD] [CREDITS]`: what trade, deliveries and smuggling pay a cycle from each hub
  ("Trade and big holds"). Rerun it after any change to markets, holds or contract pay.
- `smuggling.cpp [SEEDS] [CREDITS] [BY_HAND]`: flies each posted delivery and smuggling run and counts
  scans, fines and cycles ("Smuggling pay"). Rerun it after any change to scans, daemons or contract pay.
- `sortie_pay.cpp [SEEDS]`: what a sortie pays a new pilot's rig on autopilot, by place and grade, with
  crashes, time and the foundry ("Sorties"). Rerun it after any change to sorties, rifts or salvage prices.
- `network_size.cpp`: the war without the player on the test default and each campaign size.
- `strain_fight.cpp RIG SWARMS MARK CYCLE [SEEDS] [STRAIN K]`: one rig against a pack, a strain
  forced on part of it (the long-range Purgers; `DODGE=0` ignores the shells' marks, `DODGE=0.4`
  steers clear of them in that share of rounds).
- `strain_grid.sh STRAIN_FIGHT [SEEDS]`: runs the built `strain_fight` for every strain against
  the matching rigs, six at a time ("Broods and Cruisers").
- `rift_ladder.cpp [SEEDS]`: autopilot clears by rift grade for five rigs, start to a maxed Leviathan ("the steep top grades"; `WHY=1` shows how the top runs end).
