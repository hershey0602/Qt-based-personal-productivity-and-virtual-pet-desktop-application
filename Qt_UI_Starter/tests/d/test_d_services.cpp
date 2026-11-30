#include <QtTest>

#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QSettings>
#include <QSlider>
#include <QMessageBox>
#include <QTimer>
#include <QWheelEvent>
#include <QStyleOptionSlider>
#include "AppComposition.h"
#include "MainWindow.h"
#include "pages/MusicPage.h"
#include "pages/SettingsPage.h"
#include "mocks/MockPorts.h"

#include "services/CompletionSound.h"
#include "services/MusicController.h"
#include "services/SettingsService.h"

namespace fg {
class DServicesTest : public QObject {
    Q_OBJECT
private slots:
    void settingsRoundTrip();
    void invalidPreferencesAreRejected();
    void musicStartsEmptyAndKeepsFiles();
    void completionSoundHonoursDisabledSetting();
    void volumeInputsPersistAndSurviveRefresh();
    void volumeSaveFailureRollsBack();
    void liveSettingsHintSurvivesNavigation();
};

class FailingSettings : public SettingsService {
public:
    using SettingsService::SettingsService;
    bool fail = false;
    OperationResult saveMusicPreferences(const MusicPreferences& p) override {
        if (fail) return {false, {AppErrorCode::Persistence, QStringLiteral("测试注入保存失败"), {}}};
        return SettingsService::saveMusicPreferences(p);
    }
};

void DServicesTest::volumeInputsPersistAndSurviveRefresh()
{
    QTemporaryDir dir; QVERIFY(dir.isValid());
    {
        AppComposition c(dir.path(), ModelMode::Live); QVERIFY(c.initialize().ok);
        MainWindow w(c.services()); w.show(); w.navigate(PageId::Music);
        auto *page = w.findChild<MusicPage*>(); QVERIFY(page);
        auto *slider = qobject_cast<QSlider*>(page->component("music.volumeSlider")); QVERIFY(slider);
        auto check = [&](int value) {
            QCOMPARE(slider->value(), value);
            QCOMPARE(c.services().music().snapshot().volume, value);
            QSettings disk(dir.filePath("app.ini"), QSettings::IniFormat);
            QCOMPARE(disk.value("music/volume").toInt(), value);
        };
        QVERIFY(c.services().music().setVolume(70).ok); page->refresh();
        slider->setFocus(); QTest::keyClick(slider, Qt::Key_Right); check(71);
        QTest::keyClick(slider, Qt::Key_Home); check(0);
        QTest::keyClick(slider, Qt::Key_End); check(100);
        QWheelEvent wheel(QPointF(slider->rect().center()), QPointF(slider->mapToGlobal(slider->rect().center())), QPoint(), QPoint(0,-120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(slider, &wheel); QVERIFY(slider->value() < 100); check(slider->value());
        QStyleOptionSlider option; option.initFrom(slider); option.orientation=slider->orientation(); option.minimum=slider->minimum(); option.maximum=slider->maximum(); option.sliderPosition=slider->sliderPosition(); option.sliderValue=slider->value();
        const QPoint handle=slider->style()->subControlRect(QStyle::CC_Slider,&option,QStyle::SC_SliderHandle,slider).center();
        const int beforeDrag=slider->value();
        QTest::mousePress(slider, Qt::LeftButton, Qt::NoModifier, handle);
        QTest::mouseMove(slider, QPoint(8, slider->height()/2), 20);
        QTest::mouseRelease(slider, Qt::LeftButton, Qt::NoModifier, QPoint(8, slider->height()/2));
        QVERIFY(slider->value() < beforeDrag); check(slider->value());
        QVERIFY(c.services().music().setVolume(71).ok); page->refresh();
        auto snapshot = c.services().music().snapshot(); snapshot.positionMs = 1234; snapshot.state = PlaybackState::Playing;
        page->renderMusic(snapshot); page->refresh(); check(71);
        QCOMPARE(c.services().music().snapshot().state, PlaybackState::Stopped);
        const QString audio=dir.filePath("test.wav"); QVERIFY(QFile::copy(":/fg/UI_ASSETS/audio/sfx_focus_complete.wav",audio));
        QVERIFY(c.services().music().importFiles({audio}).ok); QVERIFY(c.services().music().select(0).ok);
        QVERIFY(c.services().music().playPause().ok);
        QTRY_COMPARE_WITH_TIMEOUT(c.services().music().snapshot().state,PlaybackState::Playing,5000);
        slider->setFocus(); QTest::keyClick(slider,Qt::Key_Right); check(72);
        QTRY_VERIFY_WITH_TIMEOUT(c.services().music().snapshot().positionMs > 0,5000);
        check(72); QCOMPARE(c.services().music().snapshot().state,PlaybackState::Playing);
        QVERIFY(c.services().music().stop().ok); check(72);
    }
    AppComposition reopened(dir.path(), ModelMode::Live); QVERIFY(reopened.initialize().ok);
    QCOMPARE(reopened.services().music().snapshot().volume, 72);
    QCOMPARE(reopened.services().music().snapshot().state, PlaybackState::Stopped);
}

void DServicesTest::volumeSaveFailureRollsBack()
{
    QTemporaryDir dir; QVERIFY(dir.isValid()); FailingSettings settings(dir.filePath("app.ini")); QVERIFY(settings.load().ok);
    MusicController music(settings); QVERIFY(music.loadPlaylist().ok); QVERIFY(music.setVolume(70).ok);
    MockTaskManager tasks; MockStatisticsService stats; MockFocusEngine focus; MockPetManager pet;
    MockRepository repo; MockRewardService rewards; CompletionCoordinator completion(focus, rewards, repo);
    AppServices services(tasks, stats, focus, pet, settings, music, completion, ModelMode::Live);
    MusicPage page(services); page.show(); auto *slider=qobject_cast<QSlider*>(page.component("music.volumeSlider")); QVERIFY(slider);
    settings.fail=true; int dialogs=0; bool rolledBackBeforePrompt=false;
    QTimer::singleShot(0, [&]{ for (QWidget *w : QApplication::topLevelWidgets()) if (auto *box=qobject_cast<QMessageBox*>(w)) { ++dialogs; rolledBackBeforePrompt=slider->value()==70 && music.snapshot().volume==70; box->accept(); } });
    slider->setFocus(); QTest::keyClick(slider, Qt::Key_Right);
    QCOMPARE(dialogs, 1); QVERIFY(rolledBackBeforePrompt); QCOMPARE(slider->value(),70); QCOMPARE(music.snapshot().volume,70);
    QCOMPARE(settings.musicPreferences().volume,70); QSettings disk(dir.filePath("app.ini"),QSettings::IniFormat); QCOMPARE(disk.value("music/volume").toInt(),70);
}

void DServicesTest::liveSettingsHintSurvivesNavigation()
{
    QTemporaryDir dir; QVERIFY(dir.isValid()); AppComposition c(dir.path(), ModelMode::Live); QVERIFY(c.initialize().ok);
    QFont font("Microsoft YaHei"); font.setPixelSize(14); qApp->setFont(font); QFile qss(":/fg/main.qss"); QVERIFY(qss.open(QIODevice::ReadOnly)); qApp->setStyleSheet(QString::fromUtf8(qss.readAll()));
    MainWindow w(c.services()); w.resize(1200,800); w.show(); w.navigate(PageId::Settings); QCoreApplication::processEvents();
    auto *page=w.findChild<SettingsPage*>(); QVERIFY(page); auto *hint=qobject_cast<QLabel*>(page->component("settings.dataHint")); QVERIFY(hint);
    const QString expected=QStringLiteral("任务、专注记录、金币和宠物数据仅保存在当前电脑。设置也保存在本机。");
    QCOMPARE(hint->text(),expected); QVERIFY(!hint->textInteractionFlags().testFlag(Qt::TextEditable));
    const QString evidence=qEnvironmentVariable("FG_D_EVIDENCE"); if (!evidence.isEmpty()) { QDir().mkpath(evidence); QVERIFY(w.grab().save(evidence+"/settings_live.png")); }
    w.navigate(PageId::Music); w.navigate(PageId::Settings); w.refreshAll(); QCOMPARE(hint->text(),expected);
    if (!evidence.isEmpty()) QVERIFY(w.grab().save(evidence+"/settings_after_navigation.png"));
}

void DServicesTest::settingsRoundTrip()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    SettingsService service(temp.path());
    QVERIFY(service.load().ok);
    QCOMPARE(service.preferences().defaultFocusMinutes, 25);
    QCOMPARE(service.preferences().defaultRestMinutes, 5);
    QVERIFY(service.preferences().completionSoundEnabled);

    Preferences changed;
    changed.defaultFocusMinutes = 50;
    changed.defaultRestMinutes = 10;
    changed.completionSoundEnabled = false;
    QVERIFY(service.savePreferences(changed).ok);

    SettingsService reopened(temp.path());
    QVERIFY(reopened.load().ok);
    QCOMPARE(reopened.preferences().defaultFocusMinutes, 50);
    QCOMPARE(reopened.preferences().defaultRestMinutes, 10);
    QVERIFY(!reopened.preferences().completionSoundEnabled);
}

void DServicesTest::invalidPreferencesAreRejected()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    SettingsService service(temp.path());
    QVERIFY(service.load().ok);
    Preferences invalid = service.preferences();
    invalid.defaultFocusMinutes = 30;
    const OperationResult result = service.savePreferences(invalid);
    QVERIFY(!result.ok);
    QCOMPARE(result.error.code, AppErrorCode::Validation);
    QCOMPARE(service.preferences().defaultFocusMinutes, 25);
}

void DServicesTest::musicStartsEmptyAndKeepsFiles()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    SettingsService settings(temp.path());
    QVERIFY(settings.load().ok);
    MusicController controller(settings);
    QVERIFY(controller.loadPlaylist().ok);
    QVERIFY(controller.snapshot().tracks.isEmpty());
    QCOMPARE(controller.snapshot().state, PlaybackState::Stopped);
    QVERIFY(!controller.playPause().ok);

