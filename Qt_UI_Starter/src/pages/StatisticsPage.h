#pragma once
#include "ui/Components.h"
namespace fg { class FG_UI_EXPORT StatisticsPage : public LayoutPage {
 Q_OBJECT
public:
 explicit StatisticsPage(AppServices& services,QWidget* parent=nullptr);
public slots:
 void refresh();
 void revealHistory();
private:
 void renderHistory(const QVector<SessionHistoryRow>& history);
 void renderCategories(const StatisticsSnapshot& snapshot);
 QVector<QLabel*> categoryTasks_,categoryToday_,categoryTotal_;
 QVector<QProgressBar*> categoryProgress_;
 QComboBox* historyPeriod_=nullptr;
}; }
