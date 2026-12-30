#include "window.h"
#include <QtWidgets>

namespace {
void showDocument(QWidget *parent,const QString &root,const QString &relative,const QString &title){
    QFile file(root+"/"+relative);
    if(!file.open(QIODevice::ReadOnly)){
        QMessageBox::information(parent,"文档未找到","请使用完整项目目录运行。缺少："+relative);return;
    }
    auto *dialog=new QDialog(parent);dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(title);dialog->resize(960,720);
    auto *layout=new QVBoxLayout(dialog);auto *browser=new QTextBrowser;
    browser->document()->setBaseUrl(QUrl::fromLocalFile(QFileInfo(file).absolutePath()+"/"));
    browser->setMarkdown(QString::fromUtf8(file.readAll()));
    layout->addWidget(browser);auto *buttons=new QDialogButtonBox(QDialogButtonBox::Close);
    QObject::connect(buttons,&QDialogButtonBox::rejected,dialog,&QDialog::close);layout->addWidget(buttons);dialog->show();
}
}

void Window::setupWindowChrome(){
    menuBar()->setObjectName("mainMenuBar");menuBar()->setNativeMenuBar(false);
    auto *file=menuBar()->addMenu("文件(&F)");
    openFolderAction_=file->addAction(style()->standardIcon(QStyle::SP_DirOpenIcon),"打开图片目录…");
    openFolderAction_->setObjectName("actionOpenFolder");openFolderAction_->setShortcut(QKeySequence::Open);
    openFolderAction_->setStatusTip("打开本机图片目录并登记数据集");
    connect(openFolderAction_,&QAction::triggered,this,[this]{
        if(!setDeploymentMode(0))return;
        auto folder=QFileDialog::getExistingDirectory(this,"打开图片目录",store->root());
        if(!folder.isEmpty()){tabs->setCurrentWidget(annotation);annotation->openFolder(folder);}
    });
    auto *project=file->addAction("打开项目目录");connect(project,&QAction::triggered,this,[this]{QDesktopServices::openUrl(QUrl::fromLocalFile(store->root()));});
    file->addSeparator();auto *exit=file->addAction("退出(&X)");exit->setShortcut(QKeySequence::Quit);connect(exit,&QAction::triggered,this,&QWidget::close);

    modulesMenu_=menuBar()->addMenu("功能(&M)");modulesMenu_->setObjectName("modulesMenu");
    auto *tools=menuBar()->addMenu("工具(&T)");
    auto *refresh=tools->addAction(style()->standardIcon(QStyle::SP_BrowserReload),"刷新数据");
    refresh->setObjectName("actionRefresh");refresh->setShortcut(QKeySequence::Refresh);refresh->setStatusTip("刷新当前模式的数据和菜单");
    connect(refresh,&QAction::triggered,this,[this]{
        databasePanel->capture([this]{refreshSystemMenus(currentActor_);databasePanel->refresh();});
        if(deploymentStack->currentIndex()==1&&remote->api->authenticated())remote->refresh();
        statusBar()->showMessage("数据已刷新",3000);
    });
    stopAction_=tools->addAction(style()->standardIcon(QStyle::SP_MediaStop),"停止本机任务");
    stopAction_->setObjectName("actionStopLocal");stopAction_->setShortcut(QKeySequence("Ctrl+Shift+S"));
    stopAction_->setStatusTip("请求停止正在运行的本机训练、量化或推理，等待结果保存");
    connect(stopAction_,&QAction::triggered,this,[this]{
        if(training->running())training->stop();
        for(auto *panel:{inference,quantization,int8Inference})if(panel->running())panel->stop();
    });
    systemMenu_=menuBar()->addMenu("系统(&S)");systemMenu_->setObjectName("systemMenu");
    auto *help=menuBar()->addMenu("帮助(&H)");
    const QList<QPair<QString,QString>> documents={{"使用说明","docs/GETTING_STARTED.md"},{"数据库设计与 ER 图","database/README.md"},{"第三方组件与许可证","THIRD_PARTY_NOTICES.md"}};
    for(const auto &doc:documents){auto *action=help->addAction(doc.first);connect(action,&QAction::triggered,this,[this,doc]{showDocument(this,store->root(),doc.second,doc.first);});}
    help->addSeparator();auto *about=help->addAction(style()->standardIcon(QStyle::SP_MessageBoxInformation),"关于 Bottle Lab");about->setObjectName("actionAbout");
    connect(about,&QAction::triggered,this,[this]{
        auto *dialog=new QDialog(this);dialog->setObjectName("aboutDialog");dialog->setAttribute(Qt::WA_DeleteOnClose);dialog->setWindowTitle("关于 Bottle Lab");dialog->resize(520,320);
        auto *layout=new QVBoxLayout(dialog);auto *label=new QLabel;
        label->setWordWrap(true);label->setTextFormat(Qt::RichText);
        label->setText("<h2>Bottle Lab · 瓶物视觉实验室</h2><p>版本 1.1 · Qt 6 / C++17 + Python</p><p>瓶子目标检测桌面系统：标注、训练、模型量化、图像推理与实验数据管理。</p><p>© 2026 Bottle Lab 项目贡献者</p><p>第三方组件版权及许可证归各自权利人所有，详见帮助菜单中的《第三方组件与许可证》。</p>");
        layout->addWidget(label);auto *buttons=new QDialogButtonBox(QDialogButtonBox::Close);connect(buttons,&QDialogButtonBox::rejected,dialog,&QDialog::close);layout->addWidget(buttons);dialog->show();
    });
    auto *toolbar=addToolBar("常用操作");toolbar->setObjectName("mainToolBar");toolbar->setMovable(false);toolbar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    toolbar->addAction(openFolderAction_);toolbar->addAction(refresh);toolbar->addSeparator();toolbar->addAction(stopAction_);toolbar->addSeparator();toolbar->addAction(about);
    auto *view=new QMenu("视图(&V)",this);menuBar()->insertMenu(help->menuAction(),view);view->addAction(toolbar->toggleViewAction());

    statusBar()->setObjectName("mainStatusBar");globalState_=new QLabel;globalState_->setObjectName("globalTaskState");
    statusBar()->addWidget(globalState_,1);auto *copyright=new QLabel("© 2026 Bottle Lab");copyright->setObjectName("copyrightLabel");statusBar()->addPermanentWidget(copyright);
    connect(databasePanel,&DatabasePanel::actorChanged,this,[this](qint64 id){if(currentActor_!=id)refreshSystemMenus(id);});
    refreshSystemMenus(databasePanel->actor());
    auto *timer=new QTimer(this);connect(timer,&QTimer::timeout,this,&Window::updateGlobalStatus);timer->start(300);updateGlobalStatus();
}

