#include "frontend/painel_configuracoes.hpp"
#include <QVBoxLayout>
#include <QFormLayout>
#include <QComboBox>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QFileDialog>
#include <QMessageBox>
#include <QLabel>

PainelConfiguracoes::PainelConfiguracoes(QWidget* parent)
    : QDialog(parent) {
    setupUi();
    carregarConfiguracoes();
    detectarMicrofones();
    detectarModelos();
}

PainelConfiguracoes::~PainelConfiguracoes() = default;

void PainelConfiguracoes::setupUi() {
    setWindowTitle("Configurações");
    setMinimumWidth(500);
    
    auto* mainLayout = new QVBoxLayout(this);
    auto* form = new QFormLayout();
    
    comboMicrofone_ = new QComboBox(this);
    comboModelo_ = new QComboBox(this);
    comboModelo_->addItems({"tiny", "base", "small", "medium", "large-v3"});
    
    editPastaSaida_ = new QLineEdit(QDir::homePath(), this);
    btnPasta_ = new QPushButton("...", this);
    
    editEmbeddingMedico_ = new QLineEdit(this);
    editEmbeddingMedico_->setPlaceholderText("~/.config/voice-medical-transcriber/embedding_medico.bin");
    
    btnTreinarMedico_ = new QPushButton("Treinar médico (gravação)", this);
    
    spinMaxFalantes_ = new QSpinBox(this);
    spinMaxFalantes_->setRange(1, 4);
    spinMaxFalantes_->setValue(4);
    
    form->addRow("Microfone:", comboMicrofone_);
    form->addRow("Modelo Whisper:", comboModelo_);
    form->addRow("Pasta de saída:", editPastaSaida_);
    form->addRow("Embedding médico:", editEmbeddingMedico_);
    form->addRow("Máx. pacientes:", spinMaxFalantes_);
    
    mainLayout->addLayout(form);
    mainLayout->addWidget(btnTreinarMedico_);
    mainLayout->addStretch();
    
    auto* btnLayout = new QHBoxLayout();
    btnLayout->addStretch();
    auto* btnOk = new QPushButton("OK", this);
    auto* btnCancel = new QPushButton("Cancelar", this);
    btnLayout->addWidget(btnOk);
    btnLayout->addWidget(btnCancel);
    mainLayout->addLayout(btnLayout);
    
    connect(btnPasta_, &QPushButton::clicked, this, &PainelConfiguracoes::selecionarPasta);
    connect(btnOk, &QPushButton::clicked, this, &PainelConfiguracoes::aceitarConfig);
    connect(btnCancel, &QPushButton::clicked, this, &QDialog::reject);
}

void PainelConfiguracoes::carregarConfiguracoes() {
    // TODO: Carregar de QSettings
}

void PainelConfiguracoes::detectarMicrofones() {
    // TODO: Listar dispositivos de áudio via QtMultimedia
    comboMicrofone_->addItem("Default");
}

void PainelConfiguracoes::detectarModelos() {
    // TODO: Listar modelos baixados em ~/.config/voice-medical-transcriber/models/
}

void PainelConfiguracoes::selecionarPasta() {
    QString pasta = QFileDialog::getExistingDirectory(this, "Selecionar pasta", editPastaSaida_->text());
    if (!pasta.isEmpty()) {
        editPastaSaida_->setText(pasta);
    }
}

void PainelConfiguracoes::aceitarConfig() {
    // TODO: Salvar em QSettings
    accept();
}

QString PainelConfiguracoes::getMicrofone() const {
    return comboMicrofone_->currentText();
}

QString PainelConfiguracoes::getModelo() const {
    return comboModelo_->currentText();
}

QString PainelConfiguracoes::getPastaSaida() const {
    return editPastaSaida_->text();
}

bool PainelConfiguracoes::temEmbeddingMedico() const {
    return !editEmbeddingMedico_->text().isEmpty();
}
