#include "main_window.hpp"
#include "adc_page.hpp"
#include "trace_widget.hpp"

namespace xu5gui {
QWidget* MercuryGui::buildAdc(){
    auto* widget=new QWidget;auto* layout=new QVBoxLayout(widget);
    layout->setSpacing(9);
    auto* heading=new QHBoxLayout;
    heading->addWidget(visualLabel("Signal Monitor","title"));
    heading->addWidget(visualLabel("Live characterization","muted"),1);
    layout->addLayout(heading);
    auto* metrics=new QHBoxLayout;metrics->setSpacing(8);
    const std::array<QString,5> names{{"Available","Visible","Enabled","Receiving","Recording"}};
    for(std::size_t i=0;i<names.size();++i){
        auto* panel=visualPanel();panel->setObjectName("signalMetric");metricPanels_[i]=panel;
        auto* v=new QVBoxLayout(panel);
        v->setContentsMargins(13,9,13,9);v->setSpacing(3);
        v->addWidget(visualLabel(names[i],"muted"));
        signalMetrics_[i]=visualLabel(i==0?QString::number(int(AdcSignals.size())):QString("0"),"title");
        v->addWidget(signalMetrics_[i]);metrics->addWidget(panel,1);
    }
    signalMetrics_[1]->setToolTip("Visible cards only; selection does not send hardware commands.");
    signalMetrics_[2]->setToolTip("Explicit acquisition requests, including hidden cards.");
    signalMetrics_[3]->setToolTip("Physical channels with recent samples, including paired and unsolicited channels.");
    signalMetrics_[4]->setToolTip("Unique signals included in active individual or group recordings.");
    layout->addLayout(metrics);
    heading->addWidget(visualLabel("FPGA time","muted"));
    widget->setToolTip("ADC3 names describe PCB wiring. Verify the FPGA image uses physical ADC3, not the sine model.");
    auto* splitter=new QSplitter(Qt::Horizontal);layout->addWidget(splitter,1);
    auto* selector=visualPanel();auto* left=new QVBoxLayout(selector);left->setContentsMargins(10,10,10,10);left->setSpacing(6);
    left->addWidget(visualLabel("Circuits","heading"));
    signalSearch_=new QLineEdit;signalSearch_->setPlaceholderText("Search signal, circuit or chip pin");
    signalSearch_->setClearButtonEnabled(true);left->addWidget(signalSearch_);
    auto* circuitScroll=new QScrollArea; circuitScroll->setWidgetResizable(true);
    circuitScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* circuitBody=new QWidget; auto* circuitsLayout=new QVBoxLayout(circuitBody);
    circuitsLayout->setContentsMargins(0,2,3,2);circuitsLayout->setSpacing(6);
    circuitScroll->setWidget(circuitBody);left->addWidget(circuitScroll,1);
    selector->setMinimumWidth(280);
    auto* actions=new QHBoxLayout;
    auto* startSelected=visualButton(btn("Start selected",this,[this](){startSelectedSignals();}),"primary");
    startSelected->setToolTip("Enable visible signals without stopping existing acquisition requests.");
    actions->addWidget(startSelected);
    actions->addWidget(btn("Clear view",this,[this](){
        for(auto* item:signalItems_){const QSignalBlocker blocker(item);item->setChecked(false);}
        updateSignalSelection();
    }));
    left->addLayout(actions);
    left->addWidget(btn("ADC sampling rates",this,[this](){showAdcRates();}));
    auto* stopAcquisition=visualButton(btn("Stop all acquisition",this,[this](){stopAllSignalAcquisition();}),"danger");
    stopAcquisition->setToolTip("Send a zero pair mask to all four ADCs. Keep selected signals and plot history; finalize any active ADC recordings after confirmation.");
    left->addWidget(stopAcquisition);
    signalSelectionStatus_=visualLabel("No signals selected","muted");signalSelectionStatus_->setWordWrap(true);
    left->addWidget(signalSelectionStatus_);splitter->addWidget(selector);
    auto* right=visualPanel();auto* rightLayout=new QVBoxLayout(right);rightLayout->setContentsMargins(10,10,10,10);rightLayout->setSpacing(8);
    auto* bar=new QHBoxLayout;
    bar->addWidget(visualLabel("Live workspace","heading"),1);
    auto* columns=new QComboBox;columns->addItems({"1 column","2 columns","3 columns"});columns->setCurrentIndex(1);
    columns->setToolTip("Change plot card density");
    connect(columns,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this](int i){signalColumns_=i+1;layoutSignalCards();});
    bar->addWidget(columns);
    auto* pauseAll=btn("Pause plots",this,[this](){
        for(auto* page:adcPages_)for(int ch:page->monitorSelected_)page->embeddedControls_[ch-1]->pause->setChecked(true);
    });
    pauseAll->setToolTip("Freeze plot display only; ADC acquisition and recording continue.");
    bar->addWidget(pauseAll);
    bar->addWidget(btn("Fit all / Live",this,[this](){
        for(auto* p:adcPages_)for(std::size_t i=0;i<12;++i){
            p->embeddedControls_[i]->pause->setChecked(false);p->embeddedPlots_[i]->resetZoom();
        }
    }));
    auto* clearAll=btn("Clear all plots",this,[this](){
        if(QMessageBox::question(this,"Clear all plots",
            "Delete local plot history for all 48 ADC signals, including hidden cards and detached plots? Acquisition and recordings will continue.",
            QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes)return;
        for(auto* page:adcPages_)if(page)page->clearCapture();
    });
    clearAll->setToolTip("Clear local history for all ADC channels, including hidden signals.");
    bar->addWidget(clearAll);
    bar->addWidget(btn("Record enabled",this,[this](){
        try{
            acquisition_.syncSession();updateAcquisitionUi();
            const auto connection=system_.status();
            if(!connection.udp||connection.phase!=ConnectionPhase::Connected)
                throw std::runtime_error("Wait for verified UDP connection before recording");
            const auto session=system_.unifiedRecordingStatus();
            if(session.phase==UnifiedRecordingPhase::Recording||session.phase==UnifiedRecordingPhase::Finalizing)
                throw std::runtime_error("Stop the current recording session first");
            RecordingSelection selection;selection.adcChannels=acquisition_.requestedChannels();
            if(selection.empty())throw std::runtime_error("Start signals before recording");
            for(int adc=1;adc<=4;++adc)if(selection.adcChannels[adc-1]){
                const auto& state=acquisition_.state(adc);
                const auto required=adcPairsForChannels(selection.adcChannels[adc-1]);
                if(!state.commandKnown||(state.commandedPairs&required)!=required)
                    throw std::runtime_error("Start the enabled signals before recording");
            }
            const auto filename=QFileDialog::getSaveFileName(this,"Record enabled signals",
                "signals_"+QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss_zzz")+".xu5sig","Signal recording (*.xu5sig)");
            if(filename.isEmpty())return;
            std::array<double,4> scale;scale.fill(fullScale());
            startManagedRecording(std::filesystem::u8path(filename.toUtf8().constData()),selection,scale);
            signalSelectionStatus_->setText("Recording enabled signals in one shared file");
            if(recordingTab_>=0)tabs_->setCurrentIndex(recordingTab_);
        }catch(const std::exception& e){errorBox(this,errorString(e));}
        refreshRecording();refreshSignalDashboard();
    }));
    bar->addWidget(btn("Hardware diagnostics",this,[this](){
        auto* dialog=new QDialog(this);dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->setWindowTitle("ADC hardware diagnostics");dialog->resize(760,520);
        auto* layout=new QVBoxLayout(dialog);
        auto* output=new QPlainTextEdit(dialog);output->setReadOnly(true);layout->addWidget(output);
        auto* timer=new QTimer(dialog);timer->setInterval(500);
        auto refresh=[this,output](){
            QStringList lines;
            for(int adc=1;adc<=4;++adc){
                const auto st=system_.adcStatistics(adc);
                lines<<QString("ADC%1 | frames %2 | queued pair mask %3")
                    .arg(adc).arg(qulonglong(st.frames)).arg((acquisition_.state(adc).commandKnown?sh(acquisition_.state(adc).commandedPairs):QString("Unknown")));
                lines<<QString("Group recording: %1").arg(recordingText(system_.adcRecordingStatus(adc)));
                for(int ch=1;ch<=12;++ch){
                    const auto* sig=findAdcSignal(adc,ch);
                    lines<<QString("  CH%1 %2 %3 | samples %4 | %5")
                        .arg(ch).arg(signalString(sig->input)).arg(signalString(sig->name))
                        .arg(qulonglong(st.counts[ch-1])).arg(recordingText(system_.adcChannelRecordingStatus(adc,ch)));
                }
            }
            const auto scroll=output->verticalScrollBar()->value();
            output->setPlainText(lines.join("\n"));output->verticalScrollBar()->setValue(scroll);
        };
        auto* timingControls=new QHBoxLayout;
        auto* timingSignal=new QComboBox(dialog);
        for(const auto& sig:AdcSignals)timingSignal->addItem(signalString(sig.id));
        timingControls->addWidget(timingSignal,1);
        auto* timingButton=btn("Timing snapshot",dialog,[this,timingSignal,dialog](){
            const auto i=timingSignal->currentIndex();
            if(i<0||std::size_t(i)>=AdcSignals.size())return;
            const auto& sig=AdcSignals[std::size_t(i)];
            const auto q=system_.adcTiming(sig.adc,sig.channel);
            QString result=QString("Up to %1 retained raw samples; FPGA timestamps (V4: conversion start; legacy: telemetry time).\n\n"
                                   "Samples: %2 | Span: %3 s\nRepeated timestamps: %4 | Backward arrivals: %5")
                .arg(qulonglong(AdcTimingSnapshotLimit)).arg(qulonglong(q.samples)).arg(q.spanSeconds,0,'g',6)
                .arg(qulonglong(q.repeatedTimes)).arg(qulonglong(q.backwardSteps));
            if(q.spanSeconds>0)result+=QString("\nReceived rate: %1 samples/s").arg(q.receivedRateHz,0,'f',1);
            else result+="\nReceived rate: unavailable";
            if(q.positiveIntervals)result+=QString("\nMedian interval: %1 us\n99th percentile: %2 us\nMaximum interval: %3 us")
                .arg(q.medianSeconds*1e6,0,'g',6).arg(q.p99Seconds*1e6,0,'g',6).arg(q.maxSeconds*1e6,0,'g',6);
            else result+="\nPositive intervals: unavailable";
            QMessageBox::information(dialog,signalString(sig.id),result);
        });
        timingControls->addWidget(timingButton);layout->addLayout(timingControls);
        connect(timer,&QTimer::timeout,dialog,refresh);refresh();timer->start();dialog->show();
    }));
    bar->addWidget(btn("Stop all ADC recordings",this,[this](){
        const auto session=system_.unifiedRecordingStatus();
        if(session.phase==UnifiedRecordingPhase::Recording&&
           std::any_of(session.selection.adcChannels.begin(),session.selection.adcChannels.end(),[](auto mask){return mask!=0;})){
            if(QMessageBox::question(this,"Stop unified session","This will also finalize the shared ADC/AER file. Continue?",
                QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes)return;
            try{session_.stopUnifiedRecording();}catch(const std::exception& e){errorBox(this,errorString(e));return;}
        }
        QStringList failures;
        for(int adc=1;adc<=4;++adc)try{
            system_.stopAllAdcRecordings(adc);
            reconcileSignalRecordings(adc);
        }catch(const std::exception& e){failures<<QString("ADC%1: %2").arg(adc).arg(errorString(e));}
        if(!failures.isEmpty())errorBox(this,failures.join("\n"));
        refreshSignalDashboard();
    }));
    rightLayout->addLayout(bar);
    addUnifiedRecordingPanel(rightLayout,right);
    auto* scroll=new QScrollArea;scroll->setWidgetResizable(true);
    signalMonitor_=new QWidget;signalGrid_=new QGridLayout(signalMonitor_);
    signalGrid_->setAlignment(Qt::AlignTop);signalGrid_->setSpacing(8);
    signalEmpty_=visualLabel("Select signals in the circuit sidebar to show cards. Start acquisition from each card or Start selected.","muted");
    signalEmpty_->setWordWrap(true);signalEmpty_->setAlignment(Qt::AlignCenter);signalEmpty_->setMinimumHeight(140);
    scroll->setWidget(signalMonitor_);rightLayout->addWidget(scroll,1);splitter->addWidget(right);
    splitter->setStretchFactor(0,0);splitter->setStretchFactor(1,1);splitter->setSizes({325,950});
    // Reuse the original cards, display settings, recording controls and refresh
    // implementation. The hidden per-ADC pages continue to own detached windows.
    for(int i=0;i<4;++i){
        auto* page=new AdcPage(this,system_,i+5,widget);page->hide();
        page->monitorMode_=true;adcPages_[std::size_t(i)]=page;
        for(auto* card:page->embeddedCards_){card->setParent(signalMonitor_);card->hide();}
    }
    for(std::size_t g=0;g<SignalGroups.size();++g){
        const auto group=SignalGroups[g];auto& section=circuitCards_[g];
        section.frame=new QFrame;section.frame->setObjectName("circuitCard");
        auto* cardLayout=new QVBoxLayout(section.frame);cardLayout->setContentsMargins(7,4,7,5);cardLayout->setSpacing(3);
        auto* headerRow=new QHBoxLayout;headerRow->setSpacing(4);
        section.header=new QToolButton;section.header->setText(signalString(group));
        section.header->setCheckable(true);section.header->setChecked(g==0);
        section.header->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        section.header->setArrowType(g==0?Qt::DownArrow:Qt::RightArrow);
        section.header->setCursor(Qt::PointingHandCursor);
        section.header->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
        section.header->setAccessibleName(signalString(group)+" signals");
        headerRow->addWidget(section.header,1);
        section.count=visualLabel("0/0","muted");section.count->setAlignment(Qt::AlignCenter);
        headerRow->addWidget(section.count);cardLayout->addLayout(headerRow);
        section.body=new QWidget;auto* list=new QVBoxLayout(section.body);
        list->setContentsMargins(8,0,0,1);list->setSpacing(3);
        auto* selectRow=new QHBoxLayout;selectRow->addStretch();
        section.selectAll=btn("Select all",section.frame,[this,g](){
            auto& current=circuitCards_[g];
            const bool all=std::all_of(current.indices.begin(),current.indices.end(),[this](std::size_t i){return signalItems_[i]->isChecked();});
            for(auto i:current.indices){const QSignalBlocker blocker(signalItems_[i]);signalItems_[i]->setChecked(!all);}
            updateSignalSelection();
        });
        section.selectAll->setToolTip("Select or clear every signal in this circuit, including filtered signals");
        selectRow->addWidget(section.selectAll);list->addLayout(selectRow);
        cardLayout->addWidget(section.body);section.body->setVisible(g==0);
        connect(section.header,&QToolButton::toggled,this,[this,g](bool open){
            auto& current=circuitCards_[g];current.header->setArrowType(open?Qt::DownArrow:Qt::RightArrow);
            current.body->setVisible(open||!signalSearch_->text().trimmed().isEmpty());
        });
        circuitsLayout->addWidget(section.frame);
        for(std::size_t i=0;i<AdcSignals.size();++i){
            const auto& sig=AdcSignals[i];if(sig.circuit!=group)continue;
            section.indices.push_back(i);
            auto* item=new QPushButton;item->setCheckable(true);item->setAutoExclusive(false);
            item->setCursor(Qt::PointingHandCursor);item->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
            item->setAccessibleName(signalString(sig.name));item->setToolTip(adcSignalDetail(sig));signalItems_[i]=item;
            list->addWidget(item);
            connect(item,&QPushButton::toggled,this,[this](bool){updateSignalSelection();});
            auto* card=adcPages_[sig.adc-1]->embeddedCards_[sig.channel-1];
            card->setObjectName("signalPlotCard");card->setToolTip(adcSignalDetail(sig));signalCards_[i]=card;
            auto* page=adcPages_[sig.adc-1];const auto ch=std::size_t(sig.channel-1);
            auto* controls=page->embeddedControls_[ch];auto* plot=page->embeddedPlots_[ch];
            auto* v=qobject_cast<QVBoxLayout*>(card->layout());
            // Preserve the record button and status created by AdcPage.
            QPushButton* record=nullptr;QLabel* recordStatus=nullptr;
            for(const auto& rc:page->recordControls_)if(rc.channel==sig.channel&&rc.button&&rc.button->parentWidget()==card){
                record=rc.button.data();recordStatus=rc.status.data();break;
            }
            auto* oldRow=v->takeAt(0);auto* oldLayout=oldRow->layout();
            if(oldLayout){
                while(auto* entry=oldLayout->takeAt(0)){
                    if(auto* w=entry->widget();w&&w!=record)w->hide();
                    delete entry;
                }
            }
            delete oldRow;
            while(auto* entry=v->takeAt(0))delete entry;
            v->setContentsMargins(10,8,10,8);v->setSpacing(4);
            auto* header=new QHBoxLayout;header->setSpacing(8);
            signalTitles_[i]=visualLabel(shortSignalName(sig),"heading");
            header->addWidget(signalTitles_[i],0,Qt::AlignVCenter);
            signalCircuitLabels_[i]=visualLabel(signalString(sig.circuit),"muted");
            header->addWidget(signalCircuitLabels_[i],0,Qt::AlignVCenter);
            header->addStretch(1);
            signalStates_[i]=visualLabel("Idle","muted");header->addWidget(signalStates_[i]);
            signalValues_[i]=visualLabel("-- V","title");header->addWidget(signalValues_[i]);
            auto* detail=btn("Info",card,[card,sig](){QMessageBox::information(card,shortSignalName(sig),adcSignalDetail(sig));});
            detail->setToolTip(adcSignalDetail(sig));header->addWidget(detail);
            auto* hideCard=btn(QString::fromUtf8("\xc3\x97"),card,[this,i](){
                // Use the existing visibility toggle. Acquisition and recording
                // requests are deliberately independent of card visibility.
                signalItems_[i]->setChecked(false);
            });
            hideCard->setAccessibleName("Hide "+shortSignalName(sig)+" card");
            hideCard->setToolTip("Hide signal card (acquisition and recording continue)");
            hideCard->setFixedWidth(28);
            header->addWidget(hideCard);v->addLayout(header);
            plot->setCircuit(sig.circuit);plot->setMinimumSize(250,170);v->addWidget(plot,1);
            auto* footer=new QHBoxLayout;
            auto* start=btn("Start",card,[this,i](){toggleSignalAcquisition(i);});
            start->setMinimumWidth(60);signalStartButtons_[i]=start;footer->addWidget(start);
            if(record)footer->addWidget(record);
            auto* pause=btn("Pause",card,[controls](){controls->pause->setChecked(!controls->pause->isChecked());});
            connect(controls->pause,&QCheckBox::toggled,pause,[pause](bool on){pause->setText(on?"Resume":"Pause");});
            footer->addWidget(pause);
            footer->addWidget(btn("Fit",card,[plot,controls](){controls->pause->setChecked(false);plot->resetZoom();}));
            auto* clear=btn("Clear",card,[page,sig](){page->clearChannelCapture(sig.channel);});
            clear->setToolTip("Clear this signal's raw and reduced local history in every view. Acquisition and recording continue.");
            footer->addWidget(clear);
            footer->addStretch();
            auto* settings=btn("Settings",card,[controls](){controls->setVisible(controls->isHidden());});
            footer->addWidget(settings);
            footer->addWidget(btn("Open",card,[page,sig](){page->openSingle(sig.channel,false);}));
            v->addLayout(footer);
            if(recordStatus)v->addWidget(recordStatus);
            v->insertWidget(1,controls);controls->pause->hide();controls->hide();
            card->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);
        }
    }
    circuitsLayout->addStretch();
    connect(signalSearch_,&QLineEdit::textChanged,this,[this](){filterSignalCircuits();});
    signalLastRxMs_.fill(-1);signalRequestMs_.fill(-1);
    updateSignalSelection();styleSignalMonitor();return widget;
}
void MercuryGui::filterSignalCircuits(){
    const auto query=signalSearch_->text().trimmed();
    for(std::size_t g=0;g<circuitCards_.size();++g){
        auto& section=circuitCards_[g];bool any=false;
        for(auto i:section.indices){
            const auto& sig=AdcSignals[i];
            const bool match=query.isEmpty()||shortSignalName(sig).contains(query,Qt::CaseInsensitive)||
                signalString(sig.name).contains(query,Qt::CaseInsensitive)||adcSignalDetail(sig).contains(query,Qt::CaseInsensitive);
            signalItems_[i]->setVisible(match);any|=match;
        }
        section.frame->setVisible(any);
        const bool open=section.header->isChecked()||!query.isEmpty();
        section.body->setVisible(open);section.header->setArrowType(open?Qt::DownArrow:Qt::RightArrow);
    }
}
void MercuryGui::updateCircuitCounts(){
    for(std::size_t g=0;g<circuitCards_.size();++g){
        auto& section=circuitCards_[g];int selected=0;
        for(auto i:section.indices){
            auto* item=signalItems_[i];const bool on=item->isChecked();if(on)++selected;
            updateSignalItemLabel(i);
        }
        section.count->setText(QString("%1/%2").arg(selected).arg(int(section.indices.size())));
        section.selectAll->setText(selected==int(section.indices.size())?"Clear all":"Select all");
        const guitheme::Theme theme(QApplication::palette().color(QPalette::Window).lightness()<128);
        const auto style=accentPanelStyle("circuitCard",theme,circuitColor(SignalGroups[g],theme.dark),selected>0);
        if(section.frame->styleSheet()!=style)section.frame->setStyleSheet(style);
    }
}
void MercuryGui::styleSignalMonitor(){
    if(!metricPanels_[0])return;
    const guitheme::Theme theme(QApplication::palette().color(QPalette::Window).lightness()<128);
    const std::array<QColor,5> accents{{theme.blue(),circuitColor("SA",theme.dark),theme.blue(),theme.green(),theme.red()}};
    for(std::size_t i=0;i<metricPanels_.size();++i){
        metricPanels_[i]->setStyleSheet(accentPanelStyle("signalMetric",theme,accents[i],true));
        signalMetrics_[i]->setStyleSheet(QString("color:%1;").arg(accents[i].name()));
    }
    for(std::size_t g=0;g<circuitCards_.size();++g){
        auto& section=circuitCards_[g];const auto accent=circuitColor(SignalGroups[g],theme.dark);
        section.header->setStyleSheet(QString("QToolButton {text-align:left;background:transparent;border:0;padding:5px 2px;color:%1;font-weight:650;}"
            "QToolButton:hover {background:%2;border-radius:5px;} QToolButton:focus {border:1px dashed %3;}")
            .arg(theme.ink.name(),theme.soft.name(),accent.name()));
        section.count->setStyleSheet(accentPillStyle(theme,accent));
        section.selectAll->setStyleSheet(QString("QPushButton {background:transparent;color:%1;border:1px solid %2;border-radius:5px;padding:2px 6px;font-size:11px;}"
            "QPushButton:hover {background:%3;}").arg(accent.name(),theme.border.name(),theme.soft.name()));
        for(auto i:section.indices)signalItems_[i]->setStyleSheet(signalButtonStyle(theme,accent));
    }
    updateCircuitCounts();
    for(std::size_t i=0;i<AdcSignals.size();++i){
        const auto accent=circuitColor(AdcSignals[i].circuit,theme.dark);
        signalCards_[i]->setStyleSheet(accentPanelStyle("signalPlotCard",theme,accent,true));
        signalTitles_[i]->setStyleSheet(QString("color:%1;").arg(accent.name()));
        signalValues_[i]->setStyleSheet(QString("color:%1;").arg(accent.name()));
        signalCircuitLabels_[i]->setStyleSheet(accentPillStyle(theme,accent));
    }
    refreshSignalDashboard();
}
void MercuryGui::updateSignalItemLabel(std::size_t i){
    auto* item=signalItems_[i];const auto state=signalStates_[i]->text();
    auto label=(item->isChecked()?QString::fromUtf8("\xe2\x98\x91  "):QString::fromUtf8("\xe2\x98\x90  "))+shortSignalName(AdcSignals[i]);
    if(state!="Idle")label+="  | "+state;
    if(item->text()!=label)item->setText(label);
}
void MercuryGui::updateSignalSelection(){
    std::array<std::vector<int>,4> channels;
    int count=0;
    for(const auto& section:circuitCards_)for(auto i:section.indices){
        if(!signalItems_[i]->isChecked())continue;
        const auto& sig=AdcSignals[i];channels[sig.adc-1].push_back(sig.channel);++count;
    }
    for(std::size_t i=0;i<4;++i)adcPages_[i]->setMonitorSelection(channels[i],acquisition_.states()[i].commandKnown?acquisition_.states()[i].commandedPairs:0);
    updateCircuitCounts();layoutSignalCards();
    signalMetrics_[1]->setText(QString::number(count));
    signalSelectionStatus_->setText(QString("%1 visible | Start from cards; hiding does not stop acquisition").arg(count));
    refreshSignalDashboard();
}
void MercuryGui::layoutSignalCards(){
    if(!signalGrid_)return;
    while(auto* item=signalGrid_->takeAt(0))delete item;
    signalEmpty_->hide();
    for(int col=0;col<3;++col)signalGrid_->setColumnStretch(col,col<signalColumns_?1:0);
    int count=0;
    for(const auto& section:circuitCards_)for(auto i:section.indices){
        if(!signalItems_[i]->isChecked()){signalCards_[i]->hide();continue;}
        signalGrid_->addWidget(signalCards_[i],count/signalColumns_,count%signalColumns_);
        signalCards_[i]->show();++count;
    }
    if(!count){signalGrid_->addWidget(signalEmpty_,0,0,1,signalColumns_);signalEmpty_->show();}
}
void MercuryGui::showAdcRates(){
    if(adcRateDialog_){adcRateDialog_->raise();adcRateDialog_->activateWindow();return;}
    auto* dialog=new QDialog(this);adcRateDialog_=dialog;dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle("ADC sampling rates");dialog->resize(760,390);
    auto* layout=new QVBoxLayout(dialog);
    auto* note=visualLabel("Set samples/s per enabled channel, independently for each ADC. All enabled pairs on an ADC share its conversion scheduler.","muted");
    note->setWordWrap(true);layout->addWidget(note);
    auto* availability=visualLabel("Waiting for verified V4 telemetry","muted");availability->setWordWrap(true);layout->addWidget(availability);
    auto* grid=new QGridLayout;grid->setColumnStretch(3,1);grid->setColumnStretch(4,2);
    grid->addWidget(visualLabel("ADC","muted"),0,0);
    grid->addWidget(visualLabel("Target (S/s/ch)","muted"),0,1);
    grid->addWidget(visualLabel("Configure","muted"),0,2);
    grid->addWidget(visualLabel("Host queued settings","muted"),0,3);
    grid->addWidget(visualLabel("Last hardware readback","muted"),0,4);
    std::array<QDoubleSpinBox*,4> rates{};
    std::array<QPushButton*,4> apply{},defaults{};
    std::array<QLabel*,4> queued{},readbacks{};
    for(int i=0;i<4;++i){
        const int adc=i+1;
        grid->addWidget(visualLabel(QString("ADC%1").arg(adc),"heading"),i+1,0);
        rates[i]=dbl(acquisition_.state(adc).targetChannelRateHz>0?acquisition_.state(adc).targetChannelRateHz:10000,
                     0.004, double(AdcClockHz)/AdcMinPeriod,3);
        rates[i]->setSingleStep(1000);grid->addWidget(rates[i],i+1,1);
        auto* actions=new QWidget;auto* row=new QVBoxLayout(actions);row->setContentsMargins(0,0,0,0);row->setSpacing(3);
        apply[i]=btn("Apply",dialog,[this,dialog,adc,rate=rates[i]](){
            try{
                session_.requireManualOperation();
                if(!rate->hasAcceptableInput())throw std::invalid_argument("Enter a valid sampling rate using a decimal point (.)");
                // Keyboard tracking is disabled; commit pending text even on
                // platforms where clicking a button does not take input focus.
                rate->interpretText();
                acquisition_.setChannelRate(adc,rate->value());updateAcquisitionUi();
            }
            catch(const std::exception& e){errorBox(dialog,errorString(e));}
        });
        defaults[i]=btn("Default",dialog,[this,dialog,adc](){
            try{session_.requireManualOperation();acquisition_.resetChannelRate(adc);updateAcquisitionUi();}
            catch(const std::exception& e){errorBox(dialog,errorString(e));}
        });
        defaults[i]->setToolTip("Restore firmware reset conversion period (1000 ticks), not a fixed per-channel rate.");
        apply[i]->setAutoDefault(false);defaults[i]->setAutoDefault(false);
        row->addWidget(apply[i]);row->addWidget(defaults[i]);grid->addWidget(actions,i+1,2);
        queued[i]=visualLabel("Unknown","muted");queued[i]->setWordWrap(true);grid->addWidget(queued[i],i+1,3);
        readbacks[i]=visualLabel("Not read","muted");readbacks[i]->setWordWrap(true);grid->addWidget(readbacks[i],i+1,4);
    }
    layout->addLayout(grid);
    auto* actions=new QHBoxLayout;
    auto* read=btn("Read hardware",dialog,[this,dialog](){
        try{
            if(!system_.supportsAdcConfiguration())throw std::runtime_error("Verified Phase 2 V4 connection required");
            for(int adc=1;adc<=4;++adc)system_.readAdcStatus(adc);
        }catch(const std::exception& e){errorBox(dialog,errorString(e));}
    });
    read->setToolTip("Request mask, period and dropped-conversion counters once for each ADC.");
    actions->addWidget(read);actions->addStretch();
    actions->addWidget(btn("Close",dialog,[dialog](){dialog->close();}));layout->addLayout(actions);
    auto refresh=[this,availability,rates,apply,defaults,queued,readbacks,read](){
        const bool capable=system_.supportsAdcConfiguration(),editable=capable&&!session_.experimentRunning();
        availability->setText(capable?"Phase 2 V4 available. Apply explicitly; no automatic polling.":"Configurable sampling requires a verified V4 UDP connection. Legacy mask control is unchanged.");
        read->setEnabled(capable);
        const auto now=std::chrono::steady_clock::now();
        for(int i=0;i<4;++i){
            rates[i]->setEnabled(editable);apply[i]->setEnabled(editable);defaults[i]->setEnabled(editable);
            const auto s=acquisition_.state(i+1);
            QString host=s.targetChannelRateHz>0?QString("Target %1 S/s/ch").arg(s.targetChannelRateHz,0,'g',7):QString("No explicit target");
            if(s.commandKnown){
                host+=QString("\nPairs %1 | Period %2").arg(sh(s.commandedPairs),s.commandedPeriodTicks?QString::number(s.commandedPeriodTicks):QString("unknown"));
                if(s.commandedPairs&&s.commandedPeriodTicks)host+=QString("\nNominal %1 S/s/ch").arg(adcChannelRate(s.commandedPairs,s.commandedPeriodTicks),0,'g',7);
                else if(!s.commandedPairs)host+="\nIdle";
            }else host+="\nQueued mask unknown";
            queued[i]->setText(host);
            const auto hw=system_.adcHardwareStatus(i+1,30000);
            QString text;
            if(auto pairs=hw.activePairs())text+=QString("Pairs %1").arg(sh(*pairs));
            if(auto ticks=hw.period()){
                text+=QString(" | %1 ticks").arg(*ticks);
                if(hw.activePairs()&&*hw.activePairs()&&*ticks>=AdcMinPeriod)
                    text+=QString("\nNominal %1 S/s/ch").arg(adcChannelRate(*hw.activePairs(),*ticks),0,'g',7);
            }
            if(auto fifo=hw.fifoLevel())text+=QString("\nFIFO %1").arg(*fifo);
            if(auto drops=hw.droppedConversions())text+=QString(" | Drops %1").arg(*drops);
            if(hw.configurationError().value_or(false))text+=" | CONFIG ERROR";
            if(text.isEmpty())text="Unknown / expired";
            else{
                double age=0;
                for(const auto& f:hw.fields)if(f)age=std::max(age,std::chrono::duration<double>(now-f->received).count());
                text+=QString("\nOldest reply %1 s ago%2").arg(age,0,'f',1).arg(hw.complete()?"":" (partial)");
            }
            readbacks[i]->setText(text);
        }
    };
    auto* timer=new QTimer(dialog);timer->setInterval(500);
    connect(timer,&QTimer::timeout,dialog,refresh);refresh();timer->start();dialog->show();
}
void MercuryGui::refreshSignalDashboard(){
    if(!signalMetrics_[0])return;
    std::array<CaptureStats,4> stats;
    std::array<std::uint16_t,4> groupMasks{};
    for(int adc=1;adc<=4;++adc){stats[adc-1]=system_.adcStatistics(adc);groupMasks[adc-1]=system_.adcGroupRecordingChannels(adc);}
    const guitheme::Theme theme(QApplication::palette().color(QPalette::Window).lightness()<128);
    const auto unified=system_.unifiedRecordingStatus();
    const auto connection=system_.status();
    const bool link=connection.linkUp;
    const bool unresponsive=connection.phase==ConnectionPhase::Unresponsive;
    const auto now=clock_.elapsed();
    int enabled=0,receivingCount=0,recording=0;
    for(std::size_t i=0;i<AdcSignals.size();++i){
        const auto& sig=AdcSignals[i];const auto& st=stats[sig.adc-1];const auto ch=std::size_t(sig.channel-1);
        const auto count=st.counts[ch];
        if(count<signalPreviousCounts_[i])signalLastRxMs_[i]=-1;
        if(link&&count>signalPreviousCounts_[i])signalLastRxMs_[i]=now;
        signalPreviousCounts_[i]=count;
        const bool receiving=link&&signalLastRxMs_[i]>=0&&now-signalLastRxMs_[i]<=1500;
        const bool requested=signalRequested(sig.adc,sig.channel);
        const bool paired=acquisition_.state(sig.adc).commandKnown&&(acquisition_.state(sig.adc).commandedPairs&adcSignalPairBit(sig.channel));
        const bool rec=system_.adcChannelRecordingStatus(sig.adc,sig.channel).active||(groupMasks[sig.adc-1]&(1u<<ch))||
            (unified.phase==UnifiedRecordingPhase::Recording&&(unified.selection.adcChannels[sig.adc-1]&(1u<<ch)));
        enabled+=requested;receivingCount+=receiving;recording+=rec;
        QString state="Idle";
        QColor accent=theme.muted;
        if(rec){state=requested?(receiving?"REC":"REC / no data"):(receiving?"REC only":"REC only / no data");accent=theme.red();}
        else if(requested){
            if(!link||unresponsive){state="Link lost";accent=theme.orange();}
            else if(receiving){state="Live";accent=theme.green();}
            else if(signalRequestMs_[i]>=0&&now-signalRequestMs_[i]<1500){state="Starting";accent=theme.orange();}
            else{state="No data";accent=theme.orange();}
        }else if(paired){
            state=receiving?"Paired live":"Paired / no data";accent=receiving?theme.green():theme.orange();
        }else if(receiving){state="Unrequested RX";accent=theme.orange();}
        const auto value=receiving?QString("%1 V").arg(st.lastCodes[ch]*fullScale()/4096.0,0,'f',3):QString("-- V");
        if(signalValues_[i]->text()!=value)signalValues_[i]->setText(value);
        if(signalStates_[i]->text()!=state)signalStates_[i]->setText(state);
        const auto stateStyle=accentPillStyle(theme,accent);
        if(signalStates_[i]->styleSheet()!=stateStyle)signalStates_[i]->setStyleSheet(stateStyle);
        updateSignalItemLabel(i);
        auto* button=signalStartButtons_[i];
        const QString action=requested?"Stop":"Start";
        if(button->text()!=action)button->setText(action);
        const auto actionColor=requested?theme.red():theme.blue();
        const auto actionStyle=QString("QPushButton { color:%1;background:%2;border:1px solid %1;border-radius:6px;padding:4px 8px;font-weight:650;}"
                                       "QPushButton:hover {background:%3;} QPushButton:disabled {color:%4;border-color:%4;background:transparent;}")
            .arg(actionColor.name(),blendColor(theme.panel,actionColor,0.10).name(),
                 blendColor(theme.panel,actionColor,0.22).name(),theme.muted.name());
        if(button->styleSheet()!=actionStyle)button->setStyleSheet(actionStyle);
        if(button->isEnabled()!=link)button->setEnabled(link);
        const QString tip=requested?"Release this signal's acquisition request. Shared pairs and recordings may continue.":
            "Request acquisition for this signal without stopping other enabled signals.";
        if(button->toolTip()!=tip)button->setToolTip(tip);
    }
    const std::array<int,3> values{{enabled,receivingCount,recording}};
    for(std::size_t i=0;i<values.size();++i){
        const auto value=QString::number(values[i]);
        if(signalMetrics_[i+2]->text()!=value)signalMetrics_[i+2]->setText(value);
    }
}
void MercuryGui::resetSignalAcquisitionUi(){
    presentedAcquisition_=acquisition_.states();
    signalLastRxMs_.fill(-1);signalRequestMs_.fill(-1);
    for(std::size_t adc=0;adc<4;++adc){
        const auto st=system_.adcStatistics(int(adc+1));
        for(std::size_t i=0;i<AdcSignals.size();++i)if(AdcSignals[i].adc==int(adc+1))
            signalPreviousCounts_[i]=st.counts[AdcSignals[i].channel-1];
        if(adcPages_[adc])adcPages_[adc]->setMonitorSelection(adcPages_[adc]->monitorSelected_,0);
    }
    if(signalMetrics_[0])refreshSignalDashboard();
}
void MercuryGui::updateAcquisitionUi(){
    const auto before=presentedAcquisition_;
    presentedAcquisition_=acquisition_.states();
    const auto now=clock_.elapsed();
    for(int adc=1;adc<=4;++adc){
        const auto slot=std::size_t(adc-1);
        const auto& old=before[slot];const auto& current=acquisition_.state(adc);
        if(old==current)continue;
        const auto stats=system_.adcStatistics(adc);
        for(std::size_t i=0;i<AdcSignals.size();++i)if(AdcSignals[i].adc==adc){
            const auto ch=AdcSignals[i].channel;
            const auto bit=std::uint16_t(1u<<(ch-1));
            const auto pair=adcSignalPairBit(ch);
            if((current.requestedChannels&bit)&&!(old.requestedChannels&bit))signalRequestMs_[i]=now;
            if(!(current.requestedChannels&bit))signalRequestMs_[i]=-1;
            if(!old.commandKnown||!current.commandKnown||((old.commandedPairs^current.commandedPairs)&pair)){
                signalLastRxMs_[i]=-1;signalPreviousCounts_[i]=stats.counts[ch-1];
            }
        }
        if(adcPages_[slot])adcPages_[slot]->setMonitorSelection(adcPages_[slot]->monitorSelected_,current.commandKnown?current.commandedPairs:0);
    }
}
void MercuryGui::setAdcSignalRequests(int adc,std::uint16_t channels){
    try{session_.requireManualOperation();acquisition_.setRequestedChannels(adc,channels);}
    catch(...){updateAcquisitionUi();throw;}
    updateAcquisitionUi();
}
void MercuryGui::reconcileSignalRecordings(int adc){
    try{acquisition_.reconcile(adc);}
    catch(...){updateAcquisitionUi();throw;}
    updateAcquisitionUi();
    refreshSignalDashboard();
}
void MercuryGui::toggleSignalAcquisition(std::size_t i){
    const auto& sig=AdcSignals[i];
    const auto bit=std::uint16_t(1u<<(sig.channel-1));
    acquisition_.syncSession();updateAcquisitionUi();
    const auto old=acquisition_.state(sig.adc).requestedChannels;
    const bool starting=(old&bit)==0;
    try{
        setAdcSignalRequests(sig.adc,std::uint16_t(old^bit));
        const auto name=shortSignalName(sig);
        if(starting)signalSelectionStatus_->setText(name+" | Acquisition requested");
        else if(acquisition_.state(sig.adc).commandedPairs&adcSignalPairBit(sig.channel))
            signalSelectionStatus_->setText(name+" | Request released; pair retained by another signal or recording");
        else signalSelectionStatus_->setText(name+" | Stop mask queued");
    }catch(const std::exception& e){errorBox(this,errorString(e));}
    refreshSignalDashboard();
}
void MercuryGui::startSelectedSignals(){
    acquisition_.syncSession();updateAcquisitionUi();
    std::array<std::uint16_t,4> requested{};
    std::array<bool,4> touched{};
    for(std::size_t i=0;i<AdcSignals.size();++i)if(signalItems_[i]->isChecked()){
        const auto& sig=AdcSignals[i];
        requested[sig.adc-1]|=std::uint16_t(1u<<(sig.channel-1));touched[sig.adc-1]=true;
    }
    if(std::none_of(touched.begin(),touched.end(),[](bool v){return v;})){errorBox(this,"Select signals to display first.");return;}
    QStringList failures;
    const auto lossBaseline=system_.status().health.lossEvents;
    for(int adc=1;adc<=4;++adc)if(touched[adc-1]){
        if(system_.status().health.lossEvents!=lossBaseline){failures<<"Connection changed; retry remaining requests.";break;}
        try{setAdcSignalRequests(adc,std::uint16_t(acquisition_.state(adc).requestedChannels|requested[adc-1]));}
        catch(const std::exception& e){failures<<QString("ADC%1: %2").arg(adc).arg(errorString(e));}
    }
    if(failures.isEmpty())signalSelectionStatus_->setText("Selected signals requested | Previously enabled signals retained");
    else{signalSelectionStatus_->setText("Start incomplete; check individual card states");errorBox(this,failures.join("\n"));}
    refreshSignalDashboard();
}
void MercuryGui::stopAllSignalAcquisition(){
    if(!isOpen()){errorBox(this,"Open the board connection first.");return;}
    const auto unified=system_.unifiedRecordingStatus();
    bool recording=unified.phase==UnifiedRecordingPhase::Recording;
    for(int adc=1;adc<=4;++adc){
        recording=recording||system_.adcRecordingStatus(adc).active;
        for(int ch=1;ch<=12;++ch)
            recording=recording||system_.adcChannelRecordingStatus(adc,ch).active;
    }
    if(recording&&QMessageBox::question(this,"Stop ADC acquisition",
        "Stop all four ADCs and finalize active ADC recordings, including the shared ADC/AER session? Selected signals and plot history will be retained.",
        QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes)return;
    QStringList failures;
    try{
        for(const auto& failure:acquisition_.stopAll())failures<<QString::fromStdString(failure);
    }catch(const std::exception& e){failures<<errorString(e);}
    updateAcquisitionUi();
    // Explicit STOP also clears reception indicators even if the mask was already zero.
    for(int adc=1;adc<=4;++adc)if(acquisition_.state(adc).commandKnown&&acquisition_.state(adc).commandedPairs==0){
        const auto stats=system_.adcStatistics(adc);
        for(std::size_t k=0;k<AdcSignals.size();++k)if(AdcSignals[k].adc==adc){
            signalLastRxMs_[k]=-1;signalRequestMs_[k]=-1;signalPreviousCounts_[k]=stats.counts[AdcSignals[k].channel-1];
        }
    }
    if(failures.isEmpty()){
        signalSelectionStatus_->setText("Stop commands queued for all ADCs | Start signals to restart");
    }else{
        signalSelectionStatus_->setText("Stop incomplete; hardware state may be partially updated");
        errorBox(this,failures.join("\n"));
    }
    refreshSignalDashboard();
}
} // namespace xu5gui
