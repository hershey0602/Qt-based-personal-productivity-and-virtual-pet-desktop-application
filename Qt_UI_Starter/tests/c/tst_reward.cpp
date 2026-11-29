#include <QtTest>
#include "services/RewardService.h"
#include "support/FakeRepository.h"
using namespace fg;

// C01/C02 规则测试：金额公式、只认自然完成、sessionId 幂等、失败留 Pending。
class TestRewardService : public QObject {
 Q_OBJECT
private slots:
 void initTestCase(){fg::registerMetaTypes();}  // QSignalSpy 按 metatype 取 SettlementReceipt
 void coinFormula_data();
 void coinFormula();
 void ct02_naturalCompletionCreditsOnce();
 void ct03_repeatedSettlementIsIdempotent();
 void ct03_restartThenRetryKeepsSingleRow();
 void ct04_ineligibleSessionsPayNothing_data();
 void ct04_ineligibleSessionsPayNothing();
 void ct04_unknownSessionIsNotFound();
 void ct04_restModeIsRejected();
 void ct08_commitFailureLeavesPendingThenRetrySucceeds();
 void ct08_sessionReadFailureIsNotSuccess();
 void ct09_balanceComesFromLedgerOnly();
};

void TestRewardService::coinFormula_data()
{
 QTest::addColumn<int>("plannedSeconds");
 QTest::addColumn<qint64>("coins");
 QTest::newRow("299s-below-one-unit")<< 299 << qint64(0);
 QTest::newRow("300s-5min")<< 300 << qint64(4);
 QTest::newRow("900s-15min")<< 900 << qint64(12);
 QTest::newRow("1500s-25min")<< 1500 << qint64(20);
 QTest::newRow("3000s-50min")<< 3000 << qint64(40);
 QTest::newRow("zero")<< 0 << qint64(0);
}

void TestRewardService::coinFormula()
{
 QFETCH(int,plannedSeconds);
 QFETCH(qint64,coins);
 QCOMPARE(RewardService::coinsForSession(plannedSeconds),Coins(coins));
}

void TestRewardService::ct02_naturalCompletionCreditsOnce()
{
 FakeRepository repo;
 RewardService service(repo);
 const SessionId id=repo.addSession(1500);  // 25 分钟自然完成
 // fg_ui 是 DLL：MinGW 下在 exe 取成员函数指针做 PMF 匹配会解析失败，故用字符串签名。
 QSignalSpy committed(&service,SIGNAL(rewardCommitted(fg::SettlementReceipt)));
 QVERIFY(committed.isValid());

 const auto result=service.settleCompletedSession(id);
 QVERIFY2(result.ok,qPrintable(result.error.message));
 QCOMPARE(result.value.coins,Coins(20));
 QVERIFY(result.value.newlyCredited);
 QCOMPARE(result.value.sessionId,id);
 QCOMPARE(committed.count(),1);
 QCOMPARE(repo.ledgerRows(),1);
 QCOMPARE(repo.rewardRows(id),1);
 QCOMPARE(repo.ledgerCoins(),Coins(20));
 QCOMPARE(repo.rows().first().operationId,QStringLiteral("reward:")+id);
 QCOMPARE(result.value.pet.coins,Coins(20));  // 回执里带同一份快照
}

void TestRewardService::ct03_repeatedSettlementIsIdempotent()
{
 FakeRepository repo;
 RewardService service(repo);
 const SessionId id=repo.addSession(1500);
 QVERIFY(service.settleCompletedSession(id).ok);

 const auto again=service.settleCompletedSession(id);
 QVERIFY2(again.ok,qPrintable(again.error.message));  // 重试成功不算失败
 QVERIFY(!again.value.newlyCredited);                 // 不重复弹“新到账”
 QCOMPARE(again.value.coins,Coins(20));               // 金额保持原值
 QCOMPARE(repo.ledgerRows(),1);
 QCOMPARE(repo.ledgerCoins(),Coins(20));
}

void TestRewardService::ct03_restartThenRetryKeepsSingleRow()
{
 FakeRepository repo;
 RewardService service(repo);
 const SessionId id=repo.addSession(1500);
 QVERIFY(service.settleCompletedSession(id).ok);

 // 模拟重启：新实例读同一份“落盘”数据，再对同一 sessionId 结算。
 FakeRepository reopened;
 reopened.restore(repo.disk());
 RewardService afterRestart(reopened);
 const auto again=afterRestart.settleCompletedSession(id);
 QVERIFY(again.ok);
 QVERIFY(!again.value.newlyCredited);
 QCOMPARE(reopened.ledgerRows(),1);
 QCOMPARE(reopened.ledgerCoins(),Coins(20));
 const auto record=reopened.session(id);
 QVERIFY(record.ok&&record.value);
 QCOMPARE(int(record.value->rewardState),int(RewardState::Settled));
}

void TestRewardService::ct04_ineligibleSessionsPayNothing_data()
{
 QTest::addColumn<int>("status");
 QTest::addColumn<int>("mode");
 QTest::addColumn<int>("plannedSeconds");
 QTest::addColumn<int>("elapsedSeconds");
 QTest::addColumn<int>("expectedCode");
 QTest::newRow("running")<< int(SessionStatus::Running)<< int(FocusMode::Focus)<< 1500 << 0 << int(AppErrorCode::InvalidState);
 QTest::newRow("paused")<< int(SessionStatus::Paused)<< int(FocusMode::Focus)<< 1500 << 600 << int(AppErrorCode::InvalidState);
 QTest::newRow("abandoned")<< int(SessionStatus::Abandoned)<< int(FocusMode::Focus)<< 1500 << 900 << int(AppErrorCode::InvalidState);
 QTest::newRow("completed-short")<< int(SessionStatus::Completed)<< int(FocusMode::Focus)<< 1500 << 1200 << int(AppErrorCode::InvalidState);
}

