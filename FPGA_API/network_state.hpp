#pragma once
#include "log_queue.hpp"
#include "binary_recorder.hpp"
#include "programming_status.hpp"
#include <atomic>
#include <mutex>
#include "protocol.hpp"
#include "fpga_client.hpp"
namespace xu5 {
struct NetworkState {
    LogQueue logs;
    BinaryRecorder packetRecorder;
    ProgrammingTracker programming;
    ProgrammingTracker dacCommand; // latest DAC request; experiment serializes commands
    std::atomic<std::uint64_t> rx{0},tx{0},parseErrors{0},filtered{0},socketErrors{0};
    std::atomic<int> lastTmVersion{0};
    DdrMailbox ddrMailbox;
    std::atomic<std::uint64_t> ddrEpoch{1};
    void invalidateDdr(){++ddrEpoch;ddrMailbox.cancel();}
    std::atomic<std::uint64_t> commandTx{0};
    // Only touched when an ADC command is queued/completed or queried.
    mutable std::mutex adcTxMutex;
    AdcTxSnapshot adcTx{};
    // Separate lock: network worker never needs FpgaClient::Impl::mutex.
    mutable std::mutex sequenceMutex;
    Byte sequence=0;
    int reservedProbe=-1;
    Byte nextSequenceLocked()const{return sequence==reservedProbe?Byte(sequence+1):sequence;}
};
}
