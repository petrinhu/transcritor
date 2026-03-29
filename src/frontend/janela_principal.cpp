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
#include <QCheckBox>
#include <QSettings>
#include <QClipboard>
#include <QToolTip>

// Headers de Backend/Middleware
#include "backend/capturador_audio.hpp"
#include "backend/motor_whisper.hpp"
#include "middleware/detector_gpu.hpp"
#include "middleware/normalizador_audio.hpp"
#include "middleware/processador_vad.hpp"
#include "utils/theme_manager.hpp"
#include "frontend/preview_audio.hpp"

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
    PreviewAudio* waveform;
    
    // Componentes de Áudio e IA
    std::unique_ptr<CapturadorAudio> capturador;
    std::unique_ptr<MotorWhisper> motor;
    std::unique_ptr<NormalizadorAudio> normalizador;
    std::unique_ptr<ProcessadorVAD> vad;
    
    // UI Helpers
    ThemeManager* themeMgr;
    QToolButton* botaoTema;
    QButtonGroup* grupoFormatos;
    QPushButton* botaoExportar;
    
    DetectorGPU detector;
    bool gravando;
    std::vector<float> bufferAudio; // Buffer para acumular fala
    
    std::map<int, std::unique_ptr<IFormatador>> formatadores;
};

JanelaPrincipal::JanelaPrincipal(QWidget* parent)
    : QMainWindow(parent)
    , pimpl_(std::make_unique<Impl>())
{
    pimpl_->gravando = false;
    pimpl_->themeMgr = new ThemeManager(this);
    
    // Inicialização dos componentes core
    pimpl_->capturador = std::make_unique<CapturadorAudio>(this);
    pimpl_->motor = std::make_unique<MotorWhisper>();
    pimpl_->normalizador = std::make_unique<NormalizadorAudio>(-16.0f);
    pimpl_->vad = std::make_unique<ProcessadorVAD>();
    pimpl_->vad->inicializar(16000);
    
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

    // Barra Superior
    auto* topBar = new QFrame();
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

    // Splitter Central
    auto* splitter = new QSplitter(Qt::Horizontal);
    
    // Sidebar
    auto* sidebar = new QWidget();
    auto* sidebarLayout = new QVBoxLayout(sidebar);
    sidebarLayout->addWidget(new QLabel("<b>Histórico</b>"));
    pimpl_->listaHistorico = new QListWidget();
    sidebarLayout->addWidget(pimpl_->listaHistorico);
    pimpl_->labelBackend = new QLabel("Hardware: CPU");
    sidebarLayout->addWidget(pimpl_->labelBackend);
    
    // Área Principal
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
    // Botões de Ação Principal
    auto* recordButtonsLayout = new QVBoxLayout();

    pimpl_->checkSalvarAudio = new QCheckBox("💾 Salvar arquivo de áudio");
    pimpl_->checkSalvarAudio->setToolTip("Se desmarcado, apenas o texto será mantido após o término.");

    // Carregar preferência
    QSettings settings;
    pimpl_->checkSalvarAudio->setChecked(settings.value("ui/salvarAudio", true).toBool());

    // Salvar preferência ao mudar
    connect(pimpl_->checkSalvarAudio, &QCheckBox::toggled, [](bool checked) {
        QSettings().setValue("ui/salvarAudio", checked);
    });

    pimpl_->botaoGravar = new QPushButton("🎤 Gravar");
    pimpl_->botaoGravar->setFixedSize(150, 45);
    pimpl_->botaoGravar->setStyleSheet("background-color: #27ae60; color: white; font-weight: bold;");

    pimpl_->botaoParar = new QPushButton("⏹ Parar");
    pimpl_->botaoParar->setFixedSize(150, 45);
    pimpl_->botaoParar->setEnabled(false);

    recordButtonsLayout->addWidget(pimpl_->checkSalvarAudio);
    recordButtonsLayout->addWidget(pimpl_->botaoGravar);
    recordButtonsLayout->addWidget(pimpl_->botaoParar);

    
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
    
    connect(btnCopiar, &QPushButton::clicked, this, &JanelaPrincipal::copiarParaClipboard);
}

