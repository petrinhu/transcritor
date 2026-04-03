#include "backend/model_checksum.hpp"
#include <QFile>
#include <QCryptographicHash>
#include <QMap>
#include <QDebug>

QString ModelChecksum::calcularSHA256(const QString& caminhoArquivo) {
    QFile file(caminhoArquivo);
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << "ModelChecksum: Não foi possível abrir" << caminhoArquivo;
        return QString();
    }

    // Leitura em blocos de 8 KB (heap) para não estourar a stack
    constexpr qint64 BLOCO = 8192;
    QCryptographicHash hash(QCryptographicHash::Sha256);
    std::vector<char> buffer(BLOCO);

    while (true) {
        qint64 lidos = file.read(buffer.data(), BLOCO);
        if (lidos <= 0) break;
        hash.addData(QByteArrayView(buffer.data(), static_cast<qsizetype>(lidos)));
    }
    return hash.result().toHex();
}

bool ModelChecksum::validar(const QString& caminhoArquivo, const QString& hashEsperado) {
    if (hashEsperado.isEmpty()) {
        qDebug() << "ModelChecksum: Sem hash de referência — aceitando arquivo sem validação para" << caminhoArquivo;
        return true;
    }
    QString hashCalculado = calcularSHA256(caminhoArquivo);
    if (hashCalculado.isEmpty()) {
        return false;
    }
    bool ok = hashCalculado.compare(hashEsperado, Qt::CaseInsensitive) == 0;
    if (!ok) {
        qWarning() << "ModelChecksum: Hash mismatch para" << caminhoArquivo
                   << "\n  Esperado:" << hashEsperado
                   << "\n  Calculado:" << hashCalculado;
    }
    return ok;
}

QString ModelChecksum::getHashEsperado(const QString& nomeModelo) {
    // Hashes dos modelos multilinguagem oficiais do whisper.cpp (HuggingFace).
    // Ref: https://huggingface.co/ggerganov/whisper.cpp
    // IMPORTANTE: usa-se os modelos SEM sufixo ".en" — são multilinguagem,
    // essenciais para reconhecer PT-BR e outros idiomas.
    // Hash vazio = aceita qualquer arquivo (usado quando o hash ainda não foi
    // verificado — o sistema calcula e armazena localmente após o primeiro download).
    static const QMap<QString, QString> hashes = {
        // Modelos multilinguagem (ggml-*.bin — sem .en)
        // Os hashes abaixo sao placeholders. Apos o primeiro download,
        // o hash real e calculado e armazenado em ~/.config/voice-medical-transcriber/models/.hashes
        // Para obter o hash real: sha256sum ~/.config/voice-medical-transcriber/models/ggml-*.bin
        {"tiny",      ""},
        {"base",      ""},
        {"small",     ""},
        {"medium",    ""},
        {"large-v3",  ""},
        {"ecapa-tdnn", ""},
    };

    return hashes.value(nomeModelo);
}
