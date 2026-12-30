#include "window.h"
#include "labels.h"
#include <QtTest>
#include <QtWidgets>
#include <QtSql>
#include <QTemporaryDir>

class DatabaseTests:public QObject {
    Q_OBJECT
    static void write(const QString &path,const QByteArray &value){QFile f(path);if(!f.open(QIODevice::WriteOnly))throw std::runtime_error("test fixture write failed");f.write(value);}
    static QString picture(const QString &root,const QString &name="image.png"){
        auto path=root+"/"+name;QImage image(100,80,QImage::Format_RGB32);image.fill(Qt::white);if(!image.save(path))throw std::runtime_error("test fixture image failed");return path;
    }
    static qint64 count(LocalStore &store,const QString &table){QSqlQuery q(store.connection());q.exec("SELECT COUNT(*) FROM "+table);q.next();return q.value(0).toLongLong();}
private slots:
    void schemaUsersAndLock(){
        QTemporaryDir tmp;LocalStore store(tmp.path());auto a=store.user("上传者甲");QCOMPARE(store.user("上传者甲"),a);
        store.user("x'); DROP TABLE users;--");QCOMPARE(count(store,"users"),3);
        QSqlQuery q(store.connection());QVERIFY(q.exec("PRAGMA foreign_keys"));QVERIFY(q.next());QCOMPARE(q.value(0).toInt(),1);
        QVERIFY_EXCEPTION_THROWN(store.user("  "),std::runtime_error);
        QVERIFY_EXCEPTION_THROWN(LocalStore another(tmp.path()),std::runtime_error);
        QVERIFY_EXCEPTION_THROWN(store.rows("users; DROP TABLE users"),std::runtime_error);
    }
    void seededRolesAndWindowChrome(){
        QTemporaryDir tmp;Window window(tmp.path());
        auto admin=window.store->user("admin"),member=window.store->user("实验成员甲");
        QCOMPARE(count(*window.store,"roles"),2);QCOMPARE(count(*window.store,"menus"),10);
        QCOMPARE(window.store->menus(admin).size(),10);QCOMPARE(window.store->menus(member).size(),9);
        QCOMPARE(window.store->roleNames(admin),QString("管理员"));
        QCOMPARE(window.store->roleNames(member),QString("实验成员"));
        QVERIFY(window.findChild<QMenuBar*>("mainMenuBar"));QVERIFY(window.findChild<QToolBar*>("mainToolBar"));
        QVERIFY(window.findChild<QStatusBar*>("mainStatusBar"));QVERIFY(window.findChild<QLabel*>("copyrightLabel")->text().contains("2026"));
        window.databasePanel->users->setCurrentText("admin");window.databasePanel->actor();
        auto *train=window.findChild<QAction*>("menu_training");QVERIFY(train);train->trigger();QCOMPARE(window.tabs->currentWidget(),window.training);
        auto *roles=window.findChild<QAction*>("system_roles");QVERIFY(roles);roles->trigger();
        QCOMPARE(window.tabs->currentWidget(),window.databasePanel);QCOMPARE(window.databasePanel->view->currentData().toString(),QString("roles"));
        QCOMPARE(window.databasePanel->table->rowCount(),2);
        window.databasePanel->users->setCurrentText("实验成员甲");window.databasePanel->actor();
        QVERIFY(!window.findChild<QAction*>("system_roles"));QVERIFY(window.findChild<QAction*>("menu_training"));
        auto *about=window.findChild<QAction*>("actionAbout");QVERIFY(about);about->trigger();
        auto *dialog=window.findChild<QDialog*>("aboutDialog");QVERIFY(dialog);dialog->close();
        QSqlQuery q(window.store->connection());QVERIFY(q.exec("PRAGMA foreign_key_check"));QVERIFY(!q.next());
    }
    void immutableDatasetVersionsAndAuthors(){
        QTemporaryDir tmp;auto folder=tmp.filePath("pictures");QDir().mkpath(folder);auto image=picture(folder);QDir().mkpath(folder+"/labels");
        writeLabels(labelPath(image),{QRectF(10,10,20,30)},QSizeF(100,80));
        LocalStore store(tmp.path());auto uploader=store.user("上传者"),editor=store.user("标注提交者");
        auto first=store.importFolder(folder,uploader,false,"课堂测试");QCOMPARE(store.importFolder(folder,editor),first);
        auto original=store.rows("dataset_images").first().toObject();QVERIFY(QFileInfo::exists(tmp.path()+"/"+original.value("asset_path").toString()));
        QVERIFY(store.detail("dataset_versions",first).value("submitted_by").isNull());
        writeLabels(labelPath(image),{QRectF(15,10,25,30)},QSizeF(100,80));
        auto next=store.importFolder(folder,editor,true);QVERIFY(next!=first);QCOMPARE(count(store,"dataset_versions"),2);
        QCOMPARE(store.detail("dataset_versions",next).value("submitted_by").toInteger(),editor);
        QCOMPARE(store.rows("datasets").first().toObject().value("uploader").toString(),QString("上传者"));
        QFile::remove(image);QVERIFY(QFileInfo::exists(tmp.path()+"/"+original.value("asset_path").toString()));QCOMPARE(count(store,"annotations"),2);
    }
    void invalidImportRollsBack(){
        QTemporaryDir tmp;auto folder=tmp.filePath("pictures");QDir().mkpath(folder);auto a=picture(folder,"a.png"),b=picture(folder,"b.png");
        QDir().mkpath(folder+"/labels");writeLabels(labelPath(a),{QRectF(10,10,20,30)},QSizeF(100,80));write(labelPath(b),"0 nan .5 .2 .2");
        LocalStore store(tmp.path());auto actor=store.user("test");QVERIFY_EXCEPTION_THROWN(store.importFolder(folder,actor),std::runtime_error);
        QCOMPARE(count(store,"datasets"),0);QCOMPARE(count(store,"dataset_versions"),0);QCOMPARE(count(store,"dataset_images"),0);QCOMPARE(count(store,"annotations"),0);
    }
    void metricsModelsAndReports(){
        QTemporaryDir tmp;LocalStore store(tmp.path());auto actor=store.user("trainer");auto initial=tmp.filePath("initial.pt"),best=tmp.filePath("best.pt");write(initial,"input checkpoint fixture");write(best,"output checkpoint fixture");
        auto task=store.beginTask("training",actor,{{"model",initial},{"epochs",2}},"runs/train");
        for(double value:{.2,.7})store.event(task,{{"event","train_epoch"},{"epoch",1},{"metrics",QJsonObject{{"metrics/mAP50(B)",value}}}});
        QCOMPARE(count(store,"training_metrics"),1);QVERIFY(store.rows("training_metrics").first().toObject().value("values_json").toString().contains("0.7"));
        store.event(task,{{"event","done"},{"best",best}});store.finishTask(task,true,false);
        auto detail=store.detail("tasks",task);QCOMPARE(detail.value("status").toString(),QString("completed"));QVERIFY(!detail.value("input_model_id").isNull());QVERIFY(!detail.value("output_model_id").isNull());QCOMPARE(count(store,"models"),2);
        auto quant=store.beginTask("quantization",actor,{{"model",best}},"runs/int8");store.event(quant,{{"event","quantization_report"},{"int8_bytes",3000},{"fp32_bytes",10000}});store.finishTask(quant,false,true,130);QCOMPARE(count(store,"quantization_reports"),1);QCOMPARE(store.detail("tasks",quant).value("status").toString(),QString("stopped"));
    }
    void detectionIdempotencyAndRollback(){
        QTemporaryDir tmp;LocalStore store(tmp.path());auto actor=store.user("tester");auto task=store.beginTask("inference",actor,{},"run");auto image=picture(tmp.path());
        QJsonObject detection{{"label","bottle"},{"class_id",0},{"confidence",.8},{"xyxy",QJsonArray{10,10,30,40}}};
        QJsonObject e{{"event","frame"},{"index",1},{"stage","inference"},{"source","fixture"},{"image",image},{"width",100},{"height",80},{"inference_ms",2.5},{"detections",QJsonArray{detection}}};
        store.event(task,e);store.event(task,e);QCOMPARE(count(store,"inference_frames"),1);QCOMPARE(count(store,"detections"),1);
        auto invalid=e;invalid.insert("index",2);detection.insert("confidence",1.8);invalid.insert("detections",QJsonArray{detection});QVERIFY_EXCEPTION_THROWN(store.event(task,invalid),std::runtime_error);
        QCOMPARE(count(store,"inference_frames"),1);QCOMPARE(count(store,"detections"),1);
        auto detail=store.detail("tasks",task);QCOMPARE(detail.value("frame_count").toInt(),1);QCOMPARE(detail.value("detection_count").toInt(),1);
    }
    void recoverInterruptedTask(){
        QTemporaryDir tmp;qint64 task;
        {LocalStore store(tmp.path());task=store.beginTask("training",store.user("user"),{},"run");}
        {LocalStore store(tmp.path());QCOMPARE(store.detail("tasks",task).value("status").toString(),QString("interrupted"));QVERIFY(!store.detail("tasks",task).value("finished_at").isNull());}
    }
    void guiProcessPersistsResults(){
        QTemporaryDir tmp;auto image=picture(tmp.path());Window window(tmp.path());window.databasePanel->users->setCurrentText("界面操作者");
        auto *panel=window.inference;panel->run=tmp.filePath("run");QSignalSpy done(panel,&TaskPanel::completed);
        QString program=qEnvironmentVariable("BOTTLE_TEST_PYTHON");QVERIFY(!program.isEmpty());
        const auto code=R"(import json,sys
for e in [{'event':'frame','index':1,'stage':'inference','source':'fixture','image':sys.argv[1],'width':100,'height':80,'detections':[{'label':'bottle','class_id':0,'confidence':.85,'xyxy':[10,10,30,40]}]}, {'event':'done','frames':1,'detections':1}]:
 e['protocol']=1;print('@@BOTTLE_EVENT@@'+json.dumps(e),flush=True)
)";
        panel->startCommand(program,{"-u","-c",code,image});QTRY_COMPARE_WITH_TIMEOUT(done.count(),1,10000);QVERIFY(done.first()[0].toBool());
        auto tasks=window.store->rows("tasks");QCOMPARE(tasks.size(),1);auto row=tasks.first().toObject();QCOMPARE(row.value("operator").toString(),QString("界面操作者"));QCOMPARE(row.value("status").toString(),QString("completed"));QCOMPARE(count(*window.store,"detections"),1);
        window.databasePanel->view->setCurrentIndex(window.databasePanel->view->findData("tasks"));window.databasePanel->refresh();QCOMPARE(window.databasePanel->table->rowCount(),1);window.databasePanel->table->selectRow(0);QVERIFY(window.databasePanel->details->toPlainText().contains("detection_count"));
    }
};
QTEST_MAIN(DatabaseTests)
#include "database_tests.moc"
