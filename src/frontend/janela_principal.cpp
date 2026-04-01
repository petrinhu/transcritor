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
#include <QTimer>
#include <QStandardPaths>
#include <QDir>
#include <QProgressBar>
#include <QListWidget>
#include <QCheckBox>
#include <QTemporaryFile>
#include <QKeyEvent>
#include <QInputDialog>

#include "backend/leitor_escritor_arquivos.hpp"
#include "backend/motor_diarizacao.hpp"
#include "frontend/lista_falantes.hpp"
#include "backend/capturador_audio.hpp"
#include "backend/motor_whisper.hpp"
#include "middleware/detector_gpu.hpp"
#include "middleware/normalizador_audio.hpp"
#include "middleware/processador_vad.hpp"
#include "middleware/supressor_ruido.hpp"
#include "mini_painel.hpp"
#include "utils/theme_manager.hpp"
#include "frontend/preview_audio.hpp"
#include "utils/criptografia.hpp"
#include "frontend/painel_configuracoes.hpp"
#include "middleware/gerenciador_dicionario.hpp"
#include "middleware/processador_comandos.hpp"
#include "middleware/sanitizador_medico.hpp"

#include "frontend/janela_ajuda.hpp"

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
    QProgressBar* indicadorVolume;
    QListWidget* listaHistorico;
    ListaFalantes* listaFalantes;
    QLabel* labelStatus;
    QLabel* labelBackend;
    QLabel* labelHardwareStatus;
    PreviewAudio* waveform;
    
    // Actions
    QAction* actGravar;
    QAction* actParar;
    QAction* actCopiar;
    QAction* actSalvar;
    QAction* actTema;
    QAction* actMini;
    QAction* actPrivacidade;
    QAction* actDicionario;
    QAction* actConfig;
    QAction* actSobre;
    QAction* actAjuda;
    QAction* actAbrir;

    // Componentes de Áudio e IA
    std::unique_ptr<CapturadorAudio> capturador;
    std::unique_ptr<MotorWhisper> motor;
    std::unique_ptr<NormalizadorAudio> normalizador;
    std::unique_ptr<ProcessadorVAD> vad;
    std::unique_ptr<MotorDiarizacao> diarizacao;
    std::unique_ptr<SupressorRuido> supressor;
    std::unique_ptr<ProcessadorComandos> comandos;
    std::unique_ptr<SanitizadorMedico> sanitizador;
    
    // UI Helpers
    ThemeManager* themeMgr;
    MiniPainel* miniPainel = nullptr;
    QButtonGroup* grupoFormatos;
    QPushButton* botaoExportar;
    QCheckBox* checkSalvarAudio;
    
    DetectorGPU detector;
    bool gravando;
    std::vector<float> bufferAudio;
    
    std::map<int, std::unique_ptr<IFormatador>> formatadores;

    // Auto-Recuperação
    QTimer* timerBackup;
    QTimer* timerHardware;
    const QString arquivoBackup = "session_recovery.enc";
};

JanelaPrincipal::JanelaPrincipal(QWidget* parent)
    : QMainWindow(parent)
    , pimpl_(std::make_unique<Impl>())
{
    pimpl_->gravando = false;
    pimpl_->themeMgr = new ThemeManager(this);
    
    pimpl_->capturador = std::make_unique<CapturadorAudio>(this);
    pimpl_->motor = std::make_unique<MotorWhisper>();
    pimpl_->normalizador = std::make_unique<NormalizadorAudio>(-16.0f);
    pimpl_->vad = std::make_unique<ProcessadorVAD>();
    pimpl_->vad->inicializar(16000);
    pimpl_->diarizacao = std::make_unique<MotorDiarizacao>();
    pimpl_->diarizacao->inicializar();
    pimpl_->supressor = std::make_unique<SupressorRuido>();
    pimpl_->supressor->inicializar(16000);
    pimpl_->comandos = std::make_unique<ProcessadorComandos>(this);
    pimpl_->sanitizador = std::make_unique<SanitizadorMedico>();
    
    pimpl_->formatadores[0] = std::make_unique<FormatadorMarkdown>();
    pimpl_->formatadores[1] = std::make_unique<FormatadorSRT>();
    pimpl_->formatadores[2] = std::make_unique<FormatadorTXT>();
    pimpl_->formatadores[3] = std::make_unique<FormatadorJSON>();
    pimpl_->formatadores[4] = std::make_unique<FormatadorPDF>();

    pimpl_->timerBackup = new QTimer(this);
    connect(pimpl_->timerBackup, &QTimer::timeout, this, &JanelaPrincipal::realizarBackupEmergencia);
    
    pimpl_->timerHardware = new QTimer(this);
    connect(pimpl_->timerHardware, &QTimer::timeout, this, &JanelaPrincipal::atualizarStatusHardware);
    pimpl_->timerHardware->start(2000);

    setupActions();
    setupUI();
    setupMenu();
    setupToolBar();
    setupConexoes();
    
    setWindowTitle("Voice Medical Transcriber");
    resize(1024, 768);
    verificarHardware();

    QTimer::singleShot(500, this, &JanelaPrincipal::verificarSessaoPerdida);
}

