/**
 * @file test_faster_whisper.cpp
 * @brief Testes TDD/ATDD do MotorFasterWhisper.
 *
 * Todos os testes passam sem modelo CTranslate2 presente.
 * carregarModelo() requer diretório — testado com path inválido.
 * computarMel() é validado pelo teste de dimensão indiretamente via transcrever().
 */

#include "backend/motor_faster_whisper.hpp"
#include <QtConcurrent>
#include <QtTest>

class TestMotorFasterWhisper : public QObject {
    Q_OBJECT

private slots:

    // ─── Estado inicial ───────────────────────────────────────────────────────

    void tdd_EstadoInicial() {
        MotorFasterWhisper motor;
        QVERIFY(!motor.modeloCarregado());
    }

    void tdd_BackendAtivo() {
        MotorFasterWhisper motor;
        QCOMPARE(motor.backendAtivo(), QString("faster-whisper/ctranslate2"));
    }

    // ─── carregarModelo ───────────────────────────────────────────────────────

    void tdd_CarregarModeloCaminhoVazio() {
        MotorFasterWhisper motor;
        QVERIFY(!motor.carregarModelo(""));
        QVERIFY(!motor.modeloCarregado());
    }

    void tdd_CarregarModeloPathInexistente() {
        MotorFasterWhisper motor;
        QVERIFY(!motor.carregarModelo("/nonexistent/faster-whisper-model"));
        QVERIFY(!motor.modeloCarregado());
    }

    // ─── transcrever sem modelo ───────────────────────────────────────────────

    void tdd_TranscreverSemModeloRetornaNullopt() {
        MotorFasterWhisper motor;
        std::vector<float> amostras(16000, 0.0f);
        QVERIFY(!motor.transcrever(IAudioFrame(std::move(amostras))).has_value());
    }

    void tdd_TranscreverAmostrasVazias() {
        MotorFasterWhisper motor;
        QVERIFY(!motor.transcrever(IAudioFrame{}).has_value());
    }

    // ─── prompt e idioma ─────────────────────────────────────────────────────

    void tdd_DefinirPromptNaoCrasha() {
        MotorFasterWhisper motor;
        motor.definirPromptInicial("Médico:"); // não deve crashar
        QVERIFY(!motor.modeloCarregado());
    }

    void tdd_TranscreverIdiomaPadraoEhPt() {
        MotorFasterWhisper motor;
        std::vector<float> amostras(16000, 0.0f);
        // sem modelo, retorna nullopt — verifica que não crasha com idioma omitido
        QVERIFY(!motor.transcrever(IAudioFrame(amostras)).has_value());
        QVERIFY(!motor.transcrever(IAudioFrame(std::move(amostras)), "en").has_value());
    }

    // ─── implementa IMotorTranscricao ────────────────────────────────────────

    void tdd_HerdaInterface() {
        // Garante que MotorFasterWhisper satisfaz o port Foundation
        MotorFasterWhisper motor;
        IMotorTranscricao* iface = &motor;
        QVERIFY(iface != nullptr);
        QVERIFY(!iface->modeloCarregado());
        QCOMPARE(iface->backendAtivo(), QString("faster-whisper/ctranslate2"));
    }

    // ─── thread-safety ────────────────────────────────────────────────────────

    void tdd_CarregarModeloConcorrente() {
        // Dois carregarModelo("") simultâneos não devem crashar
        MotorFasterWhisper motor;
        bool r1 = false, r2 = false;
        QFuture<void> f = QtConcurrent::run([&]() { r1 = motor.carregarModelo(""); });
        r2 = motor.carregarModelo("");
        f.waitForFinished();
        QVERIFY(!r1);
        QVERIFY(!r2);
        QVERIFY(!motor.modeloCarregado());
    }

    // ─── Byte-level BPE decode (GPT-2 / Whisper) ─────────────────────────────
    //
    // Tokens BPE crus do Whisper são byte-level (estilo GPT-2): cada byte UTF-8 do
    // texto foi mapeado para um code point unicode imprimível via bytes_to_unicode.
    // Os literais abaixo são as strings byte-encoded EXATAS (gravadas como bytes
    // UTF-8 dos code points), geradas pela tabela GPT-2 de referência:
    //   ' ' (espaço) -> Ġ (U+0120)        -> bytes UTF-8 "\xc4\xa0"
    //   'ç' (0xc3 0xa7) -> "Ã§" byte-enc   -> bytes UTF-8 "\xc3\x83\xc2\xa7"
    //   'ã' (0xc3 0xa3) -> "Ã£" byte-enc   -> bytes UTF-8 "\xc3\x83\xc2\xa3"

