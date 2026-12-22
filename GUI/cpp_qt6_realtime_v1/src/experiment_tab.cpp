#include "main_window.hpp"
#include "trace_widget.hpp"

namespace xu5gui {
QWidget* MercuryGui::buildExperiment(){
    auto* scroll=new QScrollArea;scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* page=new QWidget;auto* layout=new QVBoxLayout(page);
    layout->setContentsMargins(8,5,8,5);layout->setSpacing(8);
    auto* header=visualPanel();auto* head=new QHBoxLayout(header);
    head->setContentsMargins(12,8,12,8);head->setSpacing(8);
    auto* titles=new QVBoxLayout;titles->setSpacing(2);
    titles->addWidget(visualLabel("Experiment","title"));
    auto* intro=visualLabel("Chip programming, stimulation and unified acquisition","muted");
    intro->setWordWrap(true);titles->addWidget(intro);head->addLayout(titles,1);
    experimentReady_=visualLabel("Not ready","muted");head->addWidget(experimentReady_);
    experimentStart_=visualButton(btn("Start experiment",page,[this](){startExperiment();}),"primary");
    head->addWidget(experimentStart_);layout->addWidget(header);
    auto* configRow=new QHBoxLayout;configRow->setSpacing(6);
    configRow->addWidget(btn("Load config",page,[this](){loadExperimentConfig();}));
    configRow->addWidget(btn("Save config",page,[this](){saveExperimentConfig();}));
    configRow->addStretch();layout->addLayout(configRow);

    auto* workspace=new QGridLayout;workspace->setSpacing(8);
    workspace->setColumnStretch(0,1);workspace->setColumnStretch(1,1);
    auto card=[&](const QString& name,std::size_t index,int row,int col){
        auto* panel=new QFrame;panel->setObjectName("experimentCard");experimentCards_[index]=panel;
        auto* box=new QVBoxLayout(panel);box->setContentsMargins(10,8,10,8);box->setSpacing(6);
        box->addWidget(visualLabel(name,"heading"));workspace->addWidget(panel,row,col);return box;
    };
    auto* chip=card("Chip configuration",0,0,0);
    experimentProgram_=new guitheme::ChannelToggle("Program current working configuration");experimentProgram_->setChecked(true);
    chip->addWidget(experimentProgram_);
    experimentChipSummary_=visualLabel("Current working programming chain","muted");
    experimentChipSummary_->setWordWrap(true);chip->addWidget(experimentChipSummary_);
    chip->addWidget(btn("Open programming chain",page,[this](){tabs_->setCurrentIndex(1);}),0,Qt::AlignLeft);
    chip->addStretch();
    auto* dac=card("Stimulation",1,0,1);
    experimentDacSummary_=visualLabel("Current DAC settings","heading");
    experimentDacSummary_->setWordWrap(true);dac->addWidget(experimentDacSummary_);
    auto* dacNote=visualLabel("Arm only | Reset phase | Start after acquisition is ready","muted");
    dacNote->setWordWrap(true);dac->addWidget(dacNote);
    dac->addWidget(btn("Open DAC settings",page,[this](){tabs_->setCurrentIndex(2);}),0,Qt::AlignLeft);
    dac->addStretch();

    auto* acquisition=card("Acquisition",2,1,0);
    auto* metrics=new QHBoxLayout;metrics->setSpacing(6);
    auto metric=[&](const QString& title,QLabel*& value){
        auto* panel=visualPanel();auto* box=new QVBoxLayout(panel);
        box->setContentsMargins(8,5,8,5);box->setSpacing(2);
        value=visualLabel("0","title");box->addWidget(value);box->addWidget(visualLabel(title,"muted"));
        metrics->addWidget(panel,1);
    };
    metric("ADC signals",experimentAdcCount_);metric("AER addresses",experimentAerCount_);
    acquisition->addLayout(metrics);
    experimentSelectionSummary_=visualLabel("No signals selected","muted");
    experimentSelectionSummary_->setWordWrap(true);acquisition->addWidget(experimentSelectionSummary_);
    auto* choose=btn("Select ADC / PAER signals",page,[this](){
        try{if(chooseRecordingSelection(experimentSelection_,true))refreshExperimentSetup();}
        catch(const std::exception& e){errorBox(this,errorString(e));}
    });
    acquisition->addWidget(choose,0,Qt::AlignLeft);
    acquisition->addStretch();

    auto* timing=card("Experiment timing",3,1,1);
    auto* fields=new QGridLayout;fields->setSpacing(6);
    fields->setColumnStretch(0,1);fields->setColumnStretch(1,1);
    auto duration=[&](const char* title,int value,int minimum,int index){
        auto* spin=new guitheme::NoWheelSpinBox;spin->setRange(minimum,3600000);
        spin->setValue(value);spin->setSuffix(" ms");
        fields->addWidget(fieldCard(title,spin),index/2,index%2);
        connect(spin,QOverload<int>::of(&QSpinBox::valueChanged),this,[this](int){refreshExperimentSetup();});
        return spin;
    };
    experimentSettle_=duration("Chip stabilization",1000,0,0);
    experimentPre_=duration("Baseline",500,0,1);
    experimentStim_=duration("Stimulation",5000,100,2);
    experimentPost_=duration("Recovery",500,100,3);
    timing->addLayout(fields);
    experimentDuration_=visualLabel("","muted");experimentDuration_->setWordWrap(true);timing->addWidget(experimentDuration_);
    connect(experimentProgram_,&QPushButton::toggled,experimentSettle_,&QWidget::setEnabled);
    connect(experimentProgram_,&QPushButton::toggled,this,[this](bool){refreshExperimentSetup();});
    layout->addLayout(workspace);

    auto* preview=new QGroupBox("Waveform preview");auto* previewLayout=new QVBoxLayout(preview);
    previewLayout->setSpacing(5);
    auto* toolbar=new QHBoxLayout;toolbar->addStretch();
    toolbar->addWidget(btn("Refit zoom",page,[this](){experimentWaveform_->resetZoom();}));
    previewLayout->addLayout(toolbar);
    experimentWaveform_=new TraceWidget;experimentWaveform_->setMinimumHeight(190);
    previewLayout->addWidget(experimentWaveform_,1);layout->addWidget(preview,1);

    auto* run=visualPanel();auto* runLayout=new QVBoxLayout(run);
    runLayout->setContentsMargins(10,7,10,7);runLayout->setSpacing(6);
    auto* runHeader=new QHBoxLayout;runHeader->addWidget(visualLabel("Execution","heading"));
    experimentPhase_=visualLabel("Idle","muted");experimentPhase_->setWordWrap(true);runHeader->addWidget(experimentPhase_,1);
    runHeader->addWidget(btn("Open Recording tab",page,[this](){if(recordingTab_>=0)tabs_->setCurrentIndex(recordingTab_);}));
    runLayout->addLayout(runHeader);
    auto* stages=new QHBoxLayout;stages->setSpacing(5);
    const std::array<const char*,5> names{{"Preparation","Baseline","Stimulation","Recovery","Finalize"}};
    for(std::size_t i=0;i<names.size();++i){
        experimentStages_[i]=visualLabel(QString::fromLatin1(names[i]),"muted");
        experimentStages_[i]->setAlignment(Qt::AlignCenter);
        stages->addWidget(experimentStages_[i],1);
    }
    runLayout->addLayout(stages);
    auto* runMetrics=new QHBoxLayout;runMetrics->setSpacing(8);
    experimentCounts_=visualLabel("No experiment recording","muted");runMetrics->addWidget(experimentCounts_,1);
    experimentRecordingTime_=visualLabel("Recorded: 0.000 s","muted");runMetrics->addWidget(experimentRecordingTime_);
    runLayout->addLayout(runMetrics);
    experimentOutput_=visualLabel("Choose an output file when starting.","muted");
    experimentOutput_->setWordWrap(true);runLayout->addWidget(experimentOutput_);
    auto* limit=visualLabel("Host timing | DAC state verified by register readback; transition timestamps are approximate.","muted");
    limit->setWordWrap(true);runLayout->addWidget(limit);
    layout->addWidget(run);scroll->setWidget(page);
    refreshExperimentSetup();styleExperiment();return scroll;
}
void MercuryGui::styleExperiment(){
    if(!experimentReady_||!experimentStages_[0])return;
    const guitheme::Theme theme(QApplication::palette().color(QPalette::Window).lightness()<128);
    const std::array<QColor,4> accents{{circuitColor("SA",theme.dark),theme.blue(),theme.green(),theme.orange()}};
    for(std::size_t i=0;i<experimentCards_.size();++i)
        if(experimentCards_[i])experimentCards_[i]->setStyleSheet(accentPanelStyle("experimentCard",theme,accents[i],true));
    experimentAdcCount_->setStyleSheet(QString("color:%1;").arg(theme.blue().name()));
    experimentAerCount_->setStyleSheet(QString("color:%1;").arg(theme.green().name()));
    if(!session_.experimentRunning())refreshExperimentSetup();
    updateExperimentPhase(experimentUiPhase_,experimentPhase_->text());
}
void MercuryGui::updateExperimentPhase(ExperimentPhase phase,const QString& detail){
    if(!experimentPhase_)return;
    experimentUiPhase_=phase;
    if(experimentPhase_->text()!=detail)experimentPhase_->setText(detail);
    const guitheme::Theme theme(QApplication::palette().color(QPalette::Window).lightness()<128);
    const auto accent=phase==ExperimentPhase::Failed?theme.red():phase==ExperimentPhase::Completed?theme.green():
        phase==ExperimentPhase::Idle?theme.muted:theme.blue();
    const auto phaseStyle=accentPillStyle(theme,accent);
    if(experimentPhase_->styleSheet()!=phaseStyle)experimentPhase_->setStyleSheet(phaseStyle);
    int current=-1;
    switch(phase){
    case ExperimentPhase::Checking:case ExperimentPhase::Programming:case ExperimentPhase::Stabilizing:
    case ExperimentPhase::Arming:case ExperimentPhase::Acquisition:current=0;break;
    case ExperimentPhase::Baseline:current=1;break;
    case ExperimentPhase::Starting:case ExperimentPhase::Stimulating:case ExperimentPhase::Stopping:current=2;break;
    case ExperimentPhase::Recovery:current=3;break;
    case ExperimentPhase::Finalizing:current=4;break;
    case ExperimentPhase::Completed:current=5;break;
    default:break;
    }
    for(std::size_t i=0;i<experimentStages_.size();++i){
        if(!experimentStages_[i])continue;
        const auto color=int(i)<current?theme.green():int(i)==current?theme.blue():theme.muted;
        const auto style=accentPillStyle(theme,color);
        if(experimentStages_[i]->styleSheet()!=style)experimentStages_[i]->setStyleSheet(style);
    }
}
void MercuryGui::refreshExperimentSetup(){
    if(!experimentDuration_||session_.experimentRunning())return;
    auto setText=[](QLabel* label,const QString& text){if(label->text()!=text)label->setText(text);};
    bool validChip=true,validDac=true;
    if(experimentProgram_->isChecked()){
        try{const auto bits=chipEditor_->programmingBits();
            setText(experimentChipSummary_,QString("%1 bits | Current edits included | Latch and marker verification required").arg(qulonglong(bits.size())));
        }catch(const std::exception&){validChip=false;setText(experimentChipSummary_,"No valid programming configuration loaded");}
    }else setText(experimentChipSummary_,"Programming skipped; physical configuration is not verified for this experiment.");
    try{
        auto config=dacConfig();config.armOnly=true;config.autoStart=false;config.resetPhase=true;
        const auto preview=system_.previewDac(config);
        const auto step=preview.period/config.clockHz;
        const auto frequency=1./(step*config.samples);
        setText(experimentDacSummary_,QString("%1 / %2 | %3\n%4 Hz | %5 V amplitude | %6 V offset | %7 samples")
            .arg(QString("DAC%1").arg(config.dac),QString(QChar(char('A'+config.channel))),dacWave_->currentText())
            .arg(frequency,0,'g',6).arg(config.amplitudeV).arg(config.offsetV).arg(config.samples));
        if(experimentWaveform_&&(preview.samples!=experimentPreviewSamples_||step!=experimentPreviewStep_||
           config.fullScaleV!=experimentPreviewScale_)){
            std::vector<QPointF> points;points.reserve(preview.samples.size());
            for(std::size_t i=0;i<preview.samples.size();++i)
                points.emplace_back(double(i)*step,double(preview.samples[i])*config.fullScaleV/65535.);
            experimentWaveform_->setXY(std::move(points),config.fullScaleV,"One programmed DAC cycle","Waveform time (s)");
            experimentWaveform_->resetZoom();
            experimentPreviewSamples_=preview.samples;experimentPreviewStep_=step;experimentPreviewScale_=config.fullScaleV;
        }
    }catch(const std::exception& e){
        validDac=false;setText(experimentDacSummary_,"DAC selection: "+errorString(e));
        if(experimentWaveform_&&!experimentPreviewSamples_.empty()){experimentWaveform_->clear();experimentPreviewSamples_.clear();}
    }
    int adcCount=0;QStringList names;
    for(const auto& sig:AdcSignals)if(experimentSelection_.adcChannels[sig.adc-1]&(1u<<(sig.channel-1))){
        ++adcCount;if(names.size()<6)names<<shortSignalName(sig);
    }
    setText(experimentAdcCount_,QString::number(adcCount));
    setText(experimentAerCount_,QString::number(qulonglong(experimentSelection_.aerAddresses.count())));
    QString detail=names.isEmpty()?(experimentSelection_.empty()?QString("No signals selected"):QString("AER-only acquisition")):
        names.join(", ")+(adcCount>6?" ...":"");
    if(importedExperiment_){
        QStringList scales;
        for(double v:importedExperiment_->scale)scales<< (v>0?QString::number(v,'g',6):QString("unknown"));
        detail+="\nImported ADC full scales (V): "+scales.join(", ");
    }
    setText(experimentSelectionSummary_,detail);
    const auto recorded=experimentPre_->value()+experimentStim_->value()+experimentPost_->value();
    const auto total=recorded+(experimentProgram_->isChecked()?experimentSettle_->value():0);
    setText(experimentDuration_,QString("Nominal recording: %1 s | Experiment: %2 s + setup")
        .arg(recorded/1000.,0,'f',3).arg(total/1000.,0,'f',3));
    const auto c=system_.status();const auto s=system_.unifiedRecordingStatus();
    const bool ready=c.udp&&c.phase==ConnectionPhase::Connected&&
        s.phase!=UnifiedRecordingPhase::Recording&&s.phase!=UnifiedRecordingPhase::Finalizing;
    const bool dacBusy=dacControl_.busy();
    const bool ddrReserved=system_.ddrReservedMask()!=0;
    const bool startReady=ready&&validChip&&validDac&&!experimentSelection_.empty()&&!dacBusy&&!ddrReserved;
    experimentStart_->setEnabled(startReady);
    const QString reason=!ready?"Verified UDP and idle recorder required":
        dacBusy?"Wait for DAC commands to finish":ddrReserved?"Stop/release DDR waveforms before legacy experiment":experimentSelection_.empty()?"Select ADC or PAER signals first":
        !validChip||!validDac?"Check chip and DAC settings":"Choose output file and start";
    experimentStart_->setToolTip(reason);
    setText(experimentReady_,startReady?"Ready":!ready?"Connection / recorder":dacBusy?"DAC commands pending":ddrReserved?"DDR reserved":!validChip||!validDac?"Check configuration":"Select signals");
    experimentReady_->setToolTip(reason);
    const guitheme::Theme theme(QApplication::palette().color(QPalette::Window).lightness()<128);
    const auto readyStyle=accentPillStyle(theme,startReady?theme.green():theme.orange());
    if(experimentReady_->styleSheet()!=readyStyle)experimentReady_->setStyleSheet(readyStyle);
}
ExperimentFile MercuryGui::currentExperimentFile()const{
    ExperimentFile e;
    if(importedExperiment_){
        e.name=importedExperiment_->name;e.prefix=importedExperiment_->prefix;
        e.outputDirectory=importedExperiment_->outputDirectory;e.scale=importedExperiment_->scale;
    }else e.scale.fill(fullScale());
    auto& p=e.plan;p.selection=experimentSelection_;p.selection.validate();
    p.program=experimentProgram_->isChecked();
    if(p.program){p.bits=chipEditor_->programmingBits();p.chipConfiguration=chipEditor_->configurationSnapshot();}
    p.dac=dacConfig();p.dac.autoStart=false;p.dac.armOnly=true;p.dac.resetPhase=true;
    (void)system_.previewDac(p.dac);
    p.settleMs=experimentSettle_->value();p.preMs=experimentPre_->value();
    p.stimMs=experimentStim_->value();p.postMs=experimentPost_->value();
    p.adcFullScale=e.scale;return e;
}
void MercuryGui::loadExperimentConfig(){
    try{
        if(session_.experimentRunning()||dacControl_.busy())
            throw std::runtime_error("Wait for active experiment or DAC commands");
        const auto filename=QFileDialog::getOpenFileName(this,"Load experiment configuration",{},"Experiment JSON (*.json)");
        if(filename.isEmpty())return;
        auto e=ExperimentFile::load(experimentjson::path(filename));
        const auto& d=e.plan.dac;
        // Reject values the existing editor cannot represent instead of
        // silently changing the requested physical experiment.
        auto representable=[](const QDoubleSpinBox* box,double v){
            const double factor=std::pow(10.,box->decimals());
            return v>=box->minimum()&&v<=box->maximum()&&
                std::abs(std::round(v*factor)/factor-v)<=1e-12*std::max(1.,std::abs(v));
        };
        if(d.fullScaleV!=GuiDacFullScaleV)
            throw std::invalid_argument("Experiment DAC full_scale_v must be 1.8 V in this GUI");
        if(!representable(dacFreq_,d.frequencyHz)||!representable(dacAmp_,d.amplitudeV)||!representable(dacOffset_,d.offsetV)||
           !representable(dacDuty_,d.dutyPct))
            throw std::invalid_argument("DAC values exceed the GUI field precision; use the CLI or adjust the configuration");
        if(e.plan.program){
            const bool loaded=e.chipDirectory.empty()
                ?chipEditor_->loadConfiguration(e.plan.chipConfiguration,std::filesystem::absolute(experimentjson::path(filename)))
                :chipEditor_->loadConfiguration(e.chipDirectory);
            if(!loaded)return;
        }
        // This experiment format describes BRAM stimulation. Never load a
        // recipe into a hidden editor while a DDR waveform is selected.
        {const QSignalBlocker engineBlock(dacEngine_);dacEngine_->setCurrentIndex(0);}
        selectDacMode(DacMode::Periodic);
        setDacSelection(std::uint32_t(1)<<(8*(d.dac-1)+d.channel));
        {
            const QSignalBlocker b1(dacWave_),b2(dacSamples_),b3(dacFreq_),b4(dacAmp_),b5(dacDuty_),b6(dacReset_),b7(dacOffset_);
            dacWave_->setCurrentIndex(int(d.waveform));dacSamples_->setValue(d.samples);
            dacFreq_->setValue(d.frequencyHz);dacAmp_->setValue(d.amplitudeV);dacOffset_->setValue(d.offsetV);
            dacDuty_->setValue(d.dutyPct);dacReset_->setChecked(true);
        }
        experimentSelection_=e.plan.selection;
        experimentProgram_->setChecked(e.plan.program);experimentSettle_->setValue(e.plan.settleMs);
        experimentPre_->setValue(e.plan.preMs);experimentStim_->setValue(e.plan.stimMs);experimentPost_->setValue(e.plan.postMs);
        importedExperiment_=std::move(e);
        refreshDac();refreshExperimentSetup();
        experimentOutput_->setText("Loaded configuration: "+filename+" | Output: "+experimentjson::qpath(importedExperiment_->outputDirectory));
    }catch(const std::exception& e){errorBox(this,errorString(e));}
}
void MercuryGui::saveExperimentConfig(){
    try{
        if(session_.experimentRunning())return;
        auto e=currentExperimentFile();
        const auto filename=QFileDialog::getSaveFileName(this,"Save experiment configuration","experiment.json","Experiment JSON (*.json)");
        if(filename.isEmpty())return;
        const auto dest=std::filesystem::absolute(experimentjson::path(filename));
        if(std::filesystem::exists(dest))throw std::runtime_error("Choose a new experiment JSON file; existing recipes are not overwritten");
        if(e.outputDirectory.empty())e.outputDirectory=dest.parent_path()/"results";
        std::error_code ec;
        const auto rel=std::filesystem::relative(e.outputDirectory,dest.parent_path(),ec);
        const auto outputRef=experimentjson::qpath(ec||rel.empty()?e.outputDirectory:rel);
        experimentjson::write(dest,e.json(outputRef));
        experimentOutput_->setText("Saved experiment configuration: "+filename);
    }catch(const std::exception& e){errorBox(this,errorString(e));}
}
void MercuryGui::startExperiment(){
    try{
        if(session_.experimentRunning())return;
        session_.validateExperimentStart();
        auto e=currentExperimentFile();
        if(!e.outputDirectory.empty())std::filesystem::create_directories(e.outputDirectory);
        const auto filename=QFileDialog::getSaveFileName(this,"Save experiment",
            experimentjson::qpath(e.newOutput()),"Signal recording (*.xu5sig)");
        if(filename.isEmpty())return;
        e.plan.path=experimentjson::path(filename);
        e.plan.requestedProtocol=e.json(experimentjson::qpath(e.plan.path.parent_path()));
        runExperiment(std::move(e.plan),e.scale);
    }catch(const std::exception& e){errorBox(this,errorString(e));}
    refreshExperimentSetup();refreshRecording();refreshSignalDashboard();
}
void MercuryGui::runExperiment(ExperimentPlan plan,const std::array<double,4>& scale){
    const auto path=plan.path;
    // Modal progress prevents manual programming/DAC/ADC commands while
    // the existing Qt event loop and live preview continue to run.
    class Progress final:public QDialog{
    public:
        std::function<void()> cancel;
        explicit Progress(QWidget* parent):QDialog(parent){}
        void reject()override{if(cancel)cancel();}
    } progress(this);
    progress.setWindowTitle("Running experiment");progress.setMinimumWidth(420);
    auto* layout=new QVBoxLayout(&progress);
    auto* phase=new QLabel;phase->setWordWrap(true);layout->addWidget(phase);
    auto* counts=new QLabel;layout->addWidget(counts);
    auto* stop=visualButton(btn("Abort experiment",&progress,[&](){progress.reject();}),"danger");layout->addWidget(stop);
    progress.cancel=[&](){session_.abortExperiment();stop->setEnabled(false);};
    session_.startExperiment(std::move(plan),scale,true);
    const auto& controller=session_.experiment();
    updateDacSelection(false);experimentStart_->setEnabled(false);
    experimentOutput_->setText(QString::fromUtf8(path.u8string().c_str()));
    updateExperimentPhase(controller.phase(),QString::fromUtf8(controller.label()));
    experimentCounts_->setText("Waiting for experiment recording");
    experimentRecordingTime_->setText("Recorded: 0.000 s");
    experimentReady_->setText("Running");
    experimentReady_->setStyleSheet(accentPillStyle(guitheme::Theme(QApplication::palette().color(QPalette::Window).lightness()<128),
        guitheme::Theme(QApplication::palette().color(QPalette::Window).lightness()<128).blue()));
    QTimer timer;timer.setTimerType(Qt::PreciseTimer);timer.setInterval(10);
    connect(&timer,&QTimer::timeout,&progress,[&](){
        phase->setText(QString::fromUtf8(controller.label()));
        const auto s=system_.unifiedRecordingStatus();
        const auto current=controller.phase();
        const bool hasRecording=current>=ExperimentPhase::Acquisition&&s.writer.path==path.u8string();
        counts->setText(hasRecording?QString("%1 ADC / %2 AER samples accepted").arg(qulonglong(s.adcSamplesAccepted)).arg(qulonglong(s.aerEventsAccepted)):QString("Waiting for experiment recording"));
        updateExperimentPhase(current,phase->text());
        if(experimentCounts_->text()!=counts->text())experimentCounts_->setText(counts->text());
        const auto time=QString("Recorded: %1 s").arg(hasRecording?s.writer.elapsedMs/1000.:0.,0,'f',3);
        if(experimentRecordingTime_->text()!=time)experimentRecordingTime_->setText(time);
        if(controller.done())progress.accept();
    });
    if(experimentTab_>=0)tabs_->setCurrentIndex(experimentTab_);
    timer.start();progress.exec();timer.stop();
    if(!controller.done())session_.shutdownExperiment();
    updateExperimentPhase(controller.phase(),QString::fromUtf8(controller.label())+
        (controller.error().empty()?QString():QString(" | ")+QString::fromStdString(controller.error())));
    refreshRecording();
    if(!controller.error().empty())errorBox(this,QString::fromStdString(controller.error()));
}
} // namespace xu5gui
