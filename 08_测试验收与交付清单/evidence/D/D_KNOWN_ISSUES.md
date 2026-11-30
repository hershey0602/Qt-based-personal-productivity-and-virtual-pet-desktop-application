# D 已知问题

更新：2026-11-30　分支：`feature/D-music-settings`　基线：main `6494456` + D `0771535`

| # | 问题 | 重现步骤 | 影响 | 原因 / 处置 | 负责人 | 状态 |
|---|---|---|---|---|---|---|
| 1 | `origin/main` 的 `Repository` 仍是占位实现 | `FocusGarden.exe --live` | Live 初始化失败（exit 1），界面打不开；所有 Live 级验收无法在主线上执行 | `src/services/Repository.cpp` 全部方法返回 `NotImplemented`；B 的实现只在 `origin/codex/b-task-completion`（`ce0d975`） | B | 待 B 提 PR 并合并 |
| 2 | Live 验收只能在仓库外组合副本完成 | 需要 Live 证据时 | 证据的基线是"main+D+B"的组合副本，不是单一 main | 按任务书第五节在 `D:\qt_project\_fg_live_verify` 组合；未提交他人源码，仅提交截图与日志 | D | 已按规程执行，待 B 合并后重跑 |
| 3 | D-F02-1：同一曲目再次选中丢失时长 | 单击选中某曲→双击播放同一曲 | 进度条永久禁用、拖动无响应（`seek` 返回 NotSeekable） | 已修复：`selectInternal` 仅换源时清空时长，同源选择保留 duration/seekable | D | 已修复（`0771535`），Live 复测 `duration=60000` |
| 4 | D-F02-2：播放中导入音乐被重置为停止 | 播放中点击"添加本地音乐"导入新文件 | 界面显示停止/未选中，但播放器仍在播，状态与声音不一致 | 已修复：`loadPlaylist` 保留当前曲目、播放态与进度 | D | 已修复（`0771535`），服务级回归通过 |
| 5 | MinGW 编译器缺少 PATH 时静默失败 | 不设置 PATH 直接调用 `g++.exe` | `cc1plus` 返回 `0xC0000135`，无任何错误输出，易误判为代码错误 | 需把 `C:\Qt\Tools\mingw1310_64\bin` 加入 PATH | D | 已规避（构建命令固定带 PATH） |
| 6 | CMake 生成器参数含空格易被拆开 | `-G MinGW Makefiles` 未加引号 | 配置退出 1，报多余路径 | 必须整体作为一个参数传入 | D | 已规避 |
| 7 | 音频格式与边界场景覆盖不全 | 导入 `.flac`/`.m4a`/超长文件；播放前或播放中移动/删除磁盘文件；无音频输出设备 | 可能解码失败、进度异常或无提示 | 自动化只覆盖 `.wav`/`.mp3`；损坏文件已覆盖（单次提示）；上述场景未单独验证 | D | 未覆盖（验收记录已声明） |
| 8 | 不可 seek 媒体的 UI 禁用未用真实样本验证 | 播放一个天然不可 seek 的媒体 | 无法证明"禁用 + 合理错误"在真实媒体上成立 | `seekable` 联动逻辑已随 D-F02-1 修复正确；但缺少真实不可 seek 样本 | D | 部分覆盖 |
| 9 | D-T08/D-T09/D-T10 未本轮复跑 | — | 设置写失败回滚、下一轮默认联动、自然完成播放提示音无本轮数据 | 本轮未改 SettingsService/CompletionSound；依赖 B 的 FocusEngine 合并后可一次联测 | D/B | 待联测 |
| 10 | 异机部署未执行 | — | 交付清单"另一台未装 Qt 的电脑运行"未满足 | 无第二台机器；已完成 `deploy.ps1` 核对（Kit 路径、Qt6Sql、qsqlite 驱动、windeployqt 两次依赖扫描）与 Release 打包 | D | 待执行（已登记） |
| 11 | B/C 分支落后 main 且未合并 | `git rev-list` 对比 | 组合副本里 B 源码未含 A 的 MinGW 导出修复，合并时可能需人工处理 | 本副本实测可编译运行；正式合并由 B/C 自行 rebase | B/C | 待处理 |

## 备注

- 问题 1 是当前最大的外部阻塞：B 合并后应删除本文件的第 1、2 条，并把 `D_ACCEPTANCE.md` 中"Live 组合副本"改为"main 实测"。
- 问题 3、4 是本次 Live 验收暴露的真实缺陷，均已带回归用例；不要在没有 `d_f02_*` 两条用例的情况下关闭。
- 历史截图 `D_UI_live_blocked.png`、`D_UI_demo_mock.png`（2026-11-27）只作历史留档，不能当作当前 Live 证据。
