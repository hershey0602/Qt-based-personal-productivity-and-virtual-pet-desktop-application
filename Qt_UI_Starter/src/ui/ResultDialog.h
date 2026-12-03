#pragma once
#include "Components.h"
namespace fg { class FG_UI_EXPORT ResultDialog : public QDialog {
public: ResultDialog(const fg::CompletionResult& result,QWidget* parent=nullptr);
ResultDialog(const fg::FeedReceipt& result,QWidget* parent=nullptr,const QString& petName=QString());
private: void content(const QString& title,const QString& text);
}; }
