#pragma once
#include "gui_common.hpp"
#include "hpu_event_monitor.hpp"
#include <QtWidgets/QTabWidget>
#include <QtCore/QSignalBlocker>
#include <QtCore/QRandomGenerator>
#include <QtGui/QPainter>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QGroupBox>
#include <QtWidgets/QTableWidget>
#include <QtWidgets/QMessageBox>
#include <QtCore/QTimer>
#include <QtCore/QElapsedTimer>
#include <deque>

namespace xu5gui {
// Reuse exactly the HPU Core plot widgets; Snowball has its own address
// interpretation. A raw rail-decoded address is not a PAER address.
class SnowballEventMonitor final : public QWidget {
    std::deque<SnblEvent> history_;
    std::vector<SnblEvent> frozen_;
    std::array<QPushButton*,66> taxels_{};
    std::array<QLabel*,4> metrics_{};
    QComboBox *group_{},*window_{};
    QCheckBox *ebb_{},*flood_{};
    QLineEdit* filter_{};
    QPushButton* pause_{};
    QLabel* detail_{};
    eventui::Raster* raster_{};
    eventui::RatePlot* rate_{};
    std::bitset<512> raw_;
    bool paused_=false;
    std::uint64_t total_=0,evicted_=0,hostDrops_=0,invalid_=0,high_=0,frozenHigh_=0,frozenTotal_=0;
    bool selected(const SnblEvent& e)const{
        if(!raw_.test(e.address)||!(e.polarity?flood_->isChecked():ebb_->isChecked()))return false;
        if(group_->currentIndex()==0)return true;
        return e.classification==1&&e.taxel>=1&&e.taxel<=66&&taxels_[e.taxel-1]->isChecked();
    }
    void render(){
        const auto high=paused_?frozenHigh_:high_;
        const auto seconds=window_->currentData().toDouble();
        const bool raw=group_->currentIndex()==0;
        std::vector<eventui::Row> rows;
        std::array<int,256> index;index.fill(-1);
        for(int a=1;a<=(raw?127:66);++a){
            if(raw?!raw_.test(a):!taxels_[a-1]->isChecked())continue;
            for(int pol=0;pol<2;++pol){
                if(!(pol?flood_->isChecked():ebb_->isChecked()))continue;
                const int key=a*2+pol;
                index[key]=int(rows.size());
                rows.push_back({key,QString("%1%2 / %3").arg(raw?"A":"T").arg(a).arg(pol?"Flood":"Ebb"),pol?"FA Flood":"FA Ebb"});
            }
        }
        std::vector<eventui::Mark> marks;
        std::array<double,60> all{},filtered{};
        std::bitset<66> active;
        std::uint64_t global=0,chosen=0,unknown=0;
        auto consume=[&](const SnblEvent& e){
            if(e.start>high)return;
            const auto dt=high-e.start;
            const double age=double(dt)*1e-8;
            const bool sel=selected(e);
            if(dt<100000000ULL){
                ++global;if(sel)++chosen;
                if(e.classification==1&&e.taxel>=1&&e.taxel<=66)active.set(e.taxel-1);
                if(e.classification==0)++unknown;
            }
            if(dt<3000000000ULL){
                const auto bin=59-std::size_t(dt/50000000ULL);
                all[bin]+=2.;if(sel)filtered[bin]+=2.;
            }
            if(sel&&age<=seconds){
                const auto key=2*int(raw?e.address:e.taxel)+e.polarity;
                if(index[key]>=0)marks.push_back({index[key],-age});
            }
        };
        if(paused_)for(const auto& e:frozen_)consume(e);
        else for(const auto& e:history_)consume(e);
        if(raster_->acceptsLiveData())raster_->setData(std::move(rows),std::move(marks),seconds);
        rate_->setData(all,filtered);
        metrics_[0]->setText(QString::number(qulonglong(paused_?frozenTotal_:total_)));
        metrics_[1]->setText(QString::number(qulonglong(global))+" /s");
        metrics_[2]->setText(QString("%1 / 66").arg(int(active.count())));
        metrics_[3]->setText(QString::number(qulonglong(chosen))+" /s");
        detail_->setText(QString("%1 plotted | %2 | Unknown in last 1 s: %3 | Host queue evictions: %4 | History evictions: %5 | Invalid: %6")
          .arg(qulonglong(raster_->visibleCount())).arg(raster_->zoomLocked()?"Zoomed / frozen":paused_?"Paused":"Live — latest received SNBL tick")
          .arg(qulonglong(unknown)).arg(qulonglong(hostDrops_)).arg(qulonglong(evicted_)).arg(qulonglong(invalid_)));
    }
    void refit(){raster_->resetZoom();render();}
public:
    explicit SnowballEventMonitor(QWidget* parent=nullptr):QWidget(parent){
        using namespace eventui;
        raw_.set();raw_.reset(0);
        auto* root=new QVBoxLayout(this);root->setContentsMargins(0,0,0,0);
        auto* cards=new QHBoxLayout;root->addLayout(cards);
        const std::array<QString,4> names{{"Total received events","Global rate (1 s)","Active mapped taxels","Selected rate (1 s)"}};
        for(int i=0;i<4;++i){auto* c=panel();auto* l=new QVBoxLayout(c);l->addWidget(label(names[i]));metrics_[i]=label("0","title");l->addWidget(metrics_[i]);cards->addWidget(c,1);}
        auto* body=new QHBoxLayout;root->addLayout(body,1);
        auto* sidePanel=panel();auto* side=new QVBoxLayout(sidePanel);
        side->addWidget(label("Display selection","heading"));
        auto* msg=label("Raw address mode includes unknown, extra and upstream events. Filters affect display only; no ASIC programming.");msg->setWordWrap(true);side->addWidget(msg);
        auto* actions=new QHBoxLayout;actions->addWidget(label("Mapped taxels","heading"),1);
        for(bool on:{true,false}){auto* b=new QPushButton(on?"All":"Clear");actions->addWidget(b);
            connect(b,&QPushButton::clicked,this,[this,on]{for(auto* t:taxels_){QSignalBlocker block(t);t->setChecked(on);}refit();});}
        side->addLayout(actions);
        auto* grid=new QGridLayout;grid->setSpacing(3);
        for(int i=0;i<66;++i){auto* b=new QPushButton(QString::number(i+1));b->setCheckable(true);b->setChecked(true);b->setProperty("visualRole",QString("channel"));b->setMinimumWidth(31);b->setStyleSheet("padding:4px 3px;");taxels_[i]=b;grid->addWidget(b,i/6,i%6);connect(b,&QPushButton::toggled,this,[this]{refit();});}
        side->addLayout(grid);
        ebb_=new QCheckBox("FA Ebb");ebb_->setChecked(true);flood_=new QCheckBox("FA Flood");flood_->setChecked(true);
        side->addWidget(ebb_);side->addWidget(flood_);
        connect(ebb_,&QCheckBox::toggled,this,[this]{refit();});connect(flood_,&QCheckBox::toggled,this,[this]{refit();});
        side->addWidget(label("Raw address filter (1–127)"));
        filter_=new QLineEdit;filter_->setPlaceholderText("All, or 1, 5-12, 0x7F");side->addWidget(filter_);
        auto* apply=new QPushButton("Apply address filter");side->addWidget(apply);
        connect(apply,&QPushButton::clicked,this,[this]{std::bitset<512> next;
            if(!parseAddresses(filter_->text(),next)||(!filter_->text().trimmed().isEmpty()&&(next.test(0)||(next>>128).any()))){QMessageBox::warning(this,"SNBL filter","Use addresses 1..127.");return;}next.reset(0);raw_=next;refit();});
        connect(filter_,&QLineEdit::returnPressed,apply,&QPushButton::click);
        auto* clearFilter=new QPushButton("Clear address filter");side->addWidget(clearFilter);connect(clearFilter,&QPushButton::clicked,this,[this]{filter_->clear();raw_.set();raw_.reset(0);refit();});
        side->addStretch();
        auto* scroll=new QScrollArea;scroll->setWidgetResizable(true);scroll->setWidget(sidePanel);scroll->setMinimumWidth(290);scroll->setMaximumWidth(360);body->addWidget(scroll);
        auto* work=new QVBoxLayout;body->addLayout(work,1);auto* bar=new QHBoxLayout;work->addLayout(bar);
        bar->addWidget(label("Spike raster","heading"),1);
        window_=new QComboBox;for(double v:{.001,.01,.1,.5,1.,5.,10.,30.})window_->addItem(v<1?QString("%1 ms").arg(v*1000):QString("%1 s").arg(v),v);window_->setCurrentIndex(5);bar->addWidget(window_);
        group_=new QComboBox;group_->addItems({"Raw address (all classes)","By mapped taxel"});bar->addWidget(group_);
        pause_=new QPushButton("Pause");pause_->setCheckable(true);bar->addWidget(pause_);
        auto* fit=new QPushButton("Fit / Live");bar->addWidget(fit);
        auto* clear=new QPushButton("Clear plots");bar->addWidget(clear);
        raster_=new Raster;work->addWidget(raster_,4);
        detail_=label("Waiting for SNBL events");detail_->setWordWrap(true);work->addWidget(detail_);
        auto* ratePanel=panel();auto* rl=new QVBoxLayout(ratePanel);rl->addWidget(label("Received event rate | Global (blue) / Selected (teal)","heading"));rate_=new RatePlot;rl->addWidget(rate_);work->addWidget(ratePanel,1);
        connect(window_,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this]{refit();});
        connect(group_,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this]{refit();});
        connect(pause_,&QPushButton::toggled,this,[this](bool on){paused_=on;pause_->setText(on?"Resume":"Pause");if(on){frozen_.assign(history_.begin(),history_.end());frozenHigh_=high_;frozenTotal_=total_;}else frozen_.clear();refit();});
        auto live=[this]{if(pause_->isChecked())pause_->setChecked(false);else refit();};
        connect(fit,&QPushButton::clicked,this,live);raster_->setFitCallback(live);
        connect(clear,&QPushButton::clicked,this,[this]{history_.clear();frozen_.clear();high_=frozenHigh_=0;refit();});
        render();
    }
    void reset(){history_.clear();frozen_.clear();total_=evicted_=hostDrops_=invalid_=high_=frozenHigh_=frozenTotal_=0;{QSignalBlocker b(pause_);pause_->setChecked(false);}paused_=false;pause_->setText("Pause");refit();}
    void add(const SnblBatch& b){
        total_=b.total;hostDrops_=b.dropped;invalid_=b.invalid;
        for(const auto& e:b.events){high_=std::max(high_,e.start);if(history_.size()==250000){history_.pop_front();++evicted_;}history_.push_back(e);}
        // Bound time history to 30 s as well as a hard event count; late
        // arrivals within the retained window are still plotted.
        while(!history_.empty()&&high_-history_.front().start>3000000000ULL)history_.pop_front();
        if(isVisible()&&!paused_)render();
    }
};
class SnowballPage : public QWidget {
    SpikeUlike& system_;
    QLineEdit *pinMap_{},*taxelMask_{},*manual_{};
    QCheckBox* extra_{};
    QLabel *status_{},*pins_{},*map_{},*rx_{},*counts_{};
    QTableWidget* table_{};
    SnowballEventMonitor* monitor_{};
    QCheckBox* autoRead_{};
    QLabel* hint_{};
    QElapsedTimer pollClock_;
    unsigned pollIndex_=0;
    bool polling_=false;
    QTimer* timer_{};
    std::vector<QPushButton*> mutations_;
    QPushButton* disarm_{};
    std::uint32_t txid_=0;
    SnblOp pendingOp_=SnblOp::Pins;
    bool pending_=false,known_=false,armed_=false,permit_=false,quiet_=false,manualMode_=false;
    std::uint64_t generation_=0,loss_=0;
    QElapsedTimer elapsed_,fresh_;
    static QString hexText(const Bytes& p){return QString::fromStdString(hex(p));}
    static QString number(std::uint64_t n){return QString::number(qulonglong(n));}
    void invalidate(){known_=false;armed_=false;permit_=false;quiet_=false;manualMode_=false;pending_=false;pins_->setText("Unknown; read pin status.");map_->setText("Unknown");rx_->setText("Unknown");}
    void send(SnblOp op,const Bytes& args={},bool poll=false){
        if(pending_&&op!=SnblOp::Disarm){status_->setText("Wait for response or timeout.");return;}
        try{
            const auto id=QRandomGenerator::global()->generate();
            system_.snowball(op,id,args);txid_=id;pendingOp_=op;pending_=true;polling_=poll;elapsed_.start();
            if(!poll)status_->setText("Queued transaction "+sh(id,8)+"; awaiting FPGA response.");
        }catch(const std::exception& e){status_->setText(errorString(e));}
    }
    void mutate(SnblOp op,const Bytes& args={}){
        if(!known_||!fresh_.isValid()||fresh_.elapsed()>5000||!permit_){status_->setText("Read fresh pin status; programming permit required.");return;}
        if(op==SnblOp::Manual?(!armed_||!manualMode_):(armed_||!quiet_)){status_->setText("Requires appropriate armed/manual or disarmed/quiescent state.");return;}
        if(QMessageBox::question(this,"Snowball physical control",
          "Confirm the ASIC wiring and voltage are correct and traffic is quiescent for this operation. ARM enables physical output drivers. Continue?",
          QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes)return;
        send(op,args);
    }
    void reply(const SnblReply& r){
        if(!pending_||r.txid!=txid_||r.op!=Byte(pendingOp_))return;
        pending_=false;const auto& d=r.data;
        if(!polling_||r.status!=0)status_->setText(QString("FPGA response: op %1 | tx %2 | status %3 | tick %4").arg(sh(r.op),sh(r.txid,8),sh(r.status),number(r.time)));
        if(r.status!=0){known_=false;return;}
        if(r.op>=1&&r.op<=5){
            known_=true;fresh_.start();armed_=d[0]&1;manualMode_=d[0]&2;permit_=d[0]&4;quiet_=d[0]&8;
            const auto monitor=be16(d.data()+1);
            pins_->setText(QString("Armed %1 | Manual %2 | Permit %3 | Quiet %4 | IN %5 | OUT %6 | OE %7\nInput map %8 | Output map %9 | Invert IN %10 OUT %11")
                .arg(armed_).arg(manualMode_).arg(permit_).arg(quiet_).arg(sh(monitor,3),sh(d[3]),sh(d[4]),hexText(Bytes(d.begin()+5,d.begin()+11)),hexText(Bytes(d.begin()+11,d.begin()+15)),sh(be16(d.data()+15),3),sh(d[17])));
        }else if(r.op==6||r.op==7){
            map_->setText(QString("Logical valid %1 | Busy %2 | Extra %3 | Enabled %4 | Epoch %5 | Mask %6")
                .arg(bool(d[0]&1)).arg(bool(d[0]&2)).arg(bool(d[0]&4)).arg(int(d[1])).arg(number(be32(d.data()+2)),hexText(Bytes(d.begin()+6,d.begin()+15))));
        }else if(r.op==8){
            rx_->setText(QString("FIFO %1 / 4096 | Full %2 | Fault %3 | Fault code %4").arg(be16(d.data())).arg(bool(d[2]&1)).arg(bool(d[2]&2)).arg(int(d[3])));
        }
    }
    void refresh(){
        const auto connection=system_.status();auto b=system_.drainSnowball();
        const bool online=connection.udp&&connection.phase==ConnectionPhase::Connected;
        if(b.generation!=generation_||connection.health.lossEvents!=loss_){
            generation_=b.generation;loss_=connection.health.lossEvents;invalidate();table_->setRowCount(0);monitor_->reset();status_->setText("Session changed; read status again.");
        }
        if(!online){invalidate();status_->setText("No verified UDP connection; hardware state unknown.");}
        else{
            for(const auto& r:b.replies)reply(r);
            if(pending_&&elapsed_.elapsed()>3000){pending_=false;known_=false;status_->setText("Response timeout: hardware state unknown. No automatic retry.");}
        }
        counts_->setText(QString("Received %1 | Host queue evictions %2 | Invalid %3 | display last 500 events").arg(number(b.total),number(b.dropped),number(b.invalid)));
        monitor_->add(b);
        if(!b.events.empty()){
            const auto start=b.events.size()>500?b.events.size()-500:0;
            table_->setUpdatesEnabled(false);
            for(std::size_t i=start;i<b.events.size();++i){
                const auto& e=b.events[i];if(table_->rowCount()==500)table_->removeRow(0);
                const int row=table_->rowCount();table_->insertRow(row);
                const QStringList values{number(e.start),number(e.end),number(e.end-e.start),QString::number(e.address),e.polarity?"Flood":"Ebb",QStringList{"Unknown","Local","Extra","Upstream"}.at(e.classification),QString::number(e.taxel),QString::number(e.upstream),number(e.epoch)};
                for(int c=0;c<values.size();++c)table_->setItem(row,c,new QTableWidgetItem(values[c]));
            }table_->setUpdatesEnabled(true);table_->scrollToBottom();
        }
        for(auto* b:mutations_)b->setEnabled(online&&!pending_&&known_&&fresh_.isValid()&&fresh_.elapsed()<=5000&&permit_);
        disarm_->setEnabled(online);
        if(!online)hint_->setText("Connect to board first.");
        else if(!known_||!fresh_.isValid()||fresh_.elapsed()>5000)hint_->setText("Awaiting fresh SNBL pin readback. Check Phase 3 BOOT.BIN if readback times out.");
        else if(!permit_)hint_->setText("PERMIT=0: SNBL RX disabled. FPGA requires successful ASIC programming, bias enabled, no programming error.");
        else if(!armed_)hint_->setText(quiet_?"DISARMED: no SNBL reception. Select SNBL in actual ASIC configuration, verify mask, then explicitly ARM auto when quiescent.":"DISARMED, QUIET=0: cannot arm. LAST/OBS rails not confirmed idle or buffered traffic remains.");
        else if(manualMode_)hint_->setText("MANUAL mode: automatic RX disabled. Disarm before switching to automatic RX.");
        else if(b.total==0)hint_->setText("ARMED auto, no decoded SNBL events yet. Check ASIC AER switch (FA Ebb/Flood), RX status and physical LAST rails. PAER events are independent.");
        else hint_->setText("SNBL telemetry received. Raw address plot includes all decoded classes; mapped plot requires valid map.");
        if(online&&autoRead_->isChecked()&&!pending_&&(!pollClock_.isValid()||pollClock_.elapsed()>=1000)){
            constexpr std::array<SnblOp,3> ops{{SnblOp::Pins,SnblOp::ReadMap,SnblOp::RxStatus}};
            send(ops[pollIndex_++%3],{},true);pollClock_.start();
        }
    }
public:
    explicit SnowballPage(SpikeUlike& sys,QWidget* parent=nullptr):QWidget(parent),system_(sys){
        auto* root=new QVBoxLayout(this);
        auto* title=eventui::label("Snowball AER | Phase 3 | independent of PAER","heading");root->addWidget(title);
        hint_=new QLabel("Connect to board first.");hint_->setWordWrap(true);root->addWidget(hint_);
        auto* pages=new QTabWidget;root->addWidget(pages,1);
        monitor_=new SnowballEventMonitor;pages->addTab(monitor_,"Events and plots");
        auto* controls=new QWidget;auto* layout=new QVBoxLayout(controls);pages->addTab(controls,"Control and pin status");
        auto* note=new QLabel("Read status first. No automatic ARM or writes. Disconnecting does not disarm the FPGA. Confirm actual ASIC mask and quiescence. Disarm before reprogramming. Timestamps are 10 ns FPGA ticks; not ASIC generation time.");note->setWordWrap(true);layout->addWidget(note);
        status_=new QLabel("Read pin status to detect Phase 3.");status_->setWordWrap(true);layout->addWidget(status_);
        auto* read=new QHBoxLayout;layout->addLayout(read);
        auto button=[&](QHBoxLayout* l,const QString& name,auto action,bool mutation=false){
            auto* b=new QPushButton(name);l->addWidget(b);connect(b,&QPushButton::clicked,this,action);
            if(mutation){mutations_.push_back(b);b->setEnabled(false);}return b;
        };
        autoRead_=new QCheckBox("Auto read status");autoRead_->setChecked(true);read->addWidget(autoRead_);
        button(read,"Read pins",[this]{send(SnblOp::Pins);});button(read,"Read map",[this]{send(SnblOp::ReadMap);});button(read,"Read RX status",[this]{send(SnblOp::RxStatus);});
        disarm_=button(read,"DISARM",[this]{send(SnblOp::Disarm);});disarm_->setEnabled(false);
        button(read,"ARM auto",[this]{mutate(SnblOp::Arm,{0});},true);button(read,"ARM manual",[this]{mutate(SnblOp::Arm,{1});},true);
        pins_=new QLabel("Unknown; read pin status.");pins_->setWordWrap(true);layout->addWidget(pins_);
        auto* pinRow=new QHBoxLayout;layout->addLayout(pinRow);pinRow->addWidget(new QLabel("Pin map (13 hex bytes)"));
        pinMap_=new QLineEdit("0A 98 76 54 32 10 76 54 32 10 00 00 00");pinMap_->setToolTip("6 input map bytes, 4 output map bytes, 2 input inversion bytes, 1 output inversion byte. Nibble i selects physical pin index. IN: LAST[0..3], FIRST_EN, OBS[0..3], OBS_EN, TE. OUT: FIRST[0..3], T0, T1, EXTRA_EN, LAST_EN.");pinRow->addWidget(pinMap_,1);
        button(pinRow,"Apply pin map",[this]{try{mutate(SnblOp::PinMap,parseHex(pinMap_->text().toStdString()));}catch(const std::exception& e){status_->setText(errorString(e));}},true);
        auto* mapRow=new QHBoxLayout;layout->addLayout(mapRow);mapRow->addWidget(new QLabel("Actual enabled taxel mask (9 hex bytes)"));
        taxelMask_=new QLineEdit("00 00 00 00 00 00 00 00 00");taxelMask_->setToolTip("Big endian 66-bit mask; bit T-1 corresponds to taxel T. Must match actual ASIC programming. This does not program the ASIC.");mapRow->addWidget(taxelMask_,1);
        extra_=new QCheckBox("Extra enabled");mapRow->addWidget(extra_);
        button(mapRow,"Apply taxel map",[this]{try{auto p=parseHex(taxelMask_->text().toStdString());p.push_back(Byte(extra_->isChecked()));mutate(SnblOp::TaxelMap,p);}catch(const std::exception& e){status_->setText(errorString(e));}},true);
        map_=new QLabel("Unknown");map_->setWordWrap(true);layout->addWidget(map_);
        auto* manualRow=new QHBoxLayout;layout->addLayout(manualRow);manualRow->addWidget(new QLabel("Manual OUT byte (hex)"));
        manual_=new QLineEdit("00");manual_->setMaximumWidth(110);manualRow->addWidget(manual_);
        manualRow->addWidget(new QLabel("bits 0-3 FIRST, 4 T0, 5 T1, 6 EXTRA_EN, 7 LAST_EN"));
        button(manualRow,"Write",[this]{try{mutate(SnblOp::Manual,parseHex(manual_->text().toStdString()));}catch(const std::exception& e){status_->setText(errorString(e));}},true);
        rx_=new QLabel("Unknown");layout->addWidget(rx_);counts_=new QLabel("No events");layout->addWidget(counts_);
        layout->addStretch();
        auto* rawPage=new QWidget;auto* rawLayout=new QVBoxLayout(rawPage);pages->addTab(rawPage,"Raw events");
        rawLayout->addWidget(eventui::label("Recent received Snowball events","heading"));
        table_=new QTableWidget(0,9);table_->setHorizontalHeaderLabels({"Start ticks","End ticks","Duration ticks","Raw address","Polarity","Class","Taxel","Upstream","Map epoch"});
        table_->setEditTriggers(QAbstractItemView::NoEditTriggers);table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);rawLayout->addWidget(table_,1);
        timer_=new QTimer(this);connect(timer_,&QTimer::timeout,this,[this]{refresh();});timer_->start(200);
    }
};
}
