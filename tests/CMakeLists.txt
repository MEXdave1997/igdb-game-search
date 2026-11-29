add_executable(test_platform test_platform.c)
target_link_libraries(test_platform PRIVATE platform)
target_compile_options(test_platform PRIVATE ${GS_WARNINGS})
add_test(NAME platform COMMAND test_platform)
