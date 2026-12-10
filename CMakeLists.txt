cmake_minimum_required(VERSION 3.20)
project(folio CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()
add_compile_options(-Wall -Wextra)

find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)

# Everything that does not need a window, so the tests can use it too.
add_library(folio_core STATIC
  src/canvas.cpp
  src/editor.cpp
  src/face.cpp
  src/font.cpp
  src/raster.cpp)
target_include_directories(folio_core PUBLIC src)

add_executable(folio src/main.cpp)
target_link_libraries(folio PRIVATE folio_core PkgConfig::SDL2)
target_compile_definitions(folio PRIVATE FOLIO_SOURCE_DIR="${CMAKE_SOURCE_DIR}")

enable_testing()
add_executable(folio_tests tests/tests.cpp)
target_link_libraries(folio_tests PRIVATE folio_core)
target_compile_definitions(folio_tests PRIVATE FOLIO_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME folio_tests COMMAND folio_tests)
