#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "foundation/IProcessadorVAD.hpp"

/**
 * @file vad_silero_whisper.hpp
 * @brief VAD neural Silero NATIVO do whisper.cpp (API whisper_vad_*) — ID-323 F2.
 *
 * Camada: Middleware
 *
 * Substitui o GATE de energia-RMS (ProcessadorVAD, ID-311) pelo VAD Silero neural
 * embarcado no whisper.cpp v1.8.6. Implementa a MESMA porta IProcessadorVAD (DIP):
 * a Foundation continua chamando temVozNoBloco() sem saber qual concreto está por
 * trás. O chunking de 3 s do pipeline NÃO muda (isso é o ID-322, separado).
 *
 * Fail-secure / degradação graciosa: se o modelo ggml-silero-*.bin estiver ausente
 * ou inválido, NÃO cair em crash nem em "tudo é silêncio" — o objeto delega
 * internamente ao ProcessadorVAD (RMS híbrido do ID-311). A seleção de alto nível
 * (criar Silero quando o modelo existe, senão ProcessadorVAD direto) fica em
 * criarVadParaPipeline(), testável sem o .bin via predicado de existência injetável.
 */
class VadSileroWhisper : public IProcessadorVAD {
public:
    /**
     * @brief Constrói o adaptador e tenta carregar o modelo VAD.
     * @param caminhoModelo Caminho absoluto do ggml-silero-*.bin.
     * @param usarGpu       Preferência de GPU (DetectorGPU); cai em CPU se indisponível.
     *
     * Se a carga falhar, o objeto permanece válido e usável: todas as chamadas
     * delegam ao ProcessadorVAD interno (fallback). Verifique modeloCarregado()
     * para distinguir o caminho neural do fallback (usado em testes/diagnóstico).
     */
    explicit VadSileroWhisper(const std::string& caminhoModelo, bool usarGpu = false);
    ~VadSileroWhisper() override;

    VadSileroWhisper(const VadSileroWhisper&) = delete;
    VadSileroWhisper& operator=(const VadSileroWhisper&) = delete;

    /**
     * @brief Detecta voz no bloco via Silero neural (ou fallback RMS se sem modelo).
     */
    bool detectarVoz(const std::vector<float>& amostras) override;

    /**
     * @brief Gate de despacho: há ao menos UM segmento de fala no bloco?
     *
     * Caminho neural: roda whisper_vad_segments_from_samples sobre o bloco inteiro
     * (~3 s) e retorna true se nº de segmentos ≥ 1. O Silero já fatia internamente
     * por LSTM (não precisa do fatiamento manual de 30 ms do ProcessadorVAD).
     * Fallback: delega ao ProcessadorVAD::temVozNoBloco (gate fatiado do ID-311).
     */
    bool temVozNoBloco(const std::vector<float>& amostras) override;

    /**
     * @brief Gate de PRESENÇA DE FALA por-bloco (R1.7) — SEMPRE por energia RMS.
     *
     * Sobrescreve a default da porta (que delegaria a temVozNoBloco → LSTM neural).
     * O whisper_vad neural NÃO forma segmento sobre os ~70–100 ms de UM bloco de
     * captura (precisa de janela longa para min_speech/min_silence) → retornaria
     * sempre 0 e travaria o gate de despacho do pipeline. Aqui roteamos SEMPRE ao
     * ProcessadorVAD interno (RMS híbrido do ID-311), que decide presença de fala já
     * em ~100 ms. O caminho neural fica reservado a segmentosFala() sobre o BUFFER
     * ACUMULADO, onde tem contexto para achar o fim-de-fala. Independe de o modelo
     * neural ter carregado: o ProcessadorVAD interno está sempre inicializado.
     */
    bool temEnergiaDeFala(const std::vector<float>& amostras) override;

    /**
     * @brief Segmentos de fala NATIVOS do Silero (porta IProcessadorVAD, ID-322).
     *
     * Caminho neural: roda whisper_vad_segments_from_samples sobre o bloco e
     * converte os t0/t1 do LSTM (em centisegundos) para SegmentoFala em ms. São
     * fronteiras de fala bem mais precisas que o RMS fatiado — é o que a Foundation
     * usa para detectar FIM DE FALA (silêncio sustentado) no chunking VAD-driven.
     * Fallback (sem modelo / inferência nula): delega ao ProcessadorVAD interno
     * (fatiamento RMS), preservando a degradação graciosa do resto da classe.
     */
    std::vector<SegmentoFala> segmentosFala(const std::vector<float>& amostras) override;

    /// @return true se o modelo neural carregou (false → operando em fallback RMS).
    [[nodiscard]] bool modeloCarregado() const;

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};

/**
 * @brief Seleciona o concreto IProcessadorVAD para o pipeline (composition root).
 *
 * Política: se o modelo VAD existe no disco, instancia VadSileroWhisper (neural);
 * senão, instancia ProcessadorVAD direto (RMS híbrido do ID-311). Mantém a porta
 * IProcessadorVAD — o Foundation não muda, só o concreto injetado.
 *
 * O predicado de existência é injetável para tornar a LÓGICA DE SELEÇÃO testável
 * sem o .bin de 885 KB: testes passam um fake que decide presente/ausente.
 *
 * @param caminhoModeloVad Caminho do ggml-silero-*.bin.
 * @param usarGpu          Preferência de GPU.
 * @param existeArquivo    Predicado (default: QFile::exists). Injetável p/ teste.
 * @return unique_ptr<IProcessadorVAD> já inicializado (ProcessadorVAD a 16 kHz).
 */
std::unique_ptr<IProcessadorVAD>
criarVadParaPipeline(const std::string& caminhoModeloVad, bool usarGpu,
                     const std::function<bool(const std::string&)>& existeArquivo = {});
