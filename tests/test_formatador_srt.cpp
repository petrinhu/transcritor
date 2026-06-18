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
