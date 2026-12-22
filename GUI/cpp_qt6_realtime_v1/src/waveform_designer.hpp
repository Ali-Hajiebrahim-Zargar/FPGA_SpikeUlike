#pragma once
#include "gui_common.hpp"
#include "waveform_design_files.hpp"
#include "ddr_preview.hpp"
#include <QtGui/QKeyEvent>
#include <atomic>

namespace xu5gui {
namespace wd=xu5::waveformdesign;
class WaveformDesignCanvas : public QWidget {
    std::vector<wd::Point> points_{{0,.3},{.25,.3},{.5,1.5},{.75,1.5},{1,.3}};
    std::shared_ptr<const DdrPreviewData> data_;
    double duration_=1,span_=1;
    bool editable_=true,dragging_=false,step_=false;
    int selected_=-1;
    std::function<void()> changed_;
    QRectF plot()const{return QRectF(rect()).adjusted(60,18,-22,-48);}
    QPointF pos(const wd::Point& p)const{
        const auto r=plot();return {r.left()+p.phase*duration_/span_*r.width(),r.bottom()-p.voltage/GuiDacFullScaleV*r.height()};
    }
    int hit(QPointF p)const{
        int best=-1;double distance=12;
        for(int i=0;i<int(points_.size());++i){
            const auto d=pos(points_[std::size_t(i)])-p;const double n=std::hypot(d.x(),d.y());
            if(n<distance){distance=n;best=i;}
        }return best;
    }
    void notify(){update();if(changed_)changed_();}
protected:
    void paintEvent(QPaintEvent*)override{
        const guitheme::Theme theme(palette().color(QPalette::Window).lightness()<128);
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.fillRect(rect(),theme.panel);
        const auto r=plot();if(r.width()<20||r.height()<20)return;
        for(int i=0;i<=6;++i){
            const double y=r.bottom()-r.height()*i/6.;
            p.setPen(QPen(i==0||i==6?theme.green():theme.border,1,Qt::DashLine));p.drawLine(QPointF(r.left(),y),QPointF(r.right(),y));
            p.setPen(theme.muted);p.drawText(QRectF(18,y-9,35,18),Qt::AlignRight|Qt::AlignVCenter,QString::number(GuiDacFullScaleV*i/6.,'f',1));
        }
        const double span=span_;
        for(int i=0;i<=5;++i){
            const double x=r.left()+r.width()*i/5.;
            p.setPen(theme.border);p.drawLine(QPointF(x,r.top()),QPointF(x,r.bottom()));
            p.setPen(theme.muted);p.drawText(QRectF(x-25,r.bottom()+5,50,18),Qt::AlignCenter,QString::number(span*i/5.,'g',4));
        }
        p.setPen(theme.ink);p.drawText(QRectF(r.left(),r.bottom()+25,r.width(),18),Qt::AlignCenter,"Time (s)");
        p.save();p.translate(10,r.center().y());p.rotate(-90);
        p.drawText(QRectF(-r.height()/2,-9,r.height(),18),Qt::AlignCenter,"Voltage (V)");p.restore();
        auto drawPoint=[&](const wd::Point& point){return pos(point);};
        p.save();p.setClipRect(r.adjusted(-7,-7,7,7));
        if(editable_){
            QPolygonF shape;
            for(std::size_t i=0;i<points_.size();++i){
                if(step_&&i)shape<<drawPoint({points_[i].phase,points_[i-1].voltage});
                shape<<drawPoint(points_[i]);
            }
            p.setPen(QPen(data_?theme.muted:theme.blue(),1.4,data_?Qt::DashLine:Qt::SolidLine));p.drawPolyline(shape);
        }
        if(data_){
            QPolygonF samples;for(const auto& s:data_->window(0,data_->duration(),std::size_t(r.width())))
                samples<<QPointF(r.left()+s.time/span*r.width(),r.bottom()-double(s.code)/65535.*r.height());
            p.setPen(QPen(theme.blue(),1.7));p.drawPolyline(samples);
        }
        if(editable_){
            for(int i=0;i<int(points_.size());++i){
                p.setPen(QPen(theme.blue(),1.6));p.setBrush(i==selected_?theme.blue():theme.panel);p.drawEllipse(drawPoint(points_[std::size_t(i)]),4.5,4.5);
            }
        }
        p.restore();
    }
    void mousePressEvent(QMouseEvent* e)override{
        if(!editable_||plot().width()<=0||plot().height()<=0)return;
        setFocus();const auto r=plot();const auto point=e->position();selected_=hit(point);
        if(e->button()==Qt::RightButton){removeSelected();update();return;}
        if(e->button()!=Qt::LeftButton)return;
        if(selected_<0&&r.contains(point)){
            const double phase=(point.x()-r.left())/r.width()*span_/duration_,v=(r.bottom()-point.y())/r.height()*GuiDacFullScaleV;
            if(wd::insertPoint(points_,phase,v,GuiDacFullScaleV)){
                selected_=hit(point);notify();
            }
        }
        dragging_=selected_>=0;update();
    }
    void mouseMoveEvent(QMouseEvent* e)override{
        if(!dragging_||!editable_||selected_<0)return;
        const auto r=plot();if(r.width()<=0||r.height()<=0)return;
        wd::movePoint(points_,std::size_t(selected_),(e->position().x()-r.left())/r.width()*span_/duration_,
            (r.bottom()-e->position().y())/r.height()*GuiDacFullScaleV,GuiDacFullScaleV);
        notify();
    }
    void mouseReleaseEvent(QMouseEvent*)override{dragging_=false;}
    void keyPressEvent(QKeyEvent* e)override{
        if(e->key()==Qt::Key_Delete||e->key()==Qt::Key_Backspace){removeSelected();return;}QWidget::keyPressEvent(e);
    }
public:
    explicit WaveformDesignCanvas(QWidget* parent=nullptr):QWidget(parent){
        setMinimumHeight(300);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);setFocusPolicy(Qt::StrongFocus);
        setAccessibleName("Waveform control points and generated samples");
    }
    const auto& points()const{return points_;}
    void onChanged(std::function<void()> f){changed_=std::move(f);}
    void setDesign(double duration,double rate,bool editable,bool step){
        duration_=span_=duration;editable_=editable;step_=step;
        try{const auto grid=wd::timing(duration,rate);span_=std::max(duration,grid.count*grid.step);}catch(const std::exception&){}
        update();
    }
    void setData(std::shared_ptr<const DdrPreviewData> data){data_=std::move(data);update();}
    void setPoints(std::vector<wd::Point> points){points_=std::move(points);selected_=-1;dragging_=false;update();}
    void setSampled(double duration){duration_=span_=duration;editable_=false;dragging_=false;update();}
    void removeSelected(){if(editable_&&selected_>=0&&wd::removePoint(points_,std::size_t(selected_))){selected_=-1;notify();}}
    void reset(){points_={{0,.3},{.25,.3},{.5,1.5},{.75,1.5},{1,.3}};selected_=-1;notify();}
};

