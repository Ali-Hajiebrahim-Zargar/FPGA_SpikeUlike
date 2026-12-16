#pragma once
#include "signal_replay.hpp"
#include "replay_playback.hpp"
#include <list>
#include <vector>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>
namespace xu5 {
inline bool inspectionOverlap(PlaybackRange a,PlaybackRange b){
    return std::min(a.end,b.end)>std::max(a.start,b.start);
}
inline std::size_t inspectionEffectiveBins(std::size_t bins,std::size_t tracks){
    return std::min({bins,std::size_t(100000),std::size_t(240000)/std::max<std::size_t>(1,tracks)});
}
inline bool inspectionResolution(PlaybackRange loaded,std::size_t bins,PlaybackRange view,std::size_t needed){
    const double span=loaded.end-loaded.start,visible=view.end-view.start;
    return playbackCovers(loaded,view)&&(span<=0||visible<=0||double(bins)*visible>=double(needed)*span*(1.-1e-9));
}
struct InspectionBufferPlan {
    PlaybackRange range;
    std::size_t bins;
};
// Align the surrounding buffer to viewport-sized tiles. Limit amplification
// for many tracks, and fall back to an exact preview if memory is constrained.
inline InspectionBufferPlan inspectionBuffer(PlaybackRange segment,PlaybackRange view,
        std::size_t screenBins,std::size_t tracks){
    const auto needed=inspectionEffectiveBins(screenBins,tracks);
    const auto cap=inspectionEffectiveBins(100000,tracks);
    const double span=view.end-view.start;
    if(span<=0||needed==0||cap/needed<2)return {view,needed};
    const double tile=std::floor((view.start-segment.start)/span);
    const double left=std::max(segment.start,std::min(view.start,segment.start+(tile-1)*span));
    const double right=std::min(segment.end,std::max(view.end,segment.start+(tile+3)*span));
    const double ratio=(right-left)/span;
    if(!std::isfinite(ratio)||ratio>double(cap)/double(needed))return {view,needed};
    return {{left,right},std::min(cap,std::max(needed,std::size_t(std::ceil(ratio*needed))))};
}
inline bool inspectionNearEdge(PlaybackRange loaded,PlaybackRange view,PlaybackRange segment){
    const double margin=(view.end-view.start)*.25;
    return (loaded.start>segment.start&&view.start-loaded.start<margin)||
           (loaded.end<segment.end&&loaded.end-view.end<margin);
}
// Bounded LRU cache of already reduced inspection intervals, not raw records.
// Owned by one replay page; clear on opening a file or changing its clock.
class ReplayInspectionCache {
public:
    using Data=std::vector<ReplayChannelPreview>;
    struct Entry {
        PlaybackRange range;
        std::vector<int> tracks;
        std::size_t bins,bytes;
        std::uint64_t id;
        Data data;
    };
private:
    std::list<Entry> entries_;
    std::size_t bytes_=0,limit_,maxEntries_;
    std::uint64_t serial_=0;
    PlaybackRange overview_{0,0};
    std::vector<int> overviewTracks_;
    static bool equal(PlaybackRange a,PlaybackRange b){return a.start==b.start&&a.end==b.end;}
    bool pinned(const Entry& e)const{return equal(e.range,overview_)&&e.tracks==overviewTracks_;}
    static std::size_t effectiveBins(std::size_t bins,std::size_t tracks){
        return std::min({bins,std::size_t(100000),std::size_t(240000)/std::max<std::size_t>(1,tracks)});
    }
    static std::size_t storage(const Data& data,const std::vector<int>& tracks){
        std::size_t n=sizeof(Entry)+tracks.capacity()*sizeof(int)+data.capacity()*sizeof(ReplayChannelPreview);
        for(const auto& d:data)n+=d.waveform.points.capacity()*sizeof(Sample)+
            d.eventBins.capacity()*sizeof(ReplayEventBin)+d.gaps.capacity()*sizeof(std::pair<double,double>);
        return n;
    }
    const Entry* touch(std::list<Entry>::iterator it){
        if(it==entries_.end())return nullptr;
        entries_.splice(entries_.begin(),entries_,it);return &entries_.front();
    }
    void erase(std::list<Entry>::iterator it){bytes_-=it->bytes;entries_.erase(it);}
public:
    explicit ReplayInspectionCache(std::size_t bytes=32u*1024u*1024u,std::size_t entries=8):limit_(bytes),maxEntries_(entries){}
    void clear(){entries_.clear();bytes_=0;overviewTracks_.clear();}
    std::size_t bytes()const{return bytes_;}
    std::size_t size()const{return entries_.size();}
    void protect(PlaybackRange range,const std::vector<int>& tracks){overview_=range;overviewTracks_=tracks;}
    // An exact interval is needed for authoritative statistics. A wider
    // interval may be used for a provisional display, never as exact stats.
    const Entry* exact(PlaybackRange range,const std::vector<int>& tracks,std::size_t bins){
        const auto needed=effectiveBins(bins,tracks.size());
        for(auto it=entries_.begin();it!=entries_.end();++it)
            if(equal(it->range,range)&&it->tracks==tracks&&it->bins>=needed)return touch(it);
        return nullptr;
    }
    const Entry* covering(PlaybackRange range,const std::vector<int>& tracks){
        auto best=entries_.end();double density=-1;
        for(auto it=entries_.begin();it!=entries_.end();++it){
            if(it->tracks!=tracks||it->range.start>range.start||it->range.end<range.end)continue;
            const double span=it->range.end-it->range.start;
            const double rate=span>0?double(it->bins)/span:std::numeric_limits<double>::infinity();
            if(rate>density){density=rate;best=it;}
        }
        return touch(best);
    }
    const Entry* overlapping(PlaybackRange range,const std::vector<int>& tracks){
        auto best=entries_.end();double overlap=0;
        for(auto it=entries_.begin();it!=entries_.end();++it){
            if(it->tracks!=tracks)continue;
            const double n=std::min(it->range.end,range.end)-std::max(it->range.start,range.start);
            if(n>overlap){overlap=n;best=it;}
        }
        return touch(best);
    }
    // Return a stable identity for the displayed result, or 0 if too big.
    std::uint64_t store(PlaybackRange range,const std::vector<int>& tracks,std::size_t bins,const Data& data){
        if(tracks.empty()||data.size()!=tracks.size()||!maxEntries_)return 0;
        bins=effectiveBins(bins,tracks.size());
        if(auto* hit=exact(range,tracks,bins))return hit->id;
        // A finer result supersedes a coarser one with identical boundaries.
        const auto cost=storage(data,tracks);
        if(cost>limit_)return 0;
        for(auto it=entries_.begin();it!=entries_.end();){
            if(equal(it->range,range)&&it->tracks==tracks){auto old=it++;erase(old);}
            else ++it;
        }
        while(entries_.size()>=maxEntries_||bytes_>limit_-cost){
            auto victim=entries_.end();
            for(auto it=entries_.rbegin();it!=entries_.rend();++it)
                if(!pinned(*it)){victim=std::prev(it.base());break;}
            if(victim==entries_.end())return 0;
            erase(victim);
        }
        entries_.push_front({range,tracks,bins,cost,++serial_,data});
        bytes_+=cost;return entries_.front().id;
    }
};
}
