#pragma once

#include "foundation/IDispositivosAudio.hpp"
#include "foundation/IDownloadModelos.hpp"
#include <QJsonDocument>
#include <QWizard>
#include <memory>

class QCheckBox;
class QComboBox;
class QListWidget;
class QLabel;
class QProgressBar;
class QPushButton;
class QLineEdit;
class QFrame;
class QVBoxLayout;
class QTimer;
class QAudioSource;
class QIODevice;
class QCloseEvent;

/**
 * @class SetupWizard
 * @brief Assistente de configuração — exibido ao iniciar conforme preferência do usuário.
 *
 * ID 20: lógica "mostrar ao iniciar" com checkbox padrão ✅.
 * Chave QSettings: "geral/exibir_wizard_ao_iniciar" (padrão: true).
 * A preferência é salva SOMENTE ao aceitar (Finish), nunca ao cancelar.
 */
class SetupWizard : public QWizard {
    Q_OBJECT

public:
    /**
     * @brief Constrói o wizard.
     *
     * ID-184: as páginas dependem apenas de portas (IDispositivosAudio,
     * IDownloadModelos), nunca de concretos do Backend. Por padrão (ambos nullptr),
     * o wizard age como composition root local e cria os concretos
     * (CapturadorAudio, GerenciadorModelos) de que é dono — preservando os call
     * sites existentes `SetupWizard wizard;`. Os parâmetros (não-owning) permitem
     * injetar fakes/mocks em teste sem instanciar o Backend.
     *
     * @param parent       Widget pai (Qt ownership).
     * @param dispositivos Porta de enumeração de microfones (nullptr → cria concreto).
     * @param download     Porta de download de modelos (nullptr → cria concreto).
     *
     * `parent` vem primeiro para preservar os call sites `SetupWizard wizard;` e
     * `new SetupWizard(this)` sem alteração.
     */
    explicit SetupWizard(QWidget* parent = nullptr, IDispositivosAudio* dispositivos = nullptr,
                         IDownloadModelos* download = nullptr);
    ~SetupWizard() override;

    /** Retorna true se o wizard deve ser exibido ao iniciar (lê QSettings). */
    static bool deveExibir();

    /**
     * @brief Retorna true se a configuração inicial JÁ foi concluída ao menos uma vez.
     *
     * Lê SK::kGeralSetupConcluido (default false). Enquanto false, o wizard é
     * OBRIGATÓRIO: não pode ser cancelado, fechado (X) ou descartado por Esc.
     */
    static bool jaConcluiuSetup();

    /**
     * @brief Retorna true quando o cancelamento está bloqueado (primeiro uso).
     *
     * Equivalente a !jaConcluiuSetup() — exposto para a UI e os testes.
     */
    [[nodiscard]] bool cancelamentoBloqueado() const;

protected:
    /// No primeiro uso (cancelamentoBloqueado()) ignora o reject (não chama a base);
    /// após a 1ª conclusão delega a QWizard::reject() normalmente.
    void reject() override;

    /// No primeiro uso ignora o fechamento pela barra de título (X); depois, base.
    void closeEvent(QCloseEvent* event) override;

private slots:
    void salvarPreferencia();

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};

// ── Páginas ───────────────────────────────────────────────────────────────────

class WelcomePage : public QWizardPage {
    Q_OBJECT
public:
    explicit WelcomePage(QWidget* parent = nullptr);

    /** Retorna o estado atual do checkbox "Exibir ao iniciar". */
    bool mostrarSempre() const;

    /**
     * @brief Revela o aviso de que a configuração inicial é OBRIGATÓRIA.
     *
     * Chamado pelo SetupWizard apenas no primeiro uso. Por padrão o aviso fica
     * oculto (consultas posteriores ao wizard não devem reexibi-lo).
     */
    void mostrarAvisoObrigatorio();

private:
    QCheckBox* checkMostrar_ = nullptr;
    QLabel* avisoObrigatorio_ = nullptr;
};

class AudioPage : public QWizardPage {
    Q_OBJECT
public:
    /**
     * @param dispositivos Porta de enumeração de microfones (não-owning; injetada
     *                     pelo SetupWizard). Pode ser nullptr em testes que apenas
     *                     inspecionam widgets — nesse caso o combo fica vazio.
     */
    explicit AudioPage(IDispositivosAudio* dispositivos = nullptr, QWidget* parent = nullptr);
    ~AudioPage() override;
    bool validatePage() override;

private slots:
    /// Inicia uma captura de teste de ~2s no dispositivo selecionado, medindo RMS ao vivo.
    void iniciarTeste();
    /// Lê o áudio acumulado, atualiza o medidor de nível e detecta presença de sinal.
    void medirNivel();
    /// Encerra a captura de teste e emite o veredito (sinal detectado / sem sinal).
    void finalizarTeste();

private:
    /// Mapeia a descrição selecionada no combo ao QAudioDevice do sistema (vazio se não achar).
    void abrirFonteParaDispositivoSelecionado();
    void pararFonte();

