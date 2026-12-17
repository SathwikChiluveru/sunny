cmake_minimum_required(VERSION 3.21)
project(Sunny VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# melonDS core only (no Qt frontend), software renderer + JIT
set(BUILD_QT_SDL OFF CACHE BOOL "" FORCE)
set(ENABLE_OGLRENDERER OFF CACHE BOOL "" FORCE)
set(ENABLE_GDBSTUB OFF CACHE BOOL "" FORCE)
set(ENABLE_JIT ON CACHE BOOL "" FORCE)
add_subdirectory(external/melonDS EXCLUDE_FROM_ALL)

find_package(Qt6 REQUIRED COMPONENTS Widgets Concurrent Test)
find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
pkg_check_modules(LibArchive REQUIRED IMPORTED_TARGET libarchive)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# Library with everything except main.cpp, so tests and tools can link it.
file(GLOB_RECURSE SUNNY_SOURCES CONFIGURE_DEPENDS
    src/*.cpp src/*.h)
list(FILTER SUNNY_SOURCES EXCLUDE REGEX ".*/src/main\\.cpp$")
add_library(sunny_lib STATIC ${SUNNY_SOURCES} resources/resources.qrc)
target_include_directories(sunny_lib PUBLIC src)
target_link_libraries(sunny_lib PUBLIC core Qt6::Widgets Qt6::Concurrent
    PkgConfig::SDL2 PkgConfig::LibArchive)
target_compile_definitions(sunny_lib PUBLIC SDL_MAIN_HANDLED)
# melonDS core calls melonDS::Platform::* which sunny_lib implements (core/Platform.cpp).
# Declare the cycle so CMake repeats both static libs on the link line.
target_link_libraries(core INTERFACE sunny_lib)
set_property(TARGET sunny_lib APPEND PROPERTY LINK_INTERFACE_MULTIPLICITY 3)

add_executable(Sunny WIN32 src/main.cpp resources/sunny.rc)
target_link_libraries(Sunny PRIVATE sunny_lib)

add_executable(sunny-headless tools/headless.cpp)
target_link_libraries(sunny-headless PRIVATE sunny_lib)

enable_testing()
file(GLOB SUNNY_TESTS CONFIGURE_DEPENDS tests/tst_*.cpp)
foreach(t ${SUNNY_TESTS})
    get_filename_component(name ${t} NAME_WE)
    add_executable(${name} ${t})
    target_link_libraries(${name} PRIVATE sunny_lib Qt6::Test)
    add_test(NAME ${name} COMMAND ${name})
endforeach()
