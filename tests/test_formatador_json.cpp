/**
 * @file test_formatador_json.cpp
 * @brief Testes do FormatadorJSON: validade do documento + escape correto.
 *
 * O FormatadorJSON serializa via QJsonObject/QJsonDocument (lib madura), que
 * faz escape contextual de aspas, backslash e caracteres de controle. Estes
 * testes confirmam que a saída permanece JSON VÁLIDO mesmo com conteúdo
 * adversarial no texto transcrito — i.e. que NÃO há concatenação manual de
 * string (anti-pattern CWE-116) que poderia quebrar a estrutura.
 */

#include <QtTest>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include "utils/formatador_json.hpp"
#include "foundation/segmento_transcricao.hpp"

class TestFormatadorJSON : public QObject {
    Q_OBJECT

private:
    static SegmentoTranscricao makeSeg(int64_t ts, const QString& falante, const QString& texto) {
        SegmentoTranscricao s;
        s.ts_ms      = ts;
        s.falante_id = falante;
        s.texto      = texto;
        s.confianca  = 0.9f;
        return s;
    }

private slots:

    void tdd_formatadorJsonValido() {
        FormatadorJSON fmt;
        QString saida = fmt.formatar({makeSeg(0, "MÉDICO", "Pressão 120/80.")}, {}, "Consulta");

        QJsonParseError err;
        QJsonDocument doc = QJsonDocument::fromJson(saida.toUtf8(), &err);
        QVERIFY2(!doc.isNull(),
                 qPrintable(QString("Saída não é JSON válido: %1").arg(err.errorString())));
    }

    // Texto com aspas e backslash — caracteres que QUEBRAM JSON se não
    // escapados. Se o formatador concatenasse strings manualmente, o
    // documento ficaria malformado. QJsonDocument escapa corretamente.
    void tdd_formatadorJsonCaracteresEspeciais() {
        FormatadorJSON fmt;
        const QString textoHostil =
            QStringLiteral(R"(diagnóstico "grave", tratamento \)");
        QString saida = fmt.formatar({makeSeg(0, "MÉDICO", textoHostil)}, {}, "Consulta");

        // 1) Documento permanece válido apesar de aspas e backslash.
        QJsonParseError err;
        QJsonDocument doc = QJsonDocument::fromJson(saida.toUtf8(), &err);
        QVERIFY2(!doc.isNull(),
                 qPrintable(QString("Aspas/backslash quebraram o JSON: %1")
                                .arg(err.errorString())));

        // 2) Round-trip: o texto desserializado deve bater com o original
        //    (escape correto preserva o conteúdo, não o corrompe).
        QJsonArray arr = doc.object()["segmentos"].toArray();
        QCOMPARE(arr.size(), 1);
        QCOMPARE(arr[0].toObject()["texto"].toString(), textoHostil);
    }
};

QTEST_GUILESS_MAIN(TestFormatadorJSON)
#include "test_formatador_json.moc"
