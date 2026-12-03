#include "Components.h"
#include <QSvgRenderer>
namespace fg {
QString objectId(QString id){return id.replace('.','_');}
QFrame* createCard(const QString& id,QWidget* p){return new BaseCard(id,p);}
BaseCard::BaseCard(const QString& id,QWidget* p):QFrame(p){setObjectName(objectId(id));setProperty("role","card");}
MetricCard::MetricCard(const QString& id,const QString& title,const QString& asset,QWidget* p):BaseCard(id,p){
 setProperty("role","metric");setProperty("kind","h");setMinimumHeight(105);
 auto row=new QHBoxLayout(this);row->setContentsMargins(19,19,19,19);row->setSpacing(14);
 auto icon=new QLabel;icon->setPixmap(QIcon(asset).pixmap(49,49));row->addWidget(icon);
 auto copy=new QVBoxLayout;auto heading=new QLabel(title);heading->setProperty("role","muted");copy->addWidget(heading);
 value_=new QLabel;value_->setObjectName(objectId(id+".value"));value_->setProperty("role","metric");auto f=value_->font();f.setPixelSize(28);f.setBold(true);value_->setFont(f);copy->addWidget(value_);row->addLayout(copy,1);
}
void MetricCard::setValue(const QString& value){value_->setText(value);}
ElidedLabel::ElidedLabel(const QString& text,QWidget* parent):QLabel(text,parent){setToolTip(text);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);setMinimumWidth(0);}
void ElidedLabel::paintEvent(QPaintEvent*){QPainter p(this);p.setFont(font());p.setPen(palette().color(QPalette::WindowText));p.drawText(contentsRect(),Qt::AlignLeft|Qt::AlignVCenter,fontMetrics().elidedText(text(),Qt::ElideRight,contentsRect().width()));}
Toast::Toast(QWidget* parent):QLabel(parent){setObjectName("app_notice");setTextFormat(Qt::PlainText);setWordWrap(true);setMinimumHeight(40);timer_.setSingleShot(true);timer_.setInterval(3600);connect(&timer_,&QTimer::timeout,this,&QWidget::hide);hide();}
void Toast::showMessage(const QString& message,NoticeLevel level){setText(message);setProperty("role",level==NoticeLevel::Error?"toastError":"toast");style()->unpolish(this);style()->polish(this);show();timer_.start();}
QPushButton* createButton(const QString& id,const QString& text,ButtonRole role,QWidget* p){auto b=new QPushButton(text,p);b->setObjectName(objectId(id));const QStringList roles={"primary","outline","danger","soft","yellow","quiet","icon"};b->setProperty("role",roles[int(role)]);b->setMinimumHeight(40);b->setCursor(Qt::PointingHandCursor);return b;}
void setSmallButton(QPushButton& b){b.setProperty("size","small");b.setFixedHeight(30);}

