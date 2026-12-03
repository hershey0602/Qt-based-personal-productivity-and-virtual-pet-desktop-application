#include "StatisticsPage.h"
namespace fg {
namespace {
QLabel* heading(const QString& text,QWidget* parent){auto label=new QLabel(text,parent);label->setStyleSheet("font-size:16px;font-weight:700;color:#2E4933;");return label;}
void clearRows(QLayout* layout){while(auto item=layout->takeAt(0)){if(auto widget=item->widget()){widget->hide();widget->deleteLater();}delete item;}}
}
StatisticsPage::StatisticsPage(AppServices& services,QWidget* parent):LayoutPage(services,"statistics",parent){
 auto root=qobject_cast<QVBoxLayout*>(component("statistics")->layout());
 auto categories=createCard("statistics.categories",this);auto categoryBox=new QVBoxLayout(categories);categoryBox->setContentsMargins(20,18,20,20);categoryBox->setSpacing(14);categoryBox->addWidget(heading(QStringLiteral("分类概览"),categories));
 auto categoryGrid=new QGridLayout;categoryGrid->setSpacing(12);QStringList names={QStringLiteral("学习"),QStringLiteral("工作"),QStringLiteral("生活"),QStringLiteral("自由专注")};QStringList colors={"#F0F5E4","#FFF4DE","#ECF5EC","#F2F0F7"};
 for(int i=0;i<4;++i){auto card=new QFrame(categories);card->setObjectName(QString("statistics_category%1").arg(i));card->setProperty("role","category");card->setStyleSheet(QString("QFrame[role=\"category\"] {background:%1;border:1px solid #E5EBDD;border-radius:14px;}").arg(colors[i]));auto box=new QVBoxLayout(card);box->setContentsMargins(16,14,16,14);box->setSpacing(8);box->addWidget(heading(names[i],card));auto tasks=new QLabel(card);tasks->setObjectName(QString("statistics_category%1_tasks").arg(i));tasks->setProperty("role","muted");tasks->setWordWrap(true);tasks->setStyleSheet("font-size:12px;color:#7C8A70;");box->addWidget(tasks);categoryTasks_<<tasks;
  auto progress=new QProgressBar(card);progress->setTextVisible(false);progress->setFixedHeight(5);progress->setStyleSheet("QProgressBar{border:0;border-radius:2px;background:#E0E7D8;}QProgressBar::chunk{border-radius:2px;background:#83A16B;}");box->addWidget(progress);categoryProgress_<<progress;
  auto caption=new QLabel(QStringLiteral("今日专注"),card);caption->setStyleSheet("font-size:12px;color:#7C8A70;");box->addWidget(caption);auto today=new QLabel(card);today->setObjectName(QString("statistics_category%1_today").arg(i));today->setStyleSheet("font-size:23px;font-weight:700;color:#355538;");box->addWidget(today);categoryToday_<<today;auto total=new QLabel(card);total->setObjectName(QString("statistics_category%1_total").arg(i));total->setProperty("role","muted");total->setWordWrap(true);total->setStyleSheet("font-size:12px;color:#7C8A70;");box->addWidget(total);categoryTotal_<<total;categoryGrid->addWidget(card,0,i);categoryGrid->setColumnStretch(i,1);
 }
 categoryBox->addLayout(categoryGrid);root->insertWidget(2,categories);
 auto historyLayout=qobject_cast<QVBoxLayout*>(component("statistics.history")->layout());auto label=component("statistics.history.heading");historyLayout->removeWidget(label);auto historyHeader=new QWidget;auto historyHeaderLayout=new QHBoxLayout(historyHeader);historyHeaderLayout->setContentsMargins(0,0,0,0);historyHeaderLayout->addWidget(label);historyHeaderLayout->addStretch();historyPeriod_=new QComboBox(historyHeader);historyPeriod_->setObjectName("statistics_historyPeriod");historyPeriod_->addItems({QStringLiteral("全部记录"),QStringLiteral("今天"),QStringLiteral("近7天")});historyPeriod_->setMinimumHeight(32);historyHeaderLayout->addWidget(historyPeriod_);historyLayout->insertWidget(0,historyHeader);
 auto rows=component("statistics.table");historyLayout->removeWidget(rows);auto scroll=new QScrollArea;scroll->setObjectName("statistics_historyScroll");scroll->setFrameShape(QFrame::NoFrame);scroll->setWidgetResizable(true);scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);scroll->setMinimumHeight(180);scroll->setMaximumHeight(390);scroll->setWidget(rows);historyLayout->addWidget(scroll);connect(historyPeriod_,&QComboBox::currentIndexChanged,this,[this]{refresh();});refresh();
}
void StatisticsPage::renderCategories(const StatisticsSnapshot& snapshot){
 for(int i=0;i<4;++i){CategoryStatistics category;category.category=i==3?-1:i;for(const auto& value:snapshot.categories)if(value.category==category.category)category=value;
  if(i==3){int count=0;for(const auto& entry:snapshot.history)if(!entry.session.taskId&&entry.session.status==SessionStatus::Completed)++count;categoryTasks_[i]->setText(QStringLiteral("完成专注 %1 次").arg(count));categoryProgress_[i]->setStyleSheet("QProgressBar{border:0;background:transparent;}QProgressBar::chunk{background:transparent;}");categoryProgress_[i]->setValue(0);}
  else {categoryTasks_[i]->setText(QStringLiteral("任务 %1 · 已完成 %2").arg(category.tasks.total).arg(category.tasks.completed));categoryProgress_[i]->setValue(category.tasks.total?category.tasks.completed*100/category.tasks.total:0);}
  categoryToday_[i]->setText(QStringLiteral("%1 分钟").arg(category.todaySeconds/60));categoryToday_[i]->setToolTip(QStringLiteral("今日专注时长"));categoryTotal_[i]->setText(QStringLiteral("累计 %1 分钟").arg(category.totalSeconds/60));
 }
}
void StatisticsPage::renderHistory(const QVector<SessionHistoryRow>& history){auto rows=component("statistics.table");auto layout=rows->layout();clearRows(layout);layout->setAlignment(Qt::AlignTop);int count=0;
 for(const auto& entry:history){const auto date=entry.session.endedLocalDate;if(historyPeriod_->currentIndex()==1&&date!=QDate::currentDate())continue;if(historyPeriod_->currentIndex()==2&&(!date||*date<QDate::currentDate().addDays(-6)||*date>QDate::currentDate()))continue;layout->addWidget(createFocusHistoryItem(entry,"statistics_history_",rows));++count;}
 if(!count){auto state=new StateView(rows);state->setState(":/fg/UI_ASSETS/states/state_empty_history.svg",QStringLiteral("还没有专注记录"));layout->addWidget(state);}
}
void StatisticsPage::refresh(){refreshView();const auto result=services_.statistics();if(result.ok){renderCategories(result.value);renderHistory(result.value.history);}else{auto rows=component("statistics.table");clearRows(rows->layout());auto error=new QLabel(result.error.message,rows);error->setProperty("role","error");error->setWordWrap(true);rows->layout()->addWidget(error);}}
void StatisticsPage::revealHistory(){if(auto viewport=parentWidget())if(auto area=qobject_cast<QScrollArea*>(viewport->parentWidget()))area->ensureWidgetVisible(component("statistics.history"));}
}
