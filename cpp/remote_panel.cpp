#include "remote_panel.h"
#include "labels.h"
#include "ui_theme.h"
#include <QtWidgets>
#include <QJsonDocument>
#include <QJsonArray>
#include <QSettings>
#include <QCryptographicHash>
#include <QSaveFile>
#include <QStandardPaths>
#include <memory>

namespace {
bool save(const QString &path,const QByteArray &data){QDir().mkpath(QFileInfo(path).absolutePath());QSaveFile f(path);return f.open(QIODevice::WriteOnly)&&f.write(data)==data.size()&&f.commit();}
QSpinBox *number(int minimum,int maximum,int value,int step=1){auto *s=new QSpinBox;s->setRange(minimum,maximum);s->setValue(value);s->setSingleStep(step);return s;}
void row(QTableWidget *table,const QStringList &values,qint64 id){auto r=table->rowCount();table->insertRow(r);for(int c=0;c<values.size();++c){auto *item=new QTableWidgetItem(values[c]);item->setData(Qt::UserRole,id);table->setItem(r,c,item);}}
QTableWidget *grid(const QStringList &headers){auto *t=new QTableWidget(0,headers.size());t->setHorizontalHeaderLabels(headers);t->setEditTriggers(QAbstractItemView::NoEditTriggers);t->setSelectionBehavior(QAbstractItemView::SelectRows);t->setSelectionMode(QAbstractItemView::SingleSelection);t->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);return t;}
qint64 selected(QTableWidget *t){return t->currentRow()<0?0:t->item(t->currentRow(),0)->data(Qt::UserRole).toLongLong();}
QString id(const QJsonObject &r,const QString &key="id"){return QString::number(r.value(key).toInteger());}
}

