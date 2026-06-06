#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// FftReal — wrapper RAII para FFT real→complexo (r2c) sobre pocketfft (BSD-3).
//
// CONTEXTO (ADR-0006 / tarefa A1): substitui a FFTW3/FFTW3F (GPL-2.0-or-later,
// sem exceção de linkagem), que contaminava a licença PolyForm Noncommercial do
// projeto. pocketfft é a engine de FFT do numpy/scipy — máxima fidelidade
// numérica, header-only, BSD-3-Clause.
//
// SEMÂNTICA (equivalente bit-a-bit à FFTW r2c não-normalizada):
//   - r2c de tamanho N → (N/2 + 1) bins complexos.
//   - fct = 1.0  → SEM normalização (idêntico à convenção da FFTW).
//   - forward = true → expoente negativo  exp(-2πi·k·n/N)  (igual FFTW_FORWARD).
//   - A entrada NÃO é destruída (data_in é `const`) → equivale a
//     FFTW_PRESERVE_INPUT, que o featurizer/STFT dependiam.
//
// USO típico (featurizer):
//   utils::FftReal<float> fft(512);
//   fft.execute(janela.data());            // janela: N floats (não modificada)
//   for (int k = 0; k < fft.numBins(); ++k) {
//       float re = fft.real(k), im = fft.imag(k);
//       power[k] = re*re + im*im;
//   }
//
// Camada: Utils (primitiva). Sem dependência de domínio. Rule of Zero
// (std::vector cuida de toda a memória — zero raw owning, zero free manual).
// ─────────────────────────────────────────────────────────────────────────────

#include "pocketfft_hdronly.h"

#include <complex>
#include <cstddef>
#include <type_traits>
#include <vector>

namespace utils {

/**
 * @brief FFT real→complexo de tamanho fixo N, com buffer de saída reusável.
 *
 * @tparam T float ou double (precisão da transformada).
 *
 * Substitui o par (fftwf_plan + fftwf_malloc) / (fftw_plan + fftw_malloc) do
 * pipeline. Diferente da FFTW, pocketfft não precisa de "plano" persistente:
 * o custo de planejamento é amortizado internamente e a chamada é stateless;
 * mantemos apenas o buffer de saída como membro para evitar realocação por frame.
 */
template <typename T>
class FftReal {
    static_assert(std::is_same_v<T, float> || std::is_same_v<T, double>,
                  "FftReal só suporta float ou double.");

public:
    /// @param n tamanho da transformada (n_fft). Deve ser > 0.
    explicit FftReal(std::size_t n)
        : n_(n)
        , numBins_(n / 2 + 1)
        , out_(numBins_)
    {}

    /// Número de bins complexos produzidos: N/2 + 1.
    [[nodiscard]] int numBins() const noexcept { return static_cast<int>(numBins_); }

    /// Tamanho da transformada (N).
    [[nodiscard]] std::size_t size() const noexcept { return n_; }

    /**
     * @brief Executa a r2c sobre `in` (N amostras reais). NÃO modifica `in`.
     *
     * Resultado fica acessível via real(k)/imag(k) ou bins() até a próxima
     * chamada de execute(). Convenção FFTW não-normalizada (fct = 1).
     */
    void execute(const T* in) {
        const pocketfft::shape_t  shape{n_};
        const pocketfft::stride_t strideIn{static_cast<std::ptrdiff_t>(sizeof(T))};
        const pocketfft::stride_t strideOut{
            static_cast<std::ptrdiff_t>(sizeof(std::complex<T>))};
        pocketfft::r2c(shape, strideIn, strideOut, /*axis=*/0, /*forward=*/true,
                       in, out_.data(), /*fct=*/static_cast<T>(1));
    }

    /// Parte real do bin k (0 <= k < numBins()).
    [[nodiscard]] T real(int k) const noexcept { return out_[static_cast<std::size_t>(k)].real(); }
    /// Parte imaginária do bin k (0 <= k < numBins()).
    [[nodiscard]] T imag(int k) const noexcept { return out_[static_cast<std::size_t>(k)].imag(); }

    /// Acesso direto ao buffer complexo de saída (numBins() elementos).
    [[nodiscard]] const std::complex<T>* bins() const noexcept { return out_.data(); }

private:
    std::size_t                   n_;
    std::size_t                   numBins_;
    std::vector<std::complex<T>>  out_;  // RAII: libera sozinho (Rule of Zero).
};

}  // namespace utils
