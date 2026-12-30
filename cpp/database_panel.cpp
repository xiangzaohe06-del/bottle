#include "database_panel.h"
#include <QtWidgets>
#include <QJsonDocument>

DatabasePanel::DatabasePanel(LocalStore &store,QWidget *parent):QWidget(parent),store_(store){
    auto *layout=new QVBoxLayout(this);auto *top=new QHBoxLayout;
    users=new QComboBox;users->setEditable(true);users->setMinimumWidth(200);
    auto *saveUser=new QPushButton("保存 / 切换操作者");auto *import=new QPushButton("登记数据集 / 图片目录");
    top->addWidget(new QLabel("本机操作者"));top->addWidget(users);top->addWidget(saveUser);top->addWidget(import);top->addStretch();layout->addLayout(top);
    auto *note=new QLabel("SQLite 单机业务库：记录上传者、标注提交者、数据版本、任务参数、指标、模型及检测结果。已有标注的原作者无法推断；提交者表示本次同步操作者。操作者名称用于归属记录，不是登录认证。");note->setWordWrap(true);layout->addWidget(note);
    auto *filters=new QHBoxLayout;view=new QComboBox;
    const QList<QPair<QString,QString>> items={{"数据集","datasets"},{"数据版本","dataset_versions"},{"图片","dataset_images"},{"标注框","annotations"},{"训练 / 推理 / 量化任务","tasks"},{"训练指标","training_metrics"},{"模型","models"},{"量化报告","quantization_reports"},{"推理帧","inference_frames"},{"检测框","detections"},{"操作者","users"},{"操作记录","audit_logs"}};
    for(const auto &item:items)view->addItem(item.first,item.second);
    view->addItem("任务事件","task_events");
    view->addItem("类别","categories");
    view->addItem("角色","roles");
    view->addItem("基础菜单","menus");
    view->addItem("用户角色关联","user_roles");
    view->addItem("角色菜单关联","role_menus");
    search=new QLineEdit;search->setPlaceholderText("筛选最近500条记录（名称、任务编号、状态等）");auto *reload=new QPushButton("刷新");auto *use=new QPushButton("使用选中的数据集 / 模型");
    filters->addWidget(view);filters->addWidget(search,1);filters->addWidget(reload);filters->addWidget(use);layout->addLayout(filters);
    auto *split=new QSplitter(Qt::Vertical);table=new QTableWidget;table->setEditTriggers(QAbstractItemView::NoEditTriggers);table->setSelectionBehavior(QAbstractItemView::SelectRows);table->setSelectionMode(QAbstractItemView::SingleSelection);table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    details=new QPlainTextEdit;details->setReadOnly(true);details->setPlaceholderText("选择记录查看详细参数、指标、关联编号和结果");split->addWidget(table);split->addWidget(details);split->setStretchFactor(0,3);split->setStretchFactor(1,2);layout->addWidget(split,1);
    status_=new QLabel("数据库："+store.databasePath());status_->setWordWrap(true);layout->addWidget(status_);
    connect(saveUser,&QPushButton::clicked,this,[this]{capture([this]{auto id=actor();status_->setText(QString("当前操作者：%1（ID %2）；角色：%3").arg(users->currentText()).arg(id).arg(store_.roleNames(id)));});});
    connect(import,&QPushButton::clicked,this,[this]{
        auto folder=QFileDialog::getExistingDirectory(this,"选择数据集根目录或图片目录",store_.root());if(folder.isEmpty())return;
        auto description=QInputDialog::getText(this,"数据集信息","数据来源 / 描述（可选）");
        capture([&]{auto id=store_.importFolder(folder,actor(),false,description);refresh();status_->setText(QString("已登记数据版本 %1；图片副本与标注已保存。选择数据集后可应用到训练页。").arg(id));});
    });
    connect(reload,&QPushButton::clicked,this,&DatabasePanel::refresh);
    connect(view,&QComboBox::currentIndexChanged,this,[this]{search->clear();refresh();});connect(search,&QLineEdit::textChanged,this,&DatabasePanel::refresh);
    connect(table,&QTableWidget::itemSelectionChanged,this,&DatabasePanel::selectRow);connect(use,&QPushButton::clicked,this,&DatabasePanel::useSelected);
    editing_={users,saveUser,import,use};
    for(const auto &v:store_.rows("users")){auto r=v.toObject();users->addItem(r.value("name").toString());}
    if(users->count()==0){store_.user("本机用户");users->addItem("本机用户");}
    refresh();
}
qint64 DatabasePanel::actor(){auto id=store_.user(users->currentText());if(users->findText(users->currentText())<0)users->addItem(users->currentText());emit actorChanged(id);return id;}
void DatabasePanel::setBusy(bool busy){for(auto *w:editing_)w->setEnabled(!busy);}
void DatabasePanel::showError(const QString &message){status_->setText("数据库保存失败："+message);QMessageBox::warning(this,"数据库错误",message+"\n任务不会被视为成功，请检查磁盘空间和数据库目录权限。");}
bool DatabasePanel::capture(const std::function<void()> &action){try{action();return true;}catch(const std::exception &e){showError(QString::fromUtf8(e.what()));return false;}}
void DatabasePanel::refresh(){capture([this]{
    QSignalBlocker block(table);auto records=store_.rows(view->currentData().toString());table->clear();table->setRowCount(0);details->clear();
    if(records.isEmpty()){table->setColumnCount(0);return;}
    auto remaining=records.first().toObject().keys();QStringList headers;
    const QStringList preferred={"id","name","kind","operator","status","uploader","dataset","version_id","frame_index","stage","class_id","label","confidence","started_at","created_at","input_model_id","output_model_id"};
    for(const auto &key:preferred){if(remaining.removeOne(key))headers.append(key);}
    headers.append(remaining);
    const QMap<QString,QString> titles={{"id","编号"},{"name","名称"},{"kind","任务类型"},{"operator","操作者"},{"status","状态"},{"uploader","上传者"},{"dataset","数据集"},{"version_id","数据版本"},{"input_model_id","输入模型"},{"output_model_id","输出模型"},{"started_at","开始时间 UTC"},{"finished_at","结束时间 UTC"},{"created_at","创建时间 UTC"},{"output_path","输出目录"},{"error","错误"},{"frame_index","帧编号"},{"confidence","置信度"},{"label","类别"}};
    QStringList labels;for(const auto &h:headers)labels.append(titles.value(h,h));table->setColumnCount(headers.size());table->setHorizontalHeaderLabels(labels);
    for(const auto &value:records){auto r=value.toObject();if(!search->text().isEmpty()&&!QString::fromUtf8(QJsonDocument(r).toJson()).contains(search->text(),Qt::CaseInsensitive))continue;
        auto row=table->rowCount();table->insertRow(row);for(int col=0;col<headers.size();++col){auto cell=r.value(headers[col]);auto text=cell.isString()?cell.toString():QString::fromUtf8(QJsonDocument(QJsonArray{cell}).toJson(QJsonDocument::Compact)).mid(1);if(!cell.isString())text.chop(1);if(text.size()>180)text=text.left(180)+"…";table->setItem(row,col,new QTableWidgetItem(text));}
    }
    table->resizeColumnsToContents();
    for(int column=0;column<headers.size();++column){int width=qBound(65,table->columnWidth(column),300);table->horizontalHeader()->setSectionResizeMode(column,QHeaderView::Interactive);table->setColumnWidth(column,width);}
});}
void DatabasePanel::selectRow(){if(table->currentRow()<0||!table->item(table->currentRow(),0))return;capture([this]{auto id=table->item(table->currentRow(),0)->text().toLongLong();details->setPlainText(QString::fromUtf8(QJsonDocument(store_.detail(view->currentData().toString(),id)).toJson(QJsonDocument::Indented)));});}
void DatabasePanel::useSelected(){if(table->currentRow()<0)return;capture([this]{
    auto kind=view->currentData().toString();auto r=store_.detail(kind,table->item(table->currentRow(),0)->text().toLongLong());
    if(kind=="models")emit modelSelected(store_.root()+"/"+r.value("path").toString());
    else if(kind=="datasets"){
        auto source=r.value("source_root").toString();if(QFileInfo(source).isDir())source+="/data.yaml";
        if(!QFileInfo::exists(source))throw std::runtime_error("原始数据集配置不存在，请选择有效的 data.yaml");
        emit datasetSelected(source);
    }else status_->setText("请切换到数据集或模型列表，选择记录后再使用。");
});}
