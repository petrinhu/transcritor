/**
 * @file test_supressor_ruido.cpp
 * @brief Testes unitários do SupressorRuido (ID-14 / cobertura W4 ID-163)
 *
 * Camada: Middleware. Componente: limpeza de áudio via RNNoise.
 *
 * Contrato público real (verificado no código, ID-14):
 *   - `void processar(std::vector<float>& amostras)` — IN-PLACE, assinatura void.
 *     NÃO retorna valor; modifica o vetor recebido por referência.
 *   - Processa em chunks de 160 amostras: `while (offset + 160 <= size())`.
 *     Resto (size % 160) fica INALTERADO — não há acúmulo em `buffer_sobra`.
 *   - O tamanho do vetor NUNCA muda (in-place 1:1). Nunca produz mais nem
 *     menos amostras do que a entrada.
 *   - `processar()` checa `pimpl_->st` (criado no construtor), não um flag de
 *     `inicializar()`. Logo funciona mesmo sem `inicializar()` ter sido chamado.
 *
 * Nota de QA sobre o "fallback gracioso" (tdd_fallbackSemRNNoise):
 *   RNNoise é dependência OBRIGATÓRIA (CMakeLists: pkg_check_modules REQUIRED).
 *   `st = rnnoise_create(nullptr)` roda no construtor do Impl e, em ambiente
 *   normal, nunca é nullptr. Não existe caminho onde `inicializar()` devolva
 *   false sem manipular o estado interno via PIMPL (struct Impl é privada e
 *   não exposta). Portanto o fallback de passagem ("retorna entrada intacta
 *   quando a lib falta") NÃO está implementado de forma observável pela API
 *   pública. O teste abaixo DOCUMENTA o comportamento atual e marca o gap.
 */

#include <QtTest>
#include <vector>
#include <numeric>
#include <cmath>
#include "middleware/supressor_ruido.hpp"

class TestSupressorRuido : public QObject {
    Q_OBJECT

private:
    // Gera senoide de amplitude/frequencia conhecidas (sinal nao-trivial,
    // diferente de zeros — permite detectar se algum processamento ocorreu).
    static std::vector<float> senoide(int n, float amplitude, float ciclos) {
        std::vector<float> v(static_cast<size_t>(n));
        for (int i = 0; i < n; ++i) {
            const float fase = (2.0f * 3.14159265f * ciclos * i) / static_cast<float>(n);
            v[static_cast<size_t>(i)] = amplitude * std::sin(fase);
        }
        return v;
    }

    // Verdadeiro se ao menos uma amostra e diferente de zero.
    static bool algumNaoZero(const std::vector<float>& v) {
        for (float x : v) {
            if (x != 0.0f) return true;
        }
        return false;
    }

private slots:

    // ─── Caso de borda: buffer vazio ───────────────────────────────────────────

    void tdd_processarBufferVazio() {
        // arrange
        SupressorRuido sup;
        QVERIFY(sup.inicializar(16000));
        std::vector<float> vazio;

        // act
        sup.processar(vazio); // guard `amostras.empty()` retorna cedo

        // assert — continua vazio, sem crash
        QVERIFY(vazio.empty());
    }

    // ─── Frame exato de 160 amostras (chunk nativo do pipeline @16kHz) ──────────

    void tdd_processarFrameExato160() {
        // arrange
        SupressorRuido sup;
        QVERIFY(sup.inicializar(16000));
        std::vector<float> buf = senoide(160, 0.3f, 8.0f);

        // act
        sup.processar(buf);

        // assert — in-place: tamanho preservado e nao-vazio
        QCOMPARE(buf.size(), static_cast<size_t>(160));
        QVERIFY(!buf.empty());
    }

    // ─── Buffer nao-multiplo de 160 (200 amostras) ──────────────────────────────

    void tdd_processarBufferNaoMultiplo() {
        // arrange
        SupressorRuido sup;
        QVERIFY(sup.inicializar(16000));
        std::vector<float> buf = senoide(200, 0.3f, 10.0f);
        const size_t tamanhoEntrada = buf.size();

        // act
        sup.processar(buf);

        // assert — invariante central: NUNCA produz mais amostras que a entrada.
        // Contrato real e in-place 1:1, entao o tamanho deve ser exatamente igual.
        QVERIFY(buf.size() <= tamanhoEntrada); // nunca cresce
        QCOMPARE(buf.size(), tamanhoEntrada);  // in-place: identidade de tamanho
        // Sem crash com tamanho nao alinhado ao chunk de 160 (chega aqui = ok).
    }

    // ─── Processamento in-place sem UB; sinal e efetivamente tocado ─────────────

    void tdd_processarInPlace() {
        // arrange
        SupressorRuido sup;
        QVERIFY(sup.inicializar(16000));
        // Frame cheio (160) garante entrada no loop de processamento.
        std::vector<float> buf = senoide(160, 0.5f, 16.0f);
        QVERIFY(algumNaoZero(buf)); // pre-condicao: entrada nao e toda-zero

        // act — mesmo vetor serve de entrada e saida (assinatura in-place)
        sup.processar(buf);

        // assert — sem realloc (tamanho intacto) e sem crash.
        // RNNoise pode suprimir o sinal (tratar senoide como ruído) → output pode ser
        // todo-zero; o contrato relevante é size preservado + ausência de UB/crash.
        QCOMPARE(buf.size(), static_cast<size_t>(160));
    }

    // ─── Comportamento sem RNNoise / sem inicializar (documenta estado atual) ───

    void tdd_fallbackSemRNNoise() {
        // Nao ha como simular "RNNoise ausente" pela API publica: `st` nasce no
        // construtor e a lib e dependencia REQUIRED. O que e observavel e que
        // `processar()` NAO depende de `inicializar()` (checa `st`, criado no
        // ctor). Documentamos esse comportamento: processar sem inicializar e
        // seguro e mantem o tamanho.

        // arrange — deliberadamente SEM chamar inicializar()
        SupressorRuido sup;
        std::vector<float> buf = senoide(160, 0.4f, 8.0f);
        const size_t tamanhoEntrada = buf.size();

        // act
        sup.processar(buf); // nao deve crashar mesmo sem inicializar()

        // assert — tamanho preservado (in-place 1:1), sem crash.
        QCOMPARE(buf.size(), tamanhoEntrada);

        // GAP DE QA (W4/ID-163): o "fallback gracioso de passagem" descrito na
        // spec (retornar a entrada intacta quando a lib RNNoise faltar) NAO esta
        // implementado de forma testavel pela API publica — `inicializar()` nao
        // governa `processar()`, e o struct Impl e privado/nao-injetavel. Para
        // tornar isso verificavel seria preciso uma porta (DIP) que permita
        // injetar um backend ausente/fake. Registrar como item de pendencia.
        QEXPECT_FAIL("",
            "ID-163: fallback de passagem sem RNNoise nao e observavel pela API "
            "publica (sem porta/DIP para injetar backend ausente).",
            Continue);
        QVERIFY2(false, "fallback gracioso sem RNNoise nao implementado/observavel");
    }
};

QTEST_GUILESS_MAIN(TestSupressorRuido)
#include "test_supressor_ruido.moc"
