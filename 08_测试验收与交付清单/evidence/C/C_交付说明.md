# C 部分交付说明（宠物 / 金币 / 喂食 / 成长）

本文件说明本次交付的模块边界、对外行为、持久化路径与实测结果。

## 1 文件与职责

| 文件 | 内容 |
|---|---|
| `src/services/RewardService.h/.cpp` | 结算：读会话 → 复核门槛 → 自算金额 → 调原子写入端口 → 幂等与失败留 Pending |
| `src/services/PetManager.h/.cpp` | 宠物快照（余额由流水汇总、等级由 EXP 推导）+ 喂食（满级拦截 → OperationId → 余额预检 → 原子扣费） |
| `src/pages/PetPage.h/.cpp` | 宠物页行为：Lv1~3 素材切换、进度条、心情词、喂食反馈、防重复提交、满级置灰 |
| `tests/c/tst_reward.cpp`、`tst_pet.cpp`、`tst_petpage.cpp` | 三个 Qt Test 目标 |
| `tests/c/support/FakeRepository.h/.cpp` | 按 `DATABASE_CONTRACT` 语义的测试替身：唯一索引式幂等、事务回滚、`Disk` 快照模拟重启 |
| `tests/c/tools/petshot.cpp` | 三态截图工具（Lv.1 / Lv.2 / Lv.3 与满级态） |
| `tests/c/CMakeLists.txt`、`README.md` | 三个测试目标 + `add_test`；说明替身边界 |

未改动：`src/contracts`（FG-API-1.0 一个字段未变）、`Qt_UI_Starter/CMakeLists.txt`、`FocusGarden/` 下的公共 QSS / Token / qrc，也没有新增 qrc 资源（`test_shell.cpp` 的 `count==45` 不受影响）。

## 2 端口与信号

| 端口 | 方法 | 规则 |
|---|---|---|
| `IRewardService` | `Result<SettlementReceipt> settleCompletedSession(const SessionId&)` | 只结算存在、`status=Completed`、`mode=Focus/Custom`、`elapsed==planned` 的会话；金额 `planned/300*4`（25 分钟 = 20），不接受 UI 传入；重复结算返回原金额且 `newlyCredited=false`；写库失败返回 `SettlementPending`（“专注已记录，金币结算待重试。”）交调用方重试 |
| `IPetService` | `Result<PetSnapshot> pet() const` | 透传 `IRepository::petSnapshot()`，等级按 50/150 规则**重新推导**，不读第二份等级字段 |
| `IPetService` | `Result<FeedReceipt> feed()` | 满级（累计 EXP ≥ 150，即 Lv.3）先被拒：`InvalidState`「布丁已经满级，不用再喂啦」，不扣币、不写一行流水；未满级时每次点击生成一个 `feed:<uuid>` OperationId，余额 < 15 直接返回 `InsufficientCoins`（“金币不足，完成专注后再来”），不进写事务；成功时 -15/+10 EXP/+15 心情（上限 100）；失败返回 `Persistence`（“喂食失败，金币和宠物状态都没有变化，请重试。”） |

信号继承自端口，不重复声明：`rewardCommitted`、`petChanged`、`petLeveled`、`errorOccurred`。

- `petChanged` 只在 `newlyApplied=true` 时发；`petLeveled` 只在 `newlyApplied && levelAfter>levelBefore` 时发，Lv.3 之后不会出现 Lv.4。
- `errorOccurred` 不在同步失败路径上发（`SIGNAL_SLOT_MATRIX` 第 36 行：同步失败由调用页面处理返回值，避免重复弹窗）。
- `rewardCommitted` 每次成功调用都发（含重复结算），供日志与独立测试使用；界面到账提示由结算调用方驱动，不会因此多弹一次。

## 3 业务规则与冻结常量

| 项 | 值 | 来源 |
|---|---|---|
| 金币 | 每 300 秒 4 币；1500 秒 = 20 | PRD PET/C01 |
| 等级 | 累计 50 → Lv.2，150 → Lv.3，无 Lv.4，经验不重置 | PRD PET-02 |
| 初始 | 0 币 / 0 EXP / 心情 70 / Lv.1 | PRD PET-02/03 |
| 喂食 | -15 币，+10 EXP，+15 心情（上限 100） | PRD PET-05 |
| 满级 | Lv.3 封顶，无 Lv.4；满级后喂食被拒绝（不扣币、不写库），按钮置灰为「已满级」 | PRD PET-02 + 本次补的口径 |
| 心情词 | ≥80 开心，<40 低落，其余普通 | 原型 V2.1 `mood()` |

## 4 持久化与读写路径

- 读：`IRepository::session(id)`（结算前复核）、`IRepository::petSnapshot()`（余额 / EXP / 心情）。
- 写：只用 `IRepository::creditRewardAtomically` 与 `IRepository::feedPetAtomically`；本模块不打开数据库、不写 QSettings、页面不存余额。
- 余额口径：`SELECT COALESCE(SUM(delta),0) FROM coin_ledger`；`pet_state` 只存 `cumulative_exp` 与 `mood`。
- 唯一性：奖励靠 `ux_focus_reward(session_id) WHERE reason='focus_reward'`；喂食靠 `coin_ledger.operation_id` 唯一。服务里的 `if` 只是快速失败，不替代索引。

