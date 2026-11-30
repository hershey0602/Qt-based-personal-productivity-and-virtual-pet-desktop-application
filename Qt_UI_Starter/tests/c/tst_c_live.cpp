#include <QtTest>
#include <QTemporaryDir>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include "services/Repository.h"
#include "services/PetManager.h"
#include "services/RewardService.h"
using namespace fg;

// C-F03：真实 SQLite（B 的 Repository）上的规则验收。
// 与 tst_reward/tst_pet 的内存替身分开：这里每个用例都真的建库、开事务、关库重开。
class TestCLive : public QObject {
 Q_OBJECT
private slots:
 void initTestCase();
 void ct01_emptyWalletRefusesFeedOnRealDb();
 void ct02_rewardThenFeedSurvivesReopen();
 void ct03_rewardIsIdempotentAcrossReopen();
 void ct04_ineligibleSessionsAreNotRewarded();
 void ct05_restNeverEntersSessions();
 void ct06_rewardRollbackKeepsPendingThenRetries();
 void ct06_feedRollbackKeepsValuesThenRetries();
 void ct06_duplicateOperationIdReturnsOriginalReceipt();
 void ct07_maxLevelStillFeedsOnRealDb();
private:
 // 造一条“自然完成”的会话：insertRunningSession 成功后 completeSession 固化 elapsed=planned。
 static SessionId addCompleted(Repository& repo,int plannedSeconds=1500);
 static bool fund(Repository& repo,RewardService& reward,int plannedSeconds=1500);
 static QSqlDatabase connection();
 static int ledgerRows();
 static int feedRows();
 static int sessionRows();
};

void TestCLive::initTestCase()
{
 fg::registerMetaTypes();
}

QSqlDatabase TestCLive::connection()
{
 // Repository 打开时只注册一个具名连接；TEMP 触发器必须挂在同一个连接上才生效。
 const QStringList names=QSqlDatabase::connectionNames();
 return names.isEmpty()?QSqlDatabase():QSqlDatabase::database(names.first());
}

int TestCLive::ledgerRows()
{
 QSqlQuery query(connection());
 if(!query.exec(QStringLiteral("SELECT COUNT(*) FROM coin_ledger"))||!query.next())return -1;
 return query.value(0).toInt();
}

int TestCLive::feedRows()
{
 QSqlQuery query(connection());
 if(!query.exec(QStringLiteral("SELECT COUNT(*) FROM coin_ledger WHERE reason='feed'"))||!query.next())return -1;
 return query.value(0).toInt();
}

int TestCLive::sessionRows()
{
 QSqlQuery query(connection());
 if(!query.exec(QStringLiteral("SELECT COUNT(*) FROM sessions"))||!query.next())return -1;
 return query.value(0).toInt();
}

