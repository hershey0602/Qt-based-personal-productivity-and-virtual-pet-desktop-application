# C 部分验收记录（2026-11-30）

基线 `main @ 92f2814`（合并提交 `b9c5429`）；分支 `feature/c-pet-reward-growth`。
环境与工具链见 `logs/environment.txt`；复现命令见 `复现命令.md`。

## 1 构建与测试总览

| 步骤 | 命令 | 退出码 | 结果 |
|---|---|---|---|
| 配置 | `cmake -S Qt_UI_Starter -B build_merge -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_PREFIX_PATH=D:/Qt/6.11.2/mingw_64` | 0 | `Configuring done` / `Generating done` |
| 构建 | `cmake --build build_merge -j 1` | 0 | 85/85 步全部完成，`libfg_ui.dll` / `FocusGarden.exe` / 全部测试目标链接通过 |
| 测试 | `ctest --test-dir build_merge --output-on-failure` | 0 | **9/9 通过**（shell、d_services、b_repository、b_focus_regression、c_reward、c_pet、c_petpage、c_live、c_e2e） |

`build_merge` 是全新目录：在合入 `main @ 92f2814` 之后从零配置、从零编译（不是 `ninja: no work to do` 的增量结果），编译完立刻跑 CTest，两段日志分别是 `logs/c_build_merge.log` 与 `logs/c_ctest.log`。日常开发复用 `build/` 目录即可。

C 自有的 5 个目标用例数（QTest 展开后的 `Totals`）：

| 目标 | 用例数 | 跑在什么上 | 日志 |
|---|---|---|---|
| `tst_c_reward` | 20 | 内存替身 | `logs/c_reward.txt` |
| `tst_c_pet` | 21 | 内存替身 | `logs/c_pet.txt` |
| `tst_c_petpage` | 8 | 内存替身 + 真实控件 | `logs/c_petpage.txt` |
| `tst_c_live` | 11 | **真实 SQLite（B 的 Repository）** | `logs/c_live.txt` |
| `tst_c_e2e` | 3 | **真实 SQLite + A 的主窗口** | `logs/c_e2e.txt` |

合计 63 条，全部通过；五份日志末尾均为 `Totals: N passed, 0 failed`，进程退出码 0。

## 2 逐条验收（原任务 C-T01 ~ C-T09）

| ID | 预期 | 实际结果 | 状态 | 证据 |
|---|---|---|---|---|
| C-T01 | 空库 0 币点喂食 → Lv.1/EXP 0/心情 70，提示不足，数值不变 | 真实库返回 `InsufficientCoins`「金币不足，完成专注后再来」，余额/EXP/心情/流水全不变；页面按钮仍可点，点击后弹同一条提示 | 通过 | `c_live.txt`、`c_petpage.txt`、`screenshots/pet_insufficient_before_*.png` + `pet_insufficient_dialog_*.png` |
| C-T02 | 真实完成 25 分钟 → 只新增 +20 收入，对应真实 sessionId | 真实库写入 1500 秒自然完成记录后结算，`ledger` 只多一行 `+20`，`operation_id=reward:<sessionId>` | 通过 | `c_live.txt`、`c_e2e.txt` |
| C-T03 | 同 sessionId 结算两次 / 重启再重试 → 仅一行，余额只加一次，`newlyCredited=false` | 连续 3 次重试 + 关库重开后再结算，`ledger` 始终 1 行，余额 40 币不变，`newlyCredited` 均为 false | 通过 | `c_live.txt` |
| C-T04 | Running/Paused/Abandoned/不存在 ID/休息 → 无收入，返回明确错误 | 放弃（Abandoned）结算报错且 0 收入；未满时长的 `completeSession` 直接被拒、库内仍是 Running；不存在 ID 返回 NotFound；休息 `insertRunningSession` 报 Validation、`sessions` 0 行 | 通过 | `c_live.txt`、`c_reward.txt` |
| C-T05 | 20 币喂食一次再重启 → 5 币 / +10 EXP / +15 心情，结果保留 | 真实库喂食后 5 币 / 10 EXP / 85 心情；关库重开三个值不变 | 通过 | `c_live.txt`、`c_pet.txt` |
| C-T06 | 事务内制造失败或重复同 OperationId → 一起回滚；重复命令不重复扣 15 | 奖励事务：`reward_state` 更新失败 → 收入行与状态一起回滚、保持 Pending；喂食事务：`pet_state` 更新失败 → −15 流水/EXP/心情全回滚；解除故障后重试各只成功一次；重复 OperationId 余额与流水不动 | 通过 | `c_live.txt`、`c_pet.txt` |
| C-T07 | EXP 40→50、140→150 与满级后继续喂食 → 升 Lv.2/Lv.3，经验累计；无 Lv.4；满级隐藏升级条但**仍正确扣币和增长** | 替身与真实库均为：50→Lv.2、150→Lv.3；满级再喂 −15 币 / +10 EXP / 心情 +15（满 100 时 `moodAdded=0`），等级保持 Lv.3、不发 `petLeveled`、进度条隐藏 | 通过 | `c_pet.txt`、`c_live.txt`、`screenshots/pet_lv3_maxed_*.png` vs `pet_lv3_feed_after_max_*.png` |
| C-T08 | 结算失败后重试成功；任务完成/放弃专注均 0 币 | 结算注入失败后 `reward_state=Pending`、0 流水；解除后重试入账一笔。放弃专注 0 币；任务完成本身不产生金币（金币只来自已保存的自然完成专注） | 通过 | `c_live.txt`、`c_reward.txt` |
| C-T09 | 喂食/到账后不重启切总览、宠物、统计 → 同一余额，无页面私有钱包 | 主窗口端到端：结算后总览显示「20 金币」，宠物页同值；界面喂食后两处同时变「5 金币」；统计总时长 1500 秒；重开程序仍是 5 币 / 10 EXP / 85 心情 | 通过 | `c_e2e.txt`、`screenshots/pet_lv2_after_feeds_*.png` |

