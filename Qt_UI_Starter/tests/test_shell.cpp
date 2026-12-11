#include <QtTest>
#include <QSvgRenderer>
#include <QSqlDatabase>
#include "AppComposition.h"
#include "MainWindow.h"
#include "mocks/MockPorts.h"
#include "ui/ConfirmDialog.h"
#include "ui/ResultDialog.h"
#include "pages/DashboardPage.h"
#include "pages/TaskPage.h"
#include "pages/FocusPage.h"
using namespace fg;

// A-owned contract probes. These are test fixtures, not business implementations.
static void captureEvidence(QWidget& widget,const QString& name){const auto directory=qEnvironmentVariable("FG_EVIDENCE_DIR");if(directory.isEmpty())return;QDir().mkpath(directory);widget.grab().save(directory+"/"+name+".png");}
static AppError failed(){return {AppErrorCode::Persistence,QStringLiteral("测试注入保存失败"),"injected"};}
struct TaskProbe : MockTaskManager {
 QVector<Task> rows;bool failRead=false;bool failWrite=false;int writes=0;
 Result<QVector<Task>> listTasks(const TaskFilter&)const override{if(failRead)return {false,{},failed()};return {true,rows,{}};}
 Result<std::optional<Task>> task(TaskId id)const override{for(const auto& row:rows)if(row.id==id)return {true,row,{}};return {true,std::nullopt,{}};}
 OperationResult setTaskDone(TaskId id,bool completed)override{++writes;if(failWrite)return {false,failed()};for(auto& row:rows)if(row.id==id)row.completed=completed;emit tasksChanged();return {true,{}};}
};
struct StatisticsProbe : MockStatisticsService {
 TaskProbe& tasks;bool failRead=false;int* reads=nullptr;
 explicit StatisticsProbe(TaskProbe& t):tasks(t){}
 Result<QVector<Task>> todayTasks()const override{if(failRead)return {false,{},failed()};return {true,tasks.rows,{}};}
 Result<StatisticsSnapshot> statistics()const override{if(reads)++*reads;if(failRead)return {false,{},failed()};StatisticsSnapshot value;value.todaySeconds=1500;value.totalSeconds=3000;value.tasks.total=tasks.rows.size();for(auto t:tasks.rows)if(t.completed)++value.tasks.completed;for(int i=6;i>=0;--i)value.last7Days.append({QDate::currentDate().addDays(-i),i==0?1500:0});return {true,value,{}};}
};
struct RepositoryProbe : MockRepository {
 QHash<SessionId,FocusSession> rows;
 Result<std::optional<FocusSession>> session(const SessionId& id)const override{if(rows.contains(id))return {true,rows[id],{}};return {true,std::nullopt,{}};}
 Result<QVector<FocusSession>> pendingCompletions()const override{QVector<FocusSession> result;for(auto row:rows)if(row.status==SessionStatus::Completed && row.rewardState==RewardState::Pending)result<<row;return {true,result,{}};}
};
struct FocusProbe : MockFocusEngine {
 RepositoryProbe& repository;FocusSnapshot current;std::optional<CompletionResult> last;
 bool failSave=false,failAbandon=false;int saves=0,abandons=0,applied=0,starts=0,preferencesReceived=0;
 explicit FocusProbe(RepositoryProbe& r):repository(r){}
 FocusSnapshot snapshot()const override{return current;}
 std::optional<CompletionResult> lastCompletion()const override{return last;}
 OperationResult configure(const FocusConfig& config)override{if(current.state!=FocusState::Idle && current.state!=FocusState::Completed)return {false,{AppErrorCode::ActiveSessionConflict,QStringLiteral("已有专注"),{}}};current.config=config;current.remainingSeconds=current.plannedSeconds=config.minutes*60;current.state=FocusState::Idle;emit focusChanged(current);return {true,{}};}
 Result<SessionId> start()override{++starts;return {false,{},notImplemented()};}
 OperationResult abandon(const SessionId& id)override{++abandons;if(failAbandon)return {false,failed()};if(current.sessionId!=id)return {false,{AppErrorCode::StaleSession,QStringLiteral("会话过期"),{}}};current.state=FocusState::Idle;return {true,{}};}
 OperationResult retryCompletionSave(const SessionId& id)override{++saves;if(failSave)return {false,failed()};auto& row=repository.rows[id];row.sessionId=id;row.status=SessionStatus::Completed;row.rewardState=RewardState::Pending;current.state=FocusState::RewardPending;emit completionPersisted(id);return {true,{}};}
 void applySettlementSuccess(const SettlementReceipt& receipt)override{++applied;last=CompletionResult{receipt.sessionId,25,receipt.coins,RewardState::Settled};if(current.sessionId==receipt.sessionId)current.state=FocusState::Completed;}
 void applySettlementFailure(const SessionId& id,const AppError&)override{if(current.sessionId==id)current.state=FocusState::RewardPending;}
 void onPreferencesChanged(fg::Preferences)override{++preferencesReceived;}
};
struct RewardProbe : MockRewardService {
 RepositoryProbe& repository;QSet<SessionId> credited;QSet<SessionId> failures;int calls=0;
 explicit RewardProbe(RepositoryProbe& r):repository(r){}
 Result<SettlementReceipt> settleCompletedSession(const SessionId& id)override{++calls;if(failures.contains(id))return {false,{},failed()};SettlementReceipt receipt;receipt.sessionId=id;receipt.coins=20;receipt.newlyCredited=!credited.contains(id);credited.insert(id);repository.rows[id].rewardState=RewardState::Settled;return {true,receipt,{}};}
};
struct PetProbe : MockPetManager {
 PetSnapshot value;
 Result<PetSnapshot> pet()const override{return {true,value,{}};}
};
struct Fixture {
 RepositoryProbe repository;MockSettingsService settings;TaskProbe tasks;StatisticsProbe statistics{tasks};
 FocusProbe focus{repository};RewardProbe rewards{repository};PetProbe pet;MockMusicController music;
 CompletionCoordinator completion{focus,rewards,repository};
 AppServices services{tasks,statistics,focus,pet,settings,music,completion,ModelMode::Demo};
 void completed(const QString& id){FocusSession row;row.sessionId=id;row.status=SessionStatus::Completed;row.rewardState=RewardState::Pending;repository.rows[id]=row;focus.current.sessionId=id;focus.current.state=FocusState::RewardPending;}
};