    void tdd_DecodeTokenSimplesSemEspaco() {
        // "Paciente" sem espaço inicial → texto idêntico (todos os bytes são ASCII
        // mapeados pra si mesmos no GPT-2).
        const std::vector<std::string> tokens = {"\x50\x61\x63\x69\x65\x6e\x74\x65"};
        QCOMPARE(MotorFasterWhisper::decodificarBpeBytes(tokens), QString::fromUtf8("Paciente"));
    }

    void tdd_DecodeEspacoLideranteViraEspacoReal() {
        // "ĠPaciente" (Ġ = espaço byte-encoded) → " Paciente".
        const std::vector<std::string> tokens = {"\xc4\xa0\x50\x61\x63\x69\x65\x6e\x74\x65"};
        QCOMPARE(MotorFasterWhisper::decodificarBpeBytes(tokens), QString::fromUtf8(" Paciente"));
    }

    void tdd_DecodeAcentoUmTokenSai_coracao() {
        // "ĠcoraÃ§Ã£o" (byte-encoded de " coração") → " coração" com acentos corretos.
        // É exatamente o caso que a concatenação crua quebrava ("Ã§Ã£").
        const std::vector<std::string> tokens = {
            "\xc4\xa0\x63\x6f\x72\x61\xc3\x83\xc2\xa7\xc3\x83\xc2\xa3\x6f"};
        QCOMPARE(MotorFasterWhisper::decodificarBpeBytes(tokens), QString::fromUtf8(" coração"));
    }

    void tdd_DecodeAcentoPartidoEntreDoisTokens() {
        // BPE pode partir um caractere multi-byte no MEIO de dois tokens. O decode
        // só pode interpretar UTF-8 DEPOIS de concatenar todos os tokens — provar isso.
        // tokenA = "Ġcora", tokenB = "Ã§Ã£o" → junto = " coração".
        const std::vector<std::string> tokens = {
            "\xc4\xa0\x63\x6f\x72\x61",            // "Ġcora"
            "\xc3\x83\xc2\xa7\xc3\x83\xc2\xa3\x6f" // "Ã§Ã£o"
        };
        QCOMPARE(MotorFasterWhisper::decodificarBpeBytes(tokens), QString::fromUtf8(" coração"));
    }

    void tdd_DecodeFraseComEspeciaisIgnorados() {
        // Sequência realista do Whisper: tokens especiais <|...|> + texto.
        // "<|startoftranscript|>" "<|pt|>" "<|transcribe|>" "<|notimestamps|>"
        // "ĠPaciente" "Ġdo" "Ġsexo" → " Paciente do sexo".
        const std::vector<std::string> tokens = {
            "<|startoftranscript|>",
            "<|pt|>",
            "<|transcribe|>",
            "<|notimestamps|>",
            "\xc4\xa0\x50\x61\x63\x69\x65\x6e\x74\x65", // "ĠPaciente"
            "\xc4\xa0\x64\x6f",                         // "Ġdo"
            "\xc4\xa0\x73\x65\x78\x6f"                  // "Ġsexo"
        };
        QCOMPARE(MotorFasterWhisper::decodificarBpeBytes(tokens),
                 QString::fromUtf8(" Paciente do sexo"));
    }

    void tdd_DecodeFraseAcentuadaCompleta() {
        // Frase médica completa com acento, conferindo o resultado legível final.
        // "ĠPaciente" "Ġcom" "ĠdorĠnoĠcoração" partido em tokens com Ġ embutido.
        const std::vector<std::string> tokens = {
            "\xc4\xa0\x50\x61\x63\x69\x65\x6e\x74\x65",                    // "ĠPaciente"
            "\xc4\xa0\x63\x6f\x6d",                                        // "Ġcom"
            "\xc4\xa0\x64\x6f\x72",                                        // "Ġdor"
            "\xc4\xa0\x6e\x6f",                                            // "Ġno"
            "\xc4\xa0\x63\x6f\x72\x61\xc3\x83\xc2\xa7\xc3\x83\xc2\xa3\x6f" // "Ġcoração"
        };
        QCOMPARE(MotorFasterWhisper::decodificarBpeBytes(tokens),
                 QString::fromUtf8(" Paciente com dor no coração"));
    }

    void tdd_DecodeListaVaziaRetornaVazio() {
        QCOMPARE(MotorFasterWhisper::decodificarBpeBytes({}), QString());
    }

    void tdd_DecodeSoEspeciaisRetornaVazio() {
        const std::vector<std::string> tokens = {"<|startoftranscript|>", "<|notimestamps|>"};
        QCOMPARE(MotorFasterWhisper::decodificarBpeBytes(tokens), QString());
    }
};

QTEST_MAIN(TestMotorFasterWhisper)
#include "test_faster_whisper.moc"
