#pragma once
#include "trace_widget.hpp"
#include "ddr_preview.hpp"

namespace xu5gui {
// One cancellable local worker for files and generated cycles. The cached,
// validated samples are also the exact upload source.
class DdrFilePreview : public QWidget {
public:
    struct Cycle {
        Wave wave=Wave::Sine;
        std::size_t count=0;
        double amplitude=0,offset=0,duty=50;
        bool operator==(const Cycle& o)const{
            return wave==o.wave&&count==o.count&&amplitude==o.amplitude&&offset==o.offset&&duty==o.duty;
        }
    };
    struct Request {
        std::filesystem::path path;
        bool timestamped=false;
        std::optional<Cycle> cycle;
        std::shared_ptr<const DdrPreviewData> designed;
        double scale=1.8;
        std::optional<std::uint32_t> period;
        std::uint32_t fallbackPeriod=0;
        bool operator==(const Request& o)const{
            return path==o.path&&timestamped==o.timestamped&&cycle==o.cycle&&designed==o.designed&&scale==o.scale&&
                period==o.period&&fallbackPeriod==o.fallbackPeriod;
        }
    };
private:
    struct Result {std::shared_ptr<const DdrPreviewData> data;QString error;bool fallback=false;};
    TraceWidget* plot_;
    ReplayTimeline* timeline_;
    QLabel* status_;
    QCheckBox* sampleDots_;
    QLabel* markerLegend_;
    QTimer timer_;
    std::optional<Request> wanted_,active_;
    std::shared_ptr<const DdrPreviewData> data_;
    std::shared_ptr<std::atomic<bool>> cancel_;
    std::future<Result> job_;
    std::function<void()> changed_;
    void launch(){
        if(!wanted_||job_.valid())return;
        active_=wanted_;auto request=*active_;
        cancel_=std::make_shared<std::atomic<bool>>(false);const auto cancel=cancel_;
        job_=std::async(std::launch::async,[request,cancel]{
            Result result;
            // Designer already generated and indexed the exact immutable buffer.
            if(request.designed){result.data=request.designed;return result;}
            const auto canceled=[&]{return cancel->load();};
            try{
                PreparedDdrSamples prepared;
                std::vector<DdrTimestampedPoint> originals;
                if(request.cycle){
                    const auto& c=*request.cycle;
                    prepared={*request.period,generateDdrSamples(c.wave,c.count,c.amplitude,request.scale,c.duty,canceled,c.offset)};
                }else if(request.timestamped){
                    try{prepared=readTimestampedDdrSamples(request.path,request.scale,request.period,canceled,&originals);}
                    catch(const IrregularDdrTimestamps&){
                        if(request.period||!request.fallbackPeriod)throw;
                        prepared=readTimestampedDdrSamples(request.path,request.scale,request.fallbackPeriod,canceled,&originals);
                        result.fallback=true;
                    }
                }else prepared={*request.period,readDdrSamples(request.path,canceled)};
                result.data=std::make_shared<DdrPreviewData>(std::move(prepared),canceled,std::move(originals));
            }catch(const std::exception& e){result.error=QString::fromUtf8(e.what());}
            return result;
        });
        timer_.start();
    }
    void tick(){
        if(!job_.valid()||job_.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready)return;
        auto result=job_.get();const bool current=wanted_&&active_&&*wanted_==*active_&&!cancel_->load();
        active_.reset();cancel_.reset();
        if(!current){if(wanted_)launch();else timer_.stop();return;}
        timer_.stop();data_=std::move(result.data);
        if(!data_){status_->setText(result.error);if(changed_)changed_();return;}
        const auto scale=wanted_->scale;const auto data=data_;
        timeline_->setDuration(data->duration());timeline_->setSeekEnabled(true);
        plot_->setInspection([data,scale](double a,double b,int pixels){
            const auto samples=data->window(a,b,std::size_t(std::max(1,pixels)));
            std::vector<QPointF> points;points.reserve(samples.size());
            for(const auto& sample:samples)points.emplace_back(sample.time,sample.code*scale/65535.);
            return points;
        },data->duration(),scale,wanted_->designed?QString("Designed DDR waveform"):wanted_->cycle?QString("Generated DDR cycle"):
            QString::fromStdString(wanted_->path.filename().u8string()),
        [data,scale](double a,double b,int pixels){
            const auto samples=data->playbackMarkers(a,b,std::size_t(std::max(1,pixels)));
            std::vector<QPointF> points;points.reserve(samples.size());
            for(const auto& sample:samples)points.emplace_back(sample.time,sample.code*scale/65535.);
            return points;
        },[data](double a,double b,int pixels){
            const auto samples=data->originalMarkers(a,b,std::size_t(std::max(1,pixels)));
            std::vector<QPointF> points;points.reserve(samples.size());
            for(const auto& sample:samples)points.emplace_back(sample.time,sample.voltage);
            return points;
        });
        markerLegend_->setText(wanted_->timestamped?
            "Orange: original CSV | Blue: FPGA samples | Zoom for all dots":
            (wanted_->cycle||wanted_->designed)?"Blue: FPGA samples | Zoom for all dots":"Blue: raw-code samples | Zoom for all dots");
        sampleDots_->setEnabled(true);
        markerLegend_->setVisible(sampleDots_->isChecked());
        status_->setText(QString("%1 samples | %2 S/s | %3 s%4")
            .arg(qulonglong(data->waveform.samples.size())).arg(double(DdrDacClockHz)/data->waveform.period,0,'g',8)
            .arg(data->duration(),0,'g',8).arg(result.fallback?" | Irregular timestamps: resampled at the entered rate":""));
        if(changed_)changed_();
    }
    void resetDisplay(const QString& message){
        data_.reset();plot_->clear();plot_->setXY({},1.8,"No waveform preview","Waveform time (s)");plot_->resetZoom();
        timeline_->setDuration(0);timeline_->setSeekEnabled(false);
        sampleDots_->setEnabled(false);markerLegend_->hide();
        status_->setText(message);
    }
public:
    explicit DdrFilePreview(QWidget* parent=nullptr):QWidget(parent){
        auto* layout=new QVBoxLayout(this);layout->setContentsMargins(0,0,0,0);layout->setSpacing(6);
        auto* row=new QHBoxLayout;row->setSpacing(6);
        status_=visualLabel("Choose a waveform file","muted");status_->setWordWrap(true);
        row->addWidget(status_,1);
        row->addWidget(btn("Full range",this,[this](){
            if(!data_)return;timeline_->setDuration(data_->duration());timeline_->setSeekEnabled(true);
            plot_->setInspectionDomain(0,data_->duration());
        }));
        row->addWidget(btn("Fit X",this,[this](){plot_->resetZoom();}));
        row->addWidget(btn("Fit Y",this,[this](){plot_->resetInspectionY();}));
        layout->addLayout(row);
        plot_=new TraceWidget;plot_->setMinimumHeight(300);plot_->setModifierWheelZoom(true);
        plot_->setToolTip("Drag to select a time range. Pinch or Ctrl/Cmd+scroll to zoom. Drag the voltage axis or Alt+scroll to zoom Y. Left/Right pans; Shift+Left/Right moves one window.");
        auto* markerRow=new QHBoxLayout;markerRow->setSpacing(16);
        sampleDots_=new QCheckBox("Show sample dots",this);sampleDots_->setEnabled(false);
        sampleDots_->setSizePolicy(QSizePolicy::Minimum,QSizePolicy::Fixed);
        sampleDots_->setToolTip("Show actual samples. Dense views show representative sample dots; zoom in to see every sample.");
        markerLegend_=visualLabel("","muted");markerLegend_->setWordWrap(true);markerLegend_->hide();
        markerRow->addWidget(sampleDots_);markerRow->addWidget(markerLegend_,1);
        layout->addLayout(markerRow);
        connect(sampleDots_,&QCheckBox::toggled,this,[this](bool checked){
            plot_->setSampleDots(checked);markerLegend_->setVisible(checked&&bool(data_));
        });
        layout->addWidget(plot_,1);
        timeline_=new ReplayTimeline;timeline_->setCompact(true);timeline_->setAccessibleName("Waveform duration and inspection window");
        timeline_->setToolTip("Upper lane selects the inspection interval; lower lane moves or resizes the visible window. This never changes the uploaded waveform.");
        timeline_->setSeekEnabled(false);layout->addWidget(timeline_);
        timeline_->onRangeFinished([this](){
            if(!data_)return;
            if(timeline_->end()<=timeline_->start()){timeline_->setDuration(data_->duration());timeline_->setSeekEnabled(true);}
            plot_->setInspectionDomain(timeline_->start(),timeline_->end());
        });
        timeline_->onWindowChanged([this](double a,double b){plot_->setInspectionWindow(a,b);});
        plot_->setInspectionViewCallback([this](double a,double b){timeline_->setVisibleWindow(a,b,false,b-a);});
        timer_.setInterval(40);connect(&timer_,&QTimer::timeout,this,[this](){tick();});
    }
    ~DdrFilePreview()override{if(cancel_)cancel_->store(true);}
    void onChanged(std::function<void()> changed){changed_=std::move(changed);}
    void clear(const QString& message="Choose a waveform file"){
        if(!wanted_&&status_->text()==message)return;
        wanted_.reset();if(cancel_)cancel_->store(true);resetDisplay(message);
    }
    void request(Request request,bool reload=false){
        if(!reload&&wanted_&&*wanted_==request)return;
        wanted_=std::move(request);if(cancel_)cancel_->store(true);
        resetDisplay("Preparing waveform preview...");
        launch();
    }
    std::shared_ptr<const PreparedDdrSamples> prepared()const{
        return data_?std::shared_ptr<const PreparedDdrSamples>(data_,&data_->waveform):nullptr;
    }
};
}
