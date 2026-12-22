#include "main_window.hpp"
#include "frontend_numeric_locale.hpp"

int main(int argc,char**argv){
    QApplication app(argc,argv);
    xu5::configureFrontendNumericLocale();
    guitheme::ButtonFeedback feedback(&app);app.installEventFilter(&feedback);
    QApplication::setApplicationName("SPIKEULIKE CHARACTERIZATION");
    xu5::SpikeUlike system;
    xu5::ApplicationSession session(system);
    xu5gui::MercuryGui window(session);
    window.show();
    return app.exec();
}

