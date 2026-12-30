cmake_minimum_required(VERSION 3.21)
project(autochart_pc C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
# Everything but ONNX Runtime goes into the library, so that it needs no files of the compiler.
add_link_options(-static)
# Paths in messages start at the project, whoever builds it.
get_filename_component(AUTOCHART_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../.. ABSOLUTE)
add_compile_options("-ffile-prefix-map=${AUTOCHART_ROOT}/=")
add_compile_definitions(WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE _WIN32_WINNT=0x0A00)

file(GLOB ortDir ${AUTOCHART_PC_TOOLCHAIN}/onnxruntime/onnxruntime-win-x64-*)
set(ORT_INCLUDE_DIR ${ortDir}/include)

set(zlibDir ${AUTOCHART_PC_TOOLCHAIN}/zlib)
file(GLOB zlibSources ${zlibDir}/*.c)
add_library(z STATIC ${zlibSources})
target_include_directories(z SYSTEM PUBLIC ${zlibDir})
target_compile_options(z PRIVATE -w -O3)

include(${AUTOCHART_ROOT}/core/cmake/autochart_core.cmake)
include(${AUTOCHART_ROOT}/decoration/decoration.cmake)

set(ortImportLibrary ${CMAKE_BINARY_DIR}/libautochart-onnxruntime.a)
add_custom_command(
    OUTPUT ${ortImportLibrary}
    COMMAND ${AUTOCHART_PC_TOOLCHAIN}/llvm-mingw/bin/llvm-dlltool -m i386:x86-64
            -d ${CMAKE_CURRENT_SOURCE_DIR}/autochart-onnxruntime.def -l ${ortImportLibrary}
    DEPENDS autochart-onnxruntime.def)
add_custom_target(ort_import_library DEPENDS ${ortImportLibrary})
add_dependencies(autochart_core ort_import_library)
target_link_libraries(autochart_core PUBLIC ${ortImportLibrary})
configure_file(${ortDir}/lib/onnxruntime.dll ${CMAKE_BINARY_DIR}/autochart-onnxruntime.dll COPYONLY)

file(READ ${AUTOCHART_ROOT}/pc/version.txt modVersion)
string(STRIP "${modVersion}" modVersion)
include(${AUTOCHART_ROOT}/core/cmake/mod_facts.cmake)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${AUTOCHART_ROOT}/pc/plugin/manifest.json)
file(READ ${AUTOCHART_ROOT}/pc/plugin/manifest.json modManifest)
string(JSON modGameVersion GET "${modManifest}" gameVersion)
pc_requirements("${modManifest}" modRequirements)

add_library(autochart_pc_parts STATIC
    src/account_jobs.cpp src/answers.cpp src/c_helpers.cpp src/challenge_jobs.cpp src/community_jobs.cpp src/covers.cpp
    src/dr_libs.c src/embedded_picture.cpp src/friend_jobs.cpp src/job.cpp src/level_choices.cpp src/level_content.cpp
    src/level_generation.cpp src/level_publishing.cpp src/play_keeping.cpp src/playlist_downloads.cpp
    src/playlist_jobs.cpp src/race_jobs.cpp src/saber_jobs.cpp src/show_player.cpp src/song_decoder.cpp src/song_queue.cpp
    src/update_jobs.cpp src/windows_decoder.cpp src/windows_http_client.cpp src/work.cpp)
target_compile_definitions(autochart_pc_parts PRIVATE
    MOD_VERSION="${modVersion}" MOD_GAME_VERSION="${modGameVersion}" MOD_REQUIREMENTS="${modRequirements}")
target_include_directories(autochart_pc_parts PUBLIC include src)
target_include_directories(autochart_pc_parts SYSTEM PRIVATE ${AUTOCHART_PC_TOOLCHAIN}/dr_libs)
target_compile_options(autochart_pc_parts PRIVATE -Wall -Wextra -Wno-missing-designated-field-initializers)
set_source_files_properties(src/dr_libs.c PROPERTIES COMPILE_OPTIONS "-w;-O3")
target_link_libraries(autochart_pc_parts PUBLIC
    autochart_core autochart_decoration mfplat mfreadwrite mfuuid windowscodecs ole32 uuid wininet)

add_library(autochart SHARED
    src/c_accessible.cpp src/c_ghost.cpp src/c_interface.cpp src/c_picture.cpp src/c_run.cpp src/c_saber.cpp src/c_show.cpp)
set_target_properties(autochart PROPERTIES PREFIX "" OUTPUT_NAME autochart-engine)
target_compile_definitions(autochart PRIVATE AUTOCHART_PC_BUILD VERSION="${modVersion}")
target_compile_options(autochart PRIVATE -Wall -Wextra -Wno-missing-designated-field-initializers)
target_link_libraries(autochart PRIVATE autochart_pc_parts gdi32)
target_link_options(autochart PRIVATE -Wl,-s)

add_executable(run_job tests/run_job.cpp)
target_include_directories(run_job SYSTEM PRIVATE ${AUTOCHART_ROOT}/.tools/third_party/json)
target_include_directories(run_job PRIVATE include)
target_link_libraries(run_job PRIVATE autochart)

add_executable(mono_host tests/mono_host.cpp)

add_executable(autochart_pc_tests ${AUTOCHART_ROOT}/tests/test_main.cpp tests/feature_tests.cpp
    tests/interface_tests.cpp tests/picture_tests.cpp tests/saber_tests.cpp tests/show_tests.cpp tests/site_tests.cpp)
target_include_directories(autochart_pc_tests PRIVATE ${AUTOCHART_ROOT}/tests)
target_link_libraries(autochart_pc_tests PRIVATE autochart autochart_pc_parts)
