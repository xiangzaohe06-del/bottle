#include "store.h"
#include "labels.h"
#include <QtSql>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QUuid>
#include <cmath>
#include <stdexcept>

namespace {
[[noreturn]] void fail(const QString &s){throw std::runtime_error(s.toUtf8().constData());}
QString json(const QJsonValue &v){return QString::fromUtf8(v.isArray()?QJsonDocument(v.toArray()).toJson(QJsonDocument::Compact):QJsonDocument(v.toObject()).toJson(QJsonDocument::Compact));}
QSqlQuery sql(QSqlDatabase db,const QString &text,const QVariantList &args={}){
    QSqlQuery q(db);if(!q.prepare(text))fail(q.lastError().text());
    for(const auto &a:args){
        if(a.metaType().id()==QMetaType::QString&&a.toString().isNull())q.addBindValue(QStringLiteral(""));
        else q.addBindValue(a);
    }
    if(!q.exec())fail(q.lastError().text());
    return q;
}
QByteArray bytes(const QString &path){QFile f(path);if(!f.open(QIODevice::ReadOnly))fail("无法读取文件："+path);return f.readAll();}
QString digest(const QByteArray &b){return QString::fromLatin1(QCryptographicHash::hash(b,QCryptographicHash::Sha256).toHex());}
QJsonObject object(const QByteArray &b){QJsonParseError e;auto d=QJsonDocument::fromJson(b,&e);if(e.error!=QJsonParseError::NoError||!d.isObject())fail("JSON格式错误："+e.errorString());return d.object();}
class Transaction {
    QSqlDatabase db;bool done=false;
public:
    explicit Transaction(QSqlDatabase d):db(d){if(!db.transaction())fail(db.lastError().text());}
    ~Transaction(){if(!done)db.rollback();}
    void commit(){if(!db.commit())fail(db.lastError().text());done=true;}
};
QVariant nullable(qint64 v){return v?QVariant(v):QVariant();}
QJsonValue jsonValue(const QVariant &v){return v.isNull()?QJsonValue(QJsonValue::Null):QJsonValue::fromVariant(v);}
const QStringList views={"datasets","dataset_versions","dataset_images","annotations","tasks","training_metrics","models","quantization_reports","inference_frames","detections","users","audit_logs","task_events","categories","roles","menus","user_roles","role_menus"};
}

