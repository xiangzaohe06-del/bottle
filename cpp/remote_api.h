#pragma once
#include <QObject>
#include <QNetworkAccessManager>
#include <QJsonValue>
#include <QJsonObject>
#include <QSet>
#include <QUrl>
#include <functional>
class QNetworkReply;
class RemoteApi:public QObject {
    Q_OBJECT
public:
    using Callback=std::function<void(const QJsonValue&,const QString&)>;
    using BytesCallback=std::function<void(const QByteArray&,const QString&)>;
    explicit RemoteApi(QObject *parent=nullptr);
    ~RemoteApi() override;
    static QString validateServer(const QString &url,bool allowHttp=false);
    bool configure(const QString &url,bool allowHttp=false);
    void login(const QString &username,const QString &password,Callback callback);
    void logout();
    void request(const QByteArray &method,const QString &path,const QJsonValue &body,Callback callback);
    void upload(const QString &path,const QString &file,Callback callback);
    void file(qint64 id,BytesCallback callback);
    bool authenticated() const {return !token_.isEmpty();}
    QString base() const {return base_.toString(QUrl::RemovePath|QUrl::RemoveQuery|QUrl::RemoveFragment);}
    QJsonObject user() const {return user_;}
signals:
    void sessionChanged(bool loggedIn);
private:
    QNetworkRequest prepare(const QString &path) const;
    void receive(QNetworkReply *reply,BytesCallback callback,bool authResponse=false);
    void clear();
    QNetworkAccessManager manager_;
    QUrl base_;
    QByteArray token_;
    QJsonObject user_;
    QSet<QNetworkReply*> pending_;
    quint64 generation_=0;
};
