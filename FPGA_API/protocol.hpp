#pragma once
// Mercury XU5 / PE1 application wire protocol. Standard C++17, no Qt dependency.
// Mirrors the Python V4 command formats: V1 TC, V2 Spike extension, V1/V3/V4 TM.
#include <array>
#include <cmath>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include <algorithm>

namespace xu5 {
using Byte = std::uint8_t;
using Bytes = std::vector<Byte>;
constexpr Byte V1=0x01, V2=0x02, V3=0x03, V4=0x04, SPIKE=0x00, HPU=0x09, SNBL=0x0a;
constexpr std::size_t MaxSpikeBytes=422;
constexpr int Pairs=6, Channels=12, Sources=4;
constexpr std::array<std::pair<int,int>,6> ChannelPairs{{{1,7},{2,8},{3,9},{4,10},{5,11},{6,12}}};
constexpr std::array<std::uint16_t,64> Adc3Lut{{
 0x800,0x8B0,0x95F,0xA0B,0xAB1,0xB51,0xBE8,0xC76,
 0xCF9,0xD6F,0xDD9,0xE33,0xE7F,0xEBA,0xEE5,0xEFF,
 0xF08,0xEFF,0xEE5,0xEBA,0xE7F,0xE33,0xDD9,0xD6F,
 0xCF9,0xC76,0xBE8,0xB51,0xAB1,0xA0B,0x95F,0x8B0,
 0x800,0x750,0x6A1,0x5F5,0x54F,0x4AF,0x418,0x38A,
 0x307,0x291,0x227,0x1CD,0x181,0x146,0x11B,0x101,
 0x0F8,0x101,0x11B,0x146,0x181,0x1CD,0x227,0x291,
 0x307,0x38A,0x418,0x4AF,0x54F,0x5F5,0x6A1,0x750
}};

inline bool sourceValid(Byte b) { return b<=HPU; }
inline bool commandSourceValid(Byte b) { return b<=SNBL; }
inline bool v4SourceValid(Byte b) { return b<=SNBL; }
inline std::uint16_t be16(const Byte *p) {
    return (std::uint16_t(p[0])<<8)|std::uint16_t(p[1]);
}
inline std::uint32_t be32(const Byte *p) {
    return (std::uint32_t(p[0])<<24)|(std::uint32_t(p[1])<<16)|
           (std::uint32_t(p[2])<<8)|std::uint32_t(p[3]);
}
inline bool telemetryVersion(Byte v){return v==V1||v==V3||v==V4;}
inline bool sharedTimestampVersion(Byte v){return v==V3||v==V4;}
inline std::uint64_t be64(const Byte* p){
    return (std::uint64_t(be32(p))<<32)|be32(p+4);
}
inline void put32(Bytes& v, std::uint32_t x) {
    v.push_back(Byte((x>>24)&255)); v.push_back(Byte((x>>16)&255));
    v.push_back(Byte((x>>8)&255)); v.push_back(Byte(x&255));
}
inline void put64(Bytes& v,std::uint64_t x){
    put32(v,std::uint32_t(x>>32));put32(v,std::uint32_t(x));
}
inline Bytes buildCommand(Byte source, Byte seq, const Bytes& payload) {
    if (!commandSourceValid(source)) throw std::invalid_argument("Invalid source 0x00..0x0A");
    if (payload.empty()) throw std::invalid_argument("Payload must not be empty");
    Bytes out;
    if (payload.size() <= 256) {
        out={V1,seq,source,Byte(payload.size()-1)};
    } else {
        if(source!=SPIKE || payload.size()>MaxSpikeBytes)
            throw std::invalid_argument("V2 payload allowed only for Spike (257..422 bytes)");
        const auto len=payload.size()-1;
        out={V2,seq,SPIKE,Byte((len>>8)&255),Byte(len&255)};
    }
    out.insert(out.end(),payload.begin(),payload.end());
    return out;
}
// Phase 2 AD7266 driver: one conversion for each enabled pair in round-robin
// order. Each conversion yields two samples, one per channel in that pair.
inline constexpr std::uint32_t AdcClockHz=100000000, AdcMinPeriod=338, AdcDefaultPeriod=1000;
inline unsigned adcPairCount(Byte mask){
    if(mask>0x3f)throw std::invalid_argument("Invalid ADC pair mask");
    unsigned n=0;for(;mask;mask=Byte(mask>>1))n+=mask&1u;
    return n;
}
inline Byte adcWireMask(Byte pairMask){
    adcPairCount(pairMask);
    Byte wire=0;
    for(int i=0;i<6;++i)if(pairMask&(1u<<i))wire|=Byte(0x80u>>i);
    return wire;
}
inline Byte adcPairMaskFromWire(Byte wire){
    Byte mask=0;for(int i=0;i<6;++i)if(wire&(0x80u>>i))mask|=Byte(1u<<i);
    return mask;
}
inline std::uint32_t adcPeriodForChannelRate(Byte pairMask,double hz){
    const auto pairs=adcPairCount(pairMask);
    if(!pairs||!std::isfinite(hz)||hz<=0)
        throw std::invalid_argument("ADC rate requires enabled pairs and a positive finite channel rate");
    const double period=double(AdcClockHz)/(hz*pairs);
    if(!std::isfinite(period)||period<AdcMinPeriod||period>std::numeric_limits<std::uint32_t>::max())
        throw std::invalid_argument("ADC channel rate outside supported range for enabled pairs");
    return std::uint32_t(std::llround(period));
}
inline double adcChannelRate(Byte pairMask,std::uint32_t period){
    const auto pairs=adcPairCount(pairMask);
    return pairs&&period>=AdcMinPeriod?double(AdcClockHz)/period/pairs:0.;
}
inline Bytes adcCommand(Byte source, Byte seq, Byte pairMask) {
    if(source<5 || source>8) throw std::invalid_argument("ADC source must be 5..8");
    // Preserve the one-byte legacy mask command.
    return buildCommand(source,seq,{adcWireMask(pairMask)});
}
inline Bytes adcCommand(Byte source,Byte seq,Byte pairMask,std::uint32_t period){
    if(source<5||source>8||period<AdcMinPeriod)
        throw std::invalid_argument("Invalid ADC source or conversion period");
    Bytes payload{adcWireMask(pairMask)};put32(payload,period);
    return buildCommand(source,seq,payload);
}
enum class AdcStatusField : Byte {State=0,Period=1,Dropped=2};
inline Bytes adcStatusCommand(Byte seq,int adc,AdcStatusField field){
    if(adc<1||adc>4||Byte(field)>2)throw std::invalid_argument("Invalid ADC status selector");
    return buildCommand(HPU,seq,{0x03,Byte((adc-1)*3+Byte(field))});
}
inline Bytes hpuRead(Byte seq, Byte addr) { return buildCommand(HPU,seq,{0x02,addr}); }
inline Bytes hpuWrite(Byte seq,Byte addr,std::uint32_t data,Byte strobe=0x0f) {
    Bytes payload{0x01,addr,Byte(strobe&15),0x00};
    put32(payload,data);
    return buildCommand(HPU,seq,payload);
}
inline Bytes dacLoad(Byte seq, Byte source, Byte channel, Byte flags,
                     std::uint32_t period, const std::vector<std::uint16_t>& samples) {
    if(source<1 || source>4 || channel>7 || period==0 || samples.empty() || samples.size()>125)
        throw std::invalid_argument("Invalid DAC settings");
    if((flags&3)==3) throw std::invalid_argument("AUTO_START and ARM_ONLY conflict");
    Bytes payload{channel,flags}; put32(payload,period);
    for(auto code:samples) { payload.push_back(Byte(code>>8)); payload.push_back(Byte(code)); }
    return buildCommand(source,seq,payload);
}
enum class Kind {Telemetry,CommandEcho};
struct Frame {
    Kind kind=Kind::Telemetry;
    Byte version=0, seq=0, source=0, lenM1=0;
    std::uint64_t timestamp=0;
    Bytes payload;
    std::size_t total=0;
};
// PS waveform replies have their own sequence and no hardware timestamp.
inline bool firmwareWaveformReply(const Frame& f){
    if(f.kind!=Kind::Telemetry||f.version!=V4||f.source<1||f.source>4||
       f.timestamp!=0||f.payload.size()!=20)return false;
    const auto op=f.payload[0];
    return ((op>=0xa0&&op<=0xb3)||(op>=0x80&&op<=0x87))&&
        f.payload[4]==0&&f.payload[5]==0&&f.payload[6]==0&&f.payload[7]==0;
}
// Hardware DAC status can carry a historical LDAC timestamp; it is not
// evidence of the current FPGA counter, though it still consumes a PL sequence.
inline bool sharedClockObservation(const Frame& f){
    return f.kind==Kind::Telemetry&&sharedTimestampVersion(f.version)&&f.source!=SNBL&&
        !(f.version==V4&&f.source>=1&&f.source<=4&&f.payload.size()==20&&
          ((f.payload[0]>=0xa0&&f.payload[0]<=0xb3)||(f.payload[0]>=0x80&&f.payload[0]<=0x87)));
}
inline std::vector<Frame> frameCandidates(const Byte* bytes, std::size_t count) {
    std::vector<Frame> frames;
    if(!bytes || !count) return frames;
    const Byte v=bytes[0];
    if(v==V4) {
        if(count>=12 && v4SourceValid(bytes[10])) {
            const std::size_t sz=std::size_t(bytes[11])+1,total=12+sz;
            if(total<=count) frames.push_back({Kind::Telemetry,V4,bytes[1],bytes[10],bytes[11],be64(bytes+2),Bytes(bytes+12,bytes+total),total});
        }
    } else if(v==V3) {
        if(count>=8 && sourceValid(bytes[6])) {
            const std::size_t sz=std::size_t(bytes[7])+1, total=8+sz;
            if(total<=count) frames.push_back({Kind::Telemetry,V3,bytes[1],bytes[6],bytes[7],be32(bytes+2),Bytes(bytes+8,bytes+total),total});
        }
    } else if(v==V2) {
        if(count>=6 && bytes[2]==SPIKE) {
            const std::size_t sz=std::size_t(be16(bytes+3))+1,total=5+sz;
            if(sz>=257 && sz<=MaxSpikeBytes && total<=count)
                frames.push_back({Kind::CommandEcho,V2,bytes[1],SPIKE,0,0,Bytes(bytes+5,bytes+total),total});
        }
    } else if(v==V1) {
        if(count>=4 && commandSourceValid(bytes[2])) {
            const std::size_t sz=std::size_t(bytes[3])+1,total=4+sz;
            if(total<=count) frames.push_back({Kind::CommandEcho,V1,bytes[1],bytes[2],bytes[3],0,Bytes(bytes+4,bytes+total),total});
        }
        if(count>=6 && sourceValid(bytes[4])) {
            const std::size_t sz=std::size_t(bytes[5])+1,total=6+sz;
            if(total<=count) frames.push_back({Kind::Telemetry,V1,bytes[1],bytes[4],bytes[5],be16(bytes+2),Bytes(bytes+6,bytes+total),total});
        }
    }
    return frames;
}
inline Bytes rebuildRaw(const Frame&f){
    Bytes raw;
    if(f.version==V4 && f.kind==Kind::Telemetry){
        raw={V4,f.seq};put64(raw,f.timestamp);
        raw.push_back(f.source);raw.push_back(f.lenM1);
    }else if(f.version==V3 && f.kind==Kind::Telemetry){
        raw={V3,f.seq};put32(raw,std::uint32_t(f.timestamp));
        raw.push_back(f.source);raw.push_back(f.lenM1);
    }else if(f.version==V2 && f.kind==Kind::CommandEcho){
        const auto size=f.payload.size()-1;
        raw={V2,f.seq,SPIKE,Byte(size>>8),Byte(size&255)};
    }else if(f.version==V1 && f.kind==Kind::Telemetry){
        raw={V1,f.seq,Byte(f.timestamp>>8),Byte(f.timestamp),f.source,f.lenM1};
    }else if(f.version==V1 && f.kind==Kind::CommandEcho){
        raw={V1,f.seq,f.source,f.lenM1};
    }
    raw.insert(raw.end(),f.payload.begin(),f.payload.end());return raw;
}
inline bool parseDatagram(const Byte* bytes,std::size_t count,Frame& out) {
    auto frames=frameCandidates(bytes,count);
    for(const auto& f:frames) if(f.total==count && f.kind==Kind::Telemetry){out=f;return true;}
    for(const auto& f:frames) if(f.total==count){out=f;return true;}
    return false;
}
// TCP has no frame boundary. Follow the Python decoder's "prefer complete TM" rule;
// with ambiguous V1 incomplete data, defer for a possible V1 TM frame.
class StreamParser {
    Bytes buf_;
public:
    void clear(){buf_.clear();}
    std::size_t pending() const{return buf_.size();}
    std::vector<Frame> feed(const Byte* p,std::size_t n,std::uint64_t& parseErrors) {
        if(n>65536 || buf_.size()+n>65536){ buf_.clear();++parseErrors;return {}; }
        buf_.insert(buf_.end(),p,p+n);
        std::vector<Frame> out;
        while(!buf_.empty()) {
            Byte v=buf_[0];
            if(v!=V1&&v!=V2&&v!=V3&&v!=V4){buf_.erase(buf_.begin());++parseErrors;continue;}
            if(v==V2 && buf_.size()>=5 &&
                (buf_[2]!=SPIKE || std::size_t(be16(buf_.data()+3))+1>MaxSpikeBytes || std::size_t(be16(buf_.data()+3))+1<257)) {
                buf_.erase(buf_.begin()); ++parseErrors;continue;
            }
            if((v==V3 && buf_.size()>=8 && !sourceValid(buf_[6]))||
               (v==V4 && buf_.size()>=12 && !v4SourceValid(buf_[10]))) {buf_.erase(buf_.begin());++parseErrors;continue;}
            auto candidates=frameCandidates(buf_.data(),buf_.size());
            if(candidates.empty()) {
                // V1: malformed source after minimum header is evidence to resync.
                if(v==V1 && buf_.size()>=6 && !commandSourceValid(buf_[2]) && !sourceValid(buf_[4])){
                    buf_.erase(buf_.begin());++parseErrors;continue;
                }
                break;
            }
            const auto it=std::find_if(candidates.begin(),candidates.end(),[](const Frame& f){return f.kind==Kind::Telemetry;});
            Frame f = it==candidates.end()?candidates.front():*it;
            out.push_back(std::move(f));
            buf_.erase(buf_.begin(),buf_.begin()+static_cast<std::ptrdiff_t>(out.back().total));
        }
        return out;
    }
};
inline std::string hex(const Bytes& bytes,std::size_t limit=4096) {
    const char* d="0123456789ABCDEF";
    std::string out; out.reserve(std::min(bytes.size(),limit)*3);
    for(std::size_t i=0;i<std::min(bytes.size(),limit);++i) {
        if(i)out+=' ';
        out+=d[bytes[i]>>4];out+=d[bytes[i]&15];
    }
    if(bytes.size()>limit)out+=" ...";
    return out;
}
inline Bytes parseHex(const std::string& s){
    std::string digits;digits.reserve(s.size());
    for(std::size_t i=0;i<s.size();) {
        if(i+1<s.size() && s[i]=='0' && (s[i+1]=='x'||s[i+1]=='X')){i+=2;continue;}
        unsigned char c=static_cast<unsigned char>(s[i]);
        if(std::isxdigit(c))digits+=char(c);
        else if(!std::isspace(c) && c!=',' && c!=';' && c!='_' && c!='-')
            throw std::invalid_argument("Invalid hexadecimal character");
        ++i;
    }
    if(digits.size()%2) throw std::invalid_argument("Odd number of hexadecimal digits");
    Bytes out;
    for(std::size_t i=0;i<digits.size();i+=2) out.push_back(Byte(std::stoul(digits.substr(i,2),nullptr,16)));
    return out;
}
} // namespace xu5
