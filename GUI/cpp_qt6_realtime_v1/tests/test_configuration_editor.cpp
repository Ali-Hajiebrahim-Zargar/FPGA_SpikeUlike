#include "configuration_editor.hpp"
#include "chip_display.hpp"
#include "taxel_selection.hpp"
#include <cmath>
#include <clocale>
#include <locale>
#include "config_decimal.hpp"
#include "programming_bits.hpp"
#include <chrono>
#include <iostream>
#include <algorithm>
#include <functional>

using namespace spikeulike;
static void check(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
static bool rejects(const std::function<void()>& f){try{f();}catch(const std::exception&){return true;}return false;}
namespace {
struct CommaDecimal : std::numpunct<char> {
    char do_decimal_point() const override { return ','; }
};
struct NumericLocaleGuard {
    std::locale cpp = std::locale();
    std::string c = std::setlocale(LC_NUMERIC, nullptr);
    ~NumericLocaleGuard() {
        std::locale::global(cpp);
        std::setlocale(LC_NUMERIC, c.c_str());
    }
};
void checkLocaleIndependent(const std::filesystem::path& directory,
                            const std::string& bits,
                            const boost::json::object& results) {
    NumericLocaleGuard guard;
    // Always exercise a comma-decimal C++ locale, even on minimal CI images.
    std::locale::global(std::locale(std::locale::classic(), new CommaDecimal));
    bool commaC = false;
    for (const char* name : {"it_IT.UTF-8", "it_IT.utf8", "de_DE.UTF-8",
                             "fr_FR.UTF-8", "Italian_Italy.1252", "German_Germany.1252"}) {
        if (std::setlocale(LC_NUMERIC, name) &&
            std::string(std::localeconv()->decimal_point) == ",") {
            commaC = true;
            break;
        }
    }
    if (!commaC)
        std::cout << "NOTE: comma-decimal C locale unavailable; testing C++ locale only\n";
    check(parseConfigDecimal("4.45")==4.45, "Decimal parsing depends on locale");
    check(parseConfigDecimal("2.25e-6")==2.25e-6, "Exponent parsing depends on locale");
    for (const char* bad : {"4,45", "4.45x", "", "nan", "inf"})
        check(rejects([&](){ (void)parseConfigDecimal(bad); }), "Invalid decimal accepted");
    ConfigurationEditor copy;
    copy.load(directory);
    check(copy.bits()==bits, "Programming bits depend on locale");
    check(chipdisplay::idealResults(copy)==results, "Ideal readouts depend on locale");
    check(std::abs(chipdisplay::current("4.45n")-4.45e-9)<1e-20,
          "Displayed current depends on locale");
    auto config = copy.config();
    config.global["vdda"] = "1.8";
    check(generateBitSequence(config)==bits, "String voltage parsing depends on locale");
}
}
int main(int argc,char** argv){
    try{
        using namespace taxelselection;
        auto selection=parse("1-3, 3, 25, 65-66");
        check(selection==Selection({1,2,3,25,65,66}),"Range parsing/deduplication");
        check(compact(selection)=="1-3, 25, 65-66","Range formatting");
        apply(selection,parse("2-3,66"),Mode::Remove);
        check(selection==Selection({1,25,65}),"Range removal");
        apply(selection,parse("4-5"),Mode::Add);
        check(selection==Selection({1,4,5,25,65}),"Range addition");
        apply(selection,parse("66"),Mode::Replace);
        check(selection==Selection({66}),"Range replacement");
        for(auto bad:{"","0","67","5-2","1-","1,,2","1-2-3","2,","-1","99999999999999"})
            check(rejects([&](){(void)parse(bad);}),"Invalid range accepted");
        check(argc==2,"Expected configuration directory");
        ConfigurationEditor e;e.load(std::filesystem::u8path(argv[1]));
        const auto original=e.bits();check(original==generateBitSequence(e.config()),"Initial encoding mismatch");
        check(e.layout().size()==3371 && !e.dirty(),"Invalid initial editor");
        for(std::size_t i=0;i<e.layout().size();++i)check(e.layout()[i].index==i,"Wrong metadata index");
        auto index=[&](Block b,std::size_t u,const std::string& field){
            for(const auto& r:e.layout())if(r.block==b&&r.unit==u&&r.field==field)return r.index;
            throw std::runtime_error("Missing field");
        };
        check(index(Block::Taxels,65,"AER switch")==23 && index(Block::Taxels,0,"AER switch")==2493,"Taxel order");
        check(index(Block::Paer,0,"PAER")==2532 && index(Block::Voltages,5,"Buffer")==2537 && index(Block::Biases,0,"NMOS/PMOS")==2591,"Block order");
        check(chipdisplay::displayUnitName(e.config(),Block::Buffers,22)=="buf_23","Buffer display name");
        check(chipdisplay::displayUnitName(e.config(),Block::Taxels,65)=="taxel66","Taxel display name");
        check(chipdisplay::fieldName(e.layout()[25])=="FA / Amplifier","FA display field");
        check(chipdisplay::bitLabel(e.layout()[25])=="denominator (b)_7","FA bit label");
        const auto prefix=std::string(e.config().global.at("path_prefix").as_string());
        check(chipdisplay::icPath(e.config(),e.layout()[0])==prefix+".core_iit.buf_1.bit","Buffer IC path");
        check(chipdisplay::icPath(e.config(),e.layout()[25])==prefix+".core_iit.taxel_array.taxel66.fa.fa_core.ampFA.Cdiff.bit_b_7","FA IC path");
        check(chipdisplay::icPath(e.config(),e.layout()[2536])==prefix+".core_iit.paer.bit_4","PAER IC path");
        const auto results=chipdisplay::idealResults(e);
        checkLocaleIndependent(std::filesystem::u8path(argv[1]), original, results);
        check(results.at("Taxel").as_object().size()==66 && results.at("Voltage Generator").as_object().size()==6 && results.at("Bias Generator").as_object().size()==65,"Missing ideal readouts");
        for(std::size_t i=0;i<5;++i){
            const auto key="bit_"+std::to_string(i);
            e.edit(Block::Paer,{0},key,!parameter(e.config(),Block::Paer,0,key).as_bool());
            for(std::size_t j=0;j<original.size();++j)check((original[j]!=e.bits()[j])==(j==2532+i),"PAER bit mapping");
            e.undo();check(e.bits()==original,"Undo PAER");e.redo();check(e.bits()!=original,"Redo PAER");e.undo();
        }
        check(unitCount(e.config(),Block::Buffers)==23,"Buffer instance count");
        for(std::size_t i=0;i<23;++i){
            check(index(Block::Buffers,i,"Output buffer")==i,"Buffer metadata index");
            const bool before=parameter(e.config(),Block::Buffers,i,"output_buffer_enabled").as_bool();
            e.edit(Block::Buffers,{i},"output_buffer_enabled",!before);
            for(std::size_t j=0;j<original.size();++j)check((original[j]!=e.bits()[j])==(j==i),"Independent buffer bit mapping");
            e.undo();check(e.bits()==original,"Undo buffer");
            e.redo();check(e.bits()!=original,"Redo buffer");e.undo();
        }
        check(rejects([&](){e.edit(Block::Buffers,{23},"output_buffer_enabled",true);}),"Invalid buffer index accepted");
        check(rejects([&](){e.edit(Block::Buffers,{0},"output_buffer_enabled",1);}),"Non-boolean buffer accepted");
        check(e.bits()==original,"Failed buffer edit corrupted chain");
        const auto oldGain=parameter(e.config(),Block::Taxels,0,"fa_gain").to_number<double>();
        const double newGain=oldGain==2.5?0.5:2.5;
        e.edit(Block::Taxels,{0,5,65},"fa_gain",newGain);
        for(auto i:{0u,5u,65u})check(parameter(e.config(),Block::Taxels,i,"fa_gain").to_number<double>()==newGain,"Bulk gain failed");
        for(std::size_t i=0;i<e.bits().size();++i)if(e.bits()[i]!=original[i]){
            const auto& r=e.layout()[i];check(r.block==Block::Taxels && (r.unit==0 || r.unit==5 || r.unit==65) && r.field=="FA gain","Bulk edit touched unrelated bits");
        }
        const auto edited=e.bits();
        check(rejects([&](){e.edit(Block::Taxels,{0,99},"fa_gain",1.0);}),"Invalid bulk index accepted");
        check(rejects([&](){e.edit(Block::Taxels,{0},"fa_gain",-1.0);}),"Invalid gain accepted");
        check(rejects([&](){e.edit(Block::Voltages,{0},"voltage",999.0);}),"Invalid voltage accepted");
        check(rejects([&](){e.edit(Block::Biases,{0},"current","invalid");}),"Invalid current accepted");
        check(e.bits()==edited,"Failed edit corrupted chain");
        e.edit(Block::Taxels,{0,5},"aer_enabled",true);
        check(e.bits()[index(Block::Taxels,0,"AER switch")]=='1' && e.bits()[index(Block::Taxels,5,"AER switch")]=='1',"Enable polarity");
        e.edit(Block::Voltages,{0},"voltage",0.5);
        const auto voltage=chipdisplay::idealResults(e).at("Voltage Generator").as_object().at("vb_dc").as_object().at("Ideal voltage (V)").to_number<double>();
        check(std::abs(voltage-0.5)<=1.8/255.0,"Decoded voltage mismatch");
        e.edit(Block::Biases,{0},"current","70p");
        e.edit(Block::Biases,{0},"type","p");
        e.edit(Block::Buffers,{0},"output_buffers_enabled",false);
        check(std::all_of(e.bits().begin(),e.bits().begin()+23,[](char b){return b=='0';}),"Shared buffers");
        e.edit(Block::Buffers,{0,22},"output_buffer_enabled",true);
        check(e.bits().substr(0,23)=="10000000000000000000001","Mixed buffer state");
        auto invalid=e.config();invalid.global["output_buffer_bits"]=boost::json::array{true};
        check(rejects([&](){(void)generateBitSequence(invalid);}),"Invalid buffer array accepted");
        auto dir=std::filesystem::temp_directory_path()/("spikeulike_editor_"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        e.save(dir);
        try{
            ConfigurationEditor copy;copy.load(dir);check(copy.bits()==e.bits(),"Saved chain mismatch");
            check(rejects([&](){e.save(dir);}),"Overwrote existing directory");
        }catch(...){std::filesystem::remove_all(dir);throw;}
        std::filesystem::remove_all(dir);
        e.reset();check(e.bits()==original && !e.dirty(),"Reset mismatch");e.undo();check(e.dirty(),"Reset not undoable");
        auto packet=xu5::buildCommand(xu5::SPIKE,0,xu5::packProgrammingBits(e.bits()));check(packet.size()==427,"Packet size");
        std::cout<<"PASS: metadata, PAER, atomic bulk edits, validation, undo/redo, save/reload, packet\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
