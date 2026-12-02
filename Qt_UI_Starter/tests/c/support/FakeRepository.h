#pragma once
#include "mocks/MockPorts.h"
namespace fg {
// C 的测试替身：按 DATABASE_CONTRACT 的 creditRewardAtomically / feedPetAtomically 语义实现，
// 包含唯一索引式幂等、事务回滚与失败注入。仅用于 tests/c，不能当作日 5 的真实 SQLite 验收。
class FakeRepository : public MockRepository {
public:
 struct LedgerRow {
 QString operationId;   // reward:<sessionId> 或 feed:<uuid>
 QString sessionId;     // feed 行为空
 QString reason;        // focus_reward / feed
 Coins delta=0;
 qint64 expBefore=0;qint64 expAfter=0;
 int moodBefore=0;int moodAfter=0;
 };
 struct Disk {          // “落盘”内容；重启 = 用新实例 restore()
 QHash<SessionId,FocusSession> sessions;
 QVector<LedgerRow> ledger;
 qint64 cumulativeExp=0;
 int mood=70;
 };

 explicit FakeRepository(QObject* parent=nullptr);

 // IRepository 中 C 关心的四个端口
 Result<std::optional<FocusSession>> session(const SessionId& id) const override;
 Result<PetSnapshot> petSnapshot() const override;
 Result<SettlementReceipt> creditRewardAtomically(const RewardCreditRequest& request) override;
 Result<FeedReceipt> feedPetAtomically(const FeedCommand& command) override;

 // 造数据 / 观察
 SessionId addSession(int plannedSeconds,SessionStatus status=SessionStatus::Completed,
                      FocusMode mode=FocusMode::Focus,int elapsedSeconds=-1);
 void seedPet(qint64 cumulativeExp,int mood);
 Coins ledgerCoins() const;
 int ledgerRows() const;
 int rewardRows(const SessionId& id) const;
 const QVector<LedgerRow>& rows() const { return disk_.ledger; }
 Disk disk() const { return disk_; }
 void restore(const Disk& disk) { disk_=disk; }
 void resetFailures();

 // 失败注入：atCommit=true 表示先写入再回滚，用来验证“三个值一起回滚”
 void failNextCredit(const AppError& error,bool atCommit=false);
 void failNextFeed(const AppError& error,bool atCommit=false);
 void failNextSessionRead(const AppError& error);

 static int levelOf(qint64 cumulativeExp);
private:
 struct Injection { bool active=false;bool atCommit=false;AppError error; };
 PetSnapshot petValue() const;

 Disk disk_;
 mutable Injection creditFail_;
 mutable Injection feedFail_;
 mutable Injection readFail_;  // session() 是 const，注入需要在读路径上消费一次
};
}
