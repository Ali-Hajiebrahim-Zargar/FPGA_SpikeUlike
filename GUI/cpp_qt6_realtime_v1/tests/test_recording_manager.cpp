#include "recording_manager.hpp"
#include <iostream>
#include <iterator>

using namespace xu5;
namespace {
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
struct Temp {
    std::filesystem::path dir;
    Temp(){
        for(unsigned i=0;i<100;++i){
            auto p=std::filesystem::temp_directory_path()/("xu5-recording-manager-"+std::to_string(unixNanoseconds())+"-"+std::to_string(i));
            if(std::filesystem::create_directory(p)){dir=p;return;}
        }
        throw std::runtime_error("Cannot create temp directory");
    }
    ~Temp(){std::error_code e;std::filesystem::remove_all(dir,e);}
};
Bytes read(const std::filesystem::path& path){
    std::ifstream file(path,std::ios::binary);
    return {std::istreambuf_iterator<char>(file),std::istreambuf_iterator<char>()};
}
Frame frame(Byte source,Bytes payload,Byte sequence,std::uint32_t time){
    Frame f;f.kind=Kind::Telemetry;f.version=V3;f.source=source;
    f.payload=std::move(payload);f.seq=sequence;f.timestamp=time;return f;
}
}
int main(){
    try{
        Temp tmp;RecordingManager manager;
        const auto group=RecordingManager::group(3),channel=RecordingManager::channel(3,8);
        const auto other=RecordingManager::channel(3,10);
        constexpr auto primary=RecordingManager::Primary,aer=RecordingManager::Aer;
        RecordingSelection mixed,g,c,o,a;
        mixed.addAdcChannel(3,8);mixed.addAdcChannel(1,1);mixed.addAerAddress(2);
        g.addAdcChannel(3,2);g.addAdcChannel(3,8);
        c.addAdcChannel(3,8);o.addAdcChannel(3,10);a.aerAddresses.set();
        check(!manager.anyOpen()&&manager.activeAdcChannels(3)==0,"initial idle");
        manager.start(primary,tmp.dir/"mixed.xu5sig",mixed,true);
        manager.start(group,tmp.dir/"group.xu5sig",g);
        manager.start(channel,tmp.dir/"channel.xu5sig",c);
        manager.start(other,tmp.dir/"other.xu5sig",o);
        manager.start(aer,tmp.dir/"aer.xu5sig",a);
        check(manager.activeAdcChannels(3)==0x282&&manager.activeAdcChannels(1)==1,"combined recording dependencies");
        constexpr std::uint64_t host=123456789;
        auto f1=frame(7,{2,0,1,8,0,2},1,100);
        auto f2=frame(5,{1,0,3,7,0,4},2,101);
        auto f3=frame(HPU,{0x40,0,0,0,2},3,102);
        auto f4=frame(HPU,{0x40,0,0,1,0xff},4,103);
        auto f5=frame(7,{2,0,5,8,0,6},5,104);
        auto f6=frame(7,{10,0,7},6,105);
        manager.ingest(f1,1e-6,host);manager.ingest(f2,1e-6,host);
        manager.ingest(f3,1e-6,host);manager.ingest(f4,1e-6,host);
        auto echo=f1;echo.kind=Kind::CommandEcho;manager.ingest(echo,1e-6,host);
        check(manager.writerStatus(other).queued==0,"unrelated channel accepted");
        manager.seal(channel);
        manager.ingest(f5,1e-6,host);
        manager.stop(channel);
        check(manager.writerStatus(channel).written==1&&!manager.writerStatus(channel).active,"independent stop boundary");
        check(manager.activeAdcChannels(3)==0x282,"shared dependency lost");
        manager.stop(group);
        check(manager.activeAdcChannels(3)==0x280,"group release");
        manager.ingest(f6,1e-6,host);
        manager.stop(primary);manager.stop(other);manager.stop(aer);
        check(!manager.anyOpen()&&manager.activeAdcChannels(3)==0,"all dependencies released");
        const Bytes magic{'X','U','5','S','I','G','2',0};
        auto expected=magic;
        appendSignalRecord(expected,f1,host,1000000,8,2);
        check(read(tmp.dir/"channel.xu5sig")==expected,"single-channel binary compatibility");
        expected=magic;
        appendSignalRecord(expected,f1,host,1000000,2,1);appendSignalRecord(expected,f1,host,1000000,8,2);
        appendSignalRecord(expected,f5,host,1000000,2,5);appendSignalRecord(expected,f5,host,1000000,8,6);
        check(read(tmp.dir/"group.xu5sig")==expected,"group binary compatibility");
        expected=magic;
        appendSignalRecord(expected,f1,host,1000000,8,2);appendSignalRecord(expected,f2,host,1000000,1,3);
        appendSignalRecord(expected,f3,host,1000000,0,2);appendSignalRecord(expected,f5,host,1000000,8,6);
        check(read(tmp.dir/"mixed.xu5sig")==expected,"mixed recording compatibility");
        expected=magic;
        appendSignalRecord(expected,f3,host,1000000,0,2);appendSignalRecord(expected,f4,host,1000000,0,511);
        check(read(tmp.dir/"aer.xu5sig")==expected,"all-address AER compatibility");
        check(manager.status(primary).phase==UnifiedRecordingPhase::Completed&&manager.status(primary).adcSamplesAccepted==3,"primary status");
        check(manager.primary().previewInfo().enabled&&!manager.primary().previewInfo().failed,"primary preview");
        check(manager.writerStatus(other).written==1,"independent ADC route");
        manager.start(channel,tmp.dir/"restart.xu5sig",c);
        manager.ingest(f1,1e-6,host);manager.noteTimestampDiscontinuity("test reset");
        manager.seal(channel,"connection lost");manager.stop(channel);
        check(manager.status(channel).phase==UnifiedRecordingPhase::Failed&&!manager.writerStatus(channel).error.empty(),"shared integrity error");
        check(manager.writerStatus(channel).written==1,"slot restart retained old counters");
        bool rejected=false;try{manager.start(channel,tmp.dir/"channel.xu5sig",c);}catch(const std::exception&){rejected=true;}
        check(rejected&&!manager.anyOpen(),"overwrite rejected without publishing route");
        std::cout<<"Recording manager tests passed\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
