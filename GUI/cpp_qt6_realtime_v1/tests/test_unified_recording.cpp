#ifdef NDEBUG
#undef NDEBUG
#endif
#include "unified_recording.hpp"
#include "signal_replay.hpp"
#include <cassert>
#include <iostream>
#include <iterator>
using namespace xu5;
namespace {
struct Temp {
    std::filesystem::path dir;
    Temp(){
        auto root=std::filesystem::temp_directory_path();
        for(unsigned i=0;i<100;++i){
            auto p=root/("xu5-unified-"+std::to_string(unixNanoseconds())+"-"+std::to_string(i));
            if(std::filesystem::create_directory(p)){dir=p;return;}
        }
        throw std::runtime_error("Cannot create temp directory");
    }
    ~Temp(){std::error_code e;std::filesystem::remove_all(dir,e);}
};
Bytes read(const std::filesystem::path& p){
    std::ifstream in(p,std::ios::binary);
    return {std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>()};
}
template<class F> void rejects(F f){
    bool rejected=false;try{f();}catch(const std::invalid_argument&){rejected=true;}assert(rejected);
}
Frame frame(Byte source,Bytes payload,Byte seq=1,std::uint64_t time=100,Byte version=V3){
    Frame f;f.kind=Kind::Telemetry;f.source=source;f.payload=std::move(payload);
    f.seq=seq;f.timestamp=time;f.version=version;return f;
}
}
int main(){
    Temp tmp;
    RecordingSelection s;
    rejects([&]{s.validate();});
    rejects([&]{s.addAdcChannel(0,1);});
    rejects([&]{s.addAdcChannel(1,13);});
    rejects([&]{s.addAdcSignal("unknown");});
    rejects([&]{s.addAerAddress(512);});
    rejects([&]{s.addAerTaxel(67,{AerCircuit::SA});});
    rejects([&]{s.addAerTaxel(1,{AerCircuit::SA,static_cast<AerCircuit>(99)});});
    assert(s.empty());
    s.addAdcSignal("voltage_generator.vb_dc");
    s.addAdcChannel(2,1);s.addAdcSignal("sa.mem");s.addAdcChannel(4,12);
    s.addAerTaxel(1,{AerCircuit::SA,AerCircuit::FAEbb});
    s.addAerAddress(511);
    assert((s.requiredPairs()==std::array<Byte,4>{32,1,2,32}));
    assert(s.aerAddresses.count()==3&&s.aerAddresses.test(2)&&s.aerAddresses.test(511));
    UnifiedRecorder recorder;
    auto path=tmp.dir/"mixed.xu5sig";
    recorder.start(path,s,true);
    assert(recorder.activeAdcChannels(3)==0x80);
    Bytes expected{'X','U','5','S','I','G','2',0};
    const std::uint64_t host=123456789;
    auto send=[&](Frame f,std::initializer_list<std::pair<Byte,std::uint32_t>> records){
        recorder.ingest(f,1e-6,host);
        for(auto r:records)appendSignalRecord(expected,f,host,f.version==V3?1000000:1000000000,r.first,r.second);
    };
    send(frame(5,{6,0x0a,0xbc,12,0x00,0x55,6,0,0x11}),{{6,0xabc},{6,0x11}});
    send(frame(6,{1,0,0x22,7,0,0x33},2),{{1,0x22}});
    send(frame(7,{2,0,0x44,8,0,0x55},3),{{8,0x55}});
    send(frame(8,{12,0xf1,0x23},4,100,V3),{{12,0x123}});
    send(frame(9,{0x40,0xab,0xcd,0x00,0x02},5),{{0,0xabcd0002}});
    send(frame(9,{0x40,0,0,1,0xff},6),{{0,0x1ff}});
    send(frame(9,{0x40,0,0,0,3},7),{});
    send(frame(9,{0x82,0x48,0,0,2,0,1,0},8),{});
    auto echo=frame(5,{6,0,0});echo.kind=Kind::CommandEcho;send(echo,{});
    recorder.stop();
    auto result=recorder.status();
    assert(result.phase==UnifiedRecordingPhase::Completed&&result.writer.error.empty());
    assert(result.adcSamplesAccepted==5&&result.aerEventsAccepted==2);
    assert(result.adcAccepted[0][5]==2&&result.adcAccepted[2][1]==0&&result.adcAccepted[2][7]==1);
    assert(result.aerAccepted[2]==1&&result.aerAccepted[511]==1&&result.aerAccepted[3]==0);
    assert(result.writer.queued==7&&result.writer.written==7&&result.writer.dropped==0);
    assert(result.writer.bytesWritten==expected.size());
    assert(read(path)==expected&&recorder.activeAdcChannels(3)==0);
    const auto live=recorder.previewInfo();assert(live.enabled&&!live.failed);
    const auto preview=recorder.previewAdc(1,6,live.end,1,DisplayReduction::Raw,100);
    assert(preview.samples.size()==2&&preview.samples[0].t==0&&preview.samples[0].code==0xabc);
    assert(recorder.previewAdc(3,2,live.end,1,DisplayReduction::Raw,100).samples.empty());
    const auto events=recorder.previewEvents(live.end,1);
    assert(events.events.size()==2&&events.events[0].address==2&&events.events[1].address==511);
    assert(recorder.previewInfo().end==live.end);
    bool exists=false;try{recorder.start(path,s);}catch(const std::runtime_error&){exists=true;}assert(exists);
    recorder.start(tmp.dir/"second.xu5sig",s,true);recorder.stop();
    assert(recorder.previewEvents(0,1).events.empty());
    assert(recorder.status().writer.written==0&&recorder.status().adcSamplesAccepted==0);
    // Host arrival intervals deliberately differ from FPGA intervals.
    {
        RecordingSelection mixed;mixed.addAdcChannel(3,8);mixed.addAerAddress(2);
        UnifiedRecorder timing;timing.start(tmp.dir/"timing.xu5sig",mixed,true);
        timing.ingest(frame(7,{8,0,1},1,0xfffffffeu),1e-6,host);
        timing.ingest(frame(9,{0x40,0,0,0,2},2,2),1e-6,host+10000000);
        timing.ingest(frame(7,{8,0,2},3,0xffffffffu),1e-6,host+20000000);
        timing.stop();
        const auto info=timing.previewInfo();
        assert(info.enabled&&std::abs(info.end-4e-6)<1e-12);
        const auto adc=timing.previewAdc(3,8,info.end,1,DisplayReduction::Raw,100);
        const auto aer=timing.previewEvents(info.end,1);
        assert(adc.samples.size()==2&&std::abs(adc.samples.back().t-1e-6)<1e-12);
        assert(aer.events.size()==1&&std::abs(aer.events.front().time-4e-6)<1e-12);
        timing.start(tmp.dir/"time_error.xu5sig",mixed,true);
        timing.ingest(frame(7,{8,0,1},1,10000000),1e-6,host);
        timing.ingest(frame(9,{0x40,0,0,0,2},2,1),1e-6,host+1000);
        timing.stop();assert(timing.status().phase==UnifiedRecordingPhase::Failed);
        assert(!timing.status().fpgaTimeError.empty()&&timing.status().writer.written==2);
    }
    // Mixed V4 ADC/AER capture, across the old 32-bit boundary.
    {
        RecordingSelection mixed;mixed.addAdcChannel(3,8);mixed.addAerAddress(2);
        const auto v4path=tmp.dir/"v4.xu5sig";
        UnifiedRecorder timing;timing.start(v4path,mixed,true);
        const std::uint64_t base=0xabcdef01fffffffeULL;
        timing.ingest(frame(7,{8,0,1},1,base,V4),1e-6,host);
        timing.ingest(frame(9,{0x40,0,0,0,2},2,base+4,V4),1e-6,host+10000000);
        timing.ingest(frame(7,{8,0,2},3,base+1,V4),1e-6,host+20000000);
        timing.stop();
        assert(timing.status().phase==UnifiedRecordingPhase::Completed);
        const Bytes raw=read(v4path);
        assert(raw.size()==8+3*32&&raw[6]=='2'&&be64(raw.data()+8+8)==10000&&be64(raw.data()+8+16)==base);
        SignalReplay replay(v4path,ReplayClock::Fpga);
        assert(replay.count()==3&&replay.adcCount()==2&&replay.eventCount()==1&&replay.backward()==1);
        assert(std::abs(replay.duration()-4e-8)<1e-18);
        assert(std::abs(timing.previewInfo().end-replay.duration())<1e-18);
        std::ostringstream csv;
        assert(replay.exportTracksCsv(csv,{},0,replay.duration(),{1.8,1.8,1.8,1.8})==3);
        assert(csv.str().find(std::to_string(base+4))!=std::string::npos);
    }
    // At 64 kS/s the old 20k raw ring covered only 0.3125 s.
    {
        RecordingLivePreview view;RecordingSelection one;one.addAdcChannel(3,2);
        view.reset(true,one);
        auto f=frame(7,{2,0,0});
        for(std::uint64_t i=0;i<384001;++i){
            const auto code=std::uint16_t(i%2?3000:100);
            f.payload[1]=Byte(code>>8);f.payload[2]=Byte(code);
            view.adc(f,2,double(i)*15625e-9);
        }
        for(auto mode:{DisplayReduction::MinMax,DisplayReduction::Average,DisplayReduction::Decimate}){
            const auto w=view.window(3,2,6,5,mode,1000);
            assert(w.historicalCount>290000&&w.rawCount>319000);
            assert(!w.samples.empty()&&w.samples.front().t<1.005&&w.samples.back().t>5.99);
            assert(!w.rawHistoryLimited&&!w.historyRetentionLimited);
            assert(w.minCode==100&&w.maxCode==3000);
        }
        const auto raw=view.window(3,2,6,5,DisplayReduction::Raw,1000);
        assert(raw.samples.size()==20000&&raw.rawHistoryLimited&&raw.historicalCount==0);
        assert(raw.samples.front().t>5.68&&std::abs(raw.samples.back().t-6)<1e-9);
        ChannelCapture cap;cap.rawLimit=1;
        cap.add(0,100);cap.add(1,200);cap.add(62,300);
        assert(cap.window(62,63,0,DisplayReduction::MinMax,1000).historyRetentionLimited);
        cap.clearHistory();
        assert(!cap.window(62,63,0,DisplayReduction::MinMax,1000).historyRetentionLimited);
    }
    // Deterministic over-capacity rejection independent of worker timing.
    BinaryRecorder writer;
    writer.start(tmp.dir/"overflow.bin",{1});
    assert(!writer.pushBatch(Bytes(8*1024*1024+1,0),77));
    writer.stop();auto failure=writer.status();
    assert(failure.dropped==77&&failure.written==0&&!failure.error.empty());
    writer.start(tmp.dir/"batch.bin",{42});
    assert(writer.pushBatch({1,2,3,4},2));writer.push({5});
    writer.stop();assert(writer.status().written==3&&writer.status().queued==3);
    assert((read(tmp.dir/"batch.bin")==Bytes{42,1,2,3,4,5}));
    std::cout<<"PASS: selection, mixed-source XU5SIG2, filtering, batch counters, restart and overflow\n";
}