RemotePanel::RemotePanel(const QString &root,QWidget *parent):QWidget(parent),root_(root){
    api=new RemoteApi(this);auto *layout=new QVBoxLayout(this);
    auto *connection=new QHBoxLayout;server=new QLineEdit;server->setPlaceholderText("https://服务器地址");server->setMinimumWidth(230);
    username=new QLineEdit;username->setPlaceholderText("用户名");username->setMaximumWidth(150);
    password=new QLineEdit;password->setEchoMode(QLineEdit::Password);password->setPlaceholderText("密码（不保存）");password->setMaximumWidth(180);
    login_=new QPushButton("登录服务器");logout_=new QPushButton("退出登录");StudioTheme::quiet(logout_);
    auto *connectionBar=new QHBoxLayout;auto *connectionLabel=new QLabel("连接服务器");connectionLabel->setProperty("role","hint");connectionBar->addWidget(connectionLabel);connectionBar->addStretch();auto *settingsButton=new QPushButton("连接设置");StudioTheme::quiet(settingsButton);connectionBar->addWidget(settingsButton);connectionBar->addWidget(logout_);layout->addLayout(connectionBar);
    connectionCard_=new QFrame;connectionCard_->setObjectName("connectionCard");auto *connectionLayout=new QVBoxLayout(connectionCard_);connectionLayout->setContentsMargins(16,14,16,12);connectionLayout->setSpacing(9);
    connection->addWidget(new QLabel("地址"));connection->addWidget(server,1);connection->addWidget(username);connection->addWidget(password);connection->addWidget(login_);connectionLayout->addLayout(connection);
    allowHttp=new QCheckBox("允许 HTTP（仅可信局域网测试；本机连接无需勾选）");connectionLayout->addWidget(allowHttp);layout->addWidget(connectionCard_);connect(settingsButton,&QPushButton::clicked,this,[this]{connectionCard_->setVisible(!connectionCard_->isVisible());});
    QSettings settings(root_+"/storage/client.ini",QSettings::IniFormat);server->setText(settings.value("server","http://127.0.0.1:8000").toString());allowHttp->setChecked(settings.value("allowHttp",false).toBool());
    status=new QLabel("服务器模式：请登录。服务端计算任务在断线或退出客户端后继续运行。");status->setProperty("role","status");status->setTextFormat(Qt::PlainText);status->setWordWrap(true);layout->addWidget(status);
    pages=new QTabWidget;layout->addWidget(pages,1);
    welcome_=new QWidget;auto *welcomeLayout=new QVBoxLayout(welcome_);welcomeLayout->addStretch(2);auto *welcomeTitle=new QLabel("连接一处工作空间");welcomeTitle->setObjectName("pageTitle");welcomeTitle->setAlignment(Qt::AlignCenter);auto *welcomeText=new QLabel("登录后，管理数据、协作标注，或将计算交给服务器。\n账号与登录凭据仅用于本次会话。");welcomeText->setAlignment(Qt::AlignCenter);welcomeText->setProperty("role","hint");welcomeLayout->addWidget(welcomeTitle);welcomeLayout->addSpacing(12);welcomeLayout->addWidget(welcomeText);welcomeLayout->addStretch(3);layout->addWidget(welcome_,1);
    auto *dataPage=new QWidget;auto *dataLayout=new QVBoxLayout(dataPage);auto *dataBar=new QHBoxLayout;
    dataset=new QComboBox;dataset->setMinimumWidth(230);auto *reload=new QPushButton("刷新服务器记录");auto *create=new QPushButton("新建数据集");auto *upload=new QPushButton("上传图片");auto *uploadYolo=new QPushButton("上传 YOLO 目录");auto *uploadModel=new QPushButton("上传可信模型（管理员）");
    dataBar->addWidget(new QLabel("数据集"));dataBar->addWidget(dataset,1);dataBar->addWidget(reload);dataBar->addWidget(create);dataLayout->addLayout(dataBar);
    auto *uploadBar=new QHBoxLayout;for(auto *b:{upload,uploadYolo,uploadModel})uploadBar->addWidget(b);uploadBar->addStretch();dataLayout->addLayout(uploadBar);
    images=grid({"图片编号","文件名","分区","标注版本","上传者ID","尺寸"});models=grid({"模型编号","名称","格式","INT8","产生任务","上传者ID"});
    auto *dataSplit=new QSplitter(Qt::Vertical);dataSplit->addWidget(images);dataSplit->addWidget(models);dataLayout->addWidget(dataSplit,1);
    auto *modelBar=new QHBoxLayout;auto *useModel=new QPushButton("使用选中模型");auto *downloadModel=new QPushButton("下载选中模型");auto *useImage=new QPushButton("将选中图片用于推理");modelBar->addWidget(useModel);modelBar->addWidget(downloadModel);modelBar->addWidget(useImage);modelBar->addStretch();dataLayout->addLayout(modelBar);
    auto *notice=new QLabel("列表显示最近/前500条。上传 YOLO 目录时读取 images/train、val、test 和对应 labels；上传者与标注提交者均为当前登录用户。远程记录不会写入本机业务库。");notice->setWordWrap(true);dataLayout->addWidget(notice);pages->addTab(dataPage,"服务器数据与模型");
    auto *jobPage=new QWidget;auto *jobLayout=new QVBoxLayout(jobPage);auto *form=new QFormLayout;
    kind=new QComboBox;kind->addItem("训练","training");kind->addItem("PT / ONNX 推理","inference");kind->addItem("INT8 量化与预览","quantization");kind->addItem("INT8 推理","int8_inference");model=new QComboBox;
    auto *typeRow=new QHBoxLayout;typeRow->addWidget(kind);typeRow->addWidget(new QLabel("服务器模型"));typeRow->addWidget(model,1);form->addRow("任务类型",typeRow);
    auto *datasetHint=new QLabel("请先在数据页选择服务器数据集");datasetHint->setTextFormat(Qt::PlainText);form->addRow("当前数据集",datasetHint);connect(dataset,&QComboBox::currentTextChanged,datasetHint,&QLabel::setText);
    sourceIds=new QLineEdit;sourceIds->setPlaceholderText("可选：图片编号，逗号分隔；留空使用所选数据集的 val 图片");form->addRow("推理图片",sourceIds);
    epochs=number(1,500,1);batch=number(1,64,2);imgsz=number(32,2048,160,32);maxFrames=number(1,300,300);samples=number(1,1000,32);device=new QLineEdit("cpu");device->setMaximumWidth(80);
    confidence=new QDoubleSpinBox;confidence->setRange(.001,1);confidence->setValue(.25);confidence->setDecimals(3);iou=new QDoubleSpinBox;iou->setRange(.01,1);iou->setValue(.45);
    auto *params=new QGridLayout;params->setHorizontalSpacing(16);params->setVerticalSpacing(10);int parameterIndex=0;
    for(auto pair:QList<QPair<QString,QWidget*>>{{"轮数",epochs},{"批量",batch},{"尺寸",imgsz},{"最多帧",maxFrames},{"校准张数",samples},{"置信度",confidence},{"IoU",iou},{"设备",device}}){int row=parameterIndex/4,column=(parameterIndex%4)*2;params->addWidget(new QLabel(pair.first),row,column);params->addWidget(pair.second,row,column+1);params->setColumnStretch(column+1,1);++parameterIndex;}form->addRow(params);jobLayout->addLayout(form);
    auto *jobButtons=new QHBoxLayout;submit_=new QPushButton("提交到服务器");stop_=new QPushButton("停止正在查看的任务");auto *reconnect=new QPushButton("重连 / 继续查看");jobButtons->addWidget(submit_);jobButtons->addWidget(stop_);jobButtons->addWidget(reconnect);jobLayout->addLayout(jobButtons);
    jobs=grid({"任务编号","类型","状态","操作者ID","输入模型","创建时间UTC"});jobs->setMaximumHeight(116);jobLayout->addWidget(jobs);
    progress=new QProgressBar;progress->setRange(0,1000);jobLayout->addWidget(progress);summary=new QLabel("选择历史任务或提交新任务；实时事件使用游标轮询，断线后自动重试。");summary->setTextFormat(Qt::PlainText);summary->setWordWrap(true);jobLayout->addWidget(summary);
    result=new ResultImage;metrics=grid({"轮次","box loss","cls loss","Precision","Recall","mAP50","mAP50–95"});detections=grid({"类别","置信度","x1","y1","x2","y2"});resultTabs=new QTabWidget;resultTabs->addTab(metrics,"训练指标");resultTabs->addTab(detections,"检测结果");auto *results=new QSplitter;results->addWidget(result);results->addWidget(resultTabs);results->setStretchFactor(0,3);results->setStretchFactor(1,2);jobLayout->addWidget(results,1);
    log=new QPlainTextEdit;log->setReadOnly(true);log->setMaximumBlockCount(2000);log->setMaximumHeight(115);jobLayout->addWidget(log);StudioTheme::foldLog(jobLayout,log);pages->addTab(jobPage,"远程任务与实时结果");
    auto *annotationPage=new QWidget;auto *annotationLayout=new QVBoxLayout(annotationPage);labelmePython=new QLineEdit(QFileInfo::exists(root_+"/.labelme/Scripts/python.exe")?root_+"/.labelme/Scripts/python.exe":QStandardPaths::findExecutable("python"));annotationLayout->addWidget(new QLabel("本机 LabelMe Python（远程计算不需要此环境，仅标注编辑需要）"));annotationLayout->addWidget(labelmePython);
    auto *annotationButtons=new QHBoxLayout;auto *checkoutButton=new QPushButton("领取数据页选中图片并下载");auto *edit=new QPushButton("用本机 LabelMe 编辑");auto *sync=new QPushButton("上传已保存 JSON");auto *renew=new QPushButton("续期领取");auto *release=new QPushButton("释放并结束本次标注");for(auto *b:{checkoutButton,edit,sync,renew,release})annotationButtons->addWidget(b);annotationLayout->addLayout(annotationButtons);
    annotationState=new QLabel("先在数据页选择图片。领取有效期15分钟，编辑期间每5分钟续期；冲突时保留本机缓存，绝不静默覆盖服务器版本。");annotationState->setTextFormat(Qt::PlainText);annotationState->setWordWrap(true);annotationLayout->addWidget(annotationState);details=new QPlainTextEdit;details->setReadOnly(true);annotationLayout->addWidget(details,1);pages->addTab(annotationPage,"远程 LabelMe 标注");
    auto *restore=new QPushButton("恢复本机标注缓存");annotationButtons->addWidget(restore);connect(restore,&QPushButton::clicked,this,[this]{auto path=QFileDialog::getOpenFileName(this,"选择缓存中的 remote_state.json",cache(),"JSON (*.json)");if(!path.isEmpty())restoreAnnotation(path);});
    authenticatedControls_={pages,logout_};connect(api,&RemoteApi::sessionChanged,this,&RemotePanel::connectionState);connectionState(false);
    connect(login_,&QPushButton::clicked,this,&RemotePanel::login);connect(password,&QLineEdit::returnPressed,this,&RemotePanel::login);connect(logout_,&QPushButton::clicked,this,&RemotePanel::logout);connect(reload,&QPushButton::clicked,this,&RemotePanel::refresh);
    connect(create,&QPushButton::clicked,this,[this]{bool ok=false;auto name=QInputDialog::getText(this,"新建服务器数据集","名称",QLineEdit::Normal,{},&ok);if(ok&&!name.trimmed().isEmpty()){auto description=QInputDialog::getText(this,"数据集描述","来源与说明（可选）");createDataset(name,description);}});
    connect(dataset,&QComboBox::currentIndexChanged,this,[this]{if(api->authenticated())refreshImages();});
    connect(upload,&QPushButton::clicked,this,[this]{auto files=QFileDialog::getOpenFileNames(this,"选择上传图片",root_,"Images (*.jpg *.jpeg *.png *.bmp *.webp)");if(files.isEmpty())return;bool ok;auto split=QInputDialog::getItem(this,"图片分区","选择分区",{"train","val","test"},0,false,&ok);if(ok)uploadImages(files,split);});
    connect(uploadYolo,&QPushButton::clicked,this,[this]{auto folder=QFileDialog::getExistingDirectory(this,"选择标准 YOLO 数据集根目录",root_);if(folder.isEmpty())return;QStringList files;for(const auto &split:{"train","val","test"})for(const auto &file:QDir(folder+"/images/"+split).entryInfoList(QDir::Files,QDir::Name))if(QStringList{"jpg","jpeg","png","bmp"}.contains(file.suffix().toLower()))files.append(file.absoluteFilePath());uploadImages(files,"",true);});
    connect(uploadModel,&QPushButton::clicked,this,[this]{auto file=QFileDialog::getOpenFileName(this,"仅上传可信模型",root_,"Models (*.pt *.onnx)");if(file.isEmpty())return;busy(true);api->upload("/api/models",file,[this](const QJsonValue&,const QString &e){busy(false);if(!e.isEmpty())error(e);else refresh();});});
    connect(useModel,&QPushButton::clicked,this,[this]{auto selectedId=selected(models);auto index=model->findData(selectedId);if(index>=0){model->setCurrentIndex(index);pages->setCurrentIndex(1);}});
    connect(downloadModel,&QPushButton::clicked,this,[this]{auto r=models->currentRow();if(r<0)return;auto fileId=models->item(r,0)->data(Qt::UserRole+1).toLongLong();auto name=models->item(r,1)->text();auto destination=QFileDialog::getSaveFileName(this,"保存模型",QDir(root_).filePath(QFileInfo(name).fileName()));if(destination.isEmpty())return;api->file(fileId,[this,destination](const QByteArray &bytes,const QString &e){if(!e.isEmpty())error(e);else if(!save(destination,bytes))error("无法保存下载模型");else status->setText("模型已下载："+destination);});});
    connect(useImage,&QPushButton::clicked,this,[this]{auto image=selected(images);if(image){sourceIds->setText(QString::number(image));kind->setCurrentIndex(1);pages->setCurrentIndex(1);}});
    connect(submit_,&QPushButton::clicked,this,&RemotePanel::submitJob);connect(stop_,&QPushButton::clicked,this,[this]{if(job_)api->request("POST",QString("/api/jobs/%1/stop").arg(job_),{},[this](const QJsonValue&,const QString &e){if(!e.isEmpty())error(e);else{status->setText("停止请求已发送；等待服务器确认");poll();}});});
    connect(reconnect,&QPushButton::clicked,this,[this]{auto value=selected(jobs);if(value)watch(value);else if(job_){pollTimer_.start();poll();}});connect(jobs,&QTableWidget::itemSelectionChanged,this,[this]{auto value=selected(jobs);if(value)watch(value);});
    auto *inspect=new QPushButton("任务参数 / 数据版本");jobButtons->addWidget(inspect);connect(inspect,&QPushButton::clicked,this,[this]{auto number=job_;if(!number)return;api->request("GET",QString("/api/jobs/%1").arg(number),{},[this,number](const QJsonValue &v,const QString &e){if(!e.isEmpty()){error(e);return;}auto record=v.toObject();api->request("GET",QString("/api/jobs/%1/snapshot").arg(number),{},[this,number,record](const QJsonValue &snapshot,const QString &e){if(!e.isEmpty()){error(e);return;}auto content=record;content.insert("snapshot",snapshot);auto *dialog=new QDialog(this);dialog->setAttribute(Qt::WA_DeleteOnClose);dialog->setWindowTitle(QString("服务器任务 %1").arg(number));dialog->resize(850,650);auto *layout=new QVBoxLayout(dialog);auto *text=new QPlainTextEdit;text->setReadOnly(true);text->setPlainText(QString::fromUtf8(QJsonDocument(content).toJson()));layout->addWidget(text);dialog->show();});});});
    connect(checkoutButton,&QPushButton::clicked,this,[this]{auto image=selected(images);if(image)checkout(image);else error("请先在数据页选择图片");});connect(edit,&QPushButton::clicked,this,&RemotePanel::launchLabelme);connect(sync,&QPushButton::clicked,this,&RemotePanel::submitAnnotation);connect(renew,&QPushButton::clicked,this,&RemotePanel::renewClaim);connect(release,&QPushButton::clicked,this,&RemotePanel::releaseAnnotation);
    pollTimer_.setInterval(700);connect(&pollTimer_,&QTimer::timeout,this,&RemotePanel::poll);claimTimer_.setInterval(300000);connect(&claimTimer_,&QTimer::timeout,this,&RemotePanel::renewClaim);
    connect(&labelme,&QProcess::finished,this,[this](int code,QProcess::ExitStatus s){if(code==0&&s==QProcess::NormalExit)submitAnnotation();else error("LabelMe异常退出，缓存保留；请检查保存情况后手动上传");});connect(&labelme,&QProcess::errorOccurred,this,[this](QProcess::ProcessError e){if(e==QProcess::FailedToStart)error("无法启动 LabelMe，请检查本机 Python 环境和 requirements/labelme.txt");});
}
void RemotePanel::error(const QString &message){status->setText(message);emit operationFinished(false);}
void RemotePanel::busy(bool value){operation_=value;pages->setEnabled(api->authenticated()&&!value);logout_->setEnabled(api->authenticated()&&!value);}
bool RemotePanel::canLeave()const{return !operation_&&labelme.state()==QProcess::NotRunning;}
void RemotePanel::connectionState(bool logged){
    connectionCard_->setVisible(!logged);welcome_->setVisible(!logged);pages->setVisible(logged);
    for(auto *widget:authenticatedControls_){widget->setEnabled(logged);}
    server->setEnabled(!logged);username->setEnabled(!logged);password->setEnabled(!logged);allowHttp->setEnabled(!logged);login_->setEnabled(!logged);
    if(!logged){pollTimer_.stop();claimTimer_.stop();operation_=false;polling_=false;++watchGeneration_;pendingImages_=0;status->setText("未登录 / 会话已结束。服务器任务继续执行，重新登录后可查看历史。");}
}
QString RemotePanel::cache()const{return root_+"/storage/remote_cache/"+QString::fromLatin1(QCryptographicHash::hash(api->base().toUtf8(),QCryptographicHash::Sha256).toHex().left(16))+"/user_"+QString::number(api->user().value("id").toInteger());}
void RemotePanel::login(){
    auto e=RemoteApi::validateServer(server->text(),allowHttp->isChecked());if(!e.isEmpty()){error(e);return;}
    if(annotationImage_&&!annotationServer_.isEmpty()&&QUrl(server->text()).adjusted(QUrl::RemovePath).toString()!=annotationServer_){error("仍有原服务器的标注缓存，请使用原服务器账号处理后再切换地址");return;}
    api->configure(server->text(),allowHttp->isChecked());auto secret=password->text();password->clear();login_->setEnabled(false);status->setText("正在登录…");
    api->login(username->text(),secret,[this](const QJsonValue &user,const QString &e){login_->setEnabled(!api->authenticated());if(!e.isEmpty()){error(e);return;}
        if(annotationImage_&&annotationOwner_!=user.toObject().value("id").toInteger()){api->logout();error("此缓存属于另一账号，请使用原标注账号登录");return;}
        QSettings settings(root_+"/storage/client.ini",QSettings::IniFormat);settings.setValue("server",api->base());settings.setValue("allowHttp",allowHttp->isChecked());settings.sync();
        status->setText("已连接："+api->user().value("username").toString()+" / "+api->user().value("role").toString());refresh();if(annotationImage_)claimTimer_.start();emit loggedIn();
    });
}
void RemotePanel::logout(){if(!canLeave()){error("请等待上传完成或关闭 LabelMe，再退出登录");return;}api->logout();status->setText("已退出；服务器任务继续执行。本机标注缓存保留。");}
void RemotePanel::refresh(){
    if(!api->authenticated())return;
    const auto generation=++refreshGeneration_;
    api->request("GET","/api/datasets?limit=500",{},[this,generation](const QJsonValue &v,const QString &e){if(generation!=refreshGeneration_)return;if(!e.isEmpty()){error(e);return;}auto current=dataset->currentData();QSignalBlocker block(dataset);dataset->clear();for(auto d:v.toArray()){auto r=d.toObject();dataset->addItem(id(r)+": "+r.value("name").toString(),r.value("id").toInteger());}auto index=dataset->findData(current);if(index>=0)dataset->setCurrentIndex(index);block.unblock();refreshImages();});
    api->request("GET","/api/models?limit=500",{},[this,generation](const QJsonValue &v,const QString &e){if(generation!=refreshGeneration_)return;if(!e.isEmpty()){error(e);return;}auto current=model->currentData();model->clear();models->setRowCount(0);for(auto item:v.toArray()){auto r=item.toObject();auto number=r.value("id").toInteger();model->addItem(id(r)+": "+r.value("name").toString()+(r.value("int8").toBool()?" [INT8]":""),number);row(models,{id(r),r.value("name").toString(),r.value("format").toString(),r.value("int8").toBool()?"是":"否",id(r,"job_id"),id(r,"uploader_id")},number);models->item(models->rowCount()-1,0)->setData(Qt::UserRole+1,r.value("asset_id").toInteger());}auto index=model->findData(current);if(index>=0)model->setCurrentIndex(index);});
    api->request("GET","/api/jobs?limit=500",{},[this,generation](const QJsonValue &v,const QString &e){if(generation!=refreshGeneration_)return;if(!e.isEmpty()){error(e);return;}QSignalBlocker block(jobs);jobs->setRowCount(0);for(auto item:v.toArray()){auto r=item.toObject();row(jobs,{id(r),r.value("kind").toString(),r.value("status").toString(),id(r,"owner_id"),id(r,"model_id"),r.value("created").toString()},r.value("id").toInteger());}});
}
void RemotePanel::refreshImages(){if(dataset->currentIndex()<0){images->setRowCount(0);return;}auto number=dataset->currentData().toLongLong();api->request("GET",QString("/api/datasets/%1/images?limit=500").arg(number),{},[this,number](const QJsonValue &v,const QString &e){if(dataset->currentData().toLongLong()!=number)return;if(!e.isEmpty()){error(e);return;}images->setRowCount(0);for(auto item:v.toArray()){auto r=item.toObject();row(images,{id(r),r.value("filename").toString(),r.value("split").toString(),id(r,"revision"),id(r,"uploader_id"),QString("%1×%2").arg(r.value("width").toInt()).arg(r.value("height").toInt())},r.value("id").toInteger());}});}
void RemotePanel::createDataset(const QString &name,const QString &description){
    if(!api->authenticated()||operation_||name.trimmed().isEmpty()){error("请先登录并填写数据集名称");return;}
    ++refreshGeneration_;busy(true);
    api->request("POST","/api/datasets",QJsonObject{{"name",name},{"description",description}},[this](const QJsonValue &v,const QString &e){
        busy(false);if(!e.isEmpty()){error(e);return;}
        dataset->addItem(id(v.toObject())+": "+v.toObject().value("name").toString(),v.toObject().value("id").toInteger());dataset->setCurrentIndex(dataset->count()-1);status->setText("服务器数据集已创建");refresh();emit operationFinished(true);
    });
}

