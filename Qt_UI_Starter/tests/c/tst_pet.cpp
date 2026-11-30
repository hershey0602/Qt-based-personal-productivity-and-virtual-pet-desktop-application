#include <QtTest>
#include "services/PetManager.h"
#include "services/RewardService.h"
#include "support/FakeRepository.h"
using namespace fg;

// C03/C04/C05 规则测试：余额不足、原子喂食、OperationId 去重、回滚、50/150 等级边界与满级。
class TestPetManager : public QObject {
 Q_OBJECT
private slots:
 void initTestCase();
 void ct01_emptyWalletRefusesWithoutChanges();
 void ct05_feedThenRestartKeepsValues();
 void ct06_commitFailureRollsBackEverything();
 void ct06_duplicateOperationIdDoesNotChargeTwice();
 void ct06_eachClickIsItsOwnIntent();
 void ct07_levelThresholds_data();
 void ct07_levelThresholds();
 void ct07_maxLevelKeepsFeedingWithoutLevelUp();
 void ct07_maxLevelMoodSaturatesButStillCharges();
 void ct07_maxLevelInsufficientCoinsChangesNothing();
 void ct07_moodCapsAtOneHundred();
 void signals_onlyOnAppliedChanges();
 void pet_snapshotComesFromRepository();
private:
 static void fund(FakeRepository& repo,int plannedSeconds=1500);
};

void TestPetManager::initTestCase()
{
 fg::registerMetaTypes();  // QSignalSpy 要按 metatype 取 FeedReceipt/PetSnapshot
}

void TestPetManager::fund(FakeRepository& repo,int plannedSeconds)
{
 RewardService reward(repo);
 const auto result=reward.settleCompletedSession(repo.addSession(plannedSeconds));
 Q_ASSERT(result.ok);
 Q_UNUSED(result);
}

void TestPetManager::ct01_emptyWalletRefusesWithoutChanges()
{
 FakeRepository repo;
 PetManager pet(repo);
 QSignalSpy changed(&pet,SIGNAL(petChanged(fg::PetSnapshot)));

 const auto before=pet.pet();
 QVERIFY(before.ok);
 QCOMPARE(before.value.coins,Coins(0));
 QCOMPARE(before.value.cumulativeExp,qint64(0));
 QCOMPARE(before.value.mood,70);
 QCOMPARE(before.value.level,1);

 const auto result=pet.feed();
 QVERIFY(!result.ok);
 QCOMPARE(int(result.error.code),int(AppErrorCode::InsufficientCoins));
 QCOMPARE(result.error.message,QStringLiteral("金币不足，完成专注后再来"));

 QCOMPARE(repo.ledgerRows(),0);       // 没有流水
 QCOMPARE(repo.ledgerCoins(),Coins(0));
 const auto after=pet.pet();
 QCOMPARE(after.value.cumulativeExp,qint64(0));
 QCOMPARE(after.value.mood,70);
 QCOMPARE(changed.count(),0);         // 没有变化就不发信号
}

void TestPetManager::ct05_feedThenRestartKeepsValues()
{
 FakeRepository repo;
 PetManager pet(repo);
 fund(repo);                          // 20 币
 QSignalSpy changed(&pet,SIGNAL(petChanged(fg::PetSnapshot)));

 const auto result=pet.feed();
 QVERIFY2(result.ok,qPrintable(result.error.message));
 QVERIFY(result.value.newlyApplied);
 QCOMPARE(result.value.coinsSpent,Coins(15));
 QCOMPARE(result.value.expAdded,qint64(10));
 QCOMPARE(result.value.moodAdded,15);
 QCOMPARE(result.value.pet.coins,Coins(5));
 QCOMPARE(changed.count(),1);

 // 重启：新实例读同一份“落盘”数据
 FakeRepository reopened;
 reopened.restore(repo.disk());
 PetManager afterRestart(reopened);
 const auto snapshot=afterRestart.pet();
 QVERIFY(snapshot.ok);
 QCOMPARE(snapshot.value.coins,Coins(5));
 QCOMPARE(snapshot.value.cumulativeExp,qint64(10));
 QCOMPARE(snapshot.value.mood,85);
}

