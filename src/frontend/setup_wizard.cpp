#include "frontend/setup_wizard.hpp"
#include "backend/capturador_audio.hpp"
#include "backend/gerenciador_modelos.hpp"
#include "backend/motor_whisper.hpp" // ID-306/ID-135: avaliarModeloNaGpu (regra canônica de VRAM)
#include "backend/resolvedor_chave_mestra.hpp" // R0c: chave-mestra do keystore p/ cifrar o nome
#include "foundation/audio_constants.hpp"
#include "middleware/detector_gpu.hpp"
#include "middleware/seletor_engine.hpp"
#include "utils/criptografia.hpp" // R0c: AES-256-GCM do nome do médico (PII — espelha doctor_lock)
#include "utils/settings_keys.hpp"
#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioSource>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDebug>
#include <QDir>
#include <QFrame>
#include <QHBoxLayout>
#include <QIODevice>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMap>
#include <QMediaDevices>
#include <QPalette>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QStandardItemModel>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <openssl/crypto.h> // R0c: OPENSSL_cleanse das QStrings de chave na borda (ID-231)

/**
 * @file setup_wizard.cpp
 * @brief Implementação do SetupWizard — ID 20.
 *
 * Lógica "mostrar ao iniciar":
 *   - Chave: SK::kGeralExibirWizard (padrão: true)
 *   - Checkbox na WelcomePage, marcado por padrão
 *   - Preferência salva SOMENTE ao aceitar (Finish), nunca ao cancelar
 */

// ── SetupWizard ───────────────────────────────────────────────────────────────

// Composition root do fluxo: o wizard é dono dos concretos do Backend
// (GerenciadorModelos, CapturadorAudio) e injeta seus ponteiros — como portas
// (IDownloadModelos, IDispositivosAudio) — nas páginas. As páginas dependem APENAS
// das portas, nunca instanciam concretos (DIP, ID-184).
//
// Os concretos só são criados quando NÃO injetados (defaults nullptr no ctor): em
// teste, um fake pode ser passado e o Backend nunca é tocado.
struct SetupWizard::Impl {
    std::unique_ptr<GerenciadorModelos> gerenciador; // dono só se download não injetado
    std::unique_ptr<CapturadorAudio> capturador;     // dono só se dispositivos não injetado
};

SetupWizard::SetupWizard(QWidget* parent, IDispositivosAudio* dispositivos,
                         IDownloadModelos* download)
    : QWizard(parent), pimpl_(std::make_unique<Impl>()) {
    // Resolve a porta de download: usa a injetada ou cria o concreto do qual é dono.
    if (download == nullptr) {
        pimpl_->gerenciador = std::make_unique<GerenciadorModelos>(this);
        download = static_cast<IDownloadModelos*>(pimpl_->gerenciador.get());
    }

    // Resolve a porta de dispositivos: usa a injetada ou cria o concreto.
    if (dispositivos == nullptr) {
        pimpl_->capturador = std::make_unique<CapturadorAudio>(this);
        dispositivos = static_cast<IDispositivosAudio*>(pimpl_->capturador.get());
    }

    setPage(0, new WelcomePage(this));
    setPage(1, new AudioPage(dispositivos, this));
    setPage(2, new PaginaIdentificacao(this)); // BUG 2: especialidade + nome do médico
    setPage(3, new ModelPage(download, this));
    setPage(4, new EcapaPage(download, this));
    setPage(5, new FinishPage(this));

    setWindowTitle("Assistente de Configuração");
    setWizardStyle(QWizard::ModernStyle);
    resize(600, 450);

    // Salva preferência SOMENTE ao aceitar — nunca ao cancelar
    connect(this, &QWizard::accepted, this, &SetupWizard::salvarPreferencia);

    // Wizard OBRIGATÓRIO no primeiro uso (decisão do líder): enquanto o setup
    // nunca foi concluído, o usuário não pode cancelar, fechar (X) ou sair por Esc.
    // O bloqueio efetivo de reject()/closeEvent() recomputa cancelamentoBloqueado()
    // via jaConcluiuSetup() (estado em QSettings) — aqui só ajustamos a UI inicial.
    const bool primeiroUso = !jaConcluiuSetup();
    if (primeiroUso) {
        if (auto* cancel = button(QWizard::CancelButton)) {
            cancel->setEnabled(false);
            cancel->setToolTip("A configuração inicial é obrigatória no primeiro uso.");
        }
        if (auto* welcome = qobject_cast<WelcomePage*>(page(0))) {
            welcome->mostrarAvisoObrigatorio();
        }
    }
}

bool SetupWizard::jaConcluiuSetup() {
    QSettings settings;
    return settings.value(SK::kGeralSetupConcluido, false).toBool();
}

bool SetupWizard::cancelamentoBloqueado() const {
    return !jaConcluiuSetup();
}

void SetupWizard::reject() {
    // Primeiro uso: Esc / Cancelar não podem contornar a obrigatoriedade. Ignora
    // silenciosamente. Após a 1ª conclusão, cancelamento segue o fluxo normal.
    if (cancelamentoBloqueado()) {
        return;
    }
    QWizard::reject();
}

void SetupWizard::closeEvent(QCloseEvent* event) {
    // Fechar a janela pelo botão da barra de título (X) também não pode contornar
    // a obrigatoriedade no primeiro uso.
    if (cancelamentoBloqueado()) {
        event->ignore();
        return;
    }
    QWizard::closeEvent(event);
}

SetupWizard::~SetupWizard() = default;

bool SetupWizard::deveExibir() {
    // BUG 1 (decisão do líder) - semântica "só no primeiro uso": uma vez concluído o
    // setup, o wizard NUNCA reabre sozinho (acesso posterior só via menu/Configurações).
    // Exibe apenas se a preferência estiver ligada E o setup ainda não tiver sido
    // concluído ao menos uma vez.
    QSettings settings;
    const bool exibirPref = settings.value(SK::kGeralExibirWizard, true).toBool();
    return exibirPref && !jaConcluiuSetup();
}

