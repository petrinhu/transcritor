import re

with open('src/frontend/janela_principal.cpp', 'r') as f:
    content = f.read()

# 1. Substituir struct Impl
impl_new = open('src/frontend/janela_principal.cpp_impl_restored', 'r').read()
content = re.sub(r"struct JanelaPrincipal::Impl \{.*?\};", impl_new, content, flags=re.DOTALL)

# 2. Atualizar Construtor
constructor_new = """JanelaPrincipal::JanelaPrincipal(QWidget* parent)
    : QMainWindow(parent)
    , pimpl_(std::make_unique<Impl>())
{
    pimpl_->gravando = false;
    pimpl_->themeMgr = new ThemeManager(this);
    
    // Inicializa a Fundação (Processo de Fundação)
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

content = re.sub(r"JanelaPrincipal::JanelaPrincipal\(QWidget\* parent\).*?\{.*?setupUI\(\);.*?\}", constructor_new, content, flags=re.DOTALL)

# 3. Atualizar setupConexoes para usar foundation
# (Mudanças em pimpl_->capturador para pimpl_->foundation->capturador())
content = content.replace("pimpl_->capturador.get()", "pimpl_->foundation->capturador()")
content = content.replace("pimpl_->comandos.get()", "pimpl_->foundation->comandos()")

# 4. Atualizar iniciarGravacao e pararGravacao
content = content.replace("pimpl_->capturador->iniciar()", "pimpl_->foundation->iniciarSessao()")
content = content.replace("pimpl_->capturador->parar()", "pimpl_->foundation->pararSessao()")
content = content.replace("pimpl_->capturador->pausar()", "pimpl_->foundation->capturador()->pausar()")
content = content.replace("pimpl_->capturador->retomar()", "pimpl_->foundation->capturador()->retomar()")

# 5. Atualizar verificarHardware
content = content.replace("pimpl_->detector.getNomeBackend()", "pimpl_->foundation->infoHardware()")

with open('src/frontend/janela_principal.cpp', 'w') as f:
    f.write(content)
print("JanelaPrincipal.cpp refatorada para usar Foundation!")
