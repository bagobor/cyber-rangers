# AGENTS.md

- Start with [README.md](README.md) and [docs/DESIGN.md](docs/DESIGN.md).
- `src/sim` holds every rule and has no GPU or UI. Put game logic there, with a test in
  `tests/sim_test.cpp`; keep the suite fast (under a few seconds).
- `src/game` draws and takes input. It reuses fxforge's `GuiHost`, `Painter`, `vk::Context` and
  viewport renderer from the fetched fxforge source; do not copy them in.
- Check what the screen shows with a headless run and look at the picture:
  `./build/game/cyber_rangers --headless --turns 25 --screenshot build/shots/map.png`.
  `--input` drives the mouse and keys; `effect NAME SUBNET` plays an effect without waiting for
  one to happen, and `battle SUBNET` starts a fight there.
- Combat rules live in `src/sim/battle.cpp` with tests in `tests/battle_test.cpp`. The game
  plays rounds on a clock (`GameApp::m_battlePaused`, `m_battleSpeed`, `m_battleAuto`): a
  battle opens paused, Space resumes, Enter steps one round. Clicks give standing orders
  (`orderMove()`) that the next round follows. Headless: `pause`, `step`, `order X Y`. After a
  balance change, play many battles on autopilot (as those tests do) and compare win rates with
  the numbers in docs/DESIGN.md, Milestone 2. Guns fire within `WeaponSpec::arc` of the nose
  (`inArc()`), units turn at `Combatant::turn` (`turnRate()` in fitting.cpp) and `steer()`
  returns the new nose; `tools/balance/strain_fight.cpp` measures fights, and many sit on a
  knife edge where small changes swing win rates far. Purgers and black-hats move by
  `tacticalMove()` (per-strain `tactic()`: reach and caution); docs/DESIGN.md "enemy tactics"
  has the probe table to compare against; `packSlot()` spreads a pack on rings round its
  target, and `tools/balance/formation.cpp` measures bunching, engagement and trickling.
- Fitting rules (chassis, energy cores, modules, relics, shops, the clinic) live in
  `src/sim/fitting.cpp` with tests in `tests/fitting_test.cpp`. A rig's stats come from
  `refit()`; call it after changing what is fitted (it also keeps `Agent::core` inside the
  chassis's bay). In battle each shot draws `WeaponSpec::energy` from the core's store
  (`powered()` in battle.cpp); `fireRate()` is the share of the guns' full rate the core keeps
  up, which rifts use. `dock SERVER`, `tab NAME` and `credits N` open a shop screen in a
  headless run.
- A held contract's trip, time left and cycles to spare come from `contractOutlook()` in
  `src/sim/contracts.cpp`; the subnet panel's rows (`contractStatus()`, `contractTip()` in
  `src/game/hud_jobs.cpp`) and the JOBS tab's `contractLine()` read it, so keep the timing
  rule there. The player's trip is the planner's (`findRoute()` + `routeTurns()`), the one
  jump JUMP HERE flies to a linked subnet, with
  `charted == false` and `travelCycles()` when the charts show no way. Headless on the default
  seed: `dock 2; accept 1; accept 1; accept 1; undock` holds two deliveries and a bounty,
  `turns 7` makes one tight, `jump 15; turns 2` reaches a target, and `dock 25` is a darknet
  relay with a smuggling run.
- Contracts live in `src/sim/contracts.cpp` (tests in `tests/contracts_test.cpp`), the text
  quest engine in `src/sim/quest.cpp` (`tests/quest_test.cpp`). Write quests as `.quest` files
  in `data/quests`; run the tests after editing one, since they check every file and play it at
  random. Keep the game's own names and an original, satirical tone in quest text.
- Zero-Day Rifts live in `src/sim/rift.cpp` (`tests/rift_test.cpp`): the map side, the
  real-time run at a fixed 60 Hz, and `riftAutopilot()`. After a balance change, compare the
  autopilot's clear rates with docs/DESIGN.md, Milestone 5. `rift TIER` and `autopilot` show a
  run in a headless picture. `riftShardTotal()` sets what a rift pays and the boss
  (`RiftEnemy::boss`) carries `kRiftBossShare` of it; keep the total when you change the waves.
  A daemon that spawns others during `thinkEnemy` pushes to `RiftRun::callIns`, never straight
  into `enemies`, which the loop holds references into. `finishRift()` writes
  `World::riftReport` for the summary window.