SessionId TestCLive::addCompleted(Repository& repo,int plannedSeconds)
{
 FocusSession row;
 row.sessionId=QUuid::createUuid().toString(QUuid::WithoutBraces);
 row.taskTitleSnapshot=QStringLiteral("live acceptance focus");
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

bool TestCLive::fund(Repository& repo,RewardService& reward,int plannedSeconds)
{
 const SessionId id=addCompleted(repo,plannedSeconds);
 return !id.isEmpty()&&reward.settleCompletedSession(id).ok;
}

void TestCLive::ct01_emptyWalletRefusesFeedOnRealDb()
{
 QTemporaryDir dir;
 Repository repo;
 QVERIFY(repo.open(dir.filePath(QStringLiteral("data.sqlite"))).ok);
 PetManager pet(repo);

 const auto result=pet.feed();
 QVERIFY(!result.ok);
 QCOMPARE(int(result.error.code),int(AppErrorCode::InsufficientCoins));
 QCOMPARE(result.error.message,QStringLiteral("金币不足，完成专注后再来"));

 const auto snapshot=pet.pet();
 QVERIFY(snapshot.ok);
 QCOMPARE(snapshot.value.coins,Coins(0));
 QCOMPARE(snapshot.value.cumulativeExp,qint64(0));
 QCOMPARE(snapshot.value.mood,70);
 QCOMPARE(snapshot.value.level,1);
 QCOMPARE(ledgerRows(),0);              // 空余额不进写事务
 QCOMPARE(feedRows(),0);

 QVERIFY(repo.close().ok);
}

void TestCLive::ct02_rewardThenFeedSurvivesReopen()
{
 QTemporaryDir dir;
 const QString path=dir.filePath(QStringLiteral("data.sqlite"));
 Repository repo;
 QVERIFY(repo.open(path).ok);
 RewardService rewards(repo);
 PetManager pet(repo);

 const SessionId id=addCompleted(repo,1500);      // 25 分钟
 QVERIFY(!id.isEmpty());
 QCOMPARE(sessionRows(),1);

 const auto settled=rewards.settleCompletedSession(id);
 QVERIFY2(settled.ok,qPrintable(settled.error.message));
 QVERIFY(settled.value.newlyCredited);
 QCOMPARE(settled.value.coins,Coins(20));         // 1500/300*4
 QCOMPARE(ledgerRows(),1);

 const auto fed=pet.feed();
 QVERIFY2(fed.ok,qPrintable(fed.error.message));
 QVERIFY(fed.value.newlyApplied);
 QCOMPARE(fed.value.coinsSpent,Coins(15));
 QCOMPARE(fed.value.expAdded,qint64(10));
 QCOMPARE(fed.value.moodAdded,15);
 QCOMPARE(fed.value.pet.coins,Coins(5));
 QCOMPARE(fed.value.pet.cumulativeExp,qint64(10));
 QCOMPARE(fed.value.pet.mood,85);
 QCOMPARE(ledgerRows(),2);

 // 关库重开：数值来自 coin_ledger 与 pet_state，不是进程内状态。
 QVERIFY(repo.close().ok);
 QVERIFY(repo.open(path).ok);
 const auto reopened=pet.pet();
 QVERIFY(reopened.ok);
 QCOMPARE(reopened.value.coins,Coins(5));
 QCOMPARE(reopened.value.cumulativeExp,qint64(10));
 QCOMPARE(reopened.value.mood,85);
 QCOMPARE(reopened.value.level,1);
 QCOMPARE(ledgerRows(),2);

 // 重开后再次结算同一会话：不重复入账
 const auto again=rewards.settleCompletedSession(id);
 QVERIFY(again.ok);
 QVERIFY(!again.value.newlyCredited);
 QCOMPARE(again.value.coins,Coins(20));           // 原事件金额
 QCOMPARE(ledgerRows(),2);
 QCOMPARE(pet.pet().value.coins,Coins(5));

 QVERIFY(repo.close().ok);
}

void TestCLive::ct03_rewardIsIdempotentAcrossReopen()
{
 QTemporaryDir dir;
 const QString path=dir.filePath(QStringLiteral("data.sqlite"));
 Repository repo;
 QVERIFY(repo.open(path).ok);
 RewardService rewards(repo);

 const SessionId id=addCompleted(repo,3000);      // 50 分钟 → 40 币
 QVERIFY(!id.isEmpty());
 const auto first=rewards.settleCompletedSession(id);
 QVERIFY(first.ok);
 QVERIFY(first.value.newlyCredited);
 QCOMPARE(first.value.coins,Coins(40));

 for(int i=0;i<3;++i){
  const auto repeat=rewards.settleCompletedSession(id);
  QVERIFY(repeat.ok);
  QVERIFY(!repeat.value.newlyCredited);
  QCOMPARE(repeat.value.coins,Coins(40));
 }
 QCOMPARE(ledgerRows(),1);
 QCOMPARE(repo.petSnapshot().value.coins,Coins(40));
 QVERIFY(repo.close().ok);

 // 重启后再重试：仍然只有一行
 QVERIFY(repo.open(path).ok);
 const auto afterRestart=rewards.settleCompletedSession(id);
 QVERIFY(afterRestart.ok);
 QVERIFY(!afterRestart.value.newlyCredited);
 QCOMPARE(ledgerRows(),1);
 QCOMPARE(repo.petSnapshot().value.coins,Coins(40));
 QVERIFY(repo.close().ok);
}

void TestCLive::ct04_ineligibleSessionsAreNotRewarded()
{
 QTemporaryDir dir;
 Repository repo;
 QVERIFY(repo.open(dir.filePath(QStringLiteral("data.sqlite"))).ok);
 RewardService rewards(repo);

 // 1. 放弃：已保存但不发币
 FocusSession running;
 running.sessionId=QUuid::createUuid().toString(QUuid::WithoutBraces);
 running.taskTitleSnapshot=QStringLiteral("abandoned focus");
 running.mode=FocusMode::Focus;
 running.plannedSeconds=1500;
 running.startedAtUtc=QDateTime::currentDateTimeUtc().addSecs(-600);
 running.updatedAtUtc=running.startedAtUtc;
 running.status=SessionStatus::Running;
 running.rewardState=RewardState::NotEligible;
 QVERIFY(repo.insertRunningSession(running).ok);
 const QDateTime abandonedAt=QDateTime::currentDateTimeUtc();
 QVERIFY(repo.abandonSession({running.sessionId,600,abandonedAt,abandonedAt.toLocalTime().date()}).ok);
 QVERIFY(!rewards.settleCompletedSession(running.sessionId).ok);
 QCOMPARE(ledgerRows(),0);

 // 2. 未满时长不算自然完成：completeSession 直接拒绝，库里不会出现可结算记录
 FocusSession partial=running;
 partial.sessionId=QUuid::createUuid().toString(QUuid::WithoutBraces);
 QVERIFY(repo.insertRunningSession(partial).ok);
 QVERIFY(!repo.completeSession({partial.sessionId,600,QDateTime::currentDateTimeUtc(),
                                QDate::currentDate()}).ok);
 const auto stored=repo.session(partial.sessionId);
 QVERIFY(stored.ok);
 QCOMPARE(stored.value->status,SessionStatus::Running);

 // 3. 不存在的 sessionId
 QVERIFY(!rewards.settleCompletedSession(QStringLiteral("no-such-session")).ok);
 QCOMPARE(ledgerRows(),0);
 QCOMPARE(repo.petSnapshot().value.coins,Coins(0));
 QVERIFY(repo.close().ok);
}

void TestCLive::ct05_restNeverEntersSessions()
{
 // DATABASE_CONTRACT：休息不进 sessions/coin_ledger，只能有内存会话。
 // 因此“Rest 被数据库拒绝”是正确的边界，不需要放开 mode 约束，也不需要改 schema。
 QTemporaryDir dir;
 Repository repo;
 QVERIFY(repo.open(dir.filePath(QStringLiteral("data.sqlite"))).ok);

 FocusSession rest;
 rest.sessionId=QUuid::createUuid().toString(QUuid::WithoutBraces);
 rest.taskTitleSnapshot=QStringLiteral("rest");
 rest.mode=FocusMode::Rest;
 rest.plannedSeconds=300;
 rest.startedAtUtc=QDateTime::currentDateTimeUtc();
 rest.updatedAtUtc=rest.startedAtUtc;
 rest.status=SessionStatus::Running;
 rest.rewardState=RewardState::NotEligible;
 const auto inserted=repo.insertRunningSession(rest);
 QVERIFY(!inserted.ok);
 QCOMPARE(int(inserted.error.code),int(AppErrorCode::Validation));
 QCOMPARE(sessionRows(),0);
 QCOMPARE(ledgerRows(),0);
 QVERIFY(repo.close().ok);
}

void TestCLive::ct06_rewardRollbackKeepsPendingThenRetries()
{
 QTemporaryDir dir;
 Repository repo;
 QVERIFY(repo.open(dir.filePath(QStringLiteral("data.sqlite"))).ok);
 RewardService rewards(repo);

 const SessionId id=addCompleted(repo,1500);
 QVERIFY(!id.isEmpty());

 // 真实事务内制造失败：只拦 reward_state 的更新，插流水那步照常执行，用来验证“两步一起回滚”。
 QSqlQuery guard(connection());
 QVERIFY2(guard.exec(QStringLiteral(
     "CREATE TEMP TRIGGER c_fail_reward BEFORE UPDATE OF reward_state ON sessions "
     "WHEN NEW.reward_state=2 BEGIN SELECT RAISE(ABORT,'c live reward failure'); END")),
     qPrintable(guard.lastError().text()));

 const auto failed=rewards.settleCompletedSession(id);
 QVERIFY(!failed.ok);
 // 奖励写库失败对外统一报“待重试”，不把 SQL 细节抛给界面
 QCOMPARE(int(failed.error.code),int(AppErrorCode::SettlementPending));
 QVERIFY(failed.error.message.contains(QStringLiteral("待重试")));
 QCOMPARE(ledgerRows(),0);                        // 正收入行回滚
 const auto stored=repo.session(id);
 QVERIFY(stored.ok);
 QCOMPARE(stored.value->rewardState,RewardState::Pending);   // 仍是待结算
 QCOMPARE(repo.petSnapshot().value.coins,Coins(0));

 QVERIFY(guard.exec(QStringLiteral("DROP TRIGGER c_fail_reward")));
 const auto retried=rewards.settleCompletedSession(id);
 QVERIFY2(retried.ok,qPrintable(retried.error.message));
 QVERIFY(retried.value.newlyCredited);
 QCOMPARE(ledgerRows(),1);                        // 解除故障后只入一笔
 QCOMPARE(repo.petSnapshot().value.coins,Coins(20));
 const auto settled=repo.session(id);
 QCOMPARE(settled.value->rewardState,RewardState::Settled);

 QVERIFY(repo.close().ok);
}

void TestCLive::ct06_feedRollbackKeepsValuesThenRetries()
{
 QTemporaryDir dir;
 Repository repo;
 QVERIFY(repo.open(dir.filePath(QStringLiteral("data.sqlite"))).ok);
 RewardService rewards(repo);
 PetManager pet(repo);
 QVERIFY(fund(repo,rewards));                     // 20 币

 QSqlQuery guard(connection());
 QVERIFY2(guard.exec(QStringLiteral(
     "CREATE TEMP TRIGGER c_fail_feed BEFORE UPDATE ON pet_state "
     "BEGIN SELECT RAISE(ABORT,'c live feed failure'); END")),
     qPrintable(guard.lastError().text()));

 const auto failed=pet.feed();
 QVERIFY(!failed.ok);
 QCOMPARE(int(failed.error.code),int(AppErrorCode::Persistence));

 // -15 流水、EXP、心情一起回滚
 QCOMPARE(feedRows(),0);
 QCOMPARE(ledgerRows(),1);                        // 只剩那笔奖励
 const auto after=pet.pet();
 QVERIFY(after.ok);
 QCOMPARE(after.value.coins,Coins(20));
 QCOMPARE(after.value.cumulativeExp,qint64(0));
 QCOMPARE(after.value.mood,70);
 QCOMPARE(after.value.level,1);

 QVERIFY(guard.exec(QStringLiteral("DROP TRIGGER c_fail_feed")));
 const auto retried=pet.feed();
 QVERIFY2(retried.ok,qPrintable(retried.error.message));
 QCOMPARE(retried.value.pet.coins,Coins(5));
 QCOMPARE(retried.value.pet.cumulativeExp,qint64(10));
 QCOMPARE(retried.value.pet.mood,85);
 QCOMPARE(feedRows(),1);
 QCOMPARE(ledgerRows(),2);

 QVERIFY(repo.close().ok);
}

void TestCLive::ct06_duplicateOperationIdReturnsOriginalReceipt()
{
 QTemporaryDir dir;
 Repository repo;
 QVERIFY(repo.open(dir.filePath(QStringLiteral("data.sqlite"))).ok);
 RewardService rewards(repo);
 QVERIFY(fund(repo,rewards));
 repo.close();
 QVERIFY(repo.open(dir.filePath(QStringLiteral("data.sqlite"))).ok);
 QVERIFY(fund(repo,rewards));                     // 40 币，够喂两次

 FeedCommand command;
 command.operationId=QStringLiteral("c-live-fixed-operation");
 command.cost=PetManager::kFeedCost;
 command.expGain=PetManager::kFeedExp;
 command.moodGain=PetManager::kFeedMood;

 const auto first=repo.feedPetAtomically(command);
 QVERIFY(first.ok);
 QVERIFY(first.value.newlyApplied);
 QCOMPARE(first.value.coinsSpent,Coins(15));

 const auto replay=repo.feedPetAtomically(command);
 QVERIFY(replay.ok);
 QVERIFY(!replay.value.newlyApplied);
 // 原事件回执：金额与增量是“上一次真实发生”的值，newlyApplied 才是“这次没发生”的判据
 QCOMPARE(replay.value.coinsSpent,first.value.coinsSpent);
 QCOMPARE(replay.value.expAdded,first.value.expAdded);
 QCOMPARE(replay.value.moodAdded,first.value.moodAdded);
 QCOMPARE(replay.value.levelBefore,first.value.levelBefore);
 QCOMPARE(replay.value.levelAfter,first.value.levelAfter);

 QCOMPARE(feedRows(),1);                          // 只一条喂食流水
 QCOMPARE(ledgerRows(),3);                        // 两笔奖励 + 一条喂食
 QCOMPARE(repo.petSnapshot().value.coins,Coins(25));
 QCOMPARE(repo.petSnapshot().value.cumulativeExp,qint64(10));

 QVERIFY(repo.close().ok);
}

void TestCLive::ct07_maxLevelStillFeedsOnRealDb()
{
 QTemporaryDir dir;
 Repository repo;
 QVERIFY(repo.open(dir.filePath(QStringLiteral("data.sqlite"))).ok);
 RewardService rewards(repo);
 PetManager pet(repo);
 QSignalSpy leveled(&pet,SIGNAL(petLeveled(fg::FeedReceipt)));

 // 5400 秒 = 72 币，五笔够喂 16 次
 for(int i=0;i<5;++i)QVERIFY(fund(repo,rewards,5400));
 QCOMPARE(repo.petSnapshot().value.coins,Coins(360));

 for(int i=0;i<15;++i){
  const auto fed=pet.feed();
  QVERIFY2(fed.ok,qPrintable(fed.error.message));
  if(i==4)QCOMPARE(fed.value.pet.level,2);       // 50 EXP 升 Lv.2
 }
 auto before=pet.pet().value;
 QCOMPARE(before.level,3);                       // 150 EXP 升 Lv.3
 QCOMPARE(before.cumulativeExp,qint64(150));
 QCOMPARE(leveled.count(),2);                    // 只升了两级

 // 满级再喂：照常扣 15、加 10 EXP，不升级。
 // 心情从第 2 次喂食起就饱和在 100，所以这一次 moodAdded=0，但金币与经验照常变化。
 const auto maxed=pet.feed();
 QVERIFY2(maxed.ok,qPrintable(maxed.error.message));
 QVERIFY(maxed.value.newlyApplied);
 QCOMPARE(maxed.value.levelBefore,3);
 QCOMPARE(maxed.value.levelAfter,3);             // 没有 Lv.4
 QCOMPARE(maxed.value.coinsSpent,Coins(15));
 QCOMPARE(maxed.value.expAdded,qint64(10));
 QCOMPARE(maxed.value.moodAdded,0);              // 已在上限
 QCOMPARE(maxed.value.pet.cumulativeExp,qint64(160));
 QCOMPARE(maxed.value.pet.mood,100);
 QCOMPARE(maxed.value.pet.coins,Coins(360-15*16));
 QCOMPARE(leveled.count(),2);                    // 满级不发升级信号
 QCOMPARE(feedRows(),16);
 QVERIFY(PetManager::expThresholdForLevel(4)==0);

 // 关库重开：EXP 继续如实累计，等级仍是 Lv.3
 QVERIFY(repo.close().ok);
 const QString path=dir.filePath(QStringLiteral("data.sqlite"));
 QVERIFY(repo.open(path).ok);
 const auto reopened=pet.pet();
 QVERIFY(reopened.ok);
 QCOMPARE(reopened.value.cumulativeExp,qint64(160));
 QCOMPARE(reopened.value.level,3);
 QCOMPARE(reopened.value.coins,Coins(360-15*16));
 QVERIFY(repo.close().ok);
}

QTEST_GUILESS_MAIN(TestCLive)
#include "tst_c_live.moc"
