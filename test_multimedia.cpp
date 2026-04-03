#include <QCoreApplication>
#include <QMediaDevices>
#include <QAudioDevice>
#include <QDebug>

int main(int argc, char *argv[]) {
    QCoreApplication app(argc, argv);
    qDebug() << "Testando QMediaDevices::audioInputs()...";
    auto inputs = QMediaDevices::audioInputs();
    qDebug() << "Encontrados" << inputs.count() << "dispositivos.";
    for (const auto& dev : inputs) {
        qDebug() << " - " << dev.description();
    }
    return 0;
}
