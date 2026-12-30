#include "remote_api.h"
#include <QNetworkReply>
#include <QHttpMultiPart>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonArray>
#include <QNetworkRequest>
#include <QHostAddress>
#include <QUrlQuery>

RemoteApi::RemoteApi(QObject *parent):QObject(parent),manager_(this){}
RemoteApi::~RemoteApi(){
    ++generation_;
    for(auto *reply:pending_){disconnect(reply,nullptr,this,nullptr);reply->abort();}
    pending_.clear();token_.clear();
}
QString RemoteApi::validateServer(const QString &value,bool allowHttp){
    const QUrl url(value.trimmed(),QUrl::StrictMode);
    if(!url.isValid()||url.host().isEmpty()||!QStringList{"http","https"}.contains(url.scheme()))return "请输入完整的 HTTP(S) 服务器地址";
    if(!url.userInfo().isEmpty()||url.hasQuery()||url.hasFragment()||(!url.path().isEmpty()&&url.path()!="/"))return "服务器地址不能包含账号、密码、查询参数或额外路径";
    QHostAddress ip(url.host());const bool loopback=url.host().compare("localhost",Qt::CaseInsensitive)==0||ip.isLoopback();
    if(url.scheme()=="http"&&!loopback&&!allowHttp)return "远程连接请使用 HTTPS；可信局域网测试可显式勾选允许 HTTP";
    return {};
}
bool RemoteApi::configure(const QString &url,bool allowHttp){
    if(!validateServer(url,allowHttp).isEmpty())return false;
    clear();base_=QUrl(url.trimmed());base_.setPath({});return true;
}
void RemoteApi::clear(){
    ++generation_;const auto replies=pending_;pending_.clear();
    for(auto *reply:replies)reply->abort();
    token_.clear();user_={};emit sessionChanged(false);
}
QNetworkRequest RemoteApi::prepare(const QString &path)const{
    QUrl relative(path);
    if(!path.startsWith("/api/")||!relative.isRelative()||!relative.authority().isEmpty())return {};
    QNetworkRequest request(base_.resolved(relative));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(30000);
    if(!token_.isEmpty())request.setRawHeader("Authorization","Bearer "+token_);
    request.setRawHeader("Accept","application/json");return request;
}
void RemoteApi::receive(QNetworkReply *reply,BytesCallback callback,bool authResponse){
    pending_.insert(reply);auto generation=generation_;
    connect(reply,&QNetworkReply::downloadProgress,this,[reply](qint64 received,qint64){if(received>210LL*1024*1024)reply->abort();});
    connect(reply,&QNetworkReply::finished,this,[this,reply,callback,generation,authResponse]{
        pending_.remove(reply);
        if(generation!=generation_){reply->deleteLater();return;}
        auto data=reply->readAll();auto code=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();auto error=reply->errorString();auto networkError=reply->error();reply->deleteLater();
        if(code>=200&&code<300&&networkError==QNetworkReply::NoError){callback(data,{});return;}
        auto json=QJsonDocument::fromJson(data).object();auto detail=json.value("detail");
        QString message=detail.isString()?detail.toString():detail.isArray()?QString::fromUtf8(QJsonDocument(detail.toArray()).toJson(QJsonDocument::Compact)):error;
        if(code==409)message="版本或领取冲突："+message;
        if(code==401&&!authResponse){clear();message="登录已失效，请重新登录后选择任务；服务器任务会继续执行";}
        if(code>=300&&code<400)message="服务器返回重定向，请直接配置最终服务器地址";
        callback({},QString("HTTP %1：%2").arg(code).arg(message.left(1000)));
    });
}
void RemoteApi::login(const QString &username,const QString &password,Callback callback){
    request("POST","/api/auth/login",QJsonObject{{"username",username},{"password",password}},[this,callback](const QJsonValue &value,const QString &error){
        if(error.isEmpty()){
            auto object=value.toObject();token_=object.value("access_token").toString().toUtf8();user_=object.value("user").toObject();
            if(token_.isEmpty()){callback({},"服务器登录响应缺少会话");return;}
            emit sessionChanged(true);callback(user_,{});
        }else callback({},error);
    });
}
void RemoteApi::logout(){
    if(!token_.isEmpty()){
        auto request=prepare("/api/auth/logout");auto *reply=manager_.post(request,QByteArray());
        // Revoke asynchronously; no token is kept in settings or application logs.
        connect(reply,&QNetworkReply::finished,reply,&QObject::deleteLater);
    }
    clear();
}
void RemoteApi::request(const QByteArray &method,const QString &path,const QJsonValue &body,Callback callback){
    if(base_.isEmpty()||prepare(path).url().isEmpty()){callback({},"服务器地址或 API 路径无效");return;}
    auto request=prepare(path);request.setHeader(QNetworkRequest::ContentTypeHeader,"application/json");
    QByteArray bytes;if(body.isObject())bytes=QJsonDocument(body.toObject()).toJson(QJsonDocument::Compact);else if(body.isArray())bytes=QJsonDocument(body.toArray()).toJson(QJsonDocument::Compact);
    auto *reply=manager_.sendCustomRequest(request,method,bytes);
    receive(reply,[callback](const QByteArray &data,const QString &error){
        if(!error.isEmpty()){callback({},error);return;}
        if(data.isEmpty()){callback({},{});return;}
        QJsonParseError e;auto document=QJsonDocument::fromJson(data,&e);
        if(e.error!=QJsonParseError::NoError){callback({},"服务器返回了无效 JSON");return;}
        callback(document.isArray()?QJsonValue(document.array()):QJsonValue(document.object()),{});
    },path=="/api/auth/login");
}
void RemoteApi::upload(const QString &path,const QString &filename,Callback callback){
    auto *file=new QFile(filename);
    if(!file->open(QIODevice::ReadOnly)||file->size()>200LL*1024*1024){delete file;callback({},"无法读取上传文件，或文件大于200 MiB");return;}
    auto *multipart=new QHttpMultiPart(QHttpMultiPart::FormDataType);file->setParent(multipart);
    QHttpPart part;auto name=QFileInfo(filename).fileName();name.remove('"');name.remove('\r');name.remove('\n');
    part.setHeader(QNetworkRequest::ContentDispositionHeader,"form-data; name=\"file\"; filename=\""+name+"\"");part.setBodyDevice(file);multipart->append(part);
    auto *reply=manager_.post(prepare(path),multipart);multipart->setParent(reply);
    receive(reply,[callback](const QByteArray &data,const QString &error){callback(error.isEmpty()?QJsonValue(QJsonDocument::fromJson(data).object()):QJsonValue(),error);});
}
void RemoteApi::file(qint64 id,BytesCallback callback){
    if(id<1){callback({},"无效文件编号");return;}
    receive(manager_.get(prepare("/api/files/"+QString::number(id))),callback);
}
