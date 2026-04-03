import re

with open('src/frontend/janela_principal.cpp', 'r') as f:
    content = f.read()

# 1. Garantir o include
if '#include "foundation/foundation.hpp"' not in content:
    content = '#include "foundation/foundation.hpp"\n' + content

# 2. Restaurar Impl completa e Construtor
impl_restored = """struct JanelaPrincipal::Impl {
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

    std::unique_ptr<Foundation> foundation;
    ThemeManager* themeMgr;
    MiniPainel* miniPainel = nullptr;
    QButtonGroup* grupoFormatos;
    QPushButton* botaoExportar;
    QCheckBox* checkSalvarAudio;
    
    bool gravando;
    std::map<int, std::unique_ptr<IFormatador>> formatadores;

    QTimer* timerBackup;
    QTimer* timerHardware;
    const QString arquivoBackup = "session_recovery.enc";
};"""

content = re.sub(r"struct JanelaPrincipal::Impl \{.*?\};", impl_restored, content, flags=re.DOTALL)

constructor_fix = """JanelaPrincipal::JanelaPrincipal(QWidget* parent)
    : QMainWindow(parent)
    , pimpl_(std::make_unique<Impl>())
{
    pimpl_->gravando = false;
    pimpl_->themeMgr = new ThemeManager(this);
    
    pimpl_->foundation = std::make_unique<Foundation>(this);
    pimpl_->foundation->inicializar();
    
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
    
    verificarHardware();
    verificarSessaoPerdida();
}"""

content = re.sub(r"JanelaPrincipal::JanelaPrincipal\(QWidget\* parent\).*?\{.*?\}", constructor_fix, content, flags=re.DOTALL)

# 3. Limpar acessos órfãos
content = content.replace("pimpl_->bufferAudio.clear();", "// bufferAudio movido")

with open('src/frontend/janela_principal.cpp', 'w') as f:
    f.write(content)
