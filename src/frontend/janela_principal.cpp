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
#include <QApplication>
#include <QDebug>
#include <QSplitter>
#include <QGroupBox>
#include <QRadioButton>
#include <QButtonGroup>
#include <QToolButton>
#include <QFrame>

/**
 * @file janela_principal.cpp
 * @brief Implementação da janela principal com design Medical Minimalist + Breeze
 */

#include "middleware/detector_gpu.hpp"
#include "utils/theme_manager.hpp"

struct JanelaPrincipal::Impl {
    QTextEdit* editorTranscricao;
    QPushButton* botaoGravar;
    QPushButton* botaoParar;
    QListWidget* listaHistorico;
    QLabel* labelStatus;
    QLabel* labelBackend;
    
    // Controles de Tema e Exportação
    ThemeManager* themeMgr;
    QToolButton* botaoTema;
    QButtonGroup* grupoFormatos;
    QPushButton* botaoExportar;
    
    DetectorGPU detector;
    bool gravando;
};

JanelaPrincipal::JanelaPrincipal(QWidget* parent)
    : QMainWindow(parent)
    , pimpl_(std::make_unique<Impl>())
{
    pimpl_->gravando = false;
    pimpl_->themeMgr = new ThemeManager(this);
    
    setupUI();
    setupMenu();
    setupConexoes();
    
    setWindowTitle("Voice Medical Transcriber");
    resize(1024, 768);
    
    // Verificação de Hardware (GPU)
    verificarHardware();
}

JanelaPrincipal::~JanelaPrincipal() = default;

void JanelaPrincipal::setupUI() {
    auto* central = new QWidget(this);
    setCentralWidget(central);
    auto* mainLayout = new QVBoxLayout(central);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    // --- BARRA SUPERIOR (Custom Header) ---
    auto* topBar = new QFrame();
    topBar->setObjectName("topBar");
    topBar->setFixedHeight(60);
    topBar->setFrameStyle(QFrame::NoFrame);
    auto* topLayout = new QHBoxLayout(topBar);
    
    auto* labelTitulo = new QLabel("<b>VOICE MEDICAL</b> | Transcritor");
    labelTitulo->setStyleSheet("font-size: 16px; color: #3daee9;");
    
    pimpl_->botaoTema = new QToolButton();
    pimpl_->botaoTema->setText("🌓 Tema");
    pimpl_->botaoTema->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    pimpl_->botaoTema->setPopupMode(QToolButton::InstantPopup);
    pimpl_->botaoTema->setMinimumWidth(100);
    
    topLayout->addWidget(labelTitulo);
    topLayout->addStretch();
    topLayout->addWidget(pimpl_->botaoTema);
    
    mainLayout->addWidget(topBar);

    // --- ÁREA CENTRAL (Splitter: Sidebar + Editor) ---
    auto* splitter = new QSplitter(Qt::Horizontal);
    
    // Sidebar
    auto* sidebar = new QWidget();
    sidebar->setObjectName("sidebar");
    sidebarLayout_ = new QVBoxLayout(sidebar);
    
    sidebarLayout_->addWidget(new QLabel("<b>Histórico do Dia</b>"));
    pimpl_->listaHistorico = new QListWidget();
    pimpl_->listaHistorico->addItem("12:30 - Consulta Cardiologia");
    pimpl_->listaHistorico->addItem("11:15 - Triagem Emergência");
    sidebarLayout_->addWidget(pimpl_->listaHistorico);
    
    pimpl_->labelBackend = new QLabel("Backend: CPU");
    pimpl_->labelBackend->setObjectName("backendLabel");
    sidebarLayout_->addWidget(pimpl_->labelBackend);
    
    // Área de Conteúdo (Waveform + Editor)
    auto* containerPrincipal = new QWidget();
    auto* contentLayout = new QVBoxLayout(containerPrincipal);
    
    // Waveform Placeholder
    auto* waveformPlaceholder = new QFrame();
    waveformPlaceholder->setFixedHeight(100);
    waveformPlaceholder->setObjectName("waveformFrame");
    waveformPlaceholder->setStyleSheet("background-color: #232629; border-radius: 6px; border: 1px solid #3daee9;");
    auto* waveLayout = new QHBoxLayout(waveformPlaceholder);
    waveLayout->addWidget(new QLabel("<font color='#3daee9' size='4'>~~~~ Waveform Visualizer (Real-time) ~~~~</font>"), 0, Qt::AlignCenter);
    
    pimpl_->editorTranscricao = new QTextEdit();
    pimpl_->editorTranscricao->setPlaceholderText("A transcrição em tempo real aparecerá aqui...");
    pimpl_->editorTranscricao->setFont(QFont("Inter", 11));
    
    contentLayout->addWidget(waveformPlaceholder);
    contentLayout->addWidget(pimpl_->editorTranscricao);
    
    splitter->addWidget(sidebar);
    splitter->addWidget(containerPrincipal);
    splitter->setStretchFactor(1, 4);
    mainLayout->addWidget(splitter);

    // --- BARRA INFERIOR (Controles) ---
    auto* bottomArea = new QFrame();
    bottomArea->setFixedHeight(120);
    auto* bottomLayout = new QHBoxLayout(bottomArea);
    
    // Botões de Ação Principal
    auto* recordButtonsLayout = new QVBoxLayout();
    pimpl_->botaoGravar = new QPushButton("🎤 Gravar");
    pimpl_->botaoGravar->setFixedSize(150, 45);
    pimpl_->botaoGravar->setStyleSheet("background-color: #27ae60; color: white; font-size: 14px;");
    
    pimpl_->botaoParar = new QPushButton("⏹ Parar");
    pimpl_->botaoParar->setFixedSize(150, 45);
    pimpl_->botaoParar->setEnabled(false);
    
    recordButtonsLayout->addWidget(pimpl_->botaoGravar);
    recordButtonsLayout->addWidget(pimpl_->botaoParar);
    
    // Exportação e Cópia
    auto* exportBox = new QGroupBox("Finalizar Transcrição");
    auto* exportLayout = new QVBoxLayout(exportBox);
    
    auto* formatsLayout = new QHBoxLayout();
    pimpl_->grupoFormatos = new QButtonGroup(this);
    QStringList formatos = {"MD", "SRT", "TXT", "JSON", "PDF"};
    for (int i = 0; i < formatos.size(); ++i) {
        auto* rb = new QRadioButton(formatos[i]);
        if (i == 0) rb->setChecked(true);
        pimpl_->grupoFormatos->addButton(rb, i);
        formatsLayout->addWidget(rb);
    }
    
    auto* exportActionLayout = new QHBoxLayout();
    auto* botaoCopiar = new QPushButton("📋 Copiar");
    pimpl_->botaoExportar = new QPushButton("💾 Exportar para Arquivo ▾");
    
    exportActionLayout->addWidget(botaoCopiar);
    exportActionLayout->addWidget(pimpl_->botaoExportar);
    
    exportLayout->addLayout(formatsLayout);
    exportLayout->addLayout(exportActionLayout);
    
    bottomLayout->addLayout(recordButtonsLayout);
    bottomLayout->addStretch();
    bottomLayout->addWidget(exportBox);
    
    mainLayout->addWidget(bottomArea);
    
    pimpl_->labelStatus = new QLabel("Pronto");
    statusBar()->addPermanentWidget(pimpl_->labelStatus);
}

