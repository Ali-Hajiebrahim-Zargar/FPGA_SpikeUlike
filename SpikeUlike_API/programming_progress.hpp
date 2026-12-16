#pragma once
#include "programming_status.hpp"
#include "phase1_monitor.hpp"
#include <array>

namespace xu5 {
enum class ProgrammingObservation { Unknown, Preparing, Waiting, LatchObserved, MarkerMatched, MarkerFailed, Ambiguous, Unverified, PreparationFailed };

// Snapshot of one request and the current hardware monitor, not a simultaneous FPGA capture.
struct ProgrammingProgress {
    ProgrammingObservation observation=ProgrammingObservation::Unknown;
    ProgrammingStatus transport;
    Phase1HardwareMonitor monitor;
    bool requestBusy=false; // fresh BUSY readback after transmission
    bool requestLatchHigh=false; // fresh LATCH high while BUSY
    bool requestLatchObserved=false; // new completed latch, not merely pin level
};
enum class ProgrammingStep { Pending, Running, Complete, Failed, Unverified };
struct ProgrammingPresentation {
    std::array<ProgrammingStep,5> steps{};
    const char* title="Idle";
    const char* detail="No programming request.";
    ProgrammingStep outcome=ProgrammingStep::Pending;
    bool inProgress=false;
};
inline ProgrammingPresentation presentProgramming(const ProgrammingProgress& p){
    using O=ProgrammingObservation;using T=ProgrammingPhase;using S=ProgrammingStep;
    ProgrammingPresentation v;
    const auto phase=p.transport.phase;
    const auto observation=p.observation;
    if(observation==O::Unknown)return v;
    if(observation==O::Preparing){
        v.steps[0]=S::Running;v.title="Preparing";v.detail="Obtaining a fresh idle programmer baseline.";
        v.outcome=S::Running;v.inProgress=true;return v;
    }
    if(observation==O::PreparationFailed){
        v.steps[0]=S::Failed;v.title="Preparation failed";v.detail="Programming packet not transmitted. Check the connection and programmer state.";
        v.outcome=S::Failed;return v;
    }
    v.steps[0]=S::Complete;
    if(phase==T::EchoReceived)v.steps[1]=S::Complete;
    else if(phase==T::Queued||phase==T::Sent)v.steps[1]=S::Running;
    else if(phase==T::Failed||phase==T::TimedOut)v.steps[1]=S::Failed;
    else v.steps[1]=S::Unverified;
    const bool latched=p.requestLatchObserved||observation==O::LatchObserved||
        observation==O::MarkerMatched||observation==O::MarkerFailed;
    if(latched){v.steps[2]=S::Complete;v.steps[3]=S::Complete;}
    if(observation==O::MarkerMatched){
        v.steps.fill(S::Complete);v.title="Verified";v.detail="New latch and marker 0xC5 confirmed. Not a full bitstream readback.";
        v.outcome=S::Complete;return v;
    }
    if(observation==O::MarkerFailed){
        v.steps[4]=S::Failed;v.title="Verification failed";v.detail="New latch observed, but marker or error checks failed.";
        v.outcome=S::Failed;return v;
    }
    if(observation==O::Ambiguous){
        v.steps[2]=S::Unverified;v.steps[3]=S::Unverified;v.steps[4]=S::Unverified;
        v.title="Ambiguous latch";v.detail="Latch counter changed unexpectedly. Completion cannot be attributed to this request.";
        v.outcome=S::Unverified;return v;
    }
    if(observation==O::Unverified){
        if(phase==T::Queued||phase==T::Sent){
            v.title=phase==T::Queued?"Queued":"Sending bits";
            v.detail="Waiting for matching packet echo; hardware completion not verified.";
            v.outcome=S::Running;v.inProgress=true;return v;
        }
        if(!latched){v.steps[2]=S::Unverified;v.steps[3]=S::Unverified;}
        v.steps[4]=S::Unverified;
        v.title=phase==T::Failed?"Transmission failed":phase==T::TimedOut?"Echo timeout":"Unverified";
        v.detail="Hardware completion not confirmed. Inspect diagnostics before retrying.";
        v.outcome=phase==T::Failed||phase==T::TimedOut?S::Failed:S::Unverified;return v;
    }
    v.outcome=S::Running;v.inProgress=true;
    if(latched){
        v.steps[4]=S::Running;v.title="Verifying marker";v.detail="New latch observed; waiting for a valid marker and completion status.";
    }else if(p.requestLatchHigh){
        v.steps[2]=S::Running;v.steps[3]=S::Running;v.title="Latch high";v.detail="LATCH is high while programmer is busy; awaiting completed latch count.";
    }else if(p.requestBusy){
        v.steps[2]=S::Running;v.title="Programming";v.detail="Fresh programmer BUSY flag observed; waiting for completed latch.";
    }else if(phase==T::EchoReceived){
        v.steps[2]=S::Running;v.title="Awaiting hardware";v.detail="Packet echo received; waiting for a new completed latch.";
    }else{
        v.title=phase==T::Queued?"Queued":"Sending bits";v.detail="Waiting for matching packet echo.";
    }
    return v;
}
} // namespace xu5
