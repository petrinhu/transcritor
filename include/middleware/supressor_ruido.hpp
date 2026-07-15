#pragma once

#include <memory>
#include <vector>

#include "foundation/ISupressorRuido.hpp" // ID-229: implementa a porta de pipeline

/**
 * @class SupressorRuido
 * @brief Remove ruído de fundo preservando a voz usando rnnoise-nu
 *
 * Camada: Middleware
 * Responsabilidade: Limpeza de áudio em tempo real
 */
class SupressorRuido : public ISupressorRuido {
public:
    SupressorRuido();
    ~SupressorRuido();

    /**
     * @brief Inicializa o supressor
     * @param taxaAmostragem Taxa do áudio de entrada (ex: 16000)
     */
    bool inicializar(int taxaAmostragem);

    /**
     * @brief Processa um bloco de áudio e remove o ruído
     * @param amostras Vetor de amostras float (modificado in-place)
     *
     * ID-311/ID-372: se o supressor estiver DESLIGADO (default, ver
     * definirHabilitado), retorna cedo deixando `amostras` intacto — sem
     * rnnoise-nu, sem redimensionar.
     */
    void processar(std::vector<float>& amostras) override;

    /**
     * @brief Liga/desliga o estágio de supressão rnnoise-nu.
     * @param habilitado true para processar; false (default) = bypass.
     *
     * ID-311 (causa-raiz, histórico): a rnnoise vanilla é fixa em 48kHz/480
     * amostras por frame; alimentá-la com 16kHz/160 amostras via zero-padding
     * NÃO é resample — a FFT via 2/3 de silêncio, classifica como ruído e
     * suprime a VOZ (saída medida ~400x atenuada → VAD nunca abre, whisper
     * nunca dispara).
     *
     * ID-372 (correção): trocamos a dependência pela rnnoise-nu
     * (github.com/GregorR/rnnoise-nu, BSD-3-Clause, vendorizada em
     * cmake/RNNoiseNu.cmake), que expõe RNNOISE_PARAM_SAMPLE_RATE — o frame
     * passa a ser 480 amostras CHEIAS a 16kHz (30ms), sem zero-pad, igual ao
     * caminho do Speech Note/dsnote (paridade). O default PERMANECE `false`:
     * a troca de biblioteca elimina a causa-raiz medida, mas ninguém entra em
     * produção sem medição com áudio real — religar é decisão da thread
     * principal após medir RMS/CER com o novo backend. Setter fica só no
     * concreto — a porta ISupressorRuido permanece mínima (ISP); o
     * composition root configura.
     */
    void definirHabilitado(bool habilitado);

    /**
     * @brief Consulta se o estágio RNNoise está ligado (predicado).
     */
    [[nodiscard]] bool habilitado() const;

    /**
     * @brief Descarta amostras residuais pendentes (fim/limite de sessão)
     *
     * Zera com OPENSSL_cleanse o buffer de sobra de PCM biométrico. Deve ser
     * chamado entre sessões para evitar que áudio de um paciente vaze para o
     * processamento do próximo (LGPD).
     */
    void reset();

    /**
     * @brief Política pura de ganho de normalização pós-denoise (ID-372).
     * @param pico Amplitude de pico corrente da sessão (valor absoluto, > 0).
     * @return Ganho a multiplicar nas amostras: alvo = 75% do fundo-de-escala,
     *         nunca abaixo de 1.0 (nunca atenua), nunca acima de 32.0
     *         (amplificação máxima) e nunca resultando em clipping (recalcula
     *         para `1.0f/pico` se o alvo de 32x ainda estourar 1.0).
     *
     * Extraída como função estática pura (sem estado, sem I/O) para ser
     * testável isoladamente sem depender do PIMPL nem de áudio real — mesma
     * política do denoiser do Speech Note/dsnote (exemplo/dsnote-latest/src/
     * denoiser.cpp, denoiser::normalize_audio), reescrita em ponto flutuante.
     */
    [[nodiscard]] static float calcularGanhoNormalizacao(float pico);

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};
