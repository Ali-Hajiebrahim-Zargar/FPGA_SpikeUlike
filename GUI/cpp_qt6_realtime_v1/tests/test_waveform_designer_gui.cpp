#ifdef NDEBUG
#undef NDEBUG
#endif
#include "waveform_designer.hpp"
#include "ddr_file_preview.hpp"
#include <cassert>
#include <thread>
using namespace xu5;
using namespace xu5gui;
template<class F> void waitFor(F ready){
    const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while(!ready()&&std::chrono::steady_clock::now()<end){
        QApplication::processEvents();std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    assert(ready());
}
int main(int argc,char** argv){
    QApplication app(argc,argv);
    std::shared_ptr<const DdrPreviewData> selected;
    WaveformDesigner designer([&](auto data){selected=std::move(data);});
    designer.resize(1000,650);designer.show();
    auto* transfer=designer.findChild<QPushButton*>("useDesignedWaveform");
    auto* mode=designer.findChild<QComboBox*>("waveformDesignMode");
    auto* expression=designer.findChild<QLineEdit*>("waveformExpression");
    auto* status=designer.findChild<QLabel*>("waveformDesignStatus");
    assert(transfer&&mode&&expression&&status);
    waitFor([&]{return transfer->isEnabled();});
    transfer->click();assert(selected&&selected->waveform.samples.size()==1000);
    const auto original=selected;
    mode->setCurrentIndex(1);expression->setText("1.9");
    assert(!transfer->isEnabled());
    // A rapid replacement cancels/discards the preceding invalid draft.
    expression->setText("0.9");
    waitFor([&]{return transfer->isEnabled();});transfer->click();
    assert(selected!=original&&selected->waveform.samples==std::vector<std::uint16_t>(1000,32768));
    assert(original->waveform.samples.front()!=selected->waveform.samples.front());
    DdrFilePreview scheduler;
    DdrFilePreview::Request request;request.designed=selected;scheduler.request(request);
    waitFor([&]{return bool(scheduler.prepared());});
    assert(scheduler.prepared().get()==&selected->waveform); // no copies/resampling
    expression->setText("sqrt(-1)");assert(!transfer->isEnabled());
    waitFor([&]{return status->text().contains("nonfinite");});
    assert(!transfer->isEnabled());
    // Replacing a design does not alter an already transferred scheduler draft.
    assert(scheduler.prepared().get()==&selected->waveform);

    auto* presets=designer.findChild<QComboBox*>("waveformPresets");assert(presets);
    assert(presets->count()==int(wd::PresetNames.size()+1));
    presets->setCurrentIndex(8); // chirp
    assert(QMetaObject::invokeMethod(presets,"activated",Qt::DirectConnection,Q_ARG(int,8)));
    assert(!transfer->isEnabled()&&mode->currentIndex()==1);
    waitFor([&]{return transfer->isEnabled();});transfer->click();
    assert(selected->waveform.samples==wd::prepare(wd::preset(7),GuiDacFullScaleV).samples);

    QTemporaryDir directory;assert(directory.isValid());
    const auto json=directory.filePath("wave.xu5wave.json");
    const auto csv=directory.filePath("wave.csv");
    for(std::size_t i=0;i<wd::PresetNames.size();++i){
        const auto definition=wd::preset(i);
        wd::saveDefinition(json,definition,GuiDacFullScaleV);
        const auto restored=wd::loadDefinition(json,GuiDacFullScaleV);
        const auto a=wd::prepare(definition,GuiDacFullScaleV),b=wd::prepare(restored,GuiDacFullScaleV);
        assert(restored.mode==definition.mode&&a.period==b.period&&a.samples==b.samples);
    }
    wd::Definition sampled;sampled.mode=wd::Mode::Sampled;
    sampled.sampled.period=161;sampled.sampled.samples={0,1,32768,65534,65535};
    wd::saveDefinition(json,sampled,GuiDacFullScaleV);
    auto restored=wd::loadDefinition(json,GuiDacFullScaleV);
    assert(restored.mode==wd::Mode::Sampled&&restored.sampled.period==sampled.sampled.period&&restored.sampled.samples==sampled.sampled.samples);
    wd::exportCsv(csv,sampled.sampled,GuiDacFullScaleV);
    bool resampled=true;
    const auto loaded=wd::importCsv(std::filesystem::u8path(csv.toUtf8().constData()),GuiDacFullScaleV,1000,resampled);
    assert(!resampled&&loaded.period==sampled.sampled.period&&loaded.samples==sampled.sampled.samples);
    auto invalid=wd::encodeDefinition(sampled,GuiDacFullScaleV);invalid["codes"]=QJsonArray{0,65536};
    bool rejected=false;try{wd::decodeDefinition(invalid,GuiDacFullScaleV);}catch(const std::invalid_argument&){rejected=true;}
    assert(rejected);
}
