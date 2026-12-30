#pragma once
#include "store.h"
#include <QWidget>
#include <functional>
class QComboBox;class QLineEdit;class QTableWidget;class QPlainTextEdit;class QLabel;
class DatabasePanel : public QWidget {
    Q_OBJECT
public:
    explicit DatabasePanel(LocalStore &store,QWidget *parent=nullptr);
    qint64 actor();
    void refresh();
    void setBusy(bool busy);
    void showError(const QString &message);
    bool capture(const std::function<void()> &action);
    QComboBox *users,*view;
    QTableWidget *table;
    QPlainTextEdit *details;
    QLineEdit *search;
signals:
    void datasetSelected(const QString &yaml);
    void modelSelected(const QString &path);
    void actorChanged(qint64 id);
private:
    void selectRow();
    void useSelected();
    LocalStore &store_;
    QLabel *status_;
    QList<QWidget*> editing_;
};
