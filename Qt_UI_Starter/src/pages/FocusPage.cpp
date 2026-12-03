#include "FocusPage.h"
#include "ui/ConfirmDialog.h"

namespace fg {
FocusPage::FocusPage(AppServices& services, QWidget* parent)
    : LayoutPage(services, "focus", parent)
{
    connect(this, &LayoutPage::actionRequested, this, [this](const QString& action) {
        if (action == QStringLiteral("mode.25") || action == QStringLiteral("mode.50")
            || action == QStringLiteral("mode.rest")) {
            FocusConfig config = services_.focus().config;
            config.minutes = action == QStringLiteral("mode.rest")
                                 ? services_.preferences().defaultRestMinutes
                                 : action.mid(5).toInt();
            config.mode = action == QStringLiteral("mode.rest") ? FocusMode::Rest : FocusMode::Focus;
            config.durationSource = DurationSource::ExplicitSelection;
            showResult(services_.configureFocus(config));
            refreshTimerOnly(services_.focus());
        } else if (action == QStringLiteral("mode.custom")) {
            if (auto custom = qobject_cast<QComboBox*>(component("focus.customMinutes"))) {
                auto config = services_.focus().config;
                config.mode = FocusMode::Custom;
                config.minutes = custom->currentText().toInt();
                config.durationSource = DurationSource::ExplicitSelection;
                showResult(services_.configureFocus(config));
                refreshTimerOnly(services_.focus());
            }
        } else if (action == QStringLiteral("focus.start")) {
            const auto result = services_.startFocus();
            showResult({result.ok, result.error});
        } else if (action == QStringLiteral("focus.pause")) {
            const auto snapshot = services_.focus();
            if (snapshot.sessionId)
                showResult(services_.pauseFocus(*snapshot.sessionId));
        } else if (action == QStringLiteral("focus.resume")) {
            const auto snapshot = services_.focus();
            if (snapshot.sessionId)
                showResult(services_.resumeFocus(*snapshot.sessionId));
        } else if (action == QStringLiteral("focus.abandon")) {
            const auto snapshot = services_.focus();
            if (!snapshot.sessionId)
                return;
            ConfirmDialog dialog(QStringLiteral("放弃专注"),
                                 QStringLiteral("是否放弃本轮专注？确认后不保留本轮记录，也不发放金币。"),
                                 QStringLiteral("是"), this);
            dialog.setCancelText(QStringLiteral("否"));
            dialog.setCommitAction([this, id = *snapshot.sessionId] {
                const auto current = services_.focus();
                if (current.state == FocusState::Idle && !current.sessionId)
                    return OperationResult{true, {}};
                if (current.sessionId != id)
                    return OperationResult{false, {AppErrorCode::StaleSession,
                                           QStringLiteral("会话已改变，请重新确认"), {}}};
                // A completed record is never overwritten by an older confirmation.
                if (current.state == FocusState::Completed
                    || current.state == FocusState::RewardPending)
                    return OperationResult{true, {}};
                return services_.abandonFocus(id);
            });
            dialog.exec();
        } else if (action == QStringLiteral("focus.retry")) {
            const auto snapshot = services_.focus();
            if (snapshot.sessionId)
                showResult(services_.retryFocusCompletion(*snapshot.sessionId));
        } else if (action == QStringLiteral("nav.statistics")) {
            emit statisticsRequested();
        }
    });

    connect(qobject_cast<QComboBox*>(component("focus.customMinutes")),
            &QComboBox::currentIndexChanged, this, [this](int) {
                auto combo = qobject_cast<QComboBox*>(component("focus.customMinutes"));
                FocusConfig config = services_.focus().config;
                config.mode = FocusMode::Custom;
                config.minutes = combo->currentText().toInt();
                config.durationSource = DurationSource::ExplicitSelection;
                showResult(services_.configureFocus(config));
                refreshTimerOnly(services_.focus());
            });
    connect(qobject_cast<QComboBox*>(component("focus.task")),
            &QComboBox::currentIndexChanged, this, [this](int index) {
                auto combo = qobject_cast<QComboBox*>(component("focus.task"));
                if (index < 0)
                    return;
                if (index == 0) {
                    auto config = services_.focus().config;
                    config.taskId.reset();
                    showResult(services_.configureFocus(config));
                    return;
                }
                const auto id = combo->itemData(index).toLongLong();
                showResult(services_.preselectFocusTask(id));
            });
    auto history=component("focus.historyRows");
    auto historyLayout=qobject_cast<QVBoxLayout*>(component("focus.todayHistory")->layout());
    historyLayout->removeWidget(history);auto historyScroll=new QScrollArea;
    historyScroll->setObjectName("focus_historyScroll");historyScroll->setFrameShape(QFrame::NoFrame);historyScroll->setWidgetResizable(true);historyScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);historyScroll->setMinimumHeight(150);historyScroll->setMaximumHeight(300);historyScroll->setWidget(history);historyLayout->insertWidget(1,historyScroll,1);
    refresh();
}

void FocusPage::refresh()
{
    refreshView();
    refreshTodayHistory();
    auto taskCombo = qobject_cast<QComboBox*>(component("focus.task"));
    if (taskCombo) {
        const auto current = services_.focus().config.taskId;
        QSignalBlocker blocker(taskCombo);
        taskCombo->clear();
        taskCombo->addItem(QStringLiteral("不关联任务"));
        const auto result = services_.listTasks(TaskFilter{});
        if (result.ok) {
            for (const auto& task : result.value) {
                if (task.completed || task.deleted)
                    continue;
                taskCombo->addItem(task.title, task.id);
            }
        }
        if (current) {
            const auto index = taskCombo->findData(*current);
            taskCombo->setCurrentIndex(index >= 0 ? index : 0);
        }
    }
    refreshTimerOnly(services_.focus());
}

