#pragma once
#include "adc_status.hpp"
#include "ddr_waveform.hpp"
#include <new>
#include <variant>

namespace xu5 {
// Exact wire/receive anchors, not a PC/FPGA clock calibration.
struct RecordingTimePoint {
    Byte version=0;
    std::uint64_t tickPs=0,timestamp=0,hostNs=0;
};
struct RecordingTimeSpan {
    std::optional<RecordingTimePoint> first,last;
    bool v4Only=true;
    std::uint64_t minV4=0,maxV4=0;
    void observe(const Frame& f,std::uint64_t tickPs,std::uint64_t host){
        const RecordingTimePoint point{f.version,tickPs,f.timestamp,host};
        if(!first){first=point;minV4=maxV4=f.timestamp;}
        last=point;
        v4Only=v4Only&&f.version==V4;
        if(v4Only){minV4=std::min(minV4,f.timestamp);maxV4=std::max(maxV4,f.timestamp);}
    }
};
struct RecordingTiming {
    RecordingTimeSpan all;
    std::array<RecordingTimeSpan,5> sources;
    void observe(const Frame& f,std::uint64_t tickPs,std::uint64_t host){
        all.observe(f,tickPs,host);sources[f.source-5].observe(f,tickPs,host);
    }
};
// Host intent only. A mask-only command leaves the previous period unchanged;
// absence means the host cannot establish it, not the firmware reset default.
struct RecordedAdcConfiguration {
    std::optional<Byte> pairs;
    std::optional<std::uint32_t> period;
    double targetHz=0;
    std::uint64_t hostNs=0;
};
struct RecordedAdcStatus {
    std::uint32_t value=0;
    std::uint64_t timestamp=0,hostNs=0; // V4 register response, not ADC sample time
};
using RecordedAdcReadbacks=std::array<std::array<std::optional<RecordedAdcStatus>,3>,4>;
struct RecordedDdrUpload {
    std::uint32_t period=0,samples=0,crc=0;
    bool loop=false;
    std::uint64_t hostNs=0;
};
struct RecordedDdrEvent {
    DdrOp op{};
    int dac=0,argument=0; // channel for upload/query, mask for start/stop
    std::uint64_t requestedNs=0,observedNs=0;
    std::optional<RecordedDdrUpload> upload;
    std::optional<DdrReply> reply;
    std::string error;
};
struct RecordedAdcEvent {
    int adc=0;
    RecordedAdcConfiguration configuration;
    enum class Kind { Queued, TargetChanged, Unknown } kind=Kind::Queued;
};
using RecordingControlEvent=std::variant<RecordedAdcEvent,RecordedDdrEvent>;
struct RecordingHardwareSnapshot {
    std::array<RecordedAdcConfiguration,4> adc;
    RecordedAdcReadbacks adcReadbacks;
    std::array<std::optional<RecordedDdrUpload>,32> ddrUploads;
    std::array<std::optional<RecordedDdrEvent>,32> ddrQueries;
};
struct RecordingSynchronization {
    static constexpr std::size_t MaxEvents=512;
    RecordingHardwareSnapshot start,end;
    RecordedAdcReadbacks firstAdcReadback,lastAdcReadback;
    std::vector<RecordingControlEvent> events;
    std::uint64_t omitted=0;
    bool sealed=false;
    std::array<std::uint16_t,4> selected{};
    explicit RecordingSynchronization(const std::array<std::uint16_t,4>& masks={}):selected(masks){}
    void append(const RecordingControlEvent& event){
        if(events.size()==MaxEvents){++omitted;return;}
        try{events.push_back(event);}catch(const std::bad_alloc&){++omitted;}
    }
    void adcStatus(std::size_t adc,std::size_t field,const RecordedAdcStatus& value){
        if(!selected[adc])return;
        if(!firstAdcReadback[adc][field])firstAdcReadback[adc][field]=value;
        lastAdcReadback[adc][field]=value;
    }
};
// Called under RecordingManager's existing routing lock, only for control
// observations. No extra per-sample metadata queue or disk write.
class RecordingHardwareState {
    RecordingHardwareSnapshot state_;
public:
    const RecordingHardwareSnapshot& snapshot()const{return state_;}
    void clear(){state_={};}
    RecordedAdcEvent queued(int adc,Byte pairs,std::uint32_t period,double target,std::uint64_t host){
        auto& s=state_.adc.at(std::size_t(adc-1));
        s.pairs=pairs;if(period)s.period=period;s.targetHz=target;s.hostNs=host;
        return {adc,s,RecordedAdcEvent::Kind::Queued};
    }
    std::optional<RecordedAdcEvent> target(int adc,double target,std::uint64_t host){
        auto& s=state_.adc.at(std::size_t(adc-1));
        if(s.targetHz==target)return {};
        s.targetHz=target;s.hostNs=host;
        return RecordedAdcEvent{adc,s,RecordedAdcEvent::Kind::TargetChanged};
    }
    RecordedAdcEvent unknown(int adc,std::uint64_t host){
        auto& s=state_.adc.at(std::size_t(adc-1));s.pairs.reset();s.period.reset();s.hostNs=host;
        return {adc,s,RecordedAdcEvent::Kind::Unknown};
    }
    void adcStatus(std::size_t adc,std::size_t field,const RecordedAdcStatus& value){
        state_.adcReadbacks.at(adc).at(field)=value;
    }
    void ddr(const RecordedDdrEvent& event){
        if(event.dac<1||event.dac>4)return;
        const auto base=std::size_t(8*(event.dac-1));
        const bool ok=event.reply&&event.reply->status==0;
        if(event.op==DdrOp::Commit||event.op==DdrOp::Query){
            if(event.argument<0||event.argument>7)return;
            const auto ch=base+std::size_t(event.argument);
            if(event.op==DdrOp::Commit){
                if(ok&&event.upload){state_.ddrUploads[ch]=event.upload;state_.ddrQueries[ch].reset();}
            }else if(ok)state_.ddrQueries[ch]=event;
        }else if(event.op==DdrOp::Start||event.op==DdrOp::Stop){
            for(unsigned ch=0;ch<8;++ch)if(event.argument&(1u<<ch)){
                state_.ddrQueries[base+ch].reset(); // previous query no longer reflects state
                if(event.op==DdrOp::Stop)state_.ddrUploads[base+ch].reset(); // even a lost STOP may have released it
            }
        }
    }
};
} // namespace xu5