QFrame* createFocusHistoryItem(const SessionHistoryRow& entry,const QString& prefix,QWidget* parent){
 const auto& session=entry.session;auto card=new QFrame(parent);const auto id=prefix+session.sessionId;card->setObjectName(id);card->setProperty("role","focusEntry");card->setFixedHeight(88);card->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
 card->setStyleSheet("QFrame[role=\"focusEntry\"] { background:#F5F8EF; border:1px solid #DEE8D6; border-radius:14px; } QLabel { background:transparent; border:none; }");
 auto box=new QVBoxLayout(card);box->setContentsMargins(14,10,14,10);box->setSpacing(6);auto top=new QHBoxLayout;top->setSpacing(8);
 auto title=new ElidedLabel(session.taskTitleSnapshot.isEmpty()?QStringLiteral("自由专注"):session.taskTitleSnapshot,card);title->setObjectName(id+"_title");auto font=title->font();font.setBold(true);font.setPixelSize(14);title->setFont(font);title->setMinimumWidth(0);top->addWidget(title,1);
 auto duration=new QLabel(QStringLiteral("%1 分钟").arg(session.elapsedSeconds/60),card);duration->setObjectName(id+"_duration");duration->setStyleSheet("color:#537E50;font-weight:700;font-size:14px;");top->addWidget(duration);box->addLayout(top);
 auto lower=new QHBoxLayout;lower->setSpacing(6);const auto end=session.endedAtUtc.value_or(session.startedAtUtc).toLocalTime();
 auto time=new ElidedLabel(end.toString("MM-dd")+"  "+session.startedAtUtc.toLocalTime().toString("HH:mm")+" – "+end.toString("HH:mm"),card);time->setObjectName(id+"_time");time->setStyleSheet("color:#8A9683;font-size:11px;");lower->addWidget(time,1);
 bool pending=session.status==SessionStatus::Completed&&session.rewardState==RewardState::Pending;
 auto status=new QLabel(pending?QStringLiteral("待结算"):session.status==SessionStatus::Abandoned?QStringLiteral("已中断"):entry.coins>0?QStringLiteral("已完成 · +%1 金币").arg(entry.coins):QStringLiteral("已完成"),card);status->setObjectName(id+"_status");status->setStyleSheet(pending?"background:#FFF1D0;color:#98722D;border-radius:8px;padding:3px 7px;font-size:11px;":"background:#E6F0DF;color:#56804D;border-radius:8px;padding:3px 7px;font-size:11px;");status->setFixedHeight(24);lower->addWidget(status);box->addLayout(lower);return card;
}
void TimerRing::setSnapshot(const FocusSnapshot& s){snapshot_=s;update();}
void TimerRing::paintEvent(QPaintEvent*) {
 QPainter painter(this);painter.setRenderHint(QPainter::Antialiasing);
 const bool completion=objectName()=="statistics_donut";
 const int diameter=qMax(1,qMin(width(),height())-24);
 const QRectF circle((width()-diameter)/2.,(height()-diameter)/2.,diameter,diameter);
 const int thickness=completion?17:19;
 painter.setPen(QPen(QColor("#E6EFDF"),thickness));painter.drawEllipse(circle);
 const double ratio=snapshot_.plannedSeconds?qBound(0.,double(snapshot_.remainingSeconds)/snapshot_.plannedSeconds,1.):0;
 painter.setPen(QPen(QColor("#5F9F64"),thickness,Qt::SolidLine,Qt::RoundCap));painter.drawArc(circle,90*16,-int(360*16*ratio));
 auto textFont=font();textFont.setPixelSize(completion?(property("noTasks").toBool()?16:26):54);textFont.setBold(true);painter.setFont(textFont);painter.setPen(QColor("#263E2B"));
 const auto text=completion?(property("noTasks").toBool()?QStringLiteral("暂无任务"):property("ratioText").toString()):QString("%1:%2").arg(snapshot_.remainingSeconds/60,2,10,QChar('0')).arg(snapshot_.remainingSeconds%60,2,10,QChar('0'));
 painter.drawText(circle,Qt::AlignCenter,text);
}

void WeekBarChart::setDays(const QVector<DailyFocus>& d){days_=d;update();}
void WeekBarChart::paintEvent(QPaintEvent*) {
 QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
 const QRectF plot(42,18,qMax(1,width()-54),qMax(1,height()-48));
 qint64 peak=3600;for(const auto& day:days_)peak=qMax(peak,day.seconds);
 auto f=font();f.setPixelSize(11);p.setFont(f);
 for(int i=0;i<3;++i){const qreal y=plot.bottom()-i*plot.height()/2;p.setPen(QColor("#EDF0E8"));p.drawLine(QPointF(plot.left(),y),QPointF(plot.right(),y));p.setPen(QColor("#778575"));p.drawText(QRectF(0,y-9,36,18),Qt::AlignRight|Qt::AlignVCenter,QString::number(peak*i/120));}
 const qreal step=plot.width()/7;
 for(int i=0;i<qMin(7,int(days_.size()));++i){const auto& day=days_[i];const qreal h=plot.height()*qMax(qint64(0),day.seconds)/peak;const qreal barWidth=qMin(36.,step*.45);QRectF bar(plot.left()+i*step+(step-barWidth)/2,plot.bottom()-qMax(2.,h),barWidth,qMax(2.,h));p.setPen(Qt::NoPen);p.setBrush(QColor(day.seconds==0?"#E5EBDD":day.date==QDate::currentDate()?"#F6DD8C":"#A9D886"));p.drawRoundedRect(bar,3,3);p.setPen(QColor("#778575"));p.drawText(QRectF(plot.left()+i*step,plot.bottom()+5,step,20),Qt::AlignCenter,day.date.toString("MM/dd"));}
}

