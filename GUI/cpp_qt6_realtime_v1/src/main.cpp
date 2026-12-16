#include "main_window.hpp"

int main(int argc,char**argv){
    QApplication app(argc,argv);
    guitheme::ButtonFeedback feedback(&app);app.installEventFilter(&feedback);
    QApplication::setApplicationName("SPIKEULIKE CHARACTERIZATION");
    xu5::SpikeUlike system;
    xu5::ApplicationSession session(system);
    xu5gui::MercuryGui window(session);
    window.show();
    return app.exec();
}

