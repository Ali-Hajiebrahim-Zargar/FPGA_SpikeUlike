#pragma once
#include "capture.hpp"
#include "timestamp_manager.hpp"
#include "signal_recording.hpp"
#include "aer_signals.hpp"
#include <atomic>
#include <bitset>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <locale>
#include <limits>

namespace xu5 {
enum class ReplayClock { Fpga, Host, Auto };
class ReplayClockUnavailable : public std::runtime_error {
public:using std::runtime_error::runtime_error;
};
// Stable IDs: ADC1..4 CH1..12 = 1..48; AER addresses 0..511 = 49..560.
// IDs are internal only; CSV uses physical source/channel/address.
inline constexpr int ReplayAdcTracks=48,ReplayTrackCount=ReplayAdcTracks+AerAddressCount;
inline constexpr bool replayIsAer(int id){return id>ReplayAdcTracks&&id<=ReplayTrackCount;}
inline constexpr int replayAdc(int id){return id>=1&&id<=ReplayAdcTracks?(id-1)/12+1:0;}
inline constexpr int replayChannel(int id){return replayAdc(id)?(id-1)%12+1:0;}
inline constexpr int replayAddress(int id){return replayIsAer(id)?id-ReplayAdcTracks-1:-1;}
inline constexpr int replayAdcTrack(int adc,int channel){
    if(adc<1||adc>4||channel<1||channel>12)throw std::invalid_argument("Invalid ADC track");
    return (adc-1)*12+channel;
}
inline constexpr int replayAerTrack(int address){
    if(address<0||address>=AerAddressCount)throw std::invalid_argument("Invalid AER track");
    return ReplayAdcTracks+1+address;
}
struct ReplayRecord {
    std::uint64_t host,tick,timestamp;
    std::uint32_t value;
    Byte seq,version,source,channel;
};
inline int replayTrack(const ReplayRecord& r){
    return r.source==HPU?replayAerTrack(aerEventAddress(r.value)):replayAdcTrack(r.source-4,r.channel);
}
struct ReplayEventBin {double first=0,last=0;std::uint64_t count=0;};
struct DacCsvExportResult {std::uint64_t samples=0,duplicates=0;};
struct ReplayPreview {
    std::vector<Sample> points;
    std::uint64_t count=0;
    double start=0,end=0,rate=0;
    bool limited=false;
};
struct ReplayChannelPreview {
    int channel=0; // legacy local channel in previewMany; stable track ID in previewTracks
    ReplayPreview waveform;
    std::vector<ReplayEventBin> eventBins;
    double meanCode=0, m2=0, rmsCode=0;
    std::uint16_t minCode=4095,maxCode=0;
    double previousTime=0, minimumStep=0, maxStep=0;
    std::vector<std::pair<double,double>> gaps;
    bool gapLimit=false;
    double sigmaCode()const{return waveform.count?std::sqrt(std::max(0.0,m2/double(waveform.count))):0;}
};
class SignalReplay {
    static constexpr std::size_t stride=4096,maxBins=100000;
    static constexpr std::size_t legacyRecordSize=28;
    std::size_t recordSize=SignalRecordBytes;
    struct Clock {
        std::uint64_t host=0,backward=0;
        TimestampManager manager;
        Byte version=0,source=0;
        double time=0;
        bool initialized=false;
        double advance(const ReplayRecord& r,ReplayClock basis){
            const bool adc=r.source>=5&&r.source<=8&&r.channel>=1&&r.channel<=12&&r.value<=4095;
            const bool aer=r.source==HPU&&r.channel==0;
            if((!adc&&!aer)||!telemetryVersion(r.version)||!r.tick||
               (r.version==V1&&r.timestamp>65535)||(r.version==V3&&r.timestamp>0xffffffffULL)||
               (r.version==V4&&r.tick!=10000))
                throw std::runtime_error("Invalid signal record");
            if(!initialized){
                initialized=true;host=r.host;source=r.source;version=r.version;
            }
            if(basis==ReplayClock::Host){
                const double t=r.host>=host?double(r.host-host)*1e-9:0;
                if(t<time||r.host<host)++backward;
                return time=std::max(time,t);
            }
            if(version==V1&&r.source!=source)
                throw ReplayClockUnavailable("Mixed V1 sources have no verified shared clock");
            try{
                const auto ticks=manager.advance(r.timestamp,r.version,r.tick,r.host);
                backward=manager.late();
                return manager.seconds(ticks-manager.first());
            }catch(const TimestampDiscontinuity& e){throw ReplayClockUnavailable(e.what());}
        }
    };
    struct Checkpoint {std::uint64_t index;Clock before;double low,high;};
    std::filesystem::path path_;
    std::uintmax_t size_=0;
    std::uint64_t count_=0,backward_=0;
    int adc_=0;
    double duration_=0,origin_=0;
    ReplayClock basis_;
    std::string fallbackReason_;
    std::array<std::uint64_t,12> channels_{};
    std::array<std::uint64_t,ReplayTrackCount> tracks_{};
    unsigned sources_=0;
    std::uint64_t adcCount_=0,eventCount_=0;
    std::vector<Checkpoint> index_;
    ReplayRecord read(std::istream& f)const{
        std::array<Byte,SignalRecordBytes> b{};
        if(!f.read(reinterpret_cast<char*>(b.data()),recordSize))throw std::runtime_error("Incomplete signal record");
        if(recordSize==legacyRecordSize){
            if(b[21]==V4)throw std::runtime_error("V4 timestamp cannot be stored in XU5SIG1");
            return {be64(b.data()),be64(b.data()+8),be32(b.data()+16),be32(b.data()+24),b[20],b[21],b[22],b[23]};
        }
        return {be64(b.data()),be64(b.data()+8),be64(b.data()+16),be32(b.data()+28),b[24],b[25],b[26],b[27]};
    }
    static std::size_t readRecordSize(std::istream& f){
        std::array<char,8> magic{};
        if(f.read(magic.data(),magic.size())){
            if(magic==std::array<char,8>{'X','U','5','S','I','G','1',0})return legacyRecordSize;
            if(magic==std::array<char,8>{'X','U','5','S','I','G','2',0})return SignalRecordBytes;
        }
        throw std::runtime_error("Invalid XU5SIG1/XU5SIG2 header");
    }
    static void checkCancel(const std::atomic<bool>* flag){
        if(flag&&flag->load())throw std::runtime_error("Operation cancelled");
    }
    void checkSize()const{
        if(std::filesystem::file_size(path_)!=size_)throw std::runtime_error("Recording changed; close recording and reopen file");
    }
    std::ifstream open()const{
        checkSize();
        std::ifstream f(path_,std::ios::binary);
        if(readRecordSize(f)!=recordSize)throw std::runtime_error("Recording format changed");
        return f;
    }
    template<class Callback>
    std::uint64_t visit(int track,double start,double end,Callback callback,const std::atomic<bool>* cancel)const{
        if(track<0||track>ReplayTrackCount||!std::isfinite(start)||!std::isfinite(end)||start<0||end<start||end>duration_)
            throw std::invalid_argument("Invalid channel or replay interval");
        checkCancel(cancel);
        auto f=open();
        std::uint64_t n=0;
        // Arrival order can differ from FPGA order. Check every sparse
        // block's time bounds, not a monotonic timestamp assumption.
        for(const auto& block:index_){
            checkCancel(cancel);
            if(block.high-origin_<start||block.low-origin_>end)continue;
            f.seekg(static_cast<std::streamoff>(8+block.index*recordSize));
            Clock clock=block.before;
            const auto last=std::min(count_,block.index+stride);
            for(auto i=block.index;i<last;++i){
                const auto r=read(f);const double t=clock.advance(r,basis_)-origin_;
                if(t>=start&&t<=end&&(!track||replayTrack(r)==track)){callback(r,t,i);++n;}
            }
        }
        checkCancel(cancel);checkSize();return n;
    }
    void buildIndex(const std::atomic<bool>* cancel){
        index_.clear();tracks_.fill(0);channels_.fill(0);sources_=0;adcCount_=eventCount_=0;
        auto f=open();Clock clock;origin_=0;duration_=0;
        for(std::uint64_t i=0;i<count_;++i){
            if(i%stride==0){checkCancel(cancel);index_.push_back({i,clock,std::numeric_limits<double>::infinity(),-std::numeric_limits<double>::infinity()});}
            const auto r=read(f);const auto t=clock.advance(r,basis_);
            auto& block=index_.back();block.low=std::min(block.low,t);block.high=std::max(block.high,t);
            origin_=std::min(origin_,t);duration_=std::max(duration_,t);
            ++tracks_[replayTrack(r)-1];sources_|=1u<<(r.source-5);
            if(r.source==HPU)++eventCount_;else ++adcCount_;
        }
        checkCancel(cancel);checkSize();backward_=clock.backward;duration_-=origin_;
        adc_=sources_==(1u<<(clock.source-5))&&clock.source<HPU?clock.source-4:0;
        if(adc_)for(int ch=1;ch<=12;++ch)channels_[ch-1]=tracks_[replayAdcTrack(adc_,ch)-1];
    }
    int legacyTrack(int channel)const{
        if(!adc_||channel<0||channel>12)throw std::invalid_argument("Use track-based API for mixed or AER recordings");
        return channel?replayAdcTrack(adc_,channel):0;
    }
public:
    SignalReplay(const std::filesystem::path& path,ReplayClock basis=ReplayClock::Fpga,const std::atomic<bool>* cancel=nullptr,double emptyDuration=0):path_(path),basis_(basis){
        size_=std::filesystem::file_size(path_);
        {std::ifstream f(path_,std::ios::binary);recordSize=readRecordSize(f);}
        if(size_<8||(size_-8)%recordSize||size_>static_cast<std::uintmax_t>(std::numeric_limits<std::streamoff>::max()))
            throw std::runtime_error("Invalid or truncated recording");
        count_=(size_-8)/recordSize;
        if(!count_){
            // Explicit opt-in by a caller that validated finalized metadata.
            // Do not infer duration from a nonexistent event or invent data.
            if(!std::isfinite(emptyDuration)||emptyDuration<=0)throw std::runtime_error("Empty recording without a verified session duration");
            if(basis==ReplayClock::Fpga)throw ReplayClockUnavailable("No FPGA timestamps; use Auto or Host time");
            checkCancel(cancel);(void)open();basis_=ReplayClock::Host;duration_=emptyDuration;fallbackReason_="No FPGA records; duration from host session metadata";return;
        }
        if(basis==ReplayClock::Auto){
            basis_=ReplayClock::Fpga;
            try{buildIndex(cancel);}catch(const ReplayClockUnavailable& e){fallbackReason_=e.what();basis_=ReplayClock::Host;buildIndex(cancel);}
        }else buildIndex(cancel);
    }
    ReplayClock clock()const{return basis_;}
    const std::string& fallbackReason()const{return fallbackReason_;}
    const auto& tracks()const{return tracks_;}
    std::uint64_t adcCount()const{return adcCount_;}
    std::uint64_t eventCount()const{return eventCount_;}
    unsigned sourceCount()const{unsigned n=0;for(auto v=sources_;v;v>>=1)n+=v&1u;return n;}
    double duration()const{return duration_;}
    int adc()const{return adc_;}
    std::uint64_t count()const{return count_;}
    std::uint64_t backward()const{return backward_;}
    const auto& channels()const{return channels_;}
    ReplayPreview preview(int channel,double start,double end,double rate,const std::atomic<bool>* cancel=nullptr)const{
        if(channel<1||channel>12||!std::isfinite(rate)||rate<=0||!std::isfinite(start)||!std::isfinite(end)||end<start)
            throw std::invalid_argument("Invalid preview parameters");
        ReplayPreview out;out.start=start;out.end=end;
        const double span=end-start,wanted=span*rate;
        out.limited=wanted>double(maxBins);
        const auto bins=out.limited?maxBins:std::max<std::size_t>(1,static_cast<std::size_t>(std::ceil(wanted)));
        const double width=out.limited?span/double(bins):1.0/rate;
        out.rate=1.0/width;
        struct Bin {Sample lo{},hi{};bool used=false;};
        std::vector<Bin> data(bins);
        out.count=visit(legacyTrack(channel),start,end,[&](const ReplayRecord& r,double t,std::uint64_t i){
            auto& b=data[std::min(bins-1,static_cast<std::size_t>((t-start)/width))];
            const Sample s{t,static_cast<std::uint16_t>(r.value),i};
            if(!b.used||s.code<b.lo.code)b.lo=s;
            if(!b.used||s.code>=b.hi.code)b.hi=s;
            b.used=true;
        },cancel);
        out.points.reserve(std::min<std::uint64_t>(out.count,bins*2));
        for(const auto& b:data)if(b.used){
            if(ChannelCapture::before(b.hi,b.lo)){out.points.push_back(b.hi);out.points.push_back(b.lo);}
            else {out.points.push_back(b.lo);if(b.lo.index!=b.hi.index)out.points.push_back(b.hi);}
        }
        return out;
    }
    // One indexed scan for all requested channels. Extrema and statistics use
    // original samples, never the displayed envelope. Bound display memory.
    std::vector<ReplayChannelPreview> previewTracks(const std::vector<int>& channels,double start,double end,
            std::size_t requestedBins,const std::atomic<bool>* cancel=nullptr,double gridWidth=0)const{
        if(channels.empty()||channels.size()>ReplayTrackCount||!requestedBins||!std::isfinite(start)||!std::isfinite(end)||end<start)
            throw std::invalid_argument("Invalid multichannel preview parameters");
        const auto cap=std::min(maxBins,std::size_t(240000/channels.size()));
        const double span=end-start;
        auto bins=std::min(requestedBins,cap);
        const bool aligned=gridWidth>0;
        double gridFirst=0;
        if(aligned){
            if(!std::isfinite(gridWidth))throw std::invalid_argument("Invalid playback grid");
            gridFirst=std::floor(start/gridWidth);
            const double n=std::floor(end/gridWidth)-gridFirst+1;
            if(!std::isfinite(n)||n<1||n>double(cap))throw std::invalid_argument("Playback grid exceeds preview budget");
            bins=std::size_t(n);
        }
        struct Bin {Sample lo{},hi{};bool used=false;};
        std::vector<ReplayChannelPreview> result(channels.size());
        std::vector<std::vector<Bin>> data(channels.size());
        std::vector<std::vector<ReplayEventBin>> events(channels.size());
        std::array<int,ReplayTrackCount+1> lookup;lookup.fill(-1);
        for(std::size_t i=0;i<channels.size();++i){
            const int ch=channels[i];
            if(ch<1||ch>ReplayTrackCount||lookup[ch]>=0)throw std::invalid_argument("Invalid or duplicate track");
            lookup[ch]=int(i);
            if(replayIsAer(ch))events[i].resize(bins);else data[i].resize(bins);
            auto& o=result[i];o.channel=ch;o.waveform.start=start;o.waveform.end=end;
            o.waveform.rate=aligned?1./gridWidth:span>0?double(bins)/span:0;o.waveform.limited=!aligned&&bins<requestedBins;
        }
        visit(0,start,end,[&](const ReplayRecord& r,double t,std::uint64_t index){
            const int k=lookup[replayTrack(r)];if(k<0)return;
            auto& o=result[std::size_t(k)];auto& p=o.waveform;
            const auto bin=aligned?std::size_t(std::clamp(std::floor(t/gridWidth)-gridFirst,0.,double(bins-1))):
                span>0?std::min(bins-1,std::size_t((t-start)/span*double(bins))):0;
            if(r.source==HPU){
                auto& b=events[std::size_t(k)][bin];if(!b.count)b.first=b.last=t;else{b.first=std::min(b.first,t);b.last=std::max(b.last,t);}++b.count;++p.count;return;
            }
            const auto code=std::uint16_t(r.value);
            if(p.count){
                const double dt=t-o.previousTime;
                // A conservative gap heuristic; duplicate timestamps are legal.
                if(dt>0){
                    if(o.minimumStep>0&&dt>10*o.minimumStep){
                        if(o.gaps.size()<std::min<std::size_t>(2048,240000/channels.size()))o.gaps.emplace_back(o.previousTime,t);
                        else o.gapLimit=true;
                    }
                    o.minimumStep=o.minimumStep>0?std::min(o.minimumStep,dt):dt;
                    o.maxStep=std::max(o.maxStep,dt);
                }
            }
            o.previousTime=t;
            ++p.count;
            const double delta=double(code)-o.meanCode;
            o.meanCode+=delta/double(p.count);o.m2+=delta*(double(code)-o.meanCode);
            o.rmsCode+= (double(code)*code-o.rmsCode)/double(p.count);
            o.minCode=std::min(o.minCode,code);o.maxCode=std::max(o.maxCode,code);
            auto& b=data[std::size_t(k)][bin];const Sample s{t,code,index};
            if(!b.used||code<b.lo.code)b.lo=s;
            if(!b.used||code>=b.hi.code)b.hi=s;
            b.used=true;
        },cancel);
        for(std::size_t i=0;i<result.size();++i){
            auto& o=result[i];o.rmsCode=std::sqrt(std::max(0.0,o.rmsCode));
            if(replayIsAer(o.channel)){
                for(const auto& b:events[i])if(b.count)o.eventBins.push_back(b);
                continue;
            }
            for(const auto& b:data[i])if(b.used){
                if(ChannelCapture::before(b.hi,b.lo)){o.waveform.points.push_back(b.hi);o.waveform.points.push_back(b.lo);}
                else {o.waveform.points.push_back(b.lo);if(b.lo.index!=b.hi.index)o.waveform.points.push_back(b.hi);}
            }
        }
        return result;
    }
    // Legacy single-ADC API: local channel numbering preserved.
    std::vector<ReplayChannelPreview> previewMany(const std::vector<int>& channels,double start,double end,
            std::size_t requestedBins,const std::atomic<bool>* cancel=nullptr)const{
        std::vector<int> tracks;for(int ch:channels)tracks.push_back(legacyTrack(ch));
        auto result=previewTracks(tracks,start,end,requestedBins,cancel);
        for(auto& d:result)d.channel=replayChannel(d.channel);
        return result;
    }
    // Mixed-source raw export, one row per selected original record.
    // Empty selection means all tracks. Blank cells are inapplicable.
    std::uint64_t exportTracksCsv(std::ostream& out,const std::vector<int>& tracks,double start,double end,
            const std::array<double,4>& fullScale,const std::atomic<bool>* cancel=nullptr)const{
        std::bitset<ReplayTrackCount> selected;
        if(tracks.empty())selected.set();
        for(int id:tracks){
            if(id<1||id>ReplayTrackCount)throw std::invalid_argument("Invalid track");
            selected.set(id-1);
        }
        for(double scale:fullScale)if(!std::isfinite(scale)||scale<=0)
            throw std::invalid_argument("Invalid ADC full scale");
        out.imbue(std::locale::classic());
        out<<"time_s,host_time_ns,fpga_timestamp,tick_ps,sequence,version,source,type,adc,channel,aer_address,raw_code,raw_event,voltage_v\n";
        out<<std::setprecision(17);
        std::uint64_t n=0;
        visit(0,start,end,[&](const ReplayRecord& r,double t,std::uint64_t){
            if(!selected.test(replayTrack(r)-1))return;
            out<<t<<','<<r.host<<','<<r.timestamp<<','<<r.tick<<','<<unsigned(r.seq)<<','<<unsigned(r.version)<<','<<unsigned(r.source);
            if(r.source==HPU)out<<",AER,,,"<<aerEventAddress(r.value)<<",,"<<r.value<<',';
            else out<<",ADC,"<<unsigned(r.source-4)<<','<<unsigned(r.channel)<<",,"<<r.value<<",,"<<r.value*fullScale[r.source-5]/4096.0;
            out<<'\n';++n;if(!out)throw std::runtime_error("CSV write failed");
        },cancel);
        if(!out)throw std::runtime_error("CSV write failed");return n;
    }
    // DAC import format: one ADC track, original voltages and time relative
    // to the first chronological sample. No interpolation or normalization.
    DacCsvExportResult exportDacCsv(std::ostream& out,int track,double start,double end,
            double adcFullScale,double dacFullScale,const std::atomic<bool>* cancel=nullptr)const{
        if(!replayAdc(track))throw std::invalid_argument("DAC CSV requires exactly one ADC track");
        if(!std::isfinite(adcFullScale)||adcFullScale<=0||!std::isfinite(dacFullScale)||dacFullScale<=0)
            throw std::invalid_argument("Invalid ADC or DAC full scale");
        out.imbue(std::locale::classic());out<<"time_s,voltage_v\n"<<std::setprecision(17);
        DacCsvExportResult result;
        bool pending=false;double first=0,previous=0,voltage=0;
        const auto calibrated=[&](std::uint16_t code){
            const double v=code*adcFullScale/4096.0;
            if(!std::isfinite(v)||v<0||v>dacFullScale)
                throw std::invalid_argument("ADC voltage outside DAC range; check the replay calibration or select another segment");
            return v;
        };
        const auto flush=[&]{
            out<<previous-first<<','<<voltage<<'\n';
            if(!out)throw std::runtime_error("CSV write failed");
            ++result.samples;
        };
        const auto append=[&](double time,double v){
            if(!pending){first=time;pending=true;}
            else if(time==previous)++result.duplicates;
            else{
                if(time<previous)throw std::runtime_error("DAC CSV timestamps are out of order");
                flush();
            }
            previous=time;voltage=v; // Last recorded value wins for equal times.
        };
        bool reorder=false;
        if(basis_==ReplayClock::Fpga&&backward_){
            // Late records on other tracks need not force this ADC segment
            // into memory. Check its order before allocating a sort buffer.
            double last=-std::numeric_limits<double>::infinity();
            visit(track,start,end,[&](const ReplayRecord&,double t,std::uint64_t){
                if(t<last)reorder=true;
                last=t;
            },cancel);
        }
        if(reorder){
            // Late arrivals can cross sparse index blocks. Sort only this
            // channel/interval, using the original record order for ties.
            // Bound fallback memory; chronological exports remain streaming.
            constexpr std::size_t maxReorderSamples=4*1024*1024;
            std::vector<Sample> samples;
            visit(track,start,end,[&](const ReplayRecord& r,double t,std::uint64_t index){
                if(samples.size()==maxReorderSamples)
                    throw std::runtime_error("Too many samples to reorder for DAC CSV; select a shorter segment");
                const auto code=std::uint16_t(r.value);(void)calibrated(code);
                samples.push_back({t,code,index});
            },cancel);
            checkCancel(cancel);
            std::sort(samples.begin(),samples.end(),ChannelCapture::before);
            for(std::size_t i=0;i<samples.size();++i){
                if(i%stride==0)checkCancel(cancel);
                append(samples[i].t,calibrated(samples[i].code));
            }
        }else{
            // The selected samples are nondecreasing. Keep only the pending
            // distinct timestamp, even if other tracks have late arrivals.
            visit(track,start,end,[&](const ReplayRecord& r,double t,std::uint64_t){
                append(t,calibrated(std::uint16_t(r.value)));
            },cancel);
        }
        checkCancel(cancel);
        if(pending)flush();
        if(result.samples<2)throw std::invalid_argument("DAC CSV requires at least two distinct ADC sample timestamps");
        return result;
    }
    // channel=0 exports all recorded channels of a legacy single-ADC file.
    std::uint64_t exportCsv(std::ostream& out,int channel,double start,double end,double fullScale,
                            const std::atomic<bool>* cancel=nullptr)const{
        if(!std::isfinite(fullScale)||fullScale<=0)throw std::invalid_argument("Invalid ADC full scale");
        out.imbue(std::locale::classic());
        out<<"time_s,host_time_ns,fpga_timestamp,tick_ps,sequence,version,adc,channel,raw_code,voltage_v\n";
        out<<std::setprecision(17);
        const auto n=visit(legacyTrack(channel),start,end,[&](const ReplayRecord& r,double t,std::uint64_t){
            out<<t<<','<<r.host<<','<<r.timestamp<<','<<r.tick<<','<<unsigned(r.seq)<<','<<unsigned(r.version)
               <<','<<unsigned(r.source-4)<<','<<unsigned(r.channel)<<','<<r.value<<','<<r.value*fullScale/4096.0<<'\n';
            if(!out)throw std::runtime_error("CSV write failed");
        },cancel);
        if(!out)throw std::runtime_error("CSV write failed");
        return n;
    }
};
} // namespace xu5
