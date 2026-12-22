#pragma once
// Mercury XU5 / PE1 native C++17 high-rate TC/TM GUI.
// Qt 6 Widgets + Network; firmware/PL images are never modified by this program.
#include "spikeulike.hpp"
#include "experiment_controller.hpp"
#include "experiment_config.hpp"
#include "dac_channel_selection.hpp"
#include "adc_display_controls.hpp"
#include "plot_zoom.hpp"
#include "hpu_event_monitor.hpp"
#include "signal_replay.hpp"
#include "replay_inspection_cache.hpp"
#include "replay_demo.hpp"
#include <QtCore/QTemporaryDir>
#include <QtCore/QSettings>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonArray>
#include <QtCore/QStringList>
#include <QtCore/QEvent>
#include <QtGui/QShortcut>
#include <QtGui/QKeyEvent>
#include <QtWidgets/QMenu>
#include <QtWidgets/QWidgetAction>
#include "replay_timeline.hpp"
#include "replay_controls.hpp"
#include "replay_playback.hpp"
#include "chip_editor.hpp"
#include "gui_theme.hpp"
#include "full_area_checkbox.hpp"
#include "channel_toggle.hpp"
#include "button_feedback.hpp"
#include "no_wheel_spinbox.hpp"
#include <QtWidgets/QFrame>
#include <QtCore/QDateTime>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QSaveFile>
#include <deque>
#include <QtCore/QPointer>
#include <QtCore/QTextStream>
#include <QtCore/QTimer>
#include <QtGui/QMouseEvent>
#include <QtGui/QClipboard>
#include <QtGui/QTextDocument>
#include <QtGui/QTextCursor>
#include <QtGui/QPainter>
#include <QtGui/QPixmap>
#include <QtGui/QIcon>
#include <QtGui/QFontDatabase>
#include <QtGui/QTextOption>
#include <QtGui/QWheelEvent>
#include <QtGui/QNativeGestureEvent>
#include <QtGui/QStyleHints>
#include <QtWidgets/QApplication>
#include <QtWidgets/QAbstractItemView>
#include <QtWidgets/QAbstractSpinBox>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDialog>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QGroupBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QMainWindow>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QScrollBar>
#include <QtWidgets/QSpinBox>
#include <QtWidgets/QSlider>
#include <QtWidgets/QSplitter>
#include <QtWidgets/QStackedWidget>
#include <QtCore/QSignalBlocker>
#include <QtWidgets/QTabWidget>
#include <QtWidgets/QTabBar>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QTableWidget>
#include <QtWidgets/QVBoxLayout>
#include <QtWidgets/QWidget>
#include <QtWidgets/QAbstractItemView>
#include <QtWidgets/QSizePolicy>
#include <algorithm>
#include <chrono>
#include <array>
#include <cmath>
#include <functional>
#include <future>
#include <sstream>
#include <streambuf>
#include <stdexcept>
#include <cstdint>
#include <limits>
#include <iterator>
#include <utility>
#include <memory>
#include <numeric>
#include <optional>
#include <string>
#include <vector>


