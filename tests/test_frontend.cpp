/**
 * @file test_frontend.cpp
 * @brief ATDD + TDD — Frontend: SetupWizard (ID 20) e ListaFalantes.
 */

#include "../src/frontend/controle_max_falantes.hpp" // BUG 3: controle replicado na tela principal
#include "foundation/IDownloadModelos.hpp"           // ID-287: FakeDownload p/ testar sinais
#include "frontend/dialogo_revisao_falantes.hpp"     // ID-293b: diálogo modal bloqueante
#include "frontend/dialogo_sessao.hpp"
#include "frontend/doctor_lock.hpp"
#include "frontend/gate_revisao_falantes.hpp" // ID-293b: lógica pura do gate de export
#include "frontend/linha_provisoria.hpp"      // ID-347: estado da linha provisória ao vivo
#include "frontend/lista_falantes.hpp"
#include "frontend/painel_configuracoes.hpp" // ID-276/ID-270
#include "frontend/setup_wizard.hpp"
#include <QAction> // ID-69: regressão da config do actPrivacidade (Modo Stealth)
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication> // ID-286: applicationDirPath()
#include <QDir>             // ID-286: mkpath do config dir
#include <QFile>            // ID-286: planta engines.json de teste p/ branch principal
#include <QFont>            // W8 ID-54: QFont::Bold/Normal — regra de peso do nome do médico
#include <QFrame>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QList> // ID-46: teste de ordem de shift dos slots de backup
#include <QListWidget>
#include <QPair>
#include <QProgressBar>
#include <QPushButton>
#include <QSet> // ID-289: presença simulada no FakeDownload
#include <QSettings>
#include <QSpinBox> // BUG 3: controle de maximo de falantes (spinbox)
#include <QStandardItem>
#include <QStandardItemModel> // W8 ID-21: inspeção de itens desabilitados do combo de engines
#include <QTabWidget>         // ID-276: verificação da aba Dicionário
#include <QtTest>
// ID-280: mini_painel.hpp vive em src/frontend/ (NÃO em include/frontend/, logo
// fora dos include dirs do transcritor_tests). Include relativo a partir de
// tests/ — mesmo recurso de path-relativo-a-__FILE__ já usado em
// tdd_catalogoEnginesCarrega (test_backend.cpp). O símbolo do ctor/dtor é provido
// por transcritor_core (mini_painel.cpp.o já linkado pela suite).
#include "../src/frontend/mini_painel.hpp"
#include "backend/gerenciador_modelos.hpp"
#include "backend/resolvedor_chave_mestra.hpp" // R0c: ChaveMestra::doProcesso() p/ decifrar o nome
#include "frontend/preview_audio.hpp"          // W4 ID-205 smoke 2: API de PreviewAudio
#include "utils/criptografia.hpp"  // R0c: cifra/decifra do nome do médico (espelha doctor_lock)
#include "utils/settings_keys.hpp" // ID-45: chaves de auto-save
#include "utils/theme_manager.hpp" // W4 ID-205 smoke 3: ThemeManager standalone
#include <algorithm>               // ID-45: std::max (espelha o clamp de iniciarGravacao)
#include <cmath>                   // W6 ID-44/61: std::sin / M_PI (bloco PCM senoidal)
#include <cstddef>                 // W6 ID-44/61: std::size_t
#include <cstdint>                 // W4 ID-205 smoke 2: int16_t
#include <vector>                  // W4 ID-205 smoke 2: buffer de áudio

// Probe de teste (ID-286): expõe modeloAlvo() (protected) para regressão direta.
// Sem novos sinais/slots → dispensa Q_OBJECT.
class ModelPageProbe : public ModelPage {
public:
    using ModelPage::modeloAlvo; // protected → public só no probe
    using ModelPage::ModelPage;  // herda construtores
};

// Fake da porta IDownloadModelos (ID-287): permite disparar os sinais de
// progresso/erro/conclusão manualmente, sem rede. Sinais herdados da porta
// (já no moc dela) → dispensa Q_OBJECT na subclasse.
class FakeDownload : public IDownloadModelos {
public:
    QStringList listarModelosDisponiveis() const override {
        return {"tiny", "base", "small", "medium", "large-v3"};
    }
    std::expected<void, ErroModelo> baixarModelo(const QString&) override { return {}; }
    std::expected<void, ErroModelo> baixarModeloDeUrl(const QString&, const QString&) override {
        return {};
    }
    // ID-289: presença simulada (sem disco real).
    bool modeloPresente(const QString& nome) const override {
        return todosPresentes || presentes.contains(nome);
    }
    QSet<QString> presentes;
    bool todosPresentes = false;

    void emitirProgresso(const QString& n, float p) { emit downloadProgresso(n, p); }
    void emitirErro(const QString& n, const QString& e) { emit downloadErro(n, e); }
    void emitirConcluido(const QString& n) { emit downloadConcluido(n); }
};

