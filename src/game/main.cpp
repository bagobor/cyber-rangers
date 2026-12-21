// cyber_rangers [options]: the game.
//
// Besides a window it runs timed and headless, for checks and pictures:
//   cyber_rangers --headless --turns 30 --frames 60 --screenshot out.png
//   cyber_rangers --headless --input "click 700 450; key space; wait 60; shot a.png"

#include "game/game_app.h"

#ifdef __EMSCRIPTEN__
#include "web_gpu.h"

#include <emscripten/emscripten.h>
#endif

#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>

namespace {

void usage()
{
	std::cout <<
		"usage: cyber_rangers [options]\n"
		"\n"
		"  --seed N             network seed (default 1)\n"
		"  --turns N            play N turns of the AI before starting\n"
		"  --width W --height H window size (default 1440x900)\n"
		"  --renderer NAME      vsd (default) or classic\n"
		"  --no-aa              no antialiasing (FXAA) over the 3D picture\n"
		"  --validation         Vulkan validation layers\n"
		"  --saves DIR          save folder (default: the user's; timed runs use a temp folder)\n"
		"  --title              start on the title screen (a plain run without --seed or\n"
		"                       --turns starts there anyway)\n"
		"\n"
		"timed runs (fixed 60 fps clock, real mouse and keyboard ignored):\n"
		"  --frames N           quit after N frames\n"
		"  --screenshot F.png   save the last frame (implies --frames 30)\n"
		"  --input \"STEPS\"      ';'-separated, one step a frame: move X Y | click X Y [B] |\n"
		"                       down B | up B | scroll D | key NAME | wait N | shot F.png |\n"
		"                       tap X Y | touch down|move|up ID X Y (a finger) |\n"
		"                       jump SUBNET | select SUBNET | effect NAME SUBNET |\n"
		"                       look SUBNET DISTANCE (-1: the Deep Subnet) |\n"
		"                       battle [SUBNET] (debug: fight there now) |\n"
		"                       order X Y (battle units: fly there) | plot X Y (this\n"
		"                       round only) | target UNIT | pause | step |\n"
		"                       tab market|shop|jobs|rig|clinic|rnd|trace |\n"
		"                       dock SERVER (debug) | chart (debug: the whole map) |\n"
		"                       credits N (debug) | accept N (job N on the board) |\n"
		"                       choose N (console choice N) | dive | rift [GRADE] (debug:\n"
		"                       open one here and dive) | hold KEY | release KEY |\n"
		"                       aim X Y (rift units) | fire on|off | autopilot |\n"
		"                       deliver | load | overclock mount|module N | trace |\n"
		"                       handshake | reroute | terminate | newgame [SEED] |\n"
		"                       fragments N, research N, fit arbiter, ending NAME [CYCLE]\n"
		"                       (debug); battle -1 fights in the Deep Subnet |\n"
		"                       skills | learn SKILL | xp N [SOURCE] (debug) | hire N | dismiss N |\n"
		"                       deposit N | withdraw N | borrow N | repay N |\n"
		"                       undock | recover (lost packets here, on or off) | analyse |\n"
		"                       sellsalvage scrap|keys|shards|ghost N|all |\n"
		"                       packets SUBNET N (debug: a field there) | turns N (debug:\n"
		"                       end N turns, no battles) |\n"
		"                       buytoken mesh|hype|q N | selltoken mesh|hype|q N |\n"
		"                       savegame SLOT | loadgame SLOT (autosave, quicksave,\n"
		"                       slot1..3) |\n"
		"                       menu title|newgame|pause|save|load|none | type TEXT\n"
		"  --headless           no window: draw offscreen\n"
		"  --scale F            headless pixels per window unit (default 1)\n"
		"\n"
		"in the game: click a subnet to select it, double-click one to fly there (a click\n"
		"or Space stops the flight), right-click one to plot the jump or the route,\n"
		"Space ends the turn, WASD or arrows pan, wheel zooms, F frames the map;\n"
		"CAPTURE in the subnet panel pulls lost packets into the hold\n"
		"in a battle: Space pauses or resumes the rounds, Enter steps one round,\n"
		"click the arena to fly there, click a hostile to lock it, A hands the rig to\n"
		"the autopilot, X plays at 2x, H broadcasts the handshake\n"
		"after the handshake: R reroutes the swarms home, T deletes Warden Prime;\n"
		"when the war is over, N starts a new network; K opens the Ranger panel\n"
		"Esc opens the menu (save, load, new campaign); F5 quick saves, F9 quick loads;\n"
		"the game autosaves after every cycle\n"
		"in a Zero-Day Rift: WASD moves, the mouse aims, left button fires, right button\n"
		"or Space drops logic-bombs, P hands over to the autopilot, Esc jacks out\n";
}

} // namespace

