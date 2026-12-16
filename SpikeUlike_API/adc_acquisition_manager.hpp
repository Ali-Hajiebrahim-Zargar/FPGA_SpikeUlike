#pragma once
#include "spikeulike.hpp"
#include <array>
#include <string>
#include <stdexcept>
#include <vector>

namespace xu5 {
// Application-thread acquisition policy. Masks describe commands queued by
// this client, not hardware readback. Recorders remain the dependency source.
struct AdcAcquisitionState {
    std::uint16_t requestedChannels=0;
    Byte commandedPairs=0;
    bool commandKnown=false;
    // 0: no per-channel target (legacy mask-only behavior). The period is the
    // last explicit queued value, not hardware readback; 0 means unknown.
    double targetChannelRateHz=0;
    std::uint32_t commandedPeriodTicks=0;
    bool operator==(const AdcAcquisitionState& other)const{
        return requestedChannels==other.requestedChannels&&commandedPairs==other.commandedPairs&&commandKnown==other.commandKnown&&targetChannelRateHz==other.targetChannelRateHz&&
            commandedPeriodTicks==other.commandedPeriodTicks;
    }
    bool operator!=(const AdcAcquisitionState& other)const{return !(*this==other);}
};
class AdcAcquisitionManager {
public:
    using States=std::array<AdcAcquisitionState,4>;
private:
    SpikeUlike& system_;
    States states_{};
    std::array<bool,4> unifiedOwners_{};
    bool sessionSeen_=false;
    std::uint64_t lossBaseline_=0;
    std::string warning_;
    static std::size_t index(int adc){
        if(adc<1||adc>4)throw std::invalid_argument("ADC number must be 1..4");
        return std::size_t(adc-1);
    }
    static bool usable(const ConnectionStatus& c){
        return c.linkUp&&c.phase!=ConnectionPhase::Unresponsive&&c.phase!=ConnectionPhase::Error;
    }
    bool ownsUnified()const{
        for(bool own:unifiedOwners_)if(own)return true;
        return false;
    }
    void appendWarning(const std::string& message){
        if(!warning_.empty())warning_+="; ";
        warning_+=message;
    }
    void requireSession(){
        if(syncSession())throw std::runtime_error("Connection changed; retry the acquisition request");
        if(!sessionSeen_)throw std::runtime_error("Open the board connection first");
    }
    void requireConfigurable(){
        requireSession();
        if(!system_.supportsAdcConfiguration())
            throw std::runtime_error("Wait for V4 telemetry; configurable ADC sampling requires Phase 2 firmware");
    }
    void apply(int adc,std::uint16_t channels,double targetHz,bool defaultPeriod=false){
        auto& current=states_[index(adc)];
        const auto required=system_.requiredAdcPairs(adc,channels);
        // Validate the entire setting before mutating state or sending bytes.
        const auto period=defaultPeriod?AdcDefaultPeriod:
            (targetHz>0&&required?adcPeriodForChannelRate(required,targetHz):0u);
        if(period&&!system_.supportsAdcConfiguration())
            throw std::runtime_error("Configurable ADC sampling requires Phase 2 V4 telemetry");
        if(defaultPeriod||!current.commandKnown||required!=current.commandedPairs||
           (period&&period!=current.commandedPeriodTicks)){
            try{
                system_.queueAdcConfiguration(adc,required,period,targetHz);
            }catch(...){invalidateCommand(adc);throw;}
            current.commandedPairs=required;current.commandKnown=true;
            if(period)current.commandedPeriodTicks=period;
        }else if(current.targetChannelRateHz!=targetHz)system_.noteAdcTarget(adc,targetHz);
        current.requestedChannels=channels;current.targetChannelRateHz=targetHz;
    }
public:
    explicit AdcAcquisitionManager(SpikeUlike& system):system_(system){}
    const States& states()const{return states_;}
    const AdcAcquisitionState& state(int adc)const{return states_[index(adc)];}
    std::array<std::uint16_t,4> requestedChannels()const{
        std::array<std::uint16_t,4> result{};
        for(std::size_t i=0;i<4;++i)result[i]=states_[i].requestedChannels;
        return result;
    }
    const std::string& warning()const{return warning_;}
    // A caller observing failed or delayed socket transmission must not
    // present the queued mask as known. Reconcile never replays unknown masks.
    void invalidateCommand(int adc){
        auto& s=states_[index(adc)];s.commandKnown=false;s.commandedPeriodTicks=0;system_.noteAdcCommandUnknown(adc);
    }
    // Explicit connect/disconnect and detected loss never transmit masks.
    void resetSession(){
        states_={};unifiedOwners_={};sessionSeen_=false;lossBaseline_=0;warning_.clear();
    }
    bool syncSession(){
        const auto c=system_.status();
        const bool changed=sessionSeen_&&(!usable(c)||c.health.lossEvents!=lossBaseline_);
        if(changed){
            if(ownsUnified())appendWarning("Acquisition state unknown after connection loss; no masks replayed");
            states_={};unifiedOwners_={};sessionSeen_=false;
        }
        if(usable(c)&&!sessionSeen_){sessionSeen_=true;lossBaseline_=c.health.lossEvents;}
        return changed;
    }
    static std::uint16_t channelsForPairs(Byte mask){
        if(mask>0x3f)throw std::invalid_argument("Invalid ADC pair mask");
        return std::uint16_t(mask|(std::uint16_t(mask)<<6));
    }
    void setRequestedChannels(int adc,std::uint16_t channels){
        index(adc);
        if(channels>0xfff)throw std::invalid_argument("Invalid ADC channel request");
        requireSession();
        apply(adc,channels,state(adc).targetChannelRateHz);
    }
    // A rate belongs to an ADC, not to an individual channel. The effective
    // pair count includes recordings; adding/removing pairs adjusts the period.
    // With no enabled pairs, store the target without sending any command.
    void setChannelRate(int adc,double hz){
        index(adc);requireConfigurable();
        auto& current=states_[index(adc)];
        if(!system_.requiredAdcPairs(adc,current.requestedChannels)){
            // Until pairs are selected, validate that at least one pair count
            // can realize this target. The actual mask is validated on start.
            if(!std::isfinite(hz)||hz<double(AdcClockHz)/std::numeric_limits<std::uint32_t>::max()/Pairs||
               hz>double(AdcClockHz)/AdcMinPeriod)
                throw std::invalid_argument("ADC channel rate outside supported range");
            system_.noteAdcTarget(adc,hz);current.targetChannelRateHz=hz;return;
        }
        apply(adc,current.requestedChannels,hz);
    }
    // Restore the firmware's reset conversion period explicitly; a legacy
    // one-byte command alone does NOT reset an already programmed period.
    void resetChannelRate(int adc){
        index(adc);requireConfigurable();
        apply(adc,state(adc).requestedChannels,0.,true);
    }
    // Recorder changes must not implicitly start acquisition after a loss.
    void reconcile(int adc){
        const auto i=index(adc);
        if(syncSession()||!sessionSeen_||!states_[i].commandKnown)return;
        setRequestedChannels(adc,states_[i].requestedChannels);
    }
    // Shared GUI/CLI workflow. Open the writer before enabling its required
    // ADC pairs, keeping any previously requested manual channels.
    void startUnifiedRecording(const std::filesystem::path& path,const RecordingSelection& selection,
                               const std::array<double,4>& scale={},bool preview=false){
        releaseUnifiedIfFinished();
        if(ownsUnified())throw std::runtime_error("Release previous recording acquisition first");
        for(int adc=1;adc<=4;++adc)if(selection.adcChannels[adc-1]&&state(adc).targetChannelRateHz>0){
            const auto mask=system_.requiredAdcPairs(adc,state(adc).requestedChannels|selection.adcChannels[adc-1]);
            (void)adcPeriodForChannelRate(mask,state(adc).targetChannelRateHz);
            if(!system_.supportsAdcConfiguration())throw std::runtime_error("ADC rate configuration unavailable");
        }
        system_.startUnifiedRecording(path,selection,scale,preview);
        warning_.clear();
        try{
            for(int adc=1;adc<=4;++adc)if(selection.adcChannels[adc-1]){
                // Keep attempted owners even if sending fails so cleanup
                // can reconcile every affected ADC in the same session.
                unifiedOwners_[adc-1]=true;
                setRequestedChannels(adc,states_[adc-1].requestedChannels);
            }
        }catch(...){
            system_.requestStopUnifiedRecording("Could not request all required ADC pairs");
            throw;
        }
    }
    // Call at the existing recording refresh/finalization boundary.
    // No automatic retry or replay after a connection loss.
    void releaseUnifiedIfFinished(){
        syncSession();
        if(!ownsUnified()||system_.unifiedRecordingStatus().phase==UnifiedRecordingPhase::Recording)return;
        const auto owners=unifiedOwners_;unifiedOwners_={};
        const auto releaseBaseline=lossBaseline_;
        const auto c=system_.status();
        if(!sessionSeen_||!c.udp||c.phase!=ConnectionPhase::Connected||c.health.lossEvents!=lossBaseline_){
            for(std::size_t i=0;i<4;++i)if(owners[i])invalidateCommand(int(i+1));
            appendWarning("Acquisition state unknown after connection loss; no masks replayed");
            return;
        }
        for(int adc=1;adc<=4;++adc)if(owners[adc-1]){
            const auto connection=system_.status();
            if(!connection.udp||connection.phase!=ConnectionPhase::Connected||connection.health.lossEvents!=releaseBaseline){
                syncSession();
                for(int a=adc;a<=4;++a)if(owners[a-1])invalidateCommand(a);
                appendWarning("Acquisition state unknown after connection loss; no masks replayed");
                break;
            }
            try{setRequestedChannels(adc,states_[adc-1].requestedChannels);}
            catch(const std::exception& e){
                invalidateCommand(adc);
                appendWarning("ADC"+std::to_string(adc)+" release failed: "+e.what());
                // If this was a session loss, do not reconcile remaining masks.
                if(!sessionSeen_||lossBaseline_!=releaseBaseline||!usable(system_.status())||system_.status().health.lossEvents!=releaseBaseline){
                    for(int a=adc+1;a<=4;++a)if(owners[a-1])invalidateCommand(a);
                    break;
                }
            }
        }
    }
    // Explicit STOP overrides recording dependencies. Always send zero,
    // even if the cached mask is already zero. Never called automatically.
    void stop(int adc){
        auto& current=states_[index(adc)];
        syncSession();
        if(!sessionSeen_)throw std::runtime_error("Open the board connection first");
        try{system_.queueAdcConfiguration(adc,0,0,current.targetChannelRateHz);}
        catch(...){invalidateCommand(adc);throw;}
        current.requestedChannels=0;current.commandedPairs=0;current.commandKnown=true;
    }
    std::vector<std::string> stopAll(){
        system_.requestStopUnifiedRecording("ADC acquisition stopped during unified recording");
        unifiedOwners_={};
        std::vector<std::string> failures;
        for(int adc=1;adc<=4;++adc)try{
            stop(adc);
            system_.stopAllAdcRecordings(adc);
        }catch(const std::exception& e){
            failures.push_back("ADC"+std::to_string(adc)+": "+e.what());
        }
        return failures;
    }
};
} // namespace xu5
