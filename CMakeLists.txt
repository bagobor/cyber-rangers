# Cyber Rangers: a turn-based cyberspace sandbox.
#
# The simulation (src/sim) is plain C++ and builds alone with
# -DCR_BUILD_GAME=OFF. The game (src/game) draws through fxforge's Vulkan
# renderer (fxrender, with the vsd-render backend) and gamegui, all fetched
# at pinned commits. For local checkouts:
#   -DFETCHCONTENT_SOURCE_DIR_FXFORGE=../fxforge
cmake_minimum_required(VERSION 3.28)
project(cyber_rangers LANGUAGES C CXX)

option(CR_BUILD_GAME "Build the game (needs Vulkan)" ON)
option(CR_BUILD_TESTS "Build the unit tests" ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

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
	src/sim/endgame.h
	src/sim/endgame.cpp
	src/sim/skills.h
	src/sim/skills.cpp
	src/sim/save.h
	src/sim/save.cpp
	src/sim/wing.h
	src/sim/wing.cpp
	src/sim/finance.h
	src/sim/finance.cpp)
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
	add_executable(crsim_tests tests/main.cpp tests/sim_test.cpp tests/battle_test.cpp tests/fitting_test.cpp tests/contracts_test.cpp tests/quest_test.cpp tests/rift_test.cpp tests/endgame_test.cpp tests/skills_test.cpp tests/save_test.cpp tests/route_test.cpp tests/wing_test.cpp tests/finance_test.cpp)
	target_include_directories(crsim_tests SYSTEM PRIVATE ${doctest_SOURCE_DIR})
	target_link_libraries(crsim_tests PRIVATE crsim)
	target_compile_definitions(crsim_tests PRIVATE CR_QUEST_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/quests")
	add_test(NAME crsim_tests COMMAND crsim_tests)
endif()

# ---------------------------------------------------------------------------
# The game
# ---------------------------------------------------------------------------
if(CR_BUILD_GAME)
	# fxforge brings gamegui, GLFW, slang-effects and vsd-render at its own
	# pins. Only its libraries are used: EXCLUDE_FROM_ALL keeps the editor
	# and its tools out of the default build.
	set(FXFORGE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
	set(FXFORGE_HOT_RELOAD OFF CACHE BOOL "" FORCE)
	set(FXFORGE_VSD ON CACHE BOOL "" FORCE)
	FetchContent_Declare(fxforge
		GIT_REPOSITORY https://github.com/bagobor/fxforge.git
		GIT_TAG        f20d8fd722ea5299d20db149da63d8ce3997a4e1	# main, 2026-12-05
		EXCLUDE_FROM_ALL)
	FetchContent_MakeAvailable(fxforge)

	add_executable(cyber_rangers
		src/game/main.cpp
		src/game/game_app.h src/game/game_app.cpp
		src/game/meshes.h src/game/meshes.cpp
		src/game/map_view.h src/game/map_view.cpp
		src/game/hud.h src/game/hud.cpp src/game/hud_style.h src/game/hud_jobs.cpp src/game/hud_rift.cpp
		src/game/hud_endgame.cpp src/game/hud_ranger.cpp src/game/hud_menu.cpp src/game/hud_wing.cpp src/game/hud_exchange.cpp
		src/game/effects.h src/game/effects.cpp
		src/game/battle_view.h src/game/battle_view.cpp
		src/game/rift_view.h src/game/rift_view.cpp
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
