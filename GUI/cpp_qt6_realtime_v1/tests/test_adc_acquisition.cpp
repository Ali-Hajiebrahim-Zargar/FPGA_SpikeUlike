#include "application_session.hpp"
#include <QtCore/QCoreApplication>
#include <QtCore/QTemporaryDir>
#include <QtCore/QThread>
#include <QtCore/QFile>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonArray>
#include <QtNetwork/QUdpSocket>
#include <chrono>
#include <iostream>

using namespace xu5;
namespace {
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
struct Mock {
    QUdpSocket socket;
    bool heartbeat=true,phase2=false;
    Byte tmSeq=0;
    std::uint64_t tmTime=1;
    std::array<Byte,4> masks{};
    std::uint32_t dropped=9;
    std::array<std::uint32_t,4> periods{{1000,1000,1000,1000}};
    std::vector<Bytes> adcCommands;
    Mock(){check(socket.bind(QHostAddress(QHostAddress::LocalHost),quint16(0)),"mock bind");}
    void pump(){
        while(socket.hasPendingDatagrams()){
            QHostAddress client;quint16 port=0;
            QByteArray data(int(socket.pendingDatagramSize()),Qt::Uninitialized);
            check(socket.readDatagram(data.data(),data.size(),&client,&port)==data.size(),"mock read");
            Bytes packet(data.constData(),data.constData()+data.size());
            check(packet.size()>=4,"short packet");
            auto reply=[&](Bytes payload){
                Frame f;f.version=V4;f.seq=tmSeq++;f.source=HPU;f.timestamp=tmTime++;
                f.lenM1=Byte(payload.size()-1);f.payload=std::move(payload);
                const auto raw=rebuildRaw(f);
                check(socket.writeDatagram(reinterpret_cast<const char*>(raw.data()),qint64(raw.size()),client,port)==qint64(raw.size()),"V4 response");
            };
            if(packet[2]==HPU){
                if(heartbeat&&packet.size()==6&&packet[4]==2&&packet[5]==0x5c){
                    check(socket.writeDatagram(data,client,port)==data.size(),"heartbeat echo");
                    if(phase2)reply({0x82,0x5c,0,0,0,0,0,1});
                }else if(phase2&&packet.size()==6&&packet[4]==3&&packet[5]<12){
                    const Byte selector=packet[5];const auto adc=selector/3;
                    const std::uint32_t value=selector%3==0?(std::uint32_t(masks[adc])<<24)|0x20011u:
                        selector%3==1?periods[adc]:dropped;
                    Bytes payload{0x83,selector,0,0};put32(payload,value);reply(std::move(payload));
                }
            }else{
                check(packet[2]>=5&&packet[2]<=8,"unexpected packet source");
                adcCommands.push_back(packet);
                if(phase2){
                    const auto adc=packet[2]-5;
                    masks[adc]=packet.at(4);
                    if(packet.size()==9)periods[adc]=be32(packet.data()+5);
                }
            }
        }
    }
    template<class Predicate> bool wait(Predicate predicate){
        const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(3);
        do{QCoreApplication::processEvents();pump();if(predicate())return true;QThread::msleep(1);}
        while(std::chrono::steady_clock::now()<end);
        return predicate();
    }
    void quiet(){
        const auto end=std::chrono::steady_clock::now()+std::chrono::milliseconds(60);
        while(std::chrono::steady_clock::now()<end){QCoreApplication::processEvents();pump();QThread::msleep(1);}
        check(adcCommands.empty(),"unexpected redundant ADC command");
    }
    void expect(int adc,Byte mask,std::uint32_t period=0){
        check(wait([&](){return !adcCommands.empty();}),"missing ADC command");
        const auto packet=adcCommands.front();adcCommands.erase(adcCommands.begin());
        check(packet==(period?adcCommand(Byte(adc+4),packet.at(1),mask,period):adcCommand(Byte(adc+4),packet.at(1),mask)),"incorrect ADC mask/period");
    }
};
}
int main(int argc,char** argv){
    QCoreApplication app(argc,argv);
    try{
        Mock mock;SpikeUlike system;AdcAcquisitionManager acquisition(system);
        bool rejected=false;
        try{acquisition.setRequestedChannels(3,2);}catch(const std::exception&){rejected=true;}
        check(rejected,"disconnected acquisition accepted");
        check(AdcAcquisitionManager::channelsForPairs(0x21)==0x861,"pair-to-channel mask");

        ConnectionSettings settings{"127.0.0.1",mock.socket.localPort(),0,Transport::UDP};
        settings.heartbeatIntervalMs=200;settings.heartbeatTimeoutMs=80;settings.heartbeatMissLimit=1;
        system.connect(settings);
        check(mock.wait([&](){return system.status().phase==ConnectionPhase::Connected;}),"verified UDP");
        acquisition.syncSession();mock.quiet();
        check(!system.supportsAdcConfiguration(),"legacy capability falsely detected");
        rejected=false;
        try{acquisition.setChannelRate(3,10000);}catch(const std::exception&){rejected=true;}
        check(rejected,"legacy peer accepted extended ADC command");mock.quiet();

        // CH2 and CH8 share one physical pair; logical changes need no packet.
        const auto txBefore=system.adcTxStatistics();
        acquisition.setRequestedChannels(3,0x002);mock.expect(3,0x02);
        check(mock.wait([&](){return system.adcTxStatistics()[2].sent==txBefore[2].sent+1;}),"ADC socket write observation");
        const auto txAfter=system.adcTxStatistics();
        check(txAfter[2].queued==txBefore[2].queued+1&&txAfter[2].failed==txBefore[2].failed&&
              txAfter[2].pending()==0&&txAfter[2].lastDelayMs>=0,"ADC TX counters");
        check(txAfter[0].queued==txBefore[0].queued,"heartbeat counted as ADC TX");
        acquisition.setRequestedChannels(3,0x082);mock.quiet();
        check(system.adcTxStatistics()[2].queued==txAfter[2].queued,"logical-only change queued ADC command");
        acquisition.setRequestedChannels(3,0x080);mock.quiet();
        check(acquisition.state(3).requestedChannels==0x080&&acquisition.state(3).commandKnown,"logical request state");

        QTemporaryDir tmp;check(tmp.isValid(),"temporary directory");
        auto path=[&](const char* name){return std::filesystem::u8path(tmp.filePath(name).toUtf8().constData());};
        system.startAdcRecording(3,0x080,path("group.xu5sig"));
        system.startAdcChannelRecording(3,10,path("channel.xu5sig"));
        acquisition.reconcile(3);mock.expect(3,0x0a);
        acquisition.setRequestedChannels(3,0);mock.quiet();
        check(acquisition.state(3).commandedPairs==0x0a,"recording dependency lost");

        RecordingSelection selection;selection.addAdcChannel(3,12);selection.addAdcChannel(1,1);
        acquisition.startUnifiedRecording(path("unified.xu5sig"),selection);
        mock.expect(1,0x01);mock.expect(3,0x2a);
        check(acquisition.state(3).requestedChannels==0,"recording became a manual request");
        acquisition.setRequestedChannels(3,1);mock.expect(3,0x2b);
        system.stopAdcRecording(3);acquisition.reconcile(3);mock.expect(3,0x29);
        system.stopAdcChannelRecording(3,10);acquisition.reconcile(3);mock.expect(3,0x21);
        acquisition.releaseUnifiedIfFinished();mock.quiet();
        system.requestStopUnifiedRecording();
        acquisition.releaseUnifiedIfFinished();mock.expect(1,0);mock.expect(3,1);
        check(acquisition.state(3).requestedChannels==1&&acquisition.state(3).commandedPairs==1,"manual request lost");
        check(mock.wait([&](){return system.unifiedRecordingStatus().phase==UnifiedRecordingPhase::Completed;}),"recording finalization");
        acquisition.releaseUnifiedIfFinished();mock.quiet();

        // Explicit STOP always sends all four zero masks, even known zero masks.
        const auto stopBefore=system.adcTxStatistics();
        check(acquisition.stopAll().empty(),"stop all failure");
        for(int adc=1;adc<=4;++adc){mock.expect(adc,0);check(acquisition.state(adc).commandKnown&&acquisition.state(adc).requestedChannels==0,"stop state");}
        check(mock.wait([&](){
            const auto tx=system.adcTxStatistics();
            for(std::size_t i=0;i<4;++i)if(tx[i].sent!=stopBefore[i].sent+1||tx[i].pending()!=0)return false;
            return true;
        }),"four independent ADC stop socket writes");
        mock.quiet();
        acquisition.invalidateCommand(3);
        acquisition.reconcile(3);mock.quiet();
        check(!acquisition.state(3).commandKnown,"unknown mask was replayed");

        // On heartbeat loss, invalidate local state and do not replay old masks.
        acquisition.setRequestedChannels(3,2);mock.expect(3,2);
        acquisition.startUnifiedRecording(path("loss.xu5sig"),selection);
        mock.expect(1,1);mock.expect(3,0x22);
        mock.heartbeat=false;
        check(mock.wait([&](){return system.status().phase==ConnectionPhase::Unresponsive;}),"heartbeat loss");
        acquisition.releaseUnifiedIfFinished();
        check(!acquisition.state(3).commandKnown&&acquisition.state(3).requestedChannels==0,"loss did not invalidate state");
        check(!acquisition.warning().empty(),"missing loss warning");mock.quiet();
        mock.heartbeat=true;
        check(mock.wait([&](){return system.status().phase==ConnectionPhase::Connected;}),"heartbeat recovery");
        acquisition.releaseUnifiedIfFinished();acquisition.reconcile(3);mock.quiet();
        check(!acquisition.state(3).commandKnown,"recovered state falsely known");
        acquisition.setRequestedChannels(3,1);mock.expect(3,1);mock.quiet();
        acquisition.stop(3);mock.expect(3,0);
        system.disconnect();acquisition.resetSession();
        check(!acquisition.state(3).commandKnown,"session reset");
        // Exercise the same session used by both frontends without any widgets.
        // No explicit release/reconcile or DAC tick is needed in this loop.
        {
            ApplicationSession session(system);
            session.connect(settings);
            check(mock.wait([&](){return system.status().phase==ConnectionPhase::Connected;}),"session verified UDP");
            auto& shared=session.acquisition();
            shared.setRequestedChannels(3,0x080);mock.expect(3,0x02);
            system.startAdcChannelRecording(3,8,path("session_manual.xu5sig"));
            rejected=false;
            try{session.validateExperimentStart();}catch(const std::exception&){rejected=true;}
            check(rejected,"experiment accepted during independent recording");
            system.stopAdcChannelRecording(3,8);
            session.startUnifiedRecording(path("session_unified.xu5sig"),selection);
            mock.expect(1,0x01);mock.expect(3,0x22);
            rejected=false;
            try{session.validateExperimentStart();}catch(const std::exception&){rejected=true;}
            check(rejected,"experiment accepted during unified recording");
            session.stopUnifiedRecording();
            mock.expect(1,0);mock.expect(3,0x02);
            check(shared.state(3).requestedChannels==0x080&&shared.state(3).commandedPairs==0x02,
                  "session timer lost manual acquisition");
            check(mock.wait([&](){return system.unifiedRecordingStatus().phase==UnifiedRecordingPhase::Completed;}),
                  "session recording finalization");
            mock.quiet();
            shared.stop(3);mock.expect(3,0);
            session.disconnect();
            check(!shared.state(3).commandKnown,"shared session reset");
        }
        // Phase 2 configuration uses the same acquisition manager and dependencies.
        mock.phase2=true;system.connect(settings);
        check(mock.wait([&](){return system.supportsAdcConfiguration();}),"V4 capability");
        acquisition.syncSession();
        acquisition.setChannelRate(3,10000);mock.quiet(); // idle target only
        acquisition.setRequestedChannels(3,0x002);mock.expect(3,2,10000);
        acquisition.setRequestedChannels(3,0x082);mock.quiet(); // same pair
        acquisition.setRequestedChannels(3,0x084);mock.expect(3,6,5000);
        check(acquisition.state(3).targetChannelRateHz==10000&&acquisition.state(3).commandedPeriodTicks==5000,"rate state");
        acquisition.setChannelRate(1,25000);mock.quiet();
        acquisition.setRequestedChannels(1,1);mock.expect(1,1,4000);
        const auto beforeRate=acquisition.state(3);
        rejected=false;try{acquisition.setChannelRate(3,600000);}catch(const std::exception&){rejected=true;}
        check(rejected&&acquisition.state(3)==beforeRate,"impossible rate changed acquisition");mock.quiet();
        RecordingSelection rateSelection;rateSelection.addAdcChannel(3,12);
        acquisition.startUnifiedRecording(path("rate_recording.xu5sig"),rateSelection);
        mock.expect(3,0x26,3333);
        system.readAdcStatus(3);
        check(mock.wait([&](){return system.adcHardwareStatus(3).complete()&&system.adcHardwareStatus(3).period()==3333u;}),"recording status snapshot");
        mock.dropped=11;system.readAdcStatus(3);
        check(mock.wait([&](){return system.adcHardwareStatus(3).droppedConversions()==11u;}),"recording drop snapshot");
        system.requestStopUnifiedRecording();acquisition.releaseUnifiedIfFinished();
        mock.expect(3,6,5000);
        check(mock.wait([&](){return system.unifiedRecordingStatus().phase==UnifiedRecordingPhase::Completed;}),"V4 recording finalization");
        QFile manifest(QString::fromStdString(path("rate_recording.xu5sig.json").u8string()));
        check(manifest.open(QIODevice::ReadOnly),"rate recording metadata");
        const auto sync=QJsonDocument::fromJson(manifest.readAll()).object().value("synchronization").toObject();
        const auto atStart=sync.value("hardware_at_start").toObject().value("adc").toArray().at(0).toObject().value("configuration").toObject();
        const auto atEnd=sync.value("hardware_at_end").toObject().value("adc").toArray().at(0).toObject().value("configuration").toObject();
        check(atStart.value("queued_conversion_period_ticks").toInt()==5000&&atEnd.value("queued_conversion_period_ticks").toInt()==3333,"recording configuration boundaries");
        check(atEnd.value("target_channel_rate_hz").toDouble()==10000&&atEnd.value("queued_pair_mask").toInt()==0x26,"recording configured rate");
        const auto window=sync.value("adc_readback_windows").toArray().at(0).toObject();
        check(window.value("observed_dropped_conversion_delta").toInt(-1)==2,"recording hardware drop delta");
        check(sync.value("v4_replay_origin_ticks").isNull(),"empty recording supplied an FPGA origin");
        system.readAdcStatus(3);
        check(mock.wait([&](){return system.adcHardwareStatus(3).complete()&&system.adcHardwareStatus(3).period()==5000u;}),"ADC status replies");
        const auto readback=system.adcHardwareStatus(3);
        check(*readback.activePairs()==6&&*readback.period()==5000&&*readback.fifoLevel()==17&&*readback.droppedConversions()==11,"ADC status fields");
        check(acquisition.state(1).targetChannelRateHz==25000&&acquisition.state(1).commandedPeriodTicks==4000,"independent ADC rate changed");
        acquisition.stop(3);mock.expect(3,0);
        acquisition.setRequestedChannels(3,2);mock.expect(3,2,10000); // retain target on stop
        acquisition.resetChannelRate(3);mock.expect(3,2,1000);
        acquisition.setRequestedChannels(3,6);mock.expect(3,6); // legacy mask retains default
        acquisition.resetSession();system.disconnect();
        check(!system.supportsAdcConfiguration()&&!system.adcHardwareStatus(3).complete(),"V4 capability/readback survived disconnect");
        mock.phase2=false;system.connect(settings);
        check(mock.wait([&](){return system.status().phase==ConnectionPhase::Connected;}),"legacy reconnect");
        check(!system.supportsAdcConfiguration(),"stale V4 capability on legacy connection");
        acquisition.setRequestedChannels(3,2);mock.expect(3,2);
        system.disconnect();
        std::cout<<"ADC acquisition manager and application session loopback passed\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