void SetupWizard::salvarPreferencia() {
    // Lê o checkbox da WelcomePage (página 0)
    auto* welcome = qobject_cast<WelcomePage*>(page(0));
    bool mostrar = (welcome != nullptr) ? welcome->mostrarSempre() : true;

    QSettings settings;
    settings.setValue(SK::kGeralExibirWizard, mostrar);
    // Marca o setup como concluído: a partir daqui o wizard deixa de ser
    // obrigatório (cancelar liberado nas próximas execuções).
    settings.setValue(SK::kGeralSetupConcluido, true);
    qDebug() << "SetupWizard: preferência salva — exibir_ao_iniciar =" << mostrar
             << "; setup_concluido = true";
}

// ── WelcomePage ───────────────────────────────────────────────────────────────

WelcomePage::WelcomePage(QWidget* parent) : QWizardPage(parent) {
    setTitle("Bem-vindo ao Transcritor Médico");

    auto* layout = new QVBoxLayout(this);

    auto* label =
        new QLabel("Este assistente irá guiar você na configuração inicial do sistema.<br><br>"
                   "<b>Privacidade e LGPD:</b><br>"
                   "O Transcritor Médico opera de forma 100% local e offline.<br>"
                   "Nenhum dado de áudio ou transcrição é enviado para a nuvem.<br>"
                   "Tudo é processado e armazenado exclusivamente neste computador.");
    label->setTextFormat(Qt::RichText);
    label->setWordWrap(true);
    layout->addWidget(label);

    // Aviso de obrigatoriedade (primeiro uso) — oculto por padrão; o SetupWizard
    // o revela via mostrarAvisoObrigatorio() somente quando o setup nunca foi
    // concluído. objectName explícito para inspeção em teste (findChild).
    avisoObrigatorio_ =
        new QLabel("⚠️ <b>A configuração inicial é OBRIGATÓRIA no primeiro uso e não pode "
                   "ser cancelada.</b>",
                   this);
    avisoObrigatorio_->setObjectName("avisoObrigatorio");
    avisoObrigatorio_->setTextFormat(Qt::RichText);
    avisoObrigatorio_->setWordWrap(true);
    avisoObrigatorio_->setStyleSheet("color: #f0ad4e; font-weight: bold;");
    avisoObrigatorio_->hide();
    layout->addWidget(avisoObrigatorio_);

    layout->addStretch();

    // Checkbox "Exibir ao iniciar" — padrão: marcado (true)
    checkMostrar_ = new QCheckBox("Exibir este assistente ao iniciar o sistema", this);
    checkMostrar_->setChecked(true);
    layout->addWidget(checkMostrar_);
}

bool WelcomePage::mostrarSempre() const {
    return checkMostrar_ != nullptr && checkMostrar_->isChecked();
}

void WelcomePage::mostrarAvisoObrigatorio() {
    if (avisoObrigatorio_ != nullptr) {
        avisoObrigatorio_->setVisible(true);
    }
}

// ── AudioPage ─────────────────────────────────────────────────────────────────

// ID-117: limiar de RMS (escala 0..1 sobre Int16 normalizado) abaixo do qual
// consideramos que o microfone não captou sinal útil em ~2s. ~0.01 ≈ -40 dBFS:
// distingue silêncio/mudo de fala/ruído ambiente real.
static constexpr float kRmsSemSinal = 0.01f;
static constexpr int kDuracaoTesteMs = 2000;
static constexpr int kIntervaloAmostraMs = 100;

// Formato do teste de microfone: 16 kHz mono Int16 — espelha o de captura real
// (CapturadorAudio::formatoAudio) para validar exatamente o pipeline de produção.
static QAudioFormat formatoTesteAudio() {
    QAudioFormat fmt;
    fmt.setSampleRate(audio::kSampleRate);
    fmt.setChannelCount(1);
    fmt.setSampleFormat(QAudioFormat::Int16);
    return fmt;
}

AudioPage::AudioPage(IDispositivosAudio* dispositivos, QWidget* parent)
    : QWizardPage(parent), dispositivos_(dispositivos) {
    setTitle("Configuração de Áudio");
    setSubTitle("Selecione o microfone que será usado para a captura.");

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(new QLabel("Microfone:"));

    comboDispositivos_ = new QComboBox(this);
    // ID-184: enumera via porta IDispositivosAudio (DIP) em vez do estático concreto
    // CapturadorAudio::listaDispositivos(). dispositivos_ pode ser nullptr em testes
    // que só inspecionam widgets — nesse caso o combo fica vazio.
    if (dispositivos_ != nullptr) {
        comboDispositivos_->addItems(dispositivos_->listaDispositivos());
    }
    comboDispositivos_->setObjectName("comboDispositivos");
    layout->addWidget(comboDispositivos_);

    // ID-117: botão de teste + medidor de nível ao vivo.
    btnTestar_ = new QPushButton("Testar microfone", this);
    btnTestar_->setObjectName("btnTestarMicrofone");
    btnTestar_->setEnabled(comboDispositivos_->count() > 0);
    layout->addWidget(btnTestar_);

    barraNivel_ = new QProgressBar(this);
    barraNivel_->setObjectName("barraNivelAudio");
    barraNivel_->setRange(0, 100);
    barraNivel_->setValue(0);
    barraNivel_->setTextVisible(false);
    // accessibleName: leitores de tela anunciam o propósito do medidor.
    barraNivel_->setAccessibleName("Nível de áudio do microfone");
    layout->addWidget(barraNivel_);

    labelVeredito_ = new QLabel("", this);
    labelVeredito_->setObjectName("labelVereditoAudio");
    labelVeredito_->setWordWrap(true);
    labelVeredito_->setTextFormat(Qt::RichText);
    // role assertivo via accessibleDescription: o veredito é informação de status.
    labelVeredito_->setAccessibleName("Resultado do teste de microfone");
    layout->addWidget(labelVeredito_);

    // Reabilita/recomeça o teste quando o usuário troca de dispositivo.
    connect(comboDispositivos_, &QComboBox::currentTextChanged, this, [this] {
        pararFonte();
        barraNivel_->setValue(0);
        labelVeredito_->clear();
        btnTestar_->setEnabled(comboDispositivos_->count() > 0);
        btnTestar_->setText("Testar microfone");
    });

    connect(btnTestar_, &QPushButton::clicked, this, &AudioPage::iniciarTeste);

    layout->addStretch();
}

