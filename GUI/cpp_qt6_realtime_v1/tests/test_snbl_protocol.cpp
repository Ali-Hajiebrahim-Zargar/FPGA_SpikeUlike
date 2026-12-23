#include "snbl_protocol.hpp"
#include <iostream>
using namespace xu5;
#define CHECK(x) do { if(!(x)){std::cerr<<"FAIL line "<<__LINE__<<"\n";return 1;} }while(false)
int main(){
    auto c=snblCommand(0x33,SnblOp::Pins,0x12345678);
    CHECK((c==Bytes{1,0x33,10,4,1,0x12,0x34,0x56,0x78}));
    Frame f;CHECK(parseDatagram(c.data(),c.size(),f)&&f.kind==Kind::CommandEcho);
    CHECK(snblCommand(0,SnblOp::PinMap,1,{0x0a,0x98,0x76,0x54,0x32,0x10,0x76,0x54,0x32,0x10,0,0,0}).size()==22);
    try{snblCommand(0,SnblOp::Arm,1,{2});return 1;}catch(const std::invalid_argument&){}
    try{snblCommand(0,SnblOp::Manual,1,{3});return 1;}catch(const std::invalid_argument&){}
    try{snblCommand(0,SnblOp::PinMap,1,Bytes(13,0));return 1;}catch(const std::invalid_argument&){}
    Bytes event{4,5};put64(event,100);event.insert(event.end(),{10,16,0x50,0x81,1,66,0});put32(event,1);put64(event,115);
    CHECK(parseDatagram(event.data(),event.size(),f));auto e=decodeSnblEvent(f);
    CHECK(e&&e->address==1&&e->taxel==66&&e->polarity==1&&e->start==100&&e->end==115&&e->epoch==1);
    CHECK(!sharedClockObservation(f));
    SnblInbox box;box.ingest(f);auto batch=box.drain();CHECK(batch.total==1&&batch.events.size()==1);
    CHECK(box.drain().events.empty());
    Bytes response{4,6};put64(response,200);response.insert(response.end(),{10,30,0x51,1,0x12,0x34,0x56,0x78,0});
    response.resize(43,0);response[19]=4;
    CHECK(parseDatagram(response.data(),response.size(),f));auto r=decodeSnblReply(f);
    CHECK(r&&r->txid==0x12345678&&r->status==0&&r->data.size()==24&&r->data[0]==4);
    box.ingest(f);CHECK(box.drain().replies.size()==1);
    f.payload.pop_back();CHECK(!decodeSnblReply(f));
    box.clear();CHECK(box.drain().generation==1);
    Bytes v3{3,0,0,0,0,0,10,0,1};CHECK(!parseDatagram(v3.data(),v3.size(),f));
    event[10]=11;CHECK(!parseDatagram(event.data(),event.size(),f));
    std::cout<<"SNBL_PROTOCOL_TEST_PASS\n";
}
