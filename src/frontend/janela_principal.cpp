#include "frontend/janela_principal.hpp"
#include <QMenuBar>
#include <QMenu>
#include <QAction>
#include <QToolBar>
#include <QStatusBar>
#include <QTextEdit>
#include <QPushButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QFileDialog>
#include <QDebug>

/**
 * @file janela_principal.cpp
 * @brief Implementação da janela principal
 * 
 * Camada: Frontend
 * Responsabilidade: UI principal, menus, ações
 */

#include "middleware/detector_gpu.hpp"

struct JanelaPrincipal::Impl {
    QTextEdit* editorTranscricao;
    QPushButton* botaoGravar;
    QPushButton* botaoParar;
    QLabel* labelStatus;
    QLabel* labelBackend;
    DetectorGPU detector;
    
    bool gravando;
};

JanelaPrincipal::JanelaPrincipal(QWidget* parent)
    : QMainWindow(parent)
    , pimpl_(std::make_unique<Impl>())
{
    pimpl_->gravando = false;
    
    setupUI();
    setupMenu();
    setupConexoes();
    
    setWindowTitle("Voice Medical Transcriber");
    resize(800, 600);
    
    // Verificação de Hardware (GPU)
    verificarHardware();
}

void JanelaPrincipal::verificarHardware() {
    QString backendNome = pimpl_->detector.getNomeBackend();
    pimpl_->labelBackend->setText("<b>Backend:</b> " + backendNome);
    
    if (!pimpl_->detector.temSuporteGpu()) {
        QMessageBox msgBox(this);
        msgBox.setIcon(QMessageBox::Warning);
        msgBox.setWindowTitle("Aceleração por Hardware não Detectada");
        msgBox.setText("Não foi possível localizar uma GPU compatível (NVIDIA CUDA ou AMD Vulkan) ativa no sistema.");
        msgBox.setInformativeText(
            "O processamento via placa de vídeo (GPU) garante uma transcrição mais rápida e eficiente para o fluxo de trabalho médico.\n\n"
            "Recomendamos verificar se os drivers de vídeo estão instalados corretamente.\n\n"
            "Deseja prosseguir utilizando apenas o processamento por CPU?\n"
            "(Nota: A transcrição funcionará normalmente, mas o tempo de resposta será significativamente maior)."
        );
        msgBox.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
        msgBox.setDefaultButton(QMessageBox::Yes);
        msgBox.setButtonText(QMessageBox::Yes, "Continuar com CPU");
        msgBox.setButtonText(QMessageBox::No, "Sair e Configurar");

        int ret = msgBox.exec();
        if (ret == QMessageBox::No) {
            QApplication::quit();
        }
    }
}

JanelaPrincipal::~JanelaPrincipal() = default;

void JanelaPrincipal::setupUI() {
    // Widget central
    auto* central = new QWidget(this);
    setCentralWidget(central);
    
    auto* layout = new QVBoxLayout(central);
    
    // Toolbar de controles
    auto* toolbarLayout = new QHBoxLayout();
    
    pimpl_->botaoGravar = new QPushButton("🎤 Gravar");
    pimpl_->botaoGravar->setFixedSize(120, 40);
    pimpl_->botaoGravar->setStyleSheet(
        "QPushButton { background-color: #4CAF50; color: white; font-weight: bold; }"
        "QPushButton:hover { background-color: #45a049; }"
    );
    
    pimpl_->botaoParar = new QPushButton("⏹ Parar");
    pimpl_->botaoParar->setFixedSize(120, 40);
    pimpl_->botaoParar->setStyleSheet(
        "QPushButton { background-color: #f44336; color: white; font-weight: bold; }"
        "QPushButton:hover { background-color: #da190b; }"
    );
    pimpl_->botaoParar->setEnabled(false);
    
    toolbarLayout->addWidget(pimpl_->botaoGravar);
    toolbarLayout->addWidget(pimpl_->botaoParar);
    toolbarLayout->addStretch();
    
    // Status
    pimpl_->labelStatus = new QLabel("Pronto");
    pimpl_->labelBackend = new QLabel("Backend: CPU");
    
    toolbarLayout->addWidget(pimpl_->labelStatus);
    toolbarLayout->addWidget(pimpl_->labelBackend);
    
    layout->addLayout(toolbarLayout);
    
    // Editor de transcrição
    pimpl_->editorTranscricao = new QTextEdit();
    pimpl_->editorTranscricao->setPlaceholderText("A transcrição aparecerá aqui...");
    pimpl_->editorTranscricao->setReadOnly(true);
    pimpl_->editorTranscricao->setFont(QFont("Monospace", 10));
    
    layout->addWidget(pimpl_->editorTranscricao);
}

