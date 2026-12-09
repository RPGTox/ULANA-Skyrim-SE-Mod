# ULANA for Skyrim Special Edition: the SKSE plugin (ULANA.dll) and its tests.
# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.21)
project(ULANA VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ---- ULANA SDK (third_party/ulana_sdk, see VERSION.txt) ----
set(ULANA_SDK_TESTS OFF CACHE BOOL "" FORCE)
set(ULANA_SDK_EXAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/ulana_sdk ulana_sdk)

# ---- the mod without the game: core, link, features (no game API, no PCH; unit and scenario tested) ----
add_library(ulana_mod STATIC
	src/core/Facts.cpp
	src/core/Keys.cpp
	src/core/LipTrack.cpp
	src/core/Log.cpp
	src/core/Manifest.cpp
	src/core/Messages.cpp
	src/core/Roster.cpp
	src/core/Session.cpp
	src/core/Settings.cpp
	src/core/Texts.cpp
	src/core/Wav.cpp
	src/link/Link.cpp
	src/link/State.cpp
	src/features/Actions.cpp
	src/features/BlockKeys.cpp
	src/features/CharacterContext.cpp
	src/features/WorldContext.cpp
	src/features/Characters.cpp
	src/features/AutoStart.cpp
	src/features/Commands.cpp
	src/features/Display.cpp
	src/features/Events.cpp
	src/features/ExternalEvents.cpp
	src/features/GamePause.cpp
	src/features/InputState.cpp
	src/features/Lifecycle.cpp
	src/features/Membership.cpp
	src/features/Notifications.cpp
	src/features/Pause.cpp
	src/features/PlayerSwitch.cpp
	src/features/Positions.cpp
	src/features/RosterSync.cpp
	src/features/Runtime.cpp
	src/features/Speech.cpp
	src/features/Subtitles.cpp
	src/features/Target.cpp
	src/features/VanillaLines.cpp
)
target_include_directories(ulana_mod PUBLIC src third_party/ulana_sdk/third_party)
target_compile_definitions(ulana_mod PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(ulana_mod PUBLIC ulana_sdk)
if(MSVC)
	target_compile_options(ulana_mod PRIVATE /W4 /utf-8)
endif()

# ---- tests (no game) ----
option(ULANA_TESTS "Build the unit and scenario tests" ON)
if(ULANA_TESTS)
	add_executable(unit_tests tests/unit/unit_tests.cpp)
	target_link_libraries(unit_tests PRIVATE ulana_mod)
	target_compile_definitions(unit_tests PRIVATE
		ULANA_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
	add_executable(scenario_tests tests/scenario/scenario.cpp)
	target_link_libraries(scenario_tests PRIVATE ulana_mod)
	if(MSVC)
		target_compile_options(unit_tests PRIVATE /utf-8)
		target_compile_options(scenario_tests PRIVATE /utf-8)
	endif()
endif()

# ---- the plugin (CommonLibSSE-NG in extern/, Skyrim AE 1.6.x) ----
option(ULANA_PLUGIN "Build the SKSE plugin" ON)
if(ULANA_PLUGIN)
	set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
	set(ENABLE_SKYRIM_SE OFF CACHE BOOL "" FORCE)
	set(ENABLE_SKYRIM_VR OFF CACHE BOOL "" FORCE)
	set(SKSE_SUPPORT_XBYAK ON CACHE BOOL "" FORCE)
	add_subdirectory(extern/CommonLibSSE-NG CommonLibSSE EXCLUDE_FROM_ALL)
	include(extern/CommonLibSSE-NG/cmake/CommonLibSSE.cmake)

	add_commonlibsse_plugin(${PROJECT_NAME}
		USE_ADDRESS_LIBRARY
		SOURCES
			src/entry/main.cpp
			src/game/Actions.cpp
			src/game/Dialogues.cpp
			src/game/Hold.cpp
			src/game/Hooks.cpp
			src/game/LipSync.cpp
			src/game/SkyrimAdapter.cpp
			src/game/Sources.cpp
			src/game/Voices.cpp
	)
	target_compile_definitions(${PROJECT_NAME} PRIVATE ULANA_MOD_VERSION="${PROJECT_VERSION}")
	target_link_libraries(${PROJECT_NAME} PRIVATE ulana_mod)
	target_precompile_headers(${PROJECT_NAME} PRIVATE src/PCH.h)
endif()