struct StartupSettings : MockSettingsService {
 using MockSettingsService::MockSettingsService;
 OperationResult load() override { return {true,{}}; }
};
struct StartupRepository : MockRepository {
 int& closes;
 StartupRepository(int& count,QObject* parent):MockRepository(parent),closes(count){}
 OperationResult open(const QString&) override { return {true,{}}; }
 OperationResult recoverInterruptedSessions(const QDateTime&) override { return {false,failed()}; }
 OperationResult close() override { ++closes;return {true,{}}; }
};

class ShellTest : public QObject {
 Q_OBJECT
private slots:
 void initTestCase(){fg::registerMetaTypes();QFont f("Microsoft YaHei");f.setPixelSize(14);qApp->setFont(f);QFile qss(":/fg/main.qss");if(qss.open(QIODevice::ReadOnly))qApp->setStyleSheet(QString::fromUtf8(qss.readAll()));}
 void navigation(){AppComposition c({},ModelMode::Demo);QVERIFY(c.initialize().ok);MainWindow w(c.services());w.show();auto stack=w.findChild<QStackedWidget*>("main_pages");QCOMPARE(stack->count(),8);auto originals=w.findChildren<LayoutPage*>();QStringList keys={"dashboard","tasks","focus","pet","statistics","music","settings","review"};for(int round=0;round<3;++round)for(int i=0;i<8;++i){auto b=w.findChild<QPushButton*>("nav_"+keys[i]);QVERIFY(b);QTest::mouseClick(b,Qt::LeftButton);QCOMPARE(stack->currentIndex(),i);}auto after=w.findChildren<LayoutPage*>();QCOMPARE(after.size(),originals.size());for(auto page:originals)QVERIFY(after.contains(page));}
 void resources(){QDirIterator it(":/fg",QDir::Files,QDirIterator::Subdirectories);int count=0;while(it.hasNext()){auto path=it.next();QFile f(path);QVERIFY2(f.open(QIODevice::ReadOnly),qPrintable(path));QVERIFY(f.size()>0);if(path.endsWith(".svg")){QSvgRenderer r(path);QVERIFY2(r.isValid(),qPrintable(path));}if(path.endsWith(".png"))QVERIFY(!QImage(path).isNull());++count;}QVERIFY(count>=50);QVERIFY(QFile::exists(":/fg/UI_ASSETS/pets/pet_clap.png"));QVERIFY(QFile::exists(":/fg/UI_ASSETS/pets/pet_spin.png"));}
 void demoDefaults(){AppComposition c({},ModelMode::Demo);QVERIFY(c.initialize().ok);auto& s=c.services();QVERIFY(s.listTasks({}).value.isEmpty());QCOMPARE(s.pet().value.coins,0);QCOMPARE(s.pet().value.mood,70);QCOMPARE(s.statistics().value.last7Days.size(),7);QVERIFY(!s.startFocus().ok);QCOMPARE(s.feedPet().error.code,AppErrorCode::NotImplemented);QVERIFY(!s.saveTask({},std::nullopt).ok);QVERIFY(!s.savePreferences({}).ok);}
 void presetDoesNotStart(){AppComposition c({},ModelMode::Demo);QVERIFY(c.initialize().ok);MainWindow w(c.services());w.openFocusPreset(50);QCOMPARE(c.services().focus().state,FocusState::Idle);QCOMPARE(c.services().focus().remainingSeconds,3000);w.navigate(PageId::Music);w.navigate(PageId::Focus);QCOMPARE(c.services().focus().remainingSeconds,3000);}
 void failedCommitKeepsDialog(){ConfirmDialog d("title","body","save");d.setCommitAction([]{return OperationResult{false,{AppErrorCode::Persistence,"保存失败",{}}};});d.show();QTest::mouseClick(d.findChild<QPushButton*>("confirm_submit"),Qt::LeftButton);QVERIFY(d.isVisible());QCOMPARE(d.result(),0);}
 void liveRequiresDataDirectory(){AppComposition c({},ModelMode::Live);auto result=c.initialize();QVERIFY(!result.ok);QCOMPARE(result.error.code,AppErrorCode::Persistence);QVERIFY(c.children().isEmpty());c.shutdown();c.shutdown();}
 void dashboardUsesSnapshotsAndAllRows(){
  Fixture f;for(int i=1;i<=4;++i){Task task;task.id=i;task.title=QStringLiteral("接口测试任务 %1").arg(i);task.dueAtUtc=QDateTime::currentDateTimeUtc();f.tasks.rows<<task;}
  f.pet.value={75,160,90,3};DashboardPage page(f.services);page.show();
  QCOMPARE(page.findChild<QLabel*>("dashboard_metric1_value")->text(),QStringLiteral("25 分钟"));
  QCOMPARE(page.findChild<QLabel*>("dashboard_metric2_value")->text(),QString("0 / 4"));
  QVERIFY(page.findChild<QLabel*>("dashboard_petStatus")->text().contains(QStringLiteral("已满级")));
  QVERIFY(page.findChild<QLabel*>("dashboard_date")->text().contains(QString::number(QDate::currentDate().year())));
  QVERIFY(page.findChild<QCheckBox*>("dashboard_row3_check"));QVERIFY(page.findChild<QCheckBox*>("dashboard_row4_check"));
  auto check=page.findChild<QCheckBox*>("dashboard_row1_check");check->setChecked(true);QCOMPARE(f.tasks.writes,1);QVERIFY(f.tasks.rows[0].completed);QCOMPARE(f.pet.value.coins,75);
  f.tasks.failWrite=true;QSignalSpy errors(&f.services,&AppServices::notice);check->setChecked(false);QVERIFY(check->isChecked());QCOMPARE(errors.count(),1);QCOMPARE(f.pet.value.coins,75);captureEvidence(page,"dashboard_contract_fixture");
 }
 void dashboardReadFailureCanRetry(){Fixture f;f.statistics.failRead=true;f.tasks.failRead=true;DashboardPage page(f.services);QCOMPARE(page.findChild<QLabel*>("dashboard_metric1_value")->text(),QStringLiteral("读取失败"));QVERIFY(page.findChild<QPushButton*>("dashboard_retryTasks"));f.statistics.failRead=false;f.tasks.failRead=false;page.refresh();QCOMPARE(page.findChild<QLabel*>("dashboard_metric1_value")->text(),QStringLiteral("25 分钟"));}

