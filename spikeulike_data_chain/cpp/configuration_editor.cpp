#include "configuration_editor.hpp"
#include "config_decimal.hpp"
#include <algorithm>
#include <cmath>
#include <cctype>
#include <utility>
#include <fstream>
#include <regex>
#include <set>
#include <stdexcept>

namespace spikeulike {
namespace {
namespace json = boost::json;
void require(bool condition, const char* text) {
    if (!condition) throw std::invalid_argument(text);
}
bool boolean(const json::value& value) {
    if (value.is_bool()) return value.as_bool();
    auto s = value.is_string() ? std::string(value.as_string()) : json::serialize(value);
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c){ return char(std::tolower(c)); });
    if (s=="true" || s=="1") return true;
    if (s=="false" || s=="0") return false;
    throw std::invalid_argument("Invalid boolean");
}
bool globalFlag(const Configuration& c, const char* key, bool fallback) {
    const auto* v=c.global.if_contains(key);
    return v ? boolean(*v) : fallback;
}
double numeric(const json::value& v) {
    if(v.is_number()) return v.to_number<double>();
    auto s=std::string(v.as_string());
    return parseConfigDecimal(s);
}
double supply(const Configuration& c) {
    const auto* v=c.global.if_contains("vdda");
    return v ? numeric(*v) : 1.8;
}
json::array outputBuffers(const Configuration& c) {
    if(const auto* v=c.global.if_contains("output_buffer_bits")) return v->as_array();
    json::array bits;
    for(int i=0;i<23;++i) bits.push_back(globalFlag(c,"output_buffers_enabled",true));
    return bits;
}
json::array paer(const Configuration& c) {
    if(const auto* v=c.global.if_contains("paer_bits")) return v->as_array();
    json::array bits;
    for(int i=0;i<5;++i) bits.push_back(globalFlag(c,"paer_enabled",true));
    return bits;
}
std::size_t paerIndex(const std::string& key) {
    require(key.size()==5 && key.substr(0,4)=="bit_" && key[4]>='0' && key[4]<='4',"Unknown PAER bit");
    return std::size_t(key[4]-'0');
}
struct TaxelField { const char* circuit; const char* key; bool inverted; };
TaxelField taxelField(const std::string& key) {
    if(key=="fa_gain") return {"FA","gain",false};
    if(key=="sa_gain") return {"SA","gain",false};
    if(key=="fa_enabled") return {"FA","disable",true};
    if(key=="sa_enabled") return {"SA","disable",true};
    if(key=="aer_enabled") return {"SNBL","disable",true};
    if(key=="ace_enabled") return {"ACE","disable",true};
    if(key=="pseudo_enabled") return {"PSEUDO","disable",true};
    if(key=="sa_sweep_up") return {"SA","sweep_direction_up",false};
    throw std::invalid_argument("Unknown taxel parameter");
}
const json::array& rows(const Configuration& c,Block block) {
    switch(block) {
        case Block::Taxels: return c.taxels;
        case Block::Voltages: return c.voltages;
        case Block::Biases: return c.biases;
        default: throw std::invalid_argument("Not an array block");
    }
}
bool equal(const Configuration& a,const Configuration& b) {
    return a.global==b.global && a.taxels==b.taxels && a.voltages==b.voltages && a.biases==b.biases;
}
void assign(Configuration& c,Block block,std::size_t unit,const std::string& key,const json::value& value) {
    // Check the field and index before updating a candidate.
    (void)parameter(c,block,unit,key);
    auto boolValue=[&](){require(value.is_bool(),"Expected boolean");return value.as_bool();};
    auto numberValue=[&](){require(value.is_number(),"Expected numeric value");double n=numeric(value);require(std::isfinite(n),"Expected finite value");return n;};
    switch(block) {
    case Block::Buffers: {
        const bool enabled=boolValue();
        if(key=="output_buffers_enabled") {
            c.global["output_buffers_enabled"]=enabled;
            c.global.erase("output_buffer_bits");
        } else {
            auto bits=outputBuffers(c);
            if(bits.at(unit).as_bool()==enabled) break;
            bits.at(unit)=enabled;
            c.global["output_buffer_bits"]=std::move(bits);
            c.global.erase("output_buffers_enabled");
        }
        break;
    }
    case Block::SaPad: c.global["sa_direct_pad"]=boolValue(); break;
    case Block::Paer: {
        auto bits=paer(c); bits.at(paerIndex(key))=boolValue();
        c.global["paer_bits"]=std::move(bits); c.global.erase("paer_enabled"); break;
    }
    case Block::Taxels: {
        const auto f=taxelField(key);
        auto& circuit=c.taxels.at(unit).as_object().at(f.circuit).as_object();
        if(key=="fa_gain" || key=="sa_gain") {
            double n=numberValue(); require(n>0,"Gain must be positive"); circuit[f.key]=n;
        } else circuit[f.key]=(boolValue()!=f.inverted);
        break;
    }
    case Block::Voltages:
        if(key=="voltage") {double n=numberValue(); require(n>=0 && n<=supply(c),"Voltage outside supply range"); c.voltages.at(unit).as_object()[key]=n;}
        else c.voltages.at(unit).as_object()[key]=boolValue();
        break;
    case Block::Biases:
        require(value.is_string(),"Expected text");
        if(key=="current") {
            static const std::regex syntax(R"((?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?[fpnum])");
            const auto s=std::string(value.as_string());
            require(std::regex_match(s,syntax),"Use nonnegative SI current, e.g. 70p or 2.5n");
        } else require(value.as_string()=="n" || value.as_string()=="p","Expected NMOS or PMOS");
        c.biases.at(unit).as_object()[key]=value;
        break;
    }
}
void write(const std::filesystem::path& path,const json::value& value) {
    std::ofstream out(path);
    out << json::serialize(value) << '\n';
    out.close();
    if(!out) throw std::runtime_error("Cannot write configuration file: "+path.string());
}
} // namespace

