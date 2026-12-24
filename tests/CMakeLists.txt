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

find_package(Threads REQUIRED)
target_link_libraries(autochart_core PUBLIC ${ortDir}/lib/libonnxruntime.so Threads::Threads)

find_package(CURL REQUIRED)
add_executable(autochart_tests test_main.cpp core_tests.cpp dragons_show_tests.cpp extras_tests.cpp import_tests.cpp light_show_tests.cpp online_songs_tests.cpp
    pipeline_tests.cpp ${AUTOCHART_ROOT}/tools/inspection.cpp)
target_link_libraries(autochart_tests PRIVATE autochart_core)
target_include_directories(autochart_tests PRIVATE ${AUTOCHART_ROOT}/tools)

add_executable(autochart_cli ${AUTOCHART_ROOT}/tools/cli.cpp ${AUTOCHART_ROOT}/tools/inspection.cpp)
target_link_libraries(autochart_cli PRIVATE autochart_core CURL::libcurl)
