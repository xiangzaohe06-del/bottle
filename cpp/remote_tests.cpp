#include "window.h"
#include "labels.h"
#include <QtTest>
#include <QtWidgets>
#include <QtNetwork>
#include <QTemporaryDir>
#include <QSettings>

struct Answer {QJsonValue value;QString error;bool done=false;};
class RemoteTests:public QObject {
    Q_OBJECT
    std::unique_ptr<QTemporaryDir> temp_;
    std::unique_ptr<Window> window_;
    QProcess serverProcess_;
    QString base_,credential_,project_;
    Answer call(RemoteApi *api,const QByteArray &method,const QString &path,const QJsonValue &body={}){
        Answer answer;QEventLoop loop;QTimer timer;timer.setSingleShot(true);connect(&timer,&QTimer::timeout,&loop,&QEventLoop::quit);
        api->request(method,path,body,[&](const QJsonValue &v,const QString &e){answer={v,e,true};loop.quit();});timer.start(10000);if(!answer.done)loop.exec();if(!answer.done)answer.error="Test request timeout";return answer;
    }
    bool ready(){QNetworkAccessManager manager;auto *reply=manager.get(QNetworkRequest(QUrl(base_+"/health")));QEventLoop loop;QTimer timer;timer.setSingleShot(true);connect(reply,&QNetworkReply::finished,&loop,&QEventLoop::quit);connect(&timer,&QTimer::timeout,&loop,&QEventLoop::quit);timer.start(500);loop.exec();auto result=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()==200;reply->abort();return result;}
    void login(){
        auto *p=window_->remote;QVERIFY(window_->setDeploymentMode(1));p->server->setText(base_);p->username->setText("admin");p->password->setText(credential_);QSignalSpy spy(p,&RemotePanel::loggedIn);p->login();QTRY_COMPARE_WITH_TIMEOUT(spy.count(),1,10000);QVERIFY(p->api->authenticated());
    }
    void fixtureDataset(){
        auto *p=window_->remote;QSignalSpy op(p,&RemotePanel::operationFinished);p->createDataset("Qt test dataset");QTRY_COMPARE_WITH_TIMEOUT(op.count(),1,10000);QVERIFY(op.first()[0].toBool());
        QStringList files;
        for(auto split:{"train","val"}){auto folder=temp_->path()+"/sample/images/"+split;QDir().mkpath(folder);auto path=folder+"/a.png";QImage image(100,80,QImage::Format_RGB32);image.fill(QString(split)=="train"?Qt::red:Qt::blue);QVERIFY(image.save(path));writeLabels(labelPath(path),{QRectF(10,10,30,40)},QSizeF(100,80));files.append(path);}
        op.clear();p->uploadImages(files,"",true);QTRY_VERIFY_WITH_TIMEOUT(op.count()>0,10000);QVERIFY(op.last()[0].toBool());QTRY_COMPARE_WITH_TIMEOUT(p->images->rowCount(),2,10000);
    }
    qint64 uploadModel(const QString &path){
        Answer a;QEventLoop loop;QTimer timer;timer.setSingleShot(true);connect(&timer,&QTimer::timeout,&loop,&QEventLoop::quit);window_->remote->api->upload("/api/models",path,[&](const QJsonValue &v,const QString &e){a={v,e,true};loop.quit();});timer.start(20000);if(!a.done)loop.exec();if(!a.done||!a.error.isEmpty())return 0;
        auto id=a.value.toObject().value("id").toInteger();window_->remote->refresh();return id;
    }
private slots:
    void initTestCase(){project_=qEnvironmentVariable("BOTTLE_TEST_ROOT");QVERIFY(QFileInfo::exists(project_+"/server/app.py"));QVERIFY(!qEnvironmentVariable("BOTTLE_TEST_PYTHON").isEmpty());int font=QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR","C:/Windows")+"/Fonts/msyh.ttc");auto fonts=QFontDatabase::applicationFontFamilies(font);if(!fonts.isEmpty())QApplication::setFont(QFont(fonts.first(),10));}
    void init(){
        temp_=std::make_unique<QTemporaryDir>();QVERIFY(temp_->isValid());auto root=temp_->path()+"/client";QDir().mkpath(root);
        QTcpServer port;QVERIFY(port.listen(QHostAddress::LocalHost,0));auto number=port.serverPort();port.close();base_=QString("http://127.0.0.1:%1").arg(number);credential_=QUuid::createUuid().toString(QUuid::Id128);
        serverProcess_.setWorkingDirectory(project_);serverProcess_.setProcessChannelMode(QProcess::MergedChannels);serverProcess_.start(qEnvironmentVariable("BOTTLE_TEST_PYTHON"),{"-u",project_+"/scripts/qt_server_fixture.py"});QVERIFY(serverProcess_.waitForStarted(5000));
        bool real=QByteArray(QTest::currentTestFunction())=="realRemotePipeline"&&qEnvironmentVariableIsSet("BOTTLE_REMOTE_ML_SMOKE");
        serverProcess_.write(QJsonDocument(QJsonObject{{"data",temp_->path()+"/service"},{"port",int(number)},{"credential",credential_},{"worker",real}}).toJson(QJsonDocument::Compact)+"\n");serverProcess_.closeWriteChannel();
        QTRY_VERIFY_WITH_TIMEOUT(ready(),10000);window_=std::make_unique<Window>(root);window_->resize(1400,960);window_->show();
    }
    void cleanup(){
        if(window_){window_->remote->logout();window_.reset();}
        if(serverProcess_.state()!=QProcess::NotRunning){
#ifdef Q_OS_WIN
            QProcess killer;killer.start(qEnvironmentVariable("SystemRoot")+"/System32/taskkill.exe",{"/PID",QString::number(serverProcess_.processId()),"/T","/F"});killer.waitForFinished(10000);
#else
            serverProcess_.terminate();
#endif
            if(!serverProcess_.waitForFinished(5000)){serverProcess_.kill();serverProcess_.waitForFinished();}
        }temp_.reset();
    }
    void studioNavigation(){
        auto *navigation=window_->findChild<QListWidget*>("studioNavigation");QVERIFY(navigation);QCOMPARE(navigation->count(),6);
        for(int page=0;page<6;++page){navigation->setCurrentRow(page);QCOMPARE(window_->tabs->currentIndex(),page);}
        login();QCOMPARE(navigation->count(),3);QVERIFY(!window_->remote->server->isVisible());
        for(int page=0;page<3;++page){navigation->setCurrentRow(page);QCOMPARE(window_->remote->pages->currentIndex(),page);}
        navigation->setCurrentRow(1);QTest::qWait(60);
        auto *result=window_->remote->result;QVERIFY(result->isVisible());QVERIFY(result->height()>=140);
        auto bottom=result->mapTo(window_.get(),QPoint(0,result->height())).y();QVERIFY2(bottom<=window_->height(),qPrintable(QString("Result bottom %1, window %2, content %3, minimum %4").arg(bottom).arg(window_->height()).arg(window_->deploymentStack->height()).arg(window_->deploymentStack->minimumHeight())));
        QString folder=project_+"/evidence/studio_layout";QDir().mkpath(folder);window_->grab().save(folder+"/remote_jobs.png");
        window_->remote->logout();QVERIFY(window_->remote->server->isVisible());QVERIFY(!window_->remote->pages->isVisible());
        QVERIFY(window_->setDeploymentMode(0));QCOMPARE(navigation->count(),6);
    }
    void urlsAndCredentialMemory(){
        QVERIFY(RemoteApi::validateServer("http://127.0.0.1:8000").isEmpty());QVERIFY(RemoteApi::validateServer("https://example.com").isEmpty());
        QVERIFY(!RemoteApi::validateServer("http://example.com").isEmpty());QVERIFY(RemoteApi::validateServer("http://example.com",true).isEmpty());QVERIFY(!RemoteApi::validateServer("https://example.com?token=demo").isEmpty());QVERIFY(!RemoteApi::validateServer("https://example.com/api").isEmpty());
        login();auto *p=window_->remote;QVERIFY(p->password->text().isEmpty());QVERIFY(window_->setDeploymentMode(0));QVERIFY(!p->api->authenticated());QCOMPARE(window_->deploymentStack->currentIndex(),0);
        QSettings config(window_->store->root()+"/storage/client.ini",QSettings::IniFormat);QVERIFY(!config.allKeys().contains("password"));QVERIFY(!config.allKeys().contains("token"));QCOMPARE(config.value("server").toString(),base_);QCOMPARE(config.value("mode").toInt(),0);
        QFile f(config.fileName());QVERIFY(f.open(QIODevice::ReadOnly));auto contents=f.readAll();QVERIFY(!contents.contains(credential_.toUtf8()));QVERIFY(!contents.contains("access_token"));
    }
    void uploadAndAnnotationRoundTrip(){
        login();fixtureDataset();auto *p=window_->remote;auto image=p->images->item(0,0)->data(Qt::UserRole).toLongLong();QSignalSpy checkout(p,&RemotePanel::annotationCheckedOut);p->checkout(image);QTRY_COMPARE_WITH_TIMEOUT(checkout.count(),1,10000);QVERIFY(QFileInfo::exists(p->annotationJson()));
        QSignalSpy saved(p,&RemotePanel::annotationSaved);p->submitAnnotation();QTRY_COMPARE_WITH_TIMEOUT(saved.count(),1,10000);auto history=call(p->api,"GET",QString("/api/images/%1/annotations").arg(image));QVERIFY2(history.error.isEmpty(),qPrintable(history.error));QCOMPARE(history.value.toArray().first().toObject().value("revision").toInt(),2);
        QCOMPARE(window_->store->rows("datasets").size(),0);QCOMPARE(window_->store->rows("tasks").size(),0);
    }
    void savedModeRestoresWithoutCredentials(){
        login();auto root=window_->store->root();window_->remote->logout();window_.reset();window_=std::make_unique<Window>(root);
        QCOMPARE(window_->deploymentStack->currentIndex(),1);QCOMPARE(window_->remote->server->text(),base_);QVERIFY(!window_->remote->api->authenticated());QVERIFY(window_->remote->username->text().isEmpty());QVERIFY(window_->remote->password->text().isEmpty());
    }
    void localJobBlocksModeSwitch(){
        QSignalSpy finished(window_->training,&Training::completed);window_->training->startCommand(qEnvironmentVariable("BOTTLE_TEST_PYTHON"),{"-u","-c","import time;time.sleep(20)"});QTRY_VERIFY_WITH_TIMEOUT(window_->training->running(),3000);
        QVERIFY(!window_->setDeploymentMode(1));QCOMPARE(window_->deploymentStack->currentIndex(),0);window_->training->stop();QTRY_COMPARE_WITH_TIMEOUT(finished.count(),1,10000);QVERIFY(finished.first()[2].toBool());QVERIFY(window_->setDeploymentMode(1));
    }
    void annotationCacheCanBeRestored(){
        login();fixtureDataset();auto *p=window_->remote;auto image=p->images->item(0,0)->data(Qt::UserRole).toLongLong();QSignalSpy checked(p,&RemotePanel::annotationCheckedOut);p->checkout(image);QTRY_COMPARE_WITH_TIMEOUT(checked.count(),1,10000);auto path=p->annotationJson();auto state=QFileInfo(path).absolutePath()+"/remote_state.json";
        p->releaseAnnotation();QTRY_VERIFY_WITH_TIMEOUT(!p->hasPendingAnnotation(),10000);p->logout();login();p->restoreAnnotation(state);QTRY_VERIFY_WITH_TIMEOUT(p->annotationState->text().contains("已续期"),10000);QCOMPARE(p->annotationJson(),path);
        QSignalSpy saved(p,&RemotePanel::annotationSaved);p->submitAnnotation();QTRY_COMPARE_WITH_TIMEOUT(saved.count(),1,10000);
    }
    void labelmeExitTriggersRemoteUpload(){
        login();fixtureDataset();auto *p=window_->remote;auto image=p->images->item(0,0)->data(Qt::UserRole).toLongLong();QSignalSpy checked(p,&RemotePanel::annotationCheckedOut);p->checkout(image);QTRY_COMPARE_WITH_TIMEOUT(checked.count(),1,10000);
        auto folder=window_->store->root()+"/labelme";QDir().mkpath(folder);QFile script(folder+"/__main__.py");QVERIFY(script.open(QIODevice::WriteOnly));script.write("from pathlib import Path\nimport sys,json\np=next(Path(sys.argv[1]).glob('[0-9]*.json'))\nv=json.loads(p.read_text());v['shapes'][0]['points']=[[12,12],[42,52]]\np.write_text(json.dumps(v))\n");script.close();p->labelmePython->setText(qEnvironmentVariable("BOTTLE_TEST_PYTHON"));QSignalSpy saved(p,&RemotePanel::annotationSaved);p->launchLabelme();QTRY_COMPARE_WITH_TIMEOUT(saved.count(),1,10000);
        auto history=call(p->api,"GET",QString("/api/images/%1/annotations").arg(image));QVERIFY(history.error.isEmpty());QCOMPARE(history.value.toArray().first().toObject().value("boxes").toArray().first().toArray()[0].toInt(),12);
    }
    void redirectsAreNotFollowed(){
        QTcpServer redirect;QVERIFY(redirect.listen(QHostAddress::LocalHost,0));int connections=0;
        connect(&redirect,&QTcpServer::newConnection,this,[&]{++connections;auto *socket=redirect.nextPendingConnection();connect(socket,&QTcpSocket::readyRead,socket,[socket,this]{socket->readAll();socket->write("HTTP/1.1 302 Found\r\nLocation: "+(base_+"/api/users").toUtf8()+"\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");socket->disconnectFromHost();});connect(socket,&QTcpSocket::disconnected,socket,&QObject::deleteLater);});
        RemoteApi api;QVERIFY(api.configure(QString("http://127.0.0.1:%1").arg(redirect.serverPort())));auto result=call(&api,"GET","/api/categories");QVERIFY(result.error.contains("重定向"));QCOMPARE(connections,1);
    }
    void conflictKeepsLocalCache(){
        login();fixtureDataset();auto *p=window_->remote;auto image=p->images->item(0,0)->data(Qt::UserRole).toLongLong();QSignalSpy checked(p,&RemotePanel::annotationCheckedOut);p->checkout(image);QTRY_COMPARE_WITH_TIMEOUT(checked.count(),1,10000);auto path=p->annotationJson();QFile file(path);QVERIFY(file.open(QIODevice::ReadOnly));auto original=file.readAll();file.close();
        QVERIFY(call(p->api,"DELETE",QString("/api/images/%1/claim").arg(image)).error.isEmpty());QVERIFY(call(p->api,"POST",QString("/api/images/%1/claim").arg(image)).error.isEmpty());auto changed=call(p->api,"PUT",QString("/api/images/%1/annotation").arg(image),QJsonObject{{"expected_revision",1},{"shapes",QJsonArray{}}});QVERIFY(changed.error.isEmpty());
        QSignalSpy op(p,&RemotePanel::operationFinished);p->submitAnnotation();QTRY_VERIFY_WITH_TIMEOUT(op.count()>0,10000);QVERIFY(!op.last()[0].toBool());QVERIFY(p->status->text().contains("409"));QVERIFY(QFileInfo::exists(path));QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(file.readAll(),original);
    }
    void remoteJobSurvivesLogoutAndCanReattach(){
        login();fixtureDataset();auto *p=window_->remote;auto weights=temp_->filePath("fixture.pt");QFile f(weights);QVERIFY(f.open(QIODevice::WriteOnly));f.write("trusted placeholder, not executed");f.close();auto model=uploadModel(weights);QVERIFY(model>0);QTRY_VERIFY_WITH_TIMEOUT(p->model->findData(model)>=0,10000);p->model->setCurrentIndex(p->model->findData(model));p->kind->setCurrentIndex(1);
        QSignalSpy submitted(p,&RemotePanel::jobSubmitted);p->submitJob();QTRY_COMPARE_WITH_TIMEOUT(submitted.count(),1,10000);auto job=submitted.first()[0].toLongLong();p->logout();QVERIFY(!p->api->authenticated());login();auto value=call(p->api,"GET",QString("/api/jobs/%1").arg(job));QCOMPARE(value.value.toObject().value("status").toString(),QString("queued"));
        QVERIFY(call(p->api,"POST",QString("/api/jobs/%1/stop").arg(job)).error.isEmpty());QSignalSpy finished(p,&RemotePanel::jobFinished);p->watch(job);QTRY_COMPARE_WITH_TIMEOUT(finished.count(),1,10000);QCOMPARE(finished.first()[1].toString(),QString("stopped"));
    }
    void roleErrorsDoNotInventSuccess(){
        login();auto *p=window_->remote;QVERIFY(call(p->api,"GET","/api/users").error.isEmpty());p->logout();p->username->setText("member");p->password->setText(credential_);QSignalSpy signedIn(p,&RemotePanel::loggedIn);p->login();QTRY_COMPARE_WITH_TIMEOUT(signedIn.count(),1,10000);
        auto f=temp_->filePath("fixture.pt");QFile file(f);QVERIFY(file.open(QIODevice::WriteOnly));file.write("fixture");file.close();QEventLoop loop;QString error;p->api->upload("/api/models",f,[&](const QJsonValue&,const QString &e){error=e;loop.quit();});QTimer::singleShot(10000,&loop,&QEventLoop::quit);loop.exec();QVERIFY(error.contains("403"));QVERIFY(p->api->authenticated());
    }
    void realRemotePipeline(){
        if(!qEnvironmentVariableIsSet("BOTTLE_REMOTE_ML_SMOKE"))QSKIP("Enable BOTTLE_REMOTE_ML_SMOKE to run actual CPU training/INT8 jobs");
        login();auto *p=window_->remote;QSignalSpy op(p,&RemotePanel::operationFinished);p->createDataset("Qt real bottle demo");QTRY_VERIFY_WITH_TIMEOUT(op.count()>0,10000);QVERIFY(op.last()[0].toBool());QStringList files;for(auto split:{"train","val"})for(auto entry:QDir(project_+"/datasets/bottle/images/"+split).entryInfoList(QDir::Files,QDir::Name))if(QStringList{"jpg","jpeg","png","bmp"}.contains(entry.suffix().toLower()))files.append(entry.absoluteFilePath());
        QCOMPARE(files.size(),6);op.clear();p->uploadImages(files,"",true);QTRY_VERIFY_WITH_TIMEOUT(op.count()>0,20000);QVERIFY(op.last()[0].toBool());auto initial=uploadModel(project_+"/models/yolo11n.pt");QVERIFY(initial>0);QTRY_VERIFY_WITH_TIMEOUT(p->model->findData(initial)>=0,10000);
        QString folder=project_+"/evidence/qt_remote_"+QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss");QDir().mkpath(folder);QJsonArray outcomes;auto input=initial;
        for(const auto &kind:{"training","inference","quantization","int8_inference"}){
            p->refresh();QTRY_VERIFY_WITH_TIMEOUT(p->model->findData(input)>=0,10000);p->model->setCurrentIndex(p->model->findData(input));p->kind->setCurrentIndex(p->kind->findData(kind));p->samples->setValue(5);QSignalSpy finish(p,&RemotePanel::jobFinished);QSignalSpy submitted(p,&RemotePanel::jobSubmitted);QSignalSpy displayed(p,&RemotePanel::imageDisplayed);
            p->submitJob();QTRY_COMPARE_WITH_TIMEOUT(submitted.count(),1,10000);QTRY_COMPARE_WITH_TIMEOUT(finish.count(),1,180000);QCOMPARE(finish.first()[1].toString(),QString("completed"));QVERIFY2(displayed.count()>0,qPrintable(p->log->toPlainText().right(1000)));if(QString(kind)=="training")QVERIFY(p->metrics->rowCount()>0);
            auto job=submitted.first()[0].toLongLong();auto answer=call(p->api,"GET",QString("/api/jobs/%1").arg(job));QVERIFY(answer.error.isEmpty());auto result=answer.value.toObject();outcomes.append(result);if(QString(kind)=="training"||QString(kind)=="quantization")input=result.value("summary").toObject().value("model_id").toInteger();
            window_->grab().save(folder+"/"+kind+".png");
        }
        QFile report(folder+"/result.json");QVERIFY(report.open(QIODevice::WriteOnly));report.write(QJsonDocument(QJsonObject{{"status","passed"},{"tasks",outcomes},{"local_business_tasks",window_->store->rows("tasks").size()},{"polling_transport",true}}).toJson());report.close();QFile latest(project_+"/evidence/qt_remote_latest.txt");QVERIFY(latest.open(QIODevice::WriteOnly));latest.write(folder.toUtf8());
        QCOMPARE(window_->store->rows("tasks").size(),0);QCOMPARE(window_->store->rows("datasets").size(),0);
    }
};
QTEST_MAIN(RemoteTests)
#include "remote_tests.moc"
