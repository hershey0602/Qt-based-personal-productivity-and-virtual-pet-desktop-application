#include "MainWindow.h"
#include "pages/DashboardPage.h"
#include "pages/TaskPage.h"
#include "pages/FocusPage.h"
#include "pages/PetPage.h"
#include "pages/StatisticsPage.h"
#include "pages/ReviewPage.h"
#include "pages/MusicPage.h"
#include "pages/SettingsPage.h"
#include "ui/TaskEditDialog.h"
#include "ui/ResultDialog.h"
#include "ui/CelebrationPage.h"
namespace fg {
MainWindow::MainWindow(AppServices& s,QWidget* p):QMainWindow(p),services_(s){setWindowTitle(QStringLiteral("拾光岛 · Focus Garden"));setWindowIcon(QIcon(":/fg/UI_ASSETS/app_logo.svg"));resize(1366,820);setMinimumSize(1280,720);auto outer=new QFrame;outer->setProperty("role","outer");auto ol=new QHBoxLayout(outer);ol->setContentsMargins(12,12,12,12);ol->setSpacing(0);sidebar_=new Sidebar;ol->addWidget(sidebar_);auto right=new QWidget;auto l=new QVBoxLayout(right);l->setContentsMargins(0,0,0,0);l->setSpacing(0);auto header=new TopHeader;l->addWidget(header);notice_=new Toast;l->addWidget(notice_);stack_=new QStackedWidget;stack_->setObjectName("main_pages");l->addWidget(stack_);ol->addWidget(right,1);
 rootStack_=new QStackedWidget;setCentralWidget(rootStack_);rootStack_->addWidget(outer);
 celebration_=new CelebrationPage;rootStack_->addWidget(celebration_);
 celebration_->onContinue=[this]{rootStack_->setCurrentIndex(0);const auto current=services_.focus();if(current.state==FocusState::Completed && current.sessionId==celebrationSession_){const auto prepared=services_.prepareNextRound(FocusMode::Focus);if(!prepared.ok)showNotice(prepared.error.message,NoticeLevel::Error);}};
 auto dash=new DashboardPage(s);auto task=new TaskPage(s);auto focus=new FocusPage(s);auto pet=new PetPage(s);auto stats=new StatisticsPage(s);auto music=new MusicPage(s);auto settings=new SettingsPage(s);auto review=new ReviewPage(s);pages_={dash,task,focus,pet,stats,music,settings,review};for(auto page:pages_){auto scroll=new QScrollArea;scroll->setWidgetResizable(true);scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);scroll->setWidget(page);stack_->addWidget(scroll);}
 companion_=new PetCompanion(right);
 desktopCompanion_=new PetCompanion(nullptr,true,true);desktopCompanion_->setPageVisible(false);
 connect(companion_,&PetCompanion::collapsedChanged,desktopCompanion_,&PetCompanion::setCollapsed);
 connect(desktopCompanion_,&PetCompanion::collapsedChanged,companion_,&PetCompanion::setCollapsed);
 auto syncPet=[this]{const auto value=services_.pet();if(value.ok){companion_->setPet(value.value);desktopCompanion_->setPet(value.value);}};
 syncPet();companion_->setFocusState(s.focus().state);
 desktopCompanion_->setFocusState(s.focus().state);
 connect(&s,&AppServices::dataChanged,companion_,syncPet);
 connect(&s,&AppServices::focusChanged,companion_,[this](FocusSnapshot v){companion_->setFocusState(v.state);});
 connect(&s,&AppServices::focusChanged,desktopCompanion_,[this](FocusSnapshot v){desktopCompanion_->setFocusState(v.state);});
 connect(&s,&AppServices::focusCompleted,companion_,[this](CompletionResult){companion_->react(PetCompanion::Action::Celebrate);});
 connect(&s,&AppServices::focusCompleted,desktopCompanion_,[this](CompletionResult){desktopCompanion_->react(PetCompanion::Action::Celebrate);});
 connect(&s,&AppServices::petFed,companion_,[this](FeedReceipt){companion_->react(PetCompanion::Action::Feeding);});
 connect(&s,&AppServices::petFed,desktopCompanion_,[this](FeedReceipt){desktopCompanion_->react(PetCompanion::Action::Feeding);});
 connect(settings,&SettingsPage::companionToggled,companion_,&PetCompanion::setCompanionEnabled);
 connect(settings,&SettingsPage::companionToggled,desktopCompanion_,&PetCompanion::setCompanionEnabled);
 connect(qApp,&QGuiApplication::applicationStateChanged,this,[this](Qt::ApplicationState){updateDesktopCompanion();});
 connect(sidebar_,&Sidebar::pageRequested,this,&MainWindow::navigate);connect(dash,&DashboardPage::navigationRequested,this,&MainWindow::navigate);connect(dash,&DashboardPage::newTaskRequested,this,&MainWindow::openNewTaskDialog);connect(dash,&DashboardPage::focusPresetRequested,this,&MainWindow::openFocusPreset);connect(dash,&DashboardPage::statisticsRequested,this,&MainWindow::showStatisticsHistory);connect(task,&TaskPage::newTaskRequested,this,&MainWindow::openNewTaskDialog);connect(task,&TaskPage::editTaskRequested,this,&MainWindow::openEditTaskDialog);connect(task,&TaskPage::deleteTaskRequested,this,&MainWindow::confirmDeleteTask);connect(task,&TaskPage::focusTaskRequested,this,&MainWindow::openFocusForTask);connect(focus,&FocusPage::statisticsRequested,this,&MainWindow::showStatisticsHistory);
 connect(&s,&AppServices::dataChanged,this,[this]{if(!refreshQueued_){refreshQueued_=true;QMetaObject::invokeMethod(this,&MainWindow::refreshAll,Qt::QueuedConnection);}});connect(&s,&AppServices::focusChanged,focus,&FocusPage::refreshTimerOnly);connect(&s,&AppServices::musicChanged,music,&MusicPage::renderMusic);connect(&s,&AppServices::preferencesChanged,settings,&SettingsPage::renderPreferences);connect(&s,&AppServices::notice,this,&MainWindow::showNotice);connect(&s,&AppServices::focusCompleted,this,&MainWindow::onFocusCompleted);connect(&s,&AppServices::petLeveled,this,&MainWindow::onPetLeveled);navigate(PageId::Dashboard);
}
MainWindow::~MainWindow(){delete desktopCompanion_;}
void MainWindow::updateDesktopCompanion(){if(desktopCompanion_)desktopCompanion_->setPageVisible(isVisible()&&!closing_&&(isMinimized()||QGuiApplication::applicationState()!=Qt::ApplicationActive));}
void MainWindow::changeEvent(QEvent* event){QMainWindow::changeEvent(event);if(event->type()==QEvent::WindowStateChange)updateDesktopCompanion();}
void MainWindow::showEvent(QShowEvent* event){QMainWindow::showEvent(event);updateDesktopCompanion();}
void MainWindow::hideEvent(QHideEvent* event){QMainWindow::hideEvent(event);updateDesktopCompanion();}
void MainWindow::navigate(fg::PageId id){if(int(id)<0||int(id)>=pages_.size())return;stack_->setCurrentIndex(int(id));sidebar_->select(id);if(companion_)companion_->setPageVisible(id!=PageId::Pet);emit pageActivated(id);}
void MainWindow::refreshAll(){refreshQueued_=false;for(auto page:pages_)QMetaObject::invokeMethod(page,"refresh",Qt::DirectConnection);}
void MainWindow::openNewTaskDialog(){TaskEditDialog d(services_,std::nullopt,this);connect(&d,&TaskEditDialog::taskSaved,this,&MainWindow::selectSavedTask);d.exec();}
void MainWindow::openEditTaskDialog(fg::TaskId id){TaskEditDialog d(services_,id,this);connect(&d,&TaskEditDialog::taskSaved,this,&MainWindow::selectSavedTask);d.exec();}
void MainWindow::confirmDeleteTask(fg::TaskId id){ConfirmDialog d(QStringLiteral("删除任务"),QStringLiteral("确定删除该任务吗？历史专注记录仍会保留。"),QStringLiteral("删除"),this);d.setCommitAction([this,id]{return services_.softDeleteTask(id);});d.exec();}
void MainWindow::openFocusForTask(fg::TaskId id){navigate(PageId::Focus);auto r=services_.preselectFocusTask(id);if(!r.ok)showNotice(r.error.message,NoticeLevel::Error);}
void MainWindow::openFocusPreset(int minutes){navigate(PageId::Focus);auto c=services_.focus().config;c.minutes=minutes;c.mode=FocusMode::Focus;c.durationSource=DurationSource::ExplicitSelection;auto r=services_.configureFocus(c);if(!r.ok)showNotice(r.error.message,NoticeLevel::Error);}
void MainWindow::showStatisticsHistory(){navigate(PageId::Statistics);static_cast<StatisticsPage*>(pages_[4])->revealHistory();}
void MainWindow::selectSavedTask(fg::TaskId id){static_cast<TaskPage*>(pages_[1])->selectTask(id);}
void MainWindow::onFocusCompleted(fg::CompletionResult result){
 if(!closing_){
  celebrationSession_=result.sessionId;celebration_->present(result);rootStack_->setCurrentWidget(celebration_);
 }else showNotice(QStringLiteral("专注完成，%1 金币已到账").arg(result.coins),NoticeLevel::Success);
}
void MainWindow::onPetLeveled(fg::FeedReceipt receipt){
 const auto pet=services_.pet();const auto name=pet.ok?pet.value.name:QStringLiteral("宠物");
 if(QApplication::activeModalWidget() || closing_){showNotice(QStringLiteral("%1成长到了 Lv.%2").arg(name,QString::number(receipt.levelAfter)),NoticeLevel::Success);return;}
 ResultDialog dialog(receipt,this,name);dialog.exec();
}
void MainWindow::showNotice(QString message,fg::NoticeLevel level){notice_->showMessage(message,level);}
void MainWindow::resizeEvent(QResizeEvent* event){QMainWindow::resizeEvent(event);if(sidebar_)sidebar_->setCompact(width()<=1366);}
void MainWindow::closeEvent(QCloseEvent* event){
 QScopedValueRollback<bool> closing(closing_,true);
 const auto original=services_.focus();
 if(original.state==FocusState::Running || original.state==FocusState::Paused || original.state==FocusState::SaveFailed){
  ConfirmDialog dialog(QStringLiteral("退出拾光岛"),QStringLiteral("是否放弃本轮专注并退出？确认后不保留本轮记录，也不发放金币。"),QStringLiteral("是"),this);
  dialog.setCancelText(QStringLiteral("否"));
  const auto expectedId=original.sessionId;
  dialog.setCommitAction([this,expectedId]{
   const auto current=services_.focus();
   if(current.state==FocusState::Idle || current.state==FocusState::Completed || current.state==FocusState::RewardPending)return OperationResult{true,{}};
   if(!expectedId || current.sessionId!=expectedId)return OperationResult{false,{AppErrorCode::StaleSession,QStringLiteral("会话已改变，请重新确认退出"),{}}};
   return services_.abandonFocus(*expectedId);
  });
  if(dialog.exec()!=QDialog::Accepted){event->ignore();return;}
 }
 if(!static_cast<ReviewPage*>(pages_[7])->saveReviewIfDirty()){navigate(PageId::Review);event->ignore();return;}
 event->accept();
}
}
