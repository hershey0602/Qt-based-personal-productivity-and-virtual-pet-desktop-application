// C 部分视觉证据工具（不属于交付运行时代码）：用真实 SQLite Repository 驱动宠物页，
// 在规定的三种窗口尺寸下导出 Lv.1 / Lv.2 / Lv.3、满级继续喂食、升级框、不足与失败反馈的 PNG。
// 用法：fg_c_petshot <输出目录> <状态> <宽x高>
//   状态 1 = 空库 Lv.1      2 = 喂到 Lv.2      3 = 满级后再喂一次
//        4 = 余额不足反馈    5 = 升级弹出框     6 = 写库失败反馈
// 数据库放在临时目录，退出即删；失败注入只用同连接的 TEMP 触发器，产品代码里没有后门。
#include <QtWidgets>
#include <QTemporaryDir>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include "MainWindow.h"
#include "services/Repository.h"
#include "services/AppServices.h"
#include "services/SettingsService.h"
#include "services/TaskManager.h"
#include "services/StatisticsService.h"
#include "services/FocusEngine.h"
#include "services/PetManager.h"
#include "services/RewardService.h"
#include "services/MusicController.h"
#include "services/CompletionCoordinator.h"
#include "pages/PetPage.h"

namespace {

QString gDir;
QString gSuffix;
// 每次点击喂食都排一个“关弹窗”定时器；只让最新一次点击的定时器生效，
// 否则前面几次的定时器会在后面的弹窗里抢先把它关掉。
qint64 gFeedSeq = 0;

// GUI 子系统下没有控制台，qInfo 读不到；把关键数值同时写进日志文件当证据。
void note(const QString& text)
{
    QFile file(gDir + QStringLiteral("/petshot.log"));
    if (file.open(QIODevice::Append | QIODevice::Text))
        file.write((text + QLatin1Char('\n')).toUtf8());
}

// 在模态循环内部抓一张弹窗再关掉。刚弹出的窗口还没完成布局，grab() 可能拿到空图，
// 因此最多重试几次，仍然拿不到就只关闭，避免把脚本卡死。
void captureAndCloseDialog(const QString& target, int attempt)
{
    auto* dialog = QApplication::activeModalWidget();
    if (!dialog)
        return;
    if (!target.isEmpty()) {
        QApplication::processEvents();
        dialog->repaint();
        note(QStringLiteral("dialog class=%1 visible=%2 size=%3x%4 attempt=%5")
                 .arg(QString::fromLatin1(dialog->metaObject()->className()))
                 .arg(dialog->isVisible()).arg(dialog->width()).arg(dialog->height())
                 .arg(attempt));
        QPixmap shot = dialog->grab();
        if (shot.isNull() && dialog->width() > 0 && dialog->height() > 0) {
            shot = QPixmap(dialog->size());
            shot.fill(Qt::transparent);
            dialog->render(&shot);
        }
        if (shot.isNull()) {
            if (attempt < 6) {
                QTimer::singleShot(120, [target, attempt] { captureAndCloseDialog(target, attempt + 1); });
                return;
            }
        } else {
            if (shot.width() != dialog->width() || shot.height() != dialog->height())
                shot.scaled(dialog->size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation).save(target);
            else
                shot.save(target);
            note(QStringLiteral("saved %1").arg(target));
        }
    }
    dialog->close();
}

struct Shell {
    QTemporaryDir dir;
    fg::Repository repo;
    fg::SettingsService settings;
    fg::TaskManager tasks;
    fg::StatisticsService statistics;
    fg::FocusEngine focus;
    fg::RewardService rewards;
    fg::PetManager pet;
    fg::MusicController music;
    fg::CompletionCoordinator completion;
    fg::AppServices services;
    std::unique_ptr<fg::MainWindow> window;

    explicit Shell(const QSize& size)
        : settings(dir.path()), tasks(repo), statistics(repo), focus(repo, settings),
          rewards(repo), pet(repo), music(settings), completion(focus, rewards, repo),
          services(tasks, statistics, focus, pet, settings, music, completion, fg::ModelMode::Live)
    {
        repo.open(dir.filePath(QStringLiteral("data.sqlite")));
        window = std::make_unique<fg::MainWindow>(services);
        window->resize(size);
        window->show();
        QApplication::processEvents();
        window->navigate(fg::PageId::Pet);
        QApplication::processEvents();
    }

    fg::PetPage* page() { return window->findChild<fg::PetPage*>(); }

