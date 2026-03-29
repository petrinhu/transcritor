#include "backend/model_checksum.hpp"
#include <QFile>
#include <QCryptographicHash>
#include <QMap>

QString ModelChecksum::calcularSHA256(const QString& caminhoArquivo) {
    QFile file(caminhoArquivo);
    if (!file.open(QIODevice::ReadOnly)) {
        return QString();
    }

    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (hash.addData(&file)) {
        return hash.result().toHex();
    }
    return QString();
}

bool ModelChecksum::validar(const QString& caminhoArquivo, const QString& hashEsperado) {
    QString hashCalculado = calcularSHA256(caminhoArquivo);
    return !hashCalculado.isEmpty() && hashCalculado.compare(hashEsperado, Qt::CaseInsensitive) == 0;
}

QString ModelChecksum::getHashEsperado(const QString& nomeModelo) {
    static const QMap<QString, QString> hashes = {
        {"tiny",     "be07076a755a1bcc307866285093f60f61205164d7c0494cf81c810d29791bc1"}, // tiny.en
        {"base",     "d52cd37937409f58203c90787d1979b062534f37803a62886c52b2f638548174"}, // base.en
        {"small",    "80901e9be1e3678b87e2f5b61e0e844a4f1073b64f9f7a79e60a37397b952042"}, // small.en
        {"medium",   "3309a4781df05a0695026e6d1c765955038c6d4822002570081d6361a6c42a22"}, // medium.en
        {"large-v3", "ad845237333068e6126f58f0ef1352e6977799e69188e637845f8f3c7f96b27d"}  // large-v3
    };
    
    // NOTA: Estes hashes são para as versões .bin do whisper.cpp no repositório HuggingFace
    return hashes.value(nomeModelo);
}