    IDispositivosAudio* dispositivos_ = nullptr; // não-owning (injetado)
    QComboBox* comboDispositivos_ = nullptr;
    QPushButton* btnTestar_ = nullptr;
    QProgressBar* barraNivel_ = nullptr;
    QLabel* labelVeredito_ = nullptr;

    // ID-117: validação de nível ao vivo. Medição é assíncrona (sinais ao longo de
    // ~2s), por isso é feita aqui na UI com QAudioSource — a porta IDispositivosAudio
    // é PURA/síncrona (só enumera) e não comporta um teste assíncrono sem se
    // descaracterizar. É preocupação de diagnóstico de UI, não de domínio.
    std::unique_ptr<QAudioSource> fonteTeste_;
    QIODevice* ioTeste_ = nullptr; // não-owning (vive em fonteTeste_)
    QTimer* timerAmostra_ = nullptr;
    QTimer* timerFim_ = nullptr;
    float picoRms_ = 0.0f;
};

/**
 * @class PaginaIdentificacao
 * @brief Página de identificação clínica do wizard (BUG 2) — entre AudioPage e ModelPage.
 *
 * Coleta dois ajustes que antes só existiam fora do wizard e ficavam nos defaults:
 *  - Especialidade médica (SK::kEspecialidadeMedica): alimenta o initial prompt do STT
 *    (GerenciadorPrompts). O combo guarda o id lowercase em Qt::UserRole (o que o
 *    foundation.cpp:especialidadeDeTexto espera); o texto é o rótulo de UI. NUNCA
 *    parsear o texto — segue o padrão do combo de engines (ID-286).
 *  - Nome do médico (SK::kDoctorNomeMedico): usado pela diarização para nomear o falante.
 *
 * Edição NÃO-destrutiva: pré-carrega os valores atuais do QSettings em initializePage()
 * e só persiste em validatePage() (ao avançar), como as demais páginas.
 */
class PaginaIdentificacao : public QWizardPage {
    Q_OBJECT
public:
    explicit PaginaIdentificacao(QWidget* parent = nullptr);

    void initializePage() override;
    bool validatePage() override;

private:
    QComboBox* comboEspecialidade_ = nullptr;
    QLineEdit* editNomeMedico_ = nullptr;
};

/**
 * @class ModelDownloadPage
 * @brief Página base de download de modelo — concentra a estrutura comum às páginas
 *        do wizard que baixam um modelo (Whisper, CAM++ de diarização).
 *
 * ID-155: elimina a duplicação entre ModelPage e EcapaPage e inverte a dependência —
 * consome a porta IDownloadModelos (injetada, NÃO-owning) em vez de instanciar o
 * GerenciadorModelos concreto.
 *
 * Template Method: o construtor monta os widgets comuns (botão, progresso, status,
 * URL customizada) e conecta os sinais da porta; as subclasses customizam apenas os
 * pontos de variação via virtuais protegidos.
 */
class ModelDownloadPage : public QWizardPage {
    Q_OBJECT
public:
    /**
     * @param download Porta de download injetada (não-owning; vive no SetupWizard).
     *                 Pode ser nullptr em testes que apenas inspecionam os widgets —
     *                 nesse caso os sinais de download não são conectados.
     */
    explicit ModelDownloadPage(IDownloadModelos* download = nullptr, QWidget* parent = nullptr);

    bool isComplete() const override;
    bool validatePage() override;
    /// ID-289: ao (re)entrar na página, pré-detecta um modelo já baixado (consulta
    /// LEVE via porta) e não exige novo download.
    void initializePage() override;

protected:
    /// ID-289: (re)avalia se o modeloAlvo() atual está presente no disco e ajusta o
    /// estado (baixado_, botão, status). Chamada na entrada e ao trocar a seleção —
    /// marca E desmarca, para não avançar com um modelo ausente selecionado.
    void reavaliarPresenca();

    /** Monta o conteúdo específico da subclasse no topo do layout (lista/tabela, badge). */
    virtual void montarConteudoEspecifico(QVBoxLayout* layout) = 0;

    /** Texto exibido no botão de download. */
    [[nodiscard]] virtual QString textoBotaoDownload() const = 0;

    /** Nome do modelo a baixar (fixo, ou derivado da seleção da subclasse). */
    [[nodiscard]] virtual QString modeloAlvo() const = 0;

    /** True se o evento de download (concluido/erro) com esse nome interessa a esta página. */
    [[nodiscard]] virtual bool interessaNoDownload(const QString& /*nome*/) const { return true; }

    /** Persistência + status final específico ao concluir o download com sucesso. */
    virtual void aoConcluir(const QString& nome) = 0;