 void taskRowsAndDetailsKeepTheirLayout(){
  Fixture f;Task one;one.id=1;one.title=QStringLiteral("离散数学补笔记");one.note=QStringLiteral("复习逻辑与集合，整理本周的学习笔记。");f.tasks.rows={one};
  TaskPage page(f.services);page.resize(1000,800);page.show();page.selectTask(1);QTest::qWait(20);
  auto row=page.findChild<QFrame*>("task_row_1");QVERIFY(row);QCOMPARE(row->height(),88);
  Task two=one;two.id=2;two.title=QStringLiteral("背单词");f.tasks.rows<<two;page.refresh();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);QTest::qWait(20);
  row=page.findChild<QFrame*>("task_row_1");QCOMPARE(row->height(),88);QCOMPARE(page.findChild<QFrame*>("task_row_2")->height(),88);
  auto title=row->findChild<QPushButton*>("task_select_1");auto edit=row->findChild<QPushButton*>("task_edit_1");QVERIFY(title);QVERIFY(edit);
  QCOMPARE(title->mapTo(row,title->rect().center()).y(),edit->mapTo(row,edit->rect().center()).y());
  for(int i=0;i<8;++i){page.selectTask(i%2+1);QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);}
  auto fields=page.component("tasks.fields");QCOMPARE(fields->layout()->count(),5);QCOMPARE(fields->findChildren<QPushButton*>().size(),2);
  page.selectTask(1);QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);QTest::qWait(20);
  auto detailLayout=fields->layout();for(int i=1;i<detailLayout->count();++i)QVERIFY(detailLayout->itemAt(i-1)->geometry().bottom()<detailLayout->itemAt(i)->geometry().top());
  captureEvidence(page,"tasks_two_rows");f.tasks.rows.removeLast();page.refresh();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);QTest::qWait(20);QCOMPARE(page.findChild<QFrame*>("task_row_1")->height(),88);captureEvidence(page,"tasks_single_row");
 }
 void dashboardAllAndTodayTabs(){
  Fixture f;for(int i=1;i<=5;++i){Task task;task.id=i;task.title=QString("事项 %1").arg(i);if(i<=2)task.dueAtUtc=QDateTime::currentDateTimeUtc();else if(i==3)task.dueAtUtc=QDateTime::currentDateTimeUtc().addDays(1);f.tasks.rows<<task;}
  DashboardPage page(f.services);page.resize(1100,1000);page.show();auto all=page.findChild<QPushButton*>("dashboard_filterAll");auto today=page.findChild<QPushButton*>("dashboard_filterToday");QVERIFY(all&&today);QVERIFY(all->isChecked());QVERIFY(page.findChild<QCheckBox*>("dashboard_row5_check"));
  today->click();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);QVERIFY(today->isChecked());QVERIFY(!all->isChecked());QVERIFY(page.findChild<QCheckBox*>("dashboard_row1_check"));QVERIFY(!page.findChild<QCheckBox*>("dashboard_row3_check"));page.refresh();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);QVERIFY(!page.findChild<QCheckBox*>("dashboard_row5_check"));QTest::qWait(30);captureEvidence(page,"dashboard_today");
  all->click();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);QVERIFY(page.findChild<QCheckBox*>("dashboard_row5_check"));QTest::qWait(30);captureEvidence(page,"dashboard_all");
 }

 void refreshIsQueuedAndKeepsFilters(){Fixture f;MainWindow w(f.services);auto filter=w.findChild<QLineEdit*>("tasks_search");filter->setText("keep-filter");int reads=0;f.statistics.reads=&reads;emit f.tasks.tasksChanged();emit f.tasks.tasksChanged();QCOMPARE(reads,0);QCoreApplication::processEvents();QVERIFY(reads>0);w.navigate(PageId::Music);w.navigate(PageId::Tasks);QCOMPARE(filter->text(),QString("keep-filter"));}
 void completionAppliesBeforeNotificationAndDoesNotDuplicate(){
  Fixture f;f.completed("one");bool ordered=false;connect(&f.completion,&CompletionCoordinator::settlementCompleted,&f.services,[&]{ordered=f.focus.applied>0 && f.focus.current.state==FocusState::Completed;});
  QSignalSpy income(&f.services,&AppServices::focusCompleted);emit f.focus.completionPersisted("one");QVERIFY(ordered);QCOMPARE(income.count(),1);QCOMPARE(f.rewards.credited.size(),1);
  emit f.focus.completionPersisted("one");QCOMPARE(income.count(),1);QCOMPARE(f.rewards.credited.size(),1);
 }
 void unsavedCompletionNeverCallsRewards(){Fixture f;f.focus.current.state=FocusState::SaveFailed;f.focus.current.sessionId="unsaved";f.focus.failSave=true;auto result=f.services.retryFocusCompletion("unsaved");QVERIFY(!result.ok);QCOMPARE(f.focus.saves,1);QCOMPARE(f.rewards.calls,0);QCOMPARE(f.focus.current.sessionId.value(),QString("unsaved"));QVERIFY(!f.completion.retry("unknown").ok);QCOMPARE(f.rewards.calls,0);}
 void savedCompletionSettlesAfterSave(){Fixture f;f.focus.current.state=FocusState::SaveFailed;f.focus.current.sessionId="saved";QVERIFY(f.services.retryFocusCompletion("saved").ok);QCOMPARE(f.focus.saves,1);QCOMPARE(f.rewards.calls,1);QCOMPARE(f.focus.current.state,FocusState::Completed);}
 void recoveryContinuesPastOneFailure(){Fixture f;f.completed("bad");f.completed("good");f.rewards.failures.insert("bad");QSignalSpy errors(&f.completion,&CompletionCoordinator::settlementFailed);QVERIFY(!f.completion.retryPending().ok);QVERIFY(f.rewards.credited.contains("good"));QCOMPARE(f.repository.rows["bad"].status,SessionStatus::Completed);QCOMPARE(f.repository.rows["bad"].rewardState,RewardState::Pending);QCOMPARE(errors.count(),1);f.rewards.failures.clear();QVERIFY(f.completion.retryPending().ok);QCOMPARE(f.rewards.credited.size(),2);const int calls=f.rewards.calls;QVERIFY(f.completion.retryPending().ok);QCOMPARE(f.rewards.calls,calls);}
 void synchronousRetryShowsOneError(){Fixture f;f.completed("pending");f.rewards.failures.insert("pending");QSignalSpy notices(&f.services,&AppServices::notice);const auto result=f.services.retryFocusCompletion("pending");QVERIFY(!result.ok);QCOMPARE(notices.count(),0);QCOMPARE(f.focus.current.state,FocusState::RewardPending);}
 void completionElsewhereShowsCelebration(){Fixture f;f.completed("elsewhere");MainWindow w(f.services);w.navigate(PageId::Tasks);w.show();emit f.focus.completionPersisted("elsewhere");auto page=w.findChild<QWidget*>("celebration_page");QVERIFY(page);QVERIFY(page->isVisible());QVERIFY(!QApplication::activeModalWidget());auto button=page->findChild<QPushButton*>("celebration_continue");QVERIFY(button);QTest::mouseClick(button,Qt::LeftButton);QVERIFY(!page->isVisible());}
 void settingsSignalIsForwardedOnce(){Fixture f;QSignalSpy changed(&f.services,&AppServices::preferencesChanged);emit f.settings.preferencesChanged({50,10,false});QCOMPARE(changed.count(),1);QCOMPARE(f.focus.preferencesReceived,1);}
 void closeCancelAndPersistenceFailure(){
  Fixture f;f.focus.current.state=FocusState::Running;f.focus.current.sessionId="active";MainWindow w(f.services);w.show();
  QTimer::singleShot(0,&w,[&]{auto d=qobject_cast<ConfirmDialog*>(QApplication::activeModalWidget());QVERIFY(d);d->reject();});QVERIFY(!w.close());QCOMPARE(f.focus.abandons,0);
  f.focus.failAbandon=true;QTimer::singleShot(0,&w,[&]{auto d=qobject_cast<ConfirmDialog*>(QApplication::activeModalWidget());QVERIFY(d);QTest::mouseClick(d->findChild<QPushButton*>("confirm_submit"),Qt::LeftButton);QVERIFY(d->isVisible());captureEvidence(*d,"confirm_save_failure_fixture");d->reject();});QVERIFY(!w.close());QCOMPARE(f.focus.abandons,1);QCOMPARE(f.rewards.calls,0);QCOMPARE(f.focus.current.state,FocusState::Running);
  f.focus.failAbandon=false;QTimer::singleShot(0,&w,[&]{auto d=qobject_cast<ConfirmDialog*>(QApplication::activeModalWidget());QVERIFY(d);QTest::mouseClick(d->findChild<QPushButton*>("confirm_submit"),Qt::LeftButton);});QVERIFY(w.close());QCOMPARE(f.focus.abandons,2);
 }
 void completingDuringExitDoesNotAbandon(){Fixture f;f.focus.current.state=FocusState::Running;f.focus.current.sessionId="race";MainWindow w(f.services);w.show();QTimer::singleShot(0,&w,[&]{auto d=qobject_cast<ConfirmDialog*>(QApplication::activeModalWidget());QVERIFY(d);f.focus.current.state=FocusState::RewardPending;QTest::mouseClick(d->findChild<QPushButton*>("confirm_submit"),Qt::LeftButton);});QVERIFY(w.close());QCOMPARE(f.focus.abandons,0);}
 void saveFailureCanBeDiscardedOnExit(){Fixture f;f.focus.current.state=FocusState::SaveFailed;f.focus.current.sessionId="save";MainWindow w(f.services);w.show();QTimer::singleShot(0,&w,[]{auto d=qobject_cast<ConfirmDialog*>(QApplication::activeModalWidget());QVERIFY(d);d->findChild<QPushButton*>("confirm_submit")->click();});QVERIFY(w.close());QCOMPARE(f.focus.abandons,1);QCOMPARE(f.focus.saves,0);QCOMPARE(f.rewards.calls,0);}
 void liveFailureCleansObjects(){
  QTemporaryDir directory;QVERIFY(directory.isValid());AppComposition c(directory.path(),ModelMode::Live);
  int closes=0;QPointer<QObject> settings,repository;
  c.settingsFactory_=[&](QObject* parent){auto object=new StartupSettings(parent);settings=object;return object;};
  c.repositoryFactory_=[&](QObject* parent){auto object=new StartupRepository(closes,parent);repository=object;return object;};
  for(int attempt=1;attempt<=2;++attempt){
   auto result=c.initialize();QVERIFY(!result.ok);QCOMPARE(result.error.code,AppErrorCode::Persistence);
   QCOMPARE(result.error.diagnostic,QString("injected"));QVERIFY(settings.isNull());QVERIFY(repository.isNull());
   QCOMPARE(closes,attempt);QVERIFY(c.children().isEmpty());c.shutdown();c.shutdown();QCOMPARE(closes,attempt);
  }
 }
