/**
 * @file test_processador_vad.cpp
 * @brief Testes unitários do ProcessadorVAD
 *
 * Cobertura: inicialização, detecção RMS, hangover, sensibilidade,
 *            extração de segmentos, casos de borda (vazio, sem init).
 */

#include <QtTest>
#include "middleware/processador_vad.hpp"

class TestProcessadorVAD : public QObject {
    Q_OBJECT

private:
    // Gera vetor de amostras com amplitude constante
    static std::vector<float> amostras(int n, float amplitude) {
        return std::vector<float>(n, amplitude);
    }

private slots:

    // ─── Inicialização ───────────────────────────────────────────────────────

    void testeInicializacaoPadrao() {
        ProcessadorVAD vad;
        QVERIFY(vad.inicializar());
    }

    void testeInicializacaoComSampleRate() {
        ProcessadorVAD vad;
        QVERIFY(vad.inicializar(16000));
        QVERIFY(vad.inicializar(8000));
        QVERIFY(vad.inicializar(44100));
    }

    void testeDetectarVozSemInicializar() {
        ProcessadorVAD vad; // Não inicializado
        QVERIFY(!vad.detectarVoz(amostras(480, 0.5f)));
    }

    // ─── Detecção de Voz ─────────────────────────────────────────────────────

    void testeDetectarVozSilencioTotal() {
        ProcessadorVAD vad;
        vad.inicializar();
        // Zeros → RMS=0, abaixo do threshold → silêncio
        QVERIFY(!vad.detectarVoz(amostras(480, 0.0f)));
    }

    void testeDetectarVozSinalAlto() {
        ProcessadorVAD vad;
        vad.inicializar();
        // Amplitude 0.5f → RMS=0.5, bem acima do threshold padrão (0.05) → voz
        QVERIFY(vad.detectarVoz(amostras(480, 0.5f)));
    }

    void testeDetectarVozAmostraVazia() {
        ProcessadorVAD vad;
        vad.inicializar();
        QVERIFY(!vad.detectarVoz({}));
    }

    void testeDetectarVozSinalFracoAbaixoThreshold() {
        ProcessadorVAD vad;
        vad.inicializar();
        // 0.04f < ruídoFundo(0.01) + threshold(0.05) = 0.06 → silêncio
        QVERIFY(!vad.detectarVoz(amostras(480, 0.04f)));
    }

    void testeDetectarVozSinalAcimaThreshold() {
        ProcessadorVAD vad;
        vad.inicializar();
        // 0.1f > 0.01 + 0.05 = 0.06 → voz
        QVERIFY(vad.detectarVoz(amostras(480, 0.1f)));
    }

    // ─── Hangover (Hysteresis) ────────────────────────────────────────────────

    void testeHangoverMantemVozAtiva() {
        ProcessadorVAD vad;
        vad.inicializar();

        // 1. Detecta voz (ativa hangover de 15 frames)
        QVERIFY(vad.detectarVoz(amostras(480, 0.5f)));

        // 2. Frame de silêncio: hangover ainda ativo → retorna true
        QVERIFY(vad.detectarVoz(amostras(480, 0.0f)));
    }

    void testeHangoverExpirado() {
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

    void testeSensibilidadeMaxima() {
        ProcessadorVAD vad;
        vad.inicializar();
        // setSensibilidade(1.0) → threshold interno = 0.0
        // Qualquer sinal acima do ruído de fundo (~0.01) é detectado
        vad.setSensibilidade(1.0f);
        // 0.1f >> 0.01 (ruído estimado) → voz
        QVERIFY(vad.detectarVoz(amostras(480, 0.1f)));
    }

    void testeSensibilidadeMinima() {
        ProcessadorVAD vad;
        vad.inicializar();
        // setSensibilidade(0.0) → threshold interno = 0.2 (máxima resistência)
        // sinal 0.1f < ruídoFundo(~0.01) + 0.2 = 0.21 → silêncio
        vad.setSensibilidade(0.0f);
        QVERIFY(!vad.detectarVoz(amostras(480, 0.1f)));
    }

    void testeSensibilidadeLimiteClamp() {
        ProcessadorVAD vad;
        vad.inicializar();
        // Não deve crashar com valores fora de [0,1]
        vad.setSensibilidade(2.0f);
        vad.setSensibilidade(-1.0f);
        QVERIFY(true); // Sobreviveu
    }

    // ─── Extração de Segmentos ───────────────────────────────────────────────

    void testeExtrairSegmentosSilencioTotal() {
        ProcessadorVAD vad;
        vad.inicializar(16000);
        // 1 segundo de silêncio → nenhum segmento
        auto segs = vad.extrairSegmentosVoz(amostras(16000, 0.0f));
        QVERIFY(segs.empty());
    }

    void testeExtrairSegmentosVozContinua() {
        ProcessadorVAD vad;
        vad.inicializar(16000);
        // 1 segundo de voz contínua → ao menos 1 segmento
        auto segs = vad.extrairSegmentosVoz(amostras(16000, 0.5f));
        QVERIFY(!segs.empty());
    }

    void testeExtrairSegmentosOrdenados() {
        ProcessadorVAD vad;
        vad.inicializar(16000);
        auto segs = vad.extrairSegmentosVoz(amostras(16000, 0.5f));
        for (const auto& seg : segs) {
            QVERIFY2(seg.first <= seg.second,
                     "Início do segmento deve ser <= fim");
        }
    }

    void testeExtrairSegmentosVazio() {
        ProcessadorVAD vad;
        vad.inicializar();
        auto segs = vad.extrairSegmentosVoz({});
        QVERIFY(segs.empty());
    }

    void testeExtrairSegmentosTimestampMs() {
        ProcessadorVAD vad;
        vad.inicializar(16000);
        auto segs = vad.extrairSegmentosVoz(amostras(16000, 0.5f));
        // Timestamps devem estar em ms, não em amostras
        for (const auto& seg : segs) {
            QVERIFY(seg.second <= 1000); // ≤ 1000 ms para 1 segundo de áudio
        }
    }
};

QTEST_GUILESS_MAIN(TestProcessadorVAD)
#include "test_processador_vad.moc"