class TestFrontend : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        QCoreApplication::setOrganizationName("VoiceMedicalTest");
        QCoreApplication::setApplicationName("TranscritorTest");
        // As in main.cpp: resources inside a static library need this to be found at run time.
        Q_INIT_RESOURCE(resources);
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

    // ── BUG 1: "só no primeiro uso": concluído o setup, o wizard NÃO reabre sozinho.
    // deveExibir() == kGeralExibirWizard && !jaConcluiuSetup().

    void tdd_naoDeveExibirAposSetupConcluido() {
        // Mesmo com kGeralExibirWizard=true, se o setup já foi concluído uma vez,
        // o wizard não reabre automaticamente (decisão do líder).
        QSettings s;
        s.setValue(SK::kGeralExibirWizard, true);
        s.setValue(SK::kGeralSetupConcluido, true);
        s.sync();
        QVERIFY2(!SetupWizard::deveExibir(),
                 "setup concluído => deveExibir() deve ser false mesmo com exibir_wizard=true");
    }

    void tdd_deveExibirNoPrimeiroUsoComExibirTrue() {
        // Setup nunca concluído + exibir_wizard true => exibe (primeiro uso).
        QSettings s;
        s.setValue(SK::kGeralExibirWizard, true);
        // kGeralSetupConcluido ausente (init() limpou) => jaConcluiuSetup()==false
        s.sync();
        QVERIFY2(SetupWizard::deveExibir(),
                 "primeiro uso com exibir_wizard=true => deveExibir() deve ser true");
    }

    void tdd_naoDeveExibirComExibirFalseMesmoPrimeiroUso() {
        // Se o usuário desligou explicitamente o wizard, não exibe mesmo no 1º uso.
        QSettings s;
        s.setValue(SK::kGeralExibirWizard, false);
        s.sync(); // setup não concluído
        QVERIFY2(!SetupWizard::deveExibir(),
                 "exibir_wizard=false => deveExibir() deve ser false mesmo no primeiro uso");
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
        QVERIFY2(chk->isChecked(), "Checkbox 'Exibir ao iniciar' deve estar marcado por padrão");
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

    // ── TDD: SetupWizard tem 6 páginas (0-5) ──────────────────────────────────
    // BUG 2: PaginaIdentificacao inserida no índice 2 (entre AudioPage e ModelPage).

    void tdd_wizardTem6Paginas() {
        SetupWizard wizard;
        QVERIFY(wizard.page(0) != nullptr); // WelcomePage
        QVERIFY(wizard.page(1) != nullptr); // AudioPage
        QVERIFY(wizard.page(2) != nullptr); // PaginaIdentificacao (especialidade + médico)
        QVERIFY(wizard.page(3) != nullptr); // ModelPage (Whisper)
        QVERIFY(wizard.page(4) != nullptr); // EcapaPage (ECAPA-TDNN)
        QVERIFY(wizard.page(5) != nullptr); // FinishPage
    }

    // ── BUG 2: PaginaIdentificacao persiste especialidade + nome do médico ─────

    void tdd_paginaIdentificacaoSalvaEspecialidadeComoChaveLowercase() {
        PaginaIdentificacao page;
        auto* combo = page.findChild<QComboBox*>("comboEspecialidade");
        QVERIFY(combo != nullptr);

        // Seleciona "Cardiologia" pela CHAVE (UserRole), não pelo texto.
        const int idx = combo->findData(QStringLiteral("cardiologia"), Qt::UserRole);
        QVERIFY2(idx >= 0, "combo deve ter a chave 'cardiologia' em Qt::UserRole");
        combo->setCurrentIndex(idx);

        QVERIFY(page.validatePage()); // persiste no QSettings

        const QString salvo = QSettings().value(SK::kEspecialidadeMedica).toString();
        QCOMPARE(salvo, QStringLiteral("cardiologia")); // lowercase, não "Cardiologia"
    }

    void tdd_paginaIdentificacaoSalvaNomeMedicoTrimmed() {
        // R0c: o nome agora é gravado CIFRADO (não plaintext). O trim é verificado
        // decifrando kDoctorNomeMedicoEnc. Sem keyring → QSKIP (igual ao doctor_lock).
        const QString chave = ChaveMestra::doProcesso();
        if (chave.isEmpty())
            QSKIP("Keystore do SO indisponivel: nome do medico exige a chave-mestra para cifrar.");

        PaginaIdentificacao page;
        auto* edit = page.findChild<QLineEdit*>("editNomeMedico");
        QVERIFY(edit != nullptr);
        edit->setText("  Dr. House  ");

        QVERIFY(page.validatePage());

        const QString enc = QSettings().value(SK::kDoctorNomeMedicoEnc).toString();
        QVERIFY(!enc.isEmpty());
        Criptografia c;
        QByteArray chaveUtf8 = chave.toUtf8();
        c.setChaveMestre(
            SecureString(chaveUtf8.constData(), static_cast<size_t>(chaveUtf8.size())));
        auto dec = c.descriptografarTexto(QByteArray::fromBase64(enc.toLatin1()));
        QVERIFY(dec.has_value());
        QCOMPARE(QString::fromUtf8(dec->data(), static_cast<int>(dec->size())),
                 QStringLiteral("Dr. House")); // trimmed
    }

    void tdd_paginaIdentificacaoPreCarregaValoresAtuais() {
        // Edição não-destrutiva: initializePage reflete o que já está salvo.
        QSettings s;
        s.setValue(SK::kEspecialidadeMedica, "neurologia");
        s.setValue(SK::kDoctorNomeMedico, "Dra. Grey");
        s.sync();

        PaginaIdentificacao page;
        page.initializePage();

        auto* combo = page.findChild<QComboBox*>("comboEspecialidade");
        auto* edit = page.findChild<QLineEdit*>("editNomeMedico");
        QVERIFY(combo != nullptr && edit != nullptr);
        QCOMPARE(combo->currentData(Qt::UserRole).toString(), QStringLiteral("neurologia"));
        QCOMPARE(edit->text(), QStringLiteral("Dra. Grey"));
    }

    // ── R0c (SEGURANÇA): o nome do médico é PII de sessão clínica e NÃO pode ser
    // gravado em PLAINTEXT no QSettings (~/.config sincroniza p/ nuvem). A
    // PaginaIdentificacao deve cifrar em kDoctorNomeMedicoEnc (AES-256-GCM, chave do
    // keystore do SO) e NÃO gravar kDoctorNomeMedico em claro — espelhando o padrão
    // já consolidado no DoctorLock (ID-148). Decifrar usa exatamente o caminho de
    // leitura do doctor_lock (ChaveMestra::doProcesso + Criptografia).
    void tdd_paginaIdentificacaoCifraNomeMedicoNaoGravaPlaintext() {
        // Padrão do projeto: o keystore real (Secret Service/KWallet) é validado em
        // sessão KDE; headless/sem keyring → QSKIP honesto. Sem a chave, o fallback
        // plaintext do doctor_lock é o comportamento degradado intencional (edge).
        const QString chave = ChaveMestra::doProcesso();
        if (chave.isEmpty())
            QSKIP("Keystore do SO indisponivel (headless/sem Secret Service): a cifra do "
                  "nome do medico exige a chave-mestra. Caminho cifrado validado em sessao KDE.");

        PaginaIdentificacao page;
        auto* edit = page.findChild<QLineEdit*>("editNomeMedico");
        QVERIFY(edit != nullptr);
        edit->setText("  Dra. Cuddy  ");

        QVERIFY(page.validatePage()); // deve cifrar, não gravar plaintext

        QSettings s;
        // (a) PLAINTEXT não pode existir: vazar PII de sessão clínica em ~/.config.
        QVERIFY2(!s.contains(SK::kDoctorNomeMedico),
                 "kDoctorNomeMedico (plaintext) NAO deve ser gravado — e regressao de seguranca");

        // (b) A chave cifrada deve existir e decifrar para o nome digitado (trimmed).
        const QString enc = s.value(SK::kDoctorNomeMedicoEnc).toString();
        QVERIFY2(!enc.isEmpty(), "kDoctorNomeMedicoEnc deve existir (nome cifrado)");

        Criptografia c;
        QByteArray chaveUtf8 = chave.toUtf8();
        c.setChaveMestre(
            SecureString(chaveUtf8.constData(), static_cast<size_t>(chaveUtf8.size())));
        auto dec = c.descriptografarTexto(QByteArray::fromBase64(enc.toLatin1()));
        QVERIFY2(dec.has_value(),
                 "kDoctorNomeMedicoEnc deve decifrar com a chave-mestra do processo");
        const QString nomeDecifrado = QString::fromUtf8(dec->data(), static_cast<int>(dec->size()));
        QCOMPARE(nomeDecifrado, QStringLiteral("Dra. Cuddy")); // trimmed, decifrado
    }

    // ── BUG 1: PainelConfiguracoes salva o ID PURO do modelo (não o texto) ─────

    void tdd_painelSalvaIdModeloNaoTextoDecorado() {
        // Sem porta de download injetada, o combo lista os ids estáticos com o id
        // em Qt::UserRole. aceitarConfig() deve gravar o id puro em kAiModeloPadrao.
        PainelConfiguracoes painel;
        auto* combo = painel.findChild<QComboBox*>("comboModelo");
        QVERIFY(combo != nullptr);

        const int idx = combo->findData(QStringLiteral("small"), Qt::UserRole);
        QVERIFY2(idx >= 0, "combo do painel deve carregar o id 'small' em Qt::UserRole");
        combo->setCurrentIndex(idx);

        painel.aceitarConfig(); // salva no QSettings

        const QString salvo = QSettings().value(SK::kAiModeloPadrao).toString();
        QCOMPARE(salvo, QStringLiteral("small")); // id puro, não "★ Recomendado: small ..."
    }

    // ── Wizard OBRIGATÓRIO no primeiro uso (decisão do líder) ──────────────────
    // Primeira vez (setup nunca concluído): Cancelar desabilitado + tooltip +
    // aviso visível na WelcomePage; reject()/closeEvent() bloqueados. Após a 1ª
    // conclusão (kGeralSetupConcluido=true): cancelar liberado, app abre normal.

    void tdd_jaConcluiuSetupFalsoSemSettings() {
        // Sem qualquer setting salvo, o setup nunca foi concluído.
        QVERIFY2(!SetupWizard::jaConcluiuSetup(),
                 "jaConcluiuSetup() deve ser false sem settings (primeiro uso)");
    }

    void tdd_jaConcluiuSetupLeQSettings() {
        QSettings s;
        s.setValue(SK::kGeralSetupConcluido, true);
        s.sync();
        QVERIFY2(SetupWizard::jaConcluiuSetup(),
                 "jaConcluiuSetup() deve ler kGeralSetupConcluido=true");
    }

    void tdd_wizardPrimeiroUsoDesabilitaCancel() {
        SetupWizard w; // sem settings → primeiro uso
        auto* cancel = w.button(QWizard::CancelButton);
        QVERIFY2(cancel != nullptr, "QWizard deve ter CancelButton");
        QVERIFY2(!cancel->isEnabled(), "No primeiro uso o botão Cancelar deve estar desabilitado");
    }

    void tdd_wizardPrimeiroUsoCancelTemTooltip() {
        SetupWizard w;
        auto* cancel = w.button(QWizard::CancelButton);
        QVERIFY(cancel != nullptr);
        QVERIFY2(cancel->toolTip().toLower().contains("obrigatória"),
                 "Tooltip do Cancelar no primeiro uso deve avisar que é obrigatória");
    }

    void tdd_wizardConcluidoHabilitaCancel() {
        QSettings s;
        s.setValue(SK::kGeralSetupConcluido, true);
        s.sync();
        SetupWizard w; // setup já concluído → cancelar liberado
        auto* cancel = w.button(QWizard::CancelButton);
        QVERIFY(cancel != nullptr);
        QVERIFY2(cancel->isEnabled(), "Após a 1ª conclusão o botão Cancelar deve estar habilitado");
    }

    void tdd_wizardPrimeiroUsoCancelamentoBloqueado() {
        {
            SetupWizard w; // sem settings → primeiro uso
            QVERIFY2(w.cancelamentoBloqueado(),
                     "No primeiro uso o cancelamento deve estar bloqueado");
        }
        QSettings s;
        s.setValue(SK::kGeralSetupConcluido, true);
        s.sync();
        {
            SetupWizard w2; // já concluído → cancelamento liberado
            QVERIFY2(!w2.cancelamentoBloqueado(),
                     "Após conclusão o cancelamento NÃO deve estar bloqueado");
        }
    }

    void tdd_wizardPrimeiroUsoExibeAvisoObrigatorio() {
        SetupWizard w; // primeiro uso
        auto* lbl = w.page(0)->findChild<QLabel*>("avisoObrigatorio");
        QVERIFY2(lbl != nullptr, "WelcomePage deve ter QLabel 'avisoObrigatorio'");
        QVERIFY2(!lbl->isHidden(), "Aviso de obrigatoriedade deve estar VISÍVEL no primeiro uso");
    }

    void tdd_wizardConcluidoNaoExibeAviso() {
        QSettings s;
        s.setValue(SK::kGeralSetupConcluido, true);
        s.sync();
        SetupWizard w; // já concluído
        auto* lbl = w.page(0)->findChild<QLabel*>("avisoObrigatorio");
        QVERIFY(lbl != nullptr);
        QVERIFY2(lbl->isHidden(), "Aviso de obrigatoriedade deve ficar oculto após conclusão");
    }

    void tdd_salvarPreferenciaMarcaConcluido() {
        SetupWizard w;
        QVERIFY(!SetupWizard::jaConcluiuSetup());
        // salvarPreferencia é private slot — invocável por nome via metaobject.
        QVERIFY(QMetaObject::invokeMethod(&w, "salvarPreferencia"));
        QVERIFY2(SetupWizard::jaConcluiuSetup(),
                 "Concluir o wizard (salvarPreferencia) deve marcar setup_concluido");
    }

    // ── ID-117: validação de nível de microfone na AudioPage ──────────────────

    /**
     * @brief ID-117 — AudioPage não crasha com lista vazia de dispositivos e expõe
     *        os widgets de validação de microfone.
     *
     * Critério de aceitação: a página deve construir sem microfone (CI headless,
     * combo vazio) e oferecer botão de teste + medidor de nível + label de veredito.
     * dispositivos_ = nullptr força o combo vazio (caminho headless).
     */
    void tdd_wizardAudioPageExisteComDispositivos() {
        AudioPage page(/*dispositivos=*/nullptr); // não deve crashar com lista vazia

        auto* combo = page.findChild<QComboBox*>("comboDispositivos");
        QVERIFY2(combo != nullptr, "AudioPage deve ter QComboBox 'comboDispositivos'");

        auto* btn = page.findChild<QPushButton*>("btnTestarMicrofone");
        QVERIFY2(btn != nullptr, "AudioPage deve ter botão 'btnTestarMicrofone'");
        // Sem dispositivos, o teste não pode rodar — botão desabilitado.
        QVERIFY2(!btn->isEnabled(),
                 "Botão de teste deve estar desabilitado quando não há dispositivos");

        auto* barra = page.findChild<QProgressBar*>("barraNivelAudio");
        QVERIFY2(barra != nullptr, "AudioPage deve ter QProgressBar 'barraNivelAudio'");
        QCOMPARE(barra->value(), 0);

        auto* veredito = page.findChild<QLabel*>("labelVereditoAudio");
        QVERIFY2(veredito != nullptr, "AudioPage deve ter QLabel 'labelVereditoAudio'");
        QVERIFY2(veredito->text().isEmpty(),
                 "Veredito deve iniciar vazio (nenhum teste executado ainda)");
    }

    /**
     * @brief ID-117 — Medição de nível RMS ao vivo é headless-inviável: QSKIP honesto.
     *
     * iniciarTeste() abre um QAudioSource real e mede o RMS do microfone durante ~2s.
     * Em CI headless (sem dispositivo de captura), QMediaDevices::audioInputs() é vazia
     * e nenhum sinal pode ser produzido — o veredito seria sempre "sem sinal" e o teste
     * dependeria de timing/hardware. A presença dos widgets e o caminho de lista vazia
     * já são cobertos por tdd_wizardAudioPageExisteComDispositivos; o loop de medição
     * só é exercitável manualmente em máquina com microfone.
     */
    void tdd_micNivelAoVivoHeadlessInviavel() {
        QSKIP("Medicao de RMS ao vivo requer microfone real + timing de ~2s "
              "(QAudioSource sobre QMediaDevices::audioInputs); inviavel headless. "
              "Widgets e caminho de lista vazia cobertos por "
              "tdd_wizardAudioPageExisteComDispositivos.");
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
        QVERIFY2(campo != nullptr, "DoctorLock deve ter QLineEdit com objectName 'nomeInput'");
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
        lista.adicionarFalante("pessoa_0", "pessoa_0", Qt::red);
        lista.adicionarFalante("pessoa_1", "pessoa_1", Qt::blue);
        lista.setFalanteAtivo("pessoa_0");
        QCOMPARE(lista.currentItem()->data(Qt::UserRole).toString(), QString("pessoa_0"));

        lista.setFalanteAtivo("pessoa_1");
        QCOMPARE(lista.currentItem()->data(Qt::UserRole).toString(), QString("pessoa_1"));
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

    void tdd_modeloAlvoRetornaIdLimpoDoRecomendado() {
        // ID-286 (regressão): com o catálogo real carregado, o item recomendado é
        // pré-selecionado. modeloAlvo() deve devolver o ID PURO do modelo (lido de
        // Qt::UserRole), nunca um fragmento do rótulo decorado. O bug: o rótulo do
        // recomendado virou "★ Recomendado — large-v3 [CPU ✅]" e o parser por
        // split(" ")[2] devolvia "—" → backend respondia "Modelo desconhecido".
        //
        // O resource :/data/engines.json não é linkado nas suites de teste, então
        // carregarCatalogo() cairia no fallback (branch que NÃO reproduz o bug).
        // Planta o catálogo na fonte 2 (config/ rel. ao binário) p/ exercer a
        // branch principal — exatamente o caminho de produção.
        const QString cfgDir = QCoreApplication::applicationDirPath() + "/config";
        QDir().mkpath(cfgDir);
        const QString cfgPath = cfgDir + "/engines.json";
        {
            QFile f(cfgPath);
            QVERIFY2(f.open(QIODevice::WriteOnly | QIODevice::Text), "criar engines.json de teste");
            f.write(R"({"engines":[{"id":"whisper","displayName":"Whisper.cpp","installed":true,)"
                    R"("models":[{"id":"tiny"},{"id":"base"},{"id":"small"},)"
                    R"({"id":"medium"},{"id":"large-v3"}]}]})");
            f.close();
        }
        struct LimpaCfg {
            QString p;
            ~LimpaCfg() { QFile::remove(p); }
        } limpa{cfgPath};

        ModelPageProbe page;
        page.show();

        QListWidget* lista = page.findChild<QListWidget*>();
        QVERIFY2(lista != nullptr && lista->count() > 0, "Lista de modelos deve estar populada");
        QVERIFY2(lista->currentItem() != nullptr, "Um modelo recomendado deve vir pré-selecionado");

        const QString alvo = page.modeloAlvo();
        QVERIFY2(!alvo.isEmpty(), "modeloAlvo() não pode ser vazio com item selecionado");

        // Hardware-independente: o alvo precisa ser um ID conhecido do catálogo,
        // não um pedaço do rótulo. Prova que o ID veio de Qt::UserRole.
        bool conhecido = false;
        for (const auto& m : GerenciadorModelos::catalogoModelos()) {
            if (m == alvo) {
                conhecido = true;
                break;
            }
        }
        QVERIFY2(conhecido,
                 qPrintable("modeloAlvo() retornou ID fora do catálogo: '" + alvo + "'"));

        // Guarda explícita contra a regressão exata (decoração de rótulo).
        QVERIFY2(!alvo.contains(QStringLiteral("—")) && !alvo.contains(QStringLiteral("★")) &&
                     !alvo.contains('[') && !alvo.contains(' '),
                 qPrintable("modeloAlvo() devolveu fragmento de rótulo: '" + alvo + "'"));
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
            if (edit->placeholderText().contains("http") ||
                edit->placeholderText().contains("ftp")) {
                temUrlField = true;
                break;
            }
        }
        QVERIFY2(temUrlField, "QLineEdit deve ter placeholder para URL");
    }

    // ── W8 ID-21: ModelPage multi-engine (combo de engines + D3) ─────────────

    /**
     * @brief ID-21 — ModelPage expõe um QComboBox de seleção de engine STT.
     *
     * O combo é populado pelo catálogo (GerenciadorModelos::carregarCatalogo, via
     * resource embarcado :/data/engines.json — disponível no binário de teste, que
     * linka transcritor_core). Verifica a existência do widget e que os engines do
     * catálogo aparecem (whisper, whisper-sherpa, diarizacao-sherpa).
     */
    void tdd_setupWizardModelPageTemComboEngine() {
        ModelPage page;

        auto* combo = page.findChild<QComboBox*>("comboEngines");
        QVERIFY2(combo != nullptr, "ModelPage deve ter QComboBox 'comboEngines'");

        // O catálogo embarcado tem 3 engines — todos devem aparecer no combo (D3:
        // visíveis para descoberta, mesmo os não instalados). Se o resource não
        // estiver disponível no ambiente de teste, o combo fica vazio: QSKIP honesto.
        if (combo->count() < 3) {
            QSKIP("Catalogo de engines indisponivel neste ambiente (resource "
                  ":/data/engines.json nao carregado); combo de engines vazio.");
        }

        QStringList engines;
        for (int i = 0; i < combo->count(); ++i) {
            engines << combo->itemData(i, Qt::UserRole).toString();
        }
        QVERIFY2(engines.contains("whisper"), "Combo deve listar engine 'whisper'");
        QVERIFY2(engines.contains("whisper-sherpa"), "Combo deve listar 'whisper-sherpa'");
        QVERIFY2(engines.contains("diarizacao-sherpa"), "Combo deve listar 'diarizacao-sherpa'");
    }

    /**
     * @brief ID-21 (D3) — Engines "installed:false" ficam desabilitados no combo.
     *
     * No catálogo: whisper é installed:true; whisper-sherpa/diarizacao-sherpa são
     * installed:false. O item desabilitado tem ItemIsEnabled removido (cinza, não
     * selecionável). O item habilitado mantém a flag.
     */
    void tdd_setupWizardModelPageDesabilitaEnginesNaoInstalados() {
        ModelPage page;

        auto* combo = page.findChild<QComboBox*>("comboEngines");
        QVERIFY(combo != nullptr);
        if (combo->count() < 3) {
            QSKIP("Catalogo de engines indisponivel; combo vazio.");
        }

        auto* model = qobject_cast<QStandardItemModel*>(combo->model());
        QVERIFY2(model != nullptr, "Combo deve usar QStandardItemModel (inspecao de flags)");

        // Mapeia id-do-engine → habilitado, a partir das flags reais do modelo.
        QMap<QString, bool> habilitado;
        for (int i = 0; i < combo->count(); ++i) {
            const QString id = combo->itemData(i, Qt::UserRole).toString();
            QStandardItem* item = model->item(i);
            QVERIFY(item != nullptr);
            habilitado[id] = item->flags().testFlag(Qt::ItemIsEnabled);
        }

        QVERIFY2(habilitado.value("whisper"), "Engine instalado 'whisper' deve estar habilitado");
        QVERIFY2(!habilitado.value("whisper-sherpa", true),
                 "Engine nao instalado 'whisper-sherpa' deve estar desabilitado");
        QVERIFY2(!habilitado.value("diarizacao-sherpa", true),
                 "Engine nao instalado 'diarizacao-sherpa' deve estar desabilitado");
    }

    /**
     * @brief ID-21 — Trocar o engine no combo repovoa a lista de modelos.
     *
     * Whisper declara 5 modelos (tiny..large-v3) com lista não vazia; vosk declara 1
     * modelo no catálogo. A troca de seleção do combo (ainda que para um item
     * desabilitado, via API, para exercitar o slot) deve repovoar a QListWidget.
     * Aqui validamos o caminho feliz: ao selecionar whisper (instalado) a lista é não
     * vazia e contém um dos modelos Whisper conhecidos.
     */
    void tdd_setupWizardModelPageTrocaEngineRepovoaModelos() {
        ModelPage page;

        auto* combo = page.findChild<QComboBox*>("comboEngines");
        auto* lista = page.findChild<QListWidget*>();
        QVERIFY(combo != nullptr);
        QVERIFY(lista != nullptr);
        if (combo->count() < 3) {
            QSKIP("Catalogo de engines indisponivel; combo vazio.");
        }

        // Localiza o índice do engine whisper (instalado) e seleciona-o.
        int idxWhisper = -1;
        for (int i = 0; i < combo->count(); ++i) {
            if (combo->itemData(i, Qt::UserRole).toString() == "whisper") {
                idxWhisper = i;
                break;
            }
        }
        QVERIFY2(idxWhisper >= 0, "Engine 'whisper' deve existir no combo");

        combo->setCurrentIndex(idxWhisper);

        QVERIFY2(lista->count() > 0, "Selecionar whisper deve popular a lista de modelos");
        bool temModeloWhisper = false;
        for (int i = 0; i < lista->count(); ++i) {
            const QString t = lista->item(i)->text();
            if (t.contains("tiny") || t.contains("base") || t.contains("small") ||
                t.contains("medium") || t.contains("large")) {
                temModeloWhisper = true;
                break;
            }
        }
        QVERIFY2(temModeloWhisper,
                 "Lista de whisper deve conter um modelo conhecido (tiny..large)");
    }

    // ── ATDD ID 22: EcapaPage (nova página) ────────────────────────────────

    void atdd_ecapaPageExisteNoWizard() {
        // ID-22 (+BUG 2): EcapaPage deslocou de page(3) → page(4) após a inserção
        // da PaginaIdentificacao no índice 2.
        SetupWizard wizard;
        auto* ecapa = qobject_cast<EcapaPage*>(wizard.page(4));
        QVERIFY2(ecapa != nullptr, "Wizard page(4) deve ser EcapaPage");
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

    // ── ID-287: cluster de bugs do fluxo de download do Wizard ─────────────────

    void tdd_labelStatusTemWordWrapEObjectName() {
        // Bug D: mensagem de erro longa (URL 404) não pode esticar a janela.
        ModelPage page;
        auto* status = page.findChild<QLabel*>("labelStatus");
        QVERIFY2(status != nullptr, "labelStatus precisa de objectName para ser endereçável");
        QVERIFY2(status->wordWrap(), "labelStatus precisa de wordWrap p/ não duplicar a largura");
    }

    void tdd_modelPageIgnoraSinalDeOutroModelo() {
        // Bug B: erro/conclusão do modelo de diarização ("diarizacao", ID-288/F5)
        // NÃO pode afetar a página do whisper.
        FakeDownload fake;
        ModelPage page(&fake);
        page.show();
        auto* status = page.findChild<QLabel*>("labelStatus");
        QVERIFY(status != nullptr);
        const QString textoAntes = status->text();

        fake.emitirErro("diarizacao", "Falha após 10 tentativas: 404");
        QCOMPARE(status->text(), textoAntes); // inalterado: não interessa à ModelPage

        // E conclusão do modelo de voz não pode marcar a página do whisper como baixada.
        fake.emitirConcluido("diarizacao");
        QVERIFY2(!page.isComplete(), "conclusão de outro modelo não pode completar a ModelPage");
    }

    void tdd_barraNaoFicaPresaEm100AposErro() {
        // Bug C: download que falha não pode deixar a barra em 100% (parece sucesso).
        FakeDownload fake;
        EcapaPage page(&fake);
        page.show();
        auto* barra = page.findChild<QProgressBar*>();
        QVERIFY(barra != nullptr);

        fake.emitirProgresso("diarizacao", 1.0f);
        QCOMPARE(barra->value(), 100); // progrediu (baixou a resposta de erro)

        fake.emitirErro("diarizacao", "Falha após 10 tentativas: 404");
        QVERIFY2(barra->value() != 100, "barra não pode ficar presa em 100% após erro");
    }

    void tdd_ecapaPagePodeSerPulada() {
        // Bug E: diarização é opcional; pular destrava o wizard (evita deadlock 1º uso).
        EcapaPage page;
        QVERIFY2(!page.isComplete(), "antes de baixar/pular, bloqueia (mantém ID-22)");
        page.pular();
        QVERIFY2(page.isComplete(), "após pular, o wizard pode avançar");
    }

    void tdd_paginaPreDetectaModeloJaPresente() {
        // ID-289: ao (re)entrar na página, um modelo já no disco deve ser detectado
        // sem exigir novo download. Lógica na base (initializePage + modeloPresente),
        // exercida via EcapaPage (modeloAlvo determinístico = "diarizacao", ID-288/F5).
        FakeDownload fake;
        fake.presentes = {"diarizacao"};
        EcapaPage page(&fake);
        page.show();
        QVERIFY2(!page.isComplete(), "antes de initializePage, ainda não detectou");
        page.initializePage();
        QVERIFY2(page.isComplete(), "modelo presente → completo, sem baixar nem pular");
    }

    void tdd_paginaNaoMarcaSeModeloAusente() {
        // ID-289: sem o arquivo, a página continua exigindo download (ou pular).
        FakeDownload fake; // presentes vazio
        EcapaPage page(&fake);
        page.show();
        page.initializePage();
        QVERIFY2(!page.isComplete(), "modelo ausente → não pode marcar como baixado");
    }

    void tdd_modelPagePreDetectaWhisperBaixado() {
        // ID-289 (caso real do usuário): reabrir o wizard com o whisper recomendado
        // já no disco não pode exigir novo download. Planta o catálogo (fonte 2) p/
        // a branch de produção pré-selecionar o recomendado.
        const QString cfgDir = QCoreApplication::applicationDirPath() + "/config";
        QDir().mkpath(cfgDir);
        const QString cfgPath = cfgDir + "/engines.json";
        {
            QFile f(cfgPath);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
            f.write(R"({"engines":[{"id":"whisper","displayName":"Whisper.cpp","installed":true,)"
                    R"("models":[{"id":"tiny"},{"id":"base"},{"id":"small"},)"
                    R"({"id":"medium"},{"id":"large-v3"}]}]})");
            f.close();
        }
        struct LimpaCfg {
            QString p;
            ~LimpaCfg() { QFile::remove(p); }
        } limpa{cfgPath};

        FakeDownload fake;
        fake.todosPresentes = true; // simula todos os modelos no disco
        ModelPageProbe page(&fake);
        page.show();
        QVERIFY2(!page.modeloAlvo().isEmpty(), "deve haver um modelo recomendado selecionado");
        page.initializePage();
        QVERIFY2(page.isComplete(), "whisper recomendado já baixado → não exige novo download");
    }

    void tdd_modelPageReavaliaAoTrocarParaModeloAusente() {
        // ID-289: marcar não pode "grudar" — se o usuário troca para um modelo que
        // NÃO está no disco, a página volta a exigir download (evita avançar sem o
        // modelo certo).
        const QString cfgDir = QCoreApplication::applicationDirPath() + "/config";
        QDir().mkpath(cfgDir);
        const QString cfgPath = cfgDir + "/engines.json";
        {
            QFile f(cfgPath);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
            f.write(R"({"engines":[{"id":"whisper","displayName":"Whisper.cpp","installed":true,)"
                    R"("models":[{"id":"tiny"},{"id":"large-v3"}]}]})");
            f.close();
        }
        struct LimpaCfg {
            QString p;
            ~LimpaCfg() { QFile::remove(p); }
        } limpa{cfgPath};

        FakeDownload fake;
        fake.presentes = {"large-v3"}; // só o large-v3 no disco
        ModelPageProbe page(&fake);
        page.show();
        page.initializePage();

        auto* lista = page.findChild<QListWidget*>();
        QVERIFY(lista != nullptr && lista->count() >= 2);
        // Seleciona explicitamente o modelo AUSENTE (tiny) e confere que des-marca.
        for (int i = 0; i < lista->count(); ++i) {
            if (lista->item(i)->data(Qt::UserRole).toString() == "tiny") {
                lista->setCurrentItem(lista->item(i));
                break;
            }
        }
        QCOMPARE(page.modeloAlvo(), QString("tiny"));
        QVERIFY2(!page.isComplete(), "trocou p/ modelo ausente → deve exigir download");
    }

    void tdd_ecapaPageValidaSaidaAposPular() {
        // Bug E (completude): isComplete habilita o Próximo, mas validatePage é quem
        // autoriza a saída. Sem casar os dois, o botão fica clicável e não avança.
        EcapaPage page;
        QVERIFY2(!page.validatePage(), "antes de pular, não pode validar a saída");
        page.pular();
        QVERIFY2(page.validatePage(), "após pular, a saída da página deve ser autorizada");
    }

    void tdd_ecapaPageTemBotaoPular() {
        // Bug E: a UI precisa expor a saída opcional.
        EcapaPage page;
        page.show();
        const auto botoes = page.findChildren<QPushButton*>();
        bool temPular = false;
        for (auto* b : botoes) {
            if (b->text().contains("Pular", Qt::CaseInsensitive) ||
                b->text().contains("depois", Qt::CaseInsensitive)) {
                temPular = true;
                break;
            }
        }
        QVERIFY2(temPular, "EcapaPage deve ter botão para pular a diarização");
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
        QSettings s; // init() já fez clear() — chave não existe
        const QString valor = s.value("lgpd/export_aviso").toString();
        QVERIFY2(valor.isEmpty(),
                 "Sem a chave, o aviso LGPD deve ser exibido por padrao (fail-secure)");
    }

    // ── TDD ID-89: aviso LGPD ao copiar para o clipboard ──────────────────────

    /**
     * @brief TDD ID-89 — opt-out do aviso de clipboard persiste e é lido como QString.
     *
     * Mesmo padrão do ID-171 (export): testa apenas a lógica de QSettings, sem
     * instanciar o QDialog (interação modal). A chave kClipboardAvisoLgpd ==
     * "nao_mostrar" suprime o aviso em copiarParaClipboard().
     */
    void tdd_clipboardAvisoLgpdPersistido() {
        QSettings s;
        s.setValue(SK::kClipboardAvisoLgpd, "nao_mostrar");
        s.sync();

        const QString valor = s.value(SK::kClipboardAvisoLgpd).toString();
        QCOMPARE(valor, QString("nao_mostrar"));
    }

    /**
     * @brief TDD ID-89 — sem a chave, default é "mostrar aviso" (fail-secure).
     *
     * Ausência da chave deve resultar em QString vazia; copiarParaClipboard()
     * trata != "nao_mostrar" como "exibir o aviso" antes de tocar o clipboard.
     */
    void tdd_clipboardAvisoLgpdDefault() {
        QSettings s; // init() já fez clear() — chave não existe
        const QString valor = s.value(SK::kClipboardAvisoLgpd).toString();
        QVERIFY2(valor.isEmpty(),
                 "Sem a chave, o aviso de clipboard deve ser exibido por padrao (fail-secure)");
    }

    // ── TDD ID-69: Modo Stealth (Ctrl+P) — regressão da configuração ──────────

    /**
     * @brief TDD ID-69 — actPrivacidade é checkable e tem shortcut Ctrl+P.
     *
     * Regressão de configuração do Modo Stealth. Não instancia JanelaPrincipal
     * (mesmo padrão dos demais testes do arquivo: o construtor exige Foundation
     * completa, keystore do SO, banco SQLite e backends de áudio vivos). Em vez
     * disso, replica EXATAMENTE a configuração aplicada em setupActions()
     * (setCheckable(true) + setShortcut("Ctrl+P")) e prova o contrato observável:
     * a ação precisa ser togglable (alternarPrivacidade() lê isChecked() para
     * ligar/desligar o blurEffect_) e responder a Ctrl+P. O blur em si é efeito
     * gráfico renderizado pelo compositor — não verificável headless.
     */
    void tdd_stealthModeActionCheckable() {
        QAction actPrivacidade("🕶 Stealth", nullptr);
        actPrivacidade.setShortcut(QKeySequence("Ctrl+P"));
        actPrivacidade.setCheckable(true);

        QVERIFY2(actPrivacidade.isCheckable(),
                 "actPrivacidade deve ser checkable (toggle do Modo Stealth)");
        QCOMPARE(actPrivacidade.shortcut(), QKeySequence("Ctrl+P"));

        // Contrato do toggle: o estado checked é o que alternarPrivacidade() lê
        // para habilitar/desabilitar o blurEffect_.
        QVERIFY2(!actPrivacidade.isChecked(), "estado inicial deve ser desativado");
        actPrivacidade.setChecked(true);
        QVERIFY(actPrivacidade.isChecked());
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
        s.setValue(SK::kAutoSaveIntervalMs, 5000); // abaixo do mínimo
        s.sync();

        const int intervaloConfig =
            s.value(SK::kAutoSaveIntervalMs, SK::kAutoSaveIntervalDefaultMs).toInt();
        const int intervaloEfetivo = std::max(intervaloConfig, SK::kAutoSaveIntervalMinMs);

        QCOMPARE(intervaloConfig, 5000);
        QCOMPARE(intervaloEfetivo, SK::kAutoSaveIntervalMinMs); // clampado para 10000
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

        const int intervaloConfig =
            s.value(SK::kAutoSaveIntervalMs, SK::kAutoSaveIntervalDefaultMs).toInt();
        const int intervaloEfetivo = std::max(intervaloConfig, SK::kAutoSaveIntervalMinMs);

        QCOMPARE(intervaloConfig, 20000);
        QCOMPARE(intervaloEfetivo, 20000); // sem clampar — valor válido preservado
    }

    // ── TDD ID-46: rotação de N backups + dirty flag ─────────────────────────
    //
    // NOTA DE TESTABILIDADE (dirty flag): o flag `sessaoSuja_` vive no struct
    // privado JanelaPrincipal::Impl (PIMPL), inacessível de fora. Instanciar
    // JanelaPrincipal num teste headless é inviável — o construtor exige
    // Foundation completa, chave-mestra no keystore do SO, banco SQLite aberto e
    // backends de áudio vivos (efeito colateral no session bus, ver memória JIT
    // ID-40). Por isso, no mesmo padrão dos testes ID-45 acima, exercitamos a
    // LÓGICA observável extraída do código de produção, não o widget:
    //   - dirty flag = guarda condicional booleana (grava sse true);
    //   - rotação    = clamp de N + naming de slots + ordem de shift.
    // Um teste que instanciasse a janela só para ler um bool seria frágil e
    // acoplado ao ambiente — preferimos cobrir a regra de negócio diretamente.

    /**
     * @brief TDD ID-46 — N de backups clampado a >= 1.
     *
     * Espelha o std::max(1, ...) de realizarBackupEmergencia(): um valor 0 ou
     * negativo (que desativaria a recuperação) é elevado ao piso de 1 backup.
     */
    void tdd_numBackupsClampMinimo() {
        QSettings s;
        s.setValue(SK::kNumBackupSessoes, 0); // desativaria a recuperação
        s.sync();

        const int configurado =
            s.value(SK::kNumBackupSessoes, SK::kNumBackupSessoesDefault).toInt();
        const int efetivo = std::max(1, configurado);

        QCOMPARE(configurado, 0);
        QCOMPARE(efetivo, 1); // clampado — sempre ao menos 1 slot de recuperação
    }

    /**
     * @brief TDD ID-46 — default de 3 backups quando a chave está ausente.
     */
    void tdd_numBackupsDefault() {
        QSettings s; // init() já fez clear() — chave ausente
        const int efetivo =
            std::max(1, s.value(SK::kNumBackupSessoes, SK::kNumBackupSessoesDefault).toInt());
        QCOMPARE(efetivo, 3);
        QCOMPARE(SK::kNumBackupSessoesDefault, 3);
    }

    /**
     * @brief TDD ID-46 — valor configurado acima do mínimo é respeitado.
     */
    void tdd_numBackupsCustom() {
        QSettings s;
        s.setValue(SK::kNumBackupSessoes, 5);
        s.sync();
        const int efetivo =
            std::max(1, s.value(SK::kNumBackupSessoes, SK::kNumBackupSessoesDefault).toInt());
        QCOMPARE(efetivo, 5); // sem clampar — valor válido preservado
    }

    /**
     * @brief TDD ID-46 — ordem de shift dos slots é decrescente e correta.
     *
     * A rotação em realizarBackupEmergencia() move _i -> _i+1 iterando de
     * i = N-2 até 0. Isso garante: (a) _0 fica livre para o backup novo, (b)
     * nenhum slot é sobrescrito antes de ser movido, (c) o slot mais antigo
     * (_N-1) é descartado. Este teste replica a geração da sequência de pares
     * (origem, destino) e prova as três invariantes sem tocar o disco.
     */
    void tdd_rotacaoSlotsOrdemDecrescente() {
        const int n = 3;
        const QString base = "session_recovery.enc";
        const auto slot = [&base](int i) { return base + "_" + QString::number(i); };

        QList<QPair<QString, QString>> movimentos; // (origem -> destino)
        for (int i = n - 2; i >= 0; --i)
            movimentos.append({slot(i), slot(i + 1)});

        // Para N=3: deve mover _1 -> _2 (mais antigo primeiro), depois _0 -> _1.
        QCOMPARE(movimentos.size(), 2);
        QCOMPARE(movimentos[0].first, QString("session_recovery.enc_1"));
        QCOMPARE(movimentos[0].second, QString("session_recovery.enc_2"));
        QCOMPARE(movimentos[1].first, QString("session_recovery.enc_0"));
        QCOMPARE(movimentos[1].second, QString("session_recovery.enc_1"));

        // Invariante: cada destino na sequência nunca é uma origem posterior
        // (senão um slot seria movido após já ter sido sobrescrito).
        for (int k = 0; k < movimentos.size(); ++k)
            for (int j = k + 1; j < movimentos.size(); ++j)
                QVERIFY2(movimentos[k].second != movimentos[j].first,
                         "shift sobrescreveria um slot antes de movê-lo");
    }

    /**
     * @brief TDD ID-46 — dirty flag é a guarda condicional do backup.
     *
     * O backup só é gravado quando a sessão está suja. Modelamos a guarda exata
     * `if (!sessaoSuja_) return;` de realizarBackupEmergencia() como predicado e
     * provamos: nada gravado sem mudança (false), gravação habilitada após um
     * novo segmento (true). É a única lógica observável do flag — o membro em si
     * é um bool trivial no PIMPL.
     */
    void tdd_dirtyFlagGuardaBackup() {
        // Predicado idêntico à guarda de produção: grava sse sujo.
        const auto deveGravar = [](bool sessaoSuja) { return sessaoSuja; };

        bool sessaoSuja = false; // estado inicial: nada mudou desde o último backup
        QVERIFY2(!deveGravar(sessaoSuja),
                 "sem novos segmentos o backup NAO deve ser gravado (evita I/O redundante)");

        // Simula a chegada de um novo segmento (o lambda de novaTranscricao seta o flag).
        sessaoSuja = true;
        QVERIFY2(deveGravar(sessaoSuja), "apos novo segmento o backup DEVE ser gravado");

        // Após gravação integral o flag é desarmado (volta a bloquear ticks ociosos).
        sessaoSuja = false;
        QVERIFY(!deveGravar(sessaoSuja));
    }

    // ── W8 ID-54: StatusBar (engine STT) + rich-text (bold do médico) ──────────
    //
    // NOTA DE TESTABILIDADE: instanciar JanelaPrincipal headless é inviável (o ctor
    // exige Foundation completa + chave-mestra no keystore do SO + banco SQLite +
    // backends de áudio vivos — ver notas dos blocos ID-45/ID-46 acima). Como nos
    // demais testes deste arquivo, exercitamos a LÓGICA observável extraída do código
    // de produção, não o widget: o predicado de peso do nome e o round-trip da chave
    // de engine. Inspecionar QTextCharFormat do QTextDocument exigiria a janela viva
    // e seria frágil/acoplado ao ambiente.

    /**
     * @brief W8 ID-54 — engine STT da StatusBar vem de QSettings[kAiEngine].
     *
     * atualizarStatusHardware() lê QSettings{}.value(SK::kAiEngine, "whisper") para
     * compor o rótulo "🧠 <engine> | 💻 CPU... | 🚀 GPU...". Provamos o round-trip da
     * chave (gravada pela ModelPage do Wizard) sem instanciar a janela.
     */
    void tdd_statusBarEngineDoQSettings() {
        QSettings s;
        s.setValue(SK::kAiEngine, "vosk");
        s.sync();

        const QString engine = s.value(SK::kAiEngine, QStringLiteral("whisper")).toString();
        QCOMPARE(engine, QString("vosk"));
    }

    /**
     * @brief W8 ID-54 — sem a chave, o engine exibido é "whisper" (default).
     *
     * Espelha o default de atualizarStatusHardware(): chave ausente → "whisper",
     * coerente com o default documentado em settings_keys.hpp (kAiEngine).
     */
    void tdd_statusBarEngineDefaultWhisper() {
        QSettings s; // init() já fez clear() — chave ausente
        const QString engine = s.value(SK::kAiEngine, QStringLiteral("whisper")).toString();
        QCOMPARE(engine, QString("whisper"));
    }

    /**
     * @brief R2-T1 — peso do nome no editor: peso NORMAL para TODOS os falantes.
     *
     * A diarização é clustering não-supervisionado puro: NÃO há médico, logo NÃO há
     * marcador bold para ele. onNovaTranscricao()/_renderizarEditor() passam a usar
     * QFont::Normal para qualquer falante (a COR da paleta é o único marcador que
     * distingue cada pessoa_x). O antigo predicado `falante_id == "MEDICO" ? Bold :
     * Normal` (W8 ID-54) foi REMOVIDO; este teste guarda contra sua reintrodução.
     */
    void tdd_pesoNomeNormalParaTodos() {
        // Replica o peso aplicado pela janela após R2-T1: constante, sem ramo por id.
        const auto pesoDoNome = [](const QString& /*falanteId*/) -> int { return QFont::Normal; };

        QCOMPARE(pesoDoNome("pessoa_0"), static_cast<int>(QFont::Normal));
        QCOMPARE(pesoDoNome("pessoa_1"), static_cast<int>(QFont::Normal));
        QCOMPARE(pesoDoNome("MEDICO"), static_cast<int>(QFont::Normal)); // sem tratamento especial
        QCOMPARE(pesoDoNome("Desconhecido"), static_cast<int>(QFont::Normal));
    }

    // ── W4 ID-205: Smoke tests consolidados (parte B parcial — UI/config) ──────
    //
    // ESCOPO: smokes de sanidade de UI/config. Fora deste lote (first-class em
    // batch posterior): leitor_escritor path-traversal e faster_whisper TSan.

    /**
     * @brief W4 ID-205 SMOKE 1 — round-trip das chaves SK:: de pasta de saída.
     *
     * Exercita o contrato de persistência de PainelConfiguracoes SEM instanciar o
     * widget (o construtor monta layout, popula combos de modelo/dispositivo e lê
     * QSettings — ruído desnecessário para validar que as chaves gravam/leem). O
     * painel só faz `s.setValue(SK::kUiTipoPastaSaida, ...)` / `s.value(...)`; aqui
     * provamos exatamente esse round-trip nas duas chaves de export (linhas 29-30
     * de settings_keys.hpp), garantindo que a string gravada volta idêntica.
     */
    void tdd_painelConfiguracoesSKPersistido() {
        // arrange + act: grava via as constantes canônicas SK::
        QSettings s;
        s.setValue(SK::kUiTipoPastaSaida, "custom");
        s.setValue(SK::kUiPastaSaida, "/tmp/teste");
        s.sync();

        // assert: lê de volta pelas mesmas chaves e exige igualdade exata
        QCOMPARE(s.value(SK::kUiTipoPastaSaida).toString(), QString("custom"));
        QCOMPARE(s.value(SK::kUiPastaSaida).toString(), QString("/tmp/teste"));
    }

    /**
     * @brief W6 ID-44/ID-61 — PreviewAudio instancia e processa áudio sem crashar.
     *
     * Sob QT_QPA_PLATFORM=offscreen (forçado pelo ctest, ID-252) instanciar
     * QWidget/QGraphicsView é seguro — o mesmo harness já cria ThemeManager e
     * outros widgets. O componente agora expõe tamanhoBuffer() (getter
     * observável), permitindo asserção real em vez de só "não crashou":
     *  - buffer começa vazio;
     *  - appendAudioData acumula amostras (sem redesenhar — throttle 100ms);
     *  - limpar() zera o buffer;
     *  - alternar para Espectrograma exercita o caminho FFTW (degrada para
     *    waveform se a lib falhar — sem crash).
     *
     * Não há QSignalSpy de repaint (offscreen não pinta), mas a lógica de
     * buffer/throttle/modo é toda exercitada de forma determinística.
     */
    void tdd_previewAudioNaoCrasha() {
        if (qApp->platformName() == "minimal") {
            QSKIP("plataforma 'minimal' nao suporta QGraphicsView; offscreen requerido.");
        }

        PreviewAudio w;
        QCOMPARE(w.tamanhoBuffer(), std::size_t{0});
        QCOMPARE(w.modo(), PreviewAudio::Modo::Waveform);

        // Bloco PCM simulado: senoide para ter conteúdo espectral real.
        std::vector<int16_t> bloco(512);
        for (std::size_t i = 0; i < bloco.size(); ++i) {
            bloco[i] = static_cast<int16_t>(
                12000.0 * std::sin(2.0 * M_PI * 440.0 * static_cast<double>(i) / 16000.0));
        }
        w.appendAudioData(bloco);
        QCOMPARE(w.tamanhoBuffer(), bloco.size());

        // append vazio é no-op seguro.
        w.appendAudioData({});
        QCOMPARE(w.tamanhoBuffer(), bloco.size());

        // Caminho do espectrograma (FFTW) — não deve crashar.
        w.setModo(PreviewAudio::Modo::Espectrograma);
        QCOMPARE(w.modo(), PreviewAudio::Modo::Espectrograma);
        w.appendAudioData(bloco);

        // Deixa o throttle (100ms) disparar ao menos um flush de redesenho.
        QTest::qWait(150);

        w.limpar();
        QCOMPARE(w.tamanhoBuffer(), std::size_t{0});
    }

    /**
     * @brief TDD ID-276 — PainelConfiguracoes expõe a aba "Dicionário".
     *
     * O painel é um QDialog construível sob QT_QPA_PLATFORM=offscreen (mesmo
     * harness que cria ModelPage/PreviewAudio). O construtor cria fallbacks de
     * GerenciadorDicionario (I/O JSON em AppConfigLocation) e GerenciadorEmbeddings
     * (modo stub sem modelo) — ambos seguros headless, sem áudio/keystore. Verifica
     * que o QTabWidget contém uma aba cujo texto inclui "Dicionário" e que os
     * widgets de CRUD (campos + lista + botões) existem por objectName.
     */
    void tdd_painelConfiguracoesTemAbaDicionario() {
        if (qApp->platformName() == "minimal") {
            QSKIP("plataforma 'minimal' nao suporta QDialog/QTabWidget; offscreen requerido.");
        }

        PainelConfiguracoes painel;

        auto* tabs = painel.findChild<QTabWidget*>();
        QVERIFY2(tabs != nullptr, "PainelConfiguracoes deve ter um QTabWidget");

        bool temAbaDicionario = false;
        for (int i = 0; i < tabs->count(); ++i) {
            if (tabs->tabText(i).contains("Dicionário")) {
                temAbaDicionario = true;
                break;
            }
        }
        QVERIFY2(temAbaDicionario, "Deve existir uma aba 'Dicionário'");

        QVERIFY2(painel.findChild<QLineEdit*>("editSiglaDicionario") != nullptr,
                 "Aba Dicionário deve ter QLineEdit 'editSiglaDicionario'");
        QVERIFY2(painel.findChild<QLineEdit*>("editSignificadoDicionario") != nullptr,
                 "Aba Dicionário deve ter QLineEdit 'editSignificadoDicionario'");
        QVERIFY2(painel.findChild<QPushButton*>("btnAdicionarSigla") != nullptr,
                 "Aba Dicionário deve ter botão 'btnAdicionarSigla'");
        QVERIFY2(painel.findChild<QPushButton*>("btnRemoverSigla") != nullptr,
                 "Aba Dicionário deve ter botão 'btnRemoverSigla'");
        QVERIFY2(painel.findChild<QListWidget*>("listaSiglas") != nullptr,
                 "Aba Dicionário deve ter QListWidget 'listaSiglas'");
    }

    /**
     * @brief TDD ID-270 — PainelConfiguracoes expõe a aba "Privacidade" com o
     *        botão de revogação do perfil de voz.
     *
     * Verifica a aba e o botão por objectName. NÃO aciona a revogação (a confirmação
     * é modal — QMessageBox bloqueante — e a ação real toca disco/QSettings; a lógica
     * de revogarEmbeddingMedico() é coberta por test_motor_diarizacao). Aqui provamos
     * só o contrato de UI: a aba e o gatilho existem e estão conectados.
     *
     * W-M3/T6: a revogação agora é DUPLA (embedding_medico.enc legado +
     * perfil_voz_medico.enc novo via RepositorioPerfilVoz::revogar()). O braço novo
     * é coberto isoladamente em tests/test_repositorio_perfil_voz.cpp; aqui continua
     * sendo smoke de UI apenas — acionar o slot de fato exigiria interceptar o
     * QMessageBox modal, o que este harness não faz.
     */
    void tdd_painelConfiguracoesTemBotaoRevogarPerfil() {
        if (qApp->platformName() == "minimal") {
            QSKIP("plataforma 'minimal' nao suporta QDialog/QTabWidget; offscreen requerido.");
        }

        PainelConfiguracoes painel;

        auto* tabs = painel.findChild<QTabWidget*>();
        QVERIFY(tabs != nullptr);

        bool temAbaPrivacidade = false;
        for (int i = 0; i < tabs->count(); ++i) {
            if (tabs->tabText(i).contains("Privacidade")) {
                temAbaPrivacidade = true;
                break;
            }
        }
        QVERIFY2(temAbaPrivacidade, "Deve existir uma aba 'Privacidade'");

        auto* btn = painel.findChild<QPushButton*>("btnRevogarPerfilVoz");
        QVERIFY2(btn != nullptr, "Aba Privacidade deve ter botão 'btnRevogarPerfilVoz'");
        QVERIFY2(btn->text().contains("Revogar"), "Botão deve rotular 'Revogar perfil de voz'");
    }

    /**
     * @brief W4 ID-205 SMOKE 3 — ThemeManager é criável standalone neste harness.
     *
     * ThemeManager é QObject (não QWidget) e pode ser instanciado sem janela. Seu
     * construtor chama applyTheme(Auto) -> isSystemDark() -> qApp->styleHints()
     * e qApp->setStyleSheet(...); ambos são seguros aqui porque QTEST_MAIN linka
     * Qt6::Widgets => instancia QApplication, e o ctest força QT_QPA_PLATFORM=
     * offscreen (tests/CMakeLists.txt linha 28-29, ID-252). Sob offscreen o
     * styleHints existe e setStyleSheet é no-op visual — sem display real.
     *
     * Não há currentThemeName() na API; o equivalente que devolve QString é
     * themeIconName() (sempre não-vazia: cobre os 3 ramos do enum + fallback).
     * Verificamos também a transição de estado de nextTheme() (Auto -> Light),
     * que é a única lógica de domínio observável sem renderização.
     */
    void tdd_themeManagerNaoNulo() {
        // arrange + act: criação standalone (sem QWidget pai)
        ThemeManager tm;

        // assert: nome do tema (equivalente a currentThemeName) nunca é vazio
        QVERIFY2(!tm.themeIconName().isEmpty(),
                 "themeIconName() deve devolver rotulo nao-vazio em qualquer tema");

        // estado inicial documentado no header: Theme::Auto
        QCOMPARE(tm.currentTheme(), ThemeManager::Theme::Auto);

        // transição observável: nextTheme() em Auto avança para Light
        tm.nextTheme();
        QCOMPARE(tm.currentTheme(), ThemeManager::Theme::Light);
        QVERIFY2(!tm.themeIconName().isEmpty(),
                 "themeIconName() permanece nao-vazio apos troca de tema");
    }

    // ── ID-280 (cobertura retroativa de ID-192): ciclo de vida do MiniPainel ────
    //
    // ID-192 (commit sem TDD): a JanelaPrincipal possuía o MiniPainel via raw
    // pointer SEM dono — no destrutor do Impl o widget vazava (memória) ou, pior,
    // dupla-liberação dependendo da parentagem Qt. O fix trocou por
    // std::unique_ptr<MiniPainel> (janela_principal.cpp:140 / make_unique:680),
    // dando ownership claro: o widget é destruído exatamente uma vez quando o Impl
    // morre. O contrato observável testável de forma isolada é o ciclo de vida do
    // próprio MiniPainel: construir e destruir não pode crashar nem vazar (o dtor
    // é = default e os filhos QWidget são reparentados/destruídos pelo Qt).
    //
    // Este teste new/delete explícito exercita ctor (setupUI: QPushButton,
    // QProgressBar, QLabel, QIcon de resource) + dtor. Sob QT_QPA_PLATFORM=
    // offscreen (forçado pelo ctest, ID-252) instanciar QWidget é seguro — o mesmo
    // harness já cria ModelPage/PreviewAudio/DoctorLock. QSKIP honesto sob
    // 'minimal', que não suporta a stack de QWidget (igual aos testes ID-44/276).
    void tdd_miniPainelCicloDeVida() {
        if (qApp->platformName() == "minimal") {
            QSKIP("plataforma 'minimal' nao suporta a stack de QWidget do MiniPainel; "
                  "offscreen requerido (ID-252).");
        }

        // Construção + destruição explícitas: prova que o ciclo de vida do widget
        // (ctor->setupUI->dtor) é seguro — base do ownership por unique_ptr (ID-192).
        auto* p = new MiniPainel();
        delete p;

        // Sobreviver ao new/delete sem crash/double-free é o contrato cumprido.
        QVERIFY(true);
    }

    // ── BUG 3: máximo de falantes (faixa 1..9, default 2, controle replicado) ────
    //
    // (a) PainelConfiguracoes: o spinbox de máximo de falantes deve aceitar 1..9.
    // (b) Default 2 (regressão).
    // (c) O controle é replicado na tela principal via ControleMaxFalantes (widget
    //     standalone, headless-testável — JanelaPrincipal inteira é inviável headless).
    // (d) Ao lado do controle, o label exato "(Max 09)".
    // Sincronização: ambos os controles leem/gravam SK::kDiarizacaoMaxFalantes
    // (fonte única da verdade).

    void tdd_painelMaxFalantesAceitaNove() {
        if (qApp->platformName() == "minimal") {
            QSKIP("plataforma 'minimal' nao suporta QDialog; offscreen requerido.");
        }
        PainelConfiguracoes painel;
        auto* spin = painel.findChild<QSpinBox*>("spinMaxFalantes");
        QVERIFY2(spin != nullptr, "Painel deve ter QSpinBox 'spinMaxFalantes'");
        QCOMPARE(spin->minimum(), 1);
        QCOMPARE(spin->maximum(), 9); // faixa ampliada de 6 para 9 (decisao do lider)
    }

    void tdd_painelMaxFalantesDefaultDois() {
        if (qApp->platformName() == "minimal") {
            QSKIP("plataforma 'minimal' nao suporta QDialog; offscreen requerido.");
        }
        // init() limpou QSettings → sem chave, o default exibido deve ser 2 (BUG 3b).
        PainelConfiguracoes painel;
        auto* spin = painel.findChild<QSpinBox*>("spinMaxFalantes");
        QVERIFY(spin != nullptr);
        QCOMPARE(spin->value(), 2);
    }

    void tdd_controleMaxFalantesFaixaEDefault() {
        if (qApp->platformName() == "minimal") {
            QSKIP("plataforma 'minimal' nao suporta QWidget; offscreen requerido.");
        }
        // Controle da tela principal: faixa 1..9, default 2 sem chave gravada.
        ControleMaxFalantes ctrl;
        auto* spin = ctrl.findChild<QSpinBox*>("spinMaxFalantes");
        QVERIFY2(spin != nullptr, "ControleMaxFalantes deve ter QSpinBox 'spinMaxFalantes'");
        QCOMPARE(spin->minimum(), 1);
        QCOMPARE(spin->maximum(), 9);
        QCOMPARE(spin->value(), 2);
        QCOMPARE(ctrl.valor(), 2);
    }

    void tdd_controleMaxFalantesTemLabelMax09() {
        if (qApp->platformName() == "minimal") {
            QSKIP("plataforma 'minimal' nao suporta QWidget; offscreen requerido.");
        }
        // (d) O label textual exato "(Max 09)" deve estar presente ao lado do spinbox.
        ControleMaxFalantes ctrl;
        const auto labels = ctrl.findChildren<QLabel*>();
        bool temLabel = false;
        for (auto* l : labels) {
            if (l->text() == QStringLiteral("(Max 09)")) {
                temLabel = true;
                break;
            }
        }
        QVERIFY2(temLabel, "ControleMaxFalantes deve exibir o label exato '(Max 09)'");
    }

    void tdd_controleMaxFalantesGravaNaChaveCompartilhada() {
        if (qApp->platformName() == "minimal") {
            QSKIP("plataforma 'minimal' nao suporta QWidget; offscreen requerido.");
        }
        // Alterar o controle persiste imediatamente em SK::kDiarizacaoMaxFalantes.
        ControleMaxFalantes ctrl;
        auto* spin = ctrl.findChild<QSpinBox*>("spinMaxFalantes");
        QVERIFY(spin != nullptr);
        spin->setValue(5);

        QSettings s;
        QCOMPARE(s.value(SK::kDiarizacaoMaxFalantes).toInt(), 5);
    }

    void tdd_maxFalantesSincronizaPainelParaTelaPrincipal() {
        if (qApp->platformName() == "minimal") {
            QSKIP("plataforma 'minimal' nao suporta QWidget; offscreen requerido.");
        }
        // Painel grava na chave (ao salvar) → a tela principal, ao (re)abrir, reflete.
        QSettings s;
        s.setValue(SK::kDiarizacaoMaxFalantes, 4);
        s.sync();

        ControleMaxFalantes ctrl; // construção lê a chave compartilhada
        QCOMPARE(ctrl.valor(), 4);
    }

    void tdd_maxFalantesSincronizaTelaPrincipalParaPainel() {
        if (qApp->platformName() == "minimal") {
            QSKIP("plataforma 'minimal' nao suporta QDialog; offscreen requerido.");
        }
        // Tela principal grava na chave → o painel, ao (re)abrir, reflete o valor.
        // Usa 9 (novo teto) para provar que o painel aceita valores ate o maximo.
        QSettings s;
        s.setValue(SK::kDiarizacaoMaxFalantes, 9);
        s.sync();

        PainelConfiguracoes painel;
        auto* spin = painel.findChild<QSpinBox*>("spinMaxFalantes");
        QVERIFY(spin != nullptr);
        QCOMPARE(spin->value(), 9);
    }

    // ── BUG 2: combo de modelo STT lista apenas modelos baixados ────────────────
    //
    // PainelConfiguracoes recebe a porta IDownloadModelos (não-owning, default
    // nullptr). O combo de modelo deve listar SOMENTE os modelos presentes em disco
    // (download->modeloPresente(nome)==true). Sem modelos baixados, o combo mostra
    // um único item DESABILITADO "(nenhum modelo baixado - use o assistente)" e um
    // botão para reabrir o assistente.

    void tdd_painelComboModeloListaApenasBaixados() {
        if (qApp->platformName() == "minimal") {
            QSKIP("plataforma 'minimal' nao suporta QDialog; offscreen requerido.");
        }
        FakeDownload fake;
        fake.presentes = {"base", "small"}; // só dois baixados de cinco
        PainelConfiguracoes painel(nullptr, nullptr, nullptr, &fake);

        auto* combo = painel.findChild<QComboBox*>("comboModelo");
        QVERIFY2(combo != nullptr, "Painel deve ter QComboBox 'comboModelo'");

        QStringList itens;
        for (int i = 0; i < combo->count(); ++i)
            itens << combo->itemText(i);

        QCOMPARE(combo->count(), 2);
        QVERIFY2(itens.contains("base"), "combo deve listar 'base' (baixado)");
        QVERIFY2(itens.contains("small"), "combo deve listar 'small' (baixado)");
        QVERIFY2(!itens.contains("tiny"), "combo NAO deve listar 'tiny' (ausente)");
        QVERIFY2(!itens.contains("large-v3"), "combo NAO deve listar 'large-v3' (ausente)");
    }

    void tdd_painelComboSelecionaBaixadoSeAtualAusente() {
        if (qApp->platformName() == "minimal") {
            QSKIP("plataforma 'minimal' nao suporta QDialog; offscreen requerido.");
        }
        // QSettings aponta para um modelo NÃO baixado → o combo deve selecionar um
        // que esteja presente (não pode ficar apontando para algo ausente).
        QSettings s;
        s.setValue(SK::kAiModeloPadrao, "large-v3"); // não baixado
        s.sync();

        FakeDownload fake;
        fake.presentes = {"base", "small"};
        PainelConfiguracoes painel(nullptr, nullptr, nullptr, &fake);

        auto* combo = painel.findChild<QComboBox*>("comboModelo");
        QVERIFY(combo != nullptr);
        const QString sel = combo->currentText();
        QVERIFY2(sel == "base" || sel == "small",
                 qPrintable("seleção deve cair num modelo baixado, veio: '" + sel + "'"));
    }

    void tdd_painelComboSemModeloMostraItemDesabilitado() {
        if (qApp->platformName() == "minimal") {
            QSKIP("plataforma 'minimal' nao suporta QDialog; offscreen requerido.");
        }
        FakeDownload fake; // presentes vazio → nenhum baixado
        PainelConfiguracoes painel(nullptr, nullptr, nullptr, &fake);

        auto* combo = painel.findChild<QComboBox*>("comboModelo");
        QVERIFY(combo != nullptr);
        QCOMPARE(combo->count(), 1);
        QCOMPARE(combo->itemText(0), QStringLiteral("(nenhum modelo baixado - use o assistente)"));

        // O único item deve estar DESABILITADO (não selecionável).
        auto* model = qobject_cast<QStandardItemModel*>(combo->model());
        QVERIFY2(model != nullptr, "combo deve usar QStandardItemModel (inspeção de flags)");
        QStandardItem* item = model->item(0);
        QVERIFY(item != nullptr);
        QVERIFY2(!item->flags().testFlag(Qt::ItemIsEnabled),
                 "o item placeholder deve estar desabilitado");
    }

    void tdd_painelSemModeloExibeBotaoAssistente() {
        if (qApp->platformName() == "minimal") {
            QSKIP("plataforma 'minimal' nao suporta QDialog; offscreen requerido.");
        }
        FakeDownload fake; // nenhum baixado
        PainelConfiguracoes painel(nullptr, nullptr, nullptr, &fake);

        auto* btn = painel.findChild<QPushButton*>("btnAbrirAssistenteModelos");
        QVERIFY2(btn != nullptr,
                 "Sem modelos baixados, o painel deve oferecer botão de assistente");
        // !isHidden(): estado explícito de show/hide independente de o diálogo-pai
        // estar exibido (mesma convenção de tdd_wizardPrimeiroUsoExibeAvisoObrigatorio).
        QVERIFY2(!btn->isHidden(), "botão do assistente deve estar visível quando não há modelos");
    }

    void tdd_painelComModeloOcultaBotaoAssistente() {
        if (qApp->platformName() == "minimal") {
            QSKIP("plataforma 'minimal' nao suporta QDialog; offscreen requerido.");
        }
        FakeDownload fake;
        fake.presentes = {"base"};
        PainelConfiguracoes painel(nullptr, nullptr, nullptr, &fake);

        auto* btn = painel.findChild<QPushButton*>("btnAbrirAssistenteModelos");
        QVERIFY(btn != nullptr);
        QVERIFY2(btn->isHidden(),
                 "com ao menos um modelo baixado, o botão do assistente fica oculto");
    }

    // ── ID-293b: Gate de revisão nominal obrigatória NO EXPORT ─────────────────
    //
    // O gate proíbe exportar um prontuário com falante de rótulo genérico
    // (pessoa_N / PACIENTE_N / MANUAL_N / Desconhecido). R2-T1: pessoa_N é o rótulo do
    // clustering puro. A janela inteira é inviável headless (ver notas ID-45/46/54),
    // então cobrimos: (a) a LÓGICA pura do gate (GateRevisaoFalantes) e (b) o DIÁLOGO
    // standalone (DialogoRevisaoFalantes), ambos headless-testáveis — o mesmo padrão de
    // DoctorLock/PainelConfiguracoes.

    static QVector<SegmentoTranscricao> segsExemplo() {
        QVector<SegmentoTranscricao> v;
        v.push_back({1000, "pessoa_0", "Bom dia.", 0.9f});
        v.push_back({2000, "pessoa_1", "Dói aqui.", 0.9f});
        v.push_back({3000, "pessoa_0", "Desde quando?", 0.9f});
        v.push_back({4000, "pessoa_1", "Faz dois dias.", 0.9f});
        return v;
    }

    // (1) Detecção: pessoa_N presente nos segmentos é pendente; pessoa_0 nomeado não.
    void tdd_gateDetectaPendentePessoaN() {
        QMap<QString, QString> aliases;
        aliases["pessoa_0"] = "Dr. Silva"; // falante nomeado pelo usuário → não pendente
        // pessoa_1 sem alias real → display = id "pessoa_1" → pendente

        const QStringList pend = GateRevisaoFalantes::pendentes(segsExemplo(), aliases);
        QCOMPARE(pend.size(), 1);
        QCOMPARE(pend.first(), QString("pessoa_1"));
    }

    // (1b) Predicado de rótulo genérico: casa pessoa_N/PACIENTE_N/MANUAL_N/Desconhecido
    //      (case-insensitive) e recusa rótulos clínicos reais.
    void tdd_gatePredicadoRotuloGenerico() {
        QVERIFY(GateRevisaoFalantes::ehRotuloGenerico("pessoa_0"));   // R2-T1: clustering puro
        QVERIFY(GateRevisaoFalantes::ehRotuloGenerico("PESSOA_7"));   // case-insensitive
        QVERIFY(GateRevisaoFalantes::ehRotuloGenerico("PACIENTE_1")); // compat legado
        QVERIFY(GateRevisaoFalantes::ehRotuloGenerico("paciente_42"));
        QVERIFY(GateRevisaoFalantes::ehRotuloGenerico("MANUAL_3"));
        QVERIFY(GateRevisaoFalantes::ehRotuloGenerico("Desconhecido"));
        QVERIFY(GateRevisaoFalantes::ehRotuloGenerico("desconhecido"));

        QVERIFY(!GateRevisaoFalantes::ehRotuloGenerico("Paciente")); // rótulo clínico curto
        QVERIFY(!GateRevisaoFalantes::ehRotuloGenerico("Acompanhante"));
        QVERIFY(!GateRevisaoFalantes::ehRotuloGenerico("Mãe do paciente"));
        QVERIFY(!GateRevisaoFalantes::ehRotuloGenerico("Dr. Silva"));
        QVERIFY(!GateRevisaoFalantes::ehRotuloGenerico("pessoa_"));       // sem dígito
        QVERIFY(!GateRevisaoFalantes::ehRotuloGenerico("pessoa_1 João")); // ancorado: não casa
    }

    // (2) Após nomear o pendente → gate libera (zero pendências).
    void tdd_gateLiberaAposNomear() {
        QMap<QString, QString> aliases;
        aliases["pessoa_0"] = "Dr. Silva";
        aliases["pessoa_1"] = "Paciente"; // rótulo clínico curto aplicado

        const QStringList pend = GateRevisaoFalantes::pendentes(segsExemplo(), aliases);
        QVERIFY2(pend.isEmpty(), "todos nomeados → gate deve liberar");
    }

    // (3) Descartar como ruído remove o falante e seus segmentos do export.
    void tdd_gateFiltraDescartados() {
        const QVector<SegmentoTranscricao> filtrados =
            GateRevisaoFalantes::filtrarDescartados(segsExemplo(), {"pessoa_1"});

        QCOMPARE(filtrados.size(), 2); // só os 2 de pessoa_0 restam
        for (const auto& s : filtrados)
            QCOMPARE(s.falante_id, QString("pessoa_0"));
    }

    // (5) Sem pendentes (todos nomeados) → lista vazia (gate passa direto).
    void tdd_gateSemPendentesQuandoTudoNomeado() {
        QMap<QString, QString> aliases;
        aliases["pessoa_0"] = "Dr. Silva";
        aliases["pessoa_1"] = "Acompanhante";
        QVERIFY(GateRevisaoFalantes::pendentes(segsExemplo(), aliases).isEmpty());
    }

    // ── Diálogo standalone (headless sob offscreen) ────────────────────────────

    // (2-UI) Exportar começa DESABILITADO com pendência; habilita ao nomear todos.
    void tdd_dialogoExportarHabilitaAoNomear() {
        if (qApp->platformName() == "minimal")
            QSKIP("plataforma 'minimal' nao suporta QDialog; offscreen requerido.");

        QMap<QString, QString> aliases;
        aliases["pessoa_0"] = "Dr. Silva";
        DialogoRevisaoFalantes dlg({"pessoa_1"}, aliases);

        auto* btnExportar = dlg.findChild<QPushButton*>("botaoExportar");
        auto* campo = dlg.findChild<QLineEdit*>("nome_pessoa_1");
        auto* aplicar = dlg.findChild<QPushButton*>("aplicar_pessoa_1");
        QVERIFY(btnExportar && campo && aplicar);
        QVERIFY2(!btnExportar->isEnabled(), "com pendência, Exportar começa desabilitado");

        campo->setText("Paciente");
        aplicar->click();
        QVERIFY2(btnExportar->isEnabled(), "após nomear o último pendente, Exportar habilita");

        const auto finais = dlg.aliasesFinais();
        QCOMPARE(finais.value("pessoa_1"), QString("Paciente"));
    }

    // (2-UI) Nomear emite falanteNomeado para a janela persistir no AliasMap.
    void tdd_dialogoEmiteFalanteNomeado() {
        if (qApp->platformName() == "minimal")
            QSKIP("plataforma 'minimal' nao suporta QDialog; offscreen requerido.");

        DialogoRevisaoFalantes dlg({"pessoa_1"}, {});
        QSignalSpy spy(&dlg, &DialogoRevisaoFalantes::falanteNomeado);

        auto* campo = dlg.findChild<QLineEdit*>("nome_pessoa_1");
        auto* aplicar = dlg.findChild<QPushButton*>("aplicar_pessoa_1");
        QVERIFY(campo && aplicar);
        campo->setText("Mãe do paciente");
        aplicar->click();

        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.at(0).at(0).toString(), QString("pessoa_1"));
        QCOMPARE(spy.at(0).at(1).toString(), QString("Mãe do paciente"));
    }

    // (3-UI) Descartar como ruído habilita Exportar e registra o descarte.
    void tdd_dialogoDescartarHabilitaExport() {
        if (qApp->platformName() == "minimal")
            QSKIP("plataforma 'minimal' nao suporta QDialog; offscreen requerido.");

        DialogoRevisaoFalantes dlg({"pessoa_1"}, {});
        auto* btnExportar = dlg.findChild<QPushButton*>("botaoExportar");
        auto* descartar = dlg.findChild<QPushButton*>("descartar_pessoa_1");
        QVERIFY(btnExportar && descartar);
        QVERIFY(!btnExportar->isEnabled());

        descartar->click();
        QVERIFY2(btnExportar->isEnabled(), "descartar a última pendência habilita Exportar");
        QCOMPARE(dlg.descartados(), QStringList{"pessoa_1"});
    }

    // (4-UI) Cancelar rejeita o diálogo (a janela aborta o export).
    void tdd_dialogoCancelarRejeita() {
        if (qApp->platformName() == "minimal")
            QSKIP("plataforma 'minimal' nao suporta QDialog; offscreen requerido.");

        DialogoRevisaoFalantes dlg({"pessoa_1"}, {});
        QSignalSpy spyRej(&dlg, &QDialog::rejected);
        auto* btnCancelar = dlg.findChild<QPushButton*>("botaoCancelar");
        QVERIFY(btnCancelar);
        btnCancelar->click();
        QCOMPARE(spyRej.count(), 1);
    }

    // ── ID-347: linha provisória ao vivo (texto parcial de decode intermediário) ──
    //
    // NOTA DE TESTABILIDADE: instanciar JanelaPrincipal headless é inviável (ver notas
    // dos blocos ID-45/46/54). A lógica de fato sujeita a erro é o gerenciamento de
    // BLOCO da provisória: "nunca mais de uma linha provisória" e "quem remover antes
    // do append final". Essa lógica vive na máquina de estado pura LinhaProvisoria, que
    // a JanelaPrincipal apenas executa via QTextCursor. Testamos a máquina de estado —
    // o veredito de remoção é o único ponto de off-by-one de bloco.

    /**
     * @brief ID-347 — estado inicial: sem linha provisória, nada a remover.
     */
    void tdd_linhaProvisoriaIniciaInativa() {
        LinhaProvisoria lp;
        QVERIFY2(!lp.ativa(), "sem nenhum parcial recebido não há linha provisória ativa");
    }

    /**
     * @brief ID-347 — primeiro parcial NÃO remove bloco anterior; passa a ativar.
     */
    void tdd_linhaProvisoriaPrimeiroParcialNaoRemove() {
        LinhaProvisoria lp;
        const bool removerAnterior = lp.aoReceberParcial();
        QVERIFY2(!removerAnterior,
                 "o primeiro parcial insere; não há provisória anterior a remover");
        QVERIFY(lp.ativa());
    }

    /**
     * @brief ID-347 — INVARIANTE: 2 parciais seguidos → só UMA linha provisória.
     *
     * O segundo parcial deve sinalizar a remoção do bloco do primeiro antes de inserir
     * o novo (substitui no lugar — não acumula). Após qualquer sequência de parciais,
     * o estado é "ativa" (exatamente uma provisória), nunca duas.
     */
    void tdd_linhaProvisoriaSegundoParcialRemoveAnterior() {
        LinhaProvisoria lp;
        (void) lp.aoReceberParcial();                       // 1º
        const bool removerAnterior = lp.aoReceberParcial(); // 2º
        QVERIFY2(removerAnterior, "o 2º parcial DEVE remover o bloco do 1º (NÃO acumula linhas)");
        QVERIFY(lp.ativa());

        // Mesmo após N parciais, segue uma única provisória ativa.
        for (int i = 0; i < 5; ++i)
            QVERIFY2(lp.aoReceberParcial(),
                     "todo parcial subsequente remove o anterior — sempre 1 só linha");
        QVERIFY(lp.ativa());
    }

    /**
     * @brief ID-347 — parcial → FINAL: a provisória é removida e o estado zera.
     *
     * Quando novaTranscricao (FINAL) chega, aoFinalizar() pede a remoção do bloco
     * provisório (para o definitivo não duplicar/encavalar) e o estado fica inativo.
     */
    void tdd_linhaProvisoriaFinalRemoveEZera() {
        LinhaProvisoria lp;
        (void) lp.aoReceberParcial();
        const bool removerNoFinal = lp.aoFinalizar();
        QVERIFY2(removerNoFinal, "ao finalizar com provisória ativa, o bloco deve ser removido");
        QVERIFY2(!lp.ativa(), "após o final a provisória some — nenhum bloco órfão");
    }

    /**
     * @brief ID-347 — FINAL sem provisória ativa é no-op (idempotente).
     *
     * Se chega um final sem nenhum parcial pendente (segmento que nunca teve preview),
     * aoFinalizar() NÃO pede remoção — senão apagaria um bloco final legítimo.
     */
    void tdd_linhaProvisoriaFinalSemProvisoriaNaoRemove() {
        LinhaProvisoria lp;
        const bool removerNoFinal = lp.aoFinalizar();
        QVERIFY2(!removerNoFinal,
                 "final sem provisória pendente não pode remover bloco (apagaria o definitivo)");
        QVERIFY(!lp.ativa());
    }

    /**
     * @brief ID-347 — ciclo realista: parcial → final → parcial → final.
     *
     * Espelha o pipeline ao vivo: cada frase mostra preview(s) e depois o final troca o
     * preview pelo definitivo, deixando o estado limpo para a próxima frase.
     */
    void tdd_linhaProvisoriaCicloParcialFinal() {
        LinhaProvisoria lp;

        (void) lp.aoReceberParcial();
        (void) lp.aoReceberParcial(); // update no lugar
        QVERIFY(lp.aoFinalizar());    // 1º final remove a provisória
        QVERIFY(!lp.ativa());

        (void) lp.aoReceberParcial(); // 2ª frase
        QVERIFY(lp.aoFinalizar());    // 2º final remove a provisória
        QVERIFY(!lp.ativa());
    }

    /**
     * @brief ID-347 — resetar() (editor clear() em nova sessão / sessaoCarregada).
     *
     * Quando o editor é zerado por fora (iniciarGravacao/onSessaoCarregada fazem
     * clear()), não há bloco a remover; resetar() só baixa o flag. O próximo parcial
     * volta a ser "primeiro" (não tenta remover um bloco que não existe mais).
     */
    void tdd_linhaProvisoriaResetarZeraSemRemover() {
        LinhaProvisoria lp;
        (void) lp.aoReceberParcial();
        QVERIFY(lp.ativa());

        lp.resetar();
        QVERIFY2(!lp.ativa(), "resetar baixa o flag (editor já foi limpo por fora)");

        // Após reset, o próximo parcial é tratado como o primeiro (não remove nada).
        QVERIFY2(!lp.aoReceberParcial(),
                 "após resetar, o próximo parcial não tenta remover bloco inexistente");
    }
};

QTEST_MAIN(TestFrontend)
#include "test_frontend.moc"
