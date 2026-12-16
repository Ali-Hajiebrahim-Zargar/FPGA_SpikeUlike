#pragma once
#include <algorithm>
#include <utility>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace xu5 {
enum class LogKind { General, Tx, Echo, Telemetry };
struct LogRecord {int source=-1;std::string text;LogKind kind=LogKind::General;};
class LogQueue {
    mutable std::mutex mutex_;
    std::deque<LogRecord> data_;
    std::uint64_t dropped_=0;
public:
    void push(LogRecord r) {
        std::lock_guard<std::mutex>g(mutex_);
        if(data_.size()>=4000){data_.pop_front();++dropped_;}
        data_.push_back(std::move(r));
    }
    std::vector<LogRecord> drain(std::size_t n=250){
        std::lock_guard<std::mutex>g(mutex_);
        n=std::min(n,data_.size());std::vector<LogRecord>v;v.reserve(n);
        while(n--){v.push_back(std::move(data_.front()));data_.pop_front();}return v;
    }
    std::uint64_t dropped()const{std::lock_guard<std::mutex>g(mutex_);return dropped_;}
};
} // namespace xu5
