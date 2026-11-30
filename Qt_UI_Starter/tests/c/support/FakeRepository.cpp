#include "FakeRepository.h"
namespace fg {
FakeRepository::FakeRepository(QObject* parent) : MockRepository(parent) {}

int FakeRepository::levelOf(qint64 cumulativeExp)
{
 if(cumulativeExp>=150)return 3;
 if(cumulativeExp>=50)return 2;
 return 1;
}

Coins FakeRepository::ledgerCoins() const
{
 Coins sum=0;
 for(const auto& row:disk_.ledger)sum+=row.delta;
 return sum;
}

int FakeRepository::ledgerRows() const { return disk_.ledger.size(); }

int FakeRepository::rewardRows(const SessionId& id) const
{
 int count=0;
 for(const auto& row:disk_.ledger)
  if(row.reason==QStringLiteral("focus_reward")&&row.sessionId==id)++count;
 return count;
}

void FakeRepository::resetFailures()
{
 creditFail_=Injection{};
 feedFail_=Injection{};
 readFail_=Injection{};
}

void FakeRepository::failNextCredit(const AppError& error,bool atCommit)
{
 creditFail_.active=true;creditFail_.atCommit=atCommit;creditFail_.error=error;
}

void FakeRepository::failNextFeed(const AppError& error,bool atCommit)
{
 feedFail_.active=true;feedFail_.atCommit=atCommit;feedFail_.error=error;
}

void FakeRepository::failNextSessionRead(const AppError& error)
{
 readFail_.active=true;readFail_.atCommit=false;readFail_.error=error;
}

void FakeRepository::seedPet(qint64 cumulativeExp,int mood)
{
 disk_.cumulativeExp=cumulativeExp;
 disk_.mood=qBound(0,mood,100);
}

SessionId FakeRepository::addSession(int plannedSeconds,SessionStatus status,FocusMode mode,int elapsedSeconds)
{
 FocusSession s;
 s.sessionId=QUuid::createUuid().toString(QUuid::WithoutBraces);
 s.mode=mode;
 s.plannedSeconds=plannedSeconds;
 s.elapsedSeconds=elapsedSeconds>=0?elapsedSeconds:(status==SessionStatus::Completed?plannedSeconds:0);
 s.startedAtUtc=QDateTime::currentDateTimeUtc();
 s.updatedAtUtc=s.startedAtUtc;
 s.status=status;
 s.rewardState=status==SessionStatus::Completed?RewardState::Pending:RewardState::NotEligible;
 if(status==SessionStatus::Completed||status==SessionStatus::Abandoned){
  s.endedAtUtc=s.startedAtUtc.addSecs(s.elapsedSeconds);
  s.endedLocalDate=QDate::currentDate();
 }
 disk_.sessions.insert(s.sessionId,s);
 return s.sessionId;
}

Result<std::optional<FocusSession>> FakeRepository::session(const SessionId& id) const
{
 if(readFail_.active){
  AppError error=readFail_.error;
  readFail_=Injection{};
  return {false,{},error};
 }
 const auto it=disk_.sessions.constFind(id);
 if(it==disk_.sessions.constEnd())return {true,std::optional<FocusSession>{},{}};
 return {true,std::optional<FocusSession>{it.value()},{}};
}

PetSnapshot FakeRepository::petValue() const
{
 PetSnapshot pet;
 pet.coins=ledgerCoins();
 pet.cumulativeExp=disk_.cumulativeExp;
 pet.mood=disk_.mood;
 pet.level=levelOf(disk_.cumulativeExp);
 return pet;
}

Result<PetSnapshot> FakeRepository::petSnapshot() const { return {true,petValue(),{}}; }

Result<SettlementReceipt> FakeRepository::creditRewardAtomically(const RewardCreditRequest& request)
{
 // 1. 事务内重读会话并复核门槛
 const auto it=disk_.sessions.constFind(request.sessionId);
 if(it==disk_.sessions.constEnd())
  return {false,{}, {AppErrorCode::NotFound,QStringLiteral("找不到这条专注记录"),{}}};
 FocusSession record=it.value();
 if(record.status!=SessionStatus::Completed||(record.mode!=FocusMode::Focus&&record.mode!=FocusMode::Custom)
    ||record.plannedSeconds<=0||record.elapsedSeconds!=record.plannedSeconds)
  return {false,{}, {AppErrorCode::InvalidState,QStringLiteral("事务内复核：该会话不可结算"),{}}};
 const Coins expected=Coins(record.plannedSeconds/300)*4;
 if(request.expectedCoins!=expected)
  return {false,{}, {AppErrorCode::Validation,QStringLiteral("事务内复核：奖励金额与记录不一致"),{}}};

 // 2. 唯一索引 ux_focus_reward：已存在则返回原金额，不重复插入
 for(const auto& row:disk_.ledger){
  if(row.reason!=QStringLiteral("focus_reward")||row.sessionId!=request.sessionId)continue;
  record.rewardState=RewardState::Settled;
  disk_.sessions[record.sessionId]=record;
  SettlementReceipt receipt;
  receipt.sessionId=record.sessionId;
  receipt.coins=row.delta;
  receipt.newlyCredited=false;
  receipt.pet=petValue();
  return {true,receipt,{}};
 }

 AppError injected;
 bool hasInjection=false;
 if(creditFail_.active){
  injected=creditFail_.error;
  hasInjection=true;
  const bool atCommit=creditFail_.atCommit;
  creditFail_=Injection{};
  if(!atCommit)return {false,{},injected};
 }

 // 3. 插入收入行 + 标记 Settled（同一事务）
 const Disk backup=disk_;
 LedgerRow row;
 row.operationId=QStringLiteral("reward:")+record.sessionId;
 row.sessionId=record.sessionId;
 row.reason=QStringLiteral("focus_reward");
 row.delta=expected;
 disk_.ledger.push_back(row);
 record.rewardState=RewardState::Settled;
 disk_.sessions[record.sessionId]=record;

 if(hasInjection){
  disk_=backup;  // 提交失败：流水与 reward_state 一起回滚
  return {false,{},injected};
 }

 SettlementReceipt receipt;
 receipt.sessionId=record.sessionId;
 receipt.coins=expected;
 receipt.newlyCredited=true;
 receipt.pet=petValue();
 return {true,receipt,{}};
}

Result<FeedReceipt> FakeRepository::feedPetAtomically(const FeedCommand& command)
{
 // BEGIN IMMEDIATE 后先按 operation_id 查重：同一操作重试不再扣钱。
 // DATABASE_CONTRACT：命中时返回“原事件回执”且 newlyApplied=false——
 // 金额/经验/心情增量都取原流水记录的真实前后值，不是 0，也不代表这次又扣了一遍。
 for(const auto& row:disk_.ledger){
  if(row.operationId!=command.operationId)continue;
  if(row.reason!=QStringLiteral("feed"))
   return {false,{}, {AppErrorCode::Validation,QStringLiteral("operation_id 已被其他业务占用"),{}}};
  FeedReceipt replay;
  replay.operationId=command.operationId;
  replay.newlyApplied=false;
  replay.coinsSpent=-row.delta;
  replay.expAdded=row.expAfter-row.expBefore;
  replay.moodAdded=row.moodAfter-row.moodBefore;
  replay.levelBefore=levelOf(row.expBefore);
  replay.levelAfter=levelOf(row.expAfter);
  replay.pet=petValue();
  return {true,replay,{}};
 }

 AppError injected;
 bool hasInjection=false;
 if(feedFail_.active){
  injected=feedFail_.error;
  hasInjection=true;
  const bool atCommit=feedFail_.atCommit;
  feedFail_=Injection{};
  if(!atCommit)return {false,{},injected};
 }

 const Coins balance=ledgerCoins();
 if(balance<command.cost)
  return {false,{}, {AppErrorCode::InsufficientCoins,QStringLiteral("金币不足，完成专注后再来"),{}}};

 const Disk backup=disk_;
 const qint64 expBefore=disk_.cumulativeExp;
 const int moodBefore=disk_.mood;
 disk_.cumulativeExp=expBefore+command.expGain;
 disk_.mood=qMin(100,moodBefore+command.moodGain);

 LedgerRow row;
 row.operationId=command.operationId;
 row.reason=QStringLiteral("feed");
 row.delta=-command.cost;
 row.expBefore=expBefore;
 row.expAfter=disk_.cumulativeExp;
 row.moodBefore=moodBefore;
 row.moodAfter=disk_.mood;
 disk_.ledger.push_back(row);

 if(hasInjection){
  disk_=backup;  // 任一写入失败：流水/EXP/心情一起回滚
  return {false,{},injected};
 }

 FeedReceipt receipt;
 receipt.operationId=command.operationId;
 receipt.newlyApplied=true;
 receipt.coinsSpent=command.cost;
 receipt.expAdded=command.expGain;
 receipt.moodAdded=disk_.mood-moodBefore;
 receipt.levelBefore=levelOf(expBefore);
 receipt.levelAfter=levelOf(disk_.cumulativeExp);
 receipt.pet=petValue();
 return {true,receipt,{}};
}
}
