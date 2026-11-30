# D 测试构建登记状态

根 `Qt_UI_Starter/CMakeLists.txt` 已注册 `fg_tests_d` 和 `d_services`；D 不再新增同名目标。

验证命令（Qt 6.11.2 / MinGW 13.1.0）：

```powershell
& 'C:\Qt\Tools\CMake_64\bin\cmake.exe' --build 'D:\qt_project\focusgarden\build\post-merge' --target fg_tests_d
& 'C:\Qt\Tools\CMake_64\bin\ctest.exe' --test-dir 'D:\qt_project\focusgarden\build\post-merge' -R d_services --output-on-failure
```

当前状态：已接入。`fg_tests_d` 包含 4 个 D 业务槽（QtTest 总计 6 个执行项，含 init/cleanup）；独立的 `tests/d/verify/d_service_verify` 另行构建和统计，避免重复计算。