    // 用真实路径造币：写入一条自然完成的会话，再走 RewardService 结算。
    void focusOnce(int plannedSeconds)
    {
        fg::FocusSession row;
        row.sessionId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        row.taskTitleSnapshot = QStringLiteral("petshot focus");
        row.mode = fg::FocusMode::Focus;
        row.plannedSeconds = plannedSeconds;
        row.elapsedSeconds = 0;
        const QDateTime now = QDateTime::currentDateTimeUtc();
        row.startedAtUtc = now.addSecs(-plannedSeconds);
        row.updatedAtUtc = row.startedAtUtc;
        row.status = fg::SessionStatus::Running;
        row.rewardState = fg::RewardState::NotEligible;
        if (!repo.insertRunningSession(row).ok)
            return;
        if (!repo.completeSession({row.sessionId, plannedSeconds, now, now.toLocalTime().date()}).ok)
            return;
        rewards.settleCompletedSession(row.sessionId);
    }

    // 25 分钟 = 20 币；90 分钟 = 72 币。
    void fund(int sessions, int plannedSeconds = 1500)
    {
        for (int i = 0; i < sessions; ++i)
            focusOnce(plannedSeconds);
    }

    // 只在测试进程内制造一次喂食写入失败：同连接上的 TEMP 触发器。
    void injectFeedFailure()
    {
        const QStringList names = QSqlDatabase::connectionNames();
        if (names.isEmpty())
            return;
        QSqlQuery query(QSqlDatabase::database(names.first()));
        query.exec(QStringLiteral(
            "CREATE TEMP TRIGGER petshot_fail_feed BEFORE UPDATE ON pet_state "
            "BEGIN SELECT RAISE(ABORT,'petshot simulated feed failure'); END"));
    }

    // 点喂食。升级框 / 提示框都是模态 exec()，会堵住调用方；每次点击都安排一个定时器，
    // 在模态循环内部把弹窗关掉（需要证据时顺带抓图），脚本才能继续往下走。
    bool feed(const QString& dialogName = QString())
    {
        auto* page_ = page();
        if (!page_)
            return false;
        auto* button = qobject_cast<QPushButton*>(page_->component(QStringLiteral("pet.feedButton")));
        if (!button)
            return false;
        const QString target = dialogName.isEmpty()
            ? QString()
            : gDir + QLatin1Char('/') + dialogName + gSuffix + QStringLiteral(".png");
        ++gFeedSeq;
        const qint64 seq = gFeedSeq;
        QTimer::singleShot(150, [target, seq] {
            if (seq != gFeedSeq)
                return;
            captureAndCloseDialog(target, 0);
        });
        button->click();
        QApplication::processEvents();
        return true;
    }