std::size_t unitCount(const Configuration& c,Block block) {
    if(block==Block::Buffers) return 23;
    if(block==Block::Taxels || block==Block::Voltages || block==Block::Biases) return rows(c,block).size();
    return 1;
}
std::string unitName(const Configuration& c,Block block,std::size_t unit) {
    require(unit<unitCount(c,block),"Unknown circuit instance");
    switch(block) {
        case Block::Buffers: return "buf_"+std::to_string(unit+1);
        case Block::SaPad: return "SA direct pad";
        case Block::Paer: return "PAER encoder";
        default: return std::string(rows(c,block).at(unit).as_object().at("name").as_string());
    }
}
json::value parameter(const Configuration& c,Block block,std::size_t unit,const std::string& key) {
    require(unit<unitCount(c,block),"Unknown circuit instance");
    switch(block) {
    case Block::Buffers:
        if(key=="output_buffer_enabled") return outputBuffers(c).at(unit).as_bool();
        require(key=="output_buffers_enabled","Unknown buffer parameter");
        {
            const auto bits=outputBuffers(c);
            return std::all_of(bits.begin(),bits.end(),[](const auto& v){return v.as_bool();});
        }
    case Block::SaPad:
        require(key=="sa_direct_pad","Unknown SA pad parameter"); return globalFlag(c,"sa_direct_pad",false);
    case Block::Paer: return paer(c).at(paerIndex(key)).as_bool();
    case Block::Taxels: {
        const auto f=taxelField(key);
        const auto& v=c.taxels.at(unit).as_object().at(f.circuit).as_object().at(f.key);
        if(key=="fa_gain" || key=="sa_gain") return numeric(v);
        return boolean(v)!=f.inverted;
    }
    case Block::Voltages:
        require(key=="voltage" || key=="buffer","Unknown voltage parameter");
        if(key=="voltage") return numeric(c.voltages.at(unit).as_object().at(key));
        return boolean(c.voltages.at(unit).as_object().at(key));
    case Block::Biases:
        require(key=="current" || key=="type","Unknown bias parameter");
        return c.biases.at(unit).as_object().at(key);
    }
    throw std::invalid_argument("Unknown block");
}
std::vector<BitRecord> inspectLayout(const Configuration& c) {
    std::vector<BitRecord> result;
    auto add=[&](Block b,std::size_t u,const std::string& field,const std::string& label){
        result.push_back({result.size(),b,u,field,label});
    };
    auto range=[&](Block b,std::size_t u,const std::string& field,int count){
        for(int i=0;i<count;++i) add(b,u,field,"bit_"+std::to_string(i));
    };
    for(int i=0;i<23;++i) add(Block::Buffers,std::size_t(i),"Output buffer","buf_"+std::to_string(i+1));
    for(std::size_t t=c.taxels.size();t>0;--t) {
        auto u=t-1;
        add(Block::Taxels,u,"AER switch","Enable");
        add(Block::Taxels,u,"FA","Enable");
        for(const auto* amp:{"FA gain","SA gain"})
            for(int i=7;i>=0;--i) {
                add(Block::Taxels,u,amp,"b_"+std::to_string(i));
                add(Block::Taxels,u,amp,"a_"+std::to_string(i));
            }
        add(Block::Taxels,u,"SA","Enable");
        add(Block::Taxels,u,"SA sweep","Polarity");
        add(Block::Taxels,u,"Pseudo-resistor","Enable");
        add(Block::Taxels,u,"ACE","Enable");
    }
    add(Block::SaPad,0,"SA direct pad","Control");
    range(Block::Paer,0,"PAER",5);
    for(std::size_t v=c.voltages.size();v>0;--v) {
        add(Block::Voltages,v-1,"Buffer","Enable");
        range(Block::Voltages,v-1,"Voltage ladder",8);
    }
    for(std::size_t i=0;i<c.biases.size();++i) {
        add(Block::Biases,i,"NMOS/PMOS","Type");
        range(Block::Biases,i,"Current fraction",8);
        range(Block::Biases,i,"Master current",3);
    }
    require(result.size()==3371,"Unexpected inspector layout");
    return result;
}

