# D 验收记录（D-T01 ～ D-T12）

验收日期：2026-11-30　分支：`feature/D-music-settings`

基线：已合入最新 `origin/main`（含 A 的 PR #5 `de2e617`、B 的 PR #6 `136a69e`），合并提交 `cc2ae6e`；本次修复提交 `0771535`，文档提交见 PR #2 最新 HEAD。

## 一、结论速览

| 项 | 结果 |
|---|---|
| D-F01 移除当前曲保持停止 | 已修复，服务级 5 条矩阵 + Live 实测通过 |
| D-F02 Live 界面与异常验收 | 已执行；过程中发现并修复 2 个新缺陷（见第三节） |
| D-F03 证据与登记 | 已提交三尺寸截图、日志、测试统计与全组清单 |
| 共同验收（D-T08/T09/T10 自然完成链路） | 部分：服务级通过，真实跨角色链路待联测 |
| D-T12 异机部署 | **通过（异机）**：LAPTOP-LUF5CO9V（ThinkPad T14p，Ultra 9 285H/64GB/Win11 26300，未装 Qt）启动、图片、数据库、本地音频、设置重启恢复全部通过 |

## 二、Live 验收入口

- 早期（B 合并前）`origin/main` 的 `Repository` 是占位实现，`--live` 初始化必然失败；当时按任务书第五节在**仓库外**组合副本（main + D + B `ce0d975`）完成 Live 验收，未把他人源码提交进 D 分支。
- B 的 PR #6 合并后，Live 已可在主线装配上直接运行；本文件与 `live-ui/` 的全部证据已用**合并后的主工程构建**（`build/post-merge`）重新采集，结论不再依赖组合副本。
- 采集方式：仓库外程序 `D:\qt_project\_d_harness`（链接 `build/post-merge/libfg_ui.dll.a`，不改动仓库内任何 CMake/源码），驱动真实 `MainWindow`、`MusicPage`、`SettingsPage`，按真实信号刷新后 `grab()` 截图。

## 三、D-F02 新发现的缺陷（已修复）

| 编号 | 现象（Live 实测） | 根因 | 修复 |
|---|---|---|---|
| D-F02-1 | 单击选中某曲后再双击播放同一曲，时长变 0、进度条永久禁用、`seek()` 返回 NotSeekable | `selectInternal()` 每次换选都把 `durationMs/seekable` 清 0；同一路径重复 `setSource` 不再触发 `durationChanged`，快照永不恢复 | 记录 `loadedPath_`，仅在真正换源时清空时长；同源选择只做 stop + 归零 |
| D-F02-2 | 播放中导入新音乐，界面被重置为"停止/未选中"，但播放器仍在响 | `importFiles()` → `loadPlaylist()` 直接 `snapshot_ = MusicSnapshot{}` | `loadPlaylist()` 保留当前曲目、播放态、进度与时长；当前曲目已被移出清单时才停播 |

回归用例（`tests/d/verify/verify_services.cpp`）：`d_f02_reselectSameTrackKeepsDuration`、`d_f02_importWhilePlayingKeepsState`。

## 四、逐项结果