void TestPetManager::ct06_commitFailureRollsBackEverything()
{
 FakeRepository repo;
 PetManager pet(repo);
 fund(repo);
 QSignalSpy changed(&pet,SIGNAL(petChanged(fg::PetSnapshot)));
 repo.failNextFeed({AppErrorCode::Persistence,QStringLiteral("数据库写入失败"),QStringLiteral("simulated feed failure")},true);

 const auto failed=pet.feed();
 QVERIFY(!failed.ok);
 QCOMPARE(int(failed.error.code),int(AppErrorCode::Persistence));
 QVERIFY(failed.error.message.contains(QStringLiteral("请重试")));

 // 流水、EXP、心情一起回滚
 QCOMPARE(repo.ledgerRows(),1);          // 只剩那条奖励收入行
 QCOMPARE(repo.ledgerCoins(),Coins(20));
 QCOMPARE(pet.pet().value.cumulativeExp,qint64(0));
 QCOMPARE(pet.pet().value.mood,70);
 QCOMPARE(changed.count(),0);

 const auto retry=pet.feed();
 QVERIFY2(retry.ok,qPrintable(retry.error.message));
 QCOMPARE(retry.value.pet.coins,Coins(5));
 QCOMPARE(retry.value.pet.cumulativeExp,qint64(10));
}

void TestPetManager::ct06_duplicateOperationIdDoesNotChargeTwice()
{
 FakeRepository repo;
 fund(repo);

 FeedCommand command;
 command.operationId=QStringLiteral("feed:fixed-operation");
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
 // DATABASE_CONTRACT：重复 OperationId 返回原事件回执（金额与增量都是原事件的真实值），
 // 但 newlyApplied=false 才代表“这次没有再发生”，余额和流水都不动。
 QCOMPARE(replay.value.coinsSpent,first.value.coinsSpent);
 QCOMPARE(replay.value.expAdded,first.value.expAdded);
 QCOMPARE(replay.value.moodAdded,first.value.moodAdded);
 QCOMPARE(replay.value.levelBefore,first.value.levelBefore);
 QCOMPARE(replay.value.levelAfter,first.value.levelAfter);
 QCOMPARE(repo.ledgerRows(),2);                    // 奖励行 + 一条喂食行
 QCOMPARE(repo.ledgerCoins(),Coins(5));            // 只扣了一次 15
 QCOMPARE(repo.petSnapshot().value.cumulativeExp,qint64(10));
 QCOMPARE(repo.petSnapshot().value.mood,85);
}

void TestPetManager::ct06_eachClickIsItsOwnIntent()
{
 FakeRepository repo;
 PetManager pet(repo);
 fund(repo);                                     // 20 币
 QVERIFY(pet.feed().ok);                          // → 5 币

 const auto second=pet.feed();                    // 第二次点击是新的意图，但余额不足
 QVERIFY(!second.ok);
 QCOMPARE(int(second.error.code),int(AppErrorCode::InsufficientCoins));
 QCOMPARE(repo.ledgerRows(),2);
 QCOMPARE(repo.ledgerCoins(),Coins(5));
}

void TestPetManager::ct07_levelThresholds_data()
{
 QTest::addColumn<qint64>("startExp");
 QTest::addColumn<int>("expectedLevelBefore");
 QTest::addColumn<int>("expectedLevelAfter");
 QTest::newRow("0-to-10")<< qint64(0) << 1 << 1;
 QTest::newRow("40-to-50")<< qint64(40) << 1 << 2;
 QTest::newRow("45-to-55")<< qint64(45) << 1 << 2;
 QTest::newRow("49-to-59")<< qint64(49) << 1 << 2;
 QTest::newRow("140-to-150")<< qint64(140) << 2 << 3;
 QTest::newRow("149-to-159")<< qint64(149) << 2 << 3;
 QTest::newRow("150-to-160")<< qint64(150) << 3 << 3;   // 满级继续喂：不升级
 QTest::newRow("900-to-910")<< qint64(900) << 3 << 3;   // 高经验也一直 Lv.3
}

