#include "frontend/janela_principal.hpp"
#include "app/app_bootstrap.hpp"
#include "foundation/foundation.hpp"
#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QClipboard>
#include <QDebug>
#include <QDialog>          // ID-76: dialog customizado de crash recovery
#include <QDialogButtonBox> // ID-76: Retomar (AcceptRole) / Descartar (RejectRole)
#include <QDir>
#include <QFileDialog>
#include <QFileInfo> // ID-76: tamanho original do slot p/ wipe pré-remove
#include <QFrame>
#include <QGraphicsEffect>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QIcon> // ID-76: pixmap do ícone de aviso no dialog
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollBar> // ID-347: rolar o editor ao fim na atualização da linha provisória
#include <QSettings>
#include <QSplitter>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStyle> // ID-76: SP_MessageBoxWarning via standardIcon
#include <QTemporaryFile>
#include <QTextEdit>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QToolTip>
#include <QVBoxLayout>

#include "backend/motor_whisper.hpp"             // ID-306: avaliarModeloNaGpu (consulta pura)
#include "foundation/IAudioCaptura.hpp"          // ID-230: porta QObject (connect tipado)
#include "foundation/IProcessadorComandos.hpp"   // ID-183: porta só-sinais
#include "frontend/dialogo_modelo_gpu.hpp"       // ID-306: diálogo pré-gravação de ajuste GPU
#include "frontend/dialogo_revisao_falantes.hpp" // ID-293b: diálogo modal bloqueante
#include "frontend/gate_revisao_falantes.hpp"    // ID-293b: gate de revisão NO export
#include "frontend/linha_provisoria.hpp"         // ID-347: estado da linha provisória ao vivo
#include "frontend/lista_falantes.hpp"
#include "frontend/politica_modelo_gpu.hpp" // ID-306: política de decisão GPU/CPU pré-gravação
// capturador_audio.hpp removido — JanelaPrincipal acessa IAudioCaptura via Foundation (DIP)
// motor_*.hpp aqui: composition root — factories usadas no EngineRegistry
#include "controle_max_falantes.hpp" // BUG 3: ajuste rápido de máx. falantes pré-gravação
#include "frontend/painel_configuracoes.hpp"
#include "frontend/preview_audio.hpp"
#include "mini_painel.hpp"
#include "utils/criptografia.hpp"
#include "utils/theme_manager.hpp"
// middleware/gerenciador_dicionario.hpp — removido (A02: dead include, usa IGerenciadorDicionario)
#include "foundation/IGerenciadorDicionario.hpp"
// middleware/processador_comandos.hpp — removido (A02: dead include, usa IProcessadorComandos)
// middleware/sanitizador_medico.hpp — removido (A02: dead include, usado via Foundation)
#include "app/controlador_export.hpp" // W5 ID-185 Fase 2: lógica de export extraída
#include "frontend/dialogo_sessao.hpp"
#include "frontend/doctor_lock.hpp"
#include "middleware/anonimizador_lgpd.hpp"
#include "middleware/seletor_engine.hpp"
#include "utils/logger.hpp"

#include "backend/gerenciador_banco.hpp"
#include "frontend/janela_ajuda.hpp"
// backend/resolvedor_chave_mestra.hpp — removido (A02: dead include, no AppBootstrap)
// middleware/alias_map_lru_cache.hpp — removido (A02: dead include, no AppBootstrap)
#include "foundation/IAliasMapCache.hpp"
#include "frontend/reconciliador_falantes.hpp" // ID-293c: redirect reversível de merge
#include "frontend/setup_wizard.hpp"
#include "utils/settings_keys.hpp"
#include <QFutureWatcher>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QtConcurrent/QtConcurrent>
#include <algorithm> // ID-45: std::max para clamp do intervalo de auto-save
#include <fstream>
#include <sstream>

// Headers de Formatação
#include "utils/formatador_json.hpp"
#include "utils/formatador_markdown.hpp"
#include "utils/formatador_pdf.hpp"
#include "utils/formatador_srt.hpp"
#include "utils/formatador_txt.hpp"
#include <openssl/crypto.h>
#include <openssl/rand.h>

// ID-27-29 / ID-304: paleta de cores para falantes (file-local, não acessível de fora).
// Tons MÉDIOS escolhidos para contraste legível em AMBOS os temas — sobre o fundo claro
// do QTextEdit (#fcfcfc, breeze_light) E o escuro (#232629, breeze_dark). A paleta antiga
// usava Qt::blue (#0000ff, ilegível no escuro) e verde claro (#5cd674, fraco no claro);
// só funcionava no tema escuro. Cada tom aqui tem luminância intermediária, garantindo
// distinção entre falantes sem depender do tema do sistema.
namespace {
static const QList<QColor> kPaletaFalantes = {QColor("#2a82da"), QColor("#2e9e5b"),
                                              QColor("#c0703a"), QColor("#9b59b6"),
                                              QColor("#c19c1e"), QColor("#cc4a86")};

// LGPD: zera chaves e valores de um QMap<QString,QString> antes de clear().
// const_cast nas chaves é seguro aqui: clear() vem imediatamente depois,
// então a invariante da BST nunca é usada novamente com os dados corrompidos.
static void zeroarMapPII(QMap<QString, QString>& map) {
    for (auto it = map.begin(); it != map.end(); ++it) {
        const_cast<QString&>(it.key()).fill(QChar(0));
        it.value().fill(QChar(0));
    }
    map.clear();
}
} // namespace

struct JanelaPrincipal::Impl {
    QTextEdit* editorTranscricao = nullptr;
    QPushButton* botaoGravar = nullptr;
    QPushButton* botaoParar = nullptr;
    QProgressBar* indicadorVolume = nullptr;
    QListWidget* listaHistorico = nullptr;
    ListaFalantes* listaFalantes = nullptr;
    QLabel* labelStatus = nullptr;
    QLabel* labelBackend = nullptr;
    QLabel* labelHardwareStatus = nullptr;
    PreviewAudio* waveform = nullptr;

    QAction* actGravar = nullptr;
    QAction* actParar = nullptr;
    QAction* actCopiar = nullptr;
    QAction* actSalvar = nullptr;
    QAction* actExportDiarizado = nullptr; // ID-SDD-TASK3: exportar SRT + TXT em par
    QAction* actTema = nullptr;
    QAction* actMini = nullptr;
    QAction* actPrivacidade = nullptr;
    QAction* actDicionario = nullptr;
    QAction* actConfig = nullptr;
    QAction* actSobre = nullptr;
    QAction* actAjuda = nullptr;
    QAction* actAbrir = nullptr;

    // W5 ID-185: composição extraída para AppBootstrap. Estes ponteiros são
    // NÃO-owning — apontam para objetos cujo dono é o AppBootstrap (bootstrapOwned_
    // no ctor legado, ou o bootstrap externo no ctor por injeção).
    IFoundation* foundation = nullptr; // antes unique_ptr<Foundation>; usos são via interface
    ThemeManager* themeMgr = nullptr;
    std::unique_ptr<MiniPainel>
        miniPainel;                    // ID-192: owned; raw sem dono vazava no destrutor do Impl
    DoctorLock* doctorLock_ = nullptr; // ID-18+19: DoctorLock para calibração de médico
    QButtonGroup* grupoFormatos = nullptr;
    QPushButton* botaoExportar = nullptr;
    QCheckBox* checkSalvarAudio = nullptr;
    ControleMaxFalantes* controleMaxFalantes = nullptr; // BUG 3: ajuste rápido pré-gravação

    bool gravando = false;
    bool sessaoSuja_ = false; // ID-46: dirty flag — true = novos segmentos desde o último backup

    // ID-347: estado da linha provisória ao vivo (texto parcial de decode intermediário).
    // Espelha "o último bloco do editor é o provisório?"; a remoção/inserção do bloco no
    // QTextEdit é dirigida por esta máquina de estado pura (headless-testável).
    LinhaProvisoria linhaProvisoria_;

    // ID-306: nome do modelo para o qual o médico já decidiu o ajuste GPU nesta
    // sessão (escolheu CPU). Evita repetir o diálogo a cada gravação. Reavaliado
    // quando o modelo selecionado muda (a igualdade falha → pergunta de novo).
    QString escolhaGpuFeitaPara_;
    std::map<int, std::unique_ptr<IFormatador>> formatadores;

    QTimer* timerBackup = nullptr;
    QTimer* timerHardware = nullptr;
    const QString arquivoBackup = "session_recovery.enc";
    ICriptografia* criptoBkp_ = nullptr; // W5 ID-185: não-owning (dono = AppBootstrap)

    // ID-124: estado persistente para cálculo de delta de CPU (lido em worker thread)
    long long cpuLastUser = 0;
    long long cpuLastUserLow = 0;
    long long cpuLastSys = 0;
    long long cpuLastIdle = 0;

    // ID-125: instância única de blur — criada lazily, Qt toma ownership via setGraphicsEffect
    QGraphicsBlurEffect* blurEffect_ = nullptr;

    // ID-27-28-29: data model for session display
    QVector<SegmentoTranscricao> segmentosExibidos_;
    QMap<QString, QString> aliasesAtuais_;
    // ID-293c: redirect REVERSÍVEL de merge (origem→destino). Aplicado só na
    // resolução do falante na renderização/export; nunca reescreve os segmentos.
    QMap<QString, QString> redirectsFalante_;
    QStringList pilhaMerges_;              // ordem dos merges para "desfazer último"
    IAliasMapCache* aliasCache_ = nullptr; // não-owning (dono = AppBootstrap)
    int sessaoAtualId_ = -1;
    int paletteIdx_ = 0;

    // W5 ID-185: banco SQLite cifrado — não-owning. Concreto (não a porta) porque
    // iniciarGravacao() lê sessaoAtualId(), método fora de IRepositorioSessao (ISP ≤5).
    // O acoplamento ao concreto já existia antes da extração; não foi introduzido aqui.
    GerenciadorBanco* banco_ = nullptr;

    // ID-156: dicionário acessado pela porta (DIP). W5 ID-185: não-owning.
    IGerenciadorDicionario* dicionario_ = nullptr;

    // W5 ID-185: composition root owned apenas pelo ctor legado JanelaPrincipal().
    // O ctor por injeção deixa isto nulo (o bootstrap externo é o dono).
    std::unique_ptr<AppBootstrap> bootstrapOwned_;

    // W5 ID-185 Fase 2: lógica de export (formatar→mascarar PII→gravar) extraída de
    // exportarTranscricao(). Owned aqui; aponta para `formatadores` (o membro acima,
    // dono efetivo após o std::move do bootstrap). Construído nos ctors APÓS
    // `formatadores` estar populado. Os diálogos LGPD/QFileDialog seguem na janela.
    std::unique_ptr<ControladorExport> controladorExport_;
};

