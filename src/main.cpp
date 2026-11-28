#include "ui/MainWindow.h"

#include <QApplication>
#include <QStyleFactory>
#include <QString>
#include <QCommandLineParser>

#ifndef DISKLENS_VERSION
#define DISKLENS_VERSION "1.0.0"
#endif

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);

    QCoreApplication::setApplicationName("DiskLens");
    QCoreApplication::setApplicationVersion(DISKLENS_VERSION);
    QCoreApplication::setOrganizationName("DiskLens");
    QCoreApplication::setOrganizationDomain("disklens.local");

    QCommandLineParser parser;
    parser.setApplicationDescription("DiskLens — storage analyzer and file manager");
    parser.addHelpOption();
    parser.addVersionOption();
    parser.process(app);

    // Fusion is a fallback only: QApplication already installs the platform
    // style, so only substitute Fusion when no style is in place at all.
    if (app.style() == nullptr) {
        if (QStyle* fusionStyle = QStyleFactory::create("Fusion")) {
            app.setStyle(fusionStyle);
        }
    }

    MainWindow window;
    window.show();

    return app.exec();
}
