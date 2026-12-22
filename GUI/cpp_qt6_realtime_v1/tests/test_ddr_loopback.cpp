#include "dac_controller.hpp"
#include <QtCore/QTemporaryDir>
#include <QtCore/QFile>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonArray>
#include <QtCore/QCoreApplication>
#include <QtCore/QThread>
#include <QtNetwork/QUdpSocket>
#include <future>
#include <thread>
#include <iostream>

using namespace xu5;
namespace {
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
struct Mock {
    QUdpSocket socket;
    bool v4=false;
    Byte seq=0;
    std::uint64_t clock=1;
    QHostAddress endpoint;quint16 endpointPort=0;
    std::uint32_t total=0,received=0;
    std::vector<Bytes> commands;
    Mock(){check(socket.bind(QHostAddress(QHostAddress::LocalHost),quint16(0)),"mock bind");}
    void pump(){
        while(socket.hasPendingDatagrams()){
            QHostAddress client;quint16 port=0;
            QByteArray data(int(socket.pendingDatagramSize()),Qt::Uninitialized);
            check(socket.readDatagram(data.data(),data.size(),&client,&port)==data.size(),"mock read");
            endpoint=client;endpointPort=port;
            Bytes p(data.constData(),data.constData()+data.size());
            const auto send=[&](const Bytes& bytes){
                check(socket.writeDatagram(reinterpret_cast<const char*>(bytes.data()),qint64(bytes.size()),client,port)==qint64(bytes.size()),"mock send");
            };
            const auto tm=[&](Byte source,Bytes payload,std::uint64_t time){
                Frame f;f.version=V4;f.seq=seq++;f.source=source;f.timestamp=time;
                f.lenM1=Byte(payload.size()-1);f.payload=std::move(payload);send(rebuildRaw(f));
            };
            if(p[2]==HPU){
                send(p);
                if(v4)tm(HPU,{0x82,0x5c,0,0,0,0,0,1},clock++);
                continue;
            }
            commands.push_back(p);
            if(p[4]<0x20){send(p);continue;}
            const Byte op=p[4],arg=p[5],token=p[6];
            if(op==0x30){total=be32(p.data()+12);received=0;}
            if(op==0x31)received=be32(p.data()+7)+std::uint32_t((p.size()-11)/2);
            if(op==0x23){total=received=0;}
            const auto ack=[&](Byte opcode,Byte flags,std::uint64_t time,Byte t){
                Bytes payload{opcode,t,0,arg,flags,0,0,0};
                put32(payload,total);put32(payload,received);put32(payload,total-received);tm(p[2],std::move(payload),time);
            };
            // Extended commands do not echo on real hardware. A wrong-token
            // reply and even the internal descriptor reply must not finish COMMIT.
            if(op==0x32)ack(0xa0,5,0x100000001ull,token);
            ack(Byte(op|0x80),op==0x22?0x85:0,op<0x30?0x100000002ull:0,Byte(token+1));
            ack(Byte(op|0x80),op==0x22?0x85:0,op<0x30?0x100000003ull:0,token);
        }
    }
    std::uint64_t sample(){
        Frame f;f.version=V4;f.seq=seq++;f.source=5;f.timestamp=clock++;f.payload={1,0,42};f.lenM1=2;
        const auto raw=rebuildRaw(f);
        check(endpointPort&&socket.writeDatagram(reinterpret_cast<const char*>(raw.data()),qint64(raw.size()),endpoint,endpointPort)==qint64(raw.size()),"mock sample");
        return f.timestamp;
    }
    template<class P> bool wait(P predicate){
        const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(5);
        do{QCoreApplication::processEvents();pump();if(predicate())return true;QThread::msleep(1);}
        while(std::chrono::steady_clock::now()<end);
        return predicate();
    }
    template<class F> auto transaction(F execute){
        // Keep the mock socket's event loop responsive while the API waits.
        auto future=std::async(std::launch::async,std::move(execute));
        check(wait([&]{return future.wait_for(std::chrono::milliseconds(0))==std::future_status::ready;}),"DDR transaction timed out");
        return future.get();
    }
};
}
int main(int argc,char** argv){
    QCoreApplication app(argc,argv);
    try{
        Mock mock;FpgaClient fpga;
        ConnectionSettings cfg{"127.0.0.1",mock.socket.localPort(),0,Transport::UDP};
        cfg.heartbeatIntervalMs=200;cfg.heartbeatTimeoutMs=80;
        fpga.connect(cfg);
        check(mock.wait([&]{return fpga.status().phase==ConnectionPhase::Connected;}),"UDP connect");
        check(!fpga.supportsDdrPlayback(),"legacy upload capability");
        bool reject=false;
        try{fpga.ddrUpload(1,0,10000,{1});}catch(const std::exception&){reject=true;}
        check(reject&&mock.commands.empty(),"DDR command sent to legacy peer");
        mock.v4=true;
        check(mock.wait([&]{return fpga.supportsDdrPlayback();}),"V4 capability");
        const auto committed=mock.transaction([&]{return fpga.ddrUpload(2,7,10000,std::vector<std::uint16_t>(257,12345),true);});
        check(committed.ps&&committed.applied==257&&mock.commands.size()==5,"commit or chunk count");
        mock.transaction([&]{return fpga.ddrStart(2,128);});
        const auto status=mock.transaction([&]{return fpga.ddrQuery(2,7);});
        check(status.ddr()&&status.timestamp==0x100000003ull,"query status");
        reject=false;
        try{fpga.dacStop(2,128);}catch(const std::exception&){reject=true;}
        check(reject,"legacy stop accepted for reserved DDR");
        mock.transaction([&]{return fpga.ddrStop(2,128);});
        check(!fpga.ddrReservedMask(),"DDR reservation not cleared");
        const auto legacy=fpga.dacLoad(2,7,2,10000,{1,2});
        check(mock.wait([&]{return fpga.dacCommandStatus(legacy).phase==ProgrammingPhase::EchoReceived;}),"BRAM echo after DDR");
        fpga.disconnect();
        // Exercise the real SpikeUlike recording sidecar with a descriptor
        // uploaded before recording and playback controls inside the session.
        Mock recorderPeer;recorderPeer.v4=true;recorderPeer.clock=0x100000001ull;
        SpikeUlike system;cfg.port=recorderPeer.socket.localPort();
        system.connect(cfg);
        check(recorderPeer.wait([&]{return system.supportsDdrPlayback();}),"recording peer V4");
        DacController controller(system);
        const auto done=[&]{return recorderPeer.wait([&]{controller.tick(false);return !controller.ddrBusy();});};
        controller.uploadDdrAsync(2,7,10000,true,[](auto cancel){
            while(!cancel())std::this_thread::sleep_for(std::chrono::milliseconds(1));
            throw std::runtime_error("Canceled source");
            return std::vector<std::uint16_t>{};
        });
        check(controller.ddrBusy(),"async upload not pending");controller.cancelDdrJob();
        check(done()&&!system.ddrReservedMask(),"cancel before BEGIN");
        controller.uploadDdrAsync(2,7,true,[](auto){return PreparedDdrSamples{12345,{11,22,33}};});
        check(done()&&controller.state().ddrUploads[15].has_value()&&system.ddrStartableMask()==(1u<<15),"async upload/arm");
        check(controller.state().ddrUploads[15]->period==12345,"prepared period propagated");
        QTemporaryDir directory;check(directory.isValid(),"temporary recording");
        auto path=std::filesystem::u8path(directory.filePath("sync.xu5sig").toUtf8().constData());
        RecordingSelection selection;selection.addAdcChannel(1,1);
        system.startUnifiedRecording(path,selection);
        controller.startDdrAsync(1u<<15);check(done()&&!system.ddrStartableMask(),"async START");
        const auto sample=recorderPeer.sample();
        check(recorderPeer.wait([&]{return system.unifiedRecordingStatus().adcSamplesAccepted==1;}),"sample acceptance");
        controller.queryDdrAsync(2,7);check(done()&&controller.state().ddrStatus[15].has_value(),"async QUERY");
        controller.stopDdrAsync(1u<<15);check(done()&&!system.ddrReservedMask(),"async STOP");
        system.stopUnifiedRecording();
        QFile manifest(directory.filePath("sync.xu5sig.json"));check(manifest.open(QIODevice::ReadOnly),"recording metadata");
        const auto root=QJsonDocument::fromJson(manifest.readAll()).object();
        const auto sync=root.value("synchronization").toObject();
        check(root.value("schema_version").toInt()==2&&root.value("status").toString()=="completed","sidecar compatibility");
        check(sync.value("v4_replay_origin_ticks").toString()==QString::number(qulonglong(sample)),"recording replay origin");
        const auto epoch=sync.value("fpga_clock_epoch_id_at_start").toString();
        check(!epoch.isEmpty()&&sync.value("fpga_clock_epoch_id_at_end").toString()==epoch,"recording clock epoch");
        const auto before=sync.value("hardware_at_start").toObject().value("ddr_dac").toArray();
        check(before.size()==1&&before.at(0).toObject().value("last_confirmed_upload").toObject().value("sample_count").toInt()==3,"preloaded waveform metadata");
        const auto journal=sync.value("control_observations").toArray();
        check(journal.size()==3&&journal.at(0).toObject().value("operation").toString()=="start","DDR control observations");
        check(journal.at(1).toObject().value("last_ldac_fpga_ticks").toString()==QString::number(qulonglong(0x100000003ULL)),"exact LDAC tick");
        check(!journal.at(0).toObject().contains("last_ldac_fpga_ticks")&&!journal.at(2).toObject().contains("last_ldac_fpga_ticks"),"control ACK presented as LDAC edge");
        check(sync.value("hardware_at_end").toObject().value("ddr_dac").toArray().isEmpty(),"STOP descriptor metadata");
        system.disconnect();
        std::cout<<"DDR waveform UDP loopback passed\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