void TestRewardService::ct04_ineligibleSessionsPayNothing()
{
 QFETCH(int,status);
 QFETCH(int,mode);
 QFETCH(int,plannedSeconds);
 QFETCH(int,elapsedSeconds);
 QFETCH(int,expectedCode);

 FakeRepository repo;
 RewardService service(repo);
 const SessionId id=repo.addSession(plannedSeconds,SessionStatus(status),FocusMode(mode),elapsedSeconds);

 const auto result=service.settleCompletedSession(id);
 QVERIFY(!result.ok);
 QCOMPARE(int(result.error.code),expectedCode);
 QVERIFY(!result.error.message.isEmpty());      // 必须给用户看得懂的中文错误
 QCOMPARE(repo.ledgerRows(),0);                 // 不产生收入行
 QCOMPARE(repo.ledgerCoins(),Coins(0));
 const auto record=repo.session(id);
 QVERIFY(record.ok&&record.value);
 // SCHEMA_V1 的 CHECK 规定 status 0/1/3 只能 reward_state=0；这里只断言没有被伪造成 Settled。
 QCOMPARE_NE(int(record.value->rewardState),int(RewardState::Settled));
}

void TestRewardService::ct04_unknownSessionIsNotFound()
{
 FakeRepository repo;
 RewardService service(repo);
 const auto result=service.settleCompletedSession(QStringLiteral("does-not-exist"));
 QVERIFY(!result.ok);
 QCOMPARE(int(result.error.code),int(AppErrorCode::NotFound));
 QCOMPARE(repo.ledgerRows(),0);

 const auto blank=service.settleCompletedSession(QStringLiteral("  "));
 QVERIFY(!blank.ok);
 QCOMPARE(int(blank.error.code),int(AppErrorCode::Validation));
}

void TestRewardService::ct04_restModeIsRejected()
{
 FakeRepository repo;
 RewardService service(repo);
 const SessionId id=repo.addSession(600,SessionStatus::Completed,FocusMode::Rest);
 const auto result=service.settleCompletedSession(id);
 QVERIFY(!result.ok);
 QCOMPARE(int(result.error.code),int(AppErrorCode::InvalidState));
 QCOMPARE(repo.ledgerRows(),0);
}

void TestRewardService::ct08_commitFailureLeavesPendingThenRetrySucceeds()
{
 FakeRepository repo;
 RewardService service(repo);
 const SessionId id=repo.addSession(1500);
 repo.failNextCredit({AppErrorCode::Persistence,QStringLiteral("数据库写入失败"),QStringLiteral("simulated commit failure")},true);

 const auto failed=service.settleCompletedSession(id);
 QVERIFY(!failed.ok);
 QCOMPARE(int(failed.error.code),int(AppErrorCode::SettlementPending));
 QVERIFY(failed.error.message.contains(QStringLiteral("待重试")));
 QCOMPARE(repo.ledgerRows(),0);                 // 提交失败：无流水
 QCOMPARE(repo.ledgerCoins(),Coins(0));         // 无余额
 const auto afterFail=repo.session(id);
 QVERIFY(afterFail.ok&&afterFail.value);
 QCOMPARE(int(afterFail.value->rewardState),int(RewardState::Pending));  // 仍是 Pending，等 A 重试

 const auto retry=service.settleCompletedSession(id);
 QVERIFY2(retry.ok,qPrintable(retry.error.message));
 QVERIFY(retry.value.newlyCredited);
 QCOMPARE(retry.value.coins,Coins(20));
 QCOMPARE(repo.ledgerRows(),1);
 QCOMPARE(repo.ledgerCoins(),Coins(20));
}

void TestRewardService::ct08_sessionReadFailureIsNotSuccess()
{
 FakeRepository repo;
 RewardService service(repo);
 repo.addSession(1500);
 repo.failNextSessionRead({AppErrorCode::Persistence,QStringLiteral("读取失败"),QStringLiteral("simulated read failure")});

 const auto result=service.settleCompletedSession(QStringLiteral("any"));
 QVERIFY(!result.ok);
 QCOMPARE(int(result.error.code),int(AppErrorCode::SettlementPending));
 QCOMPARE(repo.ledgerRows(),0);
}

void TestRewardService::ct09_balanceComesFromLedgerOnly()
{
 FakeRepository repo;
 RewardService service(repo);

 QVERIFY(service.settleCompletedSession(repo.addSession(1500)).ok);
 QVERIFY(service.settleCompletedSession(repo.addSession(900)).ok);

 FakeRepository::Disk disk=repo.disk();
 QCOMPARE(repo.ledgerRows(),2);
 QCOMPARE(repo.ledgerCoins(),Coins(32));   // 20 + 12

 // 服务不缓存钱包：换一个实例读同一份数据，金额只来自流水合计。
 FakeRepository reopened;
 reopened.restore(disk);
 RewardService other(reopened);
 QCOMPARE(reopened.ledgerCoins(),Coins(32));
 QCOMPARE(reopened.petSnapshot().value.coins,Coins(32));
 QVERIFY(other.settleCompletedSession(disk.sessions.keys().first()).ok);  // 重复结算不变
 QCOMPARE(reopened.ledgerCoins(),Coins(32));
}

QTEST_GUILESS_MAIN(TestRewardService)
#include "tst_reward.moc"
