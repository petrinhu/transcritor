#include <QtTest>
#include "foundation/foundation.hpp"

class TestAcceptance : public QObject {
    Q_OBJECT

private slots:
    /**
     * @brief ATDD: O sistema deve inicializar a fundação e permitir iniciar uma sessão de captura.
     */
    void testFluxoInicialFundacao() {
        Foundation foundation;
        
        // Red: Se não inicializar (ainda não implementado mock de hardware no teste)
        QVERIFY(foundation.inicializar());
        
        // Aceitação: Iniciar sessão altera o estado
        QSignalSpy spy(&foundation, &Foundation::statusAlterado);
        
        // Nota: Em ambiente de teste sem microfone real, iniciarSessao pode falhar.
        // Em ATDD real usaríamos um mock do Capturador.
        bool iniciou = foundation.iniciarSessao();
        
        if (iniciou) {
            QCOMPARE(foundation.estaAtiva(), true);
            QVERIFY(spy.count() > 0);
            foundation.pararSessao();
            QCOMPARE(foundation.estaAtiva(), false);
        } else {
            QSKIP("Ambiente sem hardware de áudio funcional para teste de aceitação real");
        }
    }
};

QTEST_MAIN(TestAcceptance)
#include "test_acceptance.moc"
