#pragma once
#include "gui_common.hpp"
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
class SnowballRaster : public QWidget {
    std::deque<SnblEvent> data_;
public:
    explicit SnowballRaster(QWidget* p=nullptr):QWidget(p){setMinimumHeight(190);}
    void clear(){data_.clear();update();}
    void add(const std::vector<SnblEvent>& events){
        for(const auto& e:events){if(data_.size()==1500)data_.pop_front();data_.push_back(e);}update();
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);p.fillRect(rect(),palette().base());p.setPen(palette().text().color());
        const QRectF a(45,12,std::max(1,width()-58),std::max(1,height()-45));p.drawRect(a);
        p.drawText(4,20,"66");p.drawText(12,height()-32,"1");
        p.drawText(45,height()-8,"Latest mapped taxel events | relative FPGA time");
        if(data_.empty())return;
        auto lo=data_.front().start,hi=lo;
        for(const auto& e:data_){lo=std::min(lo,e.start);hi=std::max(hi,e.start);}
        for(const auto& e:data_)if(e.classification==1&&e.taxel){
            double x=a.left()+a.width()*double(e.start-lo)/double(std::max<std::uint64_t>(1,hi-lo));
            double y=a.bottom()-a.height()*double(e.taxel-1)/65.;
            p.setPen(e.polarity?QColor(230,110,35):QColor(30,150,210));p.drawLine(QPointF(x,y-2),QPointF(x,y+2));
        }
    }
};
class SnowballPage : public QWidget {
    SpikeUlike& system_;
    QLineEdit *pinMap_{},*taxelMask_{},*manual_{};
    QCheckBox* extra_{};
    QLabel *status_{},*pins_{},*map_{},*rx_{},*counts_{};
    QTableWidget* table_{};
    SnowballRaster* raster_{};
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
    void send(SnblOp op,const Bytes& args={}){
        if(pending_&&op!=SnblOp::Disarm){status_->setText("Wait for response or timeout.");return;}
        try{
            const auto id=QRandomGenerator::global()->generate();
            system_.snowball(op,id,args);txid_=id;pendingOp_=op;pending_=true;elapsed_.start();
            status_->setText("Queued transaction "+sh(id,8)+"; awaiting FPGA response.");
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
        status_->setText(QString("FPGA response: op %1 | tx %2 | status %3 | tick %4").arg(sh(r.op),sh(r.txid,8),sh(r.status),number(r.time)));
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
            generation_=b.generation;loss_=connection.health.lossEvents;invalidate();table_->setRowCount(0);raster_->clear();status_->setText("Session changed; read status again.");
        }
        if(!online){invalidate();status_->setText("No verified UDP connection; hardware state unknown.");}
        else{
            for(const auto& r:b.replies)reply(r);
            if(pending_&&elapsed_.elapsed()>3000){pending_=false;known_=false;status_->setText("Response timeout: hardware state unknown. No automatic retry.");}
        }
        counts_->setText(QString("Received %1 | Host queue evictions %2 | Invalid %3 | display last 500 events").arg(number(b.total),number(b.dropped),number(b.invalid)));
        if(!b.events.empty()){
            raster_->add(b.events);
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
    }
public:
    explicit SnowballPage(SpikeUlike& sys,QWidget* parent=nullptr):QWidget(parent),system_(sys){
        auto* layout=new QVBoxLayout(this);
        auto* title=new QLabel("Snowball AER | Phase 3 | independent of PAER");layout->addWidget(title);
        auto* note=new QLabel("Read status first. No automatic ARM or writes. Disconnecting does not disarm the FPGA. Confirm actual ASIC mask and quiescence. Disarm before reprogramming. Timestamps are 10 ns FPGA ticks; not ASIC generation time.");note->setWordWrap(true);layout->addWidget(note);
        status_=new QLabel("Read pin status to detect Phase 3.");status_->setWordWrap(true);layout->addWidget(status_);
        auto* read=new QHBoxLayout;layout->addLayout(read);
        auto button=[&](QHBoxLayout* l,const QString& name,auto action,bool mutation=false){
            auto* b=new QPushButton(name);l->addWidget(b);connect(b,&QPushButton::clicked,this,action);
            if(mutation){mutations_.push_back(b);b->setEnabled(false);}return b;
        };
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
        raster_=new SnowballRaster;layout->addWidget(raster_);
        table_=new QTableWidget(0,9);table_->setHorizontalHeaderLabels({"Start ticks","End ticks","Duration ticks","Raw address","Polarity","Class","Taxel","Upstream","Map epoch"});
        table_->setEditTriggers(QAbstractItemView::NoEditTriggers);table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);layout->addWidget(table_,1);
        timer_=new QTimer(this);connect(timer_,&QTimer::timeout,this,[this]{refresh();});timer_->start(200);
    }
};
}
