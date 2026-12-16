#ifdef NDEBUG
#undef NDEBUG
#endif
#include "replay_timeline.hpp"
#include "replay_controls.hpp"
#include <QtWidgets/QPushButton>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QVBoxLayout>
#include <QtWidgets/QApplication>
#include <cassert>
#include <array>
#include <cmath>
using namespace xu5;
int main(int argc,char** argv){
    QApplication app(argc,argv);
    ReplayTimeline bar;bar.resize(1028,78);bar.show();app.processEvents();
    bar.setDuration(100);bar.setSelection(20,40);bar.setSeekEnabled(true);
    int edits=0,finished=0,windowEdits=0,windowFinished=0;
    bar.onRangeChanged([&](double,double){++edits;});
    bar.onRangeFinished([&](){++finished;});
    bar.onWindowChanged([&](double,double){++windowEdits;});
    bar.onWindowFinished([&](){++windowFinished;});
    auto near=[](double a,double b){return std::abs(a-b)<1e-8;};
    auto mouse=[&](QEvent::Type type,QPointF pos){
        const auto button=type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton;
        const auto buttons=type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton;
        QMouseEvent e(type,pos,QPointF(bar.mapToGlobal(pos.toPoint())),button,buttons,Qt::NoModifier);
        QApplication::sendEvent(&bar,&e);
    };
    auto drag=[&](double a,double b,int y=19){
        mouse(QEvent::MouseButtonPress,{a,double(y)});
        mouse(QEvent::MouseMove,{b,double(y)});
        mouse(QEvent::MouseButtonRelease,{b,double(y)});
    };
    // 14 px margin and 1000 px track: 10 px per second.
    drag(214,114);assert(near(bar.start(),10)&&near(bar.end(),40)&&finished==1);
    drag(414,514);assert(near(bar.start(),10)&&near(bar.end(),50)&&finished==2);
    drag(314,514);assert(near(bar.start(),30)&&near(bar.end(),70)&&finished==3);
    drag(514,1014);assert(near(bar.start(),60)&&near(bar.end(),100)&&finished==4);
    drag(814,14);assert(near(bar.start(),0)&&near(bar.end(),40)&&finished==5);
    // Lower track spans only the selected segment (0..40 s).
    // At 1000 px width, 25 px represent 1 second.
    bar.setVisibleWindow(8,18,false,10);
    drag(339,589,44);
    assert(near(bar.viewStart(),18)&&near(bar.viewEnd(),28)&&windowFinished==1);
    assert(near(bar.start(),0)&&near(bar.end(),40)&&finished==5);
    // Resize either window edge, without changing the segment.
    drag(464,389,44);assert(near(bar.viewStart(),15)&&near(bar.viewEnd(),28));
    drag(714,814,44);assert(near(bar.viewStart(),15)&&near(bar.viewEnd(),32));
    // Translate at a boundary; keep the window duration.
    drag(514,1014,44);assert(near(bar.viewStart(),23)&&near(bar.viewEnd(),40));
    // Clicking outside the window jumps without changing its duration.
    drag(114,114,44);assert(near(bar.viewStart(),0)&&near(bar.viewEnd(),17));
    bar.setSeekEnabled(false);const int n=windowEdits;drag(214,314,44);assert(windowEdits==n);
    // Programmatic synchronization emits no user edits.
    const int oldEdits=edits,oldWindowEdits=windowEdits;
    bar.setSelection(3,8);bar.setPosition(6);bar.setVisibleWindow(4,6,false,2);
    assert(near(bar.start(),3)&&near(bar.end(),8)&&near(bar.position(),6)&&edits==oldEdits&&finished==5);
    assert(near(bar.viewStart(),4)&&near(bar.viewEnd(),6)&&windowEdits==oldWindowEdits);
    // Handles cannot cross. An empty selection can be expanded again.
    drag(44,144);assert(near(bar.start(),8)&&near(bar.end(),8)&&finished==6);
    drag(94,194);assert(near(bar.start(),8)&&near(bar.end(),18)&&finished==7);
    // Compact replay toolbar retains separate selection and navigation lanes.
    bar.setCompact(true);bar.resize(1028,54);app.processEvents();
    assert(bar.height()==54);
    bar.setSelection(20,40);bar.setSeekEnabled(true);
    const int compactFinished=finished,compactWindows=windowFinished;
    drag(214,114,10);assert(near(bar.start(),10)&&near(bar.end(),40)&&finished==compactFinished+1);
    bar.setVisibleWindow(15,21,false,6);
    drag(281,481,28);assert(near(bar.viewStart(),21)&&near(bar.viewEnd(),27)&&windowFinished==compactWindows+1);
    assert(near(bar.start(),10)&&near(bar.end(),40)&&finished==compactFinished+1);
    // Playback preserves duration, even when the initial window includes
    // blank history before the segment. Lower lane shows its intersection.
    bar.setVisibleWindow(5,10,true,5);
    assert(near(bar.viewStart(),5)&&near(bar.viewEnd(),10));
    drag(14,214,28);assert(near(bar.viewEnd(),16)&&near(bar.viewStart(),11));
    drag(114,1014,28);assert(near(bar.viewEnd(),40)&&near(bar.viewStart(),35));
    assert(near(bar.start(),10)&&near(bar.end(),40));
    bar.setCompact(false);assert(bar.height()==78);
    // Flow controls wrap without collisions and return to one row on resize.
    QWidget panel;auto* outer=new QVBoxLayout(&panel);outer->setContentsMargins(0,0,0,0);
    auto* flow=new ReplayFlowLayout(6);outer->addLayout(flow);outer->addStretch();
    auto* one=new QPushButton("Open recording");auto* two=new QPushButton("Settings");
    auto* three=new QComboBox;three->addItems({"Inspect","Playback"});
    for(QWidget* control:std::array<QWidget*,3>{one,two,three}){
        control->setAttribute(Qt::WA_LayoutUsesWidgetRect);control->setFixedSize(100,30);flow->addWidget(control);
    }
    panel.resize(215,160);panel.show();app.processEvents();
    assert(flow->heightForWidth(215)==66);
    assert(one->geometry().right()<two->geometry().left());
    assert(three->geometry().top()>one->geometry().bottom());
    panel.resize(400,160);app.processEvents();
    assert(flow->heightForWidth(400)==30);
    assert(one->geometry().right()<two->geometry().left()&&two->geometry().right()<three->geometry().left());
    // Selection maps the same time fraction into differently sized plots.
    const QRectF origin(20,30,200,100),target(300,10,400,80);
    const auto range=replayZoomSelection(origin,target,70,170);
    assert(near(range.left(),400)&&near(range.width(),200)&&near(range.height(),80));
    assert(replayZoomSelection(origin,target,170,70)==range);
    const auto clipped=replayZoomSelection(origin,target,-100,1000);
    assert(clipped==target);
}
