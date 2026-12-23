#include "spikeulike.hpp"
#include "programming_bits.hpp"
#include "programming_chain.hpp"
#include "recording_metadata_json.hpp"
#include <QtCore/QObject>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QSaveFile>
#include <QtCore/QString>
#include <QtCore/QDateTime>
#include <QtCore/QUuid>

namespace xu5 {
namespace {
std::size_t adcIndex(int adc){
    if(adc<1||adc>4)throw std::invalid_argument("ADC number must be 1..4");
    return std::size_t(adc-1);
}
std::size_t channelIndex(int channel){
    if(channel<1||channel>12)throw std::invalid_argument("ADC channel must be 1..12");
    return std::size_t(channel-1);
}
DacPreview waveform(const DacConfig& config){
    DacPreview result;
    result.period=dacPeriod(config.clockHz,config.frequencyHz,config.samples);
    result.samples=dacWaveform(config.waveform,config.samples,config.amplitudeV,config.fullScaleV,config.dutyPct,config.offsetV);
    result.flags=Byte((config.autoStart?1:0)|(config.armOnly?2:0)|(config.resetPhase?4:0));
    return result;
}
}
SpikeUlike::SpikeUlike():fpga_([this](const Frame& frame){ingest(frame);}){
    QObject::connect(&poll_,&QTimer::timeout,&poll_,[this](){pollHpu();});
    QObject::connect(&paerTimer_,&QTimer::timeout,&paerTimer_,[this](){tickPaer();});
    paerTimer_.setInterval(50);
}
SpikeUlike::~SpikeUlike(){paerTimer_.stop();poll_.stop();try{requestStopUnifiedRecording("Application closed before explicit stop");stopIndependentRecordings("Application closed before explicit stop");stopUnifiedRecording();}catch(...){}} // FpgaClient joins its thread before captures are destroyed.
void SpikeUlike::resetTimestampCapture(){
    timestampManager_={};latestFpgaTime_=0;latestSharedTimestamp_.reset();
    clockEpoch_=QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
    for(auto& adc:adc_)adc.clear();hpu_.clear();
}
void SpikeUlike::ingest(const Frame& frame){
    std::lock_guard<std::mutex> guard(timestampMutex_);
    const auto tick=tickSeconds_.load();const auto received=unixNanoseconds();
    double time=std::numeric_limits<double>::quiet_NaN();
    if(sharedClockObservation(frame)){
        const auto ps=TimestampManager::tickFor(frame.version,tick);
        try{time=timestampManager_.seconds(timestampManager_.advance(frame.timestamp,frame.version,ps,received));}
        catch(const TimestampDiscontinuity& e){
            recordings_.noteTimestampDiscontinuity(e.what());
            ++timestampDiagnostics_.clockResets;timestampDiagnostics_.lastReason=e.what();
            ++timestampDiscontinuities_;resetTimestampCapture();
            telemetrySequence_.resetBaseline();
            time=timestampManager_.seconds(timestampManager_.advance(frame.timestamp,frame.version,ps,received));
        }
        latestFpgaTime_=timestampManager_.seconds(timestampManager_.high());
        latestSharedTimestamp_=RecordingTimePoint{frame.version,ps,frame.timestamp,received};
    }
    telemetrySequence_.observe(frame); // before routing to ADC/HPU captures
    if(frame.source==SNBL){snbl_.ingest(frame);return;}
    recordings_.ingest(frame,tick,received);
    if(frame.source>=5&&frame.source<=8){
        adc_[std::size_t(frame.source-5)].ingest(frame,tick,time);
    }else if(frame.source==HPU){hpu_.ingest(frame,tick,time);}
}
Diagnostics SpikeUlike::diagnostics()const{
    Diagnostics result;result.network=fpga_.statistics();
    std::lock_guard<std::mutex> guard(timestampMutex_);
    result.telemetrySequence=telemetrySequence_.stats();
    result.timestamp=timestampDiagnostics_;
    return result;
}
void SpikeUlike::setTickSeconds(double seconds){
    const long double ps=static_cast<long double>(seconds)*1e12L;
    if(!std::isfinite(seconds)||ps<0.5L||ps>=static_cast<long double>(std::numeric_limits<long long>::max()))
        throw std::invalid_argument("Invalid timestamp tick");
    if(recordings_.anyOpen()&&seconds!=tickSeconds_.load())throw std::runtime_error("Stop signal recordings before changing timestamp tick");
    std::lock_guard<std::mutex> guard(timestampMutex_);
    if(seconds!=tickSeconds_.load()&&timestampManager_.version()!=V4)resetTimestampCapture();
    tickSeconds_.store(seconds);
}
namespace {
QString qstr(std::string_view s){return QString::fromUtf8(s.data(),qsizetype(s.size()));}
QJsonValue counter(std::uint64_t n){return QString::number(qulonglong(n));} // exact u64 decimal
std::uint64_t delta(std::uint64_t before,std::uint64_t after){return after>=before?after-before:0;}
void writeUnifiedMetadata(const std::filesystem::path& path,const UnifiedRecordingStatus& s,
                          const std::array<double,4>& scale,double tick,std::uint64_t start,
                          std::uint64_t end,const Diagnostics& before,const Diagnostics& after,
                          std::uint64_t losses,bool final,const RecordingSynchronization& sync,
                          const AdcTxSnapshot& txBefore,const AdcTxSnapshot& txAfter,
                          const std::string& epochStart,const std::string& epochEnd){
    QJsonObject root;
    root["schema_version"]=2;root["format"]="XU5SIG2";
    root["recording_path"]=qstr(s.writer.path);
    root["status"]=!final?"recording":s.phase==UnifiedRecordingPhase::Completed?"completed":"incomplete";
    root["started_host_ns"]=counter(start);
    if(final)root["ended_host_ns"]=counter(end);
    root["v3_tick_seconds_at_start"]=tick;
    root["v4_tick_seconds"]=1e-8;
    root["timestamp_note"]="V3: payload completion (shared counter assumption); V4: ADC conversion start and HPU event capture; both use FPGA time";
    root["primary_time_reference"]="fpga_telemetry";
    root["host_time_reference"]="computer_receive_system_clock";
    root["aer_mapping"]="66 taxels, five circuits per taxel; software mapping, hardware unverified";
    QJsonArray adc,aer;
    for(const auto& signal:AdcSignals){
        if(!(s.selection.adcChannels[signal.adc-1]&(1u<<(signal.channel-1))))continue;
        QJsonObject item{{"id",qstr(signal.id)},{"name",qstr(signal.name)},
            {"adc",signal.adc},{"channel",signal.channel}};
        item["full_scale_v"]=scale[signal.adc-1]>0?QJsonValue(scale[signal.adc-1]):QJsonValue(QJsonValue::Null);
        item["accepted"]=counter(s.adcAccepted[signal.adc-1][signal.channel-1]);
        adc.append(item);
    }
    for(int address=0;address<AerAddressCount;++address)if(s.selection.aerAddresses.test(address)){
        QJsonObject item{{"address",address},{"accepted",counter(s.aerAccepted[address])}};
        if(isMappedAerAddress(address)){
            const auto mapped=aerSignal(address);item["taxel"]=mapped.taxel;
            item["circuit"]=qstr(AerCircuitNames[static_cast<std::size_t>(mapped.circuit)]);
        }
        aer.append(item);
    }
    root["adc_signals"]=adc;root["aer_addresses"]=aer;
    root["statistics"]=QJsonObject{
        {"adc_samples_accepted",counter(s.adcSamplesAccepted)},{"aer_events_accepted",counter(s.aerEventsAccepted)},
        {"writer_queued",counter(s.writer.queued)},{"writer_written",counter(s.writer.written)},
        {"writer_dropped",counter(s.writer.dropped)},{"bytes_written",counter(s.writer.bytesWritten)},
        {"elapsed_ms",counter(s.writer.elapsedMs)},{"heartbeat_loss_episodes",counter(losses)},
        {"telemetry_shared_frames_delta",counter(delta(before.telemetrySequence.frames,after.telemetrySequence.frames))},
        {"telemetry_shared_sequence_skip_delta",counter(delta(before.telemetrySequence.skips,after.telemetrySequence.skips))},
        {"telemetry_shared_repeated_sequence_delta",counter(delta(before.telemetrySequence.repeated,after.telemetrySequence.repeated))},
        {"telemetry_shared_ambiguous_jump_delta",counter(delta(before.telemetrySequence.ambiguous,after.telemetrySequence.ambiguous))},
        {"telemetry_shared_baseline_delta",counter(delta(before.telemetrySequence.baselines,after.telemetrySequence.baselines))},
        {"timestamp_clock_reset_delta",counter(delta(before.timestamp.clockResets,after.timestamp.clockResets))},
        {"timestamp_heartbeat_reset_delta",counter(delta(before.timestamp.heartbeatResets,after.timestamp.heartbeatResets))},
        {"network_parse_error_delta",counter(delta(before.network.parseErrors,after.network.parseErrors))}};
    root["diagnostics_note"]="Global V3/V4 hardware telemetry sequence observations across all sources, not proof of packet loss or selected sample completeness. 8-bit sequence jumps are ambiguous; baselines can change.";
    if(delta(before.timestamp.clockResets,after.timestamp.clockResets)||delta(before.timestamp.heartbeatResets,after.timestamp.heartbeatResets))
        root["last_timestamp_discontinuity_reason"]=qstr(after.timestamp.lastReason);
    root["writer_error"]=qstr(s.writer.error);root["integrity_error"]=qstr(s.integrityError);root["fpga_time_error"]=qstr(s.fpgaTimeError);
    const bool continuous=!epochStart.empty()&&epochStart==epochEnd&&!losses&&s.fpgaTimeError.empty()&&
        !delta(before.timestamp.clockResets,after.timestamp.clockResets)&&
        !delta(before.timestamp.heartbeatResets,after.timestamp.heartbeatResets);
    auto synchronization=recordingjson::synchronization(s,sync,final,continuous);
    synchronization["fpga_clock_epoch_id_at_start"]=QString::fromStdString(epochStart);
    synchronization["fpga_clock_epoch_id_at_end"]=final?QJsonValue(QString::fromStdString(epochEnd)):recordingjson::null();
    QJsonArray tx;
    for(int i=0;i<4;++i)if(s.selection.adcChannels[i]){
        tx.append(QJsonObject{{"adc",i+1},{"queued_delta",counter(delta(txBefore[i].queued,txAfter[i].queued))},
            {"sent_delta",counter(delta(txBefore[i].sent,txAfter[i].sent))},
            {"failed_delta",counter(delta(txBefore[i].failed,txAfter[i].failed))},
            {"pending_at_end",final?counter(txAfter[i].pending()):recordingjson::null()}});
    }
    synchronization["adc_socket_tx"]=tx;
    root["synchronization"]=synchronization;
    QSaveFile file(qstr(path.u8string()));file.setDirectWriteFallback(false);
    const auto data=QJsonDocument(root).toJson(QJsonDocument::Indented);
    if(!file.open(QIODevice::WriteOnly)||file.write(data)!=data.size()||!file.commit())
        throw std::runtime_error("Cannot save unified recording metadata");
}
}
UnifiedRecordingStatus SpikeUlike::unifiedRecordingStatus()const{
    auto result=recordings_.status(RecordingManager::Primary);
    if(unifiedFinalize_.valid()&&unifiedFinalize_.wait_for(std::chrono::seconds(0))!=std::future_status::ready)
        result.phase=UnifiedRecordingPhase::Finalizing;
    return result;
}
void SpikeUlike::startRecordingSession(RecordingManager::Id id,const std::filesystem::path& path,
                                       const RecordingSelection& selection,const std::array<double,4>& scale,bool preview){
    selection.validate();
    if(recordings_.open(id)||recordings_.active(id))throw std::runtime_error("Signal recording already active");
    const auto connection=status();
    if(id==RecordingManager::Primary){
        if(unifiedFinalize_.valid()){
            if(unifiedFinalize_.wait_for(std::chrono::seconds(0))!=std::future_status::ready)
                throw std::runtime_error("Wait for recording finalization");
            unifiedFinalize_.get();
        }
        if(!connection.udp||connection.phase!=ConnectionPhase::Connected)
            throw std::runtime_error("Unified recording requires verified UDP connection");
    }else if(!connection.linkUp||connection.phase==ConnectionPhase::Unresponsive||connection.phase==ConnectionPhase::Error)
        throw std::runtime_error("Open the board connection first");
    for(double value:scale)if(!std::isfinite(value)||value<0)throw std::invalid_argument("Invalid ADC full scale");
    auto metadata=path;metadata+=".json";
    if(std::filesystem::exists(path)||std::filesystem::exists(metadata))
        throw std::runtime_error("Recording or metadata already exists");
    auto& context=recordingContexts_[id];
    context={metadata,scale,diagnostics(),adcTxStatistics(),unixNanoseconds(),connection.health.lossEvents,tickSeconds_.load(),sharedClockReference().epoch};
    UnifiedRecordingStatus initial;initial.selection=selection;initial.writer.path=path.u8string();
    const auto initialSync=recordings_.initialSynchronization(selection);
    writeUnifiedMetadata(metadata,initial,scale,context.tick,context.startNs,0,context.baseline,context.baseline,0,false,
                         initialSync,context.adcTxBaseline,context.adcTxBaseline,context.clockEpoch,context.clockEpoch);
    try{recordings_.start(id,path,selection,preview);}
    catch(...){
        initial.phase=UnifiedRecordingPhase::Failed;initial.integrityError="Could not start binary writer";
        try{writeUnifiedMetadata(metadata,initial,scale,context.tick,context.startNs,unixNanoseconds(),context.baseline,diagnostics(),0,true,initialSync,context.adcTxBaseline,adcTxStatistics(),context.clockEpoch,sharedClockReference().epoch);}catch(...){}
        throw;
    }
}
void SpikeUlike::startUnifiedRecording(const std::filesystem::path& path,const RecordingSelection& selection,
                                       const std::array<double,4>& scale,bool livePreview){
    startRecordingSession(RecordingManager::Primary,path,selection,scale,livePreview);
}
void SpikeUlike::requestStopRecordingSession(RecordingManager::Id id,const std::string& reason){
    if(!recordings_.open(id))return;
    const auto connection=status();
    const auto context=recordingContexts_[id];
    const auto losses=delta(context.lossBaseline,connection.health.lossEvents);
    std::string problem=reason;
    if(problem.empty()&&(losses||!connection.linkUp||connection.phase==ConnectionPhase::Unresponsive||
       connection.phase==ConnectionPhase::Error||
       (id==RecordingManager::Primary&&connection.phase!=ConnectionPhase::Connected)))
        problem="Connection lost during recording";
    recordings_.seal(id,problem);
    const auto end=unixNanoseconds();const auto after=diagnostics();const auto txAfter=adcTxStatistics();const auto epochEnd=sharedClockReference().epoch;
    auto finalize=[this,id,context,end,after,losses,txAfter,epochEnd](){
        recordings_.stop(id);
        try{writeUnifiedMetadata(context.metadata,recordings_.status(id),context.scale,context.tick,context.startNs,end,context.baseline,after,losses,true,recordings_.synchronization(id),context.adcTxBaseline,txAfter,context.clockEpoch,epochEnd);}
        catch(const std::exception& e){recordings_.markFailure(id,e.what());}
    };
    if(id==RecordingManager::Primary){
        try{unifiedFinalize_=std::async(std::launch::async,finalize);}
        catch(...){finalize();} // preserve files even if a thread cannot be created
    }else finalize(); // Existing individual/group stop API remains synchronous.
}
void SpikeUlike::requestStopUnifiedRecording(const std::string& reason){
    requestStopRecordingSession(RecordingManager::Primary,reason);
}
void SpikeUlike::stopUnifiedRecording(){
    requestStopUnifiedRecording();
    if(unifiedFinalize_.valid())unifiedFinalize_.get();
}
void SpikeUlike::stopIndependentRecordings(const std::string& reason){
    for(RecordingManager::Id id=1;id<RecordingManager::Count;++id)
        requestStopRecordingSession(id,reason);
}
void SpikeUlike::monitorRecordings(const ConnectionStatus& connection){
    if(!recordings_.anyOpen())return;
    for(RecordingManager::Id id=0;id<RecordingManager::Count;++id){
        if(!recordings_.open(id))continue;
        if(!connection.linkUp||connection.phase==ConnectionPhase::Unresponsive||connection.phase==ConnectionPhase::Error||
           connection.health.lossEvents!=recordingContexts_[id].lossBaseline||
           (id==RecordingManager::Primary&&connection.phase!=ConnectionPhase::Connected))
            requestStopRecordingSession(id,"Connection lost during recording");
        else if(!recordings_.active(id))requestStopRecordingSession(id,"Writer stopped unexpectedly");
    }
}
void SpikeUlike::startAdcRecording(int adc,std::uint16_t channels,const std::filesystem::path& path,const std::array<double,4>& scale){
    const auto id=RecordingManager::group(adc);
    if(!channels||channels>0xfff)throw std::invalid_argument("Select ADC channels 1..12");
    RecordingSelection selection;selection.adcChannels[adc-1]=channels;
    startRecordingSession(id,path,selection,scale,false);
}
void SpikeUlike::stopAdcRecording(int adc){requestStopRecordingSession(RecordingManager::group(adc));}
RecordingStatus SpikeUlike::adcRecordingStatus(int adc)const{return recordings_.writerStatus(RecordingManager::group(adc));}
void SpikeUlike::startAdcChannelRecording(int adc,int channel,const std::filesystem::path& path,const std::array<double,4>& scale){
    RecordingSelection selection;selection.addAdcChannel(adc,channel);
    startRecordingSession(RecordingManager::channel(adc,channel),path,selection,scale,false);
}
void SpikeUlike::stopAdcChannelRecording(int adc,int channel){requestStopRecordingSession(RecordingManager::channel(adc,channel));}
RecordingStatus SpikeUlike::adcChannelRecordingStatus(int adc,int channel)const{
    return recordings_.writerStatus(RecordingManager::channel(adc,channel));
}
void SpikeUlike::stopAllAdcRecordings(int adc){
    stopAdcRecording(adc);
    for(int ch=1;ch<=12;++ch)stopAdcChannelRecording(adc,ch);
}
void SpikeUlike::startAerRecording(const std::filesystem::path& path){
    RecordingSelection selection;selection.aerAddresses.set();
    startRecordingSession(RecordingManager::Aer,path,selection,{},false);
}
void SpikeUlike::stopAerRecording(){requestStopRecordingSession(RecordingManager::Aer);}
void SpikeUlike::programChip(std::string_view bits){
    auto payload=packProgrammingBits(bits);
    std::lock_guard<std::mutex> guard(programObservationMutex_);
    if(!pendingProgram_.empty()||programResult_==ProgrammingObservation::Waiting||programResult_==ProgrammingObservation::LatchObserved)
        throw std::runtime_error("Programming already in progress");
    // Keep the command-only path immediate, with opportunistic hardware observation
    // when an idle, fresh baseline is already available.
    programBaseline_.reset();programResult_=ProgrammingObservation::Unknown;
    const auto monitor=hardwareMonitor();
    if(monitor.completedLatches&&monitor.programmerFlag(0)==false)
        programBaseline_=monitor.completedLatches;
    programStarted_=std::chrono::steady_clock::now();
    const auto packet=fpga_.program(payload);programSequence_=packet.at(1);
    if(programBaseline_)programResult_=ProgrammingObservation::Waiting;
}
void SpikeUlike::programChipVerified(std::string_view bits){
    auto payload=packProgrammingBits(bits);
    const auto connection=status();
    if(!connection.udp||connection.phase!=ConnectionPhase::Connected||paerBusy())
        throw std::runtime_error("Wait for verified UDP and idle PAER configuration");
    std::lock_guard<std::mutex> guard(programObservationMutex_);
    if(!pendingProgram_.empty()||programResult_==ProgrammingObservation::Waiting||programResult_==ProgrammingObservation::LatchObserved)
        throw std::runtime_error("Programming already in progress");
    pendingProgram_=std::move(payload);programBaseline_.reset();
    programResult_=ProgrammingObservation::Preparing;
    programPrepareStarted_=std::chrono::steady_clock::now();
    programNeedsBaseline_=true;
    programNeedsPostRead_=false;
}
ProgrammingObservation SpikeUlike::observeProgrammingLocked()const{
    if(!programBaseline_)return ProgrammingObservation::Unverified;
    const auto transport=fpga_.programmingStatus();
    if(transport.sequence!=programSequence_||transport.phase==ProgrammingPhase::Failed||
       transport.phase==ProgrammingPhase::TimedOut)return ProgrammingObservation::Unverified;
    const auto monitor=hardwareMonitor();
    if(!monitor.completedLatches||!monitor.countReceived||*monitor.countReceived<programStarted_)
        return ProgrammingObservation::Waiting;
    const auto delta=std::uint32_t(*monitor.completedLatches-*programBaseline_);
    if(delta==0)return ProgrammingObservation::Waiting;
    if(delta!=1)return ProgrammingObservation::Ambiguous;
    if(transport.phase!=ProgrammingPhase::EchoReceived||!monitor.programmerReceived||
       *monitor.programmerReceived<*monitor.countReceived||
       monitor.programmerFlag(0)!=false||monitor.programmerFlag(1)!=true)
        return ProgrammingObservation::LatchObserved;
    if(monitor.programmerFlag(3)==true||monitor.programmerFlag(4)==true||
       monitor.programmerFlag(2)==false)return ProgrammingObservation::MarkerFailed;
    if(monitor.programmerFlag(2)==true&&monitor.programmerFlag(5)==true&&monitor.marker()==0xc5)
        return ProgrammingObservation::MarkerMatched;
    return ProgrammingObservation::LatchObserved;
}
ProgrammingObservation SpikeUlike::programmingObservation()const{
    std::lock_guard<std::mutex> guard(programObservationMutex_);return programResult_;
}
ProgrammingProgress SpikeUlike::programmingProgress()const{
    std::lock_guard<std::mutex> guard(programObservationMutex_);
    ProgrammingProgress p;
    p.observation=programResult_;
    p.monitor=hardwareMonitor();
    // Never use the preceding request's transport result during preparation.
    if(programResult_==ProgrammingObservation::Unknown||programResult_==ProgrammingObservation::Preparing||
       programResult_==ProgrammingObservation::PreparationFailed)return p;
    const auto transport=fpga_.programmingStatus();
    if(transport.sequence==programSequence_)p.transport=transport;
    if(programBaseline_){
        const auto& m=p.monitor;
        if(m.programmerReceived&&*m.programmerReceived>=programStarted_){
            p.requestBusy=m.programmerFlag(0)==true;
            p.requestLatchHigh=p.requestBusy&&m.programmerFlag(8)==true;
        }
        if(m.completedLatches&&m.countReceived&&*m.countReceived>=programStarted_)
            p.requestLatchObserved=std::uint32_t(*m.completedLatches-*programBaseline_)==1;
    }
    return p;
}
void SpikeUlike::tickVerifiedProgramming(){
    std::lock_guard<std::mutex> guard(programObservationMutex_);
    const auto now=std::chrono::steady_clock::now();
    if(!pendingProgram_.empty()){
        if(now-programPrepareStarted_>=std::chrono::seconds(3)){
            pendingProgram_.clear();programResult_=ProgrammingObservation::PreparationFailed;return;
        }
        try{
            if(detectedProfile_==PaerProfile::Legacy){
                // Old firmware cannot supply hardware completion data; retain echo-only programming.
                const auto packet=fpga_.program(pendingProgram_);programSequence_=packet.at(1);
                pendingProgram_.clear();programResult_=ProgrammingObservation::Unverified;return;
            }
            if(detectedProfile_!=PaerProfile::Phase1||!hardwareMonitor().supported){
                pollHpuRegister(Phase1IdAddress,std::chrono::milliseconds(500));
                return;
            }
            if(programNeedsBaseline_){
                programNeedsBaseline_=false;programPrepareStarted_=now;
                readHpuRegister(Phase1CountAddress);readHpuRegister(Phase1ProgramAddress);
                return;
            }
            const auto m=hardwareMonitor();
            if(m.completedLatches&&m.countReceived&&*m.countReceived>=programPrepareStarted_&&
               m.programmerReceived&&*m.programmerReceived>=programPrepareStarted_&&m.programmerFlag(0)==false){
                programBaseline_=m.completedLatches;programStarted_=now;
                const auto packet=fpga_.program(pendingProgram_);programSequence_=packet.at(1);
                pendingProgram_.clear();programResult_=ProgrammingObservation::Waiting;programNeedsPostRead_=true;return;
            }
            pollProgrammingRegisters(std::chrono::milliseconds(100));
        }catch(const std::exception&){pendingProgram_.clear();programResult_=ProgrammingObservation::PreparationFailed;}
        return;
    }
    if(programResult_!=ProgrammingObservation::Waiting&&programResult_!=ProgrammingObservation::LatchObserved)return;
    const auto observation=observeProgrammingLocked();
    if(observation==ProgrammingObservation::MarkerMatched||observation==ProgrammingObservation::MarkerFailed||
       observation==ProgrammingObservation::Ambiguous||observation==ProgrammingObservation::Unverified){
        programResult_=observation;return;
    }
    if(now-programStarted_>=std::chrono::seconds(5)){
        programResult_=ProgrammingObservation::Unverified;return;
    }
    programResult_=observation;
    try{
        if(programNeedsPostRead_){
            readHpuRegister(Phase1CountAddress);readHpuRegister(Phase1ProgramAddress);
            programNeedsPostRead_=false;
        }else pollProgrammingRegisters(std::chrono::milliseconds(100));
    }catch(const std::exception&){programResult_=ProgrammingObservation::Unverified;}
}
void SpikeUlike::programConfiguration(const std::filesystem::path& directory){
    programChip(spikeulike::generateBitSequence(spikeulike::Configuration::load(directory)));
}
DacPreview SpikeUlike::previewDac(const DacConfig& config)const{
    auto result=waveform(config);
    result.packet=fpga_.previewDacLoad(config.dac,config.channel,result.flags,result.period,result.samples);
    return result;
}
DacPreview SpikeUlike::loadDac(const DacConfig& config){
    auto result=waveform(config);
    result.packet=fpga_.dacLoad(config.dac,config.channel,result.flags,result.period,result.samples);
    return result;
}
Bytes SpikeUlike::controlDac(int dac,DacAction action,Byte channelOrMask){
    const auto packet=controlDacPacket(dac,action,channelOrMask);
    return Bytes(packet.begin()+4,packet.end());
}
Bytes SpikeUlike::controlDacPacket(int dac,DacAction action,Byte channelOrMask){
    Bytes packet;
    switch(action){
    case DacAction::StartMask:packet=fpga_.dacStart(dac,channelOrMask);break;
    case DacAction::StopMask:packet=fpga_.dacStop(dac,channelOrMask);break;
    case DacAction::StopChannel:packet=fpga_.dacStopChannel(dac,channelOrMask);break;
    default:throw std::invalid_argument("Invalid DAC action");
    }
    return packet;
}
namespace {
template<class Operation>
DdrReply recordedDdrOperation(RecordingManager& recording,RecordedDdrEvent event,Operation operation){
    event.requestedNs=unixNanoseconds();
    try{event.reply=operation();}
    catch(const std::exception& e){
        event.observedNs=unixNanoseconds();event.error=e.what();
        recording.noteDdr(event);throw;
    }
    event.observedNs=unixNanoseconds();
    if(event.reply->upload){
        const auto& d=*event.reply->upload;
        event.upload=RecordedDdrUpload{d.period,d.samples,d.crc,d.loop,event.observedNs};
    }
    recording.noteDdr(event);
    return *event.reply;
}
}
DdrReply SpikeUlike::uploadDdrWaveform(int dac,int channel,std::uint32_t period,const std::vector<std::uint16_t>& samples,
                                      bool loop,DdrPlayback::Cancel cancel,DdrPlayback::Progress report){
    RecordedDdrEvent event;event.op=DdrOp::Commit;event.dac=dac;event.argument=channel;
    return recordedDdrOperation(recordings_,std::move(event),[&]{return fpga_.ddrUpload(dac,channel,period,samples,loop,std::move(cancel),std::move(report));});
}
DdrReply SpikeUlike::startDdrWaveforms(int dac,Byte mask){
    RecordedDdrEvent event;event.op=DdrOp::Start;event.dac=dac;event.argument=mask;
    return recordedDdrOperation(recordings_,std::move(event),[&]{return fpga_.ddrStart(dac,mask);});
}
DdrReply SpikeUlike::queryDdrWaveform(int dac,int channel){
    RecordedDdrEvent event;event.op=DdrOp::Query;event.dac=dac;event.argument=channel;
    return recordedDdrOperation(recordings_,std::move(event),[&]{return fpga_.ddrQuery(dac,channel);});
}
DdrReply SpikeUlike::stopDdrWaveforms(int dac,Byte mask){
    RecordedDdrEvent event;event.op=DdrOp::Stop;event.dac=dac;event.argument=mask;
    return recordedDdrOperation(recordings_,std::move(event),[&]{return fpga_.ddrStop(dac,mask);});
}
Byte SpikeUlike::queueAdcConfiguration(int adc,Byte mask,std::uint32_t period,double targetHz){
    if(!std::isfinite(targetHz)||targetHz<0)throw std::invalid_argument("Invalid ADC target rate");
    const auto packet=period?fpga_.adcEnable(adc,mask,period):fpga_.adcEnable(adc,mask);
    recordings_.noteAdcCommand(adc,mask,period,targetHz,unixNanoseconds());
    return packet.back();
}
Byte SpikeUlike::enableAdcPairs(int adc,Byte mask){return queueAdcConfiguration(adc,mask,0,0);}
void SpikeUlike::enableAdcPairs(int adc,Byte mask,std::uint32_t period){
    if(period<AdcMinPeriod)throw std::invalid_argument("Invalid ADC conversion period");
    queueAdcConfiguration(adc,mask,period,0);
}
void SpikeUlike::noteAdcTarget(int adc,double targetHz){
    adcIndex(adc);if(!std::isfinite(targetHz)||targetHz<0)throw std::invalid_argument("Invalid ADC target rate");
    recordings_.noteAdcTarget(adc,targetHz,unixNanoseconds());
}
void SpikeUlike::noteAdcCommandUnknown(int adc){adcIndex(adc);recordings_.noteAdcUnknown(adc,unixNanoseconds());}

void SpikeUlike::readAdcStatus(int adc){
    adcIndex(adc);
    for(auto field:{AdcStatusField::State,AdcStatusField::Period,AdcStatusField::Dropped})
        fpga_.adcReadStatus(adc,field);
}
AdcHardwareStatus SpikeUlike::adcHardwareStatus(int adc,int maxAgeMs)const{
    adcIndex(adc);
    if(!supportsAdcConfiguration())return {};
    return hpu_.adcHardwareStatus(adc,std::chrono::milliseconds(maxAgeMs));
}
CaptureStats SpikeUlike::adcStatistics(int adc)const{return adc_[adcIndex(adc)].stats();}
AdcTimingStats SpikeUlike::adcTiming(int adc,int channel)const{
    channelIndex(channel);
    // Copy under the capture lock; sorting and percentile calculation run
    // outside that lock, on demand, with a fixed memory/time bound.
    return summarizeAdcTiming(recentAdc(adc,channel,AdcTimingSnapshotLimit));
}
std::vector<Sample> SpikeUlike::recentAdc(int adc,int channel,std::size_t count,std::uint64_t baseline)const{return adc_[adcIndex(adc)].recent(channel,count,baseline);}
AdcDisplayWindow SpikeUlike::windowAdc(int adc,int channel,double end,double duration,
                                       double rate,DisplayReduction reduction,std::size_t maxBins,
                                       std::uint64_t baseline)const{
    return adc_[adcIndex(adc)].window(channel,end,duration,rate,reduction,maxBins,baseline);
}
std::vector<Sample> SpikeUlike::fullAdc(int adc,int channel)const{return adc_[adcIndex(adc)].full(channel);}
std::vector<Sample> SpikeUlike::rawAdc(int adc,int channel)const{return adc_[adcIndex(adc)].rawForExport(channel);}
void SpikeUlike::clearAdcHistory(int adc){adc_[adcIndex(adc)].clear();}
void SpikeUlike::clearAdcChannelHistory(int adc,int channel){adc_[adcIndex(adc)].clearChannelHistory(channel);}
void SpikeUlike::clearAdcPlotHistory(int adc){adc_[adcIndex(adc)].clearPlotHistory();}
std::vector<std::uint16_t> SpikeUlike::adcReference(int adc,int ch,Byte mask,const std::vector<Sample>&raw)const{
    if(adc!=3||raw.empty())return {};
    if(ch<1||ch>12||mask>0x3f)throw std::invalid_argument("Invalid ADC reference channel or mask");
    int active=0;for(int i=0;i<6;++i)if(mask&(1u<<i))++active;
    active=std::max(1,active);
    int step=active%64;
    int offset=(ch<=6?(ch-1)*3:(ch-7)*3+16)%64;
    int bestPhase=0;std::uint64_t bestErr=std::numeric_limits<std::uint64_t>::max();
    for(int p=0;p<64;++p){
        std::uint64_t err=0;
        for(std::size_t i=0;i<raw.size();++i){
            int d=int(raw[i].code)-int(Adc3Lut[std::size_t((p+offset+int(i)*step)%64)]);
            err+=std::uint64_t(d*d);
        }
        if(err<bestErr){bestErr=err;bestPhase=p;}
    }
    std::vector<std::uint16_t>model;model.reserve(raw.size());
    for(std::size_t i=0;i<raw.size();++i)
        model.push_back(Adc3Lut[std::size_t((bestPhase+offset+int(i)*step)%64)]);
    return model;
}
void SpikeUlike::resetPaerSession(){
    paerStatus_={};paerSessionSeen_=false;paerPreviouslyVerified_=false;
    paerRecoveryCheck_=false;paerRecovering_=false;paerLossEvents_=0;
    paerManualChanged_.store(false);paerManualObserved_=false;
}
void SpikeUlike::connect(const ConnectionSettings& config){
    requestStopUnifiedRecording("Connection replaced during recording");
    stopIndependentRecordings("Connection replaced during recording");
    paerTimer_.stop();resetPaerSession();
    fpga_.disconnect();snbl_.clear();resetMonitorSession();recordings_.clearHardwareMetadata();
    {std::lock_guard<std::mutex> guard(timestampMutex_);resetTimestampCapture();telemetrySequence_.resetBaseline();}
    timestampLossBaseline_=0;
    fpga_.connect(config);
    if(autoPaer_&&config.transport==Transport::UDP&&config.heartbeat)
        paerStatus_={PaerPhase::Waiting,"Waiting for verified UDP connection"};
    paerTimer_.start();
}
void SpikeUlike::disconnect(){
    requestStopUnifiedRecording("Disconnected during recording");
    stopIndependentRecordings("Disconnected during recording");
    paerTimer_.stop();fpga_.disconnect();snbl_.clear();resetMonitorSession();resetPaerSession();recordings_.clearHardwareMetadata();
}
void SpikeUlike::paerFailed(std::string detail){
    paerStatus_.phase=PaerPhase::Failed;paerStatus_.detail=std::move(detail);
    paerRecoveryCheck_=false;
}
void SpikeUlike::beginPaerApply(){
    if(paerProfile()==PaerProfile::Preserve){beginPaerRead(false);return;}
    activePaerPreset_=paerPresetFor(paerProfile());
    paerRecoveryCheck_=false;
    paerStatus_={PaerPhase::Applying,"Waiting for three AXI write acknowledgements"};
    for(std::size_t i=0;i<activePaerPreset_.size();++i)
        paerBaseline_[i]=hpu_.registerReply(activePaerPreset_[i].address);
    paerDeadline_=std::chrono::steady_clock::now()+std::chrono::seconds(3);
    for(const auto& reg:activePaerPreset_)fpga_.hpuWrite(reg.address,reg.value);
}
void SpikeUlike::beginPaerRead(bool recovery){
    if(recovery)activePaerPreset_=paerPresetFor(paerProfile());
    paerRecoveryCheck_=recovery;
    paerStatus_={PaerPhase::Verifying,recovery?"Checking PAER after connection recovery":"Verifying PAER register readback"};
    for(std::size_t i=0;i<activePaerPreset_.size();++i)
        paerBaseline_[i]=hpu_.registerReply(activePaerPreset_[i].address);
    paerDeadline_=std::chrono::steady_clock::now()+std::chrono::seconds(3);
    for(const auto& reg:activePaerPreset_)fpga_.hpuRead(reg.address);
}
void SpikeUlike::applyPaerVerified(){
    const auto connection=status();
    if(!connection.udp||connection.phase!=ConnectionPhase::Connected)
        throw std::runtime_error("Wait for a verified UDP connection before applying PAER");
    if(paerBusy())throw std::runtime_error("PAER configuration is already in progress");
    paerSessionSeen_=true;paerLossEvents_=connection.health.lossEvents;paerRecovering_=false;
    paerManualChanged_.store(false);paerManualObserved_=false;
    try{beginPaerApply();}catch(const std::exception& e){paerFailed(e.what());throw;}
}
void SpikeUlike::tickPaer(){
    const auto connection=status();
    monitorRecordings(connection);
    tickHardwareMonitor(connection);
    if(connection.health.lossEvents!=timestampLossBaseline_){
        timestampLossBaseline_=connection.health.lossEvents;
        std::lock_guard<std::mutex> guard(timestampMutex_);
        ++timestampDiagnostics_.heartbeatResets;timestampDiagnostics_.lastReason="Heartbeat loss (capture reset)";
        ++timestampDiscontinuities_;resetTimestampCapture();snbl_.clear();telemetrySequence_.resetBaseline();recordings_.clearHardwareMetadata();
    }
    // Never queue an automatic write on an unverified socket or TCP.
    const bool ready=connection.udp&&connection.phase==ConnectionPhase::Connected;
    const bool manual=paerManualChanged_.load();
    if(manual&&!paerManualObserved_){
        paerManualObserved_=true;
        paerStatus_={PaerPhase::Custom,"Manual PAER register write; automatic recovery will not overwrite it"};
        paerRecoveryCheck_=false;
    }
    if(!ready){
        if(paerSessionSeen_&&connection.requested){
            paerRecovering_=true;
            paerStatus_={PaerPhase::Waiting,"Connection not verified; PAER state unknown"};
        }else if(!connection.requested){
            paerStatus_={};
        }else if(connection.phase==ConnectionPhase::Error){
            paerFailed("Connection error; PAER was not configured");
        }
        return;
    }
    try{
        if(!paerSessionSeen_){
            paerSessionSeen_=true;paerLossEvents_=connection.health.lossEvents;
            if(autoPaer_&&!manual)beginPaerApply();
            else if(!manual)paerStatus_={PaerPhase::Idle,"Automatic PAER configuration off; use Reapply"};
        }else if(paerRecovering_||connection.health.lossEvents!=paerLossEvents_){
            paerRecovering_=false;paerLossEvents_=connection.health.lossEvents;
            if(autoPaer_||paerPreviouslyVerified_||manual)beginPaerRead(true);
            else paerStatus_={PaerPhase::Idle,"Automatic PAER configuration off; use Reapply"};
        }
        if(!paerBusy())return;
        if(std::chrono::steady_clock::now()>=paerDeadline_){
            paerFailed(paerStatus_.phase==PaerPhase::Applying?
                "Timed out waiting for AXI write acknowledgements; use Reapply":
                "Timed out waiting for fresh register readback; use Reapply");return;
        }
        bool complete=true,match=true;
        for(std::size_t i=0;i<activePaerPreset_.size();++i){
            const auto& reg=activePaerPreset_[i];
            const auto reply=hpu_.registerReply(reg.address);
            if(paerStatus_.phase==PaerPhase::Applying){
                if(reply.writes==paerBaseline_[i].writes){complete=false;continue;}
                if(reply.writeAxi!=0){paerFailed("PAER AXI write failed; inspect registers and use Reapply");return;}
            }else{
                if(reply.reads==paerBaseline_[i].reads){complete=false;continue;}
                paerStatus_.read[i]=true;paerStatus_.values[i]=reply.value;paerStatus_.axi[i]=reply.readAxi;
                if(reply.readAxi!=0){paerFailed("PAER AXI read failed; inspect registers and use Reapply");return;}
                match=match&&reply.value==reg.value;
            }
        }
        if(!complete)return;
        if(paerStatus_.phase==PaerPhase::Applying){beginPaerRead(false);return;}
        if(paerProfile()==PaerProfile::Preserve){
            paerPreviouslyVerified_=false;paerStatus_.phase=PaerPhase::Custom;
            paerStatus_.detail="Existing FPGA PAER registers read; no preset written";
        }else if(match){
            paerPreviouslyVerified_=true;paerStatus_.phase=PaerPhase::Configured;
            paerStatus_.detail="All three PAER registers verified";
        }else if(paerRecoveryCheck_&&autoPaer_&&paerPreviouslyVerified_&&!paerManualChanged_.load()){
            // A prior verified preset changed during loss. Restore only when
            // this session has not made manual PAER writes. A heartbeat is
            // not a boot ID, so external edits cannot be distinguished from reset.
            beginPaerApply();
        }else{
            paerStatus_.phase=PaerPhase::Custom;
            paerStatus_.detail="PAER differs from preset; use Reapply to restore it";
        }
        paerRecoveryCheck_=false;
    }catch(const std::exception& e){paerFailed(e.what());}
}
void SpikeUlike::writeHpuRegister(Byte address,std::uint32_t value,Byte strobe){
    // Mark custom before queuing to prevent recovery writes racing the user.
    for(const auto& reg:PaerPreset)if(reg.address==address)paerManualChanged_.store(true);
    fpga_.hpuWrite(address,value,strobe);
}
void SpikeUlike::configurePaer(){
    // Explicit command-only API. Preserve never writes any PAER registers.
    if(paerProfile()==PaerProfile::Preserve){for(const auto& reg:PaerPreset)readHpuRegister(reg.address);return;}
    for(const auto& reg:paerPresetFor(paerProfile()))writeHpuRegister(reg.address,reg.value);
}
void SpikeUlike::syncRegisterPollSession(const ConnectionStatus& connection){
    if(connection.health.lossEvents!=registerPollLossBaseline_){
        registerPoll_.reset();registerPollLossBaseline_=connection.health.lossEvents;
    }
}
void SpikeUlike::readHpuRegister(Byte address){
    syncRegisterPollSession(status());
    registerPoll_.readNow(address,RegisterPollScheduler::Clock::now(),[this](Byte a){fpga_.hpuRead(a);});
}
bool SpikeUlike::pollHpuRegister(Byte address,std::chrono::milliseconds interval){
    const auto connection=status();
    syncRegisterPollSession(connection);
    if(!connection.udp||connection.phase!=ConnectionPhase::Connected||paerBusy())return false;
    return registerPoll_.poll(address,interval,RegisterPollScheduler::Clock::now(),[this](Byte a){fpga_.hpuRead(a);});
}
void SpikeUlike::pollProgrammingRegisters(std::chrono::milliseconds interval){
    const auto connection=status();
    syncRegisterPollSession(connection);
    if(!connection.udp||connection.phase!=ConnectionPhase::Connected||paerBusy())return;
    const auto now=RegisterPollScheduler::Clock::now();
    // Count must precede status: the latch verifier compares receipt times.
    // If either register needs refreshing, issue the ordered pair together.
    if(registerPoll_.due(Phase1CountAddress,interval,now)||registerPoll_.due(Phase1ProgramAddress,interval,now)){
        readHpuRegister(Phase1CountAddress);readHpuRegister(Phase1ProgramAddress);
    }
}
void SpikeUlike::readProjectRegisters(){for(auto a:HpuPollRegisters)readHpuRegister(Byte(a));}
void SpikeUlike::readAllRegisters(){for(auto r:HpuRegisters)readHpuRegister(Byte(r.addr));}
void SpikeUlike::setHpuPolling(bool enabled,int intervalMs){
    if(intervalMs<100||intervalMs>60000)throw std::invalid_argument("Invalid HPU polling interval");
    if(enabled)poll_.start(intervalMs);else poll_.stop();
}
void SpikeUlike::setPaerProfileOverride(PaerProfile profile){
    if(status().requested)throw std::runtime_error("Disconnect before changing PAER profile");
    profileOverride_=profile==PaerProfile::Unknown?PaerProfile::Phase1:profile;
}
void SpikeUlike::resetMonitorSession(){
    hpu_.clearHardwareMonitor();
    detectedProfile_=PaerProfile::Unknown;monitorLinkReady_=false;monitorManualPending_=false;monitorProbeSent_=false;
    monitorIdReads_=hpu_.registerReply(Phase1IdAddress).reads;
    registerPoll_.reset();registerPollLossBaseline_=status().health.lossEvents;
    monitorManualDeadline_={};
    std::lock_guard<std::mutex> guard(programObservationMutex_);programBaseline_.reset();
    if(!pendingProgram_.empty())programResult_=ProgrammingObservation::PreparationFailed;
    else if(programResult_==ProgrammingObservation::Waiting||programResult_==ProgrammingObservation::LatchObserved)
        programResult_=ProgrammingObservation::Unverified;
    else programResult_=ProgrammingObservation::Unknown;
    pendingProgram_.clear();programNeedsPostRead_=false;
}
Phase1HardwareMonitor SpikeUlike::hardwareMonitor(int maxAgeMs)const{
    const auto connection=status();
    if(!connection.udp||connection.phase!=ConnectionPhase::Connected)return {};
    return hpu_.hardwareMonitor(std::chrono::milliseconds(maxAgeMs));
}
void SpikeUlike::setProgrammingMonitorVisible(bool visible){
    programmingMonitorVisible_=visible;
}
void SpikeUlike::readMonitorData(bool force){
    if(force){
        readHpuRegister(Phase1DebugAddress);readHpuRegister(Phase1DacAddress);
        readHpuRegister(Phase1CountAddress);readHpuRegister(Phase1ProgramAddress);
    }else{
        const auto interval=std::chrono::milliseconds(poll_.interval());
        pollHpuRegister(Phase1DebugAddress,interval);pollHpuRegister(Phase1DacAddress,interval);
        pollProgrammingRegisters(interval);
    }
}
void SpikeUlike::readHardwareMonitor(){
    const auto connection=status();
    if(!connection.udp||connection.phase!=ConnectionPhase::Connected||paerBusy())
        throw std::runtime_error("Wait for verified UDP and idle PAER configuration");
    monitorManualPending_=true;monitorManualIdBaseline_=hpu_.registerReply(Phase1IdAddress).reads;
    readHpuRegister(Phase1IdAddress);
    monitorProbeSent_=true;monitorManualDeadline_=std::chrono::steady_clock::now()+std::chrono::seconds(5);
}
void SpikeUlike::tickHardwareMonitor(const ConnectionStatus& connection){
    const bool ready=connection.udp&&connection.phase==ConnectionPhase::Connected;
    if(!ready||connection.health.lossEvents!=monitorLossEvents_){
        if(monitorLinkReady_||connection.health.lossEvents!=monitorLossEvents_){
            resetMonitorSession();
            if(paerBusy()){paerRecovering_=true;paerStatus_={PaerPhase::Waiting,"Connection changed; PAER state unknown"};}
        }
        monitorLossEvents_=connection.health.lossEvents;
        if(!ready)return;
    }
    monitorLinkReady_=true;
    const auto now=std::chrono::steady_clock::now();
    const auto reply=hpu_.registerReply(Phase1IdAddress);
    if(reply.reads!=monitorIdReads_){
        monitorIdReads_=reply.reads;
        detectedProfile_=reply.readAxi!=0?PaerProfile::Unknown:
            reply.value==Phase1MonitorId?PaerProfile::Phase1:
            reply.value==0xbab0bab0u?PaerProfile::Legacy:PaerProfile::Unknown;
    }
    if(paerBusy())return;
    try{
        if(monitorManualPending_&&reply.reads!=monitorManualIdBaseline_){
            monitorManualPending_=false;
            if(detectedProfile_==PaerProfile::Phase1)readMonitorData(true);
        }
        // A manual refresh is a one-shot operation even if the board does not reply.
        if(monitorManualPending_&&now>=monitorManualDeadline_)monitorManualPending_=false;
        if((!monitorProbeSent_&&(detectHardware_||autoPaer_))||poll_.isActive()||programmingMonitorVisible_){
            pollHpuRegister(Phase1IdAddress,std::chrono::seconds(5));monitorProbeSent_=true;
        }
        tickVerifiedProgramming();
        // The active verifier takes priority; otherwise the dashboard and
        // Auto status share the same per-register request history.
        if(programmingMonitorVisible_&&detectedProfile_==PaerProfile::Phase1){
            const auto observation=programmingObservation();
            if(observation!=ProgrammingObservation::Preparing&&observation!=ProgrammingObservation::Waiting&&
               observation!=ProgrammingObservation::LatchObserved){
                pollProgrammingRegisters(std::chrono::milliseconds(500));
            }
        }
    }catch(const std::exception&){/* Link may change while commands are queued. */}
}
void SpikeUlike::pollHpu(){
    const auto connection=status();
    if(!connection.udp||connection.phase!=ConnectionPhase::Connected||paerBusy())return;
    try{
        if(detectedProfile_==PaerProfile::Phase1)readMonitorData(false);
        pollHpuRegister(Byte(HpuPollRegisters[pollIndex_++%HpuPollRegisters.size()]),std::chrono::milliseconds(poll_.interval()));
    }catch(const std::exception&){/* Connection can change while polling; retry on next tick. */}
}
} // namespace xu5
