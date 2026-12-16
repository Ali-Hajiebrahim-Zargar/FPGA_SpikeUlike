#pragma once
#include "adc_signals.hpp"
#include "aer_signals.hpp"
#include "signal_recording.hpp"
#include "capture.hpp"
#include "recording_metadata.hpp"
#include <memory>
#include <array>
#include <bitset>
#include <cmath>
#include <initializer_list>
#include <limits>

namespace xu5 {
struct RecordingSelection {
    std::array<std::uint16_t,4> adcChannels{};
    std::bitset<AerAddressCount> aerAddresses{};
    bool empty()const{
        for(auto mask:adcChannels)if(mask)return false;
        return aerAddresses.none();
    }
    void validate()const{
        for(auto mask:adcChannels)if(mask>0xfff)throw std::invalid_argument("Invalid ADC channel mask");
        if(empty())throw std::invalid_argument("Select at least one ADC channel or AER address");
    }
    void addAdcChannel(int adc,int channel){
        if(adc<1||adc>4||channel<1||channel>12)throw std::invalid_argument("Invalid ADC or channel");
        adcChannels[adc-1]|=std::uint16_t(1u<<(channel-1));
    }
    void addAdcSignal(std::string_view id){
        const auto& s=requireAdcSignal(id);addAdcChannel(s.adc,s.channel);
    }
    void addAerAddress(int address){
        if(address<0||address>=AerAddressCount)throw std::invalid_argument("Invalid AER address");
        aerAddresses.set(std::size_t(address));
    }
    void addAerTaxel(int taxel,std::initializer_list<AerCircuit> circuits){
        // Validate the entire request before mutating.
        if(taxel<1||taxel>AerTaxelCount)throw std::invalid_argument("Invalid AER taxel");
        for(auto circuit:circuits)(void)aerAddress(taxel,circuit);
        for(auto circuit:circuits)addAerAddress(aerAddress(taxel,circuit));
    }
    std::array<Byte,4> requiredPairs()const{
        std::array<Byte,4> pairs{};
        for(std::size_t i=0;i<pairs.size();++i)pairs[i]=adcPairsForChannels(adcChannels[i]);
        return pairs;
    }
};
enum class UnifiedRecordingPhase { Idle, Recording, Finalizing, Completed, Failed };
struct UnifiedRecordingStatus {
    UnifiedRecordingPhase phase=UnifiedRecordingPhase::Idle;
    RecordingStatus writer;
    RecordingSelection selection;
    // Accepted, not durable/written: failures can affect any queued batch.
    std::array<std::array<std::uint64_t,12>,4> adcAccepted{};
    std::array<std::uint64_t,AerAddressCount> aerAccepted{};
    std::uint64_t adcSamplesAccepted=0,aerEventsAccepted=0;
    std::string integrityError,fpgaTimeError;
    RecordingTiming timing;
};
struct RecordingPreviewEvent { double time=0; int address=0; };
struct RecordingPreviewInfo { bool enabled=false,failed=false; double end=0; };
struct RecordingPreviewEvents { std::vector<RecordingPreviewEvent> events; bool limited=false; };
// Session-only preview: reuse the existing ADC reduction, without sharing
// manual display history. Only accepted writer records enter this cache.
class RecordingLivePreview {
    std::array<std::unique_ptr<ChannelCapture>,48> adc_{};
    std::deque<RecordingPreviewEvent> events_;
    bool enabled_=false,failed_=false,haveOrigin_=false,frozen_=false;
    double origin_=0,latest_=0,finalEnd_=0,evictedEventTime_=-std::numeric_limits<double>::infinity();
    static constexpr std::size_t adcLimit=20000,eventLimit=100000;
    double time(double t){
        if(!haveOrigin_){origin_=latest_=t;haveOrigin_=true;}
        origin_=std::min(origin_,t);latest_=std::max(latest_,t);return t;
    }
    double end()const{return frozen_?finalEnd_:latest_-origin_;}
public:
    void reset(bool enabled,const RecordingSelection& selection){
        for(auto& c:adc_)c.reset();
        events_.clear();enabled_=enabled;failed_=haveOrigin_=frozen_=false;
        origin_=latest_=finalEnd_=0;evictedEventTime_=-std::numeric_limits<double>::infinity();
        if(enabled_)try{
            for(int a=0;a<4;++a)for(int ch=0;ch<12;++ch)if(selection.adcChannels[a]&(1u<<ch)){
                auto c=std::make_unique<ChannelCapture>();c->rawLimit=adcLimit;c->archiveEnabled=true;
                adc_[a*12+ch]=std::move(c);
            }
        }catch(...){enabled_=false;failed_=true;}
    }
    void invalidate(){enabled_=false;failed_=true;}
    void freeze(){if(!frozen_){finalEnd_=end();frozen_=true;}}
    RecordingPreviewInfo info()const{return {enabled_,failed_,enabled_?end():0.};}
    void adc(const Frame& frame,std::uint16_t mask,double fpgaTime){
        if(!enabled_||frozen_)return;
        try{
            const auto t=time(fpgaTime);
            for(std::size_t i=0;i+2<frame.payload.size();i+=3){
                const Byte ch=frame.payload[i];
                if(ch>=1&&ch<=12&&(mask&(1u<<(ch-1))))
                    adc_[(frame.source-5)*12+ch-1]->add(t,be16(frame.payload.data()+i+1)&0xfff);
            }
        }catch(...){enabled_=false;failed_=true;}
    }
    void aer(int address,double fpgaTime){
        if(!enabled_||frozen_)return;
        try{
            events_.push_back({time(fpgaTime),address});
            if(events_.size()>eventLimit){evictedEventTime_=std::max(evictedEventTime_,events_.front().time);events_.pop_front();}
        }catch(...){enabled_=false;failed_=true;}
    }
    AdcDisplayWindow window(int adc,int ch,double end,double duration,DisplayReduction reduction,std::size_t bins,double rate=0)const{
        if(adc<1||adc>4||ch<1||ch>12)throw std::invalid_argument("Invalid preview ADC channel");
        const auto& c=adc_[(adc-1)*12+ch-1];
        AdcDisplayWindow result;result.start=end-duration;result.end=end;
        if(!enabled_||!c)return result;
        result=c->window(end+origin_,duration,rate,reduction,bins);
        result.start-=origin_;result.end-=origin_;for(auto& sample:result.samples)sample.t-=origin_;
        return result;
    }
    RecordingPreviewEvents events(double end,double duration)const{
        RecordingPreviewEvents result;if(!enabled_)return result;
        const double start=end-duration;
        for(const auto& event:events_){
            const auto t=event.time-origin_;
            if(t>=start&&t<=end)result.events.push_back({t,event.address});
        }
        std::stable_sort(result.events.begin(),result.events.end(),[](const auto& a,const auto& b){return a.time<b.time;});
        result.limited=evictedEventTime_-origin_>=start;
        return result;
    }
};
class UnifiedRecorder {
    // Lifecycle methods serialize start/stop; the network callback only
    // takes the short state lock and never joins the disk writer thread.
    mutable std::mutex mutex_;
    std::mutex lifecycle_;
    BinaryRecorder writer_;
    UnifiedRecordingStatus state_;
    RecordingLivePreview preview_;
    TimestampManager sessionClock_;
    Byte firstSource_=0;
    bool clockFailed_=false;
    double previewTime(const Frame& frame,std::uint64_t tickPs,std::uint64_t host){
        if(clockFailed_)return 0;
        try{
            if(!firstSource_)firstSource_=frame.source;
            if(frame.version==V1&&frame.source!=firstSource_)throw TimestampDiscontinuity("Mixed V1 sources have no verified shared clock");
            const auto ticks=sessionClock_.advance(frame.timestamp,frame.version,tickPs,host);
            return sessionClock_.seconds(ticks-sessionClock_.first());
        }catch(const TimestampDiscontinuity& e){
            invalidateClock(e.what());return 0;
        }
    }
    bool accepting_=false;
    void invalidateClock(const std::string& reason){
        if(clockFailed_)return;
        clockFailed_=true;preview_.invalidate();state_.fpgaTimeError=reason;
        if(!state_.integrityError.empty())state_.integrityError+="; ";
        state_.integrityError+="FPGA time discontinuity: "+reason;
    }
public:
    void noteTimestampDiscontinuity(const std::string& reason){
        std::lock_guard<std::mutex> lock(mutex_);
        if(accepting_&&writer_.active())invalidateClock(reason);
    }
    bool active()const{return writer_.active();}
    bool sessionOpen()const{std::lock_guard<std::mutex> lock(mutex_);return state_.phase==UnifiedRecordingPhase::Recording;}
    void start(const std::filesystem::path& path,const RecordingSelection& selection,bool livePreview=false){
        selection.validate();
        std::lock_guard<std::mutex> life(lifecycle_);
        std::lock_guard<std::mutex> lock(mutex_);
        if(writer_.active()||state_.phase==UnifiedRecordingPhase::Finalizing)
            throw std::runtime_error("Unified recording already active");
        accepting_=false;
        writer_.start(path,{'X','U','5','S','I','G','2',0});
        state_={};state_.selection=selection;sessionClock_={};firstSource_=0;clockFailed_=false;preview_.reset(livePreview,selection);state_.phase=UnifiedRecordingPhase::Recording;accepting_=true;
    }
    // Cut off admission immediately at the caller's stop boundary; joining
    // and flushing can then happen on a separate thread.
    void seal(const std::string& reason={}){
        std::lock_guard<std::mutex> lock(mutex_);
        if(state_.phase!=UnifiedRecordingPhase::Recording)return;
        accepting_=false;preview_.freeze();state_.phase=UnifiedRecordingPhase::Finalizing;
        if(!reason.empty()){if(!state_.integrityError.empty())state_.integrityError+="; ";state_.integrityError+=reason;}
    }
    void markFailure(const std::string& reason){
        std::lock_guard<std::mutex> lock(mutex_);
        if(!state_.integrityError.empty())state_.integrityError+="; ";
        state_.integrityError+=reason;state_.phase=UnifiedRecordingPhase::Failed;
    }
    void stop(){
        std::lock_guard<std::mutex> life(lifecycle_);
        {
            std::lock_guard<std::mutex> lock(mutex_);
            accepting_=false;
            if(state_.phase==UnifiedRecordingPhase::Idle)return;
            preview_.freeze();
            state_.phase=UnifiedRecordingPhase::Finalizing;
        }
        writer_.stop();
        std::lock_guard<std::mutex> lock(mutex_);
        state_.phase=writer_.status().error.empty()&&state_.integrityError.empty()?UnifiedRecordingPhase::Completed:UnifiedRecordingPhase::Failed;
    }
    // Compatibility controls only need small writer statistics, not all
    // per-address counters. Preserve errors from the shared integrity checks.
    RecordingStatus writerStatus()const{
        std::lock_guard<std::mutex> lock(mutex_);
        auto result=writer_.status();
        if(!state_.integrityError.empty()){
            if(!result.error.empty())result.error+="; ";
            result.error+=state_.integrityError;
        }
        return result;
    }
    UnifiedRecordingStatus status()const{
        std::lock_guard<std::mutex> lock(mutex_);
        auto result=state_;result.writer=writer_.status();
        if(!result.writer.error.empty()&&result.phase!=UnifiedRecordingPhase::Finalizing)
            result.phase=UnifiedRecordingPhase::Failed;
        return result;
    }
    RecordingPreviewInfo previewInfo()const{std::lock_guard<std::mutex> lock(mutex_);return preview_.info();}
    AdcDisplayWindow previewAdc(int adc,int ch,double end,double duration,DisplayReduction reduction,std::size_t bins,double rate=0)const{
        std::lock_guard<std::mutex> lock(mutex_);return preview_.window(adc,ch,end,duration,reduction,bins,rate);
    }
    RecordingPreviewEvents previewEvents(double end,double duration)const{
        std::lock_guard<std::mutex> lock(mutex_);return preview_.events(end,duration);
    }
    std::uint16_t activeAdcChannels(int adc)const{
        if(adc<1||adc>4)throw std::invalid_argument("Invalid ADC");
        std::lock_guard<std::mutex> lock(mutex_);
        return accepting_&&writer_.active()?state_.selection.adcChannels[adc-1]:0;
    }
    // Call once for each received telemetry frame, before display processing.
    // hostNs is sampled by the caller at dispatch, or injected in tests.
    void ingest(const Frame& frame,double tick,std::uint64_t hostNs){
        if(!writer_.active()||frame.kind!=Kind::Telemetry)return;
        if(!telemetryVersion(frame.version))return;
        if(frame.source<5||frame.source>HPU)return;
        std::lock_guard<std::mutex> lock(mutex_);
        if(!accepting_||!writer_.active())return;
        std::uint64_t tickPs;
        try{tickPs=TimestampManager::tickFor(frame.version,tick);}
        catch(const TimestampDiscontinuity&){return;}
        if(frame.source>=5&&frame.source<=8){
            const auto adc=std::size_t(frame.source-5);
            const auto mask=state_.selection.adcChannels[adc];
            if(!mask)return;
            Bytes batch;batch.reserve(frame.payload.size()/3*SignalRecordBytes);
            std::array<std::uint64_t,12> counts{};
            for(std::size_t i=0;i+2<frame.payload.size();i+=3){
                const Byte ch=frame.payload[i];
                if(ch<1||ch>12||!(mask&(1u<<(ch-1))))continue;
                appendSignalRecord(batch,frame,hostNs,tickPs,ch,be16(frame.payload.data()+i+1)&0xfff);
                ++counts[ch-1];
            }
            const auto n=batch.size()/SignalRecordBytes;
            if(n&&writer_.pushBatch(std::move(batch),n)){
                state_.timing.observe(frame,tickPs,hostNs);
                const auto t=previewTime(frame,tickPs,hostNs);
                if(!clockFailed_)preview_.adc(frame,mask,t);
                state_.adcSamplesAccepted+=n;
                for(std::size_t i=0;i<counts.size();++i)state_.adcAccepted[adc][i]+=counts[i];
            }
        }else if(frame.source==HPU&&frame.payload.size()>=5&&frame.payload[0]==0x40){
            const auto raw=be32(frame.payload.data()+1);
            const auto address=aerEventAddress(raw);
            if(!state_.selection.aerAddresses.test(std::size_t(address)))return;
            if(writer_.pushBatch(signalRecord(frame,hostNs,tickPs,0,raw),1)){
                state_.timing.observe(frame,tickPs,hostNs);
                const auto t=previewTime(frame,tickPs,hostNs);
                if(!clockFailed_)preview_.aer(address,t);
                ++state_.aerEventsAccepted;++state_.aerAccepted[address];
            }
        }
    }
};
}
