cmake_minimum_required(VERSION 3.16)

# Version 0.X while in prerelease: scripts/bump_version.py adds 1 to X for each new version
# (docs/RELEASES.md). It is shown in the main menu's corner and by --version.
project(TemplarNoMisgivings VERSION 0.177 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
	set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "" FORCE)
endif()

# The ScummVM commit the code under scummvm/ was taken from (see UPSTREAM.md).
set(SCUMMVM_UPSTREAM_COMMIT "97e43e8f72ad73a2e43c0b0e7cb57c798ec91ffc")

set(SVM ${CMAKE_CURRENT_SOURCE_DIR}/scummvm)

# ---------------------------------------------------------------------------
# Dependencies
# ---------------------------------------------------------------------------
option(TEMPLAR_BUNDLED_SDL3 "Build SDL3 from source instead of using an installed one" OFF)
if(NOT TEMPLAR_BUNDLED_SDL3)
	find_package(SDL3 CONFIG QUIET)
endif()
if(NOT TARGET SDL3::SDL3)
	message(STATUS "Building SDL3 from source")
	include(FetchContent)
	FetchContent_Declare(SDL3
		GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
		GIT_TAG release-3.4.22
		GIT_SHALLOW TRUE)
	if(ANDROID)
		# SDL's Java side loads libSDL3.so itself (android/README.md).
		set(SDL_SHARED ON CACHE BOOL "" FORCE)
		set(SDL_STATIC OFF CACHE BOOL "" FORCE)
	else()
		set(SDL_SHARED OFF CACHE BOOL "" FORCE)
		set(SDL_STATIC ON CACHE BOOL "" FORCE)
	endif()
	set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
	set(SDL_TESTS OFF CACHE BOOL "" FORCE)
	set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
	FetchContent_MakeAvailable(SDL3)
endif()
find_package(ZLIB)
find_package(PNG)
find_package(Freetype)
# The engine's TrueType fonts (Vera.ttf in ultima8.dat) need FreeType: without
# it the in-game status bar has no font and the game crashes on New Game. The
# Android NDK ships no FreeType, so build it from source there (or wherever
# none is installed and TEMPLAR_BUNDLED_FREETYPE is on).
if(ANDROID)
	set(_templar_bundled_ft_default ON)
else()
	set(_templar_bundled_ft_default OFF)
endif()
option(TEMPLAR_BUNDLED_FREETYPE "Build FreeType from source when none is installed" ${_templar_bundled_ft_default})
if(NOT FREETYPE_FOUND AND TEMPLAR_BUNDLED_FREETYPE)
	message(STATUS "Building FreeType from source")
	include(FetchContent)
	FetchContent_Declare(freetype
		GIT_REPOSITORY https://github.com/freetype/freetype.git
		GIT_TAG VER-2-14-3
		GIT_SHALLOW TRUE)
	set(FT_DISABLE_ZLIB ON CACHE BOOL "" FORCE)
	set(FT_DISABLE_BZIP2 ON CACHE BOOL "" FORCE)
	set(FT_DISABLE_PNG ON CACHE BOOL "" FORCE)
	set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "" FORCE)
	set(FT_DISABLE_BROTLI ON CACHE BOOL "" FORCE)
	set(SKIP_INSTALL_ALL ON CACHE BOOL "" FORCE)
	set(_templar_saved_bsl ${BUILD_SHARED_LIBS})
	set(BUILD_SHARED_LIBS OFF)
	FetchContent_MakeAvailable(freetype)
	set(BUILD_SHARED_LIBS ${_templar_saved_bsl})
	if(NOT TARGET Freetype::Freetype)
		add_library(Freetype::Freetype ALIAS freetype)
	endif()
	set(FREETYPE_FOUND TRUE)
endif()
if(NOT FREETYPE_FOUND)
	message(WARNING "FreeType not found: the engine's TrueType fonts are disabled")
endif()

include(TestBigEndian)
test_big_endian(TEMPLAR_BIG_ENDIAN)
if(TEMPLAR_BIG_ENDIAN)
	set(SCUMM_BIG_ENDIAN 1)
else()
	set(SCUMM_LITTLE_ENDIAN 1)
endif()
if(CMAKE_SIZEOF_VOID_P EQUAL 8)
	set(SCUMM_64BITS 1)
