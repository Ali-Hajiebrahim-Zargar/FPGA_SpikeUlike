#pragma once
#include "application_session.hpp"
#include "command_arguments.hpp"
#include <csignal>
#include <chrono>

namespace xu5cli {
extern volatile std::sig_atomic_t interrupted;
void usage();
class CommandDispatcher {
    xu5::ApplicationSession& session_;
    xu5::ConnectionSettings settings_;
    bool interactive_;
    bool manualAcquisition_=false;
    std::array<bool,4> attemptedAdcs_{};
    std::uint64_t acquisitionLossBaseline_=0;
    using Clock=std::chrono::steady_clock;
    Clock::time_point rateTime_{};
    std::array<xu5::CaptureStats,4> rateStats_{};
    std::uint64_t rateEpoch_=0;
    void printAdcStatus();
    bool verifyAdcTx(const xu5::AdcTxSnapshot& before,std::uint64_t loss,bool cancel=true);
    void ensureConnected();
    void open();
    void changeAdc(const ChannelMasks& masks,bool enable);
    int monitorAdc(const ChannelMasks& masks,unsigned duration,bool legacy=false);
    int runExperiment(const std::string& action,const std::string& filename);
public:
    CommandDispatcher(xu5::ApplicationSession& session,xu5::ConnectionSettings settings,bool interactive)
        :session_(session),settings_(std::move(settings)),interactive_(interactive){}
    int execute(const Arguments& args);
    // Release only this client's known manual ADC requests. Never replay masks
    // after a lost connection. No claim of hardware-confirmed stop.
    bool close();
};
int interactiveShell(CommandDispatcher& dispatcher);
} // namespace xu5cli
