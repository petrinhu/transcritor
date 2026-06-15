#pragma once

#include "foundation/IMotorTranscricao.hpp"
#include <QString>
#include <memory>
#include <optional>

/**
 * @brief Adapter: IMotorTranscricao via NVIDIA Parakeet-TDT (ONNX Runtime, W6 ID-133).
 *
 * Camada: Backend
 * Responsabilidade única: inferência STT multilíngue com Parakeet-TDT-0.6B-v3
 *   exportado para ONNX, 100% offline (C++ puro, sem CTranslate2 nem Python).
 *
 * ⚠️ POLÍTICA DE IDIOMA (decisão líder W6): Parakeet só é recomendado para
 *   idioma ≠ pt-BR. NÃO há modelo Parakeet oficial em pt-BR — para pt-BR o
 *   pipeline deve usar MotorWhisper ou MotorVosk. Selecionar Parakeet com
 *   idioma="pt" produz transcrição de baixa qualidade; o seletor de engine
 *   (HotSwap, ID-60/136) só deve ofertá-lo quando o idioma escolhido ≠ pt.
 *
 * Compilação: requer -DWITH_PARAKEET=ON no CMake (análogo a -DWITH_VOSK=ON /
 *   -DWITH_FASTER_WHISPER=ON). Sem a flag (default): modo stub gracioso —
 *   carregarModelo() retorna false, transcrever() retorna nullopt; o app NÃO
 *   bloqueia nem crasha (fallback para outro engine).
 *
 * Contrato de áudio: Parakeet-TDT consome features log-mel [1, 80, T] derivadas
 *   de PCM float32 mono 16 kHz — o mesmo front-end de features usado pelo
 *   pipeline ECAPA (ID-10). O IAudioFrame carrega float32 [-1,1]; a extração das
 *   features log-mel é feita internamente em transcrever().
 */
class MotorParakeet : public IMotorTranscricao {
public:
    MotorParakeet();
    ~MotorParakeet() override;

    // IMotorTranscricao
    bool carregarModelo(const QString& caminho) override;
    bool modeloCarregado() const override;
    std::optional<ResultadoTranscricao> transcrever(IAudioFrame&& frame,
                                                    const QString& idioma = "pt") override;
    void definirPromptInicial(const QString& prompt) override;
    QString backendAtivo() const override;

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};
