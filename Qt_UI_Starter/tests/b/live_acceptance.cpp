#include <QtTest>
#include <QSqlQuery>
#include "AppComposition.h"
#include "MainWindow.h"
#include "pages/FocusPage.h"
#include "pages/StatisticsPage.h"
#include "pages/TaskPage.h"
#include "services/FocusEngine.h"

using namespace fg;

class LiveAcceptance : public QObject {
    Q_OBJECT
    QString evidence_;
    void capture(MainWindow& window, const QString& name)
    {
        const QList<QSize> sizes{{1280, 720}, {1366, 768}, {1600, 900}};
        for (const auto size : sizes) {
            window.resize(size);
            QTest::qWait(100);
            QVERIFY2(window.size() == size, "Window did not use the requested acceptance size");
            const auto path = evidence_ + "/" + name + QString("_%1x%2.png").arg(size.width()).arg(size.height());
            QVERIFY(window.grab().save(path));
        }
    }
private slots:
    void initTestCase()
    {
        registerMetaTypes();
        evidence_ = qEnvironmentVariable("FG_B_EVIDENCE");
        QVERIFY2(!evidence_.isEmpty(), "Set FG_B_EVIDENCE to a temporary ASCII output directory");
        QVERIFY(QDir().mkpath(evidence_));
        QFile stylesheet(":/fg/main.qss");
        if (stylesheet.open(QIODevice::ReadOnly))
            qApp->setStyleSheet(QString::fromUtf8(stylesheet.readAll()));
        QFont font("Microsoft YaHei");
        font.setPixelSize(14);
        qApp->setFont(font);
    }
    void real25MinutesAndLiveRestart()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        AppComposition composition(directory.path(), ModelMode::Live);
        const auto initialized = composition.initialize();
        QVERIFY2(initialized.ok, qPrintable(initialized.error.message));
        auto& services = composition.services();
        MainWindow window(services);
        window.show();
        TaskDraft draft; draft.title = QStringLiteral("真实25分钟专注验收");
        draft.note = QStringLiteral("独立临时验收库；任务重启、活动计时与跨页同步。");
        draft.dueAtUtc = QDateTime::currentDateTimeUtc();
        const auto task = services.saveTask(draft, std::nullopt); QVERIFY(task.ok);
        window.navigate(PageId::Tasks);
        QCoreApplication::processEvents();
        window.findChild<TaskPage*>()->selectTask(task.value.id);
        capture(window, "live_tasks");
        QVERIFY(services.preselectFocusTask(task.value.id).ok);
        window.navigate(PageId::Focus);
        capture(window, "live_focus_ready");
        QSignalSpy completion(&services, &AppServices::focusCompleted);
        QSignalSpy notices(&services, &AppServices::notice);
        QElapsedTimer wall;
        wall.start();
        const auto began = QDateTime::currentDateTimeUtc();
        const auto start = services.startFocus();
        QVERIFY2(start.ok, qPrintable(start.error.message));
        qInfo().noquote() << "REAL25_START" << began.toString(Qt::ISODateWithMs)
                          << "SessionId=" << start.value;
        capture(window, "live_focus_running");
        QVERIFY(services.pauseFocus(start.value).ok);
        const int pausedRemaining = services.focus().remainingSeconds;
        qInfo() << "REAL25_PAUSE" << "remaining=" << pausedRemaining;
        QTest::qWait(30000);
        QCOMPARE(services.focus().remainingSeconds, pausedRemaining);
        QCOMPARE(services.focus().sessionId.value(), start.value);
        QVERIFY(services.resumeFocus(start.value).ok);
        qInfo() << "REAL25_RESUME" << "remaining=" << services.focus().remainingSeconds;
        // Navigation and minimization do not reconstruct the page or engine.
        window.showMinimized();
        QTest::qWait(1000);
        window.showNormal();
        for (int i = 0; i < 8; ++i) window.navigate(PageId(i));
        window.navigate(PageId::Dashboard); // Completion uses A's nonmodal notification path.
        int lastMinute = -1;
        while (services.focus().state == FocusState::Running && wall.elapsed() < 1600000) {
            QTest::qWait(500);
            const int minute = int(wall.elapsed() / 60000);
            if (minute != lastMinute) {
                lastMinute = minute;
                qInfo() << "REAL25_PROGRESS" << "wallMs=" << wall.elapsed()
                        << "remaining=" << services.focus().remainingSeconds;
            }
        }
        const auto ended = QDateTime::currentDateTimeUtc();
        qInfo().noquote() << "REAL25_END" << ended.toString(Qt::ISODateWithMs)
                          << "wallMs=" << wall.elapsed() << "SessionId=" << start.value;
        QVERIFY(wall.elapsed() >= 1500000);
        QCOMPARE(services.focus().state, FocusState::Completed);
        QCOMPARE(completion.count(), 1);
        const auto stats = services.statistics(); QVERIFY(stats.ok);
        QCOMPARE(stats.value.totalSeconds, qint64(1500));
        QCOMPARE(stats.value.history.size(), 1);
        QCOMPARE(stats.value.history.front().session.sessionId, start.value);
        QCOMPARE(stats.value.history.front().session.elapsedSeconds, 1500);
        QCOMPARE(stats.value.history.front().coins, Coins(20));
        QCOMPARE(stats.value.history.front().session.rewardState, RewardState::Settled);
        QCOMPARE(services.pet().value.coins, Coins(20));
        QCOMPARE(window.findChild<QLabel*>("dashboard_metric3_value")->text(), QStringLiteral("20 金币"));
        window.navigate(PageId::Focus); capture(window, "live_focus_completed");
        window.navigate(PageId::Statistics); capture(window, "live_statistics");
        window.navigate(PageId::Pet); capture(window, "live_pet_balance");
        QCOMPARE(window.findChild<QLabel*>("pet_coins")->text(), QStringLiteral("剩余金币：20 金币"));
        // Repeated settlement stays idempotent, including after restart.
        QVERIFY(services.retryFocusCompletion(start.value).ok);
        QCOMPARE(completion.count(), 1);
        QCOMPARE(services.pet().value.coins, Coins(20));
        QVERIFY(window.close());
        composition.shutdown();
        QVERIFY(composition.initialize().ok);
        auto& reopened = composition.services();
        QCOMPARE(reopened.listTasks({}).value.size(), 1);
        QCOMPARE(reopened.task(task.value.id).value->note, draft.note);
        QCOMPARE(reopened.statistics().value.totalSeconds, qint64(1500));
        QCOMPARE(reopened.pet().value.coins, Coins(20));
        QVERIFY(reopened.retryFocusCompletion(start.value).ok);
        QCOMPARE(reopened.pet().value.coins, Coins(20));
        qInfo() << "REAL25_VERIFIED effectiveSeconds=1500 uniqueIncome=20 restartBalance=20";
    }
    void liveVisualsAndSettings()
    {
        QTemporaryDir directory;
        AppComposition composition(directory.path(), ModelMode::Live);
        QVERIFY(composition.initialize().ok);
        auto& services = composition.services();
        MainWindow window(services); window.show();
        TaskDraft draft; draft.title = QStringLiteral("任务关联显示与下一轮设置验收");
        draft.note = QStringLiteral("真实服务临时库；本项不代替25分钟验收。");
        const auto task = services.saveTask(draft, std::nullopt); QVERIFY(task.ok);
        window.navigate(PageId::Tasks);
        QCoreApplication::processEvents();
        window.findChild<TaskPage*>()->selectTask(task.value.id);
        capture(window, "final_live_tasks");
        QVERIFY(services.preselectFocusTask(task.value.id).ok);
        window.navigate(PageId::Focus);
        auto focus = window.findChild<FocusPage*>(); QVERIFY(focus);
        auto combo = qobject_cast<QComboBox*>(focus->component("focus.task")); QVERIFY(combo);
        QCOMPARE(combo->currentData().toLongLong(), task.value.id);
        QCOMPARE(combo->currentText(), draft.title);
        capture(window, "final_live_focus_ready");
        const auto start = services.startFocus(); QVERIFY(start.ok);
        QVERIFY(services.savePreferences({50, 10, false}).ok);
        QCOMPARE(services.focus().plannedSeconds, 1500);
        QVERIFY(services.pauseFocus(start.value).ok);
        QCOMPARE(services.focus().sessionId.value(), start.value);
        QVERIFY(services.resumeFocus(start.value).ok);
        capture(window, "final_live_focus_running");
        QVERIFY(services.abandonFocus(start.value).ok);
        QVERIFY(services.prepareNextRound(FocusMode::Focus).ok);
        QCOMPARE(services.focus().plannedSeconds, 3000);
        QVERIFY(services.prepareNextRound(FocusMode::Rest).ok);
        QCOMPARE(services.focus().plannedSeconds, 600);
        window.navigate(PageId::Statistics);
        capture(window, "final_live_statistics_abandoned");
        QCOMPARE(services.statistics().value.totalSeconds, qint64(0));
        QCOMPARE(services.pet().value.coins, Coins(0));
        QVERIFY(window.close());
    }
};

int main(int argc, char** argv)
{
    // A real round plus pause must outlive QtTest's normal short-test watchdog.
    qputenv("QTEST_FUNCTION_TIMEOUT", "1800000");
    QApplication application(argc, argv);
    LiveAcceptance tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "live_acceptance.moc"
