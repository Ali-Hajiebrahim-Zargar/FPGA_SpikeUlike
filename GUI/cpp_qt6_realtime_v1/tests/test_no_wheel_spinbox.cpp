#ifdef NDEBUG
#undef NDEBUG
#endif
#include "no_wheel_spinbox.hpp"
#include <QtWidgets/QApplication>
#include <QtWidgets/QLineEdit>
#include <QtGui/QKeyEvent>
#include <cassert>

template<class Box>
void verify(Box& box){
    box.setRange(0,100);
    box.setSingleStep(1);
    box.setValue(20);
    box.show();
    box.setFocus();
    QApplication::processEvents();
    int changes=0;
    QObject::connect(&box,&Box::valueChanged,&box,[&](auto){++changes;});
    for(const int direction:{-1,1}){
        for(const bool trackpad:{false,true}){
            const auto local=QPointF(box.rect().center());
            QWheelEvent wheel(local,QPointF(box.mapToGlobal(local.toPoint())),
                trackpad?QPoint(0,direction*15):QPoint(),
                QPoint(0,direction*(trackpad?15:120)),
                Qt::NoButton,Qt::NoModifier,
                trackpad?Qt::ScrollUpdate:Qt::NoScrollPhase,false);
            QApplication::sendEvent(&box,&wheel);
            assert(box.value()==20&&changes==0);
        }
    }
    QKeyEvent up(QEvent::KeyPress,Qt::Key_Up,Qt::NoModifier);
    QApplication::sendEvent(&box,&up);
    assert(box.value()==21&&changes==1);
    box.stepDown();
    assert(box.value()==20&&changes==2);
    auto* edit=box.template findChild<QLineEdit*>();
    assert(edit);
    edit->setText("32");
    box.interpretText();
    assert(box.value()==32);
}
int main(int argc,char** argv){
    QApplication app(argc,argv);
    guitheme::NoWheelSpinBox integer;
    guitheme::NoWheelDoubleSpinBox decimal;
    verify(integer);verify(decimal);
    return 0;
}
