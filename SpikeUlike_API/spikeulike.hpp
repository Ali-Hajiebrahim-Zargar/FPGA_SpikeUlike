#pragma once
#include "fpga_client.hpp"
#include "programming_progress.hpp"
#include "capture.hpp"
#include "adc_signals.hpp"
#include "recording_manager.hpp"
#include "dac_waveform.hpp"
#include "hpu_regs.hpp"
#include "register_poll_scheduler.hpp"
#include <QtCore/QTimer>
#include <filesystem>
#include <future>
#include <string_view>

namespace xu5 {
struct DacConfig {
    int dac=1,channel=0,samples=125;
    Wave waveform=Wave::Sine;
    double frequencyHz=1000,amplitudeV=0.5,fullScaleV=1.8,clockHz=100e6,dutyPct=50;
    bool autoStart=false,armOnly=true,resetPhase=true;
    double offsetV=0; // Lower waveform voltage; amplitude is the excursion above it.
};
struct DacPreview {
    std::uint32_t period=0;
    Byte flags=0;
    std::vector<std::uint16_t> samples;
    Bytes packet;
};
enum class DacAction { StartMask, StopMask, StopChannel };
struct SharedClockReference {std::string epoch;std::optional<RecordingTimePoint> latest;};
struct Diagnostics {
    NetworkStats network;
    TelemetrySequenceStats telemetrySequence;
    TimestampDiagnostics timestamp;
};
// Default PAER preset, independent of hardware monitor capability.
struct PaerPresetRegister { Byte address; std::uint32_t value; };
inline constexpr std::array<PaerPresetRegister,3> PaerPreset{{
    {0x48,Phase1PaerRxConfig},{0x60,0x00000002},{0x00,0x00002002}
}};
enum class PaerProfile { Unknown, Legacy, Phase1, Preserve };
inline constexpr auto paerPresetFor(PaerProfile profile){
    auto preset=PaerPreset;
    if(profile==PaerProfile::Legacy)preset[0].value=0x02000100u;
    return preset;
}
enum class PaerPhase { Idle, Waiting, Applying, Verifying, Configured, Custom, Failed };
struct PaerStatus {
    PaerPhase phase=PaerPhase::Idle;
    std::string detail="Not configured";
    std::array<bool,3> read{};
    std::array<std::uint32_t,3> values{};
    std::array<int,3> axi{{-1,-1,-1}};
};
// Create/destroy on the application thread with a QCoreApplication present.
// Polling configuration also belongs to that thread. Capture queries are safe
// across threads; command sequencing and queuing are serialized by FpgaClient.
class SpikeUlike {
public:
    SpikeUlike();
    ~SpikeUlike();
    void connect(const ConnectionSettings& config);
    void disconnect();
    // Application-thread lifecycle controls. Opt in from a GUI; headless
    // status/read commands remain read-only by default.
    void setAutoPaerOnConnect(bool enabled){autoPaer_=enabled;}
    bool autoPaerOnConnect()const{return autoPaer_;}
    PaerStatus paerStatus()const{return paerStatus_;}
    void applyPaerVerified();
    // Application-thread preset selection, independent of detected firmware.
    // Unknown maps to the explicit Phase 1 default for source compatibility.
    void setPaerProfileOverride(PaerProfile profile);
    PaerProfile detectedPaerProfile()const{return detectedProfile_;}
    PaerProfile paerProfile()const{return profileOverride_;}
    void setHardwareDetectionOnConnect(bool enabled){detectHardware_=enabled;}
    // Application-thread visibility request; independent of general HPU polling.
    void setProgrammingMonitorVisible(bool visible);
    void readHardwareMonitor();
    Phase1HardwareMonitor hardwareMonitor(int maxAgeMs=2500)const;
    ProgrammingObservation programmingObservation()const;
    ProgrammingProgress programmingProgress()const;
    ConnectionStatus status()const{return fpga_.status();}
    Diagnostics diagnostics()const;
    AdcTxSnapshot adcTxStatistics()const{return fpga_.adcTxStatistics();}
    void setVerbose(bool telemetry,bool raw){fpga_.setVerbose(telemetry,raw);}
    std::vector<LogRecord> drainLogs(std::size_t count=250){return fpga_.drainLogs(count);}
    void setTickSeconds(double seconds);
    double tickSeconds()const{return tickSeconds_.load();}
    double latestFpgaTime()const{return latestFpgaTime_.load();}
    SharedClockReference sharedClockReference()const{
        std::lock_guard<std::mutex> guard(timestampMutex_);return {clockEpoch_,latestSharedTimestamp_};
    }
    std::uint64_t timestampDiscontinuities()const{return timestampDiscontinuities_.load();}
    void startPacketRecording(const std::filesystem::path& path){fpga_.startPacketRecording(path);}
    void stopPacketRecording(){fpga_.stopPacketRecording();}
    RecordingStatus packetRecordingStatus()const{return fpga_.packetRecordingStatus();}
    void startAdcRecording(int adc,std::uint16_t channels,const std::filesystem::path& path,const std::array<double,4>& fullScale={});
    void stopAdcRecording(int adc);
    RecordingStatus adcRecordingStatus(int adc)const;
    std::uint16_t adcGroupRecordingChannels(int adc)const{
        if(adc<1||adc>4)throw std::invalid_argument("ADC number must be 1..4");
        return recordings_.activeAdcChannels(RecordingManager::group(adc),adc);
    }
    // Separate files per channel (1..12). Group recording remains independent.
    void startAdcChannelRecording(int adc,int channel,const std::filesystem::path& path,const std::array<double,4>& fullScale={});
    void stopAdcChannelRecording(int adc,int channel);
    RecordingStatus adcChannelRecordingStatus(int adc,int channel)const;
    void stopAllAdcRecordings(int adc);
    void startAerRecording(const std::filesystem::path& path);
    void stopAerRecording();
    RecordingStatus aerRecordingStatus()const{return recordings_.writerStatus(RecordingManager::Aer);}
    bool signalRecordingActive()const{return recordings_.anyOpen();}
    // Fixed selection; these methods do not send acquisition commands.
    // Application-thread session lifecycle. Full scale 0 means unknown.
    void startUnifiedRecording(const std::filesystem::path& path,const RecordingSelection& selection,
                               const std::array<double,4>& fullScale={},bool livePreview=false);
    void requestStopUnifiedRecording(const std::string& reason={});
    void stopUnifiedRecording();
    UnifiedRecordingStatus unifiedRecordingStatus()const;
    RecordingPreviewInfo recordingPreviewInfo()const{return recordings_.primary().previewInfo();}
    AdcDisplayWindow recordingPreviewAdc(int adc,int ch,double end,double duration,DisplayReduction reduction,std::size_t bins,double rate=0)const{return recordings_.primary().previewAdc(adc,ch,end,duration,reduction,bins,rate);}
    RecordingPreviewEvents recordingPreviewEvents(double end,double duration)const{return recordings_.primary().previewEvents(end,duration);}


