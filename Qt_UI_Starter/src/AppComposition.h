#pragma once
#include "services/AppServices.h"
namespace fg { class FG_UI_EXPORT AppComposition : public QObject {
 Q_OBJECT
public: AppComposition(const QString& appDataDirectory,fg::ModelMode mode,QObject* parent=nullptr);
 ~AppComposition() override { shutdown(); }
 fg::OperationResult initialize();fg::AppServices& services()const;void shutdown();
public slots:
 void retryPendingCompletions();
private:
 template<class T> T* own(T* object) { owned_.append(object); return object; }
 QString directory_;ModelMode mode_;AppServices* services_=nullptr;
 QVector<QObject*> owned_;
 IRepository* repository_=nullptr;
 IMusicController* music_=nullptr;
 CompletionCoordinator* completion_=nullptr;
 bool repositoryOpened_=false;
}; }
