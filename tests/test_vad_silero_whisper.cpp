#include <QtTest/QtTest>

#include <QCoreApplication>
#include <QFile>
#include <QStandardPaths>
#include <memory>
#include <vector>

#include "middleware/vad_silero_whisper.hpp"

/**
 * @file test_vad_silero_whisper.cpp
 * @brief TDD do VadSileroWhisper (ID-323 F2) — VAD Silero NATIVO do whisper.cpp.
 *
 * O modelo ggml-silero-*.bin NÃO é exigido pela maioria dos testes: eles validam
 *   (a) a LÓGICA DE SELEÇÃO (criarVadParaPipeline) via predicado de existência fake;
 *   (b) a DEGRADAÇÃO GRACIOSA do VadSileroWhisper quando o modelo está ausente —
 *       cai no ProcessadorVAD (RMS híbrido do ID-311) sem crashar.
 * A inferência neural só roda no teste gated por QSKIP, igual ao padrão do projeto
 * (ECAPA/pyannote): exige o .bin presente no diretório de modelos.
 */
class TestVadSileroWhisper : public QObject {
    Q_OBJECT

private:
    static std::vector<float> blocoSilencio() { return std::vector<float>(48000, 0.0f); }

    // ~3 s de sinal alto @16k (RMS ≈ 0.8) — voz no fallback RMS; sinusoide no neural.
    static std::vector<float> blocoSinalAlto() {
        std::vector<float> v(48000);
        for (size_t i = 0; i < v.size(); ++i)
            v[i] = (i % 2 == 0) ? 0.8f : -0.8f;
        return v;
    }

    // Caminho real do modelo VAD no diretório de modelos do app (pode não existir).
    static QString caminhoVadReal() {
        return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) +
               "/models/ggml-silero-v6.2.0.bin";
    }

