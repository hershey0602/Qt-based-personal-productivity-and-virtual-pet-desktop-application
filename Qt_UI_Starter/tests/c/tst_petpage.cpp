#include <QtTest>
#include <memory>
#include "pages/PetPage.h"
#include "services/PetManager.h"
#include "services/RewardService.h"
#include "services/CompletionCoordinator.h"
#include "services/AppServices.h"
#include "mocks/MockPorts.h"
#include "support/FakeRepository.h"
using namespace fg;

// C05/C06 页面级测试：objectName 与 pet.json 一致、数值同源、Lv1~3 素材、满级隐藏进度、喂食反馈。
class TestPetPage : public QObject {
 Q_OBJECT
private slots:
 void initTestCase();
 void defaults_showLv1ZeroCoins();
 void labels_followRepositoryValues();
 void feed_updatesLabelsAndFootnote();
 void feed_insufficientKeepsEverything();
 void levelUp_switchesArtAndKeepsProgress();
 void maxLevel_hidesProgressAndKeepsFeeding();
private:
 struct Harness {
  FakeRepository repo;
  MockTaskManager tasks{nullptr};
  MockStatisticsService statistics{nullptr};
  MockSettingsService settings{nullptr};
  MockFocusEngine focus{nullptr};
  MockMusicController music{nullptr};
  PetManager pet{repo};
  RewardService rewards{repo};
  CompletionCoordinator completion{focus,rewards,repo};
  AppServices services{tasks,statistics,focus,pet,settings,music,completion,ModelMode::Demo,nullptr};
  std::unique_ptr<PetPage> page;
  Harness(){ page=std::make_unique<PetPage>(services);}
 };
 static void fund(FakeRepository& repo,int plannedSeconds=1500);
 static QString labelText(PetPage& page,const QString& id);
 static QImage artImage(PetPage& page);
};

void TestPetPage::initTestCase()
{
 fg::registerMetaTypes();
 // 资源必须真实存在：页面按等级切换这三张 PNG。
 for(const QString& name:{QStringLiteral("lv1"),QStringLiteral("lv2"),QStringLiteral("lv3")}){
  const QImage image(QStringLiteral(":/fg/UI_ASSETS/pets/pet_buding_%1.png").arg(name));
  QVERIFY2(!image.isNull(),qPrintable(name));
 }
}

void TestPetPage::fund(FakeRepository& repo,int plannedSeconds)
{
 RewardService reward(repo);
 const auto result=reward.settleCompletedSession(repo.addSession(plannedSeconds));
 Q_ASSERT(result.ok);
 Q_UNUSED(result);
}

QString TestPetPage::labelText(PetPage& page,const QString& id)
{
 auto* label=qobject_cast<QLabel*>(page.component(id));
 return label?label->text():QStringLiteral("<missing>");
}

QImage TestPetPage::artImage(PetPage& page)
{
 auto* art=qobject_cast<QLabel*>(page.component("pet.art"));
 auto animated=page.findChild<PetCompanion*>("pet_animated_art");
 return animated?animated->grab().toImage():(art?art->pixmap().toImage():QImage());
}

void TestPetPage::defaults_showLv1ZeroCoins()
{
 Harness h;
 QCOMPARE(labelText(*h.page,"pet.levelTag"),QStringLiteral("Lv.1"));
 QCOMPARE(labelText(*h.page,"pet.coins"),QStringLiteral("剩余金币：0 金币"));
 QCOMPARE(labelText(*h.page,"pet.levelTag"),QStringLiteral("Lv.1"));
 QVERIFY(labelText(*h.page,"pet.expText").contains(QStringLiteral("累计经验 0 ")));
 QVERIFY(labelText(*h.page,"pet.mood").contains(QStringLiteral("70 / 100")));
 QCOMPARE(labelText(*h.page,"pet.mood"),QStringLiteral("心情：普通 · 70 / 100"));
 QCOMPARE(labelText(*h.page,"pet.expText"),QStringLiteral("累计经验 0 EXP"));
 QCOMPARE(labelText(*h.page,"pet.feedFootnote"),QString());

 auto* bar=qobject_cast<QProgressBar*>(h.page->component("pet.progress"));
 QVERIFY(bar);
 QVERIFY(!bar->isHidden());
 QCOMPARE(bar->value(),0);
 // 空余额时按钮仍可点击（PET-07），点击后才提示不足
 auto* button=qobject_cast<QPushButton*>(h.page->component("pet.feedButton"));
 QVERIFY(button);
 QVERIFY(button->isEnabled());
 QCOMPARE(button->text(),QStringLiteral("喂食（-15 金币）"));
}