JanelaPrincipal::~JanelaPrincipal() = default;

void JanelaPrincipal::setupActions() {
    pimpl_->actGravar = new QAction("🎤 Gravar", this);
    pimpl_->actGravar->setShortcut(QKeySequence("Ctrl+R"));
    pimpl_->actGravar->setToolTip("Iniciar gravação de áudio");
    pimpl_->actGravar->setStatusTip("Inicia a captura de áudio para transcrição");
    connect(pimpl_->actGravar, &QAction::triggered, this, &JanelaPrincipal::iniciarGravacao);

    pimpl_->actParar = new QAction("⏹ Parar", this);
    pimpl_->actParar->setShortcut(QKeySequence("Ctrl+T"));
    pimpl_->actParar->setToolTip("Parar gravação");
    pimpl_->actParar->setStatusTip("Encerra a captura de áudio atual");
    pimpl_->actParar->setEnabled(false);
    connect(pimpl_->actParar, &QAction::triggered, this, &JanelaPrincipal::pararGravacao);

    pimpl_->actCopiar = new QAction("📋 Copiar", this);
    pimpl_->actCopiar->setShortcut(QKeySequence::Copy);
    pimpl_->actCopiar->setToolTip("Copiar transcrição");
    pimpl_->actCopiar->setStatusTip("Copia o texto do editor para a área de transferência");
    connect(pimpl_->actCopiar, &QAction::triggered, this, &JanelaPrincipal::copiarParaClipboard);

    pimpl_->actSalvar = new QAction("💾 Salvar...", this);
    pimpl_->actSalvar->setShortcut(QKeySequence::Save);
    pimpl_->actSalvar->setToolTip("Exportar transcrição");
    pimpl_->actSalvar->setStatusTip("Salva a transcrição em um arquivo");
    connect(pimpl_->actSalvar, &QAction::triggered, this, &JanelaPrincipal::exportarTranscricao);

    pimpl_->actTema = new QAction(pimpl_->themeMgr->themeIconName(), this);
    pimpl_->actTema->setToolTip("Alternar tema");
    pimpl_->actTema->setStatusTip("Alterna entre os temas Light, Dark e Automático");
    connect(pimpl_->actTema, &QAction::triggered, this, &JanelaPrincipal::alternarTema);

    pimpl_->actMini = new QAction("🗗 Mini-UI", this);
    pimpl_->actMini->setToolTip("Ativar modo compacto");
    pimpl_->actMini->setStatusTip("Minimiza a interface para um painel flutuante");
    connect(pimpl_->actMini, &QAction::triggered, this, &JanelaPrincipal::alternarModoMini);

    pimpl_->actPrivacidade = new QAction("🕶 Stealth", this);
    pimpl_->actPrivacidade->setShortcut(QKeySequence("Ctrl+P"));
    pimpl_->actPrivacidade->setToolTip("Modo Privacidade");
    pimpl_->actPrivacidade->setStatusTip("Desfoca o texto para ocultar informações sensíveis");
    pimpl_->actPrivacidade->setCheckable(true);
    connect(pimpl_->actPrivacidade, &QAction::triggered, this, &JanelaPrincipal::alternarPrivacidade);

    pimpl_->actDicionario = new QAction("📖 Dicionário", this);
    pimpl_->actDicionario->setShortcut(QKeySequence("Ctrl+D"));
    pimpl_->actDicionario->setToolTip("Editor de termos médicos");
    pimpl_->actDicionario->setStatusTip("Abre o editor para adicionar siglas e medicamentos");
    connect(pimpl_->actDicionario, &QAction::triggered, this, &JanelaPrincipal::adicionarTermoDicionario);

    pimpl_->actConfig = new QAction("⚙ Configurações", this);
    connect(pimpl_->actConfig, &QAction::triggered, this, &JanelaPrincipal::abrirConfiguracoes);

    pimpl_->actSobre = new QAction("ℹ Sobre", this);
    pimpl_->actSobre->setToolTip("Sobre o projeto");
    pimpl_->actSobre->setStatusTip("Mostra informações do autor, licença e tecnologias");
    connect(pimpl_->actSobre, &QAction::triggered, this, &JanelaPrincipal::sobre);

    pimpl_->actAjuda = new QAction("📖 Ajuda", this);
    pimpl_->actAjuda->setShortcut(QKeySequence("F1"));
    pimpl_->actAjuda->setToolTip("Guia de uso");
    pimpl_->actAjuda->setStatusTip("Abre o manual integrado e comandos de voz");
    connect(pimpl_->actAjuda, &QAction::triggered, this, &JanelaPrincipal::abrirAjuda);

    pimpl_->actAbrir = new QAction("📂 Abrir Áudio...", this);
    pimpl_->actAbrir->setShortcut(QKeySequence::Open);
    connect(pimpl_->actAbrir, &QAction::triggered, this, &JanelaPrincipal::abrirArquivo);
}

