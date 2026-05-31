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
    // fail-secure: sem hash oficial pinado → não carrega modelo (ID-178).
    // Antes retornava `true` (fail-open): qualquer arquivo era aceito quando
    // não havia hash de referência, anulando a verificação de integridade /
    // proteção de supply-chain do modelo (CWE-494/CWE-345). Recusa explícita.
    if (hashEsperado.isEmpty()) {
        qWarning() << "ModelChecksum: Sem hash de referência pinado — recusando (fail-secure) para" << caminhoArquivo;
        return false; // hash não pinado = recusa (ID-178)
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
    // Hashes SHA-256 OFICIAIS dos modelos multilinguagem do whisper.cpp.
    // Ref: https://huggingface.co/ggerganov/whisper.cpp (branch main).
    // FONTE AUTORITATIVA: cada hash é o `oid sha256:` do ponteiro Git LFS do
    // arquivo correspondente, obtido em 2026-05-30 e confirmado em dupla leitura:
    //   curl -sL https://huggingface.co/ggerganov/whisper.cpp/raw/main/ggml-<m>.bin
    //   (a resposta `raw` de um arquivo LFS é o ponteiro: "oid sha256:<hash>").
    // IMPORTANTE: usa-se os modelos SEM sufixo ".en" — são multilinguagem,
    // essenciais para reconhecer PT-BR e outros idiomas.
    //
    // Com a mudança fail-secure de validar() (ID-178), hash vazio aqui = o modelo
    // É RECUSADO. Logo, só deixar vazio quando NÃO existe artefato oficial estável
    // para pinar (vide ecapa-tdnn abaixo). Nunca preencher com hash não-verificado:
    // hash errado dá false-negative garantido (modelo legítimo sempre rejeitado),
    // pior que fail-open. Para customizados via URL, o pin local em .hashes cobre.
    static const QMap<QString, QString> hashes = {
        // Modelos multilinguagem Whisper (ggml-*.bin — sem .en) — VERIFICADOS via LFS.
        {"tiny",      "be07e048e1e599ad46341c8d2a135645097a538221678b7acdd1b1919c6e1b21"},
        {"base",      "60ed5bc3dd14eea856493d334349b405782ddcaf0028d4b5df4088345fba2efe"},
        {"small",     "1be3a9b2063867b937e64e2ec7483364a79917e157fa98c5d94b5c1fffea987b"},
        {"medium",    "6c14d5adee5f86394037b4e4e8b59f1673b6cee10e3cf0b11bbdbee79c156208"},
        {"large-v3",  "64d182b440b98d5203c4f9bd541544d84c605196c4f7b845dfa11fb23594d1e2"},

        // HASH_TODO(ecapa-tdnn): o repo speechbrain/spkrec-ecapa-voxceleb NÃO
        // publica um .onnx oficial (só checkpoints .ckpt PyTorch). O .onnx é
        // gerado por conversão local, cujo hash NÃO é determinístico/estável
        // entre máquinas — não há artefato oficial para pinar. Deixado "" de
        // propósito (fail-secure recusa por validar(), mas o pin local em
        // .hashes via salvarHashLocal cobre o arquivo realmente baixado/gerado).
        // Quando houver um .onnx oficial publicado, obter via sha256sum e pinar.
        {"ecapa-tdnn", ""},
    };

    return hashes.value(nomeModelo);
}

bool ModelChecksum::temHashPinado(const QString& nomeModelo) {
    // ID-33 — "tem pin oficial em código?" == getHashEsperado() não-vazio.
    // tiny/base/small/medium/large-v3 → true (hash oficial verificado via LFS).
    // ecapa-tdnn → false: NÃO há .onnx oficial para pinar (hash de conversão
    // local não é estável entre máquinas). Sua proteção é o pin LOCAL gravado
    // no primeiro download (salvarHashLocal → .hashes), não um hash pinado.
    // Isto é intencional, não uma lacuna — o predicado existe justamente para
    // distinguir "pin oficial" de "pin local" sem confundir com HASH_TODO.
    return !getHashEsperado(nomeModelo).isEmpty();
}
