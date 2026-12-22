#include "command_dispatcher.hpp"
#include "experiment_config.hpp"
#include <QtCore/QCoreApplication>
#include <QtCore/QThread>
#include <chrono>
#include <iostream>
#include <iomanip>
#include "ddr_samples.hpp"

using namespace xu5;
namespace xu5cli {
volatile std::sig_atomic_t interrupted=0;
namespace {
template<class Predicate> bool waitFor(Predicate predicate,int timeoutMs,bool cancel=true){
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::milliseconds(timeoutMs);
    do{
        QCoreApplication::processEvents();
        if(predicate())return true;
        if(cancel&&interrupted)return false;
        QThread::msleep(5);
    }while(std::chrono::steady_clock::now()<deadline);
    return predicate();
}
bool connected(SpikeUlike& system){
    const auto s=system.status();return s.udp&&s.phase==ConnectionPhase::Connected;
}
const char* phaseName(ConnectionPhase phase){
    switch(phase){
    case ConnectionPhase::Disconnected:return "Disconnected";
    case ConnectionPhase::Connecting:return "Connecting";
    case ConnectionPhase::SocketOpen:return "Socket open (unverified)";
    case ConnectionPhase::Handshaking:return "Handshaking";
    case ConnectionPhase::Connected:return "Connected";
    case ConnectionPhase::Unresponsive:return "Unresponsive";
    case ConnectionPhase::Error:return "Error";
    }
    return "Unknown";
}
void printConnection(const ConnectionStatus& status){
    const auto& h=status.health;
    std::cout<<status.text;
    if(status.udp&&status.phase==ConnectionPhase::Connected)std::cout<<" (matching FPGA UDP echo verified)";
    std::cout<<"\nConnection: "<<phaseName(status.phase)<<" | socket "<<(status.linkUp?"open":"closed")
             <<" | heartbeat probes "<<h.probes<<" | replies "<<h.replies<<" | missed "<<h.missed
             <<" | consecutive misses "<<h.consecutiveMisses<<" | loss events "<<h.lossEvents<<"\n";
    std::cout<<"Heartbeat RTT: ";
    if(h.rttMs>=0)std::cout<<h.rttMs<<" ms";else std::cout<<"unavailable";
    std::cout<<" | last reply age: ";
    if(h.lastReplyAgeMs>=0)std::cout<<h.lastReplyAgeMs<<" ms";else std::cout<<"unavailable";
    std::cout<<'\n';
}
void requireCount(const Arguments& args,std::size_t count,const char* syntax){
    if(args.size()!=count)throw std::invalid_argument(std::string("Usage: ")+syntax);
}
void printDdrStatus(int dac,int channel,const DdrReply& r){
    std::cout<<"DAC"<<dac<<" CH"<<channel<<" | DDR "<<r.ddr()<<" | loop "<<r.looping()
             <<" | armed "<<r.armed()<<" | running "<<r.running()<<" | finished "<<r.finished()
             <<" | stopped "<<r.stopped()<<" | fault "<<r.faulted()
             <<" | fault flags 0x"<<std::hex<<unsigned(r.faults)<<std::dec
             <<"\nSamples: total "<<r.total<<" | applied "<<r.applied<<" | remaining "<<r.remaining;
    if(r.timestampValid())std::cout<<" | last LDAC tick "<<r.timestamp<<" (10 ns)";
    std::cout<<'\n';
}
void printSignals(const ChannelMasks& masks){
    for(const auto& s:AdcSignals)if(masks[s.adc-1]&(1u<<(s.channel-1)))
        std::cout<<s.id<<" (ADC"<<s.adc<<" CH"<<s.channel<<")\n";
}
}
void usage(){
    std::cout<<"Usage: spikeulike_cli [--ip IPv4] [--port PORT] [--local-port PORT] <command>\n"
             <<"  shell                         Persistent session (macOS/Linux)\n"
             <<"  status | diagnostics\n"
             <<"  program CONFIG_DIRECTORY\n"
             <<"  hpu-read ADDRESS\n"
             <<"  adc signals [FILTER]          List registered signal IDs (offline)\n"
             <<"  adc hardware ADC              Read Phase 2 period, mask, FIFO and drops\n"
             <<"  adc quality SIGNAL...         Timing snapshot of retained raw samples\n"
             <<"  adc monitor SIGNAL... DURATION_MS\n"
             <<"  adc-monitor ADC PAIR_MASK DURATION_MS  (legacy)\n"
             <<"  experiment validate|preview|run CONFIG.json\n"
             <<"Shell commands additionally include:\n"
             <<"  connect [IPv4 [PORT]] | disconnect | exit\n"
             <<"  adc start SIGNAL... | adc stop SIGNAL... | adc stop-all | adc status\n"
             <<"  adc rate ADC HZ|default       Phase 2 target samples/s per enabled channel\n"
             <<"  dac upload DAC CHANNEL PERIOD_TICKS FILE [once|loop]\n"
             <<"  dac upload-volts DAC CHANNEL RATE_HZ|auto FULL_SCALE_V FILE [once|loop]\n"
             <<"  dac start DAC MASK | dac stop DAC MASK | dac status DAC CHANNEL\n"
             <<"DDR: use a fixed --local-port; firmware locks the client endpoint until reboot.\n"
             <<"SIGNAL: voltage_generator.vb_dc, ADC1:6, or ADC CHANNEL (e.g. 1 6).\n"
             <<"Pair mask: bits 0..5 select pairs 1..6 (e.g. 0x01).\n"
             <<"Use only when no other FPGA client is connected.\n";
}
void CommandDispatcher::open(){
    auto& system=session_.system();
    if(system.status().requested)throw std::runtime_error("Disconnect before opening another connection");
    session_.connect(settings_);
    if(!waitFor([&](){const auto s=system.status();return s.phase==ConnectionPhase::Connected||s.phase==ConnectionPhase::Error;},6000)||!connected(system)){
        const auto message=system.status().text;session_.disconnect();
        throw std::runtime_error("Connection failed: "+message);
    }
    acquisitionLossBaseline_=system.status().health.lossEvents;
    rateTime_=Clock::now();rateEpoch_=system.timestampDiscontinuities();
    for(int adc=1;adc<=4;++adc)rateStats_[adc-1]=system.adcStatistics(adc);
}
void CommandDispatcher::ensureConnected(){
    auto& system=session_.system();
    if(connected(system))return;
    if(interactive_)throw std::runtime_error(system.status().requested?
        "UDP connection not verified; use status or diagnostics and wait for recovery":
        "Connect to the FPGA first");
    open();
}
// Wait only for ADC commands queued by the requested operation. The
// per-ADC counts cannot be advanced by heartbeat or register traffic.
bool CommandDispatcher::verifyAdcTx(const AdcTxSnapshot& before,std::uint64_t loss,bool cancel){
    auto& system=session_.system();
    const auto target=system.adcTxStatistics();
    const auto relevant=[&](std::size_t i){return target[i].queued>before[i].queued;};
    bool any=false;for(std::size_t i=0;i<4;++i)any|=relevant(i);
    if(!any)return connected(system)&&system.status().health.lossEvents==loss;
    waitFor([&](){
        const auto now=system.adcTxStatistics();
        for(std::size_t i=0;i<4;++i)
            if(relevant(i)&&now[i].sent+now[i].failed<target[i].queued)return false;
        return true;
    },3000,cancel);
    const auto after=system.adcTxStatistics();
    const bool same=connected(system)&&system.status().health.lossEvents==loss;
    bool ok=same;
    for(std::size_t i=0;i<4;++i)if(relevant(i)){
        const auto& t=after[i];
        const bool sent=t.sent+t.failed>=target[i].queued&&t.failed==before[i].failed;
        if(!sent||!same){
            session_.acquisition().invalidateCommand(int(i+1));
            std::cerr<<"ADC"<<i+1<<" transmission "<<(!sent?"failed or not observed before timeout":"connection changed")
                     <<"; hardware state unknown. No automatic retry.\n";
            ok=false;
        }else{
            std::cout<<"ADC"<<i+1<<" UDP socket write completed | queue-to-write "<<t.lastDelayMs<<" ms\n";
        }
    }
    return ok;
}
void CommandDispatcher::printAdcStatus(){
    auto& system=session_.system();
    session_.acquisition().syncSession();
    const auto now=Clock::now();
    const auto epoch=system.timestampDiscontinuities();
    std::array<CaptureStats,4> snapshot{};
    for(int adc=1;adc<=4;++adc)snapshot[adc-1]=system.adcStatistics(adc);
    const bool stable=system.timestampDiscontinuities()==epoch;
    const double seconds=std::chrono::duration<double>(now-rateTime_).count();
    const bool window=stable&&system.status().requested&&rateTime_!=Clock::time_point{}&&seconds>=0.05&&epoch==rateEpoch_;
    const auto tx=system.adcTxStatistics();
    std::cout<<"Timestamp discontinuities: "<<system.timestampDiscontinuities()
             <<" | connection "<<phaseName(system.status().phase)<<"\n";
    for(int adc=1;adc<=4;++adc){
        const auto& s=session_.acquisition().state(adc);
        const auto& st=snapshot[adc-1];
        const auto& old=rateStats_[adc-1];
        bool valid=window&&st.version==old.version&&st.frames>=old.frames;
        for(std::size_t ch=0;ch<st.counts.size();++ch)valid=valid&&st.counts[ch]>=old.counts[ch];
        std::cout<<"ADC"<<adc<<" requested=0x"<<std::hex<<s.requestedChannels
                 <<" pairs="<<(s.commandKnown?"0x":"unknown");
        if(s.commandKnown)std::cout<<unsigned(s.commandedPairs);
        std::cout<<std::dec<<" frames="<<st.frames;
        if(s.targetChannelRateHz>0)std::cout<<" | target "<<s.targetChannelRateHz<<" samples/s/channel";
        if(s.commandKnown&&s.commandedPeriodTicks){
            std::cout<<" | queued period "<<s.commandedPeriodTicks<<" ticks";
            if(s.commandedPairs)std::cout<<" ("<<adcChannelRate(s.commandedPairs,s.commandedPeriodTicks)<<" samples/s/channel nominal)";
        }
        if(valid)std::cout<<" | "<<std::fixed<<std::setprecision(1)<<(st.frames-old.frames)/seconds
                          <<" frames/s ("<<seconds<<" s window)"<<std::defaultfloat<<std::setprecision(6);
        else std::cout<<" | rate unavailable (new/reset capture or short window)";
        std::cout<<"\n";
        const auto& t=tx[adc-1];
        std::cout<<"  ADC commands queued="<<t.queued<<" sent="<<t.sent<<" failed="<<t.failed<<" pending="<<t.pending()<<"\n";
        for(const auto& signal:AdcSignals)if(signal.adc==adc){
            const auto ch=signal.channel-1;
            if(!st.counts[ch]&&!(s.requestedChannels&(1u<<ch)))continue;
            std::cout<<"  "<<signal.id<<" CH"<<signal.channel<<" samples="<<st.counts[ch];
            if(valid)std::cout<<" | "<<std::fixed<<std::setprecision(1)<<(st.counts[ch]-old.counts[ch])/seconds
                             <<" samples/s"<<std::defaultfloat<<std::setprecision(6);
            std::cout<<'\n';
        }
        rateStats_[adc-1]=st;
    }
    // A reset during snapshot invalidates the next rate window too.
    rateTime_=now;rateEpoch_=epoch;
    if(!stable||system.timestampDiscontinuities()!=epoch)rateTime_={};
    printSignals(session_.acquisition().requestedChannels());
}
void CommandDispatcher::changeAdc(const ChannelMasks& masks,bool enable){
    session_.requireManualOperation();
    auto& acquisition=session_.acquisition();
    auto& system=session_.system();
    if(acquisition.syncSession())throw std::runtime_error("Connection changed; retry the acquisition request");
    const auto baseline=system.status().health.lossEvents;
    // Keep an explicit loss warning even if the manager has already reset its
    // state in its timer. Never restore unknown requests after loss.
    if(manualAcquisition_&&baseline!=acquisitionLossBaseline_)
        std::cerr<<"Warning: earlier ADC state is unknown after connection loss.\n";
    if(!manualAcquisition_)acquisitionLossBaseline_=baseline;
    if(enable)manualAcquisition_=true;
    const auto before=system.adcTxStatistics();
    try{
        for(int adc=1;adc<=4;++adc)if(masks[adc-1]){
            if(!connected(system)||system.status().health.lossEvents!=baseline)
                throw std::runtime_error("Connection changed; remaining ADC requests not sent");
            if(enable)attemptedAdcs_[adc-1]=true;
            const auto current=acquisition.state(adc).requestedChannels;
            const auto next=std::uint16_t(enable?(current|masks[adc-1]):(current&~masks[adc-1]));
            acquisition.setRequestedChannels(adc,next);
        }
    }catch(...){verifyAdcTx(before,baseline,false);throw;}
    if(!verifyAdcTx(before,baseline))throw std::runtime_error("ADC transmission incomplete; use adc status or adc stop-all");
}
int CommandDispatcher::monitorAdc(const ChannelMasks& masks,unsigned duration,bool legacy){
    session_.requireManualOperation();
    auto& system=session_.system();auto& acquisition=session_.acquisition();
    if(acquisition.syncSession())throw std::runtime_error("Connection changed; retry monitor");
    const auto loss=system.status().health.lossEvents;
    const auto epoch=system.timestampDiscontinuities();
    const auto before=acquisition.requestedChannels();
    std::array<CaptureStats,4> initial{};
    for(int adc=1;adc<=4;++adc)if(masks[adc-1])initial[adc-1]=system.adcStatistics(adc);
    auto restore=[&](){
        if(!connected(system)||system.status().health.lossEvents!=loss){
            std::cerr<<"ADC state unknown after connection loss; no masks replayed.\n";return false;
        }
        bool ok=true;
        const auto txBefore=system.adcTxStatistics();
        for(int adc=1;adc<=4;++adc)if(masks[adc-1]){
            if(!connected(system)||system.status().health.lossEvents!=loss){ok=false;break;}
            try{acquisition.setRequestedChannels(adc,before[adc-1]);}
            catch(const std::exception& e){std::cerr<<e.what()<<'\n';ok=false;}
        }
        return verifyAdcTx(txBefore,loss,false)&&ok;
    };
    try{
        changeAdc(masks,true);
        waitFor([&](){return !connected(system)||system.status().health.lossEvents!=loss;},int(duration));
    }catch(...){restore();throw;}
    bool samples=false;
    std::uint64_t frames=0;
    if(connected(system)&&system.status().health.lossEvents==loss&&system.timestampDiscontinuities()==epoch){
        for(int adc=1;adc<=4;++adc)if(masks[adc-1]){
            const auto stats=system.adcStatistics(adc);
            if(stats.frames>=initial[adc-1].frames)frames+=stats.frames-initial[adc-1].frames;
            for(const auto& s:AdcSignals)if(s.adc==adc&&(masks[adc-1]&(1u<<(s.channel-1)))){
                const auto ch=s.channel-1;
                const auto count=stats.counts[ch]>=initial[adc-1].counts[ch]?
                    stats.counts[ch]-initial[adc-1].counts[ch]:0;
                samples|=count!=0;
                if(legacy){if(count)std::cout<<"CH"<<s.channel<<": "<<count<<" samples\n";}
                else std::cout<<s.id<<" (ADC"<<adc<<" CH"<<s.channel<<"): "<<count<<" samples\n";
            }
        }
    }
    if(system.timestampDiscontinuities()!=epoch){
        std::cerr<<"Capture reset during monitor; counts may be incomplete.\n";samples=false;frames=0;
    }
    const bool restored=restore();
    if(legacy)std::cout<<"Frames: "<<frames<<" (restore "<<(restored?"socket writes completed, not hardware-confirmed":"incomplete")<<")\n";
    else if(restored)std::cout<<"Previous ADC requests restored (not hardware-confirmed).\n";
    return interrupted?130:restored&&(legacy?frames!=0:samples)?0:1;
}
int CommandDispatcher::runExperiment(const std::string& action,const std::string& filename){
    if(action!="validate"&&action!="preview"&&action!="run")
        throw std::invalid_argument("Expected experiment validate, preview or run");
    auto recipe=ExperimentFile::load(std::filesystem::u8path(filename));
    std::cout<<"Valid experiment: "<<recipe.name.toStdString()<<" | "<<recipe.plan.bits.size()<<" programming bits\n";
    if(action=="preview"){
        const auto& d=recipe.plan.dac;const auto period=dacPeriod(d.clockHz,d.frequencyHz,d.samples);
        std::cout<<"DAC "<<d.dac<<" channel "<<d.channel<<" | "<<experimentjson::waveName(d.waveform).toStdString()
                 <<" | actual "<<d.clockHz/(double(period)*d.samples)<<" Hz | "<<d.amplitudeV<<" V amplitude | "<<d.offsetV<<" V offset\n";
        std::cout<<QJsonDocument(experimentjson::acquisition(recipe.plan.selection,recipe.scale)).toJson().toStdString();
        std::cout<<"Output directory: "<<recipe.outputDirectory.u8string()<<'\n';
    }
    if(action!="run")return 0;
    ensureConnected();session_.validateExperimentStart();
    std::filesystem::create_directories(recipe.outputDirectory);
    recipe.plan.path=recipe.newOutput();
    std::cout<<"Output: "<<recipe.plan.path.u8string()<<'\n';
    const auto cleanup=[&](){
        const auto& warning=session_.acquisition().warning();
        if(!warning.empty())std::cerr<<warning<<'\n';
        waitFor([](){return false;},100,false);
    };
    try{
        session_.startExperiment(std::move(recipe.plan),recipe.scale);
        const auto& controller=session_.experiment();
        auto last=ExperimentPhase::Idle;bool cancelled=false;
        while(!controller.done()){
            QCoreApplication::processEvents();
            if(interrupted&&!cancelled){session_.abortExperiment();cancelled=true;std::cerr<<"Abort requested; waiting for safe shutdown.\n";}
            if(controller.phase()!=last){last=controller.phase();std::cout<<controller.label()<<std::endl;}
            QThread::msleep(5);
        }
    }catch(...){session_.shutdownExperiment();cleanup();throw;}
    cleanup();
    const auto& controller=session_.experiment();
    if(controller.phase()!=ExperimentPhase::Completed)std::cerr<<controller.error()<<'\n';
    return interrupted?130:controller.phase()==ExperimentPhase::Completed?0:1;
}
int CommandDispatcher::execute(const Arguments& args){
    if(args.empty())return 0;
    const auto& command=args[0];
    auto& system=session_.system();
    if(command=="help"||command=="--help"){usage();return 0;}
    if(command=="connect"){
        if(!interactive_||args.size()>3)throw std::invalid_argument("Shell usage: connect [IPv4 [PORT]]");
        if(system.status().requested)throw std::runtime_error("Disconnect before opening another connection");
        if(args.size()>1)settings_.ip=args[1];
        if(args.size()>2){const auto port=number(args[2],65535);if(!port)throw std::invalid_argument("Port must be nonzero");settings_.port=std::uint16_t(port);}
        open();printConnection(system.status());return 0;
    }
    if(command=="disconnect"){
        requireCount(args,1,"disconnect");
        if(!interactive_)throw std::invalid_argument("disconnect is a shell command");
        const bool ok=close();std::cout<<"Disconnected.\n";return ok?0:1;
    }
    if(command=="experiment"){
        requireCount(args,3,"experiment validate|preview|run CONFIG.json");
        return runExperiment(args[1],args[2]);
    }
    if(command=="dac"){
        if(!interactive_)throw std::invalid_argument("DDR DAC commands require a persistent shell");
        if(args.size()<2)throw std::invalid_argument("Use dac upload|upload-volts|start|status|stop");
        const auto& action=args[1];
        if(action=="upload"){
            if(args.size()!=6&&args.size()!=7)throw std::invalid_argument("Usage: dac upload DAC CHANNEL PERIOD_TICKS FILE [once|loop]");
            if(args.size()==7&&args[6]!="once"&&args[6]!="loop")throw std::invalid_argument("Expected once or loop");
        }else if(action=="upload-volts"){
            if(args.size()!=7&&args.size()!=8)throw std::invalid_argument("Usage: dac upload-volts DAC CHANNEL RATE_HZ|auto FULL_SCALE_V FILE [once|loop]");
            if(args.size()==8&&args[7]!="once"&&args[7]!="loop")throw std::invalid_argument("Expected once or loop");
        }else if(action=="start"||action=="status"||action=="stop")requireCount(args,4,"dac start|stop DAC MASK or dac status DAC CHANNEL");
        else throw std::invalid_argument("Use dac upload|upload-volts|start|status|stop");
        const int dac=int(number(args[2],4));if(!dac)throw std::invalid_argument("DAC number must be 1..4");
        ensureConnected();session_.requireManualOperation();
        if(!settings_.localPort)throw std::runtime_error("Reconnect using spikeulike_cli --local-port PORT shell before DDR commands; firmware locks the endpoint until reboot");
        waitFor([&]{return system.supportsDdrPlayback()||!connected(system);},2100);
        if(!system.supportsDdrPlayback())throw std::runtime_error("DDR playback requires V4 telemetry on a verified UDP connection");
        auto& control=session_.dac();
        if(action=="upload"){
            const int channel=int(number(args[3],7));const auto period=number(args[4],std::numeric_limits<std::uint32_t>::max());
            if(period<DdrDacMinPeriod)throw std::invalid_argument("DDR DAC period must be at least 160 ticks");
            const auto samples=readDdrSamples(std::filesystem::u8path(args[5]),[]{return interrupted!=0;});
            const auto r=control.uploadDdr(dac,channel,period,samples,args.size()==7&&args[6]=="loop",[]{return interrupted!=0;});
            std::cout<<"DAC"<<dac<<" CH"<<channel<<": "<<r.total<<" samples uploaded, CRC and descriptor accepted; armed, not started. "
                     <<"Sample rate "<<double(DdrDacClockHz)/period<<" S/s.\n";
        }else if(action=="upload-volts"){
            const int channel=int(number(args[3],7));
            const auto positive=[](const std::string& value){
                std::size_t end=0;const auto n=std::stod(value,&end);
                if(end!=value.size()||!std::isfinite(n)||n<=0)throw std::invalid_argument("Expected positive value: "+value);
                return n;
            };
            std::optional<std::uint32_t> period;
            if(args[4]!="auto")period=ddrPeriodForRate(positive(args[4]));
            const auto scale=positive(args[5]);
            const auto cancel=[]{return interrupted!=0;};
            const auto prepared=readTimestampedDdrSamples(std::filesystem::u8path(args[6]),scale,period,cancel);
            const auto r=control.uploadDdr(dac,channel,prepared.period,prepared.samples,args.size()==8&&args[7]=="loop",cancel);
            std::cout<<"DAC"<<dac<<" CH"<<channel<<": "<<r.total<<" samples uploaded, CRC and descriptor accepted; armed, not started. "
                     <<"Sample rate "<<double(DdrDacClockHz)/prepared.period<<" S/s.\n";
        }else if(action=="status"){
            const int channel=int(number(args[3],7));printDdrStatus(dac,channel,control.queryDdr(dac,channel));
        }else{
            const auto mask=Byte(number(args[3],255));if(!mask)throw std::invalid_argument("DAC channel mask must be nonzero");
            if(action=="start"){control.startDdr(dac,mask);std::cout<<"Grouped DDR START accepted; query channel status for playback progress.\n";}
            else{control.stopDdr(dac,mask);std::cout<<"Coordinated DDR STOP accepted; selected reservations released.\n";}
        }
        return 0;
    }
    if(command=="adc"){
        if(args.size()<2)throw std::invalid_argument("Use adc signals|start|stop|monitor|status|quality|rate|hardware|stop-all");
        const auto& action=args[1];
        if(action=="signals"){
            if(args.size()>3)throw std::invalid_argument("Usage: adc signals [FILTER]");
            for(const auto& s:AdcSignals)if(args.size()==2||s.id.find(args[2])!=std::string_view::npos||
                    s.name.find(args[2])!=std::string_view::npos||s.circuit.find(args[2])!=std::string_view::npos)
                std::cout<<s.id<<"  ADC"<<s.adc<<" CH"<<s.channel<<"  "<<s.name<<'\n';
            return 0;
        }
        if(action=="rate"){
            requireCount(args,4,"adc rate ADC HZ|default");
            const int adc=int(number(args[2],4));if(adc<1)throw std::invalid_argument("ADC number must be 1..4");
            if(!interactive_)throw std::invalid_argument("Use shell for persistent ADC rate settings");
            const bool reset=args[3]=="default";
            double hz=0.;
            if(!reset){
                std::size_t end=0;hz=std::stod(args[3],&end);
                if(end!=args[3].size()||!std::isfinite(hz)||hz<=0)throw std::invalid_argument("Invalid ADC channel rate");
            }
            ensureConnected();session_.requireManualOperation();
            auto& acquisition=session_.acquisition();
            // The heartbeat echo establishes reachability before the V4 HPU reply.
            waitFor([&](){return system.supportsAdcConfiguration()||!connected(system);},2100);
            const auto before=system.adcTxStatistics();
            const auto loss=system.status().health.lossEvents;
            if(reset)acquisition.resetChannelRate(adc);
            else acquisition.setChannelRate(adc,hz);
            if(!verifyAdcTx(before,loss))throw std::runtime_error("ADC rate command transmission incomplete");
            const auto& s=acquisition.state(adc);
            if(reset)std::cout<<"ADC"<<adc<<" default conversion period requested: "<<AdcDefaultPeriod<<" ticks\n";
            else std::cout<<"ADC"<<adc<<" target: "<<s.targetChannelRateHz<<" samples/s per enabled channel\n";
            if(!reset&&!system.requiredAdcPairs(adc,s.requestedChannels))std::cout<<"Target saved for the next acquisition; no conversion started.\n";
            else{
                std::cout<<"Queued period: "<<s.commandedPeriodTicks<<" ticks";
                if(s.commandedPairs)std::cout<<" | nominal "<<adcChannelRate(s.commandedPairs,s.commandedPeriodTicks)<<" samples/s/channel";
                std::cout<<" | use adc hardware "<<adc<<" for FPGA readback\n";
            }
            return 0;
        }
        if(action=="hardware"){
            requireCount(args,3,"adc hardware ADC");
            const int adc=int(number(args[2],4));if(adc<1)throw std::invalid_argument("ADC number must be 1..4");
            ensureConnected();
            // The first heartbeat echo can arrive before its HPU V4 reply.
            waitFor([&](){return system.supportsAdcConfiguration()||!connected(system);},2100);
            const auto loss=system.status().health.lossEvents;
            const auto started=Clock::now();
            system.readAdcStatus(adc);
            AdcHardwareStatus observed;
            const bool complete=waitFor([&](){
                if(!connected(system)||system.status().health.lossEvents!=loss)return true;
                observed=system.adcHardwareStatus(adc,3000);
                for(auto& f:observed.fields)if(f&&f->received<started)f.reset();
                return observed.complete();
            },3000);
            if(!connected(system)||system.status().health.lossEvents!=loss)
                throw std::runtime_error("Connection changed during ADC status read");
            std::cout<<"ADC"<<adc<<" FPGA readback (separate register replies)\n";
            if(auto mask=observed.activePairs()){
                std::cout<<"  Active pairs: 0x"<<std::hex<<unsigned(*mask)<<std::dec
                         <<" | busy: "<<(*observed.busy()?"yes":"no")
                         <<" | configuration error (sticky): "<<(*observed.configurationError()?"yes":"no")
                         <<" | FIFO: "<<*observed.fifoLevel()<<"/1024\n";
            }else std::cout<<"  Active mask/FIFO: unavailable\n";
            if(auto period=observed.period()){
                std::cout<<"  Conversion period: "<<*period<<" ticks";
                if(auto mask=observed.activePairs();mask&&*mask)
                    std::cout<<" | nominal "<<adcChannelRate(*mask,*period)<<" samples/s/channel";
                std::cout<<'\n';
            }else std::cout<<"  Conversion period: unavailable\n";
            if(auto drops=observed.droppedConversions())
                std::cout<<"  Dropped conversions since FPGA reset: "<<*drops<<'\n';
            else std::cout<<"  Dropped conversions: unavailable\n";
            if(!complete||!observed.complete()){
                std::cerr<<"ADC readback incomplete; no automatic retry.\n";return 1;
            }
            return 0;
        }
        if(action=="quality"){
            if(args.size()<3)throw std::invalid_argument("Usage: adc quality SIGNAL...");
            const auto masks=adcSelection(Arguments(args.begin()+2,args.end()));
            std::cout<<"Retained timing snapshot (up to "<<AdcTimingSnapshotLimit<<" raw samples/channel; FPGA telemetry time; V4 ADC conversion start, V3 payload completion)\n";
            for(const auto& signal:AdcSignals)if(masks[signal.adc-1]&(1u<<(signal.channel-1))){
                const auto q=system.adcTiming(signal.adc,signal.channel);
                std::cout<<signal.id<<" samples="<<q.samples<<" span="<<q.spanSeconds<<" s";
                if(q.spanSeconds>0)std::cout<<" | received rate="<<q.receivedRateHz<<" samples/s";
                else std::cout<<" | received rate=unavailable";
                std::cout<<" | repeated timestamps="<<q.repeatedTimes<<" | backward arrivals="<<q.backwardSteps;
                if(q.positiveIntervals)std::cout<<" | median="<<q.medianSeconds*1e6<<" us | p99="<<q.p99Seconds*1e6
                                                <<" us | max="<<q.maxSeconds*1e6<<" us";
                else std::cout<<" | positive intervals=unavailable";
                std::cout<<'\n';
            }
            return 0;
        }
        if(action=="monitor"){
            if(args.size()<4)throw std::invalid_argument("Usage: adc monitor SIGNAL... DURATION_MS");
            const auto masks=adcSelection(Arguments(args.begin()+2,args.end()-1));
            const auto duration=number(args.back(),600000);
            if(!duration)throw std::invalid_argument("Duration must be nonzero");
            ensureConnected();return monitorAdc(masks,duration);
        }
        if(action=="status"){
            requireCount(args,2,"adc status");
            if(!interactive_)ensureConnected();
            printAdcStatus();return 0;
        }
        if(action=="start"||action=="stop"){
            const auto masks=adcSelection(Arguments(args.begin()+2,args.end()));
            if(!interactive_)throw std::invalid_argument("Use shell for persistent ADC requests; use adc monitor for timed acquisition");
            ensureConnected();changeAdc(masks,action=="start");
            std::cout<<(action=="start"?"Requested:":"Released:")<<'\n';printSignals(masks);
            std::cout<<"Required socket writes completed (or no pair change); hardware execution not confirmed.\n";return 0;
        }
        if(action=="stop-all"){
            requireCount(args,2,"adc stop-all");ensureConnected();session_.requireManualOperation();
            const auto loss=system.status().health.lossEvents;
            const auto before=system.adcTxStatistics();
            manualAcquisition_=true;attemptedAdcs_.fill(true);
            const auto failures=session_.acquisition().stopAll();
            for(const auto& failure:failures)std::cerr<<failure<<'\n';
            const bool transmitted=verifyAdcTx(before,loss,false);
            if(failures.empty()&&transmitted){
                manualAcquisition_=false;attemptedAdcs_={};
                std::cout<<"All four ADC STOP socket writes completed (not hardware-confirmed).\n";return 0;
            }
            std::cerr<<"ADC STOP incomplete; inspect diagnostics and retry explicitly if connected.\n";return 1;
        }
        throw std::invalid_argument("Unknown ADC command: "+action);
    }
    if(command=="adc-monitor"){
        requireCount(args,4,"adc-monitor ADC PAIR_MASK DURATION_MS");
        const int adc=int(number(args[1],4));const Byte mask=Byte(number(args[2],63));
        const auto duration=number(args[3],600000);
        if(adc<1||!mask||!duration)throw std::invalid_argument("Expected ADC 1..4, nonzero mask and duration");
        ChannelMasks masks{};masks[adc-1]=AdcAcquisitionManager::channelsForPairs(mask);
        ensureConnected();return monitorAdc(masks,duration,true);
    }
    if(command=="status"){
        requireCount(args,1,"status");
        if(!interactive_)ensureConnected();
        printConnection(system.status());return 0;
    }
    if(command=="diagnostics"){
        requireCount(args,1,"diagnostics");
        if(!interactive_)ensureConnected();
        printConnection(system.status());
        const auto d=system.diagnostics();
        std::cout<<"TX "<<d.network.tx<<" | RX "<<d.network.rx<<" | command TX "<<d.network.commandTx
                 <<" | parse errors "<<d.network.parseErrors<<" | socket errors "<<d.network.socketErrors<<'\n';
        const auto& seq=d.telemetrySequence;
        std::cout<<"Global V3/V4 telemetry: frames="<<seq.frames<<" | sequence skips="<<seq.skips
                 <<" | repeated sequences="<<seq.repeated<<" | ambiguous jumps="<<seq.ambiguous
                 <<" | baselines="<<seq.baselines<<'\n';
        std::cout<<"Filtered "<<d.network.filtered<<" | dropped logs "<<d.network.logDropped
                 <<" | timestamp discontinuities "<<(d.timestamp.heartbeatResets+d.timestamp.clockResets)
                 <<" | heartbeat resets "<<d.timestamp.heartbeatResets<<" | clock resets "<<d.timestamp.clockResets<<"\n";
        if(!d.timestamp.lastReason.empty())std::cout<<"Last timestamp discontinuity: "<<d.timestamp.lastReason<<'\n';
        const auto tx=system.adcTxStatistics();
        for(std::size_t i=0;i<tx.size();++i){
            const auto& t=tx[i];
            std::cout<<"ADC"<<i+1<<" TX queued="<<t.queued<<" sent="<<t.sent<<" failed="<<t.failed<<" pending="<<t.pending();
            if(t.lastDelayMs>=0)std::cout<<" | last queue-to-write "<<t.lastDelayMs<<" ms";
            std::cout<<'\n';
        }
        std::cout<<"V3/V4 hardware sequence observations span all telemetry sources; 8-bit skips, repeats and ambiguous jumps are not proof of packet loss. ADC capture counts may reset.\n";
        return 0;
    }
    if(command=="program"){
        requireCount(args,2,"program CONFIG_DIRECTORY");ensureConnected();session_.requireManualOperation();
        const auto sent=system.diagnostics().network.commandTx;
        system.programConfiguration(std::filesystem::u8path(args[1]));
        if(!waitFor([&](){return system.diagnostics().network.commandTx>sent;},3000))
            throw std::runtime_error("Programming send timed out or interrupted");
        std::cout<<"Programming packet sent; hardware execution not confirmed.\n";return 0;
    }
    if(command=="hpu-read"){
        requireCount(args,2,"hpu-read ADDRESS");const auto addr=Byte(number(args[1],255));
        ensureConnected();session_.requireManualOperation();
        const auto baseline=system.hpuRegisterReply(addr).reads;HpuRegisterReply reply;
        system.readHpuRegister(addr);
        if(!waitFor([&](){reply=system.hpuRegisterReply(addr);return reply.reads>baseline;},3000))
            throw std::runtime_error("Fresh HPU response timed out or interrupted");
        std::cout<<"value=0x"<<std::hex<<reply.value<<" AXI=0x"<<reply.readAxi<<std::dec<<'\n';
        return reply.readAxi==0?0:1;
    }
    throw std::invalid_argument("Unknown command: "+command+" (use help)");
}
bool CommandDispatcher::close(){
    auto& system=session_.system();auto& acquisition=session_.acquisition();
    if(!system.status().requested)return true;
    bool ok=true;
    if(session_.experimentRunning()){session_.shutdownExperiment();ok=false;}
    acquisition.syncSession();
    if(manualAcquisition_&&(!connected(system)||system.status().health.lossEvents!=acquisitionLossBaseline_)){
        std::cerr<<"Earlier ADC hardware state is unknown after connection loss; no old masks replayed.\n";ok=false;
    }
    if(connected(system)){
        const auto loss=system.status().health.lossEvents;
        const auto before=system.adcTxStatistics();
        for(int adc=1;adc<=4;++adc){
            if(!connected(system)||system.status().health.lossEvents!=loss){ok=false;break;}
            const auto s=acquisition.state(adc);
            if(!s.commandKnown&&(s.requestedChannels||attemptedAdcs_[adc-1])){
                std::cerr<<"ADC"<<adc<<" hardware state unknown; no mask replayed.\n";ok=false;continue;
            }
            if(s.commandKnown&&s.requestedChannels){
                try{acquisition.setRequestedChannels(adc,0);}
                catch(const std::exception& e){std::cerr<<e.what()<<'\n';ok=false;}
            }
        }
        if(!verifyAdcTx(before,loss,false))ok=false;
    }
    if(system.ddrReservedMask())std::cerr<<"DDR waveforms may remain armed/running or reserved. Reconnect with the same local port and use explicit DDR STOP.\n";
    session_.disconnect();manualAcquisition_=false;attemptedAdcs_={};rateTime_={};
    return ok;
}
} // namespace xu5cli
