# C 部分测试（宠物 / 金币 / 成长）

链接既有 `fg_ui` 与 `Qt6::Test`，用 `add_test` 注册，不新增公共接口，也不改 `Qt_UI_Starter/CMakeLists.txt`。

| 目标 | 文件 | 覆盖 |
|---|---|---|
| `tst_c_reward` | `tst_reward.cpp` | 金币公式（每 5 分钟 4 币）、只认自然完成、sessionId 幂等、失败留 Pending 后重试、余额只来自流水 |
| `tst_c_pet` | `tst_pet.cpp` | 空余额拒绝、-15/+10/+15、重启保留、提交失败回滚、OperationId 去重、50/150 边界、满级拒绝喂食、心情上限 |
| `tst_c_petpage` | `tst_petpage.cpp` | objectName 绑定、数值同源、Lv1→Lv2 换素材、满级隐藏进度条与置灰按钮、喂食反馈文案 |

`support/FakeRepository.*` 是按 `DATABASE_CONTRACT.md` 语义写的**测试替身**：唯一索引式幂等、事务回滚（`failNext*` 的 `atCommit` 分支）、`Disk` 快照用于模拟重启。替身只验证服务侧的调用顺序与规则；真实 SQLite 行为由 `IRepository` 实现承担，C 只调用 `creditRewardAtomically` / `feedPetAtomically` 两个原子端口。

## 运行

```bash
cmake -S Qt_UI_Starter -B build -DCMAKE_PREFIX_PATH=<Qt6 路径>
cmake --build build --config Debug
ctest --test-dir build -R "^c_" --output-on-failure
```

自动化里不点击“余额不足”的按钮：该分支会弹 `QMessageBox`，无头环境会阻塞。余额不足改用 `AppServices::feedPet()` 返回值断言（见 `feed_insufficientKeepsEverything`），弹窗本身留人工验收。
