add_library(worker STATIC worker.c)
target_link_libraries(worker PUBLIC app igdb)
target_include_directories(worker PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(worker PRIVATE ${GS_WARNINGS})
