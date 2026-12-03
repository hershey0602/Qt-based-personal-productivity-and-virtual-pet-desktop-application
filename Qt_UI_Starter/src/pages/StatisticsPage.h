#pragma once
#include "ui/Components.h"
namespace fg { class FG_UI_EXPORT StatisticsPage : public LayoutPage {
 Q_OBJECT
public:
 explicit StatisticsPage(AppServices& services,QWidget* parent=nullptr);
 bool saveReviewIfDirty();
public slots:
 void refresh();
 void revealHistory();
private:
 void renderHistory(const QVector<SessionHistoryRow>& history);
 void renderCategories(const StatisticsSnapshot& snapshot);
 void loadReview(const QDate& date);
 void markReviewDirty();
 QVector<QLabel*> categoryTasks_,categoryToday_,categoryTotal_;
 QVector<QProgressBar*> categoryProgress_;
 QComboBox* historyPeriod_=nullptr;
 QDateEdit* reviewDate_=nullptr;
 QTextEdit* reviewText_=nullptr;
 QButtonGroup* moodGroup_=nullptr;
 QPushButton* saveReview_=nullptr;
 QLabel* reviewError_=nullptr;
 QDate loadedDate_;
 bool reviewDirty_=false;
 bool loadingReview_=false;
}; }
