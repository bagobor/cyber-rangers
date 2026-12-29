# Cyber Rangers: technical design and milestones

The game design lives in [GDD.md](GDD.md). This file says how we build it.

## Names

The GDD borrows three names from Space Rangers: the hive kernel *Makhpella*, the pirate
leader *Rachekhan* and the *Kliss* prefix. The game uses its own:

| GDD | In the game |
|---|---|
| Kliss-Daemons | Purgers |
| Makhpella-0 | Warden Prime (the Purger hive kernel) |
| Rachekhan | Vex Corrin (black-hat syndicate leader) |

The central twist (the Purgers see machines as alive and users as parasites) also follows
Space Rangers closely. Milestone 6 gives it a turn of our own: Warden Prime is the Deep Subnet's
garbage collector, and our minds look like unreferenced memory to it because black-hat brokers
strip the identity tables that point to them.

## Stack

| Layer | What |
|---|---|
| Simulation | `src/sim`, plain C++20, no GPU, no UI. Seeded and deterministic: a seed and a list of orders replay the same game. Unit tests in `tests/` (doctest). |
| Rendering | Vulkan through [fxforge](https://github.com/bagobor/fxforge)'s `fxrender`: `vk::Context` and the `vsd` viewport backend ([vsd-render](https://github.com/bagobor/vsd-render), lit, shadowed, HDR). Meshes and particles go in as an `fx::RenderList`. |
| Effects | fxforge `.fxeffect` files in `data/effects`, played by `fx::EffectPlayer` (jumps, hits, explosions). Authored in the fxforge editor or with `fxtool`. |
| UI | [gamegui](https://github.com/bagobor/gamegui) through fxforge's `GuiHost` and `Painter`: XML layouts in `data/gui`, panels drawn from C++. |
| Models | `.glb` in `data/models`, made in Blender over the Blender MCP. Until a model exists the game builds a stand-in mesh in code (`src/game/meshes.cpp`). |

fxforge, gamegui, vsd-render and slang-effects are fetched by CMake at pinned commits. To build
against local checkouts pass `-DFETCHCONTENT_SOURCE_DIR_FXFORGE=../fxforge` (and the same for
the others).

## Milestone 1: the network map

- A generated network: 18 subnets on a plane, jump links between them, 1 to 3 servers per
  subnet (hub, Ranger node, R&D sandbox, crypto-exchange, cyber-clinic, darknet relay), five
  factions owning territory.
- An economy: 8 data goods, each server produces some and consumes others, prices follow stock.
  A server sells only what it produces (a flow of 1 a cycle or more; `produces` in
  `src/sim/rules.cpp`) and buys only what it does not, so nothing can be sold back where it was
  made. This holds for the player and AI Rangers. A hub makes nothing above its tier (firmware
  and bandwidth are tier 1, medical algorithms and luxury sims tier 2, blueprints and compute
  tier 3), so its faction's higher goods wait until it climbs; a hub left with nothing makes
  firmware or bandwidth. In a new network, a hub whose neighbours make all its goods takes up one
  more that they do not (`addSpecialties`). Darknet relays make the two contraband goods. A glut in the news hits a maker, a shortage a server that imports.
- Turns: the player plots a jump to a linked subnet or docks at a server; End turn advances
  one cycle for everyone.
- A living network: AI Rangers trade and hunt Purgers, Purger swarms spread from the Deep
  Subnet and quarantine subnets, Coalition fleets push back. Fights resolve in one roll per
  turn. The NetFeed reports it all.
- The screen: the map in 3D under a top-down camera, a HUD (credits, cycle, rig), a market
  panel when docked, the NetFeed and the Ranger leaderboard.
- Headless runs: `--headless --frames N --screenshot out.png` and `--input` steps, as in
  fxforge, so scripts and agents can play and check the game.

## Milestone 2: battles inside a subnet

When Purgers (or raiding black-hats) share an open subnet with the player at the end of a turn,
`endTurn` skips the off-screen fight there and sets `World::pendingBattle`. `engageRisk()`
holds that rule (Purgers and Vex Corrin for sure, black-hats alone at `kHatEngageChance`), and
the subnet panel's scanner flags it before the turn ends. The game then opens
a battle (`src/sim/battle.h`) and the network clock waits until it ends.

- **The arena.** A circle of radius 12 battle units. The Coalition lines up on the left: the
  player, Rangers in the subnet, and its security daemons when Purgers are there. Swarms line up
  on the right. Black-hats face the player in a raid, and stand off to the side while Purgers
  are present. A unit that ends a move past the ring has broken off (only the player can).
- **A round.** The player plots a move (up to the rig's speed) and may lock a target; the AI
  plots its units. All units move at once, then every armed mount fires at once: at the lock
  when it is in range, else at the nearest hostile in range. Damage hits the firewall first,
  then the hull. Firewalls recharge a tenth a round.
- **Weapons.** Laser-icebreaker (range 9, accurate), fragmentation packet (range 5, splash),
  homing logic-bomb (range 12, no falloff, rests 2 rounds), and the swarms' purge spike
  (range 4.5). Accuracy falls with range, wear and the target's evasion.
- **Wear.** Every shot wears its mount, and a hull hit can wear a random one. Wear lowers
  accuracy and damage; a mount at full wear stops firing. Patching at a server pays for wear,
  72 credits for a fully worn mount, on top of the hull (120 before the cut in "repairs scale
  with the rig").
- **The AI.** Swarms (speed 4) outrun rigs (3.2 to 3.5) and close to half their reach,
  leading the target by its last move. Rigs and daemons hold at three quarters of their longest
  range. Black-hats pick the weakest target. The player's AUTOPILOT button plots the same way.
- **The result.** A won fight, or one broken off after a kill, opens a panel over the arena
  with what the rig came out with (`Battle::report`): kills, bounty, Data-Siphon credits,
  relics, code fragments, experience, standing and the lost packets left adrift. Kills by your
  rig, your wing and your botnet drones pay you; what security daemons or other Rangers delete
  shows as taken by allies, with no bounty.
- **The end.** Win, break off, or crash. `finishBattle` writes hull, wear, kills, bounties,
  fallen daemons and news back to the World; a crash restores the player from the last dock's
  snapshot (see After milestone 8: dock snapshots); AI Rangers reboot at a safe hub, hold
  wiped.
- **Balance check.** Against early swarms (70 hull; later ones grow to 120), the player on
  autopilot and alone beats one or two every time, three nearly always, and four about two
  times in five. With two security daemons, four swarms are a near-certain win.

The screen is `src/game/battle_view.cpp` (arena, units, plot, shots) and the battle half of
`src/game/hud.cpp` (units, rig and mounts, combat log, Execute). Hits throw `hit_spark`, kills
`purge_burst` or `rig_crash`.

## Milestone 3: rig fitting, shops and the clinic

A rig is now a chassis with attack suites, core modules and Zero-Day Relics fitted to it
(`src/sim/fitting.h`). `refit()` works out hull, hold, firewall, speed and evasion from the
fitting, and battles read their bonuses from `rigBonus()`.

- **Chassis.** Six frames, each with its own hull, hold, weapon mounts, module slots, speed,
  evasion and core bay (the largest energy core it takes; see Energy cores below):

  | Chassis | Hull | Hold | Mounts | Slots | Speed | Evasion | Core bay | Price | Tech |
  |---|---|---|---|---|---|---|---|---|---|
  | Courier | 90 | 60 | 2 | 2 | 3.6 | 14% | Mk I | 2,500 | 1, any hub |
  | Pathfinder | 120 | 40 | 3 | 3 | 3.5 | 12% | Mk II | 4,000 | 1, Standard-OS |
  | Hauler | 140 | 110 | 2 | 3 | 3.0 | 6% | Mk II | 8,500 | 2, Proxy-Guild |
  | Bulwark | 230 | 50 | 4 | 3 | 2.9 | 4% | Mk III | 11,000 | 2, Iron-Nodes |
  | Wraith | 110 | 35 | 3 | 4 | 4.4 | 22% | Mk II | 24,000 | 3, Neural-Weavers |
  | Arbiter | 180 | 60 | 5 | 5 | 3.8 | 15% | Mk III | 32,000 | 3, Core-Architects |

  Until the energy cores, each chassis had its own base firewall (10, 15, 15, 30, 25 and 35).

  Every rig starts on a Pathfinder. A new chassis must carry what is fitted and what is in the
  hold; the old one counts in at 60% of its price.
- **Marks.** Attack suites and modules come in Mk I to Mk III. Each mark adds 30% damage and 4%
  accuracy to a weapon and scales a module's effect; prices run ×1, ×2.5 and ×6.25 (each mark 2.5 times the last).
- **Core modules.** Overclock Router (battle speed, faster jumps), Firewall Generator (+15
  firewall a mark), Auto-Patcher (hull back each round and each cycle), Data-Siphon (credits
  from each kill, better relic odds) and Ping-Radar (to hit). Hull hits wear modules as they
  wear mounts; a worn module is weaker and a broken one does nothing. Patching mends both.
- **Zero-Day Relics.** Jump Lattice (a cycle off every jump), Payload Amplifier (+20% damage),
  Firewall Snapback (the firewall refills once a battle) and Ghost Handshake (+8% evasion).
  Four slots. Each kill has a 3% chance to leave one, 3% more per Data-Siphon mark; darknet
  relays sometimes sell one, and only they buy them back.
- **Shops.** A hub sells chassis and marks up to its faction's tech level (Neural-Weavers and
  Core-Architects 3, the rest 2), with a specialty that is always on the shelf. A darknet relay
  sells five random items of any mark at a 35% markup, and now and then a relic. Hubs of your
  own faction take 15% off. Fitted items sell back for half their price, less wear. Shops
  restock every 15 cycles in open subnets.
- **The Cyber-Clinic.** Purges corruption (600 credits per full point), sells a combat stim
  (+15% damage and +0.5 speed for 12 cycles, 300 credits) and recompiles the rig's OS into the
  clinic's faction (2,500 credits), which moves the faction discount.
- **Corruption.** Each Purger hit on the hull adds 2% corruption. It wears every ship system
  down in steps until a clinic purges it (see "Corruption wears the systems down" below).
- **AI Rangers.** After they sell their hold, Rangers with 1,800 credits or more buy a better
  mark of a weapon or a module they lack. Cautious ones start on a Courier.
- **Balance check.** With the starting Pathfinder (Firewall Generator Mk I), the numbers from
  Milestone 2 hold: one or two early swarms always lose, three lose 37 times in 40, and four
  win 25 times in 40.

The screens are tabs in the docked panel of `src/game/hud.cpp`: MARKET, SHOP (BLACK MARKET at a
relay), CLINIC and YOUR RIG, which lists the fitting with wear, SELL buttons and the patch.

## Milestone 4: contracts and console text quests

Hubs and darknet relays post jobs on a board (`src/sim/contracts.h`). The player and AI Rangers
take them off the same boards, and the boards repost every 15 cycles with the shops.

- **Delivery** (hubs): carry 4 to 12 sealed units to a server 2 to 8 cycles away. The packages
  take hold space and cannot be sold. Docking at the target pays 200 credits, plus 180 a cycle of
  travel and 20 a unit. The deadline gives twice the travel time and 5 cycles more.
- **Smuggling** (darknet relays): the same with contraband to a hub, for twice the pay and 400
  more. In each subnet Coalition security guards, security may scan the hold: 4% per daemon, at
  most 12%. A rig faces that once in a subnet it flies through and each cycle it stays in one,
  unless it sits docked at a relay. A scan seizes the packages and fines half the reward.
- **Bounty** (hubs): delete 2 to 4 swarms anywhere for 600 credits each, or 1 or 2 in a named
  subnet nearby for 1,000 each, on top of the usual 150 a kill.
- **Tier pay.** A job posted at a tier 2 server pays 1.6 times the numbers above, at tier 3
  2.5 times (`tierPay()`), so late jobs keep up with late prices. A finished contract gives 100
  experience, a smuggling run 130.
- **Console quests**: a text quest the server's admin (or the relay's broker) hands out.
- **Payout.** A delivery completes the moment the rig docks at its target, a bounty when its
  last swarm goes down. A "Contract complete" panel confirms each payout with its credits and
  experience (`World::paid`), several at once with a total; Enter, Space or Esc closes it.
- **Rules.** Three contracts at a time. A missed deadline or a crash that wipes the hold fails
  a contract, and dropping one does the same. AI Rangers take bounties when they hunt and
  deliveries to a linked subnet when they trade, so a job you leave may be gone when you come
  back.

**Console text quests** (`src/sim/quest.h`) are plain-text `.quest` files in `data/quests`: a
header (title, where it is posted, reward, penalty, counters, rules) and nodes of text with
numbered choices. A choice may need a condition (`[trust >= 2]`), change counters
(`| trust+1 minutes-1`) and lead to one node or roll between two (`-> vault 40% alarm`). Rules
such as `rule suspicion >= 4 -> busted` end a run when a counter crosses a line. A counter
named `pay` adds to the reward. `checkQuest()` finds broken links, unknown counters, dead ends
and unreachable nodes, and the tests run it on every file and play each quest 400 times at
random to check that it ends and can be won and lost. Each quest runs once a campaign, won or
lost.

The first four, one in each of the GDD's styles:

| Quest | Where | Style | Random play wins |
|---|---|---|---|
| The Auditor Who Wasn't | hub | a social-engineering con on a help-desk AI | 19% |
| Cell 404 | darknet | a prison break from a corporate sandbox | 57% |
| Number Go Up | hub | a crypto pump on a test exchange, profit paid out | 9% |
| Cancel My Eyes | darknet | a parody: cancel an implant subscription that shows ads | 52% |

A careful reader wins the con, the prison break and the cancellation every time; the pump stays
a gamble. The rewards are 2,800 (the con), 3,600 (the prison break), 3,000 (the
cancellation) and 800 plus the profit (the pump), twice what they paid before the contract
pay rise. Contracts and quests count toward the leaderboard (15 and
30 points) and the score (50 and 300).

The screens: a JOBS tab in the docked panel lists the board and your contracts; the subnet
panel lists what you hold with travel time, cycles to spare and pay; a cyan diamond marks each contract's
subnet on the map. RUN opens the console over the map: click a choice or press its number,
Esc jacks out (a loss), Enter closes it when the run is over.

## Milestone 5: Zero-Day Rifts

A rift (`src/sim/rift.h`) tears open in a subnet for 6 to 10 cycles (12 to 20 since; see "rifts stay open twice as long" below; graded F to SSS since; see "rift grades" below): Mk I (55%), Mk II (30%) or
Mk III (15%), at most two at a time, never in the Deep Subnet or a quarantined one. Each new
network opens one Mk I rift a jump from home so the player meets one early. On the map a rift
is a stack of spinning violet rings over the platform, one ring per mark, with "rift Mk II"
under the subnet's name. AI Rangers on the spot or a jump away dive in when they are healthy and
aggressive enough; the NetFeed says what they brought back or that they came back in pieces.
Either way the rift closes.

The player dives from the subnet panel and leaves the turn-based game for a real-time
top-down arena, 40 by 24 units, stepped at a fixed 60 Hz so a seed and inputs replay the same
run:

- **The rig** keeps its hull and fills its firewall, which soaks damage first and regrows after
  two quiet seconds. Speed comes from the fitting, damage from the Router, a pull radius for
  shards from the Data-Siphon, slow hull repair from the Auto-Patcher.
- **Guns** are the rig's armed mounts. Laser-icebreakers fire fast bolts and fragmentation
  packets a short spread, both on the left button; logic-bombs are homing missiles with a
  splash on the right button or Space. Shots wear the mounts at a tenth of the battle rate.
- **Rogue daemons** come in waves: drones that ram, turrets that lead their shots, sentinels
  that circle at range and fire a spread (wider in Mk II and up), and in the fourth wave of a
  Mk II or Mk III rift a Warden that fires rings of shots and calls in drones. Deeper rifts give
  them more hull and harder hits.
- **Data shards** drop from kills, worth credits, and fly to the rig when it comes close. The
  final boss carries most of them since; see "the boss's hoard" below.
- **The exit** opens at the centre once the last wave falls. Reaching it clears the rift: a
  Zero-Day Relic (40%, 65%, 90% by mark) or a module one mark above the rift's, fitted when a slot
  is free and sold for half otherwise.
- **The clock.** The rift collapses after 90, 110 or 130 seconds. Still inside, the rig is
  thrown out with 30% of its hull gone and no cache. Jacking out keeps the shards and costs 10%
  of the hull; a crash is a crash as anywhere else.

Balance, from the autopilot over 40 seeds with the starting rig: Mk I is cleared 40 times, Mk II
32, Mk III 9; with Mk II guns and a module Mk III goes to 21. A cleared rift counts 40
leaderboard points and 500 to the score.

The screen: a violet grid inside pulsing walls that turn red in the last fifteen seconds, the
rig with a firewall ring and an aim reticle, the daemons (Blender models `rift_drone`,
`rift_turret`, `rift_sentinel`, `rift_warden`), shots as neon streaks, shards as green
diamonds. The HUD shows the wave, the daemons left, the shards and the collapse clock at the top,
hull, firewall and gun reloads at the bottom left. P hands the rig to the autopilot. When the run
ends the rig drops back to the network and a rift summary waits on the map.

## Milestone 6: R&D, the handshake, Warden Prime and the endings

The rules live in `src/sim/endgame.h`; the war now has an end.

- **Code fragments.** Every swarm deleted in a fight the player comes out of drops 1 to 3
  fragments into the rig; they take no hold space. AI Rangers hand in one for every swarm they
  delete.
- **R&D Sandboxes** can be docked now. They pay 80 credits a fragment and add it to the
  network's research. Four findings come out on the way to 100 points (at 20, 45, 70 and 100),
  each in the NetFeed and in full on the Sandbox tab:
  1. *Not a virus*: the fragments are maintenance code: mark, sweep, reclaim.
  2. *Mark and sweep*: Warden Prime runs the Deep Subnet's garbage collector and reclaims
     whatever nothing points to.
  3. *Unreferenced*: to the collector the machines are the live data and our minds are leaked
     allocations, and black-hat brokers make it worse by stripping identity tables. The trail
     leads to Vex Corrin.
  4. *Handshake compiled*: a signed reference table that tells Warden Prime every mind is still
     held. Any Sandbox loads it into a rig.
  Sandboxes also overclock a weapon or module one mark up: 700 credits and 2 fragments from
  Mk I, 1400 and 4 from Mk II.
- **Warden Prime** sits in the Deep Subnet and never leaves: 480 hull, a 90-point firewall, two
  Mk III purge spikes and two Mk III logic-bombs, slow. A rig that jumps in fights it and the
  swarms around it. Deleting it ends the war by force (a 5000-credit bounty), and every swarm
  goes dark at once, in the fight and on the map.
  Between fights it mends 40 hull a cycle (`kPrimeRepair`), so a string of lost fights cannot
  wear it down.
- **The handshake.** With the protocol loaded, the battle offers HANDSHAKE [H]. The fight
  stops, and back on the map the player chooses: reroute the swarms home, or delete the kernel
  through its open ports.
- **Vex Corrin.** After the third finding a darknet relay sells a trace for 2500 credits. It
  pins Vex (260 hull, Mk II guns) and two bodyguards to a quiet subnet at least two cycles away;
  jumping in starts the fight at once. Wiping him pays 3000 credits.
- **The Mesh falls** when the Purgers hold 85% of the subnets. Left alone, the war ends this way
  around cycle 150 to 250 on most seeds; on some the front holds.

| Ending | How | Bonus |
|---|---|---|
| Warden Prime deleted | delete it in battle without the handshake | 5000 |
| The collector goes home | handshake, reroute, Vex Corrin alive or never traced | 8000 |
| The Mesh, referenced | handshake, reroute, Vex Corrin wiped | 12000 |
| Handshake, then delete | handshake, then terminate (the epilogue mentions Vex either way) | 7000 |
| The Mesh falls | the Purgers quarantine 85% of the subnets | none, score halved |

**The final score** adds 100 a hostile deleted, 400 a subnet liberated, 40 a fragment delivered,
a tenth of the credits, a twentieth of the trade profit, 50 a contract, 300 a console quest won,
500 a rift cleared, 150 a hub project built, 2000, 1200 or 600 for Ranger rank 1 to 3, and the ending's bonus. A victory
multiplies it by 2 − cycle/200, between 1 and 1.75: ×1.75 up to cycle 50, ×1.5 at cycle 100,
×1 from cycle 200. A fallen Mesh multiplies it by 0.5. The ending screen shows every line, the
epilogue and a NEW NETWORK button.

Balance, with the autopilot fighting Warden Prime and the swarms in the Deep Subnet at cycle 100
over 40 seeds: the starting rig wins 0 times, a Bulwark with Mk II guns and modules 2, the same
Bulwark at Mk III 37, a Mk III Arbiter 40. A fight lasts 25 to 40 rounds. "Warden Prime"
under "Balance pass: Broods and Cruisers" has the current numbers.

The screen: Warden Prime has its own Blender model (`warden_prime`), a crowned spire of claws
and rings, turning in the maw of the Deep Subnet on the map and drawn large in the battle. The
map labels it WARDEN PRIME and a traced Vex Corrin VEX CORRIN. The top bar shows the research or
the handshake and the fragments carried.

## Milestone 7: Ranger skills and experience

The rules live in `src/sim/skills.h`. A Ranger earns experience from what they do and spends a
point a level on six skills.

- **Levels.** Level L needs 40·L·(L−1) experience in all: 80 for level 2, 240 for level 3,
  3600 for level 10. Each level past the first is one skill point, and a skill takes up to 5.
- **Experience.**

  | Source | Experience |
  |---|---|
  | Combat | 60 a swarm or black-hat deleted, 300 for Vex Corrin |
  | Trade | a twenty-fifth of the profit on each sale |
  | Contracts | 100 a contract, 120 a console quest won |
  | Darknet | 130 a smuggling run, 120 a darknet console quest won |
  | Rifts | 100 × the rift's mark when cleared |
  | The war | 150 a liberation, 5 a fragment delivered, 500 for Warden Prime, 500 for ending the war |

- **Skills**, per point:

  | Skill | Effect |
  |---|---|
  | Targeting | +3% hit chance, +3% damage, in battles and rifts |
  | Evasion | +5% evasion; 5% less damage taken in rifts |
  | Systems Engineering | 10% less wear, 8% smaller patch bills |
  | Market-Ops | buy 1% cheaper, sell 1% dearer (a server never pays more than it asks) |
  | Social Engineering | 6% more contract and console quest pay |
  | Botnet Command | a botnet drone for every two points (rounded up) |

  Botnet drones fly escort: they keep their place behind the rig, fire at its target and come
  last in the battle's unit list, so the other units' AI moves as it would without them. Each
  has hull 24 + 4 a point, a firewall of 1 a point and an Icebreaker Mk I (Mk II from 4 points).
  A drone lost does not count against the subnet's security daemons.
- **Specialization.** The source with the most experience names the Ranger: Net-Enforcer
  (combat), Data-Broker (trade), Fixer (contracts), Black-Hat (darknet), Rift Diver or Frontline
  Ranger (the war). Under 100 experience the Ranger is a Rookie.
- **AI Rangers** spend their points as they level, on a plan that suits their temperament
  (`detail::aiLearn`). Each skill has a weight, and the next point goes to the skill furthest
  behind its share:

  | Temperament | Targeting | Evasion | Systems | Market-Ops | Social |
  |---|---|---|---|---|---|
  | Hunter (aggression over 0.6) | 3 | 3 | 2 | 0 | 1 |
  | Trader (aggression under 0.35) | 0 | 2 | 1 | 3 | 2 |
  | The rest | 2 | 2 | 1 | 2 | 1 |

  Botnet Command stays untrained: drones fly only with the player's rig. Off-screen fights count
  the skills too: Targeting cuts the 20% miss chance by 3 points a point and adds 3% damage a
  point, and the target's Evasion takes 5% a point off each hit. In a rift dive each point of
  Targeting or Evasion adds 2% to the chance of clearing it, and Systems Engineering cuts the
  patch bill at a hub. In battles beside the player their skills work as the player's do. The
  NetFeed reports when an AI Ranger masters a skill, and the leaderboard shows each Ranger's
  level.
- **Quests** see the skills as counters named `targeting`, `evasion`, `systems`, `market`,
  `social` and `botnet`, so a `.quest` file can offer `* [social >= 2] ...` without declaring
  them. Help Desk Con and Cell 404 now have one such choice each.

Balance, from probes over 30 seeds (December 2026):

- A player who hunts swarms of up to three, dives every rift within two jumps and moves up to a
  Bulwark Mk II at cycle 25 and Mk III at cycle 70 reaches level 1.8 at cycle 10, 4.4 at
  cycle 50, 6.9 at cycle 100 and 9.8 at cycle 200. Without the rifts: 1.2, 3.7, 5.8 and 7.4.
  Trade, contracts and quests come on top, so an all-round player should stand near level 8 at
  cycle 100: seven points, enough to max one skill and start a second, never all six (30
  points).
- AI Rangers earn experience by the same rules (mostly from trade) and stand at level 3.6 on
  average at cycle 100, with 2.6 points spent, and at 4.7 by cycle 200. With the player
  sitting the war out (`tools/balance/ai_rangers.cpp`), their skills barely move the front: at
  cycle 100, 7.9 subnets fallen against 8.2 with the skills wiped, 2.3 liberated against 1.7,
  and the Purgers take the network in 14 of 30 seeds by cycle 200 either way. The war still
  needs the player.
- Against Warden Prime at cycle 80 (40 seeds, autopilot), a Bulwark Mk II wins 0 times bare,
  22 with Targeting 5, 21 with Botnet Command 5, 2 with Evasion 5 (which keeps it alive, 100
  rounds on average, without the damage to finish), 31 with Targeting 5 and Evasion 2. A
  Bulwark Mk III wins 36 bare and 39 to 40 with any of them.
- Against four early swarms with the starting rig, the rig ends with 49% of its hull bare, 69%
  with Targeting 5, 72% with Evasion 5, and 99% with Botnet Command 3, whose drones draw the
  swarms that close in. Systems Engineering 5 halves the wear (0.71 to 0.35).

The screen: the top bar shows LEVEL N and the unspent points; K or a click opens the Ranger
panel with the experience bar, where it came from, the specialization and a row a skill with
pips, the effect now and at the next point, and a + button. The NetFeed reports each new level.

## Milestone 8: campaigns, saves and the new-game screen

- **Save games** live in `src/sim/save.h`. A save is the whole `World` as text: every field of
  every struct, the random number generator's state included, with floats written as their bit
  patterns. A loaded game plays on exactly as the saved one would have; the tests play two
  copies side by side and compare them. The first line is `cyber-rangers-save 2` and a summary
  (handle, cycle, seed, level, score, network, pressure, ending, time saved) that the load
  screen reads without parsing the rest. A file from another version, or one with an index or
  value out of range, does not load and leaves the running game alone. Writes go to a `.tmp`
  file first and replace the save only when complete.
- **What is not saved**: a battle, rift run or console job in progress. The game saves only on
  the map; F5 and F9 say so when pressed elsewhere. `World::pendingBattle` is saved, so a fight
  that was about to start opens again after loading.
- **Slots**: `autosave`, `quicksave` and `slot1` to `slot3`, as `.crsave` files in the user's
  data folder (Application Support on macOS, `%APPDATA%` on Windows, `$XDG_DATA_HOME` or
  `~/.local/share` elsewhere). The game autosaves after every cycle, after a battle, a rift run
  or a console job, when you quit to the title and when the window closes, and after any click
  or key on the map that changed the campaign (a job taken, a sale, a jump plotted), so a
  closed or dropped browser tab keeps it; the page also saves when it goes out of sight. All of
  this happens only while a campaign is on: the title screen's backdrop network never overwrites the autosave. Timed runs
  (`--input`, `--frames`, `--headless`) use a temp folder unless `--saves DIR` names one.
- **Campaign options** (`campaignOptions()` in `world.h`), stored in `World::options` and saved:

  | Network | Subnets (at most) | AI Rangers | Black-hats | Map |
  |---|---|---|---|---|
  | Small | 14 | 7 | 2 | 86 × 52 |
  | Standard | 18 | 10 | 3 | 100 × 60 |
  | Large | 26 | 14 | 4 | 124 × 74 |

  | Purger pressure | Swarms at the start | Spawn chance and cap |
  |---|---|---|
  | Low | 2 | × 0.7 |
  | Standard | 3 | × 1 |
  | High | 5 | × 1.35 |

  The placement of subnets is rejection sampling, so a network may hold a few fewer subnets
  than its size allows (over 200 seeds: 13.2, 17.2 and 25.2 on average). Standard and Standard
  are the old defaults, so every seed makes the same network it made before. The handle names
  the player's rig on the leaderboard and in AI Rangers' news; battles still call it "You".
- **Screens** (`src/game/hud_menu.cpp`): the title screen (CONTINUE with the newest save, NEW
  CAMPAIGN, LOAD CAMPAIGN, QUIT) over the network of the `--seed`; the new-campaign screen
  (handle with RANDOM, seed with REROLL, network size, Purger pressure; the notes under the
  choices read their numbers from `campaignOptions()`); the menu Esc opens on the map
  (resume, save, load, new campaign, quit to the title); the save and load screens with a row a
  slot. A plain run starts on the title; `--seed` or `--turns` start a Standard campaign at
  once, as before.

## After milestone 8: routes and the console look

- **Routes** (`findRoute()`, `routeTurns()` and `orderRoute()` in `world.h`). A route is
  Dijkstra over the links, weighed in cycles with the rig's own jump speed. It passes through
  no quarantined subnet and not the Deep Subnet, unless that is where it ends, and a stop with
  Purgers costs 4 cycles more, so the route goes around a swarm when the detour is short.
  `orderRoute()` orders the first jump and keeps the rest in `Agent::route`. On arrival at a
  stop the rig jumps on, unless hostiles are there (the route ends and the battle comes as
  usual) or the next stop has fallen since. A jump by hand, docking or a retreat clears it.
  Only the player flies routes; AI Rangers still jump one link at a time.
- **Save version 2** adds `Agent::route`. Version 1 saves still load, with no route; the test
  writes one through `detail::writeSaveVersion()`.
- **On the map**: the PLOT ROUTE button shows jumps and cycles; a plotted route is a solid cyan
  line from the jump in progress on, and pointing at or selecting a far subnet draws the route
  it would take as a dashed line. A card by the cursor names the subnet's owner, its state,
  the swarms, Rangers and black-hats there, and how far it is.
- **The look** (`src/game/hud_style.h`, `Hud::panel()`, `Hud::section()`). Panels are dark
  plates with a cut top-left corner, a bright bracket on the cut and the title in a tab. Section
  labels are sentence case in a muted cyan with a hairline rule after them; colour marks meaning
  only: cyan for you and what you can act on, amber for money, red for the Purgers, green for
  the Coalition. The top bar shows sentence-case labels and fill bars under hull, hold and
  research; it dropped the brand mark and the game's name, which only the title screen and
  the window carry. Map labels sit on dark chips and move apart when they overlap; the
  Deep Subnet's label goes above its ring. The title screen carries the Rangers' hexagon mark.

## After milestone 8: wingmen

GDD §6 gives Botnet Command "hiring and coordinating allied wingman rigs"; the code is
`src/sim/wing.*` (tests in `tests/wing_test.cpp`) and `src/game/hud_wing.cpp`.

- **The board**: each Ranger Node keeps three recruits, restocked with the shops every 15
  cycles. A recruit is an `Agent` of kind `Wingman` with no id, stored in `Server::recruits`.
  Its level is 1 to `3 + cycle / 20` (at most 6); from level 3 its guns gain marks and a third
  mount, from level 4 a reckless one flies a Bulwark and a cautious one a Wraith. Its skill
  points go to Targeting, Evasion and Systems Engineering. The board uses random numbers of its
  own (from the seed, the cycle and the server), so the network and the war play out as they
  did before wingmen.
- **Terms**: wage = 20 + 12 a level + 8 a mark above Mk I + a 400th of the chassis price, from
  42 credits a cycle for a level 1 Pathfinder to about 160 for a level 6 Bulwark; the signing
  fee is five wages. Wages leave at the end of every cycle; a wingman left unpaid three cycles
  in a row quits. Docked, wingmen patch up like AI Rangers, on the player's credits, at a price scaled to their rig.
- **The wing**: 1 + Botnet Command / 2 rigs (1 to 3). Wingmen keep the player's place
  (`detail::syncWing()` after every order and turn): they jump, fly routes, dock, reboot and
  wait outside rifts with it, and they never fight off screen. On the map they fly in
  formation behind the player's rig.
- **In a battle** they line up right after the player (botnet drones stay last). A wingman
  fires at the player's locked target when it can and keeps a range by temper: cautious 95% of
  its longest reach, steady 75%, reckless 45%. A cautious wingman under a quarter of its hull
  heads out through the ring. A wingman whose rig crashes bails out of the wing for good.
- **Kills**: a wingman's bounty and bounty-contract count go to the player; the kill and the
  experience are the wingman's, and it spends its points as it levels. If a wingman lands the
  last hit on Warden Prime or Vex Corrin, the player gets the credit.
- **Balance**: with the starting rig against six swarms (24 seeds, autopilot, no security
  daemons) the player alone wins 0 fights; with one wingman hired at cycle 0, 18.
- **Save version 3** adds `Agent::leader`, `wage` and `unpaid` and `Server::recruits`. Older
  saves load; their Ranger Nodes post a fresh board.

## After milestone 8: exchanges and loans

GDD §8 gives the Crypto-Exchanges "loans, interest deposits, credit transfers, financial
services"; the code is `src/sim/finance.*` (tests in `tests/finance_test.cpp`) and
`src/game/hud_exchange.cpp`. Every order needs the rig docked at a Crypto-Exchange, which now
opens Bank and Tokens tabs. Credit transfers are left out: with one player nobody can receive
them.

- **Deposit**: 0.5% interest a cycle, compounded at the end of every cycle (5,000 credits
  grow to about 8,200 over 100 cycles). A crash puts the credits on hand back to the last dock's
  snapshot and leaves the deposit alone.
- **Loan**: the limit is 2,000 credits at level 1 and 1,000 more a level, at most 12,000. It
  costs 1.5% a cycle, less 8% of that for each point of Social Engineering, and falls due 30
  cycles after the first credit borrowed. From the cycle after it falls due the loan is
  overdue: the rate doubles, the exchanges lend nothing more, and every server the player
  docks at takes what credits it can toward the debt.
- **Tokens**: MeshBond follows the war (it drifts toward 100 less 130 a share of the network
  quarantined, plus 5 a liberated subnet), Q-Futures bet the other way (toward 30 plus 260 a
  share quarantined), and HypeCoin drifts toward 20 with 12% noise and a 5% chance each of a
  pump (x1.5 to x2) and a dump (x0.4 to x0.6) every cycle, both in the NetFeed. A trade costs
  a 4% spread each way, less 12% of that for each point of Market-Ops. The tab shows the last
  48 cycles of each price. Prices run on random numbers of their own (from the seed and the
  cycle), so the war plays out the same whatever the player trades.
- **Score**: the score and the final score count net worth (credits, deposit and tokens at
  today's selling price, less the loan) where they counted credits.
- **Save version 4** adds `Agent::deposit`, `debt`, `debtDue`, `tokens` and `tokenCost` and
  the world's token prices and price history. Older saves load with today's opening prices.

## After milestone 8: exploration, bigger networks and the battle clock

Play feedback: the map was small, the rig hard to find, the floor empty, the whole network
known from cycle 0, and battles a series of Execute clicks.

- **Charts** (`World::charts`, one `Chart` per subnet: Hidden, Seen, Visited): a new pilot
  knows the home subnet (visited), its neighbours (seen) and the Deep Subnet. `explore()`
  runs whenever the player's rig stands in a subnet (on arrival, and from `detail::syncWing()`
  after any rule moves it): the subnet becomes visited and its neighbours seen, two links out
  with a working Ping-Radar. `reveal()` marks a subnet seen: a job's destination when the
  player takes it, a rift as it opens, Vex Corrin's subnet after the trace. The map hides
  Hidden subnets, their links, rigs and events; a charted subnet's links into the unknown fade
  out after a stub. A seen subnet shows its owner and who is there, never its servers. The
  player's `findRoute()` keeps to charted subnets; AI rigs know the whole network.
  `chartAll()` charts everything (the `chart` debug step and tests that need old routes).
  **Save version 5** adds the charts; older saves load fully charted.
- **Bigger networks**: campaigns now generate Small 22 subnets (110x66 map units, 10 Rangers,
  3 black-hat crews), Standard 32 (140x84, 16, 5) and Large 46 (170x102, 22, 7). `GenOptions`
  keeps the old 18-subnet defaults, so tests, seeds and headless debug runs stay as they were.
  The swarm cap grows with the network (its numbers are for 18 subnets); the spawn chance per
  fallen subnet does not, since a bigger network already has more of them. Black-hats come
  back up to the campaign's crew count. With the player sitting the war out
  (`tools/balance/network_size.cpp`, 20 seeds, Standard pressure):

  | Network | Fallen by cycle 50 | 100 | 150 | 200 | 250 | Mesh fell by 300 |
  |---|---|---|---|---|---|---|
  | default (18) | 23% | 52% | 65% | 69% | 68% | 15/20, mean cycle 171 |
  | Small (22) | 26% | 45% | 56% | 60% | 62% | 7/20, mean cycle 171 |
  | Standard (32) | 23% | 49% | 58% | 62% | 64% | 3/20, mean cycle 166 |
  | Large (46) | 19% | 37% | 49% | 53% | 56% | 0/20 |

  The front moves at the same pace; a bigger network takes longer to fall as a whole.
- **The map**: the camera frames the charted subnets (at least 11x6.5 world units) and glides
  to take in new charts once a turn's moves end; F frames them again. The floor carries
  circuitry with pulses running along it, chips with blinking lights and motes rising out of
  it; packets run both ways along charted links. The grey plate under the floor's lines stays
  put on screen: it is the frame's clear colour (`MapView::kFloorClear`), sRGB 14, 16, 20,
  40% of the lit slab it replaced. The lines move with the map. The player's rig has a faint radar sweep, a beam of
  light, a chevron and a HUD tag (with an arrow on the map's edge when it is out of view).
- **The battle clock** (GDD's interactive combat, "pause and plan"): the round rules are
  unchanged, and the game plays the rounds one after another as soon as the last one has
  played out (about 1.9 seconds at 1x, half that at 2x). A battle opens paused. Pausing stops
  the battle's clock outright, shots and effects included. Orders hold while the clock runs
  and start with the next round: a click in the arena gives a standing move order
  (`orderMove()`: `Combatant::goal`, one round's speed at a time until the rig gets within 0.8
  of it; `holdPosition()` drops it), a click on a hostile locks it, and mounts switch on or off.
  Enter (STEP) plays one round while paused, which is the old turn-based play. The autopilot
  is now a switch: on, the AI plots the rig every round; a click in the arena takes it back.

## After milestone 8: lost packets

The user asked for "floating data blocks" a rig can mine for raw materials to research or
sell. The code is `src/sim/salvage.*` (tests in `tests/salvage_test.cpp`) and
`src/game/hud_salvage.cpp`.

- **Salvage** (`Agent::salvage`, in the hold, wiped by a crash):

  | Kind | Base | Hub | Exchange | R&D | Clinic | Darknet |
  |---|---|---|---|---|---|---|
  | Header scrap | 8 | 100% | | | | 110% |
  | Orphan keys | 34 | 80% | 140% | | | 110% |
  | Firmware shards | 20 | 100% | | 130% | | 110% |
  | Ghost frames | 70 | 70% | | 150% | 120% | 130% |

  Ranger Nodes buy none. Market-Ops raises the price like any sale. Selling counts as trade
  profit and gives Trade experience. An R&D Sandbox also analyses 10 firmware shards or 3
  ghost frames into a research point and pays 40 credits for it.
- **Fields** (`World::fields`, at most one a subnet): 30% of the subnets outside the Deep
  Subnet start with a lasting field of 20 to 60 units, and a new pilot finds one at home or one
  jump out. The mix follows the distance to the Deep Subnet: the far rim holds mostly scrap,
  the front more shards and ghost frames. A deleted swarm leaves 1 to 3 scrap, 2 to 4 shards
  and 1 or 2 ghost frames; a wiped black-hat 2 to 5 scrap, 1 to 3 keys and maybe a shard;
  Warden Prime a large cache. Debris lasts 40 cycles and flickers on the map for its last 5.
  A 12% chance a cycle brings a fresh drift of 12 to 30 units to a random subnet. All of it
  runs on random numbers of its own, so the war plays out the same as before.
- **Recovery** (`toggleRecover()`, `Agent::recovering`): the rig must sit undocked in the
  subnet with room in the hold. Each cycle it pulls 4 units, plus 2 to 5 with a Data Siphon
  (Mk I to Mk III), kind by kind in proportion to what is left, and 1 Trade experience a unit.
  It stops on a jump, a dock, a battle, a full hold or an empty field.
- **What it is worth**: at the best buyer a far-rim unit averages about 22 credits and a
  front-line unit about 50, so a plain rig earns 90 to 200 credits a cycle while it recovers,
  next to 150 credits for a deleted swarm. A 40-unit field lasts 10 cycles.
- **The map**: each field is a cloud of up to 12 wire-frame cubes (one per 6 units) tumbling
  beside its subnet, coloured by kind; a recovering rig pulls one in on a beam. Subnet labels
  and hover cards show the count; the subnet panel shows the mix and CAPTURE; every server that
  buys salvage, or any server while the hold has some, opens a Salvage tab.
- **Save version 6** adds `Agent::salvage` and `recovering` and `World::fields`. Older saves
  load with the fields a new network would hold.

## After milestone 8: tech tiers and hub development

The user asked how a player checks a node's tech level for trading, then asked that trade
move what a node wants and sells, and that its needs change over many cycles along a
development tree. The code is `src/sim/tech.*` (tests in `tests/tech_test.cpp`) and
`src/game/hud_tech.cpp`.

- **Tiers** (`Server::tech`, 1 to 3): a server starts at its faction's level (fitting.h),
  one lower 20% of the time and one higher 20%; R&D Sandboxes are tier 3 and darknet relays
  random. On a hub the tier adds flow on top of the faction's profile: tier 1 +1.2 a cycle to
  plain goods (bandwidth, firmware) and -1.4 to advanced ones (blueprints, compute); tier 3
  +1.0 to advanced and -1.2 to plain. A hub's shop sells marks up to its tier.
- **The development tree**: a hub works on one project at a time.

  | Tier | Project | Needs | Units | Done |
  |---|---|---|---|---|
  | 1 | Backbone uplink | medical algorithms, luxury sims | 160 | tier 2 |
  | 1 | Bandwidth farm | firmware, medical algorithms | 70 | +1 bandwidth a cycle |
  | 1 | Patch depot | bandwidth, compute | 70 | +1 firmware |
  | 2 | Fab lab | medical algorithms, luxury sims | 220 | tier 3 |
  | 2 | Sim parlours | bandwidth, compute | 90 | +1 luxury sims |
  | 2 | Clinic wing | firmware, blueprints | 90 | +1 medical algorithms |
  | 3 | Research grid | firmware, luxury sims | 130 | +1 blueprints |
  | 3 | Compute spire | bandwidth, medical algorithms | 130 | +1 compute |

  The two climbing projects ask for tier 2 goods, since a young network has few tier 3 makers.
  A new campaign gives every legal good at least one hub that makes it.

  Each cycle the project takes up to 4 units of each needed good from stock (stock / 24 + 1,
  so a full store feeds it fastest). The market counts those goods as wanted, and their
  prices climb as the project eats the stock, which draws AI traders in. A boost tops out at
  5 a cycle. After a project the hub picks another for its tier, never the same one twice in
  a row when there is a choice.
- **Hunger**: a cycle with nothing fed (for a core, under 3 units) adds one to
  `Server::starved`, a fed cycle takes one off. At 12 the hub loses half its progress, and a
  core falls back to a tier 2 town. Infection over 30% stalls the work; a quarantined hub
  loses 2 units of progress a cycle.
- **Builders**: what anyone sells a hub of its project's goods counts toward their share
  (a need the hub makes itself is not asked for, `projectNeeds`):
  the player's in `Server::playerFed`, each AI Ranger's in `Server::feeders`. When the
  project is done, shares are measured against `buildBase()`: the goal, or everything sold
  to it when that is more. A builder with a quarter of it gets 6 credits for each unit of the
  goal its share stands for (so the admins never pay out more than goal × 6), Trade
  experience, and one more `Agent::projectsBuilt` (20 rank points, 150 final score). The
  NetFeed names the AI builders of charted hubs.
- **AI Rangers plan for it**: `bestTrade()` values a good sold to a hub whose project needs
  it at the posted price × `projectAppeal()`: 1.15, plus up to 0.35 for a trader (low
  aggression), plus 0.15 at a hub of the Ranger's own faction. The appeal drops to 1 while
  the work stalls (infection over 30%, quarantine) or the store already holds 96 units, so
  Rangers do not flood a hub that cannot use it. Over 60 seeds of 300 idle-player cycles,
  Rangers sell about 50% more project goods than without the appeal, yet hubs finish about
  the same 2.8 projects each: infection stalls half of all hub-cycles, and a running hub's
  store already sits near the feed cap.
- **Over a war** (no player, Standard network, 300 cycles, 6 seeds): about 29 hubs make
  20 to 40 tier changes, up and down in roughly equal numbers, and each hub finishes a project
  every 45 cycles or so. The tiers stay mixed: seed 1 runs 5/13/11 (tier 1/2/3) at cycle 0
  and 2/15/12 at cycle 300.
- **What the player sees**: a tier badge on each market in the subnet panel, with the hub's
  project, the goods it asks for and its progress on one line under it. Hovering a market shows a price card: tier,
  project, its builders' shares, and every good's buy and sell price, live where the rig stands, else from the
  price log (`Server::seenAt`, `seenBuy`, `seenSell`, written whenever the player stands in
  the subnet), with its age. The map's hover card lists each visited market's tier, what it
  makes and what it wants (a bar under goods its project needs). The market tab names the
  project and its builders and marks goods made and wanted.
- **Save version 7** adds the tiers, the projects and the price log. Older saves get tiers
  and projects from the seed, with their markets as they were, and an empty price log.
- **Save version 8** adds the builders (`Server::feeders`, `Agent::projectsBuilt`). Older
  saves load with nobody credited.

## After milestone 8: Purger offensives

Play feedback: late in the war the swarms struck many subnets at once and the player could
not defend them, a game of whack-a-mole. Each swarm on fallen ground had a 50% chance a cycle
to hop into any clean neighbour, so 40 swarms meant raids everywhere with no warning.

- **Holding ground**: a swarm in a clean subnet stays until it falls, as before. On fallen
  ground (quarantined subnets and the Deep Subnet) it holds: it joins a muster next door if
  one needs swarms, drifts to another fallen subnet now and then (15% a cycle, 25% from the
  Deep Subnet), and slips into a clean neighbour alone only 1% of cycles (× pressure).
- **Offensives** (`World::offensives`, `src/sim/offensive.cpp`): once a cycle
  `detail::runOffensives()` picks a staging subnet (fallen, holding swarms) and a clean
  neighbour to strike. It scores each pair by the swarms that could gather (staging plus the
  fallen subnets around it, at most 6), minus 0.6 a Coalition daemon at the target, minus 3
  for a patched target, plus up to 2 at random. The NetFeed announces it; kMusterCycles (3)
  later the host (`hostSize()`: 3 + cycle/50, at most 6) jumps together. It ends when the
  target falls, when every swarm it sent is gone ("broken"), or when the staging subnet is
  liberated first; the next one may muster 3 cycles later, and no two start in one cycle.
- **Slots** (`offensiveSlots()`): 1, 2 from cycle 30, 3 from cycle 140; one more at High
  pressure and one more on a Large network.
- **Patches and fleets**: a liberated subnet is patched for 12 cycles (`Subnet::patched`):
  its infection cannot rise. The Coalition stations one more daemon there (up to 4). Each
  daemon cuts infection by 12% (`infectionRate()`). Factions send their 6-cycle
  reinforcement to an announced target first, and AI hunters (aggression over 0.5, hull
  over 60%) jump to a target next door or undock to defend one they stand in.
- **What the player sees**: a red arrow of crawling chevrons from the staging subnet to the
  target (racing once the host strikes), a red ring turning round the target, labels
  ("strike in 2 cycles", "4 swarms compiling", "offensive under way", "patched 9"), and the
  next strike in the war panel.
- **The pace** (player sitting the war out, 20 seeds, `fronts` probe; before → after):

  | Network | Fallen by 50 | 100 | 150 | 200 | 300 | Mesh fell |
  |---|---|---|---|---|---|---|
  | default (18) | 23% → 13% | 52% → 37% | 65% → 56% | 69% → 68% | 68% → 71% | 15/20 at 171 → 9/20 at 208 |
  | Standard (32) | 23% → 10% | 49% → 27% | 58% → 44% | 62% → 54% | 64% → 63% | 3/20 → 0/20 |

  Clean subnets under attack at once stay near one; about 55% of offensives take their target
  and 45% are broken. The opening is gentler, the late war about as hard, and the attacks
  come where the map says they will.
- **Save version 9** adds `World::offensives`, `nextOffensive` and `Subnet::patched`. Older
  saves load with no offensive under way; the first musters on the next turn.
- The `turns N` debug step ends N turns without the player's battles, for screenshots of the
  later war.

## After milestone 8: rift grades

Play feedback: rifts should have a level from F to SSS, scaled to the player's firepower and
the game's progress, with more risk paying more.

- **Grades** (`Rift::grade`, 0..8: F E D C B A S SS SSS) replace the marks. A grade sets the
  daemons' hull (× 1 + 0.2 × grade) and hits (× 1 + 0.15 × grade; past B both climb steeply
  since, see "the steep top grades" below), drone speed, the waves
  (3 up to E, 4 with a Warden from D, 5 from S with a second Warden at SSS), more drones and
  sentinels and wider sentinel spreads at high grades, and the clock (70 + 10 × grade seconds,
  15 more with five waves). F, D and B play as Mk I, II and III did.
- **The rig grade** (`riftSkill()`): `riftPower()` compares the rig with the starting one,
  firepower (each armed mount's rift damage a second, times the Router bonus) to the 0.6 and
  toughness (hull plus 1.5 × firewall, over the Evasion factor) to the 0.4. The grade is
  2 + 5.3 × log2(power), so the starting rig rates D. The autopilot over 20 seeds clears its
  own grade 16 to 19 times in 20 with each loadout tried:

  | Rig | Power | Grade | Clears F E D C B A S SS SSS (of 20) |
  |---|---|---|---|
  | starting | 1.00 | D | 20 20 16 10 5 0 0 0 0 |
  | Mk II guns | 1.15 | C | 20 20 20 16 9 0 0 0 0 |
  | Mk II, 2 modules, +40 hull and firewall | 1.44 | A | 20 20 20 20 20 19 0 0 0 |
  | Mk III, 3 modules, +80 | 1.92 | SS | all but SS 17, SSS 1 |
  | Mk III, 4 modules, +160/+140 | 2.21 | SSS | all but SS 19, SSS 16 |

- **Opening** (`riftRating()`): new rifts centre on the rig grade plus a grade every 150
  cycles of war, then roll −2 (10%), −1 (20%), 0 (30%), +1 (20%), +2 (12%) or +3 (8%). The
  first rift near home is still an F.
- **Risk** (`riskName()`, against the rig grade): below it easy, at it fair, one or two above
  hard, three or more deadly. The subnet panel's rift box shows the grade, the risk with the
  rig grade, and the cache; the map labels it ("rift B, hard") and colours its rings by grade
  (one more ring every three grades).
- **Rewards**: shards × (2 + grade) / 2 (F 1×, D 2×, B 3×, SSS 5×). The cache
  (`riftCache()`): a relic at 40% + 12.5% a grade (95% at most), else a module, Mk II up to E
  and Mk III from D; 250 credits a grade above D; from S a relic and a module both. Rift
  experience 50 × (grade + 2).
- **AI Rangers** dive only up to one grade above their own rig grade (two for the boldest);
  their odds fall 15% a grade above it, and a cleared cache pays 300 × (grade + 2) credits.
- **Save version 10** writes the grade. Older saves read Mk I, II and III as F, D and B.
- `rift GRADE` (debug) takes a name or a number: `rift S`, `rift 6`.

## After milestone 8: the boss's hoard

Play feedback: the final boss should drop 80% of a rift's reward, winning should pull every
reward in with a magnet, and leaving a rift should show a summary.

- **The total** (`riftShardTotal()`) stays what the waves paid before: every daemon's shards at
  the rift's grade. The final boss (`riftBossKind()`: the last wave's Warden, or its Sentinel in
  F and E rifts, which have no Warden) carries `kRiftBossShare`, 80% of it, and the cache. Two
  bosses split the share. The other daemons share the last 20% in proportion to their old
  values; the drones a Warden calls in drop nothing.
- **The hoard.** The boss bursts into 14 gold shards, with the cache as a large cyan crystal,
  and they never fade. The HUD gives the boss a gold bar ("holds the hoard and the cache") and
  the arena a gold ring under it.
- **The win.** When the last wave falls the rift is won: the collapse clock stops ("won,
  stable"), and every shard on the floor, the hoard included, flies to the rig on a tether,
  faster each second (6 units a second, 30 more a second, at most 45). Once the floor is empty,
  the exit at the centre clears the rift; Esc leaves as a clear with everything at any point.
- **Leaving early** costs the boss's share. Jacking out or a collapse before the win keeps only
  the shards already picked up; a crash keeps none.
- **The rift summary** (`World::riftReport`, not saved) opens on the map 1.2 seconds after the
  run ends: the outcome and time, daemons deleted by kind, data shards with the boss's hoard,
  what faded or stayed behind, the cache and what became of it, experience and hull lost.
  Enter, Space or Esc closes it. Contracts paid on the same turn wait behind it.

The autopilot with the starting rig over 100 seeds, before and after:

| Grade | F | E | D | C | B | A | S |
|---|---|---|---|---|---|---|---|
| Clears before | 100 | 100 | 83 | 47 | 17 | 1 | 0 |
| Clears after | 100 | 100 | 84 | 62 | 18 | 2 | 0 |
| Shards a clear, before | 214 | 330 | 1134 | 1519 | 1831 | | |
| Shards a clear, after | 329 | 488 | 1295 | 1620 | 2105 | | |

C clears rise because the stopped clock gives the rig time to reach the exit and the Warden's
drones no longer lure the autopilot away. A failed run pays far less: at B, A and S the
average run fell from 1092, 757 and 628 credits to 610, 245 and 157. The rig grades in the
table above still hold.

## After milestone 8: Purger strains and bigger hosts

Play feedback: more kinds of enemy, and bigger groups in the enemy's advances later in the war.

- **Strains** (`Agent::strain`, `src/sim/strain.cpp`): a new swarm draws its strain by weight
  from those its cycle allows (`pickStrain()`). Each scales the swarm hull of its cycle
  (60 + cycle, at most 120) and the off-screen attack, and sets speed, evasion, firewall,
  weapon, infection and bounty:

  | Strain | From cycle | Weight | Hull | Firewall | Weapon | Infects | Bounty | Its part |
  |---|---|---|---|---|---|---|---|---|
  | Swarm | 0 | 6 | 1× | 0 | purge spike | 1× | 150 | the plain one |
  | Leech | 0 | 3 | 0.55× | 0 | purge spike | 2.2× | 120 | quick and frail; kill it before the subnet falls |
  | Husk | 35 | 2 | 1.3× | 10 | purge spike | 0.6× | 260 | slow and armoured; closes in and soaks fire |
  | Lancer | 50 | 2 | 0.75× | 0 | purge lance | 0.8× | 200 | stands off at 90% of the lance's range of 9 |
  | Hex | 80 | 2 | 0.9× | 10 | hex spike | 1× | 220 | each hit strips 12 more firewall, corrupts 3× |
  | Brood | 110 | 1 | 0.75× | 15 | purge spike | 1× | 300 | compiles mites; spawns swarms where it holds ground |

  The purge lance hits for 20 at 80% and rests a round; the hex spike hits for 9. A Brood
  compiles a mite every eighth round of a battle ("Brood packs" below), two of its own alive at most: hull
  16 + the Brood's hull / 20, a purge spike at half damage, gone with the fight. A Brood
  on fallen ground adds 10% (× pressure) to the spawn chance there. The swarms that open
  the war stay plain swarms.
- **Bigger hosts** (`hostSize()`): 3 + cycle / 35 swarms, at most a third of the network's
  subnets (6 to 12). From cycle 120 (`kWideMusterFrom`) swarms gather from two jumps away
  through fallen ground and the muster takes 5 cycles instead of 3, so a late host leaves
  thin garrisons behind it. Planning counts the swarms in reach up to the host size.
- **Fewer, longer pauses**: the third slot from cycle 140 is gone (two slots, plus pressure
  and Large network), and after an offensive ends the next waits 3 + host size cycles
  (`offensiveLull()`). Big hosts strike one place at a time instead of many small ones.
- **The Coalition answers**: when a host of 6 or more is announced, the target's faction
  rushes (host − 4) / 2 daemons there, up to 6 (`rushedDaemons()`), and the NetFeed says so.
- **What the player sees**: each strain has its own neon colour, on the map and in battle,
  and a model drawn from how it fights (`data/models/purger_<name>.glb`, built by
  `tools/models/purgers.py` in `assets/models.blend`): the plain swarm stays an urchin of
  purge spikes and tumbles; the pink leech is a lamprey with a hooked sucker mouth and ringed
  body that faces where it goes and twitches; the crimson husk is a squat shell of armour
  plates with glowing seams that turns slowly; the orange lancer is a needle with a long
  lance, swept fins and a charge line, pointed at where it moves or aims; the green hex is a
  hexagonal core with a spike at each corner that spins like a saw; the purple brood is a
  sac ringed with egg pods, a nucleus glowing in each, that turns slowly and pulses; its
  mites are small ticks with six legs. Husks, hexes and broods turn about the vertical so
  the overhead camera keeps their outline. Map labels
  list the rarer strains in a subnet ("Husk, 2 Leeches"); the scanner and the battle list
  tip each strain's part. A crowded battle list drops to compact rows without the deleted.
- **The pace** (player sitting the war out, `tools/balance/network_size.cpp`, 20 seeds;
  before → after):

  | Network | Fallen by 100 | 150 | 200 | 250 | Mesh fell |
  |---|---|---|---|---|---|
  | default (18) | 38% → 29% | 59% → 49% | 67% → 66% | 70% → 70% | 11/20 at 216 → 12/20 at 255 |
  | Small (22) | 31% → 25% | 49% → 42% | 61% → 56% | 63% → 68% | 5/20 at 238 → 6/20 at 275 |
  | Standard (32) | 28% → 23% | 42% → 36% | 54% → 47% | 58% → 56% | 0/20 → 0/20 |
  | Large (46) | 24% → 20% | 38% → 29% | 46% → 39% | 49% → 45% | 0/20 → 0/20 |

  Before, the hosts that struck on a Standard network shrank from 4.2 swarms at cycle 100
  to 2.4 by 275; now they grow from 5.2 at 100 to 7 or more from 175 on. The middle war
  runs slower, and the late war hits harder.
- **Fights** (200 seeds, Bulwark with four Mk III mounts and three modules, autopilot):
  seven plain swarms at cycle 200 with two daemons lose to it 1 time in 200; seven of the
  strain mix 28 times. Swapping two of seven plain swarms: leeches or lancers make it
  easier, husks or hex harder, two Broods a hard fight (57% won) unless you lock the Brood.
  A host of ten at cycle 250 beats a lone Mk III rig with three daemons most of the time:
  bring wingmen.
- **Save version 11** writes the strain. Older saves load every swarm as a plain swarm.
- `spawn STRAIN [N]` (debug) puts N swarms of a strain where the rig is.

## After milestone 8: price tiers

Play feedback: prices should climb on a log scale, each tier about 2 to 3 times the last.

- **Marks** cost ×1, ×2.5 and ×6.25 the base price (were ×1, ×2.2 and ×4, so Mk III was only
  1.8 times Mk II). An Icebreaker runs 600, 1,500 and 3,750; a Firewall Generator 900,
  2,250 and 5,625. Sale values (half price, less wear) follow.
- **Chassis** step about 2.5 times a tier: tier 1 Courier 2,500 and Pathfinder 4,000;
  tier 2 Hauler 8,500 (was 6,500) and Bulwark 11,000 (9,500); tier 3 Wraith 24,000 (11,000)
  and Arbiter 32,000 (21,000).
- **AI Rangers** upgrade slower (Standard network, 20 seeds, player sitting out): their mean
  mount mark reads 1.78 → 1.62 at cycle 50, 2.18 → 1.94 at 100, 2.47 → 2.19 at 200. The war's
  pace barely moves (`network_size`): fallen shares stay within 3 points on every network;
  Small fell in 6/20 → 10/20 runs at the same 68 to 69% fallen by cycle 250, so the count
  sits on the 75% line.
- A rift cache's Mk III module is worth more to sell: 2,200 to 3,100 credits (was 1,400 to 2,000).

## After milestone 8: chassis looks

Play feedback: each chassis should look like itself.

- Every chassis has its own model (`Meshes::rigShape()`, `data/models/rig_<name>.glb`, built
  by `tools/models/rigs.py` in `assets/models.blend`). A rig is a program's avatar in the
  Hypernet, not a machine: dark faceted crystal (materials `rig_core`, `rig_facet`,
  `rig_plate`) with its edges traced in neon, the trim the faction tints. Each shape comes
  from what the frame is for: the Courier a crystal arrowhead towing a data packet, a cube
  turned on its edge; the Pathfinder a long scout crystal with delta fins and a scanner ring;
  the Hauler four hexagonal storage cells in a honeycomb behind a small cab, engine rings
  behind; the Bulwark a heavy wedge with a ram prow, four gun nubs on its shoulders and the
  firewall's honeycomb on its deck; the Wraith a flat wing split into three chevrons that
  sit out of line, a glitch, traced in broken dashes; the Arbiter a kernel crystal on a long
  spine with forward prongs, a halo and five turrets. Sizes follow the class, from 0.34 long
  (Courier) to 0.48 (Arbiter), at the rig's old scale. Coalition daemons use the Pathfinder's.
- The map, battles and rifts draw the player, AI Rangers and wingmen on their own chassis
  (`Combatant::chassis`, `RiftRun::chassis`). Coalition daemons keep the plain rig.
- `chassis NAME [ID...]` (debug) puts the rig, or the AI Rangers given, on a chassis.

## After milestone 8: damage effects

Play feedback: each kind of damage should look different where it lands, in the network's
own terms, and stay quiet enough that a full round still reads.

- `battleRound()` records more on each `Impact`: `broke` (the hit took the last of the
  firewall), `stripped` (firewall a hex spike ate behind the hit) and `wore` (the hit wore a
  weapon or module).
- A hit costs a rig data: a faint blink, a few pixels and 0/1 glyphs that drift off and fade,
  and scanline dashes that glitch for a frame or two. No fire, smoke or debris. The weapon
  sets the colour and one trait: an icebreaker leaks cyan pixels (`breach_hit`), a frag
  packet throws amber ones wider (`hull_hit`), a logic bomb blinks violet glyphs out twice
  (`logic_hit`), a purge spike's red pixels jitter (`corrupt_hit`), a purge lance burns a
  longer run of orange scanlines (`lance_hit`), a hex spike closes green hex cells on the hit
  (`hex_hit`).
- The firewall is a honeycomb energy shield that shows only where a shot meets it. The
  honeycomb is five rings of hex cells (`data/effects/shield_ripple_0.glb` to `_4.glb`,
  source collection `shield_ripple` in `assets/models.blend`): one cell at the point of
  impact, then bands of 6, 11, 16 and 16 cells out to 68° across the shell, drawn additive
  and unlit so they glow. Each cell is a fan round its centre that maps the centre to u = 0
  and the edge to u = 0.5 of `fx_glow.png`, a ramp that rises from a faint fill through a
  soft halo to a bright line on the edge; the ramp is stored sRGB, as glTF base colours are.
  The effect tints the rings 1.8 times over the shield colour, so the edges burn near white
  while the halo keeps the colour. Screen blending looked the same on the dark arena and
  clips less over a bright rig, but glows less, so the rings stay additive. The point of impact sits on the effect's +X side, 40°
  up the shell so the overhead camera looks into it, and `Effects::spawn()` turns the effect
  (its `yaw`) so +X faces the shooter. The rings light one after another, 45 ms apart, each
  swelling and settling back as it passes and each fainter than the last, so a ripple runs
  out from the hit and dies away (`shield_flare`, about 0.3 s; a bigger soak a little
  brighter). When the firewall gives way a stronger ripple runs further and cells break loose
  round the hit (`firewall_break`); where hex code eats it a green ripple runs and cells sink
  inward (`firewall_strip`). The shield keeps the unit's size on splash hits. A worn weapon
  or module flickers white for a moment (`system_short`). Splash hull hits play at three
  quarters size.
- The textures (`data/effects/textures/fx_bits.png`, `fx_scan.png`, `fx_hex.png`,
  `fx_glow.png`) come from
  `tools/effects/make_textures.py`; the effects from `tools/effects/battle_effects.py`.
  `hit NAME X Y [DEG]` (debug) plays one in the arena, turned DEG; run with `--frames N` so waits count fixed
  60 Hz frames.
- Step while paused now plays the round out; before, the clock stayed held, the round froze
  half-drawn and further steps were refused.

## After milestone 8: energy cores

Play question: the chassis should cap the energy generator, and the generator should set the
shield and the fire rate. It did not: the chassis gave a base firewall, the Firewall Generator
module added to it, and each weapon fired as often as its reload allowed.

- **The core.** Every rig carries one energy core, Mk I to Mk III (`Agent::core`,
  `coreSpec()` in fitting.cpp). The chassis's core bay caps the mark (table above). The core
  sets the base firewall, and the Firewall Generator module still adds its 15 a mark on top:

  | Core | Energy a round | Store | Firewall | Price |
  |---|---|---|---|---|
  | Mk I | 7 | 14 | 15 | 1,200 |
  | Mk II | 11 | 22 | 30 | 3,000 |
  | Mk III | 17 | 34 | 45 | 7,500 |

- **Fire rate.** Each shot draws energy from the rig's store: a Laser-icebreaker 2, a
  Fragmentation packet 3, a Homing logic-bomb 4 (`WeaponSpec::energy`), and 1 more for each
  mark above Mk I (`weaponEnergy()`). Core modules above Mk I take half an energy a round for
  each mark above it, rounded down over the rig (`moduleDraw()`); that comes off the core's
  output before the guns. A rig with gear of its core's mark fires in full on most chassis;
  guns above the core's mark, or a big chassis with every mount full, run short. The store starts a
  battle full and the core charges it at the end of each round. A mount that finds the store
  short waits that round and fires first the next, so a hungry logic-bomb is not starved by the
  cheap guns ahead of it. Switching a mount off saves its energy for the rest. Purgers,
  security daemons, botnet drones and the bosses have no core and fire freely.
- **Demand.** `energyDemand()` sums the modules' draw and what the armed, working mounts draw a
  round at their full rate (a weapon that rests R rounds counts 1/(R+1) of its cost);
  `fireRate()` is what the modules leave of the core's output over the mounts' draw, at most 1. The Mk I just feeds the starting Pathfinder (laser, frag,
  logic-bomb: 6.3 a round), so a new player sees no change. A Bulwark with four guns on a
  Mk I runs at 91%, with two frags and two lasers at 70%; a Mk II feeds both sets. The
  Rig tab shows the rate ("guns at 91%"). Zero-Day Rifts slow every gun's reload by a quarter
  of the shortfall ("Big rigs in the rifts"), and `riftPower()` counts it.
- **Shops.** Every hub sells each core mark its tech reaches, listed under the chassis, with no
  random draw (so shop stocks and the war play as before). The old core counts in at half its
  price, and a core cannot be sold off on its own. A chassis whose bay is smaller than the
  fitted core is refused until a smaller core goes in. AI Rangers buy the biggest core their
  bay and credits allow, fighters for the firewall and anyone whose guns go hungry; traders
  keep their Mk I. Veteran wingmen (level 4 and up) come with a Mk II.
- **The screen.** The Rig tab has an Energy core section; the shop lists Energy cores with
  their energy and firewall; chassis cards show the bay. In battle the rig panel shows the
  store under the firewall, each weapon its cost, and a mount short of energy reads "waiting
  for energy".
- **Balance.** The starting rig keeps 30 firewall and its full fire rate, so the Milestone 2
  numbers and the rift calibration hold (the autopilot clears Mk I rifts 30 of 30, as before).
  At its top core a Courier or a Wraith gains 5 firewall over its old base, an Arbiter 10, a
  Pathfinder, Hauler or Bulwark 15; a Bulwark on a Mk I has 15 less. Against Warden
  Prime (`tools/balance/skills_vs_prime.cpp`, 40 seeds, bare skills; the rigs now carry a core
  of their mark): at cycle 80 the Bulwark Mk II wins 1 time (1 before the cores) and the Mk III
  32 (28); at cycle 100, 0 (0) and 36 (25). The Mk III core's 45 firewall is the difference.
  The other skill mixes move by 2 wins or less. The AI's 200-cycle tech run is unchanged
  (65 projects).
- **Save version 12** writes the core. Older saves give every rig a Mk I and refit it, and
  their hubs start selling cores.

## After milestone 8: richer contracts

Jobs paid too little next to the 2.5x price tiers, and a finished delivery showed only a
NetFeed line. The pay rise and the "Contract complete" panel are in Milestone 4 above. The war
without the player (`tools/balance/network_size.cpp`, 20 games each) barely moves: on the
18-subnet test network the Mesh falls in 10 games of 20 (12 before), mean cycle
242 (253); on Small 3 (7); Standard and Large stay at 0, and the fallen shares move by 6 points
or less. AI Rangers reach level 5.2 by cycle 200 (5.0 before).

## After milestone 8: dock snapshots

A crash no longer drops the player at the nearest safe hub with a fifth of the credits gone.
The rig keeps a backup of itself at each dock and restores the last good one.

- **Snapshots** (`World::snapshots`, `DockSnapshot`). Leaving a dock (`detail::leaveDock()`:
  undock, jump, a rift dive, a quarantine eviction) saves the server, chassis, core, mounts,
  modules, relics, hull, credits and corruption. Nothing in the hold goes into a snapshot.
  The player keeps the last eight (`kMaxSnapshots`).
- **Corruption.** A snapshot holds while its subnet stays clean: no quarantine and no
  infection (`snapshotIntact()`). At a crash `crashPlayer()` drops every newer snapshot that
  fails the check and restores the newest one that passes. With none left the rig reboots as
  it is at the nearest clean hub the player has charted, or any clean hub, or the old safe
  harbour.
- **The cost.** The whole hold is gone: goods, salvage, contract packages and Purger code
  fragments, whatever the snapshot held. So are the credits earned since the
  snapshot and the experience toward the next level (`xp` falls to the level's start; the
  level stays). The fatal fight's bounties and experience go with them: `finishBattle` crashes
  the player after it has paid every other unit. The rig reboots for 2 cycles as before.
  Mounts and modules bought since the snapshot vanish and its old ones come back, patched to
  the snapshot's wear. The deposit, loans and tokens stay as they are.
- **The screen.** A "Rig crashed" alert covers the map: "Data integrity compromised" in red,
  a bar while it restores, how many snapshots Purger code corrupted, and what the crash cost.
  Enter, Space or Esc closes it. The NetFeed carries one line.
- **AI Rangers** keep no snapshots: they reboot at a safe hub, hold wiped, a fifth of their
  credits gone. Wingmen bail out as before.
- **Save version 13** writes the snapshots. Older saves start with none, so the first crash
  after loading reboots the rig as it is. Version 14 drops the snapshot's code fragments.
- **Headless.** `crash` crashes the player; `infect SUBNET PCT` sets a subnet's infection
  (-1 for the player's subnet); `corrupt PCT` sets the rig's corruption.

## After milestone 8: faction standing

Each Coalition faction keeps a number for the player, -100..100 (`World::standing`), read in
five tiers. The faction that owns a hub's subnet applies its tier at that hub:

| Tier | From | Gear | Goods | Job pay | Patching | Jobs |
|---|---|---|---|---|---|---|
| Hostile | -100 | Mk I | tier 1 | x0.8 | full price | refused |
| Wary | -49 | Mk I | tier 1 | x0.9 | full price | yes |
| Neutral | -14 | Mk II | tier 2 | x1.0 | full price | yes |
| Friendly | 20 | Mk III | tier 3 | x1.1 | 10% off | yes |
| Trusted | 55 | Mk III | tier 3 | x1.25 | 20% off | yes |

- **Caps.** Gear is what the shop sells: a chassis counts by its tech tier, a core or a suite
  by its mark, a relic as tier 1 (`shopItemTier()`). Goods are the market goods the player may
  buy (`goodTech()`). The cap is the lower of the hub's tier and the tier's perk
  (`gearCap()`, `goodsCap()`), so no standing sells above the hub. Selling stays open.
  Darknet relays and unowned subnets answer to no faction.
- **What moves it.** A console quest won +10, lost -4, plus the quest's own `standing`
  counter either way (`questStanding()`). Every quest file sets it from its choices:
  `helpdesk_con` (a threat -3, a forged approval -2, five stars +1, the truth +5),
  `glint_pump` (each NetFeed shill -1, warning the cleaning bot +2), `cell_404` (a riot -2,
  printing the escape route in an office -1, the front gate -3, the release notes +1),
  `cancel_my_eyes` (crashing the form -1, citing the Mesh consumer code +3). A darknet relay
  answers to no faction, so its quests give no +10 or -4, but the owner of the relay's subnet
  hears of the counter. The console's closing screen shows the change. A delivery
  +3, a bounty +4, a contract failed or dropped -3. Smuggling costs 3 with the faction whose hub
  took the contraband, getting caught 6 with the faction whose security scanned it.
  Liberating a subnet +8 with its new owner, a builder's share of a hub project +5, a swarm or
  black-hat deleted in a faction's space +1. Recompiling the rig's OS earns 15 with the new
  faction and costs 10 with the old.
- **Start.** The player's OS faction starts at 30 (Friendly), the others at 0 (Neutral).
- **The screen.** The Ranger panel (K) gains a right column with each faction's tier, a bar
  with the tier floors and the perks. Market and jobs tabs show "Faction / Tier" under
  the hub line. The market leaves out goods the rig may not buy; a locked shop item shows a padlock with the tier that opens it
  in place of its buy buttons. The
  "Contracts complete" panel shows each job's standing change, and a new tier goes to the
  NetFeed with what it changes. The same panel reports a job that failed (the deadline, a rig
  crash, a security scan) with the reason and the standing lost; a job you drop yourself gets
  no panel.
- **AI Rangers** keep no standing, so the war's pace and the balance tools do not change.
- **Save version 15** writes the standings. Older saves start fresh: the OS faction at 30,
  the rest at 0.

## After milestone 8: Carrier rifts and the prototype lab

A new rift opens as a Carrier rift three times in ten (`kCarrierOdds`, rolled from its own
stream of seed, cycle and subnet, so the war plays as before; never the first rift near home).
The map labels it "carrier rift X" and the subnet panel says what it pays.

- **The Carrier** (`RiftFoe::Carrier`) is a mothership: hull 650 behind two shield layers,
  an outer deflector of 260 and an inner barrier of 200, all scaled by the grade like every
  daemon's. A hit lands on the outermost layer still up, which soaks all of it; the hull takes
  hits only with both layers down. A broken layer stays down 6 s (`kShieldDown`) and reboots
  at 40% (`kShieldReboot`); left unhit for 2.5 s (`kShieldQuiet`) each layer regrows 12.75% a
  second (`kShieldRegen`, 15% before "the Carrier's rockets" below). Logic-bomb splash hits shields twice as hard. It holds about 11 units from the rig.
- **The attack cycle** (`CarrierMove`), one move every 2.4 s (1.8 s below half hull):
  1. *Launch*: the bay puts out 3 + grade/3 drones, while fewer than 8 + grade fly. They drop
     nothing and die with the Carrier. Launches go through `RiftRun::launches`, like a
     Warden's call-ins, so the enemy loop keeps its references.
  2. *Radial*: a ring of 14 + grade slow shots (6 damage), and a second, slower ring between
     them below half hull.
  3. *Shockwave*: the Carrier stops and charges for 1 s (`kShockCharge`), showing the ring's
     reach and its three gaps (`kShockGaps`, 0.6 rad each, at a random turn). Then the ring
     grows at 11 units a second to 14 (`kShockReach`) and hits the rig once as it passes
     (12 damage), unless the rig sits in a gap or beyond the reach (`RiftRun::shocks`).
  4. *Rockets*: 4 + grade/3 homing rockets (one more below half hull) leave the stern, swing
     round to strike the rig from behind and the sides, and fly at 10.8 units a second for 7 s
     (16.8 damage); "the Carrier's rockets" below has the details. The rig's shots bring them
     down.

  Then it launches again. The autopilot slides round to the nearest gap and shoots rockets
  that come within 7 units first.
- **Fury.** Each shield layer the rig breaks raises the Carrier's fury by one, up to 4
  (`kCarrierFury`, `RiftEnemy::fury`). A rise hits back at once: a ring of 8 + grade +
  2 x fury shots (6 damage), and the next attack comes within 0.8 s. A break past full
  fury adds nothing. Each level then steps up the cycle:

  | Fury | Gap between attacks | Radial | Rockets | Shockwave |
  |---|---|---|---|---|
  | 0 | 2.4 s | 1 ring of 14 + grade | 4 + grade/3 | 12 damage |
  | 1 | 2.26 s | 15 + grade | +1 | 13.2 |
  | 2 | 2.11 s | two rings of 16 + grade | +2 | 14.4 |
  | 3 | 1.97 s | two of 17 + grade | +3 | 15.6, and a second one 0.9 s later |
  | 4 | 1.82 s | two of 18 + grade | +4 | 16.8, paired |

  Damage and gaps scale with the grade as before; below half hull the gaps shrink by a further
  quarter and the rockets add one. The second shockwave of a pair opens its gaps half a gap
  turned from the first's, so the rig has to move between them. Drones stay as they were:
  doubling the launches with fury took grade D to 20 clears in 60.
  On screen: a row of four fury pips under the Carrier's name, a banner for 1.8 s on each
  rise ("CARRIER FURY 2: DOUBLE RINGS"), a blast at the Carrier that grows with the level,
  and a trim that reddens, glows harder and throbs faster as the fury climbs.
- **Waves.** Escorts first, then the Carrier with 1 + grade/3 turrets and, from grade 6, a
  sentinel. Two waves in all, three from grade B (`riftWaves()`). The clock runs 95 + 12 per
  grade seconds, 10 more with three waves.
- **Pay.** Half the shards of a standard rift of the grade (`kCarrierPay`), 80% of them in the
  Carrier's hoard. No relic, module or bonus credits: the cache holds `riftCores()` =
  2 + grade/2 carrier cores (`Agent::cores`). Cores take no hold space and a crash loses them,
  like code fragments. AI Rangers dive Carrier rifts a little less often and take
  150 x (grade + 2) credits for a clear.
- **The screen.** "CARRIER RIFT" in the title. Three bars at the top, each with its name and
  value: the outer shield (cyan), the inner shield (violet) and the hull (gold). A broken
  layer's bar turns dim and fills again as it reboots. Each layer is a shell of rings round
  the Carrier, and a shot that meets one plays the battles' firewall ripple (`shield_flare`,
  turned to the shot, the inner layer tinted violet); a breaking layer plays
  `firewall_break`. Banners: "SHOCKWAVE: FLY INTO A GAP" while one charges or travels,
  "SHIELDS DOWN: HIT THE HULL" with both layers broken. The shockwave draws as an orange
  ring with its gaps open, rockets as orange arrowheads with a trail. The model is
  `rift_carrier` from `tools/models/carrier.py`.

Starting rig, 60 seeds a grade, autopilot (clears, then shards a clear; standard rifts on the
same seeds beside them):

| Grade | Carrier clears | Shards | Time | Launches | Layer breaks | Standard clears | Shards |
|---|---|---|---|---|---|---|---|
| F | 60 | 157 | 41 s | 4.3 | 7.6 | 60 | 328 |
| E | 57 | 241 | 50 s | 5.4 | 8.9 | 60 | 489 |
| D | 55 | 653 | 68 s | 7.7 | 11.8 | 51 | 1295 |
| C | 16 | 818 | 100 s | 6.7 | 8.9 | 42 | 1620 |
| B | 4 | 1055 | 119 s | 3.5 | 3.8 | 9 | 2118 |
| A | 0 | | | 1.3 | 1.1 | 2 | 2599 |
| S | 0 | | | | | 0 | |

Before fury the Carrier clears ran 60, 60, 58, 36, 13, 1, 0: fury costs most at C and B,
where the rig breaks the layers several times and meets the paired shockwaves.
With the attack cycle the autopilot loses its runs to the radial rings and the drones; it
dodges almost every shockwave and shoots down almost every rocket, which a person will not.
A shockwave without gaps, escaped only by distance, took grade D from 58 clears to 9.

**The prototype lab** sits on every R&D Sandbox's tab (`src/sim/prototypes.cpp`). Each
blueprint is researched once, with cores and credits, and lives in `Agent::blueprints`. Since
save version 17 the research takes several cycles (see "lab time, boosts and quarantine
scrubbing" below):

| Blueprint | Cores | Credits | Needs | Unlocks |
|---|---|---|---|---|
| Mk IV laser-icebreaker | 2 | 3,000 | | the suite at Mk IV |
| Mk IV fragmentation packet | 2 | 3,500 | | the suite at Mk IV |
| Mk IV logic-bomb | 3 | 5,000 | | the suite at Mk IV |
| Mk IV energy core | 3 | 4,000 | | output 24, store 48, powers firewall 60 |
| Mk IV core modules | 5 | 7,000 | | every module kind at Mk IV |
| Leviathan chassis | 6 | 10,000 | the core | the Leviathan |

Then any R&D Sandbox's prototype bay builds that gear to order. Mk IV costs 15.6 times Mk I
(`kTierPrice`); hubs still sell only up to Mk III (`kTopMark` is 4, the shops stop at 3). The
Leviathan: hull 280, hold 70, six mounts, five slots, speed 3.6, evasion 10%, a Mk IV core
bay, 52,000 credits less 60% of the old chassis. Its model is `rig_leviathan` from
`tools/models/rigs.py`.

**Save version 16** writes a rift's kind and the player's cores and blueprints. Older rifts
load as standard ones.

## After milestone 8: corruption wears the systems down

Corruption used to cost a flat slice of accuracy and evasion. Now it takes the same share off
every ship system, in steps:

| Corruption | Systems lose |
| --- | --- |
| under 10% | nothing |
| 10% | 1% |
| 20% | 4% |
| 30% | 8% |
| 35% | 10% |
| 40% | 12% |
| each further 5% | 2% more |
| 100% | 36% |

`corruptionPenalty()` in `src/sim/fitting.cpp` holds the curve and `systemsFactor()` gives
1 less it. The share applies to:

- weapons damage (`RigBonus::damage`);
- targeting: every hit chance is multiplied by `RigBonus::targeting`;
- the firewall (`maxFirewall`), the engines (`speed`) and evasion, in `refit()`;
- the energy core's output: `fireRate()` in rifts, and `Combatant::chargeMul` in battles,
  which carries the fraction of a point from round to round;
- the Auto-Patcher's repair each round.

Hull and hold stay as they are: they are the rig's structure. A battle reads the penalty
once, when it opens; corruption taken during the fight counts from the next one. AI Rangers
carry corruption the same way.

**On screen.** The top bar shows a corruption chip from the first point: the level, the
penalty, and a tip with the next step. The rig tab and the clinic draw a bar with a tick at
each step. The rig tab draws every stat corruption cuts in magenta with its loss beside it
(firewall, speed, evasion, each suite's damage and accuracy, the core's output, the modules
and relics that drive a system); the battle's rig panel colours the cut numbers the same way,
and the rift's Rig panel names the penalty. In every view
the corrupted rig glitches (`src/game/corruption_fx.h`): magenta flickers in its trim, a
ghost of the trim tears off to one side, and stray pixels hop round the hull. All three grow
with the level.

**Headless.** `corrupt PCT` sets the player's corruption and refits the rig.

![A rig at 42% corruption: the battle and the rig tab](corruption.png)

## After milestone 8: the steep top grades

Play feedback: the grades from A to SSS should climb much more steeply. Before, a Mk II
Bulwark cleared S rifts 22 times in 30 and a Mk III Arbiter cleared SSS 8 times in 30, so the
top of the ladder came with the first good chassis.

- **Daemons.** Past B (`kSteepFrom`) each grade multiplies daemon hull by 1.3 (`kSteepHp`)
  and their hits by 1.08 (`kSteepHit`) on top of the straight rise, so the factors compound:

  | Grade | B | A | S | SS | SSS |
  |---|---|---|---|---|---|
  | Daemon hull, × | 1.8 | 2.6 | 3.7 | 5.3 | 7.4 |
  | Daemon hits, × | 1.6 | 1.89 | 2.2 | 2.6 | 3.0 |
  | Shards, × F's | 3 | 4.4 | 6.3 | 8.8 | 12.2 |

  The Carrier and its shields scale the same way. A steeper rise in hits than 1.08 a grade
  ends runs in a cliff: with 1.15 a full Mk IV Leviathan cleared SS twice in 30.
- **Pay** climbs with it: shards and the cache's credits gain × 1.25 a grade past B
  (`kSteepPay`).
- **The rig grade.** Past B, rig power that once bought a grade buys a third of one
  (`kSteepSkill`), so `riftSkill()` still names the grade a rig clears about four times in five
  and new rifts open within reach.

Autopilot, 30 seeds a grade (Targeting and Evasion 5 and three relics on the last rig):

| Rig | Power | Grade | D | C | B | A | S | SS | SSS |
|---|---|---|---|---|---|---|---|---|---|
| starting | 1.00 | D | 28 | 18 | 7 | 0 | 0 | 0 | 0 |
| Mk II Bulwark | 1.81 | A (was SS) | 30 | 30 | 30 | 30 | 1 (was 22) | 0 (3) | 0 |
| Mk III Arbiter | 2.40 | S (was SSS) | 30 | 30 | 30 | 30 | 25 (30) | 0 (26) | 0 (8) |
| Mk IV Leviathan | 3.34 | S (was SSS) | 30 | 30 | 30 | 30 | 30 | 14 (30) | 0 (30) |
| the same, maxed | 4.55 | SS | 30 | 30 | 30 | 30 | 30 | 30 | 7 |

SSS runs end in the last wave, well inside the clock. `tools/balance/rift_ladder.cpp` makes this
table; rerun it after touching the daemons or the gear. "Big rigs in the rifts" has the table as
of 2026-12-24.

## After milestone 8: repairs scale with the rig

A patch bill grows with what the rig is worth. `rigValue()` (src/sim/fitting.cpp) adds the list
price of the chassis, the energy core, the attack suites and the core modules. Relics count for
nothing: they never wear and never need a patch. `repairScale()` divides that by
`kStartRigValue` (8,500 credits, the Pathfinder you start with), and every hull point and every
worn part costs that many times the base rate: 1.2 credits a hull point, 72 credits a fully
worn mount or module (`kHullPatchCost`, `kPartPatchCost` in src/sim/world.h). A rig cheaper than the starting one pays less. Systems Engineering and faction
standing still cut the bill after the scale.

| Rig | Worth | Repairs | Full hull, cr |
|---|---|---|---|
| starting Pathfinder | 8,500 | x1.0 | 144 |
| Mk II Bulwark | 28,250 | x3.3 | about 900 |
| Mk III Arbiter | 88,563 | x10.4 | about 2,250 |
| Mk IV Leviathan | 210,340 | x24.7 | about 8,300 |

The base rates were 2 credits a hull point and 120 a worn part, which put a Leviathan's full
hull at about 13,900 credits against about 9,500 for an S rift. A later pass cut every repair
by 40% flat: the rates above are 60% of those, and the multiplier is unchanged.

The YOUR RIG tab shows the multiplier beside the PATCH button ("repairs x10.4", orange above
x1.05), and its tooltip gives the rig's worth. AI Rangers and wingmen patch hull at hubs on the
same scale; a wingman still pays from the player's credits.

## After milestone 8: lab time, boosts and quarantine scrubbing

Research takes time. The R&D lab works on one project of the player's at a time
(`Agent::labProject`, `labDone`, `labBoosts`; `src/sim/prototypes.cpp`). You pay when the
project starts, at a docked R&D Sandbox; `advanceLab()` adds a cycle of work each turn, wherever
the rig is, and the NetFeed reports when the project finishes. Blueprints take 4 to 8 cycles:

| Blueprint | Cycles |
|---|---|
| Mk IV laser-icebreaker | 4 |
| Mk IV fragmentation packet | 4 |
| Mk IV logic-bomb | 5 |
| Mk IV energy core | 5 |
| Mk IV core modules | 6 |
| Leviathan chassis | 8 |

**Boosts.** At an R&D Sandbox you can pay half the running project's credit price
(`kBoostShare`) to add 10% to the lab's pace (`kBoostPace`). Boosts stack and add up: five
boosts run the lab at 1.5 cycles of work a turn, so a 6-cycle blueprint takes 4 turns. Carrier
cores are not part of the boost price. The lab refuses a boost when the project finishes next
turn anyway. Boosts end with their project.

**Quarantine scrubbing.** Five tiers researched in order, for credits alone:

| Tier | Faster scrubbing | Credits | Cycles |
|---|---|---|---|
| Scrubber I | 5% | 1,500 | 2 |
| Scrubber II | 10% | 4,000 | 3 |
| Scrubber III | 25% | 10,000 | 5 |
| Scrubber IV | 50% | 25,000 | 8 |
| Scrubber V | 80% | 60,000 | 12 |

Each tier replaces the last (`scrubBonus()`). When the player's rig is among a subnet's
defenders, `spreadAndHeal()` multiplies the whole subnet's scrubbing by 1 plus the bonus: the
AI Rangers and Coalition daemons beside you clean faster too. That covers quarantined subnets and
infected ones alike. Alone in a quarantine with no fleet the rig scrubs 5% a cycle: 20 cycles
untrained, 16 at Scrubber III, 12 at Scrubber V.

The R&D Sandbox tab shows the running project with its progress, cycles left, pace and the
BOOST button, then the five scrubbing tiers, then the blueprints with their cycles.

**Save version 17** writes the scrubbing tier and the lab's project, progress and boosts. Older
saves load with an idle lab and no scrubbing.

## After milestone 8: readable battles, smooth flight and dug-in swarms

**What the battle shows.** Each hostile draws a line of ticks flowing to whom it is after
(`aiTarget()`, or its lock), with an arrowhead at the target: red for Purgers, orange for
black-hats, brighter when the target is you. A dashed ring on your rig reddens with the number
of hostiles after it. Your weapon ranges ring the rig at all times; while a move is plotted the
rings at the rig turn dashed and solid ones wait where the move ends. A hostile inside a range
gets a small ring in that weapon's colour, one per weapon that reaches it. Your course draws as
a dotted curve, a dot at the end of each round, to the end of a standing move order; your
wingmen's and botnet drones' next moves draw beside it.

**Steering.** A unit keeps a heading (`Combatant::heading`). A full-speed move turns it at
most `turn` radians (`steer()`): 1.4 for rigs and daemons (`kMaxTurn`), 2.4 for swarms and
mites (`kSwarmTurn`). Shorter, slower moves turn tighter, and a unit barely moving turns on the
spot. A swing never carries a unit out through the ring unless it was headed past it. The view
flies each round's move along a cubic curve that leaves along last round's course
(`Combatant::lastMove`) and arrives along this one, turns each model at most 5 radians a second
toward where it flies or aims, and banks it into the turn. (Turn rates now come from the hull
type and the strain: see "firing arcs and turn rates" below; `kSwarmTurn` is gone.)

Swarms got the looser limit because the rig's limit alone tilted fights toward the player
(fight probe, 200 seeds, autopilot both sides; old → rig limit for all → swarms looser):

| Fight | Won |
|---|---|
| starting rig vs 3 swarms, cycle 20 | 94% → 99.5% → 96% |
| Bulwark Mk II vs 6 swarms, cycle 100 | 47% → 69.5% → 49.5% |
| Arbiter Mk III vs 8 swarms, cycle 200 | 97% → 95.5% → 97% |

**Digging in** (`src/sim/strain.cpp`). A subnet whose swarms have no player, AI Ranger, wingman
or security daemon with them counts the cycles (`Subnet::heldFor`). Every `kDigEvery` (12)
cycles its swarms go up a mark (`Subnet::dug`, to Mk IV at most): each mark adds 15% hull
(`kMarkHull`), 10% off-screen attack (`kMarkAttack`), 5 firewall (`kMarkFirewall`) and a weapon
tier, so 30% more damage in battle (less for the special guns, "Mk IV packs" below). Every `kGrowEvery` (10) cycles one more swarm compiles
there at the subnet's mark, up to 3 plus one a mark, within a quarter over the network's swarm
cap. New swarms that spawn in fallen ground join at its mark. A defender stops the clock; the
marks stay on the swarms that earned them, and a subnet with no swarms left forgets them. A
swarm's bounty grows by half for each mark above Mk I (`purgerBounty()`).

The map label reads "3 swarms, Mk III"; the subnet panel says how deep the swarms dug in and
when the next mark comes; battle names carry the mark ("Swarm #4 Mk III"); the NetFeed reports
each new mark in a charted subnet.

Marks against rigs of the matching mark (fight probe as above):

| Fight | Mk I | Mk II | Mk III | Mk IV |
|---|---|---|---|---|
| Bulwark Mk II vs 4 swarms, cycle 100 | 100% | 76.5% | 13% | |
| Arbiter Mk III vs 6 swarms, cycle 200 | 100% | 98% | 81% | 44.5% |
| Leviathan Mk IV vs 8 swarms, cycle 250 | 99% | | 93% | 73% |

A first try at 30% hull, 20% attack and 8 firewall a mark left the Bulwark 62.5% against Mk II
and the Leviathan 35.5% against Mk IV.

The war without the player (`tools/balance/network_size.cpp`, 20 seeds), before → after:

| Network | Fallen by 150 | 200 | 250 | Mesh fell |
|---|---|---|---|---|
| default (18) | 51% → 56% | 64% → 71% | 70% → 76% | 10/20 at 245 → 18/20 at 219 |
| Small (22) | 45% → 44% | 60% → 61% | 69% → 71% | 10/20 at 268 → 10/20 at 255 |
| Standard (32) | 35% → 37% | 47% → 49% | 56% → 60% | 0/20 → 0/20 |
| Large (46) | 29% → 32% | 38% → 42% | 46% → 51% | 0/20 → 0/20 |

Digging in every 8 cycles and growing every 5 took the Small network to 14 falls of 20; 12 and
10 cycles still left Small at 12. The 18-subnet test network, which no campaign uses, carries
the rise.

`dig SUBNET MARKS` (-1: the rig's subnet) digs the swarms in headless.

**Save version 18** writes `heldFor` and `dug` for each subnet. Older saves load with nothing
dug in; a swarm's mark is its weapon's tier, which saves already kept.

## After milestone 8: long-range Purgers

Every Purger gun was shorter than a rig's: the purge spike reaches 4.5, the hex spike 5, the
Lancer's purge lance 9, against the icebreaker's 9 and the logic-bomb's 12. Two late strains
now outrange the rigs (`src/sim/strain.cpp`, weapons in `src/sim/rules.cpp`):

| Strain | Weapon | Range | Damage | Hit | Reload | From cycle |
|---|---|---|---|---|---|---|
| Cruiser | missile salvo, homing | 14 | 10 (13 until "Broods and Cruisers" below) | 70% | 1 | 130 |
| Bombarder | purge shells, two a volley | 16 (not under 4) | 14 each (22 until "Bombarders" below) | blast 2.8 | 2 | 150 |

**The Cruiser** is a missile cruiser: 1.4 swarm hulls, 20 firewall, speed 2.7, and it turns like
a rig (`kMaxTurn`), not like a swarm. It stands off at 70% of its reach from its target, about
an icebreaker's range: a first try at 85% kept it out at the ring's edge, where fights ran to the
200-round cap with the rig's guns worn out. Homing salvos lose no accuracy with range.
Since "Late Cruisers" below it fires only ahead.

**The Bombarder** lobs purge shells (`Strike`, battle.h). A volley is a bracket of two: one
where its target would be if it held its course, one where it is now (or beside that, when it
hardly moves). The shells land after the next round's moves and hit every hostile within
`kShellBlast` (2.8) of the mark, whoever fired them still alive or not. It cannot fire at
anything nearer than 4 (`WeaponSpec::minRange`); since "Bombarders" below it carries a purge spike
for a rig that closes in. The
AI (wingmen, botnet, daemons and the autopilot) picks the nearest move that ends clear of every
mark (`aiPlot()`); a dodge never takes it out through the ring.

In battle the Cruiser is gold, the Bombarder indigo. A salvo is four missiles that climb, weave
and dive in on smoke trails; a shell climbs out of sight from the Bombarder, its mark appears
on the ground (a turning orange ring the size of the blast, a ring closing in as it comes due),
and the next round it drops onto the mark and bursts. Every hostile shows the edge of its reach
while the rig is near that edge, solid once the rig is inside, and the Bombarder's dead zone
dashed. Models: `purger_cruiser` (a long hull, two missile pods with glowing tubes) and
`purger_bombarder` (a braced mortar), built by `tools/models/purgers.py` (`ONLY = [...]`
builds a few).

Fight probe (`tools/balance/strain_fight.cpp`, 200 seeds, autopilot on both sides), K of the
pack forced to one strain, the rest the cycle's mix; "no dodge" is a player who never steers
clear of a mark:

| Fight | Swarm | Lancer | Cruiser | Bombarder | Bombarder, no dodge |
|---|---|---|---|---|---|
| starting rig vs 3 (1 forced), cycle 150 | 33.5% | 20% | 20% | 68% | 13.5% |
| Bulwark Mk II vs 6 (2 forced), cycle 150 | 53% | 53.5% | 44.5% | 87% | 42% |
| Arbiter Mk III vs 6 (all forced), cycle 200 | 100% | 100% | 98% | 100% | 20% |

A Cruiser is a little harder than a plain swarm and drags a fight out (50 rounds against 25).
A Bombarder's danger is all in the dodge: the autopilot dodges 96% of shells, and a player who
ignores the marks does worse than against plain swarms. First tries: missiles at 14 damage and
80% hit left the Arbiter 40% against six Cruisers; one shell a volley at 22 damage and a 2.2
blast was dodged so well that two Bombarders made the Bulwark's fight easier (89.5%) than two
swarms.

The war without the player (`network_size`) barely moves: the default network loses 55% of its
subnets by cycle 150 (56% before) and the Mesh falls in 17 of 20 (18); Small, Standard and
Large stay within two points.

Battles are not saved, so the shells in the air need no save version. `spawn cruiser N` and
`spawn bombarder N` put them beside the rig headless.

## After milestone 8: firing arcs and turn rates

**Arcs.** Each weapon fires only so far off the nose (`WeaponSpec::arc`, either side; `inArc()`
in battle.cpp). `fireTarget()` skips a hostile outside the arc.

| Weapon | Arc either side | Damage |
|---|---|---|
| Laser-icebreaker (a forward beam) | 92 degrees (1.6) | 10 (was 8) |
| Fragmentation packet (a broadside launcher) | 149 degrees (2.6) | 13 (was 11) |
| Homing logic-bomb, purge spike, hex spike | all round | as before |
| Missile salvo (all round until "Late Cruisers" below) | 26 degrees (0.45) | as before |
| Purge lance (the Lancer aims its whole body) | 26 degrees (0.45) | as before |
| Purge shell (the Bombarder's barrel) | 92 degrees (1.6) | as before |

**Turn rates.** A full-speed move turns the nose at most `Combatant::turn` radians
(`turnRate()`, fitting.cpp). The hull type sets it: Courier 1.8, Pathfinder 1.5, Hauler 1.0,
Bulwark 1.0, Wraith 2.0, Arbiter 1.3, Leviathan 1.1. Each mark of Router (the engines, which add
speed too) adds 10%, stims 10% more, and corruption cuts it with the other systems
(`systemsFactor()`). Purgers turn at their strain's rate: Leech 2.8, Swarm and Hex 2.4, Lancer
1.5, Husk 1.3, Brood 1.1, Cruiser 0.9, Bombarder 0.8; mites 2.8, botnet drones 2.0, daemons 1.3.

**Movement.** A slower move turns further, up to `kPivot` (2) times the rate for a unit that
holds still and only turns. A turn costs way: a half turn takes `kTurnDrag` (35%) off the move.
A unit that holds turns on the spot to face its target. A short hop more than `kBackArc` (126
degrees) behind the nose, no longer than `kReverse` (55%) of the unit's speed, backs it off on
its thrusters with the nose kept on the enemy (`steerFrom()`).

**The AI** (`aiPlot()`), when its narrowest gun fires only ahead and its target is near, weighs
its planned move, a turn on the spot, a back-off and half and full moves in 16 ways. It takes
the one that ends nearest the plan with the target in that gun's arc. Rigs, wingmen and
daemons also keep out of the reach of enemies they outrange; Purgers press in (since
"enemy tactics" below, each strain plays its own way).

**What you see.** Each gun's reach draws as a wedge the way the rig faces (the logic-bomb as a
ring), at the rig and at the end of a plotted move. A hostile gets a tick ring for a gun only
when it lies in range and in that gun's arc. Lancers, Cruisers and Bombarders show their wedges near you.
The battle panel lists each gun's arc and says "out of its arc: turn toward a target" when a
hostile is in range but not in front. Speed, turn and evasion show in the battle panel, the rig
tab (with corruption's cut) and every chassis line, in degrees.

Fight probe (`tools/balance/strain_fight.cpp`, 200 seeds, autopilot on both sides; before →
after):

| Fight | Won |
|---|---|
| starting rig vs 3, cycle 20 | 96% → 87.5% |
| Bulwark Mk II vs 6, cycle 100 | 49.5% → 49% |
| Bulwark Mk II vs 6 plain swarms, cycle 100 | 90.5% → 34% |
| Arbiter Mk III vs 8, cycle 200 | 96% → 93.5% |
| Leviathan Mk IV vs 8, cycle 250 | 99.5% → 100% |
| Bulwark Mk II vs 6, 2 Lancers, cycle 150 | 53.5% → 49.5% |
| Bulwark Mk II vs 6, 2 Cruisers, cycle 150 | 44.5% → 60.5% |
| Bulwark Mk II vs 6, 2 Bombarders, cycle 150 | 87% → 80.5% |
| the same, no dodge | 42% → 19.5% |

The Bulwark turns slowest, and a pack of plain swarms (faster than it) now beats it most of the
time: it can no longer run and fire over its shoulder. Bombarders keep their reach on a rig that
ignores the marks. These fights sit on a knife edge: the Bulwark won six-swarm fights with a
third of its hull left, so losing a quarter of its damage flips most of them. First tries: arcs
of 1.3 and 1.9 at the old damage left the Bulwark 12.5% in the mixed fight; an AI that turned
to face without weighing its plan walked into the pack and won 23%; making guns wider did not
help, more damage on the forward guns did. Rifts aim anywhere, so `riftDamage()` keeps the
icebreaker and frag packet at their old damage there.

The war without the player (`network_size`) does not move: every network stays within a point
of its fallen shares, and the default network's Mesh falls in 16 of 20 (15).

Battles are not saved, so arcs and turn rates need no save version.

## After milestone 8: enemy tactics

Purgers and black-hats now fight the way their strain is built (`tacticalMove()` in battle.cpp,
called from `aiPlot()`). Warden Prime does not (see "Warden Prime" in the last section). Each round a unit weighs its plan, holding (turned toward its target),
a back-off on its thrusters and half and full moves in 16 ways, and takes the one that scores
best a round ahead:

- **Gain:** what its guns can deal from the end of the move, gun by gun, to the best enemy in
  range and in arc (its target counts 25% more, the enemy's evasion counts against it). A gun's
  worth is `gunValue()`: damage times hit chance over its reload, splash 30% more, a gun on
  cooldown a third.
- **Danger:** what the enemy guns that can bear on that spot deal (in range, with a turn's
  worth of arc), times the strain's caution, which climbs to 2.5 times as the unit's hull runs
  out.
  Danger counts only enemies the unit can keep away from: slower than it and, for a ranged
  strain, outranged by it. Against a faster enemy, keeping away only costs damage.
- **Shared exposure:** one gun fires at one target a round. A gun that bears on three pack
  mates counts a third against each, unless the unit is that gun's target. Packs press in
  together instead of each one hanging back alone.
- **Pull:** the distance from where its plan ends (1.5 a step for close-in strains, 2 for the
  rest), which keeps it closing to its strain's range.

| Strain | Closes to (share of its reach) | Caution | How it plays |
|---|---|---|---|
| Swarm | 0.5 | 0.5 | flanks out of the guns' arcs, then swarms in |
| Leech | 0.4 | 1.0 | frail: comes in from behind |
| Husk | 0.35 | 0.15 | armour: shrugs off the guns and presses in |
| Lancer | 0.9 | 0.9 | stands off with its lance on the target |
| Hex | 0.5 | 0.5 | goes for a firewall to strip |
| Brood | 0.7 | 1.1 | hangs back and compiles mites |
| Cruiser | 0.7 | 1.1 | salvos from out of the rig's reach |
| Bombarder | 0.6 | 1.3 | artillery: far off, never close |
| mites | 0.5 | 0.3 | throwaway |
| black-hats | 0.75 | 0.8 | as before |

**Targets.** A Purger scores each enemy by distance plus three times its share of hull and
firewall left, so a pack finishes the hurt one. It keeps its target unless another scores 1.5
better. Hex code (not its mites) takes 2 off a target with its firewall up. Black-hats keep
going for the weakest.

The shell dodge stays as it was. Rigs, wingmen and daemons keep the older facing rule.

Fight probe (`tools/balance/strain_fight.cpp`, 200 seeds; firing arcs (e6ce4fb) → tactics):

| Fight | Rig won |
|---|---|
| starting rig vs 3, cycle 20 | 87.5% → 88% |
| Bulwark Mk II vs 6, cycle 100 | 49% → 43.5% |
| Bulwark Mk II vs 6, cycle 150 | 51.5% → 49.5% |
| Bulwark Mk II vs 6 plain swarms, cycle 100 | 34% → 14% |
| Bulwark Mk II vs 6, 2 Leeches, cycle 150 | 67% → 64.5% |
| Bulwark Mk II vs 6, 2 Husks, cycle 150 | 22.5% → 19% |
| Bulwark Mk II vs 6, 2 Lancers, cycle 150 | 49.5% → 53.5% |
| Bulwark Mk II vs 6, 6 Lancers, cycle 150 | 29% → 25% |
| Bulwark Mk II vs 6, 2 Hex, cycle 150 | 42% → 37.5% |
| Bulwark Mk II vs 6, 2 Broods, cycle 150 | 0% → 0% |
| Bulwark Mk II vs 6, 2 Cruisers, cycle 150 | 60.5% → 61.5% |
| Bulwark Mk II vs 6, 2 Bombarders, cycle 150 | 80.5% → 75.5% |
| the same, no dodge | 19.5% → 9% |
| Arbiter Mk III vs 6 Cruisers, cycle 200 | 48% → 50.5% |
| Arbiter Mk III vs 8, cycle 200 | 93.5% → 95.5% |
| Leviathan Mk IV vs 8, cycle 250 | 100% → 100% |

Packs gain the most: six plain swarms now flank the slow Bulwark and win 86% of the time. Two
Broods beat the Bulwark at cycle 150 before and after. Lancer and Cruiser pairs moved within the
noise of 200 seeds (about 3.5 points). The war without the player (`network_size`) does not
move: 72% of the default network fallen by cycle 200, the Mesh in 16 of 20.

First tries: a unit that counted every enemy gun against itself hung back and the rig won
nearly every fight; sharing exposure fixed it. A filter that dropped moves ending near the ring
dropped the Cruisers' own plan, and kiting from faster rigs cost them their damage; the Arbiter
then beat six Cruisers 98% of the time. A spacing term (keep apart from pack mates) weakened
swarms. A Husk screen (a post between the enemy and its back line) cost mixed packs their
damage: posted a third of the way out, it let the Bulwark win 55% at cycle 100, up from 44%,
and posted further forward it changed nothing, because nothing in a battle blocks a shot or a
path. The screen was dropped.

## After milestone 8: the Cruiser's barrage

**Fire rate.** The missile salvo fires 35% faster. `WeaponSpec::pace` (1.35 for the salvo, 1
for every other weapon) divides a weapon's `reload + 1` rounds: `shotInterval()` gives 1.48
rounds for the salvo. Rounds are whole, so after each shot `restAfterShot()` (battle.cpp)
rests the mount one round or two and carries the fraction (`Combatant::reloadCarry`) to the
next shot: 20 rounds hold 13 or 14 salvos, where a one-round rest held 10. `gunValue()` and
`energyDemand()` count the interval, so the AI weighs the salvo at its new worth. Each salvo
deals its damage once, as one shot: 13 here, 10 since "Broods and Cruisers" below.

**The look.** A salvo draws as twelve missiles from two launch banks (it was four). The banks
flare as they fire; each missile pops out of the hull, climbs wide, weaves, and dives in on a
smoke trail that greys as it thins. They land scattered over the target in a ripple of bursts,
with rings on a hit and small fizzles on a miss. The flight takes 0.5 s (was 0.55), so the
last missile lands within the round's fire time.

Fight probe (`tools/balance/strain_fight.cpp`, 200 seeds; enemy tactics → the faster salvo):

| Fight | Rig won |
|---|---|
| Bulwark Mk II vs 6, 2 Cruisers, cycle 150 | 61.5% → 18% |
| Bulwark Mk II vs 6 Cruisers, cycle 150 | 0% |
| Arbiter Mk III vs 6 Cruisers, cycle 200 | 50.5% → 1.5% |
| Bulwark Mk II vs 6, cycle 150 | 49.5% → 43% |
| Arbiter Mk III vs 8, cycle 200 | 95.5% → 94% |
| Leviathan Mk IV vs 8, cycle 250 | 100% → 100% |

Cruiser fights sit on a knife edge: 35% more damage a round flips most of them. At damage 10
a salvo (6.75 a round, against 6.5 before) brings them back: 56% and 66.5% in the first and
third fights. The war without the player (`network_size`) does not move.

## After milestone 8: camera panning

The map and the battle arena pan the same way (`GameApp::m_pan`, game_app.cpp):

- **Drag.** A middle drag pans at once. A left press turns into a pan once the mouse moves 6
  window units (`kPanSlop`), so a trackpad without a middle button can pan too. The drag
  holds the ground point it grabbed under the cursor (`groundPoint()`), so the map moves with
  the hand. A left click acts when the button comes up and only when it did not drag: it picks
  a subnet on the map and locks a hostile or orders a move in battle (it used to act on the
  press). Right clicks still act on the press.
- **Keys.** Held arrows glide the camera at 0.6 camera distances a second (`kPanSpeed`,
  `panTick()`), along the ground: up moves away from you. WASD pans too on the map; in battle
  A is the autopilot, so only the arrows pan there. The map's keys used to step once a press.
- **Bounds.** `clampPan()` keeps the camera over the arena (its radius) or over the network
  (every subnet, with two units of room), for touch pans as well. F frames the view again.

A rift run keeps its fixed camera: its arrows and WASD fly the rig.

## After milestone 8: enemy formations

**Deployment** (`startBattle()`). The close-in strains (swarms, Leeches, Hex code) take the
front column with the Husks at its middle. The ranged ones (Lancers, Broods, Cruisers,
Bombarders) stand in their own column behind, never past 0.88 of the ring. Before, every
Purger stood in one column in the order they arrived.

**Rings** (`packSlot()`, battle.cpp). The Purgers on one target share a ring round it: the
close-in strains on one, the ranged ones on another at their own range. Each ring centres on
the side the pack comes from. Its places sit 2.6 apart along the ring (past a frag packet's
splash of 2) where there is room, and evenly round the whole ring where there is not. Each
Purger keeps its place in the order the pack stands round the target now, so none cross. The
ring replaces the old fixed fan (three headings by unit index), which let a pack bunch up.
Mites keep the fan.

The formation probe (`tools/balance/formation.cpp`, 200 seeds) measures how a pack holds
together: Purgers caught in the splash of each frag packet that hits, the share of Purger
pairs within 1.5 of each other, the share of the pack whose guns bear each round, and the
rounds between the first and the last to bring a gun to bear. Before → after:

| Fight | Rig won | Splash a hit | Pairs within 1.5 |
|---|---|---|---|
| starting rig vs 3, cycle 20 | 88% → 83.5% | 0.77 → 0.07 | 17.2% → 0.6% |
| Bulwark Mk II vs 6, cycle 100 | 43.5% → 34.5% | 1.16 → 0.57 | 9.6% → 2% |
| Bulwark Mk II vs 6 plain swarms, cycle 100 | 14% → 18% | 1.94 → 0.48 | 19.4% → 1.1% |
| Bulwark Mk II vs 6, cycle 150 | 43% → 34% | 1 → 0.51 | 6.5% → 1.5% |
| Bulwark Mk II vs 6, 2 Husks, cycle 150 | 15% → 5.5% | 1.22 → 0.73 | 8.1% → 2.7% |
| Bulwark Mk II vs 6 Lancers, cycle 150 | 25% → 15.5% | 0 → 0 | 1.6% → 0.9% |
| Bulwark Mk II vs 6, 2 Cruisers, cycle 150 | 18% → 13% | 0.56 → 0.33 | 2.1% → 0.4% |
| Bulwark Mk II vs 6, 2 Bombarders, cycle 150 | 72% → 64% | 0.46 → 0.29 | 2.2% → 0.9% |
| Arbiter Mk III vs 8, cycle 200 | 94% → 93% | 1.15 → 0.74 | 8.3% → 3.8% |
| Leviathan Mk IV vs 8, cycle 250 | 100% → 100% | | |

Packs win more almost everywhere. Six plain swarms win a little less (within the noise of 200
seeds, about 3.5 points): they gained from crowding the rig together more than they lost to its
frag packets. The war without the player (`network_size`) does not move.

First tries: rings centred on the target's tail (away from its nose guns) made swarms walk
round the rig under fire, and the rig beat six of them 43.5% of the time (14% before); a
second, outer row of close-in places spread them further but weakened every pack.

## After milestone 8: the Carrier's rockets

**More rockets.** A wave holds 4 + grade/3 rockets, one more below half hull and one more
for each fury level (2 + grade/3 + 1 every two fury levels before). A grade F Carrier at full
fury below half hull sends nine.

**From behind and the sides.** Each rocket of a wave takes a bearing off the rig's nose
(`RiftBullet::approach`), the wave's bearings spread from one side round the tail to the
other. It flies to a post 4.5 units out on its bearing (`kRocketSwing`), keeping clear of the
rig on the way, then dives in (`RiftBullet::diving`). It dives early once it is past the
rig's beam and within 3.6 units. The nose is where the guns aim, so a rig that turns to face
a rocket swings the posts round with it: the rockets keep circling for its tail. A test holds
the rig still with its guns silent: every rocket of a wave strikes from behind or a side,
none from the front quarter.

**Speed.** 15% faster: 9.8 units a second (8.5 before), 6.9 out of the launch tubes (6).
Each lives 7 s (6) for the longer flight.

**Shields.** Each layer regrows 15% slower: 12.75% of its strength a second once nothing has
hit it for 2.5 s (`kShieldRegen`, 15% before). The reboot after a break is unchanged.

Carrier probe (`tools/balance/carrier_rift.cpp`, starting rig, autopilot, 60 seeds a grade;
before → after):

| Grade | Clears | Rockets a run | Shot down |
|---|---|---|---|
| F | 60 → 60 | 15.3 → 30.3 | 92% → 97% |
| E | 57 → 58 | 19.4 → 37 | 94% → 98% |
| D | 55 → 57 | 30.4 → 59.8 | 94% → 98% |
| C | 16 → 17 | 29.8 → 54.7 | 94% → 96% |
| B | 4 → 5 | 12.4 → 28.6 | 95% → 97% |
| A | 0 → 0 | | |

The autopilot's guns aim all round and take any rocket within 7 units first, so twice the
rockets cost it nothing, and the slower shields win it a run or two. A player who aims at the
Carrier meets twice the rockets coming in behind the rig.

**Harder and faster rockets.** Each rocket hits 40% harder, 16.8 before the grade's scale
(`kRocketDamage`, 12 before), and flies 10% faster again: 10.78 units a second (9.8),
7.6 out of the launch tubes (6.9).

**Smaller rockets, longer trails.** The view draws each rocket's arrowhead and halo 25% smaller
and its exhaust trail 30% longer: a quarter second of flight, less the arrowhead, times 1.3
(`kSize`, `kTrail` in `rift_view.cpp`). The hit radius stays 0.35.

The autopilot still shoots 96–98% of the rockets down, so its clears hardly move (F60 E58
D55 C18 B4 A0, against F60 E58 D57 C17 B5 A0). The probe's `FOCUS=1` mode keeps the
autopilot's guns on the Carrier, as a player chasing the kill does, and counts the hull the
rockets take:

| Grade | Clears | Shot down | Hull lost to rockets a run |
|---|---|---|---|
| F | 59 → 57 | 91% → 90% | 7 → 12 |
| E | 48 → 47 | 89% | 10 → 15 |
| D | 25 → 17 | 85% → 84% | 15 → 27 |
| C | 2 → 0 | 86% → 85% | 6 → 8 |
| B | 0 → 0 | 81% | 1 → 3 |

## After milestone 8: the rift boss's shield

A standard rift's boss (its Warden, or its Sentinel in F and E rifts) carries one shield layer
worth 40% of its hull (`kBossShield`). It works as a Carrier's layer does: it soaks every hit
until it breaks, stays down 6 s, reboots at 40% and regrows when nothing has hit the boss for
2.5 s; logic-bombs' splash hits it twice as hard. Breaking it raises no fury. The other
daemons, the Wardens that are not the boss among them, carry none.

The view and the HUD reuse the Carrier's: a faint shell of rings round the boss, a hex flare
where a shot meets it, a shatter when it breaks, a dashed ring that fills in as it reboots,
and a Shield bar over the boss's Hull bar with "SHIELDS DOWN: HIT THE HULL" while it is down.
The shield's regrowth moved out of the Carrier's turn into `tickShields()`, which runs for
any shielded daemon.

Rift ladder (`tools/balance/rift_ladder.cpp`, 30 seeds a grade, before → after): the starting
rig clears D 28 → 26, C 18 → 13, B 7 → 7. Bigger rigs move by a run or two, inside the
seeds' noise.

## After milestone 8: rifts stay open twice as long

Players had a hard time reaching rifts before they closed. A new rift now stays open on the
map 12 to 20 cycles (`kRiftMapLife` = 2 times the old 6 to 10). The roll draws the same
random number as before, so the rest of the world plays out the same until the first rift
outlives its old clock.

Rift map probe (`tools/balance/rift_map.cpp`: the player sits at home, 20 seeds of a Standard
campaign, 200 cycles each; before → after):

| | Before | After |
|---|---|---|
| Rifts opened a 100 cycles | 13.4 | 12.4 |
| Open at a time | 0.69 | 1.03 |
| Cycles open on average | 5.2 | 8.4 |
| Ended by the clock | 47% | 32% |
| Ended by an AI Ranger diving in | 50% | 64% |
| Ended by the war taking the subnet | 2% | 4% |
| Turns of jumping from the player | 8.9 | 9.4 |
| Reachable before the clock runs out | 45% | 83% |

New rifts open a little less often, since at most two are open at once and each stays
longer. AI Rangers one jump away or on the spot take more of them for the same reason; the
"reachable" row counts only the clock, not a Ranger getting there first.

## After milestone 8: enemy attack effects

An audit of every enemy attack in headless captures found the Cruiser's barrage and the
Bombarder's shells already strong. The common attacks looked thin, so they now carry additive
glow sprites over their line work. The sim did not change; only the drawing did.

| Attack | Who fires it | Before | After |
|---|---|---|---|
| Purge spike | Swarm, Leech, Husk, Brood | a thin arc for 0.26 s | a muzzle glow, a jagged arc with a white core and two forks for 0.42 s, a flash and 7 sparks on the hit |
| Hex spike | Hex | the same arc in violet | the spike above, plus two turning hexagons where it lands |
| Purge lance | Lancer | a faint streak | a charge star with a glint at the muzzle, a glowing spear with a white core, a flash, a widening ring and 8 sparks on impact |
| Rift bullets | Turret, Sentinel, Warden | a hollow red circle | a red orb with a white core and a glowing wake |
| Carrier rockets | Carrier | an arrowhead and a line | a burning motor, a white-hot nozzle and 14 exhaust puffs that cool from amber to grey |
| Carrier shockwave | Carrier | a line ring | glowing beads along the ring between its gaps |

A rift hit that lands on bare hull (firewall at 0) also plays a small `hull_hit` behind the
spark, at most two a frame. The flat effects pass below replaced these glow sprites.

## After milestone 8: player attack effects

The same pass over the rig's own guns. In rifts they drew as one-pixel lines, and a logic-bomb
going off showed only the hit sparks of what it caught.

| Weapon | Where | Before | After |
|---|---|---|---|
| Icebreaker | battle | a thin beam | a wide cyan sheath with a white core, bright pulses running to the target, a muzzle flare, a burn with 6 sparks where it lands; holds 0.34 s (was 0.3) |
| Frag packet | battle | small dots | a launch flash, three hot packets with white cores and 14 embers each that cool from amber to red |
| Logic bomb | battle | an orb with a trail | a bigger orb, three sparks circling it and a launch flash (the landing blast was strong already) |
| Icebreaker | rift | a line | a muzzle flash and a laser bolt: a white-hot core in a cyan sheath |
| Frag packet | rift | six lines | six glowing pellets with spark trails |
| Logic bomb | rift | a line and a small hexagon | a pulsing violet orb with two circling sparks and a long trail; a launch flash and a `logic_blast` where it bursts |

The rift's bomb blast needs the sim to say where a bomb went off: `riftStep` now pushes a
`RiftEvent::Type::Blast` when a splash shot bursts. Nothing else in the sim changed.

## After milestone 8: flat effects

The glow pass made attacks read, but the soft sprites looked fluffy against a world of neon
lines. Every effect now speaks the cyberspace look: hard-edged white shapes (square pixels,
thin hexagons, diamonds, frames, thin rings, line sparks) tinted per weapon, with colours that
change in steps instead of fading. Motion, timing and the sim stayed as they were.

Hits, blasts and wrecks keep their tracks; only their textures and colour curves changed.
`tools/effects/flat_textures.py` draws the shapes and `tools/effects/flat_style.py` restyles
what `battle_effects.py` builds. Six effects keep their old look: `lance_hit`, `logic_hit`,
`shield_flare`, `firewall_strip`, `firewall_break` and `system_short`.

Shots in flight became fxforge effects. fxforge's `Player::drive()` (fxforge PR 26) moves a
named track along a path the game works out each frame, and particles emitted from a moving
track spread along the step instead of bunching. Each projectile effect has three stages: a
launch flash, a looping flight (a local-space head, world-space trails) and a landing.
`tools/effects/projectiles.py` writes them; `Effects::spawnDriven()`, `drive()` and `land()`
play them, and `BattleView::flyShot()` keys them by shot index × 16 + part.

| Shot | Look |
|---|---|
| Icebreaker | a band of square cyan pixels round a white core, pulses that jump a size, thin hexagons at the muzzle and on the burn |
| Frag packet | three thin amber hexagons round white pixels, dropping square pixels that step from amber to red |
| Logic bomb | a turning violet diamond round a white pixel, shedding 0s and 1s and square pixels; a diamond flash at launch |
| Purge lance | a long hard band: a white tip, a white core inside orange square pixels that step to red, a thin ring and square sparks on impact |
| Purge missile | twelve thin amber hexagons round white pixels, shedding 0s and 1s, a hexagon pop where each lands |
| Purge shell | a violet square frame turned 45° dropping onto its mark, a frame that steps out round a white flash where it lands |
| Purge spike, hex spike | a circuit trace: five right-angle steps that re-route 30 times a second, square pixels at the corners, a hexagon bite on the target |

The spikes stay in code (`BattleView::shots()`): a re-routing trace is lines, not particles.
Rift shots stay in code too, since rift bullets carry no stable id to drive an effect by.
`RiftView` draws them as flat sprites in three batches (`kFlatId`, 600004 to 600006):

| Rift shot | Look |
|---|---|
| Icebreaker | a line with a square head |
| Frag packet | squares with three dotted pixels cooling to red |
| Logic bomb | a thin violet hexagon round a white square, six dotted squares behind |
| Turret, Sentinel, Warden bullets | a turning red diamond round a white pixel, a dotted wake |
| Carrier rockets | a thin hexagon on the motor, a white pixel at the nozzle, a dotted trail that greys |
| Carrier shockwave | small squares on every other bead of the rim, stepping down as it spreads |

## After milestone 8: random handles, honest form notes

The new-campaign screen gains a RANDOM button beside the handle. `randomHandle()` (sim) joins a
word from each of two lists ("Echo Reed"), or tags one word with a number ("Jinx-50"), and
skips any AI Ranger's or crew's handle. The longest it makes is 14 characters; the form takes 20. A typed handle may use Latin, Greek,
Cyrillic, Armenian or Georgian letters (`handleChar()`, sim): what DejaVu Sans draws left to
right. The title screen's CONTINUE drops the cycle after a handle over 14 characters.

A check of the difficulty choices found the wiring sound: the form's size and pressure go
through `campaignOptions()` into `World::options`, the save keeps them, and pressure scales the
start swarms, spawn chance, swarm cap and raid chance, and adds an offensive slot on High. The
notes under the choices were stale, though: they still described the 14/18/26-subnet test
networks. They now read the numbers from `campaignOptions()`, and the pressure note says what
changes over the campaign. A test checks that each pressure reaches the generated world and
survives a save.

## After milestone 8: twin-stick rifts on touch screens

Play feedback: rifts were awkward on a touch screen. One thumb steered while another finger
had to touch the arena where the guns should point, covering the fight it aimed at.

A rift on a touch screen now plays like a twin-stick shooter. A thumb on the left half of the
screen sets down the move stick where it lands; a thumb on the right half sets down the aim
stick the same way. Both bases follow a thumb that slides past full reach. A light push on the
aim stick turns the guns; past 30% of its reach it fires the icebreakers and fragmentation
packets. Lifting the thumb stops the fire and keeps the direction. The game turns the stick's
screen direction into an arena direction through the camera (`RiftView::project()` and
`ground()` from the rig's place on screen) and aims 8 units ahead, so a logic-bomb homes on
the daemon nearest the line of fire. The Bomb, Autopilot and JACK OUT buttons stay in the
Controls panel, and faint bases show where the thumbs go while no thumb is down. Mouse aim
ignores the cursor moves that touches make (`mouseFromTouch()`).

## After milestone 8: a live rift floor

Play feedback: the rift's background looked empty, a dark plane with a faint grid. The player
asked for something livelier but cheap, different for each rift kind, reacting to waves and
state changes, and changing step by step as the rift nears collapse. A follow-up asked for a
slight rubber-sheet dent under powerful daemons.

`RiftView::backdrop()` draws the floor from lines only, in the batch the grid already used, plus
a tint on the ground mesh. A frame stays under about 2,000 line vertices.

- A Zero-Day rift keeps its violet square grid and adds 18 circuit traces, laid out from a
  hash of the subnet and grade, so every rift has its own board. Short white packets run
  along them. `RiftView::m_flow` integrates their speed in `update()`, so a speed change never
  makes a packet jump.
- A Carrier rift lays a teal hangar deck of hex plates, a few lit at a time, with two lanes of
  amber chevrons scrolling in opposite directions. Its walls are blue instead of violet.
- A new wave sends a frame sweeping out from the centre; traces, plates and lanes flash, and
  the data runs up to three times faster for a moment. Between waves a dashed frame closes in
  from the walls as the next wave counts down, red if the boss's wave comes next.
- The boss's wave sweeps in twice in red, and the floor pulses toward red until the boss
  falls. Once the rift is won the floor turns calm cyan over two seconds and the data slows.
- Decay starts halfway through the collapse clock and grows to the end: colours slide to red,
  the data runs up to four times faster, cracks grow in from the walls, grid lines tear
  sideways for a tenth of a second, dead pixel blocks flicker in and more Carrier plates light
  up red. The red walls of the last 15 seconds are unchanged.
- Sentinels, Wardens, Carriers and bosses pull the floor toward them like weights on a rubber
  sheet (Carrier 1, Warden 0.7, Sentinel 0.35, a boss 0.3 more, capped at 1). The dent reaches
  four body radii, moves a line at most 35% of the way to the centre and brightens the
  stretched lines. A daemon sinks in as it materialises. The walls hold the sheet, so lines
  still meet them. Lines are cut into 0.2 m pieces only near a daemon.

`riftclear` and `riftclock SECONDS` (debug) reach these states headless.

## After milestone 8: right-button actions on touchpads and touch screens

Play check: the right button fires logic-bombs in a rift, plots jumps and routes on the map
and orders moves in a battle. Each of these needed a way in from a Mac touchpad and a touch
screen.

All three already had one (the JUMP HERE and PLOT ROUTE buttons, a left click on the arena,
Space and the touch Bomb button, and a long press as the right button on touch screens). Two
gaps were left. A Control-click, the Mac's right click when secondary click is off, came in as
a left click; the GLFW button callback now sends it to the right button, press and release
both. And a touchpad's tap-to-click can press and release inside one frame, so the rift never
saw the trigger held; a click in a rift (left or right) and Space now hold the trigger for
0.1 s (`RiftKeys::fireTap`, `bombTap`). Checked in web Chrome with press and release back to
back: a right click and a Control-click each fire a logic-bomb and plot a jump on the map, a
left click fires a volley, a long press plots a jump and the touch Bomb button fires. Not tried
on a real touchpad or phone.

## After milestone 8: a game starts on the player's rig

Play feedback: on game start the map should centre on the player. It framed the charted
network, so the rig could sit off to a side. A new campaign, a loaded save and a `--seed` or
`--turns` start now put the rig in the middle of the area the panels leave free
(`MapView::frame()` with `onPlayer`). The zoom reaches the farthest chart, capped at 11 by 7
metres each way, so a late save opens close around the rig; F frames the whole network. The
view that widens after new charts is unchanged.

## After milestone 8: infection on the network floor

Play feedback: the floor next to infected zones should change colour, like an infection
spreading, and pulse in waves from the infected nodes.

`MapView::build()` turns the floor red round every charted subnet with infection: the grid,
traces, chips, pulses and motes. Reach grows from 1.6 units with the infection and is widest
for a quarantine; the edge crawls unevenly. Crooked veins branch out from each node. Only
charted subnets stain the floor, so it gives nothing away.

One wave leaves each infected node every 5 seconds. Its crest is a bell about a node radius
wide, three times steeper ahead than behind (`kWaveFront`, `kWaveBack`). Floor lines are cut
finer than the front where a wave can pass, and a faint glow of close circles carries the
shape across the gaps between lines. The first try ran at 5 Hz; red flashing faster than
3 Hz is a seizure risk (WCAG 2.3.1), and the player chose 1/5 Hz.

`infect SUBNET PCT` (debug) shows it headless.

## After milestone 8: map labels that thin out with zoom

Play feedback: zoomed out, the subnet labels collided. `Hud::labels()` now picks each
label's detail from the camera's scale (window units per metre of floor): every line from 55,
the name and its most pressing line from 30 (a game starts at 31 to 45), the name alone below that, drawn in that line's
colour. Labels are placed in order of urgency; one that would hit another label, another
subnet's platform or the "You" plate tries the other side of its node, then less detail, then
stays off. The pointed-at and selected subnets always show everything.

## Later milestones

Nothing is scheduled. Candidates: community championships
on a shared seed (a seed and campaign options are all a championship needs now).

## After milestone 8: menus made of gamegui windows

The HUD paints in immediate mode with hand-computed rectangles. The menus
(title, new campaign, Esc menu, save, load) are gamegui windows instead, placed
in rows and columns by `data/gui/title.xml`, `newgame.xml`, `pause.xml` and
`slots.xml`. `data/gui/cr/` holds the control templates,
`data/imageset/cyber.imageset` and `data/scheme/default.scheme` skin them in the
HUD's colours, and `src/game/menu_screens.cpp` shows the open one, fills it in
and handles its buttons. The HUD still paints the plate, the title art and the
slot rows' backgrounds under the windows. The two new-campaign fields are
gamegui edit boxes, so they gain a caret, selection and undo. The in-game HUD
stays immediate mode.

Two things to know when adding a screen: `On_Draw` runs over a window's
children, so paint a backdrop from the HUD below, and gamegui finds a nested
window by its full path (`NewGame.SeedGroup.SeedRow.Seed`).

## After milestone 8: the market as windows

The in-game panels are moving to gamegui windows one at a time. The docked
panel's market tab is the first: `data/gui/market.xml` lays out its rows,
`src/game/market_screen.cpp` fills them and handles the buttons, and the HUD
paints the panel round them plus the art under them (tier badge, standing line,
cargo bar, goods' icons, trend arrows) and takes the clicks on rows.

- **Two lists.** Sell: what the cargo holds and the node pays for, goods and then lost-packet
  salvage, with SELL ALL for the lot. Buy: what is in stock and the rig may buy. What cannot be
  traded is not listed, with one exception: a line under Buy names the standing that opens the
  goods this hub makes and will not yet sell you ("Friendly standing buys Industrial
  blueprints"). A salvage row has no trend arrow or price paid; shards and ghost frames
  carry a tip that an R&D Sandbox does more with them. The Salvage tab stays.
- **One open row.** It tells the good's lore (`goodBlurb()`), offers 1, 10 and Max and one button with the units and the total.
  `quoteBuy()` and `quoteSell()` work those out, each unit at the price it has by then, with
  the rig's Market-Ops skill. A sale shows what you paid for the goods.
- **Full cargo.** The cargo bar is a row of sections framed in their colour. Full, it turns
  amber, and an open Buy row reads CARGO FULL, greyed
  out with its quantities.
- **Short screens** show one list at a time, behind Sell and Buy tabs when there is
  something to sell, and drop the tier and standing lines.

Windows draw over everything the HUD paints before them, so the HUD's frame is
now two passes. `Hud::draw` paints the panels; `gui/over.xml`, a click-through
window above the panels' windows, calls `Hud::drawOver` for the console,
popups, menu plates and tips. The menus load after it. A window under a popup
still gets the click, so a panel's commands check `Hud::panelsBlocked()`.

The market scrolls on short screens: `Market` clips, and `syncMarket` moves
`Market.Content` up by the dock panel's scroll, with a mark in the margin. A
finger that dragged still lifts over a window, and gamegui would click it, so
`command()` drops commands from a drag.

## After milestone 8: the shop screen

The shop is one view of the rig and one kind of gear at a time.

- **Header.** A picture of the ship drawn from its model, its stats, a power bar (one segment a
  gun, a line at the core's output) and a cell for each gun mount, module slot, relic slot and
  the core. Clicking a row, the core cell or the ship picks the kind of gear listed below.
- **Cards.** Each item shows its numbers. A click selects a card and its price tag grows into
  the BUY or SWAP button in 0.22 s. Picking one of your slots compares the two and shows what
  the rig becomes. A chassis takes several picks at once.
- **Rules.** `tradeItem()` previews and `swapItem()` carries out a purchase that gives parts up
  (`src/sim/fitting.h`); either all of it happens or none. `firepower()` is damage landed in an
  average round, range and arc aside.
- **Short screens** (a panel body under 330 units) swap the header for tabs and a stat strip, and
  the selected card carries the slot picker.
- **Layout.** `data/gui/shop.xml` holds the geometry, `shop_screen.cpp` measures it and
  `hud_shop.cpp` paints and hit-tests. Unlike the market, its text and buttons are not gamegui
  widgets.

## After milestone 8: the subnet panel as windows

The panel on the map's left follows the market: `data/gui/subnet.xml` lays out its column,
`src/game/subnet_screen.cpp` fills it, fits it to the screen and handles its buttons, and
`Hud::subnetPanel` paints the plate plus the art under the windows (icons, bars, the rift and
packet boxes, tier badges, rules) and the tips.

The panel reads top down as the questions a player asks of a subnet: which one and whose (name
and owner on one line), how far the Purgers hold it, how far its swarms have dug in (their mark,
then what comes next), what the player can do (jump, jack in, capture), its servers, and who is on
the scanner. Those first rows sit in one `Status` block 4 px apart; the sections stand
10 px apart. Inside a section the text of one row stays 6 to 10 px clear of the next: the
rows of the rift and packets boxes stand 6 px apart, scanner rows come every 20 px and a
hub's two lines sit 22 px apart. Measure a new row against these in a zoomed render; at a
2 px gap two rows read as one cramped block. The
plate ends with the column, so the map shows below it.

The scanner lists threats first (Warden Prime, the swarms from the highest mark down,
black-hats), then the defenders (the security daemons, wingmen, Rangers). The player's rig
stays out: the top bar has its hull. Swarms of one strain and mark share a row ("3 Swarms",
"2 Leeches") with their hulls as one bar, since "Swarm #4" told the player nothing. The
row's icon takes the strain's neon (`ui::strainColor()`), the colour of its dot on the map and
its units in a battle; the name stays hostile red. A row gives a swarm's mark only when it
differs from the mark the status line gives for the subnet (a swarm keeps the mark it earned
wherever it goes), and in the Deep Subnet, which has no such line. The tip opens with the
mark, then the strain's part, the hull numbers and what deleting one pays.

When the hostiles here would fight the rig at the cycle's end, the status block gains an amber
line under the infection and dug-in rows: "Hostiles will engage" or, for black-hats alone,
"Black-hats may engage", beside crossed blades. It reads `engageRisk()` (rules.cpp), the rule
`endTurn` itself asks, and its tip says how to stay out of the fight. The line first stood on
the scanner's heading as "will engage", and a small screen dropped it with the scanner, the
first section the fit cuts. The status block is never cut. So that the line costs no button,
the fit may shed the dug-in row and then the infection row when the line shows, after every
other row that only informs; the line's tip then keeps what they said ("The subnet is 23%
infected. The swarms here are at Mk II.").

Colour marks trouble: a whole hull's bar
stays faint, a hurt one lights up, and the infection meter's empty cells are outlines in the
plate's tone. The meter is ten cells, one a tenth, leaning like the plate's cut corner
(`infectionCells()` in hud.cpp).

Each fact shows once. Where a picture carries a number (the infection meter, a hub project's
bar, the rift's grade on its ladder), the text beside it gives the name and the number moves
into the tip or the server's price card. A clean subnet shows no meter. The packet box counts
the packets by kind and gives no total, and with scanner rows cut the heading says how many of
how many it shows.

A rift's risk is a word and a ladder. The word (Easy, Fair, Hard, Deadly, from `riskName()`)
comes first, in the larger font and its colour from `Hud::riskColor()`. Beside it the grades F
to SSS stand as cells cut like the infection meter's (`gradeLadder()`): the rift's grade filled
in the risk colour, the rig's (`riftSkill()`) outlined in cyan with a caret under it, and the
cells between them tinted, so the gap between the rig and the rift reads as a distance. The
row's tip says it in words.

Under the risk stands what a clear pays, as a row of chips (an icon and a number, from
`gui/cr/chip.xml`) with the rift summary's icons, so the promise and the summary read alike.
On the left are credits (`riftShardTotal()` plus the cache's keys, an upper bound) and
experience (`riftXp()`): every rift pays those, so they keep their place from rift to rift. On
the right, between brackets, is the cache: the relic's odds, "or", and the module's mark; from
grade S the cache holds both, the relic reads 100% and the "or" goes. A Carrier rift's brackets
hold its cores, in their pink. The brackets mark one box with one draw in it, and they avoid
looking like a button. Like the risk, the cache is read against the player's rig: a relic or a
module the rig has no free slot for (`cacheRelicFits()`, `cacheModuleFits()`) turns amber,
since it would sell on the spot for half its price. Each chip's tip carries the detail: the
split into shards and keys, the boss's share, the missing slot. The line with the rift's name
explains the kind of rift.

The lost packets box follows the same grammar. Its haul row counts the packets by kind and
ends, at the right, with what they are worth (`fieldValue()`, base prices). The button states
the time, like the jump button: "CAPTURE 5 cycles", from `recoveryPlan()`, which bounds the
haul by the rig's free hold and the field's remaining cycles. When the rig cannot take them all
the button says how many ("CAPTURE 12 of 18, 3 cycles") and its tip says which limit it is. A
field's "cycles left" turns amber when it would disperse before the rig could take what its
hold has room for. While it runs, the line reads "Capturing, 3 cycles to go". A packet
kind's tip names who pays most for it (`bestBuyer()`) and the price.

The button works from a dock: leaving one costs no cycle, so the click undocks and starts
(`recoverNeedsUndock()`), and the tip says so. Hostiles in the subnet engage a rig that ends
the cycle outside, and that fight stops the capture: with any there the label turns amber and
the tip says they will, or may, engage (`engageRisk(w, true)`, the forecast for a rig that has
left its dock). A docked rig that still could not recover reads
the obstacle undocking leaves ("the hold is full"), never "undock first". Seen from another
subnet the box plans the trip: `recoveryPlan()` takes the cycles the jump or route needs, and a
field that disperses loses them. The note then reads "Fly here to capture them in 8 cycles",
"Fly here to capture 12 of 30 in 3 cycles", or in amber "They disperse before you could arrive"
and "No room in your hold for them". The worth chip's tip adds the take's worth
(`RecoveryPlan::worth`) when the rig cannot take the whole field, and the title line's tip says
whether the field stays or disperses. The game's words for the action are CAPTURE and
"capture" (button, status line, notes, tips, news); the code keeps its `recover` names.

A server's row names its kind alone ("Hub", "Cyber-Clinic"): the panel's title has the subnet,
and a full name ran past the row's end. A hub's project is one line under the hub: the
project's name, the goods it asks for, a six-cell meter and, for a project that lifts the hub
a tier, that tier's badge at the meter's end (meter and badge in the tier's colour). A cyan
mark under a needed good, the ladder's "this is you" mark, says the rig carries some, and the
goods' tip says how many. The line and the tip list `projectWants()`: a good the hub makes
itself feeds the work from the hub's own stock, the hub sells it, and no sale of it counts, so
the line leaves its icon out and the tip says the hub makes it. The price card on hover keeps the percent and what a finished project
makes; a server without a market tips what it offers.

A market row's price is green for a buy at 85% of the good's usual price or less and for a sale
above what the units cost, red for a sale below cost (`Hud::priceMark()`). The row's tip says
which, with the number it compares against, after the row's own words ("Made here...").

The player's contracts close the panel, the one with the least time to spare first. A row
has two lines: the title beside the cyan diamond its subnet wears on the map, then how it
stands and what it pays. The status answers "can the rig still make it": "4 cycles away, 5
to spare" for a delivery, amber at one cycle to spare or none, red as "only 1 left" once
the trip is longer than the time, cyan "dock to deliver" in the target's subnet, and "2 of 3
deleted, 9 cycles left" for a bounty. In the deadline's own cycle the count reads "last cycle":
the longer "this cycle is the last" ran past the pay chip. The numbers come from `contractOutlook()` in
contracts.cpp, which counts a leg being flown and treats the deadline's own cycle as the last
chance. The trip is the one PLOT ROUTE flies (`findRoute()`: charted subnets only, around
swarms), or the route under way when it leads there, so the row and the button agree. A
subnet linked to where the rig is or lands counts as the one jump JUMP HERE flies: with a Jump
Lattice the planner would chain two shorter jumps and promise a cycle the button cannot keep. With no
charted route the row reads "uncharted way, 5 to spare", counted by the network's shortest
way, and the tip gives that way's length ("The shortest way is 4 cycles, across subnets you
have yet to chart."); the JOBS tab's line counts the same trip. The due cycle, the sealed load, who posted the job and what a miss costs sit in the
row's tip. A click on a row selects the subnet it leads to, and the row of the subnet in view
stays lit. A row's two lines sit 18 px apart and the next row's title 26 px on, so each status
reads with its own title; at 16 and 19 px the list ran together.

- **Rows from templates.** A server row, a scanner contact and a contract each come from a
  template in `data/gui/cr/` (`server.xml`, `contact.xml`, `contract.xml`), so the layout
  names `S0`..`S5`, `R0`..`R23` and `C0`..`C2` in one line each; a rift's reward chips come
  from `chip.xml` the same way. A server row's Dock button
  sends its row's name (`fx.cmd("subnet.dock", this.parent.parent.name)`).
- **Fitting.** A long dug-in note wraps onto a second line. With the rig in the subnet, rows
  that inform give way before a button drops: a hub's project line (for the servers under
  it), the packets' haul row, the rift's risk row, its pay row, then the "Servers" heading
  and the packets' title. The rift and packets boxes count for JACK IN and CAPTURE and a
  server row for its Dock button (a quarantined subnet's dead buttons do not count). From the
  top down each sheds rows until it sits inside the foot; when no row brings it in, the rows
  it shed come back. A title keeps the headline of a row that went, in the map label's words:
  "Zero-Day Rift F, easy", "20 lost packets"; with its title gone the button reads "CAPTURE
  20 packets, 5 cycles". Tips keep the rest: the title's tip gives the field's worth, the
  button's the cycles until it disperses. At 1240x572, the smallest screen, a subnet with a
  rift, a field and three servers (the most a subnet holds) shows every button: 268 of the
  280 px. With hostiles beside the rig the engage line takes a row of the status block there,
  and the dug-in and infection rows give way for it. Seen from another subnet the boxes hold no button and keep their rows. After that
  a box that would
  run past the panel's foot (the jump button, the route, the rift, the packets) drops out
  whole and what lies below moves up. Servers come first after that: a hub's project line
  goes before its row does, and once a server row is cut the scanner shows nothing. The
  scanner keeps its heading and first row, since it tells of the subnet in view. The
  contracts follow the column in the room that leaves, the last of them (the least pressing)
  dropping first and the heading keeping the count ("Your contracts, 2 of 3"); with no room
  for one row they drop out. The scanner then takes the rows the space before them holds.
- **Buttons with icons.** JUMP HERE, PLOT ROUTE and CAPTURE lay a click-through face (an icon
  window whose `On_Draw` calls `Hud::subnetIcon`, and a label) over a plain button, so the
  button keeps its disabled skin and the label its own colour. A server's Dock button is an
  icon alone: its own `On_Draw` passes the row's path, and `Hud::subnetIcon` draws Dock or
  Undock on it, with a tip naming the server. A hub's goods sit on its project line.
- **Disabled look.** `gui/cr/hudbutton.xml` and `hudaccent.xml` add a `Disabled` state that
  matches `Hud::button`: dark, with dim text (`.hud:disabled` in `gui/cr.styles`). The market and
  the menus keep the faded look of `button.xml` and `accent.xml`.

## Double-click flight and rift bars

Play feedback: a double click on a node should fly there, and rifts should show the shield and
hull bars that battles have.

- **Flight** (`GameApp::flyTo()`): a double click (two clicks on one subnet within 0.4 seconds,
  or a double tap) orders the jump or the route, as a right click does, and then ends the
  turns until the rig lands (`flightTick()`, one a turn's animation). A click, Space or Esc
  pauses it: the rig stays in transit, and a double click on the subnet it is bound for flies on.
  A battle, a summary panel, a menu or a halted route ends it. A right click still
  plots without ending a turn.
- **Rift bars** (`Hud::drawRift()`): the battles' bars under the rig and every daemon, hull in
  green or red with the firewall or shield in cyan below it. Smaller daemons get shorter bars. The
  boss and a Warden keep their bars at the top of the screen and get none underneath.

## Balance pass: Broods and Cruisers

`tools/balance/strain_grid.sh` plays each strain against the matching rigs. Two strains stood
far under the rest: two Broods in a pack of four beat the Mk II Bulwark 92% of the time (two of
any other strain lost at least 90% of theirs), and six Cruisers beat the Mk III Arbiter 98% of the
time (six Husks, Lancers or Hexes lost each time).

- **Targeting.** Rigs on autopilot, wingmen and daemons shot the nearest hostile, so mites
  soaked up their fire while the Brood compiled more. `aiTarget()` now counts a mite as
  `kMiteShun` (6) farther off than it is. A mite still gets shot when its Brood is out of reach.
  A lock you set by hand wins, as before.
- **The Brood** compiles a mite every sixth round (`kMiteEvery`, was fourth) and has 1.3
  swarm hulls (was 1.5). It still keeps two mites alive at most.
- **The Cruiser's salvo** deals 10 (was 13). At its faster pace that is 6.75 a round, close to the
  6.5 it dealt before the barrage.

Fight probe (400 seeds, autopilot on both sides, K of the pack forced to the strain):

| Fight | Brood | Cruiser | Husk, for scale |
|---|---|---|---|
| Bulwark Mk II vs 4 (2 forced), cycle 150 | 8% → 83% | 95% → 100% | 90% → 93% |
| Bulwark Mk II vs 6 (2 forced), cycle 150 | 0% → 3% | 14% → 50% | 5% → 7% |
| Arbiter Mk III vs 6 (all forced), cycle 200 | 3% → 88% | 2% → 75% | 100% → 100% |
| Arbiter Mk III vs 6 Mk III (2 forced), cycle 200 | 1% → 46% | 4% → 23% | 24% → 32% |

| Mixed pack | Rig won |
|---|---|
| starting rig vs 3, cycle 20 | 85% → 85% |
| Bulwark Mk II vs 6, cycle 100 | 30% → 30% |
| Bulwark Mk II vs 6, cycle 150 | 32% → 40% |
| Arbiter Mk III vs 8, cycle 200 | 91% → 98% |
| Leviathan Mk IV vs 8 Mk IV, cycle 250 | 24% → 31% |

This step changes nothing before cycle 110, when the first Broods spawn. The war without the player
(`network_size`) holds its pace: fallen shares stay within a point on every network.

Tried on the way: the targeting rule alone took the first Brood fight to 51%; one mite at a time
took it to 87%, but two mites are the strain's look. Salvo damage 11 left the Arbiter 32%
against six Cruisers, and 9 gave it 99.7%.

### Husks

The Mk II Bulwark still beat a pack of six with two Husks 7% of the time. The rig spent its fire
on the armour in front while the soft Purgers behind it dealt the damage. `aiTarget()` now
counts a Husk as `kHuskShun` (2) farther off than it is, for rigs on autopilot, wingmen and
daemons. The Husk's own numbers stay. It still draws fire when it stands well ahead of the pack.

Fight probe (400 seeds; Broods and Cruisers above → this rule):

| Fight | Rig won |
|---|---|
| Bulwark Mk II vs 6, 2 Husks, cycle 150 | 7% → 20% |
| Bulwark Mk II vs 6, 2 plain swarms, cycle 150 | 34% → 47% |
| Bulwark Mk II vs 6, 2 Hex, cycle 150 | 22% → 35% |
| Bulwark Mk II vs 6, 2 Broods, cycle 150 | 3% → 5% |
| Bulwark Mk II vs 6, cycle 100 | 30% → 48% |
| Bulwark Mk II vs 6, cycle 150 | 40% → 57% |
| Arbiter Mk III vs 6 Mk III, 2 Husks, cycle 200 | 32% → 50% |
| Arbiter Mk III vs 8, cycle 200 | 98% → 99% |
| Leviathan Mk IV vs 8 Mk IV, cycle 250 | 31% → 36% |

Mixed packs change because the cycle's draw holds Husks from cycle 35 on; fights before that
play the same. The Bulwark's mixed fight at cycle 100 is back at its odds from before enemy
formations (49%). The war without the player does not move.

Tried on the way: 1.3 hulls (was 1.7) took the first fight to 13%, no firewall to 14%, a slower
Husk (2.3) to 8%. Counting it 4 farther gave the same 20%.

### Warden Prime

Enemy tactics (fb63542) gave Warden Prime a pack's footwork, and nobody reran its probe. Its two
Mk III spikes stayed on the target, its damage went from 15 a round to 31, and a bare Mk III
Bulwark fell from 35 wins in 40 to 3. `aiPlot()` now leaves the kernel out of `tacticalMove()`:
it lumbers straight along its plan, as it did before. Its swarms and Vex Corrin keep their tactics.

`tools/balance/skills_vs_prime.cpp`, wins in 40 seeds at cycle 80 (before → now):

| Rig | Bare | Targeting 5, Evasion 2 | Botnet Command 5 |
|---|---|---|---|
| Starting rig | 0 | 0 | 0 |
| Bulwark Mk II | 0 → 13 | 0 → 29 | 2 → 32 |
| Bulwark Mk III | 2 → 34 | 23 → 38 | 24 → 38 |
| Arbiter Mk III | 38 now | 39 now | 38 now |

Cycle 100 is within 4 wins of these. A Mk II Bulwark does better bare than Milestone 6 planned
(2 in 40): firing arcs and energy cores came in between, and it won 12 before enemy tactics too.

Tried on the way: the kernel keeps its tactics and stands off at 90% of its logic-bombs' reach.
The odds come out close, but it never uses its spikes and the fights pass 40 rounds.

### Vex Corrin

Vex got the same footwork from enemy tactics, and nobody had measured his fight. A Mk III Bulwark
fell from 99.5% to 49% against him and his two bodyguards. He now carries a Mk II Icebreaker and
Mk II Frag Packet (were Mk III) and keeps his tactics.

`tools/balance/black_hat_fight.cpp` (before enemy tactics, 200 seeds → with them, 400 → Mk II
guns, 400):

| Rig | Won against Vex and two bodyguards |
|---|---|
| Starting rig | 0% → 0% → 0% |
| Bulwark Mk II | 19% → 0% → 1% |
| Bulwark Mk III | 99.5% → 49% → 88% |
| Arbiter Mk III | 100% → 98% → 99.8% |
| Leviathan Mk IV | 100% → 100% → 100% |

Tried on the way (200 seeds, Mk III Bulwark): walking straight like Warden Prime gave 100% and
let a Mk II Bulwark win 72%. 180 hull gave 68%, a slower Vex (3.0) 48%.

Ordinary black-hats kept their numbers here ("Two black-hats" below changes them). Enemy tactics took the starting rig from 71% to 25%
against two of them; against one it wins every fight, and a Mk II Bulwark beats three.

### Brood packs

A Mk II Bulwark still beat a pack of six with two Broods 5% of the time. The mites decide that
fight: with none it wins 57%, more than against two plain swarms (47%). A Brood now compiles a
mite every eighth round (`kMiteEvery`, was sixth) and has 1 swarm hull (was 1.3). It keeps its
firewall, its two mites at most and their damage.

Fight probe (400 seeds, Vex Corrin above → this rule):

| Fight | Rig won |
|---|---|
| Bulwark Mk II vs 6, 2 Broods, cycle 150 | 5% → 22% |
| Bulwark Mk II vs 6, 2 Husks, cycle 150 | 20% → 23% |
| Bulwark Mk II vs 4, 2 Broods, cycle 150 | 84% → 98% |
| Arbiter Mk III vs 6 Mk III, 2 Broods, cycle 200 | 51% → 60% |
| Arbiter Mk III vs 6 Broods, cycle 200 | 88% → 94% |
| Bulwark Mk II vs 6, cycle 150 | 57% → 61% |
| Leviathan Mk IV vs 8 Mk IV, cycle 250 | 36% → 37% |

Nothing changes before cycle 110. In the war without the player the fallen shares stay within
3 points on every network.

Tried on the way, for the first fight: every eighth round alone gave 10%, 1 hull alone 12%, mites
at a quarter damage 19%, one mite at a time 14%. Every tenth round with 1.1 hulls gave 30%, but
leaves a 20-round fight only two waves of mites. Targeting did not help: counting Broods or mites
nearer or farther moved the fight by 2 points at most.

### Two black-hats

Over the first 60 cycles about one occupied subnet in nine holds two black-hats, and three are
rare. Enemy tactics left the starting rig a 26% chance against a pair. A black-hat now has 70 hull
(`kBlackHatHull`, was 80) and 5 firewall (was 15); its guns, speed and tactics stay.

`tools/balance/black_hat_fight.cpp` (400 seeds, Brood packs above → this rule):

| Fight | Rig won |
|---|---|
| Starting rig vs 1 | 100% → 100% |
| Starting rig vs 2 | 26% → 56% |
| Starting rig vs 3 | 0% → 0.2% |
| Bulwark Mk II vs 4 | 36% → 81% |
| Bulwark Mk II vs Vex Corrin | 1% → 4% |
| Bulwark Mk III vs Vex Corrin | 88% → 92% |

Vex and his bodyguards keep their hull. The bodyguards wear the same firewall as other black-hats,
so his fight eases a little too. In the war without the player the fallen shares drop by up to 5
points on the small networks and 2 on Standard.

Tried on the way, for the starting rig vs 2: 70 hull alone gave 38%, 5 firewall alone 42%, no
evasion 38%. Standing off at the full reach of its guns (was 75%) gave 70%, but 95% gave 35% and
105% gave 25%, so that number would not hold.

### Bombarders

A Bombarder was the easiest late strain for a rig that dodged and the hardest for one that did not:
a Mk II Bulwark beat six Purgers with two of them 82% of the time on autopilot, 5% if it ignored
the marks. A dodged Bombarder did no harm at all. Its shells now do 14 damage each (was 22), and it
carries a purge spike (range 4.5) for what is too close to shell.

`strain_fight` takes `DODGE=0.4`: the autopilot steers clear of the marks in that share of rounds.
400 seeds, Two black-hats above → this rule:

| Fight | Dodges every round | 40% of rounds | Never |
|---|---|---|---|
| Bulwark Mk II vs 6, 2 Bombarders, cycle 150 | 82% → 69% | 32% → 50% | 5% → 37% |
| Bulwark Mk II vs 4, 2 Bombarders, cycle 150 | 99% → 100% | 90% → 99% | 77% → 99% |
| Arbiter Mk III vs 6 Mk III, 2 Bombarders, cycle 200 | 95% → 62% | 29% → 29% | 2% → 9% |
| Arbiter Mk III vs 6 Bombarders, cycle 200 | 100% → 100% | 81% → 95% | 0% → 99% |
| Leviathan Mk IV vs 8 Mk IV, 2 Bombarders, cycle 250 | 80% → 38% | 15% → 11% | 2% → 1% |
| Bulwark Mk II vs 6, cycle 150 | 61% → 57% | 49% → 52% | 43% → 51% |
| Leviathan Mk IV vs 8 Mk IV, cycle 250 | 37% → 29% | 24% → 23% | 19% → 20% |

The cycle's mix holds Bombarders from cycle 150, so the other fights of `strain_grid.sh` at cycle
200 lose 2 to 5 points. The war without the player does not change: off-screen fights use the
strain's attack, not its guns.

Tried on the way, for the first fight (every round / never): 12 damage alone gave 95% / 77%, a
second gun with a Lancer's reach 26% / 8%, a missile salvo 16% / 1%, the spike with 22 damage
50% / 5%.

### Late Cruisers

Two Cruisers made a pack of six a little easier for a Mk II Bulwark at cycle 150 and much harder for
a Mk III Arbiter at cycle 200. Every Cruiser in a pack hit from its first round, from any side and
out of reach, and each mark added 30% to the salvo: with four of them the Arbiter lost all 400
fights in 13 rounds. Two changes, both on the salvo:

- **It fires only ahead**, 26 degrees either way (0.45, a Lancer's arc; it was all round). A
  Cruiser turns 0.9 a round, slower than any rig, so you can get on its flank. The battle view
  draws its wedge as it does for a Lancer.
- **A mark adds 20% damage** (`WeaponSpec::perMark`; 30% for every other gun; 10% since "Mk IV
  packs" below). A Mk III salvo does
  14 (was 16), a Mk IV 16 (was 19). A Mk I still does 10.

Fight probe (400 seeds, Bombarders above → this rule; rounds in brackets):

| Fight | Rig won |
|---|---|
| Arbiter Mk III vs 6 Mk III, 2 Cruisers, cycle 200 | 23% (20) → 46% (27) |
| Arbiter Mk III vs 6 Mk III, 4 Cruisers, cycle 200 | 0% (13) → 41% (28) |
| Arbiter Mk III vs 6 Mk III Cruisers, cycle 200 | 0% (8) → 0% (13) |
| Arbiter Mk III vs 6 Cruisers, cycle 200 | 75% (41) → 100% (34) |
| Leviathan Mk IV vs 8 Mk IV, 2 Cruisers, cycle 250 | 4% (14) → 18% (21) |
| Leviathan Mk IV vs 8 Mk III, 2 Cruisers, cycle 250 | 59% (30) → 80% (31) |
| Bulwark Mk II vs 6, 2 Cruisers, cycle 150 | 61% (48) → 74% (34) |

Two plain swarms in the Mk III pack leave the Arbiter 39%. The other fights of `strain_grid.sh`
move by up to 7 points, most by 3 or less. The war without the player does not change.

Tried on the way, for the Arbiter vs 2 and 4 Cruisers and the Bulwark vs 2: the arc alone gave 33%,
15% and 74%; 9 damage at every mark with the arc 46%, 41% and 83%, too easy at cycle 150. A range
of 12, less hull, less firewall and another stand-off distance left the four-Cruiser fight under
2%.

### Mk II packs

Two Husks or two Broods in a pack of six still beat the Mk II Bulwark four times in five. Its guns
took too long to get through them: a Husk soaked up fire while the rest shot, and a Brood lived
to compile more mites.

- **The Husk** has 1.3 swarm hulls (was 1.7) and a firewall of 10 (was 20). It is still the slowest
  close fighter with the most hull.
- **The Brood** has 0.75 swarm hulls (was 1). Its mites do not change.

Fight probe (400 seeds, Late Cruisers above → this rule):

| Fight | Rig won |
|---|---|
| Bulwark Mk II vs 6, 2 Husks, cycle 150 | 19% → 41% |
| Bulwark Mk II vs 6, 2 Broods, cycle 150 | 20% → 39% |
| Bulwark Mk II vs 6, 4 Husks, cycle 150 | 0% → 11% |
| Bulwark Mk II vs 6, 4 Broods, cycle 150 | 1% → 19% |
| Bulwark Mk II vs 5, 2 Husks, cycle 150 | 72% → 92% |
| Bulwark Mk II vs 5, 2 Broods, cycle 150 | 73% → 91% |
| Bulwark Mk II vs 6, cycle 150 | 57% → 63% |
| Start rig vs 3, 1 Husk, cycle 50 | 27% → 42% |
| Arbiter Mk III vs 6 Mk III, 2 Husks, cycle 200 | 47% → 59% |
| Arbiter Mk III vs 6 Mk III, 2 Broods, cycle 200 | 61% → 75% |
| Leviathan Mk IV vs 8 Mk IV, cycle 250 | 32% → 33% |

The other fights of `strain_grid.sh` gain 9 points at most, because the cycle's draw puts Husks and
Broods in them too. Two plain swarms in the Bulwark's pack leave it 51%, two Hexes 36%. In the war
without the player the fallen shares stay within 3 points on every network.

Tried on the way, for the 2-Husk fight: 1.4 hulls alone gave 27%, no firewall alone 32%, a slower
Husk (2.2) 25%. For the 2-Brood fight: a mite every tenth round gave 30%, one mite at a time 28%,
no firewall 29%. A purge spike of 9 (now 10) took them to 36% and 32%, but raised two plain swarms
from 47% to 66%.

### Mk IV packs

Eight Mk IV Purgers of the usual mix beat a Mk IV Leviathan two times in three, but eight plain Mk IV
swarms lost to it 67% of the time. The special guns made the difference: each mark added 30% to
them too, so a Mk IV lance hit for 38 from out of reach. A mark now adds less to those guns
(`WeaponSpec::perMark`). Mk I packs and the rigs' own guns do not change.

| Gun | Damage a mark | At Mk I | At Mk IV |
|---|---|---|---|
| Purge spike | 30% | 10 | 19 |
| Purge lance | 30% → 20% | 20 | 38 → 32 |
| Hex spike | 30% → 20% | 9 | 17 → 14 |
| Purge shell | 30% → 20% | 14 | 27 → 22 |
| Missile salvo | 20% → 10% | 10 | 16 → 13 |

Fight probe (400 seeds, Mk II packs above → this rule):

| Fight | Rig won |
|---|---|
| Leviathan Mk IV vs 8 Mk IV, cycle 250 | 33% → 48% |
| the same, 2 Lancers | 24% → 47% |
| the same, 2 Cruisers | 21% → 43% |
| the same, 2 Hexes | 32% → 48% |
| the same, 2 Bombarders | 42% → 57% |
| the same, 4 Cruisers | 11% → 46% |
| Leviathan Mk IV vs 9 Mk IV, cycle 250 | 19% → 27% |
| Leviathan Mk IV vs 8 Mk III, cycle 250 | 90% → 94% |
| Arbiter Mk III vs 6 Mk III, cycle 200 | 56% → 65% |
| Arbiter Mk III vs 6 Mk III, 2 Cruisers, cycle 200 | 52% → 74% |
| Arbiter Mk III vs 6 Mk III, 2 Lancers, cycle 200 | 41% → 58% |
| Arbiter Mk III vs 6 Mk III Cruisers, cycle 200 | 0% → 38% |

Fights against Mk I packs and the war without the player do not change.

Tried on the way, for the Leviathan vs the usual mix: 25% a mark on every Purger gun gave 46%, but
raised eight plain swarms to 85% and left two Cruisers at 26%. 10% hull a mark (now 15%) gave 51%
and took the plain swarms to 88%. Less on the lance alone gave 40%.

### Big rigs in the rifts

A maxed Mk IV Leviathan rates SS, and at cycle 150 the war moves new rifts up a grade from there,
to SSS. It cleared none of 30. The table in "the steep top grades" gives it 7. The energy rules
made the difference: after that table, a gun's cost went up by 1 energy a mark, and a core of the
rig's own mark no longer feeds the big chassis. An Arbiter's guns run at 60% and a Leviathan's
at 64%. The fights have been tuned on those rates since, but the rifts had not been measured again.

A rift now charges a rig a quarter of its shortfall (`kRiftShortfall`, `riftFireRate()`): the
Arbiter's guns fire at 90% there and the Leviathan's at 91%. Corruption's cut to the core counts in
full, as before. The tip on "guns at 64%" in the Rig tab gives the rift's rate too. Battles do not
change, and each rig below keeps its grade, so it meets the same rifts as before.

Autopilot, 30 seeds a grade (standard rifts, before → now where it moved):

| Rig | Power | Grade | D | C | B | A | S | SS | SSS |
|---|---|---|---|---|---|---|---|---|---|
| starting | 1.00 | D | 26 | 13 | 7 | 0 | 0 | 0 | 0 |
| Mk II Bulwark | 1.68 → 1.80 | A | 30 | 30 | 30 | 27 → 29 | 0 → 1 | 0 | 0 |
| Mk III Arbiter | 1.76 → 2.24 | A | 30 | 30 | 30 | 30 | 8 → 16 | 0 | 0 |
| Mk IV Leviathan | 2.56 → 3.17 | S | 30 | 30 | 30 | 30 | 27 → 30 | 1 → 14 | 0 |
| the same, maxed | 3.49 → 4.31 | SS | 30 | 30 | 30 | 30 | 30 | 29 → 30 | 0 → 8 |

Carrier rifts, 60 seeds:

| Rig | A | S | SS | SSS |
|---|---|---|---|---|
| Mk II Bulwark | 63% → 80% | 0% | 0% | 0% |
| Mk III Arbiter | 90% → 97% | 0% → 15% | 0% | 0% |
| Mk IV Leviathan | 100% | 52% → 85% | 0% → 15% | 0% |
| the same, maxed | 100% | 98% → 100% | 50% → 78% | 0% → 43% |

Tried on the way: half the shortfall gave the maxed Leviathan 7% at SSS and the plain one 33% at
SS. No shortfall at all gave 25% and 55%, and a rig would not need its core in a rift. More core
output for the two chassis (5 for the Arbiter, 9 for the Leviathan) gave 20% and 50%, but moved the
Leviathan's fight with eight Mk IV Purgers from 46% to 62%.

### Trade and big holds

`tools/balance/income.cpp` prices what a stop at each hub offers, in credits a cycle of travel
(40 seeds, the war running without the player). A market priced its goods against 60 units of
stock, so one 40-unit load closed most of the gap between two hubs. A Hauler's 110 units earned
little more than a Pathfinder's 40, and either earned about half of what one delivery pays.

Markets are now twice as deep (`kMarketDepth`, `deepenMarkets()`): the stock and the level it is
priced against double together, so prices start where they did and a load moves them half as
far. What hubs make and use a cycle has not changed. Median pay a cycle for the best trade
within 8 cycles of a hub, against 415 to 550 for a delivery:

| Hold | Credits to spend | Cycle 25 | Cycle 50 | Cycle 100 |
|---|---|---|---|---|
| 40 | 1,500 | 200 → 246 | 189 → 260 | 189 → 240 |
| 60 | 4,000 | 225 → 353 | 225 → 374 | 225 → 328 |
| 110 | 12,000 | 237 → 413 | 237 → 452 | 237 → 434 |

A delivery takes 4 to 12 units of hold, so a trader carries both.

- **Hub projects** feed on the share of a full store, so `kFullStore` doubled as well (48 to 96).
  Hubs change projects 3.2 times in 200 cycles (2.7 before), because AI Rangers carry more:
  their trade profit rises from 2,600 to 4,800 each.
- **The war** without the player holds: fallen shares move by 3 points or less on every network
  size, and the Mesh falls in 16 games of 20 on the test network (18 before), 9 on Small (8).
- **Short hops** stayed thin after this change: at cycle 50, 60% of hubs had no cargo worth 20
  credits a cycle one jump away (65% before). "Short hops" below has the fix.
- **Save version 19** marks the change. An older save loads with its stock doubled at the same
  prices.

### Smuggling pay

A smuggling run posts about twice what a delivery does. `tools/balance/smuggling.cpp` flies each
posted job to its end (60 networks, the war running without the player, 4,000 credits in hand)
and counts what is left after scans and fines.

A rig in flight was never scanned, and a plotted route orders its next jump as it passes through
a subnet, so a routed run met one scan, at its last stop. The same run flown jump by jump met one
at each guarded stop. That scan was 12% a daemon up to 40%, and security has four daemons in most
subnets on the way by cycle 100: smuggling started out ahead of deliveries and ended behind.

Now each guarded subnet on the way scans once, passing through or stopping, at `kScanPerDaemon`
(4%) a daemon up to `kScanLimit` (12%). Net credits a cycle, fines counted:

| Cycle | Delivery | Smuggling before, routed | Before, jump by jump | Now | Caught now |
|---|---|---|---|---|---|
| 0 | 498 | 731 | 606 | 800 | 9% |
| 25 | 425 | 529 | 142 | 545 | 27% |
| 50 | 460 | 441 | 87 | 622 | 21% |
| 100 | 343 | 225 | -454 | 283 | 44% |
| 150 | 425 | 279 | -102 | 503 | 25% |

- **Routes count.** The odds add up by the subnet, so a run past four guarded ones (cycle 100,
  where the jobs still open are 8 cycles long) loses to a delivery. A short run, or a way around
  the daemons, beats one. Six jobs make up the cycle 100 row, so read it as a rough figure.
- **Standing** is the other price: a run costs about 3.5 points, where a delivery earns 3.
- **The war** without the player does not change: `network_size` prints the same figures.

### Short hops

A hub buys nothing it makes, and two links in three join hubs of one faction, which make the
same goods. Four factions of five make firmware. In 57% of one-jump trips the seller made
nothing the buyer would take. AI Rangers closed the rest: they trade one jump out, and they
carried on down to 4 credits a unit. With the Rangers taken out, short trade held for the whole
war.

- **Local goods** (`addSpecialties()`): in a new network, a hub whose goods its neighbours all
  make takes up one more, which none of them makes and a newcomer's standing lets the player buy.
  Hubs with a good of their own one jump around rise from 15% to 78%. The rest have neighbours
  who make every good on offer to a newcomer.
- **Choosy Rangers** (`kRangerMargin`): an AI Ranger carries a cargo for half its price or more
  in profit, a project's appeal counted. They earn more this way: 12,400 credits of trade
  profit each by cycle 200, against 7,200.

Median credits a cycle from `tools/balance/income.cpp 40` (40 units of hold, 1,500 credits), and
the share of hubs with no cargo worth 20 credits a cycle one jump away:

| Cycle | One jump, before | Now | No cargo, before | Now | Within 8 cycles, before | Now |
|---|---|---|---|---|---|---|
| 0 | 126 | 266 | 35% | 7% | 221 | 284 |
| 25 | 9 | 192 | 56% | 12% | 246 | 306 |
| 50 | 3 | 154 | 60% | 17% | 260 | 322 |
| 100 | 0 | 141 | 68% | 24% | 240 | 325 |
| 150 | 0 | 85 | 80% | 35% | 200 | 247 |

- **Big holds** gain on long hauls: 110 units and 12,000 credits make 559 a cycle at cycle 50
  (452 before), about what a delivery posts (575).
- **Hub projects** finish more often, since hubs sit nearer to makers: each Ranger has 4.9 builds
  by cycle 200 (2.0 before).
- **The war** without the player holds: fallen shares move by 3 points or less on every network
  size. The Mesh falls in 15 games of 20 on the test network (16 before) and in 9 on Small (9).
- **Smuggling** keeps its lead over deliveries at cycles 0, 25, 50 and 150. At cycle 100, with 12
  jobs in the sample, it falls to 95 a cycle against 388.
- **Older saves** keep the goods their hubs make. Their Rangers turn choosy.

## Sorties

A sortie is a live flight inside one subnet, with the rift's controls. The subnet panel's FLY IN
button starts it: the rig must be in the subnet, no hostile may share it, and the subnet must be
neither deep nor quarantined. A subnet can be flown again 8 cycles later (`kSortieRefill`). The rules live in
`src/sim/sortie.{h,cpp}` and `sortie_sector.cpp`, on the flight code rifts use (`flight.h`).

- **The sector** is a floor of 120 by 80 units with walls, a landmark for each server, and packet
  clusters of 4 units or more, 30 units or more from the gate. It holds up to 20 units of the
  subnet's real packet field, and 2 more a grade. Loose salvage tops a poorer floor up to 12, in the
  same common kinds everywhere. Fog covers what the rig has not come within 14 units of.
- **Towing.** Flying over a cluster hooks it. A rig tows three at most, and each takes 12% off its
  speed. A hit on the hull shakes the last one loose. The gate loads them into the hold.
- **Alert** climbs a level each 30 seconds, up to 5, then a pack comes each 20 seconds. Packs at
  grade 0: 3 drones; 3 and a sentinel; 5 and a sentinel; 4 and two sentinels; 4 and a Warden; after
  that 4 and two sentinels. Each grade adds a drone and a sentinel to a pack, and past grade 0 one
  sentinel more. Half the clusters have a turret, and every second grade guards one more.
- **Grade** is infection × 4, plus the dug-in level, plus one per 150 cycles of war, plus up to 3
  for nearness to the Deep Subnet, 0 to 8. Fields near it hold the dearest salvage, so the best pay
  comes with danger. The rig does not count, so a better rig makes flights easier. The panel shows
  the rifts' risk word.
- **Leaving.** 1.5 seconds in the gate cost nothing. Jacking out loses the clusters in tow and a
  tenth of the hull. A crash restores the last snapshot and leaves the field as it was. The flight
  ends the cycle.
- **The foundry** (Iron-Nodes subnets). Docking at its pad starts 45 seconds of work and raises the
  alert by one. It works with the rig within 12 units, and packs go for it. While it works, packs
  bring one extra sentinel every second grade, no more. Its hull grows with the daemons' hits and by
  half its base for each grade. A finished part goes to the nearest hub with a project (12 units and
  3 standing) or into the rig (its most worn part like new and a quarter of the hull). Both take 5
  points off the subnet's infection.
- **Saves** are version 20: the cycle each subnet was last flown, and a part still to be given.

`tools/balance/sortie_pay.cpp 100`: a new pilot's rig on autopilot, salvage at its best buyer, a
crash counted as nothing. A front subnet is the one nearest the Deep Subnet.

| Flight | Infection | Grade | Median pay | Crashes | Hull left | Seconds | Foundry built |
|---|---|---|---|---|---|---|---|
| Rim, no field | 0% | 0 | 246 | 0% | 100% | 69 | |
| Front, no field | 0% | 3 | 249 | 4% | 59% | 75 | |
| Rim, field | 0% | 0 | 425 | 0% | 100% | 75 | |
| Rim, field | 50% | 2 | 492 | 0% | 74% | 90 | |
| Middle, field | 0% | 2 | 829 | 3% | 75% | 88 | |
| Middle, field | 25% | 3 | 841 | 12% | 43% | 87 | |
| Front, field | 0% | 3 | 1,128 | 8% | 37% | 87 | |
| Front, field | 25% | 4 | 1,012 | 12% | 27% | 78 | |
| Front, field | 50% | 5 | 617 | 30% | 11% | 60 | |
| Front, field | 75% | 6 | 0 | 52% | 0% | 54 | |
| Rim, foundry | 0% | 0 | 407 | 0% | 100% | 125 | 100% |
| Rim, foundry | 75% | 3 | 252 | 10% | 37% | 95 | 57% |
| Front, foundry | 0% | 3 | 684 | 5% | 44% | 102 | 67% |

A delivery makes 575 a cycle and CAPTURE 90 to 200. The part comes on top of the pay: 408 credits
of goods for the hub's project, or 36 credits of hull work and one part like new. The autopilot
flies straight lines and knows the walls, so a player takes longer than these times. Before
nearness counted, the best pay came at the front's grades 1 to 4, where a new pilot never crashed.
