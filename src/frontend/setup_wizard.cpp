#include "frontend/setup_wizard.hpp"
#include "utils/settings_keys.hpp"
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
    std::unique_ptr<GerenciadorModelos> gerenciador;  // dono só se download não injetado
    std::unique_ptr<CapturadorAudio> capturador;      // dono só se dispositivos não injetado
};

SetupWizard::SetupWizard(QWidget* parent,
                         IDispositivosAudio* dispositivos,
                         IDownloadModelos* download)
    : QWizard(parent)
    , pimpl_(std::make_unique<Impl>())
{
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
    setPage(2, new ModelPage(download, this));
    setPage(3, new EcapaPage(download, this));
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
    return settings.value(SK::kGeralExibirWizard, true).toBool();
}

void SetupWizard::salvarPreferencia() {
    // Lê o checkbox da WelcomePage (página 0)
    auto* welcome = qobject_cast<WelcomePage*>(page(0));
    bool mostrar = (welcome != nullptr) ? welcome->mostrarSempre() : true;

    QSettings settings;
    settings.setValue(SK::kGeralExibirWizard, mostrar);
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

AudioPage::AudioPage(IDispositivosAudio* dispositivos, QWidget* parent)
    : QWizardPage(parent)
    , dispositivos_(dispositivos)
{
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
    layout->addWidget(comboDispositivos_);

    layout->addStretch();
}

bool AudioPage::validatePage() {
    QSettings settings;
    settings.setValue(SK::kAudioDispositivoPadrao, comboDispositivos_->currentText());
    return true;
}

// ── ModelDownloadPage (base) ────────────────────────────────────────────────────

ModelDownloadPage::ModelDownloadPage(IDownloadModelos* download, QWidget* parent)
    : QWizardPage(parent)
    , download_(download)
{
}

void ModelDownloadPage::montarWidgetsComuns(QVBoxLayout* layout) {
    btnDownload_ = new QPushButton(textoBotaoDownload(), this);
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

    connect(btnDownload_, &QPushButton::clicked, this, &ModelDownloadPage::iniciarDownload);
    connect(checkUrlCustom_, &QCheckBox::toggled, this, &ModelDownloadPage::aoMarcarUrlCustomizada);

    // Sinais de download — consumidos da porta IDownloadModelos (DIP).
    // download_ pode ser nullptr em testes que só inspecionam widgets.
    if (download_ != nullptr) {
        connect(download_, &IDownloadModelos::downloadProgresso, this, &ModelDownloadPage::atualizarProgresso);
        connect(download_, &IDownloadModelos::downloadConcluido, this, &ModelDownloadPage::downloadConcluido);
        connect(download_, &IDownloadModelos::downloadErro, this, &ModelDownloadPage::downloadErro);
    }
}

bool ModelDownloadPage::isComplete() const {
    return baixado_;
}

bool ModelDownloadPage::validatePage() {
    return baixado_;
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
    if (download_ == nullptr) return;

    const QString modelo = modeloAlvo();
    if (modelo.isEmpty()) return;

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
            case ErroModelo::ModeloDesconhecido:  motivo = "modelo desconhecido"; break;
            case ErroModelo::UrlInvalida:         motivo = "URL inválida"; break;
            case ErroModelo::NomeDestinoInvalido: motivo = "nome de destino inválido (path traversal bloqueado)"; break;
            case ErroModelo::JaEmAndamento:       motivo = "download já em andamento"; break;
            case ErroModelo::IoFalhou:            motivo = "falha de I/O"; break;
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
    if (!interessaNoDownload(nome)) return;
    barraProgresso_->setValue(static_cast<int>(percentual * 100));
    labelStatus_->setText(QString("Baixando: %1%").arg(static_cast<int>(percentual * 100)));
}

void ModelDownloadPage::downloadConcluido(const QString& nome) {
    if (!interessaNoDownload(nome)) return;
    barraProgresso_->setValue(100);
    aoConcluir(nome);
    marcarBaixado();
}

void ModelDownloadPage::downloadErro(const QString& nome, const QString& erro) {
    if (!interessaNoDownload(nome)) return;
    btnDownload_->setEnabled(true);
    aoFalharDownload();
    labelStatus_->setText(QString("Erro ao baixar %1: %2").arg(nome, erro));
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

ModelPage::ModelPage(IDownloadModelos* download, QWidget* parent)
    : ModelDownloadPage(download, parent)
{
    setTitle("Modelos de Inteligência Artificial");
    setSubTitle("O sistema precisa de um modelo Whisper para converter voz em texto.");

    auto* layout = new QVBoxLayout(this);
    montarConteudoEspecifico(layout);
    montarWidgetsComuns(layout);
}

void ModelPage::montarConteudoEspecifico(QVBoxLayout* layout) {
    // Detecta VRAM/RAM disponível para recomendações dinâmicas
    DetectorGPU gpu;
    qint64 vramMb = gpu.getVramDisponivel();
    qint64 ramMb = gpu.getRamDisponivel();
    qDebug() << "ModelPage: VRAM =" << vramMb << "MB, RAM =" << ramMb << "MB";

    // Monta lista de modelos com tags de compatibilidade dinâmica
    listaModelos_ = new QListWidget(this);
    QString modeloRecomendado = "base";  // padrão
    int maiorQualidadeCompativel = -1;

    // ID-184: catálogo via porta IDownloadModelos (DIP). Caminho de produção usa a
    // porta injetada. Fallback ao catálogo estático SÓ quando nenhuma porta foi
    // injetada (testes de widget puro que constroem `ModelPage page;`) — confina o
    // acoplamento residual a um branch de borda, fora do caminho real.
    const QStringList modelos = (download_ != nullptr)
        ? download_->listarModelosDisponiveis()
        : [] { QStringList l; for (const auto& m : GerenciadorModelos::catalogoModelos()) l << m; return l; }();

    for (const auto& modelo : modelos) {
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
}

QString ModelPage::textoBotaoDownload() const {
    return "Baixar Modelo Selecionado";
}

QString ModelPage::modeloAlvo() const {
    auto* item = listaModelos_->currentItem();
    if (item == nullptr) return {};

    // Extrai nome do modelo (remove tags, recomendação, etc.)
    QString itemTexto = item->text();
    QString modelo = itemTexto.split(" ").first();
    if (modelo == "★") {
        modelo = itemTexto.split(" ")[2];  // "★ Recomendado — tiny [GPU ✅]"
    }
    return modelo;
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
}

// ── EcapaPage ─────────────────────────────────────────────────────────────────

EcapaPage::EcapaPage(IDownloadModelos* download, QWidget* parent)
    : ModelDownloadPage(download, parent)
{
    setTitle("Identificação de Falantes (Diarização)");
    setSubTitle("Modelo ECAPA-TDNN para distinguir quem está falando em cada momento.");

    auto* layout = new QVBoxLayout(this);
    montarConteudoEspecifico(layout);
    montarWidgetsComuns(layout);
}

void EcapaPage::montarConteudoEspecifico(QVBoxLayout* layout) {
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
}

QString EcapaPage::textoBotaoDownload() const {
    return "Baixar Modelo de Voz";
}

QString EcapaPage::modeloAlvo() const {
    return "ecapa-tdnn";
}

bool EcapaPage::interessaNoDownload(const QString& nome) const {
    return nome == "ecapa-tdnn";
}

void EcapaPage::aoFalharDownload() {
    checkUrlCustom_->setEnabled(true);
    editUrlCustom_->setEnabled(true);
}

void EcapaPage::aoConcluir(const QString& /*nome*/) {
    labelStatus_->setText("Modelo pronto! ✅");

    QSettings settings;
    settings.setValue(SK::kAiModeloEcapa, "ecapa-tdnn");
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
