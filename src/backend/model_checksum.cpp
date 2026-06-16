#include "backend/model_checksum.hpp"
#include <QCryptographicHash>
#include <QDebug>
#include <QFile>
#include <QMap>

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
        if (lidos <= 0)
            break;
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
        qWarning() << "ModelChecksum: Sem hash de referência pinado — recusando (fail-secure) para"
                   << caminhoArquivo;
        return false; // hash não pinado = recusa (ID-178)
    }
    QString hashCalculado = calcularSHA256(caminhoArquivo);
    if (hashCalculado.isEmpty()) {
        return false;
    }
    bool ok = hashCalculado.compare(hashEsperado, Qt::CaseInsensitive) == 0;
    if (!ok) {
        qWarning() << "ModelChecksum: Hash mismatch para" << caminhoArquivo
                   << "\n  Esperado:" << hashEsperado << "\n  Calculado:" << hashCalculado;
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
    // para pinar. Nunca preencher com hash não-verificado:
    // hash errado dá false-negative garantido (modelo legítimo sempre rejeitado),
    // pior que fail-open. Para customizados via URL, o pin local em .hashes cobre.
    static const QMap<QString, QString> hashes = {
        // Modelos multilinguagem Whisper (ggml-*.bin — sem .en) — VERIFICADOS via LFS.
        {"tiny", "be07e048e1e599ad46341c8d2a135645097a538221678b7acdd1b1919c6e1b21"},
        {"base", "60ed5bc3dd14eea856493d334349b405782ddcaf0028d4b5df4088345fba2efe"},
        {"small", "1be3a9b2063867b937e64e2ec7483364a79917e157fa98c5d94b5c1fffea987b"},
        {"medium", "6c14d5adee5f86394037b4e4e8b59f1673b6cee10e3cf0b11bbdbee79c156208"},
        {"large-v3", "64d182b440b98d5203c4f9bd541544d84c605196c4f7b845dfa11fb23594d1e2"},

        // ID-288/F5 — modelo de diarização "diarizacao": CAM++ advanced (3D-Speaker,
        // 16k common, dim 192). Licença Apache-2.0. Artefato OFICIAL e estável
        // publicado numa release do sherpa-onnx (k2-fsa) — hash determinístico,
        // logo PINÁVEL (ao contrário do antigo ecapa-tdnn, que era conversão local
        // sem hash estável). SHA-256 verificado por download direto em 2026-06-06:
        //   curl -sL <url CAM++ advanced> | sha256sum  →  aa3cfc16...ceba2
        {"diarizacao", "aa3cfc16963a10586a9393f5035d6d6b57e98d358b347f80c2a30bf4f00ceba2"},

        // R1.2 — modelos ONNX do sherpa-onnx (k2-fsa). Artefatos OFICIAIS e
        // estáveis (GitHub releases), logo PINÁVEIS. SHA-256 EXATOS do spike
        // docs/specs/2026-06-16-spike-sherpa-resultado.md §5.1 (não inventados).
        //
        // Whisper large-v3 ONNX INT8 — o tarball sherpa-onnx-whisper-large-v3.tar.bz2
        // expande em 3 arquivos; cada um é um id próprio (o tarball não tem hash
        // estável próprio — pinamos os arquivos finais que o downloader/extrator
        // (R1.3/R2) verifica individualmente). Licença Whisper = MIT (OpenAI).
        {"whisper-sherpa-large-v3-encoder",
         "d531cf17248acc43e8c09b472a0877055e770877857a5332fc1304b36534ec85"},
        {"whisper-sherpa-large-v3-decoder",
         "ebc6bfd88e162a46cb3edee8a7e727e1dcbc65cabecb19e2573695e4d495e1af"},
        {"whisper-sherpa-large-v3-tokens",
         "b34b360dbb493e781e479794586d661700670d65564001f23024971d1f2fa126"},

        // pyannote-segmentation-3.0 (model.onnx, 5.8 MB) — resolve o ID-308
        // (segmentador sem modelo no catálogo). Tarball
        // sherpa-onnx-pyannote-segmentation-3-0.tar.bz2. Licença MIT (gated no HF;
        // risco LGPD já classificado em ID-299: gated/não baixado em runtime).
        {"pyannote-segmentation",
         "220ad67ca923bef2fa91f2390c786097bf305bceb5e261d4af67b38e938e1079"},
    };

    return hashes.value(nomeModelo);
}

bool ModelChecksum::temHashPinado(const QString& nomeModelo) {
    // ID-33 — "tem pin oficial em código?" == getHashEsperado() não-vazio.
    // tiny/base/small/medium/large-v3 → true (hash oficial verificado via LFS).
    // ID-288/F5 — "diarizacao" (CAM++ advanced) → true: artefato oficial estável
    // com SHA-256 pinado (substituiu o antigo ecapa-tdnn, que era conversão local
    // sem hash estável e por isso ficava sem pin oficial).
    return !getHashEsperado(nomeModelo).isEmpty();
}
