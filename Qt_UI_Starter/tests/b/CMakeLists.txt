add_executable(fg_tests_b test_repository.cpp)
target_link_libraries(fg_tests_b PRIVATE fg_ui Qt6::Test)
add_test(NAME b_repository COMMAND fg_tests_b -platform offscreen)
add_executable(fg_tests_b_regression test_focus_regression.cpp)
target_link_libraries(fg_tests_b_regression PRIVATE fg_ui Qt6::Test)
add_test(NAME b_focus_regression COMMAND fg_tests_b_regression -platform offscreen)
# Explicit long-running Live acceptance; intentionally not part of routine CTest.
add_executable(fg_b_live_acceptance live_acceptance.cpp)
target_link_libraries(fg_b_live_acceptance PRIVATE fg_ui Qt6::Test)