    ProgrammingStatus programmingStatus()const{return fpga_.programmingStatus();}
    void programChip(std::string_view bits);
    // GUI application-thread operation: fresh baseline, then command, then verification.
    void programChipVerified(std::string_view bits);
    void programConfiguration(const std::filesystem::path& directory);
    DacPreview previewDac(const DacConfig& config)const;
    DacPreview loadDac(const DacConfig& config);
    Bytes controlDac(int dac,DacAction action,Byte channelOrMask);
    Bytes controlDacPacket(int dac,DacAction action,Byte channelOrMask);
    ProgrammingStatus dacCommandStatus(const Bytes& packet)const{return fpga_.dacCommandStatus(packet);}
    void startDac(int dac,Byte mask){controlDac(dac,DacAction::StartMask,mask);}
    void stopDac(int dac,Byte mask){controlDac(dac,DacAction::StopMask,mask);}
    // DDR upload confirms CRC/descriptor acceptance, not analog voltage.
    bool supportsDdrPlayback()const{return fpga_.supportsDdrPlayback();}
    std::uint32_t ddrReservedMask()const{return fpga_.ddrReservedMask();}
    std::uint32_t ddrStartableMask()const{return fpga_.ddrStartableMask();}
    DdrReply uploadDdrWaveform(int dac,int channel,std::uint32_t period,const std::vector<std::uint16_t>& samples,
                               bool loop=false,DdrPlayback::Cancel cancel={},DdrPlayback::Progress report={});
    DdrReply startDdrWaveforms(int dac,Byte mask);
    DdrReply queryDdrWaveform(int dac,int channel);
    DdrReply stopDdrWaveforms(int dac,Byte mask);
    Byte enableAdcPairs(int adc,Byte mask);
    // Extended Phase 2 mask + conversion-period command, queued not confirmed.
    void enableAdcPairs(int adc,Byte mask,std::uint32_t period);
    // Central acquisition policy passes its target along with the exact queued
    // mask/period. Zero period is the legacy mask-only command.
    Byte queueAdcConfiguration(int adc,Byte mask,std::uint32_t period,double targetHz);
    void noteAdcTarget(int adc,double targetHz);
    void noteAdcCommandUnknown(int adc);
    bool supportsAdcConfiguration()const{return fpga_.supportsAdcConfiguration();}
    void readAdcStatus(int adc);
    AdcHardwareStatus adcHardwareStatus(int adc,int maxAgeMs=2500)const;
    void stopAdc(int adc){enableAdcPairs(adc,0);}
    // Combine explicit channel requests with recording dependencies without sending commands.
    Byte requiredAdcPairs(int adc,std::uint16_t requestedChannels)const {
        if(adc<1||adc>4||requestedChannels>0xfff)throw std::invalid_argument("Invalid ADC channel request");
        return adcPairsForChannels(requestedChannels|recordings_.activeAdcChannels(adc));
    }
    // Name-based helpers preserve the physical API and recording format.
    // This is a complete desired selection, not an additive enable operation.
    // Retain the exact pairs required by active group and individual recordings.
    std::array<Byte,4> applySignalSelection(const std::vector<std::string_view>& ids) {
        std::array<Byte,4> masks{};
        for(auto id:ids){const auto& s=requireAdcSignal(id);masks[s.adc-1]|=adcSignalPairBit(s.channel);}
        for(int adc=1;adc<=4;++adc){
            masks[adc-1]|=requiredAdcPairs(adc,0);
            enableAdcPairs(adc,masks[adc-1]);
        }
        return masks;
    }
    std::vector<Sample> recentSignal(std::string_view id,std::size_t count,std::uint64_t baseline=0)const {
        const auto& s=requireAdcSignal(id);return recentAdc(s.adc,s.channel,count,baseline);
    }
    void startSignalRecording(std::string_view id,const std::filesystem::path& path) {
        const auto& s=requireAdcSignal(id);startAdcChannelRecording(s.adc,s.channel,path);
    }
    void stopSignalRecording(std::string_view id) {
        const auto& s=requireAdcSignal(id);stopAdcChannelRecording(s.adc,s.channel);
    }