namespace xu5gui {
// Fixed DAC conversion range for this GUI; the hardware API is configurable.
inline constexpr double GuiDacFullScaleV=1.8;
using namespace xu5;
inline QString sh(std::uint64_t n, int width=2){return "0x"+QString("%1").arg(qulonglong(n),width,16,QChar('0')).toUpper();}
inline QString signalString(std::string_view value){return QString::fromUtf8(value.data(),qsizetype(value.size()));}
inline QString adcSignalName(int adc,int channel){
    if(const auto* s=findAdcSignal(adc,channel))return signalString(s->name);
    return QString("ADC%1 CH%2").arg(adc).arg(channel);
}
inline QString adcSignalDetail(const AdcSignal& s){
    return QString("%1 | %2\nADC%3 %4 (CH%5) | Chip pin: %6\n%7")
        .arg(signalString(s.circuit),signalString(s.name)).arg(s.adc).arg(signalString(s.input)).arg(s.channel)
        .arg(signalString(s.chipPin)).arg(signalString(s.description));
}
inline QString shortSignalName(const AdcSignal& sig){
    auto name=signalString(sig.name);
    for(const auto* prefix:{"dbg_ana_sa_","dbg_ana_fa_","dbg_ana_ace_","dbg_ana_","grn_fed_ana_","grn_rnz_ana_","tst_"})
        if(name.startsWith(QLatin1String(prefix)))return name.mid(int(std::char_traits<char>::length(prefix)));
    return name;
}
inline constexpr std::array<std::string_view,9> SignalGroups{{"Voltage Generator","Taxel Inputs","Input Stage","ACE","SA","FA","GRN FED","GRN RNZ","Test Circuits"}};
inline QColor circuitColor(std::string_view circuit,bool dark){
    const auto& groups=SignalGroups;
    const std::array<const char*,9> darkColors{{"#50adff","#bf9bff","#43cbdc","#ffc06a","#45dfc9","#ce92ff","#f18dbb","#a9a9ff","#69d5b6"}};
    const std::array<const char*,9> lightColors{{"#1468ba","#7752b5","#087b91","#a0600b","#087d70","#8a43bc","#ad3b78","#5454b9","#197b60"}};
    auto it=std::find(groups.begin(),groups.end(),circuit);
    auto i=it==groups.end()?8u:std::size_t(it-groups.begin());
    return QColor(dark?darkColors[i]:lightColors[i]);
}
inline QColor blendColor(const QColor& base,const QColor& accent,double ratio){
    return QColor::fromRgbF(base.redF()*(1-ratio)+accent.redF()*ratio,
        base.greenF()*(1-ratio)+accent.greenF()*ratio,base.blueF()*(1-ratio)+accent.blueF()*ratio);
}
inline QString accentPanelStyle(const QString& object,const guitheme::Theme& theme,const QColor& accent,bool selected=false){
    const auto tint=blendColor(theme.panel,accent,selected?0.15:0.065);
    const auto border=blendColor(theme.border,accent,selected?0.9:0.57);
    return QString("QFrame#%1 { background:qlineargradient(x1:0,y1:0,x2:1,y2:1,stop:0 %2,stop:1 %3);"
                   "border:1px solid %4;border-left:3px solid %5;border-radius:10px; }")
        .arg(object,tint.name(),theme.panel.name(),border.name(),accent.name());
}
inline QString accentPillStyle(const guitheme::Theme& theme,const QColor& accent){
    return QString("background:%1;color:%2;border:0;border-radius:8px;padding:3px 7px;font-size:12px;font-weight:650;")
        .arg(blendColor(theme.panel,accent,theme.dark?0.20:0.10).name(),accent.name());
}
inline QString signalButtonStyle(const guitheme::Theme& theme,const QColor& accent){
    return QString("QPushButton {text-align:left;background:transparent;color:%1;border:1px solid transparent;"
        "border-radius:6px;padding:4px 8px;font-weight:500;}"
        "QPushButton:hover {background:%2;border-color:%3;}"
        "QPushButton:checked {background:%4;border-color:%5;color:%6;font-weight:650;}"
        "QPushButton:focus {border:1px dashed %5;}")
        .arg(theme.ink.name(),theme.soft.name(),theme.border.name(),
             blendColor(theme.panel,accent,theme.dark?0.22:0.12).name(),accent.name(),theme.ink.name());
}
inline QString stamp(){return QDateTime::currentDateTime().toString("HH:mm:ss");}
inline QLabel* lbl(QString s){return new QLabel(std::move(s));}
inline QLabel* visualLabel(QString s,const char* role){
    auto* l=lbl(std::move(s));l->setTextFormat(Qt::PlainText);l->setProperty("visualRole",QString::fromLatin1(role));return l;
}
inline QFrame* visualPanel(){
    auto* f=new QFrame;f->setProperty("visualRole",QString("panel"));return f;
}
inline QWidget* fieldCard(const QString& title,QWidget* control){
    auto* card=visualPanel();auto* l=new QVBoxLayout(card);l->setContentsMargins(9,7,9,7);l->setSpacing(5);
    l->addWidget(visualLabel(title,"muted"));l->addWidget(control);
    card->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    card->setMinimumWidth(120);
    return card;
}
inline QPushButton* visualButton(QPushButton* b,const char* role){
    b->setProperty("visualRole",QString::fromLatin1(role));return b;
}
inline QPushButton* btn(QString s,QObject* context,std::function<void()> f){
    auto* b=new QPushButton(std::move(s));b->setCursor(Qt::PointingHandCursor);QObject::connect(b,&QPushButton::clicked,context,[f=std::move(f)](){f();});return b;
}
inline QString fromHex(const Bytes& b){return QString::fromStdString(hex(b));}
inline int bitCount(unsigned n){int k=0;while(n){k+=int(n&1u);n>>=1;}return k;}
inline QString errorString(const std::exception&e){return QString::fromUtf8(e.what());}
inline void errorBox(QWidget* parent,const QString& e){QMessageBox::warning(parent,"SPIKEULIKE CHARACTERIZATION",e);}
inline void addLine(QPlainTextEdit* e,const QString&s){
    if(!e)return; e->appendPlainText(s);
}
inline QString recordingText(const RecordingStatus& status){
    if(!status.error.empty())return QString("INCOMPLETE: %1 | written %2 / queued %3 | dropped %4 | %5")
        .arg(QString::fromStdString(status.error)).arg(qulonglong(status.written)).arg(qulonglong(status.queued))
        .arg(qulonglong(status.dropped)).arg(QString::fromStdString(status.path));
    if(status.path.empty())return "Not recording";
    return QString("%1 | written %2 / queued %3 | %4").arg(status.active?"REC":"Stopped")
        .arg(qulonglong(status.written)).arg(qulonglong(status.queued)).arg(QString::fromStdString(status.path));
}
inline void initLog(QPlainTextEdit* log){log->setReadOnly(true);log->document()->setMaximumBlockCount(1000);log->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));}
inline QDoubleSpinBox* dbl(double initial,double min,double max,int decimals=3){
    auto*b=new guitheme::NoWheelDoubleSpinBox;
    b->setDecimals(decimals);b->setRange(min,max);b->setValue(initial);
    b->setKeyboardTracking(false);return b;
}

inline void setRecordingButton(QPushButton* button,bool active,const QString& text){
    static const QIcon dot=[](){
        QPixmap pixmap(12,12);pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);painter.setBrush(QColor("#e5484d"));
        painter.drawEllipse(QRectF(2,2,8,8));painter.end();
        return QIcon(pixmap);
    }();
    if(button->text()!=text)button->setText(text);
    if(active){
        if(button->icon().cacheKey()!=dot.cacheKey()){
            button->setIcon(dot);button->setIconSize(QSize(12,12));
        }
    }else if(!button->icon().isNull())button->setIcon(QIcon());
}
} // namespace xu5gui
