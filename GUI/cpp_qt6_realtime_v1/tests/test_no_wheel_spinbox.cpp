#ifdef NDEBUG
#undef NDEBUG
#endif
#include "no_wheel_spinbox.hpp"
#include "frontend_numeric_locale.hpp"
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
    QLocale::setDefault(QLocale(QLocale::Italian,QLocale::Italy));
    xu5::configureFrontendNumericLocale();
    assert(QLocale().decimalPoint()==QStringLiteral("."));
    assert(QLocale().toString(10000.125,'f',3)==QStringLiteral("10000.125"));
    guitheme::NoWheelSpinBox integer;
    guitheme::NoWheelDoubleSpinBox decimal;
    verify(integer);verify(decimal);
    decimal.setRange(0.004,684931.507);
    decimal.setDecimals(3);
    decimal.setKeyboardTracking(false);
    decimal.setValue(10000);
    auto* edit=decimal.findChild<QLineEdit*>();
    assert(edit&&decimal.text()==QStringLiteral("10000.000"));
    edit->setText(QStringLiteral("50000.125"));
    assert(decimal.hasAcceptableInput());
    decimal.interpretText();
    assert(decimal.value()==50000.125);
    return 0;
}