void TestPetPage::labels_followRepositoryValues()
{
 Harness h;
 fund(h.repo);
 fund(h.repo,900);
 h.repo.seedPet(60,88);
 h.page->refresh();

 QCOMPARE(labelText(*h.page,"pet.coins"),QStringLiteral("剩余金币：32 金币"));
 QCOMPARE(labelText(*h.page,"pet.levelTag"),QStringLiteral("Lv.2"));
 QCOMPARE(h.page->findChild<PetCompanion*>("pet_animated_art")->petLevel(),2);
 QVERIFY(labelText(*h.page,"pet.expText").contains(QStringLiteral("累计经验 60 ")));
 QVERIFY(labelText(*h.page,"pet.mood").contains(QStringLiteral("88 / 100")));
 QCOMPARE(labelText(*h.page,"pet.mood"),QStringLiteral("心情：开心 · 88 / 100"));
 QCOMPARE(labelText(*h.page,"pet.expText"),QStringLiteral("累计经验 60 EXP"));

 auto* bar=qobject_cast<QProgressBar*>(h.page->component("pet.progress"));
 QVERIFY(bar);
 QCOMPARE(bar->value(),10);  // Lv.2: (60 - 50) / (150 - 50)
}

void TestPetPage::feed_updatesLabelsAndFootnote()
{
 Harness h;
 fund(h.repo);  // 20 币
 h.page->refresh();
 h.page->show();
 QVERIFY(QTest::qWaitForWindowExposed(h.page.get()));

 auto* button=qobject_cast<QPushButton*>(h.page->component("pet.feedButton"));
 QVERIFY(button);
 QTest::mouseClick(button,Qt::LeftButton);

 QCOMPARE(labelText(*h.page,"pet.coins"),QStringLiteral("剩余金币：5 金币"));
 QVERIFY(labelText(*h.page,"pet.expText").contains(QStringLiteral("累计经验 10 ")));
 QCOMPARE(labelText(*h.page,"pet.mood"),QStringLiteral("心情：开心 · 85 / 100"));
 QCOMPARE(labelText(*h.page,"pet.expText"),QStringLiteral("累计经验 10 EXP"));
 QCOMPARE(labelText(*h.page,"pet.feedFootnote"),QStringLiteral("-15 金币，+10 EXP，心情 +15"));
 QCOMPARE(h.repo.ledgerCoins(),Coins(5));
}

void TestPetPage::feed_insufficientKeepsEverything()
{
 Harness h;
 h.page->show();
 QVERIFY(QTest::qWaitForWindowExposed(h.page.get()));

 auto* button=qobject_cast<QPushButton*>(h.page->component("pet.feedButton"));
 QVERIFY(button);
 QVERIFY(button->isEnabled());

 // 直接走服务，避免 UI 的提示框在自动化里阻塞；页面数值必须完全不变（AC-22）。
 const auto result=h.services.feedPet();
 QVERIFY(!result.ok);
 QCOMPARE(int(result.error.code),int(AppErrorCode::InsufficientCoins));
 QCOMPARE(result.error.message,QStringLiteral("金币不足，完成专注后再来"));

 h.page->refresh();
 QCOMPARE(labelText(*h.page,"pet.coins"),QStringLiteral("剩余金币：0 金币"));
 QVERIFY(labelText(*h.page,"pet.expText").contains(QStringLiteral("累计经验 0 ")));
 QCOMPARE(labelText(*h.page,"pet.feedFootnote"),QString());
 QCOMPARE(h.repo.ledgerRows(),0);
}

