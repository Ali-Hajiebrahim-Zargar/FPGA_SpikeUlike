#pragma once
#include "dac_controller.hpp"
#include "programming_bits.hpp"
#include "recording_metadata_json.hpp"
#include <QtCore/QCryptographicHash>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonArray>
#include <QtCore/QSaveFile>
#include <chrono>
#include <functional>
#include <utility>

namespace xu5 {
// Application-thread orchestration only. The existing network and recording
// workers own sample processing. DAC readbacks are host-observed, not edge timestamps.
struct ExperimentPlan {
    std::string bits;
    bool program=true;
    DacConfig dac;
    RecordingSelection selection;
    std::filesystem::path path;
    int settleMs=1000,preMs=500,stimMs=5000,postMs=500;
    QJsonObject chipConfiguration,requestedProtocol;
    std::array<double,4> adcFullScale{};
};
enum class ExperimentPhase {
    Idle, Checking, Programming, Stabilizing, Arming, Acquisition,
    Baseline, Starting, Stimulating, Stopping, Recovery, Finalizing,
    Completed, Failed
};
class ExperimentController {
    using Clock=std::chrono::steady_clock;
    using Ms=std::chrono::milliseconds;
    SpikeUlike& system_;
    DacController& dac_;
    ExperimentPlan plan_;
    std::function<void()> openRecording_;
    ExperimentPhase phase_=ExperimentPhase::Idle;
    Clock::time_point origin_,deadline_,requested_,startDeadline_;
    std::uint64_t lossBaseline_=0;
    DacController::Command command_;
    bool recording_=false,mayBeActive_=false,programmed_=false;
    bool startObserved_=false,stopObserved_=false;
    unsigned stopAttempts_=0;
    std::string error_;
    QJsonObject markers_;
    Byte mask()const{return Byte(1u<<plan_.dac.channel);}
    std::uint32_t monitorMask()const{return std::uint32_t(mask())<<(8*(plan_.dac.dac-1));}
    bool connected()const{
        const auto c=system_.status();
        return c.udp&&c.phase==ConnectionPhase::Connected&&c.health.lossEvents==lossBaseline_;
    }
    void enter(ExperimentPhase p,int ms){phase_=p;deadline_=Clock::now()+Ms(ms);}
    void mark(const char* name){
        QJsonObject marker{
            {"host_elapsed_s",std::chrono::duration<double>(Clock::now()-origin_).count()},
            {"host_ns",recordingjson::exact(unixNanoseconds())},
            {"latest_received_fpga_time_s",system_.latestFpgaTime()}};
        const auto reference=system_.sharedClockReference();
        marker["fpga_clock_epoch_id"]=QString::fromStdString(reference.epoch);
        marker["latest_shared_telemetry"]=reference.latest?QJsonValue(recordingjson::timePoint(*reference.latest)):recordingjson::null();
        markers_[QString::fromLatin1(name)]=marker;
    }
    void pollDac(){dac_.pollActivity(Ms(50));}
    bool freshDac(std::uint32_t& value){
        const auto active=dac_.freshActivity(requested_);
        if(!active)return false;
        value=*active;return true;
    }
    bool echo(const char* label){
        const bool seen=command_.echoed.has_value();
        const auto result=dac_.observeEcho(command_);
        if(result==DacController::Echo::Received){
            if(!seen){mark(label);requested_=Clock::now();dac_.resetPoll();}
            return true;
        }
        if(result==DacController::Echo::Failed)
            throw std::runtime_error("DAC command failed or timed out");
        return false;
    }
    void arm(){
        command_=dac_.load(plan_.dac);
        mark("dac_load_queued");enter(ExperimentPhase::Arming,1500);
    }
    void startDac(){
        mayBeActive_=true;
        command_=dac_.start(plan_.dac.dac,mask());
        requested_=command_.requested;
        startDeadline_=requested_+Ms(plan_.stimMs);
        mark("dac_start_queued");enter(ExperimentPhase::Starting,1000);
    }
    void stopDac(){
        ++stopAttempts_;
        command_=dac_.stop(plan_.dac.dac,mask());
        requested_=command_.requested;
        mark(stopAttempts_==1?"dac_stop_queued":"dac_stop_retry_queued");
        enter(ExperimentPhase::Stopping,1500);
    }
    void save(const char* status){
        auto path=plan_.path;path+=".experiment.json";
        const auto bits=QByteArray::fromStdString(plan_.bits);
        QJsonObject dac{{"id",plan_.dac.dac},{"channel",plan_.dac.channel},
            {"waveform",int(plan_.dac.waveform)},{"frequency_hz",plan_.dac.frequencyHz},
            {"amplitude_v",plan_.dac.amplitudeV},{"offset_v",plan_.dac.offsetV},{"samples",plan_.dac.samples},
            {"full_scale_v",plan_.dac.fullScaleV},{"clock_hz",plan_.dac.clockHz},
            {"duty_pct",plan_.dac.dutyPct},{"arm_only",true},{"reset_phase",true}};
        QJsonObject root{{"status",status},{"error",QString::fromStdString(error_)},
            {"timing_source","host monotonic clock; host_ns is computer system clock; latest_shared_telemetry is a received FPGA reference, not a DAC edge"},
            {"programming_enabled",plan_.program},{"programming_marker_matched",programmed_},
            {"programming_bits",QString::fromLatin1(bits)},
            {"programming_sha256",QString::fromLatin1(QCryptographicHash::hash(bits,QCryptographicHash::Sha256).toHex())},
            {"settle_ms",plan_.settleMs},{"pre_ms",plan_.preMs},{"stim_ms",plan_.stimMs},{"post_ms",plan_.postMs},
            {"dac",dac},{"dac_active_observed",startObserved_},{"dac_inactive_observed",stopObserved_},
            {"dac_state_unknown",mayBeActive_},{"markers",markers_}};
        QJsonArray adcMasks,aerAddresses,scale;
        for(int i=0;i<4;++i){adcMasks.append(int(plan_.selection.adcChannels[i]));scale.append(plan_.adcFullScale[i]);}
        for(int i=0;i<AerAddressCount;++i)if(plan_.selection.aerAddresses.test(std::size_t(i)))aerAddresses.append(i);
        root["acquisition"]=QJsonObject{{"adc_channel_masks",adcMasks},{"aer_addresses",aerAddresses},{"adc_full_scale_v",scale}};
        if(!plan_.requestedProtocol.isEmpty())root["requested_protocol"]=plan_.requestedProtocol;
        if(plan_.program&&!plan_.chipConfiguration.isEmpty())root["chip_configuration"]=plan_.chipConfiguration;
        if(!plan_.program){root.remove("programming_bits");root.remove("programming_sha256");}
        QSaveFile file(QString::fromUtf8(path.u8string().c_str()));
        const auto json=QJsonDocument(root).toJson();
        if(!file.open(QIODevice::WriteOnly)||file.write(json)!=json.size()||!file.commit())
            throw std::runtime_error("Cannot save experiment metadata");
    }
    void complete(){
        try{save(error_.empty()?"completed":"incomplete");}
        catch(const std::exception& e){if(!error_.empty())error_+="; ";error_+=e.what();}
        phase_=error_.empty()?ExperimentPhase::Completed:ExperimentPhase::Failed;
    }
    void finish(){
        if(recording_){system_.requestStopUnifiedRecording(error_);enter(ExperimentPhase::Finalizing,0);}
        else complete();
    }
    void fail(std::string reason){
        if(error_.empty())error_=std::move(reason);
        if(mayBeActive_&&connected()&&stopAttempts_<2){
            try{stopDac();return;}catch(const std::exception& e){error_+="; ";error_+=e.what();}
        }
        if(mayBeActive_)error_+="; DAC state unknown: stop manually or reset hardware";
        finish();
    }
public:
    ExperimentController(SpikeUlike& system,DacController& dac,ExperimentPlan plan,std::function<void()> openRecording)
        :system_(system),dac_(dac),plan_(std::move(plan)),openRecording_(std::move(openRecording)){}
    ExperimentPhase phase()const{return phase_;}
    const std::string& error()const{return error_;}
    bool done()const{return phase_==ExperimentPhase::Completed||phase_==ExperimentPhase::Failed;}
    const char* label()const{
        switch(phase_){
        case ExperimentPhase::Idle:return "Idle";
        case ExperimentPhase::Checking:return "Checking DAC outputs are inactive";
        case ExperimentPhase::Programming:return "Programming chip and verifying latch/marker";
        case ExperimentPhase::Stabilizing:return "Chip stabilization";
        case ExperimentPhase::Arming:return "Loading armed DAC waveform";
        case ExperimentPhase::Acquisition:return "Waiting for selected ADC samples";
        case ExperimentPhase::Baseline:return "Recording baseline";
        case ExperimentPhase::Starting:return "Waiting for DAC activation";
        case ExperimentPhase::Stimulating:return "Stimulating and recording";
        case ExperimentPhase::Stopping:return "Waiting for DAC deactivation";
        case ExperimentPhase::Recovery:return "Recording recovery";
        case ExperimentPhase::Finalizing:return "Finalizing recording";
        case ExperimentPhase::Completed:return "Experiment saved";
        case ExperimentPhase::Failed:return "Experiment incomplete";
        }
        return "";
    }
    void start(){
        if(phase_!=ExperimentPhase::Idle)throw std::logic_error("Experiment already started");
        plan_.selection.validate();
        if(plan_.program)(void)packProgrammingBits(plan_.bits);
        if(plan_.settleMs<0||plan_.preMs<0||plan_.stimMs<100||plan_.postMs<100)
            throw std::invalid_argument("Stimulation and recovery must be at least 100 ms");
        plan_.dac.autoStart=false;plan_.dac.armOnly=true;plan_.dac.resetPhase=true;
        (void)system_.previewDac(plan_.dac);
        const auto s=system_.unifiedRecordingStatus();
        if(s.phase==UnifiedRecordingPhase::Recording||s.phase==UnifiedRecordingPhase::Finalizing)
            throw std::runtime_error("Stop existing recording first");
        const auto observation=system_.programmingObservation();
        if(observation==ProgrammingObservation::Preparing||observation==ProgrammingObservation::Waiting||
           observation==ProgrammingObservation::LatchObserved)
            throw std::runtime_error("Wait for existing programming to finish");
        dac_.syncSession();
        if(dac_.busy())throw std::runtime_error("Wait for DAC commands to finish");
        const auto c=system_.status();lossBaseline_=c.health.lossEvents;
        if(!connected()||!dac_.ready())throw std::runtime_error("Verified UDP connection required");
        auto metadata=plan_.path;metadata+=".json";
        auto experiment=plan_.path;experiment+=".experiment.json";
        if(std::filesystem::exists(plan_.path)||std::filesystem::exists(metadata)||std::filesystem::exists(experiment))
            throw std::runtime_error("Experiment output already exists");
        origin_=Clock::now();save("preparing");
        requested_=Clock::now();dac_.resetPoll();enter(ExperimentPhase::Checking,3000);
        try{dac_.probe();pollDac();}
        catch(const std::exception& e){fail(e.what());}
    }
    void cancel(){
        if(done()||phase_==ExperimentPhase::Idle||phase_==ExperimentPhase::Finalizing)return;
        if(phase_==ExperimentPhase::Stopping||phase_==ExperimentPhase::Programming){
            if(error_.empty())error_="Canceled by user";return;
        }
        // Keep the full recovery interval even if the user requests abort there.
        if(phase_==ExperimentPhase::Recovery){if(error_.empty())error_="Canceled by user";return;}
        fail("Canceled by user");
    }
    void tick(){
        if(done()||phase_==ExperimentPhase::Idle)return;
        try{
            const auto now=Clock::now();
            if(phase_==ExperimentPhase::Finalizing){
                const auto s=system_.unifiedRecordingStatus();
                if(s.phase==UnifiedRecordingPhase::Finalizing||s.phase==UnifiedRecordingPhase::Recording)return;
                if(s.phase!=UnifiedRecordingPhase::Completed&&error_.empty())error_="Recording incomplete";
                complete();return;
            }
            if(!connected()){fail("Verified FPGA connection lost");return;}
            if(recording_&&phase_!=ExperimentPhase::Stopping&&
               system_.unifiedRecordingStatus().phase!=UnifiedRecordingPhase::Recording){
                fail("Recording stopped unexpectedly");return;
            }
            std::uint32_t dac=0;
            switch(phase_){
            case ExperimentPhase::Checking:
                pollDac();
                if(freshDac(dac)){
                    if(dac!=0){fail("Stop all manually active DAC channels before starting an experiment");return;}
                    if(plan_.program){
                        system_.programChipVerified(plan_.bits);mark("programming_requested");
                        enter(ExperimentPhase::Programming,15000);
                    }else arm();
                }else if(now>=deadline_)fail("Phase 1 DAC monitor unavailable");
                break;
            case ExperimentPhase::Programming:{
                const auto p=system_.programmingObservation();
                if(p==ProgrammingObservation::MarkerMatched){
                    programmed_=true;mark("programming_marker_matched");
                    if(!error_.empty())finish();else enter(ExperimentPhase::Stabilizing,plan_.settleMs);
                }else if(p==ProgrammingObservation::MarkerFailed||p==ProgrammingObservation::Ambiguous||
                         p==ProgrammingObservation::Unverified||p==ProgrammingObservation::PreparationFailed||
                         now>=deadline_)fail("Programming could not be verified");
                break;}
            case ExperimentPhase::Stabilizing:if(now>=deadline_)arm();break;
            case ExperimentPhase::Arming:
                if(echo("dac_load_echo")){
                    recording_=true;openRecording_();mark("recording_opened");
                    enter(ExperimentPhase::Acquisition,3000);
                }else if(now>=deadline_)fail("Missing DAC load echo");
                break;
            case ExperimentPhase::Acquisition:{
                const auto s=system_.unifiedRecordingStatus();bool ready=true;
                for(std::size_t a=0;a<4;++a)for(std::size_t ch=0;ch<12;++ch)
                    if((plan_.selection.adcChannels[a]&(1u<<ch))&&!s.adcAccepted[a][ch])ready=false;
                if(ready){mark("baseline_started");enter(ExperimentPhase::Baseline,plan_.preMs);}
                else if(now>=deadline_)fail("Not all selected ADC channels are recording");
                break;}
            case ExperimentPhase::Baseline:if(now>=deadline_)startDac();break;
            case ExperimentPhase::Starting:
                if(echo("dac_start_echo")){
                    pollDac();
                    if(freshDac(dac)&&(dac&monitorMask())==monitorMask()){
                        startObserved_=true;mark("dac_active_observed");phase_=ExperimentPhase::Stimulating;
                    }
                }
                if(now>=startDeadline_||now>=deadline_){
                    if(!startObserved_)fail("DAC activation not verified before deadline");
                    else if(now>=startDeadline_)stopDac();
                }
                break;
            case ExperimentPhase::Stimulating:if(now>=startDeadline_)stopDac();break;
            case ExperimentPhase::Stopping:
                if(echo("dac_stop_echo")){
                    pollDac();
                    if(freshDac(dac)&&(dac&monitorMask())==0){
                        mayBeActive_=false;stopObserved_=true;mark("dac_inactive_observed");
                        if(recording_&&system_.unifiedRecordingStatus().phase==UnifiedRecordingPhase::Recording)
                            enter(ExperimentPhase::Recovery,plan_.postMs);
                        else finish();
                        break;
                    }
                }
                if(now>=deadline_)fail("DAC deactivation not verified");
                break;
            case ExperimentPhase::Recovery:if(now>=deadline_)finish();break;
            default:break;
            }
        }catch(const std::exception& e){fail(e.what());}
    }
    void shutdown(){
        if(done()||phase_==ExperimentPhase::Idle)return;
        if(mayBeActive_&&connected())try{(void)dac_.stop(plan_.dac.dac,mask());}catch(...){}
        if(error_.empty())error_="Application closed before experiment completion";
        if(mayBeActive_)error_+="; DAC state unknown";
        if(recording_)try{system_.requestStopUnifiedRecording(error_);system_.stopUnifiedRecording();}catch(...){}
        complete();
    }
};
} // namespace xu5
