#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace xu5::replaypdf {
// Tick labels are rounded to readable intervals, not the underlying view.
struct Ticks {
    double step=1;
    int decimals=0;
    std::vector<double> values;
};
inline Ticks niceTicks(double lo,double hi,int intervals){
    Ticks out;
    if(!std::isfinite(lo)||!std::isfinite(hi)||hi<=lo||intervals<1)return out;
    const double raw=(hi-lo)/intervals;
    if(!std::isfinite(raw)||raw<=0)return out;
    const double exponent=std::floor(std::log10(raw)),power=std::pow(10.,exponent);
    if(!std::isfinite(power)||power<=0)return out;
    const double fraction=raw/power;
    const double multiple=fraction<=1?1:fraction<=2?2:fraction<=2.5?2.5:fraction<=5?5:10;
    out.step=multiple*power;
    if(!std::isfinite(out.step)||out.step<=0)return out;
    out.decimals=int(std::clamp(-exponent+(multiple==2.5?1:multiple==10?-1:0),0.,12.));
    const double first=std::ceil(lo/out.step-1e-10);
    for(int i=0;i<32;++i){
        const double value=(first+i)*out.step;
        if(!std::isfinite(value)||value>hi+out.step*1e-10)break;
        if(value>=lo-out.step*1e-10)out.values.push_back(value==0?0:value);
    }
    return out;
}
struct TimeUnit {double factor;const char* label;};
inline TimeUnit timeUnit(double seconds){
    if(seconds<.001)return {1e6,"µs"};
    if(seconds<1)return {1e3,"ms"};
    return {1,"s"};
}
}
