#pragma once
#include "protocol.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <optional>

namespace xu5 {
inline constexpr Byte Phase1DebugAddress=0xc0, Phase1DacAddress=0xc4,
    Phase1ProgramAddress=0xc8, Phase1CountAddress=0xcc, Phase1IdAddress=0xd0;
inline constexpr std::array<Byte,5> Phase1MonitorAddresses{{
    Phase1IdAddress,Phase1DebugAddress,Phase1DacAddress,Phase1ProgramAddress,Phase1CountAddress
}};
inline constexpr std::uint32_t Phase1MonitorId=0x534d0001u;
inline constexpr std::uint32_t Phase1PaerRxConfig=0x140a0203u;
inline constexpr std::array<const char*,19> Phase1DebugPins{{
    "AC11","W11","AG13","AE15","Y14","AB15","Y13","AE14","AH13","AB14",
    "W14","AE13","W13","W12","Y12","AB11","AA12","AF13","AH14"
}};
struct Phase1HardwareMonitor {
    bool supported=false;
    std::optional<std::uint32_t> debug, dac, programmer, completedLatches;
    std::optional<std::chrono::steady_clock::time_point> programmerReceived, countReceived, dacReceived;
    std::optional<bool> debugHigh(unsigned index) const {
        if(!supported||!debug||index>=19)return {};
        return ((*debug>>index)&1u)!=0;
    }
    std::optional<bool> dacActive(unsigned dacIndex,unsigned channelIndex) const {
        if(!supported||!dac||dacIndex>=4||channelIndex>=8)return {};
        return ((*dac>>(8*dacIndex+channelIndex))&1u)!=0;
    }
    std::optional<bool> programmerFlag(unsigned index) const {
        if(!supported||!programmer||index>=10)return {};
        return ((*programmer>>index)&1u)!=0;
    }
    std::optional<Byte> marker() const {
        if(!supported||!programmer||programmerFlag(5)!=true)return {};
        return Byte((*programmer>>16)&0xffu);
    }
};
// Access under HpuCapture's mutex. Freshness is measured on the host's monotonic clock.
// These are separate register replies, not a simultaneous FPGA snapshot.
class Phase1MonitorCache {
public:
    using Clock=std::chrono::steady_clock;
private:
    struct Reading {std::uint32_t value; Clock::time_point received;};
    std::array<std::optional<Reading>,5> readings_{};
    std::optional<std::uint32_t> fresh(std::size_t i,Clock::time_point now,
                                      std::chrono::milliseconds maxAge) const {
        const auto& r=readings_[i];
        if(!r||now<r->received||now-r->received>maxAge)return {};
        return r->value;
    }
public:
    void clear(){readings_.fill(std::nullopt);}
    void ingest(const Frame& f,Clock::time_point now=Clock::now()){
        if(f.kind!=Kind::Telemetry||f.source!=HPU||f.payload.size()!=8||f.payload[0]!=0x82)return;
        const auto addr=f.payload[1];
        const auto it=std::find(Phase1MonitorAddresses.begin(),Phase1MonitorAddresses.end(),addr);
        if(it==Phase1MonitorAddresses.end())return;
        const auto i=std::size_t(it-Phase1MonitorAddresses.begin());
        const auto value=be32(f.payload.data()+4);
        if(i==0&&(f.payload[2]!=0||value!=Phase1MonitorId)){clear();return;}
        if(f.payload[2]!=0){readings_[i].reset();return;}
        readings_[i]=Reading{value,now};
    }
    Phase1HardwareMonitor snapshot(std::chrono::milliseconds maxAge,
                                   Clock::time_point now=Clock::now(),
                                   std::optional<std::chrono::milliseconds> idAge={}) const {
        Phase1HardwareMonitor result;
        const auto id=fresh(0,now,idAge.value_or(maxAge));
        if(!id||*id!=Phase1MonitorId)return result;
        result.supported=true;
        result.debug=fresh(1,now,maxAge);
        result.dac=fresh(2,now,maxAge);
        if(result.dac)result.dacReceived=readings_[2]->received;
        result.programmer=fresh(3,now,maxAge);
        result.completedLatches=fresh(4,now,maxAge);
        if(result.completedLatches)result.countReceived=readings_[4]->received;
        if(result.programmer)result.programmerReceived=readings_[3]->received;
        return result;
    }
};
} // namespace xu5
