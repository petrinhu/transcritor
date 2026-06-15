// tests/test_reconciliador_falantes.cpp
// ID-293c: lógica pura do redirect REVERSÍVEL de merge de falantes.
#include <QtTest/QtTest>
#include "frontend/reconciliador_falantes.hpp"

class TestReconciliadorFalantes : public QObject {
    Q_OBJECT

    static SegmentoTranscricao seg(const QString& id, const QString& txt) {
        SegmentoTranscricao s;
        s.falante_id = id;
        s.texto      = txt;
        s.ts_ms      = 1000;
        return s;
    }

private slots:
    // resolver(): id sem redirect retorna ele mesmo.
    void tdd_resolverSemRedirect() {
        QMap<QString, QString> r;
        QCOMPARE(ReconciliadorFalantes::resolver("PACIENTE_1", r),
                 QString("PACIENTE_1"));
    }

    // fundir() + resolver(): origem passa a resolver para destino (reversível).
    void tdd_fundirRedirecionaOrigemParaDestino() {
        QMap<QString, QString> r;
        ReconciliadorFalantes::fundir(r, "PACIENTE_2", "PACIENTE_1");
        QCOMPARE(ReconciliadorFalantes::resolver("PACIENTE_2", r),
                 QString("PACIENTE_1"));
        QCOMPARE(ReconciliadorFalantes::resolver("PACIENTE_1", r),
                 QString("PACIENTE_1"));  // destino inalterado
    }

    // Reversibilidade: desfazer remove o redirect e o falante reaparece.
    void tdd_desfazerRestauraOrigem() {
        QMap<QString, QString> r;
        ReconciliadorFalantes::fundir(r, "PACIENTE_2", "PACIENTE_1");
        QVERIFY(ReconciliadorFalantes::desfazer(r, "PACIENTE_2"));
        QCOMPARE(ReconciliadorFalantes::resolver("PACIENTE_2", r),
                 QString("PACIENTE_2"));  // voltou a ser ele mesmo
        QVERIFY(!ReconciliadorFalantes::desfazer(r, "PACIENTE_2"));  // já não há
    }

    // Cadeia A→B→C colapsa para grafo plano (A→C, B→C) sem laços quebrados.
    void tdd_cadeiaColapsaParaGrafoPlano() {
        QMap<QString, QString> r;
        ReconciliadorFalantes::fundir(r, "A", "B");
        ReconciliadorFalantes::fundir(r, "B", "C");
        QCOMPARE(ReconciliadorFalantes::resolver("A", r), QString("C"));
        QCOMPARE(ReconciliadorFalantes::resolver("B", r), QString("C"));
        // Grafo plano: A aponta direto para C (não para B).
        QCOMPARE(r.value("A"), QString("C"));
    }

    // aplicar(): produz cópia com falante_id resolvido, sem tocar nos originais.
    void tdd_aplicarResolveSemMutarOriginais() {
        QVector<SegmentoTranscricao> segs = {
            seg("PACIENTE_1", "olá"),
            seg("PACIENTE_2", "dói aqui"),
        };
        QMap<QString, QString> r;
        ReconciliadorFalantes::fundir(r, "PACIENTE_2", "PACIENTE_1");

        const auto out = ReconciliadorFalantes::aplicar(segs, r);
        QCOMPARE(out.size(), 2);
        QCOMPARE(out[0].falante_id, QString("PACIENTE_1"));
        QCOMPARE(out[1].falante_id, QString("PACIENTE_1"));  // redirecionado
        // originais intactos (reversível: o dado não foi reescrito):
        QCOMPARE(segs[1].falante_id, QString("PACIENTE_2"));
    }

    // fundir() é no-op quando origem == destino (efetivo).
    void tdd_fundirMesmoIdEhNoOp() {
        QMap<QString, QString> r;
        ReconciliadorFalantes::fundir(r, "X", "X");
        QVERIFY(r.isEmpty());
    }

    // Guarda anti-ciclo: um laço acidental não trava resolver().
    void tdd_resolverNaoTravaEmCiclo() {
        QMap<QString, QString> r;
        r.insert("A", "B");
        r.insert("B", "A");  // ciclo construído à mão (fundir não criaria)
        const QString res = ReconciliadorFalantes::resolver("A", r);
        QVERIFY(res == "A" || res == "B");  // termina, não trava
    }
};

QTEST_APPLESS_MAIN(TestReconciliadorFalantes)
#include "test_reconciliador_falantes.moc"
