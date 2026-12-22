#pragma once
#include "ddr_samples.hpp"

namespace xu5 {
// Keep the exact prepared uint16 samples; summarize only complete 256-code
// blocks. Visible windows use exact samples when zoomed and ordered extrema
// when wide. No full-size double/timestamp copy is needed.
class DdrPreviewData {
    static constexpr std::size_t Block=256;
    struct Extrema {std::uint32_t low,high;};
    std::vector<Extrema> blocks_;
    // Retain original coordinates only for timestamped CSV previews.
    std::vector<DdrTimestampedPoint> originals_;
    std::size_t gridBound(double t,bool upper)const{
        std::size_t first=0,end=waveform.samples.size();
        while(first<end){
            const auto middle=first+(end-first)/2;
            if(upper?time(middle)<=t:time(middle)<t)first=middle+1;
            else end=middle;
        }
        return first;
    }
    // Choose at most budget actual indices, evenly spaced in sample order.
    // Include both ends when possible; never invent a timestamp or voltage.
    template<class Append>
    static void markerIndices(std::size_t count,std::size_t budget,Append append){
        const auto n=std::min(count,budget);
        if(!n)return;
        if(n==1){append(count/2);return;}
        const auto step=(count-1)/(n-1),extra=(count-1)%(n-1);
        std::size_t index=0,error=0;
        for(std::size_t i=0;i<n;++i){
            append(index);
            if(i+1==n)break;
            index+=step;error+=extra;
            if(error>=n-1){++index;error-=n-1;}
        }
    }
    Extrema extrema(std::size_t first,std::size_t end)const{
        Extrema e{std::uint32_t(first),std::uint32_t(first)};
        const auto add=[&](std::uint32_t i){
            if(waveform.samples[i]<waveform.samples[e.low])e.low=i;
            if(waveform.samples[i]>waveform.samples[e.high])e.high=i;
        };
        for(auto i=first;i<end;){
            if(i%Block==0&&end-i>=Block){
                const auto b=blocks_[i/Block];add(b.low);add(b.high);i+=Block;
            }else add(std::uint32_t(i++));
        }
        return e;
    }
public:
    const PreparedDdrSamples waveform;
    struct Point {double time;std::uint16_t code;};
    DdrPreviewData(PreparedDdrSamples data,DdrPlayback::Cancel cancel={},
                   std::vector<DdrTimestampedPoint> originals={})
        :originals_(std::move(originals)),waveform(std::move(data)){
        if(waveform.samples.empty()||waveform.samples.size()>DdrMaxSamples||waveform.period<DdrDacMinPeriod)
            throw std::invalid_argument("Invalid DDR preview");
        blocks_.reserve((waveform.samples.size()+Block-1)/Block);
        for(std::size_t i=0;i<waveform.samples.size();i+=Block){
            if(cancel&&cancel())throw std::runtime_error("DDR preview canceled");
            Extrema e{std::uint32_t(i),std::uint32_t(i)};
            for(auto j=i;j<std::min(i+Block,waveform.samples.size());++j){
                if(waveform.samples[j]<waveform.samples[e.low])e.low=std::uint32_t(j);
                if(waveform.samples[j]>waveform.samples[e.high])e.high=std::uint32_t(j);
            }
            blocks_.push_back(e);
        }
    }
    double time(std::size_t i)const{return double(i)*waveform.period/DdrDacClockHz;}
    double duration()const{return time(waveform.samples.size());}
    // Always show a bounded subset of real sample markers in dense views.
    // At sufficient zoom, the selection contains every visible sample.
    // Never mark the synthetic end-of-playback point.
    std::vector<Point> playbackMarkers(double a,double b,std::size_t budget)const{
        if(!std::isfinite(a)||!std::isfinite(b)||b<a||!budget)return {};
        const auto first=gridBound(a,false),end=gridBound(b,true);
        std::vector<Point> points;points.reserve(std::min(end-first,budget));
        markerIndices(end-first,budget,[&](std::size_t offset){
            const auto i=first+offset;points.push_back({time(i),waveform.samples[i]});
        });
        return points;
    }
    std::vector<DdrTimestampedPoint> originalMarkers(double a,double b,std::size_t budget)const{
        if(!std::isfinite(a)||!std::isfinite(b)||b<a||!budget)return {};
        const auto first=std::lower_bound(originals_.begin(),originals_.end(),a,
            [](const auto& p,double t){return p.time<t;});
        const auto end=std::upper_bound(first,originals_.end(),b,
            [](double t,const auto& p){return t<p.time;});
        const auto count=std::size_t(end-first);
        std::vector<DdrTimestampedPoint> points;points.reserve(std::min(count,budget));
        markerIndices(count,budget,[&](std::size_t i){points.push_back(first[i]);});
        return points;
    }
    std::vector<Point> window(double a,double b,std::size_t pixels)const{
        if(!std::isfinite(a)||!std::isfinite(b)||b<=a||!pixels)return {};
        const auto last=waveform.samples.size()-1;
        a=std::clamp(a,0.,duration());b=std::clamp(b,a,duration());
        const auto index=[&](double t){return std::min(double(last),t*DdrDacClockHz/waveform.period);};
        const auto first=std::size_t(std::floor(index(a))),end=std::size_t(std::ceil(index(b)));
        const auto count=end-first+1,stride=std::max<std::size_t>(1,(count+pixels-1)/pixels);
        std::vector<Point> points;points.reserve(std::min(count,2*pixels)+2);
        auto previous=std::numeric_limits<std::size_t>::max();
        const auto append=[&](std::size_t i){
            if(i!=previous){points.push_back({time(i),waveform.samples[i]});previous=i;}
        };
        append(first);
        for(auto i=first;i<=end;){
            const auto stop=std::min(end+1,i+stride);
            const auto e=extrema(i,stop);
            append(std::min(e.low,e.high));append(std::max(e.low,e.high));
            i=stop;
        }
        append(end);
        if(b>=time(last))points.push_back({duration(),waveform.samples.back()});
        return points;
    }
};
}
