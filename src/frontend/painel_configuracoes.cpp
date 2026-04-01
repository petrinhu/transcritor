#include "frontend/painel_configuracoes.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QComboBox>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QFileDialog>
#include <QMessageBox>
#include <QLabel>
#include <QTabWidget>
#include <QCheckBox>
#include <QGroupBox>
#include <QDir>
#include <QSettings>

#include <QRadioButton>
#include <QButtonGroup>
#include <QStandardPaths>

PainelConfiguracoes::PainelConfiguracoes(QWidget* parent)
    : QDialog(parent) {
    setupUi();
    carregarConfiguracoes();
    detectarMicrofones();
    detectarModelos();
}

PainelConfiguracoes::~PainelConfiguracoes() = default;

void PainelConfiguracoes::setupUi() {
    setWindowTitle("Preferências do Sistema");
    setMinimumWidth(600);
    setMinimumHeight(450);
    
    auto* mainLayout = new QVBoxLayout(this);
    
    tabs_ = new QTabWidget(this);
    tabs_->addTab(createHardwareTab(), "💻 Hardware");
    tabs_->addTab(createIATab(), "🧠 Inteligência");
    tabs_->addTab(createUITab(), "🎨 Interface");
    
    mainLayout->addWidget(tabs_);
    
    auto* btnLayout = new QHBoxLayout();
    btnLayout->addStretch();
    auto* btnOk = new QPushButton("Salvar Configurações", this);
    btnOk->setStyleSheet("background-color: #3daee9; color: white; padding: 8px 16px; font-weight: bold;");
    auto* btnCancel = new QPushButton("Cancelar", this);
    btnLayout->addWidget(btnOk);
    btnLayout->addWidget(btnCancel);
    mainLayout->addLayout(btnLayout);
    
    connect(btnOk, &QPushButton::clicked, this, &PainelConfiguracoes::aceitarConfig);
    connect(btnCancel, &QPushButton::clicked, this, &QDialog::reject);
}

QWidget* PainelConfiguracoes::createHardwareTab() {
    auto* tab = new QWidget();
    auto* layout = new QFormLayout(tab);
    
    comboMicrofone_ = new QComboBox(this);
    comboMicrofone_->setToolTip("Selecione a fonte de áudio para captura");
    layout->addRow("Dispositivo de Áudio:", comboMicrofone_);
    
    auto* labelGpu = new QLabel("<b>Detecção de GPU:</b> Automática (CUDA/Vulkan)");
    labelGpu->setToolTip("O sistema utiliza automaticamente a GPU disponível para transcrever");
    layout->addRow("Aceleração:", labelGpu);
    
    auto* checkRuido = new QCheckBox("Ativar Supressão de Ruído Neural (RNNoise)");
    checkRuido->setChecked(true);
    checkRuido->setToolTip("Remove ruído de fundo (ar-condicionado, ventoinhas, trânsito)");
    layout->addRow("Áudio:", checkRuido);
    
    return tab;
}

QWidget* PainelConfiguracoes::createIATab() {
    auto* tab = new QWidget();
    auto* layout = new QFormLayout(tab);
    
    comboModelo_ = new QComboBox(this);
    comboModelo_->addItems({"tiny", "base", "small", "medium", "large-v3"});
    comboModelo_->setToolTip("Selecione o tamanho do modelo Whisper. Modelos maiores são mais precisos mas mais lentos.");
    layout->addRow("Modelo Whisper:", comboModelo_);
    
    editEmbeddingMedico_ = new QLineEdit(this);
    editEmbeddingMedico_->setPlaceholderText("Caminho para o arquivo .bin");
    editEmbeddingMedico_->setToolTip("Caminho para o modelo de diarização (Speaker Recognition)");
    layout->addRow("Embedding Médico:", editEmbeddingMedico_);
    
    spinMaxFalantes_ = new QSpinBox(this);
    spinMaxFalantes_->setRange(1, 4);
    spinMaxFalantes_->setValue(2);
    spinMaxFalantes_->setToolTip("Número máximo de pessoas conversando simultaneamente");
    layout->addRow("Máximo de Falantes:", spinMaxFalantes_);
    
    auto* labelPrompt = new QLabel("<i>Prompt: 'Transcrição médica em PT-BR, terminologia técnica...'</i>");
    labelPrompt->setToolTip("Instruções enviadas ao modelo para melhorar a precisão técnica");
    layout->addRow("Prompt Ativo:", labelPrompt);
    
    return tab;
}

