#pragma once
#include <charconv>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>

namespace taxelselection {
using Selection = std::set<std::size_t>;
enum class Mode { Replace, Add, Remove };
inline std::string_view trim(std::string_view s){
    const auto first=s.find_first_not_of(" \t\r\n");
    if(first==s.npos)return {};
    return s.substr(first,s.find_last_not_of(" \t\r\n")-first+1);
}
inline unsigned number(std::string_view s,unsigned limit){
    s=trim(s);unsigned n=0;
    if(s.empty())throw std::invalid_argument("Enter taxel numbers from 1 to 66.");
    const auto r=std::from_chars(s.data(),s.data()+s.size(),n);
    if(r.ec!=std::errc()||r.ptr!=s.data()+s.size()||n<1||n>limit)
        throw std::invalid_argument("Enter taxel numbers from 1 to 66.");
    return n;
}
// Returns one-based displayed numbers, not configuration array indices.
inline Selection parse(std::string_view text,unsigned limit=66){
    Selection result;
    while(true){
        const auto comma=text.find(',');
        const auto part=trim(text.substr(0,comma));
        const auto dash=part.find('-');
        const auto first=number(part.substr(0,dash),limit);
        const auto last=dash==part.npos?first:number(part.substr(dash+1),limit);
        if(first>last)throw std::invalid_argument("Use ascending ranges, e.g. 1-10.");
        for(unsigned i=first;i<=last;++i)result.insert(i);
        if(comma==text.npos)return result;
        text.remove_prefix(comma+1);
    }
}
inline void apply(Selection& selected,const Selection& incoming,Mode mode){
    if(mode==Mode::Replace)selected=incoming;
    else if(mode==Mode::Add)selected.insert(incoming.begin(),incoming.end());
    else for(auto id:incoming)selected.erase(id);
}
inline std::string compact(const Selection& values){
    std::string out;
    for(auto it=values.begin();it!=values.end();){
        const auto first=*it;auto last=first;++it;
        while(it!=values.end()&&*it==last+1){last=*it;++it;}
        if(!out.empty())out+=", ";
        out+=std::to_string(first);
        if(first!=last)out+="-"+std::to_string(last);
    }
    return out;
}
} // namespace taxelselection
