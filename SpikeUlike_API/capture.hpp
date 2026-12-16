#pragma once
#include "protocol.hpp"
#include "phase1_monitor.hpp"
#include "timestamp_manager.hpp"
#include "adc_status.hpp"
#include "acquisition_diagnostics.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <stdexcept>
#include <cstdint>
#include <deque>
#include <mutex>
#include <map>
#include <limits>
#include <iterator>
#include <string>
#include <vector>

namespace xu5 {
struct Sample {
    double t=0.0;
    std::uint16_t code=0;
    std::uint64_t index=0;
};
enum class DisplayReduction { MinMax, Average, Decimate, Raw };
struct AdcDisplayWindow {
    double start=0, end=0;
    std::size_t rawCount=0, historicalCount=0;
    std::uint16_t minCode=0, maxCode=0;
    bool rateLimited=false, historyBoundaryApproximate=false;
    std::vector<Sample> samples;
    // Raw mode never reconstructs evicted samples from display summaries.
    bool rawHistoryLimited=false;
    bool historyRetentionLimited=false;
};
struct Envelope {
    Sample lo,hi;
    std::uint64_t begin=0,end=0;
};
struct ChannelCapture {
    static constexpr std::size_t limit=250000;
    static constexpr std::size_t block=128;
    static constexpr double historySeconds=60.0;
    static constexpr double historyRate=1000.0;
    std::size_t rawLimit=limit;
    bool archiveEnabled=true;
    // Only evicted raw samples enter this display-only store. No duplicate
    // contributions when querying a mix of old summaries and recent raw data.
    struct HistoryBin {
        Sample first{},last{},lo{},hi{};
        std::uint64_t begin=0,sum=0;
        double timeSum=0;
        std::size_t n=0;
    };
    std::map<std::int64_t,HistoryBin> history;
    double latestTime=0;
    std::deque<Sample> raw;
    std::deque<Envelope> summary;
    Envelope building;
    std::size_t buildingCount=0;
    std::uint64_t nextIndex=0;
    bool ordered=true;
    // Keep a conservative time range of evicted samples, even after the
    // summary history expires, so raw mode can report unavailable history.
    double evictedMinTime=std::numeric_limits<double>::infinity();
    double evictedMaxTime=-std::numeric_limits<double>::infinity();
    double discardedHistoryMaxTime=-std::numeric_limits<double>::infinity();
    // A display clear drops all retained points without restarting the
    // monotonic sample index (used by detached plot baselines).
    void clearHistory(){
        raw.clear();summary.clear();history.clear();latestTime=0;building={};buildingCount=0;ordered=true;
        evictedMinTime=std::numeric_limits<double>::infinity();
        evictedMaxTime=-std::numeric_limits<double>::infinity();
        discardedHistoryMaxTime=-std::numeric_limits<double>::infinity();
    }
    void clear(){clearHistory();nextIndex=0;}
    static bool before(const Sample&a,const Sample&b){
        return a.t<b.t||(a.t==b.t&&a.index<b.index);
    }
    static std::int64_t historyKey(double t){
        // Saturate before converting to an integer, including unusual tick settings.
        const double k=std::floor(t*historyRate);
        if(k>=double(std::numeric_limits<std::int64_t>::max()))return std::numeric_limits<std::int64_t>::max();
        if(k<=double(std::numeric_limits<std::int64_t>::min()))return std::numeric_limits<std::int64_t>::min();
        return static_cast<std::int64_t>(k);
    }
    void archive(const Sample& s){
        if(!std::isfinite(s.t))return;
        if(s.t<latestTime-historySeconds){
            discardedHistoryMaxTime=std::max(discardedHistoryMaxTime,s.t);return;
        }
        const auto key=historyKey(s.t);
        // Sequential packets normally hit the newest bin.
        auto& b=!history.empty()&&history.rbegin()->first==key?
            history.rbegin()->second:history[key];
        if(!b.n){b.first=b.last=b.lo=b.hi=s;b.begin=s.index;}
        else {
            if(before(s,b.first))b.first=s;
            if(before(b.last,s))b.last=s;
            if(s.code<b.lo.code||(s.code==b.lo.code&&before(s,b.lo)))b.lo=s;
            if(s.code>b.hi.code||(s.code==b.hi.code&&before(s,b.hi)))b.hi=s;
        }
        ++b.n;b.sum+=s.code;b.timeSum+=s.t;
    }
    void add(double t,std::uint16_t code) {
        Sample s{t,code,nextIndex++};
        if(!raw.empty() && t<raw.back().t)ordered=false;
        raw.push_back(s);
        if(std::isfinite(t))latestTime=std::max(latestTime,t);
        if(raw.size()>rawLimit){
            const auto& oldest=raw.front();
            if(std::isfinite(oldest.t)){
                evictedMinTime=std::min(evictedMinTime,oldest.t);
                evictedMaxTime=std::max(evictedMaxTime,oldest.t);
            }
            if(archiveEnabled)archive(oldest);
            else if(std::isfinite(oldest.t))discardedHistoryMaxTime=std::max(discardedHistoryMaxTime,oldest.t);
            raw.pop_front();
        }
        if(!history.empty()){
            const auto cutoff=historyKey(latestTime-historySeconds);
            while(!history.empty()&&history.begin()->first<cutoff){
                discardedHistoryMaxTime=std::max(discardedHistoryMaxTime,history.begin()->second.last.t);
                history.erase(history.begin());
            }
        }
        if(!buildingCount) building={s,s,s.index,s.index};
        else {
            if(s.code<building.lo.code) building.lo=s;
            if(s.code>building.hi.code) building.hi=s;
            building.end=s.index;
        }
        if(++buildingCount==block){summary.push_back(building);buildingCount=0;}
        while(!summary.empty() && !raw.empty() && summary.front().begin<raw.front().index)
            summary.pop_front();
    }
    std::vector<Sample> recent(std::size_t maxPoints,std::uint64_t minIndex=0) const {
        std::vector<Sample> result;
        const std::size_t n=std::min(maxPoints,raw.size());result.reserve(n);
        auto it=raw.rbegin();
        for(std::size_t i=0;i<n;++i,++it) {
            if(it->index<minIndex)break;
            result.push_back(*it);
        }
        std::reverse(result.begin(),result.end()); return result;
    }
    // Time bins are display-only. Use original codes for extrema and preserve
    // real timestamps for decimation/min-max. Average is a synthetic point.
    // The closed right boundary is assigned to the final bin.
    AdcDisplayWindow window(double end,double duration,double rate,
                            DisplayReduction reduction,std::size_t maxBins,
                            std::uint64_t minIndex=0) const {
        if(!std::isfinite(end)||!std::isfinite(duration)||duration<=0||
           !std::isfinite(rate)||rate<0||maxBins==0||maxBins>4000)
            throw std::invalid_argument("Invalid ADC display window");
        AdcDisplayWindow out;out.start=end-duration;out.end=end;
        if(!std::isfinite(out.start)||out.start>=end)
            throw std::invalid_argument("ADC display time window is not representable");
        if(reduction==DisplayReduction::Raw){
            // Bypass bins and immutable envelopes altogether. Copy every
            // retained sample in the closed window with its original index,
            // timestamp and code, including repeated timestamps.
            auto first=raw.begin(),last=raw.end();
            if(ordered){
                first=std::lower_bound(first,last,out.start,[](const Sample& s,double t){return s.t<t;});
                last=std::upper_bound(first,last,end,[](double t,const Sample& s){return t<s.t;});
            }
            out.samples.reserve(static_cast<std::size_t>(last-first));
            for(auto it=first;it!=last;++it){
                if(it->index<minIndex||!std::isfinite(it->t)||it->t<out.start||it->t>end)continue;
                if(out.samples.empty())out.minCode=out.maxCode=it->code;
                else{
                    out.minCode=std::min(out.minCode,it->code);
                    out.maxCode=std::max(out.maxCode,it->code);
                }
                out.samples.push_back(*it);
            }
            if(!ordered)std::sort(out.samples.begin(),out.samples.end(),before);
            out.rawCount=out.samples.size();
            out.rawHistoryLimited=!raw.empty()&&minIndex<raw.front().index&&
                evictedMinTime<=end&&evictedMaxTime>=out.start;
            return out;
        }
        // Raw eviction is not loss of the reduced preview.
        out.historyRetentionLimited=evictedMinTime<=end&&discardedHistoryMaxTime>=out.start;
        // A window containing archived data cannot resolve finer than 1 ms.
        // Keep the requested finer resolution for windows wholly in raw history.
        auto historical=history.lower_bound(historyKey(out.start));
        const auto historicalEnd=history.upper_bound(historyKey(end));
        const bool hasHistory=historical!=historicalEnd;
        const double maxRate=hasHistory?historyRate:std::numeric_limits<double>::infinity();
        const double requestedRate=rate==0?double(maxBins)/duration:rate;
        const double effectiveRate=std::min({requestedRate,maxRate,double(maxBins)/duration});
        out.rateLimited=rate>0&&effectiveRate<rate;
        const auto count=std::clamp<std::size_t>(
            static_cast<std::size_t>(std::ceil(duration*effectiveRate)),1,maxBins);
        const double width=1.0/effectiveRate;
        struct Bin {
            Sample first{},last{},lo{},hi{};
            std::uint64_t sum=0;
            double offsetSum=0;
            std::size_t n=0;
        };
        std::vector<Bin> bins(count);
        auto binOf=[&](double t){
            return std::min(count-1,static_cast<std::size_t>(std::max(0.0,(t-out.start)/width)));
        };
        auto add=[&](const Sample& first,const Sample& last,const Sample& lo,
                     const Sample& hi,std::size_t n,std::uint64_t sum,double offsetSum){
            auto& b=bins[binOf(first.t)];
            if(!b.n){b.first=first;b.last=last;b.lo=lo;b.hi=hi;}
            else {
                if(before(first,b.first))b.first=first;
                if(before(b.last,last))b.last=last;
                if(lo.code<b.lo.code||(lo.code==b.lo.code&&before(lo,b.lo)))b.lo=lo;
                if(hi.code>b.hi.code||(hi.code==b.hi.code&&before(b.hi,hi)))b.hi=hi;
            }
            b.n+=n;b.sum+=sum;b.offsetSum+=offsetSum;
            if(!out.rawCount){out.minCode=lo.code;out.maxCode=hi.code;}
            else {out.minCode=std::min(out.minCode,lo.code);out.maxCode=std::max(out.maxCode,hi.code);}
            out.rawCount+=n;
        };
        // Older bins are already reduced. Include only whole bins within
        // the requested time/baseline bounds, avoiding invented partial data.
        // Assign each archived bin to one output bin; edges may differ by 1 ms.
        for(;historical!=historicalEnd;++historical){
            const auto& b=historical->second;
            if(b.last.t<out.start||b.first.t>end)continue;
            if(b.first.t<out.start||b.last.t>end||b.begin<minIndex){
                out.historyBoundaryApproximate=true;continue;
            }
            add(b.first,b.last,b.lo,b.hi,b.n,b.sum,b.timeSum-double(b.n)*out.start);
            out.historicalCount+=b.n;
            if(binOf(b.first.t)!=binOf(b.last.t))out.historyBoundaryApproximate=true;
        }
        auto it=raw.begin(),last=raw.end();
        if(ordered){
            it=std::lower_bound(it,last,out.start,[](const Sample&s,double t){return s.t<t;});
            last=std::upper_bound(it,last,end,[](double t,const Sample&s){return t<s.t;});
        }
        // Whole immutable blocks in a single time bin can be reduced without
        // visiting their raw samples. Boundaries and average use raw values.
        auto blockIt=summary.begin();
        if(ordered&&it!=last)
            blockIt=std::lower_bound(summary.begin(),summary.end(),it->index,
                [](const Envelope&b,std::uint64_t index){return b.begin<index;});
        while(it!=last){
            const auto& s=*it;
            if(s.t<out.start||s.t>end||s.index<minIndex){++it;continue;}
            if(ordered&&reduction!=DisplayReduction::Average){
                while(blockIt!=summary.end()&&blockIt->begin<s.index)++blockIt;
                if(blockIt!=summary.end()&&blockIt->begin==s.index&&
                   blockIt->end-s.index<static_cast<std::uint64_t>(last-it)){
                    auto tail=it+static_cast<std::ptrdiff_t>(blockIt->end-s.index);
                    if(binOf(s.t)==binOf(tail->t)){
                        const auto n=static_cast<std::size_t>(tail-it+1);
                        add(s,*tail,blockIt->lo,blockIt->hi,n,0,0);
                        it=tail+1;continue;
                    }
                }
            }
            add(s,s,s,s,1,s.code,s.t-out.start);++it;
        }
        out.samples.reserve(std::min(out.rawCount,count*2));
        for(const auto& b:bins){
            if(!b.n)continue;
            if(reduction==DisplayReduction::Decimate)out.samples.push_back(b.first);
            else if(reduction==DisplayReduction::Average)
                out.samples.push_back({out.start+b.offsetSum/double(b.n),
                    static_cast<std::uint16_t>(std::llround(double(b.sum)/double(b.n))),b.first.index});
            else {
                if(before(b.hi,b.lo)){out.samples.push_back(b.hi);out.samples.push_back(b.lo);}
                else {out.samples.push_back(b.lo);if(b.hi.index!=b.lo.index)out.samples.push_back(b.hi);}
            }
        }
        if(out.historicalCount)
            std::sort(out.samples.begin(),out.samples.end(),before);
        return out;
    }
    std::vector<Sample> full(std::size_t rawThreshold=1800) const {
        std::vector<Sample> out;
        if(raw.size()<=rawThreshold) {out.assign(raw.begin(),raw.end());return out;}
        if(raw.empty())return out;
        // Peak-preserving immutable blocks: O(history / 128) rather than O(history).
        out.reserve(summary.size()*2+260);
        const auto earliest=raw.front().index;
        const auto latest=raw.back().index;
        std::uint64_t left=earliest;
        for(const auto& b:summary) {
            if(b.begin<left || b.end>latest)continue;
            // A small partial leading block is copied from the live ring.
            while(left<b.begin && left-earliest<raw.size()) {
                out.push_back(raw[std::size_t(left-earliest)]);++left;
            }
            if(b.lo.index<b.hi.index){out.push_back(b.lo);out.push_back(b.hi);}
            else if(b.hi.index<b.lo.index){out.push_back(b.hi);out.push_back(b.lo);}
            else out.push_back(b.lo);
            left=b.end+1;
        }
        while(left<=latest && left-earliest<raw.size()) {
            out.push_back(raw[std::size_t(left-earliest)]);++left;
        }
        return out;
    }
};
struct CaptureStats {
    std::uint64_t frames=0;
    int version=0;std::uint64_t lastTime=0;
    double lastTimeSeconds=0, latestTimeSeconds=0;
    std::array<std::uint64_t,Channels> counts{};
    std::array<std::uint16_t,Channels> lastCodes{};
};
class AdcCapture {
    mutable std::mutex mutex_;
    std::array<ChannelCapture,Channels> channels_;
    CaptureStats stats_;
    TimestampManager localClock_;
public:
    void clear(){
        std::lock_guard<std::mutex> g(mutex_);
        for(auto& c:channels_)c.clear();
        stats_={};localClock_={};
    }
    // Display-only operations preserve counters and the unwrapped FPGA clock
    // across a clear, even during recording.
    void clearChannelHistory(int ch){
        if(ch<1||ch>Channels)throw std::invalid_argument("ADC channel must be 1..12");
        std::lock_guard<std::mutex> g(mutex_);
        channels_[std::size_t(ch-1)].clearHistory();
    }
    void clearPlotHistory(){
        std::lock_guard<std::mutex> g(mutex_);
        for(auto& c:channels_)c.clearHistory();
    }
    void ingest(const Frame& f,double v3TickSeconds,double sharedTime=std::numeric_limits<double>::quiet_NaN()) {
        if(f.kind!=Kind::Telemetry || f.source<5 || f.source>8)return;
        std::lock_guard<std::mutex> g(mutex_);
        if(stats_.version && stats_.version!=f.version){
            for(auto& c:channels_)c.clear();
            stats_={};localClock_={};
        }
        stats_.version=f.version;
        const auto raw=f.timestamp;
        double t=sharedTime;
        if(!std::isfinite(t)){
            const auto ps=TimestampManager::tickFor(f.version,v3TickSeconds);
            try{t=localClock_.seconds(localClock_.advance(raw,f.version,ps));}
            catch(const TimestampDiscontinuity&){localClock_={};t=localClock_.seconds(localClock_.advance(raw,f.version,ps));}
        }
        ++stats_.frames;stats_.lastTime=raw;stats_.lastTimeSeconds=t;
        stats_.latestTimeSeconds=std::max(stats_.latestTimeSeconds,t);
        for(std::size_t i=0;i+2<f.payload.size();i+=3) {
            Byte ch=f.payload[i];
            if(ch<1 || ch>Channels)continue;
            auto code=std::uint16_t(be16(f.payload.data()+i+1)&0x0FFF);
            auto slot=std::size_t(ch-1);
            channels_[slot].add(t,code);
            ++stats_.counts[slot];stats_.lastCodes[slot]=code;
        }
    }
    CaptureStats stats()const{std::lock_guard<std::mutex> g(mutex_);return stats_;}
    std::vector<Sample> recent(int ch,std::size_t n,std::uint64_t minIndex=0)const{
        if(ch<1||ch>Channels)return {};
        std::lock_guard<std::mutex>g(mutex_);
        return channels_[std::size_t(ch-1)].recent(n,minIndex);
    }
    AdcDisplayWindow window(int ch,double end,double duration,double rate,
                            DisplayReduction reduction,std::size_t maxBins,
                            std::uint64_t minIndex=0)const {
        if(ch<1||ch>Channels)return {};
        std::lock_guard<std::mutex>g(mutex_);
        return channels_[std::size_t(ch-1)].window(end,duration,rate,reduction,maxBins,minIndex);
    }
    std::vector<Sample> full(int ch)const {
        if(ch<1||ch>Channels)return {};
        std::lock_guard<std::mutex>g(mutex_);
        return channels_[std::size_t(ch-1)].full();
    }
    std::vector<Sample> rawForExport(int ch)const {
        if(ch<1||ch>Channels)return {};
        std::lock_guard<std::mutex>g(mutex_);
        auto& q=channels_[std::size_t(ch-1)].raw;
        return {q.begin(),q.end()};
    }
};
struct HpuEvent {
    double hostSeconds=0,fpgaSeconds=0;
    std::uint64_t fpgaTime=0;
    std::uint32_t rawEvent=0;
    std::uint64_t index=0;
    Byte seq=0, version=0;
    int address=0;
};
struct HpuHistoryInfo {std::uint64_t total=0,sinceClear=0,revision=0;};
struct HpuHistorySnapshot {HpuHistoryInfo info;std::vector<HpuEvent> events;};
struct HpuHistoryWindow {
    HpuHistoryInfo info;
    std::vector<HpuEvent> events;
    double end=0;
    double evictedMaxTime=-std::numeric_limits<double>::infinity();
    // Conservative warning if an evicted event could belong to the window.
    bool possiblyTruncated(double seconds)const{return evictedMaxTime>=end-seconds;}
};
struct HpuRegisterReply {
    std::uint64_t reads=0,writes=0;
    std::uint32_t value=0;
    int readAxi=-1,writeAxi=-1;
};
class HpuCapture {
    mutable std::mutex mutex_;
    std::deque<HpuEvent> records_;
    std::deque<std::pair<std::int64_t,std::uint64_t>> rateBins_;
    std::array<std::uint64_t,512> histogram_{};
    std::array<std::uint32_t,256> registers_{};
    std::array<int,256> axi_{};
    std::array<bool,256> present_{};
    std::array<HpuRegisterReply,256> replies_{};
    Phase1MonitorCache phase1Monitor_;
    AdcStatusCache adcStatus_;
    std::uint64_t total_=0,clearedAt_=0,revision_=0;
    double peakTime_=-std::numeric_limits<double>::infinity();
    double maxBackward_=0,evictedMaxTime_=-std::numeric_limits<double>::infinity();
    void resetWindowIndex(){peakTime_=evictedMaxTime_=-std::numeric_limits<double>::infinity();maxBackward_=0;}
    TimestampManager localClock_;
public:
    void clear(){std::lock_guard<std::mutex>g(mutex_);records_.clear();rateBins_.clear();histogram_.fill(0);total_=clearedAt_=0;++revision_;resetWindowIndex();localClock_={};}
    void clearHistory(){
        std::lock_guard<std::mutex>g(mutex_);records_.clear();rateBins_.clear();histogram_.fill(0);
        clearedAt_=total_;++revision_;resetWindowIndex();
    }
    HpuHistoryInfo historyInfo()const{
        std::lock_guard<std::mutex>g(mutex_);return {total_,total_-clearedAt_,revision_};
    }
    HpuHistorySnapshot historySnapshot(std::size_t n)const{
        std::lock_guard<std::mutex>g(mutex_);n=std::min(n,records_.size());
        return {{total_,total_-clearedAt_,revision_},{records_.end()-static_cast<std::ptrdiff_t>(n),records_.end()}};
    }
    // Copy only the requested FPGA-time interval. For ordered timestamps use
    // binary search; for reordered packets, bound the reverse scan by the
    // maximum observed backwards displacement, then filter exact timestamps.
    HpuHistoryWindow historyWindow(double sharedEnd,double seconds)const{
        if(!std::isfinite(sharedEnd)||!std::isfinite(seconds)||seconds<=0)
            throw std::invalid_argument("Invalid HPU display window");
        std::lock_guard<std::mutex>g(mutex_);
        HpuHistoryWindow out;
        out.info={total_,total_-clearedAt_,revision_};
        out.end=sharedEnd;out.evictedMaxTime=evictedMaxTime_;
        if(records_.empty())return out;
        // Match the existing legacy display clock (maximum retained time).
        if(!sharedTimestampVersion(records_.back().version)){
            out.end=maxBackward_==0?records_.back().fpgaSeconds:
                std::max_element(records_.begin(),records_.end(),[](const auto& a,const auto& b){return a.fpgaSeconds<b.fpgaSeconds;})->fpgaSeconds;
            out.end=std::max(0.,out.end);
        }
        const double start=out.end-seconds;
        if(maxBackward_==0){
            const auto first=std::lower_bound(records_.begin(),records_.end(),start,[](const HpuEvent& e,double t){return e.fpgaSeconds<t;});
            const auto last=std::upper_bound(first,records_.end(),out.end,[](double t,const HpuEvent& e){return t<e.fpgaSeconds;});
            out.events.assign(first,last);
        }else{
            auto first=records_.end();
            while(first!=records_.begin()){
                const auto prev=std::prev(first);
                // All earlier times are <= prev time + maximum backward displacement.
                if(prev->fpgaSeconds<start-maxBackward_)break;
                first=prev;
            }
            for(auto it=first;it!=records_.end();++it)
                if(it->fpgaSeconds>=start&&it->fpgaSeconds<=out.end)out.events.push_back(*it);
        }
        return out;
    }
    void ingest(const Frame& f,double v3Tick,double sharedTime=std::numeric_limits<double>::quiet_NaN()) {
        if(f.kind!=Kind::Telemetry || f.source!=HPU || f.payload.empty())return;
        std::lock_guard<std::mutex>g(mutex_);
        phase1Monitor_.ingest(f);adcStatus_.ingest(f);
        const auto raw=f.timestamp;
        double t=sharedTime;
        if(!std::isfinite(t)){
            const auto ps=TimestampManager::tickFor(f.version,v3Tick);
            try{t=localClock_.seconds(localClock_.advance(raw,f.version,ps));}
            catch(const TimestampDiscontinuity&){localClock_={};t=localClock_.seconds(localClock_.advance(raw,f.version,ps));}
        }
        if(f.payload[0]==0x40 && f.payload.size()>=5) {
            auto word=be32(f.payload.data()+1);
            HpuEvent e;
            e.hostSeconds=std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
            e.fpgaTime=raw;e.fpgaSeconds=t;
            e.rawEvent=word;e.index=++total_;e.seq=f.seq;e.version=f.version;e.address=int(word&0x1ff);
            if(records_.size()>=250000){
                evictedMaxTime_=std::max(evictedMaxTime_,records_.front().fpgaSeconds);
                records_.pop_front();
            }
            maxBackward_=std::max(maxBackward_,peakTime_-e.fpgaSeconds);
            peakTime_=std::max(peakTime_,e.fpgaSeconds);
            records_.push_back(e);++revision_;++histogram_[std::size_t(e.address)];
            const auto bucket=std::int64_t(std::floor(e.hostSeconds*2.0));
            if(!rateBins_.empty() && rateBins_.back().first==bucket)++rateBins_.back().second;
            else rateBins_.push_back({bucket,1});
            while(rateBins_.size()>64)rateBins_.pop_front();
        } else if(f.payload[0]==0x82&&f.payload.size()>=8){
            Byte a=f.payload[1];registers_[a]=be32(f.payload.data()+4);axi_[a]=f.payload[2];present_[a]=true;
            auto& reply=replies_[a];++reply.reads;reply.value=registers_[a];reply.readAxi=f.payload[2];
        } else if(f.payload[0]==0x81&&f.payload.size()>=4){
            Byte a=f.payload[1];axi_[a]=f.payload[2];
            auto& reply=replies_[a];++reply.writes;reply.writeAxi=f.payload[2];
        }
    }
    std::uint64_t count()const{std::lock_guard<std::mutex>g(mutex_);return total_;}
    std::vector<HpuEvent> recent(std::size_t n)const{
        std::lock_guard<std::mutex>g(mutex_);n=std::min(n,records_.size());return {records_.end()-static_cast<std::ptrdiff_t>(n),records_.end()};
    }
    std::array<int,60> rates(double nowSeconds)const{
        std::lock_guard<std::mutex>g(mutex_);
        std::array<int,60>result{};
        const auto latest=std::int64_t(std::floor(nowSeconds*2.0));
        for(const auto&entry:rateBins_){
            const auto index=entry.first-(latest-59);
            if(index>=0&&index<60)result[std::size_t(index)]=int(std::min<std::uint64_t>(entry.second*2,2000000000));
        }
        return result;
    }
    std::vector<HpuEvent> since(double seconds)const{
        std::lock_guard<std::mutex>g(mutex_);
        auto begin=records_.end();
        while(begin!=records_.begin() && (begin-1)->hostSeconds>=seconds)--begin;
        return {begin,records_.end()};
    }
    std::vector<HpuEvent> all()const{
        std::lock_guard<std::mutex>g(mutex_);return {records_.begin(),records_.end()};
    }
    std::array<std::uint64_t,512> histogram()const{std::lock_guard<std::mutex>g(mutex_);return histogram_;}
    void clearHardwareMonitor(){std::lock_guard<std::mutex>g(mutex_);phase1Monitor_.clear();adcStatus_.clear();}
    Phase1HardwareMonitor hardwareMonitor(std::chrono::milliseconds maxAge)const{
        std::lock_guard<std::mutex>g(mutex_);
        return phase1Monitor_.snapshot(maxAge,Phase1MonitorCache::Clock::now(),std::chrono::seconds(15));
    }
    AdcHardwareStatus adcHardwareStatus(int adc,std::chrono::milliseconds maxAge)const{
        std::lock_guard<std::mutex> g(mutex_);return adcStatus_.snapshot(adc,maxAge);
    }
    HpuRegisterReply registerReply(Byte addr)const{
        std::lock_guard<std::mutex>g(mutex_);return replies_[addr];
    }
    bool getRegister(Byte addr,std::uint32_t&value,int&axi)const{
        std::lock_guard<std::mutex>g(mutex_);if(!present_[addr])return false;
        value=registers_[addr];axi=axi_[addr];return true;
    }
};
} // namespace xu5
