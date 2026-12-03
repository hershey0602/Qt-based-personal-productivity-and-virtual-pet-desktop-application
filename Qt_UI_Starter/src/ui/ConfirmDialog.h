#pragma once
#include "Components.h"
namespace fg { class FG_UI_EXPORT ConfirmDialog : public QDialog {
 Q_OBJECT
public: ConfirmDialog(const QString& title,const QString& body,const QString& confirmText,QWidget* parent=nullptr);
 void setCommitAction(std::function<fg::OperationResult()> action);
 void setCancelText(const QString& text);
private: std::function<OperationResult()> action_;QLabel* error_;
}; }
