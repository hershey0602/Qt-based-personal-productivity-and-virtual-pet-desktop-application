#include <QtWidgets>
#include "AppComposition.h"
#include "MainWindow.h"
int main(int argc,char** argv){
 QApplication app(argc,argv);app.setOrganizationName("FocusGardenStudentTeam");app.setApplicationName("FocusGarden");app.setApplicationVersion("0.1.0");fg::registerMetaTypes();
 QFont font("Microsoft YaHei");font.setPixelSize(14);app.setFont(font);QFile qss(":/fg/main.qss");if(qss.open(QIODevice::ReadOnly))app.setStyleSheet(QString::fromUtf8(qss.readAll()));
 QTemporaryDir captureData;
 const auto dataDirectory=app.arguments().contains("--capture")?captureData.path():QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
 auto composition=new fg::AppComposition(dataDirectory,app.arguments().contains("--live")?fg::ModelMode::Live:fg::ModelMode::Demo,&app);auto initialized=composition->initialize();if(!initialized.ok){QMessageBox::critical(nullptr,QStringLiteral("拾光岛"),initialized.error.message);return 1;}
 int code=0;
 {fg::MainWindow window(composition->services());
 QObject::connect(&window,&fg::MainWindow::pageActivated,composition,[composition](fg::PageId page){if(page==fg::PageId::Focus)composition->retryPendingCompletions();});
 window.show();
 int capture=app.arguments().indexOf("--capture");
 if(capture>=0&&capture+1<app.arguments().size()){
  QString directory=app.arguments()[capture+1];QDir().mkpath(directory);
  QTimer::singleShot(250,&window,[&window,directory,&app]{QStringList keys={"dashboard","tasks","focus","pet","statistics","music","settings","review"};for(int i=0;i<keys.size();++i){window.navigate(fg::PageId(i));app.processEvents();window.grab().save(directory+"/"+keys[i]+".png");}for(auto size:{QSize(1280,720),QSize(1366,768),QSize(1600,900)}){window.resize(size);window.navigate(fg::PageId::Dashboard);app.processEvents();window.grab().save(directory+QString("/dashboard_%1x%2.png").arg(size.width()).arg(size.height()));}app.exit(0);});
 }
 code=app.exec();}
 composition->shutdown();return code;
}
