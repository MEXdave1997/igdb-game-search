add_library(ui STATIC ui.c)
target_link_libraries(ui PUBLIC app covers raylib)
target_include_directories(ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(ui PRIVATE ${GS_WARNINGS})
