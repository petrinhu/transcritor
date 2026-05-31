#pragma once

#include "foundation/IDownloadModelos.hpp"
#include "foundation/IDispositivosAudio.hpp"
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
    explicit SetupWizard(QWidget* parent = nullptr,
                         IDispositivosAudio* dispositivos = nullptr,
                         IDownloadModelos* download = nullptr);
    ~SetupWizard() override;

    /** Retorna true se o wizard deve ser exibido ao iniciar (lê QSettings). */
    static bool deveExibir();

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

private:
    QCheckBox* checkMostrar_ = nullptr;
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
    bool validatePage() override;
private:
    IDispositivosAudio* dispositivos_ = nullptr;  // não-owning (injetado)
    QComboBox* comboDispositivos_ = nullptr;
};

/**
 * @class ModelDownloadPage
 * @brief Página base de download de modelo — concentra a estrutura comum às páginas
 *        do wizard que baixam um modelo (Whisper, ECAPA-TDNN).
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

protected:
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

    IDownloadModelos* download_ = nullptr;  // não-owning (injetado)
    QPushButton* btnDownload_   = nullptr;
    QProgressBar* barraProgresso_ = nullptr;
    QLabel* labelStatus_        = nullptr;
    QCheckBox* checkUrlCustom_  = nullptr;
    QFrame* frameUrlCustom_     = nullptr;
    QLineEdit* editUrlCustom_   = nullptr;
    bool baixado_ = false;

private slots:
    void iniciarDownload();
    void atualizarProgresso(const QString& nome, float percentual);
    void downloadConcluido(const QString& nome);
    void downloadErro(const QString& nome, const QString& erro);
    void aoMarcarUrlCustomizada(bool marcado);
};

class ModelPage : public ModelDownloadPage {
    Q_OBJECT
public:
    explicit ModelPage(IDownloadModelos* download = nullptr, QWidget* parent = nullptr);

protected:
    void montarConteudoEspecifico(QVBoxLayout* layout) override;
    [[nodiscard]] QString textoBotaoDownload() const override;
    [[nodiscard]] QString modeloAlvo() const override;
    void aoConcluir(const QString& nome) override;
    void aoIniciarDownload() override;
    void aoFalharDownload() override;

private:
    QListWidget* listaModelos_ = nullptr;
};

class EcapaPage : public ModelDownloadPage {
    Q_OBJECT
public:
    explicit EcapaPage(IDownloadModelos* download = nullptr, QWidget* parent = nullptr);

protected:
    void montarConteudoEspecifico(QVBoxLayout* layout) override;
    [[nodiscard]] QString textoBotaoDownload() const override;
    [[nodiscard]] QString modeloAlvo() const override;
    [[nodiscard]] bool interessaNoDownload(const QString& nome) const override;
    void aoConcluir(const QString& nome) override;
    void aoFalharDownload() override;
};

class FinishPage : public QWizardPage {
    Q_OBJECT
public:
    explicit FinishPage(QWidget* parent = nullptr);
    // Nota: NÃO salva settings no construtor. A preferência é salva pelo
    // SetupWizard ao receber o sinal accepted().
};