AudioPage::~AudioPage() {
    pararFonte();
}

void AudioPage::abrirFonteParaDispositivoSelecionado() {
    // Mapeia a descrição escolhida no combo de volta ao QAudioDevice do sistema.
    // A porta IDispositivosAudio entrega apenas descrições (string) — o tipo
    // QAudioDevice é detalhe de Qt Multimedia que a Foundation não vaza. Aqui, na
    // UI, refazemos o pareamento por descrição para abrir a fonte de teste.
    const QString alvo = comboDispositivos_->currentText();
    QAudioDevice escolhido;
    for (const QAudioDevice& dev : QMediaDevices::audioInputs()) {
        if (dev.description() == alvo) {
            escolhido = dev;
            break;
        }
    }

    if (escolhido.isNull()) {
        // Sem device correspondente (ex.: headless, lista vazia, ou device removido).
        return;
    }

    QAudioFormat fmt = formatoTesteAudio();
    if (!escolhido.isFormatSupported(fmt)) {
        fmt = escolhido.preferredFormat();
    }

    fonteTeste_ = std::make_unique<QAudioSource>(escolhido, fmt, this);
    ioTeste_ = fonteTeste_->start(); // modo pull: lemos do QIODevice periodicamente
}

void AudioPage::pararFonte() {
    if (timerAmostra_ != nullptr) {
        timerAmostra_->stop();
    }
    if (timerFim_ != nullptr) {
        timerFim_->stop();
    }
    if (fonteTeste_ != nullptr) {
        fonteTeste_->stop();
        fonteTeste_.reset();
    }
    ioTeste_ = nullptr;
}

void AudioPage::iniciarTeste() {
    pararFonte();
    picoRms_ = 0.0f;
    barraNivel_->setValue(0);
    labelVeredito_->setText("Capturando… fale algo no microfone.");
    labelVeredito_->setStyleSheet("color: palette(text);");
    btnTestar_->setEnabled(false);
    btnTestar_->setText("Testando…");

    abrirFonteParaDispositivoSelecionado();

    if (ioTeste_ == nullptr) {
        // Não foi possível abrir a fonte: trata como ausência de dispositivo ativo.
        finalizarTeste();
        return;
    }

    if (timerAmostra_ == nullptr) {
        timerAmostra_ = new QTimer(this);
        connect(timerAmostra_, &QTimer::timeout, this, &AudioPage::medirNivel);
    }
    if (timerFim_ == nullptr) {
        timerFim_ = new QTimer(this);
        timerFim_->setSingleShot(true);
        connect(timerFim_, &QTimer::timeout, this, &AudioPage::finalizarTeste);
    }
    timerAmostra_->start(kIntervaloAmostraMs);
    timerFim_->start(kDuracaoTesteMs);
}

void AudioPage::medirNivel() {
    if (ioTeste_ == nullptr) {
        return;
    }

    const QByteArray bloco = ioTeste_->readAll();
    if (bloco.isEmpty()) {
        return;
    }

    // RMS sobre amostras Int16 normalizadas para [-1, 1].
    const auto* amostras = reinterpret_cast<const int16_t*>(bloco.constData());
    const int n = static_cast<int>(bloco.size() / sizeof(int16_t));
    if (n <= 0) {
        return;
    }

    double somaQuadrados = 0.0;
    for (int i = 0; i < n; ++i) {
        const double v = amostras[i] / 32768.0;
        somaQuadrados += v * v;
    }
    const float rms = static_cast<float>(std::sqrt(somaQuadrados / n));
    picoRms_ = std::max(picoRms_, rms);

    // Mapeia RMS instantâneo para 0..100. 0.3 RMS ≈ topo prático de fala normal.
    const int pct = std::clamp(static_cast<int>(rms / 0.3f * 100.0f), 0, 100);
    barraNivel_->setValue(pct);
}

void AudioPage::finalizarTeste() {
    pararFonte();
    btnTestar_->setEnabled(comboDispositivos_->count() > 0);
    btnTestar_->setText("Testar novamente");

    if (picoRms_ >= kRmsSemSinal) {
        labelVeredito_->setText("✅ <b>Sinal detectado</b> — microfone funcionando.");
        labelVeredito_->setStyleSheet("color: #5cb85c; font-weight: bold;");
    } else {
        labelVeredito_->setText(
            "⚠️ <b>Microfone sem sinal</b> — verifique as permissões de microfone "
            "ou selecione outro dispositivo.");
        labelVeredito_->setStyleSheet("color: #f0ad4e; font-weight: bold;");
        barraNivel_->setValue(0);
    }
}

bool AudioPage::validatePage() {
    QSettings settings;
    settings.setValue(SK::kAudioDispositivoPadrao, comboDispositivos_->currentText());
    return true;
}

// ── PaginaIdentificacao (BUG 2) ─────────────────────────────────────────────────

namespace {
// Especialidades do wizard. O .first é o rótulo de UI; o .second é o id lowercase
// gravado em SK::kEspecialidadeMedica — exatamente o que foundation.cpp
// (especialidadeDeTexto) reconhece. Mantê-los pareados aqui evita derivar a chave
// do texto exibido (que carrega acentos/barras: "Clínica Geral", "Ginecologia/...").
struct OpcaoEspecialidade {
    const char* rotulo;
    const char* chave;
};
constexpr OpcaoEspecialidade kEspecialidades[] = {
    {"Clínica Geral", "geral"},       {"Cardiologia", "cardiologia"},
    {"Neurologia", "neurologia"},     {"Psiquiatria", "psiquiatria"},
    {"Ortopedia", "ortopedia"},       {"Pediatria", "pediatria"},
    {"Cirurgia", "cirurgia"},         {"Ginecologia", "ginecologia"},
    {"Dermatologia", "dermatologia"}, {"Oftalmologia", "oftalmologia"},
};
} // namespace

