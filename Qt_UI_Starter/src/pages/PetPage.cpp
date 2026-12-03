#include "PetPage.h"
#include "services/PetManager.h"
namespace fg {
namespace {
// 文案统一 QStringLiteral，避免源文件编码影响宽字符。
QString feedButtonText() { return QStringLiteral("喂食（-15 金币）"); }
QString feedBusyText() { return QStringLiteral("喂食中…"); }
QString duplicateFeedText() { return QStringLiteral("这次喂食已经记录过，没有重复扣金币。"); }
QString petArtPath(int level) { return QStringLiteral(":/fg/UI_ASSETS/pets/pet_buding_lv%1.png").arg(qBound(1, level, 3)); }
constexpr int kArtWidth = 280;   // 与 pet.art 的布局尺寸一致
constexpr int kArtHeight = 270;
}

PetPage::PetPage(AppServices& services,QWidget* parent):LayoutPage(services,"pet",parent){
// 页面只做展示与转发：金币/经验的真实写入在 PetManager + Repository 原子端口里。
connect(this,&LayoutPage::actionRequested,this,[this](QString a){
 if(a==QStringLiteral("pet.feed"))onFeed();
 else if(a==QStringLiteral("pet.rename"))onRename();
});
// pet.art 的尺寸由布局与窗口共同决定，比 JSON 里的名义 340x315 小，
// 按实际槽位等比缩放，完整显示形象。
art_=qobject_cast<QLabel*>(component(QStringLiteral("pet.art")));
if(art_)art_->installEventFilter(this);
component("pet.info")->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
for(const auto& id:{"pet.nameRow","pet.wallet","pet.statusRow","pet.actions"})component(id)->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
if(auto name=qobject_cast<QLabel*>(component("pet.name"))){name->setStyleSheet("font-size:26px;font-weight:700;color:#2F4D35;");name->setMinimumWidth(0);name->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);name->setWordWrap(true);}
component("pet.wallet")->setStyleSheet("QFrame#pet_wallet{background:#FFF5D9;border:1px solid #F0E4B7;border-radius:14px;}QLabel#pet_coins{font-size:20px;font-weight:700;color:#8A7335;}");

refresh();
}

bool PetPage::eventFilter(QObject* watched,QEvent* event){
 if(watched==art_&&(event->type()==QEvent::Resize||event->type()==QEvent::Show))updateArtPixmap();
 return LayoutPage::eventFilter(watched,event);
}

void PetPage::refresh(){
 refreshView();  // 公共绑定：@level/@coins/@exp/@mood/@expText
 const Result<PetSnapshot> snapshot=services_.pet();
 if(!snapshot.ok)return;  // 读库失败：保留上一帧，不显示假数据也不清零
 renderArt(snapshot.value.level);
 renderProgress(snapshot.value);
 renderMood(snapshot.value);
 renderFootnote(snapshot.value.name);
 if(auto name=qobject_cast<QLabel*>(component("pet.name")))name->setToolTip(snapshot.value.name);
 if(auto* button=qobject_cast<QPushButton*>(component("pet.feedButton"))){
  // PET-07：余额不足也允许点击，由业务给出提示，不在 UI 层提前禁用；
  // C05：满级同样可点，照常扣 15 币、加经验心情，只是不再升级。
  button->setEnabled(!feeding_);
  button->setText(feedButtonText());
 }
}

void PetPage::onRename(){
 const auto before=services_.pet();if(!before.ok){showResult({false,before.error});return;}
 QDialog dialog(this);dialog.setObjectName("pet_renameDialog");dialog.setWindowTitle(QStringLiteral("宠物重命名"));dialog.setProperty("role","dialog");dialog.setMinimumWidth(380);
 auto box=new QVBoxLayout(&dialog);box->setContentsMargins(24,24,24,24);box->setSpacing(14);auto title=new QLabel(QStringLiteral("给宠物起个名字"),&dialog);title->setProperty("role","dialogTitle");box->addWidget(title);
 auto input=new QLineEdit(before.value.name,&dialog);input->setObjectName("pet_renameInput");input->setMaxLength(20);input->setPlaceholderText(QStringLiteral("输入新名字"));input->setMinimumHeight(40);input->selectAll();box->addWidget(input);auto error=new QLabel(&dialog);error->setObjectName("pet_renameError");error->setProperty("role","error");error->setWordWrap(true);error->hide();box->addWidget(error);
 auto actions=new QHBoxLayout;actions->addStretch();auto cancel=createButton("pet.renameCancel",QStringLiteral("取消"),ButtonRole::Outline,&dialog);auto save=createButton("pet.renameSave",QStringLiteral("保存名字"),ButtonRole::Primary,&dialog);actions->addWidget(cancel);actions->addWidget(save);box->addLayout(actions);connect(cancel,&QPushButton::clicked,&dialog,&QDialog::reject);connect(save,&QPushButton::clicked,&dialog,[&]{auto result=services_.renamePet(input->text());if(!result.ok){error->setText(result.error.message);error->show();return;}refresh();dialog.accept();});input->setFocus();dialog.exec();
}

