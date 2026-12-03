#include "AppComposition.h"
#include "mocks/MockPorts.h"
#include "services/Repository.h"
#include "services/SettingsService.h"
#include "services/TaskManager.h"
#include "services/StatisticsService.h"
#include "services/FocusEngine.h"
#include "services/RewardService.h"
#include "services/PetManager.h"
#include "services/MusicController.h"
#include "services/CompletionSound.h"
namespace fg {
AppComposition::AppComposition(const QString& d,ModelMode mode,QObject* parent):QObject(parent),directory_(d),mode_(mode){}
OperationResult AppComposition::initialize(){
 if(services_)return {true,{}};
 ISettingsService* settings=nullptr;ITaskService* tasks=nullptr;IStatisticsService* stats=nullptr;
 IFocusEngine* focus=nullptr;IRewardService* rewards=nullptr;IPetService* pet=nullptr;ICompletionSound* sound=nullptr;
 auto fail=[this](const OperationResult& error){shutdown();return error;};
 if(mode_==ModelMode::Live){
  if(directory_.isEmpty() || !QDir().mkpath(directory_))return {false,{AppErrorCode::Persistence,QStringLiteral("无法创建本地数据目录"),directory_}};
  instanceLock_=std::make_unique<QLockFile>(QDir(QDir(directory_).canonicalPath()).filePath(".focusgarden.lock"));
  instanceLock_->setStaleLockTime(0);
  if(!instanceLock_->tryLock())return fail({false,{instanceLock_->error()==QLockFile::LockFailedError?AppErrorCode::ActiveSessionConflict:AppErrorCode::Persistence,QStringLiteral("拾光岛已在运行，或本地数据目录无法访问"),directory_}});
  settings=own(settingsFactory_ ? settingsFactory_(this) : new SettingsService(QDir(directory_).filePath("app.ini"),this));
  auto result=settings->load();if(!result.ok)return fail(result);
  repository_=own(repositoryFactory_ ? repositoryFactory_(this) : new Repository(this));
  result=repository_->open(QDir(directory_).filePath("focusgarden.sqlite"));if(!result.ok)return fail(result);
  repositoryOpened_=true;
  result=repository_->recoverInterruptedSessions(QDateTime::currentDateTimeUtc());if(!result.ok)return fail(result);
  tasks=own(new TaskManager(*repository_,this));stats=own(new StatisticsService(*repository_,this));
  focus=own(new FocusEngine(*repository_,*settings,this));rewards=own(new RewardService(*repository_,this));
  pet=own(new PetManager(*repository_,this));music_=own(new MusicController(*settings,this));sound=own(new CompletionSound(*settings,this));
 } else {
  settings=own(new MockSettingsService(this));repository_=own(new MockRepository(this));
  tasks=own(new MockTaskManager(this));stats=own(new MockStatisticsService(this));focus=own(new MockFocusEngine(this));
  rewards=own(new MockRewardService(this));pet=own(new MockPetManager(this));music_=own(new MockMusicController(this));sound=own(new MockCompletionSound(this));
 }
 completion_=own(new CompletionCoordinator(*focus,*rewards,*repository_,this));
 services_=own(new AppServices(*tasks,*stats,*focus,*pet,*settings,*music_,*completion_,mode_,this));
 connect(focus,&IFocusEngine::completionPersisted,sound,&ICompletionSound::playForCompletedSession);
 auto report=[this](AppError error){qWarning().noquote()<<error.diagnostic;emit services_->notice(error.message,NoticeLevel::Error);};
 connect(rewards,&IRewardService::errorOccurred,services_,report);
 connect(sound,&ICompletionSound::errorOccurred,services_,report);
 if(mode_==ModelMode::Live){
  const auto loaded=music_->loadPlaylist();if(!loaded.ok)return fail(loaded);
  const auto pending=completion_->retryPending();
  if(!pending.ok)QTimer::singleShot(0,services_,[this,error=pending.error]{emit services_->notice(error.message,NoticeLevel::Error);});
 }
 return {true,{}};
}
AppServices& AppComposition::services()const{Q_ASSERT(services_);return *services_;}
void AppComposition::retryPendingCompletions(){if(completion_ && mode_==ModelMode::Live)completion_->retryPending();}
void AppComposition::shutdown(){
 if(music_ && mode_==ModelMode::Live){const auto stopped=music_->stop();if(!stopped.ok)qWarning().noquote()<<stopped.error.diagnostic;}
 while(!owned_.isEmpty()){
  auto object=owned_.takeLast();
  if(object==repository_ && repositoryOpened_){const auto closed=repository_->close();if(!closed.ok)qWarning().noquote()<<closed.error.diagnostic;repositoryOpened_=false;}
  delete object;
 }
 services_=nullptr;repository_=nullptr;music_=nullptr;completion_=nullptr;
 instanceLock_.reset();
}
}
