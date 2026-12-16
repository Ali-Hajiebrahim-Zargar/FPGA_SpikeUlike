#pragma once
#include "binary_recorder.hpp"

namespace xu5 {
// XU5RAW1\0. Records: host Unix ns (u64), direction (0 RX,1 TX),
// transport (0 UDP,1 TCP), byte count (u32), original socket payload.
inline void recordPacket(BinaryRecorder& recorder,bool tx,bool tcp,const Byte* data,std::size_t size){
    if(!recorder.active())return;
    Bytes record;record.reserve(14+size);put64(record,unixNanoseconds());
    record.push_back(Byte(tx));record.push_back(Byte(tcp));put32(record,std::uint32_t(size));
    record.insert(record.end(),data,data+size);recorder.push(std::move(record));
}
}
