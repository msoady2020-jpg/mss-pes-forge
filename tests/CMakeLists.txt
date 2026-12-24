add_executable(mss_tests test_main.cpp)
target_link_libraries(mss_tests PRIVATE mss_core)
add_test(NAME mss_core_tests COMMAND mss_tests)