class WaveformDesigner : public QWidget {
    WaveformDesignCanvas* canvas_;
    QComboBox *mode_,*interpolation_,*presets_;
    QDoubleSpinBox *duration_,*rate_;
    QLineEdit* expression_;
    QWidget *drawTools_,*analyticTools_,*durationCard_,*rateCard_;
    QLabel *status_,*summary_;
    QPushButton *transfer_,*save_,*export_;
    QTimer debounce_,poll_,filePoll_;
    std::uint64_t revision_=0,working_=0;
    std::shared_ptr<std::atomic<bool>> cancel_;
    struct Result {std::shared_ptr<const DdrPreviewData> data;QString error;double low=0,high=0;};
    std::future<Result> job_;
    std::shared_ptr<const DdrPreviewData> ready_,sampled_;
    struct FileResult {
        std::optional<wd::Definition> definition;
        std::shared_ptr<const DdrPreviewData> preview;
        QString message,error;
    };
    std::future<FileResult> fileJob_;
    std::shared_ptr<std::atomic<bool>> fileCancel_;
    std::function<void(std::shared_ptr<const DdrPreviewData>)> send_;
    void setReady(std::shared_ptr<const DdrPreviewData> data,double low,double high,const QString& message={}){
        ready_=std::move(data);canvas_->setData(ready_);
        const bool valid=bool(ready_);transfer_->setEnabled(valid);save_->setEnabled(valid);export_->setEnabled(valid);
        if(!valid){summary_->clear();return;}
        const auto& wave=ready_->waveform;
        summary_->setText(QString("%1 samples  |  %2 S/s  |  %3 s  |  %4 to %5 V")
            .arg(qulonglong(wave.samples.size())).arg(double(DdrDacClockHz)/wave.period,0,'g',8)
            .arg(ready_->duration(),0,'g',8).arg(low,0,'f',4).arg(high,0,'f',4));
        status_->setText(message.isEmpty()?QString("Valid DDR waveform. Rate and duration reflect FPGA clock quantization."):message);
    }
    void present(std::shared_ptr<const DdrPreviewData> data,const QString& message={}){
        const auto bounds=std::minmax_element(data->waveform.samples.begin(),data->waveform.samples.end());
        const double low=*bounds.first*GuiDacFullScaleV/65535.,high=*bounds.second*GuiDacFullScaleV/65535.;
        setReady(std::move(data),low,high,message);
    }
    void changed(){
        ++revision_;if(cancel_)cancel_->store(true);debounce_.stop();setReady(nullptr,0,0);
        const bool draw=mode_->currentIndex()==0,sampled=mode_->currentIndex()==2;
        drawTools_->setVisible(draw);analyticTools_->setVisible(mode_->currentIndex()==1);
        durationCard_->setVisible(!sampled);rateCard_->setVisible(!sampled);
        if(sampled&&sampled_){
            canvas_->setSampled(sampled_->duration());
            present(sampled_,"Sampled waveform: exact DAC codes and period.");return;
        }
        canvas_->setDesign(duration_->value(),rate_->value(),draw,interpolation_->currentIndex()==1);
        status_->setText("Preparing waveform...");debounce_.start();
    }
    wd::Definition definition()const{
        wd::Definition def;def.mode=wd::Mode(mode_->currentIndex());
        def.duration=duration_->value();def.rate=rate_->value();def.interpolation=wd::Interpolation(interpolation_->currentIndex());
        def.points=canvas_->points();def.formula=expression_->text().toStdString();
        if(def.mode==wd::Mode::Sampled){if(!sampled_)throw std::runtime_error("No sampled waveform");def.sampled=sampled_->waveform;}
        return def;
    }
    void applyDefinition(wd::Definition def,std::shared_ptr<const DdrPreviewData> preview={},const QString& message={}){
        {
            const QSignalBlocker m(mode_),d(duration_),r(rate_),i(interpolation_),e(expression_);
            if(def.mode==wd::Mode::Sampled){
                if(!preview)throw std::invalid_argument("No sampled waveform");
                sampled_=preview;
                if(mode_->count()==2)mode_->addItem("Imported samples");
            }else{
                duration_->setValue(def.duration);rate_->setValue(def.rate);
                interpolation_->setCurrentIndex(int(def.interpolation));expression_->setText(QString::fromStdString(def.formula));
                canvas_->setPoints(std::move(def.points));
            }
            mode_->setCurrentIndex(int(def.mode));
        }
        changed();
        if(preview){debounce_.stop();present(std::move(preview),message);}
    }
    void fileTask(QString message,std::function<FileResult(DdrPlayback::Cancel)> task){
        if(fileJob_.valid())return;
        fileCancel_=std::make_shared<std::atomic<bool>>(false);const auto cancel=fileCancel_;
        try{
            fileJob_=std::async(std::launch::async,[task=std::move(task),cancel]{
                try{return task([&]{return cancel->load();});}
                catch(const std::exception& e){FileResult result;result.error=QString::fromUtf8(e.what());return result;}
            });
            setEnabled(false);status_->setText(message);filePoll_.start();
        }catch(const std::exception& e){fileCancel_.reset();errorBox(this,errorString(e));}
    }
    void fileTick(){
        if(!fileJob_.valid()||fileJob_.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready)return;
        auto result=fileJob_.get();fileCancel_.reset();filePoll_.stop();setEnabled(true);
        if(!result.error.isEmpty()){
            status_->setText("File operation failed; current waveform unchanged.");errorBox(this,result.error);return;
        }
        if(result.definition)applyDefinition(std::move(*result.definition),std::move(result.preview),result.message);
        else status_->setText(result.message);
    }
    QString savePath(const QString& title,const QString& filter,const QString& suffix){
        QFileDialog dialog(this,title);dialog.setAcceptMode(QFileDialog::AcceptSave);
        dialog.setFileMode(QFileDialog::AnyFile);dialog.setNameFilter(filter);dialog.setDefaultSuffix(suffix);
        return dialog.exec()==QDialog::Accepted&&!dialog.selectedFiles().isEmpty()?dialog.selectedFiles().front():QString();
    }
    void openDefinition(){
        const auto path=QFileDialog::getOpenFileName(this,"Load waveform definition",{},"Waveform definition (*.xu5wave.json *.json)");
        if(path.isEmpty())return;
        fileTask("Loading waveform...",[path](auto cancel){
            FileResult result;auto def=wd::loadDefinition(path,GuiDacFullScaleV);
            result.preview=std::make_shared<DdrPreviewData>(wd::prepare(def,GuiDacFullScaleV,cancel),cancel);
            result.definition=std::move(def);result.message="Waveform definition loaded.";return result;
        });
    }
    void writeDefinition(){
        if(!ready_)return;
        const auto path=savePath("Save waveform definition","Waveform definition (*.xu5wave.json)","xu5wave.json");
        if(path.isEmpty())return;
        auto def=definition();
        fileTask("Saving waveform...",[path,def=std::move(def)](auto){
            wd::saveDefinition(path,def,GuiDacFullScaleV);FileResult result;result.message="Waveform definition saved.";return result;
        });
    }
    void openCsv(){
        const auto path=QFileDialog::getOpenFileName(this,"Import waveform CSV",{},"Waveform CSV (*.csv)");
        if(path.isEmpty())return;
        const double rate=rate_->value();
        fileTask("Importing CSV...",[path,rate](auto cancel){
            FileResult result;wd::Definition def;def.mode=wd::Mode::Sampled;bool resampled=false;
            auto data=wd::importCsv(std::filesystem::u8path(path.toUtf8().constData()),GuiDacFullScaleV,rate,resampled,cancel);
            result.preview=std::make_shared<DdrPreviewData>(std::move(data),cancel);
            result.definition=std::move(def);
            result.message=resampled?"Irregular CSV resampled at the requested rate (see actual rate above).":"CSV imported at its native rate (quantized to FPGA clock).";
            return result;
        });
    }
    void writeCsv(){
        if(!ready_)return;
        const auto path=savePath("Export waveform CSV","Waveform CSV (*.csv)","csv");
        if(path.isEmpty())return;
        const auto data=ready_;
        fileTask("Exporting CSV...",[path,data](auto cancel){
            wd::exportCsv(path,data->waveform,GuiDacFullScaleV,cancel);
            FileResult result;result.message="Waveform CSV exported.";return result;
        });
    }
    void launch(){
        if(job_.valid())return;
        const auto duration=duration_->value(),rate=rate_->value();const auto points=canvas_->points();
        const auto interpolation=wd::Interpolation(interpolation_->currentIndex());
        const auto formula=mode_->currentIndex()==1?std::optional<std::string>(expression_->text().toStdString()):std::nullopt;
        cancel_=std::make_shared<std::atomic<bool>>(false);const auto cancel=cancel_;working_=revision_;
        try{job_=std::async(std::launch::async,[duration,rate,points,interpolation,formula,cancel](){
            Result result;
            try{
                const auto cancelled=[&]{return cancel->load();};
                auto prepared=wd::generate(duration,rate,GuiDacFullScaleV,points,interpolation,formula,cancelled);
                const auto bounds=std::minmax_element(prepared.samples.begin(),prepared.samples.end());
                result.low=*bounds.first*GuiDacFullScaleV/65535.;result.high=*bounds.second*GuiDacFullScaleV/65535.;
                result.data=std::make_shared<DdrPreviewData>(std::move(prepared),cancelled);
            }catch(const std::exception& e){result.error=QString::fromUtf8(e.what());}
            return result;
        });
        poll_.start();}catch(const std::exception& e){cancel_.reset();status_->setText(errorString(e));}
    }
    void tick(){
        if(!job_.valid()||job_.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready)return;
        auto result=job_.get();cancel_.reset();poll_.stop();
        if(working_!=revision_){if(!debounce_.isActive()&&!ready_)launch();return;}
        setReady(std::move(result.data),result.low,result.high);
        if(!ready_)status_->setText(result.error);
    }
public:
    explicit WaveformDesigner(std::function<void(std::shared_ptr<const DdrPreviewData>)> send,QWidget* parent=nullptr)
        :QWidget(parent),send_(std::move(send)){
        auto* layout=new QVBoxLayout(this);layout->setContentsMargins(12,10,12,10);layout->setSpacing(10);
        layout->addWidget(visualLabel("Waveform Designer","title"));
        auto* files=new QHBoxLayout;
        presets_=new QComboBox;presets_->setObjectName("waveformPresets");presets_->addItem("Choose preset...");
        for(const auto name:wd::PresetNames)presets_->addItem(QString::fromUtf8(name.data(),qsizetype(name.size())));
        files->addWidget(presets_);
        files->addWidget(btn("Load definition",this,[this]{openDefinition();}));
        save_=btn("Save definition",this,[this]{writeDefinition();});files->addWidget(save_);
        auto* import=btn("Import CSV",this,[this]{openCsv();});
        import->setToolTip("Uniform CSV uses native rate; irregular timestamps use the last requested designer rate.");
        files->addWidget(import);
        export_=btn("Export CSV",this,[this]{writeCsv();});files->addWidget(export_);
        files->addStretch();layout->addLayout(files);

        auto* settings=visualPanel();auto* form=new QGridLayout(settings);
        mode_=new QComboBox;mode_->setObjectName("waveformDesignMode");mode_->addItems({"Control points","Analytical expression"});
        duration_=dbl(1,.000001,3600,6);duration_->setSuffix(" s");
        rate_=dbl(1000,.023284,625000,6);rate_->setSuffix(" S/s");rate_->setSingleStep(100);
        form->addWidget(fieldCard("Creation mode",mode_),0,0);
        durationCard_=fieldCard("Duration",duration_);form->addWidget(durationCard_,0,1);
        rateCard_=fieldCard("Requested sample rate",rate_);form->addWidget(rateCard_,0,2);
        for(int i=0;i<3;++i)form->setColumnStretch(i,1);
        layout->addWidget(settings);
        drawTools_=new QWidget;auto* drawRow=new QHBoxLayout(drawTools_);drawRow->setContentsMargins(0,0,0,0);
        interpolation_=new QComboBox;interpolation_->addItems({"Linear","Step"});
        drawRow->addWidget(visualLabel("Interpolation","muted"));drawRow->addWidget(interpolation_);
        drawRow->addWidget(btn("Delete point",this,[this]{canvas_->removeSelected();}));
        drawRow->addWidget(btn("Reset points",this,[this]{canvas_->reset();}));drawRow->addStretch();
        auto* hint=visualLabel("Click to add, drag to move, right-click to remove.","muted");hint->setWordWrap(true);
        drawRow->addWidget(hint,1);layout->addWidget(drawTools_);
        analyticTools_=new QWidget;auto* analytic=new QVBoxLayout(analyticTools_);analytic->setContentsMargins(0,0,0,0);
        expression_=new QLineEdit("0.9 + 0.6*sin(2*pi*2*t)");expression_->setMaxLength(512);expression_->setObjectName("waveformExpression");
        analytic->addWidget(fieldCard("V(t)",expression_));
        auto* help=visualLabel("t in seconds; pi, e, + - * / ^, sin, cos, tan, exp, log, sqrt, abs, floor, ceil, min, max, mod, pow.","muted");help->setWordWrap(true);
        analytic->addWidget(help);layout->addWidget(analyticTools_);
        canvas_=new WaveformDesignCanvas;layout->addWidget(canvas_,1);
        summary_=visualLabel("","heading");summary_->setWordWrap(true);layout->addWidget(summary_);
        auto* bottom=new QHBoxLayout;status_=visualLabel("","muted");status_->setObjectName("waveformDesignStatus");status_->setWordWrap(true);bottom->addWidget(status_,1);
        transfer_=visualButton(btn("Use in DAC Scheduler",this,[this]{
            if(!ready_)return;
            try{send_(ready_);}catch(const std::exception& e){errorBox(this,errorString(e));}
        }),"primary");transfer_->setObjectName("useDesignedWaveform");bottom->addWidget(transfer_);layout->addLayout(bottom);
        debounce_.setSingleShot(true);debounce_.setInterval(160);poll_.setInterval(35);filePoll_.setInterval(40);
        connect(&filePoll_,&QTimer::timeout,this,[this]{fileTick();});
        connect(presets_,QOverload<int>::of(&QComboBox::activated),this,[this](int index){
            if(index<=0)return;
            const QSignalBlocker block(presets_);presets_->setCurrentIndex(0);
            applyDefinition(wd::preset(std::size_t(index-1)));
        });
        connect(&debounce_,&QTimer::timeout,this,[this]{launch();});connect(&poll_,&QTimer::timeout,this,[this]{tick();});
        for(auto* spin:{duration_,rate_})connect(spin,QOverload<double>::of(&QDoubleSpinBox::valueChanged),this,[this](double){changed();});
        for(auto* combo:{mode_,interpolation_})connect(combo,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this](int){changed();});
        connect(expression_,&QLineEdit::textChanged,this,[this]{changed();});canvas_->onChanged([this]{changed();});
        changed();
    }
    ~WaveformDesigner()override{
        if(cancel_)cancel_->store(true);
        if(fileCancel_)fileCancel_->store(true);
        if(job_.valid())job_.wait();
        if(fileJob_.valid())fileJob_.wait();
    }
};
} // namespace xu5gui
