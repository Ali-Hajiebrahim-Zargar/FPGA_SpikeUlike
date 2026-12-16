#include "main_window.hpp"
#include "recording_monitor.hpp"
#include "signal_replay_page.hpp"
#include "adc_page.hpp"

namespace xu5gui {
bool MercuryGui::matchesLog(const LogRecord& r)const{
    const int source=logSource_->currentData().toInt(),direction=logDirection_->currentIndex(),kind=logKind_->currentIndex();
    if(source!=-2&&source!=r.source)return false;
    if(direction==1&&r.kind!=LogKind::Tx)return false;
    if(direction==2&&r.kind!=LogKind::Echo&&r.kind!=LogKind::Telemetry)return false;
    if(direction==3&&r.kind!=LogKind::General)return false;
    if(kind==1&&r.kind!=LogKind::Echo)return false;
    if(kind==2&&r.kind!=LogKind::Telemetry)return false;
    return true;
}
void MercuryGui::rebuildLog(){
    centralLog_->clear();QStringList lines;
    for(const auto& r:centralRecords_)if(matchesLog(r))lines.append(QString::fromStdString(r.text));
    centralLog_->setPlainText(lines.join('\n'));
}
void MercuryGui::togglePacketRecording(){
    try{
        if(system_.packetRecordingStatus().active)system_.stopPacketRecording();
        else{
            auto path=QFileDialog::getSaveFileName(this,"New packet recording",QString("packets_%1.xu5raw").arg(QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss")),"Raw packets (*.xu5raw)");
            if(path.isEmpty())return;
            system_.startPacketRecording(std::filesystem::u8path(path.toUtf8().constData()));
        }
    }catch(const std::exception& e){errorBox(this,errorString(e));}
    refreshRecording();
}
void MercuryGui::toggleAerRecording(){
    try{
        if(system_.aerRecordingStatus().active)system_.stopAerRecording();
        else{
            auto path=QFileDialog::getSaveFileName(this,"New AER recording",QString("AER_%1.xu5sig").arg(QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss")),"Signal recording (*.xu5sig)");
            if(path.isEmpty())return;
            system_.startAerRecording(std::filesystem::u8path(path.toUtf8().constData()));
        }
    }catch(const std::exception& e){errorBox(this,errorString(e));}
    refreshRecording();
}
QWidget* MercuryGui::buildRecording(){
    auto* page=new QWidget;auto* layout=new QVBoxLayout(page);layout->setContentsMargins(8,5,8,5);layout->setSpacing(5);
    openRecordingReplay_=btn("Open in Signal Replay",page,[this](){
        const auto s=system_.unifiedRecordingStatus();
        if(s.phase!=UnifiedRecordingPhase::Completed&&s.phase!=UnifiedRecordingPhase::Failed)return;
        if(replayPage_&&replayPage_->openRecording(QString::fromStdString(s.writer.path)))tabs_->setCurrentIndex(replayTab_);
        else errorBox(this,"Signal Replay is busy or recording is unavailable.");
    });
    openRecordingReplay_->setEnabled(false);addUnifiedRecordingPanel(layout,page,openRecordingReplay_);
    recordingMonitor_=new RecordingMonitor(system_,page);layout->addWidget(recordingMonitor_,1);return page;
}
void MercuryGui::addUnifiedRecordingPanel(QVBoxLayout* layout,QWidget* parent,QWidget* extraAction){
    auto* panel=visualPanel();auto* box=new QVBoxLayout(panel);
    box->setContentsMargins(8,extraAction?4:8,8,extraAction?4:8);box->setSpacing(3);
    auto* row=new QHBoxLayout;row->setSpacing(6);
    row->addWidget(visualLabel("Unified recording","heading"));
    auto* phase=visualLabel("Idle","muted");row->addWidget(phase);unifiedStateLabels_.push_back(phase);
    row->addStretch();
    if(extraAction)row->addWidget(extraAction);
    auto* action=btn("New session",parent,[this](){toggleUnifiedRecording();});
    action->setToolTip("Select ADC signals and AER sources for one shared recording");
    row->addWidget(action);unifiedButtons_.push_back(action);
    if(extraAction)row->addWidget(btn("Experiment",parent,[this](){if(experimentTab_>=0)tabs_->setCurrentIndex(experimentTab_);}));
    if(recordingTab_<0)row->addWidget(btn("Open monitor",parent,[this](){if(recordingTab_>=0)tabs_->setCurrentIndex(recordingTab_);}));
    box->addLayout(row);
    QLabel* status=extraAction?static_cast<QLabel*>(new ReplayElidedLabel("One shared ADC + AER file",1000)):visualLabel("One shared ADC + AER file","muted");
    status->setWordWrap(!extraAction);
    box->addWidget(status);unifiedLabels_.push_back(status);layout->addWidget(panel);
}
bool MercuryGui::chooseRecordingSelection(RecordingSelection& result,bool experiment){
        QDialog dialog(this);dialog.setWindowTitle(experiment?"Experiment acquisition selection":"New unified recording session");
        dialog.resize(820,680);dialog.setMinimumSize(560,440);
        const guitheme::Theme theme(palette().color(QPalette::Window).lightness()<128);
        auto* layout=new QVBoxLayout(&dialog);layout->setContentsMargins(12,12,12,12);layout->setSpacing(8);
        auto* header=visualPanel();auto* head=new QVBoxLayout(header);head->setContentsMargins(12,9,12,9);
        head->addWidget(visualLabel("Recording session","heading"));
        auto* intro=visualLabel("Select any ADC signal or AER source. Required ADC pairs start automatically; manual acquisition requests are preserved. Selection stays fixed during recording.","muted");
        intro->setWordWrap(true);head->addWidget(intro);
        auto* totals=visualLabel("0 ADC signals | 0 AER addresses","heading");head->addWidget(totals);layout->addWidget(header);
        auto* tabs=new QTabWidget;layout->addWidget(tabs,1);
        auto* adcTab=new QWidget;auto* adcLayout=new QVBoxLayout(adcTab);adcLayout->setContentsMargins(8,8,8,8);
        auto* adcBar=new QHBoxLayout;
        auto* search=new QLineEdit;search->setPlaceholderText("Search signal, circuit or chip pin");search->setClearButtonEnabled(true);
        adcBar->addWidget(search,1);adcLayout->addLayout(adcBar);
        auto* scroll=new QScrollArea;scroll->setWidgetResizable(true);scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        auto* content=new QWidget;auto* list=new QVBoxLayout(content);list->setContentsMargins(2,2,4,2);list->setSpacing(7);
        std::array<QPushButton*,48> checks{};
        std::array<QFrame*,SignalGroups.size()> cards{};
        std::array<QLabel*,SignalGroups.size()> counts{};
        for(std::size_t g=0;g<SignalGroups.size();++g){
            const auto group=SignalGroups[g];const auto accent=circuitColor(group,theme.dark);
            auto* card=new QFrame;card->setObjectName("recordingCircuit");card->setStyleSheet(accentPanelStyle("recordingCircuit",theme,accent));
            cards[g]=card;auto* cardLayout=new QVBoxLayout(card);cardLayout->setContentsMargins(9,5,9,6);cardLayout->setSpacing(3);
            auto* groupRow=new QHBoxLayout;
            auto* label=visualLabel(signalString(group),"heading");label->setStyleSheet(QString("color:%1").arg(accent.name()));groupRow->addWidget(label,1);
            counts[g]=visualLabel("0/0","muted");groupRow->addWidget(counts[g]);
            auto* all=new QPushButton("Select / clear");groupRow->addWidget(all);cardLayout->addLayout(groupRow);
            for(std::size_t i=0;i<AdcSignals.size();++i){
                const auto& sig=AdcSignals[i];if(sig.circuit!=group)continue;
                auto* item=new QPushButton;item->setCheckable(true);item->setAutoExclusive(false);
                item->setCursor(Qt::PointingHandCursor);item->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
                item->setStyleSheet(signalButtonStyle(theme,accent));item->setToolTip(adcSignalDetail(sig));item->setAccessibleName(signalString(sig.name));
                item->setChecked(experiment?bool(result.adcChannels[sig.adc-1]&(1u<<(sig.channel-1))):signalRequested(sig.adc,sig.channel));
                checks[i]=item;cardLayout->addWidget(item);
            }
            connect(all,&QPushButton::clicked,&dialog,[&,group](){
                bool allSelected=true;
                for(std::size_t i=0;i<AdcSignals.size();++i)if(AdcSignals[i].circuit==group)allSelected&=checks[i]->isChecked();
                for(std::size_t i=0;i<AdcSignals.size();++i)if(AdcSignals[i].circuit==group)checks[i]->setChecked(!allSelected);
            });
            list->addWidget(card);
        }
        // Every registry entry must have a selectable control.
        if(std::any_of(checks.begin(),checks.end(),[](auto* p){return !p;}))throw std::runtime_error("Missing recording circuit group");
        list->addStretch();scroll->setWidget(content);adcLayout->addWidget(scroll,1);
        auto* clearAdc=new QPushButton("Clear");adcBar->addWidget(clearAdc);
        auto* copyAdc=new QPushButton("Copy live view");adcBar->addWidget(copyAdc);
        connect(clearAdc,&QPushButton::clicked,&dialog,[&](){for(auto* item:checks)item->setChecked(false);});
        connect(copyAdc,&QPushButton::clicked,&dialog,[&](){for(std::size_t i=0;i<checks.size();++i)checks[i]->setChecked(signalItems_[i]->isChecked());});
        tabs->addTab(adcTab,"ADC signals");
        auto* aerTab=new QWidget;auto* aerOuter=new QVBoxLayout(aerTab);aerOuter->setContentsMargins(8,8,8,8);
        auto* aerScroll=new QScrollArea;aerScroll->setWidgetResizable(true);
        auto* aerBody=new QWidget;auto* aerLayout=new QVBoxLayout(aerBody);aerLayout->setContentsMargins(3,3,5,3);
        auto* mode=new QComboBox;mode->addItems({"Taxels and subcircuits","Copy current raster selection","Raw addresses / ranges","All 512 addresses"});
        auto* modeCard=visualPanel();auto* modeLayout=new QVBoxLayout(modeCard);modeLayout->addWidget(visualLabel("AER selection mode","heading"));modeLayout->addWidget(mode);aerLayout->addWidget(modeCard);
        auto* named=new QWidget;auto* namedLayout=new QVBoxLayout(named);namedLayout->setContentsMargins(0,0,0,0);
        auto* taxelCard=visualPanel();auto* taxelLayout=new QVBoxLayout(taxelCard);
        auto* taxelHeader=new QHBoxLayout;taxelHeader->addWidget(visualLabel("Taxels","heading"),1);
        auto* allTaxels=new QPushButton("All");auto* clearTaxels=new QPushButton("Clear");taxelHeader->addWidget(allTaxels);taxelHeader->addWidget(clearTaxels);taxelLayout->addLayout(taxelHeader);
        auto* grid=new QGridLayout;grid->setSpacing(4);std::array<QPushButton*,AerTaxelCount> taxels{};
        for(int i=0;i<AerTaxelCount;++i){
            auto* item=new QPushButton(QString::number(i+1));item->setCheckable(true);item->setAutoExclusive(false);
            item->setStyleSheet(signalButtonStyle(theme,theme.blue()));item->setMinimumHeight(26);item->setMinimumWidth(32);
            item->setAccessibleName(QString("Taxel %1").arg(i+1));taxels[i]=item;grid->addWidget(item,i/6,i%6);
        }
        taxelLayout->addLayout(grid);namedLayout->addWidget(taxelCard);
        auto* circuitCard=visualPanel();auto* circuitLayout=new QVBoxLayout(circuitCard);
        circuitLayout->addWidget(visualLabel("Subcircuits","heading"));auto* circuitGrid=new QGridLayout;
        std::array<QPushButton*,AerCircuitsPerTaxel> circuits{};
        for(int i=0;i<AerCircuitsPerTaxel;++i){
            const auto name=signalString(AerCircuitNames[i]);auto* item=new QPushButton(name);item->setCheckable(true);item->setAutoExclusive(false);item->setChecked(true);
            item->setStyleSheet(signalButtonStyle(theme,eventui::circuitColor(name,theme.dark)));circuits[i]=item;circuitGrid->addWidget(item,i/2,i%2);
        }
        circuitLayout->addLayout(circuitGrid);namedLayout->addWidget(circuitCard);aerLayout->addWidget(named);
        auto* rawCard=visualPanel();auto* rawLayout=new QVBoxLayout(rawCard);rawLayout->addWidget(visualLabel("Raw AER addresses","heading"));
        auto* addresses=new QLineEdit;addresses->setPlaceholderText("0, 2, 5-9, 0x7C");rawLayout->addWidget(addresses);aerLayout->addWidget(rawCard);
        if(experiment&&result.aerAddresses.any()){
            if(result.aerAddresses.all())mode->setCurrentIndex(3);
            else{
                QString text;
                for(std::size_t i=0;i<result.aerAddresses.size();++i)if(result.aerAddresses.test(i)){
                    if(!text.isEmpty())text+=", ";
                    text+=QString::number(qulonglong(i));
                }
                addresses->setText(text);mode->setCurrentIndex(2);
            }
        }
        auto* aerNote=visualLabel("No selected taxels means ADC-only recording. AER recording does not change PAER configuration or raster visibility.","muted");aerNote->setWordWrap(true);aerLayout->addWidget(aerNote);
        aerLayout->addStretch();aerScroll->setWidget(aerBody);aerOuter->addWidget(aerScroll);tabs->addTab(aerTab,"AER events");
        auto resolve=[&](RecordingSelection& selection){
            selection={};
            for(std::size_t i=0;i<checks.size();++i)if(checks[i]->isChecked())selection.addAdcSignal(AdcSignals[i].id);
            if(mode->currentIndex()==0){
                for(int t=0;t<AerTaxelCount;++t)if(taxels[t]->isChecked())
                    for(int k=0;k<AerCircuitsPerTaxel;++k)if(circuits[k]->isChecked())selection.addAerAddress(aerAddress(t+1,static_cast<AerCircuit>(k)));
            }else if(mode->currentIndex()==1){if(hpuMonitor_)selection.aerAddresses=hpuMonitor_->displayedAddressSelection();}
            else if(mode->currentIndex()==2){
                if(addresses->text().trimmed().isEmpty()||!eventui::parseAddresses(addresses->text(),selection.aerAddresses))return false;
            }else selection.aerAddresses.set();
            return true;
        };
        auto* footer=new QHBoxLayout;auto* hint=visualLabel("Choose signals to record","muted");hint->setWordWrap(true);footer->addWidget(hint,1);
        auto* cancelButton=new QPushButton("Cancel");auto* continueButton=visualButton(new QPushButton(experiment?"Apply selection":"Choose file / Start"),"primary");
        footer->addWidget(cancelButton);footer->addWidget(continueButton);layout->addLayout(footer);
        auto update=[&](){
            const auto query=search->text().trimmed();
            for(std::size_t g=0;g<SignalGroups.size();++g){
                int n=0,total=0;bool any=false;
                for(std::size_t i=0;i<AdcSignals.size();++i){
                    const auto& sig=AdcSignals[i];if(sig.circuit!=SignalGroups[g])continue;
                    auto* item=checks[i];++total;if(item->isChecked())++n;
                    const bool match=query.isEmpty()||adcSignalDetail(sig).contains(query,Qt::CaseInsensitive)||shortSignalName(sig).contains(query,Qt::CaseInsensitive);
                    item->setVisible(match);any|=match;
                    item->setText((item->isChecked()?QString::fromUtf8("\xe2\x98\x91  "):QString::fromUtf8("\xe2\x98\x90  "))+
                        shortSignalName(sig)+QString(" | ADC%1 CH%2").arg(sig.adc).arg(sig.channel)+
                        (signalRequested(sig.adc,sig.channel)?" | Enabled":""));
                }
                cards[g]->setVisible(any);counts[g]->setText(QString("%1/%2").arg(n).arg(total));
                const auto style=accentPanelStyle("recordingCircuit",theme,circuitColor(SignalGroups[g],theme.dark),n>0);
                if(cards[g]->styleSheet()!=style)cards[g]->setStyleSheet(style);
            }
            named->setVisible(mode->currentIndex()==0);rawCard->setVisible(mode->currentIndex()==2);
            RecordingSelection selection;const bool valid=resolve(selection);
            const auto adcCount=int(std::count_if(checks.begin(),checks.end(),[](auto* b){return b->isChecked();}));
            totals->setText(QString("%1 ADC signals | %2 AER addresses").arg(adcCount).arg(qulonglong(selection.aerAddresses.count())));
            tabs->setTabText(0,QString("ADC signals (%1)").arg(adcCount));tabs->setTabText(1,QString("AER events (%1)").arg(qulonglong(selection.aerAddresses.count())));
            hint->setText(!valid?"Enter valid raw addresses (0 to 511).":selection.empty()?"Select at least one source.":"Required ADC pairs will be requested when recording starts.");
            continueButton->setEnabled(valid&&!selection.empty());
        };
        for(auto* item:checks)connect(item,&QPushButton::toggled,&dialog,[&](bool){update();});
        for(auto* item:taxels)connect(item,&QPushButton::toggled,&dialog,[&](bool){update();});
        for(auto* item:circuits)connect(item,&QPushButton::toggled,&dialog,[&](bool){update();});
        connect(allTaxels,&QPushButton::clicked,&dialog,[&](){for(auto* item:taxels){const QSignalBlocker block(item);item->setChecked(true);}update();});
        connect(clearTaxels,&QPushButton::clicked,&dialog,[&](){for(auto* item:taxels){const QSignalBlocker block(item);item->setChecked(false);}update();});
        connect(search,&QLineEdit::textChanged,&dialog,[&](const QString&){update();});
        connect(addresses,&QLineEdit::textChanged,&dialog,[&](const QString&){update();});
        connect(mode,QOverload<int>::of(&QComboBox::currentIndexChanged),&dialog,[&](int){update();});
        connect(cancelButton,&QPushButton::clicked,&dialog,&QDialog::reject);
        RecordingSelection selection;
        connect(continueButton,&QPushButton::clicked,&dialog,[&](){if(resolve(selection)&&!selection.empty())dialog.accept();});
        update();
        if(dialog.exec()!=QDialog::Accepted)return false;
        result=selection;return true;
}
void MercuryGui::toggleUnifiedRecording(){
    try{
        const auto state=system_.unifiedRecordingStatus();
        if(state.phase==UnifiedRecordingPhase::Recording){session_.stopUnifiedRecording();refreshRecording();return;}
        if(state.phase==UnifiedRecordingPhase::Finalizing)return;
        RecordingSelection selection;
        if(!chooseRecordingSelection(selection))return;
        const auto connection=system_.status();
        if(connection.phase!=ConnectionPhase::Connected||!connection.udp)throw std::runtime_error("Wait for verified UDP connection before starting recording");
        const auto filename=QFileDialog::getSaveFileName(this,"New unified recording",
            "experiment_"+QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss_zzz")+".xu5sig","Signal recording (*.xu5sig)");
        if(filename.isEmpty())return;
        std::array<double,4> scale;scale.fill(fullScale());
        startManagedRecording(std::filesystem::u8path(filename.toUtf8().constData()),selection,scale);
        if(recordingTab_>=0)tabs_->setCurrentIndex(recordingTab_);
    }catch(const std::exception& e){errorBox(this,errorString(e));}
    refreshRecording();refreshSignalDashboard();
}
void MercuryGui::startManagedRecording(const std::filesystem::path& path,const RecordingSelection& selection,const std::array<double,4>& scale){
    try{session_.startUnifiedRecording(path,selection,scale,true);}
    catch(...){updateAcquisitionUi();throw;}
    updateAcquisitionUi();
}
void MercuryGui::refreshRecording(){
    const auto errors=session_.takeAcquisitionErrors();
    for(int adc=1;adc<=4;++adc)if(!errors[adc-1].empty())
        addLine(centralLog_,QString("ADC%1 acquisition reconciliation failed: %2").arg(adc).arg(QString::fromStdString(errors[adc-1])));
    updateAcquisitionUi();
    const auto unified=system_.unifiedRecordingStatus();
    QString state;
    switch(unified.phase){
    case UnifiedRecordingPhase::Idle:state="Idle";break;
    case UnifiedRecordingPhase::Recording:state="Recording";break;
    case UnifiedRecordingPhase::Finalizing:state="Finalizing";break;
    case UnifiedRecordingPhase::Completed:state="Saved";break;
    case UnifiedRecordingPhase::Failed:state="Incomplete";break;
    }
    QString detail=state;
    if(!unified.writer.path.empty())detail+=QString(" | %1 | %2 s | %3 ADC / %4 AER accepted | %5 written | %6 dropped | %7 MB")
        .arg(QFileInfo(QString::fromStdString(unified.writer.path)).fileName())
        .arg(unified.writer.elapsedMs/1000.,0,'f',1)
        .arg(qulonglong(unified.adcSamplesAccepted)).arg(qulonglong(unified.aerEventsAccepted))
        .arg(qulonglong(unified.writer.written)).arg(qulonglong(unified.writer.dropped))
        .arg(unified.writer.bytesWritten/1e6,0,'f',2);
    if(!unified.writer.error.empty())detail+=" | "+QString::fromStdString(unified.writer.error);
    if(!unified.integrityError.empty())detail+=" | "+QString::fromStdString(unified.integrityError);
    if(!acquisition_.warning().empty())detail+=" | "+QString::fromStdString(acquisition_.warning());
    const guitheme::Theme theme(palette().color(QPalette::Window).lightness()<128);
    const auto accent=unified.phase==UnifiedRecordingPhase::Recording?theme.red():unified.phase==UnifiedRecordingPhase::Completed?theme.green():unified.phase==UnifiedRecordingPhase::Failed||unified.phase==UnifiedRecordingPhase::Finalizing?theme.orange():theme.muted;
    for(auto* label:unifiedStateLabels_){if(label->text()!=state)label->setText(state);const auto style=accentPillStyle(theme,accent);if(label->styleSheet()!=style)label->setStyleSheet(style);}
    const bool locked=unified.phase==UnifiedRecordingPhase::Recording||unified.phase==UnifiedRecordingPhase::Finalizing;
    const bool calibrationLocked=locked||system_.signalRecordingActive();
    tick_->setEnabled(!calibrationLocked);vref_->setEnabled(!calibrationLocked);adcRange_->setEnabled(!calibrationLocked);
    for(auto* label:unifiedLabels_)if(label->text()!=detail){label->setText(detail);label->setToolTip(detail);}
    for(auto* button:unifiedButtons_){
        setRecordingButton(button,unified.phase==UnifiedRecordingPhase::Recording,
            unified.phase==UnifiedRecordingPhase::Recording?"Stop session":unified.phase==UnifiedRecordingPhase::Finalizing?"Finalizing...":"New session");
        button->setEnabled(unified.phase!=UnifiedRecordingPhase::Finalizing);
    }
    if(openRecordingReplay_)openRecordingReplay_->setEnabled(!unified.writer.active&&!unified.writer.path.empty()&&
        (unified.phase==UnifiedRecordingPhase::Completed||unified.phase==UnifiedRecordingPhase::Failed));
    if(recordingTab_>=0)tabs_->setTabText(recordingTab_,unified.phase==UnifiedRecordingPhase::Recording?"Recording (REC)":"Recording");
    const auto raw=system_.packetRecordingStatus(),aer=system_.aerRecordingStatus();
    packetButton_->setText(raw.active?"Stop raw recording":"Record raw TX/RX");packetStatus_->setText(recordingText(raw));
    aerRecordButton_->setText(aer.active?"Stop AER recording":"Record AER");
    QString aerText=recordingText(aer);
    if(locked&&unified.selection.aerAddresses.any())
        aerText+=QString(" | Unified: %1 addresses | %2 accepted").arg(qulonglong(unified.selection.aerAddresses.count())).arg(qulonglong(unified.aerEventsAccepted));
    aerRecordStatus_->setText(aerText);
}
} // namespace xu5gui