PaginaIdentificacao::PaginaIdentificacao(QWidget* parent) : QWizardPage(parent) {
    setTitle("Identificação Clínica");
    setSubTitle("Estes dados afinam o reconhecimento de voz e a identificação de quem fala.");

    auto* layout = new QVBoxLayout(this);

    layout->addWidget(new QLabel("Especialidade médica:", this));
    comboEspecialidade_ = new QComboBox(this);
    comboEspecialidade_->setObjectName("comboEspecialidade");
    comboEspecialidade_->setAccessibleName("Especialidade médica");
    comboEspecialidade_->setToolTip(
        "Ajusta o vocabulário técnico esperado pelo motor de transcrição.");
    for (const auto& opt : kEspecialidades) {
        // UserRole guarda a chave lowercase (fonte da verdade salva); o texto é o
        // rótulo de UI. Mesmo padrão do combo de engines (ID-286).
        comboEspecialidade_->addItem(QString::fromUtf8(opt.rotulo), QString::fromUtf8(opt.chave));
    }
    layout->addWidget(comboEspecialidade_);

    layout->addWidget(new QLabel("Nome do médico:", this));
    editNomeMedico_ = new QLineEdit(this);
    editNomeMedico_->setObjectName("editNomeMedico");
    editNomeMedico_->setAccessibleName("Nome do médico");
    editNomeMedico_->setPlaceholderText("Dr. Nome Completo");
    editNomeMedico_->setToolTip("Usado para nomear o médico na identificação de falantes.");
    layout->addWidget(editNomeMedico_);

    layout->addStretch();
}

void PaginaIdentificacao::initializePage() {
    QWizardPage::initializePage();

    // Edição NÃO-destrutiva: pré-carrega os valores atuais (default "geral" / vazio).
    QSettings settings;
    const QString espAtual = settings.value(SK::kEspecialidadeMedica, "geral").toString();
    const int idx = comboEspecialidade_->findData(espAtual, Qt::UserRole);
    comboEspecialidade_->setCurrentIndex(idx >= 0 ? idx : 0);

    // R0c: o nome do médico é PII de sessão clínica. Ler do valor CIFRADO
    // (kDoctorNomeMedicoEnc); fallback à chave plaintext legada apenas se não houver
    // cifrado. Espelha exatamente a leitura do DoctorLock (ID-148).
    QString nomeLido;
    const QString enc = settings.value(SK::kDoctorNomeMedicoEnc).toString();
    if (!enc.isEmpty()) {
        QString chave = ChaveMestra::doProcesso(); // ID-169: keystore do SO
        if (!chave.isEmpty()) {
            Criptografia c;
            // ID-231: borda QString→SecureString para a chave; zerar a QString origem.
            QByteArray chaveUtf8 = chave.toUtf8();
            c.setChaveMestre(
                SecureString(chaveUtf8.constData(), static_cast<size_t>(chaveUtf8.size())));
            if (!chaveUtf8.isEmpty())
                OPENSSL_cleanse(chaveUtf8.data(), static_cast<size_t>(chaveUtf8.size()));
            OPENSSL_cleanse(chave.data(), static_cast<size_t>(chave.size()) * sizeof(QChar));
            auto dec = c.descriptografarTexto(QByteArray::fromBase64(enc.toLatin1()));
            if (dec && !dec->empty())
                nomeLido = QString::fromUtf8(dec->data(), static_cast<int>(dec->size()));
        }
    } else {
        nomeLido = settings.value(SK::kDoctorNomeMedico).toString();
    }
    editNomeMedico_->setText(nomeLido);
}

bool PaginaIdentificacao::validatePage() {
    QSettings settings;
    // Chave lowercase do UserRole — nunca o currentText() decorado/acentuado.
    const QString chaveEsp = comboEspecialidade_->currentData(Qt::UserRole).toString();
    settings.setValue(SK::kEspecialidadeMedica,
                      chaveEsp.isEmpty() ? QStringLiteral("geral") : chaveEsp);

    // R0c: persistir o nome do médico CIFRADO (AES-256-GCM, chave do keystore do SO)
    // e NUNCA em plaintext no QSettings — ~/.config sincroniza p/ nuvem (IDrive) e o
    // nome é PII de sessão clínica. Espelha o DoctorLock (ID-148/237/118).
    const QString nome = editNomeMedico_->text().trimmed();
    QString chave = ChaveMestra::doProcesso(); // ID-169: keystore do SO
    if (!chave.isEmpty()) {
        Criptografia c;
        // ID-231: borda QString→SecureString para a chave; zerar a QString origem.
        QByteArray chaveUtf8 = chave.toUtf8();
        c.setChaveMestre(
            SecureString(chaveUtf8.constData(), static_cast<size_t>(chaveUtf8.size())));
        if (!chaveUtf8.isEmpty())
            OPENSSL_cleanse(chaveUtf8.data(), static_cast<size_t>(chaveUtf8.size()));
        OPENSSL_cleanse(chave.data(), static_cast<size_t>(chave.size()) * sizeof(QChar));
        auto encBytes = c.criptografarTexto(nome);
        // ID-237/118: só gravar cifrado E apagar o plaintext legado APÓS confirmar que
        // a cifra deu certo; senão gravaria vazio e removeria o legado = perde o nome.
        if (encBytes) {
            settings.setValue(SK::kDoctorNomeMedicoEnc, QString::fromLatin1(encBytes->toBase64()));
            settings.remove(SK::kDoctorNomeMedico); // apaga plaintext legado
        } else {
            qWarning() << "PaginaIdentificacao: cifra do nome do médico falhou — "
                          "mantendo estado anterior";
        }
    } else {
        // Edge: keyring indisponível — fallback plaintext (mesmo comportamento degradado
        // do DoctorLock; sem chave não há como cifrar).
        settings.setValue(SK::kDoctorNomeMedico, nome);
    }
    return true;
}

// ── ModelDownloadPage (base) ────────────────────────────────────────────────────

ModelDownloadPage::ModelDownloadPage(IDownloadModelos* download, QWidget* parent)
    : QWizardPage(parent), download_(download) {}