## 5 宠物页行为

- 结构完全来自 `:/layouts/pet.json`（`LayoutPage` 构建），本模块只连 `actionRequested("pet.feed")` 并补充渲染，没有自写 QSS、没有 `setGeometry`、没有第二套控件。
- `refreshView()` 负责 `@level / @coins / @exp / @moodValue / @expText`；本模块额外处理：
  - `pet.art`：按等级换 `:/fg/UI_ASSETS/pets/pet_buding_lv{1,2,3}.png`，按 `devicePixelRatioF()` 取图并按槽位等比缩放，监听 `Resize`/`Show` 重算，避免被卡片裁切；
  - `pet.progress`：`exp / 下一档门槛`（0→50、50→150）；Lv.3 隐藏并置 100，不显示“还差多少”的假进度；
  - `pet.mood`：`心情：开心 · 70 / 100`（覆盖默认的 `心情 70 / 100`，取原型口径）；
  - `pet.feedFootnote`：默认脚注；喂食成功后显示 `-15 金币，+10 EXP，心情 +15`（心情到顶补“（心情已达上限 100）”，升级补“，布丁升到 Lv.N”）；满级时显示“布丁已满级，不需要再喂食了。”；
  - `pet.feedButton`：`pet.json` 没有 loading 态，调用期间禁点并显示“喂食中…”，返回后恢复；空余额**不禁用**按钮（PET-07 要求可点后提示）；满级时置灰并显示「已满级」，避免用户点了才被拒。

## 6 装配方式

组合根负责把真实实现装进服务容器，页面与结算流程只依赖端口：

```cpp
auto* repo    = new Repository(this);
auto* pet     = new PetManager(*repo, this);
auto* rewards = new RewardService(*repo, this);
```

- 页面通过 `services.pet()` 取快照、`services.feedPet()` 触发喂食；
- 会话完成后由完成回调调用 `rewards->settleCompletedSession(id)`；
- 启动与恢复时对仍未结算的会话重跑一次结算（幂等，不会重复入账）。

> 当前组合根的 Live 分支尚未构造上述实现，应用默认以演示模式启动，因此界面上的喂食仍返回 Mock 的“演示模式”提示。本模块的行为只有在该装配完成后才会出现在界面上。

## 7 构建与测试（已实测）

环境：Windows 11 + Qt 6.11.2 (mingw_64) + MinGW GCC 13.1.0 + CMake 3.30.5 + Ninja，Debug。

| 构建 | 目标数 | ctest | 说明 |
|---|---|---|---|
| 基线工程 | 61 | 4/4 | `shell` + 三个 C 测试目标，用内存替身 |
| 接入真实 SQLite `Repository` 后 | 65 | 7/7 | 追加 `tst_c_live`（真实库 8 条）与 `tst_c_e2e`（真实库 + 真实主窗口 1 条用户旅程） |

```bash
cmake -S Qt_UI_Starter -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug \
      -DCMAKE_PREFIX_PATH=<Qt6.11.2/mingw_64>
cmake --build build
ctest --test-dir build -R "^c_" --output-on-failure
```

日志在 `logs/`，逐条结果见 `C_验收记录.md`。端到端旅程：0 币 → 完成 25 分钟落库 → 结算得 20 币 → 喂食 → 5 币 / 10 EXP → 关窗重开仍是 5 币 / 10 EXP / 心情 85。

## 8 已知约束与未覆盖

数据层约束（都会影响可测范围，均为 SCHEMA / 原子端口的既有规则）：

1. `sessions.mode CHECK(mode IN(0,1))` 与 `FocusMode::Rest=2` 冲突，休息会话无法入库，`mode==Rest` 分支是纯防御代码。
2. `planned_seconds CHECK BETWEEN 900 AND 5400 AND %300=0`，最短 15 分钟 = 12 币，“不足 5 分钟不发币”分支不可达（已按 `planned=900 → 12 币` 验证）。
3. `feedPetAtomically` 固定校验 `cost==15`，`coin_ledger` 的 CHECK 固定 `reason='feed' AND delta=-15`，因此“满级免费喂食只补心情”在数据层无法落库，本模块采用“满级拒绝喂食”。

未覆盖：

- 真实库上的写失败注入（磁盘满 / 锁表），回滚只在替身里用故障注入口验证；
- 真实库里的 150 EXP 满级场景，靠 `levelForExp` 与数据层实现逐字比对（50/150）兜底；
- 1280×720 与 1600×900 极值窗口截图，现有截图覆盖 1440×900 下 Lv.1 / Lv.2 / Lv.3 与升级弹窗。

口径差异：

- 团队验收清单 C-T07 的原始预期是“满级仍正确扣币和增长”。本模块按“满级后不再消耗金币”实现：拒绝喂食、不扣币、不写流水。若需要恢复扣币，删掉 `PetManager::feed()` 里的满级判断与 `PetPage` 的置灰逻辑即可，两处都在本模块内。
