#pragma once
#include <QtCore/QEvent>
#include <QtCore/QVariantAnimation>
#include <QtGui/QKeyEvent>
#include <QtGui/QMouseEvent>
#include <QtGui/QPainter>
#include <QtWidgets/QAbstractButton>
#include <QtWidgets/QTabBar>
#include <QtWidgets/QWidget>

// A transient, non-interactive child overlay. No layout or style repolish,
// and no delay to the actual clicked() signal or hardware command.
namespace guitheme {
class ClickFlash final:public QWidget {
    qreal amount_=1;
protected:
    void paintEvent(QPaintEvent*)override{
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        const bool dark=palette().color(QPalette::Window).lightness()<128;
        QColor fill(dark?"#b5d8ff":"#367ee0");
        fill.setAlphaF(0.20*amount_);
        QColor edge(dark?"#a8d1ff":"#2469c8");
        edge.setAlphaF(0.85*amount_);
        p.setBrush(fill);p.setPen(QPen(edge,2));
        p.drawRoundedRect(QRectF(rect()).adjusted(1.5,1.5,-1.5,-1.5),6,6);
    }
public:
    ClickFlash(QWidget* parent,const QRect& area):QWidget(parent){
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
        setAttribute(Qt::WA_TranslucentBackground);
        setFocusPolicy(Qt::NoFocus);setGeometry(area);
        auto* animation=new QVariantAnimation(this);
        animation->setDuration(240);animation->setStartValue(1.0);animation->setEndValue(0.0);
        animation->setEasingCurve(QEasingCurve::OutCubic);
        connect(animation,&QVariantAnimation::valueChanged,this,[this](const QVariant& v){amount_=v.toReal();update();});
        connect(animation,&QVariantAnimation::finished,this,&QObject::deleteLater);
        show();raise();animation->start();
    }
};
class ButtonFeedback final:public QObject {
public:
    explicit ButtonFeedback(QObject* parent):QObject(parent){}
protected:
    bool eventFilter(QObject* object,QEvent* event)override{
        auto* button=qobject_cast<QAbstractButton*>(object);
        auto* tabs=qobject_cast<QTabBar*>(object);
        if(!button&&!tabs)return false;
        auto* widget=button?static_cast<QWidget*>(button):static_cast<QWidget*>(tabs);
        if(!widget->isEnabled()||!widget->isVisible())return false;
        QRect area=widget->rect();
        if(event->type()==QEvent::MouseButtonPress||event->type()==QEvent::MouseButtonRelease){
            auto* mouse=static_cast<QMouseEvent*>(event);
            if(mouse->button()!=Qt::LeftButton||!area.contains(mouse->position().toPoint()))return false;
            if(tabs){
                const int index=tabs->tabAt(mouse->position().toPoint());
                if(index<0||!tabs->isTabEnabled(index))return false;
                area=tabs->tabRect(index);
            }else if(event->type()==QEvent::MouseButtonRelease&&!button->isDown())return false;
        }else if(event->type()==QEvent::KeyPress&&button){
            auto* key=static_cast<QKeyEvent*>(event);
            if(key->isAutoRepeat()||(key->key()!=Qt::Key_Space&&key->key()!=Qt::Key_Return&&key->key()!=Qt::Key_Enter))return false;
        }else if(event->type()!=QEvent::Shortcut||!button)return false;
        // Repeated clicks restart the pulse rather than accumulating overlays.
        for(auto* child:widget->children())if(auto* flash=dynamic_cast<ClickFlash*>(child))delete flash;
        new ClickFlash(widget,area);
        return false;
    }
};
}