void JanelaPrincipal::setupToolBar() {
    auto* toolBar = addToolBar("Principal");
    toolBar->setMovable(false);
    toolBar->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    toolBar->setIconSize(QSize(24, 24));

    toolBar->addAction(pimpl_->actGravar);
    toolBar->addAction(pimpl_->actParar);
    toolBar->addSeparator();
    toolBar->addAction(pimpl_->actCopiar);
    toolBar->addAction(pimpl_->actSalvar);
    toolBar->addSeparator();
    toolBar->addAction(pimpl_->actDicionario);
    toolBar->addAction(pimpl_->actConfig);
    toolBar->addSeparator();
    toolBar->addAction(pimpl_->actMini);
    toolBar->addAction(pimpl_->actTema);
}

void JanelaPrincipal::setupUI() {
    auto* central = new QWidget(this);
    setCentralWidget(central);
    auto* mainLayout = new QVBoxLayout(central);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    // Splitter Central
    auto* splitter = new QSplitter(Qt::Horizontal);
    auto* sidebar = new QWidget();
    auto* sidebarLayout = new QVBoxLayout(sidebar);
    
    sidebarLayout->addWidget(new QLabel("<b>Histórico</b>"));
    pimpl_->listaHistorico = new QListWidget();
    sidebarLayout->addWidget(pimpl_->listaHistorico);
    
    sidebarLayout->addWidget(new QLabel("<b>Falantes</b>"));
    pimpl_->listaFalantes = new ListaFalantes(this);
    sidebarLayout->addWidget(pimpl_->listaFalantes);
    
    pimpl_->labelBackend = new QLabel("Hardware: CPU");
    sidebarLayout->addWidget(pimpl_->labelBackend);
    
    auto* container = new QWidget();
    auto* contentLayout = new QVBoxLayout(container);
    pimpl_->waveform = new PreviewAudio(this);
    pimpl_->waveform->setFixedHeight(100);
    pimpl_->editorTranscricao = new QTextEdit();
    pimpl_->editorTranscricao->setPlaceholderText("Aguardando gravação...");
    pimpl_->editorTranscricao->setFont(QFont("Inter", 11));
    contentLayout->addWidget(pimpl_->waveform);
    contentLayout->addWidget(pimpl_->editorTranscricao);
    
    splitter->addWidget(sidebar);
    splitter->addWidget(container);
    splitter->setStretchFactor(1, 4);
    mainLayout->addWidget(splitter);

    // Barra Inferior
    auto* bottomArea = new QFrame();
    bottomArea->setFixedHeight(130);
    auto* bottomLayout = new QHBoxLayout(bottomArea);
    
    auto* recordLayout = new QVBoxLayout();
    pimpl_->checkSalvarAudio = new QCheckBox("💾 Salvar arquivo de áudio");
    
    auto* recordRow = new QHBoxLayout();
    pimpl_->indicadorVolume = new QProgressBar();
    pimpl_->indicadorVolume->setOrientation(Qt::Vertical);
    pimpl_->indicadorVolume->setFixedSize(12, 100);
    pimpl_->indicadorVolume->setRange(0, 100);
    pimpl_->indicadorVolume->setTextVisible(false);
    pimpl_->indicadorVolume->setStyleSheet("QProgressBar::chunk { background-color: #27ae60; border-radius: 2px; }");

    auto* btnStack = new QVBoxLayout();
    pimpl_->botaoGravar = new QPushButton("🎤 Gravar");
    pimpl_->botaoGravar->setFixedSize(150, 45);
    pimpl_->botaoGravar->setToolTip("Clique para iniciar a gravação de áudio (Ctrl+R)");
    pimpl_->botaoGravar->setStyleSheet(
        "QPushButton { background-color: #27ae60; color: white; font-weight: bold; border-radius: 4px; }"
        "QPushButton:hover { background-color: #2ecc71; }"
        "QPushButton:pressed { background-color: #1e8449; }"
    );
    pimpl_->botaoParar = new QPushButton("⏹ Parar");
    pimpl_->botaoParar->setFixedSize(150, 45);
    pimpl_->botaoParar->setToolTip("Clique para parar ou pausar a gravação (Ctrl+T)");
    pimpl_->botaoParar->setEnabled(false);
    pimpl_->botaoParar->setStyleSheet(
        "QPushButton { background-color: #c0392b; color: white; font-weight: bold; border-radius: 4px; }"
        "QPushButton:hover { background-color: #e74c3c; }"
        "QPushButton:pressed { background-color: #962d22; }"
        "QPushButton:disabled { background-color: #7f8c8d; }"
    );
    btnStack->addWidget(pimpl_->botaoGravar);
    btnStack->addWidget(pimpl_->botaoParar);
    
    recordRow->addWidget(pimpl_->indicadorVolume);
    recordRow->addLayout(btnStack);
    
    recordLayout->addWidget(pimpl_->checkSalvarAudio);
    recordLayout->addLayout(recordRow);
    
    auto* exportBox = new QGroupBox("Exportar");
    auto* exportLayout = new QVBoxLayout(exportBox);
    auto* formatsLayout = new QHBoxLayout();
    pimpl_->grupoFormatos = new QButtonGroup(this);
    QStringList formatos = {"MD", "SRT", "TXT", "JSON", "PDF"};
    for (int i = 0; i < formatos.size(); ++i) {
        auto* rb = new QRadioButton(formatos[i]);
        rb->setToolTip(QString("Exportar em formato %1").arg(formatos[i]));
        pimpl_->grupoFormatos->addButton(rb, i);
        formatsLayout->addWidget(rb);
    }
    pimpl_->grupoFormatos->button(0)->setChecked(true);
    
    auto* btnLayout = new QHBoxLayout();
    auto* btnCopiar = new QPushButton("📋 Copiar");
    btnCopiar->setToolTip("Copiar texto para a área de transferência (Ctrl+C)");
    btnCopiar->setMinimumHeight(35);
    pimpl_->botaoExportar = new QPushButton("💾 Salvar ▾");
    pimpl_->botaoExportar->setToolTip("Exportar transcrição para o formato selecionado (Ctrl+S)");
    pimpl_->botaoExportar->setMinimumHeight(35);
    pimpl_->botaoExportar->setStyleSheet(
        "QPushButton { background-color: #3daee9; color: white; font-weight: bold; border-radius: 4px; }"
        "QPushButton:hover { background-color: #52b7ea; }"
        "QPushButton:pressed { background-color: #2a8abd; }"
    );
    btnLayout->addWidget(btnCopiar);
    btnLayout->addWidget(pimpl_->botaoExportar);
    
    exportLayout->addLayout(formatsLayout);
    exportLayout->addLayout(btnLayout);
    
    bottomLayout->addLayout(recordLayout);
    bottomLayout->addStretch();
    bottomLayout->addWidget(exportBox);
    mainLayout->addWidget(bottomArea);
    
    pimpl_->labelStatus = new QLabel("Pronto");
    pimpl_->labelHardwareStatus = new QLabel("");
    statusBar()->addPermanentWidget(pimpl_->labelHardwareStatus);
    statusBar()->addPermanentWidget(pimpl_->labelStatus);

    // Sync buttons with actions
    connect(pimpl_->botaoGravar, &QPushButton::clicked, pimpl_->actGravar, &QAction::trigger);
    connect(pimpl_->botaoParar, &QPushButton::clicked, pimpl_->actParar, &QAction::trigger);
    connect(btnCopiar, &QPushButton::clicked, pimpl_->actCopiar, &QAction::trigger);
    connect(pimpl_->botaoExportar, &QPushButton::clicked, pimpl_->actSalvar, &QAction::trigger);
}

