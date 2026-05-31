/**
 * @file test_segmentador_pyannote.cpp
 * @brief Testes unitários do SegmentadorPyannote (ID-138).
 *
 * Cobertura SEM modelo ONNX presente:
 *   - fallback trivial (1 segmento, falante 0) quando não inicializado;
 *   - robustez a áudio vazio (não crasha, retorna vazio);
 *   - robustez a chamada sem inicializar;
 *   - consistência da duração do segmento de fallback com a duração do áudio.
 *
 * Nota: a inferência ONNX real (Powerset decoder com logits do modelo) requer o
 * pyannote/segmentation-3.0.onnx baixado pelo Wizard — não exercitada aqui. Toda a
 * lógica de fallback e de borda é testável sem modelo (C++ puro, zero Python).
 */

#include <QtTest>
#include "backend/segmentador_pyannote.hpp"
#include <vector>

class TestSegmentadorPyannote : public QObject {
    Q_OBJECT

private slots:
    // Sem modelo carregado → fallback: 1 segmento cobrindo o áudio, falante 0 (médico).
    void tdd_segmentadorSemModeloRetornaSegmentoDefault() {
        SegmentadorPyannote s;  // sem inicializar
        auto segs = s.segmentar(std::vector<float>(16000, 0.0f));
        QVERIFY(!segs.empty());              // fallback: ao menos 1 segmento
        QCOMPARE(segs[0].falante, 0);        // falante 0 = médico por convenção
        QVERIFY(!segs[0].overlap);
        QCOMPARE(segs[0].inicioMs, int64_t{0});
        // 16000 samples @ 16kHz = 1000 ms
        QCOMPARE(segs[0].fimMs, int64_t{1000});
    }

    // Áudio vazio → não crasha; resultado vazio é o contrato (nada a segmentar).
    void tdd_segmentadorAudioVazioNaoCrasha() {
        SegmentadorPyannote s;
        auto segs = s.segmentar({});
        QVERIFY(segs.empty());  // contrato: PCM vazio → sem segmentos
    }

    // Chamar segmentar() sem inicializar não pode crashar nem reportar inicializado.
    void tdd_segmentadorNaoInicializadoNaoCrasha() {
        SegmentadorPyannote s;  // sem inicializar
        QVERIFY(!s.estaInicializado());
        auto segs = s.segmentar(std::vector<float>(8000, 0.5f));  // não crasha
        QVERIFY(!segs.empty());                  // fallback trivial
        QCOMPARE(segs[0].falante, 0);
        QCOMPARE(segs[0].fimMs, int64_t{500});   // 8000/16000*1000 = 500 ms
    }

    // inicializar() com caminho inexistente retorna false e mantém fallback.
    void tdd_inicializarModeloInexistenteRetornaFalse() {
        SegmentadorPyannote s;
        QVERIFY(!s.inicializar("/caminho/que/nao/existe/pyannote.onnx"));
        QVERIFY(!s.estaInicializado());
        auto segs = s.segmentar(std::vector<float>(32000, 0.1f));
        QVERIFY(!segs.empty());
        QCOMPARE(segs[0].fimMs, int64_t{2000});  // 32000/16000*1000 = 2000 ms
    }

    // inicializar() com QString vazia é seguro (sem crash) e retorna false.
    void tdd_inicializarCaminhoVazioRetornaFalse() {
        SegmentadorPyannote s;
        QVERIFY(!s.inicializar(QString()));
        QVERIFY(!s.estaInicializado());
    }

    // Duração do segmento de fallback acompanha o tamanho do áudio (consistência ms).
    void tdd_duracaoFallbackConsistenteComAudio() {
        SegmentadorPyannote s;
        // 24000 samples @ 16kHz = 1500 ms
        auto segs = s.segmentar(std::vector<float>(24000, 0.0f), 16000);
        QVERIFY(!segs.empty());
        QCOMPARE(segs[0].fimMs - segs[0].inicioMs, int64_t{1500});
    }

    // sampleRate alternativo é respeitado no cálculo de duração do fallback.
    void tdd_sampleRateAlternativoNoFallback() {
        SegmentadorPyannote s;
        // 8000 samples @ 8000 Hz = 1000 ms
        auto segs = s.segmentar(std::vector<float>(8000, 0.0f), 8000);
        QVERIFY(!segs.empty());
        QCOMPARE(segs[0].fimMs, int64_t{1000});
    }
};

QTEST_GUILESS_MAIN(TestSegmentadorPyannote)
#include "test_segmentador_pyannote.moc"
