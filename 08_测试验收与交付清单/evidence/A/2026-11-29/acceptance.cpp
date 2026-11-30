#include <QtTest>
#include <QSqlDatabase>
#include <QSqlQuery>
#include "services/Repository.h"
#include "services/PetManager.h"
#include "services/RewardService.h"
#include "services/FocusEngine.h"
#include "services/SettingsService.h"
#include "services/CompletionCoordinator.h"
#include "services/StatisticsService.h"
#include "services/TaskManager.h"
#include "services/MusicController.h"
#include "pages/FocusPage.h"
#include "pages/PetPage.h"
#include "AppComposition.h"
#include "MainWindow.h"
using namespace fg;

class AcceptanceReview : public QObject {
 Q_OBJECT
private:
 static SessionId addCompleted(Repository& repo,int seconds=1500){
  FocusSession row;row.sessionId=QUuid::createUuid().toString(QUuid::WithoutBraces);
  row.taskTitleSnapshot=QStringLiteral("audit focus record");
  row.mode=seconds==1500||seconds==3000?FocusMode::Focus:FocusMode::Custom;
  row.plannedSeconds=seconds;row.startedAtUtc=QDateTime::currentDateTimeUtc().addSecs(-seconds);
  row.updatedAtUtc=row.startedAtUtc;
  if(!repo.insertRunningSession(row).ok)return {};
  auto now=QDateTime::currentDateTimeUtc();
  if(!repo.completeSession({row.sessionId,seconds,now,now.toLocalTime().date()}).ok)return {};
  return row.sessionId;
 }
 static bool fund(Repository& repo,RewardService& reward,int seconds=1500){
  auto id=addCompleted(repo,seconds);return !id.isEmpty()&&reward.settleCompletedSession(id).ok;
 }
 static QSqlDatabase connection(){return QSqlDatabase::database(QSqlDatabase::connectionNames().first());}
 static int ledgerRows(){QSqlQuery query(connection());if(!query.exec("SELECT COUNT(*) FROM coin_ledger")||!query.next())return -1;return query.value(0).toInt();}
private slots:
 void initTestCase(){fg::registerMetaTypes();}
 void c_rewardFeedAndReopen(){
  QTemporaryDir dir;Repository repo;auto path=dir.filePath("data.sqlite");QVERIFY(repo.open(path).ok);
  RewardService rewards(repo);PetManager pet(repo);
  QVERIFY(!pet.feed().ok);QCOMPARE(pet.pet().value.coins,Coins(0));
  auto id=addCompleted(repo);QVERIFY(!id.isEmpty());
  auto first=rewards.settleCompletedSession(id);QVERIFY(first.ok);QCOMPARE(first.value.coins,Coins(20));
  QVERIFY(first.value.newlyCredited);auto again=rewards.settleCompletedSession(id);QVERIFY(again.ok);
  QVERIFY(!again.value.newlyCredited);QCOMPARE(ledgerRows(),1);
  QVERIFY(pet.feed().ok);QCOMPARE(pet.pet().value.coins,Coins(5));
  QVERIFY(repo.close().ok);QVERIFY(repo.open(path).ok);
  auto snapshot=pet.pet();QVERIFY(snapshot.ok);QCOMPARE(snapshot.value.coins,Coins(5));
  QCOMPARE(snapshot.value.cumulativeExp,qint64(10));QCOMPARE(snapshot.value.mood,85);
  QVERIFY(rewards.settleCompletedSession(id).ok);QCOMPARE(ledgerRows(),2);
 }
 void c_actualRewardRollbackThenRetry(){
  QTemporaryDir dir;Repository repo;QVERIFY(repo.open(dir.filePath("data.sqlite")).ok);
  RewardService rewards(repo);auto id=addCompleted(repo);QVERIFY(!id.isEmpty());
  QSqlQuery query(connection());QVERIFY(query.exec("CREATE TEMP TRIGGER audit_fail BEFORE UPDATE OF reward_state ON sessions WHEN NEW.reward_state=2 BEGIN SELECT RAISE(ABORT,'audit reward failure'); END"));
  auto result=rewards.settleCompletedSession(id);QVERIFY(!result.ok);
  QCOMPARE(ledgerRows(),0);QCOMPARE(repo.session(id).value->rewardState,RewardState::Pending);
  QVERIFY(query.exec("DROP TRIGGER audit_fail"));QVERIFY(rewards.settleCompletedSession(id).ok);
  QCOMPARE(ledgerRows(),1);QCOMPARE(repo.petSnapshot().value.coins,Coins(20));
 }
 void c_actualFeedRollbackThenRetry(){
  QTemporaryDir dir;Repository repo;QVERIFY(repo.open(dir.filePath("data.sqlite")).ok);
  RewardService rewards(repo);PetManager pet(repo);QVERIFY(fund(repo,rewards));
  QSqlQuery query(connection());QVERIFY(query.exec("CREATE TEMP TRIGGER audit_fail BEFORE UPDATE ON pet_state BEGIN SELECT RAISE(ABORT,'audit feed failure'); END"));
  QVERIFY(!pet.feed().ok);auto snapshot=pet.pet().value;
  QCOMPARE(snapshot.coins,Coins(20));QCOMPARE(snapshot.cumulativeExp,qint64(0));QCOMPARE(snapshot.mood,70);
  QCOMPARE(ledgerRows(),1);QVERIFY(query.exec("DROP TRIGGER audit_fail"));
  QVERIFY(pet.feed().ok);QCOMPARE(pet.pet().value.coins,Coins(5));QCOMPARE(ledgerRows(),2);
 }
 void c_repeatFeedReturnsOriginalEventReceipt(){
  QTemporaryDir dir;Repository repo;QVERIFY(repo.open(dir.filePath("data.sqlite")).ok);
  RewardService reward(repo);QVERIFY(fund(repo,reward));
  FeedCommand command;command.operationId="audit-feed";
  const auto first=repo.feedPetAtomically(command);QVERIFY(first.ok);
  const auto repeat=repo.feedPetAtomically(command);QVERIFY(repeat.ok);QVERIFY(!repeat.value.newlyApplied);
  // DATABASE_CONTRACT: replay returns the original event receipt with newlyApplied=false.
  QCOMPARE(repeat.value.coinsSpent,first.value.coinsSpent);QCOMPARE(repeat.value.expAdded,first.value.expAdded);
  QCOMPARE(repo.petSnapshot().value.coins,Coins(5));QCOMPARE(ledgerRows(),2);
 }
 void c_thresholdsAndMaxLevelMustStillFeed(){
  QTemporaryDir dir;Repository repo;QVERIFY(repo.open(dir.filePath("data.sqlite")).ok);
  RewardService reward(repo);PetManager pet(repo);
  for(int i=0;i<5;++i)QVERIFY(fund(repo,reward,5400));
  for(int i=0;i<15;++i){QVERIFY(pet.feed().ok);if(i==4)QCOMPARE(pet.pet().value.level,2);}
  auto before=pet.pet().value;QCOMPARE(before.level,3);QCOMPARE(before.cumulativeExp,qint64(150));
  QVERIFY(before.coins>=15);auto result=pet.feed();
  qInfo()<<"MAX_LEVEL_FEED"<<"ok="<<result.ok<<"coins="<<before.coins<<"exp="<<before.cumulativeExp<<result.error.message;
  QVERIFY2(result.ok,"C05/C-T07 requires feeding at Lv3 with -15 coins and +10 EXP");
  QCOMPARE(result.value.pet.level,3);QCOMPARE(result.value.pet.coins,before.coins-15);
  QCOMPARE(result.value.pet.cumulativeExp,qint64(160));
 }
 void a_liveAssemblyAndSharedRefresh(){
  QTemporaryDir dir;AppComposition composition(dir.path(),ModelMode::Live);QVERIFY(composition.initialize().ok);
  auto& services=composition.services();QCOMPARE(services.modelMode(),ModelMode::Live);
  MainWindow window(services);window.show();TaskDraft draft;draft.title="audit today task";
  draft.dueAtUtc=QDateTime::currentDateTimeUtc();QVERIFY(services.saveTask(draft,std::nullopt).ok);
  QCoreApplication::processEvents();QVERIFY(window.findChild<QCheckBox*>("dashboard_row1_check"));
  QVERIFY(services.savePreferences({50,10,false}).ok);QCOMPARE(services.focus().config.minutes,50);
  for(int i=0;i<7;++i)window.navigate(PageId(i));QCOMPARE(window.findChildren<LayoutPage*>().size(),7);
  QCOMPARE(services.music().snapshot().state,PlaybackState::Stopped);
  QVERIFY(window.close());
 }
 void c_realCrossPageBalanceAndFeed(){
  QTemporaryDir dir;Repository repo;QVERIFY(repo.open(dir.filePath("data.sqlite")).ok);
  SettingsService settings(dir.path());QVERIFY(settings.load().ok);
  TaskManager tasks(repo);StatisticsService statistics(repo);FocusEngine focus(repo,settings);
  RewardService rewards(repo);PetManager pet(repo);MusicController music(settings);
  CompletionCoordinator completion(focus,rewards,repo);
  AppServices services(tasks,statistics,focus,pet,settings,music,completion,ModelMode::Live);
  MainWindow window(services);window.show();
  auto id=addCompleted(repo);QVERIFY(!id.isEmpty());completion.settle(id);
  QCoreApplication::processEvents();
  auto coins=window.findChild<QLabel*>("dashboard_metric3_value");QVERIFY(coins);
  QCOMPARE(coins->text(),QStringLiteral("20 金币"));
  window.navigate(PageId::Pet);auto button=window.findChild<QPushButton*>("pet_feedButton");QVERIFY(button);
  QTest::mouseClick(button,Qt::LeftButton);QCoreApplication::processEvents();
  QCOMPARE(repo.petSnapshot().value.coins,Coins(5));QCOMPARE(coins->text(),QStringLiteral("5 金币"));
  QCOMPARE(window.findChild<QLabel*>("pet_coins")->text(),QStringLiteral("5 金币"));
  QCOMPARE(services.statistics().value.totalSeconds,qint64(1500));QVERIFY(window.close());
 }
 void d_failedSettingsWriteKeepsSnapshot(){
  QTemporaryDir dir;QString blocked=dir.filePath("blocked");QFile file(blocked);
  QVERIFY(file.open(QIODevice::WriteOnly));file.close();SettingsService settings(blocked+"/app.ini");
  QVERIFY(settings.load().ok);QSignalSpy changed(&settings,&ISettingsService::preferencesChanged);
  auto result=settings.savePreferences({50,10,false});QVERIFY(!result.ok);
  QCOMPARE(settings.preferences().defaultFocusMinutes,25);QCOMPARE(settings.preferences().defaultRestMinutes,5);
  QVERIFY(settings.preferences().completionSoundEnabled);QCOMPARE(changed.count(),0);
 }
 void bd_settingChangesApplyToNextRound(){
  QTemporaryDir dir;Repository repo;QVERIFY(repo.open(dir.filePath("data.sqlite")).ok);
  SettingsService settings(dir.path());QVERIFY(settings.load().ok);TaskManager tasks(repo);
  TaskDraft draft;draft.title="associated focus";auto task=tasks.saveTask(draft,std::nullopt);QVERIFY(task.ok);
  FocusEngine focus(repo,settings);QObject::connect(&settings,&ISettingsService::preferencesChanged,&focus,&IFocusEngine::onPreferencesChanged);
  FocusConfig config;config.taskId=task.value.id;QVERIFY(focus.configure(config).ok);
  auto started=focus.start();QVERIFY(started.ok);QVERIFY(settings.savePreferences({50,10,false}).ok);
  QCOMPARE(focus.snapshot().config.minutes,25);QVERIFY(focus.abandon(started.value).ok);
  QVERIFY(focus.prepareNextRound(FocusMode::Focus).ok);QCOMPARE(focus.snapshot().config.minutes,50);
 }
 void b_restHasControllableSession(){
  QTemporaryDir dir;Repository repo;QVERIFY(repo.open(dir.filePath("data.sqlite")).ok);
  SettingsService settings(dir.path());QVERIFY(settings.load().ok);FocusEngine engine(repo,settings);
  FocusConfig config;config.mode=FocusMode::Rest;config.minutes=5;QVERIFY(engine.configure(config).ok);
  QVERIFY(engine.start().ok);auto snapshot=engine.snapshot();
  QVERIFY2(snapshot.sessionId.has_value(),"Rest pause/resume/abandon and application close require an in-memory session ID");
  QVERIFY(engine.pause(*snapshot.sessionId).ok);QVERIFY(engine.resume(*snapshot.sessionId).ok);
  QVERIFY(engine.abandon(*snapshot.sessionId).ok);QVERIFY(repo.statistics(QDate::currentDate()).value.history.isEmpty());
 }
 void d_currentRemovalMustStop(){
  QTemporaryDir dir;SettingsService settings(dir.filePath("app.ini"));QVERIFY(settings.load().ok);
  const auto first=dir.filePath("first.wav"),second=dir.filePath("second.wav");
  QVERIFY(QFile::copy(":/fg/UI_ASSETS/audio/sfx_focus_complete.wav",first));
  QVERIFY(QFile::copy(first,second));MusicPreferences preferences;preferences.localPaths={first,second};preferences.volume=0;
  QVERIFY(settings.saveMusicPreferences(preferences).ok);MusicController music(settings);QVERIFY(music.loadPlaylist().ok);
  QVERIFY(music.select(0).ok);QVERIFY(music.playPause().ok);QTRY_COMPARE(music.snapshot().state,PlaybackState::Playing);
  QVERIFY(music.remove(0).ok);QTest::qWait(100);QCOMPARE(music.snapshot().state,PlaybackState::Stopped);
  QVERIFY(QFileInfo::exists(first));QCOMPARE(music.snapshot().currentIndex.value_or(-1),0);
 }
 void b_freeFocusCanStart(){
  QTemporaryDir dir;Repository repo;QVERIFY(repo.open(dir.filePath("data.sqlite")).ok);
  SettingsService settings(dir.path());QVERIFY(settings.load().ok);FocusEngine engine(repo,settings);
  auto result=engine.start();qInfo()<<"FREE_FOCUS"<<result.ok<<result.error.diagnostic;
  QVERIFY2(result.ok,"Unassociated focus must start without a NOT NULL task_title_snapshot error");
  QVERIFY(engine.abandon(result.value).ok);
 }
 void b_customDefaultChoiceIsApplied(){
  QTemporaryDir dir;AppComposition composition(dir.path(),ModelMode::Live);QVERIFY(composition.initialize().ok);
  FocusPage page(composition.services());
  auto combo=qobject_cast<QComboBox*>(page.component("focus.customMinutes"));QVERIFY(combo);
  QCOMPARE(combo->currentText().toInt(),15);
  emit page.actionRequested("mode.custom");
  auto snapshot=composition.services().focus();
  QVERIFY2(snapshot.config.mode==FocusMode::Custom&&snapshot.config.minutes==15,
           "Clicking Custom must apply the visible initial 15-minute selection");
 }
 void b_pendingRewardOffersRetry(){
  QTemporaryDir dir;AppComposition composition(dir.path(),ModelMode::Live);QVERIFY(composition.initialize().ok);
  FocusPage page(composition.services());FocusSnapshot pending;pending.state=FocusState::RewardPending;
  pending.sessionId="audit-pending";page.refreshTimerOnly(pending);
  QVERIFY2(page.component("focus.retry")->isEnabled(),"RewardPending needs a usable retry action");
 }
};
QTEST_MAIN(AcceptanceReview)
#include "acceptance.moc"
