#include "ddr_samples.hpp"
#include "ddr_preview.hpp"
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
        for(auto wave:{Wave::Sine,Wave::Cosine,Wave::Pulse,Wave::Triangle}){
            check(generateDdrSamples(wave,125,1.2,1.8,30)==dacWaveform(wave,125,1.2,1.8,30),"legacy waveform parity");
            const auto shifted=generateDdrSamples(wave,100,0.9,1.8,30,{},0.45);
            check(shifted==dacWaveform(wave,100,0.9,1.8,30,0.45),"offset BRAM/DDR parity");
            const auto bounds=std::minmax_element(shifted.begin(),shifted.end());
            check(*bounds.first==16384&&*bounds.second==49151,"offset waveform voltage bounds");
            check(dacWaveform(wave,100,0,1.8,30,0.9)==std::vector<std::uint16_t>(100,32768),"constant offset");
            check(dacWaveform(wave,125,1.2,1.8,30)==dacWaveform(wave,125,1.2,1.8,30,0),"zero offset compatibility");
        }
        check(dacWaveform(Wave::Triangle,4,0.2,0.3,50,0.1)[2]==65535,"decimal full-scale boundary");
        check(generateDdrSamples(Wave::Pulse,4,0,1.8,50,{},1.8)==std::vector<std::uint16_t>(4,65535),"constant full scale");
        for(double offset:{-0.1,0.61,2.0,std::numeric_limits<double>::quiet_NaN(),std::numeric_limits<double>::infinity()}){
            reject([&]{dacWaveform(Wave::Sine,100,1.2,1.8,50,offset);});
            reject([&]{generateDdrSamples(Wave::Sine,100,1.2,1.8,50,{},offset);});
        }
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
        // Timestamped voltage import: native rate, explicit resampling, and endpoint handling.
        write("\xef\xbb\xbftime_s, voltage_v\r\n0,0.45\r\n1e-3,0.9\r\n0.002,1.35\r\n");
        auto timed=readTimestampedDdrSamples(path,1.8);
        check(timed.period==100000&&timed.samples==std::vector<std::uint16_t>{16384,32768,49151},"native voltage CSV");
        write("time_s,voltage_v\n0,0\n0.002,1.8\n0.0035,0.9\n");
        reject([&]{readTimestampedDdrSamples(path,1.8);});
        timed=readTimestampedDdrSamples(path,1.8,100000);
        check(timed.period==100000&&timed.samples==std::vector<std::uint16_t>{0,32768,65535,43690,32768},"irregular linear resampling");
        timed=readTimestampedDdrSamples(path,1.8,200000);
        check(timed.samples==std::vector<std::uint16_t>{0,65535,32768},"first grid point after final timestamp");
        write("time_s,voltage_v\n0,0\n0.00033333,1.8\n0.00066666,0\n");
        timed=readTimestampedDdrSamples(path,1.8,ddrPeriodForRate(3000));
        check(timed.period==33333&&timed.samples==std::vector<std::uint16_t>{0,65535,0},"quantized FPGA grid");
        timed=readTimestampedDdrSamples(path,1.8);
        check(timed.period==33333&&timed.samples==std::vector<std::uint16_t>{0,65535,0},"native rate quantization");
        reject([&]{readTimestampedDdrSamples(path,1.8,159);});
        reject([&]{readTimestampedDdrSamples(path,0);});
        reject([&]{readTimestampedDdrSamples(path,1.8,{},[]{return true;});});
        for(auto invalid:{"time_s,voltage_v\n","time_s,voltage_v\n0,0","time_s,value\n0,0\n1,0",
                "time_s,voltage_v\n1,0\n2,0","time_s,voltage_v\n0,1\n0,0",
                "time_s,voltage_v\n0,0\n0.1,1\n0.05,0","time_s,voltage_v\n0,-0.1\n1,0",
                "time_s,voltage_v\n0,0\n1,1.81","time_s,voltage_v\n0,NaN\n1,0",
                "time_s,voltage_v\n0,0\ninf,1","time_s,voltage_v\n0,0,1\n1,0",
                "time_s,voltage_v\n0,0\n1,0junk","time_s,voltage_v\n0,0\n1000000000,1"}){
            write(invalid);reject([&]{readTimestampedDdrSamples(path,1.8,100000);});
        }
        // Source dots preserve irregular timestamps and unquantized voltage, while
        // playback dots reflect only actual FPGA samples (not the display endpoint).
        write("time_s,voltage_v\n0,0\n0.002,1.8\n0.0035,0.9\n");
        std::vector<DdrTimestampedPoint> originals;
        reject([&]{readTimestampedDdrSamples(path,1.8,{}, {},&originals);});
        timed=readTimestampedDdrSamples(path,1.8,100000,{},&originals);
        check(originals.size()==3&&originals[2].time==.0035&&originals[2].voltage==.9,
              "original points retained without duplicates from auto-rate fallback");
        check(timed.samples==readTimestampedDdrSamples(path,1.8,100000).samples,
              "marker capture does not change uploaded samples");
        DdrPreviewData marked(std::move(timed),{},std::move(originals));
        const auto sourceDots=marked.originalMarkers(0,marked.duration(),10);
        const auto gridDots=marked.playbackMarkers(0,marked.duration(),10);
        check(sourceDots.size()==3&&gridDots.size()==5&&gridDots[1].time==.001&&
              gridDots[1].code==32768&&gridDots.back().time==.004,"original and resampled marker grids");
        check(marked.originalMarkers(.003,.004,10).size()==1&&
              marked.playbackMarkers(.003,.004,10).size()==2,"marker zoom retains exact points");
        check(marked.playbackMarkers(.004,.004,10).size()==1&&
              marked.playbackMarkers(marked.duration(),marked.duration(),10).empty(),
              "inclusive sample boundaries, no synthetic endpoint");
        const auto denseGrid=marked.playbackMarkers(0,marked.duration(),4);
        const auto denseSource=marked.originalMarkers(0,marked.duration(),2);
        check(denseGrid.size()==4&&denseGrid.front().time==0&&denseGrid.back().time==.004&&
              denseSource.size()==2&&denseSource.front().time==0&&denseSource.back().time==.0035,
              "dense marker sets remain visible and bounded");
        check(marked.playbackMarkers(0,marked.duration(),1).size()==1&&
              marked.originalMarkers(0,marked.duration(),1).size()==1,"one-marker overview");
        check(marked.playbackMarkers(1,2,10).empty()&&marked.originalMarkers(1,2,10).empty()&&
              marked.playbackMarkers(1,0,10).empty()&&marked.originalMarkers(0,1,0).empty(),"empty marker windows");
        // A generated DDR cycle uses the same prepared buffer and windowed
        // inspection as file sources, including rates/counts unlike BRAM.
        const auto generatedPeriod=ddrPeriodForRate(10000);
        const auto generatedCodes=generateDdrSamples(Wave::Triangle,1000,.9,1.8,50,{},.45);
        DdrPreviewData generated({generatedPeriod,generatedCodes});
        check(std::abs(generated.duration()-.1)<1e-12&&generated.waveform.samples.size()==1000,
              "generated DDR preview uses DDR timing, not BRAM timing");
        const auto generatedDots=generated.playbackMarkers(.05,.05,10);
        check(generatedDots.size()==1&&generatedDots.front().code==49151&&
              generated.originalMarkers(0,generated.duration(),1000).empty(),
              "generated preview marks actual DAC codes");
        check(generated.waveform.samples==generatedCodes,"generated preview preserves upload buffer");
        // Reproduce a dense 6.539 s, 1000 S/s view: markers remain visible
        // over the full duration, and every dot is an actual sample.
        {
            std::vector<std::uint16_t> codes(6539);
            std::vector<DdrTimestampedPoint> input;
            input.reserve(codes.size());
            for(std::size_t i=0;i<codes.size();++i){
                codes[i]=std::uint16_t(i);
                input.push_back({double(i)*.001+(i%2?.0002:0.),double(i)*.0001});
            }
            DdrPreviewData dense({100000,codes},{},input);
            const auto playback=dense.playbackMarkers(0,dense.duration(),100);
            const auto originals=dense.originalMarkers(0,dense.duration(),100);
            check(playback.size()==100&&originals.size()==100,"wide view has both colors of markers");
            for(const auto& dot:playback){
                const auto index=std::size_t(std::llround(dot.time*1000));
                check(index<codes.size()&&dot.time==dense.time(index)&&dot.code==codes[index],
                      "overview playback marker is a real sample");
            }
            for(const auto& dot:originals){
                const auto index=std::size_t(std::llround(dot.voltage/.0001));
                check(index<input.size()&&dot.time==input[index].time&&dot.voltage==input[index].voltage,
                      "overview CSV marker is a real source point");
            }
            check(dense.playbackMarkers(1,1.01,100).size()==11&&
                  dense.originalMarkers(1,1.01,100).size()==11,"zoom shows all local samples");
        }
        // Windowed preview uses the same prepared samples and preserves rare peaks.
        std::vector<std::uint16_t> previewCodes(1024,32768);
        previewCodes[311]=65535;previewCodes[708]=0;
        DdrPreviewData preview({100000,std::move(previewCodes)});
        check(preview.originalMarkers(0,preview.duration(),2000).empty()&&
              preview.playbackMarkers(0,preview.duration(),2000).size()==1024,"raw-code markers only");
        const auto overview=preview.window(0,preview.duration(),4);
        check(overview.size()<=12&&overview.front().time==0&&overview.back().time==preview.duration(),"bounded duration preview");
        check(std::any_of(overview.begin(),overview.end(),[](auto p){return p.code==65535;})&&
              std::any_of(overview.begin(),overview.end(),[](auto p){return p.code==0;}),"preview preserves extrema");
        check(std::is_sorted(overview.begin(),overview.end(),[](auto a,auto b){return a.time<b.time;}),"preview time order");
        const auto detail=preview.window(.310,.312,100);
        check(detail.size()==3&&detail[1].code==65535&&std::abs(detail[1].time-.311)<1e-12,"zoom retrieves exact sample");
        const auto hold=preview.window(1.0235,1.024,100);
        check(hold.size()==2&&hold.back().code==32768&&hold.back().time==preview.duration(),"final sample hold");
        reject([]{DdrPreviewData p({100000,{1,2}},[]{return true;});});
        std::cout<<"DDR waveform source tests passed\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