    CaptureStats adcStatistics(int adc)const;
    AdcTimingStats adcTiming(int adc,int channel)const;
    std::vector<Sample> recentAdc(int adc,int channel,std::size_t count,std::uint64_t baseline=0)const;
    AdcDisplayWindow windowAdc(int adc,int channel,double endSeconds,double durationSeconds,
                               double displayRateHz=0,DisplayReduction reduction=DisplayReduction::MinMax,
                               std::size_t maxBins=2000,std::uint64_t baseline=0)const;
    std::vector<Sample> fullAdc(int adc,int channel)const;
    std::vector<Sample> rawAdc(int adc,int channel)const;
    void clearAdcHistory(int adc); // Full capture/statistics reset (legacy).
    void clearAdcChannelHistory(int adc,int channel); // Display buffers only.
    void clearAdcPlotHistory(int adc); // All twelve display buffers; preserve counters and time.
    std::vector<std::uint16_t> adcReference(int adc,int channel,Byte mask,const std::vector<Sample>& raw)const;
    void configurePaer();
    // Application-thread register requests. Explicit reads are never deduplicated.
    void readHpuRegister(Byte address);
    bool pollHpuRegister(Byte address,std::chrono::milliseconds interval);
    void writeHpuRegister(Byte address,std::uint32_t value,Byte strobe=0x0f);
    void readProjectRegisters();
    void readAllRegisters();
    void setHpuPolling(bool enabled,int intervalMs=500);
    bool hpuRegister(Byte address,std::uint32_t& value,int& axi)const{return hpu_.getRegister(address,value,axi);}
    HpuRegisterReply hpuRegisterReply(Byte address)const{return hpu_.registerReply(address);}
    std::uint64_t eventCount()const{return hpu_.count();}
    std::vector<HpuEvent> recentEvents(std::size_t count)const{return hpu_.recent(count);}
    std::vector<HpuEvent> allEvents()const{return hpu_.all();}
    std::array<std::uint64_t,512> eventHistogram()const{return hpu_.histogram();}
    std::array<int,60> eventRates(double now)const{return hpu_.rates(now);}
    Bytes snowball(SnblOp op,std::uint32_t txid,const Bytes& args={}){
        const auto s=status();
        if(!s.udp||s.phase!=ConnectionPhase::Connected)throw std::runtime_error("Wait for verified UDP connection");
        return fpga_.snowball(op,txid,args);
    }
    SnblBatch drainSnowball(){return snbl_.drain();}
    void clearEvents(){hpu_.clear();}
    void clearEventHistory(){hpu_.clearHistory();}
    HpuHistoryInfo eventHistoryInfo()const{return hpu_.historyInfo();}
    HpuHistorySnapshot eventHistorySnapshot(std::size_t n)const{return hpu_.historySnapshot(n);}
    HpuHistoryWindow eventHistoryWindow(double seconds)const{return hpu_.historyWindow(latestFpgaTime(),seconds);}
private:
    std::array<AdcCapture,4> adc_;
    HpuCapture hpu_;
    SnblInbox snbl_;
    // Serialized with telemetry dispatch and explicit timebase resets.
    mutable std::mutex timestampMutex_;
    TimestampManager timestampManager_;
    std::optional<RecordingTimePoint> latestSharedTimestamp_;
    std::string clockEpoch_;
    TelemetrySequenceTracker telemetrySequence_;
    TimestampDiagnostics timestampDiagnostics_;
    std::atomic<double> latestFpgaTime_{0};
    std::atomic<std::uint64_t> timestampDiscontinuities_{0};
    std::uint64_t timestampLossBaseline_=0;
    void resetTimestampCapture(); // timestampMutex_ held
    std::atomic<double> tickSeconds_{1e-6};
    QTimer poll_,paerTimer_;
    std::size_t pollIndex_=0;
    PaerProfile detectedProfile_=PaerProfile::Unknown,profileOverride_=PaerProfile::Phase1;
    bool detectHardware_=false,monitorProbeSent_=false;
    std::array<PaerPresetRegister,3> activePaerPreset_=PaerPreset;
    bool monitorLinkReady_=false,monitorManualPending_=false;
    bool programmingMonitorVisible_=false;
    std::uint64_t monitorLossEvents_=0,monitorIdReads_=0,monitorManualIdBaseline_=0;
    RegisterPollScheduler registerPoll_;
    std::uint64_t registerPollLossBaseline_=0;
    std::chrono::steady_clock::time_point monitorManualDeadline_{};
    mutable std::mutex programObservationMutex_;
    std::optional<std::uint32_t> programBaseline_;
    std::chrono::steady_clock::time_point programStarted_{};
    Byte programSequence_=0;
    Bytes pendingProgram_;
    ProgrammingObservation programResult_=ProgrammingObservation::Unknown;
    std::chrono::steady_clock::time_point programPrepareStarted_{};
    bool programNeedsBaseline_=false,programNeedsPostRead_=false;
    ProgrammingObservation observeProgrammingLocked()const;
    void tickVerifiedProgramming();
    void resetMonitorSession();
    void tickHardwareMonitor(const ConnectionStatus& connection);
    void readMonitorData(bool force);
    void pollProgrammingRegisters(std::chrono::milliseconds interval);
    void syncRegisterPollSession(const ConnectionStatus& connection);
    bool autoPaer_=false,paerSessionSeen_=false,paerPreviouslyVerified_=false;
    bool paerRecoveryCheck_=false,paerRecovering_=false;
    std::uint64_t paerLossEvents_=0;
    // Manual writes protect custom settings from automatic recovery.
    std::atomic<bool> paerManualChanged_{false};
    bool paerManualObserved_=false;
    PaerStatus paerStatus_;
    std::array<HpuRegisterReply,3> paerBaseline_{};
    std::chrono::steady_clock::time_point paerDeadline_{};
    bool paerBusy()const{return paerStatus_.phase==PaerPhase::Applying||paerStatus_.phase==PaerPhase::Verifying;}
    void tickPaer();
    void beginPaerApply();
    void beginPaerRead(bool recovery);
    void resetPaerSession();
    void paerFailed(std::string detail);
    RecordingManager recordings_;
    struct RecordingContext {
        std::filesystem::path metadata;
        std::array<double,4> scale{};
        Diagnostics baseline{};
        AdcTxSnapshot adcTxBaseline{};
        std::uint64_t startNs=0,lossBaseline=0;
        double tick=0;
        std::string clockEpoch;
    };
    std::array<RecordingContext,RecordingManager::Count> recordingContexts_{};
    std::future<void> unifiedFinalize_;
    void startRecordingSession(RecordingManager::Id id,const std::filesystem::path& path,
                               const RecordingSelection& selection,const std::array<double,4>& scale,bool preview);
    void requestStopRecordingSession(RecordingManager::Id id,const std::string& reason={});
    void monitorRecordings(const ConnectionStatus& connection);
    void stopIndependentRecordings(const std::string& reason);
    // Last member: stop the network before destroying recorders and capture state.
    FpgaClient fpga_;
    void ingest(const Frame& frame);
    void pollHpu();
};
} // namespace xu5
