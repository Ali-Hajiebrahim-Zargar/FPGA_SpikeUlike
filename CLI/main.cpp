#include "command_dispatcher.hpp"
#include "frontend_numeric_locale.hpp"
#include <QtCore/QCoreApplication>
#include <iostream>

using namespace xu5;
using namespace xu5cli;
namespace {
void interrupt(int){interrupted=1;}
}
int main(int argc,char** argv){
    QCoreApplication app(argc,argv);
    configureFrontendNumericLocale();
    std::signal(SIGINT,interrupt);std::signal(SIGTERM,interrupt);
    try{
        ConnectionSettings settings;int i=1;
        while(i<argc&&std::string(argv[i]).rfind("--",0)==0){
            const std::string key=argv[i++];
            if(key=="--help"){usage();return 0;}
            if(i>=argc)throw std::invalid_argument("Missing option value");
            if(key=="--ip")settings.ip=argv[i++];
            else if(key=="--port"||key=="--local-port"){
                const auto port=number(argv[i++],65535);
                if(!port)throw std::invalid_argument("Port must be nonzero");
                if(key=="--local-port")settings.localPort=std::uint16_t(port);
                else settings.port=std::uint16_t(port);
            }else throw std::invalid_argument("Unknown option: "+key);
        }
        if(i==argc){usage();return 0;}
        Arguments args;
        while(i<argc)args.emplace_back(argv[i++]);
        const bool shell=args[0]=="shell";
        if(shell&&args.size()!=1)throw std::invalid_argument("Usage: spikeulike_cli shell");
        SpikeUlike system;ApplicationSession session(system);
        CommandDispatcher dispatcher(session,settings,shell);
        int result=0;
        try{result=shell?interactiveShell(dispatcher):dispatcher.execute(args);}
        catch(...){try{dispatcher.close();}catch(const std::exception& e){std::cerr<<e.what()<<'\n';}throw;}
        if(!dispatcher.close()&&result==0)result=1;
        return interrupted?130:result;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return interrupted?130:1;}
}
