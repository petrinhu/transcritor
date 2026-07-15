#pragma once

#include <QString>
#include <cstdint>
#include <memory>
#include <vector>

/**
 * @file segmentador_pyannote.hpp
 * @brief Segmentação de falantes via pyannote/segmentation-3.0 em ONNX (C++ puro).
 *
 * Camada: Backend (building block para ID-142 MotorDiarizacaoPyannoteCpp).
 *
 * MANDATO (ID-138): ZERO Python em runtime. Toda a pipeline (log-mel via pocketfft,
 * inferência ONNX Runtime, Powerset decoder) é C++ nativo. `ldd` no binário final
 * NÃO pode mostrar libpython.
 *
 * Diferente de IMotorDiarizacao (que extrai EMBEDDINGS por falante), este componente
 * faz SEGMENTAÇÃO temporal: dado um trecho de áudio, divide em turnos de fala por
 * speaker local (A/B) com detecção de overlap, sem identidade global. A identidade
 * (quem é o médico) é resolvida a jusante combinando este segmentador com embeddings.
 *
 * LGPD: o PCM de entrada é dado biométrico de voz (art. 11). Após segmentar, o buffer
 * de trabalho interno é zerado com OPENSSL_cleanse. O `pcm` do chamador permanece sob
 * responsabilidade do chamador (passamos por const ref, não retemos cópia).
 */

/**
 * @brief Um turno de fala detectado: intervalo temporal + índice de falante local.
 *
 * `falante` é um índice LOCAL à janela de análise (0 = speaker A, 1 = speaker B do
 * modelo Powerset de 2 falantes). NÃO é a identidade global (médico/paciente) — essa
 * resolução acontece a jusante (ID-142). `overlap = true` indica fala simultânea de
 * dois falantes no intervalo.
 *
 * O sufixo `Local` distingue este tipo do struct homônimo declarado em
 * `foundation/IDiarizadorLote.hpp` (turno com `pessoa_id` GLOBAL, estável entre
 * janelas). Este aqui é índice local à janela de análise — os dois structs eram
 * homônimos historicamente, mas semanticamente distintos (ID-377).
 */
struct SegmentoFalanteLocal {
    int64_t inicioMs = 0;
    int64_t fimMs = 0;
    int falante = 0;      // 0 = speaker A, 1 = speaker B
    bool overlap = false; // dois falantes ao mesmo tempo
};

/**
 * @brief Segmentador de falantes baseado em pyannote/segmentation-3.0 (ONNX).
 *
 * Uso típico:
 *   SegmentadorPyannote seg;
 *   if (seg.inicializar(caminhoModelo)) {
 *       auto turnos = seg.segmentar(pcm, 16000);
 *   }
 *
 * Sem modelo carregado, `segmentar()` degrada graciosamente para 1 segmento cobrindo
 * todo o áudio com `falante = 0` (assume médico) — o pipeline continua funcionando.
 */
class SegmentadorPyannote {
public:
    SegmentadorPyannote();
    ~SegmentadorPyannote();

    SegmentadorPyannote(const SegmentadorPyannote&) = delete;
    SegmentadorPyannote& operator=(const SegmentadorPyannote&) = delete;
    SegmentadorPyannote(SegmentadorPyannote&&) = delete;
    SegmentadorPyannote& operator=(SegmentadorPyannote&&) = delete;

    /// Carrega o modelo ONNX. Retorna false se não encontrado/falho → fallback trivial.
    bool inicializar(const QString& caminhoModelo);
    bool estaInicializado() const;

    /**
     * @brief Segmenta áudio PCM f32 mono em turnos de fala.
     * @param pcm           amostras float32 mono, normalizadas em [-1, 1].
     * @param sampleRate    taxa de amostragem (modelo opera em 16 kHz).
     * @param janelaStrideMs stride da janela deslizante de 5s (default 250ms).
     * @return lista de SegmentoFalanteLocal. Vazio se `pcm` vazio; 1 segmento se sem modelo.
     */
    std::vector<SegmentoFalanteLocal> segmentar(const std::vector<float>& pcm,
                                                int sampleRate = 16000, int janelaStrideMs = 250);

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};
