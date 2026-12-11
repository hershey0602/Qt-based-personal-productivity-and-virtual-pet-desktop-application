#pragma once
#include <QtWidgets>
#include <functional>
#include "SpriteFrames.h"
#include "contracts/DomainTypes.h"

namespace fg {
class CelebrationPage : public QWidget {
public:
 explicit CelebrationPage(QWidget* parent=nullptr):QWidget(parent),
  background_(":/fg/UI_ASSETS/pets/celebration.png"),
  frames_(spriteFrames(":/fg/UI_ASSETS/pets/pet_clap.png")) {
  setObjectName("celebration_page");
  button_=new QPushButton(QStringLiteral("继续"),this);
  button_->setObjectName("celebration_continue");
  button_->setCursor(Qt::PointingHandCursor);
  button_->setStyleSheet("QPushButton{background:#659c53;color:white;border:2px solid #4d8146;border-radius:24px;font:700 22px 'Microsoft YaHei';} QPushButton:hover{background:#76ac61;}");
  connect(button_,&QPushButton::clicked,this,[this]{timer_.stop();if(onContinue)onContinue();});
  timer_.setInterval(180);connect(&timer_,&QTimer::timeout,this,[this]{frame_=(frame_+1)%8;update();});
 }
 void present(const CompletionResult& result) { result_=result;frame_=0;timer_.start();update(); }
 std::function<void()> onContinue;
protected:
 void resizeEvent(QResizeEvent* e) override {
  QWidget::resizeEvent(e);button_->setGeometry((width()-190)/2,height()-91,190,50);
 }
 void hideEvent(QHideEvent* e) override { timer_.stop();QWidget::hideEvent(e); }
 void paintEvent(QPaintEvent*) override {
  QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.setRenderHint(QPainter::SmoothPixmapTransform);
  if(!background_.isNull())p.drawPixmap(rect(),background_);
  else p.fillRect(rect(),QColor("#FFF4BE"));
  const int titleSize=qBound(30,height()/14,60);
  QFont title("Microsoft YaHei",titleSize,QFont::Bold);p.setFont(title);p.setPen(QColor("#31582D"));
  p.drawText(QRect(0,height()*3/100,width(),height()*11/100),Qt::AlignCenter,QStringLiteral("专注完成"));
  QFont subtitle("Microsoft YaHei",qBound(20,height()/30,31),QFont::Bold);p.setFont(subtitle);
  const QString reward=result_.rewardState==RewardState::Settled?QStringLiteral("获得 %1 金币").arg(result_.coins):QStringLiteral("金币结算待重试");
  p.drawText(QRect(0,height()*15/100,width(),height()*7/100),Qt::AlignCenter,reward);
  const int size=qMin(int(height()*.63),int(width()*.55));
  if(frames_.size()==8)p.drawPixmap(QRect((width()-size)/2,height()*23/100,size,size),frames_[frame_]);
 }
private:
 QPixmap background_; QVector<QPixmap> frames_; QPushButton* button_=nullptr;
 QTimer timer_;int frame_=0;CompletionResult result_{};
};
}
