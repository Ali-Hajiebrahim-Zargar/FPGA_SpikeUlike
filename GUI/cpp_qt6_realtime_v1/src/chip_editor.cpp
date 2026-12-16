#include "chip_editor.hpp"
#include "experiment_config.hpp"
#include "programming_status_widget.hpp"
#include "chip_display.hpp"
#include "taxel_selection.hpp"
#include "gui_theme.hpp"
#include "full_area_checkbox.hpp"
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QLocale>
#include <QtCore/QVariant>
#include <QtGui/QPalette>
#include <QtCore/QStringList>
#include <QtCore/QSaveFile>
#include <QtCore/QSignalBlocker>
#include <QtCore/QTimer>
#include <QtGui/QClipboard>
#include <QtGui/QPainter>
#include <QtGui/QFontDatabase>
#include <QtGui/QTextDocument>
#include <QtWidgets/QAbstractButton>
#include <QtWidgets/QApplication>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QFrame>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QInputDialog>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QScrollBar>
#include <QtWidgets/QSpinBox>
#include <QtWidgets/QSplitter>
#include <QtWidgets/QVBoxLayout>
#include <algorithm>
#include <array>
#include <cmath>
#include <set>
#include <map>
#include <optional>

namespace {
using spikeulike::Block;
using spikeulike::ConfigurationEditor;
using chipdisplay::displayUnitName;
namespace json=boost::json;
const std::array<QString,6> titles{"Output buffers","Taxel array","SA direct pad","PAER encoder","Voltage generators","Bias generator"};
const std::array<QColor,6> accents{QColor("#64748b"),QColor("#0f9488"),QColor("#b68924"),QColor("#9260cc"),QColor("#367ee0"),QColor("#b65e39")};
constexpr std::array<int,6> widths{23,2508,1,5,54,780};
constexpr std::array<int,6> counts{23,66,1,1,6,65};
QString q(const std::string& s){return QString::fromStdString(s);}
QString n(std::size_t v){return QString::number(qulonglong(v));}
std::filesystem::path fs(const QString& s){return std::filesystem::u8path(s.toUtf8().constData());}
using guitheme::Theme;
QColor mix(QColor a,QColor b,double t){return QColor::fromRgbF(a.redF()*(1-t)+b.redF()*t,a.greenF()*(1-t)+b.greenF()*t,a.blueF()*(1-t)+b.blueF()*t);}
QColor fieldColor(const spikeulike::BitRecord& r){
    const auto f=chipdisplay::fieldName(r);
    if(f.rfind("FA /",0)==0||f.find("Current fraction")!=std::string::npos||f=="Voltage Ladder")return accents[4];
    if(f.rfind("SA /",0)==0||f.find("Master current")!=std::string::npos)return accents[1];
    if(f.find("Pseudo")!=std::string::npos||r.block==Block::Paer)return accents[3];
    if(f.find("ACE")!=std::string::npos||f.find("NMOS")!=std::string::npos||f.find("Pad")!=std::string::npos)return accents[2];
    return accents[0];
}
QLabel* label(const QString& text={},const char* role=nullptr){
    auto* l=new QLabel(text);l->setTextFormat(Qt::PlainText);if(role)l->setObjectName(role);return l;
}
QPushButton* button(const QString& text,bool primary=false){
    auto* b=new QPushButton(text);b->setCursor(Qt::PointingHandCursor);if(primary)b->setObjectName("primary");return b;
}
QFrame* panel(const char* name="panel"){auto* f=new QFrame;f->setObjectName(name);return f;}
void clear(QLayout* l){
    while(auto* item=l->takeAt(0)){
        if(auto* w=item->widget()){w->hide();w->deleteLater();}
        if(auto* child=item->layout())clear(child);
        delete item;
    }
}
QVBoxLayout* column(QWidget* w,int margin=0,int spacing=8){
    auto* l=new QVBoxLayout(w);l->setContentsMargins(margin,margin,margin,margin);l->setSpacing(spacing);return l;
}
QString valueText(const json::value& v){
    if(v.is_null())return "Unavailable";
    if(v.is_number())return QString::number(v.to_number<double>(), 'g', 8);
    if(v.is_string())return q(chipdisplay::str(v));
    return q(json::serialize(v));
}
QString currentText(double amps){
    const std::array<double,5> scales{1e-3,1e-6,1e-9,1e-12,1e-15};
    const std::array<QString,5> units{"mA","µA","nA","pA","fA"};
    if(amps==0)return "0 A";
    if(std::abs(amps)>=1)return QString::number(amps,'g',5)+" A";
    for(std::size_t i=0;i<scales.size();++i)
        if(std::abs(amps)>=scales[i]||i+1==scales.size())
            return QString::number(amps/scales[i],'g',5)+" "+units[i];
    return QString::number(amps,'g',5)+" A";
}
struct Unit {std::size_t id,first,length;QString name;};
// Presentation only: retain physical chain indices and configuration order.
const QStringList biasGroups{"Master bias","Input buffers / R2R","FA","SA","ACE","DC bias","Output buffers","GRN FED","GRN RNZ","Test circuits","Other biases"};
QString biasGroup(const QString& name){
    const auto key=name.toLower();
    if(key=="ngb_master")return biasGroups[0];
    if(key=="ngb_r2r"||key=="pgb_r2r")return biasGroups[1];
    if(key.startsWith("ngb_fa_")||key.startsWith("pgb_fa_"))return biasGroups[2];
    if(key.startsWith("ngb_sa_")||key.startsWith("pgb_sa_"))return biasGroups[3];
    if(key.startsWith("ngb_ace_")||key.startsWith("pgb_ace_"))return biasGroups[4];
    if(key=="ngb_dc"||key=="pgb_dc")return biasGroups[5];
    if(key=="all_ngb_buf")return biasGroups[6];
    if(key.startsWith("grn_fed_"))return biasGroups[7];
    if(key.startsWith("grn_rnz_"))return biasGroups[8];
    if(key.startsWith("tst_"))return biasGroups[9];
    return biasGroups[10];
}
class Card final:public QAbstractButton {
public:
    Theme theme;QColor accent;QString title,subtitle,metric;
    QStringList lines;
    std::vector<std::pair<QString,bool>> states;
    bool selected=false,bulk=false,multiMode=false,modified=false,large=false;
    explicit Card(QWidget* parent=nullptr):QAbstractButton(parent){setCursor(Qt::PointingHandCursor);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);}
    QSize sizeHint()const override{
        if(large)return QSize(130,66);
        return QSize(160,51+19*int(lines.size())+23*int((states.size()+2)/3));
    }
    QSize minimumSizeHint()const override{return large?QSize(95,66):QSize(145,sizeHint().height());}
protected:
    void paintEvent(QPaintEvent*)override{
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        auto r=QRectF(rect()).adjusted(2,2,-2,-2);
        QColor edge=selected||bulk||underMouse()?accent:theme.border;
        p.setPen(QPen(edge,selected||bulk?2:1));p.setBrush(selected||bulk?mix(theme.panel,accent,.09):underMouse()?mix(theme.panel,accent,.05):theme.panel);p.drawRoundedRect(r,8,8);
        if(modified){p.setBrush(Qt::NoBrush);p.setPen(QPen(QColor("#d38a22"),1));p.drawRoundedRect(r.adjusted(-1,-1,1,1),8,8);}
        if(hasFocus()){p.setBrush(Qt::NoBrush);p.setPen(QPen(theme.ink,1,Qt::DashLine));p.drawRoundedRect(r.adjusted(3,3,-3,-3),5,5);}
        QFont font=p.font();font.setPixelSize(large?12:11);font.setWeight(QFont::DemiBold);p.setFont(font);p.setPen(theme.ink);
        int x=large?23:9;
        if(large){p.setPen(Qt::NoPen);p.setBrush(accent);p.drawRoundedRect(QRectF(10,10,8,8),2,2);p.setPen(theme.ink);}
        if(large)p.drawText(QRect(x,4,width()-x-7,25),int(Qt::AlignLeft)|int(Qt::AlignVCenter)|int(Qt::TextWordWrap),title);
        else{
            const int tw=width()-x-7-(multiMode?23:0);
            p.drawText(QRect(x,7,tw,19),Qt::AlignLeft|Qt::AlignVCenter,p.fontMetrics().elidedText(title,Qt::ElideRight,tw));
            if(multiMode){
                QRectF check(width()-25,8,16,16);
                p.setPen(QPen(bulk?accent:theme.muted,1.5));p.setBrush(bulk?accent:theme.panel);p.drawRoundedRect(check,3,3);
                if(bulk){
                    p.setPen(QPen(Qt::white,2,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
                    p.drawLine(check.topLeft()+QPointF(3,8),check.topLeft()+QPointF(7,12));
                    p.drawLine(check.topLeft()+QPointF(7,12),check.topLeft()+QPointF(13,4));
                }
            }
        }
        if(large){
            font.setPixelSize(19);p.setFont(font);p.drawText(QRect(10,27,width()-20,23),Qt::AlignLeft|Qt::AlignVCenter,metric);
        }else{
            int y=29;
            font.setPixelSize(11);font.setWeight(QFont::Normal);p.setFont(font);
            for(const auto& line:lines){
                p.setPen(theme.ink);
                p.drawText(QRect(9,y,width()-18,18),Qt::AlignLeft|Qt::AlignVCenter,p.fontMetrics().elidedText(line,Qt::ElideRight,width()-18));
                y+=19;
            }
            const int cols=std::min(3,int(states.size()));
            if(cols){
                const int chipWidth=(width()-18-(cols-1)*3)/cols;
                font.setPixelSize(10);font.setWeight(QFont::DemiBold);p.setFont(font);
                for(std::size_t i=0;i<states.size();++i){
                    const auto& state=states[i];
                    QRect chip(9+int(i%cols)*(chipWidth+3),y+int(i/cols)*23,chipWidth,20);
                    p.setPen(Qt::NoPen);p.setBrush(QColor(state.second?(theme.dark?"#18382a":"#e7f6ec"):(theme.dark?"#402526":"#fcecec")));
                    p.drawRoundedRect(chip,4,4);p.setPen(state.second?theme.green():theme.red());
                    p.drawText(chip,Qt::AlignCenter,p.fontMetrics().elidedText(state.first,Qt::ElideRight,chipWidth-4));
                }
                y+=23*int((states.size()+cols-1)/cols);
            }
            font.setPixelSize(10);font.setWeight(QFont::Normal);p.setFont(font);
            p.setPen(modified?QColor("#d38a22"):theme.muted);
            p.drawText(QRect(9,y,width()-18,18),Qt::AlignLeft|Qt::AlignVCenter,p.fontMetrics().elidedText(subtitle,Qt::ElideRight,width()-18));
            return;
        }
        font.setPixelSize(10);font.setWeight(QFont::Normal);p.setFont(font);p.setPen(modified?QColor("#d38a22"):theme.muted);
        p.drawText(QRect(9,48,width()-18,15),int(Qt::AlignLeft)|int(Qt::AlignVCenter)|int(Qt::TextWordWrap),subtitle);
    }
};
QString stylesheet(const Theme& t){
    QString s=QString::fromLatin1(R"QSS(
#chipEditor,#chipBody {background:%1;color:%2;font-size:14px;}
#chipEditor QLabel {color:%2;background:transparent;}
#chipEditor QLabel#muted {color:%3;font-size:12px;}
#chipEditor QLabel#title {font-size:24px;font-weight:700;}
#chipEditor QLabel#heading {font-size:17px;font-weight:650;}
#chipEditor QLabel#big {font-size:28px;font-weight:700;}
#chipEditor QLabel#logo {background:#20364f;color:white;border-radius:12px;font-size:28px;font-weight:750;}
#chipEditor QFrame#panel {background:%4;border:1px solid %5;border-radius:12px;}
#chipEditor QFrame#soft {background:%6;border-radius:7px;}
#chipEditor QFrame#parameter {background:%4;border:1px solid %5;border-radius:6px;}
#chipEditor QPushButton {background:%4;color:%2;border:1px solid %5;border-radius:7px;padding:7px 10px;font-size:12px;font-weight:600;}
#chipEditor QPushButton:hover {background:%6;border-color:%3;}
#chipEditor QPushButton:disabled {color:%3;background:%6;}
#chipEditor QPushButton#primary {background:#2469c8;color:white;border-color:#2469c8;}
#chipEditor QPushButton#primary:disabled {background:%6;color:%3;border-color:%5;}
#chipEditor QLineEdit,#chipEditor QComboBox,#chipEditor QPlainTextEdit {background:%1;color:%2;border:1px solid %5;border-radius:5px;padding:6px;selection-background-color:#2469c8;selection-color:white;}
#chipEditor QComboBox {padding:6px 26px 6px 7px;min-height:18px;}
#chipEditor QComboBox::drop-down {subcontrol-origin:border;subcontrol-position:top right;width:25px;border:0;background:transparent;}
#chipEditor QSpinBox QLineEdit {border:0;padding:0;background:transparent;}
#chipEditor QComboBox QAbstractItemView {background:%4;color:%2;selection-background-color:#2469c8;selection-color:white;}
#chipEditor QCheckBox {color:%2;background:transparent;}
#chipEditor QScrollArea {border:none;background:transparent;}
#chipEditor QSplitter::handle {background:transparent;width:10px;}
)QSS").arg(t.bg.name(),t.ink.name(),t.muted.name(),t.panel.name(),t.border.name(),t.soft.name());
    return s;
}
} // namespace

struct ChipEditor::Impl {
    ChipEditor* self;Program program;ConfigurationEditor model;
    Theme theme;bool multiple=false;
    Block block=Block::Taxels;std::size_t focused=65,bit=23;
    std::set<std::size_t> selected;
    QString directory,lastQueued,embeddedSource;
    guitheme::ProgrammingStatusWidget* programStatus{};
    bool programmingBusy=false;
    QLabel *summary{},*notice{},*path{},*supplies{},*unitTitle{},*unitSub{},*match{},*crumb{},*instance{},*range{},*detail{},*ic{};
    QPushButton *programBtn{},*reload{},*saveBtn{},*undo{},*redo{},*reset{},*exportAll{},*exportBlock{},*copyUnit{},*exportUnit{},*previous{},*next{};
    QCheckBox *bulkToggle{},*selectedOnly{};QWidget *bulkOptions{},*bulkPanel{},*numberPanel{},*numberControls{};
    QLabel *selectionCount{},*rangeError{};
    QLineEdit* rangeInput{};QComboBox* rangeMode{};QPushButton* gridToggle{};
    std::array<QPushButton*,66> numberButtons{};
    std::map<std::size_t,std::size_t> taxelIds; // displayed number -> model index
    std::optional<std::size_t> selectionAnchor;
    QLineEdit* search{};QComboBox* unitFilter{};
    QPushButton* detailsToggle{};QWidget *detailsPanel{},*disclosure{};QLabel* detailsSummary{};
    QHBoxLayout* map{};QGridLayout *blocks{},*units{},*parameters{},*fields{},*results{};
    QVBoxLayout* inspector{};QLabel* rawSequence{};
    QScrollArea *unitScroll{},*inspectorScroll{};
    QStringList log;
    void appendLog(const QString& text){
        log.append(text);while(log.size()>1000)log.removeFirst();
        notice->setToolTip(text);
    }
    std::vector<Unit> records;
    std::vector<std::pair<std::size_t,QPushButton*>> bitButtons;
    std::vector<std::pair<std::size_t,Card*>> unitCards;
    std::optional<Block> drawnUnitBlock;
    std::uint64_t unitDrawRevision=0;
    std::vector<QLabel*> unitGroupHeadings;
    json::object ideal;