ConfigurationEditor::Snapshot ConfigurationEditor::encode(Configuration config) {
    auto bits=generateBitSequence(config);
    return {std::move(config),std::move(bits)};
}
void ConfigurationEditor::load(const std::filesystem::path& directory) {
    load(Configuration::load(directory));
}
void ConfigurationEditor::load(Configuration config) {
    auto snapshot=encode(std::move(config));
    auto layout=inspectLayout(snapshot.config);
    original_=snapshot; current_=std::move(snapshot); layout_=std::move(layout);
    undo_.clear(); redo_.clear();
}
void ConfigurationEditor::reload() {
    if(ready()) load(original_.value().config);
}
void ConfigurationEditor::commit(Configuration candidate) {
    if(equal(config(),candidate)) return;
    auto next=encode(std::move(candidate));
    undo_.push_back(current_.value());
    if(undo_.size()>50) undo_.erase(undo_.begin());
    redo_.clear(); current_=std::move(next);
}
void ConfigurationEditor::edit(Block block,const std::vector<std::size_t>& units,
                               const std::string& key,const json::value& value) {
    require(!units.empty(),"Select at least one instance");
    require(std::set<std::size_t>(units.begin(),units.end()).size()==units.size(),"Duplicate instance");
    auto candidate=config();
    for(auto unit:units) assign(candidate,block,unit,key,value);
    commit(std::move(candidate));
}
bool ConfigurationEditor::dirty() const {
    return ready() && !equal(original_.value().config,config());
}
void ConfigurationEditor::reset() { if(ready()) commit(original_.value().config); }
void ConfigurationEditor::undo() {
    if(!canUndo()) return;
    redo_.push_back(current_.value()); current_=std::move(undo_.back()); undo_.pop_back();
}
void ConfigurationEditor::redo() {
    if(!canRedo()) return;
    undo_.push_back(current_.value()); current_=std::move(redo_.back()); redo_.pop_back();
}
void ConfigurationEditor::save(const std::filesystem::path& directory) const {
    const auto& c=config();
    if(!std::filesystem::create_directory(directory))
        throw std::runtime_error("Choose a new configuration directory (existing directories are not overwritten)");
    try {
        write(directory/"global.json",c.global); write(directory/"taxels.json",c.taxels);
        write(directory/"voltages.json",c.voltages); write(directory/"biases.json",c.biases);
    } catch(...) {
        std::error_code ec;
        std::filesystem::remove_all(directory,ec);
        throw;
    }
}
} // namespace spikeulike