- Carrier rifts are `RiftKind::Carrier` in rift.cpp: the Carrier's two shield layers and its
  attack cycle (`CarrierMove`: launch, radial ring, shockwave, rockets) are in `thinkEnemy()`
  and `hurtEnemy()`; its launches go through `RiftRun::launches` like `callIns`, and its
  shockwaves live in `RiftRun::shocks`. Fury (`RiftEnemy::fury`, `kCarrierFury`) rises in `hurtEnemy()` and
  acts in `thinkEnemy()`; a shot fired from `hurtEnemy()` could land in `r.bullets` mid-walk, so
  the retaliation ring waits for `lashOut`. Hostile homing bullets are its rockets. The prototype lab (blueprints, the bay, Mk IV and the Leviathan) lives in
  `src/sim/prototypes.cpp` (`tests/prototypes_test.cpp`); `kTopMark` in fitting.h is the top
  mark anywhere, and shops stop a mark below it. After changing the Carrier, rerun the
  autopilot table in docs/DESIGN.md (Carrier rifts). `carrier GRADE; autopilot` shows a run
  headless, and `dock 19; cores N; blueprints MASK; tab rnd` shows the lab. Lab research is
  timed (`advanceLab()` in `endTurn()`, one project per rig); `lab scrub|N`, `boost [N]` and
  `scrubtier N` drive it headless. Scrubbing tiers act in `detail::spreadAndHeal()` (internal.h),
  which tests can call alone.
- Corruption's cost is one curve, `corruptionPenalty()` in fitting.cpp, applied through
  `systemsFactor()` in `refit()`, `rigBonus()` (damage, `targeting`, the Auto-Patcher) and
  `fireRate()`; battles copy it to `Combatant::targeting` and `chargeMul`. Read corruption's
  effect from there, never from `Agent::corruption` directly. The glitch on the player's rig in
  every view is `src/game/corruption_fx.h`; `corrupt PCT` sets it up headless.
- The endgame lives in `src/sim/endgame.cpp` (`tests/endgame_test.cpp`): code fragments,
  research and its four findings, overclocking, the trace on Vex Corrin, Warden Prime, the
  handshake, the endings and `finalScore()`. Once `World::ending` is set `endTurn` does nothing.
  After changing Warden Prime, rerun the fight with the rigs listed in docs/DESIGN.md,
  Milestone 6. `fit arbiter`, `battle -1`, `handshake` and `ending NAME CYCLE` show it headless.
- Battle steering: `steer()` (battle.h) is the only place a move turns; the view's paths call
  `steerFrom()` with the same numbers, so the drawn course is the flown one. Digging in lives in
  `src/sim/strain.cpp` (`detail::digIn()`, `raisePurger()`); a swarm's mark is its weapon's
  tier. After touching either, rerun the fight probe numbers and `network_size` in
  docs/DESIGN.md ("readable battles, smooth flight and dug-in swarms").
- Purge shells (`Strike`, battle.h) land in `battleRound()` before anyone fires; `aiPlot()` dodges
  them for every AI unit. After changing the Cruiser, the Bombarder or the dodge, rerun
  `tools/balance/strain_fight.cpp` as in docs/DESIGN.md ("long-range Purgers").
- Patch prices scale with the rig: `repairScale()` = `rigValue()` / `kStartRigValue`
  (src/sim/fitting.h). `patchCost()`, `patch()` and `repairDocked()` all use it; change the base
  rates in src/sim/rules.cpp, not the scale.