    bool grab(const QString& name)
    {
        QApplication::processEvents();
        QCoreApplication::processEvents();
        QPixmap shot = window->grab();
        // 高 DPI 下 grab() 给的是设备像素（1.5 倍），证据要按逻辑像素存，尺寸才和规定窗口一致。
        if (shot.width() != window->width() || shot.height() != window->height())
            shot = shot.scaled(window->size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        shot.setDevicePixelRatio(1.0);
        const QString path = gDir + QLatin1Char('/') + name + gSuffix + QStringLiteral(".png");
        return shot.save(path);
    }

    fg::PetSnapshot snapshot() const { return repo.petSnapshot().value; }
};
}  // namespace

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("FocusGardenStudentTeam"));
    app.setApplicationName(QStringLiteral("FocusGarden"));
    fg::registerMetaTypes();
    QFont font(QStringLiteral("Microsoft YaHei"));
    font.setPixelSize(14);
    app.setFont(font);
    QFile qss(QStringLiteral(":/fg/main.qss"));
    if (qss.open(QIODevice::ReadOnly))
        app.setStyleSheet(QString::fromUtf8(qss.readAll()));

    if (argc < 4) {
        qWarning("usage: fg_c_petshot <output-dir> <state 1-6> <WxH>");
        return 2;
    }
    gDir = QString::fromLocal8Bit(argv[1]);
    QDir().mkpath(gDir);
    const int state = QByteArray(argv[2]).toInt();
    const QStringList parts = QString::fromLocal8Bit(argv[3]).split(QLatin1Char('x'));
    const QSize size(parts.value(0).toInt(), parts.value(1).toInt());
    if (!size.isValid() || size.width() < 800 || size.height() < 600) {
        qWarning("bad size %s", argv[3]);
        return 2;
    }
    gSuffix = QStringLiteral("_%1x%2").arg(size.width()).arg(size.height());
    qInfo("state=%d size=%dx%d dir=%s", state, size.width(), size.height(), qPrintable(gDir));

    if (state == 1) {
        Shell shell(size);
        const fg::PetSnapshot p = shell.snapshot();
        qInfo("lv1 coins=%lld exp=%lld level=%d",
              static_cast<long long>(p.coins), static_cast<long long>(p.cumulativeExp), p.level);
        {
            // 记录一次页面与窗口尺寸，方便解释 1280x720 下为什么需要纵向滚动。
            auto* page_ = shell.page();
            note(QStringLiteral("layout page=%1x%2 minHint=%3x%4 window=%5x%6")
                     .arg(page_ ? page_->width() : -1).arg(page_ ? page_->height() : -1)
                     .arg(page_ ? page_->minimumSizeHint().width() : -1)
                     .arg(page_ ? page_->minimumSizeHint().height() : -1)
                     .arg(shell.window->width()).arg(shell.window->height()));
        }
        qInfo("lv1 grab=%d", int(shell.grab(QStringLiteral("pet_lv1_empty"))));
    } else if (state == 2) {
        // 4 次 25 分钟 = 80 币；喂 5 次 → 5 币、50 EXP、升 Lv.2（进度 50/150）。
        Shell shell(size);
        shell.fund(4);
        for (int i = 0; i < 5; ++i)
            shell.feed();
        const fg::PetSnapshot p = shell.snapshot();
        qInfo("lv2 coins=%lld exp=%lld level=%d",
              static_cast<long long>(p.coins), static_cast<long long>(p.cumulativeExp), p.level);
        qInfo("lv2 grab=%d", int(shell.grab(QStringLiteral("pet_lv2_after_feeds"))));
    } else if (state == 3) {
        // 4 次 90 分钟 = 288 币；喂 15 次 → 150 EXP 升 Lv.3，进度条隐藏。
        // 满级后再喂一次：仍扣 15 币、+10 EXP（C05），两张图的数值必须不同。
        Shell shell(size);
        shell.fund(4, 5400);
        for (int i = 0; i < 15; ++i)
            shell.feed();
        const fg::PetSnapshot before = shell.snapshot();
        qInfo("lv3 before coins=%lld exp=%lld level=%d",
              static_cast<long long>(before.coins), static_cast<long long>(before.cumulativeExp),
              before.level);
        qInfo("lv3 grab=%d", int(shell.grab(QStringLiteral("pet_lv3_maxed"))));

        shell.feed();
        const fg::PetSnapshot after = shell.snapshot();
        qInfo("lv3 after coins=%lld exp=%lld level=%d",
              static_cast<long long>(after.coins), static_cast<long long>(after.cumulativeExp),
              after.level);
        qInfo("lv3 feed grab=%d", int(shell.grab(QStringLiteral("pet_lv3_feed_after_max"))));
    } else if (state == 4) {
        // 0 币点喂食：按钮可点，点了给“金币不足”提示，数值不变（PET-07）。
        Shell shell(size);
        qInfo("insufficient before grab=%d", int(shell.grab(QStringLiteral("pet_insufficient_before"))));
        shell.feed(QStringLiteral("pet_insufficient_dialog"));
        const fg::PetSnapshot p = shell.snapshot();
        qInfo("insufficient coins=%lld exp=%lld", static_cast<long long>(p.coins),
              static_cast<long long>(p.cumulativeExp));
        qInfo("insufficient after grab=%d", int(shell.grab(QStringLiteral("pet_insufficient_after"))));
    } else if (state == 5) {
        // 80 币，先喂 4 次到 40 EXP，再喂一次正好跨 50：抓升级弹出框。
        Shell shell(size);
        shell.fund(4);
        for (int i = 0; i < 4; ++i)
            shell.feed();
        note(QStringLiteral("pre-feed modal=%1").arg(QApplication::activeModalWidget() != nullptr));
        shell.feed(QStringLiteral("pet_levelup_dialog"));
        const fg::PetSnapshot p = shell.snapshot();
        note(QStringLiteral("state5 levelup exp=%1 level=%2 coins=%3")
                 .arg(p.cumulativeExp).arg(p.level).arg(p.coins));
        qInfo("levelup exp=%lld level=%d", static_cast<long long>(p.cumulativeExp), p.level);
        qInfo("levelup after grab=%d", int(shell.grab(QStringLiteral("pet_after_levelup"))));
    } else if (state == 6) {
        // 写库失败：注入一次 pet_state 更新失败，页面必须提示且三个数值都不变。
        Shell shell(size);
        shell.fund(4);
        shell.injectFeedFailure();
        shell.feed(QStringLiteral("pet_feed_failure_dialog"));
        const fg::PetSnapshot p = shell.snapshot();
        qInfo("failure coins=%lld exp=%lld mood=%d",
              static_cast<long long>(p.coins), static_cast<long long>(p.cumulativeExp), p.mood);
        qInfo("failure after grab=%d", int(shell.grab(QStringLiteral("pet_feed_failure_after"))));
    } else {
        qWarning("unknown state %d", state);
        return 2;
    }

    return 0;
}
