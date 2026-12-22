#include "main_window.hpp"
#include "adc_page.hpp"
#include "trace_widget.hpp"

namespace xu5gui {
AdcPage::AdcPage(MercuryGui*owner,SpikeUlike& system,int source,QWidget*parent)
    :QWidget(parent),owner_(owner),source_(source),system_(system){
    auto*main=new QVBoxLayout(this);main->setSpacing(6);
    auto* heading=new QHBoxLayout;
    heading->addWidget(visualLabel(QString("ADC%1 acquisition").arg(source_-4),"title"));
    heading->addWidget(visualLabel("AD7266 · Live telemetry","muted"),1);main->addLayout(heading);
    auto*options=new QGroupBox("Channel-pair enable mask");
    auto*g=new QGridLayout(options);
    for(int i=0;i<6;++i){
        auto*box=new guitheme::ChannelToggle(QString("Pair %1: CH%2 + CH%3").arg(i+1).arg(i+1).arg(i+7));
        pairs_[std::size_t(i)]=box;g->setColumnStretch(i%3,1);
        g->addWidget(box,i/3,i%3);
        connect(box,&QPushButton::toggled,this,[this](){setCombo();});
    }
    main->addWidget(options);
    auto*bar=new QHBoxLayout;
    bar->addWidget(visualButton(btn("Send ADC command",this,[this](){sendCommand();}),"primary"));
    bar->addWidget(btn("Activate all",this,[this](){for(auto*b:pairs_)b->setChecked(true);}));
    bar->addWidget(btn("Deactivate all",this,[this](){for(auto*b:pairs_)b->setChecked(false);}));
    bar->addWidget(btn("Clear plots",this,[this](){clearCapture();}));
    recordButton_=btn("Record channels",this,[this](){toggleRecording();});bar->addWidget(recordButton_);
    recordButton_->setToolTip("Start or stop a separate group recording file for selected channels");
    stopAllRecordButton_=btn("Stop all recordings",this,[this](){try{system_.stopAllAdcRecordings(source_-4);owner_->reconcileSignalRecordings(source_-4);}catch(const std::exception& e){errorBox(this,errorString(e));}refreshRecording();});
    stopAllRecordButton_->setEnabled(false);bar->addWidget(stopAllRecordButton_);
    bar->addStretch();main->addLayout(bar);
    recordStatus_=visualLabel("Not recording","muted");recordStatus_->setWordWrap(true);main->addWidget(recordStatus_);
    auto* plotPanel=visualPanel();auto* plotLayout=new QVBoxLayout(plotPanel);
    plotLayout->setContentsMargins(8,6,8,8);plotLayout->setSpacing(5);
    auto* plotBar=new QHBoxLayout;plotBar->addWidget(visualLabel("Live acquisition","heading"),1);
    embeddedMode_=new QComboBox;embeddedMode_->addItems({"Grid","Single"});
    plotBar->addWidget(embeddedMode_);
    plotBar->addWidget(btn("Fit all / Live",this,[this](){
        for(std::size_t i=0;i<embeddedPlots_.size();++i){
            embeddedControls_[i]->pause->setChecked(false);embeddedPlots_[i]->resetZoom();
        }
        embeddedSingleControls_->pause->setChecked(false);embeddedSingle_->resetZoom();
    }));
    plotLayout->addLayout(plotBar);
    auto* detachBar=new QHBoxLayout;
    detachBar->addWidget(lbl("Channel:"));channel_=new QComboBox;detachBar->addWidget(channel_);
    detachSingle_=btn("Open selected in window",this,[this](){
        if(channel_->currentData().isValid())openSingle(channel_->currentData().toInt(),false);
    });detachBar->addWidget(detachSingle_);
    detachBar->addWidget(btn("Open grid in window",this,[this](){openGrid();}));
    detachBar->addStretch();plotLayout->addLayout(detachBar);

    embeddedStack_=new QStackedWidget;
    auto* scroll=new QScrollArea;scroll->setWidgetResizable(true);
    auto* gridBody=new QWidget;embeddedGrid_=new QGridLayout(gridBody);
    embeddedGrid_->setContentsMargins(0,0,0,0);embeddedGrid_->setSpacing(6);
    for(int ch=1;ch<=12;++ch){
        auto i=std::size_t(ch-1);
        auto* card=visualPanel();auto* l=new QVBoxLayout(card);l->setContentsMargins(6,4,6,4);l->setSpacing(3);
        auto* row=new QHBoxLayout;row->addWidget(visualLabel(adcSignalName(source_-4,ch),"heading"),1);
        auto* plot=new TraceWidget(card);plot->setAdcVoltageAxis();plot->setMinimumSize(280,175);
        plot->setFitCallback([this](){invalidatePlots();});
        auto* controls=new AdcDisplayControls(card);
        embeddedControls_[i]=controls;
        bindDisplayControls(controls,plot,ch);
        auto* fit=btn("Fit / Live",card,[plot,controls](){controls->pause->setChecked(false);plot->resetZoom();});
        fit->setToolTip("Reset zoom for this channel only and resume automatic fitting");
        row->addWidget(fit);
        auto* clear=btn("Clear",card,[this,ch](){clearChannelCapture(ch);});
        clear->setToolTip("Clear this signal's local history in every view; acquisition and recording continue.");
        row->addWidget(clear);
        auto* detach=btn("Open window",this,[this,ch](){openSingle(ch,false);});
        detach->setToolTip("Open this channel in a separate window without restarting capture");
        row->addWidget(detach);l->addLayout(row);
        l->addWidget(controls);
        addRecordingControls(row,l,card,ch);l->addWidget(plot,1);
        embeddedCards_[i]=card;embeddedPlots_[i]=plot;card->setParent(gridBody);card->hide();
    }
    scroll->setWidget(gridBody);embeddedStack_->addWidget(scroll);
    auto* singlePanel=visualPanel();auto* singleLayout=new QVBoxLayout(singlePanel);
    singleLayout->setContentsMargins(6,4,6,4);singleLayout->setSpacing(3);
    auto* singleRow=new QHBoxLayout;singleRow->addWidget(visualLabel("Selected channel","heading"),1);
    singleLayout->addLayout(singleRow);
    addRecordingControls(singleRow,singleLayout,singlePanel,0);
    embeddedSingle_=new TraceWidget(singlePanel);embeddedSingle_->setAdcVoltageAxis();embeddedSingle_->setMinimumSize(280,200);
    embeddedSingle_->setFitCallback([this](){invalidatePlots();});
    embeddedSingleControls_=new AdcDisplayControls(singlePanel);
    bindDisplayControls(embeddedSingleControls_,embeddedSingle_,0);
    singleRow->addWidget(btn("Fit / Live",singlePanel,[this](){embeddedSingleControls_->pause->setChecked(false);embeddedSingle_->resetZoom();}));
    auto* clearSingle=btn("Clear",singlePanel,[this](){clearChannelCapture(embeddedChannel_);});
    clearSingle->setToolTip("Clear the selected signal's local history in every view.");
    singleRow->addWidget(clearSingle);
    singleLayout->addWidget(embeddedSingleControls_);
    singleLayout->addWidget(embeddedSingle_,1);embeddedStack_->addWidget(singlePanel);
    noChannels_=visualLabel("Select channel pairs to display ADC traces.","muted");
    noChannels_->setAlignment(Qt::AlignCenter);embeddedStack_->addWidget(noChannels_);
    plotLayout->addWidget(embeddedStack_,1);main->addWidget(plotPanel,1);

    status_=lbl(QString("ADC%1: No telemetry yet.").arg(source_-4));
    status_->setWordWrap(true);main->addWidget(status_);
    auto* logPanel=visualPanel();auto* logLayout=new QVBoxLayout(logPanel);
    auto*note=visualLabel("Live window uses FPGA time bins; Min / Max preserves peaks. Display settings do not affect recording. "
                          "Drag to zoom; double-click to return to live.","muted");
    note->setWordWrap(true);logLayout->addWidget(note);
    log_=new QPlainTextEdit;initLog(log_);log_->setMaximumHeight(130);logLayout->addWidget(log_);
    auto* toggle=btn("Show telemetry log",this,[](){});toggle->setCheckable(true);
    main->addWidget(toggle,0,Qt::AlignLeft);main->addWidget(logPanel);logPanel->hide();
    connect(toggle,&QPushButton::toggled,this,[toggle,logPanel](bool on){
        logPanel->setVisible(on);toggle->setText(on?"Hide telemetry log":"Show telemetry log");
    });
    connect(embeddedMode_,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this](int){updateEmbeddedLayout();});
    connect(channel_,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this](int){updateEmbeddedLayout();});
    setCombo();
}
void AdcPage::toggleRecording(){
    try{
        if(system_.adcRecordingStatus(source_-4).active){system_.stopAdcRecording(source_-4);owner_->reconcileSignalRecordings(source_-4);}
        else{
            QDialog dialog(this);dialog.setWindowTitle("Select ADC channels to record");
            auto* layout=new QVBoxLayout(&dialog);
            layout->addWidget(lbl("Group file is independent of per-plot recordings; acquisition is unchanged."));
            auto* grid=new QGridLayout;std::array<QPushButton*,12> channels{};
            const auto enabled=selected();
            for(int i=0;i<12;++i){
                channels[std::size_t(i)]=new guitheme::ChannelToggle(QString("CH%1").arg(i+1));
                channels[std::size_t(i)]->setChecked(std::find(enabled.begin(),enabled.end(),i+1)!=enabled.end());
                grid->addWidget(channels[std::size_t(i)],i/4,i%4);
            }
            layout->addLayout(grid);
            auto* row=new QHBoxLayout;row->addWidget(btn("Continue",&dialog,[&](){dialog.accept();}));
            row->addWidget(btn("Cancel",&dialog,[&](){dialog.reject();}));layout->addLayout(row);
            if(dialog.exec()!=QDialog::Accepted)return;
            std::uint16_t mask=0;for(int i=0;i<12;++i)if(channels[std::size_t(i)]->isChecked())mask|=std::uint16_t(1u<<i);
            if(!mask)throw std::invalid_argument("Select at least one channel");
            auto path=QFileDialog::getSaveFileName(this,"New ADC recording",QString("ADC%1_%2.xu5sig").arg(source_-4).arg(QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss")),"Signal recording (*.xu5sig)");
            if(path.isEmpty())return;
            std::array<double,4> scale{};scale[source_-5]=owner_->fullScale();
            system_.startAdcRecording(source_-4,mask,std::filesystem::u8path(path.toUtf8().constData()),scale);
        }
    }catch(const std::exception& e){errorBox(this,errorString(e));}
    refreshRecording();
}
void AdcPage::addRecordingControls(QHBoxLayout* row,QVBoxLayout* panel,QWidget* parent,int channel){
    auto* button=btn("Record",parent,[this,channel,parent](){
        const int ch=channel?channel:embeddedChannel_;
        if(ch>0)toggleChannelRecording(ch,parent);
    });
    button->setToolTip("Record this channel independently of acquisition and group recording");
    row->addWidget(button);
    auto* status=visualLabel("Not recording","muted");panel->addWidget(status);
    recordControls_.push_back({channel,button,status});
}
void AdcPage::toggleChannelRecording(int channel,QWidget* parent){
    try{
        const int adc=source_-4;
        if(system_.adcChannelRecordingStatus(adc,channel).active){
            system_.stopAdcChannelRecording(adc,channel);
            if(monitorMode_)owner_->reconcileSignalRecordings(adc);
        }else{
            if(monitorMode_&&!owner_->canRecordSignal(adc,channel))
                throw std::runtime_error("Start this signal before recording.");
            auto name=adcSignalName(adc,channel);
            name.replace('<','_');name.remove('>');
            const auto filename=QString("%1_ADC%2_CH%3_%4.xu5sig").arg(name).arg(adc).arg(channel)
                .arg(QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss_zzz"));
            const auto path=QFileDialog::getSaveFileName(parent,"New channel recording",filename,"Signal recording (*.xu5sig)");
            if(path.isEmpty())return;
            std::array<double,4> scale{};scale[adc-1]=owner_->fullScale();
            system_.startAdcChannelRecording(adc,channel,std::filesystem::u8path(path.toUtf8().constData()),scale);
        }
    }catch(const std::exception& e){errorBox(parent,errorString(e));}
    refreshRecording();
}
// A real icon (not a text glyph) keeps the recording indicator red in
// either theme, independent of the button's foreground color.
void AdcPage::refreshRecording(){
    const int adc=source_-4;
    const auto group=system_.adcRecordingStatus(adc);
    const auto unified=system_.unifiedRecordingStatus();
    const auto unifiedMask=unified.phase==UnifiedRecordingPhase::Recording?unified.selection.adcChannels[adc-1]:0;
    std::array<RecordingStatus,12> statuses;
    QStringList active,errors;
    for(int ch=1;ch<=12;++ch){
        auto& status=statuses[std::size_t(ch-1)];status=system_.adcChannelRecordingStatus(adc,ch);
        if(status.active)active<<QString("CH%1").arg(ch);
        if(!status.error.empty())errors<<QString("CH%1").arg(ch);
    }
    const auto groupText=group.active?QString("Stop group recording"):QString("Record channels");
    setRecordingButton(recordButton_,group.active,groupText);
    stopAllRecordButton_->setEnabled(group.active||!active.isEmpty());
    QString summary=QString("Group: %1 | Individual: %2").arg(recordingText(group),active.isEmpty()?QString("none"):active.join(", "));
    if(!errors.isEmpty())summary+=" | Incomplete: "+errors.join(", ");
    if(recordStatus_->text()!=summary)recordStatus_->setText(summary);
    recordControls_.erase(std::remove_if(recordControls_.begin(),recordControls_.end(),[](const RecordControls& control){
        return control.button.isNull()||control.status.isNull();
    }),recordControls_.end());
    const bool dark=QApplication::palette().color(QPalette::Window).lightness()<128;
    const QString red=dark?"#f3a5a5":"#ad3636";
    for(auto& control:recordControls_){
        const int ch=control.channel?control.channel:embeddedChannel_;
        if(ch<1||ch>12){setRecordingButton(control.button,false,"Record");control.button->setEnabled(false);control.status->setText("No channel selected");continue;}
        const auto& status=statuses[std::size_t(ch-1)];
        if(unifiedMask&(1u<<(ch-1))){
            setRecordingButton(control.button,true,"Unified REC");control.button->setEnabled(false);
            control.status->setText(QString("Unified recording | %1 accepted").arg(qulonglong(unified.adcAccepted[adc-1][ch-1])));
            control.status->setToolTip(QString::fromStdString(unified.writer.path));
            control.status->setStyleSheet(QString("color:%1;font-weight:600;").arg(red));
            continue;
        }
        const bool canRecord=!monitorMode_||status.active||owner_->canRecordSignal(adc,ch);
        if(control.button->isEnabled()!=canRecord)control.button->setEnabled(canRecord);
        const QString buttonText=status.active?"Stop":"Record";
        setRecordingButton(control.button,status.active,buttonText);
        const QString accessible=status.active?"Stop recording":"Start recording";
        if(control.button->accessibleName()!=accessible)control.button->setAccessibleName(accessible);
        const auto seconds=status.elapsedMs/1000;
        const QString duration=QString("%1:%2:%3").arg(qulonglong(seconds/3600),2,10,QChar('0'))
            .arg(qulonglong(seconds/60%60),2,10,QChar('0')).arg(qulonglong(seconds%60),2,10,QChar('0'));
        QString text;
        if(!status.error.empty())text=QString("Incomplete | %1 samples | %2 dropped").arg(qulonglong(status.written)).arg(qulonglong(status.dropped));
        else if(status.path.empty())text="Not recording";
        else text=QString("%1 %2 | %3 samples").arg(status.active?QString("REC"):QString("Saved"),duration).arg(qulonglong(status.written));
        if(!control.channel)text=QString("CH%1 | ").arg(ch)+text;
        if(control.status->text()!=text)control.status->setText(text);
        const QString style=(status.active||!status.error.empty())?QString("color:%1;font-weight:600;").arg(red):QString();
        if(control.status->styleSheet()!=style)control.status->setStyleSheet(style);
        const auto detail=recordingText(status);
        if(control.status->toolTip()!=detail)control.status->setToolTip(detail);
        const QString buttonTip=QString("ADC%1 CH%2 individual recording\n%3").arg(adc).arg(ch).arg(detail);
        if(control.button->toolTip()!=buttonTip)control.button->setToolTip(buttonTip);
    }
}
void AdcPage::clearChannelViews(int ch){
    const auto i=std::size_t(ch-1);
    auto clear=[&](TraceWidget* plot,AdcDisplayControls* controls){
        if(!plot)return;
        if(controls)controls->pause->setChecked(false);
        plot->clear();
        plot->setTrace({},owner_->fullScale(),adcSignalName(source_-4,ch)+" | 0 / 0 points",
                       {},displaySettings_[i].autoY);
    };
    clear(embeddedPlots_[i],embeddedControls_[i]);
    if(embeddedChannel_==ch)clear(embeddedSingle_,embeddedSingleControls_);
    if(gridPlots_.size()==12)clear(gridPlots_[i],gridControls_[i]);
    auto& item=singles_[i];item.baseline=0;
    for(auto* plot:item.plots)clear(plot,item.controls);
}
void AdcPage::clearChannelCapture(int ch){
    if(ch<1||ch>12)return;
    system_.clearAdcChannelHistory(source_-4,ch);
    clearChannelViews(ch);invalidatePlots();
}
void AdcPage::clearCapture(){
    system_.clearAdcPlotHistory(source_-4);
    for(int ch=1;ch<=12;++ch)clearChannelViews(ch);
    if(embeddedChannel_==0&&embeddedSingle_)embeddedSingle_->clear();
    invalidatePlots();
}
void AdcPage::setCombo(){
    lastDrawFrames_=std::numeric_limits<std::uint64_t>::max();
    int previous=channel_->currentData().toInt();auto s=selected();
    {
        const QSignalBlocker blocker(channel_);
        channel_->clear();for(auto ch:s)channel_->addItem(adcSignalName(source_-4,ch),ch);
        int i=channel_->findData(previous);if(i>=0)channel_->setCurrentIndex(i);
    }
    updateEmbeddedLayout();
}
void AdcPage::bindDisplayControls(AdcDisplayControls* controls,TraceWidget* plot,int channel){
    if(channel>0)controls->setSettings(displaySettings_[std::size_t(channel-1)]);
    plot->setSampleDots(controls->settings().sampleDots);
    controls->onSettingsChange(this,[this,controls,channel](){
        const int ch=channel?channel:embeddedChannel_;
        if(ch<1||ch>12)return;
        auto& current=displaySettings_[std::size_t(ch-1)];
        const auto next=controls->settings();
        // A marker-only toggle in an existing Raw view is paint-only;
        // preserve the inspection zoom and pause state.
        const bool dotsOnly=current.sampleDots!=next.sampleDots&&current.method==next.method;
        current=next;
        syncDisplaySettings(ch,controls,dotsOnly);
    });
    connect(controls->pause,&QCheckBox::toggled,this,[this,plot](bool paused){
        if(!paused)plot->resetZoom();
        invalidatePlots();
    });
}
void AdcPage::syncDisplaySettings(int ch,AdcDisplayControls* origin,bool dotsOnly){
    const auto i=std::size_t(ch-1);
    const auto& settings=displaySettings_[i];
    auto sync=[&](AdcDisplayControls* controls,TraceWidget* plot){
        if(!controls||!plot)return;
        if(controls!=origin)controls->setSettings(settings);
        plot->setSampleDots(settings.sampleDots);
        if(!dotsOnly&&!controls->pause->isChecked())plot->resetZoom();
    };
    sync(embeddedControls_[i],embeddedPlots_[i]);
    if(embeddedChannel_==ch)sync(embeddedSingleControls_,embeddedSingle_);
    if(gridPlots_.size()==12)sync(gridControls_[i],gridPlots_[i]);
    auto& item=singles_[i];
    if(item.dialog&&!item.plots.empty())sync(item.controls,item.plots[0]);
    invalidatePlots();
}
void AdcPage::updateEmbeddedLayout(){
    if(!embeddedStack_)return;
    const auto active=selected();
    if(monitorMode_){refreshRecording();invalidatePlots();return;}
    while(auto* item=embeddedGrid_->takeAt(0))delete item;
    for(auto* card:embeddedCards_)card->hide();
    // Use channel number order and compact the selected plots into two columns.
    int index=0;
    for(int ch=1;ch<=12;++ch){
        if(std::find(active.begin(),active.end(),ch)==active.end())continue;
        auto* card=embeddedCards_[std::size_t(ch-1)];
        embeddedGrid_->addWidget(card,index/2,index%2);card->show();++index;
    }
    embeddedGrid_->setColumnStretch(0,1);embeddedGrid_->setColumnStretch(1,1);
    const int channel=channel_->currentData().toInt();
    if(channel!=embeddedChannel_){
        embeddedChannel_=channel;embeddedSingle_->clear();
        if(channel>0)embeddedSingleControls_->setSettings(displaySettings_[std::size_t(channel-1)]);
        embeddedSingle_->setSampleDots(channel>0&&embeddedSingleControls_->settings().sampleDots);
        embeddedSingleControls_->pause->setChecked(false);
    }
    detachSingle_->setEnabled(channel>0);
    embeddedStack_->setCurrentIndex(active.empty()?2:embeddedMode_->currentIndex());
    refreshRecording();invalidatePlots();
}
void AdcPage::sendCommand(){
    try{
        owner_->setAdcSignalRequests(source_-4,AdcAcquisitionManager::channelsForPairs(mask()));
        log(QString("[%1] ADC pair mask=%2 queued").arg(stamp(),sh(mask())));}
    catch(const std::exception&e){errorBox(this,errorString(e));}
}
void AdcPage::openGrid(){
    if(gridWindow_){gridWindow_->raise();gridWindow_->activateWindow();return;}
    auto*dialog=new QDialog(this);dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(QString("ADC%1 - live grid").arg(source_-4));
    dialog->resize(1310,850);
    auto*layout=new QVBoxLayout(dialog);
    auto*bar=new QHBoxLayout;
    bar->addWidget(lbl("Blue: received ADC | Time uses FPGA timestamps"));bar->addStretch();
    bar->addWidget(btn("Fit all / Live",dialog,[this](){
        for(std::size_t i=0;i<gridPlots_.size();++i){
            if(gridControls_[i])gridControls_[i]->pause->setChecked(false);
            if(gridPlots_[i])gridPlots_[i]->resetZoom();
        }
    }));
    layout->addLayout(bar);
    auto*scroll=new QScrollArea;scroll->setWidgetResizable(true);
    auto*body=new QWidget;auto*g=new QGridLayout(body);g->setSpacing(7);
    gridPlots_.clear();
    for(int ch=1;ch<=12;++ch){
        auto* card=visualPanel();auto* col=new QVBoxLayout(card);
        col->setContentsMargins(6,4,6,4);col->setSpacing(3);
        auto* row=new QHBoxLayout;row->addWidget(visualLabel(adcSignalName(source_-4,ch),"heading"),1);
        auto*plot=new TraceWidget(card);plot->setAdcVoltageAxis();plot->setMinimumSize(385,220);
        plot->setFitCallback([this](){invalidatePlots();});
        auto* controls=new AdcDisplayControls(card);
        gridControls_[std::size_t(ch-1)]=controls;
        bindDisplayControls(controls,plot,ch);
        auto* fit=btn("Fit / Live",card,[plot,controls](){controls->pause->setChecked(false);plot->resetZoom();});
        fit->setToolTip("Reset zoom for this channel only and resume automatic fitting");
        row->addWidget(fit);
        auto* clear=btn("Clear",card,[this,ch](){clearChannelCapture(ch);});
        clear->setToolTip("Clear this signal's local history in every view; acquisition and recording continue.");
        row->addWidget(clear);col->addLayout(row);col->addWidget(controls);
        addRecordingControls(row,col,card,ch);col->addWidget(plot,1);
        g->addWidget(card,(ch-1)/3,(ch-1)%3);
        gridPlots_.push_back(plot);
    }
    scroll->setWidget(body);layout->addWidget(scroll,1);
    gridWindow_=dialog;
    connect(dialog,&QObject::destroyed,this,[this](){
        gridWindow_=nullptr;for(auto& controls:gridControls_)controls=nullptr;gridPlots_.clear();
    });
    dialog->show();lastDrawFrames_=std::numeric_limits<std::uint64_t>::max();refresh(owner_->fullScale());
}
void AdcPage::openSingle(int ch,bool restart){
    if(ch<1||ch>12)return;
    auto& item=singles_[std::size_t(ch-1)];
    if(item.dialog){
        item.dialog->raise();item.dialog->activateWindow();
    } else {
        auto*dlg=new QDialog(this);dlg->setAttribute(Qt::WA_DeleteOnClose);
        dlg->setWindowTitle(adcSignalName(source_-4,ch)+" | Live trace");
        dlg->resize(1080,670);
        auto*v=new QVBoxLayout(dlg);v->setContentsMargins(8,8,8,8);v->setSpacing(5);
        auto*h=new QHBoxLayout;
        auto*controls=new AdcDisplayControls(dlg);
        h->addStretch();
        auto* clear=btn("Clear",dlg,[this,ch](){clearChannelCapture(ch);});
        clear->setToolTip("Clear this signal's local history in every view; acquisition and recording continue.");
        h->addWidget(clear);
        auto*plot=new TraceWidget(dlg);plot->setAdcVoltageAxis();plot->setMinimumSize(360,220);
        plot->setFitCallback([this](){invalidatePlots();});
        h->addWidget(btn("Fit / Live",dlg,[plot,controls](){controls->pause->setChecked(false);plot->resetZoom();}));
        v->addWidget(controls);v->addLayout(h);addRecordingControls(h,v,dlg,ch);
        auto* recordStatus=recordControls_.back().status.data();v->removeWidget(recordStatus);h->insertWidget(0,recordStatus);
        recordStatus->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        v->addWidget(plot,1);
        item.dialog=dlg;item.channel=ch;item.controls=controls;item.plots={plot};
        bindDisplayControls(controls,plot,ch);
        connect(dlg,&QObject::destroyed,this,[this,ch](){
            auto& p=singles_[std::size_t(ch-1)];p.dialog=nullptr;p.plots.clear();p.controls=nullptr;p.baseline=0;
        });
        dlg->show();
    }
    if(restart){
        const auto count=system_.adcStatistics(source_-4).counts[std::size_t(ch-1)];
        item.baseline=count?count-1:0;
        if(item.controls)item.controls->pause->setChecked(false);
        for(auto* p:item.plots)p->resetZoom();
        if(!monitorMode_&&!selected().empty()&&owner_->isOpen())sendCommand();
    }
    lastDrawFrames_=std::numeric_limits<std::uint64_t>::max();refresh(owner_->fullScale());
}
void AdcPage::refresh(double fullScale){
    refreshRecording();
    const auto stats=system_.adcStatistics(source_-4);
    if(stats.frames!=lastCount_){
        lastCount_=stats.frames;
        QString latest;
        for(int i=0;i<12;++i)if(stats.counts[std::size_t(i)]){
            if(!latest.isEmpty())latest+=" ";
            latest+=QString("CH%1=%2").arg(i+1).arg(sh(stats.lastCodes[std::size_t(i)],3));
        }
        status_->setText(QString("ADC%1 | TM V%2 | frames=%3 | FPGA t=%4 s | %5")
            .arg(source_-4).arg(stats.version).arg(qulonglong(stats.frames)).arg(stats.lastTimeSeconds,0,'f',6)
            .arg(latest));
        if(lastVersion_!=stats.version){lastVersion_=stats.version;
            if(stats.frames)log(QString("[%1] TM V%2 received; V4: 64-bit / V3: 32-bit / V1: 16-bit FPGA time.").arg(stamp()).arg(stats.version));
        }
    }
    // Visibility changes invalidate the shared refresh gate even when no new
    // frames arrive. Hidden embedded tabs do not fetch or prepare plot data.
    const bool monitorVisible=monitorMode_&&std::any_of(embeddedCards_.begin(),embeddedCards_.end(),
        [](QWidget* card){return card&&card->isVisible();});
    const bool embeddedVisible=monitorMode_?monitorVisible:
        (isVisible()&&embeddedStack_->isVisible()&&embeddedStack_->currentIndex()!=2);
    const bool gridVisible=gridWindow_&&gridWindow_->isVisible()&&gridPlots_.size()==12;
    std::uint32_t visible=(embeddedVisible?1u:0u)|(gridVisible?2u:0u);
    for(int ch=1;ch<=12;++ch){
        const auto& item=singles_[std::size_t(ch-1)];
        if(item.dialog&&item.dialog->isVisible()&&!item.plots.empty())visible|=1u<<(ch+1);
    }
    if(stats.frames==lastDrawFrames_&&fullScale==lastFullScale_&&visible==lastVisiblePlots_)return;
    lastDrawFrames_=stats.frames;lastFullScale_=fullScale;lastVisiblePlots_=visible;
    if(!visible)return;
    const auto active=selected();
    // Share identical live window queries between views during this refresh.
    struct CachedWindow {
        int ch;double duration,rate;DisplayReduction reduction;std::size_t bins;
        std::uint64_t baseline;AdcDisplayWindow data;
    };
    std::vector<CachedWindow> cache;
    auto draw=[&](TraceWidget* plot,int ch,AdcDisplayControls* controls,std::uint64_t baseline){
        if(!controls||controls->pause->isChecked()||plot->zoomLocked())return;
        const auto i=std::size_t(ch-1);
        const auto& settings=displaySettings_[i];
        const bool autoY=settings.autoY;
        const double duration=settings.seconds(),rate=settings.displayRate();
        const auto reduction=settings.reduction();
        // All raw views can reuse the same query regardless of plot width.
        const auto bins=std::size_t(reduction!=DisplayReduction::Raw&&rate==0?
            std::clamp(plot->width()-80,64,2000):2000);
        auto it=std::find_if(cache.begin(),cache.end(),[&](const CachedWindow& w){
            return w.ch==ch&&w.duration==duration&&w.rate==rate&&w.reduction==reduction&&w.bins==bins&&w.baseline==baseline;
        });
        if(it==cache.end()){
            cache.push_back({ch,duration,rate,reduction,bins,baseline,
                system_.windowAdc(source_-4,ch,[&](){
                    if(monitorMode_&&!(mask()&adcSignalPairBit(ch))){
                        const auto last=system_.recentAdc(source_-4,ch,1,baseline);
                        if(!last.empty())return last.back().t;
                    }
                    return sharedTimestampVersion(Byte(stats.version))?std::max(stats.latestTimeSeconds,system_.latestFpgaTime()):stats.latestTimeSeconds;
                }(),duration,rate,reduction,bins,baseline)});
            it=std::prev(cache.end());
        }
        const auto& w=it->data;
        QString title=QString("%1 | %2 / %3 points%4%5")
            .arg(adcSignalName(source_-4,ch)).arg(qulonglong(w.samples.size())).arg(qulonglong(w.rawCount))
            .arg(w.historicalCount?" | 1 ms history":"")
            .arg(w.rateLimited?" | display cap":"");
        if(reduction==DisplayReduction::Raw){
            title=QString("%1 | Raw: %2 points%3")
                .arg(adcSignalName(source_-4,ch)).arg(qulonglong(w.samples.size()))
                .arg(w.rawHistoryLimited?" | older raw history unavailable":"");
        }
        plot->setSampleDots(settings.sampleDots);
        plot->setTrace(w.samples,fullScale,title,{},autoY,&w,true,reduction==DisplayReduction::Raw);
    };
    if(embeddedVisible){
        if(monitorMode_||embeddedStack_->currentIndex()==0){
            for(int ch:active)if(!monitorMode_||embeddedCards_[std::size_t(ch-1)]->isVisible())draw(embeddedPlots_[std::size_t(ch-1)],ch,embeddedControls_[std::size_t(ch-1)],0);
        }else if(embeddedChannel_>0)draw(embeddedSingle_,embeddedChannel_,embeddedSingleControls_,0);
    }
    if(gridVisible){
        for(int ch=1;ch<=12;++ch){
            auto* plot=gridPlots_[std::size_t(ch-1)];
            bool selected=std::find(active.begin(),active.end(),ch)!=active.end();
            plot->parentWidget()->setVisible(selected);
            if(selected)draw(plot,ch,gridControls_[std::size_t(ch-1)],0);
        }
    }
    for(int ch=1;ch<=12;++ch){
        auto& item=singles_[std::size_t(ch-1)];
        if(!item.dialog||!item.dialog->isVisible()||item.plots.empty())continue;
        if(item.baseline>stats.counts[std::size_t(ch-1)])item.baseline=0;
        draw(item.plots[0],ch,item.controls,item.baseline);
    }
}
} // namespace xu5gui