- Rift grades (F..SSS) live in `src/sim/rift.cpp`: `riftPower()`, `riftSkill()` and
  `riftRating()` rate the rig, `riftCache()` sets the rewards. Past B the grades compound
  (`kSteepHp`, `kSteepHit`, `kSteepPay`, `kSteepSkill`; table in docs/DESIGN.md, "the steep
  top grades"). After changing the daemons, the
  waves or the weapons, rerun the grade calibration (the table in docs/DESIGN.md) and move
  `kGradesPerDoubling` or the starting numbers if the rig grade no longer matches the
  autopilot's clears.
- The rift floor is `RiftView::backdrop()` in `src/game/rift_view.cpp`: `moodOf()` turns the run
  into decay, calm, wave and lull numbers, and everything on the floor goes through `at()` and
  `bent()` so the heavy daemons' dents bend it. Keep it to lines; `riftclear` and
  `riftclock SECONDS` reach its states headless.
- Purger offensives live in `src/sim/offensive.cpp` (`tests/offensive_test.cpp`):
  `thinkPurger()` keeps swarms on fallen ground and `detail::runOffensives()` (in `endTurn`,
  after `spawn`) plans, launches and ends them. Re-check the war's pace after changing
  `offensiveSlots()`, `hostSize()` or the constants in `offensive.h`, and update the table in
  docs/DESIGN.md.
- Purger strains live in `src/sim/strain.cpp` (`tests/strain_test.cpp`): the table, the
  spawn draw (`pickStrain()`) and `detail::makePurger()`, which every new swarm goes through.
  Battle parts (lancer range, hex strip, Brood mites in `compileMites()`) are in battle.cpp.
  After changing a strain, rerun `tools/balance/network_size.cpp` and the fights in
  docs/DESIGN.md (Purger strains). `spawn STRAIN N; battle` shows one headless. Strain
  colours are `ui::strainColor()` in hud_style.h; strain models come from
  `tools/models/purgers.py` (run inside Blender) and `Meshes::purgerShape()` picks them.
- Tech tiers and hub development live in `src/sim/tech.cpp` (`tests/tech_test.cpp`): the
  tiers, the development tree (`projectSpec`), `detail::develop()` once a cycle after the
  economy, the builders' shares (player and AI Rangers) through `detail::noteSale()`,
  `projectAppeal()` for the AI's trade plans, and the price log. Show a project's goods
  through `projectWants()`, never `ProjectSpec::needs`: a hub does not ask for a good it makes. Change a hub's
  tier only through `setTier()` there, which moves the market's flows with it. After
  changing the tree or its numbers, rerun the 200-cycle test and compare with docs/DESIGN.md.
- Lost packets live in `src/sim/salvage.cpp` (`tests/salvage_test.cpp`): the fields, recovery
  in `endTurn`, debris from `detail::deleted()`, selling and R&D analysis. Every random choice
  there comes from its own stream (seed, cycle, place); never draw from `World::rng` in it, so
  seeds play as they did before salvage. `undock; recover` and `packets SUBNET N [CYCLES]` show
  it headless, and `holdroom N` leaves N units of hold free. The subnet panel reads a field
  through `fieldValue()`, `recoveryPlan()` (pass the trip's cycles for a field seen from afar),
  `recoverNeedsUndock()` and `bestBuyer()`; keep its numbers coming from them. `turns N` (debug) ends N turns at once without the player's battles, for
  screenshots of a later war.
- Who fights the player at a turn's end is `engageRisk()` in `src/sim/rules.cpp` (tests in
  `tests/battle_test.cpp`); `endTurn` and the status block's "Hostiles will engage" line
  (`Status.Engage` in `data/gui/subnet.xml`) both read it, so change the rule there. `engageRisk(w, true)` answers for a docked rig as if it had left:
  CAPTURE from a dock reads it for its amber label and tip (`dock 1; packets 1 20`). The scanner (`syncSubnet` in `src/game/subnet_screen.cpp`) puts
  swarms of one strain and mark on one row; `dock 1; undock` on the default seed stands the
  rig beside a black-hat, and `spawn STRAIN N; dig -1 N` mixes marks.
- Skills and experience live in `src/sim/skills.cpp` (`tests/skills_test.cpp`). Grant
  experience through `detail::gainXp()` so the specialization and the level news stay right;
  apply a skill through its factor function (`wearFactor()`, `rewardFactor()`, ...), never by
  reading `Agent::skills` in another rule. `xp N SOURCE` and `learn SKILL` set it up headless.
  After changing experience or a skill, compare the levelling and battle numbers with
  docs/DESIGN.md, Milestone 7, and rerun `tools/balance/` (its README has the commands). AI
  Rangers spend points in `detail::aiLearn()`. Botnet drones must stay last in `Battle::units`.
- Save games live in `src/sim/save.cpp` (`tests/save_test.cpp`). When a struct in `world.h`
  gains a field, add it to its `io()` there in declaration order and raise `kSaveVersion`; the
  test that plays a loaded copy beside the original catches a field that changes play but is
  missing. Index or enum fields also need a check in `sane()`. The menus are
  `src/game/hud_menu.cpp`; `menu NAME`, `type TEXT`, `savegame SLOT` and `loadgame SLOT` drive
  them headless, in a temp save folder.
- Routes live in `src/sim/rules.cpp` (`findRoute()`, `orderRoute()`; tests in
  `tests/route_test.cpp`). The player's routes keep to charted subnets (`World::charts`,
  `explore()`, `reveal()`; docs/DESIGN.md, Exploration); a test that needs the whole network
  calls `chartAll()`, and the `chart` step does the same headless. Draw nothing of a subnet
  the player has not charted (`World::charted()`): not its platform, rigs, rifts or events.
  `GenOptions` keeps the 18-subnet defaults for tests and debug runs; campaigns
  (`campaignOptions()`) are bigger, and `tools/balance/network_size.cpp` shows the war's pace
  on each. HUD colours and helpers are in `src/game/hud_style.h`; build a panel
  with `Hud::panel()` and its sections with `Hud::section()` (sentence case), not with ad hoc
  caps labels. `move X Y` places the cursor headless, so a picture can show the hover card.