endif()
if(ZLIB_FOUND)
	set(USE_ZLIB 1)
endif()
if(PNG_FOUND)
	set(USE_PNG 1)
endif()
if(FREETYPE_FOUND)
	set(USE_FREETYPE2 1)
endif()

configure_file(src/config.h.in ${CMAKE_CURRENT_BINARY_DIR}/config.h)

# ---------------------------------------------------------------------------
# Common compile settings for everything built from ScummVM-derived code
# ---------------------------------------------------------------------------
add_library(templar_options INTERFACE)
target_include_directories(templar_options INTERFACE
	${CMAKE_CURRENT_BINARY_DIR}          # config.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/shims # replacements for ScummVM GUI headers
	${SVM}
	${SVM}/engines
)
target_compile_definitions(templar_options INTERFACE
	HAVE_CONFIG_H
	USE_TEXT_CONSOLE_FOR_DEBUGGER
)
# The in-game debug menu (L3 + R3 or Ctrl+D: movement tuning) is in every build except
# releases: release.yml sets TEMPLAR_RELEASE_BUILD, or pass -DTEMPLAR_DEBUG_MENU=OFF.
if(DEFINED ENV{TEMPLAR_RELEASE_BUILD})
	set(TEMPLAR_DEBUG_MENU_DEFAULT OFF)
else()
	set(TEMPLAR_DEBUG_MENU_DEFAULT ON)
endif()
option(TEMPLAR_DEBUG_MENU "Build the in-game debug menu" ${TEMPLAR_DEBUG_MENU_DEFAULT})
if(TEMPLAR_DEBUG_MENU)
	target_compile_definitions(templar_options INTERFACE TEMPLAR_DEBUG_MENU)
endif()
message(STATUS "Debug menu: ${TEMPLAR_DEBUG_MENU}")
if(WIN32)
	target_compile_definitions(templar_options INTERFACE WIN32 _WIN32_WINNT=0x0601)
else()
	target_compile_definitions(templar_options INTERFACE POSIX)
endif()
if(MSVC)
	target_compile_options(templar_options INTERFACE /W3 /utf-8 /bigobj
		/wd4068 /wd4100 /wd4244 /wd4267 /wd4305 /wd4996)
	target_compile_definitions(templar_options INTERFACE _CRT_SECURE_NO_WARNINGS NOMINMAX)
else()
	target_compile_options(templar_options INTERFACE
		-Wall -Wno-unused-parameter -Wno-multichar -Wno-unknown-pragmas
		-Wno-reorder -Wno-sign-compare -fno-strict-aliasing
		$<$<COMPILE_LANGUAGE:CXX>:-Wno-class-memaccess -Wno-deprecated-copy>)
endif()
target_link_libraries(templar_options INTERFACE SDL3::SDL3)
if(ZLIB_FOUND)
	target_link_libraries(templar_options INTERFACE ZLIB::ZLIB)
endif()
if(PNG_FOUND)
	target_link_libraries(templar_options INTERFACE PNG::PNG)
endif()
if(FREETYPE_FOUND)
	target_link_libraries(templar_options INTERFACE Freetype::Freetype)
endif()

include(cmake/Sources.cmake)

