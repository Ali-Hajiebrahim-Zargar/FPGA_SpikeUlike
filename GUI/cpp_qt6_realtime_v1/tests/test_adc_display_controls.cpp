#ifdef NDEBUG
#undef NDEBUG
#endif
#include "adc_display_controls.hpp"
#include <QtWidgets/QApplication>
#include <array>
#include <cassert>
using namespace xu5;
int main(int argc,char** argv){
    QApplication app(argc,argv);
    std::array<AdcDisplaySettings,12> settings{};
    AdcDisplayControls ch1,ch7,detached,selected;
    ch1.setSettings(settings[0]);ch7.setSettings(settings[6]);detached.setSettings(settings[0]);
    assert(ch1.settings().seconds()==5&&ch1.settings().displayRate()==100);
    assert(!ch1.settings().autoY&&!ch7.settings().autoY);
    assert(!ch1.settings().sampleDots&&!ch7.settings().sampleDots);
    assert(ch7.settings().seconds()==5&&ch7.settings().displayRate()==100);
    int changes=0;
    auto bind=[&](AdcDisplayControls& control,AdcDisplayControls& peer){
        auto* source=&control;auto* destination=&peer;
        control.onSettingsChange(&control,[&,source,destination](){
            ++changes;settings[0]=source->settings();destination->setSettings(settings[0]);
        });
    };
    bind(ch1,detached);bind(detached,ch1);
    ch1.duration->setValue(20);ch1.rate->setValue(50);
    assert(changes==2&&detached.settings().seconds()==20&&detached.settings().displayRate()==50);
    assert(ch7.settings().seconds()==5&&ch7.settings().displayRate()==100);
    detached.rate->setValue(250);detached.autoY->setChecked(true);
    assert(changes==4&&ch1.settings().displayRate()==250&&ch1.settings().autoY);
    selected.setSettings(settings[0]);assert(selected.settings().seconds()==20&&selected.settings().displayRate()==250);
    selected.setSettings(settings[6]);assert(selected.settings().seconds()==5&&selected.settings().displayRate()==100);
    AdcDisplayControls reopened;reopened.setSettings(settings[0]);
    assert(reopened.settings().seconds()==20&&reopened.settings().displayRate()==250);
    detached.pause->setChecked(true);assert(!ch1.pause->isChecked()&&changes==4);
    ch1.autoRate->setChecked(true);assert(detached.settings().displayRate()==0&&!detached.rate->isEnabled());
    assert(detached.pause->isChecked()&&changes==5);
    ch1.method->setCurrentIndex(3);
    assert(changes==6&&ch1.settings().reduction()==DisplayReduction::Raw);
    assert(detached.settings().reduction()==DisplayReduction::Raw);
    assert(!ch1.rate->isEnabled()&&!ch1.autoRate->isEnabled());
    assert(!detached.rate->isEnabled()&&!detached.autoRate->isEnabled());
    assert(ch7.settings().reduction()==DisplayReduction::MinMax&&ch7.rate->isEnabled());
    reopened.setSettings(settings[0]);
    assert(reopened.settings().reduction()==DisplayReduction::Raw&&!reopened.autoRate->isEnabled());
    ch1.method->setCurrentIndex(1);
    assert(changes==7&&detached.autoRate->isEnabled()&&detached.autoRate->isChecked()&&!detached.rate->isEnabled());
    ch1.autoRate->setChecked(false);
    assert(changes==8&&detached.rate->isEnabled()&&detached.settings().displayRate()==250);
    ch1.method->setCurrentIndex(3);
    assert(changes==9&&!ch1.rate->isEnabled()&&!ch1.autoRate->isEnabled());
    ch1.method->setCurrentIndex(2);
    assert(changes==10&&ch1.rate->isEnabled()&&ch1.settings().displayRate()==250);
    // Toggling sample dots from a reduced view selects Raw and updates peers
    // exactly once. Deselecting dots leaves the user's Raw view intact.
    ch1.sampleDots->setChecked(true);
    assert(changes==11&&ch1.settings().sampleDots&&detached.settings().sampleDots);
    assert(ch1.settings().reduction()==DisplayReduction::Raw&&!detached.rate->isEnabled());
    assert(!ch7.settings().sampleDots&&detached.pause->isChecked());
    detached.sampleDots->setChecked(false);
    assert(changes==12&&!ch1.settings().sampleDots&&ch1.settings().reduction()==DisplayReduction::Raw);
    detached.sampleDots->setChecked(true);
    assert(changes==13&&ch1.settings().sampleDots);
    ch1.method->setCurrentIndex(2);
    assert(changes==14&&!ch1.settings().sampleDots&&!detached.settings().sampleDots);
    // Compact Recording toolbar reuses the same settings and signals.
    AdcDisplayControls compact(nullptr,true);
    compact.setSettings(ch1.settings());
    assert(compact.settings().reduction()==DisplayReduction::Decimate&&compact.settings().displayRate()==250);
    auto* accessory=new QLabel("Columns / Fit");compact.addCompactAccessory(accessory);
    auto* flow=compact.layout();assert(flow->hasHeightForWidth()&&flow->count()==5);
    const int narrow=flow->minimumSize().width()+10;
    const int wide=flow->sizeHint().width()+10;
    assert(flow->heightForWidth(narrow)>flow->heightForWidth(wide));
    int compactChanges=0;
    compact.onSettingsChange(&compact,[&](){++compactChanges;});
    compact.method->setCurrentIndex(3);
    assert(compactChanges==1&&!compact.rate->isEnabled()&&!compact.autoRate->isEnabled());
    compact.sampleDots->setChecked(true);
    assert(compactChanges==2&&compact.settings().sampleDots);
    compact.method->setCurrentIndex(1);
    assert(compactChanges==3&&!compact.settings().sampleDots);
    return 0;
}
