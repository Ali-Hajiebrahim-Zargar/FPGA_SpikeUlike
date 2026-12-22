#include "main_window.hpp"
#include "trace_widget.hpp"
#include "ddr_file_preview.hpp"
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
    // Mutually exclusive waveform types, independent of hardware selection.
    dacModeSelector_=new QWidget;auto* modes=new QHBoxLayout(dacModeSelector_);
    modes->setContentsMargins(0,0,0,0);modes->setSpacing(6);
    dacModes_=new QButtonGroup(dacModeSelector_);dacModes_->setExclusive(true);
    const QStringList modeNames{"Periodic","Raw codes","Custom CSV","Designed"};
    for(int i=0;i<modeNames.size();++i){
        auto* button=new guitheme::ChannelToggle(modeNames[i],dacModeSelector_);
        dacModes_->addButton(button,i);modes->addWidget(button,1);
        button->setChecked(i==0);
    }
    layout->addWidget(dacModeSelector_);

    auto* workspace=new QHBoxLayout;workspace->setSpacing(12);
    auto* settings=visualPanel();
    settings->setMinimumWidth(350);
    settings->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Minimum);
    auto* settingsLayout=new QVBoxLayout(settings);
    settingsLayout->setContentsMargins(12,10,12,10);settingsLayout->setSpacing(8);
    auto* configHeader=new QHBoxLayout;
    configHeader->addWidget(visualLabel("Waveform configuration","heading"),1);
    auto* voltageRange=visualLabel(QString("0 to %1 V").arg(GuiDacFullScaleV),"muted");
    voltageRange->setToolTip("Fixed DAC output full scale");
    configHeader->addWidget(voltageRange);settingsLayout->addLayout(configHeader);
    auto field=[](const QString& name,QWidget* control){
        auto* panel=new QWidget;auto* box=new QVBoxLayout(panel);
        box->setContentsMargins(0,0,0,0);box->setSpacing(3);
        box->addWidget(visualLabel(name,"muted"));box->addWidget(control);
        panel->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Minimum);
        control->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
        return panel;
    };
    auto gridFor=[](QWidget* parent){
        auto* grid=new QGridLayout(parent);grid->setContentsMargins(0,0,0,0);
        grid->setHorizontalSpacing(8);grid->setVerticalSpacing(6);
        grid->setColumnStretch(0,1);grid->setColumnStretch(1,1);
        return grid;
    };
    dacConfigSummary_=visualLabel("Select channels above to configure","muted");dacConfigSummary_->setWordWrap(true);
    settingsLayout->addWidget(dacConfigSummary_);

    // Only form inputs are disabled during hardware operations; the separate
    // action/status area must keep cancellation available.
    dacEditor_=new QWidget;auto* form=new QVBoxLayout(dacEditor_);
    form->setContentsMargins(0,0,0,0);form->setSpacing(8);
    dacPeriodicFields_=new QWidget;auto* grid=gridFor(dacPeriodicFields_);
    dacWave_=new QComboBox;dacWave_->addItems({"Sine","Cosine","Pulse","Triangle"});
    dacEngine_=new QComboBox;dacEngine_->addItems({"BRAM","DDR"});
    dacEngine_->setToolTip("BRAM: standard periodic waveform. DDR: sampled cycle using DDR playback.");
    dacAmp_=dbl(1.0,0,GuiDacFullScaleV,4);dacOffset_=dbl(0.0,0,GuiDacFullScaleV,4);
    dacAmp_->setToolTip("Voltage excursion above the offset (peak-to-peak)");
    dacOffset_->setToolTip("Minimum waveform voltage");
    grid->addWidget(field("Waveform",dacWave_),0,0);
    grid->addWidget(field("Playback engine",dacEngine_),0,1);
    grid->addWidget(field("Amplitude (V)",dacAmp_),1,0);
    grid->addWidget(field("Offset (V)",dacOffset_),1,1);
    form->addWidget(dacPeriodicFields_);

    ddrFile_=new QLineEdit;ddrFile_->setReadOnly(true);
    ddrFile_->setMinimumWidth(0);
    ddrBrowse_=btn("Browse...",tab,[this](){
        const auto format=dacMode_==DacMode::Csv?"CSV (*.csv);;All files (*)":
            "Raw codes (*.txt *.csv);;All files (*)";
        const auto path=QFileDialog::getOpenFileName(this,"Open DAC waveform",ddrFile_->text(),format);
        if(!path.isEmpty()){
            ddrFile_->setText(path);ddrFile_->setToolTip(path);refreshDdrPreview(true);
        }
        refreshDdrPanel();
    });
    ddrFileRow_=new QWidget;auto* fileLayout=new QVBoxLayout(ddrFileRow_);
    fileLayout->setContentsMargins(0,0,0,0);fileLayout->setSpacing(3);
    fileLayout->addWidget(visualLabel("Waveform file","muted"));
    auto* fileRow=new QHBoxLayout;fileRow->setSpacing(6);
    fileRow->addWidget(ddrFile_,1);fileRow->addWidget(ddrBrowse_);fileLayout->addLayout(fileRow);
    form->addWidget(ddrFileRow_);

    dacBramFields_=new QWidget;auto* bramGrid=gridFor(dacBramFields_);
    dacFreq_=dbl(1000,0.000001,1e8,6);dacFreq_->setSingleStep(100);
    dacSamples_=new guitheme::NoWheelSpinBox;dacSamples_->setRange(1,125);dacSamples_->setValue(125);
    bramGrid->addWidget(field("Frequency (Hz)",dacFreq_),0,0);
    bramGrid->addWidget(field("Samples / cycle",dacSamples_),0,1);
    dacReset_=new guitheme::ChannelToggle("Reset waveform phase");dacReset_->setChecked(true);
    bramGrid->addWidget(dacReset_,1,0,1,2);
    form->addWidget(dacBramFields_);

    ddrPanel_=new QWidget;auto* timing=gridFor(ddrPanel_);
    ddrSamples_=new guitheme::NoWheelSpinBox;ddrSamples_->setRange(1,int(DdrMaxSamples));ddrSamples_->setValue(1000);
    ddrRate_=dbl(10000,0.023284,625000,6);ddrRate_->setSingleStep(1000);
    ddrRate_->setToolTip("For automatic CSV rate, this is the fallback rate for irregular timestamps.");
    ddrLoop_=new QCheckBox("Loop until STOP");
    ddrAutoRate_=new QCheckBox("Auto rate for uniform files");ddrAutoRate_->setChecked(true);
    ddrSamplesField_=field("Samples / cycle",ddrSamples_);
    ddrRateField_=field("Sample rate (S/s)",ddrRate_);timing->addWidget(ddrRateField_,0,0);
    timing->addWidget(ddrSamplesField_,0,1);
    timing->addWidget(ddrAutoRate_,1,0,1,2);
    timing->addWidget(ddrLoop_,2,0,1,2);
    form->addWidget(ddrPanel_);

    dacDuty_=dbl(50,0.01,99.99,2);
    dacDutyField_=field("Pulse duty (%)",dacDuty_);form->addWidget(dacDutyField_);
    settingsLayout->addWidget(dacEditor_);
    dacValidation_=visualLabel("","muted");dacValidation_->setWordWrap(true);
    settingsLayout->addWidget(dacValidation_);dacValidation_->hide();

    dacBramActions_=new QWidget;auto* loadActions=new QHBoxLayout(dacBramActions_);
    loadActions->setContentsMargins(0,0,0,0);loadActions->setSpacing(6);
    dacLoadArm_=btn("Load && arm",tab,[this](){sendDacLoad(false);});
    dacLoadStart_=visualButton(btn("Load && start",tab,[this](){sendDacLoad(true);}),"primary");
    for(auto* button:{dacLoadArm_,dacLoadStart_}){
        button->setMinimumHeight(36);button->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
        loadActions->addWidget(button,1);
    }
    settingsLayout->addWidget(dacBramActions_);

    ddrActions_=new QWidget;auto* ddrActionLayout=new QVBoxLayout(ddrActions_);
    ddrActionLayout->setContentsMargins(0,0,0,0);ddrActionLayout->setSpacing(6);
    ddrInfo_=visualLabel("Phase 2 V4 connection required","muted");ddrInfo_->setWordWrap(true);
    ddrActionLayout->addWidget(ddrInfo_);
    ddrUpload_=visualButton(btn("Upload && arm",tab,[this](){uploadDdr();}),"primary");
    ddrUpload_->setMinimumHeight(36);ddrActionLayout->addWidget(ddrUpload_);
    auto* ddrTools=new QHBoxLayout;ddrTools->setSpacing(6);
    ddrQuery_=btn("Query channel",tab,[this](){queryDdr();});
    // Explicit recovery is necessary for unknown hardware reservations after
    // reconnect; the scheduler STOP uses extended STOP for known reservations.
    ddrStop_=visualButton(btn("Recover / STOP",tab,[this](){stopDdr(dacSelection());}),"danger");
    ddrStop_->setToolTip("Coordinated STOP selected, including unknown DDR reservations after reconnect.");
    ddrTools->addWidget(ddrQuery_,1);ddrTools->addWidget(ddrStop_,1);
    ddrActionLayout->addLayout(ddrTools);
    ddrCancel_=btn("Cancel upload",tab,[this](){dacControl_.cancelDdrJob();refreshDdrPanel();});ddrCancel_->hide();
    ddrActionLayout->addWidget(ddrCancel_);
    ddrProgress_=new QProgressBar;ddrProgress_->hide();ddrActionLayout->addWidget(ddrProgress_);
    ddrStatus_=visualLabel("","muted");ddrStatus_->setWordWrap(true);ddrActionLayout->addWidget(ddrStatus_);
    settingsLayout->addWidget(ddrActions_);
    workspace->addWidget(settings,1,Qt::AlignTop);
    auto* previewPanel=new QGroupBox("Waveform preview");auto* previewLayout=new QVBoxLayout(previewPanel);
    previewLayout->setSpacing(5);dacPreviewStack_=new QStackedWidget;
    auto* bramPreview=new QWidget;auto* bramLayout=new QVBoxLayout(bramPreview);bramLayout->setContentsMargins(0,0,0,0);
    auto* zoomRow=new QHBoxLayout;
    auto* bramDots=new QCheckBox("Show sample dots");zoomRow->addWidget(bramDots);zoomRow->addStretch();
    zoomRow->addWidget(btn("Refit zoom",tab,[this](){dacPlot_->resetZoom();}));bramLayout->addLayout(zoomRow);
    dacPlot_=new TraceWidget;dacPlot_->setMinimumHeight(300);dacPlot_->setModifierWheelZoom(true);
    connect(bramDots,&QCheckBox::toggled,dacPlot_,&TraceWidget::setSampleDots);
    bramLayout->addWidget(dacPlot_,1);
    dacPreviewStack_->addWidget(bramPreview);
    ddrFilePreview_=new DdrFilePreview;dacPreviewStack_->addWidget(ddrFilePreview_);
    ddrFilePreview_->onChanged([this](){refreshDdrPanel();});
    previewLayout->addWidget(dacPreviewStack_,1);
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
    for(auto* spin:{dacFreq_,dacAmp_,dacOffset_,dacDuty_})
        connect(spin,QOverload<double>::of(&QDoubleSpinBox::valueChanged),this,[refreshed](double){refreshed();});
    connect(dacSamples_,QOverload<int>::of(&QSpinBox::valueChanged),this,[refreshed](int){refreshed();});
    connect(dacWave_,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[refreshed](int){refreshed();});
    connect(dacReset_,&QPushButton::toggled,this,[refreshed](bool){refreshed();});
    connect(dacModes_,&QButtonGroup::idClicked,this,[this](int id){selectDacMode(DacMode(id));});
    connect(dacEngine_,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[refreshed](int){refreshed();});
    connect(ddrSamples_,QOverload<int>::of(&QSpinBox::valueChanged),this,[refreshed](int){refreshed();});
    connect(ddrRate_,QOverload<double>::of(&QDoubleSpinBox::valueChanged),this,[refreshed](double){refreshed();});
    connect(ddrAutoRate_,&QCheckBox::toggled,this,[refreshed](bool){refreshed();});
    updateDacSelection(true);return scroll;
}
void MercuryGui::selectDacMode(DacMode mode){
    if(mode!=dacMode_){
        auto& old=ddrDrafts_[std::size_t(dacMode_)];
        old={ddrFile_->text(),ddrRate_->value(),ddrLoop_->isChecked()};
        dacMode_=mode;
        const auto& draft=ddrDrafts_[std::size_t(mode)];
        const QSignalBlocker rateBlock(ddrRate_),loopBlock(ddrLoop_);
        ddrFile_->setText(draft.path);ddrFile_->setToolTip(draft.path);
        ddrRate_->setValue(draft.rate);ddrLoop_->setChecked(draft.loop);
    }
    dacModes_->button(int(mode))->setChecked(true);
    refreshDac();
}
void MercuryGui::useDesignedWaveform(std::shared_ptr<const DdrPreviewData> data){
    if(!data)throw std::invalid_argument("Generate a valid waveform first");
    if(dacControl_.busy()||dacControl_.ddrBusy()||dacControl_.state().starting||dacControl_.state().stopping||session_.experimentRunning())
        throw std::runtime_error("Wait for the current DAC operation or experiment to finish");
    // Install an immutable draft only. Existing upload/arm/start checks own hardware execution.
    designedWaveform_=std::move(data);
    selectDacMode(DacMode::Designed);
    tabs_->setCurrentIndex(dacTab_);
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
        if(!dacDdrMode())throw std::runtime_error("Select a DDR waveform first");
        refreshDdrPreview();
        const auto prepared=ddrFilePreview_->prepared();
        if(!prepared)throw std::runtime_error("Wait for a valid waveform preview before uploading");
        DacController::SharedDdrSource source=[prepared](DdrPlayback::Cancel){return prepared;};
        const auto activity=dacControl_.activity();
        if(!activity.dac||(*activity.dac&mask)){
            if(QMessageBox::question(this,"Replace waveform?","Loading may interrupt an active or unknown output. Proceed?",
                                    QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes)return;
        }
        dacControl_.uploadDdrAsync(config.dac,config.channel,ddrLoop_->isChecked(),std::move(source));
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
void MercuryGui::refreshDdrPreview(bool reload){
    if(!ddrFilePreview_||!dacPreviewStack_)return;
    const bool ddr=dacDdrMode(),generated=dacMode_==DacMode::Periodic;
    dacPreviewStack_->setCurrentIndex(ddr?1:0);
    if(dacMode_==DacMode::Designed){
        if(!designedWaveform_){ddrFilePreview_->clear("Create a waveform in Waveform Designer and choose Use in DAC Scheduler.");return;}
        DdrFilePreview::Request request;request.scale=GuiDacFullScaleV;request.designed=designedWaveform_;
        ddrFilePreview_->request(std::move(request),reload);return;
    }
    if(!ddr||(!generated&&ddrFile_->text().isEmpty())){ddrFilePreview_->clear();return;}
    try{
        const auto period=ddrPeriodForRate(ddrRate_->value());
        DdrFilePreview::Request request;
        request.scale=GuiDacFullScaleV;
        if(generated){
            const auto config=dacEditorConfig();
            validateDacShape(config.waveform,config.amplitudeV,config.fullScaleV,config.dutyPct,config.offsetV);
            request.cycle=DdrFilePreview::Cycle{config.waveform,std::size_t(ddrSamples_->value()),
                config.amplitudeV,config.offsetV,config.dutyPct};
            request.period=period;
        }else{
            request.path=std::filesystem::u8path(ddrFile_->text().toUtf8().constData());
            request.timestamped=dacMode_==DacMode::Csv;
            if(request.timestamped&&ddrAutoRate_->isChecked())request.fallbackPeriod=period;
            else request.period=period;
        }
        ddrFilePreview_->request(std::move(request),reload);
    }catch(const std::exception& e){ddrFilePreview_->clear(errorString(e));}
}
void MercuryGui::refreshDdrPanel(){
    if(!ddrPanel_)return;
    const bool ddr=dacDdrMode(),generated=dacMode_==DacMode::Periodic,timestamped=dacMode_==DacMode::Csv,designed=dacMode_==DacMode::Designed;
    dacPeriodicFields_->setVisible(generated);
    dacBramFields_->setVisible(!ddr);
    dacDutyField_->setVisible(generated&&dacWave_->currentIndex()==int(Wave::Pulse));
    dacConfigSummary_->setVisible(!ddr);
    dacBramActions_->setVisible(!ddr);
    ddrPanel_->setVisible(ddr);ddrActions_->setVisible(ddr);
    ddrSamplesField_->setVisible(generated);
    ddrRateField_->setVisible(!designed);
    ddrAutoRate_->setVisible(timestamped);
    ddrFileRow_->setVisible(!generated&&!designed);
    ddrFile_->setPlaceholderText(timestamped?"time_s,voltage_v CSV":"Unsigned 16-bit codes");
    refreshDdrPreview();
    if(!ddr)return;
    const auto selected=dacSelection(),reserved=system_.ddrReservedMask(),startable=system_.ddrStartableMask();
    const bool single=bitCount(selected)==1;
    const bool running=dacControl_.ddrBusy(),idle=!dacControl_.busy()&&!session_.experimentRunning()&&
        !dacControl_.state().starting&&!dacControl_.state().stopping;
    const bool capable=ddrAvailable();
    QString info;
    if(!system_.supportsDdrPlayback())info="DDR requires a verified V4 UDP connection.";
    else if(!activeLocalPort_)info="Set a fixed local UDP port (e.g. 5002) in Board Connection and reconnect.";
    try{
        if(designed){
            if(!info.isEmpty())info+="\n";
            if(designedWaveform_)info+=QString("Designed waveform: %1 samples | %2 S/s | %3 s")
                .arg(qulonglong(designedWaveform_->waveform.samples.size()))
                .arg(double(DdrDacClockHz)/designedWaveform_->waveform.period,0,'g',8)
                .arg(designedWaveform_->duration(),0,'g',8);
            else info+="Create a waveform in Waveform Designer.";
        }else{
            const auto ticks=ddrPeriodForRate(ddrRate_->value());const auto rate=double(DdrDacClockHz)/ticks;
            if(!info.isEmpty())info+="\n";
            if(generated)info+=QString("Cycle %1 s (%2 Hz)").arg(ddrSamples_->value()/rate,0,'g',6).arg(rate/ddrSamples_->value(),0,'g',6);
            else if(timestamped)info+=ddrAutoRate_->isChecked()?"Irregular timestamps use the entered rate.":"Linear interpolation at the entered rate.";
            else info+=QString("Nominal %1 S/s").arg(rate,0,'g',8);
        }
    }catch(const std::exception&){info+=" | Sample rate outside supported range.";}
    if(ddrInfo_->text()!=info)ddrInfo_->setText(info);
    ddrUpload_->setEnabled(capable&&idle&&single&&!(reserved&selected)&&bool(ddrFilePreview_->prepared()));
    ddrQuery_->setEnabled(capable&&idle&&single);
    ddrStop_->setEnabled(capable&&!running&&selected&&!session_.experimentRunning());
    const auto progress=dacControl_.ddrProgress();
    ddrCancel_->setVisible(running&&progress.upload);ddrCancel_->setEnabled(running&&progress.upload&&!progress.cancelRequested);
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
            detail+=QString("\nConfirmed upload: %1 samples | %2 ticks | %3 S/s | %4 s | %5")
                .arg(upload->samples).arg(upload->period).arg(double(DdrDacClockHz)/upload->period,0,'g',8)
                .arg(double(upload->samples)*upload->period/DdrDacClockHz,0,'g',8).arg(upload->loop?"Loop":"Once");
        }
        if(const auto& query=state.ddrStatus[index]){
            const auto& r=*query;
            detail+=QString("\nLast query: %1 | %2%3 | %4/%5 applied | %6 remaining | Fault flags %7")
                .arg(r.ddr()?"DDR":"BRAM").arg(r.running()?"Running":r.finished()?"Finished":r.stopped()?"Stopped":r.armed()?"Armed":"Idle")
                .arg(r.faulted()?" / Fault":"").arg(r.applied).arg(r.total).arg(r.remaining).arg(sh(r.faults));
            if(r.timestampValid())detail+=QString(" | Last LDAC tick %1").arg(qulonglong(r.timestamp));
        }
    }
    if(ddrStatus_->text()!=detail)ddrStatus_->setText(detail);
}
namespace {
QString dacOutputName(unsigned i){return QString("DAC%1/%2").arg(i/8+1).arg(QChar(char('A'+i%8)));}
bool sameDacWaveform(const DacConfig& a,const DacConfig& b){
    return a.waveform==b.waveform&&a.samples==b.samples&&a.frequencyHz==b.frequencyHz&&a.amplitudeV==b.amplitudeV&&
        a.offsetV==b.offsetV&&a.fullScaleV==b.fullScaleV&&a.clockHz==b.clockHz&&a.dutyPct==b.dutyPct&&a.resetPhase==b.resetPhase;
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
    config.frequencyHz=dacFreq_->value();config.amplitudeV=dacAmp_->value();config.offsetV=dacOffset_->value();
    config.fullScaleV=GuiDacFullScaleV;config.dutyPct=dacDuty_->value();
    config.autoStart=false;config.armOnly=true;config.resetPhase=dacReset_->isChecked();
    return config;
}
DacConfig MercuryGui::dacConfig()const{
    if(dacDdrMode())throw std::runtime_error("Current experiments require Periodic / BRAM waveform settings");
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
    if(restore&&first&&first->fullScaleV==GuiDacFullScaleV){
        const QSignalBlocker b1(dacWave_),b2(dacSamples_),b3(dacFreq_),b4(dacAmp_),b5(dacDuty_),b6(dacReset_),b7(dacOffset_);
        dacWave_->setCurrentIndex(int(first->waveform));dacSamples_->setValue(first->samples);
        dacFreq_->setValue(first->frequencyHz);dacAmp_->setValue(first->amplitudeV);dacOffset_->setValue(first->offsetV);
        dacDuty_->setValue(first->dutyPct);dacReset_->setChecked(first->resetPhase);
    }
    dacSelectionSummary_->setText(count?QString("%1 selected | ").arg(count)+names.join(", ")+(count>6?" ...":""):QString("No channels selected"));
    QString detail;
    if(!count)detail="Select channels above to configure.";
    else if(!known)detail="No locally acknowledged loads. Current fields are an editable template.";
    else if(first&&first->fullScaleV!=GuiDacFullScaleV)detail="Remembered load uses a different DAC scale. Current fields are an editable template.";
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
    dacValidation_->hide();
    if(dacDdrMode()){
        dacDraftValid_=false;dacPreview_->setPlainText("DDR uses the prepared waveform buffer, not a BRAM load packet.");
        refreshDacDashboard();return;
    }
    try{
        const auto config=dacEditorConfig();const auto preview=system_.previewDac(config);
        const auto n=config.samples;const auto clock=config.clockHz;const auto period=preview.period;
        if(!dacSelection())dacPreview_->setPlainText("Select at least one channel for packet preview.");
        else dacPreview_->setPlainText(fromHex(preview.packet)+QString("\nArm-only example packet for first selected output | PERIOD=%1 ticks | actual f=%2 Hz | samples=%3")
            .arg(period).arg(clock/double(period*n),0,'g',10).arg(n));
        std::vector<QPointF> points;points.reserve(preview.samples.size());
        for(std::size_t i=0;i<preview.samples.size();++i)
            points.emplace_back(double(i)*period/clock,double(preview.samples[i])*config.fullScaleV/65535.);
        dacPlot_->setXY(std::move(points),config.fullScaleV,QString("%1 | %2 target(s) | actual f=%3 Hz")
            .arg(dacWave_->currentText()).arg(bitCount(dacSelection())).arg(clock/double(period*n),0,'g',10),"Waveform time (s)",true);
        dacPlot_->resetZoom();dacDraftValid_=dacSelection()!=0;
    }catch(const std::exception& e){
        dacDraftValid_=false;dacPreview_->setPlainText("Invalid DAC settings: "+errorString(e));dacPlot_->clear();
        dacPlot_->setXY({},GuiDacFullScaleV,"Invalid waveform settings","Waveform time (s)");
        dacValidation_->setText(errorString(e));dacValidation_->show();
    }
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
    const bool editable=!busy&&!pending&&!session_.experimentRunning();
    dacEditor_->setEnabled(editable);dacModeSelector_->setEnabled(editable);
    const bool bramLoad=ready&&!dacDdrMode()&&dacDraftValid_&&!(selected&reserved)&&!busy&&!pending&&!session_.experimentRunning();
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
        if(!selected||dacControl_.busy()||dacDdrMode())return;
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