void RemotePanel::uploadImages(const QStringList &files,const QString &split,bool withLabels){
    if(operation_||!api->authenticated()||dataset->currentIndex()<0){error("请先登录并选择服务器数据集，等待当前操作结束");return;}
    if(files.isEmpty()||files.size()>5000){error("请选择1–5000张图片");return;}
    QList<UploadItem> prepared;
    try{
        for(const auto &path:files){UploadItem item;item.path=path;item.split=withLabels?QFileInfo(path).dir().dirName():split;item.annotate=withLabels;
            if(!QStringList{"train","val","test"}.contains(item.split))throw std::runtime_error("分区应为 train / val / test");
            QImageReader reader(path);auto size=reader.size();if(!reader.canRead()||!size.isValid())throw std::runtime_error("无法解码上传图片");
            if(withLabels){if(!QFileInfo::exists(labelPath(path)))throw std::runtime_error("缺少 YOLO 标签；负样本也需要显式空 TXT 文件");for(const auto &b:readLabels(labelPath(path),size))item.shapes.append(QJsonObject{{"label","bottle"},{"shape_type","rectangle"},{"points",QJsonArray{QJsonArray{b.x(),b.y()},QJsonArray{b.right(),b.bottom()}}}});}
            prepared.append(item);
        }
    }catch(const std::exception &e){error(QString::fromUtf8(e.what()));return;}
    uploads_=prepared;uploadIndex_=0;uploadDataset_=dataset->currentData().toLongLong();busy(true);uploadNext();
}
void RemotePanel::uploadNext(){
    if(uploadIndex_>=uploads_.size()){auto count=uploads_.size();uploads_.clear();busy(false);refreshImages();status->setText(QString("上传完成：%1张。业务记录保存在服务器。").arg(count));emit operationFinished(true);return;}
    auto item=uploads_[uploadIndex_];status->setText(QString("上传 %1 / %2：%3").arg(uploadIndex_+1).arg(uploads_.size()).arg(QFileInfo(item.path).fileName()));
    api->upload(QString("/api/datasets/%1/images?split=%2").arg(uploadDataset_).arg(item.split),item.path,[this,item](const QJsonValue &v,const QString &e){
        if(!e.isEmpty()){busy(false);error(QString("已完成%1张，后续未上传；已上传内容保留。%2").arg(uploadIndex_).arg(e));return;}
        if(!item.annotate){++uploadIndex_;uploadNext();return;}
        auto image=v.toObject().value("id").toInteger();api->request("POST",QString("/api/images/%1/claim").arg(image),{},[this,item,image](const QJsonValue &v,const QString &e){
            if(!e.isEmpty()){busy(false);error(e);return;}
            api->request("PUT",QString("/api/images/%1/annotation").arg(image),QJsonObject{{"expected_revision",v.toObject().value("revision")},{"shapes",item.shapes}},[this](const QJsonValue&,const QString &e){if(!e.isEmpty()){busy(false);error(e);return;}++uploadIndex_;uploadNext();});
        });
    });
}
void RemotePanel::submitJob(){
    if(!api->authenticated()||operation_||model->currentIndex()<0){error("请登录、选择服务器模型，并等待上传结束");return;}
    if(imgsz->value()%32){error("图像尺寸必须为32的倍数");return;}
    QJsonArray sources;for(const auto &value:sourceIds->text().split(',',Qt::SkipEmptyParts)){bool ok;auto number=value.trimmed().toLongLong(&ok);if(!ok||number<1){error("图片编号应为正整数，使用英文逗号分隔");return;}sources.append(number);}
    QJsonObject p{{"kind",kind->currentData().toString()},{"model_id",model->currentData().toLongLong()},{"image_ids",sources},{"epochs",epochs->value()},{"batch",batch->value()},{"imgsz",imgsz->value()},{"device",device->text()},{"confidence",confidence->value()},{"iou",iou->value()},{"max_frames",maxFrames->value()},{"samples",samples->value()}};
    if(dataset->currentIndex()>=0)p.insert("dataset_id",dataset->currentData().toLongLong());
    submit_->setEnabled(false);api->request("POST","/api/jobs",p,[this](const QJsonValue &v,const QString &e){submit_->setEnabled(true);if(!e.isEmpty()){error(e+"；若连接中断，请先刷新任务历史确认是否已提交。");return;}auto number=v.toObject().value("id").toInteger();watch(number);refresh();emit jobSubmitted(number);});
}
void RemotePanel::watch(qint64 value){
    if(!api->authenticated()||value<1)return;
    job_=value;cursor_=0;++watchGeneration_;++frameGeneration_;pendingImages_=0;polling_=false;terminal_=false;completionEmitted_=false;terminalStatus_.clear();
    metrics->setRowCount(0);detections->setRowCount(0);result->resetImage();log->clear();quantizationSummary_.clear();progress->setValue(0);pages->setCurrentIndex(1);pollTimer_.setInterval(700);pollTimer_.start();poll();
}
void RemotePanel::poll(){
    if(!api->authenticated()||job_<1||polling_||terminal_)return;
    polling_=true;auto generation=watchGeneration_;auto value=job_;
    api->request("GET",QString("/api/jobs/%1/events?after=%2&limit=200").arg(value).arg(cursor_),{},[this,generation,value](const QJsonValue &v,const QString &e){
        if(generation!=watchGeneration_)return;
        if(!e.isEmpty()){polling_=false;status->setText(e+"；读取事件将在2秒后重试");pollTimer_.setInterval(2000);return;}
        auto events=v.toArray();for(const auto &entry:events){auto r=entry.toObject();auto number=r.value("id").toInteger();if(number<=cursor_)continue;handleEvent(r.value("payload").toObject());cursor_=number;}
        api->request("GET",QString("/api/jobs/%1").arg(value),{},[this,generation,events,value](const QJsonValue &v,const QString &e){
            if(generation!=watchGeneration_)return;
            polling_=false;
            if(!e.isEmpty()){status->setText(e+"；将重试");pollTimer_.setInterval(2000);return;}
            auto r=v.toObject();auto state=r.value("status").toString();status->setText(QString("服务器任务 %1：%2 | 已读取事件游标 %3").arg(value).arg(state).arg(cursor_));pollTimer_.setInterval(700);
            if(QStringList{"completed","failed","stopped","interrupted"}.contains(state)&&events.size()<200){terminal_=true;terminalStatus_=state;pollTimer_.stop();if(!r.value("error").toString().isEmpty())log->appendPlainText(r.value("error").toString());finishWatch();}
        });
    });
}
void RemotePanel::handleEvent(const QJsonObject &event){
    auto type=event.value("event").toString();
    if(type=="log"){auto message=event.value("message").toString();message.remove(QRegularExpression("\x1b\\[[0-?]*[ -/]*[@-~]"));message.replace('\r','\n');log->appendPlainText(message);return;}
    if(type=="frame"){
        resultTabs->setCurrentIndex(1);
        detections->setRowCount(0);for(const auto &value:event.value("detections").toArray()){auto d=value.toObject();auto b=d.value("xyxy").toArray();if(b.size()!=4)continue;row(detections,{d.value("label").toString(),QString::number(d.value("confidence").toDouble(),'f',3),QString::number(b[0].toDouble(),'f',1),QString::number(b[1].toDouble(),'f',1),QString::number(b[2].toDouble(),'f',1),QString::number(b[3].toDouble(),'f',1)},0);}
        summary->setText(QString("第%1帧，%2个目标；模型耗时 %3 ms，帧总耗时 %4 ms").arg(event.value("index").toInt()).arg(detections->rowCount()).arg(event.value("inference_ms").toDouble(),0,'f',2).arg(event.value("end_to_end_ms").toDouble(),0,'f',2)+(quantizationSummary_.isEmpty()?QString():"\n"+quantizationSummary_));
        fetchResult(event.value("file_id").toInteger());auto total=event.value("total").toInt();if(total>0)progress->setValue(event.value("index").toInt()*1000/total);
    }else if(type=="train_batch"||type=="train_epoch"){
        resultTabs->setCurrentIndex(0);
        auto epoch=event.value("epoch").toInt();if(epoch<1||epoch>500)return;
        if(metrics->rowCount()<epoch)metrics->setRowCount(epoch);
        metrics->setItem(epoch-1,0,new QTableWidgetItem(QString::number(epoch)));
        auto values=event.value(type=="train_batch"?"losses":"metrics").toObject();
        if(type=="train_batch"){
            metrics->setItem(epoch-1,1,new QTableWidgetItem(QString::number(values.value("box_loss").toDouble(),'f',4)));metrics->setItem(epoch-1,2,new QTableWidgetItem(QString::number(values.value("cls_loss").toDouble(),'f',4)));
            auto batches=event.value("batches").toInt(),epochsTotal=event.value("epochs").toInt();if(batches>0&&epochsTotal>0)progress->setValue(((epoch-1)*1000+event.value("batch").toInt()*1000/batches)/epochsTotal);
            summary->setText(QString("第%1轮，第%2/%3批；box loss %4，cls loss %5").arg(epoch).arg(event.value("batch").toInt()).arg(batches).arg(values.value("box_loss").toDouble()).arg(values.value("cls_loss").toDouble()));
        }else{QStringList keys={"metrics/precision(B)","metrics/recall(B)","metrics/mAP50(B)","metrics/mAP50-95(B)"};for(int col=0;col<keys.size();++col)if(values.contains(keys[col]))metrics->setItem(epoch-1,col+3,new QTableWidgetItem(QString::number(values.value(keys[col]).toDouble(),'f',4)));}
    }else if(type=="quantization_report"){
        quantizationSummary_=QString("FP32 %1 MB → INT8 %2 MB；CPU模型耗时 %3 → %4 ms（不保证提速）").arg(event.value("fp32_bytes").toDouble()/1e6,0,'f',2).arg(event.value("int8_bytes").toDouble()/1e6,0,'f',2).arg(event.value("fp32_mean_ms").toDouble(),0,'f',2).arg(event.value("int8_mean_ms").toDouble(),0,'f',2);summary->setText(quantizationSummary_);
    }else if(type=="done"){
        progress->setValue(1000);if(event.value("plot_file_id").toInteger()>0)fetchResult(event.value("plot_file_id").toInteger(),true);
    }else if(type=="error"||type=="warning")log->appendPlainText(type+": "+event.value("message").toString());
    else if(type=="progress")summary->setText(event.value("message").toString());
}
void RemotePanel::fetchResult(qint64 fileId,bool curve){
    ++pendingImages_;auto generation=watchGeneration_;auto frame=++frameGeneration_;auto path=cache()+QString("/jobs/%1/%2%3.png").arg(job_).arg(curve?"curve_":"frame_").arg(fileId);
    api->file(fileId,[this,generation,frame,path](const QByteArray &data,const QString &e){if(generation!=watchGeneration_)return;--pendingImages_;if(!e.isEmpty())log->appendPlainText("结果图下载失败："+e);else if(!save(path,data))log->appendPlainText("结果图缓存写入失败");else if(frame==frameGeneration_){if(result->showFile(path))emit imageDisplayed();else log->appendPlainText("结果图无法解码");}finishWatch();});
}
void RemotePanel::finishWatch(){if(!terminal_||pendingImages_>0||completionEmitted_)return;completionEmitted_=true;refresh();emit jobFinished(job_,terminalStatus_);}