void TestPetManager::ct07_levelThresholds()
{
 QFETCH(qint64,startExp);
 QFETCH(int,expectedLevelBefore);
 QFETCH(int,expectedLevelAfter);

 FakeRepository repo;
 PetManager pet(repo);
 fund(repo);
 repo.seedPet(startExp,70);
 QSignalSpy leveled(&pet,SIGNAL(petLeveled(fg::FeedReceipt)));

 const auto result=pet.feed();
 QVERIFY2(result.ok,qPrintable(result.error.message));
 QCOMPARE(result.value.levelBefore,expectedLevelBefore);
 QCOMPARE(result.value.levelAfter,expectedLevelAfter);
 // 经验累计，不因升级重置
 QCOMPARE(result.value.pet.cumulativeExp,startExp+10);
 QCOMPARE(PetManager::levelForExp(startExp+10),expectedLevelAfter);
 QCOMPARE(leveled.count(),expectedLevelBefore==expectedLevelAfter?0:1);
 if(expectedLevelAfter>expectedLevelBefore)
  QCOMPARE(leveled.first().first().value<fg::FeedReceipt>().levelAfter,expectedLevelAfter);
}

void TestPetManager::ct07_maxLevelKeepsFeedingWithoutLevelUp()
{
 // C05 / C-T07：Lv.3 仍可喂食，照常 -15 币、+10 EXP、+15 心情；等级封顶，无 Lv.4。
 FakeRepository repo;
 PetManager pet(repo);
 fund(repo);                                       // 20 币
 repo.seedPet(150,70);                             // 已满级
 QSignalSpy changed(&pet,SIGNAL(petChanged(fg::PetSnapshot)));
 QSignalSpy leveled(&pet,SIGNAL(petLeveled(fg::FeedReceipt)));

 const auto result=pet.feed();
 QVERIFY2(result.ok,qPrintable(result.error.message));
 QVERIFY(result.value.newlyApplied);
 QCOMPARE(result.value.coinsSpent,Coins(15));
 QCOMPARE(result.value.expAdded,qint64(10));
 QCOMPARE(result.value.moodAdded,15);
 QCOMPARE(result.value.levelBefore,3);
 QCOMPARE(result.value.levelAfter,3);              // 没有 Lv.4
 QCOMPARE(result.value.pet.coins,Coins(5));
 QCOMPARE(result.value.pet.cumulativeExp,qint64(160));
 QCOMPARE(result.value.pet.mood,85);
 QCOMPARE(result.value.pet.level,3);
 QCOMPARE(changed.count(),1);                      // 实际发生写入就通知页面刷新
 QCOMPARE(leveled.count(),0);                      // 没有升级，不弹升级框

 // 只有一条 -15 喂食流水（加上那笔 20 币奖励）
 QCOMPARE(repo.ledgerRows(),2);
 int feedRows=0;
 for(const auto& row:repo.rows())
  if(row.reason==QStringLiteral("feed")){++feedRows;QCOMPARE(row.delta,Coins(-15));}
 QCOMPARE(feedRows,1);

 // 重启后数值保持，等级仍由 EXP 推导为 Lv.3
 FakeRepository reopened;
 reopened.restore(repo.disk());
 PetManager afterRestart(reopened);
 const auto snapshot=afterRestart.pet();
 QVERIFY(snapshot.ok);
 QCOMPARE(snapshot.value.coins,Coins(5));
 QCOMPARE(snapshot.value.cumulativeExp,qint64(160));
 QCOMPARE(snapshot.value.level,3);

 // 等级封顶 Lv.3，不存在 Lv.4；门槛函数对满级返回 0（用于隐藏进度条）
 QCOMPARE(PetManager::levelForExp(100000),3);
 QVERIFY(PetManager::expThresholdForLevel(4)==0);
}

void TestPetManager::ct07_maxLevelMoodSaturatesButStillCharges()
{
 // 满级且心情 95：心情只加 5，但金币照扣 15、EXP 照加 10。
 FakeRepository repo;
 PetManager pet(repo);
 fund(repo);
 repo.seedPet(150,95);

 const auto result=pet.feed();
 QVERIFY2(result.ok,qPrintable(result.error.message));
 QCOMPARE(result.value.moodAdded,5);               // 饱和到 100 的实际增加量
 QCOMPARE(result.value.pet.mood,100);
 QCOMPARE(result.value.coinsSpent,Coins(15));
 QCOMPARE(result.value.pet.coins,Coins(5));
 QCOMPARE(result.value.expAdded,qint64(10));
 QCOMPARE(result.value.pet.cumulativeExp,qint64(160));
 QCOMPARE(result.value.levelAfter,3);
}