QWidget* PainelConfiguracoes::createUITab() {
    auto* tab = new QWidget();
    auto* layout = new QVBoxLayout(tab);
    
    auto* groupPasta = new QGroupBox("Pasta de Exportação", tab);
    auto* groupLayout = new QVBoxLayout(groupPasta);
    
    QString pathDocs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    QString pathDesk = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    
    radioPastaPadrao_ = new QRadioButton(QString("Documentos: %1").arg(pathDocs), this);
    radioPastaPadrao_->setToolTip("Salvar arquivos na pasta padrão de documentos do usuário");
    radioPastaDesktop_ = new QRadioButton(QString("Área de Trabalho: %1").arg(pathDesk), this);
    radioPastaDesktop_->setToolTip("Salvar arquivos na Área de Trabalho (Desktop)");
    radioPastaCustom_ = new QRadioButton("Personalizada:", this);
    radioPastaCustom_->setToolTip("Escolha uma pasta específica para salvar as transcrições");
    
    auto* customLayout = new QHBoxLayout();
    editPastaSaida_ = new QLineEdit(this);
    btnSelecionarPasta_ = new QPushButton("📂", this);
    btnSelecionarPasta_->setFixedWidth(40);
    btnSelecionarPasta_->setToolTip("Clique para procurar uma pasta...");
    customLayout->addWidget(editPastaSaida_);
    customLayout->addWidget(btnSelecionarPasta_);
    
    groupLayout->addWidget(radioPastaPadrao_);
    groupLayout->addWidget(radioPastaDesktop_);
    groupLayout->addWidget(radioPastaCustom_);
    groupLayout->addLayout(customLayout);
    
    layout->addWidget(groupPasta);
    
    auto* formExtras = new QFormLayout();
    checkAutoInjetar_ = new QCheckBox("Injetar texto automaticamente (DBus/Wayland)");
    checkAutoInjetar_->setChecked(true);
    checkAutoInjetar_->setToolTip("Simula a digitação do texto transcrito diretamente no aplicativo em foco");
    formExtras->addRow("Automação:", checkAutoInjetar_);
    
    checkNotificacoes_ = new QCheckBox("Mostrar notificações de sistema");
    checkNotificacoes_->setToolTip("Exibe notificações no KDE Plasma ao iniciar/parar e erros");
    formExtras->addRow("Feedback:", checkNotificacoes_);
    
    layout->addLayout(formExtras);
    layout->addStretch();
    
    connect(radioPastaPadrao_, &QRadioButton::toggled, this, &PainelConfiguracoes::atualizarEstadoPasta);
    connect(radioPastaDesktop_, &QRadioButton::toggled, this, &PainelConfiguracoes::atualizarEstadoPasta);
    connect(radioPastaCustom_, &QRadioButton::toggled, this, &PainelConfiguracoes::atualizarEstadoPasta);
    connect(btnSelecionarPasta_, &QPushButton::clicked, this, &PainelConfiguracoes::selecionarPasta);
    
    return tab;
}

void PainelConfiguracoes::carregarConfiguracoes() {
    QSettings settings("VoiceMedical", "Transcritor");
    QString tipoPasta = settings.value("ui/tipo_pasta_saida", "padrao").toString();
    QString customPath = settings.value("ui/pasta_saida", QDir::homePath()).toString();
    
    editPastaSaida_->setText(customPath);
    
    if (tipoPasta == "desktop") {
        radioPastaDesktop_->setChecked(true);
    } else if (tipoPasta == "custom") {
        radioPastaCustom_->setChecked(true);
    } else {
        radioPastaPadrao_->setChecked(true);
    }
    atualizarEstadoPasta();
}

void PainelConfiguracoes::aceitarConfig() {
    QSettings settings("VoiceMedical", "Transcritor");
    
    QString tipo = "padrao";
    if (radioPastaDesktop_->isChecked()) tipo = "desktop";
    else if (radioPastaCustom_->isChecked()) tipo = "custom";
    
    settings.setValue("ui/tipo_pasta_saida", tipo);
    settings.setValue("ui/pasta_saida", editPastaSaida_->text());
    settings.setValue("ai/modelo", comboModelo_->currentText());
    accept();
}

void PainelConfiguracoes::atualizarEstadoPasta() {
    bool custom = radioPastaCustom_->isChecked();
    editPastaSaida_->setEnabled(custom);
    btnSelecionarPasta_->setEnabled(custom);
}

void PainelConfiguracoes::detectarMicrofones() {
    comboMicrofone_->addItem("Default (PipeWire)");
}

void PainelConfiguracoes::detectarModelos() {}
void PainelConfiguracoes::selecionarPasta() {
    QString pasta = QFileDialog::getExistingDirectory(this, "Selecionar pasta", editPastaSaida_->text());
    if (!pasta.isEmpty()) editPastaSaida_->setText(pasta);
}

QString PainelConfiguracoes::getMicrofone() const { return comboMicrofone_->currentText(); }
QString PainelConfiguracoes::getModelo() const { return comboModelo_->currentText(); }

QString PainelConfiguracoes::getPastaSaida() const { 
    if (radioPastaDesktop_->isChecked()) {
        return QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    } else if (radioPastaCustom_->isChecked()) {
        return editPastaSaida_->text();
    }
    return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
}
