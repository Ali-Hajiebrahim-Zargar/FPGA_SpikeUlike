#pragma once
#include "waveform_design.hpp"
#include <random>

namespace xu5::waveformdesign {
enum class Mode { Points,Analytical,Sampled };
struct Definition {
    Mode mode=Mode::Points;
    double duration=1,rate=1000;
    Interpolation interpolation=Interpolation::Linear;
    std::vector<Point> points{{0,.3},{.25,.3},{.5,1.5},{.75,1.5},{1,.3}};
    std::string formula="0.9 + 0.6*sin(2*pi*2*t)";
    PreparedDdrSamples sampled;
};
inline void validateSampled(const PreparedDdrSamples& samples){
    if(samples.period<DdrDacMinPeriod||samples.samples.size()<2||samples.samples.size()>MaxSamples)
        throw std::invalid_argument("Invalid sampled waveform timing or sample count");
}
inline PreparedDdrSamples prepare(const Definition& def,double scale,DdrPlayback::Cancel cancel={}){
    if(def.mode==Mode::Sampled){validateSampled(def.sampled);return def.sampled;}
    if(def.mode!=Mode::Points&&def.mode!=Mode::Analytical)throw std::invalid_argument("Invalid waveform creation mode");
    if(def.interpolation!=Interpolation::Linear&&def.interpolation!=Interpolation::Step)
        throw std::invalid_argument("Invalid interpolation");
    return generate(def.duration,def.rate,scale,def.points,def.interpolation,
        def.mode==Mode::Analytical?std::optional<std::string>(def.formula):std::nullopt,cancel);
}
inline constexpr std::array<std::string_view,11> PresetNames{
    "Sine","Cosine","Triangle","Square","Ramp","Staircase","Pulse train","Chirp","Exponential","Burst","Seeded noise"
};
// All presets open as editable expressions or points; there is no separate
// waveform generator or hardware mode. Each is a one-second, 1 kS/s template.
inline Definition preset(std::size_t index){
    Definition def;
    auto formula=[&](std::string value){def.mode=Mode::Analytical;def.formula=std::move(value);};
    auto points=[&](std::vector<Point> value,bool step=false){
        def.mode=Mode::Points;def.points=std::move(value);def.interpolation=step?Interpolation::Step:Interpolation::Linear;
    };
    switch(index){
    case 0:formula("0.9 + 0.6*sin(2*pi*2*t)");break;
    case 1:formula("0.9 + 0.6*cos(2*pi*2*t)");break;
    case 2:points({{0,.3},{.25,1.5},{.5,.3},{.75,1.5},{1,.3}});break;
    case 3:points({{0,1.5},{.25,.3},{.5,1.5},{.75,.3},{1,.3}},true);break;
    case 4:points({{0,.3},{1,1.5}});break;
    case 5:points({{0,.3},{.2,.6},{.4,.9},{.6,1.2},{.8,1.5},{1,1.5}},true);break;
    case 6:{std::vector<Point> p{{0,.3}};
        for(int i=0;i<5;++i){p.push_back({.05+.2*i,1.5});p.push_back({.10+.2*i,.3});}
        p.push_back({1,.3});points(std::move(p),true);break;}
    case 7:formula("0.9 + 0.6*sin(2*pi*(t+9.5*t^2))");break; // 1 to 20 Hz over 1 s
    case 8:formula("0.3 + 1.2*(1-exp(-5*t))");break;
    case 9:{std::vector<Point> p{{0,.3}};
        for(double start:{.1,.6})for(int i=0;i<5;++i){p.push_back({start+.025*i,1.5});p.push_back({start+.025*i+.01,.3});}
        p.push_back({1,.3});points(std::move(p),true);break;}
    case 10:{std::mt19937 rng(42);std::vector<Point> p;
        for(int i=0;i<128;++i)p.push_back({i/128.,.3+1.2*double(rng())/std::mt19937::max()});
        p.push_back({1,p.back().voltage});points(std::move(p),true);break;}
    default:throw std::invalid_argument("Unknown waveform preset");
    }
    return def;
}
inline PreparedDdrSamples importCsv(const std::filesystem::path& path,double scale,double fallbackRate,
                                    bool& resampled,DdrPlayback::Cancel cancel={}){
    // Reuse the scheduler CSV decoder with a designer-specific bounded budget.
    // The limit applies to both original rows and resampled codes.
    if(std::filesystem::file_size(path)>64u*1024u*1024u)
        throw std::invalid_argument("CSV file exceeds designer 64 MiB input limit");
    resampled=false;
    try{return readTimestampedDdrSamples(path,scale,{},cancel,nullptr,MaxSamples);}
    catch(const IrregularDdrTimestamps&){
        resampled=true;return readTimestampedDdrSamples(path,scale,ddrPeriodForRate(fallbackRate),cancel,nullptr,MaxSamples);
    }
}
} // namespace xu5::waveformdesign
