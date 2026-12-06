# ChaosWatch host tools (simulator side). Plain C++17, no dependencies.
#   cmake -S host -B build-host && cmake --build build-host -j
#   ctest --test-dir build-host --output-on-failure
#   cmake --build build-host --target ui_previews   # PNG/GIF screenshots -> host/out/ui
cmake_minimum_required(VERSION 3.16)
project(chaoswatch_host CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
option(CW_SANITIZE "Build with AddressSanitizer + UBSan" OFF)
if(CW_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

set(CORE ${CMAKE_CURRENT_SOURCE_DIR}/../lib/chaoscore/src)
file(GLOB UI_SRC ${CORE}/ui/*.cpp ${CORE}/ui/s3/*.cpp)
file(GLOB ENGINE_SRC ${CORE}/engine/*.cpp)
file(GLOB APP_SRC ${CORE}/app/*.cpp)

add_library(chaoscore STATIC ${UI_SRC} ${ENGINE_SRC} ${APP_SRC})
target_include_directories(chaoscore PUBLIC ${CORE} ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(chaoscore PRIVATE -Wall -Wextra)
target_compile_definitions(chaoscore PUBLIC CW_HEADROOM_METER=1)  # host only: lets the headroom test compare the output level with the old output stage

# The same core built the way the M5Stack CoreS3 firmware builds it (-DCW_UI_CORES3=1): App uses the 320x240 layout (ui/s3) and its
# on-screen controls, renderUi() draws the CoreS3 picture. Only cores3_native links this one.
add_library(chaoscore_s3 STATIC ${UI_SRC} ${ENGINE_SRC} ${APP_SRC})
target_include_directories(chaoscore_s3 PUBLIC ${CORE} ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(chaoscore_s3 PRIVATE -Wall -Wextra)
target_compile_definitions(chaoscore_s3 PUBLIC CW_HEADROOM_METER=1 CW_UI_CORES3=1)

add_executable(ui_preview ui_preview.cpp)
target_link_libraries(ui_preview chaoscore)

add_executable(engine_demo engine_demo.cpp)
target_link_libraries(engine_demo chaoscore)

add_executable(party_demo party_demo.cpp)
target_link_libraries(party_demo chaoscore)

add_executable(play_demo play_demo.cpp)
target_link_libraries(play_demo chaoscore)

add_executable(piano_hit piano_hit.cpp)
target_link_libraries(piano_hit chaoscore)

add_executable(plays_demo plays_demo.cpp)
target_link_libraries(plays_demo chaoscore)

add_executable(plays_preview plays_preview.cpp)
target_link_libraries(plays_preview chaoscore)

add_executable(plays_hit plays_hit.cpp)
target_link_libraries(plays_hit chaoscore)

add_executable(plays_fx plays_fx.cpp)
target_link_libraries(plays_fx chaoscore)

add_executable(features_demo features_demo.cpp)
target_link_libraries(features_demo chaoscore)

add_executable(library_demo library_demo.cpp)
target_link_libraries(library_demo chaoscore)

add_executable(organ_demo organ_demo.cpp)
target_link_libraries(organ_demo chaoscore)

add_executable(tile_demo tile_demo.cpp)
target_link_libraries(tile_demo chaoscore)

add_executable(headroom_demo headroom_demo.cpp)
target_link_libraries(headroom_demo chaoscore)

add_executable(tile_budget tile_budget.cpp)
target_link_libraries(tile_budget chaoscore)

add_executable(perf_demo perf_demo.cpp)
target_link_libraries(perf_demo chaoscore)

add_executable(grid_load_demo grid_load_demo.cpp)
target_link_libraries(grid_load_demo chaoscore)

add_executable(sample_demo sample_demo.cpp)
target_link_libraries(sample_demo chaoscore)

add_executable(cores3_native cores3_native.cpp)
target_link_libraries(cores3_native chaoscore_s3)

add_executable(app_sim app_sim.cpp)
target_link_libraries(app_sim chaoscore)

enable_testing()
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/out/audio)
add_test(NAME engine_smoke COMMAND engine_demo ${CMAKE_CURRENT_BINARY_DIR}/out/audio)
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/out/ui)
add_test(NAME ui_render_stats COMMAND ui_preview ${CMAKE_CURRENT_BINARY_DIR}/out/ui stats)
add_test(NAME party_preset COMMAND party_demo ${CMAKE_CURRENT_BINARY_DIR}/out/audio)
add_test(NAME sample_sets COMMAND sample_demo ${CMAKE_CURRENT_BINARY_DIR}/out/audio)
add_test(NAME play_modes COMMAND play_demo ${CMAKE_CURRENT_BINARY_DIR}/out/audio)
add_test(NAME piano_hit COMMAND piano_hit)
add_test(NAME new_plays COMMAND plays_demo ${CMAKE_CURRENT_BINARY_DIR}/out/audio)
add_test(NAME plays_hit COMMAND plays_hit)
add_test(NAME plays_fx_budget COMMAND plays_fx stats)
add_test(NAME headroom COMMAND headroom_demo)
add_test(NAME tile_cache COMMAND tile_demo)
add_test(NAME tile_budget COMMAND tile_budget)
add_test(NAME organ_quality COMMAND organ_demo ${CMAKE_CURRENT_BINARY_DIR}/out/audio)
add_test(NAME sound_library COMMAND library_demo ${CMAKE_CURRENT_BINARY_DIR}/out/audio)
add_test(NAME features COMMAND features_demo)
add_test(NAME cores3_native COMMAND cores3_native)
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/out/cores3)
add_test(NAME cores3_preview COMMAND cores3_native preview ${CMAKE_CURRENT_BINARY_DIR}/out/cores3)
add_test(NAME grid_audio_load COMMAND grid_load_demo)
set_tests_properties(engine_smoke PROPERTIES ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0")

# Renders every theme x mode x overlay, the SMOOTH/STEPPED GIFs and the contact sheet.
add_custom_target(ui_previews
  COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tools/ui_previews.py $<TARGET_FILE:ui_preview> ${CMAKE_CURRENT_SOURCE_DIR}/out/ui
  DEPENDS ui_preview
  COMMENT "Rendering UI previews into host/out/ui")
