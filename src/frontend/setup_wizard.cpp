#include "frontend/setup_wizard.hpp"
#include "backend/capturador_audio.hpp"
#include "backend/gerenciador_modelos.hpp"
#include "middleware/detector_gpu.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QCheckBox>
#include <QComboBox>
#include <QListWidget>
#include <QProgressBar>
#include <QPushButton>
#include <QLineEdit>
#include <QFrame>
#include <QSettings>
#include <QDir>
#include <QDebug>
#include <QMap>

/**
 * @file setup_wizard.cpp
 * @brief Implementação do SetupWizard — ID 20.
 *
 * Lógica "mostrar ao iniciar":
 *   - Chave: "geral/exibir_wizard_ao_iniciar" (padrão: true)
 *   - Checkbox na WelcomePage, marcado por padrão
 *   - Preferência salva SOMENTE ao aceitar (Finish), nunca ao cancelar
 */

// ── SetupWizard ───────────────────────────────────────────────────────────────

struct SetupWizard::Impl {};

SetupWizard::SetupWizard(QWidget* parent)
    : QWizard(parent)
    , pimpl_(std::make_unique<Impl>())
{
    setPage(0, new WelcomePage(this));
    setPage(1, new AudioPage(this));
    setPage(2, new ModelPage(this));
    setPage(3, new EcapaPage(this));
    setPage(4, new FinishPage(this));

    setWindowTitle("Assistente de Configuração");
    setWizardStyle(QWizard::ModernStyle);
    resize(600, 450);

    // Salva preferência SOMENTE ao aceitar — nunca ao cancelar
    connect(this, &QWizard::accepted, this, &SetupWizard::salvarPreferencia);
}

SetupWizard::~SetupWizard() = default;

bool SetupWizard::deveExibir() {
    QSettings settings;
    return settings.value("geral/exibir_wizard_ao_iniciar", true).toBool();
}

void SetupWizard::salvarPreferencia() {
    // Lê o checkbox da WelcomePage (página 0)
    auto* welcome = qobject_cast<WelcomePage*>(page(0));
    bool mostrar = (welcome != nullptr) ? welcome->mostrarSempre() : true;

    QSettings settings;
    settings.setValue("geral/exibir_wizard_ao_iniciar", mostrar);
    qDebug() << "SetupWizard: preferência salva — exibir_ao_iniciar =" << mostrar;
}

// ── WelcomePage ───────────────────────────────────────────────────────────────

WelcomePage::WelcomePage(QWidget* parent)
    : QWizardPage(parent)
{
    setTitle("Bem-vindo ao Transcritor Médico");

    auto* layout = new QVBoxLayout(this);

    auto* label = new QLabel(
        "Este assistente irá guiar você na configuração inicial do sistema.<br><br>"
        "<b>Privacidade e LGPD:</b><br>"
        "O Transcritor Médico opera de forma 100% local e offline.<br>"
        "Nenhum dado de áudio ou transcrição é enviado para a nuvem.<br>"
        "Tudo é processado e armazenado exclusivamente neste computador."
    );
    label->setTextFormat(Qt::RichText);
    label->setWordWrap(true);
    layout->addWidget(label);

    layout->addStretch();

    // Checkbox "Exibir ao iniciar" — padrão: marcado (true)
    checkMostrar_ = new QCheckBox("Exibir este assistente ao iniciar o sistema", this);
    checkMostrar_->setChecked(true);
    layout->addWidget(checkMostrar_);
}

bool WelcomePage::mostrarSempre() const {
    return checkMostrar_ != nullptr && checkMostrar_->isChecked();
}

// ── AudioPage ─────────────────────────────────────────────────────────────────

AudioPage::AudioPage(QWidget* parent)
    : QWizardPage(parent)
{
    setTitle("Configuração de Áudio");
    setSubTitle("Selecione o microfone que será usado para a captura.");

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(new QLabel("Microfone:"));

    comboDispositivos_ = new QComboBox(this);
    comboDispositivos_->addItems(CapturadorAudio::listaDispositivos());
    layout->addWidget(comboDispositivos_);

    layout->addStretch();
}

bool AudioPage::validatePage() {
    QSettings settings;
    settings.setValue("audio/dispositivo_padrao", comboDispositivos_->currentText());
    return true;
}

// ── ModelPage ─────────────────────────────────────────────────────────────────

// Tabela VRAM mínima por modelo (em MB)
static const QMap<QString, qint64> VRAM_WHISPER_MB = {
    {"tiny",      1024},  // ~39 MB
    {"base",      2048},  // ~140 MB
    {"small",     3072},  // ~461 MB
    {"medium",    5120},  // ~1.5 GB
    {"large-v3",  6144}   // ~2.9 GB
};

