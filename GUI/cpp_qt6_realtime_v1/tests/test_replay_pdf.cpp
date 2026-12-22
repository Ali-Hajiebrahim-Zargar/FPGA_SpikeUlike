#ifdef NDEBUG
#undef NDEBUG
#endif
#include "replay_plot_renderer.hpp"
#include "replay_demo.hpp"
#include <QtCore/QFile>
#include <QtCore/QTemporaryDir>
#include <QtGui/QGuiApplication>
#include <QtGui/QImage>
#include <cassert>
#include <future>
using namespace xu5;
using namespace xu5gui;

class TestRenderer : public ReplayPlotRenderer {
public:
    void configure(int layout){
        layout_=layout;autoY_=true;scales_.fill(1.8);
        manualY_[5]=plotzoom::Axis{.1,.9};
        cursorA_=1.25;cursorB_=1.75;
    }
    using ReplayPlotRenderer::drawPdfPlots;
    using ReplayPlotRenderer::pdfHeight;
    using ReplayPlotRenderer::pdfTraceColor;
    void setPreview(const std::vector<ReplayChannelPreview>* preview){
        data_=preview;a_=1.;b_=2.;
    }
};
static QByteArray readFile(const QString& path){
    QFile file(path);assert(file.open(QIODevice::ReadOnly));return file.readAll();
}

int main(int argc,char** argv){
    QGuiApplication app(argc,argv);
    QTemporaryDir directory;assert(directory.isValid());
    const auto recording=directory.filePath("demo.xu5sig");
    writeReplayDemo(std::filesystem::u8path(recording.toUtf8().constData()));
    const SignalReplay replay(std::filesystem::u8path(recording.toUtf8().constData()));
    const int aer=replayAerTrack(aerAddress(1,AerCircuit::SA));
    const auto original=replay.previewTracks({5,6,8,9,11,12,aer},1.,2.,8000);
    assert(original.size()==7&&original.front().waveform.count>0);
    assert(original.back().waveform.count>0&&original.back().waveform.start==1.);
    for(const auto& track:original)
        assert(track.waveform.start==1.&&track.waveform.end==2.);

    TestRenderer renderer;
    renderer.configure(0);renderer.setPreview(&original);
    // The extracted on-screen renderer remains usable on a normal paint device.
    QImage image(800,800,QImage::Format_RGB32);image.fill(Qt::black);
    {QPainter painter(&image);renderer.drawPlots(painter,image.size(),false);}
    assert(image.pixelColor(0,0)==QColor(Qt::white));

    const auto file=directory.filePath("plots.pdf");
    const auto snapshot=renderer.pdfSnapshot(true,false);
    const auto pages=std::async(std::launch::async,[&](){
        return snapshot.writePdf(file,{1.,2.},original);
    }).get();
    assert(pages==2); // compact pages with at most four analog rows
    const auto pdf=readFile(file);
    assert(pdf.startsWith("%PDF-")&&pdf.contains("%%EOF")&&pdf.size()>1000);

    // A compact mixed figure shares the time axis and uses a separate raster
    // color for each event type, without equal-height event panels.
    const int ebb=replayAerTrack(aerAddress(1,AerCircuit::FAEbb));
    const int flood=replayAerTrack(aerAddress(1,AerCircuit::FAFlood));
    auto mixed=replay.previewTracks({1,ebb,flood},1.,2.,8000);
    renderer.setPreview(&mixed);
    const int mixedHeight=renderer.pdfHeight(1,2);
    assert(mixedHeight<renderer.pdfHeight(3,0));
    assert(renderer.pdfTraceColor(1)==QColor("#2463a6"));
    assert(renderer.pdfTraceColor(ebb)==QColor("#00866a"));
    assert(renderer.pdfTraceColor(flood)==QColor("#c75a14"));
    QImage figure(650,mixedHeight,QImage::Format_RGB32);figure.fill(Qt::black);
    {QPainter painter(&figure);QFont font=painter.font();font.setPixelSize(12);painter.setFont(font);
        renderer.drawPdfPlots(painter,figure.size(),true);}
    assert(figure.pixelColor(0,0)==QColor(Qt::white));
    for(auto color:{QColor("#2463a6"),QColor("#00866a"),QColor("#c75a14")}){
        bool present=false;
        for(int y=0;y<figure.height()&&!present;++y)for(int x=112;x<figure.width()-15;++x)
            if(figure.pixelColor(x,y)==color){present=true;break;}
        assert(present);
    }
    assert(renderer.pdfSnapshot(false,false).writePdf(file,{1.,2.},mixed)==1);
    // Event-only figures can fit multiple compact rows on a single page.
    std::vector<int> events;
    for(int address=0;address<13;++address)events.push_back(replayAerTrack(address));
    assert(renderer.pdfSnapshot(false,false).writePdf(file,{1.,2.},
        replay.previewTracks(events,1.,2.,8000))==2);

    // All-ADC layouts preserve their layout and paginate readable groups.
    const auto adc=replay.previewTracks({1,5,6,8,9,11,12},1.,2.,8000);
    for(int layout:{1,2}){
        renderer.configure(layout);
        assert(renderer.pdfSnapshot(false,false).writePdf(file,{1.,2.},adc)==2);
        assert(readFile(file).startsWith("%PDF-"));
    }
    renderer.configure(2);
    // A focused plot exports on one page, with the original selected interval.
    assert(renderer.pdfSnapshot(true,true).writePdf(file,{.5,2.},
        replay.previewTracks({5},1.,2.,8000))==1);
    const auto previous=readFile(file);
    // Cancellation must not replace an already saved PDF or leave a partial one.
    std::atomic<bool> cancel{true};bool cancelled=false;
    try{snapshot.writePdf(file,{1.,2.},original,&cancel);}
    catch(const std::runtime_error&){cancelled=true;}
    assert(cancelled&&readFile(file)==previous);
    bool invalid=false;
    try{snapshot.writePdf(file,{1.,1.},original);}
    catch(const std::invalid_argument&){invalid=true;}
    assert(invalid&&readFile(file)==previous);
}