#ifdef FG_TEST_LIVE_SERVICES
 void liveSecondInstanceCannotInterruptFocus(){
  QTemporaryDir directory;AppComposition first(directory.path(),ModelMode::Live);QVERIFY(first.initialize().ok);
  auto started=first.services().startFocus();QVERIFY(started.ok);
  AppComposition second(directory.path(),ModelMode::Live);auto rejected=second.initialize();
  QVERIFY(!rejected.ok);QCOMPARE(rejected.error.code,AppErrorCode::ActiveSessionConflict);
  auto row=first.repository_->session(started.value);QVERIFY(row.ok);QVERIFY(row.value);QCOMPARE(row.value->status,SessionStatus::Running);
  QVERIFY(first.services().pauseFocus(started.value).ok);
  QVERIFY(!second.initialize().ok);row=first.repository_->session(started.value);QCOMPARE(row.value->status,SessionStatus::Paused);
  QVERIFY(first.services().abandonFocus(started.value).ok);first.shutdown();
  QVERIFY(second.initialize().ok);second.shutdown();
 }
 void liveExitWhileRunningPausedOrResting(){
  for(int scenario=0;scenario<3;++scenario){
   QTemporaryDir directory;AppComposition c(directory.path(),ModelMode::Live);QVERIFY(c.initialize().ok);
   if(scenario==2){FocusConfig config;config.mode=FocusMode::Rest;config.minutes=5;QVERIFY(c.services().configureFocus(config).ok);}
   auto started=c.services().startFocus();QVERIFY(started.ok);
   if(scenario==1)QVERIFY(c.services().pauseFocus(started.value).ok);
   MainWindow w(c.services());w.show();
   QTimer::singleShot(0,&w,[&]{auto d=qobject_cast<ConfirmDialog*>(QApplication::activeModalWidget());QVERIFY(d);QTest::mouseClick(d->findChild<QPushButton*>("confirm_submit"),Qt::LeftButton);if(d->isVisible())d->reject();});
   QVERIFY(w.close());QCOMPARE(c.services().focus().state,FocusState::Idle);QCOMPARE(c.services().pet().value.coins,0);
   if(scenario!=2){auto row=c.repository_->session(started.value);QVERIFY(row.ok);QVERIFY(!row.value);QVERIFY(c.services().statistics().value.history.isEmpty());}
  }
 }
 void liveAlreadyAbandonedRecordCanStop(){
  QTemporaryDir directory;AppComposition c(directory.path(),ModelMode::Live);QVERIFY(c.initialize().ok);
  auto started=c.services().startFocus();QVERIFY(started.ok);
  QVERIFY(c.repository_->recoverInterruptedSessions(QDateTime::currentDateTimeUtc()).ok);
  QVERIFY(c.services().abandonFocus(started.value).ok);QCOMPARE(c.services().focus().state,FocusState::Idle);
  QCOMPARE(c.services().pet().value.coins,0);
 }

 void liveAbandonYesNoDiscardsOnlyThisSession(){
  QTemporaryDir directory;AppComposition c(directory.path(),ModelMode::Live);QVERIFY(c.initialize().ok);TaskDraft draft;draft.title=QStringLiteral("保留的任务");QVERIFY(c.services().saveTask(draft,std::nullopt).ok);
  auto started=c.services().startFocus();QVERIFY(started.ok);FocusPage page(c.services());page.show();
  QTimer::singleShot(0,&page,[]{auto d=qobject_cast<ConfirmDialog*>(QApplication::activeModalWidget());QVERIFY(d);QCOMPARE(d->findChild<QPushButton*>("confirm_cancel")->text(),QStringLiteral("否"));d->findChild<QPushButton*>("confirm_cancel")->click();});emit page.actionRequested("focus.abandon");QCOMPARE(c.services().focus().state,FocusState::Running);QVERIFY(c.repository_->session(started.value).value);
  QTimer::singleShot(0,&page,[]{auto d=qobject_cast<ConfirmDialog*>(QApplication::activeModalWidget());QVERIFY(d);QCOMPARE(d->findChild<QPushButton*>("confirm_submit")->text(),QStringLiteral("是"));d->findChild<QPushButton*>("confirm_submit")->click();if(d->isVisible())d->reject();});emit page.actionRequested("focus.abandon");
  QCOMPARE(c.services().focus().state,FocusState::Idle);QVERIFY(!c.repository_->session(started.value).value);QVERIFY(c.services().statistics().value.history.isEmpty());QCOMPARE(c.services().listTasks({}).value.size(),1);QCOMPARE(c.services().pet().value.coins,0);
  QVERIFY(c.services().abandonFocus(started.value).error.code==AppErrorCode::StaleSession);MainWindow window(c.services());window.show();QVERIFY(window.close());
 }

 void liveRoundTripRefreshAndRestart(){
  QTemporaryDir directory;QVERIFY(directory.isValid());const auto connections=QSqlDatabase::connectionNames();
  AppComposition c(directory.path(),ModelMode::Live);TaskId id=0;
  for(int round=0;round<2;++round){
   auto initialized=c.initialize();QVERIFY2(initialized.ok,qPrintable(initialized.error.diagnostic));
   const auto count=c.children().size();QVERIFY(c.initialize().ok);QCOMPARE(c.children().size(),count);
   auto& services=c.services();QCOMPARE(services.modelMode(),ModelMode::Live);
   {MainWindow window(services);window.show();
    if(round==0){TaskDraft draft;draft.title="A Live persisted task";draft.dueAtUtc=QDateTime::currentDateTimeUtc();auto saved=services.saveTask(draft,std::nullopt);QVERIFY(saved.ok);id=saved.value.id;
     QVERIFY(services.savePreferences({50,10,false}).ok);
    }
    auto task=services.task(id);QVERIFY(task.ok);QVERIFY(task.value.has_value());QCOMPARE(task.value->title,QString("A Live persisted task"));
    QCOMPARE(services.preferences().defaultFocusMinutes,50);QVERIFY(services.statistics().ok);QVERIFY(services.pet().ok);
    QTRY_VERIFY(window.findChild<QCheckBox*>("dashboard_row1_check"));
    QVERIFY(services.setTaskDone(id,true).ok);
    QTRY_COMPARE(window.findChild<QLabel*>("dashboard_metric2_value")->text(),QString("1 / 1"));
    captureEvidence(window,QString("live_dashboard_round_%1").arg(round));QVERIFY(window.close());
   }
   c.shutdown();c.shutdown();QVERIFY(c.children().isEmpty());QCOMPARE(QSqlDatabase::connectionNames(),connections);
   // On Windows a successful rename also verifies no SQLite handle remains held.
   auto path=directory.filePath("focusgarden.sqlite");QVERIFY(QFile::rename(path,path+".closed"));QVERIFY(QFile::rename(path+".closed",path));
  }
 }
 void liveDatabaseFailureReleasesResources(){
  QTemporaryDir directory;QVERIFY(directory.isValid());const auto connections=QSqlDatabase::connectionNames();
  auto path=directory.filePath("focusgarden.sqlite");QVERIFY(QDir().mkpath(path));
  AppComposition c(directory.path(),ModelMode::Live);auto result=c.initialize();QVERIFY(!result.ok);
  QCOMPARE(result.error.code,AppErrorCode::Persistence);QVERIFY(c.children().isEmpty());
  c.shutdown();c.shutdown();QCOMPARE(QSqlDatabase::connectionNames(),connections);
  QVERIFY(QDir().rmdir(path));QVERIFY(c.initialize().ok);c.shutdown();QCOMPARE(QSqlDatabase::connectionNames(),connections);
 }