    Impl(ChipEditor* owner,Program callback):self(owner),program(std::move(callback)){build();}
    template<class F> void connectButton(QPushButton* b,F action){QObject::connect(b,&QPushButton::clicked,self,std::move(action));}
    void build(){
        self->setObjectName("chipEditor");self->setAttribute(Qt::WA_StyledBackground);
        auto* page=column(self,8,8);
        auto* toolbar=panel();auto* tool=column(toolbar,10,5);
        auto* configRow=new QHBoxLayout;configRow->setSpacing(8);
        configRow->addWidget(label("Working configuration","muted"));
        path=label("No configuration loaded");path->setTextInteractionFlags(Qt::TextSelectableByMouse);
        path->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);configRow->addWidget(path,1);
        supplies=label({},"muted");configRow->addWidget(supplies);tool->addLayout(configRow);
        summary=label("No configuration loaded","muted");summary->setWordWrap(true);
        auto* actions=new QGridLayout;actions->setSpacing(6);
        auto* open=button("Open configuration");reload=button("Reload");saveBtn=button("Save configuration",true);undo=button("Undo");redo=button("Redo");reset=button("Reset");
        exportAll=button("Export all bits");programBtn=button("Program chip",true);
        std::array<QPushButton*,8> actionButtons{open,reload,undo,redo,reset,saveBtn,exportAll,programBtn};
        for(int i=0;i<8;++i)actions->addWidget(actionButtons[std::size_t(i)],0,i);
        tool->addLayout(actions);tool->addWidget(summary);
        notice=label("Changes stay offline until Program chip.","muted");notice->setWordWrap(true);
        tool->addWidget(notice);
        programStatus=new guitheme::ProgrammingStatusWidget;tool->addWidget(programStatus);
        page->addWidget(toolbar);
        auto* overview=panel();auto* ov=column(overview,10,4);
        auto* heading=new QHBoxLayout;heading->addWidget(label("Programming chain","heading"));
        heading->addWidget(label("Transmission order · First bit on the left","muted"),1);
        heading->addWidget(label("3,371 configuration bits","heading"));ov->addLayout(heading);
        map=new QHBoxLayout;map->setSpacing(2);ov->addLayout(map);
        auto* ends=new QHBoxLayout;ends->addWidget(label("0 · First transmitted","muted"));ends->addStretch();ends->addWidget(label("Last transmitted · 3370","muted"));ov->addLayout(ends);
        blocks=new QGridLayout;blocks->setSpacing(5);ov->addLayout(blocks);page->addWidget(overview);
        auto* split=new QSplitter(Qt::Horizontal);split->setChildrenCollapsible(false);
        auto* left=panel();auto* ll=column(left,10,5);unitTitle=label("Taxel array","heading");unitSub=label({},"muted");ll->addWidget(unitTitle);ll->addWidget(unitSub);
        auto* filters=new QHBoxLayout;filters->setSpacing(5);
        search=new QLineEdit;search->setPlaceholderText("Search by name…");filters->addWidget(search,1);
        unitFilter=new QComboBox;filters->addWidget(unitFilter);ll->addLayout(filters);
        auto* stateLegend=label("Green: enabled / on    Red: disabled / off    Orange: changed bits","muted");
        stateLegend->setWordWrap(true);ll->addWidget(stateLegend);
        bulkPanel=panel("soft");auto* bl=column(bulkPanel,6,4);
        auto* modeRow=new QHBoxLayout;bulkToggle=new guitheme::FullAreaCheckBox("Edit multiple taxels");modeRow->addWidget(bulkToggle,1);
        selectionCount=label({},"muted");modeRow->addWidget(selectionCount);bl->addLayout(modeRow);
        bulkOptions=new QWidget;auto* bo=column(bulkOptions,0,4);
        auto* br=new QHBoxLayout;auto* all=button("All");auto* none=button("Clear");auto* invert=button("Invert");auto* filtered=button("Add filtered");
        all->setToolTip("Select all 66 taxels");none->setToolTip("Clear the entire selection");invert->setToolTip("Invert selection across all taxels");filtered->setToolTip("Add taxels matching the name search and instance filter, even if hidden by Selected only");
        for(auto* b:{all,none,invert,filtered})br->addWidget(b);bo->addLayout(br);
        selectedOnly=new guitheme::FullAreaCheckBox("Show selected only");bo->addWidget(selectedOnly);
        numberControls=new QWidget;auto* nc=column(numberControls,0,4);
        rangeInput=new QLineEdit;rangeInput->setPlaceholderText("1-10, 25, 33-40");nc->addWidget(rangeInput);
        auto* rr=new QHBoxLayout;rangeMode=new QComboBox;rangeMode->addItems({"Replace","Add","Remove"});rr->addWidget(rangeMode,1);
        auto* applyRange=button("Apply range");rr->addWidget(applyRange);nc->addLayout(rr);
        gridToggle=button("Show number grid");gridToggle->setCheckable(true);nc->addWidget(gridToggle);bo->addWidget(numberControls);
        rangeError=label({},"muted");rangeError->setWordWrap(true);rangeError->hide();bo->addWidget(rangeError);
        bl->addWidget(bulkOptions);ll->addWidget(bulkPanel);
        unitScroll=new QScrollArea;unitScroll->setWidgetResizable(true);unitScroll->setMinimumHeight(80);
        auto* unitBody=new QWidget;auto* unitOuter=column(unitBody,3,4);
        numberPanel=panel("soft");auto* np=column(numberPanel,5,3);
        np->addWidget(label("Taxel numbers · Shift-click to add a range","muted"));
        auto* numbers=new QGridLayout;numbers->setSpacing(2);
        for(std::size_t i=0;i<numberButtons.size();++i){
            auto* b=button(n(i+1));b->setCheckable(true);b->setMinimumWidth(0);b->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
            numbers->addWidget(b,int(i/11),int(i%11));numberButtons[i]=b;
            connectButton(b,[this,i](){auto it=taxelIds.find(i+1);if(it!=taxelIds.end())toggleTaxel(it->second);});
        }
        np->addLayout(numbers);unitOuter->addWidget(numberPanel);numberPanel->hide();
        units=new QGridLayout;units->setSpacing(5);unitOuter->addLayout(units);unitOuter->addStretch();unitScroll->setWidget(unitBody);ll->addWidget(unitScroll,1);
        auto* lf=new QHBoxLayout;match=label({},"muted");lf->addWidget(match,1);exportBlock=button("Export block");lf->addWidget(exportBlock);ll->addLayout(lf);
        split->addWidget(left);
        auto* right=panel();auto* rightLayout=column(right,4,0);
        inspectorScroll=new QScrollArea;inspectorScroll->setWidgetResizable(true);inspectorScroll->setMinimumHeight(80);
        auto* inspectorBody=new QWidget;inspector=column(inspectorBody,8,7);
        inspectorScroll->setWidget(inspectorBody);rightLayout->addWidget(inspectorScroll,1);
        crumb=label({},"muted");instance=label({},"title");range=label({},"muted");inspector->addWidget(crumb);inspector->addWidget(instance);inspector->addWidget(range);
        parameters=new QGridLayout;parameters->setSpacing(7);inspector->addLayout(parameters);
        results=new QGridLayout;results->setSpacing(7);inspector->addLayout(results);
        disclosure=panel("soft");auto* disclosureLayout=column(disclosure,10,5);
        auto* detailHeader=new QHBoxLayout;auto* headingText=new QVBoxLayout;
        headingText->addWidget(label("Programming chain details","heading"));detailsSummary=label({},"muted");headingText->addWidget(detailsSummary);
        detailHeader->addLayout(headingText,1);detailsToggle=button("Expand");detailsToggle->setCheckable(true);detailHeader->addWidget(detailsToggle);
        disclosureLayout->addLayout(detailHeader);
        detailsPanel=new QWidget;auto* detailsLayout=column(detailsPanel,0,9);
        auto* seq=new QHBoxLayout;seq->addWidget(label("Raw transmission sequence","heading"),1);copyUnit=button("Copy bits");exportUnit=button("Export");seq->addWidget(copyUnit);seq->addWidget(exportUnit);detailsLayout->addLayout(seq);
        auto* raw=panel("soft");auto* rawLayout=column(raw,12,0);
        rawSequence=label();rawSequence->setTextFormat(Qt::RichText);
        rawSequence->setWordWrap(true);rawSequence->setTextInteractionFlags(Qt::TextSelectableByMouse);
        rawSequence->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        rawSequence->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        rawLayout->addWidget(rawSequence);detailsLayout->addWidget(raw);
        auto* legend=label("0 · Logic low     1 · Logic high     Click any bit to inspect     Orange · Modified","muted");legend->setWordWrap(true);detailsLayout->addWidget(legend);
        fields=new QGridLayout;fields->setSpacing(8);detailsLayout->addLayout(fields);
        auto* detailPanel=panel("soft");auto* dl=column(detailPanel,12,8);auto* dh=new QHBoxLayout;dh->addWidget(label("Selected bit","heading"),1);previous=button("←");next=button("→");dh->addWidget(previous);dh->addWidget(next);dl->addLayout(dh);
        detail=label();detail->setWordWrap(true);detail->setTextInteractionFlags(Qt::TextSelectableByMouse);dl->addWidget(detail);ic=label({},"muted");ic->setWordWrap(true);ic->setTextInteractionFlags(Qt::TextSelectableByMouse);dl->addWidget(ic);detailsLayout->addWidget(detailPanel);
        disclosureLayout->addWidget(detailsPanel);detailsPanel->hide();inspector->addWidget(disclosure);inspector->addStretch();
        split->addWidget(right);split->setStretchFactor(0,2);split->setStretchFactor(1,3);split->setSizes({440,660});page->addWidget(split,1);
        connectButton(open,[this](){auto dir=QFileDialog::getExistingDirectory(self,"Open configuration",directory);if(!dir.isEmpty()&&confirm())load(dir);});
        connectButton(reload,[this](){if(confirm())reloadSource();});
        connectButton(saveBtn,[this](){save();});
        connectButton(undo,[this](){model.undo();refresh(true);});connectButton(redo,[this](){model.redo();refresh(true);});
        connectButton(reset,[this](){model.reset();refresh(true);});
        connectButton(programBtn,[this](){send();});
        connectButton(exportAll,[this](){if(model.ready())exportBits(model.bits(),"programming_bits.txt");});
        connectButton(exportBlock,[this](){if(!model.ready())return;std::string s;for(const auto& u:records)s+=model.bits().substr(u.first,u.length);exportBits(s,"block_bits.txt");});
        connectButton(exportUnit,[this](){if(model.ready())exportBits(unitBits(),"instance_bits.txt");});
        connectButton(copyUnit,[this](){if(model.ready()){QApplication::clipboard()->setText(q(unitBits()));notice->setText("Copied instance bits.");}});
        connectButton(previous,[this](){if(bit>0)jumpTo(bit-1);});connectButton(next,[this](){if(bit<3370)jumpTo(bit+1);});
        QObject::connect(search,&QLineEdit::textChanged,self,[this](){drawUnits();});
        QObject::connect(unitFilter,&QComboBox::currentIndexChanged,self,[this](int){drawUnits();});
        QObject::connect(detailsToggle,&QPushButton::toggled,self,[this](bool on){
            detailsToggle->setText(on?"Collapse":"Expand");
            if(on&&model.ready()){drawFields();detailsPanel->show();}
            else{detailsPanel->hide();clear(fields);bitButtons.clear();rawSequence->clear();}
        });
        updateFilters();
        QObject::connect(bulkToggle,&QCheckBox::toggled,self,[this](bool on){
            multiple=on;selectionAnchor.reset();if(on&&selected.empty())selected.insert(focused);
            selectionChanged();
        });
        QObject::connect(selectedOnly,&QCheckBox::toggled,self,[this](){drawUnits();});
        QObject::connect(gridToggle,&QPushButton::toggled,self,[this](bool on){
            gridToggle->setText(on?"Hide number grid":"Show number grid");numberPanel->setVisible(on&&multiple&&block==Block::Taxels&&taxelIds.size()==66);
        });
        connectButton(all,[this](){selected.clear();for(const auto& u:records)selected.insert(u.id);selectionChanged();});
        connectButton(none,[this](){selected.clear();selectionChanged();});
        connectButton(invert,[this](){for(const auto& u:records)if(!selected.erase(u.id))selected.insert(u.id);selectionChanged();});
        connectButton(filtered,[this](){for(const auto& u:records)if(matchesFilter(u))selected.insert(u.id);selectionChanged();});
        connectButton(applyRange,[this](){applyTaxelRange();});
        QObject::connect(rangeInput,&QLineEdit::returnPressed,self,[this](){applyTaxelRange();});
        applyTheme(QApplication::palette().color(QPalette::Window).lightness()<128);refresh();
    }
    void applyTheme(bool dark){
        theme=Theme(dark);self->setStyleSheet(stylesheet(theme));
        if(programStatus)programStatus->setTheme(dark);
    }
    void fail(const QString& msg){notice->setText(msg);appendLog(msg);QMessageBox::warning(self,"SpikeUlike",msg);}
    bool confirm(){return !model.dirty()||QMessageBox::question(self,"Discard edits?","Discard working edits and reload the source configuration?")==QMessageBox::Yes;}
    void finishLoad(){
        drawnUnitBlock.reset();selected.clear();selectionAnchor.reset();rangeInput->clear();rangeError->hide();{QSignalBlocker guard(selectedOnly);selectedOnly->setChecked(false);}{QSignalBlocker guard(gridToggle);gridToggle->setChecked(false);}gridToggle->setText("Show number grid");multiple=false;block=Block::Taxels;focused=65;bit=23;detailsToggle->setChecked(false);{QSignalBlocker guard(search);search->clear();}updateFilters();refresh();
        notice->setText("Configuration loaded. Nothing sent.");
        appendLog("Loaded "+(embeddedSource.isEmpty()?directory:embeddedSource));
    }
    void load(const QString& dir,bool propagate=false){
        try{model.load(fs(dir));directory=dir;embeddedSource.clear();finishLoad();}
        catch(const std::exception& e){if(propagate)throw;refresh();fail(QString::fromUtf8(e.what()));}
    }
    void loadEmbedded(const QJsonObject& snapshot,const std::filesystem::path& file){
        model.load(xu5::experimentjson::chipFromSnapshot(snapshot));
        directory=xu5::experimentjson::qpath(file.parent_path());
        embeddedSource=xu5::experimentjson::qpath(file);
        finishLoad();
    }
    void reloadSource(){
        if(embeddedSource.isEmpty()){load(directory);return;}
        try{model.reload();finishLoad();}
        catch(const std::exception& e){fail(QString::fromUtf8(e.what()));}
    }
    void save(){
        if(!model.ready())return;
        const auto parent=QFileDialog::getExistingDirectory(self,"Choose parent directory",directory);if(parent.isEmpty())return;
        bool ok=false;auto name=QInputDialog::getText(self,"Save configuration","New directory name:",QLineEdit::Normal,"configuration",&ok).trimmed();
        if(!ok||name.isEmpty())return;
        if(name=="."||name==".."||name.contains('/')||name.contains('\\')){fail("Enter a directory name, not a path.");return;}
        try{auto dest=QDir(parent).filePath(name);model.save(fs(dest));notice->setText("Saved configuration: "+QDir(dest).dirName());appendLog("Saved configuration to "+dest);}
        catch(const std::exception& e){fail(QString::fromUtf8(e.what()));}
    }
    void exportBits(const std::string& bits,const QString& filename){
        auto dest=QFileDialog::getSaveFileName(self,"Export programming bits",QDir(directory).filePath(filename),"Text (*.txt)");if(dest.isEmpty())return;
        QSaveFile file(dest);auto data=QByteArray::fromStdString(bits+"\n");
        if(!file.open(QIODevice::WriteOnly)||file.write(data)!=data.size()||!file.commit()){fail("Cannot write bit file.");return;}
        notice->setText("Exported "+n(bits.size())+" bits.");
    }
    void send(){
        if(!model.ready()||programmingBusy)return;
        try{program(model.bits());lastQueued=q(model.bits());refresh();notice->setText("Programming command queued. Hardware completion not confirmed.");appendLog(notice->text());}
        catch(const std::exception& e){fail(QString::fromUtf8(e.what()));}
    }
    std::size_t unitId(const spikeulike::BitRecord& r)const{return r.block==Block::Buffers?r.index:r.unit;}
    bool changed(std::size_t i)const{return model.bits()[i]!=model.baselineBits()[i];}
    std::size_t changeCount(std::size_t first,std::size_t length)const{std::size_t count=0;for(std::size_t i=first;i<first+length;++i)count+=changed(i);return count;}
    const Unit& current()const{return *std::find_if(records.begin(),records.end(),[this](const Unit& u){return u.id==focused;});}
    std::string unitBits()const{const auto& u=current();return model.bits().substr(u.first,u.length);}
    void collect(){
        records.clear();for(const auto& r:model.layout())if(r.block==block){
            const auto id=unitId(r);
            if(records.empty()||records.back().id!=id)records.push_back({id,r.index,0,q(displayUnitName(model.config(),block,id))});
            ++records.back().length;
        }
        if(std::none_of(records.begin(),records.end(),[this](const Unit& u){return u.id==focused;}))focused=records.front().id;
        const auto& u=current();if(bit<u.first||bit>=u.first+u.length)bit=u.first;
    }
    void choose(Block b){
        drawnUnitBlock.reset();selectionAnchor.reset();block=b;focused=std::size_t(-1);bit=0;{QSignalBlocker guard(search);search->clear();}updateFilters();refresh();inspectorScroll->verticalScrollBar()->setValue(0);
    }
    void jumpTo(std::size_t i){
        if(!model.ready()||i>=model.layout().size())return;
        const auto& r=model.layout()[i];if(bulkActive()&&(r.block!=block||!selected.count(unitId(r))))return;block=r.block;focused=unitId(r);bit=i;if(!bulkActive()){{QSignalBlocker guard(search);search->clear();}updateFilters();}
        if(!detailsToggle->isChecked()){QSignalBlocker guard(detailsToggle);detailsToggle->setChecked(true);detailsToggle->setText("Collapse");detailsPanel->show();}
        drawnUnitBlock.reset();refresh();
        for(const auto& pair:unitCards)if(pair.first==focused){unitScroll->ensureWidgetVisible(pair.second);break;}
    }
    void refresh(bool preserveInspector=false){
        const int inspectorPosition=preserveInspector?inspectorScroll->verticalScrollBar()->value():0;
        // The inspector is rebuilt to display new encoded values. Retain
        // keyboard focus by the stable parameter/control identifier.
        QString controlName;
        if(preserveInspector)if(auto* w=QApplication::focusWidget())
            if(inspectorScroll->isAncestorOf(w))controlName=w->objectName();
        bool ready=model.ready();
        for(auto* b:{saveBtn,reset,exportAll,exportBlock,copyUnit,exportUnit,previous,next})b->setEnabled(ready);
        programBtn->setEnabled(ready&&!programmingBusy);
        reload->setEnabled(!directory.isEmpty());undo->setEnabled(model.canUndo());redo->setEnabled(model.canRedo());
        detailsToggle->setEnabled(ready);if(!ready){bulkPanel->hide();numberPanel->hide();detailsPanel->hide();disclosure->hide();return;}
        collect();ideal=chipdisplay::idealResults(model);
        if(block==Block::Taxels){
            taxelIds.clear();
            for(const auto& u:records)if(u.name.startsWith("taxel")){
                bool ok=false;const auto num=u.name.mid(5).toUInt(&ok);
                if(ok&&num>=1&&num<=66&&u.name=="taxel"+n(num))taxelIds.emplace(num,u.id);
            }
        }
        syncSelection();
        const auto count=changeCount(0,model.bits().size());
        summary->setText(QString("%1 configuration · %2 modified bits · %3").arg(model.dirty()?"Working":"Original").arg(n(count)).arg(lastQueued.isEmpty()?"No command queued":lastQueued==q(model.bits())?"Matches last queued chain":"Differs from last queued chain"));
        const QDir configDir(directory);
        const QString fullPath=embeddedSource.isEmpty()?QDir::cleanPath(configDir.absolutePath()):embeddedSource;
        const QString shortPath=embeddedSource.isEmpty()?configDir.dirName():QString("Embedded: ")+QFileInfo(embeddedSource).fileName();
        path->setText(shortPath.isEmpty()?fullPath:shortPath);
        path->setToolTip(fullPath);path->setAccessibleName("Working configuration: "+fullPath);
        supplies->setText(QString("VDDA %1 V · VDDD %2 V").arg(chipdisplay::supply(model.config(),"vdda")).arg(chipdisplay::supply(model.config(),"vddd")));
        drawOverview();drawUnits();drawInspector();
        if(preserveInspector){
            const auto revision=unitDrawRevision;
            QTimer::singleShot(0,self,[this,revision,inspectorPosition,controlName](){
                if(revision!=unitDrawRevision)return;
                inspectorScroll->widget()->layout()->activate();
                if(!controlName.isEmpty()&&controlName.startsWith("chainControl:")){
                    const auto controls=inspectorScroll->findChildren<QWidget*>(controlName);
                    for(auto* control:controls)if(!control->isHidden()&&control->isVisibleTo(inspectorScroll)&&control->isEnabled()){
                        control->setFocus(Qt::OtherFocusReason);break;
                    }
                }
                inspectorScroll->verticalScrollBar()->setValue(inspectorPosition);
            });
        }
    }
    void drawOverview(){
        clear(map);clear(blocks);std::size_t first=0;
        const int cols=6;
        for(std::size_t i=0;i<6;++i){
            auto* segment=button("");segment->setFixedHeight(16);segment->setMinimumWidth(4);
            auto color=block==Block(i)?accents[i]:mix(theme.panel,accents[i],.55);
            segment->setStyleSheet("background:"+color.name()+";border:0;border-radius:3px;padding:0;");
            segment->setToolTip(titles[i]+" · "+n(widths[i])+" bits");map->addWidget(segment,widths[i]);connectButton(segment,[this,i](){choose(Block(i));});
            auto* c=new Card;c->theme=theme;c->accent=accents[i];c->large=true;c->title=titles[i];c->metric=QLocale(QLocale::English).toString(widths[i]);c->selected=block==Block(i);
            auto modified=changeCount(first,widths[i]);first+=widths[i];c->modified=modified>0;c->subtitle=n(counts[i])+" instances"+(modified?" · "+n(modified)+" changed":"");
            c->setAccessibleName(c->title);blocks->addWidget(c,int(i/cols),int(i%cols));QObject::connect(c,&QAbstractButton::clicked,self,[this,i](){choose(Block(i));});
        }
    }
    void updateFilters(){
        const QSignalBlocker guard(unitFilter);unitFilter->clear();
        unitFilter->addItem("All instances",QString());unitFilter->addItem("Modified bits",QString("modified"));
        unitFilter->setToolTip("Filters only the visible cards, not bulk-edit targets or exported bits.");
        if(block==Block::Taxels){
            for(const auto& item:std::array<std::pair<const char*,const char*>,5>{{{"FA enabled","fa_enabled"},{"SA enabled","sa_enabled"},{"AER enabled","aer_enabled"},{"ACE enabled","ace_enabled"},{"Pseudo-resistor enabled","pseudo_enabled"}}})
                unitFilter->addItem(QString::fromLatin1(item.first),QString::fromLatin1(item.second));
        }else if(block==Block::Voltages)unitFilter->addItem("Buffer enabled","buffer");
        else if(block==Block::Buffers)unitFilter->addItem("Enabled","output_buffer_enabled");
        else if(block==Block::SaPad)unitFilter->addItem("Enabled","sa_direct_pad");
        else if(block==Block::Biases){
            unitFilter->addItem("NMOS","n");unitFilter->addItem("PMOS","p");
            for(const auto& group:biasGroups)unitFilter->addItem(group,QString("bias-group:")+group);
        }
    }
    json::value unitParameter(const Unit& u,const char* key)const{
        return spikeulike::parameter(model.config(),block,u.id,key);
    }
    const json::value* idealValue(const Unit& u,const char* group,const char* key)const{
        const auto* g=ideal.if_contains(group);if(!g)return nullptr;
        const auto* entry=g->as_object().if_contains(u.name.toStdString());if(!entry)return nullptr;
        return entry->as_object().if_contains(key);
    }
    void summarize(Card& c,const Unit& u){
        auto param=[&](const char* key){return unitParameter(u,key);};
        auto state=[&](const QString& name,const char* key){c.states.emplace_back(name,param(key).as_bool());};
        auto idealText=[&](const char* group,const char* key,bool amps=false){
            const auto* v=idealValue(u,group,key);
            return !v||v->is_null()?QString("Unavailable"):amps?currentText(v->to_number<double>()):valueText(*v);
        };
        switch(block){
        case Block::Taxels:
            c.lines<<"FA gain: "+valueText(param("fa_gain"))<<"SA gain: "+valueText(param("sa_gain"));
            state("FA","fa_enabled");state("SA","sa_enabled");state("AER","aer_enabled");state("ACE","ace_enabled");state("PR","pseudo_enabled");
            c.subtitle=param("sa_sweep_up").as_bool()?"SA sweep: Up":"SA sweep: Down";break;
        case Block::Biases:
            c.lines<<"Target: "+currentText(chipdisplay::current(chipdisplay::str(param("current"))))
                   <<"Ideal: "+idealText("Bias Generator","Ideal current (A)",true)
                   <<(chipdisplay::str(param("type"))=="n"?"NMOS":"PMOS");break;
        case Block::Voltages:
            c.lines<<"Target: "+valueText(param("voltage"))+" V"<<"Ideal: "+idealText("Voltage Generator","Ideal voltage (V)")+" V";
            state(param("buffer").as_bool()?"Buffer on":"Buffer off","buffer");break;
        case Block::Buffers:state(param("output_buffer_enabled").as_bool()?"Enabled":"Disabled","output_buffer_enabled");break;
        case Block::SaPad:state(param("sa_direct_pad").as_bool()?"Enabled":"Disabled","sa_direct_pad");break;
        case Block::Paer:for(int i=0;i<5;++i){auto key="bit_"+std::to_string(i);const bool on=param(key.c_str()).as_bool();c.states.emplace_back("b"+QString::number(i)+": "+(on?"1":"0"),on);}break;
        }
    }
    bool bulkActive()const{return block==Block::Taxels&&multiple;}
    QString displayName(const Unit& u)const{
        if(block==Block::Taxels&&u.name.startsWith("taxel")){
            bool ok=false;const auto num=u.name.mid(5).toUInt(&ok);
            if(ok&&num>=1&&num<=66&&u.name=="taxel"+n(num))return "Taxel "+n(num);
        }
        return u.name;
    }
    bool matchesFilter(const Unit& u)const{
        const auto query=search->text().trimmed();
        if(!u.name.contains(query,Qt::CaseInsensitive)&&!displayName(u).contains(query,Qt::CaseInsensitive)
            &&!(block==Block::Biases&&biasGroup(u.name).contains(query,Qt::CaseInsensitive)))return false;
        const auto filter=unitFilter->currentData().toString();
        if(filter=="modified")return changeCount(u.first,u.length)>0;
        if(block==Block::Biases&&filter.startsWith("bias-group:"))return biasGroup(u.name)==filter.mid(11);
        if(filter=="n"||filter=="p")return chipdisplay::str(unitParameter(u,"type"))==filter.toStdString();
        return filter.isEmpty()||unitParameter(u,filter.toStdString().c_str()).as_bool();
    }
    QString selectedRanges()const{
        if(taxelIds.size()!=66){
            QStringList names;for(const auto& u:records)if(selected.count(u.id))names<<displayName(u);
            return names.join(", ");
        }
        taxelselection::Selection numbers;
        for(const auto& p:taxelIds)if(selected.count(p.second))numbers.insert(p.first);
        return q(taxelselection::compact(numbers));
    }
    void syncSelection(){
        const bool active=bulkActive();
        bulkPanel->setVisible(block==Block::Taxels);bulkOptions->setVisible(active);
        {QSignalBlocker guard(bulkToggle);bulkToggle->setChecked(multiple);}
        selectionCount->setText(active?n(selected.size())+" / 66 selected":QString());
        const bool numbered=taxelIds.size()==66;
        numberControls->setEnabled(numbered);
        numberPanel->setVisible(active&&numbered&&gridToggle->isChecked());
        if(active&&!numbered){rangeError->setText("Number ranges require taxel1 through taxel66. Use the cards instead.");rangeError->show();}
        for(std::size_t i=0;i<numberButtons.size();++i){
            auto* b=numberButtons[i];const auto it=taxelIds.find(i+1);const bool on=it!=taxelIds.end()&&selected.count(it->second);
            QSignalBlocker guard(b);b->setChecked(on);
            b->setStyleSheet(QString("padding:2px;min-height:20px;color:%1;background:%2;border:1px solid %3;border-radius:4px;")
                .arg(on?"#ffffff":theme.ink.name(),on?accents[1].name():theme.panel.name(),on?accents[1].name():theme.border.name()));
        }
        if(active&&selected.size()==1){
            focused=*selected.begin();const auto& u=current();
            if(bit<u.first||bit>=u.first+u.length)bit=u.first;
        }
    }
    void selectionChanged(){
        if(!model.ready()||block!=Block::Taxels)return;
        selectionAnchor.reset();rangeError->hide();syncSelection();drawUnits();drawInspector();
    }
    void toggleTaxel(std::size_t id){
        if(!bulkActive())return;
        bool ranged=false;
        if(selectionAnchor&&taxelIds.size()==66&&(QApplication::keyboardModifiers()&Qt::ShiftModifier)){
            std::size_t first=0,last=0;
            for(const auto& p:taxelIds){if(p.second==*selectionAnchor)first=p.first;if(p.second==id)last=p.first;}
            if(first&&last){for(auto i=std::min(first,last);i<=std::max(first,last);++i)selected.insert(taxelIds.at(i));ranged=true;}
        }
        if(!ranged&&!selected.erase(id))selected.insert(id);
        selectionChanged();selectionAnchor=id;
    }
    void applyTaxelRange(){
        if(!bulkActive()||taxelIds.size()!=66)return;
        try{
            taxelselection::Selection ids;
            for(auto num:taxelselection::parse(rangeInput->text().toStdString()))ids.insert(taxelIds.at(num));
            taxelselection::apply(selected,ids,static_cast<taxelselection::Mode>(rangeMode->currentIndex()));
            selectionChanged();
        }catch(const std::exception& e){rangeError->setText(QString::fromUtf8(e.what()));rangeError->show();}
    }
    void drawUnits(){
        ++unitDrawRevision;
        if(!model.ready()){clear(units);unitCards.clear();unitGroupHeadings.clear();drawnUnitBlock.reset();return;}
        const bool sameBlock=drawnUnitBlock&&*drawnUnitBlock==block;
        const int oldScroll=sameBlock?unitScroll->verticalScrollBar()->value():0;
        std::optional<int> focusedOffset;
        if(sameBlock)for(const auto& pair:unitCards)if(pair.first==focused){
            const int y=pair.second->mapTo(unitScroll->viewport(),QPoint(0,0)).y();
            if(y<unitScroll->viewport()->height()&&y+pair.second->height()>0)focusedOffset=y;
            break;
        }
        auto b=std::size_t(block);unitTitle->setText(titles[b]);unitSub->setText(n(records.size())+" instances · indices "+n(records.front().first)+"–"+n(records.back().first+records.back().length-1));
        const int cols=(block==Block::SaPad||block==Block::Paer)?1:2;int j=0;
        for(int i=0;i<3;++i)units->setColumnStretch(i,i<cols?1:0);
        int slot=0,headingIndex=0;
        QString previousGroup;
        std::vector<const Unit*> visible;
        for(const auto& u:records)
            if(matchesFilter(u)&&(!bulkActive()||!selectedOnly->isChecked()||selected.count(u.id)))visible.push_back(&u);
        if(block==Block::Biases){
            std::stable_sort(visible.begin(),visible.end(),[](const Unit* a,const Unit* b){
                return biasGroups.indexOf(biasGroup(a->name))<biasGroups.indexOf(biasGroup(b->name));
            });
        }
        // Stable unit IDs and order let us update the cards in place. In
        // particular, editing a value must not destroy the selected widget.
        const bool reuse=sameBlock&&visible.size()==unitCards.size()&&
            std::equal(visible.begin(),visible.end(),unitCards.begin(),
                [](const Unit* u,const auto& card){return u->id==card.first;});
        if(!reuse){clear(units);unitCards.clear();unitGroupHeadings.clear();}
        drawnUnitBlock=block;
        for(const auto* entry:visible){
            const auto& u=*entry;
            if(block==Block::Biases){
                const auto group=biasGroup(u.name);
                if(group!=previousGroup){
                    slot=((slot+cols-1)/cols)*cols;
                    const auto count=std::count_if(visible.begin(),visible.end(),[&](const Unit* v){return biasGroup(v->name)==group;});
                    if(!reuse){
                        auto* heading=label(group+"  ·  "+n(std::size_t(count))+" biases","heading");
                        heading->setContentsMargins(2,slot?8:0,2,2);
                        units->addWidget(heading,slot/cols,0,1,cols);
                        unitGroupHeadings.push_back(heading);
                    }else if(headingIndex<int(unitGroupHeadings.size())){
                        unitGroupHeadings[std::size_t(headingIndex)]->setText(group+"  ·  "+n(std::size_t(count))+" biases");
                    }
                    ++headingIndex;slot+=cols;
                    previousGroup=group;
                }
            }
            const auto mod=changeCount(u.first,u.length);
            auto* c=reuse?unitCards[std::size_t(j)].second:new Card;
            c->lines.clear();c->states.clear();c->subtitle.clear();
            c->theme=theme;c->accent=accents[b];c->title=displayName(u);c->multiMode=bulkActive();
            c->selected=!bulkActive()&&u.id==focused;c->bulk=bulkActive()&&selected.count(u.id);
            {QSignalBlocker guard(c);c->setCheckable(c->multiMode);c->setChecked(c->bulk);}
            c->modified=mod>0;summarize(*c,u);
            if(block==Block::Biases)c->lines<<"Bits "+n(u.first)+"–"+n(u.first+u.length-1);
            if(mod)c->subtitle+=(c->subtitle.isEmpty()?"":" · ")+n(mod)+" changed";
            QStringList tooltip{displayName(u)};tooltip.append(c->lines);
            for(const auto& st:c->states)tooltip<<st.first+": "+(st.second?"enabled / on":"disabled / off");
            if(!c->subtitle.isEmpty())tooltip<<c->subtitle;
            if(c->multiMode)tooltip<<"Click to toggle selection; Shift-click to add a range";
            c->setAccessibleName(tooltip.join(", "));c->setToolTip(tooltip.join("\n"));
            if(!reuse){
                units->addWidget(c,slot/cols,slot%cols);unitCards.emplace_back(u.id,c);
                QObject::connect(c,&QAbstractButton::clicked,self,[this,id=u.id,first=u.first](){if(bulkActive()){toggleTaxel(id);return;}focused=id;bit=first;drawUnits();drawInspector();inspectorScroll->verticalScrollBar()->setValue(0);});
            }else{c->updateGeometry();c->update();}
            ++slot;++j;
        }
        const bool focusVisible=std::any_of(unitCards.begin(),unitCards.end(),[this](const auto& pair){return pair.first==focused;});
        const auto visibleSelected=std::count_if(unitCards.begin(),unitCards.end(),[this](const auto& p){return selected.count(p.first)>0;});
        match->setText(n(j)+" of "+n(records.size())+" instances"+(bulkActive()?" · "+n(selected.size()-std::size_t(visibleSelected))+" selected hidden":focusVisible?"":" · inspected instance hidden"));
        match->setWordWrap(true);
        // Layout requests may resize the scroll content after this function
        // returns. Restore the selected card's relative position after layout,
        // or the previous scroll value if it is filtered out.
        if(sameBlock){
            const auto revision=unitDrawRevision;
            QTimer::singleShot(0,self,[this,revision,oldScroll,focusedOffset](){
                if(revision!=unitDrawRevision)return;
                unitScroll->widget()->layout()->activate();
                auto* bar=unitScroll->verticalScrollBar();
                int value=oldScroll;
                if(focusedOffset)for(const auto& pair:unitCards)if(pair.first==focused){
                    value=bar->value()+pair.second->mapTo(unitScroll->viewport(),QPoint(0,0)).y()-*focusedOffset;
                    break;
                }
                bar->setValue(value);
            });
        }
    }
    std::vector<std::size_t> targets()const{
        if(block==Block::Taxels&&multiple)return {selected.begin(),selected.end()};
        return {focused};
    }
    void edit(const std::string& key,const json::value& value){
        try{model.edit(block,targets(),key,value);refresh(true);notice->setText("Working chain updated. Nothing sent.");}
        catch(const std::exception& e){fail(QString::fromUtf8(e.what()));}
    }
    void drawInspector(){
        const auto& u=current();const auto b=std::size_t(block);
        const bool bulk=bulkActive();
        crumb->setText(titles[b]+(bulk?" / Bulk editing":" / "+displayName(u)));
        instance->setText(bulk?n(selected.size())+" taxels selected":displayName(u));
        range->setWordWrap(true);
        range->setText(bulk?(selected.empty()?QString("Select taxels to edit"):selectedRanges()):"Global indices "+n(u.first)+"–"+n(u.first+u.length-1)+" · "+n(u.length)+" bits");
        drawParameters();
        const bool inspect=!bulk||selected.size()==1;
        disclosure->setVisible(inspect);
        if(!inspect){detailsToggle->setChecked(false);return;}
        detailsSummary->setText(n(u.length)+" bits · Global indices "+n(u.first)+"–"+n(u.first+u.length-1));
        if(detailsToggle->isChecked())drawFields();
    }
    void drawParameters(){
        clear(parameters);clear(results);int j=0;
        const bool inlineTaxelGains=block==Block::Taxels&&!multiple;
        const int columns=inlineTaxelGains?2:(block==Block::Taxels||block==Block::Paer)?3:
                          (block==Block::Voltages||block==Block::Biases)?2:1;
        // Ignore the much larger intrinsic QLineEdit size hints when allocating
        // card widths. Equal stretches alone do not override minimum size hints.
        for(int i=0;i<3;++i){
            parameters->setColumnMinimumWidth(i,0);
            parameters->setColumnStretch(i,i<columns?1:0);
            results->setColumnMinimumWidth(i,0);
            results->setColumnStretch(i,0);
        }
        const auto ts=targets();const bool bulk=block==Block::Taxels&&multiple;
        // Keep all Boolean controls together in a full-width list. Numeric
        // controls and transistor type keep their existing compact cards.
        QVBoxLayout* toggles=nullptr;
        auto add=[&](const char* key,const QString& title,const QStringList& options={},bool numeric=false){
            const auto& c=model.config();auto base=spikeulike::parameter(c,block,focused,key);
            bool mixed=false;if(!ts.empty()){base=spikeulike::parameter(c,block,ts.front(),key);for(auto i:ts)if(spikeulike::parameter(c,block,i,key)!=base)mixed=true;}
            if(base.is_bool()&&options.size()==2){
                if(!toggles){
                    auto* list=panel("parameter");toggles=column(list,8,4);
                    toggles->addWidget(label("Circuit settings","muted"));
                    // Numeric cards may already exist in other blocks. Insert
                    // the list below their occupied row, with no overlap.
                    const int row=(j+columns-1)/columns;
                    parameters->addWidget(list,row,0,1,columns);j=(row+1)*columns;
                }
                auto* row=new QHBoxLayout;row->setSpacing(5);
                auto* toggle=button("");toggle->setObjectName("chainControl:"+QString::fromLatin1(key)+":toggle");toggle->setMinimumWidth(0);
                toggle->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
                toggle->setFixedHeight(34);toggle->setCheckable(true);
                toggle->setChecked(!mixed&&!ts.empty()&&base.as_bool());
                toggle->setEnabled(!ts.empty());
                auto* apply=bulk?button("Apply to "+n(ts.size())):nullptr;
                if(apply){apply->setObjectName("chainControl:"+QString::fromLatin1(key)+":apply");apply->setFixedHeight(34);apply->setEnabled(false);}
                auto paint=[this,toggle,title,options](bool value,bool isMixed,bool empty){
                    const bool enabledLabels=options.front()=="Enabled"||options.front()=="On";
                    const auto state=empty?QString("No selection"):isMixed?QString("Mixed values"):options.at(value?0:1);
                    toggle->setText(title+"    |    "+state);
                    toggle->setAccessibleName(title+": "+state);
                    toggle->setToolTip(empty?QString("Select taxels first"):isMixed?QString("Click to choose ")+options.front():QString("Click to switch to ")+options.at(value?1:0));
                    QColor fg=theme.ink,bg=theme.soft,edge=theme.border;
                    if(isMixed){fg=QColor(theme.dark?"#f2ab68":"#936714");edge=fg;}
                    else if(!empty&&enabledLabels){
                        fg=QColor(value?(theme.dark?"#8ce4ae":"#13713f"):(theme.dark?"#f3a5a5":"#ad3636"));
                        bg=QColor(value?(theme.dark?"#18382a":"#e7f6ec"):(theme.dark?"#402526":"#fcecec"));edge=fg;
                    }
                    toggle->setStyleSheet(QString("QPushButton {text-align:left;color:%1;background:%2;border:1px solid %3;border-radius:6px;padding:5px 9px;font-weight:600;} QPushButton:disabled {color:%4;background:%5;border-color:%6;}")
                        .arg(fg.name(),bg.name(),edge.name(),theme.muted.name(),theme.soft.name(),theme.border.name()));
                };
                paint(toggle->isChecked(),mixed,ts.empty());
                QObject::connect(toggle,&QPushButton::clicked,self,[this,apply,paint,key=std::string(key)](bool checked){
                    paint(checked,false,false);
                    if(apply)apply->setEnabled(true);
                    else edit(key,checked);
                });
                row->addWidget(toggle,1);
                if(apply){row->addWidget(apply);connectButton(apply,[this,toggle,key=std::string(key)](){edit(key,toggle->isChecked());});}
                toggles->addLayout(row);return;
            }
            auto* card=panel("parameter");
            card->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
            auto* l=column(card,8,5);auto* caption=label(title,"muted");
            caption->setWordWrap(true);caption->setMinimumHeight(18);
            // Single-taxel gain controls show their encoded ideal value in
            // the same card. Bulk editing retains its existing mixed-value UI.
            const std::string parameterKey(key);
            const char* idealKey=parameterKey=="fa_gain"?"Ideal FA gain":
                                 parameterKey=="sa_gain"?"Ideal SA gain":nullptr;
            if(inlineTaxelGains&&idealKey){
                const json::value* idealValue=nullptr;
                if(const auto* group=ideal.if_contains("Taxel"))
                    if(const auto* unit=group->as_object().if_contains(displayUnitName(c,block,focused)))
                        idealValue=unit->as_object().if_contains(idealKey);
                auto* header=new QHBoxLayout;header->setSpacing(8);
                header->addWidget(caption,1);
                auto* achieved=label("Ideal: "+(idealValue?valueText(*idealValue):QString("Unavailable")),"muted");
                achieved->setWordWrap(true);achieved->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
                achieved->setToolTip(QString::fromLatin1(idealKey)+" (calculated from the current working bitstream)");
                header->addWidget(achieved);
                l->addLayout(header);
            }else l->addWidget(caption);
            auto* apply=button(bulk?"Apply to "+n(ts.size()):"Apply");
            apply->setObjectName("chainControl:"+QString::fromLatin1(key)+":apply");
            if(!options.isEmpty()){
                auto* combo=new QComboBox;combo->setObjectName("chainControl:"+QString::fromLatin1(key)+":combo");combo->addItems(options);
                combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
                combo->setMinimumContentsLength(0);combo->setMinimumWidth(0);
                combo->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
                combo->setFixedHeight(34);
                const int ix=chipdisplay::str(base)=="n"?0:1;
                if(ts.empty()||mixed){combo->insertItem(0,ts.empty()?"No selection":"Mixed values");combo->setCurrentIndex(0);}else combo->setCurrentIndex(ix);
                auto commit=[this,combo,key=std::string(key),mixed](){int i=combo->currentIndex()-(mixed?1:0);if(i<0)return;edit(key,json::value(i==0?"n":"p"));};
                if(mixed)combo->setStyleSheet("color:#b68924;font-weight:600;");
                l->addWidget(combo);combo->setEnabled(!ts.empty());
                if(bulk){l->addWidget(apply);apply->setEnabled(!ts.empty());connectButton(apply,commit);}
                else{delete apply;QObject::connect(combo,&QComboBox::activated,self,[commit](int){commit();});}
            }else{
                auto* input=new QLineEdit(mixed||ts.empty()?QString():valueText(base));
                input->setObjectName("chainControl:"+QString::fromLatin1(key)+":input");
                if(mixed||ts.empty())input->setPlaceholderText(ts.empty()?"No selection":"Mixed values");
                input->setMinimumWidth(0);input->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
                input->setFixedHeight(34);apply->setFixedHeight(34);
                if(bulk){l->addWidget(input);l->addWidget(apply);}
                else{auto* row=new QHBoxLayout;row->setSpacing(5);row->addWidget(input,1);row->addWidget(apply);l->addLayout(row);}
                input->setEnabled(!ts.empty());apply->setEnabled(!ts.empty());
                auto commit=[this,input,key=std::string(key),numeric](){auto s=input->text().trimmed();if(numeric){bool ok=false;auto v=s.toDouble(&ok);if(!ok||!std::isfinite(v)){fail("Enter a valid finite number.");return;}edit(key,v);}else edit(key,json::value(s.toStdString()));};
                connectButton(apply,commit);QObject::connect(input,&QLineEdit::returnPressed,self,commit);
            }
            l->addStretch(1);
            parameters->addWidget(card,j/columns,j%columns);++j;
        };
        const QStringList enabled{"Enabled","Disabled"};
        switch(block){
        case Block::Buffers: {
            add("output_buffer_enabled","Output buffer",enabled);
            auto* all=new QWidget;auto* row=new QHBoxLayout(all);row->setContentsMargins(0,0,0,0);
            auto* enableAll=button("Enable all buffers");auto* disableAll=button("Disable all buffers");
            row->addWidget(enableAll);row->addWidget(disableAll);
            connectButton(enableAll,[this](){edit("output_buffers_enabled",true);});
            connectButton(disableAll,[this](){edit("output_buffers_enabled",false);});
            parameters->addWidget(all,j/columns,0,1,columns);
            break;
        }
        case Block::Taxels:
            add("fa_enabled","FA circuit",enabled);add("sa_enabled","SA circuit",enabled);
            add("aer_enabled","AER switch",enabled);add("pseudo_enabled","Pseudo-resistor",enabled);add("ace_enabled","ACE circuit",enabled);
            add("sa_sweep_up","SA sweep direction",{"Up","Down"});add("fa_gain","FA gain",{},true);add("sa_gain","SA gain",{},true);break;
        case Block::SaPad:add("sa_direct_pad","SA direct pad",enabled);break;
        case Block::Paer:for(int i=0;i<5;++i){auto key="bit_"+std::to_string(i);add(key.c_str(),q(key),{"On","Off"});}break;
        case Block::Voltages:add("voltage","Target voltage (V)",{},true);add("buffer","Buffer enabled",enabled);break;
        case Block::Biases:add("current","Target current (A)");add("type","Transistor type",{"NMOS","PMOS"});break;
        }
        const char* group=block==Block::Taxels?"Taxel":block==Block::Voltages?"Voltage Generator":block==Block::Biases?"Bias Generator":nullptr;
        if(ts.empty())return;
        if(group)if(const auto* g=ideal.if_contains(group))if(const auto* v=g->as_object().if_contains(displayUnitName(model.config(),block,ts.front()))){
            int i=0;for(const auto& pair:v->as_object()){
                if(inlineTaxelGains&&(pair.key()=="Ideal FA gain"||pair.key()=="Ideal SA gain"))continue;
                auto* card=panel("soft");card->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
                auto* l=column(card,8,3);auto* title=label(q(std::string(pair.key())),"muted");title->setWordWrap(true);l->addWidget(title);
                bool mixed=false;
                for(auto id:ts){
                    const auto* entry=g->as_object().if_contains(displayUnitName(model.config(),block,id));
                    const auto* value=entry?entry->as_object().if_contains(pair.key()):nullptr;
                    if(!value||*value!=pair.value()){mixed=true;break;}
                }
                auto* val=label(mixed?"Mixed values":valueText(pair.value()),"heading");val->setWordWrap(true);l->addWidget(val);
                results->setColumnStretch(i,1);results->addWidget(card,0,i++);
            }
        }
    }
    void drawFields(){
        clear(fields);bitButtons.clear();const auto& u=current();std::size_t i=u.first;int row=0,col=0;
        fields->setColumnStretch(0,1);fields->setColumnStretch(1,1);
        QString rawHtml="<span style='font-size:14px; font-family:monospace;'>";
        while(i<u.first+u.length){
            const auto first=i;auto field=model.layout()[i].field;auto color=fieldColor(model.layout()[i]);while(i<u.first+u.length&&model.layout()[i].field==field)++i;
            if(first!=u.first)rawHtml+=" ";
            rawHtml+="<span style='color:"+color.name()+";'>"+q(model.bits().substr(first,i-first))+"</span>";
            auto* box=panel("parameter");box->setStyleSheet("QFrame#parameter {border-left:3px solid "+color.name()+";}");
            auto* l=column(box,9,7);auto* h=new QHBoxLayout;auto* name=label(q(chipdisplay::fieldName(model.layout()[first])));name->setWordWrap(true);h->addWidget(name,1);h->addWidget(label(n(i-first)+" bits","muted"));l->addLayout(h);
            auto* grid=new QGridLayout;grid->setSpacing(5);int j=0;
            for(std::size_t k=first;k<i;++k){
                const auto& r=model.layout()[k];auto* cell=new QWidget;auto* cl=column(cell,0,3);auto* name=label(q(r.label),"muted");name->setAlignment(Qt::AlignCenter);cl->addWidget(name);
                auto* b=button(QString(QChar(model.bits()[k])));b->setFixedSize(32,34);b->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));cl->addWidget(b,0,Qt::AlignHCenter);
                auto* idx=label(n(k),"muted");idx->setAlignment(Qt::AlignCenter);cl->addWidget(idx);grid->addWidget(cell,j/8,j%8);++j;bitButtons.emplace_back(k,b);
                b->setToolTip(q(chipdisplay::bitLabel(r))+" · Global index "+n(k));connectButton(b,[this,k](){bit=k;drawBitDetail();});
            }
            l->addLayout(grid);bool wide=i-first>=8;if(wide&&col){++row;col=0;}
            fields->addWidget(box,row,col,1,wide?2:1);if(wide||++col==2){++row;col=0;}
        }
        rawSequence->setText(rawHtml+"</span>");
        drawBitDetail();
    }
    void drawBitDetail(){
        const auto& u=current();const auto& r=model.layout()[bit];const char v=model.bits()[bit];
        for(const auto& pair:bitButtons){
            const auto k=pair.first;auto c=fieldColor(model.layout()[k]);bool on=model.bits()[k]=='1';
            QColor bg=on?c:mix(theme.panel,c,.07);QColor edge=changed(k)?QColor("#e6a239"):k==bit?theme.ink:mix(theme.border,c,.7);
            pair.second->setStyleSheet(QString("background:%1;color:%2;border:%3 solid %4;border-radius:5px;padding:0;font-size:15px;font-weight:600;").arg(bg.name(),on?"#ffffff":theme.ink.name(),k==bit||changed(k)?"2px":"1px",edge.name()));
        }
        detail->setText(q(chipdisplay::fieldName(r))+" / "+q(chipdisplay::bitLabel(r))+(changed(bit)?" · Modified from "+QString(QChar(model.baselineBits()[bit])):"")+"\n\nGlobal index  "+n(bit)+"     Local index  "+n(bit-u.first)+"     Logical value  "+QString(QChar(v))+"     SQIB (ideal)  "+QString::number(chipdisplay::supply(model.config(),"vddd")*(v=='0'), 'f',3)+" V");
        auto p=chipdisplay::icPath(model.config(),r);ic->setText(p.empty()?"IC instance path not specified":q(p+".ff_in.SQIB"));
        previous->setEnabled(bulkActive()?bit>u.first:bit>0);next->setEnabled(bulkActive()?bit+1<u.first+u.length:bit+1<model.bits().size());
    }
};