| 编号 | 结果 | 证据 | 说明 |
|---|---|---|---|
| D-T01 | **通过（Live + 服务级）** | `live-ui/music_imported_*`、`music_selected_*`、`music_playing_*`；`ui_evidence_full.log` 的 `T01_IMPORT/T01_SELECT_NO_AUTOPLAY/T01_DOUBLE_CLICK_PLAY` | 导入 wav+mp3 后 `state=Stopped position=0 current=none`（不自播）；单击只选中不播；双击进入 Playing，位置持续推进，duration=60000 |
| D-T02 | **通过（Live + 服务级）** | `live-ui/music_paused_*`、`music_after_cross_page_*`；`T02_PAUSE(frozen=1 delta=0)`、`T02_RESUME(advanced=1)`、`T02_CROSS_PAGE(continued=1, index 不变, 32507→35294ms)`；`d_t02_pauseAndStop` | 暂停冻结、继续推进、停止归零；跨任务/宠物/统计/设置再回音乐页，同一播放器、原曲与进度连续 |
| D-T03 | 通过（服务级）+ Live 按钮未单点 | `d_t03_previousNextWrap`；`live-ui/music_playing_*` 可见上一首/下一首按钮 | 末曲 next 回首曲、首曲 previous 到末曲；Live 下未逐个点击按钮，按服务级结论登记 |
| D-T04 | **通过（Live，含一处缺口）** | `ui_evidence_full.log` 的 `T04_SEEK target=30000 position=30650`、`T04_VOLUME_0/100`；`live-ui/music_seek_mid_1366x768.png`、`music_volume_0_1366x768.png`；`d_t04_seekAndVolume` | 真实 wav 拖动到 30s 生效；音量 0/100 真实改变；不可 seek 媒体的 UI 禁用随 `seekable` 正确联动，但"构造真实不可 seek 媒体"未单独覆盖 |
| D-T05 | **通过（Live + 服务级）** | `live-ui/music_removed_stopped_*`、`music_error_badfile_dialog.png`、`music_after_badfile_*`；`F01_REMOVE_CURRENT(state=0 position=0)`、`F01_REMOVE_AFTER_900MS(state=0)`；`d_f01_*` 5 条 | 播放中移除当前曲：立即停止、位置归零、选中相邻项但不续播，900ms 观察期后未回到 Playing；损坏 mp3 播放时只弹一次"音频文件不可用"，观察期无错误风暴、无崩溃。播放前/播放中移动或删除磁盘文件的独立用例仍缺 |
| D-T06 | **通过（Live）** | `ui_evidence_restart.log`：`RESTART_MUSIC tracks=2 current=none state=0 volume=100 position=0`；`live-ui/music_after_restart_*`；`d_t06_rebuildRestoresWithoutAutoplay` | 重启后歌单与音量恢复，未自动播放；数据仅在应用数据目录，仓库不含歌曲 |
| D-T07 | **通过（Live）** | `T07_SETTINGS_SAVED focus=50 rest=10 sound=0`、`T07_SETTINGS_AFTER_PAGE_SWITCH`、`RESTART_PREFS focus=50 rest=10 sound=0`；`live-ui/settings_changed_*`、`settings_after_restart_*` | 三项改动即保存、无保存按钮；切页与重启值一致；页面渲染用 `QSignalBlocker` 不反向写配置 |
| D-T08 | **通过（服务级，本轮复跑）** | `d_t08_saveFailureKeepsMemoryAndSignals`（`logs/d-verify-run.txt`） | 设置文件父级不可写时：`savePreferences` 返回失败且错误信息非空、`preferencesChanged` 计数 0、内存值保持旧值、磁盘无配置文件；连续两次失败不会变成"部分成功"。界面侧"控件恢复旧值/只一次提示"由 SettingsPage 在失败分支回填（本轮未单独点按） |
| D-T09 | 待联测（本轮已确认用例存在但未等待） | B 的 `tests/b/live_acceptance.cpp::real25MinutesAndLiveRestart`（`fg_b_live_acceptance`） | 该用例在真实 25 分钟会话结束后断言"当前轮 plannedSeconds 仍为 1500、`prepareNextRound` 后为 3000/600"。本轮实际启动过该程序，日志可见 `REAL25_START/PAUSE/RESUME` 与倒计时正常，但未等待 25 分钟即终止，**不作为通过证据**；D 侧设置持久化已由 D-T07 覆盖 |
| D-T10 | 部分 | `d_t09_completionSoundSwitchAndDedup`；`fg_tests_d` 的 `completionSoundHonoursDisabledSetting` | 服务级：同 sessionId 去重、开关关闭不播；**自然完成→保存→播提示音的真实链路未联测**（需 B 的完成记录实际落库） |
| D-T11 | 部分 | 本文档第五节 | 全组清单已建；A/B 已合并项按各自证据登记，跨角色用例待联测 |
| D-T12 | **通过（异机）** | `d-t12-LAPTOP-LUF5CO9V/`（`00_summary.txt` + 9 张截图 + `app.ini` + `focusgarden.sqlite`）；`logs/deploy-check.txt` | 目标机 LAPTOP-LUF5CO9V 与开发机不同机：Windows 11 家庭中文版 26300、ThinkPad T14p Gen 3、Ultra 9 285H、64GB、3072×1920/200%。`where windeployqt` 提示找不到（无 Qt），产物整目录拷贝后：启动正常、SVG 图标正常、`focusgarden.sqlite` 生成 48KB、本地 wav 真实播放、设置改 50/10/关并重启后保持。本机冒烟另见 `logs/deploy-check.txt` |

## 五、全组验收清单（D-T11）

