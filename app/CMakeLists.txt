add_library(app STATIC
    app_model.c
    app_state.c)
target_include_directories(app PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(app PUBLIC platform)
target_compile_options(app PRIVATE ${GS_WARNINGS})

# The executable lives in app/ but is a separate target, so `app` the
# library does NOT contain main(). That keeps tests/ able to provide
# their own main, and keeps worker/ui out of the app library's link.
add_executable(game-search main.c)
target_link_libraries(game-search PRIVATE worker ui)
target_compile_options(game-search PRIVATE ${GS_WARNINGS})