void TestPetManager::ct07_maxLevelInsufficientCoinsChangesNothing()
{
 // 满级但不足 15 币：报金币不足，币/经验/心情/流水一个都不动（满级不是拒绝理由）。
 FakeRepository repo;
 PetManager pet(repo);
 repo.seedPet(150,70);
 QSignalSpy changed(&pet,SIGNAL(petChanged(fg::PetSnapshot)));
 QSignalSpy leveled(&pet,SIGNAL(petLeveled(fg::FeedReceipt)));

 const auto result=pet.feed();
 QVERIFY(!result.ok);
 QCOMPARE(int(result.error.code),int(AppErrorCode::InsufficientCoins));
 QCOMPARE(result.error.message,QStringLiteral("金币不足，完成专注后再来"));

 const auto after=repo.petSnapshot();
 QVERIFY(after.ok);
 QCOMPARE(after.value.coins,Coins(0));
 QCOMPARE(after.value.cumulativeExp,qint64(150));
 QCOMPARE(after.value.mood,70);
 QCOMPARE(repo.ledgerRows(),0);
 QCOMPARE(changed.count(),0);
 QCOMPARE(leveled.count(),0);
}

void TestPetManager::ct07_moodCapsAtOneHundred()
{
 FakeRepository repo;
 PetManager pet(repo);
 fund(repo);
 repo.seedPet(0,95);

 const auto result=pet.feed();
 QVERIFY(result.ok);
 QCOMPARE(result.value.pet.mood,100);
 QCOMPARE(result.value.moodAdded,5);               // 饱和到 100 的实际增加量
 QCOMPARE(repo.petSnapshot().value.mood,100);
}

void TestPetManager::signals_onlyOnAppliedChanges()
{
 FakeRepository repo;
 PetManager pet(repo);
 QSignalSpy changed(&pet,SIGNAL(petChanged(fg::PetSnapshot)));
 QSignalSpy leveled(&pet,SIGNAL(petLeveled(fg::FeedReceipt)));

 QVERIFY(!pet.feed().ok);                          // 0 币
 QCOMPARE(changed.count(),0);
 QCOMPARE(leveled.count(),0);

 fund(repo);
 repo.seedPet(40,70);
 QVERIFY(pet.feed().ok);                           // 40 → 50，Lv.2
 QCOMPARE(changed.count(),1);
 QCOMPARE(leveled.count(),1);

 // 端口层重复同一 OperationId 时服务不参与，这里只验证服务每次点击产生新意图：
 const auto second=pet.feed();
 if(second.ok){
  QCOMPARE(changed.count(),2);
  QCOMPARE(leveled.count(),1);                     // 未再升级
 }
}

void TestPetManager::pet_snapshotComesFromRepository()
{
 FakeRepository repo;
 PetManager pet(repo);
 fund(repo);
 fund(repo,900);                                    // 20 + 12 = 32
 repo.seedPet(60,88);

 const auto snapshot=pet.pet();
 QVERIFY(snapshot.ok);
 QCOMPARE(snapshot.value.coins,Coins(32));
 QCOMPARE(snapshot.value.coins,repo.ledgerCoins());
 QCOMPARE(snapshot.value.cumulativeExp,qint64(60));
 QCOMPARE(snapshot.value.level,2);                 // 由 EXP 推导，不单独持久化
 QCOMPARE(snapshot.value.mood,88);
 QCOMPARE(PetManager::moodWord(88),QStringLiteral("开心"));
 QCOMPARE(PetManager::moodWord(70),QStringLiteral("普通"));
 QCOMPARE(PetManager::moodWord(20),QStringLiteral("低落"));
}

QTEST_GUILESS_MAIN(TestPetManager)
#include "tst_pet.moc"
