#pragma once
#include "ddr_waveform.hpp"
#include "dac_waveform.hpp"
#include <array>
#include <cctype>
#include <limits>
#include <filesystem>
#include <fstream>
#include <locale>
#include <optional>
#include <sstream>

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
// Host-prepared samples and the actual FPGA period. A missing target period
// selects native-rate playback for a uniformly sampled timestamped file.
struct IrregularDdrTimestamps : std::invalid_argument {using std::invalid_argument::invalid_argument;};
struct PreparedDdrSamples {
    std::uint32_t period=0;
    std::vector<std::uint16_t> samples;
};
// Optional original coordinates for the GUI only; the upload buffer stays uint16.
struct DdrTimestampedPoint {double time,voltage;};
inline PreparedDdrSamples readTimestampedDdrSamples(const std::filesystem::path& path,double fullScale,
                                                    std::optional<std::uint32_t> targetPeriod={},
                                                    DdrPlayback::Cancel cancel={},
                                                    std::vector<DdrTimestampedPoint>* originals=nullptr,
                                                    std::size_t sampleLimit=DdrMaxSamples){
    if(sampleLimit<2||sampleLimit>DdrMaxSamples)throw std::invalid_argument("Invalid CSV sample limit");
    if(originals)originals->clear();
    if(!std::isfinite(fullScale)||fullScale<=0)
        throw std::invalid_argument("DAC full scale must be positive");
    if(targetPeriod&&*targetPeriod<DdrDacMinPeriod)
        throw std::invalid_argument("DDR DAC period must be at least 160 ticks");
    std::ifstream input(path);
    if(!input)throw std::runtime_error("Cannot open DAC waveform: "+path.u8string());
    std::string line;std::size_t row=0;
    const auto check=[&]{if(cancel&&cancel())throw std::runtime_error("DDR upload canceled");};
    const auto invalid=[&](const std::string& reason){
        throw std::invalid_argument("Waveform CSV line "+std::to_string(row)+": "+reason);
    };
    const auto trim=[](const std::string& text){
        const auto first=text.find_first_not_of(" \t\r");
        return first==std::string::npos?std::string{}:text.substr(first,text.find_last_not_of(" \t\r")-first+1);
    };
    check();
    if(!std::getline(input,line))throw std::invalid_argument("Timestamped DAC waveform is empty");
    ++row;
    if(line.compare(0,3,"\xef\xbb\xbf")==0)line.erase(0,3);
    const auto comma=line.find(',');
    if(comma==std::string::npos||trim(line.substr(0,comma))!="time_s"||trim(line.substr(comma+1))!="voltage_v")
        invalid("expected header time_s,voltage_v");
    // Parse in the C locale regardless of the frontend's language.
    std::istringstream record;record.imbue(std::locale::classic());
    PreparedDdrSamples result;result.period=targetPeriod.value_or(0);
    const auto append=[&](double voltage){
        if(result.samples.size()==sampleLimit)
            throw std::invalid_argument(sampleLimit==DdrMaxSamples?"Resampled waveform exceeds DDR pool capacity":"Resampled waveform exceeds designer sample limit");
        if(result.samples.size()%4096==0)check();
        result.samples.push_back(std::uint16_t(std::llround(voltage/fullScale*65535.0)));
    };
    const auto near=[](double a,double b){
        return std::abs(a-b)<=8*std::numeric_limits<double>::epsilon()*std::max(std::abs(a),std::abs(b));
    };
    const auto gridTime=[&](std::size_t i){
        return double(i)*result.period/DdrDacClockHz;
    };
    std::size_t points=0;double previousTime=0,previousVoltage=0,nativeStep=0;
    while(std::getline(input,line)){
        ++row;if(row%4096==0)check();
        if(line.find_first_not_of(" \t\r")==std::string::npos)continue;
        if(line.size()>1024)invalid("row too long");
        if(points==sampleLimit&&sampleLimit!=DdrMaxSamples)invalid("CSV exceeds input sample limit");
        record.clear();record.str(line);
        double time=0,voltage=0;char separator=0;
        if(!(record>>time>>separator>>voltage)||separator!=',')invalid("expected two numeric columns");
        record>>std::ws;if(!record.eof())invalid("expected exactly two numeric columns");
        if(!std::isfinite(time)||time<0||(!points&&time!=0)||(points&&time<=previousTime))
            invalid("timestamps must start at zero and increase strictly");
        if(!std::isfinite(voltage)||voltage<0||voltage>fullScale)
            invalid("voltage outside configured DAC range");
        if(!points)append(voltage);
        else if(!targetPeriod){
            if(points==1){nativeStep=time;result.period=ddrPeriodForRate(1./nativeStep);}
            const auto expected=double(points)*nativeStep;
            if(!std::isfinite(expected)||
               (std::abs(time-expected)>nativeStep*1e-6&&!near(time,expected)))
                throw IrregularDdrTimestamps("Waveform CSV line "+std::to_string(row)+": irregular timestamps; select an explicit resampling rate");
            // Native playback preserves samples exactly; the FPGA period is quantized.
            append(voltage);
        }else{
            // Interpolate on the quantized FPGA grid with a single forward pass.
            const auto maxTime=gridTime(sampleLimit-1);
            if(time>maxTime&&!near(time,maxTime))
                throw std::invalid_argument(sampleLimit==DdrMaxSamples?"Resampled waveform exceeds DDR pool capacity":"Resampled waveform exceeds designer sample limit");
            for(double t=gridTime(result.samples.size());t<time||near(t,time);t=gridTime(result.samples.size())){
                const auto f=std::clamp((t-previousTime)/(time-previousTime),0.,1.);
                append(near(t,time)?voltage:std::clamp(previousVoltage+(voltage-previousVoltage)*f,0.,fullScale));
            }
        }
        if(originals)originals->push_back({time,voltage});
        ++points;previousTime=time;previousVoltage=voltage;
    }
    if(!input.eof()||input.bad())throw std::runtime_error("Cannot read DAC waveform: "+path.u8string());
    if(points<2)throw std::invalid_argument("Timestamped waveform requires at least two samples");
    // Preserve the last value on the first grid point at/after the last
    // timestamp, without extrapolating beyond the CSV's voltage range.
    if(targetPeriod){
        const auto last=gridTime(result.samples.size()-1);
        if(last<previousTime&&!near(last,previousTime))append(previousVoltage);
    }
    check();
    return result;
}
inline std::vector<std::uint16_t> generateDdrSamples(Wave wave,std::size_t count,double amplitude,double fullScale,
                                                    double dutyPct,DdrPlayback::Cancel cancel={},double offset=0){
    if(!count||count>DdrMaxSamples)throw std::invalid_argument("DDR sample count outside waveform pool capacity");
    validateDacShape(wave,amplitude,fullScale,dutyPct,offset);
    std::vector<std::uint16_t> samples;samples.reserve(count);
    for(std::size_t i=0;i<count;++i){
        if((i%4096)==0&&cancel&&cancel())throw std::runtime_error("DDR upload canceled");
        samples.push_back(dacSample(wave,double(i)/count,amplitude,fullScale,dutyPct,offset));
    }
    return samples;
}
}
