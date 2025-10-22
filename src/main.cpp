#include "gui.h"
#include "audioengine.h"
#include <QApplication>


int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    AudioEngine engine;
    engine.start();
    GuiWidget synth(&engine);
    synth.setWindowTitle("Synth");
    synth.show();
    int ret = app.exec();
    engine.stop();

    return ret;
}