void JanelaPrincipal::setupMenu() {
    auto* menuArquivo = menuBar()->addMenu("&Arquivo");
    menuArquivo->addAction("Abrir Áudio...", this, &JanelaPrincipal::abrirArquivo, QKeySequence::Open);
    menuArquivo->addSeparator();
    menuArquivo->addAction("Sair", qApp, &QApplication::quit, QKeySequence::Quit);
    
    auto* menuConfig = menuBar()->addMenu("&Configurações");
    menuConfig->addAction("Preferências...", this, &JanelaPrincipal::abrirConfiguracoes);
}

void JanelaPrincipal::setupConexoes() {
    connect(pimpl_->botaoGravar, &QPushButton::clicked, this, &JanelaPrincipal::iniciarGravacao);
    connect(pimpl_->botaoParar, &QPushButton::clicked, this, &JanelaPrincipal::pararGravacao);
    connect(pimpl_->botaoTema, &QToolButton::clicked, this, &JanelaPrincipal::alternarTema);
}

void JanelaPrincipal::verificarHardware() {
    QString backendNome = pimpl_->detector.getNomeBackend();
    pimpl_->labelBackend->setText("<b>Hardware:</b> " + backendNome);
    
    if (!pimpl_->detector.temSuporteGpu()) {
        QMessageBox msgBox(this);
        msgBox.setIcon(QMessageBox::Warning);
        msgBox.setWindowTitle("Aceleração por Hardware não Detectada");
        msgBox.setText("Não foi possível localizar uma GPU compatível (NVIDIA CUDA ou AMD Vulkan).");
        msgBox.setInformativeText("Deseja prosseguir utilizando apenas o processamento por CPU?\n(A transcrição será mais lenta).");
        msgBox.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
        msgBox.setButtonText(QMessageBox::Yes, "Continuar com CPU");
        msgBox.setButtonText(QMessageBox::No, "Sair e Configurar");

        if (msgBox.exec() == QMessageBox::No) {
            QApplication::quit();
        }
    }
}

void JanelaPrincipal::iniciarGravacao() {
    pimpl_->gravando = true;
    pimpl_->botaoGravar->setEnabled(false);
    pimpl_->botaoParar->setEnabled(true);
    pimpl_->labelStatus->setText("Gravando...");
}

void JanelaPrincipal::pararGravacao() {
    pimpl_->gravando = false;
    pimpl_->botaoGravar->setEnabled(true);
    pimpl_->botaoParar->setEnabled(false);
    pimpl_->labelStatus->setText("Pronto");
}

void JanelaPrincipal::alternarTema() {
    pimpl_->themeMgr->nextTheme();
}

void JanelaPrincipal::abrirConfiguracoes() {
    QMessageBox::information(this, "Configurações", "Módulo de configurações em desenvolvimento.");
}

void JanelaPrincipal::abrirArquivo() {
    QFileDialog::getOpenFileName(this, "Abrir Áudio", "", "Áudio (*.wav *.mp3)");
}

void JanelaPrincipal::copiarParaClipboard() {}
void JanelaPrincipal::exportarTranscricao() {}
void JanelaPrincipal::sobre() {}
