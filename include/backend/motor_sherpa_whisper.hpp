#pragma once

#include "foundation/IMotorTranscricao.hpp"
#include <QString>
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

    /**
     * @brief Resolve o idioma efetivo passado ao Whisper (pura, testável).
     *
     * Mesma política do produto (transcrição médica PT-BR): vazio/"auto" → "pt";
     * idioma explícito (ex.: "en") respeitado. Espelha MotorWhisper::resolverIdioma.
     */
    [[nodiscard]] static QString resolverIdioma(const QString& idioma);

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
