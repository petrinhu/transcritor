/**
 * @file test_supressor_ruido.cpp
 * @brief Testes unitários do SupressorRuido (ID-14 / cobertura W4 ID-163 / ID-372)
 *
 * Camada: Middleware. Componente: limpeza de áudio via rnnoise-nu.
 *
 * Contrato público real (verificado no código, ID-194 — streaming stateful;
 * ID-372 — troca rnnoise vanilla → rnnoise-nu, frame nativo 160→480):
 *   - `void processar(std::vector<float>& amostras)` — modifica o vetor por
 *     referência; NÃO retorna valor.
 *   - Processa em frames de 480 amostras CHEIAS (30ms @16kHz, sem zero-pad —
 *     ver ID-372). As amostras de borda (size % 480) que não completam um
 *     frame são RETIDAS em `buffer_sobra_` e pré-pendidas na PRÓXIMA chamada
 *     — não são descartadas (herda a correção ID-194, agora com kFrame=480).
 *   - A SAÍDA contém apenas as amostras efetivamente processadas, ou seja, um
 *     múltiplo de 480 = ((sobra_anterior + entrada) / 480) * 480. O tamanho de
 *     saída pode diferir do de entrada por causa do atraso de borda (streaming).
 *   - Hard-denoise (ID-372): frames com probabilidade de fala < 10% são
 *     silenciados (zerados), não apenas atenuados pelo filtro.
 *   - Normalização (ID-372): pós-denoise, o bloco de saída é escalado para
 *     atingir 75% do fundo-de-escala do pico ACUMULADO da sessão, nunca
 *     atenuando (ganho mínimo 1.0) nem amplificando além de 32x nem clipando.
 *   - `reset()` zera (OPENSSL_cleanse) o resíduo pendente e o pico da sessão
 *     — vital entre sessões (PCM biométrico, LGPD).
 *   - `processar()` checa `pimpl_->st` (criado no construtor), não um flag de
 *     `inicializar()`. Logo funciona mesmo sem `inicializar()` ter sido chamado.
 *
 * Nota de QA sobre o "fallback gracioso" (tdd_fallbackSemRNNoise):
 *   rnnoise-nu é dependência OBRIGATÓRIA (vendorizada, cmake/RNNoiseNu.cmake).
 *   `st = rnnoise_create(...)` roda no construtor do Impl e, em ambiente
 *   normal, nunca é nullptr. Não existe caminho onde `inicializar()` devolva
 *   false sem manipular o estado interno via PIMPL (struct Impl é privada e
 *   não exposta). Portanto o fallback de passagem ("retorna entrada intacta
 *   quando a lib falta") NÃO está implementado de forma observável pela API
 *   pública. O teste abaixo DOCUMENTA o comportamento atual e marca o gap.
 */