void TestPetPage::levelUp_switchesArtAndKeepsProgress()
{
 Harness h;
 fund(h.repo);
 h.repo.seedPet(40,70);
 h.page->refresh();
 const QImage artBefore=artImage(*h.page);
 QVERIFY(!artBefore.isNull());

 h.page->show();
 QVERIFY(QTest::qWaitForWindowExposed(h.page.get()));
 auto* button=qobject_cast<QPushButton*>(h.page->component("pet.feedButton"));
 QVERIFY(button);
 QTest::mouseClick(button,Qt::LeftButton);

 QCOMPARE(labelText(*h.page,"pet.levelTag"),QStringLiteral("Lv.2"));
 QCOMPARE(h.page->findChild<PetCompanion*>("pet_animated_art")->petLevel(),2);
 QVERIFY(labelText(*h.page,"pet.feedFootnote").contains(QStringLiteral("布丁升到 Lv.2")));
 QCOMPARE(labelText(*h.page,"pet.expText"),QStringLiteral("累计经验 50 EXP"));  // 经验累计，不重置
 auto* bar=qobject_cast<QProgressBar*>(h.page->component("pet.progress"));
 QVERIFY(bar);
 QCOMPARE(bar->value(),0);  // 刚升到 Lv.2，本级经验从 0 / 100 开始

 const QImage artAfter=artImage(*h.page);
 QVERIFY(!artAfter.isNull());
 QVERIFY(artAfter!=artBefore);  // 换成了 Lv.2 素材
}

void TestPetPage::maxLevel_hidesProgressAndKeepsFeeding()
{
 Harness h;
 fund(h.repo);
 h.repo.seedPet(150,70);
 h.page->refresh();

 QCOMPARE(labelText(*h.page,"pet.levelTag"),QStringLiteral("Lv.3"));
 QVERIFY(labelText(*h.page,"pet.expText").contains(QStringLiteral("已满级")));
 auto* bar=qobject_cast<QProgressBar*>(h.page->component("pet.progress"));
 QVERIFY(bar);
 QVERIFY(bar->isHidden());  // 满级隐藏进度条

 for(auto* label:h.page->findChildren<QLabel*>())
  QVERIFY2(!label->text().contains(QStringLiteral("Lv.4")),qPrintable(label->text()));

 // C05：满级仍可喂食——按钮不禁用、文案仍是正常扣费、脚注不写“不用再喂”
 h.page->show();
 QVERIFY(QTest::qWaitForWindowExposed(h.page.get()));
 auto* button=qobject_cast<QPushButton*>(h.page->component("pet.feedButton"));
 QVERIFY(button);
 QVERIFY2(button->isEnabled(),"Lv.3 must still be able to feed");
 QCOMPARE(button->text(),QStringLiteral("喂食（-15 金币）"));
 QCOMPARE(labelText(*h.page,"pet.feedFootnote"),QString());

 QTest::mouseClick(button,Qt::LeftButton);
 // 20 币 - 15 = 5；150 + 10 = 160 EXP；心情 70 + 15 = 85；等级仍 Lv.3
 QCOMPARE(labelText(*h.page,"pet.coins"),QStringLiteral("剩余金币：5 金币"));
 QVERIFY(labelText(*h.page,"pet.expText").contains(QStringLiteral("累计经验 160 ")));
 QCOMPARE(labelText(*h.page,"pet.mood"),QStringLiteral("心情：开心 · 85 / 100"));
 QCOMPARE(labelText(*h.page,"pet.levelTag"),QStringLiteral("Lv.3"));
 QVERIFY(labelText(*h.page,"pet.expText").contains(QStringLiteral("已满级")));
 QCOMPARE(labelText(*h.page,"pet.feedFootnote"),QStringLiteral("-15 金币，+10 EXP，心情 +15"));
 QVERIFY(button->isEnabled());                      // 处理结束恢复可点
 QCOMPARE(h.repo.ledgerRows(),2);                   // 奖励行 + 一条 -15 喂食行
 QCOMPARE(h.repo.ledgerCoins(),Coins(5));

 // 再过一次服务：余额只剩 5，走正常的“金币不足”提示，与满级无关
 const auto again=h.services.feedPet();
 QVERIFY(!again.ok);
 QCOMPARE(int(again.error.code),int(AppErrorCode::InsufficientCoins));
 QCOMPARE(h.repo.ledgerCoins(),Coins(5));
}

QTEST_MAIN(TestPetPage)
#include "tst_petpage.moc"
