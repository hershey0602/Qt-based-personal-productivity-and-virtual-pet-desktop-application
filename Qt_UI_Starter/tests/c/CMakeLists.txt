# C（宠物/金币）测试：奖励幂等、原子喂食、50/150 等级门槛、满级继续喂食、
# 宠物页渲染，以及真实 SQLite 与主窗口端到端。
add_library(fg_c_test_support STATIC
    "${CMAKE_CURRENT_LIST_DIR}/support/FakeRepository.cpp"
)
target_include_directories(fg_c_test_support PUBLIC "${CMAKE_CURRENT_LIST_DIR}")
target_link_libraries(fg_c_test_support PUBLIC fg_ui)

# reward/pet 用 QTEST_GUILESS_MAIN，不认识 -platform 参数；平台统一交给环境变量。
# petpage/live/e2e 需要 QApplication，才给 -platform offscreen。
# 每项：<测试名>|<源文件>|<是否需要 QApplication>
set(FG_C_TARGETS
    "reward|tst_reward.cpp|0"
    "pet|tst_pet.cpp|0"
    "petpage|tst_petpage.cpp|1"
    "live|tst_c_live.cpp|0"
    "e2e|tst_c_e2e.cpp|1"
)

foreach(entry IN LISTS FG_C_TARGETS)
    string(REPLACE "|" ";" parts "${entry}")
    list(GET parts 0 name)
    list(GET parts 1 source)
    list(GET parts 2 gui)
    set(target "tst_c_${name}")
    add_executable(${target} "${CMAKE_CURRENT_LIST_DIR}/${source}")
    target_link_libraries(${target} PRIVATE fg_ui fg_c_test_support Qt6::Test)
    if(gui)
        add_test(NAME c_${name} COMMAND ${target} -platform offscreen)
    else()
        add_test(NAME c_${name} COMMAND ${target})
    endif()
    set_tests_properties(c_${name} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        TIMEOUT 180
    )
endforeach()

# 视觉证据工具（非测试）：导出不同窗口尺寸下的宠物页截图。
add_executable(fg_c_petshot "${CMAKE_CURRENT_LIST_DIR}/tools/petshot.cpp")
target_link_libraries(fg_c_petshot PRIVATE fg_ui fg_c_test_support)
