#include "PetManager.h"
namespace fg {
namespace {
QString insufficientCoinsMessage()
{
    return QStringLiteral("金币不足，完成专注后再来");
}

QString feedFailedMessage()
{
    return QStringLiteral("喂食失败，金币和宠物状态都没有变化，请重试。");
}

QString maxLevelMessage()
{
    // Lv.3 之后没有 Lv.4，喂食既不加等级也没有成长空间，还要扣 15 币，直接说明原因。
    return QStringLiteral("布丁已经满级，不用再喂啦");
}

QString newFeedOperationId()
{
    return QStringLiteral("feed:") + QUuid::createUuid().toString(QUuid::WithoutBraces);
}
}

PetManager::PetManager(IRepository& repository, QObject* parent)
    : IPetService(parent), repository_(repository)
{
}

int PetManager::levelForExp(qint64 cumulativeExp)
{
    if (cumulativeExp >= 150)
        return 3;
    if (cumulativeExp >= 50)
        return 2;
    return 1;
}

qint64 PetManager::expThresholdForLevel(int level)
{
    // 参数语义是“升到第 level 级所需的累计经验”，与 levelForExp 的边界必须互逆：
    // 50 EXP → Lv.2，150 EXP → Lv.3；Lv.3 之后没有 Lv.4。
    if (level <= 2)
        return 50;
    if (level == 3)
        return 150;
    return 0;  // 已满级：不显示 Lv.4，也不显示虚假进度
}

QString PetManager::moodWord(int mood)
{
    if (mood >= 80)
        return QStringLiteral("开心");
    if (mood < 40)
        return QStringLiteral("低落");
    return QStringLiteral("普通");
}

Result<PetSnapshot> PetManager::pet() const
{
    Result<PetSnapshot> snapshot = repository_.petSnapshot();
    if (snapshot.ok) {
        // 等级只由累计 EXP 推导（PET-02），不读也不写第二份等级字段。
        snapshot.value.level = levelForExp(snapshot.value.cumulativeExp);
    }
    return snapshot;
}

Result<FeedReceipt> PetManager::feed()
{
    // 先读一次快照：余额不足只提示，不进入写事务，三个值都不变（PET-07 / C-T01）。
    const Result<PetSnapshot> before = repository_.petSnapshot();
    if (!before.ok) {
        return {false, {}, {AppErrorCode::Persistence, feedFailedMessage(), before.error.diagnostic}};
    }
    // 满级先拦：本版没有 Lv.4，喂食只剩“扣 15 币换 0 成长”这一种结果。
    // 必须放在余额检查之前——满级且没钱时应提示“已满级”，不能误报“金币不足”。
    if (levelForExp(before.value.cumulativeExp) >= kMaxLevel) {
        return {false, {}, {AppErrorCode::InvalidState, maxLevelMessage(), {}}};
    }
    if (before.value.coins < kFeedCost) {
        return {false, {}, {AppErrorCode::InsufficientCoins, insufficientCoinsMessage(), {}}};
    }

    // 每一次点击都是一个新意图，一个 OperationId；失败重试由调用方重新发起新意图。
    FeedCommand command;
    command.operationId = newFeedOperationId();
    command.cost = kFeedCost;
    command.expGain = kFeedExp;
    command.moodGain = kFeedMood;

    Result<FeedReceipt> receipt = repository_.feedPetAtomically(command);
    if (!receipt.ok) {
        const QString diagnostic = receipt.error.diagnostic;
        if (receipt.error.code == AppErrorCode::InsufficientCoins) {
            // 事务内二次校验余额（并发/过期快照）仍然不足：同样不改任何数值。
            return {false, {}, {AppErrorCode::InsufficientCoins, insufficientCoinsMessage(), diagnostic}};
        }
        // 事务回滚：流水、EXP、心情都没有变化，不能伪报成功。
        return {false, {}, {AppErrorCode::Persistence, feedFailedMessage(), diagnostic}};
    }

    FeedReceipt applied = receipt.value;
    applied.pet.level = levelForExp(applied.pet.cumulativeExp);
    receipt.value = applied;

    if (applied.newlyApplied) {
        emit petChanged(applied.pet);
        // 只有真实升级才发升级信号；Lv.3 之后继续喂食不加 Lv.4，也不发该信号。
        if (applied.levelAfter > applied.levelBefore)
            emit petLeveled(applied);
    }
    // 重复同一 OperationId 时 newlyApplied=false，不再发 petChanged/petLeveled，也不重复扣币。
    return receipt;
}
}
