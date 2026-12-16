#pragma once
#include "protocol.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace xu5 {
struct TelemetrySequenceStats {
    std::uint64_t frames=0,skips=0,repeated=0,ambiguous=0,baselines=0;
};
// V3/V4 RTL uses one shared 8-bit sequence across every source. These
// are adjacent observed sequence differences, not proven lost/duplicate
// packets. Reordering, restart and jumps of 256 or more are indistinguishable.
class TelemetrySequenceTracker {
    TelemetrySequenceStats stats_{};
    bool initialized_=false;
    Byte last_=0,version_=0;
public:
    void resetBaseline(){initialized_=false;}
    void observe(const Frame& frame){
        if(frame.kind!=Kind::Telemetry||firmwareWaveformReply(frame))return;
        // Legacy V1 firmware's sequence scope is not established.
        if(!sharedTimestampVersion(frame.version)){resetBaseline();return;}
        if(version_!=frame.version){resetBaseline();version_=frame.version;}
        ++stats_.frames;
        if(!initialized_){++stats_.baselines;initialized_=true;}
        else{
            const unsigned delta=(unsigned(frame.seq)+256u-unsigned(last_))&255u;
            if(delta==0)++stats_.repeated;
            else if(delta>=128)++stats_.ambiguous;
            else if(delta>1)stats_.skips+=delta-1;
        }
        last_=frame.seq;
    }
    TelemetrySequenceStats stats()const{return stats_;}
};
struct TimestampDiagnostics {
    std::uint64_t heartbeatResets=0,clockResets=0;
    std::string lastReason;
};
inline constexpr std::size_t AdcTimingSnapshotLimit=4096;
struct AdcTimingStats {
    std::size_t samples=0,positiveIntervals=0,repeatedTimes=0,backwardSteps=0;
    double spanSeconds=0,receivedRateHz=0,medianSeconds=0,p99Seconds=0,maxSeconds=0;
};
// Snapshot in receive order. Sorting the copied timestamps avoids inflating
// gaps around late frames; repeated times and backward arrivals are counted
// separately. Rate counts received samples over the observed FPGA time span,
// not conversion frequency. No interpolation or history mutation.
template<class Samples> AdcTimingStats summarizeAdcTiming(const Samples& samples){
    AdcTimingStats result;
    std::vector<double> times;times.reserve(samples.size());
    for(const auto& sample:samples)if(std::isfinite(sample.t)){
        if(!times.empty()&&sample.t<times.back())++result.backwardSteps;
        times.push_back(sample.t);
    }
    result.samples=times.size();
    if(times.size()<2)return result;
    std::sort(times.begin(),times.end());
    result.spanSeconds=times.back()-times.front();
    if(result.spanSeconds>0)result.receivedRateHz=double(times.size()-1)/result.spanSeconds;
    std::vector<double> intervals;intervals.reserve(times.size()-1);
    for(std::size_t i=1;i<times.size();++i){
        const double dt=times[i]-times[i-1];
        if(dt>0)intervals.push_back(dt);else ++result.repeatedTimes;
    }
    result.positiveIntervals=intervals.size();
    if(intervals.empty())return result;
    std::sort(intervals.begin(),intervals.end());
    const auto n=intervals.size();
    result.medianSeconds=intervals[n/2]*0.5+intervals[(n-1)/2]*0.5;
    result.p99Seconds=intervals[(99*n+99)/100-1]; // nearest rank
    result.maxSeconds=intervals.back();
    return result;
}
} // namespace xu5
