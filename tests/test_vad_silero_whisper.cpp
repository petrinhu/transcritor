#include <QtTest/QtTest>

#include <QByteArray>
#include <QCoreApplication>
#include <QFile>
#include <QStandardPaths>
#include <cstdint>
#include <cstring>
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

    // Carrega um WAV PCM 16-bit mono em float32 [-1,1]. Percorre os chunks RIFF
    // (tolera o chunk LIST entre fmt e data, presente no /tmp/teste_16k.wav gerado
    // pelo ffmpeg). Retorna vetor vazio se o arquivo não existir/for inválido — o
    // teste de medição faz QSKIP nesse caso. Usado SÓ no harness de medição.
    static std::vector<float> carregarWavMono16k(const QString& caminho) {
        QFile f(caminho);
        if (!f.open(QIODevice::ReadOnly))
            return {};
        const QByteArray bytes = f.readAll();
        const auto* d = reinterpret_cast<const std::uint8_t*>(bytes.constData());
        const std::size_t n = static_cast<std::size_t>(bytes.size());
        if (n < 44 || std::memcmp(d, "RIFF", 4) != 0 || std::memcmp(d + 8, "WAVE", 4) != 0)
            return {};
        auto rdU32 = [&](std::size_t p) {
            return static_cast<std::uint32_t>(d[p]) | (static_cast<std::uint32_t>(d[p + 1]) << 8) |
                   (static_cast<std::uint32_t>(d[p + 2]) << 16) |
                   (static_cast<std::uint32_t>(d[p + 3]) << 24);
        };
        std::size_t pos = 12;
        while (pos + 8 <= n) {
            const std::uint32_t sz = rdU32(pos + 4);
            if (std::memcmp(d + pos, "data", 4) == 0) {
                const std::size_t inicio = pos + 8;
                const std::size_t bytesData = std::min<std::size_t>(sz, n - inicio);
                const std::size_t amostras = bytesData / 2;
                std::vector<float> out(amostras);
                for (std::size_t i = 0; i < amostras; ++i) {
                    const auto lo = static_cast<std::int16_t>(
                        static_cast<std::uint16_t>(d[inicio + 2 * i]) |
                        (static_cast<std::uint16_t>(d[inicio + 2 * i + 1]) << 8));
                    out[i] = static_cast<float>(lo) / 32768.0f;
                }
                return out;
            }
            pos += 8 + sz + (sz & 1U); // chunks têm padding par
        }
        return {};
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

    // ── R1.7: MEDIÇÃO da causa-raiz (grande-vs-100ms) — gated por VAD + WAV reais. ──
    //
    // Prova empírica do bug do teste de voz real: o whisper_vad detecta fala sobre o
    // BUFFER GRANDE (11 s de fala pt-BR), mas NÃO sobre um BLOCO de captura de ~100 ms
    // do mesmo áudio. Como o gate de despacho (Foundation) chamava temVozNoBloco sobre
    // o bloco de ~100 ms, ele retornava 0/false eternamente → nada transcrevia.
    void medicao_R17_neuralGrandeDetectaFala_blocoCurtoNao() {
        const QString caminhoVad = caminhoVadReal();
        if (!QFile::exists(caminhoVad))
            QSKIP("Modelo ggml-silero-v6.2.0.bin ausente — pula medição neural.");
        const QString caminhoWav = "/tmp/teste_16k.wav";
        if (!QFile::exists(caminhoWav))
            QSKIP("/tmp/teste_16k.wav ausente — pula medição (gere o áudio de fala pt-BR).");

        const std::vector<float> fala = carregarWavMono16k(caminhoWav);
        QVERIFY2(fala.size() > 16000 * 5, "WAV deve ter vários segundos de fala");

        VadSileroWhisper vad(caminhoVad.toStdString(), false);
        QVERIFY2(vad.modeloCarregado(), "Modelo VAD presente deve carregar o contexto neural");

        // (1) Buffer GRANDE (11 s): o Silero DEVE encontrar fala.
        const bool falaNoBufferGrande = vad.temVozNoBloco(fala);
        const auto segsGrande = vad.segmentosFala(fala);
        qInfo().noquote() << "[MEDICAO R1.7] buffer GRANDE:" << fala.size() << "amostras ("
                          << (fala.size() * 1000 / 16000) << "ms) => temVoz=" << falaNoBufferGrande
                          << "segmentos=" << segsGrande.size();
        QVERIFY2(falaNoBufferGrande,
                 "whisper_vad sobre o buffer grande (11 s de fala) DEVE detectar fala");

        // (2) Bloco CURTO de ~100 ms (1600 amostras) — tamanho típico da captura. Tira
        // do MEIO do áudio (onde há fala ativa) para ser o caso mais favorável; ainda
        // assim o Silero não forma segmento (precisa de janela + min_speech/silence).
        const std::size_t inicioMeio = fala.size() / 2;
        const std::size_t kBloco = 1600; // 100 ms @16k
        std::vector<float> bloco(fala.begin() + static_cast<std::ptrdiff_t>(inicioMeio),
                                 fala.begin() + static_cast<std::ptrdiff_t>(inicioMeio + kBloco));
        const bool falaNoBlocoCurto = vad.temVozNoBloco(bloco);
        qInfo().noquote() << "[MEDICAO R1.7] bloco CURTO:" << bloco.size() << "amostras (~"
                          << (bloco.size() * 1000 / 16000) << "ms) => temVoz=" << falaNoBlocoCurto;
        // Documenta o comportamento: o neural NÃO detecta fala em ~100 ms (causa do bug).
        // Não é um QVERIFY rígido (depende do modelo), mas registra a medição no log.
        if (!falaNoBlocoCurto)
            qInfo("[MEDICAO R1.7] CONFIRMADO: bloco de ~100 ms => 0 fala no whisper_vad "
                  "(causa-raiz do gate eternamente fechado).");
    }

    // ── R1.7: a CORREÇÃO no adapter — temEnergiaDeFala detecta fala em ~100 ms ──────
    //
    // Prova que o gate POR-BLOCO correto (energia) acende onde o neural falha. Sobre o
    // MESMO bloco de ~100 ms em que temVozNoBloco (neural) deu false, temEnergiaDeFala
    // (RMS interno, sempre disponível) DEVE dar true → o pipeline acende houveFala e
    // despacha. Não precisa do modelo neural carregado: o ProcessadorVAD interno é o
    // detector de energia (testável sem o .bin).
    void tdd_R17_temEnergiaDeFalaDetectaBlocoCurto() {
        const QString caminhoWav = "/tmp/teste_16k.wav";
        if (!QFile::exists(caminhoWav))
            QSKIP("/tmp/teste_16k.wav ausente — pula a evidência da correção R1.7.");
        const std::vector<float> fala = carregarWavMono16k(caminhoWav);
        QVERIFY2(fala.size() > 16000 * 5, "WAV deve ter vários segundos de fala");

        // Bloco de ~100 ms do MEIO do áudio (fala ativa), o mesmo da medição da causa.
        const std::size_t inicioMeio = fala.size() / 2;
        const std::size_t kBloco = 1600;
        std::vector<float> bloco(fala.begin() + static_cast<std::ptrdiff_t>(inicioMeio),
                                 fala.begin() + static_cast<std::ptrdiff_t>(inicioMeio + kBloco));

        // Caminho NEURAL ativo (se o .bin existir) OU fallback — em AMBOS o gate de
        // energia deve aprovar o bloco curto de fala. Testa o adapter Silero direto.
        const QString caminhoVad = caminhoVadReal();
        VadSileroWhisper vad(caminhoVad.toStdString(), false);

        QVERIFY2(vad.temEnergiaDeFala(bloco),
                 "R1.7: temEnergiaDeFala (RMS) DEVE detectar fala num bloco de ~100 ms — "
                 "é o gate por-bloco que destrava o despacho (o neural dá 0 aqui)");

        // Silêncio num VAD LIMPO (instância nova): o gate de energia não deve abrir.
        // OBS: o detector RMS é STATEFUL (hangover do ID-311 mantém voz por ~300 ms
        // após fala — desejável no pipeline para não cortar em pausas curtas). Por isso
        // o silêncio é testado num VAD novo, não logo após o bloco de fala acima.
        VadSileroWhisper vadLimpo(caminhoVad.toStdString(), false);
        QVERIFY2(!vadLimpo.temEnergiaDeFala(std::vector<float>(1600, 0.0f)),
                 "R1.7: silêncio puro (VAD limpo) não deve abrir o gate de energia");
        QVERIFY2(!vadLimpo.temEnergiaDeFala({}), "Entrada vazia: false sem crash");
    }
};

QTEST_MAIN(TestVadSileroWhisper)
#include "test_vad_silero_whisper.moc"
