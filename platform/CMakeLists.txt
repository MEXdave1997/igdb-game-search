add_library(platform STATIC
    platform_threads.c
    platform_env.c)
target_include_directories(platform PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(platform PUBLIC c_std_11)

if(NOT WIN32)
    find_package(Threads REQUIRED)
    target_link_libraries(platform PUBLIC Threads::Threads)
endif()

set_target_properties(platform PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
