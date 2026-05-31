#pragma once

#include <memory>
#include <vector>

#include <QString>

#include "foundation/IProcessadorVAD.hpp"  // ID-229: porta de pipeline (Foundation)

/**
 * @class VadSilero
 * @brief VAD neural Silero-VAD (ONNX) com fallback determinístico para energia RMS.
 *
 * Camada: Middleware
 * ID-141 (W6): substitui o VAD por energia RMS (ProcessadorVAD) por um modelo
 * neural LSTM (Silero v4, 2.3 MB, MIT) muito mais robusto a ruído ambiental de
 * consultório.
 *
 * Estratégia de degradação graciosa (graceful degradation):
 *  - Se o modelo ONNX carrega → inferência neural (Ort::Session) com estado LSTM
 *    (h/c) mantido entre chamadas; probabilidade > 0.5 ⇒ voz.
 *  - Se o modelo NÃO está presente OU o ONNX Runtime não está disponível em
 *    build → fallback para energia RMS, preservando o comportamento atual.
 *
 * Invariante de threading: NÃO é thread-safe. Cada instância carrega estado LSTM
 * (h/c) mutável entre chamadas e é consumida de forma síncrona dentro do mesmo
 * worker QtConcurrent que orquestra o pipeline (mesmo contrato do ProcessadorVAD).
 */
class VadSilero : public IProcessadorVAD {
public:
    VadSilero();
    ~VadSilero() override;

    VadSilero(const VadSilero&)            = delete;
    VadSilero& operator=(const VadSilero&) = delete;
    VadSilero(VadSilero&&)                 = delete;
    VadSilero& operator=(VadSilero&&)      = delete;

    /**
     * @brief Carrega o modelo ONNX Silero-VAD do caminho informado.
     * @param caminhoModelo Caminho para silero_v4.onnx.
     * @return true se o modelo carregou; false se ausente/inválido (⇒ fallback RMS).
     *
     * Falha NÃO é fatal: a instância permanece utilizável via fallback RMS.
     */
    bool inicializar(const QString& caminhoModelo);

    /**
     * @brief Detecta presença de voz num bloco de amostras.
     * @param amostras PCM float32 mono 16 kHz. Janela canônica do Silero v4 = 512
     *        amostras (32 ms). Janelas maiores são processadas em sub-blocos de
     *        512; janelas menores caem no fallback RMS.
     * @return true se voz detectada (prob > 0.5 no modo neural; RMS no fallback).
     *
     * Sem crash para entrada vazia (retorna false).
     */
    bool detectarVoz(const std::vector<float>& amostras) override;

    /// @return true se o modelo neural está carregado (false ⇒ opera em fallback RMS).
    bool estaInicializado() const;

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};