LocalStore::LocalStore(const QString &root):root_(QFileInfo(root).absoluteFilePath()),connectionName_(QUuid::createUuid().toString()){
    Q_INIT_RESOURCE(database);
    if(!QDir().mkpath(root_+"/storage"))fail("无法创建数据库目录");
    lock_=std::make_unique<QLockFile>(root_+"/storage/instance.lock");
    if(!lock_->tryLock(0))fail("此项目已由另一个实例打开，或数据库锁不可用。请先关闭另一个窗口。");
    db_=QSqlDatabase::addDatabase("QSQLITE",connectionName_);db_.setDatabaseName(databasePath());
    db_.setConnectOptions("QSQLITE_BUSY_TIMEOUT=5000");
    if(!db_.open())fail("SQLite无法打开："+db_.lastError().text());
    sql(db_,"PRAGMA foreign_keys=ON");sql(db_,"PRAGMA journal_mode=WAL");sql(db_,"PRAGMA synchronous=FULL");
    auto version=sql(db_,"PRAGMA user_version");version.next();if(version.value(0).toInt()>2)fail("数据库版本比程序新，请使用更新的程序");
    Transaction tx(db_);
    // The submitted SQL is also the executable schema: no parallel copy of DDL.
    auto script=QString::fromUtf8(bytes(":/database/schema.sql"));
    QString clean;
    for(const auto &line:script.split('\n'))if(!line.trimmed().startsWith("--"))clean+=line+"\n";
    for(const auto &part:clean.split(';')){
        const auto statement=part.trimmed();
        if(statement.isEmpty()||statement=="BEGIN IMMEDIATE"||statement=="COMMIT"||statement=="PRAGMA foreign_keys=ON")continue;
        sql(db_,statement);
    }
    sql(db_,"UPDATE tasks SET status='interrupted',finished_at=CURRENT_TIMESTAMP,error='程序未正常结束，任务状态在重启时恢复' WHERE status='running'");
    tx.commit();
}
LocalStore::~LocalStore(){db_.close();db_=QSqlDatabase();QSqlDatabase::removeDatabase(connectionName_);}
QString LocalStore::databasePath()const{return root_+"/storage/bottle_lab.sqlite";}
qint64 LocalStore::user(const QString &name){
    auto value=name.trimmed();if(value.isEmpty()||value.size()>80)fail("操作者名称需要1–80个字符");
    Transaction tx(db_);
    sql(db_,"INSERT OR IGNORE INTO users(name) VALUES(?)",{value});auto q=sql(db_,"SELECT id FROM users WHERE name=?",{value});q.next();auto id=q.value(0).toLongLong();
    sql(db_,"INSERT OR IGNORE INTO user_roles(user_id,role_id) SELECT ?,id FROM roles WHERE code=? AND NOT EXISTS(SELECT 1 FROM user_roles WHERE user_id=?)",{id,value=="admin"?"admin":"member",id});
    tx.commit();return id;
}
QJsonArray LocalStore::menus(qint64 actor)const{
    auto q=sql(db_,"SELECT DISTINCT m.* FROM menus m JOIN role_menus rm ON rm.menu_id=m.id JOIN user_roles ur ON ur.role_id=rm.role_id WHERE ur.user_id=? ORDER BY m.sort_order,m.id",{actor});
    QJsonArray out;while(q.next()){QJsonObject row;for(int i=0;i<q.record().count();++i)row.insert(q.record().fieldName(i),jsonValue(q.value(i)));out.append(row);}return out;
}
QString LocalStore::roleNames(qint64 actor)const{
    auto q=sql(db_,"SELECT r.name FROM roles r JOIN user_roles ur ON ur.role_id=r.id WHERE ur.user_id=? ORDER BY r.code",{actor});
    QStringList names;while(q.next())names.append(q.value(0).toString());return names.join(" / ");
}
QString LocalStore::asset(const QString &path,QString *sha){
    QFile f(path);if(!f.open(QIODevice::ReadOnly))fail("无法读取业务文件："+path);
    QCryptographicHash hash(QCryptographicHash::Sha256);if(!hash.addData(&f))fail("文件哈希失败");
    auto value=QString::fromLatin1(hash.result().toHex());if(sha)*sha=value;
    auto ext=QFileInfo(path).suffix().toLower();auto relative="storage/assets/"+value+(ext.isEmpty()?QString():"."+ext);
    auto target=root_+"/"+relative;QDir().mkpath(QFileInfo(target).absolutePath());
    if(!QFileInfo::exists(target)){
        if(!QFile::copy(path,target))fail("无法保存业务文件副本："+target);
        if(digest(bytes(target))!=value){QFile::remove(target);fail("保存期间源文件发生变化，请重试");}
    } else if(digest(bytes(target))!=value)fail("业务文件副本损坏："+target);
    return relative;
}
qint64 LocalStore::importFolder(const QString &folder,qint64 actor,bool submission,const QString &description){
    QDir selected(folder);if(!selected.exists())fail("数据目录不存在");
    QString root=selected.absolutePath();
    if(selected.dirName()=="train"||selected.dirName()=="val"||selected.dirName()=="test"){
        QDir parent(root+"/..");if(parent.dirName()=="images")root=QDir(root+"/../..").absolutePath();
    }
    QJsonArray images;
    auto collect=[&](const QString &path,const QString &split){
        QDir dir(path);
        for(const auto &info:dir.entryInfoList(QDir::Files,QDir::Name)){
            if(!QStringList{"jpg","jpeg","png","bmp","webp"}.contains(info.suffix().toLower()))continue;
            images.append(QJsonObject{{"path",info.absoluteFilePath()},{"split",split}});
        }
    };
    if(QDir(root+"/images").exists())for(const auto &split:{"train","val","test"})collect(root+"/images/"+split,split);
    else collect(root,"unassigned");
    return importManifest({{"root",root},{"name",QFileInfo(root).fileName()},{"images",images}},actor,submission,description);
}
qint64 LocalStore::importManifest(const QJsonObject &manifest,qint64 actor,bool submission,const QString &description){
    const auto root=manifest.value("root").toString();const auto images=manifest.value("images").toArray();
    if(root.isEmpty()||images.isEmpty())fail("数据集中没有可登记的图片");
    Transaction tx(db_);QJsonArray records;
    for(const auto &value:images){
        auto row=value.toObject();auto path=row.value("path").toString();QImageReader reader(path);auto size=reader.size();
        if(!reader.canRead()||!size.isValid())fail("图片损坏："+path);
        auto label=labelPath(path);const bool present=QFileInfo::exists(label);QJsonArray boxes;
        for(const auto &box:readLabels(label,size))boxes.append(QJsonArray{box.x(),box.y(),box.width(),box.height()});
        QJsonObject raw;auto annotation=QFileInfo(path).absolutePath()+"/"+QFileInfo(path).completeBaseName()+".json";
        if(QFileInfo::exists(annotation)){raw=object(bytes(annotation));raw.remove("imageData");}
        QString sha;auto saved=asset(path,&sha);
        row.insert("original_path",row.value("original_path").toString(path));row.remove("path");
        row.insert("asset_path",saved);row.insert("sha256",sha);row.insert("width",size.width());row.insert("height",size.height());
        row.insert("label_present",present);row.insert("label_sha256",present?digest(bytes(label)):QString());row.insert("boxes",boxes);row.insert("labelme",raw);records.append(row);
    }
    auto fingerprint=digest(QJsonDocument(records).toJson(QJsonDocument::Compact));
    sql(db_,"INSERT OR IGNORE INTO datasets(name,source_root,uploader_id,description) VALUES(?,?,?,?)",{manifest.value("name").toString(QFileInfo(root).fileName()),root,actor,description});
    auto data=sql(db_,"SELECT id FROM datasets WHERE source_root=?",{root});data.next();auto dataset=data.value(0).toLongLong();
    if(!description.isEmpty())sql(db_,"UPDATE datasets SET description=? WHERE id=?",{description,dataset});
    auto previous=sql(db_,"SELECT id FROM dataset_versions WHERE dataset_id=? AND fingerprint=?",{dataset,fingerprint});
    if(previous.next()){auto id=previous.value(0).toLongLong();tx.commit();return id;}
    auto version=sql(db_,"INSERT INTO dataset_versions(dataset_id,fingerprint,created_by,submitted_by,manifest_json) VALUES(?,?,?,?,?)",{dataset,fingerprint,actor,submission?QVariant(actor):QVariant(),json(QJsonObject{{"root",root},{"images",records}})}).lastInsertId().toLongLong();
    auto cat=sql(db_,"SELECT id FROM categories WHERE yolo_id=0");cat.next();auto category=cat.value(0);
    for(const auto &value:records){auto row=value.toObject();
        auto image=sql(db_,"INSERT INTO dataset_images(version_id,split,original_path,asset_path,sha256,width,height,label_present,label_sha256,labelme_json) VALUES(?,?,?,?,?,?,?,?,?,?)",
            {version,row.value("split").toString("unassigned"),row.value("original_path").toString(),row.value("asset_path").toString(),row.value("sha256").toString(),row.value("width").toInt(),row.value("height").toInt(),row.value("label_present").toBool(),row.value("label_sha256").toString(),json(row.value("labelme"))}).lastInsertId().toLongLong();
        for(const auto &b:row.value("boxes").toArray()){auto box=b.toArray();sql(db_,"INSERT INTO annotations(image_id,category_id,x,y,width,height) VALUES(?,?,?,?,?,?)",{image,category,box[0].toDouble(),box[1].toDouble(),box[2].toDouble(),box[3].toDouble()});}
    }
    sql(db_,"INSERT INTO audit_logs(actor_id,action,entity_id,details) VALUES(?,?,?,?)",{actor,submission?"annotation_submission":"dataset_import",version,QString("%1 images").arg(records.size())});tx.commit();return version;
}
qint64 LocalStore::model(const QString &path,qint64 task,qint64 parent){
    auto absolute=QFileInfo(path).isAbsolute()?path:root_+"/"+path;if(!QFileInfo(absolute).isFile())return 0;
    QString sha;auto saved=asset(absolute,&sha);
    sql(db_,"INSERT OR IGNORE INTO models(path,sha256,format,bytes,task_id,parent_id) VALUES(?,?,?,?,?,?)",{saved,sha,QFileInfo(path).suffix().toLower(),QFileInfo(absolute).size(),nullable(task),nullable(parent)});
    auto q=sql(db_,"SELECT id FROM models WHERE sha256=?",{sha});q.next();return q.value(0).toLongLong();
}
qint64 LocalStore::beginTask(const QString &kind,qint64 actor,const QJsonObject &parameters,const QString &output){
    Transaction tx(db_);auto input=model(parameters.value("model").toString());
    auto id=sql(db_,"INSERT INTO tasks(kind,actor_id,input_model_id,parameters_json,output_path,status) VALUES(?,?,?,?,?,'running')",{kind,actor,nullable(input),json(parameters),output}).lastInsertId().toLongLong();
    sql(db_,"INSERT INTO audit_logs(actor_id,action,entity_id,details) VALUES(?,'task_start',?,?)",{actor,id,kind});tx.commit();return id;
}
void LocalStore::event(qint64 task,const QJsonObject &e){
    if(!task)return;
    auto type=e.value("event").toString();
    auto t=sql(db_,"SELECT actor_id,input_model_id,status FROM tasks WHERE id=?",{task});if(!t.next())fail("任务不存在");
    if(t.value(2).toString()!="running")return;
    if(type=="dataset_snapshot"){
        auto manifest=object(bytes(e.value("manifest").toString()));auto version=importManifest(manifest,t.value(0).toLongLong());
        sql(db_,"UPDATE tasks SET version_id=? WHERE id=?",{version,task});return;
    }
    Transaction tx(db_);
    sql(db_,"INSERT INTO task_events(task_id,event,payload_json) VALUES(?,?,?)",{task,type,json(e)});
    if(type=="training_config"){
        auto q=sql(db_,"SELECT parameters_json FROM tasks WHERE id=?",{task});q.next();auto p=object(q.value(0).toString().toUtf8());p.insert("effective",e.value("parameters"));sql(db_,"UPDATE tasks SET parameters_json=? WHERE id=?",{json(p),task});
    }
    if(type=="train_batch"||type=="train_epoch")sql(db_,"INSERT INTO training_metrics(task_id,stage,epoch,batch,values_json) VALUES(?,?,?,?,?) ON CONFLICT(task_id,stage,epoch,batch) DO UPDATE SET values_json=excluded.values_json",{task,type,e.value("epoch").toInt(),e.value("batch").toInt(),json(e.value(type=="train_batch"?"losses":"metrics"))});
    if(type=="frame"){
        const auto index=e.value("index").toInt();if(index<1)fail("非法帧编号");
        auto stage=e.value("stage").toString("inference");
        sql(db_,"INSERT INTO inference_frames(task_id,stage,frame_index,source,image_path,width,height,inference_ms,end_to_end_ms) VALUES(?,?,?,?,?,?,?,?,?) ON CONFLICT(task_id,stage,frame_index) DO UPDATE SET image_path=excluded.image_path,inference_ms=excluded.inference_ms,end_to_end_ms=excluded.end_to_end_ms",
            {task,stage,index,e.value("source").toString(),asset(e.value("image").toString()),e.value("width").toInt(),e.value("height").toInt(),e.value("inference_ms").toDouble(),e.value("end_to_end_ms").toDouble()});
        auto q=sql(db_,"SELECT id FROM inference_frames WHERE task_id=? AND stage=? AND frame_index=?",{task,stage,index});q.next();auto frame=q.value(0).toLongLong();sql(db_,"DELETE FROM detections WHERE frame_id=?",{frame});
        for(const auto &v:e.value("detections").toArray()){auto d=v.toObject();auto b=d.value("xyxy").toArray();auto confidence=d.value("confidence").toDouble(-1);
            if(b.size()!=4||!std::isfinite(confidence)||confidence<0||confidence>1)fail("非法检测结果");
            for(const auto &x:b)if(!x.isDouble()||!std::isfinite(x.toDouble()))fail("非法检测坐标");
            if(b[2].toDouble()<b[0].toDouble()||b[3].toDouble()<b[1].toDouble())fail("检测框坐标顺序错误");
            sql(db_,"INSERT INTO detections(frame_id,class_id,label,confidence,x1,y1,x2,y2) VALUES(?,?,?,?,?,?,?,?)",{frame,d.value("class_id").toInt(),d.value("label").toString(),confidence,b[0].toDouble(),b[1].toDouble(),b[2].toDouble(),b[3].toDouble()});
        }
    }
    if(type=="quantization_report")sql(db_,"INSERT INTO quantization_reports(task_id,report_json) VALUES(?,?) ON CONFLICT(task_id) DO UPDATE SET report_json=excluded.report_json",{task,json(e)});
    if(type=="artifact"&&e.value("kind")=="int8_model"){
        model(e.value("fp32").toString(),task,t.value(1).toLongLong());auto m=model(e.value("path").toString(),task,t.value(1).toLongLong());
        if(m)sql(db_,"UPDATE tasks SET output_model_id=? WHERE id=?",{m,task});
    }
    if(type=="error"||type=="protocol_error")sql(db_,"UPDATE tasks SET error=? WHERE id=?",{e.value("message").toString(),task});
    if(type=="done"){
        auto output=e.value("best").toString(e.value("int8_model").toString());auto m=output.isEmpty()?qint64(0):model(output,task,t.value(1).toLongLong());
        // Keep both best and last checkpoints; output_model_id identifies the selected model.
        if(e.contains("last"))model(e.value("last").toString(),task,t.value(1).toLongLong());
        sql(db_,"UPDATE tasks SET output_model_id=?,summary_json=? WHERE id=?",{nullable(m),json(e),task});
    }
    if((type=="model_loaded"||type=="training_parameters")&&t.value(1).isNull()){
        auto parameters=sql(db_,"SELECT parameters_json FROM tasks WHERE id=?",{task});parameters.next();
        auto p=object(parameters.value(0).toString().toUtf8());auto m=model(p.value("model").toString());if(m)sql(db_,"UPDATE tasks SET input_model_id=? WHERE id=?",{m,task});
    }
    tx.commit();
}
void LocalStore::finishTask(qint64 task,bool success,bool stopped,int code){
    if(!task)return;
    Transaction tx(db_);auto status=stopped?"stopped":success?"completed":"failed";
    sql(db_,"UPDATE tasks SET status=CASE WHEN ?='completed' AND error<>'' THEN 'failed' ELSE ? END,exit_code=?,finished_at=CURRENT_TIMESTAMP WHERE id=? AND status='running'",{status,status,code,task});
    sql(db_,"INSERT INTO audit_logs(actor_id,action,entity_id,details) SELECT actor_id,'task_finish',id,? FROM tasks WHERE id=?",{status,task});tx.commit();
}
QJsonArray LocalStore::rows(const QString &view,int limit)const{
    if(!views.contains(view))fail("不允许查询此表");
    limit=qBound(1,limit,2000);
    QString text="SELECT * FROM "+view+" ORDER BY id DESC LIMIT ?";
    if(view=="datasets")text="SELECT d.*,u.name AS uploader FROM datasets d JOIN users u ON u.id=d.uploader_id ORDER BY d.id DESC LIMIT ?";
    if(view=="dataset_versions")text="SELECT v.id,d.name AS dataset,v.dataset_id,v.fingerprint,u.name AS imported_by,a.name AS submitted_by,v.created_at FROM dataset_versions v JOIN datasets d ON d.id=v.dataset_id JOIN users u ON u.id=v.created_by LEFT JOIN users a ON a.id=v.submitted_by ORDER BY v.id DESC LIMIT ?";
    if(view=="tasks")text="SELECT t.id,t.kind,u.name AS operator,t.status,t.version_id,t.input_model_id,t.output_model_id,t.started_at,t.finished_at,t.exit_code,t.error,t.output_path FROM tasks t JOIN users u ON u.id=t.actor_id ORDER BY t.id DESC LIMIT ?";
    auto q=sql(db_,text,{limit});QJsonArray out;while(q.next()){QJsonObject r;auto record=q.record();for(int i=0;i<record.count();++i)r.insert(record.fieldName(i),jsonValue(q.value(i)));out.append(r);}return out;
}
QJsonObject LocalStore::detail(const QString &view,qint64 id)const{
    if(!views.contains(view))fail("不允许查询此表");
    auto q=sql(db_,"SELECT * FROM "+view+" WHERE id=?",{id});QJsonObject r;if(!q.next())return r;
    for(int i=0;i<q.record().count();++i){auto name=q.record().fieldName(i);auto value=q.value(i);if(name.endsWith("_json")){auto d=QJsonDocument::fromJson(value.toString().toUtf8());r.insert(name,d.isArray()?QJsonValue(d.array()):QJsonValue(d.object()));}else r.insert(name,jsonValue(value));}
    if(view=="tasks"){
        for(const auto &table:{"training_metrics","inference_frames","quantization_reports","models"}){
            auto related=sql(db_,"SELECT * FROM "+QString(table)+" WHERE task_id=? ORDER BY id LIMIT 2000",{id});QJsonArray rows;
            while(related.next()){QJsonObject row;for(int i=0;i<related.record().count();++i)row.insert(related.record().fieldName(i),jsonValue(related.value(i)));rows.append(row);}r.insert(table,rows);
        }
        auto counts=sql(db_,"SELECT COUNT(*),COALESCE(SUM((SELECT COUNT(*) FROM detections d WHERE d.frame_id=f.id)),0) FROM inference_frames f WHERE task_id=?",{id});counts.next();r.insert("frame_count",counts.value(0).toInt());r.insert("detection_count",counts.value(1).toInt());
    }return r;
}