JanelaPrincipal::JanelaPrincipal(QWidget* parent)
    : QMainWindow(parent), pimpl_(std::make_unique<Impl>()) {
    // W5 ID-185: ctor legado é composition root auto-contido — cria e possui o bootstrap.
    pimpl_->bootstrapOwned_ = std::make_unique<AppBootstrap>();
    if (!pimpl_->bootstrapOwned_->montar())
        qCritical() << "JanelaPrincipal: keyring inacessível — modo degradado";

    // Wire ponteiros não-owning a partir do bootstrap.
    pimpl_->foundation = pimpl_->bootstrapOwned_->foundation();
    pimpl_->criptoBkp_ = pimpl_->bootstrapOwned_->criptoBackup();
    pimpl_->banco_ = dynamic_cast<GerenciadorBanco*>(pimpl_->bootstrapOwned_->repoSessao());
    pimpl_->aliasCache_ = pimpl_->bootstrapOwned_->aliasCache();
    pimpl_->dicionario_ = pimpl_->bootstrapOwned_->dicionario();
    pimpl_->formatadores = std::move(pimpl_->bootstrapOwned_->formatadores());

    // W5 ID-185 Fase 2: aponta para o mapa já movido para a janela (dono efetivo).
    pimpl_->controladorExport_ = std::make_unique<ControladorExport>(&pimpl_->formatadores);

    pimpl_->gravando = false;
    pimpl_->themeMgr = new ThemeManager(this);
    pimpl_->timerBackup = new QTimer(this);
    connect(pimpl_->timerBackup, &QTimer::timeout, this,
            &JanelaPrincipal::realizarBackupEmergencia);
    pimpl_->timerHardware = new QTimer(this);
    connect(pimpl_->timerHardware, &QTimer::timeout, this,
            &JanelaPrincipal::atualizarStatusHardware);
    pimpl_->timerHardware->start(2000);
    // ID-189: passa a porta de Foundation para o DoctorLock recusar calibração quando
    // estaAtiva()==true (sessão usando o mesmo capturador). W-M3 T4: passa também o
    // analisador pós-sessão (sidecar) — disponível => DoctorLock usa o modo "enroll"
    // assíncrono; ausente/indisponível => cai no caminho legado (CAM++ síncrono).
    // analisadorPosSessao() é do CONCRETO (fora da IFoundation, mesmo padrão de
    // tetoFalantesExcedido em setupConexoes) — daí o static_cast.
    pimpl_->doctorLock_ = new DoctorLock(
        pimpl_->foundation->diarizacao(), pimpl_->foundation->capturador(), pimpl_->foundation,
        this, static_cast<Foundation*>(pimpl_->foundation)->analisadorPosSessao());

    setupActions();
    setupUI();
    setupMenu();
    setupToolBar();
    setupConexoes();

    mostrarDialogoSessaoInicial();
    verificarHardware();
    verificarSessaoPerdida();
    verificarModelosDisponibilidade();
}

