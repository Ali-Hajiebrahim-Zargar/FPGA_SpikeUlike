#pragma once
// Display-only metadata and ideal electrical readouts; never used to encode.
#include "configuration_editor.hpp"
#include "config_decimal.hpp"
#include <algorithm>
#include <array>
#include <vector>
#include <utility>
namespace chipdisplay {
namespace json=boost::json;
using spikeulike::Block;
using spikeulike::ConfigurationEditor;
inline std::string str(const json::value& v){return std::string(v.as_string());}
inline std::string displayUnitName(const spikeulike::Configuration& c,Block b,std::size_t u){
    if(b==Block::Paer)return "PAER";
    if(b==Block::SaPad)return "SA pad";
    if(b==Block::Buffers)return "buf_"+std::to_string(u+1);
    return spikeulike::unitName(c,b,u);
}
inline std::size_t count(const spikeulike::Configuration& c,Block b){return b==Block::Buffers?23:spikeulike::unitCount(c,b);}
inline std::string fieldName(const spikeulike::BitRecord& r){
    if(r.block==Block::Taxels){
        if(r.field=="AER switch")return "AER Switch";
        if(r.field=="FA")return "FA / Circuit Disable";
        if(r.field=="SA")return "SA / Circuit Disable";
        if(r.field=="FA gain")return "FA / Amplifier";
        if(r.field=="SA gain")return "SA / Amplifier";
        if(r.field=="SA sweep")return "SA / Bit Polarity";
        if(r.field=="Pseudo-resistor")return "Pseudo-Resistor Enable";
        if(r.field=="ACE")return "ACE Enable";
    }
    if(r.block==Block::Buffers)return "Buffer Bit";
    if(r.block==Block::Paer)return "PAER bits";
    if(r.block==Block::SaPad)return "SA Pad Connection Bit";
    if(r.block==Block::Voltages)return r.field=="Buffer"?"Buffers":"Voltage Ladder";
    if(r.block==Block::Biases)return std::string(r.unit==0?"Drive Block / ":"Biases Block / ")+r.field;
    return r.field;
}
inline std::string bitLabel(const spikeulike::BitRecord& r){
    if(r.block==Block::Buffers)return "Enable";
    if(r.block==Block::Taxels && (r.field=="FA gain"||r.field=="SA gain"))
        return std::string(r.label[0]=='b'?"denominator (b)":"numerator (a)")+r.label.substr(1);
    if(r.block==Block::Taxels && (r.field=="FA"||r.field=="SA"))return "Control";
    if(r.block==Block::Biases && r.field=="NMOS/PMOS")return "Type";
    return r.label;
}
inline double number(const json::value& v){return v.is_number()?v.to_number<double>():spikeulike::parseConfigDecimal(str(v));}
inline double supply(const spikeulike::Configuration& c,const char* key){auto* v=c.global.if_contains(key);return v?number(*v):1.8;}
inline unsigned lsb(const std::string& bits,std::size_t start,int n){
    unsigned code=0;for(int i=0;i<n;++i)if(bits.at(start+i)=='1')code|=1u<<i;return code;
}
inline double current(const std::string& s){
    const std::string units="fpnum"; const std::array<double,5> factors{1e-15,1e-12,1e-9,1e-6,1e-3};
    return spikeulike::parseConfigDecimal(s.substr(0,s.size()-1), "Invalid current")*factors.at(units.find(s.back()));
}
inline json::object idealResults(const ConfigurationEditor& model){
    const auto& c=model.config();const auto& bits=model.bits();
    std::array<double,8> caps{1,1,2,4,8,16,32,64};
    if(auto* v=c.global.if_contains("capacitances_array"))for(std::size_t i=0;i<8;++i)caps[i]=number(v->as_array().at(i));
    auto ratio=[&](std::size_t start)->json::value{
        double a=0,b=0;for(int i=0;i<8;++i){if(bits.at(start+2*i)=='1')b+=caps[7-i];if(bits.at(start+2*i+1)=='1')a+=caps[7-i];}
        return b?json::value(a/b):json::value(nullptr);
    };
    std::vector<std::pair<double,std::string>> masters;
    const json::array defaults{"70p","550p","4.45n","35n","0.28u","2.25u"};
    auto* v=c.global.if_contains("master_currents");
    for(const auto& m:v?v->as_array():defaults){auto s=str(m);masters.emplace_back(current(s),s);}
    std::sort(masters.begin(),masters.end());
    json::object taxels,voltages,biases;
    for(const auto& r:model.layout()){
        if(r.block==Block::Taxels && r.field=="AER switch"){
            taxels[displayUnitName(c,r.block,r.unit)]=json::object{{"Ideal FA gain",ratio(r.index+2)},{"Ideal SA gain",ratio(r.index+18)}};
        }else if(r.block==Block::Voltages && r.field=="Buffer"){
            unsigned code=lsb(bits,r.index+1,8);
            for(int shift:{1,2,4})code^=(code<<shift)&255u;
            voltages[displayUnitName(c,r.block,r.unit)]=json::object{{"Ideal voltage (V)",supply(c,"vdda")*code/255.0},{"DAC code",code}};
        }else if(r.block==Block::Biases && r.field=="NMOS/PMOS"){
            const unsigned fraction=lsb(bits,r.index+1,8),master=lsb(bits,r.index+9,3);
            if(master<masters.size())biases[displayUnitName(c,r.block,r.unit)]=json::object{{"Master current",masters[master].second},{"Ideal current (A)",masters[master].first*fraction/256.0},{"Current fraction",fraction}};
        }
    }
    return {{"Taxel",std::move(taxels)},{"Voltage Generator",std::move(voltages)},{"Bias Generator",std::move(biases)}};
}

inline std::string icPath(const spikeulike::Configuration& c,const spikeulike::BitRecord& r) {
    auto text=[](const json::object& o,const char* key,std::string fallback={}){
        const auto* v=o.if_contains(key);return v&&v->is_string()?str(*v):fallback;
    };
    auto prefix=text(c.global,"path_prefix","chip.core");
    while(!prefix.empty()&&prefix.back()=='.')prefix.pop_back();
    const auto core=(prefix.empty()?"":prefix+".")+"core_iit";
    const auto bias=(prefix.empty()?"":prefix+".")+"bias_generator";
    const auto* pathsValue=c.global.if_contains("ic_paths");
    const json::object paths=pathsValue&&pathsValue->is_object()?pathsValue->as_object():json::object{};
    switch(r.block){
    case Block::Buffers:return core+".buf_"+std::to_string(r.index+1)+".bit";
    case Block::SaPad:return text(paths,"sa_direct_pad");
    case Block::Paer:return core+".paer.bit_"+std::to_string(r.index-2532);
    case Block::Biases:return (r.unit==0?bias+".bit_drive":bias+".comb_bit_param_"+std::to_string(r.unit)+".bit_bias")+"_"+std::to_string((r.index-2591)%12);
    case Block::Voltages:{
        const auto* v=paths.if_contains("voltages");
        const auto name=displayUnitName(c,r.block,r.unit);
        auto base=v&&v->is_object()?text(v->as_object(),name.c_str()):std::string{};
        if(base.empty())return {};
        const auto local=(r.index-2537)%9;
        return base+(local==0?".buf.bit":".bit_"+std::to_string(local-1));
    }
    case Block::Taxels:{
        const auto base=core+".taxel_array."+displayUnitName(c,r.block,r.unit);
        if(r.field=="AER switch")return base+".aer_switch.bit_aer_switch";
        if(r.field=="FA")return base+".fa.fa_arb.fa_reset.bit_fa";
        if(r.field=="FA gain")return base+".fa.fa_core.ampFA.Cdiff.bit_"+r.label;
        if(r.field=="SA gain")return base+".sa.ampSA.Cdiff.bit_"+r.label;
        if(r.field=="SA")return base+".sa.bit_sa";
        if(r.field=="SA sweep")return base+".sa.bit_polarity";
        if(r.field=="Pseudo-resistor")return base+".bit_pr";
        if(r.field=="ACE")return base+".bit_ace";
        return {};
    }
    }
    return {};
}
} // namespace chipdisplay
