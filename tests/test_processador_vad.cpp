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

    void tdd_DetectarVozSinalAcimaThreshold() {
        ProcessadorVAD vad;
        vad.inicializar();
        // 0.1f bem acima do piso absoluto (~0.008) → voz
        QVERIFY(vad.detectarVoz(amostras(480, 0.1f)));
    }

    // ─── ID-311: limiar robusto para hardware distribuível ────────────────────
    //
    // O limiar antigo era ABSOLUTO e alto (rms > ruido_fundo + 0.05). Mic interno
    // de notebook (Alder Lake, medido na máquina do líder) entrega fala com pico
    // de RMS ~0.02–0.04 — ABAIXO do limiar antigo (0.05+), então o whisper nunca
    // disparava. O novo critério é HÍBRIDO: rms > max(PISO_ABSOLUTO, ruido_fundo*FATOR)
    // com PISO ≈ 0.008 e FATOR ≈ 3.5, captando fala de mic fraco e rejeitando o
    // silêncio/ruído de fundo (~0.0007 medido).

    // RED→GREEN: fala típica de mic interno (rms 0.02) DEVE abrir o gate.
    void tdd_DetectarVozFalaMicInternoNivelBaixo() {
        ProcessadorVAD vad;
        vad.inicializar(16000);
        // 480 amostras (30ms) de fala fraca de mic interno: rms ~0.02.
        QVERIFY2(vad.detectarVoz(amostras(480, 0.02f)),
                 "Fala de mic interno (rms~0.02) deve ser detectada como voz");
    }

    // RED→GREEN: fala de pico de mic interno (rms 0.04) DEVE abrir o gate.
    void tdd_DetectarVozFalaMicInternoPico() {
        ProcessadorVAD vad;
        vad.inicializar(16000);
        QVERIFY2(vad.detectarVoz(amostras(480, 0.04f)),
                 "Fala de pico de mic interno (rms~0.04) deve ser detectada como voz");
    }

    // RED→GREEN: silêncio / ruído de fundo real (rms ~0.0007) NÃO deve abrir.
    void tdd_DetectarVozSilencioRuidoFundoReal() {
        ProcessadorVAD vad;
        vad.inicializar(16000);
        // Drena o hangover com silêncio antes de avaliar (uma janela só não basta
        // se a máquina de estados vier de uma detecção anterior — aqui é início).
        QVERIFY2(!vad.detectarVoz(amostras(480, 0.0007f)),
                 "Ruído de fundo de mic silencioso (rms~0.0007) NÃO é voz");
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
    // UMA rajada curta de senoide (30ms) afogada em ~2.97s de silêncio. A energia
    // da voz é tão DILUÍDA na média de 3s que o RMS único do bloco inteiro cai
    // ABAIXO do piso absoluto do limiar robusto novo (~0.008).
    //
    // PROVA DO DEFEITO/RECONCILIAÇÃO (ID-311): detectarVoz(blocoInteiro) calcula UM
    // RMS sobre 3s e retorna FALSE — é o gate de produção que rodava sobre o bloco
    // inteiro, por isso o whisper nunca era chamado. O gate fatiado temVozNoBloco()
    // fatia em frames de 30ms e abre porque o frame da rajada tem RMS bem acima do
    // piso → retorna TRUE. A intenção do teste é preservada; só a CALIBRAÇÃO do
    // sinal mudou para acompanhar o novo limiar (antes 0.05 absoluto; agora
    // max(0.008, ruido_fundo*3.5)). Com o limiar menor, a fração de voz precisa ser
    // ainda menor para que o RMS médio do bloco fique sob o piso — daí 1 rajada
    // curta em vez das 3 antigas.
    void tdd_GateFatiadoAbreComFalaEntremeadaDePausas() {
        ProcessadorVAD vad;
        vad.inicializar(16000);

        const int sr = 16000;
        const int totalAmostras = sr * 3; // 48000 amostras = 3s
        std::vector<float> bloco(static_cast<size_t>(totalAmostras), 0.0f);

        // UMA rajada de voz: 30ms de senoide @300Hz no início. 30ms de voz vs
        // ~2.97s de silêncio (fração de voz ~1%). O RMS do bloco inteiro fica
        // ~0.0057 (ABAIXO do piso 0.008 → reprova), enquanto o frame de 30ms da
        // rajada tem RMS ~0.057 (~7× acima do piso → passa folgado).
        const int rajadaAmostras = (sr * 30) / 1000; // 480 amostras = 30ms (1 frame)
        const float amplitude = 0.08f;               // RMS senoide = 0.08/√2 ≈ 0.057
        const double freq = 300.0;
        for (int j = 0; j < rajadaAmostras; ++j) {
            const double t = static_cast<double>(j) / sr;
            bloco[static_cast<size_t>(j)] =
                amplitude * static_cast<float>(std::sin(2.0 * M_PI * freq * t));
        }

        // Confirma a premissa do bug: o RMS único do bloco inteiro reprovaria o
        // gate. Usamos uma instância SEPARADA para não contaminar a máquina de
        // estados (ruido_fundo adaptativo) da instância sob teste.
        {
            ProcessadorVAD vadGateAntigo;
            vadGateAntigo.inicializar(16000);
            QVERIFY2(!vadGateAntigo.detectarVoz(bloco),
                     "Premissa do bug: detectarVoz sobre o bloco de 3s inteiro deve "
                     "reprovar (RMS médio diluído pelas pausas < piso absoluto)");
        }

        // O NOVO gate fatiado deve ABRIR: há um frame de 30ms claramente acima do
        // piso dentro da rajada.
        QVERIFY2(vad.temVozNoBloco(bloco),
                 "Gate fatiado (30ms) deve abrir quando há voz em qualquer frame");
    }

    // ─── ID-322: segmentosFala (porta IProcessadorVAD) — chunking VAD-driven ──────
    //
    // O novo método da porta entrega as FRONTEIRAS de fala (t0/t1), base do chunking
    // VAD-driven que substitui o corte de 3s por relógio. ProcessadorVAD o implementa
    // via o mesmo fatiamento de extrairSegmentosVoz (sampleRate real), adaptando ao
    // tipo de domínio SegmentoFala.

    // Silêncio total → nenhum segmento.
    void tdd_SegmentosFalaSilencioTotal() {
        ProcessadorVAD vad;
        vad.inicializar(16000);
        auto segs = vad.segmentosFala(amostras(16000, 0.0f));
        QVERIFY(segs.empty());
    }

    // Caso central da tarefa: FALA — SILÊNCIO — FALA ⇒ 2 segmentos distintos.
    void tdd_SegmentosFalaFalaSilencioFalaDoisSegmentos() {
        ProcessadorVAD vad;
        vad.inicializar(16000);

        const int sr = 16000;
        // 0,5 s voz | 0,5 s silêncio | 0,5 s voz = 1,5 s. O silêncio do meio (500 ms)
        // supera o hangover (~300 ms), então a máquina de estados fecha o 1º segmento
        // e abre o 2º. Sinal forte (0,5) para abrir o gate sem ambiguidade.
        std::vector<float> bloco;
        const auto bloco1 = amostras(sr / 2, 0.5f);   // 0,5 s voz
        const auto silencio = amostras(sr / 2, 0.0f); // 0,5 s silêncio
        const auto bloco2 = amostras(sr / 2, 0.5f);   // 0,5 s voz
        bloco.insert(bloco.end(), bloco1.begin(), bloco1.end());
        bloco.insert(bloco.end(), silencio.begin(), silencio.end());
        bloco.insert(bloco.end(), bloco2.begin(), bloco2.end());

        auto segs = vad.segmentosFala(bloco);
        QCOMPARE(static_cast<int>(segs.size()), 2);
        // Ordem temporal e invariante inicio<=fim.
        QVERIFY2(segs[0].inicio_ms <= segs[0].fim_ms, "inicio<=fim no 1º segmento");
        QVERIFY2(segs[1].inicio_ms <= segs[1].fim_ms, "inicio<=fim no 2º segmento");
        QVERIFY2(segs[0].fim_ms <= segs[1].inicio_ms, "segmentos ordenados sem sobreposição");
        // O 2º segmento começa depois da pausa (após ~0,5 s do início do bloco).
        QVERIFY2(segs[1].inicio_ms >= 400, "2º segmento começa após a pausa de silêncio");
    }

    // Voz contínua → exatamente 1 segmento (sem pausa, não fragmenta).
    void tdd_SegmentosFalaVozContinuaUmSegmento() {
        ProcessadorVAD vad;
        vad.inicializar(16000);
        auto segs = vad.segmentosFala(amostras(16000, 0.5f));
        QCOMPARE(static_cast<int>(segs.size()), 1);
        QVERIFY(segs[0].fim_ms <= 1000); // timestamps em ms (1 s de áudio)
    }

    // A DEFAULT da porta (16 kHz, fatiamento) funciona para implementadores que só
    // sobrescrevem detectarVoz — sem obrigá-los a reimplementar segmentosFala (ISP).
    void tdd_SegmentosFalaDefaultDaPortaViaImplementadorMinimo() {
        // Implementador mínimo: só detectarVoz (RMS > 0,1). Herda segmentosFala da
        // porta (default 16 kHz). Prova que a default não força os fakes/legados a mudar.
        struct VadMinimo : IProcessadorVAD {
            bool detectarVoz(const std::vector<float>& a) override {
                if (a.empty())
                    return false;
                double sq = 0.0;
                for (float s : a)
                    sq += static_cast<double>(s) * s;
                return std::sqrt(sq / a.size()) > 0.1;
            }
        };
        VadMinimo vad;

        const int sr = 16000;
        std::vector<float> bloco;
        const auto v1 = std::vector<float>(sr / 2, 0.5f);
        const auto sil = std::vector<float>(sr / 2, 0.0f);
        const auto v2 = std::vector<float>(sr / 2, 0.5f);
        bloco.insert(bloco.end(), v1.begin(), v1.end());
        bloco.insert(bloco.end(), sil.begin(), sil.end());
        bloco.insert(bloco.end(), v2.begin(), v2.end());

        auto segs = vad.segmentosFala(bloco);
        QVERIFY2(segs.size() == 2,
                 "default da porta deve fatiar fala-silêncio-fala em 2 segmentos");
        QVERIFY(vad.segmentosFala(std::vector<float>(16000, 0.0f)).empty()); // silêncio → vazio
    }
};

QTEST_GUILESS_MAIN(TestProcessadorVAD)
#include "test_processador_vad.moc"