JanelaPrincipal::JanelaPrincipal(AppBootstrap* bootstrap, QWidget* parent)
    : QMainWindow(parent), pimpl_(std::make_unique<Impl>()) {
    // W5 ID-185: bootstrap externo — janela NÃO assume ownership (bootstrapOwned_ fica nulo).
    pimpl_->foundation = bootstrap->foundation();
    pimpl_->criptoBkp_ = bootstrap->criptoBackup();
    pimpl_->banco_ = dynamic_cast<GerenciadorBanco*>(bootstrap->repoSessao());
    pimpl_->aliasCache_ = bootstrap->aliasCache();
    pimpl_->dicionario_ = bootstrap->dicionario();
    pimpl_->formatadores = std::move(bootstrap->formatadores());

    // W5 ID-185 Fase 2: aponta para o mapa já movido para a janela (dono efetivo).
    pimpl_->controladorExport_ = std::make_unique<ControladorExport>(&pimpl_->formatadores);

    pimpl_->gravando = false;
    pimpl_->themeMgr = new ThemeManager(this);
    pimpl_->timerBackup = new QTimer(this);
    connect(pimpl_->timerBackup, &QTimer::timeout, this,
            &JanelaPrincipal::realizarBackupEmergencia);
    pimpl_->timerHardware = new QTimer(this);
    connect(pimpl_->timerHardware, &QTimer::timeout, this,
            &JanelaPrincipal::atualizarStatusHardware);
    pimpl_->timerHardware->start(2000);
    // ID-189: passa a porta de Foundation para o DoctorLock recusar calibração quando
    // estaAtiva()==true (sessão usando o mesmo capturador). W-M3 T4: passa também o
    // analisador pós-sessão (sidecar) — disponível => DoctorLock usa o modo "enroll"
    // assíncrono; ausente/indisponível => cai no caminho legado (CAM++ síncrono).
    // analisadorPosSessao() é do CONCRETO (fora da IFoundation, mesmo padrão de
    // tetoFalantesExcedido em setupConexoes) — daí o static_cast.
    pimpl_->doctorLock_ = new DoctorLock(
        pimpl_->foundation->diarizacao(), pimpl_->foundation->capturador(), pimpl_->foundation,
        this, static_cast<Foundation*>(pimpl_->foundation)->analisadorPosSessao());

    setupActions();
    setupUI();
    setupMenu();
    setupToolBar();
    setupConexoes();

    mostrarDialogoSessaoInicial();
    verificarHardware();
    verificarSessaoPerdida();
    verificarModelosDisponibilidade();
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

    // ID-SDD-TASK3: exporta dois arquivos de uma vez (SRT diarizado + TXT com data-hora).
    // O gate de revisao de falantes e o aviso LGPD rodam uma unica vez, antes dos dois
    // exportar, reutilizando o mesmo fluxo de exportarTranscricao.
    pimpl_->actExportDiarizado = new QAction("📄 Exportar diarizado (SRT + TXT)", this);
    pimpl_->actExportDiarizado->setShortcut(QKeySequence("Ctrl+Shift+S"));
    pimpl_->actExportDiarizado->setToolTip(
        "Exportar legenda diarizada (.srt) e transcript (.txt) simultaneamente");
    pimpl_->actExportDiarizado->setStatusTip(
        "Gera <base>.srt e <base>.txt com o mesmo conteudo revisado");
    connect(pimpl_->actExportDiarizado, &QAction::triggered, this,
            &JanelaPrincipal::exportarDiarizadoSrtTxt);

    pimpl_->actTema = new QAction(pimpl_->themeMgr->themeIconName(), this);
    pimpl_->actTema->setToolTip("Alternar tema");
    pimpl_->actTema->setStatusTip("Alterna entre os temas Light, Dark e Automático");
    connect(pimpl_->actTema, &QAction::triggered, this, &JanelaPrincipal::alternarTema);

    pimpl_->actMini = new QAction("❐ Mini-UI", this);
    pimpl_->actMini->setToolTip("Ativar modo compacto");
    pimpl_->actMini->setStatusTip("Minimiza a interface para um painel flutuante");
    connect(pimpl_->actMini, &QAction::triggered, this, &JanelaPrincipal::alternarModoMini);

    pimpl_->actPrivacidade = new QAction("🕶 Stealth", this);
    pimpl_->actPrivacidade->setShortcut(QKeySequence("Ctrl+P"));
    pimpl_->actPrivacidade->setToolTip("Modo Privacidade");
    pimpl_->actPrivacidade->setStatusTip("Desfoca o texto para ocultar informações sensíveis");
    pimpl_->actPrivacidade->setCheckable(true);
    connect(pimpl_->actPrivacidade, &QAction::triggered, this,
            &JanelaPrincipal::alternarPrivacidade);

    pimpl_->actDicionario = new QAction("📖 Dicionário", this);
    pimpl_->actDicionario->setShortcut(QKeySequence("Ctrl+D"));
    pimpl_->actDicionario->setToolTip("Editor de termos médicos");
    pimpl_->actDicionario->setStatusTip("Abre o editor para adicionar siglas e medicamentos");
    connect(pimpl_->actDicionario, &QAction::triggered, this,
            &JanelaPrincipal::adicionarTermoDicionario);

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
    pimpl_->indicadorVolume->setStyleSheet(
        "QProgressBar::chunk { background-color: #27ae60; border-radius: 2px; }");

    auto* btnStack = new QVBoxLayout();
    pimpl_->botaoGravar = new QPushButton("🎤 Gravar");
    pimpl_->botaoGravar->setFixedSize(150, 45);
    pimpl_->botaoGravar->setToolTip("Clique para iniciar a gravação de áudio (Ctrl+R)");
    pimpl_->botaoGravar->setStyleSheet("QPushButton { background-color: #27ae60; color: white; "
                                       "font-weight: bold; border-radius: 4px; }"
                                       "QPushButton:hover { background-color: #2ecc71; }"
                                       "QPushButton:pressed { background-color: #1e8449; }");
    pimpl_->botaoParar = new QPushButton("⏹ Parar");
    pimpl_->botaoParar->setFixedSize(150, 45);
    pimpl_->botaoParar->setToolTip("Clique para parar ou pausar a gravação (Ctrl+T)");
    pimpl_->botaoParar->setEnabled(false);
    pimpl_->botaoParar->setStyleSheet("QPushButton { background-color: #c0392b; color: white; "
                                      "font-weight: bold; border-radius: 4px; }"
                                      "QPushButton:hover { background-color: #e74c3c; }"
                                      "QPushButton:pressed { background-color: #962d22; }"
                                      "QPushButton:disabled { background-color: #7f8c8d; }");
    btnStack->addWidget(pimpl_->botaoGravar);
    btnStack->addWidget(pimpl_->botaoParar);

    // BUG 3 (c)/(d): controle de máximo de falantes ao lado do botão Gravar, para
    // ajuste rápido antes de iniciar a gravação. Lê/grava a MESMA chave QSettings do
    // spinbox do PainelConfiguracoes (SK::kDiarizacaoMaxFalantes): fonte única.
    pimpl_->controleMaxFalantes = new ControleMaxFalantes(this);

    recordRow->addWidget(pimpl_->indicadorVolume);
    recordRow->addLayout(btnStack);
    recordRow->addWidget(pimpl_->controleMaxFalantes);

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
    pimpl_->botaoExportar->setStyleSheet("QPushButton { background-color: #3daee9; color: white; "
                                         "font-weight: bold; border-radius: 4px; }"
                                         "QPushButton:hover { background-color: #52b7ea; }"
                                         "QPushButton:pressed { background-color: #2a8abd; }");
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
    menuArquivo->addAction(pimpl_->actExportDiarizado); // ID-SDD-TASK3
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
    // ID-230: IAudioCaptura é porta QObject — connect tipado via ponteiro-de-membro
    // (sem IQObjectAdapter/dynamic_cast).
    if (IAudioCaptura* cap = pimpl_->foundation->capturador()) {
        connect(cap, &IAudioCaptura::capturaIniciada, this, &JanelaPrincipal::onCapturaIniciada);
        connect(cap, &IAudioCaptura::capturaParada, this, &JanelaPrincipal::onCapturaParada);
        connect(cap, &IAudioCaptura::erro, this, &JanelaPrincipal::onCapturaErro);
        connect(cap, &IAudioCaptura::dispositivoDesconectado, this,
                &JanelaPrincipal::onDispositivoDesconectado);
        connect(cap, &IAudioCaptura::amostrasProntas, this, &JanelaPrincipal::onAmostrasProntas);
    }

    // Conexões de comandos (ID-183: sinais vêm da porta IProcessadorComandos)
    connect(pimpl_->foundation->comandos(), &IProcessadorComandos::pausarSolicitado, this,
            [this]() {
                if (pimpl_->gravando && !pimpl_->labelStatus->text().contains("Pausado")) {
                    pimpl_->foundation->capturador()->pausar();
                    pimpl_->labelStatus->setText("⏸ Pausado (Comando de Voz)");
                }
            });

    connect(pimpl_->foundation->comandos(), &IProcessadorComandos::continuarSolicitado, this,
            [this]() {
                if (pimpl_->gravando && pimpl_->labelStatus->text().contains("Pausado")) {
                    pimpl_->foundation->capturador()->retomar();
                    pimpl_->labelStatus->setText("🎤 Gravando...");
                }
            });

    connect(pimpl_->foundation->comandos(), &IProcessadorComandos::apagarUltimaSolicitado, this,
            [this]() {
                QString texto = pimpl_->editorTranscricao->toPlainText();
                qsizetype lastPonto = texto.lastIndexOf(".");
                if (lastPonto != -1) {
                    texto = texto.left(lastPonto + 1);
                    pimpl_->editorTranscricao->setPlainText(texto);
                }
            });

    // ID-364: sinais de comando de voz anteriormente emitidos mas nao conectados.
    connect(pimpl_->foundation->comandos(), &IProcessadorComandos::comandoLimparSolicitado, this,
            [this]() { pimpl_->editorTranscricao->clear(); });

    connect(pimpl_->foundation->comandos(), &IProcessadorComandos::comandoCopiarSolicitado, this,
            [this]() { pimpl_->actCopiar->trigger(); });

    connect(pimpl_->foundation->comandos(), &IProcessadorComandos::comandoSalvarSolicitado, this,
            [this]() { pimpl_->actSalvar->trigger(); });

    connect(static_cast<Foundation*>(pimpl_->foundation), &Foundation::ajudaSolicitada, this,
            &JanelaPrincipal::abrirAjuda);
    connect(static_cast<Foundation*>(pimpl_->foundation), &Foundation::falanteAtivoAlterado,
            pimpl_->listaFalantes, &ListaFalantes::setFalanteAtivo);

    connect(
        static_cast<Foundation*>(pimpl_->foundation), &Foundation::novaTranscricao, this,
        [this](const SegmentoTranscricao& seg) {
            // ID-347: a frase finalizou — o texto provisório ao vivo vira o definitivo.
            // Remover o bloco provisório ANTES do append final evita que o definitivo
            // fique no meio do parcial ou que sobre uma linha provisória duplicada.
            _removerLinhaProvisoria();

            // ID-46: novo segmento chegou → marca a sessão como suja. O timer de backup
            // (realizarBackupEmergencia) só grava se este flag estiver true, evitando
            // I/O cifrado redundante quando nada mudou desde o último backup.
            pimpl_->sessaoSuja_ = true;

            // R2-T3a: AO VIVO o falante é PROVISÓRIO (kFalantePendente = ""). A
            // diarização (clustering global) só roda quando a gravação PARA — só então
            // os rótulos pessoa_x são conhecidos e a UI é re-renderizada via
            // sessaoCarregada. Ao vivo, NÃO criamos item de falante espúrio na lista
            // (seria "" / cinza) nem marcamos falante ativo: apenas exibimos o texto com
            // um rótulo neutro. O texto/STT aparece em tempo real (requisito do líder).
            const bool falantePendente = seg.falante_id.isEmpty();

            if (!falantePendente) {
                // Caminho de re-render pós-diarização (segmento já tem pessoa_x): garante
                // cor e item na lista. (Ao vivo não entra aqui.)
                if (pimpl_->listaFalantes->corDoFalante(seg.falante_id) == QColor(Qt::gray)) {
                    QColor cor = kPaletaFalantes[pimpl_->paletteIdx_ % kPaletaFalantes.size()];
                    ++pimpl_->paletteIdx_;
                    QString nome = pimpl_->aliasesAtuais_.value(seg.falante_id, seg.falante_id);
                    pimpl_->listaFalantes->adicionarFalante(seg.falante_id, nome, cor);
                }
                pimpl_->listaFalantes->setFalanteAtivo(seg.falante_id);
            }
            pimpl_->segmentosExibidos_.append(seg);

            // Append incremental com rich-text (evita re-render completo). Falante
            // pendente → rótulo neutro "(falante a definir)" e cor herdada do tema.
            QString displayName =
                falantePendente ? QStringLiteral("(falante a definir)")
                                : pimpl_->aliasesAtuais_.value(seg.falante_id, seg.falante_id);
            QColor cor = falantePendente ? QColor("#7f8c8d")
                                         : pimpl_->listaFalantes->corDoFalante(seg.falante_id);
            QTextCursor cursor(pimpl_->editorTranscricao->document());
            cursor.movePosition(QTextCursor::End);

            // ID-304: cinza médio (#7f8c8d) em vez de Qt::gray (#a0a0a0). Qt::gray tem
            // contraste fraco no tema claro (~2:1); este cinza é legível sobre fundo
            // claro (#fcfcfc) E escuro (#232629).
            QTextCharFormat fmtTs;
            fmtTs.setForeground(QColor("#7f8c8d"));
            QDateTime dt = QDateTime::fromMSecsSinceEpoch(seg.ts_ms);
            cursor.insertText(dt.toString("[HH:mm:ss] - "), fmtTs);

            // R2-T1: a diarização é clustering não-supervisionado puro — NÃO há médico
            // (nem marcador bold para ele). Todos os falantes (pessoa_x) renderizam com
            // peso normal; a COR da paleta é o único marcador que distingue cada falante.
            QTextCharFormat fmtNome;
            fmtNome.setForeground(cor);
            fmtNome.setFontWeight(QFont::Normal);
            cursor.insertText("[" + displayName + "]: ", fmtNome);

            // ID-304: o corpo do texto NÃO fixa cor — herda a cor do QTextEdit definida
            // pelo QSS de tema (breeze_light/dark). Fixar QApplication::palette().text()
            // aqui causava branco-no-branco no tema CLARO: a palette global (main.cpp) é
            // forçada escura (texto branco), enquanto o QSS pinta o fundo claro (#fcfcfc).
            // clearForeground() deixa o documento usar a cor de texto do widget → contraste
            // garantido em ambos os temas.
            QTextCharFormat fmtTexto;
            fmtTexto.clearForeground();
            cursor.insertText(seg.texto + "\n", fmtTexto);

            pimpl_->labelStatus->setText(QString("🎤 Capturando... (Confiança: %1%)")
                                             .arg(static_cast<int>(seg.confianca * 100)));
            _rolarParaFim();
        },
        Qt::QueuedConnection);

    // ID-347: TEXTO PARCIAL AO VIVO (decode intermediário). Linha provisória no fim do
    // editor que cresce/atualiza no lugar enquanto a frase está em curso; some quando o
    // FINAL (novaTranscricao) chega. NÃO persiste e NÃO carrega falante (provisório).
    connect(static_cast<Foundation*>(pimpl_->foundation), &Foundation::transcricaoIntermediaria,
            this, &JanelaPrincipal::onTranscricaoIntermediaria, Qt::QueuedConnection);

    // ID-27: sinal sessaoCarregada da Foundation
    connect(static_cast<Foundation*>(pimpl_->foundation), &Foundation::sessaoCarregada, this,
            &JanelaPrincipal::onSessaoCarregada);

    // R2-T3a: estado "processando falantes..." da diarizacao em LOTE pos-stop. Nao-
    // bloqueante: a UI segue usavel; ao concluir, sessaoCarregada re-renderiza os
    // segmentos com os rotulos pessoa_x atribuidos pelo clustering global.
    connect(static_cast<Foundation*>(pimpl_->foundation), &Foundation::diarizacaoEmProgresso, this,
            [this](bool emProgresso) {
                if (emProgresso)
                    pimpl_->labelStatus->setText(
                        QString::fromUtf8("\xf0\x9f\x91\xa5 Identificando falantes..."));
                // Ao concluir, statusAlterado("Pronto") restaura o status (conexao abaixo).
            });
    // R2-T3a: statusAlterado da Foundation atualiza o labelStatus; cobre todos os estados
    // intermediarios (gravando, processando, pronto) sem logica duplicada na UI.
    connect(static_cast<Foundation*>(pimpl_->foundation), &Foundation::statusAlterado, this,
            [this](const QString& status) { pimpl_->labelStatus->setText(status); });
    // ID-364: erroOcorrido era emitido em inicializar() mas nunca conectado -- erro silencioso.
    connect(static_cast<Foundation*>(pimpl_->foundation), &Foundation::erroOcorrido, this,
            [this](const QString& msg) {
                pimpl_->labelStatus->setText(QString::fromUtf8("\xe2\x9d\x97 ") + msg);
                QMessageBox::warning(this, "Erro de inicializacao", msg);
            });
    // W-M2: análise pós-sessão (sidecar whisperX+pyannote) falhou. NÃO-BLOQUEANTE (a
    // distinção ID-375 aplica: ausente/falho != errado) -- a transcrição ao vivo já
    // está na tela, só os falantes ficam sem atribuição. Aviso na status bar, sem
    // QMessageBox (não interrompe o fluxo do médico pós-consulta).
    connect(static_cast<Foundation*>(pimpl_->foundation), &Foundation::analisePosSessaoFalhou, this,
            [this](const QString& motivoCurto) {
                pimpl_->labelStatus->setText(
                    QString::fromUtf8("\xe2\x9a\xa0 Análise final indisponível (%1) — mantida a "
                                      "transcrição ao vivo (falantes não atribuídos).")
                        .arg(motivoCurto));
            });
    // ID-28: renomear falante na lista
    connect(pimpl_->listaFalantes, &ListaFalantes::falanteRenomeado, this,
            &JanelaPrincipal::onFalanteRenomeado);
    // ID-30: aviso visual ao atingir o teto de pacientes (9). A ListaFalantes
    // emite a mensagem pronta; a JanelaPrincipal apenas a exibe no labelStatus.
    connect(pimpl_->listaFalantes, &ListaFalantes::limiteFalantesAtingido, this,
            [this](const QString& aviso) { pimpl_->labelStatus->setText(aviso); });

    // ID-293c: gestão nominal em runtime (add/remove/merge via menu de contexto).
    connect(pimpl_->listaFalantes, &ListaFalantes::falanteAdicionadoManual, this,
            &JanelaPrincipal::onFalanteAdicionadoManual);
    connect(pimpl_->listaFalantes, &ListaFalantes::falanteRemovido, this,
            &JanelaPrincipal::onFalanteRemovido);
    connect(pimpl_->listaFalantes, &ListaFalantes::falantesFundidos, this,
            &JanelaPrincipal::onFalantesFundidos);

    // ID-293c: aviso de teto excedido — VISUAL FORTE, NÃO-BLOQUEANTE (spec #5). O
    // backend cria o (teto+1)-ésimo falante rastreável e só AVISA; aqui realça a
    // lista (borda âmbar) + mensagem na status bar, sem bloquear nada.
    connect(
        static_cast<Foundation*>(pimpl_->foundation), &Foundation::tetoFalantesExcedido, this,
        [this](int totalAtual, int teto) {
            pimpl_->listaFalantes->aplicarRealceAvisoTeto();
            pimpl_->labelStatus->setText(
                QString::fromUtf8("\xe2\x9a\xa0 Teto de falantes excedido "
                                  "(%1/%2) \xe2\x80\x94 todos rastreados; revise antes de salvar.")
                    .arg(totalAtual)
                    .arg(teto));
        });
    // ID-29: clique no histórico de sessões
    connect(pimpl_->listaHistorico, &QListWidget::itemClicked, this,
            &JanelaPrincipal::onHistoricoItemClicado);

    // ID-18+19: Conectar DoctorLock calibração ao slot registrarMedico em Foundation
    connect(pimpl_->doctorLock_,
            QOverload<float, const std::vector<float>&>::of(&DoctorLock::calibracaoConcluida),
            static_cast<Foundation*>(pimpl_->foundation), &Foundation::registrarMedico);
}

void JanelaPrincipal::onCapturaIniciada() {
    pimpl_->labelStatus->setText("🎤 Gravando...");
    pimpl_->botaoGravar->setEnabled(false);
    pimpl_->botaoParar->setEnabled(true);
    pimpl_->botaoGravar->setStyleSheet("background-color: #e74c3c; color: white; font-weight: "
                                       "bold; border-radius: 4px;"); // Vermelho
                                                                     // para
                                                                     // Parar
    pimpl_->botaoParar->setStyleSheet(
        "background-color: #c0392b; color: white; font-weight: bold; border-radius: 4px;");
    pimpl_->actGravar->setEnabled(false);
    pimpl_->actParar->setEnabled(true);
}

