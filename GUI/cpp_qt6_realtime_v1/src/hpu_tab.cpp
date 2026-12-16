#include "main_window.hpp"

namespace xu5gui {
QWidget* MercuryGui::buildHpu(){
    auto*outer=new QWidget;auto*layout=new QVBoxLayout(outer);
    layout->setSpacing(9);layout->addWidget(visualLabel("HPU Core","title"));
    auto* statusPanel=visualPanel();auto* statusLayout=new QVBoxLayout(statusPanel);
    hpuStatus_=visualLabel("HPU Core source=0x09 | UDP control only | no events yet","muted");
    hpuStatus_->setWordWrap(true);statusLayout->addWidget(hpuStatus_);layout->addWidget(statusPanel);
    auto* pollControls=new QHBoxLayout;
    autoPoll_=new guitheme::FullAreaCheckBox("Auto status");autoPoll_->setChecked(false);pollControls->addWidget(autoPoll_);
    autoPollMs_=new guitheme::NoWheelSpinBox;autoPollMs_->setRange(100,60000);autoPollMs_->setValue(500);pollControls->addWidget(autoPollMs_);
    pollControls->addWidget(lbl("ms"));pollControls->addStretch();
    pollControls->addWidget(btn("Read hardware monitor",outer,[this](){try{system_.readHardwareMonitor();}catch(const std::exception& e){errorBox(this,errorString(e));}}));
    layout->addLayout(pollControls);
    auto*pages=new QTabWidget;layout->addWidget(pages,1);
    auto*control=new QWidget;auto*cv=new QVBoxLayout(control);
    auto* registerPanel=visualPanel();auto* registerLayout=new QVBoxLayout(registerPanel);
    auto* paerRow=new QHBoxLayout;
    paerRow->addWidget(visualLabel("PAER reception","heading"));
    paerState_=visualLabel("Not configured","muted");paerRow->addWidget(paerState_);
    paerRow->addStretch();
    autoPaer_=new guitheme::FullAreaCheckBox("Configure on connection");
    autoPaer_->setChecked(true);system_.setAutoPaerOnConnect(true);system_.setHardwareDetectionOnConnect(true);
    autoPaer_->setToolTip("Apply the standard PAER preset on the next verified connection. After link recovery, read registers before restoring the preset; manual PAER writes are protected.");
    connect(autoPaer_,&QCheckBox::toggled,this,[this](bool on){system_.setAutoPaerOnConnect(on);});
    paerRow->addWidget(autoPaer_);
    paerReapply_=btn("Reapply",control,[this](){
        try{system_.applyPaerVerified();}catch(const std::exception& e){errorBox(this,errorString(e));}
    });
    paerReapply_->setEnabled(false);
    paerReapply_->setToolTip("Write and verify the selected PAER preset, or read only in Preserve mode.");
    paerRow->addWidget(paerReapply_);registerLayout->addLayout(paerRow);
    paerDetail_=visualLabel("Waiting for connection","muted");paerDetail_->setWordWrap(true);
    paerReadback_=visualLabel("RX_CNFG: - | AUX_CTRL: - | CTRL: -","muted");paerReadback_->setWordWrap(true);
    registerLayout->addWidget(paerDetail_);registerLayout->addWidget(paerReadback_);
    paerProfileChoice_=new QComboBox;
    paerProfileChoice_->addItems({"Phase 1: REQ/ACK HIGH (0x140A0203)","Legacy: REQ/ACK LOW (0x02000100)","Preserve FPGA configuration"});
    paerProfileChoice_->setToolTip("Electrical preset is independent of firmware detection. Confirm ASIC polarity. Disconnect to change.");
    registerLayout->addWidget(fieldCard("PAER preset",paerProfileChoice_));
    connect(paerProfileChoice_,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this](int i){
        try{system_.setPaerProfileOverride(i==1?PaerProfile::Legacy:i==2?PaerProfile::Preserve:PaerProfile::Phase1);}
        catch(const std::exception& e){errorBox(this,errorString(e));}
    });
    registerLayout->addWidget(visualLabel("Register access","heading"));
    auto*buttons=new QHBoxLayout;
    buttons->addWidget(btn("Read project registers",control,[this](){
        try{system_.readProjectRegisters();}catch(const std::exception& e){errorBox(this,errorString(e));}
    }));
    buttons->addWidget(btn("Read all",control,[this](){
        try{system_.readAllRegisters();}catch(const std::exception& e){errorBox(this,errorString(e));}
    }));
    buttons->addStretch();registerLayout->addLayout(buttons);
    auto*raw=new QHBoxLayout;
    raw->addWidget(lbl("Address"));hpuAddress_=new QLineEdit("0x00");hpuAddress_->setMaximumWidth(90);raw->addWidget(hpuAddress_);
    raw->addWidget(lbl("Write data"));hpuValue_=new QLineEdit("0x00000000");hpuValue_->setMaximumWidth(155);raw->addWidget(hpuValue_);
    raw->addWidget(lbl("WSTRB"));hpuStrobe_=new QLineEdit("0x0F");hpuStrobe_->setMaximumWidth(70);raw->addWidget(hpuStrobe_);
    auto parseField=[](QLineEdit*e,std::uint32_t maximum){
        bool ok=false;auto value=e->text().toUInt(&ok,0);
        if(!ok||value>maximum)throw std::invalid_argument("Invalid HPU hexadecimal field");
        return value;
    };
    raw->addWidget(btn("Read",control,[this,parseField](){
        try{sendHpuRead(Byte(parseField(hpuAddress_,255)));}
        catch(const std::exception&e){errorBox(this,errorString(e));}
    }));
    raw->addWidget(btn("Write",control,[this,parseField](){
        try{sendHpuWrite(Byte(parseField(hpuAddress_,255)),parseField(hpuValue_,0xffffffffu),Byte(parseField(hpuStrobe_,15)));}
        catch(const std::exception&e){errorBox(this,errorString(e));}
    }));
    raw->addStretch();registerLayout->addLayout(raw);cv->addWidget(registerPanel);
    regsTable_=new QTableWidget(int(HpuRegisters.size()),6);
    regsTable_->setHorizontalHeaderLabels({"Address","Register","Access","Value","AXI","Description"});
    regsTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);regsTable_->setAlternatingRowColors(true);
    regsTable_->horizontalHeader()->setSectionResizeMode(5,QHeaderView::Stretch);
    regsTable_->setColumnWidth(1,175);regsTable_->setColumnWidth(3,125);regsTable_->setColumnWidth(5,450);
    for(int i=0;i<int(HpuRegisters.size());++i){
        auto r=HpuRegisters[std::size_t(i)];
        QStringList cells{sh(r.addr),r.name,r.access,"-","-",r.description};
        for(int c=0;c<6;++c)regsTable_->setItem(i,c,new QTableWidgetItem(cells[c]));
    }
    connect(regsTable_,&QTableWidget::cellClicked,this,[this](int row,int){
        if(row>=0&&row<int(HpuRegisters.size())){
            hpuAddress_->setText(sh(HpuRegisters[std::size_t(row)].addr));
            if(regsTable_->item(row,3)&&regsTable_->item(row,3)->text()!="-")
                hpuValue_->setText(regsTable_->item(row,3)->text());
        }
    });
    cv->addWidget(regsTable_,1);pages->addTab(control,"Registers and configuration");
    auto* monitorScroll=new QScrollArea;monitorScroll->setWidgetResizable(true);
    auto* monitor=new QWidget;monitorScroll->setWidget(monitor);auto* ml=new QVBoxLayout(monitor);
    hardwareSummary_=visualLabel("Hardware monitor not verified","heading");hardwareSummary_->setWordWrap(true);ml->addWidget(hardwareSummary_);
    auto* debugPanel=visualPanel();auto* debugLayout=new QVBoxLayout(debugPanel);
    debugLayout->addWidget(visualLabel("ASIC digital debug inputs (sampled levels)","heading"));
    auto* dg=new QGridLayout;dg->setSpacing(6);
    for(int i=0;i<19;++i){
        auto* card=visualPanel();auto* cl=new QVBoxLayout(card);cl->setContentsMargins(8,5,8,5);
        cl->addWidget(visualLabel(QString("DBG%1").arg(i+1),"heading"));
        cl->addWidget(visualLabel(QString::fromLatin1(Phase1DebugPins[std::size_t(i)]),"muted"));
        hardwareDebug_[i]=visualLabel("--","muted");cl->addWidget(hardwareDebug_[i]);dg->addWidget(card,i/4,i%4);
    }
    debugLayout->addLayout(dg);ml->addWidget(debugPanel);
    auto* dacPanel=visualPanel();auto* dl=new QVBoxLayout(dacPanel);
    dl->addWidget(visualLabel("DAC scheduler activity (not measured voltage)","heading"));
    auto* dgrid=new QGridLayout;dgrid->setSpacing(4);
    for(int ch=0;ch<8;++ch)dgrid->addWidget(lbl(QString(QChar(char('A'+ch)))),0,ch+1);
    for(int d=0;d<4;++d){dgrid->addWidget(lbl(QString("DAC %1").arg(d+1)),d+1,0);
        for(int ch=0;ch<8;++ch){auto& cell=hardwareDac_[8*d+ch];cell=visualLabel("--","muted");cell->setAlignment(Qt::AlignCenter);dgrid->addWidget(cell,d+1,ch+1);}
    }
    dl->addLayout(dgrid);ml->addWidget(dacPanel);
    auto* progPanel=visualPanel();auto* pl=new QVBoxLayout(progPanel);
    pl->addWidget(visualLabel("ASIC programmer and bias power","heading"));
    hardwareProgram_=visualLabel("--","muted");hardwareProgram_->setWordWrap(true);pl->addWidget(hardwareProgram_);
    hardwareCount_=visualLabel("Completed latch pulses: --","muted");pl->addWidget(hardwareCount_);
    ml->addWidget(progPanel);ml->addStretch();pages->addTab(monitorScroll,"Hardware monitor");
    auto* eventScroll=new QScrollArea;eventScroll->setWidgetResizable(true);
    auto*events=new QWidget;auto*ev=new QVBoxLayout(events);eventScroll->setWidget(events);
    auto*actions=new QHBoxLayout;
    actions->addWidget(btn("Save CSV",events,[this](){
        auto path=QFileDialog::getSaveFileName(this,"Save HPU events",{},"CSV (*.csv)");if(path.isEmpty())return;
        QFile file(path);if(!file.open(QIODevice::WriteOnly|QIODevice::Text)){errorBox(this,"Cannot write CSV");return;}
        QTextStream out(&file);
        out<<"index,host_unix_time,tel_seq,fpga_time,raw_event_hex,address9,version,fpga_time_seconds\n";
        for(const auto&e:system_.allEvents())
            out<<e.index<<','<<QString::number(e.hostSeconds,'f',9)<<','<<int(e.seq)<<','<<qulonglong(e.fpgaTime)<<','
               <<sh(e.rawEvent,8)<<','<<e.address<<','<<int(e.version)<<','<<QString::number(e.fpgaSeconds,'f',9)<<'\n';
    }));
    actions->addWidget(btn("Save binary raw32",events,[this](){
        auto path=QFileDialog::getSaveFileName(this,"Save HPU raw events",{},"Binary (*.bin)");if(path.isEmpty())return;
        QFile file(path);if(!file.open(QIODevice::WriteOnly)){errorBox(this,"Cannot write binary file");return;}
        for(const auto&e:system_.allEvents()){
            QByteArray word;word.append(char(e.rawEvent>>24));word.append(char(e.rawEvent>>16));
            word.append(char(e.rawEvent>>8));word.append(char(e.rawEvent));file.write(word);
        }
    }));
    aerRecordButton_=btn("Record AER",events,[this](){toggleAerRecording();});actions->addWidget(aerRecordButton_);
    actions->addStretch();ev->addLayout(actions);
    aerRecordStatus_=visualLabel("Not recording","muted");aerRecordStatus_->setWordWrap(true);ev->addWidget(aerRecordStatus_);
    addUnifiedRecordingPanel(ev,events);
    hpuMonitor_=new HpuEventMonitor(system_,events);ev->addWidget(hpuMonitor_,1);
    pages->addTab(eventScroll,"Events and plots");
    auto* inspector=new QWidget;auto* inspectorLayout=new QVBoxLayout(inspector);
    inspectorLayout->addWidget(visualLabel("Recent received events","heading"));
    eventTable_=new QTableWidget(0,7);
    eventTable_->setHorizontalHeaderLabels({"#","Host time","FPGA time (s)","TEL_SEQ","RAW32","ADDR9","Bits"});
    eventTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);eventTable_->setAlternatingRowColors(true);
    eventTable_->horizontalHeader()->setStretchLastSection(true);
    inspectorLayout->addWidget(eventTable_,1);pages->addTab(inspector,"Raw events");
    pages->setCurrentWidget(eventScroll);
    auto*logTab=new QWidget;auto*lg=new QVBoxLayout(logTab);
    hpuLog_=new QPlainTextEdit;initLog(hpuLog_);lg->addWidget(hpuLog_);
    lg->addWidget(btn("Clear log",logTab,[this](){hpuLog_->clear();}));
    pages->addTab(logTab,"Raw log");
    auto polling=[this](){system_.setHpuPolling(autoPoll_->isChecked(),autoPollMs_->value());};
    connect(autoPollMs_,QOverload<int>::of(&QSpinBox::valueChanged),this,[polling](int){polling();});
    connect(autoPoll_,&QCheckBox::toggled,this,[polling](bool){polling();});
    return outer;
}

