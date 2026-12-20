cmake_minimum_required(VERSION 3.25)

project(
	TotallyEldenChaos
	VERSION 0.5.0
	LANGUAGES CXX
)

if(PROJECT_SOURCE_DIR STREQUAL PROJECT_BINARY_DIR)
	message(FATAL_ERROR "In-source builds are not allowed.")
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")

# Optional: folder the finished mod is copied into after every build, e.g. the "TotallyEldenChaos" folder next to
# ModEngine2's config_eldenring.toml: -DTEC_DEPLOY_DIR="C:/Games/ModEngine2/TotallyEldenChaos"
set(TEC_DEPLOY_DIR "" CACHE PATH "Mod folder (e.g. ModEngine2/TotallyEldenChaos) the DLL is deployed to after each build")

find_package(imgui CONFIG REQUIRED)
find_package(minhook CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(spdlog CONFIG REQUIRED)

file(GLOB_RECURSE MOD_SOURCES CONFIGURE_DEPENDS
	"${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
	"${CMAKE_CURRENT_SOURCE_DIR}/src/*.h"
)

add_library(${PROJECT_NAME} SHARED ${MOD_SOURCES})

target_include_directories(${PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_precompile_headers(${PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/PCH.h")

target_compile_definitions(
	${PROJECT_NAME}
	PRIVATE
	NOMINMAX
	WIN32_LEAN_AND_MEAN
	UNICODE
	_UNICODE
	TEC_VERSION="${PROJECT_VERSION}"
)

target_compile_options(
	${PROJECT_NAME}
	PRIVATE
	/utf-8
	/W4
	/permissive-
	/Zc:__cplusplus
	/Zc:preprocessor
	/MP
	/Zi
	/EHa      # SEH-safe: an access violation inside a guarded game call is caught, the game keeps running
	/wd4100   # unreferenced formal parameter
	/wd4201   # nameless struct/union (DirectX headers)
)

target_link_options(
	${PROJECT_NAME}
	PRIVATE
	/DEBUG:FULL
	/OPT:REF
	/OPT:ICF
)

set_property(TARGET ${PROJECT_NAME} PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)

target_link_libraries(
	${PROJECT_NAME}
	PRIVATE
	imgui::imgui
	minhook::minhook
	nlohmann_json::nlohmann_json
	spdlog::spdlog
	d3d12.lib
	dxgi.lib
	winhttp.lib  # Twitch chat (TLS WebSocket) and login
	crypt32.lib  # DPAPI: Twitch login is stored encrypted for the Windows user
	dbghelp.lib  # crash report: function names from TotallyEldenChaos.pdb
	shell32.lib  # known folders (save backup, login file)
	ole32.lib
	version.lib  # file version of eldenring.exe
)

# ---------------------------------------------------------------------------
# After each build: assemble the ready-to-use mod folder in build/mod, a zip in dist/
# and (optionally) copy everything into TEC_DEPLOY_DIR.
# The config tool (tools/ConfigTool, C#) is built by build.ps1 into build/tool before this.
# ---------------------------------------------------------------------------
add_custom_target(
	${PROJECT_NAME}_package ALL
	COMMAND
		${CMAKE_COMMAND}
		"-DDLL=$<TARGET_FILE:${PROJECT_NAME}>"
		"-DPDB=$<TARGET_PDB_FILE:${PROJECT_NAME}>"
		"-DTOOL=${CMAKE_BINARY_DIR}/tool/TotallyEldenChaos-Konfig.exe"
		"-DDATA_DIR=${CMAKE_CURRENT_SOURCE_DIR}/data"
		"-DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
		"-DMOD_DIR=${CMAKE_BINARY_DIR}/mod"
		"-DDIST_DIR=${CMAKE_CURRENT_SOURCE_DIR}/dist"
		"-DDEPLOY_DIR=${TEC_DEPLOY_DIR}"
		"-DVERSION=${PROJECT_VERSION}"
		-P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/Deploy.cmake"
	VERBATIM
)
add_dependencies(${PROJECT_NAME}_package ${PROJECT_NAME})

# Standalone tests with isolated paths. Never link the game DLL or deploy a mod.
add_executable(ChaosTests EXCLUDE_FROM_ALL
	tests/ChaosTests.cpp
	tests/ControllerTests.cpp
	tests/CrashLogTests.cpp
	src/CrashLog.cpp
	src/Log.cpp
	src/Config.cpp
	src/Controller.cpp
	src/Effects/Effect.cpp
	src/Effects/ItemEffects.cpp
	src/Effects/RuneEffects.cpp
	src/Game/Catalogs.cpp
	src/Game/JsonFile.cpp
	src/Game/Offsets.cpp
	src/Game/Patches.cpp
	src/Game/Teleports.cpp
	src/HUD.cpp
	src/Hotkey.cpp
	src/Rng.cpp
	src/StreamOverlay.cpp
	src/Game/SaveBackup.cpp
	src/Twitch/VoteBox.cpp
)
target_include_directories(ChaosTests PRIVATE src)
target_precompile_headers(ChaosTests PRIVATE src/PCH.h)
target_compile_definitions(ChaosTests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE
	TEC_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/TotallyEldenChaos")
target_compile_options(ChaosTests PRIVATE /utf-8 /W4 /permissive- /Zc:__cplusplus /Zc:preprocessor)
target_link_libraries(ChaosTests PRIVATE spdlog::spdlog nlohmann_json::nlohmann_json imgui::imgui dbghelp.lib)
