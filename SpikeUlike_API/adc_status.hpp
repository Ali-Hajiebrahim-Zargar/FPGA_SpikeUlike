#pragma once
#include "protocol.hpp"
#include <chrono>
#include <optional>

namespace xu5 {
struct AdcStatusReading {
    std::uint32_t value=0;
    std::uint64_t replies=0;
    std::chrono::steady_clock::time_point received{};
};
// Three independently sampled status registers, not an atomic snapshot.
struct AdcHardwareStatus {
    std::array<std::optional<AdcStatusReading>,3> fields{};
    std::optional<Byte> activePairs()const{
        if(!fields[0])return {};
        return adcPairMaskFromWire(Byte(fields[0]->value>>24));
    }
    std::optional<bool> busy()const{
        if(!fields[0])return {};
        return (fields[0]->value&(1u<<17))!=0;
    }
    std::optional<bool> configurationError()const{
        if(!fields[0])return {};
        return (fields[0]->value&(1u<<16))!=0;
    }
    std::optional<std::uint16_t> fifoLevel()const{
        if(!fields[0])return {};
        return std::uint16_t(fields[0]->value);
    }
    std::optional<std::uint32_t> period()const{
        if(!fields[1])return {};
        return fields[1]->value;
    }
    std::optional<std::uint32_t> droppedConversions()const{
        if(!fields[2])return {};
        return fields[2]->value;
    }
    bool complete()const{return fields[0]&&fields[1]&&fields[2];}
};
inline bool isAdcStatusFrame(const Frame& f){
    return f.kind==Kind::Telemetry&&f.version==V4&&f.source==HPU&&f.payload.size()==8&&
           f.payload[0]==0x83&&f.payload[1]<12&&!f.payload[2]&&!f.payload[3];
}
// Access under the existing HpuCapture mutex. No polling or network I/O.
class AdcStatusCache {
public:
    using Clock=std::chrono::steady_clock;
private:
    std::array<AdcHardwareStatus,4> status_{};
    std::array<std::uint64_t,12> replies_{};
public:
    void clear(){status_={};} // keep monotonically increasing reply counts
    void ingest(const Frame& f,Clock::time_point now=Clock::now()){
        if(!isAdcStatusFrame(f))return;
        const auto selector=f.payload[1];
        status_[selector/3].fields[selector%3]=AdcStatusReading{
            be32(f.payload.data()+4),++replies_[selector],now};
    }
    AdcHardwareStatus snapshot(int adc,std::chrono::milliseconds maxAge,Clock::time_point now=Clock::now())const{
        if(adc<1||adc>4)throw std::invalid_argument("ADC number must be 1..4");
        auto result=status_[adc-1];
        for(auto& f:result.fields)if(f&&(now<f->received||now-f->received>maxAge))f.reset();
        return result;
    }
};
}
