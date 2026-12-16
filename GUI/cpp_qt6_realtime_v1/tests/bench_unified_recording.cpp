// Synthetic mixed-source recording benchmark, including local disk I/O.
// Does not represent FPGA, Ethernet, GUI, or physical sampling performance.
#include "unified_recording.hpp"
#include <iostream>
#include <chrono>
#include <thread>
#include <algorithm>
using namespace xu5;
int main(int argc,char** argv){
    std::filesystem::path dir;
    try{
        const auto frames=argc>1?std::min<std::uint64_t>(std::stoull(argv[1]),10000000):100000;
        const auto target=argc>2?std::stod(argv[2]):10000.;
        if(!frames||!std::isfinite(target)||target<0||(target>0&&target<1))
            throw std::invalid_argument("Use positive frame count and rate >=1 or 0 for unpaced");
        dir=std::filesystem::temp_directory_path()/("xu5-bench-"+std::to_string(unixNanoseconds()));
        if(!std::filesystem::create_directory(dir)){dir.clear();throw std::runtime_error("Temporary directory collision");}
        RecordingSelection selection;selection.adcChannels.fill(0xfff);selection.aerAddresses.set();
        UnifiedRecorder recorder;recorder.start(dir/"bench.xu5sig",selection);
        Frame adc;adc.kind=Kind::Telemetry;adc.version=V3;adc.source=5;
        for(int ch=1;ch<=12;++ch)adc.payload.insert(adc.payload.end(),{Byte(ch),Byte(8),Byte(ch)});
        Frame aer;aer.kind=Kind::Telemetry;aer.version=V3;aer.source=HPU;aer.payload={0x40,0,0,0,2};
        const auto start=std::chrono::steady_clock::now();
        std::uint64_t sent=0,expected=0;
        for(;sent<frames&&recorder.active();++sent){
            if(sent%10==0){
                aer.timestamp=std::uint32_t(sent);aer.seq=Byte(sent);
                recorder.ingest(aer,1e-6,unixNanoseconds());++expected;
            }else{
                adc.source=Byte(5+sent%4);adc.timestamp=std::uint32_t(sent);adc.seq=Byte(sent);
                recorder.ingest(adc,1e-6,unixNanoseconds());expected+=12;
            }
            if(target>0&&(sent%64==63))
                std::this_thread::sleep_until(start+std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                    std::chrono::duration<double>(double(sent+1)/target)));
        }
        const auto submitted=std::chrono::steady_clock::now();recorder.stop();
        const auto end=std::chrono::steady_clock::now();
        const auto s=recorder.status();const auto seconds=std::chrono::duration<double>(end-start).count();
        std::cout<<"Synthetic frames: "<<sent<<" expected records: "<<expected
                 <<" written: "<<s.writer.written<<" dropped: "<<s.writer.dropped
                 <<" total seconds: "<<seconds<<" finalization seconds: "<<std::chrono::duration<double>(end-submitted).count()
                 <<" records/s: "<<s.writer.written/std::max(seconds,1e-9)
                 <<" MB/s: "<<s.writer.bytesWritten/1e6/std::max(seconds,1e-9)<<"\n";
        if(!s.writer.error.empty())std::cerr<<s.writer.error<<"\n";
        std::filesystem::remove_all(dir);
        return s.phase==UnifiedRecordingPhase::Completed&&sent==frames&&s.writer.written==expected?0:1;
    }catch(const std::exception& e){
        if(!dir.empty()){std::error_code ec;std::filesystem::remove_all(dir,ec);}
        std::cerr<<e.what()<<"\n";return 1;
    }
}
