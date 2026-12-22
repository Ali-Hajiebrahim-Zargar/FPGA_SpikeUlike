#pragma once
#include "spikeulike.hpp"
#include "ddr_samples.hpp"
#include <chrono>
#include <deque>
#include <optional>
#include <string>
#include <stdexcept>
#include <utility>
#include <vector>
#include <future>
#include <memory>
#include <atomic>

namespace xu5 {
// Application-thread DAC operations. One instance per frontend/session;
// the experiment borrows that instance while manual control is suspended.
// Echo confirms firmware receipt; activity confirms scheduler state only.
class DacController {
public:
    using Clock=std::chrono::steady_clock;
    using Ms=std::chrono::milliseconds;
    enum class Echo { Pending, Received, Failed };
    struct Command {
        Bytes packet;
        Clock::time_point requested{};
        std::optional<Clock::time_point> echoed;
        std::optional<DacConfig> remember;
        std::uint64_t epoch=0;
    };
    struct State {
        std::array<std::optional<DacConfig>,32> loaded{};
        std::array<std::optional<DdrUploadInfo>,32> ddrUploads{};
        std::array<std::optional<DdrReply>,32> ddrStatus{};
        std::uint32_t acknowledged=0,starting=0,stopping=0,startUnconfirmed=0,stopUnconfirmed=0;
        bool ready=false,batchFailed=false;
        std::string message;
        std::uint64_t revision=0;
    };
    using DdrSource=std::function<std::vector<std::uint16_t>(DdrPlayback::Cancel)>;
    using PreparedDdrSource=std::function<PreparedDdrSamples(DdrPlayback::Cancel)>;
    using SharedDdrSource=std::function<std::shared_ptr<const PreparedDdrSamples>(DdrPlayback::Cancel)>;
    struct DdrProgress {bool upload=false,cancelRequested=false;std::uint32_t received=0,total=0;};
private:
    struct Job {DacConfig config; Byte mask=0; bool load=false;};
    SpikeUlike& system_;
    State state_;
    std::deque<Job> jobs_;
    std::optional<Command> pending_;
    Clock::time_point deadline_{},startAt_{},stopAt_{};
    bool forceActivity_=false;
    std::uint64_t lossBaseline_=0,epoch_=0;
    std::vector<std::string> log_;
    struct AsyncProgress {
        std::atomic<bool> cancel{false};
        std::atomic<std::uint32_t> received{0},total{0};
    };
    struct DdrBatchResult {std::vector<DdrReply> replies;std::string error;};
    std::future<DdrBatchResult> ddrJob_;
    std::shared_ptr<AsyncProgress> ddrProgress_;
    std::uint64_t ddrJobEpoch_=0;
    bool ddrUploading_=false;
    void applyDdrReply(const DdrReply& r){
        const unsigned base=8u*(r.dac-1);
        if(r.op==DdrOp::Commit&&r.upload&&r.argument<8){
            state_.ddrUploads[base+r.argument]=r.upload;
            state_.ddrStatus[base+r.argument].reset();
        }else if(r.op==DdrOp::Query&&r.argument<8){
            state_.ddrStatus[base+r.argument]=r;
            if(r.ddr())invalidate(std::uint32_t(1)<<(base+r.argument));
        }
    }
    template<class Work> void beginDdrJob(bool upload,const char* label,Work work,bool stopping=false){
        syncSession();requireReady();
        if(!system_.supportsDdrPlayback())throw std::runtime_error("DDR playback requires Phase 2 V4 telemetry");
        if(ddrBusy()||(!stopping&&busy()))throw std::runtime_error("Wait for DAC commands to finish");
        auto progress=std::make_shared<AsyncProgress>();
        auto* system=&system_;
        const auto loss=lossBaseline_;
        auto future=std::async(std::launch::async,[system,progress,loss,work=std::move(work)]() mutable {
            DdrBatchResult result;
            const auto check=[&]{
                const auto c=system->status();
                if(progress->cancel.load())throw std::runtime_error("DDR operation canceled");
                if(!c.udp||c.phase!=ConnectionPhase::Connected||c.health.lossEvents!=loss)
                    throw std::runtime_error("DDR connection changed; hardware state unknown");
            };
            try{check();work(*system,*progress,check,result);}
            catch(const std::exception& e){if(!result.error.empty())result.error+="; ";result.error+=e.what();}
            return result;
        });
        ddrJobEpoch_=epoch_;ddrUploading_=upload;ddrProgress_=std::move(progress);ddrJob_=std::move(future);
        message(label);
    }
    void finishDdrJob(){
        if(!ddrBusy()||ddrJob_.wait_for(Ms(0))!=std::future_status::ready)return;
        DdrBatchResult result;
        try{result=ddrJob_.get();}catch(const std::exception& e){result.error=e.what();}
        ddrProgress_.reset();ddrUploading_=false;
        if(ddrJobEpoch_!=epoch_||!ready()){
            message("DDR connection changed; no commands replayed. Inspect hardware and use coordinated STOP if needed.");
            return;
        }
        for(const auto& r:result.replies){
            applyDdrReply(r);
            log("DAC"+std::to_string(r.dac)+" DDR opcode "+std::to_string(Byte(r.op))+" acknowledged");
        }
        resetPoll();
        if(!result.error.empty())message(result.error+" | "+std::to_string(result.replies.size())+" command(s) confirmed. Inspect status and stop explicitly if needed.");
        else if(result.replies.empty())message("DDR operation completed");
        else switch(result.replies.back().op){
            case DdrOp::Commit:message("DDR upload verified and armed. Start selected outputs when ready.");break;
            case DdrOp::Start:message("DDR grouped START acknowledged. Query channel for actual playback status.");break;
            case DdrOp::Stop:message("Coordinated DDR STOP acknowledged; selected reservations released.");break;
            default:message("DDR channel status received.");break;
        }
    }
    static unsigned count(std::uint32_t n){unsigned k=0;while(n){k+=n&1u;n>>=1;}return k;}
    static Byte chipMask(std::uint32_t mask,unsigned d){return Byte((mask>>(8*d))&0xffu);}
    static std::uint32_t groupMask(int dac,Byte mask){
        if(dac<1||dac>4||!mask)throw std::invalid_argument("Invalid DAC output mask");
        return std::uint32_t(mask)<<(8*(dac-1));
    }
    static std::uint32_t outputBit(const DacConfig& c){
        if(c.channel<0||c.channel>7)throw std::invalid_argument("Invalid DAC channel");
        return groupMask(c.dac,Byte(1u<<c.channel));
    }
    void changed(){++state_.revision;}
    void message(std::string s){state_.message=std::move(s);changed();}
    void log(std::string s){
        if(log_.size()>=128)log_.erase(log_.begin());
        log_.push_back(std::move(s));
    }
    void requireReady(){
        if(!ready())throw std::runtime_error("Verified UDP connection required");
    }
    void queueStarts(std::uint32_t mask){
        for(unsigned d=0;d<4;++d)if(const auto ch=chipMask(mask,d)){
            DacConfig config;config.dac=int(d+1);jobs_.push_back({config,ch,false});
        }
    }
public:
    explicit DacController(SpikeUlike& system):system_(system){}
    ~DacController(){cancelDdrJob();if(ddrJob_.valid())ddrJob_.wait();}
    const State& state()const{return state_;}
    bool queued()const{return !jobs_.empty();}
    bool ddrBusy()const{return ddrJob_.valid();}
    bool busy()const{return ddrBusy()||queued()||state_.starting||state_.stopping;}
    void cancelDdrJob(){if(ddrProgress_)ddrProgress_->cancel.store(true);}
    DdrProgress ddrProgress()const{
        if(!ddrProgress_)return {};
        return {ddrUploading_,ddrProgress_->cancel.load(),ddrProgress_->received.load(),ddrProgress_->total.load()};
    }
    bool ready()const{
        const auto c=system_.status();
        return state_.ready&&c.udp&&c.phase==ConnectionPhase::Connected&&c.health.lossEvents==lossBaseline_;
    }
    std::vector<std::string> drainLog(){auto out=std::move(log_);log_.clear();return out;}
    void resetSession(){
        const bool interrupted=busy();
        cancelDdrJob();jobs_.clear();pending_.reset();++epoch_;
        state_.ddrUploads={};state_.ddrStatus={};
        state_.acknowledged=state_.starting=state_.stopping=state_.startUnconfirmed=state_.stopUnconfirmed=0;
        state_.ready=false;state_.batchFailed=false;forceActivity_=false;
        message(interrupted?
            "Connection changed; DAC commands interrupted. Hardware state unknown. Stop manually if needed.":
            "Connection changed; remembered settings retained, but all waveforms require reloading before START.");
    }
    void syncSession(){
        const auto c=system_.status();
        const bool connected=c.udp&&c.phase==ConnectionPhase::Connected;
        if(state_.ready&&(!connected||c.health.lossEvents!=lossBaseline_))resetSession();
        if(connected&&!state_.ready){
            state_.ready=true;lossBaseline_=c.health.lossEvents;forceActivity_=false;changed();
        }
    }
    void invalidate(std::uint32_t mask){state_.acknowledged&=~mask;changed();}
    Phase1HardwareMonitor activity()const{return ready()?system_.hardwareMonitor(1000):Phase1HardwareMonitor{};}
    std::optional<std::uint32_t> freshActivity(Clock::time_point since)const{
        const auto m=activity();
        if(!m.supported||!m.dac||!m.dacReceived||*m.dacReceived<since)return {};
        return m.dac;
    }
    // A verification boundary forces the next activity read even if
    // another consumer has just polled the register.
    void resetPoll(){forceActivity_=true;}
    void probe(){requireReady();system_.readHpuRegister(Phase1IdAddress);}
    void pollActivity(Ms interval,bool identify=false){
        if(!ready())return;
        if(identify)system_.pollHpuRegister(Phase1IdAddress,std::chrono::seconds(5));
        if(!identify||system_.detectedPaerProfile()!=PaerProfile::Legacy){
            if(system_.pollHpuRegister(Phase1DacAddress,forceActivity_?Ms::zero():interval))
                forceActivity_=false;
        }
    }
    // Individual commands are used by the experiment state machine. Only
    // manual batches remember waveform settings; experiments retain their
    // existing requirement to reload the output before manual START.
    Command load(DacConfig config,bool remember=false){
        requireReady();if(ddrBusy())throw std::runtime_error("Wait for DDR operation to finish");
        const auto bit=outputBit(config);
        config.armOnly=true;config.autoStart=false;
        invalidate(bit);
        auto packet=system_.loadDac(config).packet;
        return {std::move(packet),Clock::now(),{},remember?std::optional<DacConfig>(config):std::nullopt,epoch_};
    }
    Command start(int dac,Byte mask){
        requireReady();if(ddrBusy())throw std::runtime_error("Wait for DDR operation to finish");(void)groupMask(dac,mask);
        auto packet=system_.controlDacPacket(dac,DacAction::StartMask,mask);
        resetPoll();return {std::move(packet),Clock::now(),{},{},epoch_};
    }
    Command stop(int dac,Byte mask){
        requireReady();if(ddrBusy())throw std::runtime_error("Wait for DDR operation to finish");(void)groupMask(dac,mask);
        auto packet=system_.controlDacPacket(dac,DacAction::StopMask,mask);
        resetPoll();return {std::move(packet),Clock::now(),{},{},epoch_};
    }
    // Explicit DDR operations are serialized with the manual/experiment commands.
    // Blocking application-thread API for headless callers.
    DdrReply uploadDdr(int dac,int channel,std::uint32_t period,const std::vector<std::uint16_t>& samples,
                       bool loop=false,DdrPlayback::Cancel cancel={}){
        syncSession();requireReady();if(busy())throw std::runtime_error("Wait for DAC commands to finish");
        invalidate(groupMask(dac,ddrChannelMask(channel)));
        return system_.uploadDdrWaveform(dac,channel,period,samples,loop,std::move(cancel));
    }
    DdrReply startDdr(int dac,Byte mask){
        syncSession();requireReady();if(busy())throw std::runtime_error("Wait for DAC commands to finish");
        invalidate(groupMask(dac,mask));return system_.startDdrWaveforms(dac,mask);
    }
    DdrReply queryDdr(int dac,int channel){
        syncSession();requireReady();if(busy())throw std::runtime_error("Wait for DAC commands to finish");
        const auto result=system_.queryDdrWaveform(dac,channel);
        if(result.ddr())invalidate(groupMask(dac,ddrChannelMask(channel)));
        return result;
    }
    DdrReply stopDdr(int dac,Byte mask){
        syncSession();requireReady();if(busy())throw std::runtime_error("Wait for DAC commands to finish");
        invalidate(groupMask(dac,mask));return system_.stopDdrWaveforms(dac,mask);
    }
    // GUI-facing operations use the existing blocking API on one background
    // task. Only the application thread mutates controller state.
    void uploadDdrAsync(int dac,int ch,std::uint32_t period,bool loop,DdrSource source){
        uploadDdrAsync(dac,ch,loop,[period,source=std::move(source)](DdrPlayback::Cancel cancel){
            return PreparedDdrSamples{period,source(std::move(cancel))};
        });
    }
    void uploadDdrAsync(int dac,int ch,bool loop,PreparedDdrSource source){
        uploadDdrAsync(dac,ch,loop,SharedDdrSource([source=std::move(source)](DdrPlayback::Cancel cancel){
            return std::make_shared<const PreparedDdrSamples>(source(std::move(cancel)));
        }));
    }
    void uploadDdrAsync(int dac,int ch,bool loop,SharedDdrSource source){
        const auto bit=groupMask(dac,ddrChannelMask(ch));
        if(system_.ddrReservedMask()&bit)throw std::runtime_error("Use coordinated DDR STOP before replacing a reserved waveform");
        beginDdrJob(true,"Preparing DDR waveform...",[dac,ch,loop,source=std::move(source)](auto& system,auto& progress,const auto& check,auto& result){
            const auto canceled=[&]{return progress.cancel.load();};
            auto prepared=source(canceled);check();
            if(!prepared)throw std::runtime_error("No prepared DDR waveform");
            result.replies.push_back(system.uploadDdrWaveform(dac,ch,prepared->period,prepared->samples,loop,canceled,
                [&](std::uint32_t received,std::uint32_t total){progress.total.store(total);progress.received.store(received);}));
        });
        invalidate(bit);state_.ddrUploads[8*(dac-1)+ch].reset();state_.ddrStatus[8*(dac-1)+ch].reset();
    }
    void startDdrAsync(std::uint32_t mask){
        if(!mask||(system_.ddrStartableMask()&mask)!=mask)throw std::runtime_error("All selected DDR outputs must have a confirmed armed upload");
        beginDdrJob(false,"Starting selected DDR outputs...",[mask](auto& system,auto&,const auto& check,auto& result){
            for(unsigned d=0;d<4;++d)if(const auto ch=chipMask(mask,d)){check();result.replies.push_back(system.startDdrWaveforms(int(d+1),ch));}
        });
        invalidate(mask);for(unsigned i=0;i<32;++i)if(mask&(1u<<i))state_.ddrStatus[i].reset();
    }
    void queryDdrAsync(int dac,int ch){
        (void)groupMask(dac,ddrChannelMask(ch));
        beginDdrJob(false,"Querying selected DAC channel...",[dac,ch](auto& system,auto&,const auto& check,auto& result){
            check();result.replies.push_back(system.queryDdrWaveform(dac,ch));
        });
        state_.ddrStatus[8*(dac-1)+ch].reset();
    }
    void stopDdrAsync(std::uint32_t mask){
        if(!mask)return;
        if(ddrBusy())throw std::runtime_error("Cancel the upload and wait for DDR operation to finish before STOP");
        syncSession();requireReady();
        if(!system_.supportsDdrPlayback())throw std::runtime_error("Coordinated STOP requires Phase 2 firmware");
        if(queued())failBatch("Command batch canceled by coordinated STOP");
        beginDdrJob(false,"Stopping and releasing selected outputs...",[mask](auto& system,auto&,const auto& check,auto& result){
            // Extended STOP is valid for both DDR and BRAM, and releases PS
            // reservations only after the hardware acknowledgement.
            for(unsigned d=0;d<4;++d)if(const auto ch=chipMask(mask,d)){
                check();
                try{result.replies.push_back(system.stopDdrWaveforms(int(d+1),ch));}
                catch(const std::exception& e){
                    if(!result.error.empty())result.error+="; ";
                    result.error+="DAC"+std::to_string(d+1)+" STOP: "+e.what();
                }
            }
        },true);
        invalidate(mask);
        state_.starting&=~mask;state_.stopping&=~mask;state_.startUnconfirmed&=~mask;state_.stopUnconfirmed&=~mask;
        for(unsigned i=0;i<32;++i)if(mask&(1u<<i)){state_.ddrStatus[i].reset();state_.ddrUploads[i].reset();}
    }
    Echo observeEcho(Command& command){
        if(!ready()||command.epoch!=epoch_||command.packet.empty())return Echo::Failed;
        if(command.echoed)return Echo::Received;
        const auto s=system_.dacCommandStatus(command.packet);
        if(s.phase==ProgrammingPhase::EchoReceived){
            command.echoed=Clock::now();if(!command.remember)resetPoll();
            if(command.remember){
                const auto& c=*command.remember;
                state_.loaded[std::size_t(8*(c.dac-1)+c.channel)]=c;
                state_.acknowledged|=outputBit(c);changed();
            }
            return Echo::Received;
        }
        if(s.phase==ProgrammingPhase::Failed||s.phase==ProgrammingPhase::TimedOut)return Echo::Failed;
        return Echo::Pending;
    }
    void loadSelected(std::uint32_t mask,DacConfig config,bool startAfter){
        requireReady();
        if(!mask||busy())return;
        if(system_.ddrReservedMask()&mask)throw std::runtime_error("Release DDR reservations before BRAM LOAD");
        (void)system_.previewDac(config);
        state_.batchFailed=false;
        for(unsigned i=0;i<32;++i)if((mask>>i)&1u){
            config.dac=int(i/8)+1;config.channel=int(i%8);jobs_.push_back({config,0,true});
        }
        if(startAfter)queueStarts(mask);
        message(startAfter?"Loading and arming selected channels before grouped START...":"Loading and arming selected channels...");
    }
    void startSelected(std::uint32_t mask){
        requireReady();
        if(!mask||busy())return;
        if(system_.ddrReservedMask()&mask)throw std::runtime_error("Use DDR START for reserved channels");
        if((state_.acknowledged&mask)!=mask)throw std::runtime_error("Load & arm all selected channels in this connection first");
        state_.batchFailed=false;queueStarts(mask);message("Starting selected loaded waveforms...");
    }
    void failBatch(const std::string& reason){
        if(!jobs_.empty()&&pending_){
            const auto& job=jobs_.front();
            if(job.load)invalidate(outputBit(job.config));
            else state_.startUnconfirmed|=groupMask(job.config.dac,job.mask);
        }
        jobs_.clear();pending_.reset();state_.batchFailed=true;
        message(reason+" | Remaining commands canceled; inspect scheduler and stop if needed.");
    }
    void stopSelected(std::uint32_t mask){
        if(!mask)return;
        requireReady();if(ddrBusy())throw std::runtime_error("Wait for DDR operation to finish");
        if(system_.ddrReservedMask()&mask)throw std::runtime_error("Use coordinated DDR STOP for reserved channels");
        if(queued())failBatch("Command batch canceled by STOP");
        state_.starting&=~mask;state_.startUnconfirmed&=~mask;state_.stopUnconfirmed&=~mask;
        std::uint32_t sent=0,failed=0;
        for(unsigned d=0;d<4;++d)if(const auto channels=chipMask(mask,d)){
            const auto group=groupMask(int(d+1),channels);
            try{
                const auto command=stop(int(d+1),channels);
                sent|=group;log("DAC"+std::to_string(d+1)+" STOP queued: "+hex(Bytes(command.packet.begin()+4,command.packet.end())));
            }catch(const std::exception&){failed|=group;}
        }
        state_.stopping|=sent;state_.stopUnconfirmed|=failed;stopAt_=Clock::now();resetPoll();
        message("STOP queued for "+std::to_string(count(sent))+" output(s); waiting for inactive readback. "+std::to_string(count(failed))+" queue failures.");
    }
    // Manual batches use the same command/echo primitives as experiments.
    // No new worker, timer or queue at the transport layer.
    void tick(bool visible){
        syncSession();finishDdrJob();
        if(ddrBusy()||!ready()||(!visible&&!busy()))return;
        const auto now=Clock::now();
        if(queued()){
            try{
                auto& job=jobs_.front();
                if(!pending_){
                    if(job.load)pending_=load(job.config,true);
                    else{
                        const auto mask=groupMask(job.config.dac,job.mask);
                        state_.startUnconfirmed&=~mask;state_.starting|=mask;startAt_=Clock::now();
                        pending_=start(job.config.dac,job.mask);
                    }
                    deadline_=Clock::now()+Ms(1500);
                    log("DAC"+std::to_string(job.config.dac)+(job.load?" LOAD queued":" START queued"));
                    changed();
                }else{
                    const auto echo=observeEcho(*pending_);
                    if(echo==Echo::Received){
                        if(!job.load)startAt_=*pending_->echoed;
                        jobs_.pop_front();pending_.reset();changed();
                        if(!queued())message(state_.starting?"Command echoes received; waiting for active readback.":"Load echoes received. Waveform storage is not independently read back.");
                    }else if(echo==Echo::Failed||now>=deadline_)failBatch("Missing matching DAC command echo");
                }
            }catch(const std::exception& e){failBatch(e.what());}
        }
        const auto monitor=activity();
        const auto wasStarting=state_.starting,wasStopping=state_.stopping;
        const auto wasStartUnconfirmed=state_.startUnconfirmed,wasStopUnconfirmed=state_.stopUnconfirmed;
        if(monitor.dac&&monitor.dacReceived){
            if(!queued()&&*monitor.dacReceived>startAt_){
                state_.starting&=~*monitor.dac;state_.startUnconfirmed&=~*monitor.dac;
            }
            if(*monitor.dacReceived>stopAt_){
                state_.stopping&=*monitor.dac;state_.stopUnconfirmed&=*monitor.dac;
            }
        }
        if(wasStarting!=state_.starting||wasStopping!=state_.stopping||
           wasStartUnconfirmed!=state_.startUnconfirmed||wasStopUnconfirmed!=state_.stopUnconfirmed)changed();
        if(wasStarting&&!state_.starting&&!state_.startUnconfirmed&&!state_.batchFailed)message("Scheduler reports requested outputs active.");
        if(wasStopping&&!state_.stopping&&!state_.stopUnconfirmed)message("Scheduler reports requested outputs inactive (not analog voltage readback).");
        if(!queued()&&state_.starting&&now-startAt_>std::chrono::seconds(2)){
            state_.startUnconfirmed|=state_.starting;state_.starting=0;
            message("START activity not confirmed. Inspect scheduler and stop if needed.");
        }
        if(state_.stopping&&now-stopAt_>std::chrono::seconds(2)){
            state_.stopUnconfirmed|=state_.stopping;state_.stopping=0;
            message("STOP activity not confirmed. Retry STOP or check the connection.");
        }
        if(visible||state_.starting||state_.stopping){
            try{pollActivity(Ms(200),true);}catch(const std::exception&){/* connection can change while polling */}
        }
    }
};
} // namespace xu5
