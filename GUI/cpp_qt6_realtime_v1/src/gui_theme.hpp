#pragma once
#include <QtGui/QColor>
#include <QtGui/QPalette>
#include <QtCore/QString>

namespace guitheme {
struct Theme {
    bool dark;
    QColor bg,panel,border,ink,muted,soft;
    explicit Theme(bool d=false):dark(d),bg(d?"#111923":"#f5f7fb"),
        panel(d?"#1a2432":"#ffffff"),border(d?"#354457":"#dfe5ee"),
        ink(d?"#e6edf6":"#172437"),muted(d?"#a3b2c7":"#66768a"),
        soft(d?"#243144":"#f0f3f8"){}
    QColor blue() const{return QColor(dark?"#60a5fa":"#2469c8");}
    QColor orange() const{return QColor(dark?"#f2ab68":"#db6329");}
    QColor green() const{return QColor(dark?"#8ce4ae":"#13713f");}
    QColor red() const{return QColor(dark?"#f3a5a5":"#ad3636");}
};
inline QPalette palette(const Theme& t){
    QPalette p;
    p.setColor(QPalette::Window,t.bg);p.setColor(QPalette::WindowText,t.ink);
    p.setColor(QPalette::Base,t.panel);p.setColor(QPalette::AlternateBase,t.soft);
    p.setColor(QPalette::Text,t.ink);p.setColor(QPalette::Button,t.panel);
    p.setColor(QPalette::ButtonText,t.ink);p.setColor(QPalette::Mid,t.border);
    p.setColor(QPalette::Highlight,QColor("#2469c8"));p.setColor(QPalette::HighlightedText,Qt::white);
    p.setColor(QPalette::ToolTipBase,t.panel);p.setColor(QPalette::ToolTipText,t.ink);
    p.setColor(QPalette::Disabled,QPalette::Text,t.muted);
    p.setColor(QPalette::Disabled,QPalette::ButtonText,t.muted);
    p.setColor(QPalette::Disabled,QPalette::WindowText,t.muted);
    return p;
}
inline QString sheet(const Theme& t){
    return QString::fromLatin1(R"QSS(
QMainWindow,QDialog,QWidget#appCentral {background:%1;color:%2;}
QLabel {color:%2;}
QLabel[visualRole="title"] {font-size:22px;font-weight:700;}
QLabel[visualRole="appTitle"] {font-size:16px;font-weight:700;}
QLabel[visualRole="heading"] {font-size:16px;font-weight:650;}
QLabel[visualRole="muted"] {color:%3;font-size:12px;}
QLabel[visualRole="logo"] {background:#20364f;color:white;border-radius:10px;font-size:25px;font-weight:700;}
QFrame[visualRole="panel"] {background:%4;border:1px solid %5;border-radius:12px;}
QGroupBox {background:%4;border:1px solid %5;border-radius:10px;margin-top:12px;padding:14px 8px 8px;font-weight:600;}
QGroupBox::title {subcontrol-origin:margin;left:12px;padding:0 5px;color:%2;background:%4;}
QPushButton {background:%4;color:%2;border:1px solid %5;border-radius:7px;padding:6px 10px;font-weight:600;}
QPushButton:hover {background:%6;border-color:%3;}
QPushButton:pressed {background:%5;}
QPushButton:disabled {background:%6;color:%3;}
QPushButton[visualRole="primary"] {background:#2469c8;color:white;border-color:#2469c8;}
QPushButton[visualRole="primary"]:hover {background:#1754a5;}
QPushButton[visualRole="danger"] {color:%8;border-color:%8;}
QPushButton[visualRole="primary"]:disabled,QPushButton[visualRole="danger"]:disabled {background:%6;color:%3;border-color:%5;}
QLineEdit,QComboBox,QSpinBox,QDoubleSpinBox,QPlainTextEdit,QTableWidget {background:%4;color:%2;border:1px solid %5;border-radius:6px;padding:5px;selection-background-color:#2469c8;selection-color:white;}
QLineEdit:focus,QComboBox:focus,QSpinBox:focus,QDoubleSpinBox:focus {border-color:#367ee0;}
QComboBox {padding:5px 27px 5px 8px;min-height:20px;}
QComboBox::drop-down {subcontrol-origin:border;subcontrol-position:top right;width:25px;border:0;}
QComboBox::down-arrow {image:url(:/gui/arrows/down.xpm);width:11px;height:7px;}
QComboBox QAbstractItemView {background:%4;color:%2;selection-background-color:#2469c8;selection-color:white;}
QSpinBox,QDoubleSpinBox {padding:4px 27px 4px 8px;min-height:24px;}
QSpinBox QLineEdit,QDoubleSpinBox QLineEdit {border:0;padding:0;background:transparent;}
QSpinBox::up-button,QDoubleSpinBox::up-button {subcontrol-origin:border;subcontrol-position:top right;width:23px;height:15px;margin:1px 1px 0 0;background:%6;border:0;border-top-right-radius:5px;}
QSpinBox::down-button,QDoubleSpinBox::down-button {subcontrol-origin:border;subcontrol-position:bottom right;width:23px;height:15px;margin:0 1px 1px 0;background:%6;border:0;border-bottom-right-radius:5px;}
QSpinBox::up-button:hover,QDoubleSpinBox::up-button:hover,QSpinBox::down-button:hover,QDoubleSpinBox::down-button:hover {background:%5;}
QSpinBox::up-button:pressed,QDoubleSpinBox::up-button:pressed,QSpinBox::down-button:pressed,QDoubleSpinBox::down-button:pressed {background:%3;}
QSpinBox::up-arrow,QDoubleSpinBox::up-arrow {image:url(:/gui/arrows/up.xpm);width:11px;height:7px;}
QSpinBox::down-arrow,QDoubleSpinBox::down-arrow {image:url(:/gui/arrows/down.xpm);width:11px;height:7px;}
QSpinBox::up-arrow:disabled,QDoubleSpinBox::up-arrow:disabled,QSpinBox::down-arrow:disabled,QDoubleSpinBox::down-arrow:disabled {image:none;}
QCheckBox {color:%2;spacing:6px;}
QPushButton[visualRole="channel"] {background:%6;color:%2;border:1px solid %5;border-radius:6px;padding:7px 10px;font-weight:600;}
QPushButton[visualRole="channel"]:hover {border-color:%3;}
QPushButton[visualRole="channel"]:focus {border:1px dashed #367ee0;}
QPushButton[visualRole="channel"]:checked {background:%9;color:%7;border:1px solid %7;}
QPushButton[visualRole="channel"]:checked:focus {border:1px dashed %7;}
QPushButton[visualRole="channel"]:pressed {background:%5;}
QPushButton[visualRole="channel"]:checked:pressed {background:%9;border-color:#367ee0;}
QPushButton[visualRole="channel"]:disabled {background:%6;color:%3;border-color:%5;}
QTabWidget::pane {background:%1;border:1px solid %5;border-radius:8px;top:-1px;}
QTabBar::tab {background:%4;color:%3;border:1px solid %5;border-radius:6px;padding:8px 16px;margin:0 4px 3px 0;font-weight:600;}
QTabBar::tab:selected {color:%2;border-color:#367ee0;background:%6;}
QTabBar::tab:hover:!selected {color:%2;background:%6;}
QTabBar#mainNavigation::tab {padding:8px 10px;margin:0 3px 0 0;}
QTableWidget {gridline-color:%5;alternate-background-color:%6;padding:0;}
QHeaderView::section {background:%6;color:%2;border:0;border-bottom:1px solid %5;border-right:1px solid %5;padding:7px;font-weight:600;}
QTableCornerButton::section {background:%6;border:0;}
QScrollArea {border:0;}
QSplitter::handle {background:%1;}
QStatusBar {background:%1;color:%3;}
QToolTip {background:%4;color:%2;border:1px solid %5;padding:4px;}
)QSS").arg(t.bg.name(),t.ink.name(),t.muted.name(),t.panel.name(),t.border.name(),t.soft.name(),t.green().name(),t.red().name(),QString(t.dark?"#18382a":"#e7f6ec"));
}
} // namespace guitheme
