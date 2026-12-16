#pragma once
#include "protocol.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
namespace xu5 {
class TimestampDiscontinuity : public std::runtime_error {
public:using std::runtime_error::runtime_error;
};
// Shared counter reconstruction. Retain late timestamps, never clamp them.
class TimestampManager {
    bool initialized_=false;
    Byte version_=0;
    std::uint64_t tickPs_=0,host_=0,late_=0,origin64_=0;
    std::int64_t first_=0,high_=0;
public:
    bool initialized()const{return initialized_;}
    Byte version()const{return version_;}
    std::int64_t first()const{return first_;}
    std::int64_t high()const{return high_;}
    std::uint64_t late()const{return late_;}
    double seconds(std::int64_t ticks)const{return double(ticks)*double(tickPs_)*1e-12;}
    static std::uint64_t tickFor(Byte version,double tick){
        if(version==V1)return 1000000000ULL;
        if(version==V4)return 10000ULL; // 100 MHz shared hardware counter
        const long double ps=static_cast<long double>(tick)*1e12L;
        if(version!=V3||!std::isfinite(ps)||ps<.5L||ps>=static_cast<long double>(std::numeric_limits<long long>::max()))
            throw TimestampDiscontinuity("Unsupported FPGA timestamp format or tick");
        return std::uint64_t(std::llround(ps));
    }
    std::int64_t advance(std::uint64_t raw,Byte version,std::uint64_t tickPs,std::uint64_t host=0){
        if(!telemetryVersion(version)||!tickPs||(version==V1&&raw>65535)||
           (version==V3&&raw>0xffffffffULL)||(version==V4&&tickPs!=10000))
            throw TimestampDiscontinuity("Invalid FPGA timestamp");
        const std::int64_t mod=version==V3?(1LL<<32):(1LL<<16),half=mod/2;
        if(!initialized_){
            initialized_=true;version_=version;tickPs_=tickPs;host_=host;
            // Keep the entire unsigned V4 wire timestamp. Subtract an integer
            // origin before converting to seconds, preserving 10 ns detail.
            origin64_=raw;first_=high_=version==V4?0:std::int64_t(raw);return high_;
        }
        if(version!=version_||tickPs!=tickPs_)throw TimestampDiscontinuity("FPGA timestamp format/tick changed");
        if(version==V4){
            const auto distance=raw>=origin64_?raw-origin64_:origin64_-raw;
            if(distance>std::uint64_t(std::numeric_limits<std::int64_t>::max()))
                throw TimestampDiscontinuity("FPGA timestamp span exceeds signed relative range");
            const auto t=raw>=origin64_?std::int64_t(distance):-std::int64_t(distance);
            // V4 has no short wrap epoch. A large backwards jump is still
            // treated as a possible restart, not silently unwrapped.
            if(t<high_){
                if(seconds(high_)-seconds(t)>1.)throw TimestampDiscontinuity("FPGA timestamp regressed by more than 1 s");
                ++late_;
            }else high_=t;
            if(host)host_=host;
            return t;
        }
        // Host time only diagnoses ambiguity. No host-based sample interpolation.
        if(host&&host_&&host>=host_&&double(host-host_)*1e-9>=seconds(half))
            throw TimestampDiscontinuity("FPGA counter epoch ambiguous after long receive gap");
        const auto residue=(high_%mod+mod)%mod;
        auto delta=(std::int64_t(raw)-residue+mod)%mod;
        if(delta==half)throw TimestampDiscontinuity("FPGA counter half-period ambiguity");
        if(delta>half)delta-=mod;
        // Conservative heuristic, not a proof of reset detection.
        if(delta<0&&seconds(-delta)>1.)throw TimestampDiscontinuity("FPGA timestamp regressed by more than 1 s");
        if(delta>0&&high_>std::numeric_limits<std::int64_t>::max()-delta)
            throw TimestampDiscontinuity("FPGA extended counter overflow");
        const auto t=high_+delta;
        if(t<high_)++late_;else high_=t;
        if(host)host_=host;
        return t;
    }
};
}
