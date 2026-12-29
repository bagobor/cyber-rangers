# Cyber Rangers: a turn-based cyberspace sandbox.
#
# The simulation (src/sim) is plain C++ and builds alone with
# -DCR_BUILD_GAME=OFF. The game (src/game) draws through fxforge's Vulkan
# renderer (fxrender, with the vsd-render backend) and gamegui, all fetched
# at pinned commits. For local checkouts:
#   -DFETCHCONTENT_SOURCE_DIR_FXFORGE=../fxforge
#
# Under Emscripten (web/build.sh) the game builds for the browser instead:
# WebGPU through web/src, fxforge's core and GuiHost without Vulkan, and
# gamegui's library alone.
cmake_minimum_required(VERSION 3.28)
project(cyber_rangers LANGUAGES C CXX)

option(CR_BUILD_GAME "Build the game (needs Vulkan)" ON)
option(CR_BUILD_TESTS "Build the unit tests" ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(EMSCRIPTEN)
	set(CR_BUILD_TESTS OFF CACHE BOOL "" FORCE)
	# gamegui's Luau reports script errors with C++ exceptions: every object
	# file uses WebAssembly's exception handling, so one can cross them.
	add_compile_options(-fwasm-exceptions)
	add_link_options(-fwasm-exceptions)
	# No C++ modules here; the scanner would run without the --use-port
	# flags and miss the ports' headers.
	set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
endif()

include(FetchContent)

# Same tag as fxforge and gamegui, declared first so all three share it.
FetchContent_Declare(glm
	GIT_REPOSITORY https://github.com/g-truc/glm.git
	GIT_TAG        1.0.3
	GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(glm)

# ---------------------------------------------------------------------------
# crsim: the network, its economy and its agents. No GPU or UI.
# ---------------------------------------------------------------------------
add_library(crsim STATIC
	src/sim/world.h
	src/sim/generate.cpp
	src/sim/internal.h
	src/sim/rules.cpp
	src/sim/battle.h
	src/sim/battle.cpp
	src/sim/fitting.h
	src/sim/fitting.cpp
	src/sim/contracts.h
	src/sim/contracts.cpp
	src/sim/quest.h
	src/sim/quest.cpp
	src/sim/rift.h
	src/sim/rift.cpp
	src/sim/flight.h
	src/sim/sortie.h
	src/sim/sortie.cpp
	src/sim/sortie_sector.cpp
	src/sim/endgame.h
	src/sim/endgame.cpp
	src/sim/skills.h
	src/sim/skills.cpp
	src/sim/save.h
	src/sim/save.cpp
	src/sim/wing.h
	src/sim/wing.cpp
	src/sim/finance.h
	src/sim/finance.cpp
	src/sim/salvage.h
	src/sim/salvage.cpp
	src/sim/offensive.h
	src/sim/offensive.cpp
	src/sim/strain.h
	src/sim/strain.cpp
	src/sim/tech.h
	src/sim/tech.cpp
	src/sim/standing.h
	src/sim/standing.cpp
	src/sim/prototypes.h
	src/sim/prototypes.cpp)
target_include_directories(crsim PUBLIC src)
target_link_libraries(crsim PUBLIC glm::glm)
if(MSVC)
	target_compile_options(crsim PRIVATE /W4)
else()
	target_compile_options(crsim PRIVATE -Wall -Wextra)
endif()

if(CR_BUILD_TESTS)
	FetchContent_Declare(doctest
		GIT_REPOSITORY https://github.com/doctest/doctest.git
		GIT_TAG        v2.5.3
		GIT_SHALLOW    TRUE
		SOURCE_SUBDIR  none)
	FetchContent_MakeAvailable(doctest)
	enable_testing()
	add_executable(crsim_tests tests/main.cpp tests/sim_test.cpp tests/battle_test.cpp tests/fitting_test.cpp tests/contracts_test.cpp tests/quest_test.cpp tests/rift_test.cpp tests/sortie_test.cpp tests/endgame_test.cpp tests/skills_test.cpp tests/save_test.cpp tests/route_test.cpp tests/wing_test.cpp tests/finance_test.cpp tests/salvage_test.cpp tests/tech_test.cpp tests/offensive_test.cpp tests/strain_test.cpp tests/standing_test.cpp tests/prototypes_test.cpp)
	target_include_directories(crsim_tests SYSTEM PRIVATE ${doctest_SOURCE_DIR})
	target_link_libraries(crsim_tests PRIVATE crsim)
	target_compile_definitions(crsim_tests PRIVATE CR_QUEST_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/quests")
	add_test(NAME crsim_tests COMMAND crsim_tests)
endif()

# ---------------------------------------------------------------------------
# The game
# ---------------------------------------------------------------------------
set(CR_FXFORGE_TAG 2b5caf5d38dc9fc40b5f91acfe55abcebe674b1e)	# main, 2026-12-07 (driven tracks)
# gamegui for both builds, declared ahead of fxforge so this tag wins over its pin.
set(CR_GAMEGUI_TAG 5240ca57ba7dd690e9f25e0cb9be1f7a961ba6c8)	# master, 2026-12-07 (international text input)

if(CR_BUILD_GAME AND EMSCRIPTEN)
	# fxforge's core only (no Vulkan); its GuiHost and painter are compiled
	# in below with FXFORGE_NO_VULKAN.
	set(FXFORGE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
	set(FXFORGE_BUILD_EDITOR OFF CACHE BOOL "" FORCE)
	FetchContent_Declare(fxforge
		GIT_REPOSITORY https://github.com/bagobor/fxforge.git
		GIT_TAG        ${CR_FXFORGE_TAG}
		EXCLUDE_FROM_ALL)
	set(GAMEGUI_BUILD_SAMPLE OFF CACHE BOOL "" FORCE)
	set(GAMEGUI_BUILD_TESTS OFF CACHE BOOL "" FORCE)
	FetchContent_Declare(gamegui
		GIT_REPOSITORY https://github.com/bagobor/gamegui.git
		GIT_TAG        ${CR_GAMEGUI_TAG}
		EXCLUDE_FROM_ALL)
	FetchContent_MakeAvailable(fxforge gamegui)

	add_executable(cyber_rangers
		src/game/main.cpp
		src/game/game_app.h src/game/game_app.cpp src/game/game_touch.cpp
		src/game/meshes.h src/game/meshes.cpp
		src/game/map_view.h src/game/map_view.cpp
		src/game/hud.h src/game/hud.cpp src/game/hud_style.h src/game/hud_icons.h src/game/hud_icons.cpp src/game/hud_jobs.cpp src/game/hud_rift.cpp src/game/hud_sortie.cpp src/game/game_sortie.cpp
		src/game/hud_endgame.cpp src/game/hud_ranger.cpp src/game/hud_menu.cpp src/game/hud_wing.cpp src/game/hud_exchange.cpp src/game/hud_salvage.cpp src/game/hud_tech.cpp src/game/hud_standing.cpp
		src/game/menu_screens.cpp src/game/market_screen.cpp src/game/shop_screen.cpp src/game/subnet_screen.cpp src/game/hud_shop.cpp
		src/game/effects.h src/game/effects.cpp
		src/game/battle_view.h src/game/battle_view.cpp
		src/game/rift_view.h src/game/rift_view.cpp src/game/ground_lines.h src/game/sortie_view.h src/game/sortie_view.cpp
		web/src/backend.h web/src/backend.cpp
		web/src/scene_plan.h web/src/scene_plan.cpp
		web/src/web_gpu.h web/src/web_gpu.cpp
		web/src/gui_device.h web/src/gui_device.cpp
		web/src/scene_renderer.h web/src/scene_renderer.cpp web/src/scene_shaders.h
		web/src/web_gl.h web/src/web_gl.cpp
		web/src/gui_device_gl.h web/src/gui_device_gl.cpp
		web/src/scene_renderer_gl.h web/src/scene_renderer_gl.cpp web/src/scene_shaders_gl.h
		${fxforge_SOURCE_DIR}/src/editor/gui_host.cpp
		${fxforge_SOURCE_DIR}/src/editor/draw2d.cpp)
	target_include_directories(cyber_rangers PRIVATE src web/src ${fxforge_SOURCE_DIR}/src)
	target_link_libraries(cyber_rangers PRIVATE crsim fxcore guilib guiplatform_common)
	# The data goes into the page's file system (cyber_rangers.data).
	target_compile_definitions(cyber_rangers PRIVATE
		FXFORGE_NO_VULKAN
		CR_DATA_DIR="/data/cr"
		FXFORGE_DATA_DIR="/data/fx"
		GAMEGUI_DATA_DIR="/data/gui")
	set(CR_WEB_PORTS --use-port=emdawnwebgpu --use-port=contrib.glfw3)
	target_compile_options(cyber_rangers PRIVATE ${CR_WEB_PORTS} -Wall -Wextra)
	target_link_options(cyber_rangers PRIVATE ${CR_WEB_PORTS}
		-sALLOW_MEMORY_GROWTH=1
		-sINITIAL_MEMORY=128MB
		-sSTACK_SIZE=2MB
		-sENVIRONMENT=web
		# WebGL 2 for browsers without WebGPU (web/src/backend.h)
		-sMIN_WEBGL_VERSION=2
		-sMAX_WEBGL_VERSION=2
		-lidbfs.js
		"SHELL:--pre-js ${CMAKE_CURRENT_SOURCE_DIR}/web/pre.js"
		"SHELL:--preload-file ${CMAKE_CURRENT_SOURCE_DIR}/data@/data/cr"
		"SHELL:--preload-file ${fxforge_SOURCE_DIR}/data@/data/fx"
		"SHELL:--preload-file ${gamegui_SOURCE_DIR}/bin/data@/data/gui")
	# The packager reads the data at link time: relink when any of it changes.
	file(GLOB_RECURSE CR_WEB_DATA CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/data/*)
	list(JOIN CR_WEB_DATA ";" CR_WEB_DATA)
	set_target_properties(cyber_rangers PROPERTIES SUFFIX ".js"
		LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/web/pre.js;${CR_WEB_DATA}")
	add_custom_command(TARGET cyber_rangers POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_CURRENT_SOURCE_DIR}/web/index.html $<TARGET_FILE_DIR:cyber_rangers>/index.html
		COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_CURRENT_SOURCE_DIR}/web/manifest.webmanifest
			$<TARGET_FILE_DIR:cyber_rangers>/manifest.webmanifest)
elseif(CR_BUILD_GAME)
	# fxforge brings GLFW, slang-effects and vsd-render at its own pins (gamegui
	# is pinned above). Only its libraries are used: EXCLUDE_FROM_ALL keeps the editor
	# and its tools out of the default build.
	set(FXFORGE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
	set(FXFORGE_HOT_RELOAD OFF CACHE BOOL "" FORCE)
	set(FXFORGE_VSD ON CACHE BOOL "" FORCE)
	FetchContent_Declare(fxforge
		GIT_REPOSITORY https://github.com/bagobor/fxforge.git
		GIT_TAG        ${CR_FXFORGE_TAG}
		EXCLUDE_FROM_ALL)
	FetchContent_Declare(gamegui
		GIT_REPOSITORY https://github.com/bagobor/gamegui.git
		GIT_TAG        ${CR_GAMEGUI_TAG})
	FetchContent_MakeAvailable(fxforge)

	add_executable(cyber_rangers
		src/game/main.cpp
		src/game/game_app.h src/game/game_app.cpp src/game/game_touch.cpp
		src/game/meshes.h src/game/meshes.cpp
		src/game/map_view.h src/game/map_view.cpp
		src/game/hud.h src/game/hud.cpp src/game/hud_style.h src/game/hud_icons.h src/game/hud_icons.cpp src/game/hud_jobs.cpp src/game/hud_rift.cpp src/game/hud_sortie.cpp src/game/game_sortie.cpp
		src/game/hud_endgame.cpp src/game/hud_ranger.cpp src/game/hud_menu.cpp src/game/hud_wing.cpp src/game/hud_exchange.cpp src/game/hud_salvage.cpp src/game/hud_tech.cpp src/game/hud_standing.cpp
		src/game/menu_screens.cpp src/game/market_screen.cpp src/game/shop_screen.cpp src/game/subnet_screen.cpp src/game/hud_shop.cpp
		src/game/effects.h src/game/effects.cpp
		src/game/battle_view.h src/game/battle_view.cpp
		src/game/rift_view.h src/game/rift_view.cpp src/game/ground_lines.h src/game/sortie_view.h src/game/sortie_view.cpp
		# fxforge's gamegui host and 2D painter
		${fxforge_SOURCE_DIR}/src/editor/gui_host.cpp
		${fxforge_SOURCE_DIR}/src/editor/draw2d.cpp)
	target_include_directories(cyber_rangers PRIVATE src ${fxforge_SOURCE_DIR}/src)
	target_link_libraries(cyber_rangers PRIVATE crsim fxrender guilib guiplatform_vulkan glfw)
	target_compile_definitions(cyber_rangers PRIVATE
		CR_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
		FXFORGE_DATA_DIR="${fxforge_SOURCE_DIR}/data"
		GAMEGUI_DATA_DIR="${gamegui_SOURCE_DIR}/bin/data")
	vsd_copy_shaders(cyber_rangers)
	if(NOT MSVC)
		target_compile_options(cyber_rangers PRIVATE -Wall -Wextra)
	endif()
endif()
