#include "main_window.hpp"
#include "snowball_page.hpp"
#include "adc_page.hpp"
#include "trace_widget.hpp"
#include "recording_monitor.hpp"
#include "signal_replay_page.hpp"
#include "waveform_designer.hpp"

namespace xu5gui {
MercuryGui::MercuryGui(ApplicationSession& session)
    :session_(session),system_(session.system()),acquisition_(session.acquisition()),dacControl_(session.dac()){
    setWindowTitle("SPIKEULIKE CHARACTERIZATION | PHASE 3 | IIT EDPR");
    resize(1450,930);
    clock_.start();
    buildInterface();
    applyTheme();
    connect(QApplication::styleHints(),&QStyleHints::colorSchemeChanged,this,[this](Qt::ColorScheme scheme){
        systemDark_=scheme==Qt::ColorScheme::Dark;
        if(themeMode_==0)applyTheme();
    });
    auto*refresh=new QTimer(this);refresh->setInterval(50);
    connect(refresh,&QTimer::timeout,this,[this](){refreshPlots();});refresh->start();
    auto*logs=new QTimer(this);logs->setInterval(150);
    connect(logs,&QTimer::timeout,this,[this](){flushLogs();});logs->start();
    auto*stats=new QTimer(this);stats->setInterval(500);
    connect(stats,&QTimer::timeout,this,[this](){refreshCounters();});stats->start();
    system_.setHpuPolling(autoPoll_->isChecked(),autoPollMs_->value());
    auto* dacRefresh=new QTimer(this);dacRefresh->setInterval(25);
    connect(dacRefresh,&QTimer::timeout,this,[this](){refreshDacController();});dacRefresh->start();
}
void MercuryGui::closeEvent(QCloseEvent* event){
    if(dacControl_.ddrBusy()){
        dacControl_.cancelDdrJob();
        QMessageBox::information(this,"DDR operation pending","Cancellation requested. Wait for the operation to finish, then stop any reserved outputs before closing.");
        event->ignore();return;
    }
    if(system_.ddrReservedMask()&&QMessageBox::question(this,"Close with DDR reservations?",
        "DDR waveforms may remain armed, running or reserved. Closing does not issue STOP. Continue?",
        QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes){event->ignore();return;}
    QMainWindow::closeEvent(event);
}
void MercuryGui::buildInterface(){
    auto*central=new QWidget;central->setObjectName("appCentral");setCentralWidget(central);
    auto*main=new QVBoxLayout(central);main->setContentsMargins(14,12,14,10);main->setSpacing(8);
    auto* headerWidget=new QWidget;headerWidget->setObjectName("appHeader");
    auto*header=new QHBoxLayout(headerWidget);header->setContentsMargins(0,0,0,0);header->setSpacing(8);
    QPixmap logoImage(":/gui/colored_spikeulike.png");
    if(logoImage.isNull())logoImage.load(QApplication::applicationDirPath()+"/colored_spikeulike.png");
    if(!logoImage.isNull()){
        auto* logo=new QLabel;logo->setAlignment(Qt::AlignCenter);
        const qreal dpr=devicePixelRatioF();
        auto scaled=logoImage.scaled(qRound(56*dpr),qRound(48*dpr),Qt::KeepAspectRatio,Qt::SmoothTransformation);
        scaled.setDevicePixelRatio(dpr);logo->setPixmap(scaled);logo->setFixedSize(56,48);
        logo->setAccessibleName("SpikeUlike logo");header->addWidget(logo);
    }
    auto*brand=new QVBoxLayout;brand->setSpacing(0);
    brand->addWidget(visualLabel("SPIKEULIKE CHARACTERIZATION","appTitle"));
    brand->addWidget(visualLabel("IIT EDPR","muted"));header->addLayout(brand);
    auto* pages=new QStackedWidget;pages->setObjectName("mainPages");
    tabs_=new QTabBar;tabs_->setObjectName("mainNavigation");
    tabs_->setAccessibleName("Instrument navigation");tabs_->setExpanding(false);
    tabs_->setDrawBase(false);tabs_->setUsesScrollButtons(true);tabs_->setElideMode(Qt::ElideNone);
    tabs_->setMinimumWidth(0);tabs_->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    header->addWidget(tabs_,1,Qt::AlignVCenter);
    themeButton_=btn("Theme: auto",this,[this](){themeMode_=(themeMode_+1)%3;applyTheme();});
    connectionIndicator_=btn("● Disconnected",this,[this](){tabs_->setCurrentIndex(0);});
    connectionIndicator_->setToolTip("Open Board Connection");
    header->addWidget(connectionIndicator_);header->addWidget(themeButton_);main->addWidget(headerWidget);
    auto addPage=[&](QWidget* page,const QString& title){
        pages->addWidget(page);tabs_->addTab(title);
    };
    addPage(buildConnection(),"Board Connection");
    addPage(buildSpike(),"Spikeulike");dacTab_=tabs_->count();addPage(buildDac(),"DAC");
    addPage(new WaveformDesigner([this](auto data){useDesignedWaveform(std::move(data));}),"Waveform Designer");
    addPage(buildAdc(),"Signal Monitor");addPage(buildHpu(),"HPU Core");
    snowballPage_=new SnowballPage(system_);addPage(snowballPage_,"Snowball AER");
    experimentTab_=tabs_->count();addPage(buildExperiment(),"Experiment");
    recordingTab_=tabs_->count();addPage(buildRecording(),"Recording");
    replayTab_=tabs_->count();replayPage_=new SignalReplayPage(fullScale());addPage(replayPage_,"Signal Replay");
    connect(tabs_,&QTabBar::currentChanged,pages,&QStackedWidget::setCurrentIndex);
    connect(tabs_,&QTabBar::currentChanged,this,[this](int index){
        if(index==experimentTab_)refreshExperimentSetup();
        session_.setDacMonitoring(index==dacTab_);
        if(index==dacTab_){refreshDacController();refreshDacDashboard();}
    });
    pages->setCurrentIndex(tabs_->currentIndex());
    main->addWidget(pages,1);
}
QWidget* MercuryGui::buildConnection(){
    auto* scroll=new QScrollArea;scroll->setWidgetResizable(true);
    auto* page=new QWidget;auto* layout=new QVBoxLayout(page);
    layout->setContentsMargins(16,12,16,12);layout->setSpacing(10);
    layout->addWidget(visualLabel("Board connection","title"));
    layout->addWidget(visualLabel("Ethernet configuration, acquisition settings and communication statistics","muted"));
    auto*connectionPanel=visualPanel();auto*connectionLayout=new QVBoxLayout(connectionPanel);
    connectionLayout->setContentsMargins(10,8,10,8);connectionLayout->setSpacing(5);
    connectionLayout->addWidget(visualLabel("Ethernet settings","heading"));
    connection_=visualLabel("Disconnected","muted");connection_->setWordWrap(true);
    connectionLayout->addWidget(connection_);
    firmwareMonitor_=visualLabel("Hardware monitor: unknown","muted");firmwareMonitor_->setWordWrap(true);
    connectionLayout->addWidget(firmwareMonitor_);
    auto* fields=new QGridLayout;fields->setSpacing(7);
    mode_=new QComboBox;mode_->addItem("UDP");mode_->setEnabled(false);
    ip_=new QLineEdit("192.168.1.50");
    port_=new guitheme::NoWheelSpinBox;port_->setRange(1,65535);port_->setValue(5001);
    localPort_=new guitheme::NoWheelSpinBox;localPort_->setRange(1,65535);localPort_->setValue(5002);
    fields->addWidget(fieldCard("Mode",mode_),0,0);
    fields->addWidget(fieldCard("Board IP",ip_),0,1);
    fields->addWidget(fieldCard("Remote port",port_),0,2);
    localPort_->setToolTip("Phase 2 requires a stable client endpoint for DDR. Default: 5002. Keep the same port when reconnecting.");
    fields->addWidget(fieldCard("Local UDP port",localPort_),0,3);
    for(int i=0;i<4;++i)fields->setColumnStretch(i,1);
    connectionLayout->addLayout(fields);
    auto* endpointHint=visualLabel("DDR playback requires a fixed local UDP port (e.g. 5002).","muted");endpointHint->setWordWrap(true);connectionLayout->addWidget(endpointHint);
    auto* actions=new QHBoxLayout;
    actions->addWidget(visualButton(btn("Connect / Open",this,[this](){open();}),"primary"));
    actions->addWidget(visualButton(btn("Disconnect",this,[this](){close();}),"danger"));
    actions->addStretch();connectionLayout->addLayout(actions);layout->addWidget(connectionPanel);

    auto* healthPanel=visualPanel();auto* healthLayout=new QVBoxLayout(healthPanel);
    healthLayout->addWidget(visualLabel("Connection diagnostics","heading"));
    auto* healthGrid=new QGridLayout;healthGrid->setSpacing(7);
    const std::array<QString,6> healthNames{"UDP echo RTT","Last verified echo","Echo replies","Consecutive missed","HPU ID response","Total missed echoes"};
    for(std::size_t i=0;i<healthNames.size();++i){
        healthMetrics_[i]=visualLabel("Unavailable","title");
        healthGrid->addWidget(fieldCard(healthNames[i],healthMetrics_[i]),int(i/3),int(i%3));
    }
    for(int col=0;col<3;++col)healthGrid->setColumnStretch(col,1);
    healthLayout->addLayout(healthGrid);
    healthNotice_=visualLabel("Automatic UDP handshake and heartbeat (2 s interval, 500 ms timeout, 3 misses).","muted");
    healthNotice_->setWordWrap(true);healthLayout->addWidget(healthNotice_);layout->addWidget(healthPanel);

    auto* acquisition=visualPanel();auto* acquisitionLayout=new QVBoxLayout(acquisition);
    acquisitionLayout->addWidget(visualLabel("Acquisition settings","heading"));
    auto* settings=new QGridLayout;settings->setSpacing(7);
    vref_=dbl(2.5,0.001,100,4);
    adcRange_=new QComboBox;adcRange_->addItems({"0..VREF (RANGE=0)","0..2*VREF (RANGE=1)"});
    tick_=dbl(1.0,0.001,1000.0,3);
    tick_->setToolTip("V3 tick defaults to 1 us; V4 is fixed at 10 ns. Changing the value affects NEW samples only; clear plots first.");
    settings->addWidget(fieldCard("ADC VREF (V)",vref_),0,0);
    settings->addWidget(fieldCard("ADC range",adcRange_),0,1);
    settings->addWidget(fieldCard("V3 tick (us)",tick_),0,2);
    for(int i=0;i<3;++i)settings->setColumnStretch(i,1);
    acquisitionLayout->addLayout(settings);
    connect(tick_,QOverload<double>::of(&QDoubleSpinBox::valueChanged),this,[this](double us){
        try{system_.setTickSeconds(us*1e-6);}
        catch(const std::exception& e){const QSignalBlocker block(tick_);tick_->setValue(system_.tickSeconds()*1e6);errorBox(this,errorString(e));}
    });
    tmStatus_=visualLabel("RX TM: waiting; V4 TIME64 / 10 ns; V3 TIME32 / 1 us; V1 TIME16 / 1 ms","muted");
    tmStatus_->setWordWrap(true);acquisitionLayout->addWidget(tmStatus_);layout->addWidget(acquisition);

    auto* statistics=visualPanel();auto* statLayout=new QVBoxLayout(statistics);
    statLayout->addWidget(visualLabel("Communication statistics","heading"));
    const std::array<QString,14> names{"TX packets","RX packets","RX packets / s","Parse errors","Filtered packets","V3/V4 sequence skips","V3/V4 repeated sequences","Log overflow","Socket errors","Command TX","Timestamp discontinuities","V3/V4 ambiguous jumps","V3/V4 telemetry frames","V3/V4 sequence baselines"};
    auto* metrics=new QGridLayout;metrics->setSpacing(7);
    for(int i=0;i<int(names.size());++i){
        auto* value=visualLabel("0","title");connectionMetrics_[std::size_t(i)]=value;
        metrics->addWidget(fieldCard(names[std::size_t(i)],value),i/3,i%3);
    }
    for(int i=0;i<3;++i)metrics->setColumnStretch(i,1);
    statLayout->addLayout(metrics);
    auto* gapNote=visualLabel("Global V3/V4 sequence observations span all telemetry sources, excluding command echoes and firmware-only waveform replies. The 8-bit counter cannot establish exact packet loss. ADC capture counts may reset.","muted");
    gapNote->setWordWrap(true);statLayout->addWidget(gapNote);
    timestampReason_=visualLabel("Timestamp resets: none observed","muted");
    timestampReason_->setWordWrap(true);statLayout->addWidget(timestampReason_);
    counters_=visualLabel("Next sequence: 0x00","muted");statLayout->addWidget(counters_);
    statLayout->addWidget(visualLabel("ADC command transmission","heading"));
    auto* adcTxGrid=new QGridLayout;adcTxGrid->setSpacing(7);
    for(std::size_t i=0;i<adcTxMetrics_.size();++i){
        auto* value=visualLabel("Queued 0 | Sent 0 | Failed 0 | Pending 0\nLast queue-to-write: unavailable","muted");
        value->setWordWrap(true);adcTxMetrics_[i]=value;
        adcTxGrid->addWidget(fieldCard(QString("ADC%1").arg(int(i+1)),value),int(i/2),int(i%2));
    }
    for(int i=0;i<2;++i)adcTxGrid->setColumnStretch(i,1);
    statLayout->addLayout(adcTxGrid);
    auto* txNote=visualLabel("Cumulative host socket writes since application launch. Sent does not confirm FPGA execution; latency is the last command's queue-to-write time.","muted");
    txNote->setWordWrap(true);statLayout->addWidget(txNote);
    logTelemetry_=new guitheme::FullAreaCheckBox("Log every telemetry frame");
    logRaw_=new guitheme::FullAreaCheckBox("Log raw RX packets");
    auto verbose=[this](){
        bool tm=logTelemetry_->isChecked(),rx=logRaw_->isChecked();
        system_.setVerbose(tm,rx);
    };
    connect(logTelemetry_,&QCheckBox::toggled,this,[verbose](){verbose();});
    connect(logRaw_,&QCheckBox::toggled,this,[verbose](){verbose();});
    auto* logging=new QHBoxLayout;logging->addWidget(logTelemetry_);logging->addWidget(logRaw_);logging->addStretch();
    statLayout->addLayout(logging);layout->addWidget(statistics);
    auto* logPanel=visualPanel();auto* logLayout=new QVBoxLayout(logPanel);
    logLayout->addWidget(visualLabel("Communication log","heading"));
    auto* filters=new QHBoxLayout;
    logSource_=new QComboBox;logSource_->addItem("All sources",-2);logSource_->addItem("General",-1);
    logSource_->addItem("SpikeUlike",0);
    for(int i=1;i<=4;++i)logSource_->addItem(QString("DAC%1").arg(i),i);
    for(int i=1;i<=4;++i)logSource_->addItem(QString("ADC%1").arg(i),i+4);
    logSource_->addItem("HPU",9);logSource_->addItem("Snowball",10);
    logDirection_=new QComboBox;logDirection_->addItems({"TX + RX + general","TX","RX","General"});
    logKind_=new QComboBox;logKind_->addItems({"All packet types","Command echoes","Telemetry"});
    filters->addWidget(logSource_);filters->addWidget(logDirection_);filters->addWidget(logKind_);filters->addStretch();
    filters->addWidget(btn("Clear log",page,[this](){centralRecords_.clear();centralLog_->clear();}));
    filters->addWidget(btn("Export log",page,[this](){
        const auto path=QFileDialog::getSaveFileName(this,"Export displayed communication log",{},"Text (*.txt)");
        if(path.isEmpty())return;
        QSaveFile file(path);if(!file.open(QIODevice::WriteOnly)){errorBox(this,file.errorString());return;}
        const auto data=centralLog_->toPlainText().toUtf8();
        if(file.write(data)!=data.size()||!file.commit())errorBox(this,file.errorString());
    }));
    logLayout->addLayout(filters);
    centralLog_=new QPlainTextEdit;initLog(centralLog_);centralLog_->document()->setMaximumBlockCount(4000);
    centralLog_->setMinimumHeight(200);logLayout->addWidget(centralLog_);
    for(auto* combo:{logSource_,logDirection_,logKind_})
        connect(combo,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this](int){rebuildLog();});
    auto* recordRow=new QHBoxLayout;
    packetButton_=btn("Record raw TX/RX",page,[this](){togglePacketRecording();});recordRow->addWidget(packetButton_);
    packetStatus_=visualLabel("Not recording","muted");packetStatus_->setWordWrap(true);recordRow->addWidget(packetStatus_,1);
    logLayout->addLayout(recordRow);layout->addWidget(logPanel);layout->addStretch(1);
    scroll->setWidget(page);return scroll;
}
void MercuryGui::updateConnectionIndicator(const ConnectionStatus& connection){
    const auto status=QString::fromStdString(connection.text);
    const guitheme::Theme theme(themeMode_==2||(themeMode_==0&&systemDark_));
    QString caption="Disconnected";
    QColor color=theme.red();
    QString detail=status;
    switch(connection.phase){
    case ConnectionPhase::Disconnected:break;
    case ConnectionPhase::Connecting:caption="Connecting";color=theme.orange();break;
    case ConnectionPhase::SocketOpen:caption="UDP open (unverified)";color=theme.orange();break;
    case ConnectionPhase::Handshaking:caption="Handshaking";color=theme.orange();break;
    case ConnectionPhase::Connected:
        caption=connection.udp?"FPGA connected":"TCP connected";color=theme.green();break;
    case ConnectionPhase::Unresponsive:caption="FPGA unresponsive";break;
    case ConnectionPhase::Error:caption="Connection error";break;
    }
    if(connection.udp)detail+="\nUDP reachability is verified by matching command echoes, independently of HPU Auto status.";
    const auto text=QString("● ")+caption;
    const auto style=QString("QPushButton {color:%1;background:%2;border:1px solid %1;border-radius:7px;padding:6px 10px;font-weight:600;}").arg(color.name(),theme.panel.name());
    if(connectionIndicator_->text()!=text)connectionIndicator_->setText(text);
    if(connectionIndicator_->styleSheet()!=style)connectionIndicator_->setStyleSheet(style);
    connectionIndicator_->setToolTip(detail+"\nClick to open Board Connection.");
}
void MercuryGui::applyTheme(){
    const bool dark=themeMode_==2||(themeMode_==0&&systemDark_);
    const guitheme::Theme theme(dark);
    qApp->setPalette(guitheme::palette(theme));qApp->setStyleSheet(guitheme::sheet(theme));
    themeButton_->setText(themeMode_==0?"Theme: auto":themeMode_==1?"Theme: light":"Theme: dark");
    if(chipEditor_)chipEditor_->setTheme(dark);
    updateConnectionIndicator(system_.status());
    styleSignalMonitor();styleExperiment();refreshDacDashboard();
    for(auto* plot:findChildren<QWidget*>())if(dynamic_cast<TraceWidget*>(plot))plot->update();
}
QWidget* MercuryGui::buildSpike(){
    chipEditor_=new ChipEditor(QString::fromUtf8(XU5_DEFAULT_CONFIG_DIR),
        [this](const std::string& bits){system_.programChipVerified(bits);refreshProgramming();},this);
    return chipEditor_;
}
void MercuryGui::refreshProgramming(){
    // Reuse the existing UI refresh; no new GUI timer or hardware writes.
    system_.setProgrammingMonitorVisible(chipEditor_&&chipEditor_->isVisible()&&!session_.experimentRunning());
    if(chipEditor_)chipEditor_->setProgrammingStatus(system_.programmingProgress());
}
void MercuryGui::flushLogs(){
    refreshProgramming();
    for(auto& r:system_.drainLogs(250)){
        auto line=QString::fromStdString(r.text);
        auto central=r;std::replace(central.text.begin(),central.text.end(),'\n',' ');
        centralRecords_.push_back(central);
        if(centralRecords_.size()>4000){
            if(matchesLog(centralRecords_.front())){
                QTextCursor cursor(centralLog_->document());cursor.movePosition(QTextCursor::Start);
                cursor.movePosition(QTextCursor::NextBlock,QTextCursor::KeepAnchor);cursor.removeSelectedText();
            }
            centralRecords_.pop_front();
        }
        if(matchesLog(central))addLine(centralLog_,QString::fromStdString(central.text));
        if(r.source==0 && chipEditor_)chipEditor_->appendLog(line);
        else if(r.source>=1&&r.source<=4)addLine(dacLog_,line);
        else if(r.source>=5&&r.source<=8)adcPages_[std::size_t(r.source-5)]->log(line);
        else addLine(hpuLog_,line);
    }
}
void MercuryGui::refreshCounters(){
    const auto diagnostics=system_.diagnostics();const auto& net=diagnostics.network;
    const auto connection=system_.status();connection_->setText(QString::fromStdString(connection.text));
    localPort_->setEnabled(!connection.requested);
    const auto rx=net.rx;
    updateConnectionIndicator(connection);
    const auto& health=connection.health;
    const auto ageText=[](double ms){return ms<0?QString("Unavailable"):QString("%1 s").arg(ms/1000.0,0,'f',1);};
    QString hpu="Not observed";
    if(health.lastHpuAgeMs>=0)hpu=QString("%1 (%2)").arg(health.hpuAxi==0?QString("OK"):QString("AXI error"),ageText(health.lastHpuAgeMs));
    const std::array<QString,6> healthValues{
        health.rttMs<0?QString("Unavailable"):QString("%1 ms").arg(health.rttMs,0,'f',2),
        ageText(health.lastReplyAgeMs),QString::number(qulonglong(health.replies)),
        QString::number(health.consecutiveMisses),hpu,QString::number(qulonglong(health.missed))};
    for(std::size_t i=0;i<healthValues.size();++i)if(healthMetrics_[i]->text()!=healthValues[i])healthMetrics_[i]->setText(healthValues[i]);
    QString notice="Automatic UDP heartbeat: 2 s interval, 500 ms timeout, 3 misses. HPU ID is a separate observation.";
    if(health.lossEvents)notice+=QString(" | %1 timeout episode(s); acquisition/recording data may have gaps. No hardware settings replayed.").arg(qulonglong(health.lossEvents));
    if(healthNotice_->text()!=notice)healthNotice_->setText(notice);
    const auto elapsed = clock_.elapsed();
    double dt=std::max(double(elapsed-lastCounterMs_)*1e-3,1e-6);
    double rate=double(rx-lastRx_)/dt;lastRx_=rx;lastCounterMs_=elapsed;
    const auto& seq=diagnostics.telemetrySequence;
    const auto& ts=diagnostics.timestamp;
    const std::array<QString,14> values{
        QString::number(qulonglong(net.tx)),QString::number(qulonglong(rx)),QString::number(rate,'f',0),
        QString::number(qulonglong(net.parseErrors)),QString::number(qulonglong(net.filtered)),
        QString::number(qulonglong(seq.skips)),QString::number(qulonglong(seq.repeated)),
        QString::number(qulonglong(net.logDropped)),QString::number(qulonglong(net.socketErrors)),
        QString::number(qulonglong(net.commandTx)),QString::number(qulonglong(ts.heartbeatResets+ts.clockResets)),
        QString::number(qulonglong(seq.ambiguous)),QString::number(qulonglong(seq.frames)),QString::number(qulonglong(seq.baselines))};
    const auto reason=QString("Timestamp resets: heartbeat %1 | clock %2 | Last: %3")
        .arg(qulonglong(ts.heartbeatResets)).arg(qulonglong(ts.clockResets))
        .arg(ts.lastReason.empty()?QString("None"):QString::fromStdString(ts.lastReason));
    if(timestampReason_->text()!=reason)timestampReason_->setText(reason);
    for(std::size_t i=0;i<values.size();++i)
        if(connectionMetrics_[i]->text()!=values[i])connectionMetrics_[i]->setText(values[i]);
    const auto adcTx=system_.adcTxStatistics();
    for(std::size_t i=0;i<adcTx.size();++i){
        const auto& t=adcTx[i];
        const auto latency=t.lastDelayMs<0?QString("Unavailable"):QString("%1 ms").arg(t.lastDelayMs,0,'f',2);
        const auto value=QString("Queued %1 | Sent %2 | Failed %3 | Pending %4\nLast queue-to-write: %5")
            .arg(qulonglong(t.queued)).arg(qulonglong(t.sent)).arg(qulonglong(t.failed))
            .arg(qulonglong(t.pending())).arg(latency);
        if(adcTxMetrics_[i]->text()!=value)adcTxMetrics_[i]->setText(value);
    }
    counters_->setText("Next sequence: "+sh(net.nextSequence));
    tmStatus_->setText(QString("Telemetry V%1 | V4: 64-bit / 10 ns. V3: 32-bit / %2 us. V1: 16-bit / 1 ms. "
                              "Acquisition does not depend on the UI paint rate.")
        .arg(net.lastTmVersion).arg(tick_->value()));
    refreshHpu();refreshRecording();refreshSignalDashboard();
    if(experimentTab_>=0&&tabs_->currentIndex()==experimentTab_)refreshExperimentSetup();
}
void MercuryGui::refreshPlots(){
    if(hpuMonitor_)hpuMonitor_->refresh();
    for(auto*p:adcPages_)if(p)p->refresh(fullScale());
    if(recordingMonitor_)recordingMonitor_->refresh(fullScale());
}
} // namespace xu5gui
