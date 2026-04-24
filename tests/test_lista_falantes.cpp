// tests/test_lista_falantes.cpp
#include <QtTest/QtTest>
#include <QApplication>
#include "frontend/lista_falantes.hpp"
#include <QSignalSpy>

class TestListaFalantes : public QObject {
    Q_OBJECT
private slots:
    void tdd_adicionarFalanteComDisplayName() {
        ListaFalantes lista;
        lista.adicionarFalante("PACIENTE 1", "João da Silva", Qt::green);
        QCOMPARE(lista.count(), 1);
        QCOMPARE(lista.item(0)->text(), QString("João da Silva"));
        QCOMPARE(lista.item(0)->data(Qt::UserRole).toString(), QString("PACIENTE 1"));
    }

    void tdd_corDoFalanteRetornaCorCorreta() {
        ListaFalantes lista;
        lista.adicionarFalante("MEDICO", "Dr. Silva", Qt::blue);
        QCOMPARE(lista.corDoFalante("MEDICO"), QColor(Qt::blue));
    }

    void tdd_corDoFalanteDesconhecidoRetornaGray() {
        ListaFalantes lista;
        QCOMPARE(lista.corDoFalante("DESCONHECIDO"), QColor(Qt::gray));
    }

    void tdd_renomearFalanteEmiteSinal() {
        ListaFalantes lista;
        lista.adicionarFalante("PACIENTE 1", "PACIENTE 1", Qt::green);
        QSignalSpy spy(&lista, &ListaFalantes::falanteRenomeado);

        lista.renomearFalante("PACIENTE 1", "João");

        QCOMPARE(spy.count(), 1);
        auto args = spy.takeFirst();
        QCOMPARE(args[0].toString(), QString("PACIENTE 1"));
        QCOMPARE(args[1].toString(), QString("João"));
        QCOMPARE(lista.item(0)->text(), QString("João"));
    }

    void tdd_renomearFalanteVazioNaoEmite() {
        ListaFalantes lista;
        lista.adicionarFalante("PACIENTE 1", "João", Qt::green);
        QSignalSpy spy(&lista, &ListaFalantes::falanteRenomeado);

        lista.renomearFalante("PACIENTE 1", "");

        QCOMPARE(spy.count(), 0);
        QCOMPARE(lista.item(0)->text(), QString("João"));
    }

    void tdd_limparNaoReadiciona() {
        ListaFalantes lista;
        lista.adicionarFalante("MEDICO", "Dr. Silva", Qt::blue);
        lista.limpar();
        QCOMPARE(lista.count(), 0);
    }

    void tdd_setFalanteAtivoBuscaPorUserRole() {
        ListaFalantes lista;
        lista.adicionarFalante("MEDICO",     "Dr. Silva",     Qt::blue);
        lista.adicionarFalante("PACIENTE 1", "João da Silva", Qt::green);

        lista.setFalanteAtivo("PACIENTE 1");

        QCOMPARE(lista.currentItem()->data(Qt::UserRole).toString(), QString("PACIENTE 1"));
    }

    void tdd_roundRobinAcimaDe6Falantes() {
        ListaFalantes lista;
        QList<QColor> paleta = {Qt::blue, QColor("#5cd674"), QColor("#d4a44a"),
                                QColor("#a44ad4"), QColor("#d4d44a"), QColor("#d44a9e")};
        for (int i = 0; i < 6; ++i)
            lista.adicionarFalante(QString("F%1").arg(i), QString("F%1").arg(i), paleta[i]);

        lista.adicionarFalante("F6", "F6", paleta[0]);
        QCOMPARE(lista.corDoFalante("F6"), QColor(Qt::blue));
    }
};

QTEST_MAIN(TestListaFalantes)
#include "test_lista_falantes.moc"
