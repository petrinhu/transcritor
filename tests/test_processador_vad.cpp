/**
 * @file test_processador_vad.cpp
 * @brief Testes unitários do ProcessadorVAD
 *
 * Cobertura: inicialização, detecção RMS, hangover, sensibilidade,
 *            extração de segmentos, casos de borda (vazio, sem init).
 */

#include "middleware/processador_vad.hpp"
#include <QtTest>
#include <cmath>

class TestProcessadorVAD : public QObject {
    Q_OBJECT

private:
    // Gera vetor de amostras com amplitude constante
    static std::vector<float> amostras(int n, float amplitude) {
        return std::vector<float>(n, amplitude);
    }

private slots:

    // ─── Inicialização ───────────────────────────────────────────────────────

    void tdd_InicializacaoPadrao() {
        ProcessadorVAD vad;
        QVERIFY(vad.inicializar());
    }

    void tdd_InicializacaoComSampleRate() {
        ProcessadorVAD vad;
        QVERIFY(vad.inicializar(16000));
        QVERIFY(vad.inicializar(8000));
        QVERIFY(vad.inicializar(44100));
    }

    void tdd_DetectarVozSemInicializar() {
        ProcessadorVAD vad; // Não inicializado
        QVERIFY(!vad.detectarVoz(amostras(480, 0.5f)));
    }

    // ─── Detecção de Voz ─────────────────────────────────────────────────────

    void tdd_DetectarVozSilencioTotal() {
        ProcessadorVAD vad;
        vad.inicializar();
        // Zeros → RMS=0, abaixo do threshold → silêncio
        QVERIFY(!vad.detectarVoz(amostras(480, 0.0f)));
    }

    void tdd_DetectarVozSinalAlto() {
        ProcessadorVAD vad;
        vad.inicializar();
        // Amplitude 0.5f → RMS=0.5, bem acima do threshold padrão (0.05) → voz
        QVERIFY(vad.detectarVoz(amostras(480, 0.5f)));
    }

    void tdd_DetectarVozAmostraVazia() {
        ProcessadorVAD vad;
        vad.inicializar();
        QVERIFY(!vad.detectarVoz({}));
    }

    void tdd_DetectarVozSinalFracoAbaixoThreshold() {
        ProcessadorVAD vad;
        vad.inicializar();
        // 0.04f < ruídoFundo(0.01) + threshold(0.05) = 0.06 → silêncio
        QVERIFY(!vad.detectarVoz(amostras(480, 0.04f)));
    }

    void tdd_DetectarVozSinalAcimaThreshold() {
        ProcessadorVAD vad;
        vad.inicializar();
        // 0.1f > 0.01 + 0.05 = 0.06 → voz
        QVERIFY(vad.detectarVoz(amostras(480, 0.1f)));
    }

    // ─── Hangover (Hysteresis) ────────────────────────────────────────────────

    void tdd_HangoverMantemVozAtiva() {
        ProcessadorVAD vad;
        vad.inicializar();

        // 1. Detecta voz (ativa hangover de 15 frames)
        QVERIFY(vad.detectarVoz(amostras(480, 0.5f)));

        // 2. Frame de silêncio: hangover ainda ativo → retorna true
        QVERIFY(vad.detectarVoz(amostras(480, 0.0f)));
    }

    void tdd_HangoverExpirado() {
        ProcessadorVAD vad;
        vad.inicializar();

        // Ativa hangover
        vad.detectarVoz(amostras(480, 0.5f));

        // Drena os 15 frames de hangover com silêncio
        for (int i = 0; i < 16; ++i) {
            vad.detectarVoz(amostras(480, 0.0f));
        }

        // Após hangover expirado → silêncio real
        QVERIFY(!vad.detectarVoz(amostras(480, 0.0f)));
    }

    // ─── Sensibilidade ────────────────────────────────────────────────────────

    void tdd_SensibilidadeMaxima() {
        ProcessadorVAD vad;
        vad.inicializar();
        // setSensibilidade(1.0) → threshold interno = 0.0
        // Qualquer sinal acima do ruído de fundo (~0.01) é detectado
        vad.setSensibilidade(1.0f);
        // 0.1f >> 0.01 (ruído estimado) → voz
        QVERIFY(vad.detectarVoz(amostras(480, 0.1f)));
    }

    void tdd_SensibilidadeMinima() {
        ProcessadorVAD vad;
        vad.inicializar();
        // setSensibilidade(0.0) → threshold interno = 0.2 (máxima resistência)
        // sinal 0.1f < ruídoFundo(~0.01) + 0.2 = 0.21 → silêncio
        vad.setSensibilidade(0.0f);
        QVERIFY(!vad.detectarVoz(amostras(480, 0.1f)));
    }

    void tdd_SensibilidadeLimiteClamp() {
        ProcessadorVAD vad;
        vad.inicializar();
        // Não deve crashar com valores fora de [0,1]
        vad.setSensibilidade(2.0f);
        vad.setSensibilidade(-1.0f);
        QVERIFY(true); // Sobreviveu
    }

    // ─── Extração de Segmentos ───────────────────────────────────────────────