void JanelaPrincipal::setupConexoes() {
    connect(pimpl_->botaoGravar, &QPushButton::clicked, this, &JanelaPrincipal::iniciarGravacao);
    connect(pimpl_->botaoParar, &QPushButton::clicked, this, &JanelaPrincipal::pararGravacao);
    connect(pimpl_->botaoTema, &QToolButton::clicked, this, &JanelaPrincipal::alternarTema);
    
    // Conexão do Áudio Bruto
    connect(pimpl_->capturador.get(), &CapturadorAudio::amostrasProntas, this, [this](const std::vector<int16_t>& amostrasInt) {
        // 1. Converter Int16 para Float32
        std::vector<float> amostrasFloat(amostrasInt.size());
        for (size_t i = 0; i < amostrasInt.size(); ++i) {
            amostrasFloat[i] = static_cast<float>(amostrasInt[i]) / 32768.0f;
        }
        
        // 2. Normalizar Volume
        pimpl_->normalizador->normalizar(amostrasFloat);
        
        // 3. Atualizar Waveform
        pimpl_->waveform->atualizarFormaDeOnda(amostrasFloat);
        
        // 4. Detecção de Voz (VAD)
        bool temVoz = pimpl_->vad->detectarVoz(amostrasFloat);
        
        if (temVoz) {
            pimpl_->labelStatus->setText("🎤 Detectando fala...");
            pimpl_->bufferAudio.insert(pimpl_->bufferAudio.end(), amostrasFloat.begin(), amostrasFloat.end());
            
            // Se acumulou mais de 3 segundos, tenta transcrição parcial
            if (pimpl_->bufferAudio.size() > 16000 * 3) {
                auto texto = pimpl_->motor->transcrever(pimpl_->bufferAudio);
                if (texto) {
                    pimpl_->editorTranscricao->append(*texto);
                    pimpl_->bufferAudio.clear();
                }
            }
        } else {
            pimpl_->labelStatus->setText("⏹ Silêncio");
        }
    });
}

void JanelaPrincipal::verificarHardware() {
    QString backend = pimpl_->detector.getNomeBackend();
    pimpl_->labelBackend->setText("<b>Hardware:</b> " + backend);
}

void JanelaPrincipal::iniciarGravacao() {
    if (pimpl_->capturador->iniciar()) {
        pimpl_->gravando = true;
        pimpl_->botaoGravar->setEnabled(false);
        pimpl_->botaoParar->setEnabled(true);
        pimpl_->editorTranscricao->clear();
        pimpl_->bufferAudio.clear();
    }
}

void JanelaPrincipal::pararGravacao() {
    pimpl_->capturador->parar();
    pimpl_->gravando = false;
    pimpl_->botaoGravar->setEnabled(true);
    pimpl_->botaoParar->setEnabled(false);
    
    // Transcreve o que restou no buffer
    if (!pimpl_->bufferAudio.empty()) {
        auto texto = pimpl_->motor->transcrever(pimpl_->bufferAudio);
        if (texto) pimpl_->editorTranscricao->append(*texto);
        
        // Lógica de Salvamento Condicional
        if (pimpl_->checkSalvarAudio->isChecked()) {
            qDebug() << "JanelaPrincipal: Salvando arquivo de áudio criptografado (Simulado)";
            // Aqui chamaremos a compactação + criptografia nos próximos passos
        } else {
            qDebug() << "JanelaPrincipal: Descartando áudio conforme preferência do usuário.";
        }
        
        pimpl_->bufferAudio.clear();
    }
    pimpl_->labelStatus->setText("Pronto");
}

void JanelaPrincipal::alternarTema() { pimpl_->themeMgr->nextTheme(); }
void JanelaPrincipal::abrirConfiguracoes() { QMessageBox::information(this, "Config", "Em breve."); }
void JanelaPrincipal::abrirArquivo() {
    QString filtro = "Áudio Comum (*.wav *.mp3 *.ogg *.flac *.m4a *.aac *.wma *.aiff *.opus *.webm);;"
                     "WAV (*.wav);;MP3 (*.mp3);;Todos os Arquivos (*)";
    
    QString caminho = QFileDialog::getOpenFileName(this, "Importar Áudio para Transcrição", "", filtro);
    
    if (caminho.isEmpty()) return;

    pimpl_->labelStatus->setText("⌛ Importando e decodificando áudio...");
    QApplication::setOverrideCursor(Qt::WaitCursor);

    // 1. Decodificar áudio via FFmpeg
    LeitorEscritorArquivos leitor;
    std::vector<float> amostras = leitor.carregarAudio(caminho);

    if (amostras.empty()) {
        QApplication::restoreOverrideCursor();
        QMessageBox::critical(this, "Erro", "Não foi possível decodificar o arquivo de áudio selecionado.");
        pimpl_->labelStatus->setText("Pronto");
        return;
    }

    // 2. Transcrever
    pimpl_->labelStatus->setText("🧠 Transcrevendo áudio importado...");
    pimpl_->editorTranscricao->clear();
    pimpl_->editorTranscricao->append("<i>--- Transcrição de arquivo: " + QFileInfo(caminho).fileName() + " ---</i>\n");

    auto resultado = pimpl_->motor->transcrever(amostras);
    
    QApplication::restoreOverrideCursor();

    if (resultado) {
        pimpl_->editorTranscricao->append(*resultado);
        pimpl_->labelStatus->setText("Transcrição concluída ✅");
        QMessageBox::information(this, "Sucesso", "Arquivo processado com sucesso!");
    } else {
        QMessageBox::warning(this, "Aviso", "O motor de IA não retornou texto para este arquivo.");
        pimpl_->labelStatus->setText("Falha na transcrição");
    }
}
void JanelaPrincipal::copiarParaClipboard() { 
    QGuiApplication::clipboard()->setText(pimpl_->editorTranscricao->toPlainText());
    QToolTip::showText(QCursor::pos(), "Copiado! ✅", this);
}
void JanelaPrincipal::exportarTranscricao() {}
void JanelaPrincipal::sobre() {}
:sobre() {}
