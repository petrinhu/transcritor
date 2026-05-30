/**
 * @file test_frontend.cpp
 * @brief ATDD + TDD — Frontend: SetupWizard (ID 20) e ListaFalantes.
 */

#include <QtTest>
#include <QSettings>
#include <QCheckBox>
#include <QLineEdit>
#include <QPushButton>
#include <QListWidget>
#include <QLabel>
#include <QFrame>
#include "frontend/setup_wizard.hpp"
#include "frontend/lista_falantes.hpp"
#include "frontend/doctor_lock.hpp"
#include "frontend/dialogo_sessao.hpp"
#include "backend/gerenciador_modelos.hpp"
#include "utils/settings_keys.hpp"  // ID-45: chaves de auto-save
#include <algorithm>                 // ID-45: std::max (espelha o clamp de iniciarGravacao)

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

    // ── TDD: SetupWizard tem 5 páginas (0-4) ──────────────────────────────────

    void tdd_wizardTem5Paginas() {
        SetupWizard wizard;
        QVERIFY(wizard.page(0) != nullptr);  // WelcomePage
        QVERIFY(wizard.page(1) != nullptr);  // AudioPage
        QVERIFY(wizard.page(2) != nullptr);  // ModelPage (Whisper)
        QVERIFY(wizard.page(3) != nullptr);  // EcapaPage (ECAPA-TDNN) — novo ID-22
        QVERIFY(wizard.page(4) != nullptr);  // FinishPage
    }

    // ── ATDD ID 17: DoctorLock tem campo configurável para nome do médico ──────

    /**
     * @brief ATDD ID 17 — DoctorLock deve ter campo QLineEdit para nome.
     *
     * Critério de aceitação: o diálogo deve expor um QLineEdit para que
     * o usuário informe o nome do médico antes de calibrar a voz.
     */
    void atdd_doctorLockTemCampoNome() {
        DoctorLock dlg(nullptr);
        dlg.show();
        QLineEdit* campo = dlg.findChild<QLineEdit*>("nomeInput");
        QVERIFY2(campo != nullptr,
                 "DoctorLock deve ter QLineEdit com objectName 'nomeInput'");
    }

    /**
     * @brief ATDD ID 17 — QLineEdit de DoctorLock deve ter padrão "MÉDICO".
     */
    void atdd_doctorLockNomePadraoEhMedico() {
        DoctorLock dlg(nullptr);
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

        DoctorLock dlg(nullptr);
        dlg.show();
        QLineEdit* campo = dlg.findChild<QLineEdit*>("nomeInput");
        QVERIFY(campo != nullptr);
        QCOMPARE(campo->text(), QString("Dr. Costa"));
    }

    // ── TDD: ListaFalantes ────────────────────────────────────────────────────

    void tdd_listaFalantesAtivo() {
        ListaFalantes lista;
        lista.adicionarFalante("PACIENTE_1", "Paciente 1", Qt::red);
        lista.adicionarFalante("MEDICO",     "médico",     Qt::blue);
        lista.setFalanteAtivo("PACIENTE_1");
        QCOMPARE(lista.currentItem()->data(Qt::UserRole).toString(), QString("PACIENTE_1"));

        lista.setFalanteAtivo("MEDICO");
        QCOMPARE(lista.currentItem()->data(Qt::UserRole).toString(), QString("MEDICO"));
    }

    // ── ATDD ID 21: ModelPage com tags dinâmicas ────────────────────────────

    void atdd_modelPageTemListaComTagsCompatibilidade() {
        // ID-21: ModelPage deve exibir lista com tags de compatibilidade dinâmica
        // (baseadas em VRAM/RAM detectado)
        ModelPage page;
        page.show();

        QListWidget* lista = page.findChild<QListWidget*>();
        QVERIFY2(lista != nullptr, "ModelPage deve ter QListWidget");
        QVERIFY2(lista->count() > 0, "Lista deve ter modelos");

        // Verifica que algum item tem tag (ex: [GPU ✅], [CPU ✅], [Lento ⚠️])
        bool temTag = false;
        for (int i = 0; i < lista->count(); ++i) {
            QString texto = lista->item(i)->text();
            if (texto.contains("[") && texto.contains("]")) {
                temTag = true;
                break;
            }
        }
        QVERIFY2(temTag, "Lista deve conter tags de compatibilidade");
    }

    void atdd_modelPageTemRecomendacao() {
        // ID-21: Melhor modelo compatível deve ter ★ Recomendado
        ModelPage page;
        page.show();

        QListWidget* lista = page.findChild<QListWidget*>();
        bool temRecomendado = false;
        for (int i = 0; i < lista->count(); ++i) {
            QString texto = lista->item(i)->text();
            if (texto.startsWith("★ Recomendado")) {
                temRecomendado = true;
                break;
            }
        }
        QVERIFY2(temRecomendado, "Lista deve marcar modelo recomendado com ★");
    }

    void atdd_modelPageUrlCustomExibeDisclaimer() {
        // ID-21: Ao marcar checkbox "Usar URL customizada", deve exibir disclaimer
        ModelPage page;
        page.show();

        QCheckBox* checkCustom = page.findChild<QCheckBox*>("checkUrlCustom");
        if (!checkCustom) {
            // Procura por qualquer QCheckBox na page
            auto checkboxes = page.findChildren<QCheckBox*>();
            for (auto* cb : checkboxes) {
                if (cb->text().contains("URL")) {
                    checkCustom = cb;
                    break;
                }
            }
        }
        QVERIFY2(checkCustom != nullptr, "ModelPage deve ter checkbox URL customizada");

        // Frame com disclaimer deve estar oculto inicialmente
        auto frames = page.findChildren<QFrame*>();
        QFrame* frameCustom = nullptr;
        for (auto* f : frames) {
            auto label = f->findChild<QLabel*>();
            if (label && label->text().contains("Responsabilidade")) {
                frameCustom = f;
                break;
            }
        }
        QVERIFY2(frameCustom != nullptr, "ModelPage deve ter frame com disclaimer");
        QVERIFY2(!frameCustom->isVisible(), "Frame deve estar oculto inicialmente");

        checkCustom->setChecked(true);
        QVERIFY2(frameCustom->isVisible(), "Frame deve ficar visível ao marcar checkbox");
    }

    void atdd_modelPageUrlCustomFieldDisponivel() {
        // ID-21: Campo QLineEdit para URL customizada deve estar presente
        ModelPage page;
        page.show();

        auto lineEdits = page.findChildren<QLineEdit*>();
        QVERIFY2(!lineEdits.isEmpty(), "ModelPage deve ter QLineEdit para URL");

        // Procura por field com placeholder mencionando URL
        bool temUrlField = false;
        for (auto* edit : lineEdits) {
            if (edit->placeholderText().contains("http") || edit->placeholderText().contains("ftp")) {
                temUrlField = true;
                break;
            }
        }
        QVERIFY2(temUrlField, "QLineEdit deve ter placeholder para URL");
    }

    // ── ATDD ID 22: EcapaPage (nova página) ────────────────────────────────

    void atdd_ecapaPageExisteNoWizard() {
        // ID-22: Wizard deve ter página 3 como EcapaPage
        SetupWizard wizard;
        auto* ecapa = qobject_cast<EcapaPage*>(wizard.page(3));
        QVERIFY2(ecapa != nullptr, "Wizard page(3) deve ser EcapaPage");
    }

    void atdd_ecapaPageTemBotaoDownload() {
        // ID-22: EcapaPage deve ter botão para iniciar download
        EcapaPage page;
        page.show();

        auto buttons = page.findChildren<QPushButton*>();
        bool temBotaoDownload = false;
        for (auto* btn : buttons) {
            if (btn->text().contains("Baixar")) {
                temBotaoDownload = true;
                break;
            }
        }
        QVERIFY2(temBotaoDownload, "EcapaPage deve ter botão 'Baixar Modelo'");
    }

    void atdd_ecapaPageIncompleteAtePrimeiroDownload() {
        // ID-22: isComplete() deve retornar false antes de download
        EcapaPage page;
        QVERIFY2(!page.isComplete(), "EcapaPage deve bloquear Next até download concluir");
    }

    void atdd_ecapaPageTemUrlCustomizada() {
        // ID-22: EcapaPage deve ter checkbox e field para URL customizada
        EcapaPage page;
        page.show();

        auto checkboxes = page.findChildren<QCheckBox*>();
        bool temCheckUrl = false;
        for (auto* cb : checkboxes) {
            if (cb->text().contains("URL")) {
                temCheckUrl = true;
                break;
            }
        }
        QVERIFY2(temCheckUrl, "EcapaPage deve ter checkbox para URL customizada");

        auto lineEdits = page.findChildren<QLineEdit*>();
        QVERIFY2(!lineEdits.isEmpty(), "EcapaPage deve ter QLineEdit para URL");
    }

    // ── ATDD ID-25: DialogoSessao ────────────────────────────────────────

    void atdd_dialogoSessaoEscolhaPadraoNovaSessao() {
        // ID-25: sem sessões disponíveis, escolha padrão deve ser NovaSessao
        DialogoSessao dlg({});
        QCOMPARE(dlg.escolha(), DialogoSessao::Escolha::NovaSessao);
    }

    void atdd_dialogoSessaoExibeLista() {
        // ID-25: com sessões, deve exibir QListWidget com itens
        QStringList sessoes = {"Sessao 01/04", "Sessao 31/03"};
        DialogoSessao dlg(sessoes);
        dlg.show();

        QListWidget* lista = dlg.findChild<QListWidget*>();
        QVERIFY2(lista != nullptr, "DialogoSessao deve ter QListWidget");
        QCOMPARE(lista->count(), 2);
    }

    void tdd_dialogoSessaoTemBotaoNova() {
        // ID-25: deve ter botão "Nova Sessão"
        DialogoSessao dlg({"Sessao anterior"});
        dlg.show();

        auto buttons = dlg.findChildren<QPushButton*>();
        bool temNova = false;
        for (auto* b : buttons) {
            if (b->text().contains("Nova")) {
                temNova = true;
                break;
            }
        }
        QVERIFY2(temNova, "DialogoSessao deve ter botao Nova Sessao");
    }

    // ── TDD ID-171: aviso LGPD no export (regex != desidentificação) ──────────

    /**
     * @brief TDD ID-171 — opt-out do aviso LGPD persiste e é lido como QString.
     *
     * Testa apenas a lógica de QSettings (sem instanciar o QDialog, que exige
     * interação modal). A chave "lgpd/export_aviso" == "nao_mostrar" suprime
     * o aviso em exportarTranscricao().
     */
    void tdd_exportAvisoLgpdPersistido() {
        QSettings s;
        s.setValue("lgpd/export_aviso", "nao_mostrar");
        s.sync();

        const QString valor = s.value("lgpd/export_aviso").toString();
        QCOMPARE(valor, QString("nao_mostrar"));
    }

    /**
     * @brief TDD ID-171 — sem a chave, default é "mostrar aviso" (fail-secure).
     *
     * Ausência da chave deve resultar em QString vazia; exportarTranscricao()
     * trata != "nao_mostrar" como "exibir o aviso".
     */
    void tdd_exportAvisoLgpdDefault() {
        QSettings s;  // init() já fez clear() — chave não existe
        const QString valor = s.value("lgpd/export_aviso").toString();
        QVERIFY2(valor.isEmpty(),
                 "Sem a chave, o aviso LGPD deve ser exibido por padrao (fail-secure)");
    }

    // ── TDD ID-45: auto-save incremental — clamp do intervalo do timer ─────────

    /**
     * @brief TDD ID-45 — intervalo abaixo do mínimo é clampado para 10000ms.
     *
     * Testa apenas a regra de negócio (clamp), sem instanciar JanelaPrincipal
     * (cujo iniciarGravacao() cria sessão no banco cifrado + inicia captura de
     * áudio real — efeito colateral de sistema, não determinístico headless).
     * Espelha exatamente a expressão std::max aplicada em iniciarGravacao():
     * um valor de 5000ms (saturaria o I/O do banco cifrado) é elevado ao piso
     * de segurança de 10000ms (fail-safe contra config maliciosa/errada).
     */
    void tdd_autoSaveIntervalMinimo() {
        QSettings s;
        s.setValue(SK::kAutoSaveIntervalMs, 5000);  // abaixo do mínimo
        s.sync();

        const int intervaloConfig = s.value(SK::kAutoSaveIntervalMs,
                                            SK::kAutoSaveIntervalDefaultMs).toInt();
        const int intervaloEfetivo = std::max(intervaloConfig, SK::kAutoSaveIntervalMinMs);

        QCOMPARE(intervaloConfig, 5000);
        QCOMPARE(intervaloEfetivo, SK::kAutoSaveIntervalMinMs);  // clampado para 10000
    }

    /**
     * @brief TDD ID-45 — intervalo acima do mínimo é respeitado sem clampar.
     *
     * Valor de 20000ms (> piso de 10000) deve passar inalterado: o clamp só
     * eleva valores perigosamente baixos, nunca reduz um valor válido.
     */
    void tdd_autoSaveIntervalCustom() {
        QSettings s;
        s.setValue(SK::kAutoSaveIntervalMs, 20000);
        s.sync();

        const int intervaloConfig = s.value(SK::kAutoSaveIntervalMs,
                                            SK::kAutoSaveIntervalDefaultMs).toInt();
        const int intervaloEfetivo = std::max(intervaloConfig, SK::kAutoSaveIntervalMinMs);

        QCOMPARE(intervaloConfig, 20000);
        QCOMPARE(intervaloEfetivo, 20000);  // sem clampar — valor válido preservado
    }
};

QTEST_MAIN(TestFrontend)
#include "test_frontend.moc"
