#pragma once

#include "foundation/IMotorTranscricao.hpp"
#include <QString>
#include <cstddef>
#include <memory>
#include <optional>

/**
 * @brief Adapter: IMotorTranscricao via sherpa-onnx (k2-fsa) sobre onnxruntime.
 *
 * Camada: Backend
 * Responsabilidade única: inferência STT com Whisper large-v3 ONNX (INT8) usando
 *   sherpa_onnx::cxx::OfflineRecognizer, com provider CUDA + fallback CPU detectado.
 * Depende de: IMotorTranscricao (Foundation port).
 *
 * Compilação: requer -DWITH_SHERPA_ONNX=ON no CMake (define HAS_SHERPA_ONNX).
 *   Sem a flag, é um stub: carregarModelo() falha e transcrever() retorna nullopt
 *   (mesmo padrão do MotorFasterWhisper sem HAS_FASTER_WHISPER). Isso fecha o C4:
 *   um engine não-compilado nunca transcreve em silêncio — ele se recusa a carregar.
 *
 * Detecção de fallback CUDA→CPU (R-1 do spike 2026-06-16): o onnxruntime cai para
 *   CPU SILENCIOSAMENTE se o CUDAExecutionProvider falhar (sem libs, OOM, sem GPU).
 *   Rodar a 1.97×RTF sem avisar é inaceitável. carregarModelo() mede a VRAM da GPU
 *   NVIDIA antes/depois do Create (via nvidia-smi, como o spike mediu) para inferir
 *   o provider EFETIVO e expô-lo via backendAtivo() ("GPU"/"CPU"); o fallback é
 *   LOGADO com aviso claro, nunca silencioso.
 *
 * Capacidade compilada (C4): compiladoComSherpa() é uma consulta estática
 *   constexpr — reflete HAS_SHERPA_ONNX em compile-time. O composition root usa
 *   isso para só registrar o engine e marcar installed quando ele de fato existe.
 */
class MotorSherpaWhisper : public IMotorTranscricao {
public:
    MotorSherpaWhisper();
    ~MotorSherpaWhisper() override;

    /**
     * @brief true se o binário foi compilado com sherpa-onnx (HAS_SHERPA_ONNX).
     *
     * Consulta de capacidade COMPILE-TIME (C4): a UI/composition root não deve
     * oferecer este engine como "instalado" se ele não foi compilado — senão o
     * usuário o seleciona e a transcrição volta vazia em silêncio.
     */
    [[nodiscard]] static constexpr bool compiladoComSherpa() {
#ifdef HAS_SHERPA_ONNX
        return true;
#else
        return false;
#endif
    }

    // ── R1.6: contrato de layout do modelo (FONTE ÚNICA DA VERDADE) ───────────
    //
    // O Whisper large-v3 ONNX do sherpa-onnx são 3 arquivos com nomes NATIVOS do
    // tarball (sherpa-onnx-whisper-large-v3.tar.bz2). Para que adapter, Foundation
    // (resolverCaminhoModelo/modeloExisteNoDisco) e catálogo (GerenciadorModelos)
    // concordem sobre ONDE eles vivem e COMO se chamam — sem string mágica repetida
    // (DRY) — o adapter, que é quem efetivamente LÊ os arquivos, é a autoridade do
    // layout. Os demais pontos importam estas constantes.
    //
    // Layout canônico em disco:
    //   <dirModelos>/<kSubdirModelo>/<kEncoderNome>
    //   <dirModelos>/<kSubdirModelo>/<kDecoderNome>
    //   <dirModelos>/<kSubdirModelo>/<kTokensNome>
    static constexpr const char* kEncoderNome = "large-v3-encoder.int8.onnx";
    static constexpr const char* kDecoderNome = "large-v3-decoder.int8.onnx";
    static constexpr const char* kTokensNome = "large-v3-tokens.txt";
    // Subdiretório (relativo ao diretório de modelos) onde os 3 arquivos vivem.
    static constexpr const char* kSubdirModelo = "sherpa-whisper-large-v3";

    /**
     * @brief true se `dir` contém os 3 arquivos nativos do modelo sherpa-onnx.
     *
     * É EXATAMENTE a checagem que carregarModelo()/resolverArquivosModelo() fazem
     * (existência de encoder + decoder + tokens). Disponível SEMPRE (independe de
     * HAS_SHERPA_ONNX) para que a Foundation valide o layout sem #ifdef e sem
     * duplicar os nomes de arquivo. NÃO faz I/O pesado — só QFile::exists.
     * Aceita o DIRETÓRIO do modelo (o subdir), não o diretório de modelos raiz.
     */
    [[nodiscard]] static bool modeloPresenteEm(const QString& dir);

    /**
     * @brief Resolve o idioma efetivo passado ao Whisper (pura, testável).
     *
     * Mesma política do produto (transcrição médica PT-BR): vazio/"auto" → "pt";
     * idioma explícito (ex.: "en") respeitado. Espelha MotorWhisper::resolverIdioma.
     */
    [[nodiscard]] static QString resolverIdioma(const QString& idioma);

    /**
     * @brief ID-345: limita `n` amostras ao máximo que o whisper sherpa processa (30 s).
     *
     * O OfflineRecognizer whisper do sherpa-onnx DESCARTA SILENCIOSAMENTE qualquer áudio
     * além de 30 s (offline-recognizer-whisper-impl.h clampa num_frames). Em uso médico a
     * perda silenciosa é inaceitável. transcrever() aplica este clamp ANTES do
     * AcceptWaveform e LOGA um qWarning quando dispara — trocando a perda silenciosa por
     * uma VISÍVEL e logada (defense-in-depth: com o teto de chunking ≤ 28 s na Foundation,
     * este guard não deve disparar na prática).
     *
     * Pura/estática (sem estado, sem I/O) → testável sem carregar o modelo (Create ~6 s).
     * Retorna min(n, 30·16000). 30 s exatos passam intactos; só > 30 s é cortado.
     */
    [[nodiscard]] static size_t clampAmostras30s(size_t n);

    /**
     * @brief carregarModelo aceita um caminho de DIRETÓRIO ou de ARQUIVO.
     *
     * O Whisper ONNX do sherpa são 3 arquivos (encoder/decoder/tokens). Para casar
     * com o contrato de path único de IMotorTranscricao, aceitamos:
     *  - um DIRETÓRIO contendo large-v3-{encoder,decoder}.int8.onnx + large-v3-tokens.txt;
     *  - OU o caminho de um dos .onnx (encoder/decoder) — os irmãos são derivados do
     *    diretório-pai pelos nomes canônicos do tarball.
     * Falha (retorna false) se os 3 arquivos não forem localizáveis.
     */
    bool carregarModelo(const QString& caminho) override;
    bool modeloCarregado() const override;
    std::optional<ResultadoTranscricao> transcrever(IAudioFrame&& frame,
                                                    const QString& idioma = "pt") override;
    void definirPromptInicial(const QString& prompt) override;
    QString backendAtivo() const override;

    /**
     * @brief Fixa CPU (provider="cpu") na próxima carga de modelo (ID-305/306).
     *
     * Aplicar ANTES de carregarModelo(). Generaliza o toggle "Usar na CPU".
     */
    void definirPreferenciaDispositivo(bool forcarCpu) override;

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};
