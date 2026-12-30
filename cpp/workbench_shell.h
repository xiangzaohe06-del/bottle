#pragma once
#include "ui_theme.h"
#include <QStackedWidget>
// Hidden forms must not dictate the height of the current workspace.
class StudioStack:public QStackedWidget {
public:
    using QStackedWidget::QStackedWidget;
    bool hasHeightForWidth()const override{return false;}
    int heightForWidth(int)const override{return -1;}
};
class QComboBox;class QStackedWidget;class QTabWidget;class QListWidget;class QLabel;
class WorkbenchShell:public PaperSurface {
public:
    WorkbenchShell(QComboBox *mode,QStackedWidget *stack,QTabWidget *local,QTabWidget *remote,QWidget *parent=nullptr);
private:
    void navigate();
    void updateHeader();
    QStackedWidget *stack_;
    QTabWidget *local_,*remote_;
    QListWidget *navigation_;
    QLabel *title_,*description_,*eyebrow_,*modeNote_;
};
