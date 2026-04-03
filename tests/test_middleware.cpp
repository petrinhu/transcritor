#include <QtTest>
#include "middleware/sanitizador_medico.hpp"
#include "middleware/processador_comandos.hpp"
#include "middleware/anonimizador_lgpd.hpp"

class TestMiddleware : public QObject {
    Q_OBJECT

private slots:
    void testSanitizadorMedico() {
        SanitizadorMedico sanit;
        QString original = "A PA do paciente está normal.";
        QString resultado = sanit.processar(original);
        QVERIFY(resultado.contains("Pressão Arterial"));
    }

    void testProcessadorComandos() {
        ProcessadorComandos proc;
        
        // O processador faz trim() no final e limpa espaços extras
        QCOMPARE(proc.processar("ponto"), QString("."));
        QCOMPARE(proc.processar("vírgula"), QString(","));
        
        // Testar seções
        QString hda = proc.processar("histórico da doença");
        QVERIFY(hda.contains("## H.D.A."));
        
        // Testar limpeza
        QSignalSpy spy(&proc, &ProcessadorComandos::comandoLimparSolicitado);
        QString resultado = proc.processar("limpar tudo");
        QCOMPARE(resultado, QString(""));
        QCOMPARE(spy.count(), 1);
    }

    void testComandoAjuda() {
        ProcessadorComandos proc;
        QSignalSpy spy(&proc, &ProcessadorComandos::ajudaSolicitada);
        
        QString resultado = proc.processar("abrir ajuda");
        QCOMPARE(resultado, QString(""));
        QCOMPARE(spy.count(), 1);
        
        proc.processar("mostrar manual");
        QCOMPARE(spy.count(), 2);
    }

    void testAnonimizadorLGPD() {
        AnonimizadorLGPD anon;
        QString texto = "O paciente João Silva, CPF 123.456.789-00, reside na Rua das Flores.";
        QString resultado = anon.anonimizar(texto);
        
        QVERIFY(resultado != texto);
        QVERIFY(resultado.contains("[CPF_OCULTO]"));
    }
};

QTEST_MAIN(TestMiddleware)
#include "test_middleware.moc"
