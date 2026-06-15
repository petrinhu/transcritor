/**
 * @file test_normalizador_audio.cpp
 * @brief Testes unitários do NormalizadorAudio (AGC) — cobertura W4 ID-165.
 *
 * Camada: Middleware. Componente: Automatic Gain Control (AGC) com proteção
 * contra clipping e suavização de ganho.
 *
 * Contrato público real (verificado no código em src/middleware/normalizador_audio.cpp):
 *   - `void normalizar(std::vector<float>& dados)` — IN-PLACE, assinatura void.
 *     Modifica o vetor por referência; o tamanho NUNCA muda (loop `for (auto& s : dados)`).
 *   - Buffer vazio: `if (dados.empty()) return;` — early-return, no-op seguro.
 *   - Cada amostra de saída é `std::clamp(s * ganho, -1.0f, 1.0f)` → SEMPRE em [-1, 1].
 *   - `float getRmsAtual(const std::vector<float>&) const` — RMS em double, retorna float.
 *   - `void setAlvoDb(float)` — recalcula `alvoLinear = 10^(db/20)`.
 *
 * COMPORTAMENTO DA SUAVIZAÇÃO (crítico para os testes de amplitude):
 *   `ganhoAtual` é estado interno persistente entre chamadas, inicializado em 1.0f.
 *   Cada `normalizar()` move o ganho apenas SUAVIZACAO=5% em direção ao fatorAlvo:
 *       ganhoAtual = ganhoAtual*0.95 + fatorAlvo*0.05
 *   Logo, numa ÚNICA passada o ganho não atinge o alvo — converge ao longo de
 *   muitas chamadas. Os testes refletem o comportamento de UMA passada (ou de N
 *   passadas, quando declarado), não o regime estacionário do alvo -16dB.
 *
 *   - Silêncio (rms < 0.001): ganho relaxa em direção a 1.0; sinal de zeros
 *     permanece zero (0 * qualquer = 0). Não há amplificação de ruído.
 *   - Amplitude baixa (rms abaixo do alvo): fatorAlvo > 1 → ganho cresce acima de
 *     1.0 já na 1ª passada → AGC AMPLIFICA (RMS de saída > RMS de entrada).
 *   - Amplitude máxima (1.0): fatorAlvo < 1, mas a suavização mantém ganho ~1.0 na
 *     1ª passada; o clamp em [-1,1] garante que nenhuma amostra ultrapasse 1.0.
 *
 * NOTA QA — calcularFatorGanho() é DEAD CODE:
 *   `float calcularFatorGanho(float) const` é declarado (hpp:36) e definido
 *   (cpp:63) mas NUNCA chamado em lugar nenhum (grep no repo inteiro retorna só
 *   declaração + definição; janela_principal.cpp usa NormalizadorAudio mas não
 *   esse método privado). A lógica que ele implementaria está DUPLICADA inline
 *   dentro de normalizar() (cpp linhas 36-37). Sendo privado, não é invocável
 *   pelo teste — o gap é documentado em tdd_calcularFatorGanhoDeadCode via
 *   QEXPECT_FAIL (registra a dívida sem reprovar a suite).
 */

#include "middleware/normalizador_audio.hpp"
#include <QtTest>
#include <cmath>
#include <vector>

class TestNormalizadorAudio : public QObject {
    Q_OBJECT

private:
    // Gera n amostras com o mesmo valor constante.
    static std::vector<float> constante(int n, float valor) {
        return std::vector<float>(static_cast<size_t>(n), valor);
    }

    // Verdadeiro se TODAS as amostras são finitas (sem NaN, sem +/-inf).
    static bool todasFinitas(const std::vector<float>& v) {
        for (float x : v) {
            if (!std::isfinite(x))
                return false;
        }
        return true;
    }

    // RMS de referência calculado no teste (independente da implementação).
    static float rms(const std::vector<float>& v) {
        if (v.empty())
            return 0.0f;
        double soma = 0.0;
        for (float x : v)
            soma += static_cast<double>(x) * static_cast<double>(x);
        return static_cast<float>(std::sqrt(soma / static_cast<double>(v.size())));
    }

private slots:

    // ─── Caso de borda: buffer vazio ────────────────────────────────────────────

    // normalizar(vazio) deve ser no-op seguro: não crasha e mantém vazio.
    void tdd_normalizarBufferVazio() {
        NormalizadorAudio norm;
        std::vector<float> dados; // size == 0

        norm.normalizar(dados); // não deve crashar (early-return interno)

        QVERIFY(dados.empty());
        QCOMPARE(dados.size(), static_cast<size_t>(0));
    }

    // ─── Silêncio: zeros entram, zeros saem (sem NaN/inf) ───────────────────────

