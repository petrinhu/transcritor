#pragma once

#include "foundation/IAudioFrame.hpp"
#include "foundation/IMotorDiarizacao.hpp"
#include <QFuture>
#include <QString>
#include <QtConcurrent/QtConcurrent>
#include <vector>

/**
 * @brief Wrapper async para IMotorDiarizacao.
 *
 * Camada: Backend (adaptador de execução assíncrona sobre a porta de diarização).
 *
 * Encapsula a extração de embedding + identificação de falante num QFuture,
 * permitindo execução em PARALELO com o STT no worker QtConcurrent (ID-112).
 * Hoje o pipeline (foundation.cpp::processarBufferCompleto) roda STT e diarização
 * em SÉRIE; com esta classe ambos recebem o mesmo IAudioFrame e correm em paralelo
 * no thread pool — o caller faz join via QFuture::result() quando precisa do
 * falante para montar o SegmentoTranscricao.
 *
 * Fallback (ID-112): se o ponteiro IMotorDiarizacao for null (motor de diarização
 * ausente/indisponível), retorna um QFuture já resolvido com "MEDICO" — o sistema
 * degrada graciosamente atribuindo todas as falas ao médico em vez de falhar.
 *
 * LGPD: o embedding biométrico (std::vector<float>) extraído na thread pool é zerado
 * com OPENSSL_cleanse antes de sair de escopo — não persiste material biométrico em
 * páginas de heap liberadas. O IAudioFrame é capturado por VALOR (cópia local cujo
 * pcm é SecureVec/ZeroingAllocator), garantindo lifetime durante toda a tarefa async
 * e zeroização do PCM no dtor da cópia, sem risco de use-after-free do frame do caller.
 */
class DiarizacaoAsync {
public:
    /**
     * Dispara extração de embedding + identificação de falante no thread pool.
     *
     * @param diarizacao porta IMotorDiarizacao (NÃO-owning; pode ser null → fallback
     *                   "MEDICO"). O caller garante que o objeto sobrevive até o
     *                   QFuture finalizar (em geral é membro estável da Foundation).
     * @param frame      cópia do quadro de áudio (passada por valor; pcm em SecureVec)
     *                   — lifetime garantido dentro da tarefa async, sem UAF.
     * @return QFuture<QString> com o ID opaco do falante identificado (ex.: "MEDICO",
     *         "PACIENTE 1"); "MEDICO" no caminho de fallback.
     */
    static QFuture<QString>
    iniciarAsync(IMotorDiarizacao* diarizacao,
                 IAudioFrame frame); // por valor (cópia local, lifetime garantido)
};
