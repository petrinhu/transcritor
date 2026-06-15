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

    // ID-30: ao adicionar o 9º paciente (teto), a lista emite o aviso de limite
    // exatamente uma vez. O médico não conta para o teto.
    void tdd_limiteFalantesAviso() {
        ListaFalantes lista;
        QSignalSpy spy(&lista, &ListaFalantes::limiteFalantesAtingido);

        lista.adicionarFalante("MEDICO", "Dr. Silva", Qt::blue);
        for (int i = 1; i <= 8; ++i)
            lista.adicionarFalante(QString("PACIENTE %1").arg(i),
                                   QString("PACIENTE %1").arg(i), Qt::green);

        QCOMPARE(spy.count(), 0);                 // médico + 8 pacientes: ainda sob o teto
        QVERIFY(!lista.limiteAtingido());

        lista.adicionarFalante("PACIENTE 9", "PACIENTE 9", Qt::green);  // 9º paciente

        QCOMPARE(lista.totalPacientes(), 9);
        QVERIFY(lista.limiteAtingido());
        QCOMPARE(spy.count(), 1);                 // disparou exatamente uma vez
        const QString aviso = spy.takeFirst().at(0).toString();
        QVERIFY(aviso.contains(QString::fromUtf8("Limite de pacientes")));
        QVERIFY(aviso.contains("9"));

        // 10ª adição não re-emite (avisoEmitido_ trava o spam)
        lista.adicionarFalante("PACIENTE 10", "PACIENTE 10", Qt::green);
        QSignalSpy spy2(&lista, &ListaFalantes::limiteFalantesAtingido);
        lista.adicionarFalante("PACIENTE 11", "PACIENTE 11", Qt::green);
        QCOMPARE(spy2.count(), 0);

        // limpar() reseta o estado para a próxima sessão
        lista.limpar();
        QVERIFY(!lista.limiteAtingido());
        QCOMPARE(lista.totalPacientes(), 0);
    }

    // ID-30: id "Desconhecido" (backend já estourou o teto) dispara o aviso
    // mesmo sem a UI ter visto os 9 slots intermediários.
    void tdd_limiteDesconhecidoTambemAvisa() {
        ListaFalantes lista;
        QSignalSpy spy(&lista, &ListaFalantes::limiteFalantesAtingido);
        lista.adicionarFalante("Desconhecido", "Desconhecido", Qt::gray);
        QCOMPARE(spy.count(), 1);
    }

    // ID-293c: adicionarFalanteManual cria item com id sintético MANUAL_N e
    // emite o sinal com o id gerado e o nome dado.
    void tdd_adicionarFalanteManualCriaItemEEmite() {
        ListaFalantes lista;
        QSignalSpy spy(&lista, &ListaFalantes::falanteAdicionadoManual);

        const QString id = lista.adicionarFalanteManual("Acompanhante");

        QCOMPARE(id, QString("MANUAL_1"));
        QCOMPARE(lista.count(), 1);
        QCOMPARE(lista.item(0)->text(), QString("Acompanhante"));
        QCOMPARE(lista.item(0)->data(Qt::UserRole).toString(), QString("MANUAL_1"));
        QCOMPARE(spy.count(), 1);
        auto args = spy.takeFirst();
        QCOMPARE(args[0].toString(), QString("MANUAL_1"));
        QCOMPARE(args[1].toString(), QString("Acompanhante"));
    }

    // ID-293c: nome vazio cai no fallback MANUAL_N (gate 293b pega depois).
    void tdd_adicionarFalanteManualVazioUsaIdComoNome() {
        ListaFalantes lista;
        const QString id = lista.adicionarFalanteManual("   ");
        QCOMPARE(id, QString("MANUAL_1"));
        QCOMPARE(lista.item(0)->text(), QString("MANUAL_1"));
    }

    // ID-293c: removerFalante tira o item e emite falanteRemovido.
    void tdd_removerFalanteEmiteSinal() {
        ListaFalantes lista;
        lista.adicionarFalante("PACIENTE_1", "João", Qt::green);
        lista.adicionarFalante("PACIENTE_2", "Maria", Qt::red);
        QSignalSpy spy(&lista, &ListaFalantes::falanteRemovido);

        lista.removerFalante("PACIENTE_1");

        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.takeFirst().at(0).toString(), QString("PACIENTE_1"));
        QCOMPARE(lista.count(), 1);
        QCOMPARE(lista.item(0)->data(Qt::UserRole).toString(), QString("PACIENTE_2"));
        QCOMPARE(lista.totalPacientes(), 1);  // decrementou
    }

    // ID-293c: fundirFalantes remove a origem e emite falantesFundidos(o,d).
    void tdd_fundirFalantesRemoveOrigemEEmite() {
        ListaFalantes lista;
        lista.adicionarFalante("PACIENTE_1", "João", Qt::green);
        lista.adicionarFalante("PACIENTE_2", "João S.", Qt::red);
        QSignalSpy spy(&lista, &ListaFalantes::falantesFundidos);

        lista.fundirFalantes("PACIENTE_2", "PACIENTE_1");

        QCOMPARE(spy.count(), 1);
        auto args = spy.takeFirst();
        QCOMPARE(args[0].toString(), QString("PACIENTE_2"));  // origem
        QCOMPARE(args[1].toString(), QString("PACIENTE_1"));  // destino
        QCOMPARE(lista.count(), 1);                            // origem sumiu
        QCOMPARE(lista.item(0)->data(Qt::UserRole).toString(), QString("PACIENTE_1"));
    }

    // ID-293c: fundir com origem == destino é no-op (não remove nem emite garbage).
    void tdd_fundirMesmoIdNaoRemove() {
        ListaFalantes lista;
        lista.adicionarFalante("PACIENTE_1", "João", Qt::green);
        lista.fundirFalantes("PACIENTE_1", "PACIENTE_1");
        QCOMPARE(lista.count(), 1);
    }

    // ID-67: smoke test — setFalanteAtivo aplica/agenda o pulse sem crashar,
    // inclusive em sequência rápida (troca de ativo antes do timeout).
    void tdd_pulseAnimationNaoCrasha() {
        ListaFalantes lista;
        lista.adicionarFalante("MEDICO",     "Dr. Silva",     Qt::blue);
        lista.adicionarFalante("PACIENTE 1", "João da Silva", Qt::green);

        lista.setFalanteAtivo("MEDICO");
        lista.setFalanteAtivo("PACIENTE 1");   // troca antes do timeout
        lista.setFalanteAtivo("MEDICO");
        lista.setFalanteAtivo("INEXISTENTE");  // id ausente: no-op seguro

        QCOMPARE(lista.currentItem()->data(Qt::UserRole).toString(), QString("MEDICO"));

        // deixa o timer de 500ms disparar e restaurar o fundo sem crash
        QTest::qWait(ListaFalantes::PULSE_MS + 120);
        QVERIFY(true);
    }
};

QTEST_MAIN(TestListaFalantes)
#include "test_lista_falantes.moc"
