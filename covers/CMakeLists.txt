find_package(CURL REQUIRED)

add_library(covers STATIC covers.c)
target_link_libraries(covers PUBLIC platform raylib CURL::libcurl)
target_include_directories(covers PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(covers PRIVATE ${GS_WARNINGS})
