#pragma once
#include "capture.hpp"
#include "full_area_checkbox.hpp"
#include "no_wheel_spinbox.hpp"
#include "replay_controls.hpp"
#include <QtCore/QSignalBlocker>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QSizePolicy>
#include <QtGui/QFontMetrics>
#include <algorithm>
#include <QtWidgets/QLabel>
#include <QtWidgets/QVBoxLayout>
#include <QtWidgets/QWidget>
#include <functional>
#include <initializer_list>

namespace xu5 {
// One value per physical ADC channel, shared by every view of that channel.
// Pause and mouse zoom are intentionally local to the individual plot view.
struct AdcDisplaySettings {
    int units=2, method=0; // Seconds, Min / Max
    double duration=5.0, rate=100.0;
    bool autoRate=false, autoY=false, sampleDots=false;
    double seconds()const{return duration*(units==0?1e-3:units==1?1e-6:1.0);}
    double displayRate()const{return method==3||autoRate?0.0:rate;}
    DisplayReduction reduction()const{return method==0?DisplayReduction::MinMax:
        method==1?DisplayReduction::Average:method==3?DisplayReduction::Raw:DisplayReduction::Decimate;}
};

class AdcDisplayControls : public QWidget {
    ReplayFlowLayout* compactLayout_{};
    void updateEnabled(){
        const bool raw=method->currentIndex()==3;
        autoRate->setEnabled(!raw);
        rate->setEnabled(!raw&&!autoRate->isChecked());
    }
public:
    QComboBox *units{},*method{};
    QDoubleSpinBox *duration{},*rate{};
    QCheckBox *autoRate{},*autoY{},*pause{},*sampleDots{};
    explicit AdcDisplayControls(QWidget* parent=nullptr,bool compact=false):QWidget(parent){
        QGridLayout* layout=nullptr;
        if(compact){
            compactLayout_=new ReplayFlowLayout(7);compactLayout_->setContentsMargins(0,0,0,0);setLayout(compactLayout_);
        }else{
            layout=new QGridLayout(this);layout->setContentsMargins(3,3,3,3);
            layout->setHorizontalSpacing(9);layout->setVerticalSpacing(6);layout->setColumnStretch(3,1);
        }
        setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Fixed);
        duration=new guitheme::NoWheelDoubleSpinBox;duration->setDecimals(3);duration->setRange(0.001,10000);
        duration->setKeyboardTracking(false);
        duration->setMinimumWidth(std::max(115,duration->fontMetrics().horizontalAdvance("10000.000")+42));
        duration->setSizePolicy(QSizePolicy::Minimum,QSizePolicy::Fixed);
        units=new QComboBox;units->addItems({"ms","us","s"});
        units->setMinimumWidth(std::max(78,units->fontMetrics().horizontalAdvance("ms")+46));
        units->setSizePolicy(QSizePolicy::Minimum,QSizePolicy::Fixed);
        autoRate=new guitheme::FullAreaCheckBox("Auto rate");
        rate=new guitheme::NoWheelDoubleSpinBox;rate->setDecimals(0);rate->setRange(1,10000000);
        rate->setKeyboardTracking(false);rate->setSuffix(" S/s");
        rate->setMinimumWidth(std::max(136,rate->fontMetrics().horizontalAdvance("10000000 S/s")+42));
        rate->setSizePolicy(QSizePolicy::Minimum,QSizePolicy::Fixed);
        method=new QComboBox;method->addItems({"Min / Max","Average","Decimation","Raw"});
        method->setMinimumWidth(std::max(125,method->fontMetrics().horizontalAdvance("Decimation")+46));
        method->setToolTip("Raw displays every retained sample in the window, without reduction. Long windows or many raw plots may be CPU intensive. Evicted raw samples are not reconstructed.");
        method->setSizePolicy(QSizePolicy::Minimum,QSizePolicy::Fixed);
        autoY=new guitheme::FullAreaCheckBox("Auto Y");pause=new guitheme::FullAreaCheckBox("Pause");
        autoY->setToolTip("Fit Y to measured samples instead of the default -0.05 to 1.85 V range.");
        sampleDots=new guitheme::FullAreaCheckBox("Sample dots");
        sampleDots->setToolTip("Draw a dot at every retained received sample using its FPGA timestamp. Enables Raw mode; reduced or averaged points are not marked. Resume a paused view to load raw samples.");
        // Keep the label, value, unit/reduction and toggles in aligned columns.
        // Let the application theme control input heights and arrow padding.
        // In particular, do not force a spin box or combo box below its size hint.
        for(auto* check:{autoRate,autoY,pause,sampleDots}){
            check->setMinimumWidth(std::max(check->sizeHint().width(),
                check->fontMetrics().horizontalAdvance(check->text())+32));
            check->setSizePolicy(QSizePolicy::Minimum,QSizePolicy::Fixed);
        }
        auto* windowLabel=new QLabel("Window:");windowLabel->setBuddy(duration);
        auto* rateLabel=new QLabel("Rate:");rateLabel->setBuddy(rate);
        if(compact){
            auto group=[this](std::initializer_list<QWidget*> widgets){
                auto* w=new QWidget;auto* row=new QHBoxLayout(w);
                row->setContentsMargins(0,0,0,0);row->setSpacing(5);
                w->setSizePolicy(QSizePolicy::Minimum,QSizePolicy::Fixed);
                for(auto* item:widgets){item->setAttribute(Qt::WA_LayoutUsesWidgetRect);row->addWidget(item);}
                compactLayout_->addWidget(w);
            };
            group({windowLabel,duration,units});
            group({rateLabel,rate,autoRate});
            group({method,autoY,pause});
            group({sampleDots});
        }else{
            layout->addWidget(windowLabel,0,0);
            layout->addWidget(duration,0,1);
            layout->addWidget(units,0,2);
            auto* toggles=new QHBoxLayout;toggles->setContentsMargins(0,0,0,0);toggles->setSpacing(9);
            toggles->addWidget(autoY);toggles->addWidget(pause);toggles->addStretch();
            layout->addLayout(toggles,0,3);
            layout->addWidget(rateLabel,1,0);
            layout->addWidget(rate,1,1);
            layout->addWidget(method,1,2);
            auto* rateToggles=new QHBoxLayout;rateToggles->setContentsMargins(0,0,0,0);rateToggles->setSpacing(9);
            rateToggles->addWidget(autoRate);rateToggles->addWidget(sampleDots);rateToggles->addStretch();
            layout->addLayout(rateToggles,1,3);
        }
        connect(autoRate,&QCheckBox::toggled,this,[this](bool){updateEnabled();});
        // Mark only actual raw samples, never synthetic display bins. Each user
        // action emits one shared settings change, including the mode switch.
        connect(sampleDots,&QCheckBox::toggled,this,[this](bool on){
            if(on&&method->currentIndex()!=3){const QSignalBlocker block(method);method->setCurrentIndex(3);}
            updateEnabled();
        });
        connect(method,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this](int index){
            if(index!=3){const QSignalBlocker block(sampleDots);sampleDots->setChecked(false);}
            updateEnabled();
        });
        autoRate->setToolTip("Choose display bin count from plot width");
        rate->setToolTip("Target display bins per second; capped at 2000 bins per plot. Older history has 1 ms resolution. Min / Max may emit two points per bin.");
        pause->setToolTip("Freeze this view only; acquisition and file recording continue");
        setSettings(AdcDisplaySettings{});
    }
    // Optional compact toolbar accessories share the same wrapping layout.
    void addCompactAccessory(QWidget* widget){if(compactLayout_)compactLayout_->addWidget(widget);}
    AdcDisplaySettings settings()const{
        return {units->currentIndex(),method->currentIndex(),
                duration->value(),rate->value(),autoRate->isChecked(),autoY->isChecked(),sampleDots->isChecked()};
    }
    // Updating a peer view must not trigger a new settings change.
    void setSettings(const AdcDisplaySettings& s){
        const QSignalBlocker b(units),c(method),d(duration),e(rate),f(autoRate),g(autoY),h(sampleDots);
        units->setCurrentIndex(s.units);method->setCurrentIndex(s.method);
        duration->setValue(s.duration);rate->setValue(s.rate);autoRate->setChecked(s.autoRate);autoY->setChecked(s.autoY);
        sampleDots->setChecked(s.sampleDots&&s.method==3);
        updateEnabled();
    }
    void onSettingsChange(QObject* context,std::function<void()> changed){
        for(auto* box:{units,method})connect(box,QOverload<int>::of(&QComboBox::currentIndexChanged),context,[changed](int){changed();});
        for(auto* box:{duration,rate})connect(box,QOverload<double>::of(&QDoubleSpinBox::valueChanged),context,[changed](double){changed();});
        for(auto* box:{autoRate,autoY,sampleDots})connect(box,&QCheckBox::toggled,context,[changed](bool){changed();});
    }
};
} // namespace xu5