void Window::refreshSystemMenus(qint64 actor){
    currentActor_=actor;modulesMenu_->clear();systemMenu_->clear();
    currentActorName_=store->detail("users",actor).value("name").toString();currentRoleNames_=store->roleNames(actor);
    auto *local=modulesMenu_->addMenu("单机功能");auto *shared=modulesMenu_->addMenu("服务器功能");
    bool system=false;
    for(const auto &value:store->menus(actor)){
        const auto record=value.toObject();const auto scope=record.value("scope").toString();
        if(scope=="system"){system=true;continue;}
        auto *action=(scope=="local"?local:shared)->addAction(record.value("name").toString());
        action->setObjectName("menu_"+record.value("code").toString());
        const int mode=scope=="local"?0:1,page=record.value("page_index").toInt();
        connect(action,&QAction::triggered,this,[this,mode,page]{
            if(!setDeploymentMode(mode)){statusBar()->showMessage("请等待本机任务或传输结束后再切换模式",5000);return;}
            auto *pages=mode==0?tabs:remote->pages;if(page>=0&&page<pages->count())pages->setCurrentIndex(page);
        });
    }
    if(system){
        const QList<QPair<QString,QString>> entries={{"角色","roles"},{"基础菜单","menus"},{"用户角色关联","user_roles"},{"角色菜单关联","role_menus"}};
        for(const auto &entry:entries){auto *action=systemMenu_->addAction(entry.first);action->setObjectName("system_"+entry.second);
            connect(action,&QAction::triggered,this,[this,entry]{
                if(!setDeploymentMode(0)){statusBar()->showMessage("请等待当前本机操作结束",3000);return;}
                tabs->setCurrentWidget(databasePanel);databasePanel->view->setCurrentIndex(databasePanel->view->findData(entry.second));databasePanel->refresh();
            });
        }
    }else{auto *hint=systemMenu_->addAction("切换到本机 admin 操作者查看基础数据");hint->setEnabled(false);}
    updateGlobalStatus();
}

void Window::updateGlobalStatus(){
    if(!globalState_)return;
    const bool computing=training->running()||inference->running()||quantization->running()||int8Inference->running();
    const bool local=deploymentStack->currentIndex()==0;
    openFolderAction_->setEnabled(local&&!computing&&!annotation->running());stopAction_->setEnabled(local&&computing);
    QString state="就绪";
    if(local){
        if(annotation->running())state="标注编辑 / 同步中";
        else if(training->running())state="训练中";
        else if(quantization->running())state="量化中";
        else if(inference->running()||int8Inference->running())state="推理中";
        globalState_->setText(QString("单机 · %1 [%2] · %3").arg(currentActorName_,currentRoleNames_,state));
    }else{
        state=remote->api->authenticated()?"已登录服务器":"未登录服务器";
        globalState_->setText("C/S · "+state+" · "+remote->status->text().left(70));
    }
}
