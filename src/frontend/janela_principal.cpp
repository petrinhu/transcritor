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
    PreviewAudio* waveform;
    
    // Componentes de Áudio e IA
    std::unique_ptr<CapturadorAudio> capturador;
    std::unique_ptr<MotorWhisper> motor;
    std::unique_ptr<NormalizadorAudio> normalizador;
    std::unique_ptr<ProcessadorVAD> vad;
    std::unique_ptr<MotorDiarizacao> diarizacao;
    std::unique_ptr<SupressorRuido> supressor;
    
    // UI Helpers
    ThemeManager* themeMgr;
    QToolButton* botaoTema;
    QToolButton* botaoMini;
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
    
    pimpl_->formatadores[0] = std::make_unique<FormatadorMarkdown>();
    pimpl_->formatadores[1] = std::make_unique<FormatadorSRT>();
    pimpl_->formatadores[2] = std::make_unique<FormatadorTXT>();
    pimpl_->formatadores[3] = std::make_unique<FormatadorJSON>();
    pimpl_->formatadores[4] = std::make_unique<FormatadorPDF>();

    pimpl_->timerBackup = new QTimer(this);
    connect(pimpl_->timerBackup, &QTimer::timeout, this, &JanelaPrincipal::realizarBackupEmergencia);
    
    setupUI();
    setupMenu();
    setupConexoes();
    
    setWindowTitle("Voice Medical Transcriber");
    resize(1024, 768);
    verificarHardware();

    QTimer::singleShot(500, this, &JanelaPrincipal::verificarSessaoPerdida);
}

JanelaPrincipal::~JanelaPrincipal() = default;

void JanelaPrincipal::setupUI() {
    auto* central = new QWidget(this);
    setCentralWidget(central);
    auto* mainLayout = new QVBoxLayout(central);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    // Barra Superior
    auto* topBar = new QFrame();
    topBar->setFixedHeight(60);
    auto* topLayout = new QHBoxLayout(topBar);
    auto* labelTitulo = new QLabel("<b>VOICE MEDICAL</b> | Transcritor");
    labelTitulo->setStyleSheet("font-size: 16px; color: #3daee9;");
    
    pimpl_->botaoTema = new QToolButton();
    pimpl_->botaoTema->setText("🌓 Tema");
    
    pimpl_->botaoMini = new QToolButton();
    pimpl_->botaoMini->setText("🗗 Mini");
    
    auto* botaoDict = new QToolButton();
    botaoDict->setText("📖 Dicionário");
    connect(botaoDict, &QToolButton::clicked, this, &JanelaPrincipal::adicionarTermoDicionario);
    
    topLayout->addWidget(labelTitulo);
    topLayout->addStretch();
    topLayout->addWidget(botaoDict);
    topLayout->addWidget(pimpl_->botaoMini);
    topLayout->addWidget(pimpl_->botaoTema);
    mainLayout->addWidget(topBar);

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
    pimpl_->botaoGravar->setStyleSheet("background-color: #27ae60; color: white; font-weight: bold;");
    pimpl_->botaoParar = new QPushButton("⏹ Parar");
    pimpl_->botaoParar->setFixedSize(150, 45);
    pimpl_->botaoParar->setEnabled(false);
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
        pimpl_->grupoFormatos->addButton(rb, i);
        formatsLayout->addWidget(rb);
    }
    pimpl_->grupoFormatos->button(0)->setChecked(true);
    
    auto* btnLayout = new QHBoxLayout();
    auto* btnCopiar = new QPushButton("📋 Copiar");
    pimpl_->botaoExportar = new QPushButton("💾 Salvar ▾");
    btnLayout->addWidget(btnCopiar);
    btnLayout->addWidget(pimpl_->botaoExportar);
    
    exportLayout->addLayout(formatsLayout);
    exportLayout->addLayout(btnLayout);
    
    bottomLayout->addLayout(recordLayout);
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
    connect(pimpl_->botaoMini, &QToolButton::clicked, this, &JanelaPrincipal::alternarModoMini);
    
    connect(pimpl_->capturador.get(), &CapturadorAudio::nivelVolume, this, [this](float nivel) {
        pimpl_->indicadorVolume->setValue(static_cast<int>(nivel * 100));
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

                auto texto = pimpl_->motor->transcrever(pimpl_->bufferAudio);
                if (texto) {
                    pimpl_->editorTranscricao->append(QString("<b>[%1]</b>: %2").arg(falante, *texto));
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

void JanelaPrincipal::alternarTema() { pimpl_->themeMgr->nextTheme(); }
void JanelaPrincipal::abrirConfiguracoes() { QMessageBox::information(this, "Configurações", "O painel de configurações completas será implementado na Sprint 4."); }
#include <QInputDialog>
#include "middleware/gerenciador_dicionario.hpp"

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
void JanelaPrincipal::abrirArquivo() {}
void JanelaPrincipal::exportarTranscricao() {}
void JanelaPrincipal::sobre() {}
