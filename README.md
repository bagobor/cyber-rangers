# Cyber Rangers

A turn-based cyberspace sandbox: you fly a Ranger rig through the Hypernet, trade data between
servers and fight the Purger swarms that pour out of the Deep Subnet. AI Rangers, black-hat
pirates and Coalition security fight, trade and climb the leaderboard on their own, turn by turn.

The game design is [docs/GDD.md](docs/GDD.md); how it is built and what comes next is
[docs/DESIGN.md](docs/DESIGN.md).

**Play it in the browser:** [bagobor.github.io/cyber-rangers](https://bagobor.github.io/cyber-rangers/).
It draws with WebGPU where the browser has it and falls back to WebGL 2 elsewhere, so a
current Chrome, Edge, Firefox or Safari runs it on Windows, macOS and Linux.
Phones and tablets work too, held sideways: tap to click, drag to pan, pinch to zoom, and hold
a subnet to fly there. In a rift two virtual sticks appear where your thumbs land: the left
flies the rig, the right aims the guns and fires once you push it past a third of its reach.
Saves stay in the browser.

![The network map at cycle 25](docs/map.png)

## What works

- A generated network of five factions and servers with their own markets: Small (up to 22
  subnets), Standard (32) or Large (46), under Low, Standard or High Purger pressure.
- Exploration: you start knowing your home subnet, its neighbours and the Deep Subnet. Each
  subnet you reach puts its neighbours on your charts (two jumps out with a Ping-Radar), and
  you learn a subnet's servers only by flying there. Jobs and rift signals chart where they
  point. Routes follow charted subnets only. A faint radar sweep, a beam and a tag mark your rig, and an arrow on
  the map's edge points to it when it is out of view.
- Trading: 8 data goods, prices that follow stock, contraband at darknet relays.
- Tech tiers and development: every market runs at tier 1 (outpost), 2 (town) or 3 (core).
  Outposts make plain goods and want advanced ones; cores the other way round. Each hub works
  through a development tree, one project at a time. The two goods a project needs are what
  the hub wants most, and selling them there speeds it up. A finished project raises the tier
  or makes the hub produce more of one good; a core that goes short slips back to a town.
  AI Rangers build too: they plan trades around projects. Supply a quarter of a project's
  goods, you or any Ranger, and the admins pay a bonus and credit you with it. Visited subnets show each
  market's tier and what it makes and wants; hover a market in the subnet panel for its
  prices from your last visit.
- Lost packets: data cubes drift round some subnets, and deleted swarms and black-hats leave
  debris. Press CAPTURE there (it undocks the rig) to pull a few a cycle into the hold as raw
  salvage: header scrap, orphan keys, firmware shards and ghost frames. Each kind of server
  pays for different salvage, and R&D Sandboxes analyse shards and ghost frames into research.
- Jumps along links, one cycle per turn, and routes to any subnet: the rig flies the shortest
  open path jump by jump and stops when hostiles show up on a stop. AI Rangers trade and hunt;
  swarms infect and quarantine subnets; fleets and Rangers liberate them. The NetFeed reports it.
- Purger offensives: swarms hold the ground they took and mass for one or two announced
  offensives at a time. Hosts grow with the war, from 3 swarms to as many as 12, and late hosts
  gather from two jumps away; the Coalition rushes daemons to a big host's target. The map
  draws an arrow from the staging subnet to the target, a red ring round the target and a
  countdown, so you pick the fight that matters. A subnet you liberate stays patched for 12
  cycles and gains a Coalition daemon; daemons slow infection, so fleets and AI hunters can
  hold the odd lone raider.
- Purger strains: plain swarms and quick leeches from the start, then armoured husks,
  long-range lancers, hex swarms that strip firewalls, and broods that compile mites in the
  middle of a fight. Late in the war come missile cruisers, whose homing salvos outrange
  your guns, and bombarders, whose shells land a round later on a mark you can steer clear
  of. Each has its own look, bounty and way to beat it.
- Battles: when hostiles engage you in a subnet, the fight plays in rounds on a clock, one
  after another. It opens paused: order a move, lock a target, switch mounts, then resume.
  Pause at any moment to change orders, or step one round at a time. Three attack suites with
  their own ranges, a firewall, and mounts that wear out and cost credits to patch. The arena
  shows whom each hostile is after, your weapon ranges and what they reach, and your ships'
  courses; ships steer in curves. Each hull type turns at its own rate, the engines add to it,
  and a turn costs way. Icebreakers and frag packets fire only within an arc off the nose, so
  you turn to bring them to bear or back off on thrusters with the guns kept on the enemy.
  Each Purger strain fights its own way: swarms flank out of your arcs and press in as a pack,
  Lancers, Cruisers and Bombarders stand off where they outrange you, Hex code goes for your
  firewall, and a pack finishes whoever is hurt. Packs deploy with the close-in strains in
  front and the ranged ones behind, then spread round their target so one frag packet
  catches only one of them.
  Swarms left alone in a subnet dig in: a mark stronger every 10 cycles, to Mk IV, and more
  of them.
- Rig fitting: six chassis, an energy core whose mark the chassis caps (it powers the firewall
  and every shot), attack suites and core modules in three marks, Zero-Day Relics.
  Hub shops sell their faction's tech, darknet relays run a black market, and Cyber-Clinics
  purge the corruption Purgers leave, sell combat stims and recompile your OS. Corruption
  wears every ship system down in steps, from 1% at 10% corruption to 36% at full, and
  the rig glitches on screen while it carries it.
- Contracts: deliveries, smuggling runs and bounties on job boards that AI Rangers use too, paid
  more at higher-tier hubs and confirmed on screen the moment they complete, and
  console text quests: branching text adventures written as plain-text files in `data/quests`.
- Zero-Day Rifts: unstable pockets that open in subnets for a few cycles. Dive in and the game
  turns into a real-time top-down arena shooter: waves of rogue security daemons, a Warden in
  the deeper ones, data shards to collect, a cache with a Zero-Day Relic or a high-mark module
  behind the exit, and a collapse clock. Each rift has a grade from F to SSS. New rifts open
  near your rig grade (your guns, hull and firewall), and the war pushes them higher as it
  goes on. The subnet panel rates each one easy, fair, hard or deadly for your rig. A higher
  grade means tougher daemons, more waves and Wardens, more shards and a richer cache: relic
  odds, Mk III modules, credits, and both a relic and a module from S up. The final boss holds
  80% of the shards and the cache behind a shield worth 40% of its hull, which reboots after
  a break and regrows when you let it be. Delete it and every shard flies to your rig; leave early and
  its hoard stays behind. A rift summary waits on the map when you come out.
- Carrier rifts: three rifts in ten hold a Carrier, a mothership behind two shield layers that
  reboot after a break and regrow when you let them be. In turn it launches a wave of drones,
  fires a ring of shots, sends out a shockwave you dodge through one of its gaps, and looses
  waves of homing rockets that swing round to hit you from behind and the sides; shoot them
  down. They pay half the shards
  and no relic, but the Carrier's bay holds carrier cores. An R&D Sandbox's prototype lab turns
  cores into blueprints for Mk IV attack suites, energy cores and modules and the six-mount
  Leviathan chassis, which no hub sells; its prototype bay then builds them. Lab research takes
  cycles, one project at a time; paying half a project's price adds 10% to the lab's pace, and
  boosts stack. The lab also researches five tiers of quarantine scrubbing (5% to 80% faster
  cleaning where your rig helps).
- The end of the war: swarms you delete drop Purger code fragments, and R&D Sandboxes buy them,
  publish what they find and overclock your gear. The research compiles a handshake protocol
  for Warden Prime, the Purger hive kernel in the Deep Subnet. Delete it by force, or broadcast
  the handshake and choose: send the swarms home or delete the kernel while its ports are open.
  A darknet trace on Vex Corrin, the black-hat broker behind the escalation, decides the best
  ending. Leave the war alone and the Mesh falls. Every ending shows a final score.
- Ranger skills: fights, trade, jobs, rifts and the war earn experience; each level is a point
  for Targeting, Evasion, Systems Engineering, Market-Ops, Social Engineering or Botnet Command,
  which brings botnet drones into your battles. Some console quests offer a choice only a
  skilled Ranger gets.
- Wingmen: Ranger Nodes post Rangers for hire. A wingman costs a signing fee and a wage every
  cycle, flies and docks with you, fights on your side, fires at your target and keeps a range
  that suits its temper. Its bounties are yours. Botnet Command makes room for up to three.
- Dock snapshots: a crash restores your rig and credits from the last dock whose subnet is
  still clean. The whole hold (goods, salvage, packages, code fragments) and the experience
  toward the next level are lost.
- Faction standing: each faction counts you Hostile, Wary, Neutral, Friendly or Trusted.
  Console jobs move it most, then contracts, liberations and hub projects; smuggling and
  failed jobs lower it. At a faction's hubs it decides the best gear and goods you may buy
  (never above the hub's tier), what jobs pay and a discount on patching.
- Crypto-Exchanges: a deposit that earns interest and survives a crash, a loan sized by your
  level that turns costly once overdue, and three tokens to trade: MeshBond follows the war,
  Q-Futures bet against it, HypeCoin pumps and dumps. The score counts your net worth.
- Campaigns: a title screen, a new-game screen (your Ranger handle, the network seed, its size
  and the Purger pressure), save and load in three slots plus a quick save, and an autosave
  after every cycle.
- Effects from fxforge where shots land, swarms die, rigs crash and subnets come back. In a
  battle each weapon flies its own way: the icebreaker strikes as a flickering beam, frag
  packets lob in threes, logic-bombs curve in on a long trail and Purger spikes crackle across.
  A firewall that soaks a hit shows a honeycomb that ripples out from where the shot met it,
  and hull damage spills pixels, glyphs and scanlines in the weapon's colour.

![A battle in Fyrmox: two Rangers and four security daemons against five swarms](docs/battle.png)

## Build

You need CMake 3.28+, Ninja, a C++20 compiler and Vulkan (MoltenVK on macOS). CMake fetches
fxforge, gamegui, vsd-render, slang-effects and the Slang SDK at pinned commits.

```bash
cmake -S . -B build/game -G Ninja -DCMAKE_BUILD_TYPE=Release
```

```bash
ninja -C build/game
```

The simulation and its tests build alone, without Vulkan:

```bash
cmake -S . -B build/sim -G Ninja -DCR_BUILD_GAME=OFF && ninja -C build/sim && ./build/sim/crsim_tests
```

### Browser build

The browser version compiles the same game with Emscripten and draws with WebGPU
(`web/src`: a scene renderer that matches the native look, and a gamegui device). When the
browser has no WebGPU, or `requestAdapter` gives no adapter (Chrome and Firefox on Linux), the
game draws the same frames with WebGL 2: `scene_renderer_gl.cpp` and `gui_device_gl.cpp` run
GLSL ports of the WGSL shaders, and `scene_plan.cpp` decides what both renderers draw. Add
`?renderer=webgl` to the page's address to try the fallback in a browser that has WebGPU. You
need Emscripten 7 and Ninja:

```bash
./web/build.sh
```

The page lands in `build/web/site`; serve that folder over HTTP and open it. The game data
ships as `cyber_rangers.data`, and saves go to IndexedDB. On a phone the page draws the desktop
layout smaller, down to 1240 by 572 window units, and turns touches into the game's mouse
(`src/game/game_touch.cpp`). A GitHub workflow
(`.github/workflows/pages.yml`) builds it on every push and publishes `main` to GitHub Pages.

#### Cloud saves

A player who signs in with Google on the title screen keeps a copy of every save slot in
Firestore, at `users/{uid}/saves/{slot}`, and finds the campaign in any other browser where they
sign in. `web/cloud.js` does the work: it sends a slot a few seconds after the game saves it (or
at once when the page hides). On sign-in it compares each slot's local copy with the cloud's and
keeps the longer game, the one at the higher cycle, on both sides; at the same cycle the newer
save wins. A fresh campaign never replaces an old one this way, though a fresh campaign played
while signed in does overwrite the cloud copy as it saves; the old campaign comes back up the
next time its own browser signs in. The game still plays from IndexedDB, so it runs the same
signed out or offline.

The game uses the Firebase project `cyber-rangers`: `web/firebase-config.js` names it, and
`firebase.json` holds its Firestore and Google sign-in setup. Empty the `apiKey` in the config
to turn cloud saves off. `firestore.rules` lets each player read and write their own five slots
and nothing else; deploy a change to it with `firebase deploy --only firestore`.

The sign-in button is Google's own (Google Identity Services), drawn from the project's OAuth web
client (`googleClientId` in the config); `web/cloud.js` hands its ID token to Firebase with
`signInWithCredential`. Firebase's own popup runs on `cyber-rangers.firebaseapp.com`, and phones
keep that site's storage apart from the game's, so there it failed with "missing initial state";
the page falls back to it only when Google's script doesn't load. The OAuth client's authorized
JavaScript origins (Google Cloud console, Google Auth Platform, Clients) must list every site the
game runs on: `https://bagobor.github.io` and `http://localhost:8745` today.

Google sign-in shows `cyber-rangers-support@googlegroups.com` as the support address. Sign-in
works on the domains listed in the Firebase console (Authentication, Settings, Authorized
domains): `bagobor.github.io` and `localhost`. A LAN address such as `192.168.0.208` can't sign
in, so test cloud saves on localhost.

Sign in with Apple can join later through the same Authentication page; it needs an Apple
Developer membership.

## Play

```bash
./build/game/cyber_rangers
```

The game opens on the title screen: CONTINUE loads the newest save, NEW CAMPAIGN asks for a
handle (RANDOM picks one), a seed, the network size and the Purger pressure.

![The new-campaign screen](docs/newgame.png)

Esc on the map opens the menu: resume, save to a slot, load, start a new campaign or quit to
the title. F5 saves to the quick save slot and F9 loads it. The game autosaves after every
order on the map and every cycle, after a battle, a rift run or a console job, and when you quit. Saves live in
`~/Library/Application Support/Cyber Rangers/saves` on macOS, `%APPDATA%\Cyber Rangers\saves`
on Windows and `~/.local/share/cyber-rangers/saves` on Linux; `--saves DIR` picks another
folder. A battle, rift or console job in progress is not saved: save on the map. A battle that
was about to start when you saved starts again after loading.

| Input | Action |
|---|---|
| Point at a subnet | A card with its owner, status, who is there and how far it is |
| Click a subnet | Select it |
| Double-click a subnet | Fly there: the cycles end by themselves until the rig lands. A click, Space or Esc pauses the flight, and a fight stops it |
| Right-click a linked subnet | Plot a jump (or the JUMP HERE button) |
| Right-click a far subnet | Plot a route (or the PLOT ROUTE button); CANCEL ROUTE stops it |
| Space | End the turn |
| Drag (left or middle button), or hold WASD or the arrows | Pan |
| Wheel | Zoom |
| F | Frame the charted network (a game starts centred on your rig; the view follows new charts on its own) |
| K | Open the Ranger panel: level, experience and skills |
| Esc | Open the menu: save, load, new campaign, quit to the title |
| F5, F9 | Quick save, quick load |

Dock at a hub to open its market, shop, job board and your rig; a darknet relay has a black
market and its own jobs (and a trace on Vex Corrin once R&D names him), a clinic its services,
an R&D Sandbox its research, fragment buying and overclocking, a Ranger Node its board of
wingmen for hire, and a Crypto-Exchange its bank and tokens. The tabs at the top of the docked panel switch between them, and the wheel
scrolls a long shop. Undocked in a subnet with Purgers (or black-hats looking for a score), the
next turn starts a battle:

| Input | Action |
|---|---|
| Space | Pause or resume the fight; when it is over, back to the network |
| Click the arena | Fly there: a standing order, one round's speed at a time (HOLD drops it) |
| Click a hostile, or its row | Lock it as the target |
| Drag (left or middle button), or hold the arrows | Pan |
| Wheel | Zoom |
| F | Frame the arena |
| Enter | Step: play one round while paused |
| X | Speed 1x or 2x |
| A | Autopilot on or off: the AI flies your rig every round |
| ON / OFF | Switch a mount off to spare it |
| H | Broadcast the handshake (with it loaded, in a fight with Warden Prime) |

After the handshake a dialog asks what to do with Warden Prime: R sends the swarms home, T
deletes it. When the war is over the final score comes up, and N opens the new-campaign
screen.

A console job opens a console over the map:

| Input | Action |
|---|---|
| Click a choice, or 1 to 9 | Take it |
| Esc | Jack out (the job fails) |
| Enter | Close the console when the run is over |

A stack of rings over a subnet marks a Zero-Day Rift, coloured by its grade (grey F through
violet to gold SSS). Fly there and press JACK IN in the subnet panel:

| Input | Action |
|---|---|
| WASD, arrows | Move |
| Mouse | Aim |
| Left button | Fire laser-icebreakers and fragmentation packets |
| Right button, Space | Fire logic-bombs |
| P | Autopilot on or off |
| Esc | Jack out (keep the shards, lose a tenth of the hull); after the win, leave with everything |
| Enter | Back to the network at once when the run is over |

FLY IN in the subnet panel takes your rig into a live flight through the subnet, with the rift's
controls. Fly over packet clusters to hook up to three and bring them to the gate, where they load
into your hold; stay in the gate for a moment to leave. The defense grows every 30 seconds. In
Iron-Nodes subnets, dock at the foundry's pad and guard it while it makes a part. Esc jacks out
from anywhere: you lose the clusters in tow and a tenth of the hull.

On a Mac touchpad the right button is a two-finger click, or Control-click when secondary click
is off. Every right-button action has another way in: the JUMP HERE and PLOT ROUTE buttons on
the map, a click on the arena in a battle, and Space in a rift. On a touch screen a long press
is the right button on the map and in battles, and a rift has a Bomb button. A quick tap counts
in a rift: the game holds a click's trigger for a tenth of a second, so a touchpad's
tap-to-click still fires.

Cross the red ring to break off, then jump out before the next turn. `--seed N` (or `--turns
N`) skips the title screen and starts a Standard campaign on that seed. The game smooths edges
with FXAA; `--no-aa` turns it off.

## Scripted and headless runs

The game runs offscreen with a fixed clock, for checks and pictures:

```bash
./build/game/cyber_rangers --headless --turns 25 --screenshot map.png
```

The picture at the top undocks, then points at Jetorb-7 to show its card and route:

```bash
./build/game/cyber_rangers --headless --turns 25 --input "click 1382 92; wait 10; move 757 480; wait 10; shot map.png"
```

```bash
./build/game/cyber_rangers --headless --input "click 1330 136; key space; wait 60; shot after.png"
```

`--help` lists the steps (`move`, `click`, `key`, `wait`, `shot`, `jump`, `select`, `effect`,
`look`, `chart` (debug: the whole network on your charts), for battles `battle`, `order`,
`plot`, `target`, `pause` and `step`, for docking `tab`, `dock` and `credits`, and for
jobs `accept` and `choose`, for rifts `dive`, `rift`, `hold`, `release`, `aim`, `fire` and
`autopilot`, and for the endgame `deliver`, `load`, `overclock`, `trace`, `handshake`, `reroute`,
`terminate` and `newgame`, for skills `skills` and `learn`, for wingmen `hire` and
`dismiss`, for the exchanges `deposit`, `withdraw`, `borrow`, `repay`, `buytoken` and
`selltoken`, and for lost packets `undock`, `recover`, `sellsalvage`, `analyse` and the debug
steps `packets SUBNET N [CYCLES]`, a field that lasts or disperses in CYCLES, and `holdroom N`,
which fills the hold until N units stay free; `cargo GOOD N` puts N units of good number GOOD
in the hold).
`battle SUBNET` puts the rig in that subnet and starts the fight at once:

```bash
./build/game/cyber_rangers --headless --turns 40 --input "battle 6; key a; key space; wait 70; shot fight.png"
```

`dock SERVER` and `credits N` are debug steps that put the rig at a server and set its credits:

```bash
./build/game/cyber_rangers --headless --input "credits 30000; dock 7; wait 2; tab shop; wait 3; shot shop.png"
```

![The shop at Lumvex Hub, a Core-Architects hub](docs/shop.png)

`accept N` takes job N on the board (a console job opens the console) and `choose N` takes
choice N on the console:

```bash
./build/game/cyber_rangers --headless --input "tab jobs; wait 2; accept 3; choose 1; wait 3; shot console.png"
```

![The console of a text quest](docs/console.png)

`rift TIER` is a debug step that opens a rift where the rig is and dives in; `autopilot` lets
the rig fly itself, and `hold KEY`, `release KEY`, `aim X Y` and `fire on|off` fly it by hand:

```bash
./build/game/cyber_rangers --headless --input "rift 2; autopilot; wait 700; shot rift.png"
```

![Wave 2 of a Mk II rift: a sentinel, two turrets and drones](docs/rift.png)

`carrier GRADE` opens a Carrier rift the same way. `cores N` and `blueprints MASK` (a bit for
each blueprint, 63 for all six) set up the prototype lab on an R&D Sandbox's tab:

```bash
./build/game/cyber_rangers --headless --frames 1300 --input "carrier 1; autopilot" --screenshot carrier.png
./build/game/cyber_rangers --headless --input "dock 19; cores 9; blueprints 7; credits 200000; wait 3; tab rnd; wait 3; shot lab.png"
```

![A grade E Carrier charging a shockwave: its gaps marked, a shot rippling on its inner shield](docs/carrier.png)

![The prototype lab at Lumvex: three Mk IV suites researched, their prototypes in the bay](docs/prototype_lab.png)

`openrift GRADE` opens a rift where the rig is without diving in, for a save that starts next to
one; `openrift GRADE carrier` opens a Carrier rift, and `relics N` fills N of the rig's relic
slots, to see the subnet panel flag a cache the rig cannot keep. Two more debug steps reach a
rift's later states fast: `riftclear` drops every daemon on the field, so the next wave comes
in (or the rift is won after the last one), and `riftclock SECONDS` jumps the collapse clock to
that many seconds left. The rift floor reacts to both:

```bash
./build/game/cyber_rangers --headless --input "rift C; autopilot; wait 120; riftclear; wait 200; riftclock 10; wait 30; shot collapse.png"
```

`lab scrub` or `lab N` (a blueprint, 0 to 5) starts a lab project at a docked R&D Sandbox,
`boost N` buys N boosts, `turns N` runs the lab on, and `scrubtier N` sets the scrubbing tier:

```bash
./build/game/cyber_rangers --headless --input "credits 200000; cores 20; dock 19; scrubtier 2; lab 4; boost 3; turns 2; tab rnd; wait 3; shot lab.png"
```

`fragments N`, `research N` and `fit arbiter` are debug steps that fill the hold with code
fragments, push the research along and fit a Mk III Arbiter; `battle -1` starts the fight in
the Deep Subnet, and `ending NAME CYCLE` ends the war at once to show its screen:

```bash
./build/game/cyber_rangers --headless --input "dock 19; fragments 37; research 52; wait 3; tab rnd; wait 3; shot rnd.png"
```

![The R&D Sandbox at Lumvex: two findings published, 37 fragments to hand in](docs/rnd.png)

```bash
./build/game/cyber_rangers --headless --input "fit arbiter; research 100; dock 19; load; battle -1; wait 30; key a; key space; wait 120; handshake; key space; wait 10; reroute; wait 30; shot ending.png"
```

![The final score after the handshake](docs/ending.png)

`skills` opens the Ranger panel, `learn SKILL` spends a point (`targeting`, `evasion`,
`systems`, `market`, `social`, `botnet`) and `xp N [SOURCE]` is a debug step that grants
experience:

```bash
./build/game/cyber_rangers --headless --input "xp 900 combat; xp 500 trade; xp 300 rifts; learn targeting; learn targeting; learn botnet; learn botnet; learn botnet; skills; wait 4; shot ranger.png"
```

![The Ranger panel at level 7, one point to spend](docs/ranger.png)

A Ranger Node's Wing tab, with one wingman hired at cycle 30:

```bash
./build/game/cyber_rangers --headless --turns 30 --input "dock 18; wait 2; tab wing; wait 3; credits 4000; hire 2; wait 2; shot wing.png"
```

![The Wing tab at the Fyrryn Ranger Node](docs/wing.png)

The Iontor Crypto-Exchange's Tokens tab at cycle 40, with a deposit, a loan and two tokens held:

```bash
./build/game/cyber_rangers --headless --turns 40 --input "dock 21; credits 6000; deposit 2500; borrow 2000; buytoken mesh 10; buytoken hype 25; tab tokens; shot exchange.png"
```

![The Tokens tab at the Iontor Crypto-Exchange](docs/exchange.png)

`--title` starts on the title screen, `menu NAME` opens a screen (`title`, `newgame`, `pause`,
`save`, `load`, `none`), `type TEXT` types into the new-campaign screen's focused field, and
`savegame SLOT` and `loadgame SLOT` save and load (`autosave`, `quicksave`, `slot1` to
`slot3`). Timed runs keep their saves in a temp folder unless `--saves DIR` names one, so a
script never touches your own:

```bash
./build/game/cyber_rangers --headless --title --input "wait 10; shot title.png"
```

```bash
./build/game/cyber_rangers --headless --input "key space; wait 70; savegame slot1; key space; wait 70; loadgame slot1; wait 5; shot loaded.png"
```

![The title screen](docs/title.png)

## Assets

- **Quests** live in `data/quests` as `.quest` text files; `src/sim/quest.h` describes the
  format. The tests check every file.
- **Effects** live in `data/effects` as fxforge `.fxeffect` files. Edit them in the fxforge editor
  or with `fxtool set`. `tools/effects/battle_effects.py` builds the fourteen battle effects
  (muzzle flash, frag and logic blasts, snapback, a hull hit for each weapon, the firewall's
  ripple, break and strip, and the short of a worn system) with fxtool, and
  `tools/effects/make_textures.py` the pixel, scanline and hex-cell textures the hits use and
  the glow ramp of the firewall's honeycomb; the honeycomb rings
  `data/effects/shield_ripple_0.glb` to `_4.glb` come from `assets/models.blend` like the
  other models, with `fx_glow.png` packed in (re-export them after changing the ramp);
  change those scripts and rerun them rather than the files they write.
  `tools/effects/flat_textures.py` draws the hard-edged shapes of the flat look (square,
  hexagons, diamond, rings, frame, line spark) and `tools/effects/flat_style.py` gives the
  battle effects that look; run it after `battle_effects.py`. `tools/effects/projectiles.py`
  writes the shots in flight (frag packet, logic bomb, purge lance, missile and shell), which
  the game drives along their paths.
- **Models** come from Blender: `assets/models.blend` is the source, `data/models/<name>.glb` the
  body and `<name>_trim.glb` the neon parts, which the game tints per faction. All thirty-one
  shapes have one: `rig` (the Pathfinder, and the stand-in for any rig), the other chassis
  `rig_courier`, `rig_hauler`, `rig_bulwark`, `rig_wraith`, `rig_arbiter` and `rig_leviathan`, `pirate`, `swarm`,
  the other Purger strains `purger_leech`, `purger_husk`, `purger_lancer`, `purger_hex`,
  `purger_brood`, `purger_cruiser`, `purger_bombarder` and the Brood's `purger_mite` (the chassis and the Purgers are built by
  `tools/models/rigs.py` and `tools/models/purgers.py`, which run inside Blender and share
  `tools/models/kit.py`),
  `platform`, `deep`, `hub`, `ranger_node`, `rnd`, `exchange`, `clinic`, `darknet`, the rift
  daemons `rift_drone`, `rift_turret`, `rift_sentinel`, `rift_warden` and `rift_carrier` (built by
  `tools/models/carrier.py`), and `warden_prime`, the Purger hive kernel. A shape without a file falls back to a stand-in built in
  `src/game/meshes.cpp`. Model in metres
  with Z up and noses along +X; a rig is about 0.35 long and a platform 1.24 across. Keep trim
parts on the body's surface: a neon part that floats free of the hull reads as debris once the
model moves.
- **UI** layout is `data/gui/layout.xml`; the HUD paints itself in `src/game/hud.cpp`. The subnet
  panel, the market and the shop, and the menus are gamegui layouts in `data/gui` (docs/DESIGN.md).
