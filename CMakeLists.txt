cmake_minimum_required(VERSION 3.20)

project(game-search
    VERSION 0.1.0
    DESCRIPTION "Desktop game search built on igdb-c"
    LANGUAGES C)

# ---- Global settings -------------------------------------------------

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# Put binaries and libs in a predictable place so contributors can find
# them without hunting through per-config subdirs on multi-config
# generators (MSVC, Xcode).
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

# ---- Warnings & Sanitizers -------------------------------------------

# Warnings — applied to our code only, not to vendored deps.
if(MSVC)
    set(GS_WARNINGS /W4 /permissive-)
else()
    set(GS_WARNINGS
        -Wall -Wextra -Wpedantic
        -Wshadow -Wconversion -Wsign-conversion)
endif()

# Optional AddressSanitizer (disabled by default for release builds)
option(USE_SANITIZERS "Enable AddressSanitizer" OFF)
if (USE_SANITIZERS)
    if(MSVC)
        message(WARNING
        "Sanitizers are not configured for MSVC in this CMake file.")
    else()
        add_compile_options(-fsanitize=address -fno-omit-frame-pointer)
        add_link_options(-fsanitize=address)
    endif()
endif()

# ---- Dependencies ----------------------------------------------------

include(cmake/Dependencies.cmake)

# ---- Our modules -----------------------------------------------------
#
# Each module is its own static library so the linker enforces the
# dependency graph (see README). Order below is the build order.

add_subdirectory(platform)
add_subdirectory(app)
add_subdirectory(covers)
add_subdirectory(worker)
add_subdirectory(ui)

# ---- Application entry point ----------------------------------------

target_link_libraries(game-search PRIVATE worker ui)
target_compile_options(game-search PRIVATE ${GS_WARNINGS})

# ---- Tests -----------------------------------------------------------

option(GS_BUILD_TESTS "Build the test suite" ON)
if(GS_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
