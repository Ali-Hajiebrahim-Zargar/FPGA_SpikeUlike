#include "full_area_checkbox.hpp"
#include "channel_toggle.hpp"
#include "gui_theme.hpp"
#include <QtWidgets/QApplication>
#include <QtGui/QMouseEvent>
#include <iostream>

int main(int argc,char** argv){
    QApplication app(argc,argv);
    guitheme::FullAreaCheckBox box("Pair 1: CH1 + CH7");
    box.resize(500,60);box.show();app.processEvents();
    int toggles=0;
    QObject::connect(&box,&QCheckBox::toggled,&box,[&](bool){++toggles;});
    auto mouse=[&](QEvent::Type type,QPoint pos){
        QMouseEvent event(type,QPointF(pos),QPointF(box.mapToGlobal(pos)),
            Qt::LeftButton,type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(&box,&event);
    };
    auto click=[&](QPoint pos){mouse(QEvent::MouseButtonPress,pos);mouse(QEvent::MouseButtonRelease,pos);};
    click({490,30});
    if(!box.isChecked()||toggles!=1){std::cerr<<"Right-hand area did not toggle once\n";return 1;}
    click({250,50});
    if(box.isChecked()||toggles!=2){std::cerr<<"Padding did not toggle once\n";return 1;}
    mouse(QEvent::MouseButtonPress,{490,30});mouse(QEvent::MouseButtonRelease,{510,30});
    if(box.isChecked()||toggles!=2){std::cerr<<"Release outside toggled\n";return 1;}
    box.setEnabled(false);click({490,30});
    if(box.isChecked()||toggles!=2){std::cerr<<"Disabled checkbox toggled\n";return 1;}
    // Channel selectors use checkable push buttons, retaining selection
    // without an indicator and allowing multiple independent selections.
    QWidget parent;
    guitheme::ChannelToggle first("Pair 1: CH1 + CH7",&parent),second("Pair 2: CH2 + CH8",&parent);
    parent.resize(500,120);first.setGeometry(0,0,500,60);second.setGeometry(0,60,500,60);
    app.setStyleSheet(guitheme::sheet(guitheme::Theme(true)));
    parent.show();app.processEvents();
    auto cardClick=[&](QPushButton& card,QPoint pos){
        for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){
            QMouseEvent event(type,QPointF(pos),QPointF(card.mapToGlobal(pos)),
                Qt::LeftButton,type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(&card,&event);
        }
    };
    cardClick(first,{490,30});cardClick(second,{490,30});
    if(!first.isChecked()||!second.isChecked()){std::cerr<<"Independent card selection failed\n";return 1;}
    cardClick(first,{250,50});
    if(first.isChecked()||!second.isChecked()){std::cerr<<"Card deselection failed\n";return 1;}
    first.setChecked(true);second.setChecked(false);
    if(!first.isChecked()||second.isChecked()){std::cerr<<"Programmatic selection failed\n";return 1;}
    first.setEnabled(false);cardClick(first,{490,30});
    if(!first.isChecked()){std::cerr<<"Disabled card changed state\n";return 1;}
    return 0;
}
