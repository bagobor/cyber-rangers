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
Space Rangers closely. It stays out of the code until we write the story beats, and we should
give it a turn of our own before then.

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
`endTurn` skips the off-screen fight there and sets `World::pendingBattle`. The game then opens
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
  120 credits for a fully worn mount, on top of the hull.
- **The AI.** Swarms (speed 4) outrun rigs (3.2 to 3.5) and close to half their reach,
  leading the target by its last move. Rigs and daemons hold at three quarters of their longest
  range. Black-hats pick the weakest target. The player's AUTOPILOT button plots the same way.
- **The end.** Win, break off, or crash. `finishBattle` writes hull, wear, kills, bounties,
  fallen daemons and news back to the World; a crash reboots the player at a safe hub, hold
  wiped, as before.
- **Balance check.** Against early swarms (70 hull; later ones grow to 120), the player on
  autopilot and alone beats one or two every time, three nearly always, and four about two
  times in five. With two security daemons, four swarms are a near-certain win.

The screen is `src/game/battle_view.cpp` (arena, units, plot, shots) and the battle half of
`src/game/hud.cpp` (units, rig and mounts, combat log, Execute). Hits throw `hit_spark`, kills
`purge_burst` or `rig_crash`.

## Later milestones
3. Rig fitting: chassis, modules, attack suites, relics; shops and the clinic.
4. Contracts and console text quests.
5. Zero-Day Rifts: the real-time arcade mode.
6. R&D, the handshake protocol, Warden Prime, the endings and the final score.
