/**
 * @file test_frontend.cpp
 * @brief ATDD + TDD — Frontend: SetupWizard (ID 20) e ListaFalantes.
 */

#include <QtTest>
#include <QSettings>
#include <QCheckBox>
#include <QLineEdit>
#include "frontend/setup_wizard.hpp"
#include "frontend/lista_falantes.hpp"
#include "frontend/doctor_lock.hpp"

class TestFrontend : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        QCoreApplication::setOrganizationName("VoiceMedicalTest");
        QCoreApplication::setApplicationName("TranscritorTest");
    }

    void init() {
        // Limpa settings antes de cada teste
        QSettings settings;
        settings.clear();
        settings.sync();
    }

    // ── ATDD ID 20: Wizard deve exibir por padrão (sem settings) ─────────────

    void atdd_deveExibirPorPadraoSemSettings() {
        // Critério de aceitação: sem qualquer setting salvo, o wizard deve aparecer
        QVERIFY2(SetupWizard::deveExibir(),
                 "SetupWizard::deveExibir() deve retornar true sem settings (primeira vez)");
    }

    void atdd_deveExibirQuandoConfiguradoTrue() {
        QSettings s;
        s.setValue("geral/exibir_wizard_ao_iniciar", true);
        QVERIFY(SetupWizard::deveExibir());
    }

    void atdd_naoDeveExibirQuandoConfiguradoFalse() {
        QSettings s;
        s.setValue("geral/exibir_wizard_ao_iniciar", false);
        QVERIFY(!SetupWizard::deveExibir());
    }

    // ── TDD ID 20: WelcomePage tem checkbox checked por padrão ───────────────

    void tdd_welcomePageTemCheckbox() {
        WelcomePage page;
        page.show();
        QCheckBox* chk = page.findChild<QCheckBox*>();
        QVERIFY2(chk != nullptr, "WelcomePage deve ter um QCheckBox");
    }

    void tdd_welcomePageCheckboxCheckedPorPadrao() {
        WelcomePage page;
        page.show();
        QCheckBox* chk = page.findChild<QCheckBox*>();
        QVERIFY(chk != nullptr);
        QVERIFY2(chk->isChecked(),
                 "Checkbox 'Exibir ao iniciar' deve estar marcado por padrão");
    }

    void tdd_welcomePageExibeMostrarSempre() {
        WelcomePage page;
        page.show();
        // Por padrão, mostrarSempre() deve retornar true
        QVERIFY(page.mostrarSempre());
    }

    // ── TDD ID 20: FinishPage NÃO salva settings no construtor ───────────────

    void tdd_finishPageNaoSalvaNoConstrutor() {
        QSettings s;
        s.clear();
        s.sync();

        {
            FinishPage page; // construtor não deve tocar em settings
            Q_UNUSED(page);
        }

        // Settings NÃO devem ter sido alterados pelo construtor
        QVERIFY2(!s.contains("geral/exibir_wizard_ao_iniciar"),
                 "FinishPage construtor NAO deve salvar geral/exibir_wizard_ao_iniciar");
        QVERIFY2(!s.contains("geral/primeira_execucao"),
                 "FinishPage construtor NAO deve salvar geral/primeira_execucao");
    }

    // ── TDD: SetupWizard tem 4 páginas ───────────────────────────────────────

    void tdd_wizardTem4Paginas() {
        SetupWizard wizard;
        QVERIFY(wizard.page(0) != nullptr);
        QVERIFY(wizard.page(1) != nullptr);
        QVERIFY(wizard.page(2) != nullptr);
        QVERIFY(wizard.page(3) != nullptr);
    }

    // ── ATDD ID 17: DoctorLock tem campo configurável para nome do médico ──────

    /**
     * @brief ATDD ID 17 — DoctorLock deve ter campo QLineEdit para nome.
     *
     * Critério de aceitação: o diálogo deve expor um QLineEdit para que
     * o usuário informe o nome do médico antes de calibrar a voz.
     */
    void atdd_doctorLockTemCampoNome() {
        DoctorLock dlg;
        dlg.show();
        QLineEdit* campo = dlg.findChild<QLineEdit*>("nomeInput");
        QVERIFY2(campo != nullptr,
                 "DoctorLock deve ter QLineEdit com objectName 'nomeInput'");
    }

    /**
     * @brief ATDD ID 17 — QLineEdit de DoctorLock deve ter padrão "MÉDICO".
     */
    void atdd_doctorLockNomePadraoEhMedico() {
        DoctorLock dlg;
        dlg.show();
        QLineEdit* campo = dlg.findChild<QLineEdit*>("nomeInput");
        QVERIFY(campo != nullptr);
        QCOMPARE(campo->text(), QString("MÉDICO"));
    }

    /**
     * @brief TDD ID 17 — DoctorLock respeita nome salvo em QSettings.
     *
     * Se "doctor/nome_medico" já estiver em QSettings, o QLineEdit deve
     * ser preenchido com esse valor no construtor.
     */
    void tdd_doctorLockCarregaNomeDoQSettings() {
        QSettings s;
        s.setValue("doctor/nome_medico", "Dr. Costa");
        s.sync();

        DoctorLock dlg;
        dlg.show();
        QLineEdit* campo = dlg.findChild<QLineEdit*>("nomeInput");
        QVERIFY(campo != nullptr);
        QCOMPARE(campo->text(), QString("Dr. Costa"));
    }

    // ── TDD: ListaFalantes ────────────────────────────────────────────────────

    void tdd_listaFalantesAtivo() {
        ListaFalantes lista;
        lista.adicionarFalante("Paciente 1", Qt::red);
        lista.setFalanteAtivo("Paciente 1");
        QCOMPARE(lista.falanteAtivo(), QString("Paciente 1"));

        lista.setFalanteAtivo("médico");
        QCOMPARE(lista.falanteAtivo(), QString("médico"));
    }
};

QTEST_MAIN(TestFrontend)
#include "test_frontend.moc"
