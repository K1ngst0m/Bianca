cmake_minimum_required(VERSION 3.20)
project(dq5 LANGUAGES C CXX)

include(FetchContent)
set(CHDR_WANT_TESTS OFF CACHE BOOL "")
set(WITH_SYSTEM_ZSTD ON CACHE BOOL "")
set(WITH_SYSTEM_ZLIB ON CACHE BOOL "")
FetchContent_Declare(libchdr
    GIT_REPOSITORY https://github.com/rtissera/libchdr.git
    GIT_TAG 72db197125ab29f1ef3bec4066884ec0e10851c8)
FetchContent_MakeAvailable(libchdr)
find_package(PkgConfig REQUIRED)
pkg_check_modules(MEDIA REQUIRED IMPORTED_TARGET libavutil)
add_executable(native-bind tools/native_bind.cpp)
target_compile_features(native-bind PRIVATE cxx_std_20)
configure_file(tools/options.inc options.inc COPYONLY)
configure_file(tools/editions.inc editions.inc COPYONLY)
add_executable(disc-probe src/main.cpp src/disc.cpp)
add_dependencies(disc-probe native-bind)
target_compile_features(disc-probe PRIVATE cxx_std_20)
target_compile_options(disc-probe PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(disc-probe PRIVATE chdr-static PkgConfig::MEDIA)
configure_file(tools/dq5.py.in dq5 @ONLY)
configure_file(tools/sources.py sources.py COPYONLY)
configure_file(tools/mods.py mods.py COPYONLY)

# Optional read-only developer tool. No player or game compilation needed.
add_executable(scene-query EXCLUDE_FROM_ALL tools/scene_query.cpp src/disc.cpp)
target_compile_features(scene-query PRIVATE cxx_std_20)
target_compile_options(scene-query PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(scene-query PRIVATE chdr-static PkgConfig::MEDIA)

# Local translation regression check after preparing a native player.
add_executable(translation-check EXCLUDE_FROM_ALL qa/translation_coverage.cpp src/disc.cpp)
target_compile_features(translation-check PRIVATE cxx_std_20)
target_compile_definitions(translation-check PRIVATE BIANCA_DISC_AUDIT)
target_include_directories(translation-check PRIVATE . .local/run/native/runtime/include)
target_link_libraries(translation-check PRIVATE chdr-static PkgConfig::MEDIA)
