# C 部分交付说明（宠物 / 金币 / 喂食 / 成长）

基线：`main @ 92f2814`（已合入 A 的 Live 装配、B 的真实 Repository/Migrations、D 的音量持久化）
分支：`feature/c-pet-reward-growth`
构建环境与命令：见 `logs/environment.txt` 与 `复现命令.md`

## 1 范围

| 文件 | 职责 |
|---|---|
| `src/services/RewardService.h/.cpp` | `settleCompletedSession`：读已保存的完成记录 → 复核结算门槛 → 按 `planned_seconds` 自算金额 → 调 `creditRewardAtomically` → 幂等与失败留待重试 |
| `src/services/PetManager.h/.cpp` | `pet()` 读快捷照（余额来自 `coin_ledger` 合计，等级由 EXP 推导）；`feed()` 生成 OperationId、余额预检、调 `feedPetAtomically`、只在真实升级时发 `petLeveled` |
| `src/pages/PetPage.h/.cpp` | 在 `LayoutPage("pet")` 上补行为：Lv1~3 素材切换、成长进度、心情词、喂食反馈、防重复提交。结构与控件仍由 `layouts/pet.json` 驱动 |
| `tests/c/**` | 5 个测试目标 + 内存替身 + 截图工具，见 `tests/c/README.md` |
| `evidence/C/**` | 本目录：验收记录、日志、三种窗口尺寸截图 |

未改动：`contracts/`、`Qt_UI_Starter/CMakeLists.txt`、`storage/`、公共 QSS/qrc、其他角色的实现。

## 2 业务规则

| 规则 | 取值 | 说明 |
|---|---|---|
| 发币公式 | `planned_seconds / 300 * 4` | 25 分钟 = 20 币；90 分钟 = 72 币。金额由服务计算，不接受界面传入 |
| 可结算条件 | `status=Completed`、`mode ∈ {Focus, Custom}`、`elapsed == planned` | 放弃、休息、未满时长、未保存、不存在的 ID 都不发币 |
| 结算幂等 | `operation_id = "reward:" + sessionId` | 重复结算返回原金额且 `newlyCredited=false`，不重复入账 |
| 结算失败 | `SettlementPending` | 提示"专注已记录，金币结算待重试"，`reward_state` 保持 Pending，重试成功后只入一笔 |
| 喂食消耗 | −15 币 / +10 EXP / +15 心情（上限 100） | 余额不足时只提示，三个数值与流水都不变 |
| 喂食幂等 | 每次点击一个 `feed:<uuid>` | 同一 OperationId 重放返回**原事件回执**且 `newlyApplied=false`，不再扣费 |
| 等级 | 累计 50 → Lv.2，150 → Lv.3，无 Lv.4 | 经验不因升级重置；Lv.3 之后隐藏成长进度条，EXP 继续如实累计 |
| 满级喂食 | **Lv.3 仍可喂食**：照常 −15 币 / +10 EXP / +15 心情 | 只是不再升级、不弹升级框、不显示 Lv.4 |
| 心情文案 | ≥80 开心 / <40 低落 / 其余普通 | 原型 V2.1 口径 |

## 3 数据与事务边界

C 只调用两个原子端口，不持有连接、不开事务、不写裸 SQL：

- `IRepository::creditRewardAtomically(RewardCreditRequest)`：事务内重读会话、核对金额、插入正收入行并把 `reward_state` 置 Settled；`ux_focus_reward` 唯一索引是最后防线。
- `IRepository::feedPetAtomically(FeedCommand)`：事务内先按 `operation_id` 查重，再读余额与 `pet_state`，插入 −15 流水并更新 EXP/心情。

钱包只有一份：`SELECT COALESCE(SUM(delta),0) FROM coin_ledger`。页面不缓存余额。

## 4 装配

`AppComposition` 的 Live 分支已由 A 接入，C 不需要额外装配代码；`AppServices` 暴露 `pet()` / `feedPet()` / `petLeveled` 三个入口，宠物页与总览共用同一份快照。

## 5 证据索引

| 内容 | 位置 |
|---|---|
| 完整构建（配置 + 从零编译，含退出码） | `logs/c_build_merge.log` |
| CTest 汇总（9/9） | `logs/c_ctest.log` |
| 各测试目标明细（PASS/FAIL 逐条） | `logs/c_{reward,pet,petpage,live,e2e}.txt` |
| 截图工具运行日志（含数值） | `logs/c_petshot.log` |
| 1280×720 / 1366×768 / 1600×900 宠物页 | `screenshots/pet_lv{1,2,3}_*_{size}.png`（共 33 张） |
| 满级继续喂食前后对比 | `screenshots/pet_lv3_maxed_*.png` vs `pet_lv3_feed_after_max_*.png` |
| 升级框 | `screenshots/pet_levelup_dialog_*.png` |
| 余额不足反馈 | `screenshots/pet_insufficient_{before,after,dialog}_*.png` |
| 写库失败反馈 | `screenshots/pet_feed_failure_{dialog,after}_*.png` |

## 6 已知边界

1. **休息不进入 `sessions`**：这是契约规定的正确边界（休息只有内存会话），不是缺陷，也不需要放开 `mode` 约束。
2. **重复喂食回执**：命中幂等分支时回执给出的是原事件的金额与增量（`coinsSpent=15`、`expAdded=10`、`moodAdded=原事件增量`），判断"这次是否真的发生"要看 `newlyApplied`。按 `DATABASE_CONTRACT` 这是正确语义。
3. **单元测试用内存替身**：替身只验证服务侧规则；真实 SQLite、事务回滚与重启由 `tst_c_live` / `tst_c_e2e` 覆盖，两者在 `ctest` 中都会运行。
4. **1280×720 与 1366×768 需要纵向滚动**：宠物页内容最小高度约 795–807 px，窗口可视高度更小，因此底部的"成长进度"卡片在首屏之外；截图记录的是真实首屏状态，滚动可见，控件本身没有截断。
5. **真实等待 25 分钟**：`tst_c_live` / `tst_c_e2e` 用 `insertRunningSession + completeSession` 写入"已保存的自然完成记录"来验证结算链路，不等价于真实等待；真正 25 分钟的联合运行见 `C_验收记录.md` 第 4 节，需要与 A/B/D 共同执行。