- HUD icons live in `src/game/hud_icons.cpp`: vector shapes drawn with the painter, one colour,
  on a 16-unit square. Prefer an icon and a number with a `tip()` naming it over a text label (a tip wraps past
  `Hud::kTipWidth`); `chip()` draws one inline, `Hud::stats()` a row of them, and `button()` takes an icon.
- A player's crash goes through `crashPlayer()` in `src/sim/rules.cpp` (tests in
  `tests/battle_test.cpp`): it restores the newest clean `DockSnapshot`, which
  `detail::leaveDock()` writes. Move the player out of a dock only through `leaveDock()`.
  The alert is `Hud::restorePanel()`. `crash` and `infect SUBNET PCT` set it up headless.
- Faction standing lives in `src/sim/standing.cpp` (`tests/standing_test.cpp`). Move it only
  through `detail::shiftStanding()` or `shiftStandingAt()`, and read its effects through
  `gearCap()`, `goodsCap()`, `unlockNeed()`, `jobPay()` and `patchDiscount()`. It is the
  player's alone; AI Rangers keep none. A quest raises or lowers it with its `standing` var, won or lost (at a relay, with the
  subnet's owner); give new quests a choice or two that moves it.
  The HUD parts are in `src/game/hud_standing.cpp`; `dock 4; tab shop` on the default seed
  shows locked Mk III gear.
- Wingmen live in `src/sim/wing.cpp` (`tests/wing_test.cpp`), the Wing tab in
  `src/game/hud_wing.cpp`. A wingman is an `Agent` of kind `Wingman` that copies the player's
  place through `detail::syncWing()`; call it after any code that moves or docks the player
  directly. `dock 18; tab wing; hire N` hires one headless on the default seed.
- Exchanges live in `src/sim/finance.cpp` (`tests/finance_test.cpp`), their tabs in
  `src/game/hud_exchange.cpp`. `spreadFactor()` and `loanRateFactor()` in skills.cpp carry
  Market-Ops and Social Engineering. Token prices use their own `Rng`; keep `w.rng` out of
  finance so trading never changes the war. Server 21 is an exchange on the default seed:
  `dock 21; deposit N; borrow N; buytoken mesh|hype|q N; tab bank|tokens`.