ChipEditor::ChipEditor(const QString& directory,Program program,QWidget* parent)
    :QWidget(parent),ui_(std::make_unique<Impl>(this,std::move(program))){ui_->load(directory);}
ChipEditor::~ChipEditor()=default;
std::string ChipEditor::programmingBits()const{
    if(!ui_->model.ready())throw std::runtime_error("No valid chip configuration loaded");
    return ui_->model.bits();
}
QJsonObject ChipEditor::configurationSnapshot()const{
    if(!ui_->model.ready())throw std::runtime_error("No valid chip configuration loaded");
    return xu5::experimentjson::chipSnapshot(ui_->model.config());
}
void ChipEditor::saveConfiguration(const std::filesystem::path& directory)const{ui_->model.save(directory);}
bool ChipEditor::loadConfiguration(const std::filesystem::path& directory){
    if(!ui_->confirm())return false;
    ui_->load(xu5::experimentjson::qpath(directory),true);return true;
}
bool ChipEditor::loadConfiguration(const QJsonObject& snapshot,const std::filesystem::path& experimentFile){
    if(!ui_->confirm())return false;
    ui_->loadEmbedded(snapshot,experimentFile);return true;
}
void ChipEditor::setTheme(bool dark){ui_->applyTheme(dark);ui_->refresh();}
void ChipEditor::appendLog(const QString& text){ui_->appendLog(text);}
void ChipEditor::setProgrammingStatus(const xu5::ProgrammingProgress& progress){
    ui_->programStatus->setProgress(progress);
    ui_->programmingBusy=xu5::presentProgramming(progress).inProgress;
    ui_->programBtn->setEnabled(ui_->model.ready()&&!ui_->programmingBusy);
}
