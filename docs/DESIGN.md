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

## Milestone 1: the network map (this commit)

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

## Later milestones

2. Turn-based combat inside a subnet: plotted moves, weapons with ranges, module wear.
3. Rig fitting: chassis, modules, attack suites, relics; shops and the clinic.
4. Contracts and console text quests.
5. Zero-Day Rifts: the real-time arcade mode.
6. R&D, the handshake protocol, Warden Prime, the endings and the final score.
