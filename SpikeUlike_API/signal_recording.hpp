#pragma once
#include "binary_recorder.hpp"
namespace xu5 {
// XU5SIG2\0 followed by fixed 32-byte records, big-endian.
// Host ns, tick ps, raw FPGA timestamp, seq, version, source, channel, value.
// ADC channel is 1..12 and value is the 12-bit code. HPU channel is 0,
// value is raw32. ADC masks use bit 0 for CH1.
inline constexpr std::size_t SignalRecordBytes=32;
inline void appendSignalRecord(Bytes& out,const Frame& f,std::uint64_t host,std::uint64_t tickPs,Byte channel,std::uint32_t value){
    put64(out,host);put64(out,tickPs);put64(out,f.timestamp);
    out.insert(out.end(),{f.seq,f.version,f.source,channel});put32(out,value);
}
inline Bytes signalRecord(const Frame& f,std::uint64_t host,std::uint64_t tickPs,Byte channel,std::uint32_t value){
    Bytes out;out.reserve(SignalRecordBytes);appendSignalRecord(out,f,host,tickPs,channel,value);return out;
}
} // namespace xu5
