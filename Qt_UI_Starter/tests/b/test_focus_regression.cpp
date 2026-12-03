#include <QtTest>
#include <QSqlQuery>
#include <QProcess>

#include "MainWindow.h"
#include "mocks/MockPorts.h"
#include "pages/FocusPage.h"
#include "pages/StatisticsPage.h"
#include "pages/TaskPage.h"
#include "services/FocusEngine.h"
#include "services/Repository.h"
#include "services/StatisticsService.h"
#include "services/TaskManager.h"
#include "ui/ConfirmDialog.h"
#include "ui/TaskEditDialog.h"

namespace fg {
namespace {
AppError injectedError()
{
    return {AppErrorCode::Persistence, QStringLiteral("受控写入失败"), QStringLiteral("test injection")};
}

class FaultRepository : public Repository {
public:
    bool failCompletion = false, failAbandon = false, failTask = false;
    int completionAttempts = 0, abandonAttempts = 0;
    OperationResult completeSession(const CompletionWrite& write) override
    {
        ++completionAttempts;
        return failCompletion ? OperationResult{false, injectedError()}
                              : Repository::completeSession(write);
    }
    OperationResult abandonSession(const AbandonWrite& write) override
    {
        ++abandonAttempts;
        return failAbandon ? OperationResult{false, injectedError()}
                           : Repository::abandonSession(write);
    }
    Result<Task> createTask(const TaskDraft& draft) override
    {
        return failTask ? Result<Task>{false, {}, injectedError()} : Repository::createTask(draft);
    }
    Result<Task> updateTask(TaskId id, const TaskDraft& draft) override
    {
        return failTask ? Result<Task>{false, {}, injectedError()}
                        : Repository::updateTask(id, draft);
    }
    OperationResult setTaskDone(TaskId id, bool done) override
    {
        return failTask ? OperationResult{false, injectedError()} : Repository::setTaskDone(id, done);
    }
    OperationResult softDeleteTask(TaskId id) override
    {
        return failTask ? OperationResult{false, injectedError()} : Repository::softDeleteTask(id);
    }
};

class TestSettings : public MockSettingsService {
public:
    Preferences values;
    Preferences preferences() const override { return values; }
    OperationResult savePreferences(const Preferences& p) override
    {
        values = p;
        emit preferencesChanged(p);
        return {true, {}};
    }
};

// Real persistence and atomic transactions; only C's settlement request is controlled.
class TestRewards : public MockRewardService {
public:
    explicit TestRewards(IRepository& r) : repository(r) {}
    IRepository& repository;
    bool fail = false;
    int attempts = 0;
    Result<SettlementReceipt> settleCompletedSession(const SessionId& id) override
    {
        ++attempts;
        if (fail) return {false, {}, injectedError()};
        const auto row = repository.session(id);
        if (!row.ok || !row.value) return {false, {}, injectedError()};
        return repository.creditRewardAtomically({id, row.value->plannedSeconds / 300 * 4});
    }
};

struct Fixture {
    QTemporaryDir directory;
    FaultRepository repository;
    TestSettings settings;
    TaskManager tasks{repository};
    StatisticsService statistics{repository};
    FocusEngine focus{repository, settings};
    TestRewards rewards{repository};
    MockPetManager pet;
    MockMusicController music;
    CompletionCoordinator coordinator{focus, rewards, repository};
    AppServices services{tasks, statistics, focus, pet, settings, music, coordinator, ModelMode::Live};
    OperationResult opened = repository.open(directory.filePath("test.sqlite"));

