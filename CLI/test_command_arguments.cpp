#include "command_arguments.hpp"
#include <iostream>
using namespace xu5cli;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class Fn> void reject(Fn fn){
    try{fn();}catch(const std::exception&){return;}
    throw std::runtime_error("Invalid arguments accepted");
}
}
int main(){
    try{
        const auto tokens=tokenize("experiment run \"my folder/recipe.json\"");
        check(tokens==Arguments{"experiment","run","my folder/recipe.json"},"quoted path");
        check(tokenize("  adc   start 'sa.mem'  ")==Arguments{"adc","start","sa.mem"},"quoted ID");
        check(tokenize("  ").empty(),"empty input");
        reject([](){tokenize("adc start '");});
        const auto masks=adcSelection({"voltage_generator.vb_dc","sa.mem","ADC1:12","sa.mem"});
        check(masks[0]==0x820&&masks[2]==0x080&&masks[1]==0&&masks[3]==0,"named signals");
        check(xu5::adcPairsForChannels(masks[0])==0x20,"shared physical pair");
        check(adcSelection({"1","6"})[0]==0x020,"numeric channel");
        reject([](){adcSelection({"voltage_generator.vb_dc","unknown"});});
        reject([](){adcSelection({"ADC5:6"});});
        reject([](){adcSelection({"ADC1:0"});});
        reject([](){adcSelection({"1","13"});});
        reject([](){adcSelection({});});
        reject([](){number("-1",65535);});
        check(number("0x48",255)==0x48,"hex address");
        std::cout<<"CLI argument tests passed\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