    const QString audioPath = temp.filePath(QStringLiteral("sample.wav"));
    QFile audio(audioPath);
    QVERIFY(audio.open(QIODevice::WriteOnly));
    QVERIFY(audio.write("not-a-real-media-file") > 0);
    audio.close();
    QVERIFY(controller.importFiles({audioPath}).ok);
    QCOMPARE(controller.snapshot().tracks.size(), 1);
    QVERIFY(!controller.snapshot().currentIndex.has_value());
    QVERIFY(controller.select(0).ok);
    QCOMPARE(controller.snapshot().state, PlaybackState::Stopped);
    QVERIFY(controller.remove(0).ok);
    QVERIFY(QFileInfo::exists(audioPath));
    QVERIFY(controller.snapshot().tracks.isEmpty());
}

void DServicesTest::completionSoundHonoursDisabledSetting()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    SettingsService settings(temp.path());
    QVERIFY(settings.load().ok);
    Preferences preferences = settings.preferences();
    preferences.completionSoundEnabled = false;
    QVERIFY(settings.savePreferences(preferences).ok);
    CompletionSound sound(settings);
    sound.playForCompletedSession(QStringLiteral("session-1"));
    sound.playForCompletedSession(QStringLiteral("session-1"));
}
}

QTEST_MAIN(fg::DServicesTest)
#include "test_d_services.moc"
