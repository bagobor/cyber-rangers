# Cyber Rangers

A turn-based cyberspace sandbox: you fly a Ranger rig through the Hypernet, trade data between
servers and fight the Purger swarms that pour out of the Deep Subnet. AI Rangers, black-hat
pirates and Coalition security fight, trade and climb the leaderboard on their own, turn by turn.

The game design is [docs/GDD.md](docs/GDD.md); how it is built and what comes next is
[docs/DESIGN.md](docs/DESIGN.md).

![The network map at cycle 25](docs/map.png)

## What works (milestone 1)

- A generated network of 18 subnets, five factions, servers with their own markets.
- Trading: 8 data goods, prices that follow stock, contraband at darknet relays.
- Jumps along links, one cycle per turn. AI Rangers trade and hunt; swarms infect and quarantine
  subnets; fleets and Rangers liberate them. The NetFeed reports it.
- Effects from fxforge where swarms die, rigs crash and subnets come back.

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

## Play

```bash
./build/game/cyber_rangers
```

| Input | Action |
|---|---|
| Click a subnet | Select it |
| Right-click a linked subnet | Plot a jump (or the JUMP HERE button) |
| Space | End the turn |
| WASD, arrows, middle drag | Pan |
| Wheel | Zoom |
| F | Frame the whole network |

Dock at a hub to open its market. `--seed N` picks another network.

## Scripted and headless runs

The game runs offscreen with a fixed clock, for checks and pictures:

```bash
./build/game/cyber_rangers --headless --turns 25 --screenshot map.png
```

```bash
./build/game/cyber_rangers --headless --input "click 1330 136; key space; wait 60; shot after.png"
```

`--help` lists the steps (`move`, `click`, `key`, `wait`, `shot`, `jump`, `select`, `effect`).

## Assets

- **Effects** live in `data/effects` as fxforge `.fxeffect` files. Edit them in the fxforge editor
  or with `fxtool set`.
- **Models**: the game draws stand-in meshes built in code (`src/game/meshes.cpp`). A Blender
  export at `data/models/<name>.glb` (and `<name>_trim.glb` for the neon parts) replaces the
  stand-in of that name: `platform`, `deep`, `hub`, `ranger_node`, `rnd`, `exchange`, `clinic`,
  `darknet`, `rig`, `pirate`, `swarm`.
- **UI** layout is `data/gui/layout.xml`; the HUD paints itself in `src/game/hud.cpp`.
