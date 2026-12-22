#ifdef NDEBUG
#undef NDEBUG
#endif
#include "protocol.hpp"
#include "capture.hpp"
#include "dac_waveform.hpp"
#include <cassert>
#include <iostream>
#include <cstring>
using namespace xu5;
int main(){
    auto adc=adcCommand(0x07,0x2A,0x3F);
    assert((adc==Bytes{1,0x2A,7,0,0xFC}));
    assert((adcCommand(7,0,1)==Bytes{1,0,7,0,0x80}));
    assert((adcCommand(7,0,2)==Bytes{1,0,7,0,0x40}));
    assert((adcCommand(7,0,32)==Bytes{1,0,7,0,0x04}));
    // Phase 2 period is a conversion interval, not a per-channel interval.
    for(unsigned mask=1;mask<64;++mask){
        const auto m=Byte(mask);
        assert(adcPairMaskFromWire(adcWireMask(m))==m);
        const auto p=adcPeriodForChannelRate(m,10000);
        assert(p==std::llround(10000./adcPairCount(m)));
        assert(std::abs(adcChannelRate(m,p)-10000)<3);
        auto cmd=adcCommand(5,42,m,p);
        assert(cmd.size()==9&&cmd[3]==4&&cmd[4]==adcWireMask(m)&&be32(cmd.data()+5)==p);
    }
    assert((adcCommand(7,42,0x3f,1667)==Bytes{1,42,7,4,0xfc,0,0,6,0x83}));
    assert(adcPeriodForChannelRate(1,10000)==10000&&adcPeriodForChannelRate(3,10000)==5000);
    assert(adcPeriodForChannelRate(7,10000)==3333&&adcPeriodForChannelRate(63,10000)==1667);
    assert(adcChannelRate(0,1000)==0);
    auto rejects=[](auto fn){bool invalid=false;try{fn();}catch(const std::invalid_argument&){invalid=true;}assert(invalid);};
    rejects([]{adcPeriodForChannelRate(0,10000);});
    rejects([]{adcPeriodForChannelRate(1,0);});
    rejects([]{adcPeriodForChannelRate(63,200000);});
    rejects([]{adcPeriodForChannelRate(1,1e-8);});
    rejects([]{adcPeriodForChannelRate(1,std::numeric_limits<double>::quiet_NaN());});
    rejects([]{adcCommand(5,0,1,337);});
    rejects([]{adcCommand(5,0,64,1000);});
    assert(adcCommand(5,0,0,AdcMinPeriod).size()==9);
    rejects([]{adcStatusCommand(0,5,AdcStatusField::State);});
    for(int a=1;a<=4;++a)for(int field=0;field<3;++field)
        assert((adcStatusCommand(8,a,AdcStatusField(field))==Bytes{1,8,9,1,3,Byte((a-1)*3+field)}));
    AdcStatusCache cache;
    const auto now=AdcStatusCache::Clock::now();
    Frame statusFrame;statusFrame.version=V4;statusFrame.source=HPU;
    auto statusReply=[&](Byte selector,std::uint32_t val){
        statusFrame.payload={0x83,selector,0,0};put32(statusFrame.payload,val);
        cache.ingest(statusFrame,now);
    };
    for(int a=0;a<4;++a){
        statusReply(Byte(3*a),0x84030400u); // pairs 1+6; busy/error; FIFO full
        statusReply(Byte(3*a+1),std::uint32_t(1000+a));
        statusReply(Byte(3*a+2),a==3?0xffffffffu:std::uint32_t(a));
        const auto r=cache.snapshot(a+1,std::chrono::milliseconds(10),now);
        assert(r.complete()&&*r.activePairs()==0x21&&*r.busy()&&*r.configurationError()&&*r.fifoLevel()==1024);
        assert(*r.period()==std::uint32_t(1000+a)&&*r.droppedConversions()==(a==3?0xffffffffu:std::uint32_t(a)));
    }
    statusFrame.version=V3;statusReply(1,2);
    statusFrame.version=V4;statusFrame.payload={0x83,1,1,0,0,0,0,3};cache.ingest(statusFrame,now);
    statusFrame.payload={0x83,12,0,0,0,0,0,4};cache.ingest(statusFrame,now);
    assert(*cache.snapshot(1,std::chrono::milliseconds(10),now).period()==1000);
    assert(!cache.snapshot(1,std::chrono::milliseconds(10),now+std::chrono::milliseconds(11)).complete());
    cache.clear();assert(!cache.snapshot(1,std::chrono::milliseconds(10),now).activePairs());
    statusReply(1,10000);assert(cache.snapshot(1,std::chrono::milliseconds(10),now).fields[1]->replies==2);
    auto hread=hpuRead(9,0x48); assert((hread==Bytes{1,9,9,1,2,0x48}));
    auto hwrite=hpuWrite(0x10,0x48,0x02000100);
    assert((hwrite==Bytes{1,0x10,9,7,1,0x48,0x0f,0,2,0,1,0}));
    Bytes spike(422,0xA5);auto spikeFrame=buildCommand(0,12,spike);
    assert(spikeFrame.size()==427 && spikeFrame[0]==2 && spikeFrame[3]==1 && spikeFrame[4]==0xA5);
    auto period=dacPeriod(100000000.0,1000.0,125);assert(period==800);
    auto wave=dacWaveform(Wave::Sine,125,1.0,1.8);
    auto dac=dacLoad(10,1,0,0x05,period,wave);
    assert(dac.size()==260 && dac[3]==255 && dac[4]==0 && dac[5]==5 && dac[6]==0 && dac[7]==0 && dac[8]==3 && dac[9]==0x20);
    assert(Adc3Lut.size()==64 && Adc3Lut[0]==0x800 && Adc3Lut[16]==0xF08 && Adc3Lut[48]==0x0F8 && Adc3Lut[63]==0x750);
    Frame f;
    Bytes tm3{3,0xFE,0,0,0,100,7,2,1,0x0A,0xBC};
    assert(parseDatagram(tm3.data(),tm3.size(),f));
    assert(f.kind==Kind::Telemetry && f.version==3 && f.timestamp==100 && f.source==7 && f.payload.size()==3);
    Bytes tm1{1,0x33,0x12,0x34,0x05,2,7,0x08,0x08};
    assert(parseDatagram(tm1.data(),tm1.size(),f) && f.timestamp==0x1234 && f.source==5);
    assert(!parseDatagram(tm3.data(),tm3.size()-1,f));
    Frame echo;assert(parseDatagram(adc.data(),adc.size(),echo)&&echo.kind==Kind::CommandEcho);
    assert(parseDatagram(spikeFrame.data(),spikeFrame.size(),echo) && echo.version==V2 && echo.payload.size()==422);
    // The V3 telemetry counter spans ADC, HPU and DAC sources. Command
    // echoes and capture resets cannot create per-ADC false skips.
    TelemetrySequenceTracker seq;
    Frame tm;tm.kind=Kind::Telemetry;tm.version=V3;tm.seq=254;tm.source=5;seq.observe(tm);
    tm.seq=255;tm.source=9;seq.observe(tm);
    tm.seq=0;tm.source=1;seq.observe(tm);
    seq.observe(echo);
    tm.seq=1;tm.source=5;seq.observe(tm);
    assert(seq.stats().frames==4&&seq.stats().skips==0&&seq.stats().baselines==1);
    tm.seq=4;seq.observe(tm);assert(seq.stats().skips==2);
    seq.observe(tm);assert(seq.stats().repeated==1);
    tm.seq=132;seq.observe(tm);assert(seq.stats().ambiguous==1);
    tm.seq=131;seq.observe(tm);assert(seq.stats().ambiguous==2);
    seq.resetBaseline();tm.seq=12;seq.observe(tm);
    assert(seq.stats().baselines==2&&seq.stats().skips==2);
    tm.version=V1;seq.observe(tm);tm.version=V3;tm.seq=100;seq.observe(tm);
    assert(seq.stats().baselines==3&&seq.stats().skips==2);
    const auto quality=summarizeAdcTiming(std::vector<Sample>{{0,0,0},{.125,0,1},{.5,0,2},{.25,0,3},{.25,0,4}});
    assert(quality.samples==5&&quality.backwardSteps==1&&quality.repeatedTimes==1&&quality.positiveIntervals==3);
    assert(quality.spanSeconds==.5&&quality.receivedRateHz==8&&quality.medianSeconds==.125&&quality.p99Seconds==.25&&quality.maxSeconds==.25);
    assert(summarizeAdcTiming(std::vector<Sample>{}).samples==0);
    const auto equal=summarizeAdcTiming(std::vector<Sample>{{1,0,0},{1,0,1}});
    assert(equal.repeatedTimes==1&&equal.positiveIntervals==0&&equal.receivedRateHz==0);
    AdcCapture cap;
    assert(parseDatagram(tm3.data(),tm3.size(),f));cap.ingest(f,1e-6);
    auto recent=cap.recent(1,12);assert(recent.size()==1 && recent[0].code==0xABC && std::abs(recent[0].t-100e-6)<1e-10);
    assert(cap.stats().frames==1);
    for(int k=0;k<3000;++k){
        Bytes d{3,Byte(k),Byte((k>>24)&255),Byte((k>>16)&255),Byte((k>>8)&255),Byte(k),7,2,1,Byte((k>>8)&0x0f),Byte(k)};
        assert(parseDatagram(d.data(),d.size(),f)); cap.ingest(f,1e-6);
    }
    assert(cap.stats().counts[0]==3001);
    auto full=cap.full(1);assert(full.size()<130 && !full.empty());
    auto tail=cap.recent(1,4);assert(tail.size()==4);
    cap.clear();assert(cap.stats().frames==0);
    // V3 32-bit FPGA time counter wrap must remain monotonically extended.
    Bytes wrapA{3,1,0xFF,0xFF,0xFF,0xFE,7,2,1,0,1};
    Bytes wrapB{3,2,0,0,0,2,7,2,1,0,2};
    assert(parseDatagram(wrapA.data(),wrapA.size(),f));cap.ingest(f,1e-6);
    assert(parseDatagram(wrapB.data(),wrapB.size(),f));cap.ingest(f,1e-6);
    auto wraps=cap.recent(1,2);assert(wraps.size()==2 && wraps[1].t>wraps[0].t);
    assert(std::abs((wraps[1].t-wraps[0].t)-4e-6)<1e-8);
    // Clearing one plot must not reset acquisition stats, FPGA time, sample
    // indices or the history of its physically paired channel.
    f.seq=3;f.timestamp=3;f.payload={1,0,3,7,0,7};cap.ingest(f,1e-6);
    const auto beforeClear=cap.stats();
    cap.clearChannelHistory(1);
    assert(cap.rawForExport(1).empty()&&cap.full(1).empty());
    assert(cap.recent(7,1).at(0).code==7);
    assert(cap.stats().counts==beforeClear.counts&&cap.stats().frames==beforeClear.frames);
    assert(cap.window(1,beforeClear.latestTimeSeconds,1,100,DisplayReduction::MinMax,100).samples.empty());
    f.seq=4;f.timestamp=4;cap.ingest(f,1e-6);
    const auto fresh=cap.recent(1,1).at(0);
    assert(fresh.index==beforeClear.counts[0]&&fresh.t>beforeClear.latestTimeSeconds);
    cap.clearPlotHistory();
    assert(cap.recent(1,1).empty()&&cap.recent(7,1).empty()&&cap.stats().frames==beforeClear.frames+1);
    // Keep 250k newest received values and retain raw sample codes.
    cap.clear();
    for(int i=0;i<250100;++i){
        Bytes many{3,Byte(i),Byte(i>>24),Byte(i>>16),Byte(i>>8),Byte(i),7,2,1,Byte(i>>8),Byte(i)};
        assert(parseDatagram(many.data(),many.size(),f));cap.ingest(f,1e-6);
    }
    assert(cap.rawForExport(1).size()==250000);
    assert(cap.full(1).size()<5000);
    // Display windows are bounded in time, not by acquisition count.
    // Exact binary fractions make bin boundaries deterministic.
    ChannelCapture display;
    for(int i=0;i<1024;++i)display.add(i/1024.0, std::uint16_t(i==700?4095:i==10?0:100+i%7));
    const auto mm=display.window(1.0,0.5,8,DisplayReduction::MinMax,2000);
    assert(mm.rawCount==512 && mm.samples.size()<=8 && mm.maxCode==4095 && mm.minCode==100);
    assert(std::any_of(mm.samples.begin(),mm.samples.end(),[](const Sample&s){return s.code==4095;}));
    for(const auto&s:mm.samples)assert(s.t>=0.5&&s.t<=1.0);
    const auto dec=display.window(1.0,0.5,8,DisplayReduction::Decimate,2000);
    assert(dec.samples.size()==4 && dec.rawCount==512 && dec.samples.front().index==512 && dec.maxCode==4095);
    const auto avg=display.window(1.0,0.5,8,DisplayReduction::Average,2000);
    assert(avg.samples.size()==4 && avg.rawCount==512 && avg.maxCode==4095);
    const auto limited=display.window(1.0,1.0,100000,DisplayReduction::MinMax,32);
    assert(limited.rateLimited && limited.samples.size()<=64 && limited.rawCount==1024);
    const auto boundary=display.window(0.75,0.125,8,DisplayReduction::MinMax,2000,700);
    assert(boundary.rawCount==69 && boundary.minCode==100 && boundary.maxCode==4095);
    assert(display.window(2.0,0.25,8,DisplayReduction::MinMax,32).samples.empty());
    const auto automatic=display.window(1.0,0.5,0,DisplayReduction::MinMax,16);
    assert(automatic.samples.size()<=32 && !automatic.rateLimited);
    display.add(0.6,1); // late packet: do not binary search unordered timestamps
    const auto late=display.window(1.0,0.5,8,DisplayReduction::MinMax,32);
    assert(late.rawCount==513 && late.minCode==1 && late.maxCode==4095);
    assert(std::is_sorted(late.samples.begin(),late.samples.end(),[](const Sample&a,const Sample&b){return a.t<b.t;}));
    assert(display.raw.size()==1025); // display never modifies retained acquisition
    const auto rawWindow=display.window(1.0,0.5,1,DisplayReduction::Raw,2);
    assert(rawWindow.samples.size()==513&&rawWindow.rawCount==513&&rawWindow.historicalCount==0);
    assert(!rawWindow.rateLimited&&!rawWindow.rawHistoryLimited&&rawWindow.minCode==1&&rawWindow.maxCode==4095);
    assert(std::is_sorted(rawWindow.samples.begin(),rawWindow.samples.end(),ChannelCapture::before));
    for(const auto& s:rawWindow.samples){
        const auto& original=display.raw[std::size_t(s.index)];
        assert(s.t==original.t&&s.code==original.code);
    }
    const auto rawBaseline=display.window(1.0,0.5,0,DisplayReduction::Raw,1,1024);
    assert(rawBaseline.samples.size()==1&&rawBaseline.samples[0].index==1024);
    ChannelCapture duplicateTimes;
    duplicateTimes.add(1,10);duplicateTimes.add(1,20);duplicateTimes.add(2,30);
    const auto duplicates=duplicateTimes.window(1,0.5,0,DisplayReduction::Raw,1);
    assert(duplicates.samples.size()==2&&duplicates.samples[0].code==10&&duplicates.samples[1].code==20);
    ChannelCapture flat;
    flat.add(0.25,123);flat.add(0.375,123);
    const auto mean=flat.window(0.5,0.5,2,DisplayReduction::Average,32);
    assert(mean.samples.size()==1 && mean.samples[0].code==123 && mean.samples[0].t==0.3125);
    bool rejected=false;
    try{display.window(1.0,0,8,DisplayReduction::MinMax,32);}catch(const std::invalid_argument&){rejected=true;}
    assert(rejected);
    // A long display window survives raw eviction without enlarging raw RAM.
    ChannelCapture longHistory;
    constexpr int hz=65536;
    for(int i=0;i<=20*hz;++i)
        longHistory.add(double(i)/hz,std::uint16_t(i==hz?4095:i==2*hz?0:100));
    assert(longHistory.raw.size()==ChannelCapture::limit);
    const auto longView=longHistory.window(20,20,100,DisplayReduction::MinMax,2000);
    assert(longView.rawCount==20*hz+1);
    assert(longView.historicalCount==20*hz+1-ChannelCapture::limit);
    assert(longView.samples.size()<=4000&&longView.minCode==0&&longView.maxCode==4095);
    assert(std::any_of(longView.samples.begin(),longView.samples.end(),[](const Sample&s){return s.code==4095&&s.t==1;}));
    const auto longMean=longHistory.window(20,20,100,DisplayReduction::Average,2000);
    assert(longMean.rawCount==longView.rawCount&&longMean.historicalCount==longView.historicalCount);
    assert(longMean.samples.size()<=2000);
    const auto longDec=longHistory.window(20,20,100,DisplayReduction::Decimate,2000);
    assert(longDec.rawCount==longView.rawCount&&longDec.samples.front().t==0);
    const auto shortView=longHistory.window(20,0.01,10000,DisplayReduction::MinMax,2000);
    assert(shortView.historicalCount==0&&!shortView.rateLimited&&shortView.rawCount>0);
    const auto clipped=longHistory.window(20,20,100,DisplayReduction::MinMax,2000,hz);
    assert(clipped.rawCount<=19*hz+1&&clipped.rawCount>19*hz-100);
    const auto retainedRaw=longHistory.window(20,20,1,DisplayReduction::Raw,1);
    assert(retainedRaw.samples.size()==ChannelCapture::limit&&retainedRaw.rawCount==ChannelCapture::limit);
    assert(retainedRaw.historicalCount==0&&retainedRaw.rawHistoryLimited&&!retainedRaw.rateLimited);
    assert(retainedRaw.samples.front().index==longHistory.raw.front().index);
    const auto recentRaw=longHistory.window(20,0.01,0,DisplayReduction::Raw,1);
    assert(!recentRaw.rawHistoryLimited&&recentRaw.samples.size()>600);
    const auto nextIndex=longHistory.nextIndex;
    longHistory.clearHistory();
    assert(longHistory.raw.empty()&&longHistory.summary.empty()&&longHistory.history.empty()&&longHistory.buildingCount==0);
    assert(longHistory.window(20,20,100,DisplayReduction::MinMax,2000).samples.empty());
    longHistory.add(20.1,42);
    assert(longHistory.raw.front().index==nextIndex&&longHistory.raw.front().code==42);
    const auto clearedRaw=longHistory.window(20.1,20,0,DisplayReduction::Raw,1);
    assert(clearedRaw.samples.size()==1&&!clearedRaw.rawHistoryLimited);
    // Rebuild an archived bin to exercise time retention after clearing.
    for(std::size_t i=0;i<ChannelCapture::limit;++i)longHistory.add(20.2+double(i)/hz,100);
    assert(!longHistory.history.empty());
    longHistory.add(85,100);
    assert(longHistory.history.empty()); // 60 s time retention, even after gaps
    longHistory.clear();assert(longHistory.raw.empty()&&longHistory.history.empty());
    // HPU raw event word is big-endian and its address uses 9 low bits.
    HpuCapture hpu;
    Bytes he{3,2,0,0,0,5,9,4,0x40,0x0F,0x00,0x01,0xA5};
    assert(parseDatagram(he.data(),he.size(),f));hpu.ingest(f,1e-6);
    assert(hpu.count()==1 && hpu.recent(1)[0].rawEvent==0x0F0001A5u && hpu.recent(1)[0].address==0x1A5);
    auto event=f;event.timestamp=0xfffffffe;hpu.ingest(event,1e-6);
    event.timestamp=1;hpu.ingest(event,1e-6);
    const auto beforeClearHpu=hpu.historySnapshot(3);
    hpu.clearHistory();
    auto emptyHpu=hpu.historySnapshot(250000);
    assert(emptyHpu.events.empty()&&emptyHpu.info.total==3&&emptyHpu.info.sinceClear==0);
    assert(emptyHpu.info.revision>beforeClearHpu.info.revision&&hpu.histogram()[0x1a5]==0);
    event.timestamp=2;hpu.ingest(event,1e-6);
    auto nextHpu=hpu.historySnapshot(1);
    assert(nextHpu.info.total==4&&nextHpu.info.sinceClear==1&&nextHpu.events[0].index==4);
    assert(std::abs(nextHpu.events[0].fpgaSeconds-beforeClearHpu.events.back().fpgaSeconds-1e-6)<1e-8);
    // The HPU display query leaves the raw history intact and returns
    // closed timestamp windows, including equal and reordered timestamps.
    HpuCapture windowHpu;
    for(double t:{1.,2.,3.,3.,4.,5.})windowHpu.ingest(event,1e-6,t);
    auto hpuWindow=windowHpu.historyWindow(4.,1.);
    assert(hpuWindow.end==4.&&hpuWindow.events.size()==3&&hpuWindow.info.total==6);
    assert(hpuWindow.events.front().fpgaSeconds==3.&&hpuWindow.events.back().fpgaSeconds==4.);
    assert(!hpuWindow.possiblyTruncated(1.));
    windowHpu.ingest(event,1e-6,2.5);
    windowHpu.ingest(event,1e-6,6.);
    hpuWindow=windowHpu.historyWindow(6.,3.5);
    assert(hpuWindow.events.size()==6&&hpuWindow.events[4].fpgaSeconds==2.5);
    assert(windowHpu.historyWindow(10.,1.).events.empty());
    assert(windowHpu.historySnapshot(100).events.size()==8);
    windowHpu.clearHistory();
    assert(windowHpu.historyWindow(6.,30.).events.empty()&&windowHpu.count()==8);
    windowHpu.ingest(event,1e-6,6.);
    assert(windowHpu.historyWindow(6.,1.).events.size()==1);
    // Compare the reordered fast query with an exhaustive reference.
    windowHpu.clear();
    for(int i=0;i<1000;++i)windowHpu.ingest(event,1e-6,double(i)-(i%13==0?7.:0.));
    const auto fullHpuHistory=windowHpu.historySnapshot(1000);
    for(double end:{15.,500.,999.,1005.})for(double span:{1.,5.,30.}){
        auto result=windowHpu.historyWindow(end,span);
        std::vector<std::uint64_t> expected,actual;
        for(const auto& e:fullHpuHistory.events)if(e.fpgaSeconds>=end-span&&e.fpgaSeconds<=end)expected.push_back(e.index);
        for(const auto& e:result.events)actual.push_back(e.index);
        assert(expected==actual);
    }
    // A long run retains the existing cap, but only copies the requested time range.
    windowHpu.clear();
    for(int i=0;i<250002;++i)windowHpu.ingest(event,1e-6,double(i));
    assert(windowHpu.historySnapshot(250002).events.size()==250000);
    hpuWindow=windowHpu.historyWindow(250001.,5.);
    assert(hpuWindow.events.size()==6&&!hpuWindow.possiblyTruncated(5.));
    assert(windowHpu.historyWindow(250001.,250001.).possiblyTruncated(250001.));
    windowHpu.clearHistory();
    assert(!windowHpu.historyWindow(250001.,250001.).possiblyTruncated(250001.));
    auto raw= rebuildRaw(f);assert(raw==he);
    auto hd=hex(adc);assert(parseHex(hd)==adc);
    std::uint64_t errors=0;StreamParser stream;
    auto a=stream.feed(tm3.data(),4,errors);assert(a.empty());
    a=stream.feed(tm3.data()+4,tm3.size()-4,errors);
    assert(a.size()==1 && a[0].kind==Kind::Telemetry);
    // V4 uses a full unsigned big-endian timestamp, including bit 63.
    const std::uint64_t t64=0xfedcba9876543210ULL;
    const Bytes tm4{4,254,0xfe,0xdc,0xba,0x98,0x76,0x54,0x32,0x10,5,2,1,0x0a,0xbc};
    assert(parseDatagram(tm4.data(),tm4.size(),f));
    assert(f.version==V4&&f.kind==Kind::Telemetry&&f.timestamp==t64&&f.source==5);
    assert(rebuildRaw(f)==tm4);
    for(std::size_t n=0;n<tm4.size();++n)assert(!parseDatagram(tm4.data(),n,f));
    auto bad4=tm4;bad4[10]=10;assert(!parseDatagram(bad4.data(),bad4.size(),f));
    StreamParser v4stream;std::uint64_t v4errors=0;
    for(std::size_t i=0;i<tm4.size()-1;++i)assert(v4stream.feed(tm4.data()+i,1,v4errors).empty());
    Bytes rest{tm4.back()};rest.insert(rest.end(),tm3.begin(),tm3.end());rest.insert(rest.end(),adc.begin(),adc.end());
    auto frames=v4stream.feed(rest.data(),rest.size(),v4errors);
    assert(frames.size()==3&&frames[0].timestamp==t64&&frames[1].version==V3&&frames[2].kind==Kind::CommandEcho&&v4errors==0);
    TimestampManager v4clock;
    const auto ps=TimestampManager::tickFor(V4,1e-6);
    assert(ps==10000&&v4clock.advance(t64,V4,ps,1)==0);
    // A long host receive gap does not imply a V4 wrap.
    assert(v4clock.advance(t64+4,V4,ps,5000000000000ULL)==4);
    assert(v4clock.advance(t64+1,V4,ps)==1&&v4clock.late()==1&&v4clock.high()==4);
    assert(std::abs(v4clock.seconds(1)-1e-8)<1e-18);
    bool reset=false;try{v4clock.advance(t64-100000001,V4,ps);}
    catch(const TimestampDiscontinuity&){reset=true;}assert(reset);
    AdcCapture v4adc;HpuCapture v4hpu;
    assert(parseDatagram(tm4.data(),tm4.size(),f));v4adc.ingest(f,1e-6,0);
    assert(v4adc.stats().lastTime==t64&&v4adc.recent(1,1)[0].code==0xabc);
    // Raw live plots must keep the actual FPGA times, not an evenly spaced
    // sample index or the host's receive time. Include a gap, late packet,
    // and two samples at the same FPGA timestamp.
    AdcCapture v4rawCapture;TimestampManager v4rawClock;
    const std::array<std::uint64_t,5> tickOffsets{{0,100000000,250000000,225000000,250000000}};
    for(std::size_t i=0;i<tickOffsets.size();++i){
        Frame packet=f;packet.timestamp=t64+tickOffsets[i];packet.payload={1,0,Byte(i+1)};
        const auto wire=rebuildRaw(packet);Frame decoded;
        assert(parseDatagram(wire.data(),wire.size(),decoded));
        const auto seconds=v4rawClock.seconds(v4rawClock.advance(decoded.timestamp,V4,ps,1+i*1000000000ULL));
        v4rawCapture.ingest(decoded,1e-6,seconds);
    }
    const auto v4rawWindow=v4rawCapture.window(1,2.5,2.5,1,DisplayReduction::Raw,1);
    const std::array<double,5> expectedTimes{{0.,1.,2.25,2.5,2.5}};
    const std::array<std::uint16_t,5> expectedCodes{{1,2,4,3,5}};
    assert(v4rawWindow.samples.size()==expectedTimes.size());
    for(std::size_t i=0;i<expectedTimes.size();++i){
        assert(std::abs(v4rawWindow.samples[i].t-expectedTimes[i])<1e-12);
        assert(v4rawWindow.samples[i].code==expectedCodes[i]);
    }
    Frame v4event=f;v4event.source=HPU;v4event.timestamp=t64+4;v4event.payload={0x40,0,0,0,2};
    v4hpu.ingest(v4event,1e-6,v4clock.seconds(4));
    assert(v4hpu.recent(1)[0].fpgaTime==t64+4);
    assert(v4hpu.historyWindow(1.,.1).events.empty());
    TelemetrySequenceTracker v4seq;v4seq.observe(f);
    Frame ack=f;ack.source=1;ack.timestamp=0;ack.seq=123;ack.payload.assign(20,0);ack.payload[0]=0xb2;
    assert(firmwareWaveformReply(ack)&&!sharedClockObservation(ack));v4seq.observe(ack);
    Frame query=ack;query.seq=255;query.timestamp=42;query.payload[0]=0xa2;query.payload[4]=0x80;
    assert(!firmwareWaveformReply(query)&&!sharedClockObservation(query));v4seq.observe(query);
    v4event.seq=0;v4seq.observe(v4event);
    assert(v4seq.stats().frames==3&&v4seq.stats().skips==0&&v4seq.stats().ambiguous==0);
    // Timestamp zero is valid for real hardware packets.
    f.timestamp=0;assert(sharedClockObservation(f)&&!firmwareWaveformReply(f));
    f.version=V3;v4seq.observe(f);assert(v4seq.stats().baselines==2);
    std::cout<<"PASS: command compatibility, V1/V2/V3/V4 decode, timestamp, ADC capture, C++ peak envelope, TCP streaming\n";
}