ModelPage::ModelPage(QWidget* parent)
    : QWizardPage(parent)
    , gerenciador_(std::make_unique<GerenciadorModelos>(this))
{
    setTitle("Modelos de Inteligência Artificial");
    setSubTitle("O sistema precisa de um modelo Whisper para converter voz em texto.");

    auto* layout = new QVBoxLayout(this);

    // Detecta VRAM/RAM disponível para recomendações dinâmicas
    DetectorGPU gpu;
    qint64 vramMb = gpu.getVramDisponivel();
    qint64 ramMb = gpu.getRamDisponivel();
    qDebug() << "ModelPage: VRAM =" << vramMb << "MB, RAM =" << ramMb << "MB";

    // Monta lista de modelos com tags de compatibilidade dinâmica
    listaModelos_ = new QListWidget(this);
    QString modeloRecomendado = "base";  // padrão
    int maiorQualidadeCompativel = -1;

    for (const auto& modelo : GerenciadorModelos::listarModelosDisponiveis()) {
        if (modelo == "ecapa-tdnn") continue;  // ECAPA é em página separada

        qint64 vramRequerida = VRAM_WHISPER_MB.value(modelo, 2048);
        bool temGpu = gpu.temSuporteGpu();
        bool compativel = false;
        QString tag;

        if (temGpu && vramMb >= vramRequerida) {
            // GPU com VRAM suficiente
            tag = "[GPU ✅]";
            compativel = true;
        } else if (!temGpu && ramMb >= vramRequerida * 2) {
            // CPU com RAM suficiente (double)
            tag = "[CPU ✅]";
            compativel = true;
        } else if (!temGpu && ramMb >= vramRequerida) {
            // CPU com RAM borderline
            tag = "[CPU ⚠️ Lento]";
            compativel = true;
        } else {
            // Incompatível
            tag = "[Lento ⚠️]";
        }

        QString display = QString("%1 %2").arg(modelo, tag);
        listaModelos_->addItem(display);

        // Encontra modelo compatível de melhor qualidade
        if (compativel) {
            const int qualities[] = {0, 1, 2, 3, 4}; // tiny, base, small, medium, large-v3
            int qIdx = (modelo == "tiny") ? 0 : (modelo == "base") ? 1 : (modelo == "small") ? 2 : (modelo == "medium") ? 3 : 4;
            if (qIdx > maiorQualidadeCompativel) {
                maiorQualidadeCompativel = qIdx;
                modeloRecomendado = modelo;
            }
        }
    }

    // Marca recomendado (melhor qualidade compatível)
    for (int i = 0; i < listaModelos_->count(); ++i) {
        auto item = listaModelos_->item(i);
        QString texto = item->text();
        if (texto.startsWith(modeloRecomendado)) {
            item->setText("★ Recomendado — " + texto);
            listaModelos_->setCurrentItem(item);
            break;
        }
    }

    layout->addWidget(listaModelos_);

    btnDownload_ = new QPushButton("Baixar Modelo Selecionado", this);
    layout->addWidget(btnDownload_);

    barraProgresso_ = new QProgressBar(this);
    barraProgresso_->setRange(0, 100);
    barraProgresso_->setValue(0);
    barraProgresso_->hide();
    layout->addWidget(barraProgresso_);

    labelStatus_ = new QLabel("", this);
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

    // Sinais
    connect(btnDownload_, &QPushButton::clicked, this, &ModelPage::iniciarDownload);
    connect(checkUrlCustom_, &QCheckBox::toggled, this, &ModelPage::aoMarcarUrlCustomizada);
    connect(gerenciador_.get(), &GerenciadorModelos::downloadProgresso, this, &ModelPage::atualizarProgresso);
    connect(gerenciador_.get(), &GerenciadorModelos::downloadConcluido, this, &ModelPage::downloadConcluido);
    connect(gerenciador_.get(), &GerenciadorModelos::downloadErro, this, &ModelPage::downloadErro);
}

bool ModelPage::isComplete() const {
    return baixado_;
}

void ModelPage::aoMarcarUrlCustomizada(bool marcado) {
    frameUrlCustom_->setVisible(marcado);
}

void ModelPage::iniciarDownload() {
    QString itemTexto = listaModelos_->currentItem()->text();

    // Extrai nome do modelo (remove tags, recomendação, etc.)
    QString modelo = itemTexto.split(" ").first();
    if (modelo == "★") {
        modelo = itemTexto.split(" ")[2];  // "★ Recomendado — tiny [GPU ✅]"
    }

    bool sucesso = false;
    if (checkUrlCustom_->isChecked()) {
        QString url = editUrlCustom_->text().trimmed();
        if (url.isEmpty()) {
            labelStatus_->setText("Erro: URL vazia");
            return;
        }
        sucesso = gerenciador_->baixarModeloDeUrl(modelo, url);
    } else {
        sucesso = gerenciador_->baixarModelo(modelo);
    }

    if (sucesso) {
        btnDownload_->setEnabled(false);
        listaModelos_->setEnabled(false);
        checkUrlCustom_->setEnabled(false);
        editUrlCustom_->setEnabled(false);
        barraProgresso_->show();
        labelStatus_->setText("Iniciando download...");
    }
}

void ModelPage::atualizarProgresso(const QString& nome, float percentual) {
    Q_UNUSED(nome);
    barraProgresso_->setValue(static_cast<int>(percentual * 100));
    labelStatus_->setText(QString("Baixando: %1%").arg(static_cast<int>(percentual * 100)));
}

