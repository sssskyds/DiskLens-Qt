#include "ui/MainWindow.h"

#include <QApplication>
#include <QFile>
#include <QFont>

int main(int argc, char* argv[]) {
    QApplication::setHighDpiScaleFactorRoundingPolicy(
        Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("DiskLens Pro"));
    app.setApplicationVersion(QStringLiteral("2.0.0"));
    app.setOrganizationName(QStringLiteral("DiskLensPro"));

    QFile qss(QStringLiteral(":/styles/disklens_pro.qss"));
    if (qss.open(QIODevice::ReadOnly | QIODevice::Text)) {
        app.setStyleSheet(QString::fromUtf8(qss.readAll()));
        qss.close();
    }

    disklens::MainWindow window;
    window.show();
    return app.exec();
}
