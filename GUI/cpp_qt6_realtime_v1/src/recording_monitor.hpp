#pragma once
#include "trace_widget.hpp"

namespace xu5gui {

// Reuse existing monitoring widgets, with a session-only data source.
class RecordingMonitor : public QWidget {
    SpikeUlike& system_;
    AdcDisplayControls* controls_{};
    QLabel *notice_{},*rasterStatus_{};
    QGridLayout* plots_{};
    QScrollArea* scroll_{};
    QComboBox* columns_{};
    QWidget* rasterCard_{};
    QLabel* empty_{};
    std::vector<QWidget*> adcCards_;
    int gridColumns_=0,gridRows_=0;
    QSettings preferences_{"SpikeUlike","RecordingMonitor"};
    void arrangePlots(){
        if(!plots_||!scroll_||!columns_)return;
        const int requested=columns_->currentData().toInt();
        const int width=scroll_->viewport()->width()-8;
        const int autoColumns=std::clamp((width+6)/430,1,3);
        const int n=std::max(1,std::min(int(adcCards_.size()),requested?requested:autoColumns));
        if(gridColumns_==n)return;
        // Move existing cards; preserve zoom, paused data and callbacks.
        while(auto* item=plots_->takeAt(0))delete item;
        for(int i=0;i<gridColumns_;++i){plots_->setColumnStretch(i,0);plots_->setColumnMinimumWidth(i,0);}
        for(int i=0;i<gridRows_;++i){plots_->setRowStretch(i,0);plots_->setRowMinimumHeight(i,0);}
        gridColumns_=n;gridRows_=0;
        for(int i=0;i<n;++i)plots_->setColumnStretch(i,1);
        for(std::size_t i=0;i<adcCards_.size();++i)
            plots_->addWidget(adcCards_[i],int(i)/n,int(i)%n);
        gridRows_=(int(adcCards_.size())+n-1)/n;
        if(rasterCard_)plots_->addWidget(rasterCard_,gridRows_++,0,1,n);
        if(!gridRows_&&empty_)plots_->addWidget(empty_,gridRows_++,0,1,n);
        // Expand plots to use available height for short recordings. Longer
        // lists scroll at their normal minimum card heights.
        for(int row=0;row<gridRows_;++row)plots_->setRowStretch(row,1);
        finalDrawn_=false;
    }
protected:
    bool eventFilter(QObject* watched,QEvent* event)override{
        if(scroll_&&watched==scroll_->viewport()&&event->type()==QEvent::Resize)arrangePlots();
        return QWidget::eventFilter(watched,event);
    }
private:
    eventui::Raster* raster_{};
    std::array<TraceWidget*,48> traces_{};
    std::array<QLabel*,48> counts_{};
    std::vector<eventui::Row> rows_;
    std::array<int,512> rowIndex_{};
    QElapsedTimer clock_;
    QString path_;
    double scale_=1.8;
    bool finalDrawn_=false,resetting_=false;
    void resetViews(){
        if(resetting_)return;
        resetting_=true;
        for(auto* trace:traces_)if(trace)trace->resetZoom();
        if(raster_)raster_->resetZoom();
        resetting_=false;
    }
    void rebuild(const UnifiedRecordingStatus& s,double scale){
        path_=QString::fromStdString(s.writer.path);scale_=scale;finalDrawn_=false;
        traces_.fill(nullptr);counts_.fill(nullptr);raster_=nullptr;rasterStatus_=nullptr;rasterCard_=nullptr;
        rows_.clear();rowIndex_.fill(-1);adcCards_.clear();empty_=nullptr;
        while(auto* item=plots_->takeAt(0)){delete item->widget();delete item;}
        for(int i=0;i<gridColumns_;++i)plots_->setColumnStretch(i,0);
        for(int i=0;i<gridRows_;++i)plots_->setRowStretch(i,0);
        gridColumns_=gridRows_=0;
        {const QSignalBlocker block(controls_->pause);controls_->pause->setChecked(false);}
        const guitheme::Theme theme(palette().color(QPalette::Window).lightness()<128);
        for(const auto& sig:AdcSignals){
            if(!(s.selection.adcChannels[sig.adc-1]&(1u<<(sig.channel-1))))continue;
            const auto idx=std::size_t((sig.adc-1)*12+sig.channel-1);
            auto* card=visualPanel();card->setObjectName("recordingPlotCard");
            card->setStyleSheet(accentPanelStyle("recordingPlotCard",theme,circuitColor(sig.circuit,theme.dark),true));
            card->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
            auto* box=new QVBoxLayout(card);box->setContentsMargins(6,4,6,4);box->setSpacing(2);
            auto* title=new QHBoxLayout;title->setSpacing(6);
            const auto titleText=shortSignalName(sig)+QString(" | ADC%1 CH%2").arg(sig.adc).arg(sig.channel);
            auto* name=new ReplayElidedLabel(titleText,210);name->setProperty("visualRole",QString("heading"));name->setToolTip(titleText);
            title->addWidget(name,2);
            counts_[idx]=new ReplayElidedLabel("Waiting for samples",330);title->addWidget(counts_[idx],3);box->addLayout(title);
            auto* trace=new TraceWidget;trace->setAdcVoltageAxis();trace->setCircuit(sig.circuit);trace->setModifierWheelZoom(true);trace->setMinimumHeight(185);
            traces_[idx]=trace;box->addWidget(trace,1);adcCards_.push_back(card);
            trace->setFitCallback([this](){if(!resetting_)finalDrawn_=false;});
        }
        if(s.selection.aerAddresses.any()){
            auto* card=visualPanel();rasterCard_=card;card->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
            auto* box=new QVBoxLayout(card);box->setContentsMargins(6,4,6,4);box->setSpacing(3);
            auto* heading=new QHBoxLayout;heading->addWidget(visualLabel("Recorded AER spike raster","heading"));
            rasterStatus_=new ReplayElidedLabel("Waiting for events",330);heading->addWidget(rasterStatus_,1);box->addLayout(heading);
            raster_=new eventui::Raster;raster_->setModifierWheelZoom(true);raster_->setMinimumHeight(270);raster_->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);box->addWidget(raster_,1);
            const auto map=eventui::spikeUlikeAddressMap();
            for(int a=0;a<512;++a)if(s.selection.aerAddresses.test(a)){
                rowIndex_[a]=int(rows_.size());const auto& source=map[a];
                rows_.push_back({a,source.taxel?QString("T%1 / %2 [%3]").arg(source.taxel).arg(source.circuit).arg(a):QString("AER %1").arg(a),source.circuit});
            }
            raster_->setFitCallback([this](){finalDrawn_=false;});
        }
        arrangePlots();
    }
public:
    explicit RecordingMonitor(SpikeUlike& system,QWidget* parent=nullptr):QWidget(parent),system_(system){
        auto* root=new QVBoxLayout(this);root->setContentsMargins(0,0,0,0);root->setSpacing(5);
        auto* panel=visualPanel();auto* box=new QVBoxLayout(panel);box->setContentsMargins(7,4,7,4);box->setSpacing(3);
        controls_=new AdcDisplayControls(nullptr,true);
        AdcDisplaySettings settings;settings.autoRate=true;controls_->setSettings(settings);
        auto* gridControls=new QWidget;auto* gridRow=new QHBoxLayout(gridControls);gridRow->setContentsMargins(0,0,0,0);gridRow->setSpacing(5);
        auto* columnLabel=new QLabel("Columns:");columns_=new QComboBox;columns_->addItem("Auto",0);
        for(int i=1;i<=4;++i)columns_->addItem(QString::number(i),i);
        columnLabel->setBuddy(columns_);columns_->setToolTip("Auto: one to three columns depending on available width. AER raster spans the whole grid.");
        const int saved=columns_->findData(preferences_.value("columns",0).toInt());columns_->setCurrentIndex(std::max(0,saved));
        gridRow->addWidget(columnLabel);gridRow->addWidget(columns_);
        gridRow->addWidget(btn("Fit / Live",this,[this](){controls_->pause->setChecked(false);resetViews();finalDrawn_=false;refresh(scale_,true);}));
        gridControls->setSizePolicy(QSizePolicy::Minimum,QSizePolicy::Fixed);controls_->addCompactAccessory(gridControls);
        box->addWidget(controls_);
        notice_=new ReplayElidedLabel("FPGA telemetry time | Display controls do not affect recording",850);
        notice_->setToolTip("Common FPGA time relative to earliest accepted record. V4 ADC timestamps mark conversion start; legacy timestamps mark telemetry time. Display reduction does not change the file.");
        box->addWidget(notice_);root->addWidget(panel);
        scroll_=new QScrollArea;scroll_->setWidgetResizable(true);auto* body=new QWidget;plots_=new QGridLayout(body);
        plots_->setContentsMargins(2,1,3,2);plots_->setSpacing(6);
        empty_=visualLabel("Start a unified session to display recorded ADC and AER sources.","muted");
        empty_->setAlignment(Qt::AlignCenter);empty_->setWordWrap(true);
        scroll_->setWidget(body);root->addWidget(scroll_,1);
        arrangePlots();scroll_->viewport()->installEventFilter(this);
        connect(columns_,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this](int){
            preferences_.setValue("columns",columns_->currentData());arrangePlots();refresh(scale_,true);
        });
        controls_->onSettingsChange(this,[this](){
            for(auto* trace:traces_)if(trace)trace->setSampleDots(controls_->settings().sampleDots);
            resetViews();finalDrawn_=false;if(!controls_->pause->isChecked())refresh(scale_,true);
        });
        connect(controls_->pause,&QCheckBox::toggled,this,[this](bool on){if(!on){resetViews();finalDrawn_=false;refresh(scale_,true);}});
        clock_.start();
    }
    void refresh(double scale,bool force=false){
        if(!isVisible())return;
        if(!force&&clock_.elapsed()<200)return;
        clock_.restart();
        const auto s=system_.unifiedRecordingStatus();
        if(s.writer.path.empty())return;
        if(path_!=QString::fromStdString(s.writer.path))rebuild(s,scale);
        const bool active=s.phase==UnifiedRecordingPhase::Recording;
        const bool finished=s.phase==UnifiedRecordingPhase::Completed||s.phase==UnifiedRecordingPhase::Failed;

        const auto info=system_.recordingPreviewInfo();
        if(!info.enabled){
            notice_->setText(info.failed?"Live preview unavailable (FPGA time discontinuity or preview allocation error); raw file preserved.":"Live preview not enabled for this session.");
            return;
        }
        if(controls_->pause->isChecked()||(finished&&finalDrawn_&&!force))return;
        const auto settings=controls_->settings();
        const double seconds=std::max(settings.seconds(),1e-9),end=info.end;
        try{
            for(int adc=1;adc<=4;++adc)for(int ch=1;ch<=12;++ch){
                const auto idx=std::size_t((adc-1)*12+ch-1);auto* trace=traces_[idx];
                if(!trace||trace->zoomLocked())continue;
                const auto bins=std::size_t(settings.reduction()!=DisplayReduction::Raw&&settings.displayRate()==0?
                    std::clamp(trace->width()-80,64,2000):2000);
                auto data=system_.recordingPreviewAdc(adc,ch,end,seconds,settings.reduction(),bins,settings.displayRate());
                const auto count=s.adcAccepted[adc-1][ch-1];
                QString detail=QString("%1 accepted | %2 / %3 points")
                    .arg(qulonglong(count)).arg(qulonglong(data.samples.size())).arg(qulonglong(data.rawCount));
                if(data.historicalCount)detail+=" | 1 ms history";
                if(data.rateLimited)detail+=" | Display cap";
                if(data.historyBoundaryApproximate)detail+=" | Approx. history bins";
                if(data.rawHistoryLimited)detail+=" | Older raw history unavailable";
                if(data.historyRetentionLimited)detail+=" | Older preview history unavailable";
                if(counts_[idx]->text()!=detail){counts_[idx]->setText(detail);counts_[idx]->setToolTip(detail);}
                trace->setSampleDots(settings.sampleDots);
                trace->setTrace(data.samples,scale_,adcSignalName(adc,ch),{},settings.autoY,&data,false,
                                settings.reduction()==DisplayReduction::Raw);
            }
            if(raster_&&raster_->acceptsLiveData()){
                auto data=system_.recordingPreviewEvents(end,seconds);
                std::vector<eventui::Mark> marks;marks.reserve(data.events.size());
                for(const auto& e:data.events)if(e.address>=0&&e.address<512&&rowIndex_[e.address]>=0)
                    marks.push_back({rowIndex_[e.address],e.time});
                const auto rasterDetail=QString("%1 sources | %2 events in window").arg(qulonglong(rows_.size())).arg(qulonglong(marks.size()))+
                    (data.limited?" | Preview history limited":"");
                if(rasterStatus_->text()!=rasterDetail){rasterStatus_->setText(rasterDetail);rasterStatus_->setToolTip(rasterDetail);}
                raster_->setWindowData(rows_,std::move(marks),end-seconds,seconds,true);
            }
            const auto note=QString("%1 | FPGA telemetry time | 20k raw/channel + 60 s reduced history | 100k AER events | Zoom freezes individual view")
                .arg(active?"Live":finished?"Final preview":"Finalizing");
            if(notice_->text()!=note){notice_->setText(note);notice_->setToolTip(note+"\nDisplay-only preview. Reduced ADC history uses 1 ms bins. FPGA telemetry time starts at the earliest accepted timestamp. V3: payload completion. V4: ADC conversion start and HPU event capture.");}
            if(finished)finalDrawn_=true;
        }catch(const std::exception& e){notice_->setText("Preview: "+errorString(e));}
    }
};
} // namespace xu5gui
