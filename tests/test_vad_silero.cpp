#include <QtTest/QtTest>

#include <vector>

#include "middleware/vad_silero.hpp"

/**
 * @file test_vad_silero.cpp
 * @brief TDD do VadSilero (W6 ID-141) — VAD neural Silero-VAD com fallback RMS.
 *
 * O modelo silero_v4.onnx NÃO é exigido por estes testes: eles validam o
 * contrato do FALLBACK RMS (sem modelo carregado) e a robustez a entrada
 * degenerada (vazia / não inicializado). A inferência neural só é exercida em
 * ambiente com o .onnx presente (não disponível em CI) e fica fora deste escopo.
 *
 * NOTA sobre histerese: VadSilero aplica hangover (igual ao ProcessadorVAD), logo
 * uma vez detectada voz o estado permanece ativo por ~15 frames. Por isso o teste
 * de silêncio usa uma instância NOVA e dispara primeiro o silêncio (estado inicial
 * = sem voz), enquanto o teste de sinal alto usa outra instância nova.
 */
class TestVadSilero : public QObject {
    Q_OBJECT

private:
    // 512 amostras (janela canônica Silero v4) de silêncio.
    static std::vector<float> blocoSilencio() {
        return std::vector<float>(512, 0.0f);
    }

    // 512 amostras de sinal alto (RMS bem acima do threshold de 0.05).
    static std::vector<float> blocoSinalAlto() {
        std::vector<float> v(512);
        for (size_t i = 0; i < v.size(); ++i)
            v[i] = (i % 2 == 0) ? 0.8f : -0.8f;  // RMS ≈ 0.8
        return v;
    }

private slots:

    // --- Critério de aceitação: fallback RMS funciona sem modelo ONNX. ---
    void tdd_vadSileroFallbackSemModelo() {
        {
            VadSilero v;  // não inicializado → fallback RMS
            QVERIFY(!v.estaInicializado());
            QVERIFY2(!v.detectarVoz(blocoSilencio()),
                     "Silêncio não deve ser detectado como voz no fallback RMS");
        }
        {
            VadSilero v;  // instância nova: estado de hangover limpo
            QVERIFY(!v.estaInicializado());
            QVERIFY2(v.detectarVoz(blocoSinalAlto()),
                     "Sinal alto deve ser detectado como voz no fallback RMS");
        }
    }

    // --- Critério de aceitação: não inicializado + entrada vazia não crasha. ---
    void tdd_vadSileroNaoInicializadoNaoCrasha() {
        VadSilero v;
        QVERIFY(!v.estaInicializado());
        QVERIFY2(!v.detectarVoz({}), "Entrada vazia deve retornar false sem crash");
    }

    // --- Robustez: inicializar com caminho inexistente → false + fallback vivo. ---
    void tdd_vadSileroModeloInexistenteCaiNoFallback() {
        VadSilero v;
        QVERIFY2(!v.inicializar("/caminho/que/nao/existe/silero_v4.onnx"),
                 "Modelo inexistente deve retornar false");
        QVERIFY(!v.estaInicializado());
        // Fallback ainda operante após tentativa falha de carga.
        QVERIFY(!v.detectarVoz(blocoSilencio()));
        VadSilero v2;
        QVERIFY(v2.detectarVoz(blocoSinalAlto()));
    }

    // --- Robustez: janela curta (< 512) cai no fallback RMS sem crash. ---
    void tdd_vadSileroJanelaCurtaUsaRms() {
        VadSilero v;  // não inicializado
        std::vector<float> curtoSilencio(100, 0.0f);
        QVERIFY(!v.detectarVoz(curtoSilencio));

        VadSilero v2;
        std::vector<float> curtoAlto(100, 0.7f);  // RMS = 0.7 > 0.05
        QVERIFY(v2.detectarVoz(curtoAlto));
    }
};

QTEST_MAIN(TestVadSilero)
#include "test_vad_silero.moc"
