#pragma once
#include "gui_common.hpp"

namespace xu5gui {
class TraceWidget : public QWidget {
    std::vector<QPointF> points_,model_;
    using InspectionSource=std::function<std::vector<QPointF>(double,double,int)>;
    InspectionSource inspection_,inspectionPlaybackMarkers_,inspectionOriginalMarkers_;
    std::function<void(double,double)> inspectionViewChanged_;
    bool independentY()const{return adcVoltageAxis_||bool(inspection_);}
    bool hasTrace()const{return !points_.empty()||bool(inspection_);}
    void notifyInspectionView(){
        if(inspection_&&inspectionViewChanged_){const auto v=displayView();inspectionViewChanged_(v.left(),v.right());}
    }
    QString title_="Waiting for data";
    QString xLabel_="FPGA time (s)";
    double yMax_=2.5;
    bool locked_=false,dragging_=false,autoY_=false;
    bool adcVoltageAxis_=false;
    bool sampleDots_=false,rawTrace_=false;
    std::optional<plotzoom::Axis> manualY_;
    bool draggingY_=false;
    plotzoom::Axis dragYSource_{0,1};
    bool modifierWheelZoom_=false;
    std::optional<std::pair<double,double>> timeRange_,voltageRange_;
    bool relativeTime_=true;
    std::string_view circuit_{};
    std::function<void()> fitCallback_;
    QPoint dragStart_,dragNow_;
    QRectF view_{0,0,1,2.5};
    QRectF zoomDomain_{0,0,1,2.5};
    QRect plotRect()const{return rect().adjusted(64,29,-15,-48);}
    QRectF autoView()const{

        double xmin=0,xmax=1,ymin=adcVoltageAxis_?-0.05:0.0,
            ymax=adcVoltageAxis_?1.85:std::max(yMax_,0.001);
        if(timeRange_){xmin=timeRange_->first;xmax=timeRange_->second;}
        else if(!points_.empty()){
            xmin=xmax=points_.front().x();
            for(const auto&p:points_){xmin=std::min(xmin,p.x());xmax=std::max(xmax,p.x());}
            const double pad=std::max((xmax-xmin)*0.02,1e-6);xmin-=pad;xmax+=pad;
        }
        if(autoY_&&!points_.empty()){
            if(voltageRange_){ymin=voltageRange_->first;ymax=voltageRange_->second;}
            else {
                ymin=ymax=points_.front().y();
                for(const auto&p:points_){ymin=std::min(ymin,p.y());ymax=std::max(ymax,p.y());}
            }
            for(const auto&p:model_){ymin=std::min(ymin,p.y());ymax=std::max(ymax,p.y());}
            const double margin=std::max((ymax-ymin)*0.05,yMax_/4096.0*2);
            ymin-=margin;ymax+=margin;
        }
        return {xmin,ymin,std::max(xmax-xmin,1e-12),std::max(ymax-ymin,1e-9)};
    }
    // Freeze the displayed domain when entering inspection mode. Zooming
    // out restores this domain, rather than inventing time or voltage ranges.
    double minimumXSpan()const{return independentY()?1e-9:1e-12;}
    double minimumYSpan()const{return independentY()?std::max(1e-6,yMax_/(inspection_?65535.0:4096.0)):1e-12;}
    QRectF zoomBounds()const{
        auto bounds=autoView();
        if(adcVoltageAxis_){
            const double lo=std::min(-0.05,bounds.top());
            const double hi=std::max(1.85,bounds.bottom());
            bounds.setTop(lo);bounds.setBottom(hi);
        }
        return bounds;
    }
    void beginZoom(){
        if(locked_)return;
        view_=autoView();zoomDomain_=zoomBounds();locked_=true;
    }
    QRectF displayView()const{
        auto v=locked_?view_:autoView();
        if(independentY()&&manualY_)v=QRectF(v.left(),manualY_->start,v.width(),manualY_->span);
        return v;
    }
    QRect yAxisRect()const{const auto r=plotRect();return QRect(0,r.top(),r.left(),r.height()+1);}
    QRect fitYRect()const{return QRect(width()-61,2,51,22);}
    plotzoom::Axis yDomain()const{
        const auto bounds=zoomBounds();return {bounds.top(),bounds.height()};
    }
    void fitY(){manualY_.reset();update();}
    bool zoomYAt(QPointF pos,double factor){
        const auto r=plotRect();
        if(!independentY()||!hasTrace()||dragging_||r.height()<30||
           !std::isfinite(factor)||factor<=0||factor==1.)return false;
        const auto v=displayView();
        manualY_=plotzoom::scale(yDomain(),{v.top(),v.height()},factor,
            (r.bottom()-pos.y())/r.height(),minimumYSpan());
        update();return true;
    }
    QRectF boundedView(const QRectF& requested)const{
        const auto x=plotzoom::constrain({zoomDomain_.left(),zoomDomain_.width()},
            {requested.left(),requested.width()},minimumXSpan());
        const auto y=plotzoom::constrain({zoomDomain_.top(),zoomDomain_.height()},
            {requested.top(),requested.height()},minimumYSpan());
        return {x.start,y.start,x.span,y.span};
    }
    QPointF toScreen(const QPointF&p,const QRectF&v,const QRect&r)const{
        return {r.left()+(p.x()-v.left())/v.width()*r.width(),
                r.bottom()-(p.y()-v.top())/v.height()*r.height()};
    }
    QPointF fromScreen(const QPoint&p,const QRectF&v,const QRect&r)const{
        return {v.left()+double(p.x()-r.left())/r.width()*v.width(),
                v.top()+double(r.bottom()-p.y())/r.height()*v.height()};
    }
public:
    explicit TraceWidget(QWidget*parent=nullptr):QWidget(parent){
        setMinimumSize(270,155);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
        setMouseTracking(true);

    }
    bool zoomLocked()const{return locked_;}
    void setModifierWheelZoom(bool enabled){modifierWheelZoom_=enabled;}
    void setSampleDots(bool enabled){if(sampleDots_!=enabled){sampleDots_=enabled;update();}}
    // Display bounds only: do not change ADC code-to-voltage calibration.
    void setAdcVoltageAxis(){adcVoltageAxis_=true;locked_=false;view_=autoView();zoomDomain_=zoomBounds();update();}
    void setCircuit(std::string_view circuit){circuit_=circuit;update();}
    void setFitCallback(std::function<void()> callback){fitCallback_=std::move(callback);}
    void setTrace(const std::vector<Sample>& samples,double fullScale,const QString&title,
                  const std::vector<std::uint16_t>&model={},bool autoY=false,
                  const AdcDisplayWindow* window=nullptr,bool relativeTime=true,bool rawSamples=false){
        inspection_={};inspectionPlaybackMarkers_={};inspectionOriginalMarkers_={};adcVoltageAxis_=true;autoY_=autoY;relativeTime_=relativeTime;rawTrace_=rawSamples;timeRange_.reset();voltageRange_.reset();
        xLabel_=relativeTime?"FPGA time (s)":"Recording FPGA time (s)";
        if(window){
            timeRange_=std::make_pair(window->start,window->end);
            if(window->rawCount)voltageRange_=std::make_pair(window->minCode*fullScale/4096.0,
                                                          window->maxCode*fullScale/4096.0);
        }
        points_.clear();model_.clear();points_.reserve(samples.size());model_.reserve(model.size());
        const double factor=fullScale/4096.0;
        for(const auto& s:samples)points_.emplace_back(s.t,double(s.code)*factor);
        if(model.size()==samples.size()){
            for(std::size_t i=0;i<samples.size();++i)
                model_.emplace_back(samples[i].t,double(model[i])*factor);
        }
        title_=title;yMax_=fullScale;
        if(!locked_)view_=autoView();
        update();
    }
    void setXY(std::vector<QPointF> values,double yMax,const QString&title,const QString&xLabel,bool rawSamples=false){
        inspection_={};inspectionPlaybackMarkers_={};inspectionOriginalMarkers_={};adcVoltageAxis_=false;autoY_=false;rawTrace_=rawSamples;timeRange_.reset();voltageRange_.reset();
        points_=std::move(values);model_.clear();title_=title;xLabel_=xLabel;yMax_=yMax;
        if(!locked_)view_=autoView();update();
    }
    // Static, windowed waveform inspection; other trace callers retain their
    // existing acquisition/BRAM behavior.
    void setInspection(InspectionSource source,double duration,double fullScale,const QString& title,
                       InspectionSource playbackMarkers={},InspectionSource originalMarkers={}){
        clear();inspection_=std::move(source);inspectionPlaybackMarkers_=std::move(playbackMarkers);
        inspectionOriginalMarkers_=std::move(originalMarkers);adcVoltageAxis_=false;autoY_=false;
        relativeTime_=false;yMax_=fullScale;title_=title;xLabel_="Waveform time (s)";
        timeRange_=std::make_pair(0.,duration);setFocusPolicy(Qt::StrongFocus);
        resetZoom();
    }
    void setInspectionViewCallback(std::function<void(double,double)> callback){inspectionViewChanged_=std::move(callback);}
    void setInspectionDomain(double a,double b){
        if(!inspection_||b<=a)return;
        timeRange_=std::make_pair(a,b);resetZoom();
    }
    void setInspectionWindow(double a,double b){
        if(!inspection_||b<=a)return;
        beginZoom();
        const auto x=plotzoom::constrain({zoomDomain_.left(),zoomDomain_.width()},{a,b-a},minimumXSpan());
        view_.setLeft(x.start);view_.setWidth(x.span);update();notifyInspectionView();
    }
    void resetInspectionY(){fitY();}
    void clear(){inspection_={};inspectionPlaybackMarkers_={};inspectionOriginalMarkers_={};rawTrace_=false;points_.clear();model_.clear();timeRange_.reset();voltageRange_.reset();manualY_.reset();locked_=false;dragging_=draggingY_=false;view_=autoView();zoomDomain_=zoomBounds();update();}
    void resetZoom(){locked_=false;dragging_=draggingY_=false;view_=autoView();zoomDomain_=zoomBounds();update();notifyInspectionView();if(fitCallback_)fitCallback_();}
protected:
    void paintEvent(QPaintEvent*)override{
        const guitheme::Theme theme(QApplication::palette().color(QPalette::Window).lightness()<128);
        QPainter p(this);p.fillRect(rect(),theme.panel);p.setRenderHint(QPainter::Antialiasing,false);
        QRect r=plotRect();if(r.width()<40||r.height()<30)return;
        QRectF v=displayView();
        const int titleWidth=width()-(independentY()?82:20);
        p.setPen(theme.ink);p.drawText(QRect(10,2,titleWidth,22),Qt::AlignLeft|Qt::AlignVCenter,
                                             p.fontMetrics().elidedText(title_,Qt::ElideRight,titleWidth));
        if(independentY()){
            p.setPen(manualY_?theme.blue():theme.muted);p.drawText(fitYRect(),Qt::AlignCenter,"Fit Y");
        }
        const bool relative=timeRange_.has_value()&&relativeTime_;
        const double timeScale=v.width()<0.001?1e6:(v.width()<1?1e3:1.0);
        const QString timeLabel=relative?(timeScale==1e6?"Time relative to window end (us)":
            timeScale==1e3?"Time relative to window end (ms)":"Time relative to window end (s)"):xLabel_;
        p.setPen(QPen(theme.border,1));
        for(int i=0;i<=4;++i){
            const bool nominalAdc=adcVoltageAxis_&&!manualY_&&!locked_&&(!autoY_||points_.empty());
            const double yy=nominalAdc?1.8*(4-i)/4.0:v.top()+v.height()*(4-i)/4;
            int x=r.left()+r.width()*i/4;
            int y=nominalAdc?int(std::lround(toScreen(QPointF(v.left(),yy),v,r).y())):r.top()+r.height()*i/4;
            p.drawLine(x,r.top(),x,r.bottom());p.drawLine(r.left(),y,r.right(),y);
            p.setPen(theme.muted);
            double t=v.left()+v.width()*i/4;
            if(relative)t=(t-timeRange_->second)*timeScale;
            p.drawText(QRect(x-44,r.bottom()+5,88,18),Qt::AlignHCenter,QString::number(t,'g',8));
            p.drawText(QRect(0,y-8,r.left()-7,16),Qt::AlignRight,QString::number(yy,'g',5));
            p.setPen(theme.border);
        }
        p.setPen(QPen(theme.muted,1));p.drawRect(r);
        p.drawText(QRect(r.left(),height()-20,r.width(),16),Qt::AlignCenter,timeLabel);
        p.save();p.setClipRect(r.adjusted(1,1,-1,-1));
        auto paintLine=[&](const std::vector<QPointF>&line,const QColor&c,bool dots){
            if(line.empty())return;
            QPolygonF poly;poly.reserve(int(line.size()));
            for(const auto&pt:line)poly.append(toScreen(pt,v,r));
            p.setPen(QPen(c,1.3));
            if(poly.size()==1&&!dots)p.drawEllipse(poly[0],2,2);
            else if(poly.size()>1)p.drawPolyline(poly);
            if(dots){
                // Reuse the same screen coordinates as the trace; no implicit
                // sample spacing, synthetic points or per-dot QWidget work.
                p.setPen(QPen(c,4,Qt::SolidLine,Qt::RoundCap));
                p.drawPoints(poly);
            }
        };
        if(inspection_){
            paintLine(inspection_(v.left(),v.right(),r.width()),theme.blue(),false);
            if(sampleDots_){
                p.setClipRect(r);
                // Keep overview markers legible and bounded by the plot width.
                // Both marker sources return real points even in dense views.
                const int markerBudget=std::max(1,r.width()/8);
                p.setRenderHint(QPainter::Antialiasing,true);
                const auto paintMarkers=[&](const InspectionSource& source,const QColor& color,int size){
                    if(!source)return;
                    const auto samples=source(v.left(),v.right(),markerBudget);
                    QPolygonF dots;dots.reserve(int(samples.size()));
                    for(const auto& pt:samples)dots.append(toScreen(pt,v,r));
                    p.setPen(QPen(color,size,Qt::SolidLine,Qt::RoundCap));
                    p.drawPoints(dots);
                };
                paintMarkers(inspectionPlaybackMarkers_,theme.blue(),7);
                // Keep a visible blue rim if an orange source point coincides.
                paintMarkers(inspectionOriginalMarkers_,theme.orange(),4);
                p.setRenderHint(QPainter::Antialiasing,false);
            }
        }else paintLine(points_,circuit_.empty()?theme.blue():circuitColor(circuit_,theme.dark),sampleDots_&&rawTrace_);
        paintLine(model_,theme.orange(),false);
        p.restore();
        if(dragging_){p.setBrush(QColor(31,111,189,36));p.setPen(QPen(QColor(31,111,189),1,Qt::DashLine));
            auto selection=QRect(dragStart_,dragNow_).normalized();
            if(draggingY_){selection.setLeft(r.left());selection.setRight(r.right());}
            else if(independentY()){selection.setTop(r.top());selection.setBottom(r.bottom());}
            p.drawRect(selection.intersected(r));}
    }
    void mousePressEvent(QMouseEvent*e)override{
        if(e->button()!=Qt::LeftButton)return;
        if(independentY()&&fitYRect().contains(e->pos())){fitY();e->accept();return;}
        const bool vertical=independentY()&&(yAxisRect().contains(e->pos())||
            ((e->modifiers()&Qt::AltModifier)&&plotRect().contains(e->pos())));
        if(hasTrace()&&(vertical||plotRect().contains(e->pos()))){
            draggingY_=vertical;
            const auto v=displayView();dragYSource_={v.top(),v.height()};
            if(inspection_)setFocus(Qt::MouseFocusReason);
            dragStart_=dragNow_=e->pos();dragging_=true;update();e->accept();
        }
    }
    void mouseMoveEvent(QMouseEvent*e)override{
        if(dragging_){dragNow_=e->pos();update();}
        else setCursor(independentY()&&yAxisRect().contains(e->pos())?Qt::SizeVerCursor:Qt::ArrowCursor);
    }
    void mouseReleaseEvent(QMouseEvent*e)override{
        if(e->button()!=Qt::LeftButton||!dragging_)return;
        dragging_=false;dragNow_=e->pos();
        const auto r=plotRect();
        if(draggingY_){
            draggingY_=false;
            const auto axis=plotzoom::verticalSelection(dragYSource_,r.top(),r.bottom(),dragStart_.y(),dragNow_.y());
            if(axis&&std::abs(dragNow_.y()-dragStart_.y())>8)
                manualY_=plotzoom::constrain(yDomain(),*axis,minimumYSpan());
            update();return;
        }
        QRect selection=QRect(dragStart_,dragNow_).normalized();
        if(independentY()){selection.setTop(r.top());selection.setBottom(r.bottom());}
        selection=selection.intersected(r);
        if(selection.width()>8&&selection.height()>8){
            beginZoom();
            const auto source=view_;
            auto a=fromScreen(selection.topLeft(),source,plotRect());
            auto b=fromScreen(selection.bottomRight(),source,plotRect());
            view_=boundedView(QRectF(QPointF(std::min(a.x(),b.x()),std::min(a.y(),b.y())),
                         QPointF(std::max(a.x(),b.x()),std::max(a.y(),b.y()))));
        }
        update();notifyInspectionView();
    }
    void mouseDoubleClickEvent(QMouseEvent* e)override{
        if(independentY()&&(yAxisRect().contains(e->pos())||fitYRect().contains(e->pos()))){dragging_=draggingY_=false;fitY();}
        else resetZoom();
    }
    bool zoomAt(QPointF pos,double factor,bool vertical=false){
        const QRect r=plotRect();
        if(independentY()&&((vertical&&r.contains(pos.toPoint()))||yAxisRect().contains(pos.toPoint())))return zoomYAt(pos,factor);
        if(!hasTrace()||dragging_||r.width()<40||r.height()<30||!r.contains(pos.toPoint())||
            !std::isfinite(factor)||factor<=0||factor==1.)return false;
        // Zooming out of an already fitted plot must not freeze acquisition.
        if(!locked_&&factor>=1.)return true;
        beginZoom();
        const auto x=plotzoom::scale({zoomDomain_.left(),zoomDomain_.width()},
            {view_.left(),view_.width()},factor,(pos.x()-r.left())/r.width(),minimumXSpan());
        const auto y=plotzoom::scale({zoomDomain_.top(),zoomDomain_.height()},
            {view_.top(),view_.height()},factor,(r.bottom()-pos.y())/r.height(),minimumYSpan());
        view_=independentY()?QRectF(x.start,view_.top(),x.span,view_.height()):QRectF(x.start,y.start,x.span,y.span);
        update();notifyInspectionView();return true;
    }
    void keyPressEvent(QKeyEvent* e)override{
        if(inspection_&&(e->key()==Qt::Key_Left||e->key()==Qt::Key_Right)){
            beginZoom();const auto next=plotzoom::pan({zoomDomain_.left(),zoomDomain_.width()},
                {view_.left(),view_.width()},(e->key()==Qt::Key_Left?-1.:1.)*((e->modifiers()&Qt::ShiftModifier)?1.:.1),minimumXSpan());
            setInspectionWindow(next.start,next.start+next.span);e->accept();return;
        }
        QWidget::keyPressEvent(e);
    }
    bool event(QEvent* e)override{
        if(e->type()==QEvent::NativeGesture){
            auto* g=static_cast<QNativeGestureEvent*>(e);
            if(g->gestureType()==Qt::ZoomNativeGesture&&zoomAt(g->position(),plotzoom::pinchFactor(g->value()),bool(g->modifiers()&Qt::AltModifier))){
                e->accept();return true;
            }
        }
        return QWidget::event(e);
    }
    void wheelEvent(QWheelEvent*e)override{
        // In the scrollable Recording grid, normal two-finger scrolling
        // belongs to the enclosing QScrollArea. Only deliberate modified
        // scrolling (or a native pinch gesture) zooms the plot.
        const bool vertical=independentY()&&(yAxisRect().contains(e->position().toPoint())||
            ((e->modifiers()&Qt::AltModifier)&&plotRect().contains(e->position().toPoint())));
        if(modifierWheelZoom_&&!vertical&&!(e->modifiers()&(Qt::ControlModifier|Qt::MetaModifier))){
            e->ignore();return;
        }
        if(zoomAt(e->position(),plotzoom::wheelFactor(e->angleDelta().y(),e->pixelDelta().y()),vertical))e->accept();
        else e->ignore();
    }
};
} // namespace xu5gui