#endif
 void threeSizesKeepSinglePages(){AppComposition c({},ModelMode::Demo);QVERIFY(c.initialize().ok);MainWindow w(c.services());w.show();for(auto size:{QSize(1280,720),QSize(1366,768),QSize(1600,900)}){w.resize(size);for(int i=0;i<8;++i){w.navigate(PageId(i));QCoreApplication::processEvents();QCOMPARE(w.findChildren<LayoutPage*>().size(),8);auto page=w.findChild<QStackedWidget*>("main_pages")->currentWidget();auto scroll=qobject_cast<QScrollArea*>(page);QVERIFY(scroll);QVERIFY2(scroll->widget()->minimumSizeHint().width()<=scroll->viewport()->width(),qPrintable(QString("page %1 width %2 viewport %3").arg(i).arg(scroll->widget()->minimumSizeHint().width()).arg(scroll->viewport()->width())));}}}

 void resultDialogsShowReceipts(){
  auto text=[](QWidget& widget){QString result;for(auto label:widget.findChildren<QLabel*>())result+=label->text();return result;};
  CompletionResult completed{"fixture",50,40,RewardState::Settled};ResultDialog completion(completed);completion.show();QCoreApplication::processEvents();QVERIFY(text(completion).contains(QStringLiteral("50 分钟")));QVERIFY(text(completion).contains(QStringLiteral("40 金币")));captureEvidence(completion,"result_completion_fixture");completion.hide();
  completed.rewardState=RewardState::Pending;ResultDialog pending(completed);QVERIFY(text(pending).contains(QStringLiteral("结算待重试")));QVERIFY(!text(pending).contains(QStringLiteral("获得 40")));
  FeedReceipt receipt;receipt.newlyApplied=true;receipt.levelBefore=1;receipt.levelAfter=2;ResultDialog level(receipt);level.show();QCoreApplication::processEvents();QVERIFY(text(level).contains("Lv.2"));captureEvidence(level,"result_level_fixture");
 }

};
QTEST_MAIN(ShellTest)
#include "test_shell.moc"

