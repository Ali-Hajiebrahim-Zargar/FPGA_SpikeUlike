#include "dac_controller.hpp"
#include "experiment_controller.hpp"
#include <QtCore/QCoreApplication>
#include <QtCore/QTemporaryDir>
#include <QtCore/QThread>
#include <QtNetwork/QUdpSocket>
#include <iostream>

using namespace xu5;
namespace {
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
struct Mock {
    QUdpSocket socket;
    QHostAddress client;
    quint16 port=0;
    std::uint32_t active=0,time=0;
    bool echoDac=true,replyActivity=true;
    std::vector<Bytes> commands;
    Mock(){check(socket.bind(QHostAddress(QHostAddress::LocalHost),quint16(0)),"mock bind");}
    void send(const Bytes& bytes){
        check(socket.writeDatagram(reinterpret_cast<const char*>(bytes.data()),qint64(bytes.size()),client,port)==qint64(bytes.size()),"mock write");
    }
    void reply(Byte address,std::uint32_t value){
        Bytes bytes{V3,Byte(++time),0,0,Byte(time>>8),Byte(time),HPU,7,0x82,address,0,0};
        put32(bytes,value);send(bytes);
    }
    void pump(){
        while(socket.hasPendingDatagrams()){
            QByteArray data(int(socket.pendingDatagramSize()),Qt::Uninitialized);
            check(socket.readDatagram(data.data(),data.size(),&client,&port)==data.size(),"mock read");
            Bytes packet(data.constData(),data.constData()+data.size());
            check(packet.size()>=6,"unexpected short command");
            if(packet[2]==HPU){
                const auto address=packet[5];
                if(address==0x5c)send(packet);
                else if(address==Phase1IdAddress)reply(address,Phase1MonitorId);
                else if(address==Phase1DacAddress&&replyActivity)reply(address,active);
                continue;
            }
            check(packet[2]>=1&&packet[2]<=4,"unexpected command source");
            commands.push_back(packet);
            const auto group=std::uint32_t(packet[5])<<(8*(packet[2]-1));
            if(packet[4]==0x10)active|=group;
            else if(packet[4]==0x11)active&=~group;
            if(echoDac)send(packet);
        }
    }
    template<class Predicate> bool wait(Predicate predicate){
        const auto end=DacController::Clock::now()+std::chrono::seconds(5);
        do{
            QCoreApplication::processEvents();pump();
            if(predicate())return true;
            QThread::msleep(1);
        }while(DacController::Clock::now()<end);
        return predicate();
    }
};
}
int main(int argc,char** argv){
    QCoreApplication app(argc,argv);
    try{
        Mock mock;SpikeUlike system;DacController dac(system);
        DacConfig config;config.channel=2;
        bool rejected=false;
        try{(void)dac.load(config);}catch(const std::exception&){rejected=true;}
        check(rejected,"unverified DAC operation accepted");
        ConnectionSettings settings{"127.0.0.1",mock.socket.localPort(),0,Transport::UDP};
        settings.heartbeatIntervalMs=10000;
        system.connect(settings);
        check(mock.wait([&](){dac.syncSession();return dac.ready();}),"verified UDP session");
        dac.probe();dac.pollActivity(DacController::Ms(50));
        check(mock.wait([&](){return dac.activity().dac==0u;}),"initial inactive readback");

        // Experiment-style individual commands use exact echoes and fresh readback.
        mock.echoDac=false;
        auto load=dac.load(config);
        check(mock.wait([&](){return mock.commands.size()==1;}),"load packet");
        check(mock.commands.back()==load.packet&&load.packet[4]==2&&load.packet[5]==6,"arm-only load");
        auto wrong=load.packet;wrong.back()^=1;
        const auto rx=system.diagnostics().network.rx;
        mock.send(wrong);
        check(mock.wait([&](){return system.diagnostics().network.rx>rx;}),"wrong echo reception");
        check(dac.observeEcho(load)==DacController::Echo::Pending,"wrong echo accepted");
        mock.send(load.packet);
        check(mock.wait([&](){return dac.observeEcho(load)==DacController::Echo::Received;}),"matching load echo");
        check(dac.state().acknowledged==0,"experiment load became a manual acknowledgement");
        mock.echoDac=true;
        auto start=dac.start(1,4);
        check(mock.wait([&](){return dac.observeEcho(start)==DacController::Echo::Received;}),"start echo");
        check(!dac.freshActivity(*start.echoed),"stale activity accepted after START");
        dac.pollActivity(DacController::Ms(50));
        check(mock.wait([&](){return dac.freshActivity(*start.echoed)==4u;}),"fresh active readback");
        auto stop=dac.stop(1,4);
        check(mock.wait([&](){return dac.observeEcho(stop)==DacController::Echo::Received;}),"stop echo");
        check(!dac.freshActivity(*stop.echoed),"stale activity accepted after STOP");
        dac.pollActivity(DacController::Ms(50));
        check(mock.wait([&](){return dac.freshActivity(*stop.echoed)==0u;}),"fresh inactive readback");

        // Manual batch: all loads precede grouped starts, one group per DAC.
        constexpr std::uint32_t selected=0x80000001u;
        mock.commands.clear();
        dac.loadSelected(selected,config,true);
        check(mock.wait([&](){dac.tick(false);return !dac.busy();}),"manual batch completion");
        check(mock.commands.size()==4,"unexpected load/start count");
        check(mock.commands[0][2]==1&&mock.commands[0][4]==0&&mock.commands[0][5]==6,"first load");
        check(mock.commands[1][2]==4&&mock.commands[1][4]==7&&mock.commands[1][5]==6,"second load");
        check(mock.commands[2]==buildCommand(1,mock.commands[2][1],{0x10,1}),"first grouped START");
        check(mock.commands[3]==buildCommand(4,mock.commands[3][1],{0x10,0x80}),"second grouped START");
        check(dac.state().acknowledged==selected&&dac.state().startUnconfirmed==0,"manual acknowledgements");
        check(dac.state().loaded[0].has_value()&&dac.state().loaded[31].has_value(),"remembered waveform");
        // Manual STOP retains its readback-only confirmation policy.
        mock.echoDac=false;mock.commands.clear();
        dac.stopSelected(selected);
        check(mock.wait([&](){dac.tick(false);return !dac.busy();}),"manual STOP completion");
        check(mock.commands.size()==2&&mock.active==0&&dac.state().stopUnconfirmed==0,"grouped STOP");

        // A missing LOAD echo cancels remaining jobs and never sends START.
        mock.commands.clear();
        dac.loadSelected(selected,config,true);
        check(mock.wait([&](){dac.tick(false);return !dac.busy();}),"missing echo timeout");
        check(mock.commands.size()==1&&dac.state().batchFailed,"batch not canceled");
        check((dac.state().acknowledged&1u)==0,"failed load remains acknowledged");
        check(mock.active==0,"START sent after load failure");

        // Actual experiment controller borrows the same instance and retains
        // its existing timing, echo checks and recording finalization.
        mock.echoDac=true;mock.commands.clear();
        QTemporaryDir tmp;check(tmp.isValid(),"temporary experiment directory");
        ExperimentPlan plan;plan.program=false;plan.dac=config;plan.preMs=0;plan.stimMs=250;plan.postMs=100;
        plan.selection.addAerAddress(1);
        plan.path=std::filesystem::u8path(tmp.filePath("test.xu5sig").toUtf8().constData());
        const auto path=plan.path;const auto selection=plan.selection;
        ExperimentController experiment(system,dac,std::move(plan),[&](){system.startUnifiedRecording(path,selection);});
        experiment.start();
        check(mock.wait([&](){experiment.tick();return experiment.done();}),"experiment completion timeout");
        check(experiment.phase()==ExperimentPhase::Completed,experiment.error().c_str());
        check(mock.commands.size()==3&&mock.commands[0][4]==2&&mock.commands[1][4]==0x10&&mock.commands[2][4]==0x11,"experiment command ordering");
        check(mock.active==0&&std::filesystem::exists(path),"experiment output or STOP missing");

        system.disconnect();dac.syncSession();
        check(!dac.ready()&&dac.state().acknowledged==0&&!dac.busy(),"session reset");
        check(dac.state().loaded[0].has_value()&&dac.state().loaded[31].has_value(),"remembered settings lost");
        check(dac.observeEcho(load)==DacController::Echo::Failed,"old session echo accepted");
        std::cout<<"DAC controller loopback passed\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