void FocusPage::refreshTimerOnly(fg::FocusSnapshot snapshot)
{
    if (snapshot.state == FocusState::Idle || snapshot.state == FocusState::RewardPending
        || snapshot.state == FocusState::Completed)
        refreshTodayHistory();
    if (auto task = qobject_cast<QComboBox*>(component("focus.task"))) {
        QSignalBlocker blocker(task);
        int index = snapshot.config.taskId ? task->findData(*snapshot.config.taskId) : 0;
        if (index < 0 && snapshot.config.taskId) {
            const auto stored = services_.task(*snapshot.config.taskId);
            const auto title = !snapshot.taskTitleSnapshot.isEmpty()
                ? snapshot.taskTitleSnapshot
                : stored.ok && stored.value ? stored.value->title : QStringLiteral("关联任务");
            task->addItem(title, *snapshot.config.taskId);
            index = task->count() - 1;
        }
        task->setCurrentIndex(index >= 0 ? index : 0);
    }
    if (auto custom = qobject_cast<QComboBox*>(component("focus.customMinutes"))) {
        QSignalBlocker blocker(custom);
        if (snapshot.config.mode == FocusMode::Custom)
            custom->setCurrentText(QString::number(snapshot.config.minutes));
        custom->setVisible(snapshot.config.mode == FocusMode::Custom);
    }
    if (auto rest = qobject_cast<QPushButton*>(component("focus.rest")))
        rest->setText(QStringLiteral("休息 %1 分钟").arg(
            snapshot.config.mode == FocusMode::Rest ? snapshot.config.minutes
                                                   : services_.preferences().defaultRestMinutes));
    for (auto ring : findChildren<TimerRing*>())
        ring->setSnapshot(snapshot);
    if (auto reward = qobject_cast<QLabel*>(component("focus.rewardValue")))
        reward->setText(QStringLiteral("%1 金币")
                            .arg(snapshot.config.mode == FocusMode::Rest
                                     ? 0
                                     : snapshot.config.minutes / 5 * 4));

    const QStringList ids = {QStringLiteral("focus.start"), QStringLiteral("focus.pause"),
                             QStringLiteral("focus.resume"), QStringLiteral("focus.abandon")};
    for (int i = 0; i < ids.size(); ++i) {
        if (auto widget = component(ids[i])) {
            const bool enabled = i == 0 ? snapshot.state == FocusState::Idle
                              : i == 1 ? snapshot.state == FocusState::Running
                              : i == 2 ? snapshot.state == FocusState::Paused
                                        : snapshot.state == FocusState::Running
                                              || snapshot.state == FocusState::Paused
                                              || snapshot.state == FocusState::SaveFailed;
            widget->setEnabled(enabled);
        }
    }
    const bool saveFailed = snapshot.state == FocusState::SaveFailed;
    const bool rewardPending = snapshot.state == FocusState::RewardPending;
    if (auto retry = qobject_cast<QPushButton*>(component("focus.retry"))) {
        retry->setEnabled(saveFailed || rewardPending);
        retry->setText(rewardPending ? QStringLiteral("重试结算") : QStringLiteral("重试保存"));
    }
    if (auto error = qobject_cast<QLabel*>(component("focus.error")))
        error->setText(rewardPending ? QStringLiteral("专注已保存，奖励待结算。请重试结算。")
                                    : QStringLiteral("专注记录保存失败，请重试保存。"));
    if (auto errorRow = component("focus.errorRow"))
        errorRow->setVisible(saveFailed || rewardPending);
    const bool planEditable = snapshot.state == FocusState::Idle
                              || snapshot.state == FocusState::Completed;
    for (const QString& id : {QStringLiteral("focus.mode25"), QStringLiteral("focus.mode50"),
                              QStringLiteral("focus.custom"), QStringLiteral("focus.rest"),
                              QStringLiteral("focus.customMinutes"), QStringLiteral("focus.task")}) {
        if (auto widget = component(id))
            widget->setEnabled(planEditable);
    }
    if (auto label = qobject_cast<QLabel*>(component("focus.state"))) {
        label->setText(snapshot.state == FocusState::Idle
                           ? QStringLiteral("待开始")
                           : snapshot.state == FocusState::Running
                               ? QStringLiteral("专注中")
                               : snapshot.state == FocusState::Paused
                                   ? QStringLiteral("已暂停")
                                   : snapshot.state == FocusState::SaveFailed
                                       ? QStringLiteral("保存失败")
                                       : rewardPending ? QStringLiteral("待结算")
                                                       : QStringLiteral("已完成"));
    }
}

void FocusPage::refreshTodayHistory()
{
    auto container = component("focus.historyRows");
    if (!container || !container->layout())
        return;
    while (auto item = container->layout()->takeAt(0)) {
        if (auto widget = item->widget()){widget->hide();widget->deleteLater();}
        delete item;
    }
    const auto result = services_.statistics();
    if (!result.ok) {
        auto error = new QLabel(result.error.message, container);
        error->setProperty("role", "error");
        error->setWordWrap(true);
        container->layout()->addWidget(error);
        return;
    }
    container->layout()->setAlignment(Qt::AlignTop);
    bool hasHistory = false;
    for (const auto& entry : result.value.history) {
        const auto& session = entry.session;
        if (session.endedLocalDate != QDate::currentDate())
            continue;
        hasHistory = true;
        auto row=createFocusHistoryItem(entry,"focus_history_",container);
        container->layout()->addWidget(row);
    }
    if (!hasHistory) {
        auto empty = new StateView(container);
        empty->setState(":/fg/UI_ASSETS/states/state_empty_history.svg",
                        QStringLiteral("今天还没有专注记录"));
        container->layout()->addWidget(empty);
    }
}
}
