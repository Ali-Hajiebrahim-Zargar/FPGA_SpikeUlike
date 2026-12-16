#pragma once
#include <QtWidgets/QWidget>
#include <QtGui/QMouseEvent>
#include <QtGui/QPainter>
#include <QtGui/QPalette>
#include <algorithm>
#include <functional>
#include <cmath>

namespace xu5 {
// Upper lane: segment within the recording. Lower lane: visible window within the segment.
class ReplayTimeline : public QWidget {
    enum class Drag {None,Start,End,Segment,WindowStart,WindowEnd,Window};
    Drag drag_=Drag::None;
    double duration_=0,start_=0,end_=0,viewStart_=0,viewEnd_=0,position_=0;
    bool playback_=false;
    double playbackDuration_=5;
    double pressTime_=0,pressStart_=0,pressEnd_=0;
    bool seekEnabled_=false,changed_=false,compact_=false;
    int seekY()const{return compact_?28:44;}
    int labelY()const{return compact_?37:56;}
    std::function<void(double,double)> rangeChanged_;
    std::function<void()> rangeFinished_;
    std::function<void(double,double)> windowChanged_;
    std::function<void()> windowFinished_;
    static constexpr int margin=14,handleRadius=8;
    QRectF rangeRect()const{return {double(margin),compact_?4.0:8.0,double(std::max(1,width()-2*margin)),compact_?13.0:22.0};}
    double x(double t)const{
        const auto r=rangeRect();
        return r.left()+(duration_>0?std::clamp(t/duration_,0.0,1.0)*r.width():0);
    }
    double time(double px)const{
        const auto r=rangeRect();
        return duration_*std::clamp((px-r.left())/r.width(),0.0,1.0);
    }
    double windowX(double t)const{
        const auto r=rangeRect();
        return r.left()+(end_>start_?std::clamp((t-start_)/(end_-start_),0.,1.)*r.width():0.);
    }
    double windowTime(double px)const{
        const auto r=rangeRect();
        return start_+(end_-start_)*std::clamp((px-r.left())/r.width(),0.,1.);
    }
    bool draggingWindow()const{return drag_==Drag::Window||drag_==Drag::WindowStart||drag_==Drag::WindowEnd;}
    QString seconds(double t)const{return QString::number(t,'g',8)+" s";}
    Drag hit(const QPointF& p)const{
        if(duration_<=0)return Drag::None;
        if(p.y()>=(compact_?20:34)&&p.y()<=(compact_?36:55)){
            if(!seekEnabled_||end_<=start_)return Drag::None;
            if(!playback_){
                const double a=windowX(viewStart_),b=windowX(viewEnd_);
                const double da=std::abs(p.x()-a),db=std::abs(p.x()-b);
                if(da<=handleRadius||db<=handleRadius)return da<db?Drag::WindowStart:Drag::WindowEnd;
            }
            return Drag::Window;
        }
        if(p.y()<(compact_?0:4)||p.y()>(compact_?19:33))return Drag::None;
        const double a=x(start_),b=x(end_),px=p.x();
        const double da=std::abs(px-a),db=std::abs(px-b);
        if(da<=handleRadius||db<=handleRadius){
            if(da==db)return px<(a+b)/2?Drag::Start:Drag::End;
            return da<db?Drag::Start:Drag::End;
        }
        if(px>a&&px<b)return Drag::Segment;
        return Drag::None;
    }
    void apply(const QPointF& p){
        if(draggingWindow()){
            const double delta=windowTime(p.x())-pressTime_;
            const double span=std::clamp(pressEnd_-pressStart_,0.,end_-start_);
            const double minimum=std::min(1e-9,end_-start_);
            double a=pressStart_,b=pressEnd_;
            if(playback_){
                b=std::clamp(pressEnd_+delta,start_,end_);a=b-playbackDuration_;
            }else if(drag_==Drag::WindowStart){
                a=std::clamp(pressStart_+delta,start_,std::max(start_,pressEnd_-minimum));
            }else if(drag_==Drag::WindowEnd){
                b=std::clamp(pressEnd_+delta,std::min(end_,pressStart_+minimum),end_);
            }else{
                a=std::clamp(pressStart_+delta,start_,std::max(start_,end_-span));b=a+span;
            }
            if(a==viewStart_&&b==viewEnd_)return;
            viewStart_=a;viewEnd_=b;changed_=true;update();
            if(windowChanged_)windowChanged_(a,b);
            return;
        }
        const double delta=time(p.x())-pressTime_;
        double a=pressStart_,b=pressEnd_;
        switch(drag_){
        case Drag::Start:a=std::clamp(pressStart_+delta,0.0,pressEnd_);break;
        case Drag::End:b=std::clamp(pressEnd_+delta,pressStart_,duration_);break;
        case Drag::Segment:{
            const double span=pressEnd_-pressStart_;
            a=std::clamp(pressStart_+delta,0.0,std::max(0.0,duration_-span));
            b=std::min(duration_,a+span);break;
        }
        default:return;
        }
        if(a==start_&&b==end_)return;
        setSelection(a,b);changed_=true;
        if(rangeChanged_)rangeChanged_(start_,end_);
    }
public:
    explicit ReplayTimeline(QWidget* parent=nullptr):QWidget(parent){
        setMinimumHeight(78);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
        setMouseTracking(true);
        setAccessibleName("Recording segment timeline");
        setToolTip("Upper lane: select the recording segment. Lower lane: drag the visible window, or its edges in Inspect mode. In Playback, drag to seek without changing the configured duration.");
    }
    void setCompact(bool compact){compact_=compact;setFixedHeight(compact?54:78);update();}
    void setDuration(double duration){
        duration_=std::max(0.0,duration);drag_=Drag::None;changed_=false;
        setSelection(0,duration_);setPosition(0);viewStart_=0;viewEnd_=duration_;
    }
    void setSelection(double start,double end){
        start_=std::clamp(start,0.0,duration_);end_=std::clamp(end,start_,duration_);
        position_=std::clamp(position_,start_,end_);update();
    }
    void setPosition(double t){position_=std::clamp(t,start_,end_);update();}
    void setVisibleWindow(double a,double b,bool playback,double duration){
        playback_=playback;playbackDuration_=std::max(1e-9,duration);
        if(draggingWindow())return;
        if(duration_<=0){viewStart_=viewEnd_=0;update();return;}
        viewEnd_=std::clamp(b,start_,end_);
        viewStart_=playback?viewEnd_-playbackDuration_:std::clamp(a,start_,viewEnd_);
        update();
    }
    double viewStart()const{return viewStart_;}
    double viewEnd()const{return viewEnd_;}
    void setSeekEnabled(bool enabled){seekEnabled_=enabled;update();}
    double start()const{return start_;}
    double end()const{return end_;}
    double position()const{return position_;}
    bool draggingSelection()const{return drag_==Drag::Start||drag_==Drag::End||drag_==Drag::Segment;}
    void onRangeChanged(std::function<void(double,double)> f){rangeChanged_=std::move(f);}
    void onRangeFinished(std::function<void()> f){rangeFinished_=std::move(f);}
    void onWindowChanged(std::function<void(double,double)> f){windowChanged_=std::move(f);}
    void onWindowFinished(std::function<void()> f){windowFinished_=std::move(f);}
protected:
    void paintEvent(QPaintEvent*)override{
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing,true);
        const auto r=rangeRect();const auto pal=palette();
        QColor base=pal.color(QPalette::Mid),accent=pal.color(QPalette::Highlight);
        QColor ink=pal.color(QPalette::WindowText);
        if(!isEnabled()){base.setAlpha(100);accent.setAlpha(100);ink.setAlpha(120);}
        p.setPen(Qt::NoPen);p.setBrush(base);p.drawRoundedRect(r,4,4);
        const double a=x(start_),b=x(end_);
        QColor selected=accent;selected.setAlpha(isEnabled()?170:80);
        p.setBrush(selected);p.drawRect(QRectF(a,r.top(),std::max(1.0,b-a),r.height()));
        p.setBrush(accent);
        for(double px:{a,b})p.drawRoundedRect(QRectF(px-5,r.top()-3,10,r.height()+6),3,3);
        const auto durationLabel=QString("Segment: ")+seconds(end_-start_);
        if(b-a>p.fontMetrics().horizontalAdvance(durationLabel)+18){
            p.setPen(pal.color(QPalette::HighlightedText));
            p.drawText(QRectF(a+8,r.top(),b-a-16,r.height()),Qt::AlignCenter,durationLabel);
        }
        // The entire lower track represents only the selected segment.
        const QRectF lane(r.left(),seekY()-6,r.width(),12);
        p.setPen(Qt::NoPen);p.setBrush(base);p.drawRoundedRect(lane,3,3);
        const double va=windowX(viewStart_),vb=windowX(viewEnd_);
        p.setBrush(selected);p.drawRoundedRect(QRectF(va,lane.top(),std::max(1.,vb-va),lane.height()),3,3);
        p.setBrush(accent);
        if(!playback_)for(double px:{va,vb})p.drawRoundedRect(QRectF(px-3,lane.top()-2,6,lane.height()+4),2,2);
        else p.drawRect(QRectF(vb-1,lane.top()-3,2,lane.height()+6));
        p.setPen(ink);
        const auto leftLabel=seconds(start_),rightLabel=seconds(end_);
        const auto centerLabel=QString("View: ")+seconds(viewStart_)+"  -  "+seconds(viewEnd_);
        const double edge=std::min(r.width()/3.,double(std::max(p.fontMetrics().horizontalAdvance(leftLabel),p.fontMetrics().horizontalAdvance(rightLabel))+4));
        const auto drawLabel=[&](const QRectF& box,int flags,const QString& text){
            if(box.width()>0)p.drawText(box,flags|Qt::AlignVCenter,p.fontMetrics().elidedText(text,Qt::ElideRight,int(box.width())));
        };
        drawLabel(QRectF(r.left(),labelY(),edge,16),Qt::AlignLeft,leftLabel);
        drawLabel(QRectF(r.left()+edge+3,labelY(),std::max(0.,r.width()-2*edge-6),16),Qt::AlignHCenter,centerLabel);
        drawLabel(QRectF(r.right()-edge,labelY(),edge,16),Qt::AlignRight,rightLabel);
    }
    void mousePressEvent(QMouseEvent* e)override{
        if(e->button()!=Qt::LeftButton)return;
        drag_=hit(e->position());changed_=false;
        if(drag_==Drag::None)return;
        if(draggingWindow()){
            pressTime_=windowTime(e->position().x());pressStart_=viewStart_;pressEnd_=viewEnd_;
            // Clicking outside the visible rectangle jumps to that part of the segment.
            if(drag_==Drag::Window&&(pressTime_<viewStart_||pressTime_>viewEnd_)){
                const double span=playback_?playbackDuration_:viewEnd_-viewStart_;
                if(playback_){pressEnd_=pressTime_;pressStart_=pressEnd_-span;}
                else{pressStart_=std::clamp(pressTime_-span/2,start_,std::max(start_,end_-span));pressEnd_=pressStart_+span;}
                apply(e->position());
            }
        }else{pressTime_=time(e->position().x());pressStart_=start_;pressEnd_=end_;}
        setCursor(drag_==Drag::Segment||drag_==Drag::Window?Qt::ClosedHandCursor:Qt::SizeHorCursor);
        e->accept();
    }
    void mouseMoveEvent(QMouseEvent* e)override{
        if(drag_!=Drag::None){apply(e->position());return;}
        const auto d=hit(e->position());
        if(d==Drag::Segment||d==Drag::Window)setCursor(Qt::OpenHandCursor);
        else if(d!=Drag::None)setCursor(Qt::SizeHorCursor);
        else unsetCursor();
    }
    void mouseReleaseEvent(QMouseEvent* e)override{
        if(e->button()!=Qt::LeftButton||drag_==Drag::None)return;
        apply(e->position());const bool finished=draggingSelection()&&changed_;
        const bool windowDone=draggingWindow()&&changed_;
        drag_=Drag::None;changed_=false;unsetCursor();
        if(finished&&rangeFinished_)rangeFinished_();
        if(windowDone&&windowFinished_)windowFinished_();
    }
};
} // namespace xu5
