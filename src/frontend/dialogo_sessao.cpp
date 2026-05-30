#include "frontend/dialogo_sessao.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QListWidget>
#include <QLabel>

DialogoSessao::DialogoSessao(const QStringList& sessoesDisponiveis, QWidget* parent)
    : QDialog(parent), sessoes_(sessoesDisponiveis) {
    setupUi();
}

DialogoSessao::~DialogoSessao() = default;

void DialogoSessao::setupUi() {
    setWindowTitle("Sessão Médica");
    setMinimumSize(400, 300);
    setSizeGripEnabled(true);
    setModal(true);

    auto* layout = new QVBoxLayout(this);

    // Título
    labelTitulo_ = new QLabel("Selecione uma opção:", this);
    layout->addWidget(labelTitulo_);

    // Lista de sessões (visível apenas se houver sessões)
    listaSessoes_ = new QListWidget(this);
    listaSessoes_->setVisible(!sessoes_.isEmpty());
    if (!sessoes_.isEmpty()) {
        listaSessoes_->addItems(sessoes_);
    }
    layout->addWidget(listaSessoes_);

    // Botões
    auto* hLayout = new QHBoxLayout();

    btnNova_ = new QPushButton("Nova Sessão", this);
    hLayout->addWidget(btnNova_);
    connect(btnNova_, &QPushButton::clicked, this, &DialogoSessao::onNovaSessao);

    btnContinuar_ = new QPushButton("Continuar Anterior", this);
    btnContinuar_->setEnabled(!sessoes_.isEmpty());
    hLayout->addWidget(btnContinuar_);
    connect(btnContinuar_, &QPushButton::clicked, this, &DialogoSessao::onContinuarSessao);

    // Desabilitar btnContinuar_ se nada selecionado na lista
    if (listaSessoes_->isVisible()) {
        connect(listaSessoes_, &QListWidget::itemSelectionChanged,
                [this]() {
                    btnContinuar_->setEnabled(listaSessoes_->currentRow() >= 0);
                });
    }

    layout->addLayout(hLayout);
}

DialogoSessao::Escolha DialogoSessao::escolha() const {
    return escolha_;
}

int DialogoSessao::sessaoSelecionadaIdx() const {
    return sessaoSelecionadaIdx_;
}

void DialogoSessao::onNovaSessao() {
    escolha_ = Escolha::NovaSessao;
    accept();
}

void DialogoSessao::onContinuarSessao() {
    if (listaSessoes_ && listaSessoes_->isVisible()) {
        sessaoSelecionadaIdx_ = listaSessoes_->currentRow();
    }
    escolha_ = Escolha::ContinuarSessao;
    accept();
}
