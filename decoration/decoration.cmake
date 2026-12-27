# Light elements and sabers as far as they do not need the game, shared by the headset and PC builds.
# Needs AUTOCHART_ROOT and autochart_core.

file(GLOB decorationSources ${AUTOCHART_ROOT}/decoration/src/*.cpp)
file(GLOB decorationAssets ${AUTOCHART_ROOT}/decoration/assets/*)
add_library(autochart_decoration STATIC ${decorationSources})
set_source_files_properties(
    ${AUTOCHART_ROOT}/decoration/src/element_shapes.cpp ${AUTOCHART_ROOT}/decoration/src/saber_shelf.cpp
    PROPERTIES OBJECT_DEPENDS "${decorationAssets}")
target_include_directories(autochart_decoration PUBLIC ${AUTOCHART_ROOT}/decoration/include)
target_link_libraries(autochart_decoration PUBLIC autochart_core)
target_compile_options(autochart_decoration PRIVATE -O3 -Wall -Wextra -Wno-missing-field-initializers)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    # Files are compiled in with #embed.
    target_compile_options(autochart_decoration PRIVATE -Wno-c23-extensions)
endif()
set_target_properties(autochart_decoration PROPERTIES POSITION_INDEPENDENT_CODE ON)
