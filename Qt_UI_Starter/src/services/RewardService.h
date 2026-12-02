#pragma once
#include "contracts/ServicePorts.h"
namespace fg {
// C01/C02：奖励结算。只读 B 已保存的 Completed 记录，金额由服务自己算，
// 真正写库通过 Repository::creditRewardAtomically（唯一索引 ux_focus_reward 兜底幂等）。
class RewardService : public IRewardService {
 Q_OBJECT
public:
 explicit RewardService(IRepository& repository, QObject* parent=nullptr);
Result<SettlementReceipt> settleCompletedSession(const SessionId& sessionId) override;

 // 每 5 分钟 4 金币；不足 5 分钟为 0。25 分钟 = 20。
 static Coins coinsForSession(int plannedSeconds);
 // 仅 Focus/Custom 的自然完成（elapsed == planned）可结算；休息与放弃一律 0 币。
 static bool isEligible(const FocusSession& session);
private:
 IRepository& repository_;
};
}
