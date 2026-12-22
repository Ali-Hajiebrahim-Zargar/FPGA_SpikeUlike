#ifdef NDEBUG
#undef NDEBUG
#endif
#include "waveform_presets.hpp"
#include <iomanip>
#include "ddr_preview.hpp"
#include <cassert>
using namespace xu5;
using namespace xu5::waveformdesign;
template<class F> void reject(F f){
    bool failed=false;try{f();}catch(const std::exception&){failed=true;}assert(failed);
}
static bool near(double a,double b){return std::abs(a-b)<1e-10;}
int main(){
    Expression sine("0.9 + 0.6*sin(2*pi*2*t)");
    assert(near(sine(0),.9)&&near(sine(.125),1.5)&&near(sine(.375),.3));
    assert(Expression("-2^2 + 2^3^2")(0)==508);
    assert(Expression("max(1, min(2, 3)) + mod(5,2) + abs(-1)")(0)==4);
    assert(near(Expression("1e-3 + .5 + sqrt(4) + log(e)")(0),3.501));
    for(auto invalid:{"", "t=1", "system(1)", "2t", "1e", "sin()", "min(1)", "1..2","t+","(t"})
        reject([&]{Expression e(invalid);});
    reject([]{Expression e(std::string(40,'(')+"t"+std::string(40,')'));});
    reject([]{Expression e(std::string(513,'1'));});
    reject([]{Expression e("0/0");e(0);});
    reject([]{Expression e("min(sqrt(-1), 0)");e(0);});

    std::vector<Point> points{{0,0},{.5,1.8},{1,0}};
    assert(!insertPoint(points,.5,.9,1.8));
    assert(insertPoint(points,.25,2.1,1.8)&&points[1].voltage==1.8);
    movePoint(points,1,.9,-1,1.8);assert(points[1].phase<points[2].phase&&points[1].voltage==0);
    movePoint(points,0,.4,.4,1.8);assert(points[0].phase==0&&points[0].voltage==.4);
    assert(!removePoint(points,0)&&!removePoint(points,points.size()-1)&&removePoint(points,1));
    points={{0,0},{.5,1.8},{1,0}};
    const auto linear=generate(1,4,1.8,points,Interpolation::Linear,{});
    assert(linear.period==25000000&&linear.samples==std::vector<std::uint16_t>({0,32768,65535,32768}));
    const auto step=generate(1,4,1.8,points,Interpolation::Step,{});
    assert(step.samples==std::vector<std::uint16_t>({0,0,65535,65535}));
    const auto analytic=generate(1,4,1.8,{},Interpolation::Linear,std::string("0.9+0.9*sin(2*pi*t)"));
    assert(analytic.samples==std::vector<std::uint16_t>({32768,65535,32768,0}));
    assert(timing(.123,1234).count==152);
    auto quantized=generate(.123,1234,1.8,{},Interpolation::Linear,std::string("0.9"));
    const DdrPreviewData preview(std::move(quantized));
    assert(preview.waveform.period==ddrPeriodForRate(1234)&&preview.waveform.samples.size()==152);
    reject([&]{generate(1,4,1.8,{},Interpolation::Linear,std::string("1.9"));});
    reject([&]{generate(1,4,1.8,{},Interpolation::Linear,std::string("-0.01"));});
    reject([&]{generate(1,4,1.8,{},Interpolation::Linear,std::string("1/t"));});
    reject([&]{generate(1,4,1.8,{{0,0},{.5,2},{1,0}},Interpolation::Linear,{});});
    reject([&]{generate(1,4,1.8,{{0,0},{.5,1},{.5,0},{1,0}},Interpolation::Linear,{});});
    reject([]{timing(0,1000);});reject([]{timing(1,625001);});reject([]{timing(2,625000);});
    reject([]{timing(.001,1);});
    reject([&]{generate(1,1000,1.8,points,Interpolation::Linear,{},[]{return true;});});

    for(std::size_t i=0;i<PresetNames.size();++i){
        auto def=preset(i);const auto generated=prepare(def,1.8);
        assert(generated.period==100000&&generated.samples.size()==1000);
        const auto bounds=std::minmax_element(generated.samples.begin(),generated.samples.end());
        assert(*bounds.first>=10922&&*bounds.second<=54613);
        assert(prepare(preset(i),1.8).samples==generated.samples);
    }
    reject([]{preset(PresetNames.size());});
    const auto path=std::filesystem::temp_directory_path()/
        ("xu5_designer_"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".csv");
    const auto write=[&](const std::string& rows){std::ofstream f(path);f<<"time_s,voltage_v\n"<<rows;};
    bool resampled=false;
    write("0,0\n0.001,0.9\n0.002,1.8\n");
    auto imported=importCsv(path,1.8,500,resampled);
    assert(!resampled&&imported.period==100000&&imported.samples==std::vector<std::uint16_t>({0,32768,65535}));
    write("0,0\n0.001,0.9\n0.003,1.8\n");
    imported=importCsv(path,1.8,1000,resampled);
    assert(resampled&&imported.samples==std::vector<std::uint16_t>({0,32768,49151,65535}));
    reject([&]{readTimestampedDdrSamples(path,1.8,100000,{},nullptr,2);});
    write("0,0\n0.001,0.9\n0.002,1.8\n");
    reject([&]{readTimestampedDdrSamples(path,1.8,{}, {},nullptr,2);});
    for(auto invalid:{"0,0\n0,1\n","0,0\n1,2\n","0.1,0\n0.2,1\n","0,0\n100000,1\n"})
        {write(invalid);reject([&]{importCsv(path,1.8,1000,resampled);});}
    for(std::uint32_t period:{160u,161u,100000u,4294967295u}){
        const std::vector<std::uint16_t> codes{0,1,32768,65534,65535};
        {std::ofstream f(path);f<<"time_s,voltage_v\n"<<std::setprecision(17);
            for(std::size_t i=0;i<codes.size();++i)
                f<<double(i)*period/DdrDacClockHz<<','<<codes[i]*1.8/65535.<<'\n';}
        const auto result=importCsv(path,1.8,1000,resampled);
        assert(!resampled&&result.period==period&&result.samples==codes);
    }
    std::filesystem::remove(path);
}
