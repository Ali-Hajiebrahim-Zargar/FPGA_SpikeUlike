#pragma once
#include "gui_common.hpp"

namespace xu5gui {
// Write CSV directly to an atomic QSaveFile, in bounded chunks.
class ReplayCsvBuffer : public std::streambuf {
    QSaveFile& file_;
    std::array<char,65536> bytes_{};
    bool flush(){
        const auto n=pptr()-pbase();
        if(n&&file_.write(pbase(),n)!=n)return false;
        setp(bytes_.data(),bytes_.data()+bytes_.size());return true;
    }
protected:
    int_type overflow(int_type ch)override{
        if(!flush())return traits_type::eof();
        if(!traits_type::eq_int_type(ch,traits_type::eof())){*pptr()=traits_type::to_char_type(ch);pbump(1);}
        return traits_type::not_eof(ch);
    }
    int sync()override{return flush()?0:-1;}
public:
    explicit ReplayCsvBuffer(QSaveFile& f):file_(f){setp(bytes_.data(),bytes_.data()+bytes_.size());}
};

inline QString replayTrackLabel(int id){
    if(replayIsAer(id)){
        const auto address=replayAddress(id);const auto s=aerSignal(address);
        if(s.taxel)return QString("T%1 / %2 | AER %3").arg(s.taxel).arg(signalString(AerCircuitNames[static_cast<std::size_t>(s.circuit)])).arg(address);
        return QString("AER %1").arg(address);
    }
    const int adc=replayAdc(id),ch=replayChannel(id);
    return adcSignalName(adc,ch)+QString(" | ADC%1 CH%2").arg(adc).arg(ch);
}
inline QString replayShortLabel(int id){
    if(replayIsAer(id))return QString("AER %1").arg(replayAddress(id));
    return QString("ADC%1 CH%2").arg(replayAdc(id)).arg(replayChannel(id));
}
// Shared horizontal viewport for every selected signal. The page owns the
// bounded data; rendering never performs file IO.
class ReplayCanvas : public QWidget {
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
    std::function<void(double,double)> zoom_;
    std::function<void()> changed_,fit_;
    static constexpr int minimumRow=100;
    struct Cell {QRectF outer,plot;int index;bool bottom;bool events=false;};
    bool hasEvents()const{return data_&&std::any_of(data_->begin(),data_->end(),[](const auto& d){return replayIsAer(d.channel);});}
    bool overlay()const{return layout_==1&&!focus_&&!hasEvents();}
    int columns()const{return layout_==2&&!focus_&&!hasEvents()&&data_&&data_->size()>1?2:1;}
    std::vector<int> indices()const{
        std::vector<int> out;if(!data_)return out;
        for(int i=0;i<int(data_->size());++i)if(!focus_||(*data_)[std::size_t(i)].channel==focus_)out.push_back(i);
        return out;
    }
    std::vector<Cell> cells()const{
        const auto ids=indices();if(ids.empty())return {};
        const int cols=columns(),rows=overlay()?1:(int(ids.size())+cols-1)/cols;
        const double w=std::max(1.,(width()-8.0)/cols),h=std::max(1.,height()-28.0);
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
    void fitY(const Cell& c){
        const int id=yTrack(c);if(validYTrack(id)){manualY_[std::size_t(id)].reset();update();}
    }
    bool zoomYAt(const Cell& c,double y,double factor){
        const int id=yTrack(c);
        if(!validYTrack(id)||!std::isfinite(factor)||factor<=0||factor==1.||c.plot.height()<10)return false;
        manualY_[std::size_t(id)]=plotzoom::scale(yDomain(c),displayYAxis(c),factor,
            (c.plot.bottom()-y)/c.plot.height(),minimumYSpan(c));
        update();return true;
    }
    int separatorAt(const QPointF& pt,const std::vector<Cell>& c)const{
        if(columns()!=1||overlay()||focus_)return -1;
        for(int i=0;i+1<int(c.size());++i)if(std::abs(pt.y()-c[std::size_t(i)].outer.bottom())<=5&&pt.x()>=c[std::size_t(i)].plot.left())return i;
        return -1;
    }
    void updateMinimum(){
        const int n=int(indices().size()),cols=columns(),rows=overlay()?1:(n+cols-1)/cols;
        int needed=std::max(160,rows*minimumRow+28);
        if(cols==1&&!overlay()&&!focus_&&n){
            double total=0,small=1e100;for(int i:indices()){double w=rowWeights_[(*data_)[std::size_t(i)].channel-1];total+=w;small=std::min(small,w);}
            needed=std::max(needed,int(std::ceil(minimumRow*total/small))+28);
        }
        if(minimumHeight()!=needed)setMinimumHeight(needed);
    }
    QColor traceColor(int ch,bool dark)const{
        static const std::array<const char*,12> light{{"#1468ba","#087d70","#8a43bc","#a0600b","#ad3b78","#477b21","#087b91","#5454b9","#b45d24","#087c84","#886618","#a13b88"}};
        static const std::array<const char*,12> night{{"#60a5fa","#45dfc9","#ce92ff","#ffc06a","#f18dbb","#8ce4ae","#43cbdc","#a9a9ff","#f2ab68","#67e8f9","#e6c46a","#f0a2dd"}};
        return QColor((dark?night:light)[std::size_t((ch-1)%12)]);
    }
public:
    explicit ReplayCanvas(QWidget* parent=nullptr):QWidget(parent){
        rowWeights_.fill(1);setMinimumSize(250,160);setMouseTracking(true);

    }
    void callbacks(std::function<void(double,double)> zoom,std::function<void()> fit,std::function<void()> changed){
        zoom_=std::move(zoom);fit_=std::move(fit);changed_=std::move(changed);
    }
    void setData(const std::vector<ReplayChannelPreview>* d,double a,double b,const std::array<double,4>& scales,
                 int layout,bool autoY,bool playing,double head,double segmentStart){
        if(!d||layout_!=layout||playing_!=playing||(!draggingY_&&(a_!=a||b_!=std::max(b,a+1e-12)))){dragging_=draggingY_=false;resizeRow_=-1;}
        data_=d;a_=a;b_=std::max(b,a+1e-12);scales_=scales;
        if(layout_!=layout){layout_=layout;focus_=0;}
        if(focus_&&indices().empty())focus_=0;
        autoY_=autoY;playing_=playing;head_=head;segmentStart_=segmentStart;updateMinimum();update();
    }
    void resetFocus(){dragging_=false;resizeRow_=-1;focus_=0;rowWeights_.fill(1);updateMinimum();update();}
    void setInspectionCoverage(std::optional<PlaybackRange> coverage,bool held){inspectionCoverage_=coverage;heldInspection_=held;update();}
    void fitAllY(){manualY_.fill(std::nullopt);dragging_=draggingY_=false;update();}
    void clearCursors(){cursorA_.reset();cursorB_.reset();update();if(changed_)changed_();}
    auto cursorA()const{return cursorA_;}auto cursorB()const{return cursorB_;}
protected:
    void paintEvent(QPaintEvent*)override{
        const guitheme::Theme theme(palette().color(QPalette::Window).lightness()<128);
        QPainter p(this);p.fillRect(rect(),theme.panel);
        const auto layout=cells();
        if(layout.empty()){p.setPen(theme.muted);p.drawText(rect(),Qt::AlignCenter,"Open a recording and select signals");return;}
        for(const auto& cell:layout){
            const auto r=cell.plot;if(r.width()<10||r.height()<10)continue;
            auto x=[&](double t){return r.left()+(t-a_)/(b_-a_)*r.width();};
            auto visible=[&](int i){return cell.index<0||cell.index==i;};
            const bool eventRow=cell.index>=0&&replayIsAer((*data_)[std::size_t(cell.index)].channel);
            const auto axis=displayYAxis(cell);
            const double lo=axis.start,hi=axis.start+axis.span;
            auto y=[&](double code,int id){return r.bottom()-(code*voltageFactor(id)-lo)/(hi-lo)*r.height();};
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
            for(int i=0;i<int(data_->size());++i){
                const auto& d=(*data_)[std::size_t(i)];if(!visible(i))continue;
                p.save();p.setClipRect(r);
                if(inspectionCoverage_&&!heldInspection_){
                    const double left=std::max(a_,inspectionCoverage_->start),right=std::min(b_,inspectionCoverage_->end);
                    p.setClipRect(QRectF(x(left),r.top(),std::max(0.,x(right)-x(left)),r.height()),Qt::IntersectClip);
                }
                p.setPen(QPen(traceColor(d.channel,theme.dark),1.2));
                if(replayIsAer(d.channel)){
                    const auto color=traceColor(d.channel,theme.dark);
                    const double low=playing_?std::max(a_,segmentStart_):a_;
                    for(const auto& bin:d.eventBins){
                        if(bin.last<low||bin.first>b_)continue;
                        // Individual event when count=1; occupied extent otherwise.
                        // Never draw cached future timestamps past the playhead.
                        const double left=std::max(low,bin.first),right=std::min(b_,bin.last);
                        if(right<left)continue;
                        const double mid=r.center().y(),half=std::min(16.,r.height()*.32);
                        p.setPen(QPen(color,1.3));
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
                    const QRectF label(left,height()-27,std::max(1.,right-left),16);
                    const auto text=p.fontMetrics().elidedText(QString::number(a_+(b_-a_)*j/xTicks,'g',6),Qt::ElideRight,int(label.width()));
                    p.drawText(label,(j==0?Qt::AlignLeft:j==xTicks?Qt::AlignRight:Qt::AlignHCenter)|Qt::AlignVCenter,text);
                }
            }
        }
        p.setPen(theme.muted);p.drawText(QRectF(0,height()-11,width(),11),Qt::AlignCenter,hasEvents()?"Time (s) | ADC voltage (V) / AER event occupancy":"Time (s) | Voltage (V)");
    }
    void mousePressEvent(QMouseEvent* e)override{
        if(e->button()!=Qt::LeftButton)return;
        const auto c=cells();const auto pt=e->position();
        for(const auto& cell:c)if(cell.index>=0&&focusRect(cell).contains(pt)){
            focus_=focus_?0:(*data_)[std::size_t(cell.index)].channel;updateMinimum();update();return;
        }
        for(const auto& cell:c)if(validYTrack(yTrack(cell))&&fitYRect(cell).contains(pt)){fitY(cell);e->accept();return;}
        resizeRow_=separatorAt(pt,c);
        if(resizeRow_>=0){
            resizeY_=pt.y();const auto& first=c[std::size_t(resizeRow_)];const auto& second=c[std::size_t(resizeRow_+1)];
            resizeFirst_=first.outer.height();resizeSecond_=second.outer.height();
            resizeTotal_=rowWeights_[(*data_)[std::size_t(first.index)].channel-1]+rowWeights_[(*data_)[std::size_t(second.index)].channel-1];
            setCursor(Qt::SizeVerCursor);return;
        }
        for(const auto& cell:c){
            const int track=yTrack(cell);
            const bool vertical=validYTrack(track)&&(yAxisRect(cell).contains(pt)||
                ((e->modifiers()&Qt::AltModifier)&&cell.plot.contains(pt)));
            if(vertical||cell.plot.contains(pt)){
                press_=dragNow_=pt;pressedPlot_=cell.plot;dragging_=true;draggingY_=vertical;
                if(vertical){dragYTrack_=track;dragYSource_=displayYAxis(cell);}
                setCursor(vertical?Qt::SizeVerCursor:Qt::CrossCursor);update();e->accept();return;
            }
        }
    }
    void mouseMoveEvent(QMouseEvent* e)override{
        const auto c=cells();
        if(resizeRow_>=0&&resizeRow_+1<int(c.size())){
            const double sum=resizeFirst_+resizeSecond_;
            const double first=std::clamp(resizeFirst_+e->position().y()-resizeY_,std::min(100.,sum/2),sum-std::min(100.,sum/2));
            rowWeights_[(*data_)[std::size_t(c[std::size_t(resizeRow_)].index)].channel-1]=resizeTotal_*first/sum;
            rowWeights_[(*data_)[std::size_t(c[std::size_t(resizeRow_+1)].index)].channel-1]=resizeTotal_*(sum-first)/sum;
            update();return;
        }
        if(dragging_){dragNow_=e->position();update();e->accept();return;}
        const bool onY=std::any_of(c.begin(),c.end(),[&](const Cell& cell){return validYTrack(yTrack(cell))&&yAxisRect(cell).contains(e->position());});
        setCursor(onY||separatorAt(e->position(),c)>=0?Qt::SizeVerCursor:Qt::ArrowCursor);
    }
    void mouseReleaseEvent(QMouseEvent* e)override{
        if(e->button()!=Qt::LeftButton)return;
        if(resizeRow_>=0){resizeRow_=-1;updateMinimum();unsetCursor();return;}
        if(!dragging_)return;dragging_=false;dragNow_=e->position();unsetCursor();update();
        if(draggingY_){
            draggingY_=false;
            if(std::abs(dragNow_.y()-press_.y())>8)for(const auto& cell:cells())if(yTrack(cell)==dragYTrack_){
                const auto axis=plotzoom::verticalSelection(dragYSource_,pressedPlot_.top(),pressedPlot_.bottom(),press_.y(),dragNow_.y());
                if(axis)manualY_[std::size_t(dragYTrack_)]=plotzoom::constrain(yDomain(cell),*axis,minimumYSpan(cell));
                break;
            }
            update();return;
        }
        if(std::abs(dragNow_.x()-press_.x())>8){if(!playing_&&!heldInspection_&&zoom_)zoom_(timeAt(std::min(press_.x(),dragNow_.x()),pressedPlot_),timeAt(std::max(press_.x(),dragNow_.x()),pressedPlot_));}
        else {if(e->modifiers()&Qt::ShiftModifier)cursorB_=timeAt(e->position().x(),pressedPlot_);else cursorA_=timeAt(e->position().x(),pressedPlot_);update();if(changed_)changed_();}
    }
    void mouseDoubleClickEvent(QMouseEvent* e)override{
        dragging_=draggingY_=false;unsetCursor();
        for(const auto& c:cells())if(validYTrack(yTrack(c))&&(yAxisRect(c).contains(e->position())||fitYRect(c).contains(e->position()))){fitY(c);return;}
        update();if(fit_)fit_();
    }
    bool event(QEvent* e)override{
        if(e->type()==QEvent::UngrabMouse||e->type()==QEvent::Hide){dragging_=draggingY_=false;resizeRow_=-1;unsetCursor();update();}
        return QWidget::event(e);
    }
    void wheelEvent(QWheelEvent* e)override{
        const double factor=plotzoom::wheelFactor(e->angleDelta().y(),e->pixelDelta().y());
        for(const auto& c:cells()){
            if(validYTrack(yTrack(c))&&(yAxisRect(c).contains(e->position())||
                ((e->modifiers()&Qt::AltModifier)&&c.plot.contains(e->position())))){
                if(zoomYAt(c,e->position().y(),factor))e->accept();else e->ignore();return;
            }
            if(c.plot.contains(e->position())){
                if(factor!=1.&&!playing_&&!heldInspection_){const double t=timeAt(e->position().x(),c.plot);if(zoom_)zoom_(t+(a_-t)*factor,t+(b_-t)*factor);}
                e->accept();return;
            }
        }
        e->ignore();
    }
};

class SignalReplayPage : public QWidget {
    std::shared_ptr<const SignalReplay> file_;
    std::vector<ReplayChannelPreview> data_;
    ReplayInspectionCache inspectionCache_;
    std::uint64_t displayedInspection_=0;
    std::vector<int> readingTracks_;
    std::size_t readingBins_=0;
    bool provisionalInspection_=false;
    std::optional<PlaybackRange> lastInspectionView_;
    std::atomic<bool> cancel_{false};
    std::future<std::shared_ptr<SignalReplay>> opening_;
    std::future<std::vector<ReplayChannelPreview>> reading_;
    std::future<std::uint64_t> exporting_;
    QTimer timer_,debounce_;
    QElapsedTimer clock_,readClock_,positionClock_;
    QTemporaryDir demoDir_;
    QString path_;
    bool playing_=false,demo_=false,dirty_=false;
    double position_=0,viewA_=0,viewB_=0;
    bool playbackCache_=false,readingPlayback_=false;
    double cacheWindow_=0,readingWindow_=0;
    PlaybackRange cacheRange_{0,0},readingRange_{0,0},nextRange_{0,0};
    PlaybackBufferPlan bufferPlan_{};
    std::vector<ReplayChannelPreview> nextData_;
    bool readingPrefetch_=false,nextReady_=false;
    double readSeconds_=.1;
    QComboBox *basis_{},*speed_{},*exportScope_{},*mode_{},*layoutMode_{};
    QDoubleSpinBox *start_{},*end_{},*scale_{},*window_{};
    QCheckBox *loop_{},*autoY_{};
    ReplayTimeline* timeline_{};
    QPushButton *open_{},*demoButton_{},*cancelButton_{},*load_{},*full_{},*export_{},*play_{},*stop_{},*fit_{};
    QLabel *fileLabel_{},*status_{},*positionLabel_{},*cursorLabel_{};
    QSplitter* workspace_{};
    QWidget *signalPanel_{},*analysisPanel_{};
    QPushButton *signalsToggle_{},*analysisToggle_{},*fullscreen_{};
    QComboBox* workspaceMode_{};
    QLabel* segmentLabel_{};
    QComboBox* statsChannel_{};
    QSettings preferences_{"SpikeUlike","SignalReplay"};
    bool fullScreenActive_=false,wasMaximized_=false,wasFullScreen_=false,appHeaderWasVisible_=false;
    int signalWidth_=225,analysisWidth_=270;
    bool updatingWorkspace_=false;
    void saveWorkspace(){
        if(!workspace_||updatingWorkspace_)return;
        const auto sizes=workspace_->sizes();
        if(sizes.size()==3){if(!signalPanel_->isHidden()&&sizes[0]>0)signalWidth_=sizes[0];if(!analysisPanel_->isHidden()&&sizes[2]>0)analysisWidth_=sizes[2];}
        preferences_.setValue("signalWidth",signalWidth_);preferences_.setValue("analysisWidth",analysisWidth_);
        preferences_.setValue("signalsVisible",!signalPanel_->isHidden());preferences_.setValue("analysisVisible",!analysisPanel_->isHidden());
        preferences_.setValue("plotLayout",layoutMode_->currentIndex());
    }
    void applyWorkspace(bool showSignals,bool showAnalysis){
        updatingWorkspace_=true;
        signalPanel_->setVisible(showSignals);analysisPanel_->setVisible(showAnalysis);
        {const QSignalBlocker a(signalsToggle_),b(analysisToggle_);signalsToggle_->setChecked(showSignals);analysisToggle_->setChecked(showAnalysis);}
        const int index=showSignals&&!showAnalysis?0:!showSignals&&showAnalysis?1:!showSignals&&!showAnalysis?2:3;
        {const QSignalBlocker block(workspaceMode_);workspaceMode_->setCurrentIndex(index);}
        workspace_->setSizes({showSignals?signalWidth_:0,std::max(260,workspace_->width()-(showSignals?signalWidth_:0)-(showAnalysis?analysisWidth_:0)),showAnalysis?analysisWidth_:0});
        updatingWorkspace_=false;saveWorkspace();
        if(file_&&mode_->currentIndex()==0)request();
    }
    void toggleFullscreen(){
        auto* win=window();auto* header=win->findChild<QWidget*>("appHeader");
        if(!fullScreenActive_){
            wasMaximized_=win->isMaximized();wasFullScreen_=win->isFullScreen();appHeaderWasVisible_=header&&!header->isHidden();
            if(header)header->hide();win->showFullScreen();fullScreenActive_=true;fullscreen_->setText("Exit full screen");
        }else{
            if(header)header->setVisible(appHeaderWasVisible_);
            if(wasFullScreen_)win->showFullScreen();else if(wasMaximized_)win->showMaximized();else win->showNormal();
            fullScreenActive_=false;fullscreen_->setText("Full screen");
        }
    }
    void updateRecordingHeader(){
        if(!file_)return;
        const QString name=demo_?QString("Synthetic demo"):QFileInfo(path_).fileName();
        int count=0;for(int id=1;id<=ReplayTrackCount;++id)if(availableTrack(id))++count;
        const QString clock=file_->clock()==ReplayClock::Host?"Host receive":"FPGA telemetry";
        fileLabel_->setText(QString("%1 | %2 s | %3 tracks | %4 ADC / %5 AER | %6")
            .arg(name).arg(file_->duration(),0,'g',7).arg(count).arg(qulonglong(file_->adcCount())).arg(qulonglong(file_->eventCount())).arg(clock));
        const auto fallback=QString::fromStdString(file_->fallbackReason());
        const auto recordedError=recordingManifest(path_).value("fpga_time_error").toString();
        QString timingNote;
        if(!fallback.isEmpty())timingNote+="\nHost fallback: "+fallback;
        if(!recordedError.isEmpty())timingNote+="\nRecording FPGA time warning: "+recordedError;
        fileLabel_->setToolTip(fileLabel_->text()+QString("\n%1\n%2 | %3 late/backward timestamps\nHost receive time includes network/buffering latency; V3 timestamps mark payload completion; V4 ADC timestamps mark conversion start and HPU timestamps mark event capture.").arg(path_,clock).arg(qulonglong(file_->backward()))+timingNote);
    }
    QWidget* signals_{};QVBoxLayout* signalLayout_{};
    std::array<QPushButton*,ReplayTrackCount> signalButtons_{};
    std::bitset<ReplayTrackCount> declaredTracks_{};
    bool availableTrack(int id)const{return file_&&(file_->tracks()[id-1]||declaredTracks_.test(id-1));}
    std::array<double,4> replayScales_{{2.5,2.5,2.5,2.5}};
    bool metadataScale_=false;
    QLabel* calibrationLabel_{};
    QTableWidget* stats_{};
    ReplayCanvas* canvas_{};
    bool busy()const{return opening_.valid()||reading_.valid()||exporting_.valid();}
    bool foregroundBusy()const{return opening_.valid()||exporting_.valid()||(reading_.valid()&&!readingPrefetch_);}
    std::vector<int> selected()const{
        std::vector<int> s;for(int i=0;i<ReplayTrackCount;++i)if(signalButtons_[i]&&signalButtons_[i]->isChecked())s.push_back(i+1);return s;
    }
    std::pair<double,double> interval()const{
        const double a=std::clamp(start_->value(),0.,file_->duration());
        return {a,std::clamp(end_->value(),a,file_->duration())};
    }
    bool playbackReady(double position)const{
        if(!file_||!playbackCache_||data_.empty()||cacheWindow_!=window_->value())return false;
        const auto seg=interval();return playbackCovers(cacheRange_,playbackSamples({seg.first,seg.second},position,window_->value()));
    }
    void controls(){
        const bool b=busy(),has=bool(file_),ready=has&&!data_.empty()&&!dirty_&&!foregroundBusy();
        // File-changing operations stay stable during playback, even while
        // a background read starts or completes. Pause to open/export.
        open_->setEnabled(!b&&!playing_);demoButton_->setEnabled(!b&&!playing_);basis_->setEnabled(has&&!b&&!playing_);
        cancelButton_->setEnabled((foregroundBusy()||playing_||b)&&!cancel_.load());
        for(QWidget* w:std::array<QWidget*,8>{signals_,start_,end_,full_,load_,exportScope_,scale_,mode_})w->setEnabled(has&&!opening_.valid()&&!exporting_.valid());
        scale_->setEnabled(has&&!metadataScale_&&!opening_.valid()&&!exporting_.valid());
        export_->setEnabled(has&&!b&&!playing_);timeline_->setEnabled(has&&!opening_.valid()&&!exporting_.valid());
        timeline_->setSeekEnabled(has&&!opening_.valid()&&!exporting_.valid());
        play_->setEnabled((playing_||ready)&&!exporting_.valid()&&end_->value()>start_->value());stop_->setEnabled(has&&!opening_.valid()&&!exporting_.valid()&&!data_.empty());
        fit_->setEnabled(has&&!opening_.valid()&&!exporting_.valid());const QString playText=playing_?"Pause":"Play";if(play_->text()!=playText)play_->setText(playText);
        if(status_->toolTip()!=status_->text())status_->setToolTip(status_->text());
    }
    void updateStats(){
        const int previous=statsChannel_->currentData().toInt();
        bool same=statsChannel_->count()==int(data_.size());
        if(same)for(int i=0;i<statsChannel_->count();++i)if(statsChannel_->itemData(i).toInt()!=data_[std::size_t(i)].channel){same=false;break;}
        if(!same){const QSignalBlocker block(statsChannel_);statsChannel_->clear();
            if(file_)for(const auto& d:data_)statsChannel_->addItem(replayTrackLabel(d.channel),d.channel);
            const int i=statsChannel_->findData(previous);if(i>=0)statsChannel_->setCurrentIndex(i);}
        showChannelStats();
    }
    void showChannelStats(){
        if(provisionalInspection_){stats_->setRowCount(0);return;}
        auto fill=[this](const QStringList& names,const QStringList& values){
            if(stats_->rowCount()!=names.size())stats_->setRowCount(names.size());
            for(int i=0;i<names.size();++i)for(int col=0;col<2;++col){
                const auto& value=col?values[i]:names[i];auto* item=stats_->item(i,col);
                if(!item)stats_->setItem(i,col,new QTableWidgetItem(value));else if(item->text()!=value)item->setText(value);
            }
        };
        const int ch=statsChannel_->currentData().toInt();
        auto it=std::find_if(data_.begin(),data_.end(),[ch](const auto& d){return d.channel==ch;});if(it==data_.end()){stats_->setRowCount(0);return;}
        const auto& d=*it;
        if(replayIsAer(ch)){
            const double span=d.waveform.end-d.waveform.start;
            const QStringList names{"Events","Mean rate (Hz)","Occupied bins","Address"};
            const QStringList values{QString::number(qulonglong(d.waveform.count)),span>0?QString::number(d.waveform.count/span,'g',7):QString("--"),
                QString::number(d.eventBins.size()),QString::number(replayAddress(ch))};
            fill(names,values);return;
        }
        const bool has=d.waveform.count>0;const double f=replayScales_[replayAdc(ch)-1]/4096.;
        auto v=[&](double x){return has?QString::number(x*f,'g',6):QString("--");};
        const QStringList names{"Samples","Mean (V)","Min (V)","Max (V)","Std (V)","RMS (V)","Peak-to-peak (V)","Gaps*","Max dt (s)"};
        const QStringList values{QString::number(qulonglong(d.waveform.count)),v(d.meanCode),v(d.minCode),v(d.maxCode),v(d.sigmaCode()),v(d.rmsCode),v(d.maxCode-d.minCode),QString::number(d.gaps.size())+(d.gapLimit?"+":""),has?QString::number(d.maxStep,'g',5):"--"};
        fill(names,values);
    }
    void updateCursors(){
        const auto a=canvas_->cursorA(),b=canvas_->cursorB();
        QString text=QString("A: %1   B: %2").arg(a?QString::number(*a,'g',8)+" s":"--",b?QString::number(*b,'g',8)+" s":"--");
        if(a&&b){const double dt=std::abs(*a-*b);text+=QString("   |dt|: %1 s").arg(dt,0,'g',8);if(dt>0)text+=QString("   1/dt: %1 Hz").arg(1/dt,0,'g',7);}
        cursorLabel_->setText(text);
    }
    void render(){
        double a=viewA_,b=viewB_;
        if(mode_->currentIndex()==1&&file_){
            const auto visible=playbackWindow(position_,window_->value());a=visible.start;b=visible.end;
        }
        const double requestedA=a,requestedB=b;
        std::optional<PlaybackRange> coverage;
        bool held=false;
        if(file_&&mode_->currentIndex()==0&&!data_.empty()){
            coverage=PlaybackRange{data_.front().waveform.start,data_.front().waveform.end};
            if(provisionalInspection_&&!inspectionOverlap(*coverage,{a,b})&&!playbackCovers(*coverage,{a,b})){
                const auto prior=lastInspectionView_.value_or(*coverage);
                a=std::max(prior.start,coverage->start);b=std::min(prior.end,coverage->end);
                if(b<=a){a=coverage->start;b=coverage->end;}
                held=true;
            }else lastInspectionView_=PlaybackRange{a,b};
        }
        canvas_->setInspectionCoverage(coverage,held);
        canvas_->setData(data_.empty()?nullptr:&data_,a,b,replayScales_,layoutMode_->currentIndex(),autoY_->isChecked(),mode_->currentIndex()==1,position_,file_?interval().first:0.);
        const auto seg=file_?interval():std::make_pair(0.,0.);
        const auto label=file_?QString("%1 - %2 s").arg(seg.first,0,'g',7).arg(seg.second,0,'g',7):QString("Segment");
        if(segmentLabel_->text()!=label){segmentLabel_->setText(label);segmentLabel_->setToolTip(label);}
        timeline_->setPosition(position_);
        timeline_->setVisibleWindow(requestedA,requestedB,mode_->currentIndex()==1,window_->value());
        if(!playing_||!positionClock_.isValid()||positionClock_.elapsed()>=200){
            positionClock_.restart();
            const auto pos=QString("%1 / %2 s").arg(position_,0,'f',3).arg(file_?file_->duration():0,0,'g',9);
            if(positionLabel_->text()!=pos){positionLabel_->setText(pos);positionLabel_->setToolTip(pos);}
        }
    }
    void clearData(){playbackCache_=false;nextReady_=false;nextData_.clear();data_.clear();displayedInspection_=0;lastInspectionView_.reset();provisionalInspection_=false;updateStats();canvas_->resetFocus();render();}
    void buildSignals(){
        signalButtons_.fill(nullptr);
        while(auto* item=signalLayout_->takeAt(0)){delete item->widget();delete item;}
        if(!file_)return;
        const guitheme::Theme theme(palette().color(QPalette::Window).lightness()<128);
        bool first=true;
        for(auto group:SignalGroups){
            QFrame* card=nullptr;QVBoxLayout* box=nullptr;
            for(int id=1;id<=ReplayAdcTracks;++id){
                const int adc=replayAdc(id),ch=replayChannel(id);
                auto* sig=findAdcSignal(adc,ch);
                if(!sig||sig->circuit!=group||!availableTrack(id))continue;
                if(!card){
                    card=new QFrame;card->setObjectName("replayCircuit");
                    const auto color=circuitColor(group,theme.dark);card->setStyleSheet(accentPanelStyle("replayCircuit",theme,color));
                    box=new QVBoxLayout(card);box->setContentsMargins(8,6,8,6);box->setSpacing(3);
                    auto* label=visualLabel(signalString(group),"heading");label->setStyleSheet(QString("color:%1").arg(color.name()));box->addWidget(label);signalLayout_->addWidget(card);
                }
                auto* button=new QPushButton(QString("%1 | ADC%2 CH%3").arg(shortSignalName(*sig)).arg(adc).arg(ch));
                button->setCheckable(true);button->setChecked(demo_?(ch==1||ch==6||ch==11):first);first=false;
                button->setStyleSheet(signalButtonStyle(theme,circuitColor(group,theme.dark)));button->setToolTip(adcSignalDetail(*sig));
                if(!file_->tracks()[id-1]){button->setText(button->text()+" | 0 samples");button->setToolTip(button->toolTip()+"\nSelected for recording; no ADC samples present in file.");}
                signalButtons_[id-1]=button;box->addWidget(button);
                connect(button,&QPushButton::toggled,this,[this](bool){playing_=false;request();});
            }
        }
        bool hasAer=false;
        for(int address=0;address<AerAddressCount;++address)hasAer|=availableTrack(replayAerTrack(address));
        if(hasAer){
            auto* card=visualPanel();auto* box=new QVBoxLayout(card);box->setContentsMargins(8,6,8,6);
            box->addWidget(visualLabel("AER events","heading"));
            bool firstEvent=true;
            for(int address=0;address<AerAddressCount;++address){
                const int id=replayAerTrack(address);if(!availableTrack(id))continue;
                auto* button=new QPushButton(replayTrackLabel(id));button->setCheckable(true);button->setChecked(demo_?(address==aerAddress(1,AerCircuit::FAEbb)||address==aerAddress(1,AerCircuit::SA)):firstEvent);firstEvent=false;
                button->setStyleSheet(signalButtonStyle(theme,theme.blue()));
                const auto n=file_->tracks()[id-1];
                button->setToolTip(QString("%1 original events").arg(qulonglong(n)));
                if(!n){button->setText(button->text()+" | 0 events");button->setToolTip("Selected for recording; no AER events present in file.");}
                signalButtons_[id-1]=button;box->addWidget(button);
                connect(button,&QPushButton::toggled,this,[this](bool){playing_=false;request();});
            }
            signalLayout_->addWidget(card);
        }
        signalLayout_->addStretch();
    }
    // The binary index knows what arrived, not which silent sources were
    // selected. Read the adjacent manifest independently of calibration.
    static QJsonObject recordingManifest(const QString& path){
        QFile sidecar(path+".json");
        if(!sidecar.open(QIODevice::ReadOnly)||sidecar.size()>4*1024*1024)return {};
        const auto root=QJsonDocument::fromJson(sidecar.readAll()).object();
        const auto format=root.value("format").toString();
        const auto schema=root.value("schema_version").toInt();
        if(!((format=="XU5SIG1"&&schema==1)||(format=="XU5SIG2"&&schema==2)))return {};
        // Guard against accidentally pairing an unrelated sidecar. Moving
        // a matching pair to another directory is allowed.
        const auto recorded=root.value("recording_path").toString();
        if(recorded.isEmpty()||QFileInfo(recorded).fileName()!=QFileInfo(path).fileName())return {};
        if(root.value("status").toString()=="completed"){
            bool ok=false;const auto bytes=root.value("statistics").toObject().value("bytes_written").toString().toULongLong(&ok);
            if(!ok||bytes!=qulonglong(QFileInfo(path).size()))return {};
        }
        return root;
    }
    static std::bitset<ReplayTrackCount> manifestTracks(const QJsonObject& root){
        std::bitset<ReplayTrackCount> out;
        for(const auto& v:root.value("adc_signals").toArray()){
            const auto o=v.toObject();const int adc=o.value("adc").toInt(-1),ch=o.value("channel").toInt(-1);
            if(adc>=1&&adc<=4&&ch>=1&&ch<=12)out.set(replayAdcTrack(adc,ch)-1);
        }
        for(const auto& v:root.value("aer_addresses").toArray()){
            const int a=v.toObject().value("address").toInt(-1);
            if(a>=0&&a<AerAddressCount)out.set(replayAerTrack(a)-1);
        }
        return out;
    }
    void loadCalibration(){
        replayScales_.fill(scale_->value());metadataScale_=false;
        const auto root=recordingManifest(path_);
        declaredTracks_=manifestTracks(root);
        if(!root.isEmpty()){
            std::array<double,4> found{};
            bool consistent=true;
            for(const auto& v:root.value("adc_signals").toArray()){
                const auto o=v.toObject();const int adc=o.value("adc").toInt();
                const double scale=o.value("full_scale_v").toDouble();
                if(adc>=1&&adc<=4&&std::isfinite(scale)&&scale>0){
                    if(found[adc-1]>0&&found[adc-1]!=scale)consistent=false;
                    found[adc-1]=scale;
                }
            }
            bool complete=consistent;
            for(int id=1;id<=ReplayAdcTracks;++id)if(file_->tracks()[id-1]&&found[replayAdc(id)-1]<=0)complete=false;
            if(complete&&file_->adcCount()){
                for(std::size_t i=0;i<4;++i)if(found[i]>0)replayScales_[i]=found[i];
                metadataScale_=true;
            }
        }
        if(metadataScale_){
            QStringList parts;for(int adc=1;adc<=4;++adc)parts<<QString("ADC%1: %2 V").arg(adc).arg(replayScales_[adc-1]);
            calibrationLabel_->setText("Sidecar calibration (configured, not measured): "+parts.join(" | "));
        }else calibrationLabel_->setText("Manual full scale (assumed for all ADCs)");
    }
    void openPath(const QString& path,bool demo){
        if(busy()||path.isEmpty())return;
        debounce_.stop();dirty_=false;playing_=false;inspectionCache_.clear();file_.reset();declaredTracks_.reset();path_=path;demo_=demo;canvas_->fitAllY();clearData();buildSignals();canvas_->clearCursors();
        timeline_->setDuration(0);fileLabel_->setText(QFileInfo(path).fileName());fileLabel_->setToolTip(path);cancel_=false;
        const auto native=std::filesystem::u8path(path.toUtf8().constData());
        auto basis=basis_->currentIndex()==0?ReplayClock::Auto:basis_->currentIndex()==1?ReplayClock::Host:ReplayClock::Fpga;
        const auto manifest=recordingManifest(path);
        const auto clockError=manifest.value("fpga_time_error").toString();
        if(!clockError.isEmpty()){
            if(basis==ReplayClock::Fpga){
                status_->setText("FPGA time unavailable: "+clockError+". Select Auto or Host receive time.");controls();return;
            }
            basis=ReplayClock::Host;
        }
        // A completed session can contain no records at all (e.g. silent
        // AER-only acquisition). Only a matching finalized manifest can
        // supply a duration for that header-only file.
        double emptyDuration=0;
        if(QFileInfo(path).size()==8){
            const auto root=recordingManifest(path);
            bool startOk=false,endOk=false,countOk=false;
            const auto start=root.value("started_host_ns").toString().toULongLong(&startOk);
            const auto end=root.value("ended_host_ns").toString().toULongLong(&endOk);
            const auto written=root.value("statistics").toObject().value("writer_written").toString().toULongLong(&countOk);
            if(root.value("status").toString()=="completed"&&manifestTracks(root).any()&&startOk&&endOk&&end>start&&countOk&&!written)
                emptyDuration=double(end-start)*1e-9;
        }
        status_->setText("Indexing recording...");
        try{opening_=std::async(std::launch::async,[native,basis,emptyDuration,flag=&cancel_](){return std::make_shared<SignalReplay>(native,basis,flag,emptyDuration);});}
        catch(const std::exception& e){status_->setText(errorString(e));}
        controls();
    }
    void openFile(){openPath(QFileDialog::getOpenFileName(this,"Open signal or event recording",{},"Signal recordings (*.xu5sig);;All files (*)"),false);}
    void openDemo(){
        try{
            if(!demoDir_.isValid())throw std::runtime_error("Cannot create demo directory");
            const auto p=demoDir_.filePath("synthetic_adc1_aer.xu5sig");
            writeReplayDemo(std::filesystem::u8path(p.toUtf8().constData()));
            {const QSignalBlocker block(basis_);basis_->setCurrentIndex(0);}
            scale_->setValue(2.5);openPath(p,true);
        }catch(const std::exception& e){status_->setText(errorString(e));}
    }
    std::size_t inspectionBins()const{return std::size_t(std::clamp(canvas_->width()*2,400,4000));}
    bool exactInspectionRequired()const{return !analysisPanel_->isHidden();}
    bool matchingInspectionTracks(const std::vector<int>& tracks)const{
        if(data_.size()!=tracks.size()||data_.empty())return false;
        for(std::size_t i=0;i<tracks.size();++i)if(data_[i].channel!=tracks[i])return false;
        return true;
    }
    void displayInspection(const ReplayInspectionCache::Entry& entry,bool provisional){
        if(displayedInspection_!=entry.id){data_=entry.data;displayedInspection_=entry.id;}
        provisionalInspection_=provisional;
        updateStats();render();
    }
    bool restoreInspection(const std::vector<int>& tracks,std::size_t bins){
        const auto seg=interval();const PlaybackRange segment{seg.first,seg.second},view{viewA_,viewB_};
        inspectionCache_.protect(segment,tracks);
        if(const auto* hit=inspectionCache_.exact(view,tracks,bins)){
            dirty_=false;debounce_.stop();displayInspection(*hit,false);
            status_->setText("Cached view | Statistics: original samples in loaded view; gaps are heuristic.");
            return true;
        }
        const auto* coarse=inspectionCache_.covering(view,tracks);
        if(coarse){
            const auto range=coarse->range;
            const auto needed=inspectionEffectiveBins(bins,tracks.size());
            const bool adequate=inspectionResolution(range,coarse->bins,view,needed);
            displayInspection(*coarse,true);
            if(adequate&&!exactInspectionRequired()){
                const auto plan=inspectionBuffer(segment,view,bins,tracks.size());
                const bool extends=plan.range.start<range.start||plan.range.end>range.end;
                if(!inspectionNearEdge(range,view,segment)||!extends){
                    dirty_=false;debounce_.stop();
                    status_->setText("Cached navigation | Open Analysis for exact window statistics.");
                    return true;
                }
                status_->setText("Cached navigation | Extending surrounding buffer...");
            }else status_->setText("Cached preview | Refining selected interval...");
        }else{
            const auto* overlap=inspectionCache_.overlapping(view,tracks);
            if(overlap)displayInspection(*overlap,true);
            else if(matchingInspectionTracks(tracks)){
                provisionalInspection_=true;updateStats();render();
            }else{
                // Track selection changed: do not show deselected channels.
                displayedInspection_=0;data_.clear();
                provisionalInspection_=true;updateStats();render();
            }
            const bool partial=matchingInspectionTracks(tracks)&&
                inspectionOverlap({data_.front().waveform.start,data_.front().waveform.end},view);
            status_->setText(partial?"Partial cached view | Loading missing interval...":
                data_.empty()?"Loading selected interval...":"Previous interval displayed | Loading requested window...");
        }
        return false;
    }
    bool inspectionReadMatches(const std::vector<int>& tracks,std::size_t bins)const{
        if(!reading_.valid()||readingPlayback_||cancel_.load()||readingTracks_!=tracks)return false;
        const PlaybackRange view{viewA_,viewB_};
        if(exactInspectionRequired())return readingRange_.start==view.start&&readingRange_.end==view.end&&readingBins_>=inspectionEffectiveBins(bins,tracks.size());
        return inspectionResolution(readingRange_,readingBins_,view,inspectionEffectiveBins(bins,tracks.size()));
    }
    void request(){
        if(!file_)return;playbackCache_=false;nextReady_=false;nextData_.clear();dirty_=true;
        if(mode_->currentIndex()==0){
            const auto tracks=selected();const auto bins=inspectionBins();
            const bool ready=restoreInspection(tracks,bins);
            const bool compatible=inspectionReadMatches(tracks,bins);
            if(reading_.valid()&&!compatible)cancel_=true;
            if(ready){controls();return;}
            if(compatible){dirty_=false;debounce_.stop();controls();return;}
        }else{
            if(reading_.valid())cancel_=true;
            displayedInspection_=0;provisionalInspection_=false;
        }
        debounce_.start(100);controls();
    }
    void loadView(){
        if(!file_||busy()||!dirty_)return;
        const auto ch=selected();dirty_=false;
        if(ch.empty()){playing_=false;clearData();status_->setText("Select at least one recorded signal.");controls();return;}
        const auto seg=interval();
        readingPlayback_=mode_->currentIndex()==1;readingWindow_=window_->value();readingPrefetch_=false;
        const auto screenBins=inspectionBins();
        if(!readingPlayback_&&restoreInspection(ch,screenBins)){controls();return;}
        auto bins=screenBins;
        if(readingPlayback_){
            bufferPlan_=PlaybackBufferPlan::make(readingWindow_,speed_->currentData().toDouble(),screenBins,ch.size());
            readingRange_=bufferPlan_.chunk({seg.first,seg.second},position_,readSeconds_);
            status_->setText("Buffering playback samples...");
        }else{
            const PlaybackRange view{viewA_,viewB_};
            const auto plan=exactInspectionRequired()?InspectionBufferPlan{view,inspectionEffectiveBins(screenBins,ch.size())}:
                inspectionBuffer({seg.first,seg.second},view,screenBins,ch.size());
            readingRange_=plan.range;bins=plan.bins;
            // Keep the explicit cached/previous-view message during the read.
        }
        launchRead(ch,bins,readingPlayback_?bufferPlan_.width:0.);
        controls();
    }
    void launchRead(const std::vector<int>& tracks,std::size_t bins,double grid){
        const auto f=file_;const auto range=readingRange_;readingTracks_=tracks;readingBins_=bins;cancel_=false;readClock_.restart();
        try{reading_=std::async(std::launch::async,[f,tracks,range,bins,grid,flag=&cancel_](){
            return f->previewTracks(tracks,range.start,range.end,bins,flag,grid);
        });}
        catch(const std::exception& e){readingPrefetch_=false;playing_=false;status_->setText(errorString(e));}
    }
    void prefetch(){
        if(!playing_||dirty_||busy()||nextReady_||!playbackCache_)return;
        const auto seg=interval();const PlaybackRange segment{seg.first,seg.second};
        if(!bufferPlan_.shouldPrefetch(segment,cacheRange_,position_,readSeconds_))return;
        const auto range=bufferPlan_.next(segment,cacheRange_,position_,readSeconds_);
        if(range.end<=cacheRange_.end)return;
        readingPlayback_=true;readingPrefetch_=true;readingWindow_=window_->value();readingRange_=range;
        launchRead(selected(),std::size_t(std::clamp(canvas_->width()*2,400,4000)),bufferPlan_.width);
    }
    bool usePrefetched(double at){
        if(!nextReady_)return false;
        const auto seg=interval();
        if(!playbackCovers(nextRange_,playbackSamples({seg.first,seg.second},at,window_->value())))return false;
        data_=std::move(nextData_);displayedInspection_=0;provisionalInspection_=false;cacheRange_=nextRange_;nextReady_=false;
        updateStats();return true;
    }
    void fitSegment(){
        if(!file_)return;const auto seg=interval();viewA_=seg.first;viewB_=seg.second;position_=std::clamp(position_,viewA_,viewB_);request();render();
    }
    void zoom(double a,double b){
        if(!file_||mode_->currentIndex()!=0)return;
        const auto seg=interval();const double span=std::clamp(b-a,std::min(1e-9,seg.second-seg.first),seg.second-seg.first);
        viewA_=std::clamp(a,seg.first,seg.second-span);viewB_=std::min(seg.second,viewA_+span);request();render();
    }
    bool panInspection(int direction,bool wholeWindow){
        if(!file_||mode_->currentIndex()!=0||opening_.valid()||exporting_.valid())return false;
        const auto seg=interval();
        const plotzoom::Axis domain{seg.first,seg.second-seg.first};
        const plotzoom::Axis visible{viewA_,viewB_-viewA_};
        if(!plotzoom::valid(domain)||!plotzoom::valid(visible))return false;
        const auto next=plotzoom::pan(domain,visible,direction*(wholeWindow?1.:.1),1e-9);
        if(next.start!=visible.start||next.span!=visible.span){
            position_=next.start+next.span;
            zoom(next.start,next.start+next.span);
        }
        return true;
    }
    void boundary(bool startChanged){
        if(!file_)return;
        if(start_->value()>end_->value()){
            if(startChanged){const QSignalBlocker block(end_);end_->setValue(start_->value());}
            else {const QSignalBlocker block(start_);start_->setValue(end_->value());}
        }
        const auto seg=interval();timeline_->setSelection(seg.first,seg.second);playing_=false;fitSegment();
    }
    void exportCsv(){
        if(!file_||busy())return;
        try{
            const int scope=exportScope_->currentIndex();const auto seg=scope==2?std::make_pair(0.,file_->duration()):interval();
            const auto channels=selected();
            if(scope==0&&channels.empty())throw std::invalid_argument("Select at least one track.");
            const auto tracks=scope==0?channels:std::vector<int>{};
            const auto destination=QFileDialog::getSaveFileName(this,"Export original samples and events",{},"CSV (*.csv)");
            if(destination.isEmpty())return;
            const auto input=std::filesystem::u8path(path_.toUtf8().constData()),output=std::filesystem::u8path(destination.toUtf8().constData());
            if(std::filesystem::exists(output)&&std::filesystem::equivalent(input,output))throw std::invalid_argument("CSV destination must differ from recording");
            playing_=false;cancel_=false;const auto f=file_;const auto scales=replayScales_;
            status_->setText("Exporting original samples...");
            exporting_=std::async(std::launch::async,[f,tracks,seg,scales,destination,flag=&cancel_](){
                QSaveFile out(destination);if(!out.open(QIODevice::WriteOnly))throw std::runtime_error("Cannot open CSV destination");
                ReplayCsvBuffer buffer(out);std::ostream stream(&buffer);
                auto n=f->exportTracksCsv(stream,tracks,seg.first,seg.second,scales,flag);stream.flush();
                if(!stream||flag->load()||!out.commit())throw std::runtime_error("CSV export cancelled or write failed");return n;
            });
        }catch(const std::exception& e){status_->setText(errorString(e));}controls();
    }
    void tick(){
        using namespace std::chrono_literals;
        try{
            if(opening_.valid()&&opening_.wait_for(0ms)==std::future_status::ready){
                auto f=opening_.get();if(cancel_.load())throw std::runtime_error("Indexing cancelled");
                file_=std::move(f);loadCalibration();
                {const QSignalBlocker a(start_),b(end_);const double max=std::ceil(file_->duration()*1e9)*1e-9;
                    start_->setRange(0,max);end_->setRange(0,max);start_->setValue(0);end_->setValue(std::min(20.,max));}
                position_=0;timeline_->setDuration(file_->duration());const auto seg=interval();timeline_->setSelection(seg.first,seg.second);
                buildSignals();updateRecordingHeader();fitSegment();
            }
            if(reading_.valid()&&reading_.wait_for(0ms)==std::future_status::ready){
                const bool background=readingPrefetch_;readingPrefetch_=false;
                const bool discard=dirty_||cancel_.load();
                try{
                    auto d=reading_.get();
                    if(!discard){
                        if(readingPlayback_)readSeconds_=.75*readSeconds_+.25*std::max(.001,readClock_.elapsed()*.001);
                        if(background){nextData_=std::move(d);nextRange_=readingRange_;nextReady_=true;}
                        else{
                            displayedInspection_=0;provisionalInspection_=false;
                            if(!readingPlayback_){
                                const auto seg=interval();inspectionCache_.protect({seg.first,seg.second},readingTracks_);
                                displayedInspection_=inspectionCache_.store(readingRange_,readingTracks_,readingBins_,d);
                            }
                            data_=std::move(d);playbackCache_=readingPlayback_;cacheWindow_=readingWindow_;cacheRange_=readingRange_;
                            provisionalInspection_=!readingPlayback_&&(readingRange_.start!=viewA_||readingRange_.end!=viewB_);
                            updateStats();render();
                            status_->setText(readingPlayback_?"Playback ready; statistics cover the active buffer, including look-ahead.":
                                provisionalInspection_?"Cached navigation | Open Analysis for exact window statistics.":
                                "Statistics: original samples in loaded view; gaps are heuristic (>10x shortest positive interval).");
                            if(playing_)clock_.restart();
                        }
                    }
                }catch(const std::exception& e){
                    if(!discard){playing_=false;status_->setText(errorString(e));}
                }
            }
            if(exporting_.valid()&&exporting_.wait_for(0ms)==std::future_status::ready){
                auto n=exporting_.get();status_->setText(QString("CSV saved: %1 original records").arg(qulonglong(n)));
            }
        }catch(const std::exception& e){playing_=false;playbackCache_=false;status_->setText(errorString(e));}
        if(dirty_&&!busy()&&!debounce_.isActive())loadView();
        if(playing_&&file_){
            // A background read must not stop the playback clock.
            if(foregroundBusy()||dirty_)clock_.restart();
            else{
                const auto seg=interval();
                if(!playbackReady(position_))usePrefetched(position_);
                if(!playbackReady(position_)){
                    clock_.restart();
                    if(!busy()){request();debounce_.stop();loadView();}
                }else{
                    double next=position_+clock_.restart()*.001*speed_->currentData().toDouble();
                    bool ended=false,wrapped=false;
                    if(next>=seg.second){
                        if(loop_->isChecked()&&seg.second>seg.first){next=seg.first+std::fmod(next-seg.first,seg.second-seg.first);wrapped=true;}
                        else{next=seg.second;ended=true;}
                    }
                    if(wrapped&&!playbackReady(next)){
                        position_=next;request();debounce_.stop();loadView();
                    }else{
                        // Switch only when the replacement covers the whole
                        // next viewport. Do not expose partial or future data.
                        if(nextReady_&&!wrapped)usePrefetched(next);
                        if(!playbackReady(next)){
                            position_=std::min(next,cacheRange_.end);
                            if(status_->text()!="Buffer underrun; waiting for samples")status_->setText("Buffer underrun; waiting for samples");
                            if(!busy()){request();debounce_.stop();loadView();}
                        }else{
                            position_=next;if(ended)playing_=false;
                            if(status_->text()=="Buffer underrun; waiting for samples")status_->setText("Playback ready; statistics cover the active buffer, including look-ahead.");
                        }
                        render();prefetch();
                    }
                }
            }
        }
        controls();
    }
protected:
    bool eventFilter(QObject* watched,QEvent* event)override{
        // Scope arrows to the visible replay page. Leave editors, selectors
        // and tables in control of their own keyboard navigation.
        if(event->type()==QEvent::KeyPress&&isVisible()&&mode_&&mode_->currentIndex()==0){
            auto* target=qobject_cast<QWidget*>(watched);
            if(target&&(target==this||isAncestorOf(target))){
                bool editing=false;
                for(auto* w=target;w&&w!=this;w=w->parentWidget()){
                    if(qobject_cast<QLineEdit*>(w)||qobject_cast<QAbstractSpinBox*>(w)||
                       qobject_cast<QComboBox*>(w)||qobject_cast<QAbstractItemView*>(w)||
                       qobject_cast<QAbstractSlider*>(w)||qobject_cast<QPlainTextEdit*>(w)||qobject_cast<QMenu*>(w)){
                        editing=true;break;
                    }
                }
                auto* key=static_cast<QKeyEvent*>(event);
                const auto modifiers=key->modifiers()&~Qt::KeypadModifier;
                if(!editing&&(modifiers==Qt::NoModifier||modifiers==Qt::ShiftModifier)&&
                   (key->key()==Qt::Key_Left||key->key()==Qt::Key_Right)&&
                   panInspection(key->key()==Qt::Key_Left?-1:1,modifiers==Qt::ShiftModifier)){
                    key->accept();return true;
                }
            }
        }
        return QWidget::eventFilter(watched,event);
    }
public:
    explicit SignalReplayPage(double fullScale,QWidget* parent=nullptr):QWidget(parent){
        auto* layout=new QVBoxLayout(this);layout->setContentsMargins(8,6,8,6);layout->setSpacing(8);
        // Keep Mac style layout margins from protruding into neighboring controls.
        const int controlHeight=std::max(34,fontMetrics().height()+18);
        auto standardControl=[controlHeight](QWidget* w){
            w->setAttribute(Qt::WA_LayoutUsesWidgetRect);
            w->setMinimumHeight(controlHeight);
            w->setSizePolicy(QSizePolicy::Minimum,QSizePolicy::Fixed);
        };
        auto makeBar=[](){
            auto* frame=visualPanel();auto* row=new QHBoxLayout(frame);
            row->setContentsMargins(10,6,10,6);row->setSpacing(10);
            return std::make_pair(frame,row);
        };
        auto makeGroup=[](){
            auto* w=new QWidget;w->setAttribute(Qt::WA_LayoutUsesWidgetRect);
            auto* row=new QHBoxLayout(w);row->setContentsMargins(0,0,0,0);row->setSpacing(8);
            w->setSizePolicy(QSizePolicy::Minimum,QSizePolicy::Fixed);return std::make_pair(w,row);
        };
        auto sectionLabel=[](const QString& name){
            auto* l=visualLabel(name,"muted");l->setAttribute(Qt::WA_LayoutUsesWidgetRect);return l;
        };
        auto divider=[](){
            auto* line=new QFrame;line->setFrameShape(QFrame::VLine);line->setFrameShadow(QFrame::Plain);
            line->setFixedWidth(1);line->setMinimumHeight(24);return line;
        };
        auto compact=[standardControl](QPushButton* b){
            standardControl(b);
            b->setStyleSheet("QPushButton {padding:5px 12px;} "
                             "QPushButton:checked {background:#2469c8;color:white;border:1px solid #367ee0;}");
            return b;
        };
        auto compactCombo=[standardControl](QComboBox* c){
            standardControl(c);c->setSizeAdjustPolicy(QComboBox::AdjustToContents);
            c->setStyleSheet("QComboBox {padding:5px 30px 5px 10px;} "
                "QComboBox::drop-down {width:27px;}"); 
        };
        auto configureForm=[](QFormLayout* form){
            form->setContentsMargins(10,8,10,8);form->setHorizontalSpacing(12);form->setVerticalSpacing(8);
            form->setRowWrapPolicy(QFormLayout::WrapLongRows);form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        };
        auto popup=[](QPushButton* button,QWidget* panel){
            button->setStyleSheet(button->styleSheet()+"QPushButton {padding-right:30px;} "
                "QPushButton::menu-indicator {image:url(:/gui/arrows/down.xpm);subcontrol-origin:padding;subcontrol-position:right center;width:11px;height:7px;right:9px;}");
            auto* menu=new QMenu(button);auto* action=new QWidgetAction(menu);action->setDefaultWidget(panel);menu->addAction(action);button->setMenu(menu);return menu;
        };
        auto [headerFrame,title]=makeBar();
        title->addWidget(visualLabel("Signal Replay","heading"));
        title->addWidget(divider());
        fileLabel_=new ReplayElidedLabel("No recording loaded",500);fileLabel_->setMinimumWidth(0);
        title->addWidget(fileLabel_,1);
        open_=compact(visualButton(btn("Open",this,[this](){openFile();}),"primary"));
        demoButton_=compact(btn("Demo",this,[this](){openDemo();}));
        cancelButton_=compact(btn("Cancel",this,[this](){playing_=false;dirty_=false;debounce_.stop();cancel_=true;nextReady_=false;nextData_.clear();status_->setText("Load cancelled; available traces retained.");controls();}));
        auto* settingsButton=compact(new QPushButton("Settings"));
        title->addWidget(demoButton_);title->addWidget(open_);title->addWidget(cancelButton_);title->addWidget(settingsButton);layout->addWidget(headerFrame);
        auto* settings=new QWidget;settings->setMinimumWidth(310);auto* settingsForm=new QFormLayout(settings);configureForm(settingsForm);
        basis_=new QComboBox;basis_->addItems({"Auto (FPGA preferred)","Host receive time","FPGA telemetry"});
        scale_=dbl(fullScale,.001,200,4);scale_->setSuffix(" V");scale_->setToolTip("Manual full scale for recordings without complete calibration metadata.");
        replayScales_.fill(fullScale);calibrationLabel_=visualLabel("Manual full scale","muted");calibrationLabel_->setWordWrap(true);
        window_=dbl(std::clamp(preferences_.value("playbackWindowSeconds",5.).toDouble(),.001,10000.),.001,10000,3);
        window_->setSuffix(" s");window_->setSingleStep(.1);standardControl(window_);window_->setMinimumWidth(132);
        window_->setToolTip("Fixed playback window duration in recording seconds. Enter any value from 0.001 to 10000 s. In Inspect mode, resize the lower timeline window or zoom the plots.");
        basis_->setMinimumWidth(160);scale_->setMinimumWidth(145);
        settingsForm->addRow("Clock",basis_);settingsForm->addRow("ADC full scale",scale_);settingsForm->addRow(calibrationLabel_);
        settingsForm->addRow(btn("Synchronization metadata",this,[this](){
            const auto root=recordingManifest(path_);
            const auto sync=root.value("synchronization").toObject();
            if(sync.isEmpty()){
                QMessageBox::information(this,"Synchronization metadata","No matching Phase 2 synchronization metadata is available for this recording.");
                return;
            }
            QDialog dialog(this);dialog.setWindowTitle("Recording synchronization metadata");dialog.resize(720,580);
            auto* layout=new QVBoxLayout(&dialog);
            auto* note=visualLabel("Read-only sidecar data. FPGA ticks, host observations and requested settings are distinct.","muted");
            note->setWordWrap(true);layout->addWidget(note);
            auto* content=new QPlainTextEdit;content->setReadOnly(true);
            content->setPlainText(QString::fromUtf8(QJsonDocument(sync).toJson(QJsonDocument::Indented)));
            layout->addWidget(content,1);layout->addWidget(btn("Close",&dialog,[&dialog](){dialog.accept();}));
            dialog.exec();
        }));
        popup(settingsButton,settings);
        auto* toolbarFrame=visualPanel();auto* toolbar=new ReplayFlowLayout(14);toolbar->setContentsMargins(10,6,10,6);toolbarFrame->setLayout(toolbar);toolbarFrame->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
        signalsToggle_=compact(new QPushButton("Signals"));signalsToggle_->setCheckable(true);
        analysisToggle_=compact(new QPushButton("Analysis"));analysisToggle_->setCheckable(true);
        workspaceMode_=new QComboBox;workspaceMode_->addItems({"Standard","Analysis","Immersive","Both panels"});workspaceMode_->setToolTip("Workspace layout");
        mode_=new QComboBox;mode_->addItems({"Inspect","Playback"});
        layoutMode_=new QComboBox;layoutMode_->addItems({"Stacked","Overlay","Grid"});
        autoY_=new QCheckBox("Auto Y");fit_=compact(btn("Fit X",this,[this](){fitSegment();}));
        auto* fitAllY=compact(btn("Fit all Y",this,[this](){canvas_->fitAllY();}));
        fitAllY->setToolTip("Reset manual voltage ranges without changing the time window or reloading samples");
        fit_->setToolTip("Restore the selected interval from the inspection cache when available. Left/Right moves 10% of the visible window; Shift+Left/Right moves one window.");
        auto* resetPlots=compact(btn("Reset plots",this,[this](){canvas_->resetFocus();}));resetPlots->setToolTip("Restore all plot heights and exit individual signal focus");
        fullscreen_=compact(btn("Full screen",this,[this](){toggleFullscreen();}));
        compactCombo(workspaceMode_);compactCombo(mode_);compactCombo(layoutMode_);
        standardControl(autoY_);autoY_->setStyleSheet("QCheckBox {spacing:8px;padding:2px 6px;}");
        // Presets duplicate the two independent panel toggles; keep them accessible in Settings.
        settingsForm->addRow("Workspace",workspaceMode_);
        auto [panelGroup,panelRow]=makeGroup();
        panelRow->addWidget(sectionLabel("Panels"));panelRow->addWidget(signalsToggle_);panelRow->addWidget(analysisToggle_);
        auto [viewGroup,viewRow]=makeGroup();
        viewRow->addWidget(sectionLabel("View"));viewRow->addWidget(mode_);viewRow->addWidget(layoutMode_);viewRow->addWidget(autoY_);
        auto [plotGroup,plotRow]=makeGroup();
        plotRow->addWidget(sectionLabel("Plots"));plotRow->addWidget(fit_);plotRow->addWidget(fitAllY);plotRow->addWidget(resetPlots);
        auto [screenGroup,screenRow]=makeGroup();screenRow->addWidget(fullscreen_);
        toolbar->addWidget(panelGroup);toolbar->addWidget(viewGroup);toolbar->addWidget(plotGroup);toolbar->addWidget(screenGroup);
        layout->addWidget(toolbarFrame);
        workspace_=new QSplitter(Qt::Horizontal);workspace_->setChildrenCollapsible(false);workspace_->setHandleWidth(5);
        signalPanel_=visualPanel();auto* ll=new QVBoxLayout(signalPanel_);ll->setContentsMargins(9,8,9,8);ll->setSpacing(8);
        ll->addWidget(visualLabel("Signals","heading"));
        auto* selectRow=new QHBoxLayout;selectRow->setSpacing(8);
        auto selectAll=[this](bool value){for(auto* b:signalButtons_)if(b){const QSignalBlocker block(b);b->setChecked(value);}playing_=false;request();};
        selectRow->addWidget(compact(btn("Select all",this,[selectAll](){selectAll(true);})),1);selectRow->addWidget(compact(btn("Clear",this,[selectAll](){selectAll(false);})),1);ll->addLayout(selectRow);
        auto* scroll=new QScrollArea;scroll->setWidgetResizable(true);signals_=new QWidget;signalLayout_=new QVBoxLayout(signals_);signalLayout_->setContentsMargins(0,0,0,0);signalLayout_->setSpacing(4);scroll->setWidget(signals_);ll->addWidget(scroll);signalPanel_->setMinimumWidth(190);workspace_->addWidget(signalPanel_);
        auto* plotScroll=new QScrollArea;plotScroll->setWidgetResizable(true);canvas_=new ReplayCanvas;canvas_->setFocusPolicy(Qt::ClickFocus);plotScroll->setWidget(canvas_);workspace_->addWidget(plotScroll);
        analysisPanel_=visualPanel();auto* analysis=new QVBoxLayout(analysisPanel_);analysis->setContentsMargins(6,6,6,6);analysis->setSpacing(5);
        analysis->addWidget(visualLabel("Measurements","heading"));
        cursorLabel_=visualLabel("A: --   B: --","muted");cursorLabel_->setWordWrap(true);analysis->addWidget(cursorLabel_);
        analysis->addWidget(compact(btn("Clear cursors",this,[this](){canvas_->clearCursors();})));
        auto* statsTitle=visualLabel("Raw sample statistics","heading");statsTitle->setWordWrap(true);analysis->addWidget(statsTitle);
        statsChannel_=new QComboBox;statsChannel_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);statsChannel_->setMinimumContentsLength(12);analysis->addWidget(statsChannel_);
        stats_=new QTableWidget(0,2);stats_->setHorizontalHeaderLabels({"Metric","Value"});stats_->verticalHeader()->hide();
        stats_->setEditTriggers(QAbstractItemView::NoEditTriggers);stats_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);stats_->verticalHeader()->setDefaultSectionSize(24);analysis->addWidget(stats_,1);
        auto* note=visualLabel("Original sample/event statistics in loaded interval (buffer in Playback). ADC gaps heuristic. AER occupied bins summarize event timing; zoom to refine. AER selections use stacked layout.","muted");note->setWordWrap(true);analysis->addWidget(note);
        analysisPanel_->setMinimumWidth(190);workspace_->addWidget(analysisPanel_);workspace_->setStretchFactor(0,0);workspace_->setStretchFactor(1,1);workspace_->setStretchFactor(2,0);layout->addWidget(workspace_,1);
        connect(statsChannel_,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this](int){showChannelStats();});
        auto* segmentButton=compact(new QPushButton("Segment"));segmentLabel_=new ReplayElidedLabel("Segment",150);segmentLabel_->setMinimumWidth(95);
        auto* segmentPanel=new QWidget;segmentPanel->setMinimumWidth(280);auto* range=new QFormLayout(segmentPanel);configureForm(range);
        start_=dbl(0,0,0,9);end_=dbl(0,0,0,9);start_->setSuffix(" s");end_->setSuffix(" s");start_->setMinimumWidth(175);end_->setMinimumWidth(175);
        full_=compact(btn("Full recording",this,[this](){if(!file_)return;{const QSignalBlocker a(start_),b(end_);start_->setValue(0);end_->setValue(end_->maximum());}boundary(true);}));
        load_=compact(btn("Fit selection",this,[this](){fitSegment();}));range->addRow("Start",start_);range->addRow("End",end_);range->addRow(full_);range->addRow(load_);popup(segmentButton,segmentPanel);
        timeline_=new ReplayTimeline;timeline_->setCompact(true);timeline_->setFocusPolicy(Qt::ClickFocus);layout->addWidget(timeline_);
        auto [transportFrame,playback]=makeBar();
        play_=compact(visualButton(btn("Play",this,[this](){
            if(!file_||data_.empty())return;
            if(playing_)playing_=false;
            else {
                const auto seg=interval();
                if(position_>=seg.second)position_=seg.first;
                if(mode_->currentIndex()==0)mode_->setCurrentIndex(1);
                playing_=true;clock_.start();
                if(!playbackReady(position_))request();
            }
            render();controls();
        }),"primary"));
        stop_=compact(btn("Rewind",this,[this](){
            if(!file_)return;
            playing_=false;position_=interval().first;
            if(mode_->currentIndex()==0){const double span=viewB_-viewA_;zoom(position_,position_+span);}
            else if(!playbackReady(position_))request();
            render();controls();
        }));
        speed_=new QComboBox;for(double v:{.25,.5,1.,2.,5.,10.})speed_->addItem(QString("%1x").arg(v),v);speed_->setCurrentIndex(2);
        compactCombo(speed_);loop_=new QCheckBox("Loop");standardControl(loop_);loop_->setStyleSheet("QCheckBox {spacing:8px;padding:2px 6px;}");
        positionLabel_=new ReplayElidedLabel("--",165);positionLabel_->setMinimumWidth(0);
        auto* exportButton=compact(new QPushButton("Export"));
        auto* exportPanel=new QWidget;exportPanel->setMinimumWidth(280);auto* exportForm=new QVBoxLayout(exportPanel);exportForm->setContentsMargins(10,8,10,8);exportForm->setSpacing(8);
        exportScope_=new QComboBox;exportScope_->addItems({"Selected tracks / segment","All tracks / segment","All tracks / recording"});exportScope_->setCurrentIndex(1);
        export_=compact(btn("Save raw CSV",this,[this](){exportCsv();}));exportForm->addWidget(exportScope_);exportForm->addWidget(export_);auto* exportMenu=popup(exportButton,exportPanel);
        connect(export_,&QPushButton::clicked,exportMenu,&QMenu::hide);
        playback->addWidget(play_);playback->addWidget(stop_);playback->addWidget(speed_);playback->addWidget(loop_);
        playback->addWidget(divider());playback->addWidget(sectionLabel("Window"));playback->addWidget(window_);playback->addWidget(divider());playback->addWidget(segmentButton);
        segmentLabel_->setMinimumWidth(0);playback->addWidget(segmentLabel_,1);
        playback->addWidget(positionLabel_,1);playback->addWidget(divider());playback->addWidget(exportButton);
        layout->addWidget(transportFrame);
        status_=new ReplayElidedLabel("Open a recording or load the synthetic demo.",600);status_->setMinimumWidth(0);layout->addWidget(status_);
        connect(signalsToggle_,&QPushButton::toggled,this,[this](bool visible){applyWorkspace(visible,!analysisPanel_->isHidden());});
        connect(analysisToggle_,&QPushButton::toggled,this,[this](bool visible){applyWorkspace(!signalPanel_->isHidden(),visible);});
        connect(workspaceMode_,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this](int i){applyWorkspace(i==0||i==3,i==1||i==3);});
        connect(workspace_,&QSplitter::splitterMoved,this,[this](int,int){saveWorkspace();});
        auto* escape=new QShortcut(QKeySequence(Qt::Key_Escape),this);escape->setContext(Qt::WidgetWithChildrenShortcut);
        connect(escape,&QShortcut::activated,this,[this](){if(fullScreenActive_)toggleFullscreen();});
        signalWidth_=std::clamp(preferences_.value("signalWidth",225).toInt(),190,600);
        analysisWidth_=std::clamp(preferences_.value("analysisWidth",270).toInt(),190,650);
        layoutMode_->setCurrentIndex(std::clamp(preferences_.value("plotLayout",0).toInt(),0,2));
        applyWorkspace(preferences_.value("signalsVisible",true).toBool(),preferences_.value("analysisVisible",false).toBool());
        canvas_->callbacks([this](double a,double b){zoom(a,b);},[this](){fitSegment();},[this](){updateCursors();});
        connect(start_,QOverload<double>::of(&QDoubleSpinBox::valueChanged),this,[this](double){boundary(true);});
        connect(end_,QOverload<double>::of(&QDoubleSpinBox::valueChanged),this,[this](double){boundary(false);});
        connect(basis_,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this](int){if(file_&&!busy())openPath(path_,demo_);});
        connect(mode_,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this](int){playing_=false;fitSegment();});
        connect(layoutMode_,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this](int){render();saveWorkspace();if(file_&&mode_->currentIndex()==0)request();});
        connect(scale_,QOverload<double>::of(&QDoubleSpinBox::valueChanged),this,[this](double value){if(!metadataScale_)replayScales_.fill(value);if(file_)updateStats();render();});
        connect(window_,QOverload<double>::of(&QDoubleSpinBox::valueChanged),this,[this](double value){
            preferences_.setValue("playbackWindowSeconds",value);
            if(file_&&mode_->currentIndex()==1)request();
            render();
        });
        connect(autoY_,&QCheckBox::toggled,this,[this](bool){render();});
        connect(speed_,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this](int){if(playing_){clock_.restart();request();}});
        timeline_->onRangeChanged([this](double a,double b){if(!file_)return;playing_=false;{const QSignalBlocker x(start_),y(end_);start_->setValue(a);end_->setValue(b);}segmentLabel_->setText(QString("%1 - %2 s").arg(a,0,'g',7).arg(b,0,'g',7));status_->setText("Release to load segment.");});
        timeline_->onRangeFinished([this](){fitSegment();});
        timeline_->onWindowChanged([this](double a,double b){
            if(!file_)return;
            playing_=false;
            if(mode_->currentIndex()==0){
                // Navigator and plot zoom share the same inspection/cache path.
                position_=b;zoom(a,b);
            }else{
                const auto seg=interval();
                position_=std::clamp(b,seg.first,seg.second);
                if(!playbackReady(position_))request();
                render();controls();
            }
        });
        timeline_->onWindowFinished([this](){render();controls();});
        debounce_.setSingleShot(true);connect(&debounce_,&QTimer::timeout,this,[this](){loadView();});
        timer_.setInterval(33);timer_.setTimerType(Qt::PreciseTimer);connect(&timer_,&QTimer::timeout,this,[this](){tick();});timer_.start();controls();
        qApp->installEventFilter(this);
    }
    bool openRecording(const QString& path){if(busy()||path.isEmpty())return false;openPath(path,false);return true;}
    ~SignalReplayPage()override{qApp->removeEventFilter(this);saveWorkspace();timer_.stop();debounce_.stop();cancel_=true;if(opening_.valid())opening_.wait();if(reading_.valid())reading_.wait();if(exporting_.valid())exporting_.wait();}
};
} // namespace xu5gui