void ModelDownloadPage::montarWidgetsComuns(QVBoxLayout* layout) {
    btnDownload_ = new QPushButton(textoBotaoDownload(), this);
    layout->addWidget(btnDownload_);

    barraProgresso_ = new QProgressBar(this);
    barraProgresso_->setRange(0, 100);
    barraProgresso_->setValue(0);
    barraProgresso_->hide();
    layout->addWidget(barraProgresso_);

    labelStatus_ = new QLabel("", this);
    labelStatus_->setObjectName("labelStatus");
    // ID-287 Bug D: mensagens de erro longas (URL 404) sem wrap esticavam a janela.
    labelStatus_->setWordWrap(true);
    layout->addWidget(labelStatus_);

    // URL customizada
    checkUrlCustom_ = new QCheckBox("Usar URL/FTP customizada", this);
    layout->addWidget(checkUrlCustom_);

    frameUrlCustom_ = new QFrame(this);
    frameUrlCustom_->setVisible(false);
    auto* layoutCustom = new QVBoxLayout(frameUrlCustom_);

    auto* labelDisclaimer = new QLabel(
        "⚠️ <b>Aviso de Responsabilidade:</b><br>"
        "Modelos de fontes externas não são verificados pelo sistema. "
        "Ao usar uma URL customizada, você assume total responsabilidade pela integridade "
        "e segurança do arquivo baixado.",
        this);
    labelDisclaimer->setStyleSheet("color: #d9534f; font-size: 11px;");
    labelDisclaimer->setWordWrap(true);
    layoutCustom->addWidget(labelDisclaimer);

    editUrlCustom_ = new QLineEdit(this);
    editUrlCustom_->setPlaceholderText("https://... ou ftp://...");
    layoutCustom->addWidget(editUrlCustom_);
    frameUrlCustom_->setLayout(layoutCustom);
    layout->addWidget(frameUrlCustom_);

    layout->addStretch();

    connect(btnDownload_, &QPushButton::clicked, this, &ModelDownloadPage::iniciarDownload);
    connect(checkUrlCustom_, &QCheckBox::toggled, this, &ModelDownloadPage::aoMarcarUrlCustomizada);

    // Sinais de download — consumidos da porta IDownloadModelos (DIP).
    // download_ pode ser nullptr em testes que só inspecionam widgets.
    if (download_ != nullptr) {
        connect(download_, &IDownloadModelos::downloadProgresso, this,
                &ModelDownloadPage::atualizarProgresso);
        connect(download_, &IDownloadModelos::downloadConcluido, this,
                &ModelDownloadPage::downloadConcluido);
        connect(download_, &IDownloadModelos::downloadErro, this, &ModelDownloadPage::downloadErro);
    }
}

bool ModelDownloadPage::isComplete() const {
    return baixado_;
}

bool ModelDownloadPage::validatePage() {
    return baixado_;
}

void ModelDownloadPage::initializePage() {
    QWizardPage::initializePage();
    reavaliarPresenca();
}

void ModelDownloadPage::reavaliarPresenca() {
    // ID-289: a porta responde por presença em disco (consulta LEVE, sem hash). Se o
    // modelo selecionado já existe, marca baixado_ e libera o Próximo sem download;
    // se trocaram para um modelo ausente, desmarca (não avançar sem o modelo certo).
    if (download_ == nullptr)
        return;
    const QString modelo = modeloAlvo();
    const bool presente = !modelo.isEmpty() && download_->modeloPresente(modelo);
    baixado_ = presente;
    if (barraProgresso_ != nullptr)
        barraProgresso_->hide();
    if (btnDownload_ != nullptr) {
        btnDownload_->setText(presente ? "Baixar novamente" : textoBotaoDownload());
    }
    if (labelStatus_ != nullptr) {
        labelStatus_->setText(presente ? "Modelo já baixado ✅" : QString());
    }
    emit completeChanged();
}

void ModelDownloadPage::definirStatus(const QString& texto) {
    labelStatus_->setText(texto);
}

void ModelDownloadPage::marcarBaixado() {
    baixado_ = true;
    emit completeChanged();
}

void ModelDownloadPage::aoMarcarUrlCustomizada(bool marcado) {
    frameUrlCustom_->setVisible(marcado);
}

void ModelDownloadPage::iniciarDownload() {
    if (download_ == nullptr)
        return;

    const QString modelo = modeloAlvo();
    if (modelo.isEmpty())
        return;

    // ID-118c: baixarModelo* retorna std::expected<void, ErroModelo>.
    std::expected<void, ErroModelo> r;
    if (checkUrlCustom_->isChecked()) {
        QString url = editUrlCustom_->text().trimmed();
        if (url.isEmpty()) {
            labelStatus_->setText("Erro: URL vazia");
            return;
        }
        r = download_->baixarModeloDeUrl(modelo, url);
    } else {
        r = download_->baixarModelo(modelo);
    }

    if (!r) {
        // Mensagem clara por causa de falha de início (downloadErro também é emitido).
        QString motivo;
        switch (r.error()) {
        case ErroModelo::ModeloDesconhecido:
            motivo = "modelo desconhecido";
            break;
        case ErroModelo::UrlInvalida:
            motivo = "URL inválida";
            break;
        case ErroModelo::NomeDestinoInvalido:
            motivo = "nome de destino inválido (path traversal bloqueado)";
            break;
        case ErroModelo::JaEmAndamento:
            motivo = "download já em andamento";
            break;
        case ErroModelo::IoFalhou:
            motivo = "falha de I/O";
            break;
        }
        labelStatus_->setText("Erro ao iniciar download: " + motivo);
    }

    const bool sucesso = r.has_value();
    if (sucesso) {
        btnDownload_->setEnabled(false);
        checkUrlCustom_->setEnabled(false);
        editUrlCustom_->setEnabled(false);
        aoIniciarDownload();
        barraProgresso_->show();
        labelStatus_->setText("Iniciando download...");
    }
}

void ModelDownloadPage::atualizarProgresso(const QString& nome, float percentual) {
    if (!interessaNoDownload(nome))
        return;
    barraProgresso_->setValue(static_cast<int>(percentual * 100));
    labelStatus_->setText(QString("Baixando: %1%").arg(static_cast<int>(percentual * 100)));
}

void ModelDownloadPage::downloadConcluido(const QString& nome) {
    if (!interessaNoDownload(nome))
        return;
    barraProgresso_->setValue(100);
    aoConcluir(nome);
    marcarBaixado();
}