void JanelaPrincipal::onCapturaParada() {
    pimpl_->labelStatus->setText("⏹ Parado");
    pimpl_->botaoGravar->setEnabled(true);
    pimpl_->botaoParar->setEnabled(false);
    pimpl_->botaoGravar->setStyleSheet("background-color: #27ae60; color: white; font-weight: "
                                       "bold; border-radius: 4px;"); // Verde para Gravar
    pimpl_->botaoParar->setStyleSheet(
        "background-color: #c0392b; color: white; font-weight: bold; border-radius: 4px;");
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

void JanelaPrincipal::onAmostrasProntas(const std::vector<int16_t>& amostras) {
    pimpl_->waveform->appendAudioData(amostras);
}

void JanelaPrincipal::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Space) {
        if (pimpl_->gravando) {
            bool estaPausado = pimpl_->labelStatus->text().contains("Pausado");
            if (estaPausado) {
                pimpl_->foundation->capturador()->retomar();
                pimpl_->labelStatus->setText("🎤 Gravando...");
                pimpl_->botaoParar->setText("⏹ Parar");
            } else {
                pimpl_->foundation->capturador()->pausar();
                pimpl_->labelStatus->setText("⏸ Pausado (Espaço para retomar)");
                pimpl_->botaoParar->setText("▶ Retomar");
            }
            if (pimpl_->miniPainel)
                pimpl_->miniPainel->setGravando(!estaPausado);
            return;
        }
    }
    QMainWindow::keyPressEvent(event);
}

void JanelaPrincipal::alternarModoMini() {
    if (!pimpl_->miniPainel) {
        pimpl_->miniPainel = std::make_unique<MiniPainel>();
        // ID-230: connect tipado via porta IAudioCaptura (sem IQObjectAdapter).
        if (IAudioCaptura* cap = pimpl_->foundation->capturador()) {
            connect(cap, &IAudioCaptura::nivelVolume, pimpl_->miniPainel.get(),
                    &MiniPainel::atualizarVolume);
        }
        connect(pimpl_->miniPainel.get(), &MiniPainel::solicitarGravacao, this,
                &JanelaPrincipal::iniciarGravacao);
        connect(pimpl_->miniPainel.get(), &MiniPainel::solicitarParada, this,
                &JanelaPrincipal::pararGravacao);
        connect(pimpl_->miniPainel.get(), &MiniPainel::solicitarRestaurar, this, [this]() {
            pimpl_->miniPainel->hide();
            this->show();
        });
    }
    pimpl_->miniPainel->setGravando(pimpl_->gravando);
    pimpl_->miniPainel->show();
    this->hide();
}

void JanelaPrincipal::mostrarDialogoSessaoInicial() {
    // ID-25: verificar se há sessão salva anterior
    QSettings s;
    s.remove(SK::kSessaoUltimaDescricao); // ID-216: expurga título em claro legado do QSettings

    int ultimaId = s.value(SK::kSessaoUltimaId, -1).toInt();
    if (ultimaId <= 0 || !pimpl_->banco_)
        return; // sem sessão anterior

    // ID-216: descrição derivada do banco (titulo cifrado, decifrado pela KEK em memória),
    // não de uma cópia em claro no QSettings.
    // ID-118: listarSessoes retorna std::expected<QStringList, ErroDb>; falha de leitura
    // → não há como recuperar a descrição, aborta silenciosamente (não derruba a janela).
    QString descricao;
    const QString prefixo = QString::number(ultimaId) + ": ";
    auto sessoesR = pimpl_->banco_->listarSessoes();
    if (!sessoesR)
        return;
    for (const QString& linha : *sessoesR) {
        if (linha.startsWith(prefixo)) {
            descricao = linha;
            break;
        }
    }
    if (descricao.isEmpty())
        return; // sessão não existe mais no banco

    QStringList sessoes = {descricao};
    DialogoSessao dlg(sessoes, this);

    if (dlg.exec() == QDialog::Accepted) {
        if (dlg.escolha() == DialogoSessao::Escolha::ContinuarSessao) {
            int sessaoId = s.value(SK::kSessaoUltimaId, -1).toInt();
            if (sessaoId > 0) {
                pimpl_->sessaoAtualId_ = sessaoId;
                // ID-150: ativar DEK do banco para que carregarSegmentos decifre corretamente
                // ID-118: carregarSessao é [[nodiscard]]; loga causa tipada se falhar.
                if (pimpl_->banco_) {
                    if (auto r = pimpl_->banco_->carregarSessao(sessaoId); !r)
                        qWarning() << "JanelaPrincipal: falha ao ativar sessao" << sessaoId
                                   << "(erro" << static_cast<int>(r.error()) << ")";
                }
                pimpl_->foundation->carregarSessao(sessaoId);
            }
        }
    }
}

void JanelaPrincipal::verificarHardware() {
    pimpl_->labelBackend->setText("<b>Hardware:</b> " + pimpl_->foundation->infoHardware());
}

void JanelaPrincipal::verificarModelosDisponibilidade() {
    // ID-3-A: Verifica se modelos Whisper e de diarização existem.
    // Se faltar algum, abre SetupWizard automaticamente.

    auto* mgr = pimpl_->foundation->gerenciadorModelos();
    QString modeloWhisper = QSettings{}.value(SK::kAiModeloPadrao, "base").toString();

    bool whisperFaltando = !mgr->modeloDisponivel(modeloWhisper);
    // ID-288/F5: id do modelo de diarização renomeado "ecapa-tdnn" → "diarizacao".
    bool ecapaFaltando = !mgr->modeloDisponivel("diarizacao");

    if (whisperFaltando || ecapaFaltando) {
        qDebug() << "JanelaPrincipal: Modelos faltando — abrindo Wizard"
                 << "(whisper:" << whisperFaltando << ", diarizacao:" << ecapaFaltando << ")";

        // Use QTimer para garantir que a janela principal já esteja visível
        // antes de abrir o wizard
        QTimer::singleShot(0, this, [this]() {
            auto* wizard = new SetupWizard(this);
            wizard->setAttribute(Qt::WA_DeleteOnClose);
            wizard->show();
        });
    }
}

bool JanelaPrincipal::verificarAjusteGpuAntesDeGravar() {
    // ID-306: requisito do líder — perguntar ANTES de gravar, não descobrir o
    // estouro de VRAM durante a captura. Compõe os números crus (entregues pela
    // porta IFoundation) e delega a decisão ao backend (consulta pura) + política.
    const QString nomeModelo = QSettings{}.value(SK::kAiModeloPadrao, "base").toString();

    // Já decidimos para este modelo nesta sessão → não repetir o diálogo.
    if (pimpl_->escolhaGpuFeitaPara_ == nomeModelo)
        return true;

    const int modeloMb = pimpl_->foundation->modeloSelecionadoMb();
    // ID-318: a decisão "cabe na GPU?" é contra a VRAM TOTAL (capacidade da placa),
    // NÃO contra a livre. O modelo carrega no boot e OCUPA VRAM → a livre já está
    // baixa por causa do próprio modelo residente → usar a livre dupla-conta o modelo
    // e reprova large-v3 que de fato cabe. A pergunta correta é se a PLACA comporta.
    const int vramTotalMb = pimpl_->foundation->vramTotalMb();
    const int vramLivreMb = pimpl_->foundation->vramDisponivelMb();

    // modelo_mb == 0 (indeterminável): não dá para garantir que cabe na GPU; o
    // backend trata como NaoCabe e o gate pergunta — fail-safe, nunca silencioso.
    const auto ajuste = MotorWhisper::avaliarModeloNaGpu(modeloMb, vramTotalMb);

    if (PoliticaModeloGpu::decidir(ajuste) == PoliticaModeloGpu::Acao::GravarDireto)
        return true;

    // O modelo cabe na placa mas o gate ainda perguntou: mostramos a VRAM LIVRE na
    // microcopy para o cenário "outros apps consomem VRAM" (cabe-no-total mas a livre
    // está baixa) — a livre INFORMA o médico, não REPROVA o modelo (ID-318).
    DialogoModeloGpu dialogo(nomeModelo, modeloMb, vramLivreMb, ajuste, this);
    dialogo.exec();

    switch (dialogo.escolha()) {
    case DialogoModeloGpu::Escolha::UsarGpuMesmoAssim:
        // ID-306 fix "nunca beco sem saída": o usuário força a GPU. NÃO chamar
        // forcarCpu — o modelo já carregado pode caber (a estimativa não conta o
        // flash_attn e dupla-conta o modelo já residente). Se faltar VRAM de fato,
        // o ggml/whisper reporta erro de inferência — falha explícita, não bloqueio.
        pimpl_->escolhaGpuFeitaPara_ = nomeModelo; // não perguntar de novo nesta sessão
        return true;
    case DialogoModeloGpu::Escolha::UsarCpu:
        pimpl_->foundation->forcarCpuNaProximaCarga(true);
        pimpl_->escolhaGpuFeitaPara_ = nomeModelo; // não perguntar de novo nesta sessão
        return true;
    case DialogoModeloGpu::Escolha::TrocarModelo:
        abrirConfiguracoes(); // Configurações → Modelos; NÃO grava ainda
        return false;
    case DialogoModeloGpu::Escolha::Cancelar:
        return false;
    }
    return false;
}

void JanelaPrincipal::iniciarGravacao() {
    // ID-306: gate de ajuste GPU ANTES de qualquer efeito colateral (sessão no
    // banco, captura). Se o médico cancelar ou for trocar de modelo, nada começa.
    if (!verificarAjusteGpuAntesDeGravar())
        return;

    // ID-150: criar sessão no banco antes de iniciar captura — garante sessaoId > 0
    if (pimpl_->banco_) {
        // Ler nome do médico (decriptado) para associar à sessão
        QSettings s;
        QString nomeMedico;
        QString enc = s.value(SK::kDoctorNomeMedicoEnc).toString();
        if (!enc.isEmpty()) {
            // ID-156: reusa criptoBkp_ (mesma kBackupChave, já setada no construtor)
            // em vez de instanciar Criptografia concreto local.
            // ID-118: falha de decifra mantém nomeMedico vazio → cai no fallback abaixo.
            // ID-231: *dec é SecureString → borda para QString (nomeMedico de domínio).
            auto dec =
                pimpl_->criptoBkp_->descriptografarTexto(QByteArray::fromBase64(enc.toLatin1()));
            if (dec)
                nomeMedico = QString::fromUtf8(dec->data(), static_cast<int>(dec->size()));
        }
        if (nomeMedico.isEmpty())
            nomeMedico = s.value(SK::kDoctorNomeMedico, "MÉDICO").toString();

        QString descricao = "Sessão " + QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm");
        // ID-118: salvarSessao retorna std::expected<void, ErroDb>.
        if (auto r = pimpl_->banco_->salvarSessao(descricao, nomeMedico); r) {
            int id = pimpl_->banco_->sessaoAtualId();
            pimpl_->foundation->definirSessaoAtual(id);
            pimpl_->sessaoAtualId_ = id;
            // Persistir só o ID p/ retomada. ID-216: NÃO gravar a descrição em claro
            // no QSettings (pode conter PII); ela é derivada do banco (titulo cifrado).
            s.setValue(SK::kSessaoUltimaId, id);
            s.remove(SK::kSessaoUltimaDescricao); // expurga título em claro legado
        } else {
            qWarning() << "JanelaPrincipal: falha ao criar sessão no banco (erro"
                       << static_cast<int>(r.error()) << ") — segmentos não persistidos";
        }
    }

    if (pimpl_->foundation->iniciarSessao()) {
        pimpl_->gravando = true;
        // LGPD zeroing antes de limpar dados da sessão anterior
        zeroarMapPII(pimpl_->aliasesAtuais_);
        for (auto& s : pimpl_->segmentosExibidos_) {
            s.texto.fill(QChar(0));
            s.falante_id.fill(QChar(0));
        }
        pimpl_->segmentosExibidos_.clear();
        pimpl_->redirectsFalante_.clear(); // ID-293c: zera merges da sessão anterior
        pimpl_->pilhaMerges_.clear();
        pimpl_->paletteIdx_ = 0;
        pimpl_->listaFalantes->limpar();
        pimpl_->editorTranscricao->clear();
        pimpl_->linhaProvisoria_.resetar(); // ID-347: editor zerado → sem bloco provisório

        // ID-45: auto-save cifrado — dados persistidos no banco cifrado (DEK/KEK),
        // não em arquivo temporário. O pipeline (Foundation::processarAudio) grava
        // cada segmento incrementalmente via IRepositorioSegmentos::salvarSegmento
        // (AES-256-GCM, DEK por sessão) assim que chega. Este timer dispara o backup
        // de emergência cifrado (realizarBackupEmergencia) como rede de segurança
        // adicional contra crash entre segmentos.
        // Intervalo configurável (SK::kAutoSaveIntervalMs) com mínimo clampado:
        // fail-safe contra valor mal configurado que sature I/O do banco cifrado.
        // QSettings local (settingsAutoSave): o 's' acima é local ao bloco do banco
        // e foi sombreado pelo loop de zeroing de segmentos — não reaproveitar.
        QSettings settingsAutoSave;
        const int intervaloConfig =
            settingsAutoSave.value(SK::kAutoSaveIntervalMs, SK::kAutoSaveIntervalDefaultMs).toInt();
        const int intervaloEfetivo = std::max(intervaloConfig, SK::kAutoSaveIntervalMinMs);
        pimpl_->timerBackup->start(intervaloEfetivo);
    }
}

