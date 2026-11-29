#pragma once
#include "contracts/ServicePorts.h"
namespace fg {
// C03/C04：宠物快照与喂食。余额只来自 coin_ledger 合计，等级由累计 EXP 推导，
// 本类不持有第二份钱包；写入统一走 Repository::feedPetAtomically。
class PetManager : public IPetService {
 Q_OBJECT
public:
 explicit PetManager(IRepository& repository, QObject* parent=nullptr);
Result<PetSnapshot> pet() const override;
Result<FeedReceipt> feed() override;

 // 冻结的喂食规则（PRD PET-05）：-15 金币，+10 EXP，心情 +15 且上限 100。
 static constexpr Coins kFeedCost = 15;
 static constexpr qint64 kFeedExp = 10;
 static constexpr int kFeedMood = 15;

 // 满级（Lv.3）后不再喂食。本版没有 Lv.4，EXP 已无成长空间，继续扣 15 币只会白花；
 // 数据层 feedPetAtomically 又只接受 cost=15 并写死 delta=-15，因此这里直接拒绝。
 static constexpr int kMaxLevel = 3;

 // 累计 50 升级 Lv.2，150 升级 Lv.3；本版没有 Lv.4。经验不因升级重置。
 static int levelForExp(qint64 cumulativeExp);
 // 升到第 level 级所需累计经验：Lv.2→50、Lv.3→150、已满级（无 Lv.4）返回 0，用于隐藏进度条。
 static qint64 expThresholdForLevel(int level);
 static QString moodWord(int mood);  // 开心 / 普通 / 低落，取原型 V2.1 口径
private:
 IRepository& repository_;
};
}
