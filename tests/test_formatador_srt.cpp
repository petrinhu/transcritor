/**
 * @file test_formatador_srt.cpp
 * @brief Testes do FormatadorSRT: formato de legenda + resistência a injection.
 *
 * Cobertura: numeração sequencial, timestamp SRT (HH:MM:SS,mmm), texto/falante,
 *            e robustez contra conteúdo hostil no nome do falante (ID-240).
 *
 * Nota de segurança (OWASP A03 / CWE-79 / CWE-116): SRT é renderizado por
 * players (libass/VLC) que interpretam um subset de tags. O formatador não
 * documenta que a saída é não-confiável; tags controláveis pelo falante não
 * devem quebrar o arquivo nem sobreviver abertas.
 */

#include "foundation/segmento_transcricao.hpp"
#include "utils/formatador_srt.hpp"
#include <QRegularExpression>
#include <QtTest>

class TestFormatadorSRT : public QObject {
    Q_OBJECT

private:
    // Helper: cria um SegmentoTranscricao simples (mesmo padrão de
    // test_formatador_markdown.cpp para consistência da suite).
    static SegmentoTranscricao makeSeg(int64_t ts, const QString& falante, const QString& texto) {
        SegmentoTranscricao s;
        s.ts_ms = ts;
        s.falante_id = falante;
        s.texto = texto;
        s.confianca = 0.9f;
        return s;
    }

private slots:

    // ─── Formato básico ──────────────────────────────────────────────────────

    void tdd_formatadorSrtSegmentoBasico() {
        FormatadorSRT fmt;
        QString saida = fmt.formatar({makeSeg(0, "MÉDICO", "Olá mundo")}, {}, "T");

        QVERIFY2(saida.contains("1\n"), "Falta o número sequencial '1'");
        QVERIFY2(saida.contains("00:00:00,000"), "Falta o timestamp SRT de início");
        QVERIFY2(saida.contains("Olá mundo"), "Falta o texto do segmento");
    }

    // ─── Segurança / injection (ID-240) ───────────────────────────────────────

    // ─── Timecode relativo ao primeiro segmento ──────────────────────────────

    // Garante que ts_ms absoluto (epoch ~1.75e12) é ancorando no 1º segmento,
    // produzindo timecodes SRT relativos em vez de gigantes.
    void tdd_timecodeRelativoAoPrimeiroSegmento() {
        const int64_t base = 1750000000000LL; // ts_ms absoluto (epoch) qualquer
        QVector<SegmentoTranscricao> segs;
        segs.push_back({base, "pessoa_0", "primeira fala", 0.9f});
        segs.push_back({base + 2000, "pessoa_1", "segunda fala", 0.9f});
        segs.push_back({base + 5500, "pessoa_0", "terceira fala", 0.9f});
        FormatadorSRT f;
        const QString out = f.formatar(segs, {}, {});
        QVERIFY2(out.contains("00:00:00,000 --> 00:00:02,000"),
                 qPrintable("cue 1 relativo ausente; saida=\n" + out));
        QVERIFY2(out.contains("00:00:02,000 --> 00:00:05,500"),
                 qPrintable("cue 2 relativo ausente; saida=\n" + out));
        QVERIFY(out.contains("pessoa_0: primeira fala"));
    }

    // ─── ID-397: timecode usa início REAL da fala (não o fechamento da janela) ──
    //
    // seg.ts_ms marca o FIM da janela de áudio, não o início (contrato
    // Foundation, ID-373). Sem duracao_ms para converter, cada legenda nascia
    // deslocada pra frente por uma janela inteira inteira e a 1a fala do
    // áudio sumia do eixo. Os testes abaixo provam a fórmula:
    //   inicio_real = ts_ms - duracao_ms ; fim_real = ts_ms

    void tdd_srtUsaInicioRealDaFala() {
        // seg1: fala de 5000ms a 10000ms (ts_ms=10000, duracao_ms=5000)
        // seg2: fala de 12000ms a 16000ms (ts_ms=16000, duracao_ms=4000)
        QVector<SegmentoTranscricao> segs;
        segs.push_back({10000, "pessoa_0", "primeira fala", 0.9f, 5000});
        segs.push_back({16000, "pessoa_1", "segunda fala", 0.9f, 4000});
        FormatadorSRT f;
        const QString out = f.formatar(segs, {}, {});
        // Ancora = início real do seg1 = 10000-5000 = 5000.
        // seg1: inicio=5000-5000=0 ; fim=10000-5000=5000
        QVERIFY2(out.contains("00:00:00,000 --> 00:00:05,000"),
                 qPrintable("cue 1 com inicio/fim reais esperado; saida=\n" + out));
        // seg2: inicio=(16000-4000)-5000=7000 ; fim=16000-5000=11000
        QVERIFY2(out.contains("00:00:07,000 --> 00:00:11,000"),
                 qPrintable("cue 2 com inicio/fim reais esperado; saida=\n" + out));
    }

    void tdd_srtAncoraNoInicioDaPrimeiraFala() {
        // seg único: ts_ms=5000 (fim da fala), duracao_ms=5000 → inicio real=0.
        // O SRT deve começar em 00:00:00,000 correspondendo ao INÍCIO da fala,
        // não ao fechamento da janela (que seria ts_ms=5000 se não corrigido).
        QVector<SegmentoTranscricao> segs;
        segs.push_back({5000, "pessoa_0", "fala unica", 0.9f, 5000});
        FormatadorSRT f;
        const QString out = f.formatar(segs, {}, {});
        QVERIFY2(out.contains("00:00:00,000 --> 00:00:05,000"),
                 qPrintable("ancora deve ser o inicio real da 1a fala; saida=\n" + out));
    }

