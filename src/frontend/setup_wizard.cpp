#include "frontend/setup_wizard.hpp"
#include "backend/capturador_audio.hpp"
#include "backend/gerenciador_modelos.hpp"
#include <QVBoxLayout>
#include <QLabel>
#include <QCheckBox>
#include <QComboBox>
#include <QListWidget>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QDir>
#include <QDebug>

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
    setPage(3, new FinishPage(this));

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

ModelPage::ModelPage(QWidget* parent)
    : QWizardPage(parent)
    , gerenciador_(std::make_unique<GerenciadorModelos>(this))
{
    setTitle("Modelos de Inteligência Artificial");
    setSubTitle("O sistema precisa de um modelo Whisper para converter voz em texto.");

    auto* layout = new QVBoxLayout(this);

    listaModelos_ = new QListWidget(this);
    for (const auto& modelo : GerenciadorModelos::listarModelosDisponiveis()) {
        listaModelos_->addItem(modelo);
    }
    listaModelos_->setCurrentRow(0);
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

    connect(btnDownload_, &QPushButton::clicked, this, &ModelPage::iniciarDownload);
    connect(gerenciador_.get(), &GerenciadorModelos::downloadProgresso, this, &ModelPage::atualizarProgresso);
    connect(gerenciador_.get(), &GerenciadorModelos::downloadConcluido, this, &ModelPage::downloadConcluido);
    connect(gerenciador_.get(), &GerenciadorModelos::downloadErro, this, &ModelPage::downloadErro);
}

bool ModelPage::isComplete() const {
    return baixado_;
}

void ModelPage::iniciarDownload() {
    QString modelo = listaModelos_->currentItem()->text();
    if (gerenciador_->baixarModelo(modelo)) {
        btnDownload_->setEnabled(false);
        listaModelos_->setEnabled(false);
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
