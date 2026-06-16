#include "backend/diarizacao_async.hpp"
#include <openssl/crypto.h>

// ID-112: diarização assíncrona paralela ao STT, com fallback e cleanse biométrico.

QFuture<QString> DiarizacaoAsync::iniciarAsync(IMotorDiarizacao* diarizacao, IAudioFrame frame) {

    if (!diarizacao) {
        // Fallback (ID-112): motor de diarização ausente → atribui ao primeiro falante
        // genérico sem extrair embedding. R2-T1: rótulo genérico de clustering puro
        // (pessoa_0), NUNCA "MEDICO" (não há identificação de médico por voz). QFuture já
        // resolvido (degradação graciosa); o usuário renomeia o falante na sidebar depois.
        return QtConcurrent::run([]() -> QString { return QStringLiteral("pessoa_0"); });
    }

    // Captura o frame por MOVE para dentro do lambda: a cópia local (parâmetro por
    // valor) tem seu pcm SecureVec realocado para o functor, cujo lifetime cobre toda
    // a execução no thread pool — sem use-after-free do frame do caller.
    return QtConcurrent::run([diarizacao, f = std::move(frame)]() mutable -> QString {
        // Executa na thread pool: extract → identify → cleanse.
        std::vector<float> emb = diarizacao->extrairEmbedding(f);
        QString falante = diarizacao->identificarFalante(emb);
        // LGPD: zera o embedding biométrico local antes de liberar o bloco do heap.
        // OPENSSL_cleanse não é elidido pelo otimizador (ao contrário de memset),
        // garantindo que o material biométrico não sobreviva na memória liberada.
        if (!emb.empty())
            OPENSSL_cleanse(emb.data(), emb.size() * sizeof(float));
        return falante;
    });
}
