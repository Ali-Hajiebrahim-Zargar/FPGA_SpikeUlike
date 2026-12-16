#include "register_poll_scheduler.hpp"
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace xu5;
namespace {
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
}
int main(){
    try{
        RegisterPollScheduler scheduler;
        using Ms=RegisterPollScheduler::Ms;
        using Time=RegisterPollScheduler::Clock::time_point;
        const auto origin=Time{};
        std::vector<std::uint8_t> sent;
        const auto send=[&](std::uint8_t address){sent.push_back(address);};
        // A request at the clock epoch is still a recorded request.
        check(scheduler.poll(0xc4,Ms(200),origin,send),"first request");
        check(!scheduler.poll(0xc4,Ms(500),origin,send),"overlapping dashboard");
        check(!scheduler.poll(0xc4,Ms(50),origin+Ms(49),send),"fast interval early");
        check(scheduler.poll(0xc4,Ms(50),origin+Ms(50),send),"fast consumer priority");
        check(!scheduler.poll(0xc4,Ms(200),origin+Ms(200),send),"shared request history");
        check(scheduler.poll(0xc4,Ms(200),origin+Ms(250),send),"slow consumer due");
        check(scheduler.poll(0xd0,Ms(5000),origin+Ms(250),send),"independent ID address");
        check(!scheduler.poll(0xd0,Ms(5000),origin+Ms(5249),send),"ID interval");
        check(scheduler.poll(0xd0,Ms(5000),origin+Ms(5250),send),"ID due");

        // Explicit reads bypass suppression and update subsequent poll timing.
        scheduler.readNow(0xc4,origin+Ms(5300),send);
        scheduler.readNow(0xc4,origin+Ms(5300),send);
        check(!scheduler.poll(0xc4,Ms(50),origin+Ms(5301),send),"explicit read not shared");
        check(scheduler.poll(0xc4,Ms::zero(),origin+Ms(5301),send),"forced verification");
        check(!scheduler.poll(0xc4,Ms(50),origin+Ms(5350),send),"forced read history");
        check(scheduler.poll(0xc4,Ms(50),origin+Ms(5351),send),"resume periodic");

        // Enqueue failure must neither consume an interval nor erase the last
        // successful request, including failure of a forced verification read.
        const auto fail=[](std::uint8_t){throw std::runtime_error("queue failed");};
        bool rejected=false;
        try{scheduler.poll(0xcc,Ms(100),origin+Ms(5400),fail);}
        catch(const std::runtime_error&){rejected=true;}
        check(rejected&&scheduler.due(0xcc,Ms(100),origin+Ms(5400)),"failed poll suppressed retry");
        check(scheduler.poll(0xcc,Ms(100),origin+Ms(5400),send),"retry after failure");
        rejected=false;
        try{scheduler.readNow(0xcc,origin+Ms(5450),fail);}
        catch(const std::runtime_error&){rejected=true;}
        check(rejected&&!scheduler.due(0xcc,Ms(100),origin+Ms(5499)),"failure erased successful history");
        check(scheduler.due(0xcc,Ms(100),origin+Ms(5500)),"failure postponed next read");
        // A session reset invalidates all addresses without issuing a command.
        const auto count=sent.size();
        scheduler.reset();
        check(sent.size()==count,"reset sent command");
        for(unsigned a=0;a<256;++a)
            check(scheduler.due(std::uint8_t(a),Ms(60000),origin+Ms(5500)),"reset incomplete");
        check(scheduler.poll(0xff,Ms(100),origin+Ms(5500),send),"last address");
        std::cout<<"Register polling scheduler tests passed\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
