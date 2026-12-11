#pragma once
#include "ui/Components.h"
#include "ui/PetCompanion.h"
namespace fg { class CelebrationPage; class FG_UI_EXPORT MainWindow : public QMainWindow {
 Q_OBJECT
public: explicit MainWindow(fg::AppServices& services,QWidget* parent=nullptr);
 ~MainWindow() override;
signals: void pageActivated(fg::PageId page);
public slots:
void navigate(fg::PageId page);void refreshAll();void openNewTaskDialog();void openEditTaskDialog(fg::TaskId taskId);void confirmDeleteTask(fg::TaskId taskId);void openFocusForTask(fg::TaskId taskId);void openFocusPreset(int minutes);void showStatisticsHistory();void selectSavedTask(fg::TaskId taskId);void onFocusCompleted(fg::CompletionResult result);void onPetLeveled(fg::FeedReceipt receipt);void showNotice(QString message,fg::NoticeLevel level);
protected: void closeEvent(QCloseEvent* event)override;
void resizeEvent(QResizeEvent* event) override;
void changeEvent(QEvent* event) override;
void showEvent(QShowEvent* event) override;
void hideEvent(QHideEvent* event) override;
private: AppServices& services_;QStackedWidget* stack_=nullptr;Sidebar* sidebar_=nullptr;Toast* notice_=nullptr;QVector<LayoutPage*> pages_;
 PetCompanion* companion_=nullptr;
 PetCompanion* desktopCompanion_=nullptr;
 void updateDesktopCompanion();
 QStackedWidget* rootStack_=nullptr; CelebrationPage* celebration_=nullptr;
 SessionId celebrationSession_;
 bool refreshQueued_=false;
 bool closing_=false;
}; }