private slots:

    // Org/app reais (iguais ao main.cpp) → AppConfigLocation aponta para o diretório
    // de modelos de produção, permitindo o teste neural achar o ggml-silero quando
    // presente. Sem isso o QStandardPaths cai no ~/.config genérico (sem modelo).
    void initTestCase() {
        QCoreApplication::setOrganizationName("Dr. Petrus Silva Costa");
        QCoreApplication::setApplicationName("Voice Medical Transcriber");
    }

    // --- Seleção: modelo PRESENTE → VadSileroWhisper (não é ProcessadorVAD puro). ---
    void tdd_selecaoModeloPresenteCriaSilero() {
        // Predicado fake: finge que QUALQUER caminho existe. Mas o VadSileroWhisper
        // ainda tenta carregar de verdade e cai no fallback interno se a carga falha
        // (arquivo inexistente). O contrato testado aqui é: o objeto é construível e
        // usável (não nullptr, não crasha) quando a seleção escolhe o caminho Silero.
        auto existeFake = [](const std::string&) { return true; };
        auto vad = criarVadParaPipeline("/inexistente/ggml-silero.bin", false, existeFake);
        QVERIFY(vad != nullptr);
        // Mesmo com a carga neural falhando, o fallback interno responde sem crash.
        QVERIFY(!vad->temVozNoBloco(blocoSilencio()));
        QVERIFY(vad->temVozNoBloco(blocoSinalAlto()));
    }

    // --- Seleção: modelo AUSENTE → ProcessadorVAD direto (gate RMS do ID-311). ---
    void tdd_selecaoModeloAusenteCaiNoProcessadorVad() {
        auto existeFake = [](const std::string&) { return false; };
        auto vad = criarVadParaPipeline("/qualquer/caminho.bin", false, existeFake);
        QVERIFY(vad != nullptr);
        // Comportamento do gate RMS fatiado: silêncio fechado, sinal alto aberto.
        QVERIFY2(!vad->temVozNoBloco(blocoSilencio()),
                 "Silêncio não deve abrir o gate no fallback ProcessadorVAD");
        QVERIFY2(vad->temVozNoBloco(blocoSinalAlto()),
                 "Sinal alto deve abrir o gate no fallback ProcessadorVAD");
    }

    // --- Robustez: VadSileroWhisper com modelo inexistente não crasha (fallback). ---
    void tdd_sileroModeloInexistenteUsaFallback() {
        VadSileroWhisper vad("/caminho/que/nao/existe/ggml-silero.bin", false);
        QVERIFY2(!vad.modeloCarregado(), "Modelo inexistente: deve operar em fallback");
        QVERIFY2(!vad.temVozNoBloco(blocoSilencio()), "Fallback RMS: silêncio fechado");
        QVERIFY2(vad.temVozNoBloco(blocoSinalAlto()), "Fallback RMS: sinal alto aberto");
        QVERIFY2(!vad.temVozNoBloco({}), "Entrada vazia: false sem crash");
    }

    // --- Robustez: caminho vazio também cai no fallback. ---
    void tdd_sileroCaminhoVazioUsaFallback() {
        VadSileroWhisper vad("", false);
        QVERIFY(!vad.modeloCarregado());
        QVERIFY(!vad.temVozNoBloco(blocoSilencio()));
    }

    // --- Inferência neural REAL: gated por QSKIP se o .bin não está presente. ---
    void tdd_sileroNeuralComModeloReal() {
        const QString caminho = caminhoVadReal();
        if (!QFile::exists(caminho))
            QSKIP("Modelo ggml-silero-v6.2.0.bin ausente — pula teste neural (padrão do projeto).");

        VadSileroWhisper vad(caminho.toStdString(), false);
        QVERIFY2(vad.modeloCarregado(), "Modelo presente deve carregar o contexto VAD neural");

        // Silêncio puro: o Silero não deve encontrar segmento de fala.
        QVERIFY2(!vad.temVozNoBloco(blocoSilencio()),
                 "Silêncio absoluto não deve produzir segmento de fala no Silero");

        // Não asseveramos voz=true para sinal sintético (square wave não é fala
        // humana; o Silero é treinado em fala). O contrato neural mínimo aqui é:
        // carrega, roda sem crash, e rejeita silêncio. Voz real → smoke-test manual.
        QVERIFY2(!vad.temVozNoBloco({}), "Entrada vazia: false sem crash no caminho neural");
    }

    // ID-322: segmentosFala NEURAL (gated). Valida o caminho nativo do Silero —
    // conversão cs→ms, RAII dos handles e degradação graciosa — sobre o modelo real.
    void tdd_sileroSegmentosFalaNeural() {
        const QString caminho = caminhoVadReal();
        if (!QFile::exists(caminho))
            QSKIP("Modelo ggml-silero-v6.2.0.bin ausente — pula teste neural (padrão do projeto).");

        VadSileroWhisper vad(caminho.toStdString(), false);
        QVERIFY2(vad.modeloCarregado(), "Modelo presente deve carregar o contexto VAD neural");

        // Silêncio absoluto: nenhum segmento de fala (o LSTM não inventa fala no zero).
        auto segsSilencio = vad.segmentosFala(blocoSilencio());
        QVERIFY2(segsSilencio.empty(), "Silêncio absoluto não deve produzir segmentos no Silero");

        // Entrada vazia: vetor vazio sem crash.
        QVERIFY2(vad.segmentosFala({}).empty(), "Entrada vazia: sem segmentos, sem crash");

        // Invariante de domínio em qualquer saída: inicio_ms <= fim_ms, ordenados e
        // dentro da duração do bloco (3 s = 3000 ms). Square wave pode ou não gerar
        // segmento (não é fala); só exigimos que, SE gerar, respeite as invariantes.
        auto segs = vad.segmentosFala(blocoSinalAlto());
        int64_t anteriorFim = -1;
        for (const auto& s : segs) {
            QVERIFY2(s.inicio_ms <= s.fim_ms, "inicio_ms <= fim_ms");
            QVERIFY2(s.inicio_ms >= anteriorFim, "segmentos em ordem temporal");
            QVERIFY2(s.fim_ms <= 3000, "fim dentro da duração do bloco (3 s)");
            anteriorFim = s.fim_ms;
        }
    }
};

QTEST_MAIN(TestVadSileroWhisper)
#include "test_vad_silero_whisper.moc"
