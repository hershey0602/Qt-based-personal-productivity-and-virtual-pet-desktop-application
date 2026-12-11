#include "SettingsPage.h"
namespace fg {
SettingsPage::SettingsPage(AppServices& services,QWidget* parent):LayoutPage(services,"settings",parent){
auto save=[this]{Preferences p;p.defaultFocusMinutes=qobject_cast<QComboBox*>(component("settings.focusMinutes"))->currentIndex()?50:25;p.defaultRestMinutes=qobject_cast<QComboBox*>(component("settings.restMinutes"))->currentIndex()?10:5;p.completionSoundEnabled=qobject_cast<QCheckBox*>(component("settings.sound"))->isChecked();auto r=services_.savePreferences(p);if(!r.ok){renderPreferences(services_.preferences());showResult(r);}};
 connect(qobject_cast<QComboBox*>(component("settings.focusMinutes")),&QComboBox::currentIndexChanged,this,[save](int){save();});
 connect(qobject_cast<QComboBox*>(component("settings.restMinutes")),&QComboBox::currentIndexChanged,this,[save](int){save();});
 connect(qobject_cast<QCheckBox*>(component("settings.sound")),&QCheckBox::toggled,this,[save](bool){save();});
auto card=createCard("settings.companion",this);auto row=new QHBoxLayout(card);row->setContentsMargins(18,14,18,14);
 auto title=new QLabel(QStringLiteral("宠物陪伴"),card);title->setStyleSheet("font-weight:700;color:#356441;");row->addWidget(title);row->addSpacing(24);
 auto enabled=new QCheckBox(QStringLiteral("显示悬浮宠物"),card);enabled->setObjectName("companion_enabled");enabled->setChecked(QSettings().value("companion/enabled",true).toBool());row->addWidget(enabled);row->addStretch();
 connect(enabled,&QCheckBox::toggled,this,[this](bool value){QSettings().setValue("companion/enabled",value);emit companionToggled(value);});
 qobject_cast<QVBoxLayout*>(layout())->insertWidget(1,card);
refresh();
}
void SettingsPage::refresh(){
 refreshView();
 qobject_cast<QLabel*>(component("settings.dataHint"))->setText(QStringLiteral("任务、专注记录、金币和宠物数据仅保存在当前电脑。设置也保存在本机。"));
 renderPreferences(services_.preferences());
}
void SettingsPage::renderPreferences(fg::Preferences p){auto f=qobject_cast<QComboBox*>(component("settings.focusMinutes"));auto r=qobject_cast<QComboBox*>(component("settings.restMinutes"));auto s=qobject_cast<QCheckBox*>(component("settings.sound"));QSignalBlocker a(f),b(r),c(s);f->setCurrentIndex(p.defaultFocusMinutes==50);r->setCurrentIndex(p.defaultRestMinutes==10);s->setChecked(p.completionSoundEnabled);}
}
