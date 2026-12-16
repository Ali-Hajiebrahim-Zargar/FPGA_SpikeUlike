#include "recording_manager.hpp"
#include "signal_replay.hpp"
#include <iostream>

using namespace xu5;
namespace {
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
struct Temp {
    std::filesystem::path dir=std::filesystem::temp_directory_path()/("xu5-sync-"+std::to_string(unixNanoseconds()));
    Temp(){check(std::filesystem::create_directory(dir),"temp directory");}
    ~Temp(){std::error_code e;std::filesystem::remove_all(dir,e);}
};
Frame v4(Byte source,Bytes payload,std::uint64_t time){
    Frame f;f.version=V4;f.source=source;f.payload=std::move(payload);f.timestamp=time;return f;
}
Frame adcStatus(Byte selector,std::uint32_t value,std::uint64_t time){
    Bytes p{0x83,selector,0,0};put32(p,value);return v4(HPU,std::move(p),time);
}
RecordedDdrEvent ddr(DdrOp op,int arg,std::uint64_t host){
    RecordedDdrEvent e;e.op=op;e.dac=2;e.argument=arg;e.requestedNs=host-1;e.observedNs=host;
    DdrReply r;r.dac=2;r.op=op;r.argument=Byte(arg);e.reply=r;return e;
}
}
int main(){
    try{
        Temp tmp;RecordingManager manager;
        constexpr auto main=RecordingManager::Primary;
        const auto channel=RecordingManager::channel(3,8);
        const auto aer=RecordingManager::Aer;
        constexpr std::uint64_t base=0xfedcba9800001000ULL; // beyond IEEE double's exact integer range
        RecordingSelection selection;selection.addAdcChannel(3,8);selection.addAerAddress(2);
        RecordingSelection single;single.addAdcChannel(3,8);
        RecordingSelection events;events.addAerAddress(2);
        manager.noteAdcTarget(3,10000,1);
        manager.noteAdcCommand(3,2,10000,10000,2);
        manager.ingest(adcStatus(8,7,base),1e-6,3); // before any recorder
        auto loaded=ddr(DdrOp::Commit,7,4);loaded.upload=RecordedDdrUpload{10000,257,0xdeadbeef,true,4};loaded.reply->ps=true;
        manager.noteDdr(loaded);
        manager.start(main,tmp.dir/"mixed.xu5sig",selection);
        manager.start(channel,tmp.dir/"channel.xu5sig",single);
        manager.start(aer,tmp.dir/"aer.xu5sig",events);
        check(manager.synchronization(main).start.adc[2].period==10000,"start period absent");
        check(manager.synchronization(main).start.adcReadbacks[2][2]->value==7,"pre-recording readback absent");
        check(manager.synchronization(main).start.ddrUploads[15]->crc==0xdeadbeef,"preloaded descriptor absent");
        manager.noteAdcCommand(3,6,5000,10000,5);
        manager.noteAdcCommand(3,2,0,0,6); // mask-only retains actual previous queued period
        manager.noteAdcCommand(1,1,4000,25000,7); // not selected, don't journal
        manager.ingest(adcStatus(8,8,base+1),1e-6,8);
        manager.noteDdr(ddr(DdrOp::Start,128,9));
        manager.ingest(v4(7,{8,0,1},base+4),1e-6,10);
        manager.ingest(v4(HPU,{0x40,0,0,0,2},base+2),1e-6,11); // late earlier timestamp
        manager.ingest(v4(7,{2,0,2},base+100),1e-6,12); // unselected sample
        manager.ingest(adcStatus(8,11,base+101),1e-6,13);
        auto query=ddr(DdrOp::Query,7,14);query.reply->flags=0x89;query.reply->timestamp=base+3;
        manager.noteDdr(query);
        manager.seal(channel);
        manager.noteAdcUnknown(3,15);
        manager.noteDdr(ddr(DdrOp::Stop,128,16));
        manager.ingest(v4(7,{8,0,3},base+5),1e-6,17);
        manager.stop(main);manager.stop(channel);manager.stop(aer);
        const auto s=manager.status(main);
        check(s.phase==UnifiedRecordingPhase::Completed&&s.writer.written==3,"metadata changed accepted records");
        check(s.timing.all.first->timestamp==base+4&&s.timing.all.last->timestamp==base+5,"file order anchors");
        check(s.timing.all.minV4==base+2&&s.timing.all.maxV4==base+5,"raw min/max includes unselected frames or missed late anchor");
        check(s.timing.sources[2].first->timestamp==base+4&&s.timing.sources[4].minV4==base+2,"source anchors");
        SignalReplay replay(tmp.dir/"mixed.xu5sig",ReplayClock::Fpga);
        check(std::abs(replay.duration()-3e-8)<1e-18,"replay timebase differs");
        const auto sync=manager.synchronization(main);
        check(sync.sealed&&sync.events.size()==6&&sync.omitted==0,"control observation routing");
        check(sync.firstAdcReadback[2][2]->value==8&&sync.lastAdcReadback[2][2]->value==11,"readback window");
        check(!sync.end.adc[2].pairs&&!sync.end.adc[2].period,"unknown configuration not preserved");
        const auto& queued=std::get<RecordedAdcEvent>(sync.events[1]).configuration;
        check(queued.period==5000&&queued.targetHz==0,"mask-only reset period incorrectly");
        const auto& q=std::get<RecordedDdrEvent>(sync.events[3]);
        check(q.reply->timestamp==base+3&&q.reply->timestampValid(),"exact LDAC observation");
        check(!sync.end.ddrUploads[15]&&!sync.end.ddrQueries[15],"STOP retained descriptor");
        const auto channelSync=manager.synchronization(channel);
        check(channelSync.events.size()==4&&channelSync.end.adc[2].period==5000&&channelSync.end.ddrUploads[15],"seal did not freeze metadata");
        check(manager.synchronization(aer).events.size()==3,"AER should retain DDR but not ADC configuration");
        // Bounded control history even when an application repeatedly queries.
        manager.start(main,tmp.dir/"bounded.xu5sig",selection);
        for(std::size_t i=0;i<RecordingSynchronization::MaxEvents+5;++i){
            query.observedNs=100+i;manager.noteDdr(query);
        }
        manager.noteTimestampDiscontinuity("clock reset");
        manager.stop(main);
        const auto bounded=manager.synchronization(main);
        check(bounded.events.size()==RecordingSynchronization::MaxEvents&&bounded.omitted==5,"unbounded history or missing count");
        check(!bounded.end.ddrQueries[15]&&!bounded.end.adcReadbacks[2][2],"clock reset retained stale metadata");
        check(manager.status(main).phase==UnifiedRecordingPhase::Failed,"reset integrity");
        manager.start(main,tmp.dir/"legacy.xu5sig",selection);
        auto legacy=v4(7,{8,0,1},31);legacy.version=V3;manager.ingest(legacy,1e-6,1000);
        manager.stop(main);
        check(!manager.status(main).timing.all.v4Only&&manager.synchronization(main).events.empty(),"legacy/restart leakage");
        std::cout<<"Recording synchronization metadata tests passed\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
