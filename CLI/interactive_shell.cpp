#include "command_dispatcher.hpp"
#include <QtCore/QCoreApplication>
#include <QtCore/QSocketNotifier>
#include <QtCore/QTimer>
#include <iostream>
#include <memory>
#if defined(Q_OS_UNIX)
#include <cerrno>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace xu5cli {
int interactiveShell(CommandDispatcher& dispatcher){
#if defined(Q_OS_UNIX)
    std::cout<<"SpikeUlike CLI | help for commands; exit to close.\n";
    const bool terminal=::isatty(STDIN_FILENO);
    struct stat inputStat{};
    if(::fstat(STDIN_FILENO,&inputStat)<0)throw std::runtime_error("Terminal input unavailable");
    // Regular files (including redirected scripts) need not be supported by
    // every native descriptor notifier. Read them in bounded event-loop turns.
    const bool regular=S_ISREG(inputStat.st_mode);
    std::unique_ptr<QSocketNotifier> input;
    if(!regular){
        input=std::make_unique<QSocketNotifier>(STDIN_FILENO,QSocketNotifier::Read);
        input->setEnabled(false);
    }
    QTimer work;work.setSingleShot(true);
    QTimer signalCheck;signalCheck.setInterval(50);
    std::string pending;
    bool eof=false,busy=false,finished=false;
    int lastResult=0;
    const auto prompt=[&](){if(terminal)std::cout<<"spikeulike> "<<std::flush;};
    const auto finish=[&](int result){
        if(finished)return;
        finished=true;lastResult=result;
        if(input)input->setEnabled(false);
        work.stop();signalCheck.stop();
        QCoreApplication::exit(result);
    };
    const auto schedule=[&](){
        if(finished)return;
        if(interrupted){finish(130);return;}
        if(pending.find('\n')!=std::string::npos||eof||regular)work.start(0);
        else input->setEnabled(true);
    };
    const auto readInput=[&](){
        // One read after notification; no getline or wait for a partial line.
        char buffer[4096];
        const auto n=::read(STDIN_FILENO,buffer,sizeof(buffer));
        if(n<0){
            if(errno==EINTR||errno==EAGAIN){schedule();return;}
            std::cerr<<"Terminal input read failed\n";finish(1);return;
        }
        if(n==0)eof=true;else pending.append(buffer,std::size_t(n));
        schedule();
    };
    if(input)QObject::connect(input.get(),&QSocketNotifier::activated,input.get(),[&](){
        input->setEnabled(false);
        if(!finished&&!busy)readInput();
    });
    QObject::connect(&work,&QTimer::timeout,&work,[&](){
        if(finished||busy)return;
        if(interrupted){finish(130);return;}
        if(pending.find('\n')==std::string::npos&&!eof){
            if(regular)readInput();else input->setEnabled(true);
            return;
        }
        if(eof&&pending.empty()){finish(lastResult);return;}
        const auto end=pending.find('\n');
        const auto line=pending.substr(0,end);
        if(end==std::string::npos)pending.clear();else pending.erase(0,end+1);
        // Existing synchronous commands pump Qt events while waiting for
        // hardware. Keep input and work disabled so they cannot reenter the
        // dispatcher, and defer application exit until cancellation completes.
        busy=true;
        try{
            const auto args=tokenize(line);
            if(args.size()==1&&(args[0]=="exit"||args[0]=="quit")){
                busy=false;finish(lastResult);return;
            }
            if(!args.empty())lastResult=dispatcher.execute(args);
        }catch(const std::exception& e){std::cerr<<e.what()<<'\n';lastResult=1;}
        busy=false;
        if(interrupted){finish(130);return;}
        if(!terminal&&lastResult!=0){finish(lastResult);return;}
        prompt();schedule();
    });
    QObject::connect(&signalCheck,&QTimer::timeout,&signalCheck,[&](){
        // Signal handlers only set the existing sig_atomic_t flag. A running
        // command handles its own cancellation before we leave app.exec().
        if(interrupted&&!busy)finish(130);
    });
    prompt();
    signalCheck.start();
    // Start through the event loop even if stdin already has data or EOF.
    work.start(0);
    const int result=QCoreApplication::exec();
    return interrupted?130:result;
#else
    (void)dispatcher;
    std::cerr<<"Interactive shell currently supports macOS/Linux. One-shot commands remain available.\n";
    return 2;
#endif
}
} // namespace xu5cli
