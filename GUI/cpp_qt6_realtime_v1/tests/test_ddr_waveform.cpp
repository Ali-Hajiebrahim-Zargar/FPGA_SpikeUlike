#include "ddr_waveform.hpp"
#include <iostream>
#include <thread>

using namespace xu5;
namespace {
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class F> void reject(F&& f){bool rejected=false;try{f();}catch(const std::exception&){rejected=true;}check(rejected,"expected rejection");}
struct Peer {
    std::uint64_t epoch=1;
    std::vector<DdrRequest> requests;
    std::vector<std::uint16_t> uploaded;
    std::uint32_t total=0;
    Byte token=0;
    bool dropChunk=false,dropCommit=false,dropStart=false,dropStop=false,rejectBegin=false,changeSession=false;
    DdrPlayback playback{[this]{return epoch;},[this](const DdrRequest& req,std::uint64_t e){return reply(req,e);}};
    std::optional<DdrReply> reply(const DdrRequest& req,std::uint64_t e){
        check(e==epoch,"wrong session");
        requests.push_back(req);
        const auto& p=req.payload;
        const auto op=DdrOp(p[0]);
        DdrReply r; r.dac=req.dac;r.op=op;r.argument=p[1];r.token=p[2];r.ps=p[0]>=0x30;
        if(op==DdrOp::Begin){
            check(p.size()==16,"BEGIN size");
            if(rejectBegin){r.status=2;return r;}
            total=be32(p.data()+8);uploaded.clear();token=p[2];
        }else if(op==DdrOp::Chunk){
            check(p[2]==token&&p.size()<=255&&p.size()>=9,"CHUNK encoding");
            const auto offset=be32(p.data()+3);
            check(offset<=uploaded.size(),"chunk out of order");
            if(offset==uploaded.size())for(std::size_t i=7;i<p.size();i+=2)uploaded.push_back(be16(p.data()+i));
            if(dropChunk){dropChunk=false;return {};}
            if(changeSession){++epoch;return {};}
        }else if(op==DdrOp::Commit){
            check(p[2]==token&&uploaded.size()==total,"invalid commit");
            if(dropCommit)return {};
        }else if(op==DdrOp::Abort){
            check(p[2]==token,"ABORT token");total=0;uploaded.clear();
        }else if(op==DdrOp::Start){
            if(dropStart)return {};
        }else if(op==DdrOp::Stop){
            if(dropStop)return {};
            total=0;uploaded.clear();
        }else if(op==DdrOp::Query){
            r.flags=0x85;r.timestamp=0x100000001ull;
        }
        r.total=total;r.applied=std::uint32_t(uploaded.size());r.remaining=total-r.applied;
        return r;
    }
};
}
int main(){
    try{
        // CRC32("12345678") = 0x9ae0daaf, over the literal BE byte pairs.
        check(ddrCrc({0x3132,0x3334,0x3536,0x3738})==0x9ae0daaf,"CRC32 byte order");
        Frame f;f.version=V4;f.source=4;f.payload={0xb1,7,0,3,0,0,0,0};
        put32(f.payload,257);put32(f.payload,124);put32(f.payload,133);
        auto r=decodeDdrReply(f);
        check(r&&r->ps&&r->applied==124&&r->remaining==133,"PS acknowledgement decode");
        DdrRequest req{4,{0x31,3,7},248};
        DdrMailbox box;box.arm(req);box.ingest(*r); // stale cumulative ACK
        auto wrong=*r;wrong.applied=248;wrong.token=8;box.ingest(wrong);
        check(!box.wait(std::chrono::milliseconds(1)),"stale reply matched");
        box.arm(req);r->applied=248;
        std::thread worker([&]{box.ingest(*r);});
        const auto matched=box.wait(std::chrono::milliseconds(100));worker.join();
        check(matched&&matched->applied==248,"worker mailbox did not match");
        box.arm(req);box.cancel();check(!box.wait(std::chrono::milliseconds(1)),"canceled mailbox returned reply");
        f.kind=Kind::CommandEcho;check(!decodeDdrReply(f),"echo treated as ACK");
        f.kind=Kind::Telemetry;f.payload[0]=0xa0;check(!decodeDdrReply(f),"internal descriptor reply treated as commit");
        f.payload[0]=0xa2;f.payload[4]=0x85;f.timestamp=0x100000001ull;
        r=decodeDdrReply(f);check(r&&!r->ps&&r->armed()&&r->timestampValid()&&r->timestamp==f.timestamp,"PL status decode");
        f.payload[4]=0;f.timestamp=0;check(!decodeDdrReply(f),"PS control success accepted");
        f.payload[2]=2;check(decodeDdrReply(f)->ps,"PS rejection not decoded");

        std::vector<std::uint16_t> samples(257);
        for(std::size_t i=0;i<samples.size();++i)samples[i]=std::uint16_t(i*251);
        Peer p;
        reject([&]{p.playback.upload(1,0,159,samples);});
        reject([&]{p.playback.upload(1,0,10000,{});});
        reject([&]{p.playback.start(1,1);});
        check(p.requests.empty(),"invalid command sent");
        p.dropChunk=true;
        std::vector<std::uint32_t> progress;
        const auto commit=p.playback.upload(4,7,10000,samples,true,{},[&](auto received,auto total){
            check(total==samples.size(),"upload progress total");progress.push_back(received);
        });
        check(progress==std::vector<std::uint32_t>{0,124,248,257},"acknowledged progress includes retry or wrong count");
        check(p.playback.startable()==0x80000000u,"startable mask after COMMIT");
        check(commit.ps&&commit.applied==257&&p.uploaded==samples,"upload contents");
        check(commit.upload&&commit.upload->period==10000&&commit.upload->samples==257&&commit.upload->loop&&commit.upload->crc==ddrCrc(samples),"confirmed upload metadata");
        check(p.requests.size()==6,"expected BEGIN, retry, 3 chunks, COMMIT");
        const auto& begin=p.requests[0].payload;
        check(begin[1]==7&&begin[3]==1&&be32(begin.data()+4)==10000&&be32(begin.data()+8)==257&&be32(begin.data()+12)==ddrCrc(samples),"BEGIN fields");
        check(p.requests[1].payload==p.requests[2].payload&&p.requests[1].payload.size()==255,"chunk retry not identical");
        check(be32(p.requests[3].payload.data()+3)==124&&be32(p.requests[4].payload.data()+3)==248&&p.requests[4].payload.size()==25,"chunk boundaries");
        check(p.playback.reserved()==0x80000000u,"reservation mask");
        reject([&]{p.playback.legacy(0x80000000u,[]{return 1;});});
        check(p.playback.legacy(1,[]{return 1;})==1,"unrelated legacy DAC blocked");
        p.playback.start(4,128);
        check(!p.playback.startable(),"mask remains startable after START");
        reject([&]{p.playback.start(4,128);}); // no blind duplicate START
        check(p.playback.query(4,7).timestampValid(),"status query");
        p.playback.stop(4,128);
        check(!p.playback.reserved()&&!p.playback.startable(),"STOP didn't release reservation");

        Peer canceled;
        int checks=0;
        reject([&]{canceled.playback.upload(1,0,10000,samples,false,[&]{return ++checks==3;});});
        check(canceled.requests.back().payload[0]==0x33&&!canceled.playback.reserved(),"precommit cancellation did not abort");
        Peer uncertain;uncertain.dropCommit=true;
        reject([&]{uncertain.playback.upload(1,0,10000,samples);});
        check(uncertain.requests.back().payload[0]==0x32&&uncertain.playback.reserved()==1,"ambiguous COMMIT was released/aborted");
        uncertain.playback.query(1,0);
        reject([&]{uncertain.playback.start(1,1);});
        uncertain.playback.stop(1,1);
        Peer busy;busy.rejectBegin=true;
        reject([&]{busy.playback.upload(2,0,10000,samples);});
        check(busy.requests.size()==1&&busy.playback.reserved()==256,"busy BEGIN incorrectly aborted");
        Peer disconnected;disconnected.changeSession=true;
        reject([&]{disconnected.playback.upload(1,0,10000,samples);});
        check(disconnected.requests.back().payload[0]==0x31&&disconnected.playback.reserved()==1,"upload replayed after lost session");
        Peer lost;lost.playback.upload(1,0,10000,samples);lost.dropStart=true;
        reject([&]{lost.playback.start(1,1);});check(lost.requests.back().payload[0]==0x21,"unexpected retry");
        reject([&]{lost.playback.start(1,1);});
        ++lost.epoch;check(!lost.playback.startable(),"stale epoch START eligibility");lost.playback.query(1,0);reject([&]{lost.playback.start(1,1);});
        lost.dropStop=true;reject([&]{lost.playback.stop(1,1);});check(lost.playback.reserved()==1,"lost STOP released reservation");
        lost.dropStop=false;lost.playback.stop(1,1);check(!lost.playback.reserved(),"explicit STOP failed");
        Peer legacy;legacy.epoch=0;reject([&]{legacy.playback.upload(1,0,10000,samples);});
        check(legacy.requests.empty(),"legacy firmware received DDR command");
        std::cout<<"DDR waveform protocol and transaction tests passed\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
