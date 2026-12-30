#include "ui_theme.h"
#include <QtWidgets>

void StudioTheme::apply(QApplication &app){
    if(app.property("studioTheme").toBool())return;
    app.setProperty("studioTheme",true);app.setStyle("Fusion");
    QPalette palette;palette.setColor(QPalette::Window,QColor("#F3F0E8"));palette.setColor(QPalette::WindowText,QColor("#333A33"));palette.setColor(QPalette::Base,QColor("#FBFAF6"));palette.setColor(QPalette::AlternateBase,QColor("#F5F2EB"));palette.setColor(QPalette::Text,QColor("#333A33"));palette.setColor(QPalette::Button,QColor("#F7F5EF"));palette.setColor(QPalette::ButtonText,QColor("#3F493D"));palette.setColor(QPalette::Highlight,QColor("#DCE4D6"));palette.setColor(QPalette::HighlightedText,QColor("#2F432F"));palette.setColor(QPalette::Disabled,QPalette::Text,QColor("#A49F93"));app.setPalette(palette);
    app.setStyleSheet(R"QSS(
QWidget { color:#333A33; font-family:'Microsoft YaHei UI','Microsoft YaHei','Noto Sans CJK SC'; font-size:13px; }
QMainWindow, QDialog { background:#F3F0E8; }
QLabel { background:transparent; border:0; }
QLabel[role="eyebrow"] { color:#8B887B; font-size:10px; }
QLabel[role="hint"] { color:#77796D; font-size:12px; }
QLabel[role="status"] { color:#5C6C51; background:#EAEFDF; border:1px solid #DEE5D3; border-radius:6px; padding:8px 12px; }
QLabel[state="error"] { color:#8B4F3D; background:#F5EAE2; border-color:#DDC7B8; }
QFrame#sidebar { background:#EAE7DC; border:0; border-right:1px solid #DCD7CA; }
QLabel#brand { font-family:'Georgia'; font-size:26px; color:#394334; }
QLabel#pageTitle { font-family:'SimSun','Noto Serif CJK SC'; font-size:28px; color:#354130; }
QLabel#brandCaption { font-size:11px; color:#7A7C6C; }
QLabel#modeNote { color:#737A68; font-size:11px; padding:12px 0; }
QListWidget#studioNavigation { background:transparent; border:0; outline:0; }
QListWidget#studioNavigation::item { padding:13px 11px; margin:3px 0; border-radius:5px; color:#727666; border-left:2px solid transparent; }
QListWidget#studioNavigation::item:hover { background:#E2E4D6; color:#3C5039; }
QListWidget#studioNavigation::item:selected { background:#DDE3D2; color:#354B32; border-left:2px solid #7D8B68; }
QFrame#pageHeader { background:transparent; border:0; border-bottom:1px solid #DDD8CC; }
QFrame#connectionCard { background:#ECEFE3; border:1px solid #DCE2D0; border-radius:8px; }
QLineEdit, QComboBox, QSpinBox, QDoubleSpinBox { background:#FCFBF7; border:1px solid #D9D4C7; border-radius:6px; padding:6px 9px; min-height:21px; selection-background-color:#DCE4D6; selection-color:#2F432F; }
QLineEdit:focus, QComboBox:focus, QSpinBox:focus, QDoubleSpinBox:focus { border:1px solid #889477; background:#FFFFFF; }
QLineEdit:disabled, QComboBox:disabled, QSpinBox:disabled, QDoubleSpinBox:disabled { background:#EFEEE6; color:#999B8E; border-color:#E0DDD2; }
QComboBox::drop-down { border:0; width:23px; }
QComboBox QAbstractItemView { background:#FBFAF6; border:1px solid #D5D7C8; padding:5px; selection-background-color:#E2E7D8; selection-color:#344631; }
QPushButton { background:#F8F6F0; color:#56614E; border:1px solid #D5D5C7; border-radius:6px; min-height:21px; padding:7px 13px; }
QPushButton:hover { background:#E9EEDD; border-color:#A9B29A; }
QPushButton:pressed { background:#DEE6D2; }
QPushButton:focus { border-color:#7E8F6F; }
QPushButton:disabled { background:#EEEDE5; color:#AAA99D; border-color:#E0DED3; }
QPushButton[role="primary"] { background:#586D50; color:#FCFAF2; border-color:#586D50; }
QPushButton[role="primary"]:hover { background:#475E40; border-color:#475E40; }
QPushButton[role="primary"]:disabled { background:#C8CFBE; color:#F5F4EA; border-color:#C8CFBE; }
QPushButton[role="danger"] { color:#9B614C; background:#F6EDE5; border-color:#DBC6B7; }
QPushButton[role="danger"]:hover { background:#EEDDD0; }
QPushButton[role="quiet"] { background:transparent; border-color:transparent; color:#707A62; padding:5px 8px; }
QPushButton[role="quiet"]:hover { background:#E8EBDD; border-color:#DBDFCF; }
QToolButton { background:transparent; color:#777C6A; border:0; padding:5px; text-align:left; }
QToolButton:hover { color:#405636; }
QCheckBox { spacing:8px; color:#747B68; padding:3px; }
QCheckBox::indicator { width:15px; height:15px; border:1px solid #BABFA9; background:#F9F8F1; border-radius:3px; }
QCheckBox::indicator:checked { background:#7C8E68; border-color:#7C8E68; }
QTabWidget::pane { background:#FBFAF6; border:1px solid #DDD9CE; border-radius:7px; top:-1px; }
QTabBar::tab { background:transparent; color:#7B806E; border:0; border-bottom:2px solid transparent; padding:9px 15px; margin-right:5px; }
QTabBar::tab:selected { color:#425B39; border-bottom:2px solid #8B9B77; background:#EBEFDF; }
QTabBar::tab:hover { background:#F0F1E7; }
QTableWidget, QTableView, QListWidget, QTreeView { background:#FCFBF7; alternate-background-color:#F6F3ED; border:1px solid #DFDBCF; border-radius:7px; gridline-color:transparent; selection-background-color:#E0E7D6; selection-color:#344631; outline:0; }
QTableWidget::item, QTableView::item { padding:7px 9px; border:0; }
QTableWidget::item:selected, QTableView::item:selected { background:#DFE7D3; color:#344631; }
QHeaderView::section { background:#F0EEE4; color:#727965; border:0; border-bottom:1px solid #DFDCCF; padding:9px 8px; font-size:12px; }
QTableCornerButton::section { background:#F0EEE4; border:0; }
QPlainTextEdit { background:#F6F4EC; color:#68705D; border:1px solid #E0DDD1; border-radius:7px; padding:10px; font-family:'Consolas','Microsoft YaHei UI'; font-size:12px; selection-background-color:#DDE4D3; }
QProgressBar { border:0; background:#E4E5D7; border-radius:3px; min-height:5px; max-height:5px; color:transparent; }
QProgressBar::chunk { background:#84966E; border-radius:3px; }
QSplitter::handle { background:transparent; width:12px; height:12px; }
QSplitter::handle:hover { background:#DDDCCC; }
QLabel#resultImage { background:#E8E4D9; color:#8E9280; border:1px solid #DCD8CB; border-radius:8px; padding:8px; }
QGraphicsView { background:#E8E4D9; border:1px solid #DCD8CB; border-radius:7px; }
QScrollArea { background:transparent; border:0; }
QScrollBar:vertical { background:transparent; width:8px; margin:2px; }
QScrollBar::handle:vertical { background:#CECFC0; border-radius:3px; min-height:35px; }
QScrollBar::handle:vertical:hover { background:#A8B094; }
QScrollBar:horizontal { background:transparent; height:8px; margin:2px; }
QScrollBar::handle:horizontal { background:#CECFC0; border-radius:3px; min-width:35px; }
QScrollBar::add-line, QScrollBar::sub-line { width:0; height:0; }
QScrollBar::add-page, QScrollBar::sub-page { background:transparent; }
QToolTip { background:#F8F6ED; color:#536047; border:1px solid #D9D6C7; padding:7px; }
)QSS");
}
void StudioTheme::primary(QWidget *widget){widget->setProperty("role","primary");}
void StudioTheme::quiet(QWidget *widget){widget->setProperty("role","quiet");}
void StudioTheme::foldLog(QBoxLayout *layout,QPlainTextEdit *log){
    layout->removeWidget(log);auto *button=new QToolButton;button->setText("运行日志");button->setCheckable(true);button->setArrowType(Qt::RightArrow);button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);layout->addWidget(button);layout->addWidget(log);log->hide();
    QObject::connect(button,&QToolButton::toggled,log,[button,log](bool open){log->setVisible(open);button->setArrowType(open?Qt::DownArrow:Qt::RightArrow);});
}
void StudioTheme::polish(QWidget *root){
    for(auto *layout:root->findChildren<QLayout*>()){
        if(qobject_cast<QVBoxLayout*>(layout)){layout->setSpacing(12);if(layout->parentWidget()&&layout==layout->parentWidget()->layout())layout->setContentsMargins(18,16,18,16);}
        if(auto *form=qobject_cast<QFormLayout*>(layout)){form->setHorizontalSpacing(18);form->setVerticalSpacing(9);form->setLabelAlignment(Qt::AlignLeft|Qt::AlignVCenter);}
    }
    for(auto *table:root->findChildren<QTableWidget*>()){table->setShowGrid(false);table->setAlternatingRowColors(true);table->verticalHeader()->hide();table->verticalHeader()->setDefaultSectionSize(36);table->horizontalHeader()->setMinimumSectionSize(84);table->setCornerButtonEnabled(false);}
    for(auto *bar:root->findChildren<QProgressBar*>())bar->setTextVisible(false);
    for(auto *button:root->findChildren<QPushButton*>()){
        const auto t=button->text();
        if(t.contains("开始")||t.contains("提交到")||t.contains("登录服务器")||t.contains("用 LabelMe")||t.contains("用本机 LabelMe")||t.contains("上传已保存"))primary(button);
        else if(t.startsWith("停止"))button->setProperty("role","danger");
        else if(t.contains("打开")||t.contains("刷新")||t.contains("恢复")||t.contains("适应"))quiet(button);
    }
}
PaperSurface::PaperSurface(QWidget *parent):QWidget(parent){setAttribute(Qt::WA_OpaquePaintEvent);}
void PaperSurface::paintEvent(QPaintEvent *){
    static QPixmap paper=[](){QPixmap tile(160,160);tile.fill(QColor("#F3F0E8"));QPainter painter(&tile);quint32 seed=1627;for(int i=0;i<900;++i){seed=seed*1664525u+1013904223u;int x=int(seed%160);seed=seed*1664525u+1013904223u;int y=int(seed%160);painter.setPen(QColor(92,89,66,7));painter.drawPoint(x,y);}return tile;}();
    QPainter p(this);p.fillRect(rect(),QBrush(paper));
}