#include "middleware/supressor_ruido.hpp"
#include <QString>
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

    // Sinal fala-símile: soma de harmônicos de pitch (120/240/360Hz) com
    // envelope de amplitude modulada (AM) a 4Hz, simulando a cadência de
    // sílabas. Determinístico e puro (mesma entrada → mesma saída), o que
    // permite regenerar uma janela equivalente de tamanho arbitrário sem
    // guardar cópias (ver tdd_processarPreservaEnergiaDeVoz).
    static std::vector<float> sinalFalaSimile(int n, int taxaAmostragem, float amplitude) {
        std::vector<float> v(static_cast<size_t>(n));
        const float dt = 1.0f / static_cast<float>(taxaAmostragem);
        for (int i = 0; i < n; ++i) {
            const float t = static_cast<float>(i) * dt;
            const float envelope = 0.5f + 0.5f * std::sin(2.0f * 3.14159265f * 4.0f * t);
            const float harmonicos = std::sin(2.0f * 3.14159265f * 120.0f * t) +
                                     std::sin(2.0f * 3.14159265f * 240.0f * t) +
                                     std::sin(2.0f * 3.14159265f * 360.0f * t);
            v[static_cast<size_t>(i)] = amplitude * envelope * harmonicos / 3.0f;
        }
        return v;
    }

    // RMS (raiz da média quadrática) — medida de energia do sinal.
    static float rms(const std::vector<float>& v) {
        if (v.empty())
            return 0.0f;
        double soma = 0.0;
        for (float x : v)
            soma += static_cast<double>(x) * static_cast<double>(x);
        return static_cast<float>(std::sqrt(soma / static_cast<double>(v.size())));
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
        sup.definirHabilitado(true); // ID-311/ID-372: exercita o caminho rnnoise-nu
        std::vector<float> vazio;

        // act
        sup.processar(vazio); // guard `amostras.empty()` retorna cedo

        // assert — continua vazio, sem crash
        QVERIFY(vazio.empty());
    }

    // ─── Frame exato de 480 amostras (chunk nativo do pipeline @16kHz, ID-372) ──

    void tdd_processarFrameExato480() {
        // arrange
        SupressorRuido sup;
        QVERIFY(sup.inicializar(16000));
        sup.definirHabilitado(true); // ID-372: exercita o caminho rnnoise-nu
        std::vector<float> buf = senoide(480, 0.3f, 8.0f);

        // act
        sup.processar(buf);

        // assert — in-place: tamanho preservado e nao-vazio
        QCOMPARE(buf.size(), static_cast<size_t>(480));
        QVERIFY(!buf.empty());
    }

    // ─── Buffer nao-multiplo de 480 (700 amostras) ──────────────────────────────
    //
    // 700 (nao 600) e deliberado: 480 e multiplo exato de 160 (o kFrame
    // ANTIGO, pre-ID-372), entao buffers com resto-mod-480 < 160 dao a MESMA
    // contagem de amostras processadas em ambos os kFrame (coincidencia
    // aritmetica que tornaria o teste insensivel a migracao — "teste-teatro"
    // por acidente). 700 mod 480 = 220 (>=160): com kFrame=480 processa 1
    // frame (480); com o kFrame=160 antigo processaria 4 frames (640). Este
    // teste falha genuinamente em vermelho contra o kFrame=160 antigo.

    void tdd_processarBufferNaoMultiplo() {
        // arrange
        SupressorRuido sup;
        QVERIFY(sup.inicializar(16000));
        sup.definirHabilitado(true); // ID-372: exercita o caminho rnnoise-nu
        std::vector<float> buf = senoide(700, 0.3f, 10.0f);
        const size_t tamanhoEntrada = buf.size();

        // act
        sup.processar(buf);

        // assert — streaming stateful (ID-194, kFrame=480 desde ID-372): 700 =
        // 1 frame de 480 + 220 de borda. As 220 amostras residuais sao
        // RETIDAS em buffer_sobra_ (nao descartadas), entao a saida contem so
        // o frame processado (480).
        QVERIFY(buf.size() <= tamanhoEntrada);          // nunca cresce
        QCOMPARE(buf.size(), static_cast<size_t>(480)); // multiplo de 480
        // Sem crash com tamanho nao alinhado ao chunk de 480 (chega aqui = ok).
    }

    // ─── Processamento in-place sem UB; sinal e efetivamente tocado ─────────────

    void tdd_processarInPlace() {
        // arrange
        SupressorRuido sup;
        QVERIFY(sup.inicializar(16000));
        sup.definirHabilitado(true); // ID-372: exercita o caminho rnnoise-nu
        // Frame cheio (480) garante entrada no loop de processamento.
        std::vector<float> buf = senoide(480, 0.5f, 16.0f);
        QVERIFY(algumNaoZero(buf)); // pre-condicao: entrada nao e toda-zero

        // act — mesmo vetor serve de entrada e saida (assinatura in-place)
        sup.processar(buf);

        // assert — sem realloc (tamanho intacto) e sem crash.
        // rnnoise-nu pode suprimir o sinal (hard-denoise se tratar como
        // ruído) → output pode ser todo-zero; o contrato relevante e size
        // preservado + ausência de UB/crash.
        QCOMPARE(buf.size(), static_cast<size_t>(480));
    }

    // ─── ID-194: amostras de borda sao retidas, nao descartadas (kFrame=480) ────
    //
    // 700/260 (nao 500/460): mesma razao do teste anterior — resto-mod-480
    // >= 160 e necessario para o teste distinguir genuinamente kFrame=480 de
    // kFrame=160 (480 = 3x160 faz varios pares "redondos" coincidirem por
    // acidente aritmetico).

    void tdd_supressorPreservaAmostrasResiduais() {
        // arrange
        SupressorRuido sup;
        QVERIFY(sup.inicializar(16000));
        sup.definirHabilitado(true); // ID-372: exercita o caminho rnnoise-nu

        // 1a chamada: 700 amostras = 1 frame de 480 + 220 de borda.
        std::vector<float> buf1 = senoide(700, 0.3f, 8.0f);

        // act 1
        sup.processar(buf1);

        // assert 1 — saida = 480 processadas; as 220 de borda foram RETIDAS em
        // buffer_sobra_ (observavel pelo tamanho da saida, nao mais 700).
        QCOMPARE(buf1.size(), static_cast<size_t>(480));

        // 2a chamada: 260 amostras. Com as 220 retidas: 220 + 260 = 480 = 1 frame.
        std::vector<float> buf2 = senoide(260, 0.3f, 7.0f);

        // act 2
        sup.processar(buf2);

        // assert 2 — as 220 residuais foram pre-pendidas: 480 processadas, 0 sobra.
        // Sem o buffer_sobra_, 260 < 480 nao formaria frame → saida vazia e as
        // 260 amostras seriam descartadas (distorcao ID-194).
        QCOMPARE(buf2.size(), static_cast<size_t>(480));
    }

    // ─── ID-194: reset() descarta o residuo pendente entre sessoes ──────────────

    void tdd_resetDescartaResiduo() {
        // arrange — deixa 220 amostras retidas em buffer_sobra_.
        SupressorRuido sup;
        QVERIFY(sup.inicializar(16000));
        sup.definirHabilitado(true); // ID-372: exercita o caminho rnnoise-nu
        std::vector<float> buf1 = senoide(700, 0.3f, 8.0f);
        sup.processar(buf1);
        QCOMPARE(buf1.size(), static_cast<size_t>(480)); // 220 retidas

        // act — reset zera o residuo (PCM biometrico, LGPD) e o pico da sessao.
        sup.reset();

        // assert — apos reset, 260 amostras NAO completam frame (sem as 220
        // antigas): 260 / 480 = 0 frames → saida vazia. Prova que o residuo da
        // "sessao" anterior nao vazou para a nova. (Tambem distingue
        // genuinamente do kFrame=160 antigo: 260/160 daria 1 frame = 160,
        // nao 0 — ver comentario do teste anterior.)
        std::vector<float> buf2 = senoide(260, 0.3f, 7.0f);
        sup.processar(buf2);
        QCOMPARE(buf2.size(), static_cast<size_t>(0));
    }

    // ─── Comportamento sem inicializar() (documenta estado atual) ───────────────

    void tdd_fallbackSemRNNoise() {
        // Nao ha como simular "rnnoise-nu ausente" pela API publica: `st`
        // nasce no construtor e a lib e vendorizada/obrigatoria. O que e
        // observavel e que `processar()` NAO depende de `inicializar()`
        // (checa `st`, criado no ctor). Documentamos esse comportamento:
        // processar sem inicializar e seguro e mantem o tamanho quando o
        // buffer e um frame cheio (480). (Com o bypass default do ID-311,
        // processar tambem deixa o buffer intacto — habilitamos o
        // rnnoise-nu para exercitar o caminho que ESTE teste documenta.)

        // arrange — deliberadamente SEM chamar inicializar()
        SupressorRuido sup;
        sup.definirHabilitado(true); // ID-372: exercita o caminho rnnoise-nu
        std::vector<float> buf = senoide(480, 0.4f, 8.0f);
        const size_t tamanhoEntrada = buf.size();

        // act
        sup.processar(buf); // nao deve crashar mesmo sem inicializar()

        // assert — tamanho preservado (frame cheio, sem residuo), sem crash.
        QCOMPARE(buf.size(), tamanhoEntrada);

        // GAP DE QA (W4/ID-163): o "fallback gracioso de passagem" descrito na
        // spec (retornar a entrada intacta quando a lib rnnoise-nu faltar) NAO
        // esta implementado de forma testavel pela API publica — `inicializar()`
        // nao governa `processar()`, e o struct Impl e privado/nao-injetavel.
        // Para tornar isso verificavel seria preciso uma porta (DIP) que
        // permita injetar um backend ausente/fake. Registrar como item de
        // pendencia.
        QEXPECT_FAIL("",
                     "ID-163: fallback de passagem sem rnnoise-nu nao e observavel pela API "
                     "publica (sem porta/DIP para injetar backend ausente).",
                     Continue);
        QVERIFY2(false, "fallback gracioso sem rnnoise-nu nao implementado/observavel");
    }

    // ─── ID-311/ID-372: bypass default (supressor DESLIGADO) deixa o sinal ─────
    // ─── INTACTO ─────────────────────────────────────────────────────────────
    //
    // Causa-raiz do ID-311: a rnnoise vanilla com zero-pad 160→480 atenuava a
    // voz ~400x (RMS pos-supressor ~0.0001 medido), fechando o gate do VAD.
    // ID-372 troca a lib por rnnoise-nu (sample rate configuravel, sem
    // zero-pad), o que elimina a causa-raiz medida, mas o default PERMANECE
    // desligado ate a thread principal religar com medicao de audio real.
    // Estes testes provam o contrato do bypass.

    // Default = desligado: `habilitado()` retorna false sem nenhuma chamada.
    void tdd_bypassDefaultDesligado() {
        SupressorRuido sup;
        QVERIFY(sup.inicializar(16000));
        QVERIFY2(!sup.habilitado(),
                 "ID-311/ID-372: supressor deve nascer DESLIGADO (bypass) por default");
    }

    // Bypass preserva BIT-A-BIT o sinal: nem tamanho nem amostras mudam. Sem
    // isso, a voz de mic interno sairia destruida (causa do whisper nunca
    // disparar). Nome alinhado ao pedido do CTO no brief do ID-372.
    void tdd_processarBypassIntactoQuandoDesligado() {
        SupressorRuido sup;
        QVERIFY(sup.inicializar(16000));
        // NAO chama definirHabilitado → fica no bypass default.

        // 500 amostras (nao-multiplo de 480): com rnnoise-nu ligado a saida
        // seria 480; com bypass deve permanecer 500, byte a byte igual.
        std::vector<float> buf = senoide(500, 0.4f, 10.0f);
        const std::vector<float> esperado = buf; // copia para comparar

        sup.processar(buf);

        QCOMPARE(buf.size(), static_cast<size_t>(500)); // sem resize de frame
        QCOMPARE(buf, esperado);                        // sinal inalterado
    }

    // Religar/desligar em runtime alterna o comportamento corretamente.
    void tdd_bypassReligavelEmRuntime() {
        SupressorRuido sup;
        QVERIFY(sup.inicializar(16000));

        sup.definirHabilitado(true);
        QVERIFY(sup.habilitado());
        std::vector<float> bufLigado = senoide(500, 0.4f, 10.0f);
        sup.processar(bufLigado);
        // Com rnnoise-nu ligado, a saida e recortada ao multiplo de 480 (streaming).
        QCOMPARE(bufLigado.size(), static_cast<size_t>(480));

        sup.definirHabilitado(false);
        QVERIFY(!sup.habilitado());
        std::vector<float> bufDesligado = senoide(500, 0.4f, 10.0f);
        const std::vector<float> esperado = bufDesligado;
        sup.processar(bufDesligado);
        QCOMPARE(bufDesligado, esperado); // bypass: intacto
    }

    // ─── ID-372: streaming residuo < 480 (frame nativo cheio, sem zero-pad) ────

    void tdd_sobraStreamingResiduoMenorQue480() {
        SupressorRuido sup;
        QVERIFY(sup.inicializar(16000));
        sup.definirHabilitado(true);

        // 1a chamada: 1000 amostras = 2 frames de 480 (960) + 40 de borda.
        std::vector<float> buf1 = senoide(1000, 0.3f, 20.0f);
        sup.processar(buf1);
        QCOMPARE(buf1.size(), static_cast<size_t>(960)); // 2 frames completos, 40 retidas

        // 2a chamada: 440 amostras. Com as 40 retidas: 40 + 440 = 480 = 1 frame cheio.
        std::vector<float> buf2 = senoide(440, 0.3f, 10.0f);
        sup.processar(buf2);
        QCOMPARE(buf2.size(), static_cast<size_t>(480));
    }

    // ─── ID-372: preserva energia de voz (mata a regressao do bug ID-311) ──────

    void tdd_processarPreservaEnergiaDeVoz() {
        SupressorRuido sup;
        QVERIFY(sup.inicializar(16000));
        sup.definirHabilitado(true);

        // Sinal fala-simile de 1s @16kHz.
        std::vector<float> buf = sinalFalaSimile(16000, 16000, 0.3f);

        sup.processar(buf);
        const size_t tamanhoSaida = buf.size(); // trunca ao multiplo de 480 (streaming)
        QVERIFY(tamanhoSaida > 0);

        // RMS da entrada e comparado sobre a MESMA janela temporal que saiu
        // processada (funcao deterministica: regenerar com o mesmo tamanho
        // reproduz exatamente as amostras correspondentes, sem guardar copia).
        const std::vector<float> entradaEquivalente =
            sinalFalaSimile(static_cast<int>(tamanhoSaida), 16000, 0.3f);
        const float rmsEntrada = rms(entradaEquivalente);
        const float rmsSaida = rms(buf);

        QVERIFY(rmsEntrada > 0.0f); // pre-condicao: sinal de entrada nao e silencio

        // Threshold frouxo (10x, nao exige precisao do modelo neural): mata a
        // regressao do bug ID-311 (atenuacao ~400x → razao ~0.0025).
        const QString msg = QString("RMS saida=%1 entrada=%2 razao=%3")
                                .arg(rmsSaida)
                                .arg(rmsEntrada)
                                .arg(rmsSaida / rmsEntrada);
        QVERIFY2(rmsSaida >= 0.1f * rmsEntrada, qPrintable(msg));
    }

    // ─── ID-372: politica pura de ganho de normalizacao (75% do pico) ──────────

    void tdd_ganhoNormalizacaoAlvo75PorCento() {
        QCOMPARE(SupressorRuido::calcularGanhoNormalizacao(0.2f), 3.75f);
    }

    void tdd_ganhoNormalizacaoClampMaximo32x() {
        QCOMPARE(SupressorRuido::calcularGanhoNormalizacao(0.01f), 32.0f);
    }

    void tdd_ganhoNormalizacaoNuncaAtenua() {
        QCOMPARE(SupressorRuido::calcularGanhoNormalizacao(0.9f), 1.0f);
    }
};

QTEST_GUILESS_MAIN(TestSupressorRuido)
#include "test_supressor_ruido.moc"
