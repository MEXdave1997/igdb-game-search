include(FetchContent)

# ---- igdb-c (git submodule) -----------------------------------------
#
# The submodule is expected at external/igdb-c. add_subdirectory runs the
# library's own CMakeLists.txt, which builds the `igdb` target and
# transitively pulls in libcurl + vendored cJSON.
#
# If the submodule has not been initialized, fail with a helpful
# message rather than a cryptic "add_subdirectory: directory does not
# exist".

set(IGDB_C_DIR ${CMAKE_CURRENT_SOURCE_DIR}/external/igdb-c)
if(NOT EXISTS ${IGDB_C_DIR}/CMakeLists.txt)
    message(FATAL_ERROR
        "igdb-c submodule not found at ${IGDB_C_DIR}.\n"
        "Run: git submodule update --init --recursive")
endif()

# Don't build the submodule's tests as part of the app. The variable
# name must match what igdb-c's CMakeLists.txt uses; check the top of
# that file. If it doesn't offer one, add:
#   option(IGDB_BUILD_TESTS "" ${PROJECT_IS_TOP_LEVEL})
# around its add_subdirectory(tests) call, then this set() takes effect.
set(IGDB_BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(${IGDB_C_DIR} ${CMAKE_BINARY_DIR}/external/igdb-c)

# ---- macOS libcurl guard --------------------------------------------
#
# igdb-c's README warns that Homebrew libcurl on macOS can produce DNS
# failures the system resolver handles correctly. Prefer the system
# libcurl unless the user explicitly overrides CURL_ROOT.

if(APPLE AND NOT DEFINED CURL_ROOT)
    set(CURL_ROOT /usr CACHE PATH "Prefer system libcurl on macOS")
    list(APPEND CMAKE_IGNORE_PATH /opt/homebrew /usr/local)
endif()

# ---- raylib (FetchContent) ------------------------------------------
#
# FetchContent so contributors don't need a separate raylib checkout.
# Pin the tag; bump deliberately.

set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_GAMES    OFF CACHE BOOL "" FORCE)
set(CUSTOMIZE_BUILD OFF CACHE BOOL "" FORCE)

FetchContent_Declare(raylib
    GIT_REPOSITORY https://github.com/raysan5/raylib
    GIT_TAG        5.5
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(raylib)
