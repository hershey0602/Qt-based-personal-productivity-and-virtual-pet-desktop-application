# D 音量与设置页补修验收

基线：远程刷新后 `origin/main` = `185f8b8736e633d2d450ec963bcf645bbbe7a717`。Kit：Windows 11、Qt 6.11.2 MinGW 64、GCC 13.1.0、Ninja。`S:` 是包含仓库的目录映射，避开 Qt 工具对中文构建路径的处理问题。测试使用临时目录，不包含个人数据。

| 命令 | 退出码 | 结果及证据 |
|---|---:|---|
| `cmake -S S:/repo/Qt_UI_Starter -B S:/build-d-volume-ascii -G Ninja -DCMAKE_PREFIX_PATH=C:/Qt/6.11.2/mingw_64 -DBUILD_TESTING=ON` | 0 | `d-volume-configure.txt` |
| `cmake --build S:/build-d-volume-ascii -j 4` | 0 | 完整工程构建；`d-volume-build.txt` |
| `ctest --test-dir S:/build-d-volume-ascii --output-on-failure` | 0 | 4/4 CTest 测试通过；`d-volume-ctest.txt` |
| `fg_tests_d.exe -o S:/d-volume-test.txt,txt` | 0 | 7 个业务测试通过；QtTest 汇总 9 passed 包含初始化与清理各 1；`d-volume-ui-test.txt` |
| `cmake -S S:/repo/Qt_UI_Starter/tests/d/verify -B S:/build-d-volume-verify -G Ninja -DCMAKE_PREFIX_PATH=C:/Qt/6.11.2/mingw_64`，`cmake --build S:/build-d-volume-verify -j 4` | 0 / 0 | 独立服务验证工程配置与构建 |
| `d_service_verify.exe -o S:/d-volume-independent.txt,txt` | 0 | 16 个业务数据行通过，1 个 MP3 用例跳过（未指定样本）；QtTest 汇总 18 passed 包含初始化与清理各 1，1 skipped；`d-volume-independent.txt` |

`volumeInputsPersistAndSurviveRefresh` 使用 Live 装配、真实音乐服务和临时 INI，检查键盘 70→71、Home/End 0/100、滚轮、鼠标拖动、设置重建后恢复，以及真实 WAV 播放、进度变化和停止后的音量一致。`volumeSaveFailureRollsBack` 注入保存失败，检查提示出现时滑块已回到旧值，且服务与磁盘保持一致、只出现一次提示。`liveSettingsHintSurvivesNavigation` 检查说明只读、切页与刷新后不变，并以 Live 装配及正式 QSS 保存 `settings_live.png` 和 `settings_after_navigation.png`。

当前补修未替代联合验收：实际不可 seek 媒体、播放前后移动或删除文件、Live 上一首/下一首按钮、设置页写失败回填、自然完成音效及跨角色完整链路仍按原验收记录执行；奖励/宠物链路需 C 接入后验收。原 D-T08/T09/T10 对照已在 `D_ACCEPTANCE.md` 校准。