void ModelPage::downloadConcluido(const QString& nome) {
    baixado_ = true;
    labelStatus_->setText(QString("Modelo %1 pronto! ✅").arg(nome));
    barraProgresso_->setValue(100);

    QSettings settings;
    settings.setValue("ai/modelo_padrao", nome);

    emit completeChanged();
}

void ModelPage::downloadErro(const QString& nome, const QString& erro) {
    btnDownload_->setEnabled(true);
    listaModelos_->setEnabled(true);
    labelStatus_->setText(QString("Erro ao baixar %1: %2").arg(nome, erro));
}

bool ModelPage::validatePage() {
    return baixado_;
}

// ── EcapaPage ─────────────────────────────────────────────────────────────────

EcapaPage::EcapaPage(QWidget* parent)
    : QWizardPage(parent)
    , gerenciador_(std::make_unique<GerenciadorModelos>(this))
{
    setTitle("Identificação de Falantes (Diarização)");
    setSubTitle("Modelo ECAPA-TDNN para distinguir quem está falando em cada momento.");

    auto* layout = new QVBoxLayout(this);

    // Informação
    auto* infoLabel = new QLabel(
        "Este modelo identifica diferentes falantes numa consulta, permitindo "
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

    // Download button
    btnDownload_ = new QPushButton("Baixar Modelo de Voz", this);
    layout->addWidget(btnDownload_);

    // Progress bar
    barraProgresso_ = new QProgressBar(this);
    barraProgresso_->setRange(0, 100);
    barraProgresso_->setValue(0);
    barraProgresso_->hide();
    layout->addWidget(barraProgresso_);

    // Status label
    labelStatus_ = new QLabel("", this);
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

    // Sinais
    connect(btnDownload_, &QPushButton::clicked, this, &EcapaPage::iniciarDownload);
    connect(checkUrlCustom_, &QCheckBox::toggled, this, &EcapaPage::aoMarcarUrlCustomizada);
    connect(gerenciador_.get(), &GerenciadorModelos::downloadProgresso, this, &EcapaPage::atualizarProgresso);
    connect(gerenciador_.get(), &GerenciadorModelos::downloadConcluido, this, &EcapaPage::downloadConcluido);
    connect(gerenciador_.get(), &GerenciadorModelos::downloadErro, this, &EcapaPage::downloadErro);
}

bool EcapaPage::isComplete() const {
    return baixado_;
}

void EcapaPage::aoMarcarUrlCustomizada(bool marcado) {
    frameUrlCustom_->setVisible(marcado);
}

void EcapaPage::iniciarDownload() {
    bool sucesso = false;
    if (checkUrlCustom_->isChecked()) {
        QString url = editUrlCustom_->text().trimmed();
        if (url.isEmpty()) {
            labelStatus_->setText("Erro: URL vazia");
            return;
        }
        sucesso = gerenciador_->baixarModeloDeUrl("ecapa-tdnn", url);
    } else {
        sucesso = gerenciador_->baixarModelo("ecapa-tdnn");
    }

    if (sucesso) {
        btnDownload_->setEnabled(false);
        checkUrlCustom_->setEnabled(false);
        editUrlCustom_->setEnabled(false);
        barraProgresso_->show();
        labelStatus_->setText("Iniciando download...");
    }
}

void EcapaPage::atualizarProgresso(const QString& nome, float percentual) {
    Q_UNUSED(nome);
    barraProgresso_->setValue(static_cast<int>(percentual * 100));
    labelStatus_->setText(QString("Baixando: %1%").arg(static_cast<int>(percentual * 100)));
}

void EcapaPage::downloadConcluido(const QString& nome) {
    if (nome != "ecapa-tdnn") return;  // Não é nosso download

    baixado_ = true;
    labelStatus_->setText("Modelo pronto! ✅");
    barraProgresso_->setValue(100);

    QSettings settings;
    settings.setValue("ai/modelo_ecapa", "ecapa-tdnn");

    emit completeChanged();
}

void EcapaPage::downloadErro(const QString& nome, const QString& erro) {
    if (nome != "ecapa-tdnn") return;

    btnDownload_->setEnabled(true);
    checkUrlCustom_->setEnabled(true);
    editUrlCustom_->setEnabled(true);
    labelStatus_->setText(QString("Erro: %1").arg(erro));
}

bool EcapaPage::validatePage() {
    return baixado_;
}

// ── FinishPage ────────────────────────────────────────────────────────────────

FinishPage::FinishPage(QWidget* parent)
    : QWizardPage(parent)
{
    setTitle("Configuração Concluída");

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(new QLabel(
        "Tudo pronto! O sistema foi configurado com sucesso.\n\n"
        "Agora você pode começar a usar o Transcritor Médico para suas consultas."
    ));
    // Nota: settings são salvos pelo SetupWizard::salvarPreferencia() ao aceitar,
    // não aqui — evita salvar quando o usuário cancela após ver esta página.
}
