#pragma once
#include "spikeulike.hpp"
#include "gui_theme.hpp"
#include "plot_zoom.hpp"
#include <QtGui/QMouseEvent>
#include <QtGui/QWheelEvent>
#include <QtGui/QNativeGestureEvent>
#include <QtCore/QDateTime>
#include <map>
#include <QtCore/QRegularExpression>
#include <QtCore/QSignalBlocker>
#include <QtGui/QPainter>
#include <QtGui/QImage>
#include <QtWidgets/QApplication>
#include <QtWidgets/QCheckBox>
#include <functional>
#include <cstdint>
#include <QtCore/QStringList>
#include <QtCore/QVariant>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QFrame>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QVBoxLayout>
#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <limits>
#include <vector>

namespace xu5 {
namespace eventui {
inline guitheme::Theme theme(){return guitheme::Theme(QApplication::palette().color(QPalette::Window).lightness()<128);}
inline QLabel* label(const QString& text,const char* role="muted"){
    auto* l=new QLabel(text);l->setTextFormat(Qt::PlainText);l->setProperty("visualRole",QString::fromLatin1(role));return l;
}
inline QFrame* panel(){auto* f=new QFrame;f->setProperty("visualRole",QString("panel"));return f;}
inline QColor circuitColor(const QString& name,bool dark){
    const auto n=name.toLower();
    if(n=="sa")return QColor(dark?"#45dfc9":"#087d70");
    if(n=="ace high")return QColor(dark?"#ffc06a":"#a0600b");
    if(n=="ace low")return QColor(dark?"#9ba9ff":"#535bb0");
    if(n=="ace")return QColor(dark?"#ffc06a":"#a0600b");
    if(n.contains("flood"))return QColor(dark?"#ce92ff":"#8a43bc");
    if(n.contains("ebb"))return QColor(dark?"#f18dbb":"#ad3b78");
    return QColor(dark?"#50adff":"#1468ba");
}
struct Source {int taxel=0;QString circuit;};
using AddressMap=std::array<Source,512>;
// SpikeUlike taxels expose req<1:5> in this order; taxel 1 starts at address 0.
inline AddressMap spikeUlikeAddressMap(){
    AddressMap map{};
    for(int address=0;address<AerTaxelCount*AerCircuitsPerTaxel;++address){
        const auto signal=aerSignal(address);
        const auto name=AerCircuitNames[static_cast<std::size_t>(signal.circuit)];
        map[address]={signal.taxel,QString::fromLatin1(name.data(),int(name.size()))};
    }
    return map;
}
inline int addressNumber(QString text,bool* ok){
    text=text.trimmed();return text.startsWith("0x",Qt::CaseInsensitive)?text.mid(2).toInt(ok,16):text.toInt(ok,10);
}
inline bool parseAddresses(const QString& input,std::bitset<512>& result){
    std::bitset<512> next;
    if(input.trimmed().isEmpty()){next.set();result=next;return true;}
    for(const auto& token:input.split(',',Qt::KeepEmptyParts)){
        const auto parts=token.split('-');if(parts.size()>2)return false;
        bool aok=false,bok=false;const int a=addressNumber(parts[0],&aok);
        const int b=parts.size()==1?a:addressNumber(parts[1],&bok);
        if(!aok||(parts.size()==2&&!bok)||a<0||b<a||b>=512)return false;
        for(int i=a;i<=b;++i)next.set(i);
    }
    result=next;return true;
}
struct Row {int address;QString title,circuit;};
struct Mark {int row;double time;};
class Raster final:public QWidget{
    std::vector<Row> rows_;std::vector<Mark> marks_;
    double seconds_=5,windowStart_=-5;
    bool sessionTime_=false,modifierWheelZoom_=false;
    plotzoom::Axis view_{-5,5};
    int firstRow_=0,lastRow_=0;
    bool locked_=false,dragging_=false;
    QPoint dragStart_,dragNow_;
    std::function<void()> fitCallback_,zoomCallback_;
    QRect plotRect()const{return rect().adjusted(125,15,-18,-34);}
    bool visible(const Mark& m)const{
        return m.row>=firstRow_&&m.row<lastRow_&&m.time>=view_.start&&m.time<=view_.start+view_.span;
    }
    void changed(){update();if(zoomCallback_)zoomCallback_();}
public:
    bool zoomLocked()const{return locked_;}
    void setModifierWheelZoom(bool enabled){modifierWheelZoom_=enabled;}
    bool acceptsLiveData()const{return !locked_&&!dragging_;}
    std::size_t visibleCount()const{return std::count_if(marks_.begin(),marks_.end(),[this](const Mark& m){return visible(m);});}
    int visibleRows()const{return lastRow_-firstRow_;}
    void setFitCallback(std::function<void()> fn){fitCallback_=std::move(fn);}
    void setZoomCallback(std::function<void()> fn){zoomCallback_=std::move(fn);}
    void resetZoom(){
        locked_=dragging_=false;view_={windowStart_,seconds_};firstRow_=0;lastRow_=int(rows_.size());update();
    }
    explicit Raster(QWidget* parent=nullptr):QWidget(parent){setMinimumHeight(285);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);}
    void setData(std::vector<Row> rows,std::vector<Mark> marks,double seconds){
        setWindowData(std::move(rows),std::move(marks),-seconds,seconds,false);
    }
    void setWindowData(std::vector<Row> rows,std::vector<Mark> marks,double start,double seconds,bool sessionTime){
        if(!acceptsLiveData())return;
        rows_=std::move(rows);marks_=std::move(marks);seconds_=seconds;windowStart_=start;sessionTime_=sessionTime;resetZoom();
    }
protected:
    void paintEvent(QPaintEvent*)override{
        const auto t=theme();QPainter p(this);p.fillRect(rect(),t.panel);
        const QRect r=plotRect();
        if(r.width()<30||r.height()<30)return;
        p.setPen(t.border);p.drawRect(r);
        const double unit=sessionTime_?1:view_.span<.001?1e6:view_.span<1?1000:1;
        for(int i=0;i<=4;++i){
            const int x=r.left()+r.width()*i/4;
            p.setPen(t.border);p.drawLine(x,r.top(),x,r.bottom());p.setPen(t.muted);
            p.drawText(QRect(x-35,r.bottom()+4,70,17),Qt::AlignCenter,QString::number((view_.start+view_.span*i/4)*unit,'g',9));
        }
        p.drawText(QRect(r.left(),height()-15,r.width(),15),Qt::AlignCenter,sessionTime_?"Recording FPGA time (s)":unit==1e6?"FPGA time (us)":unit==1000?"FPGA time (ms)":"FPGA time (s)");
        const int rowCount=visibleRows();
        if(rowCount<=0){p.drawText(r,Qt::AlignCenter,"No event sources selected");return;}
        const double dy=double(r.height())/rowCount;
        const int stride=std::max(1,int(std::ceil(17/dy)));
        for(int i=firstRow_;i<lastRow_;i+=stride){
            const int y=r.top()+int((i-firstRow_+.5)*dy);
            p.setPen(t.border);p.drawLine(r.left(),y,r.right(),y);
            p.setPen(circuitColor(rows_[i].circuit,t.dark));
            p.drawText(QRect(2,y-8,r.left()-8,16),Qt::AlignRight,
                p.fontMetrics().elidedText(rows_[i].title,Qt::ElideRight,r.left()-10));
        }
        p.save();p.setClipRect(r);
        const auto count=visibleCount();
        if(count<=16000){
            // Resolve colours once per row, then batch all spikes by colour.
            std::vector<QRgb> colors;colors.reserve(std::size_t(rowCount));
            for(int i=firstRow_;i<lastRow_;++i)colors.push_back(circuitColor(rows_[i].circuit,t.dark).rgba());
            std::map<QRgb,std::vector<QLineF>> lines;
            const double half=std::clamp(dy*.32,.5,5.0);
            for(const auto& m:marks_){
                if(!visible(m))continue;
                const double x=r.left()+(m.time-view_.start)/view_.span*r.width();
                const double y=r.top()+(m.row-firstRow_+.5)*dy;
                lines[colors[std::size_t(m.row-firstRow_)]].emplace_back(x,y-half,x,y+half);
            }
            for(const auto& batch:lines){
                p.setPen(QPen(QColor::fromRgba(batch.first),1.25));
                p.drawLines(batch.second.data(),int(batch.second.size()));
            }
        }else{
            // Exact counts per raster pixel, bounded memory and drawing cost.
            const int w=std::clamp(r.width(),1,1200),h=rowCount;
            std::vector<unsigned> bins(std::size_t(w)*h,0);
            unsigned maximum=1;
            for(const auto& m:marks_){
                if(!visible(m))continue;
                const int x=std::clamp(int((m.time-view_.start)/view_.span*w),0,w-1);
                auto& n=bins[std::size_t(m.row-firstRow_)*w+x];maximum=std::max(maximum,++n);
            }
            QImage density(w,h,QImage::Format_ARGB32);density.fill(Qt::transparent);
            for(int y=0;y<h;++y){
                const auto color=circuitColor(rows_[firstRow_+y].circuit,t.dark);
                auto* pixels=reinterpret_cast<QRgb*>(density.scanLine(y));
                for(int x=0;x<w;++x){
                    const auto n=bins[std::size_t(y)*w+x];
                    if(n)pixels[x]=qRgba(color.red(),color.green(),color.blue(),int(55+200*std::log1p(n)/std::log1p(maximum)));
                }
            }
            p.drawImage(r,density);
        }
        p.restore();
        if(!count){p.setPen(t.muted);p.drawText(r,Qt::AlignCenter,"No received events in this window");}
        if(dragging_){p.setBrush(QColor(31,111,189,36));p.setPen(QPen(QColor(31,111,189),1,Qt::DashLine));
            p.drawRect(QRect(dragStart_,dragNow_).normalized().intersected(r));}
    }
    bool zoomAt(QPointF pos,double factor){
        const auto r=plotRect();
        if(marks_.empty()||dragging_||r.width()<30||!r.contains(pos.toPoint())||
            !std::isfinite(factor)||factor<=0||factor==1.)return false;
        if(!locked_&&factor>=1.)return true;
        locked_=true;view_=plotzoom::scale({windowStart_,seconds_},view_,factor,(pos.x()-r.left())/r.width(),1e-9);
        changed();return true;
    }
    bool event(QEvent* e)override{
        if(e->type()==QEvent::NativeGesture){
            auto* g=static_cast<QNativeGestureEvent*>(e);
            if(g->gestureType()==Qt::ZoomNativeGesture&&zoomAt(g->position(),plotzoom::pinchFactor(g->value()))){
                e->accept();return true;
            }
        }
        return QWidget::event(e);
    }
    void wheelEvent(QWheelEvent* e)override{
        if(modifierWheelZoom_&&!(e->modifiers()&(Qt::ControlModifier|Qt::MetaModifier))){
            e->ignore();return;
        }
        if(zoomAt(e->position(),plotzoom::wheelFactor(e->angleDelta().y(),e->pixelDelta().y())))e->accept();
        else e->ignore();
    }
    void mousePressEvent(QMouseEvent* e)override{
        if(e->button()!=Qt::LeftButton||marks_.empty()||!plotRect().contains(e->position().toPoint()))return;
        dragging_=true;dragStart_=dragNow_=e->position().toPoint();update();e->accept();
    }
    void mouseMoveEvent(QMouseEvent* e)override{
        if(dragging_){dragNow_=e->position().toPoint();update();e->accept();}
    }
    void mouseReleaseEvent(QMouseEvent* e)override{
        if(e->button()!=Qt::LeftButton||!dragging_)return;
        dragging_=false;dragNow_=e->position().toPoint();
        const auto r=plotRect();const auto sel=QRect(dragStart_,dragNow_).normalized().intersected(r);
        if(r.width()>0&&r.height()>0&&sel.width()>8&&sel.height()>8){
            const double x0=std::clamp(double(sel.left()-r.left())/r.width(),0.,1.);
            const double x1=std::clamp(double(sel.right()-r.left()+1)/r.width(),0.,1.);
            view_=plotzoom::constrain({windowStart_,seconds_},{view_.start+x0*view_.span,(x1-x0)*view_.span},1e-9);
            const int n=visibleRows();
            if(n>0){
                const double y0=std::clamp(double(sel.top()-r.top())/r.height(),0.,1.);
                const double y1=std::clamp(double(sel.bottom()-r.top()+1)/r.height(),0.,1.);
                const int a=firstRow_+std::clamp(int(std::floor(y0*n)),0,n-1);
                const int b=firstRow_+std::clamp(int(std::ceil(y1*n)),1,n);
                firstRow_=a;lastRow_=std::max(a+1,b);
            }
            locked_=true;
        }
        changed();e->accept();
    }
    void mouseDoubleClickEvent(QMouseEvent* e)override{
        if(e->button()==Qt::LeftButton){resetZoom();if(fitCallback_)fitCallback_();e->accept();}
    }
};
class RatePlot final:public QWidget{
    std::array<double,60> total_{},selected_{};
public:
    explicit RatePlot(QWidget* parent=nullptr):QWidget(parent){setMinimumHeight(145);}
    void setData(std::array<double,60> a,std::array<double,60> b){if(total_==a&&selected_==b)return;total_=a;selected_=b;update();}
protected:
    void paintEvent(QPaintEvent*)override{
        const auto t=theme();QPainter p(this);p.fillRect(rect(),t.panel);
        const QRect r=rect().adjusted(60,12,-16,-30);if(r.width()<30||r.height()<30)return;
        const double max=std::max(1.0,*std::max_element(total_.begin(),total_.end()))*1.05;
        for(int i=0;i<=3;++i){
            const int y=r.top()+i*r.height()/3;p.setPen(t.border);p.drawLine(r.left(),y,r.right(),y);
            p.setPen(t.muted);p.drawText(QRect(0,y-8,54,16),Qt::AlignRight,QString::number(max*(3-i)/3,'g',4));
        }
        for(int i=0;i<=3;++i){
            const int x=r.left()+i*r.width()/3;p.setPen(t.border);p.drawLine(x,r.top(),x,r.bottom());
            p.setPen(t.muted);p.drawText(QRect(x-24,r.bottom()+4,48,18),Qt::AlignCenter,QString::number(-30+10*i)+"s");
        }
        auto draw=[&](const auto& values,const QColor& color){
            QPolygonF points;for(int i=0;i<60;++i)points<<QPointF(r.left()+(i+.5)*r.width()/60.,r.bottom()-values[i]/max*r.height());
            p.setPen(QPen(color,1.8));p.drawPolyline(points);
        };
        draw(total_,t.blue());draw(selected_,circuitColor("SA",t.dark));
    }
};
} // namespace eventui

