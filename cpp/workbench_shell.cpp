#include "workbench_shell.h"
#include <QtWidgets>

namespace {
class InkMark:public QWidget {
public:explicit InkMark(QWidget *parent=nullptr):QWidget(parent){setFixedSize(62,62);}
protected:void paintEvent(QPaintEvent*)override{
    QPainter p(this);p.setRenderHint(QPainter::Antialiasing);QPainterPath path;path.moveTo(45,13);path.cubicTo(21,-1,4,19,11,39);path.cubicTo(18,59,46,57,53,38);path.cubicTo(58,24,51,16,47,14);p.setPen(QPen(QColor("#6C7B58"),3.4,Qt::SolidLine,Qt::RoundCap));p.drawPath(path);p.setPen(QPen(QColor(108,123,88,65),1.3,Qt::SolidLine,Qt::RoundCap));p.drawArc(QRectF(9,7,45,47),45*16,285*16);p.setBrush(QColor("#B18B70"));p.setPen(Qt::NoPen);p.drawEllipse(QPointF(49,49),3,3);
}};
const QStringList localTitles={"图像标注","模型训练","模型推理","模型量化","INT8 推理","数据档案"};
const QStringList localDescriptions={"从一张图片开始，整理、标注，让数据清晰有序。","以清晰的参数开启实验，静候每一轮训练的反馈。","观察模型如何理解图片，查看目标、置信度与坐标。","比较模型体积与运行表现，让计算更适合实际环境。","使用量化模型，检验结果与效率之间的平衡。","保存数据的来处，也保留每一次实验的足迹。"};
const QStringList remoteTitles={"数据与模型","远程计算","协作标注"};
const QStringList remoteDescriptions={"在共享的工作空间中，安放图片、标注与模型。","将计算交给服务器，在这里观察进度与结果。","领取一张图片，在本机编辑，再将新的标注交回。"};
}
WorkbenchShell::WorkbenchShell(QComboBox *mode,QStackedWidget *stack,QTabWidget *local,QTabWidget *remote,QWidget *parent):PaperSurface(parent),stack_(stack),local_(local),remote_(remote){
    auto *layout=new QHBoxLayout(this);layout->setContentsMargins(0,0,0,0);layout->setSpacing(0);
    auto *sidebar=new QFrame;sidebar->setObjectName("sidebar");sidebar->setFixedWidth(196);auto *side=new QVBoxLayout(sidebar);side->setContentsMargins(23,29,19,22);side->setSpacing(12);
    side->addWidget(new InkMark);auto *brand=new QLabel("BOTTLE\nLAB");brand->setObjectName("brand");side->addWidget(brand);auto *caption=new QLabel("瓶物 · 视觉实验室");caption->setObjectName("brandCaption");side->addWidget(caption);side->addSpacing(25);
    auto *section=new QLabel("工作空间");section->setProperty("role","eyebrow");side->addWidget(section);navigation_=new QListWidget;navigation_->setObjectName("studioNavigation");navigation_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);side->addWidget(navigation_,1);
    modeNote_=new QLabel;modeNote_->setObjectName("modeNote");modeNote_->setWordWrap(true);side->addWidget(modeNote_);auto *footer=new QLabel("一器 · 一景 · 一次观察");footer->setProperty("role","hint");side->addWidget(footer);layout->addWidget(sidebar);
    auto *content=new QWidget;auto *column=new QVBoxLayout(content);column->setContentsMargins(28,18,28,20);column->setSpacing(16);
    auto *header=new QFrame;header->setObjectName("pageHeader");auto *head=new QHBoxLayout(header);head->setContentsMargins(2,8,0,20);head->setSpacing(22);auto *words=new QVBoxLayout;words->setContentsMargins(0,0,0,0);words->setSpacing(8);
    eyebrow_=new QLabel;eyebrow_->setProperty("role","eyebrow");title_=new QLabel;title_->setObjectName("pageTitle");description_=new QLabel;description_->setProperty("role","hint");description_->setWordWrap(true);words->addWidget(eyebrow_);words->addWidget(title_);words->addWidget(description_);head->addLayout(words,1);
    auto *modeArea=new QVBoxLayout;modeArea->setSpacing(6);auto *modeLabel=new QLabel("部署方式");modeLabel->setProperty("role","hint");modeArea->addWidget(modeLabel);mode->setFixedWidth(232);modeArea->addWidget(mode);head->addLayout(modeArea);column->addWidget(header);
    stack_->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Ignored);
    stack_->layout()->setSizeConstraint(QLayout::SetNoConstraint);stack_->setMinimumSize(940,700);
    auto *scroll=new QScrollArea;scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);scroll->setWidget(stack_);scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);column->addWidget(scroll,1);layout->addWidget(content,1);
    local_->tabBar()->hide();remote_->tabBar()->hide();local_->setStyleSheet("QTabWidget::pane {border:0;background:transparent;}");remote_->setStyleSheet("QTabWidget::pane {border:0;background:transparent;}");
    connect(navigation_,&QListWidget::currentRowChanged,this,[this](int index){if(index>=0)(stack_->currentIndex()==0?local_:remote_)->setCurrentIndex(index);});
    connect(stack_,&QStackedWidget::currentChanged,this,[this]{navigate();});connect(local_,&QTabWidget::currentChanged,this,[this]{if(stack_->currentIndex()==0)updateHeader();});connect(remote_,&QTabWidget::currentChanged,this,[this]{if(stack_->currentIndex()==1)updateHeader();});navigate();
}
void WorkbenchShell::navigate(){
    QSignalBlocker block(navigation_);navigation_->clear();auto titles=stack_->currentIndex()==0?localTitles:remoteTitles;
    for(int i=0;i<titles.size();++i){auto *item=new QListWidgetItem(QString("%1   %2").arg(i+1,2,10,QChar('0')).arg(titles[i]));item->setSizeHint(QSize(150,49));navigation_->addItem(item);}
    modeNote_->setText(stack_->currentIndex()==0?"单机工作室\n数据保存在本机":"协作工作室\n数据保存在服务器");updateHeader();
}
void WorkbenchShell::updateHeader(){
    const bool local=stack_->currentIndex()==0;auto index=(local?local_:remote_)->currentIndex();auto titles=local?localTitles:remoteTitles;auto descriptions=local?localDescriptions:remoteDescriptions;if(index<0||index>=titles.size())return;
    {QSignalBlocker block(navigation_);navigation_->setCurrentRow(index);}eyebrow_->setText(local?"LOCAL STUDIO / 本机":"SHARED STUDIO / 服务器");title_->setText(titles[index]);description_->setText(descriptions[index]);
}
