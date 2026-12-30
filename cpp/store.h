#pragma once
#include <QSqlDatabase>
#include <QJsonObject>
#include <QJsonArray>
#include <QLockFile>
#include <memory>

// Local business service. UI widgets do not assemble SQL or own transactions.
class LocalStore {
public:
    explicit LocalStore(const QString &root);
    ~LocalStore();
    qint64 user(const QString &name);
    QJsonArray menus(qint64 user) const;
    QString roleNames(qint64 user) const;
    qint64 importFolder(const QString &folder,qint64 actor,bool annotationSubmission=false,const QString &description={});
    qint64 importManifest(const QJsonObject &manifest,qint64 actor,bool annotationSubmission=false,const QString &description={});
    qint64 beginTask(const QString &kind,qint64 actor,const QJsonObject &parameters,const QString &output);
    void event(qint64 task,const QJsonObject &event);
    void finishTask(qint64 task,bool success,bool stopped,int exitCode=0);
    QJsonArray rows(const QString &view,int limit=500) const;
    QJsonObject detail(const QString &view,qint64 id) const;
    QString databasePath() const;
    QString root() const {return root_;}
    QSqlDatabase connection() const {return db_;} // For read-only models and tests.
private:
    QString asset(const QString &path,QString *sha=nullptr);
    qint64 model(const QString &path,qint64 task=0,qint64 parent=0);
    QString root_,connectionName_;
    QSqlDatabase db_;
    std::unique_ptr<QLockFile> lock_;
};
