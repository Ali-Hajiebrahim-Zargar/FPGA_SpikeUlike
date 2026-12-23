#include "fpga_client.hpp"
#include "network_state.hpp"
#include "packet_recording.hpp"
#include <QtCore/QByteArray>
#include <QtCore/QCoreApplication>
#include <QtCore/QDateTime>
#include <QtCore/QMetaObject>
#include <QtCore/QThread>
#include <QtCore/QTimer>
#include <QtNetwork/QHostAddress>
#include <QtNetwork/QTcpSocket>
#include <QtNetwork/QUdpSocket>
#include <chrono>

namespace xu5 {
namespace {
QString sh(std::uint64_t n, int width=2){return "0x"+QString("%1").arg(qulonglong(n),width,16,QChar('0')).toUpper();}
QString stamp(){return QDateTime::currentDateTime().toString("HH:mm:ss.zzz");}
QString frameName(int src){
    if(src==0)return "Spikeulike";
    if(src>=1&&src<=4)return QString("DAC%1").arg(src);
    if(src>=5&&src<=8)return QString("ADC%1").arg(src-4);
    if(src==9)return "HPU Core";
    if(src==SNBL)return "Snowball";
    return "Unknown";
}

class NetworkWorker : public QObject {
    NetworkState& s_;
    TelemetryHandler telemetry_;
    QUdpSocket* udp_=nullptr;
    QTcpSocket* tcp_=nullptr;
    QHostAddress remote_;
    quint16 remotePort_=0;
    bool connected_=false;
    std::atomic<bool> linkUp_{false};
    std::string mode_;
    xu5::StreamParser stream_;
    mutable std::mutex statusMutex_;
    QString status_="Disconnected";
    using Clock=std::chrono::steady_clock;
    ConnectionPhase phase_=ConnectionPhase::Disconnected;
    ConnectionHealth health_;
    Clock::time_point probeSent_{},lastReply_{},lastHpu_{};
    QTimer* heartbeatTimer_=nullptr;
    QByteArray probe_;
    bool heartbeatEnabled_=false;
    int heartbeatInterval_=2000,heartbeatTimeout_=500;
    unsigned missLimit_=3;
    bool manualIdPending_=false;
    static double age(Clock::time_point t){
        return t==Clock::time_point{}?-1:std::chrono::duration<double,std::milli>(Clock::now()-t).count();
    }
    void setStatus(QString s){std::lock_guard<std::mutex>g(statusMutex_);status_=std::move(s);}
    void setPhase(ConnectionPhase phase){std::lock_guard<std::mutex>g(statusMutex_);phase_=phase;}
    void releaseProbe(){
        probe_.clear();
        std::lock_guard<std::mutex> lock(s_.sequenceMutex);
        s_.reservedProbe=-1;
    }
    void scheduleNextProbe(){
        const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-probeSent_).count();
        heartbeatTimer_->start(int(std::max<long long>(1,heartbeatInterval_-elapsed)));
    }
    void sendProbe(){
        if(!heartbeatEnabled_||!udp_||!connected_)return;
        Bytes bytes;
        {
            std::lock_guard<std::mutex> lock(s_.sequenceMutex);
            const auto seq=s_.nextSequenceLocked();
            bytes=xu5::hpuRead(seq,0x5c);
            s_.sequence=Byte(seq+1);s_.reservedProbe=seq;
        }
        probe_=QByteArray(reinterpret_cast<const char*>(bytes.data()),int(bytes.size()));
        probeSent_=Clock::now();
        {std::lock_guard<std::mutex>g(statusMutex_);++health_.probes;}
        sendPacket(probe_,true);
        heartbeatTimer_->start(heartbeatTimeout_);
    }
    void heartbeatTick(){
        if(!heartbeatEnabled_||!udp_||!connected_)return;
        if(probe_.isEmpty()){sendProbe();return;}
        releaseProbe();
        bool lost=false;
        {
            std::lock_guard<std::mutex>g(statusMutex_);
            ++health_.missed;++health_.consecutiveMisses;
            if(health_.consecutiveMisses>=missLimit_&&phase_!=ConnectionPhase::Unresponsive){
                phase_=ConnectionPhase::Unresponsive;++health_.lossEvents;lost=true;
            }
        }
        if(lost){s_.lastTmVersion.store(0);s_.invalidateDdr();s_.logs.push({-1,"FPGA heartbeat timeout; acquisition/recording data may have gaps. No hardware commands will be replayed."});}
        scheduleNextProbe();
    }
    bool acceptProbeEcho(const QByteArray& raw){
        if(probe_.isEmpty()||raw!=probe_||age(probeSent_)>heartbeatTimeout_)return false;
        const double rtt=age(probeSent_);
        releaseProbe();
        bool recovered=false;
        {
            std::lock_guard<std::mutex>g(statusMutex_);
            recovered=phase_!=ConnectionPhase::Connected;
            phase_=ConnectionPhase::Connected;
            ++health_.replies;health_.consecutiveMisses=0;health_.rttMs=rtt;lastReply_=Clock::now();
        }
        if(recovered)s_.logs.push({-1,"FPGA UDP command echo verified"});
        scheduleNextProbe();
        return true;
    }
    void networkError(QString s){
        s_.socketErrors.fetch_add(1);
        // An open UDP socket can recover from route/peer errors. Probes continue.
        if(mode_=="UDP"&&udp_&&connected_&&heartbeatEnabled_)return;
        linkUp_.store(false);setStatus("ERROR: "+s);setPhase(ConnectionPhase::Error);
        s_.logs.push({-1,s.toStdString()});
    }
    void dispatch(const xu5::Frame&frame,const QByteArray&raw){
        s_.rx.fetch_add(1,std::memory_order_relaxed);
        const int src=frame.source;
        const bool probeEcho=frame.kind==Kind::CommandEcho&&acceptProbeEcho(raw);
        bool automaticId=false;
        if(frame.kind==Kind::Telemetry&&src==HPU&&frame.payload.size()>=8&&frame.payload[0]==0x82&&frame.payload[1]==0x5c){
            {std::lock_guard<std::mutex>g(statusMutex_);lastHpu_=Clock::now();health_.hpuAxi=frame.payload[2];}
            automaticId=heartbeatEnabled_&&!manualIdPending_;
            manualIdPending_=false;
        }
        if(frame.kind==Kind::Telemetry){
            s_.lastTmVersion.store(frame.version,std::memory_order_relaxed);
            if(const auto reply=decodeDdrReply(frame))s_.ddrMailbox.ingest(*reply);
            if(telemetry_)telemetry_(frame);
        }
        const bool echo=frame.kind==Kind::CommandEcho;
        if(echo&&src==SPIKE)s_.programming.echo(reinterpret_cast<const Byte*>(raw.constData()),std::size_t(raw.size()));
        if(echo&&src>=1&&src<=4&&!frame.payload.empty()&&frame.payload[0]<0x20)s_.dacCommand.echo(reinterpret_cast<const Byte*>(raw.constData()),std::size_t(raw.size()));
        const bool registerResponse=src==9&&!frame.payload.empty()&&
            (frame.payload[0]==0x81||frame.payload[0]==0x82);
        if((probeEcho||automaticId)&&!logTelemetry_.load()&&!logRaw_.load())return;
        if(!echo&&!registerResponse&&!logTelemetry_.load()&&!logRaw_.load())return;
        QString line=QString("[%1] %2 %3 V%4 seq=%5 source=%6 bytes=%7")
            .arg(stamp(),mode_=="UDP"?"UDP":"TCP",frame.kind==Kind::Telemetry?"TM":"TC echo")
            .arg(frame.version).arg(sh(frame.seq)).arg(frameName(src)).arg(qulonglong(raw.size()));
        if(logRaw_.load()||echo)
            line+=" | "+QString::fromStdString(hex(Bytes(raw.constData(),raw.constData()+raw.size())));
        s_.logs.push({src,line.toStdString(),echo?LogKind::Echo:LogKind::Telemetry});
    }
    std::atomic<bool> logTelemetry_{false},logRaw_{false};
    void drainUdp(){
        if(!udp_)return;
        // Keep the event-loop responsive to queued outgoing commands, too.
        int count=0;
        while(udp_->hasPendingDatagrams() && count++<2048){
            qint64 length=udp_->pendingDatagramSize();
            if(length<0 || length>65535){
                QByteArray discard(int(std::clamp<qint64>(length,0,65535)),Qt::Uninitialized);
                udp_->readDatagram(discard.data(),discard.size());s_.parseErrors.fetch_add(1);continue;
            }
            QByteArray data(int(length),Qt::Uninitialized);
            QHostAddress sender;quint16 port=0;
            auto got=udp_->readDatagram(data.data(),data.size(),&sender,&port);
            if(got<0){s_.parseErrors.fetch_add(1);continue;}
            if(sender!=remote_ || port!=remotePort_){s_.filtered.fetch_add(1);continue;}
            data.resize(int(got));
            recordPacket(s_.packetRecorder,false,false,reinterpret_cast<const Byte*>(data.constData()),std::size_t(data.size()));
            Frame f;
            if(!parseDatagram(reinterpret_cast<const Byte*>(data.constData()),std::size_t(data.size()),f)){
                s_.parseErrors.fetch_add(1);continue;
            }
            dispatch(f,data);
        }
        if(udp_ && udp_->hasPendingDatagrams())
            QTimer::singleShot(0,this,[this](){drainUdp();});
    }
    void drainTcp(){
        if(!tcp_)return;
        int chunks=0;
        while(tcp_->bytesAvailable()>0 && chunks++<2048){
            QByteArray bytes=tcp_->read(4096);
            if(bytes.isEmpty())break;
            recordPacket(s_.packetRecorder,false,true,reinterpret_cast<const Byte*>(bytes.constData()),std::size_t(bytes.size()));
            std::uint64_t errorCount=0;
            auto frames=stream_.feed(reinterpret_cast<const Byte*>(bytes.constData()),std::size_t(bytes.size()),errorCount);
            if(errorCount)s_.parseErrors.fetch_add(errorCount);
            for(const auto&f:frames){
                auto raw=rebuildRaw(f);
                dispatch(f,QByteArray(reinterpret_cast<const char*>(raw.data()),int(raw.size())));
            }
        }
        if(tcp_ && tcp_->bytesAvailable()>0)
            QTimer::singleShot(0,this,[this](){drainTcp();});
    }
public:
    explicit NetworkWorker(NetworkState& s,TelemetryHandler handler):s_(s),telemetry_(std::move(handler)){}
    QString status()const{std::lock_guard<std::mutex>g(statusMutex_);return status_;}
    bool isLinkUp()const{return linkUp_.load();}
    ConnectionStatus snapshot(bool requested,Transport transport)const{
        std::lock_guard<std::mutex>g(statusMutex_);
        const bool link=linkUp_.load();
        auto phase=requested?phase_:ConnectionPhase::Disconnected;
        if(requested&&phase==ConnectionPhase::Disconnected)phase=ConnectionPhase::Connecting;
        auto health=health_;
        health.lastReplyAgeMs=age(lastReply_);health.lastHpuAgeMs=age(lastHpu_);
        return {status_.toStdString(),requested,link,requested&&transport==Transport::UDP&&link,phase,health};
    }
    void setVerbose(bool t,bool r){logTelemetry_.store(t);logRaw_.store(r);}
    void close(){
        s_.programming.interrupted("Connection closed before matching echo");
        s_.dacCommand.interrupted("Connection closed before matching DAC echo");
        connected_=false;linkUp_.store(false);stream_.clear();s_.lastTmVersion.store(0);s_.invalidateDdr();
        heartbeatEnabled_=false;manualIdPending_=false;
        if(heartbeatTimer_)heartbeatTimer_->stop();
        releaseProbe();
        {std::lock_guard<std::mutex>g(statusMutex_);health_={};lastReply_={};lastHpu_={};phase_=ConnectionPhase::Disconnected;}
        if(udp_){udp_->close();delete udp_;udp_=nullptr;}
        if(tcp_){tcp_->abort();delete tcp_;tcp_=nullptr;}
        setStatus("Disconnected");
    }
    void openUdp(const QString&ip,const ConnectionSettings& config){
        close();mode_="UDP";remotePort_=config.port;
        const auto port=config.port,local=config.localPort;
        setPhase(ConnectionPhase::Connecting);
        heartbeatEnabled_=config.heartbeat;heartbeatInterval_=config.heartbeatIntervalMs;
        heartbeatTimeout_=config.heartbeatTimeoutMs;missLimit_=config.heartbeatMissLimit;
        if(!remote_.setAddress(ip) || remote_.protocol()!=QAbstractSocket::IPv4Protocol){
            networkError("Invalid board IPv4 address");return;
        }
        udp_=new QUdpSocket(this);
        udp_->setSocketOption(QAbstractSocket::ReceiveBufferSizeSocketOption,8*1024*1024);
        if(!udp_->bind(QHostAddress::AnyIPv4,local)){
            auto msg=udp_->errorString();close();networkError("UDP bind: "+msg);return;
        }
        connect(udp_,&QUdpSocket::readyRead,this,[this](){drainUdp();});
        connect(udp_,&QUdpSocket::errorOccurred,this,[this](QAbstractSocket::SocketError){
            if(udp_) networkError(udp_->errorString());
        });
        connected_=true;linkUp_.store(true);
        setStatus(QString("UDP open PC:%1 -> %2:%3").arg(udp_->localPort()).arg(ip).arg(port));
        s_.logs.push({-1,QString("[%1] %2").arg(stamp(),status()).toStdString()});
        setPhase(heartbeatEnabled_?ConnectionPhase::Handshaking:ConnectionPhase::SocketOpen);
        if(heartbeatEnabled_){
            if(!heartbeatTimer_){
                heartbeatTimer_=new QTimer(this);heartbeatTimer_->setSingleShot(true);
                heartbeatTimer_->setTimerType(Qt::PreciseTimer);
                connect(heartbeatTimer_,&QTimer::timeout,this,[this](){heartbeatTick();});
            }
            sendProbe();
        }
    }
    void openTcp(const QString&ip,quint16 port){
        close();mode_="TCP";remotePort_=port;setPhase(ConnectionPhase::Connecting);
        if(!remote_.setAddress(ip)||remote_.protocol()!=QAbstractSocket::IPv4Protocol){networkError("Invalid board IPv4 address");return;}
        tcp_=new QTcpSocket(this);
        connect(tcp_,&QTcpSocket::connected,this,[this](){connected_=true;linkUp_.store(true);setStatus("TCP connected");setPhase(ConnectionPhase::Connected);s_.logs.push({-1,QString("[%1] TCP connected").arg(stamp()).toStdString()});});
        connect(tcp_,&QTcpSocket::disconnected,this,[this](){connected_=false;linkUp_.store(false);setStatus("TCP disconnected");setPhase(ConnectionPhase::Disconnected);});
        connect(tcp_,&QTcpSocket::readyRead,this,[this](){drainTcp();});
        connect(tcp_,&QTcpSocket::errorOccurred,this,[this](QAbstractSocket::SocketError){
            if(tcp_)networkError(tcp_->errorString());
        });
        setStatus(QString("TCP connecting %1:%2").arg(ip).arg(port));
        tcp_->connectToHost(remote_,port);
    }
    bool sendPacket(QByteArray packet,bool probe=false){
        bool sent=false;
        if(!probe&&packet.size()==6&&Byte(packet.at(2))==HPU&&Byte(packet.at(4))==0x02&&Byte(packet.at(5))==0x5c)
            manualIdPending_=true;
        if(mode_=="UDP"&&udp_&&connected_){
            qint64 n=udp_->writeDatagram(packet,remote_,remotePort_);
            if(n==packet.size()){sent=true;s_.tx.fetch_add(1);if(!probe)s_.commandTx.fetch_add(1);recordPacket(s_.packetRecorder,true,false,reinterpret_cast<const Byte*>(packet.constData()),std::size_t(n));}
            else networkError("UDP send failed");
        }else if(mode_=="TCP"&&tcp_&&connected_){
            const auto n=tcp_->write(packet);
            if(n>=0){sent=n==packet.size();s_.tx.fetch_add(1);s_.commandTx.fetch_add(1);if(n>0)recordPacket(s_.packetRecorder,true,true,reinterpret_cast<const Byte*>(packet.constData()),std::size_t(n));}
            else networkError("TCP send failed");
        }else s_.logs.push({-1,"Not connected: outgoing packet rejected"});
        if(packet.size()>=4&&Byte(packet.at(2))==SPIKE)
            s_.programming.sent(reinterpret_cast<const Byte*>(packet.constData()),std::size_t(packet.size()),sent);
        if(packet.size()>=5&&Byte(packet.at(2))>=1&&Byte(packet.at(2))<=4&&Byte(packet.at(4))<0x20)
            s_.dacCommand.sent(reinterpret_cast<const Byte*>(packet.constData()),std::size_t(packet.size()),sent);
        return sent;
    }
};


void checkDac(int dac){if(dac<1||dac>4)throw std::invalid_argument("DAC number must be 1..4");}
void checkChannel(int channel){if(channel<0||channel>7)throw std::invalid_argument("DAC channel must be 0..7");}
void checkMask(Byte mask){if(!mask)throw std::invalid_argument("Select at least one DAC channel in the mask");}
}

