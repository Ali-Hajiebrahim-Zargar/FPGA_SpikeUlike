#pragma once
#include "protocol.hpp"
#include "aer_signals.hpp"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <random>
#include <algorithm>
namespace xu5 {
// Synthetic test stimulus, not a physical model. ADC1 + optional AER, V3, 10 ns FPGA ticks,
// 2 kHz/channel, 2.5 V conversion scale, 12 seconds inclusive.
inline void writeReplayDemo(const std::filesystem::path& path,bool includeAer=true){
    std::ofstream out(path,std::ios::binary|std::ios::trunc);
    if(!out)throw std::runtime_error("Cannot create demo recording");
    out.write("XU5SIG1\0",8);
    auto put64=[](Bytes& b,std::uint64_t v){put32(b,std::uint32_t(v>>32));put32(b,std::uint32_t(v));};
    std::mt19937 rng(20261210);
    std::uniform_real_distribution<double> noise(-.002,.002);
    std::normal_distribution<double> gaussian(0,.015);
    constexpr double pi=3.14159265358979323846;
    Bytes b;b.reserve(28);Byte eventSeq=0;
    auto spike=[&](std::uint32_t i,int taxel,AerCircuit circuit){
        b.clear();put64(b,1800000000000000000ULL+std::uint64_t(i)*500000);
        put64(b,10000);put32(b,std::uint32_t(0x100000000ULL-100000000ULL+std::uint64_t(i)*50000));
        b.insert(b.end(),{eventSeq++,V3,Byte(HPU),Byte(0)});
        put32(b,std::uint32_t(aerAddress(taxel,circuit)));
        out.write(reinterpret_cast<const char*>(b.data()),b.size());
    };
    for(std::uint32_t i=0;i<=24000;++i){
        const double t=double(i)/2000;
        double dc=.9;
        if(i%2000<400){if(t>=3&&t<6)dc=.15;else if(t>=6&&t<9)dc=.85;}
        const std::array<double,12> volts{{
            .9+.55*std::sin(10*pi*t),.9+.55*std::cos(10*pi*t),
            t<2?.25:t<7?1.25:.55,.2+1.4*std::fmod(t,2.)/2.,.9,dc+noise(rng),
            .25+1.1*(1-std::exp(-std::fmod(t,1.)/.15)),.65+.15*std::sin(4*pi*t),
            i==10500?1.75:.35,.8+gaussian(rng),.2+1.3*(i%100)/100.,i%200<10?1.6:.2}};
        for(Byte ch=1;ch<=12;++ch){
            if(ch==8&&i>=16000&&i<17000)continue;
            b.clear();put64(b,1800000000000000000ULL+std::uint64_t(i)*500000);
            put64(b,10000);put32(b,std::uint32_t(0x100000000ULL-100000000ULL+std::uint64_t(i)*50000));
            b.insert(b.end(),{Byte(i),V3,Byte(5),ch});
            put32(b,std::uint32_t(std::clamp(std::lround(volts[ch-1]*4096/2.5),0L,4095L)));
            out.write(reinterpret_cast<const char*>(b.data()),b.size());
        }
        if(!includeAer)continue;
        // Interleave HPU raw event words with ADC samples in receive-time order.
        if(i>0&&i%100==0)spike(i,1,AerCircuit::SA);
        if(i<24000){
            const auto phase=i%400;
            if(phase<=12&&phase%4==0)spike(i,1,AerCircuit::FAEbb);
            if(phase>=200&&phase<=212&&phase%4==0)spike(i,1,AerCircuit::FAFlood);
            const auto period=i<8000?400u:i<16000?100u:25u;
            if(i%period==0)spike(i,2,AerCircuit::SA);
            if(i>=16000&&i<17000)spike(i,1,AerCircuit::ACELow);
        }
    }
    out.close();if(!out)throw std::runtime_error("Demo recording write failed");
}
}
