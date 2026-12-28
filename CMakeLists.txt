cmake_minimum_required(VERSION 3.20)
project(SilverDawn VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(BD_BUILD_TESTS "Build the unit tests" ON)
option(BD_SANITIZE "Build with AddressSanitizer and UBSan (GCC/Clang)" OFF)
option(BD_SANITIZE_THREAD "Build with ThreadSanitizer (GCC/Clang); not with BD_SANITIZE" OFF)
option(BD_WERROR "Treat compiler warnings as errors" OFF)
option(BD_BUILD_APP "Build the game window, silver-dawn (needs SDL 3)" ON)
option(BD_SYSTEM_SDL "Use an installed SDL 3 instead of building the pinned release" OFF)
option(BD_STATIC_RUNTIME "Link the C/C++ runtime statically, for release packages" OFF)

# Release packages should run without installing a compiler runtime. Not
# compatible with BD_SANITIZE. No effect on macOS, which has no static libc.
if(BD_STATIC_RUNTIME)
  if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # Fully static, except for programs that set BD_SYSTEM_LIBC: the window,
    # which loads the system's display, sound and controller libraries while
    # it runs, and so must use the system's C library. Its C++ runtime is
    # still linked in. Shared libraries are loaded into such a program, so
    # they are linked the same way.
    set(bd_system_libc
        "$<OR:$<BOOL:$<TARGET_PROPERTY:BD_SYSTEM_LIBC>>,$<STREQUAL:$<TARGET_PROPERTY:TYPE>,SHARED_LIBRARY>,$<STREQUAL:$<TARGET_PROPERTY:TYPE>,MODULE_LIBRARY>>")
    add_link_options("$<IF:${bd_system_libc},-static-libstdc++,-static>" "$<${bd_system_libc}:-static-libgcc>")
  endif()
endif()

# Every build identifies itself, so that output pasted into a bug report can
# be matched to the build that produced it. Release builds set BD_BUILD_ID to
# the label of their release tag.
set(BD_BUILD_ID "dev" CACHE STRING "Build label appended to the version, e.g. pre.12")
set(BD_COMMIT "" CACHE STRING "Short hash of the source revision being built")
set(BD_VERSION_STRING "${PROJECT_VERSION}-${BD_BUILD_ID}")
if(BD_COMMIT)
  string(APPEND BD_VERSION_STRING " (${BD_COMMIT})")
endif()
# What the built game (the game library, built on the player's computer from
# their ROM) depends on: the translator's files and the runtime files that go
# into it, and the builder's library revision (LIBRARY_REVISION in
# tools/gamebuilder/build_game.py, raised when the way the library is
# compiled changes). A game built with the same works with this program,
# whatever its own version; the launcher asks for a new build only when one
# of them changed. The builder's script itself (its steps, messages, how many
# jobs run), the translator's README and the developers' helper scripts are
# not part of it: changing them needs no new build. tools/ci/game_key.py
# makes the same key, for the tests and for the keys of earlier releases
# (src/runtime/earlier_game_keys.h).
file(GLOB_RECURSE bd_game_inputs LIST_DIRECTORIES false "${CMAKE_SOURCE_DIR}/tools/translator/*")
list(FILTER bd_game_inputs EXCLUDE REGEX "(/__pycache__/|\\.pyc$|/README\\.md$|/check_runtime_header\\.py$)")
foreach(bd_file ds_cpu.h translated_table.h game_library.h game_library_glue.cpp)
  list(APPEND bd_game_inputs "${CMAKE_SOURCE_DIR}/src/runtime/${bd_file}")
endforeach()
list(SORT bd_game_inputs)
set(bd_game_list "")
# With the lines ended as in the repository (LF): a checkout on Windows, whose
# lines end in CR LF, has the same key.
foreach(bd_file IN LISTS bd_game_inputs)
  file(READ "${bd_file}" bd_file_text)
  string(REPLACE "\r\n" "\n" bd_file_text "${bd_file_text}")
  string(SHA256 bd_file_hash "${bd_file_text}")
  file(RELATIVE_PATH bd_file_name "${CMAKE_SOURCE_DIR}" "${bd_file}")
  string(APPEND bd_game_list "${bd_file_name} ${bd_file_hash}\n")
endforeach()
file(STRINGS "${CMAKE_SOURCE_DIR}/tools/gamebuilder/build_game.py" bd_library_revision REGEX "^LIBRARY_REVISION = [0-9]+")
if(NOT bd_library_revision)
  message(FATAL_ERROR "tools/gamebuilder/build_game.py has no LIBRARY_REVISION = <number> line")
endif()
string(REGEX MATCH "[0-9]+" bd_library_revision "${bd_library_revision}")
string(APPEND bd_game_list "library revision ${bd_library_revision}\n")
string(SHA256 bd_game_hash "${bd_game_list}")
string(SUBSTRING "${bd_game_hash}" 0 16 BD_GAME_KEY)
list(APPEND bd_game_inputs "${CMAKE_SOURCE_DIR}/tools/gamebuilder/build_game.py")
# A change to any of them configures again, for a new key.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${bd_game_inputs})
configure_file(src/core/version.h.in ${CMAKE_BINARY_DIR}/generated/core/version.h @ONLY)

# Shared compile settings. Every Silver Dawn target links this.
add_library(bd_build_flags INTERFACE)
if(MSVC)
  target_compile_options(bd_build_flags INTERFACE /W4 /permissive- /utf-8)
  if(BD_WERROR)
    target_compile_options(bd_build_flags INTERFACE /WX)
  endif()
else()
  target_compile_options(bd_build_flags INTERFACE -Wall -Wextra -Wpedantic -Wshadow)
  if(BD_WERROR)
    target_compile_options(bd_build_flags INTERFACE -Werror)
  endif()
  if(BD_SANITIZE)
    target_compile_options(bd_build_flags INTERFACE -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(bd_build_flags INTERFACE -fsanitize=address,undefined)
  endif()
  # ThreadSanitizer: the worker threads and the pipelined emulation
  # (docs/DEVELOPMENT.md, "The thread model") checked for data races.
  if(BD_SANITIZE_THREAD)
    if(BD_SANITIZE)
      message(FATAL_ERROR "BD_SANITIZE_THREAD cannot be used with BD_SANITIZE")
    endif()
    target_compile_options(bd_build_flags INTERFACE -fsanitize=thread -fno-omit-frame-pointer)
    target_link_options(bd_build_flags INTERFACE -fsanitize=thread)
  endif()
endif()

# Module dependency rule: core <- platform, core <- rom. Nothing in core, platform
# or rom may depend on rendering, audio or input (see docs/ARCHITECTURE.md).

add_library(bd_core STATIC
  src/core/checksum.cpp
  src/core/i18n.cpp
  src/core/i18n_de.cpp
  src/core/i18n_es.cpp
  src/core/i18n_fr.cpp
  src/core/i18n_it.cpp
  src/core/log.cpp
  src/core/pixel_kernels.cpp
  src/core/result.cpp
  src/core/sha1.cpp
  src/core/sha256.cpp
  src/core/workers.cpp
)
find_package(Threads REQUIRED)
target_include_directories(bd_core PUBLIC src ${CMAKE_BINARY_DIR}/generated)
target_link_libraries(bd_core PUBLIC bd_build_flags Threads::Threads)

# The frame log (src/debug/frame_log.h): what each frame costs. Its timing is
# all in the header, which bd_nds and bd_runtime use too; this is its file.
add_library(bd_debug STATIC src/debug/frame_log_file.cpp src/debug/gpu_info.cpp src/debug/perf_report.cpp)
target_link_libraries(bd_debug PUBLIC bd_core)

# The asset dump (src/debug/asset_dump.h): the game's textures as PNG files,
# its sounds and music as Ogg Vorbis files, in the user data folder.
add_library(bd_asset_dump STATIC src/debug/asset_dump.cpp)
target_link_libraries(bd_asset_dump PUBLIC bd_core PRIVATE bd_audio bd_gfx bd_nds)

add_library(bd_platform STATIC
  src/platform/crash_log.cpp
  src/platform/frame_clock.cpp
  src/platform/paths.cpp
  src/platform/settings.cpp
)
target_link_libraries(bd_platform PUBLIC bd_core)

add_library(bd_rom STATIC
  src/rom/arm9.cpp
  src/rom/compression.cpp
  src/rom/export_path.cpp
  src/rom/file_format.cpp
  src/rom/game_id.cpp
  src/rom/narc.cpp
  src/rom/nds_header.cpp
  src/rom/nitrofs.cpp
  src/rom/overlay.cpp
  src/rom/program_code.cpp
  src/rom/rom.cpp
  src/rom/sdat.cpp
)
target_link_libraries(bd_rom PUBLIC bd_core)

# Decodes the game's own formats, from the player's ROM, into what the
# program can show.
add_library(bd_assets STATIC src/assets/font.cpp src/assets/screen_picture.cpp src/assets/texture_picture.cpp src/assets/game_text.cpp)
target_link_libraries(bd_assets PUBLIC bd_rom)

# The Ogg Vorbis decoder (third_party/stb), compiled as it comes: without
# this project's warning flags or the sanitizers, and always optimised.
add_library(bd_stb_vorbis STATIC third_party/stb/stb_vorbis.c)
target_include_directories(bd_stb_vorbis PUBLIC third_party/stb)
if(MSVC)
  target_compile_options(bd_stb_vorbis PRIVATE /w /O2)
else()
  target_compile_options(bd_stb_vorbis PRIVATE -w -O2)
endif()

# The Ogg Vorbis encoder, for the asset dump's sounds (Debug, Dump assets):
# libogg and libvorbis (BSD-3-Clause licence, Xiph.Org), downloaded by the
# build like SDL, at pinned releases checked by their SHA-256. Their own
# CMake files are not used (libvorbis's looks for an installed libogg):
# SOURCE_SUBDIR names a folder that does not exist, so only the sources are
# fetched, and the encoder's files are built here, as they come, without
# this project's warning flags or the sanitizers. ogg/config_types.h, which
# libogg's own build makes, is written here from <stdint.h>.
include(FetchContent)
FetchContent_Declare(bd_libogg
  URL https://github.com/xiph/ogg/releases/download/v1.3.5/libogg-1.3.5.tar.gz
  URL_HASH SHA256=0eb4b4b9420a0f51db142ba3f9c64b333f826532dc0f48c6410ae51f4799b664
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  SOURCE_SUBDIR not-built-by-its-own-cmake)
FetchContent_Declare(bd_libvorbis
  URL https://github.com/xiph/vorbis/releases/download/v1.3.7/libvorbis-1.3.7.tar.gz
  URL_HASH SHA256=0e982409a9c3fc82ee06e08205b1355e5c6aa4c36bca58146ef399621b0ce5ab
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  SOURCE_SUBDIR not-built-by-its-own-cmake)
FetchContent_MakeAvailable(bd_libogg bd_libvorbis)
set(bd_ogg_config ${CMAKE_BINARY_DIR}/generated/ogg_config)
file(WRITE ${bd_ogg_config}/ogg/config_types.h.new
  "#ifndef __CONFIG_TYPES_H__\n#define __CONFIG_TYPES_H__\n#include <stdint.h>\n"
  "typedef int16_t ogg_int16_t;\ntypedef uint16_t ogg_uint16_t;\n"
  "typedef int32_t ogg_int32_t;\ntypedef uint32_t ogg_uint32_t;\n"
  "typedef int64_t ogg_int64_t;\ntypedef uint64_t ogg_uint64_t;\n#endif\n")
configure_file(${bd_ogg_config}/ogg/config_types.h.new ${bd_ogg_config}/ogg/config_types.h COPYONLY)
set(bd_vorbis_lib ${bd_libvorbis_SOURCE_DIR}/lib)
add_library(bd_vorbis_encoder STATIC
  ${bd_libogg_SOURCE_DIR}/src/bitwise.c ${bd_libogg_SOURCE_DIR}/src/framing.c
  ${bd_vorbis_lib}/mdct.c ${bd_vorbis_lib}/smallft.c ${bd_vorbis_lib}/block.c ${bd_vorbis_lib}/envelope.c
  ${bd_vorbis_lib}/window.c ${bd_vorbis_lib}/lsp.c ${bd_vorbis_lib}/lpc.c ${bd_vorbis_lib}/analysis.c
  ${bd_vorbis_lib}/synthesis.c ${bd_vorbis_lib}/psy.c ${bd_vorbis_lib}/info.c ${bd_vorbis_lib}/floor1.c
  ${bd_vorbis_lib}/floor0.c ${bd_vorbis_lib}/res0.c ${bd_vorbis_lib}/mapping0.c ${bd_vorbis_lib}/registry.c
  ${bd_vorbis_lib}/codebook.c ${bd_vorbis_lib}/sharedbook.c ${bd_vorbis_lib}/lookup.c ${bd_vorbis_lib}/bitrate.c
  ${bd_vorbis_lib}/vorbisenc.c)
target_include_directories(bd_vorbis_encoder
  PUBLIC ${bd_libogg_SOURCE_DIR}/include ${bd_ogg_config} ${bd_libvorbis_SOURCE_DIR}/include
  PRIVATE ${bd_vorbis_lib})
if(MSVC)
  target_compile_options(bd_vorbis_encoder PRIVATE /w /O2)
  target_compile_definitions(bd_vorbis_encoder PRIVATE _CRT_SECURE_NO_WARNINGS _USE_MATH_DEFINES)
else()
  target_compile_options(bd_vorbis_encoder PRIVATE -w -O2)
  find_library(BD_LIBM m)
  if(BD_LIBM)
    target_link_libraries(bd_vorbis_encoder PRIVATE ${BD_LIBM})
  endif()
endif()

# The program's sound: the mixer, the resampler and the replacement music
# (src/audio). No window or device: the app plays what it mixes.
add_library(bd_audio STATIC
  src/audio/mixer.cpp
  src/audio/music_pack.cpp
  src/audio/music_replacer.cpp
  src/audio/music_voice.cpp
  src/audio/rate_control.cpp
  src/audio/time_stretch.cpp
  src/audio/ogg_writer.cpp
  src/audio/resampler.cpp
  src/audio/vorbis_file.cpp
)
target_link_libraries(bd_audio PUBLIC bd_rom PRIVATE bd_stb_vorbis bd_vorbis_encoder)

# The fallback interpreter. This target wraps third-party code that is
# compiled as it comes: without this project's warning flags, and without the
# sanitizers, whose findings in it would not be ours to act on.
add_library(bd_arm_core STATIC src/runtime/interp/arm_core_skyemu.c)
target_include_directories(bd_arm_core PUBLIC src/runtime/interp PRIVATE third_party/skyemu)
set_target_properties(bd_arm_core PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON)
# Always optimised: an interpreter built without optimisation is several
# times slower, which shows directly in the test times.
if(MSVC)
  target_compile_options(bd_arm_core PRIVATE /w /O2)
  string(REGEX REPLACE "/RTC[^ ]*" "" CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG}")
else()
  target_compile_options(bd_arm_core PRIVATE -w -O2)
endif()

# Runs translated code with the interpreter behind it. Built against the
# processor model in src/runtime/ds_cpu.h, the same header translated code uses.
add_library(bd_runtime STATIC src/runtime/machine.cpp)
target_include_directories(bd_runtime PUBLIC src/runtime)
target_link_libraries(bd_runtime PUBLIC bd_build_flags PRIVATE bd_arm_core)

# Loads the game library (src/runtime/game_library.h) built from the player's
# ROM. Kept apart from bd_runtime: loading a library needs the system's C
# library, which the fully static tools do not have.
add_library(bd_game_library_host STATIC src/runtime/game_library_host.cpp)
target_link_libraries(bd_game_library_host PUBLIC bd_runtime ${CMAKE_DL_LIBS})

# The console around the processor: memory map and hardware.
add_library(bd_nds STATIC
  src/nds/arm9_bus.cpp
  src/nds/arm9_io.cpp
  src/nds/bios.cpp
  src/nds/bios_code.cpp
  src/nds/bios_rom.cpp
  src/nds/cartridge.cpp
  src/nds/console.cpp
  src/nds/dma.cpp
  src/nds/display.cpp
  src/nds/display_engine.cpp
  src/nds/wide_hud.cpp
  src/nds/title_logo.cpp
  src/nds/frame_2d.cpp
  src/nds/geometry_engine.cpp
  src/nds/scene_blend.cpp
  src/nds/polygon_outline.cpp
  src/nds/polygon_renderer.cpp
  src/nds/smooth_models.cpp
  src/nds/backdrop_smoothing.cpp
  src/nds/figure_pack.cpp
  src/nds/texture_filter.cpp
  src/nds/scene_dump.cpp
  src/nds/interrupts.cpp
  src/nds/ipc.cpp
  src/nds/keypad.cpp
  src/nds/math_unit.cpp
  src/nds/program.cpp
  src/nds/save_backups.cpp
  src/nds/save_keeper.cpp
  src/nds/save_memory.cpp
  src/nds/second_processor.cpp
  src/nds/sequence_player.cpp
  src/nds/sound_driver.cpp
  src/nds/sound_hardware.cpp
  src/nds/sound_interpolation.cpp
  src/nds/system_control.cpp
  src/nds/timeline.cpp
  src/nds/timers.cpp
  src/nds/user_settings.cpp
  src/nds/video_memory.cpp
  src/nds/video_timing.cpp
  src/nds/wave.cpp)
target_include_directories(bd_nds PUBLIC src)
target_link_libraries(bd_nds PUBLIC bd_build_flags bd_runtime bd_rom)

# Presentation rules and input mapping: what the window needs that does not
# need a window, so that it can be tested without one.
# The PNG writer of the stb libraries (third_party/stb), for the asset dump,
# compiled as it comes, like stb_vorbis.
add_library(bd_stb_image_write STATIC src/gfx/stb_image_write_impl.c src/gfx/stb_image_impl.c)
target_include_directories(bd_stb_image_write PUBLIC third_party/stb)
if(MSVC)
  target_compile_options(bd_stb_image_write PRIVATE /w /O2)
else()
  target_compile_options(bd_stb_image_write PRIVATE -w -O2)
endif()
add_library(bd_gfx STATIC src/gfx/png_file.cpp src/gfx/text_finder.cpp src/gfx/text_reader.cpp src/gfx/screen_image.cpp src/gfx/screen_layout.cpp)
target_link_libraries(bd_gfx PUBLIC bd_core bd_assets PRIVATE bd_stb_image_write)
# Video clips (F9, src/app/clip_recorder.h): the window and the game's sound
# as a WebM file, its pictures VP9 (libvpx) and its sound Opus (libopus),
# both under the BSD-3-Clause licence and free of royalties (libvpx with
# Google's patent grant). They are taken as installed and linked
# statically: on Linux the distribution's (libvpx-dev, libopus-dev), on
# Windows vcpkg's (libvpx and opus, x64-windows-static; their folder in
# CMAKE_PREFIX_PATH). BD_VIDEO_CLIPS: AUTO builds with them where they are
# found, ON requires them (the release packages), OFF leaves clips out.
set(BD_VIDEO_CLIPS AUTO CACHE STRING "Video clips with libvpx and libopus: AUTO, ON or OFF")
set(BD_HAVE_VIDEO_CLIPS OFF)
if(NOT BD_VIDEO_CLIPS STREQUAL "OFF")
  find_path(BD_VPX_INCLUDE_DIR vpx/vp8cx.h)
  find_library(BD_VPX_LIBRARY NAMES ${CMAKE_STATIC_LIBRARY_PREFIX}vpx${CMAKE_STATIC_LIBRARY_SUFFIX} vpx vpxmt libvpx)
  find_path(BD_OPUS_INCLUDE_DIR opus/opus.h)
  find_library(BD_OPUS_LIBRARY NAMES ${CMAKE_STATIC_LIBRARY_PREFIX}opus${CMAKE_STATIC_LIBRARY_SUFFIX} opus libopus)
  if(BD_VPX_INCLUDE_DIR AND BD_VPX_LIBRARY AND BD_OPUS_INCLUDE_DIR AND BD_OPUS_LIBRARY)
    set(BD_HAVE_VIDEO_CLIPS ON)
    message(STATUS "Video clips: ${BD_VPX_LIBRARY}, ${BD_OPUS_LIBRARY}")
  elseif(BD_VIDEO_CLIPS STREQUAL "ON")
    message(FATAL_ERROR "BD_VIDEO_CLIPS is ON, but libvpx or libopus was not found (see docs/DEVELOPMENT.md)")
  else()
    message(STATUS "Video clips: left out (libvpx or libopus not found)")
  endif()
endif()
add_library(bd_media STATIC src/media/webm_writer.cpp src/media/clip_plan.cpp src/media/clip_encoder.cpp)
target_link_libraries(bd_media PUBLIC bd_core)
if(BD_HAVE_VIDEO_CLIPS)
  target_compile_definitions(bd_media PUBLIC BD_HAVE_VIDEO_CLIPS=1)
  target_include_directories(bd_media SYSTEM PRIVATE ${BD_VPX_INCLUDE_DIR} ${BD_OPUS_INCLUDE_DIR})
  target_link_libraries(bd_media PRIVATE ${BD_VPX_LIBRARY} ${BD_OPUS_LIBRARY})
  if(UNIX)
    target_link_libraries(bd_media PRIVATE m)
  endif()
else()
  target_compile_definitions(bd_media PUBLIC BD_HAVE_VIDEO_CLIPS=0)
endif()
add_library(bd_input STATIC src/input/bindings.cpp src/input/pad_glyphs.cpp)
target_link_libraries(bd_input PUBLIC bd_core)
# What Silver Dawn knows of the game itself: the skip of the opening,
# walking with the stick and the party walking behind the leader.
add_library(bd_game STATIC src/game/menu_wheel.cpp src/game/menu_click.cpp src/game/quick_heal.cpp src/game/quick_heal_slot.cpp src/game/psynergy_wheel.cpp src/game/opening_skip.cpp src/game/stick_walk.cpp src/game/party_follow.cpp src/game/encounter_rate.cpp src/game/battle_enemies.cpp src/game/fought_enemies.cpp src/game/practice_battle.cpp src/game/djinn_count.cpp src/game/djinn_places.cpp src/game/treasure.cpp src/game/heap_extension.cpp src/game/texture_slot_extension.cpp src/game/r_shortcut.cpp)
target_link_libraries(bd_game PUBLIC bd_core bd_runtime bd_rom)
# What the window program's own screens show and keep, without the screens:
# the settings and their descriptions, and following the game builder.
# What is new in this version, for the launcher's page shown after an
# update (ui/whats_new.h): made from the commits' release notes by
# tools/release/whats_new.py at every build, which writes the file only when
# it changed. Without Python, or outside a git checkout, the list is empty.
set(bd_whats_new ${CMAKE_BINARY_DIR}/generated/ui/whats_new_notes.cpp)
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
  add_custom_target(bd_whats_new_notes
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/release/whats_new.py --repo ${CMAKE_SOURCE_DIR}
            --version ${PROJECT_VERSION} --build-id ${BD_BUILD_ID} --out ${bd_whats_new}
    BYPRODUCTS ${bd_whats_new}
    COMMENT "Listing what is new in this version"
    VERBATIM)
endif()
if(NOT EXISTS ${bd_whats_new})
  file(WRITE ${bd_whats_new} "#include \"ui/whats_new.h\"\nnamespace bd::ui {\n"
       "std::span<const NotesSection> embedded_release_notes() { return {}; }\n}  // namespace bd::ui\n")
endif()
add_library(bd_ui STATIC src/ui/build_progress.cpp src/ui/game_settings.cpp src/ui/problem_report.cpp
            src/ui/recommended_settings.cpp
            src/ui/save_summary.cpp src/ui/party_view.cpp src/ui/update_check.cpp src/ui/mod_package.cpp src/ui/music_download.cpp
            src/ui/whats_new.cpp src/ui/motion.cpp src/ui/message_dialog.cpp ${bd_whats_new})
target_link_libraries(bd_ui PUBLIC bd_platform bd_gfx bd_input bd_assets)
if(TARGET bd_whats_new_notes)
  add_dependencies(bd_ui bd_whats_new_notes)
endif()

add_executable(bdtool tools/bdtool/main.cpp tools/bdtool/boot.cpp)
target_link_libraries(bdtool PRIVATE bd_rom bd_platform bd_nds)

# The game in a window. SDL 3 (zlib licence) is the window, input and,
# later, sound layer. Unless an installed one is asked for, a pinned release
# is downloaded, checked against its hash and built as a static library with
# the rest, so that packages need no SDL installed.
if(BD_BUILD_APP)
  if(BD_SYSTEM_SDL)
    find_package(SDL3 REQUIRED CONFIG)
    set(BD_SDL_TARGET SDL3::SDL3)
  else()
    include(FetchContent)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    set(SDL_TESTS OFF CACHE BOOL "" FORCE)
    set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(SDL3
      URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.12/SDL3-3.4.12.tar.gz
      URL_HASH SHA256=f07b958a9ac5020fb7a44cadb957f658b2149c3c8abb4f63145fac9303249db7
      DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_MakeAvailable(SDL3)
    set(BD_SDL_TARGET SDL3::SDL3-static)
  endif()
  # Dear ImGui (MIT licence), which draws the program's own screens: the
  # launcher, the settings book and the game builder's page. Third-party code,
  # compiled as it comes, without this project's warning flags.
  add_library(bd_imgui STATIC
    third_party/imgui/imgui.cpp
    third_party/imgui/imgui_draw.cpp
    third_party/imgui/imgui_tables.cpp
    third_party/imgui/imgui_widgets.cpp
    third_party/imgui/backends/imgui_impl_sdl3.cpp
    third_party/imgui/backends/imgui_impl_sdlrenderer3.cpp)
  target_include_directories(bd_imgui PUBLIC third_party/imgui)
  target_compile_features(bd_imgui PUBLIC cxx_std_20)
  target_link_libraries(bd_imgui PUBLIC ${BD_SDL_TARGET})
  if(MSVC)
    target_compile_options(bd_imgui PRIVATE /w)
  else()
    target_compile_options(bd_imgui PRIVATE -w)
  endif()

  # The window program, but for main.cpp, which silver-dawn and
  # bright-dawn-game each compile for themselves.
  add_library(bd_app STATIC
    src/app/app.cpp
    src/app/audio_out.cpp
    src/app/build_tools.cpp
    src/app/vcdiff.cpp
    src/app/child_process.cpp
    src/app/game_font.cpp
    src/app/hang_watch.cpp
    src/app/fetch.cpp
    src/app/frame_packet.cpp
    src/app/game_screen.cpp
    src/app/hardware_3d.cpp
    src/app/gui.cpp
    src/app/launcher.cpp
    src/app/menu_skin.cpp
    src/app/side_menu.cpp
    src/app/psynergy_wheel_view.cpp
    src/app/hd_text.cpp
    src/app/tracker_look.cpp
    src/app/character_layer.cpp
    src/app/texture_pack.cpp
    src/app/menu_widgets.cpp
    src/app/message_dialog.cpp
    src/app/settings_book.cpp
    src/app/system_info.cpp
    src/app/frame_overlay.cpp
    src/app/clip_recorder.cpp
    src/app/controls_page.cpp
    src/app/update_check.cpp
    src/app/mod_install.cpp
    src/app/patch_rom_search.cpp
    src/app/mod_update.cpp
    src/app/music_download.cpp
    src/app/self_update.cpp)
  target_include_directories(bd_app PUBLIC src)
  # The build type, for the performance report (empty when none was named).
  target_compile_definitions(bd_app PRIVATE "BD_BUILD_TYPE=\"$<CONFIG>\"")
  target_link_libraries(bd_app PUBLIC bd_audio bd_nds bd_gfx bd_input bd_game bd_platform bd_ui bd_imgui bd_game_library_host bd_assets bd_debug bd_asset_dump bd_media
                        ${BD_SDL_TARGET})

  # The game runs on the main thread, and translated code nests native calls
  # as the game nests its own (up to runtime::Machine::kDeepestNesting deep,
  # a few hundred bytes each). Windows gives a program's main thread 1 MB of
  # stack unless the program asks for more; 16 MB leaves a wide margin.
  # Elsewhere the system decides (8 MB on Linux).
  function(bd_main_stack target)
    if(WIN32)
      if(MSVC)
        target_link_options(${target} PRIVATE /STACK:16777216)
      else()
        target_link_options(${target} PRIVATE -Wl,--stack,16777216)
      endif()
    endif()
  endfunction()

  # WIN32: on Windows a window program, which opens no console. There it
  # carries the icon too.
  set(BD_PROGRAM_ICON "")
  if(WIN32)
    set(BD_PROGRAM_ICON src/app/icon/silver-dawn.rc)
  endif()
  add_executable(silver-dawn WIN32 src/app/main.cpp ${BD_PROGRAM_ICON})
  target_link_libraries(silver-dawn PRIVATE bd_app)
  set_target_properties(silver-dawn PROPERTIES BD_SYSTEM_LIBC ON)
  bd_main_stack(silver-dawn)

  # The game with its code translated to C++, from the user's own ROM by
  # tools/gamebuilder/build_game.py. The translation is derived from the
  # game, so it is made on the user's machine, outside this repository, and
  # is never part of a package. BD_TRANSLATED_DIR is what translate_game.py
  # wrote: table.cpp and a folder of code_NNN.cpp files per module.
  set(BD_TRANSLATED_DIR "" CACHE PATH "Translated game code to build bright-dawn-game from")
  if(BD_TRANSLATED_DIR)
    if(NOT EXISTS "${BD_TRANSLATED_DIR}/table.cpp")
      message(FATAL_ERROR "BD_TRANSLATED_DIR: no table.cpp in ${BD_TRANSLATED_DIR}")
    endif()
    file(GLOB BD_TRANSLATED_SOURCES CONFIGURE_DEPENDS "${BD_TRANSLATED_DIR}/*/code_*.cpp")
    list(LENGTH BD_TRANSLATED_SOURCES BD_TRANSLATED_COUNT)
    message(STATUS "Translated game: ${BD_TRANSLATED_COUNT} files in ${BD_TRANSLATED_DIR}")
    # Generated code: compiled as it comes, without this project's warning
    # flags. Each file includes its module's functions.h from its own folder.
    add_library(bd_translated_game STATIC "${BD_TRANSLATED_DIR}/table.cpp" ${BD_TRANSLATED_SOURCES})
    target_include_directories(bd_translated_game PRIVATE src/runtime)
    target_compile_features(bd_translated_game PRIVATE cxx_std_20)
    if(MSVC)
      target_compile_options(bd_translated_game PRIVATE /w /bigobj)
    else()
      target_compile_options(bd_translated_game PRIVATE -w)
    endif()
    add_executable(bright-dawn-game WIN32 src/app/main.cpp ${BD_PROGRAM_ICON})
    target_compile_definitions(bright-dawn-game PRIVATE BD_TRANSLATED_GAME=1)
    target_link_libraries(bright-dawn-game PRIVATE bd_app bd_translated_game)
    set_target_properties(bright-dawn-game PROPERTIES BD_SYSTEM_LIBC ON)
    bd_main_stack(bright-dawn-game)
  endif()
endif()

# What a player gets (cmake --install): the game's window, the licences that
# come with it, and what building the game from their ROM needs. The
# developer tools, tests and documents stay in the repository. The GPL is
# this project's; the MIT licences of SkyEmu and Dear ImGui must accompany
# copies of their code, which the program contains, as must the BSD licences
# of libogg and libvorbis; SDL's zlib licence does not ask for it, but it is
# shipped too.
if(TARGET silver-dawn)
  install(TARGETS silver-dawn RUNTIME DESTINATION .)
  install(FILES third_party/imgui/LICENSE.txt DESTINATION licenses RENAME DearImGui.txt)
  install(FILES third_party/stb/LICENSE.txt DESTINATION licenses RENAME stb.txt)
  install(FILES ${bd_libogg_SOURCE_DIR}/COPYING DESTINATION licenses RENAME libogg.txt)
  install(FILES ${bd_libvorbis_SOURCE_DIR}/COPYING DESTINATION licenses RENAME libvorbis.txt)
  install(FILES third_party/melonds/NOTICE.txt DESTINATION licenses RENAME melonDS.txt)
  install(FILES third_party/mplus1p/OFL.txt DESTINATION licenses RENAME MPLUS1p.txt)
  if(BD_HAVE_VIDEO_CLIPS)
    install(FILES third_party/libvpx/LICENSE.txt DESTINATION licenses RENAME libvpx.txt)
    install(FILES third_party/opus/COPYING.txt DESTINATION licenses RENAME opus.txt)
  endif()
  if(NOT BD_SYSTEM_SDL)
    install(FILES ${sdl3_SOURCE_DIR}/LICENSE.txt DESTINATION licenses RENAME SDL3.txt)
  endif()
  # The builder: the program's launcher builds the game library on the
  # player's computer with these (tools/gamebuilder/build_game.py): the
  # translator, which turns the game's code from their ROM into C++ there,
  # and the headers and glue the translated code is compiled with. The
  # program itself reads the code out of the ROM. Nothing of the game is in
  # it.
  install(FILES LICENSE DESTINATION builder)
  install(FILES src/runtime/ds_cpu.h src/runtime/translated_table.h src/runtime/game_library.h
                src/runtime/game_library_glue.cpp DESTINATION builder/src/runtime)
  install(DIRECTORY tools/gamebuilder tools/translator DESTINATION builder/tools
          PATTERN "__pycache__" EXCLUDE PATTERN "*.pyc" EXCLUDE)
endif()
install(FILES LICENSE DESTINATION . RENAME LICENSE.txt)
install(FILES tools/release/README.txt DESTINATION .)
install(FILES third_party/skyemu/LICENSE DESTINATION licenses RENAME SkyEmu.txt)

if(BD_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