struct FpgaClient::Impl {
    NetworkState state;
    QThread thread;
    NetworkWorker* worker;
    mutable std::mutex mutex;
    bool active=false;
    Transport transport=Transport::UDP;
    DdrPlayback ddr;
    explicit Impl(TelemetryHandler handler):worker(new NetworkWorker(state,std::move(handler))),
        ddr([this]{return ddrSession();},[this](const DdrRequest& req,std::uint64_t epoch){return exchangeDdr(req,epoch);}){
        worker->moveToThread(&thread);
        QObject::connect(&thread,&QThread::finished,worker,&QObject::deleteLater);
        thread.start();
    }
    ~Impl(){
        // Drain queued commands and stop socket callbacks before destroying state.
        closeLocked();thread.quit();thread.wait();
    }
    void closeLocked(){
        active=false;
        QMetaObject::invokeMethod(worker,[w=worker](){w->close();},Qt::BlockingQueuedConnection);
    }
    Bytes queueLocked(Bytes packet,bool udpOnly=false,std::uint64_t ddrEpoch=0){
        if(!active||!worker->isLinkUp())throw std::runtime_error("Ethernet connection is not open yet");
        if(udpOnly&&transport!=Transport::UDP)throw std::runtime_error("HPU control requires an open UDP connection");
        QByteArray data(reinterpret_cast<const char*>(packet.data()),int(packet.size()));
        const int source=packet.at(2);
        if(source==SPIKE)state.programming.queued(packet);
        if(source>=1&&source<=4&&packet.at(4)<0x20)state.dacCommand.queued(packet);
        const int adc=source>=5&&source<=8?source-5:-1;
        const auto queuedAt=std::chrono::steady_clock::now();
        if(adc>=0){
            std::lock_guard<std::mutex> guard(state.adcTxMutex);
            ++state.adcTx[adc].queued;
        }
        if(!QMetaObject::invokeMethod(worker,[w=worker,data,adc,queuedAt,s=&state,ddrEpoch](){
            if(ddrEpoch&&s->ddrEpoch.load()!=ddrEpoch)return;
            const bool sent=w->sendPacket(data);
            if(adc>=0){
                const auto delay=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-queuedAt).count();
                std::lock_guard<std::mutex> guard(s->adcTxMutex);
                auto& stats=s->adcTx[adc];
                if(sent)++stats.sent;else ++stats.failed;
                stats.lastDelayMs=delay;
            }
        },Qt::QueuedConnection)){
            if(adc>=0){
                std::lock_guard<std::mutex> guard(state.adcTxMutex);
                ++state.adcTx[adc].failed;
            }
            if(source==SPIKE)state.programming.interrupted("Cannot queue FPGA command");
            if(source>=1&&source<=4&&packet.at(4)<0x20)state.dacCommand.interrupted("Cannot queue DAC command");
            throw std::runtime_error("Cannot queue FPGA command");
        }
        state.logs.push({source,QString("[%1] TX queued V%2 seq=%3 source=%4 bytes=%5 | %6")
            .arg(stamp()).arg(packet[0]).arg(sh(packet[1])).arg(frameName(source)).arg(qulonglong(packet.size()))
            .arg(QString::fromStdString(hex(packet))).toStdString(),LogKind::Tx});
        state.sequence=Byte(packet.at(1)+1);
        return packet;
    }
    bool supportsAdcConfigurationLocked()const{
        const auto c=worker->snapshot(active,transport);
        return c.udp&&c.phase==ConnectionPhase::Connected&&state.lastTmVersion.load()==V4;
    }
    std::uint64_t ddrSession()const{
        std::lock_guard<std::mutex> lock(mutex);
        return supportsAdcConfigurationLocked()?state.ddrEpoch.load():0;
    }
    std::optional<DdrReply> exchangeDdr(const DdrRequest& req,std::uint64_t epoch){
        {
            std::lock_guard<std::mutex> lock(mutex);
            if(!supportsAdcConfigurationLocked()||state.ddrEpoch.load()!=epoch)
                throw std::runtime_error("DDR connection changed");
            std::lock_guard<std::mutex> sequenceLock(state.sequenceMutex);
            state.ddrMailbox.arm(req);
            try{queueLocked(buildCommand(req.dac,state.nextSequenceLocked(),req.payload),true,epoch);}
            catch(...){state.ddrMailbox.cancel();throw;}
        }
        // The socket lives on its own thread; never block its event loop or hold mutex here.
        return state.ddrMailbox.wait(std::chrono::milliseconds(2000));
    }
    template<class Build> Bytes send(Build build,bool udpOnly=false,bool requireAdcConfiguration=false){
        std::lock_guard<std::mutex> lock(mutex);
        if(requireAdcConfiguration&&!supportsAdcConfigurationLocked())
            throw std::runtime_error("Configurable ADC acquisition requires V4 telemetry on a verified UDP connection");
        std::lock_guard<std::mutex> sequenceLock(state.sequenceMutex);
        return queueLocked(build(state.nextSequenceLocked()),udpOnly);
    }
};
FpgaClient::FpgaClient(TelemetryHandler handler){
    if(!QCoreApplication::instance())throw std::logic_error("FpgaClient requires QCoreApplication");
    impl_=std::make_unique<Impl>(std::move(handler));
}
FpgaClient::~FpgaClient()=default;
void FpgaClient::connect(const ConnectionSettings& config){
    if(config.heartbeat&&(config.heartbeatIntervalMs<20||config.heartbeatTimeoutMs<10||
        config.heartbeatTimeoutMs>=config.heartbeatIntervalMs||config.heartbeatMissLimit<1))
        throw std::invalid_argument("Invalid heartbeat interval, timeout or miss limit");
    auto& p=*impl_;std::lock_guard<std::mutex> lock(p.mutex);
    if(p.active)p.closeLocked();
    p.transport=config.transport;p.active=true;
    const auto ip=QString::fromStdString(config.ip);
    if(!QMetaObject::invokeMethod(p.worker,[w=p.worker,ip,config](){
        if(config.transport==Transport::UDP)w->openUdp(ip,config);
        else w->openTcp(ip,config.port);
    },Qt::QueuedConnection)){p.active=false;throw std::runtime_error("Cannot queue FPGA connection");}
}
void FpgaClient::disconnect(){auto& p=*impl_;std::lock_guard<std::mutex> lock(p.mutex);p.closeLocked();}
ConnectionStatus FpgaClient::status()const{
    const auto& p=*impl_;std::lock_guard<std::mutex> lock(p.mutex);
    return p.worker->snapshot(p.active,p.transport);
}
NetworkStats FpgaClient::statistics()const{
    const auto& p=*impl_;std::lock_guard<std::mutex> lock(p.mutex);const auto& s=p.state;
    std::lock_guard<std::mutex> sequenceLock(s.sequenceMutex);
    return {s.tx.load(),s.rx.load(),s.parseErrors.load(),s.filtered.load(),s.socketErrors.load(),s.logs.dropped(),s.lastTmVersion.load(),s.nextSequenceLocked(),s.commandTx.load()};
}
AdcTxSnapshot FpgaClient::adcTxStatistics()const{
    const auto& s=impl_->state;
    std::lock_guard<std::mutex> guard(s.adcTxMutex);
    return s.adcTx;
}
void FpgaClient::setVerbose(bool telemetry,bool raw){
    auto& p=*impl_;std::lock_guard<std::mutex> lock(p.mutex);
    QMetaObject::invokeMethod(p.worker,[w=p.worker,telemetry,raw](){w->setVerbose(telemetry,raw);},Qt::QueuedConnection);
}
std::vector<LogRecord> FpgaClient::drainLogs(std::size_t count){return impl_->state.logs.drain(count);}
void FpgaClient::startPacketRecording(const std::filesystem::path& path){
    impl_->state.packetRecorder.start(path,{'X','U','5','R','A','W','1',0});
}
void FpgaClient::stopPacketRecording(){impl_->state.packetRecorder.stop();}
RecordingStatus FpgaClient::packetRecordingStatus()const{return impl_->state.packetRecorder.status();}
ProgrammingStatus FpgaClient::programmingStatus()const{return impl_->state.programming.status();}
ProgrammingStatus FpgaClient::dacCommandStatus(const Bytes& packet)const{return impl_->state.dacCommand.statusFor(packet);}
Bytes FpgaClient::program(const Bytes& payload){
    return impl_->send([&](Byte seq){return buildCommand(SPIKE,seq,payload);});
}
Bytes FpgaClient::dacLoad(int dac,int channel,Byte flags,std::uint32_t period,const std::vector<std::uint16_t>& samples){
    checkDac(dac);checkChannel(channel);
    return impl_->ddr.legacy(ddrMask(dac,ddrChannelMask(channel)),[&]{return impl_->send([&](Byte seq){return xu5::dacLoad(seq,Byte(dac),Byte(channel),flags,period,samples);});});
}
Bytes FpgaClient::previewDacLoad(int dac,int channel,Byte flags,std::uint32_t period,const std::vector<std::uint16_t>& samples)const{
    checkDac(dac);checkChannel(channel);std::lock_guard<std::mutex> lock(impl_->mutex);
    std::lock_guard<std::mutex> sequenceLock(impl_->state.sequenceMutex);
    return xu5::dacLoad(impl_->state.nextSequenceLocked(),Byte(dac),Byte(channel),flags,period,samples);
}
Bytes FpgaClient::dacStart(int dac,Byte mask){
    checkDac(dac);checkMask(mask);return impl_->ddr.legacy(ddrMask(dac,mask),[&]{return impl_->send([&](Byte seq){return buildCommand(Byte(dac),seq,{0x10,mask});});});
}
Bytes FpgaClient::dacStop(int dac,Byte mask){
    checkDac(dac);checkMask(mask);return impl_->ddr.legacy(ddrMask(dac,mask),[&]{return impl_->send([&](Byte seq){return buildCommand(Byte(dac),seq,{0x11,mask});});});
}
Bytes FpgaClient::dacStopChannel(int dac,int channel){
    checkDac(dac);checkChannel(channel);return impl_->ddr.legacy(ddrMask(dac,ddrChannelMask(channel)),[&]{return impl_->send([&](Byte seq){return buildCommand(Byte(dac),seq,{Byte(8+channel)});});});
}
bool FpgaClient::supportsDdrPlayback()const{return impl_->ddrSession()!=0;}
std::uint32_t FpgaClient::ddrReservedMask()const{return impl_->ddr.reserved();}
std::uint32_t FpgaClient::ddrStartableMask()const{return impl_->ddr.startable();}
DdrReply FpgaClient::ddrUpload(int dac,int channel,std::uint32_t period,const std::vector<std::uint16_t>& samples,
                             bool loop,DdrPlayback::Cancel cancel,DdrPlayback::Progress report){
    return impl_->ddr.upload(dac,channel,period,samples,loop,std::move(cancel),std::move(report));
}
DdrReply FpgaClient::ddrStart(int dac,Byte mask){return impl_->ddr.start(dac,mask);}
DdrReply FpgaClient::ddrQuery(int dac,int channel){return impl_->ddr.query(dac,channel);}
DdrReply FpgaClient::ddrStop(int dac,Byte mask){return impl_->ddr.stop(dac,mask);}
Bytes FpgaClient::adcEnable(int adc,Byte pairMask){
    if(adc<1||adc>4||pairMask>0x3f)throw std::invalid_argument("Invalid ADC number or pair mask");
    return impl_->send([&](Byte seq){return adcCommand(Byte(adc+4),seq,pairMask);});
}
bool FpgaClient::supportsAdcConfiguration()const{
    const auto& p=*impl_;std::lock_guard<std::mutex> lock(p.mutex);
    return p.supportsAdcConfigurationLocked();
}
Bytes FpgaClient::adcEnable(int adc,Byte pairMask,std::uint32_t period){
    if(adc<1||adc>4)throw std::invalid_argument("Invalid ADC number");
    return impl_->send([&](Byte seq){return adcCommand(Byte(adc+4),seq,pairMask,period);},true,true);
}
Bytes FpgaClient::adcReadStatus(int adc,AdcStatusField field){
    return impl_->send([&](Byte seq){return adcStatusCommand(seq,adc,field);},true,true);
}
Bytes FpgaClient::snowball(SnblOp op,std::uint32_t txid,const Bytes& args){
    return impl_->send([&](Byte seq){return snblCommand(seq,op,txid,args);},true);
}
Bytes FpgaClient::hpuRead(Byte address){
    return impl_->send([&](Byte seq){return xu5::hpuRead(seq,address);},true);
}
Bytes FpgaClient::hpuWrite(Byte address,std::uint32_t value,Byte strobe){
    if(strobe>15)throw std::invalid_argument("Invalid HPU write strobe");
    return impl_->send([&](Byte seq){return xu5::hpuWrite(seq,address,value,strobe);},true);
}
} // namespace xu5