void JanelaPrincipal::setupMenu() {
    auto* menuArquivo = menuBar()->addMenu("&Arquivo");
    menuArquivo->addAction(pimpl_->actAbrir);
    menuArquivo->addAction(pimpl_->actSalvar);
    menuArquivo->addSeparator();
    menuArquivo->addAction("Sair", QKeySequence::Quit, qApp, &QApplication::quit);

    auto* menuEditar = menuBar()->addMenu("&Editar");
    menuEditar->addAction(pimpl_->actCopiar);
    menuEditar->addAction("Limpar", pimpl_->editorTranscricao, &QTextEdit::clear);
    
    auto* menuConfig = menuBar()->addMenu("&Configurações");
    menuConfig->addAction(pimpl_->actConfig);
    menuConfig->addAction(pimpl_->actDicionario);
    menuConfig->addAction(pimpl_->actTema);
    menuConfig->addAction(pimpl_->actMini);

    auto* menuAjuda = menuBar()->addMenu("&Ajuda");
    menuAjuda->addAction(pimpl_->actAjuda);
    menuAjuda->addAction(pimpl_->actSobre);
}

void JanelaPrincipal::setupConexoes() {
void JanelaPrincipal::onCapturaIniciada() {
    pimpl_->labelStatus->setText("🎤 Gravando...");
    pimpl_->botaoGravar->setEnabled(false);
    pimpl_->botaoParar->setEnabled(true);
    pimpl_->botaoGravar->setStyleSheet("background-color: #e74c3c; color: white; font-weight: bold; border-radius: 4px;"); // Vermelho para Parar
    pimpl_->botaoParar->setStyleSheet("background-color: #c0392b; color: white; font-weight: bold; border-radius: 4px;");
    pimpl_->actGravar->setEnabled(false);
    pimpl_->actParar->setEnabled(true);
}

void JanelaPrincipal::onCapturaParada() {
    pimpl_->labelStatus->setText("⏹ Parado");
    pimpl_->botaoGravar->setEnabled(true);
    pimpl_->botaoParar->setEnabled(false);
    pimpl_->botaoGravar->setStyleSheet("background-color: #27ae60; color: white; font-weight: bold; border-radius: 4px;"); // Verde para Gravar
    pimpl_->botaoParar->setStyleSheet("background-color: #c0392b; color: white; font-weight: bold; border-radius: 4px;");
    pimpl_->actGravar->setEnabled(true);
    pimpl_->actParar->setEnabled(false);
}

void JanelaPrincipal::onCapturaErro(const QString& mensagem) {
    pimpl_->labelStatus->setText("❗ Erro: " + mensagem);
    QMessageBox::critical(this, "Erro de Captura", mensagem);
}

void JanelaPrincipal::onDispositivoDesconectado() {
    pimpl_->labelStatus->setText("🔌 Dispositivo desconectado");
    QMessageBox::warning(this, "Dispositivo de Áudio", "O dispositivo de áudio foi desconectado.");
    pararGravacao();
}

    connect(pimpl_->comandos.get(), &ProcessadorComandos::pausarSolicitado, this, [this]() {
        if (pimpl_->gravando && !pimpl_->labelStatus->text().contains("Pausado")) {
            pimpl_->capturador->pausar();
            pimpl_->labelStatus->setText("⏸ Pausado (Voz)");
            pimpl_->botaoParar->setText("▶ Retomar");
            if (pimpl_->miniPainel) pimpl_->miniPainel->setGravando(false);
        }
    });

    connect(pimpl_->comandos.get(), &ProcessadorComandos::continuarSolicitado, this, [this]() {
        if (pimpl_->gravando && pimpl_->labelStatus->text().contains("Pausado")) {
            pimpl_->capturador->retomar();
            pimpl_->labelStatus->setText("🎤 Gravando...");
            pimpl_->botaoParar->setText("⏹ Parar");
            if (pimpl_->miniPainel) pimpl_->miniPainel->setGravando(true);
        }
    });

    connect(pimpl_->comandos.get(), &ProcessadorComandos::apagarUltimaSolicitado, this, [this]() {
        QTextCursor cursor = pimpl_->editorTranscricao->textCursor();
        cursor.movePosition(QTextCursor::End);
        cursor.select(QTextCursor::BlockUnderCursor);
        cursor.removeSelectedText();
        // Se após a remoção houver uma linha em branco no final, remova-a também
        cursor.movePosition(QTextCursor::End);
        if (pimpl_->editorTranscricao->toPlainText().endsWith('\n')) {
             cursor.deletePreviousChar();
        }
        pimpl_->editorTranscricao->setTextCursor(cursor);
        pimpl_->labelStatus->setText("🗑 Última frase removida");
        QTimer::singleShot(2000, this, [this]() { 
            if (pimpl_->gravando && !pimpl_->labelStatus->text().contains("Pausado"))
                pimpl_->labelStatus->setText("🎤 Gravando..."); 
        });
    });

    connect(pimpl_->capturador.get(), &CapturadorAudio::amostrasProntas, this, [this](const std::vector<int16_t>& amostrasInt) {
        std::vector<float> amostrasFloat(amostrasInt.size());
        for (size_t i = 0; i < amostrasInt.size(); ++i) amostrasFloat[i] = static_cast<float>(amostrasInt[i]) / 32768.0f;
        
        pimpl_->supressor->processar(amostrasFloat);
        pimpl_->normalizador->normalizar(amostrasFloat);
        pimpl_->waveform->atualizarFormaDeOnda(amostrasFloat);
        
        if (pimpl_->vad->detectarVoz(amostrasFloat)) {
            pimpl_->labelStatus->setText("🎤 Gravando...");
            pimpl_->bufferAudio.insert(pimpl_->bufferAudio.end(), amostrasFloat.begin(), amostrasFloat.end());
            
            if (pimpl_->bufferAudio.size() > 16000 * 3) {
                auto embedding = pimpl_->diarizacao->extrairEmbedding(pimpl_->bufferAudio);
                auto falante = pimpl_->diarizacao->identificarFalante(embedding);
                pimpl_->listaFalantes->adicionarFalante(falante, (falante == "MÉDICO" ? Qt::blue : Qt::red));

                auto resultado = pimpl_->motor->transcrever(pimpl_->bufferAudio);
                if (resultado) {
                    QString textoProcessado = resultado->texto;
                    float confianca = resultado->confianca;
                    
                    // 1. Processar Comandos de Voz (Estruturais e de Ação)
                    textoProcessado = pimpl_->comandos->processar(textoProcessado);
                    
                    if (!textoProcessado.isEmpty()) {
                        // 2. Sanitização Médica (Siglas e Pontuação automática)
                        textoProcessado = pimpl_->sanitizador->processar(textoProcessado);
                        
                        pimpl_->editorTranscricao->append(QString("<b>[%1]</b>: %2").arg(falante, textoProcessado));
                        
                        // Atualizar indicador de confiança (ID 60)
                        int confPercent = static_cast<int>(confianca * 100);
                        QString color = (confPercent > 80) ? "#27ae60" : (confPercent > 50 ? "#f39c12" : "#c0392b");
                        pimpl_->labelStatus->setText(QString("🎤 Gravando... <span style='color:%1;'>[Confiança: %2%]</span>").arg(color).arg(confPercent));
                    }
                    
                    pimpl_->bufferAudio.clear();
                }
            }
        } else {
            pimpl_->labelStatus->setText("⏹ Silêncio");
        }
    });
}

