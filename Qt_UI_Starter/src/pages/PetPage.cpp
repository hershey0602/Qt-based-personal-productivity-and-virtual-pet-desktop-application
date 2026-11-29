#include "PetPage.h"
#include "services/PetManager.h"
namespace fg {
namespace {
// 文案统一 QStringLiteral，避免源文件编码影响宽字符。
QString feedButtonText() { return QStringLiteral("喂食（-15 金币）"); }
QString feedBusyText() { return QStringLiteral("喂食中…"); }
QString maxLevelButtonText() { return QStringLiteral("已满级"); }
QString feedFootnoteText() { return QStringLiteral("专注获得金币，喂食帮助布丁成长。"); }
QString maxLevelFootnoteText() { return QStringLiteral("布丁已满级，不需要再喂食了。"); }
QString duplicateFeedText() { return QStringLiteral("这次喂食已经记录过，没有重复扣金币。"); }
QString petArtPath(int level) { return QStringLiteral(":/fg/UI_ASSETS/pets/pet_buding_lv%1.png").arg(qBound(1, level, 3)); }
constexpr int kArtWidth = 340;   // 与 layouts/pet.json 的 pet.art 尺寸一致
constexpr int kArtHeight = 315;
}

PetPage::PetPage(AppServices& services,QWidget* parent):LayoutPage(services,"pet",parent){
// 页面只做展示与转发：金币/经验的真实写入在 PetManager + Repository 原子端口里。
connect(this,&LayoutPage::actionRequested,this,[this](QString a){
 if(a==QStringLiteral("pet.feed"))onFeed();
});
// pet.art 的尺寸由布局与窗口共同决定，比 JSON 里的名义 340x315 小，
// 直接贴名义尺寸的图会被卡片边缘裁掉耳朵和花草，因此按实际槽位等比缩放。
art_=qobject_cast<QLabel*>(component(QStringLiteral("pet.art")));
if(art_)art_->installEventFilter(this);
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
 maxLevel_=snapshot.value.level>=PetManager::kMaxLevel;
 renderArt(snapshot.value.level);
 renderProgress(snapshot.value);
 renderMood(snapshot.value);
 renderFootnote();
 if(auto* button=qobject_cast<QPushButton*>(component("pet.feedButton"))){
  // PET-07：未满级时空余额也可点，由业务提示，不禁用按钮；
  // 满级则直接置灰并改文案，不让用户点了才被拒（本版无 Lv.4，喂食已无收益）。
  button->setEnabled(!maxLevel_);
  button->setText(maxLevel_?maxLevelButtonText():feedButtonText());
 }
}

void PetPage::onFeed(){
 if(feeding_||maxLevel_)return;  // UI 层防重复提交；满级不发起写请求，避免误扣币
 feeding_=true;
 auto* button=qobject_cast<QPushButton*>(component("pet.feedButton"));
 if(button){button->setEnabled(false);button->setText(feedBusyText());}

 const Result<FeedReceipt> result=services_.feedPet();
 feeding_=false;
 if(button){button->setEnabled(true);button->setText(feedButtonText());}

 if(!result.ok){
  // 余额不足/事务失败：只提示，页面数值保持原样（AC-22）。
  feedback_.clear();
  refresh();
  showResult(OperationResult{false,result.error});
  return;
 }

 const FeedReceipt& receipt=result.value;
 if(!receipt.newlyApplied){
  feedback_=duplicateFeedText();
 }else{
  // PET-06：喂食反馈固定为 -15 金币 / +10 EXP / 心情 +15，升级时补充等级提示。
  QString text=QStringLiteral("-15 金币，+10 EXP，心情 +15");
  if(receipt.moodAdded<PetManager::kFeedMood)text+=QStringLiteral("（心情已达上限 100）");
  if(receipt.levelAfter>receipt.levelBefore)text+=QStringLiteral("，布丁升到 Lv.%1").arg(receipt.levelAfter);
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
 if(auto* label=qobject_cast<QLabel*>(component("pet.mood")))
  label->setText(QStringLiteral("心情：%1 · %2 / 100").arg(PetManager::moodWord(pet.mood)).arg(pet.mood));
}

void PetPage::renderFootnote(){
 if(auto* label=qobject_cast<QLabel*>(component("pet.feedFootnote")))
  label->setText(feedback_.isEmpty()?(maxLevel_?maxLevelFootnoteText():feedFootnoteText()):feedback_);
}
}
