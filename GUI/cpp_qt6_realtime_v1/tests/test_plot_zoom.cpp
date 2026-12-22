#ifdef NDEBUG
#undef NDEBUG
#endif
#include "plot_zoom.hpp"
#include "replay_pdf_axes.hpp"
#include <cassert>
#include <cmath>
#include <limits>
using namespace xu5::plotzoom;
static bool near(double a,double b){return std::abs(a-b)<1e-10;}
static void bounded(Axis domain,Axis current){
    assert(valid(current));
    assert(current.start>=domain.start-1e-10);
    assert(current.start+current.span<=domain.start+domain.span+1e-10);
}
int main(){
    // Publication axis labels use the original extent with readable ticks.
    {
        using namespace xu5::replaypdf;
        const auto ticks=niceTicks(0,12.285757935-7.272094738,6);
        assert(ticks.step==1&&ticks.decimals==0&&ticks.values.size()==6);
        assert(ticks.values.front()==0&&ticks.values.back()==5);
        const auto volts=niceTicks(.425,1.375,4);
        assert(near(volts.step,.25)&&volts.decimals==2&&volts.values.size()==4);
        assert(near(volts.values.front(),.5)&&near(volts.values.back(),1.25));
        const auto negative=niceTicks(-.05,1.85,4);
        assert(near(negative.step,.5)&&negative.values.front()==0&&negative.values.back()==1.5);
        const auto narrowTicks=niceTicks(.90001,.90007,4);
        assert(narrowTicks.values.size()>=2&&narrowTicks.decimals>=5);
        for(double v:narrowTicks.values)assert(v>=.90001-1e-10&&v<=.90007+1e-10);
        assert(niceTicks(1,1,6).values.empty());
        assert(timeUnit(5).factor==1&&timeUnit(.02).factor==1000&&timeUnit(.00004).factor==1000000);
    }
    const Axis time{-5,5},voltage{-0.05,1.9};
    assert(wheelFactor(0,0)==1);
    assert(pinchFactor(0)==1);
    assert(near(pinchFactor(.25),.8));
    assert(near(pinchFactor(-.2),1.25));
    assert(pinchFactor(-1)==1&&pinchFactor(std::numeric_limits<double>::quiet_NaN())==1);
    assert(pinchFactor(1e6)==.2&&pinchFactor(-.999)==5.);
    assert(near(wheelFactor(120,0),0.8));
    assert(near(wheelFactor(-120,0),1.25));
    assert(wheelFactor(0,2)<1&&wheelFactor(0,-2)>1);
    assert(wheelFactor(1,0)>0.99);
    for(auto domain:{time,voltage}){
        auto v=domain;
        for(int i=0;i<10000;++i){
            v=scale(domain,v,1.25,0.17,1e-6);
            bounded(domain,v);
        }
        assert(v.start==domain.start&&v.span==domain.span);
        for(int i=0;i<10000;++i){
            v=scale(domain,v,0.8,0.71,1e-6);
            bounded(domain,v);assert(v.span>=1e-6);
        }
        for(int i=0;i<10000;++i){
            v=scale(domain,v,1.25,0.83,1e-6);
            bounded(domain,v);
        }
        assert(v.start==domain.start&&v.span==domain.span);
    }
    const auto anchored=scale(time,time,0.8,0.25,1e-9);
    assert(near(anchored.start+anchored.span*0.25,time.start+time.span*0.25));
    auto invalid=constrain(voltage,{0,std::numeric_limits<double>::infinity()},1e-6);
    assert(invalid.start==voltage.start&&invalid.span==voltage.span);
    bounded(voltage,constrain(voltage,{1e20,1e-12},1e-6));
    const Axis epoch{1e9,0.001};
    auto precise=scale(epoch,epoch,0.000001,0.5,1e-9);
    bounded(epoch,precise);assert(precise.span>=minimumSpan(epoch,1e-9));
    const auto vertical=verticalSelection(voltage,10,110,35,85);
    assert(vertical&&near(vertical->start,0.425)&&near(vertical->span,0.95));
    const auto reversed=verticalSelection(voltage,10,110,85,35);
    assert(reversed&&near(reversed->start,vertical->start)&&near(reversed->span,vertical->span));
    const auto clipped=verticalSelection(voltage,10,110,-100,200);
    assert(clipped&&near(clipped->start,voltage.start)&&near(clipped->span,voltage.span));
    assert(!verticalSelection(voltage,10,10,5,20));
    assert(!verticalSelection(voltage,10,110,45,45));
    assert(!verticalSelection(voltage,10,110,0,5));
    assert(!verticalSelection(voltage,10,110,std::numeric_limits<double>::quiet_NaN(),40));
    const Axis segment{20,60},window{35,10};
    auto next=pan(segment,window,.1,1e-9);
    assert(near(next.start,36)&&near(next.span,10));
    next=pan(segment,next,-.1,1e-9);
    assert(near(next.start,35)&&near(next.span,10));
    next=pan(segment,window,1,1e-9);
    assert(near(next.start,45)&&near(next.span,10));
    next=pan(segment,window,-100,1e-9);
    assert(near(next.start,20)&&near(next.span,10));
    next=pan(segment,window,100,1e-9);
    assert(near(next.start,70)&&near(next.span,10));
    next=pan(segment,segment,1,1e-9);
    assert(near(next.start,20)&&near(next.span,60));
    next=pan(segment,window,std::numeric_limits<double>::quiet_NaN(),1e-9);
    assert(near(next.start,35)&&near(next.span,10));
    const Axis narrow{0,1e-9};
    assert(scale(narrow,narrow,0.8,0.5,1e-6).span==narrow.span);
}
