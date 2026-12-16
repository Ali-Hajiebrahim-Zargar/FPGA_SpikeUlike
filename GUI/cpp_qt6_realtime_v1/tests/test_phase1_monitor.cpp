#include "capture.hpp"
#include <stdexcept>
#include <iostream>
using namespace xu5;
namespace {
void check(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
Frame reply(Byte a,std::uint32_t value,Byte axi=0){
    Frame f;f.kind=Kind::Telemetry;f.version=V3;f.source=HPU;f.payload={0x82,a,axi,0};put32(f.payload,value);return f;
}
}
int main(){
    using namespace std::chrono_literals;
    Phase1MonitorCache cache;
    auto t=Phase1MonitorCache::Clock::now();
    cache.ingest(reply(0xc0,0x40001),t);
    check(!cache.snapshot(100ms,t).supported,"no signature");
    cache.ingest(reply(0xd0,0xbab0bab0),t);
    check(!cache.snapshot(100ms,t).supported,"legacy fallback");
    cache.ingest(reply(0xd0,Phase1MonitorId),t);
    check(!cache.snapshot(100ms,t).debug,"legacy data invalidated");
    cache.ingest(reply(0xc0,0x40001),t);
    cache.ingest(reply(0xc4,0x80000001),t);
    cache.ingest(reply(0xc8,0x00c503e6),t);
    cache.ingest(reply(0xcc,2),t);
    auto m=cache.snapshot(100ms,t);
    check(m.supported&&m.debugHigh(0)==true&&m.debugHigh(18)==true&&m.debugHigh(8)==false&&!m.debugHigh(19),"debug bit map");
    check(m.dacReceived==t,"DAC receive time missing");
    check(m.dacActive(0,0)==true&&m.dacActive(3,7)==true&&m.dacActive(1,0)==false&&!m.dacActive(4,0),"DAC map");
    check(m.programmerFlag(6)==true&&m.programmerFlag(7)==true&&m.programmerFlag(8)==true&&m.programmerFlag(0)==false&&m.marker()==0xc5&&m.completedLatches==2u,"programmer decode");
    auto echo=reply(0xc0,0);echo.kind=Kind::CommandEcho;cache.ingest(echo,t);
    check(cache.snapshot(100ms,t).debugHigh(0)==true,"echo ignored");
    auto ack=reply(0xc0,0);ack.payload={0x81,0xc0,2,0};cache.ingest(ack,t);
    check(cache.snapshot(100ms,t).debugHigh(0)==true,"write ack ignored");
    auto shortReply=reply(0xc0,0);shortReply.payload.pop_back();cache.ingest(shortReply,t);
    check(cache.snapshot(100ms,t).debugHigh(0)==true,"short reply ignored");
    cache.ingest(reply(0xc8,0x00c503c6),t);
    check(!cache.snapshot(100ms,t).marker(),"invalid marker hidden");
    cache.ingest(reply(0xc0,0,2),t);
    check(!cache.snapshot(100ms,t).debug,"AXI error invalidates");
    cache.ingest(reply(0xd0,Phase1MonitorId),t+90ms);
    check(cache.snapshot(100ms,t+101ms).supported&&!cache.snapshot(100ms,t+101ms).dac,"independent freshness");
    check(!cache.snapshot(100ms,t+101ms).dacReceived,"Expired DAC timestamp retained");
    check(!cache.snapshot(100ms,t+191ms).supported,"stale capability");
    cache.ingest(reply(0xd0,Phase1MonitorId,2),t+192ms);
    check(!cache.snapshot(100ms,t+192ms).supported,"capability AXI error");
    cache.ingest(reply(0xd0,Phase1MonitorId),t+193ms);
    cache.clear();check(!cache.snapshot(100ms,t+193ms).supported,"disconnect reset");
    HpuCapture hpu;hpu.ingest(reply(0xd0,Phase1MonitorId),1e-6);
    hpu.ingest(reply(0xc4,1),1e-6);
    check(hpu.hardwareMonitor(1000ms).dacActive(0,0)==true,"capture integration");
    hpu.clearHardwareMonitor();check(!hpu.hardwareMonitor(1000ms).supported,"capture invalidation");
    check(hpuWrite(0x10,0x48,Phase1PaerRxConfig,0x0f)==Bytes{1,0x10,9,7,1,0x48,0x0f,0,0x14,0x0a,0x02,0x03},"PAER write");
    std::cout<<"PHASE1_MONITOR_TEST_PASS\n";
}
