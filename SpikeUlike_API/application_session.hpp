#pragma once
#include "adc_acquisition_manager.hpp"
#include "experiment_controller.hpp"
#include <QtCore/QTimer>
#include <memory>

namespace xu5 {
// Application-thread lifecycle shared by the GUI and CLI. Requires a
// QCoreApplication event loop, not Qt Widgets. No extra thread or telemetry copy.
class ApplicationSession {
    SpikeUlike& system_;
    AdcAcquisitionManager acquisition_;
    DacController dac_;
    std::unique_ptr<ExperimentController> experiment_;
    QTimer dacTimer_, acquisitionTimer_, experimentTimer_;
    bool dacMonitoring_=false;
    std::array<std::string,4> acquisitionErrors_{};

    void reconcileAcquisition(){
        acquisition_.releaseUnifiedIfFinished();
        for(int adc=1;adc<=4;++adc){
            try{acquisition_.reconcile(adc);}
            catch(const std::exception& e){acquisitionErrors_[adc-1]=e.what();}
        }
    }
    void resetControllers(){
        dac_.resetSession();acquisition_.resetSession();acquisitionErrors_={};
    }
    void tickExperiment(){
        if(experimentRunning())experiment_->tick();
        if(!experimentRunning()){
            experimentTimer_.stop();
            acquisition_.releaseUnifiedIfFinished();
        }
    }
public:
    explicit ApplicationSession(SpikeUlike& system)
        :system_(system),acquisition_(system),dac_(system){
        dacTimer_.setInterval(25);
        QObject::connect(&dacTimer_,&QTimer::timeout,&dacTimer_,[this](){
            // The experiment owns DAC commands and verification while active.
            if(!experimentRunning())dac_.tick(dacMonitoring_);
        });
        acquisitionTimer_.setInterval(500);
        QObject::connect(&acquisitionTimer_,&QTimer::timeout,&acquisitionTimer_,
                         [this](){reconcileAcquisition();});
        experimentTimer_.setTimerType(Qt::PreciseTimer);
        experimentTimer_.setInterval(10);
        QObject::connect(&experimentTimer_,&QTimer::timeout,&experimentTimer_,
                         [this](){tickExperiment();});
        dacTimer_.start();acquisitionTimer_.start();
    }
    ApplicationSession(const ApplicationSession&)=delete;
    ApplicationSession& operator=(const ApplicationSession&)=delete;
    ~ApplicationSession(){
        dacTimer_.stop();acquisitionTimer_.stop();experimentTimer_.stop();
        try{shutdownExperiment();}catch(...){}
    }
    SpikeUlike& system(){return system_;}
    // Existing application-thread interfaces remain available to manual
    // frontends. Do not issue low-level mutations during an experiment.
    AdcAcquisitionManager& acquisition(){return acquisition_;}
    DacController& dac(){return dac_;}
    bool experimentRunning()const{return experiment_&&!experiment_->done();}
    const ExperimentController& experiment()const{
        if(!experiment_)throw std::logic_error("No experiment has been started");
        return *experiment_;
    }
    void requireManualOperation()const{
        if(experimentRunning())throw std::runtime_error("Wait for the active experiment or abort it first");
    }
    void connect(const ConnectionSettings& settings){
        requireManualOperation();if(dac_.ddrBusy())throw std::runtime_error("Cancel and wait for the DDR operation before reconnecting");resetControllers();system_.connect(settings);
    }
    void disconnect(){
        requireManualOperation();if(dac_.ddrBusy())throw std::runtime_error("Cancel and wait for the DDR operation before disconnecting");system_.disconnect();resetControllers();
    }
    // Visibility is optional monitoring demand, not a condition for queued
    // DAC commands or experiment progress.
    void setDacMonitoring(bool enabled){dacMonitoring_=enabled;}
    std::array<std::string,4> takeAcquisitionErrors(){
        auto result=std::move(acquisitionErrors_);acquisitionErrors_={};return result;
    }
    void startUnifiedRecording(const std::filesystem::path& path,const RecordingSelection& selection,
                               const std::array<double,4>& scale={},bool preview=false){
        requireManualOperation();acquisition_.startUnifiedRecording(path,selection,scale,preview);
    }
    void stopUnifiedRecording(){
        requireManualOperation();system_.requestStopUnifiedRecording();
    }
    void validateExperimentStart()const{
        requireManualOperation();
        if(dac_.busy())throw std::runtime_error("Wait for DAC commands to finish");
        if(system_.ddrReservedMask())throw std::runtime_error("Stop/release reserved DDR waveforms before running a legacy experiment");
        if(system_.aerRecordingStatus().active)throw std::runtime_error("Stop manual AER recording first");
        for(int adc=1;adc<=4;++adc){
            if(system_.adcRecordingStatus(adc).active)throw std::runtime_error("Stop manual ADC recordings first");
            for(int ch=1;ch<=12;++ch)if(system_.adcChannelRecordingStatus(adc,ch).active)
                throw std::runtime_error("Stop manual ADC recordings first");
        }
        const auto phase=system_.unifiedRecordingStatus().phase;
        if(phase==UnifiedRecordingPhase::Recording||phase==UnifiedRecordingPhase::Finalizing)
            throw std::runtime_error("Stop existing recording first");
    }
    void startExperiment(ExperimentPlan plan,const std::array<double,4>& scale,bool preview=false){
        validateExperimentStart();
        const auto path=plan.path;
        const auto selection=plan.selection;
        const int dac=plan.dac.dac,channel=plan.dac.channel;
        plan.adcFullScale=scale;
        auto next=std::make_unique<ExperimentController>(system_,dac_,std::move(plan),
            [this,path,selection,scale,preview](){
                acquisition_.startUnifiedRecording(path,selection,scale,preview);
            });
        next->start();
        // start() validates the DAC config; do not retain manual arm state.
        if(dac>=1&&dac<=4&&channel>=0&&channel<8)
            dac_.invalidate(std::uint32_t(1)<<(8*(dac-1)+channel));
        experiment_=std::move(next);
        if(experimentRunning())experimentTimer_.start();
        else acquisition_.releaseUnifiedIfFinished();
    }
    void abortExperiment(){if(experimentRunning())experiment_->cancel();}
    // Emergency shutdown for an interrupted frontend, not normal cancellation.
    void shutdownExperiment(){
        experimentTimer_.stop();
        if(experimentRunning())experiment_->shutdown();
        acquisition_.releaseUnifiedIfFinished();
    }
};
} // namespace xu5
