#pragma once
#include "services/AppServices.h"
#include <functional>
#include <memory>
class ShellTest;
namespace fg { class FG_UI_EXPORT AppComposition : public QObject {
 Q_OBJECT
public: AppComposition(const QString& appDataDirectory,fg::ModelMode mode,QObject* parent=nullptr);
 ~AppComposition() override { shutdown(); }
 fg::OperationResult initialize();fg::AppServices& services()const;void shutdown();
public slots:
 void retryPendingCompletions();
private:
 friend class ::ShellTest;
 // Private construction seams for deterministic startup failure tests.
 std::function<ISettingsService*(QObject*)> settingsFactory_;
 std::function<IRepository*(QObject*)> repositoryFactory_;
 template<class T> T* own(T* object) { owned_.append(object); return object; }
 QString directory_;ModelMode mode_;AppServices* services_=nullptr;
 QVector<QObject*> owned_;
 IRepository* repository_=nullptr;
 IMusicController* music_=nullptr;
 CompletionCoordinator* completion_=nullptr;
 bool repositoryOpened_=false;
 std::unique_ptr<QLockFile> instanceLock_;
}; }
