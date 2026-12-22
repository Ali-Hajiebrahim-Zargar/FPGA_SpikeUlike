#pragma once
#include "signal_replay.hpp"
#include "replay_playback.hpp"
#include "adc_signals.hpp"
#include "plot_zoom.hpp"
#include "replay_pdf_axes.hpp"
#include "replay_controls.hpp"
#include "gui_theme.hpp"
#include <QtCore/QSaveFile>
#include <QtCore/QSizeF>
#include <QtCore/QStringList>
#include <QtGui/QFont>
#include <QtGui/QFontMetrics>
#include <QtGui/QPainter>
#include <QtGui/QPdfWriter>
#include <QtGui/QPageLayout>
#include <QtGui/QPageSize>

namespace xu5gui {
using namespace xu5;
inline QString replayTrackLabel(int id){
    if(replayIsAer(id)){
        const auto address=replayAddress(id);const auto s=aerSignal(address);
        if(s.taxel){
            const auto label=AerCircuitNames[static_cast<std::size_t>(s.circuit)];
            return QString("T%1 / %2 | AER %3").arg(s.taxel).arg(QString::fromUtf8(label.data(),qsizetype(label.size()))).arg(address);
        }
        return QString("AER %1").arg(address);
    }
    const int adc=replayAdc(id),ch=replayChannel(id);
    const auto* signal=findAdcSignal(adc,ch);
    const auto physical=QString("ADC%1 CH%2").arg(adc).arg(ch);
    return (signal?QString::fromUtf8(signal->name.data(),qsizetype(signal->name.size())):physical)+ " | "+physical;
}
inline QString replayShortLabel(int id){
    if(replayIsAer(id))return QString("AER %1").arg(replayAddress(id));
    return QString("ADC%1 CH%2").arg(replayAdc(id)).arg(replayChannel(id));
}
// Shared plot geometry and vector painting. No QWidget is used here, so an
// immutable copy of the view settings can render a PDF on the export worker.
class ReplayPlotRenderer {
protected:
    const std::vector<ReplayChannelPreview>* data_=nullptr;
    double a_=0,b_=1,head_=0,segmentStart_=0;
    int layout_=0,focus_=0;
    std::array<double,4> scales_{{2.5,2.5,2.5,2.5}};
    bool autoY_=false,playing_=false;
    std::optional<PlaybackRange> inspectionCoverage_;
    bool heldInspection_=false;
    std::optional<double> cursorA_,cursorB_;
    QPointF press_,dragNow_;
    QRectF pressedPlot_;
    bool dragging_=false,draggingY_=false;
    int dragYTrack_=-1;
    plotzoom::Axis dragYSource_{0,1};
    // Index 0 is the overlay; actual tracks use their stable channel ID.
    std::array<std::optional<plotzoom::Axis>,ReplayTrackCount+1> manualY_{};
    int resizeRow_=-1;
    double resizeY_=0,resizeFirst_=0,resizeSecond_=0,resizeTotal_=0;
    std::array<double,ReplayTrackCount> rowWeights_{};
    struct Cell {QRectF outer,plot;int index;bool bottom;bool events=false;};
    bool hasEvents()const{return data_&&std::any_of(data_->begin(),data_->end(),[](const auto& d){return replayIsAer(d.channel);});}
    bool overlay()const{return layout_==1&&!focus_&&!hasEvents();}
    int columns()const{return layout_==2&&!focus_&&!hasEvents()&&data_&&data_->size()>1?2:1;}
    std::vector<int> indices()const{
        std::vector<int> out;if(!data_)return out;
        for(int i=0;i<int(data_->size());++i)if(!focus_||(*data_)[std::size_t(i)].channel==focus_)out.push_back(i);
        return out;
    }
    std::vector<Cell> cells(QSizeF size)const{
        const auto ids=indices();if(ids.empty())return {};
        const int cols=columns(),rows=overlay()?1:(int(ids.size())+cols-1)/cols;
        const double w=std::max(1.,(size.width()-8.0)/cols),h=std::max(1.,size.height()-28.0);
        std::vector<double> heights(std::size_t(rows),h/rows);
        if(cols==1&&!overlay()&&!focus_){
            double total=0;for(int id:ids)total+=rowWeights_[(*data_)[std::size_t(id)].channel-1];
            for(int i=0;i<rows;++i)heights[std::size_t(i)]=h*rowWeights_[(*data_)[std::size_t(ids[std::size_t(i)])].channel-1]/total;
        }
        std::vector<Cell> out;double top=4;
        for(int row=0;row<rows;++row){
            for(int col=0;col<cols;++col){
                const int k=row*cols+col;if(k>=int(ids.size()))break;
                QRectF outer(4+col*w,top,w,heights[std::size_t(row)]);
                QRectF plot=outer.adjusted(51,19,-9,-5);
                out.push_back({outer,plot,overlay()?-1:ids[std::size_t(k)],row==rows-1||k+cols>=int(ids.size())});
                if(overlay())break;
            }
            top+=heights[std::size_t(row)];
        }
        return out;
    }
    double timeAt(double x,const QRectF& r)const{return a_+(b_-a_)*std::clamp((x-r.left())/std::max(1.,r.width()),0.,1.);}
    QRectF focusRect(const Cell& c)const{return QRectF(c.outer.right()-30,c.outer.top(),25,18);}
    QRectF fitYRect(const Cell& c)const{return QRectF(c.outer.right()-(c.index<0?56:87),c.outer.top(),52,18);}
    QRectF yAxisRect(const Cell& c)const{return QRectF(c.outer.left(),c.plot.top(),c.plot.left()-c.outer.left(),c.plot.height());}
    int yTrack(const Cell& c)const{
        if(c.index<0)return 0;
        const int ch=(*data_)[std::size_t(c.index)].channel;
        return replayIsAer(ch)?-1:ch;
    }
    bool validYTrack(int id)const{return id>=0&&id<int(manualY_.size());}
    double voltageFactor(int id)const{return scales_[std::size_t(std::max(1,replayAdc(id))-1)]/4096.;}
    double minimumYSpan(const Cell& c)const{
        if(c.index>=0)return std::max(1e-6,voltageFactor((*data_)[std::size_t(c.index)].channel));
        return std::max(1e-6,*std::max_element(scales_.begin(),scales_.end())/4096.);
    }
    plotzoom::Axis autoYAxis(const Cell& cell)const{
        double lo=-.05,hi=1.85;
            if(autoY_&&yTrack(cell)>=0){
                bool found=false;double mn=0,mx=0;
                for(int i=0;i<int(data_->size());++i){
                    const auto& d=(*data_)[std::size_t(i)];if((cell.index>=0&&cell.index!=i)||!d.waveform.count||replayIsAer(d.channel))continue;
                    const double factor=voltageFactor(d.channel);
                    if(playing_||d.waveform.start<a_||d.waveform.end>b_){
                        // Cached look-ahead or an overview outside the viewport
                        // must not set the visible voltage scale.
                        const auto& points=d.waveform.points;
                        auto first=std::lower_bound(points.begin(),points.end(),playing_?std::max(a_,segmentStart_):a_,[](const Sample& s,double t){return s.t<t;});
                        auto last=std::upper_bound(first,points.end(),b_,[](double t,const Sample& s){return t<s.t;});
                        for(auto it=first;it!=last;++it){const double v=it->code*factor;if(!found){mn=mx=v;found=true;}else{mn=std::min(mn,v);mx=std::max(mx,v);}}
                    }else{
                        const double a=d.minCode*factor,b=d.maxCode*factor;
                        if(!found){mn=a;mx=b;found=true;}else{mn=std::min(mn,a);mx=std::max(mx,b);}
                    }
                }
                if(found){const double pad=std::max(2*(*std::max_element(scales_.begin(),scales_.end()))/4096.,(mx-mn)*.05);lo=mn-pad;hi=mx+pad;}
            }

        return {lo,hi-lo};
    }
    plotzoom::Axis displayYAxis(const Cell& c)const{
        const int id=yTrack(c);
        if(validYTrack(id)&&manualY_[std::size_t(id)])return *manualY_[std::size_t(id)];
        return autoYAxis(c);
    }
    plotzoom::Axis yDomain(const Cell& c)const{
        const auto axis=autoYAxis(c);
        const double lo=std::min(-.05,axis.start),hi=std::max(1.85,axis.start+axis.span);
        return {lo,hi-lo};
    }
    QColor traceColor(int ch,bool dark)const{
        static const std::array<const char*,12> light{{"#1468ba","#087d70","#8a43bc","#a0600b","#ad3b78","#477b21","#087b91","#5454b9","#b45d24","#087c84","#886618","#a13b88"}};
        static const std::array<const char*,12> night{{"#60a5fa","#45dfc9","#ce92ff","#ffc06a","#f18dbb","#8ce4ae","#43cbdc","#a9a9ff","#f2ab68","#67e8f9","#e6c46a","#f0a2dd"}};
        return QColor((dark?night:light)[std::size_t((ch-1)%12)]);
    }
    QColor pdfTraceColor(int ch)const{
        static const std::array<const char*,6> analog{{"#2463a6","#b44978","#455a64","#5b6e26","#6c4b8d","#805536"}};
        static const std::array<const char*,5> aer{{"#00866a","#c75a14","#8654b3","#127c96","#b34e69"}};
        if(replayIsAer(ch)){
            const auto signal=aerSignal(replayAddress(ch));
            return QColor(signal.taxel?aer[std::size_t(signal.circuit)]:"#64748b");
        }
        // Unique colors within an overlay; single analog plots use blue.
        if(!overlay())return QColor(analog.front());
        const auto it=std::find_if(data_->begin(),data_->end(),[&](const auto& d){return d.channel==ch;});
        return QColor(analog[std::size_t(it-data_->begin())%analog.size()]);
    }
    static QString pdfAnalogName(int ch){
        const auto* signal=findAdcSignal(replayAdc(ch),replayChannel(ch));
        if(!signal)return replayShortLabel(ch);
        auto name=QString::fromUtf8(signal->name.data(),qsizetype(signal->name.size()));
        if(name.startsWith("dbg_ana_"))name.remove(0,8);
        return name;
    }
    static QString pdfEventName(int ch){
        const auto signal=aerSignal(replayAddress(ch));
        if(!signal.taxel)return replayShortLabel(ch);
        const auto name=AerCircuitNames[std::size_t(signal.circuit)];
        return QString("T%1 / %2").arg(signal.taxel).arg(QString::fromUtf8(name.data(),qsizetype(name.size())));
    }
    static QString tickText(double value,const replaypdf::Ticks& ticks){
        if(ticks.step<1e-12||std::abs(value)>=1e9)return QString::number(value,'g',6);
        return QString::number(value==0?0:value,'f',ticks.decimals);
    }
    bool pdfCursorVisible(const std::optional<double>& cursor)const{return cursor&&*cursor>=a_&&*cursor<=b_;}
    bool pdfHasCursor()const{return pdfCursorVisible(cursorA_)||pdfCursorVisible(cursorB_);}
    static constexpr int pdfAnalogHeight=176,pdfEventHeight=36,pdfOverlayBody=210,pdfBottom=42;
    int pdfHeight(std::size_t adc,std::size_t events)const{
        if(layout_==1)return pdfOverlayBody+20*int((adc+1)/2)+pdfBottom+(pdfHasCursor()?18:0);
        const int rows=layout_==2?int((adc+1)/2):int(adc);
        return rows*pdfAnalogHeight+int(events)*pdfEventHeight+pdfBottom+(pdfHasCursor()?18:0);
    }
    void drawTracks(QPainter& p,const Cell& cell,bool dark,bool pdf=false)const{
        const auto r=cell.plot;
        const auto axis=displayYAxis(cell);
        auto x=[&](double t){return r.left()+(t-a_)/(b_-a_)*r.width();};
        auto y=[&](double code,int id){return r.bottom()-(code*voltageFactor(id)-axis.start)/axis.span*r.height();};
        auto visible=[&](int i){return cell.index<0||cell.index==i;};
        auto colorFor=[&](int ch){return pdf?pdfTraceColor(ch):traceColor(ch,dark);};
        for(int i=0;i<int(data_->size());++i){
            const auto& d=(*data_)[std::size_t(i)];if(!visible(i))continue;
            p.save();p.setClipRect(r);
            if(inspectionCoverage_&&!heldInspection_){
                const double left=std::max(a_,inspectionCoverage_->start),right=std::min(b_,inspectionCoverage_->end);
                p.setClipRect(QRectF(x(left),r.top(),std::max(0.,x(right)-x(left)),r.height()),Qt::IntersectClip);
            }
            p.setPen(QPen(colorFor(d.channel),pdf?1.55:1.2));
            if(replayIsAer(d.channel)){
                const auto color=colorFor(d.channel);
                const double low=playing_?std::max(a_,segmentStart_):a_;
                for(const auto& bin:d.eventBins){
                    if(bin.last<low||bin.first>b_)continue;
                    // Individual event when count=1; occupied extent otherwise.
                    // Never draw cached future timestamps past the playhead.
                    const double left=std::max(low,bin.first),right=std::min(b_,bin.last);
                    if(right<left)continue;
                    const double mid=r.center().y(),half=pdf?std::min(12.,r.height()*.42):std::min(16.,r.height()*.32);
                    p.setPen(QPen(color,pdf?1.4:1.3));
                    if(bin.count==1||bin.first==bin.last){
                        if(bin.first>=low&&bin.first<=b_)p.drawLine(QPointF(x(bin.first),mid-half),QPointF(x(bin.first),mid+half));
                    }else{
                        QColor fill=color;fill.setAlpha(int(std::min(210.,65.+35.*std::log1p(double(bin.count)))));
                        p.fillRect(QRectF(x(left),mid-half,std::max(1.,x(right)-x(left)),2*half),fill);
                    }
                }
                p.restore();continue;
            }
            auto first=std::lower_bound(d.waveform.points.begin(),d.waveform.points.end(),playing_?std::max(a_,segmentStart_):a_,[](const Sample& s,double t){return s.t<t;});
            auto last=std::upper_bound(first,d.waveform.points.end(),b_,[](double t,const Sample& s){return t<s.t;});
            if(!playing_){
                if(first!=d.waveform.points.begin())--first;
                if(last!=d.waveform.points.end())++last;
            }
            auto gap=d.gaps.begin();QPolygonF poly;
            auto flush=[&](){if(poly.size()>1)p.drawPolyline(poly);else if(poly.size()==1)p.drawEllipse(poly.front(),2,2);poly.clear();};
            for(auto it=first;it!=last;++it){while(gap!=d.gaps.end()&&gap->second<=it->t){flush();++gap;}poly.append(QPointF(x(it->t),y(it->code,d.channel)));}
            flush();p.restore();
        }
    }
    void drawPdfPlots(QPainter& p,QSizeF size,bool rasterLayout)const{
        p.fillRect(QRectF(QPointF(0,0),size),Qt::white);
        const QColor ink("#263647"),muted("#526274"),grid("#e2e8ef"),axisColor("#8290a0");
        const auto unit=replaypdf::timeUnit(b_-a_);
        const auto xt=replaypdf::niceTicks(0,(b_-a_)*unit.factor,columns()==2?4:6);
        const QFont regular=p.font();
        QFont heading=regular;heading.setBold(true);heading.setPixelSize(13);
        QFont small=regular;small.setPixelSize(10);
        const auto ids=indices();
        const int cols=columns(),rows=overlay()?1:(int(ids.size())+cols-1)/cols;
        const double cellWidth=size.width()/cols;
        const double left=rasterLayout?112:64;
        double top=4;
        for(int row=0;row<rows;++row){
            const bool events=!overlay()&&replayIsAer((*data_)[std::size_t(ids[std::size_t(row*cols)])].channel);
            const double header=overlay()?20*int((ids.size()+1)/2)+6:events?3:25;
            const double height=overlay()?pdfOverlayBody+header-6:events?pdfEventHeight:pdfAnalogHeight;
            for(int col=0;col<cols;++col){
                const int k=row*cols+col;if(k>=int(ids.size()))break;
                const QRectF outer(col*cellWidth,top,cellWidth,height);
                const QRectF r=outer.adjusted(left,header,-15,events?-3:-9);
                const Cell cell{outer,r,overlay()?-1:ids[std::size_t(k)],overlay()||k+cols>=int(ids.size()),events};
                const auto yAxis=displayYAxis(cell);
                auto x=[&](double relative){return r.left()+relative/((b_-a_)*unit.factor)*r.width();};
                auto y=[&](double voltage){return r.bottom()-(voltage-yAxis.start)/yAxis.span*r.height();};
                p.setFont(regular);p.setPen(QPen(grid,.8));
                for(double value:xt.values)p.drawLine(QPointF(x(value),r.top()),QPointF(x(value),r.bottom()));
                if(!events){
                    const auto yt=replaypdf::niceTicks(yAxis.start,yAxis.start+yAxis.span,4);
                    for(double value:yt.values){
                        const double yy=y(value);
                        p.setPen(QPen(grid,.8));p.drawLine(QPointF(r.left(),yy),QPointF(r.right(),yy));
                        p.setPen(muted);p.drawText(QRectF(r.left()-49,yy-8,42,16),Qt::AlignRight|Qt::AlignVCenter,tickText(value,yt));
                    }
                    p.setPen(QPen(axisColor,.9));p.drawLine(r.topLeft(),r.bottomLeft());
                    p.drawLine(r.bottomLeft(),r.bottomRight());
                    p.save();p.translate(r.left()-56,r.center().y());p.rotate(-90);p.setPen(ink);
                    p.drawText(QRectF(-r.height()/2,-8,r.height(),16),Qt::AlignCenter,"Voltage (V)");p.restore();
                    const auto legend=[&](int ch,QRectF rect){
                        const auto color=pdfTraceColor(ch);p.setPen(QPen(color,2.2));
                        p.drawLine(QPointF(rect.left(),rect.center().y()),QPointF(rect.left()+12,rect.center().y()));
                        const QString physical=replayShortLabel(ch);
                        p.setFont(small);const int detail=p.fontMetrics().horizontalAdvance(physical);
                        p.setPen(muted);p.drawText(rect.adjusted(0,0,-1,0),Qt::AlignRight|Qt::AlignVCenter,physical);
                        p.setFont(heading);p.setPen(ink);const auto name=pdfAnalogName(ch);
                        const auto nameRect=rect.adjusted(17,0,-detail-8,0);
                        p.drawText(nameRect,Qt::AlignLeft|Qt::AlignVCenter,p.fontMetrics().elidedText(name,Qt::ElideRight,int(std::max(0.,nameRect.width()))));
                    };
                    if(overlay()){
                        const double w=r.width()/(ids.size()==1?1:2);
                        for(int i=0;i<int(ids.size());++i)
                            legend((*data_)[std::size_t(ids[std::size_t(i)])].channel,QRectF(r.left()+(i%2)*w,top+(i/2)*20,w-8,18));
                    }else legend((*data_)[std::size_t(cell.index)].channel,QRectF(r.left(),top,r.width(),20));
                }else{
                    const auto& d=(*data_)[std::size_t(cell.index)];
                    p.setFont(heading);p.setPen(pdfTraceColor(d.channel));
                    const QRectF label(outer.left()+3,r.top(),left-11,16);
                    p.drawText(label,Qt::AlignLeft|Qt::AlignVCenter,p.fontMetrics().elidedText(pdfEventName(d.channel),Qt::ElideRight,int(label.width())));
                    p.setFont(small);p.setPen(muted);
                    p.drawText(label.translated(0,15),Qt::AlignLeft|Qt::AlignVCenter,QString("%1 events").arg(qulonglong(d.waveform.count)));
                    p.setPen(QPen(grid,.9));p.drawLine(QPointF(r.left(),r.center().y()),QPointF(r.right(),r.center().y()));
                    if(cell.bottom){p.setPen(QPen(axisColor,.9));p.drawLine(r.bottomLeft(),r.bottomRight());}
                }
                drawTracks(p,cell,false,true);
                auto cursor=[&](const std::optional<double>& t,Qt::PenStyle style){
                    if(!pdfCursorVisible(t))return;
                    const double xx=x((*t-a_)*unit.factor);
                    p.setPen(QPen(QColor("#596579"),1.,style));
                    p.drawLine(QPointF(xx,r.top()),QPointF(xx,r.bottom()));
                };
                cursor(cursorA_,Qt::DashLine);cursor(cursorB_,Qt::DashDotLine);
                if(cell.bottom){
                    p.setFont(regular);
                    for(double value:xt.values){
                        const double xx=x(value);p.setPen(QPen(axisColor,.9));
                        p.drawLine(QPointF(xx,r.bottom()),QPointF(xx,r.bottom()+4));
                        p.setPen(muted);
                        const auto label=tickText(value,xt);
                        const double labelWidth=p.fontMetrics().horizontalAdvance(label)+4.;
                        const double labelLeft=std::clamp(xx-labelWidth/2,outer.left(),std::max(outer.left(),outer.right()-labelWidth));
                        p.drawText(QRectF(labelLeft,r.bottom()+5,labelWidth,15),Qt::AlignCenter,label);
                    }
                    p.setPen(ink);p.drawText(QRectF(r.left(),r.bottom()+21,r.width(),17),Qt::AlignCenter,
                        QString("Time (%1)").arg(QString::fromUtf8(unit.label)));
                }
                if(overlay())break;
            }
            top+=height;
        }
        if(pdfHasCursor()){
            // Only requested measurement annotations, in the same relative time units.
            QStringList labels;
            auto addCursor=[&](const std::optional<double>& t,const QString& name){
                if(pdfCursorVisible(t))labels<<QString("%1: %2 %3").arg(name).arg((*t-a_)*unit.factor,0,'g',6).arg(QString::fromUtf8(unit.label));
            };
            addCursor(cursorA_,"A (dashed)");addCursor(cursorB_,"B (dash-dot)");
            p.setFont(small);p.setPen(muted);
            p.drawText(QRectF(0,size.height()-17,size.width(),15),Qt::AlignCenter,labels.join("     "));
        }
    }
public:
    ReplayPlotRenderer(){rowWeights_.fill(1);}
    int focusedTrack()const{return focus_;}