void JanelaPrincipal::setupMenu() {
    // Menu Arquivo
    auto* menuArquivo = menuBar()->addMenu("&Arquivo");
    
    auto* actionAbrir = menuArquivo->addAction("&Abrir Áudio...");
    actionAbrir->setShortcut(QKeySequence::Open);
    
    menuArquivo->addSeparator();
    
    auto* actionSair = menuArquivo->addAction("&Sair");
    actionSair->setShortcut(QKeySequence::Quit);
    
    // Menu Ferramentas
    auto* menuFerramentas = menuBar()->addMenu("&Ferramentas");
    
    auto* actionConfig = menuFerramentas->addAction("&Configurações...");
    actionConfig->setShortcut(QKeySequence::Preferences);
    
    // Menu Ajuda
    auto* menuAjuda = menuBar()->addMenu("A&juda");
    
    auto* actionSobre = menuAjuda->addAction("&Sobre");
}

void JanelaPrincipal::setupConexoes() {
    connect(pimpl_->botaoGravar, &QPushButton::clicked,
            this, &JanelaPrincipal::iniciarGravacao);
    
    connect(pimpl_->botaoParar, &QPushButton::clicked,
            this, &JanelaPrincipal::pararGravacao);
    
    connect(menuBar()->findChild<QAction*>("actionAbrir"),
            &QAction::triggered, this, &JanelaPrincipal::abrirArquivo);
    
    connect(menuBar()->findChild<QAction*>("actionSair"),
            &QAction::triggered, this, &QMainWindow::close);
    
    connect(menuBar()->findChild<QAction*>("actionConfig"),
            &QAction::triggered, this, &JanelaPrincipal::abrirConfiguracoes);
    
    connect(menuBar()->findChild<QAction*>("actionSobre"),
            &QAction::triggered, this, &JanelaPrincipal::sobre);
}

void JanelaPrincipal::iniciarGravacao() {
    pimpl_->gravando = true;
    pimpl_->botaoGravar->setEnabled(false);
    pimpl_->botaoParar->setEnabled(true);
    pimpl_->labelStatus->setText("Gravando...");
    
    qDebug() << "JanelaPrincipal: Iniciando gravação";
    
    // TODO: Conectar com backend para iniciar captura
}

void JanelaPrincipal::pararGravacao() {
    pimpl_->gravando = false;
    pimpl_->botaoGravar->setEnabled(true);
    pimpl_->botaoParar->setEnabled(false);
    pimpl_->labelStatus->setText("Pronto");
    
    qDebug() << "JanelaPrincipal: Parando gravação";
    
    // TODO: Conectar com backend para parar captura
}

void JanelaPrincipal::abrirConfiguracoes() {
    QMessageBox::information(this, "Configurações",
        "Painel de configurações em implementação...");
}

void JanelaPrincipal::abrirArquivo() {
    QString arquivo = QFileDialog::getOpenFileName(
        this,
        "Abrir Áudio",
        QString(),
        "Arquivos de Áudio (*.wav *.mp3);;Todos os Arquivos (*)"
    );
    
    if (!arquivo.isEmpty()) {
        qDebug() << "JanelaPrincipal: Abrindo arquivo" << arquivo;
        pimpl_->labelStatus->setText("Processando arquivo...");
        
        // TODO: Carregar e processar arquivo
    }
}

void JanelaPrincipal::sobre() {
    QMessageBox::about(this, "Sobre",
        "<h2>Voice Medical Transcriber</h2>"
        "<p>Versão 0.1.0</p>"
        "<p>Transcritor médico de voz com diarização de falantes.</p>"
        "<p>Licença: PolyForm Noncommercial 1.0.0</p>"
        "<p>© 2026 Dr. Petrus Silva Costa</p>"
    );
}
