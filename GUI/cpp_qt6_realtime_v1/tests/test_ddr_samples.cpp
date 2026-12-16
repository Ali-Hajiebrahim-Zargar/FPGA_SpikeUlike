#include "ddr_samples.hpp"
#include <iostream>
#include <chrono>
using namespace xu5;
namespace {
void check(bool value,const char* text){if(!value)throw std::runtime_error(text);}
template<class F> void reject(F f){bool failed=false;try{f();}catch(const std::exception&){failed=true;}check(failed,"expected rejection");}
}
int main(){
    const auto path=std::filesystem::temp_directory_path()/("xu5-ddr-samples-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".txt");
    struct Cleanup {std::filesystem::path path;~Cleanup(){std::error_code ec;std::filesystem::remove(path,ec);}} cleanup{path};
    try{
        check(ddrPeriodForRate(10000)==10000,"10 kS/s period");
        check(ddrPeriodForRate(625000)==160,"fastest DAC period");
        reject([]{ddrPeriodForRate(625001);});reject([]{ddrPeriodForRate(0);});reject([]{ddrPeriodForRate(.001);});
        for(auto wave:{Wave::Sine,Wave::Cosine,Wave::Pulse,Wave::Triangle})
            check(generateDdrSamples(wave,125,1.2,1.8,30)==dacWaveform(wave,125,1.2,1.8,30),"legacy waveform parity");
        auto wave=generateDdrSamples(Wave::Triangle,1000,1.8,1.8,50);
        check(wave.size()==1000&&wave.front()==0&&wave[500]==65535,"long waveform");
        reject([]{generateDdrSamples(Wave::Sine,0,1,1.8,50);});
        reject([]{generateDdrSamples(Wave::Sine,1000,2,1.8,50);});
        reject([]{generateDdrSamples(Wave::Sine,10000,1,1.8,50,[]{return true;});});
        auto write=[&](const std::string& value){std::ofstream f(path);f<<value;};
        write(std::string(16382,' ')+"65535,0\n 12\t34");
        check(readDdrSamples(path)==std::vector<std::uint16_t>{65535,0,12,34},"raw code parser/block boundary");
        reject([&]{readDdrSamples(path,[]{return true;});});
        for(auto invalid:{"65536","-1","1.5","sample\n1"," , \n","9999999999999"}){
            write(invalid);reject([&]{readDdrSamples(path);});
        }
        std::cout<<"DDR waveform source tests passed\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