void MercuryGui::sendHpuRead(Byte addr){
    try{system_.readHpuRegister(addr);}catch(const std::exception&e){errorBox(this,errorString(e));}
}
void MercuryGui::sendHpuWrite(Byte addr,std::uint32_t data,Byte strobe){
    try{system_.writeHpuRegister(addr,data,strobe);}catch(const std::exception&e){errorBox(this,errorString(e));}
}
void MercuryGui::refreshHardwareMonitor(){
    const auto monitor=system_.hardwareMonitor(std::min(5000,3*autoPollMs_->value()+1000));
    const auto detected=system_.detectedPaerProfile();
    const auto effective=system_.paerProfile();
    const auto connection=system_.status();
    const bool ready=connection.udp&&connection.phase==ConnectionPhase::Connected;
    const QString detectedText=!ready?"Unknown":monitor.supported?"Phase 1 (0x534D0001)":
        detected==PaerProfile::Legacy?"Legacy (monitor unavailable)":detected==PaerProfile::Phase1?"Phase 1 (status stale)":"Unknown / awaiting identification";
    const QString preset=effective==PaerProfile::Preserve?"Preserve FPGA configuration":effective==PaerProfile::Legacy?"0x02000100":"0x140A0203";
    firmwareMonitor_->setText("Hardware monitor: "+detectedText+" | PAER preset: "+preset);
    hardwareSummary_->setText(detectedText+" | PAER preset: "+preset);
    paerProfileChoice_->setEnabled(!connection.requested);
    paerReapply_->setText(effective==PaerProfile::Preserve?"Read back":"Reapply");
    const guitheme::Theme theme(QApplication::palette().color(QPalette::Window).lightness()<128);
    auto level=[&](QLabel* label,std::optional<bool> value,const char* on,const char* off){
        const auto text=QString::fromLatin1(value?(*value?on:off):"--");
        if(label->text()!=text)label->setText(text);
        const auto style=accentPillStyle(theme,value&&*value?theme.green():theme.muted);
        if(label->styleSheet()!=style)label->setStyleSheet(style);
    };
    for(unsigned i=0;i<19;++i)level(hardwareDebug_[i],monitor.debugHigh(i),"HIGH","LOW");
    int active=0;
    for(unsigned d=0;d<4;++d)for(unsigned ch=0;ch<8;++ch){
        const auto value=monitor.dacActive(d,ch);if(value==true)++active;
        level(hardwareDac_[8*d+ch],value,"ON","OFF");
    }
    (void)active;refreshDacDashboard();
    auto flag=[&](unsigned i){const auto v=monitor.programmerFlag(i);return QString(v?(*v?"Yes":"No"):"--");};
    const auto marker=monitor.marker();
    hardwareProgram_->setText(QString("Busy: %1 | Done: %2 | Marker match: %3 | Error: %4 | Overflow: %5 | Readback valid: %6\nBias power: %7 | First latch: %8 | LATCH high: %9 | ENABLE high: %10 | Marker: %11")
        .arg(flag(0)).arg(flag(1)).arg(flag(2)).arg(flag(3)).arg(flag(4)).arg(flag(5)).arg(flag(6)).arg(flag(7)).arg(flag(8)).arg(flag(9)).arg(marker?sh(*marker):QString("--")));
    hardwareCount_->setText(QString("Completed latch pulses: %1").arg(monitor.completedLatches?QString::number(qulonglong(*monitor.completedLatches)):QString("--")));
}
void MercuryGui::refreshHpu(){
    refreshHardwareMonitor();
    const auto paer=system_.paerStatus();
    const auto connection=system_.status();
    const guitheme::Theme theme(QApplication::palette().color(QPalette::Window).lightness()<128);
    QString caption;QColor accent=theme.muted;
    switch(paer.phase){
    case PaerPhase::Idle:caption="Not configured";break;
    case PaerPhase::Waiting:caption="Waiting";accent=theme.orange();break;
    case PaerPhase::Applying:caption="Applying";accent=theme.blue();break;
    case PaerPhase::Verifying:caption="Verifying";accent=theme.blue();break;
    case PaerPhase::Configured:caption="Configured";accent=theme.green();break;
    case PaerPhase::Custom:caption="Custom / unverified";accent=theme.orange();break;
    case PaerPhase::Failed:caption="Verification failed";accent=theme.red();break;
    }
    const bool busy=paer.phase==PaerPhase::Applying||paer.phase==PaerPhase::Verifying;
    const bool ready=connection.udp&&connection.phase==ConnectionPhase::Connected;
    if(!ready&&paer.phase==PaerPhase::Configured){caption="State unknown";accent=theme.orange();}
    const auto style=accentPillStyle(theme,accent);
    if(paerState_->text()!=caption)paerState_->setText(caption);
    if(paerState_->styleSheet()!=style)paerState_->setStyleSheet(style);
    const auto detail=QString::fromStdString(paer.detail);
    if(paerDetail_->text()!=detail)paerDetail_->setText(detail);
    QStringList readback;
    const std::array<QString,3> names{{"RX_CNFG","AUX_CTRL","CTRL"}};
    for(std::size_t i=0;i<names.size();++i){
        QString value=paer.read[i]?sh(paer.values[i],8):QString("-");
        if(paer.read[i]&&paer.axi[i]!=0)value+=" (AXI error)";
        readback<<names[i]+": "+value;
    }
    const auto text=readback.join(" | ");
    if(paerReadback_->text()!=text)paerReadback_->setText(text);
    if(paerReapply_->isEnabled()!=(ready&&!busy))paerReapply_->setEnabled(ready&&!busy);
    for(int i=0;i<int(HpuRegisters.size());++i){
        auto address=Byte(HpuRegisters[std::size_t(i)].addr);
        std::uint32_t value=0;int axi=0;
        if(system_.hpuRegister(address,value,axi)){
            regsTable_->item(i,3)->setText(sh(value,8));
            regsTable_->item(i,4)->setText(sh(axi));
        }
    }
    static std::uint64_t lastEvents=std::numeric_limits<std::uint64_t>::max();
    const auto history=system_.eventHistoryInfo();
    hpuStatus_->setText(QString("HPU Core source=0x09 | total events=%1 | since clear=%2 | buffered last 250000 | 9-bit address")
        .arg(qulonglong(history.total)).arg(qulonglong(history.sinceClear)));
    if(hpuMonitor_)hpuMonitor_->refreshStatistics();
    if(!eventTable_->isVisible())return;
    if(history.revision==lastEvents)return;
    auto snapshot=system_.eventHistorySnapshot(150);
    lastEvents=snapshot.info.revision;
    const auto& recent=snapshot.events;
    eventTable_->setUpdatesEnabled(false);
    eventTable_->setRowCount(int(recent.size()));
    for(int i=0;i<int(recent.size());++i){
        const auto&e=recent[std::size_t(i)];
        QDateTime dt=QDateTime::fromMSecsSinceEpoch(qint64(e.hostSeconds*1000));
        QStringList cells{QString::number(e.index),dt.toString("HH:mm:ss.zzz"),QString::number(e.fpgaSeconds,'f',9),
                           sh(e.seq),sh(e.rawEvent,8),sh(e.address,3),QString::number(e.address,2).rightJustified(9,'0')};
        for(int j=0;j<7;++j){
            auto* item=eventTable_->item(i,j);
            if(!item){item=new QTableWidgetItem;eventTable_->setItem(i,j,item);}
            item->setText(cells[j]);
        }
    }
    eventTable_->setUpdatesEnabled(true);

}
} // namespace xu5gui