int main(int argc, char** argv)
{
	cr::GameOptions o;
	bool startGiven = false;	// --seed or --turns: straight onto the map
	for (int i = 1; i < argc; ++i) {
		const std::string a = argv[i];
		auto next = [&]() -> const char* {
			if (i + 1 >= argc) {
				std::cerr << "cyber_rangers: " << a << " needs a value\n";
				std::exit(2);
			}
			return argv[++i];
		};
		if (a == "--seed") {
			o.seed = std::strtoull(next(), nullptr, 10);
			startGiven = true;
		} else if (a == "--turns") {
			o.turns = std::atoi(next());
			startGiven = true;
		} else if (a == "--saves") o.saveDir = next();
		else if (a == "--title") o.title = true;
		else if (a == "--width") o.width = std::atoi(next());
		else if (a == "--height") o.height = std::atoi(next());
		else if (a == "--renderer") o.renderer = next();
		else if (a == "--no-aa") o.antialias = false;
		else if (a == "--validation") o.validation = true;
		else if (a == "--frames") o.frames = std::atoi(next());
		else if (a == "--screenshot") o.screenshot = next();
		else if (a == "--headless") o.headless = true;
		else if (a == "--scale") o.scale = float(std::atof(next()));
		else if (a == "--input") {
			std::string all = next(), step;
			for (char c : all) {
				if (c == ';') {
					if (step.find_first_not_of(' ') != std::string::npos) o.input.push_back(step);
					step.clear();
				} else {
					step += c;
				}
			}
			if (step.find_first_not_of(' ') != std::string::npos) o.input.push_back(step);
		} else if (a == "-h" || a == "--help") {
			usage();
			return 0;
		} else {
			std::cerr << "cyber_rangers: unknown option " << a << "\n";
			usage();
			return 2;
		}
	}
	if (!o.screenshot.empty() && o.frames <= 0) o.frames = 30;
	if (!o.input.empty() && o.frames <= 0) o.frames = 1;
	if (o.headless && o.frames <= 0) o.frames = 30;
	if (o.frames == 0 && !startGiven) o.title = true;
	// scripted runs never touch the player's own saves
	if (o.saveDir.empty())
		o.saveDir = o.frames > 0 ? (std::filesystem::temp_directory_path() / "cyber-rangers-timed-saves").string() : cr::defaultSaveDir();
#ifdef __EMSCRIPTEN__
	// The page's WebGPU device comes in a callback; the game starts there and
	// keeps running after main() returns. Without a device it draws with
	// WebGL 2 (web/src/backend.h). web/index.html shows why it did not start.
	static cr::GameOptions options;
	options = o;
	cr::web::requestWebGpu([](const std::string& error) {
		if (!error.empty()) std::cerr << "cyber_rangers: " << error << "\n";
		static cr::GameApp app;
		if (app.run(options) != 0) EM_ASM({ if (Module.gameFailed) Module.gameFailed(); });
		else EM_ASM({ if (Module.gameStarted) Module.gameStarted(); });
	});
	return 0;
#else
	cr::GameApp app;
	return app.run(o);
#endif
}