void ModelDownloadPage::downloadErro(const QString& nome, const QString& erro) {
    if (!interessaNoDownload(nome))
        return;
    btnDownload_->setEnabled(true);
    aoFalharDownload();
    // ID-287 Bug C: num 404 o progresso chega a 100% (baixa a resposta de erro);
    // resetar e esconder a barra evita o "100% que parece sucesso".
    barraProgresso_->reset();
    barraProgresso_->hide();
    labelStatus_->setText(QString("Erro ao baixar %1: %2").arg(nome, erro));
}

// ── ModelPage ─────────────────────────────────────────────────────────────────

// Tabela VRAM mínima por modelo (em MB)
static const QMap<QString, qint64> VRAM_WHISPER_MB = {
    {"tiny", 1024},    // ~39 MB
    {"base", 2048},    // ~140 MB
    {"small", 3072},   // ~461 MB
    {"medium", 5120},  // ~1.5 GB
    {"large-v3", 6144} // ~2.9 GB
};

ModelPage::ModelPage(IDownloadModelos* download, QWidget* parent)
    : ModelDownloadPage(download, parent) {
    setTitle("Modelos de Inteligência Artificial");
    setSubTitle("Escolha o engine de transcrição (STT) e o modelo para converter voz em texto.");

    // Catálogo completo dos engines (engines.json). Carregado 1x: estático e sem
    // estado, funciona mesmo sem porta injetada (testes de widget puro). Se nulo
    // (nenhuma fonte válida), os helpers degradam para combo/lista vazios.
    catalogo_ = GerenciadorModelos::carregarCatalogo();

    auto* layout = new QVBoxLayout(this);
    montarConteudoEspecifico(layout);
    montarWidgetsComuns(layout);

    // ID-289: trocar o modelo selecionado reavalia a presença em disco (marca/
    // desmarca baixado_). A seleção inicial é tratada por initializePage.
    if (listaModelos_ != nullptr) {
        connect(listaModelos_, &QListWidget::currentItemChanged, this,
                [this](QListWidgetItem*, QListWidgetItem*) { reavaliarPresenca(); });
    }
}

void ModelPage::montarConteudoEspecifico(QVBoxLayout* layout) {
    layout->addWidget(new QLabel("Engine de transcrição:", this));

    // Combo de engines: TODOS os engines do catálogo aparecem (D3); os não
    // instalados ficam desabilitados. objectName explícito para os testes.
    comboEngines_ = new QComboBox(this);
    comboEngines_->setObjectName("comboEngines");
    comboEngines_->setAccessibleName("Engine de transcrição de voz");
    layout->addWidget(comboEngines_);

    layout->addWidget(new QLabel("Modelo:", this));

    // Lista de modelos com tags de compatibilidade dinâmica do engine selecionado.
    listaModelos_ = new QListWidget(this);
    listaModelos_->setAccessibleName("Modelos disponíveis para o engine selecionado");
    layout->addWidget(listaModelos_);

    popularEngines();

    // Conectado após popularEngines() para não disparar durante a montagem inicial
    // (popularEngines já chama popularModelosDoEngine para o engine pré-selecionado).
    connect(comboEngines_, qOverload<int>(&QComboBox::currentIndexChanged), this,
            &ModelPage::aoTrocarEngine);
}

void ModelPage::popularEngines() {
    const QJsonArray engines = catalogo_.object().value(QStringLiteral("engines")).toArray();

    // Fallback: catálogo nulo → adiciona "whisper" como entrada e popula modelos.
    if (catalogo_.isNull()) {
        comboEngines_->addItem("Whisper.cpp");
        comboEngines_->setItemData(0, QLatin1String(SeletorEngine::kEngineWhisper), Qt::UserRole);
        comboEngines_->setCurrentIndex(0);
        popularModelosDoEngine(QLatin1String(SeletorEngine::kEngineWhisper));
        return;
    }

    int primeiroInstalado = -1;
    for (const QJsonValue& v : engines) {
        const QJsonObject eng = v.toObject();
        const QString id = eng.value(QStringLiteral("id")).toString();
        const QString displayName = eng.value(QStringLiteral("displayName")).toString(id);
        const bool instalado = eng.value(QStringLiteral("installed")).toBool();

        const QString rotulo = instalado ? displayName : displayName + " (não instalado)";
        comboEngines_->addItem(rotulo);

        const int idx = comboEngines_->count() - 1;
        // UserRole guarda o id puro do engine (whisper, vosk, …) — independente do
        // rótulo localizado; é o que popularModelosDoEngine/QSettings consomem.
        comboEngines_->setItemData(idx, id, Qt::UserRole);

        if (!instalado) {
            // D3: engine não instalado fica desabilitado (cinza, não selecionável).
            // ItemIsSelectable removido + cor de texto desabilitada via UserRole-1.
            auto* model = qobject_cast<QStandardItemModel*>(comboEngines_->model());
            if (model != nullptr) {
                QStandardItem* item = model->item(idx);
                if (item != nullptr) {
                    item->setFlags(item->flags() & ~Qt::ItemIsEnabled);
                    item->setData(
                        comboEngines_->palette().color(QPalette::Disabled, QPalette::Text),
                        Qt::ForegroundRole);
                }
            }
        } else if (primeiroInstalado < 0) {
            primeiroInstalado = idx;
        }
    }

    // Seleciona o primeiro engine instalado; dispara o povoamento da lista de
    // modelos. setCurrentIndex aqui ocorre ANTES do connect (no chamador), então
    // chamamos popularModelosDoEngine explicitamente para o estado inicial.
    if (primeiroInstalado >= 0) {
        comboEngines_->setCurrentIndex(primeiroInstalado);
        const QString idEngine =
            comboEngines_->itemData(primeiroInstalado, Qt::UserRole).toString();
        popularModelosDoEngine(idEngine);
    }
}

void ModelPage::aoTrocarEngine(int index) {
    if (index < 0)
        return;
    const QString idEngine = comboEngines_->itemData(index, Qt::UserRole).toString();
    popularModelosDoEngine(idEngine);
}

