#include "CompletionCoordinator.h"
namespace fg {
CompletionCoordinator::CompletionCoordinator(IFocusEngine& f,IRewardService& r,IRepository& db,QObject* parent)
 : QObject(parent),focus_(f),rewards_(r),repository_(db) {
 connect(&f,&IFocusEngine::completionPersisted,this,&CompletionCoordinator::settle);
}
OperationResult CompletionCoordinator::attempt(const SessionId& id, bool notifyFailure) {
 if(settling_.contains(id)) return {false,{AppErrorCode::InvalidState,QStringLiteral("该记录正在结算，请稍候"),{}}};
 settling_.insert(id);
 const auto stored=repository_.session(id);
 OperationResult outcome;
 if(!stored.ok) outcome={false,stored.error};
 else if(!stored.value || stored.value->status!=SessionStatus::Completed)
  outcome={false,{AppErrorCode::InvalidState,QStringLiteral("该专注尚未保存为完成记录"),{}}};
 else {
  const auto receipt=rewards_.settleCompletedSession(id);
  outcome={receipt.ok,receipt.error};
  if(receipt.ok){focus_.applySettlementSuccess(receipt.value);emit settlementCompleted(receipt.value);}
  else focus_.applySettlementFailure(id,receipt.error);
 }
 settling_.remove(id);
 if(!outcome.ok && notifyFailure)emit settlementFailed(id,outcome.error);
 return outcome;
}
void CompletionCoordinator::settle(fg::SessionId id){if(!settling_.contains(id))attempt(id,true);}
OperationResult CompletionCoordinator::retry(const SessionId& id){
 const auto current=focus_.snapshot();
 if(current.state==FocusState::SaveFailed && current.sessionId==id)
  return focus_.retryCompletionSave(id); // B保存成功后由completionPersisted接入结算。
 return attempt(id,false); // 同步失败由调用者显示一次。
}
OperationResult CompletionCoordinator::retryPending(){
 const auto rows=repository_.pendingCompletions();if(!rows.ok){emit settlementFailed(SessionId{},rows.error);return {false,rows.error};}
 OperationResult firstFailure{true,{}};SessionId failedId;
 for(const auto& row:rows.value){const auto result=attempt(row.sessionId,false);if(!result.ok && firstFailure.ok){firstFailure=result;failedId=row.sessionId;}}
 if(!firstFailure.ok)emit settlementFailed(failedId,firstFailure.error);
 return firstFailure;
}
}
