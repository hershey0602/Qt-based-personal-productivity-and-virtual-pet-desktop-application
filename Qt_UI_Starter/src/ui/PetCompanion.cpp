#include "PetCompanion.h"
#include "SpriteFrames.h"
#include <QRandomGenerator>
#include <cmath>
namespace fg {
namespace {
QPixmap atlasPart(const QPixmap& atlas,const QRect& cell){
 const auto image=atlas.copy(cell).toImage().convertToFormat(QImage::Format_ARGB32);
 int left=image.width(),top=image.height(),right=-1,bottom=-1;
 for(int y=0;y<image.height();++y){const auto row=reinterpret_cast<const QRgb*>(image.constScanLine(y));for(int x=0;x<image.width();++x)if(qAlpha(row[x])>20){left=qMin(left,x);right=qMax(right,x);top=qMin(top,y);bottom=qMax(bottom,y);}}
 return right<0?QPixmap():QPixmap::fromImage(image.copy(QRect(QPoint(left,top),QPoint(right,bottom))));
}
}
void PetCompanion::drawRig(QPainter& p,qreal headAngle,qreal armAngle,bool blink){
 // Body remains anchored. Neck and shoulders are independent rotation pivots.
 p.drawPixmap(QRectF(61,143,78,60),body_,body_.rect());
 auto arm=[&](const QPixmap& image,QPointF shoulder,qreal angle){p.save();p.translate(shoulder);p.rotate(angle);p.drawPixmap(QRectF(-14,-6,28,45),image,image.rect());p.restore();};
 arm(leftArm_,QPointF(86,164),-12);
 p.save();p.translate(100,150+look_.y()*2.);p.rotate(headAngle);p.scale(1.,1.-look_.y()*.035);
 p.drawPixmap(QRectF(-56,-134,112,139),head_,head_.rect());
 if(blink){ // The generated head's eyes are centered at these local coordinates.
  p.setPen(Qt::NoPen);p.setBrush(QColor("#FBF6EA"));p.drawEllipse(QRectF(-29,-47,15,18));p.drawEllipse(QRectF(7,-47,15,18));
  p.setPen(QPen(QColor("#58682B"),2.6,Qt::SolidLine,Qt::RoundCap));p.drawLine(QPointF(-26,-37),QPointF(-17,-37));p.drawLine(QPointF(10,-37),QPointF(19,-37));
 }
 p.restore();arm(rightArm_,QPointF(114,164),armAngle);
}
QImage PetCompanion::posePreview(qreal headAngle,qreal armAngle){QImage image(QSize(200,232),QImage::Format_ARGB32_Premultiplied);image.fill(Qt::transparent);QPainter painter(&image);painter.setRenderHint(QPainter::Antialiasing);painter.setRenderHint(QPainter::SmoothPixmapTransform);drawRig(painter,headAngle,armAngle);return image;}

PetCompanion::PetCompanion(QWidget* parent,bool floating,bool desktop):QWidget(parent),floating_(floating),desktop_(desktop){
 if(desktop_){setWindowFlags(Qt::Tool|Qt::FramelessWindowHint|Qt::WindowStaysOnTopHint|Qt::WindowDoesNotAcceptFocus);setAttribute(Qt::WA_ShowWithoutActivating);setAttribute(Qt::WA_QuitOnClose,false);}
 setObjectName(desktop?"desktop_pet_companion":floating?"pet_companion":"pet_animated_art");
 setAttribute(Qt::WA_TranslucentBackground);setMouseTracking(true);setAutoFillBackground(false);
 setAccessibleName(QStringLiteral("互动宠物"));
 clapFrames_=spriteFrames(":/fg/UI_ASSETS/pets/pet_clap.png");
 if(!floating_)feedGround_.load(":/fg/UI_ASSETS/pets/pet_feed_ground.png");
 clock_.start(); timer_.setInterval(33);
 connect(&timer_,&QTimer::timeout,this,[this]{
  if(until_ && clock_.elapsed()>=until_){action_=hovered_?Action::Attention:Action::Idle;until_=0;}
  const auto delta=mapFromGlobal(QCursor::pos())-(floating_?QPoint(100,100):rect().center());
  const bool inRange=!floating_ || QPointF::dotProduct(QPointF(delta),QPointF(delta))<=340.*340.;
  cursorNear_=inRange;
  const QPointF target=inRange?QPointF(qBound(-1.,delta.x()/180.,1.),qBound(-1.,delta.y()/180.,1.)):QPointF();
  look_+=(target-look_)*.12;update();
 });
 if(floating_){
  const QPixmap atlas(":/fg/UI_ASSETS/pets/pet_companion_rig.png");const int half=atlas.width()/2,mid=atlas.height()/2;
  head_=atlasPart(atlas,QRect(0,0,half,mid));body_=atlasPart(atlas,QRect(half,0,half,mid));leftArm_=atlasPart(atlas,QRect(0,mid,half,mid));rightArm_=atlasPart(atlas,QRect(half,mid,half,mid));
  const QPixmap waveAtlas(":/fg/UI_ASSETS/pets/pet_wave.png");
  if(!waveAtlas.isNull()){const int w=waveAtlas.width()/4,h=waveAtlas.height()/2;for(int i=0;i<8;++i)waveFrames_.append(waveAtlas.copy((i%4)*w,(i/4)*h,w,h));}
  spinFrames_=spriteFrames(":/fg/UI_ASSETS/pets/pet_spin.png");
  lookFrames_=spriteFrames(":/fg/UI_ASSETS/pets/pet_look_whole.png",3,3);
  const QPixmap left(":/fg/UI_ASSETS/pets/pet_up_left.png"),right(":/fg/UI_ASSETS/pets/pet_up_right.png");
  if(!left.isNull())lookUpLeft_=atlasPart(left,left.rect());
  if(!right.isNull())lookUpRight_=atlasPart(right,right.rect());
  QSettings s;enabled_=s.value("companion/enabled",true).toBool();
  collapsed_=s.value("companion/collapsed",false).toBool();
  setFixedSize(collapsed_?QSize(46,46):QSize(200,232));
  toggle_=new QToolButton(this);toggle_->setObjectName("companion_collapse");toggle_->setText(QStringLiteral("−"));toggle_->setToolTip(QStringLiteral("收起宠物"));
  toggle_->setGeometry(172,2,27,27);toggle_->setStyleSheet("QToolButton{background:#EDF4E5;color:#416B46;border:1px solid #CFDEC2;border-radius:13px;font:18px 'Microsoft YaHei';padding:0;}");
  connect(toggle_,&QToolButton::clicked,this,[this]{setCollapsed(true);});toggle_->setVisible(!collapsed_);
  if(parent)parent->installEventFilter(this);setCursor(Qt::OpenHandCursor);
 }
 PetSnapshot p;setPet(p);
}
int PetCompanion::waveFrame() const {
 if(!hovered_ || action_!=Action::Attention || waveFrames_.size()!=8)return 0;
 static const int durations[]={430,190,190,260,200,200,190,430};
 qint64 elapsed=(clock_.elapsed()-waveStarted_)%2090;
 for(int i=0;i<8;++i){if(elapsed<durations[i])return i;elapsed-=durations[i];}return 0;
}
int PetCompanion::lookDirection() const {
 const int x=look_.x()<-.28?-1:look_.x()>.28?1:0;
 const int y=look_.y()<-.28?-1:look_.y()>.28?1:0;
 return (y+1)*3+(x+1);
}
int PetCompanion::clapFrame() const {return action_==Action::Feeding&&clapFrames_.size()==8?int((clock_.elapsed()-clapStarted_)/180%8):0;}
QRectF PetCompanion::artRect() const {return floating_?QRectF(9,24,158,148):QRectF(12,12,width()-24,height()-30);}
void PetCompanion::setPet(const PetSnapshot& pet){
 name_=pet.name;
 const int next=qBound(1,pet.level,3);
 if(next!=level_){level_=next;art_.load(QStringLiteral(":/fg/UI_ASSETS/pets/pet_buding_lv%1.png").arg(level_));updateMask();}
 setToolTip(name_);setAccessibleName(name_);update();
}
void PetCompanion::setFocusState(FocusState state){focus_=state;update();}
void PetCompanion::react(Action a){action_=a;if(a==Action::Feeding)clapStarted_=clock_.elapsed();until_=(a==Action::Idle||a==Action::Attention)?0:clock_.elapsed()+(a==Action::Celebrate?3200:a==Action::Feeding?2400:1500);update();}
void PetCompanion::setCompanionEnabled(bool value){enabled_=value;if(floating_){QSettings().setValue("companion/enabled",value);setVisible(enabled_&&pageVisible_);}}
void PetCompanion::setPageVisible(bool value){pageVisible_=value;setVisible(enabled_&&value);if(isVisible())raise();}
void PetCompanion::setCollapsed(bool value){
 if(!floating_||collapsed_==value)return;
 collapsed_=value;setFixedSize(value?QSize(46,46):QSize(200,232));toggle_->setVisible(!value);
 QSettings().setValue("companion/collapsed",value);constrainPosition();savePosition();updateMask();
 emit collapsedChanged(value);
 if(value)timer_.stop();else if(isVisible())timer_.start();update();
}
void PetCompanion::constrainPosition(){
 if(!floating_)return;
 if(desktop_){
  QScreen* screen=QGuiApplication::screenAt(positioned_?frameGeometry().center():QCursor::pos());if(!screen)screen=QGuiApplication::primaryScreen();if(!screen)return;
  const QRect area=screen->availableGeometry();
  if(!positioned_){const QPoint saved=QSettings().value("companion/desktopPosition",QPoint(area.right()-width()-24,area.bottom()-height()-24)).toPoint();move(saved);positioned_=true;}
  move(qBound(area.left(),x(),qMax(area.left(),area.right()-width()+1)),qBound(area.top(),y(),qMax(area.top(),area.bottom()-height()+1)));return;
 }
 if(!parentWidget())return;
 if(!positioned_){QSettings s;const QPointF r=s.value("companion/position",QPointF(.96,.90)).toPointF();move(qRound(r.x()*qMax(0,parentWidget()->width()-width())),qRound(r.y()*qMax(0,parentWidget()->height()-height())));positioned_=true;}
 const auto bounds=parentWidget()->size()-size();move(qBound(0,x(),qMax(0,bounds.width())),qBound(90,y(),qMax(90,bounds.height())));
}
void PetCompanion::savePosition(){if(!floating_)return;if(desktop_){QSettings().setValue("companion/desktopPosition",pos());return;}if(!parentWidget())return;const QSize available=parentWidget()->size()-size();QSettings().setValue("companion/position",QPointF(double(x())/qMax(1,available.width()),double(y())/qMax(1,available.height())));}
void PetCompanion::updateMask(){
 if(!floating_)return;
 if(collapsed_){setMask(QRegion(rect(),QRegion::Ellipse));return;}
 if(waveFrames_.size()==8){
  QRegion mask;const QRect target(3,8,194,194);
  for(const auto& frame:waveFrames_){auto scaled=frame.scaled(target.size(),Qt::IgnoreAspectRatio,Qt::SmoothTransformation);QRegion silhouette(scaled.mask());for(int dx:{-14,-7,0,7,14})for(int dy:{-6,0,6})mask|=silhouette.translated(target.topLeft()+QPoint(dx,dy));}
  for(const auto& frame:spinFrames_){auto scaled=frame.scaled(target.size(),Qt::IgnoreAspectRatio,Qt::SmoothTransformation);QRegion silhouette(scaled.mask());for(int dx:{-3,0,3})for(int dy:{-3,0,3})mask|=silhouette.translated(target.topLeft()+QPoint(dx,dy));}
  for(const auto& frame:lookFrames_){QRegion silhouette(frame.scaled(target.size(),Qt::IgnoreAspectRatio,Qt::SmoothTransformation).mask());for(int dx:{-3,0,3})for(int dy:{-3,0,3})mask|=silhouette.translated(target.topLeft()+QPoint(dx,dy));}
  for(const auto& frame:clapFrames_){QRegion silhouette(frame.scaled(target.size(),Qt::IgnoreAspectRatio,Qt::SmoothTransformation).mask());for(int dx:{-3,0,3})for(int dy:{-3,0,3})mask|=silhouette.translated(target.topLeft()+QPoint(dx,dy));}
  for(int i=0;i<2;++i){const auto& frame=i==0?lookUpLeft_:lookUpRight_;if(frame.isNull())continue;QSize size=frame.size();size.scale(QSize(130,180),Qt::KeepAspectRatio);const QPoint pos(100-size.width()/2+(i==0?9:-7),185-size.height());QRegion silhouette(frame.scaled(size,Qt::KeepAspectRatio,Qt::SmoothTransformation).mask());for(int dx:{-3,0,3})for(int dy:{-3,0,3})mask|=silhouette.translated(pos+QPoint(dx,dy));}
  mask|=QRegion(QRect(172,2,27,27),QRegion::Ellipse);mask|=QRegion(QRect(18,207,164,24));setMask(mask);
 }

}
void PetCompanion::paintEvent(QPaintEvent*){
 QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.setRenderHint(QPainter::SmoothPixmapTransform);
 if(collapsed_){p.setPen(QPen(QColor("#BDD2AB"),1));p.setBrush(QColor("#EDF4E5"));p.drawEllipse(rect().adjusted(1,1,-1,-1));p.drawPixmap(QRect(2,2,42,42),waveFrames_.isEmpty()?art_:waveFrames_.first());return;}
 const qreal t=clock_.elapsed()/1000.;const bool quiet=focus_==FocusState::Running||focus_==FocusState::Paused;
 const qreal wave=std::sin(t*(quiet?1.6:2.4));
 qreal hop=(quiet?1.:3.)*wave,angle=look_.x()*(action_==Action::Attention?5.:2.);
 if(action_==Action::Happy||action_==Action::Celebrate)hop-=std::abs(std::sin(t*7))*10;
 if(action_==Action::Feeding)angle+=std::sin(t*12)*3;
 const QRectF r=artRect();const QPointF c=r.center();
 if(action_==Action::Feeding&&clapFrames_.size()==8){
  const auto& frame=clapFrames_[clapFrame()];
  if(floating_)p.drawPixmap(QRectF(3,8,194,194),frame,frame.rect());
  else{QSizeF size=frame.size();size.scale(r.size(),Qt::KeepAspectRatio);const QRectF target(c.x()-size.width()/2,c.y()-size.height()/2,size.width(),size.height());if(!feedGround_.isNull())p.drawPixmap(target,feedGround_,feedGround_.rect());p.drawPixmap(target,frame,frame.rect());}
 }else if(floating_&&waveFrames_.size()==8){
  const bool spinning=hovered_ && action_==Action::Attention && spinOnHover_ && spinFrames_.size()==8;
  const int frame=spinning?int((clock_.elapsed()-waveStarted_)/180%8):waveFrame();
  const auto& pixmap=spinning?spinFrames_[frame]:waveFrames_[frame];
  if(!hovered_ && cursorNear_ && lookFrames_.size()==9){
   // Whole-body views keep the head and torso naturally joined.
   const int direction=lookDirection();
   if((direction==0&&!lookUpLeft_.isNull())||(direction==2&&!lookUpRight_.isNull())){
    const auto& pose=direction==0?lookUpLeft_:lookUpRight_;
    QSizeF size=pose.size();size.scale(QSizeF(130,180),Qt::KeepAspectRatio);
    p.drawPixmap(QRectF(100-size.width()/2+(direction==0?9:-7),185-size.height(),size.width(),size.height()),pose,pose.rect());
   }else p.drawPixmap(QRectF(3,8,194,194),lookFrames_[direction],lookFrames_[direction].rect());
  }else p.drawPixmap(QRectF(3,8,194,194),pixmap,pixmap.rect());
 }else{
 p.save();p.translate(c.x()+look_.x()*2,c.y()+hop);p.rotate(angle);p.scale(1.-wave*.006,1.+wave*.009);
 QSizeF sz=art_.size();sz.scale(r.size(),Qt::KeepAspectRatio);p.drawPixmap(QRectF(-sz.width()/2,-sz.height()/2,sz.width(),sz.height()),art_,art_.rect());p.restore();
 }

 if(action_==Action::Happy||action_==Action::Celebrate||(action_==Action::Feeding&&clapFrames_.size()!=8)){
  const int count=action_==Action::Celebrate?7:3;
  for(int i=0;i<count;++i){const qreal phase=std::fmod(t*.65+i*.21,1.);p.setOpacity(1.-phase);const QPointF pt(c.x()+std::sin(i*2.4)*r.width()*.30,c.y()-phase*r.height()*.65);
   p.setPen(Qt::NoPen);p.setBrush(QColor(action_==Action::Feeding?"#E8AE61":"#E5A594"));
   if(action_==Action::Feeding){p.save();p.translate(pt);p.rotate(-25+std::sin(t*8)*12);p.drawRoundedRect(QRectF(-4,-10,8,19),3,3);p.setPen(QPen(QColor("#6E9C60"),2));p.drawLine(QPointF(0,-10),QPointF(5,-15));p.restore();}
   else{QPainterPath heart;heart.moveTo(pt+QPointF(0,5));heart.cubicTo(pt+QPointF(-16,-5),pt+QPointF(-5,-16),pt);heart.cubicTo(pt+QPointF(5,-16),pt+QPointF(16,-5),pt+QPointF(0,5));p.drawPath(heart);}
  }p.setOpacity(1.);
 }
 if(floating_){p.setPen(QPen(QColor("#D5E3C9"),1));p.setBrush(QColor("#F7FAF0"));p.drawRoundedRect(QRectF(18,207,164,24),11,11);p.setPen(QColor("#416B46"));QFont font("Microsoft YaHei",10);font.setBold(true);p.setFont(font);p.drawText(QRect(24,208,152,22),Qt::AlignCenter,QStringLiteral("加油喔！"));}
}
void PetCompanion::mousePressEvent(QMouseEvent* e){if(e->button()!=Qt::LeftButton){e->ignore();return;}pressed_=true;dragged_=false;pressGlobal_=e->globalPosition().toPoint();pressPosition_=pos();if(floating_)setCursor(Qt::ClosedHandCursor);e->accept();}
void PetCompanion::mouseMoveEvent(QMouseEvent* e){if(pressed_&&floating_){const QPoint d=e->globalPosition().toPoint()-pressGlobal_;if(d.manhattanLength()>QApplication::startDragDistance())dragged_=true;if(dragged_){move(pressPosition_+d);constrainPosition();}}e->accept();}
void PetCompanion::mouseReleaseEvent(QMouseEvent* e){if(e->button()!=Qt::LeftButton||!pressed_)return;pressed_=false;if(floating_)setCursor(Qt::OpenHandCursor);if(dragged_)savePosition();else if(collapsed_)setCollapsed(false);else react(Action::Happy);}
void PetCompanion::enterEvent(QEnterEvent* e){hovered_=true;waveStarted_=clock_.elapsed();spinOnHover_=QRandomGenerator::global()->bounded(2)==1;if(action_==Action::Idle)react(Action::Attention);QWidget::enterEvent(e);}
void PetCompanion::leaveEvent(QEvent* e){hovered_=false;if(action_==Action::Attention)react(Action::Idle);QWidget::leaveEvent(e);}
void PetCompanion::showEvent(QShowEvent* e){QWidget::showEvent(e);if(!collapsed_)timer_.start();constrainPosition();updateMask();}
void PetCompanion::hideEvent(QHideEvent* e){timer_.stop();pressed_=false;QWidget::hideEvent(e);}
void PetCompanion::resizeEvent(QResizeEvent* e){QWidget::resizeEvent(e);updateMask();}
bool PetCompanion::eventFilter(QObject* o,QEvent* e){if(o==parentWidget()&&e->type()==QEvent::Resize){constrainPosition();raise();}return QWidget::eventFilter(o,e);}
}

