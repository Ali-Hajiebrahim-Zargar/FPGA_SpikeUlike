#pragma once
#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

namespace xu5::plotzoom {
struct Axis {
    double start, span;
};
inline bool valid(Axis a){
    return std::isfinite(a.start)&&std::isfinite(a.span)&&a.span>0&&
        std::isfinite(a.start+a.span)&&a.start+a.span>a.start;
}
// Preserve enough precision to keep adjacent coordinates distinguishable.
inline double minimumSpan(Axis domain,double requested){
    const double precision=8*std::numeric_limits<double>::epsilon()*
        std::max(std::abs(domain.start),std::abs(domain.start+domain.span));
    return std::min(domain.span,std::max({requested,precision,1e-12}));
}
inline Axis constrain(Axis domain,Axis requested,double minimum){
    if(!valid(domain))return {0,1};
    if(!valid(requested))return domain;
    const double span=std::clamp(requested.span,minimumSpan(domain,minimum),domain.span);
    if(span>=domain.span)return domain;
    const double last=std::max(domain.start,domain.start+(domain.span-span));
    return {std::clamp(requested.start,domain.start,last),span};
}
inline Axis scale(Axis domain,Axis current,double factor,double fraction,double minimum){
    if(!valid(domain))return {0,1};
    if(!valid(current)||!std::isfinite(factor)||factor<=0||!std::isfinite(fraction))return domain;
    fraction=std::clamp(fraction,0.0,1.0);
    current=constrain(domain,current,minimum);
    const double span=std::clamp(current.span*factor,minimumSpan(domain,minimum),domain.span);
    if(span>=domain.span)return domain;
    const double anchor=current.start+current.span*fraction;
    return constrain(domain,{anchor-span*fraction,span},minimum);
}
// Translate by a fraction of the current span without changing zoom.
inline Axis pan(Axis domain,Axis current,double fraction,double minimum){
    if(!valid(domain))return {0,1};
    current=constrain(domain,current,minimum);
    if(!std::isfinite(fraction))return current;
    const double offset=current.span*fraction;
    if(!std::isfinite(offset))return current;
    const double last=std::max(domain.start,domain.start+(domain.span-current.span));
    return {std::clamp(current.start+offset,domain.start,last),current.span};
}
// Screen Y increases downward, whereas voltage increases upward.
inline std::optional<Axis> verticalSelection(Axis current,double top,double bottom,double a,double b){
    if(!valid(current)||!std::isfinite(top)||!std::isfinite(bottom)||bottom<=top||
       !std::isfinite(a)||!std::isfinite(b))return std::nullopt;
    const auto fraction=[&](double y){return std::clamp((bottom-y)/(bottom-top),0.,1.);};
    const double lo=std::min(fraction(a),fraction(b)),hi=std::max(fraction(a),fraction(b));
    if(hi<=lo)return std::nullopt;
    return Axis{current.start+lo*current.span,(hi-lo)*current.span};
}
// Native pinch reports an incremental magnification, not a wheel delta.
inline double pinchFactor(double value){
    if(!std::isfinite(value)||value<=-1.)return 1.;
    return 1./std::clamp(1.+value,0.2,5.);
}
// Angle delta uses eighths of a degree; pixel delta covers smooth trackpads.
// Horizontal-only and phase-only events must not change the view.
inline double wheelFactor(int angleY,int pixelY){
    const double steps=angleY?angleY/120.0:pixelY/80.0;
    return std::exp(-std::log(1.25)*std::clamp(steps,-4.0,4.0));
}
}
