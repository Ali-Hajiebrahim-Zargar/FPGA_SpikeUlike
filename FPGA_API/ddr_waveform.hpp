#pragma once
#include "protocol.hpp"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <optional>

namespace xu5 {
constexpr std::uint32_t DdrDacClockHz=100000000, DdrDacMinPeriod=160;
constexpr std::size_t DdrMaxSamples=512u*1024u*1024u/2u, DdrChunkSamples=124;
enum class DdrOp : Byte { Start=0x21, Query=0x22, Stop=0x23, Begin=0x30, Chunk=0x31, Commit=0x32, Abort=0x33 };
struct DdrUploadInfo {std::uint32_t period=0,samples=0,crc=0;bool loop=false;};
struct DdrReply {
    Byte dac=0, token=0, status=0, argument=0, flags=0, faults=0;
    DdrOp op{};
    bool ps=false;
    std::uint32_t total=0, applied=0, remaining=0; // applied = received for PS upload ACKs
    std::uint64_t timestamp=0;
    std::optional<DdrUploadInfo> upload; // host-side descriptor on confirmed COMMIT only
    bool ddr()const{return flags&1;}
    bool looping()const{return flags&2;}
    bool armed()const{return flags&4;}
    bool running()const{return flags&8;}
    bool finished()const{return flags&16;}
    bool stopped()const{return flags&32;}
    bool faulted()const{return flags&64;}
    bool timestampValid()const{return !ps&&(flags&128);}
};
inline std::optional<DdrReply> decodeDdrReply(const Frame& f){
    if(f.kind!=Kind::Telemetry||f.version!=V4||f.source<1||f.source>4||
       f.payload.size()!=20||f.payload[6]||f.payload[7])return {};
    const auto& p=f.payload;
    const auto op=Byte(p[0]^0x80);
    if(!(p[0]&0x80)||!((op>=0x21&&op<=0x23)||(op>=0x30&&op<=0x33)))return {};
    const bool ps=firmwareWaveformReply(f);
    if(op>=0x30&&!ps)return {};
    // PS can also reject a control request; only PL can confirm its success.
    if(op<=0x23&&ps&&!p[2])return {};
    return DdrReply{f.source,p[1],p[2],p[3],p[4],p[5],DdrOp(op),ps,
        be32(p.data()+8),be32(p.data()+12),be32(p.data()+16),f.timestamp,{}};
}
inline std::uint32_t ddrCrc(const std::vector<std::uint16_t>& samples){
    std::uint32_t crc=0xffffffffu;
    for(auto code:samples)for(Byte b:{Byte(code>>8),Byte(code)}){
        crc^=b;
        for(int i=0;i<8;++i)crc=(crc>>1)^(0xedb88320u&(0u-(crc&1u)));
    }
    return crc^0xffffffffu;
}
struct DdrRequest {
    Byte dac;
    Bytes payload;
    std::uint32_t minProgress=0;
    bool matches(const DdrReply& r)const{
        return r.dac==dac&&Byte(r.op)==payload[0]&&r.argument==payload[1]&&r.token==payload[2]&&
            (r.status||r.applied>=minProgress);
    }
};
inline std::uint32_t ddrMask(int dac,Byte mask){
    if(dac<1||dac>4||!mask)throw std::invalid_argument("Invalid DAC number or channel mask");
    return std::uint32_t(mask)<<(8*(dac-1));
}
inline Byte ddrChannelMask(int ch){
    if(ch<0||ch>7)throw std::invalid_argument("DAC channel must be 0..7");
    return Byte(1u<<ch);
}
// One outstanding request. Ingest is called by the existing network worker.
class DdrMailbox {
    std::mutex mutex_;
    std::condition_variable cv_;
    std::optional<DdrRequest> request_;
    std::optional<DdrReply> reply_;
public:
    void arm(const DdrRequest& request){
        std::lock_guard<std::mutex> lock(mutex_);
        request_=request;reply_.reset();
    }
    void ingest(const DdrReply& reply){
        std::lock_guard<std::mutex> lock(mutex_);
        if(request_&&!reply_&&request_->matches(reply)){reply_=reply;cv_.notify_one();}
    }
    void cancel(){
        std::lock_guard<std::mutex> lock(mutex_);
        request_.reset();reply_.reset();cv_.notify_one();
    }
    std::optional<DdrReply> wait(std::chrono::milliseconds timeout){
        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait_for(lock,timeout,[&]{return reply_||!request_;});
        auto result=reply_;request_.reset();reply_.reset();return result;
    }
};
// Blocking, serialized transaction engine. No Qt dependency, no waveform copy.
// Reservation bits are conservative, retained after a lost connection until STOP.
class DdrPlayback {
public:
    using Session=std::function<std::uint64_t()>;
    using Exchange=std::function<std::optional<DdrReply>(const DdrRequest&,std::uint64_t)>;
    using Cancel=std::function<bool()>;
    using Progress=std::function<void(std::uint32_t received,std::uint32_t total)>;
private:
    Session session_;
    Exchange exchange_;
    std::mutex mutex_;
    std::atomic<std::uint32_t> reserved_{0};
    std::uint32_t committed_=0;
    std::atomic<std::uint32_t> startable_{0};
    std::atomic<std::uint64_t> epoch_{0};
    Byte token_=0;
    std::uint64_t session(){
        const auto now=session_();
        if(now!=epoch_.load()){committed_=0;startable_=0;epoch_=now;}
        if(!now)throw std::runtime_error("DDR playback requires V4 telemetry on a verified UDP connection");
        return now;
    }
    DdrReply request(const DdrRequest& req,std::uint64_t epoch,bool retry=false){
        for(int i=0;i<(retry?2:1);++i){
            if(session_()!=epoch)throw std::runtime_error("DDR connection changed; hardware state unknown");
            auto r=exchange_(req,epoch);
            if(session_()!=epoch)throw std::runtime_error("DDR connection changed; hardware state unknown");
            if(r&&req.matches(*r))return *r;
        }
        throw std::runtime_error("DDR command acknowledgement timed out; hardware state may be unknown");
    }
    static void accepted(const DdrReply& r){
        if(r.status)throw std::runtime_error("DDR firmware rejected opcode "+std::to_string(Byte(r.op))+
            " (status "+std::to_string(r.status)+")");
    }
    static void progress(const DdrReply& r,std::uint32_t total,std::uint32_t received){
        accepted(r);
        if(!r.ps||r.total!=total||r.applied!=received||r.remaining!=total-received)
            throw std::runtime_error("Unexpected DDR upload progress");
    }
public:
    DdrPlayback(Session session,Exchange exchange):session_(std::move(session)),exchange_(std::move(exchange)){}
    std::uint32_t reserved()const{return reserved_.load();}
    std::uint32_t startable()const{const auto now=session_();return now&&now==epoch_.load()?startable_.load():0;}
    template<class Send> auto legacy(std::uint32_t mask,Send send){
        std::lock_guard<std::mutex> lock(mutex_);
        if(reserved()&mask)throw std::runtime_error("DDR channel reserved or uncertain; use coordinated DDR STOP first");
        return send();
    }
    DdrReply upload(int dac,int ch,std::uint32_t period,const std::vector<std::uint16_t>& samples,bool loop=false,Cancel cancel={},Progress report={}){
        const auto bit=ddrMask(dac,ddrChannelMask(ch));
        if(period<DdrDacMinPeriod||samples.empty()||samples.size()>DdrMaxSamples)
            throw std::invalid_argument("DDR waveform requires 1..268435456 samples and period >=160 ticks");
        std::lock_guard<std::mutex> lock(mutex_);
        const auto epoch=session();
        if(reserved()&bit)throw std::runtime_error("DDR channel already reserved or uncertain; STOP before uploading");
        const auto count=std::uint32_t(samples.size());
        if(report)report(0,count);
        const auto token=++token_;
        Bytes begin{Byte(DdrOp::Begin),Byte(ch),token,Byte(loop)};
        const auto crc=ddrCrc(samples);
        put32(begin,period);put32(begin,count);put32(begin,crc);
        const auto checkCancel=[&]{if(cancel&&cancel())throw std::runtime_error("DDR upload canceled");};
        checkCancel();
        reserved_.fetch_or(bit);committed_&=~bit;startable_&=~bit;
        bool abortAllowed=true;
        try{
            const auto b=request({Byte(dac),std::move(begin)},epoch,true);
            if(b.status){
                abortAllowed=false;
                // Busy may indicate a pre-existing reservation. Do not release it.
                if(b.status==1||b.status==3||b.status==6)reserved_.fetch_and(~bit);
                accepted(b);
            }
            progress(b,count,0);
            for(std::uint32_t offset=0;offset<count;){
                checkCancel();
                const auto n=std::min<std::uint32_t>(DdrChunkSamples,count-offset);
                Bytes chunk{Byte(DdrOp::Chunk),Byte(ch),token};chunk.reserve(7+2*n);put32(chunk,offset);
                for(std::uint32_t i=0;i<n;++i){const auto s=samples[offset+i];chunk.push_back(Byte(s>>8));chunk.push_back(Byte(s));}
                offset+=n;
                progress(request({Byte(dac),std::move(chunk),offset},epoch,true),count,offset);
                if(report)report(offset,count);
            }
            checkCancel();
            // After COMMIT is sent, the slot may be published even if its ACK is lost.
            abortAllowed=false;
            auto result=request({Byte(dac),{Byte(DdrOp::Commit),Byte(ch),token},count},epoch,true);
            progress(result,count,count);
            committed_|=bit;startable_|=bit;
            result.upload=DdrUploadInfo{period,count,crc,loop};
            return result;
        }catch(...){
            if(abortAllowed&&session_()==epoch){
                try{
                    const auto a=request({Byte(dac),{Byte(DdrOp::Abort),Byte(ch),token}},epoch,true);
                    progress(a,0,0);reserved_.fetch_and(~bit);
                }catch(...){/* reservation remains uncertain; explicit STOP required */}
            }
            throw;
        }
    }
    DdrReply start(int dac,Byte mask){
        const auto bits=ddrMask(dac,mask);
        std::lock_guard<std::mutex> lock(mutex_);
        const auto epoch=session();
        if((startable_.load()&bits)!=bits)throw std::runtime_error("START requires a confirmed upload in this session and an armed waveform");
        // Do not allow another START after an ambiguous acknowledgement without a fresh query.
        startable_&=~bits;
        const auto r=request({Byte(dac),{Byte(DdrOp::Start),mask,++token_}},epoch);
        accepted(r);return r;
    }
    DdrReply query(int dac,int ch){
        const auto bit=ddrMask(dac,ddrChannelMask(ch));
        std::lock_guard<std::mutex> lock(mutex_);
        const auto epoch=session();
        const auto r=request({Byte(dac),{Byte(DdrOp::Query),Byte(ch),++token_}},epoch);
        accepted(r);
        if(r.ddr()&&!r.stopped())reserved_.fetch_or(bit);
        if((committed_&bit)&&r.ddr()&&r.armed()&&!r.running()&&!r.stopped()&&!r.faulted())startable_|=bit;
        else startable_&=~bit;
        return r;
    }
    DdrReply stop(int dac,Byte mask){
        const auto bits=ddrMask(dac,mask);
        std::lock_guard<std::mutex> lock(mutex_);
        const auto epoch=session();
        reserved_.fetch_or(bits);committed_&=~bits;startable_&=~bits;
        const auto r=request({Byte(dac),{Byte(DdrOp::Stop),mask,++token_}},epoch);
        accepted(r);reserved_.fetch_and(~bits);return r;
    }
};
} // namespace xu5
