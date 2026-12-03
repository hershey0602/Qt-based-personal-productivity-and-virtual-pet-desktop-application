#include <QtTest>
#include <QTemporaryDir>
#include <memory>
#include "services/Repository.h"
#include "services/SettingsService.h"
#include "services/TaskManager.h"
#include "services/StatisticsService.h"
#include "services/FocusEngine.h"
#include "services/RewardService.h"
#include "services/PetManager.h"
#include "services/MusicController.h"
#include "services/CompletionCoordinator.h"
#include "services/AppServices.h"
#include "MainWindow.h"
using namespace fg;

// C-F03：真实 Repository + C 服务 + A 的主窗口，跑一遍用户真正会走的路。
// 会话记录由 insertRunningSession/completeSession 写入“已保存的自然完成”，
// 真实等待 25 分钟的证据单独记录在 evidence/C/logs 里，不用这里代替。
class TestCEndToEnd : public QObject {
 Q_OBJECT
private slots:
 void initTestCase();
 void fullLoop_focusToFeedAndSurvivesRestart();
private:
 struct LiveStack {
  explicit LiveStack(const QString& directory)
      : settings(directory), tasks(repo), statistics(repo), focus(repo, settings),
        rewards(repo), pet(repo), music(settings), completion(focus, rewards, repo),
        services(tasks, statistics, focus, pet, settings, music, completion, ModelMode::Live)
  {
  }
  Repository repo;
  SettingsService settings;
  TaskManager tasks;
  StatisticsService statistics;
  FocusEngine focus;
  RewardService rewards;
  PetManager pet;
  MusicController music;
  CompletionCoordinator completion;
  AppServices services;
  std::unique_ptr<MainWindow> window;
 };
 static SessionId addSavedCompletion(Repository& repo,int plannedSeconds=1500);
 static QString labelText(QWidget& root,const QString& objectName);
};

void TestCEndToEnd::initTestCase()
{
 fg::registerMetaTypes();
}

SessionId TestCEndToEnd::addSavedCompletion(Repository& repo,int plannedSeconds)
{
 FocusSession row;
 row.sessionId=QUuid::createUuid().toString(QUuid::WithoutBraces);
 row.taskTitleSnapshot=QStringLiteral("e2e focus 25min");
 row.mode=FocusMode::Focus;
 row.plannedSeconds=plannedSeconds;
 row.elapsedSeconds=0;
 const QDateTime now=QDateTime::currentDateTimeUtc();
 row.startedAtUtc=now.addSecs(-plannedSeconds);
 row.updatedAtUtc=row.startedAtUtc;
 row.status=SessionStatus::Running;
 row.rewardState=RewardState::NotEligible;
 if(!repo.insertRunningSession(row).ok)return {};
 if(!repo.completeSession({row.sessionId,plannedSeconds,now,now.toLocalTime().date()}).ok)return {};
 return row.sessionId;
}

QString TestCEndToEnd::labelText(QWidget& root,const QString& objectName)
{
 auto* label=root.findChild<QLabel*>(objectName);
 return label?label->text():QStringLiteral("<missing>");
}

void TestCEndToEnd::fullLoop_focusToFeedAndSurvivesRestart()
{
 QTemporaryDir dir;
 const QString database=dir.filePath(QStringLiteral("data.sqlite"));
 SessionId sessionId;

 {
  LiveStack stack(dir.path());
  QVERIFY(stack.repo.open(database).ok);
  stack.window=std::make_unique<MainWindow>(stack.services);
  stack.window->show();
  QVERIFY(QTest::qWaitForWindowExposed(stack.window.get()));

  // 1. 已保存的 25 分钟自然完成记录
  sessionId=addSavedCompletion(stack.repo,1500);
  QVERIFY(!sessionId.isEmpty());

  // 2. 结算：20 币，总览与宠物页同步
  stack.completion.settle(sessionId);
  QCoreApplication::processEvents();
  QCOMPARE(labelText(*stack.window,QStringLiteral("dashboard_metric3_value")),QStringLiteral("20 金币"));
  QCOMPARE(stack.repo.petSnapshot().value.coins,Coins(20));

  stack.window->navigate(PageId::Pet);
  QCoreApplication::processEvents();
  QCOMPARE(labelText(*stack.window,QStringLiteral("pet_coins")),QStringLiteral("剩余金币：20 金币"));

  // 3. 界面喂食：5 币 / 10 EXP / 心情 85
  auto* button=stack.window->findChild<QPushButton*>(QStringLiteral("pet_feedButton"));
  QVERIFY(button);
  QVERIFY(button->isEnabled());
  QTest::mouseClick(button,Qt::LeftButton);
  QCoreApplication::processEvents();

  QCOMPARE(labelText(*stack.window,QStringLiteral("pet_coins")),QStringLiteral("剩余金币：5 金币"));
  QCOMPARE(labelText(*stack.window,QStringLiteral("pet_expText")),QStringLiteral("累计经验 10 / 50 EXP"));
  QVERIFY(labelText(*stack.window,QStringLiteral("pet_mood")).contains(QStringLiteral("85")));
  QCOMPARE(labelText(*stack.window,QStringLiteral("pet_feedFootnote")),
           QStringLiteral("-15 金币，+10 EXP，心情 +15"));
  QCOMPARE(stack.repo.petSnapshot().value.coins,Coins(5));
  QCOMPARE(stack.repo.petSnapshot().value.cumulativeExp,qint64(10));

  // 4. 结算结果没有丢失统计口径
  QCOMPARE(stack.services.statistics().value.totalSeconds,qint64(1500));

  QVERIFY(stack.window->close());
  stack.window.reset();
  QVERIFY(stack.repo.close().ok);
 }

 // 5. 关闭重开：钱包与宠物状态来自数据库
 {
  LiveStack stack(dir.path());
  QVERIFY(stack.repo.open(database).ok);
  stack.window=std::make_unique<MainWindow>(stack.services);
  stack.window->show();
  QVERIFY(QTest::qWaitForWindowExposed(stack.window.get()));

  stack.window->navigate(PageId::Pet);
  QCoreApplication::processEvents();
  QCOMPARE(labelText(*stack.window,QStringLiteral("pet_coins")),QStringLiteral("剩余金币：5 金币"));
  QCOMPARE(labelText(*stack.window,QStringLiteral("pet_expText")),QStringLiteral("累计经验 10 / 50 EXP"));
  QVERIFY(labelText(*stack.window,QStringLiteral("pet_mood")).contains(QStringLiteral("85")));
  QCOMPARE(labelText(*stack.window,QStringLiteral("pet_levelTag")),QStringLiteral("Lv.1"));

  // 6. 再次结算同一会话：不重复入账，界面也不多出金币
  stack.completion.settle(sessionId);
  QCoreApplication::processEvents();
  QCOMPARE(stack.repo.petSnapshot().value.coins,Coins(5));
  QCOMPARE(labelText(*stack.window,QStringLiteral("pet_coins")),QStringLiteral("剩余金币：5 金币"));

  QVERIFY(stack.window->close());
  stack.window.reset();
  QVERIFY(stack.repo.close().ok);
 }
}

QTEST_MAIN(TestCEndToEnd)
#include "tst_c_e2e.moc"
