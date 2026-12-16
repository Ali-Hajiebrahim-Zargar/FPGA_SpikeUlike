#pragma once
#include "ddr_waveform.hpp"
#include "dac_waveform.hpp"
#include <array>
#include <cctype>
#include <limits>
#include <filesystem>
#include <fstream>

namespace xu5 {
inline std::uint32_t ddrPeriodForRate(double rate){
    if(!std::isfinite(rate)||rate<=0)throw std::invalid_argument("DDR sample rate must be positive");
    const double period=double(DdrDacClockHz)/rate;
    if(period<DdrDacMinPeriod||period>std::numeric_limits<std::uint32_t>::max())
        throw std::invalid_argument("DDR sample rate outside supported range");
    return std::uint32_t(std::llround(period));
}
// Decimal raw codes separated by whitespace or commas, no header.
// Both frontends use this bounded parser. Cancellation is checked per block.
inline std::vector<std::uint16_t> readDdrSamples(const std::filesystem::path& path,DdrPlayback::Cancel cancel={}){
    std::ifstream input(path);
    if(!input)throw std::runtime_error("Cannot open DAC waveform: "+path.u8string());
    std::vector<std::uint16_t> samples;
    unsigned value=0;bool digits=false;
    const auto finish=[&]{
        if(!digits)return;
        if(samples.size()==DdrMaxSamples)throw std::invalid_argument("Waveform exceeds DDR pool capacity");
        samples.push_back(std::uint16_t(value));value=0;digits=false;
    };
    std::array<char,16384> buffer{};
    while(input){
        if(cancel&&cancel())throw std::runtime_error("DDR upload canceled");
        input.read(buffer.data(),buffer.size());
        for(std::streamsize i=0;i<input.gcount();++i){
            const auto c=buffer[std::size_t(i)];
            if(c>='0'&&c<='9'){
                value=value*10+unsigned(c-'0');digits=true;
                if(value>65535)throw std::invalid_argument("DAC codes must be 0..65535");
            }else if(c==','||std::isspace(static_cast<unsigned char>(c)))finish();
            else throw std::invalid_argument("DAC waveform requires decimal codes separated by commas or whitespace");
        }
    }
    if(!input.eof()||input.bad())throw std::runtime_error("Cannot read DAC waveform: "+path.u8string());
    finish();if(samples.empty())throw std::invalid_argument("DAC waveform is empty");
    return samples;
}
inline std::vector<std::uint16_t> generateDdrSamples(Wave wave,std::size_t count,double amplitude,double fullScale,
                                                    double dutyPct,DdrPlayback::Cancel cancel={}){
    if(!count||count>DdrMaxSamples)throw std::invalid_argument("DDR sample count outside waveform pool capacity");
    validateDacShape(wave,amplitude,fullScale,dutyPct);
    std::vector<std::uint16_t> samples;samples.reserve(count);
    for(std::size_t i=0;i<count;++i){
        if((i%4096)==0&&cancel&&cancel())throw std::runtime_error("DDR upload canceled");
        samples.push_back(dacSample(wave,double(i)/count,amplitude,fullScale,dutyPct));
    }
    return samples;
}
}
