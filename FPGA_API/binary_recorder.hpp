#pragma once
#include "protocol.hpp"
#include <atomic>
#include <vector>
#include <utility>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <thread>

namespace xu5 {
struct RecordingStatus {
    bool active=false;
    std::uint64_t queued=0,written=0,dropped=0;
    std::string path,error;
    std::uint64_t elapsedMs=0;
    std::uint64_t bytesWritten=0; // includes header; not a durability guarantee
};
inline std::uint64_t unixNanoseconds(){
    return std::uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count());
}
// A single producer handoff, bounded by bytes AND records. No file I/O
// under the queue lock. start/stop are serialized by lifecycle_; stop drains.
class BinaryRecorder {
    mutable std::mutex mutex_;
    std::mutex lifecycle_;
    std::condition_variable ready_;
    struct Batch {Bytes bytes;std::uint64_t records;};
    std::deque<Batch> queue_;
    std::size_t pending_=0;
    std::atomic<bool> active_{false};
    RecordingStatus status_;
    std::chrono::steady_clock::time_point started_;
    std::thread thread_;
    std::ofstream file_;
    std::uint64_t elapsedLocked()const{
        return std::uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now()-started_).count());
    }
    void deactivateLocked(){
        if(active_)status_.elapsedMs=elapsedLocked();
        active_=false;ready_.notify_one();
    }
    void failLocked(const std::string& error){
        if(status_.error.empty())status_.error=error;
        deactivateLocked();
    }
    void run(){
        // Take bounded groups off the queue, then coalesce outside its lock.
        // The socket thread never waits for disk I/O. Preserve submission order.
        constexpr std::size_t targetBytes=256*1024,maxBatches=1024;
        std::vector<Batch> group;group.reserve(maxBatches);
        Bytes combined;combined.reserve(targetBytes);
        for(;;){
            group.clear();std::size_t bytes=0;std::uint64_t records=0;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                ready_.wait(lock,[this]{return !queue_.empty()||!active_;});
                if(queue_.empty())break;
                do{
                    auto& b=queue_.front();bytes+=b.bytes.size();records+=b.records;
                    group.push_back(std::move(b));queue_.pop_front();
                }while(!queue_.empty()&&group.size()<maxBatches&&bytes<targetBytes&&
                       queue_.front().bytes.size()<=targetBytes-bytes);
                pending_-=bytes;
            }
            const Bytes* data=&group.front().bytes;
            if(group.size()>1){
                combined.clear();
                for(const auto& b:group)combined.insert(combined.end(),b.bytes.begin(),b.bytes.end());
                data=&combined;
            }
            file_.write(reinterpret_cast<const char*>(data->data()),std::streamsize(data->size()));
            std::lock_guard<std::mutex> lock(mutex_);
            if(!file_){
                // Failed write may have left a partial tail; count the entire
                // unconfirmed batch and all remaining queued records as lost.
                status_.dropped+=records;
                for(const auto& b:queue_)status_.dropped+=b.records;
                queue_.clear();pending_=0;
                failLocked("Disk write failed; recording incomplete");break;
            }
            status_.written+=records;status_.bytesWritten+=bytes;
        }
        file_.flush();file_.close();
        if(!file_){std::lock_guard<std::mutex> lock(mutex_);failLocked("Disk flush/close failed; recording incomplete");}
    }
    void stopLocked(){
        {std::lock_guard<std::mutex> lock(mutex_);deactivateLocked();}
        if(thread_.joinable())thread_.join();
    }
public:
    BinaryRecorder()=default;
    BinaryRecorder(const BinaryRecorder&)=delete;
    ~BinaryRecorder(){stop();}
    bool active()const{return active_.load();}
    RecordingStatus status()const{
        std::lock_guard<std::mutex> lock(mutex_);auto result=status_;result.active=active_;
        if(result.active)result.elapsedMs=elapsedLocked();return result;
    }
    void start(const std::filesystem::path& path,const Bytes& header){
        std::lock_guard<std::mutex> life(lifecycle_);
        if(active_)throw std::runtime_error("Recording is already active");
        stopLocked();
        if(std::filesystem::exists(path))throw std::runtime_error("Recording file already exists; choose a new filename");
        file_.clear();file_.open(path,std::ios::binary|std::ios::out|std::ios::trunc);
        if(!file_)throw std::runtime_error("Cannot open recording file");
        file_.write(reinterpret_cast<const char*>(header.data()),std::streamsize(header.size()));file_.flush();
        if(!file_){file_.close();throw std::runtime_error("Cannot write recording header");}
        std::lock_guard<std::mutex> lock(mutex_);
        status_={};status_.path=path.u8string();status_.bytesWritten=header.size();started_=std::chrono::steady_clock::now();active_=true;
        try{thread_=std::thread([this]{run();});}
        catch(...){active_=false;file_.close();throw;}
    }
    void stop(){std::lock_guard<std::mutex> life(lifecycle_);stopLocked();}
    // Existing packet and individual-sample users retain one-record semantics.
    void push(Bytes bytes){(void)pushBatch(std::move(bytes),1);}
    // Counts describe logical records, not queue entries. A batch is atomic
    // at admission; the caller must supply its true record count.
    bool pushBatch(Bytes bytes,std::uint64_t records){
        if(!active_||bytes.empty()||!records)return false;
        std::lock_guard<std::mutex> lock(mutex_);
        if(!active_)return false;
        constexpr std::size_t maxBytes=8*1024*1024,maxEntries=32768;
        if(bytes.size()>maxBytes-pending_||queue_.size()>=maxEntries){
            status_.dropped+=records;failLocked("Recording queue overflow; recording incomplete");return false;
        }
        const auto size=bytes.size();
        queue_.push_back({std::move(bytes),records});
        pending_+=size;status_.queued+=records;ready_.notify_one();return true;
    }
};
}
