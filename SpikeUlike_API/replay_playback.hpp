#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
namespace xu5 {
struct PlaybackRange {
    double start,end;
};
inline PlaybackRange playbackWindow(double position,double duration){
    return {position-duration,position};
}
// Clamp only the file read, not the visible axis: empty history must stay empty.
inline PlaybackRange playbackSamples(PlaybackRange segment,double position,double duration){
    return {std::max(segment.start,position-duration),std::min(segment.end,position)};
}
inline PlaybackRange playbackChunk(PlaybackRange segment,double position,double duration,double speed){
    const auto visible=playbackSamples(segment,position,duration);
    return {visible.start,std::min(segment.end,position+std::max(duration,.25*speed))};
}
inline bool playbackCovers(PlaybackRange cache,PlaybackRange visible){
    constexpr double eps=1e-12;
    return cache.start<=visible.start+eps&&cache.end+eps>=visible.end;
}
// Immutable grid for one playback configuration. Buffer extent may adapt
// to observed read latency without changing the reduction grid.
struct PlaybackBufferPlan {
    double window=5,speed=1,width=.001,maxAhead=10;
    static PlaybackBufferPlan make(double window,double speed,std::size_t screenBins,std::size_t tracks){
        const auto cap=std::min<std::size_t>(100000,240000/std::max<std::size_t>(1,tracks));
        const double ahead=std::max(2*window,4*speed);
        // Reserve room for aligned endpoints and a partial final bin.
        const double width=std::max(window/double(std::max<std::size_t>(1,screenBins)),
            (window+ahead)/double(std::max<std::size_t>(1,cap>4?cap-4:1)));
        return {window,speed,width,ahead};
    }
    double ahead(double readSeconds)const{
        return std::clamp(std::max(window, speed*(1.0+3*std::max(0.,readSeconds))),width,maxAhead);
    }
    PlaybackRange chunk(PlaybackRange segment,double position,double readSeconds)const{
        const auto visible=playbackSamples(segment,position,window);
        return {std::max(segment.start,std::floor(visible.start/width)*width),
                std::min(segment.end,std::ceil((position+ahead(readSeconds))/width)*width)};
    }
    bool shouldPrefetch(PlaybackRange segment,PlaybackRange active,double position,double readSeconds)const{
        if(active.end>=segment.end)return false;
        const double remaining=std::max(0.,active.end-position);
        const double lead=std::max(.35*speed, speed*(2.5*std::max(0.,readSeconds)+.15));
        return remaining<=std::max(lead,.5*ahead(readSeconds));
    }
    PlaybackRange next(PlaybackRange segment,PlaybackRange active,double position,double readSeconds)const{
        // Include some overlap beyond the visible history so the GUI can
        // switch before the old buffer runs out, not at a hard boundary.
        const double overlap=std::min(ahead(readSeconds)*.25,std::max(width,.15*speed));
        const double target=std::max(position,active.end-overlap);
        return chunk(segment,target,readSeconds);
    }
};
inline std::size_t playbackBins(PlaybackRange chunk,double duration,std::size_t screenBins,std::size_t channels){
    const auto cap=std::min<std::size_t>(100000,240000/std::max<std::size_t>(1,channels));
    const double wanted=std::ceil(std::max(1.,(chunk.end-chunk.start)/duration)*double(screenBins));
    return std::size_t(std::clamp(wanted,1.,double(cap)));
}
}
