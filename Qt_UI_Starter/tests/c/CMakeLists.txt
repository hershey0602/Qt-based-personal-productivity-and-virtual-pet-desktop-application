# Add role-owned test targets here; reuse fg_ui and Qt6::Test.
# C（宠物/金币）测试：奖励幂等、原子喂食、50/150 等级门槛、宠物页渲染与满级隐藏。
add_library(fg_c_test_support STATIC
    "${CMAKE_CURRENT_LIST_DIR}/support/FakeRepository.cpp"
)
target_include_directories(fg_c_test_support PUBLIC "${CMAKE_CURRENT_LIST_DIR}")
target_link_libraries(fg_c_test_support PUBLIC fg_ui)

# 注意：QTEST_GUILESS_MAIN 的用例不认识 -platform 参数，会把帮助打出来直接失败；
# 平台统一由 QT_QPA_PLATFORM 环境变量控制，命令行参数只给需要 QApplication 的用例。
set(FG_C_GUI_TESTS petpage)

foreach(name reward pet petpage)
    add_executable(tst_c_${name} "${CMAKE_CURRENT_LIST_DIR}/tst_${name}.cpp")
    target_link_libraries(tst_c_${name} PRIVATE fg_ui fg_c_test_support Qt6::Test)
    # 多配置生成器下 fg_ui.dll 与本测试不在同一目录，Windows 会找不到 DLL。
    add_custom_command(TARGET tst_c_${name} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:fg_ui> $<TARGET_FILE_DIR:tst_c_${name}>
    )
    if(name IN_LIST FG_C_GUI_TESTS)
        add_test(NAME c_${name} COMMAND tst_c_${name} -platform offscreen)
    else()
        add_test(NAME c_${name} COMMAND tst_c_${name})
    endif()
    set_tests_properties(c_${name} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        TIMEOUT 120
    )
endforeach()

# 视觉证据工具（非测试）：用替身驱动宠物页，导出 Lv1/Lv2/满级三种状态截图。
add_executable(fg_c_petshot "${CMAKE_CURRENT_LIST_DIR}/tools/petshot.cpp")
target_link_libraries(fg_c_petshot PRIVATE fg_ui fg_c_test_support)
add_custom_command(TARGET fg_c_petshot POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:fg_ui> $<TARGET_FILE_DIR:fg_c_petshot>
)
