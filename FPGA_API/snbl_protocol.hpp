#pragma once
#include "protocol.hpp"
#include <deque>
#include <mutex>
#include <optional>

namespace xu5 {
enum class SnblOp : Byte { Pins=1, PinMap=2, Arm=3, Disarm=4, Manual=5, TaxelMap=6, ReadMap=7, RxStatus=8 };
inline Bytes snblCommand(Byte seq, SnblOp op, std::uint32_t txid, const Bytes& args={}) {
    constexpr std::array<std::size_t,8> sizes{{0,13,1,0,1,10,0,0}};
    auto code=Byte(op);
    if(code<1||code>8||args.size()!=sizes[code-1])throw std::invalid_argument("Invalid SNBL command length/opcode");
    if((op==SnblOp::Arm&&args[0]>1)||(op==SnblOp::PinMap&&((args[0]&0xf0)||(args[10]&0xf8)))||
       (op==SnblOp::TaxelMap&&((args[0]&0xfc)||args[9]>1)))throw std::invalid_argument("Invalid SNBL reserved bits");
    if(op==SnblOp::PinMap){
        unsigned seen=0;
        for(int i=0;i<11;++i){unsigned n=(args[5-i/2]>>((i%2)*4))&15u;
            if(n>=11||(seen&(1u<<n)))throw std::invalid_argument("Input mapping must be a permutation");seen|=1u<<n;}
        seen=0;
        for(int i=0;i<8;++i){unsigned n=(args[9-i/2]>>((i%2)*4))&15u;
            if(n>=8||(seen&(1u<<n)))throw std::invalid_argument("Output mapping must be a permutation");seen|=1u<<n;}
    }
    if(op==SnblOp::Manual){unsigned first=args[0]&15u;if((first&&(first&(first-1)))||((args[0]&0x30)==0x30))throw std::invalid_argument("FIRST must be zero/one-hot; T0/T1 mutually exclusive");}
    Bytes p{code};put32(p,txid);p.insert(p.end(),args.begin(),args.end());return buildCommand(SNBL,seq,p);
}
struct SnblReply { Byte op=0,status=0;std::uint32_t txid=0;std::uint64_t time=0;Bytes data; };
struct SnblEvent {std::uint64_t start=0,end=0;Byte polarity=0,address=0,classification=0,taxel=0,upstream=0;std::uint32_t epoch=0;};
inline std::optional<SnblReply> decodeSnblReply(const Frame& f){
    if(f.kind!=Kind::Telemetry||f.version!=V4||f.source!=SNBL||f.payload.size()!=31||f.payload[0]!=0x51)return {};
    const auto& p=f.payload;return SnblReply{p[1],p[6],be32(p.data()+2),f.timestamp,Bytes(p.begin()+7,p.end())};
}
inline std::optional<SnblEvent> decodeSnblEvent(const Frame& f){
    if(f.kind!=Kind::Telemetry||f.version!=V4||f.source!=SNBL||f.payload.size()!=17||f.payload[0]!=0x50)return {};
    const auto& p=f.payload;const auto end=be64(p.data()+9);
    if(!(p[1]&127)||p[2]>3||p[3]>66||p[4]>127||end<f.timestamp)return {};
    if((p[2]==0&&(p[3]||p[4]||be32(p.data()+5)))||
       (p[2]==1&&(!p[3]||p[4]))||(p[2]==2&&(p[3]||p[4]))||
       (p[2]==3&&(p[3]||!p[4])))return {};
    return SnblEvent{f.timestamp,end,Byte(p[1]>>7),Byte(p[1]&127),p[2],p[3],p[4],be32(p.data()+5)};
}
struct SnblBatch {
    std::uint64_t generation=0,total=0,dropped=0,invalid=0;
    std::vector<SnblReply> replies;
    std::vector<SnblEvent> events;
};
class SnblInbox {
    std::mutex mutex_;
    std::deque<SnblReply> replies_;
    std::deque<SnblEvent> events_;
    std::uint64_t generation_=0,total_=0,dropped_=0,invalid_=0;
public:
    void clear(){std::lock_guard<std::mutex> l(mutex_);++generation_;total_=dropped_=invalid_=0;replies_.clear();events_.clear();}
    void ingest(const Frame& f){
        std::lock_guard<std::mutex> l(mutex_);
        if(auto r=decodeSnblReply(f)){if(replies_.size()==128){replies_.pop_front();++dropped_;}replies_.push_back(std::move(*r));}
        else if(auto e=decodeSnblEvent(f)){++total_;if(events_.size()==4096){events_.pop_front();++dropped_;}events_.push_back(*e);}
        else ++invalid_;
    }
    SnblBatch drain(){
        std::lock_guard<std::mutex> l(mutex_);
        SnblBatch b{generation_,total_,dropped_,invalid_,{replies_.begin(),replies_.end()},{events_.begin(),events_.end()}};
        replies_.clear();events_.clear();return b;
    }
};
}