    void tdd_srtFallbackLegadoSemDuracao() {
        // duracao_ms=0 (default da inicializacao agregada de 4 campos) =
        // segmento legado, pre-ID-373: preserva o comportamento antigo
        // (ts_ms tratado como inicio; fim = inicio do proximo segmento).
        QVector<SegmentoTranscricao> segs;
        segs.push_back({0, "pessoa_0", "primeira fala", 0.9f});
        segs.push_back({3000, "pessoa_1", "segunda fala", 0.9f});
        FormatadorSRT f;
        const QString out = f.formatar(segs, {}, {});
        QVERIFY2(out.contains("00:00:00,000 --> 00:00:03,000"),
                 qPrintable("fallback legado deve preservar comportamento antigo; saida=\n" + out));
    }

    void tdd_srtNuncaGeraTimecodeNegativo() {
        // duracao_ms maior que (ts_ms - ancora): sem clamp, t_inicio seria negativo.
        QVector<SegmentoTranscricao> segs;
        // seg1: ancora = inicio real = 10000-2000 = 8000.
        segs.push_back({10000, "pessoa_0", "primeira fala", 0.9f, 2000});
        // seg2 (cue ALVO): duracao_ms (9000) maior que (ts_ms-ancora)=(11000-8000)=3000
        // → inicio_real bruto = 11000-9000 = 2000, que e MENOR que a ancora (8000).
        // SEM o clamp: t_inicio = 2000-8000 = -6000 → formatarTempoSRT(-6000) formata
        // "00:00:-6,000" (msec=0, s=-6, m=0, h=0 — divisao/modulo truncam para 0 na
        // hora/minuto, sobrando o sinal só no campo de segundos).
        // COM o clamp (std::max<int64_t>(0, ...) em formatador_srt.cpp): t_inicio=0 →
        // "00:00:00,000". t_fim de seg2 = fimRealMs=11000, 11000-8000=3000 (positivo,
        // não afetado pelo clamp) → cue2 esperado = "00:00:00,000 --> 00:00:03,000".
        segs.push_back({11000, "pessoa_1", "segunda fala", 0.9f, 9000});
        FormatadorSRT f;
        const QString out = f.formatar(segs, {}, {});

        // Cada timecode precisa casar EXATAMENTE com HH:MM:SS,mmm (todo digito). Um
        // '-' em qualquer campo (ex.: "00:00:-6,000", que e o que o clamp SEM
        // std::max produziria) quebra o casamento e falha aqui. A assertiva antiga
        // (!contains("-,")) não pega esse formato porque o '-' fica colado ao digito
        // seguinte, nunca a uma vírgula.
        static const QRegularExpression timecodeValido(R"(^\d{2}:\d{2}:\d{2},\d{3}$)");
        const QStringList linhas = out.split('\n', Qt::SkipEmptyParts);
        int linhasDeTimecode = 0;
        for (const QString& linha : linhas) {
            if (!linha.contains(" --> "))
                continue;
            ++linhasDeTimecode;
            const QStringList partes = linha.split(" --> ");
            QVERIFY2(partes.size() == 2, qPrintable("linha de timecode malformada: " + linha));
            for (const QString& tc : partes) {
                QVERIFY2(timecodeValido.match(tc).hasMatch(),
                         qPrintable("timecode fora do formato HH:MM:SS,mmm (sinal negativo "
                                    "escapou do clamp?): '" +
                                    tc + "'; saida=\n" + out));
            }
        }
        QCOMPARE(linhasDeTimecode, 2); // 2 segmentos = 2 linhas de timecode

        // Assertiva direta no cue ALVO (seg2, cujo inicio bruto seria negativo): exige
        // o timecode CLAMPADO exato, não apenas "contém 00:00:00,000 em algum lugar"
        // (isso o cue1 já satisfaz trivialmente por definição da âncora, mesmo se o
        // clamp do cue2 falhar). Se o clamp sumir, esta string não aparece — aparece
        // "00:00:-6,000 --> 00:00:03,000" no lugar.
        QVERIFY2(out.contains("00:00:00,000 --> 00:00:03,000"),
                 qPrintable("cue do seg2 (inicio real bruto negativo sem o clamp) nao "
                            "encontrado com o timecode clampado esperado; saida=\n" +
                            out));
    }

    // ─── Segurança / injection (ID-240) ───────────────────────────────────────

    // Nome do falante com tag HTML/markup aberta e não fechada.
    // "</div><script>" não deve crashar a geração nem deixar uma tag aberta
    // que um player capaz de markup interpretaria.
    void tdd_formatadorSrtInjectionNome() {
        FormatadorSRT fmt;
        SegmentoTranscricao seg = makeSeg(0, "</div><script>", "Paciente relata dor.");

        // 1) Não pode crashar / lançar com markup hostil no nome — se lançar,
        //    o QtTest captura e marca o slot como falha (sem derrubar o processo).
        QString saida = fmt.formatar({seg}, {}, "T");

        // 2) Não deve sobreviver uma tag <script> crua na saída renderizável.
        QVERIFY2(!saida.contains("<script>"),
                 "Nome do falante injetou tag <script> crua no SRT (CWE-79). "
                 "Escapar '<' / '>' ou sanitizar o nome.");
    }
};

QTEST_GUILESS_MAIN(TestFormatadorSRT)
#include "test_formatador_srt.moc"