StateView::StateView(QWidget* p):QWidget(p){auto l=new QVBoxLayout(this);art_=new QLabel;text_=new QLabel;text_->setTextFormat(Qt::PlainText);text_->setWordWrap(true);text_->setAlignment(Qt::AlignCenter);text_->setProperty("role","muted");art_->setAlignment(Qt::AlignCenter);l->addWidget(art_);l->addWidget(text_);}
void StateView::setState(const QString& a,const QString& m){art_->setPixmap(QIcon(a).pixmap(56,56));text_->setText(m);}
Sidebar::Sidebar(QWidget* p):QFrame(p){setProperty("role","sidebar");setFixedWidth(200);auto l=new QVBoxLayout(this);l->setContentsMargins(18,18,18,16);l->setSpacing(6);auto logo=new QLabel;logo->setPixmap(QIcon(":/fg/UI_ASSETS/app_logo.svg").pixmap(44,44));l->addWidget(logo);auto brand=new QLabel(QStringLiteral("拾光岛"));brand->setProperty("role","brand");l->addWidget(brand);auto sub=new QLabel("FOCUS GARDEN");sub->setProperty("role","logoText");l->addWidget(sub);l->addSpacing(18);QStringList titles={QStringLiteral("学习总览"),QStringLiteral("任务管理"),QStringLiteral("专注空间"),QStringLiteral("宠物小屋"),QStringLiteral("学习统计"),QStringLiteral("每日复盘"),QStringLiteral("本地音乐"),QStringLiteral("应用设置")};QStringList icons={"dashboard","tasks","focus","pet","statistics","review","music","settings"};QVector<int> pageIds={0,1,2,3,4,7,5,6};for(int i=0;i<8;++i){auto b=createButton("nav."+icons[i],titles[i],ButtonRole::Quiet);b->setProperty("role","nav");b->setProperty("pageId",pageIds[i]);b->setFixedHeight(44);b->setIcon(QIcon(":/fg/UI_ASSETS/icons/ic_"+(icons[i]=="review"?QString("edit"):icons[i])+".svg"));b->setIconSize(QSize(22,22));l->addWidget(b);buttons_<<b;connect(b,&QPushButton::clicked,this,[this,id=pageIds[i]]{emit pageRequested(PageId(id));});}l->addStretch();auto tip=new QLabel(QStringLiteral("收集每一刻专注\n让小小的坚持生长"));tip->setProperty("role","muted");l->addWidget(tip);}
void Sidebar::select(PageId id){for(int i=0;i<buttons_.size();++i){auto b=buttons_[i];b->setProperty("selected",b->property("pageId").toInt()==int(id));b->style()->unpolish(b);b->style()->polish(b);}}
void Sidebar::setCompact(bool compact){setFixedWidth(compact?188:218);for(auto b:buttons_)b->setFixedHeight(compact?40:44);}
TopHeader::TopHeader(QWidget* p):QFrame(p){setProperty("role","header");setFixedHeight(74);auto l=new QHBoxLayout(this);l->setContentsMargins(24,0,24,0);auto title=new QLabel(QStringLiteral("拾光岛  /  把时间留给热爱"));l->addWidget(title);l->addStretch();}
LayoutPage::LayoutPage(AppServices& s,const QString& key,QWidget* p):QWidget(p),services_(s),key_(key){auto l=new QVBoxLayout(this);l->setContentsMargins(22,20,22,24);QFile f(":/layouts/"+key+".json");if(f.open(QIODevice::ReadOnly))l->addWidget(build(QJsonDocument::fromJson(f.readAll()).object()));l->addStretch();}
QWidget* LayoutPage::component(const QString& id)const{return nodes_.value(id);}
QWidget* LayoutPage::build(const QJsonObject& n){QString k=n["kind"].toString(),id=n["id"].toString(),text=n["text"].toString(),role=n["role"].toString();QWidget* w=nullptr;
 if(k=="v"||k=="h"){
  auto frame=new QFrame;w=frame;auto l=k=="v"?static_cast<QBoxLayout*>(new QVBoxLayout(frame)):static_cast<QBoxLayout*>(new QHBoxLayout(frame));int pad=n["padding"].toInt(0);l->setContentsMargins(pad,pad,pad,pad);l->setSpacing(n["gap"].toInt(14));
  for(auto v:n["children"].toArray()){auto child=v.toObject();auto c=build(child);l->addWidget(c,child["stretch"].toInt(0));if(child["align"]=="center")l->setAlignment(c,Qt::AlignCenter);}
  QString dyn=n["dynamic"].toString();if(!dyn.isEmpty()){auto empty=new StateView;empty->setState(":/fg/UI_ASSETS/states/"+QString(dyn=="today"||dyn=="tasks"?"state_empty_tasks.svg":"state_empty_history.svg"),dyn=="today"?QStringLiteral("今天还没有截止任务"):dyn=="tasks"?QStringLiteral("还没有任务，点击新建任务开始吧"):dyn=="detail"?QStringLiteral("选择任务后在这里查看详情"):QStringLiteral("还没有专注记录"));l->addWidget(empty);}
 }else if(k=="label"){auto a=new QLabel(text);a->setTextFormat(Qt::PlainText);a->setWordWrap(true);w=a;if(text.startsWith('@'))bindings_[id]=text;auto f=a->font();if(role=="pageTitle"){f.setPixelSize(27);f.setBold(true);}else if(role=="metric"){f.setPixelSize(28);f.setBold(true);}else if(role=="bannerTitle"){f.setPixelSize(27);f.setBold(true);}else if(role=="cardTitle"||role=="petTitle"){f.setPixelSize(16);f.setBold(true);}a->setFont(f);if(role=="tag"||role=="tagYellow"){a->setSizePolicy(QSizePolicy::Maximum,QSizePolicy::Fixed);a->setFixedHeight(30);a->setAlignment(Qt::AlignCenter);}
 }else if(k=="button"){auto b=createButton(id,text,ButtonRole::Outline);w=b;QString action=n["action"].toString();connect(b,&QPushButton::clicked,this,[this,action]{emit actionRequested(action);});QString icon=n["icon"].toString();if(!icon.isEmpty()){QPixmap pix=QIcon(":/fg/UI_ASSETS/icons/ic_"+icon+".svg").pixmap(20,20);if(role=="primary"){QPainter painter(&pix);painter.setCompositionMode(QPainter::CompositionMode_SourceIn);painter.fillRect(pix.rect(),Qt::white);}b->setIcon(QIcon(pix));}
 }else if(k=="image"){auto a=new QLabel;auto path=":/fg/UI_ASSETS/"+n["src"].toString();a->setPixmap(QIcon(path).pixmap(n["w"].toInt(150),n["h"].toInt(150)));a->setAlignment(Qt::AlignCenter);w=a;
 }else if(k=="combo"){auto c=new QComboBox;for(auto item:n["items"].toArray())c->addItem(item.toString());c->setMinimumHeight(40);w=c;
 }else if(k=="line"){auto a=new QLineEdit;a->setPlaceholderText(n["placeholder"].toString());a->setMinimumHeight(40);w=a;
 }else if(k=="ring"){w=new TimerRing;}
 else if(k=="chart"){w=new WeekBarChart;}
 else if(k=="progress"){auto a=new QProgressBar;a->setTextVisible(false);a->setValue(0);w=a;}
 else if(k=="slider"){auto a=new QSlider(Qt::Horizontal);a->setMaximum(n["max"].toInt(100));a->setValue(n["value"].toInt());w=a;}
 else if(k=="check"){w=new QCheckBox(text);}
 else if(k=="list"){auto a=new QListWidget;a->addItem(QStringLiteral("还没有音乐，点击添加本地音乐开始"));w=a;}
 else if(k=="table"){auto a=new QTableWidget(0,5);a->setHorizontalHeaderLabels({QStringLiteral("日期"),QStringLiteral("任务"),QStringLiteral("有效时长"),QStringLiteral("状态"),QStringLiteral("金币")});a->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);w=a;}
 else w=new QWidget;
 w->setObjectName(objectId(id));nodes_[id]=w;w->setProperty("kind",k);if(!role.isEmpty())w->setProperty("role",role);
 if(k=="v"||k=="h"){w->setProperty("basePadding",n["padding"].toInt());w->setProperty("baseGap",n["gap"].toInt(14));w->setProperty("baseHeight",n["h"].toInt());w->setProperty("compactHeight",n["compactH"].toInt(n["h"].toInt()));}
 if(n.contains("w"))w->setFixedWidth(n["w"].toInt());if(n.contains("maxW"))w->setMaximumWidth(n["maxW"].toInt());
 if(n.contains("h")){if(k=="v"||k=="h")w->setMinimumHeight(n["compactH"].toInt(n["h"].toInt()));else w->setFixedHeight(n["h"].toInt());}
 if(n.contains("minH"))w->setMinimumHeight(n["minH"].toInt());if(n["hidden"].toBool())w->hide();return w;
}
void LayoutPage::showResult(const OperationResult& r){if(!r.ok)QMessageBox::information(this,QStringLiteral("拾光岛"),r.error.message);}
void LayoutPage::resizeEvent(QResizeEvent* event){QWidget::resizeEvent(event);const bool compact=width()<=1120;
 if(auto l=qobject_cast<QBoxLayout*>(layout()))l->setContentsMargins(compact?18:24,18,compact?18:24,24);
 for(auto w:nodes_){if(!w->property("basePadding").isValid())continue;auto l=qobject_cast<QBoxLayout*>(w->layout());if(!l)continue;int pad=w->property("basePadding").toInt();if(compact&&pad>=19)pad=pad==19?15:20;l->setContentsMargins(pad,pad,pad,pad);l->setSpacing(compact?qMin(12,w->property("baseGap").toInt()):w->property("baseGap").toInt());if(w->property("baseHeight").toInt()>0)w->setMinimumHeight(w->property(compact?"compactHeight":"baseHeight").toInt());}}
