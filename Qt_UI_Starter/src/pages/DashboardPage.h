#pragma once
#include "ui/Components.h"
namespace fg { class FG_UI_EXPORT DashboardPage : public LayoutPage {
Q_OBJECT
public:
explicit DashboardPage(fg::AppServices& services,QWidget* parent=nullptr);
public slots:
void refresh();
signals:
void navigationRequested(fg::PageId page);
void focusPresetRequested(int minutes);
void newTaskRequested();
void statisticsRequested();
private:
 void renderTasks(const Result<QVector<Task>>& result);
 void setLabel(const QString& id, const QString& text);
 QLabel* date_ = nullptr;
 QDate renderedDate_;
 bool todayOnly_ = false;
}; }
