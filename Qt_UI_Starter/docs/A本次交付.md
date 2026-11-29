# A队长功能增量交付

本次在原 Qt_UI_Starter 中继续实现 A 的总览、公共 UI、服务装配、结算协调、启动恢复与退出逻辑。B/C/D 的页面、业务类和测试目录保持原样。原有 FG-API-1.0 方法签名和业务值类型保持一致。

## 总览与公共界面

首页通过 AppServices 读取 StatisticsSnapshot、todayTasks 和 PetSnapshot，显示本地日期、今日有效专注、全量任务完成比例、金币、布丁等级、累计经验、心情和对应等级 PNG。今日任务最多展示三项，支持完成与恢复；保存失败恢复原勾选并给出一条错误提示。查询失败显示错误与重试入口，空列表显示空态。

新增任务继续打开 B 的同一个 TaskEditDialog；25/50 分钟入口只预选，查看任务、统计、宠物和音乐只导航。页面和服务实例持续复用。

公共 UI 提供 BaseCard、MetricCard、长标题省略、Toast、计时环、七日柱状图、确认和结果框。Toast 3600ms 后自动隐藏；演示或正式模式标识固定在 Header。柱状图以分钟显示刻度，零数据保留基线。侧栏与页面间距根据客户区大小切换紧凑布局。

Windows 共享库采用 FG_UI_EXPORT 导入导出标记，保证应用和独立测试能连接共享库中的 Qt 信号；CMake 只为 fg_ui 定义 FG_UI_BUILD。成员现有抽象端口信号无需重复声明。

## 服务与生命周期

AppServices 继续只转发业务请求。成功事件触发排队刷新并合并同一轮事件；计时 tick 只更新专注计时区域。完成通知按 sessionId 去重，已结算旧记录不会重复弹新到账。升级通知要求 newlyApplied 且等级实际提高。

CompletionCoordinator 在读取到 Completed 会话后才请求 C 结算；先调用 B 的状态应用方法，再发布结果。SaveFailed 重试只调用 B 的原记录保存，后续由 completionPersisted 接入 C。同步重试失败由调用界面显示一次；恢复待结算记录时会继续处理其余记录，并汇总一条失败通知。

Live 装配顺序已接入真实类：创建数据目录 → SettingsService.load → Repository.open → recoverInterruptedSessions → 其余 B/C/D 服务 → Coordinator → AppServices → 音乐清单恢复 → Pending 补偿。设置、打开库和恢复失败会终止该次 Live 初始化并释放已创建对象。奖励待结算保留已保存记录并允许进入程序重试。

在进入 Focus 时，MainWindow 的新增 pageActivated 信号由 main 连接到 AppComposition::retryPendingCompletions。它们是 A 内部装配入口，不改变已有业务端口。退出时按依赖的反序释放服务，关闭同一个 Repository；主窗口在服务释放前销毁。

## 关闭窗口

Running 或 Paused 时使用统一确认框。取消保留当前会话；确认只有放弃保存成功才关闭，失败留在确认框。确认期间若会话已经自然结束并保存，不再将其改写成放弃。SaveFailed 先重试保存，失败保留窗口；RewardPending 已保存，可正常关闭并在下次恢复。

当前位于 Focus 且没有其他模态框时显示完成结果；位于其他页面或已有模态框时显示轻提示。结果关闭后只准备下一轮，不自动开始。

## 联调与证据

本次回归使用 A 的接口测试替身验证快照、顺序、失败分支和通知。日常程序仍默认 Demo。本次只合入 A；B/C/D 的真实业务实现通过各自分支和 PR 接入，合入后共同执行真实 SQLite、专注自然完成、奖励流水和音频的 Live 联调。

证据统一存放于本机 `day1整体框架/02_Local/A专项验收`。本次增量上传包提供同名路径覆盖文件，不包含 B/C/D 文件、构建缓存、数据库或本地音频。上传后以已有仓库中的新提交 SHA 为这次基线。

共享库导出方式参照 [Qt 官方共享库说明](https://doc.qt.io/qt-6/sharedlibrary.html)。
