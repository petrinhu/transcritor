#include "foundation/segmento_transcricao.hpp"
#include "utils/formatador_txt.hpp"
#include <QDateTime>
#include <QMap>
#include <QTimeZone>
#include <QVector>
#include <QtTest/QtTest>

class TestFormatadorTxt : public QObject {
    Q_OBJECT
private slots:
    void tdd_formatadorTxtResolveAlias() {
        FormatadorTXT fmt;
        QVector<SegmentoTranscricao> segs;
        SegmentoTranscricao seg;
        seg.ts_ms = 0;
        seg.falante_id = "PACIENTE 1";
        seg.texto = "Olá";
        seg.confianca = 0.9f;
        segs.append(seg);
        QMap<QString, QString> aliases;
        aliases["PACIENTE 1"] = "João";
        QString resultado = fmt.formatar(segs, aliases, "Teste");
        QVERIFY(resultado.contains("[João]:"));
        QVERIFY(!resultado.contains("[PACIENTE 1]:"));
    }
    void tdd_formatadorTxtFallbackSemAlias() {
        FormatadorTXT fmt;
        QVector<SegmentoTranscricao> segs;
        SegmentoTranscricao seg;
        seg.ts_ms = 0;
        seg.falante_id = "PACIENTE 1";
        seg.texto = "Olá";
        seg.confianca = 0.9f;
        segs.append(seg);
        QString resultado = fmt.formatar(segs, {}, "Teste");
        QVERIFY(resultado.contains("[PACIENTE 1]:"));
    }
    void tdd_formatoDataHoraPipeColchetes() {
        const int64_t ts = 1750000000000LL;
        QVector<SegmentoTranscricao> segs;
        segs.push_back({ts, "pessoa_0", "dor abdominal", 0.9f});
        FormatadorTXT f;
        const QString out = f.formatar(segs, {{"pessoa_0", "Medico"}}, {});
        const QString carimbo = QDateTime::fromMSecsSinceEpoch(ts, QTimeZone::systemTimeZone())
                                    .toString("dd/MM/yyyy - HH:mm:ss.zzz");
        QVERIFY2(out.contains(carimbo + " | [Medico]: dor abdominal"),
                 qPrintable("linha no formato esperado ausente; saida=\n" + out));
    }
};
QTEST_GUILESS_MAIN(TestFormatadorTxt)
#include "test_formatador_txt.moc"