    int count(const QString& table)
    {
        for (const auto& name : QSqlDatabase::connectionNames()) {
            auto db = QSqlDatabase::database(name);
            if (db.databaseName() != directory.filePath("test.sqlite")) continue;
            QSqlQuery query(db);
            if (query.exec("SELECT COUNT(*) FROM " + table) && query.next())
                return query.value(0).toInt();
        }
        return -1;
    }
};
}

class FocusRegressionTests : public QObject {
    Q_OBJECT
    static void reachEnd(FocusEngine& engine)
    {
        // Boundary fixture only. Production durations and the UI have no fast-forward path.
        engine.accumulatedMs_ = engine.snapshot_.plannedSeconds * 1000;
        engine.elapsed_.restart();
        engine.onTick();
    }
    static void dismissMessage()
    {
        QTimer::singleShot(0, [] {
            if (auto box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
                box->accept();
        });
    }
private slots:
    void initTestCase()
    {
        registerMetaTypes();
        const auto crashPath = qEnvironmentVariable("FG_B_CRASH_DB");
        if (!crashPath.isEmpty()) {
            Repository repository; QVERIFY(repository.open(crashPath).ok);
            TestSettings settings; FocusEngine engine(repository, settings);
            const auto started = engine.start(); QVERIFY(started.ok);
            if (qEnvironmentVariableIsSet("FG_B_CRASH_PAUSED"))
                QVERIFY(engine.pause(started.value).ok);
            QFile marker(crashPath + ".ready");
            QVERIFY(marker.open(QIODevice::WriteOnly));
            QVERIFY(marker.write(started.value.toUtf8()) > 0);
            marker.close();
            qInfo().noquote() << "CRASH_FIXTURE_READY" << started.value;
            QTest::qWait(60000);
            QFAIL("Parent did not terminate the isolated crash fixture");
        }
        QFile stylesheet(":/fg/main.qss");
        QVERIFY(stylesheet.open(QIODevice::ReadOnly));
        qApp->setStyleSheet(QString::fromUtf8(stylesheet.readAll()));
        QFont font("Microsoft YaHei"); font.setPixelSize(14); qApp->setFont(font);
    }
    void freeFocus_data()
    {
        QTest::addColumn<int>("mode");
        QTest::addColumn<int>("minutes");
        QTest::newRow("Focus25") << int(FocusMode::Focus) << 25;
        QTest::newRow("Focus50") << int(FocusMode::Focus) << 50;
        QTest::newRow("Custom15") << int(FocusMode::Custom) << 15;
        QTest::newRow("Custom90") << int(FocusMode::Custom) << 90;
    }
    void freeFocus()
    {
        QFETCH(int, mode); QFETCH(int, minutes);
        Fixture f; QVERIFY(f.opened.ok);
        FocusConfig config; config.mode = FocusMode(mode); config.minutes = minutes;
        QVERIFY(f.focus.configure(config).ok);
        const auto start = f.focus.start();
        QVERIFY2(start.ok, qPrintable(start.error.diagnostic));
        QVERIFY(!start.value.isEmpty());
        QCOMPARE(f.focus.snapshot().sessionId.value(), start.value);
        const auto row = f.repository.session(start.value);
        QVERIFY(row.ok && row.value);
        QVERIFY(!row.value->taskId);
        QVERIFY(row.value->taskTitleSnapshot.isEmpty());
        QCOMPARE(row.value->status, SessionStatus::Running);
        QCOMPARE(f.count("sessions"), 1);
        reachEnd(f.focus);
        QCOMPARE(f.focus.snapshot().state, FocusState::Completed);
        QCOMPARE(f.repository.petSnapshot().value.coins, Coins(minutes / 5 * 4));
        QCOMPARE(f.count("coin_ledger"), 1);
    }
    void repositoryNormalizesNullTitleAndPreservesAssociatedSnapshot()
    {
        Fixture f; QVERIFY(f.opened.ok);
        FocusSession row; row.sessionId = "null-title";
        row.startedAtUtc = row.updatedAtUtc = QDateTime::currentDateTimeUtc();
        QVERIFY(row.taskTitleSnapshot.isNull());
        QVERIFY(f.repository.insertRunningSession(row).ok);
        QVERIFY(f.repository.session(row.sessionId).value->taskTitleSnapshot.isEmpty());
        TaskDraft draft; draft.title = QStringLiteral("原始标题");
        const auto task = f.tasks.saveTask(draft, std::nullopt); QVERIFY(task.ok);
        FocusConfig config; config.taskId = task.value.id;
        QVERIFY(f.focus.configure(config).ok);
        const auto start = f.focus.start(); QVERIFY(start.ok);
        draft.title = QStringLiteral("修改后标题");
        QVERIFY(f.tasks.saveTask(draft, task.value.id).ok);
        QVERIFY(f.tasks.setTaskDone(task.value.id, true).ok);
        QVERIFY(f.tasks.softDeleteTask(task.value.id).ok);
        QCOMPARE(f.focus.snapshot().taskTitleSnapshot, QStringLiteral("原始标题"));
        QCOMPARE(f.repository.session(start.value).value->taskTitleSnapshot, QStringLiteral("原始标题"));
        QVERIFY(f.focus.abandon(start.value).ok);
    }
    void rest_data()
    {
        QTest::addColumn<int>("minutes");
        QTest::newRow("Rest5") << 5;
        QTest::newRow("Rest10") << 10;
    }
    void rest()
    {
        QFETCH(int, minutes);
        Fixture f; QVERIFY(f.opened.ok);
        FocusConfig config; config.mode = FocusMode::Rest; config.minutes = minutes;
        QVERIFY(f.focus.configure(config).ok);
        QSignalSpy persisted(&f.focus, &IFocusEngine::completionPersisted);
        QSignalSpy ended(&f.focus, &IFocusEngine::restFinished);
        const auto first = f.focus.start(); QVERIFY(first.ok && !first.value.isEmpty());
        QCOMPARE(f.focus.snapshot().sessionId.value(), first.value);
        QTest::qWait(120);
        QVERIFY(f.focus.pause(first.value).ok);
        const auto milliseconds = f.focus.accumulatedMs_;
        QVERIFY(milliseconds >= 100);
        const auto paused = f.focus.snapshot().remainingSeconds;
        QTest::qWait(120);
        QCOMPARE(f.focus.snapshot().remainingSeconds, paused);
        QVERIFY(f.focus.resume(first.value).ok);
        QCOMPARE(f.focus.snapshot().sessionId.value(), first.value);
        QVERIFY(f.focus.abandon(first.value).ok);
        QVERIFY(!f.focus.snapshot().sessionId);
        const auto second = f.focus.start(); QVERIFY(second.ok && second.value != first.value);
        QVERIFY(!f.focus.pause(first.value).ok);
        QVERIFY(!f.focus.abandon(first.value).ok);
        reachEnd(f.focus);
        QCOMPARE(f.focus.snapshot().state, FocusState::Idle);
        QVERIFY(!f.focus.snapshot().sessionId);
        QCOMPARE(ended.count(), 1);
        QCOMPARE(persisted.count(), 0);
        QCOMPARE(f.count("sessions"), 0);
        QCOMPARE(f.count("coin_ledger"), 0);
        QCOMPARE(f.statistics.statistics().value.totalSeconds, qint64(0));
    }
    void customSelectionAndLockedRendering()
    {
        Fixture f; QVERIFY(f.opened.ok);
        FocusPage page(f.services);
        connect(&f.services, &AppServices::focusChanged, &page, &FocusPage::refreshTimerOnly);
        auto combo = qobject_cast<QComboBox*>(page.component("focus.customMinutes")); QVERIFY(combo);
        QCOMPARE(combo->currentText(), QStringLiteral("15"));
        emit page.actionRequested("mode.custom");
        QCOMPARE(f.focus.snapshot().config.mode, FocusMode::Custom);
        QCOMPARE(f.focus.snapshot().plannedSeconds, 900);
        QCOMPARE(qobject_cast<QLabel*>(page.component("focus.rewardValue"))->text(), QStringLiteral("12 金币"));
        combo->setCurrentText("20"); QCOMPARE(f.focus.snapshot().plannedSeconds, 1200);
        combo->setCurrentText("90"); QCOMPARE(f.focus.snapshot().plannedSeconds, 5400);
        const auto started = f.focus.start(); QVERIFY(started.ok);
        QVERIFY(!combo->isEnabled());
        QVERIFY(!page.component("focus.mode25")->isEnabled());
        dismissMessage();
        combo->setCurrentText("20");
        QCOMPARE(combo->currentText(), QStringLiteral("90"));
        QCOMPARE(f.focus.snapshot().plannedSeconds, 5400);
        QVERIFY(f.focus.pause(started.value).ok);
        dismissMessage();
        emit page.actionRequested("mode.25");
        QCOMPARE(f.focus.snapshot().config.mode, FocusMode::Custom);
        QCOMPARE(f.focus.snapshot().sessionId.value(), started.value);
    }
    void saveAndSettlementRetryKeepIdentityAndSingleNotice()
    {
        Fixture f; QVERIFY(f.opened.ok);
        f.repository.failCompletion = true; f.rewards.fail = true;
        QSignalSpy errors(&f.focus, &IFocusEngine::errorOccurred);
        QSignalSpy notices(&f.services, &AppServices::notice);
        QSignalSpy completed(&f.services, &AppServices::focusCompleted);
        const auto start = f.focus.start(); QVERIFY(start.ok);
        reachEnd(f.focus);
        QCOMPARE(f.focus.snapshot().state, FocusState::SaveFailed);
        QCOMPARE(errors.count(), 1); QCOMPARE(notices.count(), 1);
        QCOMPARE(f.rewards.attempts, 0); QCOMPARE(f.count("coin_ledger"), 0);
        // Controlled cross-midnight retry: freeze the first end date before saving.
        const QDate date = QDate::currentDate().addDays(-1);
        f.focus.pendingCompletion_.endedAtUtc = QDateTime(date, QTime(23, 59), QTimeZone::LocalTime).toUTC();
        f.focus.pendingCompletion_.endedLocalDate = date;
        const auto ended = f.focus.pendingCompletion_.endedAtUtc;
        QVERIFY(!f.services.retryFocusCompletion(start.value).ok);
        QCOMPARE(errors.count(), 1); QCOMPARE(notices.count(), 1);
        f.repository.failCompletion = false;
        QVERIFY(f.services.retryFocusCompletion(start.value).ok);
        QCOMPARE(f.focus.snapshot().state, FocusState::RewardPending);
        QCOMPARE(notices.count(), 2); QCOMPARE(errors.count(), 1);
        FocusPage page(f.services);
        page.refreshTimerOnly(f.focus.snapshot());
        QVERIFY(page.component("focus.retry")->isEnabled());
        QVERIFY(!page.component("focus.errorRow")->isHidden());
        QCOMPARE(qobject_cast<QPushButton*>(page.component("focus.retry"))->text(), QStringLiteral("重试结算"));
        const int writes = f.repository.completionAttempts;
        QVERIFY(!f.services.retryFocusCompletion(start.value).ok);
        QCOMPARE(notices.count(), 2);
        QCOMPARE(f.repository.completionAttempts, writes);
        StatisticsPage statistics(f.services);
        auto status=statistics.findChild<QLabel*>("statistics_history_"+start.value+"_status");
        QVERIFY(status);QCOMPARE(status->text(),QStringLiteral("待结算"));
        QCOMPARE(f.statistics.statistics().value.totalSeconds, qint64(1500));
        f.rewards.fail = false;
        QVERIFY(f.services.retryFocusCompletion(start.value).ok);
        QVERIFY(f.services.retryFocusCompletion(start.value).ok);
        QCOMPARE(f.count("sessions"), 1); QCOMPARE(f.count("coin_ledger"), 1);
        QCOMPARE(completed.count(), 1);
        QCOMPARE(f.focus.snapshot().state, FocusState::Completed);
        QCOMPARE(f.repository.session(start.value).value->endedAtUtc.value(), ended);
        QCOMPARE(f.repository.session(start.value).value->endedLocalDate.value(), date);
        statistics.refresh();
        QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        status=statistics.findChild<QLabel*>("statistics_history_"+start.value+"_status");QVERIFY(status);QVERIFY(status->text().contains(QStringLiteral("已完成")));QVERIFY(status->text().contains(QStringLiteral("20 金币")));
    }
    void synchronousTaskFailuresDoNotEmitErrorsOrRefresh()
    {
        Fixture f; QVERIFY(f.opened.ok);
        QSignalSpy errors(&f.tasks, &ITaskService::errorOccurred);
        QSignalSpy changed(&f.services, &AppServices::dataChanged);
        TaskDraft draft; draft.title = "saved";
        const auto task = f.tasks.saveTask(draft, std::nullopt); QVERIFY(task.ok);
        changed.clear(); f.repository.failTask = true;
        QVERIFY(!f.tasks.saveTask(draft, std::nullopt).ok);
        draft.title = "Must not replace old value";
        QVERIFY(!f.tasks.saveTask(draft, task.value.id).ok);
        QVERIFY(!f.tasks.setTaskDone(task.value.id, true).ok);
        QVERIFY(!f.tasks.softDeleteTask(task.value.id).ok);
        QCOMPARE(errors.count(), 0); QCOMPARE(changed.count(), 0);
        QVERIFY(!f.repository.task(task.value.id).value->completed);
        QVERIFY(!f.repository.task(task.value.id).value->deleted);
        QCOMPARE(f.repository.task(task.value.id).value->title, QStringLiteral("saved"));
    }
    void abandonDialogFailureRetryAndCancel()
    {
        Fixture f; QVERIFY(f.opened.ok);
        FocusPage page(f.services);
        const auto start = f.focus.start(); QVERIFY(start.ok);
        f.repository.failAbandon = true;
        bool retained = false;
        QTimer::singleShot(0, [&] {
            auto dialog = qobject_cast<ConfirmDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            auto submit = dialog->findChild<QPushButton*>("confirm_submit"); QVERIFY(submit);
            submit->click();
            retained = dialog->isVisible() && f.focus.snapshot().state == FocusState::Running;
            f.repository.failAbandon = false;
            submit->click();
        });
        emit page.actionRequested("focus.abandon");
        QVERIFY(retained);
        QCOMPARE(f.focus.snapshot().state, FocusState::Idle);
        QVERIFY(!f.repository.session(start.value).value);
        QCOMPARE(f.count("coin_ledger"), 0);
        const auto next = f.focus.start(); QVERIFY(next.ok);
        QTimer::singleShot(0, [] { QApplication::activeModalWidget()->close(); });
        emit page.actionRequested("focus.abandon");
        QCOMPARE(f.focus.snapshot().sessionId.value(), next.value);
        QCOMPARE(f.focus.snapshot().state, FocusState::Running);
    }
    void confirmationCannotOverwriteNaturalCompletion_data()
    {
        QTest::addColumn<bool>("saveFails");
        QTest::addColumn<bool>("rewardFails");
        QTest::newRow("Completed") << false << false;
        QTest::newRow("Pending") << false << true;
        QTest::newRow("SaveFailed") << true << true;
    }
    void confirmationCannotOverwriteNaturalCompletion()
    {
        QFETCH(bool, saveFails); QFETCH(bool, rewardFails);
        Fixture f; QVERIFY(f.opened.ok);
        FocusPage page(f.services);
        const auto start = f.focus.start(); QVERIFY(start.ok);
        f.repository.failCompletion = saveFails; f.rewards.fail = rewardFails;
        QTimer::singleShot(0, [&] {
            auto dialog = qobject_cast<ConfirmDialog*>(QApplication::activeModalWidget()); QVERIFY(dialog);
            reachEnd(f.focus);
            f.repository.failCompletion = false;
            dialog->findChild<QPushButton*>("confirm_submit")->click();
        });
        emit page.actionRequested("focus.abandon");
        if(saveFails){QCOMPARE(f.repository.abandonAttempts,1);QVERIFY(!f.repository.session(start.value).value);QCOMPARE(f.focus.snapshot().state,FocusState::Idle);QCOMPARE(f.count("coin_ledger"),0);return;}
        QCOMPARE(f.repository.abandonAttempts, 0);
        const auto row = f.repository.session(start.value);
        QVERIFY(row.ok && row.value);
        QCOMPARE(row.value->status, SessionStatus::Completed);
        QCOMPARE(f.count("sessions"), 1);
        QCOMPARE(f.count("coin_ledger"), rewardFails ? 0 : 1);
        QCOMPARE(f.focus.snapshot().sessionId.value(), start.value);
    }
    void wholeRowSelectionAndIndependentActions()
    {
        Fixture f; QVERIFY(f.opened.ok);
        TaskDraft draft; draft.title = "Row title"; draft.note = "Read-only note";
        const auto saved = f.tasks.saveTask(draft, std::nullopt); QVERIFY(saved.ok);
        TaskPage page(f.services); page.resize(1100, 800); page.show();
        QSignalSpy edits(&page, &TaskPage::editTaskRequested);
        QSignalSpy deletes(&page, &TaskPage::deleteTaskRequested);
        QSignalSpy focuses(&page, &TaskPage::focusTaskRequested);
        auto row = [&] { return page.findChild<QFrame*>(QString("task_row_%1").arg(saved.value.id)); };
        auto clearSelection = [&] {
            page.selectTask(0);
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            QCoreApplication::processEvents();
        };
        auto hasNote = [&] {
            QCoreApplication::processEvents();
            for (auto label : page.component("tasks.fields")->findChildren<QLabel*>())
                if (label->text() == draft.note && !label->isHidden()) return true;
            return false;
        };
        QCoreApplication::processEvents();
        QTest::mouseClick(row(), Qt::LeftButton, Qt::NoModifier, QPoint(2, 2));
        QVERIFY(hasNote()); clearSelection();
        QTest::mouseClick(row()->findChild<QPushButton*>(QString("task_select_%1").arg(saved.value.id)), Qt::LeftButton);
        QVERIFY(hasNote()); clearSelection();
        auto meta = row()->findChild<QLabel*>(); QVERIFY(meta);
        // A real hit-test routes transparent metadata to its containing task row.
        QTest::mouseClick(row(), Qt::LeftButton, Qt::NoModifier, meta->mapTo(row(), meta->rect().center()));
        QVERIFY(hasNote());
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        auto button = [&](const QString& action) {
            return row()->findChild<QPushButton*>(QString("task_%1_%2").arg(action).arg(saved.value.id));
        };
        button("focus")->click(); QCOMPARE(focuses.count(), 1);
        button("delete")->click(); QCOMPARE(deletes.count(), 1);
        button("edit")->click(); QCOMPARE(edits.count(), 1);
        QVERIFY(f.tasks.setTaskDone(saved.value.id, true).ok); page.refresh();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QVERIFY(!button("focus")->isEnabled());
        QVERIFY(f.tasks.softDeleteTask(saved.value.id).ok); page.refresh();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QVERIFY(!hasNote());
        QCOMPARE(f.count("coin_ledger"), 0);
    }
    void unicodeValidationRestartAndFilters()
    {
        Fixture f; QVERIFY(f.opened.ok);
        TaskDraft draft;
        const QString emoji = QString::fromUcs4(U"\U0001F331");
        draft.title = emoji.repeated(100); draft.note = emoji.repeated(500);
        draft.dueAtUtc = QDateTime::currentDateTimeUtc().addDays(-1);
        draft.priority = TaskPriority::High;
        const auto first = f.tasks.saveTask(draft, std::nullopt); QVERIFY(first.ok);
        const auto created = first.value.createdAtUtc;
        draft.title += emoji; QVERIFY(!f.tasks.saveTask(draft, first.value.id).ok);
        draft.title = "   "; QVERIFY(!f.tasks.saveTask(draft, first.value.id).ok);
        draft.title = "Needle"; draft.note += emoji;
        QVERIFY(!f.tasks.saveTask(draft, first.value.id).ok);
        draft.note = "OnlyNoteKeyword";
        QVERIFY(f.tasks.saveTask(draft, first.value.id).ok);
        QVERIFY(f.tasks.setTaskDone(first.value.id, true).ok);
        const auto path = f.directory.filePath("test.sqlite");
        QVERIFY(f.repository.close().ok); QVERIFY(f.repository.open(path).ok);
        const auto stored = f.repository.task(first.value.id);
        QVERIFY(stored.ok && stored.value);
        QCOMPARE(stored.value->createdAtUtc, created); QVERIFY(stored.value->completed);
        QCOMPARE(stored.value->dueAtUtc, draft.dueAtUtc);
        TaskFilter filter; filter.text = "OnlyNoteKeyword";
        QVERIFY(f.tasks.listTasks(filter).value.isEmpty());
        filter.text = "Needle"; filter.category = TaskCategory::Study;
        filter.priority = TaskPriority::High; filter.state = TaskStateFilter::Completed;
        QCOMPARE(f.tasks.listTasks(filter).value.size(), 1);
        filter.priority = TaskPriority::Low;
        QVERIFY(f.tasks.listTasks(filter).value.isEmpty());
    }
    void dirtyCancelEscapeAndCloseKeepInput_data()
    {
        QTest::addColumn<int>("action");
        QTest::newRow("Cancel") << 0; QTest::newRow("Escape") << 1; QTest::newRow("Close") << 2;
    }
    void dirtyCancelEscapeAndCloseKeepInput()
    {
        QFETCH(int, action);
        Fixture f; QVERIFY(f.opened.ok);
        TaskEditDialog dialog(f.services, std::nullopt); dialog.show();
        auto title = dialog.findChild<QLineEdit*>("taskEdit_title"); QVERIFY(title);
        title->setText("Keep my input");
        bool confirmed = false;
        QTimer::singleShot(0, [&] {
            auto confirm = qobject_cast<ConfirmDialog*>(QApplication::activeModalWidget()); QVERIFY(confirm);
            confirmed = true;
            confirm->findChild<QPushButton*>("confirm_cancel")->click();
        });
        if (action == 0) dialog.findChild<QPushButton*>("taskEdit_cancel")->click();
        else if (action == 1) QTest::keyClick(&dialog, Qt::Key_Escape);
        else dialog.close();
        QVERIFY(confirmed); QVERIFY(dialog.isVisible());
        QCOMPARE(title->text(), QStringLiteral("Keep my input"));
        QCOMPARE(f.count("tasks"), 0);
    }
    void defaultsChangeOnlyNextRoundAndPauseKeepsMilliseconds()
    {
        Fixture f; QVERIFY(f.opened.ok);
        const auto start = f.focus.start(); QVERIFY(start.ok);
        QVERIFY(f.settings.savePreferences({50, 10, false}).ok);
        QCOMPARE(f.focus.snapshot().plannedSeconds, 1500);
        for (int i = 0; i < 3; ++i) {
            QTest::qWait(120); QVERIFY(f.focus.pause(start.value).ok);
            QVERIFY(f.focus.resume(start.value).ok);
        }
        QVERIFY(f.focus.accumulatedMs_ >= 300);
        QVERIFY(f.focus.abandon(start.value).ok);
        QVERIFY(f.focus.prepareNextRound(FocusMode::Focus).ok);
        QCOMPARE(f.focus.snapshot().plannedSeconds, 3000);
        QVERIFY(f.focus.prepareNextRound(FocusMode::Rest).ok);
        QCOMPARE(f.focus.snapshot().plannedSeconds, 600);
    }
    void restWindowCloseCancelThenConfirm()
    {
        Fixture f; QVERIFY(f.opened.ok);
        FocusConfig config; config.mode = FocusMode::Rest; config.minutes = 5;
        QVERIFY(f.focus.configure(config).ok);
        const auto start = f.focus.start(); QVERIFY(start.ok);
        MainWindow window(f.services); window.show();
        QTimer::singleShot(0, [] {
            auto dialog = QApplication::activeModalWidget(); QVERIFY(dialog);
            dialog->findChild<QPushButton*>("confirm_cancel")->click();
        });
        QVERIFY(!window.close());
        QCOMPARE(f.focus.snapshot().sessionId.value(), start.value);
        QCOMPARE(f.focus.snapshot().state, FocusState::Running);
        QTimer::singleShot(0, [] {
            auto dialog = QApplication::activeModalWidget(); QVERIFY(dialog);
            dialog->findChild<QPushButton*>("confirm_submit")->click();
        });
        QVERIFY(window.close());
        QCOMPARE(f.focus.snapshot().state, FocusState::Idle);
        QCOMPARE(f.count("sessions"), 0);
        QCOMPARE(f.count("coin_ledger"), 0);
    }
    void rewardAndFeedRollbackRetryAndReplay()
    {
        Fixture f; QVERIFY(f.opened.ok);
        f.rewards.fail = true;
        const auto start = f.focus.start(); QVERIFY(start.ok);
        reachEnd(f.focus);
        const auto names = QSqlDatabase::connectionNames();
        const auto it = std::find_if(names.begin(), names.end(), [&](const QString& name) {
            return QSqlDatabase::database(name).databaseName() == f.directory.filePath("test.sqlite");
        });
        QVERIFY(it != names.end());
        QSqlQuery query(QSqlDatabase::database(*it));
        QVERIFY(query.exec("CREATE TEMP TRIGGER fail_reward BEFORE UPDATE OF reward_state ON sessions "
                           "WHEN NEW.reward_state=2 BEGIN SELECT RAISE(ABORT,'reward failure'); END"));
        f.rewards.fail = false;
        QVERIFY(!f.services.retryFocusCompletion(start.value).ok);
        QCOMPARE(f.count("coin_ledger"), 0);
        QCOMPARE(f.repository.session(start.value).value->rewardState, RewardState::Pending);
        QVERIFY(query.exec("DROP TRIGGER fail_reward"));
        QVERIFY(f.services.retryFocusCompletion(start.value).ok);
        QCOMPARE(f.count("coin_ledger"), 1);
        QVERIFY(query.exec("CREATE TEMP TRIGGER fail_feed BEFORE UPDATE ON pet_state "
                           "BEGIN SELECT RAISE(ABORT,'feed failure'); END"));
        FeedCommand feed; feed.operationId = "controlled-feed";
        QVERIFY(!f.repository.feedPetAtomically(feed).ok);
        QCOMPARE(f.repository.petSnapshot().value.coins, Coins(20));
        QCOMPARE(f.repository.petSnapshot().value.cumulativeExp, qint64(0));
        QCOMPARE(f.count("coin_ledger"), 1);
        QVERIFY(query.exec("DROP TRIGGER fail_feed"));
        const auto first = f.repository.feedPetAtomically(feed); QVERIFY(first.ok);
        const auto repeated = f.repository.feedPetAtomically(feed); QVERIFY(repeated.ok);
        QVERIFY(!repeated.value.newlyApplied);
        QCOMPARE(repeated.value.coinsSpent, Coins(15));
        QCOMPARE(repeated.value.expAdded, qint64(10));
        QCOMPARE(repeated.value.pet.coins, Coins(5));
        QCOMPARE(repeated.value.pet.cumulativeExp, qint64(10));
        QCOMPARE(f.count("coin_ledger"), 2);
    }
    void controlledFailureScreenshots()
    {
        Fixture f; QVERIFY(f.opened.ok);
        MainWindow window(f.services);
        window.navigate(PageId::Focus);
        window.show();
        QVERIFY(f.focus.start().ok);
        f.repository.failAbandon = true;
        const auto output = qEnvironmentVariable("FG_B_EVIDENCE",
            QDir::tempPath() + "/fg-b-regression-visuals");
        QVERIFY(QDir().mkpath(output));
        bool captured = false;
        QTimer::singleShot(0, [&] {
            auto dialog = qobject_cast<ConfirmDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            dialog->findChild<QPushButton*>("confirm_submit")->click();
            QVERIFY(dialog->isVisible());
            for (const auto size : {QSize(1280, 720), QSize(1366, 768), QSize(1600, 900)}) {
                window.resize(size);
                QTest::qWait(100);
                auto image = window.grab();
                {
                    QPainter painter(&image);
                    const auto position = QPoint((window.width() - dialog->width()) / 2,
                                                 (window.height() - dialog->height()) / 2);
                    painter.drawPixmap(position, dialog->grab());
                }
                QVERIFY(image.save(output + QString("/controlled_abandon_failure_%1x%2.png")
                                                .arg(size.width()).arg(size.height())));
            }
            captured = true;
            dialog->reject();
        });
        emit window.findChild<FocusPage*>()->actionRequested("focus.abandon");
        QVERIFY(captured);
        f.repository.failAbandon = false;
        QVERIFY(f.focus.abandon(*f.focus.snapshot().sessionId).ok);
        QVERIFY(window.close());
    }
    void editorValidationAndWriteFailureKeepDialogAndOriginal()
    {
        Fixture f; QVERIFY(f.opened.ok);
        TaskDraft draft; draft.title = "Original"; draft.note = "Original note";
        const auto saved = f.tasks.saveTask(draft, std::nullopt); QVERIFY(saved.ok);
        TaskEditDialog dialog(f.services, saved.value.id); dialog.show();
        auto title = dialog.findChild<QLineEdit*>("taskEdit_title"); QVERIFY(title);
        auto note = dialog.findChild<QTextEdit*>(); QVERIFY(note);
        auto save = dialog.findChild<QPushButton*>("taskEdit_save"); QVERIFY(save);
        QSignalSpy success(&dialog, &TaskEditDialog::taskSaved);
        for (const auto& value : {QString("   "), QString(101, 'x')}) {
            title->setText(value); save->click();
            QVERIFY(dialog.isVisible());
            QCOMPARE(f.repository.task(saved.value.id).value->title, draft.title);
        }
        title->setText("Replacement"); note->setPlainText(QString(501, 'n'));
        save->click(); QVERIFY(dialog.isVisible());
        QCOMPARE(f.repository.task(saved.value.id).value->note, draft.note);
        note->setPlainText("Replacement note"); f.repository.failTask = true;
        save->click(); QVERIFY(dialog.isVisible()); QCOMPARE(success.count(), 0);
        QCOMPARE(f.repository.task(saved.value.id).value->title, draft.title);
        f.repository.failTask = false; save->click();
        QCOMPARE(success.count(), 1); QVERIFY(!dialog.isVisible());
        QCOMPARE(f.repository.task(saved.value.id).value->title, QString("Replacement"));
    }
    void sortingAndPageNavigationPreserveFilterAndSelection()
    {
        Fixture f; QVERIFY(f.opened.ok);
        TaskDraft draft; draft.title = "Needle early"; draft.note = "Selected note";
        draft.priority = TaskPriority::High;
        draft.dueAtUtc = QDateTime::currentDateTimeUtc().addDays(-1);
        const auto first = f.tasks.saveTask(draft, std::nullopt); QVERIFY(first.ok);
        QTest::qWait(10);
        draft.title = "Needle newer";
        const auto second = f.tasks.saveTask(draft, std::nullopt); QVERIFY(second.ok);
        draft.title = "Needle no due"; draft.dueAtUtc.reset();
        const auto noDue = f.tasks.saveTask(draft, std::nullopt); QVERIFY(noDue.ok);
        draft.title = "Needle later";
        draft.dueAtUtc = QDateTime::currentDateTimeUtc().addDays(1);
        const auto later = f.tasks.saveTask(draft, std::nullopt); QVERIFY(later.ok);
        auto result = f.tasks.listTasks({}); QVERIFY(result.ok);
        QCOMPARE(result.value.size(), 4);
        QCOMPARE(result.value[0].id, second.value.id);
        QCOMPARE(result.value[1].id, first.value.id);
        QCOMPARE(result.value[2].id, later.value.id);
        QCOMPARE(result.value[3].id, noDue.value.id);
        MainWindow window(f.services); window.show(); window.navigate(PageId::Tasks);
        auto page = window.findChild<TaskPage*>(); QVERIFY(page);
        auto text = qobject_cast<QLineEdit*>(page->component("tasks.search"));
        auto category = qobject_cast<QComboBox*>(page->component("tasks.category"));
        auto priority = qobject_cast<QComboBox*>(page->component("tasks.priority"));
        auto status = qobject_cast<QComboBox*>(page->component("tasks.status"));
        QVERIFY(text && category && priority && status);
        text->setText("Needle"); category->setCurrentIndex(1);
        priority->setCurrentIndex(1); status->setCurrentIndex(1);
        page->selectTask(second.value.id);
        for (const auto id : {PageId::Dashboard, PageId::Focus, PageId::Statistics,
                              PageId::Pet, PageId::Music, PageId::Settings})
            window.navigate(id);
        window.navigate(PageId::Tasks);
        QCOMPARE(text->text(), QString("Needle")); QCOMPARE(category->currentIndex(), 1);
        QCOMPARE(priority->currentIndex(), 1); QCOMPARE(status->currentIndex(), 1);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        bool selected = false;
        for (auto label : page->component("tasks.fields")->findChildren<QLabel*>())
            selected |= label->text() == "Selected note";
        QVERIFY(selected);
        auto row = page->findChild<QFrame*>(QString("task_row_%1").arg(second.value.id));
        QVERIFY(row && row->property("selected").toBool());
        QVERIFY(window.close());
    }
    void taskConflictDoesNotReplaceActiveSession()
    {
        Fixture f; QVERIFY(f.opened.ok);
        TaskDraft draft; draft.title = "Active title";
        const auto first = f.tasks.saveTask(draft, std::nullopt); QVERIFY(first.ok);
        draft.title = "Another task";
        const auto second = f.tasks.saveTask(draft, std::nullopt); QVERIFY(second.ok);
        FocusConfig config; config.taskId = first.value.id;
        QVERIFY(f.focus.configure(config).ok);
        const auto start = f.focus.start(); QVERIFY(start.ok);
        draft.title = "Changed active title";
        QVERIFY(f.tasks.saveTask(draft, first.value.id).ok);
        QVERIFY(f.tasks.setTaskDone(first.value.id, true).ok);
        QVERIFY(f.tasks.setTaskDone(first.value.id, false).ok);
        QVERIFY(f.tasks.softDeleteTask(first.value.id).ok);
        config.taskId = second.value.id;
        QVERIFY(!f.focus.configure(config).ok);
        QCOMPARE(f.focus.snapshot().sessionId.value(), start.value);
        QCOMPARE(f.focus.snapshot().taskTitleSnapshot, QString("Active title"));
        reachEnd(f.focus);
        QCOMPARE(f.repository.session(start.value).value->taskTitleSnapshot, QString("Active title"));
        QCOMPARE(f.repository.petSnapshot().value.coins, Coins(20));
        QCOMPARE(f.count("sessions"), 1);
    }
    void externallySelectedTaskAndDeletedActiveTaskStayVisible()
    {
        Fixture f; QVERIFY(f.opened.ok);
        MainWindow window(f.services); window.show();
        TaskDraft draft; draft.title = "Selected through facade";
        const auto task = f.tasks.saveTask(draft, std::nullopt); QVERIFY(task.ok);
        QVERIFY(f.services.preselectFocusTask(task.value.id).ok);
        auto page = window.findChild<FocusPage*>(); QVERIFY(page);
        auto combo = qobject_cast<QComboBox*>(page->component("focus.task")); QVERIFY(combo);
        QCOMPARE(combo->currentData().toLongLong(), task.value.id);
        QCOMPARE(combo->currentText(), draft.title);
        const auto start = f.focus.start(); QVERIFY(start.ok);
        QVERIFY(f.tasks.softDeleteTask(task.value.id).ok);
        page->refresh();
        QCOMPARE(combo->currentData().toLongLong(), task.value.id);
        QCOMPARE(combo->currentText(), draft.title);
        QCOMPARE(f.focus.snapshot().sessionId.value(), start.value);
        QVERIFY(f.focus.abandon(start.value).ok);
        QVERIFY(window.close());
    }
    void normalCloseWriteFailureRetainsWindowAndActivity()
    {
        Fixture f; QVERIFY(f.opened.ok);
        MainWindow window(f.services); window.show();
        const auto start = f.focus.start(); QVERIFY(start.ok);
        f.repository.failAbandon = true;
        bool retained = false;
        QTimer::singleShot(0, [&] {
            auto dialog = QApplication::activeModalWidget(); QVERIFY(dialog);
            dialog->findChild<QPushButton*>("confirm_submit")->click();
            retained = dialog->isVisible() && window.isVisible();
            QCOMPARE(f.focus.snapshot().state, FocusState::Running);
            QCOMPARE(f.repository.session(start.value).value->status, SessionStatus::Running);
            dialog->findChild<QPushButton*>("confirm_cancel")->click();
        });
        QVERIFY(!window.close()); QVERIFY(retained); QVERIFY(window.isVisible());
        f.repository.failAbandon = false;
        QVERIFY(f.focus.abandon(start.value).ok);
        QVERIFY(window.close());
    }
    void restartRecoversRunningPausedAndCompensatesPending()
    {
        QTemporaryDir directory;
        const auto path = directory.filePath("recovery.sqlite");
        SessionId running, paused, pending;
        {
            Repository repository; QVERIFY(repository.open(path).ok);
            TestSettings settings;
            {
                FocusEngine engine(repository, settings);
                const auto start = engine.start(); QVERIFY(start.ok); running = start.value;
            }
            {
                FocusEngine engine(repository, settings);
                const auto start = engine.start(); QVERIFY(start.ok); paused = start.value;
                QVERIFY(engine.pause(paused).ok);
            }
            {
                FocusEngine engine(repository, settings);
                const auto start = engine.start(); QVERIFY(start.ok); pending = start.value;
                reachEnd(engine);
                QCOMPARE(engine.snapshot().state, FocusState::RewardPending);
            }
            QVERIFY(repository.close().ok);
        }
        Repository reopened; QVERIFY(reopened.open(path).ok);
        QVERIFY(reopened.recoverInterruptedSessions(QDateTime::currentDateTimeUtc()).ok);
        QCOMPARE(reopened.session(running).value->status, SessionStatus::Abandoned);
        QCOMPARE(reopened.session(paused).value->status, SessionStatus::Abandoned);
        QCOMPARE(reopened.session(pending).value->status, SessionStatus::Completed);
        QCOMPARE(reopened.petSnapshot().value.coins, Coins(0));
        TestSettings settings; FocusEngine engine(reopened, settings);
        TestRewards rewards(reopened); CompletionCoordinator coordinator(engine, rewards, reopened);
        QVERIFY(coordinator.retryPending().ok);
        QCOMPARE(reopened.petSnapshot().value.coins, Coins(20));
        QVERIFY(coordinator.retryPending().ok);
        QCOMPARE(reopened.petSnapshot().value.coins, Coins(20));
        QCOMPARE(reopened.pendingCompletions().value.size(), 0);
    }
    void actualProcessTerminationRecovery_data()
    {
        QTest::addColumn<bool>("paused");
        QTest::newRow("Running") << false;
        QTest::newRow("Paused") << true;
    }
    void actualProcessTerminationRecovery()
    {
        QFETCH(bool, paused);
        QTemporaryDir directory;
        const auto path = directory.filePath("crash.sqlite");
        auto environment = QProcessEnvironment::systemEnvironment();
        environment.insert("FG_B_CRASH_DB", path);
        if (paused) environment.insert("FG_B_CRASH_PAUSED", "1");
        else environment.remove("FG_B_CRASH_PAUSED");
        QProcess child;
        child.setProcessEnvironment(environment);
        child.setProcessChannelMode(QProcess::MergedChannels);
        child.start(QCoreApplication::applicationFilePath(),
                    {"freeFocus", "-platform", "offscreen", "-o", "-,txt"});
        QVERIFY(child.waitForStarted(10000));
        QByteArray output;
        QElapsedTimer timeout; timeout.start();
        while (!QFile::exists(path + ".ready") && timeout.elapsed() < 10000
               && child.state() != QProcess::NotRunning) {
            child.waitForReadyRead(100);
            output += child.readAll();
        }
        const bool ready = QFile::exists(path + ".ready");
        child.kill();
        QVERIFY(child.waitForFinished(10000));
        QVERIFY2(ready, output.constData());
        Repository recovered; QVERIFY(recovered.open(path).ok);
        QVERIFY(recovered.recoverInterruptedSessions(QDateTime::currentDateTimeUtc()).ok);
        const auto stats = recovered.statistics(QDate::currentDate()); QVERIFY(stats.ok);
        QCOMPARE(stats.value.history.size(), 1);
        QCOMPARE(stats.value.history.front().session.status, SessionStatus::Abandoned);
        QCOMPARE(stats.value.totalSeconds, qint64(0));
        QCOMPARE(recovered.petSnapshot().value.coins, Coins(0));
        QVERIFY(recovered.pendingCompletions().value.isEmpty());
        qInfo() << "ISOLATED_PROCESS_KILLED_AND_RECOVERED" << (paused ? "Paused" : "Running");
    }
    void emptyAndCrossMidnightStatisticsKeepSevenLocalDays()
    {
        Fixture f; QVERIFY(f.opened.ok);
        const auto today = QDate::currentDate();
        const auto empty = f.statistics.statistics(); QVERIFY(empty.ok);
        QCOMPARE(empty.value.totalSeconds, qint64(0));
        QCOMPARE(empty.value.todaySeconds, qint64(0));
        QCOMPARE(empty.value.tasks.total, qint64(0));
        QCOMPARE(empty.value.last7Days.size(), 7);
        for (const auto& day : empty.value.last7Days) QCOMPARE(day.seconds, qint64(0));
        FocusSession row; row.sessionId = "cross-midnight";
        row.taskTitleSnapshot = QStringLiteral("");
        row.startedAtUtc = QDateTime(today.addDays(-1), QTime(23, 50), QTimeZone::LocalTime).toUTC();
        row.updatedAtUtc = row.startedAtUtc;
        QVERIFY(f.repository.insertRunningSession(row).ok);
        const auto ended = QDateTime(today, QTime(0, 15), QTimeZone::LocalTime).toUTC();
        QVERIFY(f.repository.completeSession({row.sessionId, 1500, ended, today}).ok);
        const auto current = f.statistics.statistics(); QVERIFY(current.ok);
        QCOMPARE(current.value.todaySeconds, qint64(1500));
        QCOMPARE(current.value.totalSeconds, qint64(1500));
        for (int i = 0; i < 7; ++i) {
            QCOMPARE(current.value.last7Days[i].date, today.addDays(i - 6));
            QCOMPARE(current.value.last7Days[i].seconds, i == 6 ? qint64(1500) : qint64(0));
        }
        QCOMPARE(current.value.history.front().session.rewardState, RewardState::Pending);
        QCOMPARE(f.repository.statistics(today.addDays(-1)).value.totalSeconds, qint64(0));
    }
    void twoReopensPreserveTaskFieldsAndCreationTime()
    {
        Fixture f; QVERIFY(f.opened.ok);
        TaskDraft draft; draft.title = "First"; draft.note = "Initial note";
        draft.dueAtUtc = QDateTime::currentDateTimeUtc().addDays(-2);
        const auto first = f.tasks.saveTask(draft, std::nullopt); QVERIFY(first.ok);
        const auto path = f.directory.filePath("test.sqlite");
        QVERIFY(f.repository.close().ok); QVERIFY(f.repository.open(path).ok);
        const auto loaded = f.repository.task(first.value.id); QVERIFY(loaded.ok && loaded.value);
        QCOMPARE(loaded.value->title, draft.title); QCOMPARE(loaded.value->note, draft.note);
        QCOMPARE(loaded.value->dueAtUtc, draft.dueAtUtc);
        draft.title = "Edited"; draft.note = "Edited note";
        draft.dueAtUtc = draft.dueAtUtc->addDays(7);
        QVERIFY(f.tasks.saveTask(draft, first.value.id).ok);
        QVERIFY(f.tasks.setTaskDone(first.value.id, true).ok);
        QVERIFY(f.repository.close().ok); QVERIFY(f.repository.open(path).ok);
        const auto edited = f.repository.task(first.value.id); QVERIFY(edited.ok && edited.value);
        QCOMPARE(edited.value->title, draft.title); QCOMPARE(edited.value->note, draft.note);
        QCOMPARE(edited.value->dueAtUtc, draft.dueAtUtc); QVERIFY(edited.value->completed);
        QCOMPARE(edited.value->createdAtUtc, first.value.createdAtUtc);
    }
    void todayHistoryRendersPendingSettledAndAbandoned()
    {
        Fixture f; QVERIFY(f.opened.ok);
        MainWindow window(f.services); window.show();
        auto page = window.findChild<FocusPage*>(); QVERIFY(page);
        auto history = page->component("focus.historyRows"); QVERIFY(history);
        f.rewards.fail = true;
        const auto start = f.focus.start(); QVERIFY(start.ok);
        reachEnd(f.focus);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        auto row = history->findChild<QLabel*>("focus_history_" + start.value + "_title"); QVERIFY(row);
        QVERIFY(row->text().contains(QStringLiteral("自由专注")));
        QVERIFY(history->findChild<QLabel*>("focus_history_"+start.value+"_status")->text().contains(QStringLiteral("待结算")));
        f.rewards.fail = false;
        QVERIFY(f.services.retryFocusCompletion(start.value).ok);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        row = history->findChild<QLabel*>("focus_history_" + start.value + "_status"); QVERIFY(row);
        QVERIFY(row->text().contains(QStringLiteral("20 金币")));
        window.navigate(PageId::Focus);
        const auto output = qEnvironmentVariable("FG_B_EVIDENCE",
            QDir::tempPath() + "/fg-b-regression-visuals");
        QVERIFY(QDir().mkpath(output));
        for (const auto size : {QSize(1280, 720), QSize(1366, 768), QSize(1600, 900)}) {
            window.resize(size); QTest::qWait(100);
            QVERIFY(window.grab().save(output + QString("/controlled_today_history_settled_%1x%2.png")
                                                       .arg(size.width()).arg(size.height())));
        }
        window.navigate(PageId::Dashboard);
        QVERIFY(f.focus.prepareNextRound(FocusMode::Focus).ok);
        const auto abandoned = f.focus.start(); QVERIFY(abandoned.ok);
        QVERIFY(f.focus.abandon(abandoned.value).ok);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        row = history->findChild<QLabel*>("focus_history_" + abandoned.value); QVERIFY(!row);
        QVERIFY(!f.repository.session(abandoned.value).value);
        QVERIFY(window.close());
    }
};
}

QTEST_MAIN(fg::FocusRegressionTests)
#include "test_focus_regression.moc"
