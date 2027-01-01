cmake_minimum_required(VERSION 3.21)

project(PhotoLife
    VERSION 0.2.12
    DESCRIPTION "Catalogue nature photos against a taxonomic tree"
    HOMEPAGE_URL "https://photolife-nature.web.app"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# So editors (VSCode's C/C++ extension, clangd, ...) can resolve Qt's
# generated moc/uic headers and include paths instead of guessing.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

list(APPEND CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

option(PHOTOLIFE_BUILD_TESTS "Build the PhotoLife test suite" ON)

# A preview build (e.g. of a redesign on a branch), to run beside the real
# one: its own applications-menu entry and window title, but the same
# settings and catalogues.
option(PHOTOLIFE_PREVIEW "Build as a side-by-side preview: its own menu entry and title" OFF)
if(PHOTOLIFE_PREVIEW)
    set(PHOTOLIFE_DESKTOP_ID "photolife-ui-preview")
    set(PHOTOLIFE_DISPLAY_NAME "PhotoLife (UI Preview)")
else()
    set(PHOTOLIFE_DESKTOP_ID "photolife")
    set(PHOTOLIFE_DISPLAY_NAME "PhotoLife")
endif()

include(PhotoLifeVersion)

# Qt 6.4 is the floor: the Linux dev box ships 6.4, Windows CI uses 6.5+.
# Keep to APIs available in 6.4.
find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets Sql Network Concurrent)
qt_standard_project_setup()

add_subdirectory(src)

if(PHOTOLIFE_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

include(cmake/Packaging.cmake)
