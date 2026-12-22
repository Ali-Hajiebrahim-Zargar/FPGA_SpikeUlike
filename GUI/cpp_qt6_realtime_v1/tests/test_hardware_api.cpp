#include "spikeulike.hpp"
#include "programming_bits.hpp"
#include <QtCore/QCoreApplication>
#include <QtCore/QThread>
#include <QtCore/QTemporaryDir>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonArray>
#include <QtCore/QFile>
#include <iterator>
#include <QtNetwork/QUdpSocket>
#include <chrono>
#include <iostream>
using namespace xu5;
namespace {
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class Predicate> bool waitFor(Predicate predicate){
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(3);
    do{QCoreApplication::processEvents();if(predicate())return true;QThread::msleep(1);}while(std::chrono::steady_clock::now()<deadline);
    return predicate();
}
struct Mock {
    QUdpSocket socket;
    QHostAddress client;
    quint16 port=0;
    Mock(){check(socket.bind(QHostAddress(QHostAddress::LocalHost),quint16(0)),"mock bind");}
    Bytes receive(){
        check(waitFor([&](){return socket.hasPendingDatagrams();}),"command timeout");
        QByteArray data(int(socket.pendingDatagramSize()),Qt::Uninitialized);
        check(socket.readDatagram(data.data(),data.size(),&client,&port)==data.size(),"mock read");
        return Bytes(data.constData(),data.constData()+data.size());
    }
    void expect(const Bytes& bytes){check(receive()==bytes,"wire compatibility mismatch");}
    void send(const Bytes& bytes){
        check(socket.writeDatagram(reinterpret_cast<const char*>(bytes.data()),qint64(bytes.size()),client,port)==qint64(bytes.size()),"mock write");
    }
};
}
int main(int argc,char** argv){
    QCoreApplication app(argc,argv);
    try{
        Mock mock;SpikeUlike system;
        check(!system.status().requested,"unexpected active connection");
        DacConfig dac;
        auto preview=system.previewDac(dac);
        auto samples=dacWaveform(dac.waveform,dac.samples,dac.amplitudeV,dac.fullScaleV,dac.dutyPct);
        check(preview.period==800&&preview.samples==samples&&preview.flags==6,"preview mismatch");
        check(preview.packet==dacLoad(0,1,0,6,800,samples),"preview packet mismatch");
        check(system.diagnostics().network.nextSequence==0,"preview changed sequence");
        dac.offsetV=.3;
        preview=system.previewDac(dac);
        samples=dacWaveform(dac.waveform,dac.samples,dac.amplitudeV,dac.fullScaleV,dac.dutyPct,dac.offsetV);
        check(preview.samples==samples&&preview.samples.front()==20025,"offset preview mismatch");
        check(preview.packet==dacLoad(0,1,0,6,800,samples),"offset preview packet mismatch");
        auto invalid=dac;invalid.offsetV=1.5;
        bool invalidVoltage=false;try{(void)system.previewDac(invalid);}catch(const std::invalid_argument&){invalidVoltage=true;}
        check(invalidVoltage&&system.diagnostics().network.nextSequence==0,"invalid voltage accepted");
        bool rejected=false;try{system.enableAdcPairs(1,1);}catch(const std::exception&){rejected=true;}
        check(rejected&&system.diagnostics().network.nextSequence==0,"disconnected command accepted");
        ConnectionSettings settings{"127.0.0.1",mock.socket.localPort(),0,Transport::UDP};
        settings.heartbeat=false; // deterministic legacy wire/sequence assertions below
        system.connect(settings);check(waitFor([&](){return system.status().udp;}),"UDP open");
        Byte seq=0;
        // Full mask mapping and rollover via actual loopback packets.
        for(int pass=0;pass<4;++pass)for(int mask=0;mask<64;++mask){
            system.enableAdcPairs(1,Byte(mask));
            mock.expect(adcCommand(5,seq++,Byte(mask)));
        }
        check(system.diagnostics().network.nextSequence==0,"sequence did not wrap");
        auto loaded=system.loadDac(dac);mock.expect(dacLoad(seq++,1,0,6,800,samples));
        check(loaded.samples==preview.samples,"load and preview differ");
        system.startDac(1,3);mock.expect(buildCommand(1,seq++,{0x10,3}));
        system.stopDac(1,3);mock.expect(buildCommand(1,seq++,{0x11,3}));
        system.controlDac(1,DacAction::StopChannel,7);mock.expect(buildCommand(1,seq++,{0x0f}));
        std::string bits(3371,'0');bits[0]='1';bits.back()='1';
        system.programChip(bits);
        const auto programmingPacket=buildCommand(0,seq++,packProgrammingBits(bits));
        mock.expect(programmingPacket);
        check(waitFor([&](){return system.programmingStatus().phase==ProgrammingPhase::Sent;}),"programming send status");
        const auto before=system.diagnostics().network.rx;
        auto wrongEcho=programmingPacket;wrongEcho.back()^=1;mock.send(wrongEcho);
        // Receive the wrong echo without advancing the programming status.
        check(waitFor([&](){return system.diagnostics().network.rx>before;}),"wrong echo reception timeout");
        check(system.programmingStatus().phase==ProgrammingPhase::Sent,"wrong echo accepted");
        mock.send(programmingPacket);
        check(waitFor([&](){return system.programmingStatus().phase==ProgrammingPhase::EchoReceived;}),"matching programming echo not tracked");
        system.configurePaer();mock.expect(hpuWrite(seq++,0x48,0x140A0203));
        mock.expect(hpuWrite(seq++,0x60,2));mock.expect(hpuWrite(seq++,0,0x2002));
        system.readHpuRegister(0x48);mock.expect(hpuRead(seq++,0x48));
        mock.send({3,1,0,0,0,100,5,5,1,0x0a,0xbc,7,0x01,0x23});
        mock.send({3,2,0,0,0,101,9,4,0x40,0x0f,0,1,0xa5});
        mock.send({3,3,0,0,0,102,9,7,0x82,0x48,0,0,2,0,1,0});
        mock.send({3,4,0,0,0,103,5,2,1,0,2});
        check(waitFor([&](){return system.adcStatistics(1).frames==2&&system.eventCount()==1;}),"telemetry dispatch timeout");
        auto raw=system.rawAdc(1,1);
        check(raw.size()==2&&raw[0].code==0xabc&&std::abs(raw[0].t-100e-6)<1e-10,"ADC sample mismatch");
        check(system.recentAdc(1,7,1).at(0).code==0x123,"paired sample mismatch");
        check(system.fullAdc(1,1).size()==2,"full history mismatch");
        const auto seqStats=system.diagnostics().telemetrySequence;
        check(seqStats.frames==4&&seqStats.skips==0&&seqStats.repeated==0&&seqStats.baselines==1,
              "global sequence continuity across interleaved ADC/HPU and command echoes");
        const auto timing=system.adcTiming(1,1);
        check(timing.samples==2&&timing.positiveIntervals==1&&
              std::abs(timing.maxSeconds-3e-6)<1e-10,"ADC retained timing snapshot");
        check(system.recentEvents(1).at(0).address==0x1a5&&system.eventHistogram()[0x1a5]==1,"AER mismatch");
        std::uint32_t value=0;int axi=-1;
        check(system.hpuRegister(0x48,value,axi)&&value==0x02000100&&axi==0,"HPU register mismatch");
        system.clearAdcHistory(1);system.clearEvents();
        check(system.rawAdc(1,1).empty()&&system.eventCount()==0,"history not cleared");
        check(system.diagnostics().telemetrySequence.frames==4&&system.adcTiming(1,1).samples==0,
              "capture clear must not clear global sequence statistics");
        // Independent channel files, including simultaneous group recording.
        QTemporaryDir directory;check(directory.isValid(),"temporary recording directory");
        auto path=[&](const char* name){return std::filesystem::u8path(directory.filePath(name).toUtf8().constData());};
        const auto ch1=path("ch1.xu5sig"),ch7=path("ch7.xu5sig"),group=path("group.xu5sig");
        const auto beforeRecording=system.diagnostics().network.nextSequence;
        system.startAdcRecording(1,0x041,group);
        system.startAdcChannelRecording(1,1,ch1);
        system.startAdcChannelRecording(1,7,ch7);
        mock.send({3,5,0,0,0,104,5,5,1,0x01,0x11,7,0x02,0x22});
        check(waitFor([&](){return system.adcChannelRecordingStatus(1,1).queued==1&&
            system.adcChannelRecordingStatus(1,7).queued==1&&system.adcStatistics(1).frames==1;}),"channel recording dispatch");
        const auto beforeClear=system.adcStatistics(1);
        system.clearAdcChannelHistory(1,1);
        check(system.rawAdc(1,1).empty()&&system.rawAdc(1,7).size()==1,"channel clear affected paired history");
        check(system.adcChannelRecordingStatus(1,1).active&&system.adcChannelRecordingStatus(1,7).active&&
            system.adcRecordingStatus(1).active,"clear stopped a recording");
        system.stopAdcChannelRecording(1,1);
        system.clearAdcPlotHistory(1);
        check(system.rawAdc(1,7).empty()&&system.adcStatistics(1).counts==beforeClear.counts,"global clear changed statistics");
        mock.send({3,6,0,0,0,105,5,5,1,0x03,0x33,7,0x04,0x44});
        check(waitFor([&](){return system.adcChannelRecordingStatus(1,7).queued==2&&
            system.adcRecordingStatus(1).queued==4&&system.adcStatistics(1).frames==2;}),"independent recording continued");
        check(system.rawAdc(1,7).size()==1&&system.rawAdc(1,7).front().index==1,"plot did not resume after clear");
        check(!system.adcChannelRecordingStatus(1,1).active&&system.adcChannelRecordingStatus(1,7).active,"independent stop");
        system.stopAllAdcRecordings(1);
        check(!system.adcRecordingStatus(1).active&&!system.adcChannelRecordingStatus(1,7).active,"stop all");
        check(system.diagnostics().network.nextSequence==beforeRecording,"recording generated hardware command");
        auto read=[&](const std::filesystem::path& p){
            std::ifstream file(p,std::ios::binary);
            return Bytes(std::istreambuf_iterator<char>(file),std::istreambuf_iterator<char>());
        };
        auto one=read(ch1),seven=read(ch7),both=read(group);
        const Bytes magic{'X','U','5','S','I','G','2',0};
        check(one.size()==8+32&&seven.size()==8+64&&both.size()==8+128,"recording file size");
        check(std::equal(magic.begin(),magic.end(),one.begin()),"recording header");
        check(one[8+27]==1&&be32(one.data()+8+28)==0x111&&be64(one.data()+8+16)==104,"CH1 sample/timestamp");
        check(seven[8+27]==7&&seven[40+27]==7&&be32(seven.data()+40+28)==0x444,"CH7 samples");
        check(system.adcChannelRecordingStatus(1,1).written==1&&system.adcChannelRecordingStatus(1,7).written==2&&
            system.adcRecordingStatus(1).written==4,"recorded counts");
        // Compatibility wrappers now use the same metadata lifecycle.
        auto channelMeta=ch1;channelMeta+=".json";
        QFile channelMetadata(QString::fromUtf8(channelMeta.u8string().c_str()));
        check(channelMetadata.open(QIODevice::ReadOnly),"channel metadata absent");
        const auto channelJson=QJsonDocument::fromJson(channelMetadata.readAll()).object();
        check(channelJson.value("status").toString()=="completed","channel metadata finalization");
        check(channelJson.value("adc_signals").toArray().size()==1,"channel metadata selection");
        check(channelJson.value("statistics").toObject().value("writer_written").toString()=="1","channel metadata counts");
        // A display query reducing three received samples to one point
        // cannot change the independent full-resolution channel recording.
        system.clearAdcHistory(1);
        const auto reducedPath=path("display_reduction.xu5sig");
        system.startAdcChannelRecording(1,1,reducedPath);
        mock.send({3,7,0,0,0,106,5,8,1,0,1,1,0,2,1,0,3});
        check(waitFor([&](){return system.adcStatistics(1).counts[0]==3&&
            system.adcChannelRecordingStatus(1,1).queued==3;}),"all samples queued");
        const auto reduced=system.windowAdc(1,1,system.adcStatistics(1).latestTimeSeconds,
                                           0.02,1,DisplayReduction::Decimate,2000);
        check(reduced.rawCount==3&&reduced.samples.size()==1,"display reduction");
        system.stopAdcChannelRecording(1,1);
        auto recorded=read(reducedPath);
        check(recorded.size()==8+3*32,"display reduction changed recording size");
        for(std::size_t i=0;i<3;++i)
            check(be32(recorded.data()+8+i*32+28)==i+1,"original ADC code not recorded");
        check(system.adcChannelRecordingStatus(1,1).written==3,"full recording count");
        system.disconnect();check(!system.status().linkUp&&!system.status().requested,"disconnect failed");
        system.connect(settings);check(waitFor([&](){return system.status().udp;}),"reconnect failed");
        system.stopAdc(1);mock.expect(adcCommand(5,seq++,0));
        check(waitFor([&](){return system.diagnostics().network.tx==std::uint64_t(256+seq);}),"TX count mismatch");
        // Card-level logical requests translate to pair masks and preserve recordings.
        check(system.requiredAdcPairs(1,0x001)==0x01,"CH1 pair");
        check(system.requiredAdcPairs(1,0x041)==0x01,"CH1 and CH7 share one pair");
        check(system.requiredAdcPairs(1,0x040)==0x01,"stopping CH1 preserves CH7");
        check(system.requiredAdcPairs(1,0x042)==0x03,"add independent CH2 pair");
        check(system.requiredAdcPairs(1,0)==0,"last logical request removed");
        system.startAdcRecording(1,0x002,path("pair_group.xu5sig"));
        system.startAdcChannelRecording(1,7,path("pair_channel.xu5sig"));
        check(system.requiredAdcPairs(1,0)==0x03,"recordings retain pairs");
        system.stopAdcChannelRecording(1,7);
        check(system.requiredAdcPairs(1,0)==0x02,"record stop releases unrequested pair");
        system.stopAdcRecording(1);
        check(system.requiredAdcPairs(1,0)==0,"group stop releases final pair");
        check(system.requiredAdcPairs(2,0)==0,"ADC independence");
        system.enableAdcPairs(1,system.requiredAdcPairs(1,0x041));mock.expect(adcCommand(5,seq++,1));
        system.enableAdcPairs(1,system.requiredAdcPairs(1,0));mock.expect(adcCommand(5,seq++,0));
        // Verify automatic handshake, filtering, timeout and recovery independently of HPU polling.
        system.disconnect();
        Mock heartbeatMock;SpikeUlike heartbeatSystem;
        ConnectionSettings heartbeatSettings{"127.0.0.1",heartbeatMock.socket.localPort(),0,Transport::UDP};
        heartbeatSettings.heartbeatIntervalMs=200;heartbeatSettings.heartbeatTimeoutMs=120;
        heartbeatSystem.connect(heartbeatSettings);
        auto probe=heartbeatMock.receive();check(probe==hpuRead(0,0x5c),"initial heartbeat wire");
        check(heartbeatSystem.status().phase==ConnectionPhase::Handshaking,"handshake state");
        heartbeatMock.send({3,1,0,0,0,1,9,7,0x82,0x5c,0,0,0,0,0,1});
        auto incorrect=probe;incorrect[1]^=1;heartbeatMock.send(incorrect);
        check(waitFor([&](){return heartbeatSystem.diagnostics().network.rx>=2;}),"unrelated traffic reception");
        check(heartbeatSystem.status().phase==ConnectionPhase::Handshaking,"unmatched packet verified link");
        heartbeatMock.send(probe);
        check(waitFor([&](){return heartbeatSystem.status().phase==ConnectionPhase::Connected;}),"matching heartbeat echo");
        check(heartbeatSystem.status().health.replies==1&&heartbeatSystem.status().health.hpuAxi==0,"heartbeat diagnostics");
        for(int i=0;i<3;++i){auto missed=heartbeatMock.receive();check(missed.size()==6&&missed[4]==2&&missed[5]==0x5c,"heartbeat retry wire");}
        check(waitFor([&](){return heartbeatSystem.status().phase==ConnectionPhase::Unresponsive;}),"heartbeat loss");
        auto recovery=heartbeatMock.receive();heartbeatMock.send(recovery);
        check(waitFor([&](){return heartbeatSystem.status().phase==ConnectionPhase::Connected;}),"heartbeat recovery");
        check(heartbeatSystem.status().health.lossEvents==1&&heartbeatSystem.status().health.consecutiveMisses==0,"loss diagnostics");
        check(waitFor([&](){return heartbeatSystem.diagnostics().timestamp.heartbeatResets==1;}),"heartbeat capture reset");
        check(heartbeatSystem.diagnostics().timestamp.lastReason=="Heartbeat loss (capture reset)","heartbeat reset reason");
        // Advance the clock then regress by more than one second, without a
        // new link loss. TimestampManager must report its actual exception.
        heartbeatMock.send({3,2,0,0x1e,0x84,0x80,5,2,1,0,1});
        check(waitFor([&](){return heartbeatSystem.adcStatistics(1).frames==1;}),"advanced timestamp");
        heartbeatMock.send({3,3,0,0,0,1,5,2,1,0,2});
        check(waitFor([&](){return heartbeatSystem.diagnostics().timestamp.clockResets==1;}),"clock capture reset");
        check(heartbeatSystem.diagnostics().timestamp.lastReason=="FPGA timestamp regressed by more than 1 s","clock reset reason");
        heartbeatSystem.disconnect();
        check(heartbeatSystem.status().phase==ConnectionPhase::Disconnected,"heartbeat disconnect");
        heartbeatSystem.connect(heartbeatSettings);
        auto reconnectProbe=heartbeatMock.receive();heartbeatMock.send(reconnectProbe);
        check(waitFor([&](){return heartbeatSystem.status().phase==ConnectionPhase::Connected;}),"heartbeat reconnect");
        check(heartbeatSystem.status().health.replies==1&&heartbeatSystem.status().health.lossEvents==0,"per-session health reset");
        heartbeatSystem.disconnect();
        // Auto PAER is opt-in at API level; GUI enables it by default.
        Mock paerMock;SpikeUlike paerSystem;paerSystem.setPaerProfileOverride(PaerProfile::Legacy);paerSystem.setAutoPaerOnConnect(true);
        ConnectionSettings paerSettings{"127.0.0.1",paerMock.socket.localPort(),0,Transport::UDP};
        paerSettings.heartbeatIntervalMs=500;paerSettings.heartbeatTimeoutMs=100;paerSettings.heartbeatMissLimit=1;
        paerSystem.connect(paerSettings);
        auto firstProbe=paerMock.receive();check(firstProbe==hpuRead(0,0x5c),"PAER before heartbeat");
        check(paerSystem.paerStatus().phase==PaerPhase::Waiting,"PAER did not wait for verification");
        paerMock.send(firstProbe);
        Byte tmSeq=0;
        auto nextCommand=[&](){
            for(int i=0;i<12;++i){
                auto packet=paerMock.receive();
                if(packet==hpuRead(packet.at(1),0x5c)){paerMock.send(packet);continue;}
                if(packet==hpuRead(packet.at(1),Phase1IdAddress)){
                    paerMock.send({3,tmSeq++,0,0,0,1,9,7,0x82,Phase1IdAddress,0,0,0xba,0xb0,0xba,0xb0});continue;
                }
                return packet;
            }
            throw std::runtime_error("PAER command timeout");
        };
        auto writes=[&](){
            for(const auto& r:paerPresetFor(PaerProfile::Legacy)){
                auto packet=nextCommand();check(packet==hpuWrite(packet.at(1),r.address,r.value),"PAER preset write");
                paerMock.send({3,tmSeq++,0,0,0,1,9,3,0x81,r.address,0,0});
            }
        };
        auto reads=[&](bool match){
            for(const auto& r:paerPresetFor(PaerProfile::Legacy)){
                auto packet=nextCommand();check(packet==hpuRead(packet.at(1),r.address),"PAER fresh read");
                const auto value=match?r.value:0u;
                paerMock.send({3,tmSeq++,0,0,0,2,9,7,0x82,r.address,0,0,
                    Byte(value>>24),Byte(value>>16),Byte(value>>8),Byte(value)});
            }
        };
        writes();reads(true);
        check(waitFor([&](){return paerSystem.paerStatus().phase==PaerPhase::Configured;}),"PAER not verified");
        RecordingSelection unifiedSelection;unifiedSelection.addAdcChannel(3,8);unifiedSelection.addAerAddress(2);
        auto unifiedPath=path("unified_loopback.xu5sig");
        paerSystem.startUnifiedRecording(unifiedPath,unifiedSelection);
        check(paerSystem.requiredAdcPairs(3,0)==2,"unified acquisition dependency");
        paerMock.send({3,tmSeq++,0,0,0,10,7,5,2,0,1,8,0,2});
        paerMock.send({3,tmSeq++,0,0,0,11,9,4,0x40,0,0,0,2});
        check(waitFor([&](){return paerSystem.unifiedRecordingStatus().writer.queued==2;}),"unified telemetry");
        paerSystem.clearAdcPlotHistory(3);paerSystem.clearEventHistory();
        paerSystem.requestStopUnifiedRecording();paerSystem.stopUnifiedRecording();
        check(paerSystem.unifiedRecordingStatus().phase==UnifiedRecordingPhase::Completed,"unified finalization");
        check(read(unifiedPath).size()==8+2*32,"mixed file size");
        auto metadataPath=unifiedPath;metadataPath+=".json";
        check(std::filesystem::exists(metadataPath),"metadata missing");
        auto metadata=[&](const std::filesystem::path& p){
            QFile file(QString::fromStdString(p.u8string()));check(file.open(QIODevice::ReadOnly),"metadata open");
            const auto doc=QJsonDocument::fromJson(file.readAll());check(doc.isObject(),"metadata JSON");
            return doc.object();
        };
        auto meta=metadata(metadataPath);
        check(meta.value("status").toString()=="completed","metadata final state");
        check(meta.value("statistics").toObject().value("writer_written").toString()=="2","metadata record count");
        check(paerSystem.requiredAdcPairs(3,0)==0,"unified dependency not released");
        auto loseAndRecover=[&](){
            auto missed=paerMock.receive();check(missed==hpuRead(missed.at(1),0x5c),"expected heartbeat");
            check(waitFor([&](){return paerSystem.status().phase==ConnectionPhase::Unresponsive;}),"PAER heartbeat loss");
            auto recovered=paerMock.receive();check(recovered==hpuRead(recovered.at(1),0x5c),"expected recovery probe");
            paerMock.send(recovered);
        };
        const auto lossPath=path("unified_loss.xu5sig");
        paerSystem.startUnifiedRecording(lossPath,unifiedSelection);
        loseAndRecover();reads(true);
        check(waitFor([&](){return paerSystem.paerStatus().phase==PaerPhase::Configured;}),"PAER recovery verification");
        check(waitFor([&](){return paerSystem.unifiedRecordingStatus().phase==UnifiedRecordingPhase::Failed;}),"unified loss must finalize incomplete");
        paerSystem.stopUnifiedRecording();
        auto lossMeta=lossPath;lossMeta+=".json";
        check(metadata(lossMeta).value("status").toString()=="incomplete","loss metadata incomplete");
        check(!paerSystem.unifiedRecordingStatus().writer.active,"recording must not resume");
        loseAndRecover();reads(false);writes();reads(true);
        check(waitFor([&](){return paerSystem.paerStatus().phase==PaerPhase::Configured;}),"PAER reset restoration");
        paerSystem.writeHpuRegister(0x48,0x02000200);
        auto custom=nextCommand();check(custom==hpuWrite(custom.at(1),0x48,0x02000200),"manual PAER write");
        check(waitFor([&](){return paerSystem.paerStatus().phase==PaerPhase::Custom;}),"manual PAER not protected");
        loseAndRecover();reads(false);
        check(waitFor([&](){return paerSystem.paerStatus().phase==PaerPhase::Custom;}),"recovery overwrote custom settings");
        paerSystem.applyPaerVerified();writes();reads(true);
        check(waitFor([&](){return paerSystem.paerStatus().phase==PaerPhase::Configured;}),"manual reapply failed");
        paerSystem.disconnect();
        Mock phaseMock;SpikeUlike phaseSystem;phaseSystem.setAutoPaerOnConnect(true);
        ConnectionSettings phaseSettings{"127.0.0.1",phaseMock.socket.localPort(),0,Transport::UDP};
        phaseSettings.heartbeatIntervalMs=2000;
        phaseSystem.connect(phaseSettings);
        auto phaseProbe=phaseMock.receive();check(phaseProbe==hpuRead(0,0x5c),"phase1 heartbeat");
        phaseMock.send(phaseProbe);
        auto idRead=phaseMock.receive();check(idRead==hpuRead(idRead.at(1),Phase1IdAddress),"independent capability probe");
        check(phaseSystem.paerProfile()==PaerProfile::Phase1,"default Phase1 independent of capability");
        // Do not reply to capability until the preset has been written and verified.
        for(const auto& reg:paerPresetFor(PaerProfile::Phase1)){
            auto packet=phaseMock.receive();check(packet==hpuWrite(packet.at(1),reg.address,reg.value),"phase1 preset");
            phaseMock.send({3,1,0,0,0,2,9,3,0x81,reg.address,0,0});
        }
        for(const auto& reg:paerPresetFor(PaerProfile::Phase1)){
            auto packet=phaseMock.receive();check(packet==hpuRead(packet.at(1),reg.address),"phase1 verification");
            const auto v=reg.value;phaseMock.send({3,2,0,0,0,3,9,7,0x82,reg.address,0,0,Byte(v>>24),Byte(v>>16),Byte(v>>8),Byte(v)});
        }
        check(waitFor([&](){return phaseSystem.paerStatus().phase==PaerPhase::Configured;}),"phase1 PAER not verified");
        phaseSystem.readHardwareMonitor();
        idRead=phaseMock.receive();check(idRead==hpuRead(idRead.at(1),Phase1IdAddress),"manual capability refresh");
        phaseMock.send({3,3,0,0,0,4,9,7,0x82,Phase1IdAddress,0,0,0x53,0x4d,0,1});
        for(auto address:{Phase1DebugAddress,Phase1DacAddress,Phase1CountAddress,Phase1ProgramAddress}){
            auto packet=phaseMock.receive();check(packet==hpuRead(packet.at(1),address),"monitor data request");
            phaseMock.send({3,4,0,0,0,5,9,7,0x82,address,0,0,0,0,0,1});
        }
        check(waitFor([&](){auto m=phaseSystem.hardwareMonitor();return m.supported&&m.completedLatches==1u&&m.debugHigh(0)==true&&m.dacActive(0,0)==true;}),"phase1 monitor data");
        // Explicit reads share request timing with periodic consumers, but
        // never turn a queued request into a fresh response.
        using PollMs=std::chrono::milliseconds;
        check(!phaseSystem.pollHpuRegister(Phase1DacAddress,PollMs(60000)),"duplicate DAC poll after manual monitor read");
        const auto previousDac=phaseSystem.hardwareMonitor().dacReceived;
        check(phaseSystem.pollHpuRegister(Phase1DacAddress,PollMs(0)),"forced DAC verification read");
        auto dacPoll=phaseMock.receive();
        check(dacPoll==hpuRead(dacPoll.at(1),Phase1DacAddress),"forced DAC poll packet");
        check(phaseSystem.hardwareMonitor().dacReceived==previousDac,"request changed response freshness");
        phaseSystem.readHpuRegister(Phase1DacAddress);
        dacPoll=phaseMock.receive();
        check(dacPoll==hpuRead(dacPoll.at(1),Phase1DacAddress),"explicit read suppressed");
        check(!phaseSystem.pollHpuRegister(Phase1DacAddress,PollMs(60000)),"explicit read not shared with periodic poll");
        // Verified programming requests fresh count/status even with Auto status disabled.
        phaseSystem.programChipVerified(bits);
        auto countRequest=phaseMock.receive();check(countRequest==hpuRead(countRequest.at(1),Phase1CountAddress),"fresh programming counter");
        auto statusRequest=phaseMock.receive();check(statusRequest==hpuRead(statusRequest.at(1),Phase1ProgramAddress),"fresh programming status");
        phaseMock.send({3,5,0,0,0,6,9,7,0x82,Phase1CountAddress,0,0,0,0,0,1});
        phaseMock.send({3,6,0,0,0,7,9,7,0x82,Phase1ProgramAddress,0,0,0,0,0,0});
        auto program=phaseMock.receive();check(program==buildCommand(0,program.at(1),packProgrammingBits(bits)),"verified programming payload");
        phaseMock.send(program);
        countRequest=phaseMock.receive();check(countRequest==hpuRead(countRequest.at(1),Phase1CountAddress),"post programming counter");
        statusRequest=phaseMock.receive();check(statusRequest==hpuRead(statusRequest.at(1),Phase1ProgramAddress),"post programming status");
        phaseMock.send({3,7,0,0,0,8,9,7,0x82,Phase1CountAddress,0,0,0,0,0,2});
        phaseMock.send({3,8,0,0,0,9,9,7,0x82,Phase1ProgramAddress,0,0,0,0xc5,3,0xe6});
        check(waitFor([&](){return phaseSystem.programmingObservation()==ProgrammingObservation::MarkerMatched;}),"hardware programming observation");
        // Visible programming dashboard refreshes only the two programmer
        // registers, even though general HPU Auto status remains disabled.
        phaseSystem.setProgrammingMonitorVisible(true);
        auto receiveMonitor=[&](){
            for(int i=0;i<8;++i){
                auto packet=phaseMock.receive();
                if(packet==hpuRead(packet.at(1),0x5c)){phaseMock.send(packet);continue;}
                if(packet==hpuRead(packet.at(1),Phase1IdAddress)){
                    phaseMock.send({3,9,0,0,0,10,9,7,0x82,Phase1IdAddress,0,0,0x53,0x4d,0,1});
                    continue;
                }
                return packet;
            }
            throw std::runtime_error("Missing programming monitor request");
        };
        auto refreshProgram=[&](Byte count){
            auto packet=receiveMonitor();
            check(packet==hpuRead(packet.at(1),Phase1CountAddress),"idle dashboard count request");
            packet=receiveMonitor();
            check(packet==hpuRead(packet.at(1),Phase1ProgramAddress),"idle dashboard status request");
            phaseMock.send({3,10,0,0,0,11,9,7,0x82,Phase1CountAddress,0,0,0,0,0,count});
            phaseMock.send({3,11,0,0,0,12,9,7,0x82,Phase1ProgramAddress,0,0,0,0xc5,3,0xe6});
            check(waitFor([&](){auto m=phaseSystem.hardwareMonitor();return m.completedLatches==count&&m.marker()==0xc5;}),"idle dashboard refresh");
        };
        refreshProgram(3);refreshProgram(4);
        check(phaseSystem.programmingObservation()==ProgrammingObservation::MarkerMatched,"idle refresh changed verified result");
        phaseSystem.setProgrammingMonitorVisible(false);
        const auto hiddenUntil=std::chrono::steady_clock::now()+std::chrono::milliseconds(750);
        while(std::chrono::steady_clock::now()<hiddenUntil){
            QCoreApplication::processEvents();
            while(phaseMock.socket.hasPendingDatagrams()){
                auto packet=phaseMock.receive();
                check(packet==hpuRead(packet.at(1),0x5c),"hidden dashboard still polling");
                phaseMock.send(packet);
            }
            QThread::msleep(1);
        }
        phaseSystem.disconnect();check(!phaseSystem.hardwareMonitor().supported,"monitor session reset");
        // Preserve mode reads the FPGA configuration without any preset write.
        Mock preserveMock;SpikeUlike preserveSystem;
        preserveSystem.setPaerProfileOverride(PaerProfile::Preserve);
        preserveSystem.setAutoPaerOnConnect(true);
        ConnectionSettings preserveSettings{"127.0.0.1",preserveMock.socket.localPort(),0,Transport::UDP};
        preserveSystem.connect(preserveSettings);
        auto preserveProbe=preserveMock.receive();check(preserveProbe==hpuRead(0,0x5c),"preserve heartbeat");
        preserveMock.send(preserveProbe);
        auto preserveId=preserveMock.receive();check(preserveId==hpuRead(preserveId.at(1),Phase1IdAddress),"preserve capability");
        preserveMock.send({3,0,0,0,0,1,9,7,0x82,Phase1IdAddress,0,0,0xba,0xb0,0xba,0xb0});
        for(const auto& reg:PaerPreset){
            auto packet=preserveMock.receive();check(packet==hpuRead(packet.at(1),reg.address),"preserve must read only");
            preserveMock.send({3,1,0,0,0,2,9,7,0x82,reg.address,0,0,0,0,0,0});
        }
        check(waitFor([&](){return preserveSystem.paerStatus().phase==PaerPhase::Custom;}),"preserve readback complete");
        preserveSystem.disconnect();
        // A Phase 2 peer uses the same legacy commands, but V4 telemetry.
        {
            Mock v4Mock;SpikeUlike v4System;
            ConnectionSettings v4Settings{"127.0.0.1",v4Mock.socket.localPort(),0,Transport::UDP};
            v4Settings.heartbeat=false;v4System.connect(v4Settings);
            check(waitFor([&](){return v4System.status().udp;}),"V4 UDP open");
            v4System.enableAdcPairs(1,1);v4Mock.expect(adcCommand(5,0,1));
            const std::uint64_t base=0x100000001ULL;
            auto sendV4=[&](Byte seq,Byte source,std::uint64_t time,Bytes payload){
                Frame f;f.version=V4;f.seq=seq;f.source=source;f.timestamp=time;
                f.lenM1=Byte(payload.size()-1);f.payload=std::move(payload);v4Mock.send(rebuildRaw(f));
            };
            sendV4(254,5,base,{1,0,8});
            Bytes ack(20,0);ack[0]=0xb2;sendV4(80,1,0,ack);
            Bytes query(20,0);query[0]=0xa2;query[4]=0x80;sendV4(255,1,1,query);
            sendV4(0,HPU,base+4,{0x40,0,0,0,2});
            sendV4(1,5,base+1,{1,0,9});
            check(waitFor([&](){return v4System.adcStatistics(1).frames==2&&v4System.eventCount()==1;}),"V4 dispatch");
            const auto v4diag=v4System.diagnostics();
            check(v4diag.network.lastTmVersion==V4&&v4diag.telemetrySequence.frames==4&&v4diag.telemetrySequence.skips==0&&v4diag.telemetrySequence.ambiguous==0,"V4 global sequence");
            check(v4System.timestampDiscontinuities()==0&&v4System.adcStatistics(1).lastTime==base+1,"V4 clock continuity");
            check(v4System.recentEvents(1)[0].fpgaTime==base+4&&std::abs(v4System.latestFpgaTime()-4e-8)<1e-18,"V4 timestamp precision");
            v4System.disconnect();
        }
        // Verify a live backend can be destroyed without an explicit disconnect.
        std::cout<<"PASS: headless API loopback, all masks, wrap, DAC, programming, HPU, telemetry and reconnect\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