void RemotePanel::checkout(qint64 image){
    if(!api->authenticated()||operation_||labelme.state()!=QProcess::NotRunning){error("请先登录并等待当前操作完成");return;}
    if(annotationImage_){error("已有标注缓存，请先提交或释放当前图片再领取新图片");return;}
    busy(true);api->request("POST",QString("/api/images/%1/claim").arg(image),{},[this,image](const QJsonValue&,const QString &e){
        if(!e.isEmpty()){busy(false);error(e);return;}
        api->request("GET",QString("/api/images/%1/annotation-package").arg(image),{},[this,image](const QJsonValue &v,const QString &e){
            if(!e.isEmpty()){busy(false);error(e);return;}auto bundle=v.toObject();auto name=bundle.value("image_filename").toString();
            if(name.isEmpty()||QFileInfo(name).fileName()!=name||name.contains('\\')){busy(false);error("服务器返回不安全的文件名");return;}
            auto folder=cache()+QString("/annotations/%1_%2").arg(image).arg(QUuid::createUuid().toString(QUuid::Id128));auto path=folder+"/"+name;
            api->file(bundle.value("image").toObject().value("asset_id").toInteger(),[this,image,bundle,folder,path](const QByteArray &data,const QString &e){
                busy(false);if(!e.isEmpty()){error(e);return;}auto sha=QString::fromLatin1(QCryptographicHash::hash(data,QCryptographicHash::Sha256).toHex());if(sha!=bundle.value("sha256").toString()){error("下载图片哈希不一致，未打开标注");return;}
                auto jsonPath=folder+"/"+QFileInfo(path).completeBaseName()+".json";
                if(!save(path,data)||!save(jsonPath,QJsonDocument(bundle.value("labelme").toObject()).toJson())){error("无法保存标注缓存");return;}
                annotationImage_=image;annotationOwner_=api->user().value("id").toInteger();annotationRevision_=bundle.value("image").toObject().value("revision").toInteger();annotationJson_=jsonPath;annotationFolder_=folder;annotationServer_=api->base();claimValid_=true;claimTimer_.start();
                save(folder+"/remote_state.json",QJsonDocument(QJsonObject{{"server",annotationServer_},{"image_id",image},{"owner_id",annotationOwner_},{"expected_revision",annotationRevision_}}).toJson());
                annotationState->setText(QString("已领取图片 %1，基于版本 %2；缓存：%3").arg(image).arg(annotationRevision_).arg(folder));details->setPlainText(QString::fromUtf8(QJsonDocument(bundle.value("labelme").toObject()).toJson()));pages->setCurrentIndex(2);emit annotationCheckedOut(image);
            });
        });
    });
}
void RemotePanel::renewClaim(){
    if(!annotationImage_||!api->authenticated())return;
    api->request("POST",QString("/api/images/%1/claim").arg(annotationImage_),{},[this](const QJsonValue &v,const QString &e){
        if(!e.isEmpty()){claimValid_=false;error(e+"；本地缓存保留");return;}
        claimValid_=v.toObject().value("revision").toInteger()==annotationRevision_;if(!claimValid_)error("服务器标注版本已改变，请保留缓存并解决冲突，不能覆盖新版本");else annotationState->setText("领取已续期；当前缓存仍基于版本 "+QString::number(annotationRevision_));
    });
}
void RemotePanel::restoreAnnotation(const QString &path){
    if(!api->authenticated()||operation_||annotationImage_||labelme.state()!=QProcess::NotRunning){error("请登录，并先处理当前标注任务");return;}
    QFile f(path);if(!f.open(QIODevice::ReadOnly)||f.size()>65536){error("无法读取缓存状态文件");return;}auto state=QJsonDocument::fromJson(f.readAll()).object();auto image=state.value("image_id").toInteger();
    if(image<1||state.value("owner_id").toInteger()!=api->user().value("id").toInteger()||state.value("server").toString()!=api->base()){error("缓存与当前服务器或账号不匹配");return;}
    auto json=QFileInfo(path).absolutePath()+"/"+QString::number(image)+".json";if(!QFileInfo::exists(json)){error("缓存中缺少对应标注 JSON");return;}
    annotationImage_=image;annotationOwner_=api->user().value("id").toInteger();annotationRevision_=state.value("expected_revision").toInteger();annotationJson_=json;annotationFolder_=QFileInfo(json).absolutePath();annotationServer_=api->base();claimValid_=false;
    annotationState->setText("缓存已恢复，正在领取并核对原版本；不会自动改变 expected_revision。");claimTimer_.start();renewClaim();
}
void RemotePanel::submitAnnotation(){
    if(!annotationImage_||!api->authenticated()||operation_||labelme.state()!=QProcess::NotRunning){error("请登录、关闭 LabelMe 并等待操作完成后上传");return;}
    if(!claimValid_){error("领取已失效或有版本冲突，请先续期并核对版本；缓存保留");return;}
    QFile f(annotationJson_);if(!f.open(QIODevice::ReadOnly)){error("无法读取标注 JSON");return;}QJsonParseError parse;auto doc=QJsonDocument::fromJson(f.readAll(),&parse);
    if(parse.error!=QJsonParseError::NoError||!doc.isObject()||!doc.object().value("shapes").isArray()){error("标注 JSON 格式无效");return;}
    QJsonArray shapes;for(auto value:doc.object().value("shapes").toArray()){auto s=value.toObject();shapes.append(QJsonObject{{"label",s.value("label")},{"shape_type",s.value("shape_type")},{"points",s.value("points")}});}
    busy(true);auto image=annotationImage_;api->request("PUT",QString("/api/images/%1/annotation").arg(image),QJsonObject{{"expected_revision",annotationRevision_},{"shapes",shapes}},[this,image](const QJsonValue &v,const QString &e){
        busy(false);if(!e.isEmpty()){error(e+"；本地 JSON 保留，未覆盖服务器新版本");return;}
        annotationState->setText(QString("图片%1已保存到服务器，版本%2；本地缓存保留。").arg(image).arg(v.toObject().value("revision").toInteger()));annotationImage_=0;claimValid_=false;claimTimer_.stop();details->setPlainText(QString::fromUtf8(QJsonDocument(v.toObject()).toJson()));refreshImages();emit annotationSaved(image);
    });
}
void RemotePanel::releaseAnnotation(){
    if(!annotationImage_||operation_||labelme.state()!=QProcess::NotRunning)return;
    auto image=annotationImage_;busy(true);api->request("DELETE",QString("/api/images/%1/claim").arg(image),{},[this](const QJsonValue&,const QString &e){busy(false);if(!e.isEmpty()){error(e+"；缓存仍保留，可重新登录原账号处理");return;}annotationImage_=0;claimValid_=false;claimTimer_.stop();annotationState->setText("领取已释放。未上传的 JSON 仍在本机缓存目录，可手动保留；未修改服务器标注。");});
}
void RemotePanel::launchLabelme(){
    if(!annotationImage_||!claimValid_||!api->authenticated()||!canLeave()){error("请先领取图片并下载，必要时先续期");return;}
    auto env=QProcessEnvironment::systemEnvironment();env.insert("PYTHONUTF8","1");env.remove("QT_PLUGIN_PATH");env.remove("QT_QPA_PLATFORM_PLUGIN_PATH");labelme.setProcessEnvironment(env);labelme.setWorkingDirectory(root_);
    labelme.start(labelmePython->text(),{"-u","-m","labelme",annotationFolder_,"--output",annotationFolder_,"--labels","bottle","--validate-label","exact","--config",root_+"/backend/labelme_config.yaml"});annotationState->setText("LabelMe 编辑中：Ctrl+S 保存，正常关闭后自动上传 JSON；服务器冲突时保留缓存。");
}
