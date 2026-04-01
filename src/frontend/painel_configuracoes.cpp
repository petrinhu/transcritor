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
#include <QDir>
#include <QSettings>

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
    layout->addRow("Dispositivo de Áudio:", comboMicrofone_);
    
    auto* labelGpu = new QLabel("<b>Detecção de GPU:</b> Automática (CUDA/Vulkan)");
    layout->addRow("Aceleração:", labelGpu);
    
    auto* checkRuido = new QCheckBox("Ativar Supressão de Ruído Neural (RNNoise)");
    checkRuido->setChecked(true);
    layout->addRow("Áudio:", checkRuido);
    
    return tab;
}

QWidget* PainelConfiguracoes::createIATab() {
    auto* tab = new QWidget();
    auto* layout = new QFormLayout(tab);
    
    comboModelo_ = new QComboBox(this);
    comboModelo_->addItems({"tiny", "base", "small", "medium", "large-v3"});
    layout->addRow("Modelo Whisper:", comboModelo_);
    
    editEmbeddingMedico_ = new QLineEdit(this);
    editEmbeddingMedico_->setPlaceholderText("Caminho para o arquivo .bin");
    layout->addRow("Embedding Médico:", editEmbeddingMedico_);
    
    spinMaxFalantes_ = new QSpinBox(this);
    spinMaxFalantes_->setRange(1, 4);
    spinMaxFalantes_->setValue(2);
    layout->addRow("Máximo de Falantes:", spinMaxFalantes_);
    
    auto* labelPrompt = new QLabel("<i>Prompt: 'Transcrição médica em PT-BR, terminologia técnica...'</i>");
    layout->addRow("Prompt Ativo:", labelPrompt);
    
    return tab;
}

QWidget* PainelConfiguracoes::createUITab() {
    auto* tab = new QWidget();
    auto* layout = new QFormLayout(tab);
    
    editPastaSaida_ = new QLineEdit(QDir::homePath(), this);
    auto* btnPasta = new QPushButton("Selecionar...", this);
    auto* pastaLayout = new QHBoxLayout();
    pastaLayout->addWidget(editPastaSaida_);
    pastaLayout->addWidget(btnPasta);
    layout->addRow("Pasta de Exportação:", pastaLayout);
    
    checkAutoInjetar_ = new QCheckBox("Injetar texto automaticamente (DBus/Wayland)");
    checkAutoInjetar_->setChecked(true);
    layout->addRow("Automação:", checkAutoInjetar_);
    
    checkNotificacoes_ = new QCheckBox("Mostrar notificações de sistema");
    layout->addRow("Feedback:", checkNotificacoes_);
    
    connect(btnPasta, &QPushButton::clicked, this, &PainelConfiguracoes::selecionarPasta);
    
    return tab;
}

void PainelConfiguracoes::carregarConfiguracoes() {
    QSettings settings("VoiceMedical", "Transcritor");
    editPastaSaida_->setText(settings.value("ui/pasta_saida", QDir::homePath()).toString());
}

void PainelConfiguracoes::aceitarConfig() {
    QSettings settings("VoiceMedical", "Transcritor");
    settings.setValue("ui/pasta_saida", editPastaSaida_->text());
    settings.setValue("ai/modelo", comboModelo_->currentText());
    accept();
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
QString PainelConfiguracoes::getPastaSaida() const { return editPastaSaida_->text(); }
