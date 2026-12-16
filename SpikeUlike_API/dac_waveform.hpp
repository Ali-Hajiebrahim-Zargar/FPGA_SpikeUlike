#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <vector>
namespace xu5 {
inline std::uint32_t dacPeriod(double clock, double freq, int samplesPerCycle) {
    if(!(std::isfinite(clock)&&std::isfinite(freq)) || clock<=0 || freq<=0 ||
       samplesPerCycle<1 || samplesPerCycle>125)
        throw std::invalid_argument("Invalid DAC clock/frequency/sample count");
    double ideal=clock/(freq*samplesPerCycle);
    if(!std::isfinite(ideal) || ideal<0.5 || ideal>4294967295.49)
        throw std::invalid_argument("DAC period outside unsigned 32-bit range");
    auto ticks=static_cast<std::uint64_t>(std::llround(ideal));
    if(ticks<1 || ticks>4294967295ULL) throw std::invalid_argument("DAC period outside range");
    return static_cast<std::uint32_t>(ticks);
}
enum class Wave {Sine,Cosine,Pulse,Triangle};
inline void validateDacShape(Wave wave,double amplitude,double fullScale,double dutyPct){
    if(int(wave)<int(Wave::Sine)||int(wave)>int(Wave::Triangle)||
       !std::isfinite(amplitude) || !std::isfinite(fullScale) ||
       amplitude<0 || fullScale<=0 || amplitude>fullScale ||
       !std::isfinite(dutyPct) || dutyPct<=0 || dutyPct>=100)
        throw std::invalid_argument("Invalid waveform settings");
}
inline std::uint16_t dacSample(Wave wave,double phase,double amplitude,double fullScale,double dutyPct){
    double norm=0;
    switch(wave) {
        case Wave::Sine: norm=0.5*(1+std::sin(2*3.14159265358979323846*phase)); break;
        case Wave::Cosine: norm=0.5*(1+std::cos(2*3.14159265358979323846*phase)); break;
        case Wave::Pulse: norm=phase < dutyPct/100.0 ? 1.0:0.0; break;
        case Wave::Triangle: norm=1.0-std::abs(2*phase-1); break;
    }
    return std::uint16_t(std::clamp(std::llround(amplitude*norm/fullScale*65535.0),0LL,65535LL));
}
inline std::vector<std::uint16_t> dacWaveform(Wave wave,int n,double amplitude,double fullScale,double dutyPct=50) {
    if(n<1||n>125)throw std::invalid_argument("Invalid waveform settings");
    validateDacShape(wave,amplitude,fullScale,dutyPct);
    std::vector<std::uint16_t> out;out.reserve(std::size_t(n));
    for(int k=0;k<n;++k)out.push_back(dacSample(wave,double(k)/n,amplitude,fullScale,dutyPct));
    return out;
}
} // namespace xu5
