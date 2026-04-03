#include <QtTest>
#include <QSettings>
#include "frontend/setup_wizard.hpp"
#include "frontend/lista_falantes.hpp"

class TestFrontend : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        QCoreApplication::setOrganizationName("VoiceMedicalTest");
        QCoreApplication::setApplicationName("TranscritorTest");
    }

    void testSettingsPersistence() {
        QSettings settings;
        settings.clear();
        SetupWizard wizard;
        QVERIFY(wizard.page(0) != nullptr);
        QVERIFY(wizard.page(1) != nullptr);
        QVERIFY(wizard.page(2) != nullptr);
        QVERIFY(wizard.page(3) != nullptr);
    }

    void testFirstRunFlag() {
        QSettings settings;
        settings.setValue("geral/primeira_execucao", true);
        QVERIFY(settings.value("geral/primeira_execucao").toBool() == true);
        FinishPage page;
        QCOMPARE(settings.value("geral/primeira_execucao").toBool(), false);
    }

    void testListaFalantesAtivo() {
        ListaFalantes lista;
        lista.adicionarFalante("Paciente 1", Qt::red);
        
        // Novo método que vamos implementar
        lista.setFalanteAtivo("Paciente 1");
        
        QCOMPARE(lista.falanteAtivo(), QString("Paciente 1"));
        
        lista.setFalanteAtivo("médico");
        QCOMPARE(lista.falanteAtivo(), QString("médico"));
    }
};

QTEST_MAIN(TestFrontend)
#include "test_frontend.moc"
