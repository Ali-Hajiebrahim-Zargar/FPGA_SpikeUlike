#pragma once
#include "ddr_samples.hpp"
#include <string_view>

namespace xu5::waveformdesign {
// UI editing uses normalized time; changing duration stretches the design.
struct Point {double phase,voltage;};
inline constexpr std::size_t MaxPoints=256,MaxSamples=1000000;
inline constexpr double MinSpacing=1e-6;
inline bool insertPoint(std::vector<Point>& points,double phase,double voltage,double scale){
    if(points.size()>=MaxPoints||!std::isfinite(phase)||!std::isfinite(voltage)||phase<=0||phase>=1)return false;
    auto it=std::lower_bound(points.begin(),points.end(),phase,[](const Point& p,double x){return p.phase<x;});
    if(it==points.begin()||it==points.end()||phase-(it-1)->phase<MinSpacing||it->phase-phase<MinSpacing)return false;
    points.insert(it,{phase,std::clamp(voltage,0.,scale)});return true;
}
inline void movePoint(std::vector<Point>& points,std::size_t index,double phase,double voltage,double scale){
    if(index>=points.size()||!std::isfinite(phase)||!std::isfinite(voltage))return;
    if(index>0&&index+1<points.size()){
        const double lo=points[index-1].phase+MinSpacing,hi=points[index+1].phase-MinSpacing;
        if(lo<=hi)points[index].phase=std::clamp(phase,lo,hi);
    }
    points[index].voltage=std::clamp(voltage,0.,scale);
}
inline bool removePoint(std::vector<Point>& points,std::size_t index){
    if(index==0||points.empty()||index>=points.size()-1)return false;
    points.erase(points.begin()+index);return true;
}
enum class Interpolation { Linear,Step };

// Restricted, bounded arithmetic expression compiled once per waveform.
// No scripting engine, assignments, I/O, implicit multiplication or user code.
class Expression {
    enum Op {Number,Time,Add,Sub,Mul,Div,Pow,Neg,Sin,Cos,Tan,Exp,Log,Sqrt,Abs,Floor,Ceil,Min,Max,Mod};
    struct Node {Op op;int a=-1,b=-1;double value=0;};
    std::vector<Node> nodes_;
    std::string input_;
    std::size_t at_=0;
    int root_=-1;
    [[noreturn]] void error(const std::string& message)const{
        throw std::invalid_argument("Expression at column "+std::to_string(at_+1)+": "+message);
    }
    void space(){while(at_<input_.size()&&std::isspace(static_cast<unsigned char>(input_[at_])))++at_;}
    bool take(char c){space();if(at_<input_.size()&&input_[at_]==c){++at_;return true;}return false;}
    int node(Op op,int a=-1,int b=-1,double value=0){
        if(nodes_.size()>=128)error("expression too complex");
        nodes_.push_back({op,a,b,value});return int(nodes_.size()-1);
    }
    int sum(int depth){
        int a=product(depth);
        for(;;){if(take('+'))a=node(Add,a,product(depth));else if(take('-'))a=node(Sub,a,product(depth));else return a;}
    }
    int product(int depth){
        int a=unary(depth);
        for(;;){if(take('*'))a=node(Mul,a,unary(depth));else if(take('/'))a=node(Div,a,unary(depth));else return a;}
    }
    int unary(int depth){
        if(depth>32)error("nesting too deep");
        if(take('+'))return unary(depth+1);
        if(take('-'))return node(Neg,unary(depth+1));
        const int a=primary(depth);
        if(take('^'))return node(Pow,a,unary(depth+1));
        return a;
    }
    int primary(int depth){
        if(take('(')){const int a=sum(depth+1);if(!take(')'))error("expected ')'");return a;}
        space();const auto start=at_;
        if(at_<input_.size()&&(std::isdigit(static_cast<unsigned char>(input_[at_]))||input_[at_]=='.')){
            while(at_<input_.size()&&(std::isdigit(static_cast<unsigned char>(input_[at_]))||input_[at_]=='.'))++at_;
            if(at_<input_.size()&&(input_[at_]=='e'||input_[at_]=='E')){
                ++at_;if(at_<input_.size()&&(input_[at_]=='+'||input_[at_]=='-'))++at_;
                while(at_<input_.size()&&std::isdigit(static_cast<unsigned char>(input_[at_])))++at_;
            }
            std::istringstream s(input_.substr(start,at_-start));s.imbue(std::locale::classic());
            double v=0;if(!(s>>v)||s.peek()!=std::char_traits<char>::eof()||!std::isfinite(v))error("invalid number");
            return node(Number,-1,-1,v);
        }
        while(at_<input_.size()&&std::isalpha(static_cast<unsigned char>(input_[at_])))++at_;
        const auto name=input_.substr(start,at_-start);
        if(name=="t")return node(Time);
        if(name=="pi")return node(Number,-1,-1,3.14159265358979323846);
        if(name=="e")return node(Number,-1,-1,2.71828182845904523536);
        const std::pair<std::string_view,Op> functions[]={{"sin",Sin},{"cos",Cos},{"tan",Tan},{"exp",Exp},{"log",Log},{"sqrt",Sqrt},{"abs",Abs},{"floor",Floor},{"ceil",Ceil},{"min",Min},{"max",Max},{"mod",Mod},{"pow",Pow}};
        for(const auto& f:functions)if(name==f.first){
            if(!take('('))error("expected '('");
            const int a=sum(depth+1);int b=-1;
            if(f.second==Min||f.second==Max||f.second==Mod||f.second==Pow){
                if(!take(','))error("expected second argument");
                b=sum(depth+1);
            }
            if(!take(')'))error("expected ')'");
            return node(f.second,a,b);
        }
        error(name.empty()?"expected number, t or function":"unknown name '"+name+"'");
    }
    double eval(int i,double t)const{
        const auto& n=nodes_[std::size_t(i)];
        if(n.op==Number)return n.value;
        if(n.op==Time)return t;
        const double a=eval(n.a,t),b=n.b<0?0:eval(n.b,t);double v=0;
        switch(n.op){
        case Add:v=a+b;break;case Sub:v=a-b;break;case Mul:v=a*b;break;case Div:v=a/b;break;
        case Pow:v=std::pow(a,b);break;case Neg:v=-a;break;case Sin:v=std::sin(a);break;case Cos:v=std::cos(a);break;
        case Tan:v=std::tan(a);break;case Exp:v=std::exp(a);break;case Log:v=std::log(a);break;case Sqrt:v=std::sqrt(a);break;
        case Abs:v=std::abs(a);break;case Floor:v=std::floor(a);break;case Ceil:v=std::ceil(a);break;
        case Min:v=std::min(a,b);break;case Max:v=std::max(a,b);break;case Mod:v=std::fmod(a,b);break;
        default:throw std::logic_error("Invalid expression operation");
        }
        if(!std::isfinite(v))throw std::domain_error("Expression returned a nonfinite value");
        return v;
    }
public:
    explicit Expression(std::string input):input_(std::move(input)){
        if(input_.empty()||input_.size()>512)error("enter an expression of at most 512 characters");
        root_=sum(0);space();if(at_!=input_.size())error("unexpected token");
    }
    double operator()(double t)const{return eval(root_,t);}
};
struct Timing {std::uint32_t period;std::size_t count;double step;};
inline Timing timing(double duration,double rate){
    if(!std::isfinite(duration)||duration<=0)throw std::invalid_argument("Duration must be positive");
    const auto period=ddrPeriodForRate(rate);const double step=double(period)/DdrDacClockHz;
    const auto count=std::round(duration/step);
    if(!std::isfinite(count)||count<2||count>MaxSamples)throw std::invalid_argument("Designer requires 2 to 1,000,000 samples; adjust duration or rate");
    return {period,std::size_t(count),step};
}
inline void validatePoints(const std::vector<Point>& points,double scale){
    if(points.size()<2||points.size()>MaxPoints||points.front().phase!=0||points.back().phase!=1)
        throw std::invalid_argument("Control points must begin at zero and end at the duration");
    double previous=-1;
    for(const auto& p:points){
        if(!std::isfinite(p.phase)||p.phase<=previous||!std::isfinite(p.voltage)||p.voltage<0||p.voltage>scale)
            throw std::invalid_argument("Control points must increase in time and remain inside the DAC range");
        previous=p.phase;
    }
}
inline PreparedDdrSamples generate(double duration,double rate,double scale,const std::vector<Point>& points,
                                  Interpolation interpolation,const std::optional<std::string>& formula,
                                  DdrPlayback::Cancel cancel={}){
    if(!std::isfinite(scale)||scale<=0)throw std::invalid_argument("Invalid DAC range");
    const auto grid=timing(duration,rate);std::optional<Expression> expression;
    if(formula)expression.emplace(*formula);else validatePoints(points,scale);
    PreparedDdrSamples result{grid.period,{}};result.samples.reserve(grid.count);
    std::size_t right=1;
    for(std::size_t i=0;i<grid.count;++i){
        if(i%1024==0&&cancel&&cancel())throw std::runtime_error("Generation canceled");
        const double t=double(i)*grid.step;
        double v=0;
        if(expression){
            try{v=(*expression)(t);}catch(const std::domain_error& e){throw std::invalid_argument(std::string(e.what())+" at sample "+std::to_string(i));}
        }else{
            const double phase=std::clamp(t/duration,0.,1.);
            while(right+1<points.size()&&phase>=points[right].phase)++right;
            const auto& a=points[right-1];const auto& b=points[right];
            v=interpolation==Interpolation::Step?(phase>=b.phase?b.voltage:a.voltage):
                a.voltage+(b.voltage-a.voltage)*(phase-a.phase)/(b.phase-a.phase);
        }
        // Only tolerate floating point roundoff at a voltage boundary.
        const double tolerance=scale*16*std::numeric_limits<double>::epsilon();
        if(!std::isfinite(v)||v<-tolerance||v>scale+tolerance)
            throw std::invalid_argument("Voltage outside DAC range at sample "+std::to_string(i)+" (t="+std::to_string(t)+" s)");
        result.samples.push_back(std::uint16_t(std::llround(std::clamp(v,0.,scale)/scale*65535.)));
    }
    if(cancel&&cancel())throw std::runtime_error("Generation canceled");
    return result;
}
} // namespace xu5::waveformdesign
