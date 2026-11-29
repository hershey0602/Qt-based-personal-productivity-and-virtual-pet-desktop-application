#include "DashboardPage.h"

namespace fg {
DashboardPage::DashboardPage(AppServices& services, QWidget* parent)
    : LayoutPage(services, "dashboard", parent) {
    connect(this, &LayoutPage::actionRequested, this, [this](const QString& action) {
        if (action == "task.add") emit newTaskRequested();
        else if (action == "quick.25" || action == "quick.50") emit focusPresetRequested(action.mid(6).toInt());
        else if (action == "nav.statistics") emit statisticsRequested();
        else if (action == "nav.tasks") emit navigationRequested(PageId::Tasks);
        else if (action == "nav.pet") emit navigationRequested(PageId::Pet);
        else if (action == "nav.music") emit navigationRequested(PageId::Music);
    });
    date_ = new QLabel;
    date_->setObjectName("dashboard_date");
    date_->setProperty("role", "muted");
    date_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    if (auto row = qobject_cast<QBoxLayout*>(component("dashboard.title")->layout())) row->addWidget(date_);
    auto dayCheck = new QTimer(this);
    dayCheck->setInterval(30000);
    connect(dayCheck, &QTimer::timeout, this, [this] {
        if (renderedDate_ != QDate::currentDate()) refresh();
    });
    dayCheck->start();
    refresh();
}

void DashboardPage::setLabel(const QString& id, const QString& text) {
    if (auto label = qobject_cast<QLabel*>(component(id))) label->setText(text);
}

void DashboardPage::renderTasks(const Result<QVector<Task>>& result) {
    auto list = qobject_cast<QVBoxLayout*>(component("dashboard.todayList")->layout());
    while (auto item = list->takeAt(0)) {
        if (item->widget()) { item->widget()->hide(); item->widget()->deleteLater(); }
        delete item;
    }
    if (!result.ok || result.value.isEmpty()) {
        auto state = new StateView;
        state->setObjectName("dashboard_todayState");
        state->setState(result.ok ? ":/fg/UI_ASSETS/states/state_empty_tasks.svg" : ":/fg/UI_ASSETS/states/state_error.svg",
                        result.ok ? QStringLiteral("今天还没有截止任务") : result.error.message);
        list->addWidget(state);
        if (!result.ok) {
            auto retry = createButton("dashboard.retryTasks", QStringLiteral("重新读取"), ButtonRole::Quiet);
            list->addWidget(retry);
            connect(retry, &QPushButton::clicked, this, &DashboardPage::refresh);
        }
        return;
    }
    int count = 0;
    for (const auto& task : result.value) {
        if (task.deleted) continue;
        if (++count > 3) break;
        auto row = new QFrame;
        row->setObjectName(QString("dashboard_row%1").arg(task.id));
        row->setProperty("role", task.completed ? "taskDone" : "taskRow");
        auto line = new QHBoxLayout(row);
        line->setContentsMargins(12, 10, 12, 10);
        auto check = new QCheckBox;
        check->setObjectName(QString("dashboard_row%1_check").arg(task.id));
        check->setAccessibleName(QStringLiteral("完成或恢复任务：") + task.title);
        check->setChecked(task.completed);
        line->addWidget(check);
        auto title = new ElidedLabel(task.title);
        title->setObjectName(QString("dashboard_row%1_title").arg(task.id));
        auto font = title->font(); font.setPixelSize(13); font.setBold(true); title->setFont(font);
        line->addWidget(title, 1);
        if (task.dueAtUtc) {
            auto due = new QLabel(task.dueAtUtc->toLocalTime().toString("HH:mm"));
            due->setProperty("role", "muted"); line->addWidget(due);
        }
        list->addWidget(row);
        connect(check, &QCheckBox::toggled, this, [this, check, id = task.id](bool completed) {
            check->setEnabled(false);
            const auto result = services_.setTaskDone(id, completed);
            if (!result.ok) {
                QSignalBlocker blocker(check); check->setChecked(!completed);
                emit services_.notice(result.error.message, NoticeLevel::Error);
            }
            check->setEnabled(true);
        });
    }
}

void DashboardPage::refresh() {
    renderedDate_ = QDate::currentDate();
    date_->setText(QLocale(QLocale::Chinese).toString(renderedDate_, QStringLiteral("yyyy年M月d日 dddd")));
    const auto statistics = services_.statistics();
    if (statistics.ok) {
        const auto& data = statistics.value;
        setLabel("dashboard.metric1.value", QStringLiteral("%1 分钟").arg(data.todaySeconds / 60));
        setLabel("dashboard.metric2.value", data.tasks.total == 0 ? QStringLiteral("暂无任务")
                    : QString("%1 / %2").arg(data.tasks.completed).arg(data.tasks.total));
        if (auto chart = qobject_cast<WeekBarChart*>(component("dashboard.chart"))) chart->setDays(data.last7Days);
    } else {
        setLabel("dashboard.metric1.value", QStringLiteral("读取失败"));
        setLabel("dashboard.metric2.value", QStringLiteral("读取失败"));
        if (auto chart = qobject_cast<WeekBarChart*>(component("dashboard.chart"))) chart->setDays({});
    }
    const auto pet = services_.pet();
    if (pet.ok) {
        const auto& data = pet.value;
        setLabel("dashboard.metric3.value", QStringLiteral("%1 金币").arg(data.coins));
        setLabel("dashboard.petCoins", QStringLiteral("%1 金币").arg(data.coins));
        setLabel("dashboard.petStatus", QStringLiteral("Lv.%1 · 心情 %2 · 累计 %3 EXP%4")
                 .arg(data.level).arg(data.mood).arg(data.cumulativeExp)
                 .arg(data.level >= 3 ? QStringLiteral(" · 已满级") : QString()));
        if (auto art = qobject_cast<QLabel*>(component("dashboard.petArt")))
            art->setPixmap(QIcon(QString(":/fg/UI_ASSETS/pets/pet_buding_lv%1.png").arg(qBound(1, data.level, 3))).pixmap(160, 155));
    } else {
        setLabel("dashboard.metric3.value", QStringLiteral("读取失败"));
        setLabel("dashboard.petCoins", QStringLiteral("读取失败"));
        setLabel("dashboard.petStatus", pet.error.message);
    }
    renderTasks(services_.todayTasks());
}
}
