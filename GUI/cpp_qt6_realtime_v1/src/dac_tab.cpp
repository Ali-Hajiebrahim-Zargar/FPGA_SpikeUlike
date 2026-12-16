#include "main_window.hpp"
#include "trace_widget.hpp"
#include "ddr_samples.hpp"

namespace xu5gui {
QWidget* MercuryGui::buildDac(){
    auto* scroll=new QScrollArea;scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    auto* tab=new QWidget;auto* layout=new QVBoxLayout(tab);scroll->setWidget(tab);
    layout->setContentsMargins(12,10,12,10);layout->setSpacing(12);
    // The scroll content must grow to fit expanded sections rather than compress them.
    layout->setSizeConstraint(QLayout::SetMinimumSize);
    layout->addWidget(visualLabel("DAC waveform generator","title"));
    layout->addWidget(visualLabel("DAC8568 | Select outputs in the FPGA scheduler","muted"));
    auto* activity=visualPanel();auto* activityLayout=new QVBoxLayout(activity);
    activityLayout->setContentsMargins(10,8,10,8);activityLayout->setSpacing(6);
    auto* head=new QHBoxLayout;head->addWidget(visualLabel("FPGA scheduler activity","heading"),1);
    dacActivitySummary_=visualLabel("Hardware activity unknown","muted");head->addWidget(dacActivitySummary_);
    activityLayout->addLayout(head);
    auto* activityGrid=new QGridLayout;activityGrid->setSpacing(4);
    for(int ch=0;ch<8;++ch){
        auto* label=visualLabel(QString(QChar(char('A'+ch))),"muted");label->setAlignment(Qt::AlignCenter);
        activityGrid->addWidget(label,0,ch+1);activityGrid->setColumnStretch(ch+1,1);
    }
    for(int d=0;d<4;++d){
        dacRowSelectors_[d]=btn(QString("DAC %1").arg(d+1),tab,[this,d](){
            setDacSelection(dacToggleChip(dacSelection(),unsigned(d)));
        });
        activityGrid->addWidget(dacRowSelectors_[d],d+1,0);
        for(int ch=0;ch<8;++ch){
            auto* cell=new guitheme::ChannelToggle("Unknown");dacActivity_[8*d+ch]=cell;
            cell->setMinimumWidth(54);cell->setAccessibleName(QString("DAC %1 channel %2").arg(d+1).arg(QChar(char('A'+ch))));
            activityGrid->addWidget(cell,d+1,ch+1);
            connect(cell,&QPushButton::toggled,this,[this](bool){updateDacSelection(true);});
        }
    }
    activityLayout->addLayout(activityGrid);
    auto* selectionRow=new QHBoxLayout;selectionRow->setSpacing(5);
    dacSelectAll_=btn("Select all",tab,[this](){setDacSelection(0xffffffffu);});selectionRow->addWidget(dacSelectAll_);
    dacSelectActive_=btn("Select active",tab,[this](){
        const auto m=dacControl_.activity();if(m.dac)setDacSelection(*m.dac);
    });selectionRow->addWidget(dacSelectActive_);
    dacClearSelection_=btn("Clear",tab,[this](){setDacSelection(0);});selectionRow->addWidget(dacClearSelection_);
    dacSelectionSummary_=visualLabel("No channels selected","muted");dacSelectionSummary_->setWordWrap(true);
    selectionRow->addWidget(dacSelectionSummary_,1);activityLayout->addLayout(selectionRow);
    auto* legend=visualLabel("Green: active | Grey: inactive | Blue outline: selected | Orange: pending / unknown | Red: unconfirmed","muted");
    legend->setWordWrap(true);activityLayout->addWidget(legend);
    auto* actions=new QHBoxLayout;actions->setSpacing(5);actions->addStretch();
    dacStartSelected_=visualButton(btn("Start selected",tab,[this](){startSelectedDacs();}),"primary");
    dacStopSelected_=visualButton(btn("Stop / zero selected",tab,[this](){stopDacs(dacSelection());}),"danger");
    dacStopAll_=visualButton(btn("Stop / zero all",tab,[this](){stopDacs(0xffffffffu);}),"danger");
    actions->addWidget(dacStartSelected_);actions->addWidget(dacStopSelected_);actions->addWidget(dacStopAll_);
    activityLayout->addLayout(actions);
    dacCommandSummary_=visualLabel("Select any active or inactive channels. Selection never sends a command.","muted");
    dacCommandSummary_->setWordWrap(true);activityLayout->addWidget(dacCommandSummary_);layout->addWidget(activity);
    layout->addWidget(buildDdrPanel(tab));

    auto* workspace=new QHBoxLayout;workspace->setSpacing(12);
    auto* settings=visualPanel();dacEditor_=settings;
    settings->setMinimumWidth(360);
    settings->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Minimum);
    auto* settingsLayout=new QVBoxLayout(settings);
    settingsLayout->setContentsMargins(14,12,14,14);settingsLayout->setSpacing(12);
    settingsLayout->setSizeConstraint(QLayout::SetMinimumSize);
    settingsLayout->addWidget(visualLabel("Waveform configuration","heading"));
    // Use flat label/input pairs rather than tightly nested, fixed-height cards.
    auto field=[](const QString& name,QWidget* control){
        auto* panel=new QWidget;auto* box=new QVBoxLayout(panel);
        box->setContentsMargins(0,0,0,0);box->setSpacing(5);
        box->addWidget(visualLabel(name,"muted"));box->addWidget(control);
        panel->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Minimum);
        control->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
        return panel;
    };
    dacConfigSummary_=visualLabel("Select channels above to configure","muted");dacConfigSummary_->setWordWrap(true);
    settingsLayout->addWidget(dacConfigSummary_);
    auto* grid=new QGridLayout;grid->setHorizontalSpacing(12);grid->setVerticalSpacing(12);
    grid->setColumnStretch(0,1);grid->setColumnStretch(1,1);
    dacWave_=new QComboBox;dacWave_->addItems({"Sine","Cosine","Pulse","Triangle"});
    dacFreq_=dbl(1000,0.000001,1e8,6);dacFreq_->setSingleStep(100);
    dacAmp_=dbl(1.0,0,100,4);
    dacSamples_=new guitheme::NoWheelSpinBox;dacSamples_->setRange(1,125);dacSamples_->setValue(125);
    grid->addWidget(field("Waveform",dacWave_),0,0);grid->addWidget(field("Frequency (Hz)",dacFreq_),0,1);
    grid->addWidget(field("Amplitude (V)",dacAmp_),1,0);grid->addWidget(field("Samples / cycle",dacSamples_),1,1);
    settingsLayout->addLayout(grid);
    auto* separator=new QFrame;separator->setFrameShape(QFrame::HLine);separator->setFrameShadow(QFrame::Plain);
    settingsLayout->addWidget(separator);
    auto* advancedToggle=new QPushButton("Advanced settings  +");advancedToggle->setCheckable(true);
    advancedToggle->setCursor(Qt::PointingHandCursor);settingsLayout->addWidget(advancedToggle);
    auto* advanced=new QWidget;advanced->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Minimum);
    auto* advancedLayout=new QVBoxLayout(advanced);advancedLayout->setContentsMargins(0,2,0,2);
    advancedLayout->setSpacing(12);advancedLayout->setSizeConstraint(QLayout::SetMinimumSize);
    auto* advancedGrid=new QGridLayout;advancedGrid->setHorizontalSpacing(12);advancedGrid->setVerticalSpacing(12);
    advancedGrid->setColumnStretch(0,1);advancedGrid->setColumnStretch(1,1);
    dacScale_=dbl(1.8,0.001,100,4);dacDuty_=dbl(50,0.01,99.99,2);
    dacReset_=new guitheme::ChannelToggle("Reset waveform phase");dacReset_->setChecked(true);
    advancedGrid->addWidget(field("DAC full-scale (V)",dacScale_),0,0);
    advancedGrid->addWidget(field("Pulse duty (%)",dacDuty_),0,1);
    advancedLayout->addLayout(advancedGrid);
    // Phase reset occupies a separate full-width row: it never shares a field cell.
    advancedLayout->addWidget(dacReset_);
    settingsLayout->addWidget(advanced);advanced->hide();
    connect(advancedToggle,&QPushButton::toggled,advanced,[advanced,advancedToggle](bool on){
        advanced->setVisible(on);advancedToggle->setText(on?"Advanced settings  -":"Advanced settings  +");
        advanced->updateGeometry();advanced->parentWidget()->updateGeometry();
    });
    auto* loadActions=new QHBoxLayout;loadActions->setSpacing(10);
    dacLoadArm_=btn("Load && arm",tab,[this](){sendDacLoad(false);});
    dacLoadStart_=visualButton(btn("Load && start",tab,[this](){sendDacLoad(true);}),"primary");
    for(auto* button:{dacLoadArm_,dacLoadStart_}){button->setMinimumHeight(36);button->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);loadActions->addWidget(button,1);}
    settingsLayout->addLayout(loadActions);
    workspace->addWidget(settings,1,Qt::AlignTop);
    auto* previewPanel=new QGroupBox("Waveform preview");auto* previewLayout=new QVBoxLayout(previewPanel);
    previewLayout->setSpacing(5);auto* zoomRow=new QHBoxLayout;zoomRow->addStretch();
    zoomRow->addWidget(btn("Refit zoom",tab,[this](){dacPlot_->resetZoom();}));previewLayout->addLayout(zoomRow);
    dacPlot_=new TraceWidget;dacPlot_->setMinimumHeight(210);previewLayout->addWidget(dacPlot_,1);
    workspace->addWidget(previewPanel,2);layout->addLayout(workspace,1);
    auto* diagnosticPanel=visualPanel();auto* diagnosticLayout=new QVBoxLayout(diagnosticPanel);
    diagnosticLayout->setContentsMargins(8,5,8,5);
    auto* diagnosticToggle=new QPushButton("Diagnostics  +");diagnosticToggle->setCheckable(true);
    diagnosticToggle->setCursor(Qt::PointingHandCursor);diagnosticLayout->addWidget(diagnosticToggle,0,Qt::AlignLeft);
    auto* diagnosticBody=new QWidget;auto* bodyLayout=new QVBoxLayout(diagnosticBody);bodyLayout->setContentsMargins(0,0,0,0);
    auto* diagnostics=new QTabWidget;
    dacPreview_=new QPlainTextEdit;initLog(dacPreview_);dacPreview_->setMinimumHeight(90);diagnostics->addTab(dacPreview_,"Packet preview");
    dacLog_=new QPlainTextEdit;initLog(dacLog_);dacLog_->setMinimumHeight(90);diagnostics->addTab(dacLog_,"Command log");
    bodyLayout->addWidget(diagnostics);
    bodyLayout->addWidget(btn("Copy first packet HEX",tab,[this](){if(dacDraftValid_&&dacSelection())QApplication::clipboard()->setText(dacPreview_->toPlainText().section('\n',0,0));}),0,Qt::AlignLeft);
    diagnosticLayout->addWidget(diagnosticBody);diagnosticBody->hide();layout->addWidget(diagnosticPanel);
    connect(diagnosticToggle,&QPushButton::toggled,diagnosticBody,[diagnosticBody,diagnosticToggle](bool on){
        diagnosticBody->setVisible(on);diagnosticToggle->setText(on?"Diagnostics  -":"Diagnostics  +");
        diagnosticBody->updateGeometry();diagnosticBody->parentWidget()->updateGeometry();
    });
    auto refreshed=[this](){refreshDac();};
    for(auto* spin:{dacFreq_,dacAmp_,dacScale_,dacDuty_})
        connect(spin,QOverload<double>::of(&QDoubleSpinBox::valueChanged),this,[refreshed](double){refreshed();});
    connect(dacSamples_,QOverload<int>::of(&QSpinBox::valueChanged),this,[refreshed](int){refreshed();});
    connect(dacWave_,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[refreshed](int){refreshed();});
    connect(dacReset_,&QPushButton::toggled,this,[refreshed](bool){refreshed();});
    updateDacSelection(true);return scroll;
}
QWidget* MercuryGui::buildDdrPanel(QWidget* parent){
    auto* panel=visualPanel();auto* layout=new QVBoxLayout(panel);layout->setContentsMargins(10,8,10,8);
    auto* toggle=new QPushButton("DDR waveform playback  +");toggle->setCheckable(true);layout->addWidget(toggle,0,Qt::AlignLeft);
    ddrPanel_=new QWidget;auto* body=new QVBoxLayout(ddrPanel_);body->setContentsMargins(0,0,0,0);body->setSpacing(6);
    ddrInfo_=visualLabel("Phase 2 V4 connection required","muted");ddrInfo_->setWordWrap(true);body->addWidget(ddrInfo_);
    auto* fields=new QGridLayout;fields->setColumnStretch(1,1);fields->setColumnStretch(2,1);fields->setColumnStretch(3,1);
    ddrSource_=new QComboBox;ddrSource_->addItems({"Generator shape (one cycle)","Raw codes file"});
    ddrSamples_=new guitheme::NoWheelSpinBox;ddrSamples_->setRange(1,int(DdrMaxSamples));ddrSamples_->setValue(1000);
    ddrRate_=dbl(10000,0.023284,625000,6);ddrRate_->setSingleStep(1000);
    ddrLoop_=new QCheckBox("Loop until STOP");
    fields->addWidget(fieldCard("Source",ddrSource_),0,0);
    fields->addWidget(fieldCard("Samples / cycle",ddrSamples_),0,1);
    fields->addWidget(fieldCard("Sample rate (S/s)",ddrRate_),0,2);
    fields->addWidget(ddrLoop_,0,3,Qt::AlignVCenter);
    ddrFile_=new QLineEdit;ddrFile_->setReadOnly(true);ddrFile_->setPlaceholderText("Raw unsigned 16-bit codes, comma or whitespace separated");
    ddrBrowse_=btn("Browse...",parent,[this](){
        const auto path=QFileDialog::getOpenFileName(this,"Open raw DAC waveform",{},"Waveforms (*.csv *.txt);;All files (*)");
        if(!path.isEmpty())ddrFile_->setText(path);
        refreshDdrPanel();
    });
    fields->addWidget(ddrFile_,1,0,1,3);fields->addWidget(ddrBrowse_,1,3);body->addLayout(fields);
    auto* actions=new QHBoxLayout;
    ddrUpload_=visualButton(btn("Upload && arm",parent,[this](){uploadDdr();}),"primary");
    ddrQuery_=btn("Query channel",parent,[this](){queryDdr();});
    ddrStop_=visualButton(btn("Coordinated STOP selected",parent,[this](){stopDdr(dacSelection());}),"danger");
    ddrCancel_=btn("Cancel upload",parent,[this](){dacControl_.cancelDdrJob();refreshDdrPanel();});
    for(auto* button:{ddrUpload_,ddrQuery_,ddrStop_,ddrCancel_})actions->addWidget(button);
    body->addLayout(actions);
    ddrProgress_=new QProgressBar;ddrProgress_->hide();body->addWidget(ddrProgress_);
    ddrStatus_=visualLabel("Select one channel to upload/query. Use scheduler Start selected after upload.","muted");
    ddrStatus_->setWordWrap(true);body->addWidget(ddrStatus_);
    layout->addWidget(ddrPanel_);ddrPanel_->hide();
    connect(toggle,&QPushButton::toggled,ddrPanel_,[this,toggle](bool on){
        ddrPanel_->setVisible(on);toggle->setText(on?"DDR waveform playback  -":"DDR waveform playback  +");refreshDdrPanel();
    });
    connect(ddrSource_,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this](int){refreshDdrPanel();});
    connect(ddrSamples_,QOverload<int>::of(&QSpinBox::valueChanged),this,[this](int){refreshDdrPanel();});
    connect(ddrRate_,QOverload<double>::of(&QDoubleSpinBox::valueChanged),this,[this](double){refreshDdrPanel();});
    return panel;
}
void MercuryGui::requireDdrAvailable()const{
    session_.requireManualOperation();
    if(!activeLocalPort_)throw std::runtime_error("Set a nonzero Local UDP port (e.g. 5002) in Board Connection and reconnect before DDR operations");
    if(!system_.supportsDdrPlayback()||!dacControl_.ready())throw std::runtime_error("Verified Phase 2 V4 UDP connection required");
}
void MercuryGui::uploadDdr(){
    try{
        requireDdrAvailable();
        const auto mask=dacSelection();if(bitCount(mask)!=1)throw std::runtime_error("Select exactly one output per DDR upload");
        if(system_.ddrReservedMask()&mask)throw std::runtime_error("Use coordinated STOP to release the selected waveform first");
        const auto config=dacEditorConfig();
        const auto period=ddrPeriodForRate(ddrRate_->value());
        DacController::DdrSource source;
        if(ddrSource_->currentIndex()==0){
            validateDacShape(config.waveform,config.amplitudeV,config.fullScaleV,config.dutyPct);
            const auto count=std::size_t(ddrSamples_->value());
            source=[config,count](DdrPlayback::Cancel cancel){
                return generateDdrSamples(config.waveform,count,config.amplitudeV,config.fullScaleV,config.dutyPct,std::move(cancel));
            };
        }else{
            if(ddrFile_->text().isEmpty())throw std::runtime_error("Choose a raw waveform file");
            const auto path=std::filesystem::u8path(ddrFile_->text().toUtf8().constData());
            source=[path](DdrPlayback::Cancel cancel){return readDdrSamples(path,std::move(cancel));};
        }
        const auto activity=dacControl_.activity();
        if(!activity.dac||(*activity.dac&mask)){
            if(QMessageBox::question(this,"Replace waveform?","Loading may interrupt an active or unknown output. Proceed?",
                                    QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes)return;
        }
        dacControl_.uploadDdrAsync(config.dac,config.channel,period,ddrLoop_->isChecked(),std::move(source));
        refreshDacController();refreshDacDashboard();
    }catch(const std::exception& e){errorBox(this,errorString(e));}
}
void MercuryGui::queryDdr(){
    try{
        requireDdrAvailable();if(bitCount(dacSelection())!=1)throw std::runtime_error("Select exactly one DAC channel to query");
        const auto config=dacEditorConfig();dacControl_.queryDdrAsync(config.dac,config.channel);
        refreshDacController();refreshDacDashboard();
    }catch(const std::exception& e){errorBox(this,errorString(e));}
}
void MercuryGui::stopDdr(std::uint32_t mask){
    try{
        requireDdrAvailable();dacControl_.stopDdrAsync(mask);
        refreshDacController();refreshDacDashboard();
    }catch(const std::exception& e){errorBox(this,errorString(e));}
}
void MercuryGui::refreshDdrPanel(){
    if(!ddrPanel_)return;
    const auto selected=dacSelection(),reserved=system_.ddrReservedMask(),startable=system_.ddrStartableMask();
    const bool single=bitCount(selected)==1;
    const bool running=dacControl_.ddrBusy(),idle=!dacControl_.busy()&&!session_.experimentRunning();
    const bool capable=ddrAvailable();
    const bool generated=ddrSource_->currentIndex()==0;
    bool validRate=false;QString info;
    if(!system_.supportsDdrPlayback())info="DDR playback requires a verified V4 UDP connection.";
    else if(!activeLocalPort_)info="Set a fixed local UDP port (e.g. 5002) in Board Connection, then reconnect. Firmware locks the endpoint until reboot.";
    else info=QString("Phase 2 V4 | Client UDP port %1 | Shared DDR pool 512 MiB").arg(activeLocalPort_);
    try{
        const auto ticks=ddrPeriodForRate(ddrRate_->value());const auto rate=double(DdrDacClockHz)/ticks;validRate=true;
        info+=QString("\n%1 ticks / sample | Nominal %2 S/s").arg(ticks).arg(rate,0,'g',8);
        if(generated)info+=QString(" | Cycle %1 s (%2 Hz). Uses BRAM editor shape, amplitude, scale and duty only.")
            .arg(ddrSamples_->value()/rate,0,'g',6).arg(rate/ddrSamples_->value(),0,'g',6);
    }catch(const std::exception&){info+=" | Sample rate outside supported range.";}
    ddrInfo_->setText(info);
    ddrSource_->setEnabled(idle);ddrSamples_->setEnabled(idle&&generated);ddrRate_->setEnabled(idle);
    ddrLoop_->setEnabled(idle);ddrFile_->setEnabled(!generated&&idle);ddrBrowse_->setEnabled(!generated&&idle);
    ddrUpload_->setEnabled(capable&&idle&&single&&!(reserved&selected)&&validRate&&(generated||!ddrFile_->text().isEmpty()));
    ddrQuery_->setEnabled(capable&&idle&&single);
    ddrStop_->setEnabled(capable&&!running&&selected&&!session_.experimentRunning());
    const auto progress=dacControl_.ddrProgress();
    ddrCancel_->setEnabled(running&&progress.upload&&!progress.cancelRequested);
    ddrProgress_->setVisible(running);
    if(running){
        ddrProgress_->setRange(0,progress.total?int(progress.total):0);
        if(progress.total){ddrProgress_->setValue(int(progress.received));ddrProgress_->setFormat("%v / %m samples acknowledged");}
        else ddrProgress_->setFormat("Preparing / waiting for acknowledgement");
    }
    QString detail=QString("%1 selected | %2 locally reserved | %3 eligible for START").arg(bitCount(selected)).arg(bitCount(reserved&selected)).arg(bitCount(startable&selected));
    if(running&&progress.cancelRequested)detail+=" | Cancellation requested; waiting for firmware response.";
    if(single){
        unsigned index=0;while(!(selected&(1u<<index)))++index;
        const auto& state=dacControl_.state();
        if(const auto& upload=state.ddrUploads[index]){
            detail+=QString("\nConfirmed upload: %1 samples | %2 ticks | %3").arg(upload->samples).arg(upload->period).arg(upload->loop?"Loop":"Once");
        }
        if(const auto& query=state.ddrStatus[index]){
            const auto& r=*query;
            detail+=QString("\nLast query: %1 | %2%3 | %4/%5 applied | %6 remaining | Fault flags %7")
                .arg(r.ddr()?"DDR":"BRAM").arg(r.running()?"Running":r.finished()?"Finished":r.stopped()?"Stopped":r.armed()?"Armed":"Idle")
                .arg(r.faulted()?" / Fault":"").arg(r.applied).arg(r.total).arg(r.remaining).arg(sh(r.faults));
            if(r.timestampValid())detail+=QString(" | Last LDAC tick %1").arg(qulonglong(r.timestamp));
        }
    }
    ddrStatus_->setText(detail);
}
namespace {
QString dacOutputName(unsigned i){return QString("DAC%1/%2").arg(i/8+1).arg(QChar(char('A'+i%8)));}
bool sameDacWaveform(const DacConfig& a,const DacConfig& b){
    return a.waveform==b.waveform&&a.samples==b.samples&&a.frequencyHz==b.frequencyHz&&a.amplitudeV==b.amplitudeV&&
        a.fullScaleV==b.fullScaleV&&a.clockHz==b.clockHz&&a.dutyPct==b.dutyPct&&a.resetPhase==b.resetPhase;
}
}
std::uint32_t MercuryGui::dacSelection()const{
    std::uint32_t mask=0;
    for(unsigned i=0;i<32;++i)if(dacActivity_[i]&&dacActivity_[i]->isChecked())mask|=std::uint32_t(1)<<i;
    return mask;
}
void MercuryGui::setDacSelection(std::uint32_t mask){
    if(dacControl_.queued()||dacControl_.ddrBusy()||session_.experimentRunning())return;
    for(unsigned i=0;i<32;++i){const QSignalBlocker block(dacActivity_[i]);dacActivity_[i]->setChecked((mask>>i)&1u);}
    updateDacSelection(true);
}
DacConfig MercuryGui::dacEditorConfig()const{
    DacConfig config;
    const auto selected=dacSelection();
    for(unsigned i=0;i<32;++i)if((selected>>i)&1u){config.dac=int(i/8)+1;config.channel=int(i%8);break;}
    config.waveform=static_cast<Wave>(dacWave_->currentIndex());config.samples=dacSamples_->value();
    config.clockHz=100000000.0; // Fixed 100 MHz FPGA scheduler clock.
    config.frequencyHz=dacFreq_->value();config.amplitudeV=dacAmp_->value();
    config.fullScaleV=dacScale_->value();config.dutyPct=dacDuty_->value();
    config.autoStart=false;config.armOnly=true;config.resetPhase=dacReset_->isChecked();
    return config;
}
DacConfig MercuryGui::dacConfig()const{
    if(bitCount(dacSelection())!=1)throw std::runtime_error("Select exactly one DAC channel for the current experiment");
    return dacEditorConfig();
}
void MercuryGui::updateDacSelection(bool restore){
    if(!dacConfigSummary_)return;
    const auto selected=dacSelection();const int count=bitCount(selected);
    QStringList names;const DacConfig* first=nullptr;bool mixed=false;int known=0;
    for(unsigned i=0;i<32;++i)if((selected>>i)&1u){
        if(names.size()<6)names<<dacOutputName(i);
        if(dacControl_.state().loaded[i]){
            ++known;if(!first)first=&*dacControl_.state().loaded[i];else if(!sameDacWaveform(*first,*dacControl_.state().loaded[i]))mixed=true;
        }
    }
    if(restore&&first){
        const QSignalBlocker b1(dacWave_),b2(dacSamples_),b3(dacFreq_),b4(dacAmp_),b5(dacScale_),b6(dacDuty_),b7(dacReset_);
        dacWave_->setCurrentIndex(int(first->waveform));dacSamples_->setValue(first->samples);
        dacFreq_->setValue(first->frequencyHz);dacAmp_->setValue(first->amplitudeV);
        dacScale_->setValue(first->fullScaleV);
        dacDuty_->setValue(first->dutyPct);dacReset_->setChecked(first->resetPhase);
    }
    dacSelectionSummary_->setText(count?QString("%1 selected | ").arg(count)+names.join(", ")+(count>6?" ...":""):QString("No channels selected"));
    QString detail;
    if(!count)detail="Select channels above to configure.";
    else if(!known)detail="No locally acknowledged loads. Current fields are an editable template.";
    else if(mixed||known!=count)detail="Mixed or unknown loaded settings. Fields are a common editable template.";
    else detail="Loaded settings are remembered locally. Edit fields to prepare a new load.";
    if(count){
        const int acknowledged=bitCount(dacControl_.state().acknowledged&selected);
        detail+=" | "+QString::number(acknowledged)+"/"+QString::number(count)+" acknowledged in this connection";
        if(known&&acknowledged!=count)detail+=" | Reload required before starting.";
    }
    dacConfigSummary_->setText(detail);
    if(restore)refreshDac();else refreshDacDashboard();
}
void MercuryGui::refreshDac(){
    if(!dacPlot_)return;
    if(!dacSelection()){
        dacDraftValid_=false;dacPreview_->setPlainText("Select at least one channel.");dacPlot_->clear();
        refreshDacDashboard();return;
    }
    try{
        const auto config=dacEditorConfig();const auto preview=system_.previewDac(config);
        const auto n=config.samples;const auto clock=config.clockHz;const auto period=preview.period;
        dacPreview_->setPlainText(fromHex(preview.packet)+QString("\nArm-only example packet for first selected output | PERIOD=%1 ticks | actual f=%2 Hz | samples=%3")
            .arg(period).arg(clock/double(period*n),0,'g',10).arg(n));
        std::vector<QPointF> points;points.reserve(preview.samples.size());
        for(std::size_t i=0;i<preview.samples.size();++i)
            points.emplace_back(double(i)*period/clock,double(preview.samples[i])*config.fullScaleV/65535.);
        dacPlot_->setXY(std::move(points),config.fullScaleV,QString("%1 | %2 target(s) | actual f=%3 Hz")
            .arg(dacWave_->currentText()).arg(bitCount(dacSelection())).arg(clock/double(period*n),0,'g',10),"Waveform time (s)");
        dacDraftValid_=true;
    }catch(const std::exception& e){dacDraftValid_=false;dacPreview_->setPlainText("Invalid DAC settings: "+errorString(e));dacPlot_->clear();}
    refreshDacDashboard();
}
void MercuryGui::refreshDacDashboard(){
    if(!dacStopAll_)return;
    const auto selected=dacSelection();const bool busy=dacControl_.queued()||dacControl_.ddrBusy();
    const auto reserved=system_.ddrReservedMask(),startable=system_.ddrStartableMask();
    const bool ready=dacControl_.ready();
    const auto m=dacControl_.activity();const bool known=ready&&m.dac.has_value();
    const guitheme::Theme theme(QApplication::palette().color(QPalette::Window).lightness()<128);
    const bool allLoaded=selected!=0&&!(reserved&selected)&&(dacControl_.state().acknowledged&selected)==selected;
    const bool allDdr=selected!=0&&(startable&selected)==selected;
    for(unsigned i=0;i<32;++i){
        const auto bit=std::uint32_t(1)<<i;auto* cell=dacActivity_[i];
        const bool active=known&&(*m.dac&bit),pending=(dacControl_.state().starting|dacControl_.state().stopping)&bit;
        const bool failed=(dacControl_.state().startUnconfirmed|dacControl_.state().stopUnconfirmed)&bit;
        const auto state=known?(active?QString("Active"):QString("Inactive")):QString("Unknown");
        const auto text=pending?((dacControl_.state().stopping&bit)?QString("Stopping"):QString("Starting")):
            failed?((dacControl_.state().stopUnconfirmed&bit)?QString("Stop ?"):QString("Start ?")):state;
        const auto accent=failed?theme.red():pending||!known?theme.orange():active?theme.green():theme.muted;
        const bool checked=selected&bit;
        const auto background=blendColor(theme.panel,accent,active||pending||failed?0.17:0.065);
        const auto border=checked?theme.blue():blendColor(theme.border,accent,0.45);
        const auto style=QString("QPushButton {background:%1;color:%2;border:%3px solid %4;border-radius:6px;padding:4px 5px;font-weight:600;}"
            "QPushButton:hover {background:%5;} QPushButton:focus {border:2px dashed %4;}")
            .arg(background.name(),accent.name()).arg(checked?2:1).arg(border.name(),theme.soft.name());
        const auto display=(reserved&bit)?QString("DDR ")+((startable&bit)?QString("Armed"):text):text;
        if(cell->text()!=display)cell->setText(display);
        if(cell->styleSheet()!=style)cell->setStyleSheet(style);
        cell->setEnabled(!busy&&!session_.experimentRunning());
        const auto tip=dacOutputName(i)+" | Scheduler: "+state+(checked?" | Selected":"")+
            ((dacControl_.state().acknowledged&bit)?" | Local load echo received":dacControl_.state().loaded[i]?" | Remembered settings; reload required":" | Loaded waveform unknown")+
            (reserved&bit?" | DDR reserved or uncertain; use coordinated STOP":"")+(failed?" | Transition not confirmed":"");
        if(cell->toolTip()!=tip)cell->setToolTip(tip);
    }
    const auto summary=known?QString("%1 / 32 active | %2 inactive").arg(bitCount(*m.dac)).arg(32-bitCount(*m.dac)):QString("Hardware activity unknown");
    if(dacActivitySummary_->text()!=summary)dacActivitySummary_->setText(summary);
    const auto pill=accentPillStyle(theme,known?theme.green():theme.orange());
    if(dacActivitySummary_->styleSheet()!=pill)dacActivitySummary_->setStyleSheet(pill);
    const bool pending=dacControl_.state().starting||dacControl_.state().stopping;
    dacEditor_->setEnabled(selected&&!busy&&!pending&&!session_.experimentRunning());
    const bool bramLoad=ready&&dacDraftValid_&&!(selected&reserved)&&!busy&&!pending&&!session_.experimentRunning();
    dacLoadArm_->setEnabled(bramLoad);dacLoadStart_->setEnabled(bramLoad);
    dacStartSelected_->setEnabled(ready&&(allLoaded||(allDdr&&ddrAvailable()))&&!busy&&!pending&&!session_.experimentRunning());
    dacStopSelected_->setEnabled(ready&&selected&&!dacControl_.ddrBusy()&&!session_.experimentRunning()&&(!(selected&reserved)||ddrAvailable()));
    dacStopAll_->setEnabled(ready&&!dacControl_.ddrBusy()&&!session_.experimentRunning()&&(!reserved||ddrAvailable()));
    dacSelectActive_->setEnabled(known&&!busy&&!session_.experimentRunning());
    dacSelectAll_->setEnabled(!busy&&!session_.experimentRunning());dacClearSelection_->setEnabled(!busy&&!session_.experimentRunning());
    for(auto* row:dacRowSelectors_)row->setEnabled(!busy&&!session_.experimentRunning());
    dacStartSelected_->setToolTip(allDdr?"Start confirmed armed DDR outputs, one group per DAC":allLoaded?"Start previously echo-acknowledged BRAM loads":"Select all armed DDR or all loaded BRAM outputs (do not mix).");
    dacStopAll_->setToolTip("Stop / zero all outputs. If a local DDR reservation exists, use coordinated STOP to release it.");
    refreshDdrPanel();
}
void MercuryGui::resetDacUi(){
    if(dacCommandSummary_)dacCommandSummary_->setText(QString::fromStdString(dacControl_.state().message));
    updateDacSelection(false);
}
void MercuryGui::sendDacLoad(bool start){
    try{
        const auto selected=dacSelection();
        if(!selected||dacControl_.busy())return;
        if(selected&system_.ddrReservedMask())throw std::runtime_error("Release DDR reservations before BRAM loading");
        if(!dacControl_.ready())throw std::runtime_error("Verified UDP connection required");
        auto config=dacEditorConfig();(void)system_.previewDac(config);
        const auto m=dacControl_.activity();
        if(!m.dac||(*m.dac&selected)){
            if(QMessageBox::question(this,"Replace waveform?","Selected outputs are active or their activity is unknown. Loading may interrupt existing stimulation. Continue?")!=QMessageBox::Yes)return;
        }else if(bitCount(selected)>1&&QMessageBox::question(this,"Apply common waveform?",QString("Replace the waveform on %1 selected outputs with the current settings?").arg(bitCount(selected)))!=QMessageBox::Yes)return;
        session_.requireManualOperation();dacControl_.loadSelected(selected,config,start);
        refreshDacController();refreshDacDashboard();
    }catch(const std::exception& e){dacControl_.failBatch(e.what());refreshDacController();}
}
void MercuryGui::startSelectedDacs(){
    try{
        const auto mask=dacSelection();if(!mask||dacControl_.busy())return;
        if(!dacControl_.ready())throw std::runtime_error("Verified UDP connection required");
        if(mask&system_.ddrReservedMask()){
            requireDdrAvailable();dacControl_.startDdrAsync(mask);refreshDacController();refreshDacDashboard();return;
        }
        if((dacControl_.state().acknowledged&mask)!=mask)throw std::runtime_error("Load & arm all selected channels in this connection first");
        const auto m=dacControl_.activity();
        if(!m.dac||(*m.dac&mask)){
            if(QMessageBox::question(this,"Start selected outputs?","Some selected outputs may already be active. Starting can restart their waveform. Continue?")!=QMessageBox::Yes)return;
        }
        session_.requireManualOperation();dacControl_.startSelected(mask);refreshDacController();refreshDacDashboard();
    }catch(const std::exception& e){dacControl_.failBatch(e.what());refreshDacController();}
}
void MercuryGui::stopDacs(std::uint32_t mask){
    if(!mask||session_.experimentRunning())return;
    if(dacControl_.ddrBusy()){dacCommandSummary_->setText("Cancel upload and wait for DDR operation to finish before STOP.");return;}
    if(mask&system_.ddrReservedMask()){stopDdr(mask);return;}
    if(!dacControl_.ready()){dacCommandSummary_->setText("Verified UDP connection required to stop outputs.");return;}
    try{dacControl_.stopSelected(mask);}
    catch(const std::exception& e){dacControl_.failBatch(e.what());}
    refreshDacController();refreshDacDashboard();
}
void MercuryGui::refreshDacController(){
    if(!dacStopAll_||session_.experimentRunning())return;
    const bool visible=tabs_&&tabs_->currentIndex()==dacTab_;
    for(const auto& line:dacControl_.drainLog())addLine(dacLog_,"["+stamp()+"] "+QString::fromStdString(line));
    const auto& state=dacControl_.state();
    if(state.revision!=dacUiRevision_){
        dacUiRevision_=state.revision;
        if(!state.message.empty())dacCommandSummary_->setText(QString::fromStdString(state.message));
        updateDacSelection(false);
    }
    const auto now=DacController::Clock::now();
    if((visible||dacControl_.busy())&&now>=dacNextPaint_){
        dacNextPaint_=now+std::chrono::milliseconds(100);refreshDacDashboard();
    }
}
} // namespace xu5gui
