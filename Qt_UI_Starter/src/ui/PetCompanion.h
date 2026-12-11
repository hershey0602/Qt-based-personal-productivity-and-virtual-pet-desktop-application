#pragma once
#include <QtWidgets>
#include "contracts/DomainTypes.h"
namespace fg {
// Shared animated artwork. Floating mode adds drag, collapse and saved position.
class FG_UI_EXPORT PetCompanion : public QWidget {
 Q_OBJECT
public:
 enum class Action { Idle, Attention, Happy, Feeding, Celebrate };
 Q_ENUM(Action)
 explicit PetCompanion(QWidget* parent, bool floating=true, bool desktop=false);
 void setPet(const PetSnapshot& pet);
 void setFocusState(FocusState state);
 void react(Action action);
 void setCompanionEnabled(bool enabled);
 void setPageVisible(bool visible);
 bool rigReady() const {return !head_.isNull()&&!body_.isNull()&&!leftArm_.isNull()&&!rightArm_.isNull();}
 qreal headAngle() const {return look_.x()*18.;}
 qreal headVerticalOffset() const {return look_.y()*3.5;}
 int waveFrame() const;
 bool waveReady() const { return waveFrames_.size()==8; }
 bool clapReady() const { return clapFrames_.size()==8; }
 int clapFrame() const;
 int lookDirection() const;
 int petLevel() const { return level_; }
 bool collapsed() const { return collapsed_; }
 Action action() const { return action_; }
 bool animationRunning() const { return timer_.isActive(); }
 void constrainPosition();
 QImage posePreview(qreal headAngle,qreal armAngle);
public slots:
 void setCollapsed(bool collapsed);
signals:
 void collapsedChanged(bool collapsed);
protected:
 void paintEvent(QPaintEvent*) override;
 void mousePressEvent(QMouseEvent*) override;
 void mouseMoveEvent(QMouseEvent*) override;
 void mouseReleaseEvent(QMouseEvent*) override;
 void enterEvent(QEnterEvent*) override;
 void leaveEvent(QEvent*) override;
 void showEvent(QShowEvent*) override;
 void hideEvent(QHideEvent*) override;
 void resizeEvent(QResizeEvent*) override;
 bool eventFilter(QObject*,QEvent*) override;
private:
 void drawRig(QPainter& painter,qreal headAngle,qreal armAngle,bool blink=false);
 void updateMask();
 void savePosition();
 QRectF artRect() const;
 bool floating_,desktop_=false,collapsed_=false,enabled_=true,pageVisible_=true,positioned_=false,pressed_=false,dragged_=false;
 QPoint pressGlobal_,pressPosition_;
 bool hovered_=false;
 QVector<QPixmap> waveFrames_,spinFrames_,lookFrames_,clapFrames_; qint64 waveStarted_=0,clapStarted_=0;
 QPixmap lookUpLeft_,lookUpRight_;
 QPixmap feedGround_;
 bool cursorNear_=false;
 bool spinOnHover_=false;
 QPixmap head_,body_,leftArm_,rightArm_;
 QPointF look_;
 QTimer timer_; QElapsedTimer clock_; qint64 until_=0;
 QPixmap art_; QString name_; int level_=0;
 Action action_=Action::Idle; FocusState focus_=FocusState::Idle;
 QToolButton* toggle_=nullptr;
};
}
