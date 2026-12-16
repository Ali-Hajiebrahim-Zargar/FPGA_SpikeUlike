#pragma once
#include "adc_signals.hpp"
#include <cctype>
#include <string>
#include <vector>

namespace xu5cli {
using Arguments=std::vector<std::string>;
using ChannelMasks=std::array<std::uint16_t,4>;

inline unsigned number(const std::string& value,unsigned max){
    if(value.empty()||!std::isdigit(static_cast<unsigned char>(value.front())))
        throw std::invalid_argument("Invalid number: "+value);
    std::size_t end=0;const auto n=std::stoul(value,&end,0);
    if(end!=value.size()||n>max)throw std::invalid_argument("Invalid number: "+value);
    return unsigned(n);
}
// Quotes preserve paths containing spaces. No expansion, evaluation or shell commands.
inline Arguments tokenize(const std::string& line){
    Arguments out;std::string word;char quote=0;bool started=false;
    for(char c:line){
        if(quote){
            if(c==quote)quote=0;else word+=c;
        }else if(c=='\''||c=='"'){quote=c;started=true;}
        else if(std::isspace(static_cast<unsigned char>(c))){
            if(started){out.push_back(word);word.clear();started=false;}
        }else{word+=c;started=true;}
    }
    if(quote)throw std::invalid_argument("Unterminated quoted argument");
    if(started)out.push_back(word);
    return out;
}
inline void addChannel(ChannelMasks& masks,int adc,int channel){
    if(adc<1||adc>4||channel<1||channel>12)
        throw std::invalid_argument("Expected ADC 1..4 and channel 1..12");
    masks[adc-1]|=std::uint16_t(1u<<(channel-1));
}
// Canonical IDs, ADCn:ch, or a single numeric ADC CHANNEL pair.
// Validate the whole selection before issuing any hardware commands.
inline ChannelMasks adcSelection(const Arguments& args){
    if(args.empty())throw std::invalid_argument("Specify at least one ADC signal ID or ADC CHANNEL");
    ChannelMasks masks{};
    if(args.size()==2&&!args[0].empty()&&std::isdigit(static_cast<unsigned char>(args[0].front()))){
        addChannel(masks,int(number(args[0],4)),int(number(args[1],12)));
        return masks;
    }
    for(const auto& token:args){
        if(const auto* s=xu5::findAdcSignal(token)){addChannel(masks,s->adc,s->channel);continue;}
        if(token.rfind("ADC",0)==0){
            const auto colon=token.find(':',3);
            if(colon!=std::string::npos){
                addChannel(masks,int(number(token.substr(3,colon-3),4)),int(number(token.substr(colon+1),12)));
                continue;
            }
        }
        throw std::invalid_argument("Unknown ADC signal ID: "+token+" (use adc signals)");
    }
    return masks;
}
} // namespace xu5cli
