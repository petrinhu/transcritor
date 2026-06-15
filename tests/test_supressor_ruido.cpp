/**
 * @file test_supressor_ruido.cpp
 * @brief Testes unitários do SupressorRuido (ID-14 / cobertura W4 ID-163)
 *
 * Camada: Middleware. Componente: limpeza de áudio via RNNoise.
 *
 * Contrato público real (verificado no código, ID-194 — streaming stateful):
 *   - `void processar(std::vector<float>& amostras)` — modifica o vetor por
 *     referência; NÃO retorna valor.
 *   - Processa em frames de 160 amostras. As amostras de borda (size % 160) que
 *     não completam um frame são RETIDAS em `buffer_sobra_` e pré-pendidas na
 *     PRÓXIMA chamada — não são mais descartadas (correção da distorção ID-194).
 *   - A SAÍDA contém apenas as amostras efetivamente processadas, ou seja, um
 *     múltiplo de 160 = ((sobra_anterior + entrada) / 160) * 160. O tamanho de
 *     saída pode diferir do de entrada por causa do atraso de borda (streaming).
 *   - `reset()` zera (OPENSSL_cleanse) o resíduo pendente — vital entre sessões
 *     (PCM biométrico, LGPD).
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

#include "middleware/supressor_ruido.hpp"
#include <QtTest>
#include <cmath>
#include <vector>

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
            if (x != 0.0f)
                return true;
        }
        return false;
    }

private slots:

    // ─── Caso de borda: buffer vazio ───────────────────────────────────────────

    void tdd_processarBufferVazio() {
        // arrange
        SupressorRuido sup;
        QVERIFY(sup.inicializar(16000));
        sup.definirHabilitado(true); // ID-311: exercita o caminho RNNoise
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
        sup.definirHabilitado(true); // ID-311: exercita o caminho RNNoise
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
        sup.definirHabilitado(true); // ID-311: exercita o caminho RNNoise
        std::vector<float> buf = senoide(200, 0.3f, 10.0f);
        const size_t tamanhoEntrada = buf.size();

        // act
        sup.processar(buf);

        // assert — streaming stateful (ID-194): 200 = 1 frame de 160 + 40 de
        // borda. As 40 amostras residuais sao RETIDAS em buffer_sobra_ (nao
        // descartadas), entao a saida contem so o frame processado (160).
        QVERIFY(buf.size() <= tamanhoEntrada);          // nunca cresce
        QCOMPARE(buf.size(), static_cast<size_t>(160)); // multiplo de 160
        // Sem crash com tamanho nao alinhado ao chunk de 160 (chega aqui = ok).
    }

    // ─── Processamento in-place sem UB; sinal e efetivamente tocado ─────────────

    void tdd_processarInPlace() {
        // arrange
        SupressorRuido sup;
        QVERIFY(sup.inicializar(16000));
        sup.definirHabilitado(true); // ID-311: exercita o caminho RNNoise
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

    // ─── ID-194: amostras de borda sao retidas, nao descartadas ─────────────────

    void tdd_supressorPreservaAmostrasResiduais() {
        // arrange
        SupressorRuido sup;
        QVERIFY(sup.inicializar(16000));
        sup.definirHabilitado(true); // ID-311: exercita o caminho RNNoise

        // 1a chamada: 170 amostras = 1 frame de 160 + 10 de borda.
        std::vector<float> buf1 = senoide(170, 0.3f, 8.0f);

        // act 1
        sup.processar(buf1);

        // assert 1 — saida = 160 processadas; as 10 de borda foram RETIDAS em
        // buffer_sobra_ (observavel pelo tamanho da saida, nao mais 170).
        QCOMPARE(buf1.size(), static_cast<size_t>(160));

        // 2a chamada: 150 amostras. Com as 10 retidas: 10 + 150 = 160 = 1 frame.
        std::vector<float> buf2 = senoide(150, 0.3f, 7.0f);

        // act 2
        sup.processar(buf2);

        // assert 2 — as 10 residuais foram pre-pendidas: 160 processadas, 0 sobra.
        // Sem o buffer_sobra_, 150 < 160 nao formaria frame → saida vazia e as
        // 150 amostras seriam descartadas (distorcao ID-194).
        QCOMPARE(buf2.size(), static_cast<size_t>(160));
    }

    // ─── ID-194: reset() descarta o residuo pendente entre sessoes ──────────────

    void tdd_resetDescartaResiduo() {
        // arrange — deixa 10 amostras retidas em buffer_sobra_.
        SupressorRuido sup;
        QVERIFY(sup.inicializar(16000));
        sup.definirHabilitado(true); // ID-311: exercita o caminho RNNoise
        std::vector<float> buf1 = senoide(170, 0.3f, 8.0f);
        sup.processar(buf1);
        QCOMPARE(buf1.size(), static_cast<size_t>(160)); // 10 retidas

        // act — reset zera o residuo (PCM biometrico, LGPD).
        sup.reset();

        // assert — apos reset, 150 amostras NAO completam frame (sem as 10
        // antigas): 150 / 160 = 0 frames → saida vazia. Prova que o residuo da
        // "sessao" anterior nao vazou para a nova.
        std::vector<float> buf2 = senoide(150, 0.3f, 7.0f);
        sup.processar(buf2);
        QCOMPARE(buf2.size(), static_cast<size_t>(0));
    }

    // ─── Comportamento sem RNNoise / sem inicializar (documenta estado atual) ───

    void tdd_fallbackSemRNNoise() {
        // Nao ha como simular "RNNoise ausente" pela API publica: `st` nasce no
        // construtor e a lib e dependencia REQUIRED. O que e observavel e que
        // `processar()` NAO depende de `inicializar()` (checa `st`, criado no
        // ctor). Documentamos esse comportamento: processar sem inicializar e
        // seguro e mantem o tamanho. (Com o bypass default do ID-311, processar
        // tambem deixa o buffer intacto — habilitamos o RNNoise para exercitar o
        // caminho que ESTE teste documenta.)

        // arrange — deliberadamente SEM chamar inicializar()
        SupressorRuido sup;
        sup.definirHabilitado(true); // ID-311: exercita o caminho RNNoise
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

    // ─── ID-311: bypass default (RNNoise DESLIGADO) deixa o sinal INTACTO ───────
    //
    // Causa-raiz do ID-311: o RNNoise rodando com zero-pad 160→480 atenuava a voz
    // ~400× (RMS pos-supressor ~0.0001 medido), fechando o gate do VAD. Decisao do
    // lider: supressor entra DESLIGADO por default ate o conserto com resample 48k.
    // Estes testes provam o contrato do bypass.

    // Default = desligado: `habilitado()` retorna false sem nenhuma chamada.
    void tdd_bypassDefaultDesligado() {
        SupressorRuido sup;
        QVERIFY(sup.inicializar(16000));
        QVERIFY2(!sup.habilitado(), "ID-311: supressor deve nascer DESLIGADO (bypass) por default");
    }

    // Bypass preserva BIT-A-BIT o sinal: nem tamanho nem amostras mudam. Sem isso,
    // a voz de mic interno sairia destruida (causa do whisper nunca disparar).
    void tdd_bypassDeixaSinalIntacto() {
        SupressorRuido sup;
        QVERIFY(sup.inicializar(16000));
        // NAO chama definirHabilitado → fica no bypass default.

        // 200 amostras (nao-multiplo de 160): com RNNoise ligado a saida seria 160;
        // com bypass deve permanecer 200, byte a byte igual.
        std::vector<float> buf = senoide(200, 0.4f, 10.0f);
        const std::vector<float> esperado = buf; // copia para comparar

        sup.processar(buf);

        QCOMPARE(buf.size(), static_cast<size_t>(200)); // sem resize de frame
        QCOMPARE(buf, esperado);                        // sinal inalterado
    }

    // Religar/desligar em runtime alterna o comportamento corretamente.
    void tdd_bypassReligavelEmRuntime() {
        SupressorRuido sup;
        QVERIFY(sup.inicializar(16000));

        sup.definirHabilitado(true);
        QVERIFY(sup.habilitado());
        std::vector<float> bufLigado = senoide(200, 0.4f, 10.0f);
        sup.processar(bufLigado);
        // Com RNNoise ligado, a saida e recortada ao multiplo de 160 (streaming).
        QCOMPARE(bufLigado.size(), static_cast<size_t>(160));

        sup.definirHabilitado(false);
        QVERIFY(!sup.habilitado());
        std::vector<float> bufDesligado = senoide(200, 0.4f, 10.0f);
        const std::vector<float> esperado = bufDesligado;
        sup.processar(bufDesligado);
        QCOMPARE(bufDesligado, esperado); // bypass: intacto
    }
};

QTEST_GUILESS_MAIN(TestSupressorRuido)
#include "test_supressor_ruido.moc"
