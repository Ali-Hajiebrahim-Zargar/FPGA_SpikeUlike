#pragma once
#include "protocol.hpp"
#include <chrono>
#include <mutex>
#include <string>

namespace xu5 {
enum class ProgrammingPhase { Idle, Queued, Sent, EchoReceived, Failed, TimedOut };
struct ProgrammingStatus {
    ProgrammingPhase phase=ProgrammingPhase::Idle;
    Byte sequence=0;
    std::uint64_t elapsedMs=0;
    std::string detail;
};
// Tracks only the latest programming request. Echo is firmware receipt, NOT
// the serial programmer's marker result. The full command bytes must match.
class ProgrammingTracker {
    using Clock=std::chrono::steady_clock;
    mutable std::mutex mutex_;
    mutable ProgrammingStatus state_;
    Bytes packet_;
    Clock::time_point started_;
    bool pending()const{return state_.phase==ProgrammingPhase::Queued||state_.phase==ProgrammingPhase::Sent;}
    std::uint64_t elapsed()const{
        return std::uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-started_).count());
    }
    void expire()const{
        if(pending()&&elapsed()>=5000){
            state_.elapsedMs=elapsed();state_.phase=ProgrammingPhase::TimedOut;state_.detail="No matching echo within 5 s";
        }
    }
    bool matches(const Byte* data,std::size_t n)const{
        return n==packet_.size()&&n>=4&&std::equal(packet_.begin(),packet_.end(),data);
    }
public:
    void queued(const Bytes& packet){
        std::lock_guard<std::mutex> lock(mutex_);
        packet_=packet;started_=Clock::now();state_={ProgrammingPhase::Queued,packet.at(1),0,{}};
    }
    void sent(const Byte* data,std::size_t n,bool ok){
        std::lock_guard<std::mutex> lock(mutex_);expire();
        if(state_.phase!=ProgrammingPhase::Queued||!matches(data,n))return;
        state_.elapsedMs=elapsed();state_.phase=ok?ProgrammingPhase::Sent:ProgrammingPhase::Failed;
        if(!ok)state_.detail="Socket write failed";
    }
    void echo(const Byte* data,std::size_t n){
        std::lock_guard<std::mutex> lock(mutex_);expire();
        if(!pending()||!matches(data,n))return;
        state_.elapsedMs=elapsed();state_.phase=ProgrammingPhase::EchoReceived;
    }
    void interrupted(const char* reason){
        std::lock_guard<std::mutex> lock(mutex_);expire();
        if(pending()){state_.elapsedMs=elapsed();state_.phase=ProgrammingPhase::Failed;state_.detail=reason;}
    }
    ProgrammingStatus statusFor(const Bytes& packet)const{
        std::lock_guard<std::mutex> lock(mutex_);expire();
        if(packet!=packet_)return {};
        auto result=state_;
        if(pending())result.elapsedMs=elapsed();
        return result;
    }
    ProgrammingStatus status()const{
        std::lock_guard<std::mutex> lock(mutex_);expire();auto result=state_;
        if(pending())result.elapsedMs=elapsed();return result;
    }
};
}
