cmake_minimum_required(VERSION 3.21)
project(autochart_host C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

set(AUTOCHART_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)
set(ortDir ${AUTOCHART_ROOT}/.tools/third_party/ort-linux)
set(ORT_INCLUDE_DIR ${ortDir}/include)
include(${AUTOCHART_ROOT}/core/cmake/autochart_core.cmake)
include(${AUTOCHART_ROOT}/decoration/decoration.cmake)

find_package(Threads REQUIRED)
target_link_libraries(autochart_core PUBLIC ${ortDir}/lib/libonnxruntime.so Threads::Threads)

add_executable(autochart_tests test_main.cpp accessibility_tests.cpp account_tests.cpp playlist_tests.cpp friends_tests.cpp ghost_playback_tests.cpp play_tests.cpp community_tests.cpp challenge_tests.cpp level_song_tests.cpp level_sync_tests.cpp core_tests.cpp decoration_tests.cpp dragons_show_tests.cpp extras_tests.cpp import_tests.cpp light_elements_tests.cpp
    light_show_tests.cpp pipeline_tests.cpp show_cases_tests.cpp update_tests.cpp workout_tests.cpp plain_http_tests.cpp ${AUTOCHART_ROOT}/core/localhost/plain_http.cpp ${AUTOCHART_ROOT}/tools/inspection.cpp)
target_link_libraries(autochart_tests PRIVATE autochart_core autochart_decoration)
target_include_directories(autochart_tests PRIVATE ${AUTOCHART_ROOT}/tools)

add_executable(autochart_cli ${AUTOCHART_ROOT}/tools/cli.cpp ${AUTOCHART_ROOT}/tools/inspection.cpp
    ${AUTOCHART_ROOT}/tools/sync_command.cpp)
target_link_libraries(autochart_cli PRIVATE autochart_core)