    void tdd_ExtrairSegmentosSilencioTotal() {
        ProcessadorVAD vad;
        vad.inicializar(16000);
        // 1 segundo de silêncio → nenhum segmento
        auto segs = vad.extrairSegmentosVoz(amostras(16000, 0.0f));
        QVERIFY(segs.empty());
    }

    void tdd_ExtrairSegmentosVozContinua() {
        ProcessadorVAD vad;
        vad.inicializar(16000);
        // 1 segundo de voz contínua → ao menos 1 segmento
        auto segs = vad.extrairSegmentosVoz(amostras(16000, 0.5f));
        QVERIFY(!segs.empty());
    }

    void tdd_ExtrairSegmentosOrdenados() {
        ProcessadorVAD vad;
        vad.inicializar(16000);
        auto segs = vad.extrairSegmentosVoz(amostras(16000, 0.5f));
        for (const auto& seg : segs) {
            QVERIFY2(seg.first <= seg.second, "Início do segmento deve ser <= fim");
        }
    }

    void tdd_ExtrairSegmentosVazio() {
        ProcessadorVAD vad;
        vad.inicializar();
        auto segs = vad.extrairSegmentosVoz({});
        QVERIFY(segs.empty());
    }

    void tdd_ExtrairSegmentosTimestampMs() {
        ProcessadorVAD vad;
        vad.inicializar(16000);
        auto segs = vad.extrairSegmentosVoz(amostras(16000, 0.5f));
        // Timestamps devem estar em ms, não em amostras
        for (const auto& seg : segs) {
            QVERIFY(seg.second <= 1000); // ≤ 1000 ms para 1 segundo de áudio
        }
    }

    // ─── ID-311: gate fatiado (fala com pausas sobre bloco de 3s) ─────────────
    //
    // Gera um bloco de 3s @16kHz (48000 amostras) de "fala com pausas naturais":
    // rajadas curtas de senoide (amplitude ~0.45, ~150ms) separadas por trechos
    // longos de silêncio (~600ms). A energia da voz é DILUÍDA pelo silêncio na
    // média de 3s → o RMS único do bloco inteiro cai abaixo de ruido_fundo+0.05.
    //
    // PROVA DO DEFEITO: detectarVoz(blocoInteiro) calcula UM RMS sobre 3s e
    // retorna FALSE (silêncio) — é o gate de produção atual em foundation.cpp:390,
    // por isso o whisper nunca é chamado. O gate fatiado temVozNoBloco() fatia em
    // frames de 30ms e abre se QUALQUER frame tiver voz → retorna TRUE.
    void tdd_GateFatiadoAbreComFalaEntremeadaDePausas() {
        ProcessadorVAD vad;
        vad.inicializar(16000);

        const int sr = 16000;
        const int totalAmostras = sr * 3; // 48000 amostras = 3s
        std::vector<float> bloco(static_cast<size_t>(totalAmostras), 0.0f);

        // Rajadas de voz: 60ms de senoide @300Hz, a cada 1000ms (=> 940ms de
        // silêncio entre rajadas). 3 rajadas em 3s → ~180ms de voz vs ~2.82s de
        // silêncio (fração de voz ~6%). A energia da voz é tão diluída na média
        // de 3s que o RMS do bloco inteiro (~0.052) fica ABAIXO do limiar (~0.06),
        // enquanto um frame de 30ms dentro da rajada tem RMS ~0.21, bem acima.
        const int rajadaAmostras = (sr * 60) / 1000;  // 960 amostras = 60ms (2 frames)
        const int passoAmostras = (sr * 1000) / 1000; // 16000 amostras = 1s
        const float amplitude = 0.3f;                 // RMS senoide = 0.3/√2 ≈ 0.212
        const double freq = 300.0;
        for (int inicio = 0; inicio + rajadaAmostras <= totalAmostras; inicio += passoAmostras) {
            for (int j = 0; j < rajadaAmostras; ++j) {
                const double t = static_cast<double>(j) / sr;
                bloco[static_cast<size_t>(inicio + j)] =
                    amplitude * static_cast<float>(std::sin(2.0 * M_PI * freq * t));
            }
        }

        // Confirma a premissa do bug: o RMS único do bloco inteiro reprovaria o
        // gate. Usamos uma instância SEPARADA para não contaminar a máquina de
        // estados (ruido_fundo adaptativo) da instância sob teste.
        {
            ProcessadorVAD vadGateAntigo;
            vadGateAntigo.inicializar(16000);
            QVERIFY2(!vadGateAntigo.detectarVoz(bloco),
                     "Premissa do bug: detectarVoz sobre o bloco de 3s inteiro deve "
                     "reprovar (RMS médio diluído pelas pausas < limiar)");
        }

        // O NOVO gate fatiado deve ABRIR: há frames de 30ms claramente acima do
        // limiar dentro das rajadas.
        QVERIFY2(vad.temVozNoBloco(bloco),
                 "Gate fatiado (30ms) deve abrir quando há voz em qualquer frame");
    }
};

QTEST_GUILESS_MAIN(TestProcessadorVAD)
#include "test_processador_vad.moc"
