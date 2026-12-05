# AGENTS.md

- Start with [README.md](README.md) and [docs/DESIGN.md](docs/DESIGN.md).
- `src/sim` holds every rule and has no GPU or UI. Put game logic there, with a test in
  `tests/sim_test.cpp`; keep the suite fast (under a few seconds).
- `src/game` draws and takes input. It reuses fxforge's `GuiHost`, `Painter`, `vk::Context` and
  viewport renderer from the fetched fxforge source; do not copy them in.
- Check what the screen shows with a headless run and look at the picture:
  `./build/game/cyber_rangers --headless --turns 25 --screenshot build/shots/map.png`.
  `--input` drives the mouse and keys; `effect NAME SUBNET` plays an effect without waiting for
  one to happen.
- Edit effects with fxforge's `fxtool` (`fxtool set data/effects/X.fxeffect TRACK ID VALUE`,
  `fxtool sheet` to see them), not by hand.
- Use the game's own names (docs/DESIGN.md, Names), never the Space Rangers ones the GDD borrows.
