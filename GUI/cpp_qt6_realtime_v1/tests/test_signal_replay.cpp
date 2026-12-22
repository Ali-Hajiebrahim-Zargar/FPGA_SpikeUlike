#ifdef NDEBUG
#undef NDEBUG
#endif
#include "signal_replay.hpp"
#include "ddr_samples.hpp"
#include "signal_recording.hpp"
#include "replay_demo.hpp"
#include "replay_playback.hpp"
#include "replay_inspection_cache.hpp"
#include <cassert>
#include <sstream>
#include <chrono>
using namespace xu5;
int main(){
    const auto path=std::filesystem::temp_directory_path()/("xu5-replay-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".xu5sig");
    {
        std::ofstream f(path,std::ios::binary);f.write("XU5SIG1\0",8);
        auto put64=[](Bytes& b,std::uint64_t v){put32(b,std::uint32_t(v>>32));put32(b,std::uint32_t(v));};
        for(std::uint32_t i=0;i<6000;++i)for(Byte ch:{Byte(1),Byte(7)}){
            Bytes b;put64(b,1000000000ULL+i*1000000ULL);put64(b,1000000000ULL);
            put32(b,0xfffff000u+i);b.insert(b.end(),{Byte(i),V3,5,ch});put32(b,ch==1&&i==4500?4095:100);
            f.write(reinterpret_cast<const char*>(b.data()),b.size());
        }
    }
    SignalReplay r(path);
    assert(r.count()==12000&&r.adc()==1&&std::abs(r.duration()-5.999)<1e-8);
    auto p=r.preview(1,4,5,10);
    assert(p.count==1001&&p.points.size()<=20);
    assert(std::any_of(p.points.begin(),p.points.end(),[](const Sample&s){return s.code==4095;}));
    std::ostringstream csv;
    assert(r.exportCsv(csv,1,4,5,2.5)==1001);
    const auto text=csv.str();
    assert(std::count(text.begin(),text.end(),'\n')==1002);
    assert(text.find("time_s,host_time_ns,fpga_timestamp,tick_ps,sequence,version,adc,channel,raw_code,voltage_v\n")==0);
    assert(text.find(",1,1,4095,")!=std::string::npos);
    // DAC CSV export preserves the original selected channel samples and
    // rebases a nonzero segment. Round-trip through the actual DAC importer.
    const auto dacPath=std::filesystem::path(path.string()+".csv");
    {
        std::ofstream out(dacPath);
        const auto result=r.exportDacCsv(out,1,4,5,1.8,1.8);
        assert(result.samples==1001&&result.duplicates==0);
    }
    {
        std::vector<DdrTimestampedPoint> source;
        const auto wave=readTimestampedDdrSamples(dacPath,1.8,{}, {},&source);
        assert(wave.period==100000&&wave.samples.size()==1001);
        assert(source.front().time==0&&std::abs(source.back().time-1.)<1e-12);
        assert(wave.samples[500]==65519&&wave.samples[0]==1600);
    }
    std::filesystem::remove(dacPath);
    std::ostringstream group;
    assert(r.exportCsv(group,0,4,5,2.5)==2002);
    std::atomic<bool> cancel{true};bool rejected=false;
    try{r.exportCsv(group,0,0,1,2.5,&cancel);}catch(const std::exception&){rejected=true;}
    assert(rejected);
    auto many=r.previewMany({1,7},4,5,10);
    assert(many.size()==2&&many[0].waveform.count==1001&&many[1].waveform.count==1001);
    assert(many[0].maxCode==4095&&many[1].minCode==100&&many[1].sigmaCode()==0);
    assert(many[0].waveform.points.size()<=20);
    assert(std::abs(many[0].meanCode-(100.0*1000+4095)/1001)<1e-8);
    bool duplicate=false;try{r.previewMany({1,1},0,1,10);}catch(const std::invalid_argument&){duplicate=true;}assert(duplicate);
    std::filesystem::remove(path);
    writeReplayDemo(path,false);
    SignalReplay demo(path);
    assert(demo.adc()==1&&demo.count()==287012&&demo.backward()==0&&std::abs(demo.duration()-12)<1e-8);
    auto all=demo.previewMany({5,6,8,9,12},0,demo.duration(),100);
    assert(all[0].waveform.count==24001&&all[0].sigmaCode()==0);
    assert(all[1].minCode<250&&all[1].maxCode>1400);
    assert(all[2].waveform.count==23001&&all[2].gaps.size()==1);
    assert(std::abs(all[2].maxStep-.5005)<1e-8);
    assert(all[3].maxCode==2867&&std::any_of(all[3].waveform.points.begin(),all[3].waveform.points.end(),[](const Sample& s){return s.code==2867;}));
    std::filesystem::remove(path);
    writeReplayDemo(path);
    SignalReplay mixedDemo(path,ReplayClock::Auto);
    assert(mixedDemo.clock()==ReplayClock::Fpga&&mixedDemo.sourceCount()==2);
    assert(mixedDemo.adcCount()==287012&&mixedDemo.eventCount()==2140);
    assert(mixedDemo.count()==289152&&mixedDemo.backward()==0&&std::abs(mixedDemo.duration()-12)<1e-8);
    const int sa=replayAerTrack(aerAddress(1,AerCircuit::SA));
    const int dense=replayAerTrack(aerAddress(1,AerCircuit::ACELow));
    assert(mixedDemo.tracks()[sa-1]==240&&mixedDemo.tracks()[dense-1]==1000);
    assert(mixedDemo.tracks()[replayAerTrack(0)-1]==240&&mixedDemo.tracks()[replayAerTrack(1)-1]==240);
    assert(mixedDemo.tracks()[replayAerTrack(7)-1]==420);
    auto demoTracks=mixedDemo.previewTracks({11,sa,dense},0,mixedDemo.duration(),100);
    assert(demoTracks[0].waveform.count==24001&&demoTracks[1].waveform.count==240);
    assert(std::abs(demoTracks[1].eventBins.front().first-.05)<1e-12);
    assert(demoTracks[2].waveform.count==1000&&demoTracks[2].eventBins.size()<1000);
    auto zoomed=mixedDemo.previewTracks({dense},8.1,8.11,1000);
    assert(zoomed[0].waveform.count>=20&&zoomed[0].waveform.count<=21);
    for(const auto& bin:zoomed[0].eventBins)assert(bin.count==1&&bin.first==bin.last);
    std::ostringstream demoEvents;
    assert(mixedDemo.exportTracksCsv(demoEvents,{sa},0,mixedDemo.duration(),{2.5,2.5,2.5,2.5})==240);
    assert(demoEvents.str().find(",9,AER,,,2,,2,")!=std::string::npos);
    std::filesystem::remove(path);
    // Mixed source IDs never collide, host time preserves common origin.
    {
        std::ofstream f(path,std::ios::binary);f.write("XU5SIG2\0",8);
        Frame frame;frame.kind=Kind::Telemetry;frame.version=V3;frame.seq=1;
        auto add=[&](Byte source,Byte ch,std::uint32_t raw,std::uint64_t host,std::uint32_t timestamp){
            frame.source=source;frame.timestamp=timestamp;
            auto record=signalRecord(frame,host,1000000,ch,raw);
            f.write(reinterpret_cast<const char*>(record.data()),record.size());
        };
        add(5,1,100,1000000000,100);
        add(7,1,200,1001000000,17);
        add(9,0,0xabcd0002,1002000000,999);
        add(9,0,0xffff0002,1002000000,999);
        add(8,12,4095,1003000000,1);
        add(9,0,511,1004000000,1000);
        add(5,1,110,1005000000,105);
    }
    SignalReplay mixed(path,ReplayClock::Host);
    assert(mixed.clock()==ReplayClock::Host&&mixed.adc()==0&&mixed.sourceCount()==4);
    assert(mixed.adcCount()==4&&mixed.eventCount()==3&&mixed.count()==7);
    assert(std::abs(mixed.duration()-.005)<1e-12);
    assert(mixed.tracks()[replayAdcTrack(3,1)-1]==1);
    auto tracks=mixed.previewTracks({1,25,replayAerTrack(2),replayAerTrack(511)},0,mixed.duration(),1);
    assert(tracks[0].waveform.count==2&&tracks[1].waveform.count==1&&tracks[1].minCode==200);
    assert(tracks[2].waveform.count==2&&tracks[2].eventBins.size()==1&&tracks[2].eventBins[0].count==2);
    assert(std::abs(tracks[2].eventBins[0].first-.002)<1e-12);
    assert(tracks[3].waveform.count==1);
    std::ostringstream rawMixed;
    assert(mixed.exportTracksCsv(rawMixed,{25,replayAerTrack(2)},0,mixed.duration(),{1.8,1.8,2.5,1.8})==3);
    assert(rawMixed.str().find(",7,ADC,3,1,,200,,")!=std::string::npos);
    assert(rawMixed.str().find(",9,AER,,,2,,2882338818,")!=std::string::npos);
    SignalReplay fpgaMixed(path,ReplayClock::Auto);
    assert(fpgaMixed.clock()==ReplayClock::Fpga&&fpgaMixed.backward()==3);
    assert(std::abs(fpgaMixed.duration()-.000999)<1e-12);
    const auto lateTracks=fpgaMixed.previewTracks({25,replayAerTrack(2)},0,.0001,100);
    assert(lateTracks[0].waveform.count==1&&lateTracks[1].waveform.count==0);
    TimestampManager tm;
    const auto first=tm.advance(0xfffffffeu,V3,1000000);
    assert(tm.advance(2,V3,1000000)==first+4);
    assert(tm.advance(0xffffffffu,V3,1000000)==first+1);
    assert(tm.advance(3,V3,1000000)==first+5&&tm.late()==1);
    std::filesystem::remove(path);
    // A late packet in a later index block must still be found by seeking
    // an earlier interval. A late packet before the first record sets t=0.
    {
        std::ofstream f(path,std::ios::binary);f.write("XU5SIG2\0",8);
        Frame tm;tm.kind=Kind::Telemetry;tm.version=V3;tm.source=5;
        auto add=[&](std::uint32_t t,Byte source,Byte ch,std::uint32_t raw,std::uint64_t i){
            tm.timestamp=t;tm.source=source;tm.seq=Byte(i);
            auto bytes=signalRecord(tm,1000000000ULL+i*1000,1000000,ch,raw);
            f.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());
        };
        for(std::uint32_t i=0;i<4096;++i)add(0xfffffff0u+i,5,1,100,i);
        add(0xffffffefu,9,0,2,4096); // previous epoch; later arrival
        add(0xfffffffau,7,1,200,4097);
        add(0xfffffff0u+4098u,5,1,300,4098);
    }
    {
        SignalReplay lateBlock(path,ReplayClock::Auto);
        assert(lateBlock.clock()==ReplayClock::Fpga&&lateBlock.backward()==2);
        auto p=lateBlock.previewTracks({1,25,replayAerTrack(2)},0,12.5e-6,100);
        assert(p[0].waveform.count==12&&p[1].waveform.count==1&&p[2].waveform.count==1);
        assert(p[2].eventBins.front().first==0);
        std::ostringstream raw;
        assert(lateBlock.exportTracksCsv(raw,{},0,12.5e-6,{1.8,1.8,1.8,1.8})==14);
        TimestampManager gap;gap.advance(1,V3,1000000,1000000000);
        bool ambiguous=false;try{gap.advance(2,V3,1000000,2200000000000ULL);}catch(const TimestampDiscontinuity&){ambiguous=true;}
        assert(ambiguous);
    }
    std::filesystem::remove(path);
    // Mixed V4 recording with genuinely irregular, late and duplicate
    // timestamps. Only one ADC is exported; last record wins on duplicates.
    {
        std::ofstream f(path,std::ios::binary);f.write("XU5SIG2\0",8);
        Frame tm;tm.kind=Kind::Telemetry;tm.version=V4;
        auto add=[&](std::uint64_t t,Byte source,Byte ch,std::uint32_t raw,std::uint64_t host){
            tm.timestamp=1000000000ULL+t;tm.source=source;
            const auto bytes=signalRecord(tm,1000000000ULL+host,10000,ch,raw);
            f.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());
        };
        add(0,5,1,4095,0);
        add(100000,6,3,0,1000000);
        add(300000,6,3,3072,2000000);
        add(200000,6,3,1024,3000000);
        add(200000,6,3,2048,3000000);
        add(450000,6,3,1024,4000000);
        add(500000,9,0,2,5000000);
    }
    {
        SignalReplay late(path,ReplayClock::Fpga);
        const int track=replayAdcTrack(2,3);
        assert(late.backward()==2);
        {
            std::ofstream out(dacPath);
            const auto result=late.exportDacCsv(out,track,.0005,late.duration(),1.8,1.8);
            assert(result.samples==4&&result.duplicates==1);
        }
        {
            std::ifstream in(dacPath);std::string header;std::getline(in,header);
            assert(header=="time_s,voltage_v");
        }
        std::vector<DdrTimestampedPoint> source;
        const auto wave=readTimestampedDdrSamples(dacPath,1.8,100000,{},&source);
        assert(source.size()==4&&source[0].time==0&&source[0].voltage==0);
        assert(std::abs(source[1].time-.001)<1e-12&&source[1].voltage==.9);
        assert(std::abs(source[2].time-.002)<1e-12&&source[2].voltage==1.35);
        assert(std::abs(source[3].time-.0035)<1e-12&&source[3].voltage==.45);
        assert(wave.samples.size()==5&&wave.samples.front()==0&&wave.samples.back()==16384);
        assert(wave.samples[1]==32768&&wave.samples[2]==49151);
        std::filesystem::remove(dacPath);
        // Host basis is streaming and uses the same duplicate policy.
        SignalReplay host(path,ReplayClock::Host);
        {
            std::ostringstream csv;
            const auto result=host.exportDacCsv(csv,track,0,host.duration(),1.8,1.8);
            assert(result.samples==4&&result.duplicates==1);
            const auto data=csv.str();
            assert(std::count(data.begin(),data.end(),'\n')==5);
        }
        auto reject=[&](int id,double a,double b,double scale,const std::atomic<bool>* flag=nullptr){
            std::ostringstream csv;bool failed=false;
            try{late.exportDacCsv(csv,id,a,b,scale,1.8,flag);}catch(const std::exception&){failed=true;}
            assert(failed);
        };
        reject(track,0,late.duration(),2.5); // 3072 / 4096 * 2.5 > 1.8 V
        reject(replayAerTrack(2),0,late.duration(),1.8);
        reject(0,0,late.duration(),1.8);
        reject(track,0,.0015,1.8); // only one timestamp in interval
        reject(track,0,.0005,1.8); // no samples
        reject(track,0,late.duration(),0);
        reject(track,0,late.duration(),1.8,&cancel);
    }
    std::filesystem::remove(path);
    // A selected but silent address must produce an empty, valid track.
    writeReplayDemo(path,false);
    {
        SignalReplay adcOnly(path,ReplayClock::Auto);
        auto silent=adcOnly.previewTracks({1,replayAerTrack(2)},0,adcOnly.duration(),100);
        assert(silent.size()==2&&silent[0].waveform.count==24001);
        assert(silent[1].waveform.count==0&&silent[1].eventBins.empty());
        assert(silent[1].waveform.start==0&&silent[1].waveform.end==adcOnly.duration());
        std::ostringstream csv;
        assert(adcOnly.exportTracksCsv(csv,{replayAerTrack(2)},0,adcOnly.duration(),{2.5,2.5,2.5,2.5})==0);
    }
    std::filesystem::remove(path);
    {std::ofstream f(path,std::ios::binary);f.write("XU5SIG1\0",8);}
    {
        SignalReplay empty(path,ReplayClock::Auto,nullptr,5.);
        assert(empty.clock()==ReplayClock::Host&&empty.count()==0&&empty.duration()==5.);
        auto silent=empty.previewTracks({replayAerTrack(2),replayAerTrack(7)},0,5.,100);
        assert(silent.size()==2&&silent[0].waveform.count==0&&silent[1].eventBins.empty());
        std::ostringstream csv;
        assert(empty.exportTracksCsv(csv,{replayAerTrack(2)},0,5.,{2.5,2.5,2.5,2.5})==0);
    }
    std::filesystem::remove(path);
    // Playback axis is full duration from the first sample, even for
    // a selected segment that starts at a nonzero recording time.
    auto near=[](double a,double b){return std::abs(a-b)<1e-9;};
    const PlaybackRange seg{3,12};
    auto initial=playbackWindow(3,5);
    assert(near(initial.start,-2)&&near(initial.end,3));
    auto early=playbackWindow(3.2,5);
    assert(near(early.start,-1.8)&&near(early.end-early.start,5));
    auto late=playbackWindow(10,5);
    assert(near(late.start,5)&&near(late.end-late.start,5));
    auto read=playbackSamples(seg,3.2,5);
    assert(near(read.start,3)&&near(read.end,3.2));
    auto chunk=playbackChunk(seg,3.2,.01,1);
    assert(near(chunk.start,3.19)&&near(chunk.end,3.45));
    assert(playbackCovers(chunk,playbackSamples(seg,3.3,.01)));
    assert(!playbackCovers(chunk,playbackSamples(seg,3.5,.01)));
    assert(!playbackCovers(chunk,playbackSamples(seg,3.3,1)));
    assert(playbackBins(chunk,.01,1000,3)>=26000&&playbackBins(chunk,.01,1000,3)<=26001);
    assert(playbackBins(chunk,.001,4000,12)<=20000);
    assert(near(playbackChunk(seg,11.99,.1,10).end,12));
    const auto plan=PlaybackBufferPlan::make(5,1,2000,3);
    const PlaybackRange longSegment{0,120};
    auto active=plan.chunk(longSegment,10,.1);
    assert(playbackCovers(active,playbackSamples(longSegment,10,5)));
    assert(!plan.shouldPrefetch(longSegment,active,10,.1));
    assert(plan.shouldPrefetch(longSegment,active,active.end-.1,.1));
    auto next=plan.next(longSegment,active,active.end-.1,.1);
    assert(next.end>active.end&&playbackCovers(next,playbackSamples(longSegment,active.end,5)));
    auto slower=plan.chunk(longSegment,10,3.);
    assert(slower.end>=active.end);
    const auto manyTracksPlan=PlaybackBufferPlan::make(.01,10,4000,560);
    auto bounded=manyTracksPlan.chunk(longSegment,30,10.);
    assert(std::floor(bounded.end/manyTracksPlan.width)-std::floor(bounded.start/manyTracksPlan.width)+1<=240000/560);
    {
        const PlaybackRange seg{0,100},view{35,45};
        const auto plan=inspectionBuffer(seg,view,1000,2);
        assert(plan.range.start==20&&plan.range.end==60&&plan.bins==4000);
        assert(inspectionResolution(plan.range,plan.bins,view,1000));
        assert(inspectionResolution(plan.range,plan.bins,{36,46},1000));
        assert(!inspectionNearEdge(plan.range,view,seg));
        assert(inspectionNearEdge(plan.range,{49,59},seg));
        assert(!inspectionOverlap({0,5},{5,10}));
        assert(inspectionOverlap({0,5},{4,10}));
        const auto many=inspectionBuffer(seg,view,4000,100);
        assert(many.range.start==35&&many.range.end==45&&many.bins==2400);
    }
    // Inspection cache keeps the selected overview pinned while finer
    // intervals churn. A covering overview is not an exact statistics hit.
    {
        ReplayInspectionCache inspect(1024*1024,3);
        const std::vector<int> tracks{1,replayAerTrack(2)};
        const PlaybackRange overview{0,12};
        ReplayInspectionCache::Data sample(2);
        sample[0].channel=tracks[0];sample[1].channel=tracks[1];
        sample[0].waveform.points.push_back({1,123,1});
        sample[1].eventBins.push_back({1,1,1});
        inspect.protect(overview,tracks);
        const auto overviewId=inspect.store(overview,tracks,1000,sample);
        assert(overviewId&&inspect.exact(overview,tracks,1000)->id==overviewId);
        assert(!inspect.exact({2,3},tracks,1000));
        assert(inspect.covering({2,3},tracks)->id==overviewId);
        assert(inspect.overlapping({2,3},tracks)->id==overviewId);
        assert(!inspect.overlapping({2,3},{1}));
        assert(!inspect.exact(overview,{1},1000)&&!inspect.covering({2,3},{1}));
        for(int i=1;i<=5;++i){
            const PlaybackRange zoom{double(i),double(i)+.5};
            assert(inspect.store(zoom,tracks,1000,sample));
        }
        assert(inspect.size()==3&&inspect.bytes()<=1024*1024);
        assert(inspect.exact(overview,tracks,1000)->id==overviewId);
        assert(!inspect.exact({1,1.5},tracks,1000));
        assert(inspect.exact({5,5.5},tracks,500));
        assert(!inspect.exact({5,5.5},tracks,2000));
        const auto refined=inspect.store({5,5.5},tracks,2000,sample);
        assert(refined&&inspect.exact({5,5.5},tracks,2000)->id==refined);
        inspect.clear();assert(!inspect.size()&&!inspect.bytes()&&!inspect.covering(overview,tracks));
        ReplayInspectionCache tiny(1,1);
        assert(!tiny.store(overview,tracks,1000,sample)&&tiny.bytes()==0);
    }
    // Interior bins have identical original extrema across overlapped reads.
    writeReplayDemo(path,false);
    {
        SignalReplay stable(path,ReplayClock::Host);
        auto a=stable.previewTracks({1},0,3,2000,nullptr,.01);
        auto b=stable.previewTracks({1},1,4,2000,nullptr,.01);
        std::vector<std::uint64_t> left,right;
        for(auto p:a[0].waveform.points)if(p.t>=1.1&&p.t<2.9)left.push_back(p.index);
        for(auto p:b[0].waveform.points)if(p.t>=1.1&&p.t<2.9)right.push_back(p.index);
        assert(!left.empty()&&left==right);
    }
    std::filesystem::remove(path);
}