    /** Hook para a subclasse desabilitar widgets próprios ao iniciar o download. */
    virtual void aoIniciarDownload() {}

    /** Hook para a subclasse reabilitar widgets próprios ao falhar o download. */
    virtual void aoFalharDownload() {}

    /** Constrói o final do layout (botão, progresso, status, URL custom) e conecta sinais. */
    void montarWidgetsComuns(QVBoxLayout* layout);

    void definirStatus(const QString& texto);
    void marcarBaixado();

    IDownloadModelos* download_ = nullptr; // não-owning (injetado)
    QPushButton* btnDownload_ = nullptr;
    QProgressBar* barraProgresso_ = nullptr;
    QLabel* labelStatus_ = nullptr;
    QCheckBox* checkUrlCustom_ = nullptr;
    QFrame* frameUrlCustom_ = nullptr;
    QLineEdit* editUrlCustom_ = nullptr;
    bool baixado_ = false;

private slots:
    void iniciarDownload();
    void atualizarProgresso(const QString& nome, float percentual);
    void downloadConcluido(const QString& nome);
    void downloadErro(const QString& nome, const QString& erro);
    void aoMarcarUrlCustomizada(bool marcado);
};

/**
 * @class ModelPage
 * @brief Página de escolha/baixa do modelo de transcrição (STT) — ID-21.
 *
 * Multi-engine (W8 ID-21, decisão D3 do líder): um QComboBox lista TODOS os engines
 * do catálogo (engines.json via GerenciadorModelos::carregarCatalogo): whisper,
 * whisper-sherpa, diarizacao-sherpa. Engines com "installed": false aparecem
 * desabilitados (cinza + "(não instalado)") — visíveis para descoberta, mas não
 * selecionáveis. Ao trocar o engine selecionado, a lista de modelos abaixo é
 * repovoada com os modelos daquele engine, mantendo as tags de compatibilidade
 * VRAM/RAM e a marcação de recomendado.
 */
class ModelPage : public ModelDownloadPage {
    Q_OBJECT
public:
    explicit ModelPage(IDownloadModelos* download = nullptr, QWidget* parent = nullptr);

protected:
    void montarConteudoEspecifico(QVBoxLayout* layout) override;
    [[nodiscard]] QString textoBotaoDownload() const override;
    [[nodiscard]] QString modeloAlvo() const override;
    /// ID-287 Bug B: a ModelPage gerencia só modelos de transcrição (Whisper et al.).
    /// Sem este filtro, ela reagia aos sinais do modelo de diarização (id "diarizacao",
    /// download da EcapaPage), exibindo o erro do modelo de voz na tela do Whisper.
    [[nodiscard]] bool interessaNoDownload(const QString& nome) const override;
    void aoConcluir(const QString& nome) override;
    void aoIniciarDownload() override;
    void aoFalharDownload() override;

private slots:
    /// Repovoa a lista de modelos com os do engine recém-selecionado no combo.
    void aoTrocarEngine(int index);

private:
    /// Popula comboEngines_ a partir do catálogo (carregarCatalogo); engines não
    /// instalados ficam desabilitados. Seleciona o primeiro engine instalado.
    void popularEngines();
    /// (Re)popula listaModelos_ com os modelos do engine `idEngine`, com tags de
    /// compatibilidade dinâmica e marcação do recomendado.
    void popularModelosDoEngine(const QString& idEngine);

    QComboBox* comboEngines_ = nullptr;
    QListWidget* listaModelos_ = nullptr;
    QJsonDocument catalogo_; // carregado 1x no construtor (carregarCatalogo)
};

class EcapaPage : public ModelDownloadPage {
    Q_OBJECT
public:
    explicit EcapaPage(IDownloadModelos* download = nullptr, QWidget* parent = nullptr);

    /// ID-287: diarização é OPCIONAL. Pular marca a etapa como concluída sem baixar,
    /// destravando o wizard (evita deadlock no 1º uso obrigatório quando a fonte
    /// do modelo está indisponível). A transcrição funciona sem diarização.
    void pular();

    [[nodiscard]] bool isComplete() const override;
    bool validatePage() override; // ID-287: autoriza a saída se baixado OU pulado

protected:
    void montarConteudoEspecifico(QVBoxLayout* layout) override;
    [[nodiscard]] QString textoBotaoDownload() const override;
    [[nodiscard]] QString modeloAlvo() const override;
    [[nodiscard]] bool interessaNoDownload(const QString& nome) const override;
    void aoConcluir(const QString& nome) override;
    void aoFalharDownload() override;

private:
    bool pulado_ = false; // ID-287: usuário optou por configurar a diarização depois
};

class FinishPage : public QWizardPage {
    Q_OBJECT
public:
    explicit FinishPage(QWidget* parent = nullptr);
    // Nota: NÃO salva settings no construtor. A preferência é salva pelo
    // SetupWizard ao receber o sinal accepted().
};