- The browser build lives in `web/` (`web/build.sh`; README, Browser build). `src/game` is
  shared: guard Vulkan-only code with `#ifndef __EMSCRIPTEN__`, and keep the web frame in
  `GameApp::frame()` in step with the native one. `web/src/scene_renderer.cpp` ports
  fxforge's Renderer3D and vsd's lighting to WebGPU; when either changes look, compare a native
  shot with the page. Test the page in Playwright, not the app's browser pane, which throttles
  hidden tabs.
- The page draws with WebGL 2 when WebGPU is missing (`web/src/backend.h`). Keep the two
  renderers in step: `scene_plan.cpp` holds what both draw, and `scene_shaders_gl.h` and the
  GLSL in `gui_device_gl.cpp` port the WGSL line for line, so a shader change goes into both.
  Compare the page with `?renderer=webgl` against the WebGPU one in Playwright.
- Every right-button action needs another way in for touchpads and touch screens (a button, a
  left click, a key or a long press). The GLFW button callback in `game_app.cpp` turns a
  Control-click into the right button, and a click in a rift holds its trigger for 0.1 s
  (`RiftKeys::fireTap`, `bombTap`) so a tap-to-click that presses and releases in one frame
  still fires.
- Touch lives in `src/game/game_touch.cpp`: taps, drags, pinches and long presses become the
  game's own mouse calls. In a rift a thumb on the left half is the move stick and one on the
  right half the aim stick (`Hud::moveStick`, `aimStick`; their base sits where the thumb
  lands): `GameApp::riftInput()` turns the aim stick's screen direction into an arena
  direction through the camera, aims `kStickAimReach` ahead, and fires past
  `Hud::kFireDeflect`. `tap X Y` and `touch down|move|up ID X Y`
  drive it headless. In the browser the page listens first (capture phase) and the GLFW mouse
  callbacks drop GLFW's copy of a finger (`mouseFromTouch()`). Phones draw the desktop layout
  smaller (`GameApp::uiScale()`); check a screen at `--width 1240 --height 572`, the smallest
  it gets. A tap that lands beside a `Hud::button()` snaps to it, and the page's hidden text
  field brings up the phone's keyboard for the new-game form. In Playwright, use a context
  with `hasTouch` and `isMobile`, and CDP `Input.dispatchTouchEvent` for two fingers.
- Edit effects with fxforge's `fxtool` (`fxtool set data/effects/X.fxeffect TRACK ID VALUE`,
  `fxtool sheet` to see them), not by hand. The battle effects come from
  `tools/effects/battle_effects.py`; edit it and rerun it. `battleRound()` records what each hit
  did in `Battle::impacts` (firewall soak, hull, kill, snapback); `GameApp::executeRound()`
  times the effects from it with `BattleView::shotLand()`, and `BattleView::shots()` draws the
  projectiles. Effects look small in `fxtool sheet`; judge them in a battle picture. `hit NAME X Y [DEG]` plays one
  in the arena; pass `--frames N` so `wait` counts fixed 60 Hz frames, or the shots land late.
  fxforge particles collide with the floor and fall by default: set `emitter.collide` false and
  zero `emitter.gravity` for sparks that should hang in the air. Camera-facing sprites take a
  random spin; use `emitter.orient` `vertical` for a texture that must stay level (scanlines).
  Damage effects speak the network's language (pixels, glyphs, scanlines, hex cells), never
  fire or smoke, and stay small. Keep them flat: hard-edged shapes from `flat_textures.py`,
  `softEdge` 0, and colour curves in `step` keys, no soft glow sprites. After
  `battle_effects.py`, run `flat_style.py` on the same folder. Shots in flight are driven
  effects from `projectiles.py`: `BattleView::flyShot()` moves the head track each frame
  (fxforge `Player::drive()`) and lands it when the shot arrives.
- Use the game's own names (docs/DESIGN.md, Names), never the Space Rangers ones the GDD borrows.
