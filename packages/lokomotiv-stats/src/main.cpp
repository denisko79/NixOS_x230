#include "mainwindow.h"
#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName("Локомотив — статистика игр");
    QApplication::setOrganizationName("LokomotivStats");

    MainWindow w;
    w.show();
    return app.exec();
}