void JanelaPrincipal::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Space) {
        if (pimpl_->gravando) {
            bool estaPausado = pimpl_->labelStatus->text().contains("Pausado");
            if (estaPausado) {
                pimpl_->capturador->retomar();
                pimpl_->labelStatus->setText("🎤 Gravando...");
                pimpl_->botaoParar->setText("⏹ Parar");
            } else {
                pimpl_->capturador->pausar();
                pimpl_->labelStatus->setText("⏸ Pausado (Espaço para retomar)");
                pimpl_->botaoParar->setText("▶ Retomar");
            }
            if (pimpl_->miniPainel) pimpl_->miniPainel->setGravando(!estaPausado);
            return;
        }
    }
    QMainWindow::keyPressEvent(event);
}

void JanelaPrincipal::alternarModoMini() {
    if (!pimpl_->miniPainel) {
        pimpl_->miniPainel = new MiniPainel();
        connect(pimpl_->capturador.get(), &CapturadorAudio::nivelVolume, pimpl_->miniPainel, &MiniPainel::atualizarVolume);
        connect(pimpl_->miniPainel, &MiniPainel::solicitarGravacao, this, &JanelaPrincipal::iniciarGravacao);
        connect(pimpl_->miniPainel, &MiniPainel::solicitarParada, this, &JanelaPrincipal::pararGravacao);
        connect(pimpl_->miniPainel, &MiniPainel::solicitarRestaurar, this, [this]() {
            pimpl_->miniPainel->hide();
            this->show();
        });
    }
    pimpl_->miniPainel->setGravando(pimpl_->gravando);
    pimpl_->miniPainel->show();
    this->hide();
}