void ModelPage::popularModelosDoEngine(const QString& idEngine) {
    listaModelos_->clear();
    if (idEngine.isEmpty())
        return;

    // Fallback: catálogo indisponível (resource stripping em testes, ou arquivo ausente).
    if (catalogo_.isNull()) {
        // Tenta via porta de download se disponível.
        QStringList modelos = download_
                                  ? download_->listarModelosDisponiveis()
                                  : QStringList{"tiny", "base", "small", "medium", "large-v3"};
        static const QMap<QString, QString> tagsFallback = {{"tiny", "[CPU ✅]"},
                                                            {"base", "[CPU ✅]"},
                                                            {"small", "[CPU ✅]"},
                                                            {"medium", "[CPU ⚠️ Lento]"},
                                                            {"large-v3", "[GPU ✅]"}};
        for (const QString& m : modelos) {
            if (m == "diarizacao")
                continue; // ID-288/F5: modelo de voz é página separada
            const QString tag = tagsFallback.value(m, "[CPU]");
            const bool recomendado = (m == "small");
            const QString texto =
                recomendado ? ("★ Recomendado: " + m + " " + tag) : (m + " " + tag);
            auto* item = new QListWidgetItem(texto, listaModelos_);
            item->setData(Qt::UserRole, m);
        }
        return;
    }

    // Localiza o engine no catálogo e extrai a lista de modelos + piso de VRAM.
    const QJsonArray engines = catalogo_.object().value(QStringLiteral("engines")).toArray();
    QJsonArray modelosJson;
    qint64 vramMinEngineMb = 0; // piso de VRAM declarado pelo engine (0 = sem piso)
    for (const QJsonValue& v : engines) {
        const QJsonObject eng = v.toObject();
        if (eng.value(QStringLiteral("id")).toString() == idEngine) {
            modelosJson = eng.value(QStringLiteral("models")).toArray();
            vramMinEngineMb = eng.value(QStringLiteral("vramMinMB")).toInteger();
            break;
        }
    }

    if (modelosJson.isEmpty()) {
        // Engine sem modelos declarados (ex.: parakeet/qwen3 no catálogo atual):
        // só URL customizada serve. Sinaliza ao usuário sem travar a página.
        auto* aviso = new QListWidgetItem(
            "Nenhum modelo pré-listado para este engine — use URL customizada abaixo.");
        aviso->setFlags(aviso->flags() & ~Qt::ItemIsSelectable);
        listaModelos_->addItem(aviso);
        return;
    }

    // Detecta VRAM/RAM disponível para recomendações dinâmicas.
    DetectorGPU gpu;
    const qint64 vramMb = gpu.getVramDisponivel();
    const qint64 ramMb = gpu.getRamDisponivel();
    const bool temGpu = gpu.temSuporteGpu();
    qDebug() << "ModelPage: engine =" << idEngine << "VRAM =" << vramMb << "MB, RAM =" << ramMb
             << "MB";

    QString modeloRecomendado;
    int maiorQualidadeCompativel = -1;

    for (const QJsonValue& mv : modelosJson) {
        const QJsonObject mod = mv.toObject();
        const QString modelo = mod.value(QStringLiteral("id")).toString();
        if (modelo.isEmpty() || modelo == "diarizacao")
            continue; // ID-288/F5: diarização é página separada

        // VRAM requerida (para o ramo CPU): tabela Whisper conhecida ou estimativa
        // por tamanho do arquivo (sizeMB do catálogo) para engines novos. Fallback
        // 2048 MB. O piso de VRAM do engine (vramMinMB) prevalece quando maior
        // (ex.: qwen3 ≥4 GB).
        qint64 vramRequerida = VRAM_WHISPER_MB.value(modelo, 0);
        const qint64 sizeMb = mod.value(QStringLiteral("sizeMB")).toInteger();
        if (vramRequerida == 0)
            vramRequerida = (sizeMb > 0) ? sizeMb * 2 : 2048;
        vramRequerida = std::max(vramRequerida, vramMinEngineMb);

        // ID-306/ID-135: a marcação [GPU ✅] usa a REGRA CANÔNICA do backend
        // (avaliarModeloNaGpu = tamanho do modelo + OVERHEAD_INFERENCIA_MB ≤ VRAM),
        // a MESMA do gate pré-gravação — para o Wizard não recomendar large-v3 em
        // GPU quando o gate depois recusaria. Usa o sizeMB do catálogo como
        // modelo_mb; sem ele, cai na estimativa (vramRequerida) já calculada.
        const int modeloMbEstimado =
            (sizeMb > 0) ? static_cast<int>(sizeMb) : static_cast<int>(vramRequerida / 2);
        const bool cabeNaGpu = temGpu && MotorWhisper::avaliarModeloNaGpu(
                                             modeloMbEstimado, static_cast<int>(vramMb)) ==
                                             MotorWhisper::AjusteModelo::GpuOk;

        bool compativel = false;
        QString tag;
        if (cabeNaGpu) {
            tag = "[GPU ✅]";
            compativel = true;
        } else if (ramMb >= vramRequerida * 2) {
            tag = "[CPU ✅]";
            compativel = true;
        } else if (ramMb >= vramRequerida) {
            tag = "[CPU ⚠️ Lento]";
            compativel = true;
        } else {
            tag = "[Lento ⚠️]";
        }

        // UserRole = fonte-da-verdade do ID puro (igual fallback e combo de engines).
        // O texto do item é decorado (tag, "★ Recomendado") e NÃO deve ser parseado.
        auto* itemModelo = new QListWidgetItem(QString("%1 %2").arg(modelo, tag), listaModelos_);
        itemModelo->setData(Qt::UserRole, modelo);

        // Recomendado = melhor qualidade compatível. Ordem por posição no catálogo
        // (modelos vêm do menor/mais rápido ao maior/melhor WER).
        if (compativel) {
            const int qIdx = listaModelos_->count();
            if (qIdx > maiorQualidadeCompativel) {
                maiorQualidadeCompativel = qIdx;
                modeloRecomendado = modelo;
            }
        }
    }

    // Marca recomendado e o pré-seleciona.
    if (!modeloRecomendado.isEmpty()) {
        for (int i = 0; i < listaModelos_->count(); ++i) {
            QListWidgetItem* item = listaModelos_->item(i);
            if (item->data(Qt::UserRole).toString() == modeloRecomendado) {
                item->setText("★ Recomendado: " + item->text());
                listaModelos_->setCurrentItem(item);
                break;
            }
        }
    } else if (listaModelos_->count() > 0) {
        // Nenhum compatível: ao menos seleciona o primeiro para permitir download.
        listaModelos_->setCurrentRow(0);
    }
}