    ReplayPlotRenderer pdfSnapshot(bool includeCursors,bool focused)const{
        auto copy=*this;
        copy.data_=nullptr; // never retain a pointer into the GUI's preview
        copy.playing_=copy.dragging_=copy.draggingY_=copy.heldInspection_=false;
        copy.inspectionCoverage_.reset();copy.resizeRow_=-1;
        copy.focus_=0;copy.rowWeights_.fill(1);
        if(focused)copy.layout_=0;
        if(!includeCursors){copy.cursorA_.reset();copy.cursorB_.reset();}
        return copy;
    }
    void drawPlots(QPainter& p,QSizeF size,bool dark)const{
        guitheme::Theme theme(dark);
        const QRectF bounds(QPointF(0,0),size);
        p.fillRect(bounds,theme.panel);
        const auto layout=cells(size);
        if(layout.empty()){p.setPen(theme.muted);p.drawText(bounds,Qt::AlignCenter,"Open a recording and select signals");return;}
        for(const auto& cell:layout){
            const auto r=cell.plot;if(r.width()<10||r.height()<10)continue;
            auto x=[&](double t){return r.left()+(t-a_)/(b_-a_)*r.width();};
            const bool eventRow=cell.index>=0&&replayIsAer((*data_)[std::size_t(cell.index)].channel);
            const auto axis=displayYAxis(cell);
            const double lo=axis.start,hi=axis.start+axis.span;
            const int ticks=std::clamp(int(r.height()/30),1,4);
            const int xTicks=std::clamp(int(r.width()/85),1,4);
            p.setPen(theme.border);
            for(int j=0;j<=xTicks;++j){const double xx=r.left()+r.width()*j/xTicks;p.drawLine(QPointF(xx,r.top()),QPointF(xx,r.bottom()));}
            for(int j=0;!eventRow&&j<=ticks;++j){
                const double yy=r.top()+r.height()*j/ticks;p.drawLine(QPointF(r.left(),yy),QPointF(r.right(),yy));
                p.setPen(theme.muted);p.drawText(QRectF(cell.outer.left(),yy-7,45,14),Qt::AlignRight,QString::number(hi-(hi-lo)*j/ticks,'g',4));p.setPen(theme.border);
            }
            if(cell.index>=0){
                const auto& d=(*data_)[std::size_t(cell.index)];p.setPen(traceColor(d.channel,theme.dark));
                const QString label=replayTrackLabel(d.channel)+(eventRow?QString(" | %1 events (binned)").arg(qulonglong(d.waveform.count)):QString());
                const double labelWidth=std::max(1.,r.width()-(eventRow?28:85));
                p.drawText(QRectF(r.left(),cell.outer.top(),labelWidth,18),Qt::AlignVCenter,p.fontMetrics().elidedText(label,Qt::ElideRight,int(labelWidth)));
                p.setPen(theme.muted);p.drawText(focusRect(cell),Qt::AlignCenter,focus_?"[-]":"[+]");
            }else{
                double lx=r.left();
                for(const auto& d:*data_){
                    const QString label=replayShortLabel(d.channel);
                    const int tw=p.fontMetrics().horizontalAdvance(label)+20;if(lx+tw>fitYRect(cell).left())break;
                    p.setPen(traceColor(d.channel,theme.dark));p.drawText(QRectF(lx,cell.outer.top(),tw,18),Qt::AlignVCenter,label);lx+=tw;
                }
            }
            const int track=yTrack(cell);
            if(validYTrack(track)){
                p.setPen(manualY_[std::size_t(track)]?theme.blue():theme.muted);
                p.drawText(fitYRect(cell),Qt::AlignCenter,"Fit Y");
            }
            drawTracks(p,cell,theme.dark);
            if(inspectionCoverage_&&!heldInspection_){
                const auto shade=[&](double a,double b){
                    if(b<=a)return;
                    const QRectF missing(x(a),r.top(),x(b)-x(a),r.height());
                    QColor tint=theme.muted;tint.setAlpha(32);p.fillRect(missing,tint);
                    p.setPen(theme.muted);
                    if(missing.width()>95)p.drawText(missing,Qt::AlignCenter,"Not loaded");
                };
                shade(a_,std::min(b_,inspectionCoverage_->start));
                shade(std::max(a_,inspectionCoverage_->end),b_);
            }
            if(heldInspection_){
                const QString note="Previous interval";
                const int w=p.fontMetrics().horizontalAdvance(note)+12;
                QRectF badge(r.right()-w-3,r.top()+3,w,18);
                p.fillRect(badge,theme.panel);p.setPen(theme.muted);p.drawText(badge,Qt::AlignCenter,note);
            }
            auto line=[&](double t,QColor c){if(t<a_||t>b_)return;p.setPen(QPen(c,1,Qt::DashLine));p.drawLine(QPointF(x(t),r.top()),QPointF(x(t),r.bottom()));};
            if(cursorA_)line(*cursorA_,theme.blue());if(cursorB_)line(*cursorB_,theme.orange());if(playing_)line(head_,theme.red());
            if(dragging_&&draggingY_&&track==dragYTrack_&&std::abs(dragNow_.y()-press_.y())>2){
                const double top=std::clamp(std::min(press_.y(),dragNow_.y()),r.top(),r.bottom());
                const double bottom=std::clamp(std::max(press_.y(),dragNow_.y()),r.top(),r.bottom());
                QColor fill=theme.blue();fill.setAlpha(42);p.save();p.setClipRect(r);
                p.setBrush(fill);p.setPen(QPen(theme.blue(),1.5,Qt::DashLine));
                p.drawRect(QRectF(r.left(),top,r.width(),bottom-top));p.restore();
            }
            if(dragging_&&!draggingY_&&!playing_&&!heldInspection_&&std::abs(dragNow_.x()-press_.x())>2){
                const auto selection=replayZoomSelection(pressedPlot_,r,press_.x(),dragNow_.x());
                if(selection.width()>0){
                    QColor fill=theme.blue();fill.setAlpha(42);
                    p.save();p.setClipRect(r);p.setBrush(fill);p.setPen(QPen(theme.blue(),1.5,Qt::DashLine));
                    p.drawRect(selection.adjusted(0,.75,0,-.75));p.restore();
                }
            }
            if(!cell.bottom){p.setPen(theme.border);p.drawLine(cell.outer.bottomLeft(),cell.outer.bottomRight());}
            // Common time axis for each column, aligned at the bottom of the canvas.
            if(cell.bottom){
                p.setPen(theme.muted);
                const double step=r.width()/xTicks;
                for(int j=0;j<=xTicks;++j){
                    const double xx=r.left()+step*j;
                    const double left=j==0?xx:xx-step/2;
                    const double right=j==xTicks?xx:xx+step/2;
                    const QRectF label(left,size.height()-27,std::max(1.,right-left),16);
                    const auto text=p.fontMetrics().elidedText(QString::number(a_+(b_-a_)*j/xTicks,'g',6),Qt::ElideRight,int(label.width()));
                    p.drawText(label,(j==0?Qt::AlignLeft:j==xTicks?Qt::AlignRight:Qt::AlignHCenter)|Qt::AlignVCenter,text);
                }
            }
        }
        p.setPen(theme.muted);p.drawText(QRectF(0,size.height()-11,size.width(),11),Qt::AlignCenter,hasEvents()?"Time (s) | ADC voltage (V) / AER event occupancy":"Time (s) | Voltage (V)");
    }
    // Export a compact vector figure, with no report header or footer.
    // The original interval, calibrated trace values and manual Y limits are unchanged.
    std::size_t writePdf(const QString& path,PlaybackRange range,std::vector<ReplayChannelPreview> previews,
                         const std::atomic<bool>* cancel=nullptr)const{
        if(previews.empty()||!std::isfinite(range.start)||!std::isfinite(range.end)||range.end<=range.start)
            throw std::invalid_argument("Select signals and a nonempty time range.");
        auto checkCancel=[&](){if(cancel&&cancel->load())throw std::runtime_error("PDF export cancelled");};
        checkCancel();
        auto renderer=pdfSnapshot(true,false);
        renderer.a_=range.start;renderer.b_=range.end;
        const auto rasterLayout=std::any_of(previews.begin(),previews.end(),[](const auto& d){return replayIsAer(d.channel);});
        if(rasterLayout){
            renderer.layout_=0;
            std::stable_partition(previews.begin(),previews.end(),[](const auto& d){return !replayIsAer(d.channel);});
        }
        if(renderer.layout_==1&&renderer.autoY_&&!renderer.manualY_[0]){
            renderer.data_=&previews;
            renderer.manualY_[0]=renderer.autoYAxis(Cell{QRectF(),QRectF(),-1,true});
            renderer.data_=nullptr;
        }
        QSaveFile out(path);out.setDirectWriteFallback(false);
        if(!out.open(QIODevice::WriteOnly))throw std::runtime_error("Cannot open PDF destination");
        std::size_t pages=0;
        {
            QPdfWriter pdf(&out);
            pdf.setTitle("Signal Replay");pdf.setCreator("SpikeUlike");
            pdf.setResolution(96);
            QPainter p;
            for(std::size_t first=0;first<previews.size();){
                checkCancel();
                std::size_t end=first,adc=0,events=0;
                for(;end<previews.size();++end){
                    const bool event=replayIsAer(previews[end].channel);
                    const auto nextAdc=adc+(event?0:1),nextEvents=events+(event?1:0);
                    if(nextAdc>std::size_t(renderer.layout_==2?6:4)||nextEvents>12||
                        (rasterLayout&&nextAdc*pdfAnalogHeight+nextEvents*pdfEventHeight>4*pdfAnalogHeight))break;
                    adc=nextAdc;events=nextEvents;
                }
                const double heightMm=renderer.pdfHeight(adc,events)*25.4/96.+8.;
                // Set each page's physical dimensions before beginning it, so
                // the last page and event-only figures do not acquire blank space.
                if(!pdf.setPageSize(QPageSize(QSizeF(180.,heightMm),QPageSize::Millimeter,QString(),QPageSize::ExactMatch))||
                   !pdf.setPageMargins(QMarginsF(4,4,4,4),QPageLayout::Millimeter))
                    throw std::runtime_error("Cannot set PDF figure dimensions");
                if(pages==0){
                    if(!p.begin(&pdf))throw std::runtime_error("Cannot initialize PDF painter");
                    p.setRenderHint(QPainter::Antialiasing,true);
                    QFont font=p.font();font.setStyleHint(QFont::SansSerif);font.setPixelSize(12);p.setFont(font);
                }else if(!pdf.newPage())throw std::runtime_error("Cannot create PDF page");
                std::vector<ReplayChannelPreview> page;
                for(auto j=first;j<end;++j)page.push_back(std::move(previews[j]));
                renderer.data_=&page;
                renderer.drawPdfPlots(p,QSizeF(pdf.width(),pdf.height()),rasterLayout);
                renderer.data_=nullptr;first=end;++pages;
            }
            if(!p.end())throw std::runtime_error("Cannot finish PDF");
        }
        checkCancel();
        if(out.error()!=QFileDevice::NoError||!out.commit())throw std::runtime_error("PDF write failed");
        return pages;
    }
};
} // namespace xu5gui
