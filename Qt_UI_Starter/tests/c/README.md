# C 部分测试（宠物 / 金币 / 成长）

链接既有 `fg_ui` 与 `Qt6::Test`，用 `add_test` 注册，不新增公共接口，也不改 `Qt_UI_Starter/CMakeLists.txt`。

| 目标 | 文件 | 跑在什么上 | 覆盖 |
|---|---|---|---|
| `tst_c_reward` | `tst_reward.cpp` | 内存替身 | 金币公式（每 5 分钟 4 币）、只认自然完成、sessionId 幂等、失败留 Pending 后重试、余额只来自流水 |
| `tst_c_pet` | `tst_pet.cpp` | 内存替身 | 空余额拒绝、-15/+10/+15、重启保留、提交失败回滚、OperationId 去重与"原事件回执"、50/150 边界、满级继续喂食、心情上限 |
| `tst_c_petpage` | `tst_petpage.cpp` | 内存替身 + 真实控件 | objectName 绑定、数值同源、Lv1→Lv2 换素材、满级隐藏进度条但按钮可点、喂食反馈文案 |
| `tst_c_live` | `tst_c_live.cpp` | **真实 SQLite** | 空库拒绝、25 分钟结算 20 币、重开不重复入账、放弃/未满时长/不存在会话不发币、休息不入库、奖励与喂食事务的失败回滚与重试、重复 OperationId 不二次扣费、满级在真实库上继续喂 |
| `tst_c_e2e` | `tst_c_e2e.cpp` | **真实 SQLite + A 的主窗口** | 已保存 25 分钟记录 → 结算 20 币 → 总览与宠物页同步 → 界面点喂食 → 5 币/10 EXP/心情 85 → 关闭重开保持 → 再次结算不多入账 |

`support/FakeRepository.*` 是按 `DATABASE_CONTRACT.md` 语义写的**测试替身**：唯一索引式幂等、事务回滚（`failNext*` 的 `atCommit` 分支）、`Disk` 快照用于模拟重启。它只验证服务侧的调用顺序与规则，不代表真实持久化；真实事务、重启和幂等由 `tst_c_live` / `tst_c_e2e` 覆盖。

真实库用例的故障注入只用**同连接的 TEMP 触发器**（`RAISE(ABORT)`），全部在测试进程与临时数据库内完成，产品代码里没有测试后门，也不改动 B 的实现。

## 运行

```bash
cmake -S Qt_UI_Starter -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_PREFIX_PATH=<Qt6 路径>
cmake --build build
ctest --test-dir build -R "^c_" --output-on-failure
```

`reward` / `pet` / `live` 用 `QTEST_GUILESS_MAIN`，不接受 `-platform` 参数，平台由 `QT_QPA_PLATFORM` 环境变量控制；`petpage` / `e2e` 需要 `QApplication`，注册时带 `-platform offscreen`。

自动化里不点击"余额不足"的按钮：该分支会弹 `QMessageBox`，无头环境会阻塞。余额不足改用 `AppServices::feedPet()` 返回值断言（见 `feed_insufficientKeepsEverything`），弹窗本身用 `tools/petshot.cpp` 在真实显示环境抓图。

## 截图工具（非测试）

```bash
fg_c_petshot <输出目录> <状态 1-6> <宽x高>
# 1 空库 Lv.1  2 喂到 Lv.2  3 满级后再喂一次
# 4 余额不足   5 升级弹出框  6 写库失败
```

工具用真实 `Repository`（临时数据库）驱动主窗口的宠物页，按逻辑像素保存 PNG；升级框与提示框都是模态 `exec()`，由定时器在模态循环内抓图后关闭。
