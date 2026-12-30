cmake_minimum_required(VERSION 3.16)
project(gtasa-3ds-host-tests C CXX)

enable_testing()
# GCC rejects bare __stdcall outside i386 host targets
if(NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(i[3-6]86|x86)$")
  add_compile_definitions(__stdcall=)
endif()
# Tests model development builds, where run statistics are on
add_compile_definitions(GTASA_3DS_RUN_REPORTS=1)

# Shared runtime data-root object library for standard-root host tests
add_library(data_root_3ds_obj OBJECT ../source/data_root_3ds.cpp)
set_property(TARGET data_root_3ds_obj PROPERTY CXX_STANDARD 98)
target_include_directories(data_root_3ds_obj PRIVATE ../include ../source)

# Shared PortLoc object library for host tests that link localized UI helpers
add_library(loc_3ds_obj OBJECT ../source/loc_3ds.cpp)
set_property(TARGET loc_3ds_obj PROPERTY CXX_STANDARD 98)
target_compile_definitions(loc_3ds_obj PRIVATE GTASA_3DS_HOST_TEST=1)
target_include_directories(loc_3ds_obj PRIVATE ../include ../source)

add_executable(input_3ds_test input_3ds.cpp ../source/input_3ds.cpp ../source/control_map_3ds.cpp
  $<TARGET_OBJECTS:loc_3ds_obj> $<TARGET_OBJECTS:data_root_3ds_obj>)
set_property(TARGET input_3ds_test PROPERTY CXX_STANDARD 98)
# Include port headers for special-vehicle C-Stick axis filter
target_include_directories(input_3ds_test PRIVATE ../include)
target_compile_definitions(input_3ds_test PRIVATE GTASA_3DS_DIAGNOSTICS_SCREEN=1)
add_test(NAME input_3ds COMMAND input_3ds_test)

# Development builds reserve two inputs for the diagnostic pages, which published builds lack
foreach(build development published)
  add_executable(control_map_3ds_${build}_test control_map_3ds.cpp ../source/control_map_3ds.cpp
    ../source/input_3ds.cpp ../source/touch_sticks_3ds.cpp
    $<TARGET_OBJECTS:loc_3ds_obj> $<TARGET_OBJECTS:data_root_3ds_obj>)
  set_property(TARGET control_map_3ds_${build}_test PROPERTY CXX_STANDARD 98)
  target_include_directories(control_map_3ds_${build}_test PRIVATE ../include)
  add_test(NAME control_map_3ds_${build} COMMAND control_map_3ds_${build}_test)
endforeach()
target_compile_definitions(control_map_3ds_development_test PRIVATE GTASA_3DS_DIAGNOSTICS_SCREEN=1)

add_executable(input_script_3ds_test input_script_3ds.cpp ../source/input_script_3ds.cpp ../source/fx_fill_3ds.cpp
  ../source/vfx_settings_3ds.cpp ../source/input_3ds.cpp $<TARGET_OBJECTS:data_root_3ds_obj>)
set_property(TARGET input_script_3ds_test PROPERTY CXX_STANDARD 98)
target_compile_definitions(input_script_3ds_test PRIVATE GTASA_3DS_TEST_HARNESS=1
  GTASA_3DS_TOOLS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../tools")
# Include port headers for draw step pass names
target_include_directories(input_script_3ds_test PRIVATE ../include ../source)
add_test(NAME input_script_3ds COMMAND input_script_3ds_test)

add_executable(draw_distance_3ds_test draw_distance_3ds.cpp ../source/draw_distance_3ds.cpp)
set_property(TARGET draw_distance_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(draw_distance_3ds_test PRIVATE ../include)
add_test(NAME draw_distance_3ds COMMAND draw_distance_3ds_test)

add_executable(vehicle_lod_3ds_test vehicle_lod_3ds.cpp ../source/vehicle_lod_3ds.cpp ../source/draw_distance_3ds.cpp)
set_property(TARGET vehicle_lod_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(vehicle_lod_3ds_test PRIVATE ../include)
add_test(NAME vehicle_lod_3ds COMMAND vehicle_lod_3ds_test)

# Verify grass reach distance calculation and default value
add_executable(grass_reach_3ds_test grass_reach_3ds.cpp ../source/grass_reach_3ds.cpp)
set_property(TARGET grass_reach_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(grass_reach_3ds_test PRIVATE ../include ../../../src/RenderWare/include)
add_test(NAME grass_reach_3ds COMMAND grass_reach_3ds_test)

add_executable(view_aspect_3ds_test view_aspect_3ds.cpp ../source/view_aspect_3ds.cpp)
set_property(TARGET view_aspect_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(view_aspect_3ds_test PRIVATE ../include)
add_test(NAME view_aspect_3ds COMMAND view_aspect_3ds_test)

# Verify production S3TC colour table conversion rules
add_executable(dxt_3ds_test dxt_3ds.cpp)
set_property(TARGET dxt_3ds_test PROPERTY CXX_STANDARD 98)
add_test(NAME dxt_3ds COMMAND dxt_3ds_test)

add_executable(fx_fill_3ds_test fx_fill_3ds.cpp ../source/fx_fill_3ds.cpp)
set_property(TARGET fx_fill_3ds_test PROPERTY CXX_STANDARD 98)
target_compile_definitions(fx_fill_3ds_test PRIVATE GTASA_3DS_COUNTERS=1)
target_include_directories(fx_fill_3ds_test PRIVATE ../include)
add_test(NAME fx_fill_3ds COMMAND fx_fill_3ds_test)

add_executable(repeatable_3ds_test repeatable_3ds.cpp ../source/repeatable_3ds.cpp)
set_property(TARGET repeatable_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(repeatable_3ds_test PRIVATE ../include)
add_test(NAME repeatable_3ds COMMAND repeatable_3ds_test)

# Verify key-based lookups across scanned resource entries
add_executable(lookup_3ds_test lookup_3ds.cpp ../source/lookup_3ds.cpp)
set_property(TARGET lookup_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(lookup_3ds_test PRIVATE ../include)
add_test(NAME lookup_3ds COMMAND lookup_3ds_test)

add_executable(persistence_test
  persistence.cpp
  ../source/control_map_3ds.cpp
  ../source/input_3ds.cpp
  ../source/persistence_3ds.cpp
  ../source/portlog_3ds.cpp
  $<TARGET_OBJECTS:loc_3ds_obj>
  $<TARGET_OBJECTS:data_root_3ds_obj>
  ../../linux/platform/settings.cpp
  ../../../src/Game/Core/UserSettings.cpp)
target_compile_definitions(persistence_test PRIVATE PLATFORM_3DS)
# Let the test cut the reads of the settings file short
set_source_files_properties(../../../src/Game/Core/UserSettings.cpp PROPERTIES
  COMPILE_OPTIONS "-include;${CMAKE_CURRENT_SOURCE_DIR}/settings_read_3ds.h")
target_compile_features(persistence_test PRIVATE cxx_std_17)
target_include_directories(persistence_test PRIVATE ../include ../../linux ../../linux/include ../../../src/Game/Core)
add_test(NAME persistence COMMAND persistence_test)

add_executable(memory_3ds_test memory_3ds.cpp ../source/memory_3ds.cpp ../source/gpu_release_3ds.cpp)
target_compile_features(memory_3ds_test PRIVATE cxx_std_98)
# Wrap allocator symbols to track bases and nested frees
target_compile_definitions(memory_3ds_test PRIVATE
  __real_malloc=hostMalloc __real_calloc=calloc __real_realloc=hostRealloc __real_free=hostFree
  __real_memalign=hostMemalign __real__malloc_r=hostMallocR __real__calloc_r=hostCallocR
  __real__realloc_r=hostReallocR __real__memalign_r=hostMemalignR __real__free_r=hostFreeR)
target_include_directories(memory_3ds_test PRIVATE stubs ../include ../source)
add_test(NAME memory_3ds COMMAND memory_3ds_test)

add_executable(memory_3ds_harness_test memory_3ds.cpp ../source/memory_3ds.cpp ../source/gpu_release_3ds.cpp)
target_compile_features(memory_3ds_harness_test PRIVATE cxx_std_98)
target_compile_definitions(memory_3ds_harness_test PRIVATE
  GTASA_3DS_TEST_HARNESS=1
  __real_malloc=hostMalloc __real_calloc=calloc __real_realloc=hostRealloc __real_free=hostFree
  __real_memalign=hostMemalign __real__malloc_r=hostMallocR __real__calloc_r=hostCallocR
  __real__realloc_r=hostReallocR __real__memalign_r=hostMemalignR __real__free_r=hostFreeR)
target_include_directories(memory_3ds_harness_test PRIVATE stubs ../include ../source)
add_test(NAME memory_3ds_harness COMMAND memory_3ds_harness_test)

# Check who gets a retry, a message or NULL after a failed allocation
add_executable(heap_rescue_3ds_test heap_rescue_3ds.cpp ../source/heap_rescue_3ds.cpp)
target_compile_features(heap_rescue_3ds_test PRIVATE cxx_std_98)
target_include_directories(heap_rescue_3ds_test PRIVATE stubs ../include ../source)
add_test(NAME heap_rescue_3ds COMMAND heap_rescue_3ds_test)
add_test(NAME heap_rescue_3ds_worker COMMAND heap_rescue_3ds_test worker)

# Check which failed files wait, count as damaged, or start again with a new game
add_executable(stream_shortage_3ds_test stream_shortage_3ds.cpp)
set_property(TARGET stream_shortage_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(stream_shortage_3ds_test PRIVATE ../include)
add_test(NAME stream_shortage_3ds COMMAND stream_shortage_3ds_test)

add_executable(diagnostics_screen_3ds_test diagnostics_screen_3ds.cpp ../source/diagnostics_screen_3ds.cpp)
target_compile_features(diagnostics_screen_3ds_test PRIVATE cxx_std_98)
target_compile_definitions(diagnostics_screen_3ds_test PRIVATE GTASA_3DS_DIAGNOSTICS_SCREEN=1)
target_include_directories(diagnostics_screen_3ds_test PRIVATE stubs ../include ../source ../../linux)
add_test(NAME diagnostics_screen_3ds COMMAND diagnostics_screen_3ds_test)

add_executable(counters_stage_3ds_test
  counters_stage_3ds.cpp ../source/counters_3ds.cpp ../source/coll_split_3ds.cpp ../source/frame_split_3ds.cpp
  ../source/ped_split_3ds.cpp ../source/fx_fill_3ds.cpp ../source/particle_crop_3ds.cpp ../source/audio_stats_3ds.cpp)
target_compile_features(counters_stage_3ds_test PRIVATE cxx_std_98)
target_compile_definitions(counters_stage_3ds_test PRIVATE GTASA_3DS_COUNTERS=1 GTASA_3DS_UPDATE_STAGES=1
                           GTASA_3DS_RENDER_STAGES=1 GTASA_3DS_DIAGNOSTICS_SCREEN=1)
target_include_directories(counters_stage_3ds_test PRIVATE stubs ../include ../source)
add_test(NAME counters_stage_3ds COMMAND counters_stage_3ds_test)

# Check the split of the collision passes
add_executable(coll_split_3ds_test coll_split_3ds.cpp ../source/coll_split_3ds.cpp)
target_compile_features(coll_split_3ds_test PRIVATE cxx_std_98)
target_compile_definitions(coll_split_3ds_test PRIVATE GTASA_3DS_COUNTERS=1 GTASA_3DS_UPDATE_STAGES=1)
target_include_directories(coll_split_3ds_test PRIVATE stubs ../include ../source)
add_test(NAME coll_split_3ds COMMAND coll_split_3ds_test)

# Check the split of the frame matrix syncs
add_executable(frame_split_3ds_test frame_split_3ds.cpp ../source/frame_split_3ds.cpp)
target_compile_features(frame_split_3ds_test PRIVATE cxx_std_98)
target_compile_definitions(frame_split_3ds_test PRIVATE GTASA_3DS_COUNTERS=1 GTASA_3DS_UPDATE_STAGES=1)
target_include_directories(frame_split_3ds_test PRIVATE stubs ../include ../source)
add_test(NAME frame_split_3ds COMMAND frame_split_3ds_test)

# Check the sync of single frame paths against the whole hierarchy's
add_executable(frame_path_3ds_test frame_path_3ds.cpp ../../../src/RenderWare/src/basync.c)
target_compile_features(frame_path_3ds_test PRIVATE cxx_std_17)
target_compile_definitions(frame_path_3ds_test PRIVATE PLATFORM_3DS __int64=long\ long)
target_include_directories(frame_path_3ds_test PRIVATE ../include ../../../src/RenderWare/include)
add_test(NAME frame_path_3ds COMMAND frame_path_3ds_test)

# Run counter stage checks with collision parts and world query split
add_executable(counters_coll_3ds_test
  counters_stage_3ds.cpp ../source/counters_3ds.cpp ../source/coll_split_3ds.cpp ../source/frame_split_3ds.cpp
  ../source/ped_split_3ds.cpp ../source/coll_lines_3ds.cpp ../source/fx_fill_3ds.cpp ../source/particle_crop_3ds.cpp
  ../source/audio_stats_3ds.cpp)
target_compile_features(counters_coll_3ds_test PRIVATE cxx_std_98)
target_compile_definitions(counters_coll_3ds_test PRIVATE GTASA_3DS_COUNTERS=1 GTASA_3DS_UPDATE_STAGES=1
                           GTASA_3DS_RENDER_STAGES=1 GTASA_3DS_DIAGNOSTICS_SCREEN=1 GTASA_3DS_COLL_PARTS=1)
target_include_directories(counters_coll_3ds_test PRIVATE stubs ../include ../source)
add_test(NAME counters_coll_3ds COMMAND counters_coll_3ds_test)

# Verify tracking of held file system objects
add_executable(fs_objects_3ds_test fs_objects_3ds.cpp ../source/fs_objects_3ds.cpp $<TARGET_OBJECTS:data_root_3ds_obj>)
target_compile_features(fs_objects_3ds_test PRIVATE cxx_std_98)
target_compile_definitions(fs_objects_3ds_test PRIVATE GTASA_3DS_COUNTERS=1)
target_include_directories(fs_objects_3ds_test PRIVATE stubs ../include ../source)
add_test(NAME fs_objects_3ds COMMAND fs_objects_3ds_test)

# Verify image directory rejects entries from unopened files
add_executable(directory_3ds_test directory_3ds.cpp ../../../src/Game/Core/Directory.cpp)
target_compile_features(directory_3ds_test PRIVATE cxx_std_17)
target_compile_definitions(directory_3ds_test PRIVATE PLATFORM_3DS __int64=long\ long _stricmp=strcasecmp)
target_compile_options(directory_3ds_test PRIVATE -include strings.h)
target_include_directories(directory_3ds_test PRIVATE ../include ../../../src/Game)
add_test(NAME directory_3ds COMMAND directory_3ds_test)

# Test audio streaming ring headroom, refills, cursor, and starvation
add_executable(audio_stream_3ds_test
  audio_stream_3ds.cpp
  ../../../src/Game/Audio/AEStreamingChannel.cpp
  ../../../src/Game/Audio/AEAudioChannel.cpp
  ../../../src/Game/Audio/AEStreamingDecoder.cpp)
target_compile_features(audio_stream_3ds_test PRIVATE cxx_std_17)
target_compile_definitions(audio_stream_3ds_test PRIVATE PLATFORM_3DS PLATFORM_LINUX NOASM __int64=long\ long)
target_compile_options(audio_stream_3ds_test PRIVATE -Wno-ignored-attributes)
target_include_directories(audio_stream_3ds_test PRIVATE ../include ../../linux/include ../../../src/Game
                           ../../../src/RenderWare/include)
add_test(NAME audio_stream_3ds COMMAND audio_stream_3ds_test)

# Verify requests of the stream thread: failed, repeated and interrupted opens
add_executable(stream_thread_3ds_test
  stream_thread_3ds.cpp
  ../../../src/Game/Audio/AEPS2Adpcm.cpp
  ../../../src/Game/Audio/AEStreamThread.cpp)
target_compile_features(stream_thread_3ds_test PRIVATE cxx_std_17)
target_compile_definitions(stream_thread_3ds_test PRIVATE PLATFORM_3DS PLATFORM_LINUX NOASM GTASA_PORT_NO_EAX)
target_compile_options(stream_thread_3ds_test PRIVATE -Wno-ignored-attributes -funsigned-char
  "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/../../linux/include/gtasa_linux_compat.h"
  "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/../../../src/Game/precompiled.h")
target_include_directories(stream_thread_3ds_test PRIVATE stubs ../include ../source ../../linux/include
                           ../../../src/Game ../../../src ../../../src/RenderWare/include
                           ../../../thirdparty/libogg-1.3.6/include ../../../thirdparty/libvorbis-1.3.7/include)
add_test(NAME stream_thread_3ds COMMAND stream_thread_3ds_test)

# Verify that a beat track or mission tune ends when its stream pack cannot be opened
add_executable(cutscene_track_3ds_test
  cutscene_track_3ds.cpp
  ../../../src/Game/Audio/AECutsceneTrackManager.cpp)
target_compile_features(cutscene_track_3ds_test PRIVATE cxx_std_17)
target_compile_definitions(cutscene_track_3ds_test PRIVATE PLATFORM_3DS PLATFORM_LINUX NOASM GTASA_PORT_NO_EAX)
target_compile_options(cutscene_track_3ds_test PRIVATE -Wno-ignored-attributes -funsigned-char
  "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/../../linux/include/gtasa_linux_compat.h"
  "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/../../../src/Game/precompiled.h")
target_include_directories(cutscene_track_3ds_test PRIVATE ../include ../../linux/include ../../../src/Game
                           ../../../src ../../../src/RenderWare/include)
add_test(NAME cutscene_track_3ds COMMAND cutscene_track_3ds_test)

# Test NDSP output starvation, silent fallback, and replacing every channel at once
find_package(Threads REQUIRED)
add_executable(audio_stats_3ds_test
  audio_stats_3ds.cpp
  ../source/audio_3ds.cpp
  ../source/audio_reverb_3ds.cpp
  ../source/audio_stats_3ds.cpp
  ../source/cache_flush_3ds.cpp
  ../source/mix_loops_3ds.cpp
  ../../../src/Game/Audio/AEPS2Adpcm.cpp
  ../../../src/Game/Audio/AESmoothFadeThread.cpp
  ../../../src/Game/Audio/AEStaticChannel_PC.cpp
  ../../../src/Game/Audio/AEStreamingChannel.cpp
  ../../../src/Game/Audio/AEAudioChannel.cpp
  ../../../src/Game/Audio/AEStreamingDecoder.cpp)
target_compile_features(audio_stats_3ds_test PRIVATE cxx_std_17)
target_compile_definitions(audio_stats_3ds_test PRIVATE PLATFORM_3DS PLATFORM_LINUX NOASM __int64=long\ long)
target_compile_options(audio_stats_3ds_test PRIVATE -Wno-ignored-attributes)
target_include_directories(audio_stats_3ds_test PRIVATE stubs ../include ../source ../../linux/include ../../../src/Game
                           ../../../src/RenderWare/include)
target_link_libraries(audio_stats_3ds_test PRIVATE Threads::Threads)
add_test(NAME audio_stats_3ds COMMAND audio_stats_3ds_test)

# Test beat track header cache hits, invalidation, and cleanup
add_executable(beat_cache_3ds_test
  beat_cache_3ds.cpp
  ../../../src/Game/Audio/AEAudioHardwarePC.cpp)
target_compile_features(beat_cache_3ds_test PRIVATE cxx_std_17)
target_compile_definitions(beat_cache_3ds_test PRIVATE PLATFORM_3DS PLATFORM_LINUX NOASM GTASA_PORT_NO_EAX)
target_compile_options(beat_cache_3ds_test PRIVATE -Wno-ignored-attributes -funsigned-char
  "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/../../linux/include/gtasa_linux_compat.h"
  "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/../../../src/Game/precompiled.h")
target_include_directories(beat_cache_3ds_test PRIVATE ../include ../../linux/include ../../../src/Game ../../../src
                           ../../../src/RenderWare/include)
add_test(NAME beat_cache_3ds COMMAND beat_cache_3ds_test)

# Test that a parent dictionary's reference count is even after failed and cancelled loads, and loads during a close
add_executable(txd_parent_3ds_test
  txd_parent_3ds.cpp
  ../../../src/Game/RwStuff/TxdStore.cpp)
target_compile_features(txd_parent_3ds_test PRIVATE cxx_std_17)
target_compile_definitions(txd_parent_3ds_test PRIVATE PLATFORM_LINUX PLATFORM_3DS NOASM GTASA_3DS_SUSPEND_TEST)
target_compile_options(txd_parent_3ds_test PRIVATE -Wno-ignored-attributes -funsigned-char
  "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/../../linux/include/gtasa_linux_compat.h"
  "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/../../../src/Game/precompiled.h")
target_include_directories(txd_parent_3ds_test PRIVATE ../../linux/include ../include ../../../src/Game ../../../src
                           ../../../src/RenderWare/include)
add_test(NAME txd_parent_3ds COMMAND txd_parent_3ds_test)

# Test that a language file cut short anywhere ends with a message that names it
add_executable(text_files_3ds_test
  text_files_3ds.cpp
  ../../../src/Game/Text/text.cpp
  ../../../src/Game/Core/KeyGen.cpp
  $<TARGET_OBJECTS:loc_3ds_obj>
  $<TARGET_OBJECTS:data_root_3ds_obj>)
target_compile_features(text_files_3ds_test PRIVATE cxx_std_17)
target_compile_definitions(text_files_3ds_test PRIVATE PLATFORM_LINUX PLATFORM_3DS NOASM)
target_compile_options(text_files_3ds_test PRIVATE -Wno-ignored-attributes -funsigned-char
  "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/../../linux/include/gtasa_linux_compat.h"
  "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/../../../src/Game/precompiled.h")
target_include_directories(text_files_3ds_test PRIVATE ../../linux/include ../include ../../../src/Game ../../../src
                           ../../../src/RenderWare/include)
add_test(NAME text_files_3ds COMMAND text_files_3ds_test)

# Test that the bottom screen reads the station that the top screen names while it is tuned
add_executable(radio_tuned_3ds_test radio_tuned_3ds.cpp ../../../src/Game/Audio/AERadioTrackManager.cpp)
target_compile_features(radio_tuned_3ds_test PRIVATE cxx_std_17)
target_compile_definitions(radio_tuned_3ds_test PRIVATE PLATFORM_LINUX PLATFORM_3DS NOASM)
target_compile_options(radio_tuned_3ds_test PRIVATE -Wno-ignored-attributes -funsigned-char
  "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/../../linux/include/gtasa_linux_compat.h"
  "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/../../../src/Game/precompiled.h")
target_include_directories(radio_tuned_3ds_test PRIVATE ../../linux/include ../include ../../../src/Game ../../../src
                           ../../../src/RenderWare/include)
add_test(NAME radio_tuned_3ds COMMAND radio_tuned_3ds_test)

# Test the card folder of the standard build and of a build that names its own
find_package(Threads REQUIRED)
foreach(build standard separate)
  add_executable(data_root_3ds_${build}_test data_root_3ds.cpp ../source/data_root_3ds.cpp ../source/paths_3ds.cpp
    ../source/bottom_ui_state_3ds.cpp ../source/bottom_pickers_3ds.cpp ../source/old_layout_3ds.cpp
    ../source/touch_sticks_3ds.cpp ../source/loc_3ds.cpp)
  target_compile_features(data_root_3ds_${build}_test PRIVATE cxx_std_98)
  target_compile_definitions(data_root_3ds_${build}_test PRIVATE GTASA_3DS_HOST_TEST=1)
  target_include_directories(data_root_3ds_${build}_test PRIVATE ../include ../source ../../linux)
  target_link_libraries(data_root_3ds_${build}_test PRIVATE Threads::Threads)
  add_test(NAME data_root_3ds_${build} COMMAND data_root_3ds_${build}_test)
endforeach()
target_compile_definitions(data_root_3ds_separate_test PRIVATE GTASA_3DS_ROOT="/3ds/satwo")

# Test relative directory cache behavior across chdir calls and concurrent workers
add_executable(paths_3ds_test paths_3ds.cpp ../source/paths_3ds.cpp $<TARGET_OBJECTS:data_root_3ds_obj>)
target_compile_features(paths_3ds_test PRIVATE cxx_std_98)
target_compile_definitions(paths_3ds_test PRIVATE GTASA_3DS_TEST_HARNESS=1)
target_include_directories(paths_3ds_test PRIVATE ../include ../source ../../linux)
target_link_libraries(paths_3ds_test PRIVATE Threads::Threads)
add_test(NAME paths_3ds COMMAND paths_3ds_test)

# Test GitHub Releases updater core and atomic 3dsx replacement
add_executable(updater_3ds_test updater_3ds.cpp ../source/updater_core_3ds.cpp ../source/persistence_3ds.cpp)
target_compile_features(updater_3ds_test PRIVATE cxx_std_98)
target_compile_definitions(updater_3ds_test PRIVATE PLATFORM_3DS GTASA_3DS_TEST_HARNESS=1)
target_include_directories(updater_3ds_test PRIVATE ../include ../source ../../linux)
add_test(NAME updater_3ds COMMAND updater_3ds_test)

# Test stopping the updater worker, failed installs and reuse of a saved package
find_package(Threads REQUIRED)
foreach(test updater_worker_3ds updater_off_3ds)
  add_executable(${test}_test updater_worker_3ds.cpp ../source/updater_3ds.cpp ../source/updater_core_3ds.cpp
    ../source/persistence_3ds.cpp ../source/data_root_3ds.cpp $<TARGET_OBJECTS:loc_3ds_obj>)
  target_compile_features(${test}_test PRIVATE cxx_std_98)
  target_compile_definitions(${test}_test PRIVATE PLATFORM_3DS)
  target_include_directories(${test}_test PRIVATE stubs ../include ../source ../../linux)
  target_link_libraries(${test}_test PRIVATE Threads::Threads)
  add_test(NAME ${test} COMMAND ${test}_test)
endforeach()
# A build with its own card folder never asks for a release, which leaves the other tests unused
target_compile_definitions(updater_off_3ds_test PRIVATE GTASA_3DS_ROOT="/3ds/satwo")
target_compile_options(updater_off_3ds_test PRIVATE -Wno-unused-function)

# Test unstable prerelease track downgrade staging and graduation onto stable
add_executable(updater_unstable_3ds_test updater_worker_3ds.cpp ../source/updater_3ds.cpp ../source/updater_core_3ds.cpp
  ../source/persistence_3ds.cpp $<TARGET_OBJECTS:data_root_3ds_obj> $<TARGET_OBJECTS:loc_3ds_obj>)
target_compile_features(updater_unstable_3ds_test PRIVATE cxx_std_98)
target_compile_definitions(updater_unstable_3ds_test PRIVATE PLATFORM_3DS GTASA_3DS_TEST_UNSTABLE=1
  GTASA_3DS_VERSION="2.0.0-unstable")
target_compile_options(updater_unstable_3ds_test PRIVATE -Wno-unused-function)
target_include_directories(updater_unstable_3ds_test PRIVATE stubs ../include ../source ../../linux)
target_link_libraries(updater_unstable_3ds_test PRIVATE Threads::Threads)
add_test(NAME updater_unstable_3ds COMMAND updater_unstable_3ds_test)

add_executable(diagnostics_3ds_test diagnostics_3ds.cpp ../source/diagnostics_3ds.cpp $<TARGET_OBJECTS:data_root_3ds_obj>)
target_compile_features(diagnostics_3ds_test PRIVATE cxx_std_98)
target_compile_definitions(diagnostics_3ds_test PRIVATE GTASA_3DS_LOG_SIZE_LIMIT=32768 GTASA_3DS_TEST_HARNESS=1)
target_include_directories(diagnostics_3ds_test PRIVATE stubs ../include ../source ../../linux)
target_link_libraries(diagnostics_3ds_test PRIVATE ${CMAKE_DL_LIBS})
add_test(NAME diagnostics_3ds COMMAND diagnostics_3ds_test)

# Test Win32 thread emulation behavior on a libctru model
find_package(Threads REQUIRED)
add_executable(win32_threads_3ds_test win32_threads_3ds.cpp ../source/win32_3ds.cpp ../source/threads_3ds.cpp)
target_compile_features(win32_threads_3ds_test PRIVATE cxx_std_98)
target_compile_definitions(win32_threads_3ds_test PRIVATE PLATFORM_3DS)
# WINAPI's __stdcall means nothing on the host
target_compile_options(win32_threads_3ds_test PRIVATE -Wno-ignored-attributes)
target_include_directories(win32_threads_3ds_test PRIVATE stubs ../include ../source ../../linux ../../linux/include)
target_link_libraries(win32_threads_3ds_test PRIVATE Threads::Threads)
add_test(NAME win32_threads_3ds COMMAND win32_threads_3ds_test)

# Test SD reader worker shutdown on a libctru model
add_executable(cdstream_3ds_test cdstream_3ds.cpp ../source/cdstream_3ds.cpp ../source/threads_3ds.cpp ../source/repeatable_3ds.cpp)
target_compile_features(cdstream_3ds_test PRIVATE cxx_std_98)
# The build's forced compat header maps it
target_compile_definitions(cdstream_3ds_test PRIVATE PLATFORM_3DS __int64=long\ long gtasa_fopen=fopen)
target_include_directories(cdstream_3ds_test PRIVATE stubs ../include ../source ../../linux ../../../src/Game)
target_link_libraries(cdstream_3ds_test PRIVATE Threads::Threads)
add_test(NAME cdstream_3ds COMMAND cdstream_3ds_test)

# Test process exit handling with an active worker thread
add_executable(exit_3ds_test exit_3ds.cpp ../source/exit_3ds.cpp)
target_compile_features(exit_3ds_test PRIVATE cxx_std_98)
target_include_directories(exit_3ds_test PRIVATE stubs)
target_link_libraries(exit_3ds_test PRIVATE Threads::Threads)
add_test(NAME exit_3ds COMMAND exit_3ds_test)

add_executable(threads_3ds_test threads_3ds.cpp ../source/threads_3ds.cpp)
target_compile_features(threads_3ds_test PRIVATE cxx_std_98)
target_compile_definitions(threads_3ds_test PRIVATE GTASA_3DS_COUNTERS=1 GTASA_3DS_DIAGNOSTICS_SCREEN=1)
target_include_directories(threads_3ds_test PRIVATE stubs ../include ../source)
add_test(NAME threads_3ds COMMAND threads_3ds_test)
add_test(NAME threads_3ds_marker COMMAND threads_3ds_test marker)

# Test the run-based sound mixer against the per-sample loop
add_executable(mix_loops_3ds_test mix_loops_3ds.cpp ../source/mix_loops_3ds.cpp)
target_compile_features(mix_loops_3ds_test PRIVATE cxx_std_98)
target_compile_options(mix_loops_3ds_test PRIVATE -ffp-contract=off)
target_include_directories(mix_loops_3ds_test PRIVATE ../source)
add_test(NAME mix_loops_3ds COMMAND mix_loops_3ds_test)

# Test the self-restarting on-card test queue state machine, parser, and recovery
add_executable(test_queue_3ds_test test_queue_3ds.cpp ../source/test_queue_3ds.cpp $<TARGET_OBJECTS:data_root_3ds_obj>)
target_compile_features(test_queue_3ds_test PRIVATE cxx_std_98)
target_compile_definitions(test_queue_3ds_test PRIVATE GTASA_3DS_TEST_HARNESS=1 GTASA_3DS_HOST_TEST=1)
target_include_directories(test_queue_3ds_test PRIVATE ../include ../source)
add_test(NAME test_queue_3ds COMMAND test_queue_3ds_test)

add_executable(skin_queue_3ds_test skin_queue_3ds.cpp ../source/skin_queue_3ds.cpp)
target_compile_features(skin_queue_3ds_test PRIVATE cxx_std_98)
target_include_directories(skin_queue_3ds_test PRIVATE stubs ../source)
find_package(Threads REQUIRED)
target_link_libraries(skin_queue_3ds_test PRIVATE Threads::Threads)
add_test(NAME skin_queue_3ds COMMAND skin_queue_3ds_test)

add_executable(gpu_release_3ds_test gpu_release_3ds.cpp ../source/gpu_release_3ds.cpp)
target_compile_features(gpu_release_3ds_test PRIVATE cxx_std_98)
target_include_directories(gpu_release_3ds_test PRIVATE ../source)
add_test(NAME gpu_release_3ds COMMAND gpu_release_3ds_test)

add_executable(gpu_writer_3ds_test gpu_writer_3ds.cpp)
target_compile_features(gpu_writer_3ds_test PRIVATE cxx_std_98)
target_include_directories(gpu_writer_3ds_test PRIVATE ../source)
add_test(NAME gpu_writer_3ds COMMAND gpu_writer_3ds_test)

# Verify drawing device command-room, clear, stereo, queue, lock, and pixel helpers
add_executable(render_hardening_3ds_test render_hardening_3ds.cpp)
target_compile_features(render_hardening_3ds_test PRIVATE cxx_std_98)
target_include_directories(render_hardening_3ds_test PRIVATE ../source)
add_test(NAME render_hardening_3ds COMMAND render_hardening_3ds_test)

# Test world component layout and fixed-attribute vertex words
add_executable(world_layout_3ds_test world_layout_3ds.cpp)
target_compile_features(world_layout_3ds_test PRIVATE cxx_std_98)
target_include_directories(world_layout_3ds_test PRIVATE ../include)
add_test(NAME world_layout_3ds COMMAND world_layout_3ds_test)

# Test far-pass record buffer without 3DS platform types
add_executable(far_records_3ds_test far_records_3ds.cpp)
target_compile_features(far_records_3ds_test PRIVATE cxx_std_98)
target_include_directories(far_records_3ds_test PRIVATE ../source)
add_test(NAME far_records_3ds COMMAND far_records_3ds_test)

# Test local-light math, bounds, and record payload layout
add_executable(local_lights_3ds_test local_lights_3ds.cpp)
set_property(TARGET local_lights_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(local_lights_3ds_test PRIVATE ../source ../../../src/RenderWare/include)
add_test(NAME local_lights_3ds COMMAND local_lights_3ds_test)

# Test Im2D line, polyline, and point primitive expansion
add_executable(im2d_prim_3ds_test im2d_prim_3ds.cpp)
set_property(TARGET im2d_prim_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(im2d_prim_3ds_test PRIVATE ../source ../../../src/RenderWare/include)
add_test(NAME im2d_prim_3ds COMMAND im2d_prim_3ds_test)

# Test Im3D line, polyline, and point view-space quad expansion
add_executable(im3d_lines_3ds_test im3d_lines_3ds.cpp)
set_property(TARGET im3d_lines_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(im3d_lines_3ds_test PRIVATE ../include ../source ../../../src/RenderWare/include)
add_test(NAME im3d_lines_3ds COMMAND im3d_lines_3ds_test)

# Test camera-raster copy layout and rotated UV coordinate remap
add_executable(camera_copy_3ds_test camera_copy_3ds.cpp)
set_property(TARGET camera_copy_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(camera_copy_3ds_test PRIVATE ../source)
add_test(NAME camera_copy_3ds COMMAND camera_copy_3ds_test)

# Verify how much of the picture the heat haze covers, what it fills, and how fast it rises
add_executable(heat_haze_3ds_test heat_haze_3ds.cpp)
set_property(TARGET heat_haze_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(heat_haze_3ds_test PRIVATE ../include)
add_test(NAME heat_haze_3ds COMMAND heat_haze_3ds_test)

add_executable(gamma_3ds_test gamma_3ds.cpp)
target_compile_features(gamma_3ds_test PRIVATE cxx_std_98)
target_include_directories(gamma_3ds_test PRIVATE ../source)
add_test(NAME gamma_3ds COMMAND gamma_3ds_test)

# Test stereoscopic 3D slider hysteresis and depth clamping
add_executable(stereo_3ds_test stereo_3ds.cpp)
target_compile_features(stereo_3ds_test PRIVATE cxx_std_98)
target_include_directories(stereo_3ds_test PRIVATE ../source)
add_test(NAME stereo_3ds COMMAND stereo_3ds_test)

add_executable(stream_failure_3ds_test stream_failure_3ds.cpp)
target_compile_features(stream_failure_3ds_test PRIVATE cxx_std_98)
target_include_directories(stream_failure_3ds_test PRIVATE ../include ../source)
add_test(NAME stream_failure_3ds COMMAND stream_failure_3ds_test)

# Test frame-time tail histogram buckets and percentile computation
add_executable(frame_tail_3ds_test frame_tail_3ds.cpp)
target_compile_features(frame_tail_3ds_test PRIVATE cxx_std_98)
target_include_directories(frame_tail_3ds_test PRIVATE ../include ../source)
add_test(NAME frame_tail_3ds COMMAND frame_tail_3ds_test)

# Test 4-weight GPU skinning bone-palette splitting logic
add_executable(skin_palette_3ds_test skin_palette_3ds.cpp)
target_compile_features(skin_palette_3ds_test PRIVATE cxx_std_98)
target_include_directories(skin_palette_3ds_test PRIVATE ../include ../source)
add_test(NAME skin_palette_3ds COMMAND skin_palette_3ds_test)

add_executable(heap_split_3ds_test heap_split_3ds.cpp ../source/heap_split_3ds.cpp)
target_compile_features(heap_split_3ds_test PRIVATE cxx_std_98)
target_include_directories(heap_split_3ds_test PRIVATE ../include ../source)
add_test(NAME heap_split_3ds COMMAND heap_split_3ds_test)

# Shared ETC1/geometry cache library compiled with console-matching C++98 float rounding
add_library(gtasa_texcache STATIC
  ../texcache/texcache_convert.cpp
  ../texcache/texcache_pack.cpp
  ../texcache/texcache_generate.cpp
  ../texcache/etc1_fast.cpp
  ../texcache/geocache.cpp
  ../../../thirdparty/rg_etc1/rg_etc1.cpp)
set_property(TARGET gtasa_texcache PROPERTY CXX_STANDARD 98)
if(MSVC)
  target_compile_options(gtasa_texcache PRIVATE /fp:precise)
else()
  target_compile_options(gtasa_texcache PRIVATE -ffp-contract=off)
endif()
target_include_directories(gtasa_texcache PUBLIC ../texcache PRIVATE ../../../thirdparty/rg_etc1)

# The same code with reads and allocations that a test can fail
get_target_property(TEXCACHE_SOURCES gtasa_texcache SOURCES)
add_library(gtasa_texcache_faults STATIC ${TEXCACHE_SOURCES} texcache_faults.cpp)
set_property(TARGET gtasa_texcache_faults PROPERTY CXX_STANDARD 98)
target_compile_options(gtasa_texcache_faults PRIVATE -ffp-contract=off
  "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/texcache_faults.h")
target_compile_definitions(gtasa_texcache_faults PRIVATE TEXCACHE_FAULTS_REPLACE)
target_include_directories(gtasa_texcache_faults PUBLIC ../texcache PRIVATE ../../../thirdparty/rg_etc1)

add_executable(texcache_test texcache.cpp)
target_compile_features(texcache_test PRIVATE cxx_std_98)
target_include_directories(texcache_test PRIVATE ../../../thirdparty/rg_etc1)
target_link_libraries(texcache_test PRIVATE gtasa_texcache_faults)
add_test(NAME texcache COMMAND texcache_test ${CMAKE_CURRENT_BINARY_DIR}/texcache-work)

# Test the console's conversion threads on a libctru model
foreach(test texcache_generate_3ds texcache_generate_separate_3ds)
  add_executable(${test}_test texcache_generate_3ds.cpp ../source/texcache_generate_3ds.cpp
    ../source/data_root_3ds.cpp $<TARGET_OBJECTS:loc_3ds_obj>)
  target_compile_features(${test}_test PRIVATE cxx_std_98)
  target_compile_definitions(${test}_test PRIVATE __3DS__)
  target_include_directories(${test}_test PRIVATE stubs ../include ../source ../../linux)
  target_link_libraries(${test}_test PRIVATE gtasa_texcache_faults Threads::Threads)
  add_test(NAME ${test} COMMAND ${test}_test ${CMAKE_CURRENT_BINARY_DIR}/${test}-work)
endforeach()
target_compile_definitions(texcache_generate_separate_3ds_test PRIVATE GTASA_3DS_ROOT="/3ds/satwo")

# Test geometry cache container packing and lookup operations
add_executable(geocache_test geocache.cpp)
target_compile_features(geocache_test PRIVATE cxx_std_98)
target_link_libraries(geocache_test PRIVATE gtasa_texcache_faults)
add_test(NAME geocache COMMAND geocache_test)

# Test the geometry cache writer over several sessions with damage, power cuts, faults, and a full card
add_library(geocache_3ds_faults_obj OBJECT ../source/geocache_3ds.cpp)
set_property(TARGET geocache_3ds_faults_obj PROPERTY CXX_STANDARD 98)
target_compile_options(geocache_3ds_faults_obj PRIVATE "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/texcache_faults.h")
target_compile_definitions(geocache_3ds_faults_obj PRIVATE TEXCACHE_FAULTS_REPLACE)
target_include_directories(geocache_3ds_faults_obj PRIVATE ../include ../source ../texcache)
add_executable(geocache_session_3ds_test geocache_session_3ds.cpp $<TARGET_OBJECTS:geocache_3ds_faults_obj>
  $<TARGET_OBJECTS:data_root_3ds_obj>)
set_property(TARGET geocache_session_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(geocache_session_3ds_test PRIVATE ../include ../source)
target_link_libraries(geocache_session_3ds_test PRIVATE gtasa_texcache_faults)
add_test(NAME geocache_session_3ds
  COMMAND geocache_session_3ds_test ${CMAKE_CURRENT_BINARY_DIR}/geocache-session-work)

# Test the background geometry cache writer thread, SD free-space reserve guard, and slot updates on a libctru model
add_executable(geocache_worker_3ds_test geocache_worker_3ds.cpp ../source/geocache_3ds.cpp
  $<TARGET_OBJECTS:data_root_3ds_obj>)
set_property(TARGET geocache_worker_3ds_test PROPERTY CXX_STANDARD 98)
target_compile_definitions(geocache_worker_3ds_test PRIVATE __3DS__ PLATFORM_LINUX NOASM "__int64=long long")
target_include_directories(geocache_worker_3ds_test PRIVATE stubs ../include ../source ../../linux
                           ../../../src/RenderWare/include)
target_link_libraries(geocache_worker_3ds_test PRIVATE gtasa_texcache Threads::Threads)
add_test(NAME geocache_worker_3ds
  COMMAND geocache_worker_3ds_test ${CMAKE_CURRENT_BINARY_DIR}/geocache-worker-work)

# Test fast ETC1 block texture encoder output
add_executable(etc1_fast_test etc1_fast.cpp)
target_compile_features(etc1_fast_test PRIVATE cxx_std_98)
target_include_directories(etc1_fast_test PRIVATE ../../../thirdparty/rg_etc1)
target_link_libraries(etc1_fast_test PRIVATE gtasa_texcache)
add_test(NAME etc1_fast COMMAND etc1_fast_test)

add_executable(colcache_3ds_test colcache_3ds.cpp ../source/colcache_3ds.cpp)
target_compile_features(colcache_3ds_test PRIVATE cxx_std_98)
target_include_directories(colcache_3ds_test PRIVATE ../include)
target_link_libraries(colcache_3ds_test PRIVATE gtasa_texcache)
add_test(NAME colcache_3ds COMMAND colcache_3ds_test ${CMAKE_CURRENT_BINARY_DIR}/colcache-work)

add_executable(playercache_3ds_test playercache_3ds.cpp ../source/playercache_3ds.cpp ../source/colcache_3ds.cpp)
target_compile_features(playercache_3ds_test PRIVATE cxx_std_98)
target_include_directories(playercache_3ds_test PRIVATE ../include)
target_link_libraries(playercache_3ds_test PRIVATE gtasa_texcache)
add_test(NAME playercache_3ds COMMAND playercache_3ds_test ${CMAKE_CURRENT_BINARY_DIR}/playercache-work)

# Test the console's background player cache writes on a libctru model
add_executable(playercache_worker_3ds_test playercache_worker_3ds.cpp ../source/playercache_3ds.cpp
  ../source/colcache_3ds.cpp)
target_compile_features(playercache_worker_3ds_test PRIVATE cxx_std_98)
target_compile_definitions(playercache_worker_3ds_test PRIVATE __3DS__)
target_include_directories(playercache_worker_3ds_test PRIVATE stubs ../include ../source ../../linux)
target_link_libraries(playercache_worker_3ds_test PRIVATE gtasa_texcache Threads::Threads)
add_test(NAME playercache_worker_3ds
  COMMAND playercache_worker_3ds_test ${CMAKE_CURRENT_BINARY_DIR}/playercache-worker-work)

# Test corona batch state transitions and near-camera depth fade
add_executable(corona_batch_3ds_test corona_batch_3ds.cpp)
set_property(TARGET corona_batch_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(corona_batch_3ds_test PRIVATE ../include)
add_test(NAME corona_batch_3ds COMMAND corona_batch_3ds_test)

# Compare the AI plane heading search with a copy of the game's own search
add_executable(plane_terrain_3ds_test plane_terrain_3ds.cpp)
set_property(TARGET plane_terrain_3ds_test PROPERTY CXX_STANDARD 98)
target_compile_options(plane_terrain_3ds_test PRIVATE -ffp-contract=off)
target_include_directories(plane_terrain_3ds_test PRIVATE ../include)
add_test(NAME plane_terrain_3ds COMMAND plane_terrain_3ds_test)

# Compare the game's sphere against triangle functions with copies of the original ones:
# - They are cut out of their source file, which needs the whole game to compile.
set(COLLISION_SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/../../../src/Game/Collision/Collision.cpp)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${COLLISION_SOURCE})
file(READ ${COLLISION_SOURCE} collision_text)
string(FIND "${collision_text}" "#ifdef PLATFORM_3DS\nstatic inline void SpanOf(float a" slice_begin)
string(FIND "${collision_text}" "bool CCollision::TestLineSphere(" slice_end)
if(slice_begin EQUAL -1 OR slice_end LESS slice_begin)
  message(FATAL_ERROR "The sphere against triangle functions were not found in ${COLLISION_SOURCE}")
endif()
math(EXPR slice_length "${slice_end} - ${slice_begin}")
string(SUBSTRING "${collision_text}" ${slice_begin} ${slice_length} collision_text)
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/sphere_triangle/sphere_triangle_source.inc "${collision_text}")
add_executable(sphere_triangle_3ds_test sphere_triangle_3ds.cpp ../../../src/Game/Collision/ColTriangle.cpp
  ../../../src/Game/Maths/Vector.cpp)
set_property(TARGET sphere_triangle_3ds_test PROPERTY CXX_STANDARD 17)
target_compile_definitions(sphere_triangle_3ds_test PRIVATE PLATFORM_3DS "__int64=long long")
target_compile_options(sphere_triangle_3ds_test PRIVATE -ffp-contract=off)
target_include_directories(sphere_triangle_3ds_test PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/sphere_triangle ../include
                           ../../../src/Game ../../../src ../../../src/RenderWare/include)
add_test(NAME sphere_triangle_3ds COMMAND sphere_triangle_3ds_test)

# Copy whole functions and structures out of a game source, which needs the whole game to compile:
# - each argument after the output is the start of a definition, up to where it differs from others
function(extract_functions source output)
  set(path ${CMAKE_CURRENT_SOURCE_DIR}/../../../src/Game/${source})
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${path})
  file(READ ${path} text)
  foreach(definition ${ARGN})
    string(FIND "${text}" "\n${definition}" start)
    if(start EQUAL -1)
      message(FATAL_ERROR "${definition} was not found in ${path}")
    endif()
    string(SUBSTRING "${text}" ${start} -1 function)
    string(FIND "${function}" "{" open_brace)
    set(stop -1)
    if(NOT open_brace EQUAL -1)
      string(SUBSTRING "${function}" ${open_brace} -1 from_brace)
      string(FIND "${from_brace}" "\n" brace_eol)
      if(NOT brace_eol EQUAL -1)
        string(SUBSTRING "${from_brace}" 0 ${brace_eol} brace_line)
        string(FIND "${brace_line}" "}" close_inline)
        if(NOT close_inline EQUAL -1)
          math(EXPR stop "${open_brace} + ${brace_eol} + 1")
        endif()
      endif()
    endif()
    if(stop EQUAL -1)
      string(FIND "${function}" "\n}" stop)
      math(EXPR stop "${stop} + 2")
      string(SUBSTRING "${function}" ${stop} -1 rest)
      string(FIND "${rest}" "\n" ending)
      math(EXPR stop "${stop} + ${ending} + 1")
    endif()
    string(SUBSTRING "${function}" 0 ${stop} function)
    string(APPEND functions "${function}")
  endforeach()
  file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/${output} CONTENT "@functions@" @ONLY)
endfunction()

# The real memory rescue on a model heap, for tests of game functions that allocate
add_library(heap_model_3ds OBJECT heap_model_3ds.cpp ../source/heap_rescue_3ds.cpp)
target_compile_features(heap_model_3ds PRIVATE cxx_std_11)
target_include_directories(heap_model_3ds PRIVATE stubs ../include ../source)

# Game units with the real RenderWare and game headers
function(use_game_headers target)
  target_compile_features(${target} PRIVATE cxx_std_17)
  target_compile_definitions(${target} PRIVATE PLATFORM_LINUX PLATFORM_3DS NOASM)
  target_compile_options(${target} PRIVATE -Wno-ignored-attributes -funsigned-char
    "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/../../linux/include/gtasa_linux_compat.h"
    "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/../../../src/Game/precompiled.h")
  target_include_directories(${target} PRIVATE ../../linux/include ../include ../../../src/Game ../../../src
                             ../../../src/RenderWare/include)
endfunction()

# Compare both paths of the test of two collision models, and the PC text of the same file:
# - each pair of arguments after the output is the start of a part and the start of what follows it
function(extract_parts source output)
  set(path ${CMAKE_CURRENT_SOURCE_DIR}/../../../src/Game/${source})
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${path})
  file(READ ${path} text)
  set(marks ${ARGN})
  while(marks)
    list(POP_FRONT marks first next)
    string(FIND "${text}" "\n${first}" start)
    if(start EQUAL -1)
      message(FATAL_ERROR "${first} was not found in ${path}")
    endif()
    string(SUBSTRING "${text}" ${start} -1 part)
    string(FIND "${part}" "\n${next}" stop)
    if(stop EQUAL -1)
      message(FATAL_ERROR "${next} was not found after ${first} in ${path}")
    endif()
    string(SUBSTRING "${part}" 0 ${stop} part)
    string(APPEND parts "${part}\n")
  endwhile()
  file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/${output} CONTENT "@parts@" @ONLY)
endfunction()
extract_parts(Collision/Collision.cpp coll_models/coll_models_source.inc
  "#ifdef PLATFORM_3DS\n#include \"coll_select_3ds.h\"" "// libGTASA's DWARF has this class"
  "static const float DISK_MOVEMENT_HIT" "// The numbers left bare in this file"
  "bool CCollision::TestSphereSphere(" "void CCollision::GetBoundingBoxFromTwoSpheres(")
extract_functions(Collision/ColModel.cpp coll_models/coll_models_data_source.inc
  "CBoundingBox::CBoundingBox(" "CCollisionData::CCollisionData(" "void CCollisionData::CalculateTrianglePlanes("
  "void CCollisionData::RemoveTrianglePlanes(" "CColModel::CColModel(")
add_executable(coll_models_3ds_test coll_models_3ds.cpp coll_models_original.cpp
  ../../../src/Game/Collision/ColLine.cpp ../../../src/Game/Collision/ColPoint.cpp
  ../../../src/Game/Collision/ColTriangle.cpp ../../../src/Game/Maths/Matrix.cpp ../../../src/Game/Maths/Vector.cpp)
use_game_headers(coll_models_3ds_test)
target_compile_definitions(coll_models_3ds_test PRIVATE GTASA_3DS_COLL_AB=1 GTASA_3DS_COLL_SELECT=1)
target_compile_options(coll_models_3ds_test PRIVATE -ffp-contract=off)
target_include_directories(coll_models_3ds_test PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/coll_models)
add_test(NAME coll_models_3ds COMMAND coll_models_3ds_test)

# Test the streaming's own load functions while memory is short
extract_functions(Renderer/streaming.cpp stream_memory/stream_memory_source.inc
  "void CStreamingInfo::Init(" "void CStreamingInfo::SetStatus(" "void CStreamingInfo::AddToList("
  "void CStreamingInfo::RemoveFromList(" "CStreamingInfo *CStreamingInfo::GetNext("
  "CStreamingInfo *CStreamingInfo::GetPrev(" "bool CStreamingInfo::InList(" "uint32 CStreamingInfo::GetCdPosn("
  "uint32 CStreamingInfo::GetCdSize(" "bool CStreamingInfo::GetCdPosnAndSize("
  "void CStreamingInfo::SetCdPosnAndSize(" "bool CStreaming::RequestAgainAfterFailure("
  "bool CStreaming::ConvertBufferToObject(" "int32 CStreaming::GetNextFileOnCd("
  "void CStreaming::RequestModelStream(" "void CStreaming::LoadAllRequestedModels(" "void CStreaming::FlushChannels(")
add_executable(stream_memory_3ds_test stream_memory_3ds.cpp $<TARGET_OBJECTS:heap_model_3ds>)
use_game_headers(stream_memory_3ds_test)
target_include_directories(stream_memory_3ds_test PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/stream_memory)
add_test(NAME stream_memory_3ds COMMAND stream_memory_3ds_test)

# Test main archive sizing with sound packs in slot zero and unreadable cache sector recovery
add_library(stream_cache_cdstream_obj OBJECT ../source/cdstream_3ds.cpp ../source/threads_3ds.cpp ../source/repeatable_3ds.cpp)
target_compile_features(stream_cache_cdstream_obj PRIVATE cxx_std_17)
target_compile_definitions(stream_cache_cdstream_obj PRIVATE PLATFORM_3DS __int64=long\ long gtasa_fopen=fopen)
target_include_directories(stream_cache_cdstream_obj PRIVATE stubs ../include ../source ../../linux ../../../src/Game)
extract_functions(Renderer/streaming.cpp stream_cache_recovery/streaming_source.inc
  "void CStreamingInfo::Init(" "void CStreamingInfo::SetStatus(" "void CStreamingInfo::AddToList("
  "void CStreamingInfo::RemoveFromList(" "CStreamingInfo *CStreamingInfo::GetNext("
  "CStreamingInfo *CStreamingInfo::GetPrev(" "bool CStreamingInfo::InList(" "uint32 CStreamingInfo::GetCdPosn("
  "uint32 CStreamingInfo::GetCdSize(" "bool CStreamingInfo::GetCdPosnAndSize("
  "void CStreamingInfo::SetCdPosnAndSize(" "static bool IsOptional3dsCacheImage("
  "void CStreaming::InitImageList(" "static void ImageFailed(" "int32 CStreaming::AddImageToList("
  "static void ReadFailed(" "static bool IsCacheRead(" "void CStreaming::RetryLoadFile("
  "bool CStreaming::RequestAgainAfterFailure(" "bool CStreaming::ConvertBufferToObject("
  "bool CStreaming::ProcessLoadingChannel(" "int32 CStreaming::GetNextFileOnCd("
  "int32 CStreaming::GetCdImageOffset(" "void CStreaming::RequestModelStream("
  "void CStreaming::LoadAllRequestedModels(" "void CStreaming::FlushChannels("
  "int32 CStreaming::GetGta3ImageIndex(")
extract_functions(Core/FileLoader_overlay.cpp stream_cache_recovery/fileloader_source.inc
  "void CStreaming::LoadCdDirectory() {")
add_executable(stream_cache_recovery_3ds_test stream_cache_recovery_3ds.cpp
  $<TARGET_OBJECTS:stream_cache_cdstream_obj> $<TARGET_OBJECTS:geocache_3ds_faults_obj>
  $<TARGET_OBJECTS:data_root_3ds_obj>)
use_game_headers(stream_cache_recovery_3ds_test)
target_include_directories(stream_cache_recovery_3ds_test PRIVATE
  ${CMAKE_CURRENT_BINARY_DIR}/stream_cache_recovery ../source ../texcache stubs)
target_link_libraries(stream_cache_recovery_3ds_test PRIVATE gtasa_texcache_faults Threads::Threads)
add_test(NAME stream_cache_recovery_3ds
  COMMAND stream_cache_recovery_3ds_test ${CMAKE_CURRENT_BINARY_DIR}/stream-cache-recovery-work)

# Test evictions that the menu's textures ask for before the streaming is set up
extract_functions(Renderer/streaming.cpp stream_evict/stream_evict_source.inc
  "void CStreamingInfo::Init(" "void CStreamingInfo::AddToList(" "void CStreamingInfo::RemoveFromList("
  "CStreamingInfo *CStreamingInfo::GetNext(" "CStreamingInfo *CStreamingInfo::GetPrev("
  "struct PortTxdEvictScope" "static void MakeTexturePoolSpaceFor(size_t bytes) {"
  "void CStreaming::MakeTexturePoolRoom(" "static bool EvictLeastUsedModelForMemory("
  "static bool EvictLeastUsedModelForHeap(" "bool CStreaming::EvictUnusedFileForRescue("
  "static void MakeLinearSpaceFor(size_t bytes, size_t probeBytes) {" "void CStreaming::MakeSpaceFor("
  "bool CStreaming::RemoveLeastUsedModel(")
extract_functions(../../port/3ds/source/frontend_3ds.cpp stream_evict/frontend_evict_source.inc
  "bool EvictFrontendModel(" "void ReserveFrontendTextureSpace(")
add_executable(stream_evict_3ds_test stream_evict_3ds.cpp)
use_game_headers(stream_evict_3ds_test)
target_include_directories(stream_evict_3ds_test PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/stream_evict)
add_test(NAME stream_evict_3ds COMMAND stream_evict_3ds_test)

# Test the clothes builder's own functions while memory is short
set(BLEND_TEXTURES "void CClothesBuilder::BlendTextures(RwTexture *pDest, RwTexture *pSrc")
set(BLEND_THREE "${BLEND_TEXTURES},\n                                    RwTexture *pSrc2, float r1, float r2,\n                                    float r3, int32 numColours")
extract_functions(Clothes/ClothesBuilder.cpp clothes_memory/clothes_memory_source.inc
  "bool LayerUsable(" "struct PlayerCacheWaiting" "struct FaultyOutfitRetry"
  "struct OutfitPoolMeasure" "RwTexture *OutfitPoolBytesCB(" "size_t OutfitPoolBytes("
  "size_t PlayerCachePoolBytes(" "RwRaster *PlayerCacheCreateRaster("
  "bool PlayerCacheRestoreTextures(" "bool PlayerCacheReplaceTexels("
  "RpClump *PlayerCacheCreateClump(" "void PlayerCacheSave("
  "RpClump *CClothesBuilder::CreateSkinnedClump(" "bool CClothesBuilder::LoadWaitingTextures("
  "RwTexture *CClothesBuilder::CopyTexture("
  "void CClothesBuilder::PlaceTextureOnTopOfTexture("
  "${BLEND_TEXTURES}, float r1" "${BLEND_THREE})" "${BLEND_THREE},\n                                    RwTexture *pTattoos)")
extract_functions(../../port/3ds/source/render_textures_3ds.cpp clothes_memory/raster_source.inc
  "bool Port3dsRasterWhole(")
add_executable(clothes_memory_3ds_test clothes_memory_3ds.cpp $<TARGET_OBJECTS:heap_model_3ds>
  $<TARGET_OBJECTS:data_root_3ds_obj>)
use_game_headers(clothes_memory_3ds_test)
target_include_directories(clothes_memory_3ds_test PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/clothes_memory)
add_test(NAME clothes_memory_3ds COMMAND clothes_memory_3ds_test)

# RenderWare's own objects, for tests of game code that builds them
set(RW_OBJECT_SOURCES)
foreach(unit world/baclump world/bageomet world/balight world/bamateri world/bamatlst world/bamesh world/bameshop
        src/babbox src/babincam src/babinfrm src/babintex src/bacamera src/baframe src/baimage src/baimras
        src/baraster src/baresamp src/basync src/batextur src/batypehf src/plcore/babinary src/plcore/bacolor
        src/plcore/baerr src/plcore/balist src/plcore/bamatrix src/plcore/bamemory src/plcore/baresour
        src/plcore/bastream src/plcore/batkbin src/plcore/batkreg src/plcore/bavector src/plcore/resmem
        src/plcore/rwstring driver/common/palquant driver/sky2/skygeomread driver/sky2/skyrasdecode
        driver/sky2/skytexread)
  list(APPEND RW_OBJECT_SOURCES ../../../src/RenderWare/${unit}.c)
endforeach()
add_library(rw_objects_3ds OBJECT ${RW_OBJECT_SOURCES})
target_compile_definitions(rw_objects_3ds PRIVATE PLATFORM_LINUX PLATFORM_3DS NOASM)
target_compile_options(rw_objects_3ds PRIVATE -w -funsigned-char
  "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/../../linux/include/gtasa_linux_compat.h")
target_include_directories(rw_objects_3ds PRIVATE ../../linux/include ../include ../../../src/RenderWare/include
                           ../../../src/RenderWare/world)

# Test road signs and number plates while memory for their text is short
extract_functions(Core/Entity.cpp sign_memory/entity_source.inc
  "static bool CreateRoadsignText(" "static void RetryRoadsignText(")
extract_functions(Renderer/2dEffect.cpp sign_memory/effect_source.inc
  "uint16 C2dEffect::Roadsign_GetNumLinesFromFlags(" "uint16 C2dEffect::Roadsign_GetNumLettersFromFlags("
  "uint16 C2dEffect::Roadsign_GetPaletteIDFromFlags(")
extract_functions(Vehicles/Vehicle.cpp sign_memory/vehicle_source.inc
  "bool8 CVehicle::CustomCarPlate_TextureCreate(" "void CVehicle::CustomCarPlate_TextureDestroy("
  "RwTexture *CVehicle::GetCustomPlateTexture(" "void CVehicle::RetryPlateText(" "void CVehicle::PreRender(")
extract_functions(../../port/3ds/source/render_textures_3ds.cpp sign_memory/raster_source.inc
  "RwRaster *Port3dsCreateStoredRaster(")
add_executable(sign_memory_3ds_test sign_memory_3ds.cpp ../../../src/Game/Renderer/CustomRoadsignMgr.cpp
  ../../../src/Game/Renderer/CustomCarPlateMgr.cpp $<TARGET_OBJECTS:rw_objects_3ds>)
use_game_headers(sign_memory_3ds_test)
target_include_directories(sign_memory_3ds_test PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/sign_memory)
add_test(NAME sign_memory_3ds COMMAND sign_memory_3ds_test)

# Test building a model from its cache entry while each allocation fails, and what is captured for the cache
extract_functions(Renderer/MissingAssets.cpp geocache_build/missing_assets_source.inc "bool MissingAssetsIsStandIn(")
extract_functions(../../port/3ds/source/pipes_3ds.cpp geocache_build/night_colours_source.inc
  "struct PortDNGeomExtension {" "static inline PortDNGeomExtension *GetDNGeomExtension("
  "static inline const PortDNGeomExtension *GetDNGeomExtension(" "static void *CopyExtraVertColourCB("
  "RwStream *CCustomBuildingDNPipeline::pluginExtraVertColourStreamReadCB(" "bool PortPipeNightColoursLost(")
add_executable(geocache_build_3ds_test geocache_build_3ds.cpp ../source/geocache_build_3ds.cpp)
use_game_headers(geocache_build_3ds_test)
target_include_directories(geocache_build_3ds_test PRIVATE stubs ../source ../../linux ../../../src/RenderWare
                           ../../../src/RenderWare/src ${CMAKE_CURRENT_BINARY_DIR}/geocache_build)
target_link_libraries(geocache_build_3ds_test PRIVATE gtasa_texcache)
add_test(NAME geocache_build_3ds COMMAND geocache_build_3ds_test)

# Test HOME Menu suspend quiesce hooks, idempotency, resume ordering, and exit safety
add_executable(suspend_3ds_test suspend_3ds.cpp ../source/suspend_3ds.cpp)
set_property(TARGET suspend_3ds_test PROPERTY CXX_STANDARD 98)
target_compile_definitions(suspend_3ds_test PRIVATE GTASA_3DS_SUSPEND_TEST=1)
target_include_directories(suspend_3ds_test PRIVATE ../include ../source)
add_test(NAME suspend_3ds COMMAND suspend_3ds_test)

# Test that the game clock leaves out the time in the HOME Menu, also inside a suspended load
add_executable(timer_away_3ds_test timer_away_3ds.cpp ../../../src/Game/Core/Timer.cpp)
target_compile_features(timer_away_3ds_test PRIVATE cxx_std_17)
target_compile_definitions(timer_away_3ds_test PRIVATE PLATFORM_LINUX PLATFORM_3DS NOASM GTASA_PORT_NO_EAX)
target_compile_options(timer_away_3ds_test PRIVATE -Wno-ignored-attributes -funsigned-char
  "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/../../linux/include/gtasa_linux_compat.h"
  "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/../../../src/Game/precompiled.h")
target_include_directories(timer_away_3ds_test PRIVATE ../../linux/include ../include ../../../src/Game ../../../src
                           ../../../src/RenderWare/include)
add_test(NAME timer_away_3ds COMMAND timer_away_3ds_test)

# Test water rendering step and pass budget tuning helpers
add_executable(water_tuning_3ds_test water_tuning_3ds.cpp)
set_property(TARGET water_tuning_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(water_tuning_3ds_test PRIVATE ../include)
add_test(NAME water_tuning_3ds COMMAND water_tuning_3ds_test)

# Test save-slot metadata cache helpers for front-end menu loading
add_executable(save_slot_cache_3ds_test save_slot_cache_3ds.cpp)
set_property(TARGET save_slot_cache_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(save_slot_cache_3ds_test PRIVATE ../include)
add_test(NAME save_slot_cache_3ds COMMAND save_slot_cache_3ds_test)

# Test writing, checking and listing saved games over failed reads, writes and allocations
add_executable(save_slots_3ds_test
  save_slots_3ds.cpp
  ../source/mission_retry_3ds.cpp
  ../source/persistence_3ds.cpp
  ../../../src/Game/SaveLoad/GenericGameStorage_overlap.cpp
  ../../../src/Game/SaveLoad/PCSave.cpp
  ../../../src/Game/Text/Utf8.cpp)
target_compile_features(save_slots_3ds_test PRIVATE cxx_std_17)
target_compile_definitions(save_slots_3ds_test PRIVATE PLATFORM_LINUX PLATFORM_3DS NOASM)
target_compile_options(save_slots_3ds_test PRIVATE -Wno-ignored-attributes -funsigned-char
  "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/../../linux/include/gtasa_linux_compat.h"
  "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/../../../src/Game/precompiled.h")
target_include_directories(save_slots_3ds_test PRIVATE ../../linux/include ../../linux ../include ../../../src/Game
                           ../../../src ../../../src/RenderWare/include)
add_test(NAME save_slots_3ds COMMAND save_slots_3ds_test)

# Test fire point light budget deduplication and burnable-object filter helpers
add_executable(fire_budget_3ds_test fire_budget_3ds.cpp)
set_property(TARGET fire_budget_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(fire_budget_3ds_test PRIVATE ../include)
add_test(NAME fire_budget_3ds COMMAND fire_budget_3ds_test)

# Test water cannon index batching and frame-alternating LOS thinning helpers
add_executable(watercannon_batch_3ds_test watercannon_batch_3ds.cpp)
set_property(TARGET watercannon_batch_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(watercannon_batch_3ds_test PRIVATE ../include)
add_test(NAME watercannon_batch_3ds COMMAND watercannon_batch_3ds_test)

# Test 3DS frame limiter sanitization, cycling, and VBlank interval mapping
add_executable(frame_limit_3ds_test frame_limit_3ds.cpp)
set_property(TARGET frame_limit_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(frame_limit_3ds_test PRIVATE ../include)
add_test(NAME frame_limit_3ds COMMAND frame_limit_3ds_test)

# Test bounded in-place texture refill queue, batch coalescing, and gating
add_executable(texrefill_3ds_test texrefill_3ds.cpp)
set_property(TARGET texrefill_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(texrefill_3ds_test PRIVATE ../include)
add_test(NAME texrefill_3ds COMMAND texrefill_3ds_test)

# Test cutscene pause gating, skip latch across unpause, and focus-loss non-skip
add_executable(cutscene_pause_3ds_test cutscene_pause_3ds.cpp)
set_property(TARGET cutscene_pause_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(cutscene_pause_3ds_test PRIVATE ../include)
add_test(NAME cutscene_pause_3ds COMMAND cutscene_pause_3ds_test)

# Test decoded-texture mip skip, progressive fallback, and pool-demand sizing
add_executable(decoded_tex_3ds_test decoded_tex_3ds.cpp)
set_property(TARGET decoded_tex_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(decoded_tex_3ds_test PRIVATE ../include)
add_test(NAME decoded_tex_3ds COMMAND decoded_tex_3ds_test)

# Test the levels that world textures leave out, the room they need, and which dictionaries hold them
add_executable(world_texture_3ds_test world_texture_3ds.cpp ../source/world_texture_3ds.cpp)
set_property(TARGET world_texture_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(world_texture_3ds_test PRIVATE ../include)
target_link_libraries(world_texture_3ds_test PRIVATE gtasa_texcache_faults)
add_test(NAME world_texture_3ds COMMAND world_texture_3ds_test)

# Test deferred request purge retention, re-request clearing, and speculative read suppression
add_executable(stream_purge_3ds_test stream_purge_3ds.cpp)
set_property(TARGET stream_purge_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(stream_purge_3ds_test PRIVATE ../include)
add_test(NAME stream_purge_3ds COMMAND stream_purge_3ds_test)

# Test when a map section fits the object pools and when it has to wait
add_executable(ipl_room_3ds_test ipl_room_3ds.cpp)
set_property(TARGET ipl_room_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(ipl_room_3ds_test PRIVATE ../include)
add_test(NAME ipl_room_3ds COMMAND ipl_room_3ds_test)

# Test grass batching modes, odd strip joins, and default grouped selection
add_executable(grass_3ds_test grass_3ds.cpp)
set_property(TARGET grass_3ds_test PROPERTY CXX_STANDARD 98)
target_compile_definitions(grass_3ds_test PRIVATE GTASA_3DS_TEST_HARNESS=1)
target_include_directories(grass_3ds_test PRIVATE stubs ../include ../source ../../../src/RenderWare/include)
add_test(NAME grass_3ds COMMAND grass_3ds_test)

add_executable(grass_3ds_release_test grass_3ds.cpp)
set_property(TARGET grass_3ds_release_test PROPERTY CXX_STANDARD 98)
target_include_directories(grass_3ds_release_test PRIVATE stubs ../include ../source ../../../src/RenderWare/include)
add_test(NAME grass_3ds_release COMMAND grass_3ds_release_test)

# Test aspect-preserving UI typography scales and non-overlapping layout math
add_executable(ui_typography_3ds_test ui_typography_3ds.cpp)
set_property(TARGET ui_typography_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(ui_typography_3ds_test PRIVATE ../include)
add_test(NAME ui_typography_3ds COMMAND ui_typography_3ds_test)

# Verify integer physical-pixel snapping for non-proportional HUD font strings
add_executable(font_snap_3ds_test font_snap_3ds.cpp ../source/view_aspect_3ds.cpp)
set_property(TARGET font_snap_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(font_snap_3ds_test PRIVATE ../include)
add_test(NAME font_snap_3ds COMMAND font_snap_3ds_test)

# Verify the free-aim crosshair cells form a closed ring with its marks
add_executable(crosshair_3ds_test crosshair_3ds.cpp)
set_property(TARGET crosshair_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(crosshair_3ds_test PRIVATE ../include)
add_test(NAME crosshair_3ds COMMAND crosshair_3ds_test)

# Verify 3-tier pixel-exact bitmap font atlas coverage, selection, and quad alignment
add_library(pixel_font_3ds_baker OBJECT ../source/pixel_font_3ds.cpp)
set_property(TARGET pixel_font_3ds_baker PROPERTY CXX_STANDARD 98)
target_compile_definitions(pixel_font_3ds_baker PRIVATE GTASA_3DS_HOST_TEST=1)
target_include_directories(pixel_font_3ds_baker PRIVATE ../include ../source)
add_executable(pixel_font_3ds_test pixel_font_3ds.cpp $<TARGET_OBJECTS:pixel_font_3ds_baker>)
set_property(TARGET pixel_font_3ds_test PROPERTY CXX_STANDARD 98)
target_compile_definitions(pixel_font_3ds_test PRIVATE GTASA_3DS_HOST_TEST=1)
target_include_directories(pixel_font_3ds_test PRIVATE ../include ../source)
add_test(NAME pixel_font_3ds COMMAND pixel_font_3ds_test)

# Test that the game's font code draws letters 1:1 and equally wide in all five languages
# The same letters must fit the narrow columns of a script menu
add_executable(font_letters_3ds_test font_letters_3ds.cpp ../source/view_aspect_3ds.cpp
  ../source/portlog_3ds.cpp ../source/vfx_settings_3ds.cpp
  ../../../src/Game/FrontEnd/MenuSystem.cpp ../../../src/Game/Renderer/font.cpp $<TARGET_OBJECTS:pixel_font_3ds_baker>
  $<TARGET_OBJECTS:data_root_3ds_obj>)
target_compile_features(font_letters_3ds_test PRIVATE cxx_std_17)
target_compile_definitions(font_letters_3ds_test PRIVATE PLATFORM_LINUX PLATFORM_3DS NOASM)
target_compile_options(font_letters_3ds_test PRIVATE -Wno-ignored-attributes -funsigned-char
  "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/../../linux/include/gtasa_linux_compat.h"
  "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/../../../src/Game/precompiled.h")
target_include_directories(font_letters_3ds_test PRIVATE ../../linux/include ../include ../../../src/Game ../../../src
                           ../../../src/RenderWare/include)
add_test(NAME font_letters_3ds COMMAND font_letters_3ds_test)

# Verify bottom screen map and touch HUD layouts, coordinates, and pointer state
add_executable(bottom_ui_3ds_test bottom_ui_3ds.cpp ../source/bottom_ui_state_3ds.cpp ../source/bottom_pickers_3ds.cpp
  ../source/old_layout_3ds.cpp ../source/touch_sticks_3ds.cpp
  $<TARGET_OBJECTS:loc_3ds_obj> $<TARGET_OBJECTS:data_root_3ds_obj>)
set_property(TARGET bottom_ui_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(bottom_ui_3ds_test PRIVATE ../include)
add_test(NAME bottom_ui_3ds COMMAND bottom_ui_3ds_test)

# Verify Old 3DS touch layout zones, floating camera stick, tap-latched looks, and views
add_executable(old_layout_3ds_test old_layout_3ds.cpp ../source/old_layout_3ds.cpp ../source/bottom_ui_state_3ds.cpp
  ../source/bottom_pickers_3ds.cpp ../source/touch_sticks_3ds.cpp
  $<TARGET_OBJECTS:loc_3ds_obj> $<TARGET_OBJECTS:data_root_3ds_obj>)
set_property(TARGET old_layout_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(old_layout_3ds_test PRIVATE ../include)
add_test(NAME old_layout_3ds COMMAND old_layout_3ds_test)

add_executable(touch_sticks_3ds_test touch_sticks_3ds.cpp ../source/touch_sticks_3ds.cpp)
set_property(TARGET touch_sticks_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(touch_sticks_3ds_test PRIVATE ../include)
add_test(NAME touch_sticks_3ds COMMAND touch_sticks_3ds_test)

add_executable(touch_debounce_3ds_test touch_debounce_3ds.cpp ../source/touch_debounce_3ds.cpp)
set_property(TARGET touch_debounce_3ds_test PROPERTY CXX_STANDARD 98)
target_compile_options(touch_debounce_3ds_test PRIVATE -Wall -Wextra)
target_include_directories(touch_debounce_3ds_test PRIVATE ../include)
add_test(NAME touch_debounce_3ds COMMAND touch_debounce_3ds_test)

# Verify radar tile names, DXT1 decoding, 2x upscaling, and the tile budget
add_executable(radar_upscale_3ds_test radar_upscale_3ds.cpp ../source/radar_upscale_3ds.cpp)
set_property(TARGET radar_upscale_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(radar_upscale_3ds_test PRIVATE ../include ../source)
add_test(NAME radar_upscale_3ds COMMAND radar_upscale_3ds_test)

# Verify vector road projection, styling, clipping, and the segment cache
add_executable(radar_roads_3ds_test radar_roads_3ds.cpp ../source/radar_roads_3ds.cpp)
set_property(TARGET radar_roads_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(radar_roads_3ds_test PRIVATE ../include)
add_test(NAME radar_roads_3ds COMMAND radar_roads_3ds_test)

# Verify bottom screen quick weapon and radio picker grids, hit testing, and auto-dismiss rules
add_executable(bottom_pickers_3ds_test bottom_pickers_3ds.cpp ../source/bottom_pickers_3ds.cpp
  ../source/bottom_ui_state_3ds.cpp ../source/old_layout_3ds.cpp ../source/touch_sticks_3ds.cpp
  $<TARGET_OBJECTS:loc_3ds_obj> $<TARGET_OBJECTS:data_root_3ds_obj>)
set_property(TARGET bottom_pickers_3ds_test PROPERTY CXX_STANDARD 98)
target_compile_definitions(bottom_pickers_3ds_test PRIVATE GTASA_3DS_HOST_TEST=1)
target_include_directories(bottom_pickers_3ds_test PRIVATE ../include)
add_test(NAME bottom_pickers_3ds COMMAND bottom_pickers_3ds_test)

# Verify pool game detection, touch layouts, cue-tip drive, cue stroke, and pad merging
add_executable(pool_touch_3ds_test pool_touch_3ds.cpp ../source/pool_touch_3ds.cpp ../source/bottom_ui_state_3ds.cpp
  ../source/bottom_pickers_3ds.cpp ../source/old_layout_3ds.cpp ../source/touch_sticks_3ds.cpp
  $<TARGET_OBJECTS:loc_3ds_obj> $<TARGET_OBJECTS:data_root_3ds_obj>)
set_property(TARGET pool_touch_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(pool_touch_3ds_test PRIVATE ../include)
add_test(NAME pool_touch_3ds COMMAND pool_touch_3ds_test)

# Verify top-screen 2D super-resolution mode resolution, target sizing, transfer flags, and scissor bounds
add_executable(wide_aa_3ds_test wide_aa_3ds.cpp ../source/vfx_settings_3ds.cpp $<TARGET_OBJECTS:data_root_3ds_obj>)
set_property(TARGET wide_aa_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(wide_aa_3ds_test PRIVATE ../include ../source)
add_test(NAME wide_aa_3ds COMMAND wide_aa_3ds_test)

# Verify hot VRAM texture promotion policy, demotion deficit, LRU victim selection, and pending ring
add_executable(vram_tex_cache_3ds_test vram_tex_cache_3ds.cpp)
set_property(TARGET vram_tex_cache_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(vram_tex_cache_3ds_test PRIVATE ../include ../source)
add_test(NAME vram_tex_cache_3ds COMMAND vram_tex_cache_3ds_test)

# Verify intact vehicle panel batching eligibility, material grouping, and transforms
add_executable(vehicle_batch_3ds_test vehicle_batch_3ds.cpp)
set_property(TARGET vehicle_batch_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(vehicle_batch_3ds_test PRIVATE ../include)
add_test(NAME vehicle_batch_3ds COMMAND vehicle_batch_3ds_test)

# Verify audio bank loader handles allocation and stream failures safely
add_executable(bank_loader_3ds_test bank_loader_3ds.cpp ../../../src/Game/Audio/AEPS2Adpcm.cpp ../../../src/Game/Audio/AEPCBankLoader.cpp)
target_compile_features(bank_loader_3ds_test PRIVATE cxx_std_17)
target_compile_definitions(bank_loader_3ds_test PRIVATE PLATFORM_3DS __int64=long\ long)
target_include_directories(bank_loader_3ds_test PRIVATE ../include ../../../src/Game ../../../src/RenderWare/include)
add_test(NAME bank_loader_3ds COMMAND bank_loader_3ds_test)

# Verify that a spoken line which cannot be loaded frees its speech slot
add_executable(speech_slot_3ds_test speech_slot_3ds.cpp ../../../src/Game/Audio/AEPS2Adpcm.cpp ../../../src/Game/Audio/AEPedSpeechAudioEntity.cpp)
target_compile_features(speech_slot_3ds_test PRIVATE cxx_std_17)
target_compile_definitions(speech_slot_3ds_test PRIVATE PLATFORM_3DS PLATFORM_LINUX NOASM GTASA_PORT_NO_EAX)
target_compile_options(speech_slot_3ds_test PRIVATE -Wno-ignored-attributes -funsigned-char
  "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/../../linux/include/gtasa_linux_compat.h"
  "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/../../../src/Game/precompiled.h")
target_include_directories(speech_slot_3ds_test PRIVATE ../include ../../linux/include ../../../src/Game
                           ../../../src ../../../src/RenderWare/include)
add_test(NAME speech_slot_3ds COMMAND speech_slot_3ds_test)

# Verify stencil shadow culling, caching, and alpha-only high-quality texture selection
add_executable(stencil_shadow_3ds_test stencil_shadow_3ds.cpp)
set_property(TARGET stencil_shadow_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(stencil_shadow_3ds_test PRIVATE ../include)
add_test(NAME stencil_shadow_3ds COMMAND stencil_shadow_3ds_test)

# Verify that the player's sharp shadow is as dark and as soft as PC's
add_executable(sharp_shadow_3ds_test sharp_shadow_3ds.cpp)
set_property(TARGET sharp_shadow_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(sharp_shadow_3ds_test PRIVATE ../include)
add_test(NAME sharp_shadow_3ds COMMAND sharp_shadow_3ds_test)

# Verify framebuffer unrotation, wide 2:1 downscaling, and picture files of both screens
add_executable(screen_grab_3ds_test screen_grab_3ds.cpp)
set_property(TARGET screen_grab_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(screen_grab_3ds_test PRIVATE ../source)
add_test(NAME screen_grab_3ds COMMAND screen_grab_3ds_test)

# Verify the sound file's WAV header, block queue order, sample count, and dropped block accounting
add_executable(sound_dump_3ds_test sound_dump_3ds.cpp)
set_property(TARGET sound_dump_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(sound_dump_3ds_test PRIVATE ../include ../source)
add_test(NAME sound_dump_3ds COMMAND sound_dump_3ds_test)

# Verify New 3DS gyroscope filter math, FOV scaling, and refcount-safe power transitions
add_executable(gyro_3ds_test gyro_3ds.cpp ../source/gyro_3ds.cpp)
set_property(TARGET gyro_3ds_test PROPERTY CXX_STANDARD 98)
target_compile_definitions(gyro_3ds_test PRIVATE GTASA_3DS_TEST_HARNESS=1)
target_include_directories(gyro_3ds_test PRIVATE ../include)
add_test(NAME gyro_3ds COMMAND gyro_3ds_test)

# Verify the turret speed with the game's own lines, taken from where the view does not steer the gun
function(extract_turret_step source function name)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/${source})
  file(READ ${CMAKE_CURRENT_SOURCE_DIR}/${source} text)
  string(FIND "${text}" "void CAutomobile::${function}(" start)
  string(SUBSTRING "${text}" ${start} -1 text)
  string(FIND "${text}" "if (GunOrientation < -PI)" stop)
  string(SUBSTRING "${text}" 0 ${stop} text)
  string(FIND "${text}" "#ifdef PLATFORM_3DS" start REVERSE)
  string(SUBSTRING "${text}" ${start} -1 text)
  string(FIND "${text}" "#endif" stop)
  string(SUBSTRING "${text}" 0 ${stop} text)
  file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/turret/${name}.inc CONTENT "@text@#endif\n" @ONLY)
endfunction()
extract_turret_step(../../../src/Game/Vehicles/Automobile.cpp TankControl tank_step)
extract_turret_step(../../../src/Game/Renderer/watercannon.cpp FireTruckControl water_cannon_step)
add_executable(turret_3ds_test turret_3ds.cpp ../source/gyro_3ds.cpp ../source/input_3ds.cpp
  ../source/control_map_3ds.cpp $<TARGET_OBJECTS:loc_3ds_obj> $<TARGET_OBJECTS:data_root_3ds_obj>)
set_property(TARGET turret_3ds_test PROPERTY CXX_STANDARD 17)
target_include_directories(turret_3ds_test PRIVATE ../include ${CMAKE_CURRENT_BINARY_DIR}/turret)
add_test(NAME turret_3ds COMMAND turret_3ds_test)

# Copy the lines of a source file from one text up to another into a file that a test includes
function(extract_lines name source first stop)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/${source})
  file(READ ${CMAKE_CURRENT_SOURCE_DIR}/${source} text)
  string(FIND "${text}" "${first}" start)
  string(SUBSTRING "${text}" ${start} -1 text)
  string(FIND "${text}" "${stop}" stop)
  string(SUBSTRING "${text}" 0 ${stop} text)
  file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/${name}.inc CONTENT "@text@" @ONLY)
endfunction()

# Verify that a weapon tapped during an aim is taken after it, with the game's own lines
extract_lines(weapon_touch/pad_queue ../../../src/Game/Core/Pad.cpp "static int s_touchWeaponPending = 0" "#endif")
extract_lines(weapon_touch/pad_update ../../../src/Game/Core/Pad.cpp
              "    s_touchWeaponPulse = s_touchWeaponPending" "  }\n#endif")
extract_lines(weapon_touch/pad_cycle ../../../src/Game/Core/Pad.cpp
              "bool CPad::CycleWeaponLeftJustDown()" "Bool8 CPad::GetTarget()")
extract_lines(weapon_touch/weapon_switch ../../../src/Game/Peds/PlayerPed.cpp
              "void CPlayerPed::ProcessWeaponSwitch(" "void CPlayerPed::PickWeaponAllowedFor2Player()")
extract_lines(weapon_touch/weapon_lock ../source/bottom_ui_3ds.cpp
              "bool IsWeaponChangeLocked(" "void SyncLiveInteractionFlags()")
extract_lines(weapon_touch/weapon_lock_sync ../source/bottom_ui_3ds.cpp
              "    g_uiState.weaponsLocked = " "    const bool tunable")
add_executable(weapon_touch_3ds_test weapon_touch_3ds.cpp)
set_property(TARGET weapon_touch_3ds_test PROPERTY CXX_STANDARD 17)
target_include_directories(weapon_touch_3ds_test PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/weapon_touch)
add_test(NAME weapon_touch_3ds COMMAND weapon_touch_3ds_test)

# Verify that the button page tells what a pair of buttons does, with the page's own lines
extract_lines(button_card/button_state ../source/frontend_3ds.cpp
              "// Rows of the button page after the functions" "// Horizontal start of sliders")
extract_lines(button_card/button_card ../source/frontend_3ds.cpp
              "// Row kind in the order of the button page" "void PortFrontendResetControlsDefaults()")
extract_lines(button_card/card_struct ../include/frontend_3ds.h
              "struct PortControlMapCard" "// Describe one row of the button page")
add_executable(button_card_3ds_test button_card_3ds.cpp ../source/control_map_3ds.cpp ../source/input_3ds.cpp
  $<TARGET_OBJECTS:loc_3ds_obj> $<TARGET_OBJECTS:data_root_3ds_obj>)
set_property(TARGET button_card_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(button_card_3ds_test PRIVATE ../include ../source ${CMAKE_CURRENT_BINARY_DIR}/button_card)
add_test(NAME button_card_3ds COMMAND button_card_3ds_test)

# Verify which views stay where the player turned them, for each camera setting
# - the traits of a vehicle come from the game's own lines
set(camera_source ${CMAKE_CURRENT_SOURCE_DIR}/../../../src/Game/Core/Camera.cpp)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${camera_source})
file(READ ${camera_source} text)
string(FIND "${text}" "static inline bool PortIsTurretVehicle(" start)
string(SUBSTRING "${text}" ${start} -1 text)
string(FIND "${text}" "bool PortFreeViewAimsGun(" stop)
string(SUBSTRING "${text}" 0 ${stop} text)
string(REGEX REPLACE "static CVector [^\n]*\n" "" text "${text}")
file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/free_camera/vehicle_view.inc CONTENT "@text@" @ONLY)
# - so does the start of a chase view, which a garage exit runs with the view kept
file(READ ${camera_source} text)
string(FIND "${text}" "void CCam::Process_FollowCar_SA(" start)
string(SUBSTRING "${text}" ${start} -1 text)
string(FIND "${text}" "  if (ResetStatics || TheCamera.m_bCamDirectlyBehind" start)
string(SUBSTRING "${text}" ${start} -1 text)
string(FIND "${text}" "  float fTempLength =" stop)
string(SUBSTRING "${text}" 0 ${stop} text)
file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/free_camera/vehicle_start.inc CONTENT "@text@" @ONLY)
add_executable(free_camera_3ds_test free_camera_3ds.cpp ../source/free_camera_3ds.cpp)
set_property(TARGET free_camera_3ds_test PROPERTY CXX_STANDARD 17)
target_include_directories(free_camera_3ds_test PRIVATE ../include ../../../src/Game/Core
                           ${CMAKE_CURRENT_BINARY_DIR}/free_camera)
add_test(NAME free_camera_3ds COMMAND free_camera_3ds_test)

# Verify User Track Player MP3 (dr_mp3) and WAV decoders (mono/stereo, chunks, seek, duration)
add_executable(usertracks_3ds_test
  usertracks_3ds.cpp
  ../source/usertracks_mp3_3ds.cpp
  ../source/dr_mp3_impl.c
  ../../../src/Game/Audio/AEWaveDecoder.cpp
  ../../../src/Game/Audio/AEStreamingDecoder.cpp)
target_compile_features(usertracks_3ds_test PRIVATE cxx_std_17)
target_compile_definitions(usertracks_3ds_test PRIVATE PLATFORM_3DS PLATFORM_LINUX GTASA_3DS_HOST_TEST=1 NOASM __int64=long\ long)
target_compile_options(usertracks_3ds_test PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wno-ignored-attributes>)
target_include_directories(usertracks_3ds_test PRIVATE ../include ../../linux/include ../../../src/Game
                           ../../../src/RenderWare/include ../../../thirdparty/dr_mp3)
add_test(NAME usertracks_3ds COMMAND usertracks_3ds_test)

# Verify that the scan of the player's music at start asks the card for no single file
add_executable(usertracks_autoscan_3ds_test
  usertracks_autoscan_3ds.cpp
  ../source/win32_3ds.cpp
  ../source/usertracks_mp3_3ds.cpp
  ../source/dr_mp3_impl.c
  ../../../src/Game/Audio/AEStreamingDecoder.cpp
  ../../../src/Game/Audio/AEUserRadioTrackManager.cpp
  ../../../src/Game/Audio/AEWaveDecoder.cpp)
target_compile_features(usertracks_autoscan_3ds_test PRIVATE cxx_std_17)
target_compile_definitions(usertracks_autoscan_3ds_test PRIVATE PLATFORM_3DS PLATFORM_LINUX GTASA_3DS_HOST_TEST=1 NOASM
  GTASA_PORT_NO_EAX)
target_compile_options(usertracks_autoscan_3ds_test PRIVATE -funsigned-char
  $<$<COMPILE_LANGUAGE:CXX>:-Wno-ignored-attributes>
  "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/../../linux/include/gtasa_linux_compat.h>"
  "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/../../../src/Game/precompiled.h>")
target_include_directories(usertracks_autoscan_3ds_test PRIVATE stubs ../include ../source ../../linux
                           ../../linux/include ../../../src/Game ../../../src ../../../src/RenderWare/include
                           ../../../thirdparty/dr_mp3 ../../../thirdparty/libogg-1.3.6/include
                           ../../../thirdparty/libvorbis-1.3.7/include)
add_test(NAME usertracks_autoscan_3ds COMMAND usertracks_autoscan_3ds_test)

# Verify Cheats bottom-screen keyboard layout, hit-testing, focus navigation, and JamCRC normalization
add_executable(cheat_keyboard_3ds_test cheat_keyboard_3ds.cpp ../source/cheat_keyboard_3ds.cpp
  $<TARGET_OBJECTS:loc_3ds_obj> $<TARGET_OBJECTS:data_root_3ds_obj>)
target_compile_features(cheat_keyboard_3ds_test PRIVATE cxx_std_17)
target_include_directories(cheat_keyboard_3ds_test PRIVATE ../include ../../../src/Game)
add_test(NAME cheat_keyboard_3ds COMMAND cheat_keyboard_3ds_test)

# Verify New 3DS positional button-sequence cheat mapping and edge triggers
add_executable(cheat_pad_3ds_test cheat_pad_3ds.cpp)
target_compile_features(cheat_pad_3ds_test PRIVATE cxx_std_17)
target_include_directories(cheat_pad_3ds_test PRIVATE ../include)
add_test(NAME cheat_pad_3ds COMMAND cheat_pad_3ds_test)

# Verify Cheats picker catalog, layout, navigation, touch events, and localization keys
add_executable(cheat_menu_3ds_test cheat_menu_3ds.cpp ../source/cheat_menu_3ds.cpp
  $<TARGET_OBJECTS:loc_3ds_obj> $<TARGET_OBJECTS:data_root_3ds_obj>)
set_property(TARGET cheat_menu_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(cheat_menu_3ds_test PRIVATE ../include ../source)
add_test(NAME cheat_menu_3ds COMMAND cheat_menu_3ds_test)

# Verify Core 2 EAX 4.0 lightweight Schroeder/Freeverb wet bus presets, decay, dry bypass, and safety
add_executable(audio_reverb_3ds_test audio_reverb_3ds.cpp ../source/audio_reverb_3ds.cpp)
set_property(TARGET audio_reverb_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(audio_reverb_3ds_test PRIVATE ../include)
add_test(NAME audio_reverb_3ds COMMAND audio_reverb_3ds_test)

# Verify streaming budget pacing, lookahead, hint bucket, and texture-pool hysteresis helpers
add_executable(stream_tuning_3ds_test stream_tuning_3ds.cpp)
set_property(TARGET stream_tuning_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(stream_tuning_3ds_test PRIVATE ../include)
add_test(NAME stream_tuning_3ds COMMAND stream_tuning_3ds_test)

# Verify that the garages' early answer about a car never contradicts their full test
add_executable(garage_reach_3ds_test garage_reach_3ds.cpp)
set_property(TARGET garage_reach_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(garage_reach_3ds_test PRIVATE ../include)
add_test(NAME garage_reach_3ds COMMAND garage_reach_3ds_test)

# Verify that the short triangle lists of moving spheres pick what the full scan picks
add_executable(coll_select_3ds_test coll_select_3ds.cpp)
set_property(TARGET coll_select_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(coll_select_3ds_test PRIVATE ../include)
add_test(NAME coll_select_3ds COMMAND coll_select_3ds_test)

# Verify that a script's menu clears the help box in whole pixels and stays on the screen
add_executable(menu_place_3ds_test menu_place_3ds.cpp)
set_property(TARGET menu_place_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(menu_place_3ds_test PRIVATE ../include)
add_test(NAME menu_place_3ds COMMAND menu_place_3ds_test)

# Verify that the rows of the mission counters stand clear of each other and of the texts below
add_executable(counter_rows_3ds_test counter_rows_3ds.cpp)
set_property(TARGET counter_rows_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(counter_rows_3ds_test PRIVATE ../include)
add_test(NAME counter_rows_3ds COMMAND counter_rows_3ds_test)

# Verify that the hints of the rhythm challenges name the D-Pad in every language of the game
add_executable(rhythm_hint_3ds_test rhythm_hint_3ds.cpp $<TARGET_OBJECTS:loc_3ds_obj> $<TARGET_OBJECTS:data_root_3ds_obj>)
set_property(TARGET rhythm_hint_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(rhythm_hint_3ds_test PRIVATE ../include)
add_test(NAME rhythm_hint_3ds COMMAND rhythm_hint_3ds_test)

# Verify Ogg Vorbis tracks with large covers and refused allocations under the decoder budget
set(VORBIS_TEST_DIR ../../../thirdparty/libvorbis-1.3.7)
set(OGG_TEST_DIR ../../../thirdparty/libogg-1.3.6)
set(VORBIS_TEST_SOURCES ${OGG_TEST_DIR}/src/bitwise.c ${OGG_TEST_DIR}/src/framing.c)
foreach(unit bitrate block codebook envelope floor0 floor1 info lookup lpc lsp mapping0 mdct psy registry res0
        sharedbook smallft synthesis vorbisfile window)
  list(APPEND VORBIS_TEST_SOURCES ${VORBIS_TEST_DIR}/lib/${unit}.c)
endforeach()
add_library(vorbis_memory_3ds_codec OBJECT ${VORBIS_TEST_SOURCES})
target_compile_definitions(vorbis_memory_3ds_codec PRIVATE PLATFORM_3DS HAVE_ALLOCA_H)
target_compile_options(vorbis_memory_3ds_codec PRIVATE
  "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/wrapped_alloc_3ds.h")
target_include_directories(vorbis_memory_3ds_codec PRIVATE ../include ${OGG_TEST_DIR}/include
                           ${VORBIS_TEST_DIR}/include ${VORBIS_TEST_DIR}/lib)
add_executable(vorbis_memory_3ds_test
  vorbis_memory_3ds.cpp
  ../source/memory_3ds.cpp
  ../source/gpu_release_3ds.cpp
  ../../../src/Game/Audio/AEVorbisDecoder.cpp
  ../../../src/Game/Audio/AEStreamingDecoder.cpp
  $<TARGET_OBJECTS:vorbis_memory_3ds_codec>)
target_compile_features(vorbis_memory_3ds_test PRIVATE cxx_std_17)
target_compile_definitions(vorbis_memory_3ds_test PRIVATE PLATFORM_3DS PLATFORM_LINUX NOASM __int64=long\ long
  __real_malloc=hostMalloc __real_calloc=calloc __real_realloc=hostRealloc __real_free=hostFree
  __real_memalign=hostMemalign __real__malloc_r=hostMallocR __real__calloc_r=hostCallocR
  __real__realloc_r=hostReallocR __real__memalign_r=hostMemalignR __real__free_r=hostFreeR)
target_compile_options(vorbis_memory_3ds_test PRIVATE -Wno-ignored-attributes)
target_include_directories(vorbis_memory_3ds_test PRIVATE stubs ../include ../source ../../linux/include
                           ../../../src/Game ../../../src/RenderWare/include ${OGG_TEST_DIR}/include
                           ${VORBIS_TEST_DIR}/include ${VORBIS_TEST_DIR}/lib)
target_link_libraries(vorbis_memory_3ds_test PRIVATE Threads::Threads)
if(NOT APPLE)
  target_link_libraries(vorbis_memory_3ds_test PRIVATE m)
endif()
add_test(NAME vorbis_memory_3ds COMMAND vorbis_memory_3ds_test)

# Verify direct kernel cache flush routing, mode switches, 3DSX safety, and permanent fallback
add_executable(cache_flush_3ds_test cache_flush_3ds.cpp ../source/cache_flush_3ds.cpp)
target_compile_features(cache_flush_3ds_test PRIVATE cxx_std_98)
target_compile_definitions(cache_flush_3ds_test PRIVATE GTASA_3DS_TEST_HARNESS=1)
target_include_directories(cache_flush_3ds_test PRIVATE stubs ../include)
add_test(NAME cache_flush_3ds COMMAND cache_flush_3ds_test)

# Verify lock-free audio cursor snapshot coherence under concurrent writer updates
add_executable(audio_cursor_3ds_test audio_cursor_3ds.cpp)
target_compile_features(audio_cursor_3ds_test PRIVATE cxx_std_98)
target_include_directories(audio_cursor_3ds_test PRIVATE ../include)
target_link_libraries(audio_cursor_3ds_test PRIVATE Threads::Threads)
add_test(NAME audio_cursor_3ds COMMAND audio_cursor_3ds_test)

# Verify Vorbis float-to-int rounding and aligned word-XOR audio stream decryption
add_executable(vorbis_ftoi_3ds_test vorbis_ftoi_3ds.cpp ../../../src/Game/Audio/AEStreamTransformer.cpp)
target_compile_features(vorbis_ftoi_3ds_test PRIVATE cxx_std_17)
target_include_directories(vorbis_ftoi_3ds_test PRIVATE ../include ../../../src/Game
                           ../../../thirdparty/libogg-1.3.6/include ../../../thirdparty/libvorbis-1.3.7/include
                           ../../../thirdparty/libvorbis-1.3.7/lib)
if(NOT APPLE)
  target_link_libraries(vorbis_ftoi_3ds_test PRIVATE m)
endif()
add_test(NAME vorbis_ftoi_3ds COMMAND vorbis_ftoi_3ds_test)

# Verify per-sector visibility cache invalidation, bloom tracking, and screening parity
add_executable(vis_sector_cache_3ds_test vis_sector_cache_3ds.cpp)
set_property(TARGET vis_sector_cache_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(vis_sector_cache_3ds_test PRIVATE ../include)
if(NOT APPLE)
  target_link_libraries(vis_sector_cache_3ds_test PRIVATE m)
endif()
add_test(NAME vis_sector_cache_3ds COMMAND vis_sector_cache_3ds_test)

# Verify precomputed static occluder geometry matches stock rotation and plane math
add_executable(occluder_cache_3ds_test occluder_cache_3ds.cpp)
set_property(TARGET occluder_cache_3ds_test PROPERTY CXX_STANDARD 98)
target_compile_options(occluder_cache_3ds_test PRIVATE -ffp-contract=off)
target_include_directories(occluder_cache_3ds_test PRIVATE ../include)
if(NOT APPLE)
  target_link_libraries(occluder_cache_3ds_test PRIVATE m)
endif()
add_test(NAME occluder_cache_3ds COMMAND occluder_cache_3ds_test)

# Verify per-sector collidable building sphere cache parity and invalidation
add_executable(coll_sector_cache_3ds_test coll_sector_cache_3ds.cpp)
set_property(TARGET coll_sector_cache_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(coll_sector_cache_3ds_test PRIVATE ../include)
if(NOT APPLE)
  target_link_libraries(coll_sector_cache_3ds_test PRIVATE m)
endif()
add_test(NAME coll_sector_cache_3ds COMMAND coll_sector_cache_3ds_test)

# Test pedestrian skip predicates, comparison checker, and sampled ped_split_3ds profiler
add_executable(ped_split_3ds_test ped_split_3ds.cpp ../source/ped_split_3ds.cpp)
target_compile_features(ped_split_3ds_test PRIVATE cxx_std_98)
target_compile_definitions(ped_split_3ds_test PRIVATE GTASA_3DS_TEST_HARNESS=1 GTASA_3DS_PED_SPLIT=1)
target_include_directories(ped_split_3ds_test PRIVATE stubs ../include ../source)
add_test(NAME ped_split_3ds COMMAND ped_split_3ds_test)

# Verify flight IPL lookahead box clamping, sky hysteresis, and foliage fade curves
add_executable(flight_vis_3ds_test flight_vis_3ds.cpp)
set_property(TARGET flight_vis_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(flight_vis_3ds_test PRIVATE ../include)
if(NOT APPLE)
  target_link_libraries(flight_vis_3ds_test PRIVATE m)
endif()
add_test(NAME flight_vis_3ds COMMAND flight_vis_3ds_test)

# Verify shared shadow atlas geometry, slot selection, vehicle offset, and VFX routing
add_executable(shadow_atlas_3ds_test shadow_atlas_3ds.cpp ../source/vfx_settings_3ds.cpp
  $<TARGET_OBJECTS:data_root_3ds_obj>)
set_property(TARGET shadow_atlas_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(shadow_atlas_3ds_test PRIVATE ../include)
if(NOT APPLE)
  target_link_libraries(shadow_atlas_3ds_test PRIVATE m)
endif()
add_test(NAME shadow_atlas_3ds COMMAND shadow_atlas_3ds_test)

# Verify ARM11 clock probe classification and diagnostic HUD string formatting
add_executable(diag_hud_3ds_test diag_hud_3ds.cpp ../source/cpu_clock_3ds.cpp ../source/diag_hud_3ds.cpp)
target_compile_features(diag_hud_3ds_test PRIVATE cxx_std_98)
target_include_directories(diag_hud_3ds_test PRIVATE ../include ../source)
add_test(NAME diag_hud_3ds COMMAND diag_hud_3ds_test)

# Verify matte pedestrian shading math and vehicle specular saturation clamping
add_executable(ped_shading_3ds_test ped_shading_3ds.cpp)
set_property(TARGET ped_shading_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(ped_shading_3ds_test PRIVATE ../include)
if(NOT APPLE)
  target_link_libraries(ped_shading_3ds_test PRIVATE m)
endif()
add_test(NAME ped_shading_3ds COMMAND ped_shading_3ds_test)

# Verify per-fragment pedestrian lighting clears slot zero when no lights remain active
add_executable(ped_light_clear_3ds_test ped_light_clear_3ds.cpp)
set_property(TARGET ped_light_clear_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(ped_light_clear_3ds_test PRIVATE ../include)
if(NOT APPLE)
  target_link_libraries(ped_light_clear_3ds_test PRIVATE m)
endif()
add_test(NAME ped_light_clear_3ds COMMAND ped_light_clear_3ds_test)

# Verify hoisted vehicle AI checks, squared speed guards, cadence, and dry rolling wheel skip
add_executable(car_ai_fast_3ds_test car_ai_fast_3ds.cpp)
set_property(TARGET car_ai_fast_3ds_test PROPERTY CXX_STANDARD 98)
if(NOT APPLE)
  target_link_libraries(car_ai_fast_3ds_test PRIVATE m)
endif()
add_test(NAME car_ai_fast_3ds COMMAND car_ai_fast_3ds_test)

# Verify integer-bound path node rejection never drops a candidate accepted by float math
add_executable(pathfind_int_prune_3ds_test pathfind_int_prune_3ds.cpp)
set_property(TARGET pathfind_int_prune_3ds_test PROPERTY CXX_STANDARD 98)
if(NOT APPLE)
  target_link_libraries(pathfind_int_prune_3ds_test PRIVATE m)
endif()
add_test(NAME pathfind_int_prune_3ds COMMAND pathfind_int_prune_3ds_test)

# Verify precomputed partial-association masks produce bit-exact blend sums
add_executable(anim_blend_3ds_test anim_blend_3ds.cpp)
set_property(TARGET anim_blend_3ds_test PROPERTY CXX_STANDARD 98)
add_test(NAME anim_blend_3ds COMMAND anim_blend_3ds_test)

# Verify cheat submission reports unavailable state separately from invalid codes
extract_functions(Control/cheat.cpp cheat_submit/cheat_submit_source.inc
  "CCheat::eCheatSubmitResult CCheat::SubmitCheatCode(")
add_executable(cheat_submit_3ds_test cheat_submit_3ds.cpp)
set_property(TARGET cheat_submit_3ds_test PROPERTY CXX_STANDARD 17)
target_include_directories(cheat_submit_3ds_test PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/cheat_submit)
add_test(NAME cheat_submit_3ds COMMAND cheat_submit_3ds_test)

# Verify mission pack scanning stops at array capacity and closes opened files
extract_functions(../../port/3ds/source/frontend_3ds.cpp mission_packs/mission_packs_source.inc
  "bool8 PortFrontendScanMissionPacks(")
add_executable(mission_packs_3ds_test mission_packs_3ds.cpp)
set_property(TARGET mission_packs_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(mission_packs_3ds_test PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/mission_packs)
add_test(NAME mission_packs_3ds COMMAND mission_packs_3ds_test)

# Verify mission pack SCR.SCM reads end with a message on empty or truncated files
extract_parts(Control/script.cpp mission_pack_script/script_init_pack.inc
  "  if (CGame::bMissionPackGame) {" "  if (!CGame::bMissionPackGame) {")
extract_parts(Control/script6.cpp mission_pack_script/script_mission_pack.inc
  "    if (CGame::bMissionPackGame) {" "    CFileMgr::SetDir(\"\");")
add_executable(mission_pack_script_3ds_test mission_pack_script_3ds.cpp)
set_property(TARGET mission_pack_script_3ds_test PROPERTY CXX_STANDARD 17)
target_compile_definitions(mission_pack_script_3ds_test PRIVATE PLATFORM_3DS)
target_include_directories(mission_pack_script_3ds_test PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/mission_pack_script)
add_test(NAME mission_pack_script_3ds COMMAND mission_pack_script_3ds_test)

# Verify photo saving reports I/O errors, cleans temp files, and catches libjpeg fatal exits
extract_parts(jpeg/jpeg.cpp photo_save/photo_save_source.inc
  "#ifdef PLATFORM_3DS\nstatic bool g_jpegWriteFailed;" "static int32 gBufferId;"
  "void InitDestination(j_compress_ptr cinfo)" "void JPegCompressScreen("
  "void JPegCompressScreenToFile(RwCamera *pCamera, const char *pFilename)"
  "#if defined(PLATFORM_3DS) && defined(GTASA_PORT_IJG_JPEGLIB)")
add_executable(photo_save_3ds_test photo_save_3ds.cpp)
set_property(TARGET photo_save_3ds_test PROPERTY CXX_STANDARD 17)
target_include_directories(photo_save_3ds_test PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/photo_save)
add_test(NAME photo_save_3ds COMMAND photo_save_3ds_test)

# Verify wheel ratio, wheel height, and child script start order match the PC code
extract_parts(Vehicles/Automobile.cpp sim_parity/wheel_ratio.inc
  "    if (GetModelIndex() == MODEL_RCBARON)" "    CVector aWheelSpeeds[MAX_WHEELS];")
extract_parts(Vehicles/Automobile.cpp sim_parity/wheel_height.inc
  "    DoBurstAndSoftGroundRatios();" "      // a literal 1.0f:")
extract_parts(Control/script.cpp sim_parity/script_list.inc
  "void CRunningScript::RemoveScriptFromList(CRunningScript **ppList)" "// A fix of PC's own crash"
  "CRunningScript *CTheScripts::StartNewScript(UInt8 *pStartPC)" "// Equivalent: the protection rewrote the original: the 3-byte padding")
extract_parts(Control/script.cpp sim_parity/script_start_cmd.inc
  "  case COMMAND_START_NEW_SCRIPT:" "  case COMMAND_GOSUB:")
add_executable(sim_parity_3ds_test sim_parity_3ds.cpp)
set_property(TARGET sim_parity_3ds_test PROPERTY CXX_STANDARD 17)
target_compile_options(sim_parity_3ds_test PRIVATE -ffp-contract=off -Wall -Wextra)
target_include_directories(sim_parity_3ds_test PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/sim_parity)
add_test(NAME sim_parity_3ds COMMAND sim_parity_3ds_test)

# Verify Core 2 water, grass, and shadow jobs match main-thread output and handle concurrency/fallback
add_executable(core2_jobs_3ds_test
  core2_jobs_3ds.cpp
  ../source/core2_jobs_3ds.cpp
  ../source/water_job_3ds.cpp
  ../source/grass_job_3ds.cpp
  ../source/shadow_job_3ds.cpp)
set_property(TARGET core2_jobs_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(core2_jobs_3ds_test PRIVATE stubs ../include)
target_link_libraries(core2_jobs_3ds_test PRIVATE Threads::Threads)
if(NOT APPLE)
  target_link_libraries(core2_jobs_3ds_test PRIVATE m)
endif()
add_test(NAME core2_jobs_3ds COMMAND core2_jobs_3ds_test)

# Verify particle alpha-bounds extraction, quad crop parity, table lifecycle, and counters
add_executable(particle_crop_3ds_test particle_crop_3ds.cpp ../source/particle_crop_3ds.cpp)
set_property(TARGET particle_crop_3ds_test PROPERTY CXX_STANDARD 98)
target_compile_definitions(particle_crop_3ds_test PRIVATE GTASA_3DS_COUNTERS=1)
target_include_directories(particle_crop_3ds_test PRIVATE ../include)
target_link_libraries(particle_crop_3ds_test PRIVATE gtasa_texcache)
add_test(NAME particle_crop_3ds COMMAND particle_crop_3ds_test)

# Verify progress screen flush bar bounds, pillarboxed 4:3 art band, and panel containment
add_executable(progress_screen_3ds_test progress_screen_3ds.cpp)
set_property(TARGET progress_screen_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(progress_screen_3ds_test PRIVATE ../include)
if(NOT APPLE)
  target_link_libraries(progress_screen_3ds_test PRIVATE m)
endif()
add_test(NAME progress_screen_3ds COMMAND progress_screen_3ds_test)

# Verify PortLoc key coverage, fallback chain, INI override parsing, UTF-8 decoding, and Unicode glyph atlas
add_executable(loc_3ds_test loc_3ds.cpp $<TARGET_OBJECTS:loc_3ds_obj> $<TARGET_OBJECTS:data_root_3ds_obj>
  $<TARGET_OBJECTS:pixel_font_3ds_baker>)
set_property(TARGET loc_3ds_test PROPERTY CXX_STANDARD 98)
target_compile_definitions(loc_3ds_test PRIVATE GTASA_3DS_HOST_TEST=1)
target_include_directories(loc_3ds_test PRIVATE ../include ../source)
add_test(NAME loc_3ds COMMAND loc_3ds_test)

# Verify Graphics/Gameplay preset table, console-model first-boot defaults, and sa.ini carry-over
add_executable(settings_presets_3ds_test
  settings_presets_3ds.cpp
  ../source/settings_presets_3ds.cpp
  ../source/settings_ini_3ds.cpp
  ../source/vfx_settings_3ds.cpp
  ../source/persistence_3ds.cpp
  ../source/portlog_3ds.cpp
  $<TARGET_OBJECTS:data_root_3ds_obj>
  ../../linux/platform/settings.cpp
  ../../../src/Game/Core/UserSettings.cpp)
target_compile_definitions(settings_presets_3ds_test PRIVATE PLATFORM_3DS)
target_compile_features(settings_presets_3ds_test PRIVATE cxx_std_17)
target_include_directories(settings_presets_3ds_test PRIVATE ../include ../../linux ../../linux/include ../../../src/Game ../../../src/Game/Core)
if(NOT APPLE)
  target_link_libraries(settings_presets_3ds_test PRIVATE m)
endif()
add_test(NAME settings_presets_3ds COMMAND settings_presets_3ds_test)

# Verify PS2 seabed far-clip boxes, visibility scaling, and sector-scan clamping
add_executable(ps2_dist_3ds_test
  ps2_dist_3ds.cpp
  ../source/ps2_dist_3ds.cpp
  ../source/settings_presets_3ds.cpp
  ../source/draw_distance_3ds.cpp
  ../source/vfx_settings_3ds.cpp
  $<TARGET_OBJECTS:data_root_3ds_obj>)
set_property(TARGET ps2_dist_3ds_test PROPERTY CXX_STANDARD 98)
target_include_directories(ps2_dist_3ds_test PRIVATE ../include)
if(NOT APPLE)
  target_link_libraries(ps2_dist_3ds_test PRIVATE m)
endif()
add_test(NAME ps2_dist_3ds COMMAND ps2_dist_3ds_test)

# Verify every setting page and option row is reachable from Options in kScreenOverrides
extract_lines(menu_reachability/screen_overrides ../source/frontend_3ds.cpp
              "struct PortScreenOverride {" "bool gScreensInitialized = false;")
add_executable(menu_reachability_3ds_test menu_reachability_3ds.cpp)
target_compile_features(menu_reachability_3ds_test PRIVATE cxx_std_17)
target_compile_definitions(menu_reachability_3ds_test PRIVATE PLATFORM_3DS "__int64=long long")
target_include_directories(menu_reachability_3ds_test PRIVATE ../include ../../../src/Game ${CMAKE_CURRENT_BINARY_DIR}/menu_reachability)
add_test(NAME menu_reachability_3ds COMMAND menu_reachability_3ds_test)

# Verify surviving skinned models exit cleanly when RenderWare closes after skin teardown
add_library(rw_skin_teardown_3ds OBJECT
  ../../../src/RenderWare/plugin/skin2/rpskin.c
  ../../../src/RenderWare/plugin/skin2/bsplit.c
  ../../../src/RenderWare/plugin/hanim/rphanim.c
  ../../../src/RenderWare/plugin/hanim/stdkey.c
  ../../../src/RenderWare/plugin/matfx/rpmatfx.c
  ../../../src/RenderWare/tool/anim/rtanim.c)
target_compile_definitions(rw_skin_teardown_3ds PRIVATE PLATFORM_LINUX PLATFORM_3DS NOASM)
target_compile_options(rw_skin_teardown_3ds PRIVATE -w -funsigned-char
  "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/../../linux/include/gtasa_linux_compat.h")
target_include_directories(rw_skin_teardown_3ds PRIVATE ../../linux/include ../include ../../../src
                           ../../../src/RenderWare/include ../../../src/RenderWare/world)
add_executable(skin_destroy_3ds_test skin_destroy_3ds.cpp
  $<TARGET_OBJECTS:rw_objects_3ds> $<TARGET_OBJECTS:rw_skin_teardown_3ds>)
target_compile_features(skin_destroy_3ds_test PRIVATE cxx_std_17)
target_compile_definitions(skin_destroy_3ds_test PRIVATE PLATFORM_LINUX PLATFORM_3DS NOASM)
target_compile_options(skin_destroy_3ds_test PRIVATE -Wno-ignored-attributes -funsigned-char
  "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/../../linux/include/gtasa_linux_compat.h")
target_include_directories(skin_destroy_3ds_test PRIVATE ../../linux/include ../include ../../../src
                           ../../../src/RenderWare ../../../src/RenderWare/include)
add_test(NAME skin_destroy_3ds COMMAND skin_destroy_3ds_test)

# Verify smoke-trail particle drawing leaves the game's RNG sequence untouched
extract_functions(Effects/fxSystem.cpp fx_render_rand/fx_system_add.inc
  "void FxSystem_c::AddParticle(RwV3d *pos,")
add_executable(fx_render_rand_3ds_test
  fx_render_rand_3ds.cpp
  ../../../src/Game/Effects/fxEmitter.cpp
  ../../../src/Game/Effects/fxList.cpp
  ../../../src/Game/Effects/fxPrim.cpp
  ../source/fx_fill_3ds.cpp
  ../../linux/platform/crt.c)
target_compile_features(fx_render_rand_3ds_test PRIVATE cxx_std_17)
target_compile_definitions(fx_render_rand_3ds_test PRIVATE PLATFORM_LINUX PLATFORM_3DS NOASM)
target_compile_options(fx_render_rand_3ds_test PRIVATE
  $<$<COMPILE_LANGUAGE:CXX>:-Wno-ignored-attributes>
  $<$<COMPILE_LANGUAGE:CXX>:-funsigned-char>
  "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/../../linux/include/gtasa_linux_compat.h>"
  "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/../../../src/Game/precompiled.h>")
target_include_directories(fx_render_rand_3ds_test PRIVATE ../../linux/include ../include ../../../src/Game ../../../src
                           ../../../src/RenderWare/include ${CMAKE_CURRENT_BINARY_DIR}/fx_render_rand)
if(NOT APPLE)
  target_link_libraries(fx_render_rand_3ds_test PRIVATE m)
endif()
add_test(NAME fx_render_rand_3ds COMMAND fx_render_rand_3ds_test)

# Verify out-of-range weapon types, shop lookups, and closed script menus stay bounded
extract_parts(Peds/Ped.cpp shop_weapon_guard/ped_weapons_source.inc
  "int32 CPed::GiveWeapon(eWeaponType weaponType, UInt32 ammoQuantity,"
  "// nVehicleType: 1 from the jet pack (CTaskSimpleJetPack), 0 from cars and the")
extract_functions(Control/shopping.cpp shop_weapon_guard/shopping_guard_source.inc
  "int32 CShopping::GetItemIndex(uint32 key)"
  "int32 GetStatFromChangingStatIndex(int32 index)"
  "void CShopping::RemoveLoadedPrices()"
  "int32 CShopping::FindItem(uint32 key)"
  "int32 CShopping::GetPrice(uint32 key)"
  "const char *CShopping::GetNameTag(uint32 key)"
  "int32 CShopping::GetExtraInfo(uint32 key, int32 index)"
  "void CShopping::RemoveLoadedShop()"
  "void CShopping::IncrementStat(int32 statIndex, int32 change)"
  "void CShopping::IncrementStat2(int32 stat, int32 change)"
  "void CShopping::UpdateStats(int32 index, bool bIncrement)"
  "bool CShopping::HasPlayerBought(uint32 key)"
  "void CShopping::SetPlayerHasBought(uint32 key)")
add_executable(shop_weapon_guard_3ds_test
  shop_weapon_guard_3ds.cpp
  ../source/portlog_3ds.cpp
  ../source/view_aspect_3ds.cpp
  ../../../src/Game/FrontEnd/MenuSystem.cpp
  ../../../src/Game/Weapons/WeaponInfo.cpp)
target_compile_features(shop_weapon_guard_3ds_test PRIVATE cxx_std_17)
target_compile_definitions(shop_weapon_guard_3ds_test PRIVATE PLATFORM_LINUX PLATFORM_3DS NOASM)
target_compile_options(shop_weapon_guard_3ds_test PRIVATE -Wno-ignored-attributes -funsigned-char
  "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/../../linux/include/gtasa_linux_compat.h"
  "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/../../../src/Game/precompiled.h")
target_include_directories(shop_weapon_guard_3ds_test PRIVATE
  ${CMAKE_CURRENT_BINARY_DIR}/shop_weapon_guard
  ../../linux/include ../include ../../../src/Game ../../../src ../../../src/RenderWare/include)
add_test(NAME shop_weapon_guard_3ds COMMAND shop_weapon_guard_3ds_test)

# Verify mission retry checkpoint header, CRC32 validation, atomic replacement, state machine, and prompt layout
add_executable(mission_retry_3ds_test
  mission_retry_3ds.cpp
  ../source/mission_retry_3ds.cpp
  ../source/persistence_3ds.cpp)
target_compile_features(mission_retry_3ds_test PRIVATE cxx_std_17)
target_include_directories(mission_retry_3ds_test PRIVATE ../include ../source ../../linux)
add_test(NAME mission_retry_3ds COMMAND mission_retry_3ds_test)

# Verify portable C++17 CGFX, LZ11, CWAV, CBMD, and SMDH banner binary builder
add_executable(banner_cgfx_3ds_test
  banner_cgfx_3ds.cpp
  ../source/banner_cgfx_3ds.cpp
  ../../../thirdparty/rg_etc1/rg_etc1.cpp)
target_compile_features(banner_cgfx_3ds_test PRIVATE cxx_std_17)
target_compile_options(banner_cgfx_3ds_test PRIVATE -fno-exceptions -fno-rtti -Wall -Wextra)
target_include_directories(banner_cgfx_3ds_test PRIVATE ../include ../../../thirdparty/rg_etc1)
if(NOT APPLE)
  target_link_libraries(banner_cgfx_3ds_test PRIVATE m)
endif()
add_test(NAME banner_cgfx_3ds COMMAND banner_cgfx_3ds_test)

# Verify standalone PC and PS2 banner asset, diorama, icon, and jingle extraction
add_executable(banner_assets_3ds_test
  banner_assets_3ds.cpp
  ../source/banner_assets_3ds.cpp)
set_property(TARGET banner_assets_3ds_test PROPERTY CXX_STANDARD 17)
target_compile_options(banner_assets_3ds_test PRIVATE -fno-exceptions -fno-rtti -Wall -Wextra)
target_include_directories(banner_assets_3ds_test PRIVATE ../include)
if(NOT APPLE)
  target_link_libraries(banner_assets_3ds_test PRIVATE m)
endif()
add_test(NAME banner_assets_3ds COMMAND banner_assets_3ds_test)

# Verify streaming CIA repacker, NCCH/ExeFS patching, version bump, and DIFF cert extraction
add_executable(banner_repack_3ds_test
  banner_repack_3ds.cpp
  ../source/banner_repack_3ds.cpp
  ../source/updater_core_3ds.cpp)
target_compile_features(banner_repack_3ds_test PRIVATE cxx_std_17)
target_compile_options(banner_repack_3ds_test PRIVATE -Wall -Wextra)
target_include_directories(banner_repack_3ds_test PRIVATE ../include ../source)
add_test(NAME banner_repack_3ds COMMAND banner_repack_3ds_test)

# Verify banner orchestrator, banner-state.ini persistence, and end-to-end CIA patching
add_executable(banner_builder_3ds_test
  banner_builder_3ds.cpp
  ../source/banner_builder_3ds.cpp
  ../source/banner_cgfx_3ds.cpp
  ../source/banner_assets_3ds.cpp
  ../source/banner_repack_3ds.cpp
  ../source/updater_core_3ds.cpp
  ../source/persistence_3ds.cpp
  ../../../thirdparty/rg_etc1/rg_etc1.cpp)
target_compile_features(banner_builder_3ds_test PRIVATE cxx_std_17)
target_compile_options(banner_builder_3ds_test PRIVATE -fno-exceptions -fno-rtti -Wall -Wextra)
target_include_directories(banner_builder_3ds_test PRIVATE ../include ../source ../../linux ../../../thirdparty/rg_etc1)
if(NOT APPLE)
  target_link_libraries(banner_builder_3ds_test PRIVATE m)
endif()
add_test(NAME banner_builder_3ds COMMAND banner_builder_3ds_test)

# Verify Old 3DS Circle Pad Pro CRC-8, calibration, packet decoding, and ring extraction
add_executable(cpp_3ds_test cpp_3ds.cpp ../source/cpp_3ds.cpp)
set_property(TARGET cpp_3ds_test PROPERTY CXX_STANDARD 98)
target_compile_options(cpp_3ds_test PRIVATE -Wall -Wextra)
target_include_directories(cpp_3ds_test PRIVATE ../include ../source)
if(NOT APPLE)
  target_link_libraries(cpp_3ds_test PRIVATE m)
endif()
add_test(NAME cpp_3ds COMMAND cpp_3ds_test)

# Verify PS2 SPU-ADPCM SFX/stream decoding and PS2AUDIO.DAT table loading
add_executable(ps2_adpcm_3ds_test
  ps2_adpcm_3ds.cpp
  ../../../src/Game/Audio/AEPS2Adpcm.cpp
  ../../../src/Game/Audio/AEPS2AdpcmDecoder.cpp
  ../../../src/Game/Audio/AEStreamingDecoder.cpp)
target_compile_features(ps2_adpcm_3ds_test PRIVATE cxx_std_17)
target_compile_definitions(ps2_adpcm_3ds_test PRIVATE PLATFORM_3DS PLATFORM_LINUX NOASM)
target_compile_options(ps2_adpcm_3ds_test PRIVATE -Wno-ignored-attributes)
target_include_directories(ps2_adpcm_3ds_test PRIVATE ../../linux/include ../../../src/Game ../../../src/Game/Audio)
add_test(NAME ps2_adpcm_3ds COMMAND ps2_adpcm_3ds_test)
