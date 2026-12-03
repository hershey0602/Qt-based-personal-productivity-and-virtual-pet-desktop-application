#pragma once
#include "ui/Components.h"
namespace fg {
class FG_UI_EXPORT ReviewPage : public LayoutPage {
 Q_OBJECT
public:
 explicit ReviewPage(AppServices& services,QWidget* parent=nullptr);
 bool saveReviewIfDirty();
 QDate selectedDate() const { return selectedDate_; }
 QDate displayedMonth() const { return month_; }
public slots:
 void refresh();
 bool selectDate(const QDate& date);
private:
 bool loadDate(const QDate& date,bool force);
 void markDirty();
 void renderMonth();
 void showError(const QString& message);
 QDate selectedDate_,month_;
 QVector<DailyReview> monthRecords_;
 QGridLayout* calendar_=nullptr;
 QLabel* monthTitle_=nullptr;
 QLabel* monthSummary_=nullptr;
 QVector<QLabel*> moodCounts_;
 QVector<QPushButton*> moods_;
 QDateEdit* reviewDate_=nullptr;
 QTextEdit* content_=nullptr;
 QPlainTextEdit* note_=nullptr;
 QPushButton* save_=nullptr;
 QPushButton* saveNote_=nullptr;
 QLabel* error_=nullptr;
 QTimer* autosave_=nullptr;
 bool dirty_=false,loading_=false,loaded_=false;
};
}