QString ModelPage::textoBotaoDownload() const {
    return "Baixar Modelo Selecionado";
}

bool ModelPage::interessaNoDownload(const QString& nome) const {
    // O modelo de voz (diarização, id "diarizacao") pertence à EcapaPage; a
    // ModelPage o ignora (ID-288/F5).
    return nome != QStringLiteral("diarizacao");
}

QString ModelPage::modeloAlvo() const {
    auto* item = listaModelos_->currentItem();
    if (item == nullptr)
        return {};

    // Itens informativos (sem modelo real) não são selecionáveis — guarda extra.
    if (!(item->flags() & Qt::ItemIsSelectable))
        return {};

    // ID-286: o ID puro vive em Qt::UserRole (setado ao popular a lista). NUNCA
    // parsear o text() — é rótulo decorado ("★ Recomendado: large-v3 [CPU ✅]") e
    // o parsing por índice de palavra devolvia o separador → "Modelo desconhecido".
    return item->data(Qt::UserRole).toString();
}

void ModelPage::aoIniciarDownload() {
    listaModelos_->setEnabled(false);
}

void ModelPage::aoFalharDownload() {
    listaModelos_->setEnabled(true);
}

void ModelPage::aoConcluir(const QString& nome) {
    labelStatus_->setText(QString("Modelo %1 pronto! ✅").arg(nome));

    QSettings settings;
    settings.setValue(SK::kAiModeloPadrao, nome);

    // Persiste também o engine escolhido (id puro do UserRole, não o rótulo). Default
    // "whisper" se o combo estiver vazio (catálogo nulo em teste de widget puro).
    if (comboEngines_ != nullptr && comboEngines_->currentIndex() >= 0) {
        const QString idEngine = comboEngines_->currentData(Qt::UserRole).toString();
        if (!idEngine.isEmpty()) {
            settings.setValue(SK::kAiEngine, idEngine);
        }
    }
}

// ── EcapaPage ─────────────────────────────────────────────────────────────────

EcapaPage::EcapaPage(IDownloadModelos* download, QWidget* parent)
    : ModelDownloadPage(download, parent) {
    setTitle("Identificação de Falantes (Diarização)");
    setSubTitle("Modelo ECAPA-TDNN para distinguir quem está falando em cada momento.");

    auto* layout = new QVBoxLayout(this);
    montarConteudoEspecifico(layout);
    montarWidgetsComuns(layout);

    // ID-287: saída opcional. A diarização não pode prender o usuário no wizard
    // obrigatório do 1º uso (a transcrição funciona sem ela). Botão secundário,
    // no rodapé (após o addStretch de montarWidgetsComuns).
    auto* btnPular = new QPushButton("Pular (configurar depois)", this);
    btnPular->setObjectName("btnPular");
    layout->addWidget(btnPular);
    connect(btnPular, &QPushButton::clicked, this, &EcapaPage::pular);
}

void EcapaPage::montarConteudoEspecifico(QVBoxLayout* layout) {
    // Informação
    auto* infoLabel =
        new QLabel("Este modelo identifica diferentes falantes numa consulta, permitindo "
                   "distinguir o médico de um ou mais pacientes.\n\n"
                   "<b>Requisitos de memória:</b> ~512 MB de RAM",
                   this);
    infoLabel->setWordWrap(true);
    layout->addWidget(infoLabel);

    // Badge de compatibilidade dinâmica
    DetectorGPU gpu;
    qint64 ramMb = gpu.getRamDisponivel();
    auto* compatLabel = new QLabel(this);
    if (ramMb >= 1024) {
        compatLabel->setText("✅ <b>Compatível</b> — Sua máquina tem RAM suficiente.");
        compatLabel->setStyleSheet("color: #5cb85c; font-weight: bold;");
    } else {
        compatLabel->setText("⚠️ <b>RAM baixa</b> — O desempenho pode ser lento.");
        compatLabel->setStyleSheet("color: #f0ad4e; font-weight: bold;");
    }
    layout->addWidget(compatLabel);
}

QString EcapaPage::textoBotaoDownload() const {
    return "Baixar Modelo de Voz";
}

QString EcapaPage::modeloAlvo() const {
    // ID-288/F5: id do modelo de diarização renomeado "ecapa-tdnn" → "diarizacao".
    return "diarizacao";
}

bool EcapaPage::interessaNoDownload(const QString& nome) const {
    return nome == "diarizacao";
}

void EcapaPage::aoFalharDownload() {
    checkUrlCustom_->setEnabled(true);
    editUrlCustom_->setEnabled(true);
}

void EcapaPage::aoConcluir(const QString& /*nome*/) {
    labelStatus_->setText("Modelo pronto! ✅");

    QSettings settings;
    // ID-288/F5: grava o id do catálogo renomeado ("diarizacao"). A CHAVE
    // (kAiModeloEcapa = "ai/modelo_ecapa") permanece para compatibilidade.
    settings.setValue(SK::kAiModeloEcapa, "diarizacao");
}

void EcapaPage::pular() {
    // ID-287: diarização é opcional. Marca a etapa como vencida sem baixar e
    // destrava o wizard (completeChanged → o botão Próximo reavalia isComplete).
    pulado_ = true;
    labelStatus_->setText(
        "Diarização adiada. Dá pra baixar o modelo de voz depois, nas configurações.");
    emit completeChanged();
}

bool EcapaPage::isComplete() const {
    return baixado_ || pulado_;
}

bool EcapaPage::validatePage() {
    // Casa com isComplete: o Próximo só avança se houver modelo OU se foi pulado.
    return baixado_ || pulado_;
}

// ── FinishPage ────────────────────────────────────────────────────────────────

FinishPage::FinishPage(QWidget* parent) : QWizardPage(parent) {
    setTitle("Configuração Concluída");

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(
        new QLabel("Tudo pronto! O sistema foi configurado com sucesso.\n\n"
                   "Agora você pode começar a usar o Transcritor Médico para suas consultas."));
    // Nota: settings são salvos pelo SetupWizard::salvarPreferencia() ao aceitar,
    // não aqui — evita salvar quando o usuário cancela após ver esta página.
}
