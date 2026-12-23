#pragma once
#include "protocol.hpp"
#include "snbl_protocol.hpp"
#include "ddr_waveform.hpp"
#include "log_queue.hpp"
#include "binary_recorder.hpp"
#include "programming_status.hpp"
#include <array>
#include <functional>
#include <memory>
#include <string>

namespace xu5 {
enum class Transport { UDP, TCP };
enum class ConnectionPhase { Disconnected, Connecting, SocketOpen, Handshaking, Connected, Unresponsive, Error };
struct ConnectionHealth {
    std::uint64_t probes=0, replies=0, missed=0, lossEvents=0;
    unsigned consecutiveMisses=0;
    double rttMs=-1, lastReplyAgeMs=-1, lastHpuAgeMs=-1;
    int hpuAxi=-1;
};
struct ConnectionSettings {
    std::string ip="192.168.1.50";
    std::uint16_t port=5001,localPort=0;
    Transport transport=Transport::UDP;
    bool heartbeat=true;
    int heartbeatIntervalMs=2000, heartbeatTimeoutMs=500;
    unsigned heartbeatMissLimit=3;
};
struct ConnectionStatus {
    std::string text;
    // linkUp/udp mean local transport open, not verified board reachability.
    bool requested=false,linkUp=false,udp=false;
    ConnectionPhase phase=ConnectionPhase::Disconnected;
    ConnectionHealth health;
};
struct NetworkStats {
    std::uint64_t tx=0,rx=0,parseErrors=0,filtered=0,socketErrors=0,logDropped=0;
    int lastTmVersion=0;
    Byte nextSequence=0;
    std::uint64_t commandTx=0; // excludes connection probes
};
// Cumulative host-side command counters; not FPGA execution/readback.
struct AdcTxStats {
    std::uint64_t queued=0,sent=0,failed=0;
    double lastDelayMs=-1;
    std::uint64_t pending()const{return queued-sent-failed;}
};
using AdcTxSnapshot=std::array<AdcTxStats,4>;
// Handler runs synchronously on the network thread. Keep it nonblocking;
// do not call FpgaClient methods from it. The handler is fixed for the lifetime.
using TelemetryHandler=std::function<void(const Frame&)>;
class FpgaClient {
public:
    explicit FpgaClient(TelemetryHandler handler={});
    ~FpgaClient();
    FpgaClient(const FpgaClient&)=delete;
    FpgaClient& operator=(const FpgaClient&)=delete;

    void connect(const ConnectionSettings& config);
    void disconnect();
    ConnectionStatus status() const;
    NetworkStats statistics() const;
    AdcTxSnapshot adcTxStatistics() const;
    void setVerbose(bool telemetry,bool raw);
    std::vector<LogRecord> drainLogs(std::size_t count=250);

    void startPacketRecording(const std::filesystem::path& path);
    void stopPacketRecording();
    RecordingStatus packetRecordingStatus()const;
    ProgrammingStatus programmingStatus()const;
    ProgrammingStatus dacCommandStatus(const Bytes& packet)const;

    // All send methods return the queued bytes, not hardware confirmation.
    Bytes program(const Bytes& payload);
    Bytes dacLoad(int dac,int channel,Byte flags,std::uint32_t period,const std::vector<std::uint16_t>& samples);
    Bytes previewDacLoad(int dac,int channel,Byte flags,std::uint32_t period,const std::vector<std::uint16_t>& samples) const;
    Bytes dacStart(int dac,Byte mask);
    Bytes dacStop(int dac,Byte mask);
    Bytes dacStopChannel(int dac,int channel);
    // Explicit, blocking Phase 2 DDR transactions; do not call from telemetry handlers.
    bool supportsDdrPlayback()const;
    std::uint32_t ddrReservedMask()const;
    std::uint32_t ddrStartableMask()const;
    DdrReply ddrUpload(int dac,int channel,std::uint32_t period,const std::vector<std::uint16_t>& samples,
                       bool loop=false,DdrPlayback::Cancel cancel={},DdrPlayback::Progress report={});
    DdrReply ddrStart(int dac,Byte mask);
    DdrReply ddrQuery(int dac,int channel);
    DdrReply ddrStop(int dac,Byte mask);
    Bytes adcEnable(int adc,Byte pairMask);
    // Extended commands require observed V4 telemetry on the current UDP link.
    bool supportsAdcConfiguration()const;
    Bytes adcEnable(int adc,Byte pairMask,std::uint32_t period);
    Bytes adcReadStatus(int adc,AdcStatusField field);
    Bytes snowball(SnblOp op,std::uint32_t txid,const Bytes& args={});
    Bytes hpuRead(Byte address);
    Bytes hpuWrite(Byte address,std::uint32_t value,Byte strobe=0x0f);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace xu5