| 需求/用例 | 真实结果 | 证据 | 负责人 | 修复 SHA | 复测状态 |
|---|---|---|---|---|---|
| 公共框架/页面导航/外观 | 通过 | `evidence/A/2026-11-29` | A | — | 已回归 |
| Live 装配与 MinGW 导出 | 通过（`fg_ui` 导出、Live 生命周期） | `evidence/A`；本轮 Live 初始化成功 | A | `de2e617` | 已回归 |
| SQLite 持久化/任务/专注/统计 | 通过（已合并到 main） | `ctest` 的 `b_repository`、`b_focus_regression` | B | `136a69e`（原 `ce0d975`） | 已回归 |
| D 音乐播放/暂停/上下曲/音量/移除 | 通过 | 本文档 D-T01～T05 | D | `0771535` | 已回归 |
| D 设置即时保存与校验 | 通过 | D-T07 | D | `6115291`/`0771535` | 已回归 |
| D 完成音效开关与去重 | 通过（服务级） | `d_t09_completionSoundSwitchAndDedup`、`completionSoundHonoursDisabledSetting` | D | `6115291` | 服务级已回归 |
| 自然完成→保存→奖励唯一流水→总览/宠物/统计 | 未联测 | — | B/C/D | — | 待联测 |
| C 宠物成长/喂养/等级 | 未合并，未联测 | `origin/feature/c-pet-reward-growth` | C | — | 待 C 合并 |
| 跨角色：跨页音乐、设置下一轮、重启/退出 | 部分（跨页音乐、重启已过；设置下一轮未复核） | `T02_CROSS_PAGE`、`RESTART_*` | B/C/D | — | 待联测 |
| 异机启动/图片/数据库/音频 | 通过（LAPTOP-LUF5CO9V） | `d-t12-LAPTOP-LUF5CO9V/` | D | — | 已完成 |

## 六、构建与测试统计

| 套件 | 命令要点 | 退出码 | 结果 | 日志 |
|---|---|---|---|---|
| 主工程构建（合入 main 后） | `cmake --build build/post-merge` | 0 | 成功 | — |
| CTest | `ctest --output-on-failure` | 0 | **4/4 passed**（shell、d_services、b_repository、b_focus_regression） | — |
| `fg_tests_d` | `fg_tests_d.exe -o ...` | 0 | **6 passed / 0 failed**（4 个 D 业务槽 + init/cleanup） | `logs/fg_tests_d-run.txt` |
| 独立验证工程 | `d_service_verify.exe -o ...`（`FG_MP3_PATH` 指定 mp3 样本） | 0 | **19 passed / 0 failed / 0 skipped**，7251ms（新增 D-T08 写失败回滚用例） | `logs/d-verify-run.txt` |
| Live 界面采集 | `d_ui_evidence.exe <dir> full` / `restart` | 0 / 0 | 全部断言符合预期 | `live-ui/ui_evidence_full.log`、`ui_evidence_restart.log` |

mp3 用例只有在 `FG_MP3_PATH` 指向真实 mp3 时才执行；本轮已指定 `build/release-deploy/test-mp3.mp3`，故 0 skipped（此前"10 通过 1 跳过"是缺样本，不代表 mp3 通过）。

## 七、证据文件

| 文件/目录 | 内容 |
|---|---|
| `live-ui/*_1280x720.png`、`*_1366x768.png`、`*_1600x900.png` | 音乐页（空/导入/选中/播放/暂停/跨页/移除后/坏文件后）、设置页（改后/重启后）三尺寸截图 |
| `live-ui/music_error_badfile_dialog.png` | 损坏文件的一次性错误提示 |
| `live-ui/ui_evidence_full.log`、`ui_evidence_restart.log` | Live 断言逐条输出（含时长、进度、状态、持久化读回） |
| `logs/d-verify-run.txt` | 独立验证 19 条逐条结果（真实 wav/mp3 解码、ffmpeg 输出、写失败回滚） |
| `logs/fg_tests_d-run.txt` | 主工程 D 测试 6 条结果 |
| `logs/deploy-check.txt`、`deploy-smoke_dashboard_1280x720.png` | 部署脚本核对、Release 打包与去 Qt PATH 冒烟 |
| `d-t12-LAPTOP-LUF5CO9V/` | 异机验收：目标机系统/分辨率、Qt 未安装证明、启动、播放、设置前后与重启、数据目录截图，附 `app.ini` 与 `focusgarden.sqlite` |
| `D_UI_live_blocked.png`、`D_UI_demo_mock.png`（2026-11-27） | **历史证据**：旧版 Live 阻塞与 Demo 拦截，不代表当前版本 |
