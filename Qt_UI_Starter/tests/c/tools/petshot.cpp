// C 部分视觉证据工具（不属于交付运行时代码）：用 FakeRepository 驱动宠物页，
// 把 Lv.1 / Lv.2 / Lv.3（满级）三种真实状态渲染成 PNG，供验收时肉眼核对版式。
// 用法：fg_c_petshot <输出目录>
#include <QtWidgets>
#include "MainWindow.h"
#include "services/AppServices.h"
#include "pages/PetPage.h"
#include "services/PetManager.h"
#include "services/RewardService.h"
#include "services/CompletionCoordinator.h"
#include "mocks/MockPorts.h"
#include "support/FakeRepository.h"

namespace {

QString gDir;

struct Shell {
    fg::FakeRepository repo;
    fg::MockTaskManager tasks{nullptr};
    fg::MockStatisticsService statistics{nullptr};
    fg::MockSettingsService settings{nullptr};
    fg::MockFocusEngine focus{nullptr};
    fg::MockMusicController music{nullptr};
    fg::PetManager pet{repo};
    fg::RewardService rewards{repo};
    fg::CompletionCoordinator completion{focus, rewards, repo};
    fg::AppServices services{tasks, statistics, focus, pet, settings, music, completion,
                            fg::ModelMode::Demo, nullptr};
    std::unique_ptr<fg::MainWindow> window;

    explicit Shell(const QSize& size)
    {
        window = std::make_unique<fg::MainWindow>(services);
        window->resize(size);
        window->show();
        QApplication::processEvents();
        window->navigate(fg::PageId::Pet);
        QApplication::processEvents();
    }

    fg::PetPage* page() { return window->findChild<fg::PetPage*>(); }

    // 用真实结算路径造币：25 分钟 = 20 币。
    void fund(int sessions)
    {
        for (int i = 0; i < sessions; ++i)
            rewards.settleCompletedSession(repo.addSession(1500));
    }

    bool feed()
    {
        auto* page_ = page();
        if (!page_)
            return false;
        auto* button = qobject_cast<QPushButton*>(page_->component(QStringLiteral("pet.feedButton")));
        if (!button)
            return false;
        // 升级时 MainWindow::onPetLeveled 会 ResultDialog::exec()，模态循环会一直堵住；
        // 用定时器在模态循环内部抓图再关掉，既拿到升级弹窗证据，也让脚本继续跑。
        QTimer::singleShot(60, [] {
            auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!dialog)
                return;
            dialog->grab().save(gDir + QStringLiteral("/pet_levelup_dialog.png"));
            dialog->close();
        });
        button->click();
        QApplication::processEvents();
        return true;
    }

    bool grab(const QString& name)
    {
        QApplication::processEvents();
        QCoreApplication::processEvents();
        const QPixmap shot = window->grab();
        const QString path = gDir + QLatin1Char('/') + name + QStringLiteral(".png");
        return shot.save(path);
    }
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

    if (argc < 2) {
        qWarning("usage: fg_c_petshot <output-dir>");
        return 2;
    }
    gDir = QString::fromLocal8Bit(argv[1]);
    QDir().mkpath(gDir);

    // 三个状态分开进程跑：任一状态出问题不会带崩另外两个。
    // argv[2]: 1 = 空库 Lv.1，2 = 喂到 Lv.2，3 = 喂到满级并继续喂一次。
    const int state = argc > 2 ? QByteArray(argv[2]).toInt() : 0;
    const QSize size(1320, 1000);  // 够高，让“成长进度”卡片整块入镜
    qInfo("state=%d dir=%s", state, qPrintable(gDir));

    if (state == 1) {
        Shell shell(size);
        if (auto* art = shell.window->findChild<QLabel*>(QStringLiteral("pet_art"))) {
            const QPixmap pix = art->pixmap();
            fprintf(stderr, "art label=%dx%d contents=%dx%d pixmap=%dx%d dpr=%.2f\n",
                    art->width(), art->height(),
                    art->contentsRect().width(), art->contentsRect().height(),
                    pix.width(), pix.height(), art->devicePixelRatioF());
            fflush(stderr);
        }
        qInfo("lv1 grab=%d", int(shell.grab(QStringLiteral("pet_lv1_empty"))));
    } else if (state == 2) {
        // 4 次 25 分钟专注 = 80 币；喂 5 次 → 5 币、50 EXP、升 Lv.2（进度 50/150）。
        Shell shell(size);
        shell.fund(4);
        qInfo("funded coins=%lld", static_cast<long long>(shell.repo.ledgerCoins()));
        for (int i = 0; i < 5; ++i) {
            const bool ok = shell.feed();
            const fg::PetSnapshot p = shell.repo.petSnapshot().value;
            qInfo("feed %d -> ok=%d coins=%lld exp=%lld level=%d", i, int(ok),
                  static_cast<long long>(p.coins), static_cast<long long>(p.cumulativeExp), p.level);
        }
        qInfo("lv2 grab=%d", int(shell.grab(QStringLiteral("pet_lv2_after_feeds"))));
    } else if (state == 3) {
        // 12 次 25 分钟 = 240 币；喂 15 次 → 150 EXP 升 Lv.3，进度条隐藏、按钮置灰为「已满级」。
        // 满级后再点一次：按钮已禁用，金币与经验都不再变化（凭证：两张图完全一致）。
        Shell shell(size);
        shell.fund(12);
        for (int i = 0; i < 15; ++i)
            shell.feed();
        qInfo("lv3 grab=%d", int(shell.grab(QStringLiteral("pet_lv3_maxed"))));
        shell.feed();
        qInfo("lv3 again grab=%d", int(shell.grab(QStringLiteral("pet_lv3_feed_after_max"))));
        const fg::PetSnapshot p = shell.repo.petSnapshot().value;
        qInfo("final coins=%lld exp=%lld level=%d",
              static_cast<long long>(p.coins), static_cast<long long>(p.cumulativeExp), p.level);
    }

    return 0;
}
