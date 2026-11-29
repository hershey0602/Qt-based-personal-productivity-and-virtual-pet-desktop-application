# C 验收记录（C-T01 ~ C-T09）

环境：Windows 11 + Qt 6.11.2 (mingw_64) + MinGW GCC 13.1.0 + CMake 3.30.5 + Ninja，Debug 构建。

两套数据分开记，不混：

- **替身**：内存测试替身 `FakeRepository`（唯一索引式幂等、事务回滚、`Disk` 快照模拟重启），验证服务侧的调用顺序与规则。
- **真实库**：接入 `IRepository` 的 SQLite 实现后跑同一组用例，验证持久化、约束与幂等。

## A. 替身：4 个测试目标全绿

```text
100% tests passed, 0 tests failed out of 4
Total Test time (real) =   1.31 sec
（shell / tst_c_reward / tst_c_pet / tst_c_petpage）
```

日志：`logs/c_build_full.log`、`logs/c_maxlevel_pass_20261127.txt`。这一步证明模块能在工程基线上编译、链接、运行，不证明持久化。

## B. 真实 SQLite：7/7 通过

```text
100% tests passed, 0 tests failed out of 7
Total Test time (real) =   2.74 sec
（shell / 工程既有持久化用例 / tst_c_reward / tst_c_pet / tst_c_petpage / tst_c_live / tst_c_e2e）
```

`c_live` 明细（`logs/c_live_pass.txt`，8 passed / 0 failed，含 1 条 XFAIL 见「已知约束」）：

```text
PASS ct01_emptyDatabaseRefusesFeed
PASS ct02_realCompletionCreditsTwentyOnce
PASS ct03_settleTwiceSurvivesReopen
PASS ct04_ineligibleSessionsGetNothing
PASS ct05_feedPersistsAcrossReopen
XFAIL ct06_duplicateOperationIdChargesOnce
PASS ct06_duplicateOperationIdChargesOnce
```

## 逐条状态

| 用例 | 步骤 | 预期 | 替身 | 真实 SQLite | 证据 |
|---|---|---|---|---|---|
| C-T01 | 空库进入宠物页，0 币点喂食 | Lv.1 / 0 EXP / 心情 70；提示不足，数值全不变 | 通过 | **通过**：`ct01` 断言 0 币 / 0 EXP / 心情 70，账本 0 行 | `c_live_pass.txt` |
| C-T02 | 真实完成 25 分钟，查 ledger 与余额 | 只新增 +20 收入，绑定真实 sessionId | 通过 | **通过**：账本 1 行、`delta=20`、`operation_id=reward:sess-25min`、`reward_state=Settled` | `c_live_pass.txt` |
| C-T03 | 同一 sessionId 结算两次 / 重开后再试 | 仅一条收入行；余额只加一次；`newlyCredited=false` | 通过（`Disk` 快照模拟） | **通过**：同进程二次 + `close()`/`open()` 后第三次，账本始终 1 行、余额 20 | `c_live_pass.txt` |
| C-T04 | Running / Abandoned / 不存在 ID / 休息 / 短会话 | 无收入；中文错误；不伪造完成记录 | 通过 | **通过 + 两条边界修正**：Running / Abandoned / 不存在 / 空 ID 全部拒绝；Rest 与 <900 秒在入库层被 SCHEMA 挡住（见「已知约束」2、3） | `c_live_pass.txt` |
| C-T05 | 有 20 币喂食一次，重开 | 余额 5、EXP +10、心情 +15，均保留 | 通过（快照模拟） | **通过**：喂食后 `5 币 / 10 EXP / 心情 85`，`close()`/`open()` 后不变；账本 2 行 | `c_live_pass.txt` |
| C-T06 | 事务失败回滚 / 重复同 OperationId | 一起回滚；重复命令不重复扣 15 | 通过（故障注入） | **部分通过**：幂等侧真实通过（余额 45、账本 4 行、重试不新增）；回滚侧在替身里注入验证，真实库未制造写失败 | `c_live_pass.txt` |
| C-T07 | EXP 40→50、49→59、140→150、149→159；满级后再点喂食 | 升 Lv.2 / Lv.3，经验累计不重置；无 Lv.4；满级隐藏进度条、按钮置灰「已满级」，喂食被拒且不扣币 | 通过（6 组边界 + 满级拒绝）：`ct07_maxLevelRefusesFeedWithoutCharging` 断言 20 币 / 150 EXP / 心情 70 / 账本 1 行均不变 | 未造 150 EXP 场景；`levelForExp` 与数据层实现逐字一致（50/150） | `tst_pet.cpp`、`tst_petpage.cpp` |
| C-T08 | 结算失败重试；完成任务 / 放弃 | 失败不加币，重试一次成功；均 0 币 | 通过（替身注入）：C 返回 `SettlementPending` 已实测 | 部分：重试调用链在结算调用方，未接入 | `tst_reward.cpp` |
| C-T09 | 切总览 → 宠物 → 统计 | 同一余额；无页面私有钱包 | 通过 | 部分：`pet()` 直读 `petSnapshot()` 已在真实库验证；跨页刷新由主窗口统一驱动，未接入 | `c_live_pass.txt` |