# ScummVM framework (common/, graphics/, audio/, ...) as a static library, so
# the linker only pulls in the objects the engine actually uses.
# Templar's audio stages (src/audio/) live here too: ScummVM's mixer calls them.
file(GLOB TEMPLAR_AUDIO_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/audio/*.cpp)
add_library(scummvm_framework STATIC ${SCUMMVM_FRAMEWORK_SOURCES} ${TEMPLAR_AUDIO_SOURCES})
target_link_libraries(scummvm_framework PUBLIC templar_options)
target_include_directories(scummvm_framework PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
find_package(Threads REQUIRED)
target_link_libraries(scummvm_framework PUBLIC Threads::Threads)

# The Crusader / Ultima 8 engine.
file(GLOB_RECURSE ULTIMA8_SOURCES CONFIGURE_DEPENDS ${SVM}/engines/ultima/ultima8/*.cpp)
list(REMOVE_ITEM ULTIMA8_SOURCES ${SVM}/engines/ultima/ultima8/debugtools.cpp)
# Templar's own menus and UI (src/ui/), built with the engine they plug into.
file(GLOB TEMPLAR_UI_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/ui/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/src/game/*.cpp)
add_library(ultima8_engine STATIC ${ULTIMA8_SOURCES} ${TEMPLAR_UI_SOURCES})
target_link_libraries(ultima8_engine PUBLIC templar_options)
target_include_directories(ultima8_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)

# The game executable: SDL3 platform layer plus launcher.
if(ANDROID)
	# On Android the game is libmain.so, which SDL's activity loads and starts.
	add_library(templar SHARED ${TEMPLAR_PLATFORM_SOURCES})
	set_target_properties(templar PROPERTIES OUTPUT_NAME main)
	target_link_libraries(templar PRIVATE android log)
else()
	set(TEMPLAR_EXE_SOURCES ${TEMPLAR_PLATFORM_SOURCES})
	if(WIN32)
		# The program icon (the red "T" of the Android launcher icon): scripts/app_icon.py.
		enable_language(RC)
		list(APPEND TEMPLAR_EXE_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/packaging/windows/templar.rc)
	endif()
	add_executable(templar WIN32 ${TEMPLAR_EXE_SOURCES})
	set_target_properties(templar PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
endif()
target_include_directories(templar PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src
	$<$<COMPILE_LANGUAGE:RC>:${CMAKE_CURRENT_SOURCE_DIR}/packaging/windows>)
target_link_libraries(templar PRIVATE ultima8_engine scummvm_framework templar_options)
if(WIN32)
	target_link_libraries(templar PRIVATE shlwapi winmm winhttp)
	if(MINGW)
		target_link_options(templar PRIVATE -static-libgcc -static-libstdc++)
	endif()
endif()

# ultima8.dat: the engine's support data (fonts, ini tables), zipped at build time.
set(ULTIMA8_DAT_FILES
	Vera.ttf VeraBd.ttf Vera_copyright.txt pentagram.png
	regretweapons.ini remorsegame.ini remorseweapons.ini
	u8armour.ini u8english.ini u8french.ini u8game.ini u8german.ini
	u8japanese.ini u8monsters.ini u8spanish.ini u8weapons.ini)
set(ULTIMA8_DAT_DEPS "")
foreach(f ${ULTIMA8_DAT_FILES})
	list(APPEND ULTIMA8_DAT_DEPS ${CMAKE_CURRENT_SOURCE_DIR}/data/ultima8/${f})
endforeach()
add_custom_command(
	OUTPUT ${CMAKE_BINARY_DIR}/ultima8.dat
	COMMAND ${CMAKE_COMMAND} -E tar cf ${CMAKE_BINARY_DIR}/ultima8.dat --format=zip ${ULTIMA8_DAT_FILES}
	WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/data/ultima8
	DEPENDS ${ULTIMA8_DAT_DEPS}
	COMMENT "Packing ultima8.dat")
add_custom_target(ultima8_dat ALL DEPENDS ${CMAKE_BINARY_DIR}/ultima8.dat)
add_dependencies(templar ultima8_dat)

if(UNIX)
	# The update checker loads the system's libcurl when it needs it (src/platform/http.cpp).
	target_link_libraries(templar PRIVATE ${CMAKE_DL_LIBS})
endif()
if(UNIX AND NOT APPLE)
	# Release builds ship their shared libraries in lib/ beside the program.
	set_target_properties(templar PROPERTIES BUILD_RPATH "$ORIGIN/lib" INSTALL_RPATH "$ORIGIN/lib")
endif()

# Touch controls check (tests/touch), run by tests/run_tests.py --smoke-only.
if(NOT ANDROID)
	# Audio stages check (tests/audio): resamplers, limiter, music room, remaster.
	add_executable(templar-audio-test tests/audio/audio-test.cpp)
	set_target_properties(templar-audio-test PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
	target_link_libraries(templar-audio-test PRIVATE scummvm_framework templar_options)
	add_executable(templar-touch-test tests/touch/touch-test.cpp src/platform/touch-controls.cpp)
	set_target_properties(templar-touch-test PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
	target_include_directories(templar-touch-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
	target_link_libraries(templar-touch-test PRIVATE SDL3::SDL3)
	# Follow camera smoothing check (tests/camera): pure math, no engine.
	add_executable(templar-camera-test tests/camera/camera-test.cpp src/game/smooth-camera.cpp src/game/edge-camera.cpp)
	set_target_properties(templar-camera-test PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
	target_include_directories(templar-camera-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
	# Smooth actor motion and turn drawing (tests/motion): pure math, no engine.
	add_executable(templar-motion-test tests/motion/motion-test.cpp src/game/actor-smoothing.cpp)
	set_target_properties(templar-motion-test PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
	target_include_directories(templar-motion-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
	# The zoom and the HUD's own scale (tests/hud).
	add_executable(templar-hud-test tests/hud/hud-test.cpp src/game/hud-scale.cpp src/platform/zoom-math.cpp)
	set_target_properties(templar-hud-test PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
	target_include_directories(templar-hud-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
	# Stance icon shapes (tests/stance): scaling, outline, Scale3x smoothing, no engine.
	add_executable(templar-stance-test tests/stance/stance-test.cpp src/game/stance-icon.cpp)
	set_target_properties(templar-stance-test PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
	target_include_directories(templar-stance-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
	# Black frame insertion check (tests/bfi): pure math, no engine.
	add_executable(templar-bfi-test tests/bfi/bfi-test.cpp src/platform/bfi.cpp)
	set_target_properties(templar-bfi-test PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
	target_include_directories(templar-bfi-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
	# Scanlines and CRT at whole and in-between zooms (tests/filter): no bands, no engine.
	add_executable(templar-filter-test tests/filter/filter-test.cpp src/platform/screen-filter.cpp)
	set_target_properties(templar-filter-test PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
	target_include_directories(templar-filter-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
	target_link_libraries(templar-filter-test PRIVATE scummvm_framework)
	# Full screen aspect ratio box (tests/aspect): pillarboxes, letterboxes, no engine.
	add_executable(templar-aspect-test tests/aspect/aspect-test.cpp src/platform/aspect.cpp src/platform/zoom-math.cpp)
	set_target_properties(templar-aspect-test PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
	target_include_directories(templar-aspect-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
	# Modern movement's arithmetic (tests/movement): speeds, start skipping, analog, no engine.
	add_executable(templar-movement-test tests/movement/movement-test.cpp src/game/movement-logic.cpp)
	set_target_properties(templar-movement-test PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
	target_include_directories(templar-movement-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
	# Minimap rooms (tests/rooms): rooms, doors, reachability, no engine.
	add_executable(templar-rooms-test tests/rooms/rooms-test.cpp src/game/map-rooms-logic.cpp)
	set_target_properties(templar-rooms-test PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
	target_include_directories(templar-rooms-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
	# Rotating autosaves (tests/autosave): timing and slot rotation, no engine.
	add_executable(templar-autosave-test tests/autosave/autosave-test.cpp src/game/autosave-logic.cpp)
	set_target_properties(templar-autosave-test PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
	target_include_directories(templar-autosave-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
	# Shot spread rules (tests/combat): dodge windows, crouched aim bonus, no engine.
	add_executable(templar-combat-test tests/combat/combat-test.cpp src/game/combat-logic.cpp src/game/reticle-art.cpp)
	set_target_properties(templar-combat-test PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
	target_include_directories(templar-combat-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
	# Update checker (tests/update): versions, release JSON, SHA-256, zips, the file swap,
	# downloads from a local server; tests/update/test_update.py drives it.
	add_executable(templar-update-test tests/update/update-test.cpp src/platform/update-logic.cpp src/platform/http.cpp)
	set_target_properties(templar-update-test PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
	target_include_directories(templar-update-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
	target_link_libraries(templar-update-test PRIVATE ZLIB::ZLIB ${CMAKE_DL_LIBS})
	if(WIN32)
		target_link_libraries(templar-update-test PRIVATE winhttp)
	endif()
	# Bullet tracer streaks (tests/tracers): head, tail and draining, no engine.
	add_executable(templar-tracers-test tests/tracers/tracers-test.cpp src/game/bullet-tracers.cpp)
	set_target_properties(templar-tracers-test PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
	target_include_directories(templar-tracers-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
endif()

enable_testing()
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_FOUND AND NOT ANDROID)
	add_test(NAME smoke COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_tests.py
		--exe $<TARGET_FILE:templar> --smoke-only)
endif()