void JanelaPrincipal::pararGravacao() {
    pimpl_->foundation->pararSessao();
    pimpl_->timerBackup->stop();
    pimpl_->gravando = false;
    // ID-347: a gravação parou — a linha provisória ao vivo não tem mais sentido (e a
    // diarização pós-stop re-renderizará tudo via sessaoCarregada). Remove o bloco
    // provisório agora para não deixar resíduo até o re-render.
    _removerLinhaProvisoria();
    // ID-46: sessão salva com sucesso no banco cifrado → não há mais o que recuperar.
    // Desarmar o dirty flag antes de apagar os backups evita uma gravação tardia
    // que recriaria um arquivo de recuperação órfão.
    pimpl_->sessaoSuja_ = false;

    // ID-46: expurga os N arquivos de backup de emergência. OPENSSL_cleanse do
    // conteúdo cifrado ANTES de remover — embora seja ciphertext (não PII em claro),
    // sobrescrever as páginas reduz o resíduo recuperável em disco (defense in depth).
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    const QString base = dir + "/" + pimpl_->arquivoBackup;
    const int n =
        std::max(1, QSettings().value(SK::kNumBackupSessoes, SK::kNumBackupSessoesDefault).toInt());
    QStringList backups;
    for (int i = 0; i < n; ++i)
        backups << base + "_" + QString::number(i);
    backups << base; // legado sem sufixo
    for (const QString& path : backups) {
        if (!QFile::exists(path))
            continue;
        QFile f(path);
        // Sobrescreve com zeros (tamanho exato) e força ao disco, depois remove.
        if (f.open(QIODevice::ReadWrite)) {
            const qint64 tam = f.size();
            if (tam > 0) {
                QByteArray zeros(static_cast<int>(tam), '\0');
                OPENSSL_cleanse(zeros.data(), zeros.size()); // garante padrão zerado
                f.seek(0);
                f.write(zeros);
                f.flush();
            }
            f.close();
        }
        QFile::remove(path);
    }

    // LGPD: zero in-memory patient data
    zeroarMapPII(pimpl_->aliasesAtuais_);
    for (auto& s : pimpl_->segmentosExibidos_) {
        s.texto.fill(QChar(0));
        s.falante_id.fill(QChar(0));
    }
    pimpl_->segmentosExibidos_.clear();
    pimpl_->sessaoAtualId_ = -1;
    pimpl_->paletteIdx_ = 0;
    pimpl_->listaFalantes->limpar();
}

void JanelaPrincipal::_renderizarEditor() {
    pimpl_->editorTranscricao->setUpdatesEnabled(false);
    pimpl_->editorTranscricao->clear();
    QTextCursor cursor(pimpl_->editorTranscricao->document());
    for (const auto& seg : pimpl_->segmentosExibidos_) {
        // ID-293c: resolve o falante efetivo pelos redirects de merge ativos
        // (reversível — os segmentos não são reescritos aqui).
        const QString fidEfetivo =
            ReconciliadorFalantes::resolver(seg.falante_id, pimpl_->redirectsFalante_);
        QString displayName = pimpl_->aliasesAtuais_.value(fidEfetivo, fidEfetivo);
        QColor cor = pimpl_->listaFalantes->corDoFalante(fidEfetivo);

        // ID-304: cinza médio legível em ambos os temas (ver append incremental).
        QTextCharFormat fmtTs;
        fmtTs.setForeground(QColor("#7f8c8d"));
        QDateTime dt = QDateTime::fromMSecsSinceEpoch(seg.ts_ms);
        cursor.insertText(dt.toString("[HH:mm:ss] - "), fmtTs);

        // R2-T1: clustering puro, sem médico — peso normal para todos (ver append
        // incremental). A cor da paleta distingue cada falante (pessoa_x).
        QTextCharFormat fmtNome;
        fmtNome.setForeground(cor);
        fmtNome.setFontWeight(QFont::Normal);
        cursor.insertText("[" + displayName + "]: ", fmtNome);

        // ID-304: herda a cor de texto do QTextEdit (QSS de tema) — ver comentário no
        // append incremental. Não fixar QApplication::palette().text() (branco-no-branco
        // no tema claro).
        QTextCharFormat fmtTexto;
        fmtTexto.clearForeground();
        cursor.insertText(seg.texto + "\n", fmtTexto);
    }
    pimpl_->editorTranscricao->setUpdatesEnabled(true);
}

void JanelaPrincipal::_rolarParaFim() {
    // UX de ditado ao vivo: manter o editor rolado ao fim sem mexer no cursor de
    // edição do usuário (move só a barra de rolagem, não a seleção/caret).
    if (auto* sb = pimpl_->editorTranscricao->verticalScrollBar())
        sb->setValue(sb->maximum());
}

void JanelaPrincipal::_removerLinhaProvisoria() {
    // ID-347: o veredito (remover ou não o bloco provisório) vem da máquina de estado
    // pura — a janela só executa o QTextCursor conforme ela. Idempotente quando não há
    // linha provisória ativa.
    if (!pimpl_->linhaProvisoria_.aoFinalizar())
        return;

    // A provisória ocupa o ÚLTIMO bloco do editor (o bloco vazio que o append final
    // deixa depois do "\n"). Seleciona do início desse bloco até o fim e remove só o
    // texto — o bloco vazio volta a ser o destino do próximo append final, sem deixar
    // separador de linha órfão (nem linha em branco).
    QTextCursor cursor(pimpl_->editorTranscricao->document());
    cursor.movePosition(QTextCursor::End);
    cursor.movePosition(QTextCursor::StartOfBlock, QTextCursor::KeepAnchor);
    cursor.removeSelectedText();
}

void JanelaPrincipal::onTranscricaoIntermediaria(const QString& textoParcial) {
    // ID-347: texto provisório de decode intermediário. Só faz sentido durante a
    // gravação; fora dela (parar/recarregar já limparam) é ruído residual — ignorar.
    if (!pimpl_->gravando)
        return;

    // String vazia = nada a mostrar ainda; se já havia provisória, remove-a (frase
    // reiniciou sem conteúdo) e sai sem reinserir bloco vazio.
    const QString texto = textoParcial.trimmed();
    if (texto.isEmpty()) {
        _removerLinhaProvisoria();
        return;
    }

    // Substitui NO LUGAR: a provisória vive no último bloco do editor (o bloco vazio
    // deixado pelo append final, ou o bloco inicial vazio do editor recém-limpo). Se já
    // havia uma provisória, esvazia esse bloco antes de reinserir — NÃO acumula linhas.
    // O esvaziamento é incondicional (selecionar bloco vazio é no-op), então o veredito
    // de "havia anterior" não muda o caminho aqui; só atualizamos o estado (flag ativa).
    (void) pimpl_->linhaProvisoria_.aoReceberParcial();
    QTextCursor cursor(pimpl_->editorTranscricao->document());
    cursor.movePosition(QTextCursor::End);
    cursor.movePosition(QTextCursor::StartOfBlock, QTextCursor::KeepAnchor);
    cursor.removeSelectedText();

    // Estilo provisório: itálico + cinza médio legível em tema claro E escuro (ID-304,
    // mesmo #7f8c8d do timestamp). SEM [HH:mm:ss] e SEM [pessoa_x] — o falante só é
    // conhecido na diarização pós-stop. Prefixo discreto "… " marca o caráter parcial.
    QTextCharFormat fmtParcial;
    fmtParcial.setForeground(QColor("#7f8c8d"));
    fmtParcial.setFontItalic(true);
    cursor.insertText(QString::fromUtf8("\xe2\x80\xa6 ") + texto, fmtParcial);

    _rolarParaFim();
}

void JanelaPrincipal::onSessaoCarregada(QVector<SegmentoTranscricao> segs,
                                        QMap<QString, QString> aliases) {
    // ID-347: o re-render (_renderizarEditor) faz clear() do editor — qualquer linha
    // provisória ao vivo desaparece junto. Zerar o flag evita um falso "último bloco é
    // provisório" no próximo parcial (sem isso, removeria um bloco final por engano).
    pimpl_->linhaProvisoria_.resetar();

    // LGPD zeroing antes de substituir dados
    zeroarMapPII(pimpl_->aliasesAtuais_);
    for (auto& s : pimpl_->segmentosExibidos_) {
        s.texto.fill(QChar(0));
        s.falante_id.fill(QChar(0));
    }
    pimpl_->segmentosExibidos_.clear();

    pimpl_->aliasesAtuais_ = aliases;
    pimpl_->segmentosExibidos_ = segs;
    pimpl_->paletteIdx_ = 0;
    pimpl_->redirectsFalante_.clear(); // ID-293c: sessão carregada começa sem merges
    pimpl_->pilhaMerges_.clear();

    pimpl_->listaFalantes->limpar();

    QList<QString> falantesVistos;
    for (const auto& seg : segs) {
        if (!falantesVistos.contains(seg.falante_id))
            falantesVistos.append(seg.falante_id);
    }
    for (const QString& fid : falantesVistos) {
        QColor cor = kPaletaFalantes[pimpl_->paletteIdx_++ % kPaletaFalantes.size()];
        pimpl_->listaFalantes->adicionarFalante(fid, aliases.value(fid, fid), cor);
    }
    _renderizarEditor();
    // LGPD: zerar cópias by-value dos parâmetros antes de sair do escopo
    for (auto& s : segs) {
        s.texto.fill(QChar(0));
        s.falante_id.fill(QChar(0));
    }
    zeroarMapPII(aliases);
}

void JanelaPrincipal::onFalanteRenomeado(const QString& falanteId, const QString& novoNome) {
    if (pimpl_->aliasesAtuais_.contains(falanteId))
        pimpl_->aliasesAtuais_[falanteId].fill(QChar(0));
    pimpl_->aliasesAtuais_[falanteId] = novoNome;
    if (pimpl_->sessaoAtualId_ >= 0 && pimpl_->aliasCache_)
        pimpl_->aliasCache_->escreverAlias(pimpl_->sessaoAtualId_, falanteId, novoNome);
    _renderizarEditor();
}