void JanelaPrincipal::verificarHardware() {
    pimpl_->labelBackend->setText("<b>Hardware:</b> " + pimpl_->detector.getNomeBackend());
}

void JanelaPrincipal::iniciarGravacao() {
    if (pimpl_->capturador->iniciar()) {
        pimpl_->gravando = true;
        pimpl_->actGravar->setEnabled(false);
        pimpl_->actParar->setEnabled(true);
        pimpl_->botaoGravar->setEnabled(false);
        pimpl_->botaoParar->setEnabled(true);
        pimpl_->editorTranscricao->clear();
        pimpl_->bufferAudio.clear();
        pimpl_->timerBackup->start(30000);
    }
}

void JanelaPrincipal::pararGravacao() {
    pimpl_->capturador->parar();
    pimpl_->timerBackup->stop();
    pimpl_->gravando = false;
    pimpl_->actGravar->setEnabled(true);
    pimpl_->actParar->setEnabled(false);
    pimpl_->botaoGravar->setEnabled(true);
    pimpl_->botaoParar->setEnabled(false);
    pimpl_->labelStatus->setText("Pronto");
}

void JanelaPrincipal::realizarBackupEmergencia() {
    if (!pimpl_->gravando || pimpl_->editorTranscricao->toPlainText().isEmpty()) return;
    Criptografia cripto;
    QTemporaryFile tempFile;
    if (tempFile.open()) {
        tempFile.write(pimpl_->editorTranscricao->toPlainText().toUtf8());
        tempFile.close();
        cripto.criptografarArquivo(tempFile.fileName(), QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/" + pimpl_->arquivoBackup);
    }
}

void JanelaPrincipal::verificarSessaoPerdida() {
    QString path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/" + pimpl_->arquivoBackup;
    if (QFile::exists(path)) {
        if (QMessageBox::question(this, "Recuperação", "Deseja recuperar a última sessão?") == QMessageBox::Yes) {
            Criptografia cripto;
            QByteArray dados = cripto.descriptografarArquivo(path);
            if (!dados.isEmpty()) pimpl_->editorTranscricao->setPlainText(QString::fromUtf8(dados));
        }
        QFile::remove(path);
    }
}

void JanelaPrincipal::alternarTema() { 
    pimpl_->themeMgr->nextTheme(); 
    pimpl_->actTema->setText(pimpl_->themeMgr->themeIconName());
}

void JanelaPrincipal::abrirConfiguracoes() {
    PainelConfiguracoes dialog(this);
    dialog.exec();
}

void JanelaPrincipal::adicionarTermoDicionario() {
    QStringList opcoes = {"Sigla", "Medicamento"};
    bool ok;
    QString tipo = QInputDialog::getItem(this, "Adicionar ao Dicionário", "Tipo:", opcoes, 0, false, &ok);
    if (!ok) return;

    GerenciadorDicionario dict;
    if (tipo == "Sigla") {
        QString sigla = QInputDialog::getText(this, "Nova Sigla", "Sigla (ex: PA):", QLineEdit::Normal, "", &ok);
        if (!ok || sigla.isEmpty()) return;
        QString significado = QInputDialog::getText(this, "Nova Sigla", "Significado:", QLineEdit::Normal, "", &ok);
        if (!ok || significado.isEmpty()) return;
        
        if (dict.adicionarSigla(sigla, significado)) {
            QMessageBox::information(this, "Sucesso", "Sigla adicionada. Reinicie a gravação para aplicar.");
        }
    } else {
        QString nome = QInputDialog::getText(this, "Novo Medicamento", "Nome:", QLineEdit::Normal, "", &ok);
        if (!ok || nome.isEmpty()) return;
        
        if (dict.adicionarMedicamento(nome)) {
            QMessageBox::information(this, "Sucesso", "Medicamento cadastrado.");
        }
    }
}

void JanelaPrincipal::copiarParaClipboard() { 
    QGuiApplication::clipboard()->setText(pimpl_->editorTranscricao->toPlainText());
    QToolTip::showText(QCursor::pos(), "Copiado! ✅", this);
}

void JanelaPrincipal::sobre() {
    QMessageBox::about(this, "Sobre o Transcritor Médico",
        "<h2>🩺 Transcritor Médico (voice-medical-transcriber)</h2>"
        "<p><b>Autor:</b> Dr. Petrus Silva Costa<br>"
        "<b>Início do Projeto:</b> 29/03/2026<br>"
        "<b>Licença:</b> PolyForm Noncommercial License 1.0.0 (Uso restrito)<br>"
        "<b>Tecnologias:</b> C++20 / Qt6 / whisper.cpp / ONNX Runtime</p>"
        "<hr>"
        "<p>Transcritor local de alta performance com diarização e supressão de ruído neural.<br>"
        "Focado em privacidade médica (LGPD) e produtividade clínica.</p>"
        "<p><b>Contato:</b> <a href='mailto:psilva.md@gmail.com'>psilva.md@gmail.com</a><br>"
        "<b>Repositório:</b> <a href='https://codeberg.org/drpetrus/voice-medical-transcriber'>Codeberg (Forks & Sugestões)</a></p>");
}
void JanelaPrincipal::abrirArquivo() {}
void JanelaPrincipal::exportarTranscricao() {
    QString texto = pimpl_->editorTranscricao->toPlainText();
    if (texto.isEmpty()) {
        QMessageBox::warning(this, "Aviso", "Não há texto para exportar.");
        return;
    }

    QSettings settings("VoiceMedical", "Transcritor");
    QString tipo = settings.value("ui/tipo_pasta_saida", "padrao").toString();
    QString pasta;
    
    if (tipo == "desktop") {
        pasta = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    } else if (tipo == "custom") {
        pasta = settings.value("ui/pasta_saida", QDir::homePath()).toString();
    } else {
        pasta = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    }

    int idFormato = pimpl_->grupoFormatos->checkedId();
    if (idFormato < 0) idFormato = 0; // Default to MD

    QString extension = "txt";
    if (pimpl_->formatadores.count(idFormato)) {
        extension = pimpl_->formatadores[idFormato]->extensao();
    }

    QString timestamp = QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss");
    QString fileName = QString("Transcricao_%1.%2").arg(timestamp, extension);
    QString filePath = QDir(pasta).filePath(fileName);

    // Como no momento o editor contém o texto final já processado e sem os segmentos estruturados,
    // faremos uma exportação direta do conteúdo do editor para os formatos básicos.
    // Em uma versão futura, usaremos pimpl_->segmentos para formatar adequadamente.
    
    QFile file(filePath);
    if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QTextStream out(&file);
        out << texto;
        file.close();
        QMessageBox::information(this, "Sucesso", "Arquivo exportado com sucesso em:\n" + filePath);
    } else {
        QMessageBox::critical(this, "Erro", "Falha ao criar o arquivo em:\n" + filePath);
    }
}

