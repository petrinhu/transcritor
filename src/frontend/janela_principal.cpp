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
#include <QSettings>
#include <QClipboard>
#include <QToolTip>

/**
 * @file janela_principal.cpp
 * @brief Implementação da janela principal com exportação avançada e memória de formato
 */

#include "middleware/detector_gpu.hpp"
#include "utils/theme_manager.hpp"

// Headers de Formatação
#include "utils/formatador_markdown.hpp"
#include "utils/formatador_srt.hpp"
#include "utils/formatador_txt.hpp"
#include "utils/formatador_json.hpp"
#include "utils/formatador_pdf.hpp"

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
    
    // Cache de Formatadores (RAII)
    std::map<int, std::unique_ptr<IFormatador>> formatadores;
};

JanelaPrincipal::JanelaPrincipal(QWidget* parent)
    : QMainWindow(parent)
    , pimpl_(std::make_unique<Impl>())
{
    pimpl_->gravando = false;
    pimpl_->themeMgr = new ThemeManager(this);
    
    // Inicializa formatadores
    pimpl_->formatadores[0] = std::make_unique<FormatadorMarkdown>();
    pimpl_->formatadores[1] = std::make_unique<FormatadorSRT>();
    pimpl_->formatadores[2] = std::make_unique<FormatadorTXT>();
    pimpl_->formatadores[3] = std::make_unique<FormatadorJSON>();
    pimpl_->formatadores[4] = std::make_unique<FormatadorPDF>();
    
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

    // --- BARRA SUPERIOR ---
    auto* topBar = new QFrame();
    topBar->setObjectName("topBar");
    topBar->setFixedHeight(60);
    auto* topLayout = new QHBoxLayout(topBar);
    auto* labelTitulo = new QLabel("<b>VOICE MEDICAL</b> | Transcritor");
    labelTitulo->setStyleSheet("font-size: 16px; color: #3daee9;");
    pimpl_->botaoTema = new QToolButton();
    pimpl_->botaoTema->setText("🌓 Tema");
    topLayout->addWidget(labelTitulo);
    topLayout->addStretch();
    topLayout->addWidget(pimpl_->botaoTema);
    mainLayout->addWidget(topBar);

    // --- ÁREA CENTRAL ---
    auto* splitter = new QSplitter(Qt::Horizontal);
    auto* sidebar = new QWidget();
    auto* sidebarLayout = new QVBoxLayout(sidebar);
    sidebarLayout->addWidget(new QLabel("<b>Histórico do Dia</b>"));
    pimpl_->listaHistorico = new QListWidget();
    sidebarLayout->addWidget(pimpl_->listaHistorico);
    pimpl_->labelBackend = new QLabel("Backend: CPU");
    sidebarLayout->addWidget(pimpl_->labelBackend);
    
    auto* containerPrincipal = new QWidget();
    auto* contentLayout = new QVBoxLayout(containerPrincipal);
    auto* waveformPlaceholder = new QFrame();
    waveformPlaceholder->setFixedHeight(80);
    waveformPlaceholder->setStyleSheet("background-color: #232629; border-radius: 6px; border: 1px solid #3daee9;");
    pimpl_->editorTranscricao = new QTextEdit();
    pimpl_->editorTranscricao->setPlaceholderText("A transcrição em tempo real aparecerá aqui...");
    contentLayout->addWidget(waveformPlaceholder);
    contentLayout->addWidget(pimpl_->editorTranscricao);
    
    splitter->addWidget(sidebar);
    splitter->addWidget(containerPrincipal);
    splitter->setStretchFactor(1, 4);
    mainLayout->addWidget(splitter);

    // --- BARRA INFERIOR ---
    auto* bottomArea = new QFrame();
    bottomArea->setFixedHeight(130);
    auto* bottomLayout = new QHBoxLayout(bottomArea);
    
    auto* recordButtonsLayout = new QVBoxLayout();
    pimpl_->botaoGravar = new QPushButton("🎤 Gravar");
    pimpl_->botaoGravar->setFixedSize(150, 45);
    pimpl_->botaoGravar->setStyleSheet("background-color: #27ae60; color: white; font-weight: bold;");
    pimpl_->botaoParar = new QPushButton("⏹ Parar");
    pimpl_->botaoParar->setFixedSize(150, 45);
    pimpl_->botaoParar->setEnabled(false);
    recordButtonsLayout->addWidget(pimpl_->botaoGravar);
    recordButtonsLayout->addWidget(pimpl_->botaoParar);
    
    // Grupo de Exportação com Memória
    auto* exportBox = new QGroupBox("Finalizar e Exportar");
    auto* exportLayout = new QVBoxLayout(exportBox);
    
    auto* formatsLayout = new QHBoxLayout();
    pimpl_->grupoFormatos = new QButtonGroup(this);
    QStringList formatos = {"MD", "SRT", "TXT", "JSON", "PDF"};
    
    QSettings settings;
    int ultimoFormato = settings.value("ui/ultimoFormato", 0).toInt();
    
    for (int i = 0; i < formatos.size(); ++i) {
        auto* rb = new QRadioButton(formatos[i]);
        if (i == ultimoFormato) rb->setChecked(true);
        pimpl_->grupoFormatos->addButton(rb, i);
        formatsLayout->addWidget(rb);
    }
    
    auto* exportActionLayout = new QHBoxLayout();
    auto* botaoCopiar = new QPushButton("📋 Copiar");
    pimpl_->botaoExportar = new QPushButton("💾 Exportar Transcrição ▾");
    
    // Menu Dropdown para o Botão Exportar
    auto* exportMenu = new QMenu(this);
    for (int i = 0; i < formatos.size(); ++i) {
        auto* action = exportMenu->addAction("Exportar como " + formatos[i]);
        connect(action, &QAction::triggered, this, [this, i]() {
            pimpl_->grupoFormatos->button(i)->setChecked(true);
            exportarTranscricao();
        });
    }
    pimpl_->botaoExportar->setMenu(exportMenu);
    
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
    
    // Conexões de exportação
    connect(botaoCopiar, &QPushButton::clicked, this, &JanelaPrincipal::copiarParaClipboard);
    connect(pimpl_->botaoExportar, &QPushButton::clicked, this, &JanelaPrincipal::exportarTranscricao);
    
    // Salvar preferência ao mudar rádio
    connect(pimpl_->grupoFormatos, &QButtonGroup::idClicked, [](int id) {
        QSettings().setValue("ui/ultimoFormato", id);
    });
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
        QMessageBox::warning(this, "Aceleração não Detectada", 
            "Usando CPU. A transcrição médica será significativamente mais lenta.");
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

void JanelaPrincipal::copiarParaClipboard() {
    int id = pimpl_->grupoFormatos->checkedId();
    if (pimpl_->formatadores.count(id)) {
        // Mock de segmentos para teste (será substituído pelos dados reais do motor)
        std::vector<IFormatador::Segmento> segmentos = {
            {0, "MÉDICO", pimpl_->editorTranscricao->toPlainText()}
        };
        
        QString formatado = pimpl_->formatadores[id]->formatar(segmentos, "Cópia Rápida");
        QGuiApplication::clipboard()->setText(formatado);
        
        QToolTip::showText(QCursor::pos(), "Copiado para área de transferência! ✅", this);
    }
}

void JanelaPrincipal::exportarTranscricao() {
    int id = pimpl_->grupoFormatos->checkedId();
    if (!pimpl_->formatadores.count(id)) return;
    
    auto& fmt = pimpl_->formatadores[id];
    QString path = QFileDialog::getSaveFileName(this, "Salvar Transcrição", 
        "transcricao_" + QDateTime::currentDateTime().toString("yyyyMMdd_hhmm"),
        fmt->nome() + ";;Todos os Arquivos (*)");
        
    if (!path.isEmpty()) {
        if (!path.endsWith("." + fmt->extensao())) path += "." + fmt->extensao();
        
        QFile file(path);
        if (file.open(QFile::WriteOnly | QFile::Text)) {
            // Mock de dados reais
            std::vector<IFormatador::Segmento> segmentos = {
                {0, "MÉDICO", pimpl_->editorTranscricao->toPlainText()}
            };
            
            QTextStream out(&file);
            out << fmt->formatar(segmentos, "Relatório Clínico");
            file.close();
            
            pimpl_->labelStatus->setText("Arquivo salvo: " + QFileInfo(path).fileName());
            QMessageBox::information(this, "Sucesso", "Transcrição exportada com sucesso! ✅");
        }
    }
}

void JanelaPrincipal::sobre() {}