void JanelaPrincipal::onFalanteAdicionadoManual(const QString& falanteId,
                                                const QString& displayName) {
    // Registra o alias do falante manual; persiste se há sessão ativa. O id já
    // foi inserido na ListaFalantes (com cor) por adicionarFalanteManual().
    if (pimpl_->aliasesAtuais_.contains(falanteId))
        pimpl_->aliasesAtuais_[falanteId].fill(QChar(0));
    pimpl_->aliasesAtuais_[falanteId] = displayName;
    if (pimpl_->sessaoAtualId_ >= 0 && pimpl_->aliasCache_)
        pimpl_->aliasCache_->escreverAlias(pimpl_->sessaoAtualId_, falanteId, displayName);
}

void JanelaPrincipal::onFalanteRemovido(const QString& falanteId) {
    // Oculta os segmentos do falante na exibição/export e funde-o no backend
    // (zera o template biométrico). Reversível NÃO se aplica a remoção: é um
    // descarte explícito (ex.: ruído) — por isso os dados em claro são zerados.
    QVector<SegmentoTranscricao> mantidos;
    mantidos.reserve(pimpl_->segmentosExibidos_.size());
    for (auto& s : pimpl_->segmentosExibidos_) {
        const QString fidEfetivo =
            ReconciliadorFalantes::resolver(s.falante_id, pimpl_->redirectsFalante_);
        if (fidEfetivo == falanteId) {
            s.texto.fill(QChar(0)); // LGPD: zera PII do segmento removido
            s.falante_id.fill(QChar(0));
        } else {
            mantidos.append(s);
        }
    }
    pimpl_->segmentosExibidos_ = mantidos;

    if (pimpl_->aliasesAtuais_.contains(falanteId))
        pimpl_->aliasesAtuais_[falanteId].fill(QChar(0));
    pimpl_->aliasesAtuais_.remove(falanteId);
    pimpl_->redirectsFalante_.remove(falanteId);

    if (pimpl_->foundation)
        pimpl_->foundation->removerFalante(falanteId);

    _renderizarEditor();
}

void JanelaPrincipal::onFalantesFundidos(const QString& idOrigem, const QString& idDestino) {
    // Reconciliação REVERSÍVEL: registra o redirect (não reescreve segmentos) e
    // re-renderiza — a fala da origem passa a exibir o destino. Empilha o merge
    // para "desfazer último". O backend funde os EMBEDDINGS de fato (cobre a fala
    // futura, evitando a "ressurreição" do falante na gravação contínua).
    ReconciliadorFalantes::fundir(pimpl_->redirectsFalante_, idOrigem, idDestino);
    pimpl_->pilhaMerges_.append(idOrigem);

    if (pimpl_->foundation)
        pimpl_->foundation->fundirFalantes(idOrigem, idDestino);

    _renderizarEditor();
}

void JanelaPrincipal::desfazerUltimoMerge() {
    if (pimpl_->pilhaMerges_.isEmpty())
        return;
    const QString origem = pimpl_->pilhaMerges_.takeLast();
    if (!ReconciliadorFalantes::desfazer(pimpl_->redirectsFalante_, origem))
        return;

    // O falante voltou à exibição: reinsere o item na lista se sumiu (a cor é
    // recuperada pela paleta round-robin). Os segmentos da origem reaparecem.
    if (pimpl_->listaFalantes->corDoFalante(origem) == QColor(Qt::gray)) {
        QColor cor = kPaletaFalantes[pimpl_->paletteIdx_++ % kPaletaFalantes.size()];
        pimpl_->listaFalantes->adicionarFalante(origem,
                                                pimpl_->aliasesAtuais_.value(origem, origem), cor);
    }
    _renderizarEditor();
}

void JanelaPrincipal::onHistoricoItemClicado(QListWidgetItem* item) {
    if (!item)
        return;
    int sessaoId = item->data(Qt::UserRole).toInt();
    if (sessaoId <= 0)
        return;

    if (pimpl_->foundation->estaAtiva()) {
        QMessageBox::warning(this, "Gravação ativa",
                             "Pare a gravação antes de carregar uma sessão.");
        return;
    }
    if (!pimpl_->segmentosExibidos_.isEmpty()) {
        auto resposta = QMessageBox::question(this, "Descartar sessão atual?",
                                              "A sessão atual será substituída. Continuar?",
                                              QMessageBox::Yes | QMessageBox::No);
        if (resposta == QMessageBox::No)
            return;
    }
    pimpl_->sessaoAtualId_ = sessaoId;
    // ID-150: ativar DEK. ID-118: carregarSessao é [[nodiscard]]; loga causa se falhar.
    if (pimpl_->banco_) {
        if (auto r = pimpl_->banco_->carregarSessao(sessaoId); !r)
            qWarning() << "JanelaPrincipal: falha ao ativar sessao" << sessaoId << "(erro"
                       << static_cast<int>(r.error()) << ")";
    }
    pimpl_->foundation->carregarSessao(sessaoId);
}

void JanelaPrincipal::realizarBackupEmergencia() {
    if (!pimpl_->gravando || pimpl_->editorTranscricao->toPlainText().isEmpty())
        return;
    // ID-46: dirty flag — não gravar se nada mudou desde o último backup.
    // Evita I/O cifrado redundante a cada tick do timer quando a sessão está parada.
    if (!pimpl_->sessaoSuja_)
        return;

    // ID-144: cifrar em memória — sem passar pelo disco em claro
    // ID-118: falha de cifra → não grava (evita backup vazio disfarçado de sucesso).
    auto cifragem = pimpl_->criptoBkp_->criptografarTexto(pimpl_->editorTranscricao->toPlainText());
    if (!cifragem)
        return;

    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    const QString base = dir + "/" + pimpl_->arquivoBackup;

    // ID-46: profundidade histórica de recuperação. Mantém N backups cifrados em
    // rotação: slot _0 = mais recente, _N-1 = mais antigo. N clampado a >= 1
    // (fail-safe: valor 0/negativo desativaria a recuperação silenciosamente).
    const int n =
        std::max(1, QSettings().value(SK::kNumBackupSessoes, SK::kNumBackupSessoesDefault).toInt());
    const auto slot = [&base](int i) { return base + "_" + QString::number(i); };

    // Shift do mais antigo para o mais novo: _N-2 -> _N-1, ..., _0 -> _1.
    // Iterar de cima para baixo evita sobrescrever um slot antes de movê-lo.
    // O conteúdo de _N-1 (mais antigo) é descartado por rename() sobre o destino.
    for (int i = n - 2; i >= 0; --i) {
        const QString origem = slot(i);
        const QString destino = slot(i + 1);
        if (QFile::exists(origem)) {
            QFile::remove(destino); // rename() não sobrescreve no Qt/POSIX
            QFile::rename(origem, destino);
        }
    }

    // Grava o backup mais recente no slot _0.
    QFile f(slot(0));
    bool gravou = false;
    if (f.open(QIODevice::WriteOnly)) {
        // ID-274 (CWE-732): backup de consulta médica — 0600 obrigatório.
        f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        gravou = (f.write(*cifragem) == cifragem->size());
        f.close();
    }
    // ID-46: só desarma o dirty flag se a gravação foi integral — uma falha de I/O
    // mantém a sessão suja para nova tentativa no próximo tick (fail-secure).
    if (gravou)
        pimpl_->sessaoSuja_ = false;
}

void JanelaPrincipal::verificarSessaoPerdida() {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    const QString base = dir + "/" + pimpl_->arquivoBackup;
    const int n =
        std::max(1, QSettings().value(SK::kNumBackupSessoes, SK::kNumBackupSessoesDefault).toInt());

    // ID-46: monta a lista de candidatos do mais recente ao mais antigo:
    // _0, _1, ..., _N-1, e por fim o arquivo legado sem sufixo (versões < ID-46).
    QStringList candidatos;
    for (int i = 0; i < n; ++i)
        candidatos << base + "_" + QString::number(i);
    candidatos << base; // legado

    // Descobre se há algo a recuperar antes de perguntar ao usuário.
    bool existeBackup = false;
    for (const QString& c : candidatos) {
        if (QFile::exists(c)) {
            existeBackup = true;
            break;
        }
    }

    if (!existeBackup)
        return;

    // ID-76: wipe criptográfico do slot antes de remover. Sobrescreve o conteúdo
    // com zeros (mesmo tamanho original) e força flush ao disco ANTES do remove —
    // garante o apagamento mesmo em sistemas de arquivos sem secure_delete (o
    // backup é dado médico cifrado, mas a defesa-em-profundidade exige wipe).
    // tamanho <= 0 (arquivo vazio/ausente) pula a escrita; o remove segue mesmo assim.
    const auto wipeArquivo = [](const QString& caminho, qint64 tamanho) {
        if (tamanho > 0) {
            QFile w(caminho);
            if (w.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                w.write(QByteArray(static_cast<qsizetype>(tamanho), '\0'));
                w.flush();
                w.close();
            }
        }
        QFile::remove(caminho);
    };

    const bool retomar = mostrarDialogoSessaoInterrompida();

    if (retomar) {
        // Tenta cada slot em ordem; o primeiro backup decifrável e não-vazio vence.
        // ID-118: backup ilegível (corrupção/chave errada) → pula para o próximo.
        bool recuperou = false;
        for (const QString& c : candidatos) {
            if (recuperou || !QFile::exists(c))
                continue;
            QFile f(c);
            if (!f.open(QIODevice::ReadOnly))
                continue;
            const qint64 tamanhoOriginal = f.size(); // ID-76: capturado p/ wipe
            QByteArray cifrado = f.readAll();
            f.close();
            auto texto = pimpl_->criptoBkp_->descriptografarTexto(cifrado);
            // LGPD: zera o buffer cifrado lido (não é PII em claro, mas é higiene).
            if (!cifrado.isEmpty())
                OPENSSL_cleanse(cifrado.data(), cifrado.size());
            // ID-231: *texto é SecureString → borda para QString no setPlainText. O
            // SecureString temporário se auto-zera ao fim da iteração.
            if (texto && !texto->empty()) {
                pimpl_->editorTranscricao->setPlainText(
                    QString::fromUtf8(texto->data(), static_cast<int>(texto->size())));
                recuperou = true; // recuperou — não tentar slots mais antigos
            }
            // ID-76: wipe do slot já lido (recuperado ou ilegível) antes de remover.
            wipeArquivo(c, tamanhoOriginal);
        }
    }

    // Wipe + remove dos slots restantes (descartados, ou não tocados na retomada).
    // A recuperação é única: o crash recovery não persiste entre execuções.
    for (const QString& c : candidatos) {
        if (!QFile::exists(c))
            continue;
        wipeArquivo(c, QFileInfo(c).size());
    }
}

