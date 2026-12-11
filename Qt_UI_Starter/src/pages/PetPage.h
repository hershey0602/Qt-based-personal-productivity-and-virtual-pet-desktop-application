#pragma once
#include "ui/Components.h"
#include "ui/PetCompanion.h"
namespace fg { class PetPage : public LayoutPage {
 Q_OBJECT
public:
 explicit PetPage(fg::AppServices& services,QWidget* parent=nullptr);
public slots:
 void refresh();
protected:
 bool eventFilter(QObject* watched,QEvent* event)override;  // 槽位尺寸变化时重绘形象
private:
 void onRename();
 void onFeed();                                  // 一次点击 = 一次喂食意图
 void renderArt(int level);                      // Lv.1~Lv.3 真实 PNG，无 Lv.4
 void updateArtPixmap();                         // 按 pet.art 实际槽位等比缩放
 void renderProgress(const PetSnapshot& pet);    // 满级隐藏进度条
 void renderMood(const PetSnapshot& pet);        // 心情词 + 数值
 void renderFootnote(const QString& name);                          // 上一次喂食反馈 / 默认脚注
 PetCompanion* animated_=nullptr;
 QLabel* art_=nullptr;
 int artLevel_=1;
 QString feedback_;
 bool feeding_=false;
 int leveledTo_=0;
}; }