void PetPage::onFeed(){
 if(feeding_)return;  // UI 层防重复提交；下一次明确点击才是新的喂食意图
 feeding_=true;
 auto* button=qobject_cast<QPushButton*>(component("pet.feedButton"));
 if(button){button->setEnabled(false);button->setText(feedBusyText());}

 const Result<FeedReceipt> result=services_.feedPet();
 feeding_=false;
 if(button){button->setEnabled(true);button->setText(feedButtonText());}

 if(!result.ok){
  // 余额不足/事务失败：只提示，页面数值保持原样（AC-22）。
  feedback_.clear();leveledTo_=0;
  refresh();
  showResult(OperationResult{false,result.error});
  return;
 }

 const FeedReceipt& receipt=result.value;
 if(!receipt.newlyApplied){
  feedback_=duplicateFeedText();leveledTo_=0;
 }else{
  // PET-06：喂食反馈固定为 -15 金币 / +10 EXP / 心情 +15，升级时补充等级提示。
  QString text=QStringLiteral("-15 金币，+10 EXP，心情 +15");
  if(receipt.moodAdded<PetManager::kFeedMood)text+=QStringLiteral("（心情已达上限 100）");
  leveledTo_=receipt.levelAfter>receipt.levelBefore?receipt.levelAfter:0;
  feedback_=text;
 }
 refresh();
}

void PetPage::renderArt(int level){
 artLevel_=qBound(1,level,3);
 updateArtPixmap();
}

void PetPage::updateArtPixmap(){
 if(!art_)return;
 // 槽位尺寸：优先用实际内容区，未完成布局时退回 JSON 名义尺寸。
 QSize slot=art_->contentsRect().size();
 if(slot.width()<=1||slot.height()<=1)slot=QSize(kArtWidth,kArtHeight);
 const qreal ratio=art_->devicePixelRatioF()>0?art_->devicePixelRatioF():1.0;
 const QIcon icon(petArtPath(artLevel_));
 if(icon.isNull())return;  // 资源缺失时保留布局里已有的 Lv.1 图，不崩溃
 const QSize deviceSize(qRound(slot.width()*ratio),qRound(slot.height()*ratio));
 QPixmap pix=icon.pixmap(deviceSize);
 if(pix.isNull())return;
 // 等比缩放到槽位内再交给 QLabel，避免超出的部分被裁掉。
 pix=pix.scaled(deviceSize,Qt::KeepAspectRatio,Qt::SmoothTransformation);
 pix.setDevicePixelRatio(ratio);
 art_->setPixmap(pix);
}

void PetPage::renderProgress(const PetSnapshot& pet){
 if(auto label=qobject_cast<QLabel*>(component("pet.expText")))label->setText(pet.level>=3?QStringLiteral("累计经验 %1 EXP · 已满级").arg(pet.cumulativeExp):QStringLiteral("累计经验 %1 / %2 EXP").arg(pet.cumulativeExp).arg(PetManager::expThresholdForLevel(pet.level+1)));
 auto* bar=qobject_cast<QProgressBar*>(component("pet.progress"));
 if(!bar)return;
 const qint64 need=PetManager::expThresholdForLevel(pet.level+1);
 if(pet.level>=3||need<=0){
  // 满级：隐藏进度条，不显示 Lv.4 或 100% 之后还差多少（PET-02）。
  bar->setValue(100);
  bar->hide();
  return;
 }
 bar->show();
 bar->setRange(0,100);
 bar->setValue(int(qBound<qint64>(qint64(0),pet.cumulativeExp*100/need,qint64(100))));
}

void PetPage::renderMood(const PetSnapshot& pet){
 if(auto bar=qobject_cast<QProgressBar*>(component("pet.moodProgress")))bar->setValue(pet.mood);
 if(auto* label=qobject_cast<QLabel*>(component("pet.mood")))
  label->setText(QStringLiteral("心情：%1 · %2 / 100").arg(PetManager::moodWord(pet.mood)).arg(pet.mood));
}

void PetPage::renderFootnote(const QString& name){
 if(auto label=qobject_cast<QLabel*>(component("pet.feedFootnote"))){auto message=feedback_;if(leveledTo_>0)message+=QStringLiteral("，%1升到 Lv.%2").arg(name,QString::number(leveledTo_));label->setText(message);label->setVisible(!message.isEmpty());}
}
}