void LayoutPage::refreshView(){auto stat=services_.statistics();auto pet=services_.pet();
 QHash<QString,QString> values;
 if(stat.ok){auto s=stat.value;values={{"@today",QString::number(s.todaySeconds/60)+QStringLiteral(" 分钟")},{"@total",QString::number(s.totalSeconds/60)+QStringLiteral(" 分钟")},{"@taskRatio",QString("%1 / %2").arg(s.tasks.completed).arg(s.tasks.total)},{"@taskDone",QString::number(s.tasks.completed)},{"@taskCount",QString::number(s.tasks.total)},{"@completion",s.tasks.total?QString::number(s.tasks.completed*100/s.tasks.total)+"%":QStringLiteral("暂无任务")}};for(auto chart:findChildren<WeekBarChart*>())chart->setDays(s.last7Days);}
 if(pet.ok){auto p=pet.value;values["@coins"]=QString::number(p.coins)+QStringLiteral(" 金币");values["@remainingCoins"]=QStringLiteral("剩余金币：%1 金币").arg(p.coins);values["@petName"]=p.name;values["@petGrowthTitle"]=QStringLiteral("%1的成长").arg(p.name);values["@petCheer"]=QStringLiteral("%1：专心完成这一轮吧！").arg(p.name);values["@dashboardPetSubtitle"]=QStringLiteral("计划今天的小目标，让%1陪你一起进步。").arg(p.name);values["@level"]=QString("Lv.%1").arg(p.level);values["@exp"]=QString::number(p.cumulativeExp)+" EXP";values["@mood"]=QStringLiteral("心情 %1 / 100").arg(p.mood);values["@moodValue"]=QString::number(p.mood);values["@petStatus"]=QStringLiteral("Lv.%1  ·  心情 %2  ·  %3 EXP").arg(p.level).arg(p.mood).arg(p.cumulativeExp);values["@expText"]=p.level>=3?QStringLiteral("已满级"):QStringLiteral("累计经验 %1 / %2 EXP").arg(p.cumulativeExp).arg(p.level==1?50:150);}
 for(auto it=bindings_.cbegin();it!=bindings_.cend();++it)if(auto label=qobject_cast<QLabel*>(nodes_[it.key()]))label->setText(values.value(it.value(),QStringLiteral("读取失败")));
 for(auto ring:findChildren<TimerRing*>()){if(ring->objectName()=="statistics_donut"){FocusSnapshot s;s.plannedSeconds=100;s.remainingSeconds=stat.ok&&stat.value.tasks.total?int(stat.value.tasks.completed*100/stat.value.tasks.total):0;ring->setProperty("noTasks",stat.ok && stat.value.tasks.total==0);ring->setProperty("ratioText",QString::number(s.remainingSeconds)+"%");ring->setSnapshot(s);}else ring->setSnapshot(services_.focus());}
}
}