## 已知约束（三条，都会限制可测范围）

1. **幂等重试的回执字段失真**：`Repository::feedPetAtomically` 命中幂等重试分支时返回 `coinsSpent=15`，而这一轮实际扣款是 0。余额、账本、EXP 全部正确，只有回执里「本次扣除」不对。若 UI 或结算流程用 `coinsSpent` 显示金额，重试会误报扣款。用例 `ct06_duplicateOperationIdChargesOnce` 用 `QEXPECT_FAIL` 标注了这个差异，未改动实现。建议回执在重试分支返回 `coinsSpent=0`。

2. **Rest 模式在数据层不可达**：`SCHEMA_V1` 的 `sessions.mode CHECK(mode IN(0,1))`，而 `FocusMode::Rest=2`。休息会话进不了库，`mode==Rest` 分支是纯防御代码；要支持休息需先改 schema。

3. **“不足 5 分钟不发币”不可达**：`planned_seconds CHECK BETWEEN 900 AND 5400 AND %300=0`，最短 15 分钟 = 12 币。已验证 `planned=900 → 12 币`，`expected<=0` 分支同为防御代码。

另有一条与产品口径相关：`feedPetAtomically` 固定校验 `cost==15`，`coin_ledger` 的 CHECK 固定 `reason='feed' AND delta=-15`，因此“满级免费喂食只补心情”无法落库。本模块因此采用“满级拒绝喂食”：`feed()` 在余额检查**之前**拦下，返回 `InvalidState`「布丁已经满级，不用再喂啦」，不扣币不写库；页面把按钮置灰为「已满级」。若要改成免费喂食，需要放开 `cost` 校验并允许 `delta=0`（或新增 `feed_free` reason），属 schema 变更。

## C. 端到端闭环（真实 SQLite + 真实主窗口）

`tst_c_e2e` 用真实 `Repository` 与真实 `MainWindow` / `PetPage`，只把 Task / Focus / Settings / Music 换成替身，走完一整条用户旅程：

```text
0 金币 (Lv.1)
  -> 完成 25 分钟并落库 (completeSession)
  -> 结算
  -> 宠物页自动刷新成 20 金币      ← dataChanged -> refreshAll
  -> 点喂食 -> 5 金币 / 累计经验 10 / 50 EXP / Lv.1
  -> 关闭窗口，重新打开同一 SQLite
  -> 仍是 5 金币 / 10 EXP / 心情 85
PASS  fullLoop_focusToFeedToRestart()
```

结论：C 自身闭环成立（发币 → 落库 → 刷新 → 喂食 → 重启保留）。应用启动时的服务装配由组合根负责，当前 Live 分支尚未构造真实实现，因此界面上暂时看不到这份代码的行为。

## 复现命令

```bash
# 基线工程（替身）
cmake -S Qt_UI_Starter -B build_full -G Ninja -DCMAKE_BUILD_TYPE=Debug \
      -DCMAKE_PREFIX_PATH=D:/Qt/6.11.2/mingw_64
cmake --build build_full -j 8
ctest --test-dir build_full --output-on-failure

# 接入真实 SQLite Repository 后
ctest --test-dir build --output-on-failure
```

## 仍未覆盖

- 真实库上的写失败注入（磁盘满 / 锁表）与回滚，只有替身注入；
- 1280×720 与 1600×900 极值窗口（现有截图覆盖 1440×900）；
- 真实库中 150 EXP 的满级场景，靠 `levelForExp` 逐字比对兜底。
