#pragma once
#include "remote_api.h"
#include "jobs.h"
#include <QWidget>
#include <QProcess>
#include <QTimer>
#include <QJsonArray>
class QComboBox;class QLineEdit;class QCheckBox;class QTableWidget;class QPlainTextEdit;class QSpinBox;class QDoubleSpinBox;class QPushButton;class QTabWidget;
class QFrame;
class RemotePanel:public QWidget {
    Q_OBJECT
public:
    explicit RemotePanel(const QString &root,QWidget *parent=nullptr);
    void login();
    void logout();
    bool canLeave() const;
    void refresh();
    void watch(qint64 id);
    void submitJob();
    void poll();
    void createDataset(const QString &name,const QString &description={});
    void uploadImages(const QStringList &files,const QString &split,bool withLabels=false);
    void checkout(qint64 image);
    void submitAnnotation();
    void releaseAnnotation();
    void restoreAnnotation(const QString &stateFile);
    void launchLabelme();
    RemoteApi *api;
    QLineEdit *server,*username,*password,*sourceIds,*labelmePython;
    QCheckBox *allowHttp;
    QComboBox *dataset,*model,*kind;
    QSpinBox *epochs,*batch,*imgsz,*maxFrames,*samples;
    QDoubleSpinBox *confidence,*iou;
    QLineEdit *device;
    QTableWidget *images,*models,*jobs,*metrics,*detections;
    QPlainTextEdit *log,*details;
    QLabel *status,*summary,*annotationState;
    ResultImage *result;
    QProgressBar *progress;
    QTabWidget *pages,*resultTabs;
    QProcess labelme;
    qint64 watchedJob()const{return job_;}
    QString annotationJson()const{return annotationJson_;}
    bool hasPendingAnnotation()const{return annotationImage_>0;}
signals:
    void loggedIn();
    void jobSubmitted(qint64 id);
    void jobFinished(qint64 id,const QString &status);
    void imageDisplayed();
    void annotationCheckedOut(qint64 id);
    void annotationSaved(qint64 id);
    void operationFinished(bool success);
private:
    void connectionState(bool loggedIn);
    void refreshImages();
    void handleEvent(const QJsonObject &event);
    void fetchResult(qint64 fileId,bool curve=false);
    void finishWatch();
    void busy(bool value);
    void error(const QString &message);
    void renewClaim();
    void uploadNext();
    QString cache() const;
    QString root_,annotationJson_,annotationFolder_,annotationServer_;
    qint64 job_=0,cursor_=0,annotationImage_=0,annotationOwner_=0,annotationRevision_=0;
    quint64 watchGeneration_=0,frameGeneration_=0,refreshGeneration_=0;
    int pendingImages_=0;
    bool polling_=false,operation_=false,terminal_=false,completionEmitted_=false,claimValid_=false;
    QString terminalStatus_;
    QString quantizationSummary_;
    QFrame *connectionCard_;
    QWidget *welcome_;
    QTimer pollTimer_,claimTimer_;
    struct UploadItem {QString path,split;QJsonArray shapes;bool annotate=false;};
    QList<UploadItem> uploads_;
    int uploadIndex_=0;
    qint64 uploadDataset_=0;
    QList<QWidget*> authenticatedControls_;
    QPushButton *login_,*logout_,*submit_,*stop_;
};
