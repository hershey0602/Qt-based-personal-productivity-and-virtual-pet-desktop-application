#pragma once
#include "contracts/ServicePorts.h"
namespace fg { class FG_UI_EXPORT CompletionCoordinator : public QObject {
 Q_OBJECT
public:
 CompletionCoordinator(IFocusEngine& focus, IRewardService& rewards, IRepository& repository, QObject* parent=nullptr);
public slots:
void settle(fg::SessionId sessionId);
OperationResult retry(const SessionId& sessionId);
OperationResult retryPending();
signals:
void settlementCompleted(fg::SettlementReceipt receipt);
void settlementFailed(fg::SessionId sessionId, fg::AppError error);
private:
 OperationResult attempt(const SessionId& id, bool notifyFailure);
 QSet<SessionId> settling_;
 IFocusEngine& focus_; IRewardService& rewards_; IRepository& repository_;
}; }
