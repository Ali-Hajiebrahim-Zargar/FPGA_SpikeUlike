#include "programming_progress.hpp"
#include <iostream>
#include <stdexcept>
using namespace xu5;
using O=ProgrammingObservation;
using T=ProgrammingPhase;
using S=ProgrammingStep;
void check(bool yes,const char* message){if(!yes)throw std::runtime_error(message);}
int main(){
    ProgrammingProgress p;
    auto view=[&](){return presentProgramming(p);};
    check(view().outcome==S::Pending&&!view().inProgress,"Idle");
    p.transport.phase=T::EchoReceived;
    p.observation=O::Preparing;
    check(view().steps[0]==S::Running&&view().steps[1]==S::Pending,"Preparation must ignore old echo");
    p.observation=O::Waiting;p.transport.phase=T::Sent;
    check(view().steps[1]==S::Running&&view().steps[3]==S::Pending,"Sending");
    p.transport.phase=T::EchoReceived;
    check(view().steps[1]==S::Complete&&view().steps[2]==S::Running&&view().steps[4]==S::Pending,"Echo does not verify programming");
    p.requestBusy=true;
    check(view().inProgress&&view().steps[2]==S::Running,"Busy");
    p.requestLatchHigh=true;
    check(view().steps[3]==S::Running&&view().steps[4]==S::Pending,"Latch pin does not confirm completed latch");
    p.requestLatchHigh=false;p.requestBusy=false;p.requestLatchObserved=true;p.observation=O::LatchObserved;
    check(view().steps[3]==S::Complete&&view().steps[4]==S::Running,"Latch observed");
    p.observation=O::MarkerMatched;
    check(view().outcome==S::Complete&&!view().inProgress&&view().steps[4]==S::Complete,"Verified");
    p.observation=O::MarkerFailed;
    check(view().outcome==S::Failed&&view().steps[4]==S::Failed,"Marker failed");
    p.observation=O::Ambiguous;
    check(view().outcome==S::Unverified&&view().steps[3]==S::Unverified,"Ambiguous counter");
    p.observation=O::Unverified;
    check(view().steps[3]==S::Complete&&view().steps[4]==S::Unverified,"Latch but no marker");
    p.requestLatchObserved=false;
    check(view().outcome==S::Unverified&&view().steps[3]==S::Unverified,"Legacy echo only");
    p.transport.phase=T::Sent;
    check(view().inProgress&&view().outcome==S::Running,"Legacy waiting for echo");
    p.transport.phase=T::TimedOut;
    check(view().outcome==S::Failed&&!view().inProgress,"Echo timeout");
    p.observation=O::PreparationFailed;
    check(view().steps[0]==S::Failed&&view().steps[1]==S::Pending,"Preparation failure");
    std::cout<<"PROGRAMMING_PROGRESS_TEST_PASS\n";
}