class HpuEventMonitor final:public QWidget{
    SpikeUlike& system_;
    const eventui::AddressMap map_=eventui::spikeUlikeAddressMap();
    bool paused_=false;
    std::bitset<512> raw_,selected_;
    std::array<QPushButton*,66> taxels_{};
    std::vector<QPushButton*> circuits_;
    std::array<QLabel*,4> metrics_{};
    QLabel *detail_{};
    QPushButton* pauseButton_{};
    QWidget *taxelPanel_{},*circuitPanel_{};
    QVBoxLayout* circuitLayout_{};
    QComboBox *group_{},*window_{};
    QLineEdit* addressFilter_{};
    eventui::Raster* raster_{};eventui::RatePlot* rate_{};
    std::vector<eventui::Row> rows_;
    std::array<int,512> rowIndex_{};
    HpuHistoryWindow frozen_;
    std::uint64_t lastRevision_=std::numeric_limits<std::uint64_t>::max();
    double lastEnd_=std::numeric_limits<double>::quiet_NaN(),lastSeconds_=0;
    bool rasterTruncated_=false;
    static QPushButton* button(const QString& text,QWidget* context,std::function<void()> action){
        auto* b=new QPushButton(text);b->setCursor(Qt::PointingHandCursor);
        QObject::connect(b,&QPushButton::clicked,context,[action=std::move(action)](){action();});return b;
    }
    static QPushButton* toggle(const QString& text,bool checked=true){
        auto* b=new QPushButton(text);b->setCheckable(true);b->setChecked(checked);b->setAutoExclusive(false);
        b->setProperty("visualRole",QString("channel"));b->setCursor(Qt::PointingHandCursor);return b;
    }
    void rebuildCircuits(){
        while(auto* item=circuitLayout_->takeAt(0)){delete item->widget();delete item;}
        circuits_.clear();QStringList names;
        for(const auto& s:map_)if(s.taxel&&!names.contains(s.circuit))names<<s.circuit;
        for(const auto& name:names){
            auto* b=toggle(name);circuits_.push_back(b);circuitLayout_->addWidget(b);
            connect(b,&QPushButton::toggled,this,[this](){refitSelection();});
        }
    }
    std::vector<eventui::Row> rows(){
        std::vector<eventui::Row> result;selected_.reset();
        const bool named=group_->currentIndex()!=0;
        QStringList activeCircuits;
        for(auto* c:circuits_)if(c->isChecked())activeCircuits<<c->text();
        for(int a=0;a<512;++a){
            if(!raw_.test(a))continue;
            const auto& s=map_[a];
            if(named&&(!s.taxel||!taxels_[s.taxel-1]->isChecked()||!activeCircuits.contains(s.circuit)))continue;
            selected_.set(a);
            const auto title=named?QString("T%1 / %2 [%3]").arg(s.taxel).arg(s.circuit).arg(a):QString::number(a);
            result.push_back({a,title,named?s.circuit:QString()});
        }
        if(named)std::sort(result.begin(),result.end(),[this](const auto& a,const auto& b){
            const auto& x=map_[a.address];const auto& y=map_[b.address];
            if(group_->currentIndex()==2&&x.circuit!=y.circuit)return x.circuit<y.circuit;
            if(x.taxel!=y.taxel)return x.taxel<y.taxel;
            return a.address<b.address;
        });
        return result;
    }
    static void setText(QLabel* label,const QString& text){if(label->text()!=text)label->setText(text);}
    void rebuildRows(){
        rows_=rows();rowIndex_.fill(-1);
        for(int i=0;i<int(rows_.size());++i)rowIndex_[rows_[i].address]=i;
    }
    void updateDetail(){
        const auto visible=raster_->visibleCount();
        auto text=QString("%1 sources | %2 plotted events | %3 | %4")
            .arg(raster_->visibleRows()).arg(qulonglong(visible)).arg(visible>16000?"Density":"Individual spikes")
            .arg(raster_->zoomLocked()?"Zoomed / frozen raster (reception continues)":paused_?"Paused":"Live FPGA window");
        if(rasterTruncated_)text+=" | Retained buffer may truncate window";
        const auto discontinuities=system_.timestampDiscontinuities();
        if(discontinuities)text+=QString(" | Clock discontinuities: %1").arg(qulonglong(discontinuities));
        setText(detail_,text);
    }
    void renderRaster(const HpuHistoryWindow& data){
        if(!raster_->acceptsLiveData())return;
        const double seconds=window_->currentData().toDouble();
        std::vector<eventui::Mark> marks;marks.reserve(data.events.size());
        for(const auto& e:data.events){
            if(e.address<0||e.address>=512)continue;
            const int row=rowIndex_[e.address];
            const double age=data.end-e.fpgaSeconds;
            if(row>=0&&age>=0&&age<=seconds)marks.push_back({row,e.fpgaSeconds-data.end});
        }
        rasterTruncated_=data.possiblyTruncated(seconds);
        raster_->setData(rows_,std::move(marks),seconds);
        lastRevision_=data.info.revision;lastEnd_=data.end;lastSeconds_=seconds;
        updateDetail();
    }
    void renderStatistics(const HpuHistoryWindow& data){
        std::bitset<66> activeTaxels;
        std::array<double,60> all{},filtered{};
        unsigned global=0,selected=0;
        const auto latestBin=std::int64_t(std::floor(data.end*2));
        for(const auto& e:data.events){
            if(e.address<0||e.address>=512||!std::isfinite(e.fpgaSeconds))continue;
            const auto a=std::size_t(e.address);const bool sel=selected_.test(a);
            const double age=data.end-e.fpgaSeconds;
            if(age>=0&&age<1){++global;if(sel)++selected;if(map_[a].taxel)activeTaxels.set(map_[a].taxel-1);}
            const auto b=std::int64_t(std::floor(e.fpgaSeconds*2))-(latestBin-59);
            if(b>=0&&b<60){all[b]+=2;if(sel)filtered[b]+=2;}
        }
        const QString prefix=data.possiblyTruncated(1)?QString(">="):QString();
        setText(metrics_[0],QString::number(qulonglong(data.info.total)));
        setText(metrics_[1],prefix+QString::number(global)+" /s");
        setText(metrics_[2],QString("%1 / 66").arg(int(activeTaxels.count())));
        setText(metrics_[3],prefix+QString::number(selected)+" /s");
        rate_->setData(all,filtered);
    }
    void refitSelection(){
        rebuildRows();raster_->resetZoom();
        if(paused_){renderRaster(frozen_);renderStatistics(frozen_);}
        else refresh(true);
    }
    void fitLive(){raster_->resetZoom();if(paused_)pauseButton_->setChecked(false);else refresh(true);}
public:
    explicit HpuEventMonitor(SpikeUlike& system,QWidget* parent=nullptr):QWidget(parent),system_(system){
        using namespace eventui;
        raw_.set();auto* root=new QVBoxLayout(this);root->setContentsMargins(0,0,0,0);root->setSpacing(8);
        auto* dashboard=new QHBoxLayout;dashboard->setSpacing(8);
        const std::array<QString,4> names{{"Total received events","Global rate (1 s)","Active taxels","Selected rate (1 s)"}};
        const std::array<QString,4> colors{{"#50adff","#45dfc9","#bf9bff","#ffc06a"}};
        for(int i=0;i<4;++i){
            auto* card=panel();auto* l=new QVBoxLayout(card);l->setContentsMargins(10,8,10,8);
            auto* title=label(names[i]);l->addWidget(title);
            metrics_[i]=label("0","title");l->addWidget(metrics_[i]);dashboard->addWidget(card,1);
        }
        root->addLayout(dashboard);
        auto* body=new QHBoxLayout;root->addLayout(body,1);
        auto* sidebar=panel();auto* side=new QVBoxLayout(sidebar);side->setContentsMargins(9,8,9,8);sidebar->setMinimumWidth(270);
        side->addWidget(label("Display selection","heading"));
        auto* displayNote=label("Filters plots only. Acquisition and recording continue for all received events.");displayNote->setWordWrap(true);side->addWidget(displayNote);
        auto* mapping=label("330 addresses / 66 taxels");
        side->addWidget(mapping);
        taxelPanel_=new QWidget;auto* taxelLayout=new QVBoxLayout(taxelPanel_);taxelLayout->setContentsMargins(0,0,0,0);
        auto* actions=new QHBoxLayout;actions->addWidget(label("Taxels","heading"),1);
        for(bool on:{true,false})actions->addWidget(button(on?"All":"Clear",this,[this,on](){
            for(auto* b:taxels_){QSignalBlocker block(b);b->setChecked(on);}refitSelection();
        }));
        taxelLayout->addLayout(actions);
        auto* grid=new QGridLayout;grid->setSpacing(3);
        for(int i=0;i<66;++i){
            // Display filter only: reception and recording are independent.
            auto* b=toggle(QString::number(i+1),false);b->setMinimumWidth(31);b->setStyleSheet("padding:4px 3px;");
            taxels_[i]=b;grid->addWidget(b,i/6,i%6);
            connect(b,&QPushButton::toggled,this,[this](){refitSelection();});
        }
        taxelLayout->addLayout(grid);side->addWidget(taxelPanel_);taxelPanel_->setEnabled(true);
        circuitPanel_=new QWidget;auto* circuitBox=new QVBoxLayout(circuitPanel_);circuitBox->setContentsMargins(0,0,0,0);
        circuitBox->addWidget(label("Subcircuits","heading"));
        circuitLayout_=new QVBoxLayout;circuitBox->addLayout(circuitLayout_);side->addWidget(circuitPanel_);circuitPanel_->setEnabled(true);
        side->addWidget(label("Raw address filter"));
        addressFilter_=new QLineEdit;addressFilter_->setPlaceholderText("All, or 12, 45-50, 0x7C");side->addWidget(addressFilter_);
        auto* filter=button("Apply address filter",this,[this](){
            if(!parseAddresses(addressFilter_->text(),raw_)){QMessageBox::warning(this,"AER filter","Use comma-separated addresses/ranges from 0 to 511.");return;}refitSelection();
        });
        side->addWidget(filter);connect(addressFilter_,&QLineEdit::returnPressed,filter,&QPushButton::click);
        side->addWidget(button("Clear address filter",this,[this](){addressFilter_->clear();raw_.set();refitSelection();}));
        side->addStretch();
        auto* scroll=new QScrollArea;scroll->setWidgetResizable(true);scroll->setWidget(sidebar);
        scroll->setMinimumWidth(290);scroll->setMaximumWidth(360);body->addWidget(scroll);
        auto* work=new QVBoxLayout;body->addLayout(work,1);
        auto* toolbar=new QHBoxLayout;toolbar->addWidget(label("Spike raster","heading"),1);
        window_=new QComboBox;for(double s:{.001,.01,.1,.5,1.,5.,10.,30.})window_->addItem(s<1?QString("%1 ms").arg(s*1000):QString("%1 s").arg(s),s);
        window_->setCurrentIndex(5);toolbar->addWidget(window_);
        group_=new QComboBox;group_->addItems({"Raw address","By taxel","By circuit"});
        group_->setCurrentIndex(1);toolbar->addWidget(group_);
        auto* pause=button("Pause",this,[](){});
        pauseButton_=pause;pause->setCheckable(true);toolbar->addWidget(pause);
        auto* fit=button("Fit / Live",this,[this](){fitLive();});
        fit->setToolTip("Reset zoom and resume live raster");toolbar->addWidget(fit);
        auto* clear=button("Clear",this,[this](){
            if(QMessageBox::question(this,"Clear event history",
                "Delete all locally retained HPU events, including unselected sources and local rate history? Acquisition and active recordings continue.",
                QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes)return;
            system_.clearEventHistory();clearView();
        });
        clear->setToolTip("Clear all locally retained events, not recordings or FPGA configuration");
        toolbar->addWidget(clear);
        work->addLayout(toolbar);
        raster_=new Raster;work->addWidget(raster_,4);
        raster_->setFitCallback([this](){fitLive();});
        raster_->setZoomCallback([this](){updateDetail();});
        detail_=label("Waiting for events");detail_->setWordWrap(true);work->addWidget(detail_);
        auto* ratePanel=panel();auto* rates=new QVBoxLayout(ratePanel);rates->setContentsMargins(7,6,7,6);
        rates->addWidget(label("Host-received event rate | Global (blue) / Selected (teal)","heading"));
        rate_=new RatePlot;rates->addWidget(rate_);work->addWidget(ratePanel,1);
        connect(window_,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this](){refitSelection();});
        connect(group_,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this](){refitSelection();});
        connect(pause,&QPushButton::toggled,this,[this,pause](bool on){
            paused_=on;pause->setText(on?"Resume":"Pause");
            if(on){
                // Keep a single 30 s snapshot so filters and window duration
                // remain editable while paused, without acquiring newer data.
                frozen_=system_.eventHistoryWindow(30.);
                renderRaster(frozen_);renderStatistics(frozen_);updateDetail();
            }else{
                frozen_={};raster_->resetZoom();refresh(true);
            }
        });
        rebuildCircuits();rebuildRows();renderRaster({});renderStatistics({});
    }
    std::bitset<512> displayedAddressSelection()const{return selected_;}
    void clearView(){
        frozen_={};raster_->resetZoom();
        {const QSignalBlocker blocker(pauseButton_);pauseButton_->setChecked(false);pauseButton_->setText("Pause");}
        paused_=false;
        // Reset even when hidden; no pre-clear marks should remain visible.
        HpuHistoryWindow empty;empty.info=system_.eventHistoryInfo();
        renderRaster(empty);renderStatistics(empty);
        refresh(true);
    }
    // Called by the shared 50 ms plot timer. The statistics timer is separate.
    void refresh(bool force=false){
        if(!isVisible()||paused_)return;
        if(raster_->acceptsLiveData()){
            const double seconds=window_->currentData().toDouble();
            const auto data=system_.eventHistoryWindow(seconds);
            if(force||data.info.revision!=lastRevision_||data.end!=lastEnd_||seconds!=lastSeconds_)
                renderRaster(data);
        }
        if(force){refreshStatistics();updateDetail();}
    }
    void refreshStatistics(){
        if(!isVisible()||paused_)return;
        renderStatistics(system_.eventHistoryWindow(30.));
        if(!raster_->acceptsLiveData())updateDetail();
    }
};
} // namespace xu5