## 3 截图验收

| 尺寸 | 文件 | 结论 |
|---|---|---|
| 1280×720 | `pet_lv1_empty_1280x720.png`、`pet_lv2_after_feeds_1280x720.png`、`pet_lv3_maxed_1280x720.png`、`pet_lv3_feed_after_max_1280x720.png`、`pet_insufficient_{before,after,dialog}_1280x720.png`、`pet_levelup_dialog_1280x720.png`、`pet_feed_failure_{dialog,after}_1280x720.png` | 版式正常；页面内容高度约 795 px，底部"成长进度"在首屏之外，需纵向滚动（非截断） |
| 1366×768 | 同上 `_1366x768` | 三张指标卡与按钮完整可见 |
| 1600×900 | 同上 `_1600x900` | 三张指标卡 + 成长进度条同屏完整可见 |
| 升级框 | `pet_levelup_dialog_*.png`（三种尺寸） | 「布丁成长到了 Lv.2」+「继续加油」 |
| 满级继续喂食 | `pet_lv3_maxed_1366x768.png`（63 币 / 150 EXP）→ `pet_lv3_feed_after_max_1366x768.png`（48 币 / 160 EXP） | 满级仍扣 15 币、加 10 EXP，等级保持 Lv.3，按钮始终可点 |
| 余额不足 | `pet_insufficient_dialog_*.png` | 「金币不足，完成专注后再来」，点前点后数值一致 |
| 写库失败 | `pet_feed_failure_dialog_*.png`、`pet_feed_failure_after_*.png` | 「喂食失败，金币和宠物状态都没有变化，请重试。」，数值不变 |

共 33 张：11 个场景 × 3 种窗口尺寸（弹窗图为对话框自身尺寸）。

截图由 `fg_c_petshot` 在真实显示环境生成（offscreen 平台缺字体，中文会变方块），驱动的是真实 `Repository` 与主窗口，顶部为「正式数据 · 本地运行」。

## 4 仍需共同运行的项目

以下两项**不由单机自动化替代**，需要与其他角色在同一台机器、同一份组合副本上执行并共同签字：

1. **真实等待 25 分钟自然完成**：从界面点击开始专注、等待计时自然走完、由完成协调器自动结算，核对总览/宠物页到账 20 币。`tst_c_live` / `tst_c_e2e` 里用的是"已保存的完成记录"，只证明结算链路，不证明整段计时。
2. **跨角色组合回归**：最新 main + 本分支 + D 的音乐设置同时运行，确认喂食音效、升级弹窗与设置项互不干扰。

## 5 本次修复项对照

| 编号 | 内容 | 落地位置 |
|---|---|---|
| C-F01 | 恢复满级后继续喂食（−15/+10/+15，无 Lv.4，按钮可点） | `PetManager::feed`、`PetPage` 按钮与脚注 |
| C-F02 | 修正测试预期与两处文档误判（满级、重复回执、休息边界） | `tst_pet.cpp`、`tst_petpage.cpp`、`support/FakeRepository.cpp`、本目录文档 |
| C-F03 | 补齐真实库与端到端测试源码、构建登记、三种尺寸截图 | `tests/c/tst_c_live.cpp`、`tests/c/tst_c_e2e.cpp`、`tests/c/CMakeLists.txt`、`tests/c/tools/petshot.cpp`、`screenshots/` |
