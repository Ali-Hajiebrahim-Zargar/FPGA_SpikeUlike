#pragma once
#include <array>
#include <chrono>
#include <cstdint>
#include <optional>

namespace xu5 {
// Application-thread request timing, independent of telemetry response freshness.
// A failed enqueue must not consume the next polling opportunity.
class RegisterPollScheduler {
public:
    using Clock=std::chrono::steady_clock;
    using Ms=std::chrono::milliseconds;
private:
    std::array<std::optional<Clock::time_point>,256> last_{};
public:
    void reset(){last_.fill(std::nullopt);}
    bool due(std::uint8_t address,Ms interval,Clock::time_point now)const{
        const auto& last=last_[address];
        return !last||interval<=Ms::zero()||now-*last>=interval;
    }
    template<class Send>
    void readNow(std::uint8_t address,Clock::time_point now,Send&& send){
        send(address);
        last_[address]=now;
    }
    template<class Send>
    bool poll(std::uint8_t address,Ms interval,Clock::time_point now,Send&& send){
        if(!due(address,interval,now))return false;
        readNow(address,now,send);
        return true;
    }
};
} // namespace xu5
