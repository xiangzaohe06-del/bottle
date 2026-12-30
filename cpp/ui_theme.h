#pragma once
#include <QWidget>
class QApplication;
class QBoxLayout;
class QPlainTextEdit;
namespace StudioTheme {
void apply(QApplication &app);
void polish(QWidget *root);
void primary(QWidget *widget);
void quiet(QWidget *widget);
void foldLog(QBoxLayout *layout,QPlainTextEdit *log);
}
class PaperSurface:public QWidget {
public:
    explicit PaperSurface(QWidget *parent=nullptr);
protected:
    void paintEvent(QPaintEvent *)override;
};