// ID-76: dialog customizado de crash recovery. Substitui o QMessageBox::question
// genérico por um QDialog com ícone de aviso e ações explícitas (Retomar/Descartar),
// para que o usuário compreenda que a sessão anterior foi interrompida. Retorna
// true se o usuário escolheu retomar; false se descartou ou fechou o diálogo.
// Testado via test_acceptance.cpp (atdd_) — a UX não é unit-testável isoladamente
// (depende de QFileSystem + keystore + janela completa).
bool JanelaPrincipal::mostrarDialogoSessaoInterrompida() {
    QDialog dialog(this);
    dialog.setWindowTitle("Sessão Interrompida");
    dialog.setMinimumWidth(400); // responsivo: piso, não tamanho fixo

    auto* layout = new QVBoxLayout(&dialog);

    auto* linha = new QHBoxLayout();
    auto* iconeLabel = new QLabel(&dialog);
    const QIcon iconeAviso = dialog.style()->standardIcon(QStyle::SP_MessageBoxWarning);
    const int lado = dialog.style()->pixelMetric(QStyle::PM_MessageBoxIconSize);
    iconeLabel->setPixmap(iconeAviso.pixmap(QSize(lado, lado)));
    iconeLabel->setAlignment(Qt::AlignTop);

    auto* textoLabel = new QLabel("A última sessão foi interrompida de forma inesperada.\n\n"
                                  "Deseja retomar a sessão salva ou descartá-la?",
                                  &dialog);
    textoLabel->setWordWrap(true);

    linha->addWidget(iconeLabel);
    linha->addWidget(textoLabel, 1);
    layout->addLayout(linha);

    auto* botoes = new QDialogButtonBox(&dialog);
    auto* btnRetomar = botoes->addButton("Retomar Sessão", QDialogButtonBox::AcceptRole);
    botoes->addButton("Descartar", QDialogButtonBox::RejectRole);
    btnRetomar->setDefault(true);
    connect(botoes, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(botoes, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(botoes);

    return dialog.exec() == QDialog::Accepted;
}

void JanelaPrincipal::alternarTema() {
    pimpl_->themeMgr->nextTheme();
    pimpl_->actTema->setText(pimpl_->themeMgr->themeIconName());
}

void JanelaPrincipal::abrirConfiguracoes() {
    // BUG 2: injeta a porta de download/presença de modelos para o combo de modelo
    // STT listar somente os baixados. O GerenciadorModelos concreto (dono = Foundation)
    // implementa IGerenciadorModelos E IDownloadModelos (cross-cast seguro, polimórfico).
    IDownloadModelos* download =
        dynamic_cast<IDownloadModelos*>(pimpl_->foundation->gerenciadorModelos());
    PainelConfiguracoes dialog(this, nullptr, nullptr, download);
    dialog.exec();
}

void JanelaPrincipal::adicionarTermoDicionario() {
    QStringList opcoes = {"Sigla", "Medicamento"};
    bool ok;
    QString tipo =
        QInputDialog::getItem(this, "Adicionar ao Dicionário", "Tipo:", opcoes, 0, false, &ok);
    if (!ok)
        return;

    if (tipo == "Sigla") {
        QString sigla = QInputDialog::getText(this, "Nova Sigla",
                                              "Sigla (ex: PA):", QLineEdit::Normal, "", &ok);
        if (!ok || sigla.isEmpty())
            return;
        QString significado =
            QInputDialog::getText(this, "Nova Sigla", "Significado:", QLineEdit::Normal, "", &ok);
        if (!ok || significado.isEmpty())
            return;

        if (pimpl_->dicionario_->adicionarSigla(sigla, significado)) {
            QMessageBox::information(this, "Sucesso",
                                     "Sigla adicionada. Reinicie a gravação para aplicar.");
        }
    } else {
        QString nome =
            QInputDialog::getText(this, "Novo Medicamento", "Nome:", QLineEdit::Normal, "", &ok);
        if (!ok || nome.isEmpty())
            return;

        if (pimpl_->dicionario_->adicionarMedicamento(nome)) {
            QMessageBox::information(this, "Sucesso", "Medicamento cadastrado.");
        }
    }
}

void JanelaPrincipal::copiarParaClipboard() {
    // ID-89: o texto copiado pode conter dados clínicos em claro e o clipboard é um
    // canal de vazamento (histórico do gerenciador, colagem em sistemas externos).
    // Mesmo fail-secure do export (ID-171): só suprime o aviso com opt-out consciente.
    QSettings settings;
    const bool avisoSuprimido =
        settings.value(SK::kClipboardAvisoLgpd).toString() == QStringLiteral("nao_mostrar");
    if (!avisoSuprimido) {
        QDialog aviso(this);
        aviso.setWindowTitle("Copiar Dados Clínicos");
        auto* layout = new QVBoxLayout(&aviso);

        auto* texto =
            new QLabel("O texto copiado pode conter dados médicos confidenciais.\n"
                       "Proteja o clipboard e não cole em sistemas externos não-autorizados.",
                       &aviso);
        texto->setWordWrap(true);
        layout->addWidget(texto);

        auto* naoMostrar = new QCheckBox("Não mostrar novamente", &aviso);
        layout->addWidget(naoMostrar);

        auto* botoes = new QHBoxLayout();
        auto* botaoCancelar = new QPushButton("Cancelar", &aviso);
        auto* botaoCopiar = new QPushButton("Copiar", &aviso);
        botaoCopiar->setDefault(true);
        botoes->addStretch();
        botoes->addWidget(botaoCancelar);
        botoes->addWidget(botaoCopiar);
        layout->addLayout(botoes);

        connect(botaoCopiar, &QPushButton::clicked, &aviso, &QDialog::accept);
        connect(botaoCancelar, &QPushButton::clicked, &aviso, &QDialog::reject);

        if (aviso.exec() != QDialog::Accepted) {
            return; // usuário abortou a cópia
        }
        if (naoMostrar->isChecked()) {
            settings.setValue(SK::kClipboardAvisoLgpd, QStringLiteral("nao_mostrar"));
        }
    }

    if (!pimpl_->segmentosExibidos_.isEmpty()) {
        QString texto = pimpl_->formatadores.at(2)->formatar(pimpl_->segmentosExibidos_,
                                                             pimpl_->aliasesAtuais_);
        QGuiApplication::clipboard()->setText(texto);
    } else {
        QGuiApplication::clipboard()->setText(pimpl_->editorTranscricao->toPlainText());
    }
    QToolTip::showText(QCursor::pos(), "Copiado! ✅", this);
}

void JanelaPrincipal::sobre() {
    QMessageBox::about(
        this, "Sobre o Transcritor Médico",
        "<h2>🩺 Transcritor Médico (voice-medical-transcriber)</h2>"
        "<p><b>Autor:</b> Dr. Petrus Silva Costa<br>"
        "<b>Início do Projeto:</b> 29/03/2026<br>"
        "<b>Licença:</b> GNU Affero General Public License v3.0 (AGPL-3.0)<br>"
        "<b>Tecnologias:</b> C++23 / Qt6 / sherpa-onnx / ONNX Runtime</p>"
        "<hr>"
        "<p>Transcritor local de alta performance com diarização e supressão de ruído neural.<br>"
        "Focado em privacidade médica (LGPD) e produtividade clínica.</p>"
        "<p><b>Contato:</b> <a href='mailto:psilva.md@gmail.com'>psilva.md@gmail.com</a><br>"
        "<b>Repositório:</b> <a "
        "href='https://codeberg.org/drpetrus/voice-medical-transcriber'>Codeberg (Forks & "
        "Sugestões)</a></p>");
}
void JanelaPrincipal::abrirArquivo() {}
void JanelaPrincipal::exportarTranscricao() {
    if (pimpl_->segmentosExibidos_.isEmpty() &&
        pimpl_->editorTranscricao->toPlainText().isEmpty()) {
        QMessageBox::warning(this, "Aviso", "Não há texto para exportar.");
        return;
    }

    QSettings settings;

    // ID-293b: gate de revisão nominal obrigatória NO EXPORT. Invariante clínica:
    // nenhum prontuário exportado pode conter falante de rótulo genérico
    // (pessoa_N / PACIENTE_N / MANUAL_N / Desconhecido). O gate age SOMENTE no export — o
    // banco cifrado interno pode manter pessoa_N transitório. Falantes
    // descartados como ruído têm seus segmentos filtrados do conjunto exportado.
    // Roda antes do aviso LGPD: primeiro identifica-se quem fala, depois confirma-se
    // o dado clínico em claro.
    QStringList descartadosExport;
    {
        const QStringList pendentes =
            GateRevisaoFalantes::pendentes(pimpl_->segmentosExibidos_, pimpl_->aliasesAtuais_);
        if (!pendentes.isEmpty()) {
            DialogoRevisaoFalantes dialogo(pendentes, pimpl_->aliasesAtuais_, this);
            // Nomear no gate persiste no AliasMap cifrado pelo caminho existente.
            connect(&dialogo, &DialogoRevisaoFalantes::falanteNomeado, this,
                    &JanelaPrincipal::onFalanteRenomeado);
            if (dialogo.exec() != QDialog::Accepted)
                return; // Cancelar aborta o export — nenhum arquivo é gerado.
            descartadosExport = dialogo.descartados();
        }
    }

    // ID-171: export = dado médico em claro. A anonimização por regex (ID-145)
    // remove PII estruturada (CPF/RG/tel), mas texto clínico livre (nome, queixa,
    // diagnóstico) NÃO é desidentificável por regex. Exigir confirmação explícita
    // do usuário (fail-secure: só suprime com opt-out consciente).
    const bool avisoSuprimido =
        settings.value(SK::kExportAvisoLgpd).toString() == QStringLiteral("nao_mostrar");
    if (!avisoSuprimido) {
        QDialog aviso(this);
        aviso.setWindowTitle("Atenção — Dados clínicos");
        auto* layout = new QVBoxLayout(&aviso);

        auto* texto = new QLabel("Este arquivo conterá dados clínicos em texto claro.\n"
                                 "Mascaramento por regex não substitui desidentificação. "
                                 "Proteja o arquivo exportado.",
                                 &aviso);
        texto->setWordWrap(true);
        layout->addWidget(texto);

        auto* naoMostrar = new QCheckBox("Não mostrar novamente", &aviso);
        layout->addWidget(naoMostrar);

        auto* botoes = new QHBoxLayout();
        auto* botaoCancelar = new QPushButton("Cancelar", &aviso);
        auto* botaoOk = new QPushButton("OK", &aviso);
        botaoOk->setDefault(true);
        botoes->addStretch();
        botoes->addWidget(botaoCancelar);
        botoes->addWidget(botaoOk);
        layout->addLayout(botoes);

        connect(botaoOk, &QPushButton::clicked, &aviso, &QDialog::accept);
        connect(botaoCancelar, &QPushButton::clicked, &aviso, &QDialog::reject);

        if (aviso.exec() != QDialog::Accepted) {
            return; // usuário abortou o export
        }
        if (naoMostrar->isChecked()) {
            settings.setValue(SK::kExportAvisoLgpd, QStringLiteral("nao_mostrar"));
        }
    }

    QString tipo = settings.value(SK::kUiTipoPastaSaida, "padrao").toString();
    QString pasta;

    if (tipo == "desktop") {
        pasta = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    } else if (tipo == "custom") {
        pasta = settings.value(SK::kUiPastaSaida, QDir::homePath()).toString();
    } else {
        pasta = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    }

    int idFormato = pimpl_->grupoFormatos->checkedId();
    if (idFormato < 0)
        idFormato = 0;

    QString extension = "txt";
    if (pimpl_->formatadores.count(idFormato)) {
        extension = pimpl_->formatadores.at(idFormato)->extensao();
    }

    QString timestamp = QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss");
    QString fileName = QString("Transcricao_%1.%2").arg(timestamp, extension);
    QString filePath = QDir(pasta).filePath(fileName);

    // W5 ID-185 Fase 2: formatação + mascaramento de PII (ID-145) + escrita movidos
    // para o ControladorExport. A janela só extrai o estado da UI (segmentos, aliases,
    // formato escolhido, texto livre do editor) e traduz o resultado em feedback.
    // ID-293b: segmentos de falantes descartados como ruído NÃO entram no arquivo
    // exportado (filtro só no export — o banco interno não é tocado).
    const QVector<SegmentoTranscricao> segmentosExport =
        GateRevisaoFalantes::filtrarDescartados(pimpl_->segmentosExibidos_, descartadosExport);

    auto resultado =
        pimpl_->controladorExport_->exportar(segmentosExport, pimpl_->aliasesAtuais_, idFormato,
                                             pimpl_->editorTranscricao->toPlainText(), filePath);

    if (resultado) {
        QMessageBox::information(this, "Sucesso",
                                 "Arquivo exportado com sucesso em:\n" + resultado.value());
        return;
    }

    QString erro;
    switch (resultado.error()) {
    case ErroExport::PathVazio:
        erro = "Destino do arquivo não definido.";
        break;
    case ErroExport::SemConteudo:
        erro = "Não há texto para exportar.";
        break;
    case ErroExport::FalhaEscrita:
        erro = "Falha ao criar o arquivo em:\n" + filePath;
        break;
    }
    QMessageBox::critical(this, "Erro", erro);
}

// ID-SDD-TASK3: exporta em par atomico SRT (legenda diarizada) + TXT (transcript com
// data-hora) a partir do mesmo conjunto de segmentos/aliases revisados. O gate de
// revisao de falantes e o aviso LGPD rodam uma unica vez — identico ao fluxo de
// exportarTranscricao — antes de qualquer escrita em disco.
void JanelaPrincipal::exportarDiarizadoSrtTxt() {
    if (pimpl_->segmentosExibidos_.isEmpty() &&
        pimpl_->editorTranscricao->toPlainText().isEmpty()) {
        QMessageBox::warning(this, "Aviso", "Nao ha texto para exportar.");
        return;
    }

    QSettings settings;

    // Gate de revisao nominal — identico ao exportarTranscricao. Roda uma vez para
    // os dois arquivos; falantes descartados sao filtrados do conjunto exportado.
    QStringList descartadosExport;
    {
        const QStringList pendentes =
            GateRevisaoFalantes::pendentes(pimpl_->segmentosExibidos_, pimpl_->aliasesAtuais_);
        if (!pendentes.isEmpty()) {
            DialogoRevisaoFalantes dialogo(pendentes, pimpl_->aliasesAtuais_, this);
            connect(&dialogo, &DialogoRevisaoFalantes::falanteNomeado, this,
                    &JanelaPrincipal::onFalanteRenomeado);
            if (dialogo.exec() != QDialog::Accepted)
                return;
            descartadosExport = dialogo.descartados();
        }
    }

    // Aviso LGPD — identico ao exportarTranscricao. Roda uma vez para o par.
    const bool avisoSuprimido =
        settings.value(SK::kExportAvisoLgpd).toString() == QStringLiteral("nao_mostrar");
    if (!avisoSuprimido) {
        QDialog aviso(this);
        aviso.setWindowTitle("Atencao -- Dados clinicos");
        auto* layout = new QVBoxLayout(&aviso);

        auto* texto = new QLabel("Este arquivo contera dados clinicos em texto claro.\n"
                                 "Mascaramento por regex nao substitui desidentificacao. "
                                 "Proteja os arquivos exportados.",
                                 &aviso);
        texto->setWordWrap(true);
        layout->addWidget(texto);

        auto* naoMostrar = new QCheckBox("Nao mostrar novamente", &aviso);
        layout->addWidget(naoMostrar);

        auto* botoes = new QHBoxLayout();
        auto* botaoCancelar = new QPushButton("Cancelar", &aviso);
        auto* botaoOk = new QPushButton("OK", &aviso);
        botaoOk->setDefault(true);
        botoes->addStretch();
        botoes->addWidget(botaoCancelar);
        botoes->addWidget(botaoOk);
        layout->addLayout(botoes);

        connect(botaoOk, &QPushButton::clicked, &aviso, &QDialog::accept);
        connect(botaoCancelar, &QPushButton::clicked, &aviso, &QDialog::reject);

        if (aviso.exec() != QDialog::Accepted)
            return;
        if (naoMostrar->isChecked())
            settings.setValue(SK::kExportAvisoLgpd, QStringLiteral("nao_mostrar"));
    }

    // Resolve pasta de destino — identica a exportarTranscricao.
    QString tipo = settings.value(SK::kUiTipoPastaSaida, "padrao").toString();
    QString pasta;
    if (tipo == "desktop") {
        pasta = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    } else if (tipo == "custom") {
        pasta = settings.value(SK::kUiPastaSaida, QDir::homePath()).toString();
    } else {
        pasta = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    }

    // Pede ao usuario o caminho base via QFileDialog. A extensao sugerida e .srt;
    // o nome base e reutilizado para derivar ambos os arquivos.
    const QString timestamp = QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss");
    const QString sugestao = QDir(pasta).filePath(QString("Transcricao_%1.srt").arg(timestamp));
    const QString caminhoEscolhido = QFileDialog::getSaveFileName(
        this, "Exportar diarizado (SRT + TXT) -- escolha o arquivo SRT", sugestao,
        "Legenda SRT (*.srt)");
    if (caminhoEscolhido.isEmpty())
        return; // usuario cancelou

    // Deriva a base (sem extensao) para os dois caminhos de saida.
    const QFileInfo fi(caminhoEscolhido);
    const QString base = fi.path() + "/" + fi.completeBaseName();

    // Conjunto de segmentos revisados (falantes descartados filtrados) — unico para
    // os dois exports. A mascara de PII roda dentro do ControladorExport.
    const QVector<SegmentoTranscricao> segmentosExport =
        GateRevisaoFalantes::filtrarDescartados(pimpl_->segmentosExibidos_, descartadosExport);
    const QString textoFallback = pimpl_->editorTranscricao->toPlainText();

    // Exporta SRT (idFormato=1) e TXT (idFormato=2) com o mesmo conteudo.
    const auto rSrt = pimpl_->controladorExport_->exportar(segmentosExport, pimpl_->aliasesAtuais_,
                                                           /*SRT*/ 1, textoFallback, base + ".srt");
    const auto rTxt = pimpl_->controladorExport_->exportar(segmentosExport, pimpl_->aliasesAtuais_,
                                                           /*TXT*/ 2, textoFallback, base + ".txt");

    // Trata erros com o mesmo padrao de mensagens de exportarTranscricao.
    const auto descricaoErro = [](ErroExport e, const QString& path) -> QString {
        switch (e) {
        case ErroExport::PathVazio:
            return "Destino do arquivo nao definido.";
        case ErroExport::SemConteudo:
            return "Nao ha texto para exportar.";
        case ErroExport::FalhaEscrita:
            return "Falha ao criar o arquivo em:\n" + path;
        }
        return "Erro desconhecido.";
    };

    QStringList erros;
    if (!rSrt)
        erros << descricaoErro(rSrt.error(), base + ".srt");
    if (!rTxt)
        erros << descricaoErro(rTxt.error(), base + ".txt");

    if (!erros.isEmpty()) {
        QMessageBox::critical(this, "Erro ao exportar", erros.join("\n\n"));
        return;
    }

    // Sucesso: ambos os arquivos foram gerados.
    pimpl_->labelStatus->setText(QString("Exportado: %1.srt + %1.txt").arg(fi.completeBaseName()));
    QMessageBox::information(this, "Exportacao concluida",
                             QString("Arquivos exportados com sucesso:\n%1.srt\n%1.txt").arg(base));
}

void JanelaPrincipal::abrirAjuda() {
    JanelaAjuda ajuda(this);
    ajuda.exec();
}

#include <QGraphicsBlurEffect>

// ID-124: struct e função livre para leitura de /proc/stat em worker thread
namespace {

struct HardwareStatus {
    double cpuPercent = 0.0;
    long long user = 0;
    long long userLow = 0;
    long long sys = 0;
    long long idle = 0;
};

HardwareStatus lerHardwareCPU(long long lastUser, long long lastUserLow, long long lastSys,
                              long long lastIdle) {
    HardwareStatus s;
    std::ifstream file("/proc/stat");
    std::string line;
    if (std::getline(file, line)) {
        std::stringstream ss(line);
        std::string cpu;
        ss >> cpu >> s.user >> s.userLow >> s.sys >> s.idle;
    }

    const long long totalDiff = (s.user - lastUser) + (s.userLow - lastUserLow) + (s.sys - lastSys);
    const long long idleDiff = s.idle - lastIdle;
    if (totalDiff + idleDiff > 0) {
        s.cpuPercent =
            (static_cast<double>(totalDiff) / static_cast<double>(totalDiff + idleDiff)) * 100.0;
    }
    return s;
}

} // namespace

// ID-124: leitura de /proc/stat movida para worker thread; apenas atualização
// dos QLabels ocorre na UI thread (slot finished() via Qt::AutoConnection).
void JanelaPrincipal::atualizarStatusHardware() {
    const long long lu = pimpl_->cpuLastUser;
    const long long lul = pimpl_->cpuLastUserLow;
    const long long ls = pimpl_->cpuLastSys;
    const long long li = pimpl_->cpuLastIdle;

    auto* watcher = new QFutureWatcher<HardwareStatus>(this);
    // ID-193: lambda capturava `this` raw; se a janela for destruída antes de
    // `finished` disparar → acesso a pimpl_ destruído (UAF). QPointer garante no-op.
    connect(watcher, &QFutureWatcher<HardwareStatus>::finished, this,
            [guard = QPointer<JanelaPrincipal>(this), watcher]() {
                if (!guard) {
                    watcher->deleteLater();
                    return;
                }
                const HardwareStatus s = watcher->result();
                guard->pimpl_->cpuLastUser = s.user;
                guard->pimpl_->cpuLastUserLow = s.userLow;
                guard->pimpl_->cpuLastSys = s.sys;
                guard->pimpl_->cpuLastIdle = s.idle;

                QString gpu = guard->pimpl_->foundation->infoHardware();
                // W8 ID-54: engine STT ativo na StatusBar. A escolha vive em
                // QSettings[kAiEngine] (gravada pela ModelPage do Wizard); config = infra,
                // ler aqui não viola clean arch (mesmo padrão de ID-17/ID-10) nem incha a
                // porta IFoundation com um getter de nome de engine (ISP).
                const QString engine =
                    QSettings{}
                        .value(SK::kAiEngine, QLatin1String(SeletorEngine::kEngineWhisper))
                        .toString();
                guard->pimpl_->labelHardwareStatus->setText(
                    QString("🧠 %1 | 💻 CPU: %2% | 🚀 GPU: %3  ")
                        .arg(engine)
                        .arg(static_cast<int>(s.cpuPercent))
                        .arg(gpu));
                watcher->deleteLater();
            });
    watcher->setFuture(QtConcurrent::run(lerHardwareCPU, lu, lul, ls, li));
}

void JanelaPrincipal::alternarPrivacidade() {
    if (pimpl_->actPrivacidade->isChecked()) {
        if (!pimpl_->blurEffect_) {
            // ID-69: blurEffect Wayland — validado comportamento; blur é
            // renderizado pelo compositor (pode variar por backend)
            pimpl_->blurEffect_ = new QGraphicsBlurEffect();
            pimpl_->blurEffect_->setBlurRadius(10);
            pimpl_->editorTranscricao->setGraphicsEffect(pimpl_->blurEffect_);
        }
        pimpl_->blurEffect_->setEnabled(true);
        pimpl_->labelStatus->setText("🕶 Modo Stealth Ativo");
    } else {
        if (pimpl_->blurEffect_)
            pimpl_->blurEffect_->setEnabled(false);
        if (pimpl_->gravando)
            pimpl_->labelStatus->setText("🎤 Gravando...");
        else
            pimpl_->labelStatus->setText("Pronto");
    }
}