void JanelaPrincipal::abrirAjuda() {
    JanelaAjuda ajuda(this);
    ajuda.exec();
}

#include <QGraphicsBlurEffect>
#include <fstream>
#include <sstream>

void JanelaPrincipal::atualizarStatusHardware() {
    static long long lastUser = 0, lastUserLow = 0, lastSys = 0, lastIdle = 0;
    long long user = 0, userLow = 0, sys = 0, idle = 0;
    
    std::ifstream file("/proc/stat");
    std::string line;
    if (std::getline(file, line)) {
        std::stringstream ss(line);
        std::string cpu;
        ss >> cpu >> user >> userLow >> sys >> idle;
    }
    
    double percent = 0;
    long long totalDiff = (user - lastUser) + (userLow - lastUserLow) + (sys - lastSys);
    long long idleDiff = (idle - lastIdle);
    
    if (totalDiff + idleDiff > 0) {
        percent = (static_cast<double>(totalDiff) / (totalDiff + idleDiff)) * 100.0;
    }
    
    lastUser = user; lastUserLow = userLow; lastSys = sys; lastIdle = idle;

    QString gpu = pimpl_->detector.getNomeBackend();
    pimpl_->labelHardwareStatus->setText(QString("💻 CPU: %1% | 🚀 GPU: %2  ").arg(static_cast<int>(percent)).arg(gpu));
}

void JanelaPrincipal::alternarPrivacidade() {
    if (pimpl_->actPrivacidade->isChecked()) {
        auto* blur = new QGraphicsBlurEffect(this);
        blur->setBlurRadius(10);
        pimpl_->editorTranscricao->setGraphicsEffect(blur);
        pimpl_->labelStatus->setText("🕶 Modo Stealth Ativo");
    } else {
        pimpl_->editorTranscricao->setGraphicsEffect(nullptr);
        if (pimpl_->gravando) pimpl_->labelStatus->setText("🎤 Gravando...");
        else pimpl_->labelStatus->setText("Pronto");
    }
}
