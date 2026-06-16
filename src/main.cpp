#include "ui/MainWindow.h"

#include <QApplication>
#include <QStyleFactory>
#include <QString>

int main(int argc, char *argv[]) {
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#endif

    QApplication app(argc, argv);

    QCoreApplication::setApplicationName("DiskLens");
    QCoreApplication::setApplicationVersion("1.0.0");
    QCoreApplication::setOrganizationName("DiskLens");
    QCoreApplication::setOrganizationDomain("disklens.local");

    if (QStyle* fusionStyle = QStyleFactory::create("Fusion")) {
        app.setStyle(fusionStyle);
    }

    MainWindow window;
    window.show();

    return app.exec();
}
