#pragma once
#include "unified_recording.hpp"
#include <algorithm>
#include <atomic>
#include <memory>
#include <vector>

namespace xu5 {
// Stable compatibility slots: one primary session, four ADC groups, 48
// individual channels and one all-address AER session. Allocate only on use.
class RecordingManager {
public:
    using Id=std::size_t;
    static constexpr Id Primary=0,Aer=53,Count=54;
    static Id group(int adc){
        if(adc<1||adc>4)throw std::invalid_argument("Invalid ADC");
        return Id(adc);
    }
    static Id channel(int adc,int ch){
        if(ch<1||ch>12)throw std::invalid_argument("Invalid ADC channel");
        return 5+(group(adc)-1)*12+Id(ch-1);
    }
private:
    std::array<std::unique_ptr<UnifiedRecorder>,Count> sessions_{};
    // Only the interested, started sessions are visited for a telemetry frame.
    // The routing lock is never held while opening, closing or joining a file.
    mutable std::mutex routing_;
    struct Route {UnifiedRecorder* session;std::uint16_t channels;};
    std::array<std::vector<Route>,5> routes_{};
    std::atomic<bool> routed_{false};
    RecordingHardwareState hardware_;
    std::array<std::unique_ptr<RecordingSynchronization>,Count> synchronization_{};
    template<class F> void visitSynchronization(F visit){
        for(auto& sync:synchronization_)if(sync&&!sync->sealed)visit(*sync);
    }
    void noteAdcEvent(const RecordedAdcEvent& event){
        visitSynchronization([&](auto& sync){if(sync.selected[event.adc-1])sync.append(event);});
    }
    UnifiedRecorder& ensure(Id id){
        auto& p=sessions_.at(id);
        if(!p)p=std::make_unique<UnifiedRecorder>();
        return *p;
    }
    void detach(Id id,UnifiedRecorder* session){
        std::lock_guard<std::mutex> lock(routing_);
        bool any=false;
        for(auto& route:routes_){
            route.erase(std::remove_if(route.begin(),route.end(),[session](const Route& r){return r.session==session;}),route.end());
            any=any||!route.empty();
        }
        auto& sync=synchronization_[id];
        if(sync&&!sync->sealed){sync->end=hardware_.snapshot();sync->sealed=true;}
        routed_.store(any);
    }
public:
    RecordingManager(){
        (void)ensure(Primary);
        // No allocation when publishing a newly opened session.
        for(auto& route:routes_)route.reserve(Count);
    }
    UnifiedRecorder& primary(){return *sessions_[Primary];}
    const UnifiedRecorder& primary()const{return *sessions_[Primary];}
    // Lifecycle/status access is application-thread only, except finalization
    // of an already detached primary session. Slots are never deleted while
    // the network thread can access them.
    bool open(Id id)const{
        const auto& p=sessions_.at(id);return p&&p->sessionOpen();
    }
    bool active(Id id)const{
        const auto& p=sessions_.at(id);return p&&p->active();
    }
    bool anyOpen()const{return routed_.load();}
    UnifiedRecordingStatus status(Id id)const{
        const auto& p=sessions_.at(id);return p?p->status():UnifiedRecordingStatus{};
    }
    RecordingStatus writerStatus(Id id)const{
        const auto& p=sessions_.at(id);return p?p->writerStatus():RecordingStatus{};
    }
    std::uint16_t activeAdcChannels(Id id,int adc)const{
        const auto& p=sessions_.at(id);return p?p->activeAdcChannels(adc):0;
    }
    std::uint16_t activeAdcChannels(int adc)const{
        const auto i=group(adc)-1;
        if(!routed_.load())return 0;
        std::lock_guard<std::mutex> lock(routing_);
        std::uint16_t mask=0;
        for(const auto& route:routes_[i])if(route.session->active())mask|=route.channels;
        return mask;
    }
    void start(Id id,const std::filesystem::path& path,const RecordingSelection& selection,bool preview=false){
        auto& session=ensure(id);
        if(session.sessionOpen())throw std::runtime_error("Signal recording already active");
        auto sync=std::make_unique<RecordingSynchronization>(selection.adcChannels);
        session.start(path,selection,preview);
        std::lock_guard<std::mutex> lock(routing_);
        sync->start=hardware_.snapshot();synchronization_[id]=std::move(sync);
        for(std::size_t i=0;i<4;++i)if(selection.adcChannels[i])routes_[i].push_back({&session,selection.adcChannels[i]});
        if(selection.aerAddresses.any())routes_[4].push_back({&session,0});
        routed_.store(true);
    }
    void seal(Id id,const std::string& reason={}){
        auto& p=sessions_.at(id);if(!p)return;
        detach(id,p.get());p->seal(reason);
    }
    void stop(Id id){
        auto& p=sessions_.at(id);if(!p)return;
        if(p->sessionOpen())seal(id);
        p->stop();
    }
    void markFailure(Id id,const std::string& reason){
        auto& p=sessions_.at(id);if(p)p->markFailure(reason);
    }
    RecordingSynchronization synchronization(Id id)const{
        std::lock_guard<std::mutex> lock(routing_);
        const auto& sync=synchronization_.at(id);
        return sync?*sync:RecordingSynchronization{};
    }
    RecordingSynchronization initialSynchronization(const RecordingSelection& selection)const{
        std::lock_guard<std::mutex> lock(routing_);
        RecordingSynchronization sync(selection.adcChannels);sync.start=hardware_.snapshot();return sync;
    }
    void clearHardwareMetadata(){
        std::lock_guard<std::mutex> lock(routing_);hardware_.clear();
    }
    void noteAdcCommand(int adc,Byte pairs,std::uint32_t period,double target,std::uint64_t host){
        std::lock_guard<std::mutex> lock(routing_);noteAdcEvent(hardware_.queued(adc,pairs,period,target,host));
    }
    void noteAdcTarget(int adc,double target,std::uint64_t host){
        std::lock_guard<std::mutex> lock(routing_);
        if(auto event=hardware_.target(adc,target,host))noteAdcEvent(*event);
    }
    void noteAdcUnknown(int adc,std::uint64_t host){
        std::lock_guard<std::mutex> lock(routing_);noteAdcEvent(hardware_.unknown(adc,host));
    }
    void noteDdr(const RecordedDdrEvent& event){
        std::lock_guard<std::mutex> lock(routing_);hardware_.ddr(event);
        visitSynchronization([&](auto& sync){sync.append(event);});
    }
    void noteTimestampDiscontinuity(const std::string& reason){
        std::lock_guard<std::mutex> lock(routing_);hardware_.clear();
        if(!routed_.load())return;
        for(const auto& route:routes_)for(const auto& entry:route)entry.session->noteTimestampDiscontinuity(reason);
    }
    void ingest(const Frame& frame,double tick,std::uint64_t host){
        // Preserve explicit register observations even before recording starts.
        if(isAdcStatusFrame(frame)){
            const auto selector=frame.payload[1];
            const RecordedAdcStatus value{be32(frame.payload.data()+4),frame.timestamp,host};
            std::lock_guard<std::mutex> lock(routing_);hardware_.adcStatus(selector/3,selector%3,value);
            visitSynchronization([&](auto& sync){sync.adcStatus(selector/3,selector%3,value);});
            return;
        }
        if(!routed_.load()||frame.kind!=Kind::Telemetry||frame.source<5||frame.source>HPU)return;
        std::lock_guard<std::mutex> lock(routing_);
        const auto& route=routes_[frame.source-5];
        if(route.empty())return;
        if(route.size()==1||frame.source==HPU){
            for(const auto& entry:route)entry.session->ingest(frame,tick,host);
            return;
        }
        // With overlapping ADC sessions, identify the frame's channels
        // once and skip recorders that cannot accept any of its samples.
        std::uint16_t channels=0;
        for(std::size_t i=0;i+2<frame.payload.size();i+=3){
            const auto ch=frame.payload[i];
            if(ch>=1&&ch<=12)channels|=std::uint16_t(1u<<(ch-1));
        }
        for(const auto& entry:route)if(entry.channels&channels)entry.session->ingest(frame,tick,host);
    }
};
} // namespace xu5
