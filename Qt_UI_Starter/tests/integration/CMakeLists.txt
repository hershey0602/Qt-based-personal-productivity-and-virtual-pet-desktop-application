add_executable(fg_tests_statistics test_statistics_review.cpp)
target_link_libraries(fg_tests_statistics PRIVATE fg_ui Qt6::Test)
add_test(NAME statistics_review COMMAND fg_tests_statistics -platform offscreen)
