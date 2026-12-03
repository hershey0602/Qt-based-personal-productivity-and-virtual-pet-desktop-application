#pragma once
#include <QtWidgets>
#include <functional>
#include "services/AppServices.h"
namespace fg {
enum class ButtonRole { Primary, Outline, Danger, Soft, Yellow, Quiet, Icon };
FG_UI_EXPORT QFrame* createCard(const QString& componentId,QWidget* parent=nullptr);
FG_UI_EXPORT QPushButton* createButton(const QString& componentId,const QString& text,ButtonRole role,QWidget* parent=nullptr);
FG_UI_EXPORT void setSmallButton(QPushButton& button);
FG_UI_EXPORT QFrame* createFocusHistoryItem(const SessionHistoryRow& entry,const QString& prefix,QWidget* parent=nullptr);
FG_UI_EXPORT QString objectId(QString id);
class FG_UI_EXPORT ElidedLabel : public QLabel {
public:
 explicit ElidedLabel(const QString& text, QWidget* parent=nullptr);
 QSize minimumSizeHint() const override { return {40, fontMetrics().height()+4}; }
protected: void paintEvent(QPaintEvent*) override;
};
class FG_UI_EXPORT BaseCard : public QFrame {
public: explicit BaseCard(const QString& componentId, QWidget* parent=nullptr);
};
class FG_UI_EXPORT MetricCard : public BaseCard {
public:
 MetricCard(const QString& componentId, const QString& title, const QString& assetPath, QWidget* parent=nullptr);
 void setValue(const QString& value);
private: QLabel* value_;
};
class FG_UI_EXPORT Toast : public QLabel {
 Q_OBJECT
public:
 explicit Toast(QWidget* parent=nullptr);
 void showMessage(const QString& message, NoticeLevel level);
private: QTimer timer_;
};
class FG_UI_EXPORT TimerRing : public QWidget {
 Q_OBJECT
public: explicit TimerRing(QWidget* p=nullptr):QWidget(p){} void setSnapshot(const FocusSnapshot& snapshot);
protected: void paintEvent(QPaintEvent*)override;
private: FocusSnapshot snapshot_;
};
class FG_UI_EXPORT WeekBarChart : public QWidget {
 Q_OBJECT
public: explicit WeekBarChart(QWidget* p=nullptr):QWidget(p){} void setDays(const QVector<DailyFocus>& days);
protected: void paintEvent(QPaintEvent*)override;
private: QVector<DailyFocus> days_;
};
class FG_UI_EXPORT StateView : public QWidget {
 Q_OBJECT
public: explicit StateView(QWidget* p=nullptr); void setState(const QString& assetPath,const QString& message);
private: QLabel *art_,*text_;
};
class FG_UI_EXPORT Sidebar : public QFrame {
 Q_OBJECT
public: explicit Sidebar(QWidget* p=nullptr);void select(PageId id);void setCompact(bool compact);
signals: void pageRequested(fg::PageId page);
private: QVector<QPushButton*> buttons_;
};
class FG_UI_EXPORT TopHeader : public QFrame {
public: explicit TopHeader(QWidget* p=nullptr);
};
// Builds the frozen JSON layouts once. Page owners connect business behavior in their own files.
class FG_UI_EXPORT LayoutPage : public QWidget {
 Q_OBJECT
public:
 LayoutPage(AppServices& services,const QString& key,QWidget* p=nullptr);
 void refreshView();
 QWidget* component(const QString& id)const;
signals: void actionRequested(QString action);
protected:
 AppServices& services_;QString key_;
 void showResult(const OperationResult& result);
 void resizeEvent(QResizeEvent* event) override;
private:
 QWidget* build(const QJsonObject& node);
 QHash<QString,QWidget*> nodes_;QHash<QString,QString> bindings_;
};
}