    // 160 amostras de 0.0f → saída de zeros, finita. AGC não pode fabricar sinal
    // a partir do silêncio (e 0 * ganho == 0 sempre).
    void tdd_normalizarSilencio() {
        NormalizadorAudio norm;
        std::vector<float> dados = constante(160, 0.0f);

        norm.normalizar(dados);

        QCOMPARE(dados.size(), static_cast<size_t>(160));
        QVERIFY2(todasFinitas(dados), "Saída contém NaN ou inf no caminho de silêncio");
        for (float s : dados) {
            QCOMPARE(s, 0.0f);
        }
    }

    // ─── Amplitude máxima: clamp protege contra clipping ────────────────────────

    // 160 amostras de 1.0f → toda amostra de saída ≤ 1.0f (e ≥ -1.0f).
    // Prova que o std::clamp(s*ganho, -1, 1) limita a excursão.
    void tdd_normalizarAmplitudeMaxima() {
        NormalizadorAudio norm;
        std::vector<float> dados = constante(160, 1.0f);

        norm.normalizar(dados);

        QCOMPARE(dados.size(), static_cast<size_t>(160));
        QVERIFY2(todasFinitas(dados), "Saída contém NaN ou inf na amplitude máxima");
        for (float s : dados) {
            QVERIFY2(s <= 1.0f, "Amostra ultrapassou +1.0 (clamp superior falhou)");
            QVERIFY2(s >= -1.0f, "Amostra abaixo de -1.0 (clamp inferior falhou)");
        }
    }

    // ─── Amplitude baixa: AGC amplifica em direção ao alvo ──────────────────────

    // 160 amostras de 0.1f (RMS 0.1, abaixo do alvo linear ~0.158).
    // Como fatorAlvo = 0.158/0.1 ≈ 1.58 > 1, o ganho suavizado já cresce acima de
    // 1.0 na 1ª passada → RMS de saída ESTRITAMENTE maior que o de entrada.
    // (AGC É real; não é passthrough — mas a suavização de 5%/chamada faz o ganho
    //  numa única passada ser modesto, ~1.03x, não o alvo cheio.)
    void tdd_normalizarAmplitudeBaixa() {
        NormalizadorAudio norm;
        std::vector<float> dados = constante(160, 0.1f);
        const float rmsEntrada = rms(dados);

        norm.normalizar(dados);

        QCOMPARE(dados.size(), static_cast<size_t>(160));
        QVERIFY2(todasFinitas(dados), "Saída contém NaN ou inf na amplitude baixa");

        const float rmsSaida = rms(dados);
        QVERIFY2(rmsSaida > rmsEntrada,
                 qPrintable(QStringLiteral("AGC não amplificou sinal abaixo do alvo: "
                                           "rmsEntrada=%1 rmsSaida=%2")
                                .arg(static_cast<double>(rmsEntrada))
                                .arg(static_cast<double>(rmsSaida))));
        // Sanidade: ainda dentro do limite de clipping.
        for (float s : dados) {
            QVERIFY(s <= 1.0f && s >= -1.0f);
        }
    }

    // ─── Dead code: calcularFatorGanho() ────────────────────────────────────────

    // calcularFatorGanho(float) é privado e NUNCA chamado (grep no repo:
    // só declaração hpp:36 + definição cpp:63). A lógica está duplicada inline em
    // normalizar(). Por ser privado, não é invocável daqui — documentamos a dívida
    // com QEXPECT_FAIL para não reprovar a suite, mas deixar o rastro visível.
    void tdd_calcularFatorGanhoDeadCode() {
        QEXPECT_FAIL("",
                     "calcularFatorGanho(float) é dead code: privado, zero call sites, "
                     "lógica duplicada inline em normalizar() (cpp:36-37). "
                     "Remover o método ou refatorar normalizar() para usá-lo.",
                     Continue);
        QVERIFY2(false, "calcularFatorGanho é dead code (ver ID-165 / nota QA no topo do arquivo)");
    }

    // ─── Invariante de tamanho: in-place 1:1 ────────────────────────────────────

    // normalizar(200 amostras) → output.size() == 200. O processamento é in-place
    // e nunca adiciona/remove amostras (loop range-based sobre o próprio vetor).
    void tdd_normalizarTamanhoPreservado() {
        NormalizadorAudio norm;
        std::vector<float> dados = constante(200, 0.3f);

        norm.normalizar(dados);

        QCOMPARE(dados.size(), static_cast<size_t>(200));
        QVERIFY2(todasFinitas(dados), "Saída contém NaN ou inf");
    }
};

QTEST_MAIN(TestNormalizadorAudio)
#include "test_normalizador_audio.moc"
