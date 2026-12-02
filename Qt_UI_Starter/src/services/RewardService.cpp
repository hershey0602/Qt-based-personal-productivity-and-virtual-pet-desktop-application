#include "RewardService.h"
namespace fg {
namespace {
constexpr int kCoinUnitSeconds = 300;  // 5 分钟
constexpr int kCoinUnitReward = 4;     // 每 5 分钟 4 币

AppError settledPending(const QString& diagnostic)
{
    // 写库失败：专注记录已经保存，金币留待调用方重试（C02）。
    return {AppErrorCode::SettlementPending, QStringLiteral("专注已记录，金币结算待重试。"), diagnostic};
}
}

RewardService::RewardService(IRepository& repository, QObject* parent)
    : IRewardService(parent), repository_(repository)
{
}

Coins RewardService::coinsForSession(int plannedSeconds)
{
    if (plannedSeconds <= 0)
        return Coins(0);
    return Coins(plannedSeconds / kCoinUnitSeconds) * kCoinUnitReward;
}

bool RewardService::isEligible(const FocusSession& session)
{
    if (session.mode != FocusMode::Focus && session.mode != FocusMode::Custom)
        return false;  // 休息不计金币
    if (session.status != SessionStatus::Completed)
        return false;  // Running/Paused/Abandoned 不发币
    if (session.plannedSeconds <= 0)
        return false;
    // 只有自然完成的会话才有 elapsed == planned，这里再核对一次口径。
    return session.elapsedSeconds == session.plannedSeconds;
}

Result<SettlementReceipt> RewardService::settleCompletedSession(const SessionId& sessionId)
{
    if (sessionId.trimmed().isEmpty()) {
        return {false, {}, {AppErrorCode::Validation,
                            QStringLiteral("专注记录无效，金币未结算。"), {}}};
    }

    const Result<std::optional<FocusSession>> record = repository_.session(sessionId);
    if (!record.ok) {
        // 读库失败不能当成“已完成”，也不能伪报成功。
        return {false, {}, settledPending(record.error.diagnostic)};
    }
    if (!record.value) {
        return {false, {}, {AppErrorCode::NotFound,
                            QStringLiteral("找不到这条专注记录，金币未结算。"), {}}};
    }

    const FocusSession& session = *record.value;
    if (session.mode == FocusMode::Rest) {
        return {false, {}, {AppErrorCode::InvalidState,
                            QStringLiteral("休息不计入金币。"), {}}};
    }
    if (session.status != SessionStatus::Completed) {
        return {false, {}, {AppErrorCode::InvalidState,
                            QStringLiteral("该专注尚未自然完成，不发放金币。"), {}}};
    }
    if (!isEligible(session)) {
        return {false, {}, {AppErrorCode::InvalidState,
                            QStringLiteral("本次专注未达到计划时长，不发放金币。"), {}}};
    }

    const Coins expected = coinsForSession(session.plannedSeconds);
    if (expected <= 0) {
        // 不足 5 分钟没有金币单位，属业务规则不满足（AppErrorCode 无 NotEligible，用 Validation）。
        return {false, {}, {AppErrorCode::Validation,
                            QStringLiteral("专注时长不足 5 分钟，不发放金币。"), {}}};
    }

    // 金额不接受 UI 传入，由服务按 planned_seconds 计算；原子写入端口会再核对一次。
    RewardCreditRequest request;
    request.sessionId = session.sessionId;
    request.expectedCoins = expected;

    Result<SettlementReceipt> receipt = repository_.creditRewardAtomically(request);
    if (!receipt.ok) {
        // 唯一索引/事务失败：余额、流水、reward_state 都没有变化，留 Pending 给 A 重试。
        return {false, {}, settledPending(receipt.error.diagnostic)};
    }

    // C02：重复结算时 receipt.newlyCredited=false 且金额保持原值，页面不会再弹一次到账。
    emit rewardCommitted(receipt.value);
    return receipt;
}
}
