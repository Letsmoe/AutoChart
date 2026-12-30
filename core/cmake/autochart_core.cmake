# Static libraries shared by the headset and PC builds: libogg, libvorbis and the plain C++ core.
# Needs AUTOCHART_ROOT and ORT_INCLUDE_DIR.

set(thirdPartyDir ${AUTOCHART_ROOT}/.tools/third_party)
if(NOT EXISTS ${thirdPartyDir}/libvorbis)
    message(FATAL_ERROR "Third-party sources are missing. Run scripts/fetch-deps.sh first.")
endif()

set(generatedDir ${CMAKE_BINARY_DIR}/generated)
set(INCLUDE_INTTYPES_H 1)
set(INCLUDE_STDINT_H 1)
set(INCLUDE_SYS_TYPES_H 1)
set(SIZE16 int16_t)
set(USIZE16 uint16_t)
set(SIZE32 int32_t)
set(USIZE32 uint32_t)
set(SIZE64 int64_t)
set(USIZE64 uint64_t)
configure_file(${thirdPartyDir}/libogg/include/ogg/config_types.h.in ${generatedDir}/ogg/config_types.h @ONLY)

set(vorbisSources
    analysis bitrate block codebook envelope floor0 floor1 info lookup lpc lsp mapping0 mdct psy
    registry res0 sharedbook smallft synthesis vorbisenc vorbisfile window)
list(TRANSFORM vorbisSources PREPEND ${thirdPartyDir}/libvorbis/lib/)
list(TRANSFORM vorbisSources APPEND .c)

add_library(autochart_vorbis STATIC
    ${thirdPartyDir}/libogg/src/bitwise.c
    ${thirdPartyDir}/libogg/src/framing.c
    ${vorbisSources})
target_include_directories(autochart_vorbis SYSTEM PUBLIC
    ${generatedDir}
    ${thirdPartyDir}/libogg/include
    ${thirdPartyDir}/libvorbis/include)
target_include_directories(autochart_vorbis PRIVATE ${thirdPartyDir}/libvorbis/lib)
target_compile_options(autochart_vorbis PRIVATE -w -O3)
set_target_properties(autochart_vorbis PROPERTIES POSITION_INDEPENDENT_CODE ON)

# Checks the signatures of the mod's updates.
add_library(autochart_monocypher STATIC
    ${thirdPartyDir}/monocypher/src/monocypher.c
    ${thirdPartyDir}/monocypher/src/optional/monocypher-ed25519.c)
target_include_directories(autochart_monocypher SYSTEM PUBLIC
    ${thirdPartyDir}/monocypher/src
    ${thirdPartyDir}/monocypher/src/optional)
target_compile_options(autochart_monocypher PRIVATE -w -O3)
set_target_properties(autochart_monocypher PROPERTIES POSITION_INDEPENDENT_CODE ON)

file(GLOB_RECURSE coreSources ${AUTOCHART_ROOT}/core/src/*.cpp)
add_library(autochart_core STATIC ${coreSources})
target_include_directories(autochart_core PUBLIC ${AUTOCHART_ROOT}/core/include ${AUTOCHART_ROOT}/core/src)
target_include_directories(autochart_core SYSTEM PUBLIC ${ORT_INCLUDE_DIR} ${thirdPartyDir}/json)
# zlib is part of Android and of every Linux.
target_link_libraries(autochart_core PUBLIC autochart_vorbis autochart_monocypher z)
target_compile_features(autochart_core PUBLIC cxx_std_20)
target_compile_options(autochart_core PRIVATE -O3 -Wall -Wextra -Wno-missing-field-initializers)
set_target_properties(autochart_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

# Empty for the public site.
set(AUTOCHART_SITE_ADDRESS "" CACHE STRING "The address of the site that the mod talks to")
if(AUTOCHART_SITE_ADDRESS)
    target_compile_definitions(autochart_core PUBLIC AUTOCHART_SITE_ADDRESS="${AUTOCHART_SITE_ADDRESS}")
endif()
# Only a site on the player's own computer is talked to without encryption.
if(AUTOCHART_SITE_ADDRESS MATCHES "^http://localhost:[0-9]+$")
    # The PC version's client talks to it by itself.
    if(NOT WIN32)
        target_sources(autochart_core PRIVATE ${AUTOCHART_ROOT}/core/localhost/plain_http.cpp)
    endif()
    target_compile_definitions(autochart_core PUBLIC AUTOCHART_LOCAL_SITE)
endif()
